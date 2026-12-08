/*
 * ZTFX_PencilSketch.h - footage redrawn as a pencil drawing made of strokes.
 *
 * Everything visual lives here so tests/pencilsketch_preview.cpp renders the
 * very same code as the plugin.
 *
 * HOW THE DRAWING IS MADE (the order an artist works in)
 *
 *   1. READ THE FOOTAGE. Luminance, a smoothed tone map, and an XDoG-style
 *      difference of Gaussians (g(sigma) - tau * g(1.6 sigma), soft threshold
 *      through tanh) that responds on the dark side of every edge and on thin
 *      dark lines. A structure tensor of the same blurred image gives the edge
 *      tangent without the sign flip a raw gradient has on a thin line.
 *   2. CONSTRUCTION. The same detector at a coarse scale finds the big shapes.
 *      They are traced, cut into chords, and each chord is drawn as a long
 *      straight light line that runs on past both ends, more than once, a
 *      little off the true edge. That is the blocking-in.
 *   3. OUTLINES. The fine edges are traced as streamlines along the ridge of
 *      the edge response. A path is cut wherever the pencil would lift: at a
 *      corner, when the curve has bent too far from a straight pull, or at the
 *      stroke length. Every piece is one stroke with its own pressure, a slow
 *      wobble, a taper, gaps, an overshoot past its end, and now and then a
 *      second pass beside it.
 *   4. SHADING. Hatching is individual strokes on a lattice that is fixed to
 *      the page. A layer switches on where the tone is darker than its
 *      threshold; the next layer (turned to cross it) needs a darker tone
 *      again. Lighter layers are always present under darker ones - the
 *      nesting that keeps hatched tone continuous. A stroke walks along its
 *      own line reading the tone and the edge map: it lifts where the tone
 *      gets too light and stops at an outline, a little past it.
 *   5. PIGMENT ON PAPER. Strokes deposit into a pigment layer. The paper is a
 *      height field; pigment reaches a point only when the accumulated
 *      pressure exceeds the depth of the tooth there, so light strokes catch
 *      the peaks and even heavy darks leave the deepest pits white.
 *
 * NOTHING SWIMS. The hatch lattice and the paper are fixed to the page and the
 * outlines are re-found on the footage every frame. Boil only re-rolls each
 * stroke's wobble, pressure and placement around its anchor once per held
 * drawing.
 *
 * PRESETS ARE STARTING POINTS. A preset replaces the VALUE THE DEFAULT STANDS
 * FOR; every control keeps its full range on top of it (psRebase).
 */

#ifndef ZTFX_PENCILSKETCH_H
#define ZTFX_PENCILSKETCH_H

#include "ZTFX_Common.h"

namespace ztfx {

/* ------------------------------------------------------------ values ---- */

enum {
    PSV_EXPOSURE = 0, PSV_CONTRAST, PSV_TONE_SMOOTH, PSV_WHITE_PT, PSV_BLACK_PT,
    PSV_LINE_AMT, PSV_LINE_DETAIL, PSV_LINE_SENS, PSV_LINE_WEIGHT, PSV_LINE_WFROM,
    PSV_LINE_LEN, PSV_LINE_STRAIGHT, PSV_LINE_OVER, PSV_LINE_WOBBLE, PSV_LINE_BREAKS,
    PSV_LINE_DOUBLE, PSV_LINE_PVAR, PSV_LINE_TAPER, PSV_LINE_MINLEN,
    PSV_CON_AMT, PSV_CON_SCALE, PSV_CON_CHORD, PSV_CON_EXTEND, PSV_CON_LOOSE,
    PSV_CON_PASSES, PSV_CON_ERASE,
    PSV_HAT_AMT, PSV_HAT_ANGLE, PSV_HAT_CROSS, PSV_HAT_THIRD, PSV_HAT_LAYERS,
    PSV_HAT_START, PSV_HAT_STEP, PSV_HAT_LEN, PSV_HAT_LENVAR, PSV_HAT_SPACING,
    PSV_HAT_DENSE, PSV_HAT_WEIGHT, PSV_HAT_AJIT, PSV_HAT_PJIT, PSV_HAT_CURVE,
    PSV_HAT_TPRESS, PSV_HAT_STOP, PSV_HAT_EOVER, PSV_HAT_RAGGED,
    PSV_MED_SOFT, PSV_MED_GRAIN, PSV_MED_EDGE, PSV_MED_SMUDGE, PSV_MED_WASH,
    PSV_MED_IMGCOL, PSV_MED_SAT, PSV_MED_HUE,
    PSV_GD_SH_AMT, PSV_GD_SH_LEVEL, PSV_GD_HI_AMT, PSV_GD_HI_LEVEL, PSV_GD_FILL,
    PSV_PAP_TOOTH, PSV_PAP_DEPTH, PSV_PAP_FIBRE, PSV_PAP_VIG, PSV_PAP_ERASE_N,
    PSV_PAP_ERASE, PSV_PAP_MARGIN,
    PSV_LIFE_PROGRESS, PSV_LIFE_DRAW, PSV_LIFE_HOLD, PSV_LIFE_SHARE_CON,
    PSV_LIFE_SHARE_LINE, PSV_LIFE_BOIL_LINE, PSV_LIFE_BOIL_HATCH,
    PSV_LIFE_LT_GLOW, PSV_LIFE_LT_FLICK, PSV_LIFE_PEG,
    PSV_COUNT
};

enum { PSC_LINE = 0, PSC_CON, PSC_HATCH, PSC_SHADOW, PSC_HILITE, PSC_PAPER, PSC_COUNT };

enum { PSM_OWN = 1, PSM_GRAPHITE, PSM_COLOURED, PSM_CHARCOAL, PSM_BALLPOINT,
       PSM_BLUE, PSM_CHALK };
enum { PSH_OWN = 1, PSH_FIXED, PSH_FOLLOW, PSH_ACROSS };
enum { PSPLAY_LOOP = 1, PSPLAY_ONCE, PSPLAY_SLIDER, PSPLAY_DONE };
enum { PSCMP_PAPER = 1, PSCMP_STROKES, PSCMP_OVER };
enum { PSP_GRAPHITE = 1, PSP_BLUE, PSP_COLOURED, PSP_CHARCOAL, PSP_INKPEN,
       PSP_CHALKBOARD, PSP_GENGA, PSP_TECHPEN, PSP_BALLPOINT, PSP_SANGUINE,
       PSP_COUNT_PLUS1 };

/* lo, hi, default (= the Graphite Study look), kind: 0 plain, 1 pixels (x ds),
 * 2 additive (an angle or an offset: preset + (user - default)), 3 never
 * rebased (Progress and timing are the user's own). The defaults here MUST
 * equal the literal defaults in ZT_PencilSketch.cpp's ParamsSetup. */
struct PSMeta { float lo, hi, def; int kind; };

inline const PSMeta& psMeta(int i) {
    static const PSMeta k[PSV_COUNT] = {
        { -100, 100, 0, 2 },   // EXPOSURE
        { 20, 300, 100, 0 },   // CONTRAST
        { 0, 40, 2.5f, 1 },    // TONE_SMOOTH
        { 30, 100, 82, 0 },    // WHITE_PT
        { 0, 60, 10, 0 },      // BLACK_PT
        { 0, 100, 92, 0 },     // LINE_AMT
        { 0.6f, 8, 1.3f, 1 },  // LINE_DETAIL
        { 0, 100, 55, 0 },     // LINE_SENS
        { 0.4f, 12, 1.7f, 1 }, // LINE_WEIGHT
        { 0, 100, 60, 0 },     // LINE_WFROM
        { 12, 600, 90, 1 },    // LINE_LEN
        { 0, 100, 20, 0 },     // LINE_STRAIGHT
        { 0, 40, 6, 1 },       // LINE_OVER
        { 0, 8, 1.0f, 1 },     // LINE_WOBBLE
        { 0, 90, 15, 0 },      // LINE_BREAKS
        { 0, 100, 35, 0 },     // LINE_DOUBLE
        { 0, 100, 50, 0 },     // LINE_PVAR
        { 0, 100, 60, 0 },     // LINE_TAPER
        { 0, 80, 10, 1 },      // LINE_MINLEN
        { 0, 100, 35, 0 },     // CON_AMT
        { 2, 24, 5, 1 },       // CON_SCALE
        { 30, 600, 130, 1 },   // CON_CHORD
        { 0, 150, 30, 0 },     // CON_EXTEND
        { 0, 20, 3.5f, 1 },    // CON_LOOSE
        { 1, 4, 2, 0 },        // CON_PASSES
        { 0, 100, 35, 0 },     // CON_ERASE
        { 0, 100, 72, 0 },     // HAT_AMT
        { -180, 180, 45, 2 },  // HAT_ANGLE
        { 10, 170, 75, 0 },    // HAT_CROSS
        { -170, 170, -38, 2 }, // HAT_THIRD
        { 1, 4, 3, 0 },        // HAT_LAYERS
        { 0, 90, 30, 0 },      // HAT_START
        { 4, 60, 24, 0 },      // HAT_STEP
        { 8, 600, 64, 1 },     // HAT_LEN
        { 0, 90, 45, 0 },      // HAT_LENVAR
        { 2, 60, 6, 1 },       // HAT_SPACING
        { 0, 100, 50, 0 },     // HAT_DENSE
        { 0.4f, 30, 1.2f, 1 }, // HAT_WEIGHT
        { 0, 30, 5, 0 },       // HAT_AJIT
        { 0, 100, 35, 0 },     // HAT_PJIT
        { 0, 100, 25, 0 },     // HAT_CURVE
        { 0, 100, 60, 0 },     // HAT_TPRESS
        { 0, 100, 85, 0 },     // HAT_STOP
        { 0, 20, 2.5f, 1 },    // HAT_EOVER
        { 0, 100, 40, 0 },     // HAT_RAGGED
        { 0, 100, 60, 0 },     // MED_SOFT
        { 0, 100, 45, 0 },     // MED_GRAIN
        { 0, 4, 0.5f, 1 },     // MED_EDGE
        { 0, 100, 8, 0 },      // MED_SMUDGE
        { 0, 100, 18, 0 },     // MED_WASH
        { 0, 100, 0, 0 },      // MED_IMGCOL
        { 0, 300, 130, 0 },    // MED_SAT
        { 0, 90, 18, 0 },      // MED_HUE
        { 0, 100, 0, 0 },      // GD_SH_AMT
        { 5, 95, 55, 0 },      // GD_SH_LEVEL
        { 0, 100, 0, 0 },      // GD_HI_AMT
        { 5, 95, 85, 0 },      // GD_HI_LEVEL
        { 0, 100, 50, 0 },     // GD_FILL
        { 0.8f, 12, 2.0f, 1 }, // PAP_TOOTH
        { 0, 100, 45, 0 },     // PAP_DEPTH
        { 0, 100, 20, 0 },     // PAP_FIBRE
        { 0, 100, 18, 0 },     // PAP_VIG
        { 0, 12, 3, 0 },       // PAP_ERASE_N
        { 0, 100, 45, 0 },     // PAP_ERASE
        { 0, 30, 0, 0 },       // PAP_MARGIN
        { 0, 100, 65, 3 },     // LIFE_PROGRESS
        { 0.2f, 30, 3, 3 },    // LIFE_DRAW
        { 0, 30, 3, 3 },       // LIFE_HOLD
        { 2, 60, 18, 3 },      // LIFE_SHARE_CON
        { 5, 80, 37, 3 },      // LIFE_SHARE_LINE
        { 0, 200, 50, 0 },     // LIFE_BOIL_LINE
        { 0, 200, 50, 0 },     // LIFE_BOIL_HATCH
        { 0, 100, 0, 0 },      // LIFE_LT_GLOW
        { 0, 100, 0, 0 },      // LIFE_LT_FLICK
        { 0, 12, 0, 1 },       // LIFE_PEG
    };
    return k[i];
}

struct PSRGB { float r, g, b; };

inline PSRGB psDefColour(int i) {
    static const PSRGB k[PSC_COUNT] = {
        { 40 / 255.0f, 40 / 255.0f, 44 / 255.0f },     // line
        { 96 / 255.0f, 96 / 255.0f, 102 / 255.0f },    // construction
        { 52 / 255.0f, 52 / 255.0f, 58 / 255.0f },     // hatch
        { 60 / 255.0f, 110 / 255.0f, 220 / 255.0f },   // shadow guide
        { 228 / 255.0f, 72 / 255.0f, 60 / 255.0f },    // highlight guide
        { 244 / 255.0f, 240 / 255.0f, 230 / 255.0f },  // paper
    };
    return k[i];
}

/* Raw control values exactly as the host hands them over (user units). */
struct PencilUser {
    int preset = PSP_GRAPHITE;
    int medium = PSM_OWN;
    int hatchMode = PSH_OWN;
    int play = PSPLAY_LOOP;
    int boil = 3;              // 1 off, 2 on 1s, 3 on 2s, 4 on 3s, 5 on 4s
    int composite = PSCMP_PAPER;
    bool sketchbook = false;
    float v[PSV_COUNT];
    PSRGB c[PSC_COUNT];
    int seed = 7;
    float time = 0.0f;         // seconds
    float fps = 24.0f;
    float ds = 1.0f;           // size scale: frame height / 540 (carries the downsample)
    /* Optional shading guides supplied by the caller (ZT Genga's scan), full
     * frame size, 0..1 (1 = inside). When given they replace the guides read
     * from the tone: 0 shadow, 1 second shadow, 2 highlight. Null = unchanged. */
    const Plane* guide[3] = { nullptr, nullptr, nullptr };
    PSRGB guide2Col = { 235 / 255.0f, 110 / 255.0f, 170 / 255.0f };

