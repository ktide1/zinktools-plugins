/*
 * ZT Magic Circle - a drawn magic circle that activates in 3D.
 *
 * A library of eleven circle designs built from real pen strokes (rings,
 * star polygons, rune bands with generated glyphs, gears, compass kites,
 * vesica petals, crescents, curls, a sigil lattice), seven activation
 * sequences on one Progress control (or automatic timing), any orientation
 * in the comp's 3D space with the comp camera, and two finishes: 2D Cel
 * (ink outline, flat banded glow, held drawings, boil) and Real (HDR
 * emission, bloom, embers and sparks, light cast on the plate, plate grain).
 * Every pass has its own Output view.
 *
 * All drawing lives in ZTFX_MagicCircle.h; this file only reads parameters.
 */
#include "ZTFX_MagicCircle.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// Append only. Saved projects address params by index.
enum {
    MC_INPUT = 0,
    MC_DESIGN, MC_LOOK, MC_ACT, MC_TIMING, MC_PROGRESS, MC_START, MC_LENGTH, MC_OUTPUT,
    MC_T_PLACE,
    MC_POS, MC_Z, MC_RADIUS, MC_TILTX, MC_TILTY, MC_ROT, MC_USECAM, MC_LENS,
    MC_T_PLACE_END,
    MC_T_SHAPE,
    MC_LINEW, MC_DETAIL, MC_SPIN, MC_COUNTER, MC_STACK, MC_SEED,
    MC_T_SHAPE_END,
    MC_T_COLOUR,
    MC_PALETTE, MC_LINECOL, MC_GLOWCOL, MC_INKCOL, MC_GLOW, MC_INTENSITY, MC_INK, MC_BANDS, MC_HOLD, MC_BOIL,
    MC_T_COLOUR_END,
    MC_T_REAL,
    MC_BLOOM, MC_EMBERS, MC_SPARKS, MC_PLATELIGHT, MC_GRAIN,
    MC_T_REAL_END,
    MC_T_BURST,
    MC_BURSTDIR, MC_BURSTLEN,
    MC_T_BURST_END,
    MC_OPACITY,
    MC_DISCFILL,
    MC_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Magic Circle v%d.%d\rDrawn magic circles: 11 designs, 7 activations "
               "(Draw On, Rune Type-In, Spin Up, Flash Ignite, Stack Rise, Shatter Out, "
               "Sword Pierce), comp camera 3D, 2D Cel and Real looks with per-pass outputs.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION, STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;          // spins and animates on the clock
    out_data->out_flags2 = PF_OutFlag2_I_USE_3D_CAMERA | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

#define PCT PF_ValueDisplayFlag_PERCENT

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Design", mc::D_COUNT, mc::D_ORNATE_SEAL + 1, mc::kDesignMenu, MC_DESIGN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Look", mc::L_COUNT, 1, mc::kLookMenu, MC_LOOK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Activation", mc::A_COUNT, 1, mc::kActMenu, MC_ACT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Timing", 2, 1, "Automatic (from Start Time)|Progress Slider", MC_TIMING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress", 0, 100, 0, 100, 100, PF_Precision_TENTHS, PCT, 0, MC_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Start Time (sec)", -600, 3600, 0, 20, 0, PF_Precision_HUNDREDTHS, 0, 0, MC_START);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Activation Length (sec)", 0.1, 20, 0.2, 4, 1.2, PF_Precision_HUNDREDTHS, 0, 0, MC_LENGTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Output", mc::O_COUNT, 1, mc::kOutMenu, MC_OUTPUT);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Placement", 0, MC_T_PLACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Position", 50, 50, 0, MC_POS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Z Position", -5000, 20000, -1000, 3000, 0, PF_Precision_TENTHS, 0, 0, MC_Z);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Radius", 5, 5000, 20, 1200, 300, PF_Precision_TENTHS, 0, 0, MC_RADIUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Tilt X", 0, MC_TILTX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Tilt Y", 0, MC_TILTY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Rotation", 0, MC_ROT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, MC_USECAM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Lens (no camera)", 200, 8000, 400, 4000, 1778, PF_Precision_TENTHS, 0, 0, MC_LENS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MC_T_PLACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Shape", 0, MC_T_SHAPE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Weight", 10, 500, 25, 300, 100, PF_Precision_TENTHS, PCT, 0, MC_LINEW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Rune Density", 30, 250, 40, 200, 100, PF_Precision_TENTHS, PCT, 0, MC_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ring Spin (deg/sec)", -720, 720, -90, 90, 9, PF_Precision_TENTHS, 0, 0, MC_SPIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Counter Rotation", -300, 300, -200, 200, 100, PF_Precision_TENTHS, PCT, 0, MC_COUNTER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stack Height", 0, 400, 0, 250, 100, PF_Precision_TENTHS, PCT, 0, MC_STACK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_SLIDER("Seed", 1, 9999, 1, 999, 1, MC_SEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MC_T_SHAPE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Colour and Cel", 0, MC_T_COLOUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Palette", mc::P_COUNT, mc::P_ARCANE + 1, mc::kPaletteMenu, MC_PALETTE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Line Colour", 232, 248, 255, MC_LINECOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Glow Colour", 60, 150, 255, MC_GLOWCOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Ink Colour", 8, 18, 48, MC_INKCOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glow", 0, 400, 0, 250, 100, PF_Precision_TENTHS, PCT, 0, MC_GLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Intensity", 0, 500, 0, 300, 100, PF_Precision_TENTHS, PCT, 0, MC_INTENSITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ink Outline", 0, 100, 0, 100, 85, PF_Precision_TENTHS, PCT, 0, MC_INK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_SLIDER("Cel Glow Bands", 0, 6, 0, 6, 2, MC_BANDS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hold Drawings (fps)", 0, 60, 0, 24, 12, PF_Precision_TENTHS, 0, 0, MC_HOLD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Boil", 0, 300, 0, 200, 50, PF_Precision_TENTHS, PCT, 0, MC_BOIL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MC_T_COLOUR_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Real Look", 0, MC_T_REAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Bloom", 0, 400, 0, 250, 100, PF_Precision_TENTHS, PCT, 0, MC_BLOOM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Embers", 0, 400, 0, 250, 50, PF_Precision_TENTHS, PCT, 0, MC_EMBERS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Sparks", 0, 400, 0, 250, 100, PF_Precision_TENTHS, PCT, 0, MC_SPARKS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Light on Plate", 0, 400, 0, 250, 50, PF_Precision_TENTHS, PCT, 0, MC_PLATELIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Plate Grain", 0, 300, 0, 200, 100, PF_Precision_TENTHS, PCT, 0, MC_GRAIN);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MC_T_REAL_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Sword Pierce", 0, MC_T_BURST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Burst Toward", 2, 1, "Camera|Away from Camera", MC_BURSTDIR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Burst Length", 0, 400, 0, 250, 100, PF_Precision_TENTHS, PCT, 0, MC_BURSTLEN);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(MC_T_BURST_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Opacity", 0, 100, 0, 100, 100, PF_Precision_TENTHS, PCT, 0, MC_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Disc Fill", 0, 200, 0, 100, 30, PF_Precision_TENTHS, PCT, 0, MC_DISCFILL);

    out_data->num_params = MC_NUM_PARAMS;
    return PF_Err_NONE;
}

