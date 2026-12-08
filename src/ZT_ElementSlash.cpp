/*
 * ZT Element Slash -- an elemental sword slash, drawn as a swept 3D ribbon.
 *
 * Pick an Element (Water, Fire, Wind, Lightning, Ice, Light, Dark, Blood, Ink,
 * Petal), a Look (2D Cel for crisp held sakuga drawings, Real for refracting,
 * glowing, photographic passes) and a Shape (Arc, Crescent, Thrust, Spin,
 * X-Cross, a Two-Point path or the trail of a followed point). The blade cuts
 * along the path with a thin razor core; behind it a layered wake of sheets
 * grows, curls and peels, throws droplets / embers / shards, and dissolves.
 *
 * Timing: Auto runs one slash from Start Time over Duration (anticipation,
 * strike, linger, dissipate); Progress lets you keyframe it yourself.
 * Output picks one pass (core, body, spray, glow) for compositing in stages.
 *
 * Renderer: ZTFX_ElementSlash.h, shared with tests/elementslash_preview.cpp.
 * Stateless: any frame renders alone (Follow Point reads the point's own
 * keyframes at earlier times, so it never needs a cache).
 */

#include "ZTFX_Common.h"
#include "ZTFX_ElementSlash.h"
#include "ZTFX_License.h"

#include <cmath>
#include <vector>

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    ES_INPUT = 0,
    ES_ELEMENT,
    ES_LOOK,
    ES_SHAPE,
    ES_T_TIMING,
    ES_TIMING,
    ES_START,
    ES_DURATION,
    ES_PROGRESS,
    ES_LINGER,
    ES_HOLD,
    ES_END_TIMING,
    ES_T_PATH,
    ES_POSITION,
    ES_SIZE,
    ES_ANGLE,
    ES_SPAN,
    ES_TILT,
    ES_DEPTH,
    ES_POINT_A,
    ES_POINT_B,
    ES_BEND,
    ES_FOLLOW,
    ES_TRAIL,
    ES_END_PATH,
    ES_T_BODY,
    ES_SHEET,
    ES_CORE,
    ES_SIDE,
    ES_LAYERS,
    ES_CURLS,
    ES_DROPS,
    ES_MIST,
    ES_IMPACT,
    ES_SPEED,
    ES_GLOW,
    ES_DETAIL,
    ES_END_BODY,
    ES_T_COLOR,
    ES_TINT,
    ES_TINTAMT,
    ES_EXPOSURE,
    ES_REFRACT,
    ES_OUTPUT,
    ES_COMPOSITE,
    ES_USECAM,
    ES_OPACITY,
    ES_END_COLOR,
    ES_SEED,
    ES_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Element Slash v%d.%d\rElemental sword slashes: water, fire, wind, lightning, "
               "ice, light, dark, blood, ink and petals, as 2D cel or real passes.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // must match Glo (6) / Glo2 (134217730) in gen_pipl.ps1
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING | PF_OutFlag2_I_USE_3D_CAMERA;
    return PF_Err_NONE;
}

