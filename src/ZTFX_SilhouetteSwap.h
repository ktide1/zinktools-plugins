/*
 * ZTFX_SilhouetteSwap.h - the whole of ZT Silhouette Swap: a pose-to-pose
 * transition printed as a bold two-tone poster / anime eyecatch graphic.
 *
 * Shared by ZT_SilhouetteSwap.cpp and tests/silhouetteswap_preview.cpp, so the
 * offline preview runs the very code the plugin runs. Portable C++17, CPU only,
 * no file or network I/O, no state between frames: every frame is a pure
 * function of (the two drawings, the parameters, the frame number). 8 and 16
 * bpc (SwView reads and writes both).
 *
 * HOW IT WORKS
 *
 * 1. Shapes. Each pose's alpha (or, for a layer with no alpha, a key against its
 *    border colour) becomes an exact signed distance field (Felzenszwalb
 *    distance transform, both directions, sub-pixel corrected from the
 *    antialiased alpha). Small enclosed holes in the alpha are filled first (a
 *    silhouette is solid). Its centroid and RMS radius give the figure's place and
 *    size; every size in the look (rim, pattern, slashes, echoes, sun) is a
 *    fraction of that figure size, so the poster reads the same on a 720p
 *    sprite and a 4K cut-out, and at Half resolution.
 *
 * 2. The morph is a real shape morph. Both fields are moved onto a shared,
 *    moving centre and size, and LERPED: the zero level of the blend is one
 *    solid silhouette at every instant that flows from A's outline to B's (a
 *    raised arm shrinks back into the body while the other grows out), never two
 *    ghosts. Mid-move a share of the UNION of the two is mixed in (zero at
 *    both ends), so a limb that moves far is kept as a smear between its two
 *    places instead of shrinking to nothing. Morph Smoothness blends in a blurred copy of each field in the
 *    middle of the move (zero at both ends, so A and B stay exact), which melts
 *    small details so the in-betweens read as one gooey graphic mass. Spin and
 *    Pop rotate / scale the shape around the moving centre on the same eased
 *    curve, landing exactly on B.
 *
 * 3. The poster, from the bottom up, all hard-edged (coverage = saturate(0.5 -
 *    distance), so every edge is crisp and antialiased at any size):
 *      Background colour      floods in behind a wipe: circle iris, diagonal,
 *                             staggered stripes or a radial burst of wedges
 *      Sun                    a big flat disc + thin ring behind the figure
 *      Speed slashes          tapered spear shapes across the frame, redrawn
 *                             every drawing; over the sun they cut through it
 *      Outline echoes         thin outlines of EARLIER drawings of the shape,
 *                             offset to the shadow side (onion skin, print slip)
 *      Silhouette             Colour 1, with a hard offset rim band in Colour 2
 *                             on the light side (the shape shifted toward the
 *                             light: where that copy is outside, it is rim),
 *                             a thin Colour-1 key line outside the rim, and an
 *                             optional halftone / stripe falloff from the rim.
 *    Edge Roughness perturbs every distance (silhouette, wipe, sun, slashes)
 *    with a boiling noise and adds dry-ink speckle: a rubber-stamp print.
 *
 * 4. The move (p = 0 .. 1 over Duration):
 *      0.00-0.15  wipe in: behind the front the frame becomes the poster of A
 *      0.08-0.20  the sun slams in (overshoot); slashes and echoes start
 *      0.26-0.66  the silhouette morphs A -> B (punchy quartic ease, spin, pop,
 *                 one inverted flash drawing at the snap if Flash Frame is on)
 *      0.72-0.86  B fills back to full colour from the rim side, a hard front
 *                 with a Colour-2 scan band leading it
 *      0.74-0.84  the sun pops out
 *      0.84-1.00  the wipe reverses (the iris closes on B) and B is the layer again
 *    Everything is shot on 1s, 2s or 3s at 24 fps, whatever the comp rate.
 *
 * Coordinates: "layer space" is the input layer's pixel grid at the current
 * resolution. Figure-relative sizes need no downsample factor; ds is only used
 * for minimum line widths.
 */

#pragma once
#include "ZTFX_Common.h"
#include "ZTFX_SDF.h"

#include <cfloat>

namespace ztsil {

using namespace ztfx;

enum { SS_PLAY_AUTO = 1, SS_PLAY_PROGRESS, SS_PLAY_LOOP };
enum { SS_PRESET_POSTER = 1, SS_PRESET_NOIR, SS_PRESET_SUNSET, SS_PRESET_NEON, SS_PRESET_EYECATCH, SS_PRESET_STAMP };
constexpr int SS_PRESET_COUNT = 6;
enum { SS_WIPE_PRESET = 1, SS_WIPE_IRIS, SS_WIPE_DIAGONAL, SS_WIPE_STRIPES, SS_WIPE_BURST };
enum { SS_PAT_PRESET = 1, SS_PAT_NONE, SS_PAT_HALFTONE, SS_PAT_STRIPES };
enum { SS_SPIN_PRESET = 1, SS_SPIN_NONE, SS_SPIN_HALF, SS_SPIN_ONE, SS_SPIN_TWO };
enum { SS_SW_PRESET = 1, SS_SW_ON, SS_SW_OFF };
constexpr float SS_ANIM_FPS = 24.0f;    // timing is in frames at 24 fps, whatever the comp rate

// ------------------------------------------------------------------ params
// The default member initialisers ARE the plugin defaults: ParamsSetup reads
// them from a default-constructed SwapParams.
struct SwapParams {
    int   preset = SS_PRESET_POSTER;
    int   play = SS_PLAY_AUTO;
    float progress = 0.5f;          // 0..1 (Play = Progress %)
    float durationFrames = 60.0f;   // frames @24 of the whole transition
    int   heldOn = 2;               // 1, 2 or 3
    float holdFrames = 12.0f;       // frames @24 each pose holds in Loop A-B-A

    bool  customColours = false;    // off: the preset's palette
    float c1[3] = { 26, 22, 30 };   // 0..255, silhouette
    float c2[3] = { 222, 36, 44 };  // rim, pattern, accents
    float bg[3] = { 242, 232, 212 };

    float lightAngle = 315.0f;      // degrees, AE convention (0 = from above, clockwise)
    float rimWidth = 2.5f;          // % of figure height
    int   pattern = SS_PAT_PRESET;
    float patternSize = 1.8f;       // % of figure height (cell pitch)

    int   wipe = SS_WIPE_PRESET;
    float smoothness = 0.25f;       // 0..1
    int   spin = SS_SPIN_PRESET;
    float pop = 1.0f;               // x the preset's pop
    int   flash = SS_SW_PRESET;
    float roughness = 0.0f;         // 0..1 (the preset's roughness is a floor)
    int   seed = 1;

    float slashCount = 10.0f;
    int   sun = SS_SW_PRESET;
    float sunSize = 1.0f;           // x the preset's sun
    float echoes = 2.0f;            // outline echoes

