/*
 * ZT Genga - finished anime footage back into production paperwork.
 *
 * Genga are the key animation drawings of Japanese animation: pencil on pegged
 * paper, with the shadow areas marked in blue pencil and the highlights in
 * red, a cut number in the corner and timing notes in the margins. Shot one
 * after another under a camera they are a line test, with a seconds + koma
 * counter burned in.
 *
 * This effect goes on a shot (a full frame, or a cut-out character layer). It
 *   - scans the shot: ink lines, paint regions, and which parts of each region
 *     are shadow, second shadow and highlight;
 *   - makes shadows where the shot has none (the auto shader): a band on the
 *     side of every form that faces away from the Light, following its contour;
 *   - restyles the shadows: none (kagenashi), one or two tones, all shadow
 *     (zenkage), backlit rim (gyakko), hatched "touch" edge, solid black
 *     (beta), soft brush, highlights only;
 *   - shows the result as a genga drawing, the same over a colour wash, a line
 *     test, the finished colour cel, a flat shadow guide or a scan report;
 *   - adds the paperwork: counter, timecode, cut number, stamp, a time sheet
 *     strip, labels on the shadow areas and your own notes in any colour.
 *
 * All the picture maths is in ZTFX_Genga.h (the offline preview calls the same
 * function). This file reads the controls, holds drawings on 2s / 3s and opens
 * the notes window. Notes are saved in
 * %APPDATA%/ZinkTools/Genga/C<comp>_L<layer>.txt.
 */

#include "ZTFX_Common.h"
#include <limits>
#include "ZTFX_License.h"
#include "ZTFX_Genga.h"
// ZT Auto Shader 2's shading engine is compiled into this file (one translation unit)
#include "as2/ZTMapShader.cpp"
#include "as2/ZTCelShapes.cpp"
#include <map>
#include <fstream>
#include <sstream>
#include <mutex>
#include <cstdlib>
#include <memory>
#include "AE_GeneralPlug.h"

using namespace ztfx;
using namespace ztgenga;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 11

enum {
    GN_INPUT = 0,
    GN_LOOK,
    GN_STYLE,
    GN_SOURCE,
    GN_LIGHT,
    GN_AMOUNT,
    GN_TONE,
    GN_REVEAL,

    GN_T_SCAN,
    GN_SCAN_SENS,
    GN_SCAN_STRENGTH,
    GN_LINE_SENS,
    GN_LINE_WIDTH,
    GN_BORDER_SENS,
    GN_REACH,
    GN_KEEP_HI,
    GN_T_SCAN_END,

    GN_T_AUTO,
    GN_SHADOW_WIDTH,
    GN_SECOND,
    GN_GEN_HI,
    GN_CAST,
    GN_SIMPLIFY,
    GN_T_AUTO_END,

    GN_T_STYLE,
    GN_SHADOW_COLOUR,
    GN_SHADOW_DEPTH,
    GN_HI_COLOUR,
    GN_TOUCH_LEN,
    GN_TOUCH_SPACE,
    GN_SOFTNESS,
    GN_RIM_WIDTH,
    GN_T_STYLE_END,

    GN_T_PENCIL,
    GN_LINE_COLOUR,
    GN_LINE_STRENGTH,
    GN_ROUGH,
    GN_GRAIN,
    GN_SH_PENCIL,
    GN_SH2_PENCIL,
    GN_HL_PENCIL,
    GN_HL_FILL,
    GN_BL_PENCIL,
    GN_FILL,
    GN_GUIDE_WIDTH,
    GN_T_PENCIL_END,

    GN_T_PAPER,
    GN_PAPER,
    GN_PAPER_COLOUR,
    GN_TOOTH,
    GN_PEGS,
    GN_FRAME,
    GN_T_PAPER_END,

    GN_T_WORK,
    GN_OVERLAYS,
    GN_COUNTER,
    GN_COUNTER_OFFSET,
    GN_HOLD,
    GN_CUT,
    GN_STAMP,
    GN_SHEET,
    GN_LABELS,
    GN_EDIT,
    GN_TEXT_COLOUR,
    GN_COUNTER_COLOUR,
    GN_STAMP_COLOUR,
    GN_TEXT_SIZE,
    GN_REV,
    GN_T_WORK_END,

    GN_T_REVEAL,
    GN_REVEAL_STYLE,
    GN_WIPE_ANGLE,
    GN_WIPE_SOFT,
    GN_T_REVEAL_END,

    // appended (build 4): ZT Auto Shader 2's normal-map shading
    GN_T_AS2,
    GN_NORMAL,
    GN_NORMAL_STRENGTH,
    GN_FLIP_X,
    GN_FLIP_Y,
    GN_LIGHT_HEIGHT,
    GN_T_AS2_END,

    // appended (build 5): the Colour Genga look's fills
    GN_T_SETTEI,
    GN_FILL_COLOUR,
    GN_SKIN_FILL_COLOUR,
    GN_FILL_OUTLINE,
    GN_T_SETTEI_END,

