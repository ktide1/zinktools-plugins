/*
 * ZT Clash Storm -- two fighters trading blows too fast to see, as a manga panel that moves.
 *
 * Put Fighter A and Fighter B on the two characters. The space between and
 * around them fills with fat brush crescents, wind lines, thorny barbs, hatch
 * patches, black sparks, shards and white jagged bursts where the blows land,
 * redrawn on a hold clock so it snaps like limited animation. Keyframe Fury
 * 0 -> 100 -> 0 to bring the exchange in and out; everything else is a look.
 *
 * WHY IT IS NOT ZT SLASH BURST OR ZT PUNCH BARRAGE. Slash Burst fires straight
 * glowing blades from one point. Punch Barrage flies copies of a fist layer at
 * a 3D target. This one draws the EXCHANGE itself in ink: arcs that wrap both
 * fighters, each with its own swing, contact burst and debris, hundreds of
 * them over a shot, with no layer to supply and nothing to mask.
 *
 * Renderer: ZTFX_ClashStorm.h, shared with tests/clashstorm_preview.cpp.
 * Stateless: any frame renders alone.
 */

#include "ZTFX_Common.h"
#include "ZTFX_ClashStorm.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    CS_INPUT = 0,
    CS_FURY,
    CS_A,
    CS_B,
    CS_SIZE,
    CS_DENSITY,
    CS_LIFE,
    CS_DRAWNFPS,
    CS_T_BRUSH,
    CS_THICK,
    CS_SWEEP,
    CS_SQUASH,
    CS_STRAIGHT,
    CS_SPLIT,
    CS_END_BRUSH,
    CS_T_DETAIL,
    CS_BARBS,
    CS_WIND,
    CS_FLASH,
    CS_FLECKS,
    CS_BOIL,
    CS_END_DETAIL,
    CS_T_INK,
    CS_STYLE,
    CS_INK,
    CS_CORE,
    CS_WASH,
    CS_COMPOSITE,
    CS_END_INK,
    CS_SEED,
    CS_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Clash Storm v%d.%d\rA manga exchange of blows between two points: brush "
               "crescents, wind lines, barbs, sparks and contact bursts, redrawn on holds.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;                 // must match Glo
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;   // must match Glo2
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Fury", 0, 100, 0, 100, 100, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_FURY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Fighter A", 38, 50, 0, CS_A);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Fighter B", 62, 50, 0, CS_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Storm Size", 5, 400, 10, 150, 70, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Slashes On Screen", 1, 80, 1, 40, 16, PF_Precision_INTEGER, 0, 0, CS_DENSITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Slash Life (frames)", 1, 48, 2, 16, 6, PF_Precision_INTEGER, 0, 0, CS_LIFE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Drawn FPS", 2, 120, 4, 30, 12, PF_Precision_INTEGER, 0, 0, CS_DRAWNFPS);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Brush", 0, CS_T_BRUSH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Brush Thickness", 5, 400, 20, 250, 100, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_THICK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Arc Sweep (deg)", 20, 340, 40, 300, 170, PF_Precision_INTEGER, 0, 0, CS_SWEEP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Arc Squash", 0, 100, 0, 100, 55, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_SQUASH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Straight Cuts", 0, 100, 0, 100, 25, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_STRAIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Split Highlights", 0, 100, 0, 100, 60, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_SPLIT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CS_END_BRUSH);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Detail", 0, CS_T_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Barbs", 0, 100, 0, 100, 60, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_BARBS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wind Lines", 0, 100, 0, 100, 60, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_WIND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Contact Bursts", 0, 100, 0, 100, 70, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_FLASH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Sparks And Shards", 0, 100, 0, 100, 50, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_FLECKS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Boil", 0, 100, 0, 100, 35, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_BOIL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CS_END_DETAIL);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Ink", 0, CS_T_INK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 2, 1, "Black Ink On Paper|White Ink On Black", CS_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Ink Colour", 0, 0, 0, CS_INK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Paper Colour", 255, 255, 255, CS_CORE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Paper Wash", 0, 100, 0, 100, 40, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_WASH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, 1, "Over Input|Storm Only", CS_COMPOSITE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CS_END_INK);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, 0, 0, CS_SEED);

    out_data->num_params = CS_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[CS_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    const float dx = dsx(in_data), dy = dsy(in_data);
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step ? in_data->time_step : 1;

    clash::Params P;
    P.fury = f(CS_FURY) / 100.0f;
    P.ax = (float)FIX_2_FLOAT(params[CS_A]->u.td.x_value) * dx;
    P.ay = (float)FIX_2_FLOAT(params[CS_A]->u.td.y_value) * dy;
    P.bx = (float)FIX_2_FLOAT(params[CS_B]->u.td.x_value) * dx;
    P.by = (float)FIX_2_FLOAT(params[CS_B]->u.td.y_value) * dy;
    P.size = f(CS_SIZE) / 100.0f * (float)dst.h;
    P.unit = (float)dst.h / 1080.0f;
    P.density = f(CS_DENSITY);
    P.lifeFrames = f(CS_LIFE);
    P.fps = (float)ts / (float)step;
    P.drawnFps = f(CS_DRAWNFPS);
    P.thick = f(CS_THICK) / 100.0f;
    P.sweepDeg = f(CS_SWEEP);
    P.squash = f(CS_SQUASH) / 100.0f;
    P.straight = f(CS_STRAIGHT) / 100.0f;
    P.split = f(CS_SPLIT) / 100.0f;
    P.barbs = f(CS_BARBS) / 100.0f;
    P.wind = f(CS_WIND) / 100.0f;
    P.flash = f(CS_FLASH) / 100.0f;
    P.flecks = f(CS_FLECKS) / 100.0f;
    P.boil = f(CS_BOIL) / 100.0f;
    P.style = params[CS_STYLE]->u.pd.value;
    { const PF_Pixel c = params[CS_INK]->u.cd.value;
      P.ink[0] = c.red / 255.0f; P.ink[1] = c.green / 255.0f; P.ink[2] = c.blue / 255.0f; }
    { const PF_Pixel c = params[CS_CORE]->u.cd.value;
      P.core[0] = c.red / 255.0f; P.core[1] = c.green / 255.0f; P.core[2] = c.blue / 255.0f; }
    P.wash = f(CS_WASH) / 100.0f;
    P.composite = params[CS_COMPOSITE]->u.pd.value;
    P.seed = (uint32_t)f(CS_SEED) * 7919u + 1u;

    const double t = (double)in_data->current_time / (double)ts;
    if (!src.base) { src.w = 0; src.h = 0; }
    clash::render(src, dst, P, t);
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
