/*
 * ZTFX_RipClean.h -- the engine behind ZT Rip Clean. No AE calls; shared with
 * tests/ripclean_preview.cpp.
 *
 * Repairs low-quality anime rips (YouTube re-uploads, old DVDs, crushed H.264)
 * in one pass. The frame is split into luma (Y) and chroma (Cb, Cr) float
 * planes, and these stages run in order, each skipped when its amount is 0:
 *
 *   1. CHROMA FIX  - estimates how far the colour planes sit off the line art
 *                    (edge-map correlation) and slides them back, then rebuilds
 *                    chroma with a luma-guided (joint bilateral) filter that
 *                    trusts flat-fill colour over the smeared colour at lines,
 *                    so red stops at the line instead of bleeding past it.
 *   2. DEBLOCK     - finds the 8 or 16 px block grid and its offset from the
 *                    picture itself (luma steps at x mod 8/16), then ramps out
 *                    small steps across block boundaries. Steps that are large
 *                    or sit in texture are real edges and are left alone.
 *   3. DERING      - sigma-filters flat areas within Radius of strong edges
 *                    (mosquito noise). Neighbours across the edge are excluded,
 *                    so the line itself is never smoothed.
 *   4. DEHALO      - a band beside line art that is lighter (or darker) than the
 *                    flat fill just beyond it is pulled back to that fill. The
 *                    fill level comes from nearby FLAT pixels only, so thin
 *                    bright gaps between lines and eye highlights are kept.
 *   5. DEBAND      - f3kdb-style: 8 symmetric references at random offsets
 *                    within Range; when all are within Threshold the pixel
 *                    takes their mean. Then dithered so 8-bit output does not
 *                    band again.
 *   6. LINE RESTORE- halo-free edge steepening (a soft shock filter between the
 *                    local min and max), with Thickness moving the split point:
 *                    blurred, grey lines become dark and crisp again.
 *   7. GRAIN       - fine mono grain, seeded per frame.
 *
 * All amounts 0 -> the caller copies the input (bit-identical passthrough).
 * Thread-safe: no mutable statics; worker threads are spawned per stage.
 */

#pragma once

#include "ZTFX_Common.h"
#include <thread>

