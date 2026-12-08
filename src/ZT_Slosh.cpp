/*
 * ZT Slosh -- liquid inside a drawn container, moved by the layer's own motion.
 *
 * Put it on a bottle, glass, flask, potion or tank. It finds the inside of the
 * drawing by itself, fills it to Fill Level, and then the liquid behaves: it
 * stays level when the layer tips, piles up against the back wall when the
 * layer is shoved, rocks back and forth and settles, with waves on the surface
 * while it is stirred up and bubbles rising through it. There is nothing to
 * mask and nothing to link: animate the layer (or its parent) and it reacts.
 *
 * WHY IT IS BUILT THIS WAY. Sloshing is a simulation, and After Effects must be
 * able to render any frame in any order, so nothing is stored between frames.
 * Every render re-runs the surface spring from rest over a window of past
 * frames, reading the layer's real world transform at each of them.
 *
 * Renderer: ZTFX_Slosh.h, shared with tests/slosh_preview.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Slosh.h"
#include "ZTFX_LayerMotionAE.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    SL_INPUT = 0,
    SL_FILL,
    SL_COLOUR,
    SL_SURFACE,
    SL_T_MOTION,
    SL_AMOUNT,
    SL_SPEED,
    SL_SETTLE,
    SL_WAVE,
    SL_RIPPLE,
    SL_TILT,
    SL_END_MOTION,
    SL_T_LOOK,
    SL_WALL,
    SL_BAND,
    SL_DEPTH,
    SL_GLINT,
    SL_BUBBLES,
    SL_LAYERING,
    SL_OPACITY,
    SL_SHOWINSIDE,
    SL_END_LOOK,
    SL_SEED,
    SL_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Slosh v%d.%d\rLiquid inside a drawn container: it stays level, sloshes "
               "when the layer moves, and settles. Scrub-safe.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;   // must match Glo
    out_data->out_flags2 = 0;                           // AEGP calls at render: not declared thread-safe
    
// Enable the validated native build variants of this renderer.
    out_data->out_flags2 |= PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

#define SL_PCT(NAME, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, 0, 100, 0, 100, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Fill Level", 0, 100, 0, 100, 55, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, SL_FILL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Liquid Colour", 51, 158, 235, SL_COLOUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Surface Colour", 178, 230, 255, SL_SURFACE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Motion", 0, SL_T_MOTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Slosh Amount", 0, 400, 0, 200, 100, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, SL_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Rocking Speed", 0.2, 8, 0.4, 4, 1.6, PF_Precision_HUNDREDTHS, 0, 0, SL_SPEED);
    SL_PCT("Settle", 25, SL_SETTLE);
    SL_PCT("Wave Height", 50, SL_WAVE);
    SL_PCT("Idle Ripple", 20, SL_RIPPLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Extra Tilt", 0, SL_TILT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SL_END_MOTION);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Look", 0, SL_T_LOOK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wall Thickness", 0, 200, 0, 40, 6, PF_Precision_TENTHS, 0, 0, SL_WALL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Surface Band", 0, 200, 0, 40, 10, PF_Precision_TENTHS, 0, 0, SL_BAND);
    SL_PCT("Depth Shade", 45, SL_DEPTH);
    SL_PCT("Glint", 35, SL_GLINT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Bubbles", 0, 64, 0, 40, 8, PF_Precision_INTEGER, 0, 0, SL_BUBBLES);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Liquid Layering", 3, 1, "Auto|Behind The Drawing|In Front Of The Drawing", SL_LAYERING);
    SL_PCT("Liquid Opacity (in front)", 85, SL_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Show Inside", 0, 0, SL_SHOWINSIDE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SL_END_LOOK);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, 0, 0, SL_SEED);

    out_data->num_params = SL_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[SL_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base) { src.w = 0; src.h = 0; }

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    const float ds = dsx(in_data);
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    const float fps = (float)ts / (float)step;

    slosh::Params P;
    P.fill = f(SL_FILL) / 100.0f;
    { const PF_Pixel c = params[SL_COLOUR]->u.cd.value;
      P.colour[0] = c.red / 255.0f; P.colour[1] = c.green / 255.0f; P.colour[2] = c.blue / 255.0f; }
    { const PF_Pixel c = params[SL_SURFACE]->u.cd.value;
      P.surface[0] = c.red / 255.0f; P.surface[1] = c.green / 255.0f; P.surface[2] = c.blue / 255.0f; }
    P.amount = f(SL_AMOUNT) / 100.0f;
    P.speedHz = f(SL_SPEED);
    P.settle = f(SL_SETTLE) / 100.0f;
    P.wave = f(SL_WAVE) / 100.0f;
    P.ripple = f(SL_RIPPLE) / 100.0f;
    P.manualTilt = (float)FIX_2_FLOAT(params[SL_TILT]->u.ad.value) * kPI / 180.0f;
    P.wall = f(SL_WALL) * ds;
    P.band = f(SL_BAND) * ds;
    P.depthShade = f(SL_DEPTH) / 100.0f;
    P.glint = f(SL_GLINT) / 100.0f;
    P.bubbles = (int)f(SL_BUBBLES);
    P.layering = params[SL_LAYERING]->u.pd.value;
    P.opacity = f(SL_OPACITY) / 100.0f;
    P.showInside = params[SL_SHOWINSIDE]->u.bd.value != 0;
    P.seed = (uint32_t)f(SL_SEED) * 7919u + 1u;
    P.unit = (float)dst.h / 1080.0f;

    // where the layer was over the last three seconds, oldest first
    const int win = std::max(3, std::min(96, (int)(fps * 3.0f + 0.5f)));
    std::vector<Xf2> hist((size_t)win);
    bool moving = false;
    if (P.fill > 0.0005f && P.amount > 0.0f) {
        LayerMotionAE lm(in_data);
        if (lm.ok) {
            moving = true;
            for (int k = 0; k < win && moving; ++k)
                moving = lm.at(in_data->current_time - (A_long)(win - 1 - k) * step, hist[(size_t)k]);
        }
    }
    slosh::State S;
    Xf2 cur;
    if (moving) {
        S = slosh::simulate(hist, 1.0f / fps, P, in_data->width * 0.5f, in_data->height * 0.5f,
                            (float)in_data->height);
        cur = hist.back();
    }
    const double t = (double)in_data->current_time / (double)ts;
    slosh::render(src, dst, P, S, cur, t);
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
