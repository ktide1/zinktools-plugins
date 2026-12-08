/*
 * ZTFX_Common.h — shared framework for the ZT UfoFX plugin suite.
 *
 * All plugins are 8-bpc CPU effects (AE adapts deep-color projects for us,
 * same approach as AnimeAutoCelShader). Shared here:
 *   - pixel/world access helpers (ARGB PF_Pixel)
 *   - float planes + fast separable box-triple gaussian blur
 *   - blend modes (add / screen / multiply / overlay)
 *   - color ramps (elemental gradient maps)
 *   - hash / value noise for procedural FX
 *   - bilinear sampling for warps
 */

#pragma once

#include "AEConfig.h"
#include "entry.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_Macros.h"
#include "Param_Utils.h"
#include "String_Utils.h"

/* PF_DEF_NAME aliases PF_ParamDef's display-name buffer. Newer SDKs rename the
 * underlying member to name_do_not_use_directly and provide this macro; SDKs
 * predating that rename have the member as plain `name` and no macro at all, so
 * anything using it fails to compile. ZT_Flutter was the only casualty on the
 * 2023-era SDK during the macOS port. Defining it only when absent keeps both
 * eras building from one source. */
/* HOST DETECTION -- 'PrMr' is the four-character code After Effects reports in
 * in_data->appl_id when one of these effects is running inside Premiere Pro
 * rather than AE. Premiere hosts AE effects but provides none of the AEGP
 * suites, so the camera / stream / layer paths must bail out there.
 *
 * We define our own rather than using the SDK's kAppID_Premiere, which is an
 * ENUM and only exists in newer headers. A `#ifndef kAppID_Premiere` shim
 * cannot work: #ifndef does not see an enum, so on a current SDK the macro
 * would fire and rewrite the enum's own declaration into 'PrMr' = 'PrMr'.
 * The code itself has been stable for two decades, so hard-coding it here is
 * safer than depending on which SDK era is installed. */
#define ZT_APPID_PREMIERE 'PrMr'

#ifndef PF_DEF_NAME
#define PF_DEF_NAME name
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "ZTFX_License.h"