namespace ztfx {
namespace ripclean {

struct Params {
    // stage amounts 0..1 (Preset may overwrite these, see applyPreset)
    float deblock = 0, deband = 0, dering = 0, dehalo = 0, chroma = 0, line = 0, grain = 0;
    // key knobs
    int   blockSize = 0;          // 0 auto, 8, 16
    float deblockStrength = 0.5f; // 0..1
    float debandRange = 16;       // px (full res)
    float debandThresh = 6;       // 8-bit levels
    float dither = 0.5f;          // 0..1
    float deringRadius = 4;       // px
    float haloWidth = 2;          // px
    bool  chromaAuto = true;
    float shiftX = 0, shiftY = 0; // px, used when !chromaAuto
    float thickness = 0;          // -1 thinner .. +1 thicker
    float grainSize = 1;          // px
    // view
    int   view = 0;               // 0 result, 1 split, 2 fixes x8
    float split = 0.5f;
    // host
    float ds = 1.0f;              // downsample factor (1 at full res)
    uint32_t frame = 0;
};

// What the analysis found (for the test / info).
struct Report {
    int   bs = 0, phaseX = -1, phaseY = -1;   // block grid used (bs 0 = deblock off)
    float gridScore = 0;                       // boundary / interior step ratio
    float shiftX = 0, shiftY = 0;              // chroma shift applied (px)
    float haloShare = 0;                       // share of line-side pixels above the fill
};

enum Preset { PRESET_CUSTOM = 1, PRESET_LIGHT, PRESET_HEAVY, PRESET_DVD, PRESET_BLURRY };

// Deterministic: a preset only replaces the seven stage amounts.
inline void applyPreset(Params& P, int preset) {
    //                         deblock deband dering dehalo chroma line  grain
    static const float T[4][7] = {{0.60f, 0.50f, 0.60f, 0.60f, 0.60f, 0.10f, 0.00f},   // light web rip
                                  {1.00f, 0.80f, 1.00f, 0.60f, 0.80f, 0.15f, 0.10f},   // heavy compression
                                  {0.80f, 0.60f, 0.80f, 0.80f, 1.00f, 0.20f, 0.05f},   // old DVD
                                  {0.40f, 0.50f, 0.40f, 0.40f, 0.60f, 0.90f, 0.05f}};  // upscaled blurry
    if (preset < PRESET_LIGHT || preset > PRESET_BLURRY) return;
    const float* t = T[preset - PRESET_LIGHT];
    P.deblock = t[0]; P.deband = t[1]; P.dering = t[2]; P.dehalo = t[3];
    P.chroma = t[4]; P.line = t[5]; P.grain = t[6];
}

inline bool isIdentity(const Params& P) {
    return P.deblock <= 0 && P.deband <= 0 && P.dering <= 0 && P.dehalo <= 0 &&
           P.chroma <= 0 && P.line <= 0 && P.grain <= 0;
}

// ------------------------------------------------------------ plumbing ----
template <class F>
inline void forRows(int H, F&& fn) {
    unsigned nt = std::max(1u, std::min(32u, std::thread::hardware_concurrency()));
    if (H < 64 || nt <= 1) { fn(0, H); return; }
    std::vector<std::thread> pool;
    const int st = (H + (int)nt - 1) / (int)nt;
    for (unsigned i = 0; i < nt; ++i) {
        const int a = (int)i * st, b = std::min(H, a + st);
        if (a < b) pool.emplace_back([&fn, a, b] { fn(a, b); });
    }
    for (auto& th : pool) th.join();
}

struct Pl {
    std::vector<float> v; int w = 0, h = 0;
    void init(int W, int H, float f = 0) { w = W; h = H; v.assign((size_t)W * H, f); }
    float* row(int y) { return v.data() + (size_t)y * w; }
    const float* row(int y) const { return v.data() + (size_t)y * w; }
    float at(int x, int y) const { return v[(size_t)y * w + x]; }
    float atc(int x, int y) const {
        x = x < 0 ? 0 : (x >= w ? w - 1 : x); y = y < 0 ? 0 : (y >= h ? h - 1 : y);
        return v[(size_t)y * w + x];
    }
};

// separable square min / max (radius r), clamped edges
inline void morph(const Pl& s, Pl& d, int r, bool isMax) {
    Pl t; t.init(s.w, s.h);
    d.init(s.w, s.h);
    const int W = s.w, H = s.h;
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const float* a = s.row(y); float* o = t.row(y);
            for (int x = 0; x < W; ++x) {
                float m = a[x];
                const int xa = std::max(0, x - r), xb = std::min(W - 1, x + r);
                if (isMax) { for (int k = xa; k <= xb; ++k) m = std::max(m, a[k]); }
                else       { for (int k = xa; k <= xb; ++k) m = std::min(m, a[k]); }
                o[x] = m;
            }
        }
    });
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const int ya = std::max(0, y - r), yb = std::min(H - 1, y + r);
            float* o = d.row(y);
            for (int x = 0; x < W; ++x) o[x] = t.at(x, ya);
            for (int k = ya + 1; k <= yb; ++k) {
                const float* a = t.row(k);
                if (isMax) { for (int x = 0; x < W; ++x) o[x] = std::max(o[x], a[x]); }
                else       { for (int x = 0; x < W; ++x) o[x] = std::min(o[x], a[x]); }
            }
        }
    });
}

// central-difference gradient magnitude (levels per px)
inline void gradMag(const Pl& Y, Pl& G) {
    G.init(Y.w, Y.h);
    forRows(Y.h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < Y.w; ++x) {
            const float gx = (Y.atc(x + 1, y) - Y.atc(x - 1, y)) * 0.5f;
            const float gy = (Y.atc(x, y + 1) - Y.atc(x, y - 1)) * 0.5f;
            G.row(y)[x] = std::sqrt(gx * gx + gy * gy);
        }
    });
}

// separable box mean, radius r, clamped edges
inline void boxPl(const Pl& s, Pl& d, int r) {
    const int W = s.w, H = s.h; Pl t; t.init(W, H); d.init(W, H);
    const float inv = 1.0f / (float)(2 * r + 1);
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const float* a = s.row(y); float* o = t.row(y);
            for (int x = 0; x < W; ++x) {
                float m = 0; for (int k = -r; k <= r; ++k) m += a[std::min(W - 1, std::max(0, x + k))];
                o[x] = m * inv;
            }
        }
    });
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            float* o = d.row(y);
            for (int x = 0; x < W; ++x) {
                float m = 0; for (int k = -r; k <= r; ++k) m += t.at(x, std::min(H - 1, std::max(0, y + k)));
                o[x] = m * inv;
            }
        }
    });
}

