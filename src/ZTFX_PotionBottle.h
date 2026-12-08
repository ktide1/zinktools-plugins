/*
 * ZTFX_PotionBottle.h - a glass potion bottle with real liquid in it.
 *
 * The bottle is a preset (round flask, cone flask, vial, wine bottle, heart,
 * square) drawn by the effect, or the layer's own drawing. The liquid inside
 * keeps its volume and stays level when the bottle tips, rocks when the
 * layer moves (the ZT Slosh spring, driven by the layer's transform AND the
 * effect's own Position / Rotation, both read over a window of past frames),
 * and throws waves and droplets when it is shaken.
 *
 * HOW IT IS BUILT
 *   - SHAPE: each preset is a signed distance in bottle units (height 1, y
 *     down, lip at -0.5, base at +0.5). A table of the half-width at every
 *     height gives a cylinder normal (nx = u / halfWidth), which is what makes
 *     the glass read as round: Phong highlights become the long vertical
 *     streaks a real bottle has, and thickness through the liquid
 *     (2 sqrt(r^2 - u^2)) drives the colour absorption.
 *   - LIQUID: cavity pixels are projected on "down" (gravity minus the
 *     container's acceleration, in layer space); a histogram picks the level
 *     that keeps the fill share. Waves ride along the surface, scaled by how
 *     stirred the spring is. The surface is drawn as the ellipse you see from
 *     slightly above, with a bright front meniscus.
 *   - LOOKS: Real Glass (refraction of what is behind, Fresnel rim, Beer
 *     absorption, caustic, glow), Manga Ink (outline, screentone, hard white
 *     highlights, sparkle dots like the panel) and Cel (flat two-tone).
 *   - Glitter, bubbles and droplets are closed-form in time. Nothing is stored
 *     between frames, so any frame renders alone and scrubbing is exact.
 */
#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_Slosh.h"
#include <vector>
#include <algorithm>
#include <cmath>

