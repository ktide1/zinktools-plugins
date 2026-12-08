/*
 * ZT Pencil Sketch - footage redrawn as a pencil drawing built from strokes.
 *
 * Not an edge filter with a paper texture multiplied over it. The picture is
 * taken apart the way a draughtsman reads it and put back down as marks:
 *
 *   CONSTRUCTION  long straight light chords through the big shapes, running
 *                 on past their ends, drawn more than once.
 *   OUTLINES      edges found with a difference of Gaussians (XDoG style) and
 *                 traced as strokes that wobble, taper, break, overshoot the
 *                 corner and now and then get a second pass.
 *   HATCHING      tone made of individual strokes on a lattice fixed to the
 *                 page: a light single hatch, a cross hatch where it is
 *                 darker, a third direction in the darks. Strokes lift where
 *                 the tone gets too light and stop at an outline.
 *   MEDIUM        graphite, coloured pencil, charcoal, ballpoint, blue pencil
 *                 rough, chalk on a dark board - pigment that catches the
 *                 peaks of the paper tooth and leaves the pits white.
 *
 * Play Mode draws it on in that order (construction, outlines, shading). For
 * a straight filter on moving footage set Play Mode to Finished Drawing.
 * Boil re-rolls every stroke a little once per held drawing; nothing swims,
 * because the hatch lattice and the paper are fixed to the page.
 *
 * A PRESET IS A STARTING POINT: it changes what each control's default stands
 * for, and every control keeps its whole range on top of it.
 *
 * This is an image filter. There is nothing in it to place in depth, so it
 * does not read the comp camera (out_flags2 = 0).
 *
 * All drawing code is in ZTFX_PencilSketch.h (shared with the offline preview).
 */

#include "ZTFX_Common.h"
#include "ZTFX_PencilSketch.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    PK_INPUT = 0,
    PK_PRESET,

    PK_T_TONE,
    PK_EXPOSURE, PK_CONTRAST, PK_TONE_SMOOTH, PK_WHITE_PT, PK_BLACK_PT,
    PK_T_TONE_END,

    PK_T_LINE,
    PK_LINE_AMT, PK_LINE_DETAIL, PK_LINE_SENS, PK_LINE_WEIGHT, PK_LINE_WFROM,
    PK_LINE_LEN, PK_LINE_STRAIGHT, PK_LINE_OVER, PK_LINE_WOBBLE, PK_LINE_BREAKS,
    PK_LINE_DOUBLE, PK_LINE_PVAR, PK_LINE_TAPER, PK_LINE_MINLEN, PK_LINE_COL,
    PK_T_LINE_END,

    PK_T_CON,
    PK_CON_AMT, PK_CON_SCALE, PK_CON_CHORD, PK_CON_EXTEND, PK_CON_LOOSE,
    PK_CON_PASSES, PK_CON_ERASE, PK_CON_COL,
    PK_T_CON_END,

    PK_T_HATCH,
    PK_HAT_AMT, PK_HAT_MODE, PK_HAT_ANGLE, PK_HAT_CROSS, PK_HAT_THIRD,
    PK_HAT_LAYERS, PK_HAT_START, PK_HAT_STEP, PK_HAT_LEN, PK_HAT_LENVAR,
    PK_HAT_SPACING, PK_HAT_DENSE, PK_HAT_WEIGHT, PK_HAT_AJIT, PK_HAT_PJIT,
    PK_HAT_CURVE, PK_HAT_TPRESS, PK_HAT_STOP, PK_HAT_EOVER, PK_HAT_RAGGED,
    PK_HAT_COL,
    PK_T_HATCH_END,

    PK_T_MEDIUM,
    PK_MEDIUM, PK_MED_SOFT, PK_MED_GRAIN, PK_MED_EDGE, PK_MED_SMUDGE,
    PK_MED_WASH, PK_MED_IMGCOL, PK_MED_SAT, PK_MED_HUE,
    PK_T_MEDIUM_END,

    PK_T_GUIDE,
    PK_GD_SH_AMT, PK_GD_SH_LEVEL, PK_GD_HI_AMT, PK_GD_HI_LEVEL, PK_GD_FILL,
    PK_GD_SH_COL, PK_GD_HI_COL,
    PK_T_GUIDE_END,

    PK_T_PAPER,
    PK_PAPER_COL, PK_PAP_TOOTH, PK_PAP_DEPTH, PK_PAP_FIBRE, PK_PAP_VIG,
    PK_PAP_ERASE_N, PK_PAP_ERASE, PK_PAP_MARGIN, PK_SKETCHBOOK,
    PK_T_PAPER_END,

    PK_T_LIFE,
    PK_PLAY, PK_PROGRESS, PK_DRAW_TIME, PK_HOLD_TIME, PK_SHARE_CON,
    PK_SHARE_LINE, PK_BOIL, PK_BOIL_LINE, PK_BOIL_HATCH, PK_LT_GLOW,
    PK_LT_FLICK, PK_PEG,
    PK_T_LIFE_END,

    PK_COMPOSITE,
    PK_SEED,
    PK_NUM_PARAMS
};

