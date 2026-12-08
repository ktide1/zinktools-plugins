/*
 * ZT Itano Circus - the whole missile swarm, one effect.
 *
 * A volley of homing missiles leaves the Launch Point, fans out, corkscrews
 * and weaves through depth, and closes on the Target Point, each one drawing
 * its path in smoke that stays on screen, ending in a cluster of round, flashing
 * explosions. Keyframe the Target Point and the missiles chase where it is and
 * where it was. (ZT Itano Trails draws only a fan of coiling ribbons; this is
 * the choreography: characters, a target, depth, launch order, impacts.)
 *
 * Everything that is drawn lives in ZTFX_ItanoCircus.h. This file reads the
 * controls, works out the volley clock and samples the target's path.
 * Stateless: any frame renders alone.
 */

#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "ZTFX_ItanoCircus.h"

using namespace ztfx;
using namespace ztitano;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// The browser preview has no keyframes, so there the volley fires again every
// few seconds and the target drifts on its own. Only these two defaults differ.
#ifdef __EMSCRIPTEN__
#define IC_REPEAT_DEFAULT 3.2
#define IC_WANDER_DEFAULT 55
#else
#define IC_REPEAT_DEFAULT 0.0
#define IC_WANDER_DEFAULT 0
#endif

enum {
    IC_INPUT = 0,
    IC_PRESET,
    IC_LAUNCH,
    IC_TARGET,
    IC_COUNT,
    IC_PLAY,
    IC_PROGRESS,
    IC_CHAOS,
    IC_TRAIL,
    IC_SMOKE_COLOR,

    IC_T_TIME,
    IC_START,
    IC_REPEAT,
    IC_SPEED,
    IC_STAGGER,
    IC_HELD,
    IC_T_TIME_END,

    IC_T_FLIGHT,
    IC_MIX_S,
    IC_MIX_C,
    IC_MIX_W,
    IC_MISS,
    IC_CORK,
    IC_FAN,
    IC_LAG,
    IC_WANDER,
    IC_T_FLIGHT_END,

    IC_T_DEPTH,
    IC_DEPTH,
    IC_CLOSE,
    IC_LENS,
    IC_T_DEPTH_END,

    IC_T_SMOKE,
    IC_SMOKE_LOOK,
    IC_WIDTH,
    IC_PUFF,
    IC_SHADE_COLOR,
    IC_SMOKE_OPACITY,
    IC_T_SMOKE_END,

    IC_T_MISSILE,
    IC_MSIZE,
    IC_BODY_COLOR,
    IC_FLAME_COLOR,
    IC_GLOW,
    IC_T_MISSILE_END,

    IC_T_BOOM,
    IC_BOOMS,
    IC_BOOM_SIZE,
    IC_FLASH,
    IC_SPARKS,
    IC_HOT_COLOR,
    IC_FIRE_COLOR,
    IC_T_BOOM_END,

    IC_T_OUT,
    IC_SEED,
    IC_COMPOSITE,
    IC_T_OUT_END,

    IC_NUM_PARAMS
};

enum { IC_PLAY_AUTO = 1, IC_PLAY_MANUAL };

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Itano Circus v%d.%d\rA swarm of homing missiles that fan out, corkscrew through "
               "depth and close on a target, each drawing its path in lingering smoke, ending in a "
               "cluster of flashing cel explosions. Keyframe the Target Point and they chase it.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // WIDE_TIME_INPUT: the Target Point is read at earlier times (the missiles
    //                  chase where it was), so a keyframe elsewhere changes this frame.
    // NON_PARAM_VARY:  the volley plays with nothing keyframed.          (= 6)
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