// ---------------------------------------------------------- 1. chroma ----
// Correlate luma edges with chroma edges over integer shifts, refine by parabola.
inline void estimateChromaShift(const Pl& Y, const Pl& Cb, const Pl& Cr, int maxS, float& sx, float& sy) {
    sx = sy = 0;
    const int W = Y.w, H = Y.h;
    if (W < 4 * maxS + 16 || H < 4 * maxS + 16) return;
    Pl gy, gc; gy.init(W, H); gc.init(W, H);
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            auto g = [&](const Pl& p) {
                const float a = p.atc(x + 1, y) - p.atc(x - 1, y), b = p.atc(x, y + 1) - p.atc(x, y - 1);
                return std::sqrt(a * a + b * b);
            };
            gy.row(y)[x] = std::min(g(Y), 80.0f);
            gc.row(y)[x] = std::min(g(Cb) + g(Cr), 80.0f);
        }
    });
    // high-pass both edge maps so the correlation peak is sharp instead of a broad hill
    {
        Pl b; boxPl(gy, b, 3); for (size_t i = 0; i < gy.v.size(); ++i) gy.v[i] = std::max(0.0f, gy.v[i] - b.v[i]);
        boxPl(gc, b, 3);       for (size_t i = 0; i < gc.v.size(); ++i) gc.v[i] = std::max(0.0f, gc.v[i] - b.v[i]);
    }
    const int n = 2 * maxS + 1;
    std::vector<double> score((size_t)n * n, 0.0);
    std::vector<std::vector<double>> part;
    const int m = maxS + 1;
    // rows split across threads, each with its own accumulator
    unsigned nt = std::max(1u, std::min(32u, std::thread::hardware_concurrency()));
    part.assign(nt, std::vector<double>((size_t)n * n, 0.0));
    {
        std::vector<std::thread> pool;
        const int span = H - 2 * m, st = (span + (int)nt - 1) / (int)nt;
        for (unsigned t = 0; t < nt; ++t) {
            const int a = m + (int)t * st, b = std::min(H - m, a + st);
            if (a >= b) continue;
            pool.emplace_back([&, t, a, b] {
                std::vector<double>& acc = part[t];
                for (int y = a; y < b; ++y) for (int x = m; x < W - m; ++x) {   // every pixel: 4:2:0 makes odd / even columns differ
                    const float l = gy.at(x, y);
                    if (l < 2.0f) continue;
                    for (int j = -maxS; j <= maxS; ++j) {
                        const float* cr = gc.row(y + j);
                        for (int i = -maxS; i <= maxS; ++i)
                            acc[(size_t)(j + maxS) * n + (i + maxS)] += (double)l * cr[x + i];
                    }
                }
            });
        }
        for (auto& th : pool) th.join();
    }
    for (auto& a : part) for (size_t k = 0; k < score.size(); ++k) score[k] += a[k];
    int bi = maxS, bj = maxS; double best = -1;
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i)
        if (score[(size_t)j * n + i] > best) { best = score[(size_t)j * n + i]; bi = i; bj = j; }
    const double s0 = score[(size_t)maxS * n + maxS];
#ifdef RIPCLEAN_DEBUG
    for (int j = 0; j < n; ++j) { for (int i = 0; i < n; ++i) std::printf("%6.3f ", score[(size_t)j * n + i] / s0); std::printf("\n"); }
#endif
    if (best <= 0 || best < s0 * 1.04) return;   // no clear misalignment
    auto para = [](double a, double b, double c) {
        const double d = a - 2 * b + c;
        return d < 0 ? std::max(-0.5, std::min(0.5, 0.5 * (a - c) / d)) : 0.0;
    };
    float fx = (float)(bi - maxS), fy = (float)(bj - maxS);
    if (bi > 0 && bi < n - 1)
        fx += (float)para(score[(size_t)bj * n + bi - 1], best, score[(size_t)bj * n + bi + 1]);
    if (bj > 0 && bj < n - 1)
        fy += (float)para(score[(size_t)(bj - 1) * n + bi], best, score[(size_t)(bj + 1) * n + bi]);
    sx = std::fabs(fx) < 0.25f ? 0.0f : fx;
    sy = std::fabs(fy) < 0.25f ? 0.0f : fy;
}

inline void shiftPlane(Pl& p, float sx, float sy) {
    Pl s = p;
    forRows(p.h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < p.w; ++x) {
            const float fx = clampf(x + sx, 0.0f, (float)(p.w - 1)), fy = clampf(y + sy, 0.0f, (float)(p.h - 1));
            const int x0 = (int)fx, y0_ = (int)fy;
            const int x1 = std::min(x0 + 1, p.w - 1), y1_ = std::min(y0_ + 1, p.h - 1);
            const float ax = fx - x0, ay = fy - y0_;
            const float a = lerpf(s.at(x0, y0_), s.at(x1, y0_), ax), b = lerpf(s.at(x0, y1_), s.at(x1, y1_), ax);
            p.row(y)[x] = lerpf(a, b, ay);
        }
    });
}

