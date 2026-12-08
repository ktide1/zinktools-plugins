/*
 * ZTFX_CursedEnergy.h - the whole of ZT Cursed Energy: the anime cursed-energy
 * aura that hugs whatever it wraps (a fist, an arm, a sword, the upper body or
 * the whole figure), moved by a 2D fluid sim, in the four looks of the
 * reference frames:
 *
 *   Ink Tendrils         black dry-brush ink ribbons and loops orbiting the
 *                        shape, with frayed, clumpy ends (no fill)
 *   Ink-Outlined Flame   a pink fill with a thick ragged black ink rim that
 *                        streams back along the arm / blade like a flag, torn
 *                        into lanes and loose patches
 *   Glow Aura            a translucent teal body with a hot cyan inner edge,
 *                        a jagged black ink line and a soft outer glow; the
 *                        silhouette wobbles in lobes
 *   Miasma Blob          a soft purple translucent blob, denser at its edge,
 *                        smoky inside, no line
 *   Glow + Ink Loops     a soft cyan glow with black ink loops around it
 *
 * Shared by ZT_CursedEnergy.cpp, tests/cursedenergy_preview.cpp and
 * tests/cursedenergy_host_test.cpp. Portable C++17, CPU, 8 bpc, no I/O, no
 * state between frames: a frame is a pure function of (layer, previous frame
 * of the layer, params, time).
 *
 * HOW IT WORKS
 *
 * 1. Shape. The layer's alpha (or a Character Matte layer) is max-pooled onto
 *    a grid of 4 px @1080 cells (Half res sees the same grid in layer space),
 *    multiplied by the Focus weight: everything (Full Body), the top of the
 *    figure (Upper Body, a smooth taper), a disc round Point A (Hand / Fist),
 *    or a capsule from Point B to Point A (Arm, Weapon / Blade; the blade line
 *    itself always emits, so a thin sword is never lost).
 *
 * 2. Fluid. A 2D fluid (the ZT Fluid Aura solver, copied here under its own
 *    names: velocity + heat, semi-Lagrangian advection, MacCormack heat,
 *    buoyancy, curl-noise turbulence, vorticity confinement, red-black SOR
 *    pressure projection) runs on a domain cropped to the focused shape plus
 *    room to flow, on a layer-space lattice of up to 192 cells. Heat is
 *    emitted from the edge band of the FOCUSED shape, in patches, so tongues
 *    peel off the fist / arm / blade / body and curl. Buoyancy points along
 *    the Flow Direction; the layer's own motion (centroid now minus one frame
 *    earlier, read through the host) becomes a wind the other way (Trail
 *    Motion). Every frame re-simulates a 1.5 s window whose start snaps to
 *    0.67 s blocks, cross-fading the next block's run in, so the motion is
 *    continuous and each frame is a pure function of its time (24 fps
 *    lattice; Animate On holds drawings on 2s/3s; Drive = Progress scrubs it).
 *
 * 3. Field. The heat is upsampled (clamped Catmull-Rom) to the draw grid plus
 *    a hug band round the focused shape, so the aura always wraps it and the
 *    fluid pushes the contour out from there. F = signed px distance inside
 *    the heat contour (heat over its gradient near the edge, a true distance
 *    transform away from it).
 *
 * 4. Drawing. Fill colour/alpha come from F (hot inner edge, deeper body),
 *    the ink rim is a band 0 < F < w with ragged width, the glow is
 *    exp(F / width) outside. Tendrils are ISO-LINES of a smoothed copy of the
 *    heat at lower levels (further out), cut into strokes by a gate noise;
 *    stroke ends taper into a frayed clump, with dry-brush bristle gaps.
 *
 * 5. Layers. Behind (glow, fill, rim, back tendrils) goes under the character;
 *    Front (front tendrils, a body tint over the focused part) goes over it.
 *    Output: Composite, Effect Only, Behind Pass, Front Pass, Aura Matte.
 *
 * Coordinates: buffer pixels. P.unit = buffer height / 1080 (so all "px @1080"
 * sizes follow Half/Third/Quarter res); focus points are buffer pixels.
 */

#pragma once
#include "ZTFX_Common.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