    PencilUser() {
        for (int i = 0; i < PSV_COUNT; ++i) v[i] = psMeta(i).def;
        for (int i = 0; i < PSC_COUNT; ++i) c[i] = psDefColour(i);
    }
};

/* ------------------------------------------------------------- looks ---- */

struct PSOv { int idx; float val; };
struct PSCo { int idx; int r, g, b; };
struct PSLook {
    int medium;
    int hatchMode;
    const PSOv* ov; int nOv;
    const PSCo* co; int nCo;
};

/* What a medium changes when it is picked on its own. */
inline PSLook psMediumLook(int medium) {
    static const PSOv ovCol[] = {
        { PSV_MED_IMGCOL, 100 }, { PSV_HAT_WEIGHT, 1.7f }, { PSV_MED_WASH, 24 },
        { PSV_MED_GRAIN, 72 }, { PSV_MED_SOFT, 74 }, { PSV_HAT_SPACING, 5.0f },
        { PSV_HAT_START, 10 }, { PSV_HAT_STEP, 20 }, { PSV_CON_AMT, 18 },
        { PSV_LINE_AMT, 72 }, { PSV_WHITE_PT, 90 } };
    static const PSCo coCol[] = { { PSC_PAPER, 247, 243, 234 } };
    static const PSOv ovChar[] = {
        { PSV_LINE_WEIGHT, 3.4f }, { PSV_HAT_WEIGHT, 6.0f }, { PSV_HAT_SPACING, 10.5f },
        { PSV_HAT_LEN, 120 }, { PSV_MED_SMUDGE, 46 }, { PSV_MED_WASH, 40 },
        { PSV_MED_GRAIN, 58 }, { PSV_MED_EDGE, 1.3f }, { PSV_MED_SOFT, 94 },
        { PSV_LINE_DETAIL, 2.0f }, { PSV_LINE_DOUBLE, 18 }, { PSV_CON_AMT, 16 },
        { PSV_HAT_AJIT, 9 }, { PSV_LINE_WOBBLE, 1.6f }, { PSV_HAT_EOVER, 5 },
        { PSV_LINE_MINLEN, 18 }, { PSV_PAP_TOOTH, 2.4f }, { PSV_HAT_LAYERS, 3 },
        { PSV_HAT_AMT, 58 }, { PSV_HAT_START, 34 } };
    static const PSCo coChar[] = { { PSC_LINE, 26, 24, 24 }, { PSC_HATCH, 32, 30, 30 },
        { PSC_CON, 70, 66, 64 }, { PSC_PAPER, 233, 227, 214 } };
    static const PSOv ovBall[] = {
        { PSV_MED_GRAIN, 6 }, { PSV_MED_SMUDGE, 0 }, { PSV_MED_WASH, 0 },
        { PSV_MED_EDGE, 0.15f }, { PSV_HAT_WEIGHT, 0.9f }, { PSV_LINE_WEIGHT, 1.1f },
        { PSV_LINE_TAPER, 18 }, { PSV_HAT_TPRESS, 25 }, { PSV_LINE_PVAR, 25 },
        { PSV_CON_ERASE, 0 }, { PSV_MED_SOFT, 88 }, { PSV_PAP_ERASE_N, 0 },
        { PSV_PAP_DEPTH, 15 }, { PSV_HAT_SPACING, 4.5f } };
    static const PSCo coBall[] = { { PSC_LINE, 26, 40, 122 }, { PSC_HATCH, 30, 46, 130 },
        { PSC_CON, 40, 56, 140 }, { PSC_PAPER, 250, 250, 247 } };
    static const PSOv ovBlue[] = {
        { PSV_CON_AMT, 82 }, { PSV_CON_ERASE, 8 }, { PSV_HAT_AMT, 55 },
        { PSV_HAT_LAYERS, 2 }, { PSV_LINE_AMT, 78 }, { PSV_LINE_DOUBLE, 55 },
        { PSV_LINE_WOBBLE, 1.4f }, { PSV_CON_PASSES, 3 }, { PSV_MED_WASH, 5 },
        { PSV_HAT_START, 34 }, { PSV_HAT_SPACING, 7.0f } };
    static const PSCo coBlue[] = { { PSC_CON, 70, 120, 215 }, { PSC_HATCH, 84, 130, 215 },
        { PSC_PAPER, 250, 248, 240 } };
    static const PSOv ovChalk[] = {
        { PSV_MED_GRAIN, 62 }, { PSV_HAT_WEIGHT, 2.6f }, { PSV_LINE_WEIGHT, 2.8f },
        { PSV_HAT_SPACING, 8.0f }, { PSV_MED_SMUDGE, 24 }, { PSV_MED_WASH, 18 },
        { PSV_MED_EDGE, 0.9f }, { PSV_PAP_VIG, 32 }, { PSV_MED_SOFT, 90 },
        { PSV_LINE_DETAIL, 1.7f }, { PSV_HAT_LEN, 90 }, { PSV_PAP_FIBRE, 6 },
        { PSV_PAP_TOOTH, 2.2f }, { PSV_HAT_LAYERS, 2 }, { PSV_HAT_START, 46 },
        { PSV_PAP_ERASE_N, 5 }, { PSV_CON_AMT, 22 }, { PSV_HAT_AMT, 50 },
        { PSV_HAT_STEP, 30 }, { PSV_LINE_AMT, 96 } };
    static const PSCo coChalk[] = { { PSC_PAPER, 38, 58, 50 }, { PSC_LINE, 242, 242, 234 },
        { PSC_HATCH, 234, 234, 226 }, { PSC_CON, 196, 204, 198 } };
    PSLook L = { medium, 0, nullptr, 0, nullptr, 0 };
    switch (medium) {
        case PSM_COLOURED:  L.ov = ovCol;   L.nOv = 11; L.co = coCol;   L.nCo = 1; break;
        case PSM_CHARCOAL:  L.ov = ovChar;  L.nOv = 20; L.co = coChar;  L.nCo = 4; break;
        case PSM_BALLPOINT: L.ov = ovBall;  L.nOv = 14; L.co = coBall;  L.nCo = 4; break;
        case PSM_BLUE:      L.ov = ovBlue;  L.nOv = 11; L.co = coBlue;  L.nCo = 3; break;
        case PSM_CHALK:     L.ov = ovChalk; L.nOv = 20; L.co = coChalk; L.nCo = 4; break;
        default: break;
    }
    return L;
}

inline PSLook psPresetLook(int preset) {
    static const PSOv ovBlue[] = {
        { PSV_LINE_BREAKS, 22 }, { PSV_LINE_OVER, 9 }, { PSV_CON_LOOSE, 5 },
        { PSV_LIFE_PEG, 0.8f } };
    static const PSOv ovCol[] = { { PSV_HAT_CURVE, 40 }, { PSV_HAT_LEN, 46 } };
    static const PSOv ovChar[] = { { PSV_PAP_ERASE_N, 5 }, { PSV_HAT_START, 26 } };
    static const PSOv ovInk[] = {
        { PSV_HAT_LAYERS, 4 }, { PSV_HAT_CROSS, 90 }, { PSV_HAT_THIRD, -45 },
        { PSV_HAT_SPACING, 4.2f }, { PSV_HAT_WEIGHT, 0.85f }, { PSV_HAT_LEN, 44 },
        { PSV_LINE_WOBBLE, 0.6f }, { PSV_LINE_DOUBLE, 12 }, { PSV_CON_AMT, 0 },
        { PSV_HAT_START, 14 }, { PSV_HAT_STEP, 18 }, { PSV_LINE_AMT, 95 },
        { PSV_HAT_AMT, 92 }, { PSV_HAT_AJIT, 3.5f }, { PSV_LINE_BREAKS, 8 },
        { PSV_HAT_DENSE, 70 }, { PSV_PAP_VIG, 8 } };
    static const PSCo coInk[] = { { PSC_LINE, 22, 22, 28 }, { PSC_HATCH, 26, 26, 32 },
        { PSC_PAPER, 248, 245, 236 } };
    static const PSOv ovChalk[] = { { PSV_MED_IMGCOL, 30 }, { PSV_LINE_OVER, 4 } };
    static const PSOv ovGenga[] = {
        { PSV_LINE_AMT, 96 }, { PSV_LINE_WEIGHT, 1.5f }, { PSV_LINE_WOBBLE, 0.35f },
        { PSV_LINE_DOUBLE, 4 }, { PSV_LINE_BREAKS, 3 }, { PSV_LINE_OVER, 1.5f },
        { PSV_LINE_PVAR, 25 }, { PSV_HAT_AMT, 0 }, { PSV_GD_SH_AMT, 100 },
        { PSV_GD_HI_AMT, 75 }, { PSV_GD_FILL, 55 }, { PSV_CON_AMT, 16 },
        { PSV_MED_WASH, 0 }, { PSV_MED_SMUDGE, 2 }, { PSV_LIFE_LT_GLOW, 30 },
        { PSV_LIFE_LT_FLICK, 25 }, { PSV_LIFE_PEG, 0.6f }, { PSV_PAP_VIG, 8 },
        { PSV_PAP_ERASE_N, 1 }, { PSV_LINE_STRAIGHT, 5 }, { PSV_LINE_LEN, 150 },
        { PSV_PAP_DEPTH, 25 }, { PSV_LINE_SENS, 62 } };
    static const PSCo coGenga[] = { { PSC_PAPER, 250, 249, 242 }, { PSC_CON, 120, 160, 225 },
        { PSC_LINE, 34, 34, 38 } };
    static const PSOv ovTech[] = {
        { PSV_LINE_WEIGHT, 1.25f }, { PSV_LINE_WOBBLE, 0.12f }, { PSV_LINE_DOUBLE, 0 },
        { PSV_LINE_BREAKS, 0 }, { PSV_LINE_OVER, 5 }, { PSV_LINE_LEN, 240 },
        { PSV_LINE_STRAIGHT, 85 }, { PSV_LINE_PVAR, 0 }, { PSV_LINE_TAPER, 0 },
        { PSV_LINE_WFROM, 0 }, { PSV_HAT_LAYERS, 2 }, { PSV_HAT_CROSS, 90 },
        { PSV_HAT_SPACING, 5.0f }, { PSV_HAT_AJIT, 0.4f }, { PSV_HAT_PJIT, 4 },
        { PSV_HAT_CURVE, 0 }, { PSV_HAT_LEN, 180 }, { PSV_HAT_LENVAR, 10 },
        { PSV_HAT_TPRESS, 0 }, { PSV_HAT_RAGGED, 8 }, { PSV_HAT_EOVER, 0.5f },
        { PSV_HAT_STOP, 100 }, { PSV_CON_AMT, 30 }, { PSV_CON_EXTEND, 70 },
        { PSV_CON_LOOSE, 0.6f }, { PSV_CON_PASSES, 1 }, { PSV_CON_CHORD, 220 },
        { PSV_PAP_VIG, 4 }, { PSV_PAP_FIBRE, 5 }, { PSV_LINE_AMT, 96 },
        { PSV_HAT_AMT, 88 }, { PSV_HAT_START, 28 }, { PSV_HAT_STEP, 28 },
        { PSV_LIFE_BOIL_LINE, 15 }, { PSV_LIFE_BOIL_HATCH, 10 }, { PSV_HAT_DENSE, 0 },
        { PSV_HAT_WEIGHT, 0.8f } };
    static const PSCo coTech[] = { { PSC_LINE, 18, 18, 22 }, { PSC_HATCH, 22, 22, 26 },
        { PSC_CON, 150, 160, 172 }, { PSC_PAPER, 245, 247, 249 } };
    static const PSOv ovBall[] = {
        { PSV_LINE_WOBBLE, 1.7f }, { PSV_LINE_DOUBLE, 75 }, { PSV_LINE_OVER, 8 },
        { PSV_HAT_CURVE, 70 }, { PSV_HAT_AJIT, 12 }, { PSV_HAT_PJIT, 70 },
        { PSV_HAT_LEN, 38 }, { PSV_HAT_LENVAR, 70 }, { PSV_PAP_MARGIN, 7 },
        { PSV_CON_AMT, 40 }, { PSV_CON_PASSES, 3 }, { PSV_HAT_STOP, 55 },
        { PSV_LIFE_BOIL_LINE, 90 }, { PSV_LIFE_BOIL_HATCH, 90 }, { PSV_PAP_VIG, 6 } };
    static const PSOv ovSang[] = {
        { PSV_HAT_WEIGHT, 3.6f }, { PSV_HAT_SPACING, 7.5f }, { PSV_LINE_WEIGHT, 2.4f },
        { PSV_MED_SMUDGE, 30 }, { PSV_MED_WASH, 30 }, { PSV_HAT_LEN, 84 },
        { PSV_HAT_CURVE, 45 }, { PSV_HAT_LAYERS, 3 }, { PSV_CON_AMT, 30 },
        { PSV_PAP_VIG, 34 }, { PSV_PAP_FIBRE, 45 } };
    static const PSCo coSang[] = { { PSC_LINE, 122, 48, 30 }, { PSC_HATCH, 150, 66, 42 },
        { PSC_CON, 176, 104, 76 }, { PSC_PAPER, 224, 207, 178 } };

    PSLook L = { PSM_GRAPHITE, PSH_FIXED, nullptr, 0, nullptr, 0 };
    switch (preset) {
        case PSP_BLUE:       L.medium = PSM_BLUE;      L.ov = ovBlue;  L.nOv = 4; break;
        case PSP_COLOURED:   L.medium = PSM_COLOURED;  L.hatchMode = PSH_FOLLOW;
                             L.ov = ovCol;   L.nOv = 2; break;
        case PSP_CHARCOAL:   L.medium = PSM_CHARCOAL;  L.ov = ovChar;  L.nOv = 2; break;
        case PSP_INKPEN:     L.medium = PSM_BALLPOINT; L.ov = ovInk;   L.nOv = 17;
                             L.co = coInk;   L.nCo = 3; break;
        case PSP_CHALKBOARD: L.medium = PSM_CHALK;     L.ov = ovChalk; L.nOv = 2; break;
        case PSP_GENGA:      L.ov = ovGenga; L.nOv = 23; L.co = coGenga; L.nCo = 3; break;
        case PSP_TECHPEN:    L.medium = PSM_BALLPOINT; L.ov = ovTech;  L.nOv = 37;
                             L.co = coTech;  L.nCo = 4; break;
        case PSP_BALLPOINT:  L.medium = PSM_BALLPOINT; L.hatchMode = PSH_FOLLOW;
                             L.ov = ovBall;  L.nOv = 15; break;
        case PSP_SANGUINE:   L.medium = PSM_CHARCOAL;  L.hatchMode = PSH_FOLLOW;
                             L.ov = ovSang;  L.nOv = 11; L.co = coSang; L.nCo = 4; break;
        default: break;
    }
    return L;
}

/* A control's default stands for the preset's value; the rest of its travel
 * still reaches both ends of the range. Identity for Graphite Study. */
inline float psRebase(float user, const PSMeta& m, float preset) {
    if (m.kind == 3 || preset == m.def) return user;
    if (m.kind == 2) return preset + (user - m.def);
    if (user <= m.def) {
        const float d = m.def - m.lo;
        return d > 1e-6f ? m.lo + (preset - m.lo) * (user - m.lo) / d : preset;
    }
    const float d = m.hi - m.def;
    return d > 1e-6f ? preset + (m.hi - preset) * (user - m.def) / d : preset;
}

/* How each medium lays pigment down, beyond what the sliders say. */
struct PSMediumModel {
    float grainMul;    // how strongly the tooth breaks the mark up
    float rough;       // ragged stroke edge, as a fraction of the half width
    float constWidth;  // 1 = a pen: width ignores pressure
    float cap;         // most a single stroke can cover
    float invert;      // 1 = light pigment on dark paper, tone inverted
};
inline PSMediumModel psMediumModel(int medium) {
    switch (medium) {
        case PSM_COLOURED:  return { 1.0f, 0.35f, 0.0f, 0.80f, 0.0f };
        case PSM_CHARCOAL:  return { 1.0f, 0.55f, 0.0f, 0.78f, 0.0f };
        case PSM_BALLPOINT: return { 0.12f, 0.0f, 1.0f, 1.0f, 0.0f };
        case PSM_BLUE:      return { 1.0f, 0.30f, 0.0f, 0.92f, 0.0f };
        case PSM_CHALK:     return { 1.0f, 0.6f, 0.0f, 0.85f, 1.0f };
        default:            return { 1.0f, 0.25f, 0.0f, 1.0f, 0.0f };
    }
}

/* Fully resolved settings: preset applied, pixels scaled by ds. */
struct PencilParams {
    float v[PSV_COUNT];
    PSRGB c[PSC_COUNT];
    int medium = PSM_GRAPHITE, hatchMode = PSH_FIXED;
    int play = PSPLAY_LOOP, boil = 3, composite = PSCMP_PAPER;
    bool sketchbook = false;
    uint32_t seed = 7u;
    float time = 0.0f, fps = 24.0f, ds = 1.0f;
    PSMediumModel mm;
    const Plane* guide[3] = { nullptr, nullptr, nullptr };
    PSRGB guide2Col = { 235 / 255.0f, 110 / 255.0f, 170 / 255.0f };
};

inline void psApplyLook(const PSLook& L, float* v, PSRGB* c) {
    for (int i = 0; i < L.nOv; ++i) v[L.ov[i].idx] = L.ov[i].val;
    for (int i = 0; i < L.nCo; ++i)
        c[L.co[i].idx] = { L.co[i].r / 255.0f, L.co[i].g / 255.0f, L.co[i].b / 255.0f };
}

inline PencilParams psResolve(const PencilUser& U) {
    PencilParams P;
    float base[PSV_COUNT];
    PSRGB bc[PSC_COUNT];
    for (int i = 0; i < PSV_COUNT; ++i) base[i] = psMeta(i).def;
    for (int i = 0; i < PSC_COUNT; ++i) bc[i] = psDefColour(i);

    int preset = U.preset;
    if (preset < 1 || preset >= PSP_COUNT_PLUS1) preset = PSP_GRAPHITE;
    const PSLook pl = psPresetLook(preset);
    psApplyLook(psMediumLook(pl.medium), base, bc);
    psApplyLook(pl, base, bc);
    P.medium = pl.medium;
    P.hatchMode = pl.hatchMode;
    if (U.medium > PSM_OWN && U.medium <= PSM_CHALK && U.medium != pl.medium) {
        // A medium picked by hand wins over the preset wherever it has a say.
        psApplyLook(psMediumLook(U.medium), base, bc);
        P.medium = U.medium;
    }
    if (U.hatchMode > PSH_OWN && U.hatchMode <= PSH_ACROSS) P.hatchMode = U.hatchMode;

    for (int i = 0; i < PSV_COUNT; ++i) {
        const PSMeta& m = psMeta(i);
        float x = psRebase(clampf(U.v[i], m.lo, m.hi), m, base[i]);
        if (m.kind == 1) x *= U.ds;
        P.v[i] = x;
    }
    for (int i = 0; i < PSC_COUNT; ++i) {
        const PSRGB d = psDefColour(i);
        const bool touched = std::fabs(U.c[i].r - d.r) + std::fabs(U.c[i].g - d.g)
                           + std::fabs(U.c[i].b - d.b) > 0.004f;
        P.c[i] = touched ? U.c[i] : bc[i];
    }
    P.play = U.play; P.boil = U.boil; P.composite = U.composite;
    P.sketchbook = U.sketchbook;
    P.seed = (uint32_t)U.seed * 2654435761u + 977u;
    P.time = U.time; P.fps = U.fps > 1.0f ? U.fps : 24.0f;
    P.ds = U.ds > 0.01f ? U.ds : 1.0f;
    P.mm = psMediumModel(P.medium);
    for (int g = 0; g < 3; ++g) P.guide[g] = U.guide[g];
    P.guide2Col = U.guide2Col;
    return P;
}

/* Master progress 0..1 for the current time. */
inline float psProgress(const PencilParams& P) {
    if (P.play == PSPLAY_DONE) return 1.0f;
    if (P.play == PSPLAY_SLIDER) return saturate(P.v[PSV_LIFE_PROGRESS] / 100.0f);
    const float draw = std::max(0.05f, P.v[PSV_LIFE_DRAW]);
    const float hold = std::max(0.0f, P.v[PSV_LIFE_HOLD]);
    // Auto starts a third of the way in so frame 0 is never a blank sheet.
    float tau = std::max(0.0f, P.time) + 0.35f * draw;
    if (P.play == PSPLAY_LOOP) tau = std::fmod(tau, draw + hold + 1e-4f);
    return saturate(tau / draw);
}

/* -------------------------------------------------------- image tools ---- */

inline float psSample(const Plane& p, float x, float y) {
    x = clampf(x, 0.0f, (float)(p.w - 1));
    y = clampf(y, 0.0f, (float)(p.h - 1));
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float fx = x - x0, fy = y - y0;
    const float* r0 = p.row(y0);
    const float* r1 = p.row(y1);
    return lerpf(lerpf(r0[x0], r0[x1], fx), lerpf(r1[x0], r1[x1], fx), fy);
}
inline float psNear(const Plane& p, float x, float y) {
    const int xi = std::min(std::max((int)(x + 0.5f), 0), p.w - 1);
    const int yi = std::min(std::max((int)(y + 0.5f), 0), p.h - 1);
    return p.v[(size_t)yi * p.w + xi];
}

/* A true Gaussian for small sigma. blurPlane's box passes cannot go below a
 * radius of one pixel, so sigma 1.3 and sigma 2.1 come out the same and their
 * difference - the whole edge detector - is zero. */
inline void psGauss(Plane& p, float sigma, Plane& tmp) {
    if (sigma < 0.35f || p.w <= 0 || p.h <= 0) return;
    if (sigma > 4.5f) { blurPlane(p, sigma); return; }
    const int r = std::min(15, std::max(1, (int)std::ceil(sigma * 2.6f)));
    float k[31];
    float sum = 0.0f;
    for (int i = -r; i <= r; ++i) { k[i + r] = std::exp(-0.5f * i * i / (sigma * sigma)); sum += k[i + r]; }
    for (int i = 0; i <= 2 * r; ++i) k[i] /= sum;
    const int w = p.w, h = p.h;
    if ((int)tmp.v.size() != w * h || tmp.w != w) tmp.init(w, h);
    #pragma omp parallel for
    for (int y = 0; y < h; ++y) {
        const float* s = p.row(y);
        float* d = tmp.row(y);
        for (int x = 0; x < w; ++x) {
            float a = 0.0f;
            if (x >= r && x < w - r) {
                const float* q = s + x - r;
                for (int i = 0; i <= 2 * r; ++i) a += k[i] * q[i];
            } else {
                for (int i = -r; i <= r; ++i)
                    a += k[i + r] * s[std::min(std::max(x + i, 0), w - 1)];
            }
            d[x] = a;
        }
    }
    #pragma omp parallel for
    for (int y = 0; y < h; ++y) {
        float* d = p.row(y);
        for (int x = 0; x < w; ++x) d[x] = 0.0f;
        for (int i = -r; i <= r; ++i) {
            const float* s = tmp.row(std::min(std::max(y + i, 0), h - 1));
            const float kk = k[i + r];
            for (int x = 0; x < w; ++x) d[x] += kk * s[x];
        }
    }
}

inline void psHalf(const Plane& in, Plane& out) {
    const int w = std::max(1, in.w / 2), h = std::max(1, in.h / 2);
    out.init(w, h);
    for (int y = 0; y < h; ++y) {
        const float* a = in.row(std::min(y * 2, in.h - 1));
        const float* b = in.row(std::min(y * 2 + 1, in.h - 1));
        float* d = out.row(y);
        for (int x = 0; x < w; ++x) {
            const int x0 = std::min(x * 2, in.w - 1), x1 = std::min(x * 2 + 1, in.w - 1);
            d[x] = 0.25f * (a[x0] + a[x1] + b[x0] + b[x1]);
        }
    }
}

/* Structure tensor of S, lightly smoothed. */
inline void psTensor(const Plane& S, Plane& Jxx, Plane& Jxy, Plane& Jyy, int boxR) {
    const int w = S.w, h = S.h;
    Jxx.init(w, h); Jxy.init(w, h); Jyy.init(w, h);
    #pragma omp parallel for
    for (int y = 0; y < h; ++y) {
        const float* r0 = S.row(std::max(y - 1, 0));
        const float* r1 = S.row(y);
        const float* r2 = S.row(std::min(y + 1, h - 1));
        float* xx = Jxx.row(y); float* xy = Jxy.row(y); float* yy = Jyy.row(y);
        for (int x = 0; x < w; ++x) {
            const int xm = std::max(x - 1, 0), xp = std::min(x + 1, w - 1);
            const float gx = (r1[xp] - r1[xm]) * 0.5f;
            const float gy = (r2[x] - r0[x]) * 0.5f;
            xx[x] = gx * gx; xy[x] = gx * gy; yy[x] = gy * gy;
        }
    }
    if (boxR > 0) {
        boxBlurH(Jxx, boxR); boxBlurV(Jxx, boxR);
        boxBlurH(Jxy, boxR); boxBlurV(Jxy, boxR);
        boxBlurH(Jyy, boxR); boxBlurV(Jyy, boxR);
    }
}

/* Unit tangent (along the edge) from a tensor sample. false when flat. */
inline bool psTangent(float jxx, float jxy, float jyy, float& tx, float& ty) {
    const float d = jxx - jyy;
    const float root = std::sqrt(d * d + 4.0f * jxy * jxy);
    if (jxx + jyy < 1e-10f) return false;
    // major eigenvector = across the edge
    float gx = d + root, gy = 2.0f * jxy;
    if (std::fabs(gx) + std::fabs(gy) < 1e-12f) { gx = 2.0f * jxy; gy = root - d; }
    const float n = std::sqrt(gx * gx + gy * gy);
    if (n < 1e-12f) return false;
    tx = -gy / n; ty = gx / n;
    return true;
}

inline void psHueSat(float& r, float& g, float& b, float deg, float sat) {
    const float y = 0.299f * r + 0.587f * g + 0.114f * b;
    const float i = 0.596f * r - 0.274f * g - 0.322f * b;
    const float q = 0.211f * r - 0.523f * g + 0.312f * b;
    const float a = deg * kPI / 180.0f;
    const float c = std::cos(a), s = std::sin(a);
    const float i2 = (i * c - q * s) * sat, q2 = (i * s + q * c) * sat;
    r = saturate(y + 0.956f * i2 + 0.621f * q2);
    g = saturate(y - 0.272f * i2 - 0.647f * q2);
    b = saturate(y - 1.106f * i2 + 1.703f * q2);
}

/* --------------------------------------------------------------- paper ---- */

struct PSTile {
    enum { N = 512 };
    std::vector<float> tooth;   // 0 = bottom of a pit, 1 = top of a peak, ~uniform
    std::vector<float> fibre;   // -1..1 hairlines
    int ox = 0, oy = 0;
    float t(int x, int y) const { return tooth[(size_t)(((y + oy) & (N - 1)) * N + ((x + ox) & (N - 1)))]; }
    float f(int x, int y) const { return fibre[(size_t)(((y + oy) & (N - 1)) * N + ((x + ox) & (N - 1)))]; }
};

inline float psPeriodicNoise(float x, float y, int cells, uint32_t seed) {
    const float fx = x * cells / (float)PSTile::N, fy = y * cells / (float)PSTile::N;
    const int xi = (int)std::floor(fx), yi = (int)std::floor(fy);
    const float u = fx - xi, v = fy - yi;
    const int x0 = ((xi % cells) + cells) % cells, x1 = (x0 + 1) % cells;
    const int y0 = ((yi % cells) + cells) % cells, y1 = (y0 + 1) % cells;
    const float a = hash2((uint32_t)(x0 + y0 * 977), seed);
    const float b = hash2((uint32_t)(x1 + y0 * 977), seed);
    const float c = hash2((uint32_t)(x0 + y1 * 977), seed);
    const float d = hash2((uint32_t)(x1 + y1 * 977), seed);
    const float su = u * u * (3.0f - 2.0f * u), sv = v * v * (3.0f - 2.0f * v);
    return lerpf(lerpf(a, b, su), lerpf(c, d, su), sv);
}

inline void psBuildTile(PSTile& T, float toothPx, float fibreLen, uint32_t seed) {
    const int N = PSTile::N;
    T.tooth.assign((size_t)N * N, 0.0f);
    T.fibre.assign((size_t)N * N, 0.0f);
    const int c1 = std::max(2, (int)(N / std::max(0.8f, toothPx) + 0.5f));
    const int c2 = std::max(2, (int)(N / std::max(0.8f, toothPx * 2.7f) + 0.5f));
    #pragma omp parallel for
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float a = psPeriodicNoise((float)x, (float)y, c1, seed + 11u);
            const float b = psPeriodicNoise((float)x, (float)y, c2, seed + 23u);
            const float h = hash2((uint32_t)(x + y * N), seed + 5u);
            T.tooth[(size_t)y * N + x] = 0.55f * a + 0.25f * b + 0.20f * h;
        }
    // Rank-equalise so the tooth depth is uniform in 0..1: the fraction of
    // paper a pressure p reaches is then p itself, and tone stays honest.
    {
        const int B = 2048;
        std::vector<int> hist((size_t)B, 0);
        for (float v : T.tooth) ++hist[(size_t)std::min(B - 1, std::max(0, (int)(v * B)))];
        std::vector<float> cdf((size_t)B);
        double run = 0.0;
        const double tot = (double)N * N;
        for (int i = 0; i < B; ++i) { run += hist[(size_t)i]; cdf[(size_t)i] = (float)(run / tot); }
        for (float& v : T.tooth) v = cdf[(size_t)std::min(B - 1, std::max(0, (int)(v * B)))];
    }
    // Fibres: short hairlines pressed into the sheet, drawn wrapped.
    const int nf = 520;
    for (int i = 0; i < nf; ++i) {
        const uint32_t hs = seed + 7919u * (uint32_t)(i + 1);
        float x = hash1(hs) * N, y = hash1(hs + 1u) * N;
        float ang = hash1(hs + 2u) * 2.0f * kPI;
        const float len = fibreLen * (0.4f + 1.4f * hash1(hs + 3u));
        const float val = hash1(hs + 4u) < 0.6f ? -1.0f : 1.0f;
        const float curl = (hash1(hs + 5u) - 0.5f) * 0.12f;
        const int steps = std::max(2, (int)len);
        for (int s = 0; s < steps; ++s) {
            const int xi = ((int)std::floor(x) % N + N) % N, yi = ((int)std::floor(y) % N + N) % N;
            float& d = T.fibre[(size_t)yi * N + xi];
            const float e = std::sin(kPI * (s + 0.5f) / steps);
            if (std::fabs(val * e) > std::fabs(d)) d = val * e;
            x += std::cos(ang); y += std::sin(ang);
            ang += curl;
        }
    }
}

