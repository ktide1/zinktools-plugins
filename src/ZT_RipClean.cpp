/*
 * ZT Rip Clean -- one-stop repair for low-quality anime rips.
 *
 * Put it on a YouTube re-upload, an old DVD rip or a crushed H.264 clip. In
 * one effect it removes 8x8 / 16x16 block edges, colour banding, mosquito
 * noise around lines, sharpening halos, and chroma bleed (red/blue smeared
 * past the line art, or the whole colour layer sitting off the lines), then
 * re-crisps soft line art. Order: chroma fix -> deblock -> dering -> dehalo
 * -> deband -> line restore -> grain.
 *
 * Pick a Preset, or set Preset to Custom and use each topic's Amount.
 * All amounts 0 is an exact passthrough. Pixel sizes follow the preview
 * resolution, so half-res preview looks like the full-res render.
 *
 * Renderer: ZTFX_RipClean.h, shared with tests/ripclean_preview.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_RipClean.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 1

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    RC_INPUT = 0,
    RC_PRESET,          // 1
    RC_T_DEBLOCK,       // 2
    RC_DB_AMOUNT,       // 3
    RC_DB_SIZE,         // 4
    RC_DB_STRENGTH,     // 5
    RC_END_DEBLOCK,     // 6
    RC_T_DEBAND,        // 7
    RC_BD_AMOUNT,       // 8
    RC_BD_RANGE,        // 9
    RC_BD_THRESH,       // 10
    RC_BD_DITHER,       // 11
    RC_END_DEBAND,      // 12
    RC_T_DERING,        // 13
    RC_DR_AMOUNT,       // 14
    RC_DR_RADIUS,       // 15
    RC_END_DERING,      // 16
    RC_T_DEHALO,        // 17
    RC_DH_AMOUNT,       // 18
    RC_DH_WIDTH,        // 19
    RC_END_DEHALO,      // 20
    RC_T_CHROMA,        // 21
    RC_CH_AMOUNT,       // 22
    RC_CH_AUTO,         // 23
    RC_CH_SHIFTX,       // 24
    RC_CH_SHIFTY,       // 25
    RC_END_CHROMA,      // 26
    RC_T_LINE,          // 27
    RC_LN_AMOUNT,       // 28
    RC_LN_THICK,        // 29
    RC_END_LINE,        // 30
    RC_T_GRAIN,         // 31
    RC_GR_AMOUNT,       // 32
    RC_GR_SIZE,         // 33
    RC_END_GRAIN,       // 34
    RC_VIEW,            // 35
    RC_SPLIT,           // 36
    RC_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Rip Clean v%d.%d\rRepairs low-quality anime rips: deblock, deband, dering, "
               "dehalo, chroma bleed fix and line restore in one pass.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;                // must match Glo
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;  // no statics, no AEGP
    return PF_Err_NONE;
}

#define RC_PCT(NAME, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, 0, 100, 0, 100, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", 5, 1, "Custom|Light Web Rip|Heavy Compression|Old DVD|Upscaled Blurry", RC_PRESET);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Deblock", 0, RC_T_DEBLOCK);
    RC_PCT("Deblock Amount", 60, RC_DB_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Block Size", 3, 1, "Auto|8|16", RC_DB_SIZE);
    RC_PCT("Deblock Strength", 50, RC_DB_STRENGTH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(RC_END_DEBLOCK);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Deband", 0, RC_T_DEBAND);
    RC_PCT("Deband Amount", 50, RC_BD_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Range", 2, 64, 4, 40, 16, PF_Precision_INTEGER, 0, 0, RC_BD_RANGE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Threshold", 0.5, 20, 1, 12, 6, PF_Precision_TENTHS, 0, 0, RC_BD_THRESH);
    RC_PCT("Dither", 50, RC_BD_DITHER);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(RC_END_DEBAND);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Dering", 0, RC_T_DERING);
    RC_PCT("Dering Amount", 60, RC_DR_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Radius", 1, 16, 1, 10, 4, PF_Precision_INTEGER, 0, 0, RC_DR_RADIUS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(RC_END_DERING);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Dehalo", 0, RC_T_DEHALO);
    RC_PCT("Dehalo Amount", 60, RC_DH_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Halo Width", 1, 8, 1, 5, 2, PF_Precision_INTEGER, 0, 0, RC_DH_WIDTH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(RC_END_DEHALO);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Chroma Fix", 0, RC_T_CHROMA);
    RC_PCT("Chroma Amount", 60, RC_CH_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Auto Chroma Shift", 1, 0, RC_CH_AUTO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Chroma Shift X", -8, 8, -4, 4, 0, PF_Precision_TENTHS, 0, 0, RC_CH_SHIFTX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Chroma Shift Y", -8, 8, -4, 4, 0, PF_Precision_TENTHS, 0, 0, RC_CH_SHIFTY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(RC_END_CHROMA);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Line Restore", 0, RC_T_LINE);
    RC_PCT("Line Amount", 10, RC_LN_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Thickness", -100, 100, -100, 100, 0, PF_Precision_INTEGER, 0, 0, RC_LN_THICK);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(RC_END_LINE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Grain", 0, RC_T_GRAIN);
    RC_PCT("Grain Amount", 0, RC_GR_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Grain Size", 0.5, 4, 0.5, 3, 1, PF_Precision_TENTHS, 0, 0, RC_GR_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(RC_END_GRAIN);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("View", 3, 1, "Result|Split Before/After|Fixes x8 (difference)", RC_VIEW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Split Position", 0, 100, 0, 100, 50, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, RC_SPLIT);

    out_data->num_params = RC_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[RC_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base || !src.base) return PF_Err_NONE;

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    ripclean::Params P;
    P.deblock = f(RC_DB_AMOUNT) / 100.0f;
    P.deband  = f(RC_BD_AMOUNT) / 100.0f;
    P.dering  = f(RC_DR_AMOUNT) / 100.0f;
    P.dehalo  = f(RC_DH_AMOUNT) / 100.0f;
    P.chroma  = f(RC_CH_AMOUNT) / 100.0f;
    P.line    = f(RC_LN_AMOUNT) / 100.0f;
    P.grain   = f(RC_GR_AMOUNT) / 100.0f;
    ripclean::applyPreset(P, params[RC_PRESET]->u.pd.value);   // Custom (1) leaves the sliders

    const int bsz = params[RC_DB_SIZE]->u.pd.value;
    P.blockSize = bsz == 2 ? 8 : (bsz == 3 ? 16 : 0);
    P.deblockStrength = f(RC_DB_STRENGTH) / 100.0f;
    P.debandRange = f(RC_BD_RANGE);
    P.debandThresh = f(RC_BD_THRESH);
    P.dither = f(RC_BD_DITHER) / 100.0f;
    P.deringRadius = f(RC_DR_RADIUS);
    P.haloWidth = f(RC_DH_WIDTH);
    P.chromaAuto = params[RC_CH_AUTO]->u.bd.value != 0;
    P.shiftX = f(RC_CH_SHIFTX);
    P.shiftY = f(RC_CH_SHIFTY);
    P.thickness = f(RC_LN_THICK) / 100.0f;
    P.grainSize = f(RC_GR_SIZE);
    P.view = params[RC_VIEW]->u.pd.value - 1;
    P.split = f(RC_SPLIT) / 100.0f;
    P.ds = dsx(in_data);
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    P.frame = (uint32_t)(in_data->current_time / step);

    if (ripclean::isIdentity(P)) return PF_COPY(&params[RC_INPUT]->u.ld, output, NULL, NULL);
    ripclean::render(src, dst, P);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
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
