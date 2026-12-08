/*
 * ZT Track HUD — a machine-vision tracking overlay that finds its own targets.
 *
 * Thin reticles, lock rings, bounding boxes with a ghost box behind them,
 * leader lines to ID / confidence / coordinate labels, a 21-joint hand
 * skeleton, and pale telemetry parked at the frame edges: the instrument layer
 * of a robot's-eye or training-data shot.
 *
 * Targets come from three places that mix: up to six manual points, AUTO
 * targets found in the footage every frame (motion against the previous
 * frame, brightness, or closeness to a picked colour, with blob size limits
 * and a spatial ID order so numbers do not shuffle), and one or two procedural
 * hands built from a wrist point, palm direction, spread and per-finger curl.
 *
 * Each target ACQUIRES: it searches (large, loose, spinning, trailing nested
 * echo circles), snaps tight with an overshoot, then holds with a slight
 * jitter; Signal Loss makes it drop out and re-acquire. Play Mode drives that
 * from layer time, a keyframed Progress, or a loop.
 *
 * Not covered elsewhere: ZT Game HUD is fight-game bars anchored to the
 * frame, ZT Track Attach pins a layer to a tracked point, ZT Skeleton is a
 * bone rig that deforms art, ZT Security Feed is a DVR look. None draws a
 * tracking overlay and none finds targets.
 *
 * Auto detection is a pure function of the frames it reads (never of earlier
 * renders), and the motion cue's earlier frame is checked out and always
 * checked back in. Visual core in ZTFX_TrackHUD.h.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_TrackHUD.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    THD_INPUT = 0,

    THD_T_MASTER,
    THD_PLAYMODE, THD_PROGRESS, THD_ACQUIRE, THD_STAGGER, THD_LOOPLEN,
    THD_SEARCHSIZE, THD_OVERSHOOT, THD_JITTER, THD_LOSS,
    THD_T_MASTER_END,

    THD_T_MANUAL,
    THD_MCOUNT,
    THD_P1, THD_Z1, THD_P2, THD_Z2, THD_P3, THD_Z3,
    THD_P4, THD_Z4, THD_P5, THD_Z5, THD_P6, THD_Z6,
    THD_T_MANUAL_END,

    THD_T_AUTO,
    THD_CUE, THD_AMAX, THD_SENS, THD_KEYCOL, THD_MINBLOB, THD_MAXBLOB,
    THD_ORDER, THD_ADEPTH, THD_ALAYERS,
    THD_T_AUTO_END,

    THD_T_HAND,
    THD_HANDS, THD_WRIST1, THD_PALM1, THD_WRIST2, THD_PALM2,
    THD_HSIZE, THD_SPREAD,
    THD_CURL_T, THD_CURL_I, THD_CURL_M, THD_CURL_R, THD_CURL_P,
    THD_PITCH, THD_HDEPTH, THD_JOINT,
    THD_T_HAND_END,

    THD_T_MARKER,
    THD_RETICLE, THD_RETR, THD_GAPS, THD_SPIN, THD_TICKS, THD_ARCS, THD_ECHOES,
    THD_LOCKRING, THD_LOCKR,
    THD_BOX, THD_BOXW, THD_BOXH, THD_BRACKET, THD_GHOSTOFF, THD_GHOSTZ,
    THD_CROSS, THD_CONTACT, THD_LINK,
    THD_T_MARKER_END,

    THD_T_LABEL,
    THD_LABEL, THD_LEADANG, THD_LEADLEN, THD_TEXTPX, THD_FLICKER,
    THD_T_LABEL_END,

    THD_T_TELE,
    THD_TELE, THD_SCROLL, THD_MARGIN, THD_STATUS, THD_MARKS,
    THD_T_TELE_END,

    THD_T_LOOK,
    THD_COL_PRIMARY, THD_COL_SECONDARY, THD_COL_ALERT,
    THD_WEIGHT, THD_GLOW, THD_OPACITY, THD_CHROMA, THD_BARREL,
    THD_T_LOOK_END,

    THD_T_DEPTH,
    THD_LAYERSEP, THD_FOG, THD_FOCUS, THD_DOF,
    THD_T_DEPTH_END,

    THD_T_SPACE,
    THD_USECAM, THD_FOCAL,
    THD_T_SPACE_END,

    THD_COMPOSITE,
    THD_SEED,
    THD_NUM_PARAMS
};

enum { THD_CMP_OVER = 1, THD_CMP_ONLY };

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Track HUD v%d.%d\rA machine-vision tracking overlay: reticles, "
               "lock rings, boxes, labels, a hand skeleton and telemetry. Targets "
               "are manual points, blobs found in the footage (motion, brightness "
               "or colour), and procedural hands. Each one searches, snaps and holds.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // WIDE_TIME_INPUT: the motion cue checks out the input at an earlier time.
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT
                         | PF_OutFlag_NON_PARAM_VARY;       // Glo=6
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;     // Glo2=2
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    /* ---- Tracking (master) ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Tracking", THD_T_MASTER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 3, 1, "Auto|Progress %|Loop", THD_PLAYMODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Progress (%)", 0, 100, 0, 100, 100,
                         PF_Precision_TENTHS, 0, 0, THD_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Acquire Time (s)", 0.1, 10, 0.2, 4, 0.9,
                         PF_Precision_HUNDREDTHS, 0, 0, THD_ACQUIRE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stagger (%)", 0, 100, 0, 100, 35,
                         PF_Precision_INTEGER, 0, 0, THD_STAGGER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Loop Length (s)", 0.5, 60, 1, 12, 4,
                         PF_Precision_TENTHS, 0, 0, THD_LOOPLEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Search Size (x)", 1, 8, 1, 5, 3.4,
                         PF_Precision_TENTHS, 0, 0, THD_SEARCHSIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Snap Overshoot (%)", 0, 100, 0, 100, 50,
                         PF_Precision_INTEGER, 0, 0, THD_OVERSHOOT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hold Jitter", 0, 20, 0, 6, 0.8,
                         PF_Precision_TENTHS, 0, 0, THD_JITTER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Signal Loss (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, THD_LOSS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_MASTER_END);

    /* ---- Manual Targets ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Manual Targets", THD_T_MANUAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Manual Targets", 0, 6, 0, 6, 3,
                         PF_Precision_INTEGER, 0, 0, THD_MCOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Target 1", 30, 40, 0, THD_P1);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Target 1 Depth", -4000, 8000, -1500, 3000, 0,
                         PF_Precision_INTEGER, 0, 0, THD_Z1);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Target 2", 62, 58, 0, THD_P2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Target 2 Depth", -4000, 8000, -1500, 3000, 700,
                         PF_Precision_INTEGER, 0, 0, THD_Z2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Target 3", 80, 34, 0, THD_P3);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Target 3 Depth", -4000, 8000, -1500, 3000, -700,
                         PF_Precision_INTEGER, 0, 0, THD_Z3);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Target 4", 25, 72, 0, THD_P4);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Target 4 Depth", -4000, 8000, -1500, 3000, 0,
                         PF_Precision_INTEGER, 0, 0, THD_Z4);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Target 5", 50, 25, 0, THD_P5);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Target 5 Depth", -4000, 8000, -1500, 3000, 0,
                         PF_Precision_INTEGER, 0, 0, THD_Z5);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Target 6", 72, 76, 0, THD_P6);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Target 6 Depth", -4000, 8000, -1500, 3000, 0,
                         PF_Precision_INTEGER, 0, 0, THD_Z6);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_MANUAL_END);

    /* ---- Auto Targets ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Auto Targets", THD_T_AUTO);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Find Targets By", 4, 1, "Off|Motion|Brightness|Picked Colour", THD_CUE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Max Auto Targets", 0, 12, 0, 12, 4,
                         PF_Precision_INTEGER, 0, 0, THD_AMAX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Sensitivity (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, THD_SENS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Picked Colour", 255, 120, 30, THD_KEYCOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Smallest Blob", 4, 2000, 8, 400, 40,
                         PF_Precision_INTEGER, 0, 0, THD_MINBLOB);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Largest Blob", 8, 8000, 40, 2000, 600,
                         PF_Precision_INTEGER, 0, 0, THD_MAXBLOB);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("ID Order", 4, 1, "Left to Right|Top to Bottom|Largest First|Zone Code", THD_ORDER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Auto Depth", -4000, 8000, -1500, 3000, 0,
                         PF_Precision_INTEGER, 0, 0, THD_ADEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spread Across Layers (%)", 0, 100, 0, 100, 0,
                         PF_Precision_INTEGER, 0, 0, THD_ALAYERS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_AUTO_END);

    /* ---- Hand Skeleton ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Hand Skeleton", THD_T_HAND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hands", 3, 1, "Off|One Hand|Two Hands", THD_HANDS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Wrist 1", 30, 88, 0, THD_WRIST1);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Palm Direction 1", -12, THD_PALM1);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Wrist 2", 70, 88, 0, THD_WRIST2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Palm Direction 2", 12, THD_PALM2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hand Size", 20, 2000, 60, 800, 360,
                         PF_Precision_INTEGER, 0, 0, THD_HSIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Finger Spread (%)", 0, 100, 0, 100, 50,
                         PF_Precision_INTEGER, 0, 0, THD_SPREAD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Curl Thumb (%)", -100, 100, -30, 100, 15,
                         PF_Precision_INTEGER, 0, 0, THD_CURL_T);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Curl Index (%)", -100, 100, -30, 100, 10,
                         PF_Precision_INTEGER, 0, 0, THD_CURL_I);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Curl Middle (%)", -100, 100, -30, 100, 10,
                         PF_Precision_INTEGER, 0, 0, THD_CURL_M);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Curl Ring (%)", -100, 100, -30, 100, 15,
                         PF_Precision_INTEGER, 0, 0, THD_CURL_R);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Curl Pinky (%)", -100, 100, -30, 100, 20,
                         PF_Precision_INTEGER, 0, 0, THD_CURL_P);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Palm Pitch", -80, 80, -80, 80, 15,
                         PF_Precision_INTEGER, 0, 0, THD_PITCH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hand Depth", -4000, 8000, -1500, 3000, -300,
                         PF_Precision_INTEGER, 0, 0, THD_HDEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Joint Size", 1, 80, 2, 40, 14,
                         PF_Precision_TENTHS, 0, 0, THD_JOINT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_HAND_END);

    /* ---- Marker ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Marker", THD_T_MARKER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Reticle", 1, 0, THD_RETICLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Reticle Radius", 4, 1000, 10, 300, 76,
                         PF_Precision_INTEGER, 0, 0, THD_RETR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ring Gaps", 0, 12, 0, 8, 0,
                         PF_Precision_INTEGER, 0, 0, THD_GAPS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ring Spin (deg/s)", -720, 720, -180, 180, 40,
                         PF_Precision_INTEGER, 0, 0, THD_SPIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Dial Ticks", 0, 96, 0, 60, 0,
                         PF_Precision_INTEGER, 0, 0, THD_TICKS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Lock Arcs", 0, 8, 0, 6, 3,
                         PF_Precision_INTEGER, 0, 0, THD_ARCS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Search Echoes", 0, 8, 0, 8, 4,
                         PF_Precision_INTEGER, 0, 0, THD_ECHOES);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Lock Ring", 0, 0, THD_LOCKRING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Lock Ring Radius", 1, 200, 2, 40, 7,
                         PF_Precision_TENTHS, 0, 0, THD_LOCKR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Bounding Box", 0, 0, THD_BOX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Box Width", 8, 4000, 20, 1600, 640,
                         PF_Precision_INTEGER, 0, 0, THD_BOXW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Box Height", 8, 4000, 20, 1600, 600,
                         PF_Precision_INTEGER, 0, 0, THD_BOXH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Corner Brackets (%)", 2, 100, 5, 100, 100,
                         PF_Precision_INTEGER, 0, 0, THD_BRACKET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ghost Box Offset", -600, 600, -200, 200, 120,
                         PF_Precision_INTEGER, 0, 0, THD_GHOSTOFF);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Ghost Box Depth", -4000, 8000, -1000, 2000, 900,
                         PF_Precision_INTEGER, 0, 0, THD_GHOSTZ);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Crosshair Reach", 0, 2000, 0, 400, 0,
                         PF_Precision_INTEGER, 0, 0, THD_CROSS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Contact Ticks", 0, 12, 0, 12, 3,
                         PF_Precision_INTEGER, 0, 0, THD_CONTACT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Link Targets", 0, 0, THD_LINK);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_MARKER_END);

    /* ---- Label ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Label", THD_T_LABEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Label Shows", 4, 2, "Off|ID|ID + Confidence|ID + Confidence + Coordinates", THD_LABEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Leader Angle", 50, THD_LEADANG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Leader Length", 0, 1000, 0, 300, 0,
                         PF_Precision_INTEGER, 0, 0, THD_LEADLEN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Text Size", 5, 120, 7, 48, 11,
                         PF_Precision_TENTHS, 0, 0, THD_TEXTPX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Confidence Flicker (%)", 0, 100, 0, 100, 60,
                         PF_Precision_INTEGER, 0, 0, THD_FLICKER);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_LABEL_END);

    /* ---- Telemetry ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Telemetry", THD_T_TELE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Telemetry Blocks", 4, 4, "Off|Corners|Sides|Corners + Sides", THD_TELE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Scroll Speed", 0, 30, 0, 12, 3,
                         PF_Precision_TENTHS, 0, 0, THD_SCROLL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Edge Margin", 0, 600, 0, 200, 36,
                         PF_Precision_INTEGER, 0, 0, THD_MARGIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Status Line", 1, 0, THD_STATUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Registration Marks (spacing)", 0, 1000, 0, 400, 320,
                         PF_Precision_INTEGER, 0, 0, THD_MARKS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_TELE_END);

    /* ---- Look ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Look", THD_T_LOOK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Primary", 255, 92, 33, THD_COL_PRIMARY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Secondary", 237, 242, 247, THD_COL_SECONDARY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Alert", 255, 41, 31, THD_COL_ALERT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Weight", 0.5, 12, 0.5, 6, 1.5,
                         PF_Precision_TENTHS, 0, 0, THD_WEIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glow (%)", 0, 100, 0, 100, 30,
                         PF_Precision_INTEGER, 0, 0, THD_GLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Opacity", 0, 100, 0, 100, 100,
                         PF_Precision_INTEGER, 0, 0, THD_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Chromatic Edge", 0, 12, 0, 6, 1.2,
                         PF_Precision_TENTHS, 0, 0, THD_CHROMA);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Barrel Curve (%)", 0, 100, 0, 100, 20,
                         PF_Precision_INTEGER, 0, 0, THD_BARREL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_LOOK_END);

    /* ---- Depth ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Depth Layers", THD_T_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Layer Separation", 50, 6000, 100, 2000, 600,
                         PF_Precision_INTEGER, 0, 0, THD_LAYERSEP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Depth Fog (%)", 0, 100, 0, 100, 30,
                         PF_Precision_INTEGER, 0, 0, THD_FOG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Focus Depth", -4000, 8000, -1500, 3000, 0,
                         PF_Precision_INTEGER, 0, 0, THD_FOCUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Depth Blur", 0, 40, 0, 12, 0,
                         PF_Precision_TENTHS, 0, 0, THD_DOF);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_DEPTH_END);

    /* ---- 3D Space (last topic) ---- */
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("3D Space", THD_T_SPACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, THD_USECAM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Focal Length (no camera)", 200, 4000, 300, 2000, 1200,
                         PF_Precision_INTEGER, 0, 0, THD_FOCAL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(THD_T_SPACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, 1, "Over Input|HUD Only", THD_COMPOSITE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 1000, 0, 100, 5,
                         PF_Precision_INTEGER, 0, 0, THD_SEED);

    out_data->num_params = THD_NUM_PARAMS;
    return PF_Err_NONE;
}

