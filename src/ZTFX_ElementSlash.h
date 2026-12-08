/*
 * ZTFX_ElementSlash.h - an elemental sword slash, drawn as a swept 3D ribbon.
 *
 * WHAT THE REFERENCE SHOWS ("Flowing Waters", tests/plates/elementslash/ref_a.png).
 * The cut itself is a THIN sharp crescent. The water is not a glow around it: it is
 * a band of several water SHEETS flung outward off the blade path. Each sheet has a
 * clean edge where it leaves the blade and a broken, lacy, frothy edge on the far
 * side; fine flow lines run along it; lips curl over and peel off the outer edge;
 * that edge sheds droplets and spray. The point where the cut ends bursts into
 * spiky crown shards, and focus lines radiate behind the whole thing. ref_b adds
 * thrusts: a straight line with parallel speed lines and a burst at the tip.
 *
 * HOW IT IS BUILT.
 *   - A stroke is a path in a slash plane (Arc, Crescent, Thrust, Spin, X-Cross,
 *     Two-Point, or the trail of a followed point). The plane is tilted and rolled
 *     and every vertex is projected through the comp camera (ZTFX_CamAE), so a cut
 *     seen edge-on collapses to a line and a tilted one foreshortens.
 *   - Every point along the path knows WHEN the blade passed it (its age). Sheets
 *     are born at zero width where the blade is and widen as they age, curls grow
 *     with age, droplets are shed at the moment and place they are cut. That single
 *     idea gives the thin head and the wide wake behind it.
 *   - The ribbon is rasterised as projected quads; each pixel gets (u along, d
 *     across) and the element's band shader decides everything analytically:
 *     layered sheets, edges, lace, flow lines, normals, thickness.
 *   - Two looks per element. 2D Cel: flat fills, ink outline, held drawings
 *     (On 2s), boil per drawing. Real: water and blood are Fresnel-lit sheets that
 *     refract the plate (offsets accumulate through layers and are resolved once,
 *     with absorption), lit by the plate around them (photo::Surround); fire is
 *     black-body emission with exposure roll-off and two glows; sparks are
 *     black-body streaks; every emitter blooms.
 *   - Passes: Core, Body, Spray, Glow, or All. Each draw call is tagged.
 *
 * Deterministic: a pure function of (Params, progress, held-drawing index).
 * Resolution independent: user sizes arrive in buffer px; internal sizes are
 * multiples of P.px (= buffer height / 1080) or of the sheet width.
 */
#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"
#include "practical_particles/photo.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace ztfx {
namespace eslash {

namespace photo = ::ztfx::practical::photo;

enum Element { EL_WATER = 0, EL_FIRE, EL_WIND, EL_LIGHTNING, EL_ICE, EL_LIGHT, EL_DARK,
               EL_BLOOD, EL_INK, EL_PETAL, EL_COUNT };
enum Look    { LOOK_CEL = 0, LOOK_REAL = 1 };
enum Shape   { SH_ARC = 0, SH_CRESCENT, SH_THRUST, SH_SPIN, SH_XCROSS, SH_TWOPOINT, SH_FOLLOW, SH_COUNT };
enum Output  { OUT_ALL = 0, OUT_CORE, OUT_BODY, OUT_SPRAY, OUT_GLOW };
enum Side    { SIDE_OUT = 0, SIDE_IN, SIDE_BOTH };
enum Pass    { P_CORE = 1, P_BODY = 2, P_SPRAY = 4 };

inline const char* elementName(int e) {
    static const char* n[] = { "Water", "Fire", "Wind", "Lightning", "Ice", "Light", "Dark",
                               "Blood", "Ink", "Petal" };
    return (e >= 0 && e < EL_COUNT) ? n[e] : "?";
}
inline const char* shapeName(int s) {
    static const char* n[] = { "Arc", "Crescent", "Thrust", "Spin", "X-Cross", "Two-Point", "Follow" };
    return (s >= 0 && s < SH_COUNT) ? n[s] : "?";
}

struct Params {
    int   element = EL_WATER, look = LOOK_REAL, shape = SH_ARC, output = OUT_ALL;
    bool  effectOnly = false;
    float cx = 960, cy = 540, z = 0;          // pivot, buffer px; z = depth offset (px)
    float size = 380;                         // radius / reach, buffer px
    float angleDeg = 0, spanDeg = 150, tiltDeg = 0;
    float ax = 520, ay = 760, bx = 1400, by = 360, bend = 0.25f;   // Two-Point
    std::vector<float> follow;                // Follow: x,y pairs, OLDEST first, buffer px
    float followSeconds = 0.33f;              // time covered by `follow`
    float progress = 0.5f;                    // 0..1 through the whole event
    float duration = 0.8f;                    // seconds the event lasts (physics clock)
    float linger = 0.4f;                      // 0..1 share of the after-strike time it holds
    float holdRate = 12;                      // Cel: drawings per second (24 fps on 2s = 12)
    float sheetWidth = 120, coreWidth = 6;    // buffer px
    int   side = SIDE_OUT;
    int   layers = 4;                         // 1..6 sheets
    float curls = 1, droplets = 1, mist = 1, impact = 1, speedLines = 1, glow = 1, detail = 1;
    float tint[3] = { 1, 1, 1 }; float tintAmt = 0;
    float exposure = 1, refraction = 1, opacity = 1;
    uint32_t seed = 1;
    float px = 1;                             // internal pixel scale: buffer height / 1080
    CamAE cam;                                // set with neutralCam() when there is none
};

// A camera that renders the layer plane 1:1 (the no-camera case, and the harness).
inline CamAE neutralCam(int w, int h, float px) {
    const float id[3] = { 0, 0, 0 };
    return buildCamAE((float)w, (float)h, (float)w, (float)h, 1.0f, 1.0f, false,
                      0, 0, 0, id, id, id, 0.0f, 1778.0f * px);
}

/* =================================================================== noise */
namespace nz {
inline uint32_t hh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
inline float h01(uint32_t x) { return (hh(x) & 0xffffffu) / 16777216.0f; }
inline float hs(uint32_t s, uint32_t i) { return h01(hh(s * 0x9E3779B9u + 0x632BE5ABu) ^ (i * 0x85EBCA6Bu + 0x1b873593u)); }
inline float lat(int x, int y, uint32_t s) {
    return h01((uint32_t)x * 0x8da6b343u ^ (uint32_t)y * 0xd8163841u ^ s * 0xcb1ab31fu);
}
inline float q5(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }
inline float vn(float x, float y, uint32_t s) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = (int)fx, iy = (int)fy;
    const float u = q5(x - fx), v = q5(y - fy);
    const float a = lat(ix, iy, s), b = lat(ix + 1, iy, s), c = lat(ix, iy + 1, s), d = lat(ix + 1, iy + 1, s);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}
inline float fbm(float x, float y, uint32_t s, int oct = 3) {
    float a = 0.5f, t = 0, n = 0;
    for (int i = 0; i < oct; ++i) { t += a * vn(x, y, s + (uint32_t)i * 1013u); n += a; x = x * 2.03f + 17.1f; y = y * 2.03f - 9.7f; a *= 0.5f; }
    return t / n;
}
inline float vn1(float x, uint32_t s) { return vn(x, 0.37f, s); }
// Cellular noise: distance to nearest and second-nearest feature point, cell id.
inline void worley(float x, float y, uint32_t s, float& f1, float& f2, uint32_t& id) {
    const int ix = (int)std::floor(x), iy = (int)std::floor(y);
    f1 = 9; f2 = 9; id = 0;
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        const int cx = ix + i, cy = iy + j;
        const uint32_t cid = (uint32_t)cx * 73856093u ^ (uint32_t)cy * 19349663u ^ s * 83492791u;
        const float px = cx + h01(cid), py = cy + h01(cid ^ 0x5bd1e995u);
        const float d = (px - x) * (px - x) + (py - y) * (py - y);
        if (d < f1) { f2 = f1; f1 = d; id = cid; } else if (d < f2) f2 = d;
    }
    f1 = std::sqrt(f1); f2 = std::sqrt(f2);
}
} // namespace nz

