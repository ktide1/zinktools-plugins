/*
 * ZTFX_FluidAura.h - renderer for ZT Fluid Aura.
 *
 * An aura that is a real 2D fluid: velocity + heat on a small grid
 * (semi-Lagrangian advection, MacCormack for heat, vorticity confinement,
 * buoyancy, red-black SOR pressure projection), emitted from the edge of the
 * layer's alpha so flame tongues peel off the silhouette and curl upward.
 * The low-res heat field is upsampled with a clamped Catmull-Rom cubic,
 * warped by flowing detail noise and then DRAWN: threshold bands with
 * pixel-wide anti-aliasing and an ink line on the outer contour, so the edge
 * is crisp at any grid size instead of the soft blur a plain fluid upsample
 * gives.
 *
 * Opening: the flames rush out on a burst (emission x3.5, outward kick, a
 * contour shockwave ring, a radial flare) and settle into steady flow.
 * Closing: emission stops and the flames lift off and burn out.
 *
 * DETERMINISM. Nothing is kept between renders. Every render re-simulates a
 * fixed window of past frames from rest (or from the open frame, if that is
 * inside the window), with all noise keyed to the absolute frame number. The
 * system is driven and strongly damped (velocity memory ~0.5 s, heat burns out
 * in ~1 s), so runs started at different past frames converge to the same
 * state well inside the window: consecutive frames flow like one simulation,
 * and any frame rendered alone is bit-identical to the same frame rendered
 * after its neighbour. tests/fluidaura_preview.cpp measures both.
 *
 * Shared by ZT_FluidAura.cpp, tests/fluidaura_preview.cpp and
 * tests/fluidaura_host_test.cpp.
 */
#ifndef ZTFX_FLUIDAURA_H
#define ZTFX_FLUIDAURA_H

#include "ZTFX_Common.h"
#include "ZTFX_Splat.h"

#include <atomic>
#include <chrono>
#include <climits>
#include <functional>
#include <thread>
#include <vector>