    GN_DETAIL_PAINT,
    GN_DETAIL_SHADOW_REJECT,
    GN_DETAIL_JOIN,
    GN_T_RETOUCH,
    GN_RETOUCH_LIFT,
    GN_RETOUCH_INK,
    GN_RETOUCH_AMOUNT,
    GN_T_RETOUCH_END,
    GN_T_STRUCTURE, GN_FOLDS, GN_HINGE, GN_RIM_A, GN_RIM_B, GN_RIB_STRENGTH,
    GN_SHOW_EARLIER, GN_EARLIER_FRAME, GN_ISOLATE, GN_FIGURE_SEED, GN_CLOTH, GN_LIT, GN_SHADE,
    GN_FOLD_WASH, GN_CREASE, GN_CREASE_A, GN_CREASE_B, GN_PRINT, GN_SPOT, GN_CUFF_BAND, GN_CUFF_HL, GN_FAN_STRIPE, GN_EARLIER_FIGURE, GN_EARLIER_SEED, GN_T_STRUCTURE_END,
    GN_T_OVERLAP,GN_OCCLUDE,GN_PATCH,GN_ACTOR_TOP,GN_ACTOR_BOTTOM,GN_WIDTH_TOP,GN_WIDTH_BOTTOM,GN_JOIN_CUFF,GN_BAND_SEED,GN_HAND_CEL,GN_PALM,GN_FINGER,GN_COMPANION,GN_SECOND_TOP,GN_SECOND_BOTTOM,GN_CLEAN_CELS,GN_RECOVER,GN_WITNESS,GN_MARKS,GN_MARK_A,GN_MARK_B,GN_MARK_RADIUS,GN_FASTENER,GN_FASTENER_SEED,GN_UPPER_FOLD,GN_FOLD_START,GN_JUNCTION,GN_T_OVERLAP_END,
    GN_CLEAN_T,GN_CLEAN_AMOUNT,GN_CLEAN_LIMIT,GN_CLEAN_ARC,GN_MERGE_INK,GN_EYE_INK,GN_RETURN_AMOUNT,GN_RETURN_COLOUR,GN_CLEAN_END,
    GN_AREA_T,GN_INK_SUB_0,GN_INK_CAST_0=GN_INK_SUB_0+12,GN_AREA_END=GN_INK_CAST_0+8,
    GN_MAT_T,GN_MAT_0_0,GN_MAT_END=GN_MAT_0_0+3*7,
    GN_EYE_T,GN_EYE_0_0,GN_EYE_END=GN_EYE_0_0+2*3,
    GN_STROKE_T,GN_ARC_0_0,GN_STROKE_END=GN_ARC_0_0+17*3,
    GN_GARMENT_T,GN_GARMENT_EDGE_0,GN_GARMENT_END=GN_GARMENT_EDGE_0+12,
    GN_SHEET_PAINT_T,GN_SHEET_PAINT,GN_SHEET_BORDER,GN_SHEET_BLUE,GN_SHEET_YELLOW,GN_SHEET_PEACH,
    GN_PAINT_PICK_0,GN_FOLD_PAINT_0=GN_PAINT_PICK_0+24,GN_RED_MARK_0=GN_FOLD_PAINT_0+24,
    GN_EXTRA_FOLD_0=GN_RED_MARK_0+6,GN_OPEN_RIM=GN_EXTRA_FOLD_0+12,GN_SHEET_PAINT_END,
    GN_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Genga v%d.%d\rTurns a finished anime shot into a key animation drawing, a line test or a "
               "re-shaded cel. Scans the shot's shadows and highlights, makes shadows where there are none, "
               "restyles them (kagenashi, one or two tones, zenkage, backlit, touch, beta, soft) and adds the "
               "counter, cut number, stamp, time sheet and your notes.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION, STAGE_VERSION, BUILD_VERSION);
    // Reads the layer at the held drawing's time (WIDE_TIME_INPUT), the counter
    // and the boil change with time (NON_PARAM_VARY), every pixel reads the
    // whole frame (no PIX_INDEPENDENT).                                  (= 6)
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY;
    out_data->out_flags2 = 0;
    return PF_Err_NONE;
}