inline float sat(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline float aa(float px) { return sat(px + 0.5f); }          // coverage from a signed distance in px
inline float smooth01(float a, float b, float x) { const float t = sat((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }

/* ================================================================ 3D bits */
struct V3 { float x = 0, y = 0, z = 0; V3() {} V3(float a, float b, float c) : x(a), y(b), z(c) {} };
inline V3 operator+(V3 a, V3 b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(V3 a, V3 b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator*(V3 a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
inline float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross3(V3 a, V3 b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
inline V3 norm3(V3 a) { const float l = std::sqrt(dot3(a, a)); return l > 1e-8f ? a * (1.0f / l) : V3(1, 0, 0); }

/* =========================================================== element style */
enum Kind { K_LIQUID, K_FLAME, K_AIR, K_BOLT, K_CRYSTAL, K_LIGHT, K_SMOKE, K_BLOOD, K_INK, K_SILK };
enum PKind { PK_DROP, PK_EMBER, PK_DUST, PK_ZAP, PK_SHARD, PK_STAR, PK_MOTE, PK_BLOOD, PK_SPLAT, PK_PETAL };

struct Style {
    int kind, pk;
    float base[3], mid[3], deep[3], ink[3], hi[3];   // cel palette
    float emit[3];                                   // real emission colour
    float absorb[3];                                 // real liquid absorption per px of thickness
    float width, rough, curls, drops, mist, gravity, glow, refract, lines;
    float sheetAlpha;                                // cel/real body opacity scale
};

inline Style styleFor(int e) {
    Style s{};
    auto set3 = [](float* d, float r, float g, float b) { d[0] = r; d[1] = g; d[2] = b; };
    s.width = 1; s.rough = 1; s.curls = 1; s.drops = 1; s.mist = 1; s.gravity = 1; s.glow = 0.5f;
    s.refract = 1; s.lines = 1; s.sheetAlpha = 1;
    set3(s.hi, 1, 1, 1); set3(s.absorb, 0, 0, 0);
    switch (e) {
    default:
    case EL_WATER:
        s.kind = K_LIQUID; s.pk = PK_DROP;
        set3(s.base, .90f, .97f, 1.f); set3(s.mid, .56f, .83f, .97f); set3(s.deep, .20f, .52f, .86f);
        set3(s.ink, .04f, .15f, .36f); set3(s.emit, .55f, .85f, 1.f); set3(s.absorb, .0040f, .0013f, .0008f);
        s.glow = 0.25f; break;
    case EL_FIRE:
        s.kind = K_FLAME; s.pk = PK_EMBER; s.gravity = -0.35f; s.curls = 0.8f; s.glow = 1.0f; s.width = 1.05f;
        set3(s.base, 1.f, .95f, .62f); set3(s.mid, 1.f, .62f, .14f); set3(s.deep, .90f, .22f, .07f);
        set3(s.ink, .38f, .04f, .02f); set3(s.hi, 1, 1, .9f); set3(s.emit, 1.f, .55f, .18f); break;
    case EL_WIND:
        s.kind = K_AIR; s.pk = PK_DUST; s.gravity = 0.05f; s.curls = 1.4f; s.drops = 0.6f; s.mist = 0.3f;
        s.glow = 0.15f; s.width = 1.1f;
        set3(s.base, .96f, 1.f, .98f); set3(s.mid, .74f, .94f, .88f); set3(s.deep, .44f, .78f, .70f);
        set3(s.ink, .16f, .40f, .38f); set3(s.emit, .85f, 1.f, .95f); break;
    case EL_LIGHTNING:
        s.kind = K_BOLT; s.pk = PK_ZAP; s.gravity = 0.2f; s.curls = 0; s.glow = 1.2f; s.width = 0.8f;
        set3(s.base, .93f, .97f, 1.f); set3(s.mid, .55f, .80f, 1.f); set3(s.deep, .45f, .38f, 1.f);
        set3(s.ink, .12f, .08f, .42f); set3(s.emit, .55f, .72f, 1.f); break;
    case EL_ICE:
        s.kind = K_CRYSTAL; s.pk = PK_SHARD; s.curls = 0.35f; s.glow = 0.35f;
        set3(s.base, .90f, .98f, 1.f); set3(s.mid, .60f, .86f, .99f); set3(s.deep, .26f, .56f, .88f);
        set3(s.ink, .06f, .20f, .44f); set3(s.emit, .7f, .9f, 1.f); set3(s.absorb, .0030f, .0010f, .0004f); break;
    case EL_LIGHT:
        s.kind = K_LIGHT; s.pk = PK_STAR; s.gravity = -0.05f; s.curls = 0.7f; s.glow = 1.3f;
        set3(s.base, 1.f, .98f, .86f); set3(s.mid, 1.f, .86f, .46f); set3(s.deep, .96f, .63f, .20f);
        set3(s.ink, .55f, .30f, .05f); set3(s.emit, 1.f, .86f, .55f); break;
    case EL_DARK:
        s.kind = K_SMOKE; s.pk = PK_MOTE; s.gravity = -0.12f; s.curls = 1.2f; s.glow = 0.6f; s.width = 1.1f;
        set3(s.base, .09f, .04f, .14f); set3(s.mid, .26f, .08f, .40f); set3(s.deep, .66f, .28f, 1.f);
        set3(s.ink, 0, 0, 0); set3(s.hi, .92f, .80f, 1.f); set3(s.emit, .62f, .25f, 1.f); break;
    case EL_BLOOD:
        s.kind = K_BLOOD; s.pk = PK_BLOOD; s.gravity = 1.3f; s.curls = 0.7f; s.glow = 0.1f; s.width = 0.85f;
        set3(s.base, .78f, .05f, .08f); set3(s.mid, .50f, .01f, .04f); set3(s.deep, .26f, 0, .02f);
        set3(s.ink, .10f, 0, .01f); set3(s.hi, 1, .78f, .78f); set3(s.emit, .8f, .1f, .1f);
        set3(s.absorb, .0025f, .060f, .052f); break;
    case EL_INK:
        s.kind = K_INK; s.pk = PK_SPLAT; s.gravity = 0.9f; s.curls = 0.5f; s.glow = 0; s.mist = 0.4f;
        set3(s.base, .05f, .05f, .06f); set3(s.mid, .13f, .13f, .15f); set3(s.deep, 0, 0, 0);
        set3(s.ink, 0, 0, 0); set3(s.hi, .55f, .55f, .60f); set3(s.emit, 0, 0, 0); break;
    case EL_PETAL:
        s.kind = K_SILK; s.pk = PK_PETAL; s.gravity = 0.12f; s.curls = 1.0f; s.glow = 0.2f; s.mist = 0.5f;
        set3(s.base, 1.f, .86f, .91f); set3(s.mid, .97f, .64f, .76f); set3(s.deep, .86f, .40f, .57f);
        set3(s.ink, .46f, .12f, .26f); set3(s.emit, 1.f, .7f, .8f); break;
    }
    return s;
}

/* ================================================================= films */
// Everything is drawn into float films over the bounding box of the effect, then
// resolved over the plate ONCE. c = premultiplied reflected/painted colour + cover,
// e = emitted light (1 = white, unbounded), r = refraction offset (px) + thickness.
struct Film {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<float> c, e, r;
    std::vector<int> stamp;
    bool emitted = false, refracted = false;
    void reset(int X0, int Y0, int W, int H) {
        x0 = X0; y0 = Y0; w = std::max(0, W); h = std::max(0, H);
        const size_t n = (size_t)w * h;
        c.assign(n * 4, 0.f); e.assign(n * 3, 0.f); r.assign(n * 3, 0.f); stamp.assign(n, 0);
        emitted = refracted = false;
    }
    inline bool in(int x, int y) const { return x >= x0 && y >= y0 && x < x0 + w && y < y0 + h; }
    inline size_t at(int x, int y) const { return (size_t)(y - y0) * w + (x - x0); }
    inline void over(int x, int y, float R, float G, float B, float a) {
        if (a <= 0.f || !in(x, y)) return;
        a = std::min(a, 1.f);
        float* p = &c[at(x, y) * 4]; const float k = 1 - a;
        p[0] = R * a + p[0] * k; p[1] = G * a + p[1] * k; p[2] = B * a + p[2] * k; p[3] = a + p[3] * k;
    }
    inline void add(int x, int y, float R, float G, float B) {
        if (!in(x, y) || (R <= 0 && G <= 0 && B <= 0)) return;
        float* p = &e[at(x, y) * 3]; p[0] += R; p[1] += G; p[2] += B; emitted = true;
    }
    inline void refract(int x, int y, float dx, float dy, float tau) {
        if (!in(x, y)) return;
        float* p = &r[at(x, y) * 3]; p[0] += dx; p[1] += dy; p[2] += tau; refracted = true;
    }
};

/* ============================================================ the context */
struct Ctx {
    const Params& P;
    Style S;
    Film F;
    const Img* plate = nullptr;
    photo::Surround env;
    int W = 0, H = 0;
    bool cel = false;
    int wantMask = 7;              // which passes reach the film
    int stampId = 0;
    float tau = 0;                 // seconds into the event
    float A = 0, Sk = 0, Td = 0, D = 1;   // anticipation, strike length, dissolve start, duration
    float boil = 0;                // cel: noise offset per held drawing
    uint32_t seed = 1;
    float px = 1;
    float col[3][3];               // tinted palette rows used by both looks: base, mid, deep
    Ctx(const Params& p) : P(p) {}
    bool want(int pass) const { return (wantMask & pass) != 0; }
};

inline void tinted(const Ctx& C, const float* in, float* out) {
    const float t = C.P.tintAmt;
    for (int k = 0; k < 3; ++k) {
        // tint multiplies toward the chosen colour, keeping the drawing's value structure
        const float lum = 0.3f * in[0] + 0.59f * in[1] + 0.11f * in[2];
        const float target = lum * C.P.tint[k] * 1.35f;
        out[k] = mixf(in[k], std::min(1.f, target), t);
    }
}

/* ============================================================ rasteriser */
// A strip vertex: screen centre, screen side vector per unit of d (px per px-at-rest),
// envelope (px at rest) on each side, and the stroke parameters it carries.
struct SV {
    float x = 0, y = 0, sx = 0, sy = 0, eIn = 0, eOut = 0;
    float u = 0, l = 0, depth = 0, aux = 0;
    bool ok = false;
};
struct Frag {
    int x, y;
    float u, l, d, k, aux, t;       // along, arc length, across (px at rest), px per unit, extra, seg t
    float tx, ty, nx, ny;           // screen unit tangent and side direction
    float depth;
};

inline bool invBilinear(float px, float py, const SV& A, const SV& B, float Cx, float Cy,
                        float Dx, float Dy, float Ax, float Ay, float Bx, float By, float& s, float& t) {
    (void)A; (void)B;
    const float ex = Bx - Ax, ey = By - Ay, fx = Dx - Ax, fy = Dy - Ay;
    const float gx = Ax - Bx + Cx - Dx, gy = Ay - By + Cy - Dy;
    const float hx = px - Ax, hy = py - Ay;
    auto cr = [](float a, float b, float c, float d) { return a * d - b * c; };
    const float k2 = cr(gx, gy, fx, fy);
    const float k1 = cr(ex, ey, fx, fy) + cr(hx, hy, gx, gy);
    const float k0 = cr(hx, hy, ex, ey);
    auto solveU = [&](float v, float& u) {
        const float dx = ex + gx * v, dy = ey + gy * v;
        if (std::fabs(dx) > std::fabs(dy)) { if (std::fabs(dx) < 1e-9f) return false; u = (hx - fx * v) / dx; }
        else { if (std::fabs(dy) < 1e-9f) return false; u = (hy - fy * v) / dy; }
        return true;
    };
    if (std::fabs(k2) < 1e-6f * (std::fabs(k1) + 1e-6f)) {
        if (std::fabs(k1) < 1e-9f) return false;
        t = -k0 / k1;
        return solveU(t, s);
    }
    float w = k1 * k1 - 4 * k0 * k2;
    if (w < 0) return false;
    w = std::sqrt(w);
    const float ik2 = 0.5f / k2;
    float v = (-k1 - w) * ik2, u = 0;
    if (solveU(v, u) && u >= -0.01f && u <= 1.01f && v >= -0.01f && v <= 1.01f) { s = u; t = v; return true; }
    v = (-k1 + w) * ik2;
    if (!solveU(v, u)) return false;
    s = u; t = v; return true;
}

// depthSel: 0 = all segments, +1 = only those behind depthRef, -1 = only in front.
template <class Shade>
inline void strip(Ctx& C, const std::vector<SV>& v, Shade&& shade, int depthSel = 0, float depthRef = 0) {
    Film& F = C.F;
    if (v.size() < 2 || F.w <= 0) return;
    const int id = ++C.stampId;
    for (size_t i = 0; i + 1 < v.size(); ++i) {
        const SV& a = v[i]; const SV& b = v[i + 1];
        if (!a.ok || !b.ok) continue;
        if (depthSel != 0) {
            const float md = 0.5f * (a.depth + b.depth) - depthRef;
            if ((depthSel > 0) != (md > 0)) continue;
        }
        const float Ax = a.x - a.sx * a.eIn, Ay = a.y - a.sy * a.eIn;
        const float Bx = b.x - b.sx * b.eIn, By = b.y - b.sy * b.eIn;
        const float Cx = b.x + b.sx * b.eOut, Cy = b.y + b.sy * b.eOut;
        const float Dx = a.x + a.sx * a.eOut, Dy = a.y + a.sy * a.eOut;
        int x0 = (int)std::floor(std::min(std::min(Ax, Bx), std::min(Cx, Dx))) - 1;
        int x1 = (int)std::ceil(std::max(std::max(Ax, Bx), std::max(Cx, Dx))) + 1;
        int y0 = (int)std::floor(std::min(std::min(Ay, By), std::min(Cy, Dy))) - 1;
        int y1 = (int)std::ceil(std::max(std::max(Ay, By), std::max(Cy, Dy))) + 1;
        x0 = std::max(x0, F.x0); y0 = std::max(y0, F.y0);
        x1 = std::min(x1, F.x0 + F.w - 1); y1 = std::min(y1, F.y0 + F.h - 1);
        if (x0 > x1 || y0 > y1) continue;
        float tx = b.x - a.x, ty = b.y - a.y;
        const float tl = std::sqrt(tx * tx + ty * ty);
        if (tl > 1e-6f) { tx /= tl; ty /= tl; } else { tx = 1; ty = 0; }
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                float s, t;
                if (!invBilinear(x + 0.5f, y + 0.5f, a, b, Cx, Cy, Dx, Dy, Ax, Ay, Bx, By, s, t)) continue;
                if (s < -0.002f || s > 1.002f || t < -0.002f || t > 1.002f) continue;
                const size_t si = F.at(x, y);
                if (F.stamp[si] == id) continue;
                F.stamp[si] = id;
                s = sat(s); t = sat(t);
                Frag f;
                f.x = x; f.y = y; f.t = s;
                f.u = mixf(a.u, b.u, s); f.l = mixf(a.l, b.l, s); f.aux = mixf(a.aux, b.aux, s);
                const float ein = mixf(a.eIn, b.eIn, s), eout = mixf(a.eOut, b.eOut, s);
                f.d = -ein + t * (ein + eout);
                const float sx = mixf(a.sx, b.sx, s), sy = mixf(a.sy, b.sy, s);
                const float k = std::sqrt(sx * sx + sy * sy);
                f.k = std::max(k, 1e-3f);
                f.nx = sx / f.k; f.ny = sy / f.k;
                f.tx = tx; f.ty = ty;
                f.depth = mixf(a.depth, b.depth, s);
                shade(f);
            }
        }
    }
}

/* ================================================================ paths */
struct Stroke {
    int type = SH_ARC;
    float t0 = 0;                   // start offset (s)
    uint32_t seed = 1;
    bool flat = false;              // plane = the screen (Two-Point / Follow)
    float sideSign = 1;             // which way is "outward" for straight strokes
    // analytic parameters, plane coords (px at rest)
    float R = 380, span = 150, ell = 1, a0x = 0, a0y = 0, a1x = 0, a1y = 0, cmx = 0, cmy = 0;
    std::vector<float> poly;        // Follow: x,y pairs
    // derived
    std::vector<float> lt;          // arc length table, 257 entries
    float L = 1;                    // total length (px at rest)
    float widthMul = 1;
    bool impactEnd = true;
};

struct PathPt { float a, b, ta, tb, sa, sb; };   // plane point, unit tangent, unit outward side

inline PathPt pathAt(const Stroke& s, float u) {
    PathPt p{};
    const float D2R = 3.14159265f / 180.f;
    auto finish = [&](float ta, float tb) {
        float l = std::sqrt(ta * ta + tb * tb); if (l < 1e-8f) { ta = 1; tb = 0; l = 1; }
        p.ta = ta / l; p.tb = tb / l;
    };
    switch (s.type) {
    case SH_ARC: case SH_CRESCENT: case SH_SPIN: {
        const float th = (-90.f - s.span * 0.5f + s.span * u) * D2R;
        const float grow = s.type == SH_SPIN ? (0.80f + 0.24f * u) : 1.0f;
        const float rx = s.R * grow, ry = s.R * grow * s.ell;
        p.a = rx * std::cos(th); p.b = ry * std::sin(th);
        finish(-rx * std::sin(th) + (s.type == SH_SPIN ? 0.24f * s.R * std::cos(th) / (s.span * D2R) : 0.f),
               ry * std::cos(th) + (s.type == SH_SPIN ? 0.24f * s.R * s.ell * std::sin(th) / (s.span * D2R) : 0.f));
        // outward = away from the curve centre (ellipse normal)
        float na = std::cos(th) / std::max(1e-3f, rx), nb = std::sin(th) / std::max(1e-3f, ry);
        const float nl = std::sqrt(na * na + nb * nb); p.sa = na / nl; p.sb = nb / nl;
        return p;
    }
    case SH_FOLLOW: {
        const int n = (int)s.poly.size() / 2;
        if (n < 2) { p.a = n ? s.poly[0] : 0; p.b = n ? s.poly[1] : 0; p.ta = 1; p.sb = -1; return p; }
        const float f = sat(u) * (n - 1);
        const int i = std::min(n - 2, (int)f); const float k = f - i;
        auto P = [&](int j, float& x, float& y) { j = std::max(0, std::min(n - 1, j)); x = s.poly[j * 2]; y = s.poly[j * 2 + 1]; };
        float x0, y0, x1, y1, x2, y2, x3, y3;
        P(i - 1, x0, y0); P(i, x1, y1); P(i + 1, x2, y2); P(i + 2, x3, y3);
        // Catmull-Rom through the samples
        auto cr = [&](float a, float b, float c, float d, float t) {
            return 0.5f * ((2 * b) + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (-a + 3 * b - 3 * c + d) * t * t * t);
        };
        auto dcr = [&](float a, float b, float c, float d, float t) {
            return 0.5f * ((-a + c) + 2 * (2 * a - 5 * b + 4 * c - d) * t + 3 * (-a + 3 * b - 3 * c + d) * t * t);
        };
        p.a = cr(x0, x1, x2, x3, k); p.b = cr(y0, y1, y2, y3, k);
        finish(dcr(x0, x1, x2, x3, k), dcr(y0, y1, y2, y3, k));
        p.sa = -p.tb * s.sideSign; p.sb = p.ta * s.sideSign;
        return p;
    }
    default: {   // quadratic bezier: Thrust, X-Cross, Two-Point
        const float m = 1 - u;
        p.a = m * m * s.a0x + 2 * m * u * s.cmx + u * u * s.a1x;
        p.b = m * m * s.a0y + 2 * m * u * s.cmy + u * u * s.a1y;
        finish(2 * m * (s.cmx - s.a0x) + 2 * u * (s.a1x - s.cmx), 2 * m * (s.cmy - s.a0y) + 2 * u * (s.a1y - s.cmy));
        p.sa = -p.tb * s.sideSign; p.sb = p.ta * s.sideSign;
        return p;
    }
    }
}

inline void buildLengths(Stroke& s) {
    s.lt.assign(257, 0.f);
    PathPt prev = pathAt(s, 0);
    for (int i = 1; i <= 256; ++i) {
        PathPt q = pathAt(s, i / 256.f);
        s.lt[i] = s.lt[i - 1] + std::sqrt((q.a - prev.a) * (q.a - prev.a) + (q.b - prev.b) * (q.b - prev.b));
        prev = q;
    }
    s.L = std::max(1.f, s.lt[256]);
}
inline float lenAt(const Stroke& s, float u) {
    const float f = sat(u) * 256; const int i = std::min(255, (int)f);
    return mixf(s.lt[i], s.lt[i + 1], f - i);
}

// The slash plane: e0/e1 span it, nrm faces the viewer at rest.
struct Plane3 { V3 pivot, e0, e1, nrm; float wpp = 1; };

inline Plane3 makePlane(const Params& P) {
    Plane3 pl;
    const float D2R = 3.14159265f / 180.f;
    const float tilt = P.tiltDeg * D2R, roll = P.angleDeg * D2R;
    V3 a(1, 0, 0), b(0, std::cos(tilt), std::sin(tilt));
    auto rotZ = [&](V3 v) { return V3(v.x * std::cos(roll) - v.y * std::sin(roll), v.x * std::sin(roll) + v.y * std::cos(roll), v.z); };
    pl.e0 = norm3(rotZ(a)); pl.e1 = norm3(rotZ(b)); pl.nrm = norm3(cross3(pl.e0, pl.e1));
    const CamAE& cam = P.cam;
    const float Dd = std::max(1.0f, cam.dist + P.z);
    const float k = Dd / cam.dist;
    pl.wpp = k;
    pl.pivot = V3(cam.cx + (P.cx - cam.cx) * k, cam.cy + (P.cy - cam.cy) * k, Dd - cam.dist);
    return pl;
}

inline V3 toWorld(const Ctx& C, const Plane3& pl, const Stroke& s, float a, float b, float c) {
    if (s.flat) {
        const CamAE& cam = C.P.cam;
        const float Dd = std::max(1.0f, cam.dist + C.P.z + c);
        const float k = Dd / cam.dist;
        return V3(cam.cx + (a - cam.cx) * k, cam.cy + (b - cam.cy) * k, Dd - cam.dist);
    }
    return pl.pivot + (pl.e0 * a + pl.e1 * b + pl.nrm * c) * pl.wpp;
}
inline bool proj(const Ctx& C, V3 w, float& x, float& y, float& depth) {
    return C.P.cam.project(w.x, w.y, w.z, x, y, depth);
}

/* =============================================================== timing */
inline float easeOut3(float x) { x = sat(x); const float m = 1 - x; return 1 - m * m * m; }
inline float headAt(const Ctx& C, const Stroke& s) {
    if (s.type == SH_FOLLOW) return 1;
    return easeOut3((C.tau - s.t0 - C.A) / C.Sk);
}
inline float cutTime(const Ctx& C, const Stroke& s, float u) {
    return s.t0 + C.A + C.Sk * (1 - std::cbrt(std::max(0.f, 1 - u)));
}
inline float ageAt(const Ctx& C, const Stroke& s, float u) {
    if (s.type == SH_FOLLOW) return (1 - u) * C.P.followSeconds;
    return C.tau - cutTime(C, s, u);
}
inline float dissolveOf(const Ctx& C, const Stroke& s) {
    if (s.type == SH_FOLLOW) return 0;
    return sat((C.tau - s.t0 - C.Td) / std::max(1e-3f, C.D - C.Td));
}

// Sheet width (px at rest) at u, for the age it has. Born at zero at the blade.
inline float sheetWidthAt(const Ctx& C, const Stroke& s, float u, float age) {
    if (age <= 0) return 0;
    float prof = 1;
    switch (s.type) {
    case SH_CRESCENT: prof = 0.25f + 0.95f * std::pow(std::sin(3.14159265f * sat(u)), 0.9f); break;
    case SH_THRUST:   prof = 0.30f + 0.70f * std::pow(1 - sat(u), 0.8f); break;
    case SH_XCROSS:   prof = 0.35f + 0.75f * std::sin(3.14159265f * sat(u)); break;
    default: break;
    }
    const float grow = (1 - std::exp(-age / 0.05f)) * (1 + 0.45f * std::min(age, C.D) / C.D);
    const float tailTaper = std::pow(smooth01(0.f, 0.22f, u), 0.8f);
    return C.P.sheetWidth * C.S.width * s.widthMul * prof * grow * tailTaper;
}

/* ===================================================== shading: liquids */
// Light reflected by a surface with normal N (screen space, z toward the viewer),
// in the scene of the plate: env reflection + a broad sky + a key light glint.
struct Lit { float refl[3]; float F; float spec; };
inline Lit lightSurface(const Ctx& C, int x, int y, float nx, float ny, float nzz, float f0, float shine) {
    Lit L{};
    const float il = 1.f / std::sqrt(std::max(1e-8f, nx * nx + ny * ny + nzz * nzz));
    nx *= il; ny *= il; nzz *= il;
    const float facing = sat(nzz);
    const float m = 1 - facing, m2 = m * m;
    L.F = f0 + (1 - f0) * m2 * m2 * m;
    // reflection direction for a view straight down -z: R = 2 nz N - (0,0,1)
    const float rx = 2 * nzz * nx, ry = 2 * nzz * ny, rz = 2 * nzz * nzz - 1;
    float e[3];
    C.env.at((x + 0.5f) / C.W + rx * 0.22f, (y + 0.5f) / C.H - 0.10f + ry * 0.22f, e);
    const float sky = 0.5f + 0.5f * sat(-ry * 1.4f + 0.2f);
    // key light up-left-front
    const float lx = -0.45f, ly = -0.70f, lz = 0.55f;
    const float rl = std::max(0.f, rx * lx + ry * ly + rz * lz);
    const float key = std::pow(rl, shine) * 5.0f + std::pow(rl, shine * 0.15f) * 0.35f;
    const float bank = 1.f / (1.f + 30.f * (ry + 0.35f) * (ry + 0.35f) + 2.f * (rx - 0.2f) * (rx - 0.2f));
    const float lift = 0.12f + 0.62f * C.env.key;
    for (int k = 0; k < 3; ++k) L.refl[k] = (e[k] / 255.f) * 0.85f + lift * (0.45f * sky + 0.9f * bank * bank);
    L.spec = key * (0.35f + 0.85f * C.env.key);
    return L;
}

// Water / blood / ice body: reflection over + refraction offsets + glints as light.
inline void liquidPixel(Ctx& C, int x, int y, float nx, float ny, float nzz, float thick, float cov,
                        float refrK, float f0, float shine, float bodyTint, bool opaqueBody) {
    if (cov <= 0.002f) return;
    Lit L = lightSurface(C, x, y, nx, ny, nzz, f0, shine);
    const float il = 1.f / std::sqrt(std::max(1e-8f, nx * nx + ny * ny + nzz * nzz));
    const float sn = C.P.refraction * C.S.refract * refrK;
    if (!opaqueBody) {
        if (!C.P.effectOnly) C.F.refract(x, y, nx * il * thick * sn * cov, ny * il * thick * sn * cov, thick * cov);
        // the sheet is seen as reflection (Fresnel) plus a faint scattering body
        float a = cov * std::min(1.f, L.F + 0.04f + (C.P.effectOnly ? 0.16f : 0.0f));
        const float* b = C.col[0];
        float col[3];
        for (int k = 0; k < 3; ++k) col[k] = (L.refl[k] * L.F + b[k] * 0.06f * bodyTint) / std::max(0.05f, L.F + 0.04f + (C.P.effectOnly ? 0.16f : 0.f));
        C.F.over(x, y, std::min(col[0], 1.5f), std::min(col[1], 1.5f), std::min(col[2], 1.5f), a);
    } else {
        // blood: a dense liquid, its own colour under a glossy coat
        const float* b = C.col[0]; const float* m = C.col[1];
        const float depth = sat(thick / std::max(4.f, 0.24f * C.P.sheetWidth));
        float col[3];
        for (int k = 0; k < 3; ++k) {
            const float body = mixf(b[k], m[k], depth) * (0.35f + 0.65f * C.env.key + 0.2f) * (0.6f + 0.4f * (1 - depth));
            col[k] = body * (1 - L.F) + L.refl[k] * L.F;
        }
        C.F.over(x, y, col[0], col[1], col[2], cov);
        if (!C.P.effectOnly) C.F.refract(x, y, nx * il * thick * sn * 0.3f * cov, ny * il * thick * sn * 0.3f * cov, 0);
    }
    if (L.spec > 0.01f) {
        const float g = L.spec * cov * C.P.exposure * (opaqueBody ? 1.6f : 1.f);
        C.F.add(x, y, g * 1.0f, g * 0.99f, g * 0.97f);
    }
}

/* ============================================== band shading per element */
// One band sample: a point inside a sheet layer, a curl tube or an impact spike.
struct Band {
    int x, y;
    float s;        // 0 = inner (blade) edge .. 1 = outer edge
    float cov;      // antialiased coverage of the band
    float l;        // flow coordinate, px at rest
    float W;        // band width, px at rest
    float k;        // screen px per px at rest
    float pxOut;    // distance to the outer edge, screen px (>0 inside)
    float pxIn;     // distance to the inner edge, screen px (>0 inside)
    float age;      // seconds since cut
    float erode;    // dissolve 0..1
    int layer;
    uint32_t seed;
    float nx, ny, tx, ty;   // screen side / tangent
    float tube;     // 1 = round tube profile (curl/spike), 0 = flat sheet
    float fade;     // overall alpha
    float along;    // 0 = oldest end of the stroke .. 1 = the blade
};

// Thickness across a band (px at rest), and its slope for normals.
inline float bandHeight(const Ctx& C, const Band& b, float s, float l) {
    const float lens = std::sqrt(std::max(0.f, 1 - (2 * s - 1) * (2 * s - 1)));
    const float flow = C.cel ? 0.f : C.tau * 0.9f * C.P.sheetWidth;
    const float rip = nz::vn((l + flow) / (2.2f * b.W + 1), s * 9.0f + b.layer * 3.1f, b.seed) - 0.5f;
    const float fine = nz::vn((l + flow) / (0.35f * b.W + 1), s * 19.0f, b.seed + 77u) - 0.5f;
    return b.W * (0.20f * lens + 0.11f * rip * C.P.detail + 0.03f * fine * C.P.detail) * (0.6f + 0.4f * b.tube);
}

inline void bandNormal(const Ctx& C, const Band& b, float& nx, float& ny, float& nzz, float& h) {
    const float eps = 0.02f;
    h = bandHeight(C, b, b.s, b.l);
    const float hs1 = bandHeight(C, b, std::min(1.f, b.s + eps), b.l), hs0 = bandHeight(C, b, std::max(0.f, b.s - eps), b.l);
    const float el = 0.03f * b.W + 1;
    const float hl1 = bandHeight(C, b, b.s, b.l + el), hl0 = bandHeight(C, b, b.s, b.l - el);
    const float ds = (hs1 - hs0) / (2 * eps * std::max(1.f, b.W));   // dh/d(across), dimensionless
    const float dl = (hl1 - hl0) / (2 * el);
    // gradient in screen space: across = side dir, along = tangent dir
    float gx = ds * b.nx + dl * b.tx, gy = ds * b.ny + dl * b.ty;
    const float gl = std::sqrt(gx * gx + gy * gy);
    if (gl > 1.6f) { gx *= 1.6f / gl; gy *= 1.6f / gl; }
    nx = -gx; ny = -gy; nzz = 1;
}

// Foam lace near the far edge: white aerated water, a scatter of round bubbles
// (ring = px to a bubble rim, for ink) and holes where the spume has torn open.
inline float foamLace(const Ctx& C, const Band& b, float edgeProx, float& hole, float& ring) {
    const float cell = std::max(3.f * C.px, 0.065f * C.P.sheetWidth) / std::max(0.3f, C.P.detail);
    float f1, f2; uint32_t id;
    const float flow = C.cel ? C.boil * 3.0f : C.tau * 0.6f * C.P.sheetWidth;
    nz::worley((b.l + flow) / (cell * 1.3f), (b.s * b.W) / cell, b.seed + 31u * b.layer, f1, f2, id);
    const float r = nz::h01(id), r2 = nz::h01(id ^ 0x2545F491u);
    const float n = nz::fbm((b.l + flow) / (0.45f * b.W + 1), b.s * 3.f, b.seed + 5u);
    const float foam = sat((edgeProx * 1.3f + n * 0.8f - 0.95f + 0.5f * b.erode) * 2.4f);
    hole = 0; ring = 1e3f;
    if (foam > 0.2f && r < 0.45f) {
        const float rad = 0.16f + 0.26f * r2;
        ring = std::fabs(f1 - rad) * cell * b.k;
        if (edgeProx > 0.55f && r < 0.25f + 0.3f * b.erode) hole = aa((rad - f1) * cell * b.k);
    }
    return foam;
}

inline void shadeWaterCel(Ctx& C, const Band& b) {
    const float* base = C.col[0]; const float* mid = C.col[1]; const float* deep = C.col[2];
    float ink[3], hi[3]; tinted(C, C.S.ink, ink); tinted(C, C.S.hi, hi);
    const bool water = C.S.kind == K_LIQUID;
    const bool spike = b.tube > 0.5f && b.layer == 3;
    const bool fringe = water && (b.layer == 0 || b.tube > 0.5f);
    const float edgeProx = sat(1 - b.pxOut / std::max(2.f, 0.30f * b.W * b.k));
    float hole = 0, ring = 1e3f;
    const float foam = fringe ? foamLace(C, b, edgeProx, hole, ring) : 0.f;
    float cov = b.cov * (1 - hole) * b.fade;
    if (cov <= 0.002f) return;
    const float lw = std::max(1.0f, 1.5f * C.px);
    float col[3] = { base[0], base[1], base[2] };
    if (spike && water) {
        // impact spikes: white shards with a shaded flank, as in the reference
        if (b.s < 0.35f) for (int k = 0; k < 3; ++k) col[k] = base[k]; else for (int k = 0; k < 3; ++k) col[k] = hi[k];
    } else {
        // value structure: a thin shadow on the blade side, scattered mid-tone patches
        const float st = nz::vn((b.l + C.boil * 40.f) / (2.2f * b.W + 1), b.s * 2.5f + b.layer * 2.3f, b.seed + 11u);
        const float shadowEdge = 0.15f + 0.12f * (st - 0.5f) * 2.f;
        const float patch = nz::vn((b.l + C.boil * 50.f) / (2.4f * b.W + 1), b.s * 7.f + b.layer, b.seed + 13u);
        if (b.s < shadowEdge || (patch < 0.26f && b.s < 0.75f)) for (int k = 0; k < 3; ++k) col[k] = mid[k];
        // long white glints along the crest
        const float crest = 0.55f + 0.15f * (nz::vn(b.l / (3.f * b.W + 1), 1.7f + b.layer, b.seed + 19u) - 0.5f);
        const float dash = nz::vn((b.l + C.boil * 60.f) / (1.1f * b.W + 1), 3.7f + b.layer, b.seed + 23u);
        const float crestPx = std::fabs(b.s - crest) * b.W * b.k;
        if (dash > 0.5f) {
            const float hw = std::max(0.8f, 0.05f * b.W * b.k * (dash - 0.5f) * 4.f);
            const float a = aa(hw - crestPx);
            for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], hi[k], a);
        }
        // a few long flow lines, broken
        for (int j = 0; j < 2; ++j) {
            const float lane = (0.30f + 0.32f * j) + 0.14f * (nz::fbm(b.l / (2.8f * b.W + 1), j * 1.9f + b.layer, b.seed + 41u, 2) - 0.5f) * 2.f;
            const float lpx = std::fabs(b.s - lane) * b.W * b.k;
            const float on = nz::vn((b.l + C.boil * 30.f) / (1.3f * b.W + 1), 5.f + j * 2.f + b.layer, b.seed + 43u);
            if (on < 0.5f) continue;
            const float a = aa(0.45f * lw - lpx) * smooth01(0.5f, 0.58f, on) * 0.9f;
            for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], deep[k], a);
        }
    }
    // foam: white with a scatter of inked bubbles
    if (foam > 0.05f) {
        for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], hi[k], sat(foam * 1.6f));
        const float rb = aa(0.5f * lw - ring) * sat(foam * 2.f) * 0.85f;
        for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], ink[k], rb);
    }
    // ink: heavy on the outer edge of each sheet, light on the blade side of the first
    const float outline = std::max(aa(lw - b.pxOut), (b.layer == 0 || b.tube > 0.5f) ? aa(0.7f * lw - b.pxIn) : 0.f);
    for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], ink[k], outline);
    C.F.over(b.x, b.y, col[0], col[1], col[2], cov);
}