/* ------------------------------------------------------------- pigment ---- */

struct PSPig {
    Plane r, g, b, a;   // premultiplied
    int w = 0, h = 0;
    void init(int W, int H) { w = W; h = H; r.init(W, H); g.init(W, H); b.init(W, H); a.init(W, H); }
};

/*
 * One stroke, as a graph over its chord: the mark sits at perpendicular
 * offset f[u] from the chord at distance u along it, with opacity a[u] and
 * half width hw[u], u = 0..n-1 in pixels. Rasterised in one pass along the
 * major axis, so every pixel is visited once and a stroke never doubles its
 * own density at a joint.
 */
struct PSStroke {
    float ox, oy, dx, dy;
    int n;
    const float* f; const float* a; const float* hw;
    float cr, cg, cb;
    float soft, rough;
};

inline void psDraw(PSPig& P, const PSTile& T, const PSStroke& s) {
    int i0 = 0, i1 = s.n - 1;
    while (i0 <= i1 && s.a[i0] <= 0.003f) ++i0;
    while (i1 >= i0 && s.a[i1] <= 0.003f) --i1;
    if (i1 - i0 < 1) return;
    float hwMax = 0.0f, slope = 0.0f, fAbs = 0.0f;
    for (int i = i0; i <= i1; ++i) {
        hwMax = std::max(hwMax, s.hw[i]);
        fAbs = std::max(fAbs, std::fabs(s.f[i]));
        if (i < i1) slope = std::max(slope, std::fabs(s.f[i + 1] - s.f[i]));
    }
    slope = std::min(slope, 2.0f);
    const float ramp = 1.0f + 2.0f * s.soft;
    const float pad = hwMax * (1.0f + 0.6f * s.rough) + 0.5f * ramp + 0.5f;
    const bool xMajor = std::fabs(s.dx) >= std::fabs(s.dy);
    const float md = xMajor ? s.dx : s.dy;      // major component, |md| >= 0.707
    const float nd = xMajor ? s.dy : s.dx;      // minor component
    const float mo = xMajor ? s.ox : s.oy, no = xMajor ? s.oy : s.ox;
    const int mLim = xMajor ? P.w : P.h, nLim = xMajor ? P.h : P.w;
    const float ua = (float)i0 - 0.5f, ub = (float)i1 + 0.5f;
    const float ext = std::fabs(nd) * (fAbs + pad) + pad;
    const float ma = mo + md * ua, mb = mo + md * ub;
    const int m0 = std::max(0, (int)std::floor(std::min(ma, mb) - ext));
    const int m1 = std::min(mLim - 1, (int)std::ceil(std::max(ma, mb) + ext));
    const float half = pad / std::fabs(md) * (1.0f + slope) + 1.0f;
    // sign of v along the minor axis: v = -(x-ox)dy + (y-oy)dx
    const float vSign = xMajor ? 1.0f : -1.0f;
    for (int m = m0; m <= m1; ++m) {
        float uc = ((float)m - mo) / md;
        const float ucl = clampf(uc, (float)i0, (float)i1);
        const int ci = std::min((int)ucl, s.n - 2);
        const float fc = lerpf(s.f[ci], s.f[ci + 1], ucl - (float)ci);
        const float nc = no + nd * uc + vSign * fc / md;
        const int n0 = std::max(0, (int)std::floor(nc - half));
        const int n1 = std::min(nLim - 1, (int)std::ceil(nc + half));
        for (int q = n0; q <= n1; ++q) {
            const float px = xMajor ? (float)m : (float)q;
            const float py = xMajor ? (float)q : (float)m;
            const float rx = px - s.ox, ry = py - s.oy;
            const float u = rx * s.dx + ry * s.dy;
            if (u < ua || u > ub) continue;
            const float v = -rx * s.dy + ry * s.dx;
            const float uu = clampf(u, (float)i0, (float)i1);
            const int k = std::min((int)uu, s.n - 2);
            const float t = uu - (float)k;
            const float fs = s.f[k + 1] - s.f[k];
            const float fv = s.f[k] + fs * t;
            const float av = lerpf(s.a[k], s.a[k + 1], t);
            if (av <= 0.003f) continue;
            const float hw = lerpf(s.hw[k], s.hw[k + 1], t);
            float d = std::fabs(v - fv) / std::sqrt(1.0f + fs * fs);
            const int xi = xMajor ? m : q, yi = xMajor ? q : m;
            if (s.rough > 0.0f) d += (T.t(xi, yi) - 0.5f) * s.rough * hw * 1.2f;
            float cov = (hw + 0.5f * ramp - d) / ramp;
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            cov *= saturate(u - ua) * saturate(ub - u);
            const float c = cov * av;
            if (c <= 0.002f) continue;
            const size_t idx = (size_t)yi * P.w + xi;
            const float ia = 1.0f - c;
            P.r.v[idx] = P.r.v[idx] * ia + s.cr * c;
            P.g.v[idx] = P.g.v[idx] * ia + s.cg * c;
            P.b.v[idx] = P.b.v[idx] * ia + s.cb * c;
            P.a.v[idx] = P.a.v[idx] * ia + c;
        }
    }
}

