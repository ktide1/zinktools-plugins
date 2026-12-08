/*
 * ZT Dove Flight 3D - white doves built from real feathers, flying in comp 3D.
 *
 * One dove or a flock. Each bird is a rig (body, head, folding wings with
 * primaries / secondaries / coverts, a fanning tail, feet) projected through
 * the comp camera, so a wingbeat reads right from any angle. Flight modes:
 * Wander, Glide Across, Spiral Ascend, Orbit, Scatter Burst, Fly In & Land,
 * Fly Past Camera, Hover In Place, Manual Path (keyframe a point; the rest
 * follow in formation). Looks: Manga Ink (outlined feathers, barb strokes,
 * screentone), Cel, Soft Feather, Silhouette, Holy Glow. Everything is closed
 * form in time, so scrubbing is exact.
 *
 * All drawing lives in ZTFX_DoveFlight.h (shared with the offline harness).
 */

#include "ZTFX_DoveFlight.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztfx::dove;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 1

// Param indices: APPEND ONLY after the first release.
enum {
    DV_INPUT = 0,
    DV_MODE, DV_COUNT, DV_SEED,
    DV_T_PLACE, DV_CENTER, DV_CENTER_Z, DV_AREA_W, DV_AREA_H, DV_AREA_D, DV_T_PLACE_END,
    DV_T_PATH, DV_SPEED, DV_DIRECTION, DV_RADIUS, DV_CLIMB, DV_CLOCKWISE,
    DV_TARGET, DV_TARGET_Z, DV_START, DV_DURATION, DV_STAGGER, DV_SPREAD,
    DV_FORMATION, DV_MAN_HEADING, DV_T_PATH_END,
    DV_T_BIRD, DV_SIZE, DV_SIZE_VAR, DV_POSE, DV_FLAP_RATE, DV_FLAP_VAR, DV_FLAP_AMP,
    DV_GLIDE, DV_BANK, DV_TAIL_FAN, DV_FEET, DV_T_BIRD_END,
    DV_T_LOOK, DV_STYLE, DV_BODY_COL, DV_INK_COL, DV_SHADOW_COL, DV_INK, DV_DETAIL,
    DV_TONE, DV_TONE_SIZE, DV_T_LOOK_END,
    DV_T_LIGHT, DV_LIGHT, DV_LIGHT_Z, DV_BACKLIGHT, DV_GLOW, DV_T_LIGHT_END,
    DV_T_LENS, DV_USE_CAMERA, DV_LENS, DV_APERTURE, DV_FOCUS, DV_MAXBLUR, DV_T_LENS_END,
    DV_OPACITY, DV_OUTPUT,
    DV_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Dove Flight 3D v%d.%d\rWhite doves built from real feathers, "
               "flying through your comp camera. Nine flight modes, five looks.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // NON_PARAM_VARY: the camera and time drive the picture
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;                     // Glo = 4
    out_data->out_flags2 = PF_OutFlag2_I_USE_3D_CAMERA
                         | PF_OutFlag2_SUPPORTS_THREADED_RENDERING;       // Glo2 = 134217730
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Flight Mode", M_NUM_MODES, M_WANDER,
                 "Wander|Glide Across|Spiral Ascend|Orbit|Scatter Burst|Fly In & Land|"
                 "Fly Past Camera|Hover In Place|Manual Path", DV_MODE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Doves", 1, 300, 1, 40, 7, PF_Precision_INTEGER, 0, 0, DV_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Random Seed", 0, 9999, 0, 500, 11, PF_Precision_INTEGER, 0, 0, DV_SEED);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Placement", 0, DV_T_PLACE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Flock Centre", 50, 45, 0, DV_CENTER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Centre Depth", -8000, 8000, -2000, 3000, 0, PF_Precision_INTEGER, 0, 0, DV_CENTER_Z);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Area Width", 0, 10000, 0, 4000, 1400, PF_Precision_INTEGER, 0, 0, DV_AREA_W);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Area Height", 0, 10000, 0, 3000, 600, PF_Precision_INTEGER, 0, 0, DV_AREA_H);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Area Depth", 0, 10000, 0, 4000, 1200, PF_Precision_INTEGER, 0, 0, DV_AREA_D);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(DV_T_PLACE_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Flight Path", 0, DV_T_PATH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Flight Speed", 0, 3000, 0, 800, 260, PF_Precision_INTEGER, 0, 0, DV_SPEED);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Glide Direction", 20, DV_DIRECTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spiral / Orbit Radius", 10, 6000, 50, 1500, 420, PF_Precision_INTEGER, 0, 0, DV_RADIUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spiral Climb (px/sec)", -2000, 2000, -400, 600, 120, PF_Precision_INTEGER, 0, 0, DV_CLIMB);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Circle Clockwise", 0, 0, DV_CLOCKWISE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Perch / Manual Point", 50, 80, 0, DV_TARGET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Perch / Manual Depth", -8000, 8000, -2000, 3000, 0, PF_Precision_INTEGER, 0, 0, DV_TARGET_Z);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Burst / Landing Start (s)", -60, 600, 0, 20, 0.5, PF_Precision_HUNDREDTHS, 0, 0, DV_START);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Landing Approach (s)", 0.3, 30, 0.3, 8, 2.5, PF_Precision_HUNDREDTHS, 0, 0, DV_DURATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Timing Stagger (s)", 0, 10, 0, 3, 0.6, PF_Precision_HUNDREDTHS, 0, 0, DV_STAGGER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spread", 0, 200, 0, 200, 100, PF_Precision_INTEGER, 0, 0, DV_SPREAD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Manual Formation", 3, F_CLUSTER, "Cluster|V Formation|Line", DV_FORMATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Manual Heading (when still)", 0, DV_MAN_HEADING);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(DV_T_PATH_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Bird", 0, DV_T_BIRD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wingspan", 4, 4000, 20, 1200, 220, PF_Precision_INTEGER, 0, 0, DV_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Size Variation (%)", 0, 90, 0, 90, 25, PF_Precision_INTEGER, 0, 0, DV_SIZE_VAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Wing Pose", 6, P_AUTO, "Auto|Always Flap|Glide|Soar (Wings Up)|Hover|Perched (Folded)", DV_POSE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wingbeats / Second", 0.2, 20, 0.5, 12, 5.5, PF_Precision_TENTHS, 0, 0, DV_FLAP_RATE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Wingbeat Variation (%)", 0, 100, 0, 100, 20, PF_Precision_INTEGER, 0, 0, DV_FLAP_VAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stroke Size (%)", 10, 150, 10, 150, 100, PF_Precision_INTEGER, 0, 0, DV_FLAP_AMP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Glide Time (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, 0, 0, DV_GLIDE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Bank Into Turns (%)", 0, 200, 0, 200, 100, PF_Precision_INTEGER, 0, 0, DV_BANK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Tail Fan (%)", 0, 100, 0, 100, 35, PF_Precision_INTEGER, 0, 0, DV_TAIL_FAN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Feet Down When Hovering", 1, 0, DV_FEET);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(DV_T_BIRD_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Look", 0, DV_T_LOOK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", S_NUM_STYLES, S_MANGA, "Manga Ink|Cel 2-Tone|Soft Feather|Silhouette|Holy Glow", DV_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Feather Colour", 250, 250, 247, DV_BODY_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Line Colour", 15, 15, 20, DV_INK_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Shadow Colour", 158, 168, 199, DV_SHADOW_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Line Weight (px)", 0, 12, 0, 5, 1.6, PF_Precision_TENTHS, 0, 0, DV_INK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Feather Detail (%)", 0, 200, 0, 200, 100, PF_Precision_INTEGER, 0, 0, DV_DETAIL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Screentone (%)", 0, 200, 0, 200, 100, PF_Precision_INTEGER, 0, 0, DV_TONE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Tone Dot Size (px)", 1.5, 20, 2, 12, 4, PF_Precision_TENTHS, 0, 0, DV_TONE_SIZE);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(DV_T_LOOK_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Light", 0, DV_T_LIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Light Position", 40, 25, 0, DV_LIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Light Depth", -8000, 8000, -2000, 4000, 900, PF_Precision_INTEGER, 0, 0, DV_LIGHT_Z);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Backlight Glow (%)", 0, 200, 0, 200, 60, PF_Precision_INTEGER, 0, 0, DV_BACKLIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Bloom (%)", 0, 300, 0, 200, 0, PF_Precision_INTEGER, 0, 0, DV_GLOW);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(DV_T_LIGHT_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Camera & Lens", 0, DV_T_LENS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Use Comp Camera", 1, 0, DV_USE_CAMERA);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Lens Length (no camera)", 200, 8000, 400, 4000, 1600, PF_Precision_INTEGER, 0, 0, DV_LENS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Depth of Field (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, 0, 0, DV_APERTURE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Focus Distance", 1, 30000, 100, 6000, 1600, PF_Precision_INTEGER, 0, 0, DV_FOCUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Max Blur", 0, 200, 0, 80, 20, PF_Precision_INTEGER, 0, 0, DV_MAXBLUR);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(DV_T_LENS_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Opacity (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, 0, 0, DV_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Output", 4, O_OVER, "Over Layer|Doves Only|Ink Lines Only|Matte", DV_OUTPUT);

    out_data->num_params = DV_NUM_PARAMS;
    return PF_Err_NONE;
}