namespace ztfx {
namespace potion {

enum Shape { SH_FLASK = 1, SH_CONE, SH_VIAL, SH_WINE, SH_HEART, SH_SQUARE, SH_LAYER, SH_NUM = SH_LAYER };
enum Look { L_REAL = 1, L_MANGA, L_CEL, L_NUM = L_CEL };
enum Stopper { ST_NONE = 1, ST_CORK, ST_STAR, ST_NUM = ST_STAR };
enum Charm { CH_NONE = 1, CH_STARS, CH_HEART, CH_NUM = CH_HEART };
enum Output { O_OVER = 1, O_BOTTLE_ONLY, O_LIQUID_ONLY, O_NUM = O_LIQUID_ONLY };

struct Params {
    int   shape = SH_FLASK;
    int   look = L_REAL;
    float x = 960, y = 540;          // bottle centre, buffer px
    float size = 600;                // bottle height, buffer px
    float width = 1.0f;              // width multiplier
    float rotation = 0;              // degrees (in-effect tilt of the bottle)
    float wall = 6;                  // glass thickness, buffer px
    float fill = 0.6f;
    float liq[3] = { 0.85f, 0.18f, 0.55f };
    float glassTint[3] = { 0.85f, 0.95f, 1.0f };
    float glassOpacity = 0.18f;
    float absorb = 1.0f;             // colour depth
    float glow = 0.4f;               // inner glow
    float refraction = 1.0f;
    float lightAngle = -40;          // degrees, 0 = from the right, -90 = from above... (screen)
    float waves = 0.6f;
    float glitter = 0.6f;
    float glitterSize = 1.0f;
    float bubbles = 0.4f;
    int   stopper = ST_CORK;
    int   charm = CH_STARS;
    float charmLen = 1.0f;
    float sparkles = 0.4f;           // outside the bottle
    float steam = 0.0f;
    float ink = 1.8f;                // px @1080
    float tone = 1.0f;
    float toneSize = 4.0f;           // px @1080
    float liquidOpacity = 0.9f;      // layer mode: liquid over the art
    float opacity = 1;
    int   output = O_OVER;
    uint32_t seed = 5;
    float time = 0;
    float pxScale = 1;
    float ds = 1;
    // from the simulation
    float downAngle = 0;             // lean of "down" in buffer space, radians (+ toward +x)
    float energy = 0;                // 0..1 how stirred the liquid is
    float charmAngle = 0;            // lean of the charm string, buffer space
};

// ------------------------------------------------------------- helpers
inline float smooth01(float x) { x = saturate(x); return x * x * (3.0f - 2.0f * x); }
inline float rnd(uint32_t s, int i, int k) { return hash2(s * 2654435761u + (uint32_t)k * 40503u, (uint32_t)i); }
inline float smin(float a, float b, float k) {
    const float h = saturate(0.5f + 0.5f * (b - a) / k);
    return lerpf(b, a, h) - k * h * (1.0f - h);
}
inline float sdRoundBox(float x, float y, float hx, float hy, float r) {
    r = std::min(r, std::min(hx, hy));
    const float qx = std::fabs(x) - hx + r, qy = std::fabs(y) - hy + r;
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}
inline float dot2(float x, float y) { return x * x + y * y; }
inline float fbmS(float x, float y, uint32_t s) { return fbm2(x, y, s) * 2.0f - 1.0f; }
// iq trapezoid, y UP: r1 half-width at y = -he, r2 at y = +he
inline float sdTrapezoid(float px, float py, float r1, float r2, float he) {
    const float k1x = r2, k1y = he, k2x = r2 - r1, k2y = 2.0f * he;
    px = std::fabs(px);
    const float cax = px - std::min(px, py < 0.0f ? r1 : r2), cay = std::fabs(py) - he;
    const float t = clampf(((k1x - px) * k2x + (k1y - py) * k2y) / dot2(k2x, k2y), 0.0f, 1.0f);
    const float cbx = px - k1x + k2x * t, cby = py - k1y + k2y * t;
    const float s = (cbx < 0.0f && cay < 0.0f) ? -1.0f : 1.0f;
    return s * std::sqrt(std::min(dot2(cax, cay), dot2(cbx, cby)));
}
// iq heart, y UP, tip at the origin, ~1.1 tall
inline float sdHeart(float px, float py) {
    px = std::fabs(px);
    if (py + px > 1.0f) return std::sqrt(dot2(px - 0.25f, py - 0.75f)) - 0.35355f;
    const float m = 0.5f * std::max(px + py, 0.0f);
    return std::sqrt(std::min(dot2(px, py - 1.0f), dot2(px - m, py - m))) * (px - py > 0 ? 1.0f : -1.0f);
}
inline float sdStar5(float px, float py, float r, float rf) {
    // iq star: r outer radius, rf inner ratio
    const float k1x = 0.809016994f, k1y = -0.587785252f;
    const float k2x = -k1x, k2y = k1y;
    px = std::fabs(px);
    float d = k1x * px + k1y * py; if (d > 0) { px -= 2 * d * k1x; py -= 2 * d * k1y; }
    d = k2x * px + k2y * py; if (d > 0) { px -= 2 * d * k2x; py -= 2 * d * k2y; }
    px = std::fabs(px);
    py -= r;
    const float bax = rf * -k1y - 0.0f, bay = rf * k1x - 1.0f;
    const float h = clampf((px * bax + py * bay) / dot2(bax, bay), 0.0f, r);
    const float qx = px - bax * h, qy = py - bay * h;
    return std::sqrt(dot2(qx, qy)) * ((py * bax - px * bay) > 0 ? 1.0f : -1.0f);
}

// ------------------------------------------------------------- shapes
// outer glass in bottle units (y down). w = width multiplier.
struct Profile { float neckTop, neckHW, bodyTop; };
inline Profile profileOf(int shape, float w) {
    switch (shape) {
    case SH_CONE:   return { -0.5f, 0.075f * w, -0.08f };
    case SH_VIAL:   return { -0.5f, 0.13f * w, -0.45f };
    case SH_WINE:   return { -0.5f, 0.07f * w, -0.05f };
    case SH_HEART:  return { -0.5f, 0.075f * w, -0.15f };
    case SH_SQUARE: return { -0.5f, 0.085f * w, -0.1f };
    default:        return { -0.5f, 0.075f * w, -0.08f };
    }
}
inline float bottleSDF(int shape, float w, float u, float v) {
    const Profile pf = profileOf(shape, w);
    const float lipHW = pf.neckHW + 0.022f;
    const float lip = sdRoundBox(u, v - (-0.475f), lipHW, 0.025f, 0.012f);
    float body;
    float neck = sdRoundBox(u, v - (-0.45f + 0.5f * (0.45f + pf.bodyTop + 0.05f)) , pf.neckHW, 0.5f * (0.45f + pf.bodyTop + 0.05f) + 0.0f, 0.01f);
    switch (shape) {
    case SH_CONE:
        body = sdTrapezoid(u, -(v - 0.21f), 0.34f * w, 0.085f * w, 0.29f) - 0.012f;
        body = smin(body, neck, 0.03f);
        break;
    case SH_VIAL: {
        const float hw = 0.13f * w;
        const float cap = std::sqrt(dot2(u, std::max(0.0f, v - (0.5f - hw)))) - hw;      // round bottom
        body = std::max(std::fabs(u) - hw, -0.45f - v);
        body = std::max(body, v - (0.5f - hw));
        body = std::min(body, std::max(cap, -(v - (0.5f - hw))));
        body = std::min(body, sdRoundBox(u, v - 0.0f, hw, 0.45f - hw * 0.5f, 0.0f));
        neck = 1e9f;
        break;
    }
    case SH_WINE:
        body = sdRoundBox(u, v - 0.24f, 0.2f * w, 0.26f, 0.05f);
        body = smin(body, neck, 0.13f);
        break;
    case SH_HEART: {
        const float s = 0.62f;
        body = sdHeart(u / (s * w), (0.5f - v) / s) * s * std::min(1.0f, w);
        body = smin(body, neck, 0.05f);
        break;
    }
    case SH_SQUARE:
        body = sdRoundBox(u, v - 0.2f, 0.26f * w, 0.3f, 0.06f);
        body = smin(body, neck, 0.05f);
        break;
    default: { // flask: sphere body, long neck
        const float r = 0.3f;
        body = std::sqrt(dot2(u / w, v - 0.2f)) * std::min(1.0f, w) - r * std::min(1.0f, w);
        body = smin(body, neck, 0.04f);
        break;
    }
    }
    return std::min(body, lip);
}

// ------------------------------------------------------------- geometry
// One sample of the bottle at a buffer pixel.
struct Geo {
    float glassD = 1e9f;    // px, signed distance to the outer glass (neg inside)
    float cavD = 1e9f;      // px, signed distance to the cavity (neg inside)
    float nx = 0, ny = 0, nz = 1;   // normal in buffer space (z toward viewer)
    float lnx = 0;                  // the cylinder normal across the bottle, in its own frame
    float side = 1;                 // 1 on a straight side wall, 0 where the glass turns toward top / bottom
    float thick = 0;        // px of liquid the eye looks through (cylinder chord)
    float hwPx = 0;         // half-width of the cavity at this height, px
};

struct Bottle {
    // preset placement
    float cx = 0, cy = 0, size = 1, ca = 1, sa = 0, w = 1;
    int shape = SH_FLASK;
    // half-width tables (outer, cavity) over v in [-0.6, 0.6]
    static constexpr int NT = 640;
    float hwOut[NT], hwCav[NT];
    // layer mode
    bool layer = false;
    const Plane* inside = nullptr;
    const Plane* dist = nullptr;      // distance inside the drawing
    std::vector<float> spanL, spanR; // per pixel: run extents on its row (layer mode)
    float wallPx = 6;
};

inline float vToIdx(float v) { return (v + 0.6f) / 1.2f * (Bottle::NT - 1); }

inline void buildPreset(const Params& P, Bottle& B) {
    B.layer = false;
    B.cx = P.x; B.cy = P.y; B.size = std::max(4.0f, P.size); B.w = P.width; B.shape = P.shape;
    const float r = P.rotation * 0.017453293f;
    B.ca = std::cos(r); B.sa = std::sin(r);
    B.wallPx = P.wall;
    const float wallU = P.wall / B.size;
    for (int i = 0; i < Bottle::NT; ++i) {
        const float v = -0.6f + 1.2f * i / (Bottle::NT - 1);
        for (int pass = 0; pass < 2; ++pass) {
            const float off = pass ? wallU : 0.0f;
            float hw = 0;
            if (bottleSDF(B.shape, B.w, 0.0f, v) + off < 0.0f) {
                float lo = 0.0f, hi = 0.9f;
                for (int it = 0; it < 18; ++it) {
                    const float m = 0.5f * (lo + hi);
                    if (bottleSDF(B.shape, B.w, m, v) + off < 0.0f) lo = m; else hi = m;
                }
                hw = lo;
            }
            (pass ? B.hwCav : B.hwOut)[i] = hw;
        }
    }
}

inline void toLocal(const Bottle& B, float px, float py, float& u, float& v) {
    const float dx = px - B.cx, dy = py - B.cy;
    u = (B.ca * dx + B.sa * dy) / B.size;
    v = (-B.sa * dx + B.ca * dy) / B.size;
}
inline void toBuffer(const Bottle& B, float u, float v, float& px, float& py) {
    const float lx = u * B.size, ly = v * B.size;
    px = B.cx + B.ca * lx - B.sa * ly;
    py = B.cy + B.sa * lx + B.ca * ly;
}

inline Geo geoAt(const Bottle& B, int x, int y) {
    Geo g;
    const float px = x + 0.5f, py = y + 0.5f;
    if (!B.layer) {
        float u, v;
        toLocal(B, px, py, u, v);
        const float s = bottleSDF(B.shape, B.w, u, v);
        g.glassD = s * B.size;
        g.cavD = g.glassD + B.wallPx;
        if (g.glassD > 2.0f) return g;
        const float fi = clampf(vToIdx(v), 0.0f, (float)(Bottle::NT - 1));
        const int i0 = (int)fi; const int i1 = std::min(Bottle::NT - 1, i0 + 1); const float fr = fi - i0;
        const float hwO = lerpf(B.hwOut[i0], B.hwOut[i1], fr);
        const float hwC = lerpf(B.hwCav[i0], B.hwCav[i1], fr);
        g.hwPx = hwC * B.size;
        // cylinder normal, blended to the true edge normal right at the rim
        float lnx = hwO > 1e-4f ? clampf(u / hwO, -1.0f, 1.0f) : 0.0f;
        g.lnx = lnx * 0.98f;
        const float e = 1e-3f;
        float gx = bottleSDF(B.shape, B.w, u + e, v) - bottleSDF(B.shape, B.w, u - e, v);
        float gy = bottleSDF(B.shape, B.w, u, v + e) - bottleSDF(B.shape, B.w, u, v - e);
        const float gl = std::sqrt(gx * gx + gy * gy) + 1e-9f; gx /= gl; gy /= gl;
        g.side = std::pow(saturate(1.0f - std::fabs(gy) * 1.15f), 1.5f);
        const float edge = saturate(1.0f + g.glassD / (0.025f * B.size));   // 1 at the rim, 0 deeper in
        float lny = gy * edge * 0.9f;
        lnx = lerpf(lnx, gx * 0.97f, edge * std::fabs(gy));
        const float l2 = std::min(0.98f, lnx * lnx + lny * lny);
        const float sc = l2 > 0 ? std::sqrt(l2 / std::max(1e-6f, lnx * lnx + lny * lny)) : 0.0f;
        lnx *= sc; lny *= sc;
        g.nx = B.ca * lnx - B.sa * lny;
        g.ny = B.sa * lnx + B.ca * lny;
        g.nz = std::sqrt(std::max(0.0f, 1.0f - g.nx * g.nx - g.ny * g.ny));
        const float r = std::max(1e-4f, hwC);
        const float uu = clampf(u / r, -1.0f, 1.0f);
        g.thick = 2.0f * std::sqrt(std::max(0.0f, 1.0f - uu * uu)) * g.hwPx;
    } else {
        if (!B.inside || x < 0 || y < 0 || x >= B.inside->w || y >= B.inside->h) return g;
        const float in = B.inside->at(x, y);
        const float d = B.dist->at(x, y);
        g.glassD = in > 0.5f ? -std::max(0.5f, d) : 1.0f;
        g.cavD = g.glassD + B.wallPx;
        if (in < 0.5f) return g;
        const size_t k = (size_t)y * B.inside->w + x;
        const float L = B.spanL[k], R = B.spanR[k];
        const float mid = 0.5f * (L + R), hw = std::max(0.5f, 0.5f * (R - L));
        float nx = clampf((px - mid) / hw, -1.0f, 1.0f) * 0.97f;
        g.nx = nx; g.ny = 0; g.lnx = nx;
        g.nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx));
        g.hwPx = std::max(0.0f, hw - B.wallPx);
        const float uu = clampf((px - mid) / std::max(0.5f, g.hwPx), -1.0f, 1.0f);
        g.thick = 2.0f * std::sqrt(std::max(0.0f, 1.0f - uu * uu)) * g.hwPx;
    }
    return g;
}