/* -------------------------------------------------------------- tracing ---- */

struct PSPt { float x, y, e; };
struct PSPath { int start, count; };

struct PSField {
    const Plane* E;                  // ridge strength 0..1
    const Plane* Jxx; const Plane* Jxy; const Plane* Jyy;
    float scale;                     // field pixel -> image pixel
};

/*
 * Streamline tracing along the ridge of E. Seeds are the strongest pixel of
 * each cell, taken in raster order; an occupancy grid keeps a second stroke
 * from being laid down an edge that already has one.
 */
inline void psTrace(const PSField& F, float seedThr, int cell, int maxSteps,
                    float minLenPx, std::vector<PSPt>& pts, std::vector<PSPath>& paths) {
    const Plane& E = *F.E;
    const int w = E.w, h = E.h;
    if (w < 8 || h < 8) return;
    const int ow = (w + 1) / 2, oh = (h + 1) / 2;
    std::vector<int> occ((size_t)ow * oh, 0), ownId((size_t)ow * oh, 0), ownStep((size_t)ow * oh, 0);
    const float lowThr = seedThr * 0.40f;
    std::vector<PSPt> fwd, bwd;
    int id = 0;
    cell = std::max(2, cell);

    auto tangentAt = [&](float x, float y, float& tx, float& ty) -> bool {
        const int xi = std::min(std::max((int)(x + 0.5f), 0), w - 1);
        const int yi = std::min(std::max((int)(y + 0.5f), 0), h - 1);
        const size_t k = (size_t)yi * w + xi;
        return psTangent(F.Jxx->v[k], F.Jxy->v[k], F.Jyy->v[k], tx, ty);
    };
    auto mark = [&](float x, float y, int myId) {
        const int cx = (int)(x * 0.5f), cy = (int)(y * 0.5f);
        for (int j = -1; j <= 1; ++j) {
            const int yy = cy + j;
            if (yy < 0 || yy >= oh) continue;
            for (int i = -1; i <= 1; ++i) {
                const int xx = cx + i;
                if (xx < 0 || xx >= ow) continue;
                int& o = occ[(size_t)yy * ow + xx];
                if (o == 0) o = myId;
            }
        }
    };
    auto walk = [&](float sx, float sy, float dirx, float diry, int myId, int stepSign, std::vector<PSPt>& out) {
        float x = sx, y = sy;
        for (int step = 0; step < maxSteps; ++step) {
            float tx, ty;
            if (!tangentAt(x, y, tx, ty)) { tx = dirx; ty = diry; }
            float dot = tx * dirx + ty * diry;
            if (dot < 0.0f) { tx = -tx; ty = -ty; dot = -dot; }
            if (dot < 0.25f) break;                       // a turn past 75 deg is a new stroke
            // ease the heading so one noisy tensor sample cannot kink the path
            float hx = dirx * 0.45f + tx * 0.55f, hy = diry * 0.45f + ty * 0.55f;
            const float hn = std::sqrt(hx * hx + hy * hy);
            if (hn < 1e-6f) break;
            hx /= hn; hy /= hn;
            float nx = x + hx, ny = y + hy;
            if (nx < 1.0f || ny < 1.0f || nx > w - 2.0f || ny > h - 2.0f) break;
            // pull back onto the ridge
            // (search across the stroke for the strongest response; staying put
            // wins a tie, so a flat-topped band does not make the path wander)
            float e = psSample(E, nx, ny) * 1.06f, bestOff = 0.0f;
            for (int k = 1; k <= 4; ++k) {
                const float o = 0.5f * (float)k;
                const float ea = psSample(E, nx - hy * o, ny + hx * o);
                const float eb = psSample(E, nx + hy * o, ny - hx * o);
                if (ea > e) { e = ea; bestOff = o; }
                if (eb > e) { e = eb; bestOff = -o; }
            }
            nx -= hy * bestOff * 0.7f; ny += hx * bestOff * 0.7f;
            if (nx < 1.0f || ny < 1.0f || nx > w - 2.0f || ny > h - 2.0f) break;
            if (e < lowThr) break;
            const int o = occ[(size_t)((int)(ny * 0.5f)) * ow + (int)(nx * 0.5f)];
            const size_t oc = (size_t)((int)(ny * 0.5f)) * ow + (int)(nx * 0.5f);
            if (o != 0 && o != myId) break;
            // ... nor round its own loop a second time
            if (ownId[oc] == myId && std::abs(stepSign * step - ownStep[oc]) > 14) break;
            ownId[oc] = myId; ownStep[oc] = stepSign * step;
            x = nx; y = ny; dirx = hx; diry = hy;
            out.push_back({ x, y, e });
            if (step > 24) {
                const float cx = x - sx, cy = y - sy;
                if (cx * cx + cy * cy < 2.5f) break;       // closed the loop
            }
        }
    };

    for (int cy = 0; cy < h; cy += cell) {
        for (int cx = 0; cx < w; cx += cell) {
            float best = seedThr; int bx = -1, by = -1;
            const int y1 = std::min(h - 2, cy + cell), x1 = std::min(w - 2, cx + cell);
            for (int y = std::max(cy, 2); y < y1; ++y) {
                const float* er = E.row(y);
                for (int x = std::max(cx, 2); x < x1; ++x)
                    if (er[x] > best) { best = er[x]; bx = x; by = y; }
            }
            if (bx < 0) continue;
            if (occ[(size_t)(by / 2) * ow + bx / 2] != 0) continue;
            float tx, ty;
            if (!tangentAt((float)bx, (float)by, tx, ty)) continue;
            ++id;
            fwd.clear(); bwd.clear();
            walk((float)bx, (float)by, tx, ty, id, 1, fwd);
            walk((float)bx, (float)by, -tx, -ty, id, -1, bwd);
            const int total = (int)fwd.size() + (int)bwd.size() + 1;
            if ((float)total * F.scale < minLenPx || total < 4) {
                // a rejected speck only retires its own seed cell
                occ[(size_t)(by / 2) * ow + bx / 2] = id;
                continue;
            }
            mark((float)bx, (float)by, id);
            for (const PSPt& p : fwd) mark(p.x, p.y, id);
            for (const PSPt& p : bwd) mark(p.x, p.y, id);
            PSPath path; path.start = (int)pts.size(); path.count = total;
            const float off = 0.5f * (F.scale - 1.0f);
            for (int i = (int)bwd.size() - 1; i >= 0; --i)
                pts.push_back({ bwd[(size_t)i].x * F.scale + off, bwd[(size_t)i].y * F.scale + off, bwd[(size_t)i].e });
            pts.push_back({ bx * F.scale + off, by * F.scale + off, best });
            for (const PSPt& p : fwd) pts.push_back({ p.x * F.scale + off, p.y * F.scale + off, p.e });
            paths.push_back(path);
        }
    }
}

/* ------------------------------------------------------------- context ---- */

struct PSCtx {
    const PencilParams* P = nullptr;
    int w = 0, h = 0;
    float ds = 1.0f;
    const Img* src = nullptr;
    int pegX = 0, pegY = 0;
    Plane L, D, E;
    PSPig pig;
    PSTile tile;
    uint32_t seed = 0u, boilSeed = 0u;
    float conP = 1.0f, lineP = 1.0f, hatP = 1.0f;
    float dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;    // drawing area
    float darkMax = 1.0f;
    std::vector<float> sf, sa, sh;               // stroke scratch
};

/* slack moves the boundary out (+) or in (-): each stroke gets its own, so a
 * margin is where strokes stop, not a ruled rectangle. */
inline bool psInside(const PSCtx& C, float x, float y, float slack = 0.0f) {
    return x >= C.dx0 - slack && x <= C.dx1 + slack && y >= C.dy0 - slack && y <= C.dy1 + slack;
}

/* Where in the stage this spot gets drawn: a sweep down the page from the top
 * left, bent by a slow noise so it works region by region, not as a scan. */
inline float psOrder(const PSCtx& C, float x, float y, uint32_t h) {
    const float u = x / (float)C.w, v = y / (float)C.h;
    const float n = vnoise2(u * 3.0f, v * 3.0f, C.seed + 4242u);
    return saturate(0.70f * (0.45f * u + 0.55f * v) + 0.22f * n + 0.08f * hash1(h));
}
inline float psDrawn(float stageP, float order, float win) {
    if (stageP >= 1.0f) return 1.0f;
    if (stageP <= 0.0f) return 0.0f;
    return saturate((stageP - order * (1.0f - win)) / win);
}

inline void psSrcColour(const PSCtx& C, float x, float y, float& r, float& g, float& b) {
    const Img& S = *C.src;
    const int xi = std::min(std::max((int)(x + 0.5f) + C.pegX, 0), S.w - 1);
    const int yi = std::min(std::max((int)(y + 0.5f) + C.pegY, 0), S.h - 1);
    const PF_Pixel* p = S.px(xi, yi);
    const float a = p->alpha / 255.0f;
    r = lerpf(1.0f, p->red / 255.0f, a);
    g = lerpf(1.0f, p->green / 255.0f, a);
    b = lerpf(1.0f, p->blue / 255.0f, a);
}

/* The colour a stroke takes from the footage: boosted, hue-shifted per layer
 * (a warm under-layer, the local colour, a cool shadow layer). */
inline PSRGB psPigmentFromImage(const PSCtx& C, float x, float y, int layer, PSRGB base, float amount) {
    if (amount <= 0.001f) return base;
    const PencilParams& P = *C.P;
    float r, g, b;
    psSrcColour(C, x, y, r, g, b);
    static const float hueK[4] = { -1.0f, 0.0f, 1.0f, 2.0f };
    static const float valK[4] = { 0.92f, 0.80f, 0.60f, 0.45f };
    psHueSat(r, g, b, hueK[layer & 3] * P.v[PSV_MED_HUE], P.v[PSV_MED_SAT] / 100.0f);
    if (P.mm.invert > 0.5f) {
        r = lerpf(r, 1.0f, 0.35f); g = lerpf(g, 1.0f, 0.35f); b = lerpf(b, 1.0f, 0.35f);
    } else {
        // A pencil is a pigment, not a sample of the picture: it has the hue
        // of what is under it but its own strength. Dark comes from laying
        // more of it down, so pull the value most of the way to the pencil's.
        const float mxv = std::max(r, std::max(g, b));
        if (mxv > 0.02f) {
            const float k = lerpf(1.0f, valK[layer & 3] / mxv, 0.7f);
            r *= k; g *= k; b *= k;
        }
    }
    return { lerpf(base.r, saturate(r), amount), lerpf(base.g, saturate(g), amount),
             lerpf(base.b, saturate(b), amount) };
}

/* ---------------------------------------------------------- line work ---- */

struct PSLineStyle {
    float amt, weight, wFrom, len, straight, over, wobble, breaks, dbl, pvar, taper;
    PSRGB col;
    float imgCol;
    float stageP;
    float boil;
    uint32_t salt;
};

