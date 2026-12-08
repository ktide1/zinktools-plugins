/*
 * ZT Heaven Light - a heavenly sky in separate passes: volumetric cloud banks
 * around a light, a god-light burst occluded by those clouds, cross-star
 * sparkles and the core glow, each with its own amount and Output view.
 *
 * The clouds are ray-marched on the GPU (Direct3D 11 compute, the plugin's own
 * device, fail-soft) with a CPU fallback at reduced resolution, and are viewed
 * through the comp camera, so a 3D camera can fly through the cloud funnel
 * toward the light. Animation modes (Drift, Roll In, Part Open, Rise, Pulse)
 * are driven by one Progress slider plus the clock. Looks: Real (soft lit
 * volume, warm core) and Manga (ink-edged clouds, screentone, white burst).
 *
 * All visual logic lives in ZTFX_HeavenLight.h; this file only maps After
 * Effects parameters onto hl::Params.
 */

#include "ZTFX_HeavenLight.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// Param indices. Order here = order in the AE UI. Append only.
enum {
    HL_INPUT = 0,
    HL_LOOK, HL_MODE, HL_PROGRESS, HL_SPEED, HL_OUTPUT, HL_COMP,
    HL_LIGHT_POS, HL_LIGHT_DIST, HL_LIGHT_COLOR, HL_LIGHT_AMT,
    HL_CLOUD_TOPIC,
        HL_CLOUD_AMT, HL_COVER, HL_OPEN, HL_FLOOR, HL_BILLOW, HL_DENSITY, HL_EROSION,
        HL_SILVER, HL_SKY_COLOR, HL_QUALITY,
    HL_CLOUD_END,
    HL_BURST_TOPIC,
        HL_BURST_AMT, HL_RAY_COUNT, HL_RAY_LEN, HL_RAY_SHARP, HL_RAY_ANGLE,
    HL_BURST_END,
    HL_SPARK_TOPIC,
        HL_SPARK_AMT, HL_SPARK_COUNT, HL_SPARK_PTS, HL_SPARK_SIZE, HL_TWINKLE, HL_BOKEH,
    HL_SPARK_END,
    HL_GLOW_TOPIC,
        HL_GLOW_AMT, HL_GLOW_SIZE, HL_WHITEOUT,
    HL_GLOW_END,
    HL_MANGA_TOPIC,
        HL_TONE_SIZE, HL_INK,
    HL_MANGA_END,
    HL_RENDER_TOPIC,
        HL_USE_CAM, HL_LENS, HL_RENDERER, HL_SEED,
    HL_RENDER_END,
    HL_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    std::string gpu = "CPU only";
#ifdef _WIN32
    if (hl::heavenGpu().available()) gpu = hl::heavenGpu().adapter();
#endif
    PF_SPRINTF(out_data->return_msg,
               "ZT Heaven Light v%d.%d\r"
               "Volumetric clouds around a light, god-light burst, sparkles and core glow.\r"
               "Clouds: %s",
               MAJOR_VERSION, MINOR_VERSION, gpu.c_str());
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;        // Glo=4
    // Reads the comp camera at render time through AEGP, which is not safe on
    // AE's multi-frame render threads, so no SUPPORTS_THREADED_RENDERING here
    // (same call as ZT VDB Volume). Each frame still uses the whole GPU.
    out_data->out_flags2 = PF_OutFlag2_I_USE_3D_CAMERA;      // Glo2=2
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Look", 2, 1, "Real|Manga", HL_LOOK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Animation", 5, 3, "Drift|Roll In|Part Open|Rise|Pulse", HL_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress", 0, 100, 0, 100, 100, PF_Precision_TENTHS, PF_ValueDisplayFlag_PERCENT, 0, HL_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Speed", 0, 1000, 0, 300, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_SPEED);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Output", 6, 1, "All|Volumetric Clouds|God-Light Burst|Sparkles|Core Glow|Cloud Matte", HL_OUTPUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 4, 1, "Replace Input|Over Input|Behind Input|Effect Only", HL_COMP);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Light Position", 50, 32, 0, HL_LIGHT_POS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Light Distance", 0, 20000, 0, 5000, 1500, PF_Precision_INTEGER, 0, 0, HL_LIGHT_DIST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Light Color", 255, 238, 206, HL_LIGHT_COLOR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Light Intensity", 0, 400, 0, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_LIGHT_AMT);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Volumetric Clouds", 0, HL_CLOUD_TOPIC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Clouds Amount", 0, 200, 0, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_CLOUD_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Cloud Cover", 0, 100, 0, 100, 55, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_COVER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Opening Size", 0, 100, 0, 100, 35, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_OPEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Cloud Floor", 0, 100, 0, 100, 60, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_FLOOR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Billow Size", 25, 400, 25, 300, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_BILLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Density", 5, 400, 10, 300, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_DENSITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Edge Erosion", 0, 200, 0, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_EROSION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Silver Lining", 0, 200, 0, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_SILVER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Sky Color", 171, 194, 237, HL_SKY_COLOR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Cloud Quality", 3, 2, "Draft|Normal|High", HL_QUALITY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(HL_CLOUD_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("God-Light Burst", 0, HL_BURST_TOPIC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Burst Amount", 0, 200, 0, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_BURST_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ray Count", 4, 300, 8, 200, 72, PF_Precision_INTEGER, 0, 0, HL_RAY_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ray Length", 0, 400, 0, 250, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_RAY_LEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ray Sharpness", 0, 100, 0, 100, 60, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_RAY_SHARP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Ray Rotation", 0, HL_RAY_ANGLE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(HL_BURST_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Sparkles", 0, HL_SPARK_TOPIC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Sparkles Amount", 0, 200, 0, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_SPARK_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Sparkle Count", 0, 600, 0, 300, 90, PF_Precision_INTEGER, 0, 0, HL_SPARK_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Sparkle Points", 4, 4, "4 Point|6 Point|8 Point|Mixed", HL_SPARK_PTS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Sparkle Size", 10, 400, 10, 300, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_SPARK_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Twinkle", 0, 100, 0, 100, 60, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_TWINKLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Bokeh", 0, 100, 0, 100, 35, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_BOKEH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(HL_SPARK_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Core Glow", 0, HL_GLOW_TOPIC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glow Amount", 0, 200, 0, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_GLOW_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glow Size", 10, 400, 10, 300, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_GLOW_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("White-Out", 0, 100, 0, 100, 40, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_WHITEOUT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(HL_GLOW_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Manga", 0, HL_MANGA_TOPIC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Tone Size", 25, 400, 25, 300, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_TONE_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ink Lines", 0, 300, 0, 200, 100, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, HL_INK);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(HL_MANGA_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Camera & Render", 0, HL_RENDER_TOPIC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, HL_USE_CAM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Lens (No Camera)", 200, 10000, 400, 5000, 1778, PF_Precision_INTEGER, 0, 0, HL_LENS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Renderer", 2, 1, "GPU (CPU Fallback)|CPU", HL_RENDERER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 10000, 0, 1000, 1, PF_Precision_INTEGER, 0, 0, HL_SEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(HL_RENDER_END);

    out_data->num_params = HL_NUM_PARAMS;
    return PF_Err_NONE;
}

static float fsv(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[HL_INPUT]->u.ld);
    dst.init(output);
    const int w = std::min(src.w, dst.w), h = std::min(src.h, dst.h);
    if (w <= 0 || h <= 0 || !src.base || !dst.base) return PF_Err_NONE;

    const float ds = dsx(in_data), dsY = dsy(in_data);
    hl::Params P;
    P.look = params[HL_LOOK]->u.pd.value;
    P.mode = params[HL_MODE]->u.pd.value;
    P.progress = fsv(params, HL_PROGRESS) / 100.0f;
    P.speed = fsv(params, HL_SPEED) / 100.0f;
    P.view = params[HL_OUTPUT]->u.pd.value;
    P.comp = params[HL_COMP]->u.pd.value;
    P.lightX = (float)FIX_2_FLOAT(params[HL_LIGHT_POS]->u.td.x_value) * ds;
    P.lightY = (float)FIX_2_FLOAT(params[HL_LIGHT_POS]->u.td.y_value) * dsY;
    P.lightDist = fsv(params, HL_LIGHT_DIST) * ds;
    const PF_Pixel lc = params[HL_LIGHT_COLOR]->u.cd.value;
    P.lightR = lc.red / 255.0f; P.lightG = lc.green / 255.0f; P.lightB = lc.blue / 255.0f;
    P.lightAmt = fsv(params, HL_LIGHT_AMT) / 100.0f;
    P.cloudsAmt = fsv(params, HL_CLOUD_AMT) / 100.0f;
    P.cover = fsv(params, HL_COVER) / 100.0f;
    P.open = fsv(params, HL_OPEN) / 100.0f;
    P.floorAmt = fsv(params, HL_FLOOR) / 100.0f;
    P.billow = fsv(params, HL_BILLOW) / 100.0f;
    P.density = fsv(params, HL_DENSITY) / 100.0f;
    P.erosion = fsv(params, HL_EROSION) / 100.0f;
    P.silver = fsv(params, HL_SILVER) / 100.0f;
    const PF_Pixel sk = params[HL_SKY_COLOR]->u.cd.value;
    P.skyR = sk.red / 255.0f; P.skyG = sk.green / 255.0f; P.skyB = sk.blue / 255.0f;
    P.quality = params[HL_QUALITY]->u.pd.value;
    P.burstAmt = fsv(params, HL_BURST_AMT) / 100.0f;
    P.rayCount = (int)(fsv(params, HL_RAY_COUNT) + 0.5f);
    P.rayLen = fsv(params, HL_RAY_LEN) / 100.0f;
    P.raySharp = fsv(params, HL_RAY_SHARP) / 100.0f;
    P.rayAngle = (float)FIX_2_FLOAT(params[HL_RAY_ANGLE]->u.ad.value) * kPI / 180.0f;
    P.sparkAmt = fsv(params, HL_SPARK_AMT) / 100.0f;
    P.sparkCount = (int)(fsv(params, HL_SPARK_COUNT) + 0.5f);
    P.sparkPts = params[HL_SPARK_PTS]->u.pd.value;
    P.sparkSize = fsv(params, HL_SPARK_SIZE) / 100.0f;
    P.twinkle = fsv(params, HL_TWINKLE) / 100.0f;
    P.bokeh = fsv(params, HL_BOKEH) / 100.0f;
    P.glowAmt = fsv(params, HL_GLOW_AMT) / 100.0f;
    P.glowSize = fsv(params, HL_GLOW_SIZE) / 100.0f;
    P.whiteOut = fsv(params, HL_WHITEOUT) / 100.0f;
    P.toneSize = fsv(params, HL_TONE_SIZE) / 100.0f;
    P.inkLines = fsv(params, HL_INK) / 100.0f;
    P.renderer = params[HL_RENDERER]->u.pd.value;
    P.seed = (uint32_t)std::max(0.0f, fsv(params, HL_SEED));

    hl::Frame F;
    F.w = w; F.h = h;
    F.time = in_data->time_scale ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    const float lens = fsv(params, HL_LENS);
    const bool useCam = params[HL_USE_CAM]->u.bd.value != 0;
    {
        // AEGP camera reads are serialised; one retry covers a transient failure.
        static std::mutex camMutex;
        std::lock_guard<std::mutex> g(camMutex);
        F.cam = readCamAE(in_data, (float)w, (float)h, lens, useCam);
        if (useCam && !F.cam.hasCamera) F.cam = readCamAE(in_data, (float)w, (float)h, lens, useCam);
    }
    F.layoutDist = F.cam.dist;

    hl::render(src, dst, P, F, nullptr);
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
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;   // never let C++ throw into AE
    }
    return err;
}
