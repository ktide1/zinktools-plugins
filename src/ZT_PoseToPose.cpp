/*
 * ZT Pose to Pose - two drawings of a character in, an anime-timed move out.
 *
 * Apply it to pose A and pick pose B (another drawing of the same character:
 * two manga panels, two PSD poses) in the Pose B layer control. The effect then
 * plays the whole move the way an animator would time it, not as a dissolve
 * and not as an even morph:
 *
 *   hold A -> anticipation (A pulls back, away from where it is going) ->
 *   the move, with smear frames on ones -> overshoot past B -> settle on B
 *
 * WHY it is built this way: an in-between is a drawing of BOTH poses at once,
 * so both drawings are warped (rigid moving least squares driven by matched
 * point pairs) onto the same moving in-between shape, and the change from one
 * drawing to the other is a hard cut hidden under the smear, which is what
 * hand animation does. All of it is one closed-form curve of the frame number,
 * so scrubbing, RAM previews and farm renders always agree.
 *
 * Everything visual lives in ZTFX_PoseToPose.h (shared with
 * tests/posetopose_preview.cpp). This file only reads parameters.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Cutout.h"        // cutAcquireLayer: a layer param must be checked out
#include "ZTFX_PoseToPose.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztpose;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

/*
 * In After Effects the effect plays once from Start. The browser live preview
 * has no Pose B and no timeline to scrub, so there (and only there) it loops
 * A-B-A by default; otherwise the page would sit on a held drawing.
 */
#ifdef __EMSCRIPTEN__
#define ZTPP_DEFAULT_PLAY PP_PLAY_LOOP
#else
#define ZTPP_DEFAULT_PLAY PP_PLAY_AUTO
#endif

// Param indices. INPUT is 0. Order = order in the UI. Append only.
enum {
    PP_INPUT = 0,
    PP_PRESET,
    PP_POSE_B,
    PP_NO_POSE_B,
    PP_NO_POSE_B_AMOUNT,
    PP_PLAY,
    PP_PROGRESS,
    PP_START,
    PP_DURATION,

    PP_T_MATCH,
    PP_AUTO_MATCH, PP_AUTO_TOL, PP_STIFFNESS, PP_FALLOFF, PP_B_OFF_X, PP_B_OFF_Y,
    PP_T_MATCH_END,

    PP_T_PAIRS,
    PP_PAIR1_ON, PP_PAIR1_A, PP_PAIR1_B,          // 10 pairs, 3 params each
    PP_PAIR_LAST = PP_PAIR1_ON + PP_MANUAL * 3 - 1,
    PP_T_PAIRS_END,

    PP_T_TIMING,
    PP_HOLD_A, PP_ANT_FRAMES, PP_MOVE_FRAMES, PP_OVER_FRAMES, PP_SETTLE_FRAMES, PP_HOLD_B,
    PP_HELD_ON, PP_ANT_AMOUNT, PP_OVER_AMOUNT, PP_WOBBLES, PP_EASE, PP_FAVOR,
    PP_T_TIMING_END,

    PP_T_ARCS,
    PP_ARC, PP_ARC_DIR, PP_LEAD, PP_OVERLAP,
    PP_T_ARCS_END,

    PP_T_BLEND,
    PP_BLEND, PP_CUT_POINT, PP_DISSOLVE,
    PP_T_BLEND_END,

    PP_T_SMEAR,
    PP_SMEAR_STYLE, PP_SMEAR_FRAMES, PP_SMEAR_LENGTH, PP_SMEAR_TAPER, PP_PROTECT,
    PP_MULTI_COUNT, PP_MULTI_OPACITY, PP_MULTI_FADE,
    PP_LINE_COUNT, PP_LINE_WIDTH, PP_LINE_COLOUR_MODE, PP_LINE_COLOUR, PP_LINE_OPACITY,
    PP_T_SMEAR_END,

    PP_T_BOIL,
    PP_BOIL, PP_BOIL_SCALE, PP_BOIL_EVERY, PP_SEED,
    PP_T_BOIL_END,

