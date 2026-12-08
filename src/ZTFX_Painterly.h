/*
 * ZTFX_Painterly.h — footage repainted as an oil or gouache painting.
 *
 * The whole picture is built the way a painter builds one, in canvas space:
 *
 *   1. ANALYSIS (half resolution). A colour grade and optional limited-palette
 *      gamut map go through one 3D LUT. A smoothed STRUCTURE TENSOR of the luma
 *      gives, per pixel, the direction forms run in (the minor eigenvector), how
 *      strongly directional the neighbourhood is (anisotropy) and how much
 *      detail there is. An ANISOTROPIC KUWAHARA filter (eight sectors on an
 *      ellipse turned and stretched along that direction, each weighted by the
 *      inverse of its variance) flattens the image into painted masses with
 *      their edges kept.
 *   2. GROUND. Canvas colour, then a toned underpainting wash, then the
 *      Kuwahara masses scrubbed in thin as the block-in.
 *   3. STROKES. Several passes from large to small. Each pass seeds strokes on
 *      a jittered grid; a stroke takes its colour from the image under its
 *      centre, walks the direction field both ways to find its length, stops
 *      where the colour changes (so it does not cross an edge), and bends with
 *      the field. Finer passes only go where there is detail to describe. Each
 *      stroke lays down colour, a bristle-streaked thickness, and runs dry
 *      along its length so the weave of the canvas breaks it up.
 *   4. LIGHT. The thickness the strokes left is a height map. It is lit from a
 *      light direction for relief and a specular ridge, with the canvas weave
 *      showing where the paint is thin. The eye position is the comp camera's.
 *   5. SPACE. The lit canvas is a plane at z = 0 in comp space, in front of a
 *      plain studio wall that takes its shadow, with optional dust in the air.
 *
 * Nothing is carried between frames. Strokes are anchored to their grid cells
 * and reseeded only on the chosen step (2s, 3s, held), so they do not swim.
 *
 * SIZES are written as pixels on a 1080-high layer and scale with the height of
 * the buffer, so the look is the same at any comp size or preview resolution.
 */

#ifndef ZTFX_PAINTERLY_H
#define ZTFX_PAINTERLY_H

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"

namespace ztfx {

/* ------------------------------------------------------------ the style */

// Everything a preset can set. Values are in slider units.
enum {
    PNF_BRUSH = 0, PNF_FALLOFF, PNF_PASSES, PNF_LEN, PNF_LENVAR, PNF_CURVE, PNF_FOLLOW,
    PNF_SCATTER, PNF_DETAIL, PNF_COVER, PNF_EDGE,
    PNF_LOAD, PNF_OPACITY, PNF_BRISTLE, PNF_BRCOUNT, PNF_DRY, PNF_WOBBLE, PNF_SOFT,
    PNF_WET, PNF_COLVAR, PNF_TWOTONE,
    PNF_MASS, PNF_MSHARP, PNF_MANISO, PNF_BLOCKOP, PNF_SCRUB,
    PNF_IMPASTO, PNF_SHADE, PNF_SPEC, PNF_GLOSS, PNF_VARNISH, PNF_HSMOOTH,
    PNF_TEXSCALE, PNF_TEXDEPTH, PNF_SHOW, PNF_UNDEROP, PNF_UNDERVAL, PNF_BORDER,
    PNF_PALSTR, PNF_SAT, PNF_CONTRAST, PNF_WARMCOOL, PNF_HIGH, PNF_HTHRESH, PNF_HBRIGHT,
    PNF_COUNT
};

enum { PNT_SHAPE_FLAT = 1, PNT_SHAPE_ROUND, PNT_SHAPE_FILBERT, PNT_SHAPE_KNIFE,
       PNT_SHAPE_DAB, PNT_SHAPE_FAN };
enum { PNT_SURF_WEAVE = 1, PNT_SURF_LINEN, PNT_SURF_PANEL, PNT_SURF_PAPER,
       PNT_SURF_SMOOTH };
enum { PNT_PAL_OFF = 1, PNT_PAL_ZORN, PNT_PAL_EARTH, PNT_PAL_TRIAD,
       PNT_PAL_NIGHT, PNT_PAL_PASTEL, PNT_PAL_CUSTOM };
enum { PNT_STAGE_ALL = 1, PNT_STAGE_UNDER, PNT_STAGE_BLOCKIN, PNT_STAGE_NOHIGH };
enum { PNT_ORDER_RANDOM = 1, PNT_ORDER_TOPDOWN, PNT_ORDER_LEFTRIGHT,
       PNT_ORDER_CENTRE, PNT_ORDER_DARKLIGHT };
enum { PNT_PLAY_AUTO = 1, PNT_PLAY_PROGRESS, PNT_PLAY_FINISHED, PNT_PLAY_LOOP };
enum { PNT_OUT_CANVAS = 1, PNT_OUT_PAINT, PNT_OUT_HEIGHT };
enum { PNT_PRESET_ALLAPRIMA = 1, PNT_PRESET_IMPASTO, PNT_PRESET_GOUACHE,
       PNT_PRESET_DABS, PNT_PRESET_KNIFE, PNT_PRESET_DRYBRUSH,
       PNT_PRESET_BACKGROUND, PNT_PRESET_UNDERPAINT, PNT_PRESET_COUNT_PLUS1 };

struct PntStyle {
    float f[PNF_COUNT];
    int   shape, surface, palette, stages;
    float underCol[3], canvasCol[3];
};

struct PntRange { float lo, hi, def; };

// Slider limits and defaults. The defaults ARE the Oil Alla Prima preset, which
// is what makes "preset value x (slider / default)" return the preset exactly
// while the sliders are untouched.
inline const PntRange& pntRange(int i) {
    static const PntRange r[PNF_COUNT] = {
        {4, 240, 46},   {25, 90, 52},   {1, 5, 3},      {0.8f, 10, 4},  {0, 100, 40},
        {0, 100, 60},   {0, 100, 85},   {0, 90, 12},    {0, 100, 70},   {30, 200, 100},
        {0, 100, 60},
        {0, 150, 60},   {10, 100, 92},  {0, 100, 55},   {3, 48, 14},    {0, 100, 35},
        {0, 100, 35},   {0, 100, 25},   {0, 100, 30},   {0, 100, 25},   {0, 100, 35},
        {2, 60, 14},    {0, 100, 60},   {0, 100, 70},   {0, 100, 85},   {0, 100, 40},
        {0, 200, 60},   {0, 150, 55},   {0, 200, 45},   {0, 100, 40},   {0, 100, 15},
        {0, 6, 1.2f},
        {1.5f, 30, 5},  {0, 150, 45},   {0, 100, 45},   {0, 100, 100},  {0, 100, 35},
        {0, 300, 0},
        {0, 100, 80},   {0, 200, 115},  {50, 160, 108}, {0, 100, 30},   {0, 100, 45},
        {30, 98, 72},   {0, 100, 40},
    };
    return r[i];
}

inline void pntSet3(float* d, float r, float g, float b) { d[0] = r; d[1] = g; d[2] = b; }

inline PntStyle pntPreset(int idx) {
    PntStyle s;
    for (int i = 0; i < PNF_COUNT; ++i) s.f[i] = pntRange(i).def;
    s.shape = PNT_SHAPE_FLAT; s.surface = PNT_SURF_WEAVE;
    s.palette = PNT_PAL_OFF;  s.stages = PNT_STAGE_ALL;
    pntSet3(s.underCol, 0.60f, 0.34f, 0.19f);      // burnt sienna ground
    pntSet3(s.canvasCol, 0.925f, 0.895f, 0.815f);  // primed cloth
    float* f = s.f;
    switch (idx) {
    case PNT_PRESET_IMPASTO:
        f[PNF_BRUSH] = 54; f[PNF_LEN] = 3.0f; f[PNF_LOAD] = 110; f[PNF_IMPASTO] = 115;
        f[PNF_BRISTLE] = 65; f[PNF_SPEC] = 70; f[PNF_GLOSS] = 45; f[PNF_SHADE] = 70;
        f[PNF_DRY] = 15; f[PNF_COVER] = 115; f[PNF_WET] = 15; f[PNF_TEXDEPTH] = 25;
        f[PNF_SHOW] = 20; f[PNF_COLVAR] = 35; f[PNF_HIGH] = 65; f[PNF_TWOTONE] = 50;
        break;
    case PNT_PRESET_GOUACHE:
        s.shape = PNT_SHAPE_ROUND; s.surface = PNT_SURF_PAPER;
        f[PNF_PASSES] = 2; f[PNF_FALLOFF] = 45; f[PNF_LOAD] = 20; f[PNF_IMPASTO] = 12;
        f[PNF_SPEC] = 4; f[PNF_GLOSS] = 15; f[PNF_SHADE] = 25; f[PNF_BRISTLE] = 15;
        f[PNF_DRY] = 10; f[PNF_OPACITY] = 100; f[PNF_WOBBLE] = 20; f[PNF_SOFT] = 10;
        f[PNF_WET] = 0; f[PNF_TEXDEPTH] = 30; f[PNF_TEXSCALE] = 7; f[PNF_SHOW] = 25;
        f[PNF_SAT] = 125; f[PNF_MASS] = 18; f[PNF_MSHARP] = 85; f[PNF_BLOCKOP] = 100;
        f[PNF_SCRUB] = 10; f[PNF_COLVAR] = 12; f[PNF_TWOTONE] = 10; f[PNF_EDGE] = 85;
        f[PNF_VARNISH] = 0; f[PNF_HIGH] = 30; f[PNF_CONTRAST] = 104; f[PNF_UNDEROP] = 0;
        pntSet3(s.underCol, 0.93f, 0.90f, 0.84f);
        pntSet3(s.canvasCol, 0.96f, 0.95f, 0.92f);
        break;
    case PNT_PRESET_DABS:
        s.shape = PNT_SHAPE_DAB;
        f[PNF_BRUSH] = 34; f[PNF_LEN] = 1.7f; f[PNF_FALLOFF] = 68; f[PNF_PASSES] = 2; f[PNF_FOLLOW] = 55;
        f[PNF_SCATTER] = 40; f[PNF_COLVAR] = 70; f[PNF_SAT] = 135; f[PNF_TWOTONE] = 55;
        f[PNF_COVER] = 125; f[PNF_DETAIL] = 40; f[PNF_LOAD] = 75; f[PNF_IMPASTO] = 80;
        f[PNF_EDGE] = 30; f[PNF_WET] = 10; f[PNF_WARMCOOL] = 55; f[PNF_BRISTLE] = 45;
        f[PNF_DRY] = 20; f[PNF_HIGH] = 55; f[PNF_CURVE] = 20; f[PNF_BLOCKOP] = 70;
        pntSet3(s.underCol, 0.80f, 0.62f, 0.42f);
        break;
    case PNT_PRESET_KNIFE:
        s.shape = PNT_SHAPE_KNIFE;
        f[PNF_BRUSH] = 60; f[PNF_LEN] = 2.6f; f[PNF_PASSES] = 2; f[PNF_FALLOFF] = 55;
        f[PNF_BRISTLE] = 8; f[PNF_LOAD] = 110; f[PNF_IMPASTO] = 95; f[PNF_SPEC] = 75;
        f[PNF_GLOSS] = 55; f[PNF_SOFT] = 4; f[PNF_WOBBLE] = 55; f[PNF_DRY] = 22;
        f[PNF_DETAIL] = 45; f[PNF_HSMOOTH] = 1.8f;
        f[PNF_FOLLOW] = 70; f[PNF_SCATTER] = 25; f[PNF_EDGE] = 75; f[PNF_TWOTONE] = 60;
        f[PNF_WET] = 40; f[PNF_SHADE] = 65; f[PNF_COLVAR] = 30; f[PNF_TEXDEPTH] = 30;
        f[PNF_CURVE] = 15;
        break;
    case PNT_PRESET_DRYBRUSH:
        s.shape = PNT_SHAPE_FAN; s.surface = PNT_SURF_LINEN;
        f[PNF_DRY] = 95; f[PNF_LOAD] = 35; f[PNF_BRISTLE] = 95; f[PNF_BRCOUNT] = 26;
        f[PNF_OPACITY] = 85; f[PNF_IMPASTO] = 30; f[PNF_SHOW] = 90; f[PNF_TEXDEPTH] = 80;
        f[PNF_TEXSCALE] = 6; f[PNF_BLOCKOP] = 30; f[PNF_SCRUB] = 85; f[PNF_SPEC] = 15; f[PNF_UNDEROP] = 55;
        f[PNF_COVER] = 90; f[PNF_LEN] = 5.5f; f[PNF_WET] = 0; f[PNF_SOFT] = 15;
        break;
    case PNT_PRESET_BACKGROUND:
        s.shape = PNT_SHAPE_FILBERT; s.surface = PNT_SURF_PAPER;
        f[PNF_BRUSH] = 40; f[PNF_FALLOFF] = 50; f[PNF_LEN] = 3.2f; f[PNF_LOAD] = 25;
        f[PNF_IMPASTO] = 18; f[PNF_SPEC] = 8; f[PNF_SHADE] = 30; f[PNF_BRISTLE] = 30;
        f[PNF_DRY] = 20; f[PNF_OPACITY] = 96; f[PNF_MASS] = 20; f[PNF_MSHARP] = 80;
        f[PNF_BLOCKOP] = 100; f[PNF_SCRUB] = 15; f[PNF_TEXDEPTH] = 22; f[PNF_SHOW] = 20;
        f[PNF_SAT] = 122; f[PNF_CONTRAST] = 104; f[PNF_WARMCOOL] = 40; f[PNF_COLVAR] = 15;
        f[PNF_TWOTONE] = 20; f[PNF_EDGE] = 85; f[PNF_DETAIL] = 85; f[PNF_FOLLOW] = 75;
        f[PNF_SCATTER] = 8; f[PNF_WET] = 35; f[PNF_HIGH] = 35; f[PNF_UNDEROP] = 60;
        f[PNF_VARNISH] = 0; f[PNF_WOBBLE] = 22;
        pntSet3(s.underCol, 0.55f, 0.62f, 0.70f);
        pntSet3(s.canvasCol, 0.95f, 0.94f, 0.90f);
        break;
    case PNT_PRESET_UNDERPAINT:
        s.stages = PNT_STAGE_UNDER;
        f[PNF_UNDERVAL] = 100; f[PNF_SCRUB] = 70; f[PNF_LOAD] = 30; f[PNF_IMPASTO] = 30;
        f[PNF_DRY] = 60; f[PNF_SPEC] = 12; f[PNF_SHOW] = 70; f[PNF_TEXDEPTH] = 60;
        f[PNF_OPACITY] = 80; f[PNF_BRISTLE] = 75; f[PNF_PASSES] = 2;
        pntSet3(s.underCol, 0.43f, 0.26f, 0.15f);
        break;
    default: break;
    }
    return s;
}

/* ----------------------------------------------------------- parameters */

struct PainterlyParams {
    // Style as the sliders read it; the preset scales it (see pntResolve).
    float f[PNF_COUNT];
    int   preset = PNT_PRESET_ALLAPRIMA;
    int   shape = 0, surface = 0, palette = 0, stages = 0;   // 0 = from preset
    float underCol[3] = { 0.60f, 0.34f, 0.19f };
    float canvasCol[3] = { 0.925f, 0.895f, 0.815f };
    bool  underColSet = false, canvasColSet = false;         // user changed it

