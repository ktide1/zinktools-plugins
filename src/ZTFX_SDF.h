/*
 * ZTFX_SDF.h — signed distance fields, and the shape morph they make possible.
 *
 * WHY A DISTANCE FIELD AND NOT A CROSS-DISSOLVE
 * Dissolving shape A into shape B fades one out while the other fades in. For
 * two frames in the middle you see both, ghosted, and at no point does the
 * picture contain a shape — it contains two half-shapes. That is why a logo
 * "morph" done with opacity always looks cheap.
 *
 * Interpolating the DISTANCE FIELDS instead gives a real intermediate shape.
 * At t = 0.5 the boundary is the set of points equidistant from A's boundary
 * and B's, which is a closed, single, solid silhouette — it can bulge, pinch,
 * split into two blobs and merge again, all of which is what an artist means
 * by "morph". It costs one exact distance transform per shape and a lerp.
 *
 * THE TRANSFORM IS EXACT, NOT APPROXIMATE
 * Felzenszwalb & Huttenlocher's algorithm: the 2D squared Euclidean transform
 * separates into two 1D passes, each of which is the lower envelope of a set of
 * parabolas, computed in linear time. The usual alternative — chamfer masks —
 * is 2-4% off in the diagonals, and on a morph that error reads as the shape
 * wobbling as it turns, which is impossible to debug from the picture.
 *
 * ALIGNMENT MATTERS MORE THAN THE BLEND
 * Two logos are rarely the same size or in the same place. Blending their raw
 * fields makes the shape lurch across the frame before it starts changing. So
 * the moments of each shape — area, centroid, principal axis — give a
 * similarity transform that puts B on top of A first; the morph then happens
 * in shape space and the MOVE happens separately, as a move. That separation
 * is the difference between "it morphed" and "it slid and flickered".
 */

#ifndef ZTFX_SDF_H
#define ZTFX_SDF_H

#include "ZTFX_Common.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ztfx {

// ------------------------------------------------------ distance transform ----
namespace detail {

/*
 * Exact 1D squared distance transform of a sampled function (Felzenszwalb).
 *
 * `f` is the input row, `d` the output, `v`/`z` scratch of length n and n+1.
 * The loop maintains the lower envelope of the parabolas rooted at each
 * sample; `z` holds the intersections between consecutive envelope pieces.
 */
inline void edt1d(const float* f, int n, float* d, int* v, float* z) {
    const float kInf = 1e20f;
    int k = 0;
    v[0] = 0;
    z[0] = -kInf;
    z[1] =  kInf;
    for (int q = 1; q < n; ++q) {
        float s = ((f[q] + (float)q * q) - (f[v[k]] + (float)v[k] * v[k]))
                / (2.0f * (float)q - 2.0f * (float)v[k]);
        while (s <= z[k]) {
            --k;
            s = ((f[q] + (float)q * q) - (f[v[k]] + (float)v[k] * v[k]))
              / (2.0f * (float)q - 2.0f * (float)v[k]);
        }
        ++k;
        v[k] = q;
        z[k] = s;
        z[k + 1] = kInf;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < (float)q) ++k;
        const float dq = (float)q - (float)v[k];
        d[q] = dq * dq + f[v[k]];
    }
}

} // namespace detail

/*
 * Squared distance to the nearest pixel where `mask` is non-zero.
 * `mask` is modified in place into the result (as SQUARED distance).
 */
inline void edt2dSquared(Plane& mask) {
    const int w = mask.w, h = mask.h;
    if (w <= 0 || h <= 0) return;
    const float kInf = 1e20f;
    const int n = std::max(w, h);
    std::vector<float> f(n), d(n), z(n + 1);
    std::vector<int>   v(n);

    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y) f[y] = mask.at(x, y);
        detail::edt1d(f.data(), h, d.data(), v.data(), z.data());
        for (int y = 0; y < h; ++y) mask.at(x, y) = d[y];
    }
    for (int y = 0; y < h; ++y) {
        float* r = mask.row(y);
        for (int x = 0; x < w; ++x) f[x] = r[x];
        detail::edt1d(f.data(), w, d.data(), v.data(), z.data());
        for (int x = 0; x < w; ++x) r[x] = std::min(d[x], kInf);
    }
}

/*
 * Signed distance from a layer's alpha: NEGATIVE inside the shape, positive
 * outside, in pixels.
 *
 * Both directions are transformed and subtracted. Doing only the outside — the
 * shortcut people reach for — leaves the whole interior at zero, and a morph
 * driven by that field collapses every shape to its own outline.
 */
