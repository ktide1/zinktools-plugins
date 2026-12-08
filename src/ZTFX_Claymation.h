/*
 * ZTFX_Claymation.h -- the renderer behind ZT Claymation.
 *
 * Footage (anime or live action) redrawn as stop-motion clay: the picture is
 * broken into sculpted plasticine pieces, each piece is given real volume, the
 * surface gets the marks a pair of hands and a few modelling tools leave, and
 * the whole thing is lit like a small set under a studio lamp.
 *
 * HOW IT IS BUILT (all in one pass over the frame, nothing kept between frames)
 *   1. LINES. Dark thin lines are found with a black-hat (closing minus luma).
 *      They are painted out of the colour field (masked blur) so they do not
 *      split the pieces, and kept as a separate rope layer.
 *   2. PIECES. A box Kuwahara flattens the colour, k-means in Oklab picks
 *      Colour Count clay colours, a mode filter cleans the borders, connected
 *      components become pieces, and pieces smaller than Clay Simplify are
 *      merged into the neighbour they share most border with, unless Keep
 *      Detail says they stand out enough (eyes, mouths, highlights) to keep.
 *      Each piece takes the mean colour of what it covers.
 *   3. HEIGHT. An exact distance transform to the nearest piece border gives a
 *      rounded pillow per piece (parabolic edge, flat or broadly domed top),
 *      a soft groove where pieces meet, rolled ropes over the line art, then
 *      fingerprints, tool scrapes, lumps and grain pressed into the surface.
 *   4. LIGHT. Normals from the height field; wrap diffuse, a wide satin lobe,
 *      occlusion from the height at two scales plus a short contact-shadow
 *      march toward the lamp, warm light bleeding into thin edges, colour
 *      smudged across seams, a little dirt.
 *   5. STOP MOTION. Everything random is keyed on the drawing number (frame /
 *      Hold Frames), so frames inside one hold are identical; Re-sculpt moves
 *      the hand marks a little each drawing, Camera Bump nudges the frame, and
 *      Light Flicker changes the lamp.
 *
 * Sizes are pixels on a full-resolution layer and are multiplied by `unit`
 * (the AE downsample factor), so a half-res preview matches full res.
 *
 * Shared with tests/claymation_preview.cpp. No After Effects calls in here.
 */

#pragma once

#include "ZTFX_Common.h"
#include <thread>
#include <unordered_map>