    // test hook (the preview harness only; the plugin never sets it)
    float testForceP = -1.0f;       // >= 0: the transition sits at this progress
};

// ----------------------------------------------------------------- presets
struct SwPresetRow {
    unsigned char bg[3], c1[3], c2[3];
    float sunMix;                   // sun colour = lerp(bg, c2, sunMix)
    int   wipe, pattern, spin;
    float pop;
    int   flash;
    float rough;
    int   sun;
    float sunSize;
    int   slashMode;                // 0: Colour 1, cutting the sun; 1: Colour 2
    float rimMul;
};

inline const SwPresetRow& swPresetRow(int preset) {
    static const SwPresetRow T[SS_PRESET_COUNT] = {
        //  background         colour 1          colour 2         sunMix wipe              pattern           spin           pop    fl rough sun size  sl rim
        { { 242, 232, 212 }, {  26,  22,  30 }, { 222,  36,  44 }, 1.00f, SS_WIPE_IRIS,     SS_PAT_HALFTONE, SS_SPIN_NONE, 0.10f, 1, 0.00f, 1, 1.00f, 0, 1.00f },  // Poster Red
        { {  52,  55,  64 }, {  10,  10,  12 }, { 248, 246, 238 }, 0.16f, SS_WIPE_DIAGONAL, SS_PAT_STRIPES,  SS_SPIN_NONE, 0.06f, 0, 0.00f, 1, 1.15f, 1, 0.80f },  // Noir Rim
        { { 250, 128,  52 }, {  58,  18,  84 }, { 255, 214,  84 }, 1.00f, SS_WIPE_STRIPES,  SS_PAT_STRIPES,  SS_SPIN_NONE, 0.10f, 0, 0.00f, 1, 1.35f, 0, 1.00f },  // Sunset Duo
        { {  18,  14,  46 }, { 255,  46, 150 }, {  48, 236, 255 }, 0.24f, SS_WIPE_BURST,    SS_PAT_HALFTONE, SS_SPIN_HALF, 0.18f, 1, 0.00f, 1, 1.00f, 1, 1.00f },  // Neon Pop
        { { 255, 206,   0 }, {  20,  20,  26 }, { 255, 255, 255 }, 1.00f, SS_WIPE_IRIS,     SS_PAT_NONE,     SS_SPIN_ONE,  0.22f, 1, 0.00f, 1, 1.10f, 0, 1.10f },  // Eyecatch Spin
        { { 236, 224, 198 }, {  34,  28,  32 }, { 200,  46,  34 }, 1.00f, SS_WIPE_DIAGONAL, SS_PAT_NONE,     SS_SPIN_NONE, 0.08f, 0, 0.65f, 1, 0.90f, 0, 1.20f },  // Ink Stamp
    };
    return T[std::min(SS_PRESET_COUNT, std::max(1, preset)) - 1];
}

// What a frame actually uses, after the preset is applied. Colours 0..1.
struct SwLook {
    float bg[3], c1[3], c2[3], sun[3];
    int   wipe = SS_WIPE_IRIS, pattern = SS_PAT_HALFTONE;
    float turns = 0.0f;
    float pop = 0.1f;
    bool  flash = true;
    float rough = 0.0f;
    bool  sunOn = true;
    float sunSize = 1.0f;
    int   slashMode = 0;
    float rimMul = 1.0f;
    int   heldOn = 2;
};

inline SwLook swResolve(const SwapParams& P) {
    const SwPresetRow& R = swPresetRow(P.preset);
    SwLook L;
    for (int c = 0; c < 3; ++c) {
        if (P.customColours) {
            L.bg[c] = clampf(P.bg[c], 0, 255) / 255.0f; L.c1[c] = clampf(P.c1[c], 0, 255) / 255.0f; L.c2[c] = clampf(P.c2[c], 0, 255) / 255.0f;
        } else {
            L.bg[c] = R.bg[c] / 255.0f; L.c1[c] = R.c1[c] / 255.0f; L.c2[c] = R.c2[c] / 255.0f;
        }
        L.sun[c] = lerpf(L.bg[c], L.c2[c], R.sunMix);
    }
    L.wipe    = (P.wipe > SS_WIPE_PRESET) ? P.wipe : R.wipe;
    L.pattern = (P.pattern > SS_PAT_PRESET) ? P.pattern : R.pattern;
    const int spin = (P.spin > SS_SPIN_PRESET) ? P.spin : R.spin;
    L.turns   = spin == SS_SPIN_HALF ? 0.5f : spin == SS_SPIN_ONE ? 1.0f : spin == SS_SPIN_TWO ? 2.0f : 0.0f;
    L.pop     = clampf(R.pop * std::max(0.0f, P.pop), 0.0f, 1.0f);
    L.flash   = (P.flash == SS_SW_PRESET) ? (R.flash != 0) : (P.flash == SS_SW_ON);
    L.rough   = std::max(R.rough, saturate(P.roughness));
    L.sunOn   = (P.sun == SS_SW_PRESET) ? (R.sun != 0) : (P.sun == SS_SW_ON);
    L.sunSize = R.sunSize * clampf(P.sunSize, 0.0f, 4.0f);
    L.slashMode = R.slashMode;
    L.rimMul  = R.rimMul;
    L.heldOn  = std::min(3, std::max(1, P.heldOn));
    return L;
}

// ------------------------------------------------------------------- clock
struct SwClock {
    double    p = 0.0;          // 0 = pose A at rest .. 1 = pose B at rest
    double    dur = 60.0;       // frames @24
    double    step = 2.0 / 60.0;// one drawing, in p units
    bool      inTrans = false;
    bool      swap = false;     // Loop A-B-A return leg: B is the start pose
    long long drawing = 0;      // index of the drawing (seeds the boil)
};

inline long long swFloorDiv(long long a, long long b) {
    long long q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) --q;
    return q;
}

// frame24 = (time - Start) * 24, fractional allowed.
inline SwClock swClock(const SwapParams& P, const SwLook& L, double frame24) {
    SwClock C;
    const long long H = std::max(1, L.heldOn);
    const long long n = (long long)std::floor(frame24 + 1e-4);
    const long long k = swFloorDiv(n, H);
    const double fq = (double)(k * H);        // the drawing this frame shows
    C.drawing = k;
    const double dur = std::max(1.0, (double)std::floor(P.durationFrames + 0.5f));
    C.dur = dur;
    C.step = (double)H / dur;
    auto quant = [&](double p) {              // Progress mode: snap to whole drawings too
        const double d = std::floor(p * dur / (double)H + 1e-6);
        C.drawing = (long long)d;
        return std::min(1.0, d * (double)H / dur);
    };
    if (P.testForceP >= 0.0f) {
        C.p = saturate(P.testForceP);
        C.drawing = (long long)std::floor(C.p * dur / (double)H);
    } else if (P.play == SS_PLAY_PROGRESS) {
        const double pr = saturate(P.progress);
        C.p = pr >= 1.0 ? 1.0 : quant(pr);
    } else if (P.play == SS_PLAY_LOOP) {
        const double hold = std::max(0.0, (double)std::floor(P.holdFrames + 0.5f));
        const double per = 2.0 * (dur + hold);
        double m = std::fmod(fq, per);
        if (m < 0) m += per;
        if (m < hold)                  { C.p = 0.0; }
        else if (m < hold + dur)       { C.p = (m - hold) / dur; }
        else if (m < 2.0 * hold + dur) { C.p = 1.0; }
        else                           { C.p = (m - 2.0 * hold - dur) / dur; C.swap = true; }
    } else {
        C.p = fq / dur;
    }
    C.p = std::min(1.0, std::max(0.0, C.p));
    C.inTrans = (C.p > 0.0 && C.p < 1.0);
    return C;
}

