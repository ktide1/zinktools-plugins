/*
 * ZT Ink Aura - an aura around a character PAINTED in sumi-e brush ink.
 *
 * Not a dark glow: from the layer's alpha it paints flame-like tongues rising
 * from the silhouette (Direction), each one a set of tapered brush strokes that
 * follow a flow field and flick at the tips, with dry-brush bristle gaps,
 * ragged edges, fibre striation, wet-heavy to dry-faded ink, bleed into the
 * paper and flicked droplets. A pale wash sits behind the black strokes; an
 * optional accent ink (vermilion, indigo...) paints a few of them. Strokes
 * re-paint on 2s/3s/4s (boil). The character gets an inked brush outline and
 * can itself be re-painted as monochrome ink wash. Extras: an Ink Burst
 * (impact splat, splash strokes, flying droplets, then the aura settles in)
 * and a hanko-style seal stamp with abstract marks.
 *
 * Everything visual lives in ZTFX_InkAura.h (shared with
 * tests/inkaura_preview.cpp). This file only reads parameters. The output
 * grows past the layer (I_EXPAND_BUFFER) so a tight cut-out has room for the
 * strokes. 8 and 16 bpc.
 */

#include "ZTFX_Common.h"
#include "ZTFX_InkAura.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztia;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// Param indices. INPUT is 0. Order = order in the UI. Append only.
enum {
    IAP_INPUT = 0,
    IAP_PRESET,
    IAP_AURA,
    IAP_HEIGHT,
    IAP_DIRECTION,
    IAP_HOLD,
    IAP_FRONT,
    IAP_SEED,

    IAP_T_BRUSH,
    IAP_COUNT, IAP_WIDTH, IAP_TAPER, IAP_DRY, IAP_FLICK,
    IAP_T_BRUSH_END,

    IAP_T_INK,
    IAP_CUSTOM_INK, IAP_INK_COL, IAP_WASH_COL, IAP_WASH, IAP_SPREAD, IAP_BLEED, IAP_GRAIN,
    IAP_T_INK_END,

    IAP_T_SPLAT,
    IAP_SPLAT,
    IAP_T_SPLAT_END,

    IAP_T_ACCENT,
    IAP_ACCENT, IAP_ACCENT_COL, IAP_ACCENT_AMT,
    IAP_T_ACCENT_END,

    IAP_T_CHAR,
    IAP_OUTLINE, IAP_MONO, IAP_SHOW, IAP_EDGES,
    IAP_T_CHAR_END,

    IAP_T_BURST,
    IAP_BURST, IAP_B_START, IAP_B_DUR,
    IAP_T_BURST_END,

    IAP_T_SEAL,
    IAP_SEAL, IAP_SEAL_POS, IAP_SEAL_COL, IAP_SEAL_SIZE,
    IAP_T_SEAL_END,

    IAP_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Ink Aura v%d.%d\rAn aura painted in sumi-e brush ink: tapered dry-brush strokes, pale wash, "
               "splatter, accent ink, an inked outline, ink burst and a seal stamp.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: the strokes boil with nothing keyframed.         (= 4)
    // I_EXPAND_BUFFER: strokes reach past a tight cut-out.              (= 512)
    // DEEP_COLOR_AWARE: 16 bpc in, 16 bpc out.                          (= 33554432)
    // No PIX_INDEPENDENT: every stroke reads the whole silhouette.
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY | PF_OutFlag_I_EXPAND_BUFFER | PF_OutFlag_DEEP_COLOR_AWARE;
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }
static inline void colour(PF_ParamDef* params[], int id, float out[3]) {
    const PF_Pixel c = params[id]->u.cd.value;
    out[0] = c.red; out[1] = c.green; out[2] = c.blue;
}

