/*
 * ZTFX_Geo3D.h — geometry primitives that live in the comp's 3D space.
 *
 * ZTFX_Field3D.h retrofits a comp camera onto an effect that was already
 * drawing 2D elements: it lifts each element to the world point that PROJECTS
 * where the element already was. That is the right tool for a particle field,
 * and the wrong one for anything with SHAPE, because a lifted billboard always
 * faces the lens — orbit it and it never turns.
 *
 * This header is for the other case: geometry that is genuinely three
 * dimensional and has to foreshorten. A swept ribbon seen edge-on must thin to
 * a line. A ring lying on the floor must read as an ellipse. A card tumbling
 * on its own axis must pass through zero width. None of that comes out of a
 * billboard, and all of it comes out of projecting real vertices.
 *
 * COORDINATES are ZTFX_CamAE's: buffer pixels, +y down, +z away from the
 * viewer, and a point at (u, v, 0) lands on pixel (u, v) under the neutral
 * camera. That last property is what keeps every effect built on this header an
 * exact no-op until a camera actually moves.
 *
 * PLACING AN ANCHOR. An artist parks a point on the picture and then reaches
 * for the Depth slider. They expect the thing to stay where they put it and
 * merely change its distance — not to slide toward the vanishing point. So
 * g3Anchor takes the SCREEN position as authoritative and solves for the world
 * point that projects there at the requested depth, exactly as f3dPlace does.
 * Depth then only changes parallax and scale, which is the part the artist
 * wanted. g3Anchor also returns the world-units-per-screen-pixel scale at that
 * depth, so a size typed in pixels stays that many pixels on screen at rest.
 *
 * EMISSIVE GEOMETRY IS NOT DEPTH SORTED. Every kernel here composites additively
 * (light adds; two overlapping trails are brighter, not one-in-front-of-other),
 * which makes draw order irrelevant and removes a whole class of sorting bugs.
 * Anything opaque — cards, shards — must sort its own elements back to front by
 * the depth g3Project hands back. That is the caller's job, deliberately: only
 * the caller knows what an "element" is.
 */

#ifndef ZTFX_GEO3D_H
#define ZTFX_GEO3D_H

#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"

namespace ztfx {

/* ---------------------------------------------------------------- vectors */

struct V3 {
    float x = 0, y = 0, z = 0;
    V3() {}
    V3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}
};

