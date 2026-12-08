/*
 * ZT Paper Flip - a pose-to-pose transition in a papercraft / stop-motion
 * cut-out style.
 *
 * Apply it to pose A and pick pose B in the Pose B layer control (with none,
 * B is pose A mirrored). Each pose becomes a paper cut-out: a thin, slightly
 * torn white border, paper grain, a soft cast shadow. The transition turns the
 * card over (Flip), turns it away like a page (Book Page), folds it in half and
 * swaps it (Fold), folds it like a fan (Accordion) or lays it down while B
 * springs up out of the page (Pop-Up). It is shot on 2s or 3s with a little
 * hand-moved jitter per photograph, eased, with overshoot and settle.
 *
 * Everything visual lives in ZTFX_PaperFlip.h (shared with
 * tests/paperflip_preview.cpp). This file only reads parameters.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Cutout.h"        // CutLayerScope: a layer param must be checked out
#include "ZTFX_PaperFlip.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztpaper;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// The browser live preview has no Pose B and no timeline: it loops A-B-A there.
#ifdef __EMSCRIPTEN__
#define ZTPF_DEFAULT_PLAY PFL_PLAY_LOOP
#else
#define ZTPF_DEFAULT_PLAY PFL_PLAY_AUTO
#endif

// Param indices. INPUT is 0. Order = order in the UI. Append only.
enum {
    PFP_INPUT = 0,
    PFP_PRESET,
    PFP_POSE_B,
    PFP_STYLE,
    PFP_HINGE,
    PFP_PLAY,
    PFP_PROGRESS,
    PFP_START,
    PFP_DURATION,
    PFP_HELD_ON,
    PFP_HOLD,

    PFP_T_MOTION,
    PFP_STRIPS, PFP_PERSP, PFP_EASE, PFP_OVERSHOOT, PFP_WOBBLE, PFP_SEED,
    PFP_T_MOTION_END,

    PFP_T_PAPER,
    PFP_BORDER, PFP_ROUGH, PFP_BORDER_COL, PFP_GRAIN, PFP_BACK_COL,
    PFP_T_PAPER_END,

    PFP_T_SHADOW,
    PFP_SH_DIST, PFP_SH_ANGLE, PFP_SH_SOFT, PFP_SH_OPACITY,
    PFP_T_SHADOW_END,

    PFP_T_OUTPUT,
    PFP_EXPAND,
    PFP_T_OUTPUT_END,

    PFP_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Paper Flip v%d.%d\rPose A to pose B as a papercraft cut-out: card flip, book page, "
               "fold, accordion or pop-up, shot on 2s like hand-moved stop-motion.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: the transition plays with nothing keyframed.
    // I_EXPAND_BUFFER: the shadow, the turning card and the turned page leave the layer.  (= 516)
    // No WIDE_TIME_INPUT: pose B is read at the current time only.
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_I_EXPAND_BUFFER;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }

// Every control, in full-resolution units (the header applies the downsample).
static void readParams(PF_ParamDef* params[], PaperParams& P) {
    P.preset         = params[PFP_PRESET]->u.pd.value;
    P.style          = params[PFP_STYLE]->u.pd.value;
    P.hinge          = params[PFP_HINGE]->u.pd.value;
    P.play           = params[PFP_PLAY]->u.pd.value;
    P.progress       = slider(params, PFP_PROGRESS) / 100.0f;
    P.durationFrames = slider(params, PFP_DURATION);
    P.heldOn         = params[PFP_HELD_ON]->u.pd.value;
    P.holdFrames     = slider(params, PFP_HOLD);

    P.strips      = params[PFP_STRIPS]->u.pd.value;
    P.perspective = slider(params, PFP_PERSP) / 100.0f;
    P.ease        = slider(params, PFP_EASE) / 100.0f;
    P.overshoot   = slider(params, PFP_OVERSHOOT) / 100.0f;
    P.wobble      = slider(params, PFP_WOBBLE) / 100.0f;
    P.seed        = (int)(slider(params, PFP_SEED) + 0.5f);

    P.borderWidth = slider(params, PFP_BORDER);
    P.roughness   = slider(params, PFP_ROUGH) / 100.0f;
    const PF_Pixel bc = params[PFP_BORDER_COL]->u.cd.value;
    P.borderR = bc.red; P.borderG = bc.green; P.borderB = bc.blue;
    P.grain       = slider(params, PFP_GRAIN) / 100.0f;
    const PF_Pixel kc = params[PFP_BACK_COL]->u.cd.value;
    P.backR = kc.red; P.backG = kc.green; P.backB = kc.blue;

    P.shadowDist    = slider(params, PFP_SH_DIST);
    P.shadowAngle   = (float)FIX_2_FLOAT(params[PFP_SH_ANGLE]->u.ad.value);
    P.shadowSoft    = slider(params, PFP_SH_SOFT);
    P.shadowOpacity = slider(params, PFP_SH_OPACITY) / 100.0f;

    P.expand = slider(params, PFP_EXPAND);
}

// The output margin is derived from what the settings can reach, plus Expand Output.
static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef* output) {
    PaperParams P;
    readParams(params, P);
    const float sx = dsx(in_data), sy = dsy(in_data);
    const int w = params[PFP_INPUT]->u.ld.width, h = params[PFP_INPUT]->u.ld.height;
    const float m = paperMargin(P, (int)((float)w / (sx > 0 ? sx : 1.0f)), (int)((float)h / (sy > 0 ? sy : 1.0f)));
    const int mX = (int)(m * sx + 0.5f), mY = (int)(m * sy + 0.5f);
    out_data->width  = w + 2 * mX;
    out_data->height = h + 2 * mY;
    out_data->origin.h = (A_short)mX;
    out_data->origin.v = (A_short)mY;
    return PF_Err_NONE;
}

#define ZPF_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const PaperParams D;      // the header's defaults are the plugin's defaults

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", PFL_PRESET_COUNT, D.preset,
                 "Card Flip|Book Page|Fold Swap|Accordion|Pop-Up Book|Shaky Stop-Motion", PFP_PRESET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Pose B", PF_LayerDefault_NONE, PFP_POSE_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 6, D.style, "From Preset|Flip|Book Page|Fold|Accordion|Pop-Up", PFP_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hinge", 6, D.hinge, "From Preset|Left|Right|Top|Bottom|Centre Spin", PFP_HINGE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play", 3, ZTPF_DEFAULT_PLAY, "Auto|Progress %|Loop A-B-A", PFP_PLAY);
    ZPF_SLIDER("Progress %", 0, 100, 0, 100, D.progress * 100, PF_Precision_TENTHS, PFP_PROGRESS);
    ZPF_SLIDER("Start (s)", -600, 3600, 0, 30, 0.5, PF_Precision_HUNDREDTHS, PFP_START);
    ZPF_SLIDER("Duration (frames @24)", 2, 600, 4, 96, D.durationFrames, PF_Precision_INTEGER, PFP_DURATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Held On", 3, D.heldOn, "1s|2s|3s", PFP_HELD_ON);
    ZPF_SLIDER("Hold Each Pose (frames @24, Loop)", 0, 600, 0, 96, D.holdFrames, PF_Precision_INTEGER, PFP_HOLD);

    // ---------------------------------------------------------------- motion
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Fold and Motion", PF_ParamFlag_START_COLLAPSED, PFP_T_MOTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Accordion Strips", 4, D.strips, "From Preset|2|3|4", PFP_STRIPS);
    ZPF_SLIDER("Perspective", 0, 100, 0, 100, D.perspective * 100, PF_Precision_TENTHS, PFP_PERSP);
    ZPF_SLIDER("Ease", 0, 100, 0, 100, D.ease * 100, PF_Precision_TENTHS, PFP_EASE);
    ZPF_SLIDER("Overshoot %", 0, 400, 0, 300, D.overshoot * 100, PF_Precision_TENTHS, PFP_OVERSHOOT);
    ZPF_SLIDER("Hand Wobble %", 0, 500, 0, 300, D.wobble * 100, PF_Precision_TENTHS, PFP_WOBBLE);
    ZPF_SLIDER("Seed", 0, 9999, 0, 100, D.seed, PF_Precision_INTEGER, PFP_SEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PFP_T_MOTION_END);

    // ----------------------------------------------------------------- paper
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Paper Cut-out", PF_ParamFlag_START_COLLAPSED, PFP_T_PAPER);
    ZPF_SLIDER("Border Width (px)", 0, 200, 0, 60, D.borderWidth, PF_Precision_TENTHS, PFP_BORDER);
    ZPF_SLIDER("Edge Roughness", 0, 100, 0, 100, D.roughness * 100, PF_Precision_TENTHS, PFP_ROUGH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Border Colour", (A_u_char)D.borderR, (A_u_char)D.borderG, (A_u_char)D.borderB, PFP_BORDER_COL);
    ZPF_SLIDER("Paper Grain", 0, 100, 0, 100, D.grain * 100, PF_Precision_TENTHS, PFP_GRAIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Back Colour", (A_u_char)D.backR, (A_u_char)D.backG, (A_u_char)D.backB, PFP_BACK_COL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PFP_T_PAPER_END);

    // ---------------------------------------------------------------- shadow
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Cast Shadow", PF_ParamFlag_START_COLLAPSED, PFP_T_SHADOW);
    ZPF_SLIDER("Shadow Distance (px)", 0, 500, 0, 80, D.shadowDist, PF_Precision_TENTHS, PFP_SH_DIST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Shadow Direction", (A_long)D.shadowAngle, PFP_SH_ANGLE);
    ZPF_SLIDER("Shadow Softness (px)", 0, 200, 0, 60, D.shadowSoft, PF_Precision_TENTHS, PFP_SH_SOFT);
    ZPF_SLIDER("Shadow Opacity", 0, 100, 0, 100, D.shadowOpacity * 100, PF_Precision_TENTHS, PFP_SH_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PFP_T_SHADOW_END);

    // ---------------------------------------------------------------- output
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Output", PF_ParamFlag_START_COLLAPSED, PFP_T_OUTPUT);
    ZPF_SLIDER("Expand Output (px)", 0, 2000, 0, 800, D.expand, PF_Precision_INTEGER, PFP_EXPAND);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PFP_T_OUTPUT_END);

    out_data->num_params = PFP_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[PFP_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (src.w <= 0 || src.h <= 0 || !src.base) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);
        return PF_Err_NONE;
    }

    PaperParams P;
    readParams(params, P);

    // Pose B at the current time: the direct pointer when AE filled it in,
    // otherwise PF_CHECKOUT_PARAM; the scope checks it back in on every path.
    CutLayerScope poseB(in_data, params, PFP_POSE_B);
    Img imgB;
    const Img* bPtr = nullptr;
    if (poseB.valid() && poseB.ld()->width > 0 && poseB.ld()->height > 0) {
        imgB.init(poseB.ld());
        bPtr = &imgB;
    }

    // time since Start, in frames at 24 fps: the same photographs at any comp rate
    const double tSec = in_data->time_scale
        ? (double)in_data->current_time / (double)in_data->time_scale : 0.0;
    const double frame24 = (tSec - (double)slider(params, PFP_START)) * (double)PFL_ANIM_FPS;

    paperRender(src, bPtr, dst, in_data->output_origin_x, in_data->output_origin_y,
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
            case PF_Cmd_FRAME_SETUP:  err = FrameSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
