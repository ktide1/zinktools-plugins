/*
 * ZT Black Slash Storm -- automated shape-layer slashes.
 *
 * Builds and animates the kind of clean closed vector slashes an animator would
 * build by hand from shape layers: a few tapered crescents placed by a Style,
 * each with a paper-coloured gap so overlaps read as stacked layers, a clipped
 * highlight, evenly spaced barbs and thin echo lines. Flat fills only.
 *
 * Same lane as ZT Anime Smoke, for cuts instead of smoke: pick a Style, set
 * Shape Layers, then shape them with Length / Thickness / Tip Taper / Curve /
 * Crescent and time them with Progress (or Auto Progress) and Layer Stagger.
 * A coherent wave bends the strokes on the Shape FPS hold clock.
 *
 * WHY IT IS NOT ZT CLASH STORM. Clash Storm is a random stream of hits between
 * two fighter points, with scattered sparks, shards, hatch and bursts, driven
 * by one Fury slider. This one scatters nothing: every shape comes from the
 * Style recipe in Shape Layers order, each stroke has its own shape controls,
 * and Variation (the only randomness) can be set to 0.
 *
 * Renderer: ZTFX_BlackSlashStorm.h, shared with tests/blackslashstorm_preview.cpp.
 * Stateless: any frame renders alone.
 */

#include "ZTFX_Common.h"
#include "ZTFX_BlackSlashStorm.h"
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
    CS_STYLE,
    CS_CENTER,
    CS_SCALE,
    CS_ROTATION,
    CS_LAYERS,
    CS_PROGRESS,
    CS_AUTO,
    CS_LOOP,
    CS_STAGGER,
    CS_T_SHAPE,
    CS_LENGTH,
    CS_THICK,
    CS_TAPER,
    CS_CURVE,
    CS_SCURVE,
    CS_CRESCENT,
    CS_SPREAD,
    CS_SPACING,
    CS_VARIATION,
    CS_END_SHAPE,
    CS_T_DETAIL,
    CS_BARBS,
    CS_BARBSIZE,
    CS_ECHOES,
    CS_ECHOSPACING,
    CS_HIGHLIGHT,
    CS_GAP,
    CS_END_DETAIL,
    CS_T_WAVE,
    CS_WAVETYPE,
    CS_WAVEHEIGHT,
    CS_WAVEWIDTH,
    CS_WAVESPEED,
    CS_END_WAVE,
    CS_T_INK,
    CS_INK,
    CS_PAPER,
    CS_WASH,
    CS_SHAPEFPS,
    CS_COMPOSITE,
    CS_END_INK,
    CS_SEED,
    CS_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Black Slash Storm v%d.%d\rAutomated shape-layer slashes: clean tapered "
               "crescents placed by a Style, with barbs, echo lines, highlights and waves.",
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

