#pragma once
/*
 * ZTFX_MagicCircle.h - ZT Magic Circle renderer.
 *
 * WHY THIS IS NOT ANOTHER RUNE CIRCLE
 *
 * The older circle effects (Rune Circle, Spell Seal, Seal Array, Gacha Sigil)
 * evaluate a handful of closed-form distance functions per pixel. That caps
 * them at rings, one star and tick marks, because every extra motif is another
 * term in every pixel, and it ties the animation to whatever a distance
 * function can express (a draw-on is an angular mask, a glyph is a bar).
 *
 * Here a circle is a DRAWING: a list of real pen strokes (polylines in the
 * disc's own unit space) built by a small shape library - rings, star polygons
 * as one continuous path, vesica petals, crescents, curls, gear outlines,
 * compass kites and rune glyphs generated stroke-by-stroke on a 3x4 node
 * lattice. Every stroke knows its layer, its kind and its place in the drawing
 * order. Each frame:
 *
 *   1. the strokes of each of four LAYERS (outer, middle, inner, core) are
 *      rasterised into a texture that lives on the disc plane, with anti-
 *      aliased capsule coverage, a separate ink-outline channel and a hot
 *      (emission) channel. Activations act on strokes here: how much of each
 *      stroke is drawn, the pen tip's heat, a glyph's pop, boil wobble, cracks,
 *      the hole a sword punches, shards flying apart.
 *   2. each layer texture gets a mip chain and an in-plane glow (so a tilted
 *      circle's glow is tilted with it).
 *   3. every screen pixel casts a ray through the comp camera, hits each layer's
 *      own plane (layers lift apart along the normal in Stack Rise), and reads
 *      the texture with an anisotropic footprint - so the far side of a tilted
 *      circle thins and stays clean instead of shimmering. Counter-rotation is a
 *      rotation of the lookup, so it is free.
 *   4. two looks finish it: 2D Cel (flat ink outline + core + banded glow,
 *      held drawings and boil) and Real (HDR emission, three-scale bloom, film
 *      roll-off, embers and sparks, light cast onto the plate, plate grain).
 *
 * Everything is a pure function of (params, time, seed). No state between
 * frames. All lengths are in disc-radius units or px@1080 x pxScale.
 */
#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"
#include "ZTFX_SpellSeal.h"   // seal::sealBasis
#include "ZTFX_GameFX.h"      // gfx::gfxBeat
#include "practical_particles/photo.h"
#include <thread>
#include <vector>
#include <algorithm>
#include <cmath>

namespace ztfx {
namespace mc {

constexpr float kTau = 6.28318531f;
namespace photo = ztfx::practical::photo;

enum Design {
    D_RING_STACK = 0, D_PENTAGRAM, D_HEXAGRAM, D_OCTAGRAM, D_HEPTAGRAM,
    D_RUNE_BANDS, D_CLOCKWORK, D_COMPASS, D_ORNATE_SEAL, D_ORNATE_BLOOM,
    D_SIGIL_LATTICE, D_COUNT
};
static const char* const kDesignMenu =
    "Ring Stack|Pentagram Seal|Hexagram|Octagram|Heptagram|Rune Bands|Clockwork|"
    "Compass Rose|Ornate Seal|Ornate Bloom|Sigil Lattice";
static const char* const kDesignNames[D_COUNT] = {
    "Ring Stack", "Pentagram Seal", "Hexagram", "Octagram", "Heptagram", "Rune Bands",
    "Clockwork", "Compass Rose", "Ornate Seal", "Ornate Bloom", "Sigil Lattice" };

enum Look { L_CEL = 0, L_REAL, L_COUNT };
static const char* const kLookMenu = "2D Cel|Real";

enum Activation { A_DRAW_ON = 0, A_TYPE_IN, A_SPIN_UP, A_FLASH, A_STACK, A_SHATTER, A_PIERCE, A_COUNT };
static const char* const kActMenu =
    "Draw On|Rune Type-In|Spin Up|Flash Ignite|Stack Rise|Shatter Out|Sword Pierce";
static const char* const kActNames[A_COUNT] = {
    "Draw On", "Rune Type-In", "Spin Up", "Flash Ignite", "Stack Rise", "Shatter Out", "Sword Pierce" };

enum Output { O_COMP = 0, O_ONLY, O_LINES, O_GLOW, O_ENERGY, O_LIGHT, O_MATTE, O_COUNT };
static const char* const kOutMenu =
    "Composite|Circle Only|Lines Pass|Glow Pass|Energy Pass|Light on Plate|Matte";
static const char* const kOutNames[O_COUNT] = {
    "Composite", "Circle Only", "Lines Pass", "Glow Pass", "Energy Pass", "Light on Plate", "Matte" };

enum Palette { P_CUSTOM = 0, P_ARCANE, P_GOLD, P_CRIMSON, P_VIOLET, P_EMERALD, P_MANGA, P_COUNT };
static const char* const kPaletteMenu = "Custom Colours|Arcane Blue|Royal Gold|Crimson|Violet|Emerald|Manga Ink";

struct RGB { float r = 1, g = 1, b = 1; };

struct Params {
    int design = D_ORNATE_SEAL;
    int look = L_CEL;
    int act = A_DRAW_ON;
    int output = O_COMP;
    int palette = P_ARCANE;

    // timing
    float t = 0.0f;              // layer time, seconds
    float progress = 1.0f;       // 0..1 (manual)
    bool autoTiming = true;
    float autoStart = 0.0f;      // seconds
    float actSec = 1.2f;         // activation length, seconds (also used for event timing)
    float frameSec = 1.0f / 24.0f;

    // placement, buffer pixels
    float cx = 960, cy = 540, cz = 0;
    float yaw = 0, pitch = 0, roll = 0;     // degrees
    float radius = 300;                     // buffer px

    // shape
    float lineWeight = 1.0f;
    float detail = 1.0f;
    float spin = 9.0f;            // deg/sec, outer layer
    float counter = 1.0f;         // counter-rotation strength
    float stack = 1.0f;           // Stack Rise height
    uint32_t seed = 1;

    // colour / look
    RGB line{0.90f, 0.97f, 1.00f};
    RGB glow{0.24f, 0.59f, 1.00f};
    RGB ink {0.03f, 0.07f, 0.19f};
    float glowAmt = 1.0f;
    float intensity = 1.0f;
    float holdFps = 12.0f;        // Cel: drawings per second (0 = every frame)
    float boil = 0.5f;            // Cel line wobble per drawing
    int   celBands = 2;           // Cel glow bands (0 = soft)
    float inkAmt = 0.85f;         // Cel ink outline

    // Real
    float bloom = 1.0f;
    float embers = 0.5f;
    float sparks = 1.0f;
    float plateLight = 0.5f;
    float grain = 1.0f;

    // burst
    bool burstToCamera = true;
    float burstLen = 1.0f;

    float opacity = 1.0f;
    float discFill = 0.3f;        // flat wash inside the disc
    float pxScale = 1.0f;         // buffer px per px@1080
};

inline void applyPalette(Params& P) {
    auto set = [&](float lr, float lg, float lb, float gr, float gg, float gb, float ir, float ig, float ib) {
        P.line = {lr / 255.f, lg / 255.f, lb / 255.f};
        P.glow = {gr / 255.f, gg / 255.f, gb / 255.f};
        P.ink  = {ir / 255.f, ig / 255.f, ib / 255.f};
    };
    switch (P.palette) {
        case P_ARCANE:  set(232, 248, 255,  60, 150, 255,   8, 18, 48); break;
        case P_GOLD:    set(255, 246, 214, 255, 166,  46,  52, 22,  4); break;
        case P_CRIMSON: set(255, 228, 222, 255,  44,  40,  46,  4,  8); break;
        case P_VIOLET:  set(246, 232, 255, 170,  84, 255,  30,  8, 52); break;
        case P_EMERALD: set(228, 255, 238,  40, 228, 130,   4, 40, 22); break;
        case P_MANGA:   set(255, 255, 255, 225, 228, 235,   0,  0,  0); break;
        default: break;
    }
}

// =====================================================================
//  Shape library
// =====================================================================
struct V2 { float x = 0, y = 0; };
inline V2 v2(float x, float y) { V2 v; v.x = x; v.y = y; return v; }
inline V2 polar(float a, float r) { return v2(std::cos(a) * r, std::sin(a) * r); }

enum Kind : uint8_t { K_RING = 0, K_GEOM, K_ORN, K_TICK, K_GLYPH, K_CORE, K_FX, K_NKIND };

struct Stroke {
    int p0 = 0, n = 0;
    float w = 0.01f;
    uint8_t layer = 0, kind = 0;
    float order = 0.0f;           // place in the drawing, 0..1
    float hot = 0.0f;             // own emission (fx strokes)
    int glyph = -1;
    float gcx = 0, gcy = 0;       // glyph centre (pop)
    float len = 0;
};

struct Shape {
    std::vector<V2> pts;
    std::vector<Stroke> st;
    int glyphs = 0;
};

// line weights, in disc radius units
constexpr float W_HEAVY = 0.0165f, W_MAIN = 0.0108f, W_FINE = 0.0068f, W_HAIR = 0.0044f;

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t v) : s(v * 2654435761u ^ 0x9E3779B9u) { if (!s) s = 1; next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (float)(next() & 0xFFFFFF) / 16777216.0f; }
    int i(int n) { return n <= 1 ? 0 : (int)(next() % (uint32_t)n); }
};

struct Builder {
    Shape& sh;
    uint32_t seed;
    float detail;
    uint8_t layer = 0, kind = K_RING;
    float w = W_MAIN;
    int glyph = -1;
    float gcx = 0, gcy = 0;

    Builder(Shape& s, uint32_t sd, float det) : sh(s), seed(sd), detail(det) {}
    void set(int L, int K, float W) { layer = (uint8_t)L; kind = (uint8_t)K; w = W; }

    void emit(const std::vector<V2>& p, bool closed) {
        if (p.empty()) return;
        Stroke s;
        s.p0 = (int)sh.pts.size();
        s.w = w; s.layer = layer; s.kind = kind; s.glyph = glyph; s.gcx = gcx; s.gcy = gcy;
        for (const V2& q : p) sh.pts.push_back(q);
        if (closed && p.size() > 2) sh.pts.push_back(p[0]);
        if (p.size() == 1) sh.pts.push_back(p[0]);      // a dot: zero-length capsule
        s.n = (int)sh.pts.size() - s.p0;
        float L = 0;
        for (int i = 1; i < s.n; ++i) {
            const V2 a = sh.pts[s.p0 + i - 1], b = sh.pts[s.p0 + i];
            L += std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        }
        s.len = std::max(L, 1e-4f);
        sh.st.push_back(s);
    }

