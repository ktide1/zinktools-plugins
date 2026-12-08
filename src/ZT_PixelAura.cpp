/*
 * ZT Pixel Aura - an aura around a character drawn as retro 16-bit sprite art.
 *
 * Not a pixelate filter on a glow: from the layer's alpha it DRAWS fire on a
 * coarse sprite-pixel grid (Pixel Size), nearest-neighbour, in a 5-colour
 * indexed palette with hard bands, ordered Bayer dithering between them and a
 * one-pixel dark outline. Discrete flame tongues rise from the silhouette
 * (tallest on the Direction side), animated on 2s-8s like sprite animation.
 * Extras: a pixel rim light, rising embers with short trails, a pulsing banded
 * ground glow, Gold Legend twinkles, palette cycling, and a Power-Up mode (the
 * aura flares in with two-frame screen flashes and pixel shockwave rings).
 * The character itself stays untouched (or is pixelated to match, on request),
 * with a few flame tongues allowed in front.
 *
 * Everything visual lives in ZTFX_PixelAura.h (shared with
 * tests/pixelaura_preview.cpp). This file only reads parameters. The output
 * grows past the layer (I_EXPAND_BUFFER) so a tight cut-out has room for the
 * flames. 8 and 16 bpc.
 */

#include "ZTFX_Common.h"
#include "ZTFX_PixelAura.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztpa;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// Param indices. INPUT is 0. Order = order in the UI. Append only.
enum {
    PAP_INPUT = 0,
    PAP_PRESET,
    PAP_PIXEL,
    PAP_AURA,
    PAP_FLAME,
    PAP_DIRECTION,
    PAP_HOLD,
    PAP_TURB,
    PAP_FRONT,
    PAP_SEED,

    PAP_T_PAL,
    PAP_CUSTOM_PAL, PAP_COL1, PAP_COL2, PAP_COL3, PAP_COL4, PAP_COL5, PAP_OUTLINE_COL,
    PAP_OUTLINE, PAP_DITHER, PAP_CYCLE,
    PAP_T_PAL_END,

    PAP_T_RIM,
    PAP_RIM_WIDTH, PAP_RIM_CUSTOM, PAP_RIM_COL,
    PAP_T_RIM_END,

    PAP_T_SPARK,
    PAP_SPARKS, PAP_SPARK_SPEED, PAP_TWINKLE,
    PAP_T_SPARK_END,

    PAP_T_GLOW,
    PAP_GLOW,
    PAP_T_GLOW_END,

    PAP_T_POWER,
    PAP_POWERUP, PAP_PU_START, PAP_PU_DUR, PAP_FLASH, PAP_RINGS,
    PAP_T_POWER_END,

    PAP_T_CHAR,
    PAP_PIXELATE, PAP_SHOW, PAP_EDGES,
    PAP_T_CHAR_END,

    PAP_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Pixel Aura v%d.%d\rA 16-bit sprite-art aura: pixel-grid flame tongues in an indexed palette "
               "with dithering and outline, embers, rim light, ground glow and a power-up flare.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: the fire animates with nothing keyframed.       (= 4)
    // I_EXPAND_BUFFER: flames reach past a tight cut-out.              (= 512)
    // DEEP_COLOR_AWARE: 16 bpc in, 16 bpc out.                         (= 33554432)
    // No PIX_INDEPENDENT: every cell reads its neighbours.
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_I_EXPAND_BUFFER | PF_OutFlag_DEEP_COLOR_AWARE;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }
static inline void colour(PF_ParamDef* params[], int id, float out[3]) {
    const PF_Pixel c = params[id]->u.cd.value;
    out[0] = c.red; out[1] = c.green; out[2] = c.blue;
}