#define ES_PCT(NAME, LO, HI, SLO, SHI, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, LO, HI, SLO, SHI, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)
#define ES_NUM(NAME, LO, HI, SLO, SHI, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, LO, HI, SLO, SHI, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Element", 10, 1,
                 "Water|Fire|Wind|Lightning|Ice|Light|Dark|Blood|Ink|Petal", ES_ELEMENT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Look", 2, 1, "2D Cel|Real", ES_LOOK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Shape", 7, 1,
                 "Arc|Crescent|Thrust|Spin|X-Cross|Two-Point Path|Follow Point", ES_SHAPE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Timing", 0, ES_T_TIMING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Timing Mode", 2, 1, "Auto (Start + Duration)|Progress", ES_TIMING);
    ES_NUM("Start Time (s)", -3600, 3600, 0, 10, 0, PF_Precision_HUNDREDTHS, ES_START);
    ES_NUM("Duration (s)", 0.1, 30, 0.2, 3, 0.8, PF_Precision_HUNDREDTHS, ES_DURATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress", 0, 100, 0, 100, 40, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, ES_PROGRESS);
    ES_PCT("Linger", 0, 100, 0, 100, 40, ES_LINGER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Cel Drawings", 4, 2, "On 1s (24)|On 2s (12)|On 3s (8)|Every Comp Frame", ES_HOLD);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(ES_END_TIMING);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Path", 0, ES_T_PATH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Position", 50, 66, 0, ES_POSITION);
    ES_NUM("Size", 10, 4000, 50, 1200, 420, PF_Precision_INTEGER, ES_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Angle", 0, ES_ANGLE);
    ES_NUM("Arc Span (deg)", 20, 340, 40, 300, 150, PF_Precision_INTEGER, ES_SPAN);
    ES_NUM("Tilt (deg)", -89, 89, -80, 80, 0, PF_Precision_INTEGER, ES_TILT);
    ES_NUM("Depth", -5000, 5000, -1000, 1000, 0, PF_Precision_INTEGER, ES_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Point A", 18, 78, 0, ES_POINT_A);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Point B", 84, 28, 0, ES_POINT_B);
    ES_PCT("Bend", -100, 100, -100, 100, 25, ES_BEND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Follow Point", 50, 50, 0, ES_FOLLOW);
    ES_NUM("Follow Trail (s)", 0.05, 2, 0.05, 1, 0.33, PF_Precision_HUNDREDTHS, ES_TRAIL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(ES_END_PATH);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Body", 0, ES_T_BODY);
    ES_NUM("Sheet Width", 0, 1500, 0, 600, 190, PF_Precision_INTEGER, ES_SHEET);
    ES_NUM("Core Width", 0, 200, 0, 60, 10, PF_Precision_TENTHS, ES_CORE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Wake Side", 3, 1, "Outside|Inside|Both", ES_SIDE);
    ES_NUM("Sheet Layers", 1, 6, 1, 6, 4, PF_Precision_INTEGER, ES_LAYERS);
    ES_PCT("Curls", 0, 300, 0, 200, 100, ES_CURLS);
    ES_PCT("Droplets", 0, 300, 0, 200, 100, ES_DROPS);
    ES_PCT("Mist / Spray", 0, 300, 0, 200, 100, ES_MIST);
    ES_PCT("Impact Burst", 0, 300, 0, 200, 100, ES_IMPACT);
    ES_PCT("Speed Lines", 0, 300, 0, 200, 100, ES_SPEED);
    ES_PCT("Glow", 0, 300, 0, 200, 100, ES_GLOW);
    ES_PCT("Detail", 0, 200, 0, 200, 100, ES_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(ES_END_BODY);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Color And Output", 0, ES_T_COLOR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Tint Color", 255, 255, 255, ES_TINT);
    ES_PCT("Tint Amount", 0, 100, 0, 100, 0, ES_TINTAMT);
    ES_NUM("Exposure (stops)", -4, 4, -3, 3, 0, PF_Precision_TENTHS, ES_EXPOSURE);
    ES_PCT("Refraction", 0, 300, 0, 200, 100, ES_REFRACT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Output", 5, 1, "All|Core Only|Body Only|Spray Only|Glow Only", ES_OUTPUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, 1, "Over Input|Effect Only", ES_COMPOSITE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, ES_USECAM);
    ES_PCT("Opacity", 0, 100, 0, 100, 100, ES_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(ES_END_COLOR);

    ES_NUM("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, ES_SEED);

    out_data->num_params = ES_NUM_PARAMS;
    return PF_Err_NONE;
}

// Trail of the Follow Point over the last `seconds`, oldest first, buffer px.
// Reads the point's own value at earlier times; every checkout is checked in.
static void readFollow(PF_InData* in_data, PF_ParamDef* params[], float seconds,
                       float dx, float dy, std::vector<float>& out) {
    out.clear();
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
    const double frame = (double)step / (double)ts;
    int n = (int)std::ceil(seconds / frame);
    n = n < 2 ? 2 : (n > 24 ? 24 : n);
    const double span = (double)seconds * ts;
    for (int i = n; i >= 1; --i) {
        const A_long t = in_data->current_time - (A_long)std::lround(span * i / n);
        PF_ParamDef pd;
        AEFX_CLR_STRUCT(pd);
        if (PF_CHECKOUT_PARAM(in_data, ES_FOLLOW, t, step, ts, &pd) == PF_Err_NONE) {
            out.push_back((float)FIX_2_FLOAT(pd.u.td.x_value) * dx);
            out.push_back((float)FIX_2_FLOAT(pd.u.td.y_value) * dy);
            PF_CHECKIN_PARAM(in_data, &pd);
        }
    }
    // the current value comes from params[] (always valid)
    out.push_back((float)FIX_2_FLOAT(params[ES_FOLLOW]->u.td.x_value) * dx);
    out.push_back((float)FIX_2_FLOAT(params[ES_FOLLOW]->u.td.y_value) * dy);
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[ES_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base) { src.w = 0; src.h = 0; }

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    auto pt = [&](int i, float& x, float& y, float dx, float dy) {
        x = (float)FIX_2_FLOAT(params[i]->u.td.x_value) * dx;
        y = (float)FIX_2_FLOAT(params[i]->u.td.y_value) * dy;
    };
    const float dx = dsx(in_data), dy = dsy(in_data);
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
    const float fps = (float)ts / (float)step;
    const float layerH = (float)(in_data->height > 0 ? in_data->height : dst.h);

    eslash::Params P;
    // one "px" = one pixel of a 1080-tall layer, in this buffer
    P.px = layerH * dy / 1080.0f;
    P.element = params[ES_ELEMENT]->u.pd.value - 1;
    P.look = params[ES_LOOK]->u.pd.value - 1;
    P.shape = params[ES_SHAPE]->u.pd.value - 1;
    P.output = params[ES_OUTPUT]->u.pd.value - 1;
    P.effectOnly = params[ES_COMPOSITE]->u.pd.value == 2;

    pt(ES_POSITION, P.cx, P.cy, dx, dy);
    P.z = f(ES_DEPTH) * P.px;
    P.size = f(ES_SIZE) * P.px;
    P.angleDeg = (float)FIX_2_FLOAT(params[ES_ANGLE]->u.ad.value);
    P.spanDeg = f(ES_SPAN);
    P.tiltDeg = f(ES_TILT);
    pt(ES_POINT_A, P.ax, P.ay, dx, dy);
    pt(ES_POINT_B, P.bx, P.by, dx, dy);
    P.bend = f(ES_BEND) / 100.0f;
    P.followSeconds = f(ES_TRAIL);

    const double now = (double)in_data->current_time / (double)ts;
    P.duration = f(ES_DURATION);
    if (params[ES_TIMING]->u.pd.value == 1) {
        P.progress = (float)((now - f(ES_START)) / (double)(P.duration > 0.05f ? P.duration : 0.05f));
    } else {
        P.progress = f(ES_PROGRESS) / 100.0f;
    }
    P.linger = f(ES_LINGER) / 100.0f;
    static const float kHold[5] = { 0, 24, 12, 8, 0 };
    const int hold = params[ES_HOLD]->u.pd.value;
    P.holdRate = (hold >= 1 && hold <= 3) ? kHold[hold] : fps;

    P.sheetWidth = f(ES_SHEET) * P.px;
    P.coreWidth = f(ES_CORE) * P.px;
    P.side = params[ES_SIDE]->u.pd.value - 1;
    P.layers = (int)(f(ES_LAYERS) + 0.5f);
    P.curls = f(ES_CURLS) / 100.0f;
    P.droplets = f(ES_DROPS) / 100.0f;
    P.mist = f(ES_MIST) / 100.0f;
    P.impact = f(ES_IMPACT) / 100.0f;
    P.speedLines = f(ES_SPEED) / 100.0f;
    P.glow = f(ES_GLOW) / 100.0f;
    P.detail = f(ES_DETAIL) / 100.0f;
    { const PF_Pixel c = params[ES_TINT]->u.cd.value;
      P.tint[0] = c.red / 255.0f; P.tint[1] = c.green / 255.0f; P.tint[2] = c.blue / 255.0f; }
    P.tintAmt = f(ES_TINTAMT) / 100.0f;
    P.exposure = std::exp2(f(ES_EXPOSURE));
    P.refraction = f(ES_REFRACT) / 100.0f;
    P.opacity = f(ES_OPACITY) / 100.0f;
    P.seed = (uint32_t)f(ES_SEED) * 7919u + 3u;

    P.cam = eslash::neutralCam(dst.w, dst.h, P.px);
    if (params[ES_USECAM]->u.bd.value) {
        // readCamAE scales the fallback focal by the downsample itself
        P.cam = readCamAE(in_data, (float)dst.w, (float)dst.h, 1778.0f * layerH / 1080.0f, true);
    }

    if (P.shape == eslash::SH_FOLLOW && P.progress > 0.0f && P.progress < 1.0f)
        readFollow(in_data, params, P.followSeconds, dx, dy, P.follow);

    eslash::render(src, dst, P);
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
