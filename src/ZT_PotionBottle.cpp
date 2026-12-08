/*
 * ZT Potion Bottle - a glass potion bottle with real liquid in it.
 *
 * Pick a bottle (round flask, cone flask, vial, wine bottle, heart, square)
 * or use the layer's own drawing as the bottle. The liquid keeps its volume,
 * stays level when the bottle tips, and sloshes, rings and settles when the
 * layer moves - from the layer's own transform (keyframes, parenting,
 * expressions) and from the effect's Position, both read over the last three
 * seconds every frame, so scrubbing is exact. Auto Shake rocks it with no
 * keyframes at all. Looks: Real Glass, Manga Ink, Cel. Glitter, bubbles,
 * inner glow, cork or crystal-star stopper, swinging charms, sparkles and
 * steam outside the bottle.
 *
 * All drawing lives in ZTFX_PotionBottle.h (shared with the offline harness).
 */

#include "ZTFX_PotionBottle.h"
#include "ZTFX_LayerMotionAE.h"
#include "ZTFX_License.h"

using namespace ztfx;
using namespace ztfx::potion;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 1

// Param indices: APPEND ONLY after the first release.
enum {
    PB_INPUT = 0,
    PB_T_BOTTLE, PB_SHAPE, PB_LOOK, PB_POS, PB_SIZE, PB_WIDTH, PB_ROT, PB_WALL, PB_TINT, PB_GLASS_OP,
    PB_STOPPER, PB_CHARM, PB_CHARM_LEN, PB_T_BOTTLE_END,
    PB_T_LIQ, PB_FILL, PB_LIQ_COL, PB_ABSORB, PB_GLOW, PB_REFRACT, PB_GLITTER, PB_GLITTER_SIZE, PB_BUBBLES,
    PB_LIQ_OP, PB_T_LIQ_END,
    PB_T_MOTION, PB_AMOUNT, PB_SPEED, PB_SETTLE, PB_WAVES, PB_SHAKE, PB_SHAKE_HZ, PB_T_MOTION_END,
    PB_T_LOOK, PB_LIGHT, PB_SPARKLES, PB_STEAM, PB_INK, PB_TONE, PB_TONE_SIZE, PB_T_LOOK_END,
    PB_SEED, PB_OPACITY, PB_OUTPUT,
    PB_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Potion Bottle v%d.%d\rA glass potion bottle with liquid that keeps its volume "
               "and sloshes with the layer's motion. Real Glass, Manga Ink and Cel.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;                  // Glo = 4: motion history + time
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;    // Glo2 = 134217728
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Bottle", 0, PB_T_BOTTLE);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Bottle Shape", SH_NUM, SH_FLASK,
        "Round Flask|Cone Flask|Tall Vial|Wine Bottle|Heart|Square|Use Layer As Bottle", PB_SHAPE);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Look", L_NUM, L_REAL, "Real Glass|Manga Ink|Cel", PB_LOOK);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Position", 50, 50, 0, PB_POS);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Size", 10, 6000, 60, 1600, 600, PF_Precision_INTEGER, 0, 0, PB_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Width (%)", 40, 250, 50, 200, 100, PF_Precision_INTEGER, 0, 0, PB_WIDTH);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Rotation", 0, PB_ROT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Glass Thickness", 0, 100, 0, 30, 6, PF_Precision_TENTHS, 0, 0, PB_WALL);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Glass Tint", 220, 240, 255, PB_TINT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Glass Opacity (%)", 0, 100, 0, 100, 18, PF_Precision_INTEGER, 0, 0, PB_GLASS_OP);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Stopper", ST_NUM, ST_CORK, "None|Cork|Crystal Star", PB_STOPPER);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Charm", CH_NUM, CH_STARS, "None|Star Charms|Heart Charm", PB_CHARM);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Charm String (%)", 20, 300, 20, 200, 100, PF_Precision_INTEGER, 0, 0, PB_CHARM_LEN);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(PB_T_BOTTLE_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Liquid", 0, PB_T_LIQ);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Fill (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, 0, 0, PB_FILL);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Liquid Colour", 217, 46, 140, PB_LIQ_COL);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Colour Depth (%)", 0, 300, 0, 200, 100, PF_Precision_INTEGER, 0, 0, PB_ABSORB);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Inner Glow (%)", 0, 300, 0, 200, 40, PF_Precision_INTEGER, 0, 0, PB_GLOW);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Refraction (%)", 0, 400, 0, 200, 100, PF_Precision_INTEGER, 0, 0, PB_REFRACT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Glitter (%)", 0, 200, 0, 200, 60, PF_Precision_INTEGER, 0, 0, PB_GLITTER);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Glitter Size (%)", 10, 400, 20, 300, 100, PF_Precision_INTEGER, 0, 0, PB_GLITTER_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Bubbles (%)", 0, 200, 0, 200, 40, PF_Precision_INTEGER, 0, 0, PB_BUBBLES);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Liquid Opacity (Layer Bottle) (%)", 0, 100, 0, 100, 90, PF_Precision_INTEGER, 0, 0, PB_LIQ_OP);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(PB_T_LIQ_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Motion", 0, PB_T_MOTION);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Slosh Amount (%)", 0, 400, 0, 200, 100, PF_Precision_INTEGER, 0, 0, PB_AMOUNT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Rocking Speed", 0.2, 8, 0.4, 4, 1.4, PF_Precision_HUNDREDTHS, 0, 0, PB_SPEED);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Settle (%)", 0, 100, 0, 100, 22, PF_Precision_INTEGER, 0, 0, PB_SETTLE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Wave Height (%)", 0, 300, 0, 200, 60, PF_Precision_INTEGER, 0, 0, PB_WAVES);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Auto Shake (%)", 0, 200, 0, 100, 0, PF_Precision_INTEGER, 0, 0, PB_SHAKE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Shake Speed", 0.1, 10, 0.2, 4, 1.2, PF_Precision_HUNDREDTHS, 0, 0, PB_SHAKE_HZ);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(PB_T_MOTION_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Light & FX", 0, PB_T_LOOK);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Light Direction", -40, PB_LIGHT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Sparkles Around (%)", 0, 300, 0, 200, 40, PF_Precision_INTEGER, 0, 0, PB_SPARKLES);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Steam (No Stopper) (%)", 0, 300, 0, 200, 60, PF_Precision_INTEGER, 0, 0, PB_STEAM);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Line Weight (px)", 0.2, 12, 0.5, 6, 1.8, PF_Precision_TENTHS, 0, 0, PB_INK);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Screentone (%)", 0, 200, 0, 200, 100, PF_Precision_INTEGER, 0, 0, PB_TONE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Tone Dot Size (px)", 1.5, 24, 2, 12, 4, PF_Precision_TENTHS, 0, 0, PB_TONE_SIZE);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(PB_T_LOOK_END);

    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Random Seed", 0, 9999, 0, 500, 5, PF_Precision_INTEGER, 0, 0, PB_SEED);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Opacity (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, 0, 0, PB_OPACITY);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Output", O_NUM, O_OVER, "Over Layer|Bottle Only|Liquid Only", PB_OUTPUT);

    out_data->num_params = PB_NUM_PARAMS;
    return PF_Err_NONE;
}