inline V3 operator+(const V3& a, const V3& b) { return V3(a.x+b.x, a.y+b.y, a.z+b.z); }
inline V3 operator-(const V3& a, const V3& b) { return V3(a.x-b.x, a.y-b.y, a.z-b.z); }
inline V3 operator*(const V3& a, float s)     { return V3(a.x*s, a.y*s, a.z*s); }
inline float g3Dot(const V3& a, const V3& b)  { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline V3 g3Cross(const V3& a, const V3& b) {
    return V3(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x);
}
inline float g3Len(const V3& a) { return std::sqrt(g3Dot(a, a)); }
inline V3 g3Norm(const V3& a) {
    const float l = g3Len(a);
    return l > 1e-6f ? V3(a.x/l, a.y/l, a.z/l) : V3(0, 0, 1);
}
inline V3 g3Lerp(const V3& a, const V3& b, float t) {
    return V3(lerpf(a.x,b.x,t), lerpf(a.y,b.y,t), lerpf(a.z,b.z,t));
}

// Rotate v around a unit axis by `ang` radians (Rodrigues).
inline V3 g3Rot(const V3& v, const V3& axis, float ang) {
    const float c = std::cos(ang), s = std::sin(ang);
    const V3 k = g3Norm(axis);
    return v * c + g3Cross(k, v) * s + k * (g3Dot(k, v) * (1.0f - c));
}

// Any unit vector perpendicular to n. Picking the axis n is LEAST aligned with
// keeps the cross product well conditioned; using a fixed up-vector degenerates
// to zero the moment the caller points straight up, which is exactly the pose
// a vertical beam or a ground ring is normally in.
inline V3 g3Perp(const V3& n) {
    const V3 u = g3Norm(n);
    const V3 a = (std::fabs(u.x) < std::fabs(u.y) && std::fabs(u.x) < std::fabs(u.z))
               ? V3(1, 0, 0)
               : (std::fabs(u.y) < std::fabs(u.z) ? V3(0, 1, 0) : V3(0, 0, 1));
    return g3Norm(g3Cross(u, a));
}

/* ------------------------------------------------------------ projection */

struct P3 {
    float x = 0, y = 0;      // screen, buffer pixels
    float depth = 1.0f;      // distance along the camera axis
    float scale = 1.0f;      // screen px per world unit at this depth
    bool  ok = false;        // false = behind the camera, do not draw
};

inline P3 g3Project(const CamAE& cam, const V3& w) {
    P3 p;
    p.ok = cam.project(w.x, w.y, w.z, p.x, p.y, p.depth);
    p.scale = p.ok ? cam.dist / std::max(1.0f, p.depth) : 1.0f;
    return p;
}

/*
 * The world point that projects to screen (px, py) at depth cam.dist + z, plus
 * the world-units-per-screen-pixel scale there. z is in buffer pixels; 0 is the
 * layer plane, positive is farther away.
 */
inline V3 g3Anchor(const CamAE& cam, float px, float py, float z,
                   float* worldPerPixel = nullptr) {
    const float D = std::max(1.0f, cam.dist + z);
    const float k = D / cam.dist;
    if (worldPerPixel) *worldPerPixel = k;
    return V3(cam.cx + (px - cam.cx) * k, cam.cy + (py - cam.cy) * k, D - cam.dist);
}

/*
 * Camera ray through a screen pixel, in world space. The inverse of
 * CamAE::project: a camera-space direction (u, v, 1) with u = (sx-cx)/dist maps
 * onto the camera basis rows.
 */
inline V3 g3Ray(const CamAE& cam, float sx, float sy) {
    const float u = (sx - cam.cx) / cam.dist;
    const float v = (sy - cam.cy) / cam.dist;
    return g3Norm(V3(u * cam.xx + v * cam.yx + cam.zx,
                     u * cam.xy + v * cam.yy + cam.zy,
                     u * cam.xz + v * cam.yz + cam.zz));
}

/*
 * Intersect the camera ray through (sx, sy) with the horizontal plane y = planeY.
 * Returns false when the ray runs parallel to the floor or hits it behind the
 * camera — both of which mean "this pixel is sky", not "this pixel is at
 * infinity". Callers that treat a failure as a hit get a mirrored floor above
 * the horizon, which is the classic ground-decal bug.
 */
inline bool g3FloorHit(const CamAE& cam, float sx, float sy, float planeY,
                       V3& hit, float& dist) {
    const V3 o(cam.px, cam.py, cam.pz);
    const V3 d = g3Ray(cam, sx, sy);
    if (std::fabs(d.y) < 1e-5f) return false;
    const float t = (planeY - o.y) / d.y;
    if (t <= 1.0f) return false;
    hit = o + d * t;
    dist = t;
    return true;
}

/* ------------------------------------------------------- additive kernels */

// Add premultiplied light into the accumulation planes, saturating alpha.
inline void g3AddPix(Plane& R, Plane& G, Plane& B, Plane& A, int w,
                     int x, int y, float r, float g, float b, float a) {
    const size_t i = (size_t)y * w + x;
    R.v[i] += r; G.v[i] += g; B.v[i] += b;
    A.v[i] = 1.0f - (1.0f - A.v[i]) * (1.0f - saturate(a));
}

/*
 * A soft line in 3D: project both ends, draw a screen-space capsule whose
 * radius follows the projected scale, so a segment running away from the lens
 * tapers on its own. Radius is given in SCREEN pixels at the near end, which is
 * what an artist means by "3 px wide".
 */
inline void g3Seg(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                  const CamAE& cam, const V3& a, const V3& b,
                  float radWorld, float cr, float cg, float cb, float alpha) {
    if (alpha <= 0.002f) return;
    const P3 pa = g3Project(cam, a), pb = g3Project(cam, b);
    if (!pa.ok || !pb.ok) return;
    const float ra = std::max(0.35f, radWorld * pa.scale);
    const float rb = std::max(0.35f, radWorld * pb.scale);
    const float rmax = std::max(ra, rb);
    const int xa = std::max(0, (int)std::floor(std::min(pa.x, pb.x) - rmax - 1.0f));
    const int xb = std::min(w - 1, (int)std::ceil(std::max(pa.x, pb.x) + rmax + 1.0f));
    const int ya = std::max(0, (int)std::floor(std::min(pa.y, pb.y) - rmax - 1.0f));
    const int yb = std::min(h - 1, (int)std::ceil(std::max(pa.y, pb.y) + rmax + 1.0f));
    if (xa > xb || ya > yb) return;
    const float sx = pb.x - pa.x, sy = pb.y - pa.y;
    const float sl2 = sx * sx + sy * sy + 1e-6f;
    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float qx = (float)x - pa.x, qy = (float)y - pa.y;
            const float t = clampf((qx * sx + qy * sy) / sl2, 0.0f, 1.0f);
            const float dx = qx - sx * t, dy = qy - sy * t;
            const float rr = lerpf(ra, rb, t);
            const float d2 = (dx * dx + dy * dy) / (rr * rr);
            if (d2 >= 1.0f) continue;
            const float cov = smoothstepf(1.0f, 0.0f, d2) * alpha;
            if (cov <= 0.002f) continue;
            g3AddPix(R, G, B, A, w, x, y, cr * cov, cg * cov, cb * cov, cov);
        }
    }
}