    static int arcSegs(float r, float sweep) {
        return std::max(3, (int)std::ceil(std::fabs(sweep) / kTau * (300.0f * r + 24.0f)));
    }
    void arc(float cx, float cy, float r, float a0, float a1) {
        const int n = arcSegs(r, a1 - a0);
        std::vector<V2> p; p.reserve(n + 1);
        for (int i = 0; i <= n; ++i) { const float a = a0 + (a1 - a0) * (float)i / (float)n; p.push_back(v2(cx + std::cos(a) * r, cy + std::sin(a) * r)); }
        emit(p, false);
    }
    void circle(float cx, float cy, float r, float start = -kTau * 0.25f) {
        const int n = arcSegs(r, kTau);
        std::vector<V2> p; p.reserve(n);
        for (int i = 0; i < n; ++i) { const float a = start + kTau * (float)i / (float)n; p.push_back(v2(cx + std::cos(a) * r, cy + std::sin(a) * r)); }
        emit(p, true);
    }
    void dot(float cx, float cy, float r) {
        const float sw = w; w = r * 2.0f;
        std::vector<V2> p(1, v2(cx, cy)); emit(p, false);
        w = sw;
    }
    void path(const std::vector<V2>& c, bool closed) {
        std::vector<V2> p;
        const size_t m = c.size();
        const size_t edges = closed ? m : m - 1;
        for (size_t e = 0; e < edges; ++e) {
            const V2 a = c[e], b = c[(e + 1) % m];
            const float L = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
            const int n = std::max(1, (int)std::ceil(L * 40.0f));
            for (int i = 0; i < n; ++i) { const float t = (float)i / (float)n; p.push_back(v2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t)); }
        }
        if (!closed) p.push_back(c[m - 1]);
        emit(p, closed);
    }
    void line(V2 a, V2 b) { std::vector<V2> c = {a, b}; path(c, false); }
    void polygon(int n, float r, float rot, float cx = 0, float cy = 0) {
        std::vector<V2> c;
        for (int i = 0; i < n; ++i) { V2 q = polar(rot + kTau * i / n, r); c.push_back(v2(q.x + cx, q.y + cy)); }
        path(c, true);
    }
    // {n/k} star polygon, drawn as ONE continuous pen path when gcd(n,k)==1
    void star(int n, int k, float r, float rot) {
        int a = n, b = k; while (b) { int t = a % b; a = b; b = t; }
        const int g = a, m = n / g;
        for (int j = 0; j < g; ++j) {
            std::vector<V2> c;
            for (int i = 0; i < m; ++i) c.push_back(polar(rot + kTau * (float)((j + i * k) % n) / n, r));
            path(c, true);
        }
    }
    void ticks(float r0, float r1, int count, float rot, int longEvery, float longExtra) {
        count = std::max(4, (int)std::lround(count * std::sqrt(detail)));
        for (int i = 0; i < count; ++i) {
            const float a = rot + kTau * (i + 0.5f) / count;
            const bool lg = longEvery > 0 && (i % longEvery) == 0;
            line(polar(a, r0 - (lg ? longExtra : 0.0f)), polar(a, r1));
        }
    }
    void dotRing(float r, int count, float dr, float rot) {
        for (int i = 0; i < count; ++i) { const V2 q = polar(rot + kTau * i / count, r); dot(q.x, q.y, dr); }
    }
    // circular arc from A to B bulging by h (positive = to the left of A->B)
    void arcBetween(V2 A, V2 B, float h) {
        const float dx = B.x - A.x, dy = B.y - A.y, c = std::sqrt(dx * dx + dy * dy);
        if (c < 1e-5f) return;
        h = clampf(h, -0.49f * c, 0.49f * c);
        if (std::fabs(h) < 1e-4f) { line(A, B); return; }
        const float nx = -dy / c, ny = dx / c;          // left normal
        const float half = 0.5f * c, ah = std::fabs(h);
        const float rho = (ah * ah + half * half) / (2.0f * ah);
        const float sgn = h > 0 ? 1.0f : -1.0f;
        const float mx = 0.5f * (A.x + B.x), my = 0.5f * (A.y + B.y);
        const float ccx = mx - nx * sgn * (rho - ah), ccy = my - ny * sgn * (rho - ah);
        float a0 = std::atan2(A.y - ccy, A.x - ccx), a1 = std::atan2(B.y - ccy, B.x - ccx);
        float d = a1 - a0;
        while (d > kTau * 0.5f) d -= kTau;
        while (d < -kTau * 0.5f) d += kTau;
        arc(ccx, ccy, rho, a0, a0 + d);
    }
    void vesica(V2 A, V2 B, float bulge) {
        const float c = std::sqrt((B.x - A.x) * (B.x - A.x) + (B.y - A.y) * (B.y - A.y));
        arcBetween(A, B, bulge * c);
        arcBetween(B, A, bulge * c);
    }
    // a crescent from A to B: a half-circle and a shallower arc on the same side
    void crescent(V2 A, V2 B, float side) {
        const float c = std::sqrt((B.x - A.x) * (B.x - A.x) + (B.y - A.y) * (B.y - A.y));
        arcBetween(A, B, side * 0.48f * c);
        arcBetween(A, B, side * 0.22f * c);
    }
    void curl(V2 c, float r0, float a0, float turns, float dir) {
        const int n = std::max(12, (int)(turns * 48));
        std::vector<V2> p;
        for (int i = 0; i <= n; ++i) {
            const float u = (float)i / n, a = a0 + dir * u * turns * kTau, r = r0 * (1.0f - 0.78f * u);
            p.push_back(v2(c.x + std::cos(a) * r, c.y + std::sin(a) * r));
        }
        emit(p, false);
    }
    void scallops(float r, int count, float depth, float rot) {
        for (int i = 0; i < count; ++i) {
            const V2 A = polar(rot + kTau * i / count, r), B = polar(rot + kTau * (i + 1) / count, r);
            // the left normal of A->B (angles increasing) points INTO the circle; outward is negative
            arcBetween(A, B, -depth);
        }
    }
    void gear(float cx, float cy, float r, int teeth, float depth, float rot) {
        static const float br[6] = {0.0f, 0.12f, 0.26f, 0.58f, 0.72f, 1.0f};
        static const float bh[6] = {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f};
        std::vector<V2> p;
        const float cell = kTau / teeth;
        for (int t = 0; t < teeth; ++t) {
            for (int s = 0; s < 5; ++s) {
                const int n = std::max(1, (int)std::ceil((br[s + 1] - br[s]) * cell * (r + depth) * 300.0f));
                for (int i = 0; i < n; ++i) {
                    const float u = (float)i / n, ph = br[s] + (br[s + 1] - br[s]) * u;
                    const float hh = bh[s] + (bh[s + 1] - bh[s]) * u;
                    const float a = rot + cell * (t + ph), rr = r + depth * hh;
                    p.push_back(v2(cx + std::cos(a) * rr, cy + std::sin(a) * rr));
                }
            }
        }
        emit(p, true);
    }
    void kite(float ang, float rOut, float rIn, float sideR, float sideAng) {
        std::vector<V2> c = {polar(ang, rOut), polar(ang + sideAng, sideR), polar(ang + kTau * 0.5f, rIn), polar(ang - sideAng, sideR)};
        path(c, true);
        line(polar(ang, rOut), polar(ang + kTau * 0.5f, rIn));
    }

    // ---- rune glyphs ------------------------------------------------------
    // Glyph space: gx in [-0.5, 0.5] along the band, gy in [0, 1] outward.
    void glyphStrokes(int style, int idx, float ac, float cell, float rIn, float rOut) {
        Rng R(seed * 7919u + (uint32_t)idx * 104729u + (uint32_t)style * 15485863u);
        auto map = [&](float gx, float gy) {
            const float a = ac + gx * cell * 0.62f;
            const float r = rIn + (0.13f + 0.74f * gy) * (rOut - rIn);
            return v2(std::cos(a) * r, std::sin(a) * r);
        };
        auto gpath = [&](const std::vector<V2>& g, bool closed) {
            std::vector<V2> p;
            const size_t m = g.size(), edges = closed ? m : m - 1;
            for (size_t e = 0; e < edges; ++e) {
                const V2 a = g[e], b = g[(e + 1) % m];
                for (int i = 0; i < 4; ++i) { const float t = i / 4.0f; p.push_back(map(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t)); }
            }
            if (!closed) p.push_back(map(g[m - 1].x, g[m - 1].y));
            emit(p, closed);
        };
        auto gcirc = [&](float x, float y, float r) {
            std::vector<V2> g;
            for (int i = 0; i < 10; ++i) g.push_back(v2(x + std::cos(kTau * i / 10) * r * 0.8f, y + std::sin(kTau * i / 10) * r));
            gpath(g, true);
        };
        const float X[3] = {-0.45f, 0.0f, 0.45f};
        if (style == 0) {                       // angular runes on a node lattice
            const float r0 = R.f();
            if (r0 < 0.12f) {
                if (R.f() < 0.5f) { std::vector<V2> g = {v2(0, 1), v2(0.45f, 0.5f), v2(0, 0), v2(-0.45f, 0.5f)}; gpath(g, true); }
                else { std::vector<V2> g = {v2(-0.45f, 0), v2(0.45f, 0), v2(0, 1)}; gpath(g, true); }
                if (R.f() < 0.5f) gpath({v2(0, 0), v2(0, 1)}, false);
                return;
            }
            const int sc = R.f() < 0.6f ? 1 : (R.f() < 0.5f ? 0 : 2);
            gpath({v2(X[sc], 0), v2(X[sc], 1)}, false);
            const int nb = 1 + R.i(3);
            for (int b = 0; b < nb; ++b) {
                const float y0 = (float)R.i(4) / 3.0f;
                int oc = R.i(2); if (oc >= sc) ++oc;
                const float y1 = clampf(y0 + (float)(R.i(3) - 1) / 3.0f, 0.0f, 1.0f);
                gpath({v2(X[sc], y0), v2(X[oc], y1)}, false);
            }
            if (R.f() < 0.12f) { int oc = (sc + 1 + R.i(2)) % 3; gpath({v2(X[oc], 0.0f), v2(X[oc], 0.67f)}, false); }
            if (R.f() < 0.15f) gcirc(X[sc] == 0 ? 0.3f : 0.0f, 0.86f, 0.12f);
        } else {                                // flowing arcane script
            V2 c[4];
            for (int i = 0; i < 4; ++i) c[i] = v2(-0.42f + 0.84f * R.f(), (3 - i) / 3.0f * 0.9f + 0.05f + 0.1f * (R.f() - 0.5f));
            if (R.f() < 0.5f) std::swap(c[1].x, c[2].x);
            std::vector<V2> g;
            for (int s = 0; s < 3; ++s) {
                const V2 p0 = c[std::max(0, s - 1)], p1 = c[s], p2 = c[s + 1], p3 = c[std::min(3, s + 2)];
                for (int i = 0; i < 6; ++i) {
                    const float t = i / 6.0f, t2 = t * t, t3 = t2 * t;
                    g.push_back(v2(0.5f * ((2 * p1.x) + (-p0.x + p2.x) * t + (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 + (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3),
                                   0.5f * ((2 * p1.y) + (-p0.y + p2.y) * t + (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 + (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3)));
                }
            }
            g.push_back(c[3]);
            std::vector<V2> p;
            for (const V2& q : g) p.push_back(map(clampf(q.x, -0.5f, 0.5f), clampf(q.y, 0.0f, 1.0f)));
            emit(p, false);
            if (R.f() < 0.5f) {                  // a hook
                const float hx = -0.25f + 0.5f * R.f(), hy = 0.3f + 0.4f * R.f(), a0 = R.f() * kTau;
                std::vector<V2> hk;
                for (int i = 0; i <= 10; ++i) { const float a = a0 + 3.6f * i / 10.0f; hk.push_back(map(clampf(hx + std::cos(a) * 0.2f, -0.5f, 0.5f), clampf(hy + std::sin(a) * 0.22f, 0.0f, 1.0f))); }
                emit(hk, false);
            }
            if (R.f() < 0.3f) { const V2 d = map(-0.3f + 0.6f * R.f(), 0.92f); dot(d.x, d.y, w * 0.9f); }
        }
    }
    void runeBand(float rIn, float rOut, int style, float rot, float density = 1.0f) {
        const float rm = 0.5f * (rIn + rOut), bh = rOut - rIn;
        const int count = std::max(6, (int)std::lround(kTau * rm / (bh * 0.80f) * density * detail));
        const float cell = kTau / count;
        const uint8_t sk = kind; const float sw = w;
        kind = K_GLYPH;
        w = std::min(sw, bh * 0.085f);
        for (int i = 0; i < count; ++i) {
            const float ac = rot + (i + 0.5f) * cell;
            glyph = sh.glyphs++;
            const V2 c = polar(ac, rm); gcx = c.x; gcy = c.y;
            glyphStrokes(style, glyph, ac, cell, rIn, rOut);
        }
        glyph = -1; kind = sk; w = sw;
    }
};

inline void buildDesign(Shape& sh, int design, uint32_t seed, float detail) {
    sh.pts.clear(); sh.st.clear(); sh.glyphs = 0;
    Builder b(sh, seed, detail);
    const float up = -kTau * 0.25f;
    auto rim = [&](float inner) {
        b.set(0, K_RING, W_HEAVY); b.circle(0, 0, 1.0f);
        b.set(0, K_RING, W_FINE);  b.circle(0, 0, inner);
    };
    switch (design) {
    case D_RING_STACK: {
        rim(0.968f);
        b.set(0, K_TICK, W_FINE); b.ticks(0.905f, 0.95f, 72, 0, 6, 0.022f);
        b.set(0, K_RING, W_MAIN); b.circle(0, 0, 0.885f);
        b.set(1, K_ORN, W_FINE);  b.dotRing(0.835f, 36, 0.011f, 0);
        b.set(1, K_RING, W_MAIN); b.circle(0, 0, 0.785f);
        b.set(1, K_RING, W_HAIR); b.circle(0, 0, 0.762f);
        b.set(1, K_TICK, W_FINE); b.ticks(0.685f, 0.74f, 24, 0, 3, 0.0f);
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.60f);
        b.set(2, K_RING, W_FINE); b.circle(0, 0, 0.57f);
        b.set(2, K_ORN, W_FINE);
        for (int i = 0; i < 8; ++i) { const V2 q = polar(up + kTau * i / 8, 0.475f); b.circle(q.x, q.y, 0.05f); b.dot(q.x, q.y, 0.014f); }
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.38f);
        b.set(3, K_GEOM, W_FINE);
        for (int i = 0; i < 12; ++i) { const float a = kTau * i / 12; b.line(polar(a, 0.21f), polar(a, 0.36f)); }
        b.set(3, K_CORE, W_MAIN); b.circle(0, 0, 0.2f);
        b.set(3, K_CORE, W_FINE); b.circle(0, 0, 0.12f);
        b.dot(0, 0, 0.03f);
    } break;
    case D_PENTAGRAM: {
        rim(0.972f);
        b.set(0, K_RING, W_MAIN); b.circle(0, 0, 0.94f); b.circle(0, 0, 0.80f);
        b.set(0, K_GLYPH, W_FINE); b.runeBand(0.805f, 0.935f, 0, 0);
        b.set(1, K_GEOM, W_MAIN); b.star(5, 2, 0.795f, up);
        b.set(1, K_ORN, W_FINE);
        for (int i = 0; i < 5; ++i) { const V2 q = polar(up + kTau * i / 5, 0.795f); b.circle(q.x, q.y, 0.055f); b.dot(q.x, q.y, 0.016f); }
        b.set(2, K_RING, W_FINE); b.circle(0, 0, 0.318f);
        b.set(2, K_GEOM, W_FINE); b.polygon(5, 0.3037f, up + kTau / 10);
        b.set(2, K_RING, W_FINE); b.circle(0, 0, 0.27f); b.circle(0, 0, 0.18f);
        b.set(2, K_GLYPH, W_HAIR); b.runeBand(0.185f, 0.265f, 0, 0.1f, 0.8f);
        b.set(3, K_CORE, W_FINE); b.star(5, 2, 0.15f, -up);
        b.dot(0, 0, 0.022f);
    } break;
    case D_HEXAGRAM: {
        rim(0.975f);
        b.set(0, K_RING, W_MAIN); b.circle(0, 0, 0.95f); b.circle(0, 0, 0.82f);
        b.set(0, K_RING, W_HAIR); b.circle(0, 0, 0.84f);
        b.set(0, K_GLYPH, W_FINE); b.runeBand(0.84f, 0.945f, 1, 0);
        b.set(1, K_GEOM, W_MAIN); b.star(6, 2, 0.81f, up);
        b.set(1, K_GEOM, W_FINE); b.polygon(6, 0.81f, up);
        b.set(1, K_ORN, W_FINE);
        for (int i = 0; i < 6; ++i) { const V2 q = polar(up + kTau * i / 6, 0.81f); b.circle(q.x, q.y, 0.075f); b.circle(q.x, q.y, 0.035f); }
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.4677f);
        b.set(2, K_GEOM, W_FINE); b.polygon(6, 0.4677f, up + kTau / 12);
        b.set(2, K_TICK, W_HAIR); b.ticks(0.36f, 0.40f, 36, 0, 0, 0.0f);
        b.set(2, K_RING, W_FINE); b.circle(0, 0, 0.355f);
        b.set(3, K_CORE, W_FINE); b.star(6, 2, 0.25f, 0);
        b.set(3, K_CORE, W_MAIN); b.circle(0, 0, 0.125f);
        b.dot(0, 0, 0.04f);
    } break;
    case D_OCTAGRAM: {
        rim(0.97f);
        b.set(0, K_TICK, W_FINE); b.ticks(0.905f, 0.955f, 64, 0, 8, 0.018f);
        b.set(0, K_RING, W_MAIN); b.circle(0, 0, 0.90f);
        b.set(1, K_GEOM, W_MAIN); b.star(8, 3, 0.885f, up);
        b.set(1, K_GEOM, W_FINE); b.star(8, 2, 0.885f, up + kTau / 16);
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.50f);
        b.set(2, K_RING, W_FINE); b.circle(0, 0, 0.365f);
        b.set(2, K_GLYPH, W_FINE); b.runeBand(0.37f, 0.495f, 0, 0);
        b.set(3, K_CORE, W_FINE);
        for (int i = 0; i < 4; ++i) { const float a = up + kTau * i / 4; b.line(polar(a, 0.04f), polar(a, 0.33f)); }
        b.set(3, K_CORE, W_MAIN); b.circle(0, 0, 0.15f);
        b.set(3, K_CORE, W_FINE); b.polygon(4, 0.15f, up + kTau / 8);
        b.dot(0, 0, 0.025f);
    } break;
    case D_HEPTAGRAM: {
        rim(0.972f);
        b.set(0, K_RING, W_MAIN); b.circle(0, 0, 0.95f); b.circle(0, 0, 0.84f);
        b.set(0, K_GLYPH, W_FINE); b.runeBand(0.845f, 0.945f, 0, 0);
        b.set(1, K_GEOM, W_MAIN); b.star(7, 3, 0.83f, up);
        b.set(1, K_ORN, W_FINE);
        for (int i = 0; i < 7; ++i) { const V2 q = polar(up + kTau * i / 7, 0.83f); b.dot(q.x, q.y, 0.022f); }
        b.set(2, K_GEOM, W_FINE); b.star(7, 2, 0.70f, up);
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.36f);
        b.set(2, K_RING, W_HAIR); b.circle(0, 0, 0.33f);
        b.set(3, K_CORE, W_MAIN); b.vesica(v2(-0.24f, 0), v2(0.24f, 0), 0.42f);
        b.set(3, K_CORE, W_FINE); b.circle(0, 0, 0.075f);
        b.dot(0, 0, 0.035f);
    } break;
    case D_RUNE_BANDS: {
        b.set(0, K_RING, W_HEAVY); b.circle(0, 0, 1.0f);
        b.set(0, K_RING, W_FINE);  b.circle(0, 0, 0.975f);
        b.set(0, K_RING, W_MAIN);  b.circle(0, 0, 0.86f);
        b.set(0, K_GLYPH, W_FINE); b.runeBand(0.865f, 0.97f, 1, 0);
        b.set(1, K_RING, W_MAIN);  b.circle(0, 0, 0.83f);
        b.set(1, K_RING, W_FINE);  b.circle(0, 0, 0.695f);
        b.set(1, K_GLYPH, W_FINE); b.runeBand(0.70f, 0.825f, 0, 0.05f);
        b.set(2, K_RING, W_MAIN);  b.circle(0, 0, 0.66f);
        b.set(2, K_RING, W_FINE);  b.circle(0, 0, 0.52f);
        b.set(2, K_GLYPH, W_FINE); b.runeBand(0.525f, 0.655f, 1, 0.1f, 0.9f);
        b.set(3, K_CORE, W_FINE);  b.star(6, 2, 0.46f, up);
        b.set(3, K_CORE, W_MAIN);  b.circle(0, 0, 0.22f);
        b.set(3, K_CORE, W_FINE);  b.polygon(3, 0.21f, up);
        b.dot(0, 0, 0.03f);
    } break;
    case D_CLOCKWORK: {
        b.set(0, K_RING, W_MAIN); b.gear(0, 0, 0.92f, 48, 0.065f, 0);
        b.set(0, K_RING, W_FINE); b.circle(0, 0, 0.86f);
        b.set(0, K_TICK, W_FINE); b.ticks(0.79f, 0.84f, 60, 0, 5, 0.025f);
        b.set(0, K_RING, W_MAIN); b.circle(0, 0, 0.775f);
        b.set(1, K_GEOM, W_FINE);
        for (int i = 0; i < 3; ++i) {
            const V2 c = polar(up + kTau * i / 3, 0.495f);
            b.gear(c.x, c.y, 0.18f, 14, 0.04f, 0.1f * i);
            b.circle(c.x, c.y, 0.065f);
            for (int s = 0; s < 4; ++s) { const float a = kTau * s / 4 + 0.3f * i; b.line(v2(c.x + std::cos(a) * 0.065f, c.y + std::sin(a) * 0.065f), v2(c.x + std::cos(a) * 0.17f, c.y + std::sin(a) * 0.17f)); }
            b.dot(c.x, c.y, 0.02f);
        }
        b.set(2, K_GEOM, W_MAIN); b.gear(0, 0, 0.24f, 16, 0.045f, 0);
        b.set(2, K_RING, W_FINE); b.circle(0, 0, 0.16f);
        b.set(3, K_CORE, W_FINE);
        for (int i = 0; i < 6; ++i) { const float a = kTau * i / 6; b.line(polar(a, 0.03f), polar(a, 0.15f)); }
        b.set(3, K_CORE, W_MAIN); b.circle(0, 0, 0.085f);
        b.dot(0, 0, 0.03f);
    } break;
    case D_COMPASS: {
        b.set(0, K_RING, W_HEAVY); b.circle(0, 0, 1.0f);
        b.set(0, K_RING, W_MAIN);  b.circle(0, 0, 0.935f);
        b.set(0, K_TICK, W_FINE);  b.ticks(0.94f, 0.99f, 64, 0, 4, 0.0f);
        b.set(0, K_ORN, W_FINE);
        for (int i = 0; i < 4; ++i) { const V2 q = polar(up + kTau * i / 4, 0.935f); b.circle(q.x, q.y, 0.04f); b.dot(q.x, q.y, 0.014f); }
        b.set(1, K_GEOM, W_MAIN);
        for (int i = 0; i < 4; ++i) b.kite(up + kTau * i / 4, 0.90f, 0.0f, 0.16f, kTau / 8);
        b.set(1, K_GEOM, W_FINE);
        for (int i = 0; i < 4; ++i) b.kite(up + kTau / 8 + kTau * i / 4, 0.62f, 0.0f, 0.12f, kTau / 8);
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.45f);
        b.set(2, K_RING, W_FINE); b.circle(0, 0, 0.425f);
        b.set(2, K_GEOM, W_HAIR);
        for (int i = 0; i < 16; ++i) { const float a = up + kTau / 32 + kTau * i / 16; b.line(polar(a, 0.45f), polar(a, 0.80f)); }
        b.set(3, K_CORE, W_MAIN); b.circle(0, 0, 0.10f);
        b.set(3, K_CORE, W_FINE);
        for (int i = 0; i < 4; ++i) { const float a = kTau / 8 + kTau * i / 4; b.line(polar(a, 0.10f), polar(a, 0.2f)); }
        b.dot(0, 0, 0.03f);
    } break;
    case D_ORNATE_SEAL: {
        rim(0.972f);
        b.set(0, K_RING, W_MAIN); b.circle(0, 0, 0.845f);
        b.set(0, K_RING, W_HAIR); b.circle(0, 0, 0.862f);
        b.set(0, K_GLYPH, W_FINE); b.runeBand(0.862f, 0.962f, 1, 0);
        b.set(0, K_ORN, W_FINE);
        for (int i = 0; i < 8; ++i) { const V2 q = polar(up + kTau / 16 + kTau * i / 8, 0.845f); b.circle(q.x, q.y, 0.032f); b.dot(q.x, q.y, 0.011f); }
        // four-point concave star: points N/E/S/W joined by inward arcs
        b.set(1, K_GEOM, W_MAIN);
        for (int i = 0; i < 4; ++i) {
            const V2 A = polar(up + kTau * i / 4, 0.83f), B = polar(up + kTau * (i + 1) / 4, 0.83f);
            b.arcBetween(A, B, 0.30f);              // left of A->B = toward the centre
        }
        b.set(1, K_GEOM, W_FINE); b.polygon(4, 0.83f, up);
        b.set(1, K_ORN, W_FINE);
        for (int i = 0; i < 4; ++i) {
            const float a = up + kTau / 8 + kTau * i / 4;
            b.vesica(polar(a, 0.33f), polar(a, 0.80f), 0.20f);
            b.line(polar(a, 0.38f), polar(a, 0.75f));
            const V2 tip = polar(a, 0.80f);
            b.curl(polar(a - 0.09f, 0.78f), 0.05f, a + kTau * 0.5f, 1.2f, 1.0f);
            b.curl(polar(a + 0.09f, 0.78f), 0.05f, a + kTau * 0.5f, 1.2f, -1.0f);
            b.dot(tip.x, tip.y, 0.012f);
        }
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.30f);
        b.set(2, K_RING, W_FINE); b.circle(0, 0, 0.27f);
        b.set(2, K_GLYPH, W_HAIR); b.runeBand(0.20f, 0.265f, 0, 0.2f, 0.9f);
        b.set(2, K_RING, W_HAIR); b.circle(0, 0, 0.195f);
        b.set(3, K_CORE, W_FINE);
        for (int i = 0; i < 4; ++i) {
            const V2 A = polar(kTau * i / 4 + kTau / 8, 0.18f), B = polar(kTau * (i + 1) / 4 + kTau / 8, 0.18f);
            b.arcBetween(A, B, 0.07f);
        }
        b.set(3, K_CORE, W_MAIN); b.circle(0, 0, 0.06f);
        b.dot(0, 0, 0.022f);
    } break;
    case D_ORNATE_BLOOM: {
        rim(0.975f);
        b.set(0, K_RING, W_MAIN); b.circle(0, 0, 0.925f);
        b.set(0, K_ORN, W_FINE);  b.scallops(0.925f, 36, 0.024f, 0);
        b.set(0, K_RING, W_HAIR); b.circle(0, 0, 0.885f);
        b.set(1, K_ORN, W_MAIN);
        for (int i = 0; i < 6; ++i) { const float a = up + kTau * i / 6; b.vesica(v2(0, 0), polar(a, 0.86f), 0.19f); }
        b.set(1, K_ORN, W_HAIR);
        for (int i = 0; i < 6; ++i) { const float a = up + kTau * i / 6; b.line(polar(a, 0.12f), polar(a, 0.74f)); }
        b.set(1, K_ORN, W_FINE);
        for (int i = 0; i < 6; ++i) {
            const float a = up + kTau / 12 + kTau * i / 6;
            b.crescent(polar(a - 0.22f, 0.72f), polar(a + 0.22f, 0.72f), -1.0f);
            const V2 tip = polar(a - kTau / 12, 0.86f);
            b.curl(polar(a - kTau / 12 - 0.07f, 0.84f), 0.04f, a, 1.1f, 1.0f);
            b.curl(polar(a - kTau / 12 + 0.07f, 0.84f), 0.04f, a + kTau * 0.5f, 1.1f, -1.0f);
            b.dot(tip.x, tip.y, 0.014f);
        }
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.30f);
        b.set(2, K_ORN, W_FINE);
        for (int i = 0; i < 12; ++i) { const float a = up + kTau / 24 + kTau * i / 12; b.vesica(polar(a, 0.31f), polar(a, 0.50f), 0.22f); }
        b.set(3, K_CORE, W_FINE);
        for (int i = 0; i < 6; ++i) { const float a = up + kTau / 12 + kTau * i / 6; b.vesica(v2(0, 0), polar(a, 0.21f), 0.24f); }
        b.set(3, K_CORE, W_MAIN); b.circle(0, 0, 0.06f);
        b.dot(0, 0, 0.022f);
    } break;
    case D_SIGIL_LATTICE: default: {
        rim(0.968f);
        b.set(0, K_ORN, W_FINE);
        for (int i = 0; i < 12; ++i) { const V2 q = polar(up + kTau * i / 12, 0.92f); b.circle(q.x, q.y, 0.04f); }
        b.set(0, K_RING, W_FINE); b.circle(0, 0, 0.875f);
        std::vector<V2> nodes(1, v2(0, 0));
        for (int i = 0; i < 6; ++i) nodes.push_back(polar(up + kTau * i / 6, 0.29f));
        for (int i = 0; i < 6; ++i) nodes.push_back(polar(up + kTau * i / 6, 0.58f));
        b.set(1, K_GEOM, W_HAIR);
        for (size_t i = 0; i < nodes.size(); ++i)
            for (size_t j = i + 1; j < nodes.size(); ++j) b.line(nodes[i], nodes[j]);
        b.set(2, K_ORN, W_FINE);
        for (size_t i = 0; i < nodes.size(); ++i) b.circle(nodes[i].x, nodes[i].y, 0.145f);
        b.set(2, K_RING, W_MAIN); b.circle(0, 0, 0.725f);
        b.set(2, K_GLYPH, W_FINE); b.runeBand(0.73f, 0.865f, 0, 0.05f, 0.85f);
        b.set(3, K_CORE, W_MAIN); b.star(6, 2, 0.145f, up);
        b.dot(0, 0, 0.03f);
    } break;
    }
    // drawing order: by kind, in the order strokes were pushed
    static const float lo[K_NKIND] = {0.00f, 0.18f, 0.36f, 0.42f, 0.50f, 0.30f, 0.0f};
    static const float hi[K_NKIND] = {0.30f, 0.60f, 0.78f, 0.80f, 0.96f, 0.70f, 0.0f};
    int cnt[K_NKIND] = {0}, seen[K_NKIND] = {0};
    for (const Stroke& s : sh.st) cnt[s.kind]++;
    for (Stroke& s : sh.st) {
        if (s.kind == K_GLYPH && sh.glyphs > 0) {
            s.order = lo[K_GLYPH] + (hi[K_GLYPH] - lo[K_GLYPH]) * (float)s.glyph / (float)std::max(1, sh.glyphs - 1);
        } else {
            const int n = std::max(1, cnt[s.kind] - 1);
            s.order = lo[s.kind] + (hi[s.kind] - lo[s.kind]) * (float)seen[s.kind] / (float)n;
        }
        seen[s.kind]++;
    }
}

