/*
 * ZTFX_ClashStorm.h -- the renderer behind ZT Clash Storm.
 *
 * The manga panel where two fighters trade blows too fast to see: the page
 * fills with fat brush crescents that wrap around them, thin wind lines riding
 * beside each cut, thorn-like barbs thrown off the outside of the swing, hatch
 * patches, black four-point sparks, flying shards and white jagged bursts where
 * the blows meet. This draws that panel, and keeps redrawing it.
 *
 * HOW IT IS BUILT
 *   - The storm is a stream of HITS. Hit i is born at a fixed time, lives a few
 *     frames, and everything about it (where, how big, which way it swings) is
 *     hashed from (seed, i). Nothing is stored between frames, so any frame
 *     renders alone and scrubbing matches a straight render.
 *   - Each hit is a brush stroke along an ellipse arc (or a straight cut). The
 *     visible part is a WINDOW that runs along the path: the tip shoots out
 *     first, the stroke fills in behind it, then the tail eats it up. That
 *     moving window is what reads as a swing instead of a shape fading in.
 *   - Time is read on a hold clock (Drawn FPS), so the storm snaps from drawing
 *     to drawing like limited animation, and a little boil redraws each hold.
 *   - Ink goes into float coverage planes (under-ink, white, over-ink) and is
 *     composited once, so crossing strokes never double-darken or go grey.
 *
 * Shared with tests/clashstorm_preview.cpp, which renders the same code to
 * pictures without After Effects.
 */

#pragma once

#include "ZTFX_Common.h"

namespace ztfx {
namespace clash {

struct Params {
    float fury       = 1.0f;    // 0..1 master: how much of the storm is present
    float ax = 0, ay = 0;       // fighter A, output pixels
    float bx = 0, by = 0;       // fighter B, output pixels
    float size       = 480.0f;  // storm radius, output pixels
    float density    = 16.0f;   // slashes on screen at once
    float lifeFrames = 6.0f;    // how long one slash lives, comp frames
    float fps        = 24.0f;   // comp frame rate
    float drawnFps   = 12.0f;   // hold clock
    float thick      = 1.0f;    // brush thickness scale
    float sweepDeg   = 170.0f;  // typical arc sweep
    float squash     = 0.55f;   // 0 = round arcs, 1 = flat ellipses
    float straight   = 0.25f;   // share of hits that are straight cuts
    float barbs      = 0.6f;
    float wind       = 0.6f;
    float flash      = 0.7f;
    float flecks     = 0.5f;
    float split      = 0.6f;
    float wash       = 0.4f;    // paper wash under the storm
    float boil       = 0.35f;
    int   style      = 1;       // 1 black ink on paper, 2 white ink on black
    float ink[3]     = {0.0f, 0.0f, 0.0f};
    float core[3]    = {1.0f, 1.0f, 1.0f};
    int   composite  = 1;       // 1 over input, 2 storm only
    uint32_t seed    = 1u;
    float unit       = 1.0f;    // output pixels per 1 px at 1080p
};

struct Stats {
    int   hits = 0;             // hits drawn this frame
    float inkCover = 0.0f;      // mean ink coverage 0..1
    float whiteCover = 0.0f;    // mean white coverage 0..1
};

// ------------------------------------------------------------- hashing ----
inline uint32_t mixu(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x85EBCA6Bu + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
inline float rnd(uint32_t s, uint32_t k) { return (mixu(s, k) & 0x00FFFFFFu) / 16777216.0f; }

// --------------------------------------------------------- rasterising ----
// A tapered capsule: radius r0 at (x0,y0) running to r1 at (x1,y1). Coverage is
// max-combined, so overlapping strokes stay one flat tone. A radius of zero at
// one end is what gives every stroke its sharp brush tip.
inline void capsule(Plane& P, float x0, float y0, float r0, float x1, float y1, float r1) {
    const float rm = std::max(r0, r1) + 1.5f;
    int minx = (int)std::floor(std::min(x0, x1) - rm), maxx = (int)std::ceil(std::max(x0, x1) + rm);
    int miny = (int)std::floor(std::min(y0, y1) - rm), maxy = (int)std::ceil(std::max(y0, y1) + rm);
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > P.w - 1) maxx = P.w - 1;
    if (maxy > P.h - 1) maxy = P.h - 1;
    if (minx > maxx || miny > maxy) return;
    const float dx = x1 - x0, dy = y1 - y0;
    const float l2 = dx * dx + dy * dy;
    const float inv = l2 > 1e-6f ? 1.0f / l2 : 0.0f;
    for (int y = miny; y <= maxy; ++y) {
        float* row = P.row(y);
        const float py = (float)y - y0;
        for (int x = minx; x <= maxx; ++x) {
            const float px = (float)x - x0;
            float t = (px * dx + py * dy) * inv;
            t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
            const float ex = px - dx * t, ey = py - dy * t;
            const float r = r0 + (r1 - r0) * t;
            const float d2 = ex * ex + ey * ey;
            const float ro = r + 0.5f;
            if (d2 >= ro * ro) continue;
            const float c = ro - std::sqrt(d2);
            const float cc = c > 1.0f ? 1.0f : c;
            if (cc > row[x]) row[x] = cc;
        }
    }
}

// --------------------------------------------------------------- paths ----
struct Path {
    bool  line = false;
    float cx = 0, cy = 0, R = 1, k = 1, cr = 1, sr = 0, a0 = 0, sweep = 1;   // ellipse arc
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0, bow = 0;                           // straight cut