#define GN_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)
#define GN_COLOUR(NAME, R, G, B, ID) AEFX_CLR_STRUCT(def); PF_ADD_COLOR(NAME, R, G, B, ID)
#define GN_TOPIC(NAME, ID) AEFX_CLR_STRUCT(def); PF_ADD_TOPICX(NAME, PF_ParamFlag_START_COLLAPSED, ID)
#define GN_END(ID) AEFX_CLR_STRUCT(def); PF_END_TOPIC(ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Look", 8, GL_GENGA,
                 "Genga (Key Drawing)|Genga + Colour Wash|Line Test|Finished Colour|Shadow Guide|Scan Report|Colour Genga (Flat Fills)|Detailed Key Drawing", GN_LOOK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Shading Style", 10, GS_SHOT,
                 "From The Shot|Kagenashi (No Shadow)|One Shadow|Two Shadows|Zenkage (All Shadow)|Backlit Rim (Gyakko)|"
                 "Kage Touch (Hatched Edge)|Solid Black (Beta)|Soft Brush|Highlights Only", GN_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Shadows From", 4, GF_AUTO,
                 "Auto (Shot, Plus Normal Map If Set)|Shot Only|Normal Map Only (Auto Shader 2)|Shot + Normal Map", GN_SOURCE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light From", -45, GN_LIGHT);
    GN_SLIDER("Shadow Amount", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_AMOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Shadow Tone", 8, GT_SHOT,
                 "From The Shot|Cool Blue|Warm|Violet Dusk|Night|Sunset|Grey|Custom Colour", GN_TONE);
    GN_SLIDER("Reveal Footage", 0, 100, 0, 100, 0, PF_Precision_TENTHS, GN_REVEAL);

    GN_TOPIC("Scan", GN_T_SCAN);
    GN_SLIDER("Shadow Sensitivity", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_SCAN_SENS);
    GN_SLIDER("Scan Strength", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_SCAN_STRENGTH);
    GN_SLIDER("Line Sensitivity", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_LINE_SENS);
    GN_SLIDER("Widest Line", 2, 24, 2, 16, 6, PF_Precision_INTEGER, GN_LINE_WIDTH);
    GN_SLIDER("Colour Edge Sensitivity", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_BORDER_SENS);
    GN_SLIDER("Shading Reach (100 = Whole Frame)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_REACH);
    GN_SLIDER("Keep Highlights", 0, 100, 0, 100, 100, PF_Precision_INTEGER, GN_KEEP_HI);
    GN_END(GN_T_SCAN_END);

    GN_TOPIC("New Shadow Shapes", GN_T_AUTO);
    // build 3's shadow band and drop shadow are gone (they drew shadows the shot
    // does not have); the slots stay so saved projects keep their parameter order
    AEFX_CLR_STRUCT(def); def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_FLOAT_SLIDERX("Shadow Width (unused)", 2, 300, 2, 120, 26, PF_Precision_INTEGER, 0, 0, GN_SHADOW_WIDTH);
    GN_SLIDER("Second Shadow Size", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_SECOND);
    GN_SLIDER("Made Highlights", 0, 100, 0, 100, 0, PF_Precision_INTEGER, GN_GEN_HI);
    AEFX_CLR_STRUCT(def); def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_FLOAT_SLIDERX("Drop Shadow (unused)", 0, 120, 0, 60, 0, PF_Precision_INTEGER, 0, 0, GN_CAST);
    GN_SLIDER("Simplify Shapes", 0, 40, 0, 20, 5, PF_Precision_TENTHS, GN_SIMPLIFY);
    GN_END(GN_T_AUTO_END);

    GN_TOPIC("Style Details", GN_T_STYLE);
    GN_COLOUR("Custom Shadow Colour", 150, 160, 215, GN_SHADOW_COLOUR);
    GN_SLIDER("Shadow Depth", 0, 150, 0, 150, 100, PF_Precision_INTEGER, GN_SHADOW_DEPTH);
    GN_COLOUR("Highlight Colour", 255, 250, 235, GN_HI_COLOUR);
    GN_SLIDER("Touch Length", 2, 120, 2, 60, 14, PF_Precision_INTEGER, GN_TOUCH_LEN);
    GN_SLIDER("Touch Spacing", 2, 80, 2, 40, 9, PF_Precision_INTEGER, GN_TOUCH_SPACE);
    GN_SLIDER("Brush Softness", 1, 120, 1, 60, 10, PF_Precision_INTEGER, GN_SOFTNESS);
    GN_SLIDER("Rim Width", 1, 80, 1, 40, 8, PF_Precision_TENTHS, GN_RIM_WIDTH);
    GN_END(GN_T_STYLE_END);

    GN_TOPIC("Pencils", GN_T_PENCIL);
    GN_COLOUR("Line Pencil", 52, 52, 60, GN_LINE_COLOUR);
    GN_SLIDER("Line Strength", 0, 200, 0, 200, 100, PF_Precision_INTEGER, GN_LINE_STRENGTH);
    GN_SLIDER("Hand Wobble", 0, 8, 0, 4, 0.6, PF_Precision_TENTHS, GN_ROUGH);
    GN_SLIDER("Pencil Grain", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_GRAIN);
    GN_COLOUR("Shadow Pencil", 60, 120, 225, GN_SH_PENCIL);
    GN_COLOUR("Second Shadow Pencil", 235, 110, 170, GN_SH2_PENCIL);
    GN_COLOUR("Highlight Pencil", 230, 60, 50, GN_HL_PENCIL);
    GN_COLOUR("Highlight Fill", 250, 222, 70, GN_HL_FILL);
    GN_COLOUR("Black Fill Pencil", 60, 160, 90, GN_BL_PENCIL);
    GN_SLIDER("Area Fill", 0, 100, 0, 100, 50, PF_Precision_INTEGER, GN_FILL);
    GN_SLIDER("Guide Line Width", 0.8, 12, 0.8, 6, 1.6, PF_Precision_TENTHS, GN_GUIDE_WIDTH);
    GN_END(GN_T_PENCIL_END);

    GN_TOPIC("Paper", GN_T_PAPER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Paper", 7, GP_WHITE,
                 "Genga White|Correction Yellow (Sakkan)|Correction Pink (Director)|Pale Aqua|Pale Green|Custom Colour|None (Transparent)",
                 GN_PAPER);
    GN_COLOUR("Custom Paper Colour", 250, 249, 244, GN_PAPER_COLOUR);
    GN_SLIDER("Paper Tooth", 0, 100, 0, 100, 40, PF_Precision_INTEGER, GN_TOOTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Peg Holes", 1, 0, GN_PEGS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Layout Frame", 0, 0, GN_FRAME);
    GN_END(GN_T_PAPER_END);

    GN_TOPIC("Timers and Notes", GN_T_WORK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Show Timers and Notes", 1, 0, GN_OVERLAYS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Counter", 5, GC_SECKOMA, "Seconds + Koma|Timecode|Frame Number|Seconds + Koma and Timecode|Off", GN_COUNTER);
    GN_SLIDER("Counter Start Frame", -100000, 100000, -240, 240, 0, PF_Precision_INTEGER, GN_COUNTER_OFFSET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hold Drawings", 4, 1, "Every Frame (1s)|On 2s|On 3s|On 4s", GN_HOLD);
    GN_SLIDER("Cut Number", 0, 9999, 0, 999, 1, PF_Precision_INTEGER, GN_CUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Stamp", 9, GM_GENGA, "None|GENGA|KEY ANIMATION|ROUGH|LAYOUT|SAKKAN CORRECTION|LINE TEST|RETAKE|OK", GN_STAMP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Time Sheet Strip", 1, 0, GN_SHEET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Label Shadow Areas", 1, 0, GN_LABELS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_BUTTON("Notes", "Edit Notes...", 0, PF_ParamFlag_SUPERVISE, GN_EDIT);
    GN_COLOUR("Text Colour", 52, 52, 60, GN_TEXT_COLOUR);
    GN_COLOUR("Counter Colour", 225, 45, 40, GN_COUNTER_COLOUR);
    GN_COLOUR("Stamp Colour", 215, 40, 45, GN_STAMP_COLOUR);
    GN_SLIDER("Text Size", 30, 400, 30, 300, 100, PF_Precision_INTEGER, GN_TEXT_SIZE);
    GN_SLIDER("Notes Revision (auto)", 0, 100000, 0, 100, 0, PF_Precision_INTEGER, GN_REV);
    GN_END(GN_T_WORK_END);

    GN_TOPIC("Reveal", GN_T_REVEAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Reveal Style", 3, GR_FADE, "Fade|Wipe|Paint In By Region", GN_REVEAL_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Wipe Direction", 90, GN_WIPE_ANGLE);
    GN_SLIDER("Wipe Softness", 0, 50, 0, 50, 6, PF_Precision_INTEGER, GN_WIPE_SOFT);
    GN_END(GN_T_REVEAL_END);

    GN_TOPIC("Auto Shader 2 (Normal Map)", GN_T_AS2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Normal Map", PF_LayerDefault_NONE, GN_NORMAL);
    GN_SLIDER("Normal Strength", 0, 5, 0, 2, 0.27, PF_Precision_HUNDREDTHS, GN_NORMAL_STRENGTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Flip Normal X", 0, 0, GN_FLIP_X);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Flip Normal Y", 0, 0, GN_FLIP_Y);
    GN_SLIDER("Light Height", 2, 200, 2, 150, 60, PF_Precision_INTEGER, GN_LIGHT_HEIGHT);
    GN_END(GN_T_AS2_END);

    GN_TOPIC("Colour Genga Fills", GN_T_SETTEI);
    GN_COLOUR("Shadow Fill", 190, 222, 248, GN_FILL_COLOUR);
    GN_COLOUR("Skin Shadow Fill", 248, 212, 178, GN_SKIN_FILL_COLOUR);
    GN_SLIDER("Fill Outline", 0, 100, 0, 100, 80, PF_Precision_INTEGER, GN_FILL_OUTLINE);
    GN_END(GN_T_SETTEI_END);

    GN_SLIDER("Paint Edges (Detailed Key)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, GN_DETAIL_PAINT);
    GN_SLIDER("Remove Paint Shadows", 0, 100, 0, 100, 0, PF_Precision_INTEGER, GN_DETAIL_SHADOW_REJECT);
    GN_SLIDER("Join Fine Lines", 0, 100, 0, 100, 0, PF_Precision_INTEGER, GN_DETAIL_JOIN);
    GN_TOPIC("Drawing Corrections", GN_T_RETOUCH);
    AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Lift Map", PF_LayerDefault_NONE, GN_RETOUCH_LIFT);
    AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Ink Map", PF_LayerDefault_NONE, GN_RETOUCH_INK);
    GN_SLIDER("Correction Amount", 0, 100, 0, 100, 0, PF_Precision_INTEGER, GN_RETOUCH_AMOUNT);
    GN_END(GN_T_RETOUCH_END);
    GN_TOPIC("Footage Construction", GN_T_STRUCTURE);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Fan Construction",3,1,"Off|Open Fan|Folded Fan",GN_FOLDS);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Fan Hinge",50,50,FALSE,GN_HINGE);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Rim Start",15,75,FALSE,GN_RIM_A);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Rim End",15,25,FALSE,GN_RIM_B);
    GN_SLIDER("Fan Rib Strength",0,100,0,100,100,PF_Precision_INTEGER,GN_RIB_STRENGTH);
    GN_SLIDER("Show Earlier Drawing",0,100,0,100,0,PF_Precision_INTEGER,GN_SHOW_EARLIER);
    GN_SLIDER("Earlier Source Frame",0,100000,0,500,0,PF_Precision_INTEGER,GN_EARLIER_FRAME);
    GN_SLIDER("Isolate Figure",0,100,0,100,0,PF_Precision_INTEGER,GN_ISOLATE);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Inside Figure",50,50,FALSE,GN_FIGURE_SEED);
    GN_SLIDER("Simplify Cloth",0,100,0,100,0,PF_Precision_INTEGER,GN_CLOTH);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Lit Cloth",40,60,FALSE,GN_LIT);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Shaded Cloth",50,60,FALSE,GN_SHADE);
    GN_SLIDER("Fan Fold Wash",0,100,0,100,0,PF_Precision_INTEGER,GN_FOLD_WASH);
    GN_SLIDER("Follow Cloth Crease",0,100,0,100,0,PF_Precision_INTEGER,GN_CREASE);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Crease Search Start",30,70,FALSE,GN_CREASE_A);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Crease Search End",60,50,FALSE,GN_CREASE_B);
    GN_SLIDER("Trace Printed Oval",0,100,0,100,0,PF_Precision_INTEGER,GN_PRINT);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Inside Printed Oval",38,50,FALSE,GN_SPOT);
    GN_SLIDER("Wristband Detail",0,100,0,100,0,PF_Precision_INTEGER,GN_CUFF_BAND);
    GN_SLIDER("Simplify Cuff Highlight",0,100,0,100,0,PF_Precision_INTEGER,GN_CUFF_HL);
    GN_SLIDER("Trace Fan Stripe",0,100,0,100,0,PF_Precision_INTEGER,GN_FAN_STRIPE);
    GN_SLIDER("Earlier Figure Detail",0,100,0,100,0,PF_Precision_INTEGER,GN_EARLIER_FIGURE);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Inside Earlier Figure",32,55,FALSE,GN_EARLIER_SEED);
    GN_END(GN_T_STRUCTURE_END);
    GN_TOPIC("Figure and Cuff Overlap",GN_T_OVERLAP);
    GN_SLIDER("Foreground Cel",0,100,0,100,0,PF_Precision_INTEGER,GN_OCCLUDE);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Earlier Tracking Detail",40,18,FALSE,GN_PATCH);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Earlier Upper Centre",38,0,FALSE,GN_ACTOR_TOP);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Earlier Lower Centre",29,100,FALSE,GN_ACTOR_BOTTOM);
    GN_SLIDER("Upper Half Width (%)",.1,50,.1,30,7,PF_Precision_TENTHS,GN_WIDTH_TOP);
    GN_SLIDER("Lower Half Width (%)",.1,50,.1,30,14,PF_Precision_TENTHS,GN_WIDTH_BOTTOM);
    GN_SLIDER("Join Sleeve to Cuff",0,100,0,100,0,PF_Precision_INTEGER,GN_JOIN_CUFF);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Inside Sleeve Band",65,65,FALSE,GN_BAND_SEED);
    GN_SLIDER("Hand over Fan",0,100,0,100,0,PF_Precision_INTEGER,GN_HAND_CEL);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Palm Paint",45,40,FALSE,GN_PALM);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Finger Paint",32,38,FALSE,GN_FINGER);
    GN_SLIDER("Companion Cel",0,100,0,100,0,PF_Precision_INTEGER,GN_COMPANION);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Companion Upper Centre",20,30,FALSE,GN_SECOND_TOP);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Companion Lower Centre",8,100,FALSE,GN_SECOND_BOTTOM);
    GN_SLIDER("Clear Paper Between Cels",0,100,0,100,0,PF_Precision_INTEGER,GN_CLEAN_CELS);
    GN_SLIDER("Recover Lit Fabric",0,100,0,100,0,PF_Precision_INTEGER,GN_RECOVER);
    GN_SLIDER("Other Finished Frame",0,100000,0,500,0,PF_Precision_INTEGER,GN_WITNESS);
    GN_SLIDER("Fabric Construction Marks",0,100,0,100,0,PF_Precision_INTEGER,GN_MARKS);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Earlier Fabric Mark",30,48,FALSE,GN_MARK_A);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Next Fabric Mark",28,77,FALSE,GN_MARK_B);
    GN_SLIDER("Mark Radius (%)",.1,20,.1,10,2.7f,PF_Precision_TENTHS,GN_MARK_RADIUS);
    GN_SLIDER("Trace Cuff Fastener",0,100,0,100,0,PF_Precision_INTEGER,GN_FASTENER);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Cuff Fastener Centre",62,60,FALSE,GN_FASTENER_SEED);
    GN_SLIDER("Upper Sleeve Fold",0,100,0,100,0,PF_Precision_INTEGER,GN_UPPER_FOLD);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Upper Crease Start",45,62,FALSE,GN_FOLD_START);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Crease Junction",59,62,FALSE,GN_JUNCTION);
    GN_END(GN_T_OVERLAP_END);
    GN_TOPIC("Clean Ink Drawing",GN_CLEAN_T);
    GN_SLIDER("Clean Ink",0,100,0,100,0,PF_Precision_INTEGER,GN_CLEAN_AMOUNT);
    GN_SLIDER("Limit Background Ink",0,100,0,100,0,PF_Precision_INTEGER,GN_CLEAN_LIMIT);
    GN_SLIDER("Follow Source Strokes",0,100,0,100,0,PF_Precision_INTEGER,GN_CLEAN_ARC);
    GN_SLIDER("Merge Paint Tones",0,100,0,100,0,PF_Precision_INTEGER,GN_MERGE_INK);
    GN_SLIDER("Trace Eyelids",0,100,0,100,0,PF_Precision_INTEGER,GN_EYE_INK);
    GN_SLIDER("Secondary Stroke Amount",0,100,0,100,0,PF_Precision_INTEGER,GN_RETURN_AMOUNT);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Secondary Stroke Pencil",48,46,50,GN_RETURN_COLOUR);
    GN_END(GN_CLEAN_END);
    char label[32];
    GN_TOPIC("Drawing Areas",GN_AREA_T);
    for(int i=0;i<12;++i){
        PF_SPRINTF(label,"Subject Boundary %d",i+1);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_INK_SUB_0+i);
    }
    for(int i=0;i<8;++i){
        PF_SPRINTF(label,"Second Subject Boundary %d",i+1);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_INK_CAST_0+i);
    }
    GN_END(GN_AREA_END);
    GN_TOPIC("Paint Samples",GN_MAT_T);
    const char* paintNames[]={"Top Left","Bottom Right","Paint A","Paint B","Paint C","Paint D","Outside"};
    for(int i=0;i<3;++i)for(int k=0;k<7;++k){
        PF_SPRINTF(label,"Material %d %s",i+1,paintNames[k]);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_MAT_0_0+i*7+k);
    }
    GN_END(GN_MAT_END);
    GN_TOPIC("Eye Landmarks",GN_EYE_T);
    const char* eyeNames[]={"Left Lash","Right Lash","Iris"};
    for(int i=0;i<2;++i)for(int k=0;k<3;++k){
        PF_SPRINTF(label,"Eye %d %s",i+1,eyeNames[k]);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_EYE_0_0+i*3+k);
    }
    GN_END(GN_EYE_END);
    GN_TOPIC("Source Stroke Guides",GN_STROKE_T);
    const char* strokeNames[]={"Start","Bend","End"};
    for(int i=0;i<17;++i)for(int k=0;k<3;++k){
        PF_SPRINTF(label,"Stroke %d %s",i+1,strokeNames[k]);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_ARC_0_0+i*3+k);
    }
    GN_END(GN_STROKE_END);
    GN_TOPIC("Garment Outline",GN_GARMENT_T);
    for(int i=0;i<12;++i){
        PF_SPRINTF(label,"Garment Boundary %d",i+1);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_GARMENT_EDGE_0+i);
    }
    GN_END(GN_GARMENT_END);
    GN_TOPIC("Flat Colour Drawing",GN_SHEET_PAINT_T);
    GN_SLIDER("Flat Colour Amount",0,100,0,100,0,PF_Precision_INTEGER,GN_SHEET_PAINT);
    GN_SLIDER("Colour Boundary Pencil",0,100,0,100,64,PF_Precision_INTEGER,GN_SHEET_BORDER);
    GN_COLOUR("Cloth Colour",198,225,255,GN_SHEET_BLUE);
    GN_COLOUR("Hair Colour",254,255,179,GN_SHEET_YELLOW);
    GN_COLOUR("Skin Colour",255,223,192,GN_SHEET_PEACH);
    const char* sheetMaterials[]={"Cloth","Hair","Skin"};
    for(int material=0;material<3;++material)for(int zone=0;zone<4;++zone)for(int role=0;role<2;++role){
        PF_SPRINTF(label,"%s %d %s",sheetMaterials[material],zone+1,role?"Paper":"Paint");
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_PAINT_PICK_0+8*material+2*zone+role);
    }
    const char* foldNames[]={"Cloth Fold 1","Cloth Fold 2","Hair Lock 1","Hair Lock 2","Hair Lock 3","Skin Plane"};
    const char* foldPoints[]={"Start","Edge","End","Inside"};
    for(int i=0;i<6;++i)for(int k=0;k<4;++k){
        PF_SPRINTF(label,"%s %s",foldNames[i],foldPoints[k]);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_FOLD_PAINT_0+4*i+k);
    }
    for(int i=0;i<2;++i)for(int k=0;k<3;++k){
        PF_SPRINTF(label,"Red Mark %d %s",i+1,strokeNames[k]);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_RED_MARK_0+3*i+k);
    }
    const char* extraFolds[]={"Cloth Fold 3","Skin Plane 2","Hair Lock 4"};
    for(int i=0;i<3;++i)for(int k=0;k<4;++k){
        PF_SPRINTF(label,"%s %s",extraFolds[i],foldPoints[k]);
        AEFX_CLR_STRUCT(def);PF_ADD_POINT(label,50,50,FALSE,GN_EXTRA_FOLD_0+4*i+k);
    }
    GN_SLIDER("Measured Open Fan Rim",0,100,0,100,0,PF_Precision_INTEGER,GN_OPEN_RIM);
    GN_END(GN_SHEET_PAINT_END);
    out_data->num_params = GN_NUM_PARAMS;
    return PF_Err_NONE;
}