inline void psEmitPiece(PSCtx& C, const PSPt* p, int a, int b, int total,
                        bool cornerA, bool cornerB, const PSLineStyle& st) {
    const PencilParams& P = *C.P;
    const float ds = C.ds;
    const float cx = p[b].x - p[a].x, cy = p[b].y - p[a].y;
    const float len = std::sqrt(cx * cx + cy * cy);
    if (len < 2.0f) return;
    const float dx = cx / len, dy = cy / len;
    // Anchor the stroke's identity to where it is on the page, so a still
    // image gives the same stroke every frame and only the boil moves it.
    const uint32_t hs = (uint32_t)(int)(p[a].x / (4.0f * ds)) * 2246822519u
                      + (uint32_t)(int)(p[a].y / (4.0f * ds)) * 3266489917u + C.seed + st.salt;
    const float h0 = hash1(hs), h1 = hash1(hs + 1u), h2 = hash1(hs + 2u), h3 = hash1(hs + 3u);
    const float hb0 = hash2(hs, C.boilSeed), hb1 = hash2(hs + 9u, C.boilSeed);

    const float mx = p[(a + b) / 2].x, my = p[(a + b) / 2].y;
    const float drawn = psDrawn(st.stageP, psOrder(C, mx, my, hs), 0.07f);
    if (drawn <= 0.0f) return;

    const float ovA = st.over * (cornerA ? (0.5f + 0.9f * h0) : (a == 0 ? 0.35f * h0 : 0.25f));
    const float ovB = st.over * (cornerB ? (0.5f + 0.9f * h1) : (b == total - 1 ? 0.5f * h1 : 0.25f));
    const int eA = (int)(ovA + 0.5f), eB = (int)(ovB + 0.5f);
    const int core = (int)len + 1;
    const int n = eA + core + eB;
    if (n < 3) return;
    if ((int)C.sf.size() < n * 2 + 8) { C.sf.resize((size_t)n * 2 + 8); C.sa.resize((size_t)n * 2 + 8); C.sh.resize((size_t)n * 2 + 8); }
    float* f = C.sf.data(); float* al = C.sa.data(); float* hw = C.sh.data();

    // offset of the traced path from the chord, resampled per pixel of u
    float eSum = 0.0f;
    {
        int k = a;
        float uk = 0.0f, vk = 0.0f, un = 0.0f, vn = 0.0f;
        auto uv = [&](int i, float& u, float& v) {
            const float rx = p[i].x - p[a].x, ry = p[i].y - p[a].y;
            u = rx * dx + ry * dy; v = -rx * dy + ry * dx;
        };
        uv(std::min(a + 1, b), un, vn);
        int kn = std::min(a + 1, b);
        for (int i = 0; i < core; ++i) {
            const float u = (float)i;
            while (kn < b && un < u) { k = kn; uk = un; vk = vn; ++kn; uv(kn, un, vn); }
            const float span = un - uk;
            const float t = span > 1e-4f ? saturate((u - uk) / span) : 0.0f;
            f[eA + i] = lerpf(vk, vn, t) * (1.0f - st.straight);
        }
        for (int i = a; i <= b; ++i) eSum += p[i].e;
    }
    const float eAvg = eSum / (float)(b - a + 1);
    // run the ends on past the corner along the stroke's own heading
    {
        const int q = std::min(4, core - 1);
        const float sA = clampf((f[eA + q] - f[eA]) / (float)std::max(1, q), -0.5f, 0.5f);
        const float sB = clampf((f[eA + core - 1] - f[eA + core - 1 - q]) / (float)std::max(1, q), -0.5f, 0.5f);
        for (int i = 0; i < eA; ++i) f[i] = f[eA] - sA * (float)(eA - i) * 0.6f;
        for (int i = 0; i < eB; ++i) f[eA + core + i] = f[eA + core - 1] + sB * (float)(i + 1) * 0.6f;
    }
    const float ox = p[a].x - dx * (float)eA, oy = p[a].y - dy * (float)eA;

    const float wobS = 30.0f * ds;
    const float press0 = lerpf(1.0f, saturate(0.45f + 0.8f * eAvg), st.wFrom)
                       * (1.0f - st.pvar * 0.45f * h2)
                       * (1.0f + st.boil * 0.25f * (hb0 - 0.5f));
    const float tl = st.taper * std::min(14.0f * ds, (float)n * 0.35f);
    const float tilt = (h3 - 0.5f) * 0.02f * (0.3f + st.wobble / std::max(0.25f, ds))
                     + st.boil * (hb1 - 0.5f) * 0.012f;
    const float gapS = 26.0f * ds;
    const int nDraw = (int)((float)n * drawn + 0.5f);
    const float constW = P.mm.constWidth;
    const float edgeSlack = (hash1(hs + 77u) - 0.35f) * 22.0f * ds;

    PSRGB col = psPigmentFromImage(C, mx, my, 2, st.col, st.imgCol);

    auto pass = [&](float shift, float pressMul, uint32_t hp, int u0, int u1) {
        const float wb = hash1(hp + 20u) * 300.0f;
        const float wb2 = hash2(hp + 21u, C.boilSeed) * 300.0f;
        const float gp = hash1(hp + 22u) * 200.0f;
        for (int i = 0; i < n; ++i) {
            const float u = (float)i;
            float off = shift + ((float)i - 0.5f * n) * tilt
                      + st.wobble * (vnoise1(u / wobS + wb, hp) * 2.0f - 1.0f)
                      + st.wobble * 0.55f * st.boil * (vnoise1(u / (wobS * 0.7f) + wb2, hp + 5u) * 2.0f - 1.0f);
            C.sf[(size_t)n + 4 + i] = f[i] + off;
            float pr = press0 * pressMul * (1.0f - st.pvar * 0.35f * vnoise1(u / (55.0f * ds) + gp, hp + 3u));
            // pencil down firm and quick, lifts off in a longer flick
            if (tl > 0.5f) {
                pr *= lerpf(1.0f, smoothstepf(0.0f, tl * 0.45f, u + 0.5f), 0.8f);
                pr *= smoothstepf(0.0f, tl, (float)(n - 1 - i) + 0.5f);
            }
            if (st.breaks > 0.0f) {
                const float g = vnoise1(u / gapS + gp * 1.7f, hp + 7u);
                pr *= smoothstepf(st.breaks * 0.62f - 0.06f, st.breaks * 0.62f + 0.06f, g);
            }
            if (i < u0 || i > u1 || i >= nDraw) pr = 0.0f;
            else {
                const float fx = ox + dx * u - dy * C.sf[(size_t)n + 4 + i];
                const float fy = oy + dy * u + dx * C.sf[(size_t)n + 4 + i];
                if (!psInside(C, fx, fy, edgeSlack)) pr = 0.0f;
            }
            const float prs = saturate(pr);
            al[i] = saturate(lerpf(prs, prs > 0.02f ? std::max(prs, 0.7f) : 0.0f, constW) * st.amt * (0.35f + 0.65f * C.darkMax));
            hw[i] = 0.5f * st.weight * lerpf(0.55f + 0.45f * prs, 1.0f, constW);
        }
        PSStroke s;
        s.ox = ox; s.oy = oy; s.dx = dx; s.dy = dy; s.n = n;
        s.f = C.sf.data() + n + 4; s.a = al; s.hw = hw;
        s.cr = col.r; s.cg = col.g; s.cb = col.b;
        s.soft = P.v[PSV_MED_EDGE]; s.rough = P.mm.rough;
        psDraw(C.pig, C.tile, s);
    };

    pass(0.0f, 1.0f, hs + 100u, 0, n - 1);
    // the second go at the same line, beside the first
    if (hash1(hs + 50u) < st.dbl) {
        const float side = hash1(hs + 51u) < 0.5f ? -1.0f : 1.0f;
        const float shift = side * (0.8f * st.weight + 0.9f * ds) * (0.6f + 0.9f * hash1(hs + 52u));
        const int u0 = (int)(n * 0.30f * hash1(hs + 53u));
        const int u1 = n - 1 - (int)(n * 0.30f * hash1(hs + 54u));
        pass(shift, 0.62f, hs + 200u, u0, u1);
    }
}

inline void psEmitLines(PSCtx& C, const std::vector<PSPt>& pts, const std::vector<PSPath>& paths,
                        const PSLineStyle& st) {
    if (st.amt <= 0.001f || st.stageP <= 0.0f) return;
    for (const PSPath& path : paths) {
        const PSPt* p = pts.data() + path.start;
        const int m = path.count;
        const float stepPx = m > 1 ? std::max(0.5f, std::sqrt((p[1].x - p[0].x) * (p[1].x - p[0].x) + (p[1].y - p[0].y) * (p[1].y - p[0].y))) : 1.0f;
        const int look = std::max(2, (int)(3.0f / stepPx + 0.5f));
        int a = 0;
        bool cornerA = false;
        while (a < m - 2) {
            const uint32_t hh = (uint32_t)(int)(p[a].x * 0.25f) * 374761393u + (uint32_t)(int)(p[a].y * 0.25f) * 668265263u + C.seed;
            const float want = st.len * (0.55f + 0.9f * hash1(hh));
            const int maxB = std::min(m - 1, a + std::max(look + 1, (int)(want / stepPx)));
            const int ia = std::min(a + look, m - 1);
            float ix = p[ia].x - p[a].x, iy = p[ia].y - p[a].y;
            const float in = std::sqrt(ix * ix + iy * iy);
            if (in > 1e-4f) { ix /= in; iy /= in; }
            int b = std::min(a + look + 1, m - 1);
            bool cornerB = false;
            for (; b < maxB; ++b) {
                float lx = p[b].x - p[b - look].x, ly = p[b].y - p[b - look].y;
                const float ln = std::sqrt(lx * lx + ly * ly);
                if (ln > 1e-4f) { lx /= ln; ly /= ln; }
                if (ix * lx + iy * ly < 0.60f) { cornerB = true; b = std::max(a + 2, b - look / 2); break; }
                const int mid = (a + b) / 2;
                const float bx = p[b].x - p[a].x, by = p[b].y - p[a].y;
                const float bl = std::sqrt(bx * bx + by * by);
                if (bl > 4.0f) {
                    const float dev = std::fabs((p[mid].x - p[a].x) * by - (p[mid].y - p[a].y) * bx) / bl;
                    if (dev > 0.13f * bl + 1.5f * C.ds) break;
                }
            }
            if (b > m - 1) b = m - 1;
            if (m - 1 - b < look + 1) b = m - 1;          // do not leave a stub
            // a new stroke starts before the last one has lifted: without the
            // overlap every taper leaves a gap and the line turns into dashes
            const int lap = cornerB ? b : std::min(m - 1, b + (int)(9.0f * C.ds / stepPx));
            psEmitPiece(C, p, a, lap, m, cornerA, cornerB, st);
            cornerA = cornerB;
            a = b;
        }
    }
}

/* Construction: straight chords through the big shapes, running on past
 * their ends, each drawn a few times slightly differently. */
inline void psEmitConstruction(PSCtx& C, const std::vector<PSPt>& pts, const std::vector<PSPath>& paths) {
    const PencilParams& P = *C.P;
    const float amt = P.v[PSV_CON_AMT] / 100.0f * (1.0f - P.v[PSV_CON_ERASE] / 100.0f * C.lineP);
    if (amt <= 0.002f || C.conP <= 0.0f) return;
    const float ds = C.ds;
    const float chord = std::max(8.0f, P.v[PSV_CON_CHORD]);
    const float ext = P.v[PSV_CON_EXTEND] / 100.0f;
    const float loose = P.v[PSV_CON_LOOSE];
    const int passes = std::min(4, std::max(1, (int)(P.v[PSV_CON_PASSES] + 0.5f)));
    const float boil = P.v[PSV_LIFE_BOIL_LINE] / 100.0f;
    const float weight = std::max(0.8f * ds, P.v[PSV_LINE_WEIGHT] * 0.85f);
    const PSRGB col = P.c[PSC_CON];
    for (const PSPath& path : paths) {
        const PSPt* p = pts.data() + path.start;
        const int m = path.count;
        const float stepPx = std::max(0.5f, std::sqrt((p[1].x - p[0].x) * (p[1].x - p[0].x) + (p[1].y - p[0].y) * (p[1].y - p[0].y)));
        int a = 0;
        while (a < m - 2) {
            const uint32_t hs = (uint32_t)(int)(p[a].x / (8.0f * ds)) * 2246822519u + (uint32_t)(int)(p[a].y / (8.0f * ds)) * 3266489917u + C.seed + 31337u;
            int b = std::min(m - 1, a + std::max(3, (int)(chord * (0.6f + 0.8f * hash1(hs)) / stepPx)));
            // stop the chord early where the shape turns away from it
            const int ia = std::min(a + 3, m - 1);
            float ix = p[ia].x - p[a].x, iy = p[ia].y - p[a].y;
            const float in = std::sqrt(ix * ix + iy * iy);
            if (in > 1e-4f) { ix /= in; iy /= in; }
            for (int q = a + 6; q < b; ++q) {
                float lx = p[q].x - p[q - 3].x, ly = p[q].y - p[q - 3].y;
                const float ln = std::sqrt(lx * lx + ly * ly);
                if (ln > 1e-4f && (ix * lx + iy * ly) / ln < 0.5f) { b = q; break; }
            }
            if (m - 1 - b < 4) b = m - 1;
            const float cx = p[b].x - p[a].x, cy = p[b].y - p[a].y;
            const float len = std::sqrt(cx * cx + cy * cy);
            const float mx = 0.5f * (p[a].x + p[b].x), my = 0.5f * (p[a].y + p[b].y);
            const float drawn = psDrawn(C.conP, psOrder(C, mx, my, hs), 0.10f);
            if (len >= 6.0f * ds && drawn > 0.0f) {
                for (int k = 0; k < passes; ++k) {
                    const uint32_t hk = hs + 1000u * (uint32_t)(k + 1);
                    const float bj = boil * 0.5f;
                    const float rot = ((hash1(hk) - 0.5f) + bj * (hash2(hk, C.boilSeed) - 0.5f)) * 2.0f * loose / std::max(20.0f * ds, len);
                    const float cs = std::cos(rot), sn = std::sin(rot);
                    const float dx = (cx * cs - cy * sn) / len, dy = (cx * sn + cy * cs) / len;
                    const float sh = ((hash1(hk + 1u) - 0.5f) + bj * (hash2(hk + 1u, C.boilSeed) - 0.5f)) * 2.0f * loose;
                    const float eA = len * ext * (0.4f + 1.2f * hash1(hk + 2u));
                    const float eB = len * ext * (0.4f + 1.2f * hash1(hk + 3u));
                    const int n = (int)(len + eA + eB) + 1;
                    if (n < 4) continue;
                    if ((int)C.sf.size() < n + 8) { C.sf.resize((size_t)n + 8); C.sa.resize((size_t)n + 8); C.sh.resize((size_t)n + 8); }
                    const float ox = mx - dx * (0.5f * len + eA) - dy * sh;
                    const float oy = my - dy * (0.5f * len + eA) + dx * sh;
                    const float pr = (0.55f + 0.45f * hash1(hk + 4u)) * (k == 0 ? 1.0f : 0.7f);
                    const float bow = (hash1(hk + 5u) - 0.5f) * 0.012f * n;
                    const int nDraw = (int)((float)n * drawn + 0.5f);
                    const float tl = std::min(30.0f * ds, n * 0.3f);
                    const float wb = hash1(hk + 6u) * 100.0f;
                    for (int i = 0; i < n; ++i) {
                        const float t = (float)i / (float)(n - 1);
                        C.sf[(size_t)i] = bow * (4.0f * t * (1.0f - t)) + 0.5f * ds * (vnoise1(i / (60.0f * ds) + wb, hk) * 2.0f - 1.0f);
                        float al = pr * smoothstepf(0.0f, tl, (float)i + 0.5f) * smoothstepf(0.0f, tl, (float)(n - 1 - i) + 0.5f);
                        al *= 0.75f + 0.25f * vnoise1(i / (40.0f * ds) + wb * 2.0f, hk + 1u);
                        if (i >= nDraw) al = 0.0f;
                        C.sa[(size_t)i] = saturate(al * amt * C.darkMax);
                        C.sh[(size_t)i] = 0.5f * weight * (0.6f + 0.4f * pr);
                    }
                    PSStroke s;
                    s.ox = ox; s.oy = oy; s.dx = dx; s.dy = dy; s.n = n;
                    s.f = C.sf.data(); s.a = C.sa.data(); s.hw = C.sh.data();
                    s.cr = col.r; s.cg = col.g; s.cb = col.b;
                    s.soft = P.v[PSV_MED_EDGE] + 0.3f * ds; s.rough = P.mm.rough;
                    psDraw(C.pig, C.tile, s);
                }
            }
            a = b;
        }
    }
}