    void at(float u, float& x, float& y) const {
        if (line) {
            // a straight cut with a slight bow, so it reads as a swing not a ruler line
            const float b = bow * 4.0f * u * (1.0f - u);
            const float dx = x1 - x0, dy = y1 - y0;
            x = x0 + dx * u - dy * b;
            y = y0 + dy * u + dx * b;
            return;
        }
        const float th = a0 + sweep * u;
        const float ex = R * std::cos(th), ey = R * k * std::sin(th);
        x = cx + ex * cr - ey * sr;
        y = cy + ex * sr + ey * cr;
    }
    // position, unit tangent (toward the tip) and unit normal pointing OUTWARD
    void frame(float u, float& x, float& y, float& tx, float& ty, float& nx, float& ny) const {
        at(u, x, y);
        float xa, ya, xb, yb;
        at(u - 0.004f, xa, ya);
        at(u + 0.004f, xb, yb);
        tx = xb - xa; ty = yb - ya;
        const float l = std::sqrt(tx * tx + ty * ty);
        if (l > 1e-6f) { tx /= l; ty /= l; } else { tx = 1; ty = 0; }
        nx = -ty; ny = tx;
        if (!line) {
            if (nx * (x - cx) + ny * (y - cy) < 0.0f) { nx = -nx; ny = -ny; }
        }
    }
    float length() const {
        float len = 0, px, py, qx, qy;
        at(0.0f, px, py);
        for (int i = 1; i <= 12; ++i) {
            at(i / 12.0f, qx, qy);
            len += std::sqrt((qx - px) * (qx - px) + (qy - py) * (qy - py));
            px = qx; py = qy;
        }
        return len;
    }
};

// Brush width along a stroke, v = 0 at the tail and 1 at the tip. Peaks at
// a/(a+b): a long taper behind, a short sharp one in front.
inline float brush(float v, float a, float b) {
    if (v <= 0.0f || v >= 1.0f) return 0.0f;
    const float pk = a / (a + b);
    const float m = std::pow(pk, a) * std::pow(1.0f - pk, b);
    return std::pow(v, a) * std::pow(1.0f - v, b) / m;
}

// Stroke the path between u0 and u1. off slides the stroke along the outward
// normal (wind lines, split highlights). dashSeed != 0 breaks it into dashes.
inline void strokePath(Plane& P, const Path& path, float u0, float u1, float wmax,
                       float pa, float pb, float off, uint32_t dashSeed, float gap) {
    if (u1 - u0 < 1e-4f || wmax <= 0.02f) return;
    const float len = path.length() * (u1 - u0);
    int n = (int)(len / 5.0f);
    if (n < 6) n = 6;
    if (n > 110) n = 110;
    float px = 0, py = 0, pw = 0;
    for (int i = 0; i <= n; ++i) {
        const float v = (float)i / n;
        float x, y, tx, ty, nx, ny;
        path.frame(u0 + (u1 - u0) * v, x, y, tx, ty, nx, ny);
        x += nx * off; y += ny * off;
        const float w = wmax * brush(v, pa, pb);
        if (i > 0) {
            bool draw = true;
            if (dashSeed) draw = rnd(dashSeed, (uint32_t)(i / 3)) >= gap;
            if (draw) capsule(P, px, py, pw, x, y, w);
        }
        px = x; py = y; pw = w;
    }
}

// A straight tapered spike: full width at the root, a point at the tip.
inline void spike(Plane& P, float x, float y, float dx, float dy, float len, float w) {
    capsule(P, x, y, w, x + dx * len, y + dy * len, 0.0f);
}

// Jagged white burst: a star polygon whose spikes all differ.
inline void burst(Plane& P, float cx, float cy, float rf, int n, uint32_t seed) {
    int minx = std::max(0, (int)std::floor(cx - rf - 2)), maxx = std::min(P.w - 1, (int)std::ceil(cx + rf + 2));
    int miny = std::max(0, (int)std::floor(cy - rf - 2)), maxy = std::min(P.h - 1, (int)std::ceil(cy + rf + 2));
    const float rot = rnd(seed, 991u);
    for (int y = miny; y <= maxy; ++y) {
        float* row = P.row(y);
        for (int x = minx; x <= maxx; ++x) {
            const float dx = (float)x - cx, dy = (float)y - cy;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d > rf + 1.0f) continue;
            float a01 = std::atan2(dy, dx) / (2.0f * kPI) + 0.5f + rot;
            a01 -= std::floor(a01);
            const float s = a01 * n;
            const int j = (int)s % n;
            const float f = s - std::floor(s);
            const float lj = 0.40f + 0.60f * rnd(seed, (uint32_t)j);
            const float tri = 1.0f - std::fabs(2.0f * f - 1.0f);
            const float r = rf * (0.28f + 0.72f * lj * std::pow(tri, 1.5f));
            const float c = saturate(r - d + 0.5f);
            if (c > row[x]) row[x] = c;
        }
    }
}

// ---------------------------------------------------------------- hits ----
inline float easeOut(float x) { x = saturate(x); return 1.0f - (1.0f - x) * (1.0f - x); }

inline void drawHit(Plane& K, Plane& Wp, Plane& K2, const Params& P, int idx, float age,
                    uint32_t holdSeed) {
    const uint32_t s = mixu(P.seed, (uint32_t)idx);
    const float U = P.unit;
    const float bj = P.boil;

    // where the two fighters are, and where this blow lands between them
    const float mx0 = 0.5f * (P.ax + P.bx), my0 = 0.5f * (P.ay + P.by);
    float abx = P.bx - P.ax, aby = P.by - P.ay;
    const float abl = std::sqrt(abx * abx + aby * aby);
    if (abl > 1e-3f) { abx /= abl; aby /= abl; } else { abx = 1; aby = 0; }
    const float along = (rnd(s, 1u) - 0.5f) * 0.9f * abl;
    const float perp  = (rnd(s, 2u) + rnd(s, 3u) - 1.0f) * P.size * 0.62f;
    const float extra = (rnd(s, 4u) + rnd(s, 5u) - 1.0f) * P.size * 0.40f;
    const float mx = mx0 + abx * (along + extra) - aby * perp;
    const float my = my0 + aby * (along + extra) + abx * perp;

    // the window that runs along the stroke
    float u0, u1, thin = 1.0f;
    if (age < 0.30f)      { u0 = 0.0f; u1 = 0.18f + 0.82f * easeOut(age / 0.30f); }
    else if (age < 0.58f) { u0 = 0.0f; u1 = 1.0f; }
    else {
        const float q = (age - 0.58f) / 0.42f;
        u0 = 0.92f * q * q + 0.08f * q; u1 = 1.0f;
        thin = 1.0f - 0.55f * q;
    }

    // the brush stroke itself
    Path path;
    const float hBig = rnd(s, 6u);
    const float jit = (rnd(holdSeed, (uint32_t)idx * 7u + 1u) - 0.5f) * bj;
    const float rot = rnd(s, 7u) * 2.0f * kPI + jit * 0.10f;
    const float dir = rnd(s, 8u) < 0.5f ? -1.0f : 1.0f;
    float wmax = P.size * P.thick * lerpf(0.014f, 0.105f, std::pow(hBig, 1.5f));
    const float fat = 0.012f * P.size;   // strokes at least this wide carry barbs, echoes and splits
    path.line = rnd(s, 9u) < P.straight;
    float sizeRef;
    if (path.line) {
        const float L = P.size * lerpf(0.55f, 1.55f, rnd(s, 10u)) * (1.0f + jit * 0.06f);
        const float cx = std::cos(rot), sy = std::sin(rot);
        path.x0 = mx - cx * L * 0.62f; path.y0 = my - sy * L * 0.62f;
        path.x1 = mx + cx * L * 0.38f; path.y1 = my + sy * L * 0.38f;
        path.bow = (rnd(s, 11u) - 0.5f) * 0.10f;
        wmax *= 0.62f;
        sizeRef = L;
    } else {
        const bool orbit = rnd(s, 12u) < 0.60f;
        path.k = lerpf(1.0f, lerpf(0.22f, 0.62f, rnd(s, 13u)), P.squash);
        path.cr = std::cos(rot); path.sr = std::sin(rot);
        path.sweep = dir * P.sweepDeg * (kPI / 180.0f) * lerpf(0.55f, 1.25f, rnd(s, 14u));
        path.a0 = rnd(s, 15u) * 2.0f * kPI;
        if (orbit) {
            // wraps around both fighters
            path.R = P.size * lerpf(0.45f, 1.15f, rnd(s, 16u)) * (1.0f + jit * 0.05f);
            path.cx = mx0 + (rnd(s, 17u) - 0.5f) * P.size * 0.36f;
            path.cy = my0 + (rnd(s, 18u) - 0.5f) * P.size * 0.36f;
        } else {
            // passes through the blow, fattest part on the contact
            path.R = P.size * lerpf(0.30f, 0.95f, rnd(s, 16u)) * (1.0f + jit * 0.05f);
            const float thm = path.a0 + path.sweep * 0.64f;
            const float ex = path.R * std::cos(thm), ey = path.R * path.k * std::sin(thm);
            path.cx = mx - (ex * path.cr - ey * path.sr);
            path.cy = my - (ex * path.sr + ey * path.cr);
        }
        wmax *= 0.55f + 0.60f * path.R / std::max(1.0f, P.size);
        sizeRef = path.R;
    }
    wmax *= thin * (1.0f + jit * 0.25f) * lerpf(0.55f, 1.0f, P.fury);
    const float span = u1 - u0;
    // a stroke that has only just started is short: keep it a sliver, not a blob
    wmax = std::min(wmax, 0.085f * path.length() * span);

    strokePath(K, path, u0, u1, wmax, 1.25f, 0.90f, 0.0f, 0u, 0.0f);

    // a thinner echo of the same swing just outside it
    if (rnd(s, 20u) < 0.62f && wmax > fat)
        strokePath(K, path, u0 + span * 0.08f, u0 + span * 0.86f, wmax * 0.42f, 1.1f, 0.9f,
                   wmax * lerpf(1.55f, 2.3f, rnd(s, 21u)), 0u, 0.0f);

    // white split inside the fat strokes
    if (rnd(s, 22u) < P.split && wmax > fat * 1.4f)
        strokePath(Wp, path, u0 + span * 0.22f, u0 + span * 0.88f, wmax * 0.22f, 1.1f, 0.9f,
                   -wmax * 0.20f, 0u, 0.0f);

    // barbs: thorns thrown off the outside of the swing, raked back toward the tail
    if (P.barbs > 0.0f && wmax > fat * 0.8f) {
        const int nb = (int)(P.barbs * (2.0f + 6.0f * rnd(s, 23u)) + 0.5f);
        for (int b = 0; b < nb; ++b) {
            const uint32_t bs = mixu(s, 100u + (uint32_t)b);
            const float v = lerpf(0.16f, 0.90f, rnd(bs, 1u));
            float x, y, tx, ty, nx, ny;
            path.frame(u0 + span * v, x, y, tx, ty, nx, ny);
            const float side = (path.line && rnd(bs, 2u) < 0.5f) ? -1.0f : 1.0f;
            const float w = wmax * brush(v, 1.25f, 0.90f);
            const float phi = lerpf(0.42f, 1.05f, rnd(bs, 3u));
            const float dx = -tx * std::cos(phi) + nx * side * std::sin(phi);
            const float dy = -ty * std::cos(phi) + ny * side * std::sin(phi);
            const float len = wmax * lerpf(1.4f, 4.6f, rnd(bs, 4u)) * (0.6f + 0.4f * brush(v, 1.25f, 0.90f));
            spike(K, x + nx * side * w * 0.55f, y + ny * side * w * 0.55f, dx, dy, len,
                  w * lerpf(0.28f, 0.55f, rnd(bs, 5u)));
        }
    }

    // wind lines riding beside the cut, redrawn every hold
    if (P.wind > 0.0f) {
        const int nw = (int)(P.wind * (3.0f + 7.0f * rnd(s, 30u)) + 0.5f);
        for (int w = 0; w < nw; ++w) {
            const uint32_t ws = mixu(mixu(s, 200u + (uint32_t)w), bj > 0.01f ? holdSeed : 0u);
            const float side = rnd(ws, 1u) < 0.62f ? 1.0f : -1.0f;
            const float off = side * (wmax * 1.15f + P.size * lerpf(0.008f, 0.17f, std::pow(rnd(ws, 2u), 1.7f)));
            const float a = lerpf(0.0f, 0.55f, rnd(ws, 3u));
            const float b = a + lerpf(0.25f, 0.60f, rnd(ws, 4u));
            strokePath(K, path, u0 + span * a, u0 + span * std::min(1.0f, b),
                       U * lerpf(0.8f, 2.4f, rnd(ws, 5u)), 0.7f, 0.7f, off,
                       mixu(ws, 9u), 0.16f);
        }
        // hatch patch: a block of short parallel lines in the wake
        for (int hp = 0; hp < 3; ++hp) {
            const uint32_t hs = mixu(s, 3100u + (uint32_t)hp);
            if (rnd(hs, 31u) >= P.wind * 0.85f || sizeRef <= 0.0f) continue;
            float x, y, tx, ty, nx, ny;
            path.frame(u0 + span * lerpf(0.18f, 0.82f, rnd(hs, 32u)), x, y, tx, ty, nx, ny);
            const float side = rnd(hs, 33u) < 0.5f ? -1.0f : 1.0f;
            const int nl = 8 + (int)(rnd(hs, 34u) * 14.0f);
            const float sp = U * lerpf(4.0f, 7.5f, rnd(hs, 35u));
            const float base = sizeRef * lerpf(0.14f, 0.38f, rnd(hs, 36u));
            for (int l = 0; l < nl; ++l) {
                const uint32_t ls = mixu(hs, 300u + (uint32_t)l);
                const float o = wmax * 1.3f + sp * (float)(l + 1);
                const float ll = base * lerpf(0.35f, 1.0f, rnd(ls, 1u));
                const float st = base * (rnd(ls, 2u) - 0.5f) * 0.5f;
                const float hx = x + nx * side * o - tx * st, hy = y + ny * side * o - ty * st;
                capsule(K, hx, hy, U * 0.95f, hx - tx * ll, hy - ty * ll, 0.0f);
            }
        }
    }

    // the contact: a jagged white burst with dashes thrown out of it
    const bool flashOn = rnd(s, 40u) < P.flash;
    if (flashOn && age < 0.50f) {
        const float fa = age / 0.50f;
        const float rf = P.size * lerpf(0.07f, 0.17f, rnd(s, 41u)) * (1.0f - 0.45f * fa)
                       * lerpf(0.6f, 1.0f, P.fury);
        burst(Wp, mx, my, rf, 9 + (int)(rnd(s, 42u) * 8.0f), mixu(s, holdSeed));
        const int nd = 12 + (int)(rnd(s, 43u) * 14.0f);
        for (int d = 0; d < nd; ++d) {
            const uint32_t dsd = mixu(mixu(s, 400u + (uint32_t)d), holdSeed);
            const float ang = ((float)d + rnd(dsd, 1u)) / nd * 2.0f * kPI;
            const float r0 = rf * lerpf(1.02f, 1.35f, rnd(dsd, 2u)) * (1.0f + 0.5f * fa);
            const float ln = rf * lerpf(0.35f, 1.25f, rnd(dsd, 3u));
            spike(K2, mx + std::cos(ang) * r0, my + std::sin(ang) * r0,
                  std::cos(ang), std::sin(ang), ln, U * lerpf(1.0f, 3.2f, rnd(dsd, 4u)));
        }
    }

    // black four-point sparks and flying shards
    if (P.flecks > 0.0f) {
        const int nf = (int)(P.flecks * (2.0f + 5.0f * rnd(s, 50u)) + 0.5f);
        for (int f = 0; f < nf; ++f) {
            const uint32_t fs = mixu(s, 500u + (uint32_t)f);
            const float ang = rnd(fs, 1u) * 2.0f * kPI;
            const float dist = P.size * lerpf(0.12f, 0.95f, rnd(fs, 2u)) * (0.55f + 0.75f * age);
            const float fx = mx + std::cos(ang) * dist, fy = my + std::sin(ang) * dist;
            if (rnd(fs, 3u) < 0.38f) {
                // spark: long axis and a shorter cross axis
                const float L = P.size * lerpf(0.020f, 0.075f, rnd(fs, 4u)) * (1.0f - 0.5f * age);
                const float a = rnd(fs, 5u) * kPI + jit;
                const float cx = std::cos(a), sy = std::sin(a);
                const float cw = L * 0.15f;
                spike(K2, fx, fy,  cx,  sy, L, cw);
                spike(K2, fx, fy, -cx, -sy, L, cw);
                spike(K2, fx, fy, -sy,  cx, L * 0.45f, cw);
                spike(K2, fx, fy,  sy, -cx, L * 0.45f, cw);
            } else {
                // shard: a small sharp triangle pointing away from the blow
                const float L = P.size * lerpf(0.016f, 0.055f, rnd(fs, 4u));
                const float a = ang + (rnd(fs, 5u) - 0.5f) * 1.2f;
                spike(K2, fx, fy, std::cos(a), std::sin(a), L, L * lerpf(0.14f, 0.26f, rnd(fs, 6u)));
            }
        }
    }
}

// -------------------------------------------------------------- render ----
// src and dst are 8-bpc ARGB worlds of the same size. t is comp time in seconds.
inline Stats render(const Img& src, Img& dst, const Params& P, double t) {
    Stats st;
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0) return st;
    const int sw = std::min(src.w, W), sh = std::min(src.h, H);