static inline float F(PF_ParamDef* p) { return (float)p->u.fs_d.value; }
static inline void col(PF_ParamDef* p, float* c) {
    const PF_Pixel q = p->u.cd.value; c[0] = q.red / 255.0f; c[1] = q.green / 255.0f; c[2] = q.blue / 255.0f;
}

// the effect's own Position at another time
static bool posAt(PF_InData* in_data, A_long t, float& x, float& y) {
    if (!in_data->inter.checkout_param) return false;
    PF_ParamDef pd; AEFX_CLR_STRUCT(pd);
    if (PF_CHECKOUT_PARAM(in_data, PB_POS, t, in_data->time_step ? in_data->time_step : 1,
                          in_data->time_scale, &pd) != PF_Err_NONE) return false;
    const bool ok = pd.param_type == PF_Param_POINT;
    if (ok) { x = (float)FIX_2_FLOAT(pd.u.td.x_value); y = (float)FIX_2_FLOAT(pd.u.td.y_value); }
    PF_CHECKIN_PARAM(in_data, &pd);
    return ok;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[PB_INPUT]->u.ld);
    dst.init(output);
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base) { src.w = 0; src.h = 0; }
    const float ds = dsx(in_data);

    Params P;
    P.shape = params[PB_SHAPE]->u.pd.value;
    P.look = params[PB_LOOK]->u.pd.value;
    P.x = (float)FIX_2_FLOAT(params[PB_POS]->u.td.x_value);
    P.y = (float)FIX_2_FLOAT(params[PB_POS]->u.td.y_value);
    P.size = F(params[PB_SIZE]) * ds;
    P.width = F(params[PB_WIDTH]) / 100.0f;
    P.rotation = (float)FIX_2_FLOAT(params[PB_ROT]->u.ad.value);
    P.wall = F(params[PB_WALL]) * ds;
    col(params[PB_TINT], P.glassTint);
    P.glassOpacity = F(params[PB_GLASS_OP]) / 100.0f;
    P.stopper = params[PB_STOPPER]->u.pd.value;
    P.charm = params[PB_CHARM]->u.pd.value;
    P.charmLen = F(params[PB_CHARM_LEN]) / 100.0f;
    P.fill = F(params[PB_FILL]) / 100.0f;
    col(params[PB_LIQ_COL], P.liq);
    P.absorb = F(params[PB_ABSORB]) / 100.0f;
    P.glow = F(params[PB_GLOW]) / 100.0f;
    P.refraction = F(params[PB_REFRACT]) / 100.0f;
    P.glitter = F(params[PB_GLITTER]) / 100.0f;
    P.glitterSize = F(params[PB_GLITTER_SIZE]) / 100.0f;
    P.bubbles = F(params[PB_BUBBLES]) / 100.0f;
    P.liquidOpacity = F(params[PB_LIQ_OP]) / 100.0f;
    P.waves = F(params[PB_WAVES]) / 100.0f;
    P.lightAngle = (float)FIX_2_FLOAT(params[PB_LIGHT]->u.ad.value);
    P.sparkles = F(params[PB_SPARKLES]) / 100.0f;
    P.steam = F(params[PB_STEAM]) / 100.0f;
    P.ink = F(params[PB_INK]);
    P.tone = F(params[PB_TONE]) / 100.0f;
    P.toneSize = F(params[PB_TONE_SIZE]);
    P.seed = (uint32_t)(int)F(params[PB_SEED]);
    P.opacity = F(params[PB_OPACITY]) / 100.0f;
    P.output = params[PB_OUTPUT]->u.pd.value;
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const A_long step = in_data->time_step > 0 ? in_data->time_step : std::max<A_long>(1, ts / 24);
    const float fps = (float)ts / (float)step;
    P.time = (float)in_data->current_time / (float)ts;
    P.pxScale = std::max(0.05f, (float)H / 1080.0f);
    P.ds = ds;

    // --- motion: where the bottle was over the last three seconds, oldest first
    slosh::Params SP;
    SP.amount = F(params[PB_AMOUNT]) / 100.0f;
    SP.speedHz = F(params[PB_SPEED]);
    SP.settle = F(params[PB_SETTLE]) / 100.0f;
    const float shake = F(params[PB_SHAKE]) / 100.0f, shakeHz = F(params[PB_SHAKE_HZ]);
    const int win = std::max(3, std::min(96, (int)(fps * 3.0f + 0.5f)));
    std::vector<Xf2> hist((size_t)win);
    LayerMotionAE lm(in_data);
    // full-res layer px for the bottle centre now
    const float px0 = P.x / std::max(1e-3f, ds), py0 = P.y / std::max(1e-3f, dsy(in_data));
    const float sizeFull = F(params[PB_SIZE]);
    for (int k = 0; k < win; ++k) {
        const A_long tk = in_data->current_time - (A_long)(win - 1 - k) * step;
        Xf2 m;
        if (!lm.ok || !lm.at(tk, m)) m = Xf2();
        float bx = px0, by = py0;
        if (P.shape != SH_LAYER) posAt(in_data, tk, bx, by);
        // auto shake: a side-to-side rock with a little bob
        const float tsec = (float)tk / (float)ts;
        const float sx = shake * sizeFull * 0.12f * std::sin(6.2832f * shakeHz * tsec);
        const float sy = shake * sizeFull * 0.03f * std::sin(6.2832f * shakeHz * 2.0f * tsec + 0.7f);
        // layer xf followed by moving the bottle centre from now to where it was then
        const float dx = bx - px0 + sx, dy = by - py0 + sy;
        m.tx += m.a * dx + m.c * dy; m.ty += m.b * dx + m.d * dy;
        hist[(size_t)k] = m;
    }
    const float cxL = P.shape == SH_LAYER ? in_data->width * 0.5f : px0;
    const float cyL = P.shape == SH_LAYER ? in_data->height * 0.5f : py0;
    const slosh::State S = slosh::simulate(hist, 1.0f / fps, SP, cxL, cyL, P.shape == SH_LAYER ? (float)in_data->height : sizeFull);
    const Xf2& cur = hist.back();
    const float layerRot = std::atan2(cur.b, cur.a);
    P.downAngle = S.tilt - layerRot;
    P.energy = S.energy;
    P.charmAngle = P.downAngle * 1.25f;

    // --- the bottle
    Bottle B;
    Plane inside, dist;
    if (P.shape == SH_LAYER) {
        if (src.w < W || src.h < H) return PF_Err_NONE;
        buildLayer(P, src, B, inside, dist);
    } else buildPreset(P, B);

    auto srcAt = [&](float fx, float fy, float& r, float& g, float& b, float& a) {
        const int sx = std::max(0, std::min(src.w - 1, (int)fx)), sy = std::max(0, std::min(src.h - 1, (int)fy));
        if (src.w <= 0 || P.output != O_OVER) { r = g = b = a = 0; return; }
        const PF_Pixel q = src.row(sy)[sx];
        a = q.alpha / 255.0f; r = q.red / 255.0f * a; g = q.green / 255.0f * a; b = q.blue / 255.0f * a;
    };
    Frame Fr;
    renderBottle(P, B, W, H, srcAt, Fr);
    renderStopper(P, B, Fr.bottle);
    renderCharm(P, B, Fr.bottle);
    renderOutside(P, B, Fr.fx);
    Canvas glow;
    glowPass(P, Fr, glow, W, H);
    composite(P, B, Fr, glow, W, H,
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