/* ------------------------------------------------------------ hatching ---- */

struct PSHatch {
    float angle;        // radians, screen (y down): 0 = along +x
    float spacing, len, weight;
    float thr;          // tone at which the layer switches on (0..1 darkness)
    float step;         // tone span of one layer
    float amt;
    PSRGB col;
    int layer;          // 0..3, picks the hue step and the lattice hash
    float t0, t1;       // window of the shading stage this layer is drawn in
    bool flow;          // take the direction from the form field
    float flowTurn;     // extra turn on top of the form direction (radians)
    float imgCol;
    float stageP;
    bool ignoreEdges = false;   // a colour wash laid over a whole area, lines included
};

struct PSForm { const Plane* Jxx; const Plane* Jxy; const Plane* Jyy; float scale; };

inline void psHatchLayer(PSCtx& C, const PSHatch& H, const PSForm* form) {
    const PencilParams& P = *C.P;
    if (H.amt <= 0.002f) return;
    const float sp = saturate((H.stageP - H.t0) / std::max(1e-4f, H.t1 - H.t0));
    if (sp <= 0.0f) return;
    const float ds = C.ds;
    const int w = C.w, h = C.h;
    const float s = std::max(1.5f * ds, H.spacing);
    const float len = std::max(4.0f * ds, H.len);
    const float stride = len * 0.74f;
    const float lenVar = P.v[PSV_HAT_LENVAR] / 100.0f;
    const float dense = P.v[PSV_HAT_DENSE] / 100.0f;
    const float aJit = P.v[PSV_HAT_AJIT] * kPI / 180.0f;
    const float pJit = P.v[PSV_HAT_PJIT] / 100.0f;
    const float curve = P.v[PSV_HAT_CURVE] / 100.0f;
    const float tPress = P.v[PSV_HAT_TPRESS] / 100.0f;
    const float stopP = P.v[PSV_HAT_STOP] / 100.0f;
    const float eOver = P.v[PSV_HAT_EOVER];
    const float ragged = P.v[PSV_HAT_RAGGED] / 100.0f;
    const float boil = P.v[PSV_LIFE_BOIL_HATCH] / 100.0f;
    const float constW = P.mm.constWidth;
    const float cap = P.mm.cap;

    const float bdx = std::cos(H.angle), bdy = std::sin(H.angle);
    const float bnx = -bdy, bny = bdx;
    float aMin = 1e9f, aMax = -1e9f, bMin = 1e9f, bMax = -1e9f;
    const float cxs[4] = { C.dx0, C.dx1, C.dx0, C.dx1 }, cys[4] = { C.dy0, C.dy0, C.dy1, C.dy1 };
    for (int k = 0; k < 4; ++k) {
        const float a = cxs[k] * bdx + cys[k] * bdy, b = cxs[k] * bnx + cys[k] * bny;
        aMin = std::min(aMin, a); aMax = std::max(aMax, a);
        bMin = std::min(bMin, b); bMax = std::max(bMax, b);
    }
    const int j0 = (int)std::floor(bMin / s) - 1, j1 = (int)std::ceil(bMax / s) + 1;
    const int i0 = (int)std::floor(aMin / stride) - 1, i1 = (int)std::ceil(aMax / stride) + 1;
    const int nMax = (int)(len * 1.2f) + 8;
    if ((int)C.sf.size() < nMax + 8) { C.sf.resize((size_t)nMax + 8); C.sa.resize((size_t)nMax + 8); C.sh.resize((size_t)nMax + 8); }
    const uint32_t ls = C.seed + 104729u * (uint32_t)(H.layer + 1);
    const float minRun = 3.0f * ds;
    const float edgeHi = 0.55f, edgeLo = 0.25f;

    for (int j = j0; j <= j1; ++j) {
        const float rowPhase = hash2((uint32_t)j, ls + 17u);
        const float tier = (j & 1) ? dense * H.step * 0.55f : 0.0f;
        for (int i = i0; i <= i1; ++i) {
            const uint32_t id = (uint32_t)i * 73856093u ^ (uint32_t)j * 19349663u ^ ls;
            const float h0 = hash1(id), h1 = hash1(id + 1u), h2 = hash1(id + 2u), h3 = hash1(id + 3u);
            const float b0 = hash2(id, C.boilSeed) - 0.5f, b1 = hash2(id + 1u, C.boilSeed) - 0.5f;
            const float b2 = hash2(id + 2u, C.boilSeed) - 0.5f, b3 = hash2(id + 3u, C.boilSeed) - 0.5f;
            const float ac = ((float)i + rowPhase + (h0 - 0.5f) * 0.5f + b0 * boil * 0.12f) * stride;
            const float bc = ((float)j + (h1 - 0.5f) * pJit + b1 * boil * 0.30f) * s;
            const float cx = bdx * ac + bnx * bc, cy = bdy * ac + bny * bc;
            const float L = len * (1.0f - lenVar * h2) * (1.0f + boil * 0.12f * b2);
            if (cx < C.dx0 - L || cx > C.dx1 + L || cy < C.dy0 - L || cy > C.dy1 + L) continue;
            const float drawn = psDrawn(sp, psOrder(C, cx, cy, id), 0.10f);
            if (drawn <= 0.0f) continue;

            float ang = H.angle;
            if (H.flow && form) {
                const float fx = clampf(cx, 0.0f, (float)(w - 1)) / form->scale;
                const float fy = clampf(cy, 0.0f, (float)(h - 1)) / form->scale;
                const float jxx = psNear(*form->Jxx, fx, fy), jxy = psNear(*form->Jxy, fx, fy), jyy = psNear(*form->Jyy, fx, fy);
                float tx, ty;
                const float energy = jxx + jyy;
                if (psTangent(jxx, jxy, jyy, tx, ty)) {
                    // blend in double-angle space so opposite headings agree
                    const float wgt = saturate(energy * 6000.0f);
                    const float fa = std::atan2(ty, tx) + H.flowTurn;
                    const float c2 = lerpf(std::cos(2.0f * H.angle), std::cos(2.0f * fa), wgt);
                    const float s2 = lerpf(std::sin(2.0f * H.angle), std::sin(2.0f * fa), wgt);
                    ang = 0.5f * std::atan2(s2, c2);
                }
            }
            ang += (h3 - 0.5f) * 2.0f * aJit + b3 * boil * 0.05f;
            const float dx = std::cos(ang), dy = std::sin(ang);
            const int n = std::min(nMax, std::max(4, (int)L + 1));
            const float half = 0.5f * (float)(n - 1);
            const float ox = cx - dx * half, oy = cy - dy * half;
            const float bowAmp = curve * L * 0.07f * (0.6f + 0.8f * hash1(id + 4u));
            const float thr = H.thr + tier + ragged * (hash1(id + 5u) - 0.5f) * H.step * 0.9f;
            const bool respects = !H.ignoreEdges && hash1(id + 6u) < stopP;
            const float pBase = (0.74f + 0.26f * hash1(id + 7u)) * (1.0f + boil * 0.3f * b2);
            const int nDraw = (int)((float)n * drawn + 0.5f);
            const float edgeSlack = (hash1(id + 77u) - 0.5f) * 20.0f * ds;

            float* f = C.sf.data(); float* al = C.sa.data(); float* hw = C.sh.data();
            bool any = false;
            int runStart = -1;
            bool blocked = false;       // sitting on an outline, waiting to clear it
            auto closeRun = [&](int end, bool atEdge) {
                // [runStart, end) is one stroke: taper both ends, drop stubs
                int e2 = end;
                if (atEdge) {
                    const int over = (int)(eOver * hash1(id + 8u + (uint32_t)end) + 0.5f);
                    for (int q = 0; q < over && e2 < n && e2 < nDraw; ++q, ++e2) al[e2] = al[std::max(runStart, end - 1)];
                }
                const int rl = e2 - runStart;
                if ((float)rl < minRun) { for (int q = runStart; q < e2; ++q) al[q] = 0.0f; return; }
                const float rp = 0.8f + 0.4f * hash1(id + 40u + (uint32_t)runStart);
                const float tl = std::min(5.0f * ds, rl * 0.35f) * lerpf(1.0f, 0.35f, constW);
                for (int q = runStart; q < e2; ++q) {
                    const float ta = smoothstepf(0.0f, tl * 0.6f, (float)(q - runStart) + 0.6f);
                    const float tb = smoothstepf(0.0f, tl, (float)(e2 - 1 - q) + 0.6f);
                    al[q] = saturate(al[q] * rp * ta * tb);
                }
                any = true;
            };
            for (int u = 0; u < n; ++u) {
                const float t = ((float)u - half) / std::max(1.0f, half);
                f[u] = bowAmp * (t * t - 1.0f);
                const float px = ox + dx * (float)u - dy * f[u];
                const float py = oy + dy * (float)u + dx * f[u];
                al[u] = 0.0f;
                hw[u] = 0.5f * H.weight;
                bool on = false, edge = false;
                float want = 0.0f;
                if (u < nDraw && psInside(C, px, py, edgeSlack)) {
                    const int xi = (int)(px + 0.5f), yi = (int)(py + 0.5f);
                    if (xi >= 0 && yi >= 0 && xi < w && yi < h) {
                        const size_t k = (size_t)yi * w + xi;
                        const float dv = C.D.v[k];
                        if (dv > thr) { on = true; want = saturate((dv - thr) / (H.step * 0.8f + 0.02f)); }
                        if (respects) {
                            const float ev = C.E.v[k];
                            if (ev > edgeHi) edge = true;
                            else if (blocked && ev > edgeLo) edge = true;
                        }
                    }
                }
                if (edge) {
                    if (runStart >= 0) { closeRun(u, true); runStart = -1; }
                    blocked = true;
                    continue;
                }
                blocked = false;
                if (on) {
                    if (runStart < 0) runStart = u;
                    const float pr = pBase * lerpf(1.0f, 0.42f + 0.58f * want, tPress);
                    const float prs = saturate(pr);
                    al[u] = lerpf(prs, std::max(prs, 0.75f), constW) * H.amt * C.darkMax * cap;
                    hw[u] = 0.5f * H.weight * lerpf(0.6f + 0.4f * prs, 1.0f, constW);
                } else if (runStart >= 0) {
                    closeRun(u, false); runStart = -1;
                }
            }
            if (runStart >= 0) closeRun(n, false);
            if (!any) continue;

            const PSRGB col = psPigmentFromImage(C, cx, cy, H.layer, H.col, H.imgCol);
            PSStroke st;
            st.ox = ox; st.oy = oy; st.dx = dx; st.dy = dy; st.n = n;
            st.f = f; st.a = al; st.hw = hw;
            st.cr = col.r; st.cg = col.g; st.cb = col.b;
            st.soft = P.v[PSV_MED_EDGE]; st.rough = P.mm.rough;
            psDraw(C.pig, C.tile, st);
        }
    }
}

/* -------------------------------------------------------------- render ---- */

struct PSStats {            // for the preview's guards
    int linePaths = 0, conPaths = 0, guidePaths = 0;
    double pigment = 0.0;   // mean deposited coverage
    Plane* dbgEdges = nullptr;   // preview only: receives a copy of the edge response
    std::vector<float>* dbgPaths = nullptr;   // preview only: x, y, pathIndex triples of the outline trace
};

