/*
 * ZT Weapon Morph - morph the layer into a Target Layer under covering VFX.
 *
 * The shape flows from one silhouette to the other (signed-distance morph with
 * a warp that carries both images' real pixels), hidden by a charge / flash /
 * cool event: Energy Core, Cyber Hologram, Flame, Lightning, Ash Dissolve, and
 * four anime 2D styles (energy, flame, lightning, smoke poof). Progress slider,
 * Auto, or loops (A-B-A ping-pong, A-B repeat) with holds; pose-to-pose timing
 * (anticipation, ease, favor, overshoot, settle wobbles, smear, drawings on
 * 1s/2s/3s); a full particle overlay; and a 3D card seen through the comp
 * camera with flip and tumble through the move.
 *
 * Everything visual lives in ZTFX_WeaponMorph.h (shared with
 * tests/weapon_morph_preview.cpp). This file only reads parameters.
 *
 * PARAMETER ORDER IS SHIPPED: the table generates the enum, append only.
 */
#include "ZTFX_WeaponMorph.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum { K_INPUT = 0, K_TOPIC, K_END, K_FLOAT, K_POPUP, K_COLOR, K_POINT, K_ANGLE, K_CHECK, K_LAYER, K_SLIDER };

// id, kind, name, vmin, vmax, smin, smax, default, precision, menu/count
#define WMP_PARAMS(X) \
    X(WMP_INPUT,      K_INPUT,  "", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_TARGET,     K_LAYER,  "Target Layer", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_STYLE,      K_POPUP,  "Style", wm::ST_COUNT, 0, 0, 0, 1, 0, wm::kStyleMenu) \
    X(WMP_PLAY,       K_POPUP,  "Play", wm::PL_COUNT, 0, 0, 0, 2, 0, wm::kPlayMenu) \
    X(WMP_PROGRESS,   K_FLOAT,  "Progress (%)", 0, 100, 0, 100, 50, 1, nullptr) \
    X(WMP_START,      K_FLOAT,  "Start Time (sec)", -600, 3600, 0, 20, 0, 2, nullptr) \
    X(WMP_DURATION,   K_FLOAT,  "Duration (sec)", 0.1, 30, 0.2, 6, 1.6, 2, nullptr) \
    X(WMP_HOLDA,      K_FLOAT,  "Hold Source (frames)", 0, 600, 0, 48, 6, 0, nullptr) \
    X(WMP_HOLDB,      K_FLOAT,  "Hold Target (frames)", 0, 600, 0, 96, 18, 0, nullptr) \
    X(WMP_OUTPUT,     K_POPUP,  "Output", wm::OU_COUNT, 0, 0, 0, 1, 0, wm::kOutputMenu) \
    /* ------------------------------------------------------------ target */ \
    X(WMP_T_TGT,      K_TOPIC,  "Target Placement", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_NOTARGET,   K_POPUP,  "If No Target", wm::NT_COUNT, 0, 0, 0, 1, 0, wm::kNoTargetMenu) \
    X(WMP_FIT,        K_POPUP,  "Target Fit", wm::FT_COUNT, 0, 0, 0, 1, 0, wm::kFitMenu) \
    X(WMP_TOFFX,      K_FLOAT,  "Target Offset X (px)", -8000, 8000, -1000, 1000, 0, 1, nullptr) \
    X(WMP_TOFFY,      K_FLOAT,  "Target Offset Y (px)", -8000, 8000, -1000, 1000, 0, 1, nullptr) \
    X(WMP_TSCALE,     K_FLOAT,  "Target Scale (%)", 1, 1000, 10, 300, 100, 1, nullptr) \
    X(WMP_TROT,       K_ANGLE,  "Target Rotation", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_T_TGT_END,  K_END,    "", 0, 0, 0, 0, 0, 0, nullptr) \
    /* ------------------------------------------------------------- morph */ \
    X(WMP_T_MORPH,    K_TOPIC,  "Morph Shape", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_ROUND,      K_FLOAT,  "Core Roundness (%)", 0, 100, 0, 100, 60, 1, nullptr) \
    X(WMP_SPIN,       K_FLOAT,  "Spin (turns)", -10, 10, -3, 3, 0, 2, nullptr) \
    X(WMP_POP,        K_FLOAT,  "Pop (%)", 0, 200, 0, 100, 15, 1, nullptr) \
    X(WMP_EDGE,       K_FLOAT,  "Edge Break-Up (%)", 0, 400, 0, 300, 100, 1, nullptr) \
    X(WMP_T_MORPH_END,K_END,    "", 0, 0, 0, 0, 0, 0, nullptr) \
    /* ------------------------------------------------------ pose to pose */ \
    X(WMP_T_POSE,     K_TOPIC,  "Pose to Pose Timing", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_TPRESET,    K_POPUP,  "Timing Preset", wm::TP_COUNT, 0, 0, 0, 1, 0, wm::kTimingMenu) \
    X(WMP_ANT,        K_FLOAT,  "Anticipation (%)", 0, 400, 0, 300, 100, 1, nullptr) \
    X(WMP_OVER,       K_FLOAT,  "Overshoot (%)", 0, 400, 0, 300, 100, 1, nullptr) \
    X(WMP_WOB,        K_FLOAT,  "Settle Wobbles (%)", 0, 400, 0, 300, 100, 1, nullptr) \
    X(WMP_EASE,       K_FLOAT,  "Ease (+/-)", -100, 100, -100, 100, 0, 1, nullptr) \
    X(WMP_FAVOR,      K_FLOAT,  "Favor (Source to Target)", -100, 100, -100, 100, 0, 1, nullptr) \
    X(WMP_CHARGE,     K_FLOAT,  "Charge Length (%)", 0, 300, 0, 200, 100, 1, nullptr) \
    X(WMP_COOL,       K_FLOAT,  "Cool Length (%)", 0, 300, 0, 200, 100, 1, nullptr) \
    X(WMP_SMEAR,      K_FLOAT,  "Smear (%)", 0, 400, 0, 300, 100, 1, nullptr) \
    X(WMP_HELD,       K_POPUP,  "Drawings On", wm::HD_COUNT, 0, 0, 0, 1, 0, wm::kHeldMenu) \
    X(WMP_T_POSE_END, K_END,    "", 0, 0, 0, 0, 0, 0, nullptr) \
    /* -------------------------------------------------------------- look */ \
    X(WMP_T_LOOK,     K_TOPIC,  "Look", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_PALETTE,    K_POPUP,  "Palette", wm::PA_COUNT, 0, 0, 0, 1, 0, wm::kPaletteMenu) \
    X(WMP_CGLOW,      K_COLOR,  "Custom Glow Colour", 158, 92, 255, 0, 0, 0, nullptr) \
    X(WMP_CACCENT,    K_COLOR,  "Custom Accent Colour", 255, 216, 255, 0, 0, 0, nullptr) \
    X(WMP_INTENSITY,  K_FLOAT,  "Intensity (%)", 0, 500, 0, 300, 100, 1, nullptr) \
    X(WMP_GLOW,       K_FLOAT,  "Glow (%)", 0, 500, 0, 300, 100, 1, nullptr) \
    X(WMP_FLASH,      K_FLOAT,  "Flash (%)", 0, 500, 0, 300, 100, 1, nullptr) \
    X(WMP_BLOOM,      K_FLOAT,  "Bloom (%)", 0, 500, 0, 300, 100, 1, nullptr) \
    X(WMP_FXAMT,      K_FLOAT,  "FX Amount (%)", 0, 500, 0, 300, 100, 1, nullptr) \
    X(WMP_FXSIZE,     K_FLOAT,  "FX Size (%)", 10, 500, 20, 300, 100, 1, nullptr) \
    X(WMP_FXSPEED,    K_FLOAT,  "FX Speed (%)", 0, 500, 0, 300, 100, 1, nullptr) \
    X(WMP_WIND,       K_ANGLE,  "Wind / Streak Angle", 0, 0, 0, 0, 60, 0, nullptr) \
    X(WMP_HUD,        K_CHECK,  "HUD Ring", 0, 0, 0, 0, 1, 0, nullptr) \
    X(WMP_GRAIN,      K_FLOAT,  "Grain (%)", 0, 400, 0, 200, 100, 1, nullptr) \
    X(WMP_SEED,       K_SLIDER, "Seed", 0, 9999, 0, 999, 1, 0, nullptr) \
    X(WMP_T_LOOK_END, K_END,    "", 0, 0, 0, 0, 0, 0, nullptr) \
    /* ----------------------------------------------------------- anime 2D */ \
    X(WMP_T_CEL,      K_TOPIC,  "Anime 2D", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_BANDS,      K_SLIDER, "Glow Bands", 1, 3, 1, 3, 2, 0, nullptr) \
    X(WMP_BOIL,       K_FLOAT,  "Line Boil (%)", 0, 400, 0, 300, 100, 1, nullptr) \
    X(WMP_INK,        K_FLOAT,  "Ink Width (%)", 0, 400, 0, 300, 100, 1, nullptr) \
    X(WMP_IMPACT,     K_FLOAT,  "Impact Frames", 0, 6, 0, 4, 1, 0, nullptr) \
    X(WMP_T_CEL_END,  K_END,    "", 0, 0, 0, 0, 0, 0, nullptr) \
    /* ---------------------------------------------------- particle overlay */ \
    X(WMP_T_PART,     K_TOPIC,  "Particle Overlay", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_P_ON,       K_CHECK,  "Particle Overlay On", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_P_FROM,     K_POPUP,  "Emit From", wm::EF_COUNT, 0, 0, 0, 1, 0, wm::kEmitFromMenu) \
    X(WMP_P_WHEN,     K_POPUP,  "Emit When", wm::EW_COUNT, 0, 0, 0, 1, 0, wm::kEmitWhenMenu) \
    X(WMP_P_COUNT,    K_FLOAT,  "Particle Count", 0, 20000, 0, 3000, 400, 0, nullptr) \
    X(WMP_P_SIZE,     K_FLOAT,  "Particle Size (px)", 0.2, 200, 0.5, 40, 4, 1, nullptr) \
    X(WMP_P_SIZEVAR,  K_FLOAT,  "Size Variation (%)", 0, 100, 0, 100, 50, 1, nullptr) \
    X(WMP_P_SIZELIFE, K_POPUP,  "Size over Life", wm::PZ_COUNT, 0, 0, 0, 1, 0, wm::kPSizeMenu) \
    X(WMP_P_SPEED,    K_FLOAT,  "Particle Speed (px/sec)", 0, 10000, 0, 2000, 300, 1, nullptr) \
    X(WMP_P_SPEEDVAR, K_FLOAT,  "Speed Variation (%)", 0, 100, 0, 100, 50, 1, nullptr) \
    X(WMP_P_DIR,      K_ANGLE,  "Direction", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_P_SPREAD,   K_FLOAT,  "Spread (deg)", 0, 360, 0, 360, 360, 1, nullptr) \
    X(WMP_P_OUTWARD,  K_FLOAT,  "Push from Edge (%)", 0, 100, 0, 100, 100, 1, nullptr) \
    X(WMP_P_GRAV,     K_FLOAT,  "Gravity (px/sec2)", -20000, 20000, -2000, 2000, 0, 1, nullptr) \
    X(WMP_P_DRAG,     K_FLOAT,  "Drag", 0, 20, 0, 8, 0.6, 2, nullptr) \
    X(WMP_P_TURB,     K_FLOAT,  "Turbulence (px)", 0, 2000, 0, 300, 30, 1, nullptr) \
    X(WMP_P_TURBSC,   K_FLOAT,  "Turbulence Scale (px)", 4, 4000, 20, 800, 160, 1, nullptr) \
    X(WMP_P_LIFE,     K_FLOAT,  "Life (sec)", 0.02, 20, 0.05, 4, 0.8, 2, nullptr) \
    X(WMP_P_LIFEVAR,  K_FLOAT,  "Life Variation (%)", 0, 100, 0, 100, 40, 1, nullptr) \
    X(WMP_P_SHAPE,    K_POPUP,  "Particle Shape", wm::PSH_COUNT, 0, 0, 0, 1, 0, wm::kPShapeMenu) \
    X(WMP_P_COLMODE,  K_POPUP,  "Particle Colour", wm::PC_COUNT, 0, 0, 0, 1, 0, wm::kPColourMenu) \
    X(WMP_P_C0,       K_COLOR,  "Start Colour", 255, 242, 204, 0, 0, 0, nullptr) \
    X(WMP_P_C1,       K_COLOR,  "End Colour", 255, 102, 26, 0, 0, 0, nullptr) \
    X(WMP_P_GLOW,     K_FLOAT,  "Particle Glow (%)", 0, 800, 0, 400, 100, 1, nullptr) \
    X(WMP_P_OPACITY,  K_FLOAT,  "Particle Opacity (%)", 0, 100, 0, 100, 100, 1, nullptr) \
    X(WMP_P_BLEND,    K_POPUP,  "Particle Blend", wm::PB_COUNT, 0, 0, 0, 1, 0, wm::kPBlendMenu) \
    X(WMP_P_TWINKLE,  K_FLOAT,  "Twinkle (%)", 0, 100, 0, 100, 0, 1, nullptr) \
    X(WMP_P_TRAIL,    K_FLOAT,  "Trail Length (%)", 0, 1000, 0, 400, 100, 1, nullptr) \
    X(WMP_P_DEPTH,    K_FLOAT,  "Depth Spread (px, 3D)", 0, 10000, 0, 1500, 0, 1, nullptr) \
    X(WMP_P_SEED,     K_SLIDER, "Particle Seed", 0, 9999, 0, 999, 1, 0, nullptr) \
    X(WMP_T_PART_END, K_END,    "", 0, 0, 0, 0, 0, 0, nullptr) \
    /* ---------------------------------------------------------------- 3D */ \
    X(WMP_T_3D,       K_TOPIC,  "3D Card", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_3D_ON,      K_CHECK,  "3D Card On", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_USECAM,     K_CHECK,  "Use Comp Camera", 0, 0, 0, 0, 1, 0, nullptr) \
    X(WMP_PIVOT,      K_POINT,  "Card Pivot", 50, 50, 0, 0, 0, 0, nullptr) \
    X(WMP_CARDZ,      K_FLOAT,  "Card Z (px)", -20000, 20000, -2000, 2000, 0, 1, nullptr) \
    X(WMP_TILTX,      K_ANGLE,  "Tilt X", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_TILTY,      K_ANGLE,  "Tilt Y", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_ROLL,       K_ANGLE,  "Card Roll", 0, 0, 0, 0, 0, 0, nullptr) \
    X(WMP_FLIP,       K_FLOAT,  "Flip During Morph (deg)", -1440, 1440, -360, 360, 0, 1, nullptr) \
    X(WMP_TUMBLE,     K_FLOAT,  "Tumble During Morph (deg)", -180, 180, -90, 90, 0, 1, nullptr) \
    X(WMP_LENS,       K_FLOAT,  "Lens (no camera, px)", 200, 8000, 400, 4000, 1778, 1, nullptr) \
    X(WMP_T_3D_END,   K_END,    "", 0, 0, 0, 0, 0, 0, nullptr) \
    /* ------------------------------------------------------------ output */ \
    X(WMP_COMPOSITE,  K_POPUP,  "Composite", wm::CP_COUNT, 0, 0, 0, 1, 0, wm::kCompositeMenu) \
    X(WMP_OPACITY,    K_FLOAT,  "Opacity (%)", 0, 100, 0, 100, 100, 1, nullptr)

