/*
 * ZT Eye Sparkle - an eye animator for cut-out eyes, with sparkles that fit.
 *
 * Apply it to a cut-out eye (the eye opening: white + iris). It finds the
 * iris itself, or takes a separate Iris Layer, or a circle you place. Then it
 * moves the iris (look at a point, auto glances with quick saccades, or an
 * offset), dilates the pupil, blinks, shades the eye (lid shadow, iris glow,
 * limbal ring, wet line, tears) and adds the sparkles: a hard catchlight, a
 * four-point star with a companion, starry specks in the iris and twinkles on
 * the lash line. Anime, Manga and Real styles.
 *
 * Build 2: Find Eyes In Shot. On a whole shot (colour anime or a black-and-white manga panel) it
 * finds every eye with ZT Eye Swap's eye finder, cuts each one out along its exact opening with the
 * measured iris, and animates and sparkles it there. Auto falls back to this on an opaque layer.
 *
 * All drawing lives in ZTFX_EyeSparkle.h (shared with the offline harness); the shot mode is
 * ZTFX_EyeSparkleShot.h.
 */

#include "ZTFX_EyeSparkleShot.h"
#include "ZTFX_License.h"
#include <mutex>

using namespace ztfx;
using namespace ztfx::eyesp;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 2

// Param indices: APPEND ONLY after the first release.
enum {
    ES_INPUT = 0,
    ES_T_IRIS, ES_FROM, ES_IRIS_LAYER, ES_MAN_POS, ES_MAN_R, ES_TALL, ES_T_IRIS_END,
    ES_T_LOOK, ES_LOOK, ES_TARGET, ES_OFF_X, ES_OFF_Y, ES_RANGE, ES_GLANCE, ES_PUPIL, ES_T_LOOK_END,
    ES_T_BLINK, ES_AUTO_BLINK, ES_BLINK_EVERY, ES_BLINK, ES_LID_COL, ES_LASH, ES_T_BLINK_END,
    ES_T_SPARK, ES_STYLE, ES_CATCH, ES_CATCH_SIZE, ES_LIGHT, ES_STAR, ES_STAR_SIZE, ES_SPECKS, ES_TWINKLE,
    ES_LASH_SPARK, ES_SPARK_COL, ES_T_SPARK_END,
    ES_T_SHADE, ES_LID_SHADOW, ES_GLOW, ES_GLOW_COL, ES_LIMBAL, ES_WET, ES_TEARS, ES_T_SHADE_END,
    ES_SEED, ES_OPACITY, ES_OUTPUT,
    ES_T_FIND, ES_SENS, ES_SHOT_STYLE, ES_STEADY, ES_T_FIND_END,   // build 2
    ES_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Eye Sparkle v%d.%d\rAnimates cut-out eyes: finds the iris, looks around, "
               "blinks, and adds catchlights, star sparkles and wet highlights that fit.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY                   // glances, blinks, twinkles move by themselves
                         | PF_OutFlag_WIDE_TIME_INPUT;                 // Steady reads the frames either side. Glo = 6
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;    // Glo2 = 134217728
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Iris", 0, ES_T_IRIS);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Find Iris From", IF_NUM, IF_AUTO, "Auto (Cut-out Eye or Shot)|Iris Layer|Manual Circle|Find Eyes In Shot", ES_FROM);
    AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Iris Layer", PF_LayerDefault_NONE, ES_IRIS_LAYER);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Iris Centre (Manual)", 50, 50, 0, ES_MAN_POS);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Iris Radius (Manual)", 2, 2000, 5, 400, 60, PF_Precision_INTEGER, 0, 0, ES_MAN_R);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Iris Height (%)", 60, 200, 80, 160, 112, PF_Precision_INTEGER, 0, 0, ES_TALL);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ES_T_IRIS_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Look Around", 0, ES_T_LOOK);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Look", LM_NUM, LM_GLANCE, "Still|Look At Point|Auto Glances|Offset", ES_LOOK);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Look Target", 50, 50, 0, ES_TARGET);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Look X (%)", -100, 100, -100, 100, 0, PF_Precision_INTEGER, 0, 0, ES_OFF_X);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Look Y (%)", -100, 100, -100, 100, 0, PF_Precision_INTEGER, 0, 0, ES_OFF_Y);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Look Range (%)", 0, 100, 0, 80, 35, PF_Precision_INTEGER, 0, 0, ES_RANGE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Glance Speed", 0.05, 10, 0.1, 4, 1, PF_Precision_HUNDREDTHS, 0, 0, ES_GLANCE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Pupil Size (%)", 20, 250, 40, 200, 100, PF_Precision_INTEGER, 0, 0, ES_PUPIL);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ES_T_LOOK_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Blinking", 0, ES_T_BLINK);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Auto Blink", TRUE, 0, ES_AUTO_BLINK);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Blink Every (s)", 0.3, 30, 0.5, 10, 3.5, PF_Precision_TENTHS, 0, 0, ES_BLINK_EVERY);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Lid Closed (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, 0, 0, ES_BLINK);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Lid Colour", 250, 220, 205, ES_LID_COL);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Lash Line Weight (%)", 0, 400, 0, 250, 100, PF_Precision_INTEGER, 0, 0, ES_LASH);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ES_T_BLINK_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Sparkles", 0, ES_T_SPARK);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Style", S_NUM, S_ANIME, "Anime|Manga|Real", ES_STYLE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Catchlight (%)", 0, 200, 0, 100, 100, PF_Precision_INTEGER, 0, 0, ES_CATCH);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Catchlight Size (%)", 10, 300, 30, 200, 100, PF_Precision_INTEGER, 0, 0, ES_CATCH_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_ANGLE("Light Angle", -50, ES_LIGHT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Star (%)", 0, 200, 0, 100, 100, PF_Precision_INTEGER, 0, 0, ES_STAR);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Star Size (%)", 10, 300, 30, 200, 100, PF_Precision_INTEGER, 0, 0, ES_STAR_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Iris Specks (%)", 0, 200, 0, 150, 60, PF_Precision_INTEGER, 0, 0, ES_SPECKS);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Twinkle Speed", 0, 10, 0, 4, 1, PF_Precision_HUNDREDTHS, 0, 0, ES_TWINKLE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Lash Sparkles (%)", 0, 100, 0, 100, 50, PF_Precision_INTEGER, 0, 0, ES_LASH_SPARK);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Sparkle Colour", 255, 255, 255, ES_SPARK_COL);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ES_T_SPARK_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Shading", 0, ES_T_SHADE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Lid Shadow (%)", 0, 150, 0, 100, 60, PF_Precision_INTEGER, 0, 0, ES_LID_SHADOW);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Iris Glow (%)", 0, 200, 0, 100, 50, PF_Precision_INTEGER, 0, 0, ES_GLOW);
    AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Glow Colour", 140, 190, 255, ES_GLOW_COL);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Limbal Ring (%)", 0, 150, 0, 100, 50, PF_Precision_INTEGER, 0, 0, ES_LIMBAL);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Wet Line (%)", 0, 200, 0, 100, 50, PF_Precision_INTEGER, 0, 0, ES_WET);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Tears (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, 0, 0, ES_TEARS);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ES_T_SHADE_END);

    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Random Seed", 0, 9999, 0, 500, 9, PF_Precision_INTEGER, 0, 0, ES_SEED);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Opacity (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, 0, 0, ES_OPACITY);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Output", O_NUM, O_OVER, "Over Layer|Sparkles Only|Show Found Iris", ES_OUTPUT);

    // build 2: finding the eyes in a whole shot
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Find Eyes In Shot", 0, ES_T_FIND);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Sensitivity", 0, 100, 0, 100, 50, PF_Precision_INTEGER, 0, 0, ES_SENS);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Shot Style", 3, 1, "Auto|Colour|Manga Ink", ES_SHOT_STYLE);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Steady Between Frames", TRUE, 0, ES_STEADY);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(ES_T_FIND_END);

    out_data->num_params = ES_NUM_PARAMS;
    return PF_Err_NONE;
}