namespace ztfx {
namespace clay {

enum { PRESET_CUSTOM = 1, PRESET_PLASTICINE, PRESET_SOFT, PRESET_GLOSSY, PRESET_WARM, PRESET_COUNT = 5 };
enum { BG_KEEP = 1, BG_BACKDROP, BG_TRANSPARENT };
enum { VIEW_FINAL = 0, VIEW_PIECES, VIEW_HEIGHT, VIEW_SHADING, VIEW_LINES };

// ------------------------------------------------------------------ UI ----
// The controls exactly as the AE UI shows them. Percent sliders are in percent.
struct Controls {
    int   preset = PRESET_PLASTICINE;
    float simplify = 14.0f;      // px: smallest clay piece, roughly its diameter
    float colours = 12.0f;
    float keep = 50.0f;
    float volume = 100.0f, crease = 100.0f, lineArt = 100.0f;
    float fingerprints = 50.0f, fpSize = 26.0f, toolMarks = 40.0f, lumps = 50.0f;
    float lightAngle = -40.0f;   // degrees, direction the lamp is in, 0 = up, clockwise
    float lightHeight = 42.0f;   // degrees above the set
    float sheen = 50.0f, occlusion = 60.0f, sss = 50.0f, saturation = 100.0f, warmth = 0.0f;
    float hold = 2.0f, bump = 1.5f, resculpt = 50.0f, flicker = 30.0f;
    int   background = BG_KEEP;
    float backdrop[3] = { 0.80f, 0.70f, 0.58f };
    float seed = 0.0f;
};

// ------------------------------------------------------------ resolved ----
struct Params {
    float simplify = 14.0f; int colours = 12; float keep = 0.5f;
    float volume = 1.0f, crease = 1.0f, lineArt = 1.0f;
    float fingerprints = 0.5f, fpSize = 26.0f, toolMarks = 0.4f, lumps = 0.5f;
    float lightAngle = -0.7f, lightHeight = 0.73f;           // radians
    float sheen = 0.5f, gloss = 12.0f, occlusion = 0.6f, sss = 0.5f;
    float saturation = 1.0f, warmth = 0.0f;
    float grain = 1.0f, colourVar = 1.0f, wrap = 0.45f;
    int   hold = 2; float bump = 1.5f, resculpt = 0.5f, flicker = 0.3f;
    int   background = BG_KEEP; float backdrop[3] = { 0.80f, 0.70f, 0.58f };
    uint32_t seed = 1u;
    int   drawing = 0;           // frame / hold (the caller decides)
    float unit = 1.0f;           // downsample factor: pixel sizes are multiplied by it
    int   view = VIEW_FINAL;     // test-only debug views
};

struct Stats {
    int pieces = 0, piecesBeforeMerge = 0, kept = 0;
    float ropeFrac = 0, bgFrac = 0;
    double ms = 0;
};

// What a preset is: the value each % slider stands for when it sits at its
// default, plus material constants no slider reaches. A slider then scales its
// preset value (slider / default), so defaults give the preset exactly.
struct Look {
    float volume, crease, lineArt, fingerprints, toolMarks, lumps;
    float sheen, gloss, occlusion, sss, saturation, warmth, flicker;
    float grain, colourVar, wrap, simplifyMul;
};
inline Look presetLook(int preset) {
    switch (preset) {
    //                         vol  crs  line  fp   tool lump  shn  gls  occ  sss  sat   wrm  flk  grn  cvar wrap smul
    case PRESET_PLASTICINE: return { 1.00f, 1.00f, 1.0f, 0.50f, 0.40f, 0.50f, 0.50f, 12.f, 0.62f, 0.50f, 1.12f, 0.05f, 0.3f, 1.0f, 1.0f, 0.45f, 1.0f };
    case PRESET_SOFT:       return { 1.30f, 0.75f, 1.0f, 0.75f, 0.25f, 0.85f, 0.28f, 6.0f, 0.55f, 0.75f, 0.95f, 0.10f, 0.3f, 1.4f, 1.2f, 0.60f, 1.25f };
    case PRESET_GLOSSY:     return { 0.90f, 1.15f, 1.0f, 0.22f, 0.30f, 0.25f, 1.00f, 34.f, 0.62f, 0.30f, 1.28f, 0.00f, 0.3f, 0.5f, 0.6f, 0.35f, 0.9f };
    case PRESET_WARM:       return { 1.10f, 1.05f, 1.0f, 0.80f, 0.60f, 0.70f, 0.48f, 9.0f, 0.78f, 0.80f, 1.04f, 0.38f, 0.4f, 1.1f, 1.3f, 0.50f, 1.1f };
    default:                return { 1.00f, 1.00f, 1.0f, 0.50f, 0.40f, 0.50f, 0.50f, 12.f, 0.60f, 0.50f, 1.00f, 0.00f, 0.3f, 1.0f, 1.0f, 0.45f, 1.0f };
    }
}

inline Params resolve(const Controls& C, float unit, int drawing) {
    const Controls D;                       // the slider defaults
    const Look L = presetLook(C.preset);
    auto sc = [](float v, float d) { return d > 0 ? std::max(0.0f, v / d) : 0.0f; };
    Params P;
    P.simplify = std::max(2.0f, C.simplify * L.simplifyMul);
    P.colours = std::max(2, std::min(32, (int)(C.colours + 0.5f)));
    P.keep = saturate(C.keep / 100.0f);
    P.volume = L.volume * sc(C.volume, D.volume);
    P.crease = L.crease * sc(C.crease, D.crease);
    P.lineArt = L.lineArt * sc(C.lineArt, D.lineArt);
    P.fingerprints = L.fingerprints * sc(C.fingerprints, D.fingerprints);
    P.fpSize = std::max(4.0f, C.fpSize);
    P.toolMarks = L.toolMarks * sc(C.toolMarks, D.toolMarks);
    P.lumps = L.lumps * sc(C.lumps, D.lumps);
    P.lightAngle = C.lightAngle * kPI / 180.0f;
    P.lightHeight = clampf(C.lightHeight, 3.0f, 90.0f) * kPI / 180.0f;
    P.sheen = L.sheen * sc(C.sheen, D.sheen);
    P.gloss = L.gloss;
    P.occlusion = L.occlusion * sc(C.occlusion, D.occlusion);
    P.sss = L.sss * sc(C.sss, D.sss);
    P.saturation = L.saturation * sc(C.saturation, D.saturation);
    P.warmth = L.warmth + C.warmth / 100.0f;
    P.grain = L.grain; P.colourVar = L.colourVar; P.wrap = L.wrap;
    P.hold = std::max(1, std::min(4, (int)(C.hold + 0.5f)));
    P.bump = std::max(0.0f, C.bump);
    P.resculpt = saturate(C.resculpt / 100.0f);
    P.flicker = std::max(0.0f, L.flicker / 0.3f * C.flicker / 100.0f);
    P.background = C.background;
    for (int k = 0; k < 3; ++k) P.backdrop[k] = C.backdrop[k];
    P.seed = (uint32_t)(int)C.seed * 7919u + 17u;
    P.unit = unit > 0 ? unit : 1.0f;
    P.drawing = drawing;
    return P;
}

// ------------------------------------------------------------ helpers ----
template <class F> inline void parallelRows(int n, F&& fn) {
    unsigned nt = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    if (n < 64 || nt <= 1) { fn(0, n); return; }
    std::vector<std::thread> pool;
    const int st = (n + (int)nt - 1) / (int)nt;
    for (unsigned i = 0; i < nt; ++i) {
        const int a = (int)i * st, b = std::min(n, a + st);
        if (a < b) pool.emplace_back([&fn, a, b]() { fn(a, b); });
    }
    for (auto& t : pool) t.join();
}

typedef std::vector<float> Buf;

// box blur, radius r, horizontal then vertical, threaded
inline void boxH(const Buf& in, Buf& out, int W, int H, int r) {
    out.resize(in.size());
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const float* s = in.data() + (size_t)y * W; float* d = out.data() + (size_t)y * W;
            double acc = 0; const float inv = 1.0f / (2 * r + 1);
            for (int k = -r; k <= r; ++k) acc += s[std::min(std::max(k, 0), W - 1)];
            for (int x = 0; x < W; ++x) {
                d[x] = (float)acc * inv;
                acc += s[std::min(x + r + 1, W - 1)] - s[std::max(x - r, 0)];
            }
        }
    });
}
inline void boxV(const Buf& in, Buf& out, int W, int H, int r) {
    out.resize(in.size());
    const int strips = (W + 63) / 64;
    parallelRows(strips, [&](int s0, int s1) {
        std::vector<double> acc(64);
        const float inv = 1.0f / (2 * r + 1);
        for (int s = s0; s < s1; ++s) {
            const int x0 = s * 64, x1 = std::min(W, x0 + 64), n = x1 - x0;
            for (int i = 0; i < n; ++i) acc[i] = 0;
            for (int k = -r; k <= r; ++k) { const float* row = in.data() + (size_t)std::min(std::max(k, 0), H - 1) * W; for (int i = 0; i < n; ++i) acc[i] += row[x0 + i]; }
            for (int y = 0; y < H; ++y) {
                float* d = out.data() + (size_t)y * W;
                const float* ad = in.data() + (size_t)std::min(y + r + 1, H - 1) * W;
                const float* sb = in.data() + (size_t)std::max(y - r, 0) * W;
                for (int i = 0; i < n; ++i) { d[x0 + i] = (float)acc[i] * inv; acc[i] += ad[x0 + i] - sb[x0 + i]; }
            }
        }
    });
}
// near-gaussian: three box passes
inline void gauss(Buf& p, int W, int H, float sigma) {
    if (sigma < 0.4f || W <= 0 || H <= 0) return;
    sigma = std::min(sigma, 400.0f);
    const int r = std::max(1, (int)(0.5f * (std::sqrt(4.0f * sigma * sigma + 1.0f) - 1.0f) + 0.5f));
    Buf t;
    for (int i = 0; i < 3; ++i) { boxH(p, t, W, H, r); boxV(t, p, W, H, r); }
}
// separable max (dilate) or min (erode) with a square of radius r
inline void minmax(Buf& p, int W, int H, int r, bool isMax) {
    if (r <= 0) return;
    Buf t(p.size());
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            float m = p[(size_t)y * W + x];
            for (int k = std::max(0, x - r); k <= std::min(W - 1, x + r); ++k) { const float v = p[(size_t)y * W + k]; m = isMax ? std::max(m, v) : std::min(m, v); }
            t[(size_t)y * W + x] = m;
        }
    });
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            float m = t[(size_t)y * W + x];
            for (int k = std::max(0, y - r); k <= std::min(H - 1, y + r); ++k) { const float v = t[(size_t)k * W + x]; m = isMax ? std::max(m, v) : std::min(m, v); }
            p[(size_t)y * W + x] = m;
        }
    });
}
// exact Euclidean distance transform (Felzenszwalb & Huttenlocher).
// f: 0 at seed pixels, large elsewhere. Returns distances (not squared).
inline void dt1d(const float* f, float* d, int n, int* v, double* z) {
    int k = 0; v[0] = 0; z[0] = -1e30; z[1] = 1e30;
    for (int q = 1; q < n; ++q) {
        double s;
        for (;;) {
            const int p = v[k];
            s = (((double)f[q] + (double)q * q) - ((double)f[p] + (double)p * p)) / (2.0 * (q - p));
            if (s <= z[k] && k > 0) { --k; continue; }
            break;
        }
        ++k; v[k] = q; z[k] = s; z[k + 1] = 1e30;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < (double)q) ++k;
        const double dq = (double)(q - v[k]);
        d[q] = (float)std::min(1e12, dq * dq + (double)f[v[k]]);
    }
}
inline void edt(Buf& f, int W, int H) {
    // columns
    const int strips = W;
    parallelRows(strips, [&](int x0, int x1) {
        std::vector<float> col(H), out(H); std::vector<double> z(H + 1); std::vector<int> v(H);
        for (int x = x0; x < x1; ++x) {
            for (int y = 0; y < H; ++y) col[y] = f[(size_t)y * W + x];
            dt1d(col.data(), out.data(), H, v.data(), z.data());
            for (int y = 0; y < H; ++y) f[(size_t)y * W + x] = out[y];
        }
    });
    parallelRows(H, [&](int y0, int y1) {
        std::vector<float> out(W); std::vector<double> z(W + 1); std::vector<int> v(W);
        for (int y = y0; y < y1; ++y) {
            float* r = f.data() + (size_t)y * W;
            dt1d(r, out.data(), W, v.data(), z.data());
            for (int x = 0; x < W; ++x) r[x] = std::sqrt(out[x]);
        }
    });
}

inline float srgbToLin(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
inline void toOklab(float r, float g, float b, float o[3]) {
    r = srgbToLin(r); g = srgbToLin(g); b = srgbToLin(b);
    const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    o[0] = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
    o[1] = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
    o[2] = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
}
inline float okDist2(const float* a, const float* b) {
    const float dl = a[0] - b[0], da = (a[1] - b[1]) * 1.3f, db = (a[2] - b[2]) * 1.3f;
    return dl * dl + da * da + db * db;
}
inline uint32_t hmix(uint32_t a, uint32_t b) { uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2)); h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; return h; }
inline float h01(uint32_t a, uint32_t b, uint32_t c = 0) { return hash1(hmix(hmix(a, b), c)); }

