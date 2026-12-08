#pragma once
// ZTFX_FrameInterp.h - Twixtor/flowframes-style in-between frames for ZT Auto Velocity.
//
// Smooth slow motion needs two things (zinksooo, 2026-11-23: "flowframed, twixed, no dead frames"):
//  1. DEAD FRAMES OUT. Anime is drawn on 2s/3s: a drawing repeats for 2-3 source frames. Slowing that
//     down holds one drawing for 6-9 output frames (the low-fps look). So we interpolate between UNIQUE
//     drawings: the hold run [A, B) counts as one drawing, and the in-between position is (fs - A) / (B - A).
//     Duplicate test = mean absolute luma difference, same idea as ZT Dead Frames (threshold ~2.5/255).
//  2. MOTION-COMPENSATED IN-BETWEENS. Block-matching optical flow A->B, coarse-to-fine over a 4-level
//     pyramid (handles ~120 px of motion), smoothed; each output pixel samples A at p - u*F and B at
//     p + (1-u)*F and blends. Where the two warped samples disagree (occlusion), lean to the nearer frame.
// No AE types in here: frames come in as luma planes built by the caller, so it unit-tests standalone.
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <thread>

namespace ztfi {

struct Luma {
    int w = 0, h = 0;
    std::vector<float> d;
    void init(int W, int H) { w = std::max(1, W); h = std::max(1, H); d.assign((size_t)w * h, 0.0f); }
    float& at(int x, int y) { return d[(size_t)y * w + x]; }
    float at(int x, int y) const { return d[(size_t)y * w + x]; }
    float atc(int x, int y) const { x = std::max(0, std::min(w - 1, x)); y = std::max(0, std::min(h - 1, y)); return d[(size_t)y * w + x]; }
};

// luma of a frame at 1/s resolution; get(x, y, c[4]) returns straight rgba 0..1
template <class Get>
inline Luma lumaOf(const Get& get, int W, int H, int s) {
    Luma L; L.init(W / s, H / s);
    for (int y = 0; y < L.h; ++y) for (int x = 0; x < L.w; ++x) {
        float acc = 0; int n = 0;
        for (int j = 0; j < s; j += std::max(1, s / 2)) for (int i = 0; i < s; i += std::max(1, s / 2)) {
            int sx = std::min(W - 1, x * s + i), sy = std::min(H - 1, y * s + j);
            float c[4]; get(sx, sy, c);
            acc += (0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]) * c[3]; ++n;
        }
        L.at(x, y) = acc / std::max(1, n);
    }
    return L;
}

inline float mae(const Luma& a, const Luma& b) {
    if (a.w != b.w || a.h != b.h || a.d.empty()) return 1.0f;
    double s = 0; for (size_t i = 0; i < a.d.size(); ++i) s += std::fabs(a.d[i] - b.d[i]);
    return (float)(s / a.d.size());
}

inline Luma half(const Luma& L) {
    Luma o; o.init(std::max(1, L.w / 2), std::max(1, L.h / 2));
    for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x)
        o.at(x, y) = 0.25f * (L.atc(2 * x, 2 * y) + L.atc(2 * x + 1, 2 * y) + L.atc(2 * x, 2 * y + 1) + L.atc(2 * x + 1, 2 * y + 1));
    return o;
}

// dense-ish vector field: one vector per `cell` full-res pixels, motion A -> B in full-res pixels
struct Flow {
    int gw = 0, gh = 0; float cell = 8.0f;
    std::vector<float> vx, vy;
    void init(int W, int H, float c) { cell = c; gw = std::max(2, (int)std::ceil(W / c)); gh = std::max(2, (int)std::ceil(H / c)); vx.assign((size_t)gw * gh, 0); vy.assign((size_t)gw * gh, 0); }
    void at(float x, float y, float& ox, float& oy) const {
        float gx = std::max(0.0f, std::min((float)(gw - 1), x / cell - 0.5f)), gy = std::max(0.0f, std::min((float)(gh - 1), y / cell - 0.5f));
        int x0 = (int)gx, y0 = (int)gy, x1 = std::min(x0 + 1, gw - 1), y1 = std::min(y0 + 1, gh - 1);
        float fx = gx - x0, fy = gy - y0;
        auto L = [&](const std::vector<float>& v) {
            float a = v[(size_t)y0 * gw + x0] * (1 - fx) + v[(size_t)y0 * gw + x1] * fx;
            float b = v[(size_t)y1 * gw + x0] * (1 - fx) + v[(size_t)y1 * gw + x1] * fx;
            return a * (1 - fy) + b * fy;
        };
        ox = L(vx); oy = L(vy);
    }
};