// =====================================================================
//  Activations
// =====================================================================
inline float easeOut(float x) { x = saturate(x); return 1.0f - (1.0f - x) * (1.0f - x); }
inline float easeOutBack(float x) { x = saturate(x); const float c = 1.9f; return 1.0f + (c + 1.0f) * std::pow(x - 1.0f, 3.0f) + c * std::pow(x - 1.0f, 2.0f); }

struct ActState {
    int reveal = 0;                 // 0 all shown, 1 sequential draw, 2 type-in
    float q = 1.0f;                 // draw timeline 0..1
    float glyphP = 1.0f;            // type-in: progress through the glyph window
    float penHot = 0.0f;
    float lift[4] = {0, 0, 0, 0};   // radius units along the lift axis
    float scale[4] = {1, 1, 1, 1};
    float extra[4] = {0, 0, 0, 0};  // radians
    float blur[4] = {0, 0, 0, 0};   // radians of angular motion blur
    float flash = 0.0f;             // whole-disc hot fill
    float spark = 0.0f;             // centre spark (anticipation)
    float exposure = 1.0f;
    float glowBoost = 0.0f;
    float shockR = 0.0f, shockAmt = 0.0f;
    float crack = 0.0f, shatter = 0.0f;      // shatter
    float holeR = 0.0f, pcrack = 0.0f, pcrackAmt = 0.0f;   // pierce
    float presence = 1.0f;          // how much of the circle is "alive" (embers)
    float fill = 1.0f;              // disc wash
    float master = 1.0f;
    // energy events, in seconds since the event (-1 = none)
    float burstSec = -1.0f; int burstKind = 0;   // 1 radial ring burst, 2 pierce cone
    float extent = 1.32f;           // texture half-size in radius units
};