// Joint bilateral on chroma, guided by luma, trusting low-gradient (flat) samples.
inline void chromaRebuild(const Pl& Y, Pl& Cb, Pl& Cr, float amount, float ds) {
    const int W = Y.w, H = Y.h;
    const int r = std::max(1, (int)std::lround(3.0f * ds));
    Pl G; gradMag(Y, G);
    Pl conf; conf.init(W, H);
    Pl e; e.init(W, H);
    for (size_t i = 0; i < G.v.size(); ++i) {
        const float g = G.v[i] / 10.0f; conf.v[i] = 1.0f / (1.0f + g * g);
        e.v[i] = smoothstepf(8.0f, 20.0f, G.v[i]);
    }
    Pl nearE; morph(e, nearE, r + 1, true);   // colour bleed lives within a few px of luma edges
    float wr[256];
    for (int i = 0; i < 256; ++i) wr[i] = std::exp(-(float)(i * i) / (2.0f * 9.0f * 9.0f));
    std::vector<float> wsp((size_t)(2 * r + 1) * (2 * r + 1));
    const float ss = std::max(1.0f, r * 0.7f);
    for (int j = -r; j <= r; ++j) for (int i = -r; i <= r; ++i)
        wsp[(size_t)(j + r) * (2 * r + 1) + (i + r)] = std::exp(-(float)(i * i + j * j) / (2 * ss * ss));
    const Pl sb = Cb, sr = Cr;
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            const float k = amount * nearE.at(x, y);
            if (k <= 0.001f) continue;
            const float yc = Y.at(x, y);
            double sw = 0, ab = 0, ar = 0;
            for (int j = -r; j <= r; ++j) {
                const int yy = std::min(H - 1, std::max(0, y + j));
                const float* yr = Y.row(yy); const float* cf = conf.row(yy);
                const float* br = sb.row(yy); const float* rr = sr.row(yy);
                const float* wrow = &wsp[(size_t)(j + r) * (2 * r + 1)];
                for (int i = -r; i <= r; ++i) {
                    const int xx = std::min(W - 1, std::max(0, x + i));
                    int d = (int)std::fabs(yr[xx] - yc); if (d > 255) d = 255;
                    const float w = wrow[i + r] * wr[d] * cf[xx];
                    sw += w; ab += w * br[xx]; ar += w * rr[xx];
                }
            }
            if (sw > 1e-6) {
                Cb.row(y)[x] = lerpf(sb.at(x, y), (float)(ab / sw), k);
                Cr.row(y)[x] = lerpf(sr.at(x, y), (float)(ar / sw), k);
            }
        }
    });
}

// --------------------------------------------------------- 2. deblock ----
// Ratio of mean clipped step at x == phase (mod bs) to the mean over all x.
inline void gridProfile(const Pl& Y, bool vertical, std::vector<double>& prof) {
    const int W = Y.w, H = Y.h;
    const int N = vertical ? W : H;
    prof.assign((size_t)N, 0.0);
    if (vertical) {
        for (int y = 0; y < H; y += 2) {
            const float* a = Y.row(y);
            for (int x = 1; x < W; ++x) prof[x] += std::min(std::fabs(a[x] - a[x - 1]), 12.0f);
        }
    } else {
        for (int y = 1; y < H; ++y) {
            const float* a = Y.row(y); const float* b = Y.row(y - 1);
            double s = 0;
            for (int x = 0; x < W; x += 2) s += std::min(std::fabs(a[x] - b[x]), 12.0f);
            prof[y] = s;
        }
    }
}

inline float bestPhase(const std::vector<double>& prof, int bs, int& phase) {
    std::vector<double> acc((size_t)bs, 0.0); std::vector<int> cnt((size_t)bs, 0);
    double all = 0; int an = 0;
    for (size_t i = 1; i < prof.size(); ++i) { acc[i % bs] += prof[i]; cnt[i % bs]++; all += prof[i]; an++; }
    if (an == 0 || all <= 0) { phase = 0; return 1.0f; }
    const double mean = all / an;
    double best = -1; phase = 0;
    for (int p = 0; p < bs; ++p) {
        const double m = cnt[p] ? acc[p] / cnt[p] : 0;
        if (m > best) { best = m; phase = p; }
    }
    return (float)(best / mean);
}