// The phase table (p units).
constexpr double SS_T_IN0 = 0.00, SS_T_IN1 = 0.15;
constexpr double SS_T_SUNIN0 = 0.08, SS_T_SUNIN1 = 0.20;
constexpr double SS_T_SL0 = 0.12, SS_T_SL1 = 0.86;
constexpr double SS_T_EC0 = 0.18, SS_T_EC1 = 0.80;
constexpr double SS_T_M0 = 0.26, SS_T_M1 = 0.66;
constexpr double SS_T_FILL0 = 0.72, SS_T_FILL1 = 0.86;
constexpr double SS_T_SUNOUT0 = 0.74, SS_T_SUNOUT1 = 0.84;
constexpr double SS_T_OUT0 = 0.84, SS_T_OUT1 = 1.00;
constexpr double SS_ECHO_LAG = 0.05;     // p units between echoes
constexpr int    SS_MAX_ECHO = 4;
constexpr int    SS_MAX_SLASH = 60;

inline float swSeg(double p, double a, double b) {
    if (b <= a) return p >= b ? 1.0f : 0.0f;
    return saturate((float)((p - a) / (b - a)));
}
inline float swQuartInOut(float t) {
    t = saturate(t);
    return t < 0.5f ? 8.0f * t * t * t * t : 1.0f - 8.0f * std::pow(1.0f - t, 4.0f);
}
inline float swCubicInOut(float t) {
    t = saturate(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - 4.0f * std::pow(1.0f - t, 3.0f);
}
// accelerates in, hits at b overshooting by ov, one damped swing back to 1
inline float swSlam(float t, float b, float ov) {
    if (t <= 0.0f) return 0.0f;
    if (t < b) return std::pow(t / b, 1.6f) * (1.0f + ov);
    if (t < 1.0f && ov > 0.0f) {
        const float y = (t - b) / (1.0f - b);
        return 1.0f + ov * std::cos(1.5f * kPI * y) * (1.0f - y) * (1.0f - y);
    }
    return 1.0f;
}

// --------------------------------------------------------------- pixel view
// A layer at 8 or 16 bpc. Colours in and out are STRAIGHT, 0..1.
struct SwView {
    uint8_t* base = nullptr;
    int  w = 0, h = 0, rowbytes = 0;
    bool deep = false;
    void init(PF_LayerDef* L) {
        base = reinterpret_cast<uint8_t*>(L->data); w = L->width; h = L->height; rowbytes = L->rowbytes;
        deep = PF_WORLD_IS_DEEP(L) != 0;
    }
    bool valid() const { return base && w > 0 && h > 0; }
    int  pixBytes() const { return deep ? (int)sizeof(PF_Pixel16) : (int)sizeof(PF_Pixel); }
    // o = { r, g, b, a }
    void get(int x, int y, float o[4]) const {
        if (deep) {
            const PF_Pixel16& p = reinterpret_cast<const PF_Pixel16*>(base + (size_t)y * rowbytes)[x];
            const float k = 1.0f / 32768.0f;
            o[0] = p.red * k; o[1] = p.green * k; o[2] = p.blue * k; o[3] = p.alpha * k;
        } else {
            const PF_Pixel& p = reinterpret_cast<const PF_Pixel*>(base + (size_t)y * rowbytes)[x];
            const float k = 1.0f / 255.0f;
            o[0] = p.red * k; o[1] = p.green * k; o[2] = p.blue * k; o[3] = p.alpha * k;
        }
    }
    float alpha(int x, int y) const {
        if (deep) return reinterpret_cast<const PF_Pixel16*>(base + (size_t)y * rowbytes)[x].alpha / 32768.0f;
        return reinterpret_cast<const PF_Pixel*>(base + (size_t)y * rowbytes)[x].alpha / 255.0f;
    }
    void put(int x, int y, const float c[4]) const {
        if (deep) {
            PF_Pixel16& p = reinterpret_cast<PF_Pixel16*>(base + (size_t)y * rowbytes)[x];
            auto q = [](float v) { return (A_u_short)(saturate(v) * 32768.0f + 0.5f); };
            p.red = q(c[0]); p.green = q(c[1]); p.blue = q(c[2]); p.alpha = q(c[3]);
        } else {
            PF_Pixel& p = reinterpret_cast<PF_Pixel*>(base + (size_t)y * rowbytes)[x];
            p.red = to8(c[0]); p.green = to8(c[1]); p.blue = to8(c[2]); p.alpha = to8(c[3]);
        }
    }
    void clear(int x, int y) const {
        std::memset(base + (size_t)y * rowbytes + (size_t)x * pixBytes(), 0, (size_t)pixBytes());
    }
};

// dst(x,y) = src(sx,sy) bit-exact when the depths match, transparent outside src.
inline void swCopyPx(const SwView& src, int sx, int sy, const SwView& dst, int x, int y) {
    if (!src.valid() || sx < 0 || sy < 0 || sx >= src.w || sy >= src.h) { dst.clear(x, y); return; }
    if (src.deep == dst.deep) {
        std::memcpy(dst.base + (size_t)y * dst.rowbytes + (size_t)x * dst.pixBytes(),
                    src.base + (size_t)sy * src.rowbytes + (size_t)sx * src.pixBytes(), (size_t)dst.pixBytes());
        return;
    }
    float c[4]; src.get(sx, sy, c); dst.put(x, y, c);
}

// ------------------------------------------------------------------- shapes
struct SwShape {
    int   W = 0, H = 0;             // canvas
    Plane alpha;                    // coverage used for the shape (canvas space)
    Plane sdf;                      // signed distance, px, negative inside
    Plane lo;                       // blurred low-res copy of sdf (Morph Smoothness)
    int   loStep = 4;
    bool  haveSdf = false, haveLo = false;
    bool  valid = false, keyed = false;
    float cx = 0, cy = 0, r = 1;    // centroid, RMS radius
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
    double area = 0;
};

namespace detail {

// Parallel exact squared EDT (Felzenszwalb), seeds where m == 0.
inline void swEdt(Plane& m) {
    const int w = m.w, h = m.h;
    if (w <= 0 || h <= 0) return;
    #pragma omp parallel
    {
        std::vector<float> f((size_t)h), d((size_t)h), z((size_t)h + 1);
        std::vector<int> v((size_t)h);
        #pragma omp for schedule(static)
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y) f[(size_t)y] = m.v[(size_t)y * w + x];
            ztfx::detail::edt1d(f.data(), h, d.data(), v.data(), z.data());
            for (int y = 0; y < h; ++y) m.v[(size_t)y * w + x] = d[(size_t)y];
        }
    }
    #pragma omp parallel
    {
        std::vector<float> f((size_t)w), d((size_t)w), z((size_t)w + 1);
        std::vector<int> v((size_t)w);
        #pragma omp for schedule(static)
        for (int y = 0; y < h; ++y) {
            float* r = m.row(y);
            for (int x = 0; x < w; ++x) f[(size_t)x] = r[x];
            ztfx::detail::edt1d(f.data(), w, d.data(), v.data(), z.data());
            for (int x = 0; x < w; ++x) r[x] = d[(size_t)x];
        }
    }
}

