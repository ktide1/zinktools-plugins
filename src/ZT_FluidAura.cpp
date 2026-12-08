/*
 * ZT Fluid Aura -- an aura that really flows.
 *
 * Put it on a character layer that has alpha (a cut-out, a roto, a ZT Matte
 * precomp) or pick a Character Matte layer. A 2D fluid simulation (velocity,
 * heat, buoyancy, vorticity, pressure projection) is emitted from the edge of
 * the silhouette, so flame tongues peel off the body and curl upward, then
 * the heat field is DRAWN: cel bands with an ink line (Cel Flame, Dark,
 * Super) or a soft light ramp (Soft Ki, Electric, Holy).
 *
 * The opening is choreographed: a flash and radial flare, a shockwave ring
 * that runs out along the silhouette, flames that rush out on the burst and
 * then settle into steady flow. Close At lets the aura lift off and burn out.
 * Timing can instead follow a keyframed Power slider (an opening fires every
 * time Power rises from 0).
 *
 * WHY IT IS BUILT THIS WAY. After Effects renders frames in any order, so
 * nothing is stored between frames. Each render re-simulates the last 2.4 s
 * from rest (or from the opening), with all noise keyed to the frame number.
 * The fluid is driven and damped, so it forgets where it started well inside
 * that window: scrubbing, RAM preview and render farms all get the same frame.
 *
 * Renderer: ZTFX_FluidAura.h, shared with tests/fluidaura_preview.cpp and
 * tests/fluidaura_host_test.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_FluidAura.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    FA_INPUT = 0,
    FA_STYLE,
    FA_POWER,
    FA_T_FLAMES,
    FA_HEIGHT,
    FA_SPREAD,
    FA_TURB,
    FA_SWIRL,
    FA_WIND,
    FA_RISE,
    FA_BODY,
    FA_SOFT,
    FA_DETAIL,
    FA_ANIMON,
    FA_END_FLAMES,
    FA_T_OPEN,
    FA_TIMING,
    FA_OPENAT,
    FA_OPENLEN,
    FA_CLOSEAT,
    FA_CLOSELEN,
    FA_BURST,
    FA_RING,
    FA_FLARE,
    FA_END_OPEN,
    FA_T_LAYER,
    FA_LAYERING,
    FA_FRONT,
    FA_MATTE,
    FA_MATTEFROM,
    FA_END_LAYER,
    FA_T_COLOUR,
    FA_COLOURS,
    FA_CORE,
    FA_MID,
    FA_OUTER,
    FA_INK,
    FA_INKAMT,
    FA_END_COLOUR,
    FA_T_LIGHT,
    FA_GLOW,
    FA_GLOWSIZE,
    FA_RIM,
    FA_RIMW,
    FA_SPARKS,
    FA_END_LIGHT,
    FA_OUTPUT,
    FA_QUALITY,
    FA_SEED,
    FA_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Fluid Aura v%d.%d\rA fluid-simulated aura that peels off the character's "
               "silhouette, bursts open and settles into flowing flames. Scrub-safe.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: animates on its own. WIDE_TIME_INPUT: Keyframe Power
    // timing reads the Power slider at past frames. Must match PiPL Glo (6).
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_WIDE_TIME_INPUT;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;   // Glo2 134217728
    return PF_Err_NONE;
}

#define FA_PCT(NAME, MAXV, SMAX, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, 0, MAXV, 0, SMAX, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 6, 1, "Cel Flame|Soft Ki|Dark / Cursed|Electric|Holy|Super", FA_STYLE);
    FA_PCT("Power", 200, 200, 100, FA_POWER);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Flames", 0, FA_T_FLAMES);
    FA_PCT("Flame Height", 300, 250, 100, FA_HEIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spread", 2, 200, 4, 80, 22, PF_Precision_TENTHS, 0, 0, FA_SPREAD);
    FA_PCT("Turbulence", 300, 250, 100, FA_TURB);
    FA_PCT("Swirl", 300, 250, 100, FA_SWIRL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wind", -100, 100, -100, 100, 0, PF_Precision_INTEGER, 0, 0, FA_WIND);
    FA_PCT("Rise Speed", 300, 250, 100, FA_RISE);
    FA_PCT("Emit From Whole Body", 100, 100, 0, FA_BODY);
    FA_PCT("Edge Softness", 100, 100, 50, FA_SOFT);
    FA_PCT("Detail", 200, 200, 100, FA_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Animate On", 4, 1, "From Style|Ones (smooth)|Twos|Threes", FA_ANIMON);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(FA_END_FLAMES);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Opening", 0, FA_T_OPEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Timing", 3, 1, "Open At Time|Keyframe Power|Always On", FA_TIMING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Open At (sec)", -3600, 3600, 0, 10, 0, PF_Precision_HUNDREDTHS, 0, 0, FA_OPENAT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Open Length (sec)", 0.1, 10, 0.2, 3, 1, PF_Precision_HUNDREDTHS, 0, 0, FA_OPENLEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Close At (sec, 0 = never)", 0, 3600, 0, 20, 0, PF_Precision_HUNDREDTHS, 0, 0, FA_CLOSEAT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Close Length (sec)", 0.05, 10, 0.1, 3, 0.8, PF_Precision_HUNDREDTHS, 0, 0, FA_CLOSELEN);
    FA_PCT("Burst", 200, 200, 100, FA_BURST);
    FA_PCT("Shockwave Ring", 200, 200, 100, FA_RING);
    FA_PCT("Flare", 200, 200, 100, FA_FLARE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(FA_END_OPEN);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Layering", 0, FA_T_LAYER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Layering", 3, 1, "Behind + Front Wisps|Behind Only|In Front", FA_LAYERING);
    FA_PCT("Front Wisps", 100, 100, 35, FA_FRONT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Character Matte", PF_LayerDefault_NONE, FA_MATTE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Matte From", 2, 1, "Alpha|Luma", FA_MATTEFROM);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(FA_END_LAYER);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Colour", 0, FA_T_COLOUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Colours", 2, 1, "From Style|Custom", FA_COLOURS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Core Colour", 255, 247, 189, FA_CORE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Mid Colour", 255, 153, 26, FA_MID);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Outer Colour", 230, 51, 13, FA_OUTER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Line Colour", 64, 8, 5, FA_INK);
    FA_PCT("Line Width", 300, 200, 100, FA_INKAMT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(FA_END_COLOUR);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Light", 0, FA_T_LIGHT);
    FA_PCT("Glow", 300, 200, 100, FA_GLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glow Size", 1, 600, 5, 200, 60, PF_Precision_TENTHS, 0, 0, FA_GLOWSIZE);
    FA_PCT("Rim Light", 300, 200, 100, FA_RIM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Rim Width", 1, 200, 2, 60, 14, PF_Precision_TENTHS, 0, 0, FA_RIMW);
    FA_PCT("Sparks", 300, 200, 100, FA_SPARKS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(FA_END_LIGHT);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Output", 6, 1, "Composite|Aura Only|Glow Only|Rim Light Only|Sparks Only|Heat Matte", FA_OUTPUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Sim Detail", 3, 2, "Fast (128)|Standard (192)|Fine (256)", FA_QUALITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, 0, 0, FA_SEED);

    out_data->num_params = FA_NUM_PARAMS;
    return PF_Err_NONE;
}

static void col3(PF_ParamDef* p, float* d) {
    const PF_Pixel c = p->u.cd.value;
    d[0] = c.red / 255.0f; d[1] = c.green / 255.0f; d[2] = c.blue / 255.0f;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[FA_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base) { src.w = 0; src.h = 0; }

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    const float ds = dsy(in_data);
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    const float fps = (float)ts / (float)step;

    faura::Params P;
    P.style = params[FA_STYLE]->u.pd.value;
    P.power = f(FA_POWER) / 100.0f;
    P.height = f(FA_HEIGHT) / 100.0f;
    P.spread = f(FA_SPREAD);
    P.turbulence = f(FA_TURB) / 100.0f;
    P.swirl = f(FA_SWIRL) / 100.0f;
    P.wind = f(FA_WIND) / 100.0f;
    P.rise = std::max(0.05f, f(FA_RISE) / 100.0f);
    P.bodyEmit = f(FA_BODY) / 100.0f;
    P.softness = f(FA_SOFT) / 100.0f;
    P.detail = f(FA_DETAIL) / 100.0f;
    P.animateOn = params[FA_ANIMON]->u.pd.value - 1;   // 0 = from style
    P.timing = params[FA_TIMING]->u.pd.value;
    P.openAt = f(FA_OPENAT);
    P.openLen = f(FA_OPENLEN);
    P.closeAt = f(FA_CLOSEAT);
    P.closeLen = f(FA_CLOSELEN);
    P.burst = f(FA_BURST) / 100.0f;
    P.ring = f(FA_RING) / 100.0f;
    P.flare = f(FA_FLARE) / 100.0f;
    P.layering = params[FA_LAYERING]->u.pd.value;
    P.frontWisps = f(FA_FRONT) / 100.0f;
    P.matteFrom = params[FA_MATTEFROM]->u.pd.value;
    P.customColours = params[FA_COLOURS]->u.pd.value == 2;
    col3(params[FA_CORE], P.core);
    col3(params[FA_MID], P.mid);
    col3(params[FA_OUTER], P.outer);
    col3(params[FA_INK], P.ink);
    P.inkAmt = f(FA_INKAMT) / 100.0f;
    P.glow = f(FA_GLOW) / 100.0f;
    P.glowSize = f(FA_GLOWSIZE);
    P.rim = f(FA_RIM) / 100.0f;
    P.rimWidth = f(FA_RIMW);
    P.sparks = f(FA_SPARKS) / 100.0f;
    P.output = params[FA_OUTPUT]->u.pd.value;
    const int q = params[FA_QUALITY]->u.pd.value;
    P.simRes = q == 1 ? 128 : (q == 3 ? 256 : 192);
    P.seed = (uint32_t)f(FA_SEED) * 7919u + 1u;
    // px @1080 of the layer -> output px (Half/Third/Quarter included)
    (void)ds;
    P.unit = (float)dst.h / 1080.0f;

    Img matte;
    const Img* mp = nullptr;
    PF_LayerDef* mld = &params[FA_MATTE]->u.ld;
    if (mld && mld->data && mld->width > 0 && mld->height > 0) { matte.init(mld); mp = &matte; }

    // Keyframe Power: read the slider at past frames
    std::function<float(double)> power;
    if (P.timing == faura::TM_POWER) {
        power = [&](double tSec) -> float {
            PF_ParamDef pd;
            AEFX_CLR_STRUCT(pd);
            const A_long t = (A_long)std::llround(tSec * (double)ts);
            PF_Err e = PF_CHECKOUT_PARAM(in_data, FA_POWER, t, step, ts, &pd);
            float v = P.power;
            if (!e) {
                v = (float)pd.u.fs_d.value / 100.0f;
                PF_CHECKIN_PARAM(in_data, &pd);
            }
            return v;
        };
    }

    const double t = (double)in_data->current_time / (double)ts;
    faura::render(src, mp, dst, P, t, fps, power);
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