static inline float F(PF_ParamDef* p) { return (float)p->u.fs_d.value; }
static inline void col(PF_ParamDef* p, float* c) {
    const PF_Pixel q = p->u.cd.value; c[0] = q.red / 255.0f; c[1] = q.green / 255.0f; c[2] = q.blue / 255.0f;
}

static eyefind::Finder g_finder;

// more than 85% of the layer opaque: a whole shot, not a cut-out eye
static bool opaqueShot(const Layer& L) {
    size_t n = 0, o = 0;
    const int sx = std::max(1, L.w / 64), sy = std::max(1, L.h / 64);
    for (int y = 0; y < L.h; y += sy) for (int x = 0; x < L.w; x += sx) { ++n; if (L.at(x, y).alpha > 127) ++o; }
    return n && o * 100 > n * 85;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[ES_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base || !src.base) return PF_Err_NONE;
    if (src.w != dst.w || src.h != dst.h) {
        // never expected (no buffer expansion); pass the layer through
        for (int y = 0; y < std::min(src.h, dst.h); ++y) std::memcpy(dst.row(y), src.row(y), sizeof(PF_Pixel) * (size_t)std::min(src.w, dst.w));
        return PF_Err_NONE;
    }
    const float ds = dsx(in_data);

    Params P;
    P.irisFrom = params[ES_FROM]->u.pd.value;
    P.manX = (float)FIX_2_FLOAT(params[ES_MAN_POS]->u.td.x_value);
    P.manY = (float)FIX_2_FLOAT(params[ES_MAN_POS]->u.td.y_value);
    P.manR = F(params[ES_MAN_R]) * ds;
    P.tall = F(params[ES_TALL]) / 100.0f;
    P.lookMode = params[ES_LOOK]->u.pd.value;
    P.targetX = (float)FIX_2_FLOAT(params[ES_TARGET]->u.td.x_value);
    P.targetY = (float)FIX_2_FLOAT(params[ES_TARGET]->u.td.y_value);
    P.offX = F(params[ES_OFF_X]) / 100.0f;
    P.offY = F(params[ES_OFF_Y]) / 100.0f;
    P.range = F(params[ES_RANGE]) / 100.0f;
    P.glanceRate = F(params[ES_GLANCE]);
    P.pupil = F(params[ES_PUPIL]) / 100.0f;
    P.autoBlink = params[ES_AUTO_BLINK]->u.bd.value != 0;
    P.blinkEvery = F(params[ES_BLINK_EVERY]);
    P.blink = F(params[ES_BLINK]) / 100.0f;
    col(params[ES_LID_COL], P.lid);
    P.lash = F(params[ES_LASH]) / 100.0f;
    P.style = params[ES_STYLE]->u.pd.value;
    P.catchlight = F(params[ES_CATCH]) / 100.0f;
    P.catchSize = F(params[ES_CATCH_SIZE]) / 100.0f;
    P.lightAngle = (float)FIX_2_FLOAT(params[ES_LIGHT]->u.ad.value);
    P.star = F(params[ES_STAR]) / 100.0f;
    P.starSize = F(params[ES_STAR_SIZE]) / 100.0f;
    P.specks = F(params[ES_SPECKS]) / 100.0f;
    P.twinkle = F(params[ES_TWINKLE]);
    P.lashSparkles = F(params[ES_LASH_SPARK]) / 100.0f;
    col(params[ES_SPARK_COL], P.spark);
    P.lidShadow = F(params[ES_LID_SHADOW]) / 100.0f;
    P.irisGlow = F(params[ES_GLOW]) / 100.0f;
    col(params[ES_GLOW_COL], P.glowCol);
    P.limbal = F(params[ES_LIMBAL]) / 100.0f;
    P.wetLine = F(params[ES_WET]) / 100.0f;
    P.tears = F(params[ES_TEARS]) / 100.0f;
    P.seed = (uint32_t)(int)F(params[ES_SEED]);
    P.opacity = F(params[ES_OPACITY]) / 100.0f;
    P.output = params[ES_OUTPUT]->u.pd.value;
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    P.time = (float)in_data->current_time / (float)ts;
    P.pxScale = ds;   // widths follow the eye's own size and the art's line

    Layer L; L.base = src.base; L.w = src.w; L.h = src.h; L.rb = src.rowbytes;

    // A whole shot rather than a cut-out eye: find the eyes in it. Auto does this too when the layer is
    // (nearly) all opaque, where the cut-out reading has no opening to work with.
    if (P.irisFrom == IF_SHOT || (P.irisFrom == IF_AUTO && opaqueShot(L))) {
        const PF_Pixel lidDef = params[ES_LID_COL]->u.cd.value;
        const bool lidAuto = lidDef.red == 250 && lidDef.green == 220 && lidDef.blue == 205;
        const float sens = F(params[ES_SENS]);
        const int style = params[ES_SHOT_STYLE]->u.pd.value - 1;
        std::shared_ptr<eyefind::Fits> fits, prev, next;
        try {
            auto around = [&](int dir) -> std::shared_ptr<eyefind::Fits> {
                const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
                const A_long t = in_data->current_time + dir * step;
                if (t < 0) return nullptr;
                PF_ParamDef d; AEFX_CLR_STRUCT(d);
                if (PF_CHECKOUT_PARAM(in_data, ES_INPUT, t, step, in_data->time_scale, &d) != PF_Err_NONE) return nullptr;
                std::shared_ptr<eyefind::Fits> r;
                if (d.u.ld.data && d.u.ld.width == src.w && d.u.ld.height == src.h) {
                    Img o; o.base = reinterpret_cast<PF_Pixel*>(d.u.ld.data); o.w = d.u.ld.width; o.h = d.u.ld.height; o.rowbytes = d.u.ld.rowbytes;
                    std::lock_guard<std::mutex> guard(ztai::lock());
                    r = g_finder.find(o, sens, 6, style);
                }
                PF_CHECKIN_PARAM(in_data, &d);
                return r;
            };
            {
                std::lock_guard<std::mutex> guard(ztai::lock());
                fits = g_finder.find(src, sens, 6, style);
            }
            if (params[ES_STEADY]->u.bd.value && in_data->inter.checkout_param) { prev = around(-1); next = around(+1); }
        } catch (const std::exception& e) {
            PF_SPRINTF(out_data->return_msg, "ZT Eye Sparkle: %.180s", e.what());
            out_data->out_flags |= PF_OutFlag_DISPLAY_ERROR_MESSAGE;
            for (int y = 0; y < dst.h; ++y) std::memcpy(dst.row(y), src.row(y), sizeof(PF_Pixel) * (size_t)dst.w);
            return PF_Err_NONE;
        }
        const eyefind::Fits use = (prev || next) ? eyefind::steady(*fits, prev.get(), next.get()) : *fits;
        renderShot(P, L, use, lidAuto, dst.base, dst.rowbytes);
        return PF_Err_NONE;
    }

    // the iris layer, checked out at this time (same size and place as the eye layer)
    PF_ParamDef irisDef; AEFX_CLR_STRUCT(irisDef);
    bool irisOut = false;
    Layer IL;
    if (P.irisFrom == IF_LAYER && in_data->inter.checkout_param) {
        if (PF_CHECKOUT_PARAM(in_data, ES_IRIS_LAYER, in_data->current_time, in_data->time_step,
                              in_data->time_scale, &irisDef) == PF_Err_NONE) {
            irisOut = true;
            if (irisDef.u.ld.data && irisDef.u.ld.width > 0 && irisDef.u.ld.height > 0) {
                IL.base = reinterpret_cast<const PF_Pixel*>(irisDef.u.ld.data);
                IL.w = irisDef.u.ld.width; IL.h = irisDef.u.ld.height; IL.rb = irisDef.u.ld.rowbytes;
            }
        }
    }
    Eye E;
    analyse(P, L, IL.ok() ? &IL : nullptr, E);
    if (E.x1 < E.x0) {
        // empty layer: nothing to animate
        for (int y = 0; y < dst.h; ++y) std::memcpy(dst.row(y), src.row(y), sizeof(PF_Pixel) * (size_t)dst.w);
    } else {
        render(P, L, IL.ok() ? &IL : nullptr, E, dst.base, dst.rowbytes);
    }
    if (irisOut) PF_CHECKIN_PARAM(in_data, &irisDef);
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
        case PF_Cmd_GLOBAL_SETDOWN: {
            std::lock_guard<std::mutex> guard(ztai::lock());
            g_finder.reset();
            ztai::runtimeSlot().reset();
            break;
        }
        default: break;
        }
    } catch (...) { err = PF_Err_INTERNAL_STRUCT_DAMAGED; }
    (void)extra;
    return err;
}