namespace ztfx {
namespace faura {

enum { ST_CEL = 1, ST_SOFTKI, ST_DARK, ST_ELECTRIC, ST_HOLY, ST_SUPER, ST_COUNT = 6 };
enum { TM_AUTO = 1, TM_POWER, TM_ALWAYS };
enum { LY_BOTH = 1, LY_BEHIND, LY_FRONT };
enum { OUT_COMP = 1, OUT_AURA, OUT_GLOW, OUT_RIM, OUT_SPARKS, OUT_MATTE };
enum { MS_ALPHA = 1, MS_LUMA };

struct Params {
    int   style      = ST_CEL;
    float power      = 1.0f;    // 0..2, scales emission
    // flames
    float height     = 1.0f;    // 0.2..3
    float spread     = 22.0f;   // emission band, px @1080
    float turbulence = 1.0f;    // 0..3
    float swirl      = 1.0f;    // 0..3 (vorticity confinement)
    float wind       = 0.0f;    // -1..1
    float rise       = 1.0f;    // 0.2..3
    float bodyEmit   = 0.0f;    // 0 edge only .. 1 whole body
    float softness   = 0.5f;    // 0..1, 0.5 = style default
    float detail     = 1.0f;    // 0..2
    int   animateOn  = 0;       // 0 = from style, else 1/2/3
    // opening
    int   timing     = TM_AUTO;
    float openAt     = 0.0f;    // seconds (layer time)
    float openLen    = 1.0f;    // seconds
    float closeAt    = 0.0f;    // seconds, <= openAt = never
    float closeLen   = 0.8f;
    float burst      = 1.0f;    // 0..2
    float ring       = 1.0f;    // 0..2
    float flare      = 1.0f;    // 0..2
    // layering
    int   layering   = LY_BOTH;
    float frontWisps = 0.35f;
    int   matteFrom  = MS_ALPHA;
    // colour
    bool  customColours = false;
    float core[3]  = {1.0f, 0.96f, 0.72f};
    float mid[3]   = {1.0f, 0.62f, 0.12f};
    float outer[3] = {0.92f, 0.22f, 0.06f};
    float ink[3]   = {0.22f, 0.03f, 0.02f};
    float inkAmt   = 1.0f;      // 0..2 x style ink width
    // light
    float glow      = 1.0f;
    float glowSize  = 60.0f;    // px @1080
    float rim       = 1.0f;
    float rimWidth  = 14.0f;    // px @1080
    float sparks    = 1.0f;
    // output / quality
    int   output    = OUT_COMP;
    int   simRes    = 192;      // cells on the long side
    uint32_t seed   = 1;
    float unit      = 1.0f;     // output px per px@1080 (includes downsample)
};

struct StyleDef {
    float core[3], mid[3], outer[3], ink[3];
    int   bands;        // 0 = smooth ramp, 3 = 3-tone cel
    float additive;     // 0 = opaque paint, 1 = light (screen)
    float opacity;
    float soft;         // edge softness, in heat units
    float inkW;         // ink line, px @1080 (0 = none)
    float t0, t1, t2;   // band thresholds on heat
    float buoy, turb, swirl, detail, stretch, riseMul, cool;
    int   hold;         // drawings held for N frames
    float glow, rim;
    int   sparkKind;    // 0 embers, 1 sparkles, 2 arcs + embers, 3 dark motes
    float smoke;        // dark haze beyond the outer edge
    float tongue;       // emission patchiness (separate tongues)
};

inline void set3(float* d, float r, float g, float b) { d[0] = r; d[1] = g; d[2] = b; }

inline StyleDef styleDef(int s) {
    StyleDef d{};
    switch (s) {
    default:
    case ST_CEL:
        set3(d.core, 1.00f, 0.97f, 0.74f); set3(d.mid, 1.00f, 0.60f, 0.10f);
        set3(d.outer, 0.90f, 0.20f, 0.05f); set3(d.ink, 0.25f, 0.03f, 0.02f);
        d.bands = 3; d.additive = 0.0f; d.opacity = 1.0f; d.soft = 0.015f; d.inkW = 2.4f;
        d.t0 = 0.20f; d.t1 = 0.42f; d.t2 = 0.70f;
        d.buoy = 1.0f; d.turb = 1.0f; d.swirl = 1.0f; d.detail = 1.0f; d.stretch = 2.2f; d.riseMul = 1.0f; d.cool = 1.0f;
        d.hold = 2; d.glow = 0.55f; d.rim = 1.0f; d.sparkKind = 0; d.smoke = 0.0f; d.tongue = 1.0f;
        break;
    case ST_SOFTKI:
        set3(d.core, 1.00f, 1.00f, 1.00f); set3(d.mid, 0.50f, 0.82f, 1.00f);
        set3(d.outer, 0.12f, 0.42f, 1.00f); set3(d.ink, 0.6f, 0.85f, 1.0f);
        d.bands = 0; d.additive = 1.0f; d.opacity = 0.85f; d.soft = 0.07f; d.inkW = 0.0f;
        d.t0 = 0.17f; d.t1 = 0.40f; d.t2 = 0.75f;
        d.buoy = 0.95f; d.turb = 0.8f; d.swirl = 1.2f; d.detail = 0.7f; d.stretch = 1.8f; d.riseMul = 1.0f; d.cool = 1.05f;
        d.hold = 1; d.glow = 1.2f; d.rim = 1.2f; d.sparkKind = 1; d.smoke = 0.0f; d.tongue = 0.6f;
        break;
    case ST_DARK:
        set3(d.core, 0.04f, 0.00f, 0.07f); set3(d.mid, 0.20f, 0.02f, 0.30f);
        set3(d.outer, 0.46f, 0.08f, 0.66f); set3(d.ink, 1.00f, 0.55f, 1.00f);
        d.bands = 3; d.additive = 0.0f; d.opacity = 0.97f; d.soft = 0.02f; d.inkW = 2.0f;
        d.t0 = 0.18f; d.t1 = 0.36f; d.t2 = 0.62f;
        d.buoy = 1.0f; d.turb = 1.2f; d.swirl = 1.4f; d.detail = 0.8f; d.stretch = 2.0f; d.riseMul = 1.0f; d.cool = 0.95f;
        d.hold = 2; d.glow = 0.8f; d.rim = 0.9f; d.sparkKind = 3; d.smoke = 0.55f; d.tongue = 1.1f;
        break;
    case ST_ELECTRIC:
        set3(d.core, 1.00f, 1.00f, 1.00f); set3(d.mid, 0.55f, 0.85f, 1.00f);
        set3(d.outer, 0.10f, 0.32f, 1.00f); set3(d.ink, 0.8f, 0.95f, 1.0f);
        d.bands = 0; d.additive = 1.0f; d.opacity = 0.8f; d.soft = 0.06f; d.inkW = 0.0f;
        d.t0 = 0.17f; d.t1 = 0.42f; d.t2 = 0.78f;
        d.buoy = 1.1f; d.turb = 1.4f; d.swirl = 1.0f; d.detail = 1.3f; d.stretch = 1.8f; d.riseMul = 1.1f; d.cool = 1.15f;
        d.hold = 1; d.glow = 1.1f; d.rim = 1.3f; d.sparkKind = 2; d.smoke = 0.0f; d.tongue = 1.0f;
        break;
    case ST_HOLY:
        set3(d.core, 1.00f, 1.00f, 0.96f); set3(d.mid, 1.00f, 0.92f, 0.62f);
        set3(d.outer, 1.00f, 0.70f, 0.28f); set3(d.ink, 1.0f, 0.95f, 0.8f);
        d.bands = 0; d.additive = 1.0f; d.opacity = 0.85f; d.soft = 0.045f; d.inkW = 0.0f;
        d.t0 = 0.16f; d.t1 = 0.40f; d.t2 = 0.66f;
        d.buoy = 1.0f; d.turb = 0.6f; d.swirl = 0.8f; d.detail = 0.9f; d.stretch = 3.0f; d.riseMul = 1.0f; d.cool = 0.95f;
        d.hold = 1; d.glow = 1.1f; d.rim = 1.4f; d.sparkKind = 1; d.smoke = 0.0f; d.tongue = 1.1f;
        break;
    case ST_SUPER:
        set3(d.core, 1.00f, 1.00f, 0.86f); set3(d.mid, 1.00f, 0.86f, 0.22f);
        set3(d.outer, 1.00f, 0.58f, 0.04f); set3(d.ink, 0.55f, 0.24f, 0.00f);
        d.bands = 3; d.additive = 0.35f; d.opacity = 1.0f; d.soft = 0.015f; d.inkW = 1.8f;
        d.t0 = 0.20f; d.t1 = 0.45f; d.t2 = 0.74f;
        d.buoy = 1.7f; d.turb = 0.7f; d.swirl = 0.6f; d.detail = 1.4f; d.stretch = 4.0f; d.riseMul = 1.5f; d.cool = 1.1f;
        d.hold = 2; d.glow = 0.9f; d.rim = 1.2f; d.sparkKind = 2; d.smoke = 0.0f; d.tongue = 1.6f;
        break;
    }
    return d;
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
            const int y0 = next.fetch_add(8);
            if (y0 >= n) break;
            const int y1 = std::min(n, y0 + 8);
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

inline float bil(const float* f, int w, int h, float x, float y) {
    x = clampf(x, 0.0f, (float)(w - 1));
    y = clampf(y, 0.0f, (float)(h - 1));
    const int x0 = std::min((int)x, w - 2 < 0 ? 0 : w - 2), y0 = std::min((int)y, h - 2 < 0 ? 0 : h - 2);
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float fx = x - x0, fy = y - y0;
    const float a = f[(size_t)y0 * w + x0], b = f[(size_t)y0 * w + x1];
    const float c = f[(size_t)y1 * w + x0], d = f[(size_t)y1 * w + x1];
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

// clamped Catmull-Rom: sharp like a cubic, never rings below the local min /
// above the local max (no dark halos round a bright tongue)
inline float cubic(const float* f, int w, int h, float x, float y) {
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

// time-coherent value noise: a field that scrolls and slowly re-draws itself
inline float tnoise(float x, float y, float t, uint32_t seed) {
    const float k = std::floor(t), f = t - k;
    const float u = f * f * (3.0f - 2.0f * f);
    const uint32_t s0 = seed + (uint32_t)(int32_t)k * 7919u, s1 = s0 + 7919u;
    return lerpf(vnoise2(x, y, s0), vnoise2(x + 17.3f, y + 9.1f, s1), u);
}

// --------------------------------------------------------- silhouette ----
struct Sil {
    int w = 0, h = 0;              // sim grid
    std::vector<float> A, E, nx, ny, dist, deep;
    struct Flare { float cx, cy, h; };
    std::vector<Flare> flares;      // one per character (connected body)
    float cx = 0, cy = 0;          // flare centre (cells)
    float top = 0, bottom = 0;
    float L = 1;                   // flame scale in cells: body height, clamped
    bool any = false;
    std::vector<int> edge;         // emitting cells outside the body
};

// mask: full-res character coverage (W x H). grid gw x gh.
inline void buildSil(const Plane& mask, int gw, int gh, float spreadCells, float bodyEmit, Sil& S) {
    S.w = gw; S.h = gh;
    const size_t n = (size_t)gw * gh;
    S.A.assign(n, 0.0f);
    const int W = mask.w, H = mask.h;
    const float sx = (float)W / gw, sy = (float)H / gh;
    for (int gy = 0; gy < gh; ++gy) {
        const int y0 = (int)(gy * sy), y1 = std::max(y0 + 1, std::min(H, (int)((gy + 1) * sy)));
        for (int gx = 0; gx < gw; ++gx) {
            const int x0 = (int)(gx * sx), x1 = std::max(x0 + 1, std::min(W, (int)((gx + 1) * sx)));
            float s = 0.0f; int c = 0;
            const int stepY = std::max(1, (y1 - y0) / 4), stepX = std::max(1, (x1 - x0) / 4);
            for (int y = y0; y < y1 && y < H; y += stepY) {
                const float* r = mask.row(y);
                for (int x = x0; x < x1 && x < W; x += stepX) { s += r[x]; ++c; }
            }
            S.A[(size_t)gy * gw + gx] = c ? s / c : 0.0f;
        }
    }
    double sum = 0, mx = 0, my = 0;
    float top = 1e9f, bot = -1e9f;
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < gw; ++x) {
            const float a = S.A[(size_t)y * gw + x];
            if (a > 0.5f) { top = std::min(top, (float)y); bot = std::max(bot, (float)y); }
            sum += a; mx += a * x; my += a * y;
        }
    S.any = sum > 2.0 && top < bot;
    // a mask that covers (almost) the whole layer has no silhouette to burn from
    if (sum > 0.985 * (double)n) S.any = false;
    if (!S.any) return;
    S.top = top; S.bottom = bot;
    S.L = clampf(bot - top + 1.0f, 0.35f * gh, (float)gh);
    S.cx = (float)(mx / sum);
    S.cy = (float)(my / sum) - 0.12f * (bot - top);
    S.cy = std::max(S.cy, top + 0.15f * (bot - top));

    // one flare per character: connected bodies, the big ones only
    {
        std::vector<int> lab(n, -1), stack;
        struct Comp { double sx = 0, sy = 0; int area = 0; float top = 1e9f, bot = -1e9f; };
        std::vector<Comp> comps;
        for (int i0 = 0; i0 < (int)n; ++i0) {
            if (lab[i0] >= 0 || S.A[i0] <= 0.5f) continue;
            Comp c; const int id = (int)comps.size();
            stack.assign(1, i0); lab[i0] = id;
            while (!stack.empty()) {
                const int i = stack.back(); stack.pop_back();
                const int x = i % gw, y = i / gw;
                c.sx += x; c.sy += y; ++c.area;
                c.top = std::min(c.top, (float)y); c.bot = std::max(c.bot, (float)y);
                const int nb[4] = {x > 0 ? i - 1 : -1, x < gw - 1 ? i + 1 : -1, y > 0 ? i - gw : -1, y < gh - 1 ? i + gw : -1};
                for (int j : nb) if (j >= 0 && lab[j] < 0 && S.A[j] > 0.5f) { lab[j] = id; stack.push_back(j); }
            }
            comps.push_back(c);
        }
        int big = 0;
        for (auto& c : comps) big = std::max(big, c.area);
        std::vector<Comp> keep;
        for (auto& c : comps) if (c.area >= std::max(6, big / 6)) keep.push_back(c);
        std::sort(keep.begin(), keep.end(), [](const Comp& a, const Comp& b) { return a.area > b.area; });
        if (keep.size() > 4) keep.resize(4);
        for (auto& c : keep) {
            const float hh = c.bot - c.top + 1.0f;
            float cy = (float)(c.sy / c.area) - 0.12f * hh;
            cy = std::max(cy, c.top + 0.18f * hh);
            S.flares.push_back({(float)(c.sx / c.area), cy, hh});
        }
    }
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
            S.E[i] = lerpf(edge, std::max(edge, a), bodyEmit);
            const float gx = D.v[y * gw + std::min(x + 1, gw - 1)] - D.v[y * gw + std::max(x - 1, 0)];
            const float gy = D.v[std::min(y + 1, gh - 1) * gw + x] - D.v[std::max(y - 1, 0) * gw + x];
            const float gl = std::sqrt(gx * gx + gy * gy);
            if (gl > 1e-5f) { S.nx[i] = -gx / gl; S.ny[i] = -gy / gl; }
        }
    {   // deep inside the body: no front wisps there
        Plane Q; Q.init(gw, gh); Q.v = S.A;
        blurPlane(Q, 2.5f);
        S.deep.resize(n);
        for (size_t i = 0; i < n; ++i) S.deep[i] = smoothstepf(0.72f, 0.97f, Q.v[i]) * (S.A[i] > 0.5f ? 1.0f : 0.0f);
    }
    S.edge.clear();
    for (int i = 0; i < (int)n; ++i)
        if (S.E[i] > 0.35f && S.A[i] < 0.5f) S.edge.push_back(i);

    // chamfer distance (cells) from the body, for the shockwave ring
    S.dist.assign(n, 1e6f);
    for (size_t i = 0; i < n; ++i) if (S.A[i] > 0.5f) S.dist[i] = 0.0f;
    const float d1 = 1.0f, d2 = 1.4142f;
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < gw; ++x) {
            float& v = S.dist[(size_t)y * gw + x];
            if (x > 0) v = std::min(v, S.dist[(size_t)y * gw + x - 1] + d1);
            if (y > 0) {
                v = std::min(v, S.dist[(size_t)(y - 1) * gw + x] + d1);
                if (x > 0) v = std::min(v, S.dist[(size_t)(y - 1) * gw + x - 1] + d2);
                if (x < gw - 1) v = std::min(v, S.dist[(size_t)(y - 1) * gw + x + 1] + d2);
            }
        }
    for (int y = gh - 1; y >= 0; --y)
        for (int x = gw - 1; x >= 0; --x) {
            float& v = S.dist[(size_t)y * gw + x];
            if (x < gw - 1) v = std::min(v, S.dist[(size_t)y * gw + x + 1] + d1);
            if (y < gh - 1) {
                v = std::min(v, S.dist[(size_t)(y + 1) * gw + x] + d1);
                if (x < gw - 1) v = std::min(v, S.dist[(size_t)(y + 1) * gw + x + 1] + d2);
                if (x > 0) v = std::min(v, S.dist[(size_t)(y + 1) * gw + x - 1] + d2);
            }
        }
}

// -------------------------------------------------------------- fluid ----
struct Fluid {
    int w = 0, h = 0;
    std::vector<float> u, v, T, p, div, t0, t1, t2, w0, psi;
    void init(int W, int H) {
        w = W; h = H;
        const size_t n = (size_t)W * H;
        u.assign(n, 0); v.assign(n, 0); T.assign(n, 0); p.assign(n, 0);
        div.assign(n, 0); t0.assign(n, 0); t1.assign(n, 0); t2.assign(n, 0); w0.assign(n, 0); psi.assign(n, 0);
    }
};

struct StepIn {
    int   frame = 0;      // absolute frame number (noise key)
    float t = 0;          // seconds
    float dt = 1.0f / 24.0f;
    float env = 1;        // emission envelope
    float burst = 0;      // 0..1 open kick (decays)
    float lift = 0;       // close: extra upward push
};

inline void advectScalar(const Fluid& F, const float* src, float* dst, float dt, float dir) {
    const int w = F.w, h = F.h;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)y * w + x;
            const float px = x - dir * dt * F.u[i], py = y - dir * dt * F.v[i];
            dst[i] = bil(src, w, h, px, py);
        }
}