inline void renderPencilSketch(const PencilUser& U, const Img& src, Img& dst, PSStats* stats = nullptr) {
    const int w = std::min(src.w, dst.w), h = std::min(src.h, dst.h);
    if (w <= 0 || h <= 0) return;
    const PencilParams P = psResolve(U);
    const float ds = P.ds;

    PSCtx C;
    C.P = &P; C.w = w; C.h = h; C.ds = ds; C.src = &src;
    C.seed = P.seed;

    // ---- which drawing is this (boil holds one drawing for N frames) ----
    const int frame = (int)std::floor(P.time * P.fps + 0.01f);
    const int holdN = P.boil <= 1 ? 0 : P.boil - 1;
    const int drawing = holdN > 0 ? frame / holdN : 0;
    C.boilSeed = holdN > 0 ? (uint32_t)drawing * 2654435761u + P.seed * 7u + 1u : P.seed * 7u + 1u;
    {
        const float peg = P.v[PSV_LIFE_PEG];
        C.pegX = (int)std::floor(peg * (hash2(11u, C.boilSeed) * 2.0f - 1.0f) + 0.5f);
        C.pegY = (int)std::floor(peg * (hash2(12u, C.boilSeed) * 2.0f - 1.0f) + 0.5f);
    }

    // ---- stages ----
    const float prog = psProgress(P);
    float sc = P.v[PSV_LIFE_SHARE_CON] / 100.0f, sl = P.v[PSV_LIFE_SHARE_LINE] / 100.0f;
    if (sc + sl > 0.9f) { const float k = 0.9f / (sc + sl); sc *= k; sl *= k; }
    C.conP = prog >= 1.0f ? 1.0f : saturate(prog / sc);
    C.lineP = prog >= 1.0f ? 1.0f : saturate((prog - sc) / sl);
    C.hatP = prog >= 1.0f ? 1.0f : saturate((prog - sc - sl) / (1.0f - sc - sl));
    C.darkMax = 0.5f + 0.5f * P.v[PSV_MED_SOFT] / 100.0f;

    // ---- drawing area ----
    {
        float mg = P.v[PSV_PAP_MARGIN] / 100.0f;
        float mgL = mg;
        if (P.sketchbook) { mg = std::max(mg, 0.05f); mgL = std::max(mg, 0.085f); }
        const float md = (float)std::min(w, h);
        C.dx0 = mgL * md * (P.sketchbook ? 1.6f : 1.0f); C.dy0 = mg * md;
        C.dx1 = (float)(w - 1) - mg * md; C.dy1 = (float)(h - 1) - mg * md;
        if (mg <= 0.0f && !P.sketchbook) { C.dx0 = -4.0f; C.dy0 = -4.0f; C.dx1 = (float)w + 4.0f; C.dy1 = (float)h + 4.0f; }
    }

    // ---- paper ----
    psBuildTile(C.tile, P.v[PSV_PAP_TOOTH], 26.0f * ds, P.seed + 99u);
    if (holdN > 0) {       // every held drawing is its own sheet
        C.tile.ox = (int)(hash2(21u, C.boilSeed) * PSTile::N);
        C.tile.oy = (int)(hash2(22u, C.boilSeed) * PSTile::N);
    }

    // ---- read the footage ----
    const float invert = P.mm.invert;
    C.L.init(w, h);
    #pragma omp parallel for
    for (int y = 0; y < h; ++y) {
        const PF_Pixel* sp = src.row(std::min(std::max(y + C.pegY, 0), src.h - 1));
        float* lp = C.L.row(y);
        for (int x = 0; x < w; ++x) {
            const PF_Pixel& p = sp[std::min(std::max(x + C.pegX, 0), src.w - 1)];
            const float a = p.alpha / 255.0f;
            const float l = (0.299f * p.red + 0.587f * p.green + 0.114f * p.blue) / 255.0f;
            lp[x] = lerpf(1.0f, l, a);
        }
    }
    Plane tmp;
    // tone -> how much pigment the paper wants here (0 none .. 1 full)
    C.D = C.L;
    psGauss(C.D, P.v[PSV_TONE_SMOOTH], tmp);
    {
        const float ex = P.v[PSV_EXPOSURE] / 100.0f * 0.5f;
        const float ct = P.v[PSV_CONTRAST] / 100.0f;
        const float wp = P.v[PSV_WHITE_PT] / 100.0f;
        const float bp = std::min(P.v[PSV_BLACK_PT] / 100.0f, wp - 0.05f);
        const float inv = 1.0f / (wp - bp);
        // A draughtsman balances the sheet: the darkest thing in view gets
        // the darks and the lightest is left as paper, whatever the exposure
        // of the footage. Percentiles of the smoothed tone, most of the way.
        float aGain = 1.0f, aOff = 0.0f;
        {
            int hist[256] = { 0 };
            int cnt = 0;
            for (int y = 0; y < h; y += 3) {
                const float* d = C.D.row(y);
                for (int x = 0; x < w; x += 3) { ++hist[std::min(255, std::max(0, (int)(d[x] * 255.0f)))]; ++cnt; }
            }
            int lo = 0, hi = 255, run = 0;
            for (int i = 0; i < 256; ++i) { run += hist[i]; if (run >= cnt * 4 / 100) { lo = i; break; } }
            run = 0;
            for (int i = 255; i >= 0; --i) { run += hist[i]; if (run >= cnt * 4 / 100) { hi = i; break; } }
            const float l0 = lo / 255.0f, l1 = std::max(hi / 255.0f, l0 + 0.28f);
            const float g = 0.86f / (l1 - l0), o = 0.07f - l0 * g;
            aGain = lerpf(1.0f, g, 0.7f); aOff = lerpf(0.0f, o, 0.7f);
        }
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            float* d = C.D.row(y);
            for (int x = 0; x < w; ++x) {
                float l = (d[x] * aGain + aOff - 0.5f) * ct + 0.5f + ex;
                if (invert > 0.5f) l = 1.0f - l;
                d[x] = saturate((wp - l) * inv);
            }
        }
    }

    // fine edges (XDoG): the dark side of every edge, and thin dark lines
    Plane g1 = C.L, g2;
    {
        const float sg = std::max(0.5f, P.v[PSV_LINE_DETAIL]);
        psGauss(g1, sg, tmp);
        g2 = g1;
        psGauss(g2, sg * 1.249f, tmp);          // sqrt(1.6^2 - 1) : total 1.6 sigma
        const float sens = P.v[PSV_LINE_SENS] / 100.0f;
        const float phi = lerpf(30.0f, 400.0f, sens * sens);
        const float thr = lerpf(0.020f, 0.0005f, sens);
        C.E.init(w, h);
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            const float* a = g1.row(y); const float* b = g2.row(y);
            float* e = C.E.row(y);
            for (int x = 0; x < w; ++x) {
                const float u = a[x] - 0.985f * b[x];
                const float resp = -(u - 0.015f * b[x]) - thr;      // only the DoG, less the threshold
                e[x] = resp > 0.0f ? std::tanh(phi * resp) : 0.0f;
            }
        }
    }

    C.pig.init(w, h);
    PSStats st;
    const float lineBoil = P.v[PSV_LIFE_BOIL_LINE] / 100.0f;

    // ---- coarse planes: construction, guides, form ----
    Plane Lh;
    psHalf(C.L, Lh);
    Plane Fxx, Fxy, Fyy;
    PSForm form = { &Fxx, &Fxy, &Fyy, 4.0f };
    const bool needForm = P.hatchMode != PSH_FIXED && P.v[PSV_HAT_AMT] > 0.2f;
    if (needForm) {
        Plane Lq;
        psHalf(Lh, Lq);
        const float fs = std::max(1.0f, 10.0f * ds / 4.0f);
        Plane t2;
        psGauss(Lq, fs, t2);
        psTensor(Lq, Fxx, Fxy, Fyy, 0);
        blurPlane(Fxx, fs * 1.6f); blurPlane(Fxy, fs * 1.6f); blurPlane(Fyy, fs * 1.6f);
    }

    // ---- 4. shading first into the pigment layer (smudged before lines) ----
    const float hatAmt = P.v[PSV_HAT_AMT] / 100.0f;
    const float imgCol = P.v[PSV_MED_IMGCOL] / 100.0f;
    const int layers = std::min(4, std::max(1, (int)(P.v[PSV_HAT_LAYERS] + 0.5f)));
    const float baseAng = -P.v[PSV_HAT_ANGLE] * kPI / 180.0f;     // screen y is down
    const float guideSh = P.v[PSV_GD_SH_AMT] / 100.0f, guideHi = P.v[PSV_GD_HI_AMT] / 100.0f;
    const float shLevel = P.v[PSV_GD_SH_LEVEL] / 100.0f;
    if (hatAmt > 0.002f && C.hatP > 0.0f) {
        const float turn[4] = { 0.0f, -P.v[PSV_HAT_CROSS] * kPI / 180.0f, -P.v[PSV_HAT_THIRD] * kPI / 180.0f,
                                -P.v[PSV_HAT_CROSS] * 0.5f * kPI / 180.0f };
        for (int k = 0; k < layers; ++k) {
            PSHatch H;
            H.angle = baseAng + turn[k];
            H.spacing = P.v[PSV_HAT_SPACING] * (1.0f + 0.07f * k);
            H.len = P.v[PSV_HAT_LEN] * (1.0f - 0.08f * k);
            H.weight = P.v[PSV_HAT_WEIGHT];
            H.step = std::max(0.03f, P.v[PSV_HAT_STEP] / 100.0f);
            H.thr = P.v[PSV_HAT_START] / 100.0f + H.step * (float)k;
            H.amt = hatAmt * (k == 0 ? 0.80f : 0.92f);
            H.col = P.c[PSC_HATCH];
            H.layer = k;
            H.t0 = (float)k / (float)layers; H.t1 = (float)(k + 1) / (float)layers;
            H.flow = P.hatchMode != PSH_FIXED;
            H.flowTurn = (P.hatchMode == PSH_ACROSS ? kPI * 0.5f : 0.0f) + turn[k];
            H.imgCol = imgCol;
            H.stageP = C.hatP;
            psHatchLayer(C, H, needForm ? &form : nullptr);
        }
    }
    // shadow fill for the guides: one light open hatch in the guide colour
    const bool given = P.guide[0] && P.guide[0]->w == w && P.guide[0]->h == h;
    if (given && P.v[PSV_GD_FILL] > 0.2f && C.hatP > 0.0f) {
        // the caller's shadow areas, each filled with one open hatch in its
        // pencil (the second shadow crosses the first)
        Plane keep;
        std::swap(keep, C.D);
        for (int g = 0; g < 2; ++g) {
            const Plane* m = P.guide[g];
            if (!m || m->w != w || m->h != h || guideSh <= 0.002f) continue;
            C.D = *m;
            PSHatch H;
            H.angle = baseAng - (g ? 0.9f : 0.0f);
            H.spacing = P.v[PSV_HAT_SPACING] * (g ? 0.9f : 1.0f);
            H.len = P.v[PSV_HAT_LEN] * 1.3f;
            H.weight = P.v[PSV_HAT_WEIGHT] * 1.2f;
            H.step = 0.05f;
            H.thr = 0.45f;
            H.amt = std::min(1.0f, guideSh * P.v[PSV_GD_FILL] / 100.0f * 1.5f);
            H.col = g ? P.guide2Col : P.c[PSC_SHADOW];
            H.layer = 5 + g;
            H.ignoreEdges = true;
            H.t0 = 0.0f; H.t1 = 1.0f;
            H.flow = false; H.flowTurn = 0.0f; H.imgCol = 0.0f;
            H.stageP = C.hatP;
            psHatchLayer(C, H, nullptr);
        }
        std::swap(keep, C.D);
    }
    if (!given && guideSh > 0.002f && P.v[PSV_GD_FILL] > 0.2f && C.hatP > 0.0f) {
        PSHatch H;
        H.angle = baseAng;
        H.spacing = P.v[PSV_HAT_SPACING] * 1.5f;
        H.len = P.v[PSV_HAT_LEN] * 1.3f;
        H.weight = P.v[PSV_HAT_WEIGHT] * 1.1f;
        H.step = 0.25f;
        H.thr = shLevel;
        H.amt = guideSh * P.v[PSV_GD_FILL] / 100.0f * 0.7f;
        H.col = P.c[PSC_SHADOW];
        H.layer = 5;
        H.t0 = 0.0f; H.t1 = 1.0f;
        H.flow = false; H.flowTurn = 0.0f; H.imgCol = 0.0f;
        H.stageP = C.hatP;
        psHatchLayer(C, H, nullptr);
    }

    // smudge: a finger or a stump dragged over the shading
    {
        const float sm = P.v[PSV_MED_SMUDGE] / 100.0f;
        if (sm > 0.005f) {
            const float rad = 2.0f * ds + P.v[PSV_HAT_WEIGHT] * 2.2f + P.v[PSV_HAT_SPACING] * 0.5f;
            Plane* pl[4] = { &C.pig.r, &C.pig.g, &C.pig.b, &C.pig.a };
            const float k = std::min(1.0f, sm * 1.15f);
            for (int q = 0; q < 4; ++q) {
                Plane b = *pl[q];
                blurPlane(b, rad);
                float* d = pl[q]->v.data(); const float* s = b.v.data();
                const size_t nn = pl[q]->v.size();
                for (size_t i = 0; i < nn; ++i) d[i] = lerpf(d[i], s[i], k);
            }
        }
    }

    // ---- 2. construction ----
    std::vector<PSPt> pts;
    std::vector<PSPath> paths;
    Plane hxx, hxy, hyy, Eh;
    if (P.v[PSV_CON_AMT] > 0.2f && C.conP > 0.0f) {
        Plane c1 = Lh, c2;
        const float sg = std::max(0.8f, P.v[PSV_CON_SCALE] * 0.5f);
        psGauss(c1, sg, tmp);
        c2 = c1;
        psGauss(c2, sg * 1.249f, tmp);
        Eh.init(Lh.w, Lh.h);
        for (size_t i = 0; i < Eh.v.size(); ++i) {
            const float resp = -(c1.v[i] - c2.v[i]) - 0.004f;
            Eh.v[i] = resp > 0.0f ? std::tanh(70.0f * resp) : 0.0f;
        }
        psTensor(c1, hxx, hxy, hyy, 2);
        PSField F = { &Eh, &hxx, &hxy, &hyy, 2.0f };
        psTrace(F, 0.30f, std::max(3, (int)(sg * 2.0f)), 3000, std::max(24.0f * ds, P.v[PSV_CON_CHORD] * 0.3f), pts, paths);
        st.conPaths = (int)paths.size();
        psEmitConstruction(C, pts, paths);
    }

    // ---- shadow / highlight guides: the tone's own contour, in colour ----
    if (given && C.lineP > 0.0f) {
        // the caller's areas: their own outline (the 0.5 contour), in colour
        for (int g = 0; g < 3; ++g) {
            const Plane* m = P.guide[g];
            const float amt = g == 2 ? guideHi : guideSh;
            if (!m || m->w != w || m->h != h || amt <= 0.002f) continue;
            Plane Dh;
            psHalf(*m, Dh);
            psGauss(Dh, std::max(1.0f, 1.2f * ds), tmp);
            psTensor(Dh, hxx, hxy, hyy, 2);
            Eh.init(Dh.w, Dh.h);
            for (int y = 1; y < Dh.h - 1; ++y)
                for (int x = 1; x < Dh.w - 1; ++x) {
                    const float gx = 0.5f * (Dh.at(x + 1, y) - Dh.at(x - 1, y));
                    const float gy = 0.5f * (Dh.at(x, y + 1) - Dh.at(x, y - 1));
                    const float gm = std::sqrt(gx * gx + gy * gy);
                    if (gm < 0.01f) continue;
                    const float dist = std::fabs(Dh.at(x, y) - 0.5f) / gm;
                    Eh.at(x, y) = saturate(1.0f - dist / 1.6f) * saturate(gm * 8.0f);
                }
            pts.clear(); paths.clear();
            PSField F = { &Eh, &hxx, &hxy, &hyy, 2.0f };
            psTrace(F, 0.25f, 2, 4000, 6.0f * ds, pts, paths);
            st.guidePaths += (int)paths.size();
            PSLineStyle ls;
            ls.amt = std::min(1.0f, amt * 1.1f); ls.weight = P.v[PSV_LINE_WEIGHT] * 0.85f; ls.wFrom = 0.0f;
            ls.len = P.v[PSV_LINE_LEN] * 1.2f; ls.straight = 0.0f; ls.over = P.v[PSV_LINE_OVER] * 0.3f;
            ls.wobble = P.v[PSV_LINE_WOBBLE] * 0.8f + 0.2f * ds; ls.breaks = 0.06f; ls.dbl = 0.0f;
            ls.pvar = 0.35f; ls.taper = 0.5f;
            ls.col = g == 0 ? P.c[PSC_SHADOW] : (g == 1 ? P.guide2Col : P.c[PSC_HILITE]);
            ls.imgCol = 0.0f; ls.stageP = C.lineP; ls.boil = lineBoil; ls.salt = 500u + (uint32_t)g * 77u;
            psEmitLines(C, pts, paths, ls);
        }
    }
    if (!given && (guideSh > 0.002f || guideHi > 0.002f) && C.lineP > 0.0f) {
        Plane Dh;
        psHalf(C.D, Dh);
        psGauss(Dh, std::max(1.0f, 2.5f * ds), tmp);
        psTensor(Dh, hxx, hxy, hyy, 2);
        for (int g = 0; g < 2; ++g) {
            const float amt = g == 0 ? guideSh : guideHi;
            if (amt <= 0.002f) continue;
            // highlight level is given as brightness; D is darkness
            const float level = g == 0 ? shLevel : saturate(1.0f - P.v[PSV_GD_HI_LEVEL] / 100.0f) * 0.9f + 0.02f;
            Eh.init(Dh.w, Dh.h);
            const int hw2 = Dh.w, hh2 = Dh.h;
            for (int y = 1; y < hh2 - 1; ++y)
                for (int x = 1; x < hw2 - 1; ++x) {
                    const float gx = 0.5f * (Dh.at(x + 1, y) - Dh.at(x - 1, y));
                    const float gy = 0.5f * (Dh.at(x, y + 1) - Dh.at(x, y - 1));
                    const float gm = std::sqrt(gx * gx + gy * gy);
                    if (gm < 0.006f) continue;
                    const float dist = std::fabs(Dh.at(x, y) - level) / gm;
                    Eh.at(x, y) = saturate(1.0f - dist / 1.6f) * saturate(gm * 60.0f);
                }
            pts.clear(); paths.clear();
            PSField F = { &Eh, &hxx, &hxy, &hyy, 2.0f };
            psTrace(F, 0.45f, 4, 3000, 30.0f * ds, pts, paths);
            st.guidePaths += (int)paths.size();
            PSLineStyle ls;
            ls.amt = amt * 0.85f; ls.weight = P.v[PSV_LINE_WEIGHT] * 0.9f; ls.wFrom = 0.0f;
            ls.len = P.v[PSV_LINE_LEN] * 1.2f; ls.straight = 0.0f; ls.over = P.v[PSV_LINE_OVER] * 0.3f;
            ls.wobble = P.v[PSV_LINE_WOBBLE] * 0.8f + 0.3f * ds; ls.breaks = 0.12f; ls.dbl = 0.0f;
            ls.pvar = 0.4f; ls.taper = 0.6f;
            ls.col = P.c[g == 0 ? PSC_SHADOW : PSC_HILITE];
            ls.imgCol = 0.0f; ls.stageP = C.lineP; ls.boil = lineBoil; ls.salt = 500u + (uint32_t)g * 77u;
            psEmitLines(C, pts, paths, ls);
        }
    }

    // ---- 3. outlines ----
    if (P.v[PSV_LINE_AMT] > 0.2f && C.lineP > 0.0f) {
        Plane jxx, jxy, jyy;
        psTensor(g1, jxx, jxy, jyy, 2);
        pts.clear(); paths.clear();
        PSField F = { &C.E, &jxx, &jxy, &jyy, 1.0f };
        psTrace(F, 0.13f, std::max(3, (int)(3.0f * ds + 0.5f)), 6000, P.v[PSV_LINE_MINLEN], pts, paths);
        st.linePaths = (int)paths.size();
        if (stats && stats->dbgPaths)
            for (size_t k = 0; k < paths.size(); ++k)
                for (int i = 0; i < paths[k].count; ++i) {
                    stats->dbgPaths->push_back(pts[(size_t)(paths[k].start + i)].x);
                    stats->dbgPaths->push_back(pts[(size_t)(paths[k].start + i)].y);
                    stats->dbgPaths->push_back((float)k);
                }
        PSLineStyle ls;
        ls.amt = P.v[PSV_LINE_AMT] / 100.0f; ls.weight = P.v[PSV_LINE_WEIGHT];
        ls.wFrom = P.v[PSV_LINE_WFROM] / 100.0f; ls.len = P.v[PSV_LINE_LEN];
        ls.straight = P.v[PSV_LINE_STRAIGHT] / 100.0f; ls.over = P.v[PSV_LINE_OVER];
        ls.wobble = P.v[PSV_LINE_WOBBLE]; ls.breaks = P.v[PSV_LINE_BREAKS] / 100.0f;
        ls.dbl = P.v[PSV_LINE_DOUBLE] / 100.0f; ls.pvar = P.v[PSV_LINE_PVAR] / 100.0f;
        ls.taper = P.v[PSV_LINE_TAPER] / 100.0f;
        ls.col = P.c[PSC_LINE]; ls.imgCol = imgCol * 0.7f;
        ls.stageP = C.lineP; ls.boil = lineBoil; ls.salt = 0u;
        psEmitLines(C, pts, paths, ls);
    }

    // ---- eraser smudges, at quarter size ----
    const int ew = w / 4 + 2, eh = h / 4 + 2;
    Plane Er;
    const int nEr = (int)(P.v[PSV_PAP_ERASE_N] + 0.5f);
    const float erS = P.v[PSV_PAP_ERASE] / 100.0f;
    const bool hasEr = nEr > 0 && erS > 0.005f;
    if (hasEr) {
        Er.init(ew, eh);
        const float md = (float)std::min(w, h);
        for (int k = 0; k < nEr; ++k) {
            const uint32_t hk = P.seed + 60013u * (uint32_t)(k + 1);
            const float cx = hash1(hk) * w, cy = hash1(hk + 1u) * h;
            const float ang = (hash1(hk + 2u) - 0.5f) * kPI;
            const float len = md * (0.10f + 0.22f * hash1(hk + 3u));
            const float wid = md * (0.018f + 0.035f * hash1(hk + 4u));
            const float ex = std::cos(ang), ey = std::sin(ang);
            const float str = 0.55f + 0.45f * hash1(hk + 5u);
            const int x0 = std::max(0, (int)((cx - len - wid) / 4)), x1 = std::min(ew - 1, (int)((cx + len + wid) / 4) + 1);
            const int y0 = std::max(0, (int)((cy - len - wid) / 4)), y1 = std::min(eh - 1, (int)((cy + len + wid) / 4) + 1);
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float rx = x * 4.0f - cx, ry = y * 4.0f - cy;
                    const float u = clampf(rx * ex + ry * ey, -len, len);
                    const float v = -rx * ey + ry * ex;
                    const float qx = rx - ex * u, qy = ry - ey * u;
                    const float d = std::sqrt(qx * qx + qy * qy) / wid;
                    if (d >= 1.0f) continue;
                    // a rubber leaves streaks along the way it was dragged
                    const float streak = 0.65f + 0.35f * vnoise1(v / (wid * 0.16f) + k * 10.0f, hk);
                    const float m = str * streak * (1.0f - d * d) * (1.0f - d * d);
                    float& e = Er.at(x, y);
                    e = std::max(e, m);
                }
        }
    }

    // ---- 5. pigment on paper ----
    const PSRGB paper = P.c[PSC_PAPER];
    const PSRGB hatchCol = P.c[PSC_HATCH];
    const float grain = saturate(P.v[PSV_MED_GRAIN] / 100.0f * P.mm.grainMul);
    const float depth = P.v[PSV_PAP_DEPTH] / 100.0f;
    const float fibre = P.v[PSV_PAP_FIBRE] / 100.0f;
    const float vig = P.v[PSV_PAP_VIG] / 100.0f;
    const float wash = P.v[PSV_MED_WASH] / 100.0f * C.hatP * (hatAmt > 0.002f ? 1.0f : 0.0f);
    const float satK = P.v[PSV_MED_SAT] / 100.0f;
    const float glow = P.v[PSV_LIFE_LT_GLOW] / 100.0f;
    const float flick = 1.0f + P.v[PSV_LIFE_LT_FLICK] / 100.0f * 0.16f
                      * (hash2((uint32_t)frame, P.seed + 5150u) - 0.5f)
                      * (1.0f + 0.5f * (hash2((uint32_t)(frame / 5), P.seed + 5151u) - 0.5f));
    const int cmp = P.composite;
    const float paperLum = 0.299f * paper.r + 0.587f * paper.g + 0.114f * paper.b;
    const float dustK = paperLum > 0.5f ? -1.0f : 1.0f;      // smears darken light paper, lighten a board
    const float cxm = 0.5f * (float)w, cym = 0.5f * (float)h;
    const float invR = 1.0f / std::sqrt(cxm * cxm + cym * cym);
    const float holeR = 0.012f * (float)h, holeX = 0.040f * (float)std::min(w, h) * 1.2f;
    const float holeStep = 0.075f * (float)h;
    double pigSum = 0.0;

    #pragma omp parallel for reduction(+:pigSum)
    for (int y = 0; y < h; ++y) {
        PF_Pixel* dp = dst.row(y);
        const PF_Pixel* sp = src.row(y);
        const float* pr = C.pig.r.row(y); const float* pg = C.pig.g.row(y);
        const float* pb = C.pig.b.row(y); const float* pa = C.pig.a.row(y);
        const float* dr = C.D.row(y);
        for (int x = 0; x < w; ++x) {
            float A = pa[x];
            float cr = hatchCol.r, cg = hatchCol.g, cb = hatchCol.b;
            if (A > 0.0005f) { const float ia = 1.0f / A; cr = pr[x] * ia; cg = pg[x] * ia; cb = pb[x] * ia; }
            const float tooth = C.tile.t(x, y);
            const bool inside = psInside(C, (float)x, (float)y);

            // stumped tone: a soft continuous layer under the strokes
            if (wash > 0.001f && inside) {
                const float d = dr[x];
                const float wa = wash * 0.62f * d * std::sqrt(d) * C.darkMax;
                if (wa > 0.001f) {
                    float wr = hatchCol.r, wg = hatchCol.g, wb = hatchCol.b;
                    if (imgCol > 0.001f) {
                        float ir, ig, ib;
                        psSrcColour(C, (float)x, (float)y, ir, ig, ib);
                        const float l = 0.299f * ir + 0.587f * ig + 0.114f * ib;
                        ir = saturate(l + (ir - l) * satK); ig = saturate(l + (ig - l) * satK); ib = saturate(l + (ib - l) * satK);
                        if (invert > 0.5f) { ir = lerpf(ir, 1.0f, 0.35f); ig = lerpf(ig, 1.0f, 0.35f); ib = lerpf(ib, 1.0f, 0.35f); }
                        else {
                            const float mxv = std::max(ir, std::max(ig, ib));
                            if (mxv > 0.02f) { const float kk = lerpf(1.0f, 0.86f / mxv, 0.7f); ir = saturate(ir * kk); ig = saturate(ig * kk); ib = saturate(ib * kk); }
                        }
                        wr = lerpf(wr, ir, imgCol); wg = lerpf(wg, ig, imgCol); wb = lerpf(wb, ib, imgCol);
                    }
                    const float nA = A + wa * (1.0f - A);
                    const float k = wa * (1.0f - A) / std::max(1e-4f, nA);
                    cr = lerpf(cr, wr, k); cg = lerpf(cg, wg, k); cb = lerpf(cb, wb, k);
                    A = nA;
                }
            }

            // eraser
            float er = 0.0f;
            if (hasEr) {
                const float fx = x * 0.25f, fy = y * 0.25f;
                er = psSample(Er, fx, fy) * erS;
                A *= 1.0f - er * (0.75f + 0.25f * tooth);
            }

            // tooth: pigment reaches a point once the pressure exceeds its depth
            const float q = 1.0f - tooth;
            // ... and the deepest pits stay clean however hard the pencil is pressed
            const float pit = smoothstepf(0.84f, 1.0f, q);
            const float At = saturate((A * 1.2f - q) * 1.7f + 0.5f) * saturate(A * 5.0f)
                           * (1.0f - 0.8f * pit * (1.0f - 0.25f * A));
            float Ae = lerpf(A, At, grain);
            if (glow > 0.0f) Ae *= 1.0f - 0.22f * glow;

            // paper
            const float rx = ((float)x - cxm) * invR, ry = ((float)y - cym) * invR;
            const float rr = rx * rx + ry * ry;
            float sh = 1.0f + (tooth - 0.5f) * depth * 0.07f + C.tile.f(x, y) * fibre * 0.07f;
            sh *= 1.0f - vig * 0.55f * smoothstepf(0.25f, 1.05f, rr);
            float lr = paper.r * sh, lg = paper.g * sh, lb = paper.b * sh;
            if (hasEr && er > 0.0f) {
                const float k = er * 0.10f * dustK;
                lr += k; lg += k; lb += k;
            }
            if (glow > 0.0f) {
                const float gk = glow * (0.05f + 0.16f * (1.0f - smoothstepf(0.0f, 0.9f, rr)));
                lr += gk * 1.0f; lg += gk * 0.96f; lb += gk * 0.82f;
            }
            if (P.sketchbook) {
                // page edge, gutter shadow on the binding side, punched holes
                const float ed = (float)std::min(std::min(x, w - 1 - x), std::min(y, h - 1 - y));
                const float es = 1.0f - 0.22f * (1.0f - smoothstepf(0.0f, 10.0f * ds, ed));
                const float gut = 1.0f - 0.16f * (1.0f - smoothstepf(0.0f, 0.09f * (float)w, (float)x));
                lr *= es * gut; lg *= es * gut; lb *= es * gut;
                const float hy = std::fmod((float)y + holeStep * 0.5f, holeStep) - holeStep * 0.5f;
                const float hd = std::sqrt(((float)x - holeX) * ((float)x - holeX) + hy * hy);
                const float hole = 1.0f - smoothstepf(holeR - 1.0f, holeR + 1.0f, hd);
                const float rim = (1.0f - smoothstepf(holeR, holeR + 5.0f * ds, hd)) * 0.18f;
                lr *= 1.0f - rim; lg *= 1.0f - rim; lb *= 1.0f - rim;
                lr = lerpf(lr, 0.10f, hole); lg = lerpf(lg, 0.10f, hole); lb = lerpf(lb, 0.11f, hole);
                Ae *= 1.0f - hole;
            }

            pigSum += Ae;
            float orr, og, ob, oa;
            if (cmp == PSCMP_STROKES) {
                orr = cr; og = cg; ob = cb; oa = Ae;
            } else if (cmp == PSCMP_OVER) {
                const float sa = sp[x].alpha / 255.0f;
                orr = lerpf(sp[x].red / 255.0f, cr, Ae);
                og = lerpf(sp[x].green / 255.0f, cg, Ae);
                ob = lerpf(sp[x].blue / 255.0f, cb, Ae);
                oa = sa + Ae * (1.0f - sa);
            } else {
                orr = (lr * (1.0f - Ae) + cr * Ae) * flick;
                og = (lg * (1.0f - Ae) + cg * Ae) * flick;
                ob = (lb * (1.0f - Ae) + cb * Ae) * flick;
                oa = 1.0f;
            }
            dp[x].alpha = to8(oa);
            dp[x].red = to8(orr);
            dp[x].green = to8(og);
            dp[x].blue = to8(ob);
        }
    }
    // anything the output has beyond the input: plain paper / clear
    for (int y = 0; y < dst.h; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = (y < h ? w : 0); x < dst.w; ++x) {
            dp[x].alpha = cmp == PSCMP_PAPER ? 255 : 0;
            dp[x].red = to8(paper.r); dp[x].green = to8(paper.g); dp[x].blue = to8(paper.b);
        }
    }
    st.pigment = pigSum / ((double)w * h);
    if (stats) {
        st.dbgEdges = stats->dbgEdges; st.dbgPaths = stats->dbgPaths;
        if (st.dbgEdges) *st.dbgEdges = C.E;
        *stats = st;
    }
}

} // namespace ztfx

#endif // ZTFX_PENCILSKETCH_H
