#ifndef ZTFX_SPELLSEAL_H
#define ZTFX_SPELLSEAL_H
/*
 * ZTFX_SpellSeal.h - an ornate magic circle standing anywhere in 3D space.
 *
 * WHY NOT ZT RUNE CIRCLE V2
 *
 * That one draws counter-rotating discs lying FLAT on the comp floor, and it
 * is good at exactly that. In the reference the seals are almost never flat:
 * they hang upright in front of the caster, they tilt, they face the camera
 * at an angle, and a spiral of chain erupts through one of them. A circle
 * that can only lie on the ground cannot be any of those.
 *
 * So the seal here is a disc with a full orientation - yaw, pitch, roll - at
 * a world position, and the render is a RAY-PLANE INTERSECTION: for each
 * pixel, hit the seal's plane, convert to disc-local polar coordinates, and
 * evaluate the pattern there. Two things fall out of that for free:
 *
 *   - perspective is exact, including the ellipse the circle becomes when
 *     tilted, because nothing is ever drawn in screen space;
 *   - line weight is specified in WORLD units, so the far side of a tilted
 *     seal thins correctly instead of staying a constant pixel width, which
 *     is the tell that gives away a 2D circle pretending to be tilted.
 *
 * THE PATTERN IS LAYERED, NOT DRAWN
 *
 * A convincing seal is a stack of simple rules: nested rings, a band of
 * glyph ticks, a star polygon {p/q} drawn as chords, radial spokes, and small
 * circles pinned to the star's vertices. Each layer spins at its own rate,
 * and counter-rotation between them is most of what makes it read as
 * machinery rather than as a doodle.
 */

#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"

namespace ztfx {
namespace seal {

struct SealParams {
    // placement, world px, relative to the layer centre
    float posX = 0, posY = 0, posZ = 0;
    float yawDeg = 0, pitchDeg = 0, rollDeg = 0;
    float radius = 300.0f;

    // construction
    int   rings = 4;          // nested circles
    int   points = 7;         // star polygon vertices
    int   step = 3;           // {p/q} skip - 2 is a pentagram-ish, 3 sharper
    int   spokes = 12;        // radial ticks
    int   glyphs = 24;        // marks around the glyph band
    float lineW = 3.0f;       // world px
    float glyphBand = 0.16f;  // band width as a fraction of the radius

    // motion
    float spin = 12.0f;       // deg/sec, outer ring
    float counter = -0.6f;    // inner layers' spin relative to the outer
    float t = 0.0f;

    // draw-on
    float charge = 1.0f;      // 0..1, how much of the seal has been inscribed