static inline float fs(PF_ParamDef* params[], int i) { return (float)params[i]->u.fs_d.value; }
static inline mc::RGB col(PF_ParamDef* params[], int i) {
    const PF_Pixel c = params[i]->u.cd.value;
    mc::RGB r; r.r = c.red / 255.0f; r.g = c.green / 255.0f; r.b = c.blue / 255.0f; return r;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[MC_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || src.w <= 0 || src.h <= 0) return PF_Err_NONE;
    const float ds = dsx(in_data);

    mc::Params P;
    P.design  = std::max(0, std::min(mc::D_COUNT - 1, (int)params[MC_DESIGN]->u.pd.value - 1));
    P.look    = std::max(0, std::min(mc::L_COUNT - 1, (int)params[MC_LOOK]->u.pd.value - 1));
    P.act     = std::max(0, std::min(mc::A_COUNT - 1, (int)params[MC_ACT]->u.pd.value - 1));
    P.output  = std::max(0, std::min(mc::O_COUNT - 1, (int)params[MC_OUTPUT]->u.pd.value - 1));
    P.palette = std::max(0, std::min(mc::P_COUNT - 1, (int)params[MC_PALETTE]->u.pd.value - 1));
    P.autoTiming = params[MC_TIMING]->u.pd.value == 1;
    P.progress = fs(params, MC_PROGRESS) * 0.01f;
    P.autoStart = fs(params, MC_START);
    P.actSec = std::max(0.05f, fs(params, MC_LENGTH));
    P.t = in_data->time_scale ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    const A_long step = in_data->local_time_step ? in_data->local_time_step : in_data->time_step;
    P.frameSec = (in_data->time_scale && step) ? std::fabs((float)step / (float)in_data->time_scale) : 1.0f / 24.0f;
    if (P.frameSec <= 0.0f || P.frameSec > 1.0f) P.frameSec = 1.0f / 24.0f;

    // point params arrive in the current resolution already
    P.cx = (float)FIX_2_FLOAT(params[MC_POS]->u.td.x_value);
    P.cy = (float)FIX_2_FLOAT(params[MC_POS]->u.td.y_value);
    P.cz = fs(params, MC_Z) * ds;
    P.pitch = (float)FIX_2_FLOAT(params[MC_TILTX]->u.ad.value);
    P.yaw   = (float)FIX_2_FLOAT(params[MC_TILTY]->u.ad.value);
    P.roll  = (float)FIX_2_FLOAT(params[MC_ROT]->u.ad.value);
    P.radius = fs(params, MC_RADIUS) * ds;

    P.lineWeight = fs(params, MC_LINEW) * 0.01f;
    P.detail = fs(params, MC_DETAIL) * 0.01f;
    P.spin = fs(params, MC_SPIN);
    P.counter = fs(params, MC_COUNTER) * 0.01f;
    P.stack = fs(params, MC_STACK) * 0.01f;
    P.seed = (uint32_t)params[MC_SEED]->u.sd.value;

    P.line = col(params, MC_LINECOL);
    P.glow = col(params, MC_GLOWCOL);
    P.ink  = col(params, MC_INKCOL);
    P.glowAmt = fs(params, MC_GLOW) * 0.01f;
    P.intensity = fs(params, MC_INTENSITY) * 0.01f;
    P.inkAmt = fs(params, MC_INK) * 0.01f;
    P.celBands = (int)params[MC_BANDS]->u.sd.value;
    P.holdFps = fs(params, MC_HOLD);
    P.boil = fs(params, MC_BOIL) * 0.01f;

    P.bloom = fs(params, MC_BLOOM) * 0.01f;
    P.embers = fs(params, MC_EMBERS) * 0.01f;
    P.sparks = fs(params, MC_SPARKS) * 0.01f;
    P.plateLight = fs(params, MC_PLATELIGHT) * 0.01f;
    P.grain = fs(params, MC_GRAIN) * 0.01f;

    P.burstToCamera = params[MC_BURSTDIR]->u.pd.value == 1;
    P.burstLen = fs(params, MC_BURSTLEN) * 0.01f;
    P.opacity = fs(params, MC_OPACITY) * 0.01f;
    P.discFill = fs(params, MC_DISCFILL) * 0.01f;

    // px@1080 -> buffer px: the layer's full-res height is buffer height / ds
    P.pxScale = (float)dst.h / 1080.0f;

    const CamAE cam = readCamAE(in_data, (float)dst.w, (float)dst.h, fs(params, MC_LENS),
                                params[MC_USECAM]->u.bd.value != 0);
    mc::render(src, dst, P, cam);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
                                           PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    PF_Err err = PF_Err_NONE; ZTFX_LICENSE_GATE();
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