// Camera-facing soft dot at a world point. rad is in world units.
inline void g3Dot3D(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                    const CamAE& cam, const V3& p, float radWorld, float hard,
                    float cr, float cg, float cb, float alpha) {
    if (alpha <= 0.002f) return;
    const P3 s = g3Project(cam, p);
    if (!s.ok) return;
    const float rad = radWorld * s.scale;
    if (rad < 0.3f) return;
    const int xa = std::max(0, (int)std::floor(s.x - rad - 1.0f));
    const int xb = std::min(w - 1, (int)std::ceil(s.x + rad + 1.0f));
    const int ya = std::max(0, (int)std::floor(s.y - rad - 1.0f));
    const int yb = std::min(h - 1, (int)std::ceil(s.y + rad + 1.0f));
    if (xa > xb || ya > yb) return;
    const float ir2 = 1.0f / (rad * rad);
    const float e0 = lerpf(0.05f, 0.6f, saturate(hard));
    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float dx = (float)x - s.x, dy = (float)y - s.y;
            const float d2 = (dx * dx + dy * dy) * ir2;
            if (d2 >= 1.0f) continue;
            const float cov = smoothstepf(1.0f, e0, d2) * alpha;
            if (cov <= 0.002f) continue;
            g3AddPix(R, G, B, A, w, x, y, cr * cov, cg * cov, cb * cov, cov);
        }
    }
}

/*
 * A circle standing in 3D: centre c, radius r, lying in the plane spanned by
 * the unit vectors e0 and e1. Drawn as `segs` chords, so it comes out as a
 * correct ellipse from any angle for free — no ellipse maths, no special case
 * for edge-on. a0/a1 in radians cut an ARC out of it, which is what the broken
 * HUD rings are.
 */
inline void g3Arc(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                  const CamAE& cam, const V3& c, const V3& e0, const V3& e1,
                  float r, float a0, float a1, int segs, float radWorld,
                  float cr, float cg, float cb, float alpha) {
    if (segs < 2) segs = 2;
    V3 prev = c + e0 * (r * std::cos(a0)) + e1 * (r * std::sin(a0));
    for (int i = 1; i <= segs; ++i) {
        const float a = lerpf(a0, a1, (float)i / (float)segs);
        const V3 cur = c + e0 * (r * std::cos(a)) + e1 * (r * std::sin(a));
        g3Seg(R, G, B, A, w, h, cam, prev, cur, radWorld, cr, cg, cb, alpha);
        prev = cur;
    }
}