namespace ztfx {
namespace cenergy {

enum Style { ST_TENDRILS = 1, ST_FLAME, ST_GLOW, ST_MIASMA, ST_GLOWLOOPS, ST_COUNT_ = ST_GLOWLOOPS };
enum Colours { CO_STYLE = 1, CO_TEAL, CO_PINK, CO_PURPLE, CO_CRIMSON, CO_INK, CO_GOLD, CO_GREEN, CO_BLUE, CO_CUSTOM };
enum Focus { FO_FULL = 1, FO_UPPER, FO_HAND, FO_ARM, FO_WEAPON };
enum FlowDir { FD_RISING = 1, FD_ALONG, FD_ANGLE };
enum Drive { DR_TIME = 1, DR_PROGRESS };
enum Output { OUT_COMPOSITE = 1, OUT_EFFECT, OUT_BEHIND, OUT_FRONT, OUT_MATTE };

struct Params {
    int style = ST_GLOW;
    int colours = CO_STYLE;
    float custom[3] = {0.25f, 0.95f, 0.85f};
    float intensity = 1.0f;       // 0 = no aura (passthrough), 2 = double
    float size = 120.0f;          // px @1080: how far the aura reaches
    int focus = FO_FULL;
    float ax = 0, ay = 0;         // Point A, buffer px (hand / fist / blade tip)
    float bx = 0, by = 0;         // Point B, buffer px (shoulder / hilt)
    float radius = 90.0f;         // px @1080
    int drive = DR_TIME;
    float progress = 0.0f;        // 0..1
    float progressSpan = 4.0f;    // seconds of motion per 100 % progress
    int animateOn = 0;            // 0 = from style, else 1..4 (holds of 24 fps)
    float boil = 1.0f;
    float speed = 1.0f;
    int flowDir = FD_RISING;
    float flowAngle = 0.0f;       // degrees, 0 = up, clockwise
    float stream = 1.0f;          // x style stream length
    float trail = 1.0f;           // x motion trail
    float orbit = 1.0f;
    float fill = 1.0f, ink = 1.0f, glow = 1.0f, tendrils = 1.0f, tendrilWidth = 1.0f, bodyTint = 1.0f;
    float front = 1.0f;
    int matteFrom = 1;            // 1 alpha, 2 luma
    int output = OUT_COMPOSITE;
    uint32_t seed = 1u;
    float unit = 1.0f;            // buffer px per px @1080
};

// what a style draws (px values are @1080)
struct Look {
    float sizeMul;
    float fillA, edgeA, edgeW, feather;    // fill alpha deep / at the edge, hot-edge width, soft edge
    float inkW, rag, spikes;               // ink rim width, rim raggedness, jagged spikes
    float glowA, glowW;                    // outer glow
    float stream, lanes, flutter, holes;   // flow tongues
    int tendrils; float tendrilW, tendrilFront, tendrilReach, tendrilWarp;
    float bodyTint, frontFill;
    float wobble, boilAmt, smoke;
    int hold; float orbit;
    int colours;
};

inline Look lookFor(int style) {
    Look L{};
    switch (style) {
    // sizeMul, fillA, edgeA, edgeW, feather, inkW, rag, spikes, glowA, glowW, stream, lanes, flutter, holes,
    // tendrils, tendrilW, tendrilFront, tendrilReach, tendrilWarp, bodyTint, frontFill, wobble, boilAmt, smoke, hold, orbit, colours
    case ST_TENDRILS:
        L = {1.3f, 0.0f, 0.0f, 20, 0, 0, 0, 0, 0.0f, 30, 1.3f, 0.5f, 0.4f, 0.0f, 6, 21.0f, 0.38f, 1.15f, 1.0f,
             0.0f, 0.0f, 0.6f, 1.0f, 0.0f, 2, 1.0f, CO_INK};
        break;
    case ST_FLAME:
        L = {1.35f, 0.6f, 0.86f, 26, 0, 20.0f, 0.8f, 0.4f, 0.08f, 26, 2.1f, 1.0f, 1.0f, 1.0f, 0, 9.0f, 0.5f, 0.7f, 1.0f,
             0.0f, 0.12f, 0.32f, 1.0f, 0.0f, 2, 0.4f, CO_PINK};
        break;
    case ST_MIASMA:
        L = {1.5f, 0.48f, 0.86f, 40, 9, 0.0f, 0.0f, 0.0f, 0.28f, 34, 0.45f, 0.4f, 0.3f, 0.15f, 0, 0, 0, 0, 1.0f,
             0.3f, 0.0f, 0.55f, 0.9f, 1.0f, 3, 0.6f, CO_PURPLE};
        break;
    case ST_GLOWLOOPS:
        L = {1.3f, 0.34f, 0.72f, 40, 26, 0.0f, 0.0f, 0.0f, 0.8f, 70, 0.4f, 0.3f, 0.3f, 0.0f, 3, 22.0f, 0.45f, 1.7f, 0.4f,
             0.22f, 0.0f, 0.5f, 1.0f, 0.0f, 2, 1.0f, CO_TEAL};
        break;
    case ST_GLOW:
    default:
        L = {1.15f, 0.55f, 1.0f, 30, 0, 9.0f, 0.7f, 0.9f, 0.3f, 14, 0.6f, 0.6f, 0.35f, 0.0f, 0, 0, 0, 0, 1.0f,
             0.28f, 0.0f, 0.78f, 1.0f, 0.0f, 2, 0.5f, CO_TEAL};
        break;
    }
    return L;
}

struct Palette { float hot[3], fill[3], deep[3], ink[3]; };

inline Palette paletteFor(int c, const float* custom) {
    auto P = [](float h0, float h1, float h2, float f0, float f1, float f2, float d0, float d1, float d2,
                float i0, float i1, float i2) {
        Palette p{{h0, h1, h2}, {f0, f1, f2}, {d0, d1, d2}, {i0, i1, i2}};
        return p;
    };
    switch (c) {
    case CO_PINK:    return P(1.00f, 0.80f, 0.90f, 0.94f, 0.40f, 0.64f, 0.62f, 0.10f, 0.36f, 0.05f, 0.02f, 0.04f);
    case CO_PURPLE:  return P(0.80f, 0.58f, 1.00f, 0.46f, 0.24f, 0.74f, 0.17f, 0.05f, 0.32f, 0.06f, 0.02f, 0.10f);
    case CO_CRIMSON: return P(1.00f, 0.62f, 0.50f, 0.86f, 0.12f, 0.17f, 0.36f, 0.02f, 0.06f, 0.05f, 0.00f, 0.02f);
    case CO_INK:     return P(0.42f, 0.42f, 0.46f, 0.10f, 0.10f, 0.12f, 0.03f, 0.03f, 0.04f, 0.015f, 0.015f, 0.02f);
    case CO_GOLD:    return P(1.00f, 0.96f, 0.72f, 1.00f, 0.74f, 0.22f, 0.60f, 0.30f, 0.03f, 0.08f, 0.04f, 0.00f);
    case CO_GREEN:   return P(0.86f, 1.00f, 0.62f, 0.42f, 0.90f, 0.22f, 0.10f, 0.36f, 0.05f, 0.02f, 0.04f, 0.01f);
    case CO_BLUE:    return P(0.74f, 0.88f, 1.00f, 0.22f, 0.46f, 1.00f, 0.05f, 0.12f, 0.42f, 0.01f, 0.02f, 0.05f);
    case CO_CUSTOM: {
        Palette p;
        for (int k = 0; k < 3; ++k) {
            const float v = saturate(custom[k]);
            p.fill[k] = v;
            p.hot[k] = lerpf(v, 1.0f, 0.62f);
            p.deep[k] = v * 0.34f;
            p.ink[k] = v * 0.05f;
        }
        return p;
    }
    case CO_TEAL:
    default:         return P(0.78f, 1.00f, 0.97f, 0.16f, 0.84f, 0.84f, 0.03f, 0.36f, 0.42f, 0.01f, 0.03f, 0.04f);
    }
}

// ------------------------------------------------------------------ util --
template <class F>
inline void parRows(int n, const F& fn) {
    unsigned hc = std::thread::hardware_concurrency();
    int nt = (int)std::max(1u, std::min(hc ? hc : 1u, 16u));
    if (n < 48) nt = 1;
    std::atomic<int> next(0);
    auto work = [&]() {
        for (;;) {
            const int y0 = next.fetch_add(4);
            if (y0 >= n) break;
            const int y1 = std::min(n, y0 + 4);
            for (int y = y0; y < y1; ++y) fn(y);
        }
    };
    if (nt == 1) { work(); return; }
    std::vector<std::thread> th;
    th.reserve((size_t)nt - 1);
    for (int i = 0; i < nt - 1; ++i) th.emplace_back(work);
    work();
    for (auto& t : th) t.join();
}

inline uint32_t hh3(int x, int y, int z, uint32_t s) {
    uint32_t h = (uint32_t)x * 0x8da6b343u ^ (uint32_t)y * 0xd8163841u ^ (uint32_t)z * 0xcb1ab31fu ^ s * 0x9e3779b9u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h;
}
inline float hf3(int x, int y, int z, uint32_t s) { return (hh3(x, y, z, s) & 0xFFFFFFu) / 16777216.0f; }

inline float vnoise3(float x, float y, float z, uint32_t s) {
    const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const int X = (int)fx, Y = (int)fy, Z = (int)fz;
    float tx = x - fx, ty = y - fy, tz = z - fz;
    tx = tx * tx * (3 - 2 * tx); ty = ty * ty * (3 - 2 * ty); tz = tz * tz * (3 - 2 * tz);
    const float a = lerpf(lerpf(hf3(X, Y, Z, s), hf3(X + 1, Y, Z, s), tx), lerpf(hf3(X, Y + 1, Z, s), hf3(X + 1, Y + 1, Z, s), tx), ty);
    const float b = lerpf(lerpf(hf3(X, Y, Z + 1, s), hf3(X + 1, Y, Z + 1, s), tx),
                          lerpf(hf3(X, Y + 1, Z + 1, s), hf3(X + 1, Y + 1, Z + 1, s), tx), ty);
    return lerpf(a, b, tz);
}
inline float fbm3(float x, float y, float z, uint32_t s) {
    return 0.62f * vnoise3(x, y, z, s) + 0.38f * vnoise3(x * 2.13f + 5.1f, y * 2.13f - 3.7f, z * 1.7f, s + 101u);
}
inline float vn2(float x, float y, uint32_t s) { return vnoise3(x, y, 0.37f, s); }

// flag-strip lanes: a coordinate across the flow (dx, dy), wavy along it. X, Y @1080 units
inline float laneNoise(float X, float Y, float dx, float dy, float zb, uint32_t sd) {
    const float across = (X * -dy + Y * dx) / 58.0f;
    const float along = (X * dx + Y * dy) / 150.0f;
    const float w = (vnoise3(along, across * 0.35f, zb * 0.5f, sd + 13u) - 0.5f) * 0.7f;
    return vnoise3(across + w, along * 0.12f, zb * 0.35f, sd + 14u);
}

inline float bilP(const std::vector<float>& f, int w, int h, float x, float y) {
    x = clampf(x, 0.0f, (float)(w - 1) - 0.001f);
    y = clampf(y, 0.0f, (float)(h - 1) - 0.001f);
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float tx = x - x0, ty = y - y0;
    const float* r0 = &f[(size_t)y0 * w];
    const float* r1 = &f[(size_t)y1 * w];
    return lerpf(lerpf(r0[x0], r0[x1], tx), lerpf(r1[x0], r1[x1], tx), ty);
}

// 1-D squared distance transform (Felzenszwalb)
inline void ceSqDist1D(const float* f, float* d, int n, std::vector<int>& v, std::vector<float>& z) {
    v.resize((size_t)n); z.resize((size_t)n + 1);
    int k = 0; v[0] = 0; z[0] = -1e20f; z[1] = 1e20f;
    for (int q = 1; q < n; ++q) {
        float s;
        for (;;) {
            const int p = v[k];
            s = ((f[q] + (float)q * q) - (f[p] + (float)p * p)) / (2.0f * (q - p));
            if (s <= z[k] && k > 0) { --k; continue; }
            if (s <= z[k]) { --k; }
            break;
        }
        if (k < 0) k = 0;
        ++k; v[k] = q; z[k] = s; z[k + 1] = 1e20f;
        if (k == 0) { v[0] = q; z[0] = -1e20f; }
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < (float)q) ++k;
        const float dq = (float)(q - v[k]);
        d[q] = dq * dq + f[v[k]];
    }
}

// Euclidean distance (cells) from every cell to the nearest cell with in[] true.
inline void ceDistField(const std::vector<uint8_t>& in, int w, int h, std::vector<float>& out) {
    const float INF = 1e12f;
    std::vector<float> g((size_t)w * h);
    for (size_t i = 0; i < g.size(); ++i) g[i] = in[i] ? 0.0f : INF;
    parRows(w, [&](int x) {
        std::vector<float> f((size_t)h), d((size_t)h), z; std::vector<int> v;
        for (int y = 0; y < h; ++y) f[y] = g[(size_t)y * w + x];
        ceSqDist1D(f.data(), d.data(), h, v, z);
        for (int y = 0; y < h; ++y) g[(size_t)y * w + x] = d[y];
    });
    out.resize(g.size());
    parRows(h, [&](int y) {
        std::vector<float> d((size_t)w), z; std::vector<int> v;
        ceSqDist1D(&g[(size_t)y * w], d.data(), w, v, z);
        for (int x = 0; x < w; ++x) out[(size_t)y * w + x] = std::sqrt(std::min(d[x], INF));
    });
}

inline void boxBlur(std::vector<float>& f, int w, int h, int r) {
    if (r <= 0) return;
    std::vector<float> t(f.size());
    parRows(h, [&](int y) {
        const float* s = &f[(size_t)y * w]; float* o = &t[(size_t)y * w];
        for (int x = 0; x < w; ++x) {
            float a = 0; int n = 0;
            for (int k = -r; k <= r; ++k) { const int xx = std::min(std::max(x + k, 0), w - 1); a += s[xx]; ++n; }
            o[x] = a / n;
        }
    });
    parRows(h, [&](int y) {
        float* o = &f[(size_t)y * w];
        for (int x = 0; x < w; ++x) {
            float a = 0; int n = 0;
            for (int k = -r; k <= r; ++k) { const int yy = std::min(std::max(y + k, 0), h - 1); a += t[(size_t)yy * w + x]; ++n; }
            o[x] = a / n;
        }
    });
}

inline float segDist(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = ax - bx, vy = ay - by;
    const float L2 = vx * vx + vy * vy;
    float t = L2 > 1e-6f ? ((px - bx) * vx + (py - by) * vy) / L2 : 0.0f;
    t = saturate(t);
    const float dx = px - (bx + vx * t), dy = py - (by + vy * t);
    return std::sqrt(dx * dx + dy * dy);
}

// premultiplied "over"
inline void over(float* dst, const float* c, float a) {
    dst[0] = c[0] * a + dst[0] * (1 - a);
    dst[1] = c[1] * a + dst[1] * (1 - a);
    dst[2] = c[2] * a + dst[2] * (1 - a);
    dst[3] = a + dst[3] * (1 - a);
}

// ----------------------------------------------------------------- fluid --
// The 2D fluid that moves the aura: velocity + heat, semi-Lagrangian
// advection, MacCormack heat, buoyancy along the flow direction, curl-noise
// turbulence, vorticity confinement and a red-black SOR pressure projection.
// Heat is emitted from the edge band of the FOCUSED shape (a fist, an arm, a
// blade line, the upper body or the whole figure), so tongues peel off exactly
// the part the aura wraps. Ported from the ZT Fluid Aura solver (no include:
// this header owns its copy, under its own names), generalised to any flow
// direction, a wind from the layer's own motion and a cropped sim domain.

// what the fluid does per style
struct SimLook {
    float buoy, turb, swirl, cool, tongue, push, spread, bodyEmit, len, hug, thresh;
};

inline SimLook simLookFor(int style) {
    // buoy, turb, swirl, cool, tongue, push, spread, bodyEmit, len, hug, thresh
    switch (style) {
    case ST_TENDRILS:  return {0.85f, 1.25f, 1.6f, 0.85f, 1.0f, 0.6f, 0.16f, 0.0f, 2.2f, 0.25f, 0.20f};
    case ST_FLAME:     return {1.15f, 1.0f, 1.0f, 0.95f, 1.5f, 0.45f, 0.14f, 0.0f, 2.3f, 0.22f, 0.20f};
    case ST_MIASMA:    return {0.35f, 1.15f, 1.5f, 0.75f, 0.6f, 1.1f, 0.22f, 0.25f, 1.8f, 0.50f, 0.17f};
    case ST_GLOWLOOPS: return {0.9f, 0.85f, 1.2f, 0.95f, 0.8f, 0.6f, 0.18f, 0.0f, 2.1f, 0.40f, 0.19f};
    case ST_GLOW:
    default:           return {1.0f, 0.95f, 1.15f, 1.0f, 1.0f, 0.5f, 0.16f, 0.0f, 2.1f, 0.40f, 0.20f};
    }
}

// time-coherent value noise: a field that scrolls and slowly re-draws itself
inline float flNoise(float x, float y, float t, uint32_t seed) {
    const float k = std::floor(t), f = t - k;
    const float u = f * f * (3.0f - 2.0f * f);
    const uint32_t s0 = seed + (uint32_t)(int32_t)k * 7919u, s1 = s0 + 7919u;
    return lerpf(vnoise2(x, y, s0), vnoise2(x + 17.3f, y + 9.1f, s1), u);
}

inline float flBil(const float* f, int w, int h, float x, float y) {
    x = clampf(x, 0.0f, (float)(w - 1));
    y = clampf(y, 0.0f, (float)(h - 1));
    const int x0 = std::min((int)x, w - 2 < 0 ? 0 : w - 2), y0 = std::min((int)y, h - 2 < 0 ? 0 : h - 2);
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float fx = x - x0, fy = y - y0;
    const float a = f[(size_t)y0 * w + x0], b = f[(size_t)y0 * w + x1];
    const float c = f[(size_t)y1 * w + x0], d = f[(size_t)y1 * w + x1];
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

// clamped Catmull-Rom: sharp like a cubic, never rings past the local min / max
inline float flCubic(const float* f, int w, int h, float x, float y) {
    x = clampf(x, 0.0f, (float)(w - 1));
    y = clampf(y, 0.0f, (float)(h - 1));
    const int xi = (int)x, yi = (int)y;
    const float fx = x - xi, fy = y - yi;
    auto wts = [](float t, float* k) {
        const float t2 = t * t, t3 = t2 * t;
        k[0] = -0.5f * t3 + t2 - 0.5f * t;
        k[1] = 1.5f * t3 - 2.5f * t2 + 1.0f;
        k[2] = -1.5f * t3 + 2.0f * t2 + 0.5f * t;
        k[3] = 0.5f * t3 - 0.5f * t2;
    };
    float kx[4], ky[4];
    wts(fx, kx); wts(fy, ky);
    float s = 0.0f, lo = 1e30f, hi = -1e30f;
    for (int j = 0; j < 4; ++j) {
        const int yy = std::min(std::max(yi - 1 + j, 0), h - 1);
        const float* r = f + (size_t)yy * w;
        float rs = 0.0f;
        for (int i = 0; i < 4; ++i) {
            const int xx = std::min(std::max(xi - 1 + i, 0), w - 1);
            rs += r[xx] * kx[i];
            if ((i == 1 || i == 2) && (j == 1 || j == 2)) { lo = std::min(lo, r[xx]); hi = std::max(hi, r[xx]); }
        }
        s += rs * ky[j];
    }
    return clampf(s, lo, hi);
}

// emitter on the sim grid
struct FlSil {
    int w = 0, h = 0;
    int ox = 0, oy = 0;            // grid origin, in cells of the layer-space lattice
    std::vector<float> A, E, nx, ny;
};

struct FlField {
    int w = 0, h = 0;
    std::vector<float> u, v, T, p, div, t0, t1, t2, w0, psi;
    void init(int W, int H) {
        w = W; h = H;
        const size_t n = (size_t)W * H;
        u.assign(n, 0); v.assign(n, 0); T.assign(n, 0); p.assign(n, 0);
        div.assign(n, 0); t0.assign(n, 0); t1.assign(n, 0); t2.assign(n, 0); w0.assign(n, 0); psi.assign(n, 0);
    }
};

struct FlCoef {
    float L;                    // cells per aura unit (forces and noise scale with it)
    float emitRate, riseKick, push, buoy, turbF, eps, damp, cool, tongueF, tongue;
    float gx, gy;               // flow direction (unit)
    float wx, wy;               // wind from the layer's motion, aura units / s
    float dt;                   // seconds per step (Speed)
};

// A: focus coverage (blurred into an edge band), Wt: emission weight (Upper Body taper)
inline void flBuildSil(FlSil& S, float spreadCells, float bodyEmit, const std::vector<float>& Wt) {
    const int gw = S.w, gh = S.h;
    const size_t n = (size_t)gw * gh;
    Plane D; D.init(gw, gh);
    D.v = S.A;
    blurPlane(D, std::max(0.6f, spreadCells * 0.5f));
    S.E.assign(n, 0.0f); S.nx.assign(n, 0.0f); S.ny.assign(n, 0.0f);
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < gw; ++x) {
            const size_t i = (size_t)y * gw + x;
            const float d = D.v[i];
            const float a = S.A[i];
            float edge = saturate(4.0f * d * (1.0f - d));
            edge = edge * (0.3f + 0.7f * (1.0f - a));   // favour the outside of the line
            S.E[i] = lerpf(edge, std::max(edge, a), bodyEmit) * Wt[i];
            const float gx = D.v[y * gw + std::min(x + 1, gw - 1)] - D.v[y * gw + std::max(x - 1, 0)];
            const float gy = D.v[std::min(y + 1, gh - 1) * gw + x] - D.v[std::max(y - 1, 0) * gw + x];
            const float gl = std::sqrt(gx * gx + gy * gy);
            if (gl > 1e-5f) { S.nx[i] = -gx / gl; S.ny[i] = -gy / gl; }
        }
}

inline void flAdvect(const FlField& F, const float* src, float* dst, float dt, float dir) {
    const int w = F.w, h = F.h;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)y * w + x;
            dst[i] = flBil(src, w, h, x - dir * dt * F.u[i], y - dir * dt * F.v[i]);
        }
}