// One block boundary between index b-1 and b of a 1-D line (stride st).
inline void deblockLine(float* L, int st, int n, int len, int b, float alpha, float beta, float amt) {
    if (b - 3 < 0 || b + 2 >= len) return;
    n = std::min(n, std::min(b, len - b));
    const float p0 = L[(b - 1) * st], p1 = L[(b - 2) * st], p2 = L[(b - 3) * st];
    const float q0 = L[b * st], q1 = L[(b + 1) * st], q2 = L[(b + 2) * st];
    const float step = q0 - p0;
    const float as = std::fabs(step);
    if (as < 0.25f || as > alpha) return;
    float w = 1.0f - smoothstepf(alpha * 0.6f, alpha, as);
    const float tex = std::fabs(p2 - 2 * p1 + p0) + std::fabs(q2 - 2 * q1 + q0);
    w *= 1.0f - smoothstepf(beta * 0.5f, beta, tex);
    if (w <= 0) return;
    const float d = step - 0.5f * ((p0 - p1) + (q1 - q0));   // discontinuity beyond the local slope
    if (d * step <= 0) return;
    const float k = 0.5f * d * w * amt;
    for (int i = 0; i < n; ++i) {
        const float t = ((float)n - (float)i - 0.5f) / (float)n;
        L[(b - 1 - i) * st] += k * t;
        L[(b + i) * st] -= k * t;
    }
}

inline void deblockPlane(Pl& p, int bs, int phX, int phY, float alpha, float beta, float amt) {
    const int W = p.w, H = p.h, n = std::max(1, std::min(4, bs / 2));
    // vertical boundaries: rows are independent
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            float* L = p.row(y);
            for (int b = phX; b < W; b += bs) if (b > 0) deblockLine(L, 1, n, W, b, alpha, beta, amt);
        }
    });
    // horizontal boundaries: columns are independent
    forRows(W, [&](int x0, int x1) {
        for (int x = x0; x < x1; ++x) {
            float* L = p.v.data() + x;
            for (int b = phY; b < H; b += bs) if (b > 0) deblockLine(L, W, n, H, b, alpha, beta, amt);
        }
    });
}

// ---------------------------------------------------------- 3. dering ----
inline void deringPlanes(Pl& Y, Pl& Cb, Pl& Cr, float amount, float radius, float ds) {
    const int W = Y.w, H = Y.h;
    Pl G; gradMag(Y, G);
    Pl strong; strong.init(W, H);
    for (size_t i = 0; i < G.v.size(); ++i) strong.v[i] = smoothstepf(10.0f, 22.0f, G.v[i]);
    const int R = std::max(1, (int)std::lround(radius * ds));
    Pl near; morph(strong, near, R, true);
    const int r = std::max(1, (int)std::lround(2.0f * ds));
    const Pl sy = Y, sb = Cb, sr = Cr;
    const float tY = 12.0f, tC = 8.0f;
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            const float m = near.at(x, y) * (1.0f - smoothstepf(30.0f, 60.0f, G.at(x, y))) * amount;
            if (m <= 0.001f) continue;
            const float c = sy.at(x, y), cb = sb.at(x, y), cr = sr.at(x, y);
            float s = 0, sw = 0, s2b = 0, s2r = 0, sw2 = 0;
            for (int j = -r; j <= r; ++j) {
                const int yy = std::min(H - 1, std::max(0, y + j));
                for (int i = -r; i <= r; ++i) {
                    const int xx = std::min(W - 1, std::max(0, x + i));
                    const float v = sy.at(xx, yy);
                    float w = 1.0f - std::fabs(v - c) / tY;
                    if (w <= 0) continue;
                    w *= w;
                    s += w * v; sw += w;
                    const float vb = sb.at(xx, yy), vr = sr.at(xx, yy);
                    float w2 = 1.0f - std::max(std::fabs(vb - cb), std::fabs(vr - cr)) / tC;
                    if (w2 > 0) { w2 *= w2 * w; s2b += w2 * vb; s2r += w2 * vr; sw2 += w2; }
                }
            }
            if (sw > 0) Y.row(y)[x] = lerpf(c, s / sw, m);
            if (sw2 > 0) { Cb.row(y)[x] = lerpf(cb, s2b / sw2, m); Cr.row(y)[x] = lerpf(cr, s2r / sw2, m); }
        }
    });
}