inline void shadeWaterReal(Ctx& C, const Band& b, bool blood) {
    const float edgeProx = sat(1 - b.pxOut / std::max(2.f, 0.30f * b.W * b.k));
    float hole = 0, ring = 1e3f;
    float foam = 0, wall = 0;
    if (!blood) {
        foamLace(C, b, edgeProx, hole, ring);
        // whitewater: aerated streaks drawn out along the flow, densest at the breaking edge,
        // in curls and in the impact crown
        const float flow = C.tau * 0.8f * C.P.sheetWidth;
        // everything is drawn out along the flow: water this fast is a streak on a 1/48 s shutter
        const float streak = nz::fbm((b.l + flow) / (2.4f * b.W + 1), b.s * 11.f + b.layer * 3.f, b.seed + 91u, 3);
        const float fine = nz::vn((b.l + flow) / (0.55f * b.W + 2), b.s * 38.f + b.layer * 5.f, b.seed + 93u);
        const float boost = b.tube > 0.5f ? (b.layer == 3 ? 0.6f : 0.4f) : 0.f;
        foam = sat((streak - 0.56f + 0.8f * edgeProx * edgeProx + boost + 0.35f * b.erode) * 2.3f);
        foam *= 0.55f + 0.45f * fine;
        foam *= 0.55f + 0.45f * C.P.mist;
        wall = fine;
    }
    const float cov = b.cov * (1 - hole) * b.fade;
    if (cov <= 0.002f) return;
    float nx, ny, nzz, h;
    bandNormal(C, b, nx, ny, nzz, h);
    liquidPixel(C, b.x, b.y, nx, ny, nzz, h * b.k, cov, blood ? 0.15f : 0.32f, blood ? 0.04f : 0.02f,
                blood ? 70.f : 90.f, 1.f, blood);
    if (!blood) {
        // the volume of the sheet scatters a little light, and its thin edges catch the sky:
        // a silvery rim on every sheet, the line the eye reads the layering by
        float e[3]; C.env.at((b.x + .5f) / C.W, (b.y + .5f) / C.H - 0.25f, e);
        const float lv = std::clamp(0.35f + 0.7f * C.env.key, 0.45f, 1.0f);
        const float rimD = std::min(b.pxOut, b.tube > 0.5f ? b.pxOut : b.pxIn + 3.f);
        const float rim = std::exp(-std::max(0.f, rimD) / std::max(0.8f, 1.1f * C.px)) * 0.75f;
        const float vol = (0.03f + 0.07f * sat(h / std::max(1.f, 0.2f * b.W))) * (0.4f + 0.6f * wall);
        const float a = sat(rim + vol) * cov;
        const float* bc = C.col[0];
        C.F.over(b.x, b.y, lv * mixf(bc[0], e[0] / 255.f, 0.3f), lv * mixf(bc[1], e[1] / 255.f, 0.3f), lv * mixf(bc[2], e[2] / 255.f, 0.3f), a);
    }
    if (foam > 0.02f) {
        // aerated water scatters light: a broken, lit white
        const float lvl = std::clamp(0.28f + 0.62f * C.env.key, 0.35f, 0.92f);
        float e[3]; C.env.at((b.x + .5f) / C.W, (b.y + .5f) / C.H - 0.2f, e);
        const float n = std::max({ e[0], e[1], e[2], 1.f });
        const float shadeW = 0.80f + 0.20f * wall;
        const float fa = sat(foam) * cov;
        C.F.over(b.x, b.y, lvl * shadeW * (0.82f + 0.18f * e[0] / n), lvl * shadeW * (0.82f + 0.18f * e[1] / n),
                 lvl * shadeW * (0.82f + 0.18f * e[2] / n), fa * 0.92f);
    }
}

// Fire: emission from a density field with tongues; black-body colour.
inline float flameDensity(const Ctx& C, const Band& b) {
    const float flow = C.cel ? C.boil * 0.7f * b.W : C.tau * 1.4f * C.P.sheetWidth;
    const float n1 = nz::fbm((b.l - flow) / (0.55f * b.W + 1), b.s * 2.2f - C.tau * 2.5f, b.seed + 3u, 4);
    const float n2 = nz::vn((b.l - flow * 1.7f) / (0.18f * b.W + 1), b.s * 6.f - C.tau * 6.f, b.seed + 9u);
    // tongues lick outward: the outer part survives only where noise is high
    const float body = sat(1.15f - b.s * 1.05f) ;
    float d = body * (0.72f + 1.0f * (n1 - 0.5f) + 0.4f * (n2 - 0.5f)) + 0.30f * sat(1 - b.s * 3.f);
    d *= sat(b.pxIn / 2.f + 0.5f) * b.cov * b.fade;
    return sat(d * (1 - 0.6f * b.erode));
}

inline void shadeFire(Ctx& C, const Band& b) {
    const float dn = flameDensity(C, b);
    if (dn <= 0.01f) return;
    if (C.cel) {
        float c3[3][3]; tinted(C, C.S.base, c3[0]); tinted(C, C.S.mid, c3[1]); tinted(C, C.S.deep, c3[2]);
        float ink[3]; tinted(C, C.S.ink, ink);
        // hard bands with a 1px antialias: core yellow, orange, red, dark rim
        const float g = std::max(0.5f, 0.012f * b.W * b.k);   // density per px, roughly
        const float a0 = aa((dn - 0.26f) / 0.02f * 0.5f), a1 = aa((dn - 0.42f) / 0.02f * 0.5f), a2 = aa((dn - 0.62f) / 0.02f * 0.5f);
        (void)g;
        if (a0 <= 0) return;
        float col[3];
        for (int k = 0; k < 3; ++k) {
            col[k] = ink[k];
            col[k] = mixf(col[k], c3[2][k], aa((dn - 0.30f) / 0.02f * 0.5f));
            col[k] = mixf(col[k], c3[1][k], a1);
            col[k] = mixf(col[k], c3[0][k], a2);
        }
        C.F.over(b.x, b.y, col[0], col[1], col[2], a0);
        C.F.add(b.x, b.y, 0.10f * a2, 0.06f * a2, 0.01f * a2);
        return;
    }
    // temperature from density; colour from a black body; HDR intensity
    const float T = 1050.f + 1900.f * std::pow(dn, 0.85f);
    float rgb[3]; photo::blackbody(T, rgb);
    float tcol[3]; tinted(C, rgb, tcol);
    const float I = std::pow(dn, 1.25f) * 4.2f * C.P.exposure;
    C.F.add(b.x, b.y, tcol[0] * I, tcol[1] * I, tcol[2] * I);
    // thin soot where the flame dies at its fringe
    const float soot = sat((0.22f - dn) * 4.f) * sat(dn * 8.f) * 0.25f;
    if (soot > 0) C.F.over(b.x, b.y, 0.05f, 0.04f, 0.035f, soot);
}

// Wind: transparent air with streak lines; refracts the plate a little.
inline void shadeWind(Ctx& C, const Band& b) {
    const float lanes = 6.f;
    const float wob = nz::fbm(b.l / (1.8f * b.W + 1), 1.3f, b.seed + 41u) * 1.4f;
    const float f = b.s * lanes + wob;
    const float lane = std::fabs(f - std::floor(f) - 0.5f) * 2.f;
    const float laneW = (b.W * b.k / lanes);
    const float flow = C.cel ? C.boil * 0.5f * b.W : C.tau * 1.8f * C.P.sheetWidth;
    const float dash = nz::vn((b.l - flow) / (0.9f * b.W + 1), std::floor(f) * 1.7f, b.seed + 7u);
    const float dashMask = smooth01(0.40f, 0.55f, dash);
    const float thick = std::max(0.7f, (C.cel ? 0.18f : 0.10f) * laneW * (0.5f + dash));
    const float line = aa(thick - lane * laneW * 0.5f) * dashMask * b.cov * b.fade;
    if (C.cel) {
        float base[3], mid[3]; tinted(C, C.S.base, base); tinted(C, C.S.mid, mid);
        // broad faint sheet + crisp white strokes with a soft cyan underside
        const float sheet = 0.10f * b.cov * b.fade * sat(1 - b.s);
        if (sheet > 0) C.F.over(b.x, b.y, mid[0], mid[1], mid[2], sheet);
        if (line > 0.01f) {
            const float under = sat((f - std::floor(f)) * 2 - 1);
            float col[3]; for (int k = 0; k < 3; ++k) col[k] = mixf(base[k], mid[k], under * 0.7f);
            C.F.over(b.x, b.y, col[0], col[1], col[2], line * 0.95f);
        }
        return;
    }
    if (!C.P.effectOnly) {
        const float n = nz::vn((b.l - flow) / (0.4f * b.W + 1), b.s * 5.f, b.seed + 13u) - 0.5f;
        const float sh = 0.08f * b.W * b.k * C.P.refraction * b.cov * b.fade * sat(1 - b.s * 0.8f);
        C.F.refract(b.x, b.y, n * sh * b.tx, n * sh * b.ty + 0.5f * n * sh * b.ny, 0);
    }
    if (line > 0.01f) {
        float e[3]; C.env.at((b.x + .5f) / C.W, (b.y + .5f) / C.H, e);
        const float lv = std::clamp(0.45f + 0.6f * C.env.key, 0.5f, 1.0f);
        float base[3]; tinted(C, C.S.base, base);
        C.F.over(b.x, b.y, lv * base[0], lv * base[1], lv * base[2], line * 0.8f);
        C.F.add(b.x, b.y, line * 0.05f, line * 0.06f, line * 0.06f);
    }
}