inline void buildLayer(const Params& P, const Img& src, Bottle& B, Plane& inside, Plane& dist) {
    B.layer = true;
    slosh::findInside(src, inside);
    slosh::distanceInside(inside, dist);
    B.inside = &inside; B.dist = &dist;
    B.wallPx = P.wall;
    const int W = inside.w, H = inside.h;
    B.spanL.assign((size_t)W * H, 0); B.spanR.assign((size_t)W * H, 0);
    for (int y = 0; y < H; ++y) {
        const float* r = inside.row(y);
        int x = 0;
        while (x < W) {
            if (r[x] < 0.5f) { ++x; continue; }
            const int a = x;
            while (x < W && r[x] >= 0.5f) ++x;
            for (int i = a; i < x; ++i) { B.spanL[(size_t)y * W + i] = (float)a; B.spanR[(size_t)y * W + i] = (float)x; }
        }
    }
}

// ------------------------------------------------------------- liquid level
struct Level {
    float gx = 0, gy = 1;      // "down" in buffer space
    float level = 0;           // projection on down where the surface sits
    float wMin = 0, wMax = 0;  // extent of the cavity across "down" at the level
    float sMin = 0, sMax = 0;  // cavity extent along down
    float ox = 0, oy = 0;      // projection origin
    bool  any = false;
};

inline Level findLevel(const Params& P, const Bottle& B, int x0, int y0, int x1, int y1) {
    Level L;
    L.gx = std::sin(P.downAngle); L.gy = std::cos(P.downAngle);
    L.ox = B.layer ? 0.0f : B.cx; L.oy = B.layer ? 0.0f : B.cy;
    const int NB = 2048;
    std::vector<double> hist(NB, 0.0);
    float sMin = 1e9f, sMax = -1e9f;
    std::vector<float> ss; ss.reserve((size_t)(x1 - x0 + 1) * (y1 - y0 + 1) / 2);
    const int step = 1;
    for (int y = y0; y <= y1; y += step)
        for (int x = x0; x <= x1; x += step) {
            const Geo g = geoAt(B, x, y);
            if (g.cavD >= 0.0f) continue;
            const float s = (x + 0.5f - L.ox) * L.gx + (y + 0.5f - L.oy) * L.gy;
            sMin = std::min(sMin, s); sMax = std::max(sMax, s);
            ss.push_back(s);
        }
    if (ss.empty()) return L;
    L.any = true; L.sMin = sMin; L.sMax = sMax;
    const float span = std::max(1.0f, sMax - sMin);
    for (float s : ss) hist[std::min(NB - 1, (int)((s - sMin) / span * NB))] += 1.0;
    const double want = saturate(P.fill) * ss.size();
    double acc = 0; int b = NB - 1;
    for (; b >= 0; --b) { acc += hist[b]; if (acc >= want) break; }
    L.level = sMin + span * (std::max(0, b) + 0.5f) / NB;
    if (P.fill <= 0.0005f) L.level = sMax + 10.0f;
    // width of the cavity along the surface line, at the level
    float wMin = 1e9f, wMax = -1e9f;
    const float band = std::max(2.0f, span * 0.02f);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float px = x + 0.5f - L.ox, py = y + 0.5f - L.oy;
            const float s = px * L.gx + py * L.gy;
            if (std::fabs(s - L.level) > band) continue;
            if (geoAt(B, x, y).cavD >= 0.0f) continue;
            const float w = -px * L.gy + py * L.gx;
            wMin = std::min(wMin, w); wMax = std::max(wMax, w);
        }
    if (wMin > wMax) { wMin = wMax = 0; }
    L.wMin = wMin; L.wMax = wMax;
    return L;
}

// ------------------------------------------------------------- canvas
struct Canvas {
    int w = 0, h = 0;
    std::vector<float> r, g, b, a;   // premultiplied
    void init(int W, int H) { w = W; h = H; const size_t n = (size_t)W * H; r.assign(n, 0); g.assign(n, 0); b.assign(n, 0); a.assign(n, 0); }
    inline void over(int x, int y, float cr, float cg, float cb, float ca) {
        if (x < 0 || y < 0 || x >= w || y >= h || ca <= 0) return;
        const size_t k = (size_t)y * w + x;
        const float ia = 1.0f - ca;
        r[k] = cr * ca + r[k] * ia; g[k] = cg * ca + g[k] * ia; b[k] = cb * ca + b[k] * ia; a[k] = ca + a[k] * ia;
    }
    inline void add(int x, int y, float cr, float cg, float cb, float aa) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        const size_t k = (size_t)y * w + x;
        r[k] += cr; g[k] += cg; b[k] += cb; a[k] = std::min(1.0f, a[k] + aa);
    }
};

