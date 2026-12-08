/*
 * ZTFX_GameFX.h -- the shared engine for the Unity/Unreal game-VFX batch
 * (2026-08-15), built from two portfolio reels:
 *
 *   A:\Overlay\유니티 이펙트 포트폴리오.mp4                    (Hanah Kim, 74s)
 *   A:\Overlay\하우게임이펙트학원_..._Unity Game Effect_...mp4  (Kim Robin, 62s)
 *
 * Seven effects, one header, because they share the thing that actually makes
 * game VFX read as game VFX and that no amount of 2D compositing fakes:
 *
 * EVERYTHING LIVES ON A GROUND PLANE IN WORLD SPACE. A rune circle is not an
 * ellipse, it is a CIRCLE lying flat on the floor seen from a camera. A dome
 * shockwave is not a semicircle, it is a hemisphere. Author them in world
 * coordinates and project through the comp camera and the perspective comes out
 * right for free -- including the part everyone gets wrong, which is that the
 * far side of a ground ring is both HIGHER on screen and SMALLER than the near
 * side. Draw it as a squashed ellipse and it reads as a sticker.
 *
 * SEQUENCE. Each effect is driven by one Progress 0..1 and internally split
 * into the same four beats the reels use: ANTICIPATE (charge/telegraph),
 * STRIKE (the frame it lands), BLOOM (the big read), DISSIPATE (settle+fade).
 * gfxBeat() maps Progress onto those, so the timing is identical between
 * effects and Progress 1.0 always lands on FULLY GONE -- the completion bug
 * reported on ZT Shatter today is designed out here rather than patched later.
 */

#pragma once
#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"

namespace ztfx {
namespace gfx {

// ---------------------------------------------------------------- timing ----
//
// One Progress in, four normalised beats out. Every effect in the batch reads
// these instead of slicing Progress itself, so a Rune Circle and a Barrier Dome
// keyed to the same Progress hit their peak on the same frame.
struct Beat {
    float anticipate;   // 0..1 over the charge-up
    float strike;       // 0..1 over the hit frame itself (very short)
    float bloom;        // 0..1 over the main read
    float dissipate;    // 0..1 over the settle
    float alive;        // master envelope, 1 at the peak, 0 at both ends
    float vanish;       // 1 -> 0 across the tail; ALWAYS 0 at Progress 1
};

inline float gfxSpan(float p, float a, float b) {
    if (b <= a) return p >= b ? 1.0f : 0.0f;
    return saturate((p - a) / (b - a));
}

inline Beat gfxBeat(float progress, float chargeFrac) {
    const float p = saturate(progress);
    const float c = clampf(chargeFrac, 0.0f, 0.6f);
    Beat B;
    B.anticipate = gfxSpan(p, 0.0f, c);
    B.strike     = gfxSpan(p, c, c + 0.06f);
    B.bloom      = gfxSpan(p, c + 0.04f, 0.62f);
    B.dissipate  = gfxSpan(p, 0.62f, 1.0f);
    // rises fast on the strike, falls away over the dissipate
    B.alive = std::min(gfxSpan(p, c * 0.55f, c + 0.10f), 1.0f - B.dissipate);
    B.alive = saturate(B.alive);
    // PROGRESS 1.0 MUST BE EMPTY. Guaranteed here, not left to a slider.
    B.vanish = 1.0f - smoothstepf(0.86f, 1.0f, p);
    return B;
}

// ------------------------------------------------------------ world/plane ---
//
// The ground plane is y = groundY in world space, with the effect's origin at
// (ox, groundY, oz). CamAE's world is buffer pixels with z = 0 on the layer
// plane, so "on the floor, in front of the camera" is just a z offset.
struct Ground {
    CamAE cam;
    bool  use3D = false;
    float ox = 0, oy = 0, oz = 0;   // origin, world px (oy = height above plane)
    float tiltDeg = 62.0f;          // fallback tilt when there is no comp camera

