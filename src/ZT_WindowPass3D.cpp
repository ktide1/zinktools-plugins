/*
 * ZT Window Pass 3D — a travelling wall whose openings are depth portals.
 *
 * A long slab with real thickness slides along its own axis in comp 3D. It
 * carries a row of rounded openings, and behind each one sits footage — the
 * input layer or one of four Window Layers — set BACK from the wall, so the
 * picture slides against the window frame as the slab passes or the camera
 * orbits. The cut edge of the wall (the reveal) is modelled and lit, the wall
 * throws a window-shaped shadow onto the footage, and the surface is a
 * procedural concrete / painted metal with seams, fasteners, grime and wear.
 *
 * Styles: Slab, Train Car (doors that slide open, roof, undercarriage),
 * Film Strip (true sprocket holes), Billboard Wall (frame, legs, bracing).
 * Depth layers: a far skyline, the slab, and near posts that wipe the lens.
 *
 * Not ZT Panel Bars (flat bars, footage in the gaps, no depth), not ZT Facade
 * Run 3D (a static textured frontage), not ZT Wall Plane (an opaque wall).
 *
 * Renderer in ZTFX_WindowPass3D.h (preview-harness rule): every pixel fires
 * the comp camera's ray at the slab box and, through an opening, on to the
 * interior plane — the parallax is that second intersection, not an offset.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_WindowPass3D.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    WP_INPUT = 0,
    WP_T_TRAVEL,
    WP_PLAYMODE,
    WP_PROGRESS,
    WP_SPEED,
    WP_TRAVELDIST,
    WP_STARTOFF,
    WP_SHUTTER,
    WP_T_TRAVEL_END,
    WP_T_SLAB,
    WP_STYLE,
    WP_POSITION,
    WP_DEPTH,
    WP_LENGTH,
    WP_HEIGHT,
    WP_THICK,
    WP_HEADING,
    WP_ENDLESS,
    WP_T_SLAB_END,
    WP_T_WIN,
    WP_COUNT,
    WP_PITCH,
    WP_WINW,
    WP_WINH,
    WP_VPLACE,
    WP_CORNER,
    WP_ALT,
    WP_T_WIN_END,
    WP_T_FOOT,
    WP_INTMODE,
    WP_INTDEPTH,
    WP_FOOTSCALE,
    WP_ASSIGN,
    WP_LAYER1,
    WP_LAYER2,
    WP_LAYER3,
    WP_LAYER4,
    WP_PAN,
    WP_INTCOL,
    WP_FOOTSHADOW,
    WP_T_FOOT_END,
    WP_T_REVEAL,
    WP_REVEALCOL,
    WP_REVEALAO,
    WP_FRAMEW,
    WP_FRAMECOL,
    WP_MULLIONS,
    WP_MULLIONW,
    WP_T_REVEAL_END,
    WP_T_GLASS,
    WP_GLASS,
    WP_GLASSTINT,
    WP_REFLECT,
    WP_T_GLASS_END,
    WP_T_SURF,
    WP_MATERIAL,
    WP_SURFCOL,
    WP_TEXTURE,
    WP_SEAMSP,
    WP_SEAMDEPTH,
    WP_FASTENERS,
    WP_GRIME,
    WP_GRIMECOL,
    WP_WEAR,
    WP_CAPRAIL,
    WP_T_SURF_END,
    WP_T_STYLE,
    WP_DOOREVERY,
    WP_DOORSOPEN,
    WP_DETAIL,
    WP_T_STYLE_END,
    WP_T_LIGHT,
    WP_LIGHTANG,
    WP_LIGHTELEV,
    WP_LIGHTINT,
    WP_AMBIENT,
    WP_PASSSHADE,
    WP_GROUNDSH,
    WP_GROUNDDROP,
    WP_T_LIGHT_END,
    WP_T_LAYERS,
    WP_SKYOP,
    WP_SKYDIST,
    WP_SKYH,
    WP_SKYCOL,
    WP_POSTOP,
    WP_POSTDIST,
    WP_POSTSP,
    WP_POSTW,
    WP_POSTCOL,
    WP_BRACES,
    WP_DRIFT,
    WP_T_LAYERS_END,
    WP_T_ATMOS,
    WP_FOG,
    WP_FOGCOL,
    WP_DOF,
    WP_FOCUS,
    WP_T_ATMOS_END,
    WP_T_SPACE,
    WP_USECAM,
    WP_FOCAL,
    WP_T_SPACE_END,
    WP_COMPOSITE,
    WP_SEED,
    WP_NUM_PARAMS
};

enum { WP_CMP_OVER = 1, WP_CMP_ONLY };

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Window Pass 3D v%d.%d\rA travelling wall with real thickness "
               "whose rounded openings look into footage set back behind it. "
               "Slab, Train Car, Film Strip and Billboard styles; lit reveals, "
               "glass, grime, far skyline and near posts.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;       // Glo=4
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;     // Glo2=2
    return PF_Err_NONE;
}

#define WP_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    // ---------------------------------------------------------------- Travel
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Travel", WP_T_TRAVEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 3, 1, "Auto (Speed)|Progress %|Loop", WP_PLAYMODE);
    WP_SLIDER("Progress (%)", 0, 100, 0, 100, 50, PF_Precision_TENTHS, WP_PROGRESS);
    WP_SLIDER("Speed (px/sec)", -8000, 8000, -2000, 2000, 420, PF_Precision_INTEGER, WP_SPEED);
    WP_SLIDER("Travel Distance", 100, 40000, 500, 12000, 6000, PF_Precision_INTEGER, WP_TRAVELDIST);
    WP_SLIDER("Start Offset", -40000, 40000, -4000, 4000, -900, PF_Precision_INTEGER, WP_STARTOFF);
    WP_SLIDER("Motion Blur (shutter %)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, WP_SHUTTER);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_TRAVEL_END);

    // ------------------------------------------------------------------ Slab
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Slab", WP_T_SLAB);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 4, 1, "Slab|Train Car|Film Strip|Billboard Wall", WP_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Position", 50, 50, 0, WP_POSITION);
    WP_SLIDER("Depth", -1500, 8000, -600, 3000, 0, PF_Precision_INTEGER, WP_DEPTH);
    WP_SLIDER("Slab Length", 100, 40000, 400, 9000, 4600, PF_Precision_INTEGER, WP_LENGTH);
    WP_SLIDER("Slab Height", 40, 4000, 100, 1600, 760, PF_Precision_INTEGER, WP_HEIGHT);
    WP_SLIDER("Wall Thickness", 1, 600, 2, 200, 36, PF_Precision_INTEGER, WP_THICK);
    WP_SLIDER("Heading", -85, 85, -75, 75, 0, PF_Precision_TENTHS, WP_HEADING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Endless", 0, 0, WP_ENDLESS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_SLAB_END);

    // --------------------------------------------------------------- Windows
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Windows", WP_T_WIN);
    WP_SLIDER("Window Count", 1, 64, 1, 24, 6, PF_Precision_INTEGER, WP_COUNT);
    WP_SLIDER("Spacing", 20, 4000, 80, 1600, 720, PF_Precision_INTEGER, WP_PITCH);
    WP_SLIDER("Window Width", 4, 3000, 20, 1200, 370, PF_Precision_INTEGER, WP_WINW);
    WP_SLIDER("Window Height", 4, 3000, 20, 1200, 205, PF_Precision_INTEGER, WP_WINH);
    WP_SLIDER("Vertical Placement (%)", 0, 100, 0, 100, 44, PF_Precision_INTEGER, WP_VPLACE);
    WP_SLIDER("Corner Radius (%)", 0, 100, 0, 100, 16, PF_Precision_INTEGER, WP_CORNER);
    WP_SLIDER("Alternate Size (%)", 0, 80, 0, 80, 0, PF_Precision_INTEGER, WP_ALT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_WIN_END);

    // --------------------------------------------------------------- Footage
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Footage Behind", WP_T_FOOT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Interior", 3, 1, "Card per Window|Room Box|One Long Plate", WP_INTMODE);
    WP_SLIDER("Interior Depth", 0, 4000, 0, 1200, 160, PF_Precision_INTEGER, WP_INTDEPTH);
    WP_SLIDER("Footage Scale (%)", 20, 600, 60, 300, 180, PF_Precision_INTEGER, WP_FOOTSCALE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Window Sources", 4, 1,
                 "Cycle Input + Layers|Cycle Layers Only|Input Only|Shuffle", WP_ASSIGN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Window Layer 1", PF_LayerDefault_NONE, WP_LAYER1);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Window Layer 2", PF_LayerDefault_NONE, WP_LAYER2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Window Layer 3", PF_LayerDefault_NONE, WP_LAYER3);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Window Layer 4", PF_LayerDefault_NONE, WP_LAYER4);
    WP_SLIDER("Per-Window Reframe (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, WP_PAN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Interior Colour", 22, 24, 30, WP_INTCOL);
    WP_SLIDER("Wall Shadow on Footage (%)", 0, 100, 0, 100, 45, PF_Precision_INTEGER, WP_FOOTSHADOW);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_FOOT_END);

    // --------------------------------------------------------- Reveal & Trim
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Reveal & Trim", WP_T_REVEAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Reveal Colour", 168, 168, 163, WP_REVEALCOL);
    WP_SLIDER("Reveal Occlusion (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, WP_REVEALAO);
    WP_SLIDER("Frame Trim Width", 0, 120, 0, 60, 0, PF_Precision_INTEGER, WP_FRAMEW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Trim Colour", 58, 60, 66, WP_FRAMECOL);
    WP_SLIDER("Mullions", 0, 8, 0, 6, 0, PF_Precision_INTEGER, WP_MULLIONS);
    WP_SLIDER("Mullion Width", 1, 80, 2, 40, 10, PF_Precision_INTEGER, WP_MULLIONW);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_REVEAL_END);

    // ----------------------------------------------------------------- Glass
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Glass", WP_T_GLASS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Glass", 0, 0, WP_GLASS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Glass Tint", 196, 222, 232, WP_GLASSTINT);
    WP_SLIDER("Reflection Sweep (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, WP_REFLECT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_GLASS_END);

    // --------------------------------------------------------------- Surface
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Surface", WP_T_SURF);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Material", 3, 1, "Concrete|Painted Metal|Plain Colour", WP_MATERIAL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Surface Colour", 204, 204, 200, WP_SURFCOL);
    WP_SLIDER("Texture (%)", 0, 200, 0, 150, 70, PF_Precision_INTEGER, WP_TEXTURE);
    WP_SLIDER("Panel Seam Spacing", 0, 4000, 0, 1200, 250, PF_Precision_INTEGER, WP_SEAMSP);
    WP_SLIDER("Seam Depth (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, WP_SEAMDEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Fasteners", 3, 1, "None|Rivets|Bolt Holes", WP_FASTENERS);
    WP_SLIDER("Grime Streaks (%)", 0, 200, 0, 150, 50, PF_Precision_INTEGER, WP_GRIME);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Grime Colour", 112, 102, 90, WP_GRIMECOL);
    WP_SLIDER("Edge Wear (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, WP_WEAR);
    WP_SLIDER("Cap Rail Height", 0, 400, 0, 160, 46, PF_Precision_INTEGER, WP_CAPRAIL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_SURF_END);

    // --------------------------------------------------------- Style Details
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Style Details", WP_T_STYLE);
    WP_SLIDER("Door Every N Windows", 0, 12, 0, 8, 3, PF_Precision_INTEGER, WP_DOOREVERY);
    WP_SLIDER("Doors Open (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, WP_DOORSOPEN);
    WP_SLIDER("Detail Size (%)", 30, 300, 50, 200, 100, PF_Precision_INTEGER, WP_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_STYLE_END);

    // ----------------------------------------------------------------- Light
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Light & Shadow", WP_T_LIGHT);
    WP_SLIDER("Light Angle", -360, 360, 0, 360, 115, PF_Precision_INTEGER, WP_LIGHTANG);
    WP_SLIDER("Light Elevation", 3, 90, 5, 90, 48, PF_Precision_INTEGER, WP_LIGHTELEV);
    WP_SLIDER("Light Intensity (%)", 0, 200, 0, 150, 100, PF_Precision_INTEGER, WP_LIGHTINT);
    WP_SLIDER("Ambient (%)", 0, 100, 0, 100, 42, PF_Precision_INTEGER, WP_AMBIENT);
    WP_SLIDER("Passing Shade (%)", 0, 100, 0, 100, 30, PF_Precision_INTEGER, WP_PASSSHADE);
    WP_SLIDER("Ground Shadow (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, WP_GROUNDSH);
    WP_SLIDER("Ground Drop", 0, 2000, 0, 600, 120, PF_Precision_INTEGER, WP_GROUNDDROP);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_LIGHT_END);

    // ---------------------------------------------------------- Depth Layers
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Depth Layers", WP_T_LAYERS);
    WP_SLIDER("Skyline Opacity (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, WP_SKYOP);
    WP_SLIDER("Skyline Distance", 200, 20000, 500, 9000, 3800, PF_Precision_INTEGER, WP_SKYDIST);
    WP_SLIDER("Skyline Height", 20, 3000, 60, 1400, 520, PF_Precision_INTEGER, WP_SKYH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Skyline Colour", 74, 86, 108, WP_SKYCOL);
    WP_SLIDER("Near Posts Opacity (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, WP_POSTOP);
    WP_SLIDER("Post Distance (in front)", 0, 4000, 100, 1600, 900, PF_Precision_INTEGER, WP_POSTDIST);
    WP_SLIDER("Post Spacing", 40, 6000, 100, 2000, 620, PF_Precision_INTEGER, WP_POSTSP);
    WP_SLIDER("Post Width", 2, 600, 4, 200, 34, PF_Precision_INTEGER, WP_POSTW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Post Colour", 84, 58, 46, WP_POSTCOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Cross Braces", 1, 0, WP_BRACES);
    WP_SLIDER("Layer Drift (%)", -400, 400, 0, 300, 100, PF_Precision_INTEGER, WP_DRIFT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_LAYERS_END);

    // ------------------------------------------------------------ Atmosphere
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Atmosphere & Focus", WP_T_ATMOS);
    WP_SLIDER("Depth Fog (%)", 0, 100, 0, 100, 25, PF_Precision_INTEGER, WP_FOG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Fog Colour", 190, 206, 222, WP_FOGCOL);
    WP_SLIDER("Depth of Field (%)", 0, 200, 0, 150, 35, PF_Precision_INTEGER, WP_DOF);
    WP_SLIDER("Focus Depth", -1500, 20000, -600, 6000, 0, PF_Precision_INTEGER, WP_FOCUS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_ATMOS_END);

    // -------------------------------------------------------------- 3D Space
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("3D Space", WP_T_SPACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, WP_USECAM);
    WP_SLIDER("Focal Length (no camera)", 200, 4000, 300, 2000, 1200, PF_Precision_INTEGER, WP_FOCAL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(WP_T_SPACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, 1, "Over Input|Window Pass Only", WP_COMPOSITE);
    WP_SLIDER("Seed", 0, 1000, 0, 100, 8, PF_Precision_INTEGER, WP_SEED);

    out_data->num_params = WP_NUM_PARAMS;
    return PF_Err_NONE;
}

static WpCol readCol(PF_ParamDef* params[], int id) {
    const PF_Pixel p = params[id]->u.cd.value;
    WpCol c;
    c.r = p.red / 255.0f; c.g = p.green / 255.0f; c.b = p.blue / 255.0f;
    return c;
}
static float readF(PF_ParamDef* params[], int id) {
    return (float)params[id]->u.fs_d.value;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    // A layer param other than the input is often NULL at render unless it is
    // checked out. These fill the params in place and check them back in on
    // every exit path.
    ZT_ENSURE_LAYER(in_data, params, WP_LAYER1);
    ZT_ENSURE_LAYER(in_data, params, WP_LAYER2);
    ZT_ENSURE_LAYER(in_data, params, WP_LAYER3);
    ZT_ENSURE_LAYER(in_data, params, WP_LAYER4);

    Img src, dst;
    src.init(&params[WP_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    const float ds = dsx(in_data);
    const int orgX = (int)in_data->output_origin_x;
    const int orgY = (int)in_data->output_origin_y;

    WindowPassParams P;
    P.ds = ds;
    P.time = (float)in_data->current_time / (float)std::max<A_long>(1, (A_long)in_data->time_scale);
    P.frameDur = in_data->time_step > 0
               ? (float)in_data->time_step / (float)std::max<A_long>(1, (A_long)in_data->time_scale)
               : 1.0f / 24.0f;
    P.seed = (uint32_t)(int)readF(params, WP_SEED) + 1u;

    P.playMode = params[WP_PLAYMODE]->u.pd.value;
    P.progress = readF(params, WP_PROGRESS) / 100.0f;
    P.speed = readF(params, WP_SPEED);
    P.travelDist = readF(params, WP_TRAVELDIST);
    P.startOffset = readF(params, WP_STARTOFF);
    P.shutter = readF(params, WP_SHUTTER) / 100.0f;

    P.style = params[WP_STYLE]->u.pd.value;
    P.cx = (float)FIX_2_FLOAT(params[WP_POSITION]->u.td.x_value) + (float)orgX;
    P.cy = (float)FIX_2_FLOAT(params[WP_POSITION]->u.td.y_value) + (float)orgY;
    P.depth = readF(params, WP_DEPTH);
    P.length = readF(params, WP_LENGTH);
    P.height = readF(params, WP_HEIGHT);
    P.thickness = readF(params, WP_THICK);
    P.heading = readF(params, WP_HEADING);
    P.endless = params[WP_ENDLESS]->u.bd.value != 0;

    P.count = (int)(readF(params, WP_COUNT) + 0.5f);
    P.pitch = readF(params, WP_PITCH);
    P.winW = readF(params, WP_WINW);
    P.winH = readF(params, WP_WINH);
    P.vPlace = readF(params, WP_VPLACE) / 100.0f;
    P.corner = readF(params, WP_CORNER) / 100.0f;
    P.alternate = readF(params, WP_ALT) / 100.0f;

    P.interiorMode = params[WP_INTMODE]->u.pd.value;
    P.interiorDepth = readF(params, WP_INTDEPTH);
    P.footageScale = readF(params, WP_FOOTSCALE) / 100.0f;
    P.assign = params[WP_ASSIGN]->u.pd.value;
    P.pan = readF(params, WP_PAN) / 100.0f;
    P.interiorCol = readCol(params, WP_INTCOL);
    P.footageShadow = readF(params, WP_FOOTSHADOW) / 100.0f;

    Img layers[4];
    static const int kLayerIds[4] = { WP_LAYER1, WP_LAYER2, WP_LAYER3, WP_LAYER4 };
    if (src.base && src.w > 1 && src.h > 1) P.src[0] = &src;
    for (int i = 0; i < 4; ++i) {
        PF_LayerDef* ld = &params[kLayerIds[i]]->u.ld;
        if (ld->data && ld->width > 1 && ld->height > 1) {
            layers[i].init(ld);
            P.src[i + 1] = &layers[i];
        }
    }

    P.revealCol = readCol(params, WP_REVEALCOL);
    P.revealAO = readF(params, WP_REVEALAO) / 100.0f;
    P.frameW = readF(params, WP_FRAMEW);
    P.frameCol = readCol(params, WP_FRAMECOL);
    P.mullions = (int)(readF(params, WP_MULLIONS) + 0.5f);
    P.mullionW = readF(params, WP_MULLIONW);

    P.glass = params[WP_GLASS]->u.bd.value != 0;
    P.glassTint = readCol(params, WP_GLASSTINT);
    P.reflection = readF(params, WP_REFLECT) / 100.0f;

    P.material = params[WP_MATERIAL]->u.pd.value;
    P.surfaceCol = readCol(params, WP_SURFCOL);
    P.texture = readF(params, WP_TEXTURE) / 100.0f;
    P.seamSpacing = readF(params, WP_SEAMSP);
    P.seamDepth = readF(params, WP_SEAMDEPTH) / 100.0f;
    P.fasteners = params[WP_FASTENERS]->u.pd.value;
    P.grime = readF(params, WP_GRIME) / 100.0f;
    P.grimeCol = readCol(params, WP_GRIMECOL);
    P.edgeWear = readF(params, WP_WEAR) / 100.0f;
    P.capRail = readF(params, WP_CAPRAIL);

    P.doorEvery = (int)(readF(params, WP_DOOREVERY) + 0.5f);
    P.doorsOpen = readF(params, WP_DOORSOPEN) / 100.0f;
    P.detail = readF(params, WP_DETAIL) / 100.0f;

    P.lightAngle = readF(params, WP_LIGHTANG);
    P.lightElev = readF(params, WP_LIGHTELEV);
    P.lightInt = readF(params, WP_LIGHTINT) / 100.0f;
    P.ambient = readF(params, WP_AMBIENT) / 100.0f;
    P.passingShade = readF(params, WP_PASSSHADE) / 100.0f;
    P.groundShadow = readF(params, WP_GROUNDSH) / 100.0f;
    P.groundDrop = readF(params, WP_GROUNDDROP);

    P.skyOpacity = readF(params, WP_SKYOP) / 100.0f;
    P.skyDist = readF(params, WP_SKYDIST);
    P.skyHeight = readF(params, WP_SKYH);
    P.skyCol = readCol(params, WP_SKYCOL);
    P.postOpacity = readF(params, WP_POSTOP) / 100.0f;
    P.postDist = readF(params, WP_POSTDIST);
    P.postSpacing = readF(params, WP_POSTSP);
    P.postWidth = readF(params, WP_POSTW);
    P.postCol = readCol(params, WP_POSTCOL);
    P.braces = params[WP_BRACES]->u.bd.value != 0;
    P.layerDrift = readF(params, WP_DRIFT) / 100.0f;

    P.fog = readF(params, WP_FOG) / 100.0f;
    P.fogCol = readCol(params, WP_FOGCOL);
    P.dof = readF(params, WP_DOF) / 100.0f;
    P.focus = readF(params, WP_FOCUS);

    P.cam = readCamAE(in_data, (float)w, (float)h, readF(params, WP_FOCAL),
                      params[WP_USECAM]->u.bd.value != 0);

    Plane aR, aG, aB, aA;
    aR.init(w, h); aG.init(w, h); aB.init(w, h); aA.init(w, h);
    renderWindowPass(P, w, h, aR, aG, aB, aA);

    // writes every output pixel on both paths (guide gotcha 13)
    g3Composite(src, dst, w, h, aR, aG, aB, aA, orgX, orgY,
                params[WP_COMPOSITE]->u.pd.value == WP_CMP_ONLY);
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
