/*
 * ZT Clone Army -- the anime shadow-clone moment in one effect.
 *
 * Put it on a character layer (a cutout with alpha, best as a comp-sized
 * precomp) and the character multiplies into a formation of clones: a line, a
 * V wedge, a ring, crowd rows, a pyramid, a swarm or a spiral. Far rows shrink
 * toward a horizon and fog out, so it reads as depth.
 *
 * What nothing else does: every clone can be the SAME layer at a DIFFERENT
 * TIME. Clone k shows the layer k * Time Offset frames ago, so an animated
 * character becomes a crowd that moves out of sync. Spawn Progress pops the
 * clones in, in order, each out of a crisp cel-shaded smoke puff.
 *
 * Output stays inside the layer's own bounds: clones outside it are cut off.
 * Use a comp-sized precomp for the character.
 *
 * Renderer: ZTFX_CloneArmy.h, shared with tests/clonearmy_preview.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_CloneArmy.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 1

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    CA_INPUT = 0,
    CA_FORMATION,
    CA_CLONES,
    CA_SPACING,
    CA_CENTRE,
    CA_ANGLE,
    CA_DEPTH,
    CA_HORIZON,
    CA_RANDOM,
    CA_T_TIMING,
    CA_OFFSET,
    CA_JITTER,
    CA_MIRROR,
    CA_SCALEVAR,
    CA_END_TIMING,
    CA_T_LOOK,
    CA_STYLE,
    CA_TINT,
    CA_TINT_AMT,
    CA_FOG_COL,
    CA_FOG,
    CA_RIM_COL,
    CA_RIM_W,
    CA_RIM_ANGLE,
    CA_CONTACT,
    CA_END_LOOK,
    CA_T_SPAWN,
    CA_SPAWN,
    CA_SPAWN_STYLE,
    CA_SPAWN_ORDER,
    CA_SMOKE,
    CA_SMOKE_COL,
    CA_END_SPAWN,
    CA_SHOW_ORIG,
    CA_ORIG_FRONT,
    CA_SEED,
    CA_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Clone Army v%d.%d\rShadow clones: the layer multiplies into a formation, "
               "each clone at its own time offset, popping in from cel smoke.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY;  // must match Glo
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

#define CA_PCT(NAME, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, 0, 100, 0, 100, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Formation", 7, 2, "Line|V Wedge|Ring|Crowd Rows|Pyramid|Swarm|Spiral", CA_FORMATION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Clones", 0, 60, 0, 60, 8, PF_Precision_INTEGER, 0, 0, CA_CLONES);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spacing", 0, 4000, 20, 800, 260, PF_Precision_INTEGER, 0, 0, CA_SPACING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Formation Centre", 50, 50, 0, CA_CENTRE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Formation Angle", 0, CA_ANGLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Depth Spread", 0, 200, 0, 150, 60, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CA_DEPTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Horizon Y", -100, 200, 0, 100, 30, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CA_HORIZON);
    CA_PCT("Random Placement", 15, CA_RANDOM);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Timing", 0, CA_T_TIMING);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Time Offset Per Clone (frames)", 0, 120, 0, 24, 3, PF_Precision_INTEGER, 0, 0, CA_OFFSET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Random Time Jitter (frames)", 0, 120, 0, 24, 0, PF_Precision_INTEGER, 0, 0, CA_JITTER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Mirror", 3, 1, "None|Alternate|Random", CA_MIRROR);
    CA_PCT("Scale Variation", 6, CA_SCALEVAR);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CA_END_TIMING);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Look", 0, CA_T_LOOK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Style", 4, 1, "Solid Copy|Shadow (dark silhouette)|Ghost|Hologram", CA_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Tint", 62, 52, 110, CA_TINT);
    CA_PCT("Tint Amount", 0, CA_TINT_AMT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Depth Fog Colour", 140, 153, 184, CA_FOG_COL);
    CA_PCT("Depth Fog", 40, CA_FOG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Rim Light", 255, 235, 184, CA_RIM_COL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Rim Width", 0, 60, 0, 20, 3, PF_Precision_TENTHS, 0, 0, CA_RIM_W);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Rim Light Angle", 315, CA_RIM_ANGLE);
    CA_PCT("Contact Shadows", 50, CA_CONTACT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CA_END_LOOK);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Spawn", 0, CA_T_SPAWN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spawn Progress", 0, 100, 0, 100, 100, PF_Precision_TENTHS,
                         PF_ValueDisplayFlag_PERCENT, 0, CA_SPAWN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Spawn Style", 4, 1, "Pop|Split From Original|Slide Out|Fade", CA_SPAWN_STYLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Spawn Order", 4, 1, "Centre Out|Left to Right|Random|Back to Front", CA_SPAWN_ORDER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Smoke Puffs", 0, 150, 0, 100, 80, PF_Precision_INTEGER,
                         PF_ValueDisplayFlag_PERCENT, 0, CA_SMOKE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Smoke Colour", 242, 242, 247, CA_SMOKE_COL);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CA_END_SPAWN);

    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Show Original", 1, 0, CA_SHOW_ORIG);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Original In Front", 0, 0, CA_ORIG_FRONT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 9999, 0, 100, 0, PF_Precision_INTEGER, 0, 0, CA_SEED);

    out_data->num_params = CA_NUM_PARAMS;
    return PF_Err_NONE;
}

static void col3(const PF_ParamDef* p, float o[3]) {
    const PF_Pixel c = p->u.cd.value;
    o[0] = c.red / 255.0f; o[1] = c.green / 255.0f; o[2] = c.blue / 255.0f;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[CA_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base) return PF_FILL(NULL, NULL, output);

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    const float ds = dsx(in_data);
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;

    clonearmy::Params P;
    P.formation   = params[CA_FORMATION]->u.pd.value;
    P.clones      = (int)(f(CA_CLONES) + 0.5f);
    P.spawn       = f(CA_SPAWN) / 100.0f;
    if (P.clones <= 0 || P.spawn <= 0.0f)
        return PF_COPY(&params[CA_INPUT]->u.ld, output, NULL, NULL);

    P.spacing     = f(CA_SPACING) * ds;
    P.centreX     = (float)FIX_2_FLOAT(params[CA_CENTRE]->u.td.x_value);
    P.centreY     = (float)FIX_2_FLOAT(params[CA_CENTRE]->u.td.y_value);
    // layer pixels; plan() offsets the formation by (centre - layer centre)
    P.angle       = (float)FIX_2_FLOAT(params[CA_ANGLE]->u.ad.value);
    P.depth       = f(CA_DEPTH) / 100.0f;
    P.horizon     = f(CA_HORIZON) / 100.0f;
    P.randomPlace = f(CA_RANDOM) / 100.0f;
    P.offsetPer   = f(CA_OFFSET);
    P.jitter      = f(CA_JITTER);
    P.mirror      = params[CA_MIRROR]->u.pd.value;
    P.scaleVar    = f(CA_SCALEVAR) / 100.0f;
    P.style       = params[CA_STYLE]->u.pd.value;
    col3(params[CA_TINT], P.tint);
    P.tintAmt     = f(CA_TINT_AMT) / 100.0f;
    col3(params[CA_FOG_COL], P.fog);
    P.fogAmt      = f(CA_FOG) / 100.0f;
    col3(params[CA_RIM_COL], P.rim);
    P.rimWidth    = f(CA_RIM_W) * ds;
    P.rimAngle    = (float)FIX_2_FLOAT(params[CA_RIM_ANGLE]->u.ad.value);
    P.contact     = f(CA_CONTACT) / 100.0f;
    P.spawnStyle  = params[CA_SPAWN_STYLE]->u.pd.value;
    P.spawnOrder  = params[CA_SPAWN_ORDER]->u.pd.value;
    P.smoke       = f(CA_SMOKE) / 100.0f;
    col3(params[CA_SMOKE_COL], P.smokeCol);
    P.showOriginal  = params[CA_SHOW_ORIG]->u.bd.value != 0;
    P.originalFront = params[CA_ORIG_FRONT]->u.bd.value != 0;
    P.seed        = (uint32_t)f(CA_SEED) * 7919u + 1u;
    P.unit        = ds;
    P.frame       = (int)(in_data->current_time / step);
    P.layerFrame  = std::max(0, (int)(in_data->current_time / step));

    // Spawn Progress over the last frames: times each clone's smoke puff.
    if (P.smoke > 0.0f) {
        P.spawnHist.assign(clonearmy::kHistory, P.spawn);
        for (int j = 1; j < clonearmy::kHistory; ++j) {
            PF_ParamDef pd;
            AEFX_CLR_STRUCT(pd);
            const A_long tj = in_data->current_time - (A_long)j * step;
            if (!PF_CHECKOUT_PARAM(in_data, CA_SPAWN, tj, step, ts, &pd)) {
                P.spawnHist[(size_t)(clonearmy::kHistory - 1 - j)] = (float)pd.u.fs_d.value / 100.0f;
                PF_CHECKIN_PARAM(in_data, &pd);
            }
        }
    }

    const clonearmy::Box box = clonearmy::alphaBox(src);
    const clonearmy::Plan pl = clonearmy::plan(P, box, src.w, src.h);
    if (pl.passthrough) return PF_COPY(&params[CA_INPUT]->u.ld, output, NULL, NULL);

    // Each distinct time is checked out once and shared by every clone on it.
    const size_t nf = pl.offsets.size();
    std::vector<PF_ParamDef> held(nf);
    std::vector<bool> got(nf, false);
    std::vector<Img> imgs(nf);
    std::vector<const Img*> frames(nf, &src);
    PF_Err err = PF_Err_NONE;
    for (size_t i = 1; i < nf; ++i) {
        AEFX_CLR_STRUCT(held[i]);
        const A_long tPast = in_data->current_time - (A_long)pl.offsets[i] * step;
        const PF_Err cerr = PF_CHECKOUT_PARAM(in_data, CA_INPUT, tPast, step, ts, &held[i]);
        if (!cerr) {
            got[i] = true;
            if (held[i].u.ld.data && held[i].u.ld.width > 0) {
                imgs[i].init(&held[i].u.ld);
                frames[i] = &imgs[i];
            }
        }
    }
    try {
        clonearmy::render(frames, dst, P, pl);
    } catch (...) {
        err = PF_Err_OUT_OF_MEMORY;
    }
    // Check in on every path.
    for (size_t i = 1; i < nf; ++i) if (got[i]) PF_CHECKIN_PARAM(in_data, &held[i]);
    return err;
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
