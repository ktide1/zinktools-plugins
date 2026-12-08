/*
 * ZT Watercolor - repaints footage as a watercolour by modelling the medium.
 *
 * Not a blur with a paper overlay. The frame is abstracted into flat washes,
 * converted to pigment density, and built back up in the order a painter works:
 * pencil, a pale wet underwash, the glaze, the darks, then details. Each wash
 * gets what real paint does as it dries: pigment collecting at its edge,
 * granulation into the valleys of the paper, cauliflower blooms, wet-in-wet
 * bleeding down the tilt of the board, dry brush skipping over the tooth, and
 * bare paper left for the highlights. Glazes combine subtractively.
 *
 * Progress paints the picture on in that order. Wet to Dry sharpens the edges
 * and lightens the wash. Boil re-draws the hand wobble on 2s or 3s; it steps,
 * it does not swim.
 *
 * It is an image filter: nothing sits in depth, so there is no comp camera
 * (out_flags2 = 0). Paper Tilt is the one "3D" idea that means something here
 * and it is a plain angle.
 *
 * Renderer, presets and defaults live in ZTFX_Watercolor.h (preview-harness
 * rule); this file only declares controls and reads them.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Watercolor.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    WCP_INPUT = 0,
    WCP_PRESET,

    WCP_T_PAINT,
    WCP_PLAY, WCP_PROGRESS, WCP_DURATION, WCP_DRY, WCP_SCALE, WCP_BRUSH,
    WCP_T_PAINT_END,

    WCP_T_WASH,
    WCP_SIMPLIFY, WCP_DETAIL, WCP_STEPS, WCP_STEPSOFT, WCP_LINEREMOVE,
    WCP_WOBBLE, WCP_WOBBLESIZE, WCP_UNDERWASH, WCP_UNDERSPREAD,
    WCP_DARKSTART, WCP_DARKDEPTH,
    WCP_T_WASH_END,

    WCP_T_PIGMENT,
    WCP_COLMODE, WCP_PIGA, WCP_PIGB, WCP_PIGC, WCP_MONO,
    WCP_LOAD, WCP_CHROMA, WCP_MAXDARK,
    WCP_T_PIGMENT_END,

    WCP_T_EDGE,
    WCP_EDGEDARK, WCP_EDGEWIDTH, WCP_INTERIOR, WCP_GAPS,
    WCP_T_EDGE_END,

    WCP_T_GRAN,
    WCP_GRAN, WCP_GRAINSIZE, WCP_GRANA, WCP_GRANB, WCP_GRANC, WCP_FLOC,
    WCP_T_GRAN_END,

    WCP_T_FLOW,
    WCP_TURB, WCP_TURBSIZE, WCP_BLOOMS, WCP_BLOOMSIZE, WCP_BLOOMSTR, WCP_BLOOMCRINKLE,
    WCP_T_FLOW_END,

    WCP_T_WET,
    WCP_BLEED, WCP_BLEEDDIST, WCP_BLEEDRANGE, WCP_FEATHER, WCP_TILT, WCP_TILTPULL,
    WCP_T_WET_END,

    WCP_T_DRY,
    WCP_DRYBRUSH, WCP_DRYRANGE, WCP_STREAK, WCP_BRUSHANGLE,
    WCP_T_DRY_END,

    WCP_T_WHITE,
    WCP_RESERVE, WCP_LIFT, WCP_MARGIN, WCP_MARGINROUGH,
    WCP_T_WHITE_END,

    WCP_T_LINE,
    WCP_LINEMODE, WCP_INKCOL, WCP_PENCILCOL, WCP_LINESTR, WCP_LINEWEIGHT,
    WCP_LINESENS, WCP_PENCILTOOTH,
    WCP_T_LINE_END,

    WCP_T_SPLAT,
    WCP_SPLATTER, WCP_SPLATSIZE, WCP_SPLATCOL, WCP_SPLATSTR, WCP_SALT, WCP_SALTSIZE,
    WCP_T_SPLAT_END,

    WCP_T_PAPER,
    WCP_PAPER, WCP_PAPERCOL, WCP_TOOTH, WCP_TOOTHSIZE, WCP_RELIEF, WCP_LIGHT,
    WCP_BUCKLE, WCP_BUCKLESIZE, WCP_DECKLE, WCP_DECKLEROUGH,
    WCP_T_PAPER_END,

    WCP_T_BOIL,
    WCP_BOIL, WCP_BOILAMT, WCP_PAPERBOILS,
    WCP_T_BOIL_END,

    WCP_COMPOSITE,
    WCP_ORIGMIX,
    WCP_SEED,
    WCP_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Watercolor v%d.%d\rRepaints footage as a watercolour: flat "
               "washes glazed subtractively over paper, with edge darkening, "
               "granulation, blooms, wet-in-wet bleeding, dry brush, reserved "
               "whites, line work, splatter and salt. Progress paints it on; "
               "Wet to Dry and Boil keep it alive.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;   // Glo=4 (boil and Auto paint-on read the clock)
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;                           // Glo2=0: image filter, no camera
    return PF_Err_NONE;
}

#define WC_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)
#define WC_TOPIC(NAME, ID)   AEFX_CLR_STRUCT(def); PF_ADD_TOPIC(NAME, ID)
#define WC_END(ID)           AEFX_CLR_STRUCT(def); PF_END_TOPIC(ID)
#define WC_COLOR(NAME, C, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_COLOR(NAME, (A_u_char)((C)[0] * 255.0f + 0.5f), (A_u_char)((C)[1] * 255.0f + 0.5f), \
                 (A_u_char)((C)[2] * 255.0f + 0.5f), ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const WatercolorParams D;      // the one table of defaults

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", WC_PRE_COUNT, WC_PRE_LOOSE,
                 "Loose Wash|Tight Illustration|Ink and Wash|Granulating Landscape|"
                 "Wet in Wet|Storybook|Sumi Wash|Background Art|Salt and Splatter|Sketchbook",
                 WCP_PRESET);

    WC_TOPIC("Painting", WCP_T_PAINT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 3, WC_PLAY_PROGRESS, "Progress (keyframe)|Auto Paint-On|Auto Loop", WCP_PLAY);
    WC_SLIDER("Progress (%)", 0, 100, 0, 100, D.progress, PF_Precision_TENTHS, WCP_PROGRESS);
    WC_SLIDER("Paint-On Duration (s)", 0.1, 120, 0.5, 20, D.duration, PF_Precision_TENTHS, WCP_DURATION);
    WC_SLIDER("Wet to Dry (%)", 0, 100, 0, 100, D.dry, PF_Precision_INTEGER, WCP_DRY);
    WC_SLIDER("Painting Scale (%)", 10, 400, 25, 300, D.scale, PF_Precision_INTEGER, WCP_SCALE);
    WC_SLIDER("Brush Size", 8, 800, 20, 400, D.brushSize, PF_Precision_INTEGER, WCP_BRUSH);
    WC_END(WCP_T_PAINT_END);

    WC_TOPIC("Washes", WCP_T_WASH);
    WC_SLIDER("Wash Simplify (%)", 0, 100, 0, 100, D.simplify, PF_Precision_INTEGER, WCP_SIMPLIFY);
    WC_SLIDER("Detail Kept (%)", 0, 100, 0, 100, D.detail, PF_Precision_INTEGER, WCP_DETAIL);
    WC_SLIDER("Tonal Steps", 2, 24, 2, 14, D.tonalSteps, PF_Precision_INTEGER, WCP_STEPS);
    WC_SLIDER("Step Softness (%)", 0, 100, 0, 100, D.stepSoft, PF_Precision_INTEGER, WCP_STEPSOFT);
    WC_SLIDER("Source Line Removal", 0, 30, 0, 16, D.lineRemoval, PF_Precision_TENTHS, WCP_LINEREMOVE);
    WC_SLIDER("Hand Wobble", 0, 80, 0, 30, D.wobble, PF_Precision_TENTHS, WCP_WOBBLE);
    WC_SLIDER("Wobble Size", 10, 800, 20, 300, D.wobbleSize, PF_Precision_INTEGER, WCP_WOBBLESIZE);
    WC_SLIDER("Underwash (%)", 0, 95, 0, 90, D.underwash, PF_Precision_INTEGER, WCP_UNDERWASH);
    WC_SLIDER("Underwash Spread", 1, 300, 2, 120, D.underSpread, PF_Precision_INTEGER, WCP_UNDERSPREAD);
    WC_SLIDER("Darks Start (%)", 5, 150, 10, 100, D.darksStart, PF_Precision_INTEGER, WCP_DARKSTART);
    WC_SLIDER("Darks Depth (%)", 0, 300, 0, 200, D.darksDepth, PF_Precision_INTEGER, WCP_DARKDEPTH);
    WC_END(WCP_T_WASH_END);

    WC_TOPIC("Pigment", WCP_T_PIGMENT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Colour", 4, 1, "From Preset|Full Colour|Limited Palette (3 pigments)|Monochrome", WCP_COLMODE);
    WC_COLOR("Pigment A (granulating blue)", D.pigA, WCP_PIGA);
    WC_COLOR("Pigment B (earth)", D.pigB, WCP_PIGB);
    WC_COLOR("Pigment C (yellow)", D.pigC, WCP_PIGC);
    WC_COLOR("Monochrome Pigment", D.mono, WCP_MONO);
    WC_SLIDER("Pigment Load (%)", 0, 300, 20, 160, D.load, PF_Precision_INTEGER, WCP_LOAD);
    WC_SLIDER("Chroma (%)", 0, 300, 0, 200, D.chroma, PF_Precision_INTEGER, WCP_CHROMA);
    WC_SLIDER("Darkest Dark (%)", 10, 200, 20, 120, D.maxDark, PF_Precision_INTEGER, WCP_MAXDARK);
    WC_END(WCP_T_PIGMENT_END);

    WC_TOPIC("Edge Darkening", WCP_T_EDGE);
    WC_SLIDER("Edge Darkening (%)", 0, 300, 0, 150, D.edgeDark, PF_Precision_INTEGER, WCP_EDGEDARK);
    WC_SLIDER("Edge Width", 0.5, 60, 1, 25, D.edgeWidth, PF_Precision_TENTHS, WCP_EDGEWIDTH);
    WC_SLIDER("Interior Lightening (%)", 0, 90, 0, 60, D.interiorLight, PF_Precision_INTEGER, WCP_INTERIOR);
    WC_SLIDER("Gaps (+) / Overlaps (-)", -100, 100, -100, 100, D.gapOverlap, PF_Precision_INTEGER, WCP_GAPS);
    WC_END(WCP_T_EDGE_END);

    WC_TOPIC("Granulation", WCP_T_GRAN);
    WC_SLIDER("Granulation (%)", 0, 300, 0, 150, D.gran, PF_Precision_INTEGER, WCP_GRAN);
    WC_SLIDER("Grain Size (%)", 25, 400, 40, 250, D.grainSize, PF_Precision_INTEGER, WCP_GRAINSIZE);
    WC_SLIDER("Pigment A Granulates (%)", 0, 300, 0, 150, D.granA, PF_Precision_INTEGER, WCP_GRANA);
    WC_SLIDER("Pigment B Granulates (%)", 0, 300, 0, 150, D.granB, PF_Precision_INTEGER, WCP_GRANB);
    WC_SLIDER("Pigment C Granulates (%)", 0, 300, 0, 150, D.granC, PF_Precision_INTEGER, WCP_GRANC);
    WC_SLIDER("Flocculation (%)", 0, 200, 0, 100, D.floc, PF_Precision_INTEGER, WCP_FLOC);
    WC_END(WCP_T_GRAN_END);

    WC_TOPIC("Flow and Blooms", WCP_T_FLOW);
    WC_SLIDER("Wash Turbulence (%)", 0, 200, 0, 100, D.turb, PF_Precision_INTEGER, WCP_TURB);
    WC_SLIDER("Turbulence Size", 20, 1200, 40, 600, D.turbSize, PF_Precision_INTEGER, WCP_TURBSIZE);
    WC_SLIDER("Blooms", 0, 80, 0, 30, D.blooms, PF_Precision_INTEGER, WCP_BLOOMS);
    WC_SLIDER("Bloom Size", 10, 900, 30, 400, D.bloomSize, PF_Precision_INTEGER, WCP_BLOOMSIZE);
    WC_SLIDER("Bloom Strength (%)", 0, 200, 0, 100, D.bloomStrength, PF_Precision_INTEGER, WCP_BLOOMSTR);
    WC_SLIDER("Bloom Crinkle (%)", 0, 150, 0, 100, D.bloomCrinkle, PF_Precision_INTEGER, WCP_BLOOMCRINKLE);
    WC_END(WCP_T_FLOW_END);

    WC_TOPIC("Wet in Wet", WCP_T_WET);
    WC_SLIDER("Bleed (%)", 0, 200, 0, 100, D.bleed, PF_Precision_INTEGER, WCP_BLEED);
    WC_SLIDER("Bleed Distance", 1, 200, 2, 80, D.bleedDist, PF_Precision_INTEGER, WCP_BLEEDDIST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Bleeding Tones", 5, 1, "From Preset|All Tones|Darks|Midtones|Lights", WCP_BLEEDRANGE);
    WC_SLIDER("Feathering (%)", 0, 200, 0, 100, D.feather, PF_Precision_INTEGER, WCP_FEATHER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Paper Tilt (low side)", 180, WCP_TILT);
    WC_SLIDER("Tilt Pull (%)", 0, 200, 0, 100, D.tiltPull, PF_Precision_INTEGER, WCP_TILTPULL);
    WC_END(WCP_T_WET_END);

    WC_TOPIC("Dry Brush", WCP_T_DRY);
    WC_SLIDER("Dry Brush (%)", 0, 200, 0, 100, D.dryBrush, PF_Precision_INTEGER, WCP_DRYBRUSH);
    WC_SLIDER("Light Range (%)", 0, 100, 0, 100, D.dryRange, PF_Precision_INTEGER, WCP_DRYRANGE);
    WC_SLIDER("Bristle Streak (%)", 0, 200, 0, 100, D.streak, PF_Precision_INTEGER, WCP_STREAK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Brush Angle", 100, WCP_BRUSHANGLE);
    WC_END(WCP_T_DRY_END);

    WC_TOPIC("Paper White", WCP_T_WHITE);
    WC_SLIDER("Reserve Whites Above (%)", 0, 100, 40, 100, D.reserve, PF_Precision_INTEGER, WCP_RESERVE);
    WC_SLIDER("Lifted Edge Softness (%)", 0, 100, 0, 100, D.liftSoft, PF_Precision_INTEGER, WCP_LIFT);
    WC_SLIDER("Unpainted Margin (%)", 0, 45, 0, 25, D.margin, PF_Precision_TENTHS, WCP_MARGIN);
    WC_SLIDER("Margin Roughness (%)", 0, 200, 0, 150, D.marginRough, PF_Precision_INTEGER, WCP_MARGINROUGH);
    WC_END(WCP_T_WHITE_END);

    WC_TOPIC("Line Work", WCP_T_LINE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Line Work", 5, 1, "From Preset|None|Pencil Underdrawing|Ink Line|Pencil and Ink", WCP_LINEMODE);
    WC_COLOR("Ink Colour", D.inkCol, WCP_INKCOL);
    WC_COLOR("Pencil Colour", D.pencilCol, WCP_PENCILCOL);
    WC_SLIDER("Line Strength (%)", 0, 300, 0, 150, D.lineStrength, PF_Precision_INTEGER, WCP_LINESTR);
    WC_SLIDER("Line Weight", 0.5, 20, 0.5, 8, D.lineWeight, PF_Precision_TENTHS, WCP_LINEWEIGHT);
    WC_SLIDER("Line Sensitivity (%)", 0, 100, 0, 100, D.lineSens, PF_Precision_INTEGER, WCP_LINESENS);
    WC_SLIDER("Pencil Tooth (%)", 0, 100, 0, 100, D.pencilTooth, PF_Precision_INTEGER, WCP_PENCILTOOTH);
    WC_END(WCP_T_LINE_END);

    WC_TOPIC("Splatter and Salt", WCP_T_SPLAT);
    WC_SLIDER("Splatter Drops", 0, 600, 0, 150, D.splatter, PF_Precision_INTEGER, WCP_SPLATTER);
    WC_SLIDER("Splatter Size", 1, 120, 2, 40, D.splatSize, PF_Precision_TENTHS, WCP_SPLATSIZE);
    WC_COLOR("Splatter Colour", D.splatCol, WCP_SPLATCOL);
    WC_SLIDER("Splatter Strength (%)", 0, 300, 0, 150, D.splatStrength, PF_Precision_INTEGER, WCP_SPLATSTR);
    WC_SLIDER("Salt (%)", 0, 300, 0, 150, D.salt, PF_Precision_INTEGER, WCP_SALT);
    WC_SLIDER("Salt Crystal Size", 1, 60, 2, 25, D.saltSize, PF_Precision_TENTHS, WCP_SALTSIZE);
    WC_END(WCP_T_SPLAT_END);

    WC_TOPIC("Paper", WCP_T_PAPER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Paper", 4, 1, "From Preset|Cold Press|Hot Press|Rough", WCP_PAPER);
    WC_COLOR("Paper Colour", D.paperCol, WCP_PAPERCOL);
    WC_SLIDER("Tooth (%)", 0, 200, 0, 100, D.tooth, PF_Precision_INTEGER, WCP_TOOTH);
    WC_SLIDER("Tooth Size (%)", 20, 500, 40, 300, D.toothSize, PF_Precision_INTEGER, WCP_TOOTHSIZE);
    WC_SLIDER("Raking Light (%)", 0, 300, 0, 150, D.relief, PF_Precision_INTEGER, WCP_RELIEF);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light Angle", 315, WCP_LIGHT);
    WC_SLIDER("Buckling (%)", 0, 200, 0, 100, D.buckle, PF_Precision_INTEGER, WCP_BUCKLE);
    WC_SLIDER("Buckle Size", 60, 2000, 100, 1000, D.buckleSize, PF_Precision_INTEGER, WCP_BUCKLESIZE);
    WC_SLIDER("Deckled Edge (%)", 0, 200, 0, 100, D.deckle, PF_Precision_INTEGER, WCP_DECKLE);
    WC_SLIDER("Deckle Roughness (%)", 0, 200, 0, 150, D.deckleRough, PF_Precision_INTEGER, WCP_DECKLEROUGH);
    WC_END(WCP_T_PAPER_END);

    WC_TOPIC("Boil", WCP_T_BOIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Boil", 5, 3, "Off|On 1s|On 2s|On 3s|On 4s", WCP_BOIL);
    WC_SLIDER("Boil Amount (%)", 0, 100, 0, 100, D.boilAmount, PF_Precision_INTEGER, WCP_BOILAMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Paper Boils Too", 0, 0, WCP_PAPERBOILS);
    WC_END(WCP_T_BOIL_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, WC_CMP_PAPER, "On Paper|Paint Only (clear paper)", WCP_COMPOSITE);
    WC_SLIDER("Original Mix (%)", 0, 100, 0, 100, D.origMix, PF_Precision_INTEGER, WCP_ORIGMIX);
    WC_SLIDER("Seed", 0, 1000, 0, 100, 7, PF_Precision_INTEGER, WCP_SEED);

    out_data->num_params = WCP_NUM_PARAMS;
    return PF_Err_NONE;
}

static void readColour(PF_ParamDef* params[], int id, float out[3]) {
    const PF_Pixel c = params[id]->u.cd.value;
    out[0] = c.red / 255.0f; out[1] = c.green / 255.0f; out[2] = c.blue / 255.0f;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[WCP_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0) return PF_Err_NONE;

    const WatercolorParams D;
    int preset = params[WCP_PRESET]->u.pd.value;
    if (preset < 1 || preset > WC_PRE_COUNT) preset = WC_PRE_LOOSE;
    WatercolorParams P = wcPreset(preset);

    // Sliders act on top of the preset: at their default they leave it alone.
    // Sizes are in pixels of a 1080-row frame; the renderer scales them by the
    // actual row count, which already carries AE's downsample factor.
#define WC_S(field, ID) P.field = wcApply(P.field, (float)params[ID]->u.fs_d.value, D.field)
    WC_S(dry, WCP_DRY);
    WC_S(simplify, WCP_SIMPLIFY);       WC_S(detail, WCP_DETAIL);
    WC_S(tonalSteps, WCP_STEPS);        WC_S(stepSoft, WCP_STEPSOFT);
    WC_S(lineRemoval, WCP_LINEREMOVE);  WC_S(wobble, WCP_WOBBLE);
    WC_S(wobbleSize, WCP_WOBBLESIZE);   WC_S(underwash, WCP_UNDERWASH);
    WC_S(underSpread, WCP_UNDERSPREAD); WC_S(darksStart, WCP_DARKSTART);
    WC_S(darksDepth, WCP_DARKDEPTH);
    WC_S(load, WCP_LOAD);               WC_S(chroma, WCP_CHROMA);
    WC_S(maxDark, WCP_MAXDARK);
    WC_S(edgeDark, WCP_EDGEDARK);       WC_S(edgeWidth, WCP_EDGEWIDTH);
    WC_S(interiorLight, WCP_INTERIOR);  WC_S(gapOverlap, WCP_GAPS);
    WC_S(gran, WCP_GRAN);               WC_S(grainSize, WCP_GRAINSIZE);
    WC_S(granA, WCP_GRANA);             WC_S(granB, WCP_GRANB);
    WC_S(granC, WCP_GRANC);             WC_S(floc, WCP_FLOC);
    WC_S(turb, WCP_TURB);               WC_S(turbSize, WCP_TURBSIZE);
    WC_S(blooms, WCP_BLOOMS);           WC_S(bloomSize, WCP_BLOOMSIZE);
    WC_S(bloomStrength, WCP_BLOOMSTR);  WC_S(bloomCrinkle, WCP_BLOOMCRINKLE);
    WC_S(bleed, WCP_BLEED);             WC_S(bleedDist, WCP_BLEEDDIST);
    WC_S(feather, WCP_FEATHER);         WC_S(tiltPull, WCP_TILTPULL);
    WC_S(dryBrush, WCP_DRYBRUSH);       WC_S(dryRange, WCP_DRYRANGE);
    WC_S(streak, WCP_STREAK);
    WC_S(reserve, WCP_RESERVE);         WC_S(liftSoft, WCP_LIFT);
    WC_S(margin, WCP_MARGIN);           WC_S(marginRough, WCP_MARGINROUGH);
    WC_S(lineStrength, WCP_LINESTR);    WC_S(lineWeight, WCP_LINEWEIGHT);
    WC_S(lineSens, WCP_LINESENS);       WC_S(pencilTooth, WCP_PENCILTOOTH);
    WC_S(splatter, WCP_SPLATTER);       WC_S(splatSize, WCP_SPLATSIZE);
    WC_S(splatStrength, WCP_SPLATSTR);  WC_S(salt, WCP_SALT);
    WC_S(saltSize, WCP_SALTSIZE);
    WC_S(tooth, WCP_TOOTH);             WC_S(toothSize, WCP_TOOTHSIZE);
    WC_S(relief, WCP_RELIEF);           WC_S(buckle, WCP_BUCKLE);
    WC_S(buckleSize, WCP_BUCKLESIZE);   WC_S(deckle, WCP_DECKLE);
    WC_S(deckleRough, WCP_DECKLEROUGH); WC_S(boilAmount, WCP_BOILAMT);
#undef WC_S

    // Not preset-driven: the user's value is the value.
    P.playMode  = params[WCP_PLAY]->u.pd.value;
    P.progress  = (float)params[WCP_PROGRESS]->u.fs_d.value;
    P.duration  = (float)params[WCP_DURATION]->u.fs_d.value;
    P.scale     = (float)params[WCP_SCALE]->u.fs_d.value;
    P.brushSize = (float)params[WCP_BRUSH]->u.fs_d.value;
    P.origMix   = (float)params[WCP_ORIGMIX]->u.fs_d.value;
    P.composite = params[WCP_COMPOSITE]->u.pd.value;
    P.seed      = (uint32_t)(int)params[WCP_SEED]->u.fs_d.value;
    P.tiltAngle  = (float)FIX_2_FLOAT(params[WCP_TILT]->u.ad.value);
    P.brushAngle = (float)FIX_2_FLOAT(params[WCP_BRUSHANGLE]->u.ad.value);
    P.lightAngle = (float)FIX_2_FLOAT(params[WCP_LIGHT]->u.ad.value);
    P.paperBoils = params[WCP_PAPERBOILS]->u.bd.value != 0;

    // Popups whose first entry defers to the preset.
    int v = params[WCP_COLMODE]->u.pd.value;    if (v > 1) P.colourMode = v - 1;
    v = params[WCP_BLEEDRANGE]->u.pd.value;     if (v > 1) P.bleedRange = v - 1;
    v = params[WCP_LINEMODE]->u.pd.value;       if (v > 1) P.lineMode = v - 1;
    v = params[WCP_PAPER]->u.pd.value;          if (v > 1) P.paper = v - 1;

    readColour(params, WCP_PIGA, P.pigA);       readColour(params, WCP_PIGB, P.pigB);
    readColour(params, WCP_PIGC, P.pigC);       readColour(params, WCP_MONO, P.mono);
    readColour(params, WCP_INKCOL, P.inkCol);   readColour(params, WCP_PENCILCOL, P.pencilCol);
    readColour(params, WCP_SPLATCOL, P.splatCol);
    readColour(params, WCP_PAPERCOL, P.paperCol);

    P.time = in_data->time_scale ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;

    // Boil holds a drawing for N frames and then re-draws it: a step, never a drift.
    const int hold = params[WCP_BOIL]->u.pd.value - 1;          // 0 = off
    P.boilStep = 0;
    if (hold > 0 && in_data->time_step > 0) {
        const A_long frame = (A_long)std::floor((double)in_data->current_time / (double)in_data->time_step + 0.5);
        P.boilStep = 1 + (int)std::floor((double)frame / (double)hold);
    }

    if (PF_Err err = renderWatercolor(P, src, dst, in_data)) return err;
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
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