// ------------------------------------------------------------------ notes
static bool layerIds(PF_InData* in_data, long* comp, long* layer, long* idx) {
    if (!in_data || !in_data->pica_basicP || in_data->appl_id == ZT_APPID_PREMIERE) return false;
    SPBasicSuite* bas = in_data->pica_basicP; bool ok = false;
    const AEGP_PFInterfaceSuite1* pfS = nullptr; const AEGP_LayerSuite5* lyS = nullptr; const AEGP_CompSuite10* cpS = nullptr; const AEGP_ItemSuite9* itS = nullptr;
    auto get = [&](const char* n, int v, const void** o) { if (bas->AcquireSuite(n, v, o) != kSPNoError || !*o) *o = nullptr; };
    get(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1, (const void**)&pfS); get(kAEGPLayerSuite, kAEGPLayerSuiteVersion5, (const void**)&lyS);
    get(kAEGPCompSuite, kAEGPCompSuiteVersion10, (const void**)&cpS); get(kAEGPItemSuite, kAEGPItemSuiteVersion9, (const void**)&itS);
    AEGP_LayerH lh = nullptr; AEGP_CompH ch = nullptr; AEGP_ItemH ih = nullptr; AEGP_LayerIDVal id = 0; A_long iid = 0, li = -1;
    if (pfS && lyS && cpS && itS && !pfS->AEGP_GetEffectLayer(in_data->effect_ref, &lh) && lh && !lyS->AEGP_GetLayerID(lh, &id) &&
        !lyS->AEGP_GetLayerIndex(lh, &li) && !lyS->AEGP_GetLayerParentComp(lh, &ch) && ch && !cpS->AEGP_GetItemFromComp(ch, &ih) && ih && !itS->AEGP_GetItemID(ih, &iid)) {
        *comp = (long)iid; *layer = (long)id; *idx = (long)li + 1; ok = true; }
    if (itS) bas->ReleaseSuite(kAEGPItemSuite, kAEGPItemSuiteVersion9);
    if (cpS) bas->ReleaseSuite(kAEGPCompSuite, kAEGPCompSuiteVersion10);
    if (lyS) bas->ReleaseSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion5);
    if (pfS) bas->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    return ok;
}
static std::string notesPath(long comp, long layer) {
    const char* ad = std::getenv("APPDATA"); std::string p = ad ? ad : "C:";
    for (char& c : p) if (c == '\\') c = '/';
    char b[64]; std::snprintf(b, sizeof(b), "/ZinkTools/Genga/C%ld_L%ld.txt", comp, layer);
    return p + b;
}
static std::string readNotes(const std::string& path, int rev) {
    static std::mutex mu; static std::map<std::string, std::pair<int, std::string>> cache;
    std::lock_guard<std::mutex> lk(mu);
    auto it = cache.find(path);
    if (it == cache.end() || it->second.first != rev) {
        std::ifstream f(path, std::ios::binary); std::stringstream ss; if (f) ss << f.rdbuf();
        std::string s = ss.str(); if (s.size() > 20000) s.resize(20000);
        if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s.erase(0, 3);
        cache[path] = { rev, s }; it = cache.find(path);
    }
    return it->second.second;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }
static inline void colour(PF_ParamDef* params[], int id, float rgb[3]) {
    const PF_Pixel c = params[id]->u.cd.value;
    rgb[0] = c.red; rgb[1] = c.green; rgb[2] = c.blue;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_Err err = PF_Err_NONE;
    Img now, dst;
    now.init(&params[GN_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (now.w <= 0 || now.h <= 0 || !now.base) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);
        return PF_Err_NONE;
    }
    const float ds = std::max(0.05f, dsx(in_data));
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1, step = in_data->time_step ? in_data->time_step : 1;

    GengaParams P;
    P.look   = params[GN_LOOK]->u.pd.value;
    P.style  = params[GN_STYLE]->u.pd.value;
    P.source = params[GN_SOURCE]->u.pd.value;
    P.lightAngle   = (float)FIX_2_FLOAT(params[GN_LIGHT]->u.ad.value) * kPI / 180.0f;
    P.shadowAmount = slider(params, GN_AMOUNT) * 0.01f;
    P.tone   = params[GN_TONE]->u.pd.value;
    P.reveal = slider(params, GN_REVEAL) * 0.01f;

    P.scanSens = slider(params, GN_SCAN_SENS) * 0.01f;
    P.flatten  = slider(params, GN_SCAN_STRENGTH) * 0.02f;          // 50 = the tuned tolerance
    const float sens = slider(params, GN_LINE_SENS) * 0.01f;
    P.lineDepth  = sens <= 0.5f ? lerpf(0.60f, 0.30f, sens * 2.0f) : lerpf(0.30f, 0.10f, sens * 2.0f - 1.0f);
    P.lineRadius = std::max(1, (int)(slider(params, GN_LINE_WIDTH) * ds * 0.5f + 0.5f));
    P.minArea    = std::max(4, (int)(24.0f * ds * ds + 0.5f));
    P.borderSens = slider(params, GN_BORDER_SENS) * 0.01f;
    P.reach      = slider(params, GN_REACH) * 0.01f;
    P.keepHi     = slider(params, GN_KEEP_HI) * 0.01f;

    P.second      = slider(params, GN_SECOND) * 0.01f;
    P.genHi       = slider(params, GN_GEN_HI) * 0.01f;
    P.simplify    = slider(params, GN_SIMPLIFY) * ds;
    P.normalStrength = slider(params, GN_NORMAL_STRENGTH);
    P.flipX = params[GN_FLIP_X]->u.bd.value != 0;
    P.flipY = params[GN_FLIP_Y]->u.bd.value != 0;
    P.lightHeight = slider(params, GN_LIGHT_HEIGHT) * 0.01f;

    colour(params, GN_SHADOW_COLOUR, P.shadowRGB);
    P.shadowDepth = slider(params, GN_SHADOW_DEPTH) * 0.01f;
    colour(params, GN_HI_COLOUR, P.hiRGB);
    P.touchLen   = slider(params, GN_TOUCH_LEN) * ds;
    P.touchSpace = slider(params, GN_TOUCH_SPACE) * ds;
    P.softness   = slider(params, GN_SOFTNESS) * ds;
    P.rimWidth   = slider(params, GN_RIM_WIDTH) * ds;

    colour(params, GN_LINE_COLOUR, P.lineRGB);
    P.lineStrength = slider(params, GN_LINE_STRENGTH) * 0.01f;
    P.rough = slider(params, GN_ROUGH) * ds;
    P.grain = slider(params, GN_GRAIN) * 0.01f;
    colour(params, GN_SH_PENCIL, P.shRGB);
    colour(params, GN_SH2_PENCIL, P.sh2RGB);
    colour(params, GN_HL_PENCIL, P.hlRGB);
    colour(params, GN_HL_FILL, P.hlFillRGB);
    colour(params, GN_BL_PENCIL, P.blRGB);
    P.fill = slider(params, GN_FILL) * 0.01f;
    P.guideWidth = std::max(0.8f, slider(params, GN_GUIDE_WIDTH) * ds);

    P.paper = params[GN_PAPER]->u.pd.value;
    colour(params, GN_PAPER_COLOUR, P.paperRGB);
    P.tooth = slider(params, GN_TOOTH) * 0.01f;
    P.pegs = params[GN_PEGS]->u.bd.value != 0;
    P.frameGuide = params[GN_FRAME]->u.bd.value != 0;

    P.overlays = params[GN_OVERLAYS]->u.bd.value != 0;
    P.counter  = params[GN_COUNTER]->u.pd.value;
    P.counterOffset = (int)std::floor(slider(params, GN_COUNTER_OFFSET) + 0.5f);
    P.hold  = std::min(4, std::max(1, (int)params[GN_HOLD]->u.pd.value));
    P.cut   = (int)(slider(params, GN_CUT) + 0.5f);
    P.stamp = params[GN_STAMP]->u.pd.value;
    P.sheet = params[GN_SHEET]->u.bd.value != 0;
    P.labels = params[GN_LABELS]->u.bd.value != 0;
    colour(params, GN_TEXT_COLOUR, P.textRGB);
    colour(params, GN_COUNTER_COLOUR, P.counterRGB);
    colour(params, GN_STAMP_COLOUR, P.stampRGB);
    P.textSize = slider(params, GN_TEXT_SIZE) * 0.01f;
    { long c = 0, l = 0, i = 0; if (layerIds(in_data, &c, &l, &i)) P.notes = readNotes(notesPath(c, l), (int)slider(params, GN_REV)); }

    P.revealStyle = params[GN_REVEAL_STYLE]->u.pd.value;
    P.wipeAngle = (float)FIX_2_FLOAT(params[GN_WIPE_ANGLE]->u.ad.value) * kPI / 180.0f;
    P.wipeSoft  = slider(params, GN_WIPE_SOFT) * 0.01f;

    colour(params, GN_FILL_COLOUR, P.fillRGB);
    colour(params, GN_SKIN_FILL_COLOUR, P.skinFillRGB);
    P.fillOutline = slider(params, GN_FILL_OUTLINE) * 0.01f;
    P.paintEdges = slider(params, GN_DETAIL_PAINT) * 0.01f;
    P.rejectPaint = slider(params, GN_DETAIL_SHADOW_REJECT) * 0.01f;
    P.joinLines = slider(params, GN_DETAIL_JOIN) * 0.01f;
    P.retouchAmount = slider(params, GN_RETOUCH_AMOUNT) * 0.01f;

    auto point=[&](int id)->GPos {const auto& v=params[id]->u.td;
        return {float(FIX_2_FLOAT(v.x_value))/now.w,float(FIX_2_FLOAT(v.y_value))/now.h};};
    P.clean.amount=.01f*slider(params,GN_CLEAN_AMOUNT);
    P.sheetPaint.amount=.01f*slider(params,GN_SHEET_PAINT);
    if(P.sheetPaint.amount>0){
        P.sheetPaint.outline=.01f*slider(params,GN_SHEET_BORDER);
        P.sheetPaint.fanRim=.01f*slider(params,GN_OPEN_RIM);
        for(int i=0;i<3;++i)colour(params,GN_SHEET_BLUE+i,P.sheetPaint.rgb[i]);
        for(int i=0;i<12;++i)P.sheetPaint.picks[i]={point(GN_PAINT_PICK_0+2*i),point(GN_PAINT_PICK_0+2*i+1)};
        for(int i=0;i<6;++i){int j=GN_FOLD_PAINT_0+4*i;
            P.sheetPaint.folds[i]={{point(j),point(j+1),point(j+2)},point(j+3)};
        }
        for(int i=0;i<2;++i){int j=GN_RED_MARK_0+3*i;
            P.sheetPaint.redMarks[i]={point(j),point(j+1),point(j+2)};
        }
        for(int i=0;i<3;++i){int j=GN_EXTRA_FOLD_0+4*i;
            P.sheetPaint.folds[6+i]={{point(j),point(j+1),point(j+2)},point(j+3)};
        }
    }
    P.clean.limit=.01f*slider(params,GN_CLEAN_LIMIT);
    P.clean.accent=.01f*slider(params,GN_CLEAN_ARC);
    if(P.clean.limit>0){
        for(int i=0;i<12;++i)P.clean.subject[i]=point(GN_INK_SUB_0+i);
        for(int i=0;i<8;++i)P.clean.backgroundCast[i]=point(GN_INK_CAST_0+i);
    }
    if(P.clean.accent>0)for(int i=0;i<17;++i){
        int j=GN_ARC_0_0+3*i;P.clean.arcs[i]={point(j),point(j+1),point(j+2)};
    }
    P.clean.secondary=.01f*slider(params,GN_RETURN_AMOUNT);
    colour(params,GN_RETURN_COLOUR,P.clean.secondaryRGB);
    if(P.clean.amount>0)for(int i=0;i<12;++i)P.clean.garment[i]=point(GN_GARMENT_EDGE_0+i);
    P.clean.merge=.01f*slider(params,GN_MERGE_INK);
    P.clean.eyeInk=.01f*slider(params,GN_EYE_INK);
    if(P.clean.merge>0)for(int i=0;i<3;++i){
        int j=GN_MAT_0_0+7*i;auto& m=P.clean.materials[i];m.lo=point(j);m.hi=point(j+1);
        for(int k=0;k<4;++k)m.sample[k]=point(j+2+k);m.reject=point(j+6);
    }
    if(P.clean.eyeInk>0)for(int i=0;i<2;++i){
        int j=GN_EYE_0_0+3*i;P.clean.eyes[i]={point(j),point(j+1),point(j+2)};
    }
    auto& s=P.structure;
    s.folds=params[GN_FOLDS]->u.pd.value;
    s.hinge=point(GN_HINGE);s.rimA=point(GN_RIM_A);s.rimB=point(GN_RIM_B);
    s.ribAmount=.01f*slider(params,GN_RIB_STRENGTH);s.revealBehind=.01f*slider(params,GN_SHOW_EARLIER);
    s.isolate=.01f*slider(params,GN_ISOLATE);s.seed=point(GN_FIGURE_SEED);
    s.cloth=.01f*slider(params,GN_CLOTH);s.lit=point(GN_LIT);s.shade=point(GN_SHADE);
    s.wash=.01f*slider(params,GN_FOLD_WASH);s.crease=.01f*slider(params,GN_CREASE);
    s.creaseA=point(GN_CREASE_A);s.creaseB=point(GN_CREASE_B);
    s.motif=.01f*slider(params,GN_PRINT);s.spot=point(GN_SPOT);
    s.cuff=.01f*slider(params,GN_CUFF_BAND);
    s.cuffHighlight=.01f*slider(params,GN_CUFF_HL);
    s.stripe=.01f*slider(params,GN_FAN_STRIPE);
    s.earlierFigure=.01f*slider(params,GN_EARLIER_FIGURE);s.earlierSeed=point(GN_EARLIER_SEED);
    s.occlude=.01f*slider(params,GN_OCCLUDE);s.track=point(GN_PATCH);
    s.top=point(GN_ACTOR_TOP);s.bottom=point(GN_ACTOR_BOTTOM);
    s.upperWidth=.01f*slider(params,GN_WIDTH_TOP);s.lowerWidth=.01f*slider(params,GN_WIDTH_BOTTOM);
    s.joinCuff=.01f*slider(params,GN_JOIN_CUFF);s.bandSeed=point(GN_BAND_SEED);
    s.handCel=.01f*slider(params,GN_HAND_CEL);s.palm=point(GN_PALM);s.finger=point(GN_FINGER);
    s.companion=.01f*slider(params,GN_COMPANION);s.secondTop=point(GN_SECOND_TOP);s.secondBottom=point(GN_SECOND_BOTTOM);
    s.clearBetween=.01f*slider(params,GN_CLEAN_CELS);
    s.recover=.01f*slider(params,GN_RECOVER);s.marks=.01f*slider(params,GN_MARKS);
    s.markA=point(GN_MARK_A);s.markB=point(GN_MARK_B);s.markRadius=.01f*slider(params,GN_MARK_RADIUS);
    s.fastener=.01f*slider(params,GN_FASTENER);s.fastenerSeed=point(GN_FASTENER_SEED);
    s.upperFold=.01f*slider(params,GN_UPPER_FOLD);s.foldStart=point(GN_FOLD_START);s.junction=point(GN_JUNCTION);
    P.fps = (float)ts / (float)step;
    // frame number of the layer (floor, so negative layer time counts down cleanly)
    const A_long ct = in_data->current_time;
    const A_long frame = ct >= 0 ? ct / step : -((-ct + step - 1) / step);
    P.frame = (int)frame;
    const A_long held = frame >= 0 ? (frame / P.hold) * P.hold : -(((-frame + P.hold - 1) / P.hold) * P.hold);
    P.drawing = (int)(held / P.hold);
    P.scale = ds;

    // the normal map (ZT Auto Shader 2), read at the held drawing's time
    PF_ParamDef nd; AEFX_CLR_STRUCT(nd);
    bool haveNd = false;
    Img nrm;
    std::unique_ptr<zt::PoolScope> threads;
    if (P.source != GF_SCAN && !PF_CHECKOUT_PARAM(in_data, GN_NORMAL, held * step, step, ts, &nd)) {
        haveNd = true;
        if (nd.u.ld.data && nd.u.ld.width > 0 && nd.u.ld.height > 0) {
            nrm.init(&nd.u.ld);
            P.normal = &nrm;
            threads.reset(new zt::PoolScope());      // worker threads for Auto Shader 2, this render only
        }
    }
    struct NdCheckin { PF_InData* in; PF_ParamDef* p; bool on; ~NdCheckin() { if (on) PF_CHECKIN_PARAM(in, p); } } ndIn{ in_data, &nd, haveNd };

    PF_ParamDef historical{};Img previous;
    NdCheckin history{in_data,&historical,false};
    A_long earlier=A_long(slider(params,GN_EARLIER_FRAME)+.5f);
    if(P.look==GL_DETAIL && (s.folds==2 && s.revealBehind>0) && earlier<held &&
       !PF_CHECKOUT_PARAM(in_data,GN_INPUT,earlier*step,step,ts,&historical)){
        history.on=true;previous.init(&historical.u.ld);
        if(previous.base && previous.w==now.w && previous.h==now.h)s.earlier=&previous;
    }
    PF_ParamDef other{};Img witness;
    NdCheckin otherLease{in_data,&other,false};
    A_long otherFrame=A_long(slider(params,GN_WITNESS)+.5f);
    const long long otherTime=static_cast<long long>(otherFrame)*step;
    if(s.earlier && s.occlude>0 && s.recover>0 && otherFrame!=earlier &&
       otherTime>=0 && otherTime<=(std::numeric_limits<A_long>::max)()){
        if(otherFrame==frame)s.witness=&now;
        else if(!PF_CHECKOUT_PARAM(in_data,GN_INPUT,A_long(otherTime),step,ts,&other)){
            otherLease.on=true;witness.init(&other.u.ld);
            if(witness.base && witness.w==now.w && witness.h==now.h)s.witness=&witness;
        }
    }
    PF_ParamDef corrections[2]{};
    Img maps[2];
    NdCheckin release[2]={{in_data,&corrections[0],false},{in_data,&corrections[1],false}};
    if (P.look==GL_DETAIL && P.retouchAmount>0) {
        const int ids[]={GN_RETOUCH_LIFT,GN_RETOUCH_INK};
        for (int k=0;k<2;++k) {
            if (!PF_CHECKOUT_PARAM(in_data,ids[k],held*step,step,ts,&corrections[k])) {
                release[k].on=true;
                const auto& layer=corrections[k].u.ld;
                if (layer.data && layer.width==now.w && layer.height==now.h) {
                    maps[k].init(&corrections[k].u.ld);
                    P.retouch[k]=&maps[k];
                }
            }
        }
    }

    // the drawing on show: this frame, or the one the hold started on
    if (held != frame) {
        PF_ParamDef hd; AEFX_CLR_STRUCT(hd);
        err = PF_CHECKOUT_PARAM(in_data, GN_INPUT, held * step, step, ts, &hd);
        if (!err) {
            Img src; src.init(&hd.u.ld);
            if (src.base && src.w == now.w && src.h == now.h) gengaRender(src, dst, P, nullptr, &now);
            else gengaRender(now, dst, P, nullptr, nullptr);
            PF_Err e2 = PF_CHECKIN_PARAM(in_data, &hd);
            if (!err) err = e2;
        }
        return err;
    }
    gengaRender(now, dst, P, nullptr, nullptr);
    return err;
}