// ---------------------------------------------------------- 4. dehalo ----
inline void dehaloY(Pl& Y, float amount, float width, float ds, float* haloShare = nullptr, bool darkToo = false) {
    const int W = Y.w, H = Y.h;
    const int wpx = std::max(1, (int)std::lround(width * ds));
    // flat = 3x3 range small
    Pl mx3, mn3; morph(Y, mx3, 1, true); morph(Y, mn3, 1, false);
    Pl fHi, fLo; fHi.init(W, H); fLo.init(W, H);
    for (size_t i = 0; i < Y.v.size(); ++i) {
        const bool flat = (mx3.v[i] - mn3.v[i]) < 10.0f;
        fHi.v[i] = flat ? Y.v[i] : -1e9f;
        fLo.v[i] = flat ? Y.v[i] : 1e9f;
    }
    const int R = 2 * wpx + 2;
    Pl Fmax, Fmin; morph(fHi, Fmax, R, true); morph(fLo, Fmin, R, false);
    Pl dk, br; morph(Y, dk, wpx + 1, false); morph(Y, br, wpx + 1, true);
    // grey opening: bright structures thinner than 2*width+1 vanish, wide bright areas survive
    Pl er, op; morph(Y, er, wpx, false); morph(er, op, wpx, true);
    // Is there a halo at all? Share of pixels beside line art (dark line within width+1,
    // flat fill within reach) that sit clearly above that fill. Clean art: few. Sharpened: many.
    {
        long cand = 0, over = 0;
        for (int y = 0; y < H; y += 2) for (int x = 0; x < W; x += 2) {
            const size_t i = (size_t)y * W + x;
            if (Fmax.v[i] < -1e8f || Fmax.v[i] - dk.v[i] < 40.0f || mx3.v[i] - mn3.v[i] < 10.0f) continue;
            if (Y.v[i] < dk.v[i] + 0.5f * (Fmax.v[i] - dk.v[i])) continue;   // the line itself
            ++cand; if (Y.v[i] > Fmax.v[i] + 4.0f) ++over;
        }
        const float share = cand > 50 ? (float)over / (float)cand : 0.0f;
        if (haloShare) *haloShare = share;
        amount *= 0.2f + 0.8f * smoothstepf(0.035f, 0.11f, share);
    }
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            float* o = Y.row(y);
            for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                const float v = o[x];
                // bright halo: lighter than the flat fill, next to a much darker line
                const float fmx = std::max(Fmax.v[i], op.v[i]);
                if (Fmax.v[i] > -1e8f && v > fmx + 1.0f) {
                    const float exF = v - Fmax.v[i];          // how far above the flat fill
                    const float g = smoothstepf(20.0f, 40.0f, Fmax.v[i] - dk.v[i]) * (1.0f - smoothstepf(45.0f, 90.0f, exF));
                    o[x] = v - (v - fmx - 1.0f) * g * amount;
                    continue;
                }
                // dark halo: darker than the flat fill, next to something much brighter than that fill
                const float fmn = Fmin.v[i];
                if (darkToo && fmn < 1e8f && v < fmn - 1.0f) {
                    const float ex = fmn - v;
                    const float g = smoothstepf(20.0f, 40.0f, br.v[i] - fmn) * (1.0f - smoothstepf(18.0f, 36.0f, ex));
                    o[x] = v + (ex - 1.0f) * g * amount * 0.75f;
                }
            }
        }
    });
}

// ---------------------------------------------------------- 5. deband ----
inline void debandPlanes(Pl& Y, Pl& Cb, Pl& Cr, Pl& dith, float amount, float range, float thr,
                         float dither, float ds, uint32_t frame) {
    const int W = Y.w, H = Y.h;
    const float Rg = std::max(2.0f, range * ds);
    const Pl sy = Y, sb = Cb, sr = Cr;
    const float tC = std::max(1.0f, thr * 0.75f);
    (void)frame;
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            // two random directions, each sampled +/- and rotated 90 deg -> 8 references
            float oy[8], ob[8], orr[8];
            int k = 0;
            for (int s = 0; s < 2; ++s) {
                const uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)s * 83492791u;
                const float a = hash1(h) * 6.2831853f;
                const float rr = Rg * (0.35f + 0.65f * hash1(h + 0x9E3779B9u));
                const int dx = (int)std::lround(std::cos(a) * rr), dy = (int)std::lround(std::sin(a) * rr);
                const int ox[4] = {dx, -dx, -dy, dy}, oyy[4] = {dy, -dy, dx, -dx};
                for (int q = 0; q < 4; ++q, ++k) {
                    const int xx = std::min(W - 1, std::max(0, x + ox[q])), yy = std::min(H - 1, std::max(0, y + oyy[q]));
                    oy[k] = sy.at(xx, yy); ob[k] = sb.at(xx, yy); orr[k] = sr.at(xx, yy);
                }
            }
            const float c = sy.at(x, y), cb = sb.at(x, y), cr = sr.at(x, y);
            float my = 0, mb = 0, mr = 0, dY = 0, dC = 0;
            for (int q = 0; q < 8; ++q) {
                my += oy[q]; mb += ob[q]; mr += orr[q];
                dY = std::max(dY, std::fabs(oy[q] - c));
                dC = std::max(dC, std::max(std::fabs(ob[q] - cb), std::fabs(orr[q] - cr)));
            }
            my *= 0.125f; mb *= 0.125f; mr *= 0.125f;
            const float wy = (1.0f - smoothstepf(thr * 0.6f, thr, dY)) * amount;
            const float wc = (1.0f - smoothstepf(tC * 0.6f, tC, dC)) * amount;
            if (wy > 0) Y.row(y)[x] = lerpf(c, my, wy);
            if (wc > 0) { Cb.row(y)[x] = lerpf(cb, mb, wc); Cr.row(y)[x] = lerpf(cr, mr, wc); }
            dith.row(y)[x] = std::max(dith.row(y)[x], std::max(wy, wc) * dither);
        }
    });
}

