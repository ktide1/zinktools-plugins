/*
 * ZT Brick Build -- footage or a character rebuilt out of plastic toy bricks,
 * and the build animated.
 *
 * Put it on footage or a cut-out character. The picture is cut into stud
 * cells, every cell snaps to a toy-brick colour, same-coloured neighbours are
 * merged into real bricks (1x1 up to 1x4 and 2x2, staggered like a real
 * build), and each brick is drawn as moulded plastic: bevelled edges, dark
 * seams, studs that catch the light. Two looks: top-down studs, or a side-on
 * brick wall.
 *
 * Animate Build Progress and the bricks drop in one by one, bounce and settle,
 * each throwing a shadow where it is about to land. Animate Burst and they fly
 * apart from a point, spinning, falling and fading.
 *
 * WHY IT IS BUILT THIS WAY. Every frame is a pure function of the footage and
 * the parameters: the brick layout comes from this frame, every brick's slot
 * in the build is ranked from Build Order, and Build Progress decides which
 * slots are done. Nothing is stored between frames, so any frame renders alone
 * and a placed brick never vanishes as progress rises.
 *
 * Renderer: ZTFX_BrickBuild.h, shared with tests/brickbuild_preview.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_BrickBuild.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 1

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    BB_INPUT = 0,
    BB_VIEW,
    BB_STUD,
    BB_BRICKS,
    BB_PALETTE,
    BB_COLOURS,
    BB_DITHER,
    BB_ALPHA,
    BB_T_PLASTIC,
    BB_LIGHT,
    BB_STUDHI,
    BB_BEVEL,
    BB_GLOSS,
    BB_GAP,
    BB_AO,
    BB_WEAR,
    BB_END_PLASTIC,
    BB_T_BUILD,
    BB_PROGRESS,
    BB_ORDER,
    BB_WIPE,
    BB_DROPH,
    BB_DROPDUR,
    BB_BOUNCE,
    BB_FALLSHADOW,
    BB_END_BUILD,
    BB_T_BURST,
    BB_BURST,
    BB_BURSTC,
    BB_FORCE,
    BB_SPIN,
    BB_GRAVITY,
    BB_END_BURST,
    BB_PLATE,
    BB_SEED,
    BB_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Brick Build v%d.%d\rFootage or a character rebuilt out of plastic toy bricks. "
               "Animate Build Progress to drop the bricks in, Burst to blow them apart.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;                 // must match Glo
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;   // no shared state in render
    return PF_Err_NONE;
}

#define BB_PCT(NAME, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, 0, 100, 0, 100, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("View", 2, 1, "Top-Down Studs|Brick Wall", BB_VIEW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Stud Size (px)", 4, 400, 6, 80, 24, PF_Precision_TENTHS, 0, 0, BB_STUD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Bricks", 3, 3, "1x1 Only|Mixed Lengths|Mixed + 2x2", BB_BRICKS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Palette", 4, 1, "Toy Brick Classic|Footage Colours|Pastel|Greyscale", BB_PALETTE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Colour Count", 2, 64, 2, 32, 12, PF_Precision_INTEGER, 0, 0, BB_COLOURS);
    BB_PCT("Dither", 0, BB_DITHER);
    BB_PCT("Alpha Threshold", 50, BB_ALPHA);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Plastic", 0, BB_T_PLASTIC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light Angle", -45, BB_LIGHT);
    BB_PCT("Stud Highlight", 70, BB_STUDHI);
    BB_PCT("Bevel", 50, BB_BEVEL);
    BB_PCT("Gloss", 50, BB_GLOSS);
    BB_PCT("Gap Shadow", 60, BB_GAP);
    BB_PCT("Ambient Occlusion", 50, BB_AO);
    BB_PCT("Wear", 20, BB_WEAR);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BB_END_PLASTIC);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Build", 0, BB_T_BUILD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Build Progress", 0, 100, 0, 100, 100, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, BB_PROGRESS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Build Order", 5, 1, "Bottom Up|Top Down|Random|Centre Out|Wipe", BB_ORDER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Wipe Angle", 90, BB_WIPE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Drop Height (px)", 0, 4000, 0, 1000, 300, PF_Precision_INTEGER, 0, 0, BB_DROPH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Drop Duration", 1, 100, 1, 50, 15, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, BB_DROPDUR);
    BB_PCT("Bounce", 40, BB_BOUNCE);
    BB_PCT("Shadow While Falling", 60, BB_FALLSHADOW);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BB_END_BUILD);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Burst Apart", 0, BB_T_BURST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Burst", 0, 100, 0, 100, 0, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, BB_BURST);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Burst Centre", 50, 50, 0, BB_BURSTC);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Burst Force", 0, 400, 0, 200, 100, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, BB_FORCE);
    BB_PCT("Spin", 60, BB_SPIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Gravity", 0, 400, 0, 200, 100, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, BB_GRAVITY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(BB_END_BURST);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Baseplate", 4, 1, "None|Green Baseplate|Grey Baseplate|Keep Footage", BB_PLATE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, 0, 0, BB_SEED);

    out_data->num_params = BB_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[BB_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base) { src.w = 0; src.h = 0; }

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    auto pct = [&](int i) { return f(i) / 100.0f; };
    auto angle = [&](int i) { return (float)FIX_2_FLOAT(params[i]->u.ad.value); };
    const float ds = dsx(in_data);

    brick::Params P;
    P.view       = params[BB_VIEW]->u.pd.value;
    P.stud       = std::max(3.0f, f(BB_STUD) * ds);
    P.bricks     = params[BB_BRICKS]->u.pd.value;
    P.palette    = params[BB_PALETTE]->u.pd.value;
    P.colours    = (int)(f(BB_COLOURS) + 0.5f);
    P.dither     = pct(BB_DITHER);
    P.alphaThr   = pct(BB_ALPHA);
    P.lightDeg   = angle(BB_LIGHT);
    P.studHi     = pct(BB_STUDHI);
    P.bevel      = pct(BB_BEVEL);
    P.gloss      = pct(BB_GLOSS);
    P.gap        = pct(BB_GAP);
    P.ao         = pct(BB_AO);
    P.wear       = pct(BB_WEAR);
    P.progress   = pct(BB_PROGRESS);
    P.order      = params[BB_ORDER]->u.pd.value;
    P.wipeDeg    = angle(BB_WIPE);
    P.dropH      = f(BB_DROPH) * ds;
    P.dropDur    = pct(BB_DROPDUR);
    P.bounce     = pct(BB_BOUNCE);
    P.fallShadow = pct(BB_FALLSHADOW);
    P.burst      = pct(BB_BURST);
    P.burstX     = std::max(0.0f, (float)FIX_2_FLOAT(params[BB_BURSTC]->u.td.x_value));   // current-res px
    P.burstY     = std::max(0.0f, (float)FIX_2_FLOAT(params[BB_BURSTC]->u.td.y_value));
    P.force      = pct(BB_FORCE);
    P.spin       = pct(BB_SPIN);
    P.gravity    = pct(BB_GRAVITY);
    P.plate      = params[BB_PLATE]->u.pd.value;
    P.seed       = (uint32_t)f(BB_SEED) * 7919u + 1u;
    P.unit       = ds;

    const brick::Layout L = brick::buildLayout(src, dst.w, dst.h, P);
    brick::render(src, dst, P, L);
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
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