// expand (optional): a divergence source, 1/s. The burst uses it: an
// incompressible fluid cancels any outward push, so an explosion has to be a
// region that is told to expand.
inline void project(Fluid& F, int iters, const float* expand = nullptr, float expandK = 0.0f) {
    const int w = F.w, h = F.h;
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const size_t i = (size_t)y * w + x;
            F.div[i] = 0.5f * (F.u[i + 1] - F.u[i - 1] + F.v[i + w] - F.v[i - w]);
            if (expand) F.div[i] -= expandK * expand[i];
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

struct SimCoef {
    float L;            // cells per layer height
    float emitRate, riseKick, push, buoy, windF, turbF, eps, damp, cool;
    float tongueF;      // patch frequency per L
    float stretch;
};

inline SimCoef simCoef(const Params& P, const StyleDef& sd, float L) {
    SimCoef c;
    c.L = L;
    const float hgt = clampf(P.height, 0.1f, 4.0f);
    c.emitRate = 9.0f;
    c.riseKick = 1.6f * P.rise * sd.riseMul;
    c.push = 0.35f;
    c.buoy = 1.25f * std::sqrt(hgt) * P.rise * sd.buoy;
    c.windF = 1.1f * P.wind;
    c.turbF = 0.9f * P.turbulence * sd.turb;
    c.eps = 1.6f * P.swirl * sd.swirl * (c.L / 120.0f);
    c.damp = 2.0f;
    c.cool = 2.1f * sd.cool / hgt;
    c.tongueF = 15.0f * (0.75f + 0.25f * sd.tongue);
    c.stretch = sd.stretch;
    return c;
}

inline void simStep(Fluid& F, const Sil& S, const StepIn& in, const SimCoef& c, uint32_t seed, float tongue) {
    const int w = F.w, h = F.h;
    const float L = c.L, dt = in.dt;
    const size_t n = (size_t)w * h;

    // ---- 1. emission: patchy along the edge so separate tongues peel off
    const float burstMul = 1.0f + 2.5f * in.burst;
    const float rate = c.emitRate * in.env * burstMul;
    const float tcap = 1.0f + 0.5f * in.burst;
    if (rate > 0.0f) {
        const float tf = c.tongueF;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                float e = S.E[i];
                if (in.burst > 0.0f) e = std::max(e, S.A[i] * 0.6f * in.burst);
                if (e < 0.004f) continue;
                const float X = x / L, Y = y / L;
                const float nz = tnoise(X * tf, Y * tf * 0.55f + in.t * 1.6f, in.t * 1.3f, seed + 101u);
                const float patch = lerpf(1.0f, smoothstepf(0.40f, 0.70f, nz), saturate(0.95f * tongue)) * 0.96f + 0.04f;
                const float ee = e * patch;
                F.T[i] = std::min(tcap, F.T[i] + ee * rate * dt);
                F.v[i] -= c.riseKick * L * ee * in.env * dt;
                const float pk = c.push + 12.0f * in.burst;
                F.u[i] += S.nx[i] * pk * L * ee * dt;
                F.v[i] += S.ny[i] * pk * L * ee * dt;
            }
    }
    // radial rush-out from the centre while the burst is on
    if (in.burst > 0.02f) {
        const float k = 4.5f * in.burst * L * dt;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                if (F.T[i] < 0.02f) continue;
                // away from the nearest character's centre
                float dx = x - S.cx, dy = y - S.cy, best = dx * dx + dy * dy;
                for (const auto& fl : S.flares) {
                    const float ex = x - fl.cx, ey = y - fl.cy;
                    if (ex * ex + ey * ey < best) { best = ex * ex + ey * ey; dx = ex; dy = ey; }
                }
                const float dl = std::sqrt(dx * dx + dy * dy) + 1.0f;
                F.u[i] += k * F.T[i] * dx / dl;
                F.v[i] += k * F.T[i] * dy / dl;
            }
    }

    // ---- 2. forces: buoyancy, wind, curl-noise turbulence
    for (int y = 0; y < h; ++y) {
        const float Y = y / L;
        for (int x = 0; x < w; ++x) {
            const float X = x / L;
            F.psi[(size_t)y * w + x] = tnoise(X * 5.5f, Y * 5.5f + in.t * 0.9f, in.t * 0.7f, seed + 211u)
                                     + 0.45f * tnoise(X * 12.0f, Y * 12.0f + in.t * 1.7f, in.t * 1.1f, seed + 223u);
        }
    }
    for (int y = 1; y < h - 1; ++y)
        for (int x = 1; x < w - 1; ++x) {
            const size_t i = (size_t)y * w + x;
            const float T = F.T[i];
            F.v[i] -= c.buoy * L * T * dt + in.lift * L * (0.3f + T) * dt;
            F.u[i] += c.windF * L * (0.15f + T) * dt;
            const float cx = (F.psi[i + w] - F.psi[i - w]) * 0.5f * L;
            const float cy = -(F.psi[i + 1] - F.psi[i - 1]) * 0.5f * L;
            const float k = c.turbF * (0.12f + T) * dt * 0.09f * L;
            F.u[i] += cx * k;
            F.v[i] += cy * k;
        }
    // vorticity confinement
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
    // damping (finite memory: what makes window re-simulation converge)
    const float dk = std::exp(-c.damp * dt);
    for (size_t i = 0; i < n; ++i) { F.u[i] *= dk; F.v[i] *= dk; }

    // ---- 3. projection
    if (in.burst > 0.02f) {
        for (size_t i = 0; i < n; ++i) F.w0[i] = std::min(1.0f, S.A[i] * 0.85f + S.E[i] * 0.6f);
        project(F, 30, F.w0.data(), 9.0f * in.burst);
    } else {
        project(F, 22);
    }

    // ---- 4. advection: velocity (semi-Lagrangian), heat (MacCormack)
    advectScalar(F, F.u.data(), F.t0.data(), dt, 1.0f);
    advectScalar(F, F.v.data(), F.t1.data(), dt, 1.0f);
    // heat with the pre-advection velocity
    advectScalar(F, F.T.data(), F.t2.data(), dt, 1.0f);           // forward
    advectScalar(F, F.t2.data(), F.div.data(), dt, -1.0f);        // back
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = (size_t)y * w + x;
            float val = F.t2[i] + 0.5f * (F.T[i] - F.div[i]);
            // clamp to the neighbourhood of the departure point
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
    // burn-out
    const float ck = std::exp(-c.cool * dt * (1.0f + 1.5f * in.lift));
    // multiplicative burn-out plus a small constant one: faint heat dies cleanly
    // instead of hovering at the drawing threshold and breaking into speckles
    const float sub = 0.10f * c.cool * dt;
    for (size_t i = 0; i < n; ++i) F.T[i] = std::max(0.0f, F.t2[i] * ck - sub);
    // open borders: zero-gradient, so flame leaves the frame without a drawn edge
    for (int x = 0; x < w; ++x) { F.T[x] = F.T[(size_t)w + x]; F.T[(size_t)(h - 1) * w + x] = F.T[(size_t)(h - 2) * w + x]; }
    for (int y = 0; y < h; ++y) { F.T[(size_t)y * w] = F.T[(size_t)y * w + 1]; F.T[(size_t)y * w + w - 1] = F.T[(size_t)y * w + w - 2]; }
}

