/*
 * ZT Screen Swarm 3D — a swarm of solid handheld devices with live screens.
 *
 * From the device-swarm section of an anime-in-3D edit: hundreds of old phones,
 * handheld TVs and walkie-talkies tumble through black space under a warm key
 * and a violet rim, one hero device at a time swings up to the lens with the
 * footage playing on its screen, and at the end the swarm arranges itself into
 * a formation across the frame.
 *
 * The layer the effect is on is what the screens show. Up to three more layers
 * can be plugged in, and every source can also be shown a little in the past
 * (Time Stagger), so neighbouring screens are not all on the same frame.
 *
 * Progress runs the show: heroes take turns between the start and Auto Assemble
 * From, then the formation gathers. Screen Fills Frame pushes the current
 * hero's screen up until it IS the frame, pixel for pixel, which is the cut
 * point into (or out of) the full-frame footage.
 *
 * All geometry and shading is in ZTFX_ScreenSwarm3D.h; the offline preview
 * (tests/screenswarm3d_preview.cpp) calls the same renderScreenSwarm().
 */

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_ScreenSwarm3D.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

enum {
    SW_INPUT = 0,

    SW_T_SHOW,
    SW_PLAYMODE,
    SW_PROGRESS,
    SW_DURATION,
    SW_MOTIONSPEED,
    SW_T_SHOW_END,

    SW_T_SWARM,
    SW_BEHAVIOUR,
    SW_CENTRE,
    SW_VOLW,
    SW_VOLH,
    SW_FLOW,
    SW_VORTEXTILT,
    SW_BURSTORIGIN,
    SW_BURSTLEN,
    SW_TUMBLE,
    SW_FACECAM,
    SW_T_SWARM_END,

    SW_T_LAYERS,
    SW_NFAR,
    SW_NMID,
    SW_NNEAR,
    SW_FARDEPTH,
    SW_MIDDEPTH,
    SW_NEARDEPTH,
    SW_THICK,
    SW_T_LAYERS_END,

    SW_T_DEVICES,
    SW_DEVSIZE,
    SW_SIZEVAR,
    SW_MIX_CANDY,
    SW_MIX_FLIP,
    SW_MIX_TV,
    SW_MIX_RADIO,
    SW_ANTENNAS,
    SW_DETAIL,
    SW_COL_A,
    SW_COL_B,
    SW_COL_C,
    SW_T_DEVICES_END,

    SW_T_SCREENS,
    SW_LAYER2,
    SW_LAYER3,
    SW_LAYER4,
    SW_SCREENSON,
    SW_BRIGHT,
    SW_CROPVAR,
    SW_STAGGER,
    SW_GLASS,
    SW_GLOW,
    SW_BLOOM,
    SW_T_SCREENS_END,

    SW_T_HERO,
    SW_HEROCOUNT,
    SW_HEROPOS,
    SW_HEROSIZE,
    SW_HEROTRAVEL,
    SW_HEROOVER,
    SW_HEROSWING,
    SW_HEROSPIN,
    SW_HEROTILT,
    SW_HEROALT,
    SW_HEROSTYLE,
    SW_HEROSOURCE,
    SW_HEROFILL,
    SW_T_HERO_END,

    SW_T_ASSEMBLE,
    SW_ASSEMBLE,
    SW_AUTOFROM,
    SW_FORMATION,
    SW_FORMCOUNT,
    SW_FORMCENTRE,
    SW_FORMWIDTH,
    SW_FORMROWS,
    SW_ARCBEND,
    SW_LOOSE,
    SW_DISMISS,
    SW_T_ASSEMBLE_END,

    SW_T_LIGHT,
    SW_KEYANGLE,
    SW_KEYCOL,
    SW_KEYINT,
    SW_RIMCOL,
    SW_RIMINT,
    SW_AMBIENT,
    SW_SPEC,
    SW_T_LIGHT_END,

    SW_T_LENS,
    SW_FOG,
    SW_FOGCOL,
    SW_DOF,
    SW_FOCUS,
    SW_BLUR,
    SW_FOLLOWHERO,
    SW_T_LENS_END,

    SW_T_SPACE,
    SW_USECAM,
    SW_FOCAL,
    SW_T_SPACE_END,

    SW_COMPOSITE,
    SW_SEED,
    SW_NUM_PARAMS
};