    int   playMode = PNT_PLAY_AUTO;
    float progress = 0.62f;       // 0..1
    float autoDur = 3.0f, autoStart = 0.30f, holdFinished = 2.0f;
    float drawOn = 0.6f;
    int   order = PNT_ORDER_DARKLIGHT;
    float orderLoose = 0.35f;

    float brushAngle = 0.6f;      // radians, direction strokes take in flat areas
    float flowSmooth = 10.0f;     // px @1080

    float lightAngle = -0.7854f;  // AE angle in radians (0 = up)
    float lightElev = 38.0f;      // degrees above the canvas
    float lightCol[3] = { 1.0f, 0.97f, 0.90f };

    float custom[4][3] = { {0.85f,0.25f,0.15f}, {0.95f,0.75f,0.2f},
                           {0.15f,0.3f,0.6f},   {0.1f,0.1f,0.12f} };

    int   timing = 2;             // 1..4 = on 1s..4s, 5 = held
    float boil = 0.35f;

    float wallCol[3] = { 0.36f, 0.35f, 0.34f };
    float wallDepth = 60.0f;      // px @1080 behind the canvas
    float wallShadow = 0.6f;
    float dust = 0.0f, dustSize = 3.0f;

    int   output = PNT_OUT_CANVAS;
    uint32_t seed = 1u;
    float time = 0.0f, fps = 24.0f;
    CamAE cam;

