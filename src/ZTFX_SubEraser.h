/*
 * ZTFX_SubEraser.h -- engine for ZT Sub Eraser (no After Effects calls).
 *
 * Shared by ZT_SubEraser.cpp (the plugin) and tests/suberaser_preview.cpp.
 *
 * Pipeline for one frame:
 *   1. find the hole: burned-in subtitle lines (colour + stroke + outline test,
 *      letters grouped into text lines, dilated over the outline) and/or a box.
 *   2. temporal rebuild: walk nearby frames nearest-first, register each to this
 *      frame (global translation, then per-tile refinement, unmasked pixels
 *      only), and take pixels that were NOT covered there. Up to 3 samples per
 *      pixel, the medoid wins.
 *   3. spatial rebuild of what is left, on the hole's own bounding boxes: a
 *      greedy exemplar fill (Criminisi priority, PatchMatch-style search,
 *      guided by a push-pull fill for text or by multi-scale PatchMatch for a
 *      box), then a PatchMatch EM polish. Or a push-pull smooth fill.
 *   4. grain re-match, edge blend ring, composite. Pixels outside the fill
 *      region are copied bit for bit.
 */
#pragma once

#include "ZTFX_Common.h"
#include <thread>
#include <functional>
#include <chrono>
#include <cstdio>

namespace ztfx {
namespace subera {

enum { MODE_SUBS = 1, MODE_BOX = 2, MODE_BOTH = 3 };
enum { COL_WHITE = 1, COL_YELLOW = 2, COL_BRIGHT = 3, COL_CUSTOM = 4 };
enum { SP_PATCH = 1, SP_SMOOTH = 2 };
enum { VIEW_RESULT = 1, VIEW_MASK = 2, VIEW_OVER = 3, VIEW_SPLIT = 4 };

// All pixel sizes are at the CURRENT render resolution (the caller scales by dsx).
struct Params {
    int   mode = MODE_SUBS;
    float areaTop = 68, areaBottom = 98, areaLeft = 3, areaRight = 97;   // percent of frame
    int   colour = COL_WHITE;
    uint8_t custom[3] = { 255, 255, 255 };
    float tolerance = 30;      // %
    bool  outline = true;
    float sensitivity = 50;    // %
    float minStroke = 2, maxStroke = 14, grow = 3;
    float boxCx = 0, boxCy = 0, boxW = 0, boxH = 0, boxFeather = 4;
    int   temporal = 8;        // frames each way
    int   spatial = SP_PATCH;
    float patch = 7, radius = 120;
    float edgeBlend = 2;
    float grain = 50;          // %
    int   view = VIEW_RESULT;
    uint32_t seed = 1;
    bool skipSpatial = false;   // test only: leave what temporal could not fill
};

struct Stats {
    double msDetect = 0, msTemporal = 0, msSpatial = 0, msTotal = 0;
    int lines = 0;
    long long holePx = 0, fillPx = 0, temporalPx = 0, spatialPx = 0;
    int framesUsed = 0;
    float outlineExt = 0;
};

// optional debug planes (full frame, w*h)
struct Debug {
    std::vector<uint8_t> hole;     // 255 = core hole (text/outline/box)
    std::vector<uint8_t> alpha;    // composite weight incl. edge blend ring
    std::vector<uint8_t> source;   // 0 untouched, 1 temporal, 2 spatial
};

// returns the input layer at (current + dt) frames, or nullptr if unavailable
using FetchFn = std::function<const Img*(int dt)>;

// test hook: text log (nullptr in the plugin)
inline std::function<void(const char*)>& logHook() { static std::function<void(const char*)> h; return h; }
#define SUBERA_LOG(...) do { if (::ztfx::subera::logHook()) { char _b[256]; std::snprintf(_b, sizeof _b, __VA_ARGS__); ::ztfx::subera::logHook()(_b); } } while (0)


// ------------------------------------------------------------ helpers ----
template <class F>
inline void parallelRows(int n, F&& fn, int minPer = 8) {
    if (n <= 0) return;
    unsigned nt = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    nt = (unsigned)std::min<int>((int)nt, std::max(1, n / std::max(1, minPer)));
    if (nt <= 1) { fn(0, n); return; }
    std::vector<std::thread> pool;
    const int st = (n + (int)nt - 1) / (int)nt;
    for (unsigned i = 0; i < nt; ++i) {
        const int a = (int)i * st, b = std::min(n, a + st);
        if (a < b) pool.emplace_back([&fn, a, b] { fn(a, b); });
    }
    for (auto& t : pool) t.join();
}

inline int lumaOf(const PF_Pixel& p) { return (p.red * 77 + p.green * 150 + p.blue * 29) >> 8; }

struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // [x0,x1) x [y0,y1)
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    int w() const { return x1 - x0; }
    int h() const { return y1 - y0; }
    Rect grown(int m, int W, int H) const {
        Rect r{ std::max(0, x0 - m), std::max(0, y0 - m), std::min(W, x1 + m), std::min(H, y1 + m) };
        return r;
    }
    void add(int x, int y) {
        if (empty()) { x0 = x; y0 = y; x1 = x + 1; y1 = y + 1; return; }
        x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1);
    }
    void add(const Rect& o) {
        if (o.empty()) return;
        if (empty()) { *this = o; return; }
        x0 = std::min(x0, o.x0); y0 = std::min(y0, o.y0); x1 = std::max(x1, o.x1); y1 = std::max(y1, o.y1);
    }
    bool overlaps(const Rect& o) const { return !(o.x0 >= x1 || o.x1 <= x0 || o.y0 >= y1 || o.y1 <= y0); }
};

// Exact squared Euclidean distance transform (Felzenszwalb) of seed!=0 inside
// a w x h buffer. d2 = 0 on seeds.
inline void edt1d(const float* f, int n, float* d, int* v, double* z) {
    int k = 0; v[0] = 0; z[0] = -1e300; z[1] = 1e300;
    for (int q = 1; q < n; ++q) {
        double s = (((double)f[q] + (double)q * q) - ((double)f[v[k]] + (double)v[k] * v[k])) / (2.0 * (q - v[k]));
        while (s <= z[k]) {
            --k;
            s = (((double)f[q] + (double)q * q) - ((double)f[v[k]] + (double)v[k] * v[k])) / (2.0 * (q - v[k]));
        }
        ++k; v[k] = q; z[k] = s; z[k + 1] = 1e300;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < (double)q) ++k;
        const float dq = (float)(q - v[k]);
        d[q] = std::min(1e12f, dq * dq + f[v[k]]);
    }
}
inline void edt2(const uint8_t* seed, int w, int h, std::vector<float>& d2) {
    const float INF = 1e12f;
    d2.assign((size_t)w * h, INF);
    parallelRows(w, [&](int a, int b) {
        std::vector<float> f(h), d(h); std::vector<double> z(h + 1); std::vector<int> v(h);
        for (int x = a; x < b; ++x) {
            for (int y = 0; y < h; ++y) f[y] = seed[(size_t)y * w + x] ? 0.0f : INF;
            edt1d(f.data(), h, d.data(), v.data(), z.data());
            for (int y = 0; y < h; ++y) d2[(size_t)y * w + x] = d[y];
        }
    }, 16);
    parallelRows(h, [&](int a, int b) {
        std::vector<float> f(w), d(w); std::vector<double> z(w + 1); std::vector<int> v(w);
        for (int y = a; y < b; ++y) {
            float* r = &d2[(size_t)y * w];
            for (int x = 0; x < w; ++x) f[x] = r[x];
            edt1d(f.data(), w, d.data(), v.data(), z.data());
            for (int x = 0; x < w; ++x) r[x] = d[x];
        }
    }, 8);
}

// --------------------------------------------------------- detection -----
struct DetectOut {
    int lines = 0;
    float ext = 0;     // how far the outline reaches past the bright core
};

inline Rect searchArea(const Params& P, int W, int H) {
    const float l = clampf(std::min(P.areaLeft, P.areaRight), 0, 100), r = clampf(std::max(P.areaLeft, P.areaRight), 0, 100);
    const float t = clampf(std::min(P.areaTop, P.areaBottom), 0, 100), b = clampf(std::max(P.areaTop, P.areaBottom), 0, 100);
    Rect a{ (int)std::floor(W * l / 100.0f), (int)std::floor(H * t / 100.0f),
            (int)std::ceil(W * r / 100.0f), (int)std::ceil(H * b / 100.0f) };
    a.x0 = std::max(0, a.x0); a.y0 = std::max(0, a.y0); a.x1 = std::min(W, a.x1); a.y1 = std::min(H, a.y1);
    return a;
}