/* --------------------------------------------------------- quad shading */

struct G3Vert {
    P3    s;             // projected position
    float u = 0, v = 0;  // surface parameters handed to the shader
};

/*
 * Rasterise a projected triangle, calling shade(u, v, &r, &g, &b, &a) per pixel.
 *
 * The UVs are interpolated in SCREEN space, not perspective correct. For the
 * shapes here — ribbon segments a few pixels long, cards, shard facets — the
 * error is far below a pixel, and screen-space keeps this branch free in the
 * inner loop. If a caller ever needs a floor-to-horizon quad, subdivide it
 * rather than making this function smarter.
 */
template <typename Shader>
inline void g3Tri(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                  const G3Vert& v0, const G3Vert& v1, const G3Vert& v2,
                  Shader shade) {
    if (!v0.s.ok || !v1.s.ok || !v2.s.ok) return;
    const float x0 = v0.s.x, y0 = v0.s.y;
    const float x1 = v1.s.x, y1 = v1.s.y;
    const float x2 = v2.s.x, y2 = v2.s.y;
    const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (std::fabs(area) < 1e-4f) return;          // degenerate: edge-on, skip
    const float inv = 1.0f / area;

    int xa = (int)std::floor(std::min(x0, std::min(x1, x2)));
    int xb = (int)std::ceil (std::max(x0, std::max(x1, x2)));
    int ya = (int)std::floor(std::min(y0, std::min(y1, y2)));
    int yb = (int)std::ceil (std::max(y0, std::max(y1, y2)));
    xa = std::max(0, xa); xb = std::min(w - 1, xb);
    ya = std::max(0, ya); yb = std::min(h - 1, yb);
    if (xa > xb || ya > yb) return;

    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            float b1 = ((px - x0) * (y2 - y0) - (x2 - x0) * (py - y0)) * inv;
            float b2 = ((x1 - x0) * (py - y0) - (px - x0) * (y1 - y0)) * inv;
            float b0 = 1.0f - b1 - b2;
            // one-pixel bleed outward so adjacent triangles of a strip do not
            // leave a hairline seam where neither owns the pixel
            const float eps = -0.004f;
            if (b0 < eps || b1 < eps || b2 < eps) continue;
            b0 = saturate(b0); b1 = saturate(b1); b2 = saturate(b2);
            const float u = v0.u * b0 + v1.u * b1 + v2.u * b2;
            const float vv = v0.v * b0 + v1.v * b1 + v2.v * b2;
            float r = 0, g = 0, bb = 0, a = 0;
            shade(u, vv, r, g, bb, a);
            if (a <= 0.002f) continue;
            g3AddPix(R, G, B, A, w, x, y, r * a, g * a, bb * a, a);
        }
    }
}

// Quad p0-p1-p2-p3 (in order around the perimeter) with UVs (0,0) (1,0) (1,1) (0,1).
template <typename Shader>
inline void g3Quad(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                   const CamAE& cam, const V3& p0, const V3& p1,
                   const V3& p2, const V3& p3, Shader shade) {
    G3Vert a, b, c, d;
    a.s = g3Project(cam, p0); a.u = 0; a.v = 0;
    b.s = g3Project(cam, p1); b.u = 1; b.v = 0;
    c.s = g3Project(cam, p2); c.u = 1; c.v = 1;
    d.s = g3Project(cam, p3); d.u = 0; d.v = 1;
    g3Tri(R, G, B, A, w, h, a, b, c, shade);
    g3Tri(R, G, B, A, w, h, a, c, d, shade);
}

/*
 * Mean projected depth of a set of world points — the sort key for opaque
 * elements. Averaging the vertices rather than taking the nearest is what stops
 * a long card from flickering in front of a short one as they cross.
 */
inline float g3MeanDepth(const CamAE& cam, const V3* pts, int n) {
    float sum = 0; int used = 0;
    for (int i = 0; i < n; ++i) {
        const P3 p = g3Project(cam, pts[i]);
        if (p.ok) { sum += p.depth; ++used; }
    }
    return used ? sum / (float)used : 1e9f;
}