// bilinear sample; outside the canvas the distance keeps growing
inline float swSample(const Plane& p, float x, float y) {
    const float cx = clampf(x, 0.0f, (float)(p.w - 1)), cy = clampf(y, 0.0f, (float)(p.h - 1));
    const int x0 = (int)cx, y0 = (int)cy;
    const int x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float fx = cx - (float)x0, fy = cy - (float)y0;
    const float* r0 = p.row(y0);
    const float* r1 = p.row(y1);
    const float a = r0[x0] + (r0[x1] - r0[x0]) * fx;
    const float b = r1[x0] + (r1[x1] - r1[x0]) * fx;
    float v = a + (b - a) * fy;
    const float ox = x - cx, oy = y - cy;
    if (ox != 0.0f || oy != 0.0f) v += std::sqrt(ox * ox + oy * oy);
    return v;
}

inline float cov(float d) { return saturate(0.5f - d); }

}   // namespace detail

// Alpha plane + moments. The drawing's pixel (0,0) sits at canvas (offX, offY).
inline void swMeasure(const SwView& src, int offX, int offY, int W, int H, SwShape& S) {
    S = SwShape();
    S.W = W; S.H = H;
    if (W <= 0 || H <= 0) return;
    S.alpha.init(W, H);
    long long nOpaque = 0;
    #pragma omp parallel for schedule(static) reduction(+:nOpaque)
    for (int y = 0; y < H; ++y) {
        float* ar = S.alpha.row(y);
        const int sy = y - offY;
        for (int x = 0; x < W; ++x) {
            const int sx = x - offX;
            float a = 0.0f;
            if (src.valid() && sy >= 0 && sy < src.h && sx >= 0 && sx < src.w) a = src.alpha(sx, sy);
            ar[x] = a;
            if (a > 0.98f) ++nOpaque;
        }
    }
    // A layer with no alpha (footage, a flat plate): key the figure against the
    // average colour of the drawing's border.
    if ((double)nOpaque > 0.97 * (double)W * (double)H && src.valid()) {
        double br = 0, bgc = 0, bb = 0, bn = 0;
        auto addB = [&](int sx, int sy) { float c[4]; src.get(sx, sy, c); br += c[0]; bgc += c[1]; bb += c[2]; bn += 1; };
        for (int x = 0; x < src.w; x += 2) { addB(x, 0); addB(x, src.h - 1); }
        for (int y = 0; y < src.h; y += 2) { addB(0, y); addB(src.w - 1, y); }
        const float kr = (float)(br / bn), kg = (float)(bgc / bn), kb = (float)(bb / bn);
        #pragma omp parallel for schedule(static)
        for (int y = 0; y < H; ++y) {
            float* ar = S.alpha.row(y);
            const int sy = y - offY;
            for (int x = 0; x < W; ++x) {
                const int sx = x - offX;
                if (sy < 0 || sy >= src.h || sx < 0 || sx >= src.w) { ar[x] = 0; continue; }
                float c[4]; src.get(sx, sy, c);
                const float d = std::sqrt((c[0] - kr) * (c[0] - kr) + (c[1] - kg) * (c[1] - kg) + (c[2] - kb) * (c[2] - kb));
                ar[x] = smoothstepf(0.10f, 0.20f, d);
            }
        }
        S.keyed = true;
    }
    // A silhouette is solid: fill small enclosed holes (see-through line work,
    // eye highlights, gaps in a mask). Big enclosed gaps (an arm on the hip)
    // stay open. Background = everything below 0.5 reachable from the border.
    {
        const size_t N = (size_t)W * H;
        std::vector<int> lab(N, 0);          // 0 unvisited, 1 outside, >1 hole id
        std::vector<int> st;
        auto low = [&](size_t i) { return S.alpha.v[i] < 0.5f; };
        auto push = [&](int x, int y, int id) {
            const size_t i = (size_t)y * W + x;
            if (!lab[i] && low(i)) { lab[i] = id; st.push_back((int)i); }
        };
        auto flood = [&](int id) -> long long {
            long long n = 0;
            while (!st.empty()) {
                const int q = st.back(); st.pop_back(); ++n;
                const int x = q % W, y = q / W;
                if (x > 0) push(x - 1, y, id);
                if (x < W - 1) push(x + 1, y, id);
                if (y > 0) push(x, y - 1, id);
                if (y < H - 1) push(x, y + 1, id);
            }
            return n;
        };
        for (int x = 0; x < W; ++x) { push(x, 0, 1); push(x, H - 1, 1); }
        for (int y = 0; y < H; ++y) { push(0, y, 1); push(W - 1, y, 1); }
        flood(1);
        double shapeArea = 0;
        for (size_t i = 0; i < N; ++i) if (!low(i)) shapeArea += 1;
        const long long maxHole = (long long)(0.015 * shapeArea) + 4;
        int id = 1;
        for (size_t i = 0; i < N; ++i) {
            if (lab[i] || !low(i)) continue;
            ++id;
            lab[i] = id; st.push_back((int)i);
            const long long n = flood(id);
            if (n <= maxHole) {
                // second pass over this component only: walk again with a marker
                std::vector<int> st2(1, (int)i);
                S.alpha.v[i] = 1.0f;
                while (!st2.empty()) {
                    const int q = st2.back(); st2.pop_back();
                    const int x = q % W, y = q / W;
                    const int nb[4] = { x > 0 ? q - 1 : -1, x < W - 1 ? q + 1 : -1, y > 0 ? q - W : -1, y < H - 1 ? q + W : -1 };
                    for (int j : nb) if (j >= 0 && lab[(size_t)j] == id && S.alpha.v[(size_t)j] < 0.5f) { S.alpha.v[(size_t)j] = 1.0f; st2.push_back(j); }
                }
            }
        }
    }

    double a = 0, sx = 0, sy = 0;
    int bx0 = W, by0 = H, bx1 = -1, by1 = -1;
    for (int y = 0; y < H; ++y) {
        const float* ar = S.alpha.row(y);
        for (int x = 0; x < W; ++x) {
            const float v = ar[x];
            if (v < 0.5f) continue;
            a += v; sx += v * x; sy += v * y;
            bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y);
        }
    }
    if (a < 16.0) {
        S.cx = 0.5f * W; S.cy = 0.5f * H; S.r = 0.25f * std::min(W, H);
        S.bx0 = 0; S.by0 = 0; S.bx1 = (float)W; S.by1 = (float)H;
        return;
    }
    S.area = a;
    S.cx = (float)(sx / a); S.cy = (float)(sy / a);
    double r2 = 0;
    for (int y = by0; y <= by1; ++y) {
        const float* ar = S.alpha.row(y);
        for (int x = bx0; x <= bx1; ++x) {
            const float v = ar[x];
            if (v < 0.5f) continue;
            const double dx = x - S.cx, dy = y - S.cy;
            r2 += v * (dx * dx + dy * dy);
        }
    }
    S.r = (float)std::sqrt(std::max(1.0, r2 / a));
    S.bx0 = (float)bx0; S.by0 = (float)by0; S.bx1 = (float)bx1 + 1; S.by1 = (float)by1 + 1;
    S.valid = true;
}