static void readParams(PF_ParamDef* params[], AuraParams& P) {
    P.preset      = params[PAP_PRESET]->u.pd.value;
    P.pixelSize   = slider(params, PAP_PIXEL);
    P.auraSize    = slider(params, PAP_AURA);
    P.flameHeight = slider(params, PAP_FLAME);
    P.direction   = (float)FIX_2_FLOAT(params[PAP_DIRECTION]->u.ad.value);
    P.frameHold   = params[PAP_HOLD]->u.pd.value;
    P.turbulence  = slider(params, PAP_TURB) / 100.0f;
    P.frontFlames = slider(params, PAP_FRONT) / 100.0f;
    P.seed        = (int)(slider(params, PAP_SEED) + 0.5f);

    P.customPalette = params[PAP_CUSTOM_PAL]->u.bd.value != 0;
    colour(params, PAP_COL1, P.pal[0]);
    colour(params, PAP_COL2, P.pal[1]);
    colour(params, PAP_COL3, P.pal[2]);
    colour(params, PAP_COL4, P.pal[3]);
    colour(params, PAP_COL5, P.pal[4]);
    colour(params, PAP_OUTLINE_COL, P.outlineCol);
    P.outline = params[PAP_OUTLINE]->u.bd.value != 0;
    P.dither  = slider(params, PAP_DITHER) / 100.0f;
    P.cycle   = slider(params, PAP_CYCLE);

    P.rimWidth  = slider(params, PAP_RIM_WIDTH);
    P.rimCustom = params[PAP_RIM_CUSTOM]->u.bd.value != 0;
    colour(params, PAP_RIM_COL, P.rimCol);

    P.sparks     = slider(params, PAP_SPARKS);
    P.sparkSpeed = slider(params, PAP_SPARK_SPEED) / 100.0f;
    P.twinkle    = params[PAP_TWINKLE]->u.pd.value;

    P.groundGlow = slider(params, PAP_GLOW) / 100.0f;

    P.powerUp    = params[PAP_POWERUP]->u.bd.value != 0;
    P.puStart    = slider(params, PAP_PU_START);
    P.puDuration = slider(params, PAP_PU_DUR);
    P.flash      = params[PAP_FLASH]->u.bd.value != 0;
    P.rings      = slider(params, PAP_RINGS);

    P.pixelateChar = params[PAP_PIXELATE]->u.bd.value != 0;
    P.show         = params[PAP_SHOW]->u.pd.value;
    P.edges        = params[PAP_EDGES]->u.pd.value;
}