    PainterlyParams() { for (int i = 0; i < PNF_COUNT; ++i) f[i] = pntRange(i).def; }
};

struct PainterlyStats {
    int   strokes = 0;
    float coverage = 0.0f;        // mean paint coverage 0..1
    float progress = 0.0f;        // the progress actually used
};

// Preset x sliders. A slider at its default returns the preset's value; moving
// it scales from there (or offsets, where the default is zero).
inline PntStyle pntResolve(const PainterlyParams& P) {
    PntStyle s = pntPreset(P.preset);
    for (int i = 0; i < PNF_COUNT; ++i) {
        const PntRange& r = pntRange(i);
        float v = (r.def > 1e-4f) ? s.f[i] * (P.f[i] / r.def) : s.f[i] + P.f[i];
        s.f[i] = clampf(v, r.lo, r.hi);
    }
    if (P.shape > 0) s.shape = P.shape;
    if (P.surface > 0) s.surface = P.surface;
    if (P.palette > 0) s.palette = P.palette;
    if (P.stages > 0) s.stages = P.stages;
    if (P.underColSet)  pntSet3(s.underCol, P.underCol[0], P.underCol[1], P.underCol[2]);
    if (P.canvasColSet) pntSet3(s.canvasCol, P.canvasCol[0], P.canvasCol[1], P.canvasCol[2]);
    return s;
}

// Paint-on progress for this frame.
inline float pntProgress(const PainterlyParams& P) {
    auto ease = [](float t) { t = saturate(t); return t * t * (3.0f - 2.0f * t); };
    const float dur = std::max(0.05f, P.autoDur);
    switch (P.playMode) {
    case PNT_PLAY_PROGRESS: return saturate(P.progress);
    case PNT_PLAY_FINISHED: return 1.0f;
    case PNT_PLAY_LOOP: {
        const float period = dur + std::max(0.0f, P.holdFinished);
        float t = std::fmod(std::max(0.0f, P.time), period);
        return lerpf(saturate(P.autoStart), 1.0f, ease(t / dur));
    }
    case PNT_PLAY_AUTO:
    default:
        return lerpf(saturate(P.autoStart), 1.0f, ease(std::max(0.0f, P.time) / dur));
    }
}

/* ---------------------------------------------------------------- noise */

struct PntNoise {
    std::vector<float> t2;   // 256 x 256 lattice
    std::vector<float> t1;   // 4096 line
    void init(uint32_t seed) {
        t2.resize(65536); t1.resize(4096);
        for (uint32_t i = 0; i < 65536u; ++i) t2[i] = hash2(i, seed ^ 0x9e3779b9u);
        for (uint32_t i = 0; i < 4096u; ++i)  t1[i] = hash2(i, seed ^ 0x51ed270bu);
    }
    float n1(float x) const {
        const float fl = std::floor(x);
        const int i = (int)fl;
        const float f = x - fl;
        const float a = t1[(size_t)(i & 4095)], b = t1[(size_t)((i + 1) & 4095)];
        return a + (b - a) * f;
    }
    float n2(float x, float y) const {
        const float xf = std::floor(x), yf = std::floor(y);
        const int xi = (int)xf, yi = (int)yf;
        float fx = x - xf, fy = y - yf;
        fx = fx * fx * (3.0f - 2.0f * fx);
        fy = fy * fy * (3.0f - 2.0f * fy);
        const float* r0 = &t2[(size_t)((yi & 255) << 8)];
        const float* r1 = &t2[(size_t)(((yi + 1) & 255) << 8)];
        const int x0 = xi & 255, x1 = (xi + 1) & 255;
        const float a = r0[x0] + (r0[x1] - r0[x0]) * fx;
        const float b = r1[x0] + (r1[x1] - r1[x0]) * fx;
        return a + (b - a) * fy;
    }
};

/* ------------------------------------------------------- grade + palette */

inline float pntLuma(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }

// Mixes a painter could reach from a handful of pigments: every pair at three
// ratios, each tinted with white and shaded with the darkest pigment. Mixing is
// linear RGB (not Kubelka-Munk), which is close enough for a gamut map.
inline void pntPaletteMixes(const PntStyle& S, const PainterlyParams& P,
                            std::vector<float>& mix) {
    float pg[6][3]; int n = 0;
    auto add = [&](float r, float g, float b) { if (n < 6) { pntSet3(pg[n], r, g, b); ++n; } };
    switch (S.palette) {
    case PNT_PAL_ZORN:
        add(0.80f, 0.60f, 0.25f); add(0.83f, 0.20f, 0.13f); add(0.08f, 0.08f, 0.09f); break;
    case PNT_PAL_EARTH:
        add(0.54f, 0.27f, 0.15f); add(0.33f, 0.25f, 0.17f); add(0.80f, 0.60f, 0.25f);
        add(0.25f, 0.32f, 0.45f); break;
    case PNT_PAL_TRIAD:
        add(0.98f, 0.82f, 0.12f); add(0.72f, 0.10f, 0.22f); add(0.12f, 0.16f, 0.55f); break;
    case PNT_PAL_NIGHT:
        add(0.05f, 0.15f, 0.30f); add(0.10f, 0.42f, 0.38f); add(0.35f, 0.22f, 0.50f);
        add(0.96f, 0.85f, 0.55f); break;
    case PNT_PAL_PASTEL:
        add(0.98f, 0.78f, 0.72f); add(0.70f, 0.85f, 0.92f); add(0.80f, 0.90f, 0.70f);
        add(0.99f, 0.93f, 0.70f); add(0.45f, 0.42f, 0.60f); break;
    case PNT_PAL_CUSTOM:
        for (int i = 0; i < 4; ++i) add(P.custom[i][0], P.custom[i][1], P.custom[i][2]);
        break;
    default: return;
    }
    const float white[3] = { 0.97f, 0.96f, 0.92f };
    float dark[3] = { 0.06f, 0.06f, 0.07f };
    float dl = 9.0f;
    for (int i = 0; i < n; ++i) {
        const float l = pntLuma(pg[i][0], pg[i][1], pg[i][2]);
        if (l < dl && l < 0.2f) { dl = l; pntSet3(dark, pg[i][0], pg[i][1], pg[i][2]); }
    }
    static const float tint[4] = { 0.0f, 0.3f, 0.6f, 0.85f };
    static const float shade[3] = { 0.0f, 0.4f, 0.75f };
    auto push = [&](const float* c) {
        for (int ti = 0; ti < 4; ++ti) {
            float m[3];
            for (int k = 0; k < 3; ++k) m[k] = lerpf(c[k], white[k], tint[ti]);
            mix.push_back(m[0]); mix.push_back(m[1]); mix.push_back(m[2]);
        }
        for (int si = 1; si < 3; ++si) {
            for (int k = 0; k < 3; ++k) mix.push_back(lerpf(c[k], dark[k], shade[si]));
        }
    };
    for (int i = 0; i < n; ++i) {
        push(pg[i]);
        for (int j = i + 1; j < n; ++j) {
            for (int q = 1; q <= 3; ++q) {
                float c[3];
                for (int k = 0; k < 3; ++k) c[k] = lerpf(pg[i][k], pg[j][k], 0.25f * (float)q);
                push(c);
            }
        }
    }
    push(white);
}

enum { PNT_LUT_N = 17 };

inline void pntBuildLUT(const PntStyle& S, const PainterlyParams& P, std::vector<float>& lut) {
    const int N = PNT_LUT_N;
    lut.resize((size_t)N * N * N * 3);
    std::vector<float> mix;
    const float palStr = S.f[PNF_PALSTR] / 100.0f;
    if (S.palette != PNT_PAL_OFF && palStr > 0.001f) pntPaletteMixes(S, P, mix);
    const int nm = (int)(mix.size() / 3);
    const float sat = S.f[PNF_SAT] / 100.0f, con = S.f[PNF_CONTRAST] / 100.0f;
    const float wc = S.f[PNF_WARMCOOL] / 100.0f;
    for (int bi = 0; bi < N; ++bi) for (int gi = 0; gi < N; ++gi) for (int ri = 0; ri < N; ++ri) {
        float r = (float)ri / (N - 1), g = (float)gi / (N - 1), b = (float)bi / (N - 1);
        float l = pntLuma(r, g, b);
        r = l + (r - l) * sat; g = l + (g - l) * sat; b = l + (b - l) * sat;
        r = 0.46f + (r - 0.46f) * con; g = 0.46f + (g - 0.46f) * con; b = 0.46f + (b - 0.46f) * con;
        // lights lean warm, shadows lean cool
        const float tw = (l - 0.48f) * 2.0f * wc;
        r += tw * 0.10f; g += tw * 0.025f; b -= tw * 0.13f;
        r = saturate(r); g = saturate(g); b = saturate(b);
        if (nm > 0) {
            l = pntLuma(r, g, b);
            float sr = 0, sg = 0, sb = 0, sw = 0;
            for (int m = 0; m < nm; ++m) {
                const float* c = &mix[(size_t)m * 3];
                const float ml = pntLuma(c[0], c[1], c[2]);
                const float d0 = (l - ml) * 0.55f;
                const float d1 = (r - l) - (c[0] - ml), d2 = (b - l) - (c[2] - ml);
                const float d3 = (g - l) - (c[1] - ml);
                const float d = d0 * d0 + d1 * d1 + d2 * d2 + d3 * d3 + 2e-4f;
                const float wgt = 1.0f / (d * d * d);
                sr += c[0] * wgt; sg += c[1] * wgt; sb += c[2] * wgt; sw += wgt;
            }
            sr /= sw; sg /= sw; sb /= sw;
            // keep the value structure of the picture: palettes limit hue, not tone
            const float ml = std::max(0.02f, pntLuma(sr, sg, sb));
            const float k = lerpf(1.0f, clampf(l / ml, 0.5f, 1.8f), 0.7f);
            sr = saturate(sr * k); sg = saturate(sg * k); sb = saturate(sb * k);
            r = lerpf(r, sr, palStr); g = lerpf(g, sg, palStr); b = lerpf(b, sb, palStr);
        }
        float* o = &lut[((size_t)(bi * N + gi) * N + ri) * 3];
        o[0] = r; o[1] = g; o[2] = b;
    }
}

inline void pntLUT(const std::vector<float>& lut, float r, float g, float b, float* out) {
    const int N = PNT_LUT_N;
    const float fr = saturate(r) * (N - 1), fg = saturate(g) * (N - 1), fb = saturate(b) * (N - 1);
    int ri = (int)fr, gi = (int)fg, bi = (int)fb;
    if (ri > N - 2) ri = N - 2;
    if (gi > N - 2) gi = N - 2;
    if (bi > N - 2) bi = N - 2;
    const float tr = fr - ri, tg = fg - gi, tb = fb - bi;
    const float* p = &lut[((size_t)(bi * N + gi) * N + ri) * 3];
    const size_t sG = (size_t)N * 3, sB = (size_t)N * N * 3;
    for (int k = 0; k < 3; ++k) {
        const float c00 = p[k] + (p[3 + k] - p[k]) * tr;
        const float c10 = p[sG + k] + (p[sG + 3 + k] - p[sG + k]) * tr;
        const float c01 = p[sB + k] + (p[sB + 3 + k] - p[sB + k]) * tr;
        const float c11 = p[sB + sG + k] + (p[sB + sG + 3 + k] - p[sB + sG + k]) * tr;
        const float c0 = c00 + (c10 - c00) * tg, c1 = c01 + (c11 - c01) * tg;
        out[k] = c0 + (c1 - c0) * tb;
    }
}

/* ------------------------------------------------------------- the canvas */

struct PntCanvas {
    int w = 0, h = 0;
    Plane R, G, B;     // paint colour
    Plane H;           // paint thickness (impasto height)
    Plane Cv;          // paint coverage
    Plane Hb;          // the height map again, smoothed to stroke scale
    Plane Gl;          // how glossy (thick) the paint is, for the specular
    Plane W;           // surface texture 0..1
};

struct PntStrokeSeed { float x, y, order; uint32_t id; };

// One brush stroke into the canvas. (px,py) centre, (c,s) heading, a0..a1 the
// extent along the heading, hw the half width, kc half the curvature.
struct PntStrokeDraw {
    float px, py, c, s, a0, a1, uMax, hw, kc;
    float col[3];
    float load, opacity, dryMul, wobSeed, brSeed, brCount, rag;
};

struct PntBrush {
    int   shape;
    float bristle, dry, wobble, soft, twoTone, ridge, texGate;
    float wp[65];      // width profile along the stroke
    float dryT[65];    // how dry the brush has run along the stroke
};

inline void pntDrawStroke(PntCanvas& C, const PntNoise& NZ, const PntBrush& BR,
                          const PntStrokeDraw& d) {
    const int w = C.w, h = C.h;
    const float len = d.a1 - d.a0;
    if (len < 0.5f || d.hw < 0.4f || d.uMax <= 0.0f) return;
    const float invLen = 1.0f / len;
    const float amax = std::max(std::fabs(d.a0), std::fabs(d.a1));
    const float bh = d.hw * (1.05f + BR.wobble * 0.5f) + std::fabs(d.kc) * amax * amax + 1.0f;
    const float am = 0.5f * (d.a0 + d.a1), ah = 0.5f * len + 1.0f;
    const float ext = std::fabs(d.c) * (std::fabs(am) + ah) + std::fabs(d.s) * bh;
    const float eyt = std::fabs(d.s) * (std::fabs(am) + ah) + std::fabs(d.c) * bh;
    const int y0 = std::max(0, (int)std::floor(d.py - eyt)), y1 = std::min(h - 1, (int)std::ceil(d.py + eyt));
    const int xlo = std::max(0, (int)std::floor(d.px - ext)), xhi = std::min(w - 1, (int)std::ceil(d.px + ext));
    if (y0 > y1 || xlo > xhi) return;
    const float invHw = 1.0f / d.hw;
    const float endSoft = 1.0f / std::max(1.0f, d.hw * (BR.shape == PNT_SHAPE_KNIFE ? 0.12f : 0.35f));
    const float softW = std::max(std::max(0.04f, BR.soft * 0.7f), 1.3f / d.hw);
    const float invSoft = 1.0f / softW;
    const bool knife = BR.shape == PNT_SHAPE_KNIFE;
    const float wobF = 5.0f / std::max(4.0f, d.hw);     // edge wobble frequency, per px

    for (int y = y0; y <= y1; ++y) {
        const float dy = (float)y - d.py;
        float lo = (float)xlo - d.px, hi = (float)xhi - d.px;
        if (std::fabs(d.c) > 1e-4f) {
            float q0 = (am - ah - dy * d.s) / d.c, q1 = (am + ah - dy * d.s) / d.c;
            if (q0 > q1) std::swap(q0, q1);
            lo = std::max(lo, q0); hi = std::min(hi, q1);
        } else if (std::fabs(dy * d.s - am) > ah) continue;
        if (std::fabs(d.s) > 1e-4f) {
            float q0 = (dy * d.c - bh) / d.s, q1 = (dy * d.c + bh) / d.s;
            if (q0 > q1) std::swap(q0, q1);
            lo = std::max(lo, q0); hi = std::min(hi, q1);
        } else if (std::fabs(dy * d.c) > bh) continue;
        const int xa = (int)std::ceil(lo + d.px), xb = (int)std::floor(hi + d.px);
        if (xa > xb) continue;
        float* rr = C.R.row(y); float* rg = C.G.row(y); float* rb = C.B.row(y);
        float* rh = C.H.row(y); float* rc = C.Cv.row(y);
        const float* rw = C.W.row(y);
        float a = ((float)xa - d.px) * d.c + dy * d.s;
        float b = -((float)xa - d.px) * d.s + dy * d.c;
        for (int x = xa; x <= xb; ++x, a += d.c, b -= d.s) {
            const float u = (a - d.a0) * invLen;
            if (u <= 0.0f || u >= d.uMax) continue;
            const float fi = u * 64.0f;
            const int ui = (int)fi;
            const float wp = BR.wp[ui] + (BR.wp[ui + 1] - BR.wp[ui]) * (fi - (float)ui);
            if (wp <= 0.01f) continue;
            const float bb = b - d.kc * a * a;
            float v = bb * invHw / wp;
            float av = std::fabs(v);
            if (av >= 1.25f) continue;
            // ragged edge: each side wanders on its own
            if (BR.wobble > 0.0f)
                av += BR.wobble * 0.45f * (NZ.n1(a * wobF + d.wobSeed + (v > 0.0f ? 37.0f : 0.0f)) - 0.5f);
            if (av >= 1.0f) continue;
            float edge = (1.0f - av) * invSoft;
            if (edge > 1.0f) edge = 1.0f;
            // bristle streak across the width, and the brush running dry along it
            float br = knife ? NZ.n2(a * wobF * 0.8f + d.brSeed, bb * wobF * 2.5f)
                             : NZ.n1((v * 0.5f + 0.5f) * d.brCount + d.brSeed);
            const float dryU = BR.dryT[ui] * d.dryMul;
            float gate = 1.0f - BR.bristle * 0.55f * (1.0f - br)
                       + (rw[x] - 0.5f) * BR.texGate * (0.35f + dryU * 2.0f)
                       - dryU * (1.25f - br);
            if (gate <= 0.0f) continue;
            gate *= 4.0f;
            if (gate > 1.0f) gate = 1.0f;
            // the bristles do not all land or lift together: ragged ends
            const float rg0 = d.rag * NZ.n1((v * 0.5f + 0.5f) * d.brCount * 0.6f + d.brSeed + 91.0f);
            const float rg1 = d.rag * NZ.n1((v * 0.5f + 0.5f) * d.brCount * 0.6f + d.brSeed + 517.0f);
            float ends = std::min((a - d.a0) - rg0 * 0.5f, (d.a0 + len * d.uMax - a) - rg1) * endSoft;
            if (ends <= 0.0f) continue;
            if (ends > 1.0f) ends = 1.0f;
            const float al = edge * gate * ends * d.opacity;
            if (al <= 0.003f) continue;
            const float tone = 1.0f + (br - 0.5f) * BR.twoTone;
            rr[x] += (d.col[0] * tone - rr[x]) * al;
            rg[x] += (d.col[1] * tone - rg[x]) * al;
            rb[x] += (d.col[2] * tone - rb[x]) * al;
            // thickness: bristle furrows, a ridge squeezed out at the sides
            const float rd = av > 0.55f ? (av - 0.55f) * 2.2f : 0.0f;
            const float hg = d.load * (0.5f + 0.5f * lerpf(1.0f, br, BR.bristle)) * (1.0f + BR.ridge * rd)
                           * (1.0f - 0.5f * dryU) + rh[x] * 0.45f;
            rh[x] += (hg - rh[x]) * al;
            rc[x] += (1.0f - rc[x]) * al;
        }
    }
}

/* -------------------------------------------------------------- render */

inline void renderPainterly(const PainterlyParams& P, const Img& src, Img& dst,
                            PainterlyStats* stats = nullptr) {
    const int w = std::min(src.w, dst.w), h = std::min(src.h, dst.h);
    // anything outside the shared area still has to be written (gotcha 13)
    if (dst.w != w || dst.h != h) {
        for (int y = 0; y < dst.h; ++y) {
            PF_Pixel* dp = dst.row(y);
            for (int x = 0; x < dst.w; ++x) { dp[x].alpha = 0; dp[x].red = dp[x].green = dp[x].blue = 0; }
        }
    }
    if (w < 4 || h < 4) {
        for (int y = 0; y < h; ++y) std::memcpy(dst.row(y), src.row(y), sizeof(PF_Pixel) * (size_t)w);
        return;
    }

    const PntStyle S = pntResolve(P);
    const float* F = S.f;
    const float U = (float)h / 1080.0f;                    // size unit
    const float prog = pntProgress(P);
    const uint32_t seed = P.seed * 2654435761u + 77u;

    // the step the strokes are held on
    const int frame = (int)std::floor(std::max(0.0f, P.time) * std::max(1.0f, P.fps) + 0.01f);
    const int holdN = P.timing >= 5 ? 0 : std::max(1, P.timing);
    const uint32_t stepIdx = holdN > 0 ? (uint32_t)(frame / holdN) : 0u;
    const uint32_t boilSeed = seed ^ (stepIdx * 977u + 13u);
    const float boil = saturate(P.boil);

    PntNoise NZ; NZ.init(seed);

    /* ---- 1. half-resolution analysis ---- */
    const int w2 = (w + 1) / 2, h2 = (h + 1) / 2;
    const size_t n2 = (size_t)w2 * h2;
    std::vector<float> lut;
    pntBuildLUT(S, P, lut);
    std::vector<float> S3(n2 * 3), K3(n2 * 3), Sa(n2);
    Plane tE, tF, tG, Lm;
    tE.init(w2, h2); tF.init(w2, h2); tG.init(w2, h2); Lm.init(w2, h2);

    #pragma omp parallel for
    for (int y = 0; y < h2; ++y) {
        const PF_Pixel* r0 = src.row(std::min(y * 2, h - 1));
        const PF_Pixel* r1 = src.row(std::min(y * 2 + 1, h - 1));
        for (int x = 0; x < w2; ++x) {
            const int xa = std::min(x * 2, w - 1), xb = std::min(x * 2 + 1, w - 1);
            const float k = 1.0f / (4.0f * 255.0f);
            const float r = (r0[xa].red + r0[xb].red + r1[xa].red + r1[xb].red) * k;
            const float g = (r0[xa].green + r0[xb].green + r1[xa].green + r1[xb].green) * k;
            const float b = (r0[xa].blue + r0[xb].blue + r1[xa].blue + r1[xb].blue) * k;
            const size_t i = (size_t)y * w2 + x;
            Sa[i] = (r0[xa].alpha + r0[xb].alpha + r1[xa].alpha + r1[xb].alpha) * k;
            pntLUT(lut, r, g, b, &S3[i * 3]);
            Lm.v[i] = pntLuma(S3[i * 3], S3[i * 3 + 1], S3[i * 3 + 2]);
        }
    }

    // structure tensor of the luma
    #pragma omp parallel for
    for (int y = 0; y < h2; ++y) {
        const float* a = Lm.row(std::max(y - 1, 0));
        const float* b = Lm.row(y);
        const float* c = Lm.row(std::min(y + 1, h2 - 1));
        for (int x = 0; x < w2; ++x) {
            const int xl = std::max(x - 1, 0), xr = std::min(x + 1, w2 - 1);
            const float gx = ((a[xr] + 2.0f * b[xr] + c[xr]) - (a[xl] + 2.0f * b[xl] + c[xl])) * 0.25f;
            const float gy = ((c[xl] + 2.0f * c[x] + c[xr]) - (a[xl] + 2.0f * a[x] + a[xr])) * 0.25f;
            tE.at(x, y) = gx * gx; tF.at(x, y) = gx * gy; tG.at(x, y) = gy * gy;
        }
    }
    const float tSig = std::max(0.8f, P.flowSmooth * U * 0.5f);
    blurPlane(tE, tSig); blurPlane(tF, tSig); blurPlane(tG, tSig);

    // tangent (the way forms run), confidence, detail
    Plane Tx, Ty, Cf, De;
    Tx.init(w2, h2); Ty.init(w2, h2); Cf.init(w2, h2); De.init(w2, h2);
    #pragma omp parallel for
    for (int y = 0; y < h2; ++y) {
        for (int x = 0; x < w2; ++x) {
            // the running-sum blur can leave a hair below zero in flat areas, and a
            // negative here turns into NaN at the square root and poisons the field
            const float E = std::max(0.0f, tE.at(x, y)), Fv = tF.at(x, y), G = std::max(0.0f, tG.at(x, y));
            const float half = 0.5f * (E + G);
            const float disc = std::sqrt(std::max(0.0f, 0.25f * (E - G) * (E - G) + Fv * Fv));
            const float l1 = half + disc;
            float vx = Fv, vy = l1 - E;                    // gradient direction
            if (std::fabs(l1 - G) > std::fabs(vy)) { vx = l1 - G; vy = Fv; }
            const float vl = std::sqrt(vx * vx + vy * vy);
            float an = 0.0f;
            if (vl > 1e-9f && half > 1e-9f) { vx /= vl; vy /= vl; an = disc / half; }
            else { vx = 0.0f; vy = 1.0f; }
            Tx.at(x, y) = -vy; Ty.at(x, y) = vx;
            const float det = saturate(std::sqrt(E + G) * 5.0f);
            De.at(x, y) = det;
            Cf.at(x, y) = saturate(an * 1.2f) * saturate(det * 7.0f - 0.15f);
        }
    }

    // anisotropic Kuwahara: eight sectors on an ellipse laid along the tangent
    {
        const float rad = std::max(1.0f, F[PNF_MASS] * U * 0.5f);
        const float aniso = F[PNF_MANISO] / 100.0f;
        const float sharp = lerpf(60.0f, 2600.0f, (F[PNF_MSHARP] / 100.0f) * (F[PNF_MSHARP] / 100.0f));
        float tox[8][4], toy[8][4];
        for (int k = 0; k < 8; ++k) {
            const float ph = (float)k * kPI * 0.25f;
            static const float rr[4] = { 0.36f, 0.68f, 0.68f, 1.0f };
            static const float da[4] = { 0.0f, -0.22f, 0.22f, 0.0f };
            for (int j = 0; j < 4; ++j) {
                tox[k][j] = std::cos(ph + da[j]) * rr[j];
                toy[k][j] = std::sin(ph + da[j]) * rr[j];
            }
        }
        #pragma omp parallel for
        for (int y = 0; y < h2; ++y) {
            for (int x = 0; x < w2; ++x) {
                const size_t i = (size_t)y * w2 + x;
                const float tx = Tx.v[i], ty = Ty.v[i];
                const float st = 1.0f + aniso * Cf.v[i] * 1.2f;
                const float ra = rad * st, rb = rad / st;
                const float m00 = tx * ra, m01 = -ty * rb, m10 = ty * ra, m11 = tx * rb;
                const float* c0 = &S3[i * 3];
                float accR = 0, accG = 0, accB = 0, accW = 0;
                for (int k = 0; k < 8; ++k) {
                    float sr = c0[0], sg = c0[1], sb = c0[2];
                    float l0 = Lm.v[i], sl = l0, sl2 = l0 * l0;
                    for (int j = 0; j < 4; ++j) {
                        int xx = x + (int)std::floor(m00 * tox[k][j] + m01 * toy[k][j] + 0.5f);
                        int yy = y + (int)std::floor(m10 * tox[k][j] + m11 * toy[k][j] + 0.5f);
                        xx = xx < 0 ? 0 : (xx >= w2 ? w2 - 1 : xx);
                        yy = yy < 0 ? 0 : (yy >= h2 ? h2 - 1 : yy);
                        const size_t q = (size_t)yy * w2 + xx;
                        const float* c = &S3[q * 3];
                        const float l = Lm.v[q];
                        sr += c[0]; sg += c[1]; sb += c[2]; sl += l; sl2 += l * l;
                    }
                    const float var = std::max(0.0f, sl2 * 0.2f - (sl * 0.2f) * (sl * 0.2f));
                    float q = var * sharp; q *= q;
                    const float wgt = 1.0f / (1.0f + q * q);
                    accR += sr * wgt; accG += sg * wgt; accB += sb * wgt; accW += wgt;
                }
                const float inv = 1.0f / (accW * 5.0f);
                K3[i * 3] = accR * inv; K3[i * 3 + 1] = accG * inv; K3[i * 3 + 2] = accB * inv;
            }
        }
    }

    auto h2idx = [&](float x, float y) -> size_t {
        int xi = (int)(x * 0.5f), yi = (int)(y * 0.5f);
        xi = xi < 0 ? 0 : (xi >= w2 ? w2 - 1 : xi);
        yi = yi < 0 ? 0 : (yi >= h2 ? h2 - 1 : yi);
        return (size_t)yi * w2 + xi;
    };

    /* ---- 2. the ground: surface, underpainting, block-in ---- */
    PntCanvas C;
    C.w = w; C.h = h;
    C.R.init(w, h); C.G.init(w, h); C.B.init(w, h); C.H.init(w, h); C.Cv.init(w, h); C.W.init(w, h); C.Gl.init(w, h);

    const float texS = std::max(2.6f, F[PNF_TEXSCALE] * U);
    {
        const int surf = S.surface;
        const float per = surf == PNT_SURF_LINEN ? texS * 1.5f : texS;
        const float slub = surf == PNT_SURF_LINEN ? 1.0f : 0.4f;
        std::vector<float> sx((size_t)w), ax((size_t)w), sy((size_t)h), ay((size_t)h);
        std::vector<int> ix((size_t)w), iy((size_t)h);
        for (int x = 0; x < w; ++x) {
            const float uu = (float)x / per; const float fl = std::floor(uu);
            ix[(size_t)x] = (int)fl; sx[(size_t)x] = std::sin(kPI * (uu - fl));
            ax[(size_t)x] = 1.0f - slub * 0.5f + slub * hash2((uint32_t)(int)fl, 911u);
        }
        for (int y = 0; y < h; ++y) {
            const float vv = (float)y / per; const float fl = std::floor(vv);
            iy[(size_t)y] = (int)fl; sy[(size_t)y] = std::sin(kPI * (vv - fl));
            ay[(size_t)y] = 1.0f - slub * 0.5f + slub * hash2((uint32_t)(int)fl, 577u);
        }
        const float inv = 1.0f / texS;
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            float* wr = C.W.row(y);
            for (int x = 0; x < w; ++x) {
                float v;
                const float fx = (float)x, fy = (float)y;
                switch (surf) {
                case PNT_SURF_PANEL:
                    v = 0.5f + (NZ.n2(fx * inv * 0.05f, fy * inv * 0.9f) - 0.5f) * 0.9f
                             + (NZ.n2(fx * inv * 0.3f + 40.0f, fy * inv * 2.2f) - 0.5f) * 0.35f;
                    break;
                case PNT_SURF_PAPER:
                    v = 0.6f * NZ.n2(fx * inv * 0.6f, fy * inv * 0.6f)
                      + 0.4f * NZ.n2(fx * inv * 1.6f + 9.0f, fy * inv * 1.6f + 5.0f);
                    v = 0.5f + (v - 0.5f) * 1.5f;
                    break;
                case PNT_SURF_SMOOTH:
                    v = 0.5f + (NZ.n2(fx * inv, fy * inv) - 0.5f) * 0.18f;
                    break;
                default: {
                    const size_t X = (size_t)x, Y = (size_t)y;
                    v = ((ix[X] + iy[Y]) & 1)
                        ? sy[Y] * (0.5f + 0.5f * sx[X]) * ay[Y]
                        : sx[X] * (0.5f + 0.5f * sy[Y]) * ax[X];
                    v = v * 0.8f + (NZ.n2(fx * 0.45f, fy * 0.45f) - 0.5f) * (0.12f + slub * 0.16f);
                    break; }
                }
                wr[x] = saturate(v);
            }
        }
    }