static void readParams(PF_ParamDef* params[], InkParams& P) {
    P.preset       = params[IAP_PRESET]->u.pd.value;
    P.auraSize     = slider(params, IAP_AURA);
    P.strokeHeight = slider(params, IAP_HEIGHT);
    P.direction    = (float)FIX_2_FLOAT(params[IAP_DIRECTION]->u.ad.value);
    P.hold         = params[IAP_HOLD]->u.pd.value;
    P.frontStrokes = slider(params, IAP_FRONT) / 100.0f;
    P.seed         = (int)(slider(params, IAP_SEED) + 0.5f);

    P.strokeCount = slider(params, IAP_COUNT);
    P.strokeWidth = slider(params, IAP_WIDTH);
    P.taper       = slider(params, IAP_TAPER) / 100.0f;
    P.dryness     = slider(params, IAP_DRY) / 100.0f;
    P.flick       = slider(params, IAP_FLICK) / 100.0f;

    P.customInk  = params[IAP_CUSTOM_INK]->u.bd.value != 0;
    colour(params, IAP_INK_COL, P.inkCol);
    colour(params, IAP_WASH_COL, P.washCol);
    P.wash       = slider(params, IAP_WASH) / 100.0f;
    P.washSpread = slider(params, IAP_SPREAD) / 100.0f;
    P.bleed      = slider(params, IAP_BLEED) / 100.0f;
    P.grain      = slider(params, IAP_GRAIN) / 100.0f;

    P.splatter = slider(params, IAP_SPLAT) / 100.0f;

    P.accent    = params[IAP_ACCENT]->u.pd.value;
    colour(params, IAP_ACCENT_COL, P.accentCol);
    P.accentAmt = slider(params, IAP_ACCENT_AMT) / 100.0f;

    P.outline = slider(params, IAP_OUTLINE);
    P.mono    = params[IAP_MONO]->u.bd.value != 0;
    P.show    = params[IAP_SHOW]->u.pd.value;
    P.edges   = params[IAP_EDGES]->u.pd.value;

    P.burst      = params[IAP_BURST]->u.pd.value;
    P.burstStart = slider(params, IAP_B_START);
    P.burstDur   = slider(params, IAP_B_DUR);

    P.seal     = params[IAP_SEAL]->u.pd.value;
    P.sealPos  = params[IAP_SEAL_POS]->u.pd.value;
    colour(params, IAP_SEAL_COL, P.sealCol);
    P.sealSize = slider(params, IAP_SEAL_SIZE);
}