#define ZPA_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)
#define ZPA_COLOUR(NAME, C, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_COLOR(NAME, (A_u_char)(C)[0], (A_u_char)(C)[1], (A_u_char)(C)[2], ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const AuraParams D;      // the header's defaults are the plugin's defaults

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", PA_PRESET_COUNT, D.preset,
                 "Hero Flame|Rage|Cool Ki|Toxic|Shadow|Gold Legend", PAP_PRESET);
    ZPA_SLIDER("Pixel Size (px)", 1, 64, 2, 24, D.pixelSize, PF_Precision_TENTHS, PAP_PIXEL);
    ZPA_SLIDER("Aura Size (% of figure)", 0, 50, 0, 20, D.auraSize, PF_Precision_TENTHS, PAP_AURA);
    ZPA_SLIDER("Flame Height (% of figure)", 0, 150, 0, 80, D.flameHeight, PF_Precision_TENTHS, PAP_FLAME);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Direction", (A_long)D.direction, PAP_DIRECTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Frame Hold", 5, D.frameHold, "On 2s|On 3s|On 4s|On 6s|On 8s", PAP_HOLD);
    ZPA_SLIDER("Turbulence %", 0, 400, 0, 200, D.turbulence * 100, PF_Precision_TENTHS, PAP_TURB);
    ZPA_SLIDER("Front Flames %", 0, 100, 0, 100, D.frontFlames * 100, PF_Precision_TENTHS, PAP_FRONT);
    ZPA_SLIDER("Seed", 0, 9999, 0, 100, D.seed, PF_Precision_INTEGER, PAP_SEED);

    // --------------------------------------------------------------- palette
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Palette", PF_ParamFlag_START_COLLAPSED, PAP_T_PAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Custom Palette (off = preset)", D.customPalette ? 1 : 0, 0, PAP_CUSTOM_PAL);
    ZPA_COLOUR("Colour 1 (outer)", D.pal[0], PAP_COL1);
    ZPA_COLOUR("Colour 2", D.pal[1], PAP_COL2);
    ZPA_COLOUR("Colour 3", D.pal[2], PAP_COL3);
    ZPA_COLOUR("Colour 4", D.pal[3], PAP_COL4);
    ZPA_COLOUR("Colour 5 (core)", D.pal[4], PAP_COL5);
    ZPA_COLOUR("Outline Colour", D.outlineCol, PAP_OUTLINE_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Outline", D.outline ? 1 : 0, 0, PAP_OUTLINE);
    ZPA_SLIDER("Dither %", 0, 100, 0, 100, D.dither * 100, PF_Precision_TENTHS, PAP_DITHER);
    ZPA_SLIDER("Palette Cycle (steps/s)", 0, 24, 0, 12, D.cycle, PF_Precision_TENTHS, PAP_CYCLE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PAP_T_PAL_END);

    // ------------------------------------------------------------ rim light
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Rim Light", PF_ParamFlag_START_COLLAPSED, PAP_T_RIM);
    ZPA_SLIDER("Rim Width (sprite px)", 0, 6, 0, 4, D.rimWidth, PF_Precision_INTEGER, PAP_RIM_WIDTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Custom Rim Colour", D.rimCustom ? 1 : 0, 0, PAP_RIM_CUSTOM);
    ZPA_COLOUR("Rim Colour", D.rimCol, PAP_RIM_COL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PAP_T_RIM_END);

    // --------------------------------------------------------------- sparks
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Sparks", PF_ParamFlag_START_COLLAPSED, PAP_T_SPARK);
    ZPA_SLIDER("Sparks Amount", 0, PA_MAX_SPARKS, 0, 100, D.sparks, PF_Precision_INTEGER, PAP_SPARKS);
    ZPA_SLIDER("Spark Speed %", 0, 300, 0, 200, D.sparkSpeed * 100, PF_Precision_TENTHS, PAP_SPARK_SPEED);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Twinkles", 3, D.twinkle, "From Preset|On|Off", PAP_TWINKLE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PAP_T_SPARK_END);

    // ---------------------------------------------------------- ground glow
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Ground Glow", PF_ParamFlag_START_COLLAPSED, PAP_T_GLOW);
    ZPA_SLIDER("Ground Glow %", 0, 100, 0, 100, D.groundGlow * 100, PF_Precision_TENTHS, PAP_GLOW);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PAP_T_GLOW_END);

    // ------------------------------------------------------------- power-up
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Power-Up", PF_ParamFlag_START_COLLAPSED, PAP_T_POWER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Power-Up", D.powerUp ? 1 : 0, 0, PAP_POWERUP);
    ZPA_SLIDER("Start (s)", -600, 3600, 0, 30, D.puStart, PF_Precision_HUNDREDTHS, PAP_PU_START);
    ZPA_SLIDER("Duration (s)", 0.05, 30, 0.1, 5, D.puDuration, PF_Precision_HUNDREDTHS, PAP_PU_DUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Screen Flash", D.flash ? 1 : 0, 0, PAP_FLASH);
    ZPA_SLIDER("Shockwave Rings", 0, 8, 0, 8, D.rings, PF_Precision_INTEGER, PAP_RINGS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PAP_T_POWER_END);

    // ------------------------------------------------------------ character
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Character", PF_ParamFlag_START_COLLAPSED, PAP_T_CHAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Pixelate Character", D.pixelateChar ? 1 : 0, 0, PAP_PIXELATE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Show", 2, D.show, "Aura + Character|Aura Only", PAP_SHOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Layer Edges", 3, D.edges, "Auto|Aura Wraps All Round|Figure Continues Past Edges", PAP_EDGES);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PAP_T_CHAR_END);

    out_data->num_params = PAP_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef* output) {
    AuraParams P;
    readParams(params, P);
    const float sx = dsx(in_data), sy = dsy(in_data);
    const int w = params[PAP_INPUT]->u.ld.width, h = params[PAP_INPUT]->u.ld.height;
    const float m = paMargin(P, (int)((float)w / (sx > 0 ? sx : 1.0f)), (int)((float)h / (sy > 0 ? sy : 1.0f)));
    const int mX = (int)(m * sx + 0.5f), mY = (int)(m * sy + 0.5f);
    out_data->width  = w + 2 * mX;
    out_data->height = h + 2 * mY;
    out_data->origin.h = (A_short)std::min(mX, 32767);
    out_data->origin.v = (A_short)std::min(mY, 32767);
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    PaView src, dst;
    src.init(&params[PAP_INPUT]->u.ld);
    dst.init(output);
    if (!dst.valid()) return PF_Err_NONE;
    if (!src.valid()) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.base + (size_t)y * dst.rowbytes, 0, (size_t)dst.pixBytes() * dst.w);
        return PF_Err_NONE;
    }
    AuraParams P;
    readParams(params, P);
    const double tSec = in_data->time_scale
        ? (double)in_data->current_time / (double)in_data->time_scale : 0.0;
    paRender(src, dst, in_data->output_origin_x, in_data->output_origin_y, dsx(in_data), P, tSec, nullptr);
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
            case PF_Cmd_FRAME_SETUP:  err = FrameSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