// ----------------------------------------------------- 6. line restore ----
inline void lineRestore(Pl& Y, float amount, float thickness, float ds) {
    const int W = Y.w, H = Y.h;
    const int r = std::max(1, (int)std::lround(2.0f * ds));
    for (int pass = 0; pass < (amount > 0.5f ? 2 : 1); ++pass) {
        const float k = pass == 0 ? std::min(1.0f, amount * 1.2f) : (amount - 0.5f) * 1.2f;
        Pl lo, hi; morph(Y, lo, r, false); morph(Y, hi, r, true);
        Pl G, Gm; gradMag(Y, G); morph(G, Gm, 1, true);
        const float c = 0.5f + 0.22f * clampf(thickness, -1.0f, 1.0f);
        forRows(H, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                float* o = Y.row(y);
                for (int x = 0; x < W; ++x) {
                    const size_t i = (size_t)y * W + x;
                    const float l = lo.v[i], h = hi.v[i], rg = h - l;
                    // a crisp edge climbs ~rg/2 per px (central difference); a blurred one far less
                    const float soft = 1.0f - clampf(Gm.v[i] / (0.5f * rg + 1e-3f), 0.0f, 1.0f);
                    const float g = smoothstepf(25.0f, 60.0f, rg) * smoothstepf(0.15f, 0.5f, soft) * k;
                    if (g <= 0) continue;
                    const float u = (o[x] - l) / rg;
                    const float s = smoothstepf(c - 0.38f, c + 0.38f, u);
                    o[x] = l + rg * lerpf(u, s, g);
                }
            }
        });
    }
}

// ------------------------------------------------------------ helpers ----
inline float ign(int x, int y) { return fractf(52.9829189f * fractf(0.06711056f * x + 0.00583715f * y)); }