    float softPx = 1.4f;      // edge softness in world px
    uint32_t seed = 5u;
};

// distance to a circle of radius r, in world units
inline float sdRing(float rad, float r) { return std::fabs(rad - r); }

/*
 * Distance to the star polygon {points/step}, as the minimum distance to any
 * of its chords. Drawn as real line segments rather than as a polar function
 * so the corners stay sharp - a polar approximation rounds every vertex and
 * the seal stops looking engraved.
 */
inline float sdStar(float lx, float ly, int points, int step, float r, float rot) {
    if (points < 3) return 1e9f;
    step = std::max(1, std::min(step, points / 2));
    float best = 1e9f;
    for (int i = 0; i < points; ++i) {
        const float a0 = rot + (float)i * 6.28318531f / (float)points;
        const float a1 = rot + (float)((i + step) % points) * 6.28318531f / (float)points;
        const float x0 = std::cos(a0) * r, y0 = std::sin(a0) * r;
        const float x1 = std::cos(a1) * r, y1 = std::sin(a1) * r;
        const float ex = x1 - x0, ey = y1 - y0;
        const float px = lx - x0, py = ly - y0;
        const float len2 = ex * ex + ey * ey;
        float tt = len2 > 1e-6f ? ((px * ex + py * ey) / len2) : 0.0f;
        tt = clampf(tt, 0.0f, 1.0f);
        const float dx = px - ex * tt, dy = py - ey * tt;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d < best) best = d;
    }
    return best;
}

/*
 * The seal's intensity at a point on its own plane. lx/ly are world px from
 * the seal's centre, so everything below is in world units and perspective
 * has already been dealt with by the caller.
 */
inline float sealAt(float lx, float ly, const SealParams& P) {
    const float rad = std::sqrt(lx * lx + ly * ly);
    if (rad > P.radius * 1.12f) return 0.0f;

    const float ang = std::atan2(ly, lx);
    const float spinOuter = P.spin * P.t * 0.0174532925f;
    const float spinInner = spinOuter * P.counter;
    const float soft = std::max(0.3f, P.softPx);
    const float hw = std::max(0.4f, P.lineW * 0.5f);

    // draw-on: the seal inscribes itself anticlockwise from the top
    float gate = 1.0f;
    if (P.charge < 0.999f) {
        float a01 = (ang + 1.5707963f) / 6.28318531f;
        a01 -= std::floor(a01);
        gate = smoothstepf(P.charge, P.charge - 0.06f, a01);
        if (gate <= 0.002f) return 0.0f;
    }

    float ink = 0.0f;
    auto stroke = [&](float d, float weight) {
        const float v = 1.0f - smoothstepf(hw * weight, hw * weight + soft, d);
        if (v > ink) ink = v;
    };

    // ---- nested rings ----------------------------------------------------
    for (int i = 0; i < P.rings; ++i) {
        const float f = (float)(i + 1) / (float)std::max(1, P.rings);
        const float r = P.radius * (0.34f + 0.66f * f);
        // the outermost pair is drawn heavier, the way an engraved seal is
        const float wgt = (i >= P.rings - 2) ? 1.35f : 0.85f;
        stroke(sdRing(rad, r), wgt);
    }

    // ---- glyph band: ticks between two radii ------------------------------
    if (P.glyphs > 0) {
        const float rOut = P.radius * 0.92f;
        const float rIn = rOut - P.radius * P.glyphBand;
        if (rad > rIn && rad < rOut) {
            const float aa = ang - spinOuter;
            const float k = 6.28318531f / (float)P.glyphs;
            float ph = aa / k;
            ph -= std::floor(ph);
            // each slot carries a short bar of a pseudo-random length, which
            // reads as writing without pretending to be a real alphabet
            const int slot = (int)std::floor(aa / k);
            const float h = hash1((uint32_t)(slot * 2654435761u) ^ P.seed);
            const float barW = 0.16f + 0.30f * h;
            const float dAng = std::fabs(ph - 0.5f) - barW * 0.5f;
            const float dArc = dAng * k * rad;
            const float rMid = (rIn + rOut) * 0.5f;
            const float halfH = (rOut - rIn) * (0.28f + 0.42f * h);
            const float dR = std::fabs(rad - rMid) - halfH;
            stroke(std::max(dArc, dR), 0.8f);
        }
    }

    // ---- star polygon -----------------------------------------------------
    if (P.points >= 3) {
        const float c = std::cos(-spinInner), s = std::sin(-spinInner);
        const float rx = lx * c - ly * s, ry = lx * s + ly * c;
        const float rStar = P.radius * 0.72f;
        stroke(sdStar(rx, ry, P.points, P.step, rStar, 0.0f), 0.9f);

        // small circles pinned to the star's vertices
        for (int i = 0; i < P.points; ++i) {
            const float a = (float)i * 6.28318531f / (float)P.points;
            const float vx = std::cos(a) * rStar, vy = std::sin(a) * rStar;
            const float d = std::sqrt((rx - vx) * (rx - vx) + (ry - vy) * (ry - vy));
            stroke(sdRing(d, P.radius * 0.055f), 0.7f);
        }
    }

    // ---- radial spokes ----------------------------------------------------
    if (P.spokes > 0 && rad > P.radius * 0.34f && rad < P.radius * 0.72f) {
        const float k = 6.28318531f / (float)P.spokes;
        const float aa = ang - spinInner;
        float ph = aa / k;
        ph -= std::floor(ph);
        const float dArc = std::fabs(ph - 0.5f) * k * rad - hw;
        stroke(dArc, 0.6f);
    }

    return saturate(ink) * gate;
}

/*
 * Build the seal's world basis from its rotation. Roll then pitch then yaw,
 * matching the scene-object convention so a seal and a floor agree.
 */
inline void sealBasis(const SealParams& P, float ux[3], float vy[3], float nz[3]) {
    const float cy = std::cos(P.yawDeg * 0.0174532925f), sy = std::sin(P.yawDeg * 0.0174532925f);
    const float cp = std::cos(P.pitchDeg * 0.0174532925f), sp = std::sin(P.pitchDeg * 0.0174532925f);
    const float cr = std::cos(P.rollDeg * 0.0174532925f), sr = std::sin(P.rollDeg * 0.0174532925f);
    // start with the disc in the XY plane facing -Z (toward the camera)
    float bx[3] = { cr, sr, 0 };
    float by[3] = { -sr, cr, 0 };
    float bz[3] = { 0, 0, 1 };
    auto rotX = [&](float* v) {
        const float y = v[1] * cp - v[2] * sp, z = v[1] * sp + v[2] * cp;
        v[1] = y; v[2] = z;
    };
    auto rotY = [&](float* v) {
        const float x = v[0] * cy + v[2] * sy, z = -v[0] * sy + v[2] * cy;
        v[0] = x; v[2] = z;
    };
    rotX(bx); rotX(by); rotX(bz);
    rotY(bx); rotY(by); rotY(bz);
    for (int i = 0; i < 3; ++i) { ux[i] = bx[i]; vy[i] = by[i]; nz[i] = bz[i]; }
}

} // namespace seal
} // namespace ztfx

#endif // ZTFX_SPELLSEAL_H