    PP_T_OUTPUT,
    PP_SHOW_GUIDES, PP_GUIDE_COLOUR_A, PP_GUIDE_COLOUR_B, PP_GUIDE_SIZE, PP_GUIDE_OPACITY,
    PP_COMPOSITE, PP_ONION_OPACITY, PP_MESH, PP_EXPAND,
    PP_T_OUTPUT_END,

    PP_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Pose to Pose v%d.%d\rTwo drawings of a character in, an anime-timed move "
               "between them out: anticipation, smear frames on ones, overshoot and settle. "
               "Apply to pose A, pick pose B, add match points for hands and feet.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: the move plays with nothing keyframed.
    // I_EXPAND_BUFFER: anticipation, overshoot and the smear leave the layer.   (= 516)
    // No WIDE_TIME_INPUT: pose B is read at the current time only.
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_I_EXPAND_BUFFER;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }

// Every control, in full-resolution units (the header applies the downsample).
static void readParams(PF_InData* in_data, PF_ParamDef* params[], PoseParams& P) {
    const float ds = dsx(in_data);
    const float invDs = 1.0f / (ds > 0.0f ? ds : 1.0f);

    P.preset        = params[PP_PRESET]->u.pd.value;
    P.noPoseB       = params[PP_NO_POSE_B]->u.pd.value;
    P.noPoseBAmount = slider(params, PP_NO_POSE_B_AMOUNT) / 100.0f;
    P.play          = params[PP_PLAY]->u.pd.value;
    P.progress      = slider(params, PP_PROGRESS) / 100.0f;
    P.durationFrames = slider(params, PP_DURATION);

    P.autoMatch = params[PP_AUTO_MATCH]->u.bd.value != 0;
    P.autoTol   = slider(params, PP_AUTO_TOL) / 100.0f;
    P.stiffness = slider(params, PP_STIFFNESS) / 100.0f;
    P.falloff   = slider(params, PP_FALLOFF);
    P.bOffX     = slider(params, PP_B_OFF_X);
    P.bOffY     = slider(params, PP_B_OFF_Y);
    for (int m = 0; m < PP_MANUAL; ++m) {
        P.manOn[m] = params[PP_PAIR1_ON + m * 3]->u.bd.value != 0;
        P.manAx[m] = (float)FIX_2_FLOAT(params[PP_PAIR1_A + m * 3]->u.td.x_value) * invDs;
        P.manAy[m] = (float)FIX_2_FLOAT(params[PP_PAIR1_A + m * 3]->u.td.y_value) * invDs;
        P.manBx[m] = (float)FIX_2_FLOAT(params[PP_PAIR1_B + m * 3]->u.td.x_value) * invDs;
        P.manBy[m] = (float)FIX_2_FLOAT(params[PP_PAIR1_B + m * 3]->u.td.y_value) * invDs;
    }

    P.holdA        = slider(params, PP_HOLD_A);
    P.antFrames    = slider(params, PP_ANT_FRAMES);
    P.moveFrames   = slider(params, PP_MOVE_FRAMES);
    P.overFrames   = slider(params, PP_OVER_FRAMES);
    P.settleFrames = slider(params, PP_SETTLE_FRAMES);
    P.holdB        = slider(params, PP_HOLD_B);
    P.heldOn       = params[PP_HELD_ON]->u.pd.value;
    P.antAmount    = slider(params, PP_ANT_AMOUNT) / 100.0f;
    P.overAmount   = slider(params, PP_OVER_AMOUNT) / 100.0f;
    P.wobbles      = slider(params, PP_WOBBLES);
    P.ease         = slider(params, PP_EASE) / 100.0f;
    P.favor        = slider(params, PP_FAVOR) / 100.0f;

    P.arc     = slider(params, PP_ARC) / 100.0f;
    P.arcDir  = params[PP_ARC_DIR]->u.pd.value;
    P.lead    = params[PP_LEAD]->u.pd.value;
    P.overlap = slider(params, PP_OVERLAP);

    P.blend    = params[PP_BLEND]->u.pd.value;
    P.cutPoint = slider(params, PP_CUT_POINT) / 100.0f;
    P.dissolve = slider(params, PP_DISSOLVE) / 100.0f;

    P.smearStyle   = params[PP_SMEAR_STYLE]->u.pd.value;
    P.smearFrames  = (int)(slider(params, PP_SMEAR_FRAMES) + 0.5f);
    P.smearLength  = slider(params, PP_SMEAR_LENGTH) / 100.0f;
    P.smearTaper   = slider(params, PP_SMEAR_TAPER) / 100.0f;
    P.protect      = slider(params, PP_PROTECT) / 100.0f;
    P.multiCount   = (int)(slider(params, PP_MULTI_COUNT) + 0.5f);
    P.multiOpacity = slider(params, PP_MULTI_OPACITY) / 100.0f;
    P.multiFade    = slider(params, PP_MULTI_FADE) / 100.0f;
    P.lineCount    = (int)(slider(params, PP_LINE_COUNT) + 0.5f);
    P.lineWidth    = slider(params, PP_LINE_WIDTH);
    P.lineColourMode = params[PP_LINE_COLOUR_MODE]->u.pd.value;
    const PF_Pixel lc = params[PP_LINE_COLOUR]->u.cd.value;
    P.lineR = lc.red; P.lineG = lc.green; P.lineB = lc.blue;
    P.lineOpacity  = slider(params, PP_LINE_OPACITY) / 100.0f;

    P.boil      = slider(params, PP_BOIL);
    P.boilScale = slider(params, PP_BOIL_SCALE);
    P.boilEvery = (int)(slider(params, PP_BOIL_EVERY) + 0.5f);
    P.seed      = (int)(slider(params, PP_SEED) + 0.5f);

    P.showGuides = params[PP_SHOW_GUIDES]->u.bd.value != 0;
    const PF_Pixel ga = params[PP_GUIDE_COLOUR_A]->u.cd.value;
    const PF_Pixel gb = params[PP_GUIDE_COLOUR_B]->u.cd.value;
    P.gaR = ga.red; P.gaG = ga.green; P.gaB = ga.blue;
    P.gbR = gb.red; P.gbG = gb.green; P.gbB = gb.blue;
    P.guideSize    = slider(params, PP_GUIDE_SIZE) / 100.0f;
    P.guideOpacity = slider(params, PP_GUIDE_OPACITY) / 100.0f;
    P.composite    = params[PP_COMPOSITE]->u.pd.value;
    P.onionOpacity = slider(params, PP_ONION_OPACITY) / 100.0f;
    P.meshPx       = slider(params, PP_MESH);
    P.expand       = slider(params, PP_EXPAND);
}

