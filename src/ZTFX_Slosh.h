/*
 * ZTFX_Slosh.h -- the renderer behind ZT Slosh.
 *
 * Liquid inside a drawn container. Put the effect on a bottle, glass, flask,
 * potion or tank and it fills the inside of the drawing with liquid that stays
 * level when the layer tips, piles up against the back wall when the layer
 * accelerates, rings back and forth, and settles.
 *
 * HOW IT IS BUILT
 *   - THE INSIDE is found from the drawing itself. A pixel is inside when it is
 *     paint, or when there is paint to its left, to its right AND below it (the
 *     cup rule). That one rule covers a solid silhouette, a closed outline and
 *     an open-topped glass, with nothing to mask. Wall Thickness then pulls the
 *     liquid in from the edge.
 *   - THE SURFACE is one straight line across the container, plus waves. Its
 *     tilt is a damped spring chasing the direction "down" really is for the
 *     liquid: gravity minus the container's own acceleration, in world space.
 *   - VOLUME IS KEPT. Wherever the surface tilts, the line is slid until the
 *     same share of the inside is below it, so the liquid never grows or
 *     drains as it rocks.
 *   - NOTHING IS STORED BETWEEN FRAMES. The spring is re-run from rest over a
 *     window of past frames, reading where the layer really was at each one, so
 *     any frame renders alone and scrubbing matches a straight render.
 *
 * Shared with tests/slosh_preview.cpp.
 */

#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_Xf2.h"