// Ice: crystal teeth and facets. Facets are cells with their own flat normal.
inline void shadeIce(Ctx& C, const Band& b) {
    const float cell = std::max(4.f * C.px, 0.22f * b.W);
    float f1, f2; uint32_t id;
    nz::worley(b.l / cell + C.boil * 0.0f, b.s * b.W / cell * 1.3f, b.seed + 17u, f1, f2, id);
    const float edge = (f2 - f1) * cell * b.k;           // px to the facet border, roughly
    const float r1 = nz::h01(id), r2 = nz::h01(id ^ 0xabcdefu), r3 = nz::h01(id ^ 0x13579bu);
    float nx = (r1 - 0.5f) * 1.6f, ny = (r2 - 0.5f) * 1.6f, nzz = 0.6f + 0.4f * r3;
    const float cov = b.cov * b.fade;
    if (cov <= 0.002f) return;
    if (C.cel) {
        float base[3], mid[3], deep[3], ink[3], hi[3];
        tinted(C, C.S.base, base); tinted(C, C.S.mid, mid); tinted(C, C.S.deep, deep);
        tinted(C, C.S.ink, ink); tinted(C, C.S.hi, hi);
        const float lit = -0.45f * nx - 0.7f * ny + 0.55f * nzz;
        const float* fill = lit > 0.55f ? base : (lit > 0.2f ? mid : deep);
        float col[3] = { fill[0], fill[1], fill[2] };
        // white glint triangles on the brightest facets
        if (lit > 0.75f && r3 > 0.6f) for (int k = 0; k < 3; ++k) col[k] = hi[k];
        const float lw = std::max(1.f, 1.4f * C.px);
        const float facetLine = aa(0.5f * lw - edge) * 0.55f;
        for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], deep[k], facetLine);
        const float o = std::max(aa(lw - b.pxOut), aa(0.7f * lw - b.pxIn));
        for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], ink[k], o);
        C.F.over(b.x, b.y, col[0], col[1], col[2], cov);
        return;
    }
    const float thick = b.W * 0.25f * (0.5f + 0.5f * (1 - std::fabs(2 * b.s - 1))) * b.k;
    liquidPixel(C, b.x, b.y, nx, ny, nzz, thick, cov, 1.3f, 0.05f, 140.f, 1.f, false);
    // frost: milky white toward the edges and on facet borders
    const float frost = sat(1 - b.pxOut / std::max(2.f, 0.18f * b.W * b.k)) * 0.55f + aa(1.2f - edge) * 0.35f
                      + 0.10f + 0.15f * nz::vn(b.l / (0.2f * b.W + 1), b.s * 6, b.seed + 2u);
    float e[3]; C.env.at((b.x + .5f) / C.W, (b.y + .5f) / C.H - 0.1f, e);
    const float lv = std::clamp(0.30f + 0.65f * C.env.key, 0.4f, 0.95f);
    C.F.over(b.x, b.y, lv * 0.92f, lv * 0.97f, lv, sat(frost) * cov * 0.75f);
}

// Holy light: soft emission with bright flow filaments.
inline void shadeLight(Ctx& C, const Band& b) {
    const float cov = b.cov * b.fade;
    if (cov <= 0.002f) return;
    const float flow = C.cel ? C.boil * 0.4f * b.W : C.tau * 1.2f * C.P.sheetWidth;
    const float fil = nz::vn((b.l - flow) / (1.4f * b.W + 1), b.s * 8.f, b.seed + 21u);
    const float core = std::pow(sat(1 - b.s), 1.6f);
    float c0[3], c1[3], c2[3]; tinted(C, C.S.base, c0); tinted(C, C.S.mid, c1); tinted(C, C.S.deep, c2);
    if (C.cel) {
        float ink[3]; tinted(C, C.S.ink, ink);
        const float* fill = b.s < 0.35f ? c0 : (fil > 0.5f ? c1 : c2);
        float col[3] = { fill[0], fill[1], fill[2] };
        const float lw = std::max(1.f, 1.3f * C.px);
        const float o = aa(lw - b.pxOut) * 0.8f;
        for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], c2[k] * 0.8f, o);
        C.F.over(b.x, b.y, col[0], col[1], col[2], cov * (0.75f + 0.25f * (1 - b.s)));
        C.F.add(b.x, b.y, 0.12f * cov * c1[0], 0.12f * cov * c1[1], 0.12f * cov * c1[2]);
        return;
    }
    const float I = (0.35f * core + 0.5f * std::pow(fil, 3.f) * (1 - b.s * 0.5f) + 0.12f) * cov * 1.6f * C.P.exposure;
    float col[3]; for (int k = 0; k < 3; ++k) col[k] = mixf(c1[k], c0[k], core);
    C.F.add(b.x, b.y, col[0] * I, col[1] * I, col[2] * I);
}

// Dark: smoke that takes light away, a violet rim where it thins.
inline void shadeSmoke(Ctx& C, const Band& b) {
    const float flow = C.cel ? C.boil * 0.5f * b.W : C.tau * 0.9f * C.P.sheetWidth;
    const float n = nz::fbm((b.l - flow) / (0.6f * b.W + 1), b.s * 2.5f - C.tau * 1.5f, b.seed + 51u, 4);
    float dn = sat((1.1f - b.s) * (0.45f + 1.1f * (n - 0.35f))) * b.cov * b.fade;
    dn *= (1 - 0.7f * b.erode);
    if (dn <= 0.01f) return;
    float base[3], mid[3], rim[3], hi[3];
    tinted(C, C.S.base, base); tinted(C, C.S.mid, mid); tinted(C, C.S.deep, rim); tinted(C, C.S.hi, hi);
    if (C.cel) {
        const float a = aa((dn - 0.32f) * 60.f);
        if (a <= 0) return;
        const float inner = aa((dn - 0.5f) * 60.f);
        float col[3]; for (int k = 0; k < 3; ++k) col[k] = mixf(rim[k], mixf(mid[k], base[k], inner), aa((dn - 0.38f) * 60.f));
        C.F.over(b.x, b.y, col[0], col[1], col[2], a);
        const float spark = nz::lat((int)(b.l / 6), (int)(b.s * 20), b.seed + (uint32_t)C.boil * 7u);
        if (spark > 0.985f && inner > 0.5f) C.F.over(b.x, b.y, hi[0], hi[1], hi[2], 1);
        C.F.add(b.x, b.y, rim[0] * 0.15f * (a - inner), rim[1] * 0.15f * (a - inner), rim[2] * 0.15f * (a - inner));
        return;
    }
    const float thin = sat(1 - std::fabs(dn - 0.25f) * 6.f);
    C.F.over(b.x, b.y, base[0] * 0.6f, base[1] * 0.6f, base[2] * 0.6f, std::min(1.f, std::pow(dn, 0.7f) * 1.05f));
    const float g = thin * 0.22f * C.P.exposure * b.cov;
    C.F.add(b.x, b.y, rim[0] * g, rim[1] * g, rim[2] * g);
}


// Ink: a sumi stroke whose bristles run dry toward the oldest end (kasure).
inline void shadeInk(Ctx& C, const Band& b) {
    const float bristles = 30.f;
    const float br = nz::vn1(b.s * bristles + 0.5f, b.seed + 61u);
    const float streak = nz::vn((b.l + C.boil * 30.f) / (1.4f * b.W + 1), b.s * bristles * 0.5f, b.seed + 63u);
    const float dry = sat(0.05f + 0.95f * std::pow(1 - b.along, 1.5f) + 0.8f * b.erode);
    const float m = 0.55f * br + 0.45f * streak;
    const float cov = b.cov * aa((m - dry * 0.75f) * 30.f) * b.fade;
    if (cov <= 0.002f) return;
    float base[3], mid[3], hi[3]; tinted(C, C.S.base, base); tinted(C, C.S.mid, mid); tinted(C, C.S.hi, hi);
    // pigment pools at the edges of the stroke and is thinner in the middle
    const float pool = sat(1 - std::min(b.pxOut, b.pxIn) / 3.f);
    float col[3]; for (int k = 0; k < 3; ++k) col[k] = mixf(mid[k], base[k], 0.6f + 0.4f * pool);
    if (!C.cel) {
        float nx, ny, nzz, h; bandNormal(C, b, nx, ny, nzz, h);
        Lit L = lightSurface(C, b.x, b.y, nx, ny, nzz, 0.04f, 60.f);
        for (int k = 0; k < 3; ++k) col[k] = col[k] * (1 - L.F) + L.refl[k] * L.F * 0.6f;
        C.F.over(b.x, b.y, col[0], col[1], col[2], cov * 0.97f);
        if (L.spec > 0.02f) C.F.add(b.x, b.y, L.spec * 0.35f * cov, L.spec * 0.35f * cov, L.spec * 0.37f * cov);
        return;
    }
    C.F.over(b.x, b.y, col[0], col[1], col[2], cov);
}

// Petal silk: a translucent pink sheet with soft flow streaks.
inline void shadeSilk(Ctx& C, const Band& b) {
    const float flow = C.cel ? C.boil * 0.4f * b.W : C.tau * 1.0f * C.P.sheetWidth;
    const float st = nz::vn((b.l - flow) / (1.1f * b.W + 1), b.s * 6.f + b.layer, b.seed + 71u);
    const float body = std::pow(sat(1.05f - b.s), 0.6f);
    float base[3], mid[3], deep[3], ink[3];
    tinted(C, C.S.base, base); tinted(C, C.S.mid, mid); tinted(C, C.S.deep, deep); tinted(C, C.S.ink, ink);
    const float cov = b.cov * b.fade;
    if (cov <= 0.002f) return;
    if (C.cel) {
        const float* fill = st < 0.35f ? mid : base;
        float col[3] = { fill[0], fill[1], fill[2] };
        const float lw = std::max(1.f, 1.3f * C.px);
        const float o = aa(lw - b.pxOut);
        for (int k = 0; k < 3; ++k) col[k] = mixf(col[k], deep[k], o);
        C.F.over(b.x, b.y, col[0], col[1], col[2], cov * (0.55f + 0.4f * body));
        return;
    }
    float e[3]; C.env.at((b.x + .5f) / C.W, (b.y + .5f) / C.H, e);
    const float lv = std::clamp(0.35f + 0.7f * C.env.key, 0.45f, 1.05f);
    float col[3]; for (int k = 0; k < 3; ++k) col[k] = lv * mixf(mid[k], base[k], st) * (0.85f + 0.15f * e[k] / 255.f);
    C.F.over(b.x, b.y, col[0], col[1], col[2], cov * (0.18f + 0.30f * body * (0.5f + st)));
    C.F.add(b.x, b.y, 0.04f * cov * base[0], 0.04f * cov * base[1], 0.04f * cov * base[2]);
}

// Lightning body: faint plasma and two secondary filaments; the bolt itself is the core.
inline void shadeBoltBody(Ctx& C, const Band& b, uint32_t flick) {
    const float cov = b.cov * b.fade;
    if (cov <= 0.002f) return;
    float mid[3], deep[3], base[3]; tinted(C, C.S.mid, mid); tinted(C, C.S.deep, deep); tinted(C, C.S.base, base);
    float glowI = 0;
    for (int j = 0; j < 2; ++j) {
        const float lane = 0.3f + 0.35f * j + 0.25f * (nz::fbm(b.l / (0.3f * b.W + 1), j * 3.1f, flick + 7u * j, 3) - 0.5f) * 2.f;
        const float px = std::fabs(b.s - lane) * b.W * b.k;
        const float on = nz::vn(b.l / (0.7f * b.W + 1), j * 5.f, flick + 99u) > 0.45f ? 1.f : 0.f;
        glowI += on * (aa(0.8f * C.px - px) + 0.25f * std::exp(-px / (3.f * C.px)));
    }
    if (C.cel) {
        if (glowI > 0.4f) C.F.over(b.x, b.y, base[0], base[1], base[2], sat(glowI) * cov);
        C.F.add(b.x, b.y, mid[0] * 0.15f * glowI * cov, mid[1] * 0.15f * glowI * cov, mid[2] * 0.15f * glowI * cov);
        return;
    }
    const float plasma = 0.06f * nz::fbm(b.l / (0.4f * b.W + 1), b.s * 3.f, flick) * (1 - b.s);
    const float I = (glowI * 1.4f + plasma) * cov * C.P.exposure;
    C.F.add(b.x, b.y, mixf(deep[0], base[0], 0.5f) * I, mixf(deep[1], base[1], 0.5f) * I, base[2] * I);
}

inline uint32_t flickSeed(const Ctx& C, uint32_t s) {
    const int idx = C.cel ? (int)std::floor(C.tau * C.P.holdRate + 1e-4f) : (int)std::floor(C.tau * 30.f);
    return s * 7919u + (uint32_t)idx * 104729u;
}

inline void shadeBand(Ctx& C, const Band& b) {
    switch (C.S.kind) {
    case K_LIQUID:  if (C.cel) shadeWaterCel(C, b); else shadeWaterReal(C, b, false); break;
    case K_BLOOD:   if (C.cel) shadeWaterCel(C, b); else shadeWaterReal(C, b, true); break;
    case K_FLAME:   shadeFire(C, b); break;
    case K_AIR:     shadeWind(C, b); break;
    case K_CRYSTAL: shadeIce(C, b); break;
    case K_LIGHT:   shadeLight(C, b); break;
    case K_SMOKE:   shadeSmoke(C, b); break;
    case K_INK:     shadeInk(C, b); break;
    case K_SILK:    shadeSilk(C, b); break;
    case K_BOLT:    shadeBoltBody(C, b, flickSeed(C, b.seed)); break;
    }
}

/* ================================================================ core */
// The razor: a thin lens of light (Real) or a white blade shape with ink (Cel)
// riding exactly on the cut. `dist` = px from its axis, `hw` = its half width in px.
inline void shadeCore(Ctx& C, int x, int y, float dist, float hw, float I) {
    if (I <= 0.003f || hw <= 0.05f) return;
    const int kind = C.S.kind;
    float emit[3]; tinted(C, C.S.emit, emit);
    float hi[3]; tinted(C, C.S.hi, hi);
    float ink[3]; tinted(C, C.S.ink, ink);
    if (C.cel) {
        const float lw = std::max(1.f, 1.2f * C.px);
        const float fill = aa(hw - dist);
        const float rim = aa(hw + lw - dist) - fill;
        if (aa(hw * 1.6f + lw + 1.f - dist) <= 0.002f) return;
        float fc[3] = { hi[0], hi[1], hi[2] };
        float rc[3] = { ink[0], ink[1], ink[2] };
        if (kind == K_SMOKE) { fc[0] = 0.02f; fc[1] = 0.f; fc[2] = 0.05f; tinted(C, C.S.deep, rc); }
        if (kind == K_INK) { fc[0] = fc[1] = fc[2] = 0.02f; rc[0] = rc[1] = rc[2] = 0.f; }
        if (kind == K_FLAME || kind == K_LIGHT || kind == K_BOLT) tinted(C, C.S.mid, rc);
        const float a = std::min(1.f, I * 1.3f);
        // white blade, a band of the element's colour, a thin ink rim
        const float band = std::max(1.f, 0.35f * hw);
        const float rimO = aa(hw + band + lw - dist), bandA = aa(hw + band - dist);
        float bc[3]; tinted(C, C.S.mid, bc);
        if (kind == K_INK || kind == K_SMOKE) { C.F.over(x, y, rc[0], rc[1], rc[2], (fill + rim) * a); }
        else { C.F.over(x, y, rc[0], rc[1], rc[2], rimO * a); C.F.over(x, y, bc[0], bc[1], bc[2], bandA * a); }
        C.F.over(x, y, fc[0], fc[1], fc[2], fill * a);
        if (kind != K_INK && kind != K_SMOKE) {
            const float g = 0.25f * I * std::exp(-dist / (hw * 2.f + 1.f));
            C.F.add(x, y, emit[0] * g, emit[1] * g, emit[2] * g);
        }
        return;
    }
    const float q = dist / std::max(0.35f, hw);
    if (q > 6.f) return;
    if (kind == K_SMOKE) {
        // a black blade line with a violet halo
        const float a = aa(hw - dist) * I;
        C.F.over(x, y, 0.01f, 0.f, 0.02f, a);
        const float g = std::exp(-q * q * 0.35f) * 0.6f * I * C.P.exposure;
        float rim[3]; tinted(C, C.S.deep, rim);
        C.F.add(x, y, rim[0] * g, rim[1] * g, rim[2] * g);
        return;
    }
    if (kind == K_INK) {
        const float a = aa(hw - dist) * std::min(1.f, I * 1.2f);
        C.F.over(x, y, 0.02f, 0.02f, 0.025f, a);
        return;
    }
    // hot white axis, element-coloured falloff; a sharp edge, not a glow stick
    const float hot = aa(hw * 0.55f - dist);
    const float body = std::exp(-q * q * 1.3f);
    const float wing = std::exp(-q * 0.9f) * 0.25f;
    const float E = I * C.P.exposure * (kind == K_LIGHT || kind == K_BOLT ? 1.6f : 1.0f);
    float col[3];
    for (int k = 0; k < 3; ++k) col[k] = (hot * 2.6f + body * 1.4f) * mixf(emit[k], 1.f, 0.7f) + wing * emit[k];
    C.F.add(x, y, col[0] * E, col[1] * E, col[2] * E);
    if (kind == K_LIQUID || kind == K_CRYSTAL || kind == K_BLOOD || kind == K_AIR) {
        // a physical edge too: the cut catches the light even on a bright plate
        C.F.over(x, y, 1.f, 1.f, 1.f, aa(hw * 0.7f - dist) * std::min(1.f, I) * 0.85f);
    }
}

/* ================================================== the main sheet strip */
struct StrokeRT {          // per-stroke values for this frame
    float head = 0, uTail = 0, dissolve = 0, fall = 0;
    Plane3 pl;
};

inline float coreHalfPx(const Ctx& C) { return std::max(0.45f, C.P.coreWidth * 0.5f); }