// Marks subtitle pixels (255) into hole (full frame W*H, must be pre-sized).
inline DetectOut detectSubs(const Img& im, int W, int H, const Params& P, std::vector<uint8_t>& hole) {
    DetectOut out;
    const Rect A = searchArea(P, W, H);
    if (A.w() < 8 || A.h() < 8) return out;
    const int aw = A.w(), ah = A.h();
    const float s = saturate(P.sensitivity / 100.0f), t = saturate(P.tolerance / 100.0f);
    const float minS = std::max(1.0f, P.minStroke), maxS = std::max(minS + 1.0f, P.maxStroke);
    const int Ythr = (int)(215.0f - 70.0f * s);
    const int edgeDelta = (int)(70.0f - 30.0f * s);
    const int darkThr = (int)(70.0f + 60.0f * s);
    const int maxChroma = (int)(30.0f + 90.0f * t);
    const int custTol = (int)(45.0f + 180.0f * t);
    const int Lmax = (int)std::ceil(maxS) + 2;
    const int Omax = 3 + (int)std::ceil(maxS * 0.5f);
    const int runCap = std::max(2, (int)std::ceil(maxS * 0.6f));

    std::vector<uint8_t> Y((size_t)aw * ah), col((size_t)aw * ah);
    parallelRows(ah, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            const PF_Pixel* r = im.row(A.y0 + y) + A.x0;
            for (int x = 0; x < aw; ++x) {
                const PF_Pixel& p = r[x];
                const int L = lumaOf(p);
                Y[(size_t)y * aw + x] = (uint8_t)L;
                bool ok = false;
                const int mx = std::max(p.red, std::max(p.green, p.blue)), mn = std::min(p.red, std::min(p.green, p.blue));
                switch (P.colour) {
                    case COL_WHITE: ok = L >= Ythr && (mx - mn) <= maxChroma; break;
                    case COL_YELLOW: {
                        if (mx >= Ythr + 10 && mx > 0 && p.blue < p.red && p.blue < p.green) {
                            const float sat = (float)(mx - mn) / (float)mx;
                            const float rg = (float)(p.red - p.blue), gg = (float)(p.green - p.blue);
                            // hue: 60deg at rg==gg, 30deg at gg == rg/2
                            const float hue = 60.0f * gg / std::max(1.0f, rg);
                            const bool greenish = p.green > p.red;
                            const float hueDeg = greenish ? 120.0f - 60.0f * rg / std::max(1.0f, gg) : hue;
                            ok = sat >= 0.35f - 0.2f * t && hueDeg >= 35.0f - 20.0f * t && hueDeg <= 72.0f + 20.0f * t;
                        }
                    } break;
                    case COL_BRIGHT: ok = L >= Ythr; break;
                    default: {
                        const int d = std::abs(p.red - P.custom[0]) + std::abs(p.green - P.custom[1]) + std::abs(p.blue - P.custom[2]);
                        ok = d <= custTol;
                    } break;
                }
                col[(size_t)y * aw + x] = ok ? 1 : 0;
            }
        }
    });

    // stroke test: two opposite edges within the stroke range, then (optionally)
    // the dark outline just past each edge.
    std::vector<uint8_t> core((size_t)aw * ah, 0);
    std::vector<uint8_t> extv((size_t)aw * ah, 0);   // 0 = none, else ext+1
    static const int DIRS[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
    parallelRows(ah, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            for (int x = 0; x < aw; ++x) {
                const size_t i = (size_t)y * aw + x;
                if (!col[i]) continue;
                const int Yp = Y[i];
                const int edgeY = Yp - edgeDelta;
                const int darkY = std::min(darkThr, Yp / 2);
                for (int d = 0; d < 4; ++d) {
                    int ext[2] = { 0, 0 };
                    int steps[2] = { 0, 0 };
                    bool ok = true;
                    for (int sgn = 0; sgn < 2 && ok; ++sgn) {
                        const int dx = sgn ? -DIRS[d][0] : DIRS[d][0], dy = sgn ? -DIRS[d][1] : DIRS[d][1];
                        int e = 0;
                        for (int k = 1; k <= Lmax; ++k) {
                            const int xx = x + dx * k, yy = y + dy * k;
                            if (xx < 0 || yy < 0 || xx >= aw || yy >= ah) break;
                            if (Y[(size_t)yy * aw + xx] < edgeY) { e = k; break; }
                        }
                        if (!e) { ok = false; break; }
                        steps[sgn] = e;
                        if (P.outline) {
                            int dk = 0;
                            for (int k = e; k <= e + Omax; ++k) {
                                const int xx = x + dx * k, yy = y + dy * k;
                                if (xx < 0 || yy < 0 || xx >= aw || yy >= ah) break;
                                if (Y[(size_t)yy * aw + xx] < darkY) { dk = k; break; }
                            }
                            if (!dk) { ok = false; break; }
                            // outline thickness: the run stays near its own darkest value
                            // (a dark background next to the outline does not count)
                            int run = 0, mnY = 255;
                            for (int k = dk; k < dk + runCap; ++k) {
                                const int xx = x + dx * k, yy = y + dy * k;
                                if (xx < 0 || yy < 0 || xx >= aw || yy >= ah) break;
                                const int Yk = Y[(size_t)yy * aw + xx];
                                if (Yk >= darkY + 25) break;
                                mnY = std::min(mnY, Yk);
                                if (Yk > mnY + 35) break;
                                ++run;
                            }
                            ext[sgn] = (dk - e) + run;
                        } else {
                            ext[sgn] = 1;
                        }
                    }
                    if (!ok) continue;
                    const float len = (d < 2) ? 1.0f : 1.41421f;
                    const float width = (float)(steps[0] + steps[1] - 1) * len;
                    if (width < minS * 0.75f || width > maxS + 1.0f) continue;
                    core[i] = 1;
                    if (d < 2) extv[i] = (uint8_t)(1 + std::min(250, std::max(ext[0], ext[1])));
                    break;
                }
            }
        }
    });

    // connected components (8-conn) of the core
    std::vector<int> lab((size_t)aw * ah, -1);
    std::vector<int> parent;
    auto findr = [&](int a) { while (parent[a] != a) { parent[a] = parent[parent[a]]; a = parent[a]; } return a; };
    auto unite = [&](int a, int b) { a = findr(a); b = findr(b); if (a != b) { if (a < b) parent[b] = a; else parent[a] = b; } };
    for (int y = 0; y < ah; ++y) {
        for (int x = 0; x < aw; ++x) {
            const size_t i = (size_t)y * aw + x;
            if (!core[i]) continue;
            int best = -1;
            const int nb[4][2] = { { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
            for (auto& n : nb) {
                const int xx = x + n[0], yy = y + n[1];
                if (xx < 0 || yy < 0 || xx >= aw) continue;
                const int l = lab[(size_t)yy * aw + xx];
                if (l < 0) continue;
                if (best < 0) best = l; else unite(best, l);
            }
            if (best < 0) { best = (int)parent.size(); parent.push_back(best); }
            lab[i] = best;
        }
    }
    if (parent.empty()) return out;
    struct Comp { int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1, n = 0; int line = -1; bool letter = false; };
    std::vector<int> root(parent.size());
    int nc = 0;
    std::vector<int> remap(parent.size(), -1);
    for (size_t k = 0; k < parent.size(); ++k) { const int r = findr((int)k); if (remap[r] < 0) remap[r] = nc++; root[k] = remap[r]; }
    std::vector<Comp> C((size_t)nc);
    for (int y = 0; y < ah; ++y) for (int x = 0; x < aw; ++x) {
        int& l = lab[(size_t)y * aw + x];
        if (l < 0) continue;
        l = root[(size_t)l];
        Comp& c = C[(size_t)l];
        c.x0 = std::min(c.x0, x); c.x1 = std::max(c.x1, x); c.y0 = std::min(c.y0, y); c.y1 = std::max(c.y1, y); ++c.n;
    }
    // leak: share of a component's border that touches bright-but-not-stroke pixels.
    // Letters are walled in by their edge/outline; a white strip of a coat or a
    // highlight runs on into a wide bright area.
    std::vector<int> leak((size_t)nc, 0), bord((size_t)nc, 0);
    for (int y = 0; y < ah; ++y) for (int x = 0; x < aw; ++x) {
        const int l = lab[(size_t)y * aw + x];
        if (l < 0) continue;
        const int nb4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (auto& n : nb4) {
            const int xx = x + n[0], yy = y + n[1];
            if (xx < 0 || yy < 0 || xx >= aw || yy >= ah) continue;
            const size_t j = (size_t)yy * aw + xx;
            if (core[j]) continue;
            ++bord[(size_t)l];
            if (col[j] && Y[j] >= Y[(size_t)y * aw + x] - edgeDelta / 2) ++leak[(size_t)l];
        }
    }
    const float maxLetterH = std::min((float)ah, maxS * 10.0f);
    std::vector<int> letters;
    for (int k = 0; k < nc; ++k) {
        Comp& c = C[(size_t)k];
        const int cw = c.x1 - c.x0 + 1, ch = c.y1 - c.y0 + 1;
        if (c.n < std::max(4, (int)(minS * minS))) continue;
        if (ch < std::max(3.0f, 2.0f * minS) || ch > maxLetterH) continue;
        if (cw > maxS * 30.0f) continue;
        if ((float)c.n / (float)(cw * ch) < 0.06f) continue;
        if (bord[(size_t)k] > 0 && (float)leak[(size_t)k] > 0.22f * (float)bord[(size_t)k]) continue;
        c.letter = true;
        letters.push_back(k);
    }
    std::sort(letters.begin(), letters.end(), [&](int a, int b) { return C[(size_t)a].x0 < C[(size_t)b].x0; });
    std::vector<int> lp(letters.size());
    for (size_t i = 0; i < lp.size(); ++i) lp[i] = (int)i;
    std::function<int(int)> lf = [&](int a) { while (lp[(size_t)a] != a) { lp[(size_t)a] = lp[(size_t)lp[(size_t)a]]; a = lp[(size_t)a]; } return a; };
    float maxH = 0;
    for (int k : letters) maxH = std::max(maxH, (float)(C[(size_t)k].y1 - C[(size_t)k].y0 + 1));
    for (size_t i = 0; i < letters.size(); ++i) {
        const Comp& a = C[(size_t)letters[i]];
        const float ha = (float)(a.y1 - a.y0 + 1);
        for (size_t j = i + 1; j < letters.size(); ++j) {
            const Comp& b = C[(size_t)letters[j]];
            if ((float)b.x0 > (float)a.x1 + 1.6f * maxH) break;
            const float hb = (float)(b.y1 - b.y0 + 1);
            const float gap = (float)(b.x0 - a.x1);
            if (gap > 1.6f * std::max(ha, hb)) continue;
            const float ov = (float)(std::min(a.y1, b.y1) - std::max(a.y0, b.y0) + 1);
            if (ov < 0.35f * std::min(ha, hb)) continue;
            if (std::max(ha, hb) > 3.5f * std::min(ha, hb)) continue;
            const int ra = lf((int)i), rb = lf((int)j);
            if (ra != rb) lp[(size_t)std::max(ra, rb)] = std::min(ra, rb);
        }
    }
    struct Line { Rect r; int n = 0; std::vector<float> hs; };
    std::vector<Line> L(letters.size());
    for (size_t i = 0; i < letters.size(); ++i) {
        const Comp& c = C[(size_t)letters[i]];
        Line& l = L[(size_t)lf((int)i)];
        l.r.add(Rect{ c.x0, c.y0, c.x1 + 1, c.y1 + 1 });
        ++l.n; l.hs.push_back((float)(c.y1 - c.y0 + 1));
    }
    std::vector<uint8_t> keep((size_t)nc, 0);
    std::vector<Rect> lineRects;
    for (size_t i = 0; i < L.size(); ++i) {
        Line& l = L[i];
        if (l.n < 2) continue;
        std::sort(l.hs.begin(), l.hs.end());
        const float mh = l.hs[l.hs.size() / 2];
        if (!(l.n >= 3 || (float)l.r.w() >= 2.0f * mh)) continue;
        SUBERA_LOG("line: %d letters, box %d,%d-%d,%d, median h %.0f", l.n, l.r.x0 + A.x0, l.r.y0 + A.y0, l.r.x1 + A.x0, l.r.y1 + A.y0, mh);
        Rect e = l.r;
        e.y0 -= (int)(0.3f * mh); e.y1 += (int)(0.3f * mh);
        e.x0 -= (int)(1.0f * mh); e.x1 += (int)(1.0f * mh);
        lineRects.push_back(e);
    }
    out.lines = (int)lineRects.size();
    if (lineRects.empty()) return out;
    // keep every core component that sits inside a line band (dots, commas, accents too)
    for (int k = 0; k < nc; ++k) {
        const Comp& c = C[(size_t)k];
        for (const Rect& e : lineRects) {
            if (c.x0 >= e.x0 && c.x1 < e.x1 && c.y0 >= e.y0 && c.y1 < e.y1) { keep[(size_t)k] = 1; break; }
        }
    }
    // outline reach: median over kept pixels
    std::vector<int> hist(256, 0);
    int hn = 0;
    for (size_t i = 0; i < lab.size(); ++i) {
        if (lab[i] >= 0 && keep[(size_t)lab[i]] && extv[i]) { ++hist[extv[i] - 1]; ++hn; }
    }
    float ext = 1.0f;
    if (hn > 0) {
        int acc = 0;
        for (int v = 0; v < 256; ++v) { acc += hist[v]; if (acc * 5 >= hn * 2) { ext = (float)v; break; } }
    }
    if (!P.outline) ext = 1.0f;
    ext = clampf(ext, 1.0f, maxS);
    out.ext = ext;
    const float R = ext + 1.5f + std::max(0.0f, P.grow);
    const int Ri = (int)std::ceil(R) + 1;
    // dilate kept core by R (exact Euclidean) inside the area grown by R
    const Rect G = A.grown(Ri, W, H);
    const int gw = G.w(), gh = G.h();
    std::vector<uint8_t> seed((size_t)gw * gh, 0);
    for (int y = 0; y < ah; ++y) for (int x = 0; x < aw; ++x) {
        const int l = lab[(size_t)y * aw + x];
        if (l >= 0 && keep[(size_t)l]) seed[(size_t)(y + A.y0 - G.y0) * gw + (x + A.x0 - G.x0)] = 1;
    }
    std::vector<float> d2;
    edt2(seed.data(), gw, gh, d2);
    const float R2 = R * R;
    for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x)
        if (d2[(size_t)y * gw + x] <= R2) hole[(size_t)(y + G.y0) * W + (x + G.x0)] = 255;
    return out;
}

