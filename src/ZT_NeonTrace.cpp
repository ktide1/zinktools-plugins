/*
 * ZT Neon Trace — neon contour rings traced round a cut-out figure.
 *
 * The rhythm-game cut-out look: a glowing tube that follows the silhouette but
 * sits slightly off it, further rings stepping outward, thinner coloured lines
 * on the detail inside the figure, halftone dots in the light tones, a one-hue
 * flood on the first frames, and the backdrop dimmed and blurred behind.
 *
 * ZT Glow Edges and ZT Outline Ink are three-slider edge filters; ZT Spirit
 * Edge and ZT Nichirin Edge run energy along a line the user places. This one
 * builds an exact distance field of the silhouette (layer alpha, a matte layer,
 * a luma key, or luminance edges for un-keyed footage), draws offset rings from
 * it, and gives every ring pixel an arc position along the silhouette so dashes,
 * pulses, a draw-on and tube flicker can travel ALONG the contour.
 *
 * Progress is the one control to keyframe: 0 is the untouched layer, the first
 * part writes the line round the figure (Trace Span) while the ignite stage
 * swells and floods it, and 100 is the settled look. Play Mode can run that off
 * the clock instead.
 *
 * Every element sits at its own depth in comp space — backdrop, glow plate,
 * ring N behind ring N-1, figure, sparks toward the lens — so a comp camera
 * move pulls them apart. All geometry and shading is in ZTFX_NeonTrace.h.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_NeonTrace.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    NT_INPUT = 0,
    NT_PLAY,
    NT_PROGRESS,
    NT_DURATION,

    NT_T_SIL,
    NT_SOURCE,
    NT_MATTE,
    NT_THRESHOLD,
    NT_INVERT,
    NT_SIMPLIFY,
    NT_T_SIL_END,

    NT_T_RINGS,
    NT_RINGS,
    NT_OFFSET,
    NT_GAP,
    NT_WIDTH,
    NT_BRIGHTFALL,
    NT_COL1,
    NT_COL2,
    NT_COL3,
    NT_COL4,
    NT_T_RINGS_END,

    NT_T_TUBE,
    NT_CORE,
    NT_BRIGHT,
    NT_HALO,
    NT_BLOOMR,
    NT_BLOOM,
    NT_T_TUBE_END,

    NT_T_FLOW,
    NT_DASHES,
    NT_DASHLEN,
    NT_DASHSPEED,
    NT_PULSES,
    NT_PULSELEN,
    NT_PULSESPEED,
    NT_FLICKER,
    NT_SECTION,
    NT_TRACESPAN,
    NT_HEADGLOW,
    NT_T_FLOW_END,

    NT_T_IGNITE,
    NT_OVERDRIVE,
    NT_IGNFLOOD,
    NT_T_IGNITE_END,

    NT_T_INNER,
    NT_INNER_ON,
    NT_INNER_COL,
    NT_INNER_SENS,
    NT_INNER_WIDTH,
    NT_INNER_TONE,
    NT_INNER_INSET,
    NT_T_INNER_END,

    NT_T_HT,
    NT_HT_ON,
    NT_HT_LO,
    NT_HT_HI,
    NT_HT_PITCH,
    NT_HT_SIZE,
    NT_HT_ANGLE,
    NT_HT_COL,
    NT_HT_OPACITY,
    NT_T_HT_END,

    NT_T_FIG,
    NT_DUOTONE,
    NT_SHADOW_COL,
    NT_HIGH_COL,
    NT_FLOOD,
    NT_FLOOD_COL,
    NT_T_FIG_END,

    NT_T_BD,
    NT_BD_LAYER,
    NT_BD_DIM,
    NT_BD_BLUR,
    NT_BD_TINTCOL,
    NT_BD_TINT,
    NT_BD_SCRIM,
    NT_T_BD_END,

    NT_T_EXTRA,
    NT_PLATE,
    NT_PLATE_SIZE,
    NT_PLATE_COL,
    NT_SPARKS,
    NT_SPARK_SIZE,
    NT_SPARK_TRAVEL,
    NT_SPARK_LIFE,
    NT_SPARK_COL,
    NT_T_EXTRA_END,

    NT_T_DEPTH,
    NT_RING_Z,
    NT_RING_ZSTEP,
    NT_PLATE_Z,
    NT_BD_Z,
    NT_SPARK_Z,
    NT_FOG,
    NT_DOF,
    NT_FOCUS,
    NT_FOLLOW,
    NT_T_DEPTH_END,

    NT_T_SPACE,
    NT_USECAM,
    NT_FOCAL,
    NT_T_SPACE_END,

    NT_COMPOSITE,
    NT_SEED,
    NT_NUM_PARAMS
};

enum { NT_CMP_OVER = 1, NT_CMP_ONLY };

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Neon Trace v%d.%d\rNeon contour rings traced round a cut-out "
               "figure from its distance field, with energy that flows along "
               "the line, inner detail lines, halftone, a flood stage and a "
               "dimmed backdrop, layered in comp depth.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY
                         | PF_OutFlag_I_EXPAND_BUFFER;      // Glo=516
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;     // Glo2=2
    return PF_Err_NONE;
}

static void colour3(const PF_ParamDef* p, float c[3]) {
    c[0] = p->u.cd.value.red / 255.0f;
    c[1] = p->u.cd.value.green / 255.0f;
    c[2] = p->u.cd.value.blue / 255.0f;
}

// Fill the params struct in FULL-RES units. Shared by FrameSetup (which needs
// the reach of the glow to size the buffer) and Render.
static void ReadParams(PF_InData* in_data, PF_ParamDef* params[], NeonTraceParams& P) {
    auto f = [&](int id) { return (float)params[id]->u.fs_d.value; };
    auto pc = [&](int id) { return (float)params[id]->u.fs_d.value / 100.0f; };
    auto on = [&](int id) { return params[id]->u.bd.value != 0; };

    P.time = in_data->time_scale
        ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    P.progress = neonTraceProgress(params[NT_PLAY]->u.pd.value, pc(NT_PROGRESS),
                                   P.time, f(NT_DURATION));
    P.seed = (uint32_t)(int)f(NT_SEED) + 1u;
    P.neonOnly = params[NT_COMPOSITE]->u.pd.value == NT_CMP_ONLY;

    P.source = params[NT_SOURCE]->u.pd.value;
    P.threshold = pc(NT_THRESHOLD);
    P.invert = on(NT_INVERT);
    P.simplify = f(NT_SIMPLIFY);

    P.rings = (int)f(NT_RINGS);
    P.offset = f(NT_OFFSET);
    P.gap = f(NT_GAP);
    P.width = f(NT_WIDTH);
    P.brightFall = pc(NT_BRIGHTFALL);
    colour3(params[NT_COL1], P.ringCol[0]);
    colour3(params[NT_COL2], P.ringCol[1]);
    colour3(params[NT_COL3], P.ringCol[2]);
    colour3(params[NT_COL4], P.ringCol[3]);

    P.core = pc(NT_CORE);
    P.brightness = pc(NT_BRIGHT);
    P.haloSize = f(NT_HALO);
    P.bloomRadius = f(NT_BLOOMR);
    P.bloom = pc(NT_BLOOM);

    P.dashes = on(NT_DASHES);
    P.dashLen = f(NT_DASHLEN);
    P.dashSpeed = f(NT_DASHSPEED);
    P.pulses = (int)f(NT_PULSES);
    P.pulseLen = f(NT_PULSELEN);
    P.pulseSpeed = f(NT_PULSESPEED);
    P.flicker = pc(NT_FLICKER);
    P.section = f(NT_SECTION);
    P.traceSpan = pc(NT_TRACESPAN);
    P.headGlow = pc(NT_HEADGLOW);

    P.overdrive = pc(NT_OVERDRIVE);
    P.igniteFlood = pc(NT_IGNFLOOD);

    P.inner = on(NT_INNER_ON);
    colour3(params[NT_INNER_COL], P.innerCol);
    P.innerSens = pc(NT_INNER_SENS);
    P.innerWidth = f(NT_INNER_WIDTH);
    P.innerToneHi = pc(NT_INNER_TONE);
    P.innerInset = f(NT_INNER_INSET);

    P.halftone = on(NT_HT_ON);
    P.htLo = pc(NT_HT_LO);
    P.htHi = pc(NT_HT_HI);
    P.htPitch = f(NT_HT_PITCH);
    P.htSize = pc(NT_HT_SIZE);
    P.htAngle = (float)FIX_2_FLOAT(params[NT_HT_ANGLE]->u.ad.value) * kPI / 180.0f;
    colour3(params[NT_HT_COL], P.htCol);
    P.htOpacity = pc(NT_HT_OPACITY);

    P.duotone = pc(NT_DUOTONE);
    colour3(params[NT_SHADOW_COL], P.shadowCol);
    colour3(params[NT_HIGH_COL], P.highCol);
    P.flood = pc(NT_FLOOD);
    colour3(params[NT_FLOOD_COL], P.floodCol);

    P.bdDim = pc(NT_BD_DIM);
    P.bdBlur = f(NT_BD_BLUR);
    colour3(params[NT_BD_TINTCOL], P.bdTintCol);
    P.bdTint = pc(NT_BD_TINT);
    P.scrim = pc(NT_BD_SCRIM);

    P.plate = pc(NT_PLATE);
    P.plateSize = f(NT_PLATE_SIZE);
    colour3(params[NT_PLATE_COL], P.plateCol);
    P.sparks = (int)f(NT_SPARKS);
    P.sparkSize = f(NT_SPARK_SIZE);
    P.sparkTravel = f(NT_SPARK_TRAVEL);
    P.sparkLife = f(NT_SPARK_LIFE);
    colour3(params[NT_SPARK_COL], P.sparkCol);

    P.ringZ = f(NT_RING_Z);
    P.ringZStep = f(NT_RING_ZSTEP);
    P.plateZ = f(NT_PLATE_Z);
    P.backdropZ = f(NT_BD_Z);
    P.sparkZ = f(NT_SPARK_Z);
    P.fog = pc(NT_FOG);
    P.dof = pc(NT_DOF);
    P.focusZ = f(NT_FOCUS);
    P.figureFollows = on(NT_FOLLOW);
}

static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef*) {
    NeonTraceParams P;
    ReadParams(in_data, params, P);
    const float m = neonTraceReach(P);                      // full-res px, clamped
    const A_long mx = (A_long)(m * dsx(in_data) + 0.5f);
    const A_long my = (A_long)(m * dsy(in_data) + 0.5f);
    out_data->width  = params[NT_INPUT]->u.ld.width  + mx * 2;
    out_data->height = params[NT_INPUT]->u.ld.height + my * 2;
    out_data->origin.h = (A_short)std::min<A_long>(mx, 32767);
    out_data->origin.v = (A_short)std::min<A_long>(my, 32767);
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

#define NT_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)
#define NT_COLOR(NAME, RR, GG, BB, ID) \
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR(NAME, RR, GG, BB, ID)
#define NT_CHECK(NAME, DFLT, ID) \
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX(NAME, DFLT, 0, ID)
#define NT_TOPIC(NAME, ID) AEFX_CLR_STRUCT(def); PF_ADD_TOPIC(NAME, ID)
#define NT_TOPIC_END(ID)   AEFX_CLR_STRUCT(def); PF_END_TOPIC(ID)

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 3, 1, "Progress %|Auto (from layer start)|Loop", NT_PLAY);
    NT_SLIDER("Progress (%)", 0, 100, 0, 100, 100, PF_Precision_TENTHS, NT_PROGRESS);
    NT_SLIDER("Duration (sec)", 0.05, 30, 0.1, 5, 1.2, PF_Precision_HUNDREDTHS, NT_DURATION);

    NT_TOPIC("Silhouette", NT_T_SIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Read Silhouette From", 5, 1,
                 "Layer Alpha|Matte Layer Alpha|Matte Layer Luma|Luma Key|Luminance Edges",
                 NT_SOURCE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Matte Layer", PF_LayerDefault_NONE, NT_MATTE);
    NT_SLIDER("Threshold (%)", 2, 98, 2, 98, 50, PF_Precision_INTEGER, NT_THRESHOLD);
    NT_CHECK("Invert", 0, NT_INVERT);
    NT_SLIDER("Round Off Contour", 0, 40, 0, 16, 1.5, PF_Precision_TENTHS, NT_SIMPLIFY);
    NT_TOPIC_END(NT_T_SIL_END);

    NT_TOPIC("Contour Rings", NT_T_RINGS);
    NT_SLIDER("Rings", 0, 4, 0, 4, 2, PF_Precision_INTEGER, NT_RINGS);
    NT_SLIDER("Gap From Figure", -80, 300, -20, 80, 8, PF_Precision_TENTHS, NT_OFFSET);
    NT_SLIDER("Ring Spacing", 0, 300, 0, 80, 7, PF_Precision_TENTHS, NT_GAP);
    NT_SLIDER("Tube Width", 0.5, 60, 0.5, 20, 11, PF_Precision_TENTHS, NT_WIDTH);
    NT_SLIDER("Outer Ring Fade (%)", 0, 95, 0, 95, 60, PF_Precision_INTEGER, NT_BRIGHTFALL);
    NT_COLOR("Ring 1", 133, 20, 255, NT_COL1);
    NT_COLOR("Ring 2", 51, 84, 255, NT_COL2);
    NT_COLOR("Ring 3", 255, 56, 199, NT_COL3);
    NT_COLOR("Ring 4", 51, 224, 255, NT_COL4);
    NT_TOPIC_END(NT_T_RINGS_END);

    NT_TOPIC("Neon Tube", NT_T_TUBE);
    NT_SLIDER("Hot Core (%)", 0, 100, 0, 100, 6, PF_Precision_INTEGER, NT_CORE);
    NT_SLIDER("Brightness (%)", 0, 400, 0, 200, 100, PF_Precision_INTEGER, NT_BRIGHT);
    NT_SLIDER("Halo Size", 0.5, 120, 0.5, 40, 9, PF_Precision_TENTHS, NT_HALO);
    NT_SLIDER("Bloom Radius", 0, 300, 0, 120, 34, PF_Precision_INTEGER, NT_BLOOMR);
    NT_SLIDER("Bloom (%)", 0, 300, 0, 200, 55, PF_Precision_INTEGER, NT_BLOOM);
    NT_TOPIC_END(NT_T_TUBE_END);

    NT_TOPIC("Energy Flow", NT_T_FLOW);
    NT_CHECK("Dashes", 0, NT_DASHES);
    NT_SLIDER("Dash Length", 4, 800, 10, 300, 70, PF_Precision_INTEGER, NT_DASHLEN);
    NT_SLIDER("Dash Speed", -3000, 3000, -600, 600, 140, PF_Precision_INTEGER, NT_DASHSPEED);
    NT_SLIDER("Pulses Per Loop", 0, 8, 0, 8, 2, PF_Precision_INTEGER, NT_PULSES);
    NT_SLIDER("Pulse Length", 4, 2000, 20, 800, 200, PF_Precision_INTEGER, NT_PULSELEN);
    NT_SLIDER("Pulse Speed", -6000, 6000, -1500, 1500, 520, PF_Precision_INTEGER, NT_PULSESPEED);
    NT_SLIDER("Tube Flicker (%)", 0, 100, 0, 100, 20, PF_Precision_INTEGER, NT_FLICKER);
    NT_SLIDER("Tube Section Length", 20, 3000, 40, 1000, 240, PF_Precision_INTEGER, NT_SECTION);
    NT_SLIDER("Trace Span (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, NT_TRACESPAN);
    NT_SLIDER("Trace Head Glow (%)", 0, 500, 0, 300, 150, PF_Precision_INTEGER, NT_HEADGLOW);
    NT_TOPIC_END(NT_T_FLOW_END);

    NT_TOPIC("Ignite", NT_T_IGNITE);
    NT_SLIDER("Ignite Overdrive (%)", 0, 600, 0, 400, 200, PF_Precision_INTEGER, NT_OVERDRIVE);
    NT_SLIDER("Ignite Flood (%)", 0, 100, 0, 100, 80, PF_Precision_INTEGER, NT_IGNFLOOD);
    NT_TOPIC_END(NT_T_IGNITE_END);

    NT_TOPIC("Inner Lines", NT_T_INNER);
    NT_CHECK("Inner Lines", 1, NT_INNER_ON);
    NT_COLOR("Inner Line Colour", 255, 15, 115, NT_INNER_COL);
    NT_SLIDER("Detail Pickup (%)", 0, 100, 0, 100, 55, PF_Precision_INTEGER, NT_INNER_SENS);
    NT_SLIDER("Inner Line Width", 0.5, 20, 0.5, 8, 3.6, PF_Precision_TENTHS, NT_INNER_WIDTH);
    NT_SLIDER("Only In Tones Below (%)", 0, 110, 0, 110, 45, PF_Precision_INTEGER, NT_INNER_TONE);
    NT_SLIDER("Keep Off Silhouette", 0, 100, 0, 30, 5, PF_Precision_TENTHS, NT_INNER_INSET);
    NT_TOPIC_END(NT_T_INNER_END);

    NT_TOPIC("Halftone", NT_T_HT);
    NT_CHECK("Halftone Dots", 1, NT_HT_ON);
    NT_SLIDER("Tones From (%)", 0, 100, 0, 100, 55, PF_Precision_INTEGER, NT_HT_LO);
    NT_SLIDER("Tones To (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, NT_HT_HI);
    NT_SLIDER("Dot Pitch", 2, 80, 3, 30, 4.5, PF_Precision_TENTHS, NT_HT_PITCH);
    NT_SLIDER("Dot Size (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, NT_HT_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Screen Angle", 45, NT_HT_ANGLE);
    NT_COLOR("Dot Colour", 26, 23, 61, NT_HT_COL);
    NT_SLIDER("Dot Opacity (%)", 0, 100, 0, 100, 45, PF_Precision_INTEGER, NT_HT_OPACITY);
    NT_TOPIC_END(NT_T_HT_END);

    NT_TOPIC("Figure Colour", NT_T_FIG);
    NT_SLIDER("Duotone (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, NT_DUOTONE);
    NT_COLOR("Duotone Shadows", 10, 5, 41, NT_SHADOW_COL);
    NT_COLOR("Duotone Highlights", 255, 79, 161, NT_HIGH_COL);
    NT_SLIDER("Flood (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, NT_FLOOD);
    NT_COLOR("Flood Colour", 26, 51, 255, NT_FLOOD_COL);
    NT_TOPIC_END(NT_T_FIG_END);

    NT_TOPIC("Backdrop", NT_T_BD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Backdrop Layer", PF_LayerDefault_NONE, NT_BD_LAYER);
    NT_SLIDER("Backdrop Dim (%)", 0, 100, 0, 100, 45, PF_Precision_INTEGER, NT_BD_DIM);
    NT_SLIDER("Backdrop Blur", 0, 300, 0, 80, 14, PF_Precision_TENTHS, NT_BD_BLUR);
    NT_COLOR("Backdrop Tint", 20, 69, 89, NT_BD_TINTCOL);
    NT_SLIDER("Tint Amount (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, NT_BD_TINT);
    NT_SLIDER("Dark Scrim (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, NT_BD_SCRIM);
    NT_TOPIC_END(NT_T_BD_END);

    NT_TOPIC("Glow Plate & Sparks", NT_T_EXTRA);
    NT_SLIDER("Glow Plate (%)", 0, 200, 0, 100, 35, PF_Precision_INTEGER, NT_PLATE);
    NT_SLIDER("Plate Softness", 4, 600, 10, 300, 90, PF_Precision_INTEGER, NT_PLATE_SIZE);
    NT_COLOR("Plate Colour", 89, 41, 255, NT_PLATE_COL);
    NT_SLIDER("Sparks", 0, 600, 0, 300, 40, PF_Precision_INTEGER, NT_SPARKS);
    NT_SLIDER("Spark Size", 0.5, 40, 0.5, 12, 3, PF_Precision_TENTHS, NT_SPARK_SIZE);
    NT_SLIDER("Spark Travel", 0, 800, 0, 300, 70, PF_Precision_INTEGER, NT_SPARK_TRAVEL);
    NT_SLIDER("Spark Life (sec)", 0.1, 10, 0.2, 4, 1.2, PF_Precision_HUNDREDTHS, NT_SPARK_LIFE);
    NT_COLOR("Spark Colour", 255, 161, 255, NT_SPARK_COL);
    NT_TOPIC_END(NT_T_EXTRA_END);

    NT_TOPIC("Depth", NT_T_DEPTH);
    NT_SLIDER("First Ring Depth", -2000, 6000, -400, 1200, 60, PF_Precision_INTEGER, NT_RING_Z);
    NT_SLIDER("Ring Depth Step", -2000, 4000, -400, 800, 140, PF_Precision_INTEGER, NT_RING_ZSTEP);
    NT_SLIDER("Glow Plate Depth", -2000, 12000, 0, 3000, 900, PF_Precision_INTEGER, NT_PLATE_Z);
    NT_SLIDER("Backdrop Depth", -2000, 20000, 0, 5000, 1500, PF_Precision_INTEGER, NT_BD_Z);
    NT_SLIDER("Spark Depth", -4000, 4000, -1200, 600, -250, PF_Precision_INTEGER, NT_SPARK_Z);
    NT_SLIDER("Depth Fog (%)", 0, 300, 0, 100, 25, PF_Precision_INTEGER, NT_FOG);
    NT_SLIDER("Depth Of Field (%)", 0, 400, 0, 200, 0, PF_Precision_INTEGER, NT_DOF);
    NT_SLIDER("Focus Depth", -4000, 20000, -1200, 3000, 0, PF_Precision_INTEGER, NT_FOCUS);
    NT_CHECK("Figure Follows Camera", 1, NT_FOLLOW);
    NT_TOPIC_END(NT_T_DEPTH_END);

    NT_TOPIC("3D Space", NT_T_SPACE);
    NT_CHECK("Use Comp Camera", 1, NT_USECAM);
    NT_SLIDER("Focal Length (no camera)", 200, 4000, 300, 2000, 1200, PF_Precision_INTEGER, NT_FOCAL);
    NT_TOPIC_END(NT_T_SPACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, 1, "Over Input|Neon Only", NT_COMPOSITE);
    NT_SLIDER("Seed", 0, 1000, 0, 100, 5, PF_Precision_INTEGER, NT_SEED);

#undef NT_SLIDER
#undef NT_COLOR
#undef NT_CHECK
#undef NT_TOPIC
#undef NT_TOPIC_END

    out_data->num_params = NT_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    // Layer params other than the input are often not checked in at render.
    ZT_ENSURE_LAYER(in_data, params, NT_MATTE);
    ZT_ENSURE_LAYER(in_data, params, NT_BD_LAYER);

    Img src, dst;
    src.init(&params[NT_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    const float ds = dsx(in_data);
    const int orgX = (int)in_data->output_origin_x;
    const int orgY = (int)in_data->output_origin_y;

    NeonTraceParams P;
    ReadParams(in_data, params, P);
    P.scalePixels(ds);
    P.cam = readCamAE(in_data, (float)w, (float)h,
                      (float)params[NT_FOCAL]->u.fs_d.value,
                      params[NT_USECAM]->u.bd.value != 0);

    Img matte, backdrop;
    const bool hasMatte = params[NT_MATTE]->u.ld.data != nullptr;
    const bool hasBackdrop = params[NT_BD_LAYER]->u.ld.data != nullptr;
    if (hasMatte) matte.init(&params[NT_MATTE]->u.ld);
    if (hasBackdrop) backdrop.init(&params[NT_BD_LAYER]->u.ld);

    Plane aR, aG, aB, aA;
    aR.init(w, h); aG.init(w, h); aB.init(w, h); aA.init(w, h);
    renderNeonTrace(P, src, hasMatte ? &matte : nullptr,
                    hasBackdrop ? &backdrop : nullptr,
                    w, h, orgX, orgY, aR, aG, aB, aA);

    if (P.neonOnly) g3Composite(src, dst, w, h, aR, aG, aB, aA, orgX, orgY, true);
    else            neonTraceWrite(dst, w, h, aR, aG, aB, aA);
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