// The exact signed distance field of the alpha (negative inside), and optionally
// its blurred low-resolution copy.
inline void swBuildSdf(SwShape& S, bool wantLo, float loSigmaPx, float ds) {
    using namespace detail;
    const int W = S.W, H = S.H;
    if (W <= 0 || H <= 0) return;
    if (!S.haveSdf) {
        const float kInf = 1e20f;
        Plane in, out;
        in.init(W, H); out.init(W, H);
        #pragma omp parallel for schedule(static)
        for (int y = 0; y < H; ++y) {
            const float* ar = S.alpha.row(y);
            float* ri = in.row(y);
            float* ro = out.row(y);
            for (int x = 0; x < W; ++x) {
                const bool on = ar[x] >= 0.5f;
                ri[x] = on ? 0.0f : kInf;
                ro[x] = on ? kInf : 0.0f;
            }
        }
        swEdt(in);
        swEdt(out);
        S.sdf.init(W, H);
        #pragma omp parallel for schedule(static)
        for (int y = 0; y < H; ++y) {
            const float* ar = S.alpha.row(y);
            const float* ri = in.row(y);
            const float* ro = out.row(y);
            float* d = S.sdf.row(y);
            for (int x = 0; x < W; ++x) {
                // pixel centres sit half a pixel off the boundary
                float dist = (ri[x] > 0.0f) ? std::sqrt(std::min(ri[x], 1e12f)) - 0.5f
                                            : -(std::sqrt(std::min(ro[x], 1e12f)) - 0.5f);
                if (std::fabs(dist) < 1.5f) {      // put the edge where the antialiased alpha says
                    const float sub = 0.5f - ar[x];
                    dist = lerpf(dist, sub, 1.0f - saturate(std::fabs(dist) / 1.5f));
                }
                d[x] = dist;
            }
        }
        S.haveSdf = true;
    }
    if (wantLo && !S.haveLo) {
        const int st = std::max(1, (int)std::lround(4.0f * std::max(0.25f, ds)));
        S.loStep = st;
        const int lw = (W + st - 1) / st + 1, lh = (H + st - 1) / st + 1;
        S.lo.init(lw, lh);
        for (int j = 0; j < lh; ++j)
            for (int i = 0; i < lw; ++i)
                S.lo.at(i, j) = swSample(S.sdf, (float)(i * st), (float)(j * st));
        const float sg = loSigmaPx / (float)st;
        if (sg > 0.5f) blurPlane(S.lo, sg);
        S.haveLo = true;
    }
}

// ------------------------------------------------------------ the morph
// Where the shape is at one moment: blend weight, shared centre/size, spin, pop.
struct SwXf {
    float e = 0.0f;                 // 0 = A, 1 = B
    float cx = 0, cy = 0, r = 1;    // shared centre and size
    float ca = 1, sa = 0;           // spin
    float scale = 1.0f;             // pop
    float smoothW = 0.0f;           // weight of the blurred fields
    float unionW = 0.0f;            // weight of the union of both (keeps limbs as a smear mid-move)
};

inline float swField(const SwShape& A, const SwShape& B, const SwXf& X, float x, float y) {
    using namespace detail;
    const float px = x - X.cx, py = y - X.cy;
    const float ux = (X.ca * px + X.sa * py) / X.scale;      // undo spin and pop
    const float uy = (-X.sa * px + X.ca * py) / X.scale;
    float dA = 0.0f, dB = 0.0f;
    if (X.e < 1.0f) {
        const float k = A.r / X.r;
        const float ax = A.cx + ux * k, ay = A.cy + uy * k;
        dA = swSample(A.sdf, ax, ay);
        if (X.smoothW > 0.0f && A.haveLo) dA = lerpf(dA, swSample(A.lo, ax / A.loStep, ay / A.loStep), X.smoothW);
        dA /= k;
    }
    if (X.e > 0.0f) {
        const float k = B.r / X.r;
        const float bx = B.cx + ux * k, by = B.cy + uy * k;
        dB = swSample(B.sdf, bx, by);
        if (X.smoothW > 0.0f && B.haveLo) dB = lerpf(dB, swSample(B.lo, bx / B.loStep, by / B.loStep), X.smoothW);
        dB /= k;
    }
    float d = dA + (dB - dA) * X.e;
    if (X.unionW > 0.0f) d += (std::min(dA, dB) - d) * X.unionW;
    return d * X.scale;
}

// the shape at morph time tm (0..1, unquantised)
inline SwXf swXfAt(const SwShape& A, const SwShape& B, const SwLook& L, float tm, float smooth) {
    SwXf X;
    tm = saturate(tm);
    X.e = (tm <= 0.0f) ? 0.0f : (tm >= 1.0f ? 1.0f : swQuartInOut(tm));
    X.cx = lerpf(A.cx, B.cx, X.e);
    X.cy = lerpf(A.cy, B.cy, X.e);
    X.r  = std::max(1.0f, lerpf(A.r, B.r, X.e));
    float th = 0.0f;
    if (tm > 0.0f && tm < 1.0f && L.turns != 0.0f) {
        th = 2.0f * kPI * L.turns * swQuartInOut(tm);
        th = std::fmod(th, 2.0f * kPI);
    }
    X.ca = std::cos(th); X.sa = std::sin(th);
    const float b = 4.0f * tm * (1.0f - tm);
    X.scale = 1.0f + L.pop * b * b;
    X.smoothW = saturate(smooth) * b;
    X.unionW = 0.55f * 4.0f * X.e * (1.0f - X.e);
    return X;
}

// ------------------------------------------------------------------- wipes
struct SwWipe {
    int   shape = SS_WIPE_IRIS;
    float px = 0, py = 0;           // pivot
    float rmax = 1;
    float dx = 1, dy = 0;           // sweep direction
    float stripeW = 60;
    int   wedges = 12;
    float rot = 0;                  // burst phase
    uint32_t seed = 1;
};

// signed distance-ish to the covered region at wipe progress prog (negative = covered)
inline float swWipeBand(const SwWipe& Wp, float prog, float qx, float qy, int band) {
    const float lp = saturate(prog * 1.5f - 0.5f * hash2((uint32_t)(band + 4096), Wp.seed));
    const float sgn = (band & 1) ? -1.0f : 1.0f;
    const float proj = sgn * (qx * Wp.dx + qy * Wp.dy);
    const float front = -Wp.rmax + lp * 2.04f * Wp.rmax;
    return proj - front;
}
inline float swWipeCov(const SwWipe& Wp, float prog, float x, float y, float rn) {
    using namespace detail;
    if (prog <= 0.0f) return 0.0f;
    const float qx = x - Wp.px, qy = y - Wp.py;
    switch (Wp.shape) {
        case SS_WIPE_DIAGONAL: {
            const float proj = qx * Wp.dx + qy * Wp.dy;
            const float front = -Wp.rmax + prog * 2.04f * Wp.rmax;
            return cov(proj - front + rn);
        }
        case SS_WIPE_STRIPES: {
            const float v = (qx * -Wp.dy + qy * Wp.dx) / Wp.stripeW;
            const float bf = std::floor(v);
            const int b = (int)bf;
            const float fv = v - bf;
            const float cb = cov(swWipeBand(Wp, prog, qx, qy, b) + rn);
            const int nb = fv < 0.5f ? b - 1 : b + 1;
            const float cn = cov(swWipeBand(Wp, prog, qx, qy, nb) + rn);
            const float db = std::min(fv, 1.0f - fv) * Wp.stripeW;   // px to the band edge
            const float wB = saturate(0.5f + db);
            return cn + (cb - cn) * wB;
        }
        case SS_WIPE_BURST: {
            const float rr = std::sqrt(qx * qx + qy * qy);
            float a = (std::atan2(qy, qx) / (2.0f * kPI) + 0.5f + Wp.rot) * (float)Wp.wedges;
            a = std::fmod(a, (float)Wp.wedges);
            if (a < 0) a += (float)Wp.wedges;
            const int b = (int)std::floor(a);
            float f = a - (float)b;
            if (b & 1) f = 1.0f - f;
            const float d = (f - prog * 1.02f) * (2.0f * kPI / (float)Wp.wedges) * std::max(rr, 1.0f);
            return cov(d + rn);
        }
        case SS_WIPE_IRIS:
        default:
            return cov(std::sqrt(qx * qx + qy * qy) - prog * 1.02f * Wp.rmax + rn);
    }
}