// Edge of sheet layer k (px at rest), outward from the blade line.
inline void layerEdges(const Ctx& C, const Stroke& s, int k, int nL, float l, float Wk, float age,
                       float& inner, float& outer, float u = 0.5f) {
    const uint32_t sd = s.seed * 31u + (uint32_t)k * 977u;
    const float b = C.boil;
    const float Wr = std::max(4.f, C.P.sheetWidth);
    const float rough = C.S.rough * C.P.detail;
    const float shrink = 1.f - 0.62f * (float)k / std::max(1, nL);
    switch (C.S.kind) {
    case K_FLAME: case K_SMOKE: case K_LIGHT: case K_BOLT:
        inner = 0; outer = Wk * (1.15f + 0.1f * k) * shrink; return;
    case K_CRYSTAL: {
        const float lam = 0.30f * Wr;
        const float cf = l / lam + k * 0.37f;
        const float c = std::floor(cf), x = cf - c;
        const float hgt = nz::h01((uint32_t)(int)c * 2654435761u + sd);
        const float peak = 0.3f + 0.6f * nz::h01((uint32_t)(int)c * 40503u + sd);
        const float tri = x < peak ? x / peak : (1 - x) / (1 - peak);
        outer = Wk * shrink * (0.55f + 0.55f * hgt * std::pow(tri, 1.2f));
        inner = Wk * 0.12f * k;
        return;
    }
    default: break;
    }
    // liquid-like. Each sheet after the first covers its own stretch of the cut, is its
    // own width and sits its own distance out, so the sheets cross and braid instead
    // of stacking into parallel arcs.
    const int kk = k % 7;
    float span = 1.f, wMul = 1.f, inMul = 0.f;
    if (kk > 0) {
        const float h1 = nz::h01(sd + 101u), h2 = nz::h01(sd + 102u), h3 = nz::h01(sd + 103u), h4 = nz::h01(sd + 104u);
        const float uS = 0.02f + 0.42f * h1, uE = std::min(1.08f, uS + 0.38f + 0.55f * h2);
        const float q = (u - uS) / std::max(0.05f, uE - uS);
        if (q <= 0.f || q >= 1.f) { inner = 0; outer = 0; return; }
        span = std::pow(std::sin(3.14159265f * q), 0.55f);
        wMul = 0.55f + 0.45f * h3;
        inMul = 0.04f + 0.30f * h4;
    }
    const float n1 = nz::fbm(l / (1.15f * Wr) + k * 7.3f + b * 0.35f, 0.5f + k, sd, 3);
    const float n2 = nz::vn(l / (0.42f * Wr) + b * 0.6f, 2.5f + k, sd + 5u);
    const float lobe = std::sin(l / (1.7f * Wr) * 6.2832f + nz::h01(sd + 7u) * 6.2832f + b * 0.4f);
    float o = Wk * wMul * span * (0.84f + 0.13f * lobe * rough + 0.22f * rough * (n1 - 0.5f) * 2.f + 0.05f * rough * (n2 - 0.5f) * 2.f);
    (void)shrink;
    // ligaments: tall thin fingers on the far edge that grow as the sheet breaks up
    const float lam = 0.20f * Wr;
    const float cf = l / lam + b * 0.25f;
    const int c0 = (int)std::floor(cf);
    float fing = 0;
    for (int c = c0 - 1; c <= c0 + 1; ++c) {
        const float hgt = std::pow(nz::h01((uint32_t)c * 2654435761u + sd * 3u), 5.f);
        const float xc = c + 0.5f + 0.35f * (nz::h01((uint32_t)c * 7919u + sd) - 0.5f);
        const float wd = 0.10f + 0.10f * nz::h01((uint32_t)c * 104729u + sd);
        const float q = (cf - xc) / wd;
        fing = std::max(fing, hgt * std::max(0.f, 1 - q * q));
    }
    const float breakUp = smooth01(0.03f, 0.30f, age);
    o += fing * Wk * 0.42f * rough * breakUp;
    o *= (kk > 0 ? 1.f : 1.f);
    inner = Wk * (inMul + 0.05f * (nz::vn(l / (0.9f * Wr), 9.f + k, sd + 9u) - 0.3f)) * span;
    inner = std::max(0.f, inner);
    outer = std::max(0.f, inner + o * (1.f - inMul * 0.5f));
    if (C.S.kind == K_INK) { inner = 0; outer = Wk * (0.92f + 0.1f * (n1 - 0.5f)); }
    if (C.S.kind == K_AIR) { inner = Wk * 0.08f * k; outer = Wk * shrink * (0.9f + 0.2f * (n1 - 0.5f)); }
}

inline int layerCount(const Ctx& C) {
    const int L = std::max(1, std::min(6, C.P.layers));
    switch (C.S.kind) {
    case K_LIQUID: case K_BLOOD: return L;
    case K_CRYSTAL: case K_FLAME: case K_SILK: return std::min(L, 3);
    case K_SMOKE: case K_AIR: case K_LIGHT: return std::min(L, 2);
    default: return 1;
    }
}

// Jagged lightning axis offset (px at rest) along the cut, redrawn every flicker.
inline float boltOffset(const Ctx& C, const Stroke& s, float l, float W) {
    const uint32_t f = flickSeed(C, s.seed);
    const float big = (nz::fbm(l / (0.9f * std::max(8.f, W) + 1), 0.5f, f, 3) - 0.5f) * 2.f;
    const float kink = (nz::vn1(l / (0.11f * std::max(8.f, W) + 1), f + 3u) - 0.5f) * 2.f;
    return (big * 0.30f + kink * 0.11f) * std::max(6.f, C.P.sheetWidth);
}

inline void drawSheet(Ctx& C, const Stroke& s, const StrokeRT& rt) {
    if (rt.head <= rt.uTail + 1e-4f) return;
    const float visL = (rt.head - rt.uTail) * s.L;
    const int N = std::max(16, std::min(260, (int)(visL / (5.f * C.px))));
    const int side = C.P.side;
    const float Wmax = C.P.sheetWidth * C.S.width * s.widthMul * 1.9f + 4.f * C.px;
    const float coreM = coreHalfPx(C) * 2.2f + 3.f * C.px + (C.S.kind == K_BOLT ? 0.45f * C.P.sheetWidth : 0.f);
    std::vector<SV> v((size_t)N + 1);
    for (int i = 0; i <= N; ++i) {
        const float u = rt.uTail + (rt.head - rt.uTail) * (float)i / N;
        const PathPt p = pathAt(s, u);
        const float age = ageAt(C, s, u);
        const float Wu = sheetWidthAt(C, s, u, std::max(0.f, age));
        V3 w0 = toWorld(C, rt.pl, s, p.a, p.b, 0);
        const float eps = 4.f;
        V3 w1 = toWorld(C, rt.pl, s, p.a + p.sa * eps, p.b + p.sb * eps, 0);
        w0.y += rt.fall * rt.pl.wpp; w1.y += rt.fall * rt.pl.wpp;
        SV& q = v[(size_t)i];
        float x1, y1, d1;
        q.ok = proj(C, w0, q.x, q.y, q.depth) && proj(C, w1, x1, y1, d1);
        q.sx = (x1 - q.x) / eps; q.sy = (y1 - q.y) / eps;
        const float sideK = std::max(0.05f, std::sqrt(q.sx * q.sx + q.sy * q.sy));
        // keep the strip at least a couple of px thick even edge-on, so the core line survives
        if (sideK < 0.35f) { const float f = 0.35f / sideK; q.sx *= f; q.sy *= f; }
        const float env = std::min(Wmax, Wu * 1.9f + 4.f * C.px / std::max(0.35f, sideK));
        q.eOut = (side == SIDE_IN) ? coreM : env + coreM;
        q.eIn = (side == SIDE_OUT) ? coreM : env + coreM;
        q.u = u; q.l = lenAt(s, u); q.aux = age;
    }
    const int nL = layerCount(C);
    const float alpha = C.P.opacity;
    auto shade = [&](const Frag& f) {
        const float u = f.u;
        const float age = ageAt(C, s, u);
        if (age < 0) return;
        const float along = (u - rt.uTail) / std::max(1e-4f, rt.head - rt.uTail);
        const float Wu = sheetWidthAt(C, s, u, age);
        // tail fade and the global end of the effect
        const float fade = alpha * (1 - smooth01(0.72f, 1.f, rt.dissolve)) * smooth01(0.f, 0.06f, u);
        // ---- body layers
        if (C.want(P_BODY) && Wu > 0.3f) {
            for (int side2 = 0; side2 < (side == SIDE_BOTH ? 2 : 1); ++side2) {
                const float sgn = side == SIDE_IN ? -1.f : (side == SIDE_BOTH ? (side2 ? -1.f : 1.f) : 1.f);
                const float dd = f.d * sgn;
                if (dd < -2.f / f.k) continue;
                for (int k = 0; k < nL; ++k) {
                    const float ageK = age - 0.018f * k;
                    if (ageK <= 0) continue;
                    const float Wk = sheetWidthAt(C, s, u, ageK);
                    float in, out;
                    layerEdges(C, s, k + side2 * 7, nL, f.l, Wk, ageK, in, out, u);
                    if (out <= in + 0.2f) continue;
                    const float pxOut = (out - dd) * f.k, pxIn = (dd - in) * f.k;
                    float cov = aa(pxOut) * aa(pxIn);
                    if (cov <= 0.002f) continue;
                    // dissolve: holes open (oldest first) and the sheet thins away
                    const float er = sat(rt.dissolve * 1.5f - 0.15f + 0.45f * (1 - along) - 0.1f * k);
                    if (er > 0) {
                        const float n = nz::fbm(f.l / (0.33f * C.P.sheetWidth + 1) + C.boil, (dd / std::max(1.f, out)) * 2.5f + k, s.seed + 300u + k, 3);
                        cov *= aa((n - er * 1.05f + 0.05f) * 40.f);
                        if (cov <= 0.002f) continue;
                    }
                    Band b;
                    b.x = f.x; b.y = f.y; b.s = sat((dd - in) / (out - in)); b.cov = cov; b.l = f.l;
                    b.W = std::max(1.f, out - in); b.k = f.k; b.pxOut = pxOut; b.pxIn = pxIn; b.age = ageK;
                    b.erode = er; b.layer = k; b.seed = s.seed * 131u + (uint32_t)k * 17u + (uint32_t)side2 * 1000u;
                    b.nx = f.nx * sgn; b.ny = f.ny * sgn; b.tx = f.tx; b.ty = f.ty; b.tube = 0; b.fade = fade;
                    b.along = along;
                    shadeBand(C, b);
                }
            }
        }
        // ---- razor core
        if (C.want(P_CORE)) {
            float axis = 0;
            if (C.S.kind == K_BOLT) axis = boltOffset(C, s, f.l, Wu);
            const float dist = std::fabs(f.d - axis) * f.k;
            // a lens: sharp at both ends, fattest a little behind the blade
            const float lens = std::pow(std::max(0.f, std::sin(3.14159265f * sat(along * 0.92f + 0.04f))), 0.55f);
            const float hw = coreHalfPx(C) * f.k * lens * (C.S.kind == K_BOLT ? 1.3f : 1.f);
            float I = (0.28f + 0.72f * std::exp(-age / 0.09f));
            if (C.S.kind == K_BOLT) I = 0.75f + 0.25f * std::exp(-age / 0.1f);
            I *= (1 - smooth01(C.cel ? 0.10f : 0.25f, C.cel ? 0.45f : 0.75f, rt.dissolve)) * alpha;
            if (s.type == SH_FOLLOW) I *= smooth01(0.f, 0.5f, u);
            shadeCore(C, f.x, f.y, dist, hw, I);
            if (C.S.kind == K_BOLT && !C.cel) {
                const float q = dist / std::max(1.f, 3.f * coreHalfPx(C) * f.k);
                const float g = std::exp(-q * q) * 0.5f * I * C.P.exposure;
                float em[3]; tinted(C, C.S.emit, em);
                C.F.add(f.x, f.y, em[0] * g, em[1] * g, em[2] * g);
            }
        }
    };
    strip(C, v, shade);
}

/* =============================================================== curls */
// Lips that leave the far edge of the sheet and roll back over it, as a wave lip
// does. A tube with the element's band shading across it.
inline void drawCurls(Ctx& C, const Stroke& s, const StrokeRT& rt, int depthSel) {
    if (!C.want(P_BODY)) return;
    const float amt = C.P.curls * C.S.curls;
    if (amt <= 0.01f) return;
    const float Wr = std::max(6.f, C.P.sheetWidth * C.S.width);
    const int M = std::max(0, std::min(40, (int)std::round(amt * s.L / (1.25f * Wr))));
    for (int m = 0; m < M; ++m) {
        const uint32_t sd = s.seed * 7717u + (uint32_t)m * 6151u;
        const float um = (m + 0.5f + 0.7f * (nz::h01(sd) - 0.5f)) / M;
        if (um > rt.head || um < rt.uTail + 0.04f) continue;
        const float age = ageAt(C, s, um);
        if (age <= 0.01f) continue;
        const float Wm = sheetWidthAt(C, s, um, age);
        if (Wm < 3.f * C.px) continue;
        const float r1 = nz::h01(sd + 1), r2 = nz::h01(sd + 2), r3 = nz::h01(sd + 3);
        float sideSgn = C.P.side == SIDE_IN ? -1.f : 1.f;
        if (C.P.side == SIDE_BOTH) sideSgn = (m & 1) ? -1.f : 1.f;
        const float grow = smooth01(0.0f, 0.26f, age);
        const float thMax = (0.9f + 0.9f * r1) * 3.14159265f * grow;
        if (thMax < 0.15f) continue;
        const float r0 = Wm * (0.30f + 0.26f * r2);
        const float hw0 = Wm * (0.10f + 0.08f * r3) * (C.S.kind == K_AIR ? 0.5f : 1.f);
        const float fade = C.P.opacity * (1 - smooth01(0.30f, 0.72f, rt.dissolve));
        if (fade <= 0.003f) continue;
        const PathPt p = pathAt(s, um);
        const float rootOut = Wm * (0.50f + 0.2f * r3);
        const float Ea = p.a + p.sa * rootOut * sideSgn, Eb = p.b + p.sb * rootOut * sideSgn;
        const float Sa = p.sa * sideSgn, Sb = p.sb * sideSgn;
        const int N = 28;
        std::vector<SV> v((size_t)N + 1);
        float axisDepth = 0;
        for (int i = 0; i <= N; ++i) {
            const float q = (float)i / N, th = q * thMax;
            const float r = r0 * (1 - 0.42f * th / 6.2832f);
            // roll outward, then back along the flow (toward the tail), then over
            const float oa = Sa * std::sin(th) * r - p.ta * (1 - std::cos(th)) * r;
            const float ob = Sb * std::sin(th) * r - p.tb * (1 - std::cos(th)) * r;
            const float dta = Sa * std::cos(th) - p.ta * std::sin(th), dtb = Sb * std::cos(th) - p.tb * std::sin(th);
            const float pa = -dtb, pb = dta;                  // in-plane perpendicular of the spiral
            const float zc = r * 0.35f * std::sin(th) * (r1 > 0.5f ? 1.f : -1.f);
            const float hw = hw0 * std::pow(std::max(0.f, 1 - q), 0.65f) + 0.4f * C.px;
            V3 w0 = toWorld(C, rt.pl, s, Ea + oa, Eb + ob, zc);
            V3 w1 = toWorld(C, rt.pl, s, Ea + oa + pa * 4.f, Eb + ob + pb * 4.f, zc);
            w0.y += rt.fall * rt.pl.wpp; w1.y += rt.fall * rt.pl.wpp;
            SV& sv = v[(size_t)i];
            float x1, y1, d1;
            sv.ok = proj(C, w0, sv.x, sv.y, sv.depth) && proj(C, w1, x1, y1, d1);
            sv.sx = (x1 - sv.x) / 4.f; sv.sy = (y1 - sv.y) / 4.f;
            const float kk = std::max(0.05f, std::sqrt(sv.sx * sv.sx + sv.sy * sv.sy));
            sv.eIn = sv.eOut = hw + 2.f / kk;
            sv.u = q; sv.l = lenAt(s, um) - th * r; sv.aux = hw;
            if (i == 0) axisDepth = sv.depth;
        }
        (void)axisDepth;
        if (depthSel != 0) {
            // curls that roll toward the camera go in front of the sheet, others behind
            const bool front = r1 > 0.5f ? false : true;
            if ((depthSel < 0) != front) continue;
        }
        auto shade = [&](const Frag& f) {
            const float hw = f.aux;
            const float dpx = (hw - std::fabs(f.d)) * f.k;
            const float cov = aa(dpx);
            if (cov <= 0.002f) return;
            Band b;
            b.x = f.x; b.y = f.y; b.s = sat((f.d + hw) / (2 * hw)); b.cov = cov; b.l = f.l;
            b.W = std::max(1.f, 2 * hw); b.k = f.k; b.pxOut = dpx; b.pxIn = dpx; b.age = age;
            b.erode = sat(rt.dissolve * 1.4f - 0.2f); b.layer = 1; b.seed = sd;
            b.nx = f.nx; b.ny = f.ny; b.tx = f.tx; b.ty = f.ty; b.tube = 1;
            b.fade = fade * smooth01(1.0f, 0.75f, f.u) ; b.along = 0.7f;
            if (C.S.kind == K_FLAME || C.S.kind == K_SMOKE) b.s = sat(std::fabs(f.d) / hw * 0.9f);
            shadeBand(C, b);
        };
        strip(C, v, shade);
    }
}

/* =========================================================== thrust coil */
inline void drawCoils(Ctx& C, const Stroke& s, const StrokeRT& rt, int depthSel) {
    if (s.type != SH_THRUST || !C.want(P_BODY)) return;
    const float size = C.P.size;
    for (int j = 0; j < 2; ++j) {
        const int N = 90;
        std::vector<SV> v((size_t)N + 1);
        float refDepth = 0;
        const uint32_t sd = s.seed * 911u + (uint32_t)j * 37u;
        for (int i = 0; i <= N; ++i) {
            const float u = rt.uTail + (rt.head - rt.uTail) * (float)i / N;
            const float age = std::max(0.f, ageAt(C, s, u));
            const PathPt p = pathAt(s, u);
            const float rho = size * (0.05f + 0.16f * (1 - u)) * (0.4f + 0.6f * smooth01(0.f, 0.08f, age));
            const float ph = 2.f * 3.14159265f * (2.2f * u * s.L / size) + j * 3.14159265f - C.tau * 9.f;
            const float ra = p.sa * std::cos(ph), rb = p.sb * std::cos(ph), rz = std::sin(ph);
            const float hw = size * 0.040f * (0.35f + 0.65f * (1 - u)) * smooth01(0.f, 0.05f, age) + 0.5f * C.px;
            V3 c0 = toWorld(C, rt.pl, s, p.a, p.b, 0);
            V3 w0 = toWorld(C, rt.pl, s, p.a + ra * rho, p.b + rb * rho, rz * rho);
            // the band spans along the thrust and a little around it, so it twists as it wraps
            const float ba = p.ta * 0.75f + ra * 0.6f, bb = p.tb * 0.75f + rb * 0.6f, bz = rz * 0.6f;
            V3 w1 = toWorld(C, rt.pl, s, p.a + ra * rho + ba * 4.f, p.b + rb * rho + bb * 4.f, rz * rho + bz * 4.f);
            SV& q = v[(size_t)i];
            float x1, y1, d1, cx, cy, cd;
            q.ok = proj(C, w0, q.x, q.y, q.depth) && proj(C, w1, x1, y1, d1) && proj(C, c0, cx, cy, cd);
            q.sx = (x1 - q.x) / 4.f; q.sy = (y1 - q.y) / 4.f;
            const float kk = std::max(0.05f, std::sqrt(q.sx * q.sx + q.sy * q.sy));
            q.eIn = q.eOut = hw + 2.f / kk;
            q.u = u; q.l = lenAt(s, u) * 1.3f; q.aux = hw;
            // depth relative to the axis decides front/back
            q.depth = q.depth - cd; refDepth = 0;
        }
        const float fade = C.P.opacity * (1 - smooth01(0.4f, 0.95f, rt.dissolve));
        auto shade = [&](const Frag& f) {
            const float hw = f.aux;
            const float dpx = (hw - std::fabs(f.d)) * f.k;
            const float cov = aa(dpx);
            if (cov <= 0.002f) return;
            Band b;
            b.x = f.x; b.y = f.y; b.s = sat((f.d + hw) / (2 * hw)); b.cov = cov; b.l = f.l;
            b.W = std::max(1.f, 2 * hw); b.k = f.k; b.pxOut = dpx; b.pxIn = dpx; b.age = 0.2f;
            b.erode = sat(rt.dissolve * 1.3f - 0.2f); b.layer = 2 + j; b.seed = sd;
            b.nx = f.nx; b.ny = f.ny; b.tx = f.tx; b.ty = f.ty; b.tube = 1; b.fade = fade * smooth01(0.f, 0.15f, f.u);
            b.along = f.u;
            shadeBand(C, b);
        };
        strip(C, v, shade, depthSel, refDepth);
    }
}