    Plane K, Wp, K2;
    const bool live = P.fury > 0.0005f;
    if (live) {
        K.init(W, H); Wp.init(W, H); K2.init(W, H);

        const float fps = P.fps > 1.0f ? P.fps : 24.0f;
        const float dfps = (P.drawnFps > 0.5f && P.drawnFps < fps) ? P.drawnFps : fps;
        const double hq = std::floor(t * dfps + 1e-4);
        const double tq = hq / dfps;
        const uint32_t holdSeed = mixu(P.seed ^ 0xA53C9E1Du, (uint32_t)(int32_t)hq);

        const float lifeSec = std::max(1.0f, P.lifeFrames) / fps;
        const float rate = std::max(0.25f, P.density) / lifeSec;
        const int i0 = (int)std::floor((tq - lifeSec * 1.35) * rate) - 1;
        const int i1 = (int)std::floor(tq * rate) + 1;
        for (int i = i0; i <= i1; ++i) {
            const uint32_t s = mixu(P.seed, (uint32_t)i);
            if (rnd(s, 60u) >= P.fury) continue;
            const double birth = ((double)i + 0.6 * rnd(s, 61u)) / rate;
            const double life = lifeSec * lerpf(0.70f, 1.30f, rnd(s, 62u));
            const double age = (tq - birth) / life;
            if (age < 0.0 || age >= 1.0) continue;
            drawHit(K, Wp, K2, P, i, (float)age, holdSeed);
            ++st.hits;
        }
    }

