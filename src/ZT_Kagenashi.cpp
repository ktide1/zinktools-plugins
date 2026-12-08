/*
 * ZT Kagenashi - take the shading off cel-painted artwork.
 *
 * Kagenashi ("no shadow") is the anime look where every paint area of a
 * character is ONE flat colour: the normal colour of the colour design, with no
 * shade tone and no highlight, so shape, line and movement carry the drawing.
 * It is used for whole films, for digital-world sequences (flat figures with
 * coloured outlines) and for selected action cuts. Zenkage ("all shadow") is
 * the sibling look: the whole figure in its shade colour, optionally with a rim
 * of light.
 *
 * This effect goes on artwork that is ALREADY shaded: a cut-out character layer
 * or a full frame. It finds the frame's flat tones, works out which tones are
 * the base, the shade and the highlight of the same material, and paints the
 * base colour everywhere. Ink lines, eyes and small details are kept; painted,
 * unlined backgrounds are left alone. Each frame is solved on its own from the
 * frame alone: no state, no random numbers, scrub-safe.
 *
 * All the picture maths is in ZTFX_Kagenashi.h (the offline preview calls the
 * same function). This file only reads the controls.
 */

#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "ZTFX_Kagenashi.h"

using namespace ztfx;
using namespace ztkage;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    KN_INPUT = 0,
    KN_STYLE,
    KN_AMOUNT,
    KN_STRENGTH,
    KN_KEEP_HI,
    KN_LINE_COLOUR,
    KN_LINE_WEIGHT,
    KN_FLAT_SAT,
    KN_FLAT_BRIGHT,

    KN_T_LINES,
    KN_LINE_DETECT,
    KN_LINE_WIDTH,
    KN_T_LINES_END,

    KN_T_SHAPES,
    KN_SOFT,
    KN_BIG_GRADIENT,
    KN_BACKGROUND,
    KN_MIN_SHAPE,
    KN_ENCLOSED,
    KN_PALETTE,
    KN_T_SHAPES_END,

    KN_T_ZEN,
    KN_SHADOW_COLOUR,
    KN_SHADOW_DEPTH,
    KN_RIM_COLOUR,
    KN_RIM_WIDTH,
    KN_RIM_ANGLE,
    KN_RIM_BRIGHT,
    KN_T_ZEN_END,

    KN_T_OUT,
    KN_APPLY_TO,
    KN_SHOW,
    KN_T_OUT_END,

    KN_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Kagenashi v%d.%d\rTakes the shading off cel-painted artwork: every paint area "
               "becomes one flat colour, lines and eyes are kept, painted backgrounds are left "
               "alone. Styles: flat, flat with coloured lines, no lines, all-shadow (zenkage) and "
               "all-shadow with a rim of light.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // Reads the whole frame for every pixel (not PIX_INDEPENDENT), nothing
    // depends on time, output is the size of the input.            (= 0)
    out_data->out_flags  = 0;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