    const int stages = S.stages;
    const bool mono = stages == PNT_STAGE_UNDER;
    const float wU0 = 0.0f, wU1 = 0.10f, wB0 = 0.10f, wB1 = 0.24f, wS0 = 0.24f, wS1 = 0.92f;
    const float show = F[PNF_SHOW] / 100.0f, texDepth = F[PNF_TEXDEPTH] / 100.0f;
    const float border = F[PNF_BORDER] * U;
    const float udark[3] = { S.underCol[0] * 0.28f, S.underCol[1] * 0.26f, S.underCol[2] * 0.26f };
    // one pigment from dark to wiped-back canvas, for the value study
    auto monoRamp = [&](float l, float* o) {
        l = saturate(l);
        for (int k = 0; k < 3; ++k) {
            const float light = lerpf(S.underCol[k], S.canvasCol[k], 0.78f);
            o[k] = l < 0.5f ? lerpf(udark[k], S.underCol[k], l * 2.0f)
                            : lerpf(S.underCol[k], light, (l - 0.5f) * 2.0f);
        }
    };

    {
        const float qU = saturate((prog - wU0) / (wU1 - wU0));
        const float qB = (stages == PNT_STAGE_UNDER) ? 0.0f : saturate((prog - wB0) / (wB1 - wB0));
        const float underOp = F[PNF_UNDEROP] / 100.0f, underVal = F[PNF_UNDERVAL] / 100.0f;
        const float blockOp = F[PNF_BLOCKOP] / 100.0f, scrub = F[PNF_SCRUB] / 100.0f;
        const float loose = std::max(0.25f, saturate(P.orderLoose));
        const int order = P.order;
        const float sc = std::cos(P.brushAngle), ss = std::sin(P.brushAngle);
        const float invU = 1.0f / U;
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            float* rr = C.R.row(y); float* rg = C.G.row(y); float* rb = C.B.row(y);
            float* rh = C.H.row(y); float* rc = C.Cv.row(y);
            const float* rw = C.W.row(y);
            const float fy = std::min((float)y * 0.5f, (float)(h2 - 1));
            const int ya = (int)fy, yb = std::min(ya + 1, h2 - 1);
            const float ty = fy - (float)ya;
            for (int x = 0; x < w; ++x) {
                const float fx = std::min((float)x * 0.5f, (float)(w2 - 1));
                const int xa = (int)fx, xb = std::min(xa + 1, w2 - 1);
                const float tx = fx - (float)xa;
                const size_t i00 = (size_t)ya * w2 + xa, i10 = (size_t)ya * w2 + xb;
                const size_t i01 = (size_t)yb * w2 + xa, i11 = (size_t)yb * w2 + xb;
                const float w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
                float kc[3];
                for (int k = 0; k < 3; ++k)
                    kc[k] = K3[i00 * 3 + k] * w00 + K3[i10 * 3 + k] * w10 + K3[i01 * 3 + k] * w01 + K3[i11 * 3 + k] * w11;
                const float sa = Sa[i00] * w00 + Sa[i10] * w10 + Sa[i01] * w01 + Sa[i11] * w11;
                const float lum = pntLuma(kc[0], kc[1], kc[2]);
                // scrubbed streaks along the brush direction
                const float ax = ((float)x * sc + (float)y * ss) * invU, bx = (-(float)x * ss + (float)y * sc) * invU;
                const float st1 = NZ.n2(ax * 0.006f, bx * 0.11f);
                const float st2 = NZ.n2(ax * 0.011f + 31.0f, bx * 0.16f + 17.0f);
                // where the wash has reached
                float sp;
                switch (order) {
                case PNT_ORDER_TOPDOWN:   sp = (float)y / (float)h; break;
                case PNT_ORDER_LEFTRIGHT: sp = (float)x / (float)w; break;
                case PNT_ORDER_CENTRE: {
                    const float dx = ((float)x - w * 0.5f) / (float)w, dyy = ((float)y - h * 0.5f) / (float)w;
                    sp = saturate(std::sqrt(dx * dx + dyy * dyy) * 1.75f); break; }
                default: sp = saturate(((float)x / (float)w) * 0.6f + ((float)y / (float)h) * 0.4f); break;
                }
                const float fld = lerpf(sp, NZ.n2(ax * 0.004f + 7.0f, bx * 0.05f + 3.0f), loose);
                float rvU = saturate((qU * 1.14f - fld) * 8.0f);
                float rvB = saturate((qB * 1.14f - fld) * 8.0f);
                if (qU >= 1.0f) rvU = 1.0f;
                if (qB >= 1.0f) rvB = 1.0f;
                float bm = 1.0f;
                if (border > 0.5f) {
                    const float ed = std::min(std::min((float)x, (float)(w - 1 - x)), std::min((float)y, (float)(h - 1 - y)));
                    bm = saturate((ed - border * (0.55f + 0.9f * st2)) / (border * 0.25f + 1.0f));
                }
                const float thinTex = 1.0f - show * 0.55f * saturate((rw[x] - 0.45f) * 2.2f) * texDepth;
                // underpainting: a toned wash, optionally worked up into a value study
                float dens = underOp * lerpf(1.0f, 1.0f - 0.85f * lum, underVal)
                           * (1.0f - scrub * 0.55f * st1) * thinTex * rvU * bm;
                dens = saturate(dens);
                float col[3];
                for (int k = 0; k < 3; ++k) {
                    const float ut = lerpf(S.underCol[k], udark[k], underVal * (1.0f - lum) * (1.0f - lum));
                    col[k] = lerpf(S.canvasCol[k], ut, dens);
                }
                // block-in: the Kuwahara masses scrubbed in thin
                float ba = blockOp * (1.0f - scrub * 0.6f * st2) * thinTex * rvB * bm * sa;
                ba = saturate(ba);
                rr[x] = lerpf(col[0], kc[0], ba);
                rg[x] = lerpf(col[1], kc[1], ba);
                rb[x] = lerpf(col[2], kc[2], ba);
                rh[x] = 0.04f * dens + 0.07f * ba;
                rc[x] = std::max(dens * 0.85f, ba);
            }
        }
    }

    /* ---- 3. strokes, large to small ---- */
    int strokeCount = 0;
    if (prog > wS0) {
        const int nP = std::max(1, std::min(5, (int)(F[PNF_PASSES] + 0.5f)));
        const bool doHigh = (stages == PNT_STAGE_ALL) && F[PNF_HIGH] > 0.5f;
        const bool doStrokes = stages != PNT_STAGE_BLOCKIN;
        const float cover = F[PNF_COVER] / 100.0f;
        const float detailSens = F[PNF_DETAIL] / 100.0f;
        const float follow = F[PNF_FOLLOW] / 100.0f;
        const float scatter = F[PNF_SCATTER] * kPI / 180.0f;
        const float curveAmt = F[PNF_CURVE] / 100.0f;
        const float lenVar = F[PNF_LENVAR] / 100.0f;
        const float edgeTol = lerpf(1.6f, 0.07f, std::sqrt(F[PNF_EDGE] / 100.0f));
        const float colVar = F[PNF_COLVAR] / 100.0f;
        const float wet = F[PNF_WET] / 100.0f;
        const float drawOn = saturate(P.drawOn);
        const float loose = saturate(P.orderLoose);
        const float bdx = std::cos(P.brushAngle), bdy = std::sin(P.brushAngle);

        PntBrush BR;
        BR.shape = S.shape;
        BR.bristle = F[PNF_BRISTLE] / 100.0f;
        BR.dry = F[PNF_DRY] / 100.0f;
        BR.wobble = F[PNF_WOBBLE] / 100.0f;
        BR.soft = F[PNF_SOFT] / 100.0f;
        BR.twoTone = F[PNF_TWOTONE] / 100.0f * 0.5f;
        BR.ridge = S.shape == PNT_SHAPE_KNIFE ? 0.7f : 0.35f;
        BR.texGate = texDepth * (0.25f + 0.75f * show);
        float lenMul = F[PNF_LEN];
        for (int i = 0; i <= 64; ++i) {
            const float u = (float)i / 64.0f, c = 2.0f * u - 1.0f;
            float wp = 1.0f;
            switch (S.shape) {
            case PNT_SHAPE_ROUND:   wp = std::sqrt(std::max(0.0f, 1.0f - c * c * c * c)) * (1.0f - 0.35f * u * u); break;
            case PNT_SHAPE_FILBERT: wp = std::pow(std::max(0.0f, 1.0f - c * c * c * c * c * c), 0.5f); break;
            case PNT_SHAPE_DAB:     wp = std::sqrt(std::max(0.0f, 1.0f - c * c)); break;
            case PNT_SHAPE_FAN:     wp = 0.62f + 0.38f * u; break;
            default: wp = 0.8f + 0.2f * std::sin(kPI * u); break;
            }
            BR.wp[i] = wp;
            BR.dryT[i] = BR.dry * 0.95f * std::pow(u, 1.35f);
        }
        if (S.shape == PNT_SHAPE_DAB) lenMul = std::min(lenMul, 2.4f);

        // direction a stroke takes at a point, given the way it is already going
        auto fieldDir = [&](float x, float y, float rx, float ry, float& ox, float& oy) {
            const size_t i = h2idx(x, y);
            float tx = Tx.v[i], ty = Ty.v[i];
            if (tx * rx + ty * ry < 0.0f) { tx = -tx; ty = -ty; }
            const float k = follow * Cf.v[i];
            ox = rx + (tx - rx) * k; oy = ry + (ty - ry) * k;
            const float l = std::sqrt(ox * ox + oy * oy);
            if (l > 1e-5f) { ox /= l; oy /= l; } else { ox = rx; oy = ry; }
        };

        const int nTotal = nP + (doHigh ? 1 : 0);
        std::vector<PntStrokeSeed> seeds;
        for (int p = 0; p < nTotal; ++p) {
            const bool high = p >= nP;
            if (!high && !doStrokes) continue;
            // this pass's slice of the paint-on
            float pw0, pw1;
            if (high) { pw0 = wS1; pw1 = 1.0f; }
            else { pw0 = lerpf(wS0, wS1, (float)p / (float)nP); pw1 = lerpf(wS0, wS1, (float)(p + 1) / (float)nP); }
            if (prog <= pw0) continue;

            float bw = F[PNF_BRUSH] * U * std::pow(F[PNF_FALLOFF] / 100.0f, (float)(high ? nP - 1 : p));
            if (high) bw *= 0.75f;
            bw = std::max(2.2f, bw);
            const float grid = std::max(2.0f, bw * (high ? 1.5f : 0.88f) / std::sqrt(std::max(0.2f, cover)));
            const int gw = (int)std::ceil((float)w / grid) + 1, gh = (int)std::ceil((float)h / grid) + 1;
            const float fine = nP > 1 ? (float)std::min(p, nP - 1) / (float)(nP - 1) : 0.0f;
            const float thr = (float)p / (float)nP * 0.62f;
            const float* ref = (fine > 0.6f || high) ? S3.data() : K3.data();
            const uint32_t pseed = seed + (uint32_t)p * 7919u;
            const float highThr = F[PNF_HTHRESH] / 100.0f, highAmt = F[PNF_HIGH] / 100.0f;

            seeds.clear();
            for (int gy = 0; gy < gh; ++gy) for (int gx = 0; gx < gw; ++gx) {
                const uint32_t id = (uint32_t)(gy * gw + gx) * 2246822519u + pseed;
                const uint32_t bid = id ^ boilSeed;
                // anchored to its cell; only the boil share moves on a step
                const float jx = lerpf(hash1(id + 1u), hash1(bid + 11u), boil * 0.6f);
                const float jy = lerpf(hash1(id + 2u), hash1(bid + 12u), boil * 0.6f);
                const float x = ((float)gx + jx) * grid - grid * 0.5f;
                const float y = ((float)gy + jy) * grid - grid * 0.5f;
                if (x < -bw || y < -bw || x > (float)w + bw || y > (float)h + bw) continue;
                const size_t hi = h2idx(x, y);
                if (Sa[hi] < 0.5f) continue;
                if (border > 0.5f) {
                    const float ed = std::min(std::min(x, (float)w - x), std::min(y, (float)h - y));
                    if (ed < border * (0.4f + 0.8f * hash1(id + 9u))) continue;
                }
                const float det = De.v[hi];
                const float lum = Lm.v[hi];
                if (high) {
                    const float kl = pntLuma(K3[hi * 3], K3[hi * 3 + 1], K3[hi * 3 + 2]);
                    // an accent, not a carpet: only where the spot outshines its surroundings
                    if (lum < highThr || (lum < kl + 0.03f && det < 0.3f)) continue;
                    if (hash1(id + 5u) > highAmt * (0.4f + 1.2f * (lum - highThr) / std::max(0.02f, 1.0f - highThr))) continue;
                } else if (p > 0) {
                    const float need = smoothstepf(thr - 0.12f, thr + 0.12f, det + (hash1(id + 5u) - 0.5f) * 0.2f);
                    if (hash1(id + 6u) > lerpf(1.0f, need, detailSens)) continue;
                }
                float sp;
                switch (P.order) {
                case PNT_ORDER_TOPDOWN:   sp = y / (float)h; break;
                case PNT_ORDER_LEFTRIGHT: sp = x / (float)w; break;
                case PNT_ORDER_CENTRE: {
                    const float dx = (x - w * 0.5f) / (float)w, dy = (y - h * 0.5f) / (float)w;
                    sp = std::sqrt(dx * dx + dy * dy) * 1.75f; break; }
                case PNT_ORDER_DARKLIGHT: sp = lum; break;
                default: sp = hash1(id + 7u); break;
                }
                PntStrokeSeed sd;
                sd.x = x; sd.y = y; sd.id = id;
                sd.order = saturate(lerpf(saturate(sp), hash1(id + 7u), P.order == PNT_ORDER_RANDOM ? 1.0f : loose));
                seeds.push_back(sd);
            }
            std::sort(seeds.begin(), seeds.end(), [](const PntStrokeSeed& a, const PntStrokeSeed& b) {
                return a.order != b.order ? a.order < b.order : a.id < b.id; });

            const float span = pw1 - pw0;
            const float drawDur = span * (0.02f + 0.16f * drawOn);
            for (size_t si = 0; si < seeds.size(); ++si) {
                const PntStrokeSeed& sd = seeds[si];
                const float appear = pw0 + sd.order * (span - drawDur);
                if (prog <= appear) continue;
                const float fdraw = prog >= 1.0f ? 1.0f : saturate((prog - appear) / drawDur);
                const uint32_t id = sd.id, bid = id ^ boilSeed;
                const size_t hi = h2idx(sd.x, sd.y);
                const float det = De.v[hi];

                PntStrokeDraw d;
                d.px = sd.x; d.py = sd.y;
                // colour from the image under the centre
                float col[3] = { ref[hi * 3], ref[hi * 3 + 1], ref[hi * 3 + 2] };
                const float refc[3] = { col[0], col[1], col[2] };

                // heading: the painter's hatching direction, bent onto the forms
                float ang = (hash1(id + 21u) - 0.5f) * 2.0f * scatter
                          + (NZ.n2(sd.x / (260.0f * U), sd.y / (260.0f * U)) - 0.5f) * scatter * 2.5f
                          + (hash1(bid + 22u) - 0.5f) * boil * 0.5f;
                float rx = bdx * std::cos(ang) - bdy * std::sin(ang);
                float ry = bdx * std::sin(ang) + bdy * std::cos(ang);
                float dx0, dy0;
                fieldDir(sd.x, sd.y, rx, ry, dx0, dy0);

                const float sizeK = high ? 1.0f : 1.0f - 0.45f * detailSens * det;
                d.hw = std::max(1.1f, bw * 0.5f * sizeK * (0.85f + 0.3f * hash1(id + 23u)));
                float halfLen = d.hw * lenMul * (high ? 0.6f : 1.0f)
                              * (1.0f - lenVar * 0.6f * hash1(id + 24u)) * (1.0f - 0.4f * detailSens * det);
                halfLen = std::max(d.hw * 0.9f, halfLen);

                // walk both ways: stop at a colour edge, note how the field turns
                const int nSt = 4;
                const float stepL = halfLen / (float)nSt;
                float ext[2], turn[2];
                for (int side = 0; side < 2; ++side) {
                    const float sg = side == 0 ? 1.0f : -1.0f;
                    float qx = sd.x, qy = sd.y, ddx = dx0 * sg, ddy = dy0 * sg;
                    float e = halfLen, tsum = 0.0f;
                    for (int k = 1; k <= nSt; ++k) {
                        qx += ddx * stepL; qy += ddy * stepL;
                        if (qx < 0.0f || qy < 0.0f || qx > (float)(w - 1) || qy > (float)(h - 1)) break;
                        const size_t qi = h2idx(qx, qy);
                        const float er = ref[qi * 3] - refc[0], eg = ref[qi * 3 + 1] - refc[1], eb = ref[qi * 3 + 2] - refc[2];
                        if (er * er + eg * eg + eb * eb > edgeTol * edgeTol) { e = ((float)k - 0.5f) * stepL; break; }
                        float nx, ny;
                        fieldDir(qx, qy, ddx, ddy, nx, ny);
                        tsum += std::atan2(ddx * ny - ddy * nx, ddx * nx + ddy * ny);
                        ddx = nx; ddy = ny;
                    }
                    ext[side] = std::max(e, d.hw * 0.7f);
                    turn[side] = tsum;
                }
                float kappa = 0.5f * (turn[0] / std::max(1.0f, ext[0]) - turn[1] / std::max(1.0f, ext[1])) * curveAmt;
                const float maxK = 1.1f / std::max(4.0f, ext[0] + ext[1]);
                kappa = clampf(kappa, -maxK, maxK);
                d.c = dx0; d.s = dy0;
                d.a0 = -ext[1]; d.a1 = ext[0];
                d.kc = 0.5f * kappa;
                d.uMax = drawOn > 0.001f ? fdraw : 1.0f;

                // broken colour: every stroke is mixed a little differently
                if (colVar > 0.0f) {
                    const float vv = (hash1(id + 31u) - 0.5f) * colVar * 0.5f;
                    const float hv = (hash1(id + 32u) - 0.5f) * colVar * 0.3f;
                    col[0] = col[0] * (1.0f + vv) + hv;
                    col[1] = col[1] * (1.0f + vv) - hv * 0.2f;
                    col[2] = col[2] * (1.0f + vv) - hv;
                }
                if (high) {
                    const float hb = F[PNF_HBRIGHT] / 100.0f;
                    col[0] += (1.0f - col[0]) * hb * 0.75f;
                    col[1] += (0.97f - col[1]) * hb * 0.7f;
                    col[2] += (0.88f - col[2]) * hb * 0.6f;
                }
                // wet in wet: the brush picks up what is already on the canvas
                if (wet > 0.0f && !high) {
                    const int cx = std::min(w - 1, std::max(0, (int)sd.x)), cy = std::min(h - 1, std::max(0, (int)sd.y));
                    const float k = wet * 0.45f;
                    col[0] = lerpf(col[0], C.R.at(cx, cy), k);
                    col[1] = lerpf(col[1], C.G.at(cx, cy), k);
                    col[2] = lerpf(col[2], C.B.at(cx, cy), k);
                }
                if (mono) monoRamp(pntLuma(col[0], col[1], col[2]), col);
                for (int k = 0; k < 3; ++k) d.col[k] = saturate(col[k]);

                d.load = F[PNF_LOAD] / 100.0f * (0.75f + 0.5f * hash1(id + 41u)) * (high ? 1.6f : 1.0f)
                       * (0.7f + 0.3f * (1.0f - fine));
                d.opacity = F[PNF_OPACITY] / 100.0f;
                d.dryMul = high ? 0.3f : 0.6f + 0.8f * hash1(id + 42u);
                d.wobSeed = hash1(id + 43u) * 3000.0f;
                d.brSeed = hash1(id + 44u) * 3000.0f + (boil > 0.0f ? hash1(bid + 45u) * 64.0f * boil : 0.0f);
                // a streak narrower than a couple of pixels is only noise
                d.brCount = std::max(2.0f, std::min(d.hw * 2.0f / 2.6f,
                            F[PNF_BRCOUNT] * (0.35f + 0.65f * d.hw / std::max(1.0f, F[PNF_BRUSH] * U * 0.5f))));
                d.rag = (S.shape == PNT_SHAPE_KNIFE ? 0.5f : (S.shape == PNT_SHAPE_DAB ? 0.3f : 1.3f))
                      * d.hw * (0.4f + 0.6f * BR.bristle);
                pntDrawStroke(C, NZ, BR, d);
                ++strokeCount;
            }
        }
    }

    if (stats) {
        double cv = 0.0;
        for (size_t i = 0; i < C.Cv.v.size(); ++i) cv += C.Cv.v[i];
        stats->coverage = (float)(cv / (double)C.Cv.v.size());
        stats->strokes = strokeCount;
        stats->progress = prog;
    }

    /* ---- 4. light the relief ---- */
    {
        const float imp = F[PNF_IMPASTO] / 100.0f;
        const float kS = lerpf(14.0f, 1.5f, show);
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            float* rh = C.H.row(y); const float* rw = C.W.row(y);
            float* rgl = C.Gl.row(y);
            for (int x = 0; x < w; ++x) {
                const float thin = 1.0f / (1.0f + rh[x] * kS);
                rgl[x] = saturate(rh[x] * 1.5f - 0.12f);
                rh[x] = rh[x] * imp + (rw[x] - 0.5f) * texDepth * 0.42f * thin;
            }
        }
        if (F[PNF_HSMOOTH] > 0.2f) blurPlane(C.H, std::max(0.75f, F[PNF_HSMOOTH] * std::sqrt(U)));
        // Relief at two scales. The fine one is bristle furrows and weave; the
        // broad one is the body of each stroke, which is what still reads as
        // thick paint when the frame is small. W is finished with after this
        // loop's last use below, so the broad copy lives in its own plane.
        C.Hb = C.H;
        blurPlane(C.Hb, (2.2f + F[PNF_HSMOOTH]) * std::sqrt(U));
    }
    if (P.output != PNT_OUT_HEIGHT) {
        const float hpx = 2.4f * std::max(0.35f, U);        // height in px of one unit
        const float bump = hpx / std::max(0.5f, U) * 0.5f;  // slope per unit difference
        const float el = clampf(P.lightElev, 4.0f, 89.0f) * kPI / 180.0f;
        const float lxy = std::cos(el), lz = std::sin(el);
        const float lx = std::cos(P.lightAngle - kPI * 0.5f) * lxy;
        const float ly = std::sin(P.lightAngle - kPI * 0.5f) * lxy;
        const float shadeK = F[PNF_SHADE] / 100.0f;
        const float specK = F[PNF_SPEC] / 100.0f * 1.35f;
        const float shin = 6.0f + F[PNF_GLOSS] * 1.1f;
        const float varnish = F[PNF_VARNISH] / 100.0f;
        const float ex = P.cam.px, ey = P.cam.py, ez = P.cam.pz;
        const int step = std::max(1, (int)(U + 0.5f));
        const float stepK = 1.0f / (float)step;
        // on a small frame the bristle furrows are a pixel or two wide and shade
        // as grit, so the fine relief gives way to the stroke-sized one
        const float fineK = 0.7f * clampf(U * 1.15f, 0.35f, 1.0f);
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            const float* h0 = C.H.row(std::max(y - step, 0));
            const float* h1 = C.H.row(y);
            const float* h2r = C.H.row(std::min(y + step, h - 1));
            const float* b0 = C.Hb.row(std::max(y - step, 0));
            const float* b1 = C.Hb.row(y);
            const float* b2 = C.Hb.row(std::min(y + step, h - 1));
            float* rr = C.R.row(y); float* rg = C.G.row(y); float* rb = C.B.row(y);
            const float* rw = C.W.row(y); const float* rc = C.Cv.row(y);
            const float* rgl = C.Gl.row(y);
            for (int x = 0; x < w; ++x) {
                const int xl = std::max(x - step, 0), xr = std::min(x + step, w - 1);
                const float gx = ((h1[xr] - h1[xl]) * fineK + (b1[xr] - b1[xl]) * 0.8f) * bump * stepK;
                const float gy = ((h2r[x] - h0[x]) * fineK + (b2[x] - b0[x]) * 0.8f) * bump * stepK;
                // the glint rides the body of the stroke; fed the fine relief it
                // turns into glitter
                const float sgx = ((h1[xr] - h1[xl]) * 0.2f + (b1[xr] - b1[xl]) * 1.5f) * bump * stepK;
                const float sgy = ((h2r[x] - h0[x]) * 0.2f + (b2[x] - b0[x]) * 1.5f) * bump * stepK;
                // surface normal faces the viewer (-z); slopes tip it
                const float inl = 1.0f / std::sqrt(gx * gx + gy * gy + 1.0f);
                const float nx = -gx * inl, ny = -gy * inl, nz = -inl;
                const float ndl = nx * lx + ny * ly + nz * (-lz);
                float sh = 1.0f + shadeK * (ndl / lz - 1.0f);
                sh = clampf(sh, 0.55f, 1.7f);
                float r = rr[x], g = rg[x], b = rb[x];
                // thin paint rubbed off the tops of the threads
                const float thinC = show * 0.3f * texDepth * (1.0f - saturate(rc[x] * 0.5f + h1[x] * 2.0f))
                                  * saturate((rw[x] - 0.55f) * 2.5f);
                r = lerpf(r, S.canvasCol[0], thinC); g = lerpf(g, S.canvasCol[1], thinC); b = lerpf(b, S.canvasCol[2], thinC);
                r *= sh; g *= sh; b *= sh;
                if (varnish > 0.0f) {
                    r = 0.5f + (r - 0.5f) * (1.0f + 0.1f * varnish);
                    g = 0.5f + (g - 0.5f) * (1.0f + 0.1f * varnish);
                    b = 0.5f + (b - 0.5f) * (1.0f + 0.1f * varnish);
                }
                if (specK > 0.0f) {
                    float vx = ex - (float)x, vy = ey - (float)y, vz = ez;
                    const float vl = 1.0f / std::sqrt(vx * vx + vy * vy + vz * vz);
                    vx *= vl; vy *= vl; vz *= vl;
                    float hx = lx + vx, hy = ly + vy, hz = -lz + vz;
                    const float hl = 1.0f / std::sqrt(hx * hx + hy * hy + hz * hz + 1e-9f);
                    const float sl = 1.0f / std::sqrt(sgx * sgx + sgy * sgy + 1.0f);
                    const float ndh = (-sgx * hx - sgy * hy - hz) * sl * hl;
                    if (ndh > 0.55f) {
                        const float gl = lerpf(rgl[x], 1.0f, varnish * 0.8f);
                        const float sp = std::pow(ndh, shin) * specK * gl;
                        r += sp * P.lightCol[0]; g += sp * P.lightCol[1]; b += sp * P.lightCol[2];
                    }
                }
                rr[x] = r; rg[x] = g; rb[x] = b;
            }
        }
    } else {
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            const float* hr = C.H.row(y);
            float* rr = C.R.row(y); float* rg = C.G.row(y); float* rb = C.B.row(y);
            for (int x = 0; x < w; ++x) {
                const float v = saturate(0.18f + hr[x] * 1.5f);
                rr[x] = v; rg[x] = v; rb[x] = v;
            }
        }
    }

    /* ---- 5. the canvas in space ---- */
    const CamAE& cam = P.cam;
    bool neutral = true;
    {
        const float cx[4] = { 0, (float)w, (float)w, 0 }, cy[4] = { 0, 0, (float)h, (float)h };
        for (int i = 0; i < 4; ++i) {
            float sx, sy, dp;
            if (!cam.project(cx[i], cy[i], 0.0f, sx, sy, dp) ||
                std::fabs(sx - cx[i]) > 0.01f || std::fabs(sy - cy[i]) > 0.01f) neutral = false;
        }
    }
    const bool paintOnly = P.output == PNT_OUT_PAINT;

    if (neutral) {
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            PF_Pixel* dp = dst.row(y);
            const float* rr = C.R.row(y); const float* rg = C.G.row(y); const float* rb = C.B.row(y);
            const float* rc = C.Cv.row(y);
            for (int x = 0; x < w; ++x) {
                dp[x].alpha = paintOnly ? to8(rc[x]) : 255;
                dp[x].red = to8(rr[x]); dp[x].green = to8(rg[x]); dp[x].blue = to8(rb[x]);
            }
        }
    } else {
        const float wallZ = std::max(1.0f, P.wallDepth * U);
        const float el = clampf(P.lightElev, 4.0f, 89.0f) * kPI / 180.0f;
        const float lx = std::cos(P.lightAngle - kPI * 0.5f), ly = std::sin(P.lightAngle - kPI * 0.5f);
        const float shOff = std::min(3.0f, std::cos(el) / std::sin(el)) * wallZ;
        const float pen = wallZ * 0.35f + 2.0f * U;
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            PF_Pixel* dp = dst.row(y);
            for (int x = 0; x < w; ++x) {
                const float u = ((float)x - cam.cx) / cam.dist, v = ((float)y - cam.cy) / cam.dist;
                const float dx = u * cam.xx + v * cam.yx + cam.zx;
                const float dy = u * cam.xy + v * cam.yy + cam.zy;
                const float dz = u * cam.xz + v * cam.yz + cam.zz;
                float r = P.wallCol[0] * 0.5f, g = P.wallCol[1] * 0.5f, b = P.wallCol[2] * 0.5f, a = paintOnly ? 0.0f : 1.0f;
                if (dz > 1e-5f) {
                    const float t = -cam.pz / dz;
                    const float X = cam.px + dx * t, Y = cam.py + dy * t;
                    const float fw = std::max(0.5f, t / cam.dist);
                    const float ec = t > 0.0f
                        ? saturate(std::min(std::min(X, (float)(w - 1) - X), std::min(Y, (float)(h - 1) - Y)) / fw + 0.5f)
                        : 0.0f;
                    float wr = 0, wg = 0, wb = 0;
                    if (ec < 1.0f && !paintOnly) {
                        const float t2 = (wallZ - cam.pz) / dz;
                        const float Xw = cam.px + dx * t2, Yw = cam.py + dy * t2;
                        // shadow of the canvas, thrown away from the light
                        const float sxp = Xw + lx * shOff, syp = Yw + ly * shOff;
                        const float qx = std::fabs(sxp - w * 0.5f) - w * 0.5f, qy = std::fabs(syp - h * 0.5f) - h * 0.5f;
                        const float sdf = std::max(qx, qy);
                        const float shd = 1.0f - saturate(P.wallShadow) * 0.62f * (1.0f - smoothstepf(-pen, pen * 1.6f, sdf));
                        const float grad = 1.0f + 0.10f * ((Xw - w * 0.5f) * lx + (Yw - h * 0.5f) * ly) / (float)h
                                         + (NZ.n2(Xw / (90.0f * U), Yw / (90.0f * U)) - 0.5f) * 0.06f;
                        wr = P.wallCol[0] * grad * shd; wg = P.wallCol[1] * grad * shd; wb = P.wallCol[2] * grad * shd;
                    }
                    if (ec > 0.0f) {
                        const float fx = clampf(X, 0.0f, (float)(w - 1)), fy = clampf(Y, 0.0f, (float)(h - 1));
                        const int x0 = (int)fx, y0 = (int)fy;
                        const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
                        const float tx = fx - (float)x0, ty = fy - (float)y0;
                        auto bil = [&](const Plane& p) {
                            const float a0 = p.at(x0, y0) + (p.at(x1, y0) - p.at(x0, y0)) * tx;
                            const float a1 = p.at(x0, y1) + (p.at(x1, y1) - p.at(x0, y1)) * tx;
                            return a0 + (a1 - a0) * ty;
                        };
                        const float cr = bil(C.R), cg = bil(C.G), cb = bil(C.B);
                        if (paintOnly) { r = cr; g = cg; b = cb; a = bil(C.Cv) * ec; }
                        else { r = lerpf(wr, cr, ec); g = lerpf(wg, cg, ec); b = lerpf(wb, cb, ec); }
                    } else if (!paintOnly) { r = wr; g = wg; b = wb; }
                }
                dp[x].alpha = to8(a); dp[x].red = to8(r); dp[x].green = to8(g); dp[x].blue = to8(b);
            }
        }
    }

    // dust in the studio air, between the lens and the canvas
    if (P.dust > 0.005f && !paintOnly && P.output != PNT_OUT_HEIGHT) {
        const int nD = std::min(90, (int)(P.dust * 70.0f + 0.5f));
        const float D0 = cam.dist;
        for (int i = 0; i < nD; ++i) {
            const uint32_t id = seed + 5003u * (uint32_t)(i + 1);
            const float vw = (float)w * 1.4f, vh = (float)h * 1.4f;
            float bx = hash1(id) * vw + (hash1(id + 3u) - 0.5f) * 14.0f * U * P.time
                     + std::sin(P.time * (0.3f + hash1(id + 4u)) + hash1(id + 5u) * 6.28f) * 9.0f * U;
            float by = hash1(id + 1u) * vh + (3.0f + 7.0f * hash1(id + 6u)) * U * P.time;
            bx = std::fmod(bx, vw); if (bx < 0.0f) bx += vw;
            by = std::fmod(by, vh);
            const float zf = 0.10f + 0.72f * hash1(id + 2u);        // share of the way to the lens
            const float k = 1.0f - zf;                              // keep it inside the view cone
            const float wx = cam.cx + (bx - vw * 0.5f) * k, wy = cam.cy + (by - vh * 0.5f) * k;
            float sx, sy, dp;
            if (!cam.project(wx, wy, -zf * D0, sx, sy, dp)) continue;
            const float sc = cam.dist / std::max(1.0f, dp);
            const float blur = zf * 7.0f;                           // out of focus toward the lens
            const float rad = std::max(0.8f, P.dustSize * U * sc * (0.5f + hash1(id + 7u)) * (1.0f + blur));
            const float amp = 0.55f * (0.4f + 0.6f * hash1(id + 8u)) / (1.0f + blur * blur * 0.22f);
            const int xa = std::max(0, (int)(sx - rad)), xb = std::min(w - 1, (int)(sx + rad) + 1);
            const int ya = std::max(0, (int)(sy - rad)), yb = std::min(h - 1, (int)(sy + rad) + 1);
            const float ir2 = 1.0f / (rad * rad);
            for (int y = ya; y <= yb; ++y) {
                PF_Pixel* dpx = dst.row(y);
                for (int x = xa; x <= xb; ++x) {
                    const float ddx = (float)x - sx, ddy = (float)y - sy;
                    const float d2 = (ddx * ddx + ddy * ddy) * ir2;
                    if (d2 >= 1.0f) continue;
                    const float c = (1.0f - d2) * (1.0f - d2) * amp * 255.0f;
                    dpx[x].red = to8x(dpx[x].red + c * P.lightCol[0]);
                    dpx[x].green = to8x(dpx[x].green + c * P.lightCol[1]);
                    dpx[x].blue = to8x(dpx[x].blue + c * P.lightCol[2]);
                }
            }
        }
    }
}

} // namespace ztfx

#endif // ZTFX_PAINTERLY_H