enum { SW_CMP_OVER = 1, SW_CMP_ONLY };

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Screen Swarm 3D v%d.%d\rA swarm of solid phones, handheld TVs "
               "and radios in comp 3D with this layer playing on their screens. "
               "Heroes swing up to the lens in turn, a screen can fill the frame, "
               "and the swarm assembles into a row, grid, arc or ring.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // WIDE_TIME_INPUT: Time Stagger checks the screen sources out at earlier
    // times. Nothing is drawn outside the layer, so no I_EXPAND_BUFFER.
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY
                         | PF_OutFlag_WIDE_TIME_INPUT;      // Glo=6
    out_data->out_flags2 = (PF_OutFlag2_I_USE_3D_CAMERA) | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;     // Glo2=2
    return PF_Err_NONE;
}

#define SW_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    // ------------------------------------------------------------------ Show
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Show", SW_T_SHOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Play Mode", 3, 1, "Auto (Duration)|Progress %|Loop", SW_PLAYMODE);
    SW_SLIDER("Progress (%)", 0, 100, 0, 100, 0, PF_Precision_TENTHS, SW_PROGRESS);
    SW_SLIDER("Duration (s)", 0.1, 600, 1, 30, 10, PF_Precision_TENTHS, SW_DURATION);
    SW_SLIDER("Motion Speed (%)", 0, 1000, 0, 300, 100, PF_Precision_INTEGER, SW_MOTIONSPEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_SHOW_END);

    // ----------------------------------------------------------------- Swarm
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Swarm", SW_T_SWARM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Behaviour", 4, 1, "Drift|Vortex|Burst|Stream Past Lens", SW_BEHAVIOUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Swarm Centre", 50, 50, 0, SW_CENTRE);
    SW_SLIDER("Volume Width (%)", 10, 600, 40, 300, 130, PF_Precision_INTEGER, SW_VOLW);
    SW_SLIDER("Volume Height (%)", 10, 600, 40, 300, 130, PF_Precision_INTEGER, SW_VOLH);
    SW_SLIDER("Flow Speed", 0, 2000, 0, 400, 60, PF_Precision_INTEGER, SW_FLOW);
    SW_SLIDER("Vortex Tilt", -90, 90, -90, 90, 20, PF_Precision_INTEGER, SW_VORTEXTILT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Burst Origin", 50, 50, 0, SW_BURSTORIGIN);
    SW_SLIDER("Burst Length (%)", 1, 100, 2, 60, 18, PF_Precision_INTEGER, SW_BURSTLEN);
    SW_SLIDER("Tumble (deg/s)", 0, 720, 0, 360, 70, PF_Precision_INTEGER, SW_TUMBLE);
    SW_SLIDER("Face Camera (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, SW_FACECAM);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_SWARM_END);

    // ---------------------------------------------------------- Depth Layers
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Depth Layers", SW_T_LAYERS);
    SW_SLIDER("Far Devices", 0, 800, 0, 500, 240, PF_Precision_INTEGER, SW_NFAR);
    SW_SLIDER("Mid Devices", 0, 400, 0, 250, 100, PF_Precision_INTEGER, SW_NMID);
    SW_SLIDER("Near Devices", 0, 100, 0, 60, 14, PF_Precision_INTEGER, SW_NNEAR);
    SW_SLIDER("Far Depth (%)", -70, 400, 0, 250, 85, PF_Precision_INTEGER, SW_FARDEPTH);
    SW_SLIDER("Mid Depth (%)", -70, 400, -50, 150, 10, PF_Precision_INTEGER, SW_MIDDEPTH);
    SW_SLIDER("Near Depth (%)", -75, 400, -75, 50, -42, PF_Precision_INTEGER, SW_NEARDEPTH);
    SW_SLIDER("Layer Thickness (%)", 0, 200, 0, 120, 45, PF_Precision_INTEGER, SW_THICK);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_LAYERS_END);

    // --------------------------------------------------------------- Devices
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Devices", SW_T_DEVICES);
    SW_SLIDER("Device Size", 8, 1200, 30, 400, 110, PF_Precision_INTEGER, SW_DEVSIZE);
    SW_SLIDER("Size Variation (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, SW_SIZEVAR);
    SW_SLIDER("Candybar Phones", 0, 100, 0, 100, 40, PF_Precision_INTEGER, SW_MIX_CANDY);
    SW_SLIDER("Flip Phones", 0, 100, 0, 100, 20, PF_Precision_INTEGER, SW_MIX_FLIP);
    SW_SLIDER("Handheld TVs", 0, 100, 0, 100, 20, PF_Precision_INTEGER, SW_MIX_TV);
    SW_SLIDER("Radios", 0, 100, 0, 100, 20, PF_Precision_INTEGER, SW_MIX_RADIO);
    SW_SLIDER("Antennas (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, SW_ANTENNAS);
    SW_SLIDER("Surface Detail (%)", 0, 200, 0, 150, 100, PF_Precision_INTEGER, SW_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Body Colour A", 51, 51, 61, SW_COL_A);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Body Colour B", 204, 199, 219, SW_COL_B);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Body Colour C", 158, 36, 46, SW_COL_C);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_DEVICES_END);

    // --------------------------------------------------------------- Screens
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Screens", SW_T_SCREENS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Screen Layer 2", PF_LayerDefault_NONE, SW_LAYER2);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Screen Layer 3", PF_LayerDefault_NONE, SW_LAYER3);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Screen Layer 4", PF_LayerDefault_NONE, SW_LAYER4);
    SW_SLIDER("Screens On (%)", 0, 100, 0, 100, 90, PF_Precision_INTEGER, SW_SCREENSON);
    SW_SLIDER("Screen Brightness (%)", 0, 400, 0, 250, 120, PF_Precision_INTEGER, SW_BRIGHT);
    SW_SLIDER("Crop Variation (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, SW_CROPVAR);
    SW_SLIDER("Time Stagger (s)", 0, 10, 0, 3, 0.5, PF_Precision_HUNDREDTHS, SW_STAGGER);
    SW_SLIDER("Glass Reflection (%)", 0, 200, 0, 150, 50, PF_Precision_INTEGER, SW_GLASS);
    SW_SLIDER("Screen Glow (%)", 0, 300, 0, 200, 60, PF_Precision_INTEGER, SW_GLOW);
    SW_SLIDER("Bloom (%)", 0, 300, 0, 150, 35, PF_Precision_INTEGER, SW_BLOOM);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_SCREENS_END);

    // ------------------------------------------------------------------ Hero
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Hero Device", SW_T_HERO);
    SW_SLIDER("Hero Turns", 0, 8, 0, 8, 3, PF_Precision_INTEGER, SW_HEROCOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Hero Position", 64, 58, 0, SW_HEROPOS);
    SW_SLIDER("Hero Size (%)", 5, 300, 10, 150, 95, PF_Precision_INTEGER, SW_HEROSIZE);
    SW_SLIDER("Travel Time (%)", 5, 50, 5, 50, 30, PF_Precision_INTEGER, SW_HEROTRAVEL);
    SW_SLIDER("Overshoot (%)", 0, 40, 0, 40, 12, PF_Precision_INTEGER, SW_HEROOVER);
    SW_SLIDER("Swing Arc (%)", -100, 100, -60, 60, 25, PF_Precision_INTEGER, SW_HEROSWING);
    SW_SLIDER("Spin On Approach", -1440, 1440, -720, 720, 270, PF_Precision_INTEGER, SW_HEROSPIN);
    SW_SLIDER("Parked Tilt", -180, 180, -90, 90, -24, PF_Precision_INTEGER, SW_HEROTILT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Alternate Sides", 1, 0, SW_HEROALT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hero Device Style", 6, 6,
                 "By Seed|Candybar Phone|Flip Phone|Handheld TV|Radio|Cycle", SW_HEROSTYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hero Screen", 5, 5,
                 "This Layer|Screen Layer 2|Screen Layer 3|Screen Layer 4|Cycle", SW_HEROSOURCE);
    SW_SLIDER("Screen Fills Frame (%)", 0, 100, 0, 100, 0, PF_Precision_TENTHS, SW_HEROFILL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_HERO_END);

    // -------------------------------------------------------------- Assemble
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Assemble", SW_T_ASSEMBLE);
    SW_SLIDER("Assemble (%)", 0, 100, 0, 100, 0, PF_Precision_TENTHS, SW_ASSEMBLE);
    SW_SLIDER("Auto Assemble From (%)", 0, 100, 0, 100, 80, PF_Precision_INTEGER, SW_AUTOFROM);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Formation", 4, 4, "Row|Grid|Arc|Ring", SW_FORMATION);
    SW_SLIDER("Formation Devices", 1, 200, 1, 80, 22, PF_Precision_INTEGER, SW_FORMCOUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Formation Centre", 50, 50, 0, SW_FORMCENTRE);
    SW_SLIDER("Formation Width (%)", 5, 300, 10, 150, 86, PF_Precision_INTEGER, SW_FORMWIDTH);
    SW_SLIDER("Grid Rows", 1, 12, 1, 8, 3, PF_Precision_INTEGER, SW_FORMROWS);
    SW_SLIDER("Arc Bend", 2, 340, 10, 300, 120, PF_Precision_INTEGER, SW_ARCBEND);
    SW_SLIDER("Looseness (%)", 0, 100, 0, 100, 55, PF_Precision_INTEGER, SW_LOOSE);
    SW_SLIDER("Dismiss Others (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, SW_DISMISS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_ASSEMBLE_END);

    // -------------------------------------------------------------- Lighting
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Lighting", SW_T_LIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Key Light Angle", -60, SW_KEYANGLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Key Light", 255, 143, 92, SW_KEYCOL);
    SW_SLIDER("Key Intensity (%)", 0, 500, 0, 300, 160, PF_Precision_INTEGER, SW_KEYINT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Rim Light", 133, 92, 255, SW_RIMCOL);
    SW_SLIDER("Rim Intensity (%)", 0, 500, 0, 300, 240, PF_Precision_INTEGER, SW_RIMINT);
    SW_SLIDER("Ambient (%)", 0, 100, 0, 60, 10, PF_Precision_INTEGER, SW_AMBIENT);
    SW_SLIDER("Specular (%)", 0, 300, 0, 200, 90, PF_Precision_INTEGER, SW_SPEC);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_LIGHT_END);

    // ------------------------------------------------------------------ Lens
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Lens", SW_T_LENS);
    SW_SLIDER("Depth Fog (%)", 0, 100, 0, 100, 30, PF_Precision_INTEGER, SW_FOG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Fog Colour", 5, 3, 13, SW_FOGCOL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Depth of Field", 1, 0, SW_DOF);
    SW_SLIDER("Focus Depth (%)", -90, 400, -80, 200, 0, PF_Precision_INTEGER, SW_FOCUS);
    SW_SLIDER("Blur Amount", 0, 60, 0, 30, 3, PF_Precision_TENTHS, SW_BLUR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Focus Follows Hero", 1, 0, SW_FOLLOWHERO);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_LENS_END);

    // -------------------------------------------------------------- 3D Space
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("3D Space", SW_T_SPACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, SW_USECAM);
    SW_SLIDER("Focal Length (no camera)", 200, 4000, 300, 2000, 1200, PF_Precision_INTEGER, SW_FOCAL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SW_T_SPACE_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 2, 1, "Over Input|Swarm Only", SW_COMPOSITE);
    SW_SLIDER("Seed", 0, 1000, 0, 100, 7, PF_Precision_INTEGER, SW_SEED);

    out_data->num_params = SW_NUM_PARAMS;
    return PF_Err_NONE;
}

static float readF(PF_ParamDef* params[], int id) {
    return (float)params[id]->u.fs_d.value;
}
static void readCol(PF_ParamDef* params[], int id, float c[3]) {
    const PF_Pixel p = params[id]->u.cd.value;
    c[0] = p.red / 255.0f; c[1] = p.green / 255.0f; c[2] = p.blue / 255.0f;
}
static void readPoint(PF_ParamDef* params[], int id, int orgX, int orgY, float& x, float& y) {
    x = (float)FIX_2_FLOAT(params[id]->u.td.x_value) + (float)orgX;
    y = (float)FIX_2_FLOAT(params[id]->u.td.y_value) + (float)orgY;
}

/*
 * The two "earlier" copies of one screen source. Each is checked out at its
 * time, reduced to a half-size pyramid the texture OWNS, and checked straight
 * back in, so at most one extra frame is ever held. A failed or empty checkout
 * leaves the slot invalid and the engine falls back to the current frame.
 */
static void buildPastSlots(PF_InData* in_data, int paramId, float staggerSec, SwTex* slots) {
    if (staggerSec <= 0.0f) return;
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    for (int k = 1; k <= 2; ++k) {
        const A_long back = (A_long)((double)k * (double)staggerSec * (double)in_data->time_scale + 0.5);
        if (back <= 0) continue;
        PF_ParamDef past;
        AEFX_CLR_STRUCT(past);
        if (PF_CHECKOUT_PARAM(in_data, paramId, in_data->current_time - back, step,
                              in_data->time_scale, &past) != PF_Err_NONE) continue;
        if (past.u.ld.data && past.u.ld.width > 1 && past.u.ld.height > 1) {
            Img pi;
            pi.init(&past.u.ld);
            swBuildTex(slots[k], pi, 1);
        }
        PF_CHECKIN_PARAM(in_data, &past);
    }
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    // A layer param other than the input is often NULL at render unless it is
    // checked out. These fill the params in place and check them back in on
    // every exit path.
    ZT_ENSURE_LAYER(in_data, params, SW_LAYER2);
    ZT_ENSURE_LAYER(in_data, params, SW_LAYER3);
    ZT_ENSURE_LAYER(in_data, params, SW_LAYER4);

    Img src, dst;
    src.init(&params[SW_INPUT]->u.ld);
    dst.init(output);
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return PF_Err_NONE;

    const float ds = dsx(in_data);
    const int orgX = (int)in_data->output_origin_x;
    const int orgY = (int)in_data->output_origin_y;
    const float seconds = (float)in_data->current_time
                        / (float)std::max<A_long>(1, (A_long)in_data->time_scale);

    ScreenSwarmParams P;
    P.ds = ds;
    P.progress = swResolveProgress(params[SW_PLAYMODE]->u.pd.value,
                                   readF(params, SW_PROGRESS) / 100.0f,
                                   seconds, readF(params, SW_DURATION));
    P.time = seconds * readF(params, SW_MOTIONSPEED) / 100.0f;

    P.behaviour = params[SW_BEHAVIOUR]->u.pd.value;
    readPoint(params, SW_CENTRE, orgX, orgY, P.cx, P.cy);
    P.volW = readF(params, SW_VOLW) / 100.0f;
    P.volH = readF(params, SW_VOLH) / 100.0f;
    P.flow = readF(params, SW_FLOW) * ds;
    P.vortexTilt = readF(params, SW_VORTEXTILT);
    readPoint(params, SW_BURSTORIGIN, orgX, orgY, P.burstX, P.burstY);
    P.burstLen = readF(params, SW_BURSTLEN) / 100.0f;
    P.tumble = readF(params, SW_TUMBLE);
    P.faceCam = readF(params, SW_FACECAM) / 100.0f;

    P.nFar = (int)(readF(params, SW_NFAR) + 0.5f);
    P.nMid = (int)(readF(params, SW_NMID) + 0.5f);
    P.nNear = (int)(readF(params, SW_NNEAR) + 0.5f);
    P.farDepth = readF(params, SW_FARDEPTH) / 100.0f;
    P.midDepth = readF(params, SW_MIDDEPTH) / 100.0f;
    P.nearDepth = readF(params, SW_NEARDEPTH) / 100.0f;
    P.thick = readF(params, SW_THICK) / 100.0f;

    P.devSize = readF(params, SW_DEVSIZE) * ds;
    P.sizeVar = readF(params, SW_SIZEVAR) / 100.0f;
    P.mix[SW_CANDYBAR] = readF(params, SW_MIX_CANDY) / 100.0f;
    P.mix[SW_FLIP] = readF(params, SW_MIX_FLIP) / 100.0f;
    P.mix[SW_TV] = readF(params, SW_MIX_TV) / 100.0f;
    P.mix[SW_RADIO] = readF(params, SW_MIX_RADIO) / 100.0f;
    P.antennas = readF(params, SW_ANTENNAS) / 100.0f;
    P.detail = readF(params, SW_DETAIL) / 100.0f;
    readCol(params, SW_COL_A, P.colA);
    readCol(params, SW_COL_B, P.colB);
    readCol(params, SW_COL_C, P.colC);

    P.screensOn = readF(params, SW_SCREENSON) / 100.0f;
    P.bright = readF(params, SW_BRIGHT) / 100.0f;
    P.cropVar = readF(params, SW_CROPVAR) / 100.0f;
    P.glass = readF(params, SW_GLASS) / 100.0f;
    P.glow = readF(params, SW_GLOW) / 100.0f;
    P.bloom = readF(params, SW_BLOOM) / 100.0f;

    P.heroCount = (int)(readF(params, SW_HEROCOUNT) + 0.5f);
    readPoint(params, SW_HEROPOS, orgX, orgY, P.heroX, P.heroY);
    P.heroSize = readF(params, SW_HEROSIZE) / 100.0f;
    P.heroTravel = readF(params, SW_HEROTRAVEL) / 100.0f;
    P.heroOvershoot = readF(params, SW_HEROOVER) / 100.0f;
    P.heroSwing = readF(params, SW_HEROSWING) / 100.0f;
    P.heroSpin = readF(params, SW_HEROSPIN);
    P.heroTilt = readF(params, SW_HEROTILT);
    P.heroAlternate = params[SW_HEROALT]->u.bd.value != 0;
    P.heroStyle = params[SW_HEROSTYLE]->u.pd.value - 1;      // 0 by seed, 1..4 fixed, 5 cycle
    P.heroSource = params[SW_HEROSOURCE]->u.pd.value - 1;    // 0..3 fixed, 4 cycle
    P.heroFill = readF(params, SW_HEROFILL) / 100.0f;

    P.assemble = readF(params, SW_ASSEMBLE) / 100.0f;
    P.autoFrom = readF(params, SW_AUTOFROM) / 100.0f;        // 100% switches it off
    P.formation = params[SW_FORMATION]->u.pd.value;
    P.formCount = (int)(readF(params, SW_FORMCOUNT) + 0.5f);
    readPoint(params, SW_FORMCENTRE, orgX, orgY, P.formX, P.formY);
    P.formWidth = readF(params, SW_FORMWIDTH) / 100.0f;
    P.formRows = (int)(readF(params, SW_FORMROWS) + 0.5f);
    P.arcBend = readF(params, SW_ARCBEND);
    P.loose = readF(params, SW_LOOSE) / 100.0f;
    P.dismiss = readF(params, SW_DISMISS) / 100.0f;

    P.keyAngle = (float)FIX_2_FLOAT(params[SW_KEYANGLE]->u.ad.value) * kPI / 180.0f;
    readCol(params, SW_KEYCOL, P.keyCol);
    P.keyInt = readF(params, SW_KEYINT) / 100.0f;
    readCol(params, SW_RIMCOL, P.rimCol);
    P.rimInt = readF(params, SW_RIMINT) / 100.0f;
    P.ambient = readF(params, SW_AMBIENT) / 100.0f;
    P.spec = readF(params, SW_SPEC) / 100.0f;

    P.fog = readF(params, SW_FOG) / 100.0f;
    readCol(params, SW_FOGCOL, P.fogCol);
    P.dof = params[SW_DOF]->u.bd.value != 0;
    P.focus = readF(params, SW_FOCUS) / 100.0f;
    P.blur = readF(params, SW_BLUR) * ds;
    P.followHero = params[SW_FOLLOWHERO]->u.bd.value != 0;

    P.seed = (uint32_t)(int)readF(params, SW_SEED);

    P.cam = readCamAE(in_data, (float)w, (float)h, readF(params, SW_FOCAL),
                      params[SW_USECAM]->u.bd.value != 0);

    /* --- screen sources: [source][0] now, [source][1..2] earlier --- */
    static const int kSrcIds[4] = { SW_INPUT, SW_LAYER2, SW_LAYER3, SW_LAYER4 };
    const float stagger = readF(params, SW_STAGGER);
    std::vector<SwTex> tex(12);
    Img layers[4];
    for (int s = 0; s < 4; ++s) {
        PF_LayerDef* ld = &params[kSrcIds[s]]->u.ld;
        if (!ld->data || ld->width <= 1 || ld->height <= 1) continue;
        layers[s].init(ld);
        swBuildTex(tex[(size_t)s * 3], layers[s], 0);
        buildPastSlots(in_data, kSrcIds[s], stagger, &tex[(size_t)s * 3]);
        for (int k = 0; k < 3; ++k)
            if (tex[(size_t)s * 3 + k].valid()) P.tex[s][k] = &tex[(size_t)s * 3 + k];
    }

    Plane aR, aG, aB, aA;
    aR.init(w, h); aG.init(w, h); aB.init(w, h); aA.init(w, h);
    renderScreenSwarm(P, w, h, aR, aG, aB, aA);

    g3Composite(src, dst, w, h, aR, aG, aB, aA, orgX, orgY,
                params[SW_COMPOSITE]->u.pd.value == SW_CMP_ONLY);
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