inline float halftone(float level, float x, float y, float pitch) {
    const float c = 0.7071f;
    const float rx = (x * c + y * c) / pitch, ry = (-x * c + y * c) / pitch;
    const float fx = rx - std::floor(rx) - 0.5f, fy = ry - std::floor(ry) - 0.5f;
    const float d = std::sqrt(fx * fx + fy * fy) * pitch;
    const float rad = std::sqrt(saturate(level)) * pitch * 0.62f;
    return saturate(rad - d + 0.5f);   // paper coverage
}

// four-point twinkle star (returns intensity)
inline float star4(float dx, float dy, float r, float thin) {
    const float ax = std::fabs(dx), ay = std::fabs(dy);
    const float arm = std::exp(-ax / (r * 0.35f)) * std::exp(-ay * ay / (thin * thin)) +
                      std::exp(-ay / (r * 0.35f)) * std::exp(-ax * ax / (thin * thin));
    const float core = std::exp(-(dx * dx + dy * dy) / (r * r * 0.06f));
    return arm * 0.8f + core;
}

// ------------------------------------------------------------- render
struct Frame { Canvas bottle, liquidOnly, fx; };

template <class SrcAt>
inline void renderBottle(const Params& P, const Bottle& B, int W, int H, SrcAt srcAt, Frame& F) {
    F.bottle.init(W, H); F.liquidOnly.init(W, H); F.fx.init(W, H);
    // bounds
    int x0, y0, x1, y1;
    if (B.layer) { x0 = 0; y0 = 0; x1 = W - 1; y1 = H - 1; }
    else {
        const float R = B.size * (0.62f + 0.2f * std::max(1.0f, B.w)) + 4.0f;
        x0 = std::max(0, (int)(B.cx - R)); x1 = std::min(W - 1, (int)(B.cx + R));
        y0 = std::max(0, (int)(B.cy - R)); y1 = std::min(H - 1, (int)(B.cy + R));
    }
    if (x0 > x1 || y0 > y1) return;
    const Level L = findLevel(P, B, x0, y0, x1, y1);
    const float inkPx = std::max(0.7f, P.ink * P.pxScale);
    const float pitch = std::max(2.0f, P.toneSize * P.pxScale);
    const float sz = B.layer ? (float)(y1 - y0 + 1) * 0.6f : B.size;
    // light: direction in screen space + a bit toward the viewer
    const float la = P.lightAngle * 0.017453293f;
    float lx = std::cos(la), ly = std::sin(la), lz = 0.75f;
    { const float l = std::sqrt(lx * lx + ly * ly + lz * lz); lx /= l; ly /= l; lz /= l; }
    // highlights live in the bottle's own frame: the light's across-the-bottle part
    // and the view make a half vector in the (across, toward-viewer) plane, so a
    // round bottle gets one long streak at any rotation
    const float bc = B.layer ? 1.0f : B.ca, bs = B.layer ? 0.0f : B.sa;
    const float lAcross = bc * lx + bs * ly;
    float hx = lAcross, hz = lz + 1.0f;
    { const float l = std::sqrt(hx * hx + hz * hz); hx /= l; hz /= l; }
    const float t = P.time;
    // surface waves
    const float wSpan = std::max(1.0f, L.wMax - L.wMin);
    const float amp = sz * 0.035f * P.waves * (0.25f + 1.6f * P.energy) + sz * 0.004f;
    auto waveH = [&](float w) {
        const float q = (w - L.wMin) / wSpan;
        return amp * (std::sin(q * 6.2832f * 0.9f + t * 5.1f) * 0.6f + std::sin(q * 6.2832f * 2.1f - t * 7.3f + 1.3f) * 0.3f
                      + std::sin(q * 6.2832f * 3.7f + t * 11.0f) * 0.15f * P.energy);
    };
    const float wc = 0.5f * (L.wMin + L.wMax), whw = 0.5f * wSpan;
    const float ellE = 0.16f;            // how much of the surface we see from above
    // glitter: a grid of points in a frame that slowly swirls with the liquid
    const float gCell = std::max(5.0f, 15.0f * P.pxScale);
    const float swirl = t * 0.15f + P.energy * std::sin(t * 2.0f) * 0.4f;
    const float sw = std::cos(swirl), swS = std::sin(swirl);
    const float bubR0 = std::max(1.0f, 4.0f * P.pxScale);
    const float bubCell = std::max(6.0f, 26.0f * P.pxScale);
    const float bubSpeed = 60.0f * P.pxScale;

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const Geo g = geoAt(B, x, y);
            if (g.glassD > inkPx + 1.5f) continue;
            const float px = x + 0.5f, py = y + 0.5f;
            const float glassCov = saturate(-g.glassD + 0.5f);
            const float cavCov = saturate(-g.cavD + 0.5f);
            // liquid membership
            const float rx = px - L.ox, ry = py - L.oy;
            const float s = rx * L.gx + ry * L.gy;
            const float w = -rx * L.gy + ry * L.gx;
            const float surf = L.level - waveH(w);
            const float qe = clampf((w - wc) / std::max(1.0f, whw), -1.0f, 1.0f);
            const float eH = ellE * whw * std::sqrt(std::max(0.0f, 1.0f - qe * qe));
            const float liqTop = surf - eH;                 // far rim of the surface ellipse
            const float liqCov = L.any ? saturate(s - liqTop + 0.5f) * cavCov : 0.0f;
            const float onSurf = saturate(surf + eH - s + 0.5f) * liqCov;   // inside the ellipse
            const float frontRim = saturate(1.5f * inkPx - std::fabs(s - (surf + eH)) + 0.5f) * liqCov;
            const float depth = saturate((s - surf) / std::max(1.0f, L.sMax - surf));
            // highlight terms from the normal
            const float cz = std::sqrt(std::max(0.0f, 1.0f - g.lnx * g.lnx));
            const float ndh = std::max(0.0f, g.lnx * hx + cz * hz);
            const float spec = (std::pow(ndh, 260.0f) * 1.1f + std::pow(ndh, 40.0f) * 0.16f) * (g.glassD < 0 ? 1.0f : 0.0f) * (0.15f + 0.85f * g.side);
            // a second, thinner streak near the far edge (the window behind the camera)
            const float e2 = g.lnx + hx * 0.82f;
            const float spec2 = std::exp(-e2 * e2 / 0.0035f) * 0.35f * (g.glassD < 0 ? 1.0f : 0.0f) * g.side;
            const float fres = std::pow(1.0f - g.nz, 3.0f);
            const float ndl = std::max(0.0f, g.nx * lx + g.ny * ly + g.nz * lz);

            float cr = 0, cg = 0, cb = 0, ca = 0;          // premultiplied bottle colour
            float lr = 0, lg = 0, lb = 0, lA = 0;          // liquid alone
            if (P.look == L_REAL) {
                // what is behind, bent by the glass and the liquid
                const float bend = P.refraction * (6.0f + 0.10f * g.thick) * P.pxScale * (B.layer ? 0.0f : 1.0f);
                float br, bgc, bb, ba;
                srcAt(px - g.nx * bend * 2.0f, py - g.ny * bend * 2.0f, br, bgc, bb, ba);
                // glass body: tinted see-through
                const float tint = 0.85f;
                float gr = br * lerpf(1.0f, P.glassTint[0], tint), gg = bgc * lerpf(1.0f, P.glassTint[1], tint), gb = bb * lerpf(1.0f, P.glassTint[2], tint);
                float galpha = ba;
                // liquid: Beer absorption through the chord, glow from inside
                if (liqCov > 0) {
                    const float k = P.absorb * 2.2f * (0.25f + g.thick / std::max(1.0f, sz * 0.25f));
                    const float er = std::exp(-k * (1.0f - P.liq[0])), eg = std::exp(-k * (1.0f - P.liq[1])), eb = std::exp(-k * (1.0f - P.liq[2]));
                    float Lr = lerpf(P.liq[0] * 0.45f, br, 0.35f) * er + P.liq[0] * 0.22f;
                    float Lg = lerpf(P.liq[1] * 0.45f, bgc, 0.35f) * eg + P.liq[1] * 0.22f;
                    float Lb = lerpf(P.liq[2] * 0.45f, bb, 0.35f) * eb + P.liq[2] * 0.22f;
                    // light passes through: brighter on the lit side, darker deep down
                    const float shade = (0.55f + 0.6f * ndl) * (1.0f - 0.35f * depth);
                    Lr *= shade; Lg *= shade; Lb *= shade;
                    // inner glow: strongest in the core
                    const float core = std::pow(g.nz, 2.0f) * (0.4f + 0.6f * (1.0f - depth));
                    Lr += P.liq[0] * P.glow * core; Lg += P.liq[1] * P.glow * core; Lb += P.liq[2] * P.glow * core;
                    // caustic: light focused at the bottom on the far side from the light
                    const float cxs = (L.sMax - s) / std::max(1.0f, sz * 0.12f);
                    const float caus = std::exp(-cxs * cxs) * std::exp(-((g.nx + lx * 0.6f) * (g.nx + lx * 0.6f)) / 0.08f) * 0.7f;
                    Lr += (P.liq[0] * 0.5f + 0.5f) * caus; Lg += (P.liq[1] * 0.5f + 0.5f) * caus; Lb += (P.liq[2] * 0.5f + 0.5f) * caus;
                    // the surface seen from above: lighter, reflective; bright front meniscus
                    if (onSurf > 0) {
                        const float sk = 0.45f * onSurf;
                        Lr = lerpf(Lr, std::min(1.0f, P.liq[0] * 0.6f + 0.45f), sk);
                        Lg = lerpf(Lg, std::min(1.0f, P.liq[1] * 0.6f + 0.45f), sk);
                        Lb = lerpf(Lb, std::min(1.0f, P.liq[2] * 0.6f + 0.45f), sk);
                    }
                    Lr += frontRim * 0.55f; Lg += frontRim * 0.55f; Lb += frontRim * 0.55f;
                    gr = lerpf(gr, Lr, liqCov); gg = lerpf(gg, Lg, liqCov); gb = lerpf(gb, Lb, liqCov);
                    galpha = lerpf(galpha, 1.0f, liqCov * 0.92f);
                    lr = Lr; lg = Lg; lb = Lb; lA = liqCov;
                }
                // the glass itself: tint + Fresnel reflection + dark refracted rim
                const float rimDark = saturate(1.0f - (-g.glassD) / (2.5f * P.pxScale + 1.0f));
                const float wallBand = saturate(1.0f - std::fabs(g.cavD) / (1.5f * P.pxScale + 0.8f)) * (B.layer ? 0.3f : 0.6f);
                const float ga = P.glassOpacity + fres * 0.55f;
                gr = lerpf(gr, P.glassTint[0] * 0.9f, P.glassOpacity * (1.0f - liqCov * 0.6f)) + fres * 0.45f * P.glassTint[0];
                gg = lerpf(gg, P.glassTint[1] * 0.9f, P.glassOpacity * (1.0f - liqCov * 0.6f)) + fres * 0.45f * P.glassTint[1];
                gb = lerpf(gb, P.glassTint[2] * 0.9f, P.glassOpacity * (1.0f - liqCov * 0.6f)) + fres * 0.45f * P.glassTint[2];
                const float dark = std::max(rimDark * 0.75f, wallBand * 0.5f);
                gr *= 1.0f - dark; gg *= 1.0f - dark; gb *= 1.0f - dark;
                gr += spec + spec2; gg += spec + spec2; gb += spec + spec2 * 1.05f;
                galpha = std::min(1.0f, std::max(galpha, ga + rimDark * 0.8f + spec + spec2));
                cr = gr * glassCov; cg = gg * glassCov; cb = gb * glassCov; ca = galpha * glassCov;
            } else {
                // Manga Ink / Cel
                const float ir = 0.05f, ig = 0.05f, ib = 0.06f, pr = 0.97f, pg = 0.97f, pb = 0.96f;
                float fr = pr, fg = pg, fb = pb;     // glass: paper
                if (P.look == L_MANGA) {
                    // glass: light tone on the shadow side
                    const float sh = saturate(-(g.lnx * lAcross) * 1.4f);
                    const float dots = halftone(1.0f - 0.22f * sh * P.tone, px, py, pitch);
                    fr = lerpf(ir, pr, dots); fg = lerpf(ig, pg, dots); fb = lerpf(ib, pb, dots);
                    if (liqCov > 0) {
                        // liquid: mid tone, darker deep and on the shadow side, lighter surface
                        float lvl = (0.62f - 0.25f * depth - 0.18f * sh) * P.tone + (1.0f - P.tone) * 0.9f;
                        if (onSurf > 0) lvl = lerpf(lvl, 0.88f, onSurf);
                        const float d2 = halftone(lvl, px, py, pitch * 0.85f);
                        const float Lr = lerpf(ir, pr, d2), Lg = lerpf(ig, pg, d2), Lb = lerpf(ib, pb, d2);
                        fr = lerpf(fr, Lr, liqCov); fg = lerpf(fg, Lg, liqCov); fb = lerpf(fb, Lb, liqCov);
                        lr = Lr; lg = Lg; lb = Lb; lA = liqCov;
                    }
                } else { // cel
                    const float sh = g.lnx * lAcross < -0.3f ? 1.0f : 0.0f;
                    fr = lerpf(0.93f, 0.80f, sh) * P.glassTint[0]; fg = lerpf(0.95f, 0.84f, sh) * P.glassTint[1]; fb = lerpf(0.98f, 0.9f, sh) * P.glassTint[2];
                    if (liqCov > 0) {
                        const float lsh = (g.lnx * lAcross + 0.35f * (1.0f - depth) < -0.12f) ? 0.72f : 1.0f;
                        float Lr = P.liq[0] * lsh, Lg = P.liq[1] * lsh, Lb = P.liq[2] * lsh;
                        if (onSurf > 0) { Lr = lerpf(Lr, std::min(1.0f, P.liq[0] + 0.3f), onSurf); Lg = lerpf(Lg, std::min(1.0f, P.liq[1] + 0.3f), onSurf); Lb = lerpf(Lb, std::min(1.0f, P.liq[2] + 0.3f), onSurf); }
                        fr = lerpf(fr, Lr, liqCov); fg = lerpf(fg, Lg, liqCov); fb = lerpf(fb, Lb, liqCov);
                        lr = Lr; lg = Lg; lb = Lb; lA = liqCov;
                    }
                }
                // hard white highlight shapes
                const float hl = saturate((spec - 0.35f) * 6.0f) + saturate((spec2 - 0.3f) * 5.0f) * 0.8f;
                fr = lerpf(fr, pr, saturate(hl)); fg = lerpf(fg, pg, saturate(hl)); fb = lerpf(fb, pb, saturate(hl));
                // ink: outer outline, inner wall line, surface ellipse rim
                const float outline = saturate(inkPx - std::fabs(g.glassD + inkPx * 0.5f) + 0.5f);
                const float wallLine = B.layer ? 0.0f : saturate(inkPx * 0.55f - std::fabs(g.cavD) + 0.5f) * 0.85f;
                float surfLine = 0;
                if (liqCov > 0 || cavCov > 0) {
                    const float dEll = std::fabs(s - (surf + eH)) , dTop = std::fabs(s - liqTop);
                    surfLine = saturate(inkPx * 0.8f - std::min(dEll, dTop) + 0.5f) * cavCov;
                }
                const float inkK = saturate(std::max(std::max(outline, wallLine), surfLine));
                const float lineR = P.look == L_CEL ? P.liq[0] * 0.3f : ir, lineG = P.look == L_CEL ? P.liq[1] * 0.3f : ig, lineB = P.look == L_CEL ? P.liq[2] * 0.3f : ib;
                fr = lerpf(fr, lineR, inkK); fg = lerpf(fg, lineG, inkK); fb = lerpf(fb, lineB, inkK);
                const float a = std::max(glassCov, outline);
                cr = fr * a; cg = fg * a; cb = fb * a; ca = a;
            }

            // glitter and bubbles in the liquid
            if (liqCov > 0.01f) {
                float add = 0;
                if (P.glitter > 0.001f) {
                    const float gxr = sw * (px - B.cx) - swS * (py - B.cy), gyr = swS * (px - B.cx) + sw * (py - B.cy);
                    const int cx = (int)std::floor(gxr / gCell), cy = (int)std::floor(gyr / gCell);
                    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
                        const int id = (cx + i) * 7349 + (cy + j) * 1931;
                        if (rnd(P.seed + 21u, id, 1) > P.glitter * 0.55f) continue;
                        const float sx = (cx + i + rnd(P.seed + 21u, id, 2)) * gCell, sy = (cy + j + rnd(P.seed + 21u, id, 3)) * gCell;
                        const float tw = 0.5f + 0.5f * std::sin(t * (3.0f + 5.0f * rnd(P.seed + 21u, id, 4)) + 6.28f * rnd(P.seed + 21u, id, 5));
                        const float r = gCell * 0.35f * P.glitterSize * (0.5f + rnd(P.seed + 21u, id, 6));
                        const float v = star4(gxr - sx, gyr - sy, r, std::max(0.5f, 0.6f * P.pxScale)) * tw * tw;
                        add = std::max(add, v);
                    }
                }
                float bub = 0, bubLine = 0;
                if (P.bubbles > 0.001f) {
                    const float by = py + t * bubSpeed;          // bubbles rise: static in a scrolling frame
                    const int cx = (int)std::floor(px / bubCell), cy = (int)std::floor(by / bubCell);
                    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
                        const int id = (cx + i) * 3121 + (cy + j) * 9277;
                        if (rnd(P.seed + 33u, id, 1) > P.bubbles * 0.35f) continue;
                        const float r = bubR0 * (0.5f + rnd(P.seed + 33u, id, 2)) * (1.0f + P.energy);
                        const float sx = (cx + i + 0.5f) * bubCell + std::sin(by * 0.05f / P.pxScale + id) * bubCell * 0.15f;
                        const float sy = (cy + j + rnd(P.seed + 33u, id, 3)) * bubCell;
                        const float d = std::sqrt(dot2(px - sx, by - sy)) - r;
                        bub = std::max(bub, saturate(-d + 0.5f) * 0.25f + saturate(0.8f - std::fabs(d) + 0.5f) * 0.6f);
                        bubLine = std::max(bubLine, saturate(0.8f * inkPx - std::fabs(d) + 0.5f));
                    }
                }
                const float inLiquid = liqCov * (1.0f - onSurf * 0.6f);
                if (P.look == L_MANGA) {
                    // white sparkle dots / white bubbles with ink rims
                    const float wk = saturate(add * 1.4f) * inLiquid;
                    cr = lerpf(cr, 0.97f * ca, wk); cg = lerpf(cg, 0.97f * ca, wk); cb = lerpf(cb, 0.96f * ca, wk);
                    const float bk = saturate(bub * 1.5f) * inLiquid;
                    cr = lerpf(cr, 0.97f * ca, bk); cg = lerpf(cg, 0.97f * ca, bk); cb = lerpf(cb, 0.96f * ca, bk);
                    const float bl = bubLine * inLiquid * 0.9f;
                    cr = lerpf(cr, 0.05f * ca, bl); cg = lerpf(cg, 0.05f * ca, bl); cb = lerpf(cb, 0.06f * ca, bl);
                } else {
                    const float k = add * inLiquid * 1.2f + bub * inLiquid;
                    cr += k * ca * std::min(1.0f, 0.75f + P.liq[0] * 0.3f);
                    cg += k * ca * std::min(1.0f, 0.75f + P.liq[1] * 0.3f);
                    cb += k * ca * std::min(1.0f, 0.75f + P.liq[2] * 0.3f);
                    lr += k; lg += k; lb += k;
                }
            }
            const size_t kk = (size_t)y * W + x;
            if (B.layer && P.look != L_CEL) {
                // the drawing is the glass: only add its highlights on top
                const float hs = saturate(spec + spec2) * glassCov * (P.look == L_MANGA ? (spec > 0.35f ? 1.0f : 0.0f) : 0.8f) * P.opacity;
                if (hs > 0.002f) F.fx.add(x, y, hs, hs, hs, hs);
            }
            F.bottle.r[kk] = cr * P.opacity; F.bottle.g[kk] = cg * P.opacity; F.bottle.b[kk] = cb * P.opacity; F.bottle.a[kk] = std::min(1.0f, ca) * P.opacity;
            if (lA > 0) { F.liquidOnly.r[kk] = lr * lA * P.opacity; F.liquidOnly.g[kk] = lg * lA * P.opacity; F.liquidOnly.b[kk] = lb * lA * P.opacity; F.liquidOnly.a[kk] = lA * P.opacity; }
        }
    }
}