inline void flProject(FlField& F, int iters) {
    const int w = F.w, h = F.h;
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const size_t i = (size_t)y * w + x;
            F.div[i] = 0.5f * (F.u[i + 1] - F.u[i - 1] + F.v[i + w] - F.v[i - w]);
        }
    const float om = 1.7f;
    for (int it = 0; it < iters; ++it)
        for (int c = 0; c < 2; ++c)
            for (int y = 1; y < h - 1; ++y) {
                int x = 1 + ((y + c) & 1);
                for (; x < w - 1; x += 2) {
                    const size_t i = (size_t)y * w + x;
                    const float g = (F.p[i - 1] + F.p[i + 1] + F.p[i - w] + F.p[i + w] - F.div[i]) * 0.25f;
                    F.p[i] += om * (g - F.p[i]);
                }
            }
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const size_t i = (size_t)y * w + x;
            F.u[i] -= 0.5f * (F.p[i + 1] - F.p[i - 1]);
            F.v[i] -= 0.5f * (F.p[i + w] - F.p[i - w]);
        }
}

// one step. f: absolute frame on the 24 fps lattice (noise key). env: emission.
inline void flStep(FlField& F, const FlSil& S, int f, float env, const FlCoef& c, uint32_t seed) {
    const int w = F.w, h = F.h;
    const float L = c.L, dt = c.dt;
    const float t = (float)f * dt;
    const size_t n = (size_t)w * h;
    const float invL = 1.0f / L;

    // ---- 1. emission: patchy along the edge so separate tongues peel off.
    // Noise is in layer space (grid origin added), along / across the flow.
    const float rate = c.emitRate * env;
    if (rate > 0.0f) {
        const float tf = c.tongueF;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                const float e = S.E[i];
                if (e < 0.004f) continue;
                const float X = (x + S.ox) * invL, Y = (y + S.oy) * invL;
                const float al = X * c.gx + Y * c.gy, ac = -X * c.gy + Y * c.gx;
                const float nz = flNoise(ac * tf, -al * tf * 0.55f + t * 1.6f, t * 1.3f, seed + 101u);
                const float patch = lerpf(1.0f, smoothstepf(0.40f, 0.70f, nz), saturate(0.95f * c.tongue)) * 0.96f + 0.04f;
                const float ee = e * patch;
                F.T[i] = std::min(1.0f, F.T[i] + ee * rate * dt);
                const float kick = c.riseKick * L * ee * std::min(1.0f, env) * dt;
                F.u[i] += c.gx * kick;
                F.v[i] += c.gy * kick;
                F.u[i] += S.nx[i] * c.push * L * ee * dt;
                F.v[i] += S.ny[i] * c.push * L * ee * dt;
            }
    }

    // ---- 2. forces: buoyancy along the flow, wind, curl-noise turbulence
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float X = (x + S.ox) * invL, Y = (y + S.oy) * invL;
            const float al = X * c.gx + Y * c.gy, ac = -X * c.gy + Y * c.gx;
            F.psi[(size_t)y * w + x] = flNoise(ac * 5.5f, -al * 5.5f + t * 0.9f, t * 0.7f, seed + 211u)
                                     + 0.45f * flNoise(ac * 12.0f, -al * 12.0f + t * 1.7f, t * 1.1f, seed + 223u);
        }
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const size_t i = (size_t)y * w + x;
            const float T = F.T[i];
            const float b = c.buoy * L * T * dt;
            F.u[i] += c.gx * b + c.wx * 1.1f * L * (0.15f + T) * dt;
            F.v[i] += c.gy * b + c.wy * 1.1f * L * (0.15f + T) * dt;
            const float cx = (F.psi[i + w] - F.psi[i - w]) * 0.5f * L;
            const float cy = -(F.psi[i + 1] - F.psi[i - 1]) * 0.5f * L;
            const float k = c.turbF * (0.12f + T) * dt * 0.09f * L;
            F.u[i] += cx * k;
            F.v[i] += cy * k;
        }
    // vorticity confinement: keeps the curls curling
    if (c.eps > 0.0f) {
        for (int y = 1; y < h - 1; ++y)
            for (int x = 1; x < w - 1; ++x) {
                const size_t i = (size_t)y * w + x;
                F.w0[i] = 0.5f * ((F.v[i + 1] - F.v[i - 1]) - (F.u[i + w] - F.u[i - w]));
            }
        for (int y = 2; y < h - 2; ++y)
            for (int x = 2; x < w - 2; ++x) {
                const size_t i = (size_t)y * w + x;
                const float gx = 0.5f * (std::fabs(F.w0[i + 1]) - std::fabs(F.w0[i - 1]));
                const float gy = 0.5f * (std::fabs(F.w0[i + w]) - std::fabs(F.w0[i - w]));
                const float gl = std::sqrt(gx * gx + gy * gy) + 1e-5f;
                const float wv = F.w0[i];
                const float k = c.eps * dt * std::min(1.0f, 0.25f + 2.0f * F.T[i]);
                F.u[i] += k * (gy / gl) * wv;
                F.v[i] += k * (-gx / gl) * wv;
            }
    }
    // damping (finite memory: what makes the re-simulated window converge)
    const float dk = std::exp(-c.damp * dt);
    for (size_t i = 0; i < n; ++i) { F.u[i] *= dk; F.v[i] *= dk; }

    // ---- 3. projection
    flProject(F, 22);

    // ---- 4. advection: velocity (semi-Lagrangian), heat (MacCormack)
    flAdvect(F, F.u.data(), F.t0.data(), dt, 1.0f);
    flAdvect(F, F.v.data(), F.t1.data(), dt, 1.0f);
    flAdvect(F, F.T.data(), F.t2.data(), dt, 1.0f);      // forward
    flAdvect(F, F.t2.data(), F.div.data(), dt, -1.0f);   // back
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)y * w + x;
            float val = F.t2[i] + 0.5f * (F.T[i] - F.div[i]);
            const float px = clampf(x - dt * F.u[i], 0.0f, (float)(w - 1));
            const float py = clampf(y - dt * F.v[i], 0.0f, (float)(h - 1));
            const int x0 = std::min((int)px, w - 1), y0 = std::min((int)py, h - 1);
            const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
            const float a = F.T[(size_t)y0 * w + x0], b = F.T[(size_t)y0 * w + x1];
            const float cc = F.T[(size_t)y1 * w + x0], d = F.T[(size_t)y1 * w + x1];
            val = clampf(val, std::min(std::min(a, b), std::min(cc, d)), std::max(std::max(a, b), std::max(cc, d)));
            F.t2[i] = val;
        }
    F.u.swap(F.t0);
    F.v.swap(F.t1);
    // burn-out: multiplicative plus a small constant, so faint heat dies cleanly
    const float ck = std::exp(-c.cool * dt);
    const float sub = 0.10f * c.cool * dt;
    for (size_t i = 0; i < n; ++i) F.T[i] = std::max(0.0f, F.t2[i] * ck - sub);
    // open borders: zero-gradient, so the aura leaves the domain without a drawn edge
    for (int x = 0; x < w; ++x) { F.T[x] = F.T[(size_t)w + x]; F.T[(size_t)(h - 1) * w + x] = F.T[(size_t)(h - 2) * w + x]; }
    for (int y = 0; y < h; ++y) { F.T[(size_t)y * w] = F.T[(size_t)y * w + 1]; F.T[(size_t)y * w + w - 1] = F.T[(size_t)y * w + w - 2]; }
}