#define X_ENUM(id, kind, name, a, b, c, d, dflt, prec, menu) id,
enum { WMP_PARAMS(X_ENUM) WMP_NUM_PARAMS };
#undef X_ENUM

struct ParamRow { int kind; const char* name; float a, b, c, d, dflt; int prec; const char* menu; };
#define X_ROW(id, kind, name, a, b, c, d, dflt, prec, menu) \
    { kind, name, (float)(a), (float)(b), (float)(c), (float)(d), (float)(dflt), prec, menu },
static const ParamRow kRows[WMP_NUM_PARAMS] = { WMP_PARAMS(X_ROW) };
#undef X_ROW

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Weapon Morph v%d.%d\rMorphs the layer into a Target Layer under charge, flash and cool VFX: "
               "Energy Core, Cyber Hologram, Flame, Lightning, Ash Dissolve and four anime 2D styles. "
               "Pose-to-pose timing, loops, a full particle overlay and a 3D card.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION, STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;     // Auto and loops run on the clock
    out_data->out_flags2 = PF_OutFlag2_I_USE_3D_CAMERA | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    for (int i = 1; i < WMP_NUM_PARAMS; ++i) {
        const ParamRow& r = kRows[i];
        AEFX_CLR_STRUCT(def);
        switch (r.kind) {
            case K_TOPIC: PF_ADD_TOPICX(r.name, PF_ParamFlag_START_COLLAPSED, i); break;
            case K_END:   PF_END_TOPIC(i); break;
            case K_LAYER: PF_ADD_LAYER(r.name, PF_LayerDefault_NONE, i); break;
            case K_FLOAT: {
                const int prec = r.prec == 0 ? PF_Precision_INTEGER : r.prec == 1 ? PF_Precision_TENTHS : PF_Precision_HUNDREDTHS;
                PF_ADD_FLOAT_SLIDERX(r.name, r.a, r.b, r.c, r.d, r.dflt, prec, 0, 0, i);
            } break;
            case K_SLIDER: PF_ADD_SLIDER(r.name, (A_long)r.a, (A_long)r.b, (A_long)r.c, (A_long)r.d, (A_long)r.dflt, i); break;
            case K_POPUP:  PF_ADD_POPUP(r.name, (A_short)r.a, (A_short)r.dflt, r.menu, i); break;
            case K_COLOR:  PF_ADD_COLOR(r.name, (A_u_char)r.a, (A_u_char)r.b, (A_u_char)r.c, i); break;
            case K_POINT:  PF_ADD_POINT(r.name, (A_long)r.a, (A_long)r.b, 0, i); break;
            case K_ANGLE:  PF_ADD_ANGLE(r.name, (A_long)r.dflt, i); break;
            case K_CHECK:  PF_ADD_CHECKBOXX(r.name, r.dflt != 0.0f ? 1 : 0, 0, i); break;
            default: break;
        }
    }
    out_data->num_params = WMP_NUM_PARAMS;
    return PF_Err_NONE;
}