// ------------------------------------------------------------- stopper + charm
inline void renderStopper(const Params& P, const Bottle& B, Canvas& cv) {
    if (B.layer || P.stopper == ST_NONE) return;
    const Profile pf = profileOf(B.shape, B.w);
    const float inkPx = std::max(0.7f, P.ink * P.pxScale);
    const float hw = pf.neckHW - P.wall / B.size * 0.5f;
    const float R = B.size * 0.25f;
    float tcx, tcy; toBuffer(B, 0.0f, -0.52f, tcx, tcy);
    const int x0 = std::max(0, (int)(tcx - R)), x1 = std::min(cv.w - 1, (int)(tcx + R));
    const int y0 = std::max(0, (int)(tcy - R)), y1 = std::min(cv.h - 1, (int)(tcy + R));
    const float la = P.lightAngle * 0.017453293f, lx = std::cos(la);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            float u, v; toLocal(B, x + 0.5f, y + 0.5f, u, v);
            float d; float cr, cg, cb;
            if (P.stopper == ST_CORK) {
                // a cork plug: slightly tapered, rounded top, sitting in the neck
                const float taper = 1.0f + clampf((-0.47f - v) / 0.1f, 0.0f, 1.0f) * 0.12f;
                d = sdRoundBox(u / taper, v - (-0.525f), hw * 1.05f, 0.065f, 0.02f) * B.size;
                const float nx = clampf(u / (hw * 1.05f * taper), -1.0f, 1.0f);
                const float sh = 0.55f + 0.45f * std::max(0.0f, nx * lx + std::sqrt(std::max(0.0f, 1 - nx * nx)) * 0.6f);
                const float grain = 0.85f + 0.15f * fbm2(u * 90.0f, v * 30.0f, P.seed + 61u) + (rnd(P.seed, (int)(u * 400) * 977 + (int)(v * 400), 1) < 0.06f ? -0.25f : 0.0f);
                if (P.look == L_MANGA) {
                    const float dots = halftone(lerpf(0.35f, 0.8f, sh) * grain, x + 0.5f, y + 0.5f, std::max(2.0f, P.toneSize * P.pxScale));
                    cr = cg = cb = lerpf(0.06f, 0.96f, dots);
                } else {
                    cr = 0.62f * sh * grain; cg = 0.44f * sh * grain; cb = 0.27f * sh * grain;
                }
            } else {
                // crystal star stopper
                const float sy = -0.58f;
                d = sdStar5(u, -(v - sy), 0.11f * std::max(0.8f, B.w), 0.45f) * B.size;
                d = std::min(d, sdRoundBox(u, v - (-0.5f), hw * 0.8f, 0.03f, 0.01f) * B.size);
                const float lit = 0.55f + 0.45f * std::sin((u * 30.0f + v * 20.0f));
                const float fac = std::pow(saturate(1.0f + d / (0.03f * B.size)), 2.0f);
                if (P.look == L_MANGA) { cr = cg = cb = lit > 0.8f ? 0.97f : 0.9f; }
                else {
                    cr = lerpf(P.liq[0] * 0.6f + 0.35f, 1.0f, lit * 0.6f + fac * 0.4f);
                    cg = lerpf(P.liq[1] * 0.6f + 0.35f, 1.0f, lit * 0.6f + fac * 0.4f);
                    cb = lerpf(P.liq[2] * 0.6f + 0.35f, 1.0f, lit * 0.6f + fac * 0.4f);
                }
            }
            const float cov = saturate(-d + 0.5f);
            const float line = (P.look != L_REAL) ? saturate(inkPx - std::fabs(d + inkPx * 0.5f) + 0.5f) : saturate(1.2f - std::fabs(d + 0.6f) + 0.5f) * 0.5f;
            const float a = std::max(cov, line);
            if (a <= 0.002f) continue;
            const float lr = P.look == L_CEL ? 0.2f : 0.05f;
            const float k = line / std::max(a, 1e-4f);
            cv.over(x, y, lerpf(cr, lr, k), lerpf(cg, lr * 0.8f, k), lerpf(cb, lr * 0.8f, k), a * P.opacity);
        }
}

