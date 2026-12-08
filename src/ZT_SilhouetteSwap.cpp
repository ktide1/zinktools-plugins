/*
 * ZT Silhouette Swap - a pose-to-pose transition as a bold two-tone poster /
 * anime eyecatch graphic.
 *
 * Apply it to pose A and pick pose B in the Pose B layer control (with none,
 * B is pose A mirrored). A background colour floods in behind a hard-edged
 * wipe (circle iris, diagonal, stripes or radial burst) and A becomes a flat
 * Colour 1 silhouette with a hard offset rim band in Colour 2 on the light
 * side; the silhouette then MORPHS into B's (signed-distance interpolation, so
 * it flows instead of cross-fading) on a punchy ease with optional spin and
 * pop, over a flat sun, speed slashes and thin outline echoes; finally B fills
 * back to full colour from the rim side and the wipe reverses. Shot on 1s, 2s
 * or 3s at 24 fps whatever the comp rate. 8 and 16 bpc.
 *
 * Everything visual lives in ZTFX_SilhouetteSwap.h (shared with
 * tests/silhouetteswap_preview.cpp). This file only reads parameters.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Cutout.h"        // CutLayerScope: a layer param must be checked out
#include "ZTFX_SilhouetteSwap.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztsil;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// The browser live preview has no Pose B and no timeline: it loops A-B-A there.
#ifdef __EMSCRIPTEN__
#define ZTSS_DEFAULT_PLAY SS_PLAY_LOOP
#else
#define ZTSS_DEFAULT_PLAY SS_PLAY_AUTO
#endif

// Param indices. INPUT is 0. Order = order in the UI. Append only.
enum {
    SSP_INPUT = 0,
    SSP_PRESET,
    SSP_POSE_B,
    SSP_PLAY,
    SSP_PROGRESS,
    SSP_START,
    SSP_DURATION,
    SSP_HELD_ON,
    SSP_HOLD,

    SSP_T_COLOURS,
    SSP_CUSTOM_COLOURS, SSP_COLOUR1, SSP_COLOUR2, SSP_BACKGROUND,
    SSP_T_COLOURS_END,

    SSP_T_RIM,
    SSP_LIGHT_ANGLE, SSP_RIM_WIDTH, SSP_PATTERN, SSP_PATTERN_SIZE,
    SSP_T_RIM_END,

    SSP_T_MOVE,
    SSP_WIPE, SSP_SMOOTHNESS, SSP_SPIN, SSP_POP, SSP_FLASH, SSP_ROUGHNESS, SSP_SEED,
    SSP_T_MOVE_END,

    SSP_T_ACCENTS,
    SSP_SLASHES, SSP_SUN, SSP_SUN_SIZE, SSP_ECHOES,
    SSP_T_ACCENTS_END,

    SSP_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Silhouette Swap v%d.%d\rPose A to pose B as a two-tone poster: hard wipe, flat silhouette "
               "with a rim light, a real shape morph, sun, slashes and echoes, then back to colour.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: the transition plays with nothing keyframed.   (= 4)
    // DEEP_COLOR_AWARE: 16 bpc in, 16 bpc out.                        (= 33554432)
    // No I_EXPAND_BUFFER: the poster is the layer's own frame.
    // No PIX_INDEPENDENT: the morph samples distance fields anywhere.
    // No WIDE_TIME_INPUT: pose B is read at the current time only.
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_DEEP_COLOR_AWARE;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }
static inline void colour(PF_ParamDef* params[], int id, float out[3]) {
    const PF_Pixel c = params[id]->u.cd.value;
    out[0] = c.red; out[1] = c.green; out[2] = c.blue;
}

static void readParams(PF_ParamDef* params[], SwapParams& P) {
    P.preset         = params[SSP_PRESET]->u.pd.value;
    P.play           = params[SSP_PLAY]->u.pd.value;
    P.progress       = slider(params, SSP_PROGRESS) / 100.0f;
    P.durationFrames = slider(params, SSP_DURATION);
    P.heldOn         = params[SSP_HELD_ON]->u.pd.value;
    P.holdFrames     = slider(params, SSP_HOLD);

    P.customColours = params[SSP_CUSTOM_COLOURS]->u.bd.value != 0;
    colour(params, SSP_COLOUR1, P.c1);
    colour(params, SSP_COLOUR2, P.c2);
    colour(params, SSP_BACKGROUND, P.bg);

    P.lightAngle  = (float)FIX_2_FLOAT(params[SSP_LIGHT_ANGLE]->u.ad.value);
    P.rimWidth    = slider(params, SSP_RIM_WIDTH);
    P.pattern     = params[SSP_PATTERN]->u.pd.value;
    P.patternSize = slider(params, SSP_PATTERN_SIZE);

    P.wipe       = params[SSP_WIPE]->u.pd.value;
    P.smoothness = slider(params, SSP_SMOOTHNESS) / 100.0f;
    P.spin       = params[SSP_SPIN]->u.pd.value;
    P.pop        = slider(params, SSP_POP) / 100.0f;
    P.flash      = params[SSP_FLASH]->u.pd.value;
    P.roughness  = slider(params, SSP_ROUGHNESS) / 100.0f;
    P.seed       = (int)(slider(params, SSP_SEED) + 0.5f);

    P.slashCount = slider(params, SSP_SLASHES);
    P.sun        = params[SSP_SUN]->u.pd.value;
    P.sunSize    = slider(params, SSP_SUN_SIZE) / 100.0f;
    P.echoes     = slider(params, SSP_ECHOES);
}

#define ZSS_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const SwapParams D;      // the header's defaults are the plugin's defaults

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", SS_PRESET_COUNT, D.preset,
                 "Poster Red|Noir Rim|Sunset Duo|Neon Pop|Eyecatch Spin|Ink Stamp", SSP_PRESET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Pose B", PF_LayerDefault_NONE, SSP_POSE_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play", 3, ZTSS_DEFAULT_PLAY, "Auto|Progress %|Loop A-B-A", SSP_PLAY);
    ZSS_SLIDER("Progress %", 0, 100, 0, 100, D.progress * 100, PF_Precision_TENTHS, SSP_PROGRESS);
    ZSS_SLIDER("Start (s)", -600, 3600, 0, 30, 0.5, PF_Precision_HUNDREDTHS, SSP_START);
    ZSS_SLIDER("Duration (frames @24)", 12, 600, 24, 160, D.durationFrames, PF_Precision_INTEGER, SSP_DURATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Held On", 3, D.heldOn, "1s|2s|3s", SSP_HELD_ON);
    ZSS_SLIDER("Hold Each Pose (frames @24, Loop)", 0, 600, 0, 96, D.holdFrames, PF_Precision_INTEGER, SSP_HOLD);

    // --------------------------------------------------------------- colours
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Colours", PF_ParamFlag_START_COLLAPSED, SSP_T_COLOURS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Custom Colours (off = preset palette)", D.customColours ? 1 : 0, 0, SSP_CUSTOM_COLOURS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Colour 1 (silhouette)", (A_u_char)D.c1[0], (A_u_char)D.c1[1], (A_u_char)D.c1[2], SSP_COLOUR1);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Colour 2 (rim)", (A_u_char)D.c2[0], (A_u_char)D.c2[1], (A_u_char)D.c2[2], SSP_COLOUR2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Background", (A_u_char)D.bg[0], (A_u_char)D.bg[1], (A_u_char)D.bg[2], SSP_BACKGROUND);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SSP_T_COLOURS_END);

    // ------------------------------------------------------------ rim light
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Rim Light", PF_ParamFlag_START_COLLAPSED, SSP_T_RIM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light Angle", (A_long)D.lightAngle, SSP_LIGHT_ANGLE);
    ZSS_SLIDER("Rim Width (% of figure)", 0, 25, 0, 8, D.rimWidth, PF_Precision_HUNDREDTHS, SSP_RIM_WIDTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Pattern", 4, D.pattern, "From Preset|None|Halftone|Stripes", SSP_PATTERN);
    ZSS_SLIDER("Pattern Size (% of figure)", 0.2, 20, 0.5, 6, D.patternSize, PF_Precision_HUNDREDTHS, SSP_PATTERN_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SSP_T_RIM_END);

    // ----------------------------------------------------------- wipe/morph
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Wipe and Morph", PF_ParamFlag_START_COLLAPSED, SSP_T_MOVE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Wipe Shape", 5, D.wipe, "From Preset|Circle Iris|Diagonal|Stripes|Radial Burst", SSP_WIPE);
    ZSS_SLIDER("Morph Smoothness %", 0, 100, 0, 100, D.smoothness * 100, PF_Precision_TENTHS, SSP_SMOOTHNESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Spin", 5, D.spin, "From Preset|None|Half Turn|One Turn|Two Turns", SSP_SPIN);
    ZSS_SLIDER("Pop Amount %", 0, 500, 0, 300, D.pop * 100, PF_Precision_TENTHS, SSP_POP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Flash Frame", 3, D.flash, "From Preset|On|Off", SSP_FLASH);
    ZSS_SLIDER("Edge Roughness %", 0, 100, 0, 100, D.roughness * 100, PF_Precision_TENTHS, SSP_ROUGHNESS);
    ZSS_SLIDER("Seed", 0, 9999, 0, 100, D.seed, PF_Precision_INTEGER, SSP_SEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SSP_T_MOVE_END);

    // -------------------------------------------------------------- accents
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Accents", PF_ParamFlag_START_COLLAPSED, SSP_T_ACCENTS);
    ZSS_SLIDER("Slash Count", 0, SS_MAX_SLASH, 0, 30, D.slashCount, PF_Precision_INTEGER, SSP_SLASHES);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Sun Circle", 3, D.sun, "From Preset|On|Off", SSP_SUN);
    ZSS_SLIDER("Sun Size %", 0, 400, 0, 200, D.sunSize * 100, PF_Precision_TENTHS, SSP_SUN_SIZE);
    ZSS_SLIDER("Outline Echoes", 0, SS_MAX_ECHO, 0, SS_MAX_ECHO, D.echoes, PF_Precision_INTEGER, SSP_ECHOES);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SSP_T_ACCENTS_END);

    out_data->num_params = SSP_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    SwView src, dst;
    src.init(&params[SSP_INPUT]->u.ld);
    dst.init(output);
    if (!dst.valid()) return PF_Err_NONE;
    if (!src.valid()) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.base + (size_t)y * dst.rowbytes, 0, (size_t)dst.pixBytes() * dst.w);
        return PF_Err_NONE;
    }

    SwapParams P;
    readParams(params, P);

    // Pose B at the current time: the direct pointer when AE filled it in,
    // otherwise PF_CHECKOUT_PARAM; the scope checks it back in on every path.
    CutLayerScope poseB(in_data, params, SSP_POSE_B);
    SwView viewB;
    const SwView* bPtr = nullptr;
    if (poseB.valid() && poseB.ld()->width > 0 && poseB.ld()->height > 0) {
        viewB.init(poseB.ld());
        if (viewB.valid() && viewB.deep == src.deep) bPtr = &viewB;
    }

    // time since Start, in frames at 24 fps: the same drawings at any comp rate
    const double tSec = in_data->time_scale
        ? (double)in_data->current_time / (double)in_data->time_scale : 0.0;
    const double frame24 = (tSec - (double)slider(params, SSP_START)) * (double)SS_ANIM_FPS;

    swapRender(src, bPtr, dst, in_data->output_origin_x, in_data->output_origin_y,
               dsx(in_data), P, frame24, nullptr);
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