inline ActState activation(const Params& P, float p) {
    ActState A;
    p = saturate(p);
    const float sec = std::max(0.2f, P.actSec);
    switch (P.act) {
    case A_DRAW_ON: {
        A.reveal = 1; A.q = p / 0.80f; A.penHot = 1.0f;
        const float s = std::exp(-((p - 0.86f) / 0.07f) * ((p - 0.86f) / 0.07f));
        A.glowBoost = 0.9f * s; A.exposure = 1.0f + 0.7f * s;
        A.presence = smoothstepf(0.55f, 0.95f, p);
        A.fill = smoothstepf(0.5f, 0.95f, p);
        A.burstSec = p >= 0.80f ? (p - 0.80f) * sec : -1.0f; A.burstKind = 3;   // a small lift-off of sparks on completion
    } break;
    case A_TYPE_IN: {
        A.reveal = 2; A.q = p / 0.30f; A.glyphP = (p - 0.28f) / 0.58f; A.penHot = 0.8f;
        const float s = std::exp(-((p - 0.92f) / 0.05f) * ((p - 0.92f) / 0.05f));
        A.glowBoost = 1.0f * s; A.exposure = 1.0f + 0.8f * s;
        A.presence = smoothstepf(0.45f, 0.9f, p);
        A.fill = smoothstepf(0.15f, 0.6f, p);
    } break;
    case A_SPIN_UP: {
        A.master = smoothstepf(0.0f, 0.28f, p);
        const float sgn[4] = {1.0f, -1.0f, 1.3f, -0.7f};
        const float k = 10.0f;
        for (int i = 0; i < 4; ++i) {
            A.extra[i] = sgn[i] * k * std::pow(1.0f - p, 2.6f);
            const float dthdp = std::fabs(sgn[i]) * k * 2.6f * std::pow(1.0f - p, 1.6f);
            A.blur[i] = std::min(2.5f, dthdp * (P.frameSec / sec) * 0.5f);
            A.scale[i] = 0.55f + 0.45f * easeOutBack(p);
        }
        A.exposure = 1.0f + 1.4f * (1.0f - p) * (1.0f - p);
        A.presence = A.master; A.fill = A.master;
    } break;
    case A_FLASH: {
        const float ps = 0.12f;
        const gfx::Beat B = gfx::gfxBeat(p, ps);
        if (p < ps) {
            A.reveal = 1; A.q = 0.0f;
            A.spark = B.anticipate;
            A.presence = 0.0f; A.fill = 0.0f;
        } else {
            const float dt = (p - ps) * sec;
            // one white frame, then the circle is there, overexposed, settling
            A.flash = 0.85f * std::exp(-dt / 0.035f);
            A.exposure = 1.0f + 1.8f * std::exp(-dt / 0.10f);
            A.glowBoost = 1.2f * std::exp(-dt / 0.22f);
            A.shockR = 0.12f + 1.12f * easeOut(dt / 0.45f);
            A.shockAmt = 1.0f - saturate(dt / 0.45f);
            const float wob = 0.10f * std::exp(-dt / 0.12f) * std::cos(dt * 38.0f);
            for (int i = 0; i < 4; ++i) A.scale[i] = 1.0f + wob * (1.0f + 0.3f * i);
            A.burstSec = dt; A.burstKind = 1;
        }
    } break;
    case A_STACK: {
        A.reveal = 1; A.q = p / 0.40f; A.penHot = 0.7f;
        const float e = easeOutBack((p - 0.36f) / 0.46f);
        for (int i = 0; i < 4; ++i) A.lift[i] = (float)i * 0.26f * P.stack * e;
        A.glowBoost = 0.5f * std::sin(saturate((p - 0.36f) / 0.46f) * 3.14159f);
        A.presence = smoothstepf(0.3f, 0.6f, p);
        A.fill = smoothstepf(0.25f, 0.45f, p);
    } break;
    case A_SHATTER: {
        A.crack = saturate(p / 0.16f);
        A.shatter = saturate((p - 0.16f) / 0.84f);
        A.master = 1.0f - smoothstepf(0.72f, 1.0f, p);
        A.exposure = 1.0f + 0.6f * A.crack * (1.0f - smoothstepf(0.0f, 0.4f, A.shatter));
        A.glowBoost = 0.5f * A.crack * (1.0f - A.shatter);
        A.fill = 1.0f - A.crack;
        A.presence = 1.0f - A.shatter;
        A.extent = 2.3f;
        A.burstSec = p >= 0.16f ? (p - 0.16f) * sec : -1.0f; A.burstKind = 1;
    } break;
    case A_PIERCE: default: {
        const float ps = 0.16f;
        const gfx::Beat B = gfx::gfxBeat(p, ps);
        for (int i = 1; i < 4; ++i) {
            A.scale[i] = 1.0f - 0.05f * B.anticipate * (p < ps ? 1.0f : 0.0f);
            A.extra[i] = (i & 1 ? -1.0f : 1.0f) * 0.9f * B.anticipate * B.anticipate;
        }
        A.exposure = 1.0f + 0.7f * B.anticipate;
        A.glowBoost = 0.6f * B.anticipate;
        if (p >= ps) {
            const float dt = (p - ps) * sec;
            const float punch = saturate(dt / 0.035f) * std::exp(-dt / 0.22f);
            for (int i = 1; i < 4; ++i) A.lift[i] = -(0.10f + 0.10f * i) * punch;   // pushed along the thrust
            A.holeR = 0.11f * smoothstepf(0.0f, 0.05f, dt);
            A.pcrack = 0.66f * easeOut(dt / 0.14f);
            A.pcrackAmt = 1.0f - smoothstepf(0.35f, 1.0f, dt);
            A.shockR = 0.14f + 1.10f * easeOut(dt / 0.40f);
            A.shockAmt = 1.0f - saturate(dt / 0.40f);
            A.spark = 1.6f * std::exp(-dt / 0.06f);         // the hit point at the centre
            A.flash = 0.25f * std::exp(-dt / 0.03f);
            A.exposure = 1.0f + 0.9f * std::exp(-dt / 0.08f);
            A.glowBoost = 1.0f * std::exp(-dt / 0.3f);
            A.burstSec = dt; A.burstKind = 2;
        }
    } break;
    }
    return A;
}

// =====================================================================
//  Layer textures
// =====================================================================
struct LayerTex {
    int S = 0, levels = 0;
    float E = 1.32f;
    std::vector<float> lv[12];      // C (stroke), O (ink outline), H (hot), K (inner core) interleaved
    int sz[12] = {0};
    std::vector<float> glow; int gS = 0;
};

template <class F>
inline void parallelRows(int n, F fn) {
    if (n <= 0) return;
    int nt = (int)std::thread::hardware_concurrency();
    nt = std::max(1, std::min(nt, 16));
    if (n < 64 || nt == 1) { fn(0, n); return; }
    nt = std::min(nt, n / 16);
    std::vector<std::thread> th;
    const int chunk = (n + nt - 1) / nt;
    for (int i = 1; i < nt; ++i) {
        const int a = i * chunk, b = std::min(n, a + chunk);
        if (a < b) th.emplace_back([=]() { fn(a, b); });
    }
    fn(0, std::min(n, chunk));
    for (auto& t : th) t.join();
}

struct Seg {
    float ax, ay, bx, by;
    float hw, ho, hk;               // stroke / outline / inner-core half widths, texels
    float s0, s1, head;             // arc length (radius units)
    float hot, pen;
    bool hotOnly;
};
struct Spot { float x, y, sig, amp; };

inline float segDist(float px, float py, float ax, float ay, float bx, float by, float& t) {
    const float ex = bx - ax, ey = by - ay, l2 = ex * ex + ey * ey;
    t = l2 > 1e-9f ? clampf(((px - ax) * ex + (py - ay) * ey) / l2, 0.0f, 1.0f) : 0.0f;
    const float dx = px - ax - ex * t, dy = py - ay - ey * t;
    return std::sqrt(dx * dx + dy * dy);
}

inline void rasterLayer(LayerTex& T, const std::vector<Seg>& segs, const std::vector<Spot>& spots) {
    const int S = T.S;
    std::vector<float>& L = T.lv[0];
    L.assign((size_t)S * S * 4, 0.0f);
    parallelRows(S, [&](int y0, int y1) {
        for (const Seg& s : segs) {
            const float r = s.ho + 1.5f;
            int bx0 = (int)std::floor(std::min(s.ax, s.bx) - r), bx1 = (int)std::ceil(std::max(s.ax, s.bx) + r);
            int by0 = (int)std::floor(std::min(s.ay, s.by) - r), by1 = (int)std::ceil(std::max(s.ay, s.by) + r);
            bx0 = std::max(bx0, 0); bx1 = std::min(bx1, S - 1);
            by0 = std::max(by0, y0); by1 = std::min(by1, y1 - 1);
            for (int y = by0; y <= by1; ++y) {
                float* row = &L[(size_t)y * S * 4];
                for (int x = bx0; x <= bx1; ++x) {
                    float t;
                    const float d = segDist(x + 0.5f, y + 0.5f, s.ax, s.ay, s.bx, s.by, t);
                    if (d > s.ho + 0.5f) continue;
                    const float cc = saturate(s.hw - d + 0.5f);
                    float* px = row + x * 4;
                    if (!s.hotOnly) {
                        if (cc > px[0]) px[0] = cc;
                        const float co = saturate(s.ho - d + 0.5f);
                        if (co > px[1]) px[1] = co;
                        const float ck = saturate(s.hk - d + 0.5f);
                        if (ck > px[3]) px[3] = ck;
                    }
                    float hv = cc * s.hot;
                    if (s.pen > 0.0f) {
                        const float sa = s.s0 + (s.s1 - s.s0) * t, k = (s.head - sa) / 0.07f;
                        hv = std::max(hv, cc * s.pen * std::exp(-k * k));
                    }
                    if (hv > px[2]) px[2] = hv;
                }
            }
        }
        for (const Spot& sp : spots) {
            const float r = sp.sig * 3.0f;
            const int bx0 = std::max(0, (int)(sp.x - r)), bx1 = std::min(S - 1, (int)(sp.x + r) + 1);
            const int by0 = std::max(y0, (int)(sp.y - r)), by1 = std::min(y1 - 1, (int)(sp.y + r) + 1);
            const float inv = 1.0f / (2.0f * sp.sig * sp.sig);
            for (int y = by0; y <= by1; ++y) for (int x = bx0; x <= bx1; ++x) {
                const float dx = x + 0.5f - sp.x, dy = y + 0.5f - sp.y;
                const float v = sp.amp * std::exp(-(dx * dx + dy * dy) * inv);
                float* px = &L[((size_t)y * S + x) * 4];
                if (v > px[2]) px[2] = v;
            }
        }
    });
}

inline void buildMips(LayerTex& T) {
    T.sz[0] = T.S; T.levels = 1;
    while (T.levels < 12 && T.sz[T.levels - 1] > 4) {
        const int ps = T.sz[T.levels - 1], ns = (ps + 1) / 2;
        const std::vector<float>& P = T.lv[T.levels - 1];
        std::vector<float>& N = T.lv[T.levels];
        N.assign((size_t)ns * ns * 4, 0.0f);
        for (int y = 0; y < ns; ++y) for (int x = 0; x < ns; ++x) {
            const int x0 = 2 * x, y0 = 2 * y, x1 = std::min(x0 + 1, ps - 1), y1 = std::min(y0 + 1, ps - 1);
            for (int c = 0; c < 4; ++c)
                N[((size_t)y * ns + x) * 4 + c] = 0.25f * (P[((size_t)y0 * ps + x0) * 4 + c] + P[((size_t)y0 * ps + x1) * 4 + c] +
                                                           P[((size_t)y1 * ps + x0) * 4 + c] + P[((size_t)y1 * ps + x1) * 4 + c]);
        }
        T.sz[T.levels] = ns; T.levels++;
    }
}

inline void buildGlow(LayerTex& T) {
    // in-plane glow at half resolution, from the core + hot channels of mip 1
    const int lvl = T.levels > 1 ? 1 : 0;
    const int gS = T.sz[lvl];
    T.gS = gS;
    const std::vector<float>& M = T.lv[lvl];
    std::vector<float> a((size_t)gS * gS), b;
    for (size_t i = 0; i < a.size(); ++i) a[i] = M[i * 4 + 0] + 1.6f * M[i * 4 + 2];
    b = a;
    const float tpr = (float)gS / (2.0f * T.E);     // texels per radius
    photo::boxBlur(a, gS, gS, 1, std::max(1, (int)(0.022f * tpr + 0.5f)));
    photo::boxBlur(b, gS, gS, 1, std::max(2, (int)(0.075f * tpr + 0.5f)));
    T.glow.resize(a.size());
    for (size_t i = 0; i < a.size(); ++i) T.glow[i] = 0.60f * a[i] + 0.55f * b[i];
}