inline int flFloorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// Window scheme (from Fluid Aura). A chaotic fluid started one frame later
// does not land on the same flames, so a plain sliding window would hand every
// frame a different simulation and the aura would shimmer instead of flow.
// The window start snaps to blocks of K frames: every frame inside a block
// continues the SAME run, and across the block a second run (started one
// block later) is cross-faded in. When the next block begins, that second run
// becomes the first: continuous picture, and every frame is a pure function of
// its time. Frames are on a 24 fps lattice.
inline void flSimulate(const FlSil& S, const FlCoef& c, int fNow, float env, uint32_t seed, std::vector<float>& T) {
    const int Wf = 36, K = 16;   // 1.5 s warm-up, 0.67 s blocks
    const int blk = flFloorDiv(fNow, K);
    const int sCur = blk * K - Wf, sPrev = (blk - 1) * K - Wf;
    float w;
    {
        const float u = (float)(fNow - blk * K + 1) / K;
        w = u * u * (3.0f - 2.0f * u);
    }
    FlField A, B;
    auto run = [&](FlField& F, int from) {
        F.init(S.w, S.h);
        for (int f = from; f <= fNow; ++f) flStep(F, S, f, env, c, seed);
    };
    std::thread second([&]() { run(B, sCur); });
    run(A, sPrev);
    second.join();
    T.resize(A.T.size());
    for (size_t i = 0; i < T.size(); ++i) T[i] = lerpf(A.T[i], B.T[i], w);
}

