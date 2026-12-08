/*
 * ZT Block Wipe 3D — a transition that takes the picture apart block by block,
 * where every block is a real tile in comp 3D.
 *
 * From the shot change in a rhythm-game anime edit: hard, axis-aligned pixel
 * blocks of mixed sizes drop out to white along a ragged front with a few
 * strays ahead of and behind it, and the next shot builds in the same way a
 * beat later, all on twos. That is the default (Exit = Pop). The other exits
 * are the same blocks leaving in depth: flipping on an axis, falling back,
 * flying at the lens, shrinking — with thickness, edge shading, a soft shadow
 * on what is behind and a depth sort.
 *
 * Not ZT Auto Mosaic (a censor anchored to a region), not ZT Shatter / Cel
 * Mosaic (static mosaics), not ZT Dissolve Glow / Shake (per-pixel noise
 * dissolves), not ZT Camera Blocks (a mograph field). This one is a
 * shot-to-shot transition.
 *
 * COMPOSITE. "Over Input" is the transition in place: blocks that have left
 * are REMOVED from the input and the Reveal shows there (with Reveal =
 * Transparent that is a hole, so the layer below shows — put the next shot
 * under it). "Blocks Only" outputs just the blocks, no reveal fill or shadow.
 *
 * Renderer in ZTFX_BlockWipe3D.h (preview-harness rule).
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_BlockWipe3D.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    BW_INPUT = 0,
    BW_T_WIPE,
    BW_PLAY,
    BW_PROGRESS,
    BW_START,
    BW_DURATION,
    BW_LOOP_GAP,
    BW_INVERT,
    BW_STEP_MODE,
    BW_HOLD,
    BW_STEPS,
    BW_T_WIPE_END,
    BW_T_FRONT,
    BW_SHAPE,
    BW_DIRECTION,
    BW_RADIAL_CENTRE,
    BW_REVERSE,
    BW_RAGGED,
    BW_RAGGED_SCALE,
    BW_JITTER,
    BW_LEADERS,
    BW_TRAILERS,
    BW_STRAY_REACH,
    BW_T_FRONT_END,
    BW_T_BLOCKS,
    BW_CELL,
    BW_LEVELS,
    BW_LARGE_MIX,
    BW_FRONT_DETAIL,
    BW_GAP,
    BW_BEVEL,
    BW_THICKNESS,
    BW_EDGE_COL,
    BW_T_BLOCKS_END,
    BW_T_EXIT,
    BW_EXIT,
    BW_EXIT_DUR,
    BW_FLIP_AXIS,
    BW_FLIP_TURN,
    BW_HINGE,
    BW_TRAVEL,
    BW_SPREAD,
    BW_GRAVITY,
    BW_TUMBLE,
    BW_EXIT_FADE,
    BW_BACK_FACE,
    BW_SHADING,
    BW_T_EXIT_END,
    BW_T_LEAD,
    BW_MOSAIC_ON,
    BW_LEAD_BAND,
    BW_MOSAIC_CELLS,
    BW_COLOUR_STEPS,
    BW_WASH,
    BW_SMEAR,
    BW_SMEAR_LEN,
    BW_SMEAR_ROWS,
    BW_T_LEAD_END,
    BW_T_REVEAL,
    BW_REVEAL,
    BW_REVEAL_COL,
    BW_REVEAL_LAYER_P,
    BW_REVEAL_LAG,
    BW_T_REVEAL_END,
    BW_T_SHADOW,
    BW_SHADOW_ON,
    BW_SHADOW_OPACITY,
    BW_SHADOW_SOFT,
    BW_SHADOW_DIST,
    BW_SHADOW_ANGLE,
    BW_T_SHADOW_END,
    BW_T_GLOW,
    BW_GLOW_ON,
    BW_GLOW_COL,
    BW_GLOW_AMOUNT,
    BW_GLOW_BAND,
    BW_GLOW_RADIUS,
    BW_RIM_WIDTH,
    BW_T_GLOW_END,
    BW_T_LOOSE,
    BW_LOOSE_ON,
    BW_FAR_COUNT,
    BW_FAR_DEPTH,
    BW_MID_COUNT,
    BW_MID_DEPTH,
    BW_NEAR_COUNT,
    BW_NEAR_DEPTH,
    BW_LOOSE_SIZE,
    BW_DRIFT,
    BW_LOOSE_LIFE,
    BW_LOOSE_COLOUR,
    BW_T_LOOSE_END,
    BW_T_DEPTH,
    BW_FOG,
    BW_FOG_COL,
    BW_FOG_DIST,
    BW_DOF_ON,
    BW_FOCUS,
    BW_DOF_BLUR,
    BW_T_DEPTH_END,
    BW_T_SPACE,
    BW_USECAM,
    BW_FOCAL,
    BW_T_SPACE_END,
    BW_COMPOSITE,
    BW_SEED,
    BW_NUM_PARAMS
};

enum { BW_CMP_OVER = 1, BW_CMP_ONLY };

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Block Wipe 3D v%d.%d\rA shot transition that takes the picture "
               "apart in mixed-size pixel blocks along a ragged front. Each block "
               "is a tile in comp 3D: pop, flip, fall back, fly at the lens or "
               "shrink, with shadow, depth layers and stepping on twos.",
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

static void rgbOf(const PF_Pixel& c, float o[3]) {
    o[0] = c.red / 255.0f; o[1] = c.green / 255.0f; o[2] = c.blue / 255.0f;
}

// Everything except the master progress, time and camera. `ds` = 1 gives the
// values as typed (FrameSetup wants those); Render passes the downsample.
static void ReadParams(PF_ParamDef* params[], float ds, BlockWipeParams& P) {
    P.invert = params[BW_INVERT]->u.bd.value != 0;

    P.shape = params[BW_SHAPE]->u.pd.value;
    P.dirDeg = (float)FIX_2_FLOAT(params[BW_DIRECTION]->u.ad.value);
    P.reverse = params[BW_REVERSE]->u.bd.value != 0;
    P.ragged = (float)params[BW_RAGGED]->u.fs_d.value / 100.0f;
    P.raggedScale = (float)params[BW_RAGGED_SCALE]->u.fs_d.value * ds;
    P.jitter = (float)params[BW_JITTER]->u.fs_d.value / 100.0f;
    P.leaders = (float)params[BW_LEADERS]->u.fs_d.value / 100.0f;
    P.trailers = (float)params[BW_TRAILERS]->u.fs_d.value / 100.0f;
    P.strayReach = (float)params[BW_STRAY_REACH]->u.fs_d.value / 100.0f;

    P.cell = (float)params[BW_CELL]->u.fs_d.value * ds;
    P.levels = (int)(params[BW_LEVELS]->u.fs_d.value + 0.5);
    P.largeMix = (float)params[BW_LARGE_MIX]->u.fs_d.value / 100.0f;
    P.frontDetail = (float)params[BW_FRONT_DETAIL]->u.fs_d.value / 100.0f;
    P.gap = (float)params[BW_GAP]->u.fs_d.value * ds;
    P.bevel = (float)params[BW_BEVEL]->u.fs_d.value / 100.0f;
    P.thickness = (float)params[BW_THICKNESS]->u.fs_d.value * ds;
    rgbOf(params[BW_EDGE_COL]->u.cd.value, P.edgeRGB);

    P.exitStyle = params[BW_EXIT]->u.pd.value;
    P.exitDur = (float)params[BW_EXIT_DUR]->u.fs_d.value / 100.0f;
    P.flipAxis = params[BW_FLIP_AXIS]->u.pd.value;
    P.flipTurn = (float)params[BW_FLIP_TURN]->u.fs_d.value;
    P.hinge = params[BW_HINGE]->u.pd.value;
    P.travel = (float)params[BW_TRAVEL]->u.fs_d.value * ds;
    P.spread = (float)params[BW_SPREAD]->u.fs_d.value / 100.0f;
    P.gravity = (float)params[BW_GRAVITY]->u.fs_d.value * ds;
    P.tumble = (float)params[BW_TUMBLE]->u.fs_d.value;
    P.exitFade = (float)params[BW_EXIT_FADE]->u.fs_d.value / 100.0f;
    P.backFace = params[BW_BACK_FACE]->u.pd.value;
    P.shading = (float)params[BW_SHADING]->u.fs_d.value / 100.0f;

    P.mosaicOn = params[BW_MOSAIC_ON]->u.bd.value != 0;
    P.leadBand = (float)params[BW_LEAD_BAND]->u.fs_d.value / 100.0f;
    P.mosaicCells = (int)(params[BW_MOSAIC_CELLS]->u.fs_d.value + 0.5);
    P.colourSteps = (int)(params[BW_COLOUR_STEPS]->u.fs_d.value + 0.5);
    P.wash = (float)params[BW_WASH]->u.fs_d.value / 100.0f;
    P.smear = (float)params[BW_SMEAR]->u.fs_d.value / 100.0f;
    P.smearLen = (float)params[BW_SMEAR_LEN]->u.fs_d.value * ds;
    P.smearRows = (float)params[BW_SMEAR_ROWS]->u.fs_d.value * ds;

    P.reveal = params[BW_REVEAL]->u.pd.value;
    rgbOf(params[BW_REVEAL_COL]->u.cd.value, P.revealRGB);
    P.revealLag = (float)params[BW_REVEAL_LAG]->u.fs_d.value / 100.0f;

    P.shadowOn = params[BW_SHADOW_ON]->u.bd.value != 0;
    P.shadowOpacity = (float)params[BW_SHADOW_OPACITY]->u.fs_d.value / 100.0f;
    P.shadowSoft = (float)params[BW_SHADOW_SOFT]->u.fs_d.value * ds;
    P.shadowDist = (float)params[BW_SHADOW_DIST]->u.fs_d.value * ds;
    P.shadowDeg = (float)FIX_2_FLOAT(params[BW_SHADOW_ANGLE]->u.ad.value);

    P.glowOn = params[BW_GLOW_ON]->u.bd.value != 0;
    rgbOf(params[BW_GLOW_COL]->u.cd.value, P.glowRGB);
    P.glow = (float)params[BW_GLOW_AMOUNT]->u.fs_d.value / 100.0f;
    P.glowBand = (float)params[BW_GLOW_BAND]->u.fs_d.value / 100.0f;
    P.glowRadius = (float)params[BW_GLOW_RADIUS]->u.fs_d.value * ds;
    P.rimWidth = (float)params[BW_RIM_WIDTH]->u.fs_d.value * ds;

    P.looseOn = params[BW_LOOSE_ON]->u.bd.value != 0;
    P.farCount = (int)(params[BW_FAR_COUNT]->u.fs_d.value + 0.5);
    P.midCount = (int)(params[BW_MID_COUNT]->u.fs_d.value + 0.5);
    P.nearCount = (int)(params[BW_NEAR_COUNT]->u.fs_d.value + 0.5);
    P.farDepth = (float)params[BW_FAR_DEPTH]->u.fs_d.value * ds;
    P.midDepth = (float)params[BW_MID_DEPTH]->u.fs_d.value * ds;
    P.nearDepth = (float)params[BW_NEAR_DEPTH]->u.fs_d.value * ds;
    P.looseSize = (float)params[BW_LOOSE_SIZE]->u.fs_d.value * ds;
    P.drift = (float)params[BW_DRIFT]->u.fs_d.value * ds;
    P.looseLife = (float)params[BW_LOOSE_LIFE]->u.fs_d.value / 100.0f;
    P.looseColour = params[BW_LOOSE_COLOUR]->u.pd.value;

    P.fog = (float)params[BW_FOG]->u.fs_d.value / 100.0f;
    rgbOf(params[BW_FOG_COL]->u.cd.value, P.fogRGB);
    P.fogDist = (float)params[BW_FOG_DIST]->u.fs_d.value * ds;
    P.dofOn = params[BW_DOF_ON]->u.bd.value != 0;
    P.focusDepth = (float)params[BW_FOCUS]->u.fs_d.value * ds;
    // "px of blur per 1000 px of depth": a ratio, so it needs no downsample
    P.dofRatio = (float)params[BW_DOF_BLUR]->u.fs_d.value / 1000.0f;

    P.blocksOnly = params[BW_COMPOSITE]->u.pd.value == BW_CMP_ONLY;
    P.seed = (uint32_t)(int)params[BW_SEED]->u.fs_d.value + 1u;
}

static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef*) {
    BlockWipeParams P;
    ReadParams(params, 1.0f, P);
    const float m = bwMargin(P);
    const A_long mx = (A_long)(m * dsx(in_data) + 0.5f);
    const A_long my = (A_long)(m * dsy(in_data) + 0.5f);
    out_data->width  = params[BW_INPUT]->u.ld.width  + mx * 2;
    out_data->height = params[BW_INPUT]->u.ld.height + my * 2;
    out_data->origin.h = (A_short)std::min<A_long>(mx, 32767);
    out_data->origin.v = (A_short)std::min<A_long>(my, 32767);
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    /* ---- Wipe ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Wipe", BW_T_WIPE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 3, 1, "Progress %|Auto (Play Once)|Loop", BW_PLAY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress (%)", 0, 100, 0, 100, 50,
                         PF_Precision_TENTHS, 0, 0, BW_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Auto Start (s)", -600, 600, 0, 10, 0,
                         PF_Precision_HUNDREDTHS, 0, 0, BW_START);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Auto Duration (s)", 0.02, 30, 0.05, 3, 0.4,
                         PF_Precision_HUNDREDTHS, 0, 0, BW_DURATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Loop Gap (s)", 0, 30, 0, 3, 0.5,
                         PF_Precision_HUNDREDTHS, 0, 0, BW_LOOP_GAP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Invert (Build In)", 0, 0, BW_INVERT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Stepping", 3, 2, "Smooth|Hold Frames (On Twos)|Fixed Steps", BW_STEP_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hold (frames)", 1, 12, 1, 6, 2,
                         PF_Precision_INTEGER, 0, 0, BW_HOLD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Fixed Steps", 1, 60, 2, 24, 6,
                         PF_Precision_INTEGER, 0, 0, BW_STEPS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_WIPE_END);

    /* ---- Front ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Front", BW_T_FRONT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Wipe Shape", 4, 1, "Linear|Radial|Noise Patches|Luminance", BW_SHAPE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Direction", 75, BW_DIRECTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Radial Centre", 50, 50, 0, BW_RADIAL_CENTRE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Reverse Order", 0, 0, BW_REVERSE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ragged Edge (%)", 0, 100, 0, 100, 30,
                         PF_Precision_INTEGER, 0, 0, BW_RAGGED);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ragged Scale", 16, 2000, 40, 800, 260,
                         PF_Precision_INTEGER, 0, 0, BW_RAGGED_SCALE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Block Time Jitter (%)", 0, 100, 0, 60, 14,
                         PF_Precision_INTEGER, 0, 0, BW_JITTER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stray Leaders (%)", 0, 50, 0, 30, 6,
                         PF_Precision_TENTHS, 0, 0, BW_LEADERS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stray Trailers (%)", 0, 50, 0, 30, 6,
                         PF_Precision_TENTHS, 0, 0, BW_TRAILERS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stray Reach (%)", 0, 100, 0, 60, 20,
                         PF_Precision_INTEGER, 0, 0, BW_STRAY_REACH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_FRONT_END);

    /* ---- Blocks ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Blocks", BW_T_BLOCKS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Base Block Size", 6, 400, 12, 160, 48,
                         PF_Precision_INTEGER, 0, 0, BW_CELL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Subdivision Depth", 0, 4, 0, 4, 2,
                         PF_Precision_INTEGER, 0, 0, BW_LEVELS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Large Block Mix (%)", 0, 100, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, BW_LARGE_MIX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Front Detail (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, BW_FRONT_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Gap", 0, 60, 0, 20, 0,
                         PF_Precision_TENTHS, 0, 0, BW_GAP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Bevel (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, BW_BEVEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Thickness", 0, 200, 0, 60, 10,
                         PF_Precision_TENTHS, 0, 0, BW_THICKNESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Edge Colour", 219, 230, 242, BW_EDGE_COL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_BLOCKS_END);

    /* ---- Exit ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Exit", BW_T_EXIT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Exit Style", 6, 1,
                 "Pop Out|Flip|Fall Back|Fly To Lens|Shrink|Mixed", BW_EXIT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Exit Duration (%)", 1, 200, 2, 100, 25,
                         PF_Precision_INTEGER, 0, 0, BW_EXIT_DUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Flip Axis", 4, 3, "Horizontal|Vertical|Along Front|Random", BW_FLIP_AXIS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Flip Turn", 0, 720, 0, 360, 90,
                         PF_Precision_INTEGER, 0, 0, BW_FLIP_TURN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Flip Hinge", 3, 1, "Centre|Leading Edge|Trailing Edge", BW_HINGE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Travel Depth", 0, 6000, 0, 2500, 600,
                         PF_Precision_INTEGER, 0, 0, BW_TRAVEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spread (%)", 0, 300, 0, 150, 40,
                         PF_Precision_INTEGER, 0, 0, BW_SPREAD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Gravity Drop", -2000, 2000, -400, 800, 120,
                         PF_Precision_INTEGER, 0, 0, BW_GRAVITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Tumble", 0, 1440, 0, 540, 90,
                         PF_Precision_INTEGER, 0, 0, BW_TUMBLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Exit Fade (%)", 0, 100, 0, 100, 30,
                         PF_Precision_INTEGER, 0, 0, BW_EXIT_FADE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Back Face", 3, 1, "Edge Colour|Source (Dimmed)|Reveal Image", BW_BACK_FACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Face Shading (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, BW_SHADING);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_EXIT_END);

    /* ---- Lead-In ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Lead-In (before a block leaves)", BW_T_LEAD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Mosaic Before Leaving", 1, 0, BW_MOSAIC_ON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Lead-In Band (%)", 0, 100, 0, 50, 8,
                         PF_Precision_INTEGER, 0, 0, BW_LEAD_BAND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Mosaic Cells", 1, 8, 1, 8, 2,
                         PF_Precision_INTEGER, 0, 0, BW_MOSAIC_CELLS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Colour Steps", 0, 32, 0, 16, 6,
                         PF_Precision_INTEGER, 0, 0, BW_COLOUR_STEPS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wash To Reveal (%)", 0, 100, 0, 100, 25,
                         PF_Precision_INTEGER, 0, 0, BW_WASH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Streak Smear (%)", 0, 100, 0, 100, 50,
                         PF_Precision_INTEGER, 0, 0, BW_SMEAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Streak Length", 2, 2000, 20, 800, 220,
                         PF_Precision_INTEGER, 0, 0, BW_SMEAR_LEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Streak Rows", 1, 200, 2, 60, 10,
                         PF_Precision_INTEGER, 0, 0, BW_SMEAR_ROWS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_LEAD_END);

    /* ---- Reveal ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Reveal", BW_T_REVEAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Reveal", 4, 2,
                 "Transparent|Solid Colour|Reveal Layer|Colour Then Layer", BW_REVEAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Reveal Colour", 255, 255, 255, BW_REVEAL_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Reveal Layer", PF_LayerDefault_NONE, BW_REVEAL_LAYER_P);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Reveal Lag (%)", 0, 200, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, BW_REVEAL_LAG);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_REVEAL_END);

    /* ---- Shadow ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Shadow", BW_T_SHADOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Cast Shadow", 1, 0, BW_SHADOW_ON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Shadow Opacity (%)", 0, 100, 0, 100, 45,
                         PF_Precision_INTEGER, 0, 0, BW_SHADOW_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Shadow Softness", 0, 200, 0, 80, 14,
                         PF_Precision_TENTHS, 0, 0, BW_SHADOW_SOFT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Shadow Distance", 0, 400, 0, 120, 18,
                         PF_Precision_TENTHS, 0, 0, BW_SHADOW_DIST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Shadow Angle", 135, BW_SHADOW_ANGLE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_SHADOW_END);

    /* ---- Front Glow ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Front Glow", BW_T_GLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Glow On Front", 0, 0, BW_GLOW_ON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Glow Colour", 140, 242, 255, BW_GLOW_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glow Amount (%)", 0, 200, 0, 150, 80,
                         PF_Precision_INTEGER, 0, 0, BW_GLOW_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glow Band (%)", 0, 100, 0, 50, 8,
                         PF_Precision_INTEGER, 0, 0, BW_GLOW_BAND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glow Radius", 0, 300, 0, 120, 24,
                         PF_Precision_INTEGER, 0, 0, BW_GLOW_RADIUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Rim Width", 0, 40, 0, 16, 3,
                         PF_Precision_TENTHS, 0, 0, BW_RIM_WIDTH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_GLOW_END);

    /* ---- Loose Blocks ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Loose Blocks (depth layers)", BW_T_LOOSE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Loose Blocks", 1, 0, BW_LOOSE_ON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Far Count", 0, 400, 0, 100, 14,
                         PF_Precision_INTEGER, 0, 0, BW_FAR_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Far Depth", 0, 8000, 0, 3000, 700,
                         PF_Precision_INTEGER, 0, 0, BW_FAR_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Mid Count", 0, 400, 0, 100, 10,
                         PF_Precision_INTEGER, 0, 0, BW_MID_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Mid Depth", -3000, 3000, -600, 600, -140,
                         PF_Precision_INTEGER, 0, 0, BW_MID_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Near Count", 0, 400, 0, 60, 5,
                         PF_Precision_INTEGER, 0, 0, BW_NEAR_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Near Depth", -4000, 0, -1500, 0, -520,
                         PF_Precision_INTEGER, 0, 0, BW_NEAR_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Loose Block Size", 2, 400, 8, 160, 44,
                         PF_Precision_INTEGER, 0, 0, BW_LOOSE_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Drift", 0, 1000, 0, 400, 90,
                         PF_Precision_INTEGER, 0, 0, BW_DRIFT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Loose Life (%)", 2, 100, 5, 80, 30,
                         PF_Precision_INTEGER, 0, 0, BW_LOOSE_LIFE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Loose Colour", 3, 1,
                 "Auto (Reveal Ahead, Picture Behind)|Picture|Reveal Colour", BW_LOOSE_COLOUR);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_LOOSE_END);

    /* ---- Depth ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Depth", BW_T_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Depth Fog (%)", 0, 100, 0, 100, 40,
                         PF_Precision_INTEGER, 0, 0, BW_FOG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Fog Colour", 255, 255, 255, BW_FOG_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Fog Distance", 50, 10000, 100, 4000, 1200,
                         PF_Precision_INTEGER, 0, 0, BW_FOG_DIST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Depth Of Field", 0, 0, BW_DOF_ON);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Focus Depth", -4000, 8000, -1500, 3000, 0,
                         PF_Precision_INTEGER, 0, 0, BW_FOCUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Blur Per 1000 Depth", 0, 100, 0, 40, 12,
                         PF_Precision_TENTHS, 0, 0, BW_DOF_BLUR);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_DEPTH_END);

    /* ---- 3D Space (last topic) ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("3D Space", BW_T_SPACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, BW_USECAM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Focal Length (no camera)", 200, 4000, 300, 2000, 1200,
                         PF_Precision_INTEGER, 0, 0, BW_FOCAL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BW_T_SPACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, 1, "Over Input|Blocks Only", BW_COMPOSITE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 1000, 0, 100, 8,
                         PF_Precision_INTEGER, 0, 0, BW_SEED);

    out_data->num_params = BW_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[BW_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    // A layer param other than the input is often not checked in at render;
    // reading it raw looks exactly like "no layer connected".
    ZT_ENSURE_LAYER(in_data, params, BW_REVEAL_LAYER_P);

    const float ds = dsx(in_data);
    const int orgX = (int)in_data->output_origin_x;
    const int orgY = (int)in_data->output_origin_y;

    BlockWipeParams P;
    ReadParams(params, ds, P);
    P.rcx = (float)FIX_2_FLOAT(params[BW_RADIAL_CENTRE]->u.td.x_value) + (float)orgX;
    P.rcy = (float)FIX_2_FLOAT(params[BW_RADIAL_CENTRE]->u.td.y_value) + (float)orgY;

    /* ---- master: play mode, then stepping ----
     * Hold Frames is "on twos" done properly: the whole effect is evaluated at
     * the held frame's time, and in Progress mode that means reading the
     * Progress keyframes AT that time, not quantising the value. */
    const float tNow = in_data->time_scale
        ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    const float frameDur = (in_data->time_scale && in_data->time_step > 0)
        ? (float)in_data->time_step / (float)in_data->time_scale : 0.0f;
    const int playMode = params[BW_PLAY]->u.pd.value;
    const int stepMode = params[BW_STEP_MODE]->u.pd.value;

    float t = tNow;
    float prog = (float)params[BW_PROGRESS]->u.fs_d.value / 100.0f;
    if (stepMode == BW_STEP_HOLD) {
        const int hold = (int)(params[BW_HOLD]->u.fs_d.value + 0.5);
        t = bwHeldTime(tNow, frameDur, hold);
        if (playMode == BW_PLAY_PROGRESS && std::fabs(t - tNow) > 1e-6f) {
            PF_ParamDef held;
            AEFX_CLR_STRUCT(held);
            const A_long ticks = (A_long)std::floor((double)t * (double)in_data->time_scale + 0.5);
            const A_long step = in_data->time_step ? in_data->time_step : 1;
            if (PF_CHECKOUT_PARAM(in_data, BW_PROGRESS, ticks, step,
                                  in_data->time_scale, &held) == PF_Err_NONE) {
                prog = (float)held.u.fs_d.value / 100.0f;
                PF_CHECKIN_PARAM(in_data, &held);
            }
        }
    }
    P.time = t;
    P.progress = bwPlayProgress(playMode, prog, t,
                                (float)params[BW_START]->u.fs_d.value,
                                (float)params[BW_DURATION]->u.fs_d.value,
                                (float)params[BW_LOOP_GAP]->u.fs_d.value);
    if (stepMode == BW_STEP_FIXED)
        P.progress = bwStepProgress(P.progress, (int)(params[BW_STEPS]->u.fs_d.value + 0.5));

    P.cam = readCamAE(in_data, (float)w, (float)h,
                      (float)params[BW_FOCAL]->u.fs_d.value,
                      params[BW_USECAM]->u.bd.value != 0);

    Img rev;
    const Img* revP = nullptr;
    if (params[BW_REVEAL_LAYER_P]->u.ld.data) {
        rev.init(&params[BW_REVEAL_LAYER_P]->u.ld);
        if (rev.w > 0 && rev.h > 0) revP = &rev;
    }

    Plane aR, aG, aB, aA;
    aR.init(w, h); aG.init(w, h); aB.init(w, h); aA.init(w, h);
    renderBlockWipe3D(P, &src, revP, orgX, orgY, w, h, aR, aG, aB, aA);
    bwWriteOut(dst, w, h, aR, aG, aB, aA);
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