inline void bilin3(const LayerTex& T, int l, float fx, float fy, float out[4]) {
    const int s = T.sz[l];
    if (fx < -1.0f || fy < -1.0f || fx > (float)s || fy > (float)s) return;
    const int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
    const float u = fx - x0, v = fy - y0;
    const std::vector<float>& L = T.lv[l];
    auto at = [&](int x, int y, int c) -> float {
        if (x < 0 || y < 0 || x >= s || y >= s) return 0.0f;
        return L[((size_t)y * s + x) * 4 + c];
    };
    for (int c = 0; c < 4; ++c)
        out[c] += (at(x0, y0, c) * (1 - u) + at(x0 + 1, y0, c) * u) * (1 - v) + (at(x0, y0 + 1, c) * (1 - u) + at(x0 + 1, y0 + 1, c) * u) * v;
}
inline float bilinGlow(const LayerTex& T, float fx, float fy) {
    const int s = T.gS;
    if (fx < -1.0f || fy < -1.0f || fx > (float)s || fy > (float)s) return 0.0f;
    const int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
    const float u = fx - x0, v = fy - y0;
    auto at = [&](int x, int y) -> float {
        if (x < 0 || y < 0 || x >= s || y >= s) return 0.0f;
        return T.glow[(size_t)y * s + x];
    };
    return (at(x0, y0) * (1 - u) + at(x0 + 1, y0) * u) * (1 - v) + (at(x0, y0 + 1) * (1 - u) + at(x0 + 1, y0 + 1) * u) * v;
}

// Anisotropic, trilinear read. (u,v) and the two footprint vectors are in
// level-0 texel units.
inline void sampleAniso(const LayerTex& T, float u, float v, float jxu, float jxv, float jyu, float jyv, float out[4]) {
    const float lx = std::sqrt(jxu * jxu + jxv * jxv), ly = std::sqrt(jyu * jyu + jyv * jyv);
    const float major = std::max(lx, ly), minor = std::max(1e-3f, std::min(lx, ly));
    float acc[4] = {0, 0, 0, 0};
    if (major <= 1.0f) {
        bilin3(T, 0, u - 0.5f, v - 0.5f, acc);
    } else {
        const int n = std::min(8, std::max(1, (int)std::ceil(major / std::max(minor, 1.0f))));
        const float lod = std::log2(std::max(1.0f, major / (float)n));
        const int l0 = std::min((int)lod, T.levels - 1), l1 = std::min(l0 + 1, T.levels - 1);
        const float f = (l0 == l1) ? 0.0f : saturate(lod - (float)l0);
        const float mu = lx >= ly ? jxu : jyu, mv = lx >= ly ? jxv : jyv;
        for (int j = 0; j < n; ++j) {
            const float o = ((float)j + 0.5f) / (float)n - 0.5f;
            const float su = u + mu * o, sv = v + mv * o;
            float a[4] = {0, 0, 0, 0}, b[4] = {0, 0, 0, 0};
            const float k0 = 1.0f / (float)(1 << l0), k1 = 1.0f / (float)(1 << l1);
            bilin3(T, l0, su * k0 - 0.5f, sv * k0 - 0.5f, a);
            if (f > 0.0f) bilin3(T, l1, su * k1 - 0.5f, sv * k1 - 0.5f, b);
            for (int c = 0; c < 4; ++c) acc[c] += a[c] * (1.0f - f) + b[c] * f;
        }
        for (int c = 0; c < 4; ++c) acc[c] /= (float)n;
    }
    for (int c = 0; c < 4; ++c) out[c] += acc[c];
}

// =====================================================================
//  Scratch (thread-local, reused between frames)
// =====================================================================
struct Scratch {
    Shape shape; int sDesign = -1; uint32_t sSeed = 0; float sDetail = -1;
    LayerTex tex[4];
    std::vector<float> scr;         // per pixel: C, O, H, G
    std::vector<float> energy;      // rgb
    std::vector<float> eA, eInk;    // Cel: energy body coverage (over), energy ink outline
    std::vector<float> lines;       // rgb emission (Real) / unused
    std::vector<int> cellId;
};
inline Scratch& scratch() { static thread_local Scratch s; return s; }

// =====================================================================
//  Energy: embers, sparks, burst ball
// =====================================================================
struct Film3 {
    int w = 0, h = 0; std::vector<float>* d = nullptr;
    void add(int x, int y, float r, float g, float b) {
        float* p = &(*d)[((size_t)y * w + x) * 3]; p[0] += r; p[1] += g; p[2] += b;
    }
};

inline void splatStreak(Film3& F, float x0, float y0, float x1, float y1, float rad, float r, float g, float b, float headBias) {
    rad = std::max(0.5f, rad);
    const float L = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
    const float spread = std::min(1.0f, std::sqrt(2.6f * rad / std::max(L, 2.6f * rad)));
    const float R = rad * 2.6f;
    const int bx0 = std::max(0, (int)std::floor(std::min(x0, x1) - R)), bx1 = std::min(F.w - 1, (int)std::ceil(std::max(x0, x1) + R));
    const int by0 = std::max(0, (int)std::floor(std::min(y0, y1) - R)), by1 = std::min(F.h - 1, (int)std::ceil(std::max(y0, y1) + R));
    const float inv = 1.0f / (rad * rad);
    for (int y = by0; y <= by1; ++y) for (int x = bx0; x <= bx1; ++x) {
        float t;
        const float d = segDist(x + 0.5f, y + 0.5f, x0, y0, x1, y1, t);
        if (d > R) continue;
        const float k = std::exp(-d * d * inv) * spread * (1.0f - headBias + headBias * t);
        F.add(x, y, r * k, g * k, b * k);
    }
}

// =====================================================================
//  Render
// =====================================================================
inline float lumf(float r, float g, float b) { return 0.30f * r + 0.59f * g + 0.11f * b; }