inline bool boxActive(const Params& P) { return (P.mode == MODE_BOX || P.mode == MODE_BOTH) && P.boxW >= 1 && P.boxH >= 1; }
inline bool subsActive(const Params& P) { return P.mode == MODE_SUBS || P.mode == MODE_BOTH; }

inline Rect boxRect(const Params& P, int W, int H) {
    Rect r{ (int)std::floor(P.boxCx - P.boxW * 0.5f), (int)std::floor(P.boxCy - P.boxH * 0.5f),
            (int)std::ceil(P.boxCx + P.boxW * 0.5f), (int)std::ceil(P.boxCy + P.boxH * 0.5f) };
    r.x0 = std::max(0, r.x0); r.y0 = std::max(0, r.y0); r.x1 = std::min(W, r.x1); r.y1 = std::min(H, r.y1);
    return r;
}

// full hole for a frame: subtitles + box
inline DetectOut buildHole(const Img& im, int W, int H, const Params& P, std::vector<uint8_t>& hole) {
    hole.assign((size_t)W * H, 0);
    DetectOut d;
    if (subsActive(P)) d = detectSubs(im, W, H, P, hole);
    if (boxActive(P)) {
        const Rect b = boxRect(P, W, H);
        for (int y = b.y0; y < b.y1; ++y) std::memset(&hole[(size_t)y * W + b.x0], 255, (size_t)std::max(0, b.w()));
    }
    return d;
}

// ------------------------------------------------------------ motion -----
struct LumaPyr {
    std::vector<std::vector<uint8_t>> Y, M;   // M: 1 = excluded
    std::vector<int> w, h;
};
inline void buildPyr(const Img& im, int W, int H, const std::vector<uint8_t>& hole, LumaPyr& P) {
    P.Y.clear(); P.M.clear(); P.w.clear(); P.h.clear();
    std::vector<uint8_t> y0((size_t)W * H), m0((size_t)W * H);
    parallelRows(H, [&](int a, int b) {
        for (int y = a; y < b; ++y) {
            const PF_Pixel* r = im.row(y);
            for (int x = 0; x < W; ++x) {
                y0[(size_t)y * W + x] = (uint8_t)lumaOf(r[x]);
                m0[(size_t)y * W + x] = hole[(size_t)y * W + x] ? 1 : 0;
            }
        }
    });
    P.Y.push_back(std::move(y0)); P.M.push_back(std::move(m0)); P.w.push_back(W); P.h.push_back(H);
    while (P.w.back() > 200 && P.h.back() > 60) {
        const int pw = P.w.back(), ph = P.h.back(), nw = pw / 2, nh = ph / 2;
        std::vector<uint8_t> ny((size_t)nw * nh), nm((size_t)nw * nh);
        const auto& py = P.Y.back(); const auto& pm = P.M.back();
        for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x) {
            const size_t a = (size_t)(2 * y) * pw + 2 * x, b = a + pw;
            ny[(size_t)y * nw + x] = (uint8_t)((py[a] + py[a + 1] + py[b] + py[b + 1] + 2) >> 2);
            nm[(size_t)y * nw + x] = (pm[a] | pm[a + 1] | pm[b] | pm[b + 1]);
        }
        P.Y.push_back(std::move(ny)); P.M.push_back(std::move(nm)); P.w.push_back(nw); P.h.push_back(nh);
    }
}
// mean |dY| over unmasked overlap of cur(p) vs nb(p+s); step = pixel subsampling
inline float shiftCost(const LumaPyr& A, const LumaPyr& B, int l, int sx, int sy, int step, const Rect* roi = nullptr) {
    const int w = A.w[(size_t)l], h = A.h[(size_t)l];
    int x0 = std::max(0, -sx), x1 = std::min(w, w - sx), y0 = std::max(0, -sy), y1 = std::min(h, h - sy);
    if (roi) { x0 = std::max(x0, roi->x0); x1 = std::min(x1, roi->x1); y0 = std::max(y0, roi->y0); y1 = std::min(y1, roi->y1); }
    if (x1 <= x0 || y1 <= y0) return 1e9f;
    const uint8_t* ay = A.Y[(size_t)l].data(); const uint8_t* am = A.M[(size_t)l].data();
    const uint8_t* by = B.Y[(size_t)l].data(); const uint8_t* bm = B.M[(size_t)l].data();
    long long sum = 0, n = 0;
    for (int y = y0; y < y1; y += step) {
        const size_t ra = (size_t)y * w, rb = (size_t)(y + sy) * w + sx;
        for (int x = x0; x < x1; x += step) {
            if (am[ra + x] | bm[rb + x]) continue;
            sum += std::abs((int)ay[ra + x] - (int)by[rb + x]);
            ++n;
        }
    }
    const long long total = (long long)((x1 - x0 + step - 1) / step) * ((y1 - y0 + step - 1) / step);
    if (n < 16 || n * 5 < total) return 1e9f;
    return (float)sum / (float)n;
}
struct Motion { float dx = 0, dy = 0, cost = 1e9f; };
inline Motion globalMotion(const LumaPyr& A, const LumaPyr& B, int maxShiftFull) {
    const int L = (int)A.w.size() - 1;
    const int R = std::max(2, (maxShiftFull >> L) + 1);
    const int n = 2 * R + 1;
    std::vector<float> cost((size_t)n * n, 1e9f);
    parallelRows(n * n, [&](int a, int b) {
        for (int i = a; i < b; ++i) {
            const int sx = i % n - R, sy = i / n - R;
            cost[(size_t)i] = shiftCost(A, B, L, sx, sy, 1) + 0.02f * std::sqrt((float)(sx * sx + sy * sy));
        }
    }, 4);
    int bi = (int)(std::min_element(cost.begin(), cost.end()) - cost.begin());
    int sx = bi % n - R, sy = bi / n - R;
    for (int l = L - 1; l >= 0; --l) {
        sx *= 2; sy *= 2;
        const int step = (l == 0) ? 2 : 1;
        float best = 1e9f; int bx = sx, by = sy;
        float c9[9];
        parallelRows(9, [&](int a, int b) { for (int i = a; i < b; ++i) c9[i] = shiftCost(A, B, l, sx + i % 3 - 1, sy + i / 3 - 1, step); }, 1);
        for (int i = 0; i < 9; ++i) if (c9[i] < best) { best = c9[i]; bx = sx + i % 3 - 1; by = sy + i / 3 - 1; }
        sx = bx; sy = by;
    }
    Motion m;
    m.cost = shiftCost(A, B, 0, sx, sy, 2);
    m.dx = (float)sx; m.dy = (float)sy;
    // sub-pixel: parabola through the neighbours
    const float cx0 = shiftCost(A, B, 0, sx - 1, sy, 2), cx1 = shiftCost(A, B, 0, sx + 1, sy, 2);
    const float cy0 = shiftCost(A, B, 0, sx, sy - 1, 2), cy1 = shiftCost(A, B, 0, sx, sy + 1, 2);
    auto para = [](float a, float b, float c) { const float den = a - 2 * b + c; return (den > 1e-4f && a < 1e8f && c < 1e8f) ? clampf(0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f; };
    m.dx += para(cx0, m.cost, cx1);
    m.dy += para(cy0, m.cost, cy1);
    return m;
}

// --------------------------------------------------------- smooth fill ---
// push-pull fill of hole (hole!=0) in a float RGB buffer, then Laplace relaxation
inline void smoothFill(std::vector<float>& img, int w, int h, const std::vector<uint8_t>& hole, int relax = 40) {
    struct Lv { int w, h; std::vector<float> c, wt; };
    std::vector<Lv> lv(1);
    lv[0].w = w; lv[0].h = h; lv[0].c.assign((size_t)w * h * 3, 0); lv[0].wt.assign((size_t)w * h, 0);
    for (size_t i = 0; i < (size_t)w * h; ++i) if (!hole[i]) { lv[0].wt[i] = 1; for (int c = 0; c < 3; ++c) lv[0].c[i * 3 + c] = img[i * 3 + c]; }
    while (lv.back().w > 1 || lv.back().h > 1) {
        const Lv& p = lv.back();
        Lv n; n.w = (p.w + 1) / 2; n.h = (p.h + 1) / 2;
        n.c.assign((size_t)n.w * n.h * 3, 0); n.wt.assign((size_t)n.w * n.h, 0);
        for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) {
            const size_t i = (size_t)y * p.w + x, o = (size_t)(y / 2) * n.w + x / 2;
            n.wt[o] += p.wt[i];
            for (int c = 0; c < 3; ++c) n.c[o * 3 + c] += p.c[i * 3 + c] * p.wt[i];
        }
        for (size_t o = 0; o < (size_t)n.w * n.h; ++o) {
            if (n.wt[o] > 0) for (int c = 0; c < 3; ++c) n.c[o * 3 + c] /= n.wt[o];
            n.wt[o] = std::min(1.0f, n.wt[o]);
        }
        lv.push_back(std::move(n));
        if (lv.size() > 24) break;
    }
    for (int l = (int)lv.size() - 2; l >= 0; --l) {
        Lv& f = lv[(size_t)l]; const Lv& c = lv[(size_t)l + 1];
        for (int y = 0; y < f.h; ++y) for (int x = 0; x < f.w; ++x) {
            const size_t i = (size_t)y * f.w + x;
            if (f.wt[i] >= 1.0f) continue;
            const float fx = clampf((x - 0.5f) * 0.5f, 0, (float)(c.w - 1)), fy = clampf((y - 0.5f) * 0.5f, 0, (float)(c.h - 1));
            const int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, c.w - 1), y1 = std::min(y0 + 1, c.h - 1);
            const float ax = fx - x0, ay = fy - y0;
            for (int k = 0; k < 3; ++k) {
                const float up = lerpf(lerpf(c.c[((size_t)y0 * c.w + x0) * 3 + k], c.c[((size_t)y0 * c.w + x1) * 3 + k], ax),
                                       lerpf(c.c[((size_t)y1 * c.w + x0) * 3 + k], c.c[((size_t)y1 * c.w + x1) * 3 + k], ax), ay);
                f.c[i * 3 + k] = f.c[i * 3 + k] * f.wt[i] + up * (1.0f - f.wt[i]);
            }
        }
    }
    for (size_t i = 0; i < (size_t)w * h; ++i) if (hole[i]) for (int c = 0; c < 3; ++c) img[i * 3 + c] = lv[0].c[i * 3 + c];
    // relaxation (Gauss-Seidel) on hole pixels
    std::vector<int> hp;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (hole[(size_t)y * w + x]) hp.push_back(y * w + x);
    for (int it = 0; it < relax; ++it) {
        for (int idx : hp) {
            const int x = idx % w, y = idx / w;
            float s[3] = { 0, 0, 0 }; int n = 0;
            const int nb[4] = { x > 0 ? idx - 1 : -1, x < w - 1 ? idx + 1 : -1, y > 0 ? idx - w : -1, y < h - 1 ? idx + w : -1 };
            for (int q : nb) if (q >= 0) { for (int c = 0; c < 3; ++c) s[c] += img[(size_t)q * 3 + c]; ++n; }
            if (n) for (int c = 0; c < 3; ++c) img[(size_t)idx * 3 + c] = s[c] / n;
        }
    }
}