// ----------------------------------------------------------------- slashes
struct SwSlash {
    float ox, oy;                   // spine centre
    float dx, dy;                   // along
    float half;                     // half length
    float width;                    // max half width
};

// ------------------------------------------------------------------- frame
struct SwapStats {
    double p = 0;
    bool   inTrans = false, swap = false, flash = false;
    long long drawing = 0;
    float  morphE = 0, wipeIn = 0, wipeOut = 0, fill = 0, sunScale = 0;
    int    slashes = 0, echoes = 0;
    bool   keyedA = false, keyedB = false;
    float  figure = 0;              // figure size used, px
    double ms = 0;
};

inline void swapRender(const SwView& A, const SwView* Bopt, const SwView& dst, int ox, int oy, float ds,
                       const SwapParams& P, double frame24, SwapStats* stats) {
    using namespace detail;
    if (!dst.valid()) return;
    if (stats) *stats = SwapStats();
    auto clearAll = [&]() { for (int y = 0; y < dst.h; ++y) std::memset(dst.base + (size_t)y * dst.rowbytes, 0, (size_t)dst.pixBytes() * dst.w); };
    if (!A.valid()) { clearAll(); return; }
    if (ds <= 0.0f) ds = 1.0f;

    const SwLook L0 = swResolve(P);
    const SwClock Ck = swClock(P, L0, frame24);
    const int W = A.w, H = A.h;

    // ---- pose B (or A mirrored about the middle of its drawing), centred on A's frame
    std::vector<uint8_t> mirrorBuf;
    SwView mirror;
    const SwView* B = (Bopt && Bopt->valid()) ? Bopt : nullptr;
    if (!B) {
        int x0 = A.w, x1 = -1;
        for (int y = 0; y < A.h; ++y)
            for (int x = 0; x < A.w; ++x) if (A.alpha(x, y) > 0.0f) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
        const int pb = A.pixBytes();
        mirrorBuf.assign((size_t)A.w * A.h * pb, 0);
        if (x1 >= 0) {
            for (int y = 0; y < A.h; ++y) {
                const uint8_t* r = A.base + (size_t)y * A.rowbytes;
                uint8_t* o = &mirrorBuf[(size_t)y * A.w * pb];
                for (int x = x0; x <= x1; ++x) std::memcpy(o + (size_t)x * pb, r + (size_t)(x0 + x1 - x) * pb, (size_t)pb);
            }
        }
        mirror.base = mirrorBuf.data(); mirror.w = A.w; mirror.h = A.h;
        mirror.rowbytes = A.w * pb; mirror.deep = A.deep;
        B = &mirror;
    }
    struct Src { const SwView* v; int offX, offY; } srcs[2] = {
        { &A, 0, 0 },
        { B, (W - B->w) / 2, (H - B->h) / 2 } };
    if (Ck.swap) std::swap(srcs[0], srcs[1]);
    const Src& s0 = srcs[0];       // the start pose of this leg
    const Src& s1 = srcs[1];       // the end pose

    if (stats) { stats->p = Ck.p; stats->inTrans = Ck.inTrans; stats->swap = Ck.swap; stats->drawing = Ck.drawing; }

    // ---- at rest: the drawing itself, bit for bit
    if (!Ck.inTrans) {
        const Src& s = (Ck.p >= 1.0) ? s1 : s0;
        #pragma omp parallel for schedule(static)
        for (int y = 0; y < dst.h; ++y)
            for (int x = 0; x < dst.w; ++x) {
                const int lx = x - ox, ly = y - oy;
                if (lx < 0 || ly < 0 || lx >= W || ly >= H) { dst.clear(x, y); continue; }
                swCopyPx(*s.v, lx - s.offX, ly - s.offY, dst, x, y);
            }
        return;
    }

    const double p = Ck.p;
    SwLook L = L0;

    // ---- shapes
    SwShape SA, SB;
    swMeasure(*s0.v, s0.offX, s0.offY, W, H, SA);
    swMeasure(*s1.v, s1.offX, s1.offY, W, H, SB);
    if (!SB.valid && SA.valid) { SB = SA; }            // nothing to morph to: hold A's shape
    if (!SA.valid && SB.valid) { SA = SB; }
    const float rRef = 0.5f * (SA.r + SB.r);
    const float F = 3.4f * rRef;                       // figure height, px at this resolution

    // morph times for the main shape and the echoes
    const float tm = swSeg(p, SS_T_M0, SS_T_M1);
    const int nEcho = std::max(0, std::min(SS_MAX_ECHO, (int)std::lround(P.echoes)));
    float tmE[SS_MAX_ECHO];
    bool echoOn[SS_MAX_ECHO];
    int echoCount = 0;
    for (int k = 0; k < SS_MAX_ECHO; ++k) {
        tmE[k] = swSeg(p - (k + 1) * SS_ECHO_LAG, SS_T_M0, SS_T_M1);
        echoOn[k] = k < nEcho && p >= SS_T_EC0 + 0.02 * k && p < SS_T_EC1 - 0.02 * k;
        if (echoOn[k]) ++echoCount;
    }
    float tmin = tm, tmax = tm;
    for (int k = 0; k < SS_MAX_ECHO; ++k) if (echoOn[k]) { tmin = std::min(tmin, tmE[k]); tmax = std::max(tmax, tmE[k]); }
    const bool needA = tmin < 1.0f, needB = tmax > 0.0f;
    const bool wantLo = P.smoothness > 0.0f && tmax > 0.0f && tmin < 1.0f;
    const float loSigma = 0.025f * F;
    if (needA) swBuildSdf(SA, wantLo, loSigma, ds);
    if (needB) swBuildSdf(SB, wantLo, loSigma, ds);

    const SwXf X = swXfAt(SA, SB, L, tm, P.smoothness);
    SwXf XE[SS_MAX_ECHO];
    for (int k = 0; k < SS_MAX_ECHO; ++k) XE[k] = swXfAt(SA, SB, L, tmE[k], P.smoothness);

    // ---- flash: the one drawing on which the morph passes its middle
    bool flash = false;
    if (L.flash) {
        const float tPrev = swSeg(p - Ck.step, SS_T_M0, SS_T_M1);
        flash = tPrev < 0.5f && tm >= 0.5f;
    }
    if (flash) {
        for (int c = 0; c < 3; ++c) std::swap(L.bg[c], L.c1[c]);
        const SwPresetRow& R = swPresetRow(P.preset);
        for (int c = 0; c < 3; ++c) L.sun[c] = lerpf(L.bg[c], L.c2[c], R.sunMix);
    }

    // ---- light
    const float la = P.lightAngle * kPI / 180.0f;
    const float Lx = std::sin(la), Ly = -std::cos(la);              // toward the light
    const float rimPx = std::max(1.0f * ds, clampf(P.rimWidth, 0.0f, 25.0f) * 0.01f * F * L.rimMul);
    const bool  rimOn = P.rimWidth > 0.0f;
    const float keyPx = std::max(1.5f * ds, 0.24f * rimPx);
    const float cell = std::max(3.0f * ds, clampf(P.patternSize, 0.2f, 20.0f) * 0.01f * F);

    // ---- roughness: one boiling noise per pixel, re-seeded every drawing
    const float rough = L.rough;
    const float roughAmp = rough * 0.0075f * F;
    const float invNs = 1.0f / std::max(1.0f, 0.010f * F);
    const float invNl = 1.0f / std::max(1.0f, 0.045f * F);
    const float invSp = 1.0f / std::max(0.8f, 0.0032f * F);
    const uint32_t seedD = (uint32_t)P.seed * 977u + (uint32_t)(Ck.drawing * 131) + 17u;
    const float speckThr = 1.0f - 0.16f * rough;

    // ---- wipes
    const float wIn  = 1.0f - std::pow(1.0f - swSeg(p, SS_T_IN0, SS_T_IN1), 2.5f);
    const float tOut = swSeg(p, SS_T_OUT0, SS_T_OUT1);
    const float wOut = 1.0f - tOut * tOut * (3.0f - 2.0f * tOut);
    const bool outPhase = p >= SS_T_OUT0;
    SwWipe Wp;
    Wp.shape = L.wipe;
    Wp.px = outPhase ? SB.cx : SA.cx;
    Wp.py = outPhase ? SB.cy : SA.cy;
    {
        float m = 0;
        const float cxs[4] = { 0, (float)W, 0, (float)W }, cys[4] = { 0, 0, (float)H, (float)H };
        for (int i = 0; i < 4; ++i) m = std::max(m, std::sqrt((cxs[i] - Wp.px) * (cxs[i] - Wp.px) + (cys[i] - Wp.py) * (cys[i] - Wp.py)));
        Wp.rmax = m + roughAmp * 2.0f + 2.0f;
    }
    Wp.dx = -Lx; Wp.dy = -Ly;                                       // floods away from the light
    Wp.stripeW = std::max(8.0f * ds, 0.085f * F);
    Wp.wedges = 12;
    Wp.rot = hash2((uint32_t)P.seed, 77u);
    Wp.seed = (uint32_t)P.seed;
    const float wipeProg = outPhase ? wOut : wIn;

    // ---- colour fill from the rim side (pose B)
    const float fillT = swSeg(p, SS_T_FILL0, SS_T_FILL1);
    const float fillE = swCubicInOut(fillT);
    float fillExt = 1.0f;
    {
        const float xs[2] = { SB.bx0, SB.bx1 }, ys[2] = { SB.by0, SB.by1 };
        for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j)
            fillExt = std::max(fillExt, std::fabs((xs[i] - SB.cx) * Lx + (ys[j] - SB.cy) * Ly));
        fillExt += rimPx + 2.0f;
    }
    const float fillFront = fillExt - fillE * 2.0f * fillExt;      // proj along L above this is coloured
    const bool  fillActive = fillT > 0.0f;
    const float scanW = std::max(2.0f * ds, 0.6f * rimPx);

    // ---- sun
    float sunScale = 0.0f;
    if (L.sunOn && L.sunSize > 0.0f) {
        sunScale = swSlam(swSeg(p, SS_T_SUNIN0, SS_T_SUNIN1), 0.55f, 0.16f);
        const float to = swSeg(p, SS_T_SUNOUT0, SS_T_SUNOUT1);
        sunScale *= 1.0f - to * to * to;
    }
    const float sunR = sunScale * L.sunSize * 0.40f * F;
    const float sunCx = X.cx + Lx * 0.06f * F;
    const float sunCy = X.cy - 0.10f * F + Ly * 0.06f * F;
    const float ringR = sunR * 1.13f, ringW = std::max(1.0f * ds, sunR * 0.022f);

    // ---- slashes, redrawn every drawing
    std::vector<SwSlash> slashes;
    {
        const int n = std::max(0, std::min(SS_MAX_SLASH, (int)std::lround(P.slashCount)));
        const float diag = std::sqrt((float)W * W + (float)H * H);
        const float ang0 = std::atan2(Lx, -Ly);                     // perpendicular to the light
        for (int i = 0; i < n; ++i) {
            const uint32_t hs = (uint32_t)P.seed * 7919u + (uint32_t)i * 104729u;
            const float h0 = hash2(hs, 1u), h1 = hash2(hs, 2u), h2 = hash2(hs, 3u), h3 = hash2(hs, 4u), h4 = hash2(hs, 5u), h5 = hash2(hs, 6u);
            const double life0 = SS_T_SL0 + 0.30 * h4 * (SS_T_SL1 - SS_T_SL0) * 0.5;
            const double life1 = SS_T_SL1 - 0.30 * h5 * (SS_T_SL1 - SS_T_SL0) * 0.5;
            if (p < life0 || p >= life1) continue;
            const float a = ang0 + (h0 - 0.5f) * 0.10f;
            SwSlash s;
            s.dx = std::cos(a); s.dy = std::sin(a);
            const float lane = (h1 - 0.5f) * 1.1f * diag;
            const float speed = 2.2f + 2.0f * h2;
            const float along = (-1.0f + 2.0f * fractf(h3 + (float)p * speed)) * 0.85f * diag;
            s.ox = 0.5f * W + s.dx * along - s.dy * lane;
            s.oy = 0.5f * H + s.dy * along + s.dx * lane;
            s.half = (0.12f + 0.20f * hash2(hs, 7u)) * diag;
            s.width = std::max(1.0f * ds, (0.0035f + 0.009f * hash2(hs, 8u)) * F);
            slashes.push_back(s);
        }
    }

    // ---- echo offsets (toward the shadow side) and line width
    const float echoTh = std::max(1.2f * ds, 0.0042f * F);
    float eOffX[SS_MAX_ECHO], eOffY[SS_MAX_ECHO];
    for (int k = 0; k < SS_MAX_ECHO; ++k) {
        const float g = (0.018f * F + 0.4f * rimPx) * (float)(k + 1);
        eOffX[k] = -Lx * g; eOffY[k] = -Ly * g;
    }

    // pattern frame (screen space)
    const float pca = std::cos(kPI * 0.25f), psa = std::sin(kPI * 0.25f);
    const float invCell = 1.0f / cell;

    if (stats) {
        stats->flash = flash; stats->morphE = X.e; stats->wipeIn = outPhase ? 1.0f : wIn; stats->wipeOut = outPhase ? wOut : 1.0f;
        stats->fill = fillE; stats->sunScale = sunScale; stats->slashes = (int)slashes.size(); stats->echoes = echoCount;
        stats->keyedA = SA.keyed; stats->keyedB = SB.keyed; stats->figure = F;
    }

    const bool secondOrig = p >= 0.5;                             // which drawing shows outside the wipe
    const Src& so = secondOrig ? s1 : s0;
    const bool silFromB = X.e >= 1.0f;

    #pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < dst.h; ++y) {
        const int ly = y - oy;
        for (int x = 0; x < dst.w; ++x) {
            const int lx = x - ox;
            if (lx < 0 || ly < 0 || lx >= W || ly >= H) { dst.clear(x, y); continue; }
            const float fx = (float)lx, fy = (float)ly;
            float rn = 0.0f;
            if (rough > 0.0f)
                rn = ((fbm2(fx * invNs, fy * invNs, seedD) - 0.5f) * 1.6f + (vnoise2(fx * invNl, fy * invNl, seedD + 5u) - 0.5f)) * roughAmp;
            const float wc = swWipeCov(Wp, wipeProg, fx, fy, rn);
            if (wc <= 0.0f) {                                       // outside the wipe: the drawing itself
                const int sx = lx - so.offX, sy = ly - so.offY;
                swCopyPx(*so.v, sx, sy, dst, x, y);
                continue;
            }

            // ---------------- the poster
            float col[3] = { L.bg[0], L.bg[1], L.bg[2] };
            bool inked = false;
            float onSun = 0.0f;
            if (sunR > 0.5f) {
                const float dxs = fx - sunCx, dys = fy - sunCy;
                const float rr = std::sqrt(dxs * dxs + dys * dys);
                const float cs = cov(rr - sunR + rn);
                const float cr = cov(std::fabs(rr - ringR) - ringW + rn * 0.5f);
                const float cc = std::max(cs, cr);
                for (int c = 0; c < 3; ++c) col[c] += (L.sun[c] - col[c]) * cc;
                onSun = cs;
                if (cc > 0.5f) inked = true;
            }
            for (const SwSlash& s : slashes) {
                const float qx = fx - s.ox, qy = fy - s.oy;
                const float pr = -qx * s.dy + qy * s.dx;
                if (std::fabs(pr) > s.width + 1.0f) continue;
                const float u = (qx * s.dx + qy * s.dy) / s.half;
                if (u <= -1.0f || u >= 1.0f) continue;
                const float hw = s.width * (1.0f - u * u) * (u < 0.0f ? 1.0f : (1.0f - 0.55f * u));   // spear, sharper tip ahead
                const float cv = cov(std::fabs(pr) - hw + rn * 0.4f);
                if (cv <= 0.0f) continue;
                const float* sc = (L.slashMode == 1) ? L.c2 : (onSun > 0.5f ? L.bg : L.c1);
                for (int c = 0; c < 3; ++c) col[c] += (sc[c] - col[c]) * cv;
                if (cv > 0.5f) inked = sc != L.bg;
            }
            for (int k = SS_MAX_ECHO - 1; k >= 0; --k) {
                if (!echoOn[k]) continue;
                const float d = swField(SA, SB, XE[k], fx - eOffX[k], fy - eOffY[k]) + rn;
                const float cv = cov(std::fabs(d) - 0.5f * echoTh);
                if (cv <= 0.0f) continue;
                const float* ec = onSun > 0.5f ? L.c1 : L.c2;
                for (int c = 0; c < 3; ++c) col[c] += (ec[c] - col[c]) * cv;
                if (cv > 0.5f) inked = true;
            }

            // ---------------- the silhouette
            float d = swField(SA, SB, X, fx, fy) + rn;
            if (X.e > 0.0f && X.e < 1.0f && std::fabs(d) < 4.0f) {
                // a blended / blurred field is no longer a true distance (its slope
                // drops below 1 px/px): renormalise near the edge so it stays hard
                const float gx = swField(SA, SB, X, fx + 1.0f, fy) + rn - d;
                const float gy = swField(SA, SB, X, fx, fy + 1.0f) + rn - d;
                d /= std::max(0.25f, std::sqrt(gx * gx + gy * gy));
            }
            float silA = cov(d);
            float silCol[3] = { L.c1[0], L.c1[1], L.c1[2] };
            if (silA > 0.0f) {
                float rc = 0.0f;
                if (rimOn) {
                    const float dl = swField(SA, SB, X, fx + Lx * rimPx, fy + Ly * rimPx) + rn;
                    rc = cov(d + keyPx) * (1.0f - cov(dl));
                }
                float pc = 0.0f;
                if (L.pattern != SS_PAT_NONE) {
                    const float qx = fx - X.cx, qy = fy - X.cy;
                    const float k = saturate(((qx * Lx + qy * Ly) / X.r - 0.35f) / 0.9f);   // light falloff
                    if (k > 0.0f) {
                        if (L.pattern == SS_PAT_HALFTONE) {
                            const float u = (fx * pca + fy * psa) * invCell, v = (-fx * psa + fy * pca) * invCell;
                            const float cu = (u - std::floor(u) - 0.5f) * cell, cvv = (v - std::floor(v) - 0.5f) * cell;
                            const float rad = cell * 0.62f * std::sqrt(k);
                            pc = cov(std::sqrt(cu * cu + cvv * cvv) - rad);
                        } else {
                            const float v = (-fx * Ly + fy * Lx) * invCell;
                            const float dv = std::fabs(v - std::floor(v) - 0.5f) * cell;
                            pc = cov(dv - 0.5f * cell * k);
                        }
                        pc *= cov(d + keyPx);                      // keep the key line clean
                    }
                }
                for (int c = 0; c < 3; ++c) {
                    silCol[c] += (L.c2[c] - silCol[c]) * pc;
                    silCol[c] += (L.c2[c] - silCol[c]) * rc;
                }
            }
            // colour fill: pose B comes back from the rim side
            float layA = silA;
            float layP[3] = { silCol[0] * silA, silCol[1] * silA, silCol[2] * silA };
            if (fillActive && silFromB) {
                const float pj = (fx - SB.cx) * Lx + (fy - SB.cy) * Ly;
                const float fc = saturate(0.5f + pj - fillFront);
                const float band = (fillE < 1.0f) ? saturate(0.5f + pj - (fillFront - scanW)) - fc : 0.0f;
                if (band > 0.0f) for (int c = 0; c < 3; ++c) layP[c] += (L.c2[c] * silA - layP[c]) * band;
                if (fc > 0.0f) {
                    float b4[4] = { 0, 0, 0, 0 };
                    const int sx = lx - s1.offX, sy = ly - s1.offY;
                    if (sx >= 0 && sy >= 0 && sx < s1.v->w && sy < s1.v->h) s1.v->get(sx, sy, b4);
                    layA += (b4[3] - layA) * fc;
                    for (int c = 0; c < 3; ++c) layP[c] += (b4[c] * b4[3] - layP[c]) * fc;
                }
            }
            if (layA > 0.5f) inked = true;
            for (int c = 0; c < 3; ++c) col[c] = col[c] * (1.0f - layA) + layP[c];

            // dry-ink speckle (Ink Stamp)
            if (rough > 0.0f && inked) {
                const float sp = vnoise2(fx * invSp, fy * invSp, seedD + 911u);
                if (sp > speckThr) {
                    const float k = saturate((sp - speckThr) * 40.0f) * 0.85f;
                    for (int c = 0; c < 3; ++c) col[c] += (L.bg[c] - col[c]) * k;
                }
            }

            // ---------------- the poster over the drawing, by the wipe
            float o4[4] = { 0, 0, 0, 0 };
            {
                const int sx = lx - so.offX, sy = ly - so.offY;
                if (sx >= 0 && sy >= 0 && sx < so.v->w && sy < so.v->h) so.v->get(sx, sy, o4);
            }
            const float oa = o4[3] * (1.0f - wc) + wc;
            float out[4];
            out[3] = oa;
            for (int c = 0; c < 3; ++c) out[c] = oa > 1e-6f ? (o4[c] * o4[3] * (1.0f - wc) + col[c] * wc) / oa : 0.0f;
            dst.put(x, y, out);
        }
    }
}

}   // namespace ztsil
