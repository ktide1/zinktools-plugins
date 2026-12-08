/*
 * ZT Cursed Energy -- the anime cursed-energy aura that hugs whatever it wraps.
 *
 * Put it on a character layer with alpha (a cut-out, a roto, a ZT Matte
 * precomp) or pick a Character Matte layer. Pick a Style (Ink Tendrils,
 * Ink-Outlined Flame, Glow Aura, Miasma Blob, Glow + Ink Loops) and a Focus:
 * Full Body, Upper Body, Hand / Fist (Point A + Focus Radius), Arm or
 * Weapon / Blade (Point B -> Point A). A 2D fluid sim emits from the edge of
 * the focused shape, so the aura wraps it and its tongues rise, curl and
 * burn out along the flow; the layer's own motion blows it back (Trail
 * Motion), and it is drawn on 2s/3s.
 *
 * Renderer: ZTFX_CursedEnergy.h, shared with tests/cursedenergy_preview.cpp
 * and tests/cursedenergy_host_test.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_CursedEnergy.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    CE_INPUT = 0,
    CE_STYLE,
    CE_COLOURS,
    CE_CUSTOM,
    CE_INTENSITY,
    CE_SIZE,
    CE_T_FOCUS,
    CE_FOCUS,
    CE_POINT_A,
    CE_POINT_B,
    CE_RADIUS,
    CE_END_FOCUS,
    CE_T_MOTION,
    CE_DRIVE,
    CE_PROGRESS,
    CE_SPAN,
    CE_ANIMON,
    CE_BOIL,
    CE_SPEED,
    CE_FLOWDIR,
    CE_FLOWANGLE,
    CE_STREAM,
    CE_TRAIL,
    CE_ORBIT,
    CE_END_MOTION,
    CE_T_LOOK,
    CE_FILL,
    CE_INK,
    CE_GLOW,
    CE_TENDRILS,
    CE_TENDRILW,
    CE_TINT,
    CE_END_LOOK,
    CE_T_LAYER,
    CE_FRONT,
    CE_MATTE,
    CE_MATTEFROM,
    CE_END_LAYER,
    CE_OUTPUT,
    CE_SEED,
    CE_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Cursed Energy v%d.%d\rAnime cursed-energy aura that hugs and morphs to the shape it wraps: "
               "a fist, an arm, a blade, the upper body or the whole figure. Ink tendrils, ink-outlined flame, "
               "glow aura, miasma.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION, STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: boils on its own. WIDE_TIME_INPUT: Trail Motion reads the
    // layer one frame earlier. Must match PiPL Glo (6).
    out_data->out_flags = PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_WIDE_TIME_INPUT;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;   // Glo2 134217728
    return PF_Err_NONE;
}

#define CE_PCT(NAME, MINV, MAXV, SMAX, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, MINV, MAXV, MINV, SMAX, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 5, 3, "Ink Tendrils|Ink-Outlined Flame|Glow Aura|Miasma Blob|Glow + Ink Loops", CE_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Colours", 10, 1,
                 "From Style|Cursed Teal|Cursed Pink|Miasma Purple|Crimson|Black Ink|Gold|Toxic Green|Spirit Blue|Custom",
                 CE_COLOURS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Custom Colour", 64, 242, 217, CE_CUSTOM);
    CE_PCT("Intensity", 0, 200, 200, 100, CE_INTENSITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Aura Size", 5, 800, 10, 400, 120, PF_Precision_INTEGER, 0, 0, CE_SIZE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Focus", 0, CE_T_FOCUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Focus", 5, 1, "Full Body|Upper Body|Hand / Fist|Arm|Weapon / Blade", CE_FOCUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Point A (Hand / Tip)", 30, 50, 0, CE_POINT_A);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Point B (Shoulder / Hilt)", 50, 45, 0, CE_POINT_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Focus Radius", 5, 1000, 10, 400, 110, PF_Precision_INTEGER, 0, 0, CE_RADIUS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CE_END_FOCUS);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Motion", 0, CE_T_MOTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Drive", 2, 1, "Layer Time|Progress", CE_DRIVE);
    CE_PCT("Progress", 0, 100, 100, 0, CE_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress Span (sec)", 0.1, 60, 0.5, 20, 4, PF_Precision_TENTHS, 0, 0, CE_SPAN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Animate On", 5, 1, "From Style|Ones (smooth)|Twos|Threes|Fours", CE_ANIMON);
    CE_PCT("Boil", 0, 300, 200, 100, CE_BOIL);
    CE_PCT("Speed", 0, 400, 300, 100, CE_SPEED);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Flow Direction", 3, 1, "Rising|Along Arm / Blade|Custom Angle", CE_FLOWDIR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Flow Angle", 0, CE_FLOWANGLE);
    CE_PCT("Stream Length", 0, 400, 300, 100, CE_STREAM);
    CE_PCT("Trail Motion", 0, 300, 300, 100, CE_TRAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Orbit", -300, 300, -200, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, CE_ORBIT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CE_END_MOTION);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Look", 0, CE_T_LOOK);
    CE_PCT("Fill", 0, 200, 200, 100, CE_FILL);
    CE_PCT("Ink Outline", 0, 300, 300, 100, CE_INK);
    CE_PCT("Glow", 0, 300, 300, 100, CE_GLOW);
    CE_PCT("Tendrils", 0, 300, 300, 100, CE_TENDRILS);
    CE_PCT("Tendril Width", 10, 400, 300, 100, CE_TENDRILW);
    CE_PCT("Body Tint", 0, 300, 300, 100, CE_TINT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CE_END_LOOK);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Layering", 0, CE_T_LAYER);
    CE_PCT("In Front", 0, 250, 250, 100, CE_FRONT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Character Matte", PF_LayerDefault_NONE, CE_MATTE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Matte From", 2, 1, "Alpha|Luma", CE_MATTEFROM);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CE_END_LAYER);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Output", 5, 1, "Composite|Effect Only|Behind Pass|Front Pass|Aura Matte", CE_OUTPUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, 0, 0, CE_SEED);

    out_data->num_params = CE_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[CE_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base) { src.w = 0; src.h = 0; }

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    const float dx = dsx(in_data), dy = dsy(in_data);
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step ? in_data->time_step : 1;

    cenergy::Params P;
    P.style = params[CE_STYLE]->u.pd.value;
    P.colours = params[CE_COLOURS]->u.pd.value;
    {
        const PF_Pixel c = params[CE_CUSTOM]->u.cd.value;
        P.custom[0] = c.red / 255.0f; P.custom[1] = c.green / 255.0f; P.custom[2] = c.blue / 255.0f;
    }
    P.intensity = f(CE_INTENSITY) / 100.0f;
    P.size = f(CE_SIZE);
    P.focus = params[CE_FOCUS]->u.pd.value;
    P.ax = (float)FIX_2_FLOAT(params[CE_POINT_A]->u.td.x_value) * dx;
    P.ay = (float)FIX_2_FLOAT(params[CE_POINT_A]->u.td.y_value) * dy;
    P.bx = (float)FIX_2_FLOAT(params[CE_POINT_B]->u.td.x_value) * dx;
    P.by = (float)FIX_2_FLOAT(params[CE_POINT_B]->u.td.y_value) * dy;
    P.radius = f(CE_RADIUS);
    P.drive = params[CE_DRIVE]->u.pd.value;
    P.progress = f(CE_PROGRESS) / 100.0f;
    P.progressSpan = f(CE_SPAN);
    P.animateOn = params[CE_ANIMON]->u.pd.value - 1;   // 0 = from style
    P.boil = f(CE_BOIL) / 100.0f;
    P.speed = f(CE_SPEED) / 100.0f;
    P.flowDir = params[CE_FLOWDIR]->u.pd.value;
    P.flowAngle = (float)FIX_2_FLOAT(params[CE_FLOWANGLE]->u.ad.value);
    P.stream = f(CE_STREAM) / 100.0f;
    P.trail = f(CE_TRAIL) / 100.0f;
    P.orbit = f(CE_ORBIT) / 100.0f;
    P.fill = f(CE_FILL) / 100.0f;
    P.ink = f(CE_INK) / 100.0f;
    P.glow = f(CE_GLOW) / 100.0f;
    P.tendrils = f(CE_TENDRILS) / 100.0f;
    P.tendrilWidth = f(CE_TENDRILW) / 100.0f;
    P.bodyTint = f(CE_TINT) / 100.0f;
    P.front = f(CE_FRONT) / 100.0f;
    P.matteFrom = params[CE_MATTEFROM]->u.pd.value;
    P.output = params[CE_OUTPUT]->u.pd.value;
    P.seed = (uint32_t)f(CE_SEED) * 7919u + 1u;
    // px @1080 of the layer -> buffer px (Half/Third/Quarter included)
    P.unit = (float)dst.h / 1080.0f;

    DepthLease ml;
    acquireDepthLayer(in_data, params, CE_MATTE, ml);
    Img matte;
    const Img* mp = nullptr;
    if (ml.layer && ml.layer->data && ml.layer->width > 0 && ml.layer->height > 0) { matte.init(ml.layer); mp = &matte; }

    // Trail Motion: the shape source one frame earlier
    PF_ParamDef prevDef;
    AEFX_CLR_STRUCT(prevDef);
    bool prevOut = false;
    Img prev;
    const Img* pp = nullptr;
    if (P.trail > 0.0f && in_data->current_time >= step) {
        const int idx = mp ? CE_MATTE : CE_INPUT;
        if (PF_CHECKOUT_PARAM(in_data, idx, in_data->current_time - step, step, ts, &prevDef) == PF_Err_NONE) {
            prevOut = true;
            if (prevDef.u.ld.data && prevDef.u.ld.width > 0 && prevDef.u.ld.height > 0) {
                prev.init(&prevDef.u.ld);
                pp = &prev;   // sampled scaled to the buffer in the header
            }
        }
    }

    const double t = (double)in_data->current_time / (double)ts;
    cenergy::render(src, mp, pp, dst, P, t);

    if (prevOut) PF_CHECKIN_PARAM(in_data, &prevDef);
    releaseDepthLayer(in_data, ml);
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
