/*
 * ZT Sub Eraser -- removes burned-in subtitles (hardsubs) and corner logos /
 * watermarks from anime footage by rebuilding the pixels behind them.
 *
 * Put it on the footage layer. In Subtitles mode it finds the text lines by
 * itself inside the Search area (bright text with a dark outline, grouped into
 * lines of letters), widens the mask over the outline, and rebuilds:
 *   1. from nearby frames, where the camera or the subtitle moved and the
 *      background under the text was visible (Temporal Search);
 *   2. whatever is left, from the surrounding picture (Spatial Fill).
 * Box Region mode does the same for a fixed rectangle (logo, watermark, bug).
 * Pixels outside the mask and the Edge Blend ring are passed through exactly.
 *
 * Reading other frames: PF_CHECKOUT_PARAM on the input layer at neighbouring
 * times (WIDE_TIME_INPUT), fetched lazily nearest-first and always checked back
 * in. Nothing is cached between renders, so any frame renders on its own.
 *
 * Engine: ZTFX_SubEraser.h, shared with tests/suberaser_preview.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_SubEraser.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 1

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    SE_INPUT = 0,
    SE_MODE,            // 1
    SE_T_SEARCH,        // 2
    SE_AREA_TOP,        // 3
    SE_AREA_BOTTOM,     // 4
    SE_AREA_LEFT,       // 5
    SE_AREA_RIGHT,      // 6
    SE_TEXT_COLOUR,     // 7
    SE_CUSTOM_COLOUR,   // 8
    SE_TOLERANCE,       // 9
    SE_OUTLINE,         // 10
    SE_SENSITIVITY,     // 11
    SE_MIN_STROKE,      // 12
    SE_MAX_STROKE,      // 13
    SE_GROW,            // 14
    SE_END_SEARCH,      // 15
    SE_T_BOX,           // 16
    SE_BOX_CENTRE,      // 17
    SE_BOX_WIDTH,       // 18
    SE_BOX_HEIGHT,      // 19
    SE_BOX_FEATHER,     // 20
    SE_END_BOX,         // 21
    SE_T_REBUILD,       // 22
    SE_TEMPORAL,        // 23
    SE_SPATIAL,         // 24
    SE_PATCH,           // 25
    SE_RADIUS,          // 26
    SE_EDGE_BLEND,      // 27
    SE_GRAIN,           // 28
    SE_END_REBUILD,     // 29
    SE_VIEW,            // 30
    SE_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Sub Eraser v%d.%d\rRemoves burned-in subtitles and logos: finds the text, "
               "rebuilds the background from nearby frames, fills the rest from the picture.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY;   // must match Glo
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;                                                       // must match Glo2
    return PF_Err_NONE;
}

#define SE_FLOAT(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, DISP, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, DISP, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Mode", 3, 1, "Subtitles (auto-detect)|Box Region|Subtitles + Box", SE_MODE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Subtitle Search", 0, SE_T_SEARCH);
    SE_FLOAT("Area Top %", 0, 100, 0, 100, 68, PF_Precision_TENTHS, PF_ValueDisplayFlag_PERCENT, SE_AREA_TOP);
    SE_FLOAT("Area Bottom %", 0, 100, 0, 100, 98, PF_Precision_TENTHS, PF_ValueDisplayFlag_PERCENT, SE_AREA_BOTTOM);
    SE_FLOAT("Area Left %", 0, 100, 0, 100, 3, PF_Precision_TENTHS, PF_ValueDisplayFlag_PERCENT, SE_AREA_LEFT);
    SE_FLOAT("Area Right %", 0, 100, 0, 100, 97, PF_Precision_TENTHS, PF_ValueDisplayFlag_PERCENT, SE_AREA_RIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Text Colour", 4, 1, "White|Yellow|Any Bright|Custom", SE_TEXT_COLOUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Custom Colour", 255, 255, 255, SE_CUSTOM_COLOUR);
    SE_FLOAT("Colour Tolerance", 0, 100, 0, 100, 30, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, SE_TOLERANCE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Text Has Dark Outline", 1, 0, SE_OUTLINE);
    SE_FLOAT("Sensitivity", 0, 100, 0, 100, 50, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, SE_SENSITIVITY);
    SE_FLOAT("Min Stroke (px)", 0.5, 40, 0.5, 10, 2, PF_Precision_TENTHS, 0, SE_MIN_STROKE);
    SE_FLOAT("Max Stroke (px)", 1, 80, 2, 40, 14, PF_Precision_TENTHS, 0, SE_MAX_STROKE);
    SE_FLOAT("Grow Mask (px)", 0, 40, 0, 12, 3, PF_Precision_TENTHS, 0, SE_GROW);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SE_END_SEARCH);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Box Region", 0, SE_T_BOX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Box Centre", 86, 9, 0, SE_BOX_CENTRE);
    SE_FLOAT("Box Width", 1, 4000, 10, 1000, 320, PF_Precision_INTEGER, 0, SE_BOX_WIDTH);
    SE_FLOAT("Box Height", 1, 4000, 10, 600, 110, PF_Precision_INTEGER, 0, SE_BOX_HEIGHT);
    SE_FLOAT("Box Feather", 0, 200, 0, 40, 4, PF_Precision_TENTHS, 0, SE_BOX_FEATHER);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SE_END_BOX);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Rebuild", 0, SE_T_REBUILD);
    SE_FLOAT("Temporal Search (frames)", 0, 24, 0, 24, 8, PF_Precision_INTEGER, 0, SE_TEMPORAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Spatial Fill", 2, 1, "Patch Fill (best)|Smooth Fill (fast)", SE_SPATIAL);
    SE_FLOAT("Patch Size", 3, 31, 3, 21, 9, PF_Precision_INTEGER, 0, SE_PATCH);
    SE_FLOAT("Search Radius", 10, 600, 20, 300, 100, PF_Precision_INTEGER, 0, SE_RADIUS);
    SE_FLOAT("Edge Blend (px)", 0, 30, 0, 10, 2, PF_Precision_TENTHS, 0, SE_EDGE_BLEND);
    SE_FLOAT("Grain Match", 0, 200, 0, 100, 50, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, SE_GRAIN);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SE_END_REBUILD);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("View", 4, 1, "Result|Mask|Mask Over Footage|Split Before/After", SE_VIEW);

    out_data->num_params = SE_NUM_PARAMS;
    return PF_Err_NONE;
}

// Input frames at other times, checked out on demand and always checked back in.
struct NeighbourFrames {
    PF_InData* in_data;
    std::vector<PF_ParamDef> defs;
    std::vector<Img> imgs;
    std::vector<int> dts;
    explicit NeighbourFrames(PF_InData* in, int maxFrames) : in_data(in) {
        defs.reserve((size_t)maxFrames * 2 + 2);   // no reallocation: pointers handed out stay valid
        imgs.reserve((size_t)maxFrames * 2 + 2);
    }
    const Img* fetch(int dt) {
        if (defs.size() + 1 > defs.capacity()) return nullptr;
        const A_long step = in_data->time_step ? in_data->time_step : 1;
        const A_long t = in_data->current_time + (A_long)dt * step;
        if (t < 0) return nullptr;
        PF_ParamDef def;
        AEFX_CLR_STRUCT(def);
        const PF_Err err = PF_CHECKOUT_PARAM(in_data, SE_INPUT, t, step, in_data->time_scale, &def);
        if (err) return nullptr;
        defs.push_back(def);
        Img im;
        if (def.u.ld.data) im.init(&def.u.ld);
        imgs.push_back(im);
        dts.push_back(dt);
        return imgs.back().base ? &imgs.back() : nullptr;
    }
    ~NeighbourFrames() {
        for (auto& d : defs) PF_CHECKIN_PARAM(in_data, &d);   // every checked-out frame, every path
    }
};

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[SE_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base || src.w <= 0 || src.h <= 0) return PF_Err_NONE;

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    const float ds = dsx(in_data);

    subera::Params P;
    P.mode = params[SE_MODE]->u.pd.value;
    P.areaTop = f(SE_AREA_TOP); P.areaBottom = f(SE_AREA_BOTTOM);
    P.areaLeft = f(SE_AREA_LEFT); P.areaRight = f(SE_AREA_RIGHT);
    P.colour = params[SE_TEXT_COLOUR]->u.pd.value;
    { const PF_Pixel c = params[SE_CUSTOM_COLOUR]->u.cd.value; P.custom[0] = c.red; P.custom[1] = c.green; P.custom[2] = c.blue; }
    P.tolerance = f(SE_TOLERANCE);
    P.outline = params[SE_OUTLINE]->u.bd.value != 0;
    P.sensitivity = f(SE_SENSITIVITY);
    P.minStroke = std::max(0.5f, f(SE_MIN_STROKE) * ds);
    P.maxStroke = std::max(P.minStroke + 1.0f, f(SE_MAX_STROKE) * ds);
    P.grow = f(SE_GROW) * ds;
    // point params arrive in the source buffer's coordinates (already at this resolution)
    P.boxCx = (float)FIX_2_FLOAT(params[SE_BOX_CENTRE]->u.td.x_value);
    P.boxCy = (float)FIX_2_FLOAT(params[SE_BOX_CENTRE]->u.td.y_value);
    P.boxW = f(SE_BOX_WIDTH) * ds;
    P.boxH = f(SE_BOX_HEIGHT) * ds;
    P.boxFeather = f(SE_BOX_FEATHER) * ds;
    P.temporal = (int)(f(SE_TEMPORAL) + 0.5f);
    P.spatial = params[SE_SPATIAL]->u.pd.value;
    P.patch = std::max(3.0f, f(SE_PATCH) * ds);
    P.radius = std::max(10.0f, f(SE_RADIUS) * ds);
    P.edgeBlend = f(SE_EDGE_BLEND) * ds;
    P.grain = f(SE_GRAIN);
    P.view = params[SE_VIEW]->u.pd.value;
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    P.seed = 0x9E3779B9u ^ (uint32_t)(in_data->current_time / step) * 2654435761u;

    NeighbourFrames nf(in_data, P.temporal);
    subera::FetchFn fetch = [&](int dt) -> const Img* { return nf.fetch(dt); };
    subera::render(src, dst, fetch, P);
    return PF_Err_NONE;   // nf's destructor checks every frame back in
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