    // style: white ink on black is the same drawing with the two colours swapped
    float ink[3], core[3];
    for (int c = 0; c < 3; ++c) {
        ink[c]  = P.style == 2 ? P.core[c] : P.ink[c];
        core[c] = P.style == 2 ? P.ink[c]  : P.core[c];
    }
    const float mx0 = 0.5f * (P.ax + P.bx), my0 = 0.5f * (P.ay + P.by);
    const float washAmt = live ? P.wash * saturate(st.hits / 3.0f) * saturate(P.fury * 1.5f) : 0.0f;
    const float invR = 1.0f / std::max(1.0f, P.size * 1.35f);
    double sumK = 0, sumW = 0;

    for (int y = 0; y < H; ++y) {
        PF_Pixel* dp = dst.row(y);
        const PF_Pixel* sp = y < sh ? src.row(y) : nullptr;
        const float* kr = live ? K.row(y) : nullptr;
        const float* wr = live ? Wp.row(y) : nullptr;
        const float* k2 = live ? K2.row(y) : nullptr;
        for (int x = 0; x < W; ++x) {
            float sa = 0, r = 0, g = 0, b = 0;
            if (sp && x < sw) {
                sa = sp[x].alpha / 255.0f;
                r = sp[x].red / 255.0f; g = sp[x].green / 255.0f; b = sp[x].blue / 255.0f;
            }
            if (!live) {
                if (P.composite == 2) { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; }
                else if (sp && x < sw) dp[x] = sp[x];
                else { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; }
                continue;
            }
            const float k = kr[x], w = wr[x], kk = k2[x];
            sumK += std::max(k * (1.0f - w), kk); sumW += w;
            if (P.composite == 2) {
                // storm only: ink and white on a clear background
                float cr = ink[0], cg = ink[1], cb = ink[2];
                float a = k;
                cr = lerpf(cr, core[0], w); cg = lerpf(cg, core[1], w); cb = lerpf(cb, core[2], w);
                a = std::max(a, w);
                cr = lerpf(cr, ink[0], kk); cg = lerpf(cg, ink[1], kk); cb = lerpf(cb, ink[2], kk);
                a = std::max(a, kk);
                dp[x].alpha = to8(a); dp[x].red = to8(cr); dp[x].green = to8(cg); dp[x].blue = to8(cb);
                continue;
            }
            float ws = 0.0f;
            if (washAmt > 0.0f) {
                const float dx = ((float)x - mx0) * invR, dy = ((float)y - my0) * invR;
                ws = washAmt * (1.0f - smoothstepf(0.25f, 1.0f, std::sqrt(dx * dx + dy * dy)));
            }
            r = lerpf(r, core[0], ws); g = lerpf(g, core[1], ws); b = lerpf(b, core[2], ws);
            r = lerpf(r, ink[0], k);   g = lerpf(g, ink[1], k);   b = lerpf(b, ink[2], k);
            r = lerpf(r, core[0], w);  g = lerpf(g, core[1], w);  b = lerpf(b, core[2], w);
            r = lerpf(r, ink[0], kk);  g = lerpf(g, ink[1], kk);  b = lerpf(b, ink[2], kk);
            const float cov = std::max(std::max(k, w), std::max(kk, ws));
            dp[x].alpha = to8(std::max(sa, cov));
            dp[x].red = to8(r); dp[x].green = to8(g); dp[x].blue = to8(b);
        }
    }
    if (live) {
        st.inkCover = (float)(sumK / ((double)W * H));
        st.whiteCover = (float)(sumW / ((double)W * H));
    }
    return st;
}

} // namespace clash
} // namespace ztfx