// charms hanging from the neck on strings; they swing with the liquid's spring
inline void renderCharm(const Params& P, const Bottle& B, Canvas& cv) {
    if (B.layer || P.charm == CH_NONE) return;
    const Profile pf = profileOf(B.shape, B.w);
    const float inkPx = std::max(0.7f, P.ink * P.pxScale);
    float ax, ay; toBuffer(B, pf.neckHW + 0.01f, -0.40f, ax, ay);
    const int n = P.charm == CH_STARS ? 2 : 1;
    for (int c = 0; c < n; ++c) {
        const float len = B.size * 0.26f * P.charmLen * (c == 0 ? 1.0f : 0.72f);
        const float ang = P.charmAngle * (c == 0 ? 1.0f : 1.15f) + (c == 0 ? -0.08f : 0.12f);
        const float ex = ax + std::sin(ang) * len, ey = ay + std::cos(ang) * len;
        const float r = B.size * (P.charm == CH_HEART ? 0.05f : 0.045f);
        const float spin = ang * 1.5f + c;
        const float R = r * 1.6f;
        const int x0 = std::max(0, (int)(std::min(ax, ex) - R)), x1 = std::min(cv.w - 1, (int)(std::max(ax, ex) + R));
        const int y0 = std::max(0, (int)(std::min(ay, ey) - R)), y1 = std::min(cv.h - 1, (int)(std::max(ay, ey) + R));
        const float cs = std::cos(spin), sn = std::sin(spin);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = x + 0.5f, py = y + 0.5f;
                // string with a slight sag
                float sd;
                {
                    const float exv = ex - ax, eyv = ey - ay;
                    const float tt = clampf(((px - ax) * exv + (py - ay) * eyv) / (exv * exv + eyv * eyv + 1e-6f), 0.0f, 1.0f);
                    const float sag = std::sin(tt * 3.14159f) * len * 0.06f;
                    sd = std::sqrt(dot2(px - (ax + exv * tt + sag), py - (ay + eyv * tt)));
                }
                const float string = saturate(inkPx * 0.45f - sd + 0.5f);
                const float lx0 = px - ex, ly0 = py - ey - r * 0.9f;
                const float lu = cs * lx0 + sn * ly0, lv = -sn * lx0 + cs * ly0;
                float d;
                if (P.charm == CH_HEART) d = sdHeart(lu / (r * 1.6f), (-lv + r * 0.9f) / (r * 1.6f)) * r * 1.6f;
                else d = sdStar5(lu, -lv, r, 0.5f);
                const float body = saturate(-d + 0.5f);
                const float edge = saturate(inkPx - std::fabs(d + inkPx * 0.5f) + 0.5f);
                float cr, cg, cb;
                if (P.look == L_REAL) {
                    const float sh = 0.6f + 0.4f * saturate(-lu / r + 0.3f);
                    cr = 0.95f * sh; cg = 0.78f * sh; cb = 0.35f * sh;   // gold
                } else { cr = 0.97f; cg = 0.97f; cb = 0.96f; }
                const float a = std::max(std::max(body, edge * (P.look == L_REAL ? 0.4f : 1.0f)), string);
                if (a <= 0.002f) continue;
                const float lineK = std::max(edge * (P.look == L_REAL ? 0.4f : 1.0f), string * (1.0f - body)) / std::max(a, 1e-4f);
                const float lr = P.look == L_REAL ? 0.35f : 0.05f, lg = P.look == L_REAL ? 0.25f : 0.05f, lb = P.look == L_REAL ? 0.12f : 0.06f;
                cv.over(x, y, lerpf(cr, lr, lineK), lerpf(cg, lg, lineK), lerpf(cb, lb, lineK), a * P.opacity);
            }
    }
}