// ------------------------------------------------------- patch fill ------
struct PMLevel {
    int w = 0, h = 0;
    std::vector<float> img;      // RGB
    std::vector<uint8_t> hole;
};

// test hook: called with each level after it is solved (nullptr in the plugin)
inline std::function<void(int, const PMLevel&)>& pmHook() { static std::function<void(int, const PMLevel&)> h; return h; }


inline uint32_t xorshift(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

// Multi-scale PatchMatch completion of hole pixels inside img (float RGB, w x h).
// refine > 0: single-scale polish of an existing fill (no pyramid, no smooth
// init) with that many EM iterations.
inline void patchFill(std::vector<float>& img0, int w0, int h0, const std::vector<uint8_t>& hole0,
                      int patch, int radius, uint32_t seed, int refine = 0) {
    const int r = std::max(1, patch / 2);
    const int P = 2 * r + 1;
    // levels
    std::vector<PMLevel> L(1);
    L[0].w = w0; L[0].h = h0; L[0].img = img0; L[0].hole = hole0;
    {
        std::vector<uint8_t> inv(hole0.size());
        for (size_t i = 0; i < hole0.size(); ++i) inv[i] = hole0[i] ? 0 : 1;
        std::vector<float> d2; edt2(inv.data(), w0, h0, d2);
        float dmax = 0; for (size_t i = 0; i < d2.size(); ++i) if (hole0[i]) dmax = std::max(dmax, d2[i]);
        dmax = std::sqrt(dmax);
        int nl = 1;
        float d = dmax;
        while (!refine && d > (float)r * 1.5f && nl < 6) {
            const PMLevel& p = L.back();
            if (p.w / 2 < 3 * P || p.h / 2 < 3 * P) break;
            PMLevel n; n.w = p.w / 2; n.h = p.h / 2;
            n.img.assign((size_t)n.w * n.h * 3, 0); n.hole.assign((size_t)n.w * n.h, 0);
            for (int y = 0; y < n.h; ++y) for (int x = 0; x < n.w; ++x) {
                float s[3] = { 0, 0, 0 }; int k = 0; uint8_t hh = 0;
                for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
                    const size_t q = (size_t)(2 * y + j) * p.w + (2 * x + i);
                    if (p.hole[q]) { hh = 1; continue; }
                    for (int c = 0; c < 3; ++c) s[c] += p.img[q * 3 + c];
                    ++k;
                }
                const size_t o = (size_t)y * n.w + x;
                n.hole[o] = (hh || k == 0) ? 1 : 0;
                if (k) for (int c = 0; c < 3; ++c) n.img[o * 3 + c] = s[c] / k;
            }
            L.push_back(std::move(n));
            ++nl; d *= 0.5f;
        }
    }
    const int NL = (int)L.size();
    struct NN { int sx, sy; float d; };
    std::vector<NN> nnfPrev; int pw = 0, ph = 0; int Rprev = 0;

    for (int l = NL - 1; l >= 0; --l) {
        PMLevel& V = L[(size_t)l];
        const int w = V.w, h = V.h;
        // window grows by 2x per finer level so upsampled matches stay inside it
        const int R = (l == NL - 1) ? std::max(3 * P, radius >> l) : std::max(radius >> l, 2 * Rprev);
        Rprev = R;
        // valid sources: full patch in bounds and hole-free (integral image)
        std::vector<int> ii((size_t)(w + 1) * (h + 1), 0);
        for (int y = 0; y < h; ++y) { int rs = 0; for (int x = 0; x < w; ++x) { rs += V.hole[(size_t)y * w + x] ? 1 : 0; ii[(size_t)(y + 1) * (w + 1) + x + 1] = ii[(size_t)y * (w + 1) + x + 1] + rs; } }
        auto holeCount = [&](int x0, int y0, int x1, int y1) { return ii[(size_t)y1 * (w + 1) + x1] - ii[(size_t)y0 * (w + 1) + x1] - ii[(size_t)y1 * (w + 1) + x0] + ii[(size_t)y0 * (w + 1) + x0]; };
        std::vector<uint8_t> valid((size_t)w * h, 0);
        for (int y = r; y < h - r; ++y) for (int x = r; x < w - r; ++x)
            valid[(size_t)y * w + x] = holeCount(x - r, y - r, x + r + 1, y + r + 1) == 0 ? 1 : 0;
        // targets: centres whose patch overlaps the hole (centre clamped inside)
        std::vector<int> tIdx((size_t)w * h, -1);
        std::vector<int> tx, ty;
        for (int y = r; y < h - r; ++y) for (int x = r; x < w - r; ++x) {
            if (holeCount(x - r, y - r, x + r + 1, y + r + 1) > 0) { tIdx[(size_t)y * w + x] = (int)tx.size(); tx.push_back(x); ty.push_back(y); }
        }
        const int NT = (int)tx.size();
        if (NT == 0) continue;
        // confidence from distance into the hole
        std::vector<float> conf((size_t)w * h, 1.0f);
        {
            std::vector<uint8_t> known((size_t)w * h); for (size_t i = 0; i < known.size(); ++i) known[i] = V.hole[i] ? 0 : 1;
            std::vector<float> d2; edt2(known.data(), w, h, d2);
            for (size_t i = 0; i < conf.size(); ++i) if (V.hole[i]) conf[i] = std::pow(1.3f, -std::sqrt(d2[i]));
        }
        if (l == NL - 1 && !refine) smoothFill(V.img, w, h, V.hole, 30);

        float* im = V.img.data();
        const uint8_t* ho = V.hole.data();
        auto dist = [&](int cx, int cy, int sx, int sy, float best) {
            float s = 0;
            for (int j = -r; j <= r; ++j) {
                const float* a = im + ((size_t)(cy + j) * w + (cx - r)) * 3;
                const float* b = im + ((size_t)(sy + j) * w + (sx - r)) * 3;
                const uint8_t* hh = ho + (size_t)(cy + j) * w + (cx - r);
                for (int i = 0; i < P; ++i) {
                    const float d0 = a[i * 3] - b[i * 3], d1 = a[i * 3 + 1] - b[i * 3 + 1], d2 = a[i * 3 + 2] - b[i * 3 + 2];
                    s += (d0 * d0 + d1 * d1 + d2 * d2) * (hh[i] ? 0.6f : 1.0f);
                }
                if (s >= best) return s;
            }
            return s;
        };
        auto inWin = [&](int t, int sx, int sy) {
            return sx >= r && sy >= r && sx < w - r && sy < h - r && std::abs(sx - tx[(size_t)t]) <= R && std::abs(sy - ty[(size_t)t]) <= R && valid[(size_t)sy * w + sx];
        };
        std::vector<NN> nnf((size_t)NT);
        // init
        parallelRows(NT, [&](int a, int b) {
            uint32_t rs = seed * 2654435761u + (uint32_t)a * 97u + (uint32_t)l * 7919u + 1u;
            for (int t = a; t < b; ++t) {
                NN n{ -1, -1, 1e30f };
                const int cx = tx[(size_t)t], cy = ty[(size_t)t];
                if (!nnfPrev.empty()) {
                    const int px = std::min(pw - 1, cx / 2), py = std::min(ph - 1, cy / 2);
                    // nearest coarse target
                    // nnfPrev is indexed per coarse pixel (dense map)
                    const NN& c = nnfPrev[(size_t)py * pw + px];
                    if (c.sx >= 0) {
                        const int sx = c.sx * 2 + (cx - px * 2), sy = c.sy * 2 + (cy - py * 2);
                        if (inWin(t, sx, sy)) n = { sx, sy, 0 };
                    }
                }
                for (int tries = 0; n.sx < 0 && tries < 64; ++tries) {
                    const int sx = cx + (int)(xorshift(rs) % (uint32_t)(2 * R + 1)) - R;
                    const int sy = cy + (int)(xorshift(rs) % (uint32_t)(2 * R + 1)) - R;
                    if (inWin(t, sx, sy)) n = { sx, sy, 0 };
                }
                if (n.sx < 0) {   // spiral search for any valid source
                    for (int rad = 1; rad <= R && n.sx < 0; ++rad)
                        for (int k = -rad; k <= rad && n.sx < 0; ++k) {
                            const int c4[4][2] = { { cx + k, cy - rad }, { cx + k, cy + rad }, { cx - rad, cy + k }, { cx + rad, cy + k } };
                            for (auto& q : c4) if (inWin(t, q[0], q[1])) { n = { q[0], q[1], 0 }; break; }
                        }
                }
                if (n.sx >= 0) n.d = dist(cx, cy, n.sx, n.sy, 1e30f);
                nnf[(size_t)t] = n;
            }
        }, 64);

        // finer levels refine the coarse structure locally instead of re-searching everything
        const int Rrand = (l == NL - 1) ? R : std::min(R, 2 * P);
        const int EM = refine ? refine : ((l == 0) ? 3 : (l == NL - 1 ? 6 : 4));
        const int PMI = 4;
        auto vote = [&](float sharp) {
            // sigma from the median distance
            std::vector<float> ds; ds.reserve((size_t)NT);
            for (const NN& n : nnf) if (n.sx >= 0) ds.push_back(n.d);
            if (ds.empty()) return;
            std::nth_element(ds.begin(), ds.begin() + ds.size() * 3 / 4, ds.end());
            const float sig2 = std::max(1.0f, ds[ds.size() * 3 / 4]) * sharp;
            parallelRows(h, [&](int a, int b) {
                for (int y = a; y < b; ++y) for (int x = 0; x < w; ++x) {
                    if (!ho[(size_t)y * w + x]) continue;
                    float acc[3] = { 0, 0, 0 }, ws = 0;
                    for (int j = -r; j <= r; ++j) {
                        const int cy = y + j; if (cy < 0 || cy >= h) continue;
                        for (int i = -r; i <= r; ++i) {
                            const int cx = x + i; if (cx < 0 || cx >= w) continue;
                            const int t = tIdx[(size_t)cy * w + cx];
                            if (t < 0) continue;
                            const NN& n = nnf[(size_t)t];
                            if (n.sx < 0) continue;
                            const float wt = std::exp(-n.d / (2.0f * sig2)) * conf[(size_t)cy * w + cx] + 1e-12f;
                            const float* s = im + ((size_t)(n.sy - j) * w + (n.sx - i)) * 3;
                            acc[0] += s[0] * wt; acc[1] += s[1] * wt; acc[2] += s[2] * wt; ws += wt;
                        }
                    }
                    if (ws > 0) { float* o = im + ((size_t)y * w + x) * 3; o[0] = acc[0] / ws; o[1] = acc[1] / ws; o[2] = acc[2] / ws; }
                }
            }, 4);
        };
        if (!nnfPrev.empty()) vote(1.0f);   // initial guess from the upsampled field

        for (int em = 0; em < EM; ++em) {
            // refresh distances against the current estimate
            parallelRows(NT, [&](int a, int b) { for (int t = a; t < b; ++t) { NN& n = nnf[(size_t)t]; if (n.sx >= 0) n.d = dist(tx[(size_t)t], ty[(size_t)t], n.sx, n.sy, 1e30f); } }, 256);
            for (int it = 0; it < PMI; ++it) {
                const bool fwd = (it & 1) == 0;
                // bands of rows; shift the band split on odd passes
                const int nb = std::max(1, std::min(16, (int)std::thread::hardware_concurrency()));
                const int band = std::max(8, (h + nb - 1) / nb);
                const int off = (it & 1) ? band / 2 : 0;
                std::vector<std::pair<int, int>> bands;
                for (int y = -off; y < h; y += band) bands.push_back({ std::max(0, y), std::min(h, y + band) });
                parallelRows((int)bands.size(), [&](int ba, int bb) {
                    for (int bi = ba; bi < bb; ++bi) {
                        const int y0 = bands[(size_t)bi].first, y1 = bands[(size_t)bi].second;
                        uint32_t rs = seed * 747796405u + (uint32_t)bi * 2891336453u + (uint32_t)(em * 31 + it) * 1013904223u + (uint32_t)l + 7u;
                        for (int yy = 0; yy < y1 - y0; ++yy) {
                            const int y = fwd ? y0 + yy : y1 - 1 - yy;
                            for (int xx = 0; xx < w; ++xx) {
                                const int x = fwd ? xx : w - 1 - xx;
                                const int t = tIdx[(size_t)y * w + x];
                                if (t < 0) continue;
                                NN& n = nnf[(size_t)t];
                                const int dxp = fwd ? -1 : 1;
                                // propagate horizontally
                                {
                                    const int nx = x + dxp;
                                    if (nx >= 0 && nx < w) {
                                        const int tn = tIdx[(size_t)y * w + nx];
                                        if (tn >= 0 && nnf[(size_t)tn].sx >= 0) {
                                            const int sx = nnf[(size_t)tn].sx - dxp, sy = nnf[(size_t)tn].sy;
                                            if ((sx != n.sx || sy != n.sy) && inWin(t, sx, sy)) {
                                                const float d = dist(x, y, sx, sy, n.d);
                                                if (d < n.d) n = { sx, sy, d };
                                            }
                                        }
                                    }
                                }
                                // propagate vertically (inside the band only)
                                {
                                    const int ny = y + dxp;
                                    if (ny >= y0 && ny < y1) {
                                        const int tn = tIdx[(size_t)ny * w + x];
                                        if (tn >= 0 && nnf[(size_t)tn].sx >= 0) {
                                            const int sx = nnf[(size_t)tn].sx, sy = nnf[(size_t)tn].sy - dxp;
                                            if ((sx != n.sx || sy != n.sy) && inWin(t, sx, sy)) {
                                                const float d = dist(x, y, sx, sy, n.d);
                                                if (d < n.d) n = { sx, sy, d };
                                            }
                                        }
                                    }
                                }
                                // random search around the current best
                                for (int rad = Rrand; rad >= 1; rad /= 2) {
                                    const int bx = n.sx >= 0 ? n.sx : x, by = n.sy >= 0 ? n.sy : y;
                                    const int sx = bx + (int)(xorshift(rs) % (uint32_t)(2 * rad + 1)) - rad;
                                    const int sy = by + (int)(xorshift(rs) % (uint32_t)(2 * rad + 1)) - rad;
                                    if (!inWin(t, sx, sy)) continue;
                                    const float d = dist(x, y, sx, sy, n.d);
                                    if (d < n.d) n = { sx, sy, d };
                                }
                            }
                        }
                    }
                }, 1);
            }
            vote(l == 0 && em == EM - 1 ? 0.35f : 1.0f);
        }
        if (pmHook()) pmHook()(l, V);
        // dense map for upsampling
        nnfPrev.assign((size_t)w * h, NN{ -1, -1, 0 });
        for (int t = 0; t < NT; ++t) nnfPrev[(size_t)ty[(size_t)t] * w + tx[(size_t)t]] = nnf[(size_t)t];
        // pixels that are not targets but inside the hole region: give them nearest target's field
        pw = w; ph = h;
        if (l > 0) {
            // upsample the image too: fill finer hole with the coarse result as a start (used if no NNF)
            PMLevel& F = L[(size_t)l - 1];
            for (int y = 0; y < F.h; ++y) for (int x = 0; x < F.w; ++x) {
                const size_t i = (size_t)y * F.w + x;
                if (!F.hole[i]) continue;
                const int cx = std::min(w - 1, x / 2), cy = std::min(h - 1, y / 2);
                for (int c = 0; c < 3; ++c) F.img[i * 3 + c] = V.img[((size_t)cy * w + cx) * 3 + c];
            }
        }
    }
    for (size_t i = 0; i < (size_t)w0 * h0; ++i) if (hole0[i]) for (int c = 0; c < 3; ++c) img0[i * 3 + c] = L[0].img[i * 3 + c];
}