/*
 * The earlier frame for the motion cue. A checkout that succeeded is ALWAYS
 * checked in — the destructor runs on every way out of Render, including an
 * exception on its way to the catch in EntryPointFunc (guide section 9).
 */
struct PrevFrame {
    PF_InData*  in_data;
    PF_ParamDef def;
    bool        out;
    explicit PrevFrame(PF_InData* in) : in_data(in), out(false) { AEFX_CLR_STRUCT(def); }
    void checkout(A_long when, A_long step) {
        if (out) return;
        out = PF_CHECKOUT_PARAM(in_data, THD_INPUT, when, step,
                                in_data->time_scale, &def) == PF_Err_NONE;
    }
    ~PrevFrame() { if (out) PF_CHECKIN_PARAM(in_data, &def); }
    PrevFrame(const PrevFrame&);
    PrevFrame& operator=(const PrevFrame&);
};

static inline THCol colOf(const PF_Pixel& p) {
    THCol c; c.r = p.red / 255.0f; c.g = p.green / 255.0f; c.b = p.blue / 255.0f;
    return c;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[THD_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    const float ds = dsx(in_data);
    const int orgX = (int)in_data->output_origin_x;
    const int orgY = (int)in_data->output_origin_y;
    auto S = [&](int id) { return (float)params[id]->u.fs_d.value; };
    auto PX = [&](int id) { return (float)FIX_2_FLOAT(params[id]->u.td.x_value) + (float)orgX; };
    auto PY = [&](int id) { return (float)FIX_2_FLOAT(params[id]->u.td.y_value) + (float)orgY; };
    auto ANG = [&](int id) { return (float)FIX_2_FLOAT(params[id]->u.ad.value) * (kPI / 180.0f); };

    TrackHUDParams P;
    P.ds = ds;
    P.time = in_data->time_scale ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    P.seed = (uint32_t)(int)S(THD_SEED) + 1u;

    P.playMode = params[THD_PLAYMODE]->u.pd.value;
    P.progress = S(THD_PROGRESS) / 100.0f;
    P.acquire = S(THD_ACQUIRE);
    P.stagger = S(THD_STAGGER) / 100.0f;
    P.loopLen = S(THD_LOOPLEN);
    P.searchSize = S(THD_SEARCHSIZE);
    P.overshoot = S(THD_OVERSHOOT) / 100.0f;
    P.jitter = S(THD_JITTER) * ds;
    P.lossRate = S(THD_LOSS) / 100.0f;

    P.manualCount = (int)S(THD_MCOUNT);
    static const int kPt[TH_MAX_MANUAL] = { THD_P1, THD_P2, THD_P3, THD_P4, THD_P5, THD_P6 };
    static const int kZ[TH_MAX_MANUAL]  = { THD_Z1, THD_Z2, THD_Z3, THD_Z4, THD_Z5, THD_Z6 };
    for (int i = 0; i < TH_MAX_MANUAL; ++i) {
        P.mx[i] = PX(kPt[i]); P.my[i] = PY(kPt[i]); P.mz[i] = S(kZ[i]) * ds;
    }

    P.autoDepth = S(THD_ADEPTH) * ds;
    P.autoLayers = S(THD_ALAYERS) / 100.0f;

    P.hands = params[THD_HANDS]->u.pd.value;
    P.wristX[0] = PX(THD_WRIST1); P.wristY[0] = PY(THD_WRIST1); P.palmDir[0] = ANG(THD_PALM1);
    P.wristX[1] = PX(THD_WRIST2); P.wristY[1] = PY(THD_WRIST2); P.palmDir[1] = ANG(THD_PALM2);
    P.handSize = S(THD_HSIZE) * ds;
    P.spread = S(THD_SPREAD) / 100.0f;
    P.curl[0] = S(THD_CURL_T) / 100.0f; P.curl[1] = S(THD_CURL_I) / 100.0f;
    P.curl[2] = S(THD_CURL_M) / 100.0f; P.curl[3] = S(THD_CURL_R) / 100.0f;
    P.curl[4] = S(THD_CURL_P) / 100.0f;
    P.palmPitch = S(THD_PITCH);
    P.handDepth = S(THD_HDEPTH) * ds;
    P.jointSize = S(THD_JOINT) * ds;

    P.reticle = params[THD_RETICLE]->u.bd.value != 0;
    P.retR = S(THD_RETR) * ds;
    P.retGaps = (int)S(THD_GAPS);
    P.retSpin = S(THD_SPIN);
    P.dialTicks = (int)S(THD_TICKS);
    P.lockArcs = (int)S(THD_ARCS);
    P.echoes = (int)S(THD_ECHOES);
    P.lockRing = params[THD_LOCKRING]->u.bd.value != 0;
    P.lockR = S(THD_LOCKR) * ds;
    P.box = params[THD_BOX]->u.bd.value != 0;
    P.boxW = S(THD_BOXW) * ds;
    P.boxH = S(THD_BOXH) * ds;
    P.bracket = S(THD_BRACKET) / 100.0f;
    P.ghostOff = S(THD_GHOSTOFF) * ds;
    P.ghostDepth = S(THD_GHOSTZ) * ds;
    P.crossReach = S(THD_CROSS) * ds;
    P.contactTicks = (int)S(THD_CONTACT);
    P.link = params[THD_LINK]->u.bd.value != 0;

    P.label = params[THD_LABEL]->u.pd.value;
    P.leaderAng = ANG(THD_LEADANG);
    P.leaderLen = S(THD_LEADLEN) * ds;
    P.textPx = S(THD_TEXTPX) * ds;
    P.flicker = S(THD_FLICKER) / 100.0f;

    P.tele = params[THD_TELE]->u.pd.value;
    P.scroll = S(THD_SCROLL);
    P.margin = S(THD_MARGIN) * ds;
    P.status = params[THD_STATUS]->u.bd.value != 0;
    P.markSpacing = S(THD_MARKS) * ds;

    P.primary = colOf(params[THD_COL_PRIMARY]->u.cd.value);
    P.secondary = colOf(params[THD_COL_SECONDARY]->u.cd.value);
    P.alert = colOf(params[THD_COL_ALERT]->u.cd.value);
    P.lineWeight = S(THD_WEIGHT) * ds;
    P.glow = S(THD_GLOW) / 100.0f;
    P.opacity = S(THD_OPACITY) / 100.0f;
    P.chroma = S(THD_CHROMA) * ds;
    P.barrel = S(THD_BARREL) / 100.0f;

    P.layerSep = S(THD_LAYERSEP) * ds;
    P.fog = S(THD_FOG) / 100.0f;
    P.focusDepth = S(THD_FOCUS) * ds;
    P.dofBlur = S(THD_DOF) * ds;

    P.cam = readCamAE(in_data, (float)w, (float)h, S(THD_FOCAL),
                      params[THD_USECAM]->u.bd.value != 0);

    /* ---- auto targets: found from the frames, nothing else ---- */
    std::vector<THBlob> blobs;
    THDetectParams D;
    D.cue = params[THD_CUE]->u.pd.value;
    D.maxCount = (int)S(THD_AMAX);
    if (D.cue != TH_CUE_OFF && D.maxCount > 0 && src.base && src.w > 0 && src.h > 0) {
        D.sensitivity = S(THD_SENS) / 100.0f;
        const PF_Pixel kc = params[THD_KEYCOL]->u.cd.value;
        D.keyR = kc.red; D.keyG = kc.green; D.keyB = kc.blue;
        D.minPx = S(THD_MINBLOB) * ds;
        D.maxPx = S(THD_MAXBLOB) * ds;
        D.order = params[THD_ORDER]->u.pd.value;

        PrevFrame prev(in_data);                 // checked in when this scope ends
        Img prevImg;
        bool havePrev = false;
        if (D.cue == TH_CUE_MOTION) {
            A_long step = in_data->time_step;
            if (step < 0) step = -step;
            if (step == 0) step = 1;
            // The first frame has nothing before it; compare against the NEXT
            // one instead. Still a pure function of the footage.
            A_long when = in_data->current_time - step;
            if (when < 0) when = in_data->current_time + step;
            prev.checkout(when, step);
            if (prev.out && prev.def.u.ld.data &&
                prev.def.u.ld.width == src.w && prev.def.u.ld.height == src.h) {
                prevImg.init(&prev.def.u.ld);
                havePrev = true;
            }
        }
        if (D.cue != TH_CUE_MOTION || havePrev) {
            thDetect(src, havePrev ? &prevImg : nullptr, D, blobs);
            // blobs are in input-layer pixels; the output shares that origin
            for (THBlob& b : blobs) { b.x += (float)orgX; b.y += (float)orgY; }
        }
    }

    Plane aR, aG, aB, aA;
    aR.init(w, h); aG.init(w, h); aB.init(w, h); aA.init(w, h);
    renderTrackHUD(P, w, h, blobs, aR, aG, aB, aA);

    // writes every output pixel on both paths (gotcha 13)
    g3Composite(src, dst, w, h, aR, aG, aB, aA, orgX, orgY,
                params[THD_COMPOSITE]->u.pd.value == THD_CMP_ONLY);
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
