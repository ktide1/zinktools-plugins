/*
 * ZT Painterly — footage repainted as an oil or gouache painting, stroke by
 * stroke.
 *
 * None of the neighbours paints: ZT Oil Film is a thin-film sheen, ZT Brush Edge
 * roughens an outline, ZT Cel Boil wobbles a drawing, ZT Looks is a grade. This
 * one lays down a ground, blocks the picture in with an anisotropic Kuwahara
 * filter, then places individual brush strokes along the forms in passes from
 * large to small, keeps the thickness they leave as a height map, and lights
 * that as impasto on a canvas standing in comp 3D. All of it lives in
 * ZTFX_Painterly.h so tests/painterly_preview.cpp renders the same code.
 *
 * Presets scale: a preset is a full set of values, and every slider multiplies
 * its preset's value (slider / slider default), so the sliders at their
 * defaults give the preset exactly and still work as controls on top of it.
 *
 * Stroke timing: strokes belong to grid cells and reseed only on the chosen
 * step. With Hold Footage on Steps the picture being painted is also taken from
 * the first frame of the step (an earlier-frame checkout), which is what stops
 * the paint crawling on footage that moves every frame.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_Painterly.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    PNT_INPUT = 0,
    PNT_PRESET,
    PNT_T_PAINTON,
    PNT_PLAY, PNT_PROGRESS, PNT_AUTODUR, PNT_AUTOSTART, PNT_HOLDFIN, PNT_DRAWON,
    PNT_ORDER, PNT_LOOSE, PNT_STAGES,
    PNT_T_PAINTON_END,
    PNT_T_BRUSH,
    PNT_SHAPE, PNT_BRUSH, PNT_FALLOFF, PNT_PASSES, PNT_LEN, PNT_LENVAR, PNT_CURVE,
    PNT_FOLLOW, PNT_ANGLE, PNT_SCATTER, PNT_DETAIL, PNT_COVER, PNT_EDGE, PNT_FLOW,
    PNT_T_BRUSH_END,
    PNT_T_PAINT,
    PNT_LOAD, PNT_OPACITY, PNT_BRISTLE, PNT_BRCOUNT, PNT_DRY, PNT_WOBBLE, PNT_SOFT,
    PNT_WET, PNT_COLVAR, PNT_TWOTONE,
    PNT_T_PAINT_END,
    PNT_T_MASS,
    PNT_MASS, PNT_MSHARP, PNT_MANISO, PNT_BLOCKOP, PNT_SCRUB,
    PNT_T_MASS_END,
    PNT_T_IMP,
    PNT_IMPASTO, PNT_LANGLE, PNT_LELEV, PNT_SHADE, PNT_SPEC, PNT_GLOSS, PNT_LCOL,
    PNT_VARNISH, PNT_HSMOOTH,
    PNT_T_IMP_END,
    PNT_T_CANVAS,
    PNT_SURFACE, PNT_TEXSCALE, PNT_TEXDEPTH, PNT_SHOW, PNT_CANVASCOL, PNT_UNDERCOL,
    PNT_UNDEROP, PNT_UNDERVAL, PNT_BORDER,
    PNT_T_CANVAS_END,
    PNT_T_PAL,
    PNT_PALETTE, PNT_PAL1, PNT_PAL2, PNT_PAL3, PNT_PAL4, PNT_PALSTR, PNT_SAT,
    PNT_CONTRAST, PNT_WARMCOOL, PNT_HIGH, PNT_HTHRESH, PNT_HBRIGHT,
    PNT_T_PAL_END,
    PNT_T_TIME,
    PNT_TIMING, PNT_BOIL, PNT_HOLDFOOT,
    PNT_T_TIME_END,
    PNT_T_STUDIO,
    PNT_WALLCOL, PNT_WALLDEPTH, PNT_WALLSHADOW, PNT_DUST, PNT_DUSTSIZE,
    PNT_T_STUDIO_END,
    PNT_T_SPACE,
    PNT_USECAM, PNT_FOCAL,
    PNT_T_SPACE_END,
    PNT_COMPOSITE,
    PNT_SEED,
    PNT_NUM_PARAMS
};

// Which slider feeds which style value.
struct StyleMap { int param, field; };
static const StyleMap kStyleMap[] = {
    { PNT_BRUSH, PNF_BRUSH }, { PNT_FALLOFF, PNF_FALLOFF }, { PNT_PASSES, PNF_PASSES },
    { PNT_LEN, PNF_LEN }, { PNT_LENVAR, PNF_LENVAR }, { PNT_CURVE, PNF_CURVE },
    { PNT_FOLLOW, PNF_FOLLOW }, { PNT_SCATTER, PNF_SCATTER }, { PNT_DETAIL, PNF_DETAIL },
    { PNT_COVER, PNF_COVER }, { PNT_EDGE, PNF_EDGE },
    { PNT_LOAD, PNF_LOAD }, { PNT_OPACITY, PNF_OPACITY }, { PNT_BRISTLE, PNF_BRISTLE },
    { PNT_BRCOUNT, PNF_BRCOUNT }, { PNT_DRY, PNF_DRY }, { PNT_WOBBLE, PNF_WOBBLE },
    { PNT_SOFT, PNF_SOFT }, { PNT_WET, PNF_WET }, { PNT_COLVAR, PNF_COLVAR },
    { PNT_TWOTONE, PNF_TWOTONE },
    { PNT_MASS, PNF_MASS }, { PNT_MSHARP, PNF_MSHARP }, { PNT_MANISO, PNF_MANISO },
    { PNT_BLOCKOP, PNF_BLOCKOP }, { PNT_SCRUB, PNF_SCRUB },
    { PNT_IMPASTO, PNF_IMPASTO }, { PNT_SHADE, PNF_SHADE }, { PNT_SPEC, PNF_SPEC },
    { PNT_GLOSS, PNF_GLOSS }, { PNT_VARNISH, PNF_VARNISH }, { PNT_HSMOOTH, PNF_HSMOOTH },
    { PNT_TEXSCALE, PNF_TEXSCALE }, { PNT_TEXDEPTH, PNF_TEXDEPTH }, { PNT_SHOW, PNF_SHOW },
    { PNT_UNDEROP, PNF_UNDEROP }, { PNT_UNDERVAL, PNF_UNDERVAL }, { PNT_BORDER, PNF_BORDER },
    { PNT_PALSTR, PNF_PALSTR }, { PNT_SAT, PNF_SAT }, { PNT_CONTRAST, PNF_CONTRAST },
    { PNT_WARMCOOL, PNF_WARMCOOL }, { PNT_HIGH, PNF_HIGH }, { PNT_HTHRESH, PNF_HTHRESH },
    { PNT_HBRIGHT, PNF_HBRIGHT },
};

// Colour defaults, shared by ParamsSetup and the "did the user change it" test.
static const int kUnderRGB[3]  = { 153, 87, 48 };
static const int kCanvasRGB[3] = { 236, 228, 208 };

// A style slider: its limits and default come from the one table in the header.
#define PNT_STYLE(NAME, FIELD, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, pntRange(FIELD).lo, pntRange(FIELD).hi, \
                         pntRange(FIELD).lo, pntRange(FIELD).hi, pntRange(FIELD).def, \
                         PREC, 0, 0, ID)

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Painterly v%d.%d\rRepaints footage as an oil or gouache "
               "painting: a toned ground, blocked-in masses, then brush strokes "
               "laid along the forms from large to small, lit as impasto on a "
               "canvas in comp 3D. Progress paints it on in order.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY
                         | PF_OutFlag_WIDE_TIME_INPUT;      // Glo=6
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;     // Glo2=2
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", 8, 1,
                 "Oil Alla Prima|Thick Impasto|Gouache Flat|Impressionist Dabs|"
                 "Palette Knife|Dry Brush|Background Painting|Underpainting Only",
                 PNT_PRESET);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Paint-On", PNT_T_PAINTON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 4, 1,
                 "Auto Paint-On|Progress %|Finished Painting|Loop", PNT_PLAY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress (%)", 0, 100, 0, 100, 62,
                         PF_Precision_TENTHS, 0, 0, PNT_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Auto Duration (s)", 0.2, 60, 0.5, 12, 3,
                         PF_Precision_TENTHS, 0, 0, PNT_AUTODUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Auto Start (%)", 0, 100, 0, 100, 30,
                         PF_Precision_INTEGER, 0, 0, PNT_AUTOSTART);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Loop Hold (s)", 0, 60, 0, 10, 2,
                         PF_Precision_TENTHS, 0, 0, PNT_HOLDFIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stroke Draw-On (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, PNT_DRAWON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Paint Order", 5, 5,
                 "Random|Top to Bottom|Left to Right|Centre Out|Dark to Light",
                 PNT_ORDER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Order Looseness (%)", 0, 100, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, PNT_LOOSE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Stages", 5, 1,
                 "From Preset|All Stages|Underpainting Only|Through Block-In|No Highlights",
                 PNT_STAGES);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_PAINTON_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Brush", PNT_T_BRUSH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Brush Shape", 7, 1,
                 "From Preset|Flat Bristle|Round|Filbert|Palette Knife|Dab|Fan",
                 PNT_SHAPE);
    PNT_STYLE("Brush Size", PNF_BRUSH, PF_Precision_INTEGER, PNT_BRUSH);
    PNT_STYLE("Size Step per Pass (%)", PNF_FALLOFF, PF_Precision_INTEGER, PNT_FALLOFF);
    PNT_STYLE("Passes", PNF_PASSES, PF_Precision_INTEGER, PNT_PASSES);
    PNT_STYLE("Stroke Length (x width)", PNF_LEN, PF_Precision_TENTHS, PNT_LEN);
    PNT_STYLE("Length Variation (%)", PNF_LENVAR, PF_Precision_INTEGER, PNT_LENVAR);
    PNT_STYLE("Curvature (%)", PNF_CURVE, PF_Precision_INTEGER, PNT_CURVE);
    PNT_STYLE("Follow Forms (%)", PNF_FOLLOW, PF_Precision_INTEGER, PNT_FOLLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Brush Angle", 60, PNT_ANGLE);
    PNT_STYLE("Angle Scatter", PNF_SCATTER, PF_Precision_INTEGER, PNT_SCATTER);
    PNT_STYLE("Detail Sensitivity (%)", PNF_DETAIL, PF_Precision_INTEGER, PNT_DETAIL);
    PNT_STYLE("Coverage (%)", PNF_COVER, PF_Precision_INTEGER, PNT_COVER);
    PNT_STYLE("Edge Respect (%)", PNF_EDGE, PF_Precision_INTEGER, PNT_EDGE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Flow Smoothing", 1, 60, 1, 40, 10,
                         PF_Precision_TENTHS, 0, 0, PNT_FLOW);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_BRUSH_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Paint", PNT_T_PAINT);
    PNT_STYLE("Paint Load (%)", PNF_LOAD, PF_Precision_INTEGER, PNT_LOAD);
    PNT_STYLE("Opacity (%)", PNF_OPACITY, PF_Precision_INTEGER, PNT_OPACITY);
    PNT_STYLE("Bristle Streaks (%)", PNF_BRISTLE, PF_Precision_INTEGER, PNT_BRISTLE);
    PNT_STYLE("Bristle Count", PNF_BRCOUNT, PF_Precision_INTEGER, PNT_BRCOUNT);
    PNT_STYLE("Dry Brush (%)", PNF_DRY, PF_Precision_INTEGER, PNT_DRY);
    PNT_STYLE("Edge Wobble (%)", PNF_WOBBLE, PF_Precision_INTEGER, PNT_WOBBLE);
    PNT_STYLE("Edge Softness (%)", PNF_SOFT, PF_Precision_INTEGER, PNT_SOFT);
    PNT_STYLE("Wet Blend (%)", PNF_WET, PF_Precision_INTEGER, PNT_WET);
    PNT_STYLE("Broken Colour (%)", PNF_COLVAR, PF_Precision_INTEGER, PNT_COLVAR);
    PNT_STYLE("Two-Tone Load (%)", PNF_TWOTONE, PF_Precision_INTEGER, PNT_TWOTONE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_PAINT_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Block-In Masses", PNT_T_MASS);
    PNT_STYLE("Mass Size", PNF_MASS, PF_Precision_TENTHS, PNT_MASS);
    PNT_STYLE("Mass Edge Sharpness (%)", PNF_MSHARP, PF_Precision_INTEGER, PNT_MSHARP);
    PNT_STYLE("Mass Follows Forms (%)", PNF_MANISO, PF_Precision_INTEGER, PNT_MANISO);
    PNT_STYLE("Block-In Opacity (%)", PNF_BLOCKOP, PF_Precision_INTEGER, PNT_BLOCKOP);
    PNT_STYLE("Scrub Texture (%)", PNF_SCRUB, PF_Precision_INTEGER, PNT_SCRUB);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_MASS_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Impasto & Light", PNT_T_IMP);
    PNT_STYLE("Impasto Height (%)", PNF_IMPASTO, PF_Precision_INTEGER, PNT_IMPASTO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light Angle", -45, PNT_LANGLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Light Elevation", 5, 89, 5, 89, 38,
                         PF_Precision_INTEGER, 0, 0, PNT_LELEV);
    PNT_STYLE("Relief Shading (%)", PNF_SHADE, PF_Precision_INTEGER, PNT_SHADE);
    PNT_STYLE("Specular (%)", PNF_SPEC, PF_Precision_INTEGER, PNT_SPEC);
    PNT_STYLE("Gloss (%)", PNF_GLOSS, PF_Precision_INTEGER, PNT_GLOSS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Light Colour", 255, 247, 230, PNT_LCOL);
    PNT_STYLE("Varnish (%)", PNF_VARNISH, PF_Precision_INTEGER, PNT_VARNISH);
    PNT_STYLE("Relief Smoothing", PNF_HSMOOTH, PF_Precision_TENTHS, PNT_HSMOOTH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_IMP_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Canvas & Ground", PNT_T_CANVAS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Surface", 6, 1,
                 "From Preset|Canvas Weave|Coarse Linen|Wood Panel|Cold-Press Paper|Smooth Board",
                 PNT_SURFACE);
    PNT_STYLE("Texture Scale", PNF_TEXSCALE, PF_Precision_TENTHS, PNT_TEXSCALE);
    PNT_STYLE("Texture Depth (%)", PNF_TEXDEPTH, PF_Precision_INTEGER, PNT_TEXDEPTH);
    PNT_STYLE("Show Through Thin Paint (%)", PNF_SHOW, PF_Precision_INTEGER, PNT_SHOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Canvas Colour", kCanvasRGB[0], kCanvasRGB[1], kCanvasRGB[2], PNT_CANVASCOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Underpainting Colour", kUnderRGB[0], kUnderRGB[1], kUnderRGB[2], PNT_UNDERCOL);
    PNT_STYLE("Underpainting Opacity (%)", PNF_UNDEROP, PF_Precision_INTEGER, PNT_UNDEROP);
    PNT_STYLE("Underpainting Values (%)", PNF_UNDERVAL, PF_Precision_INTEGER, PNT_UNDERVAL);
    PNT_STYLE("Bare Border", PNF_BORDER, PF_Precision_INTEGER, PNT_BORDER);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_CANVAS_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Palette", PNT_T_PAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Limited Palette", 8, 1,
                 "From Preset|Full Colour|Ochre, Vermilion, Black|Earth Colours|"
                 "Primary Triad|Cool Night|Pastel Gouache|Custom Four",
                 PNT_PALETTE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Custom Pigment 1", 217, 64, 38, PNT_PAL1);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Custom Pigment 2", 242, 191, 51, PNT_PAL2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Custom Pigment 3", 38, 77, 153, PNT_PAL3);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Custom Pigment 4", 26, 26, 31, PNT_PAL4);
    PNT_STYLE("Palette Strength (%)", PNF_PALSTR, PF_Precision_INTEGER, PNT_PALSTR);
    PNT_STYLE("Saturation (%)", PNF_SAT, PF_Precision_INTEGER, PNT_SAT);
    PNT_STYLE("Value Contrast (%)", PNF_CONTRAST, PF_Precision_INTEGER, PNT_CONTRAST);
    PNT_STYLE("Warm Lights / Cool Shadows (%)", PNF_WARMCOOL, PF_Precision_INTEGER, PNT_WARMCOOL);
    PNT_STYLE("Highlight Strokes (%)", PNF_HIGH, PF_Precision_INTEGER, PNT_HIGH);
    PNT_STYLE("Highlight Threshold (%)", PNF_HTHRESH, PF_Precision_INTEGER, PNT_HTHRESH);
    PNT_STYLE("Highlight Brightness (%)", PNF_HBRIGHT, PF_Precision_INTEGER, PNT_HBRIGHT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_PAL_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Stroke Timing", PNT_T_TIME);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Repaint", 5, 2, "On 1s|On 2s|On 3s|On 4s|Held", PNT_TIMING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Boil (%)", 0, 100, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, PNT_BOIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Hold Footage on Steps", 1, 0, PNT_HOLDFOOT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_TIME_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Studio", PNT_T_STUDIO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Wall Colour", 92, 89, 87, PNT_WALLCOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wall Distance", 0, 2000, 0, 600, 60,
                         PF_Precision_INTEGER, 0, 0, PNT_WALLDEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wall Shadow (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, PNT_WALLSHADOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Dust Motes (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, PNT_DUST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Dust Size", 0.5, 20, 0.5, 12, 3,
                         PF_Precision_TENTHS, 0, 0, PNT_DUSTSIZE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_STUDIO_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("3D Space", PNT_T_SPACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, PNT_USECAM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Focal Length (no camera)", 200, 4000, 300, 2000, 1200,
                         PF_Precision_INTEGER, 0, 0, PNT_FOCAL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PNT_T_SPACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 3, 1,
                 "Painting on Canvas|Paint Only (Alpha)|Impasto Height Matte",
                 PNT_COMPOSITE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 1000, 0, 100, 7,
                         PF_Precision_INTEGER, 0, 0, PNT_SEED);

    out_data->num_params = PNT_NUM_PARAMS;
    return PF_Err_NONE;
}

static void readCol(const PF_ParamDef* p, float* out) {
    const PF_Pixel c = p->u.cd.value;
    out[0] = c.red / 255.0f; out[1] = c.green / 255.0f; out[2] = c.blue / 255.0f;
}
static bool colIs(const PF_ParamDef* p, const int* rgb) {
    const PF_Pixel c = p->u.cd.value;
    return c.red == rgb[0] && c.green == rgb[1] && c.blue == rgb[2];
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[PNT_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    PainterlyParams P;
    for (size_t i = 0; i < sizeof(kStyleMap) / sizeof(kStyleMap[0]); ++i)
        P.f[kStyleMap[i].field] = (float)params[kStyleMap[i].param]->u.fs_d.value;

    P.preset  = params[PNT_PRESET]->u.pd.value;
    P.shape   = params[PNT_SHAPE]->u.pd.value - 1;      // 0 = from preset
    P.surface = params[PNT_SURFACE]->u.pd.value - 1;
    P.palette = params[PNT_PALETTE]->u.pd.value - 1;
    P.stages  = params[PNT_STAGES]->u.pd.value - 1;
    readCol(params[PNT_UNDERCOL], P.underCol);
    readCol(params[PNT_CANVASCOL], P.canvasCol);
    P.underColSet  = !colIs(params[PNT_UNDERCOL], kUnderRGB);
    P.canvasColSet = !colIs(params[PNT_CANVASCOL], kCanvasRGB);

    P.playMode     = params[PNT_PLAY]->u.pd.value;
    P.progress     = (float)params[PNT_PROGRESS]->u.fs_d.value / 100.0f;
    P.autoDur      = (float)params[PNT_AUTODUR]->u.fs_d.value;
    P.autoStart    = (float)params[PNT_AUTOSTART]->u.fs_d.value / 100.0f;
    P.holdFinished = (float)params[PNT_HOLDFIN]->u.fs_d.value;
    P.drawOn       = (float)params[PNT_DRAWON]->u.fs_d.value / 100.0f;
    P.order        = params[PNT_ORDER]->u.pd.value;
    P.orderLoose   = (float)params[PNT_LOOSE]->u.fs_d.value / 100.0f;

    // AE's 0 degrees points up; the renderer wants a plain direction angle
    P.brushAngle = (float)FIX_2_FLOAT(params[PNT_ANGLE]->u.ad.value) * kPI / 180.0f - kPI * 0.5f;
    P.flowSmooth = (float)params[PNT_FLOW]->u.fs_d.value;
    P.lightAngle = (float)FIX_2_FLOAT(params[PNT_LANGLE]->u.ad.value) * kPI / 180.0f;
    P.lightElev  = (float)params[PNT_LELEV]->u.fs_d.value;
    readCol(params[PNT_LCOL], P.lightCol);
    readCol(params[PNT_PAL1], P.custom[0]);
    readCol(params[PNT_PAL2], P.custom[1]);
    readCol(params[PNT_PAL3], P.custom[2]);
    readCol(params[PNT_PAL4], P.custom[3]);

    P.timing = params[PNT_TIMING]->u.pd.value;
    P.boil   = (float)params[PNT_BOIL]->u.fs_d.value / 100.0f;

    readCol(params[PNT_WALLCOL], P.wallCol);
    P.wallDepth  = (float)params[PNT_WALLDEPTH]->u.fs_d.value;
    P.wallShadow = (float)params[PNT_WALLSHADOW]->u.fs_d.value / 100.0f;
    P.dust       = (float)params[PNT_DUST]->u.fs_d.value / 100.0f;
    P.dustSize   = (float)params[PNT_DUSTSIZE]->u.fs_d.value;

    P.output = params[PNT_COMPOSITE]->u.pd.value;
    P.seed   = (uint32_t)(int)params[PNT_SEED]->u.fs_d.value + 1u;
    P.time   = in_data->time_scale ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    P.fps    = (in_data->time_step > 0 && in_data->time_scale)
             ? (float)in_data->time_scale / (float)in_data->time_step : 24.0f;

    // Sizes inside the renderer scale with the buffer height, which already
    // carries the downsample factor, so no pixel value needs ds here.
    P.cam = readCamAE(in_data, (float)w, (float)h,
                      (float)params[PNT_FOCAL]->u.fs_d.value,
                      params[PNT_USECAM]->u.bd.value != 0);

    // Paint from the first frame of the step, so the picture under the strokes
    // holds still for as long as the strokes do.
    PF_ParamDef held;
    bool checkedOut = false;
    AEFX_CLR_STRUCT(held);
    const bool holdFoot = params[PNT_HOLDFOOT]->u.bd.value != 0;
    if (holdFoot && P.timing >= 2 && P.timing <= 4 && in_data->time_step > 0) {
        const A_long frame = in_data->current_time / in_data->time_step;
        const A_long first = (frame / P.timing) * P.timing;
        if (first != frame && frame > 0) {
            const PF_Err cerr = PF_CHECKOUT_PARAM(in_data, PNT_INPUT, first * in_data->time_step,
                                                  in_data->time_step, in_data->time_scale, &held);
            if (!cerr) {
                checkedOut = true;
                if (held.u.ld.data && held.u.ld.width == src.w && held.u.ld.height == src.h)
                    src.init(&held.u.ld);
            }
        }
    }

    // the checkout is returned on every path, a throw included
    PF_Err err = PF_Err_NONE;
    try { renderPainterly(P, src, dst); }
    catch (...) { err = PF_Err_OUT_OF_MEMORY; }

    if (checkedOut) PF_CHECKIN_PARAM(in_data, &held);
    return err;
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