// The output margin is derived from what the settings can reach (anticipation
// and overshoot amounts), with Expand Output added on top.
static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef* output) {
    PoseParams P;
    readParams(in_data, params, P);
    const float sx = dsx(in_data), sy = dsy(in_data);
    const int w = params[PP_INPUT]->u.ld.width, h = params[PP_INPUT]->u.ld.height;
    const float m = poseMargin(P, (int)((float)w / (sx > 0 ? sx : 1.0f)), (int)((float)h / (sy > 0 ? sy : 1.0f)));
    const int mX = (int)(m * sx + 0.5f), mY = (int)(m * sy + 0.5f);
    out_data->width  = w + 2 * mX;
    out_data->height = h + 2 * mY;
    out_data->origin.h = (A_short)mX;
    out_data->origin.v = (A_short)mY;
    return PF_Err_NONE;
}

#define ZPP_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const PoseParams D;      // the header's defaults are the plugin's defaults

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", PP_PRESET_COUNT, D.preset,
                 "Anime Snap|Snappy Hit|Heavy Wind-Up|Soft Turn|Whip|Pop|Bounce Settle|"
                 "Slow Reveal|Robot (no arcs, no ease)", PP_PRESET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Pose B", PF_LayerDefault_NONE, PP_POSE_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("No Pose B", 3, D.noPoseB, "Mirror|Lean|Turn", PP_NO_POSE_B);
    ZPP_SLIDER("No Pose B Amount", 0, 200, 0, 200, D.noPoseBAmount * 100, PF_Precision_TENTHS, PP_NO_POSE_B_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play", 3, ZTPP_DEFAULT_PLAY, "Auto|Progress %|Loop A-B-A", PP_PLAY);
    ZPP_SLIDER("Progress %", 0, 100, 0, 100, D.progress * 100, PF_Precision_TENTHS, PP_PROGRESS);
    ZPP_SLIDER("Start (s)", -600, 3600, 0, 30, 0, PF_Precision_HUNDREDTHS, PP_START);
    ZPP_SLIDER("Duration (frames, 0 = phase total)", 0, 600, 0, 120, D.durationFrames, PF_Precision_INTEGER, PP_DURATION);

    // ------------------------------------------------------------- matching
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Matching", PF_ParamFlag_START_COLLAPSED, PP_T_MATCH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Auto Match", D.autoMatch ? 1 : 0, 0, PP_AUTO_MATCH);
    ZPP_SLIDER("Auto Match Tolerance", 2, 100, 2, 60, D.autoTol * 100, PF_Precision_TENTHS, PP_AUTO_TOL);
    ZPP_SLIDER("Warp Stiffness", 0, 100, 0, 100, D.stiffness * 100, PF_Precision_TENTHS, PP_STIFFNESS);
    ZPP_SLIDER("Point Reach", 0.5, 3, 0.5, 2, D.falloff, PF_Precision_HUNDREDTHS, PP_FALLOFF);
    ZPP_SLIDER("Pose B Offset X (px)", -8000, 8000, -1000, 1000, D.bOffX, PF_Precision_TENTHS, PP_B_OFF_X);
    ZPP_SLIDER("Pose B Offset Y (px)", -8000, 8000, -1000, 1000, D.bOffY, PF_Precision_TENTHS, PP_B_OFF_Y);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PP_T_MATCH_END);

    // ---------------------------------------------------------- match points
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Match Points (A spot / same spot on B)", PF_ParamFlag_START_COLLAPSED, PP_T_PAIRS);
    {
        // head, hands, feet, hips, shoulders, knees: sensible places to start from
        static const int kX[PP_MANUAL] = { 50, 30, 70, 40, 60, 50, 38, 62, 42, 58 };
        static const int kY[PP_MANUAL] = { 15, 50, 50, 92, 92, 55, 28, 28, 74, 74 };
        char nm[48];
        for (int m = 0; m < PP_MANUAL; ++m) {
            PF_SPRINTF(nm, "Pair %d", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_CHECKBOXX(nm, 0, 0, PP_PAIR1_ON + m * 3);
            PF_SPRINTF(nm, "Pair %d on A", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_POINT(nm, kX[m], kY[m], 0, PP_PAIR1_A + m * 3);
            PF_SPRINTF(nm, "Pair %d on B", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_POINT(nm, kX[m], kY[m], 0, PP_PAIR1_B + m * 3);
        }
    }
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PP_T_PAIRS_END);

    // ---------------------------------------------------------------- timing
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Timing", 0, PP_T_TIMING);
    ZPP_SLIDER("Hold A (frames)", 0, 240, 0, 24, D.holdA, PF_Precision_INTEGER, PP_HOLD_A);
    ZPP_SLIDER("Anticipation (frames)", 0, 60, 0, 16, D.antFrames, PF_Precision_INTEGER, PP_ANT_FRAMES);
    ZPP_SLIDER("Move (frames)", 1, 120, 1, 24, D.moveFrames, PF_Precision_INTEGER, PP_MOVE_FRAMES);
    ZPP_SLIDER("Overshoot (frames)", 0, 60, 0, 12, D.overFrames, PF_Precision_INTEGER, PP_OVER_FRAMES);
    ZPP_SLIDER("Settle (frames)", 0, 120, 0, 30, D.settleFrames, PF_Precision_INTEGER, PP_SETTLE_FRAMES);
    ZPP_SLIDER("Hold B (frames, Loop)", 0, 240, 0, 48, D.holdB, PF_Precision_INTEGER, PP_HOLD_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Held On", 3, D.heldOn, "1s|2s|3s", PP_HELD_ON);
    ZPP_SLIDER("Anticipation Amount", 0, 100, 0, 50, D.antAmount * 100, PF_Precision_TENTHS, PP_ANT_AMOUNT);
    ZPP_SLIDER("Overshoot Amount", 0, 100, 0, 50, D.overAmount * 100, PF_Precision_TENTHS, PP_OVER_AMOUNT);
    ZPP_SLIDER("Settle Wobbles", 0, 12, 0, 8, D.wobbles, PF_Precision_TENTHS, PP_WOBBLES);
    ZPP_SLIDER("Ease", 0, 100, 0, 100, D.ease * 100, PF_Precision_TENTHS, PP_EASE);
    ZPP_SLIDER("Favor (A to B)", -100, 100, -100, 100, D.favor * 100, PF_Precision_TENTHS, PP_FAVOR);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PP_T_TIMING_END);

    // ------------------------------------------------------------------ arcs
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Arcs and Overlap", PF_ParamFlag_START_COLLAPSED, PP_T_ARCS);
    ZPP_SLIDER("Arc", 0, 200, 0, 100, D.arc * 100, PF_Precision_TENTHS, PP_ARC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Arc Direction", 3, D.arcDir, "Away From Body|Up|Down", PP_ARC_DIR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Lead", 4, D.lead, "Root Out|Tip First|Top Down|Bottom Up", PP_LEAD);
    ZPP_SLIDER("Overlap (frames)", 0, 24, 0, 8, D.overlap, PF_Precision_TENTHS, PP_OVERLAP);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PP_T_ARCS_END);

    // ----------------------------------------------------------------- blend
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Drawing Change", PF_ParamFlag_START_COLLAPSED, PP_T_BLEND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Blend", 3, D.blend, "Smear Cut|Short Dissolve|Full Morph", PP_BLEND);
    ZPP_SLIDER("Cut Point", 5, 95, 5, 95, D.cutPoint * 100, PF_Precision_TENTHS, PP_CUT_POINT);
    ZPP_SLIDER("Dissolve Length", 1, 100, 1, 100, D.dissolve * 100, PF_Precision_TENTHS, PP_DISSOLVE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PP_T_BLEND_END);

    // ----------------------------------------------------------------- smear
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Smear", PF_ParamFlag_START_COLLAPSED, PP_T_SMEAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Smear Style", 5, D.smearStyle,
                 "Stretch|Multiples|Speed Lines|Stretch + Multiples|None", PP_SMEAR_STYLE);
    ZPP_SLIDER("Smear Frames", 1, 4, 1, 4, D.smearFrames, PF_Precision_INTEGER, PP_SMEAR_FRAMES);
    ZPP_SLIDER("Smear Length", 0, 400, 0, 200, D.smearLength * 100, PF_Precision_TENTHS, PP_SMEAR_LENGTH);
    ZPP_SLIDER("Smear Taper", 0, 100, 0, 100, D.smearTaper * 100, PF_Precision_TENTHS, PP_SMEAR_TAPER);
    ZPP_SLIDER("Protect", 0, 95, 0, 95, D.protect * 100, PF_Precision_TENTHS, PP_PROTECT);
    ZPP_SLIDER("Multiples Count", 2, 5, 2, 5, D.multiCount, PF_Precision_INTEGER, PP_MULTI_COUNT);
    ZPP_SLIDER("Multiples Opacity", 0, 100, 0, 100, D.multiOpacity * 100, PF_Precision_TENTHS, PP_MULTI_OPACITY);
    ZPP_SLIDER("Multiples Fade", 0, 100, 0, 100, D.multiFade * 100, PF_Precision_TENTHS, PP_MULTI_FADE);
    ZPP_SLIDER("Speed Line Count", 0, 400, 0, 150, D.lineCount, PF_Precision_INTEGER, PP_LINE_COUNT);
    ZPP_SLIDER("Speed Line Width (px)", 0.5, 40, 0.5, 12, D.lineWidth, PF_Precision_TENTHS, PP_LINE_WIDTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Speed Line Colour From", 2, D.lineColourMode, "Artwork|Custom Colour", PP_LINE_COLOUR_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Speed Line Colour", 255, 255, 255, PP_LINE_COLOUR);
    ZPP_SLIDER("Speed Line Opacity", 0, 100, 0, 100, D.lineOpacity * 100, PF_Precision_TENTHS, PP_LINE_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PP_T_SMEAR_END);

    // ------------------------------------------------------------------ boil
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Line Boil (on holds)", PF_ParamFlag_START_COLLAPSED, PP_T_BOIL);
    ZPP_SLIDER("Line Boil (px)", 0, 20, 0, 6, D.boil, PF_Precision_HUNDREDTHS, PP_BOIL);
    ZPP_SLIDER("Boil Scale (px)", 8, 600, 8, 200, D.boilScale, PF_Precision_TENTHS, PP_BOIL_SCALE);
    ZPP_SLIDER("Boil Every (frames)", 1, 12, 1, 6, D.boilEvery, PF_Precision_INTEGER, PP_BOIL_EVERY);
    ZPP_SLIDER("Seed", 0, 9999, 0, 100, D.seed, PF_Precision_INTEGER, PP_SEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PP_T_BOIL_END);

    // ---------------------------------------------------------------- output
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Guides and Output", PF_ParamFlag_START_COLLAPSED, PP_T_OUTPUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Show Guides", 0, 0, PP_SHOW_GUIDES);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Guide Colour A", 60, 170, 255, PP_GUIDE_COLOUR_A);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Guide Colour B", 255, 90, 110, PP_GUIDE_COLOUR_B);
    ZPP_SLIDER("Guide Size", 25, 400, 25, 300, D.guideSize * 100, PF_Precision_TENTHS, PP_GUIDE_SIZE);
    ZPP_SLIDER("Guide Opacity", 0, 100, 0, 100, D.guideOpacity * 100, PF_Precision_TENTHS, PP_GUIDE_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 3, D.composite,
                 "Animation|Onion Skin (A, B and current)|Guides Only", PP_COMPOSITE);
    ZPP_SLIDER("Onion Opacity", 0, 100, 0, 100, D.onionOpacity * 100, PF_Precision_TENTHS, PP_ONION_OPACITY);
    ZPP_SLIDER("Mesh Detail (px)", 3, 32, 4, 24, D.meshPx, PF_Precision_INTEGER, PP_MESH);
    ZPP_SLIDER("Expand Output (px)", 0, 2000, 0, 800, D.expand, PF_Precision_INTEGER, PP_EXPAND);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PP_T_OUTPUT_END);

    out_data->num_params = PP_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[PP_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (src.w <= 0 || src.h <= 0 || !src.base) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);
        return PF_Err_NONE;
    }

    PoseParams P;
    readParams(in_data, params, P);

    // Pose B. A layer param other than the input is often not filled in at
    // render time: take the direct pointer when it is valid, otherwise check
    // the layer out. The scope checks it back in on every path out of here.
    CutLayerScope poseB(in_data, params, PP_POSE_B);
    Img imgB;
    const Img* bPtr = nullptr;
    if (poseB.valid() && poseB.ld()->width > 0 && poseB.ld()->height > 0) {
        imgB.init(poseB.ld());
        bPtr = &imgB;
    }

    // frames since Start, on the comp's own frame rate
    const double fps = (in_data->time_scale && in_data->time_step > 0)
        ? (double)in_data->time_scale / (double)in_data->time_step : 24.0;
    const double tSec = in_data->time_scale
        ? (double)in_data->current_time / (double)in_data->time_scale : 0.0;
    const double frameRaw = (tSec - (double)slider(params, PP_START)) * fps;

    poseRender(src, bPtr, dst, in_data->output_origin_x, in_data->output_origin_y,
               dsx(in_data), P, frameRaw, nullptr);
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
