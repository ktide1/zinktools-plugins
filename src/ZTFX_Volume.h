/*
 * ZTFX_Volume.h — camera-space raymarching for the ZT volumetric family.
 *
 * WHAT MAKES THESE DIFFERENT FROM THE REST OF THE SUITE
 * Almost every 3D effect here is a BILLBOARD: geometry is placed in space,
 * projected to a point, and drawn as a flat sprite. That is the right call for
 * debris and sprites, and it survives AE's 8-bpc path. But it means you cannot
 * fly INTO the thing, and orbiting it reveals it as a card.
 *
 * The plugins on this header instead shoot a ray per pixel from the comp
 * camera and integrate density along it. The camera can dolly through a cloud
 * bank, orbit a fireball and see its far side, or push through a light beam
 * and watch the scatter wrap. Nothing about that is fakeable with a sprite.
 *
 * THE COST IS REAL AND YOU SHOULD RESPECT IT. Every pixel walks the volume, so
 * the bill is steps x pixels, and a lighting march multiplies it again. Every
 * plugin here exposes Steps and Light Steps and defaults them low enough to
 * scrub. Do not raise the defaults to make a preview look better; add a
 * Quality popup instead.
 *
 * CONVENTIONS
 *   - World space is comp space: x right, y DOWN, z into the screen.
 *   - Ray directions are normalised.
 *   - Density is 0..1 before Density scales it; extinction is exp(-sigma * dt).
 *   - Everything is closed-form in world position and time, so scrubbing
 *     backwards and farm rendering give identical frames (no state, ever).
 */

#ifndef ZTFX_VOLUME_H
#define ZTFX_VOLUME_H

#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"

#include <cmath>

namespace ztfx {

struct VRay {
    float ox = 0, oy = 0, oz = 0;
    float dx = 0, dy = 0, dz = 1;
};

/*
 * The ray through a screen pixel, in world space.
 *
 * This is the exact inverse of CamAE::project. project() takes a world offset
 * onto the camera axes and divides by the forward component; here we rebuild
 * that direction from the screen offset and the image distance. Getting it
 * wrong is invisible on a static camera and catastrophic the moment one moves,
 * which is why it lives in one place.
 */
inline VRay vRayFor(const CamAE& c, float sx, float sy) {
    const float u = (sx - c.cx) / std::max(1.0f, c.dist);
    const float v = (sy - c.cy) / std::max(1.0f, c.dist);
    VRay r;
    r.ox = c.px; r.oy = c.py; r.oz = c.pz;
    // camera axes are stored as world vectors, so the direction is just a
    // combination of them
    float dx = u * c.xx + v * c.yx + c.zx;
    float dy = u * c.xy + v * c.yy + c.zy;
    float dz = u * c.xz + v * c.yz + c.zz;
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float inv = (len > 1e-6f) ? 1.0f / len : 1.0f;
    r.dx = dx * inv; r.dy = dy * inv; r.dz = dz * inv;
    return r;
}

// Fallback when the comp has no camera: a straight-ahead lens looking down +z.
inline CamAE vDefaultCam(int w, int h, float focal) {
    CamAE c;
    c.hasCamera = false;
    c.cx = w * 0.5f; c.cy = h * 0.5f;
    c.dist = std::max(50.0f, focal);
    c.px = w * 0.5f; c.py = h * 0.5f; c.pz = -c.dist;
    c.xx = 1; c.xy = 0; c.xz = 0;
    c.yx = 0; c.yy = 1; c.yz = 0;
    c.zx = 0; c.zy = 0; c.zz = 1;
    return c;
}

// --------------------------------------------------------- intersection ----

// Slab test against an axis-aligned box. Returns the entry/exit distances.
inline bool vBoxHit(const VRay& r, float minX, float minY, float minZ,
                    float maxX, float maxY, float maxZ, float& t0, float& t1) {
    float tmin = -1e30f, tmax = 1e30f;
    const float o[3] = { r.ox, r.oy, r.oz };
    const float d[3] = { r.dx, r.dy, r.dz };
    const float lo[3] = { minX, minY, minZ };
    const float hi[3] = { maxX, maxY, maxZ };
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-8f) {
            if (o[i] < lo[i] || o[i] > hi[i]) return false;   // parallel, outside
            continue;
        }
        const float inv = 1.0f / d[i];
        float a = (lo[i] - o[i]) * inv;
        float b = (hi[i] - o[i]) * inv;
        if (a > b) { const float s = a; a = b; b = s; }
        if (a > tmin) tmin = a;
        if (b < tmax) tmax = b;
        if (tmin > tmax) return false;
    }
    t0 = std::max(tmin, 0.0f);
    t1 = tmax;
    return t1 > t0;
}

inline bool vSphereHit(const VRay& r, float cx, float cy, float cz, float rad,
                       float& t0, float& t1) {
    const float ex = r.ox - cx, ey = r.oy - cy, ez = r.oz - cz;
    const float b = ex * r.dx + ey * r.dy + ez * r.dz;
    const float c = ex * ex + ey * ey + ez * ez - rad * rad;
    const float disc = b * b - c;
    if (disc <= 0.0f) return false;
    const float s = std::sqrt(disc);
    t0 = std::max(-b - s, 0.0f);
    t1 = -b + s;
    return t1 > t0;
}