namespace ztfx {

// ---------------------------------------------------------------- math ----
constexpr float kPI = 3.14159265358979f;

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
inline float saturate(float v) { return clampf(v, 0.0f, 1.0f); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstepf(float e0, float e1, float x) {
    if (e0 == e1) return x < e0 ? 0.0f : 1.0f;
    float t = saturate((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}
inline float fractf(float v) { return v - std::floor(v); }

// Deterministic hash → [0,1)
inline float hash1(uint32_t n) {
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n = n ^ (n >> 4);
    n *= 0x27d4eb2du;
    n = n ^ (n >> 15);
    return (n & 0x00FFFFFFu) / 16777216.0f;
}
inline float hash2(uint32_t a, uint32_t b) { return hash1(a * 1664525u + b * 1013904223u); }

// 1D value noise (smooth) — t in arbitrary units
inline float vnoise1(float t, uint32_t seed) {
    float i = std::floor(t);
    float f = t - i;
    float a = hash2((uint32_t)(int32_t)i, seed);
    float b = hash2((uint32_t)(int32_t)i + 1u, seed);
    float u = f * f * (3.0f - 2.0f * f);
    return lerpf(a, b, u);
}

// 2D value noise
inline float vnoise2(float x, float y, uint32_t seed) {
    float xi = std::floor(x), yi = std::floor(y);
    float xf = x - xi, yf = y - yi;
    uint32_t X = (uint32_t)(int32_t)xi, Y = (uint32_t)(int32_t)yi;
    float a = hash2(X + Y * 57u, seed);
    float b = hash2(X + 1u + Y * 57u, seed);
    float c = hash2(X + (Y + 1u) * 57u, seed);
    float d = hash2(X + 1u + (Y + 1u) * 57u, seed);
    float ux = xf * xf * (3.0f - 2.0f * xf);
    float uy = yf * yf * (3.0f - 2.0f * yf);
    return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy);
}

// fBm, 3 octaves
inline float fbm2(float x, float y, uint32_t seed) {
    return 0.5f * vnoise2(x, y, seed)
         + 0.30f * vnoise2(x * 2.03f, y * 2.03f, seed + 7u)
         + 0.20f * vnoise2(x * 4.07f, y * 4.07f, seed + 31u);
}

// --------------------------------------------------------------- world ----
struct Img {
    PF_Pixel* base = nullptr;
    int w = 0, h = 0;
    int rowbytes = 0;

    void init(PF_LayerDef* world) {
        base = reinterpret_cast<PF_Pixel*>(world->data);
        w = world->width;
        h = world->height;
        rowbytes = world->rowbytes;
    }
    PF_Pixel* row(int y) const {
        return reinterpret_cast<PF_Pixel*>(reinterpret_cast<uint8_t*>(base) + (size_t)y * rowbytes);
    }
    PF_Pixel* px(int x, int y) const { return row(y) + x; }
};

// Bilinear sample, edges clamped. out = {a,r,g,b} in 0..255 floats.
inline void sampleBilinear(const Img& img, float x, float y, float out[4]) {
    x = clampf(x, 0.0f, (float)(img.w - 1));
    y = clampf(y, 0.0f, (float)(img.h - 1));
    int x0 = (int)x, y0 = (int)y;
    int x1 = std::min(x0 + 1, img.w - 1);
    int y1 = std::min(y0 + 1, img.h - 1);
    float fx = x - x0, fy = y - y0;
    const PF_Pixel* p00 = img.px(x0, y0);
    const PF_Pixel* p10 = img.px(x1, y0);
    const PF_Pixel* p01 = img.px(x0, y1);
    const PF_Pixel* p11 = img.px(x1, y1);
    float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy);
    float w01 = (1 - fx) * fy, w11 = fx * fy;
    out[0] = p00->alpha * w00 + p10->alpha * w10 + p01->alpha * w01 + p11->alpha * w11;
    out[1] = p00->red   * w00 + p10->red   * w10 + p01->red   * w01 + p11->red   * w11;
    out[2] = p00->green * w00 + p10->green * w10 + p01->green * w01 + p11->green * w11;
    out[3] = p00->blue  * w00 + p10->blue  * w10 + p01->blue  * w01 + p11->blue  * w11;
}

// --------------------------------------------------------------- plane ----
struct Plane {
    std::vector<float> v;
    int w = 0, h = 0;
    void init(int W, int H) { w = W; h = H; v.assign((size_t)W * H, 0.0f); }
    float* row(int y) { return v.data() + (size_t)y * w; }
    const float* row(int y) const { return v.data() + (size_t)y * w; }
    float at(int x, int y) const { return v[(size_t)y * w + x]; }
    float& at(int x, int y) { return v[(size_t)y * w + x]; }
};

// Horizontal box blur (radius r, running sum)
inline void boxBlurH(Plane& p, int r) {
    if (r < 1 || p.w <= 0 || p.h <= 0) return;
    std::vector<float> tmp((size_t)p.w);
    float inv = 1.0f / (2 * r + 1);
    const int lastX = p.w - 1;
    for (int y = 0; y < p.h; ++y) {
        float* rowp = p.row(y);
        float sum = 0;
        // Priming the running sum by walking i from -r to +r is O(r), and r is
        // user-driven: a 6-pass bloom stack with a wide first radius asks for
        // radii in the MILLIONS, and every one of those indices past an edge
        // just re-reads the same pixel. That priming loop, not the blur, is
        // what hangs After Effects. Past the edge the repeats collapse into two
        // multiplies. Inside the normal range the original accumulation order
        // is kept so no existing baseline shifts by an ulp.
        if (r <= lastX) {
            for (int i = -r; i <= r; ++i) {
                int xi = std::min(std::max(i, 0), lastX);
                sum += rowp[xi];
            }
        } else {
            sum = rowp[0] * (float)r + rowp[lastX] * (float)(r - lastX);
            for (int i = 0; i <= lastX; ++i) sum += rowp[i];
        }
        for (int x = 0; x < p.w; ++x) {
            tmp[x] = sum * inv;
            int xAdd = std::min(x + r + 1, p.w - 1);
            int xSub = std::max(x - r, 0);
            sum += rowp[xAdd] - rowp[xSub];
        }
        std::memcpy(rowp, tmp.data(), sizeof(float) * p.w);
    }
}

// Vertical box blur, processed in cache-line-wide column strips.
//
// The obvious version walks one column at a time, but the plane is row-major:
// stepping in y jumps a whole row (15 KB at 4K), so every access pulls a fresh
// 64-byte cache line and uses 4 bytes of it. A 4K float plane is ~32 MB, past
// any L3, so that streams the entire plane from RAM at miss latency on each of
// the three blur passes.
//
// Running 16 columns abreast (16 floats = one 64-byte line) uses every line it
// fetches. The arithmetic is identical to the scalar version -- same running
// sum, same edge clamping -- so results are bit-for-bit unchanged.
inline void boxBlurV(Plane& p, int r) {
    if (r < 1 || p.w <= 0 || p.h <= 0) return;
    constexpr int NB = 16;
    const float inv = 1.0f / (2 * r + 1);
    const int lastY = p.h - 1;
    std::vector<float> sum(NB), tmp((size_t)p.h * NB);

    for (int x0 = 0; x0 < p.w; x0 += NB) {
        const int nb = std::min(NB, p.w - x0);

        // Same O(r) priming trap as boxBlurH -- see the comment there.
        if (r <= lastY) {
            for (int c = 0; c < nb; ++c) sum[c] = 0.0f;
            for (int i = -r; i <= r; ++i) {
                const float* rp = p.row(std::min(std::max(i, 0), lastY)) + x0;
                for (int c = 0; c < nb; ++c) sum[c] += rp[c];
            }
        } else {
            const float* rTop = p.row(0) + x0;
            const float* rBot = p.row(lastY) + x0;
            const float wBot = (float)(r - lastY);
            for (int c = 0; c < nb; ++c) sum[c] = rTop[c] * (float)r + rBot[c] * wBot;
            for (int i = 0; i <= lastY; ++i) {
                const float* rp = p.row(i) + x0;
                for (int c = 0; c < nb; ++c) sum[c] += rp[c];
            }
        }

        for (int y = 0; y < p.h; ++y) {
            float* tp = &tmp[(size_t)y * NB];
            const float* ra = p.row(std::min(y + r + 1, p.h - 1)) + x0;
            const float* rs = p.row(std::max(y - r, 0)) + x0;
            for (int c = 0; c < nb; ++c) {
                tp[c] = sum[c] * inv;
                sum[c] += ra[c] - rs[c];
            }
        }

        for (int y = 0; y < p.h; ++y) {
            float* rowp = p.row(y) + x0;
            const float* tp = &tmp[(size_t)y * NB];
            for (int c = 0; c < nb; ++c) rowp[c] = tp[c];
        }
    }
}

// Gaussian approximation: 3 box passes. sigma in pixels.
inline void blurPlane(Plane& p, float sigma) {
    if (sigma < 0.5f || !(sigma == sigma)) return;   // NaN sigma would blur nothing sanely
    // A radius wider than the plane is already "average the whole plane"; the
    // box passes handle that correctly and cheaply now, but the float->int cast
    // below is undefined once sigma leaves int range, so bound it here.
    const float maxSigma = (float)(std::max(p.w, p.h) + 1);
    if (sigma > maxSigma) sigma = maxSigma;
    // ideal box width from sigma (Kovesi)
    float wIdeal = std::sqrt(12.0f * sigma * sigma / 3.0f + 1.0f);
    int r = (int)((wIdeal - 1.0f) * 0.5f);
    if (r < 1) r = 1;
    for (int i = 0; i < 3; ++i) { boxBlurH(p, r); boxBlurV(p, r); }
}

// --------------------------------------------------------------- blend ----
enum BlendMode { BLEND_ADD = 1, BLEND_SCREEN, BLEND_MULTIPLY, BLEND_OVERLAY, BLEND_NORMAL };

// a = base, b = blend layer, both 0..1
inline float blendChannel(float a, float b, int mode) {
    switch (mode) {
        case BLEND_ADD:      return a + b;
        case BLEND_SCREEN:   return 1.0f - (1.0f - a) * (1.0f - b);
        case BLEND_MULTIPLY: return a * b;
        case BLEND_OVERLAY:  return a < 0.5f ? 2.0f * a * b : 1.0f - 2.0f * (1.0f - a) * (1.0f - b);
        case BLEND_NORMAL:
        default:             return b;
    }
}

// ---------------------------------------------------------------- ramp ----
struct RampStop { float t, r, g, b; };

inline void sampleRamp(const RampStop* stops, int n, float t, float& r, float& g, float& b) {
    t = saturate(t);
    if (t <= stops[0].t) { r = stops[0].r; g = stops[0].g; b = stops[0].b; return; }
    for (int i = 1; i < n; ++i) {
        if (t <= stops[i].t) {
            float u = (t - stops[i - 1].t) / (stops[i].t - stops[i - 1].t);
            r = lerpf(stops[i - 1].r, stops[i].r, u);
            g = lerpf(stops[i - 1].g, stops[i].g, u);
            b = lerpf(stops[i - 1].b, stops[i].b, u);
            return;
        }
    }
    r = stops[n - 1].r; g = stops[n - 1].g; b = stops[n - 1].b;
}

// Elemental gradient maps (dark → hot). Values 0..1, ufotable-flavored.
enum Element { ELEM_CUSTOM = 1, ELEM_FIRE, ELEM_WATER, ELEM_ICE, ELEM_LIGHTNING, ELEM_DARK };

inline const RampStop* elementRamp(int elem, int& count) {
    static const RampStop fire[] = {
        {0.00f, 0.05f, 0.00f, 0.02f},   // near-black maroon
        {0.25f, 0.55f, 0.02f, 0.02f},   // deep red
        {0.50f, 0.93f, 0.16f, 0.05f},   // ufotable red-orange
        {0.75f, 1.00f, 0.62f, 0.10f},   // orange-yellow
        {0.90f, 1.00f, 0.92f, 0.55f},   // pale yellow core
        {1.00f, 1.00f, 1.00f, 0.92f},   // near-white
    };
    static const RampStop water[] = {
        {0.00f, 0.01f, 0.03f, 0.12f},
        {0.30f, 0.02f, 0.18f, 0.45f},
        {0.55f, 0.05f, 0.45f, 0.85f},   // Type-Moon blue
        {0.80f, 0.45f, 0.80f, 1.00f},
        {1.00f, 0.92f, 0.99f, 1.00f},
    };
    static const RampStop ice[] = {
        {0.00f, 0.04f, 0.08f, 0.16f},
        {0.35f, 0.15f, 0.35f, 0.55f},
        {0.65f, 0.45f, 0.75f, 0.92f},
        {0.85f, 0.75f, 0.93f, 1.00f},
        {1.00f, 0.98f, 1.00f, 1.00f},
    };
    static const RampStop lightning[] = {
        {0.00f, 0.05f, 0.02f, 0.12f},
        {0.35f, 0.25f, 0.10f, 0.55f},
        {0.60f, 0.55f, 0.35f, 0.95f},
        {0.82f, 0.90f, 0.85f, 0.45f},   // electric yellow flash
        {1.00f, 1.00f, 1.00f, 0.95f},
    };
    static const RampStop dark[] = {
        {0.00f, 0.00f, 0.00f, 0.00f},
        {0.40f, 0.15f, 0.02f, 0.22f},
        {0.70f, 0.45f, 0.08f, 0.55f},   // sinister purple
        {0.90f, 0.85f, 0.25f, 0.85f},
        {1.00f, 1.00f, 0.75f, 1.00f},
    };
    switch (elem) {
        case ELEM_FIRE:      count = 6; return fire;
        case ELEM_WATER:     count = 5; return water;
        case ELEM_ICE:       count = 5; return ice;
        case ELEM_LIGHTNING: count = 5; return lightning;
        case ELEM_DARK:      count = 5; return dark;
        default:             count = 0; return nullptr;
    }
}

// ------------------------------------------------------------- helpers ----
inline float luma255(const PF_Pixel* p) {
    return (0.299f * p->red + 0.587f * p->green + 0.114f * p->blue);
}

inline uint8_t to8(float v01) {
    return (uint8_t)(saturate(v01) * 255.0f + 0.5f);
}

// Same job for values already on the 0..255 scale. Passing a 0..255 value to
// to8() saturates anything above 1.0 straight to white, which looks like a
// blown-out render rather than an obvious bug — use this when the maths is
// already in channel units.
inline uint8_t to8x(float v255) {
    return (uint8_t)(clampf(v255, 0.0f, 255.0f) + 0.5f);
}

// Downsample factor (1.0 at full res, 0.5 at half...)
inline float dsx(const PF_InData* in_data) {
    return in_data->downsample_x.den ? (float)in_data->downsample_x.num / in_data->downsample_x.den : 1.0f;
}
inline float dsy(const PF_InData* in_data) {
    return in_data->downsample_y.den ? (float)in_data->downsample_y.num / in_data->downsample_y.den : 1.0f;
}

/*
 * ACQUIRING A LAYER PARAM.
 *
 * params[id]->u.ld.data is NOT reliably populated for a layer param at render
 * time. When it is null the layer has not been checked in, and reading it as
 * "no layer connected" is silent and total: the plugin falls back to the Auto
 * silhouette, every depth control stops doing anything, and the effect looks
 * exactly as it did before the map was plugged in. That is precisely the bug
 * this suite shipped - the map was connected and never arrived.
 *
 * ZT Depth Keyer has always done it correctly: try the direct pointer, and if
 * it is null CHECK THE PARAM OUT at the current time. Every body plugin now
 * goes through this lease so there is one way to do it and it is the right
 * one. The lease must be released before Render returns.
 */
struct DepthLease {
    PF_LayerDef* layer = 0;
    PF_ParamDef  checkout;
    bool checkedOut = false;
};

inline void acquireDepthLayer(PF_InData* in_data, PF_ParamDef* params[],
                              int paramId, DepthLease& lease) {
    lease.layer = 0;
    lease.checkedOut = false;
    if (!in_data || !params || !params[paramId]) return;

    PF_LayerDef* direct = &params[paramId]->u.ld;
    if (direct->data) { lease.layer = direct; return; }

    AEFX_CLR_STRUCT(lease.checkout);
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    if (PF_CHECKOUT_PARAM(in_data, paramId, in_data->current_time, step,
                          in_data->time_scale, &lease.checkout) == PF_Err_NONE) {
        if (lease.checkout.u.ld.data) {
            lease.layer = &lease.checkout.u.ld;
            lease.checkedOut = true;
        } else {
            PF_CHECKIN_PARAM(in_data, &lease.checkout);
        }
    }
}

inline void releaseDepthLayer(PF_InData* in_data, DepthLease& lease) {
    if (lease.checkedOut) PF_CHECKIN_PARAM(in_data, &lease.checkout);
    lease.layer = 0;
    lease.checkedOut = false;
}


/*
 * Fill an empty layer param in place, for the life of the render.
 *
 * Every read site in a plugin already says params[ID]->u.ld; the only thing
 * wrong with them is that AE may not have put anything there. So rather than
 * rewrite dozens of read sites, this checks the layer out and writes it into
 * the param the plugin is about to read, then checks it back in when the
 * render leaves scope - including on an early return, which is why it is a
 * destructor and not a call at the bottom of the function.
 *
 *     ZT_ENSURE_LAYER(in_data, params, MY_MATTE_LAYER);
 *
 * Put one at the top of Render for every layer param other than the input.
 */
struct LayerFill {
    PF_InData* in_data = 0;
    DepthLease lease;
    LayerFill(PF_InData* in, PF_ParamDef* params[], int paramId) : in_data(in) {
        if (!in || !params || !params[paramId]) return;
        if (params[paramId]->u.ld.data) return;          // already checked in
        acquireDepthLayer(in, params, paramId, lease);
        if (lease.layer) params[paramId]->u.ld = *lease.layer;
    }
    ~LayerFill() { releaseDepthLayer(in_data, lease); }
    LayerFill(const LayerFill&);
    LayerFill& operator=(const LayerFill&);
};

#define ZT_ENSURE_LAYER(in_data_, params_, ID) \
    ztfx::LayerFill _ztLayerFill_##ID((in_data_), (params_), (ID))

} // namespace ztfx
