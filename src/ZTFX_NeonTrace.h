/*
 * ZTFX_NeonTrace.h — neon contour rings built from a silhouette distance field.
 *
 * The look: a cut-out figure wrapped in a glowing tube that sits slightly OFF
 * the silhouette (a dark gap between figure and line), thinner coloured lines
 * picking out the detail inside the figure, halftone dots across the light
 * tones, the whole figure washed in one hue for the first frames, and the
 * backdrop dimmed and blurred behind.
 *
 * HOW IT IS BUILT
 *
 *   distance field   An exact Euclidean distance transform of the silhouette
 *          (column scan + lower envelope of parabolas per row, Felzenszwalb &
 *          Huttenlocher / Meijster). Chamfer distances make the offset rings
 *          octagonal; this one keeps them round at any offset. Edge pixels are
 *          corrected by their own coverage so a ring does not staircase.
 *   arc position     Energy has to travel ALONG the line, which needs a
 *          coordinate along the line. The silhouette boundary is traced as
 *          closed loops of pixel cracks, the loop is smoothed and measured, and
 *          every boundary pixel gets its true arc length from the loop's
 *          topmost point. The distance transform also returns each pixel's
 *          NEAREST boundary pixel, so every pixel of every ring inherits the arc
 *          position of the silhouette point it is closest to. Dashes, pulses,
 *          the draw-on and the flicker sections are all functions of that.
 *          It breaks where "nearest point" does: on the medial axis outside a
 *          concave corner the arc value jumps, so a dash can end abruptly
 *          there, and around a sharp convex corner a whole fan of ring pixels
 *          shares one arc value, so a dash smears round the corner.
 *   tube shading     Per ring: white-hot core, coloured body, tight analytic
 *          halo off the distance field, then a two-scale blurred bloom of all
 *          the emitted light.
 *   depth            Every element is a plane at its own depth in comp space:
 *          backdrop (far), glow plate, ring N behind ring N-1, the figure at
 *          z = 0, sparks toward the lens. Each plane is looked up through the
 *          comp camera, so a camera move separates the rings from the figure
 *          and from each other. Under the neutral camera every plane maps 1:1,
 *          which is what keeps the effect an exact rest pose.
 *
 * All pixel-valued members are in BUFFER pixels; call scalePixels(ds) once
 * after filling the struct with full-resolution values.
 */

#ifndef ZTFX_NEONTRACE_H
#define ZTFX_NEONTRACE_H

#include "ZTFX_Geo3D.h"

namespace ztfx {

enum { NT_SRC_ALPHA = 1, NT_SRC_MATTE_ALPHA, NT_SRC_MATTE_LUMA,
       NT_SRC_LUMA_KEY, NT_SRC_LUMA_EDGES };
enum { NT_PLAY_PROGRESS = 1, NT_PLAY_AUTO, NT_PLAY_LOOP };

struct NeonTraceParams {
    CamAE cam;
    float ds = 1.0f;                       // buffer px per full-res px
    float progress = 1.0f;                 // 0 bypass .. 1 settled
    float time = 0.0f;
    uint32_t seed = 1;
    bool  neonOnly = false;

    /* silhouette */
    int   source = NT_SRC_ALPHA;
    float threshold = 0.5f;
    bool  invert = false;
    float simplify = 1.5f;                 // px, rounds the contour

    /* contour rings */
    int   rings = 2;
    float offset = 8.0f;                   // px, silhouette to first ring
    float gap = 7.0f;                      // px between rings
    float width = 11.0f;                   // px, tube width
    float brightFall = 0.60f;              // each further ring dimmer by this
    float ringCol[4][3] = { {0.52f, 0.08f, 1.00f}, {0.20f, 0.33f, 1.00f},
                            {1.00f, 0.22f, 0.78f}, {0.20f, 0.88f, 1.00f} };

    /* neon tube */
    float core = 0.06f;                    // white-hot fraction of the width
    float brightness = 1.0f;
    float haloSize = 9.0f;                 // px
    float bloomRadius = 34.0f;             // px
    float bloom = 0.55f;

    /* energy flow */
    bool  dashes = false;
    float dashLen = 70.0f;                 // px, one dash + its gap
    float dashSpeed = 140.0f;              // px / s
    int   pulses = 2;                      // travelling pulses per loop
    float pulseLen = 200.0f;               // px
    float pulseSpeed = 520.0f;             // px / s
    float flicker = 0.2f;
    float section = 240.0f;                // px, one tube section
    float traceSpan = 0.35f;               // part of Progress that writes the line
    float headGlow = 1.5f;

    /* ignite */
    float overdrive = 2.0f;                // swell of line and bloom at the start
    float igniteFlood = 0.8f;              // figure flood at the start

    /* inner lines */
    bool  inner = true;
    float innerCol[3] = {1.00f, 0.06f, 0.45f};
    float innerSens = 0.55f;
    float innerWidth = 3.6f;               // px
    float innerToneHi = 0.45f;             // only in tones darker than this
    float innerInset = 5.0f;               // px, keep off the silhouette

    /* halftone */
    bool  halftone = true;
    float htLo = 0.55f, htHi = 1.0f;
    float htPitch = 4.5f;                  // px
    float htSize = 0.5f;
    float htAngle = 0.7853982f;            // radians
    float htCol[3] = {0.10f, 0.09f, 0.24f};
    float htOpacity = 0.45f;

    /* figure colour */
    float duotone = 0.0f;
    float shadowCol[3] = {0.04f, 0.02f, 0.16f};
    float highCol[3] = {1.00f, 0.31f, 0.63f};
    float flood = 0.0f;
    float floodCol[3] = {0.10f, 0.20f, 1.00f};

    /* backdrop */
    float bdDim = 0.45f;
    float bdBlur = 14.0f;                  // px
    float bdTintCol[3] = {0.08f, 0.27f, 0.35f};
    float bdTint = 0.35f;
    float scrim = 0.0f;

    /* glow plate + sparks */
    float plate = 0.35f;
    float plateSize = 90.0f;               // px
    float plateCol[3] = {0.35f, 0.16f, 1.00f};
    int   sparks = 40;
    float sparkSize = 3.0f;                // px
    float sparkTravel = 70.0f;             // px
    float sparkLife = 1.2f;                // s
    float sparkCol[3] = {1.00f, 0.63f, 1.00f};

    /* depth */
    float ringZ = 60.0f;                   // first ring, px behind the figure
    float ringZStep = 140.0f;              // each further ring this much deeper
    float plateZ = 900.0f;
    float backdropZ = 1500.0f;
    float sparkZ = -250.0f;                // toward the lens
    float fog = 0.25f;
    float dof = 0.0f;
    float focusZ = 0.0f;
    bool  figureFollows = true;            // figure plane moves with the camera