// ---------------------------------------------------------------- render --
struct Ctx {
    int W = 0, H = 0, gw = 0, gh = 0;
    float cellPx = 4.0f;
};

// coverage of the "character" at a buffer pixel: the layer's own alpha, or the
// Character Matte layer (scaled to the buffer) as alpha or luma
inline float charAlpha(const Img& src, const Img* matte, int matteFrom, int x, int y, int W, int H) {
    if (!matte) return src.base ? src.px(x, y)->alpha / 255.0f : 0.0f;
    const int mx = std::min(matte->w - 1, (int)((x + 0.5f) * matte->w / W));
    const int my = std::min(matte->h - 1, (int)((y + 0.5f) * matte->h / H));
    const PF_Pixel* p = matte->px(mx, my);
    if (matteFrom == 2) return (0.299f * p->red + 0.587f * p->green + 0.114f * p->blue) / 255.0f * (p->alpha / 255.0f);
    return p->alpha / 255.0f;
}

// max-pooled focused mask on the grid
inline void buildMask(const Img& src, const Img* matte, const Params& P, const Ctx& C, std::vector<float>& M) {
    M.assign((size_t)C.gw * C.gh, 0.0f);
    if (!src.base && !matte) return;
    parRows(C.gh, [&](int j) {
        const int y0 = (int)std::floor(j * C.cellPx), y1 = std::min(C.H, (int)std::floor((j + 1) * C.cellPx));
        for (int i = 0; i < C.gw; ++i) {
            const int x0 = (int)std::floor(i * C.cellPx), x1 = std::min(C.W, (int)std::floor((i + 1) * C.cellPx));
            float m = 0;
            for (int y = y0; y < std::max(y1, y0 + 1) && y < C.H; ++y)
                for (int x = x0; x < std::max(x1, x0 + 1) && x < C.W; ++x)
                    m = std::max(m, charAlpha(src, matte, P.matteFrom, x, y, C.W, C.H));
            M[(size_t)j * C.gw + i] = m;
        }
    });
}

inline void applyFocus(const Params& P, const Ctx& C, std::vector<float>& M) {
    const float u = P.unit;
    if (P.focus == FO_FULL) return;
    if (P.focus == FO_UPPER) return;   // the whole figure emits; the reach fades down the body (reachWeight)
    const float R = std::max(2.0f, P.radius * u);
    const float lineR = std::max(1.5f * u, 0.75f * C.cellPx);
    parRows(C.gh, [&](int j) {
        for (int i = 0; i < C.gw; ++i) {
            const float px = (i + 0.5f) * C.cellPx, py = (j + 0.5f) * C.cellPx;
            float d;
            if (P.focus == FO_HAND) d = std::sqrt((px - P.ax) * (px - P.ax) + (py - P.ay) * (py - P.ay));
            else d = segDist(px, py, P.ax, P.ay, P.bx, P.by);
            float& m = M[(size_t)j * C.gw + i];
            m *= 1.0f - smoothstepf(R * 0.8f, R * 1.35f, d);
            if (P.focus == FO_WEAPON && d < lineR) m = 1.0f;   // the blade itself always emits
        }
    });
}

// how far the aura reaches, per grid row: Upper Body fades it out down the figure
// (a smooth taper, not a cut, so no straight edges); 1 elsewhere
inline void reachWeight(const Params& P, const Ctx& C, const std::vector<float>& M, std::vector<float>& Wr) {
    Wr.assign((size_t)C.gw * C.gh, 1.0f);
    if (P.focus != FO_UPPER) return;
    int top = C.gh, bot = -1;
    for (int j = 0; j < C.gh; ++j)
        for (int i = 0; i < C.gw; ++i)
            if (M[(size_t)j * C.gw + i] > 0.5f) { top = std::min(top, j); bot = std::max(bot, j); }
    if (bot < top) return;
    const float h = (float)(bot - top + 1);
    for (int j = 0; j < C.gh; ++j) {
        const float w = 1.0f - smoothstepf(top + 0.38f * h, top + 0.78f * h, (float)j);
        for (int i = 0; i < C.gw; ++i) Wr[(size_t)j * C.gw + i] = w;
    }
}

inline bool centroid(const std::vector<float>& M, const Ctx& C, float& cx, float& cy) {
    double sx = 0, sy = 0, sw = 0;
    for (int j = 0; j < C.gh; ++j)
        for (int i = 0; i < C.gw; ++i) {
            const float m = M[(size_t)j * C.gw + i];
            if (m > 0.5f) { sx += m * i; sy += m * j; sw += m; }
        }
    if (sw < 1.0) return false;
    cx = (float)(sx / sw); cy = (float)(sy / sw);
    return true;
}

inline void writePx(PF_Pixel* q, const float* c) {   // c premultiplied
    const float a = saturate(c[3]);
    q->alpha = to8(a);
    if (a <= 1e-5f) { q->red = q->green = q->blue = 0; return; }
    q->red = to8(c[0] / a); q->green = to8(c[1] / a); q->blue = to8(c[2] / a);
}

inline void passthrough(const Img& src, const Img* matte, Img& dst, const Params& P) {
    (void)matte;
    parRows(dst.h, [&](int y) {
        PF_Pixel* q = dst.row(y);
        for (int x = 0; x < dst.w; ++x) {
            if (P.output == OUT_COMPOSITE) {
                if (src.base && x < src.w && y < src.h) q[x] = *src.px(x, y);
                else q[x] = PF_Pixel{0, 0, 0, 0};
            } else if (P.output == OUT_MATTE) {
                q[x] = PF_Pixel{255, 0, 0, 0};
            } else {
                q[x] = PF_Pixel{0, 0, 0, 0};
            }
        }
    });
}

// The animation clock: layer time or Progress, held on 2s/3s/4s of 24 fps.
inline double animTime(const Params& P, const Look& L, double t, int& holdIdx) {
    double ta = P.drive == DR_PROGRESS ? (double)P.progress * P.progressSpan : t;
    const int n = P.animateOn > 0 ? P.animateOn : L.hold;
    holdIdx = (int)std::floor(ta * 24.0 / n + 1e-6);
    if (n > 1) ta = holdIdx * (double)n / 24.0;
    return ta;
}

/*
 * src   - the layer (8 bpc). With a Character Matte the layer is the plate.
 * matte - optional Character Matte layer.
 * prev  - optional: the shape source one frame earlier (layer, or matte when
 *         matte is set). Used only for Trail Motion.
 * t     - layer time, seconds.
 */