/* ============================================================== impacts */
inline void impactFrame(const Ctx& C, const Stroke& s, const StrokeRT& rt, float& ia, float& Ia, float& Ib,
                        PathPt& pe) {
    pe = pathAt(s, 1.f);
    ia = C.tau - cutTime(C, s, 1.f);
    Ia = pe.a; Ib = pe.b; (void)rt;
}

inline void drawImpact(Ctx& C, const Stroke& s, const StrokeRT& rt) {
    if (!s.impactEnd || C.P.impact <= 0.01f || s.type == SH_FOLLOW) return;
    float ai, Ia, Ib; PathPt pe;
    impactFrame(C, s, rt, ai, Ia, Ib, pe);
    if (ai < 0) return;
    const float life = 0.30f * C.D + 0.12f;
    if (ai > life) return;
    const float sz = C.P.size * (s.type == SH_THRUST ? 0.95f : 0.80f) * std::sqrt(C.P.impact);
    const int M = (int)std::round(5 + 7 * std::min(1.5f, C.P.impact));
    const float Wr = C.P.sheetWidth * C.S.width;
    const float fadeAll = C.P.opacity * (1 - smooth01(0.6f, 1.f, ai / life));
    // spikes: a crown of sheets thrown off where the cut ends
    if (C.want(P_SPRAY) && C.S.kind != K_BOLT) {
        for (int j = 0; j < M; ++j) {
            const uint32_t sd = s.seed * 3301u + (uint32_t)j * 1009u;
            const float r1 = nz::h01(sd), r2 = nz::h01(sd + 1), r3 = nz::h01(sd + 2), r4 = nz::h01(sd + 3);
            // fan around the forward direction, leaning outward
            const float spread = s.type == SH_THRUST ? 2.4f : 1.9f;
            const float ang = ((j + 0.5f) / M - 0.5f) * spread + (r1 - 0.5f) * 0.3f + 0.35f;
            const float ca = std::cos(ang), sa = std::sin(ang);
            const float da = pe.ta * ca + pe.sa * sa, db = pe.tb * ca + pe.sb * sa;
            const float pa = -db, pb = da;
            const float Lj = sz * (0.35f + 0.75f * r2 * r2);
            const float ext = easeOut3(ai / 0.16f);
            const float root = smooth01(0.30f, 0.95f, ai / life) * 0.85f;
            const float w0 = std::max(1.5f * C.px, Wr * (0.12f + 0.16f * r3) * (s.type == SH_THRUST ? 1.2f : 1.f)
                                       * (!C.cel && (C.S.kind == K_LIQUID || C.S.kind == K_BLOOD) ? 0.5f : 1.f));
            const float bendJ = (r4 - 0.5f) * 0.5f;
            const int N = 14;
            std::vector<SV> v((size_t)N + 1);
            for (int i = 0; i <= N; ++i) {
                const float q = root + (1 - root) * (float)i / N;
                const float dist = q * Lj * ext;
                const float a = Ia + da * dist + pa * bendJ * q * q * Lj * 0.3f;
                const float b = Ib + db * dist + pb * bendJ * q * q * Lj * 0.3f;
                V3 w0v = toWorld(C, rt.pl, s, a, b, 0);
                V3 w1v = toWorld(C, rt.pl, s, a + pa * 4.f, b + pb * 4.f, 0);
                const float sag = 900.f * C.px * C.S.gravity * ai * ai * q * q;
                w0v.y += sag * rt.pl.wpp; w1v.y += sag * rt.pl.wpp;
                SV& sv = v[(size_t)i];
                float x1, y1, d1;
                sv.ok = proj(C, w0v, sv.x, sv.y, sv.depth) && proj(C, w1v, x1, y1, d1);
                sv.sx = (x1 - sv.x) / 4.f; sv.sy = (y1 - sv.y) / 4.f;
                const float hw = w0 * std::pow(std::max(0.f, 1 - q), 1.15f) * (0.55f + 0.45f * (1 - q)) + 0.3f * C.px;
                const float kk = std::max(0.05f, std::sqrt(sv.sx * sv.sx + sv.sy * sv.sy));
                sv.eIn = sv.eOut = hw + 2.f / kk;
                sv.u = q; sv.l = dist; sv.aux = hw;
            }
            auto shade = [&](const Frag& f) {
                const float hw = f.aux;
                const float dpx = (hw - std::fabs(f.d)) * f.k;
                const float cov = aa(dpx);
                if (cov <= 0.002f) return;
                Band b;
                b.x = f.x; b.y = f.y; b.s = sat((f.d + hw) / (2 * hw)); b.cov = cov; b.l = f.l + j * 97.f;
                b.W = std::max(1.f, 2 * hw); b.k = f.k; b.pxOut = dpx; b.pxIn = dpx; b.age = ai;
                b.erode = sat(ai / life - 0.4f); b.layer = 3; b.seed = sd;
                b.nx = f.nx; b.ny = f.ny; b.tx = f.tx; b.ty = f.ty; b.tube = 1;
                b.fade = fadeAll; b.along = 1.f - f.u * 0.5f;
                if (C.S.kind == K_FLAME || C.S.kind == K_SMOKE || C.S.kind == K_LIGHT) b.s = sat(std::fabs(f.d) / hw);
                shadeBand(C, b);
            };
            strip(C, v, shade);
        }
    }
    // flash: a short star of light at the moment of impact
    const float flashT = C.cel ? 1.5f / std::max(1.f, C.P.holdRate) : 0.12f;
    if (C.want(P_CORE) && ai < flashT) {
        const float f = C.cel ? 0.6f : std::sin(3.14159265f * sat(ai / flashT));
        V3 w = toWorld(C, rt.pl, s, Ia, Ib, 0);
        float x, y, dd;
        if (!proj(C, w, x, y, dd)) return;
        const float R = sz * 0.65f * f * (s.type == SH_THRUST ? 1.2f : 1.f);
        const int rays = 8;
        const int x0 = std::max(C.F.x0, (int)(x - R - 2)), x1 = std::min(C.F.x0 + C.F.w - 1, (int)(x + R + 2));
        const int y0 = std::max(C.F.y0, (int)(y - R - 2)), y1 = std::min(C.F.y0 + C.F.h - 1, (int)(y + R + 2));
        float em[3], hi[3], ink[3]; tinted(C, C.S.emit, em); tinted(C, C.S.hi, hi); tinted(C, C.S.ink, ink);
        const float rot = nz::h01(s.seed + 5u) * 3.f;
        for (int py = y0; py <= y1; ++py) for (int px = x0; px <= x1; ++px) {
            const float dx = px + .5f - x, dy = py + .5f - y;
            const float r = std::sqrt(dx * dx + dy * dy);
            if (r > R + 1) continue;
            const float a = std::atan2(dy, dx) + rot;
            const bool soft = !C.cel && (C.S.kind == K_LIQUID || C.S.kind == K_BLOOD || C.S.kind == K_INK);
            const float ray = soft ? 0.f : std::pow(std::fabs(std::cos(a * rays * 0.5f)), 10.f);
            const float len = R * (0.25f + 0.75f * ray);
            const float inside = aa(len - r);
            if (C.cel) {
                const float rim = aa(len + 1.5f * C.px - r) - inside;
                C.F.over(px, py, ink[0], ink[1], ink[2], rim * fadeAll * 0.8f);
                C.F.over(px, py, hi[0], hi[1], hi[2], inside * fadeAll);
            } else {
                const float g = soft ? std::exp(-r / (0.06f * R + 1)) * 1.4f
                                     : std::exp(-r / (0.08f * R + 1)) * 3.f + inside * std::exp(-r / (0.35f * R + 1)) * 1.6f;
                const float I = g * f * fadeAll * C.P.exposure;
                for (int k = 0; k < 3; ++k) (void)k;
                C.F.add(px, py, mixf(em[0], 1, 0.6f) * I, mixf(em[1], 1, 0.6f) * I, mixf(em[2], 1, 0.6f) * I);
            }
        }
    }
}

/* ============================================================ particles */
template <class Fn>
inline void capsule(Ctx& C, float x0, float y0, float x1, float y1, float r0, float r1, Fn&& fn) {
    const float R = std::max(r0, r1) + 1.5f;
    int bx0 = (int)std::floor(std::min(x0, x1) - R), bx1 = (int)std::ceil(std::max(x0, x1) + R);
    int by0 = (int)std::floor(std::min(y0, y1) - R), by1 = (int)std::ceil(std::max(y0, y1) + R);
    bx0 = std::max(bx0, C.F.x0); by0 = std::max(by0, C.F.y0);
    bx1 = std::min(bx1, C.F.x0 + C.F.w - 1); by1 = std::min(by1, C.F.y0 + C.F.h - 1);
    if (bx0 > bx1 || by0 > by1) return;
    const float dx = x1 - x0, dy = y1 - y0, L2 = std::max(1e-6f, dx * dx + dy * dy);
    for (int y = by0; y <= by1; ++y) for (int x = bx0; x <= bx1; ++x) {
        const float px = x + 0.5f - x0, py = y + 0.5f - y0;
        const float t = sat((px * dx + py * dy) / L2);
        const float ex = px - dx * t, ey = py - dy * t;
        const float dist = std::sqrt(ex * ex + ey * ey);
        const float r = mixf(r0, r1, t);
        if (dist > r + 1.2f) continue;
        fn(x, y, dist, r, t, ex, ey);
    }
}

inline void dropReal(Ctx& C, float x0, float y0, float x1, float y1, float r, float a, bool blood) {
    if (r < 0.9f) {
        // sub-pixel spray: a lit speck
        const float lv = std::clamp(0.35f + 0.7f * C.env.key, 0.45f, 1.0f);
        capsule(C, x0, y0, x1, y1, 0.75f, 0.75f, [&](int x, int y, float d, float rr, float, float, float) {
            const float cov = aa(rr - d) * a * (0.5f + 0.5f * r);
            if (blood) C.F.over(x, y, C.col[1][0], C.col[1][1], C.col[1][2], cov);
            else { C.F.over(x, y, lv, lv, lv * 1.02f, cov * 0.7f); C.F.add(x, y, 0.08f * cov, 0.08f * cov, 0.09f * cov); }
        });
        return;
    }
    capsule(C, x0, y0, x1, y1, r * 0.55f, r, [&](int x, int y, float d, float rr, float, float ex, float ey) {
        const float cov = aa(rr - d) * a;
        if (cov <= 0.003f) return;
        const float q = sat(d / std::max(0.5f, rr));
        const float fz = std::sqrt(std::max(0.f, 1 - q * q));
        const float inv = 1.f / std::max(1e-3f, d);
        liquidPixel(C, x, y, ex * inv * q, ey * inv * q, fz + 0.05f, 2 * rr * fz, cov, blood ? 0.3f : 1.0f,
                    blood ? 0.04f : 0.02f, 80.f, 1.f, blood);
    });
}

inline void dropCel(Ctx& C, float x0, float y0, float x1, float y1, float r, float a) {
    float ink[3], hi[3]; tinted(C, C.S.ink, ink); tinted(C, C.S.hi, hi);
    const float lw = std::max(0.9f, 1.1f * C.px);
    const bool liquid = C.S.kind == K_LIQUID;
    capsule(C, x0, y0, x1, y1, 0.f, r, [&](int x, int y, float d, float rr, float t, float, float) {
        const float fill = aa(rr - d);
        const float rim = aa(rr + lw - d) - fill;
        if (fill + rim <= 0.003f) return;
        C.F.over(x, y, ink[0], ink[1], ink[2], (fill + rim) * a);
        const float* body = liquid ? C.col[0] : C.col[0];
        const float* mid = C.col[1];
        // two tone: light top-left, shaded bottom-right of the bead
        float col[3]; for (int k = 0; k < 3; ++k) col[k] = t > 0.7f ? body[k] : mixf(body[k], mid[k], 0.6f);
        C.F.over(x, y, col[0], col[1], col[2], fill * a);
        (void)hi;
    });
    if (r > 2.5f) {
        const float hx = x1 - 0.3f * r, hy = y1 - 0.3f * r;
        capsule(C, hx, hy, hx, hy, 0.28f * r, 0.28f * r, [&](int x, int y, float d, float rr, float, float, float) {
            C.F.over(x, y, hi[0], hi[1], hi[2], aa(rr - d) * a);
        });
    }
}

inline void emitStreak(Ctx& C, float x0, float y0, float x1, float y1, float r, const float* col, float I) {
    capsule(C, x0, y0, x1, y1, r, r, [&](int x, int y, float d, float rr, float, float, float) {
        const float q = d / std::max(0.4f, rr);
        const float g = std::exp(-q * q * 1.2f) * I;
        if (g > 0.002f) C.F.add(x, y, col[0] * g, col[1] * g, col[2] * g);
    });
}

inline void softDot(Ctx& C, float x, float y, float r, const float* col, float a) {
    capsule(C, x, y, x, y, r, r, [&](int px, int py, float d, float rr, float, float, float) {
        const float q = d / std::max(0.4f, rr);
        const float g = std::max(0.f, 1 - q * q);
        C.F.over(px, py, col[0], col[1], col[2], g * g * a);
    });
}

inline void polyFill(Ctx& C, const float* xs, const float* ys, int n, const float* col, float a,
                     const float* rimCol, float rimPx) {
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    for (int i = 0; i < n; ++i) { bx0 = std::min(bx0, xs[i]); bx1 = std::max(bx1, xs[i]); by0 = std::min(by0, ys[i]); by1 = std::max(by1, ys[i]); }
    const int X0 = std::max(C.F.x0, (int)std::floor(bx0 - rimPx - 1)), X1 = std::min(C.F.x0 + C.F.w - 1, (int)std::ceil(bx1 + rimPx + 1));
    const int Y0 = std::max(C.F.y0, (int)std::floor(by0 - rimPx - 1)), Y1 = std::min(C.F.y0 + C.F.h - 1, (int)std::ceil(by1 + rimPx + 1));
    for (int y = Y0; y <= Y1; ++y) for (int x = X0; x <= X1; ++x) {
        const float px = x + .5f, py = y + .5f;
        // signed distance to a convex polygon (positive inside), CCW or CW
        float sd = 1e9f; float area = 0;
        for (int i = 0, j = n - 1; i < n; j = i++) area += xs[j] * ys[i] - xs[i] * ys[j];
        const float sg = area > 0 ? 1.f : -1.f;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            const float ex = xs[i] - xs[j], ey = ys[i] - ys[j];
            const float el = std::sqrt(ex * ex + ey * ey) + 1e-6f;
            const float dd = sg * ((px - xs[j]) * ey - (py - ys[j]) * ex) / el;
            sd = std::min(sd, -dd);
        }
        const float fill = aa(sd);
        if (rimCol) {
            const float rim = aa(sd + rimPx) - fill;
            if (rim > 0) C.F.over(x, y, rimCol[0], rimCol[1], rimCol[2], rim * a);
        }
        if (fill > 0) C.F.over(x, y, col[0], col[1], col[2], fill * a);
    }
}

struct Particle { float x, y, px, py, r, life, age, depth; uint32_t id; float spin; };