// ------------------------------------------------------------- outside FX
inline void renderOutside(const Params& P, const Bottle& B, Canvas& cv) {
    const int W = cv.w, H = cv.h;
    float bx = B.cx, by = B.cy, bs = B.size;
    if (B.layer) { bx = W * 0.5f; by = H * 0.5f; bs = H * 0.6f; }
    // twinkling sparkles around the bottle
    if (P.sparkles > 0.001f) {
        const int N = (int)(40 * P.sparkles);
        const float slot = 0.9f;
        for (int i = 0; i < N; ++i) {
            const float ph = P.time / slot + rnd(P.seed + 71u, i, 1);
            const int gen = (int)std::floor(ph);
            const float f = ph - gen;
            const int id = i * 131 + gen * 7;
            const float a = rnd(P.seed + 71u, id, 2) * 6.2832f;
            const float rr = bs * (0.32f + 0.4f * std::sqrt(rnd(P.seed + 71u, id, 3)));
            const float sx = bx + std::cos(a) * rr * 0.75f, sy = by + std::sin(a) * rr - bs * 0.05f - f * bs * 0.06f;
            const float life = std::sin(3.14159f * f);
            const float r = bs * 0.035f * (0.5f + rnd(P.seed + 71u, id, 4)) * life;
            if (r < 0.5f) continue;
            const float thin = std::max(0.5f, 0.7f * P.pxScale);
            const int x0 = std::max(0, (int)(sx - r * 3)), x1 = std::min(W - 1, (int)(sx + r * 3));
            const int y0 = std::max(0, (int)(sy - r * 3)), y1 = std::min(H - 1, (int)(sy + r * 3));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float v = star4(x + 0.5f - sx, y + 0.5f - sy, r, thin) * life * P.opacity;
                    if (v < 0.003f) continue;
                    if (P.look == L_MANGA) cv.over(x, y, 0.97f, 0.97f, 0.96f, saturate(v * 1.5f));
                    else cv.add(x, y, v * std::min(1.0f, 0.7f + P.liq[0] * 0.4f), v * std::min(1.0f, 0.7f + P.liq[1] * 0.4f), v * std::min(1.0f, 0.7f + P.liq[2] * 0.4f), saturate(v));
                }
        }
    }
    // steam from an open neck
    if (P.steam > 0.001f && !B.layer && P.stopper == ST_NONE) {
        float nx, ny; toBuffer(B, 0.0f, -0.5f, nx, ny);
        const Profile pf = profileOf(B.shape, B.w);
        const float hw = pf.neckHW * bs;
        const float rise = bs * 0.6f;
        const int x0 = std::max(0, (int)(nx - rise * 0.6f)), x1 = std::min(W - 1, (int)(nx + rise * 0.6f));
        const int y0 = std::max(0, (int)(ny - rise)), y1 = std::min(H - 1, (int)ny);
        const float sc = 1.0f / std::max(4.0f, bs * 0.08f);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float up = (ny - (y + 0.5f)) / rise;                // 0 at the neck .. 1 at the top
                const float sway = fbmS(up * 3.0f, P.time * 0.4f, P.seed + 81u) * bs * 0.12f * up;
                const float spread = hw * (1.0f + 3.5f * up);
                const float dx = (x + 0.5f - nx - sway) / spread;
                const float n = fbm2((x + 0.5f) * sc, (y + 0.5f) * sc + P.time * 1.6f, P.seed + 83u);
                const float v = std::exp(-dx * dx * 2.0f) * (1.0f - up) * smooth01(up * 6.0f) * saturate(n * 1.8f - 0.35f) * P.steam * P.opacity;
                if (v < 0.003f) continue;
                if (P.look == L_REAL) cv.over(x, y, 0.95f, 0.95f, 0.97f, v * 0.7f);
                else {
                    // manga steam: hard-edged white with an ink edge
                    const float hard = saturate((v - 0.18f) * 30.0f), edge = saturate((v - 0.13f) * 30.0f) - hard;
                    if (edge > 0) cv.over(x, y, 0.05f, 0.05f, 0.06f, edge);
                    if (hard > 0) cv.over(x, y, 0.97f, 0.97f, 0.96f, hard);
                }
            }
    }
}