static inline float fs(PF_ParamDef* params[], int i) { return (float)params[i]->u.fs_d.value; }
static inline int pop(PF_ParamDef* params[], int i, int n) { return std::max(0, std::min(n - 1, (int)params[i]->u.pd.value - 1)); }
static inline float ang(PF_ParamDef* params[], int i) { return (float)FIX_2_FLOAT(params[i]->u.ad.value); }
static inline wm::RGB col(PF_ParamDef* params[], int i) {
    const PF_Pixel c = params[i]->u.cd.value;
    return wm::rgb(c.red / 255.0f, c.green / 255.0f, c.blue / 255.0f);
}

// The Target Layer must be checked out; checked back in on every path.
struct TargetScope {
    PF_InData* in = nullptr; PF_ParamDef hold; bool out = false; PF_LayerDef* ld = nullptr;
    TargetScope(PF_InData* in_data, PF_ParamDef* params[], int id) : in(in_data) {
        AEFX_CLR_STRUCT(hold);
        PF_LayerDef* direct = &params[id]->u.ld;
        if (direct->data) { ld = direct; return; }
        const A_long step = in_data->time_step ? in_data->time_step : 1;
        if (PF_CHECKOUT_PARAM(in_data, id, in_data->current_time, step, in_data->time_scale, &hold) == PF_Err_NONE) {
            out = true;
            if (hold.u.ld.data) ld = &hold.u.ld;
        }
    }
    ~TargetScope() { if (out) PF_CHECKIN_PARAM(in, &hold); }
};

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    Img dst; dst.init(output);
    PF_LayerDef* inLd = &params[WMP_INPUT]->u.ld;
    if (dst.w <= 0 || dst.h <= 0 || !inLd->data) return PF_Err_NONE;
    const float ds = dsx(in_data);

    wm::Params P;
    P.style = pop(params, WMP_STYLE, wm::ST_COUNT);
    P.play = pop(params, WMP_PLAY, wm::PL_COUNT);
    P.progress = fs(params, WMP_PROGRESS) * 0.01f;
    P.start = fs(params, WMP_START);
    P.duration = std::max(0.05f, fs(params, WMP_DURATION));
    P.holdA = fs(params, WMP_HOLDA); P.holdB = fs(params, WMP_HOLDB);
    P.output = pop(params, WMP_OUTPUT, wm::OU_COUNT);
    P.t = in_data->time_scale ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    const A_long step = in_data->local_time_step ? in_data->local_time_step : in_data->time_step;
    P.fps = (step && in_data->time_scale) ? (float)in_data->time_scale / std::fabs((float)step) : 24.0f;
    if (P.fps < 1.0f || P.fps > 1000.0f) P.fps = 24.0f;

    P.noTarget = pop(params, WMP_NOTARGET, wm::NT_COUNT);
    P.fit = pop(params, WMP_FIT, wm::FT_COUNT);
    P.tOffX = fs(params, WMP_TOFFX) * ds; P.tOffY = fs(params, WMP_TOFFY) * ds;
    P.tScale = fs(params, WMP_TSCALE) * 0.01f; P.tRotDeg = ang(params, WMP_TROT);

    P.coreRound = fs(params, WMP_ROUND) * 0.01f; P.spinTurns = fs(params, WMP_SPIN);
    P.pop = fs(params, WMP_POP) * 0.01f; P.edgeBreak = fs(params, WMP_EDGE) * 0.01f;

    P.timing = pop(params, WMP_TPRESET, wm::TP_COUNT);
    P.anticipation = fs(params, WMP_ANT) * 0.01f; P.overshoot = fs(params, WMP_OVER) * 0.01f;
    P.wobbles = fs(params, WMP_WOB) * 0.01f; P.easeAdd = fs(params, WMP_EASE) * 0.01f;
    P.favorAdd = fs(params, WMP_FAVOR) * 0.01f; P.chargeLen = fs(params, WMP_CHARGE) * 0.01f;
    P.coolLen = fs(params, WMP_COOL) * 0.01f; P.smear = fs(params, WMP_SMEAR) * 0.01f;
    P.heldOn = pop(params, WMP_HELD, wm::HD_COUNT);

    P.palette = pop(params, WMP_PALETTE, wm::PA_COUNT);
    P.customGlow = col(params, WMP_CGLOW); P.customAccent = col(params, WMP_CACCENT);
    P.intensity = fs(params, WMP_INTENSITY) * 0.01f; P.glow = fs(params, WMP_GLOW) * 0.01f;
    P.flash = fs(params, WMP_FLASH) * 0.01f; P.bloom = fs(params, WMP_BLOOM) * 0.01f;
    P.fxAmount = fs(params, WMP_FXAMT) * 0.01f; P.fxSize = fs(params, WMP_FXSIZE) * 0.01f;
    P.fxSpeed = fs(params, WMP_FXSPEED) * 0.01f; P.streakAngleDeg = ang(params, WMP_WIND);
    P.hudRing = params[WMP_HUD]->u.bd.value != 0;
    P.grain = fs(params, WMP_GRAIN) * 0.01f;
    P.seed = (uint32_t)params[WMP_SEED]->u.sd.value;

    P.celBands = (int)params[WMP_BANDS]->u.sd.value;
    P.boil = fs(params, WMP_BOIL) * 0.01f; P.inkWidth = fs(params, WMP_INK) * 0.01f;
    P.impact = fs(params, WMP_IMPACT);

    wm::Emitter& E = P.overlay;
    E.on = params[WMP_P_ON]->u.bd.value != 0;
    E.from = pop(params, WMP_P_FROM, wm::EF_COUNT); E.when = pop(params, WMP_P_WHEN, wm::EW_COUNT);
    E.count = (int)fs(params, WMP_P_COUNT);
    E.size = fs(params, WMP_P_SIZE) * ds; E.sizeVar = fs(params, WMP_P_SIZEVAR) * 0.01f;
    E.sizeLife = pop(params, WMP_P_SIZELIFE, wm::PZ_COUNT);
    E.speed = fs(params, WMP_P_SPEED) * ds; E.speedVar = fs(params, WMP_P_SPEEDVAR) * 0.01f;
    E.dirDeg = ang(params, WMP_P_DIR); E.spreadDeg = fs(params, WMP_P_SPREAD);
    E.outward = fs(params, WMP_P_OUTWARD) * 0.01f;
    E.gravity = fs(params, WMP_P_GRAV) * ds; E.drag = fs(params, WMP_P_DRAG);
    E.turb = fs(params, WMP_P_TURB) * ds; E.turbScale = fs(params, WMP_P_TURBSC) * ds;
    E.life = fs(params, WMP_P_LIFE); E.lifeVar = fs(params, WMP_P_LIFEVAR) * 0.01f;
    E.shape = pop(params, WMP_P_SHAPE, wm::PSH_COUNT); E.colour = pop(params, WMP_P_COLMODE, wm::PC_COUNT);
    E.c0 = col(params, WMP_P_C0); E.c1 = col(params, WMP_P_C1);
    E.glow = fs(params, WMP_P_GLOW) * 0.01f; E.opacity = fs(params, WMP_P_OPACITY) * 0.01f;
    E.blend = pop(params, WMP_P_BLEND, wm::PB_COUNT); E.twinkle = fs(params, WMP_P_TWINKLE) * 0.01f;
    E.trail = fs(params, WMP_P_TRAIL) * 0.01f; E.depthSpread = fs(params, WMP_P_DEPTH) * ds;
    E.seed = 1u + (uint32_t)params[WMP_P_SEED]->u.sd.value * 7919u;
    E.cel = E.shape == wm::PSH_CEL_DOT || E.shape == wm::PSH_CEL_STAR;

    P.card3D = params[WMP_3D_ON]->u.bd.value != 0;
    P.pivotX = (float)FIX_2_FLOAT(params[WMP_PIVOT]->u.td.x_value);     // points arrive in buffer px
    P.pivotY = (float)FIX_2_FLOAT(params[WMP_PIVOT]->u.td.y_value);
    P.cardZ = fs(params, WMP_CARDZ) * ds;
    P.tiltXDeg = ang(params, WMP_TILTX); P.tiltYDeg = ang(params, WMP_TILTY); P.rollDeg = ang(params, WMP_ROLL);
    P.flipDeg = fs(params, WMP_FLIP); P.tumbleDeg = fs(params, WMP_TUMBLE);

    P.composite = pop(params, WMP_COMPOSITE, wm::CP_COUNT);
    P.opacity = fs(params, WMP_OPACITY) * 0.01f;

    P.ds = ds;
    P.px = std::max(0.5f * ds, (float)dst.h / 1080.0f);

    TargetScope tgt(in_data, params, WMP_TARGET);
    wm::SwView va, vb;
    va.init(inLd);
    const bool haveB = tgt.ld && tgt.ld->data;
    if (haveB) vb.init(tgt.ld);

    CamAE cam;
    if (P.card3D) cam = readCamAE(in_data, (float)dst.w, (float)dst.h, fs(params, WMP_LENS), params[WMP_USECAM]->u.bd.value != 0);
    else cam = buildCamAE((float)dst.w, (float)dst.h, (float)dst.w, (float)dst.h, ds, ds, false, 0, 0, 0, nullptr, nullptr, nullptr, 0, 1778.0f);

    wm::render(va, haveB ? &vb : nullptr, dst, P, cam);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
                                           PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    PF_Err err = PF_Err_NONE; ZTFX_LICENSE_GATE();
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