// ------------------------------------------------------------ timeline ----
// What the sim sees on each frame. Frames are integers (layer time * fps).
//
// Window scheme. A chaotic fluid started one frame later does not land on the
// same flames, so a plain sliding window would hand every frame a different
// simulation and the flames would shimmer instead of flow. Instead the window
// start snaps to blocks of K frames: every frame inside a block continues the
// SAME run, and across the block a second run (started one block later) is
// cross-faded in. When the next block begins, that second run becomes the
// first: the picture is continuous and every frame is a pure function of its
// time. Runs that would start before the opening start AT the opening, which
// makes the whole opening one exact simulation.
struct Clock {
    bool  active = false;   // anything to draw at all
    int   fNow = 0;         // frame being drawn (after holds)
    int   fStart = 0;       // first simulated frame (= startPrev)
    int   startPrev = 0, startCur = 0;
    float w = 1.0f;         // weight of the run from startCur
    float fps = 24.0f;
    int   fOpen = INT_MIN;  // open event frame (ring / flare), INT_MIN = none
    std::vector<float> env, burst, lift;   // per simulated frame, fStart..fNow
    float envNow = 0.0f;
};

inline float openBurstAt(float age, float openLen) {
    if (age < 0.0f) return 0.0f;
    return std::exp(-age / std::max(0.05f, 0.28f * openLen));
}

inline int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// power(t) is only called for TM_POWER (the plug-in reads the keyframed
// Power slider at past frames through PF_CHECKOUT_PARAM).
inline Clock makeClock(const Params& P, double tSec, float fps, int hold,
                       const std::function<float(double)>& power, float warmSec = 1.5f, float blockSec = 0.67f) {
    Clock C;
    C.fps = fps = std::max(1.0f, fps);
    const int fRaw = (int)std::floor(tSec * fps + 1e-4);
    const int fOpen = (int)std::lround(P.openAt * fps);
    hold = std::max(1, hold);
    const int base = P.timing == TM_AUTO ? fOpen : 0;
    int fNow = fRaw;
    if (hold > 1) fNow = base + floorDiv(fRaw - base, hold) * hold;
    C.fNow = fNow;
    const int Wf = std::max(6, (int)std::lround(warmSec * fps));
    const int K = std::max(3, (int)std::lround(blockSec * fps));
    const int blk = floorDiv(fNow, K);
    int sCur = blk * K - Wf, sPrev = (blk - 1) * K - Wf;
    {
        const float u = (float)(fNow - blk * K + 1) / K;
        C.w = u * u * (3.0f - 2.0f * u);
    }
    const float b = P.burst;
    if (P.timing == TM_AUTO) {
        if (fNow < fOpen) return C;
        const bool closes = P.closeAt > P.openAt + 1e-3f;
        const int fClose = closes ? (int)std::lround(P.closeAt * fps) : INT_MAX;
        const int closeLenF = std::max(1, (int)std::lround(P.closeLen * fps));
        if (closes && sPrev > fClose + closeLenF) return C;   // everything has burned out
        sPrev = std::max(sPrev, fOpen);
        sCur = std::max(sCur, fOpen);
        C.fOpen = fOpen;
        for (int f = sPrev; f <= fNow; ++f) {
            float e = P.power;
            float lift = 0.0f;
            if (f >= fClose) {
                const float u = saturate((float)(f - fClose) / closeLenF);
                e *= 1.0f - u * u * (3.0f - 2.0f * u);
                lift = 1.2f * std::sqrt(u) * (1.0f - 0.5f * u);
            }
            C.env.push_back(e);
            C.burst.push_back(b * openBurstAt((float)(f - fOpen) / fps, P.openLen) * (P.power > 0 ? 1.0f : 0.0f));
            C.lift.push_back(lift);
        }
    } else if (P.timing == TM_POWER) {
        std::vector<float> pw;
        for (int f = sPrev; f <= fNow; ++f) pw.push_back(std::max(0.0f, power ? power((double)f / fps) : P.power));
        size_t k0 = 0;
        while (k0 < pw.size() && pw[k0] <= 0.0005f) ++k0;
        if (k0 == pw.size()) return C;
        // last rising edge through 0.02 = an opening
        int fOpenEv = INT_MIN;
        for (size_t k = std::max<size_t>(k0, 1); k < pw.size(); ++k)
            if (pw[k - 1] <= 0.02f && pw[k] > 0.02f) fOpenEv = sPrev + (int)k;
        if (k0 > 0 && fOpenEv == INT_MIN) fOpenEv = sPrev + (int)k0;
        C.fOpen = fOpenEv;
        const int first = sPrev + (int)k0;
        sCur = std::max(sCur, first);
        for (size_t k = k0; k < pw.size(); ++k) {
            const int f = sPrev + (int)k;
            C.env.push_back(pw[k]);
            const float ob = fOpenEv != INT_MIN ? openBurstAt((float)(f - fOpenEv) / fps, P.openLen) : 0.0f;
            const float drop = k > 0 ? std::max(0.0f, pw[k - 1] - pw[k]) * fps * 0.25f : 0.0f;
            C.burst.push_back(b * ob * std::min(1.0f, pw[k] * 1.5f));
            C.lift.push_back(std::min(1.2f, drop));
        }
        sPrev = first;
    } else {
        for (int f = sPrev; f <= fNow; ++f) { C.env.push_back(P.power); C.burst.push_back(0.0f); C.lift.push_back(0.0f); }
    }
    C.fStart = C.startPrev = sPrev;
    C.startCur = std::max(sCur, sPrev);
    C.active = !C.env.empty();
    C.envNow = C.active ? C.env.back() : 0.0f;
    return C;
}