// --------------------------------------------------------------- main ----
// src/dst may not alias. dst gets the repaired frame (or view).
inline void render(const Img& src, const Img& dst, const Params& P, Report* rep = nullptr) {
    const int W = std::min(src.w, dst.w), H = std::min(src.h, dst.h);
    if (W <= 0 || H <= 0) return;
    if (rep) *rep = Report{};
    if (isIdentity(P)) {
        for (int y = 0; y < H; ++y) std::memcpy(dst.row(y), src.row(y), sizeof(PF_Pixel) * (size_t)W);
        return;
    }
    Pl Y, Cb, Cr, dith;
    Y.init(W, H); Cb.init(W, H); Cr.init(W, H); dith.init(W, H, 0.0f);
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const PF_Pixel* s = src.row(y);
            for (int x = 0; x < W; ++x) {
                const float r = s[x].red, g = s[x].green, b = s[x].blue;
                const float yy = 0.299f * r + 0.587f * g + 0.114f * b;
                Y.row(y)[x] = yy; Cb.row(y)[x] = (b - yy) * 0.564f + 128.0f; Cr.row(y)[x] = (r - yy) * 0.713f + 128.0f;
            }
        }
    });
    const float ds = P.ds > 0 ? P.ds : 1.0f;

    // 1. chroma fix
    if (P.chroma > 0) {
        float sx = P.shiftX * ds, sy = P.shiftY * ds;
        if (P.chromaAuto) estimateChromaShift(Y, Cb, Cr, std::max(1, (int)std::lround(4 * ds)), sx, sy);
        if (std::fabs(sx) > 0.01f || std::fabs(sy) > 0.01f) { shiftPlane(Cb, sx, sy); shiftPlane(Cr, sx, sy); }
        if (rep) { rep->shiftX = sx; rep->shiftY = sy; }
        chromaRebuild(Y, Cb, Cr, std::min(1.0f, P.chroma), ds);
    }
    // 2. deblock
    if (P.deblock > 0) {
        const int base = P.blockSize == 16 ? 16 : 8;
        int bs = (int)std::lround(base * ds);
        if (bs >= 3) {
            std::vector<double> pv, ph;
            gridProfile(Y, true, pv); gridProfile(Y, false, ph);
            int phX = 0, phY = 0;
            float sX = bestPhase(pv, bs, phX), sY = bestPhase(ph, bs, phY);
            if (P.blockSize == 0) {   // auto: try 16 when the 8-grid alternates strong / weak
                const int b16 = (int)std::lround(16 * ds);
                int p16x, p16y;
                const float s16x = bestPhase(pv, b16, p16x), s16y = bestPhase(ph, b16, p16y);
                if (s16x > sX * 1.35f && s16y > sY * 1.35f) { bs = b16; phX = p16x; phY = p16y; sX = s16x; sY = s16y; }
            }
            // a weak grid score means no visible blocking: filter gently at the guessed phase
            const float conf = 0.35f + 0.65f * smoothstepf(1.05f, 1.3f, 0.5f * (sX + sY));
            const float s = clampf(P.deblockStrength, 0.0f, 1.0f);
            const float alpha = 4.0f + 36.0f * s, beta = 2.0f + 16.0f * s;
            const float amt = std::min(1.0f, P.deblock) * conf;
            deblockPlane(Y, bs, phX, phY, alpha, beta, amt);
            deblockPlane(Cb, bs, phX, phY, alpha * 0.6f, beta, amt);
            deblockPlane(Cr, bs, phX, phY, alpha * 0.6f, beta, amt);
            if (rep) { rep->bs = bs; rep->phaseX = phX; rep->phaseY = phY; rep->gridScore = 0.5f * (sX + sY); }
        }
    }
    // 3. dering
    if (P.dering > 0) deringPlanes(Y, Cb, Cr, std::min(1.0f, P.dering), P.deringRadius, ds);
    // 4. dehalo
    if (P.dehalo > 0) dehaloY(Y, std::min(1.0f, P.dehalo), P.haloWidth, ds, rep ? &rep->haloShare : nullptr);
    // 5. deband
    if (P.deband > 0)
        debandPlanes(Y, Cb, Cr, dith, std::min(1.0f, P.deband), P.debandRange, std::max(0.5f, P.debandThresh),
                     P.dither, ds, P.frame);
    // 6. line restore
    if (P.line > 0) lineRestore(Y, std::min(1.0f, P.line), P.thickness, ds);

    // 7. grain + back to RGB
    const float gAmp = std::min(1.0f, P.grain) * 7.0f;
    const float gs = std::max(0.35f, P.grainSize * ds);
    const uint32_t seed = P.frame * 2654435761u + 12345u;
    const int splitX = (int)std::lround(clampf(P.split, 0.0f, 1.0f) * W);
    forRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const PF_Pixel* s = src.row(y);
            PF_Pixel* d = dst.row(y);
            for (int x = 0; x < W; ++x) {
                float yy = Y.row(y)[x];
                const float cb = Cb.row(y)[x] - 128.0f, cr = Cr.row(y)[x] - 128.0f;
                if (gAmp > 0) {
                    float n;
                    if (gs < 1.0f) n = hash1((uint32_t)x * 1973u + (uint32_t)y * 9277u + seed) +
                                       hash1((uint32_t)x * 26699u + (uint32_t)y * 3911u + seed * 7u) - 1.0f;
                    else n = vnoise2(x / gs, y / gs, seed) + vnoise2(x / gs + 17.3f, y / gs + 5.1f, seed + 1u) - 1.0f;
                    const float t = clampf(yy / 255.0f, 0.0f, 1.0f);
                    yy += n * gAmp * (0.35f + 0.65f * 4.0f * t * (1.0f - t)) * 1.6f;
                }
                const float dz = dith.row(y)[x];
                float dn = 0;
                if (dz > 0) dn = (ign(x + (int)(P.frame * 5u % 64u), y + (int)(P.frame * 3u % 64u)) +
                                  hash1((uint32_t)x * 2246822519u ^ (uint32_t)y * 3266489917u ^ seed) - 1.0f) * dz * 1.2f;
                const float r = yy + 1.402f * cr + dn;
                const float b = yy + 1.772f * cb + dn;
                const float g = (yy - 0.299f * (yy + 1.402f * cr) - 0.114f * (yy + 1.772f * cb)) / 0.587f + dn;
                PF_Pixel o;
                o.alpha = s[x].alpha;
                o.red = to8x(r); o.green = to8x(g); o.blue = to8x(b);
                if (P.view == 1) {
                    if (x < splitX) o = s[x];
                    const int dxl = x - splitX;
                    if (dxl == 0 || dxl == -1) { o.red = o.green = o.blue = 255; o.alpha = 255; }
                    else if (dxl == 1 || dxl == -2) { o.red = o.green = o.blue = 0; o.alpha = 255; }
                } else if (P.view == 2) {
                    o.red = to8x(std::fabs((float)o.red - s[x].red) * 8.0f);
                    o.green = to8x(std::fabs((float)o.green - s[x].green) * 8.0f);
                    o.blue = to8x(std::fabs((float)o.blue - s[x].blue) * 8.0f);
                    o.alpha = 255;
                }
                d[x] = o;
            }
        }
    });
}

} // namespace ripclean
} // namespace ztfx