#define KN_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 5, KG_KAGENASHI,
                 "Kagenashi|Kagenashi + Colour Lines|No Lines|Zenkage (all shadow)|Zenkage + Rim Light",
                 KN_STYLE);
    KN_SLIDER("Amount", 0, 100, 0, 100, 100, PF_Precision_INTEGER, KN_AMOUNT);
    KN_SLIDER("Flatten Strength", 0, 100, 0, 100, 50, PF_Precision_INTEGER, KN_STRENGTH);
    KN_SLIDER("Keep Highlights", 0, 100, 0, 100, 50, PF_Precision_INTEGER, KN_KEEP_HI);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Line Colour", 226, 62, 40, KN_LINE_COLOUR);
    KN_SLIDER("Line Weight", -100, 100, -100, 100, 0, PF_Precision_INTEGER, KN_LINE_WEIGHT);
    KN_SLIDER("Flat Saturation", -100, 100, -100, 100, 0, PF_Precision_INTEGER, KN_FLAT_SAT);
    KN_SLIDER("Flat Brightness", -100, 100, -100, 100, 0, PF_Precision_INTEGER, KN_FLAT_BRIGHT);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Lines", PF_ParamFlag_START_COLLAPSED, KN_T_LINES);
    KN_SLIDER("Line Sensitivity", 0, 100, 0, 100, 50, PF_Precision_INTEGER, KN_LINE_DETECT);
    KN_SLIDER("Widest Line", 2, 24, 2, 16, 6, PF_Precision_INTEGER, KN_LINE_WIDTH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(KN_T_LINES_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Shapes", PF_ParamFlag_START_COLLAPSED, KN_T_SHAPES);
    KN_SLIDER("Soft Shading", 0, 100, 0, 100, 100, PF_Precision_INTEGER, KN_SOFT);
    KN_SLIDER("Largest Gradient %", 1, 100, 1, 100, 10, PF_Precision_INTEGER, KN_BIG_GRADIENT);
    KN_SLIDER("Flatten Background", 0, 100, 0, 100, 0, PF_Precision_INTEGER, KN_BACKGROUND);
    KN_SLIDER("Smallest Shape", 4, 2000, 4, 400, 24, PF_Precision_INTEGER, KN_MIN_SHAPE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Match Enclosed Shadows", 1, 0, KN_ENCLOSED);
    KN_SLIDER("Colour Limit (Off at 0)", 0, 64, 0, 32, 0, PF_Precision_INTEGER, KN_PALETTE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(KN_T_SHAPES_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Zenkage", PF_ParamFlag_START_COLLAPSED, KN_T_ZEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Shadow Colour", 138, 146, 196, KN_SHADOW_COLOUR);
    KN_SLIDER("Shadow Depth", 0, 100, 0, 100, 100, PF_Precision_INTEGER, KN_SHADOW_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Rim Colour", 255, 244, 220, KN_RIM_COLOUR);
    KN_SLIDER("Rim Width", 0, 200, 0, 40, 6, PF_Precision_TENTHS, KN_RIM_WIDTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light From", 45, KN_RIM_ANGLE);
    KN_SLIDER("Rim Brightness", 0, 100, 0, 100, 60, PF_Precision_INTEGER, KN_RIM_BRIGHT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(KN_T_ZEN_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Output", PF_ParamFlag_START_COLLAPSED, KN_T_OUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Apply To", 2, KG_APPLY_FRAME, "Whole Frame|Inside Alpha", KN_APPLY_TO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Show", 3, KG_SHOW_RESULT, "Result|Line Map|Shape Map", KN_SHOW);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(KN_T_OUT_END);

    out_data->num_params = KN_NUM_PARAMS;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[KN_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (src.w <= 0 || src.h <= 0 || !src.base) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);
        return PF_Err_NONE;
    }

    const float ds = std::max(0.05f, dsx(in_data));

    KageParams P;
    P.style      = params[KN_STYLE]->u.pd.value;
    P.amount     = slider(params, KN_AMOUNT) * 0.01f;
    P.strength   = slider(params, KN_STRENGTH) * 0.02f;          // 50 = the tuned tolerance
    P.keepHi     = slider(params, KN_KEEP_HI) * 0.01f;
    const PF_Pixel lc = params[KN_LINE_COLOUR]->u.cd.value;
    P.lineRGB[0] = lc.red; P.lineRGB[1] = lc.green; P.lineRGB[2] = lc.blue;
    P.lineWeight = slider(params, KN_LINE_WEIGHT) * 0.01f;
    P.flatSat    = slider(params, KN_FLAT_SAT) * 0.01f;
    P.flatBright = slider(params, KN_FLAT_BRIGHT) * 0.01f;

    // Sensitivity 50 = ink is 30% darker than its surroundings; 100 = 10%, 0 = 60%
    const float sens = slider(params, KN_LINE_DETECT) * 0.01f;
    P.lineDepth  = sens <= 0.5f ? lerpf(0.60f, 0.30f, sens * 2.0f) : lerpf(0.30f, 0.10f, sens * 2.0f - 1.0f);
    P.lineRadius = std::max(1, (int)(slider(params, KN_LINE_WIDTH) * ds * 0.5f + 0.5f));

    P.soft        = slider(params, KN_SOFT) * 0.01f;
    P.maxAreaFrac = slider(params, KN_BIG_GRADIENT) * 0.01f;
    P.background  = slider(params, KN_BACKGROUND) * 0.01f;
    P.minArea     = std::max(4, (int)(slider(params, KN_MIN_SHAPE) * ds * ds + 0.5f));
    P.enclosed    = params[KN_ENCLOSED]->u.bd.value != 0;
    P.palette     = (int)(slider(params, KN_PALETTE) + 0.5f);

    const PF_Pixel sc = params[KN_SHADOW_COLOUR]->u.cd.value;
    P.shadowRGB[0] = sc.red; P.shadowRGB[1] = sc.green; P.shadowRGB[2] = sc.blue;
    P.shadowDepth  = slider(params, KN_SHADOW_DEPTH) * 0.01f;
    const PF_Pixel rc = params[KN_RIM_COLOUR]->u.cd.value;
    P.rimRGB[0] = rc.red; P.rimRGB[1] = rc.green; P.rimRGB[2] = rc.blue;
    P.rimWidth  = slider(params, KN_RIM_WIDTH) * ds;
    P.rimAngle  = (float)FIX_2_FLOAT(params[KN_RIM_ANGLE]->u.ad.value) * kPI / 180.0f;
    P.rimBright = slider(params, KN_RIM_BRIGHT) * 0.01f;

    P.applyTo = params[KN_APPLY_TO]->u.pd.value;
    P.show    = params[KN_SHOW]->u.pd.value;
    P.scale   = ds;

    kageRender(src, dst, P);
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