template <class F>
inline void parallelRows(int n, const F& fn) {
    unsigned nt = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    if (nt <= 1 || n < 16) { fn(0, n); return; }
    std::vector<std::thread> pool; int step = (n + (int)nt - 1) / (int)nt;
    for (unsigned i = 0; i < nt; ++i) { int a = (int)i * step, b = std::min(n, a + step); if (a < b) pool.emplace_back(fn, a, b); }
    for (auto& t : pool) t.join();
}

// 3x3 median + small blur of a field (kills block outliers and tearing)
inline void cleanField(std::vector<float>& v, int gw, int gh, bool blur = true) {
    std::vector<float> o(v.size());
    for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) {
        float s[9]; int n = 0;
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            int xx = std::max(0, std::min(gw - 1, x + i)), yy = std::max(0, std::min(gh - 1, y + j));
            s[n++] = v[(size_t)yy * gw + xx];
        }
        std::nth_element(s, s + 4, s + 9); o[(size_t)y * gw + x] = s[4];
    }
    if (!blur) { v.swap(o); return; }
    for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) {
        float acc = 0, wsum = 0;
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            int xx = std::max(0, std::min(gw - 1, x + i)), yy = std::max(0, std::min(gh - 1, y + j));
            float w = (i == 0 && j == 0) ? 4.0f : (i == 0 || j == 0) ? 2.0f : 1.0f;
            acc += o[(size_t)yy * gw + xx] * w; wsum += w;
        }
        v[(size_t)y * gw + x] = acc / wsum;
    }
}

// Flat cells (low texture) take the confidence-weighted vectors of textured neighbours, spreading inward
// from edges (anime fills are flat: only their outlines say how they moved).
inline void fillFlat(std::vector<float>& vx, std::vector<float>& vy, const std::vector<float>& conf, int gw, int gh) {
    const float THR = 0.02f;
    std::vector<float> c(conf);
    for (int it = 0; it < 12; ++it) {
        bool any = false;
        std::vector<float> nx(vx), ny(vy), nc(c);
        for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) {
            size_t i = (size_t)y * gw + x;
            if (c[i] >= THR) continue;
            float ax = 0, ay = 0, aw = 0;
            for (int j = -1; j <= 1; ++j) for (int k = -1; k <= 1; ++k) {
                int xx = x + k, yy = y + j; if (xx < 0 || yy < 0 || xx >= gw || yy >= gh || (!j && !k)) continue;
                size_t q = (size_t)yy * gw + xx; if (c[q] < THR) continue;
                ax += vx[q] * c[q]; ay += vy[q] * c[q]; aw += c[q];
            }
            if (aw > 0) { nx[i] = ax / aw; ny[i] = ay / aw; nc[i] = THR; any = true; }
        }
        vx.swap(nx); vy.swap(ny); c.swap(nc);
        if (!any) break;
    }
}

