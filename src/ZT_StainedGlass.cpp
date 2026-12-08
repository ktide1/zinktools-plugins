/*
 * ZT Stained Glass - rebuilds the picture as a leaded stained-glass window.
 *
 * The cut pattern is designed FROM the image: small pieces where it has detail,
 * large ones where it is flat, on a pattern lattice (organic quarries, long
 * shards, diamonds, a radial fan, brick, square tesserae). Each piece is one
 * sheet of coloured glass with its own texture, set in lead came with a rounded
 * profile and soldered at the junctions, with the source's line work fired on
 * as glass paint. It is lit from behind by a sun that blooms through the bright
 * pieces, throws rays, and spills colour onto the floor of the room.
 *
 * All of the picture is in ZTFX_StainedGlass.h. This file reads the controls
 * and does the one thing the header cannot: choose which FRAME the cut pattern
 * is designed from. A window whose leading is re-drawn every frame swims, so
 * the layout is held for a run of frames and re-cut early only when the shot
 * changes (a threshold on the difference between consecutive earlier frames).
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_StainedGlass.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    SG_INPUT = 0,
    SG_PRESET,
    SG_PRESET_STR,

    SG_T_CUT,
    SG_PATTERN, SG_PIECE, SG_DETAIL, SG_LEVELS, SG_SENS, SG_RELAX, SG_WOBBLE,
    SG_STRETCH, SG_GRAIN, SG_CENTRE, SG_SPOKES,
    SG_T_CUT_END,

    SG_T_HOLD,
    SG_HOLDMODE, SG_HOLDFRAMES, SG_LAYTIME, SG_RECUT, SG_CUTTHR,
    SG_T_HOLD_END,

    SG_T_COL,
    SG_COLMODE, SG_PALETTE, SG_PULL, SG_SAT, SG_JEWEL, SG_LIMIT, SG_BRIGHT, SG_IMAGE,
    SG_T_COL_END,

    SG_T_SURF,
    SG_MATERIAL, SG_GLASSTYPE, SG_TEXTURE, SG_TEXSCALE, SG_THICK, SG_HUEVAR,
    SG_REFR, SG_BUBBLES, SG_GRIME, SG_SHEEN,
    SG_T_SURF_END,

    SG_T_PAINT,
    SG_PAINTED, SG_LINEW, SG_MATTING, SG_PAINTCOL,
    SG_T_PAINT_END,

    SG_T_CAME,
    SG_CAMEW, SG_ROUND, SG_CAMECOL, SG_PATINA, SG_BEVEL, SG_LIGHTANG, SG_SOLDER,
    SG_CAMEWOB, SG_BORDER,
    SG_T_CAME_END,

    SG_T_LIGHT,
    SG_BACK, SG_SUNPOS, SG_SUNGLOW, SG_SUNSIZE, SG_SUNHEIGHT, SG_TOD, SG_WARMTH,
    SG_GLOW, SG_GLOWR, SG_GLOWTHR, SG_RAYS, SG_RAYLEN, SG_FLICKER, SG_FLICKSPD,
    SG_ROOMLIGHT,
    SG_T_LIGHT_END,

    SG_T_BUILD,
    SG_PLAY, SG_PROGRESS, SG_DURATION, SG_MOTION, SG_ORDER, SG_STAGGER, SG_TRAVEL,
    SG_TUMBLE,
    SG_T_BUILD_END,

    SG_T_ROOM,
    SG_SHAPE, SG_WSCALE, SG_ROOM, SG_WALLCOL, SG_FLOORDROP, SG_SPILL, SG_SPILLSOFT,
    SG_CAMEDEPTH, SG_MOTES, SG_MOTESIZE, SG_MOTEDRIFT, SG_DEPTHFADE,
    SG_T_ROOM_END,

    SG_T_SPACE,
    SG_USECAM, SG_FOCAL,
    SG_T_SPACE_END,

    SG_COMPOSITE,
    SG_SEED,
    SG_NUM_PARAMS
};

enum { SG_HOLD_EVERY = 1, SG_HOLD_FRAMES, SG_HOLD_LOCKED };
enum { SG_CMP_OVER = 1, SG_CMP_ONLY };

// Colour defaults. A colour left at its default follows the preset.
static const int kCameCol[3]  = { 46, 48, 54 };
static const int kWallCol[3]  = { 28, 24, 22 };
static const int kPaintCol[3] = { 33, 20, 13 };

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Stained Glass v%d.%d\rRebuilds the picture as a leaded "
               "stained-glass window: pieces cut to follow the image, sheet "
               "glass textures, lead came with solder, fired-on line work, a "
               "sun behind it and coloured light spilling into the room.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT
                         | PF_OutFlag_NON_PARAM_VARY;       // Glo=6
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;     // Glo2=2
    return PF_Err_NONE;
}

#define SG_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)
#define SG_TOPIC(NAME, ID)   AEFX_CLR_STRUCT(def); PF_ADD_TOPIC(NAME, ID)
#define SG_TOPIC_END(ID)     AEFX_CLR_STRUCT(def); PF_END_TOPIC(ID)
#define SG_POPUP(NAME, N, DFLT, STR, ID) \
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP(NAME, N, DFLT, STR, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const StainedGlassParams D;          // the slider defaults live in the header

    SG_POPUP("Preset", 9, SG_PRE_CATHEDRAL,
             "Cathedral|Copper Foil Lamp|Art Deco|Modern Abstract|Shards|"
             "Rose Window|Mosaic Tile|Candlelit Chapel|Sea Glass", SG_PRESET);
    SG_SLIDER("Preset Strength (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, SG_PRESET_STR);

    SG_TOPIC("Cut Pattern", SG_T_CUT);
    SG_POPUP("Pattern", 7, SG_PAT_AUTO,
             "Preset's|Organic Quarries|Long Shards|Diamond Quarry|Radial Fan|"
             "Brick|Square Tile", SG_PATTERN);
    SG_SLIDER("Piece Size", 12, 800, 30, 400, D.pieceSize, PF_Precision_INTEGER, SG_PIECE);
    SG_SLIDER("Detail Follows Image (%)", 0, 100, 0, 100, D.detail * 100, PF_Precision_INTEGER, SG_DETAIL);
    SG_SLIDER("Detail Levels", 0, 3, 0, 3, D.levels, PF_Precision_INTEGER, SG_LEVELS);
    SG_SLIDER("Edge Sensitivity (%)", 0, 100, 0, 100, D.sensitivity * 100, PF_Precision_INTEGER, SG_SENS);
    SG_SLIDER("Glazier Relax", 0, 8, 0, 8, D.relax, PF_Precision_INTEGER, SG_RELAX);
    SG_SLIDER("Hand-Cut Wobble (%)", 0, 100, 0, 100, D.wobble * 100, PF_Precision_INTEGER, SG_WOBBLE);
    SG_SLIDER("Grain Stretch", 1, 12, 1, 8, D.stretch, PF_Precision_TENTHS, SG_STRETCH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Grain Angle", 0, SG_GRAIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Pattern Centre", 50, 50, 0, SG_CENTRE);
    SG_SLIDER("Fan Spokes", 3, 64, 3, 32, D.spokes, PF_Precision_INTEGER, SG_SPOKES);
    SG_TOPIC_END(SG_T_CUT_END);

    SG_TOPIC("Layout Hold", SG_T_HOLD);
    SG_POPUP("Hold Layout", 3, SG_HOLD_FRAMES,
             "Every Frame|Hold For Frames|Locked To Layout Time", SG_HOLDMODE);
    SG_SLIDER("Hold Frames", 2, 15, 2, 15, 12, PF_Precision_INTEGER, SG_HOLDFRAMES);
    SG_SLIDER("Layout Time (s)", 0, 3600, 0, 30, 0, PF_Precision_HUNDREDTHS, SG_LAYTIME);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Re-Tessellate On Cut", 1, 0, SG_RECUT);
    SG_SLIDER("Cut Threshold (%)", 1, 100, 2, 50, 12, PF_Precision_INTEGER, SG_CUTTHR);
    SG_TOPIC_END(SG_T_HOLD_END);

    SG_TOPIC("Glass Colour", SG_T_COL);
    SG_POPUP("Piece Colour", 3, SG_COL_AVERAGE, "Average|Dominant|Centre Sample", SG_COLMODE);
    SG_POPUP("Palette", 8, SG_PAL_AUTO,
             "Preset's|From Image|Cathedral Jewels|Amber Lamp|Deco Gold And Teal|"
             "Primary Modern|Sea Pastel|Grisaille", SG_PALETTE);
    SG_SLIDER("Palette Pull (%)", 0, 100, 0, 100, D.palettePull * 100, PF_Precision_INTEGER, SG_PULL);
    SG_SLIDER("Saturation (%)", 0, 300, 0, 200, D.saturation * 100, PF_Precision_INTEGER, SG_SAT);
    SG_SLIDER("Jewel Depth (%)", 0, 100, 0, 100, D.jewel * 100, PF_Precision_INTEGER, SG_JEWEL);
    SG_SLIDER("Colour Limit", 0, 24, 0, 24, D.colourLimit, PF_Precision_INTEGER, SG_LIMIT);
    SG_SLIDER("Brightness (%)", 0, 300, 20, 200, D.brightness * 100, PF_Precision_INTEGER, SG_BRIGHT);
    SG_SLIDER("Image Through Glass (%)", 0, 100, 0, 100, D.imageThrough * 100, PF_Precision_INTEGER, SG_IMAGE);
    SG_TOPIC_END(SG_T_COL_END);

    SG_TOPIC("Glass Surface", SG_T_SURF);
    SG_POPUP("Material", 3, SG_MAT_AUTO, "Preset's|Backlit Glass|Opaque Tesserae", SG_MATERIAL);
    SG_POPUP("Glass Type", 7, SG_GLASS_AUTO,
             "Preset's|Antique Smooth|Streaky|Cathedral Hammered|Opalescent|"
             "Rippled|Mixed Sheets", SG_GLASSTYPE);
    SG_SLIDER("Texture (%)", 0, 100, 0, 100, D.texture * 100, PF_Precision_INTEGER, SG_TEXTURE);
    SG_SLIDER("Texture Scale (%)", 10, 500, 25, 300, D.texScale * 100, PF_Precision_INTEGER, SG_TEXSCALE);
    SG_SLIDER("Thickness Variation (%)", 0, 100, 0, 100, D.thickVar * 100, PF_Precision_INTEGER, SG_THICK);
    SG_SLIDER("Hue Variation (%)", 0, 100, 0, 100, D.hueVar * 100, PF_Precision_INTEGER, SG_HUEVAR);
    SG_SLIDER("Refraction", 0, 80, 0, 40, D.refraction, PF_Precision_TENTHS, SG_REFR);
    SG_SLIDER("Seed Bubbles (%)", 0, 100, 0, 100, D.bubbles * 100, PF_Precision_INTEGER, SG_BUBBLES);
    SG_SLIDER("Edge Grime (%)", 0, 100, 0, 100, D.grime * 100, PF_Precision_INTEGER, SG_GRIME);
    SG_SLIDER("Surface Sheen (%)", 0, 100, 0, 100, D.sheen * 100, PF_Precision_INTEGER, SG_SHEEN);
    SG_TOPIC_END(SG_T_SURF_END);

    SG_TOPIC("Painted Detail", SG_T_PAINT);
    SG_SLIDER("Painted Lines (%)", 0, 100, 0, 100, D.painted * 100, PF_Precision_INTEGER, SG_PAINTED);
    SG_SLIDER("Line Weight", 0.5, 12, 0.5, 8, D.lineWeight, PF_Precision_TENTHS, SG_LINEW);
    SG_SLIDER("Matting Shade (%)", 0, 100, 0, 100, D.matting * 100, PF_Precision_INTEGER, SG_MATTING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Paint Colour", kPaintCol[0], kPaintCol[1], kPaintCol[2], SG_PAINTCOL);
    SG_TOPIC_END(SG_T_PAINT_END);

    SG_TOPIC("Lead Came", SG_T_CAME);
    SG_SLIDER("Came Width", 0, 60, 0, 30, D.cameWidth, PF_Precision_TENTHS, SG_CAMEW);
    SG_SLIDER("Came Roundness (%)", 0, 100, 0, 100, D.cameRound * 100, PF_Precision_INTEGER, SG_ROUND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Came Colour", kCameCol[0], kCameCol[1], kCameCol[2], SG_CAMECOL);
    SG_SLIDER("Patina (%)", 0, 100, 0, 100, D.patina * 100, PF_Precision_INTEGER, SG_PATINA);
    SG_SLIDER("Bevel Highlight (%)", 0, 100, 0, 100, D.bevel * 100, PF_Precision_INTEGER, SG_BEVEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light Angle", -40, SG_LIGHTANG);
    SG_SLIDER("Solder Dots (%)", 0, 100, 0, 100, D.solder * 100, PF_Precision_INTEGER, SG_SOLDER);
    SG_SLIDER("Came Wobble (%)", 0, 100, 0, 100, D.cameWobble * 100, PF_Precision_INTEGER, SG_CAMEWOB);
    SG_SLIDER("Border Came", 0, 200, 0, 80, D.borderCame, PF_Precision_INTEGER, SG_BORDER);
    SG_TOPIC_END(SG_T_CAME_END);

    SG_TOPIC("Back Light", SG_T_LIGHT);
    SG_SLIDER("Back Light (%)", 0, 300, 0, 200, D.backLight * 100, PF_Precision_INTEGER, SG_BACK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Sun Position", 62, 30, 0, SG_SUNPOS);
    SG_SLIDER("Sun Glow (%)", 0, 200, 0, 150, D.sunGlow * 100, PF_Precision_INTEGER, SG_SUNGLOW);
    SG_SLIDER("Sun Size (%)", 0, 200, 0, 100, D.sunSize * 100, PF_Precision_INTEGER, SG_SUNSIZE);
    SG_SLIDER("Sun Height", 2, 85, 5, 80, D.sunHeight, PF_Precision_INTEGER, SG_SUNHEIGHT);
    SG_POPUP("Time Of Day", 8, SG_TOD_AUTO,
             "Preset's|Custom Warmth|Dawn|Noon|Golden Hour|Dusk|Moonlight|Candle", SG_TOD);
    SG_SLIDER("Warmth", -100, 100, -100, 100, D.warmth * 100, PF_Precision_INTEGER, SG_WARMTH);
    SG_SLIDER("Glow (%)", 0, 200, 0, 150, D.glow * 100, PF_Precision_INTEGER, SG_GLOW);
    SG_SLIDER("Glow Radius", 0, 400, 0, 200, D.glowRadius, PF_Precision_INTEGER, SG_GLOWR);
    SG_SLIDER("Glow Threshold (%)", 0, 98, 0, 98, D.glowThresh * 100, PF_Precision_INTEGER, SG_GLOWTHR);
    SG_SLIDER("Light Rays (%)", 0, 200, 0, 150, D.rays * 100, PF_Precision_INTEGER, SG_RAYS);
    SG_SLIDER("Ray Length (%)", 2, 100, 2, 100, D.rayLength * 100, PF_Precision_INTEGER, SG_RAYLEN);
    SG_SLIDER("Flicker (%)", 0, 100, 0, 100, D.flicker * 100, PF_Precision_INTEGER, SG_FLICKER);
    SG_SLIDER("Flicker Speed", 0.2, 30, 0.5, 20, D.flickerSpeed, PF_Precision_TENTHS, SG_FLICKSPD);
    SG_SLIDER("Room Light (%)", 0, 100, 0, 100, D.roomLight * 100, PF_Precision_INTEGER, SG_ROOMLIGHT);
    SG_TOPIC_END(SG_T_LIGHT_END);

    SG_TOPIC("Assemble And Shatter", SG_T_BUILD);
    SG_POPUP("Play Mode", 4, SG_PLAY_PROGRESS,
             "Progress|Auto Assemble|Auto Shatter|Auto Loop", SG_PLAY);
    SG_SLIDER("Progress (%)", 0, 100, 0, 100, 100, PF_Precision_TENTHS, SG_PROGRESS);
    SG_SLIDER("Auto Duration (s)", 0.1, 60, 0.2, 10, D.duration, PF_Precision_TENTHS, SG_DURATION);
    SG_POPUP("Motion", 4, SG_MOVE_FLYIN,
             "Fly In From Front|Fall Away|Burst Outward|Drift Back", SG_MOTION);
    SG_POPUP("Order", 5, SG_ORD_RANDOM,
             "Random|Left To Right|Top To Bottom|Centre Out|From The Sun", SG_ORDER);
    SG_SLIDER("Stagger (%)", 0, 100, 0, 100, D.stagger * 100, PF_Precision_INTEGER, SG_STAGGER);
    SG_SLIDER("Travel Depth", 0, 6000, 0, 3000, D.travel, PF_Precision_INTEGER, SG_TRAVEL);
    SG_SLIDER("Tumble (%)", 0, 200, 0, 150, D.tumble * 100, PF_Precision_INTEGER, SG_TUMBLE);
    SG_TOPIC_END(SG_T_BUILD_END);

    SG_TOPIC("Depth And Room", SG_T_ROOM);
    SG_POPUP("Window Shape", 4, SG_SHAPE_AUTO,
             "Preset's|Rectangle|Pointed Arch|Round", SG_SHAPE);
    SG_SLIDER("Window Scale (%)", 10, 100, 30, 100, 100, PF_Precision_INTEGER, SG_WSCALE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Room (Wall And Floor)", 1, 0, SG_ROOM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Wall Colour", kWallCol[0], kWallCol[1], kWallCol[2], SG_WALLCOL);
    SG_SLIDER("Floor Drop", 0, 2000, 0, 600, D.floorDrop, PF_Precision_INTEGER, SG_FLOORDROP);
    SG_SLIDER("Light Spill (%)", 0, 200, 0, 150, D.spill * 100, PF_Precision_INTEGER, SG_SPILL);
    SG_SLIDER("Spill Softness", 0, 300, 0, 150, D.spillSoft, PF_Precision_INTEGER, SG_SPILLSOFT);
    SG_SLIDER("Came Depth", 0, 80, 0, 40, D.cameDepth, PF_Precision_INTEGER, SG_CAMEDEPTH);
    SG_SLIDER("Dust Motes", 0, 600, 0, 300, D.motes, PF_Precision_INTEGER, SG_MOTES);
    SG_SLIDER("Mote Size", 0, 30, 0, 12, D.moteSize, PF_Precision_TENTHS, SG_MOTESIZE);
    SG_SLIDER("Mote Drift (%)", 0, 300, 0, 200, D.moteDrift * 100, PF_Precision_INTEGER, SG_MOTEDRIFT);
    SG_SLIDER("Depth Fade (%)", 0, 100, 0, 100, D.depthFade * 100, PF_Precision_INTEGER, SG_DEPTHFADE);
    SG_TOPIC_END(SG_T_ROOM_END);

    SG_TOPIC("3D Space", SG_T_SPACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, SG_USECAM);
    SG_SLIDER("Focal Length (no camera)", 200, 4000, 300, 2000, 1200, PF_Precision_INTEGER, SG_FOCAL);
    SG_TOPIC_END(SG_T_SPACE_END);

    SG_POPUP("Composite", 2, SG_CMP_OVER, "Over Input|Glass Only", SG_COMPOSITE);
    SG_SLIDER("Seed", 0, 1000, 0, 100, 7, PF_Precision_INTEGER, SG_SEED);

    out_data->num_params = SG_NUM_PARAMS;
    return PF_Err_NONE;
}

/* ---- earlier-frame access ------------------------------------------- */

