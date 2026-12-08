/*
 * ZT Beat Notes 3D — a rhythm-game note highway in comp 3D.
 *
 * Notes are spawned on a beat clock (BPM, offset, subdivision, seeded pattern,
 * optional manual hit), travel down up to four lanes from far depth to a
 * judgement line, and resolve exactly on the beat with a shock ring, spark
 * shards and a flash while the receptor pulses. Arrow, chevron, target ring
 * (with a shrinking approach ring), diamond and bar/hold shapes are neon tubes
 * with a white-hot core, bevel, chromatic split and per-lane or rainbow colour.
 *
 * Three depth layers share one camera and one back-to-front sort: a fogged far
 * field of small notes, the playfield, and large defocused fly-bys crossing the
 * lens. Eye Row parks the receptor row on a point (across a face).
 *
 * Not ZT Arrow Volley (ballistic arrows that stick), not ZT Splat Rhythm (paint
 * per beat), not ZT Echo Rings (sonar ribbons): this one has lanes, an approach
 * and a judgement moment.
 *
 * Renderer in ZTFX_BeatNotes3D.h (preview-harness rule).
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_BeatNotes3D.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    BN_INPUT = 0,

    BN_T_CLOCK,
    BN_PLAYMODE, BN_PROGRESS, BN_SONGBEATS, BN_BPM, BN_OFFSET, BN_SUBDIV, BN_APPROACH,
    BN_T_CLOCK_END,

    BN_T_PATTERN,
    BN_LANES, BN_DENSITY, BN_CHORD, BN_HOLD, BN_STYLE, BN_MANUAL, BN_MANUAL_TIME,
    BN_T_PATTERN_END,

    BN_T_SHAPE,
    BN_SHAPE, BN_ARROWS, BN_SIZE, BN_THICK, BN_CORE, BN_BEVEL, BN_OUTLINE,
    BN_CHROMA, BN_TILT, BN_APPRING,
    BN_T_SHAPE_END,

    BN_T_HIGHWAY,
    BN_LAYOUT, BN_JUDGE, BN_JUDGE_Z, BN_SPACING, BN_LENGTH, BN_PITCH, BN_YAW, BN_EYE,
    BN_T_HIGHWAY_END,

    BN_T_RECEPT,
    BN_RECEPTORS, BN_REC_PULSE, BN_ROWPOP, BN_BEAMS, BN_BEAM_BRIGHT,
    BN_T_RECEPT_END,

    BN_T_BURST,
    BN_BURST, BN_BURST_LEN, BN_RING_SIZE, BN_SPARKS, BN_FLASH,
    BN_T_BURST_END,

    BN_T_FAR,
    BN_FAR, BN_FAR_COUNT, BN_FAR_SIZE, BN_FAR_NEAR, BN_FAR_FAR, BN_FAR_DRIFT,
    BN_FAR_BRIGHT, BN_FAR_DESAT,
    BN_T_FAR_END,

    BN_T_FLY,
    BN_FLY, BN_FLY_MODE, BN_FLY_SHAPE, BN_FLY_EVERY, BN_FLY_SIZE, BN_FLY_SPREAD,
    BN_FLY_TUMBLE, BN_FLY_BLUR,
    BN_T_FLY_END,

    BN_T_COLOR,
    BN_COLMODE, BN_COL1, BN_COL2, BN_COL3, BN_COL4, BN_RB_SPREAD, BN_RB_DRIFT,
    BN_GLOW, BN_GLOWR, BN_OPACITY,
    BN_T_COLOR_END,

    BN_T_DEPTH,
    BN_FOG_COL, BN_FOG, BN_DOF, BN_FOCUS, BN_DOF_AMT,
    BN_T_DEPTH_END,

    BN_T_COMBO,
    BN_COMBO, BN_COMBO_POS, BN_COMBO_SIZE,
    BN_T_COMBO_END,

    BN_T_SPACE,
    BN_USECAM, BN_FOCAL,
    BN_T_SPACE_END,

    BN_COMPOSITE,
    BN_SEED,
    BN_NUM_PARAMS
};

enum { BN_CMP_OVER = 1, BN_CMP_ONLY };

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Beat Notes 3D v%d.%d\rA rhythm-game note highway in comp 3D. "
               "Notes spawn on a beat clock, travel down the lanes from far depth "
               "and resolve on the beat with a ring, sparks and a flash. Far field, "
               "playfield and defocused fly-bys share the comp camera.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;       // Glo=4
    out_data->out_flags2 = PF_OutFlag2_I_USE_3D_CAMERA;     // Glo2=2
    
// Enable the validated native build variants of this renderer.
    out_data->out_flags2 |= PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

#define BN_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    /* ---- Beat Clock ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Beat Clock", BN_T_CLOCK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 3, 1, "Auto (layer time)|Progress %|Loop", BN_PLAYMODE);
    BN_SLIDER("Progress (%)", 0, 100, 0, 100, 0, PF_Precision_HUNDREDTHS, BN_PROGRESS);
    BN_SLIDER("Song Length (beats)", 1, 2000, 4, 128, 32, PF_Precision_INTEGER, BN_SONGBEATS);
    BN_SLIDER("BPM", 20, 400, 60, 220, 120, PF_Precision_TENTHS, BN_BPM);
    BN_SLIDER("Beat Offset (s)", -60, 600, -2, 10, 0, PF_Precision_THOUSANDTHS, BN_OFFSET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Subdivision", 4, 2, "Quarter|Eighth|Triplet|Sixteenth", BN_SUBDIV);
    BN_SLIDER("Approach (beats)", 0.25, 16, 0.5, 8, 2, PF_Precision_HUNDREDTHS, BN_APPROACH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_CLOCK_END);

    /* ---- Pattern ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Pattern", BN_T_PATTERN);
    BN_SLIDER("Lanes", 1, 4, 1, 4, 4, PF_Precision_INTEGER, BN_LANES);
    BN_SLIDER("Density (%)", 0, 100, 0, 100, 55, PF_Precision_INTEGER, BN_DENSITY);
    BN_SLIDER("Chord Chance (%)", 0, 100, 0, 100, 15, PF_Precision_INTEGER, BN_CHORD);
    BN_SLIDER("Hold Length (beats)", 0, 16, 0, 4, 1, PF_Precision_HUNDREDTHS, BN_HOLD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Chart Style", 4, 1, "Scatter|Stairs|Zigzag|Mirror", BN_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hit Now", 6, 1, "Off|All Lanes|Lane 1|Lane 2|Lane 3|Lane 4", BN_MANUAL);
    BN_SLIDER("Hit Now Time (s)", -60, 3600, 0, 30, 1, PF_Precision_THOUSANDTHS, BN_MANUAL_TIME);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_PATTERN_END);

    /* ---- Note Shape ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Note Shape", BN_T_SHAPE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Shape", 6, 1,
                 "Arrow|Chevron|Target Ring|Diamond|Bar (Hold)|Mixed per Lane", BN_SHAPE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Arrow Directions", 4, 2,
                 "Left Down Up Right|Down Right Up Left|All Up|Toward Viewer", BN_ARROWS);
    BN_SLIDER("Note Size", 4, 2000, 20, 600, 190, PF_Precision_INTEGER, BN_SIZE);
    BN_SLIDER("Tube Thickness (%)", 3, 45, 5, 40, 22, PF_Precision_INTEGER, BN_THICK);
    BN_SLIDER("White Core (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, BN_CORE);
    BN_SLIDER("Bevel (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, BN_BEVEL);
    BN_SLIDER("Dark Outline (%)", 0, 100, 0, 100, 20, PF_Precision_INTEGER, BN_OUTLINE);
    BN_SLIDER("Chromatic Split", 0, 40, 0, 16, 3, PF_Precision_TENTHS, BN_CHROMA);
    BN_SLIDER("Lay Flat (deg)", -90, 90, -90, 90, 0, PF_Precision_INTEGER, BN_TILT);
    BN_SLIDER("Approach Ring Start", 1, 8, 1, 5, 3, PF_Precision_TENTHS, BN_APPRING);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_SHAPE_END);

    /* ---- Highway ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Highway", BN_T_HIGHWAY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Layout", 2, 1, "Highway|Eye Row", BN_LAYOUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Judgement Line", 50, 76, 0, BN_JUDGE);
    BN_SLIDER("Judgement Depth", -2000, 6000, -800, 2500, 0, PF_Precision_INTEGER, BN_JUDGE_Z);
    BN_SLIDER("Lane Spacing", 4, 2000, 20, 600, 240, PF_Precision_INTEGER, BN_SPACING);
    BN_SLIDER("Highway Length", 100, 20000, 400, 8000, 2600, PF_Precision_INTEGER, BN_LENGTH);
    BN_SLIDER("Highway Pitch", -80, 80, -45, 45, 8, PF_Precision_TENTHS, BN_PITCH);
    BN_SLIDER("Highway Yaw", -80, 80, -45, 45, 0, PF_Precision_TENTHS, BN_YAW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Eye Row Point", 50, 40, 0, BN_EYE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_HIGHWAY_END);

    /* ---- Receptors & Beams ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Receptors & Lane Beams", BN_T_RECEPT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Receptor Row", 1, 0, BN_RECEPTORS);
    BN_SLIDER("Receptor Pulse (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, BN_REC_PULSE);
    BN_SLIDER("Row Pop-in (%)", 0, 100, 0, 100, 100, PF_Precision_TENTHS, BN_ROWPOP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Lane Beams", 1, 0, BN_BEAMS);
    BN_SLIDER("Beam Brightness (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, BN_BEAM_BRIGHT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_RECEPT_END);

    /* ---- Hit Burst ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Hit Burst", BN_T_BURST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Burst on Hit", 1, 0, BN_BURST);
    BN_SLIDER("Burst Length (beats)", 0.05, 8, 0.1, 2, 0.6, PF_Precision_HUNDREDTHS, BN_BURST_LEN);
    BN_SLIDER("Shock Ring Size (%)", 0, 1000, 0, 500, 220, PF_Precision_INTEGER, BN_RING_SIZE);
    BN_SLIDER("Spark Shards", 0, 64, 0, 32, 10, PF_Precision_INTEGER, BN_SPARKS);
    BN_SLIDER("Flash (%)", 0, 200, 0, 150, 70, PF_Precision_INTEGER, BN_FLASH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_BURST_END);

    /* ---- Far Field ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Far Field Notes", BN_T_FAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Far Field", 1, 0, BN_FAR);
    BN_SLIDER("Far Count", 0, 400, 0, 120, 26, PF_Precision_INTEGER, BN_FAR_COUNT);
    BN_SLIDER("Far Size", 2, 1000, 10, 300, 150, PF_Precision_INTEGER, BN_FAR_SIZE);
    BN_SLIDER("Far Depth Near", -1000, 20000, 0, 6000, 900, PF_Precision_INTEGER, BN_FAR_NEAR);
    BN_SLIDER("Far Depth Far", -1000, 20000, 0, 8000, 4200, PF_Precision_INTEGER, BN_FAR_FAR);
    BN_SLIDER("Far Drift", -8000, 8000, -2000, 2000, 500, PF_Precision_INTEGER, BN_FAR_DRIFT);
    BN_SLIDER("Far Brightness (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, BN_FAR_BRIGHT);
    BN_SLIDER("Far Desaturate (%)", 0, 100, 0, 100, 55, PF_Precision_INTEGER, BN_FAR_DESAT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_FAR_END);

    /* ---- Fly-bys ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Near Fly-bys", BN_T_FLY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Fly-bys", 1, 0, BN_FLY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Fly-by Path", 2, 1, "Past the Lens|Corner Pops", BN_FLY_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Fly-by Shape", 5, 2, "Arrow|Chevron|Target Ring|Diamond|Bar", BN_FLY_SHAPE);
    BN_SLIDER("Fly-by Every (beats)", 0.25, 64, 0.5, 16, 2, PF_Precision_HUNDREDTHS, BN_FLY_EVERY);
    BN_SLIDER("Fly-by Size", 10, 4000, 50, 1500, 520, PF_Precision_INTEGER, BN_FLY_SIZE);
    BN_SLIDER("Fly-by Spread (%)", 0, 300, 0, 200, 80, PF_Precision_INTEGER, BN_FLY_SPREAD);
    BN_SLIDER("Fly-by Tumble (deg)", 0, 85, 0, 85, 35, PF_Precision_INTEGER, BN_FLY_TUMBLE);
    BN_SLIDER("Lens Blur Boost", 0, 120, 0, 60, 14, PF_Precision_TENTHS, BN_FLY_BLUR);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_FLY_END);

    /* ---- Colour & Glow ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Colour & Glow", BN_T_COLOR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Colour Mode", 3, 2, "Per Lane|Rainbow Gradient|Single (Lane 1)", BN_COLMODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Lane 1", 255, 70, 200, BN_COL1);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Lane 2", 60, 200, 255, BN_COL2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Lane 3", 190, 255, 70, BN_COL3);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Lane 4", 255, 150, 50, BN_COL4);
    BN_SLIDER("Rainbow Spread", 0, 4, 0, 2, 0.6, PF_Precision_HUNDREDTHS, BN_RB_SPREAD);
    BN_SLIDER("Rainbow Drift", -4, 4, -2, 2, 0.25, PF_Precision_HUNDREDTHS, BN_RB_DRIFT);
    BN_SLIDER("Glow (%)", 0, 300, 0, 200, 90, PF_Precision_INTEGER, BN_GLOW);
    BN_SLIDER("Glow Reach (% of note)", 0, 300, 0, 200, 60, PF_Precision_INTEGER, BN_GLOWR);
    BN_SLIDER("Opacity (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, BN_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_COLOR_END);

    /* ---- Depth ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Depth Fog & Focus", BN_T_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Fog Colour", 20, 30, 60, BN_FOG_COL);
    BN_SLIDER("Depth Fog (%)", 0, 300, 0, 200, 45, PF_Precision_INTEGER, BN_FOG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Depth of Field", 1, 0, BN_DOF);
    BN_SLIDER("Focus Depth", -2000, 20000, -800, 4000, 0, PF_Precision_INTEGER, BN_FOCUS);
    BN_SLIDER("Defocus Amount", 0, 100, 0, 40, 4, PF_Precision_TENTHS, BN_DOF_AMT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_DEPTH_END);

    /* ---- Combo ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Combo Readout", BN_T_COMBO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Combo Counter", 0, 0, BN_COMBO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Combo Position", 50, 14, 0, BN_COMBO_POS);
    BN_SLIDER("Combo Size", 4, 1000, 20, 400, 90, PF_Precision_INTEGER, BN_COMBO_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_COMBO_END);

    /* ---- 3D Space (last topic) ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("3D Space", BN_T_SPACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, BN_USECAM);
    BN_SLIDER("Focal Length (no camera)", 200, 4000, 300, 2000, 1200, PF_Precision_INTEGER, BN_FOCAL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BN_T_SPACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, 1, "Over Input|Notes Only", BN_COMPOSITE);
    BN_SLIDER("Seed", 0, 1000, 0, 100, 7, PF_Precision_INTEGER, BN_SEED);

    out_data->num_params = BN_NUM_PARAMS;
    return PF_Err_NONE;
}

static float fsv(PF_ParamDef* params[], int id) {
    return (float)params[id]->u.fs_d.value;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[BN_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    const float ds = dsx(in_data);

    BeatNotes3DParams P;
    P.ds = ds;
    P.time = in_data->time_scale
           ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;

    P.playMode = params[BN_PLAYMODE]->u.pd.value;
    P.progress = fsv(params, BN_PROGRESS) / 100.0f;
    P.songBeats = fsv(params, BN_SONGBEATS);
    P.bpm = fsv(params, BN_BPM);
    P.beatOffset = fsv(params, BN_OFFSET);
    P.subdivision = params[BN_SUBDIV]->u.pd.value;
    P.approachBeats = fsv(params, BN_APPROACH);

    P.lanes = (int)(fsv(params, BN_LANES) + 0.5f);
    P.density = fsv(params, BN_DENSITY) / 100.0f;
    P.chord = fsv(params, BN_CHORD) / 100.0f;
    P.holdBeats = fsv(params, BN_HOLD);
    P.style = params[BN_STYLE]->u.pd.value;
    P.manualMode = params[BN_MANUAL]->u.pd.value;
    P.manualTime = fsv(params, BN_MANUAL_TIME);

    P.shape = params[BN_SHAPE]->u.pd.value;
    P.arrowLayout = params[BN_ARROWS]->u.pd.value;
    P.noteSize = fsv(params, BN_SIZE) * ds;
    P.thickness = fsv(params, BN_THICK) / 100.0f;
    P.coreWidth = fsv(params, BN_CORE) / 100.0f;
    P.bevel = fsv(params, BN_BEVEL) / 100.0f;
    P.outline = fsv(params, BN_OUTLINE) / 100.0f;
    P.chroma = fsv(params, BN_CHROMA) * ds;
    P.tilt = fsv(params, BN_TILT);
    P.approachRing = fsv(params, BN_APPRING);

    P.layout = params[BN_LAYOUT]->u.pd.value;
    P.jx = (float)FIX_2_FLOAT(params[BN_JUDGE]->u.td.x_value);
    P.jy = (float)FIX_2_FLOAT(params[BN_JUDGE]->u.td.y_value);
    P.jz = fsv(params, BN_JUDGE_Z) * ds;
    P.spacing = fsv(params, BN_SPACING) * ds;
    P.hwLength = fsv(params, BN_LENGTH) * ds;
    P.pitch = fsv(params, BN_PITCH);
    P.yaw = fsv(params, BN_YAW);
    P.eyeX = (float)FIX_2_FLOAT(params[BN_EYE]->u.td.x_value);
    P.eyeY = (float)FIX_2_FLOAT(params[BN_EYE]->u.td.y_value);

    P.receptors = params[BN_RECEPTORS]->u.bd.value != 0;
    P.receptorPulse = fsv(params, BN_REC_PULSE) / 100.0f;
    P.rowPop = fsv(params, BN_ROWPOP) / 100.0f;
    P.beams = params[BN_BEAMS]->u.bd.value != 0;
    P.beamBright = fsv(params, BN_BEAM_BRIGHT) / 100.0f;

    P.burst = params[BN_BURST]->u.bd.value != 0;
    P.burstBeats = fsv(params, BN_BURST_LEN);
    P.ringSize = fsv(params, BN_RING_SIZE) / 100.0f;
    P.sparks = (int)(fsv(params, BN_SPARKS) + 0.5f);
    P.flash = fsv(params, BN_FLASH) / 100.0f;

    P.farOn = params[BN_FAR]->u.bd.value != 0;
    P.farCount = (int)(fsv(params, BN_FAR_COUNT) + 0.5f);
    P.farSize = fsv(params, BN_FAR_SIZE) * ds;
    P.farNear = fsv(params, BN_FAR_NEAR) * ds;
    P.farFar = fsv(params, BN_FAR_FAR) * ds;
    P.farDrift = fsv(params, BN_FAR_DRIFT) * ds;
    P.farBright = fsv(params, BN_FAR_BRIGHT) / 100.0f;
    P.farDesat = fsv(params, BN_FAR_DESAT) / 100.0f;

    P.flyOn = params[BN_FLY]->u.bd.value != 0;
    P.flyMode = params[BN_FLY_MODE]->u.pd.value;
    P.flyShape = params[BN_FLY_SHAPE]->u.pd.value;
    P.flyEvery = fsv(params, BN_FLY_EVERY);
    P.flySize = fsv(params, BN_FLY_SIZE) * ds;
    P.flySpread = fsv(params, BN_FLY_SPREAD) / 100.0f;
    P.flyTumble = fsv(params, BN_FLY_TUMBLE);
    P.flyBlur = fsv(params, BN_FLY_BLUR) * ds;

    P.colMode = params[BN_COLMODE]->u.pd.value;
    static const int colIds[4] = { BN_COL1, BN_COL2, BN_COL3, BN_COL4 };
    for (int i = 0; i < 4; ++i) {
        const PF_Pixel c = params[colIds[i]]->u.cd.value;
        P.laneCol[i][0] = c.red / 255.0f;
        P.laneCol[i][1] = c.green / 255.0f;
        P.laneCol[i][2] = c.blue / 255.0f;
    }
    P.rainbowSpread = fsv(params, BN_RB_SPREAD);
    P.rainbowDrift = fsv(params, BN_RB_DRIFT);
    P.glow = fsv(params, BN_GLOW) / 100.0f;
    P.glowRadius = fsv(params, BN_GLOWR) / 100.0f;
    P.opacity = fsv(params, BN_OPACITY) / 100.0f;

    const PF_Pixel fc = params[BN_FOG_COL]->u.cd.value;
    P.fogCol[0] = fc.red / 255.0f; P.fogCol[1] = fc.green / 255.0f;
    P.fogCol[2] = fc.blue / 255.0f;
    P.fog = fsv(params, BN_FOG) / 100.0f;
    P.dof = params[BN_DOF]->u.bd.value != 0;
    P.focus = fsv(params, BN_FOCUS) * ds;
    P.dofAmount = fsv(params, BN_DOF_AMT);      // px blur per 1000 px depth: ds cancels

    P.combo = params[BN_COMBO]->u.bd.value != 0;
    P.comboX = (float)FIX_2_FLOAT(params[BN_COMBO_POS]->u.td.x_value);
    P.comboY = (float)FIX_2_FLOAT(params[BN_COMBO_POS]->u.td.y_value);
    P.comboSize = fsv(params, BN_COMBO_SIZE) * ds;

    P.seed = (uint32_t)(int)fsv(params, BN_SEED) + 1u;

    P.cam = readCamAE(in_data, (float)w, (float)h, fsv(params, BN_FOCAL),
                      params[BN_USECAM]->u.bd.value != 0);

    Plane aR, aG, aB, aA;
    aR.init(w, h); aG.init(w, h); aB.init(w, h); aA.init(w, h);
    renderBeatNotes3D(P, w, h, aR, aG, aB, aA);

    // g3Composite writes every output pixel on both paths (guide gotcha 13).
    g3Composite(src, dst, w, h, aR, aG, aB, aA, 0, 0,
                params[BN_COMPOSITE]->u.pd.value == BN_CMP_ONLY);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(
    PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
    PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    ZTFX_LICENSE_GATE();
    PF_Err err = PF_Err_NONE;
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