/*
 * How square-on a surface faces the lens: 1 looking straight at it, 0 edge-on.
 * Used for the specular snap on a tumbling shard and for fading a card as it
 * turns away — the two things that tell a viewer a flat object is really in 3D.
 */
inline float g3Facing(const CamAE& cam, const V3& centre, const V3& normal) {
    const V3 toEye = g3Norm(V3(cam.px - centre.x, cam.py - centre.y, cam.pz - centre.z));
    return std::fabs(g3Dot(toEye, g3Norm(normal)));
}

/* ------------------------------------------------------------ compositing */

// Screen-blend a blurred copy of the accumulation over itself.
inline void g3Bloom(Plane& R, Plane& G, Plane& B, Plane& A,
                    float radius, float amount) {
    if (amount <= 0.01f || radius < 0.5f) return;
    Plane gr = R, gg = G, gb = B;
    blurPlane(gr, radius); blurPlane(gg, radius); blurPlane(gb, radius);
    const float amt = saturate(amount) * 1.15f;
    for (size_t k = 0; k < R.v.size(); ++k) {
        R.v[k] = 1.0f - (1.0f - saturate(R.v[k])) * (1.0f - saturate(gr.v[k] * amt));
        G.v[k] = 1.0f - (1.0f - saturate(G.v[k])) * (1.0f - saturate(gg.v[k] * amt));
        B.v[k] = 1.0f - (1.0f - saturate(B.v[k])) * (1.0f - saturate(gb.v[k] * amt));
        const float halo = saturate((gr.v[k] + gg.v[k] + gb.v[k]) * 0.3333f * amt);
        A.v[k] = 1.0f - (1.0f - A.v[k]) * (1.0f - halo * 0.55f);
    }
}

/*
 * Write the accumulated planes to the output world.
 *
 * `only` outputs the effect unpremultiplied against transparency so it can be
 * stacked; otherwise it composites over the input, which may be offset by
 * (orgX, orgY) when the effect expanded the buffer. Every output pixel is
 * written on every path — a fast "nothing here" continue leaves whatever the
 * recycled buffer held, and the comp tears apart for a few frames (guide
 * gotcha 13).
 */
inline void g3Composite(const Img& src, Img& dst, int w, int h,
                        const Plane& R, const Plane& G, const Plane& B,
                        const Plane& A, int orgX, int orgY, bool only) {
    for (int y = 0; y < h; ++y) {
        const int sy = y - orgY;
        const PF_Pixel* sp = (sy >= 0 && sy < src.h) ? src.row(sy) : nullptr;
        PF_Pixel* dp = dst.row(y);
        const float* r = &R.v[(size_t)y * w];
        const float* g = &G.v[(size_t)y * w];
        const float* b = &B.v[(size_t)y * w];
        const float* a = &A.v[(size_t)y * w];
        for (int x = 0; x < w; ++x) {
            const int sx = x - orgX;
            const float av = saturate(a[x]);
            if (only) {
                dp[x].alpha = to8(av);
                dp[x].red   = to8(av > 0.001f ? r[x] / av : 0.0f);
                dp[x].green = to8(av > 0.001f ? g[x] / av : 0.0f);
                dp[x].blue  = to8(av > 0.001f ? b[x] / av : 0.0f);
            } else {
                const bool in = sp && sx >= 0 && sx < src.w;
                const float sa = in ? sp[sx].alpha / 255.0f : 0.0f;
                const float sr = in ? sp[sx].red   / 255.0f : 0.0f;
                const float sg = in ? sp[sx].green / 255.0f : 0.0f;
                const float sb = in ? sp[sx].blue  / 255.0f : 0.0f;
                const float ia = 1.0f - av;
                dp[x].alpha = to8(av + sa * ia);
                dp[x].red   = to8(r[x] + sr * ia);
                dp[x].green = to8(g[x] + sg * ia);
                dp[x].blue  = to8(b[x] + sb * ia);
            }
        }
    }
}

} // namespace ztfx

#endif // ZTFX_GEO3D_H