    void scalePixels(float s) {
        ds = s;
        simplify *= s; offset *= s; gap *= s; width *= s; haloSize *= s;
        bloomRadius *= s; dashLen *= s; dashSpeed *= s; pulseLen *= s;
        pulseSpeed *= s; section *= s; innerWidth *= s; innerInset *= s;
        htPitch *= s; bdBlur *= s; plateSize *= s; sparkSize *= s;
        sparkTravel *= s; ringZ *= s; ringZStep *= s; plateZ *= s;
        backdropZ *= s; sparkZ *= s; focusZ *= s;
    }
};

// Master control: where the slider, the clock and the mode put Progress.
inline float neonTraceProgress(int mode, float slider01, float timeSec, float durSec) {
    const float d = std::max(0.04f, durSec);
    if (mode == NT_PLAY_AUTO) return saturate(timeSec / d);
    if (mode == NT_PLAY_LOOP) return fractf(std::max(0.0f, timeSec) / d);
    return saturate(slider01);
}

// How hard the ignite stage is pushing at this Progress: 1 at the first frame,
// 0 once the line has settled.
inline float neonTraceIgnite(float progress) {
    return 1.0f - smoothstepf(0.0f, 0.5f, progress);
}

// Reach of everything this effect draws outside the silhouette, in FULL-RES
// pixels (the struct must still be unscaled). Used for the buffer margin.
inline float neonTraceReach(const NeonTraceParams& P) {
    const float ign = neonTraceIgnite(P.progress);
    const float ring = P.rings > 0
        ? std::max(0.0f, P.offset) + (float)(P.rings - 1) * std::max(0.0f, P.gap)
          + P.width * (1.0f + 0.6f * P.overdrive * ign)
        : 0.0f;
    const float glow = P.haloSize * 3.0f
                     + (P.bloom > 0.01f ? P.bloomRadius * 1.5f * (1.0f + 0.5f * P.overdrive * ign) : 0.0f);
    const float spark = P.sparks > 0 ? P.sparkTravel * 1.5f + P.sparkSize * 2.0f : 0.0f;
    const float plate = P.plate > 0.01f ? P.plateSize * 1.2f : 0.0f;
    return clampf(ring + std::max(glow, std::max(spark, plate)) + 2.0f, 2.0f, 1000.0f);
}

/* ------------------------------------------------------------- sampling */

inline float ntTapClamp(const Plane& p, float x, float y) {
    x = clampf(x, 0.0f, (float)(p.w - 1));
    y = clampf(y, 0.0f, (float)(p.h - 1));
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float tx = x - (float)x0, ty = y - (float)y0;
    const float* r0 = p.row(y0);
    const float* r1 = p.row(y1);
    return lerpf(lerpf(r0[x0], r0[x1], tx), lerpf(r1[x0], r1[x1], tx), ty);
}

// Bilinear with transparent black outside the plane.
inline float ntTapZero(const Plane& p, float x, float y) {
    if (x <= -1.0f || y <= -1.0f || x >= (float)p.w || y >= (float)p.h) return 0.0f;
    const float fx = std::floor(x), fy = std::floor(y);
    const int x0 = (int)fx, y0 = (int)fy;
    const float tx = x - fx, ty = y - fy;
    auto g = [&](int xx, int yy) -> float {
        return (xx < 0 || yy < 0 || xx >= p.w || yy >= p.h) ? 0.0f : p.v[(size_t)yy * p.w + xx];
    };
    return lerpf(lerpf(g(x0, y0), g(x0 + 1, y0), tx),
                 lerpf(g(x0, y0 + 1), g(x0 + 1, y0 + 1), tx), ty);
}

// A layer seen from buffer coordinates: buffer (x, y) -> image (x*kx+ox, y*ky+oy).
struct NtLayer {
    const Img* img = nullptr;
    float kx = 1, ky = 1, ox = 0, oy = 0;
    bool unit = true;                      // 1:1 scale, integer offset
    bool ok() const { return img && img->base && img->w > 0 && img->h > 0; }

    // premultiplied r,g,b,a in 0..1; transparent outside
    void tap(float bx, float by, float o[4]) const {
        o[0] = o[1] = o[2] = o[3] = 0.0f;
        const float x = unit ? bx + ox : (bx + 0.5f) * kx + ox - 0.5f;
        const float y = unit ? by + oy : (by + 0.5f) * ky + oy - 0.5f;
        if (x <= -1.0f || y <= -1.0f || x >= (float)img->w || y >= (float)img->h) return;
        const float fx = std::floor(x), fy = std::floor(y);
        const int x0 = (int)fx, y0 = (int)fy;
        const float tx = x - fx, ty = y - fy;
        const float inv = 1.0f / 255.0f;
        if (tx < 0.002f && ty < 0.002f) {
            if (x0 < 0 || y0 < 0) return;
            const PF_Pixel* p = img->row(y0) + x0;
            o[0] = p->red * inv; o[1] = p->green * inv; o[2] = p->blue * inv; o[3] = p->alpha * inv;
            return;
        }
        for (int j = 0; j < 2; ++j) {
            const int yy = y0 + j;
            if (yy < 0 || yy >= img->h) continue;
            const float wy = j ? ty : 1.0f - ty;
            const PF_Pixel* rowp = img->row(yy);
            for (int i = 0; i < 2; ++i) {
                const int xx = x0 + i;
                if (xx < 0 || xx >= img->w) continue;
                const float wgt = (i ? tx : 1.0f - tx) * wy * inv;
                o[0] += rowp[xx].red * wgt; o[1] += rowp[xx].green * wgt;
                o[2] += rowp[xx].blue * wgt; o[3] += rowp[xx].alpha * wgt;
            }
        }
    }
};

inline void ntHalf(const Plane& s, Plane& d) {
    const int w2 = (s.w + 1) / 2, h2 = (s.h + 1) / 2;
    d.init(w2, h2);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h2; ++y) {
        const float* a = s.row(std::min(y * 2, s.h - 1));
        const float* b = s.row(std::min(y * 2 + 1, s.h - 1));
        float* o = d.row(y);
        for (int x = 0; x < w2; ++x) {
            const int xa = std::min(x * 2, s.w - 1), xb = std::min(x * 2 + 1, s.w - 1);
            o[x] = (a[xa] + a[xb] + b[xa] + b[xb]) * 0.25f;
        }
    }
}

/* -------------------------------------------- exact Euclidean distance */

/*
 * Distance from every pixel to the nearest pixel whose seed byte == want, and
 * the index of that pixel. Phase 1 finds the nearest seed in each column by two
 * scans; phase 2 takes, along each row, the lower envelope of the parabolas
 * rooted at those column distances. The result is exact, not a chamfer.
 */
inline void ntEDT(const std::vector<uint8_t>& seed, uint8_t want, int w, int h,
                  Plane& dist, std::vector<int>& nearest) {
    dist.init(w, h);
    nearest.assign((size_t)w * h, -1);
    if (w <= 0 || h <= 0) return;
    std::vector<int> nrow((size_t)w * h, -1);

    const int NB = 64;
    const int blocks = (w + NB - 1) / NB;
#pragma omp parallel for schedule(static)
    for (int bi = 0; bi < blocks; ++bi) {
        const int xa = bi * NB, xb = std::min(w, xa + NB);
        for (int y = 0; y < h; ++y) {
            const uint8_t* s = &seed[(size_t)y * w];
            int* n = &nrow[(size_t)y * w];
            const int* up = y ? &nrow[(size_t)(y - 1) * w] : nullptr;
            for (int x = xa; x < xb; ++x)
                n[x] = (s[x] == want) ? y : (up ? up[x] : -1);
        }
        for (int y = h - 2; y >= 0; --y) {
            int* n = &nrow[(size_t)y * w];
            const int* dn = &nrow[(size_t)(y + 1) * w];
            for (int x = xa; x < xb; ++x) {
                const int b = dn[x];
                if (b < 0) continue;
                const int a = n[x];
                if (a < 0 || std::abs(b - y) < std::abs(y - a)) n[x] = b;
            }
        }
    }

#pragma omp parallel
    {
        std::vector<int> v((size_t)w);
        std::vector<double> z((size_t)w + 1), f((size_t)w);
#pragma omp for schedule(static)
        for (int y = 0; y < h; ++y) {
            const int* n = &nrow[(size_t)y * w];
            float* d = dist.row(y);
            int* nn = &nearest[(size_t)y * w];
            int k = -1;
            for (int q = 0; q < w; ++q) {
                if (n[q] < 0) continue;
                const double dy = (double)(y - n[q]);
                const double fq = dy * dy;
                f[q] = fq;
                double s = 0.0;
                while (k >= 0) {
                    const int p = v[k];
                    s = ((fq + (double)q * q) - (f[p] + (double)p * p)) / (2.0 * (double)(q - p));
                    if (s > z[k]) break;
                    --k;
                }
                if (k < 0) { k = 0; v[0] = q; z[0] = -1e30; z[1] = 1e30; }
                else { ++k; v[k] = q; z[k] = s; z[k + 1] = 1e30; }
            }
            if (k < 0) { for (int q = 0; q < w; ++q) d[q] = 1e6f; continue; }
            int j = 0;
            for (int q = 0; q < w; ++q) {
                while (z[j + 1] < (double)q) ++j;
                const int p = v[j];
                const double dx = (double)(q - p);
                d[q] = (float)std::sqrt(dx * dx + f[p]);
                nn[q] = n[p] * w + p;
            }
        }
    }
}

