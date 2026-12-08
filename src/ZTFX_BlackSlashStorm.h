/*
 * ZTFX_BlackSlashStorm.h -- the renderer behind ZT Black Slash Storm.
 *
 * Automated shape-layer slashes, built the way ZT Anime Smoke builds smoke: a
 * small number of clean closed vector silhouettes, placed by a Style recipe,
 * each one a tapered ribbon around a curved centreline with flat fills. The
 * things an animator would add by hand to a shape layer are separate, clean
 * shapes too: a paper-coloured gap around each slash so overlaps read as
 * stacked layers, a highlight clipped to the slash, evenly spaced barbs along
 * its outer edge, and thin echo lines beside it.
 *
 * WHY IT IS NOT ZT CLASH STORM. Clash Storm throws a random stream of hits
 * between two fighter points: scattered sparks, shards, hatch patches and white
 * bursts, with one Fury control. Nothing in this file is scattered. Every shape
 * comes from the Style recipe and the controls, in the order of the Shape
 * Layers count; Variation is the only randomness and at 0 the drawing is
 * perfectly regular.
 *
 * MOTION. Each slash is revealed by a window that runs along its centreline:
 * the tip shoots out, the stroke fills in, the tail eats it. Progress drives
 * that by hand (with Layer Stagger between slashes) or Auto Progress loops it.
 * One or two coherent waves bend the centreline, read on the Shape FPS hold
 * clock, so the shapes redraw like drawings and never slide.
 *
 * Stateless: every frame is a pure function of the controls and the clock.
 * Shared with tests/blackslashstorm_preview.cpp.
 */

#pragma once

#include "ZTFX_Common.h"

namespace ztfx {
namespace bslash {

struct V2 { float x = 0, y = 0; };

enum Style { ST_CROSS = 1, ST_ORBIT, ST_FAN, ST_BARRAGE, ST_SPIRAL, ST_SCLASH, ST_STACK, ST_STARBURST, ST_COUNT = ST_STARBURST };
enum WaveType { WV_NONE = 1, WV_SINE, WV_TRIANGLE, WV_CREST, WV_SEMICIRCLE };
enum Composite { CP_OVER = 1, CP_ONLY, CP_DEBUG };

struct Params {
    int   style      = ST_CROSS;
    float cx = 0, cy = 0;        // centre, output pixels
    float scale      = 420.0f;   // output pixels: the size everything is built from
    float rotation   = 0.0f;     // radians
    int   layers     = 4;        // shape layers (slashes), 1..12
    float progress   = 0.5f;     // 0..1 when Auto Progress is off
    bool  autoProgress = true;
    float loopSec    = 0.55f;    // one slash's life when looping
    float stagger    = 0.6f;     // 0 = all slashes together, 1 = one after another

    float length     = 1.0f;
    float thick      = 1.0f;
    float taper      = 0.7f;     // 0 blunt, 1 needle tips
    float curve      = 1.0f;     // scales the Style's own bend
    float sCurve     = 0.0f;     // adds an S bend
    float crescent   = 0.5f;     // 0 = band centred on the path, 1 = all of it on the outside
    float spreadDeg  = 60.0f;
    float spacing    = 1.0f;
    float variation  = 0.2f;
    uint32_t seed    = 1u;

    int   barbs      = 2;        // per slash, evenly spaced
    float barbSize   = 1.0f;
    int   echoes     = 1;        // thin lines beside each slash
    float echoSpacing = 1.0f;
    float highlight  = 0.5f;     // width of the clipped highlight, 0 = none
    float gap        = 3.0f;     // output pixels of paper colour around each slash

    int   wave       = WV_SINE;
    float waveHeight = 0.25f;
    float waveWidth  = 1.0f;
    float waveSpeed  = 1.0f;     // cycles per second