// Every stroke sheds three families: drops thrown off the far edge as the blade
// passes; debris released when the sheet breaks up; fine mist. Positions are
// closed-form ballistic in the slash plane plus world gravity.
inline void drawParticles(Ctx& C, const Stroke& s, const StrokeRT& rt) {
    if (!C.want(P_SPRAY)) return;
    const Style& S = C.S;
    const float amt = C.P.droplets * S.drops;
    const float mist = C.P.mist * S.mist;
    const float size = C.P.size;
    const float Wr = std::max(6.f, C.P.sheetWidth * S.width);
    const float shutter = C.cel ? 0.f : 1.f / 48.f;
    const float g = 1500.f * C.px * S.gravity;
    const float endFade = 1 - smooth01(0.85f, 1.0f, C.tau / std::max(1e-3f, C.D + s.t0));
    struct Fam { int n; int kind; };   // 0 shed, 1 breakup, 2 mist, 3 impact
    const float lenK = std::max(0.4f, s.L / (1.6f * size));
    const float pkMul = S.pk == PK_ZAP ? 0.22f : (S.pk == PK_EMBER ? 0.55f : 1.f);
    const int nShed = (int)((C.cel ? 55 : 110) * amt * lenK * pkMul), nBreak = (int)(90 * amt * lenK * pkMul), nMist = (S.pk == PK_ZAP) ? 0 : (C.cel ? (int)(30 * mist * lenK) : (int)(420 * mist * lenK * (S.pk == PK_EMBER ? 0.4f : 1.f)));
    const int nImpact = (s.impactEnd && s.type != SH_FOLLOW) ? (int)((C.cel ? 50 : 150) * amt * C.P.impact) : 0;
    Fam fams[4] = { { nShed, 0 }, { nBreak, 1 }, { nMist, 2 }, { nImpact, 3 } };
    for (const Fam& fm : fams) {
        for (int i = 0; i < fm.n; ++i) {
            const uint32_t sd = s.seed * 2654435761u + (uint32_t)fm.kind * 0x51ED27u + (uint32_t)i * 0x9E3779B1u;
            const float h1 = nz::h01(sd), h2 = nz::h01(sd + 1), h3 = nz::h01(sd + 2), h4 = nz::h01(sd + 3);
            const float h5 = nz::h01(sd + 4), h6 = nz::h01(sd + 5), h7 = nz::h01(sd + 6);
            float ub, tb;
            if (fm.kind == 3) { ub = 1.f; tb = cutTime(C, s, 1.f) + h2 * 0.05f; }
            else if (fm.kind == 1) { ub = h1; tb = s.t0 + C.Td + h2 * 0.55f * (C.D - C.Td); }
            else { ub = h1; tb = (s.type == SH_FOLLOW ? C.tau - (1 - ub) * C.P.followSeconds : cutTime(C, s, ub)) + h2 * 0.06f; }
            if (ub > rt.head + 1e-4f && fm.kind != 3) continue;
            float age = C.tau - tb;
            const float life = (fm.kind == 2 ? 0.35f : 0.75f) * (0.5f + h3) * std::max(0.4f, C.D);
            if (age <= 0 || age > life) continue;
            const PathPt p = pathAt(s, ub);
            float sgn = C.P.side == SIDE_IN ? -1.f : 1.f;
            if (C.P.side == SIDE_BOTH) sgn = h7 > 0.5f ? 1.f : -1.f;
            const float ageCut = std::max(0.f, tb - cutTime(C, s, ub));
            const float Wb = s.type == SH_FOLLOW ? C.P.sheetWidth * S.width : sheetWidthAt(C, s, ub, std::max(0.05f, ageCut + 0.05f));
            float a0, b0, va, vb;
            if (fm.kind == 3) {
                const float ang = (h4 - 0.5f) * 2.6f + 0.35f;
                const float da = p.ta * std::cos(ang) + p.sa * std::sin(ang), db = p.tb * std::cos(ang) + p.sb * std::sin(ang);
                const float sp = size * (1.2f + 2.6f * h5);
                a0 = p.a; b0 = p.b; va = da * sp; vb = db * sp;
            } else {
                const float off = Wb * (fm.kind == 1 ? h4 * 1.0f : 0.55f + 0.6f * h4) * sgn;
                a0 = p.a + p.sa * off; b0 = p.b + p.sb * off;
                const float out = size * (fm.kind == 2 ? 0.6f + 1.2f * h5 : 0.3f + 1.4f * h5) * sgn;
                const float fwd = size * (fm.kind == 1 ? 0.2f * (h6 - 0.3f) : 0.5f + 1.6f * h6) * (s.type == SH_FOLLOW ? 0.4f : 1.f);
                va = p.sa * out + p.ta * fwd; vb = p.sb * out + p.tb * fwd;
            }
            // drag: velocity decays, light particles more
            const float dragK = (fm.kind == 2 ? 5.5f : 2.2f) * (S.kind == K_SILK || S.kind == K_AIR ? 1.6f : 1.f);
            auto posAt = [&](float t, float& a, float& b, float& yw) {
                const float k = (1 - std::exp(-dragK * t)) / dragK;
                a = a0 + va * k; b = b0 + vb * k;
                yw = 0.5f * g * t * t;
            };
            float a, b, yw, ap, bp, ywp;
            posAt(age, a, b, yw);
            posAt(std::max(0.f, age - shutter), ap, bp, ywp);
            // flutter for light debris
            if (S.kind == K_SILK || S.kind == K_AIR || S.kind == K_SMOKE || S.kind == K_LIGHT) {
                const float fl = size * 0.08f * std::sin(age * (6.f + 5.f * h6) + h1 * 6.28f);
                a += p.sa * fl; b += p.sb * fl;
            }
            const float zc = (h7 - 0.5f) * size * 0.8f * (1 - std::exp(-2.f * age));
            V3 w = toWorld(C, rt.pl, s, a, b, zc), wp = toWorld(C, rt.pl, s, ap, bp, zc);
            w.y += (yw + rt.fall) * rt.pl.wpp; wp.y += (ywp + rt.fall) * rt.pl.wpp;
            float x, y, dz, xp, yp, dzp;
            if (!proj(C, w, x, y, dz) || !proj(C, wp, xp, yp, dzp)) continue;
            const float scl = C.P.cam.scaleAt(dz) * rt.pl.wpp;
            const float lifeQ = age / life;
            float fa = C.P.opacity * endFade * (1 - smooth01(0.7f, 1.f, lifeQ));
            if (fm.kind == 2) fa *= 0.6f;
            if (fa <= 0.003f) continue;
            float r;
            if (fm.kind == 2) r = (0.5f + 1.1f * h5 * h5) * C.px;
            else r = (0.8f + 0.06f * Wr / C.px * std::pow(h5, 4.f) + 1.4f * h3) * C.px;
            r *= scl;
            if (C.cel && fm.kind == 2) r = std::max(r, 1.2f * C.px);
            const float r1 = nz::h01(sd + 9);
            switch (S.pk) {
            case PK_DROP: case PK_BLOOD:
                if (C.cel) {
                    // throw direction gives the teardrop its tail
                    const float vx = x - xp, vy = y - yp;
                    const float vl = std::sqrt(vx * vx + vy * vy);
                    float tx = x - (vl > 0.01f ? vx / vl : 0) * r * 2.2f, ty = y - (vl > 0.01f ? vy / vl : 0) * r * 2.2f;
                    if (fm.kind == 2) { softDot(C, x, y, r * 0.8f, C.col[0], fa); break; }
                    // cel drops use the sheet position as the motion reference instead of shutter
                    float ap2, bp2, yw2; posAt(std::max(0.f, age - 0.03f), ap2, bp2, yw2);
                    V3 w2 = toWorld(C, rt.pl, s, ap2, bp2, zc); w2.y += (yw2 + rt.fall) * rt.pl.wpp;
                    float x2, y2, d2;
                    if (proj(C, w2, x2, y2, d2)) {
                        const float vx2 = x - x2, vy2 = y - y2, vl2 = std::sqrt(vx2 * vx2 + vy2 * vy2);
                        if (vl2 > 0.3f) { tx = x - vx2 / vl2 * r * (1.6f + std::min(2.5f, vl2 / r * 0.3f)); ty = y - vy2 / vl2 * r * (1.6f + std::min(2.5f, vl2 / r * 0.3f)); }
                    }
                    dropCel(C, tx, ty, x, y, std::max(1.f, r), fa);
                } else dropReal(C, xp, yp, x, y, r, fa, S.pk == PK_BLOOD);
                break;
            case PK_EMBER: {
                const float T = std::max(900.f, 1700.f + 1200.f * h4 - 1400.f * age);
                float bb[3]; photo::blackbody(T, bb);
                float tb3[3]; tinted(C, bb, tb3);
                if (C.cel) {
                    float c[3]; for (int k = 0; k < 3; ++k) c[k] = T > 1900 ? C.col[0][k] : C.col[1][k];
                    capsule(C, xp, yp, x, y, std::max(1.f, r * 0.7f), std::max(1.f, r * 0.7f), [&](int px, int py, float d, float rr, float, float, float) {
                        C.F.over(px, py, c[0], c[1], c[2], aa(rr - d) * fa); });
                    C.F.add((int)x, (int)y, 0.2f * fa, 0.1f * fa, 0);
                } else {
                    const float I = (1.5f + 2.f * h6) * fa * C.P.exposure * sat((T - 850.f) / 900.f);
                    float xs = xp, ys = yp;
                    if (std::fabs(x - xp) + std::fabs(y - yp) < 0.5f) { xs = x - 0.5f; ys = y; }
                    emitStreak(C, xs, ys, x, y, std::max(0.6f, r * 0.55f), tb3, I);
                }
                break;
            }
            case PK_ZAP: {
                if (lifeQ > 0.5f) break;
                float em[3]; tinted(C, S.emit, em);
                const uint32_t fsd = flickSeed(C, sd);
                float lx = x, ly = y;
                const float seg = r * 6.f + 4.f * C.px;
                for (int k = 0; k < 3; ++k) {
                    const float an = nz::h01(fsd + k) * 6.2832f;
                    const float nx2 = lx + std::cos(an) * seg, ny2 = ly + std::sin(an) * seg;
                    if (C.cel) {
                        capsule(C, lx, ly, nx2, ny2, 1.1f * C.px, 1.1f * C.px, [&](int px, int py, float d, float rr, float, float, float) {
                            C.F.over(px, py, C.col[0][0], C.col[0][1], C.col[0][2], aa(rr - d) * fa); });
                        C.F.add((int)lx, (int)ly, em[0] * 0.3f * fa, em[1] * 0.3f * fa, em[2] * 0.3f * fa);
                    } else emitStreak(C, lx, ly, nx2, ny2, 0.7f * C.px, em, 2.2f * fa * C.P.exposure);
                    lx = nx2; ly = ny2;
                }
                break;
            }
            case PK_SHARD: {
                if (fm.kind == 2) {
                    float fr[3] = { .9f, .96f, 1.f };
                    softDot(C, x, y, r * (C.cel ? 0.8f : 1.2f), fr, fa * (C.cel ? 0.9f : 0.35f));
                    break;
                }
                const float sz = r * 2.4f;
                const float rot = h6 * 6.28f + age * (5.f + 8.f * h4);
                const float flip = std::cos(age * (7.f + 6.f * h5) + h3 * 6.f);
                float xs[3], ys[3];
                for (int k = 0; k < 3; ++k) {
                    const float an = rot + k * 2.094f + (k == 0 ? 0.f : 0.25f * (h7 - 0.5f));
                    const float len = sz * (k == 0 ? 1.6f : 0.8f);
                    const float lx = std::cos(an) * len, ly = std::sin(an) * len * (0.25f + 0.75f * std::fabs(flip));
                    xs[k] = x + lx; ys[k] = y + ly;
                }
                float ink[3]; tinted(C, S.ink, ink);
                if (C.cel) {
                    const float* fc = flip > 0 ? C.col[0] : C.col[1];
                    polyFill(C, xs, ys, 3, fc, fa, ink, std::max(0.8f, 1.f * C.px));
                } else {
                    const float lv = std::clamp(0.4f + 0.6f * C.env.key, 0.45f, 1.f);
                    float c[3] = { lv * 0.85f, lv * 0.93f, lv };
                    polyFill(C, xs, ys, 3, c, fa * (0.35f + 0.4f * std::fabs(flip)), nullptr, 0);
                    const float glint = std::pow(std::max(0.f, flip), 18.f) * 3.f * fa;
                    if (glint > 0.02f) emitStreak(C, x, y, x + 0.1f, y, std::max(0.8f, sz * 0.4f), c, glint);
                }
                break;
            }
            case PK_STAR: {
                float em[3]; tinted(C, S.emit, em);
                const float tw = 0.5f + 0.5f * std::sin(age * 25.f + h4 * 6.28f);
                const float sz = r * (2.5f + 3.f * h6);
                if (C.cel) {
                    float xs[8], ys[8];
                    for (int k = 0; k < 8; ++k) {
                        const float an = k * 0.7854f, rr = (k & 1) ? sz * 0.22f : sz;
                        xs[k] = x + std::cos(an) * rr; ys[k] = y + std::sin(an) * rr;
                    }
                    // a 4-point star is not convex: draw it as two thin diamonds
                    float dx1[4] = { x - sz, x, x + sz, x }, dy1[4] = { y, y - sz * 0.22f, y, y + sz * 0.22f };
                    float dx2[4] = { x, x + sz * 0.22f, x, x - sz * 0.22f }, dy2[4] = { y - sz, y, y + sz, y };
                    (void)xs; (void)ys;
                    polyFill(C, dx1, dy1, 4, C.col[0], fa, C.col[2], 0.9f * C.px);
                    polyFill(C, dx2, dy2, 4, C.col[0], fa, C.col[2], 0.9f * C.px);
                } else {
                    const float I = (0.8f + 1.6f * tw) * fa * C.P.exposure;
                    emitStreak(C, x - sz, y, x + sz, y, 0.6f * C.px, em, I * 0.8f);
                    emitStreak(C, x, y - sz, x, y + sz, 0.6f * C.px, em, I * 0.8f);
                    emitStreak(C, x, y, x + 0.01f, y, r * 0.9f, em, I * 1.5f);
                }
                break;
            }
            case PK_MOTE: {
                float base[3], rim[3]; tinted(C, S.base, base); tinted(C, S.deep, rim);
                if (h4 > 0.75f) {
                    if (C.cel) softDot(C, x, y, std::max(1.f, r * 0.8f), rim, fa);
                    else emitStreak(C, xp, yp, x, y, std::max(0.6f, r * 0.6f), rim, 1.2f * fa * C.P.exposure);
                } else softDot(C, x, y, r * (fm.kind == 2 ? 3.f : 2.f), base, fa * (C.cel ? 1.f : 0.6f));
                break;
            }
            case PK_DUST: {
                const float lv = std::clamp(0.35f + 0.6f * C.env.key, 0.4f, 1.f);
                if (h4 > 0.8f && fm.kind != 2) {
                    // a leaf: a tumbling lens
                    const float sz = r * 3.f, rot = h6 * 6.28f + age * 9.f, fl = std::cos(age * 11.f + h3 * 6.f);
                    float xs[6], ys[6];
                    for (int k = 0; k < 6; ++k) {
                        const float t = k / 5.f * 3.14159f;
                        const float lx = std::cos(t) * sz, ly = std::sin(t) * sz * 0.38f * (k < 3 ? 1 : 1);
                        const float ly2 = (k == 0 || k == 5) ? 0 : ly;
                        xs[k] = x + std::cos(rot) * lx - std::sin(rot) * ly2 * fl;
                        ys[k] = y + std::sin(rot) * lx + std::cos(rot) * ly2 * fl;
                    }
                    float leaf[3] = { .45f * lv, .62f * lv, .30f * lv };
                    float ink[3]; tinted(C, S.ink, ink);
                    polyFill(C, xs, ys, 6, leaf, fa, C.cel ? ink : nullptr, 0.9f * C.px);
                } else {
                    float c[3] = { .78f * lv, .80f * lv, .78f * lv };
                    if (C.cel) for (int k = 0; k < 3; ++k) c[k] = C.col[0][k];
                    softDot(C, x, y, std::max(0.7f, r * 0.7f), c, fa * (C.cel ? 0.9f : 0.45f));
                }
                break;
            }
            case PK_SPLAT: {
                float base[3]; tinted(C, S.base, base);
                const float rr = r * (fm.kind == 2 ? 0.7f : 1.25f);
                capsule(C, xp, yp, x, y, rr * 0.7f, rr, [&](int px, int py, float d, float r2, float, float, float) {
                    C.F.over(px, py, base[0], base[1], base[2], aa(r2 - d) * fa); });
                break;
            }
            case PK_PETAL: {
                if (fm.kind == 2 && h4 < 0.6f) { softDot(C, x, y, r * 1.2f, C.col[0], fa * 0.6f); break; }
                const float sz = (7.f + 9.f * h6) * C.px * scl;
                const float rot = h6 * 6.28f + age * (2.f + 4.f * h4), fl = std::cos(age * (5.f + 4.f * h5) + h3 * 6.f);
                float xs[9], ys[9];
                for (int k = 0; k < 9; ++k) {
                    // a sakura petal: rounded, with a notch at the tip
                    const float t = (float)k / 8.f;
                    float lx = (t - 0.5f) * 2.f * sz;
                    float ly = std::sqrt(std::max(0.f, 1 - (2 * t - 1) * (2 * t - 1))) * sz * 0.55f;
                    if (k == 8) { lx = sz * 0.75f; ly = 0; }
                    xs[k] = lx; ys[k] = ly;
                }
                float px2[16], py2[16]; int n = 0;
                for (int k = 0; k < 8; ++k) { px2[n] = xs[k]; py2[n] = ys[k]; ++n; }
                px2[n] = sz * 0.75f; py2[n] = 0; ++n;                 // notch
                for (int k = 7; k >= 1; --k) { px2[n] = xs[k]; py2[n] = -ys[k]; ++n; }
                // the notch makes it concave: fill as two convex halves
                float hx1[9], hy1[9], hx2[9], hy2[9];
                for (int k = 0; k < 9; ++k) {
                    const float lx = px2[k], ly = py2[k] * fl;
                    hx1[k] = x + std::cos(rot) * lx - std::sin(rot) * ly; hy1[k] = y + std::sin(rot) * lx + std::cos(rot) * ly;
                }
                for (int k = 0; k < 8; ++k) {
                    const int src = k < 7 ? 8 + k : 0;
                    const float lx = px2[src < n ? src : 0], ly = (src < n ? py2[src] : 0) * fl;
                    hx2[k] = x + std::cos(rot) * lx - std::sin(rot) * ly; hy2[k] = y + std::sin(rot) * lx + std::cos(rot) * ly;
                }
                float col[3];
                const float lv = C.cel ? 1.f : std::clamp(0.45f + 0.6f * C.env.key, 0.5f, 1.05f);
                for (int k = 0; k < 3; ++k) col[k] = lv * mixf(C.col[1][k], C.col[0][k], 0.5f + 0.5f * std::fabs(fl));
                float ink[3]; tinted(C, S.deep, ink);
                polyFill(C, hx1, hy1, 9, col, fa, C.cel ? ink : nullptr, 0.8f * C.px);
                polyFill(C, hx2, hy2, 8, col, fa, C.cel ? ink : nullptr, 0.8f * C.px);
                break;
            }
            default: break;
            }
        }
    }
}