// glow around the liquid (Real look)
inline void glowPass(const Params& P, const Frame& F, Canvas& out, int W, int H) {
    out.init(W, H);
    if (P.look != L_REAL || P.glow <= 0.01f) return;
    Plane r, g, b; r.init(W, H); g.init(W, H); b.init(W, H);
    bool any = false;
    for (size_t k = 0; k < r.v.size(); ++k) {
        const float a = F.liquidOnly.a[k]; if (a <= 0) continue;
        r.v[k] = P.liq[0] * a; g.v[k] = P.liq[1] * a; b.v[k] = P.liq[2] * a; any = true;
    }
    if (!any) return;
    const float sig = std::max(2.0f, 18.0f * P.pxScale);
    blurPlane(r, sig); blurPlane(g, sig); blurPlane(b, sig);
    const float m = P.glow * 0.7f * P.opacity;
    for (size_t k = 0; k < r.v.size(); ++k) {
        out.r[k] = r.v[k] * m; out.g[k] = g.v[k] * m; out.b[k] = b.v[k] * m;
        out.a[k] = std::min(1.0f, std::max({ out.r[k], out.g[k], out.b[k] }));
    }
}

// composite onto the input. In Layer mode the liquid goes over the art with Liquid Opacity.
template <class RowSrc, class RowDst>
inline void composite(const Params& P, const Bottle& B, const Frame& F, const Canvas& glow, int W, int H, RowSrc srcRow, RowDst dstRow) {
    for (int y = 0; y < H; ++y) {
        const PF_Pixel* sp = srcRow(y);
        PF_Pixel* dp = dstRow(y);
        for (int x = 0; x < W; ++x) {
            const size_t k = (size_t)y * W + x;
            float r = 0, g = 0, b = 0, a = 0;
            if ((P.output == O_OVER) && sp) {
                a = sp[x].alpha / 255.0f;
                r = sp[x].red / 255.0f * a; g = sp[x].green / 255.0f * a; b = sp[x].blue / 255.0f * a;
            }
            auto over = [&](float cr, float cg, float cb, float ca) {
                if (ca <= 0) return;
                const float ia = 1.0f - ca;
                r = cr + r * ia; g = cg + g * ia; b = cb + b * ia; a = ca + a * ia;
            };
            if (P.output == O_LIQUID_ONLY) over(F.liquidOnly.r[k], F.liquidOnly.g[k], F.liquidOnly.b[k], F.liquidOnly.a[k]);
            else {
                if (B.layer) {
                    const float m = P.liquidOpacity;
                    over(F.liquidOnly.r[k] * m, F.liquidOnly.g[k] * m, F.liquidOnly.b[k] * m, F.liquidOnly.a[k] * m);
                } else over(F.bottle.r[k], F.bottle.g[k], F.bottle.b[k], F.bottle.a[k]);
                over(F.fx.r[k], F.fx.g[k], F.fx.b[k], F.fx.a[k]);
                const float lr = glow.r[k], lg = glow.g[k], lb = glow.b[k];
                if (lr + lg + lb > 0) {
                    r = r + lr * (1.0f - std::min(1.0f, r)); g = g + lg * (1.0f - std::min(1.0f, g)); b = b + lb * (1.0f - std::min(1.0f, b));
                    a = std::min(1.0f, a + glow.a[k] * (1.0f - a));
                }
            }
            if (a <= 1e-5f) { dp[x].alpha = 0; dp[x].red = dp[x].green = dp[x].blue = 0; continue; }
            dp[x].alpha = to8(a);
            dp[x].red = to8(r / a); dp[x].green = to8(g / a); dp[x].blue = to8(b / a);
        }
    }
}

} // namespace potion
} // namespace ztfx
