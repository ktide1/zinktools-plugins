/*
 * ZT Manga Panel Swap - a pose-to-pose transition printed as a black-and-white
 * manga page.
 *
 * Apply it to pose A and pick pose B in the Pose B layer control (with none,
 * B is pose A mirrored). The frame is printed in manga style (ink lines of
 * varying weight, solid blacks, screentone dots, paper white, optional colour
 * accent on one hue), cracks into 3-7 panels with white gutters and black
 * borders, the panels slam in one after another with close-up / mid / full
 * crops of pose A, then of pose B, with focus lines, action lines or sparkle
 * tone and an SFX burst behind, then recompose into one full frame of pose B
 * and the print fades back to colour (or stays, with Stay Manga). Shot on 1s,
 * 2s or 3s at 24 fps whatever the comp rate.
 *
 * Everything visual lives in ZTFX_MangaPanelSwap.h (shared with
 * tests/mangapanelswap_preview.cpp). This file only reads parameters.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Cutout.h"        // CutLayerScope: a layer param must be checked out
#include "ZTFX_MangaPanelSwap.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztmanga;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// The browser live preview has no Pose B and no timeline: it loops A-B-A there.
#ifdef __EMSCRIPTEN__
#define ZTMP_DEFAULT_PLAY MPS_PLAY_LOOP
#else
#define ZTMP_DEFAULT_PLAY MPS_PLAY_AUTO
#endif

// Param indices. INPUT is 0. Order = order in the UI. Append only.
enum {
    MPP_INPUT = 0,
    MPP_PRESET,
    MPP_POSE_B,
    MPP_PLAY,
    MPP_PROGRESS,
    MPP_START,
    MPP_DURATION,
    MPP_HELD_ON,
    MPP_HOLD,
    MPP_STAY_MANGA,
    MPP_COLOUR_RETURN,

    MPP_T_PANELS,
    MPP_COUNT, MPP_LAYOUT, MPP_GUTTER, MPP_BORDER, MPP_OVERSHOOT, MPP_STAGGER, MPP_IMPACT, MPP_SHAKE, MPP_SEED,
    MPP_T_PANELS_END,

    MPP_T_INK,
    MPP_LINE_THR, MPP_LINE_WEIGHT, MPP_OUTLINE, MPP_BLACKS,
    MPP_T_INK_END,

    MPP_T_TONE,
    MPP_TONE_STYLE, MPP_DOT_SIZE, MPP_SCREEN_ANGLE, MPP_TONE_CONTRAST,
    MPP_T_TONE_END,

    MPP_T_LINES,
    MPP_LINES, MPP_LINES_AMOUNT, MPP_LINES_DENSITY, MPP_BURST,
    MPP_T_LINES_END,

    MPP_T_COLOUR,
    MPP_ACCENT_ON, MPP_ACCENT_HUE, MPP_ACCENT_RANGE,
    MPP_T_COLOUR_END,

    MPP_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Manga Panel Swap v%d.%d\rPose A to pose B as a manga page: ink, screentone, panels "
               "that slam in with close-ups, speed lines and SFX bursts, then back to colour.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: the transition plays with nothing keyframed.  (= 4)
    // No I_EXPAND_BUFFER: the page is the layer's own frame.
    // No PIX_INDEPENDENT: panels sample anywhere in both drawings.
    // No WIDE_TIME_INPUT: pose B is read at the current time only.
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }

// Every control, in full-resolution units (the header applies the downsample).
static void readParams(PF_ParamDef* params[], MangaParams& P) {
    P.preset         = params[MPP_PRESET]->u.pd.value;
    P.play           = params[MPP_PLAY]->u.pd.value;
    P.progress       = slider(params, MPP_PROGRESS) / 100.0f;
    P.durationFrames = slider(params, MPP_DURATION);
    P.heldOn         = params[MPP_HELD_ON]->u.pd.value;
    P.holdFrames     = slider(params, MPP_HOLD);
    P.stayManga      = params[MPP_STAY_MANGA]->u.bd.value != 0;
    P.colourReturn   = slider(params, MPP_COLOUR_RETURN) / 100.0f;

    P.panelCount = params[MPP_COUNT]->u.pd.value;
    P.layout     = params[MPP_LAYOUT]->u.pd.value;
    P.gutter     = slider(params, MPP_GUTTER);
    P.border     = slider(params, MPP_BORDER);
    P.overshoot  = slider(params, MPP_OVERSHOOT) / 100.0f;
    P.stagger    = slider(params, MPP_STAGGER) / 100.0f;
    P.impact     = params[MPP_IMPACT]->u.pd.value;
    P.shake      = slider(params, MPP_SHAKE) / 100.0f;
    P.seed       = (int)(slider(params, MPP_SEED) + 0.5f);

    P.lineThreshold = slider(params, MPP_LINE_THR) / 100.0f;
    P.lineWeight    = slider(params, MPP_LINE_WEIGHT);
    P.outlineWeight = slider(params, MPP_OUTLINE);
    P.blacks        = slider(params, MPP_BLACKS) / 100.0f;

    P.toneStyle    = params[MPP_TONE_STYLE]->u.pd.value;
    P.dotSize      = slider(params, MPP_DOT_SIZE);
    P.screenAngle  = (float)FIX_2_FLOAT(params[MPP_SCREEN_ANGLE]->u.ad.value);
    P.toneContrast = slider(params, MPP_TONE_CONTRAST) / 100.0f;

    P.lines        = params[MPP_LINES]->u.pd.value;
    P.linesAmount  = slider(params, MPP_LINES_AMOUNT) / 100.0f;
    P.linesDensity = slider(params, MPP_LINES_DENSITY) / 100.0f;
    P.burst        = params[MPP_BURST]->u.pd.value;

    P.accentOn    = params[MPP_ACCENT_ON]->u.bd.value != 0;
    P.accentHue   = (float)FIX_2_FLOAT(params[MPP_ACCENT_HUE]->u.ad.value);
    P.accentRange = slider(params, MPP_ACCENT_RANGE);
}

#define ZMP_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const MangaParams D;      // the header's defaults are the plugin's defaults

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", MPS_PRESET_COUNT, D.preset,
                 "Shonen Slam|Shojo Soft|Vertical Strips|Action Burst|Grid Reveal|Ink Only", MPP_PRESET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Pose B", PF_LayerDefault_NONE, MPP_POSE_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play", 3, ZTMP_DEFAULT_PLAY, "Auto|Progress %|Loop A-B-A", MPP_PLAY);
    ZMP_SLIDER("Progress %", 0, 100, 0, 100, D.progress * 100, PF_Precision_TENTHS, MPP_PROGRESS);
    ZMP_SLIDER("Start (s)", -600, 3600, 0, 30, 0.5, PF_Precision_HUNDREDTHS, MPP_START);
    ZMP_SLIDER("Duration (frames @24)", 8, 600, 24, 160, D.durationFrames, PF_Precision_INTEGER, MPP_DURATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Held On", 3, D.heldOn, "1s|2s|3s", MPP_HELD_ON);
    ZMP_SLIDER("Hold Each Pose (frames @24, Loop)", 0, 600, 0, 96, D.holdFrames, PF_Precision_INTEGER, MPP_HOLD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Stay Manga", D.stayManga ? 1 : 0, 0, MPP_STAY_MANGA);
    ZMP_SLIDER("Colour Return %", 0, 100, 0, 100, D.colourReturn * 100, PF_Precision_TENTHS, MPP_COLOUR_RETURN);

    // ---------------------------------------------------------------- panels
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Panels", PF_ParamFlag_START_COLLAPSED, MPP_T_PANELS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Panel Count", 6, D.panelCount, "From Preset|3|4|5|6|7", MPP_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Layout", 5, D.layout, "From Preset|Vertical Strips|Diagonal Slash|Grid|Action Burst", MPP_LAYOUT);
    ZMP_SLIDER("Gutter Width (px)", 0, 200, 0, 60, D.gutter, PF_Precision_TENTHS, MPP_GUTTER);
    ZMP_SLIDER("Border Weight (px)", 0, 60, 0, 20, D.border, PF_Precision_TENTHS, MPP_BORDER);
    ZMP_SLIDER("Slam Overshoot %", 0, 400, 0, 300, D.overshoot * 100, PF_Precision_TENTHS, MPP_OVERSHOOT);
    ZMP_SLIDER("Panel Stagger %", 0, 100, 0, 100, D.stagger * 100, PF_Precision_TENTHS, MPP_STAGGER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Impact Frame", 3, D.impact, "From Preset|On|Off", MPP_IMPACT);
    ZMP_SLIDER("Page Shake %", 0, 400, 0, 300, D.shake * 100, PF_Precision_TENTHS, MPP_SHAKE);
    ZMP_SLIDER("Seed", 0, 9999, 0, 100, D.seed, PF_Precision_INTEGER, MPP_SEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MPP_T_PANELS_END);

    // ------------------------------------------------------------------- ink
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Ink", PF_ParamFlag_START_COLLAPSED, MPP_T_INK);
    ZMP_SLIDER("Line Threshold", 0, 100, 0, 100, D.lineThreshold * 100, PF_Precision_TENTHS, MPP_LINE_THR);
    ZMP_SLIDER("Line Weight (px)", 0, 20, 0, 6, D.lineWeight, PF_Precision_HUNDREDTHS, MPP_LINE_WEIGHT);
    ZMP_SLIDER("Outline Weight (px)", 0, 40, 0, 12, D.outlineWeight, PF_Precision_HUNDREDTHS, MPP_OUTLINE);
    ZMP_SLIDER("Solid Blacks", 0, 100, 0, 100, D.blacks * 100, PF_Precision_TENTHS, MPP_BLACKS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MPP_T_INK_END);

    // ------------------------------------------------------------ screentone
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Screentone", PF_ParamFlag_START_COLLAPSED, MPP_T_TONE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Tone Style", 5, D.toneStyle, "From Preset|Flat Tones|Gradient Tones|Pen Hatching|Lines Only", MPP_TONE_STYLE);
    ZMP_SLIDER("Dot Size (px)", 2, 60, 3, 20, D.dotSize, PF_Precision_TENTHS, MPP_DOT_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Screen Angle", (A_long)D.screenAngle, MPP_SCREEN_ANGLE);
    ZMP_SLIDER("Tone Contrast", 0, 100, 0, 100, D.toneContrast * 100, PF_Precision_TENTHS, MPP_TONE_CONTRAST);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MPP_T_TONE_END);

    // ----------------------------------------------------------- speed lines
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Speed Lines", PF_ParamFlag_START_COLLAPSED, MPP_T_LINES);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Speed Lines", 5, D.lines, "From Preset|Focus Lines|Action Lines|Shojo Sparkle|None", MPP_LINES);
    ZMP_SLIDER("Amount %", 0, 200, 0, 200, D.linesAmount * 100, PF_Precision_TENTHS, MPP_LINES_AMOUNT);
    ZMP_SLIDER("Density %", 25, 300, 25, 300, D.linesDensity * 100, PF_Precision_TENTHS, MPP_LINES_DENSITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("SFX Burst", 3, D.burst, "From Preset|On|Off", MPP_BURST);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MPP_T_LINES_END);

    // ---------------------------------------------------------------- colour
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Colour Accent", PF_ParamFlag_START_COLLAPSED, MPP_T_COLOUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Keep Accent Colour", D.accentOn ? 1 : 0, 0, MPP_ACCENT_ON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Accent Hue", (A_long)D.accentHue, MPP_ACCENT_HUE);
    ZMP_SLIDER("Accent Range (deg)", 1, 180, 1, 90, D.accentRange, PF_Precision_TENTHS, MPP_ACCENT_RANGE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MPP_T_COLOUR_END);

    out_data->num_params = MPP_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[MPP_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (src.w <= 0 || src.h <= 0 || !src.base) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);
        return PF_Err_NONE;
    }

    MangaParams P;
    readParams(params, P);

    // Pose B at the current time: the direct pointer when AE filled it in,
    // otherwise PF_CHECKOUT_PARAM; the scope checks it back in on every path.
    CutLayerScope poseB(in_data, params, MPP_POSE_B);
    Img imgB;
    const Img* bPtr = nullptr;
    if (poseB.valid() && poseB.ld()->width > 0 && poseB.ld()->height > 0) {
        imgB.init(poseB.ld());
        bPtr = &imgB;
    }

    // time since Start, in frames at 24 fps: the same drawings at any comp rate
    const double tSec = in_data->time_scale
        ? (double)in_data->current_time / (double)in_data->time_scale : 0.0;
    const double frame24 = (tSec - (double)slider(params, MPP_START)) * (double)MPS_ANIM_FPS;

    mangaRender(src, bPtr, dst, in_data->output_origin_x, in_data->output_origin_y,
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