#define CS_PCT(NAME, LO, HI, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, LO, HI, LO, HI, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 8, 1,
                 "Cross Exchange|Orbit Ring|Fan Flurry|Parallel Barrage|"
                 "Spiral Arms|S-Curve Pass|Crescent Stack|Starburst", CS_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Center", 50, 50, 0, CS_CENTER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Scale", 2, 500, 5, 200, 55, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_SCALE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Rotation", 0, CS_ROTATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Shape Layers", 1, 12, 1, 12, 4, PF_Precision_INTEGER, 0, 0, CS_LAYERS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress", 0, 100, 0, 100, 50, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, CS_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Auto Progress", 1, 0, CS_AUTO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Slash Duration (s)", 0.05, 30, 0.1, 3, 0.55, PF_Precision_HUNDREDTHS, 0, 0, CS_LOOP);
    CS_PCT("Layer Stagger", 0, 100, 60, CS_STAGGER);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Shape", 0, CS_T_SHAPE);
    CS_PCT("Slash Length", 10, 400, 100, CS_LENGTH);
    CS_PCT("Thickness", 5, 500, 100, CS_THICK);
    CS_PCT("Tip Taper", 0, 100, 70, CS_TAPER);
    CS_PCT("Curve", -300, 300, 100, CS_CURVE);
    CS_PCT("S Curve", -100, 100, 0, CS_SCURVE);
    CS_PCT("Crescent", 0, 100, 50, CS_CRESCENT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spread (deg)", 0, 360, 0, 180, 60, PF_Precision_INTEGER, 0, 0, CS_SPREAD);
    CS_PCT("Layer Spacing", 0, 400, 100, CS_SPACING);
    CS_PCT("Variation", 0, 100, 20, CS_VARIATION);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CS_END_SHAPE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Detail", 0, CS_T_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Barbs", 0, 12, 0, 12, 2, PF_Precision_INTEGER, 0, 0, CS_BARBS);
    CS_PCT("Barb Size", 10, 400, 100, CS_BARBSIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Echo Lines", 0, 6, 0, 6, 1, PF_Precision_INTEGER, 0, 0, CS_ECHOES);
    CS_PCT("Echo Spacing", 10, 400, 100, CS_ECHOSPACING);
    CS_PCT("Highlight", 0, 100, 50, CS_HIGHLIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Layer Gap", 0, 60, 0, 20, 3, PF_Precision_TENTHS, 0, 0, CS_GAP);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CS_END_DETAIL);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Wave", 0, CS_T_WAVE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Wave Type", 5, 2, "None|Sine|Triangle|Crest|Semicircle", CS_WAVETYPE);
    CS_PCT("Wave Height", 0, 400, 25, CS_WAVEHEIGHT);
    CS_PCT("Wave Width", 10, 400, 100, CS_WAVEWIDTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wave Speed", -10, 10, -4, 4, 1, PF_Precision_HUNDREDTHS, 0, 0, CS_WAVESPEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CS_END_WAVE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Ink", 0, CS_T_INK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Slash Fill", 0, 0, 0, CS_INK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Highlight And Gap Fill", 255, 255, 255, CS_PAPER);
    CS_PCT("Paper Wash", 0, 100, 0, CS_WASH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Shape FPS", 5, 3, "Comp (smooth)|24|12|8|6", CS_SHAPEFPS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 3, 1, "Over Input|Slashes Only|Debug Shapes", CS_COMPOSITE);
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
    if (!src.base) { src.w = 0; src.h = 0; }

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    const float dx = dsx(in_data), dy = dsy(in_data);
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step ? in_data->time_step : 1;

    bslash::Params P;
    P.style = params[CS_STYLE]->u.pd.value;
    P.cx = (float)FIX_2_FLOAT(params[CS_CENTER]->u.td.x_value) * dx;
    P.cy = (float)FIX_2_FLOAT(params[CS_CENTER]->u.td.y_value) * dy;
    P.scale = f(CS_SCALE) / 100.0f * (float)dst.h;
    P.unit = (float)dst.h / 1080.0f;
    P.rotation = (float)FIX_2_FLOAT(params[CS_ROTATION]->u.ad.value) * kPI / 180.0f;
    P.layers = (int)(f(CS_LAYERS) + 0.5f);
    P.progress = f(CS_PROGRESS) / 100.0f;
    P.autoProgress = params[CS_AUTO]->u.bd.value != 0;
    P.loopSec = f(CS_LOOP);
    P.stagger = f(CS_STAGGER) / 100.0f;
    P.length = f(CS_LENGTH) / 100.0f;
    P.thick = f(CS_THICK) / 100.0f;
    P.taper = f(CS_TAPER) / 100.0f;
    P.curve = f(CS_CURVE) / 100.0f;
    P.sCurve = f(CS_SCURVE) / 100.0f;
    P.crescent = f(CS_CRESCENT) / 100.0f;
    P.spreadDeg = f(CS_SPREAD);
    P.spacing = f(CS_SPACING) / 100.0f;
    P.variation = f(CS_VARIATION) / 100.0f;
    P.barbs = (int)(f(CS_BARBS) + 0.5f);
    P.barbSize = f(CS_BARBSIZE) / 100.0f;
    P.echoes = (int)(f(CS_ECHOES) + 0.5f);
    P.echoSpacing = f(CS_ECHOSPACING) / 100.0f;
    P.highlight = f(CS_HIGHLIGHT) / 100.0f;
    P.gap = f(CS_GAP) * dx;
    P.wave = params[CS_WAVETYPE]->u.pd.value;
    P.waveHeight = f(CS_WAVEHEIGHT) / 100.0f;
    P.waveWidth = f(CS_WAVEWIDTH) / 100.0f;
    P.waveSpeed = f(CS_WAVESPEED);
    { const PF_Pixel c = params[CS_INK]->u.cd.value;
      P.ink[0] = c.red / 255.0f; P.ink[1] = c.green / 255.0f; P.ink[2] = c.blue / 255.0f; }
    { const PF_Pixel c = params[CS_PAPER]->u.cd.value;
      P.paper[0] = c.red / 255.0f; P.paper[1] = c.green / 255.0f; P.paper[2] = c.blue / 255.0f; }
    P.wash = f(CS_WASH) / 100.0f;
    static const float kFps[6] = { 0.0f, 0.0f, 24.0f, 12.0f, 8.0f, 6.0f };
    const int sf = params[CS_SHAPEFPS]->u.pd.value;
    P.shapeFps = (sf >= 1 && sf <= 5) ? kFps[sf] : 12.0f;
    P.fps = (float)ts / (float)step;
    P.composite = params[CS_COMPOSITE]->u.pd.value;
    P.seed = (uint32_t)f(CS_SEED) * 7919u + 1u;

    const double t = (double)in_data->current_time / (double)ts;
    bslash::render(src, dst, P, t);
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