// ---------------------------------------------------- exemplar fill -----
// Greedy exemplar completion (Criminisi priority: confidence x isophote
// strength, so lines and edges are carried into the hole first and flat areas
// grow in from the rim). Each step copies one whole source patch, so the
// result stays sharp. The best source is searched PatchMatch-style: offsets of
// neighbours already filled (coherence), random samples in the window, then a
// local hill-climb.
constexpr int   kEmPolish = 2;      // EM passes that polish the exemplar fill
constexpr float kCoherence = 0.7f;  // SSD bias for continuing a neighbour's source
inline void exemplarFill(std::vector<float>& img, int w, int h, const std::vector<uint8_t>& hole,
                         int patch, int radius, uint32_t seed, bool emGuide) {
    const int r = std::max(1, patch / 2), P = 2 * r + 1;
    if (w < P + 2 || h < P + 2) { smoothFill(img, w, h, hole, 20); return; }
    const size_t N = (size_t)w * h;
    std::vector<uint8_t> st(N);
    std::vector<float> conf(N);
    std::vector<int16_t> offx(N, 0), offy(N, 0);
    for (size_t i = 0; i < N; ++i) { st[i] = hole[i] ? 0 : 1; conf[i] = hole[i] ? 0.0f : 1.0f; }
    // valid source centres: whole patch original-known
    std::vector<int> ii((size_t)(w + 1) * (h + 1), 0);
    for (int y = 0; y < h; ++y) { int rs = 0; for (int x = 0; x < w; ++x) { rs += hole[(size_t)y * w + x] ? 1 : 0; ii[(size_t)(y + 1) * (w + 1) + x + 1] = ii[(size_t)y * (w + 1) + x + 1] + rs; } }
    std::vector<uint8_t> valid(N, 0);
    long long nValid = 0;
    for (int y = r; y < h - r; ++y) for (int x = r; x < w - r; ++x) {
        const int c = ii[(size_t)(y + r + 1) * (w + 1) + x + r + 1] - ii[(size_t)(y - r) * (w + 1) + x + r + 1] - ii[(size_t)(y + r + 1) * (w + 1) + x - r] + ii[(size_t)(y - r) * (w + 1) + x - r];
        if (!c) { valid[(size_t)y * w + x] = 1; ++nValid; }
    }
    if (!nValid) { smoothFill(img, w, h, hole, 20); return; }
    auto lum = [&](size_t i) { return 0.299f * img[i * 3] + 0.587f * img[i * 3 + 1] + 0.114f * img[i * 3 + 2]; };
    auto isFront = [&](int x, int y) {
        const size_t i = (size_t)y * w + x;
        if (st[i]) return false;
        return (x > 0 && st[i - 1]) || (x < w - 1 && st[i + 1]) || (y > 0 && st[i - w]) || (y < h - 1 && st[i + w]);
    };
    auto clampC = [&](int v, int n) { return std::min(n - 1 - r, std::max(r, v)); };
    auto patchConf = [&](int x, int y) {
        const int cx = clampC(x, w), cy = clampC(y, h);
        float c = 0;
        for (int j = -r; j <= r; ++j) { const float* cr = &conf[(size_t)(cy + j) * w + cx - r]; for (int i = 0; i < P; ++i) c += cr[i]; }
        return c / (float)(P * P);
    };
    auto priority = [&](int x, int y) {
        // fill-front normal from the known indicator
        float nx = 0, ny = 0;
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            const int xx = x + i, yy = y + j;
            if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
            const float k = st[(size_t)yy * w + xx] ? 1.0f : 0.0f;
            const float wx = (float)i * (j == 0 ? 2.0f : 1.0f), wy = (float)j * (i == 0 ? 2.0f : 1.0f);
            nx += k * wx; ny += k * wy;
        }
        const float nl = std::sqrt(nx * nx + ny * ny);
        float D = 0;
        if (nl > 1e-3f) {
            nx /= nl; ny /= nl;
            // strongest isophote among known pixels nearby
            float bg = 0, gx = 0, gy = 0;
            for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i) {
                const int xx = x + i, yy = y + j;
                if (xx < 1 || yy < 1 || xx >= w - 1 || yy >= h - 1) continue;
                const size_t q = (size_t)yy * w + xx;
                if (!st[q] || !st[q - 1] || !st[q + 1] || !st[q - w] || !st[q + w]) continue;
                const float ax = 0.5f * (lum(q + 1) - lum(q - 1)), ay = 0.5f * (lum(q + w) - lum(q - w));
                const float m = ax * ax + ay * ay;
                if (m > bg) { bg = m; gx = ax; gy = ay; }
            }
            D = std::fabs(-gy * nx + gx * ny) / 255.0f;
        }
        return patchConf(x, y) * (D * 0.5f + 0.02f);
    };
    struct HE { float p; int i; uint32_t v; bool operator<(const HE& o) const { return p < o.p; } };
    std::vector<uint32_t> ver(N, 0);
    std::vector<HE> heap;
    heap.reserve(N / 4 + 16);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (isFront(x, y)) heap.push_back({ priority(x, y), y * w + x, 0 });
    std::make_heap(heap.begin(), heap.end());
    uint32_t rs = seed * 2654435761u + 12345u;
    const int R = std::max(2 * P, radius);
    // Guide for the unknown part of a target patch (weight lam): it keeps a copy
    // from dragging a strong edge into an area whose surroundings say "flat".
    // Thin text holes: a push-pull fill. Solid boxes: the multi-scale PatchMatch
    // completion above, which lays out large areas coherently.
    const float lam = 1.0f;
    std::vector<float> guide = img;
    if (emGuide) patchFill(guide, w, h, hole, patch, radius, seed);
    else smoothFill(guide, w, h, hole, 20);
    auto ssd = [&](int cx, int cy, int sx, int sy, float best) {
        float s = 0;
        for (int j = -r; j <= r; ++j) {
            const size_t rt = (size_t)(cy + j) * w + (cx - r), rsrc = (size_t)(sy + j) * w + (sx - r);
            for (int i = 0; i < P; ++i) {
                const uint8_t k = st[rt + i];
                if (k == 3) continue;
                if (!k) {
                    const float* g = &guide[(rt + i) * 3]; const float* b = &img[(rsrc + i) * 3];
                    const float d0 = g[0] - b[0], d1 = g[1] - b[1], d2 = g[2] - b[2];
                    s += (d0 * d0 + d1 * d1 + d2 * d2) * lam;
                    continue;
                }
                const float* a = &img[(rt + i) * 3]; const float* b = &img[(rsrc + i) * 3];
                const float d0 = a[0] - b[0], d1 = a[1] - b[1], d2 = a[2] - b[2];
                s += (d0 * d0 + d1 * d1 + d2 * d2) * (k == 1 ? 1.0f : 0.7f);
            }
            if (s >= best) return s;
        }
        return s;
    };
    int steps = 0;
    const float COH = kCoherence;
    while (!heap.empty()) {
        std::pop_heap(heap.begin(), heap.end());
        const HE e = heap.back(); heap.pop_back();
        if (e.v != ver[(size_t)e.i] || st[(size_t)e.i]) continue;
        const int x = e.i % w, y = e.i / w;
        const int cx = clampC(x, w), cy = clampC(y, h);
        float best = 1e30f; int bx = -1, by = -1;
        // bias < 1 favours a candidate (used for coherent continuations)
        auto tryS = [&](int sx, int sy, float bias = 1.0f) {
            if (sx < r || sy < r || sx >= w - r || sy >= h - r) return;
            if (std::abs(sx - cx) > R || std::abs(sy - cy) > R) return;
            if (!valid[(size_t)sy * w + sx]) return;
            const float d = ssd(cx, cy, sx, sy, best / bias) * bias;
            if (d < best) { best = d; bx = sx; by = sy; }
        };
        // coherence: offsets used by filled pixels around
        int seen[16][2]; int ns = 0;
        for (int j = -r - 1; j <= r + 1 && ns < 16; ++j) for (int i = -r - 1; i <= r + 1 && ns < 16; ++i) {
            const int xx = cx + i, yy = cy + j;
            if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
            const size_t q = (size_t)yy * w + xx;
            if (st[q] != 2) continue;
            const int ox = offx[q], oy = offy[q];
            bool dup = false;
            for (int k = 0; k < ns; ++k) if (seen[k][0] == ox && seen[k][1] == oy) { dup = true; break; }
            if (dup) continue;
            seen[ns][0] = ox; seen[ns][1] = oy; ++ns;
            tryS(cx + ox, cy + oy, COH);
        }
        for (int k = 0; k < 120; ++k) {
            const int sx = cx + (int)(xorshift(rs) % (uint32_t)(2 * R + 1)) - R;
            const int sy = cy + (int)(xorshift(rs) % (uint32_t)(2 * R + 1)) - R;
            tryS(sx, sy);
        }
        if (bx < 0) {   // nothing valid sampled: scan the window coarsely
            for (int sy = cy - R; sy <= cy + R; sy += 3) for (int sx = cx - R; sx <= cx + R; sx += 3) tryS(sx, sy);
        }
        if (bx < 0) { st[(size_t)e.i] = 3; continue; }   // no source at all: smooth later
        for (int stepSz = 8; stepSz >= 1; stepSz /= 2) {
            for (int guard = 0; guard < 6; ++guard) {
                const int ox = bx, oy = by;
                static const int nb8[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 } };
                for (auto& n : nb8) tryS(ox + n[0] * stepSz, oy + n[1] * stepSz);
                if (bx == ox && by == oy) break;
            }
        }
        // copy the unknown part of the patch
        const float C = patchConf(x, y);
        for (int j = -r; j <= r; ++j) for (int i = -r; i <= r; ++i) {
            const size_t q = (size_t)(cy + j) * w + (cx + i);
            if (st[q]) continue;
            const size_t sq = (size_t)(by + j) * w + (bx + i);
            img[q * 3] = img[sq * 3]; img[q * 3 + 1] = img[sq * 3 + 1]; img[q * 3 + 2] = img[sq * 3 + 2];
            st[q] = 2; conf[q] = C; offx[q] = (int16_t)(bx - cx); offy[q] = (int16_t)(by - cy);
        }
        ++steps;
        // refresh the front around the patch
        for (int j = -r - 2; j <= r + 2; ++j) for (int i = -r - 2; i <= r + 2; ++i) {
            const int xx = cx + i, yy = cy + j;
            if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
            if (!isFront(xx, yy)) continue;
            const size_t q = (size_t)yy * w + xx;
            heap.push_back({ priority(xx, yy), (int)q, ++ver[q] });
            std::push_heap(heap.begin(), heap.end());
        }
    }
    // anything left (no source found) gets a smooth fill
    std::vector<uint8_t> left(N, 0); bool any = false;
    for (size_t i = 0; i < N; ++i) if (st[i] == 0 || st[i] == 3) { left[i] = 1; any = true; }
    if (any) smoothFill(img, w, h, left, 20);
    SUBERA_LOG("exemplar: %d steps", steps);
}