inline void sdfFromAlpha(const Img& src, int w, int h, float thresh, Plane& out) {
    out.init(w, h);
    if (w <= 0 || h <= 0) return;
    const float cut = clampf(thresh, 0.01f, 0.99f) * 255.0f;
    const float kInf = 1e20f;

    Plane inside, outside;
    inside.init(w, h);
    outside.init(w, h);
    for (int y = 0; y < h; ++y) {
        const PF_Pixel* sp = src.row(y);
        float* ri = inside.row(y);
        float* ro = outside.row(y);
        for (int x = 0; x < w; ++x) {
            const bool on = (x < src.w && y < src.h) && ((float)sp[x].alpha >= cut);
            ri[x] = on ? 0.0f : kInf;      // seeds = inside pixels
            ro[x] = on ? kInf : 0.0f;      // seeds = outside pixels
        }
    }
    edt2dSquared(inside);                  // distance TO the shape
    edt2dSquared(outside);                 // distance to the background

    for (int y = 0; y < h; ++y) {
        const PF_Pixel* sp = (y < src.h) ? src.row(y) : nullptr;
        const float* ri = inside.row(y);
        const float* ro = outside.row(y);
        float* d = out.row(y);
        for (int x = 0; x < w; ++x) {
            float dist = std::sqrt(std::max(0.0f, ri[x])) -
                         std::sqrt(std::max(0.0f, ro[x]));
            /*
             * SUB-PIXEL BOUNDARY. The transform above is seeded from a
             * THRESHOLDED mask, so its zero level set follows the pixel grid,
             * and the gradient of a grid-quantised field FACETS: each pixel's
             * nearest seed is a specific integer pixel, so the normal snaps
             * between a handful of directions instead of turning smoothly.
             *
             * That is invisible on a rectangle and glaring on a circle — an
             * extruded disc comes out with its side wall in stripes, because
             * the wall is shaded by that normal. Measured, not theorised: the
             * first render of ZT Iso Extrude had exactly that banding, and
             * refining the march to sub-pixel did not touch it, because the
             * march was never the problem.
             *
             * The fix is to put the boundary back where the ANTIALIASED alpha
             * says it is. Within a pixel of the edge, coverage c gives the
             * signed distance directly as (0.5 - c): a half-covered pixel is
             * exactly on the boundary, a fully covered one is half a pixel
             * inside. Blending that in over the first pixel keeps the far
             * field exact and makes the near field — the only part the
             * gradient is ever sampled in — smooth.
             */
            if (sp && x < src.w && std::fabs(dist) < 1.5f) {
                const float cov = sp[x].alpha / 255.0f;
                const float sub = 0.5f - cov;
                const float wgt = 1.0f - saturate(std::fabs(dist) / 1.5f);
                dist = lerpf(dist, sub, wgt);
            }
            d[x] = dist;
        }
    }
}

// Bilinear sample of a field, clamped at the edges.
inline float sdfSample(const Plane& p, float x, float y) {
    if (p.w <= 0 || p.h <= 0) return 1e6f;
    x = clampf(x, 0.0f, (float)(p.w - 1));
    y = clampf(y, 0.0f, (float)(p.h - 1));
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float fx = x - x0, fy = y - y0;
    const float a = lerpf(p.at(x0, y0), p.at(x1, y0), fx);
    const float b = lerpf(p.at(x0, y1), p.at(x1, y1), fx);
    return lerpf(a, b, fy);
}

/*
 * Central-difference gradient — the outward surface normal of the shape, which
 * is what shades an extruded side wall or offsets an outline.
 *
 * The stencil is 1.5px rather than 1px on purpose. A one-pixel difference on a
 * field that is itself sampled per pixel is dominated by the residual grid
 * structure; widening it a little averages that out at a cost of very slightly
 * rounder corners, which on a shaded wall is the better trade every time.
 */
inline void sdfGradient(const Plane& p, float x, float y, float& gx, float& gy) {
    const float e = 1.5f;
    gx = (sdfSample(p, x + e, y) - sdfSample(p, x - e, y)) / (2.0f * e);
    gy = (sdfSample(p, x, y + e) - sdfSample(p, x, y - e)) / (2.0f * e);
    const float l = std::sqrt(gx * gx + gy * gy);
    if (l > 1e-5f) { gx /= l; gy /= l; }
    else { gx = 0.0f; gy = 0.0f; }
}

// ------------------------------------------------------------- moments ----
struct ShapeMoments {
    float area = 0.0f;
    float cx = 0.0f, cy = 0.0f;
    float angle = 0.0f;               // principal axis, radians
    float radius = 1.0f;              // RMS radius — a scale that is robust
    bool  valid = false;
};

/*
 * Measure a shape from its alpha.
 *
 * `radius` is the RMS distance of the covered pixels from the centroid, not
 * the bounding box. A bbox is hostage to one stray antialiased pixel; the RMS
 * radius moves by a fraction of a percent for the same speck, so two logos
 * scale-match consistently even when one has a thin flourish sticking out.
 */
