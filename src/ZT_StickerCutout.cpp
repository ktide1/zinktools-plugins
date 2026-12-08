/*
 * ZT Sticker Cutout - turn the subject into a die-cut vinyl sticker.
 *
 * ZT Cel Edge cleans a cutout's edge, ZT Outline Ink strokes it, ZT Paper Comp
 * textures a layer and ZT Card Extrude gives it thickness. None of them makes
 * the object an editor actually reaches for: a printed sticker, with an even
 * rounded border, a laminate that catches the light, a cut edge, a corner that
 * has started to lift and a shadow that says it is stuck ON something.
 *
 * The subject is the layer's alpha when it has one; otherwise it is found in
 * the picture (see ZTFX_StickerCutout.h for the method and its limits), and
 * Whole Frame stickers the full picture with rounded corners. The cut line is
 * a threshold on an exact Euclidean distance field, which is why the border is
 * the same width everywhere and its outer corners are round.
 *
 * The sticker sits on a plane in comp 3D just above the surface its shadow
 * falls on, so shadow offset and laminate sheen both answer the comp camera.
 * Sticker Sheet adds a far grid of smaller copies; near dust floats in front.
 *
 * Everything visual lives in ZTFX_StickerCutout.h so the offline preview
 * (tests/stickercutout_preview.cpp) renders the very same code.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_StickerCutout.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    STK_INPUT = 0,
    STK_PRESET,

    STK_T_CUT,
    STK_SOURCE, STK_THRESHOLD, STK_SUBJECT, STK_CENTRE_BIAS, STK_STEADY,
    STK_SMOOTH, STK_GROW, STK_CORNER, STK_INSET,
    STK_T_CUT_END,

    STK_T_BORDER,
    STK_BORDER_W, STK_BORDER_COL, STK_OUTLINE_W, STK_OUTLINE_COL,
    STK_OUTLINE_GLOW, STK_KEYLINE, STK_LIP,
    STK_T_BORDER_END,

    STK_T_PRINT,
    STK_PRINT_STYLE, STK_POSTERISE, STK_DOT_SIZE, STK_SCREEN_ANGLE, STK_TEXTURE,
    STK_INK_EDGE, STK_INK_EDGE_W, STK_SATURATION, STK_INK_FADE, STK_STOCK,
    STK_T_PRINT_END,

    STK_T_LAM,
    STK_FINISH, STK_SHEEN, STK_SHEEN_W, STK_SHEEN_ANGLE, STK_SWEEP, STK_SHEEN_OFF,
    STK_CAM_RESP, STK_FOIL, STK_RAINBOW, STK_FOIL_PATTERN,
    STK_T_LAM_END,

    STK_T_PEEL,
    STK_PEEL, STK_PEEL_ANGLE, STK_CURL_R, STK_BACK_COL, STK_PEEL_SHADOW,
    STK_T_PEEL_END,

    STK_T_SHADOW,
    STK_LIGHT, STK_LIFT, STK_DROP, STK_SHADOW_DIST, STK_SHADOW_SOFT,
    STK_CONTACT, STK_SHADOW_COL,
    STK_T_SHADOW_END,

    STK_T_HAND,
    STK_WOB_SHIFT, STK_WOB_ROT, STK_WOB_FPS, STK_WARP, STK_WARP_SIZE,
    STK_T_HAND_END,

    STK_T_WEAR,
    STK_SCUFFS, STK_DUST, STK_EDGE_WEAR,
    STK_T_WEAR_END,

    STK_T_PLACE,
    STK_POSITION, STK_SCALE, STK_ROTATION, STK_TILT, STK_SWING, STK_DEPTH,
    STK_GROW_BOUNDS,
    STK_T_PLACE_END,

    STK_T_STICK,
    STK_PLAY, STK_PROGRESS, STK_STYLE, STK_DURATION, STK_LOOP,
    STK_T_STICK_END,

    STK_T_SHEET,
    STK_SHEET_ON, STK_COPY_SIZE, STK_SPACING, STK_COPY_ROT, STK_SHEET_DEPTH,
    STK_SHEET_FADE, STK_SHEET_COL, STK_SHEET_PAPER, STK_FAR_SOFT, STK_DRIFT,
    STK_NEAR_DUST,
    STK_T_SHEET_END,

    STK_T_BACK,
    STK_SURFACE_COL, STK_BD_DIM, STK_BD_BLUR, STK_BD_DESAT, STK_LIFT_OUT,
    STK_T_BACK_END,

    STK_T_SPACE,
    STK_USECAM, STK_FOCAL,
    STK_T_SPACE_END,

    STK_COMPOSITE,
    STK_OPACITY,
    STK_SEED,
    STK_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Sticker Cutout v%d.%d\rTurns the subject into a die-cut vinyl "
               "sticker: even rounded border, printed surface, laminate sheen, "
               "embossed cut edge, a peeled corner and real shadows, on a plane "
               "in comp 3D. Uses the layer alpha, or finds the subject in the "
               "picture. For a small cutout layer keep Grow Layer Bounds on.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY
                         | PF_OutFlag_WIDE_TIME_INPUT       // Mask Steadiness reads earlier frames
                         | PF_OutFlag_I_EXPAND_BUFFER;      // Glo=518
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;     // Glo2=2
    return PF_Err_NONE;
}

static float fval(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }
static StkCol cval(PF_ParamDef* params[], int id) {
    const PF_Pixel c = params[id]->u.cd.value;
    return StkCol(c.red / 255.0f, c.green / 255.0f, c.blue / 255.0f);
}
static float aval(PF_ParamDef* params[], int id) {
    return (float)FIX_2_FLOAT(params[id]->u.ad.value);
}

// The controls as the user set them: full-resolution units, no preset applied.
// Position and Subject Centre need the layer, so Render fills those itself.
static void ReadUser(PF_ParamDef* params[], StickerParams& P) {
    P.preset = params[STK_PRESET]->u.pd.value;

    P.source = params[STK_SOURCE]->u.pd.value;
    P.threshold = fval(params, STK_THRESHOLD);
    P.centreBias = fval(params, STK_CENTRE_BIAS);
    P.steady = fval(params, STK_STEADY);
    P.smooth = fval(params, STK_SMOOTH);
    P.grow = fval(params, STK_GROW);
    P.cornerR = fval(params, STK_CORNER);
    P.inset = fval(params, STK_INSET);

    P.borderW = fval(params, STK_BORDER_W);
    P.borderCol = cval(params, STK_BORDER_COL);
    P.outlineW = fval(params, STK_OUTLINE_W);
    P.outlineCol = cval(params, STK_OUTLINE_COL);
    P.outlineGlow = fval(params, STK_OUTLINE_GLOW);
    P.keyline = fval(params, STK_KEYLINE);
    P.lip = fval(params, STK_LIP);

    P.printStyle = params[STK_PRINT_STYLE]->u.pd.value;
    P.posterise = fval(params, STK_POSTERISE);
    P.dotSize = fval(params, STK_DOT_SIZE);
    P.screenAngle = aval(params, STK_SCREEN_ANGLE);
    P.texture = fval(params, STK_TEXTURE);
    P.inkEdge = fval(params, STK_INK_EDGE);
    P.inkEdgeW = fval(params, STK_INK_EDGE_W);
    P.saturation = fval(params, STK_SATURATION);
    P.inkFade = fval(params, STK_INK_FADE);
    P.stock = fval(params, STK_STOCK);

    P.finish = params[STK_FINISH]->u.pd.value;
    P.sheen = fval(params, STK_SHEEN);
    P.sheenWidth = fval(params, STK_SHEEN_W);
    P.sheenAngle = aval(params, STK_SHEEN_ANGLE);
    P.sweepSpeed = fval(params, STK_SWEEP);
    P.sheenOffset = fval(params, STK_SHEEN_OFF);
    P.camResponse = fval(params, STK_CAM_RESP);
    P.foil = fval(params, STK_FOIL);
    P.rainbow = fval(params, STK_RAINBOW);
    P.foilPattern = params[STK_FOIL_PATTERN]->u.pd.value;

    P.peel = fval(params, STK_PEEL);
    P.peelAngle = aval(params, STK_PEEL_ANGLE);
    P.curlR = fval(params, STK_CURL_R);
    P.backCol = cval(params, STK_BACK_COL);
    P.peelShadow = fval(params, STK_PEEL_SHADOW);

    P.lightAngle = aval(params, STK_LIGHT);
    P.lift = fval(params, STK_LIFT);
    P.dropShadow = fval(params, STK_DROP);
    P.shadowDist = fval(params, STK_SHADOW_DIST);
    P.shadowSoft = fval(params, STK_SHADOW_SOFT);
    P.contact = fval(params, STK_CONTACT);
    P.shadowCol = cval(params, STK_SHADOW_COL);

    P.wobShift = fval(params, STK_WOB_SHIFT);
    P.wobRot = fval(params, STK_WOB_ROT);
    P.wobFps = fval(params, STK_WOB_FPS);
    P.warp = fval(params, STK_WARP);
    P.warpSize = fval(params, STK_WARP_SIZE);

    P.scuffs = fval(params, STK_SCUFFS);
    P.dust = fval(params, STK_DUST);
    P.edgeWear = fval(params, STK_EDGE_WEAR);

    P.scale = fval(params, STK_SCALE);
    P.rotation = fval(params, STK_ROTATION);
    P.tilt = fval(params, STK_TILT);
    P.swing = fval(params, STK_SWING);
    P.depth = fval(params, STK_DEPTH);
    P.growBounds = params[STK_GROW_BOUNDS]->u.bd.value != 0 ? 1 : 0;

    P.playMode = params[STK_PLAY]->u.pd.value;
    P.progress = fval(params, STK_PROGRESS);
    P.style = params[STK_STYLE]->u.pd.value;
    P.duration = fval(params, STK_DURATION);
    P.loopLen = fval(params, STK_LOOP);

    P.sheetOn = params[STK_SHEET_ON]->u.bd.value != 0 ? 1 : 0;
    P.copySize = fval(params, STK_COPY_SIZE);
    P.spacing = fval(params, STK_SPACING);
    P.copyRot = fval(params, STK_COPY_ROT);
    P.sheetDepth = fval(params, STK_SHEET_DEPTH);
    P.sheetFade = fval(params, STK_SHEET_FADE);
    P.sheetCol = cval(params, STK_SHEET_COL);
    P.sheetPaper = fval(params, STK_SHEET_PAPER);
    P.farSoft = fval(params, STK_FAR_SOFT);
    P.drift = fval(params, STK_DRIFT);
    P.nearDust = fval(params, STK_NEAR_DUST);

    P.surfaceCol = cval(params, STK_SURFACE_COL);
    P.bdDim = fval(params, STK_BD_DIM);
    P.bdBlur = fval(params, STK_BD_BLUR);
    P.bdDesat = fval(params, STK_BD_DESAT);
    P.liftOut = params[STK_LIFT_OUT]->u.bd.value != 0 ? 1 : 0;

    P.composite = params[STK_COMPOSITE]->u.pd.value;
    P.opacity = fval(params, STK_OPACITY);
    P.seed = (int)fval(params, STK_SEED);
}

static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef*) {
    StickerParams P;
    ReadUser(params, P);
    stkApplyPreset(P);
    const float m = stkMargin(P);          // derived from what the settings draw
    const A_long mx = (A_long)(m * dsx(in_data) + 0.5f);
    const A_long my = (A_long)(m * dsy(in_data) + 0.5f);
    out_data->width  = params[STK_INPUT]->u.ld.width  + mx * 2;
    out_data->height = params[STK_INPUT]->u.ld.height + my * 2;
    out_data->origin.h = (A_short)std::min<A_long>(mx, 32767);
    out_data->origin.v = (A_short)std::min<A_long>(my, 32767);
    return PF_Err_NONE;
}

#define STK_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)
#define STK_COLOR(NAME, C, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_COLOR(NAME, (A_u_char)((C).r * 255.0f + 0.5f), (A_u_char)((C).g * 255.0f + 0.5f), \
                 (A_u_char)((C).b * 255.0f + 0.5f), ID)
#define STK_TOPIC(NAME, ID)  AEFX_CLR_STRUCT(def); PF_ADD_TOPIC(NAME, ID)
#define STK_END(ID)          AEFX_CLR_STRUCT(def); PF_END_TOPIC(ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const StickerParams D;                 // the struct's initialisers ARE the defaults

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", STK_PRESET_COUNT, 1,
                 "Classic White Border|Holographic Foil|Kraft Paper|Neon Outline|"
                 "Vintage Worn|Chrome|Peeling Label|Matte Black Vinyl|Comic Halftone",
                 STK_PRESET);

    STK_TOPIC("Cut-Out", STK_T_CUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Subject From", 4, D.source,
                 "Auto|Layer Alpha|Detect Subject|Whole Frame", STK_SOURCE);
    STK_SLIDER("Detect Threshold (%)", 0, 100, 0, 100, D.threshold, PF_Precision_INTEGER, STK_THRESHOLD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Subject Centre", 50, 50, 0, STK_SUBJECT);
    STK_SLIDER("Centre Bias (%)", 0, 100, 0, 100, D.centreBias, PF_Precision_INTEGER, STK_CENTRE_BIAS);
    STK_SLIDER("Mask Steadiness (frames)", 0, 5, 0, 5, D.steady, PF_Precision_INTEGER, STK_STEADY);
    STK_SLIDER("Cut Smoothing", 0, 80, 0, 40, D.smooth, PF_Precision_TENTHS, STK_SMOOTH);
    STK_SLIDER("Grow", -40, 120, -10, 40, D.grow, PF_Precision_TENTHS, STK_GROW);
    STK_SLIDER("Corner Radius (Whole Frame)", 0, 600, 0, 200, D.cornerR, PF_Precision_INTEGER, STK_CORNER);
    STK_SLIDER("Whole Frame Inset (%)", 0, 35, 0, 25, D.inset, PF_Precision_TENTHS, STK_INSET);
    STK_END(STK_T_CUT_END);

    STK_TOPIC("Border", STK_T_BORDER);
    STK_SLIDER("Border Width", 0, 400, 0, 80, D.borderW, PF_Precision_TENTHS, STK_BORDER_W);
    STK_COLOR("Border Colour", D.borderCol, STK_BORDER_COL);
    STK_SLIDER("Outline Width", 0, 200, 0, 30, D.outlineW, PF_Precision_TENTHS, STK_OUTLINE_W);
    STK_COLOR("Outline Colour", D.outlineCol, STK_OUTLINE_COL);
    STK_SLIDER("Outline Glow (%)", 0, 200, 0, 150, D.outlineGlow, PF_Precision_INTEGER, STK_OUTLINE_GLOW);
    STK_SLIDER("Ink Keyline", 0, 40, 0, 10, D.keyline, PF_Precision_TENTHS, STK_KEYLINE);
    STK_SLIDER("Die-Cut Lip (%)", 0, 100, 0, 100, D.lip, PF_Precision_INTEGER, STK_LIP);
    STK_END(STK_T_BORDER_END);

    STK_TOPIC("Print", STK_T_PRINT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Print Style", 3, D.printStyle, "Clean|Halftone|Paper Grain", STK_PRINT_STYLE);
    STK_SLIDER("Posterise (%)", 0, 100, 0, 100, D.posterise, PF_Precision_INTEGER, STK_POSTERISE);
    STK_SLIDER("Halftone Dot Size", 2, 60, 2, 20, D.dotSize, PF_Precision_TENTHS, STK_DOT_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Screen Angle", (A_long)D.screenAngle, STK_SCREEN_ANGLE);
    STK_SLIDER("Texture Amount (%)", 0, 100, 0, 100, D.texture, PF_Precision_INTEGER, STK_TEXTURE);
    STK_SLIDER("Ink Edge Darkening (%)", 0, 100, 0, 100, D.inkEdge, PF_Precision_INTEGER, STK_INK_EDGE);
    STK_SLIDER("Ink Edge Width", 1, 120, 1, 40, D.inkEdgeW, PF_Precision_TENTHS, STK_INK_EDGE_W);
    STK_SLIDER("Saturation (%)", 0, 200, 0, 200, D.saturation, PF_Precision_INTEGER, STK_SATURATION);
    STK_SLIDER("Ink Fade (%)", 0, 100, 0, 100, D.inkFade, PF_Precision_INTEGER, STK_INK_FADE);
    STK_SLIDER("Stock Show-Through (%)", 0, 100, 0, 100, D.stock, PF_Precision_INTEGER, STK_STOCK);
    STK_END(STK_T_PRINT_END);

    STK_TOPIC("Laminate", STK_T_LAM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Finish", 4, D.finish, "Gloss|Matte|Holographic|Chrome", STK_FINISH);
    STK_SLIDER("Sheen Amount (%)", 0, 100, 0, 100, D.sheen, PF_Precision_INTEGER, STK_SHEEN);
    STK_SLIDER("Sheen Width (%)", 3, 100, 3, 100, D.sheenWidth, PF_Precision_INTEGER, STK_SHEEN_W);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Sheen Angle", (A_long)D.sheenAngle, STK_SHEEN_ANGLE);
    STK_SLIDER("Sheen Sweeps Per Second", -4, 4, 0, 2, D.sweepSpeed, PF_Precision_HUNDREDTHS, STK_SWEEP);
    STK_SLIDER("Sheen Offset (%)", -1000, 1000, -100, 100, D.sheenOffset, PF_Precision_TENTHS, STK_SHEEN_OFF);
    STK_SLIDER("Camera Response (%)", 0, 400, 0, 200, D.camResponse, PF_Precision_INTEGER, STK_CAM_RESP);
    STK_SLIDER("Foil Amount (%)", 0, 100, 0, 100, D.foil, PF_Precision_INTEGER, STK_FOIL);
    STK_SLIDER("Rainbow Scale (%)", 10, 400, 10, 300, D.rainbow, PF_Precision_INTEGER, STK_RAINBOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Foil Pattern", 3, D.foilPattern, "Smooth|Shards|Sparkle", STK_FOIL_PATTERN);
    STK_END(STK_T_LAM_END);

    STK_TOPIC("Peeled Corner", STK_T_PEEL);
    STK_SLIDER("Peel Amount (%)", 0, 100, 0, 100, D.peel, PF_Precision_TENTHS, STK_PEEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Peel Angle", (A_long)D.peelAngle, STK_PEEL_ANGLE);
    STK_SLIDER("Curl Radius", 2, 400, 4, 120, D.curlR, PF_Precision_TENTHS, STK_CURL_R);
    STK_COLOR("Backing Colour", D.backCol, STK_BACK_COL);
    STK_SLIDER("Peel Shadow (%)", 0, 100, 0, 100, D.peelShadow, PF_Precision_INTEGER, STK_PEEL_SHADOW);
    STK_END(STK_T_PEEL_END);

    STK_TOPIC("Shadow & Light", STK_T_SHADOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light Direction", (A_long)D.lightAngle, STK_LIGHT);
    STK_SLIDER("Lift", 0, 200, 0, 40, D.lift, PF_Precision_TENTHS, STK_LIFT);
    STK_SLIDER("Drop Shadow (%)", 0, 100, 0, 100, D.dropShadow, PF_Precision_INTEGER, STK_DROP);
    STK_SLIDER("Shadow Distance", 0, 400, 0, 80, D.shadowDist, PF_Precision_TENTHS, STK_SHADOW_DIST);
    STK_SLIDER("Shadow Softness", 0, 200, 0, 60, D.shadowSoft, PF_Precision_TENTHS, STK_SHADOW_SOFT);
    STK_SLIDER("Contact Shadow (%)", 0, 100, 0, 100, D.contact, PF_Precision_INTEGER, STK_CONTACT);
    STK_COLOR("Shadow Colour", D.shadowCol, STK_SHADOW_COL);
    STK_END(STK_T_SHADOW_END);

    STK_TOPIC("Hand-Placed", STK_T_HAND);
    STK_SLIDER("Wobble Shift", 0, 40, 0, 10, D.wobShift, PF_Precision_TENTHS, STK_WOB_SHIFT);
    STK_SLIDER("Wobble Rotation", 0, 30, 0, 6, D.wobRot, PF_Precision_TENTHS, STK_WOB_ROT);
    STK_SLIDER("Wobble FPS", 1, 60, 1, 30, D.wobFps, PF_Precision_INTEGER, STK_WOB_FPS);
    STK_SLIDER("Paper Warp (%)", 0, 100, 0, 100, D.warp, PF_Precision_INTEGER, STK_WARP);
    STK_SLIDER("Warp Size", 20, 2000, 40, 800, D.warpSize, PF_Precision_INTEGER, STK_WARP_SIZE);
    STK_END(STK_T_HAND_END);

    STK_TOPIC("Wear", STK_T_WEAR);
    STK_SLIDER("Scuffs (%)", 0, 100, 0, 100, D.scuffs, PF_Precision_INTEGER, STK_SCUFFS);
    STK_SLIDER("Dust (%)", 0, 100, 0, 100, D.dust, PF_Precision_INTEGER, STK_DUST);
    STK_SLIDER("Edge Wear (%)", 0, 100, 0, 100, D.edgeWear, PF_Precision_INTEGER, STK_EDGE_WEAR);
    STK_END(STK_T_WEAR_END);

    STK_TOPIC("Placement", STK_T_PLACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Position", 50, 50, 0, STK_POSITION);
    STK_SLIDER("Scale (%)", 5, 400, 20, 200, D.scale, PF_Precision_TENTHS, STK_SCALE);
    STK_SLIDER("Rotation", -3600, 3600, -180, 180, D.rotation, PF_Precision_TENTHS, STK_ROTATION);
    STK_SLIDER("Tilt", -80, 80, -60, 60, D.tilt, PF_Precision_TENTHS, STK_TILT);
    STK_SLIDER("Swing", -80, 80, -60, 60, D.swing, PF_Precision_TENTHS, STK_SWING);
    STK_SLIDER("Depth", -2000, 6000, -800, 2500, D.depth, PF_Precision_INTEGER, STK_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Grow Layer Bounds", D.growBounds, 0, STK_GROW_BOUNDS);
    STK_END(STK_T_PLACE_END);

    STK_TOPIC("Stick-On", STK_T_STICK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 4, D.playMode, "Held|Auto Stick-On|Loop|Progress %", STK_PLAY);
    STK_SLIDER("Progress (%)", 0, 100, 0, 100, D.progress, PF_Precision_TENTHS, STK_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 2, D.style, "Slap Down|Peel On", STK_STYLE);
    STK_SLIDER("Duration (s)", 0.05, 10, 0.1, 3, D.duration, PF_Precision_HUNDREDTHS, STK_DURATION);
    STK_SLIDER("Loop Length (s)", 0.3, 60, 0.5, 10, D.loopLen, PF_Precision_HUNDREDTHS, STK_LOOP);
    STK_END(STK_T_STICK_END);

    STK_TOPIC("Sticker Sheet", STK_T_SHEET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Sticker Sheet", D.sheetOn, 0, STK_SHEET_ON);
    STK_SLIDER("Copy Size (%)", 4, 100, 8, 80, D.copySize, PF_Precision_INTEGER, STK_COPY_SIZE);
    STK_SLIDER("Spacing (%)", 60, 400, 80, 250, D.spacing, PF_Precision_INTEGER, STK_SPACING);
    STK_SLIDER("Copy Rotation", 0, 180, 0, 45, D.copyRot, PF_Precision_TENTHS, STK_COPY_ROT);
    STK_SLIDER("Sheet Depth", 0, 8000, 0, 3000, D.sheetDepth, PF_Precision_INTEGER, STK_SHEET_DEPTH);
    STK_SLIDER("Depth Fade (%)", 0, 100, 0, 100, D.sheetFade, PF_Precision_INTEGER, STK_SHEET_FADE);
    STK_COLOR("Sheet Colour", D.sheetCol, STK_SHEET_COL);
    STK_SLIDER("Sheet Paper (%)", 0, 100, 0, 100, D.sheetPaper, PF_Precision_INTEGER, STK_SHEET_PAPER);
    STK_SLIDER("Far Softness", 0, 20, 0, 8, D.farSoft, PF_Precision_TENTHS, STK_FAR_SOFT);
    STK_SLIDER("Sheet Drift", -400, 400, -60, 60, D.drift, PF_Precision_TENTHS, STK_DRIFT);
    STK_SLIDER("Near Dust (%)", 0, 100, 0, 100, D.nearDust, PF_Precision_INTEGER, STK_NEAR_DUST);
    STK_END(STK_T_SHEET_END);

    STK_TOPIC("Backdrop", STK_T_BACK);
    STK_COLOR("Surface Colour", D.surfaceCol, STK_SURFACE_COL);
    STK_SLIDER("Backdrop Dim (%)", 0, 100, 0, 100, D.bdDim, PF_Precision_INTEGER, STK_BD_DIM);
    STK_SLIDER("Backdrop Blur", 0, 100, 0, 30, D.bdBlur, PF_Precision_TENTHS, STK_BD_BLUR);
    STK_SLIDER("Backdrop Desaturate (%)", 0, 100, 0, 100, D.bdDesat, PF_Precision_INTEGER, STK_BD_DESAT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Lift Subject Out", D.liftOut, 0, STK_LIFT_OUT);
    STK_END(STK_T_BACK_END);

    STK_TOPIC("3D Space", STK_T_SPACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, STK_USECAM);
    STK_SLIDER("Focal Length (no camera)", 200, 4000, 300, 2000, 1200, PF_Precision_INTEGER, STK_FOCAL);
    STK_END(STK_T_SPACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 4, D.composite,
                 "Over Input|On Surface Colour|Sticker Only|Show Cut Mask", STK_COMPOSITE);
    STK_SLIDER("Opacity (%)", 0, 100, 0, 100, D.opacity, PF_Precision_INTEGER, STK_OPACITY);
    STK_SLIDER("Seed", 0, 1000, 0, 100, D.seed, PF_Precision_INTEGER, STK_SEED);

    out_data->num_params = STK_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[STK_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    const float ds = dsx(in_data);
    const int orgX = (int)in_data->output_origin_x;
    const int orgY = (int)in_data->output_origin_y;

    StickerParams P;
    ReadUser(params, P);
    stkApplyPreset(P);
    stkScalePixels(P, ds);

    // points arrive in layer pixels at the current resolution: no ds
    const float lw = (float)std::max(1, src.w), lh = (float)std::max(1, src.h);
    P.posOffX = (float)FIX_2_FLOAT(params[STK_POSITION]->u.td.x_value) - lw * 0.5f;
    P.posOffY = (float)FIX_2_FLOAT(params[STK_POSITION]->u.td.y_value) - lh * 0.5f;
    P.subjX = saturate((float)FIX_2_FLOAT(params[STK_SUBJECT]->u.td.x_value) / lw);
    P.subjY = saturate((float)FIX_2_FLOAT(params[STK_SUBJECT]->u.td.y_value) / lh);
    P.time = in_data->time_scale ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;

    P.cam = readCamAE(in_data, (float)w, (float)h, fval(params, STK_FOCAL),
                      params[STK_USECAM]->u.bd.value != 0);

    // Mask Steadiness: earlier frames of the input, newest first. Only the
    // detector uses them, so do not pay for checkouts it will not read.
    enum { kMaxPrev = 5 };
    PF_ParamDef prevDef[kMaxPrev];
    bool prevOut[kMaxPrev] = { false, false, false, false, false };
    Img prevImg[kMaxPrev];
    int nPrev = 0;
    const bool mayDetect = P.source == STK_SRC_AUTO || P.source == STK_SRC_DETECT;
    const int want = mayDetect ? std::min((int)kMaxPrev, std::max(0, (int)(P.steady + 0.5f))) : 0;
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    for (int i = 0; i < want; ++i) {
        AEFX_CLR_STRUCT(prevDef[i]);
        const A_long t = in_data->current_time - step * (A_long)(i + 1);
        if (PF_CHECKOUT_PARAM(in_data, STK_INPUT, t, step, in_data->time_scale,
                              &prevDef[i]) != PF_Err_NONE) continue;
        prevOut[i] = true;
        if (prevDef[i].u.ld.data && prevDef[i].u.ld.width == src.w &&
            prevDef[i].u.ld.height == src.h) {
            prevImg[nPrev].init(&prevDef[i].u.ld);
            ++nPrev;
        }
    }

    // every checkout is checked back in, including when the render throws
    PF_Err err = PF_Err_NONE;
    try {
        renderStickerCutout(P, src, nPrev ? prevImg : nullptr, nPrev, orgX, orgY, dst);
    } catch (...) {
        err = PF_Err_OUT_OF_MEMORY;
    }
    for (int i = 0; i < want; ++i)
        if (prevOut[i]) PF_CHECKIN_PARAM(in_data, &prevDef[i]);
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
            case PF_Cmd_FRAME_SETUP:  err = FrameSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