    // Project a point given in EFFECT-LOCAL ground coords (right, up, forward)
    // to screen. Returns false behind the camera.
    bool place(float lx, float ly, float lz,
               float& sx, float& sy, float& scale) const {
        if (!use3D) {
            // No camera: a fixed oblique projection, so the effect still reads
            // as lying on a floor rather than pasted flat on the lens.
            const float t = tiltDeg * kPI / 180.0f;
            const float ct = std::cos(t), st = std::sin(t);
            sx = ox + lx;
            sy = oy - ly * st + lz * ct * 0.55f;
            scale = 1.0f;
            return true;
        }
        float depth;
        if (!cam.project(ox + lx, oy - ly, oz + lz, sx, sy, depth)) return false;
        scale = cam.scaleAt(depth);
        return true;
    }
};

// ------------------------------------------------------------- primitives ---

// Additive soft dot. Every effect here composites additively into RGB planes,
// which is what makes overlapping game VFX build to white at the core.
inline void gfxDot(Plane& R, Plane& G, Plane& B, Plane& A,
                   float x, float y, float rad,
                   float cr, float cg, float cb, float a) {
    if (a <= 0.0005f || rad <= 0.02f) return;
    const int W = R.w, H = R.h;
    const int ir = (int)(rad * 2.5f) + 1;
    const int ix = (int)x, iy = (int)y;
    const float inv = 1.0f / (2.0f * rad * rad);
    for (int oy = -ir; oy <= ir; ++oy) {
        const int yy = iy + oy;
        if (yy < 0 || yy >= H) continue;
        for (int ox2 = -ir; ox2 <= ir; ++ox2) {
            const int xx = ix + ox2;
            if (xx < 0 || xx >= W) continue;
            const float dx = x - xx, dy = y - yy;
            const float g = std::exp(-(dx * dx + dy * dy) * inv) * a;
            if (g <= 0.0008f) continue;
            const size_t k = (size_t)yy * W + xx;
            R.v[k] += cr * g; G.v[k] += cg * g; B.v[k] += cb * g;
            A.v[k] = std::min(1.0f, A.v[k] + g);
        }
    }
}

// Soft line segment, drawn as a chain of dots. Step is tied to the radius so a
// thin arc never beads into a dotted line (the splash-ray bug, again).
inline void gfxSeg(Plane& R, Plane& G, Plane& B, Plane& A,
                   float x0, float y0, float x1, float y1,
                   float rad, float cr, float cg, float cb, float a) {
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    const int steps = std::max(1, (int)(len / std::max(0.6f, rad * 0.55f)));
    for (int i = 0; i <= steps; ++i) {
        const float t = (float)i / steps;
        gfxDot(R, G, B, A, x0 + dx * t, y0 + dy * t, rad, cr, cg, cb, a);
    }
}

// A ring lying FLAT on the ground plane, projected through the camera. This is
// the primitive the whole batch is built on -- see the header comment for why
// it must not be an ellipse.
inline void gfxGroundRing(Plane& R, Plane& G, Plane& B, Plane& A,
                          const Ground& gp, float radius, float height,
                          float width, float cr, float cg, float cb, float a,
                          int segs, float spin, float arcFrac) {
    if (a <= 0.0005f || radius <= 0.01f) return;
    const int n = std::max(8, segs);
    const float sweep = 2.0f * kPI * clampf(arcFrac, 0.02f, 1.0f);
    float px = 0, py = 0, ps = 1.0f;
    bool have = false;
    for (int i = 0; i <= n; ++i) {
        const float th = spin + sweep * ((float)i / n);
        float sx, sy, sc;
        if (!gp.place(std::cos(th) * radius, height, std::sin(th) * radius, sx, sy, sc)) {
            have = false; continue;
        }
        if (have) gfxSeg(R, G, B, A, px, py, sx, sy,
                         std::max(0.35f, width * sc), cr, cg, cb, a);
        px = sx; py = sy; ps = sc; have = true;
    }
    (void)ps;
}

// A dome / hemisphere shell of latitude rings. `openFrac` grows the shell from
// a flat disc (0) to a full hemisphere (1), which is exactly how the blue
// barrier in reel B expands.
inline void gfxDome(Plane& R, Plane& G, Plane& B, Plane& A,
                    const Ground& gp, float radius, float openFrac,
                    float width, float cr, float cg, float cb, float a,
                    int rings, int segs, float spin) {
    const int nr = std::max(2, rings);
    const float open = clampf(openFrac, 0.0f, 1.0f);
    for (int r = 0; r < nr; ++r) {
        const float u = (float)r / (float)(nr - 1);       // 0 rim .. 1 apex
        const float lat = u * (kPI * 0.5f) * open;
        const float rr = radius * std::cos(lat);
        const float hh = radius * std::sin(lat);
        // the rim reads brightest, the apex thins out
        const float fall = (1.0f - u * 0.75f);
        gfxGroundRing(R, G, B, A, gp, rr, hh, width * fall,
                      cr, cg, cb, a * fall, segs, spin, 1.0f);
    }
}

// Deterministic per-element hash pair.
inline void gfxH2(uint32_t id, float& a, float& b) {
    a = hash1(id); b = hash1(id + 0x9E3779B9u);
}

} // namespace gfx
} // namespace ztfx
