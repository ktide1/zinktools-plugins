/*
 * ZTFX_Cel.h — shared machinery for the "Zink Cel FX" family.
 *
 * The Cel FX plugins (Fire, Water, Lightning, Smoke, Aura) all work the same
 * way underneath, and it is NOT the way procedural FX are usually built:
 *
 *   1. build a SHAPE FIELD out of drawn primitives (tapered capsules, discs,
 *      ellipses) unioned with a smooth max. Field is 1 at the spine/core of a
 *      primitive, 0 on its silhouette, negative outside.
 *   2. perturb that field with noise reseeded on a DRAWING CLOCK — a quantized
 *      2s/3s hold index wrapped to a cycle length, so the boil is a redraw and
 *      the whole effect loops exactly.
 *   3. resolve the field to pixels with one shared cel pass: hard threshold,
 *      flat interior bands, hot core, ink rim taken as the shell of field
 *      between the threshold and threshold+inkWidth.
 *
 * Step 3 living in one place is why the five effects look like they were drawn
 * by the same hand. If you add a sixth, use celResolve() rather than rolling
 * your own shading, or it will not sit in the same comp as the others.
 */

#pragma once

#include "ZTFX_Common.h"

namespace ztfx {

// ------------------------------------------------------------- soft unions --
// Polynomial smooth max. k = 0 is a hard union (primitives stay separate),
// larger k melts neighbours into one inked mass.
inline float smaxK(float a, float b, float k) {
    if (k < 1e-4f) return std::max(a, b);
    const float hh = saturate(0.5f + 0.5f * (a - b) / k);
    return lerpf(b, a, hh) + k * hh * (1.0f - hh);
}

inline float sminK(float a, float b, float k) {
    if (k < 1e-4f) return std::min(a, b);
    const float hh = saturate(0.5f - 0.5f * (a - b) / k);
    return lerpf(a, b, hh) - k * hh * (1.0f - hh);
}

// ------------------------------------------------------------------ easing --
inline float easeOutQuad(float u) { const float m = 1.0f - u; return 1.0f - m * m; }
inline float easeInQuad(float u) { return u * u; }
// Fast attack, long settle — the shape of nearly every anime FX envelope.
inline float easeSnap(float u) { return 1.0f - std::pow(1.0f - saturate(u), 3.0f); }

// ------------------------------------------------------ distance primitives --
// Projection parameter of p onto segment ab, clamped to the segment.
inline float segT(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay;
    const float L2 = vx * vx + vy * vy;
    if (L2 < 1e-6f) return 0.0f;
    return saturate(((px - ax) * vx + (py - ay) * vy) / L2);
}

inline float sdSegment(float px, float py, float ax, float ay, float bx, float by) {
    const float t = segT(px, py, ax, ay, bx, by);
    const float qx = ax + (bx - ax) * t;
    const float qy = ay + (by - ay) * t;
    const float dx = px - qx, dy = py - qy;
    return std::sqrt(dx * dx + dy * dy);
}

// Tapered capsule. radius ra at a, rb at b. Returns 1 on the spine, 0 on the
// silhouette, negative outside — the field convention for this whole family.
inline float capsuleField(float px, float py, float ax, float ay,
                          float bx, float by, float ra, float rb) {
    const float t = segT(px, py, ax, ay, bx, by);
    const float qx = ax + (bx - ax) * t;
    const float qy = ay + (by - ay) * t;
    const float r = lerpf(ra, rb, t);
    if (r < 0.2f) return -1.0f;
    const float dx = px - qx, dy = py - qy;
    return 1.0f - std::sqrt(dx * dx + dy * dy) / r;
}

inline float discField(float px, float py, float cx, float cy, float r) {
    if (r < 0.2f) return -1.0f;
    const float dx = px - cx, dy = py - cy;
    return 1.0f - std::sqrt(dx * dx + dy * dy) / r;
}

// Rotated ellipse. rot in radians, rx along the rotated x axis.
inline float ellipseField(float px, float py, float cx, float cy,
                          float rx, float ry, float rot) {
    if (rx < 0.2f || ry < 0.2f) return -1.0f;
    const float c = std::cos(rot), s = std::sin(rot);
    const float dx = px - cx, dy = py - cy;
    const float u = (dx * c + dy * s) / rx;
    const float v = (-dx * s + dy * c) / ry;
    return 1.0f - std::sqrt(u * u + v * v);
}

// Teardrop pointing along +local-y (used for flame tips and droplets).
inline float teardropField(float px, float py, float cx, float cy,
                           float len, float wid, float rot) {
    if (len < 0.2f || wid < 0.2f) return -1.0f;
    const float c = std::cos(rot), s = std::sin(rot);
    const float dx = px - cx, dy = py - cy;
    const float ly = (dx * c + dy * s) / len;
    const float lx = (-dx * s + dy * c) / wid;
    const float k = saturate(0.5f + 0.5f * ly);
    const float wf = std::max(1.0f - 0.88f * k, 0.06f);
    const float q = lx / wf;
    return 1.0f - std::sqrt(q * q + ly * ly);
}

// ---------------------------------------------------------- drawing clock --
// Quantize time to a held drawing, then wrap that index to the cycle length so
// hold N and hold N+cycle are the SAME drawing. That is what makes these loop
// exactly rather than approximately.
struct CelClock {
    float tSec = 0.0f;
    float fps = 24.0f;
    int   hold = 0;        // wrapped drawing index
    int   holds = 1;       // holds per cycle
    float phase = 0.0f;    // 0..1 position in the cycle, stepped
    float phaseSmooth = 0.0f;   // 0..1 continuous, for things that must not step
    uint32_t seed = 0;     // reseeds every hold
};

inline CelClock celClock(const PF_InData* in_data, float shootOn,
                         float cycleFrames, uint32_t baseSeed) {
    CelClock c;
    c.tSec = in_data->time_scale
        ? (float)in_data->current_time / in_data->time_scale : 0.0f;
    c.fps = (in_data->time_step > 0 && in_data->time_scale)
        ? (float)in_data->time_scale / (float)in_data->time_step : 24.0f;

    const float shoot = std::max(1.0f, shootOn);
    const float cyc = std::max(shoot, cycleFrames);
    const float frame = c.tSec * c.fps;

    const int drawIdx = (int)std::floor(frame / shoot);
    c.holds = std::max(1, (int)std::floor(cyc / shoot + 0.5f));
    c.hold = ((drawIdx % c.holds) + c.holds) % c.holds;
    c.phase = (float)c.hold / (float)c.holds;
    c.phaseSmooth = fractf(frame / cyc);
    c.seed = baseSeed + (uint32_t)c.hold * 977u;
    return c;
}

// ------------------------------------------------------------ cel shading --
struct CelShade {
    float thr = 0.40f;          // field cutoff = the silhouette
    float soft = 0.03f;         // edge softness; small = hard cel edge
    int   bands = 3;            // flat interior levels, <2 = smooth
    float core = 0.50f;         // hot white core amount
    float inkW = 0.08f;         // ink rim width, in field units
    float inkR = 0.05f, inkG = 0.03f, inkB = 0.07f;
    float inkOpacity = 1.0f;
    const RampStop* ramp = nullptr;
    int   rampN = 0;
    float dR = 0.10f, dG = 0.05f, dB = 0.20f;   // custom dark
    float hR = 1.00f, hG = 1.00f, hB = 0.95f;   // custom hot
    float lightBias = 0.0f;     // how much the light term shifts the bands
    float opacity = 1.0f;
};

// Resolve one field sample to premultiplied-ish straight color + alpha.
// lightTerm (0..1) lets volumetric effects (smoke) shade puffs by a light
// direction; pass 0.5 when there is no lighting model.
inline void celResolve(const CelShade& cs, float f, float lightTerm,
                       float& a, float& r, float& g, float& b) {
    a = smoothstepf(cs.thr - cs.soft, cs.thr + cs.soft, f) * cs.opacity;
    if (a <= 0.001f) { r = g = b = 0.0f; return; }

    // Depth into the mass: 0 at the silhouette, 1 at the core.
    float sv = saturate((f - cs.thr) / std::max(0.05f, 1.0f - cs.thr));
    if (cs.lightBias > 0.001f) {
        sv = saturate(lerpf(sv, sv * 0.55f + lightTerm * 0.75f, cs.lightBias));
    }
    if (cs.bands >= 2) sv = (std::floor(sv * cs.bands) + 0.5f) / (float)cs.bands;

    if (cs.ramp) {
        sampleRamp(cs.ramp, cs.rampN, sv, r, g, b);
    } else {
        r = lerpf(cs.dR, cs.hR, sv);
        g = lerpf(cs.dG, cs.hG, sv);
        b = lerpf(cs.dB, cs.hB, sv);
    }

    if (cs.core > 0.001f) {
        const float k = smoothstepf(0.70f, 1.0f, sv) * cs.core;
        r = lerpf(r, 1.0f, k); g = lerpf(g, 1.0f, k); b = lerpf(b, 1.0f, k);
    }

    if (cs.inkW > 0.001f && cs.inkOpacity > 0.001f) {
        // The rim is the shell of field between thr and thr+inkW, so it hugs
        // the boiled silhouette exactly with no second blur pass.
        const float innerA = smoothstepf(cs.thr + cs.inkW - cs.soft,
                                         cs.thr + cs.inkW + cs.soft, f);
        const float ink = (1.0f - innerA) * cs.inkOpacity;
        r = lerpf(r, cs.inkR, ink);
        g = lerpf(g, cs.inkG, ink);
        b = lerpf(b, cs.inkB, ink);
    }
}

// Composite popup codes shared by the whole family (1-based, AE popup order).
enum CelCompositeMode { CEL_ONLY = 1, CEL_OVER, CEL_SCREEN, CEL_ADD };

// Write one resolved sample into the output, honoring a composite popup.
inline void celComposite(int composite, const PF_Pixel* srcPx, PF_Pixel* dstPx,
                         float a, float r, float g, float b) {
    if (composite <= 1) {
        dstPx->alpha = to8(a);
        dstPx->red = to8(r); dstPx->green = to8(g); dstPx->blue = to8(b);
        return;
    }
    const float br = srcPx->red / 255.0f;
    const float bg = srcPx->green / 255.0f;
    const float bb = srcPx->blue / 255.0f;
    int mode = BLEND_NORMAL;
    if (composite == 3) mode = BLEND_SCREEN;
    else if (composite == 4) mode = BLEND_ADD;
    dstPx->red   = to8(lerpf(br, blendChannel(br, r, mode), a));
    dstPx->green = to8(lerpf(bg, blendChannel(bg, g, mode), a));
    dstPx->blue  = to8(lerpf(bb, blendChannel(bb, b, mode), a));
    dstPx->alpha = to8(std::max(srcPx->alpha / 255.0f, a));
}

// ------------------------------------------------------------ field extras --
// Accumulate a primitive into a field plane over its bounding box only. This
// is what keeps hundreds of primitives cheap: nothing iterates the full frame.
struct FieldBox {
    int x0, y0, x1, y1;
    bool valid;
};

inline FieldBox clipBox(float cx, float cy, float ext, int w, int h) {
    FieldBox b{};
    int x0 = (int)std::floor(cx - ext), x1 = (int)std::ceil(cx + ext);
    int y0 = (int)std::floor(cy - ext), y1 = (int)std::ceil(cy + ext);
    if (x1 < 0 || y1 < 0 || x0 >= w || y0 >= h) { b.valid = false; return b; }
    b.x0 = std::max(x0, 0); b.y0 = std::max(y0, 0);
    b.x1 = std::min(x1, w - 1); b.y1 = std::min(y1, h - 1);
    b.valid = true;
    return b;
}

// Concentric ring / torus. thick is the half-width of the band.
inline float ringField(float px, float py, float cx, float cy,
                       float radius, float thick) {
    if (thick < 0.2f) return -1.0f;
    const float dx = px - cx, dy = py - cy;
    const float d = std::sqrt(dx * dx + dy * dy);
    return 1.0f - std::fabs(d - radius) / thick;
}

// ---------------------------------------------------------------- splats --
// Each accumulates a primitive into a field plane over its bounding box only.
// This is what keeps hundreds of primitives cheap.
inline void splatCapsule(Plane& F, float ax, float ay, float bx, float by,
                         float ra, float rb, float fuseK) {
    const float cx = (ax + bx) * 0.5f, cy = (ay + by) * 0.5f;
    const float dx = bx - ax, dy = by - ay;
    const float halfLen = 0.5f * std::sqrt(dx * dx + dy * dy);
    const FieldBox bb = clipBox(cx, cy, halfLen + std::max(ra, rb) * 1.15f, F.w, F.h);
    if (!bb.valid) return;
    for (int y = bb.y0; y <= bb.y1; ++y) {
        float* frow = F.row(y);
        for (int x = bb.x0; x <= bb.x1; ++x) {
            const float v = capsuleField((float)x, (float)y, ax, ay, bx, by, ra, rb);
            if (v <= -0.35f) continue;
            frow[x] = smaxK(frow[x], v, fuseK);
        }
    }
}

inline void splatDisc(Plane& F, float cx, float cy, float r, float fuseK) {
    const FieldBox bb = clipBox(cx, cy, r * 1.2f, F.w, F.h);
    if (!bb.valid) return;
    for (int y = bb.y0; y <= bb.y1; ++y) {
        float* frow = F.row(y);
        for (int x = bb.x0; x <= bb.x1; ++x) {
            const float v = discField((float)x, (float)y, cx, cy, r);
            if (v <= -0.35f) continue;
            frow[x] = smaxK(frow[x], v, fuseK);
        }
    }
}

inline void splatEllipse(Plane& F, float cx, float cy, float rx, float ry,
                         float rot, float fuseK) {
    const FieldBox bb = clipBox(cx, cy, std::max(rx, ry) * 1.2f, F.w, F.h);
    if (!bb.valid) return;
    for (int y = bb.y0; y <= bb.y1; ++y) {
        float* frow = F.row(y);
        for (int x = bb.x0; x <= bb.x1; ++x) {
            const float v = ellipseField((float)x, (float)y, cx, cy, rx, ry, rot);
            if (v <= -0.35f) continue;
            frow[x] = smaxK(frow[x], v, fuseK);
        }
    }
}

inline void splatTeardrop(Plane& F, float cx, float cy, float len, float wid,
                          float rot, float fuseK) {
    const FieldBox bb = clipBox(cx, cy, std::max(len, wid) * 1.25f, F.w, F.h);
    if (!bb.valid) return;
    for (int y = bb.y0; y <= bb.y1; ++y) {
        float* frow = F.row(y);
        for (int x = bb.x0; x <= bb.x1; ++x) {
            const float v = teardropField((float)x, (float)y, cx, cy, len, wid, rot);
            if (v <= -0.35f) continue;
            frow[x] = smaxK(frow[x], v, fuseK);
        }
    }
}

inline void splatRing(Plane& F, float cx, float cy, float radius, float thick,
                      float fuseK) {
    const FieldBox bb = clipBox(cx, cy, radius + thick * 1.3f, F.w, F.h);
    if (!bb.valid) return;
    for (int y = bb.y0; y <= bb.y1; ++y) {
        float* frow = F.row(y);
        for (int x = bb.x0; x <= bb.x1; ++x) {
            const float v = ringField((float)x, (float)y, cx, cy, radius, thick);
            if (v <= -0.35f) continue;
            frow[x] = smaxK(frow[x], v, fuseK);
        }
    }
}

// Two-pass chamfer distance to the nearest pixel where mask > thresh.
// Used by anything that has to hug an existing silhouette (auras, rim FX).
inline void distanceOutside(const Plane& mask, Plane& dist, float thresh) {
    const float BIG = 1.0e9f;
    const float D1 = 1.0f, D2 = 1.41421356f;
    dist.init(mask.w, mask.h);
    const int w = mask.w, h = mask.h;

    for (int y = 0; y < h; ++y) {
        const float* m = mask.row(y);
        float* d = dist.row(y);
        for (int x = 0; x < w; ++x) d[x] = (m[x] > thresh) ? 0.0f : BIG;
    }
    for (int y = 0; y < h; ++y) {
        float* d = dist.row(y);
        const float* dp = (y > 0) ? dist.row(y - 1) : nullptr;
        for (int x = 0; x < w; ++x) {
            float v = d[x];
            if (x > 0)                 v = std::min(v, d[x - 1] + D1);
            if (dp) {
                v = std::min(v, dp[x] + D1);
                if (x > 0)             v = std::min(v, dp[x - 1] + D2);
                if (x < w - 1)         v = std::min(v, dp[x + 1] + D2);
            }
            d[x] = v;
        }
    }
    for (int y = h - 1; y >= 0; --y) {
        float* d = dist.row(y);
        const float* dn = (y < h - 1) ? dist.row(y + 1) : nullptr;
        for (int x = w - 1; x >= 0; --x) {
            float v = d[x];
            if (x < w - 1)             v = std::min(v, d[x + 1] + D1);
            if (dn) {
                v = std::min(v, dn[x] + D1);
                if (x < w - 1)         v = std::min(v, dn[x + 1] + D2);
                if (x > 0)             v = std::min(v, dn[x - 1] + D2);
            }
            d[x] = v;
        }
    }
}

// Topmost covered row per column, or -1. Lets effects emit from the actual
// drawn silhouette instead of from an abstract point.
inline void topEdge(const Img& src, int w, int h, float thresh,
                    std::vector<int>& out) {
    out.assign((size_t)w, -1);
    for (int y = 0; y < h; ++y) {
        const PF_Pixel* sp = src.row(y);
        for (int x = 0; x < w; ++x) {
            if (out[(size_t)x] < 0 && sp[x].alpha / 255.0f > thresh) out[(size_t)x] = y;
        }
    }
}

// Gradient of a field plane, for light shading and normals.
inline void planeGrad(const Plane& p, int x, int y, float& gx, float& gy) {
    const int xm = std::max(x - 1, 0), xp = std::min(x + 1, p.w - 1);
    const int ym = std::max(y - 1, 0), yp = std::min(y + 1, p.h - 1);
    gx = p.at(xp, y) - p.at(xm, y);
    gy = p.at(x, yp) - p.at(x, ym);
}

} // namespace ztfx