// ------------------------------------------------------------- render ----
struct Stats {   // for the harness
    int gw = 0, gh = 0, steps = 0;
    double simMs = 0, drawMs = 0;
    float heatMax = 0;
};

inline int holdFor(const Params& P, const StyleDef& sd) { return P.animateOn > 0 ? P.animateOn : sd.hold; }

inline void colours(const Params& P, const StyleDef& sd, float* core, float* mid, float* outer, float* ink) {
    for (int k = 0; k < 3; ++k) {
        core[k] = P.customColours ? P.core[k] : sd.core[k];
        mid[k] = P.customColours ? P.mid[k] : sd.mid[k];
        outer[k] = P.customColours ? P.outer[k] : sd.outer[k];
        ink[k] = P.customColours ? P.ink[k] : sd.ink[k];
    }
}

// The fluid run on its own, exposed for the convergence test.
inline void simulate(const Sil& S, const Clock& C, const Params& P, const StyleDef& sd, Fluid& F, int fFrom = INT_MIN) {
    F.init(S.w, S.h);
    const SimCoef c = simCoef(P, sd, S.L);
    const int start = std::max(C.fStart, fFrom == INT_MIN ? C.fStart : fFrom);
    for (int f = start; f <= C.fNow; ++f) {
        const size_t k = (size_t)(f - C.fStart);
        StepIn in;
        in.frame = f;
        in.t = (float)f / C.fps;
        in.dt = 1.0f / C.fps;
        in.env = C.env[k];
        in.burst = C.burst[k];
        in.lift = C.lift[k];
        simStep(F, S, in, c, P.seed, sd.tongue);
    }
}

inline void gridSize(int W, int H, int simRes, int& gw, int& gh) {
    simRes = std::max(48, std::min(512, simRes));
    if (W >= H) { gw = simRes; gh = std::max(8, (int)std::lround((double)simRes * H / std::max(1, W))); }
    else        { gh = simRes; gw = std::max(8, (int)std::lround((double)simRes * W / std::max(1, H))); }
}