/* --------------------------------------------------- contour + arc length */

struct NtLoop {
    int   start = 0, count = 0;
    float len = 1.0f;
    float phase = 0.0f;                    // per-loop offset so loops do not pulse in step
};

struct NtContour {
    std::vector<float> px, py, nx, ny, arc;    // per boundary crack, smoothed
    std::vector<int>   loopOf;                 // per boundary crack
    std::vector<NtLoop> loops;
};

/*
 * Trace every boundary of the inside mask as a closed loop of pixel cracks,
 * inside on the right-hand side of travel (so outer boundaries run clockwise on
 * screen and holes anticlockwise). Each loop is smoothed, measured, and rotated
 * so arc = 0 sits at its topmost point, which is a stable place to start from
 * frame to frame. Writes the arc position and loop id of every boundary pixel
 * (both the inside and the outside pixel of each crack).
 */
inline void ntTrace(const std::vector<uint8_t>& in, int w, int h, float minLen,
                    uint32_t seed, NtContour& C, Plane& arcPx, std::vector<int>& loopPx) {
    arcPx.init(w, h);
    loopPx.assign((size_t)w * h, -1);
    C.px.clear(); C.py.clear(); C.nx.clear(); C.ny.clear(); C.arc.clear();
    C.loopOf.clear(); C.loops.clear();

    auto ins = [&](int x, int y) -> bool {
        return x >= 0 && y >= 0 && x < w && y < h && in[(size_t)y * w + x] != 0;
    };
    static const int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};
    static const int IX[4] = {0, -1, -1, 0}, IY[4] = {0, 0, -1, -1};
    static const int OX[4] = {0, 0, -1, -1}, OY[4] = {-1, 0, 0, -1};

    std::vector<uint8_t> seen((size_t)w * h, 0);
    std::vector<float> tx, ty, sx, sy, cum;
    std::vector<int> ti, to;
    const size_t cap = (size_t)w * h * 4 + 16;

    for (int y0 = 0; y0 < h; ++y0) {
        for (int x0 = 0; x0 < w; ++x0) {
            const size_t k0 = (size_t)y0 * w + x0;
            if (!in[k0] || seen[k0] || ins(x0, y0 - 1)) continue;

            tx.clear(); ty.clear(); ti.clear(); to.clear();
            int vx = x0, vy = y0, d = 0;
            size_t guard = 0;
            do {
                const int ix = vx + IX[d], iy = vy + IY[d];
                const int ox = vx + OX[d], oy = vy + OY[d];
                if (d == 0) seen[(size_t)iy * w + ix] = 1;
                tx.push_back((float)vx + 0.5f * (float)DX[d] - 0.5f);
                ty.push_back((float)vy + 0.5f * (float)DY[d] - 0.5f);
                ti.push_back(iy * w + ix);
                to.push_back((ox >= 0 && oy >= 0 && ox < w && oy < h) ? oy * w + ox : -1);
                vx += DX[d]; vy += DY[d];
                static const int TURN[3] = {1, 0, 3};
                for (int t = 0; t < 3; ++t) {
                    const int nd = (d + TURN[t]) & 3;
                    if (ins(vx + IX[nd], vy + IY[nd]) && !ins(vx + OX[nd], vy + OY[nd])) { d = nd; break; }
                }
            } while (!(vx == x0 && vy == y0 && d == 0) && ++guard < cap);

            const int n = (int)tx.size();
            if (n < 4) continue;

            // Crack midpoints zig-zag by a quarter pixel on every diagonal; two
            // binomial passes take that out so the measured length is the
            // curve's, not the staircase's.
            if (n >= 8) {
                for (int pass = 0; pass < 2; ++pass) {
                    sx.resize((size_t)n); sy.resize((size_t)n);
                    for (int i = 0; i < n; ++i) {
                        const int a = (i + n - 2) % n, b = (i + n - 1) % n;
                        const int c = (i + 1) % n, e = (i + 2) % n;
                        sx[i] = (tx[a] + 4.0f * tx[b] + 6.0f * tx[i] + 4.0f * tx[c] + tx[e]) * 0.0625f;
                        sy[i] = (ty[a] + 4.0f * ty[b] + 6.0f * ty[i] + 4.0f * ty[c] + ty[e]) * 0.0625f;
                    }
                    tx.swap(sx); ty.swap(sy);
                }
            }
            cum.resize((size_t)n);
            float len = 0.0f;
            int top = 0;
            for (int i = 0; i < n; ++i) {
                cum[i] = len;
                const int j = (i + 1) % n;
                len += std::sqrt((tx[j] - tx[i]) * (tx[j] - tx[i]) + (ty[j] - ty[i]) * (ty[j] - ty[i]));
                if (ty[i] < ty[top] - 1e-4f || (std::fabs(ty[i] - ty[top]) <= 1e-4f && tx[i] < tx[top])) top = i;
            }
            if (len < minLen) continue;         // a speck: no line is drawn round it

            NtLoop L;
            L.start = (int)C.px.size();
            L.count = n;
            L.len = std::max(1.0f, len);
            const int li = (int)C.loops.size();
            L.phase = hash2((uint32_t)li * 7919u + 13u, seed);
            for (int i = 0; i < n; ++i) {
                float a = cum[i] - cum[top];
                if (a < 0.0f) a += len;
                const int p = (i + n - 1) % n, q = (i + 1) % n;
                float gx = tx[q] - tx[p], gy = ty[q] - ty[p];
                const float gl = std::sqrt(gx * gx + gy * gy);
                if (gl > 1e-5f) { gx /= gl; gy /= gl; } else { gx = 1.0f; gy = 0.0f; }
                C.px.push_back(tx[i]); C.py.push_back(ty[i]);
                C.nx.push_back(gy); C.ny.push_back(-gx);      // outward = left of travel
                C.arc.push_back(a);
                C.loopOf.push_back(li);
                arcPx.v[(size_t)ti[i]] = a; loopPx[(size_t)ti[i]] = li;
                if (to[i] >= 0) { arcPx.v[(size_t)to[i]] = a; loopPx[(size_t)to[i]] = li; }
            }
            C.loops.push_back(L);
        }
    }
}

/* ------------------------------------------------------------ energy flow */

struct NtFlow { float e = 1.0f, vis = 1.0f, head = 0.0f; };

/*
 * What the tube is doing at arc position `arc` of loop L: the draw-on mask and
 * its bright head, the dash pattern, the travelling pulses, and the stutter of
 * a failing tube section. Everything is closed-form in time.
 */