// Infinite horizontal slab, for cloud decks and ground fog.
inline bool vSlabHit(const VRay& r, float yTop, float yBot, float& t0, float& t1) {
    if (std::fabs(r.dy) < 1e-8f) {
        if (r.oy < std::min(yTop, yBot) || r.oy > std::max(yTop, yBot)) return false;
        t0 = 0.0f; t1 = 1e7f;
        return true;
    }
    float a = (yTop - r.oy) / r.dy;
    float b = (yBot - r.oy) / r.dy;
    if (a > b) { const float s = a; a = b; b = s; }
    t0 = std::max(a, 0.0f);
    t1 = b;
    return t1 > t0;
}

// ---------------------------------------------------------------- noise ----

inline float vHash3(int x, int y, int z, uint32_t seed) {
    uint32_t h = (uint32_t)(x * 374761393) ^ (uint32_t)(y * 668265263)
               ^ (uint32_t)(z * 2147483647) ^ (seed * 2654435761u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}

// Trilinear value noise. Cheap enough to afford several octaves inside a
// per-pixel march, which gradient noise is not at these step counts.
inline float vNoise3(float x, float y, float z, uint32_t seed) {
    const int ix = (int)std::floor(x), iy = (int)std::floor(y), iz = (int)std::floor(z);
    const float fx = x - ix, fy = y - iy, fz = z - iz;
    const float ux = fx * fx * (3.0f - 2.0f * fx);
    const float uy = fy * fy * (3.0f - 2.0f * fy);
    const float uz = fz * fz * (3.0f - 2.0f * fz);
    const float c000 = vHash3(ix,     iy,     iz,     seed);
    const float c100 = vHash3(ix + 1, iy,     iz,     seed);
    const float c010 = vHash3(ix,     iy + 1, iz,     seed);
    const float c110 = vHash3(ix + 1, iy + 1, iz,     seed);
    const float c001 = vHash3(ix,     iy,     iz + 1, seed);
    const float c101 = vHash3(ix + 1, iy,     iz + 1, seed);
    const float c011 = vHash3(ix,     iy + 1, iz + 1, seed);
    const float c111 = vHash3(ix + 1, iy + 1, iz + 1, seed);
    const float x00 = lerpf(c000, c100, ux), x10 = lerpf(c010, c110, ux);
    const float x01 = lerpf(c001, c101, ux), x11 = lerpf(c011, c111, ux);
    return lerpf(lerpf(x00, x10, uy), lerpf(x01, x11, uy), uz);
}

inline float vFbm3(float x, float y, float z, int oct, uint32_t seed,
                   float lac = 2.02f, float gain = 0.5f) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < oct; ++i) {
        sum += amp * vNoise3(x, y, z, seed + (uint32_t)i * 131u);
        norm += amp;
        x *= lac; y *= lac; z *= lac;
        amp *= gain;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

// Ridged variant — the crease lands on the zero crossing, which is what makes
// cloud edges and terrain ridges read as sharp rather than as blobs.
inline float vRidge3(float x, float y, float z, int oct, uint32_t seed) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < oct; ++i) {
        const float n = 1.0f - std::fabs(vNoise3(x, y, z, seed + (uint32_t)i * 977u) * 2.0f - 1.0f);
        sum += amp * n * n;
        norm += amp;
        x *= 2.03f; y *= 2.03f; z *= 2.03f;
        amp *= 0.5f;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

// ------------------------------------------------------------- lighting ----

/*
 * Henyey-Greenstein phase function.
 *
 * This is the single cheapest thing that makes a volume look photographed
 * rather than painted: it is why a cloud goes brilliant when you look toward
 * the sun through it and flat grey when the sun is behind you. g > 0 is
 * forward scattering (water droplets, smoke); g near 0 is isotropic.
 */
inline float vPhaseHG(float cosT, float g) {
    g = clampf(g, -0.95f, 0.95f);
    const float g2 = g * g;
    const float d = 1.0f + g2 - 2.0f * g * cosT;
    return (1.0f - g2) / (4.0f * kPI * std::max(1e-4f, d * std::sqrt(std::max(1e-4f, d))));
}

// Beer-Lambert transmittance over one step.
inline float vBeer(float sigma, float dt) {
    return std::exp(-std::max(0.0f, sigma * dt));
}

/*
 * Beer's law alone renders powder-sugar edges: the thin rim of a cloud goes
 * bright before the body does, which is wrong. This is the standard
 * "powder" correction that darkens thin regions facing the light.
 */
inline float vPowder(float density) {
    return 1.0f - std::exp(-density * 2.0f);
}

// Per-pixel march jitter. Without it, a low step count bands into visible
// shells; with it the error becomes noise, which the eye forgives.
inline float vJitter(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)(x * 1973 + y * 9277) ^ (seed * 26699u);
    h = (h ^ (h >> 15)) * 2246822519u;
    h = (h ^ (h >> 13)) * 3266489917u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

} // namespace ztfx

#endif // ZTFX_VOLUME_H