// ------------------------------------------------------------- render ----
inline float gauss01(uint32_t a, uint32_t b, uint32_t c) {
    return (hash2(a * 3u + 1u, b ^ c) + hash2(a * 3u + 2u, b + c * 7u) + hash2(a * 3u + 3u, b * 13u ^ c) - 1.5f) * 2.0f;
}

inline void render(const Img& src, Img& dst, const FetchFn& fetch, const Params& P,
                   Stats* stats = nullptr, Debug* dbg = nullptr) {
    using clk = std::chrono::steady_clock;
    const auto T0 = clk::now();
    auto ms = [](clk::time_point a, clk::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    Stats st;
    const int W = std::min(src.w, dst.w), H = std::min(src.h, dst.h);
    if (W <= 0 || H <= 0 || !src.base || !dst.base) return;
    // passthrough copy first: anything we do not touch is bit-identical
    for (int y = 0; y < H; ++y) std::memcpy(dst.row(y), src.row(y), (size_t)W * sizeof(PF_Pixel));

    std::vector<uint8_t> hole;
    const DetectOut det = buildHole(src, W, H, P, hole);
    st.lines = det.lines; st.outlineExt = det.ext;
    // alpha: 255 in hole, ramp over the edge-blend ring (box: max of blend and feather)
    Rect hb;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) if (hole[(size_t)y * W + x]) { hb.add(x, y); ++st.holePx; }
    std::vector<uint8_t> alpha((size_t)W * H, 0);
    if (!hb.empty()) {
        const float B = std::max(0.0f, P.edgeBlend);
        const float Bb = boxActive(P) ? std::max(B, P.boxFeather) : B;
        const int Bi = (int)std::ceil(std::max(B, Bb)) + 1;
        const Rect G = hb.grown(Bi, W, H);
        const int gw = G.w(), gh = G.h();
        std::vector<uint8_t> sd((size_t)gw * gh);
        for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) sd[(size_t)y * gw + x] = hole[(size_t)(y + G.y0) * W + x + G.x0] ? 1 : 0;
        std::vector<float> d2; edt2(sd.data(), gw, gh, d2);
        const Rect bx = boxActive(P) ? boxRect(P, W, H) : Rect{};
        for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) {
            const float d = std::sqrt(d2[(size_t)y * gw + x]);
            float a = 0;
            if (d <= 0.0f) a = 1;
            else {
                // ring width: feather near the box, blend elsewhere
                const int X = x + G.x0, Y = y + G.y0;
                float ring = B;
                if (!bx.empty()) {
                    const float ddx = (float)std::max({ bx.x0 - X, 0, X - (bx.x1 - 1) }), ddy = (float)std::max({ bx.y0 - Y, 0, Y - (bx.y1 - 1) });
                    if (std::sqrt(ddx * ddx + ddy * ddy) <= d + 0.5f) ring = Bb;
                }
                a = ring > 0 ? saturate(1.0f - d / (ring + 1.0f)) : 0.0f;
            }
            alpha[(size_t)(y + G.y0) * W + x + G.x0] = (uint8_t)(a * 255.0f + 0.5f);
        }
    }
    const auto T1 = clk::now();
    st.msDetect = ms(T0, T1);

    Rect fb;   // fill bbox
    std::vector<int> fillIdx;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) if (alpha[(size_t)y * W + x]) { fb.add(x, y); fillIdx.push_back(y * W + x); }
    st.fillPx = (long long)fillIdx.size();

    std::vector<uint8_t> srcMap((size_t)W * H, 0);
    // working RGB (float) of the fill area grown by the search radius
    std::vector<uint8_t> filled((size_t)W * H, 0);
    std::vector<float> fillRGB((size_t)fillIdx.size() * 3, 0);

    if (!fillIdx.empty() && P.view != VIEW_MASK && P.view != VIEW_OVER) {
        // ------------------------------------------------ temporal ------
        const int NF = std::max(0, std::min(48, P.temporal));
        if (NF > 0 && fetch) {
            const int NI = (int)fillIdx.size();
            std::vector<float> samp((size_t)NI * 9, 0);
            std::vector<uint8_t> cnt((size_t)NI, 0);
            std::vector<int> posOf((size_t)W * H, -1);
            for (int i = 0; i < NI; ++i) posOf[(size_t)fillIdx[(size_t)i]] = i;
            // neighbour frames get a more eager detector with a wider mask: a
            // missed letter there would be copied straight back in.
            Params PN = P;
            PN.sensitivity = std::min(100.0f, P.sensitivity + 20.0f);
            PN.grow = P.grow + std::max(1.0f, P.maxStroke * 0.15f);
            LumaPyr cur;
            buildPyr(src, W, H, hole, cur);
            bool dead[2] = { false, false };
            const int tile = std::max(16, H / 34);   // ~32 px at 1080
            const int tilesX = (fb.w() + tile - 1) / tile, tilesY = (fb.h() + tile - 1) / tile;
            const int ctx = std::max(16, tile * 3 / 4);
            std::vector<uint8_t> tileHas((size_t)tilesX * tilesY, 0);
            for (int idx : fillIdx) tileHas[(size_t)((idx / W - fb.y0) / tile) * tilesX + (idx % W - fb.x0) / tile] = 1;
            // previous accepted shift per tile per direction (for extrapolation)
            struct TS { float dx = 0, dy = 0; int dt = 0; };
            std::vector<TS> prevShift((size_t)tilesX * tilesY * 2);
            const int maxShift = std::max(64, (int)(std::max(W, H) * 0.25f));
            const float acceptCost = 7.0f;
            const float cutCost = 24.0f;
            int remaining = NI;
            std::vector<uint8_t> nh;
            LumaPyr nb;
            for (int k = 1; k <= NF && remaining > 0; ++k) {
                for (int dir = 0; dir < 2 && remaining > 0; ++dir) {
                    if (dead[dir]) continue;
                    const int dt = dir ? -k : k;
                    const Img* nimg = fetch(dt);
                    if (!nimg || !nimg->base || nimg->w < W || nimg->h < H) { dead[dir] = true; continue; }
                    buildHole(*nimg, W, H, PN, nh);
                    buildPyr(*nimg, W, H, nh, nb);
                    const Motion gm = globalMotion(cur, nb, maxShift);
                    if (gm.cost > cutCost) { dead[dir] = true; continue; }   // scene cut
                    ++st.framesUsed;
                    // per-tile refinement
                    std::vector<int> tl;
                    for (int t = 0; t < tilesX * tilesY; ++t) if (tileHas[(size_t)t]) tl.push_back(t);
                    std::vector<int> gotTile(tl.size(), 0);
                    parallelRows((int)tl.size(), [&](int a, int b) {
                        for (int ti = a; ti < b; ++ti) {
                            const int t = tl[(size_t)ti];
                            const int tx0 = fb.x0 + (t % tilesX) * tile, ty0 = fb.y0 + (t / tilesX) * tile;
                            // candidates: global, zero, extrapolated previous
                            int cand[3][2] = { { (int)std::lround(gm.dx), (int)std::lround(gm.dy) }, { 0, 0 }, { 0, 0 } };
                            int ncand = 2;
                            const TS& pv = prevShift[(size_t)t * 2 + dir];
                            if (pv.dt != 0) { cand[2][0] = (int)std::lround(pv.dx * dt / pv.dt); cand[2][1] = (int)std::lround(pv.dy * dt / pv.dt); ncand = 3; }
                            float best = 1e9f; int bx = 0, by = 0;
                            Rect roi;
                            // context around the tile; widen it when the hole leaves too little to match on
                            for (int grow = 1; grow <= 4 && best >= 1e8f; grow *= 2) {
                                const int cg = ctx * grow;
                                roi = Rect{ std::max(0, tx0 - cg), std::max(0, ty0 - cg), std::min(W, tx0 + tile + cg), std::min(H, ty0 + tile + cg) };
                                for (int c = 0; c < ncand; ++c) {
                                    const float cc = shiftCost(cur, nb, 0, cand[c][0], cand[c][1], 1, &roi);
                                    if (cc < best) { best = cc; bx = cand[c][0]; by = cand[c][1]; }
                                }
                            }
                            if (best >= 1e8f) continue;
                            for (int it = 0; it < 12; ++it) {   // hill-climb
                                int nbx = bx, nby = by; float nbst = best;
                                for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
                                    if (!i && !j) continue;
                                    const float cc = shiftCost(cur, nb, 0, bx + i, by + j, 1, &roi);
                                    if (cc < nbst) { nbst = cc; nbx = bx + i; nby = by + j; }
                                }
                                if (nbx == bx && nby == by) break;
                                bx = nbx; by = nby; best = nbst;
                            }
                            if (best > acceptCost) continue;
                            auto para = [](float a, float b, float c) { const float den = a - 2 * b + c; return (den > 1e-4f && a < 1e8f && c < 1e8f) ? clampf(0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f; };
                            const float fx = bx + para(shiftCost(cur, nb, 0, bx - 1, by, 1, &roi), best, shiftCost(cur, nb, 0, bx + 1, by, 1, &roi));
                            const float fy = by + para(shiftCost(cur, nb, 0, bx, by - 1, 1, &roi), best, shiftCost(cur, nb, 0, bx, by + 1, 1, &roi));
                            prevShift[(size_t)t * 2 + dir] = TS{ fx, fy, dt };
                            // DC offset over the valid context
                            double dsum[3] = { 0, 0, 0 }; long long dn = 0;
                            for (int y = roi.y0; y < roi.y1; y += 2) {
                                const int yy = y + by; if (yy < 0 || yy >= H) continue;
                                for (int x = roi.x0; x < roi.x1; x += 2) {
                                    const int xx = x + bx; if (xx < 0 || xx >= W) continue;
                                    if (hole[(size_t)y * W + x] || nh[(size_t)yy * W + xx]) continue;
                                    const PF_Pixel& a0 = *src.px(x, y); const PF_Pixel& b0 = *nimg->px(xx, yy);
                                    dsum[0] += a0.red - b0.red; dsum[1] += a0.green - b0.green; dsum[2] += a0.blue - b0.blue; ++dn;
                                }
                            }
                            float dc[3] = { 0, 0, 0 };
                            if (dn > 0) for (int c = 0; c < 3; ++c) dc[c] = clampf((float)(dsum[c] / dn), -20.0f, 20.0f);
                            // sample
                            const int x1 = std::min(fb.x1, tx0 + tile), y1 = std::min(fb.y1, ty0 + tile);
                            for (int y = ty0; y < y1; ++y) for (int x = tx0; x < x1; ++x) {
                                const int pi = posOf[(size_t)y * W + x];
                                if (pi < 0 || cnt[(size_t)pi] >= 3) continue;
                                const float qx = x + fx, qy = y + fy;
                                if (qx < 0 || qy < 0 || qx > W - 1.001f || qy > H - 1.001f) continue;
                                const int ix = (int)qx, iy = (int)qy;
                                const int ix1 = std::min(ix + 1, W - 1), iy1 = std::min(iy + 1, H - 1);
                                if (nh[(size_t)iy * W + ix] | nh[(size_t)iy * W + ix1] | nh[(size_t)iy1 * W + ix] | nh[(size_t)iy1 * W + ix1]) continue;
                                float v[4]; sampleBilinear(*nimg, qx, qy, v);
                                float* s = &samp[(size_t)pi * 9 + cnt[(size_t)pi] * 3];
                                s[0] = v[1] + dc[0]; s[1] = v[2] + dc[1]; s[2] = v[3] + dc[2];
                                ++cnt[(size_t)pi];
                            }
                            gotTile[(size_t)ti] = 1;
                        }
                    }, 1);
                    { int acc = 0; for (int g2 : gotTile) acc += g2; SUBERA_LOG("dt %+d: global %.2f,%.2f cost %.2f, tiles %d/%d", dt, gm.dx, gm.dy, gm.cost, acc, (int)tl.size()); }
                    remaining = 0;
                    for (int i = 0; i < NI; ++i) if (cnt[(size_t)i] < 3) ++remaining;
                }
            }
            // resolve: medoid of up to three samples
            for (int i = 0; i < NI; ++i) {
                const int c = cnt[(size_t)i];
                if (!c) continue;
                const float* s = &samp[(size_t)i * 9];
                int pick = 0;
                if (c == 3) {
                    float best = 1e30f;
                    for (int a = 0; a < 3; ++a) {
                        float d = 0;
                        for (int b = 0; b < 3; ++b) for (int ch = 0; ch < 3; ++ch) d += std::fabs(s[a * 3 + ch] - s[b * 3 + ch]);
                        if (d < best) { best = d; pick = a; }
                    }
                }
                float* o = &fillRGB[(size_t)i * 3];
                if (c == 2) { for (int ch = 0; ch < 3; ++ch) o[ch] = 0.5f * (s[ch] + s[3 + ch]); }
                else for (int ch = 0; ch < 3; ++ch) o[ch] = s[pick * 3 + ch];
                filled[(size_t)fillIdx[(size_t)i]] = 1;
                srcMap[(size_t)fillIdx[(size_t)i]] = 1;
                ++st.temporalPx;
            }
        }
        const auto T2 = clk::now();
        st.msTemporal = ms(T1, T2);

        // ------------------------------------------------ spatial -------
        std::vector<int> posOf((size_t)W * H, -1);
        for (size_t i = 0; i < fillIdx.size(); ++i) posOf[(size_t)fillIdx[i]] = (int)i;
        // clusters of remaining hole on a coarse grid
        const int g = std::max(16, H / 34);
        const int gx = (W + g - 1) / g, gy = (H + g - 1) / g;
        std::vector<uint8_t> cell((size_t)gx * gy, 0);
        long long rem = 0;
        for (int idx : fillIdx) if (!filled[(size_t)idx]) { cell[(size_t)((idx / W) / g) * gx + (idx % W) / g] = 1; ++rem; }
        if (rem > 0 && !P.skipSpatial) {
            const int pr = std::max(3, ((int)std::lround(P.patch) | 1));
            const int rad = std::max(pr * 3, (int)std::lround(P.radius));
            std::vector<Rect> rects;
            for (int y = 0; y < gy; ++y) for (int x = 0; x < gx; ++x) {
                if (!cell[(size_t)y * gx + x]) continue;
                Rect r{ x * g, y * g, std::min(W, (x + 1) * g), std::min(H, (y + 1) * g) };
                rects.push_back(r.grown(rad + pr, W, H));
            }
            // merge overlapping rects
            bool merged = true;
            while (merged) {
                merged = false;
                for (size_t i = 0; i < rects.size() && !merged; ++i)
                    for (size_t j = i + 1; j < rects.size(); ++j)
                        if (rects[i].overlaps(rects[j])) { rects[i].add(rects[j]); rects.erase(rects.begin() + (long)j); merged = true; break; }
            }
            for (const Rect& R : rects) {
                const int rw = R.w(), rh = R.h();
                std::vector<float> buf((size_t)rw * rh * 3);
                std::vector<uint8_t> hm((size_t)rw * rh, 0);
                for (int y = 0; y < rh; ++y) {
                    const PF_Pixel* sr = src.row(y + R.y0) + R.x0;
                    for (int x = 0; x < rw; ++x) {
                        const size_t o = (size_t)y * rw + x;
                        const int gi = (y + R.y0) * W + x + R.x0;
                        const int pi = posOf[(size_t)gi];
                        if (pi >= 0 && filled[(size_t)gi]) {
                            for (int c = 0; c < 3; ++c) buf[o * 3 + c] = fillRGB[(size_t)pi * 3 + c];
                        } else {
                            buf[o * 3] = sr[x].red; buf[o * 3 + 1] = sr[x].green; buf[o * 3 + 2] = sr[x].blue;
                        }
                        if (pi >= 0 && !filled[(size_t)gi]) hm[o] = 1;
                        else if (hole[(size_t)gi] && !filled[(size_t)gi]) hm[o] = 1;
                    }
                }
                if (P.spatial == SP_SMOOTH) smoothFill(buf, rw, rh, hm, 60);
                else {
                    // mostly box hole -> PatchMatch-guided, else push-pull-guided
                    long long nh = 0, nbx = 0;
                    const Rect bx = boxActive(P) ? boxRect(P, W, H) : Rect{};
                    for (int y = 0; y < rh; ++y) for (int x = 0; x < rw; ++x) if (hm[(size_t)y * rw + x]) {
                        ++nh;
                        const int X = x + R.x0, Y = y + R.y0;
                        if (X >= bx.x0 && X < bx.x1 && Y >= bx.y0 && Y < bx.y1) ++nbx;
                    }
                    exemplarFill(buf, rw, rh, hm, pr, rad, P.seed, nbx * 2 > nh);
                    patchFill(buf, rw, rh, hm, pr, rad, P.seed + 1u, kEmPolish);
                }
                // grain match
                if (P.grain > 0) {
                    auto hp = [&](int x, int y) {
                        float s = 0; int n = 0;
                        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
                            const int xx = std::min(rw - 1, std::max(0, x + i)), yy = std::min(rh - 1, std::max(0, y + j));
                            const size_t o = (size_t)yy * rw + xx;
                            s += 0.299f * buf[o * 3] + 0.587f * buf[o * 3 + 1] + 0.114f * buf[o * 3 + 2]; ++n;
                        }
                        const size_t o = (size_t)y * rw + x;
                        return 0.299f * buf[o * 3] + 0.587f * buf[o * 3 + 1] + 0.114f * buf[o * 3 + 2] - s / n;
                    };
                    std::vector<uint8_t> km((size_t)rw * rh); for (size_t i = 0; i < km.size(); ++i) km[i] = hm[i];
                    std::vector<float> d2; edt2(km.data(), rw, rh, d2);
                    double sk = 0, sf = 0; long long nk = 0, nf = 0;
                    const float ringMax = (float)(pr * 3) * (float)(pr * 3);
                    for (int y = 0; y < rh; ++y) for (int x = 0; x < rw; ++x) {
                        const size_t o = (size_t)y * rw + x;
                        const float v = hp(x, y);
                        if (hm[o]) { sf += v * v; ++nf; }
                        else if (d2[o] <= ringMax && !hole[(size_t)(y + R.y0) * W + x + R.x0]) { sk += v * v; ++nk; }
                    }
                    if (nk > 16 && nf > 0) {
                        const float add = std::sqrt((float)std::max(0.0, sk / nk - sf / nf)) * (P.grain / 100.0f);
                        if (add > 0.05f)
                            for (int y = 0; y < rh; ++y) for (int x = 0; x < rw; ++x) {
                                const size_t o = (size_t)y * rw + x;
                                if (!hm[o]) continue;
                                const float n = add * gauss01((uint32_t)(x + R.x0), (uint32_t)(y + R.y0), P.seed);
                                for (int c = 0; c < 3; ++c) buf[o * 3 + c] += n;
                            }
                    }
                }
                for (int y = 0; y < rh; ++y) for (int x = 0; x < rw; ++x) {
                    const size_t o = (size_t)y * rw + x;
                    if (!hm[o]) continue;
                    const int gi = (y + R.y0) * W + x + R.x0;
                    const int pi = posOf[(size_t)gi];
                    if (pi < 0) continue;
                    for (int c = 0; c < 3; ++c) fillRGB[(size_t)pi * 3 + c] = buf[o * 3 + c];
                    filled[(size_t)gi] = 1; srcMap[(size_t)gi] = 2; ++st.spatialPx;
                }
            }
        }
        st.msSpatial = ms(T2, clk::now());
    }

    // ------------------------------------------------------ composite ----
    const int split = W / 2;
    for (size_t i = 0; i < fillIdx.size(); ++i) {
        const int idx = fillIdx[i];
        const int x = idx % W, y = idx / W;
        if (P.view == VIEW_MASK || P.view == VIEW_OVER) break;
        if (P.view == VIEW_SPLIT && x < split) continue;
        if (!filled[(size_t)idx]) continue;
        const float a = alpha[(size_t)idx] / 255.0f;
        const PF_Pixel& s = *src.px(x, y);
        PF_Pixel& d = *dst.px(x, y);
        d.red = to8x(lerpf((float)s.red, fillRGB[i * 3], a));
        d.green = to8x(lerpf((float)s.green, fillRGB[i * 3 + 1], a));
        d.blue = to8x(lerpf((float)s.blue, fillRGB[i * 3 + 2], a));
    }
    if (P.view == VIEW_MASK) {
        for (int y = 0; y < H; ++y) { PF_Pixel* d = dst.row(y); for (int x = 0; x < W; ++x) { const uint8_t a = alpha[(size_t)y * W + x]; d[x].alpha = 255; d[x].red = d[x].green = d[x].blue = a; } }
    } else if (P.view == VIEW_OVER) {
        for (int idx : fillIdx) {
            const float a = alpha[(size_t)idx] / 255.0f * 0.6f;
            PF_Pixel& d = *dst.px(idx % W, idx / W);
            d.red = to8x(lerpf((float)d.red, 255.0f, a)); d.green = to8x(lerpf((float)d.green, 30.0f, a)); d.blue = to8x(lerpf((float)d.blue, 70.0f, a));
        }
    } else if (P.view == VIEW_SPLIT) {
        for (int y = 0; y < H; ++y) for (int x = std::max(0, split - 1); x <= std::min(W - 1, split); ++x) {
            PF_Pixel& d = *dst.px(x, y); d.red = d.green = d.blue = 255;
        }
    }
    st.msTotal = ms(T0, clk::now());
    if (stats) *stats = st;
    if (dbg) { dbg->hole = std::move(hole); dbg->alpha = std::move(alpha); dbg->source = std::move(srcMap); }
}

} // namespace subera
} // namespace ztfx