static inline float F(PF_ParamDef* p) { return (float)p->u.fs_d.value; }
static inline PF_Pixel C(PF_ParamDef* p) { return p->u.cd.value; }

// the manual point at another time (for its velocity)
static bool pointAt(PF_InData* in_data, A_long t, float& x, float& y) {
    PF_ParamDef pd; AEFX_CLR_STRUCT(pd);
    if (!in_data->inter.checkout_param) return false;
    if (PF_CHECKOUT_PARAM(in_data, DV_TARGET, t, in_data->time_step, in_data->time_scale, &pd) != PF_Err_NONE)
        return false;
    bool ok = pd.param_type == PF_Param_POINT;
    if (ok) { x = (float)FIX_2_FLOAT(pd.u.td.x_value); y = (float)FIX_2_FLOAT(pd.u.td.y_value); }
    PF_CHECKIN_PARAM(in_data, &pd);
    return ok;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[DV_INPUT]->u.ld);
    dst.init(output);
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0) return PF_Err_NONE;
    const float ds = dsx(in_data), dsY = dsy(in_data);

    Params P;
    P.mode = params[DV_MODE]->u.pd.value;
    P.count = (int)F(params[DV_COUNT]);
    P.seed = (uint32_t)(int)F(params[DV_SEED]);
    P.center = V3((float)FIX_2_FLOAT(params[DV_CENTER]->u.td.x_value),
                  (float)FIX_2_FLOAT(params[DV_CENTER]->u.td.y_value),
                  F(params[DV_CENTER_Z]) * ds);
    P.areaW = F(params[DV_AREA_W]) * ds;
    P.areaH = F(params[DV_AREA_H]) * dsY;
    P.areaD = F(params[DV_AREA_D]) * ds;
    P.speed = F(params[DV_SPEED]) * ds;
    P.direction = (float)FIX_2_FLOAT(params[DV_DIRECTION]->u.ad.value);
    P.radius = F(params[DV_RADIUS]) * ds;
    P.climb = F(params[DV_CLIMB]) * dsY;
    P.clockwise = params[DV_CLOCKWISE]->u.bd.value != 0;
    P.target = V3((float)FIX_2_FLOAT(params[DV_TARGET]->u.td.x_value),
                  (float)FIX_2_FLOAT(params[DV_TARGET]->u.td.y_value),
                  F(params[DV_TARGET_Z]) * ds);
    P.startTime = F(params[DV_START]);
    P.duration = F(params[DV_DURATION]);
    P.stagger = F(params[DV_STAGGER]);
    P.spread = F(params[DV_SPREAD]) / 100.0f;
    P.formation = params[DV_FORMATION]->u.pd.value;
    P.manHeading = (float)FIX_2_FLOAT(params[DV_MAN_HEADING]->u.ad.value);

    P.size = F(params[DV_SIZE]) * ds;
    P.sizeVar = F(params[DV_SIZE_VAR]) / 100.0f;
    P.pose = params[DV_POSE]->u.pd.value;
    P.flapRate = F(params[DV_FLAP_RATE]);
    P.flapVar = F(params[DV_FLAP_VAR]) / 100.0f;
    P.flapAmp = F(params[DV_FLAP_AMP]) / 100.0f;
    P.glide = F(params[DV_GLIDE]) / 100.0f;
    P.bank = F(params[DV_BANK]) / 100.0f;
    P.tailFan = F(params[DV_TAIL_FAN]) / 100.0f;
    P.feet = params[DV_FEET]->u.bd.value != 0;

    P.style = params[DV_STYLE]->u.pd.value;
    { const PF_Pixel c = C(params[DV_BODY_COL]); P.bodyR = c.red / 255.0f; P.bodyG = c.green / 255.0f; P.bodyB = c.blue / 255.0f; }
    { const PF_Pixel c = C(params[DV_INK_COL]); P.inkR = c.red / 255.0f; P.inkG = c.green / 255.0f; P.inkB = c.blue / 255.0f; }
    { const PF_Pixel c = C(params[DV_SHADOW_COL]); P.shR = c.red / 255.0f; P.shG = c.green / 255.0f; P.shB = c.blue / 255.0f; }
    P.ink = F(params[DV_INK]);
    P.detail = F(params[DV_DETAIL]) / 100.0f;
    P.tone = F(params[DV_TONE]) / 100.0f;
    P.toneSize = F(params[DV_TONE_SIZE]);
    P.light = V3((float)FIX_2_FLOAT(params[DV_LIGHT]->u.td.x_value),
                 (float)FIX_2_FLOAT(params[DV_LIGHT]->u.td.y_value),
                 F(params[DV_LIGHT_Z]) * ds);
    P.backlight = F(params[DV_BACKLIGHT]) / 100.0f;
    P.glow = F(params[DV_GLOW]) / 100.0f;
    P.aperture = F(params[DV_APERTURE]);
    P.focus = F(params[DV_FOCUS]) * ds;
    P.maxBlur = F(params[DV_MAXBLUR]) * ds;
    P.opacity = F(params[DV_OPACITY]) / 100.0f;
    P.output = params[DV_OUTPUT]->u.pd.value;
    P.time = in_data->time_scale ? (float)in_data->current_time / (float)in_data->time_scale : 0.0f;
    P.pxScale = std::max(0.05f, (float)H / 1080.0f);           // line widths follow the buffer
    P.ds = ds;

    P.cam = readCamAE(in_data, (float)W, (float)H, F(params[DV_LENS]), params[DV_USE_CAMERA]->u.bd.value != 0);

    // Manual Path: the leader rides the keyframed point; velocity from +-1 frame
    P.manNow = P.target;
    P.manPrev = P.manNext = P.target;
    if (P.mode == M_MANUAL) {
        const A_long step = in_data->time_step ? in_data->time_step : std::max<A_long>(1, in_data->time_scale / 24);
        float x, y;
        if (pointAt(in_data, in_data->current_time - step, x, y)) P.manPrev = V3(x, y, P.target.z);
        if (pointAt(in_data, in_data->current_time + step, x, y)) P.manNext = V3(x, y, P.target.z);
        P.manDt = in_data->time_scale ? (float)step / (float)in_data->time_scale : 1.0f / 24.0f;
    }

    Planes pl;
    renderDoves(P, W, H, pl);
    compositeRows(P, pl, W, H,
        [&](int y) -> const PF_Pixel* { return (y < src.h && src.w >= W) ? src.row(y) : nullptr; },
        [&](int y) -> PF_Pixel* { return dst.row(y); });
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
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
    } catch (...) { err = PF_Err_INTERNAL_STRUCT_DAMAGED; }
    (void)extra;
    return err;
}