inline ShapeMoments shapeMoments(const Img& src, int w, int h, float thresh) {
    ShapeMoments m;
    const float cut = clampf(thresh, 0.01f, 0.99f) * 255.0f;
    double a = 0, sx = 0, sy = 0;
    for (int y = 0; y < h && y < src.h; ++y) {
        const PF_Pixel* sp = src.row(y);
        for (int x = 0; x < w && x < src.w; ++x) {
            if ((float)sp[x].alpha < cut) continue;
            const double wgt = sp[x].alpha / 255.0;
            a += wgt; sx += wgt * (x + 0.5); sy += wgt * (y + 0.5);
        }
    }
    if (a < 1.0) return m;
    m.area = (float)a;
    m.cx = (float)(sx / a);
    m.cy = (float)(sy / a);

    double mxx = 0, myy = 0, mxy = 0, r2 = 0;
    for (int y = 0; y < h && y < src.h; ++y) {
        const PF_Pixel* sp = src.row(y);
        for (int x = 0; x < w && x < src.w; ++x) {
            if ((float)sp[x].alpha < cut) continue;
            const double wgt = sp[x].alpha / 255.0;
            const double dx = (x + 0.5) - m.cx, dy = (y + 0.5) - m.cy;
            mxx += wgt * dx * dx; myy += wgt * dy * dy; mxy += wgt * dx * dy;
            r2  += wgt * (dx * dx + dy * dy);
        }
    }
    mxx /= a; myy /= a; mxy /= a;
    m.angle  = 0.5f * (float)std::atan2(2.0 * mxy, mxx - myy);
    m.radius = (float)std::sqrt(std::max(1e-6, r2 / a));
    m.valid  = true;
    return m;
}

enum SdfAlign { SALIGN_NONE = 1, SALIGN_CENTER, SALIGN_CENTER_SCALE, SALIGN_FULL };

/*
 * Build the map that takes a point in A's space into B's space, so B can be
 * sampled as if it sat on top of A.
 *
 * SALIGN_FULL adds the rotation from the principal axes. It is the strongest
 * match and the one that can go wrong: a principal axis is only defined up to
 * 180 degrees, so a near-symmetric shape can flip and the morph spins half a
 * turn for no reason. The 180-degree ambiguity is resolved toward the smaller
 * rotation, which is right for every case except a deliberate half-turn.
 */
struct SdfMap {
    float ox = 0.0f, oy = 0.0f;      // where A's centroid maps to in B
    float scale = 1.0f;
    float rot = 0.0f;
    float acx = 0.0f, acy = 0.0f;    // A's centroid

    void apply(float x, float y, float& bx, float& by) const {
        const float dx = x - acx, dy = y - acy;
        const float c = std::cos(rot), s = std::sin(rot);
        bx = ox + (dx * c - dy * s) * scale;
        by = oy + (dx * s + dy * c) * scale;
    }
};

inline SdfMap sdfAlign(const ShapeMoments& A, const ShapeMoments& B, int kind) {
    SdfMap m;
    m.acx = A.cx; m.acy = A.cy;
    m.ox = A.cx;  m.oy = A.cy;
    if (!A.valid || !B.valid || kind == SALIGN_NONE) return m;

    m.ox = B.cx; m.oy = B.cy;
    if (kind == SALIGN_CENTER) return m;

    if (A.radius > 1e-4f) m.scale = B.radius / A.radius;
    if (kind == SALIGN_CENTER_SCALE) return m;

    float d = B.angle - A.angle;
    while (d >  kPI * 0.5f) d -= kPI;      // axis is mod pi, so fold to the
    while (d < -kPI * 0.5f) d += kPI;      // nearer of the two equivalents
    m.rot = d;
    return m;
}

// ---------------------------------------------------------------- morph ----
/*
 * The interpolated field at one output pixel.
 *
 * `split` is the creative control and the reason this is not just a lerp: it
 * adds a band-limited noise field whose amplitude peaks at t = 0.5 and is zero
 * at both ends. Because the noise perturbs a DISTANCE, the level set breaks
 * into separate blobs where the perturbation exceeds the local distance — so
 * the shape genuinely comes apart into droplets in the middle of the morph and
 * is guaranteed to reassemble exactly into B, because the amplitude is zero
 * there. A dissolve cannot do this at all, and a particle sim cannot promise
 * the reassembly.
 */
inline float sdfMorphAt(const Plane& fa, const Plane& fb, const SdfMap& map,
                        float ax, float ay, float t,
                        float split, float splitScale, uint32_t seed) {
    float bx, by;
    map.apply(ax, ay, bx, by);
    const float da = sdfSample(fa, ax, ay);
    // B's field was measured in B's own pixels; undo the scale so the two
    // distances are in the same units before they are blended
    const float invS = (std::fabs(map.scale) > 1e-4f) ? 1.0f / map.scale : 1.0f;
    const float db = sdfSample(fb, bx, by) * invS;

    float d = lerpf(da, db, t);
    if (split > 1e-3f) {
        const float amp = split * 4.0f * t * (1.0f - t);      // 0 at both ends
        const float s = std::max(4.0f, splitScale);
        d += (fbm2(ax / s, ay / s, seed) - 0.5f) * 2.0f * amp;
    }
    return d;
}

} // namespace ztfx

#endif // ZTFX_SDF_H