/* Which control feeds which value of the look. */
struct PKMap { int param; int value; };
static const PKMap kSliders[] = {
    { PK_EXPOSURE, PSV_EXPOSURE }, { PK_CONTRAST, PSV_CONTRAST },
    { PK_TONE_SMOOTH, PSV_TONE_SMOOTH }, { PK_WHITE_PT, PSV_WHITE_PT },
    { PK_BLACK_PT, PSV_BLACK_PT },
    { PK_LINE_AMT, PSV_LINE_AMT }, { PK_LINE_DETAIL, PSV_LINE_DETAIL },
    { PK_LINE_SENS, PSV_LINE_SENS }, { PK_LINE_WEIGHT, PSV_LINE_WEIGHT },
    { PK_LINE_WFROM, PSV_LINE_WFROM }, { PK_LINE_LEN, PSV_LINE_LEN },
    { PK_LINE_STRAIGHT, PSV_LINE_STRAIGHT }, { PK_LINE_OVER, PSV_LINE_OVER },
    { PK_LINE_WOBBLE, PSV_LINE_WOBBLE }, { PK_LINE_BREAKS, PSV_LINE_BREAKS },
    { PK_LINE_DOUBLE, PSV_LINE_DOUBLE }, { PK_LINE_PVAR, PSV_LINE_PVAR },
    { PK_LINE_TAPER, PSV_LINE_TAPER }, { PK_LINE_MINLEN, PSV_LINE_MINLEN },
    { PK_CON_AMT, PSV_CON_AMT }, { PK_CON_SCALE, PSV_CON_SCALE },
    { PK_CON_CHORD, PSV_CON_CHORD }, { PK_CON_EXTEND, PSV_CON_EXTEND },
    { PK_CON_LOOSE, PSV_CON_LOOSE }, { PK_CON_PASSES, PSV_CON_PASSES },
    { PK_CON_ERASE, PSV_CON_ERASE },
    { PK_HAT_AMT, PSV_HAT_AMT }, { PK_HAT_ANGLE, PSV_HAT_ANGLE },
    { PK_HAT_CROSS, PSV_HAT_CROSS }, { PK_HAT_THIRD, PSV_HAT_THIRD },
    { PK_HAT_LAYERS, PSV_HAT_LAYERS }, { PK_HAT_START, PSV_HAT_START },
    { PK_HAT_STEP, PSV_HAT_STEP }, { PK_HAT_LEN, PSV_HAT_LEN },
    { PK_HAT_LENVAR, PSV_HAT_LENVAR }, { PK_HAT_SPACING, PSV_HAT_SPACING },
    { PK_HAT_DENSE, PSV_HAT_DENSE }, { PK_HAT_WEIGHT, PSV_HAT_WEIGHT },
    { PK_HAT_AJIT, PSV_HAT_AJIT }, { PK_HAT_PJIT, PSV_HAT_PJIT },
    { PK_HAT_CURVE, PSV_HAT_CURVE }, { PK_HAT_TPRESS, PSV_HAT_TPRESS },
    { PK_HAT_STOP, PSV_HAT_STOP }, { PK_HAT_EOVER, PSV_HAT_EOVER },
    { PK_HAT_RAGGED, PSV_HAT_RAGGED },
    { PK_MED_SOFT, PSV_MED_SOFT }, { PK_MED_GRAIN, PSV_MED_GRAIN },
    { PK_MED_EDGE, PSV_MED_EDGE }, { PK_MED_SMUDGE, PSV_MED_SMUDGE },
    { PK_MED_WASH, PSV_MED_WASH }, { PK_MED_IMGCOL, PSV_MED_IMGCOL },
    { PK_MED_SAT, PSV_MED_SAT }, { PK_MED_HUE, PSV_MED_HUE },
    { PK_GD_SH_AMT, PSV_GD_SH_AMT }, { PK_GD_SH_LEVEL, PSV_GD_SH_LEVEL },
    { PK_GD_HI_AMT, PSV_GD_HI_AMT }, { PK_GD_HI_LEVEL, PSV_GD_HI_LEVEL },
    { PK_GD_FILL, PSV_GD_FILL },
    { PK_PAP_TOOTH, PSV_PAP_TOOTH }, { PK_PAP_DEPTH, PSV_PAP_DEPTH },
    { PK_PAP_FIBRE, PSV_PAP_FIBRE }, { PK_PAP_VIG, PSV_PAP_VIG },
    { PK_PAP_ERASE_N, PSV_PAP_ERASE_N }, { PK_PAP_ERASE, PSV_PAP_ERASE },
    { PK_PAP_MARGIN, PSV_PAP_MARGIN },
    { PK_PROGRESS, PSV_LIFE_PROGRESS }, { PK_DRAW_TIME, PSV_LIFE_DRAW },
    { PK_HOLD_TIME, PSV_LIFE_HOLD }, { PK_SHARE_CON, PSV_LIFE_SHARE_CON },
    { PK_SHARE_LINE, PSV_LIFE_SHARE_LINE }, { PK_BOIL_LINE, PSV_LIFE_BOIL_LINE },
    { PK_BOIL_HATCH, PSV_LIFE_BOIL_HATCH }, { PK_LT_GLOW, PSV_LIFE_LT_GLOW },
    { PK_LT_FLICK, PSV_LIFE_LT_FLICK }, { PK_PEG, PSV_LIFE_PEG },
};
static const PKMap kColours[] = {
    { PK_LINE_COL, PSC_LINE }, { PK_CON_COL, PSC_CON }, { PK_HAT_COL, PSC_HATCH },
    { PK_GD_SH_COL, PSC_SHADOW }, { PK_GD_HI_COL, PSC_HILITE }, { PK_PAPER_COL, PSC_PAPER },
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Pencil Sketch v%d.%d\rRedraws footage as a pencil drawing made "
               "of strokes: construction chords, traced outlines that wobble and "
               "overshoot, and hatching that builds in layers and stops at edges. "
               "Play Mode draws it on; Finished Drawing is the plain filter.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;   // Glo=4
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;                           // Glo2=0: no comp camera
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", 10, 1,
        "Graphite Study|Blue Pencil Rough|Coloured Pencil|Charcoal|"
        "Ink Pen Hatching|Chalkboard|Animation Genga|Technical Pen|"
        "Ballpoint Doodle|Sanguine Conte",
        PK_PRESET);

    /* ---- Reading the Footage ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Reading the Footage", 0, PK_T_TONE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Exposure", -100, 100, -100, 100, 0,
                         PF_Precision_INTEGER, 0, 0, PK_EXPOSURE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Tone Contrast (%)", 20, 300, 20, 300, 100,
                         PF_Precision_INTEGER, 0, 0, PK_CONTRAST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Tone Smoothing", 0, 40, 0, 20, 2.5,
                         PF_Precision_TENTHS, 0, 0, PK_TONE_SMOOTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Leave Paper Above (%)", 30, 100, 30, 100, 82,
                         PF_Precision_INTEGER, 0, 0, PK_WHITE_PT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Full Dark Below (%)", 0, 60, 0, 60, 10,
                         PF_Precision_INTEGER, 0, 0, PK_BLACK_PT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PK_T_TONE_END);

    /* ---- Line Work ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Line Work", 0, PK_T_LINE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Darkness (%)", 0, 100, 0, 100, 92,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Detail Size", 0.6, 8, 0.6, 5, 1.3,
                         PF_Precision_HUNDREDTHS, 0, 0, PK_LINE_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Edge Sensitivity (%)", 0, 100, 0, 100, 55,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_SENS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Weight", 0.4, 12, 0.4, 8, 1.7,
                         PF_Precision_HUNDREDTHS, 0, 0, PK_LINE_WEIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Weight From Contrast (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_WFROM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Stroke Length", 12, 600, 12, 400, 90,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_LEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Straighten (%)", 0, 100, 0, 100, 20,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_STRAIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Corner Overshoot", 0, 40, 0, 30, 6,
                         PF_Precision_TENTHS, 0, 0, PK_LINE_OVER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hand Wobble", 0, 8, 0, 5, 1.0,
                         PF_Precision_HUNDREDTHS, 0, 0, PK_LINE_WOBBLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Breaks (%)", 0, 90, 0, 90, 15,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_BREAKS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Double Lines (%)", 0, 100, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_DOUBLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Pressure Variation (%)", 0, 100, 0, 100, 50,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_PVAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("End Taper (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_TAPER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ignore Specks Below", 0, 80, 0, 60, 10,
                         PF_Precision_INTEGER, 0, 0, PK_LINE_MINLEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Line Colour", 40, 40, 44, PK_LINE_COL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PK_T_LINE_END);

    /* ---- Construction Lines ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Construction Lines", 0, PK_T_CON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Construction Lines (%)", 0, 100, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, PK_CON_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Block-In Size", 2, 24, 2, 16, 5,
                         PF_Precision_TENTHS, 0, 0, PK_CON_SCALE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Chord Length", 30, 600, 30, 400, 130,
                         PF_Precision_INTEGER, 0, 0, PK_CON_CHORD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Extend Past Ends (%)", 0, 150, 0, 150, 30,
                         PF_Precision_INTEGER, 0, 0, PK_CON_EXTEND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Looseness", 0, 20, 0, 15, 3.5,
                         PF_Precision_TENTHS, 0, 0, PK_CON_LOOSE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Passes", 1, 4, 1, 4, 2,
                         PF_Precision_INTEGER, 0, 0, PK_CON_PASSES);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Erase When Inked (%)", 0, 100, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, PK_CON_ERASE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Construction Colour", 96, 96, 102, PK_CON_COL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PK_T_CON_END);

    /* ---- Hatching ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Hatching", 0, PK_T_HATCH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hatching Darkness (%)", 0, 100, 0, 100, 72,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hatch Direction", 4, 1,
        "Preset's Own|Fixed Angles|Follow Form|Across Form", PK_HAT_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hatch Angle", -180, 180, -90, 90, 45,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_ANGLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Cross Hatch Turn", 10, 170, 10, 170, 75,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_CROSS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Third Layer Turn", -170, 170, -170, 170, -38,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_THIRD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hatch Layers", 1, 4, 1, 4, 3,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_LAYERS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("First Layer Starts (%)", 0, 90, 0, 90, 30,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_START);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Next Layer Every (%)", 4, 60, 4, 60, 24,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_STEP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hatch Stroke Length", 8, 600, 8, 300, 64,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_LEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Length Variation (%)", 0, 90, 0, 90, 45,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_LENVAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hatch Spacing", 2, 60, 2, 30, 6,
                         PF_Precision_TENTHS, 0, 0, PK_HAT_SPACING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Density Builds In Darks (%)", 0, 100, 0, 100, 50,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_DENSE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hatch Weight", 0.4, 30, 0.4, 12, 1.2,
                         PF_Precision_HUNDREDTHS, 0, 0, PK_HAT_WEIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Angle Jitter", 0, 30, 0, 30, 5,
                         PF_Precision_TENTHS, 0, 0, PK_HAT_AJIT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spacing Jitter (%)", 0, 100, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_PJIT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wrist Arc (%)", 0, 100, 0, 100, 25,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_CURVE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Press Harder In Darks (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_TPRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stop At Edges (%)", 0, 100, 0, 100, 85,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_STOP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Edge Overshoot", 0, 20, 0, 20, 2.5,
                         PF_Precision_TENTHS, 0, 0, PK_HAT_EOVER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ragged Tone Boundary (%)", 0, 100, 0, 100, 40,
                         PF_Precision_INTEGER, 0, 0, PK_HAT_RAGGED);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Hatch Colour", 52, 52, 58, PK_HAT_COL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PK_T_HATCH_END);

    /* ---- Pencil & Pigment ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Pencil & Pigment", 0, PK_T_MEDIUM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Medium", 7, 1,
        "Preset's Own|Graphite|Coloured Pencil|Charcoal|Ballpoint|"
        "Blue Pencil Rough|Chalk On Dark Paper", PK_MEDIUM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Pencil Softness (H to B)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, PK_MED_SOFT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Grain On Tooth (%)", 0, 100, 0, 100, 45,
                         PF_Precision_INTEGER, 0, 0, PK_MED_GRAIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stroke Edge Softness", 0, 4, 0, 4, 0.5,
                         PF_Precision_HUNDREDTHS, 0, 0, PK_MED_EDGE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Smudge (%)", 0, 100, 0, 100, 8,
                         PF_Precision_INTEGER, 0, 0, PK_MED_SMUDGE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stumped Tone (%)", 0, 100, 0, 100, 18,
                         PF_Precision_INTEGER, 0, 0, PK_MED_WASH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Colour From Footage (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, PK_MED_IMGCOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Colour Boost (%)", 0, 300, 0, 300, 130,
                         PF_Precision_INTEGER, 0, 0, PK_MED_SAT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hue Layering", 0, 90, 0, 90, 18,
                         PF_Precision_INTEGER, 0, 0, PK_MED_HUE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PK_T_MEDIUM_END);

    /* ---- Shadow Guides ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Shadow Guides", 0, PK_T_GUIDE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Shadow Guide (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, PK_GD_SH_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Shadow Level (%)", 5, 95, 5, 95, 55,
                         PF_Precision_INTEGER, 0, 0, PK_GD_SH_LEVEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Highlight Guide (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, PK_GD_HI_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Highlight Level (%)", 5, 95, 5, 95, 85,
                         PF_Precision_INTEGER, 0, 0, PK_GD_HI_LEVEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Guide Fill (%)", 0, 100, 0, 100, 50,
                         PF_Precision_INTEGER, 0, 0, PK_GD_FILL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Shadow Guide Colour", 60, 110, 220, PK_GD_SH_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Highlight Guide Colour", 228, 72, 60, PK_GD_HI_COL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PK_T_GUIDE_END);

    /* ---- Paper ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Paper", 0, PK_T_PAPER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Paper Colour", 244, 240, 230, PK_PAPER_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Tooth Size", 0.8, 12, 0.8, 8, 2.0,
                         PF_Precision_TENTHS, 0, 0, PK_PAP_TOOTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Tooth Depth (%)", 0, 100, 0, 100, 45,
                         PF_Precision_INTEGER, 0, 0, PK_PAP_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Paper Fibres (%)", 0, 100, 0, 100, 20,
                         PF_Precision_INTEGER, 0, 0, PK_PAP_FIBRE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Vignette (%)", 0, 100, 0, 100, 18,
                         PF_Precision_INTEGER, 0, 0, PK_PAP_VIG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Eraser Smudges", 0, 12, 0, 12, 3,
                         PF_Precision_INTEGER, 0, 0, PK_PAP_ERASE_N);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Eraser Strength (%)", 0, 100, 0, 100, 45,
                         PF_Precision_INTEGER, 0, 0, PK_PAP_ERASE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Margin (%)", 0, 30, 0, 30, 0,
                         PF_Precision_TENTHS, 0, 0, PK_PAP_MARGIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Sketchbook Page", 0, 0, PK_SKETCHBOOK);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PK_T_PAPER_END);

    /* ---- Draw-On & Boil ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Draw-On & Boil", 0, PK_T_LIFE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 4, 1,
        "Auto Draw-On (Loop)|Auto Draw-On (Once)|Progress Slider|Finished Drawing",
        PK_PLAY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress (%)", 0, 100, 0, 100, 65,
                         PF_Precision_TENTHS, 0, 0, PK_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Draw Time (s)", 0.2, 30, 0.2, 10, 3,
                         PF_Precision_TENTHS, 0, 0, PK_DRAW_TIME);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hold Time (s)", 0, 30, 0, 10, 3,
                         PF_Precision_TENTHS, 0, 0, PK_HOLD_TIME);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Construction Share (%)", 2, 60, 2, 60, 18,
                         PF_Precision_INTEGER, 0, 0, PK_SHARE_CON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Outline Share (%)", 5, 80, 5, 80, 37,
                         PF_Precision_INTEGER, 0, 0, PK_SHARE_LINE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Boil", 5, 3, "Off|On 1s|On 2s|On 3s|On 4s", PK_BOIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Boil (%)", 0, 200, 0, 200, 50,
                         PF_Precision_INTEGER, 0, 0, PK_BOIL_LINE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Shading Boil (%)", 0, 200, 0, 200, 50,
                         PF_Precision_INTEGER, 0, 0, PK_BOIL_HATCH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Light Table Glow (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, PK_LT_GLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Light Table Flicker (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, PK_LT_FLICK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Peg Slip", 0, 12, 0, 6, 0,
                         PF_Precision_TENTHS, 0, 0, PK_PEG);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PK_T_LIFE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 3, 1,
        "Drawing On Paper|Strokes Only|Strokes Over Footage", PK_COMPOSITE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 1000, 0, 100, 7,
                         PF_Precision_INTEGER, 0, 0, PK_SEED);

    out_data->num_params = PK_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[PK_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0) return PF_Err_NONE;
    if (!src.base || src.w <= 0 || src.h <= 0) {
        // no input: write every pixel anyway (gotcha 13)
        for (int y = 0; y < dst.h; ++y) {
            PF_Pixel* dp = dst.row(y);
            for (int x = 0; x < dst.w; ++x) { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; }
        }
        return PF_Err_NONE;
    }

    PencilUser U;
    U.preset = params[PK_PRESET]->u.pd.value;
    U.medium = params[PK_MEDIUM]->u.pd.value;
    U.hatchMode = params[PK_HAT_MODE]->u.pd.value;
    U.play = params[PK_PLAY]->u.pd.value;
    U.boil = params[PK_BOIL]->u.pd.value;
    U.composite = params[PK_COMPOSITE]->u.pd.value;
    U.sketchbook = params[PK_SKETCHBOOK]->u.bd.value != 0;
    for (const PKMap& m : kSliders)
        U.v[m.value] = (float)params[m.param]->u.fs_d.value;
    for (const PKMap& m : kColours) {
        const PF_Pixel c = params[m.param]->u.cd.value;
        U.c[m.value] = { c.red / 255.0f, c.green / 255.0f, c.blue / 255.0f };
    }
    U.seed = (int)params[PK_SEED]->u.fs_d.value;
    U.time = in_data->time_scale
        ? (float)((double)in_data->current_time / (double)in_data->time_scale) : 0.0f;
    U.fps = (in_data->time_step > 0 && in_data->time_scale)
        ? (float)((double)in_data->time_scale / (double)in_data->time_step) : 24.0f;
    // Sizes are drawn relative to a 540-line frame, so the same settings give
    // the same drawing at any comp size and at any preview resolution (the
    // buffer height already carries the downsample factor).
    U.ds = (float)src.h / 540.0f;

    renderPencilSketch(U, src, dst);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(
    PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
    PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    PF_Err err = PF_Err_NONE;
    ZTFX_LICENSE_GATE();
    try {
        switch (cmd) {
            case PF_Cmd_ABOUT:        err = About(in_data, out_data, params, output); break;
            case PF_Cmd_GLOBAL_SETUP: err = GlobalSetup(in_data, out_data, params, output); break;
            case PF_Cmd_PARAMS_SETUP: err = ParamsSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