struct FrameLease {
    PF_ParamDef def;
    bool held = false;
};
static void releaseFrame(PF_InData* in_data, FrameLease& L) {
    if (L.held) { PF_CHECKIN_PARAM(in_data, &L.def); L.held = false; }
}
// Check the input out at another time. Returns false when there is no frame
// there; the lease is still released by releaseFrame either way.
static bool leaseFrame(PF_InData* in_data, A_long t, FrameLease& L, int w, int h) {
    releaseFrame(in_data, L);
    AEFX_CLR_STRUCT(L.def);
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    if (PF_CHECKOUT_PARAM(in_data, SG_INPUT, t, step, in_data->time_scale, &L.def) != PF_Err_NONE)
        return false;
    L.held = true;
    return L.def.u.ld.data != nullptr && L.def.u.ld.width == w && L.def.u.ld.height == h;
}

static inline A_long floorDiv(A_long a, A_long b) {
    A_long q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

static inline bool sameColour(const PF_Pixel& c, const int d[3]) {
    return c.red == d[0] && c.green == d[1] && c.blue == d[2];
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[SG_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    const int w = std::min(src.w, dst.w), h = std::min(src.h, dst.h);
    const bool only = params[SG_COMPOSITE]->u.pd.value == SG_CMP_ONLY;

    Plane R, G, B, A;
    FrameLease layLease;
    bool rendered = false;

    if (src.base && w >= 4 && h >= 4) {
        Img cur = src; cur.w = w; cur.h = h;
        const float ds = dsx(in_data);
        auto pct = [&](int id) { return (float)params[id]->u.fs_d.value / 100.0f; };
        auto val = [&](int id) { return (float)params[id]->u.fs_d.value; };

        StainedGlassParams U;
        U.preset = params[SG_PRESET]->u.pd.value;
        U.presetStrength = pct(SG_PRESET_STR);

        U.pattern = params[SG_PATTERN]->u.pd.value;
        U.pieceSize = val(SG_PIECE);
        U.detail = pct(SG_DETAIL);
        U.levels = val(SG_LEVELS);
        U.sensitivity = pct(SG_SENS);
        U.relax = val(SG_RELAX);
        U.wobble = pct(SG_WOBBLE);
        U.stretch = val(SG_STRETCH);
        U.grainAngle = (float)FIX_2_FLOAT(params[SG_GRAIN]->u.ad.value);
        {
            const float cx = (float)FIX_2_FLOAT(params[SG_CENTRE]->u.td.x_value);
            const float cy = (float)FIX_2_FLOAT(params[SG_CENTRE]->u.td.y_value);
            U.centreX = cx / (float)w; U.centreY = cy / (float)h;
            U.centreIsDefault = std::fabs(cx - 0.5f * (float)w) < 0.75f
                             && std::fabs(cy - 0.5f * (float)h) < 0.75f;
        }
        U.spokes = val(SG_SPOKES);

        U.colourMode = params[SG_COLMODE]->u.pd.value;
        U.palette = params[SG_PALETTE]->u.pd.value;
        U.palettePull = pct(SG_PULL);
        U.saturation = pct(SG_SAT);
        U.jewel = pct(SG_JEWEL);
        U.colourLimit = val(SG_LIMIT);
        U.brightness = pct(SG_BRIGHT);
        U.imageThrough = pct(SG_IMAGE);

        U.material = params[SG_MATERIAL]->u.pd.value;
        U.glassType = params[SG_GLASSTYPE]->u.pd.value;
        U.texture = pct(SG_TEXTURE);
        U.texScale = pct(SG_TEXSCALE);
        U.thickVar = pct(SG_THICK);
        U.hueVar = pct(SG_HUEVAR);
        U.refraction = val(SG_REFR);
        U.bubbles = pct(SG_BUBBLES);
        U.grime = pct(SG_GRIME);
        U.sheen = pct(SG_SHEEN);

        U.painted = pct(SG_PAINTED);
        U.lineWeight = val(SG_LINEW);
        U.matting = pct(SG_MATTING);
        {
            const PF_Pixel c = params[SG_PAINTCOL]->u.cd.value;
            U.paintR = c.red / 255.0f; U.paintG = c.green / 255.0f; U.paintB = c.blue / 255.0f;
        }

        U.cameWidth = val(SG_CAMEW);
        U.cameRound = pct(SG_ROUND);
        {
            const PF_Pixel c = params[SG_CAMECOL]->u.cd.value;
            U.cameIsDefault = sameColour(c, kCameCol);
            U.cameR = c.red / 255.0f; U.cameG = c.green / 255.0f; U.cameB = c.blue / 255.0f;
        }
        U.patina = pct(SG_PATINA);
        U.bevel = pct(SG_BEVEL);
        U.lightAngle = (float)FIX_2_FLOAT(params[SG_LIGHTANG]->u.ad.value);
        U.solder = pct(SG_SOLDER);
        U.cameWobble = pct(SG_CAMEWOB);
        U.borderCame = val(SG_BORDER);

        U.backLight = pct(SG_BACK);
        U.sunX = (float)FIX_2_FLOAT(params[SG_SUNPOS]->u.td.x_value);
        U.sunY = (float)FIX_2_FLOAT(params[SG_SUNPOS]->u.td.y_value);
        U.sunGlow = pct(SG_SUNGLOW);
        U.sunSize = pct(SG_SUNSIZE);
        U.sunHeight = val(SG_SUNHEIGHT);
        U.timeOfDay = params[SG_TOD]->u.pd.value;
        U.warmth = pct(SG_WARMTH);
        U.glow = pct(SG_GLOW);
        U.glowRadius = val(SG_GLOWR);
        U.glowThresh = pct(SG_GLOWTHR);
        U.rays = pct(SG_RAYS);
        U.rayLength = pct(SG_RAYLEN);
        U.flicker = pct(SG_FLICKER);
        U.flickerSpeed = val(SG_FLICKSPD);
        U.roomLight = pct(SG_ROOMLIGHT);

        U.playMode = params[SG_PLAY]->u.pd.value;
        U.progress = pct(SG_PROGRESS);
        U.duration = val(SG_DURATION);
        U.motion = params[SG_MOTION]->u.pd.value;
        U.order = params[SG_ORDER]->u.pd.value;
        U.stagger = pct(SG_STAGGER);
        U.travel = val(SG_TRAVEL);
        U.tumble = pct(SG_TUMBLE);

        U.shape = params[SG_SHAPE]->u.pd.value;
        U.windowScale = pct(SG_WSCALE);
        U.room = params[SG_ROOM]->u.bd.value != 0;
        {
            const PF_Pixel c = params[SG_WALLCOL]->u.cd.value;
            U.wallR = c.red / 255.0f; U.wallG = c.green / 255.0f; U.wallB = c.blue / 255.0f;
        }
        U.floorDrop = val(SG_FLOORDROP);
        U.spill = pct(SG_SPILL);
        U.spillSoft = val(SG_SPILLSOFT);
        U.cameDepth = val(SG_CAMEDEPTH);
        U.motes = val(SG_MOTES);
        U.moteSize = val(SG_MOTESIZE);
        U.moteDrift = pct(SG_MOTEDRIFT);
        U.depthFade = pct(SG_DEPTHFADE);

        U.seed = (uint32_t)(int)params[SG_SEED]->u.fs_d.value + 1u;
        U.time = in_data->time_scale
               ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
        U.cam = readCamAE(in_data, (float)w, (float)h, val(SG_FOCAL),
                          params[SG_USECAM]->u.bd.value != 0);

        const StainedGlassParams P = sgResolve(U, ds);

        /* ---- which frame is the cut pattern designed from? ---- */
        const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
        const A_long now = in_data->current_time;
        const A_long f = floorDiv(now, step);
        A_long anchor = now;
        const int holdMode = params[SG_HOLDMODE]->u.pd.value;
        if (holdMode == SG_HOLD_LOCKED && in_data->time_scale) {
            const double t = params[SG_LAYTIME]->u.fs_d.value * (double)in_data->time_scale;
            anchor = (A_long)std::floor(t / (double)step + 0.5) * step;
        } else if (holdMode == SG_HOLD_FRAMES) {
            const A_long hold = std::max<A_long>(2, (A_long)(val(SG_HOLDFRAMES) + 0.5f));
            const A_long q = floorDiv(f, hold) * hold;
            anchor = q * step;
            if (params[SG_RECUT]->u.bd.value != 0 && q < f) {
                // One checkout settles the common case: if this frame still looks
                // like the held one, nothing was cut. Only when it does not is
                // the hold walked back frame by frame for the exact cut.
                const float thr = pct(SG_CUTTHR);
                std::vector<float> tc(SG_TN), tq(SG_TN), ta(SG_TN), tb(SG_TN);
                sgThumb(cur, tc.data());
                FrameLease L;
                if (leaseFrame(in_data, q * step, L, src.w, src.h)) {
                    Img iq; iq.init(&L.def.u.ld);
                    sgThumb(iq, tq.data());
                    if (sgThumbDiff(tc.data(), tq.data()) >= thr * 0.6f) {
                        ta = tc;
                        for (A_long g = f; g > q; --g) {
                            if (!leaseFrame(in_data, (g - 1) * step, L, src.w, src.h)) break;
                            Img ip; ip.init(&L.def.u.ld);
                            sgThumb(ip, tb.data());
                            if (sgThumbDiff(ta.data(), tb.data()) >= thr) { anchor = g * step; break; }
                            ta.swap(tb);
                        }
                    }
                }
                releaseFrame(in_data, L);
            }
        }
        Img lay = cur;
        if (anchor != now && leaseFrame(in_data, anchor, layLease, src.w, src.h)) {
            lay.init(&layLease.def.u.ld);
            lay.w = w; lay.h = h;
        }

        renderStainedGlass(P, cur, lay, w, h, R, G, B, A);
        rendered = true;
    }
    releaseFrame(in_data, layLease);

    // Every output pixel is written on every path.
    for (int y = 0; y < dst.h; ++y) {
        PF_Pixel* dp = dst.row(y);
        const bool rowIn = rendered && y < h;
        const PF_Pixel* sp = (src.base && y < src.h) ? src.row(y) : nullptr;
        const float* r = rowIn ? R.row(y) : nullptr;
        const float* g = rowIn ? G.row(y) : nullptr;
        const float* b = rowIn ? B.row(y) : nullptr;
        const float* a = rowIn ? A.row(y) : nullptr;
        for (int x = 0; x < dst.w; ++x) {
            const bool in = sp && x < src.w;
            if (!rowIn || x >= w) {
                if (in && !only) dp[x] = sp[x];
                else { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; }
                continue;
            }
            const float av = saturate(a[x]);
            if (only) {
                dp[x].alpha = to8(av);
                dp[x].red   = to8(av > 0.001f ? r[x] / av : 0.0f);
                dp[x].green = to8(av > 0.001f ? g[x] / av : 0.0f);
                dp[x].blue  = to8(av > 0.001f ? b[x] / av : 0.0f);
            } else {
                const float ia = 1.0f - av;
                const float sa = in ? sp[x].alpha / 255.0f : 0.0f;
                dp[x].alpha = to8(av + sa * ia);
                dp[x].red   = to8(r[x] + (in ? sp[x].red   / 255.0f : 0.0f) * ia);
                dp[x].green = to8(g[x] + (in ? sp[x].green / 255.0f : 0.0f) * ia);
                dp[x].blue  = to8(b[x] + (in ? sp[x].blue  / 255.0f : 0.0f) * ia);
            }
        }
    }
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