static AEGP_PluginID gnPluginID(const AEGP_UtilitySuite6* utS) {
    static AEGP_PluginID sID = 0L; static std::once_flag sOnce; static bool sFailed = false;
    if (!utS || !utS->AEGP_RegisterWithAEGP) return 0L;
    std::call_once(sOnce, [&]() { if (utS->AEGP_RegisterWithAEGP(nullptr, "ZT Genga", &sID)) sFailed = true; });
    return sFailed ? 0L : sID;
}
// "Edit Notes...": a window with one note per line
static void editButton(PF_InData* in_data) {
    long comp = 0, layer = 0, idx = 0; if (!layerIds(in_data, &comp, &layer, &idx)) return;
    SPBasicSuite* bas = in_data->pica_basicP; const AEGP_UtilitySuite6* utS = nullptr; const AEGP_MemorySuite1* meS = nullptr;
    if (bas->AcquireSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, (const void**)&utS) != kSPNoError) utS = nullptr;
    if (bas->AcquireSuite(kAEGPMemorySuite, kAEGPMemorySuiteVersion1, (const void**)&meS) != kSPNoError) meS = nullptr;
    const AEGP_PluginID pid = gnPluginID(utS);
    if (utS && meS && pid && utS->AEGP_ExecuteScript) {
        char hdr[512]; std::snprintf(hdr, sizeof(hdr), "var C=%ld,LI=%ld,PATH=\"%s\";", comp, idx, notesPath(comp, layer).c_str());
        const std::string script = std::string("(function(){") + hdr + R"JS(
try{var comp=null,i;for(i=1;i<=app.project.numItems;i++){var it=app.project.item(i);if(it instanceof CompItem&&it.id==C){comp=it;break;}}
if(!comp||LI<1||LI>comp.numLayers)return "nolayer";var EL=comp.layer(LI),P=EL.property("ADBE Effect Parade"),E=null;
for(i=1;i<=P.numProperties;i++)if(P.property(i).matchName=="Zink ZT Genga"){E=P.property(i);break;}if(!E)return "noeffect";
var DEF="# One note per line. Lines starting with # are ignored.\n# Where:   @tl @tc @tr @ml @c @mr @bl @bc @br   or   @40,25 (percent of the frame)\n# Colour:  red: blue: green: black: orange: purple: pink: yellow: white: grey:   or   #ff8800:\n# Extras:  !big !small !box !hand        Timed: 1+0-3+12:  (seconds+koma, from-to)\n# Fill-ins: {cut} {count} {sec} {koma} {frame} {tc}\n\n@bl blue: KAGE = 1-GOU\n@bl red: HI\n@tc orange: !small T.U  2+0\n@mr purple: !hand hold on 2s\n";
var f=new File(PATH),TXT=DEF;
if(f.exists){f.encoding="UTF-8";f.open("r");TXT=f.read();f.close();}
var w=new Window("dialog","ZT Genga - your notes");w.orientation="column";w.alignChildren="fill";
w.add("statictext",undefined,"One note per line: where, colour, extras, then the text. Example:  @tr red: !box RETAKE");
var e=w.add("edittext",undefined,TXT,{multiline:true,wantReturn:true,scrolling:true});e.preferredSize=[600,340];
var g=w.add("group");g.alignment="fill";
var bd=g.add("button",undefined,"Reset To Example");bd.onClick=function(){e.text=DEF;};
var bc=g.add("button",undefined,"Clear");bc.onClick=function(){e.text="";};
var b=w.add("group");b.alignment="right";b.add("button",undefined,"Cancel",{name:"cancel"});b.add("button",undefined,"Save",{name:"ok"});
if($.global.ZTGN_TEST!==undefined){e.text=$.global.ZTGN_TEST;}
else if(w.show()!=1)return "cancel";
var d=new Folder(f.parent.fsName);if(!d.exists){var pp=new Folder(d.parent.fsName);if(!pp.exists)pp.create();d.create();}
f.encoding="UTF-8";f.open("w");f.write(e.text.replace(/\r\n?/g,"\n"));f.close();
app.beginUndoGroup("ZT Genga: notes");
try{var R=E.property("Notes Revision (auto)");R.setValue(R.value+1);}catch(x3){}
app.endUndoGroup();return "saved";
}catch(err){try{app.endUndoGroup();}catch(z){}alert("ZT Genga: "+err.toString()+(err.line?" (line "+err.line+")":""));return "err";}})()
)JS";
        AEGP_MemHandle rh = nullptr, eh = nullptr;
        utS->AEGP_ExecuteScript(pid, script.c_str(), 0, &rh, &eh);
        if (rh) meS->AEGP_FreeMemHandle(rh);
        if (eh) meS->AEGP_FreeMemHandle(eh);
    }
    if (meS) bas->ReleaseSuite(kAEGPMemorySuite, kAEGPMemorySuiteVersion1);
    if (utS) bas->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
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
            case PF_Cmd_USER_CHANGED_PARAM: {
                const PF_UserChangedParamExtra* ex = reinterpret_cast<const PF_UserChangedParamExtra*>(extra);
                if (ex && ex->param_index == GN_EDIT) editButton(in_data);
            } break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