// ------------------------------------------------------- surface marks ----
// A fingerprint pressed into clay, at local coordinates (u along, v across)
// in units of the print radius. Returns depth 0..1 (1 = deepest).
inline float fingerprint(float u, float v, float period, int type, float twist) {
    float rr;
    if (type == 0) {                       // whorl: spiral ellipses
        rr = std::sqrt(u * u + v * v) + twist * std::atan2(v, u) / (2.0f * kPI) * period;
    } else {                               // loop: ridges bend around a core like a U
        const float vv = v + 0.55f * u * u - 0.25f;
        rr = std::fabs(vv) + 0.18f * u * u + (vv < 0 ? 0.0f : 0.25f * std::fabs(u));
    }
    const float ridge = 0.5f + 0.5f * std::cos(2.0f * kPI * rr / period);
    return ridge;
}

// ------------------------------------------------------------- render ----
// src -> dst, same size. Returns stats.
inline Stats render(const Img& src, const Img& dst, const Params& P) {
    Stats st;
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0 || !dst.base) return st;
    if (!src.base || src.w != W || src.h != H) {
        for (int y = 0; y < H; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)W);
        return st;
    }
    const size_t N = (size_t)W * H;
    const float u = std::max(0.05f, P.unit);
    const uint32_t seed = P.seed;
    const uint32_t dseed = hmix(seed, (uint32_t)(P.drawing * 2654435761u + 977u));
    const float rs = P.resculpt;

    // -------------------------------------------- 0. read (with a boil) ----
    Buf R(N), G(N), B(N), A(N);
    {
        const float amp = 0.9f * u * rs, sc = 1.0f / (38.0f * u);
        parallelRows(H, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                if (amp > 0.05f) {
                    const float dx = (vnoise2(x * sc, y * sc, dseed + 11u) - 0.5f) * 2.0f * amp;
                    const float dy = (vnoise2(x * sc, y * sc, dseed + 23u) - 0.5f) * 2.0f * amp;
                    float s[4]; sampleBilinear(src, x + dx, y + dy, s);
                    A[i] = src.px(x, y)->alpha / 255.0f; R[i] = s[1] / 255.0f; G[i] = s[2] / 255.0f; B[i] = s[3] / 255.0f;
                } else {
                    const PF_Pixel* p = src.px(x, y);
                    A[i] = p->alpha / 255.0f; R[i] = p->red / 255.0f; G[i] = p->green / 255.0f; B[i] = p->blue / 255.0f;
                }
            }
        });
    }
    size_t lowA = 0; for (size_t i = 0; i < N; ++i) lowA += A[i] < 0.5f;
    const bool hasAlpha = lowA > N / 100;

    // ------------------------------------------------------- 1. lines ----
    Buf line(N, 0.0f);
    const bool ropes = P.lineArt > 0.01f;
    if (ropes) {
        Buf L(N);
        for (size_t i = 0; i < N; ++i) L[i] = 0.299f * R[i] + 0.587f * G[i] + 0.114f * B[i];
        Buf C = L;
        const int rl = std::max(1, (int)(2.6f * u + 0.5f));
        minmax(C, W, H, rl, true); minmax(C, W, H, rl, false);
        for (size_t i = 0; i < N; ++i) {
            const float bh = C[i] - L[i];
            line[i] = smoothstepf(0.07f, 0.20f, bh) * (1.0f - smoothstepf(0.40f, 0.65f, L[i])) * (A[i] > 0.5f ? 1.0f : 0.0f);
        }
        // drop specks: a line must have some neighbours
        Buf t = line; gauss(t, W, H, 1.2f * u);
        for (size_t i = 0; i < N; ++i) if (t[i] < 0.18f) line[i] = 0;
        size_t n = 0; for (size_t i = 0; i < N; ++i) n += line[i] > 0.5f;
        st.ropeFrac = (float)n / (float)N;
    }

    // colour field with the lines painted out
    Buf CR = R, CG = G, CB = B;
    if (ropes) {
        Buf md = line; minmax(md, W, H, std::max(1, (int)(1.2f * u + 0.5f)), true);
        Buf w(N), wr(N), wg(N), wb(N);
        for (size_t i = 0; i < N; ++i) { const float q = (1.0f - md[i]) * (A[i] > 0.5f ? 1.0f : 0.02f); w[i] = q; wr[i] = R[i] * q; wg[i] = G[i] * q; wb[i] = B[i] * q; }
        const float sg = 3.0f * u + 1.0f;
        gauss(w, W, H, sg); gauss(wr, W, H, sg); gauss(wg, W, H, sg); gauss(wb, W, H, sg);
        for (size_t i = 0; i < N; ++i) if (md[i] > 0.0f && w[i] > 0.02f) {
            const float m = md[i];
            CR[i] = lerpf(R[i], wr[i] / w[i], m); CG[i] = lerpf(G[i], wg[i] / w[i], m); CB[i] = lerpf(B[i], wb[i] / w[i], m);
        }
    }

    // ---------------------------------------------------- 2. Kuwahara ----
    auto kuwahara = [&](int r) {
        // box means over [x, x+r] x [y, y+r] (forward windows), then 4 quadrants
        Buf L2(N), LL(N);
        for (size_t i = 0; i < N; ++i) { const float l = 0.299f * CR[i] + 0.587f * CG[i] + 0.114f * CB[i]; L2[i] = l; LL[i] = l * l; }
        auto fwd = [&](Buf& p) {
            Buf t(N);
            parallelRows(H, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) { const float* s = p.data() + (size_t)y * W; float* d = t.data() + (size_t)y * W;
                    double acc = 0; for (int k = 0; k <= r; ++k) acc += s[std::min(k, W - 1)];
                    for (int x = 0; x < W; ++x) { d[x] = (float)(acc / (r + 1)); acc += s[std::min(x + r + 1, W - 1)] - s[x]; } }
            });
            const int strips = (W + 63) / 64;
            parallelRows(strips, [&](int s0, int s1) {
                std::vector<double> acc(64);
                for (int s = s0; s < s1; ++s) { const int x0 = s * 64, n = std::min(W, x0 + 64) - x0;
                    for (int i = 0; i < n; ++i) acc[i] = 0;
                    for (int k = 0; k <= r; ++k) { const float* row = t.data() + (size_t)std::min(k, H - 1) * W; for (int i = 0; i < n; ++i) acc[i] += row[x0 + i]; }
                    for (int y = 0; y < H; ++y) { float* d = p.data() + (size_t)y * W; const float* ad = t.data() + (size_t)std::min(y + r + 1, H - 1) * W; const float* sb = t.data() + (size_t)y * W;
                        for (int i = 0; i < n; ++i) { d[x0 + i] = (float)(acc[i] / (r + 1)); acc[i] += ad[x0 + i] - sb[x0 + i]; } } }
            });
        };
        Buf mr = CR, mg = CG, mb = CB, ml = L2, mll = LL;
        fwd(mr); fwd(mg); fwd(mb); fwd(ml); fwd(mll);
        parallelRows(H, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
                const int xs[2] = { std::max(0, x - r), x }, ys[2] = { std::max(0, y - r), y };
                float best = 1e9f; size_t bi = (size_t)y * W + x;
                for (int a = 0; a < 2; ++a) for (int b = 0; b < 2; ++b) {
                    const size_t j = (size_t)ys[b] * W + xs[a];
                    const float var = mll[j] - ml[j] * ml[j];
                    if (var < best) { best = var; bi = j; }
                }
                const size_t i = (size_t)y * W + x;
                CR[i] = mr[bi]; CG[i] = mg[bi]; CB[i] = mb[bi];
            }
        });
    };
    const float simp = P.simplify * u;
    kuwahara(std::max(1, (int)(simp * 0.30f + 0.5f)));
    kuwahara(std::max(1, (int)(simp * 0.18f + 0.5f)));

    // -------------------------------------------------- 3. palette ----
    std::vector<float> OK(N * 3);
    parallelRows(H, [&](int y0, int y1) {
        for (size_t i = (size_t)y0 * W; i < (size_t)y1 * W; ++i) toOklab(saturate(CR[i]), saturate(CG[i]), saturate(CB[i]), &OK[i * 3]);
    });
    const int K = P.colours;
    std::vector<float> cent((size_t)K * 3, 0.0f);
    {
        std::vector<size_t> samp;
        const int stride = std::max(1, (int)std::sqrt((double)N / 30000.0));
        for (int y = stride / 2; y < H; y += stride) for (int x = stride / 2; x < W; x += stride) {
            const size_t i = (size_t)y * W + x; if (A[i] >= 0.5f) samp.push_back(i);
        }
        if (samp.empty()) samp.push_back(0);
        // k-means++ with a fixed seed: same picture, same palette
        std::vector<float> dmin(samp.size(), 1e9f);
        size_t pick = samp[samp.size() / 2];
        for (int k = 0; k < K; ++k) {
            for (int c = 0; c < 3; ++c) cent[k * 3 + c] = OK[pick * 3 + c];
            double tot = 0;
            for (size_t s = 0; s < samp.size(); ++s) { dmin[s] = std::min(dmin[s], okDist2(&OK[samp[s] * 3], &cent[k * 3])); tot += dmin[s]; }
            double tgt = h01(seed, 101u, (uint32_t)k) * tot, acc = 0; pick = samp.back();
            for (size_t s = 0; s < samp.size(); ++s) { acc += dmin[s]; if (acc >= tgt) { pick = samp[s]; break; } }
        }
        std::vector<double> sum((size_t)K * 4);
        for (int it = 0; it < 10; ++it) {
            std::fill(sum.begin(), sum.end(), 0.0);
            for (size_t s = 0; s < samp.size(); ++s) {
                const float* o = &OK[samp[s] * 3]; int bk = 0; float bd = 1e9f;
                for (int k = 0; k < K; ++k) { const float d = okDist2(o, &cent[k * 3]); if (d < bd) { bd = d; bk = k; } }
                sum[bk * 4] += o[0]; sum[bk * 4 + 1] += o[1]; sum[bk * 4 + 2] += o[2]; sum[bk * 4 + 3] += 1;
            }
            for (int k = 0; k < K; ++k) if (sum[k * 4 + 3] > 0) for (int c = 0; c < 3; ++c) cent[k * 3 + c] = (float)(sum[k * 4 + c] / sum[k * 4 + 3]);
        }
    }
    std::vector<uint8_t> cl(N);
    parallelRows(H, [&](int y0, int y1) {
        for (size_t i = (size_t)y0 * W; i < (size_t)y1 * W; ++i) {
            if (A[i] < 0.5f) { cl[i] = 255; continue; }
            int bk = 0; float bd = 1e9f;
            for (int k = 0; k < K; ++k) { const float d = okDist2(&OK[i * 3], &cent[k * 3]); if (d < bd) { bd = d; bk = k; } }
            cl[i] = (uint8_t)bk;
        }
    });
    // mode filter, 3x3, a few passes: smooth piece borders
    auto modeFilter8 = [&](std::vector<uint8_t>& m, int passes) {
        std::vector<uint8_t> t(N);
        for (int p = 0; p < passes; ++p) {
            parallelRows(H, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
                    uint8_t v[9]; int n = 0;
                    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) v[n++] = m[(size_t)std::min(std::max(y + dy, 0), H - 1) * W + std::min(std::max(x + dx, 0), W - 1)];
                    int bc = 0; uint8_t bv = m[(size_t)y * W + x];
                    for (int a = 0; a < 9; ++a) { int c = 0; for (int b = 0; b < 9; ++b) c += v[a] == v[b]; if (c > bc || (c == bc && v[a] == m[(size_t)y * W + x])) { bc = c; bv = v[a]; } }
                    t[(size_t)y * W + x] = bc >= 4 ? bv : m[(size_t)y * W + x];
                }
            });
            m.swap(t);
        }
    };
    modeFilter8(cl, 2);
    // line art is a wall between pieces: two areas of the same colour on either
    // side of an outline (a pale face on a pale wall) stay separate pieces
    if (ropes) {
        Buf wall = line; minmax(wall, W, H, std::max(1, (int)(1.0f * u + 0.5f)), true);   // bridges small gaps in the line
        for (size_t i = 0; i < N; ++i) if (cl[i] != 255 && wall[i] > 0.5f) cl[i] = 254;
    }

    // ------------------------------------------------- 4. pieces ----
    std::vector<int> lab(N, -1);
    int nReg = 0;
    {
        std::vector<int> stack;
        for (size_t s = 0; s < N; ++s) {
            if (lab[s] >= 0 || cl[s] >= 254) continue;
            const uint8_t c = cl[s]; const int id = nReg++;
            lab[s] = id; stack.push_back((int)s);
            while (!stack.empty()) {
                const int i = stack.back(); stack.pop_back();
                const int x = i % W, y = i / W;
                const int nb[4] = { x > 0 ? i - 1 : -1, x < W - 1 ? i + 1 : -1, y > 0 ? i - W : -1, y < H - 1 ? i + W : -1 };
                for (int k = 0; k < 4; ++k) { const int j = nb[k]; if (j >= 0 && lab[j] < 0 && cl[j] == c) { lab[j] = id; stack.push_back(j); } }
            }
        }
    }
    // the line pixels join the piece next to them (grow labels into the walls)
    if (ropes) {
        std::vector<int> t;
        for (int pass = 0; pass < 64; ++pass) {
            t = lab; int changed = 0;
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                if (lab[i] >= 0 || cl[i] != 254) continue;
                int l = -1;
                if (x > 0 && lab[i - 1] >= 0) l = lab[i - 1]; else if (x < W - 1 && lab[i + 1] >= 0) l = lab[i + 1];
                else if (y > 0 && lab[i - W] >= 0) l = lab[i - W]; else if (y < H - 1 && lab[i + W] >= 0) l = lab[i + W];
                if (l >= 0) { t[i] = l; ++changed; }
            }
            lab.swap(t);
            if (!changed) break;
        }
        for (size_t i = 0; i < N; ++i) if (lab[i] < 0 && cl[i] == 254) { cl[i] = 255; }   // isolated: treat as empty
    }
    st.piecesBeforeMerge = nReg;
    std::vector<double> area(nReg, 0), sr(nReg, 0), sgc(nReg, 0), sbc(nReg, 0), so((size_t)nReg * 3, 0);
    for (size_t i = 0; i < N; ++i) { const int l = lab[i]; if (l < 0) continue; area[l] += 1; sr[l] += CR[i]; sgc[l] += CG[i]; sbc[l] += CB[i]; for (int c = 0; c < 3; ++c) so[(size_t)l * 3 + c] += OK[i * 3 + c]; }
    std::vector<std::vector<std::pair<int, int>>> adj(nReg);
    {
        std::unordered_map<uint64_t, int> pc; pc.reserve(N / 20 + 16);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const int a = lab[(size_t)y * W + x]; if (a < 0) continue;
            if (x + 1 < W) { const int b = lab[(size_t)y * W + x + 1]; if (b >= 0 && b != a) ++pc[a < b ? ((uint64_t)a << 32) | (uint32_t)b : ((uint64_t)b << 32) | (uint32_t)a]; }
            if (y + 1 < H) { const int b = lab[(size_t)(y + 1) * W + x]; if (b >= 0 && b != a) ++pc[a < b ? ((uint64_t)a << 32) | (uint32_t)b : ((uint64_t)b << 32) | (uint32_t)a]; }
        }
        for (auto& kv : pc) { const int a = (int)(kv.first >> 32), b = (int)(kv.first & 0xFFFFFFFFu); adj[a].push_back({ b, kv.second }); adj[b].push_back({ a, kv.second }); }
    }
    std::vector<int> par(nReg); for (int i = 0; i < nReg; ++i) par[i] = i;
    auto find = [&](int a) { while (par[a] != a) { par[a] = par[par[a]]; a = par[a]; } return a; };
    std::vector<char> keepFlag(nReg, 0);
    {
        const float minArea = std::max(3.0f, 0.55f * simp * simp * (1.0f - 0.8f * P.keep));
        const float tinyArea = std::max(3.0f, 5.0f * u * u);
        const float thr = lerpf(0.42f, 0.09f, P.keep);
        std::vector<int> order(nReg); for (int i = 0; i < nReg; ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return area[a] < area[b] || (area[a] == area[b] && a < b); });
        for (int pass = 0; pass < 4; ++pass) {
            int merges = 0;
            for (int a0 : order) {
                const int a = find(a0);
                if (a != a0 || area[a] >= minArea || keepFlag[a]) continue;
                // neighbours with shared border (resolved through the merges so far)
                std::vector<std::pair<int, int>> nb;
                for (auto& e : adj[a]) { const int b = find(e.first); if (b == a) continue; bool f = false; for (auto& q : nb) if (q.first == b) { q.second += e.second; f = true; break; } if (!f) nb.push_back({ b, e.second }); }
                if (nb.empty()) continue;
                float ma[3] = { (float)(so[a * 3] / area[a]), (float)(so[a * 3 + 1] / area[a]), (float)(so[a * 3 + 2] / area[a]) };
                int best = -1; float bs = -1, bdist = 0;
                for (auto& q : nb) {
                    const int b = q.first; float mb[3] = { (float)(so[b * 3] / area[b]), (float)(so[b * 3 + 1] / area[b]), (float)(so[b * 3 + 2] / area[b]) };
                    const float d = std::sqrt(okDist2(ma, mb));
                    const float s = (float)q.second / (0.06f + d);
                    if (s > bs) { bs = s; best = b; bdist = d; }
                }
                if (area[a] >= tinyArea && bdist > thr) { keepFlag[a] = 1; continue; }
                par[a] = best; area[best] += area[a]; sr[best] += sr[a]; sgc[best] += sgc[a]; sbc[best] += sbc[a];
                for (int c = 0; c < 3; ++c) so[best * 3 + c] += so[a * 3 + c];
                adj[best].insert(adj[best].end(), adj[a].begin(), adj[a].end()); adj[a].clear(); adj[a].shrink_to_fit();
                ++merges;
            }
            if (!merges) break;
        }
    }
    // compact ids
    std::vector<int> remap(nReg, -1); int nP = 0;
    for (int i = 0; i < nReg; ++i) if (find(i) == i) remap[i] = nP++;
    for (int i = 0; i < nReg; ++i) if (keepFlag[i] && find(i) == i) ++st.kept;
    std::vector<float> pc3((size_t)nP * 3);
    for (int i = 0; i < nReg; ++i) if (remap[i] >= 0) { const int p = remap[i]; pc3[p * 3] = (float)(sr[i] / area[i]); pc3[p * 3 + 1] = (float)(sgc[i] / area[i]); pc3[p * 3 + 2] = (float)(sbc[i] / area[i]); }
    for (size_t i = 0; i < N; ++i) if (lab[i] >= 0) lab[i] = remap[find(lab[i])];
    // smooth the merged borders: 3x3 mode on piece ids
    {
        std::vector<int> t(N);
        for (int p = 0; p < 2; ++p) {
            parallelRows(H, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
                    const size_t i = (size_t)y * W + x; int v[9]; int n = 0;
                    if (lab[i] < 0) { t[i] = -1; continue; }
                    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) v[n++] = lab[(size_t)std::min(std::max(y + dy, 0), H - 1) * W + std::min(std::max(x + dx, 0), W - 1)];
                    int bc = 0, bv = lab[i];
                    for (int a = 0; a < 9; ++a) { if (v[a] < 0) continue; int c = 0; for (int b = 0; b < 9; ++b) c += v[a] == v[b]; if (c > bc || (c == bc && v[a] == lab[i])) { bc = c; bv = v[a]; } }
                    t[i] = bc >= 5 ? bv : lab[i];
                }
            });
            lab.swap(t);
        }
    }
    st.pieces = nP;

    // ---------------------------------------------- background pieces ----
    std::vector<char> bgPiece(nP, 0);
    if (!hasAlpha && P.background != BG_KEEP && nP > 1) {
        std::vector<double> border(nP, 0), parea(nP, 0);
        for (size_t i = 0; i < N; ++i) if (lab[i] >= 0) parea[lab[i]] += 1;
        double per = 0;
        for (int x = 0; x < W; ++x) { if (lab[x] >= 0) border[lab[x]]++; if (lab[(size_t)(H - 1) * W + x] >= 0) border[lab[(size_t)(H - 1) * W + x]]++; per += 2; }
        for (int y = 0; y < H; ++y) { if (lab[(size_t)y * W] >= 0) border[lab[(size_t)y * W]]++; if (lab[(size_t)y * W + W - 1] >= 0) border[lab[(size_t)y * W + W - 1]]++; per += 2; }
        for (int p = 0; p < nP; ++p) if (border[p] >= 0.10 * per && parea[p] >= 0.015 * N) bgPiece[p] = 1;
    }
    std::vector<uint8_t> bg(N);
    size_t nbg = 0;
    for (size_t i = 0; i < N; ++i) { bg[i] = (lab[i] < 0 || bgPiece[lab[i]]) ? 1 : 0; nbg += bg[i]; }
    st.bgFrac = (float)nbg / (float)N;
    const bool backdrop = P.background == BG_BACKDROP && nbg > 0;
    if (backdrop) for (size_t i = 0; i < N; ++i) if (bg[i]) lab[i] = -2;   // the backdrop board is one big piece

    // --------------------------------------------- 5. distance + height ----
    Buf D(N);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const size_t i = (size_t)y * W + x; const int l = lab[i];
        bool edge = false;
        if (x > 0 && lab[i - 1] != l) edge = true; else if (x < W - 1 && lab[i + 1] != l) edge = true;
        else if (y > 0 && lab[i - W] != l) edge = true; else if (y < H - 1 && lab[i + W] != l) edge = true;
        D[i] = edge ? 0.0f : 1e11f;
    }
    edt(D, W, H);
    for (size_t i = 0; i < N; ++i) D[i] += 0.5f;
    std::vector<float> maxD(nP + 1, 0.0f);
    for (size_t i = 0; i < N; ++i) if (lab[i] >= 0) maxD[lab[i]] = std::max(maxD[lab[i]], D[i]);

    // pillow: parabolic edge up to a cap radius, plus a broad dome on big pieces
    const float capR = std::max(5.0f * u, simp * 1.5f);
    Buf Hp(N), Hb(N);
    parallelRows(H, [&](int y0, int y1) {
        for (size_t i = (size_t)y0 * W; i < (size_t)y1 * W; ++i) {
            const int l = lab[i];
            if (l == -1) { Hp[i] = 0; Hb[i] = 0; continue; }
            const float md = l >= 0 ? maxD[l] : 1e6f;
            const float Rr = std::max(1.0f, std::min(md, capR));
            const float t = std::min(D[i] / Rr, 1.0f);
            const float amp = (l == -2 ? 0.35f : 0.55f) * Rr;
            Hp[i] = amp * (1.0f - (1.0f - t) * (1.0f - t));
            Hb[i] = l == -2 ? 0.0f : std::min(D[i], 140.0f * u);
        }
    });
    gauss(Hp, W, H, 1.2f * u + 0.06f * capR);
    gauss(Hb, W, H, 9.0f * u);
    Buf Hh(N);
    const float creaseW = 1.6f * u + 0.10f * simp, creaseD = 3.2f * u;
    parallelRows(H, [&](int y0, int y1) {
        for (size_t i = (size_t)y0 * W; i < (size_t)y1 * W; ++i) {
            if (lab[i] == -1) { Hh[i] = 0; continue; }
            const float big = std::sqrt(std::max(0.0f, Hb[i])) * std::sqrt(u) * 1.8f;
            const float q = D[i] / creaseW;
            const float groove = creaseD * std::exp(-q * q);
            Hh[i] = P.volume * (Hp[i] + big) - P.crease * groove;
        }
    });

    // ropes over the line art
    Buf rope(N, 0.0f), ropeH(N, 0.0f), RR, RG, RB;
    if (ropes) {
        Buf DL(N);
        for (size_t i = 0; i < N; ++i) DL[i] = line[i] > 0.45f ? 0.0f : 1e11f;
        edt(DL, W, H);
        const float e = (0.8f + 1.4f * std::min(P.lineArt, 2.0f)) * u;
        for (size_t i = 0; i < N; ++i) {
            const float c = std::max(0.0f, e - DL[i]);
            ropeH[i] = DL[i] <= 0.0f ? e : std::sqrt(std::max(0.0f, c * (2.0f * e - c)));
            rope[i] = saturate(e - DL[i] + 0.5f);
        }
        gauss(ropeH, W, H, 0.45f * e + 0.4f);
        gauss(rope, W, H, 0.5f * u);
        // the rope's clay colour: the line's own colour spread over its width
        RR.resize(N); RG.resize(N); RB.resize(N); Buf w(N);
        for (size_t i = 0; i < N; ++i) { const float lu = 0.299f * R[i] + 0.587f * G[i] + 0.114f * B[i]; const float q = line[i] * line[i] * (1.05f - lu) * (1.05f - lu); w[i] = q; RR[i] = R[i] * q; RG[i] = G[i] * q; RB[i] = B[i] * q; }
        const float sg = e * 0.8f + 1.0f;
        gauss(w, W, H, sg); gauss(RR, W, H, sg); gauss(RG, W, H, sg); gauss(RB, W, H, sg);
        for (size_t i = 0; i < N; ++i) {
            const float q = std::max(w[i], 1e-4f);
            RR[i] /= q; RG[i] /= q; RB[i] /= q;
            if (bg[i]) rope[i] = 0.0f;
        }
        for (size_t i = 0; i < N; ++i) { const float a = rope[i] * std::min(1.0f, P.lineArt); Hh[i] += a * ropeH[i] * 1.15f; rope[i] = a; }
    }

    // ------------------------------------------------- 6. surface marks ----
    const float fpR = std::max(3.0f, P.fpSize * u * 0.5f);
    const float fpCell = fpR * 3.4f;
    const float fpPer = fpR / 5.2f;
    const float tmCell = 38.0f * u;
    const float grainS = 1.0f / (1.7f * u), lumpS = 1.0f / (44.0f * u), dentS = 1.0f / (9.0f * u);
    const float lumpShift = rs * 0.35f;
    Buf Dm(N);       // the marks only (for debug + to keep them out of AO)
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            const size_t i = (size_t)y * W + x;
            if (lab[i] == -1) { Dm[i] = 0; continue; }
            const float fade = smoothstepf(0.5f * u, 5.0f * u, D[i]) * (1.0f - 0.85f * rope[i]);
            const bool board = lab[i] == -2;
            float h = 0;
            // lumps + dents (shift a little each drawing when re-sculpting)
            const float ox = (h01(dseed, 3u) - 0.5f) * lumpShift, oy = (h01(dseed, 4u) - 0.5f) * lumpShift;
            h += P.lumps * 3.0f * u * (fbm2(x * lumpS + ox + 13.1f, y * lumpS + oy + 7.7f, seed + 5u) - 0.5f) * 2.0f;
            h += P.lumps * 0.45f * u * (vnoise2(x * dentS + ox * 3, y * dentS + oy * 3, seed + 9u) - 0.5f) * 2.0f;
            // grain: static and per-drawing, blended by Re-sculpt
            const float g0 = vnoise2(x * grainS, y * grainS, seed + 31u), g1 = vnoise2(x * grainS, y * grainS, dseed + 37u);
            h += P.grain * 0.32f * u * (lerpf(g0, g1, rs) - 0.5f) * 2.0f;
            // fingerprints
            if (P.fingerprints > 0.001f) {
                const int cx = (int)std::floor(x / fpCell), cy = (int)std::floor(y / fpCell);
                for (int j = -1; j <= 1; ++j) for (int k = -1; k <= 1; ++k) {
                    const uint32_t cid = hmix((uint32_t)(cx + k) * 73856093u ^ (uint32_t)(cy + j) * 19349663u, seed + 71u);
                    // re-sculpt: some prints are wiped and pressed again elsewhere each drawing
                    const bool redo = h01(cid, dseed, 1u) < rs * 0.45f;
                    const uint32_t pid = redo ? hmix(cid, dseed) : cid;
                    const float dens = std::min(0.95f, P.fingerprints * (board ? 0.5f : 0.85f));
                    if (h01(pid, 2u) >= dens) continue;
                    const float jx = (h01(cid, dseed, 5u) - 0.5f) * 0.25f * rs * fpCell, jy = (h01(cid, dseed, 6u) - 0.5f) * 0.25f * rs * fpCell;
                    const float px = (cx + k + 0.15f + 0.7f * h01(pid, 3u)) * fpCell + jx, py = (cy + j + 0.15f + 0.7f * h01(pid, 4u)) * fpCell + jy;
                    const float dx = x - px, dy = y - py;
                    const float rad = fpR * (0.75f + 0.5f * h01(pid, 7u));
                    if (dx * dx + dy * dy > rad * rad * 1.4f) continue;
                    const float an = h01(pid, 8u) * 2.0f * kPI, ca = std::cos(an), sa = std::sin(an);
                    const float asp = 0.62f + 0.2f * h01(pid, 9u);
                    const float lu = (dx * ca + dy * sa) / rad, lv = (-dx * sa + dy * ca) / (rad * asp);
                    const float r2 = lu * lu + lv * lv;
                    if (r2 >= 1.0f) continue;
                    const float pad = 1.0f - r2;
                    const float ridge = fingerprint(lu, lv, fpPer / rad, h01(pid, 10u) < 0.5f ? 0 : 1, 0.6f + 0.8f * h01(pid, 11u));
                    // smudged: a soft noise wipes part of the print away
                    const float sm = smoothstepf(0.30f, 0.62f, vnoise2(lu * 1.6f + 9.0f * h01(pid, 12u), lv * 1.6f, pid));
                    const float edgeF = smoothstepf(0.0f, 0.35f, pad);
                    const float depth = (0.55f + 0.45f * std::min(P.fingerprints, 2.0f)) * 0.9f * u;
                    h -= depth * edgeF * (0.45f * pad + sm * 0.85f * ridge);
                }
            }
            // tool marks: short scrapes that follow the piece (along its border direction)
            if (P.toolMarks > 0.001f && !board) {
                const int cx = (int)std::floor(x / tmCell), cy = (int)std::floor(y / tmCell);
                for (int j = -1; j <= 1; ++j) for (int k = -1; k <= 1; ++k) {
                    const uint32_t cid = hmix((uint32_t)(cx + k) * 83492791u ^ (uint32_t)(cy + j) * 2971215073u, seed + 131u);
                    const bool redo = h01(cid, dseed, 2u) < rs * 0.45f;
                    const uint32_t pid = redo ? hmix(cid, dseed + 5u) : cid;
                    if (h01(pid, 1u) >= std::min(0.9f, P.toolMarks * 0.6f)) continue;
                    const float px = (cx + k + h01(pid, 3u)) * tmCell, py = (cy + j + h01(pid, 4u)) * tmCell;
                    const int ix = std::min(std::max((int)px, 1), W - 2), iy = std::min(std::max((int)py, 1), H - 2);
                    const size_t ci = (size_t)iy * W + ix;
                    if (lab[ci] < 0 || lab[ci] != lab[i]) continue;          // a mark stays on its own piece
                    float gx = D[ci + 1] - D[ci - 1], gy = D[ci + W] - D[ci - W];
                    const float gl = std::sqrt(gx * gx + gy * gy);
                    float tx, ty;
                    if (gl > 0.3f && D[ci] < capR * 1.6f) { tx = -gy / gl; ty = gx / gl; }
                    else { const float an = h01(pid, 5u) * 2.0f * kPI; tx = std::cos(an); ty = std::sin(an); }
                    const float len = (13.0f + 18.0f * h01(pid, 6u)) * u, wid = (2.6f + 2.4f * h01(pid, 7u)) * u;
                    const float dx = x - px, dy = y - py;
                    float al = dx * tx + dy * ty, ac = -dx * ty + dy * tx;
                    if (std::fabs(al) > len + wid || std::fabs(ac) > wid * 3.0f + 0.4f * len) continue;
                    const float bend = (h01(pid, 8u) - 0.5f) * 0.6f / len;     // a slight arc
                    ac -= bend * al * al;
                    const float t = ac / wid;
                    if (std::fabs(t) > 2.0f) continue;
                    const float along = smoothstepf(-len - wid, -len + wid, al) * (1.0f - smoothstepf(len - 2.0f * wid, len + wid, al));
                    float prof = std::fabs(t) < 1.0f ? -(1.0f - t * t) : 0.0f;
                    prof += 0.4f * std::exp(-((std::fabs(t) - 1.2f) / 0.3f) * ((std::fabs(t) - 1.2f) / 0.3f));   // clay pushed up at the sides
                    if (h01(pid, 9u) < 0.4f) prof *= 0.75f + 0.25f * std::cos(3.0f * kPI * t);              // a toothed loop tool
                    // the scrape is deepest where the tool went in and fades as it lifts
                    const float press = 0.6f + 0.4f * smoothstepf(len, -len, al);
                    h += (0.6f + 0.6f * std::min(P.toolMarks, 2.0f)) * 1.2f * u * prof * along * press;
                }
            }
            Dm[i] = h * fade;
        }
    });
    for (size_t i = 0; i < N; ++i) Hh[i] += Dm[i];

    // occlusion height: the subject stands proud of the backdrop board
    Buf Ho = Hh;
    if (backdrop) {
        Buf sub(N); for (size_t i = 0; i < N; ++i) sub[i] = lab[i] >= 0 ? 1.0f : 0.0f;
        gauss(sub, W, H, 1.0f * u);
        const float lift = std::max(8.0f * u, simp * 1.2f);
        for (size_t i = 0; i < N; ++i) Ho[i] += sub[i] * lift;
    }
    Buf ao1 = Ho, ao2 = Ho;
    gauss(ao1, W, H, 3.5f * u); gauss(ao2, W, H, 14.0f * u);

    // -------------------------------------------------- 7. albedo ----
    Buf AR(N), AG(N), AB(N);
    for (size_t i = 0; i < N; ++i) {
        const int l = lab[i];
        if (l >= 0) { AR[i] = pc3[l * 3]; AG[i] = pc3[l * 3 + 1]; AB[i] = pc3[l * 3 + 2]; }
        else if (l == -2) { AR[i] = P.backdrop[0]; AG[i] = P.backdrop[1]; AB[i] = P.backdrop[2]; }
        else { AR[i] = R[i]; AG[i] = G[i]; AB[i] = B[i]; }
    }
    {   // colour smudged across seams by fingers
        Buf sr2 = AR, sg2 = AG, sb2 = AB;
        const float sgm = 1.6f * u;
        gauss(sr2, W, H, sgm); gauss(sg2, W, H, sgm); gauss(sb2, W, H, sgm);
        for (size_t i = 0; i < N; ++i) {
            const float w = 0.55f * std::exp(-D[i] / (1.3f * u));
            AR[i] = lerpf(AR[i], sr2[i], w); AG[i] = lerpf(AG[i], sg2[i], w); AB[i] = lerpf(AB[i], sb2[i], w);
        }
    }

    // ------------------------------------------------- 8. light it ----
    const float flick = 1.0f + P.flicker * 0.10f * (h01(dseed, 201u) - 0.5f) * 2.0f;
    const float lang = P.lightAngle + P.flicker * 0.06f * (h01(dseed, 202u) - 0.5f);
    const float ce = std::cos(P.lightHeight), se = std::sin(P.lightHeight);
    const float Lx = ce * std::sin(lang), Ly = -ce * std::cos(lang), Lz = se;
    float Hx = Lx, Hy = Ly, Hz = Lz + 1.0f; { const float n = std::sqrt(Hx * Hx + Hy * Hy + Hz * Hz); Hx /= n; Hy /= n; Hz /= n; }
    const float tanE = se / std::max(0.05f, ce);
    const float lxy = std::sqrt(Lx * Lx + Ly * Ly) > 1e-4f ? std::sqrt(Lx * Lx + Ly * Ly) : 1.0f;
    const float sdx = Lx / lxy, sdy = Ly / lxy;
    const float warm = P.warmth;
    const float lightC[3] = { 1.0f + 0.10f * warm + 0.03f, 1.0f + 0.02f * warm, 1.0f - 0.14f * warm - 0.03f };
    const float ambC[3] = { 0.92f - 0.06f * warm, 0.96f, 1.04f + 0.04f * warm };
    const float sat = P.saturation;
    const int view = P.view;
    // exposure: a flat, unoccluded patch facing the camera shows its own colour
    const float expo = 0.96f / (0.40f + 0.95f * saturate((Lz + P.wrap) / (1.0f + P.wrap)));
    std::vector<PF_Pixel> out(N);
    parallelRows(H, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) for (int x = 0; x < W; ++x) {
            const size_t i = (size_t)y * W + x;
            PF_Pixel& o = out[i];
            if (lab[i] == -1 && !(backdrop)) {
                // nothing here: keep the source pixel's transparency
                o = *src.px(x, y);              // the faint anti-aliased fringe, as it was
                continue;
            }
            if (bg[i] && P.background == BG_TRANSPARENT) { o.alpha = 0; o.red = o.green = o.blue = 0; continue; }
            // normal
            const int xm = std::max(x - 1, 0), xp = std::min(x + 1, W - 1), ym = std::max(y - 1, 0), yp = std::min(y + 1, H - 1);
            const float hx = (Hh[(size_t)y * W + xp] - Hh[(size_t)y * W + xm]) / (float)(xp - xm);
            const float hy = (Hh[(size_t)yp * W + x] - Hh[(size_t)ym * W + x]) / (float)(yp - ym);
            float nx = -hx, ny = -hy, nz = 1.0f; { const float n = 1.0f / std::sqrt(nx * nx + ny * ny + 1.0f); nx *= n; ny *= n; nz *= n; }
            const float ndl = nx * Lx + ny * Ly + nz * Lz;
            const float diff = saturate((ndl + P.wrap) / (1.0f + P.wrap));
            // occlusion: pits relative to the neighbourhood, two scales
            const float o1 = saturate((ao1[i] - Ho[i]) / (2.6f * u));
            const float o2 = saturate((ao2[i] - Ho[i]) / (7.0f * u));
            float occ = 1.0f - P.occlusion * (0.50f * o1 + 0.45f * o2);
            // contact shadow toward the lamp
            float sh = 0;
            {
                const float stp = 1.6f * u;
                for (int k = 1; k <= 12; ++k) {
                    const float d = k * stp * (1.0f + 0.15f * k);
                    const int sx = (int)(x + sdx * d + 0.5f), sy = (int)(y + sdy * d + 0.5f);
                    if (sx < 0 || sy < 0 || sx >= W || sy >= H) break;
                    const float rise = Ho[(size_t)sy * W + sx] - Ho[i] - d * tanE;
                    if (rise > 0) sh = std::max(sh, rise / (1.5f * u + 0.35f * d));
                }
                sh = saturate(sh);
            }
            const float shadow = 1.0f - std::min(1.0f, P.occlusion * 1.15f) * 0.85f * sh;
            // albedo: saturation, slight per-piece-and-place variation, dirt
            float a[3] = { AR[i], AG[i], AB[i] };
            if (rope[i] > 0.0f) {
                float rc[3] = { RR[i], RG[i], RB[i] };
                const float rl = 0.299f * rc[0] + 0.587f * rc[1] + 0.114f * rc[2];
                const float lift = std::max(0.0f, 0.10f - rl);            // black clay is never pure black
                for (int c = 0; c < 3; ++c) rc[c] = rc[c] + lift * (c == 0 ? 1.15f : c == 1 ? 1.0f : 0.85f);
                for (int c = 0; c < 3; ++c) a[c] = lerpf(a[c], rc[c], rope[i]);
            }
            {
                const float lm = 0.299f * a[0] + 0.587f * a[1] + 0.114f * a[2];
                for (int c = 0; c < 3; ++c) a[c] = saturate(lm + (a[c] - lm) * sat);
                const float v = (fbm2(x / (90.0f * u), y / (90.0f * u), seed + 301u) - 0.5f) * 0.08f * P.colourVar;
                const float hv = (vnoise2(x / (70.0f * u), y / (70.0f * u), seed + 307u) - 0.5f) * 0.03f * P.colourVar;
                a[0] *= 1.0f + v + hv; a[1] *= 1.0f + v; a[2] *= 1.0f + v - hv;
                // dirt: tiny darker specks picked up from the table
                const float dd = vnoise2(x / (2.2f * u), y / (2.2f * u), seed + 401u + (uint32_t)(rs > 0.5f ? P.drawing : 0));
                if (dd > 0.93f) { const float k = 1.0f - 0.22f * smoothstepf(0.93f, 0.98f, dd) * P.grain; for (int c = 0; c < 3; ++c) a[c] *= k; }
                // dust settles in the creases
                const float dust = 0.25f * o1 * P.occlusion;
                for (int c = 0; c < 3; ++c) a[c] = lerpf(a[c], 0.45f * (0.299f * a[0] + 0.587f * a[1] + 0.114f * a[2]) + 0.1f, dust);
            }
            // light
            const float amb = 0.30f + 0.10f * nz;
            float col[3];
            const float kd = 0.95f * flick;
            for (int c = 0; c < 3; ++c) col[c] = expo * a[c] * (amb * ambC[c] * occ + kd * diff * shadow * lightC[c] * (0.55f + 0.45f * occ));
            // subsurface: light bleeds warm into thin edges and the terminator
            {
                const int l = lab[i];
                const float thin = std::exp(-D[i] / (4.0f * u)) * (1.0f - std::exp(-D[i] / (0.8f * u)) * 0.6f);
                const float small = l >= 0 ? std::exp(-maxD[l] / (10.0f * u)) : 0.0f;
                const float term = saturate(1.0f - std::fabs(ndl - 0.08f) / 0.32f);
                const float k = P.sss * (0.30f * (thin + small + rope[i] * 0.5f) * (0.35f + 0.65f * diff) * shadow + 0.22f * term * occ) * flick;
                const float sc[3] = { std::pow(saturate(a[0]), 0.7f), std::pow(saturate(a[1]), 1.1f) * 0.75f, std::pow(saturate(a[2]), 1.5f) * 0.55f };
                for (int c = 0; c < 3; ++c) col[c] += k * sc[c] * lightC[c];
            }
            // satin sheen: a wide lobe plus a softer, sharper core
            {
                const float ndh = saturate(nx * Hx + ny * Hy + nz * Hz);
                const float g = P.gloss;
                const float lobe = std::pow(ndh, g) * 0.20f + std::pow(ndh, g * 4.0f) * 0.12f * std::min(1.0f, g / 12.0f);
                const float fres = 0.04f + 0.25f * std::pow(1.0f - nz, 3.0f);
                const float s = P.sheen * (lobe * (0.6f + 0.4f * diff) + fres * 0.10f * diff) * shadow * flick * (0.4f + 0.6f * occ);
                const float lm = 0.299f * a[0] + 0.587f * a[1] + 0.114f * a[2];
                for (int c = 0; c < 3; ++c) col[c] += s * lerpf(1.0f, a[c] / std::max(0.05f, lm), 0.25f) * lightC[c];
            }
            // gentle shoulder so highlights roll off like a photo of a set
            for (int c = 0; c < 3; ++c) { const float v = col[c]; col[c] = v < 0.85f ? v : 0.85f + 0.15f * (1.0f - std::exp(-(v - 0.85f) / 0.15f)); }
            if (view == VIEW_PIECES) { col[0] = a[0]; col[1] = a[1]; col[2] = a[2]; }
            else if (view == VIEW_HEIGHT) { const float v = saturate(0.5f + Hh[i] / (24.0f * u)); col[0] = col[1] = col[2] = v; }
            else if (view == VIEW_SHADING) { const float v = (amb * occ + kd * diff * shadow) * 0.8f; col[0] = col[1] = col[2] = v; }
            else if (view == VIEW_LINES) { col[0] = line[i]; col[1] = rope[i]; col[2] = lab[i] >= 0 ? h01((uint32_t)lab[i], 9u) : 0.0f; }
            o.red = to8(col[0]); o.green = to8(col[1]); o.blue = to8(col[2]);
            float al = backdrop ? 1.0f : A[i];
            if (P.background == BG_TRANSPARENT && lab[i] >= 0) al = std::max(al, 0.0f);
            o.alpha = to8(al);
        }
    });

    // ------------------------------------------- 9. camera bump & write ----
    const float bump = P.bump * u;
    if (bump > 0.01f) {
        const float bx = (h01(dseed, 501u) - 0.5f) * 2.0f * bump, by = (h01(dseed, 502u) - 0.5f) * 2.0f * bump;
        const float rot = (h01(dseed, 503u) - 0.5f) * 2.0f * P.bump * 0.0012f;   // ~0.07 deg per px of bump
        const bool full = (!hasAlpha || backdrop) && P.background != BG_TRANSPARENT;
        const float zoom = full ? 1.0f + (2.0f * bump + std::fabs(rot) * 0.5f * (W + H)) / (float)std::min(W, H) : 1.0f;
        const float cx = W * 0.5f, cy = H * 0.5f, cr = std::cos(rot), sr2 = std::sin(rot);
        Img tmp; tmp.base = out.data(); tmp.w = W; tmp.h = H; tmp.rowbytes = W * (int)sizeof(PF_Pixel);
        parallelRows(H, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) { PF_Pixel* d = dst.row(y);
                for (int x = 0; x < W; ++x) {
                    const float dx = (x - cx) / zoom, dy = (y - cy) / zoom;
                    const float sx = cx + cr * dx + sr2 * dy - bx, sy = cy - sr2 * dx + cr * dy - by;
                    if (!full && (sx < -0.5f || sy < -0.5f || sx > W - 0.5f || sy > H - 0.5f)) { d[x] = PF_Pixel{ 0, 0, 0, 0 }; continue; }
                    float s[4]; sampleBilinear(tmp, sx, sy, s);
                    // straight colour: weight by alpha so transparent black does not bleed in
                    d[x].alpha = to8x(s[0]);
                    if (s[0] > 0.5f && !full) {
                        float c[3] = { 0, 0, 0 }, wsum = 0;
                        const int x0 = (int)std::floor(clampf(sx, 0, (float)W - 1)), y0 = (int)std::floor(clampf(sy, 0, (float)H - 1));
                        const float fx = clampf(sx, 0, (float)W - 1) - x0, fy = clampf(sy, 0, (float)H - 1) - y0;
                        for (int j = 0; j < 2; ++j) for (int k = 0; k < 2; ++k) {
                            const PF_Pixel* p = tmp.px(std::min(x0 + k, W - 1), std::min(y0 + j, H - 1));
                            const float w = (k ? fx : 1 - fx) * (j ? fy : 1 - fy) * p->alpha;
                            c[0] += p->red * w; c[1] += p->green * w; c[2] += p->blue * w; wsum += w;
                        }
                        d[x].red = to8x(c[0] / wsum); d[x].green = to8x(c[1] / wsum); d[x].blue = to8x(c[2] / wsum);
                    } else { d[x].red = to8x(s[1]); d[x].green = to8x(s[2]); d[x].blue = to8x(s[3]); }
                }
            }
        });
    } else {
        for (int y = 0; y < H; ++y) std::memcpy(dst.row(y), out.data() + (size_t)y * W, sizeof(PF_Pixel) * (size_t)W);
    }
    return st;
}

} // namespace clay
} // namespace ztfx
