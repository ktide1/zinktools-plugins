/*
 * ZTFX_Splat.h — shared soft-rasterisation kernels for particle/line effects.
 *
 * Capsule segments, DoF-aware discs, 4-point stars, and the screen-blend
 * bloom pass, drawing into premultiplied float Planes. Every kernel reaches
 * exactly zero at its bounding box (gotcha 16). Prefixed zs* so nothing
 * collides with the per-plugin detail namespaces.
 */

#ifndef ZTFX_SPLAT_H
#define ZTFX_SPLAT_H

#include <cmath>
#include <cstdint>
#include <algorithm>

namespace ztfx {

/*
 * NOTE ON alpha > 1: callers legitimately want to say "burn this in hard", and
 * several do (hot cores, contact flashes, long=bright sparks). If that value
 * reaches the blend un-clamped then cov > 1, so ia = 1 - cov goes NEGATIVE and
 * the over-blend starts SUBTRACTING the colour already in the plane. The
 * symptom is black gaps and cyan fringing along otherwise-warm strokes, which
 * looks like a geometry bug and is not one. Every kernel below saturates the
 * coverage before it composites. Do not remove these clamps.
 */
inline void zsSeg(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                  float x0, float y0, float x1, float y1, float rad,
                  float cr, float cg, float cb, float alpha) {
    if (alpha <= 0.003f || rad < 0.3f) return;
    alpha = saturate(alpha);
    const int xa = std::max(0, (int)std::floor(std::min(x0, x1) - rad - 1.0f));
    const int xb = std::min(w - 1, (int)std::ceil(std::max(x0, x1) + rad + 1.0f));
    const int ya = std::max(0, (int)std::floor(std::min(y0, y1) - rad - 1.0f));
    const int yb = std::min(h - 1, (int)std::ceil(std::max(y0, y1) + rad + 1.0f));
    if (xa > xb || ya > yb) return;
    const float sx = x1 - x0, sy = y1 - y0;
    const float sl2 = sx * sx + sy * sy + 1e-6f;
    const float ir2 = 1.0f / (rad * rad);
    for (int y = ya; y <= yb; ++y) {
        float* pr = &R.v[(size_t)y * w];
        float* pg = &G.v[(size_t)y * w];
        float* pb = &B.v[(size_t)y * w];
        float* pA = &A.v[(size_t)y * w];
        for (int x = xa; x <= xb; ++x) {
            const float qx = (float)x - x0, qy = (float)y - y0;
            const float t = clampf((qx * sx + qy * sy) / sl2, 0.0f, 1.0f);
            const float dx = qx - sx * t, dy = qy - sy * t;
            const float d2 = (dx * dx + dy * dy) * ir2;
            if (d2 >= 1.0f) continue;
            const float cov = smoothstepf(1.0f, 0.25f, d2) * alpha;
            if (cov <= 0.003f) continue;
            const float ia = 1.0f - cov;
            pr[x] = cr * cov + pr[x] * ia;
            pg[x] = cg * cov + pg[x] * ia;
            pb[x] = cb * cov + pb[x] * ia;
            pA[x] = cov + pA[x] * ia;
        }
    }
}

// hard = 0 -> big soft bokeh disc, hard = 1 -> tight bright point
inline void zsDisc(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                   float cx, float cy, float rad, float hard,
                   float cr, float cg, float cb, float alpha) {
    if (alpha <= 0.003f || rad < 0.3f) return;
    alpha = saturate(alpha);
    const int xa = std::max(0, (int)std::floor(cx - rad - 1.0f));
    const int xb = std::min(w - 1, (int)std::ceil(cx + rad + 1.0f));
    const int ya = std::max(0, (int)std::floor(cy - rad - 1.0f));
    const int yb = std::min(h - 1, (int)std::ceil(cy + rad + 1.0f));
    if (xa > xb || ya > yb) return;
    const float ir2 = 1.0f / (rad * rad);
    const float e0 = lerpf(0.10f, 0.55f, saturate(hard));
    for (int y = ya; y <= yb; ++y) {
        float* pr = &R.v[(size_t)y * w];
        float* pg = &G.v[(size_t)y * w];
        float* pb = &B.v[(size_t)y * w];
        float* pA = &A.v[(size_t)y * w];
        for (int x = xa; x <= xb; ++x) {
            const float dx = (float)x - cx, dy = (float)y - cy;
            const float d2 = (dx * dx + dy * dy) * ir2;
            if (d2 >= 1.0f) continue;
            const float cov = smoothstepf(1.0f, e0, d2) * alpha;
            if (cov <= 0.003f) continue;
            const float ia = 1.0f - cov;
            pr[x] = cr * cov + pr[x] * ia;
            pg[x] = cg * cov + pg[x] * ia;
            pb[x] = cb * cov + pb[x] * ia;
            pA[x] = cov + pA[x] * ia;
        }
    }
}

inline void zsStar(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                   float cx, float cy, float rad, float k,
                   float cr, float cg, float cb, float alpha) {
    if (alpha <= 0.003f || rad < 0.5f) return;
    alpha = saturate(alpha);
    const int xa = std::max(0, (int)std::floor(cx - rad - 1.0f));
    const int xb = std::min(w - 1, (int)std::ceil(cx + rad + 1.0f));
    const int ya = std::max(0, (int)std::floor(cy - rad - 1.0f));
    const int yb = std::min(h - 1, (int)std::ceil(cy + rad + 1.0f));
    if (xa > xb || ya > yb) return;
    const float ir = 1.0f / rad;
    for (int y = ya; y <= yb; ++y) {
        float* pr = &R.v[(size_t)y * w];
        float* pg = &G.v[(size_t)y * w];
        float* pb = &B.v[(size_t)y * w];
        float* pA = &A.v[(size_t)y * w];
        for (int x = xa; x <= xb; ++x) {
            const float dx = std::fabs(((float)x - cx) * ir);
            const float dy = std::fabs(((float)y - cy) * ir);
            if (dx >= 1.0f || dy >= 1.0f) continue;
            const float s = 1.0f - (std::pow(dx, k) + std::pow(dy, k));
            if (s <= 0.0f) continue;
            const float cov = s * s * alpha;
            if (cov <= 0.003f) continue;
            const float ia = 1.0f - cov;
            pr[x] = cr * cov + pr[x] * ia;
            pg[x] = cg * cov + pg[x] * ia;
            pb[x] = cb * cov + pb[x] * ia;
            pA[x] = cov + pA[x] * ia;
        }
    }
}

// screen-blend bloom over the accumulated planes; haloAlpha scales how much
// alpha the halo itself contributes (matters for "Only" composite modes)
inline void zsBloom(Plane& accR, Plane& accG, Plane& accB, Plane& accA,
                    float radius, float amount, float haloAlpha = 0.5f) {
    if (amount <= 0.01f || radius < 0.5f) return;
    Plane gr = accR, gg = accG, gb = accB;
    blurPlane(gr, radius);
    blurPlane(gg, radius);
    blurPlane(gb, radius);
    const float amt = saturate(amount) * 1.1f;
    for (size_t k = 0; k < accR.v.size(); ++k) {
        accR.v[k] = 1.0f - (1.0f - accR.v[k]) * (1.0f - saturate(gr.v[k] * amt));
        accG.v[k] = 1.0f - (1.0f - accG.v[k]) * (1.0f - saturate(gg.v[k] * amt));
        accB.v[k] = 1.0f - (1.0f - accB.v[k]) * (1.0f - saturate(gb.v[k] * amt));
        const float halo = saturate((gr.v[k] + gg.v[k] + gb.v[k]) * 0.3333f * amt);
        accA.v[k] = 1.0f - (1.0f - accA.v[k]) * (1.0f - halo * haloAlpha);
    }
}

// curl of 2-octave value noise — the UE/Houdini "curl noise force"
inline void zsCurl(float x, float y, uint32_t seed, float& cx, float& cy) {
    const float e = 0.75f;
    const float n1 = fbm2(x, y + e, seed), n2 = fbm2(x, y - e, seed);
    const float n3 = fbm2(x + e, y, seed), n4 = fbm2(x - e, y, seed);
    cx = (n1 - n2) / (2.0f * e);
    cy = -(n3 - n4) / (2.0f * e);
}

} // namespace ztfx

#endif // ZTFX_SPLAT_H