namespace ztfx {
namespace slosh {

struct Params {
    float fill       = 0.55f;   // share of the inside that is liquid
    float amount     = 1.0f;    // how hard motion pushes the liquid
    float speedHz    = 1.6f;    // rocking rate
    float settle     = 0.25f;   // 0 = rings for ever, 1 = dead
    float wave       = 0.5f;    // surface waves thrown up by rocking
    float ripple     = 0.2f;    // idle ripple when nothing moves
    float manualTilt = 0.0f;    // radians, added to the simulated tilt
    float wall       = 6.0f;    // output pixels kept clear inside the edge
    float band       = 10.0f;   // output pixels: thickness of the lit surface band
    float depthShade = 0.45f;   // how much darker the bottom gets
    float glint      = 0.35f;   // light stripe down one side
    int   bubbles    = 8;
    int   layering   = 1;       // 1 auto, 2 behind art, 3 in front of art
    float opacity    = 0.85f;   // when in front of the art
    float colour[3]  = {0.20f, 0.62f, 0.92f};
    float surface[3] = {0.70f, 0.90f, 1.00f};
    bool  showInside = false;
    uint32_t seed    = 1u;
    float unit       = 1.0f;    // output pixels per 1 px at 1080p
};

struct State {
    float tilt = 0.0f;          // world-space lean of "down", radians, + toward +x
    float energy = 0.0f;        // 0..1 how stirred up the surface is
};

struct Stats {
    float insideFrac = 0.0f;    // inside area / layer area
    float liquidFrac = 0.0f;    // liquid area / inside area
    float tiltLayer = 0.0f;     // lean of "down" in layer space, radians
    bool  inFront = false;
};

// ------------------------------------------------------------ the spring ----
// hist: layer->world at each past frame, oldest first, last = this frame.
// (cx, cy): the container's centre in the same layer units the transforms use.
// heightL: the container's height in those units.
inline State simulate(const std::vector<Xf2>& hist, float dt, const Params& P,
                      float cx, float cy, float heightL) {
    State s;
    const int n = (int)hist.size();
    if (n < 3 || dt <= 0.0f) return s;
    // Treat the container as a quarter of a metre tall. That fixes how many
    // pixels per second squared gravity is, so a small prop and a big one slosh
    // alike and the layer's own scale drops out.
    const float hWorld = std::max(4.0f, heightL * hist[n - 1].scale());
    const float G = 39.0f * hWorld;
    const float w0 = 2.0f * kPI * std::max(0.1f, P.speedHz);
    const float zeta = lerpf(0.02f, 0.65f, saturate(P.settle));
    const float maxTilt = 0.80f;
    std::vector<float> px((size_t)n), py((size_t)n);
    for (int k = 0; k < n; ++k) hist[k].apply(cx, cy, px[k], py[k]);
    float th = 0.0f, om = 0.0f, en = 0.0f;
    const int sub = 6;
    const float h = dt / sub;
    for (int k = 1; k < n; ++k) {
        const int k0 = k - 1, k1 = k, k2 = std::min(n - 1, k + 1);
        // acceleration over this frame; the last frame reuses the one before it
        float ax = (px[k2] - 2.0f * px[k1] + px[k0]) / (dt * dt);
        float ay = (py[k2] - 2.0f * py[k1] + py[k0]) / (dt * dt);
        if (k == n - 1 && n >= 3) {
            ax = (px[k1] - 2.0f * px[k0] + px[std::max(0, k0 - 1)]) / (dt * dt);
            ay = (py[k1] - 2.0f * py[k0] + py[std::max(0, k0 - 1)]) / (dt * dt);
        }
        const float gx = -ax * P.amount, gy = std::max(G * 0.15f, G - ay * P.amount);
        const float target = clampf(std::atan2(gx, gy), -maxTilt, maxTilt);
        for (int i = 0; i < sub; ++i) {
            const float acc = -w0 * w0 * (th - target) - 2.0f * zeta * w0 * om;
            om += acc * h;
            th += om * h;
            en += (std::fabs(om) * 0.35f - en * 2.2f) * h;
        }
        th = clampf(th, -0.95f, 0.95f);
    }
    s.tilt = th;
    s.energy = saturate(en);
    return s;
}

// ------------------------------------------------------------ the inside ----
// 1 where the drawing can hold liquid, 0 elsewhere.
inline void findInside(const Img& src, Plane& inside) {
    const int W = src.w, H = src.h;
    inside.init(W, H);
    std::vector<uint8_t> wall((size_t)W * H), l((size_t)W * H), r((size_t)W * H);
    for (int y = 0; y < H; ++y) {
        const PF_Pixel* sp = src.row(y);
        uint8_t* wr = &wall[(size_t)y * W];
        uint8_t* lr = &l[(size_t)y * W];
        uint8_t* rr = &r[(size_t)y * W];
        for (int x = 0; x < W; ++x) wr[x] = sp[x].alpha > 96 ? 1 : 0;
        uint8_t f = 0;
        for (int x = 0; x < W; ++x) { f |= wr[x]; lr[x] = f; }
        f = 0;
        for (int x = W - 1; x >= 0; --x) { f |= wr[x]; rr[x] = f; }
    }
    std::vector<uint8_t> below((size_t)W, 0);
    for (int y = H - 1; y >= 0; --y) {
        const uint8_t* wr = &wall[(size_t)y * W];
        const uint8_t* lr = &l[(size_t)y * W];
        const uint8_t* rr = &r[(size_t)y * W];
        float* ir = inside.row(y);
        for (int x = 0; x < W; ++x) {
            below[x] |= wr[x];
            ir[x] = (wr[x] || (lr[x] && rr[x] && below[x])) ? 1.0f : 0.0f;
        }
    }
}

// Chamfer distance to the nearest pixel that is NOT inside, in pixels.
inline void distanceInside(const Plane& inside, Plane& dist) {
    const int W = inside.w, H = inside.h;
    dist.init(W, H);
    const float BIG = 1e6f, D1 = 1.0f, D2 = 1.41421f;
    for (int y = 0; y < H; ++y) {
        float* d = dist.row(y);
        const float* in = inside.row(y);
        for (int x = 0; x < W; ++x) {
            if (in[x] < 0.5f) { d[x] = 0.0f; continue; }
            float v = BIG;
            if (x == 0 || y == 0 || x == W - 1) v = 1.0f;      // the layer edge is a wall too
            if (x > 0) v = std::min(v, d[x - 1] + D1);
            if (y > 0) {
                const float* u = dist.row(y - 1);
                v = std::min(v, u[x] + D1);
                if (x > 0) v = std::min(v, u[x - 1] + D2);
                if (x < W - 1) v = std::min(v, u[x + 1] + D2);
            }
            d[x] = v;
        }
    }
    for (int y = H - 1; y >= 0; --y) {
        float* d = dist.row(y);
        for (int x = W - 1; x >= 0; --x) {
            if (d[x] == 0.0f) continue;
            float v = d[x];
            if (y == H - 1) v = std::min(v, 1.0f);
            if (x < W - 1) v = std::min(v, d[x + 1] + D1);
            if (y < H - 1) {
                const float* u = dist.row(y + 1);
                v = std::min(v, u[x] + D1);
                if (x > 0) v = std::min(v, u[x - 1] + D2);
                if (x < W - 1) v = std::min(v, u[x + 1] + D2);
            }
            d[x] = v;
        }
    }
}

inline uint32_t mixu(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x85EBCA6Bu + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
    return h;
}
inline float rnd(uint32_t s, uint32_t k) { return (mixu(s, k) & 0x00FFFFFFu) / 16777216.0f; }

// -------------------------------------------------------------- render ----
// src and dst are the same size. cur is this frame's layer->world transform
// (identity when the host cannot say). t is comp time in seconds.
inline Stats render(const Img& src, Img& dst, const Params& P, const State& S,
                    const Xf2& cur, double t) {
    Stats st;
    const int W = std::min(src.w, dst.w), H = std::min(src.h, dst.h);
    auto passthrough = [&]() {
        for (int y = 0; y < dst.h; ++y) {
            PF_Pixel* dp = dst.row(y);
            for (int x = 0; x < dst.w; ++x) {
                if (y < H && x < W) dp[x] = src.row(y)[x];
                else { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; }
            }
        }
    };
    if (W <= 0 || H <= 0) { passthrough(); return st; }
    if (P.fill <= 0.0005f && !P.showInside) { passthrough(); return st; }

    Img s2 = src; s2.w = W; s2.h = H;
    Plane inside, dist;
    findInside(s2, inside);
    distanceInside(inside, dist);

    // "down" for the liquid, in layer space
    const float thw = S.tilt + P.manualTilt;
    float dwx = std::sin(thw), dwy = std::cos(thw);
    const Xf2 inv = cur.inverse();
    float dx, dy;
    inv.applyLin(dwx, dwy, dx, dy);
    { const float l = std::sqrt(dx * dx + dy * dy); if (l > 1e-6f) { dx /= l; dy /= l; } else { dx = 0; dy = 1; } }
    const float tx = dy, ty = -dx;                       // along the surface
    st.tiltLayer = std::atan2(dx, dy);

    // the space the liquid may occupy, and its extent along "down" and along the surface
    const float wall = std::max(0.0f, P.wall);
    float smin = 1e9f, smax = -1e9f, umin = 1e9f, umax = -1e9f;
    double nInside = 0, nAllowed = 0, opaque = 0;
    for (int y = 0; y < H; ++y) {
        const float* dr = dist.row(y);
        const float* ir = inside.row(y);
        const PF_Pixel* sp = src.row(y);
        for (int x = 0; x < W; ++x) {
            if (ir[x] > 0.5f) { nInside += 1; if (sp[x].alpha > 200) opaque += 1; }
            if (dr[x] <= wall) continue;
            nAllowed += 1;
            const float sv = x * dx + y * dy, uv = x * tx + y * ty;
            if (sv < smin) smin = sv;
            if (sv > smax) smax = sv;
            if (uv < umin) umin = uv;
            if (uv > umax) umax = uv;
        }
    }
    st.insideFrac = (float)(nInside / ((double)W * H));
    if (nAllowed < 16.0) { passthrough(); return st; }
    const bool inFront = P.layering == 3 || (P.layering == 1 && opaque > 0.6 * nInside);
    st.inFront = inFront;

    // slide the surface until the right share of the inside is below it
    const int NB = 2048;
    std::vector<double> hist((size_t)NB, 0.0);
    const float sr = std::max(1e-3f, smax - smin);
    for (int y = 0; y < H; ++y) {
        const float* dr = dist.row(y);
        for (int x = 0; x < W; ++x) {
            if (dr[x] <= wall) continue;
            int b = (int)(((x * dx + y * dy) - smin) / sr * (NB - 1));
            b = b < 0 ? 0 : (b > NB - 1 ? NB - 1 : b);
            hist[(size_t)b] += 1.0;
        }
    }
    const double want = saturate(P.fill) * nAllowed;
    double acc = 0; int bi = NB - 1;
    for (; bi >= 0; --bi) { acc += hist[(size_t)bi]; if (acc >= want) break; }
    if (bi < 0) bi = 0;
    // inside the bin, place the line where the count is met exactly
    const double over = acc - want;
    const float fracIn = hist[(size_t)bi] > 0 ? (float)(over / hist[(size_t)bi]) : 0.0f;
    const float s0 = smin + ((float)bi + fracIn) / (NB - 1) * sr;

    // waves on the surface
    const float span = std::max(8.0f, umax - umin);
    const float k1 = 2.0f * kPI / (span / 1.5f);
    const float amp = span * 0.045f * P.wave * S.energy;
    const float idle = P.unit * 2.2f * P.ripple;
    const float tt = (float)t;
    const float band = std::max(0.0f, P.band) * (1.0f + 1.2f * S.energy * P.wave);
    const float depthRange = std::max(8.0f, smax - s0);

    // bubbles: rise from the bottom to the surface on a loop, closed form in time
    struct Bub { float u, s, r; };
    std::vector<Bub> bubs;
    const int nb = std::max(0, std::min(64, P.bubbles));
    for (int i = 0; i < nb; ++i) {
        const uint32_t bs = mixu(P.seed, 700u + (uint32_t)i);
        const float life = lerpf(1.6f, 4.0f, rnd(bs, 1u));
        const float ph = fractf(tt / life + rnd(bs, 2u));
        Bub b;
        b.u = lerpf(umin + span * 0.12f, umax - span * 0.12f, rnd(bs, 3u))
            + std::sin(tt * lerpf(2.0f, 5.0f, rnd(bs, 4u)) + rnd(bs, 5u) * 6.28f) * P.unit * 4.0f;
        b.s = lerpf(smax, s0, ph);
        b.r = P.unit * lerpf(2.5f, 7.0f, rnd(bs, 6u)) * (0.6f + 0.4f * ph);
        bubs.push_back(b);
    }

    const float deep[3] = { P.colour[0] * (1.0f - P.depthShade), P.colour[1] * (1.0f - P.depthShade),
                            P.colour[2] * (1.0f - 0.7f * P.depthShade) };
    double nLiquid = 0;
    const float glintLo = wall + P.unit * 5.0f, glintHi = wall + P.unit * 13.0f;

    for (int y = 0; y < dst.h; ++y) {
        PF_Pixel* dp = dst.row(y);
        if (y >= H) { for (int x = 0; x < dst.w; ++x) { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; } continue; }
        const PF_Pixel* sp = src.row(y);
        const float* dr = dist.row(y);
        const float* ir = inside.row(y);
        for (int x = 0; x < dst.w; ++x) {
            if (x >= W) { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; continue; }
            const float sa = sp[x].alpha / 255.0f;
            const float sr8 = sp[x].red / 255.0f, sg8 = sp[x].green / 255.0f, sb8 = sp[x].blue / 255.0f;
            if (P.showInside) {
                const float v = dr[x] > wall ? 1.0f : (ir[x] > 0.5f ? 0.45f : 0.0f);
                dp[x].alpha = 255; dp[x].red = to8(v); dp[x].green = to8(v * 0.9f); dp[x].blue = to8(0.15f + v * 0.3f);
                continue;
            }
            // liquid coverage at this pixel
            float cov = 0.0f, depth = 0.0f;
            const float edge = saturate(dr[x] - wall);
            if (edge > 0.0f) {
                const float sv = x * dx + y * dy, uv = x * tx + y * ty;
                const float hgt = amp * (0.7f * std::sin(k1 * uv + tt * 7.0f) + 0.3f * std::sin(2.3f * k1 * uv - tt * 11.0f))
                                + idle * std::sin(k1 * 2.0f * uv + tt * 2.4f);
                depth = sv - s0 + hgt;
                cov = saturate(depth + 0.5f) * edge;
            }
            if (cov <= 0.0f) { dp[x] = sp[x]; continue; }
            nLiquid += cov;
            // colour: lit band at the top, darker with depth, a glint down the high side
            float lr, lg, lb;
            const float dn = saturate(depth / depthRange);
            lr = lerpf(P.colour[0], deep[0], dn); lg = lerpf(P.colour[1], deep[1], dn); lb = lerpf(P.colour[2], deep[2], dn);
            if (depth < band) { lr = P.surface[0]; lg = P.surface[1]; lb = P.surface[2]; }
            else if (depth < band + P.unit * 2.0f) {
                lr = lerpf(lr, deep[0], 0.5f); lg = lerpf(lg, deep[1], 0.5f); lb = lerpf(lb, deep[2], 0.5f);
            }
            if (P.glint > 0.0f && dr[x] > glintLo && dr[x] < glintHi && depth > band * 1.6f) {
                // only on the side the light comes from
                const float uv = x * tx + y * ty;
                if (uv < umin + span * 0.42f) {
                    lr = lerpf(lr, 1.0f, P.glint); lg = lerpf(lg, 1.0f, P.glint); lb = lerpf(lb, 1.0f, P.glint);
                }
            }
            for (const Bub& b : bubs) {
                const float sv = x * dx + y * dy, uv = x * tx + y * ty;
                const float bd = std::sqrt((uv - b.u) * (uv - b.u) + (sv - b.s) * (sv - b.s));
                const float ring = saturate(1.2f - std::fabs(bd - b.r));
                if (ring > 0.0f && depth > band) {
                    lr = lerpf(lr, P.surface[0], ring * 0.9f); lg = lerpf(lg, P.surface[1], ring * 0.9f); lb = lerpf(lb, P.surface[2], ring * 0.9f);
                }
            }
            float orr, og, ob, oa;
            if (inFront) {
                const float a = cov * saturate(P.opacity);
                orr = lerpf(sr8, lr, a); og = lerpf(sg8, lg, a); ob = lerpf(sb8, lb, a);
                oa = std::max(sa, a);
                if (sa <= 0.0f) { orr = lr; og = lg; ob = lb; }
            } else {
                // art over liquid
                oa = sa + cov * (1.0f - sa);
                if (oa > 1e-5f) {
                    orr = (sr8 * sa + lr * cov * (1.0f - sa)) / oa;
                    og  = (sg8 * sa + lg * cov * (1.0f - sa)) / oa;
                    ob  = (sb8 * sa + lb * cov * (1.0f - sa)) / oa;
                } else { orr = og = ob = 0.0f; }
            }
            dp[x].alpha = to8(oa); dp[x].red = to8(orr); dp[x].green = to8(og); dp[x].blue = to8(ob);
        }
    }
    st.liquidFrac = (float)(nLiquid / std::max(1.0, nAllowed));
    return st;
}

} // namespace slosh
} // namespace ztfx
