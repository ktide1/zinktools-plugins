/*
 * ZT Hang -- a drawing strung between two pins: it sags, swings and settles.
 *
 * Put it on a chain, rope, necklace, power line, string of flags or banner
 * drawn out straight. The effect finds the drawing's long axis, pins its two
 * ends, and hangs it: it sags by Slack, swings when either pin or the whole
 * layer moves, lifts and drops in the wind, and settles. Hang Straight Down
 * makes whatever sits off the line (flags, pendants, washing) drop plumb
 * instead of staying square to the rope.
 *
 * WHY IT IS NOT ZT PHYSICS. Physics chains have one fixed root and a free tip.
 * This one is held at BOTH ends: the length between two moving pins is what
 * makes the sag, and the drawing is laid along the whole curve.
 *
 * Scrub-safe: every render re-runs the rope from rest over a window of past
 * frames, reading where the pins and the layer really were at each of them.
 * That is what PF_OutFlag_WIDE_TIME_INPUT is for.
 *
 * Renderer: ZTFX_Hang.h, shared with tests/hang_preview.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Hang.h"
#include "ZTFX_LayerMotionAE.h"
#include "ZTFX_License.h"

using namespace ztfx;
using hang::V2;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    HG_INPUT = 0,
    HG_SLACK,
    HG_AUTOPINS,
    HG_PIN_A,
    HG_PIN_B,
    HG_PLUMB,
    HG_T_SWING,
    HG_GRAVITY,
    HG_DRAG,
    HG_STIFF,
    HG_FOLLOW,
    HG_WIND,
    HG_WINDSPEED,
    HG_END_SWING,
    HG_DIRECTION,
    HG_MARGIN,
    HG_SEED,
    HG_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Hang v%d.%d\rA drawing strung between two pins: it sags, swings when the "
               "pins or the layer move, and settles. Scrub-safe.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY |
                           PF_OutFlag_I_EXPAND_BUFFER;   // 518, must match Glo
    out_data->out_flags2 = 0;
    
// Enable the validated native build variants of this renderer.
    out_data->out_flags2 |= PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

// How far the rope can reach past the layer, in output pixels. From the
// controls, never a fixed number: half the slackened length is the deepest a
// rope can sag, and the art's own thickness rides on top of that.
static int marginFor(PF_InData* in_data, PF_ParamDef* params[]) {
    const float ds = dsx(in_data);
    const float w = (float)params[HG_INPUT]->u.ld.width, h = (float)params[HG_INPUT]->u.ld.height;
    const float slack = (float)params[HG_SLACK]->u.fs_d.value / 100.0f;
    const float extra = (float)params[HG_MARGIN]->u.fs_d.value * ds;
    // Pins on the drawing's ends never get closer, so the sag is bounded by the
    // slack alone (about d * sqrt(3 * slack / 8)). Free pins can be brought
    // together, and then half the rope can hang straight down.
    const bool autoPins = params[HG_AUTOPINS]->u.bd.value != 0;
    float m = autoPins ? 0.70f * std::sqrt(std::max(0.0f, slack)) * std::max(w, h) + 0.25f * std::min(w, h)
                       : 0.55f * std::max(w, h) * (1.0f + slack) + 0.25f * std::min(w, h);
    m += extra;
    m = std::min(m, 2000.0f * std::max(0.25f, ds) + extra);
    return (int)std::ceil(std::max(0.0f, m));
}

static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef* output) {
    const int m = marginFor(in_data, params);
    out_data->width  = params[HG_INPUT]->u.ld.width  + 2 * m;
    out_data->height = params[HG_INPUT]->u.ld.height + 2 * m;
    out_data->origin.h = (A_short)m;
    out_data->origin.v = (A_short)m;
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Slack", 0, 300, 0, 100, 10, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, HG_SLACK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Pins On The Drawing's Ends", 1, 0, HG_AUTOPINS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Pin A", 10, 50, 0, HG_PIN_A);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Pin B", 90, 50, 0, HG_PIN_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hang Straight Down", 0, 100, 0, 100, 0, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, HG_PLUMB);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Swing", 0, HG_T_SWING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Gravity", 0, 400, 0, 200, 100, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, HG_GRAVITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Drag", 0, 100, 0, 100, 35, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, HG_DRAG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stiffness", 0, 100, 0, 100, 0, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, HG_STIFF);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Swing With Layer Motion", 1, 0, HG_FOLLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wind", 0, 300, 0, 100, 0, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, HG_WIND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wind Speed", 10, 500, 10, 300, 100, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, HG_WINDSPEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(HG_END_SWING);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Drawing Runs", 3, 1, "Auto|Across|Up And Down", HG_DIRECTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Extra Room", 0, 2000, 0, 500, 0, PF_Precision_INTEGER, 0, 0, HG_MARGIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, 0, 0, HG_SEED);

    out_data->num_params = HG_NUM_PARAMS;
    return PF_Err_NONE;
}

// One pin's position at an effect time, in full-resolution layer pixels.
static bool pinAt(PF_InData* in_data, int paramId, A_long time, A_long step, A_long ts, V2& out) {
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def);
    if (PF_CHECKOUT_PARAM(in_data, paramId, time, step, ts, &def) != PF_Err_NONE) return false;
    out.x = (float)FIX_2_FLOAT(def.u.td.x_value);
    out.y = (float)FIX_2_FLOAT(def.u.td.y_value);
    PF_CHECKIN_PARAM(in_data, &def);
    return out.x == out.x && out.y == out.y;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[HG_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    auto clear = [&]() {
        for (int y = 0; y < dst.h; ++y) {
            PF_Pixel* dp = dst.row(y);
            for (int x = 0; x < dst.w; ++x) { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; }
        }
    };
    if (!src.base || src.w <= 0 || src.h <= 0) { clear(); return PF_Err_NONE; }

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    const float dsX = dsx(in_data), dsY = dsy(in_data);
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    const float fps = (float)ts / (float)step;
    const int ox = in_data->output_origin_x, oy = in_data->output_origin_y;

    hang::Params P;
    P.slack = f(HG_SLACK) / 100.0f;
    P.gravity = f(HG_GRAVITY) / 100.0f;
    P.drag = f(HG_DRAG) / 100.0f;
    P.stiffness = f(HG_STIFF) / 100.0f;
    P.plumb = f(HG_PLUMB) / 100.0f;
    P.wind = f(HG_WIND) / 100.0f;
    P.windSpeed = f(HG_WINDSPEED) / 100.0f;
    P.direction = params[HG_DIRECTION]->u.pd.value;
    P.seed = (uint32_t)f(HG_SEED) * 7919u + 1u;
    const bool autoPins = params[HG_AUTOPINS]->u.bd.value != 0;
    const bool follow = params[HG_FOLLOW]->u.bd.value != 0;

    const hang::Art art = hang::findArt(src, P.direction);
    if (!art.ok) { clear(); return PF_Err_NONE; }

    // the drawing's own ends, in full-resolution layer pixels
    V2 endA, endB;
    endA.x = art.ax / dsX; endA.y = art.ay / dsY; endB.x = art.bx / dsX; endB.y = art.by / dsY;
    const float artLenFull = std::sqrt((endB.x - endA.x) * (endB.x - endA.x) + (endB.y - endA.y) * (endB.y - endA.y));

    // where the pins were, in world space, over the last three and a half seconds
    const int win = std::max(2, std::min(84, (int)(fps * 3.5f + 0.5f)));
    std::vector<V2> A((size_t)win), B((size_t)win);
    Xf2 cur;
    {
        LayerMotionAE lm(in_data);
        bool useLayer = follow && lm.ok;
        if (useLayer && !lm.at(in_data->current_time, cur)) { useLayer = false; cur = Xf2(); }
        for (int k = 0; k < win; ++k) {
            A_long tk = in_data->current_time - (A_long)(win - 1 - k) * step;
            if (tk < 0) tk = 0;
            V2 a = endA, b = endB;
            if (!autoPins) {
                if (!pinAt(in_data, HG_PIN_A, tk, step, ts, a)) a = endA;
                if (!pinAt(in_data, HG_PIN_B, tk, step, ts, b)) b = endB;
            }
            Xf2 m = cur;
            if (useLayer && !lm.at(tk, m)) m = cur;
            m.apply(a.x, a.y, A[(size_t)k].x, A[(size_t)k].y);
            m.apply(b.x, b.y, B[(size_t)k].x, B[(size_t)k].y);
        }
    }

    const float restWorld = artLenFull * (1.0f + P.slack) * cur.scale();
    const double t = (double)in_data->current_time / (double)ts;
    std::vector<V2> nodes;
    hang::simulate(A, B, 1.0f / fps, restWorld, P, t, nodes);

    // world -> this layer -> output pixels
    const Xf2 inv = cur.inverse();
    for (V2& n : nodes) {
        float lx, ly;
        inv.apply(n.x, n.y, lx, ly);
        n.x = lx * dsX + (float)ox;
        n.y = ly * dsY + (float)oy;
    }
    float downX, downY;
    inv.applyLin(0.0f, 1.0f, downX, downY);
    hang::render(src, dst, art, nodes, P.plumb, downX, downY);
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
            case PF_Cmd_FRAME_SETUP:  err = FrameSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