// A, B: luma at 1/2 resolution of a W x H frame. Returns motion A -> B in full-res px, one vector per 8 px.
inline Flow estimate(const Luma& A2, const Luma& B2, int W, int H) {
    const int LV = 4;                                   // levels: 1/2, 1/4, 1/8, 1/16
    std::vector<Luma> PA(LV), PB(LV);
    PA[0] = A2; PB[0] = B2;
    for (int l = 1; l < LV; ++l) { PA[l] = half(PA[l - 1]); PB[l] = half(PB[l - 1]); }
    std::vector<float> pvx, pvy; int pgw = 0, pgh = 0;   // previous (coarser) level's field, in that level's px
    const int CELL = 4, BLK = 3;
    for (int l = LV - 1; l >= 0; --l) {
        const Luma& a = PA[l]; const Luma& b = PB[l];
        const int gw = std::max(2, a.w / CELL), gh = std::max(2, a.h / CELL);
        std::vector<float> vx((size_t)gw * gh, 0), vy((size_t)gw * gh, 0), conf((size_t)gw * gh, 0);
        const int R = (l == LV - 1) ? 6 : 3;
        parallelRows(gh, [&](int r0, int r1) {
            for (int gy = r0; gy < r1; ++gy) for (int gx = 0; gx < gw; ++gx) {
                const int cx = gx * CELL + CELL / 2, cy = gy * CELL + CELL / 2;
                float px = 0, py = 0;
                if (!pvx.empty()) {                       // prediction from the coarser level (x2 in px)
                    float fx = std::max(0.0f, std::min((float)(pgw - 1), (cx * 0.5f) / CELL - 0.5f)), fy = std::max(0.0f, std::min((float)(pgh - 1), (cy * 0.5f) / CELL - 0.5f));
                    int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, pgw - 1), y1 = std::min(y0 + 1, pgh - 1);
                    float ax = fx - x0, ay = fy - y0;
                    auto bl = [&](const std::vector<float>& v) { return (v[y0 * pgw + x0] * (1 - ax) + v[y0 * pgw + x1] * ax) * (1 - ay) + (v[y1 * pgw + x0] * (1 - ax) + v[y1 * pgw + x1] * ax) * ay; };
                    px = bl(pvx) * 2.0f; py = bl(pvy) * 2.0f;
                }
                const int ipx = (int)std::lround(px), ipy = (int)std::lround(py);
                auto sad = [&](int dx, int dy) {
                    float s = 0; int n = 0;
                    for (int j = -BLK; j <= BLK; ++j) for (int i = -BLK; i <= BLK; ++i) {
                        s += std::fabs(a.atc(cx + i, cy + j) - b.atc(cx + i + dx, cy + j + dy)); ++n;
                    }
                    return s / n;
                };
                float best = sad(ipx, ipy) * 0.97f; int bx = ipx, by = ipy;   // slight bias to the prediction
                for (int dy = -R; dy <= R; ++dy) for (int dx = -R; dx <= R; ++dx) {
                    if (!dx && !dy) continue;
                    float s = sad(ipx + dx, ipy + dy) + 0.002f * (std::abs(dx) + std::abs(dy));   // mild smoothness prior
                    if (s < best) { best = s; bx = ipx + dx; by = ipy + dy; }
                }
                vx[(size_t)gy * gw + gx] = (float)bx; vy[(size_t)gy * gw + gx] = (float)by;
                // confidence = texture in the block (flat fills match anywhere: aperture problem)
                float m = 0, m2 = 0; int n = 0;
                for (int j = -BLK - 1; j <= BLK + 1; ++j) for (int i = -BLK - 1; i <= BLK + 1; ++i) { float v = a.atc(cx + i, cy + j); m += v; m2 += v * v; ++n; }
                m /= n; conf[(size_t)gy * gw + gx] = std::sqrt(std::max(0.0f, m2 / n - m * m));
            }
        });
        fillFlat(vx, vy, conf, gw, gh);
        cleanField(vx, gw, gh, l == 0); cleanField(vy, gw, gh, l == 0);   // median per level, blur once at the end
        pvx.swap(vx); pvy.swap(vy); pgw = gw; pgh = gh;
    }
    // level 0 is 1/2 res, cells every 4 px there = 8 full px; vectors x2 to full res
    Flow F; F.init(W, H, 8.0f);
    for (int gy = 0; gy < F.gh; ++gy) for (int gx = 0; gx < F.gw; ++gx) {
        int sx = std::min(pgw - 1, gx), sy = std::min(pgh - 1, gy);
        F.vx[(size_t)gy * F.gw + gx] = pvx[(size_t)sy * pgw + sx] * 2.0f;
        F.vy[(size_t)gy * F.gw + gx] = pvy[(size_t)sy * pgw + sx] * 2.0f;
    }
    return F;
}

// In-between at fraction u (0 = A, 1 = B). sampleA/B(x, y, c[4]) bilinear straight rgba; put(x, y, c[4]).
template <class SA, class SB, class Put>
inline void interpolate(const Flow& F, float u, int W, int H, const SA& sampleA, const SB& sampleB, const Put& put) {
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            float fx, fy; F.at(x + 0.5f, y + 0.5f, fx, fy);
            float ca[4], cb[4], c[4];
            sampleA(x + 0.5f - u * fx, y + 0.5f - u * fy, ca);
            sampleB(x + 0.5f + (1.0f - u) * fx, y + 0.5f + (1.0f - u) * fy, cb);
            float wa = 1.0f - u, wb = u;
            const float la = 0.299f * ca[0] + 0.587f * ca[1] + 0.114f * ca[2], lb = 0.299f * cb[0] + 0.587f * cb[1] + 0.114f * cb[2];
            const float dis = std::fabs(la - lb) + std::fabs(ca[3] - cb[3]);
            if (dis > 0.12f) {                     // occlusion / mismatch: lean to the nearer drawing
                float k = std::min(1.0f, (dis - 0.12f) * 5.0f) * std::min(1.0f, std::fabs(u - 0.5f) * 2.5f);   // no hard pick at the midpoint
                if (u < 0.5f) { wa += (1 - wa) * k; } else { wb += (1 - wb) * k; }
                float s = wa + wb; wa /= s; wb /= s;
            }
            float al = ca[3] * wa + cb[3] * wb;
            for (int k = 0; k < 3; ++k) c[k] = al > 1e-6f ? (ca[k] * ca[3] * wa + cb[k] * cb[3] * wb) / al : 0.0f;
            c[3] = al;
            put(x, y, c);
        }
    });
}

} // namespace ztfi