#define IC_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", ITC_NUM_PRESETS, ITC_CLASSIC,
                 "Classic Swarm|Dogfight Chase|Close Pass|Barrage|Single Ace", IC_PRESET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Launch Point", 18, 78, 0, IC_LAUNCH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Target Point", 72, 34, 0, IC_TARGET);
    IC_SLIDER("Missiles (Preset at 0)", 0, kItcMaxMissiles, 0, 60, 0, PF_Precision_INTEGER, IC_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play", 2, IC_PLAY_AUTO, "Auto (from Start Time)|Manual (Progress)", IC_PLAY);
    IC_SLIDER("Progress %", 0, 100, 0, 100, 50, PF_Precision_TENTHS, IC_PROGRESS);
    IC_SLIDER("Chaos", 0, 100, 0, 100, 50, PF_Precision_INTEGER, IC_CHAOS);
    IC_SLIDER("Trail Length %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_TRAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Smoke Colour", 244, 246, 250, IC_SMOKE_COLOR);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Timing", PF_ParamFlag_START_COLLAPSED, IC_T_TIME);
    IC_SLIDER("Start Time (s)", 0, 36000, 0, 30, 0, PF_Precision_HUNDREDTHS, IC_START);
    IC_SLIDER("Repeat Every (s, Off at 0)", 0, 600, 0, 12, IC_REPEAT_DEFAULT, PF_Precision_HUNDREDTHS, IC_REPEAT);
    IC_SLIDER("Speed %", 10, 500, 25, 300, 100, PF_Precision_INTEGER, IC_SPEED);
    IC_SLIDER("Launch Stagger %", 0, 500, 0, 300, 100, PF_Precision_INTEGER, IC_STAGGER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Held On", 4, ITC_HELD_MIXED, "1s|2s|3s|Mixed (Flight 1s, Blasts 2s)", IC_HELD);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IC_T_TIME_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Flight Styles", PF_ParamFlag_START_COLLAPSED, IC_T_FLIGHT);
    IC_SLIDER("Straight Ones %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_MIX_S);
    IC_SLIDER("Clever Ones %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_MIX_C);
    IC_SLIDER("Wild Ones %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_MIX_W);
    IC_SLIDER("Misses %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_MISS);
    IC_SLIDER("Corkscrew %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_CORK);
    IC_SLIDER("Fan Out %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_FAN);
    IC_SLIDER("Chase Lag %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_LAG);
    IC_SLIDER("Target Wander %", 0, 100, 0, 100, IC_WANDER_DEFAULT, PF_Precision_INTEGER, IC_WANDER);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IC_T_FLIGHT_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Depth", PF_ParamFlag_START_COLLAPSED, IC_T_DEPTH);
    IC_SLIDER("Depth %", 0, 200, 0, 200, 100, PF_Precision_INTEGER, IC_DEPTH);
    IC_SLIDER("Close Passes %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_CLOSE);
    IC_SLIDER("Lens Stretch %", 0, 200, 0, 200, 100, PF_Precision_INTEGER, IC_LENS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IC_T_DEPTH_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Smoke", PF_ParamFlag_START_COLLAPSED, IC_T_SMOKE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Smoke Look", 2, ITC_SMOKE_CEL, "Cel Ribbon|Soft", IC_SMOKE_LOOK);
    IC_SLIDER("Trail Width %", 0, 500, 0, 300, 100, PF_Precision_INTEGER, IC_WIDTH);
    IC_SLIDER("Puffiness %", 0, 300, 0, 200, 100, PF_Precision_INTEGER, IC_PUFF);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Smoke Shade", 136, 154, 192, IC_SHADE_COLOR);
    IC_SLIDER("Smoke Opacity %", 0, 100, 0, 100, 96, PF_Precision_INTEGER, IC_SMOKE_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IC_T_SMOKE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Missiles", PF_ParamFlag_START_COLLAPSED, IC_T_MISSILE);
    IC_SLIDER("Missile Size %", 0, 500, 0, 300, 100, PF_Precision_INTEGER, IC_MSIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Missile Colour", 236, 238, 242, IC_BODY_COLOR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Flame Colour", 255, 196, 110, IC_FLAME_COLOR);
    IC_SLIDER("Flame Glow %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_GLOW);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IC_T_MISSILE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Explosions", PF_ParamFlag_START_COLLAPSED, IC_T_BOOM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Explosions", 1, 0, IC_BOOMS);
    IC_SLIDER("Explosion Size %", 0, 500, 0, 300, 100, PF_Precision_INTEGER, IC_BOOM_SIZE);
    IC_SLIDER("Impact Flash %", 0, 300, 0, 200, 100, PF_Precision_INTEGER, IC_FLASH);
    IC_SLIDER("Sparks %", 0, 400, 0, 300, 100, PF_Precision_INTEGER, IC_SPARKS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Hot Colour", 255, 246, 196, IC_HOT_COLOR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Fire Colour", 238, 88, 34, IC_FIRE_COLOR);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IC_T_BOOM_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Output", PF_ParamFlag_START_COLLAPSED, IC_T_OUT);
    IC_SLIDER("Seed", 0, 9999, 0, 99, 0, PF_Precision_INTEGER, IC_SEED);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 3, ITC_COMP_OVER, "Over Input|Effect Only|Add", IC_COMPOSITE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IC_T_OUT_END);

    out_data->num_params = IC_NUM_PARAMS;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }
static inline ItcRGB colour(PF_ParamDef* params[], int id) {
    const PF_Pixel c = params[id]->u.cd.value;
    ItcRGB o; o.r = c.red / 255.0f; o.g = c.green / 255.0f; o.b = c.blue / 255.0f;
    return o;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[IC_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;

    ItcParams P;
    P.preset = params[IC_PRESET]->u.pd.value;
    P.W = (float)(src.w > 0 ? src.w : dst.w);
    P.H = (float)(src.h > 0 ? src.h : dst.h);
    P.lx = (float)FIX_2_FLOAT(params[IC_LAUNCH]->u.td.x_value);
    P.ly = (float)FIX_2_FLOAT(params[IC_LAUNCH]->u.td.y_value);
    P.tx = (float)FIX_2_FLOAT(params[IC_TARGET]->u.td.x_value);
    P.ty = (float)FIX_2_FLOAT(params[IC_TARGET]->u.td.y_value);
    P.count = (int)(slider(params, IC_COUNT) + 0.5f);
    P.chaos = slider(params, IC_CHAOS) * 0.01f;
    P.trail = slider(params, IC_TRAIL) * 0.01f;
    P.speed = slider(params, IC_SPEED) * 0.01f;
    P.stagger = slider(params, IC_STAGGER) * 0.01f;
    P.mixS = slider(params, IC_MIX_S) * 0.01f;
    P.mixC = slider(params, IC_MIX_C) * 0.01f;
    P.mixW = slider(params, IC_MIX_W) * 0.01f;
    P.miss = slider(params, IC_MISS) * 0.01f;
    P.cork = slider(params, IC_CORK) * 0.01f;
    P.fan = slider(params, IC_FAN) * 0.01f;
    P.lag = slider(params, IC_LAG) * 0.01f;
    P.depth = slider(params, IC_DEPTH) * 0.01f;
    P.close = slider(params, IC_CLOSE) * 0.01f;
    P.lens = slider(params, IC_LENS) * 0.01f;
    P.smokeLook = params[IC_SMOKE_LOOK]->u.pd.value;
    P.width = slider(params, IC_WIDTH) * 0.01f;
    P.puff = slider(params, IC_PUFF) * 0.01f;
    P.smokeOpacity = slider(params, IC_SMOKE_OPACITY) * 0.01f;
    P.smoke = colour(params, IC_SMOKE_COLOR);
    P.shade = colour(params, IC_SHADE_COLOR);
    P.missileSize = slider(params, IC_MSIZE) * 0.01f;
    P.glow = slider(params, IC_GLOW) * 0.01f;
    P.body = colour(params, IC_BODY_COLOR);
    P.flame = colour(params, IC_FLAME_COLOR);
    P.booms = params[IC_BOOMS]->u.bd.value != 0;
    P.boomSize = slider(params, IC_BOOM_SIZE) * 0.01f;
    P.flash = slider(params, IC_FLASH) * 0.01f;
    P.sparks = slider(params, IC_SPARKS) * 0.01f;
    P.hot = colour(params, IC_HOT_COLOR);
    P.fire = colour(params, IC_FIRE_COLOR);
    P.composite = params[IC_COMPOSITE]->u.pd.value;

    // ---- the volley clock, and where the target is and was ----
    const double scale = in_data->time_scale ? (double)in_data->time_scale : 1.0;
    ItcClock K;
    K.manual = params[IC_PLAY]->u.pd.value == IC_PLAY_MANUAL;
    K.progress = slider(params, IC_PROGRESS) * 0.01f;
    K.now = (double)in_data->current_time / scale;
    K.start = (double)slider(params, IC_START);
    K.repeat = (double)slider(params, IC_REPEAT);
    K.frameDur = in_data->time_step > 0 ? (float)((double)in_data->time_step / scale) : 1.0f / 24.0f;
    K.held = params[IC_HELD]->u.pd.value;
    K.seed = (uint32_t)(slider(params, IC_SEED) + 0.5f);
    K.wander = slider(params, IC_WANDER) * 0.01f;

    const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
    auto targetAt = [&](double seconds, float& x, float& y) {
        PF_ParamDef ck;
        AEFX_CLR_STRUCT(ck);
        const A_long when = (A_long)std::floor(seconds * scale + 0.5);
        if (PF_CHECKOUT_PARAM(in_data, IC_TARGET, when, step, in_data->time_scale, &ck) == PF_Err_NONE) {
            x = (float)FIX_2_FLOAT(ck.u.td.x_value);
            y = (float)FIX_2_FLOAT(ck.u.td.y_value);
            PF_CHECKIN_PARAM(in_data, &ck);
        }
    };

    ItcVolley V[2];
    const int n = itcVolleys(P, K, targetAt, V);
    itcRenderVolleys(P, V, n, (src.w > 0 && src.h > 0 && src.base) ? &src : nullptr, dst);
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