inline NtFlow ntFlow(const NeonTraceParams& P, const NtLoop& L, int loopIdx,
                     float arc, int ring, float traceT) {
    NtFlow F;
    const float len = L.len;
    const float u = arc / len;
    const float ringShift = (float)ring * 0.37f;
    const float px = std::max(0.25f, P.ds);

    if (traceT < 1.0f) {
        const float softU = std::min(0.5f, 6.0f * px / len);
        const float front = traceT * (1.0f + softU);
        F.vis = smoothstepf(u, u + softU, front);
        const float behind = (front - softU - u) * len;
        if (behind > -6.0f * px)
            F.head = std::exp(-std::max(0.0f, behind) / (28.0f * px))
                   * (1.0f - smoothstepf(0.9f, 1.0f, traceT)) * F.vis;
    }

    float e = 1.0f;
    if (P.dashes && P.dashLen > 1.0f) {
        const float n = std::max(1.0f, std::floor(len / P.dashLen + 0.5f));
        const float ph = fractf(u * n - P.dashSpeed * P.time / P.dashLen + ringShift);
        const float aa = clampf(1.5f * px * n / len, 0.001f, 0.25f);
        e *= smoothstepf(0.0f, aa, ph) * smoothstepf(0.6f, 0.6f - aa, ph);
    }
    if (P.pulses > 0 && P.pulseLen > 1.0f) {
        const int np = std::min(8, P.pulses);
        float sum = 0.0f;
        for (int k = 0; k < np; ++k) {
            const float pos = fractf((float)k / (float)np + P.pulseSpeed * P.time / len
                                     + ringShift * 0.5f + L.phase);
            const float db = fractf(pos - u) * len;          // px behind the pulse head
            sum += std::exp(-3.0f * db / P.pulseLen) * smoothstepf(0.0f, 3.0f * px, db);
        }
        e += 1.3f * sum;
    }
    if (P.flicker > 0.001f) {
        const float nSec = std::max(1.0f, std::floor(len / std::max(8.0f, P.section) + 0.5f));
        const uint32_t si = (uint32_t)(int)std::floor(u * nSec);
        const uint32_t sid = si * 131u + (uint32_t)loopIdx * 977u + (uint32_t)ring * 53u;
        const float hs = hash2(sid, P.seed);
        const uint32_t tick = (uint32_t)(int)std::floor(P.time * 20.0f);
        float level = 1.0f - 0.10f * hash2(tick + sid * 3u, P.seed + 7u);     // mains buzz
        if (hs < 0.4f) {
            // a failing section: mostly lit, with bursts where it stutters
            const float gate = vnoise1(P.time * 1.7f + hs * 91.0f, P.seed + 3u);
            if (gate > 0.52f)
                level = hash2(tick * 31u + sid, P.seed + 11u) < 0.55f ? 0.12f : 1.0f;
        }
        e *= lerpf(1.0f, level, saturate(P.flicker));
    }
    F.e = e;
    return F;
}

/* ------------------------------------------------------------ camera warp */

/*
 * Each element is a plane at its own depth, drawn in "rest" coordinates: the
 * pixel it occupies under the neutral camera. rest(z, pixel) answers which rest
 * coordinate of the plane at depth z is seen at an output pixel, by casting the
 * camera ray onto that plane. With figureFollows off the figure is held where
 * the layer is and every other plane is measured against it instead.
 */
struct NtWarp {
    CamAE cam;
    bool identity = true;
    bool follow = true;

    bool plane(float z, float sx, float sy, float& u, float& v) const {
        const float a = (sx - cam.cx) / cam.dist, b = (sy - cam.cy) / cam.dist;
        const float dx = a * cam.xx + b * cam.yx + cam.zx;
        const float dy = a * cam.xy + b * cam.yy + cam.zy;
        const float dz = a * cam.xz + b * cam.yz + cam.zz;
        if (dz <= 1e-5f) return false;
        const float t = (z - cam.pz) / dz;
        if (t <= 0.0f) return false;
        const float k = (cam.dist + z) / cam.dist;
        if (k <= 0.02f) return false;
        u = cam.cx + (cam.px + dx * t - cam.cx) / k;
        v = cam.cy + (cam.py + dy * t - cam.cy) / k;
        return true;
    }
    bool rest(float z, float px, float py, float& u, float& v) const {
        if (identity || (!follow && z == 0.0f)) { u = px; v = py; return true; }
        float sx = px, sy = py;
        if (!follow) {
            float dep = 0.0f;
            if (!cam.project(px, py, 0.0f, sx, sy, dep)) return false;
        }
        return plane(z, sx, sy, u, v);
    }
    void setup(const CamAE& c, bool followFigure, int w, int h) {
        cam = c; follow = followFigure; identity = false;
        // A camera in its rest pose maps every plane onto itself. Detect that
        // once so the rest pose is exact rather than exact-to-rounding.
        float worst = 0.0f;
        const float zs[2] = {-400.0f, 900.0f};
        for (int zi = 0; zi < 2; ++zi) {
            for (int ci = 0; ci < 4; ++ci) {
                const float px = (ci & 1) ? (float)w : 0.0f, py = (ci & 2) ? (float)h : 0.0f;
                float u = 0, v = 0;
                if (!plane(zs[zi], px, py, u, v)) { worst = 1e9f; continue; }
                worst = std::max(worst, std::max(std::fabs(u - px), std::fabs(v - py)));
            }
        }
        identity = worst < 2e-3f;
    }
};

/* ---------------------------------------------------------------- render */

/*
 * src is the layer, sitting at (orgX, orgY) inside the w x h buffer. matte and
 * backdrop are optional layers stretched over the same rectangle. Fills R,G,B,A
 * (premultiplied) for every pixel of the buffer.
 */