inline void render(const Img& src, const Img& dst, const Params& Pin, const CamAE& cam) {
    const int W = std::min(src.w, dst.w), H = std::min(src.h, dst.h);
    if (W <= 0 || H <= 0) return;
    Params P = Pin;
    if (P.palette != P_CUSTOM) applyPalette(P);
    const bool cel = P.look == L_CEL;
    Scratch& X = scratch();

    // ---- time: held drawings in Cel --------------------------------------
    float t = P.t;
    int drawing = 0;
    const bool hold = cel && P.holdFps > 0.5f;
    if (hold) { drawing = (int)std::floor(P.t * P.holdFps + 1e-3f); t = (float)drawing / P.holdFps; }
    else drawing = (int)std::floor(P.t * 24.0f + 1e-3f);
    float p;
    if (P.autoTiming) p = (t - P.autoStart) / std::max(0.05f, P.actSec);
    else {
        p = P.progress;
        if (hold) { const float step = 1.0f / std::max(1.0f, P.holdFps * P.actSec); p = std::floor(p / step + 1e-3f) * step; }
    }
    p = saturate(p);
    const ActState A = activation(P, p);
    const float R = std::max(2.0f, P.radius);

    // ---- shape ------------------------------------------------------------
    if (X.sDesign != P.design || X.sSeed != P.seed || std::fabs(X.sDetail - P.detail) > 1e-4f) {
        buildDesign(X.shape, P.design, P.seed, P.detail);
        X.sDesign = P.design; X.sSeed = P.seed; X.sDetail = P.detail;
    }
    const Shape& sh = X.shape;

    // ---- basis and layer planes ------------------------------------------
    seal::SealParams SP; SP.yawDeg = P.yaw; SP.pitchDeg = P.pitch; SP.rollDeg = P.roll;
    float ux[3], vy[3], nz[3];
    seal::sealBasis(SP, ux, vy, nz);
    // lift axis: "up off the disc" = toward the default camera (-nz)
    const float liftDir[3] = {-nz[0], -nz[1], -nz[2]};
    const float burstSign = P.burstToCamera ? 1.0f : -1.0f;
    const float burstDir[3] = {liftDir[0] * burstSign, liftDir[1] * burstSign, liftDir[2] * burstSign};
    const float C0[3] = {P.cx, P.cy, P.cz};

    float theta[4];
    {
        const float w0 = P.spin * 0.0174532925f;
        const float rate[4] = {w0, -w0 * 0.8f * P.counter, w0 * 1.35f * P.counter, -w0 * 0.5f * P.counter};
        for (int k = 0; k < 4; ++k) theta[k] = rate[k] * t + A.extra[k];
    }
    float centre[4][3];
    for (int k = 0; k < 4; ++k) {
        // Sword Pierce pushes the layers along the thrust, everything else lifts
        const float* dir = (P.act == A_PIERCE) ? burstDir : liftDir;
        const float L = A.lift[k] * R * (P.act == A_PIERCE ? -1.0f : 1.0f);
        for (int c = 0; c < 3; ++c) centre[k][c] = C0[c] + dir[c] * L;
    }

    // ---- texture resolution from the projected footprint ------------------
    const float E = A.extent;
    float minDepth = 1e9f; bool behind = false;
    float bb[4] = {1e9f, 1e9f, -1e9f, -1e9f};
    for (int k = 0; k < 4; ++k) {
        for (int i = 0; i < 48; ++i) {
            const float a = kTau * i / 48.0f;
            const float lx = std::cos(a) * E * R * A.scale[k], ly = std::sin(a) * E * R * A.scale[k];
            const float wx = centre[k][0] + ux[0] * lx + vy[0] * ly;
            const float wy = centre[k][1] + ux[1] * lx + vy[1] * ly;
            const float wz = centre[k][2] + ux[2] * lx + vy[2] * ly;
            float sx, sy, d;
            if (!cam.project(wx, wy, wz, sx, sy, d)) { behind = true; continue; }
            minDepth = std::min(minDepth, d);
            bb[0] = std::min(bb[0], sx); bb[1] = std::min(bb[1], sy); bb[2] = std::max(bb[2], sx); bb[3] = std::max(bb[3], sy);
        }
    }
    if (behind || minDepth > 1e8f) minDepth = std::max(1.0f, cam.dist * 0.25f);
    const float pxPerR = R * cam.dist / minDepth;
    const int S = std::max(96, std::min(2048, (int)std::ceil(pxPerR * 2.0f * E * 1.05f)));
    const float tpr = (float)S / (2.0f * E);       // texels per radius unit
    int x0 = 0, y0 = 0, x1 = W, y1 = H;
    if (!behind) {
        x0 = std::max(0, (int)std::floor(bb[0]) - 2); y0 = std::max(0, (int)std::floor(bb[1]) - 2);
        x1 = std::min(W, (int)std::ceil(bb[2]) + 3); y1 = std::min(H, (int)std::ceil(bb[3]) + 3);
    }

    // ---- strokes -> segments, per layer ------------------------------------
    const float boilAmp = cel ? P.boil * 0.0042f : 0.0f;
    const uint32_t bseed = P.seed * 131u + (uint32_t)drawing * 977u;
    const float lw = std::max(0.05f, P.lineWeight);
    std::vector<Seg> segs[4];
    std::vector<Spot> spots[4];
    auto toTex = [&](float v) { return (v + E) * tpr; };
    std::vector<V2> tp;
    for (const Stroke& s : sh.st) {
        // how much of this stroke is drawn, and how hot it is
        float rev = 1.0f, hot = 0.0f, pop = 1.0f, pen = 0.0f;
        if (A.reveal == 1) {
            static const float dur[K_NKIND] = {0.22f, 0.14f, 0.10f, 0.03f, 0.05f, 0.10f, 0.1f};
            const float d = dur[s.kind];
            rev = saturate((A.q - s.order * (1.0f - d)) / d);
            if (rev > 0.0f && rev < 1.0f) pen = A.penHot;
        } else if (A.reveal == 2) {
            if (s.kind == K_GLYPH) {
                const float g01 = (float)s.glyph / (float)std::max(1, sh.glyphs - 1);
                const float dt = A.glyphP - g01;
                rev = dt >= 0.0f ? 1.0f : 0.0f;
                if (dt >= 0.0f) { pop = 1.0f + 0.85f * std::exp(-dt / 0.03f); hot = std::exp(-dt / 0.07f); }
            } else {
                const float d = s.kind == K_RING ? 0.4f : 0.2f;
                const float o = std::min(s.order, 0.8f) / 0.8f;
                rev = saturate((A.q - o * (1.0f - d)) / d);
                if (rev > 0.0f && rev < 1.0f) pen = A.penHot;
            }
        }
        if (rev <= 0.0f) continue;
        const int k = s.layer;
        // geometry with boil and pop
        tp.resize(s.n);
        const float wob = 1.0f + (boilAmp > 0 ? (vnoise2(s.order * 37.0f, (float)drawing * 1.7f, bseed) - 0.5f) * P.boil * 0.35f : 0.0f);
        for (int i = 0; i < s.n; ++i) {
            V2 q = sh.pts[s.p0 + i];
            if (pop != 1.0f) { q.x = s.gcx + (q.x - s.gcx) * pop; q.y = s.gcy + (q.y - s.gcy) * pop; }
            if (boilAmp > 0.0f) {
                q.x += boilAmp * (vnoise2(q.x * 3.1f + 11.0f, q.y * 3.1f, bseed) - 0.5f) * 2.0f;
                q.y += boilAmp * (vnoise2(q.x * 3.1f, q.y * 3.1f + 7.0f, bseed + 5u) - 0.5f) * 2.0f;
            }
            tp[i] = q;
        }
        const float hw = std::max(0.55f, 0.5f * s.w * lw * wob * tpr);
        const float ho = hw + std::max(0.9f, 0.42f * s.w * lw * tpr) * (cel ? 1.0f : 0.0f);
        const float head = rev * s.len;
        float acc = 0.0f;
        for (int i = 1; i < std::max(2, s.n); ++i) {
            V2 a = tp[std::min(i - 1, s.n - 1)], b = tp[std::min(i, s.n - 1)];
            const float L = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
            const float s0 = acc, s1 = acc + L;
            acc = s1;
            if (s0 > head) break;
            if (s1 > head && L > 1e-6f) { const float f = (head - s0) / L; b.x = a.x + (b.x - a.x) * f; b.y = a.y + (b.y - a.y) * f; }
            Seg g;
            g.ax = toTex(a.x); g.ay = toTex(a.y); g.bx = toTex(b.x); g.by = toTex(b.y);
            g.hw = hw; g.ho = ho; g.hk = std::max(0.5f, hw * 0.48f); g.s0 = s0; g.s1 = std::min(s1, head); g.head = head;
            g.hot = hot; g.pen = pen; g.hotOnly = false;
            segs[k].push_back(g);
            if (s.n == 1 || (s.n == 2 && L < 1e-6f)) break;
        }
        if (pen > 0.0f) {
            // the pen tip: where the stroke is being drawn right now
            float a2 = 0.0f; V2 hp = tp[0];
            for (int i = 1; i < s.n; ++i) {
                const V2 a = tp[i - 1], b = tp[i];
                const float L = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
                if (a2 + L >= head) { const float f = L > 1e-6f ? (head - a2) / L : 0.0f; hp = v2(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f); break; }
                a2 += L; hp = b;
            }
            Spot sp; sp.x = toTex(hp.x); sp.y = toTex(hp.y); sp.sig = std::max(1.2f, s.w * lw * tpr * 1.6f); sp.amp = 0.9f * pen;
            spots[k].push_back(sp);
        }
    }

    // ---- fx strokes: shock ring, pierce cracks, anticipation spark ---------
    auto fxRing = [&](int k, float r, float wdt, float amp) {
        const int n = Builder::arcSegs(r, kTau);
        for (int i = 0; i < n; ++i) {
            const float a0 = kTau * i / n, a1 = kTau * (i + 1) / n;
            Seg g; g.ax = toTex(std::cos(a0) * r); g.ay = toTex(std::sin(a0) * r); g.bx = toTex(std::cos(a1) * r); g.by = toTex(std::sin(a1) * r);
            g.hw = std::max(0.6f, 0.5f * wdt * tpr); g.ho = g.hw; g.hk = 0.0f; g.s0 = g.s1 = g.head = 0; g.hot = amp; g.pen = 0; g.hotOnly = true;
            segs[k].push_back(g);
        }
    };
    if (A.shockAmt > 0.01f && A.shockR < E - 0.04f) {
        fxRing(0, A.shockR, 0.012f + 0.03f * (1.0f - A.shockAmt), A.shockAmt * 1.2f);
        if (A.shockR * 0.82f > 0.05f) fxRing(0, A.shockR * 0.82f, 0.006f, A.shockAmt * 0.6f);
    }
    if (A.pcrack > 0.01f && A.pcrackAmt > 0.01f) {
        Rng cr(P.seed * 92821u + 17u);
        const int nc = 7;
        for (int c = 0; c < nc; ++c) {
            const float a = kTau * (c + 0.3f * cr.f()) / nc;
            float r = A.holeR * 0.9f; V2 prev = polar(a, r);
            float aa = a;
            const int k = 1 + (c % 3);
            while (r < A.pcrack) {
                const float step = 0.05f + 0.05f * cr.f();
                r = std::min(A.pcrack, r + step); aa += (cr.f() - 0.5f) * 0.25f;
                const V2 nx = polar(aa, r);
                Seg g; g.ax = toTex(prev.x); g.ay = toTex(prev.y); g.bx = toTex(nx.x); g.by = toTex(nx.y);
                g.hw = std::max(0.6f, 0.5f * W_FINE * lw * (1.0f - r) * tpr); g.ho = g.hw; g.hk = 0.0f; g.s0 = g.s1 = g.head = 0;
                g.hot = A.pcrackAmt * 1.3f; g.pen = 0; g.hotOnly = true;
                segs[k].push_back(g);
                prev = nx;
            }
        }
    }
    if (A.spark > 0.0f) {
        Spot sp; sp.x = toTex(0); sp.y = toTex(0); sp.sig = (0.015f + 0.05f * A.spark) * tpr; sp.amp = 0.4f + 0.8f * A.spark;
        spots[3].push_back(sp);
    }

    // ---- rasterise each layer ------------------------------------------
    for (int k = 0; k < 4; ++k) {
        LayerTex& T = X.tex[k];
        T.S = S; T.E = E;
        rasterLayer(T, segs[k], spots[k]);
        std::vector<float>& L = T.lv[0];
        // flash fill, the sword's hole, energy flowing in the lines (Real)
        const bool flow = !cel;
        if (A.flash > 0.01f || A.holeR > 0.0f || flow) {
            parallelRows(S, [&](int ya, int yb) {
                for (int y = ya; y < yb; ++y) for (int x = 0; x < S; ++x) {
                    float* px = &L[((size_t)y * S + x) * 4];
                    const float u = (x + 0.5f) / tpr - E, v = (y + 0.5f) / tpr - E, r = std::sqrt(u * u + v * v);
                    if (A.holeR > 0.0f) {
                        const float m = smoothstepf(A.holeR, A.holeR + 0.02f, r);
                        px[0] *= m; px[1] *= m; px[3] *= m;   // the hot channel keeps the hit point
                        const float rim = (r - A.holeR) / 0.012f;
                        px[2] = std::max(px[2], 1.2f * std::exp(-rim * rim) * (k == 3 ? 1.0f : 0.0f) * A.pcrackAmt);
                    }
                    if (A.flash > 0.01f && k == 0) px[2] = std::max(px[2], A.flash * (1.0f - smoothstepf(0.92f, 1.06f, r)) * (0.75f + 0.25f * r));
                    if (flow && px[0] > 0.02f) {
                        const float ang = std::atan2(v, u);
                        const float n = vnoise2(ang * 6.0f + r * 3.0f - t * (1.5f + 0.4f * k), r * 9.0f + (float)k * 3.7f, P.seed + 71u * k);
                        const float f = std::pow(saturate((n - 0.45f) * 2.2f), 2.0f);
                        px[2] = std::max(px[2], px[0] * 0.55f * f);
                    }
                }
            });
        }
    }

    // ---- shatter: Voronoi shards fly apart, cracks light up first ---------
    if (A.crack > 0.0f) {
        const int NS = 30;
        V2 seeds[NS]; Rng sr(P.seed * 6151u + 3u);
        seeds[0] = v2((sr.f() - 0.5f) * 0.1f, (sr.f() - 0.5f) * 0.1f);
        int ns = 1;
        const int ringN[3] = {6, 10, 13}; const float ringR[3] = {0.30f, 0.62f, 0.93f};
        for (int r = 0; r < 3 && ns < NS; ++r) for (int i = 0; i < ringN[r] && ns < NS; ++i) {
            const float a = kTau * (i + 0.5f * sr.f()) / ringN[r], rr = ringR[r] * (0.85f + 0.3f * sr.f());
            seeds[ns++] = polar(a, rr);
        }
        X.cellId.assign((size_t)S * S, 0);
        parallelRows(S, [&](int ya, int yb) {
            for (int y = ya; y < yb; ++y) for (int x = 0; x < S; ++x) {
                const float u = (x + 0.5f) / tpr - E, v = (y + 0.5f) / tpr - E;
                int best = 0; float bd = 1e9f;
                for (int i = 0; i < ns; ++i) { const float d = (u - seeds[i].x) * (u - seeds[i].x) + (v - seeds[i].y) * (v - seeds[i].y); if (d < bd) { bd = d; best = i; } }
                X.cellId[(size_t)y * S + x] = best;
            }
        });
        float sx[NS], sy[NS], srot[NS], ssc[NS], sfade[NS];
        Rng mr(P.seed * 3301u + 9u);
        for (int i = 0; i < ns; ++i) {
            const float rr = std::sqrt(seeds[i].x * seeds[i].x + seeds[i].y * seeds[i].y);
            float dx = seeds[i].x, dy = seeds[i].y;
            if (rr < 0.05f) { const float a = mr.f() * kTau; dx = std::cos(a); dy = std::sin(a); } else { dx /= rr; dy /= rr; }
            const float delay = 0.22f * rr;
            const float s = saturate((A.shatter - delay) / (1.0f - delay));
            const float e = 1.0f - std::pow(1.0f - s, 2.2f);
            const float sp = 0.45f + 0.75f * mr.f();
            sx[i] = (dx * sp + (mr.f() - 0.5f) * 0.35f) * e;
            sy[i] = (dy * sp + (mr.f() - 0.5f) * 0.35f) * e;
            srot[i] = (mr.f() - 0.5f) * 3.0f * e;
            ssc[i] = 1.0f - 0.35f * e;
            sfade[i] = 1.0f - smoothstepf(0.45f, 1.0f, s);
        }
        const float crackR = 0.2f + 1.0f * A.crack;
        for (int k = 0; k < 4; ++k) {
            LayerTex& T = X.tex[k];
            std::vector<float> srcL = T.lv[0];
            std::vector<float>& L = T.lv[0];
            parallelRows(S, [&](int ya, int yb) {
                for (int y = ya; y < yb; ++y) for (int x = 0; x < S; ++x) {
                    const float u = (x + 0.5f) / tpr - E, v = (y + 0.5f) / tpr - E;
                    float best[4] = {0, 0, 0, 0};
                    for (int i = 0; i < ns; ++i) {
                        if (sfade[i] <= 0.0f) continue;
                        // inverse shard transform
                        const float qx = u - seeds[i].x - sx[i], qy = v - seeds[i].y - sy[i];
                        const float c = std::cos(-srot[i]), s = std::sin(-srot[i]);
                        const float ox = (qx * c - qy * s) / ssc[i] + seeds[i].x, oy = (qx * s + qy * c) / ssc[i] + seeds[i].y;
                        const int tx = (int)std::floor((ox + E) * tpr), ty = (int)std::floor((oy + E) * tpr);
                        if (tx < 0 || ty < 0 || tx >= S || ty >= S) continue;
                        if (X.cellId[(size_t)ty * S + tx] != i) continue;
                        const float* sp = &srcL[((size_t)ty * S + tx) * 4];
                        float h2 = sp[2];
                        // crack lines: cell edges inside the crack front, before and while separating
                        if (tx > 1 && ty > 1 && tx < S - 2 && ty < S - 2) {
                            const int id = i;
                            const bool edge = X.cellId[(size_t)ty * S + tx + 1] != id || X.cellId[(size_t)ty * S + tx - 1] != id ||
                                              X.cellId[(size_t)(ty + 1) * S + tx] != id || X.cellId[(size_t)(ty - 1) * S + tx] != id;
                            const float orr = std::sqrt(ox * ox + oy * oy);
                            if (edge && orr < crackR && orr < 1.02f) {
                                const float ce = (1.0f - smoothstepf(0.0f, 0.5f, A.shatter)) * (0.12f + 0.88f * std::max(sp[0], sp[3])) * (k == 0 ? 1.0f : 0.6f);
                                h2 = std::max(h2, ce * 1.4f);
                            }
                        }
                        const float f = sfade[i];
                        best[0] = std::max(best[0], sp[0] * f);
                        best[1] = std::max(best[1], sp[1] * f);
                        best[2] = std::max(best[2], h2 * f);
                        best[3] = std::max(best[3], sp[3] * f);
                    }
                    float* dp = &L[((size_t)y * S + x) * 4];
                    dp[0] = best[0]; dp[1] = best[1]; dp[2] = best[2]; dp[3] = best[3];
                }
            });
        }
    }

    for (int k = 0; k < 4; ++k) { buildMips(X.tex[k]); buildGlow(X.tex[k]); }

    // ---- screen pass: ray through each layer plane ------------------------
    X.scr.assign((size_t)W * H * 6, 0.0f);
    struct PlaneK { float Pu, Pv, K, a0, a1, a2, b0, b1, b2, c0, c1, c2; };
    PlaneK PK[4];
    const float CX[3] = {cam.xx, cam.xy, cam.xz}, CY[3] = {cam.yx, cam.yy, cam.yz}, CZ[3] = {cam.zx, cam.zy, cam.zz};
    auto dot3 = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    for (int k = 0; k < 4; ++k) {
        const float o[3] = {centre[k][0] - cam.px, centre[k][1] - cam.py, centre[k][2] - cam.pz};
        PlaneK& Q = PK[k];
        Q.K = dot3(o, nz); Q.Pu = dot3(o, ux); Q.Pv = dot3(o, vy);
        Q.a0 = dot3(CX, ux); Q.a1 = dot3(CY, ux); Q.a2 = cam.dist * dot3(CZ, ux);
        Q.b0 = dot3(CX, vy); Q.b1 = dot3(CY, vy); Q.b2 = cam.dist * dot3(CZ, vy);
        Q.c0 = dot3(CX, nz); Q.c1 = dot3(CY, nz); Q.c2 = cam.dist * dot3(CZ, nz);
    }
    parallelRows(y1 - y0, [&](int ra, int rb) {
        for (int y = y0 + ra; y < y0 + rb; ++y) for (int x = x0; x < x1; ++x) {
            const float sx = x + 0.5f - cam.cx, sy = y + 0.5f - cam.cy;
            float acc[4] = {0, 0, 0, 0}, g = 0.0f, fill = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const PlaneK& Q = PK[k];
                const float Ln = Q.c0 * sx + Q.c1 * sy + Q.c2;
                if (std::fabs(Ln) < 1e-6f) continue;
                const float tt = Q.K / Ln;
                if (tt <= 1e-3f) continue;      // t == 1 is the image plane itself (z = 0)
                const float Lu = Q.a0 * sx + Q.a1 * sy + Q.a2, Lv = Q.b0 * sx + Q.b1 * sy + Q.b2;
                const float inv2 = Q.K / (Ln * Ln);
                float lu = Lu * Q.K / Ln - Q.Pu, lv = Lv * Q.K / Ln - Q.Pv;
                float dux = (Q.a0 * Ln - Lu * Q.c0) * inv2, duy = (Q.a1 * Ln - Lu * Q.c1) * inv2;
                float dvx = (Q.b0 * Ln - Lv * Q.c0) * inv2, dvy = (Q.b1 * Ln - Lv * Q.c1) * inv2;
                const float s = 1.0f / (R * A.scale[k]);
                lu *= s; lv *= s; dux *= s; duy *= s; dvx *= s; dvy *= s;
                if (lu * lu + lv * lv > E * E * 1.05f) continue;
                if (k == 0 && A.fill > 0.0f && P.discFill > 0.0f) {
                    // a flat wash over the disc (the haze inside the circles in the reference)
                    const float r = std::sqrt(lu * lu + lv * lv);
                    const float fp = std::max(1e-4f, std::sqrt(std::max(dux * dux + dvx * dvx, duy * duy + dvy * dvy)));
                    fill = (1.0f - smoothstepf(0.985f - fp, 0.985f + fp, r)) * (0.75f + 0.25f * r * r) * A.fill * P.discFill;
                }
                const int taps = A.blur[k] > 0.002f ? std::min(24, std::max(2, (int)std::ceil(A.blur[k] * tpr * 0.6f))) : 1;
                float c3[4] = {0, 0, 0, 0}; float gk = 0.0f;
                for (int j = 0; j < taps; ++j) {
                    const float th = theta[k] + (taps > 1 ? A.blur[k] * ((j + 0.5f) / taps - 0.5f) : 0.0f);
                    const float cs = std::cos(th), sn = std::sin(th);
                    // rotate the lookup by -theta
                    const float ru = lu * cs + lv * sn, rv = -lu * sn + lv * cs;
                    const float jxu = (dux * cs + dvx * sn) * tpr, jxv = (-dux * sn + dvx * cs) * tpr;
                    const float jyu = (duy * cs + dvy * sn) * tpr, jyv = (-duy * sn + dvy * cs) * tpr;
                    const float tu = (ru + E) * tpr, tv = (rv + E) * tpr;
                    sampleAniso(X.tex[k], tu, tv, jxu, jxv, jyu, jyv, c3);
                    const LayerTex& T = X.tex[k];
                    const float gscale = (float)T.gS / (float)T.S;
                    gk += bilinGlow(T, tu * gscale - 0.5f, tv * gscale - 0.5f);
                }
                if (taps > 1) { for (float& v : c3) v /= taps; gk /= taps; }
                acc[0] = std::max(acc[0], c3[0]); acc[1] = std::max(acc[1], c3[1]); acc[2] = std::max(acc[2], c3[2]); acc[3] = std::max(acc[3], c3[3]);
                g += gk;
            }
            float* o = &X.scr[((size_t)y * W + x) * 6];
            o[0] = acc[0]; o[1] = acc[1]; o[2] = acc[2]; o[3] = g; o[4] = acc[3]; o[5] = fill;
        }
    });

    // ---- energy: embers, sparks, burst ball -------------------------------
    X.energy.assign((size_t)W * H * 3, 0.0f);
    X.eA.assign((size_t)W * H, 0.0f); X.eInk.assign((size_t)W * H, 0.0f);
    Film3 EF; EF.w = W; EF.h = H; EF.d = &X.energy;
    const float exposure = A.exposure * P.intensity;
    float gn[3] = {P.glow.r, P.glow.g, P.glow.b};
    { const float m = std::max({gn[0], gn[1], gn[2], 1e-3f}); for (float& v : gn) v /= m; }
    auto partColour = [&](float T, float heat, float out[3]) {
        if (cel) { for (int c = 0; c < 3; ++c) out[c] = (c == 0 ? P.line.r : c == 1 ? P.line.g : P.line.b) * (0.6f + 0.4f * heat) + gn[c] * 0.5f; return; }
        float bbc[3]; photo::blackbody(T, bbc);
        for (int c = 0; c < 3; ++c) out[c] = bbc[c] * 0.45f + gn[c] * 0.55f + 0.35f * heat;
    };
    auto world = [&](float lx, float ly, float h, float out[3]) {
        for (int c = 0; c < 3; ++c) out[c] = C0[c] + R * (lx * ux[c] + ly * vy[c] + h * liftDir[c]);
    };
    float cdx, cdy, cdepth;
    const bool centreOk = cam.project(C0[0], C0[1], C0[2], cdx, cdy, cdepth);
    const float sizeScale = P.pxScale * (centreOk ? 1.0f : 1.0f);
    // embers drift up off the lines
    const int nEmb = (int)(90.0f * P.embers * A.presence * A.master);
    for (int i = 0; i < nEmb; ++i) {
        const uint32_t id = (uint32_t)i * 2654435761u + P.seed * 977u;
        const float life = 1.3f + 1.5f * hash1(id + 1u);
        const float ph = t + hash1(id + 2u) * life * 7.0f;
        const float cyc = std::floor(ph / life), age = ph - cyc * life, u = age / life;
        const uint32_t cid = id + (uint32_t)cyc * 7919u;
        const float a = hash1(cid + 3u) * kTau + theta[0];
        const float rr = 0.3f + 0.72f * std::sqrt(hash1(cid + 4u));
        const float sway = (vnoise1(t * 0.9f + i, cid) - 0.5f) * 0.12f;
        float wpos[3], wpre[3];
        const float rise = (0.12f + 0.4f * hash1(cid + 5u));
        world(std::cos(a) * rr + sway, std::sin(a) * rr, rise * age, wpos);
        world(std::cos(a) * rr + sway, std::sin(a) * rr, rise * std::max(0.0f, age - P.frameSec * 0.6f), wpre);
        wpos[1] -= 0.10f * R * age; wpre[1] -= 0.10f * R * std::max(0.0f, age - P.frameSec * 0.6f);
        float sx, sy, d, px2, py2, d2;
        if (!cam.project(wpos[0], wpos[1], wpos[2], sx, sy, d) || !cam.project(wpre[0], wpre[1], wpre[2], px2, py2, d2)) continue;
        const float env = smoothstepf(0.0f, 0.12f, u) * (1.0f - smoothstepf(0.55f, 1.0f, u));
        const float flick = 0.7f + 0.3f * std::sin(t * 23.0f + i * 1.7f);
        const float heat = 1.0f - u;
        float col[3]; partColour(1000.0f + 700.0f * heat, heat, col);
        const float persp = centreOk ? cdepth / d : 1.0f;
        const float rad = (0.9f + 1.1f * hash1(cid + 6u)) * sizeScale * persp;
        const float I = env * flick * (cel ? 0.9f : 1.3f) * exposure;
        if (cel) {
            // a held glint: a small four-point star
            const float L = rad * 3.2f;
            splatStreak(EF, sx - L, sy, sx + L, sy, rad * 0.55f, col[0] * I, col[1] * I, col[2] * I, 0.0f);
            splatStreak(EF, sx, sy - L, sx, sy + L, rad * 0.55f, col[0] * I, col[1] * I, col[2] * I, 0.0f);
        } else {
            splatStreak(EF, px2, py2, sx, sy, rad, col[0] * I, col[1] * I, col[2] * I, 0.6f);
        }
    }
    // event sparks
    if (A.burstSec >= 0.0f && A.burstSec < 1.6f && P.sparks > 0.0f) {
        const int nSp = (int)((A.burstKind == 3 ? 40.0f : 110.0f) * P.sparks);
        for (int i = 0; i < nSp; ++i) {
            const uint32_t id = (uint32_t)i * 2246822519u + P.seed * 3266489917u + (uint32_t)A.burstKind * 668265263u;
            const float life = 0.35f + 0.85f * hash1(id + 1u);
            const float age = A.burstSec - 0.04f * hash1(id + 2u);
            if (age < 0.0f || age > life) continue;
            const float u = age / life;
            float o[3], v[3];
            const float a = hash1(id + 3u) * kTau;
            if (A.burstKind == 2) {            // pierce: a cone along the thrust
                world(0, 0, 0, o);
                const float spread = 0.65f * hash1(id + 4u);
                for (int c = 0; c < 3; ++c) v[c] = burstDir[c] + spread * (std::cos(a) * ux[c] + std::sin(a) * vy[c]);
            } else {                           // radial off the rings
                const float rr = A.burstKind == 3 ? 0.95f + 0.05f * hash1(id + 5u) : 0.25f + 0.8f * hash1(id + 5u);
                world(std::cos(a) * rr, std::sin(a) * rr, 0, o);
                const float up = (A.burstKind == 3 ? 0.8f : 0.35f) * hash1(id + 6u);
                for (int c = 0; c < 3; ++c) v[c] = std::cos(a) * ux[c] + std::sin(a) * vy[c] + up * liftDir[c];
            }
            const float vl = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) + 1e-5f;
            const float hs = hash1(id + 7u);
            const float speed = (A.burstKind == 3 ? 0.5f : 1.1f) * (0.9f + 2.6f * hs * hs) * R;
            const float k = 2.4f;
            auto posAt = [&](float tt, float out[3]) {
                const float dist = speed / k * (1.0f - std::exp(-k * tt));
                for (int c = 0; c < 3; ++c) out[c] = o[c] + v[c] / vl * dist;
                out[1] += 0.5f * 1.1f * R * tt * tt;    // gravity, AE y is down
            };
            float p1[3], p0[3];
            posAt(age, p1); posAt(std::max(0.0f, age - P.frameSec * 0.5f), p0);
            float sx, sy, d, qx, qy, d2;
            if (!cam.project(p1[0], p1[1], p1[2], sx, sy, d) || !cam.project(p0[0], p0[1], p0[2], qx, qy, d2)) continue;
            const float heat = 1.0f - u;
            float col[3]; partColour(1700.0f + 1200.0f * heat, heat, col);
            const float persp = centreOk ? cdepth / d : 1.0f;
            const float rad = (0.8f + 0.8f * hash1(id + 8u)) * sizeScale * persp;
            const float I = (1.0f - smoothstepf(0.6f, 1.0f, u)) * (cel ? 1.0f : 1.8f) * exposure;
            splatStreak(EF, qx, qy, sx, sy, rad, col[0] * I, col[1] * I, col[2] * I, 0.7f);
        }
    }
    // pierce: beam and energy blast along the thrust
    if (A.burstKind == 2 && A.burstSec >= 0.0f) {
        const float dt = A.burstSec;
        const float amp = 1.0f - smoothstepf(0.45f, 1.15f, dt);
        if (amp > 0.0f) {
            const float dist = (0.15f + 0.9f * P.burstLen * easeOut(dt / 0.25f)) * R;
            const float br = (0.12f + 0.42f * easeOut(dt / 0.5f)) * R;
            float bw[3]; for (int c = 0; c < 3; ++c) bw[c] = C0[c] + burstDir[c] * dist;
            float bx, by, bd;
            if (cam.project(bw[0], bw[1], bw[2], bx, by, bd) && centreOk) {
                const float rs = br * cam.dist / bd;
                const float beamA = std::exp(-dt / 0.28f);
                const float bwid = 0.045f * R * cam.dist / bd;
                splatStreak(EF, cdx, cdy, bx, by, bwid, gn[0] * beamA * 1.4f * exposure, gn[1] * beamA * 1.4f * exposure, gn[2] * beamA * 1.4f * exposure, 0.3f);
                const int qx0 = std::max(0, (int)(bx - rs * 1.4f)), qx1 = std::min(W - 1, (int)(bx + rs * 1.4f));
                const int qy0 = std::max(0, (int)(by - rs * 1.4f)), qy1 = std::min(H - 1, (int)(by + rs * 1.4f));
                parallelRows(qy1 - qy0 + 1, [&](int ra, int rb) {
                    for (int y = qy0 + ra; y < qy0 + rb; ++y) for (int x = qx0; x <= qx1; ++x) {
                        const float dx = (x + 0.5f - bx) / rs, dy = (y + 0.5f - by) / rs;
                        const float r = std::sqrt(dx * dx + dy * dy);
                        if (r > 1.4f) continue;
                        // a churning ball: swirled noise for the body, spikes for the corona
                        const float ang = std::atan2(dy, dx);
                        const float sw = ang + 1.8f * r - dt * 4.0f;
                        const float n = fbm2(std::cos(sw) * r * 2.4f + dt * 2.0f, std::sin(sw) * r * 2.4f - dt * 1.5f, P.seed + 404u);
                        const float spikes = std::pow(std::max(0.0f, std::cos(ang * 7.0f + 3.0f * n + dt * 2.0f)), 6.0f);
                        const float f = 0.92f - r + 0.42f * (n - 0.5f) + 0.16f * spikes;
                        const float I = amp * exposure;
                        const size_t pi = (size_t)y * W + x;
                        float* e = &X.energy[pi * 3];
                        if (cel) {
                            // three flat tones and an ink edge, like a drawn blast
                            const float aa = 0.5f * (1.0f / rs) * 1.5f;
                            const float cov = smoothstepf(-aa, aa, f) * amp;
                            const float mid = smoothstepf(0.17f - aa, 0.17f + aa, f), core = smoothstepf(0.36f - aa, 0.36f + aa, f);
                            const float ink = (smoothstepf(-0.055f - aa, -0.055f + aa, f) - smoothstepf(-aa, aa, f)) * amp;
                            float tone[3];
                            for (int c = 0; c < 3; ++c) { const float lite = gn[c] + (1.0f - gn[c]) * 0.55f; tone[c] = gn[c] * 0.85f; tone[c] += (lite - tone[c]) * mid; tone[c] += (1.0f - tone[c]) * core; }
                            for (int c = 0; c < 3; ++c) e[c] = e[c] * (1.0f - cov) + tone[c] * cov;
                            X.eA[pi] = std::max(X.eA[pi], cov);
                            X.eInk[pi] = std::max(X.eInk[pi], ink);
                        } else {
                            const float body = smoothstepf(0.0f, 0.22f, f), core = smoothstepf(0.22f, 0.62f, f);
                            const float corona = spikes * std::exp(-std::max(0.0f, r - 0.6f) * 3.5f) * (1.0f - body);
                            for (int c = 0; c < 3; ++c) e[c] += I * (gn[c] * (body * 1.1f + corona * 0.7f) + core * 2.0f);
                        }
                    }
                });
            }
        }
    }

    // ---- per-pixel emission / cel layers ---------------------------------
    const float m = A.master * P.opacity;
    const float glowK = P.glowAmt * (1.0f + A.glowBoost) * (0.92f + 0.08f * std::sin(t * 4.2f));
    const RGB ln = P.line, gl = P.glow, ik = P.ink;
    // emission used for the Real look, and for light cast on the plate in both
    X.lines.assign((size_t)W * H * 3, 0.0f);
    parallelRows(H, [&](int ya, int yb) {
        for (int y = ya; y < yb; ++y) for (int x = 0; x < W; ++x) {
            const float* s = &X.scr[((size_t)y * W + x) * 6];
            if (s[0] + s[2] + s[3] + s[5] <= 0.0f) continue;
            float* e = &X.lines[((size_t)y * W + x) * 3];
            const float C = s[0], Hh = s[2], G = s[3], K = s[4], F = s[5];
            const float lc[3] = {ln.r, ln.g, ln.b}, gc[3] = {gl.r, gl.g, gl.b};
            for (int c = 0; c < 3; ++c)
                e[c] = exposure * m * (C * (0.25f * lc[c] + 0.78f * gc[c]) + K * 0.50f * lc[c] + Hh * (0.9f * lc[c] + 0.9f) + G * gc[c] * glowK * 0.55f + F * gc[c] * 0.22f);
        }
    });

    // bloom (Real) - three scales at half size
    std::vector<float> halo; int hw2 = 0, hh2 = 0;
    auto haloAt = [&](int x, int y, float out[3]) {
        out[0] = out[1] = out[2] = 0.0f;
        if (halo.empty()) return;
        const float fx = clampf((x + 0.5f) * 0.5f - 0.5f, 0.0f, (float)(hw2 - 1)), fy = clampf((y + 0.5f) * 0.5f - 0.5f, 0.0f, (float)(hh2 - 1));
        const int xa = (int)fx, ya = (int)fy, xb = std::min(xa + 1, hw2 - 1), yb = std::min(ya + 1, hh2 - 1);
        const float u = fx - xa, v = fy - ya;
        for (int c = 0; c < 3; ++c) {
            auto g = [&](int xx, int yy) { return halo[((size_t)yy * hw2 + xx) * 3 + c]; };
            out[c] = (g(xa, ya) * (1 - u) + g(xb, ya) * u) * (1 - v) + (g(xa, yb) * (1 - u) + g(xb, yb) * u) * v;
        }
    };
    // light on the plate: a wide, low-res blur of everything emitted
    std::vector<float> lightL; int lw4 = 0, lh4 = 0;
    {
        hw2 = std::max(2, W / 2); hh2 = std::max(2, H / 2);
        std::vector<float> half((size_t)hw2 * hh2 * 3, 0.0f);
        for (int y = 0; y < hh2; ++y) for (int x = 0; x < hw2; ++x) for (int c = 0; c < 3; ++c) {
            const int xa = std::min(W - 1, 2 * x), ya = std::min(H - 1, 2 * y), xb = std::min(W - 1, xa + 1), yb = std::min(H - 1, ya + 1);
            auto v = [&](int xx, int yy) { const size_t i = ((size_t)yy * W + xx) * 3 + c; return X.lines[i] + X.energy[i]; };
            half[((size_t)y * hw2 + x) * 3 + c] = 0.25f * (v(xa, ya) + v(xb, ya) + v(xa, yb) + v(xb, yb));
        }
        if (!cel && P.bloom > 0.0f) {
            const float sc = P.pxScale;
            std::vector<float> a = half, b = half, c = half;
            photo::boxBlur(a, hw2, hh2, 3, std::max(1, (int)(2.5f * sc + 0.5f)));
            photo::boxBlur(b, hw2, hh2, 3, std::max(2, (int)(9.0f * sc + 0.5f)));
            photo::boxBlur(c, hw2, hh2, 3, std::max(3, (int)(30.0f * sc + 0.5f)));
            halo.resize(half.size());
            for (size_t i = 0; i < halo.size(); ++i) halo[i] = P.bloom * (0.50f * a[i] + 0.36f * b[i] + 0.30f * c[i]);
            // bloom takes on the glow colour a little (the lens scatters the dominant hue)
            for (size_t i = 0; i < halo.size(); i += 3) {
                const float l = lumf(halo[i], halo[i + 1], halo[i + 2]);
                for (int k = 0; k < 3; ++k) halo[i + k] = 0.6f * halo[i + k] + 0.4f * l * gn[k] * 0.8f;
            }
        }
        if (P.plateLight > 0.0f) {
            lw4 = std::max(2, hw2 / 2); lh4 = std::max(2, hh2 / 2);
            lightL.assign((size_t)lw4 * lh4 * 3, 0.0f);
            for (int y = 0; y < lh4; ++y) for (int x = 0; x < lw4; ++x) for (int c = 0; c < 3; ++c) {
                const int xa = std::min(hw2 - 1, 2 * x), ya = std::min(hh2 - 1, 2 * y);
                lightL[((size_t)y * lw4 + x) * 3 + c] = half[((size_t)ya * hw2 + xa) * 3 + c];
            }
            const float rS = std::max(4.0f, (pxPerR * 0.30f + 30.0f * P.pxScale) / 4.0f);
            photo::boxBlur(lightL, lw4, lh4, 3, (int)rS);
        }
    }
    auto lightAt = [&](int x, int y, float out[3]) {
        out[0] = out[1] = out[2] = 0.0f;
        if (lightL.empty()) return;
        const float fx = clampf((x + 0.5f) * 0.25f - 0.5f, 0.0f, (float)(lw4 - 1)), fy = clampf((y + 0.5f) * 0.25f - 0.5f, 0.0f, (float)(lh4 - 1));
        const int xa = (int)fx, ya = (int)fy, xb = std::min(xa + 1, lw4 - 1), yb = std::min(ya + 1, lh4 - 1);
        const float u = fx - xa, v = fy - ya;
        for (int c = 0; c < 3; ++c) {
            auto g = [&](int xx, int yy) { return lightL[((size_t)yy * lw4 + xx) * 3 + c]; };
            out[c] = (g(xa, ya) * (1 - u) + g(xb, ya) * u) * (1 - v) + (g(xa, yb) * (1 - u) + g(xb, yb) * u) * v;
        }
    };

    photo::Grain grain;
    if (!cel && P.grain > 0.0f && P.output == O_COMP) grain.measure(src);
    const bool addGrain = grain.sigma[0] + grain.sigma[1] + grain.sigma[2] > 0.3f;

    const int bands = std::max(0, P.celBands);
    auto band = [&](float g) {
        if (bands <= 0) return saturate(g);
        const float x = saturate(g) * (float)bands * 1.15f;
        const float fl = std::floor(x), fr = x - fl;
        return saturate((fl + smoothstepf(0.82f, 0.98f, fr)) / (float)bands);
    };

    // ---- composite -------------------------------------------------------
    const int out = P.output;
    parallelRows(H, [&](int ya, int yb) {
        for (int y = ya; y < yb; ++y) {
            const PF_Pixel* sp = src.row(y);
            PF_Pixel* dp = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const size_t i = (size_t)y * W + x;
                const float* s = &X.scr[i * 6];
                const float* e = &X.lines[i * 3];
                const float* en = &X.energy[i * 3];
                const float pa = sp[x].alpha / 255.0f;
                const float pl[3] = {sp[x].red / 255.0f, sp[x].green / 255.0f, sp[x].blue / 255.0f};
                float li[3]; lightAt(x, y, li);
                const float lk = P.plateLight * (cel ? 0.7f : 1.6f);
                float o[3], a = pa;
                const float C = s[0] * m, O = s[1] * m, Hh = std::min(1.5f, s[2]) * m, G = s[3] * m, K = s[4] * m, F = s[5] * m;
                if (cel) {
                    const float gq = band(G * 0.9f * glowK + Hh * 0.6f) * 0.88f;
                    // Manga Ink knocks the panel back hard behind the circle, like the reference haze
                    const float fq = std::min(1.0f, F * glowK * (P.palette == P_MANGA ? 2.4f : 1.0f));
                    const float eA = std::min(1.0f, std::max({en[0], en[1], en[2]}));
                    const float hotW = saturate(Hh * 1.1f);
                    // a cel stroke: ink outline, a rim in the glow colour, a pale core
                    const float stroke = std::min(1.0f, std::max(C, Hh));
                    const float inkA = P.inkAmt * saturate(O - stroke);
                    const float coreA = std::min(1.0f, std::max(K, hotW));
                    const float gc[3] = {gl.r, gl.g, gl.b}, kc[3] = {ik.r, ik.g, ik.b};
                    const float lc3[3] = {ln.r, ln.g, ln.b};
                    float rc[3], cc[3];
                    for (int c = 0; c < 3; ++c) {
                        rc[c] = gc[c] + (1.0f - gc[c]) * hotW * 0.8f;
                        cc[c] = lc3[c] + (1.0f - lc3[c]) * hotW;
                    }
                    if (out == O_COMP || out == O_ONLY) {
                        const bool only = out == O_ONLY;
                        a = only ? 0.0f : pa;
                        for (int c = 0; c < 3; ++c) {
                            float v = only ? 0.0f : std::min(1.0f, pl[c] * (1.0f + lk * li[c]));
                            v = v + (gc[c] - v) * fq * 0.55f;                                      // the wash: flat paint
                            v = 1.0f - (1.0f - v) * (1.0f - gc[c] * gq);                            // the glow: screen
                            v = v + (kc[c] - v) * inkA;
                            v = v + (rc[c] - v) * stroke;
                            v = v + (cc[c] - v) * coreA;
                            const float ea = X.eA[i];
                            v = v + (kc[c] - v) * X.eInk[i] * P.inkAmt;
                            if (ea > 0.0f) v = v * (1.0f - ea) + std::min(1.0f, en[c]);              // drawn blast: over
                            else v = 1.0f - (1.0f - v) * (1.0f - std::min(1.0f, en[c]));            // sparks: screen
                            o[c] = std::min(1.0f, v);
                        }
                        const float ca = std::max({gq, fq * 0.55f, inkA, stroke, eA, X.eInk[i] * P.inkAmt});
                        a = a + ca * (1.0f - a);
                    } else if (out == O_LINES) {
                        for (int c = 0; c < 3; ++c) { float v = kc[c] * inkA; v = v + (rc[c] - v) * stroke; v = v + (cc[c] - v) * coreA; o[c] = v; }
                        a = std::max(inkA, stroke);
                    } else if (out == O_GLOW) {
                        for (int c = 0; c < 3; ++c) o[c] = 1.0f - (1.0f - gc[c] * fq * 0.55f) * (1.0f - gc[c] * gq);
                        a = std::max(gq, fq * 0.55f);
                    } else if (out == O_ENERGY) {
                        for (int c = 0; c < 3; ++c) o[c] = std::min(1.0f, en[c]);
                        a = eA;
                    } else if (out == O_LIGHT) {
                        for (int c = 0; c < 3; ++c) o[c] = std::min(1.0f, pl[c] * lk * li[c]);
                        a = pa;
                    } else {
                        const float mv = std::min(1.0f, std::max({stroke, inkA, gq * 0.5f, eA}));
                        o[0] = o[1] = o[2] = mv; a = mv;
                    }
                } else {
                    float hb[3]; haloAt(x, y, hb);
                    // a bright plate already sits near the top of the range: the wide halo and the
                    // light it casts would only flatten it to white, so they give way to the plate
                    const float pL = out == O_COMP ? lumf(pl[0], pl[1], pl[2]) : 0.0f;
                    const float give = 1.0f - 0.75f * smoothstepf(0.25f, 0.85f, pL);
                    float em[3];
                    for (int c = 0; c < 3; ++c) { li[c] *= give; em[c] = e[c] * (1.0f - 0.3f * (1.0f - give)) + en[c] + hb[c] * give; }
                    const float peak = std::max({em[0], em[1], em[2]});
                    if (peak > 0.85f) { const float spill = (peak - 0.85f) * 0.42f; for (float& v : em) v += spill; }
                    auto roll = [](float v) { return v < 0.80f ? v : 0.80f + 0.20f * (1.0f - std::exp(-(v - 0.80f) / 0.20f)); };
                    if (out == O_COMP) {
                        for (int c = 0; c < 3; ++c) {
                            float v = pl[c] * (1.0f + lk * li[c]) + 0.05f * lk * li[c] + em[c];
                            o[c] = roll(v);
                        }
                        if (addGrain) {
                            const float wgt = std::min(1.0f, (em[0] + em[1] + em[2]) * 4.0f) * P.grain;
                            const float sh = photo::grainNoise((uint32_t)x, (uint32_t)y, P.seed + (uint32_t)drawing);
                            for (int c = 0; c < 3; ++c) {
                                const float own = photo::grainNoise((uint32_t)x, (uint32_t)y, P.seed * 7u + 101u * (c + 1) + (uint32_t)drawing);
                                o[c] += wgt * grain.sigma[c] / 255.0f * (0.6f * sh + 0.8f * own);
                            }
                        }
                        a = pa + std::min(1.0f, peak) * (1.0f - pa);
                    } else if (out == O_ONLY) {
                        for (int c = 0; c < 3; ++c) o[c] = roll(em[c]);
                        a = std::min(1.0f, std::max({o[0], o[1], o[2]}));
                    } else if (out == O_LINES) {
                        for (int c = 0; c < 3; ++c) o[c] = roll(exposure * (C * (0.25f * (c == 0 ? ln.r : c == 1 ? ln.g : ln.b) + 0.78f * (c == 0 ? gl.r : c == 1 ? gl.g : gl.b)) + K * 0.5f * (c == 0 ? ln.r : c == 1 ? ln.g : ln.b) + Hh * 1.4f));
                        a = std::min(1.0f, std::max({o[0], o[1], o[2]}));
                    } else if (out == O_GLOW) {
                        for (int c = 0; c < 3; ++c) o[c] = roll(exposure * G * (c == 0 ? gl.r : c == 1 ? gl.g : gl.b) * glowK * 0.55f + hb[c]);
                        a = std::min(1.0f, std::max({o[0], o[1], o[2]}));
                    } else if (out == O_ENERGY) {
                        for (int c = 0; c < 3; ++c) o[c] = roll(en[c]);
                        a = std::min(1.0f, std::max({o[0], o[1], o[2]}));
                    } else if (out == O_LIGHT) {
                        for (int c = 0; c < 3; ++c) o[c] = std::min(1.0f, pl[c] * lk * li[c] + 0.05f * lk * li[c]);
                        a = pa;
                    } else {
                        const float mv = std::min(1.0f, std::max(C, Hh));
                        o[0] = o[1] = o[2] = mv; a = mv;
                    }
                }
                PF_Pixel& d = dp[x];
                d.alpha = to8(a);
                if (out == O_COMP && cel) {
                    d.red = to8(o[0]); d.green = to8(o[1]); d.blue = to8(o[2]);
                } else {
                    d.red = to8(o[0]); d.green = to8(o[1]); d.blue = to8(o[2]);
                }
            }
            // pixels beyond the common width/height of src and dst: copy through
            for (int x = W; x < dst.w; ++x) { if (x < src.w) dp[x] = sp[x]; else { PF_Pixel z = {0, 0, 0, 0}; dp[x] = z; } }
        }
    });
    // AE does not pre-fill the output: rows past the source get written too
    for (int y = H; y < dst.h; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = 0; x < dst.w; ++x) { if (y < src.h && x < src.w) dp[x] = src.row(y)[x]; else { PF_Pixel z = {0, 0, 0, 0}; dp[x] = z; } }
    }
}

} // namespace mc
} // namespace ztfx