/* ========================================================== speed lines */
inline float plateLum(const Ctx& C, float x, float y) {
    if (!C.plate || !C.plate->base || C.P.effectOnly || C.plate->w < 1 || C.plate->h < 1) return 0.3f;
    const int xi = std::max(0, std::min(C.plate->w - 1, (int)x)), yi = std::max(0, std::min(C.plate->h - 1, (int)y));
    const PF_Pixel& p = C.plate->row(yi)[xi];
    return (0.3f * p.red + 0.59f * p.green + 0.11f * p.blue) / 255.f;
}
inline void drawSpeedLines(Ctx& C, const std::vector<Stroke>& strokes, const std::vector<StrokeRT>& rts) {
    if (!C.want(P_SPRAY) || C.P.speedLines <= 0.01f || strokes.empty()) return;
    const Stroke& s = strokes[0];
    const StrokeRT& rt = rts[0];
    const float t0 = s.t0 + C.A * 0.6f, t1 = s.t0 + C.Td + 0.25f * (C.D - C.Td);
    const float vis = smooth01(t0, t0 + 0.04f, C.tau) * (1 - smooth01(C.Td + s.t0, t1, C.tau));
    if (vis <= 0.003f) return;
    const float amt = C.P.speedLines * vis * C.P.opacity;
    const int idx = (int)std::floor(C.tau * (C.cel ? C.P.holdRate : 24.f) + 1e-4f);
    const uint32_t bs = s.seed * 97u + (uint32_t)idx * 7u;
    float lineCol[3];
    if (C.cel) tinted(C, C.S.hi, lineCol);
    else { const float lv = std::clamp(0.5f + 0.6f * C.env.key, 0.6f, 1.f); lineCol[0] = lineCol[1] = lineCol[2] = lv; }
    if (C.S.kind == K_INK || C.S.kind == K_SMOKE) { lineCol[0] = lineCol[1] = lineCol[2] = C.cel ? 0.02f : 0.05f; }
    const float diag = std::sqrt((float)C.W * C.W + (float)C.H * C.H);
    if (s.type == SH_THRUST) {
        // parallel lines along the thrust
        const PathPt p0 = pathAt(s, 0), p1 = pathAt(s, 1);
        V3 w0 = toWorld(C, rt.pl, s, p0.a, p0.b, 0), w1 = toWorld(C, rt.pl, s, p1.a, p1.b, 0);
        float x0, y0, x1, y1, d0, d1;
        if (!proj(C, w0, x0, y0, d0) || !proj(C, w1, x1, y1, d1)) return;
        float dx = x1 - x0, dy = y1 - y0; const float dl = std::sqrt(dx * dx + dy * dy) + 1e-3f; dx /= dl; dy /= dl;
        const int N = 46;
        for (int i = 0; i < N; ++i) {
            const uint32_t sd = bs + (uint32_t)i * 7919u;
            const float off = (nz::h01(sd) - 0.5f) * 2.f * C.P.size * 1.4f;
            if (std::fabs(off) < C.P.sheetWidth * 0.6f) continue;
            const float along = (nz::h01(sd + 1) - 0.3f) * diag * 0.9f;
            const float len = C.P.size * (0.6f + 1.8f * nz::h01(sd + 2));
            const float cx = x0 + dx * along - dy * off, cy = y0 + dy * along + dx * off;
            const float wdt = (0.6f + 1.6f * nz::h01(sd + 3)) * C.px;
            float lc[3] = { lineCol[0], lineCol[1], lineCol[2] };
            if (C.cel && plateLum(C, cx, cy) > 0.62f) tinted(C, C.S.ink, lc);
            capsule(C, cx - dx * len, cy - dy * len, cx, cy, 0.f, wdt, [&](int x, int y, float d, float r, float, float, float) {
                C.F.over(x, y, lc[0], lc[1], lc[2], aa(r - d) * amt * (C.cel ? 0.85f : 0.22f)); });
        }
        return;
    }
    // radial focus lines toward the action
    float fx, fy, fd;
    {
        const PathPt pm = pathAt(s, s.type == SH_TWOPOINT || s.type == SH_FOLLOW ? 1.f : 0.5f);
        V3 c = (s.type == SH_ARC || s.type == SH_CRESCENT || s.type == SH_SPIN || s.type == SH_XCROSS)
                   ? rt.pl.pivot : toWorld(C, rt.pl, s, pm.a, pm.b, 0);
        if (!proj(C, c, fx, fy, fd)) return;
    }
    const int N = 72;
    const float rIn = C.P.size * 0.95f;
    for (int i = 0; i < N; ++i) {
        const uint32_t sd = bs + (uint32_t)i * 7919u;
        const float an = (i + nz::h01(sd)) / N * 6.2832f;
        const float r0 = rIn * (0.9f + 0.7f * nz::h01(sd + 1));
        const float r1 = diag;
        const float wdt = (1.0f + 3.0f * std::pow(nz::h01(sd + 2), 2.f)) * C.px;
        if (nz::h01(sd + 3) < 0.25f) continue;
        const float ca = std::cos(an), sa = std::sin(an);
        // ink on a bright plate, light on a dark one (a manga page wants black focus lines)
        float lc[3] = { lineCol[0], lineCol[1], lineCol[2] };
        if (C.cel && plateLum(C, fx + ca * (r0 + 0.25f * diag), fy + sa * (r0 + 0.25f * diag)) > 0.62f) tinted(C, C.S.ink, lc);
        capsule(C, fx + ca * r0, fy + sa * r0, fx + ca * r1, fy + sa * r1, 0.f, wdt * 3.f, [&](int x, int y, float d, float r, float t, float, float) {
            const float w = std::min(r, wdt * (0.2f + 3.f * t));
            C.F.over(x, y, lc[0], lc[1], lc[2], aa(w - d) * amt * (C.cel ? 0.8f : 0.18f));
        });
    }
}

/* ======================================================= anticipation */
inline void drawGlint(Ctx& C, const Stroke& s, const StrokeRT& rt) {
    if (!C.want(P_CORE) || s.type == SH_FOLLOW) return;
    const float t = C.tau - s.t0;
    const float T = C.A + 0.25f * C.Sk;
    if (t < 0 || t > T) return;
    const float f = std::sin(3.14159265f * t / T);
    const PathPt p = pathAt(s, std::max(0.f, headAt(C, s) - 0.01f));
    V3 w = toWorld(C, rt.pl, s, p.a, p.b, 0);
    float x, y, dz;
    if (!proj(C, w, x, y, dz)) return;
    const float sz = (14.f + 0.06f * C.P.size / C.px) * C.px * f;
    float em[3]; tinted(C, C.S.emit, em);
    if (C.cel) {
        float dx1[4] = { x - sz, x, x + sz, x }, dy1[4] = { y, y - sz * 0.16f, y, y + sz * 0.16f };
        float dx2[4] = { x, x + sz * 0.16f, x, x - sz * 0.16f }, dy2[4] = { y - sz, y, y + sz, y };
        float hi[3], ink[3]; tinted(C, C.S.hi, hi); tinted(C, C.S.ink, ink);
        polyFill(C, dx1, dy1, 4, hi, C.P.opacity, ink, C.px);
        polyFill(C, dx2, dy2, 4, hi, C.P.opacity, ink, C.px);
    } else {
        float w3[3] = { mixf(em[0], 1, .7f), mixf(em[1], 1, .7f), mixf(em[2], 1, .7f) };
        emitStreak(C, x - sz * 1.4f, y, x + sz * 1.4f, y, 0.8f * C.px, w3, 2.5f * f * C.P.opacity);
        emitStreak(C, x, y - sz, x, y + sz, 0.8f * C.px, w3, 2.0f * f * C.P.opacity);
        emitStreak(C, x, y, x + 0.01f, y, sz * 0.18f, w3, 3.f * f * C.P.opacity);
    }
}

/* ============================================================== strokes */
inline std::vector<Stroke> makeStrokes(const Params& P) {
    std::vector<Stroke> out;
    const float R = std::max(10.f, P.size);
    Stroke s; s.type = P.shape; s.seed = P.seed * 2246822519u + 3266489917u; s.R = R;
    switch (P.shape) {
    case SH_ARC: s.span = std::max(10.f, P.spanDeg); break;
    case SH_CRESCENT: s.span = std::max(10.f, P.spanDeg * 0.85f); s.ell = 0.58f; break;
    case SH_SPIN: s.span = std::max(200.f, P.spanDeg + 230.f); s.impactEnd = false; break;
    case SH_THRUST:
        s.a0x = -1.15f * R; s.a0y = 0; s.a1x = 0.95f * R; s.a1y = 0; s.cmx = -0.1f * R; s.cmy = 0;
        s.sideSign = -1; s.widthMul = 0.55f; break;
    case SH_XCROSS: {
        Stroke s2 = s;
        s.a0x = -0.95f * R; s.a0y = -0.80f * R; s.a1x = 0.95f * R; s.a1y = 0.80f * R;
        s.cmx = -0.12f * R; s.cmy = 0.12f * R; s.sideSign = 1; s.widthMul = 0.8f;
        s2.a0x = 0.95f * R; s2.a0y = -0.80f * R; s2.a1x = -0.95f * R; s2.a1y = 0.80f * R;
        s2.cmx = 0.12f * R; s2.cmy = 0.12f * R; s2.sideSign = -1; s2.widthMul = 0.8f;
        s2.seed = s.seed ^ 0x5a5a1234u; s2.t0 = 0.075f * std::max(0.1f, P.duration);
        buildLengths(s); buildLengths(s2);
        out.push_back(s); out.push_back(s2);
        return out;
    }
    case SH_TWOPOINT: {
        s.flat = true;
        s.a0x = P.ax; s.a0y = P.ay; s.a1x = P.bx; s.a1y = P.by;
        const float mx = 0.5f * (P.ax + P.bx), my = 0.5f * (P.ay + P.by);
        const float dx = P.bx - P.ax, dy = P.by - P.ay;
        // bend bulges to the left of A->B; the sheet is thrown to the outside of the bend
        s.cmx = mx + dy * P.bend; s.cmy = my - dx * P.bend;
        s.sideSign = P.bend >= 0 ? 1.f : -1.f;
        break;
    }
    case SH_FOLLOW:
        s.flat = true; s.poly = P.follow; s.impactEnd = false;
        if (s.poly.size() < 4) { s.poly = { P.cx - 1, P.cy, P.cx, P.cy }; }
        break;
    default: break;
    }
    buildLengths(s);
    out.push_back(s);
    return out;
}

/* =============================================================== render */
struct Stats { int drawn = 0; float coverage = 0; float maxEmit = 0; int strokes = 0; };

inline Stats render(const Img& src, Img& dst, const Params& Pin) {
    Stats st;
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0) return st;
    Params P = Pin;
    P.px = std::max(0.05f, P.px);
    Ctx C(P);
    C.W = W; C.H = H;
    C.S = styleFor(P.element);
    C.cel = P.look == LOOK_CEL;
    C.px = P.px;
    C.plate = &src;
    C.D = std::max(0.1f, P.duration);
    C.A = 0.10f * C.D; C.Sk = 0.17f * C.D;
    C.Td = C.A + C.Sk + sat(P.linger) * 0.85f * (C.D - C.A - C.Sk);
    C.tau = sat(P.progress) * C.D;
    if (C.cel) {
        const float hr = std::max(1.f, P.holdRate);
        const int idx = (int)std::floor(C.tau * hr + 1e-4f);
        C.tau = idx / hr;
        C.boil = (nz::h01((uint32_t)idx * 2654435761u + P.seed) - 0.5f) * 0.7f;
    }
    C.seed = P.seed;
    tinted(C, C.S.base, C.col[0]); tinted(C, C.S.mid, C.col[1]); tinted(C, C.S.deep, C.col[2]);
    switch (P.output) {
    case OUT_CORE: C.wantMask = P_CORE; break;
    case OUT_BODY: C.wantMask = P_BODY; break;
    case OUT_SPRAY: C.wantMask = P_SPRAY; break;
    default: C.wantMask = 7; break;
    }
    const int sw = std::min(src.w, W), sh = std::min(src.h, H);
    // plate light for the Real look (and a neutral studio when there is no plate)
    C.env.build(src, !P.effectOnly && sw > 2 && sh > 2);

    std::vector<Stroke> strokes = makeStrokes(P);
    std::vector<StrokeRT> rts;
    bool any = false;
    for (const Stroke& s : strokes) {
        StrokeRT rt;
        rt.pl = makePlane(P);
        rt.head = headAt(C, s);
        rt.dissolve = dissolveOf(C, s);
        rt.uTail = s.type == SH_FOLLOW ? 0.f : 0.55f * std::pow(rt.dissolve, 2.f);
        const float fallT = std::max(0.f, C.tau - s.t0 - C.Td);
        rt.fall = (C.S.kind == K_LIQUID || C.S.kind == K_BLOOD || C.S.kind == K_INK || C.S.kind == K_CRYSTAL)
                      ? 0.5f * 900.f * C.px * C.S.gravity * fallT * fallT : (C.S.gravity < 0 ? -0.5f * 300.f * C.px * fallT * fallT : 0.f);
        rts.push_back(rt);
        if (C.tau >= s.t0 && C.tau <= s.t0 + C.D + 0.3f) any = true;
    }
    const bool active = any && P.opacity > 0.001f && P.progress > 0.f && P.progress < 1.f;
    // passthrough (or clear) when nothing is drawn: every output pixel is still written
    if (!active) {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* d = dst.row(y);
            const PF_Pixel* s = y < sh ? src.row(y) : nullptr;
            for (int x = 0; x < W; ++x) {
                if (!P.effectOnly && s && x < sw) d[x] = s[x];
                else { d[x].alpha = d[x].red = d[x].green = d[x].blue = 0; }
            }
        }
        return st;
    }
    C.F.reset(0, 0, W, H);
    st.strokes = (int)strokes.size();

    drawSpeedLines(C, strokes, rts);
    for (size_t i = 0; i < strokes.size(); ++i) {
        drawCoils(C, strokes[i], rts[i], +1);
        drawCurls(C, strokes[i], rts[i], +1);
        drawSheet(C, strokes[i], rts[i]);
        drawCurls(C, strokes[i], rts[i], -1);
        drawCoils(C, strokes[i], rts[i], -1);
    }
    for (size_t i = 0; i < strokes.size(); ++i) {
        drawImpact(C, strokes[i], rts[i]);
        drawParticles(C, strokes[i], rts[i]);
        drawGlint(C, strokes[i], rts[i]);
    }

    /* ---- resolve */
    Film& F = C.F;
    const float glowAmt = P.glow * C.S.glow * (C.cel ? 0.6f : 1.f);
    std::vector<float> halo; int hw = 0, hh = 0;
    if (F.emitted && glowAmt > 0.001f) {
        hw = std::max(2, W / 2); hh = std::max(2, H / 2);
        std::vector<float> half((size_t)hw * hh * 3, 0.f);
        for (int y = 0; y < hh; ++y) for (int x = 0; x < hw; ++x) for (int c = 0; c < 3; ++c) {
            const int x0 = std::min(W - 1, 2 * x), y0 = std::min(H - 1, 2 * y), x1 = std::min(W - 1, x0 + 1), y1 = std::min(H - 1, y0 + 1);
            half[((size_t)y * hw + x) * 3 + c] = 0.25f * (F.e[((size_t)y0 * W + x0) * 3 + c] + F.e[((size_t)y0 * W + x1) * 3 + c] +
                                                          F.e[((size_t)y1 * W + x0) * 3 + c] + F.e[((size_t)y1 * W + x1) * 3 + c]);
        }
        const float s = P.px;
        std::vector<float> a = half, b = half, c = half;
        photo::boxBlur(a, hw, hh, 3, std::max(1, (int)(3 * s + .5f)));
        photo::boxBlur(b, hw, hh, 3, std::max(2, (int)(10 * s + .5f)));
        photo::boxBlur(c, hw, hh, 3, std::max(3, (int)(32 * s + .5f)));
        halo.resize(half.size());
        for (size_t i = 0; i < halo.size(); ++i) halo[i] = glowAmt * (0.50f * a[i] + 0.32f * b[i] + 0.24f * c[i]);
    }
    auto haloAt = [&](int x, int y, int ch) -> float {
        if (halo.empty()) return 0.f;
        const float fx = std::clamp((x + .5f) * .5f - .5f, 0.f, (float)(hw - 1)), fy = std::clamp((y + .5f) * .5f - .5f, 0.f, (float)(hh - 1));
        const int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, hw - 1), y1 = std::min(y0 + 1, hh - 1);
        const float u = fx - x0, v = fy - y0;
        auto g = [&](int xx, int yy) { return halo[((size_t)yy * hw + xx) * 3 + ch]; };
        return (g(x0, y0) * (1 - u) + g(x1, y0) * u) * (1 - v) + (g(x0, y1) * (1 - u) + g(x1, y1) * u) * v;
    };
    const bool glowOnly = P.output == OUT_GLOW;
    const float* sig = C.S.absorb;
    double covSum = 0; float maxE = 0;
    for (int y = 0; y < H; ++y) {
        PF_Pixel* d = dst.row(y);
        const PF_Pixel* sr = y < sh ? src.row(y) : nullptr;
        for (int x = 0; x < W; ++x) {
            float pr = 0, pg = 0, pb = 0, pa = 0;
            if (!P.effectOnly && sr && x < sw) { pr = sr[x].red; pg = sr[x].green; pb = sr[x].blue; pa = sr[x].alpha / 255.f; }
            const size_t i = (size_t)y * W + x;
            const float* c = &F.c[i * 4];
            const float* e = &F.e[i * 3];
            const float* r = &F.r[i * 3];
            if (!glowOnly && F.refracted && !P.effectOnly && (r[0] != 0 || r[1] != 0 || r[2] != 0)) {
                float s4[4];
                sampleBilinear(src, std::clamp(x + r[0], 0.f, (float)(sw - 1)), std::clamp(y + r[1], 0.f, (float)(sh - 1)), s4);
                const float tau = r[2];
                pa = s4[0] / 255.f;
                pr = s4[1] * std::exp(-sig[0] * tau); pg = s4[2] * std::exp(-sig[1] * tau); pb = s4[3] * std::exp(-sig[2] * tau);
            }
            float o[3] = { pr, pg, pb };
            float alpha = pa;
            if (!glowOnly && c[3] > 0) {
                for (int k = 0; k < 3; ++k) o[k] = c[k] * 255.f + o[k] * (1 - c[3]);
                alpha = c[3] + alpha * (1 - c[3]);
                covSum += c[3];
            }
            float add[3] = { glowOnly ? 0.f : e[0], glowOnly ? 0.f : e[1], glowOnly ? 0.f : e[2] };
            if (!halo.empty()) for (int k = 0; k < 3; ++k) add[k] += haloAt(x, y, k);
            const float peak = std::max({ add[0], add[1], add[2] });
            if (peak > 0.0005f) {
                maxE = std::max(maxE, peak);
                for (int k = 0; k < 3; ++k) add[k] *= 255.f;
                // past white, emitted light spills into the other channels: hot cores go white
                const float pk = peak * 255.f;
                if (pk > 215.f) { const float spill = (pk - 215.f) * 0.42f; for (float& v : add) v += spill; }
                // soft add: light adds to what is there and rolls off into white, never darkening the plate
                for (int k = 0; k < 3; ++k) {
                    const float b0 = std::min(255.f, std::max(0.f, o[k]));
                    o[k] = 255.f - (255.f - b0) * std::exp(-add[k] / 255.f);
                }
                if (P.effectOnly || glowOnly) alpha = std::max(alpha, std::min(1.f, std::max({ o[0], o[1], o[2] }) / 255.f));
            }
            if (P.effectOnly) {
                // keep the output premultiplied: colour can never exceed alpha
                const float am = alpha * 255.f;
                for (float& v : o) v = std::min(v, am);
            }
            d[x].red = to8x(o[0]); d[x].green = to8x(o[1]); d[x].blue = to8x(o[2]); d[x].alpha = to8x(alpha * 255.f);
        }
    }
    st.coverage = (float)(covSum / ((double)W * H));
    st.maxEmit = maxE;
    st.drawn = 1;
    return st;
}

} // namespace eslash
} // namespace ztfx