#define ZIA_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)
#define ZIA_COLOUR(NAME, C, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_COLOR(NAME, (A_u_char)(C)[0], (A_u_char)(C)[1], (A_u_char)(C)[2], ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const InkParams D;       // the header's defaults are the plugin's defaults

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", IA_PRESET_COUNT, D.preset,
                 "Sumi Black|Dry Brush Fury|Wet Wash Calm|Vermilion Accent|Indigo Spirit|Ink Burst", IAP_PRESET);
    ZIA_SLIDER("Aura Size (% of figure)", 0, 50, 0, 15, D.auraSize, PF_Precision_TENTHS, IAP_AURA);
    ZIA_SLIDER("Stroke Height (% of figure)", 0, 150, 0, 80, D.strokeHeight, PF_Precision_TENTHS, IAP_HEIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Direction", (A_long)D.direction, IAP_DIRECTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Held On", 4, D.hold, "From Preset|On 2s|On 3s|On 4s", IAP_HOLD);
    ZIA_SLIDER("Front Strokes %", 0, 100, 0, 60, D.frontStrokes * 100, PF_Precision_TENTHS, IAP_FRONT);
    ZIA_SLIDER("Seed", 0, 9999, 0, 100, D.seed, PF_Precision_INTEGER, IAP_SEED);

    // ---------------------------------------------------------------- brush
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Brush", PF_ParamFlag_START_COLLAPSED, IAP_T_BRUSH);
    ZIA_SLIDER("Stroke Count", 1, 200, 4, 80, D.strokeCount, PF_Precision_INTEGER, IAP_COUNT);
    ZIA_SLIDER("Stroke Width (% of figure)", 0.1, 10, 0.5, 6, D.strokeWidth, PF_Precision_HUNDREDTHS, IAP_WIDTH);
    ZIA_SLIDER("Taper %", 0, 100, 0, 100, D.taper * 100, PF_Precision_TENTHS, IAP_TAPER);
    ZIA_SLIDER("Dry Brush % (bristle gaps)", 0, 100, 0, 100, D.dryness * 100, PF_Precision_TENTHS, IAP_DRY);
    ZIA_SLIDER("Tip Flick %", 0, 100, 0, 100, D.flick * 100, PF_Precision_TENTHS, IAP_FLICK);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IAP_T_BRUSH_END);

    // ---------------------------------------------------------- ink & wash
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Ink and Wash", PF_ParamFlag_START_COLLAPSED, IAP_T_INK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Custom Ink Colours (off = preset)", D.customInk ? 1 : 0, 0, IAP_CUSTOM_INK);
    ZIA_COLOUR("Ink Colour", D.inkCol, IAP_INK_COL);
    ZIA_COLOUR("Wash Colour", D.washCol, IAP_WASH_COL);
    ZIA_SLIDER("Wash Amount %", 0, 300, 0, 200, D.wash * 100, PF_Precision_TENTHS, IAP_WASH);
    ZIA_SLIDER("Wash Spread %", 0, 400, 0, 250, D.washSpread * 100, PF_Precision_TENTHS, IAP_SPREAD);
    ZIA_SLIDER("Bleed %", 0, 150, 0, 100, D.bleed * 100, PF_Precision_TENTHS, IAP_BLEED);
    ZIA_SLIDER("Paper Grain %", 0, 100, 0, 100, D.grain * 100, PF_Precision_TENTHS, IAP_GRAIN);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IAP_T_INK_END);

    // ------------------------------------------------------------ splatter
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Splatter", PF_ParamFlag_START_COLLAPSED, IAP_T_SPLAT);
    ZIA_SLIDER("Splatter Amount %", 0, 200, 0, 200, D.splatter * 100, PF_Precision_TENTHS, IAP_SPLAT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IAP_T_SPLAT_END);

    // -------------------------------------------------------------- accent
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Accent Ink", PF_ParamFlag_START_COLLAPSED, IAP_T_ACCENT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Accent Strokes", 3, D.accent, "From Preset|On|Off", IAP_ACCENT);
    ZIA_COLOUR("Accent Colour", D.accentCol, IAP_ACCENT_COL);
    ZIA_SLIDER("Accent Amount %", 0, 100, 0, 50, D.accentAmt * 100, PF_Precision_TENTHS, IAP_ACCENT_AMT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IAP_T_ACCENT_END);

    // ----------------------------------------------------------- character
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Character", PF_ParamFlag_START_COLLAPSED, IAP_T_CHAR);
    ZIA_SLIDER("Character Outline (% of figure)", 0, 5, 0, 2, D.outline, PF_Precision_HUNDREDTHS, IAP_OUTLINE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Monochrome Character (ink wash)", D.mono ? 1 : 0, 0, IAP_MONO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Show", 2, D.show, "Aura + Character|Aura Only", IAP_SHOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Layer Edges", 3, D.edges, "Auto|Aura Wraps All Round|Figure Continues Past Edges", IAP_EDGES);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IAP_T_CHAR_END);

    // ----------------------------------------------------------- ink burst
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Ink Burst", PF_ParamFlag_START_COLLAPSED, IAP_T_BURST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Ink Burst", 3, D.burst, "From Preset|On|Off", IAP_BURST);
    ZIA_SLIDER("Burst Start (s)", -600, 3600, 0, 30, D.burstStart, PF_Precision_HUNDREDTHS, IAP_B_START);
    ZIA_SLIDER("Burst Duration (s)", 0.05, 30, 0.2, 5, D.burstDur, PF_Precision_HUNDREDTHS, IAP_B_DUR);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IAP_T_BURST_END);

    // ---------------------------------------------------------------- seal
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Seal Stamp", PF_ParamFlag_START_COLLAPSED, IAP_T_SEAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Seal", 3, D.seal, "From Preset|On|Off", IAP_SEAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Seal Position", 4, D.sealPos, "Bottom Right|Bottom Left|Top Right|Top Left", IAP_SEAL_POS);
    ZIA_COLOUR("Seal Colour", D.sealCol, IAP_SEAL_COL);
    ZIA_SLIDER("Seal Size (% of layer)", 1, 40, 2, 20, D.sealSize, PF_Precision_TENTHS, IAP_SEAL_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(IAP_T_SEAL_END);

    out_data->num_params = IAP_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef* output) {
    InkParams P;
    readParams(params, P);
    const float sx = dsx(in_data), sy = dsy(in_data);
    const int w = params[IAP_INPUT]->u.ld.width, h = params[IAP_INPUT]->u.ld.height;
    const float m = iaMargin(P, (int)((float)w / (sx > 0 ? sx : 1.0f)), (int)((float)h / (sy > 0 ? sy : 1.0f)));
    const int mX = (int)(m * sx + 0.5f), mY = (int)(m * sy + 0.5f);
    out_data->width  = w + 2 * mX;
    out_data->height = h + 2 * mY;
    out_data->origin.h = (A_short)std::min(mX, 32767);
    out_data->origin.v = (A_short)std::min(mY, 32767);
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    IaView src, dst;
    src.init(&params[IAP_INPUT]->u.ld);
    dst.init(output);
    if (!dst.valid()) return PF_Err_NONE;
    if (!src.valid()) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.base + (size_t)y * dst.rowbytes, 0, (size_t)dst.pixBytes() * dst.w);
        return PF_Err_NONE;
    }
    InkParams P;
    readParams(params, P);
    const double tSec = in_data->time_scale
        ? (double)in_data->current_time / (double)in_data->time_scale : 0.0;
    if (PF_Err err = iaRender(src, dst, in_data->output_origin_x, in_data->output_origin_y, dsx(in_data), P, tSec, nullptr, in_data)) return err;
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