// src: the layer. matte: optional matte layer (nullptr = use src alpha).
inline Stats render(const Img& src, const Img* matte, Img& dst, const Params& P, double tSec, float fps,
                    const std::function<float(double)>& power = nullptr) {
    Stats st;
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0 || !dst.base) return st;
    const bool haveSrc = src.base && src.w > 0 && src.h > 0;
    const StyleDef sd = styleDef(P.style);
    float core[3], mid[3], outer[3], ink[3];
    colours(P, sd, core, mid, outer, ink);

    auto passthrough = [&]() {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* d = dst.row(y);
            const bool inY = haveSrc && y < src.h;
            const PF_Pixel* s = inY ? src.row(y) : nullptr;
            for (int x = 0; x < W; ++x) {
                if (P.output == OUT_COMP && s && x < src.w) d[x] = s[x];
                else { d[x].alpha = 0; d[x].red = d[x].green = d[x].blue = 0; }
            }
        }
    };

    // ---- character mask at output res
    Plane M; M.init(W, H);   // character coverage (matte x alpha)
    Plane mOnly; mOnly.init(W, H);   // matte value alone (1 when using alpha)
    const bool useMatte = matte && matte->base && matte->w > 0 && matte->h > 0;
    for (int y = 0; y < H; ++y) {
        float* mr = M.row(y);
        float* orow = mOnly.row(y);
        const PF_Pixel* s = (haveSrc && y < src.h) ? src.row(y) : nullptr;
        for (int x = 0; x < W; ++x) {
            const float a = (s && x < src.w) ? s[x].alpha / 255.0f : 0.0f;
            float m = 1.0f;
            if (useMatte) {
                const int mx = std::min(matte->w - 1, (int)((x + 0.5f) * matte->w / W));
                const int my = std::min(matte->h - 1, (int)((y + 0.5f) * matte->h / H));
                const PF_Pixel* q = matte->px(mx, my);
                m = P.matteFrom == MS_LUMA ? (luma255(q) / 255.0f) * (q->alpha / 255.0f) : q->alpha / 255.0f;
            }
            orow[x] = m;
            mr[x] = a * m;
        }
    }

    int gw, gh;
    gridSize(W, H, P.simRes, gw, gh);
    const float cellPx = (float)H / gh;              // output px per cell
    const float u1080 = std::max(1e-3f, P.unit);
    Sil S;
    buildSil(M, gw, gh, P.spread * u1080 / cellPx, P.bodyEmit, S);
    st.gw = gw; st.gh = gh;

    const int hold = holdFor(P, sd);
    const Clock C = makeClock(P, tSec, fps, hold, power);
    if (!S.any || !C.active) { passthrough(); return st; }

    // ---- simulate
    Fluid F;
    {
        const auto t0 = std::chrono::steady_clock::now();
        if (C.startCur != C.startPrev && C.w > 0.0f) {
            // the two runs are independent: run them side by side
            Fluid F2;
            std::thread second([&]() { simulate(S, C, P, sd, F2, C.startCur); });
            simulate(S, C, P, sd, F, C.startPrev);
            second.join();
            for (size_t i = 0; i < F.T.size(); ++i) F.T[i] = lerpf(F.T[i], F2.T[i], C.w);
        } else {
            simulate(S, C, P, sd, F, C.startPrev);
        }
        st.simMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        st.steps = C.fNow - C.fStart + 1;
    }
    const auto tDraw0 = std::chrono::steady_clock::now();
    for (float v : F.T) st.heatMax = std::max(st.heatMax, v);

    const float L = S.L;
    const float Lpx = L * (float)H / (float)gh;   // output px per flame unit
    const float tNow = (float)C.fNow / C.fps;
    const float openAge = C.fOpen != INT_MIN ? (float)(C.fNow - C.fOpen) / C.fps : 1e9f;
    const float oLen = std::max(0.1f, P.openLen);

    // glow and rim-light sources at sim res (cheap, and already smooth)
    // only heat that is actually drawn may glow (no ghost halo from faint heat)
    std::vector<float> lit(F.T.size());
    for (size_t i = 0; i < lit.size(); ++i) lit[i] = F.T[i] * smoothstepf(sd.t0 * 0.6f, sd.t1, F.T[i]);
    Plane G; G.init(gw, gh); G.v = lit;
    blurPlane(G, std::max(0.8f, P.glowSize * u1080 / cellPx * 0.5f));
    Plane GR; GR.init(gw, gh); GR.v = lit;
    blurPlane(GR, std::max(0.8f, P.rimWidth * u1080 / cellPx * 1.2f));
    // during the burst the whole body is lit from inside
    // rim band at output res
    Plane MB; MB.init(W, H); MB.v = M.v;
    blurPlane(MB, std::max(0.6f, P.rimWidth * u1080 * 0.5f));

    // ---- pass 1: drawn heat field at output res
    const float sx = (float)gw / W, sy = (float)gh / H;
    const float detail = P.detail * sd.detail;
    const float stretch = sd.stretch;
    const float scroll = tNow * 0.55f * P.rise * sd.riseMul;
    const float windTilt = P.wind * 0.35f;
    const uint32_t sdd = P.seed * 131u + 7u;
    const uint32_t drawSeed = sdd;   // time enters through the scroll
    Plane FF; FF.init(W, H);
    parRows(H, [&](int y) {
        float* fr = FF.row(y);
        const float Y = (y + 0.5f) / Lpx;
        for (int x = 0; x < W; ++x) {
            const float X = (x + 0.5f) / Lpx;
            float gx = (x + 0.5f) * sx - 0.5f, gy = (y + 0.5f) * sy - 0.5f;
            // flowing detail: horizontal licks stretched along the rise
            const float Yw = Y + scroll + X * windTilt;
            const float n1 = vnoise2(X * 30.0f, Yw * 30.0f / stretch, drawSeed + 11u);
            const float n2 = vnoise2(X * 22.0f + 5.3f, Yw * 18.0f, drawSeed + 23u);
            gx += (n1 - 0.5f) * 2.4f * detail * (L / 120.0f);
            gy += (n2 - 0.5f) * 1.2f * detail * (L / 120.0f);
            float T = cubic(F.T.data(), gw, gh, gx, gy);
            // fine licks only near the outer edge of the flame: pointed tips
            const float n3 = vnoise2(X * 48.0f, (Y + scroll * 1.3f) * 48.0f / stretch, drawSeed + 37u);
            const float edgeZone = 1.0f - smoothstepf(sd.t0 * 0.6f, sd.t1 * 1.1f, T);
            T += detail * (n3 - 0.5f) * (sd.bands > 0 ? 0.17f : 0.08f) * edgeZone * smoothstepf(sd.t0 * 0.45f, sd.t0 * 0.9f, T);
            fr[x] = std::max(0.0f, T);
        }
    });

    // ---- sparks / arcs (premultiplied planes)
    Plane SR, SG, SB, SA;
    const bool wantSparks = P.sparks > 0.0f && !S.edge.empty() &&
                            (P.output == OUT_COMP || P.output == OUT_SPARKS);
    if (wantSparks) {
        SR.init(W, H); SG.init(W, H); SB.init(W, H); SA.init(W, H);
        const float env = saturate(C.envNow);
        const float pxPerL = Lpx;
        const int ne = (int)S.edge.size();
        auto edgePt = [&](uint32_t hsh, float& px, float& py, float& nx, float& ny) {
            const int ci = S.edge[std::min(ne - 1, (int)(hash1(hsh) * ne))];
            const int cxi = ci % gw, cyi = ci / gw;
            px = (cxi + 0.5f + (hash1(hsh + 3u) - 0.5f)) / sx;
            py = (cyi + 0.5f + (hash1(hsh + 5u) - 0.5f)) / sy;
            nx = S.nx[ci]; ny = S.ny[ci];
        };
        // embers / sparkles / motes: closed-form looping particles
        const int kind = sd.sparkKind;
        const int count = (int)std::lround((kind == 1 ? 34.0f : 46.0f) * P.sparks * std::max(0.3f, env));
        for (int i = 0; i < count; ++i) {
            const uint32_t pid = (uint32_t)i * 2654435761u + P.seed * 977u;
            const float life = 0.7f + 0.8f * hash1(pid + 1u);
            const float ph = (tNow + hash1(pid + 2u) * life) / life;
            const float cyc = std::floor(ph);
            const float age = (ph - cyc) * life;
            const uint32_t cid = pid + (uint32_t)(int32_t)cyc * 7349u;
            const float bornT = tNow - age;
            if (C.fOpen != INT_MIN && bornT * C.fps < (float)C.fOpen) continue;
            float px, py, nx, ny;
            edgePt(cid, px, py, nx, ny);
            const float up = (0.18f + 0.22f * hash1(cid + 9u)) * P.rise * sd.riseMul * std::sqrt(P.height);
            const float vx = (nx * 0.05f + P.wind * 0.12f) * pxPerL;
            const float vy = (-up + ny * 0.04f) * pxPerL;
            const float wob = std::sin(age * (4.0f + 3.0f * hash1(cid + 11u)) + hash1(cid + 13u) * 6.28f) * 0.012f * pxPerL;
            const float x = px + vx * age + wob, yy = py + vy * age;
            const float u = age / life;
            const float fade = smoothstepf(0.0f, 0.08f, u) * (1.0f - smoothstepf(0.55f, 1.0f, u));
            const float sz = (1.2f + 2.2f * hash1(cid + 17u)) * u1080;
            float cr = lerpf(core[0], mid[0], u), cg = lerpf(core[1], mid[1], u), cb = lerpf(core[2], mid[2], u);
            if (kind == 1) {
                const float tw = 0.55f + 0.45f * std::sin(age * 14.0f + hash1(cid + 19u) * 6.28f);
                zsStar(SR, SG, SB, SA, W, H, x, yy, sz * 4.5f * tw, 0.22f, core[0], core[1], core[2], fade * 0.95f);
                zsDisc(SR, SG, SB, SA, W, H, x, yy, sz * 1.6f, 0.4f, mid[0], mid[1], mid[2], fade * 0.5f);
            } else if (kind == 3) {
                zsDisc(SR, SG, SB, SA, W, H, x, yy, sz * 1.8f, 0.7f, ink[0], ink[1], ink[2], fade * 0.9f);
            } else {
                const float sl = 0.035f;   // short shutter streak
                zsSeg(SR, SG, SB, SA, W, H, x, yy, x - vx * sl, yy - vy * sl, sz * 0.6f, cr, cg, cb, fade);
            }
        }
        // burst: sparks thrown out radially on the opening
        if (openAge >= 0.0f && openAge < 0.9f * oLen + 0.3f && P.burst > 0.0f) {
            const int nb = (int)std::lround(40.0f * P.sparks * std::min(2.0f, P.burst));
            for (int i = 0; i < nb; ++i) {
                const uint32_t pid = (uint32_t)i * 2246822519u + P.seed * 31u + 5u;
                float px, py, nx, ny;
                edgePt(pid, px, py, nx, ny);
                const float spd = (0.5f + 0.9f * hash1(pid + 7u)) * pxPerL;
                const float drag = 3.0f;
                const float a = openAge;
                const float dist = spd * (1.0f - std::exp(-drag * a)) / drag;
                const float dx = px - S.cx / sx, dy = py - S.cy / sy;
                const float dl = std::sqrt(dx * dx + dy * dy) + 1e-3f;
                const float dirx = dx / dl * 0.6f + nx * 0.4f, diry = dy / dl * 0.6f + ny * 0.4f - 0.15f;
                const float x = px + dirx * dist, yy = py + diry * dist + 0.25f * pxPerL * a * a;
                const float fade = 1.0f - smoothstepf(0.25f * oLen, 0.9f * oLen + 0.3f, a);
                const float vnow = spd * std::exp(-drag * a);
                const float sl = 0.045f;
                zsSeg(SR, SG, SB, SA, W, H, x, yy, x - dirx * vnow * sl, yy - diry * vnow * sl,
                      (1.0f + 1.6f * hash1(pid + 9u)) * u1080, core[0], core[1], core[2], fade);
            }
        }
        // electric arcs, re-drawn 12 times a second
        if (kind == 2) {
            const int boil = (int)std::floor(tNow * 12.0f);
            const int na = (int)std::lround((P.style == ST_SUPER ? 4.0f : 12.0f) * P.sparks * std::max(0.2f, env));
            for (int a = 0; a < na; ++a) {
                const uint32_t aid = (uint32_t)a * 40503u + (uint32_t)boil * 9176u + P.seed * 613u;
                if (hash1(aid) > 0.7f) continue;
                float px, py, nx, ny;
                edgePt(aid + 1u, px, py, nx, ny);
                const float len = (0.07f + 0.15f * hash1(aid + 2u)) * pxPerL;
                const float ang = std::atan2(ny - 0.8f, nx) + (hash1(aid + 3u) - 0.5f) * 1.2f;
                const float dx = std::cos(ang), dy = std::sin(ang);
                const int segs = 8;
                float lx = px, ly = py;
                for (int s2 = 1; s2 <= segs; ++s2) {
                    const float u = (float)s2 / segs;
                    const float j = (hash1(aid + 31u * s2) - 0.5f) * 0.38f * len * std::sin(u * kPI);
                    const float x = px + dx * len * u - dy * j, yy = py + dy * len * u + dx * j;
                    zsSeg(SR, SG, SB, SA, W, H, lx, ly, x, yy, 10.0f * u1080, outer[0], outer[1], outer[2], 0.16f);
                    zsSeg(SR, SG, SB, SA, W, H, lx, ly, x, yy, 4.0f * u1080, mid[0], mid[1], mid[2], 0.45f);
                    zsSeg(SR, SG, SB, SA, W, H, lx, ly, x, yy, 1.7f * u1080, core[0], core[1], core[2], 1.0f);
                    if (s2 == 4 && hash1(aid + 77u) < 0.6f) {   // a fork
                        const float fa = ang + (hash1(aid + 78u) < 0.5f ? 0.7f : -0.7f);
                        const float bx = x + std::cos(fa) * len * 0.35f, by = yy + std::sin(fa) * len * 0.35f;
                        zsSeg(SR, SG, SB, SA, W, H, x, yy, bx, by, 3.0f * u1080, mid[0], mid[1], mid[2], 0.4f);
                        zsSeg(SR, SG, SB, SA, W, H, x, yy, bx, by, 1.2f * u1080, core[0], core[1], core[2], 0.9f);
                    }
                    lx = x; ly = yy;
                }
            }
        }
    }

    // ---- pass 2: shade + composite
    const float inkW = sd.inkW * P.inkAmt * u1080;
    const float softK = sd.soft * (P.softness * 2.0f) + 0.0f;
    const float ringAmt = P.ring, flareAmt = P.flare;
    const float ringDur = 0.6f * oLen, flareDur = 0.38f * oLen;
    const bool ringOn = ringAmt > 0.0f && openAge >= 0.0f && openAge < ringDur;
    const bool flareOn = flareAmt > 0.0f && openAge >= 0.0f && openAge < flareDur;
    const float ru = ringOn ? openAge / ringDur : 1.0f;
    const float ringR = (0.02f + 0.42f * (1.0f - std::pow(1.0f - ru, 3.0f))) * L;   // cells
    const float ringW = (0.010f + 0.035f * (1.0f - ru) * (1.0f - ru)) * L;
    const float ringFade = std::pow(1.0f - ru, 1.3f) * ringAmt;
    const float fu = flareOn ? openAge / flareDur : 1.0f;
    const float flash = flareOn ? flareAmt * std::pow(1.0f - fu, 3.0f) : 0.0f;
    const bool hard = sd.bands > 0;
    const float glowAmt = P.glow * sd.glow;
    const float rimAmt = P.rim * sd.rim;
    float glowCol[3], rimCol[3];
    for (int k = 0; k < 3; ++k) {
        glowCol[k] = 0.55f * mid[k] + 0.45f * outer[k];
        rimCol[k] = 0.5f * mid[k] + 0.5f * core[k];
    }
    if (P.style == ST_DARK) for (int k = 0; k < 3; ++k) { glowCol[k] = ink[k] * 0.7f + outer[k] * 0.3f; rimCol[k] = ink[k]; }
    const float envNow = saturate(C.envNow);

    parRows(H, [&](int y) {
        PF_Pixel* d = dst.row(y);
        const PF_Pixel* s = (haveSrc && y < src.h) ? src.row(y) : nullptr;
        const float* fr = FF.row(y);
        const float* fu_ = FF.row(std::max(0, y - 1));
        const float* fd_ = FF.row(std::min(H - 1, y + 1));
        const float Y = (y + 0.5f) / Lpx;
        for (int x = 0; x < W; ++x) {
            const float X = (x + 0.5f) / Lpx;
            const float gx = (x + 0.5f) * sx - 0.5f, gy = (y + 0.5f) * sy - 0.5f;
            const float f = fr[x];
            const float gxp = 0.5f * (fr[std::min(W - 1, x + 1)] - fr[std::max(0, x - 1)]);
            const float gyp = 0.5f * (fd_[x] - fu_[x]);
            const float grad = std::sqrt(gxp * gxp + gyp * gyp) + 1e-5f;
            const float aa = std::max(grad * 0.75f, softK);
            // ---- aura colour / alpha (straight)
            float ar = 0, ag = 0, ab = 0, aA = 0;
            if (f > sd.t0 * 0.3f) {
                const float c0 = smoothstepf(sd.t0 - aa, sd.t0 + aa, f);
                if (hard) {
                    const float c1 = smoothstepf(sd.t1 - aa, sd.t1 + aa, f);
                    const float c2 = smoothstepf(sd.t2 - aa, sd.t2 + aa, f);
                    ar = lerpf(lerpf(outer[0], mid[0], c1), core[0], c2);
                    ag = lerpf(lerpf(outer[1], mid[1], c1), core[1], c2);
                    ab = lerpf(lerpf(outer[2], mid[2], c1), core[2], c2);
                } else {
                    const float u = saturate((f - sd.t0) / std::max(0.05f, sd.t2 - sd.t0));
                    const float u1 = smoothstepf(0.0f, 0.55f, u), u2 = smoothstepf(0.45f, 1.0f, u);
                    ar = lerpf(lerpf(outer[0], mid[0], u1), core[0], u2);
                    ag = lerpf(lerpf(outer[1], mid[1], u1), core[1], u2);
                    ab = lerpf(lerpf(outer[2], mid[2], u1), core[2], u2);
                }
                aA = c0 * sd.opacity;
                if (!hard) aA *= 0.55f + 0.45f * smoothstepf(sd.t0, sd.t1, f);
                if (inkW > 0.05f) {
                    const float dpx = std::fabs(f - sd.t0) / grad;
                    const float line = 1.0f - smoothstepf(inkW * 0.5f - 0.5f, inkW * 0.5f + 0.6f, dpx);
                    const float la = line * saturate(f / std::max(1e-3f, sd.t0 * 0.6f));
                    ar = lerpf(ar, ink[0], line); ag = lerpf(ag, ink[1], line); ab = lerpf(ab, ink[2], line);
                    aA = std::max(aA, la * sd.opacity);
                }
            }
            if (sd.smoke > 0.0f) {
                const float hz = smoothstepf(sd.t0 * 0.25f, sd.t0 * 1.1f, f) * (1.0f - aA) * sd.smoke * 0.6f;
                const float na = 1.0f - (1.0f - aA) * (1.0f - hz);
                if (na > 1e-4f) {
                    ar = (ar * aA + outer[0] * 0.25f * hz * (1.0f - aA)) / na;
                    ag = (ag * aA + outer[1] * 0.25f * hz * (1.0f - aA)) / na;
                    ab = (ab * aA + outer[2] * 0.25f * hz * (1.0f - aA)) / na;
                }
                aA = na;
            }
            // ---- shockwave ring + inner wash (light, additive)
            float lr = 0, lg = 0, lb = 0, lA = 0;
            if (ringOn && !S.dist.empty()) {
                const float dcell = bil(S.dist.data(), gw, gh, gx, gy);
                const float wob = (vnoise2(X * 9.0f, Y * 9.0f, sdd + 61u) - 0.5f) * 0.25f * ringW;
                const float dd = std::fabs(dcell - ringR + wob);
                const float pxCell = 1.0f / sx;
                float band;
                if (hard) band = 1.0f - smoothstepf(ringW * 0.5f - 0.7f / pxCell, ringW * 0.5f + 0.7f / pxCell, dd);
                else      band = std::exp(-(dd * dd) / (ringW * ringW * 0.35f));
                const float dd2 = std::fabs(dcell - ringR * 0.72f);
                const float band2 = (1.0f - smoothstepf(ringW * 0.18f, ringW * 0.18f + 1.2f / pxCell, dd2)) * 0.8f;
                const float wash = dcell < ringR ? 0.22f * std::pow(dcell / std::max(1.0f, ringR), 2.0f) : 0.0f;
                const float outside = smoothstepf(0.3f, 1.5f, dcell);
                const float I = ringFade * (1.5f * band + band2 * (1.0f - ru) + wash) * outside;
                const float hot = saturate(band * 1.2f + band2);
                lr += I * lerpf(mid[0], core[0], hot); lg += I * lerpf(mid[1], core[1], hot); lb += I * lerpf(mid[2], core[2], hot);
                lA = std::max(lA, saturate(I));
            }
            if (flareOn) for (const auto& fl : S.flares) {
                const float flareCx = fl.cx / sx, flareCy = fl.cy / sy, bodyH = fl.h / sy;
                const float dx = x + 0.5f - flareCx, dy = y + 0.5f - flareCy;
                const float dl = std::sqrt(dx * dx + dy * dy);
                const float R = std::max(4.0f, bodyH * (0.10f + 0.35f * std::sqrt(fu)));
                const float coreI = std::exp(-(dl * dl) / (R * R * 0.18f)) * (1.0f - fu);
                const float ang = std::atan2(dy, dx);
                const float sp = vnoise1(ang * 9.549f + 40.0f, sdd + 71u);   // 60 sectors over 2pi
                const float spokes = std::pow(saturate((sp - 0.45f) * 2.2f), 3.0f) *
                                     std::exp(-dl / std::max(4.0f, bodyH * (0.25f + 0.9f * fu))) * std::pow(1.0f - fu, 1.5f);
                const float I = flareAmt * (coreI * 1.4f + spokes * 1.3f);
                lr += I * core[0]; lg += I * core[1]; lb += I * core[2];
                lA = std::max(lA, saturate(I));
            }
            // ---- glow
            const float gI = saturate(cubic(G.v.data(), gw, gh, gx, gy) * 1.6f) * glowAmt;
            // ---- source pixel
            float sr = 0, sg = 0, sb = 0, sa = 0;
            if (s && x < src.w) { sr = s[x].red / 255.0f; sg = s[x].green / 255.0f; sb = s[x].blue / 255.0f; sa = s[x].alpha / 255.0f; }
            const float m = mOnly.at(x, y);
            const float charA = sa * m;
            // rim light inside the body edge
            const float band = saturate((M.at(x, y) - MB.at(x, y)) * 3.0f) * charA;
            const float lightHere = saturate(cubic(GR.v.data(), gw, gh, gx, gy) * 2.2f) * envNow + flash * 0.8f;
            const float rimI = saturate(band * lightHere * rimAmt);

            float orr, og, ob, oa;   // premultiplied result
            if (P.output == OUT_MATTE) {
                const float v = saturate(f / std::max(0.05f, sd.t2));
                d[x].alpha = 255; d[x].red = d[x].green = d[x].blue = to8(v);
                continue;
            }
            if (P.output == OUT_GLOW) {
                const float a = saturate(gI * 0.9f);
                d[x].alpha = to8(a);
                d[x].red = to8(glowCol[0]); d[x].green = to8(glowCol[1]); d[x].blue = to8(glowCol[2]);
                continue;
            }
            if (P.output == OUT_RIM) {
                d[x].alpha = to8(rimI);
                d[x].red = to8(rimCol[0]); d[x].green = to8(rimCol[1]); d[x].blue = to8(rimCol[2]);
                continue;
            }
            if (P.output == OUT_SPARKS) {
                const size_t i = (size_t)y * W + x;
                const float a = wantSparks ? saturate(SA.v[i]) : 0.0f;
                d[x].alpha = to8(a);
                if (a > 1e-4f) { d[x].red = to8(SR.v[i] / a); d[x].green = to8(SG.v[i] / a); d[x].blue = to8(SB.v[i] / a); }
                else d[x].red = d[x].green = d[x].blue = 0;
                continue;
            }
            // aura premult
            const float apr = ar * aA, apg = ag * aA, apb = ab * aA;
            if (P.output == OUT_AURA) {
                orr = apr; og = apg; ob = apb; oa = aA;
                // ring/flare as light over the aura
                orr = orr + lr - orr * saturate(lr); og = og + lg - og * saturate(lg); ob = ob + lb - ob * saturate(lb);
                oa = 1.0f - (1.0f - oa) * (1.0f - lA);
            } else {
                // background part of the layer (only non-zero with a matte layer)
                const float bgA = sa * (1.0f - m);
                const float bpr = sr * bgA, bpg = sg * bgA, bpb = sb * bgA;
                // aura behind the character, over the background
                float ur, ug, ub, ua;
                const bool behind = P.layering != LY_FRONT;
                if (behind) {
                    const float ad = sd.additive;
                    ur = lerpf(apr + bpr * (1.0f - aA), bpr + apr - bpr * apr, ad);
                    ug = lerpf(apg + bpg * (1.0f - aA), bpg + apg - bpg * apg, ad);
                    ub = lerpf(apb + bpb * (1.0f - aA), bpb + apb - bpb * apb, ad);
                    ua = 1.0f - (1.0f - aA) * (1.0f - bgA);
                } else { ur = bpr; ug = bpg; ub = bpb; ua = bgA; }
                // character over it
                const float cpr = sr * charA, cpg = sg * charA, cpb = sb * charA;
                orr = cpr + ur * (1.0f - charA);
                og = cpg + ug * (1.0f - charA);
                ob = cpb + ub * (1.0f - charA);
                oa = charA + ua * (1.0f - charA);
                // rim light (screen, premult)
                if (rimI > 0.0f) {
                    orr += rimI * rimCol[0] * (charA - orr * 1.0f) ; og += rimI * rimCol[1] * (charA - og); ob += rimI * rimCol[2] * (charA - ob);
                }
                // flash: the impact-frame white-out on the character
                if (flash > 0.0f) {
                    const float k = flash * 0.4f * charA;
                    orr += (core[0] * charA - orr) * k; og += (core[1] * charA - og) * k; ob += (core[2] * charA - ob) * k;
                }
                // in front
                float fa = 0.0f;
                if (P.layering == LY_FRONT) fa = aA;
                else if (P.layering == LY_BOTH && P.frontWisps > 0.0f && charA > 0.0f && aA > 0.0f) {
                    const float th = 0.80f - 0.32f * saturate(P.frontWisps);
                    const float sel = smoothstepf(th, th + 0.04f, vnoise2(X * 7.0f, (Y + scroll * 0.8f) * 3.5f, sdd + 91u));
                    fa = aA * sel * (1.0f - bil(S.deep.data(), gw, gh, gx, gy));
                }
                if (fa > 0.0f) {
                    const float ad = sd.additive;
                    const float nr = lerpf(ar * fa + orr * (1.0f - fa), orr + ar * fa - orr * ar * fa, ad);
                    const float ng = lerpf(ag * fa + og * (1.0f - fa), og + ag * fa - og * ag * fa, ad);
                    const float nb = lerpf(ab * fa + ob * (1.0f - fa), ob + ab * fa - ob * ab * fa, ad);
                    orr = nr; og = ng; ob = nb; oa = 1.0f - (1.0f - oa) * (1.0f - fa);
                }
                // glow (light): screen in premult, alpha gains a soft halo
                if (gI > 0.0f) {
                    const float gk = gI * (1.0f - 0.8f * charA);
                    const float gr = gk * glowCol[0] * 0.75f, gg = gk * glowCol[1] * 0.75f, gb = gk * glowCol[2] * 0.75f;
                    const float ga = saturate(gI * 0.55f);
                    const float noa = 1.0f - (1.0f - oa) * (1.0f - ga);
                    if (P.style == ST_DARK) {
                        // dark glow is a shadowy halo, painted under what is there
                        orr = orr + gr * (1.0f - oa) * 0.6f; og = og + gg * (1.0f - oa) * 0.6f; ob = ob + gb * (1.0f - oa) * 0.6f;
                    } else {
                        orr = orr + gr - orr * saturate(gr); og = og + gg - og * saturate(gg); ob = ob + gb - ob * saturate(gb);
                    }
                    oa = noa;
                }
                // ring / flare light
                if (lA > 0.0f) {
                    orr = orr + lr - orr * saturate(lr); og = og + lg - og * saturate(lg); ob = ob + lb - ob * saturate(lb);
                    oa = 1.0f - (1.0f - oa) * (1.0f - lA);
                }
                // sparks
                if (wantSparks) {
                    const size_t i = (size_t)y * W + x;
                    const float pa = saturate(SA.v[i]);
                    if (pa > 0.0f) {
                        orr = orr + SR.v[i] - orr * saturate(SR.v[i]);
                        og = og + SG.v[i] - og * saturate(SG.v[i]);
                        ob = ob + SB.v[i] - ob * saturate(SB.v[i]);
                        oa = 1.0f - (1.0f - oa) * (1.0f - pa);
                    }
                }
            }
            oa = saturate(oa);
            if (oa > 1e-4f) {
                d[x].alpha = to8(oa);
                d[x].red = to8(orr / oa); d[x].green = to8(og / oa); d[x].blue = to8(ob / oa);
            } else {
                d[x].alpha = 0; d[x].red = d[x].green = d[x].blue = 0;
            }
        }
    });
    st.drawMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tDraw0).count();
    return st;
}

} // namespace faura
} // namespace ztfx

#endif // ZTFX_FLUIDAURA_H