inline void renderNeonTrace(const NeonTraceParams& P, const Img& src,
                            const Img* matte, const Img* backdrop,
                            int w, int h, int orgX, int orgY,
                            Plane& R, Plane& G, Plane& B, Plane& A) {
    if (R.w != w || R.h != h) R.init(w, h);
    if (G.w != w || G.h != h) G.init(w, h);
    if (B.w != w || B.h != h) B.init(w, h);
    if (A.w != w || A.h != h) A.init(w, h);
    if (w <= 0 || h <= 0) return;
    const size_t N = (size_t)w * h;
    const float px1 = std::max(0.25f, P.ds);

    const float prog = saturate(P.progress);
    const float on = prog > 0.0f ? smoothstepf(0.0f, 0.03f, prog) : 0.0f;
    const float fx = smoothstepf(0.0f, 0.2f, prog);             // figure / backdrop treatment
    const float ign = neonTraceIgnite(prog) * on;
    const float traceT = P.traceSpan > 0.001f ? saturate(prog / P.traceSpan) : 1.0f;

    NtLayer Ls; Ls.img = &src; Ls.ox = (float)-orgX; Ls.oy = (float)-orgY;
    const bool hasSrc = Ls.ok();
    auto fitLayer = [&](const Img* im) {
        NtLayer L; L.img = im;
        if (!L.ok() || !hasSrc) { L.img = nullptr; return L; }
        L.kx = (float)im->w / (float)src.w; L.ky = (float)im->h / (float)src.h;
        L.ox = (float)-orgX * L.kx; L.oy = (float)-orgY * L.ky;
        L.unit = (im->w == src.w && im->h == src.h);
        if (L.unit) { L.ox = (float)-orgX; L.oy = (float)-orgY; }
        return L;
    };
    const NtLayer Lm = fitLayer(matte);
    const NtLayer Lb = fitLayer(backdrop);

    int source = P.source;
    if ((source == NT_SRC_MATTE_ALPHA || source == NT_SRC_MATTE_LUMA) && !Lm.ok())
        source = NT_SRC_ALPHA;
    const bool keyed = (source != NT_SRC_ALPHA) || P.invert;    // figure is cut by the mask

    /* ---- figure planes (premultiplied) ---- */
    Plane fr, fg, fb, fa;
    fr.init(w, h); fg.init(w, h); fb.init(w, h); fa.init(w, h);
    if (hasSrc) {
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            const int sy = y - orgY;
            if (sy < 0 || sy >= src.h) continue;
            const PF_Pixel* sp = src.row(sy);
            float* r = fr.row(y); float* g = fg.row(y); float* b = fb.row(y); float* a = fa.row(y);
            const int xa = std::max(0, orgX), xb = std::min(w, orgX + src.w);
            for (int x = xa; x < xb; ++x) {
                const PF_Pixel& p = sp[x - orgX];
                const float inv = 1.0f / 255.0f;
                r[x] = p.red * inv; g[x] = p.green * inv; b[x] = p.blue * inv; a[x] = p.alpha * inv;
            }
        }
    }

    /* ---- smoothed tone (straight luma) and its edges ---- */
    Plane tone, edge;
    tone.init(w, h); edge.init(w, h);
    {
        Plane ab = fa;
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            const float* r = fr.row(y); const float* g = fg.row(y); const float* b = fb.row(y);
            float* t = tone.row(y);
            for (int x = 0; x < w; ++x) t[x] = 0.299f * r[x] + 0.587f * g[x] + 0.114f * b[x];
        }
        const float sig = std::max(0.6f * px1, P.innerWidth * 0.6f);
        blurPlane(tone, sig); blurPlane(ab, sig);
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            float* t = tone.row(y); const float* a = ab.row(y);
            for (int x = 0; x < w; ++x) t[x] = a[x] > 0.02f ? saturate(t[x] / a[x]) : 0.0f;
        }
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            const float* t0 = tone.row(std::max(0, y - 1));
            const float* t1 = tone.row(y);
            const float* t2 = tone.row(std::min(h - 1, y + 1));
            float* e = edge.row(y);
            for (int x = 0; x < w; ++x) {
                const int xl = std::max(0, x - 1), xr = std::min(w - 1, x + 1);
                const float gx = (t0[xr] + 2.0f * t1[xr] + t2[xr]) - (t0[xl] + 2.0f * t1[xl] + t2[xl]);
                const float gy = (t2[xl] + 2.0f * t2[x] + t2[xr]) - (t0[xl] + 2.0f * t0[x] + t0[xr]);
                e[x] = std::sqrt(gx * gx + gy * gy) * 0.125f;
            }
        }
    }

    /* ---- silhouette mask ---- */
    Plane M; M.init(w, h);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        float* m = M.row(y);
        const float* a = fa.row(y); const float* t = tone.row(y); const float* e = edge.row(y);
        const int sy = y - orgY;
        for (int x = 0; x < w; ++x) {
            const int sx = x - orgX;
            const bool inLayer = hasSrc && sx >= 0 && sy >= 0 && sx < src.w && sy < src.h;
            if (!inLayer) { m[x] = 0.0f; continue; }
            float v = a[x];
            if (source == NT_SRC_MATTE_ALPHA || source == NT_SRC_MATTE_LUMA) {
                float o[4]; Lm.tap((float)x, (float)y, o);
                v = source == NT_SRC_MATTE_ALPHA ? o[3]
                    : (0.299f * o[0] + 0.587f * o[1] + 0.114f * o[2]);
            } else if (source == NT_SRC_LUMA_KEY) {
                v = t[x] * a[x];
            } else if (source == NT_SRC_LUMA_EDGES) {
                v = saturate(e[x] * 6.0f) * a[x];
            }
            m[x] = P.invert ? 1.0f - v : v;
        }
    }
    if (P.simplify >= 0.5f) {
        blurPlane(M, P.simplify);
        // the blur must not leak the silhouette out of the layer's own rectangle
        // when the mask is inverted (outside the layer is never "figure")
        if (P.invert) {
#pragma omp parallel for schedule(static)
            for (int y = 0; y < h; ++y) {
                const int sy = y - orgY;
                float* m = M.row(y);
                for (int x = 0; x < w; ++x) {
                    const int sx = x - orgX;
                    if (sx < 0 || sy < 0 || sx >= src.w || sy >= src.h) m[x] = 0.0f;
                }
            }
        }
    }
    const float thr = clampf(P.threshold, 0.02f, 0.98f);

    /* ---- distance field, nearest boundary point, arc position ---- */
    Plane sd;                     // signed: + outside, - inside, px
    Plane arcF;                   // arc position of the nearest silhouette point
    std::vector<int> loopF;       // its loop, -1 = none
    NtContour C;
    std::vector<uint8_t> inside(N);
    {
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            const float* m = M.row(y);
            uint8_t* o = &inside[(size_t)y * w];
            for (int x = 0; x < w; ++x) o[x] = m[x] >= thr ? 1 : 0;
        }
        Plane arcPx; std::vector<int> loopPx;
        ntTrace(inside, w, h, 16.0f * px1, P.seed, C, arcPx, loopPx);

        Plane dOut, dIn;
        std::vector<int> nOut, nIn;
        ntEDT(inside, 1, w, h, dOut, nOut);
        ntEDT(inside, 0, w, h, dIn, nIn);

        sd.init(w, h); arcF.init(w, h); loopF.assign(N, -1);
        // How far the true edge lies from the centre of boundary pixel q, from
        // q's own coverage and the local slope of the mask.
        auto sub = [&](int q, float sign) -> float {
            const int qx = q % w, qy = q / w;
            const float gx = (M.v[(size_t)qy * w + std::min(w - 1, qx + 1)]
                            - M.v[(size_t)qy * w + std::max(0, qx - 1)]) * 0.5f;
            const float gy = (M.v[(size_t)std::min(h - 1, qy + 1) * w + qx]
                            - M.v[(size_t)std::max(0, qy - 1) * w + qx]) * 0.5f;
            const float g = std::sqrt(gx * gx + gy * gy);
            return clampf(sign * (M.v[(size_t)q] - thr) / std::max(g, 1e-3f), 0.0f, 1.0f);
        };
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t k = (size_t)y * w + x;
                if (inside[k]) {
                    const int q = nIn[k];
                    if (q < 0) { sd.v[k] = -1e6f; continue; }
                    sd.v[k] = -(dIn.v[k] - sub(q, -1.0f));
                    arcF.v[k] = arcPx.v[(size_t)q]; loopF[k] = loopPx[(size_t)q];
                } else {
                    const int q = nOut[k];
                    if (q < 0) { sd.v[k] = 1e6f; continue; }
                    sd.v[k] = dOut.v[k] - sub(q, 1.0f);
                    arcF.v[k] = arcPx.v[(size_t)q]; loopF[k] = loopPx[(size_t)q];
                }
            }
        }
    }
    const int nLoops = (int)C.loops.size();

    /* ---- colours after the ignite shift ---- */
    const int nRings = std::max(0, std::min(4, P.rings));
    float rc[4][3], rz[4], rw[4], rb[4], rT[4], rr[4], rfog[4], rdof[4];
    float rLo = 1e9f, rHi = -1e9f;
    const float widthMul = 1.0f + 0.6f * P.overdrive * ign;
    const float haloR = std::max(0.5f, P.haloSize * (1.0f + 0.5f * P.overdrive * ign));
    for (int i = 0; i < nRings; ++i) {
        for (int c = 0; c < 3; ++c) rc[i][c] = lerpf(P.ringCol[i][c], P.floodCol[c], 0.85f * ign);
        rz[i] = P.ringZ + (float)i * P.ringZStep;
        rr[i] = P.offset + (float)i * P.gap;
        rw[i] = std::max(0.3f, P.width * std::pow(0.85f, (float)i) * widthMul * 0.5f);
        rfog[i] = std::exp(-P.fog * std::max(0.0f, rz[i]) / (700.0f * px1));
        rb[i] = std::pow(1.0f - saturate(P.brightFall), (float)i) * P.brightness * rfog[i] * on;
        rT[i] = saturate(traceT * (1.0f + 0.25f * (float)(nRings - 1)) - 0.25f * (float)i);
        rdof[i] = P.dof * std::fabs(rz[i] - P.focusZ) * 0.012f;
        const float reach = rw[i] + rdof[i] + haloR * 5.0f + 2.0f;
        rLo = std::min(rLo, rr[i] - reach); rHi = std::max(rHi, rr[i] + reach);
    }
    float inCol[3];
    for (int c = 0; c < 3; ++c) inCol[c] = lerpf(P.innerCol[c], P.floodCol[c], 0.15f * ign);
    // At the ignite the whole contour is already alight, soft and in the flood
    // hue, before the bright line has been written round it.
    const float ghost = ign * saturate(P.overdrive * 0.5f) * 0.7f;

    /* ---- figure treatment (in place) + inner line plane ---- */
    Plane IL; IL.init(w, h);
    {
        const float duo = saturate(P.duotone) * fx;
        const float fld = saturate(std::max(P.flood * fx, P.igniteFlood * ign));
        const float htOp = P.halftone ? saturate(P.htOpacity) * fx : 0.0f;
        const float ca = std::cos(P.htAngle), sa = std::sin(P.htAngle);
        const float pitch = std::max(2.0f, P.htPitch);
        const float sens = saturate(P.innerSens);
        const float eThr = 0.16f * (1.0f - sens) * (1.0f - sens) + 0.006f;
        const bool innerOn = P.inner && on > 0.0f;
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            float* r = fr.row(y); float* g = fg.row(y); float* b = fb.row(y); float* a = fa.row(y);
            const float* m = M.row(y); const float* tn = tone.row(y);
            const float* ed = edge.row(y); const float* sdr = sd.row(y);
            float* il = IL.row(y);
            for (int x = 0; x < w; ++x) {
                float av = a[x];
                if (av <= 0.0f) continue;
                if (keyed) {
                    const float fm = smoothstepf(thr - 0.06f, thr + 0.06f, m[x]);
                    r[x] *= fm; g[x] *= fm; b[x] *= fm; av *= fm; a[x] = av;
                    if (av <= 0.0005f) { r[x] = g[x] = b[x] = a[x] = 0.0f; continue; }
                }
                const float ia = 1.0f / av;
                float cr = r[x] * ia, cg = g[x] * ia, cb = b[x] * ia;
                const float lum = saturate(0.299f * cr + 0.587f * cg + 0.114f * cb);
                if (duo > 0.0f) {
                    cr = lerpf(cr, lerpf(P.shadowCol[0], P.highCol[0], lum), duo);
                    cg = lerpf(cg, lerpf(P.shadowCol[1], P.highCol[1], lum), duo);
                    cb = lerpf(cb, lerpf(P.shadowCol[2], P.highCol[2], lum), duo);
                }
                if (fld > 0.0f) {
                    const float k = 0.22f + 1.15f * lum;
                    // the brightest tones keep a little white so a flooded
                    // figure still has a hot spot
                    const float wh = smoothstepf(0.7f, 1.0f, lum) * 0.6f;
                    cr = lerpf(cr, saturate(P.floodCol[0] * k + wh), fld);
                    cg = lerpf(cg, saturate(P.floodCol[1] * k + wh), fld);
                    cb = lerpf(cb, saturate(P.floodCol[2] * k + wh), fld);
                }
                const float t = tn[x];
                if (htOp > 0.0f) {
                    float wgt = smoothstepf(P.htLo - 0.05f, P.htLo + 0.05f, t);
                    if (P.htHi < 0.995f) wgt *= smoothstepf(P.htHi + 0.05f, P.htHi - 0.05f, t);
                    if (wgt > 0.01f) {
                        const float X = (float)(x - orgX), Y = (float)(y - orgY);
                        const float gx = fractf((X * ca + Y * sa) / pitch) - 0.5f;
                        const float gy = fractf((-X * sa + Y * ca) / pitch) - 0.5f;
                        const float dc = pitch * std::sqrt(gx * gx + gy * gy);
                        const float rad = pitch * 0.5f * saturate(P.htSize) * wgt;
                        if (rad > 0.3f) {
                            const float dot = smoothstepf(rad + 0.6f, rad - 0.6f, dc) * htOp;
                            cr = lerpf(cr, P.htCol[0], dot);
                            cg = lerpf(cg, P.htCol[1], dot);
                            cb = lerpf(cb, P.htCol[2], dot);
                        }
                    }
                }
                r[x] = cr * av; g[x] = cg * av; b[x] = cb * av;

                if (innerOn) {
                    float v = smoothstepf(eThr, eThr * 1.9f, ed[x]);
                    if (v > 0.003f) {
                        v *= smoothstepf(P.innerToneHi + 0.08f, P.innerToneHi - 0.02f, t);
                        v *= smoothstepf(P.innerInset, P.innerInset + 2.0f * px1, -sdr[x]) * av;
                        const int li = loopF[(size_t)y * w + x];
                        if (v > 0.003f && li >= 0 && li < nLoops) {
                            const NtFlow F = ntFlow(P, C.loops[(size_t)li], li,
                                                    arcF.v[(size_t)y * w + x], 0, traceT);
                            v *= std::max(F.vis, ghost) * lerpf(1.0f, F.e, 0.6f);
                        }
                        il[x] = v * on * P.brightness;
                    }
                }
            }
        }
    }

    /* ---- backdrop: blurred half-res copy ---- */
    const bool ownBd = !Lb.ok() && source != NT_SRC_ALPHA && hasSrc;
    const NtLayer& Lbd = Lb.ok() ? Lb : Ls;
    const bool hasBd = !P.neonOnly && (Lb.ok() || ownBd);
    const bool bdBlurOn = hasBd && P.bdBlur * fx >= 0.75f;
    Plane hbR, hbG, hbB, hbA;
    if (bdBlurOn) {
        const int w2 = (w + 1) / 2, h2 = (h + 1) / 2;
        hbR.init(w2, h2); hbG.init(w2, h2); hbB.init(w2, h2); hbA.init(w2, h2);
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h2; ++y) {
            for (int x = 0; x < w2; ++x) {
                float o[4];
                Lbd.tap((float)x * 2.0f + 0.5f, (float)y * 2.0f + 0.5f, o);
                const size_t k = (size_t)y * w2 + x;
                hbR.v[k] = o[0]; hbG.v[k] = o[1]; hbB.v[k] = o[2]; hbA.v[k] = o[3];
            }
        }
        const float sig = std::max(0.5f, P.bdBlur * 0.5f);
        blurPlane(hbR, sig); blurPlane(hbG, sig); blurPlane(hbB, sig); blurPlane(hbA, sig);
    }

    /* ---- glow plate: the silhouette, quarter-res and very soft ---- */
    const float plateAmt = P.plate * on * smoothstepf(0.0f, 1.0f, traceT)
                         * (1.0f + 0.5f * P.overdrive * ign)
                         * (0.92f + 0.08f * std::sin(P.time * 2.3f))
                         * std::exp(-P.fog * std::max(0.0f, P.plateZ) / (2800.0f * px1));
    Plane plateQ;
    const bool plateOn = plateAmt > 0.004f && P.plateSize > 0.5f;
    if (plateOn) {
        Plane half, mk; mk.init(w, h);
        for (size_t k = 0; k < N; ++k) mk.v[k] = inside[k] ? 1.0f : 0.0f;
        ntHalf(mk, half); ntHalf(half, plateQ);
        blurPlane(plateQ, std::max(0.5f, P.plateSize * 0.25f));
    }

    NtWarp W; W.setup(P.cam, P.figureFollows, w, h);

    /* ---- one ring at one pixel ---- */
    auto ringAdd = [&](int i, float x, float y, float sdHere, size_t kHere,
                       float& er, float& eg, float& eb) {
        float sdv; int li; float arc;
        if (W.identity) {
            sdv = sdHere; li = loopF[kHere]; arc = arcF.v[kHere];
        } else {
            float u, v;
            if (!W.rest(rz[i], x, y, u, v)) return;
            if (u < 0.0f || v < 0.0f || u > (float)(w - 1) || v > (float)(h - 1)) return;
            sdv = ntTapClamp(sd, u, v);
            const size_t k = (size_t)(int)(v + 0.5f) * w + (size_t)(int)(u + 0.5f);
            li = loopF[k]; arc = arcF.v[k];
        }
        const float dd = std::fabs(sdv - rr[i]);
        const float half = rw[i], bl = rdof[i];
        if (dd > half + bl + haloR * 5.0f + 2.0f) return;
        if (li < 0 || li >= nLoops) return;
        const NtFlow F = ntFlow(P, C.loops[(size_t)li], li, arc, i, rT[i]);
        const float vis = std::max(F.vis, ghost);
        if (vis <= 0.002f) return;
        const float soft = 0.75f + bl;
        const float focus = half / (half + bl);                 // defocus spreads, it does not add
        const float body = smoothstepf(half + soft, std::max(0.0f, half - soft), dd) * focus;
        const float ch = half * saturate(P.core);
        const float cor = ch > 0.05f
            ? smoothstepf(ch + 0.6f + bl, std::max(0.0f, ch - 0.6f) - bl * 0.5f, dd) * focus : 0.0f;
        const float halo = std::exp(-std::max(0.0f, dd - half) / (haloR + bl)) * 0.5f;
        const float val = (F.e * (1.0f + P.headGlow * F.head)) * vis * rb[i];
        const float hot = cor * 0.9f + saturate(F.head) * 0.5f * body;
        er += val * (lerpf(rc[i][0], 1.0f, saturate(hot)) * body + rc[i][0] * halo);
        eg += val * (lerpf(rc[i][1], 1.0f, saturate(hot)) * body + rc[i][1] * halo);
        eb += val * (lerpf(rc[i][2], 1.0f, saturate(hot)) * body + rc[i][2] * halo);
    };

    /* ---- composite, back to front ---- */
    Plane ER, EG, EB;
    ER.init(w, h); EG.init(w, h); EB.init(w, h);
    const float dim = saturate(P.bdDim) * fx, tint = saturate(P.bdTint) * fx;
    const float scrim = P.neonOnly ? 0.0f : saturate(P.scrim) * fx;
    const float tmax = std::max(0.05f, std::max(P.bdTintCol[0], std::max(P.bdTintCol[1], P.bdTintCol[2])));
    const bool live = !W.identity;

#pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < h; ++y) {
        float* oR = R.row(y); float* oG = G.row(y); float* oB = B.row(y); float* oA = A.row(y);
        float* eR = ER.row(y); float* eG = EG.row(y); float* eB = EB.row(y);
        const float* sdr = sd.row(y);
        for (int x = 0; x < w; ++x) {
            const size_t k = (size_t)y * w + x;
            const float fxp = (float)x, fyp = (float)y;

            /* far: backdrop */
            float br = 0, bg = 0, bb = 0, ba = 0;
            if (hasBd) {
                float u = fxp, v = fyp;
                if (!live || W.rest(P.backdropZ, fxp, fyp, u, v)) {
                    float o[4]; Lbd.tap(u, v, o);
                    if (bdBlurOn) {
                        const float hu = (u + 0.5f) * 0.5f - 0.5f, hv = (v + 0.5f) * 0.5f - 0.5f;
                        const bool inb = u > -1.0f && v > -1.0f && u < (float)w && v < (float)h;
                        if (inb) {
                            o[0] = lerpf(o[0], ntTapClamp(hbR, hu, hv), fx);
                            o[1] = lerpf(o[1], ntTapClamp(hbG, hu, hv), fx);
                            o[2] = lerpf(o[2], ntTapClamp(hbB, hu, hv), fx);
                            o[3] = lerpf(o[3], ntTapClamp(hbA, hu, hv), fx);
                        }
                    }
                    br = o[0]; bg = o[1]; bb = o[2]; ba = o[3];
                    if (tint > 0.0f) {
                        const float l = (0.299f * br + 0.587f * bg + 0.114f * bb) / tmax;
                        br = lerpf(br, l * P.bdTintCol[0], tint);
                        bg = lerpf(bg, l * P.bdTintCol[1], tint);
                        bb = lerpf(bb, l * P.bdTintCol[2], tint);
                    }
                    const float dk = 1.0f - dim;
                    br *= dk; bg *= dk; bb *= dk;
                }
            }
            if (scrim > 0.0f) {
                br = br * (1.0f - scrim) + P.bdTintCol[0] * 0.25f * scrim;
                bg = bg * (1.0f - scrim) + P.bdTintCol[1] * 0.25f * scrim;
                bb = bb * (1.0f - scrim) + P.bdTintCol[2] * 0.25f * scrim;
                ba = ba + scrim * (1.0f - ba);
            }

            /* far: glow plate */
            float er = 0, eg = 0, eb = 0;
            if (plateOn) {
                float u = fxp, v = fyp;
                if (!live || W.rest(P.plateZ, fxp, fyp, u, v)) {
                    const float gq = ntTapClamp(plateQ, (u + 0.5f) * 0.25f - 0.5f, (v + 0.5f) * 0.25f - 0.5f);
                    const bool inb = u > -1.0f && v > -1.0f && u < (float)w && v < (float)h;
                    const float pv = inb ? gq * plateAmt : 0.0f;
                    er += P.plateCol[0] * pv; eg += P.plateCol[1] * pv; eb += P.plateCol[2] * pv;
                }
            }

            /* mid: rings behind the figure */
            const float sdHere = sdr[x];
            const bool near0 = live || (sdHere >= rLo && sdHere <= rHi);
            if (near0)
                for (int i = nRings - 1; i >= 0; --i)
                    if (rz[i] >= 0.0f) ringAdd(i, fxp, fyp, sdHere, k, er, eg, eb);

            /* the figure plane */
            float pr, pg, pb, pa, il;
            {
                float u = fxp, v = fyp;
                if (!live || !P.figureFollows) {
                    pr = fr.v[k]; pg = fg.v[k]; pb = fb.v[k]; pa = fa.v[k]; il = IL.v[k];
                } else if (W.rest(0.0f, fxp, fyp, u, v)) {
                    pr = ntTapZero(fr, u, v); pg = ntTapZero(fg, u, v); pb = ntTapZero(fb, u, v);
                    pa = ntTapZero(fa, u, v); il = ntTapZero(IL, u, v);
                } else { pr = pg = pb = pa = il = 0.0f; }
            }
            const float keep = 1.0f - saturate(pa);
            er *= keep; eg *= keep; eb *= keep;

            /* inner lines + rings in front of the figure */
            if (il > 0.002f) {
                const float hot = saturate(il - 0.75f) * 1.2f;
                er += inCol[0] * il + hot; eg += inCol[1] * il + hot; eb += inCol[2] * il + hot;
            }
            if (near0)
                for (int i = nRings - 1; i >= 0; --i)
                    if (rz[i] < 0.0f) ringAdd(i, fxp, fyp, sdHere, k, er, eg, eb);

            const float ea = saturate(std::max(er, std::max(eg, eb)));
            eR[x] = er; eG[x] = eg; eB[x] = eb;
            if (P.neonOnly) {
                oR[x] = er; oG[x] = eg; oB[x] = eb; oA[x] = ea;
            } else {
                oR[x] = br * keep + pr + er;
                oG[x] = bg * keep + pg + eg;
                oB[x] = bb * keep + pb + eb;
                const float base = pa + ba * keep;
                oA[x] = 1.0f - (1.0f - saturate(base)) * (1.0f - ea);
            }
        }
    }

    /* ---- near: sparks shed from the line ---- */
    const int nEdges = (int)C.px.size();
    if (P.sparks > 0 && nEdges > 0 && on > 0.0f) {
        const int ns = std::min(600, P.sparks);
        const float life = std::max(0.1f, P.sparkLife);
        for (int i = 0; i < ns; ++i) {
            const uint32_t s0 = P.seed * 2654435761u + (uint32_t)i * 40503u;
            const float cyc = P.time / life + hash1(s0 + 1u) + 8.0f;
            const float age = fractf(cyc);
            const uint32_t gen = (uint32_t)(int)std::floor(cyc);
            const uint32_t s = s0 + gen * 7477u;
            const float h1 = hash1(s + 2u), h2 = hash1(s + 3u), h3 = hash1(s + 4u), h4 = hash1(s + 5u);
            const int e = std::min(nEdges - 1, (int)(h1 * (float)nEdges));
            const int li = C.loopOf[(size_t)e];
            const NtFlow F = ntFlow(P, C.loops[(size_t)li], li, C.arc[(size_t)e], 0, nRings > 0 ? rT[0] : traceT);
            if (F.vis <= 0.01f) continue;
            const float nx = C.nx[(size_t)e], ny = C.ny[(size_t)e];
            const float out = std::max(0.0f, P.offset) + P.sparkTravel * age * (0.35f + 0.65f * h2);
            const float wob = std::sin(age * 7.0f + h3 * 6.28f) * P.sparkTravel * 0.10f * age;
            float bx = C.px[(size_t)e] + nx * out - ny * wob;
            float by = C.py[(size_t)e] + ny * out + nx * wob - P.sparkTravel * 0.45f * age * age;
            const float z = P.sparkZ * (0.15f + 0.85f * h4) * (0.25f + 0.75f * age);
            float rad = std::max(0.3f, P.sparkSize * (0.5f + h3) * (1.0f - 0.5f * age));
            if (!W.identity) {
                float wpp = 1.0f;
                const V3 wp = g3Anchor(W.cam, bx, by, z, &wpp);
                const P3 sp = g3Project(W.cam, wp);
                if (!sp.ok) continue;
                bx = sp.x; by = sp.y; rad *= wpp * sp.scale;
                if (!W.follow) {
                    float u, v;
                    if (!W.plane(0.0f, bx, by, u, v)) continue;
                    bx = u; by = v;
                }
            }
            const float blur = P.dof * std::fabs(z - P.focusZ) * 0.012f;
            const float rr2 = std::max(0.7f, rad + blur);
            const float twinkle = 0.65f + 0.35f * std::sin(P.time * (9.0f + 9.0f * h2) + h1 * 40.0f);
            const float al = std::pow(std::sin(age * kPI), 0.7f) * twinkle * F.vis * on
                           * P.brightness * (rad * rad) / (rr2 * rr2) * 1.6f;
            if (al <= 0.004f) continue;
            const int xa = std::max(0, (int)std::floor(bx - rr2 - 1.0f));
            const int xb = std::min(w - 1, (int)std::ceil(bx + rr2 + 1.0f));
            const int ya = std::max(0, (int)std::floor(by - rr2 - 1.0f));
            const int yb = std::min(h - 1, (int)std::ceil(by + rr2 + 1.0f));
            const float ir2 = 1.0f / (rr2 * rr2);
            for (int y = ya; y <= yb; ++y) {
                for (int x = xa; x <= xb; ++x) {
                    const float dx = (float)x - bx, dy = (float)y - by;
                    const float d2 = (dx * dx + dy * dy) * ir2;
                    if (d2 >= 1.0f) continue;
                    const float kq = (1.0f - d2) * (1.0f - d2) * al;      // reaches zero at the rim
                    const size_t k = (size_t)y * w + x;
                    const float cr = lerpf(P.sparkCol[0], 1.0f, saturate(kq - 0.6f)) * kq;
                    const float cg = lerpf(P.sparkCol[1], 1.0f, saturate(kq - 0.6f)) * kq;
                    const float cb = lerpf(P.sparkCol[2], 1.0f, saturate(kq - 0.6f)) * kq;
                    R.v[k] += cr; G.v[k] += cg; B.v[k] += cb;
                    ER.v[k] += cr; EG.v[k] += cg; EB.v[k] += cb;
                    A.v[k] = 1.0f - (1.0f - saturate(A.v[k])) * (1.0f - saturate(kq));
                }
            }
        }
    }

    /* ---- bloom: two scales of everything that emits ---- */
    const float bloomAmt = P.bloom * (1.0f + 0.6f * P.overdrive * ign);
    if (bloomAmt > 0.01f && P.bloomRadius >= 1.0f && on > 0.0f) {
        const float rad = P.bloomRadius * (1.0f + 0.5f * P.overdrive * ign);
        Plane h1R, h1G, h1B, h2R, h2G, h2B;
        ntHalf(ER, h1R); ntHalf(EG, h1G); ntHalf(EB, h1B);
        ntHalf(h1R, h2R); ntHalf(h1G, h2G); ntHalf(h1B, h2B);
        const float s1 = std::max(0.5f, rad * 0.5f * 0.45f);
        const float s2 = std::max(0.5f, rad * 0.25f * 1.5f);
        blurPlane(h1R, s1); blurPlane(h1G, s1); blurPlane(h1B, s1);
        blurPlane(h2R, s2); blurPlane(h2G, s2); blurPlane(h2B, s2);
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            float* oR = R.row(y); float* oG = G.row(y); float* oB = B.row(y); float* oA = A.row(y);
            const float hy = ((float)y + 0.5f) * 0.5f - 0.5f, qy = ((float)y + 0.5f) * 0.25f - 0.5f;
            for (int x = 0; x < w; ++x) {
                const float hx = ((float)x + 0.5f) * 0.5f - 0.5f, qx = ((float)x + 0.5f) * 0.25f - 0.5f;
                const float gr = (ntTapClamp(h1R, hx, hy) * 0.9f + ntTapClamp(h2R, qx, qy) * 0.8f) * bloomAmt;
                const float gg = (ntTapClamp(h1G, hx, hy) * 0.9f + ntTapClamp(h2G, qx, qy) * 0.8f) * bloomAmt;
                const float gb = (ntTapClamp(h1B, hx, hy) * 0.9f + ntTapClamp(h2B, qx, qy) * 0.8f) * bloomAmt;
                oR[x] = 1.0f - (1.0f - saturate(oR[x])) * (1.0f - saturate(gr));
                oG[x] = 1.0f - (1.0f - saturate(oG[x])) * (1.0f - saturate(gg));
                oB[x] = 1.0f - (1.0f - saturate(oB[x])) * (1.0f - saturate(gb));
                const float ga = saturate(std::max(gr, std::max(gg, gb)));
                oA[x] = 1.0f - (1.0f - saturate(oA[x])) * (1.0f - ga);
            }
        }
    }

    /* ---- premultiplied result must not exceed its alpha ---- */
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        float* oR = R.row(y); float* oG = G.row(y); float* oB = B.row(y); float* oA = A.row(y);
        for (int x = 0; x < w; ++x) {
            const float a = saturate(oA[x]);
            oA[x] = a;
            oR[x] = clampf(oR[x], 0.0f, a); oG[x] = clampf(oG[x], 0.0f, a); oB[x] = clampf(oB[x], 0.0f, a);
        }
    }
}

// Write premultiplied planes straight to the output world (every pixel).
inline void neonTraceWrite(Img& dst, int w, int h, const Plane& R, const Plane& G,
                           const Plane& B, const Plane& A) {
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        PF_Pixel* dp = dst.row(y);
        const float* r = R.row(y); const float* g = G.row(y);
        const float* b = B.row(y); const float* a = A.row(y);
        for (int x = 0; x < w; ++x) {
            dp[x].alpha = to8(a[x]); dp[x].red = to8(r[x]);
            dp[x].green = to8(g[x]); dp[x].blue = to8(b[x]);
        }
    }
}

} // namespace ztfx

#endif // ZTFX_NEONTRACE_H