inline void render(const Img& src, const Img* matte, const Img* prev, Img& dst, const Params& P, double t) {
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0 || !dst.base) return;
    if (P.intensity <= 0.0005f) { passthrough(src, matte, dst, P); return; }

    const Look L = lookFor(P.style);
    const Palette pal = paletteFor(P.colours == CO_STYLE ? L.colours : P.colours, P.custom);
    const float u = std::max(0.05f, P.unit);
    const float inten = std::min(2.0f, P.intensity);
    const float alphaK = std::min(1.0f, inten * 2.5f);
    const float E = std::max(2.0f * u, P.size * L.sizeMul * u * std::pow(inten, 0.7f));   // buffer px
    const float E1080 = E / u;

    Ctx C;
    C.W = W; C.H = H;
    C.cellPx = 4.0f * u;
    if (C.cellPx < 1.0f) C.cellPx = 1.0f;
    C.gw = (int)std::ceil(W / C.cellPx);
    C.gh = (int)std::ceil(H / C.cellPx);
    const int gw = C.gw, gh = C.gh;
    const size_t N = (size_t)gw * gh;
    const float cp = C.cellPx;

    // 1. focused shape and its signed distance field (cells)
    std::vector<float> M;
    buildMask(src, matte, P, C, M);
    applyFocus(P, C, M);
    float cx = 0, cy = 0;
    if (!centroid(M, C, cx, cy)) { passthrough(src, matte, dst, P); return; }
    std::vector<float> Wr;
    reachWeight(P, C, M, Wr);
    if (P.focus == FO_UPPER) {   // the upper-body centroid drives orbit / trail
        float sw = 0, sx = 0, sy = 0;
        for (int j = 0; j < gh; ++j) for (int i = 0; i < gw; ++i) {
            const float m = M[(size_t)j * gw + i] * Wr[(size_t)j * gw + i];
            if (m > 0.25f) { sx += m * i; sy += m * j; sw += m; }
        }
        if (sw > 1.0f) { cx = sx / sw; cy = sy / sw; }
    }

    std::vector<uint8_t> inside(N), outside(N);
    for (size_t k = 0; k < N; ++k) { inside[k] = M[k] > 0.5f; outside[k] = !inside[k]; }
    std::vector<float> dOut, dIn, D(N);
    ceDistField(inside, gw, gh, dOut);
    ceDistField(outside, gw, gh, dIn);
    for (size_t k = 0; k < N; ++k) D[k] = inside[k] ? -(dIn[k] - 0.5f) : (dOut[k] - 0.5f);
    boxBlur(D, gw, gh, 1);

    // 2. clock: layer time or Progress, held on 2s/3s, on a 24 fps lattice
    int holdIdx = 0;
    const double ta = animTime(P, L, t, holdIdx);
    const float spd = clampf(P.speed, 0.05f, 4.0f);
    const float zb = (float)(ta * 3.0 * spd);                 // boil time axis for the small extras
    const uint32_t sd = P.seed * 2654435761u + 17u;
    const int fNow = (int)std::floor(ta * 24.0 + 1e-4);

    // 3. flow direction (unit) and the layer's own motion
    float fdx = 0, fdy = -1;
    if (P.flowDir == FD_ANGLE) {
        const float a = P.flowAngle * (float)kPI / 180.0f;
        fdx = std::sin(a); fdy = -std::cos(a);
    } else if (P.flowDir == FD_ALONG && P.focus >= FO_HAND) {
        const float vx = P.ax - P.bx, vy = P.ay - P.by, l = std::sqrt(vx * vx + vy * vy);
        if (l > 1.0f) { fdx = vx / l; fdy = vy / l; }
    }
    float mvx = 0, mvy = 0;   // buffer px per frame
    if (prev && P.trail > 0.0f) {
        std::vector<float> Mp;
        Params Pp = P;
        if (!matte) Pp.matteFrom = 1;          // the layer itself: its alpha
        Img none;                               // prev is sampled scaled, like a matte
        buildMask(none, prev, Pp, C, Mp);
        applyFocus(P, C, Mp);
        float pcx, pcy;
        if (centroid(Mp, C, pcx, pcy)) {
            mvx = (cx - pcx) * cp; mvy = (cy - pcy) * cp;
            const float vl = std::sqrt(mvx * mvx + mvy * mvy), cap = 0.6f * E;
            if (vl > cap) { mvx *= cap / vl; mvy *= cap / vl; }
        }
    }
    const float sdx = fdx, sdy = fdy;
    const float flowPx = 70.0f * spd;                          // px @1080 per second, for the gate noise drift

    // 4. the fluid
    const SimLook SL = simLookFor(P.style);
    std::vector<float> Th(N, 0.0f);                            // drawn heat on the draw grid
    {
        // domain: the focused shape plus room to flow, snapped to a layer-space lattice
        int i0 = gw, i1 = -1, j0 = gh, j1 = -1;
        for (int j = 0; j < gh; ++j)
            for (int i = 0; i < gw; ++i)
                if (M[(size_t)j * gw + i] * Wr[(size_t)j * gw + i] > 0.05f) {
                    i0 = std::min(i0, i); i1 = std::max(i1, i); j0 = std::min(j0, j); j1 = std::max(j1, j);
                }
        if (i1 < i0) { passthrough(src, matte, dst, P); return; }
        const float mg = 1.4f * E, ext = 2.6f * E * std::max(0.3f, P.stream);
        const float tl = std::sqrt(mvx * mvx + mvy * mvy);
        float x0 = i0 * cp - mg - std::max(0.0f, -fdx) * ext, x1 = (i1 + 1) * cp + mg + std::max(0.0f, fdx) * ext;
        float y0 = j0 * cp - mg - std::max(0.0f, -fdy) * ext, y1 = (j1 + 1) * cp + mg + std::max(0.0f, fdy) * ext;
        if (tl > 0.0f) {   // the trail goes opposite the motion
            const float tx = -mvx / tl * 1.5f * E, ty = -mvy / tl * 1.5f * E;
            x0 += std::min(0.0f, tx); x1 += std::max(0.0f, tx); y0 += std::min(0.0f, ty); y1 += std::max(0.0f, ty);
        }
        x0 = std::max(0.0f, x0); y0 = std::max(0.0f, y0);
        x1 = std::min((float)W, x1); y1 = std::min((float)H, y1);
        static const float ladder[] = {3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32};
        float sc = 32.0f * u;
        for (float q : ladder) {
            const float s = q * u;
            if (std::max(x1 - x0, y1 - y0) / s <= 192.0f) { sc = s; break; }
        }
        FlSil S;
        S.ox = (int)std::floor(x0 / sc); S.oy = (int)std::floor(y0 / sc);
        S.w = std::max(8, (int)std::ceil(x1 / sc) - S.ox);
        S.h = std::max(8, (int)std::ceil(y1 / sc) - S.oy);
        const size_t n = (size_t)S.w * S.h;
        S.A.assign(n, 0.0f);
        std::vector<float> Wt(n, 1.0f);
        for (int y = 0; y < S.h; ++y)
            for (int x = 0; x < S.w; ++x) {
                const float gx = (S.ox + x + 0.5f) * sc / cp - 0.5f, gy = (S.oy + y + 0.5f) * sc / cp - 0.5f;
                S.A[(size_t)y * S.w + x] = bilP(M, gw, gh, gx, gy);
                Wt[(size_t)y * S.w + x] = bilP(Wr, gw, gh, gx, gy);
            }
        flBuildSil(S, SL.spread * E / sc, SL.bodyEmit, Wt);

        FlCoef c;
        c.L = 2.2f * SL.len * E / sc;
        c.dt = spd / 24.0f;
        const float sk = std::max(0.0f, P.stream);
        c.emitRate = 9.0f;
        c.riseKick = 1.6f * SL.buoy * sk;
        c.push = 0.8f * SL.push;
        c.buoy = 1.25f * SL.buoy * sk;
        c.turbF = 0.9f * SL.turb * std::max(0.0f, P.boil);
        c.eps = 1.6f * SL.swirl * (c.L / 120.0f) * (0.5f + 0.5f * std::min(2.0f, std::max(0.0f, P.boil)));
        c.damp = 2.0f;
        c.cool = 1.1f * SL.cool;
        c.tongueF = 15.0f * (0.75f + 0.25f * SL.tongue);
        c.tongue = SL.tongue;
        c.gx = fdx; c.gy = fdy;
        {   // wind: the layer's motion, opposite, in aura units per second
            const float k = -0.75f * std::max(0.0f, P.trail) * 24.0f / (c.L * sc);
            c.wx = mvx * k; c.wy = mvy * k;
            const float wl = std::sqrt(c.wx * c.wx + c.wy * c.wy);
            if (wl > 1.6f) { c.wx *= 1.6f / wl; c.wy *= 1.6f / wl; }
        }
        const float env = std::pow(inten, 0.7f);
        std::vector<float> T;
        flSimulate(S, c, fNow, env, P.seed * 131u + 7u, T);

        // draw grid: clamped cubic upsample, a small per-drawing wobble, a hug band
        const float wob = L.wobble * std::max(0.0f, P.boil);
        const float hugPx = SL.hug * E;
        const float th = SL.thresh;
        parRows(gh, [&](int j) {
            for (int i = 0; i < gw; ++i) {
                const size_t k = (size_t)j * gw + i;
                const float X = (i + 0.5f) * cp / u, Y = (j + 0.5f) * cp / u;   // @1080
                const float s1 = 1.0f / (1.6f * E1080);
                const float wx = (vnoise3(X * s1, Y * s1, zb, sd + 1u) - 0.5f) * 0.5f * wob * E / sc;
                const float wy = (vnoise3(X * s1, Y * s1, zb, sd + 2u) - 0.5f) * 0.5f * wob * E / sc;
                const float sx = (i + 0.5f) * cp / sc - S.ox - 0.5f + wx, sy = (j + 0.5f) * cp / sc - S.oy - 0.5f + wy;
                float v = 0.0f;
                if (sx > -1.0f && sy > -1.0f && sx < S.w && sy < S.h) {
                    v = flCubic(T.data(), S.w, S.h, sx, sy);
                    // fade at the domain border (it is open: zero-gradient)
                    const float b = std::min({sx + 1.0f, sy + 1.0f, S.w - sx, S.h - sy});
                    v *= smoothstepf(0.0f, 2.0f, b);
                }
                // the aura always hugs the focused shape
                const float dpx = D[k] * cp;
                // contour of the hug alone sits at hugPx; heat pushes it out from there
                const float hug = th * 2.0f * (1.0f - smoothstepf(0.4f * hugPx, 1.6f * hugPx, dpx)) * Wr[k];
                Th[k] = v + hug;
            }
        });
    }

    // 5. aura field F: signed px distance inside the heat contour at the threshold
    const float th = SL.thresh;
    const float orbA = (float)(ta * 0.55 * P.orbit * L.orbit * (spd > 0 ? 1.0 : 0.0));
    const float co = std::cos(orbA), so = std::sin(orbA);
    const float ocx = (cx + 0.5f) * cp / u, ocy = (cy + 0.5f) * cp / u;   // focus centre, @1080 units
    const float flowOff = (float)ta * flowPx;

    int nT = (int)std::lround(L.tendrils * std::max(0.0f, P.tendrils));
    if (L.tendrils == 0) nT = (int)std::lround(std::max(0.0f, P.tendrils - 1.0f) * 3.0f);
    nT = std::min(nT, 12);

    auto gradNorm = [&](const std::vector<float>& g, float lvl, float gmin, std::vector<float>& out) {
        out.resize(N);
        parRows(gh, [&](int j) {
            for (int i = 0; i < gw; ++i) {
                const int il = std::max(0, i - 1), ir = std::min(gw - 1, i + 1);
                const int ju = std::max(0, j - 1), jd = std::min(gh - 1, j + 1);
                const float gx = (g[(size_t)j * gw + ir] - g[(size_t)j * gw + il]) / ((ir - il) * cp + 1e-6f);
                const float gy = (g[(size_t)jd * gw + i] - g[(size_t)ju * gw + i]) / ((jd - ju) * cp + 1e-6f);
                const float gm = std::max(gmin, std::sqrt(gx * gx + gy * gy));
                out[(size_t)j * gw + i] = (g[(size_t)j * gw + i] - lvl) / gm;
            }
        });
    };
    std::vector<float> F;
    gradNorm(Th, th, th / (0.6f * E), F);

    std::vector<std::vector<float>> G((size_t)nT), Gate((size_t)nT), Fr((size_t)nT);
    if (nT) {
        // ribbons follow a smoothed heat field: the raw one is too busy to ink
        std::vector<float> Ts(Th);
        boxBlur(Ts, gw, gh, std::max(1, (int)std::lround(0.11f * E / cp)));
        boxBlur(Ts, gw, gh, std::max(1, (int)std::lround(0.11f * E / cp)));
        std::vector<float> lvl((size_t)nT), wsc((size_t)nT);
        for (int k = 0; k < nT; ++k) {
            const float h = hash2(sd + 31u, (uint32_t)k);
            lvl[k] = th * (1.2f - 0.75f * std::min(1.0f, h * L.tendrilReach));   // lower heat = further out
            wsc[k] = 0.75f + 0.6f * hash2(sd + 37u, (uint32_t)k);
        }
        for (int n = 0; n < nT; ++n) {
            std::vector<float> Hn(N);
            Gate[n].assign(N, 0.0f); Fr[n].assign(N, 0.0f);
            const uint32_t s2 = sd + 1000u + 97u * (uint32_t)n;
            const float ts = 1.0f / (2.1f * E1080 * wsc[n]);
            const float amp = 0.35f * L.tendrilWarp * E / cp;
            parRows(gh, [&](int j) {
                for (int i = 0; i < gw; ++i) {
                    const size_t k = (size_t)j * gw + i;
                    const float X = (i + 0.5f) * cp / u, Y = (j + 0.5f) * cp / u;
                    const float rx = co * (X - ocx) - so * (Y - ocy) + ocx - sdx * flowOff * 0.6f;
                    const float ry = so * (X - ocx) + co * (Y - ocy) + ocy - sdy * flowOff * 0.6f;
                    const float tx = (vnoise3(rx * ts, ry * ts, zb * 0.8f, s2) - 0.5f) * 2.0f * amp;
                    const float ty = (vnoise3(rx * ts, ry * ts, zb * 0.8f, s2 + 1u) - 0.5f) * 2.0f * amp;
                    Hn[k] = bilP(Ts, gw, gh, i + tx, j + ty);
                    const float wt = bilP(Wr, gw, gh, i + tx, j + ty);
                    Gate[n][k] = wt < 0.3f ? 0.0f
                                           : fbm3(rx / (1.5f * E1080), ry / (1.5f * E1080), zb * 0.9f, s2 + 2u) -
                                                 0.25f * (1.0f - smoothstepf(0.3f, 0.8f, wt));
                    Fr[n][k] = vnoise3(rx / (2.2f * E1080), ry / (2.2f * E1080), zb * 0.25f, s2 + 3u);
                }
            });
            // signed px distance to this tendril's heat contour
            gradNorm(Hn, lvl[n], lvl[n] / (0.5f * E), G[n]);
        }
    }
    // far from the contour, the true signed distance of the aura region (EDT)
    {
        std::vector<uint8_t> in2(N), out2(N);
        for (size_t k = 0; k < N; ++k) { in2[k] = F[k] > 0.0f; out2[k] = !in2[k]; }
        std::vector<float> dToOut, dToIn;
        ceDistField(out2, gw, gh, dToOut);
        ceDistField(in2, gw, gh, dToIn);
        parRows(gh, [&](int j) {
            for (int i = 0; i < gw; ++i) {
                const size_t k = (size_t)j * gw + i;
                const float sdf = in2[k] ? (dToOut[k] - 0.5f) * cp : -(dToIn[k] - 0.5f) * cp;
                const float w = smoothstepf(1.0f * cp, 2.0f * cp, std::fabs(F[k]));
                F[k] = lerpf(F[k], in2[k] ? std::min(F[k], sdf) : std::max(F[k], sdf), w);
            }
        });
    }

    // 6. per-pixel drawing
    const float aa = 0.8f;
    const float inkW = L.inkW * std::max(0.0f, P.ink) * u;
    const float glowW = L.glowW * u * (0.6f + 0.4f * std::max(0.3f, inten));
    const float glowA = L.glowA * std::max(0.0f, P.glow);
    const float fillK = std::max(0.0f, P.fill);
    const float edgeW = L.edgeW * u;
    const float feather = L.feather * u;
    const float tW = L.tendrilW * std::max(0.05f, P.tendrilWidth) * u;
    const float frontK = std::max(0.0f, P.front);
    const float tint = L.bodyTint * std::max(0.0f, P.bodyTint);
    // flag strips over the body only where they cross a limb (Hand / Arm / Weapon focus)
    const float frontFill = L.frontFill * frontK * (P.focus >= FO_HAND ? 1.0f : 0.0f);
    const float frontTh = 1.0f - saturate(L.tendrilFront * frontK);
    const float zf = (float)holdIdx * 0.618f;   // per-drawing jitter for the fine raggedness
    const float invCp = 1.0f / cp;

    parRows(H, [&](int y) {
        PF_Pixel* q = dst.row(y);
        const float gy = (y + 0.5f) * invCp - 0.5f;
        for (int x = 0; x < W; ++x) {
            const float gx = (x + 0.5f) * invCp - 0.5f;
            const float X = (x + 0.5f) / u, Y = (y + 0.5f) / u;   // @1080 units
            float f = bilP(F, gw, gh, gx, gy);
            const float ca = charAlpha(src, matte, P.matteFrom, x, y, W, H);

            float behind[4] = {0, 0, 0, 0}, frontL[4] = {0, 0, 0, 0};
            float matteV = 0.0f;
            const float reach = std::max({glowW * 5.0f, feather * 2.0f, inkW * 2.0f, 4.0f * u});
            if (f > -reach) {
                // ragged rim: fine noise moves the edge; ridged spikes poke out
                if (L.rag > 0.0f && f < inkW * 3.0f + 6.0f * u) {
                    const float r1 = vnoise3(X / 16.0f, Y / 16.0f, zf, sd + 50u) - 0.5f;
                    const float r2 = vnoise3(X / 6.5f, Y / 6.5f, zf, sd + 51u) - 0.5f;
                    f += (r1 * 1.0f + r2 * 0.28f) * L.rag * std::max(inkW, 3.0f * u);
                    if (L.spikes > 0.0f) {
                        const float sp = vnoise3(X / 11.0f, Y / 11.0f, zf + 0.5f, sd + 52u);
                        f += L.spikes * std::pow(std::max(0.0f, sp - 0.62f) / 0.38f, 2.0f) * 2.2f * std::max(inkW, 3.0f * u);
                    }
                }
                // outer glow
                if (glowA > 0.0f && f < 0.0f) {
                    const float g = glowA * std::exp(f / std::max(1.0f, glowW)) * alphaK;
                    float c[3];
                    for (int k = 0; k < 3; ++k) c[k] = lerpf(pal.fill[k], pal.hot[k], 0.35f);
                    over(behind, c, saturate(g));
                }
                // fill
                if (fillK > 0.0f && (L.fillA > 0.0f || L.edgeA > 0.0f)) {
                    const float cov = feather > 0.0f ? smoothstepf(-feather * 0.6f, feather * 0.6f, f) : smoothstepf(-aa, aa, f);
                    if (cov > 0.0f) {
                        const float fi = std::max(f, 0.0f);
                        const float te = std::exp(-std::max(0.0f, fi - inkW * 0.7f) / std::max(1.0f, edgeW));
                        float a = lerpf(L.fillA, L.edgeA, te);
                        float c[3];
                        if (P.style == ST_FLAME) {
                            // light pink core, saturated toward the rim, faint lighter streaks
                            const float st = vnoise3(X / 18.0f, Y / 70.0f, zb, sd + 60u);
                            for (int k = 0; k < 3; ++k)
                                c[k] = lerpf(lerpf(pal.fill[k], pal.hot[k], 0.38f + 0.2f * st), lerpf(pal.fill[k], pal.deep[k], 0.25f), te);
                        } else if (P.style == ST_MIASMA) {
                            const float sm = fbm3(X / (0.45f * E1080), Y / (0.45f * E1080), zb * 1.2f, sd + 61u);
                            a *= 0.55f + 0.9f * sm * L.smoke;
                            for (int k = 0; k < 3; ++k) c[k] = lerpf(lerpf(pal.fill[k], pal.hot[k], 0.25f * sm), pal.deep[k], te * 0.55f);
                        } else {
                            // white-hot band right inside the rim, then the broad glow
                            const float hotT = std::exp(-std::max(0.0f, fi - inkW * 0.7f) / std::max(1.0f, edgeW * 0.42f)) * 0.85f +
                                               0.25f * te;
                            const float deepT = smoothstepf(edgeW * 1.5f, E * 1.2f, fi) * 0.55f;
                            for (int k = 0; k < 3; ++k) c[k] = lerpf(lerpf(pal.fill[k], pal.deep[k], deepT), pal.hot[k], saturate(hotT));
                        }
                        a = saturate(a * cov * fillK * alphaK);
                        over(behind, c, a);
                        matteV = std::max(matteV, a);
                    }
                }
                // ink rim: a band just inside the edge, brushy width
                if (inkW > 0.0f && f > -aa && f < inkW * 2.5f) {
                    const float wv = vnoise3(X / 60.0f, Y / 60.0f, zf * 0.3f, sd + 70u);
                    const float w = inkW * (0.45f + 1.1f * wv);
                    const float inner = (vnoise3(X / 11.0f, Y / 11.0f, zf, sd + 71u) - 0.5f) * w * 0.55f;
                    const float a = saturate(smoothstepf(-aa, aa, f) * (1.0f - smoothstepf(w - aa, w + aa, f + inner)) * alphaK);
                    if (a > 0.0f) { over(behind, pal.ink, a); matteV = std::max(matteV, a); }
                }
            }
            // tendrils
            for (int n = 0; n < nT; ++n) {
                const float d = bilP(G[n], gw, gh, gx, gy);
                if (std::fabs(d) > tW * 2.6f + 2.0f) continue;
                const float gate = bilP(Gate[n], gw, gh, gx, gy);
                const float th = 0.47f;
                if (gate < th) continue;
                const uint32_t s2 = sd + 2000u + 131u * (uint32_t)n;
                const float e = smoothstepf(th, th + 0.1f, gate);                    // 0 at a stroke end
                const float clump = std::exp(-std::pow((gate - th - 0.018f) / 0.016f, 2.0f));   // knot near the end
                const float vary = vnoise3(X / 45.0f, Y / 45.0f, zf * 0.2f, s2);
                const float hfN = vnoise3(X / 5.0f, Y / 5.0f, zf, s2 + 1u);
                float half = 0.5f * tW * (0.55f + 0.9f * vary) * (0.2f + 0.8f * e) + clump * tW * (0.5f + 0.9f * hfN);
                half += (vnoise3(X / 11.0f, Y / 11.0f, zf, s2 + 2u) - 0.5f) * tW * 0.22f;   // ragged edges
                if (half <= 0.2f * u) continue;
                const float cov = saturate((half - std::fabs(d)) / aa + 0.5f);
                if (cov <= 0.0f) continue;
                // dry-brush bristles: streaks along the stroke (function of the across-coordinate)
                const float across = d / std::max(0.5f, half);
                const float br = vnoise3(across * 2.6f + 7.0f * vnoise3(X / 34.0f, Y / 34.0f, 0.0f, s2 + 3u), zf * 0.5f, 0.0f, s2 + 4u);
                const float dry = 0.03f + 0.6f * (1.0f - e) * (1.0f - clump) + 0.16f * across * across * across * across;
                const float keep = smoothstepf(dry - 0.07f, dry + 0.07f, br);
                const float a = saturate(cov * lerpf(keep, 1.0f, 0.15f) * alphaK);
                if (a <= 0.0f) continue;
                const bool fr = bilP(Fr[n], gw, gh, gx, gy) > frontTh;
                over(fr ? frontL : behind, pal.ink, a);
                matteV = std::max(matteV, a);
            }
            // over the character: body tint and front fill of the focused part
            float inkFront = 0.0f;
            if (ca > 0.0f && (tint > 0.0f || frontFill > 0.0f) && f > 0.0f) {
                const float m = bilP(M, gw, gh, gx, gy);
                float a = tint * 0.55f * smoothstepf(0.0f, 0.5f, m) * bilP(Wr, gw, gh, gx, gy);
                if (frontFill > 0.0f) {
                    const float depth = -bilP(D, gw, gh, gx, gy) * cp;   // px inside the focused shape
                    const float rim = smoothstepf(0.5f * E, 0.2f * E, depth);
                    const float ln = laneNoise(X, Y, sdx, sdy, zb, sd);
                    const float st = smoothstepf(0.66f, 0.7f, ln) * smoothstepf(0.2f, 0.6f, m) * rim;
                    a += frontFill * 3.0f * st;
                    // the strip's ink edge crosses the body too
                    const float edge = std::exp(-std::pow((ln - 0.68f) / 0.014f, 2.0f)) * smoothstepf(0.2f, 0.6f, m) * rim;
                    inkFront = std::max(inkFront, edge * std::min(1.0f, P.ink));
                }
                a = saturate(a * alphaK) * ca;
                if (a > 0.0f) {
                    float c[3];
                    for (int k = 0; k < 3; ++k) c[k] = lerpf(pal.fill[k], pal.hot[k], 0.25f);
                    over(frontL, c, a);
                }
                if (inkFront > 0.0f) over(frontL, pal.ink, saturate(inkFront * alphaK) * ca);
            }

            // composite
            float out[4] = {0, 0, 0, 0};
            const PF_Pixel* sp = src.base ? src.px(x, y) : nullptr;
            const float sa = sp ? sp->alpha / 255.0f : 0.0f;
            const float scol[3] = {sp ? sp->red / 255.0f : 0.0f, sp ? sp->green / 255.0f : 0.0f, sp ? sp->blue / 255.0f : 0.0f};
            switch (P.output) {
            case OUT_EFFECT:
                for (int k = 0; k < 4; ++k) out[k] = frontL[k] + behind[k] * (1.0f - ca) * (1.0f - frontL[3]);
                break;
            case OUT_BEHIND:
                for (int k = 0; k < 4; ++k) out[k] = behind[k];
                break;
            case OUT_FRONT:
                for (int k = 0; k < 4; ++k) out[k] = frontL[k];
                break;
            case OUT_MATTE: {
                const float v = saturate(matteV);
                out[0] = out[1] = out[2] = v; out[3] = 1.0f;
                break;
            }
            case OUT_COMPOSITE:
            default:
                if (behind[3] <= 0.0f && frontL[3] <= 0.0f) {   // untouched: bit-exact passthrough
                    if (sp) q[x] = *sp; else q[x] = PF_Pixel{0, 0, 0, 0};
                    continue;
                }
                if (matte) {
                    // plate behind, aura over it, the character (plate x matte) back on top
                    float bg[4] = {scol[0] * sa, scol[1] * sa, scol[2] * sa, sa};
                    for (int k = 0; k < 4; ++k) out[k] = behind[k] + bg[k] * (1.0f - behind[3]);
                    for (int k = 0; k < 3; ++k) out[k] = scol[k] * sa * ca + out[k] * (1.0f - ca);
                    out[3] = sa * ca + out[3] * (1.0f - ca);
                } else {
                    for (int k = 0; k < 3; ++k) out[k] = scol[k] * sa + behind[k] * (1.0f - sa);
                    out[3] = sa + behind[3] * (1.0f - sa);
                }
                for (int k = 0; k < 4; ++k) out[k] = frontL[k] + out[k] * (1.0f - frontL[3]);
                break;
            }
            writePx(&q[x], out);
        }
    });
}

}  // namespace cenergy
}  // namespace ztfx