    float ink[3]     = {0.0f, 0.0f, 0.0f};
    float paper[3]   = {1.0f, 1.0f, 1.0f};
    float wash       = 0.0f;     // fade the shot toward the paper colour under the slashes
    float shapeFps   = 12.0f;    // 0 = comp rate
    float fps        = 24.0f;
    int   composite  = CP_OVER;
    float unit       = 1.0f;     // output pixels per 1 px at 1080p
};

struct Stats {
    int   shapes = 0;            // slashes that drew anything this frame
    float inkCover = 0.0f;       // mean ink coverage 0..1
};

// ------------------------------------------------------------- helpers ----
inline uint32_t mixu(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x85EBCA6Bu + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
inline float rnd(uint32_t s, uint32_t k) { return (mixu(s, k) & 0x00FFFFFFu) / 16777216.0f; }
inline float easeOut(float x) { x = saturate(x); return 1.0f - (1.0f - x) * (1.0f - x); }
inline float easeIn(float x) { x = saturate(x); return x * x; }

// Width along a stroke, v = 0 tail .. 1 tip. Peaks at a/(a+b).
inline float brush(float v, float a, float b) {
    if (v <= 0.0f || v >= 1.0f) return 0.0f;
    const float pk = a / (a + b);
    const float m = std::pow(pk, a) * std::pow(1.0f - pk, b);
    return std::pow(v, a) * std::pow(1.0f - v, b) / m;
}

inline float waveProfile(int type, float u) {
    const float f = u - std::floor(u);
    switch (type) {
        case WV_TRIANGLE:   return 1.0f - 4.0f * std::fabs(f - 0.5f);
        case WV_CREST: { const float s = std::sin(2.0f * kPI * f);
                         return s >= 0.0f ? std::pow(s, 0.55f) : -0.45f * std::pow(-s, 1.4f); }
        case WV_SEMICIRCLE: { const float z = f * 2.0f - 1.0f;
                              return std::sqrt(std::max(0.0f, 1.0f - z * z)) * 2.0f - 1.0f; }
        case WV_SINE:       return std::sin(2.0f * kPI * f);
        default:            return 0.0f;
    }
}

// ---------------------------------------------------------- scan fill ----
// Anti-aliased non-zero fill of a closed polygon, ADDED into the plane (the
// caller clamps). Four sub-scanlines per pixel row with exact horizontal span
// coverage, so edges are clean at any angle. Non-zero rather than even-odd: a
// ribbon that folds over itself on a tight bend must stay solid.
struct Box { int x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
             void add(const Box& b) { x0 = std::min(x0, b.x0); y0 = std::min(y0, b.y0); x1 = std::max(x1, b.x1); y1 = std::max(y1, b.y1); }
             bool empty() const { return x1 < x0 || y1 < y0; } };

inline Box fillPoly(Plane& P, const std::vector<V2>& poly) {
    Box box;
    const size_t n = poly.size();
    if (n < 3 || P.w <= 0 || P.h <= 0) return box;
    float minY = poly[0].y, maxY = poly[0].y, minX = poly[0].x, maxX = poly[0].x;
    for (const V2& v : poly) { minY = std::min(minY, v.y); maxY = std::max(maxY, v.y); minX = std::min(minX, v.x); maxX = std::max(maxX, v.x); }
    const int y0 = std::max(0, (int)std::floor(minY)), y1 = std::min(P.h - 1, (int)std::floor(maxY));
    if (y1 < y0 || maxX < 0.0f || minX > (float)P.w) return box;
    box.x0 = std::max(0, (int)std::floor(minX)); box.x1 = std::min(P.w - 1, (int)std::floor(maxX));
    box.y0 = y0; box.y1 = y1;
    if (box.x1 < box.x0) { box = Box(); return box; }
    struct Hit { float x; int d; };
    std::vector<Hit> hits;
    const int SUB = 4;
    for (int y = y0; y <= y1; ++y) {
        float* row = P.row(y);
        for (int s = 0; s < SUB; ++s) {
            const float fy = (float)y + ((float)s + 0.5f) / SUB;
            hits.clear();
            for (size_t i = 0, j = n - 1; i < n; j = i++) {
                const V2 a = poly[j], b = poly[i];
                if ((a.y > fy) == (b.y > fy)) continue;
                hits.push_back({ a.x + (b.x - a.x) * (fy - a.y) / (b.y - a.y), b.y > a.y ? 1 : -1 });
            }
            if (hits.size() < 2) continue;
            std::sort(hits.begin(), hits.end(), [](const Hit& p, const Hit& q) { return p.x < q.x; });
            int wind = 0;
            for (size_t k = 0; k + 1 < hits.size(); ++k) {
                wind += hits[k].d;
                if (wind == 0) continue;
                float xa = hits[k].x, xb = hits[k + 1].x;
                if (xb <= 0.0f || xa >= (float)P.w) continue;
                xa = std::max(0.0f, xa); xb = std::min((float)P.w, xb);
                if (xb <= xa) continue;
                const int ia = (int)xa, ib = std::min(P.w - 1, (int)xb);
                const float wgt = 1.0f / SUB;
                if (ia == ib) { row[ia] += (xb - xa) * wgt; continue; }
                row[ia] += ((float)(ia + 1) - xa) * wgt;
                for (int x = ia + 1; x < ib; ++x) row[x] += wgt;
                row[ib] += (xb - (float)ib) * wgt;
            }
        }
    }
    return box;
}

// ------------------------------------------------------------- slashes ----
struct Slash {
    V2    c;               // where the middle of the stroke sits
    float ang = 0;         // heading at the middle, radians
    float len = 100;       // centreline length
    float width = 20;      // widest full width
    float bend = 0;        // total turn over the length, radians
    float sbend = 0;       // S-curve turn, radians
    bool  reverse = false; // travel the other way along the same path
};

// One Style recipe: where slash i of n sits. Everything is built from S (scale).
inline Slash recipe(const Params& P, int i, int n, uint32_t cyc) {
    Slash s;
    const float S = P.scale;
    const float g = n > 1 ? (float)i / (float)(n - 1) - 0.5f : 0.0f;   // -0.5 .. 0.5 across the stack
    const float rot = P.rotation;
    const float spread = P.spreadDeg * (kPI / 180.0f);
    const float cr = std::cos(rot), sr = std::sin(rot);
    const V2 C{ P.cx, P.cy };
    const V2 nrm{ -sr, cr };                                           // across the style's main axis
    s.len = S * 1.6f * P.length;
    s.width = S * 0.20f * P.thick;
    s.c = C; s.ang = rot;

    switch (P.style) {
        default:
        case ST_CROSS: {                       // two families of crescents crossing in an X
            const int fam = i & 1, pair = i / 2, pairs = (n + 1) / 2;
            const float sg = fam ? 1.0f : -1.0f;
            s.ang = rot + sg * spread * 0.5f;
            const float off = ((float)pair - (float)(pairs - 1) * 0.5f) * S * 0.24f * P.spacing;
            s.c.x = C.x - std::sin(s.ang) * off; s.c.y = C.y + std::cos(s.ang) * off;
            s.bend = sg * 0.9f * P.curve;
            s.len *= 1.0f - 0.10f * (float)pair;
            s.reverse = fam != 0;
        } break;
        case ST_ORBIT: {                       // arcs wrapping round the centre
            const float a = rot + 2.0f * kPI * (float)i / (float)n;
            const float r = S * (0.52f + 0.13f * (float)(i % 3)) * P.spacing;
            s.c.x = C.x + std::cos(a) * r; s.c.y = C.y + std::sin(a) * r;
            s.ang = a + kPI * 0.5f;
            s.len *= 0.80f;
            s.bend = clampf(s.len / std::max(1.0f, r) * P.curve, -5.6f, 5.6f);
            s.reverse = (i & 1) != 0;
        } break;
        case ST_FAN: {                         // a fan of cuts from one side
            s.ang = rot + g * spread;
            s.c.x = C.x + std::cos(s.ang) * S * 0.18f; s.c.y = C.y + std::sin(s.ang) * S * 0.18f;
            s.bend = 0.40f * P.curve * (g >= 0.0f ? 1.0f : -1.0f);
            s.len *= 1.0f - 0.35f * std::fabs(g);
        } break;
        case ST_BARRAGE: {                     // parallel cuts stacked across the frame
            s.c.x = C.x + nrm.x * g * S * 1.15f * P.spacing; s.c.y = C.y + nrm.y * g * S * 1.15f * P.spacing;
            s.bend = 0.20f * P.curve * ((i & 1) ? 1.0f : -1.0f);
            s.len *= 0.82f + 0.09f * (float)((i * 7) % 3);
            s.reverse = (i & 1) != 0;
        } break;
        case ST_SPIRAL: {                      // arms curling in toward the centre
            const float a = rot + 2.0f * kPI * (float)i / (float)n;
            s.c.x = C.x + std::cos(a) * S * 0.42f * P.spacing; s.c.y = C.y + std::sin(a) * S * 0.42f * P.spacing;
            s.ang = a + kPI * 0.5f + 0.55f;
            s.bend = 1.9f * P.curve;
            s.len *= 0.72f;
        } break;
        case ST_SCLASH: {                      // long S-curves passing each other
            const int fam = i & 1;
            s.ang = rot + (fam ? kPI : 0.0f) + g * 0.45f;
            s.c.x = C.x + nrm.x * g * S * 0.85f * P.spacing; s.c.y = C.y + nrm.y * g * S * 0.85f * P.spacing;
            s.sbend = 2.2f * P.curve;
            s.bend = 0.30f * P.curve;
        } break;
        case ST_STACK: {                       // crescents stacked like a rising moon
            s.ang = rot + g * spread * 0.5f;
            s.c.x = C.x + nrm.x * g * S * 0.95f * P.spacing; s.c.y = C.y + nrm.y * g * S * 0.95f * P.spacing;
            s.bend = 1.5f * P.curve;
            s.len *= 0.85f;
        } break;
        case ST_STARBURST: {                   // straight cuts thrown out from the centre
            const float a = rot + 2.0f * kPI * (float)i / (float)n;
            s.ang = a;
            s.c.x = C.x + std::cos(a) * S * 0.58f * P.spacing; s.c.y = C.y + std::sin(a) * S * 0.58f * P.spacing;
            s.bend = 0.08f * P.curve;
            s.len *= 0.56f;
            s.width *= 0.75f;
        } break;
    }
    s.sbend += P.sCurve * 2.4f;

    // Variation: the only randomness. Reseeded each loop so a looping storm is
    // not one drawing repeated; at 0 the stack is perfectly regular.
    if (P.variation > 0.0f) {
        const uint32_t vs = mixu(mixu(P.seed, (uint32_t)i * 977u + 13u), cyc);
        s.ang   += (rnd(vs, 1u) - 0.5f) * 0.50f * P.variation;
        s.len   *= 1.0f + (rnd(vs, 2u) - 0.5f) * 0.40f * P.variation;
        s.width *= 1.0f + (rnd(vs, 3u) - 0.5f) * 0.60f * P.variation;
        s.c.x   += (rnd(vs, 4u) - 0.5f) * S * 0.20f * P.variation;
        s.c.y   += (rnd(vs, 5u) - 0.5f) * S * 0.20f * P.variation;
        s.bend  *= 1.0f + (rnd(vs, 6u) - 0.5f) * 0.50f * P.variation;
    }
    return s;
}

// The slash's centreline, tail first, with the wave already applied.
inline void centreline(const Slash& s, const Params& P, int index, float tq, std::vector<V2>& pts) {
    const int M = 80;
    pts.resize((size_t)M + 1);
    const float step = s.len / M;
    V2 p;
    for (int i = 0; i <= M; ++i) {
        const float u = (float)i / M;
        pts[(size_t)i] = p;
        const float h = s.ang + s.bend * (u - 0.5f) + s.sbend * 0.5f * std::sin(2.0f * kPI * u);
        p.x += std::cos(h) * step; p.y += std::sin(h) * step;
    }
    const V2 mid = pts[(size_t)M / 2];
    for (V2& q : pts) { q.x += s.c.x - mid.x; q.y += s.c.y - mid.y; }

    if (P.wave != WV_NONE && P.waveHeight > 0.0f) {
        // a coherent wave across the stroke, pinned at both tips
        const float amp = P.scale * 0.06f * P.waveHeight;
        const float lambda = std::max(8.0f, P.scale * 0.6f * P.waveWidth);
        std::vector<V2> out(pts.size());
        for (int i = 0; i <= M; ++i) {
            const V2 a = pts[(size_t)std::max(0, i - 1)], b = pts[(size_t)std::min(M, i + 1)];
            float tx = b.x - a.x, ty = b.y - a.y;
            const float l = std::sqrt(tx * tx + ty * ty);
            if (l > 1e-6f) { tx /= l; ty /= l; }
            const float u = (float)i / M;
            const float d = amp * waveProfile(P.wave, u * s.len / lambda + (float)index * 0.37f + P.waveSpeed * tq)
                          * std::pow(std::max(0.0f, std::sin(kPI * u)), 0.8f);   // max: sin(pi) is a hair below zero, and pow of that is NaN
            out[(size_t)i].x = pts[(size_t)i].x - ty * d; out[(size_t)i].y = pts[(size_t)i].y + tx * d;
        }
        pts.swap(out);
    }
    if (s.reverse) std::reverse(pts.begin(), pts.end());
}

// Point and unit tangent at u on a sampled centreline.
inline void sampleLine(const std::vector<V2>& pts, float u, V2& p, V2& t) {
    const int M = (int)pts.size() - 1;
    const float f = saturate(u) * M;
    const int i = std::min(M - 1, (int)f);
    const float k = f - (float)i;
    const V2 a = pts[(size_t)i], b = pts[(size_t)i + 1];
    p.x = a.x + (b.x - a.x) * k; p.y = a.y + (b.y - a.y) * k;
    const V2 a0 = pts[(size_t)std::max(0, i - 1)], b0 = pts[(size_t)std::min(M, i + 2)];
    t.x = b0.x - a0.x; t.y = b0.y - a0.y;
    const float l = std::sqrt(t.x * t.x + t.y * t.y);
    if (l > 1e-6f) { t.x /= l; t.y /= l; } else { t.x = 1; t.y = 0; }
}

// A closed tapered band between u0 and u1 of the centreline. `out` is +1 or -1:
// which side of the path is the outside of the curve. `shift` slides the whole
// band along the outward normal; `grow` adds to the half-width everywhere.
inline void ribbon(const std::vector<V2>& line, float u0, float u1, float wmax, float pa, float pb,
                   float crescent, float out, float shift, float grow, std::vector<V2>& poly) {
    poly.clear();
    if (u1 - u0 < 1e-4f || wmax <= 0.0f) return;
    const int K = 56;
    std::vector<V2> a((size_t)K + 1), b((size_t)K + 1);
    for (int i = 0; i <= K; ++i) {
        const float v = (float)i / K;
        V2 p, t; sampleLine(line, u0 + (u1 - u0) * v, p, t);
        const float nx = -t.y * out, ny = t.x * out;                 // outward normal
        const float w = wmax * brush(v, pa, pb);
        const float wo = w * (0.5f + 0.5f * crescent) + (w > 0.0f ? grow : grow * 0.5f);
        const float wi = w * (0.5f - 0.5f * crescent) + (w > 0.0f ? grow : grow * 0.5f);
        a[(size_t)i].x = p.x + nx * (shift + wo); a[(size_t)i].y = p.y + ny * (shift + wo);
        b[(size_t)i].x = p.x + nx * (shift - wi); b[(size_t)i].y = p.y + ny * (shift - wi);
    }
    poly.reserve((size_t)(2 * K + 2));
    for (int i = 0; i <= K; ++i) poly.push_back(a[(size_t)i]);
    for (int i = K; i >= 0; --i) poly.push_back(b[(size_t)i]);
}

// -------------------------------------------------------------- render ----
// src and dst are 8-bpc ARGB worlds of the same size. t is comp time in seconds.
inline Stats render(const Img& src, Img& dst, const Params& P, double t) {
    Stats st;
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0) return st;
    const int sw = std::min(src.w, W), sh = std::min(src.h, H);
    const int n = std::max(1, std::min(12, P.layers));

    // start from the input (or clear, for Slashes Only / Debug Shapes)
    std::vector<float> rgb((size_t)W * H * 3), alpha((size_t)W * H, 0.0f);
    for (int y = 0; y < H; ++y) {
        const PF_Pixel* sp = y < sh ? src.row(y) : nullptr;
        for (int x = 0; x < W; ++x) {
            const size_t i = (size_t)y * W + x;
            if (P.composite == CP_OVER && sp && x < sw) {
                rgb[i * 3] = sp[x].red / 255.0f; rgb[i * 3 + 1] = sp[x].green / 255.0f; rgb[i * 3 + 2] = sp[x].blue / 255.0f;
                alpha[i] = sp[x].alpha / 255.0f;
            } else { rgb[i * 3] = P.ink[0]; rgb[i * 3 + 1] = P.ink[1]; rgb[i * 3 + 2] = P.ink[2]; }
        }
    }

    // the hold clock
    const float fps = P.fps > 1.0f ? P.fps : 24.0f;
    const float sfps = (P.shapeFps > 0.5f && P.shapeFps < fps) ? P.shapeFps : fps;
    const float tq = (float)(std::floor(t * sfps + 1e-4) / sfps);

    Plane L, Hl, G;                                   // ink, highlight, paper gap
    L.init(W, H); Hl.init(W, H); G.init(W, H);
    std::vector<V2> line, poly;
    double inkSum = 0;
    const float U = P.unit;
    const float pa = lerpf(0.35f, 1.60f, saturate(P.taper)), pb = lerpf(0.30f, 1.20f, saturate(P.taper));
    static const float kDebug[8][3] = { {0.84f, 0.33f, 0.33f}, {0.33f, 0.66f, 0.84f}, {0.43f, 0.78f, 0.47f}, {0.87f, 0.75f, 0.35f},
                                        {0.73f, 0.43f, 0.84f}, {0.35f, 0.80f, 0.76f}, {0.90f, 0.55f, 0.35f}, {0.59f, 0.59f, 0.86f} };

    for (int i = 0; i < n; ++i) {
        // how far through its life this slash is
        float prog; uint32_t cyc = 0u;
        const float f = n > 1 ? (float)i / (float)(n - 1) : 0.0f;
        if (P.autoProgress) {
            const float loop = std::max(0.05f, P.loopSec);
            const float ph = tq / loop + (float)i / (float)n * saturate(P.stagger);
            cyc = (uint32_t)(int32_t)std::floor(ph);
            prog = ph - std::floor(ph);
        } else {
            const float sgr = saturate(P.stagger);
            prog = saturate(P.progress * (1.0f + sgr) - sgr * f);
        }
        if (prog <= 0.0005f || prog >= 0.9995f) continue;

        float u0 = 0.0f, u1 = 1.0f, thin = 1.0f;
        if (prog < 0.35f)      u1 = 0.12f + 0.88f * easeOut(prog / 0.35f);
        else if (prog > 0.62f) { const float q = (prog - 0.62f) / 0.38f; u0 = 0.96f * easeIn(q) + 0.04f * q; thin = 1.0f - 0.45f * q; }
        const float span = u1 - u0;
        if (span < 0.01f) continue;

        const Slash s = recipe(P, i, n, P.autoProgress ? cyc : 0u);
        centreline(s, P, i, tq, line);
        // which side of the path is the outside of the bend
        V2 p0, t0, p1, t1; sampleLine(line, 0.05f, p0, t0); sampleLine(line, 0.95f, p1, t1);
        const float out = (t0.x * t1.y - t0.y * t1.x) > 0.0f ? -1.0f : 1.0f;
        const float visLen = s.len * span;
        const float wmax = std::min(s.width * thin, 0.24f * visLen);
        if (wmax < 0.3f) continue;

        Box box, hbox, gbox;
        // the paper-coloured gap: the same stroke, a little fatter
        if (P.gap > 0.0f) {
            ribbon(line, u0, u1, wmax, pa, pb, P.crescent, out, 0.0f, P.gap, poly);
            gbox = fillPoly(G, poly);
        }
        // the stroke
        ribbon(line, u0, u1, wmax, pa, pb, P.crescent, out, 0.0f, 0.0f, poly);
        box.add(fillPoly(L, poly));
        // barbs: clean teeth along the outer edge, raked back toward the tail
        const int nb = std::max(0, std::min(12, P.barbs));
        for (int b = 0; b < nb; ++b) {
            const float v = lerpf(0.20f, 0.82f, ((float)b + 0.5f) / (float)nb);
            const float w = wmax * brush(v, pa, pb);
            if (w < 1.0f) continue;
            const float du = (w * 0.30f * P.barbSize) / std::max(1.0f, visLen) ;
            V2 pc, tc, pl, tl, pr, tr;
            sampleLine(line, u0 + span * v, pc, tc);
            sampleLine(line, u0 + span * saturate(v - du), pl, tl);
            sampleLine(line, u0 + span * saturate(v + du), pr, tr);
            const float edge = w * (0.5f + 0.5f * P.crescent);
            auto onEdge = [&](const V2& p, const V2& tt, float k) { V2 q; q.x = p.x + (-tt.y * out) * edge * k; q.y = p.y + (tt.x * out) * edge * k; return q; };
            const V2 base0 = onEdge(pl, tl, 0.55f), base1 = onEdge(pr, tr, 0.55f), root = onEdge(pc, tc, 1.0f);
            const float hgt = w * 0.95f * P.barbSize, rake = w * 1.35f * P.barbSize;
            V2 apex; apex.x = root.x + (-tc.y * out) * hgt - tc.x * rake; apex.y = root.y + (tc.x * out) * hgt - tc.y * rake;
            poly.clear(); poly.push_back(base0); poly.push_back(apex); poly.push_back(base1);
            box.add(fillPoly(L, poly));
        }
        // echo lines: thin copies riding outside the stroke
        const int ne = std::max(0, std::min(6, P.echoes));
        for (int e = 1; e <= ne; ++e) {
            const float a0 = 0.08f + 0.07f * (float)e, a1 = 0.84f - 0.06f * (float)e;
            if (a1 - a0 < 0.1f) break;
            const float shift = wmax * (0.5f + 0.5f * P.crescent) + (float)e * P.scale * 0.034f * P.echoSpacing + U * 2.0f;
            const float ew = std::max(U * 1.6f, wmax * 0.11f / std::sqrt((float)e));
            ribbon(line, u0 + span * a0, u0 + span * a1, ew, 1.3f, 1.1f, 0.0f, out, shift, 0.0f, poly);
            box.add(fillPoly(L, poly));
        }
        // the highlight: a narrower band on the inside, clipped to the stroke
        if (P.highlight > 0.0f && wmax > 4.0f * U) {
            ribbon(line, u0 + span * 0.20f, u0 + span * 0.90f, wmax * 0.46f * saturate(P.highlight), 1.2f, 1.0f, 0.0f, out,
                   wmax * (0.5f * P.crescent) - wmax * 0.08f, 0.0f, poly);
            hbox = fillPoly(Hl, poly);
        }
        if (box.empty()) continue;
        ++st.shapes;

        // paint this shape layer over everything before it, then clear its planes
        Box all = box; all.add(gbox); all.add(hbox);
        const float* col = P.composite == CP_DEBUG ? kDebug[i & 7] : P.ink;
        for (int y = all.y0; y <= all.y1; ++y) {
            float* lr = L.row(y); float* hr = Hl.row(y); float* gr = G.row(y);
            for (int x = all.x0; x <= all.x1; ++x) {
                const float g = saturate(gr[x]), k = saturate(lr[x]), h = std::min(saturate(hr[x]), k);
                gr[x] = 0.0f; lr[x] = 0.0f; hr[x] = 0.0f;
                if (g <= 0.0f && k <= 0.0f) continue;
                const size_t pi = (size_t)y * W + x;
                float* c = &rgb[pi * 3];
                if (P.composite != CP_DEBUG) { c[0] = lerpf(c[0], P.paper[0], g); c[1] = lerpf(c[1], P.paper[1], g); c[2] = lerpf(c[2], P.paper[2], g); }
                c[0] = lerpf(c[0], col[0], k); c[1] = lerpf(c[1], col[1], k); c[2] = lerpf(c[2], col[2], k);
                if (P.composite != CP_DEBUG) { c[0] = lerpf(c[0], P.paper[0], h); c[1] = lerpf(c[1], P.paper[1], h); c[2] = lerpf(c[2], P.paper[2], h); }
                // coverage: the stroke always counts; the gap only where it is over the picture
                const float cov = P.composite == CP_OVER ? std::max(g, k) : std::max(k, g * alpha[pi]);
                alpha[pi] = std::max(alpha[pi], P.composite == CP_OVER ? cov : k);
                inkSum += k;
            }
        }
    }

    // out
    const float washAmt = (P.composite == CP_OVER && st.shapes > 0) ? saturate(P.wash) : 0.0f;
    const float invR = 1.0f / std::max(1.0f, P.scale * 1.6f);
    for (int y = 0; y < H; ++y) {
        PF_Pixel* dp = dst.row(y);
        const PF_Pixel* sp = y < sh ? src.row(y) : nullptr;
        for (int x = 0; x < W; ++x) {
            const size_t i = (size_t)y * W + x;
            float r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2], a = alpha[i];
            if (washAmt > 0.0f && sp && x < sw) {
                // the wash goes UNDER the slashes: fade only what is still the input
                const float dx = ((float)x - P.cx) * invR, dy = ((float)y - P.cy) * invR;
                const float ws = washAmt * (1.0f - smoothstepf(0.25f, 1.0f, std::sqrt(dx * dx + dy * dy)));
                const float sr = sp[x].red / 255.0f, sg = sp[x].green / 255.0f, sb = sp[x].blue / 255.0f;
                // how much of this pixel is still the untouched input
                const float same = (std::fabs(r - sr) + std::fabs(g - sg) + std::fabs(b - sb)) < 0.004f ? 1.0f : 0.0f;
                r = lerpf(r, P.paper[0], ws * same); g = lerpf(g, P.paper[1], ws * same); b = lerpf(b, P.paper[2], ws * same);
                a = std::max(a, ws * same);
            }
            if (P.composite != CP_OVER && a <= 0.0f) { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; continue; }
            dp[x].alpha = to8(a); dp[x].red = to8(r); dp[x].green = to8(g); dp[x].blue = to8(b);
        }
    }
    st.inkCover = (float)(inkSum / ((double)W * H));
    return st;
}

} // namespace bslash
} // namespace ztfx
