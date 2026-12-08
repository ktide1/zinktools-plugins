/*
 * ZT Claymation -- footage redrawn as stop-motion clay.
 *
 * Anime or live action becomes sculpted plasticine: the colours simplify into
 * clay pieces with rounded, pillowy volume, soft creases where the pieces are
 * pressed together, fingerprints and tool scrapes in the surface, line art
 * rolled into clay ropes, and satin studio lighting with occlusion in the
 * creases. Stop Motion holds each drawing for 1-4 frames, re-sculpts the hand
 * marks every drawing, nudges the camera and flickers the lamp.
 *
 * WHY IT IS BUILT THIS WAY. Every frame is rendered from scratch; everything
 * random is keyed on the drawing number (frame / Hold Frames) and the Seed, so
 * frames inside one hold are identical and scrubbing matches a straight render.
 * While a drawing is held the input is read at the frame the hold started on.
 *
 * Presets: each % slider scales its preset's value (slider / default), so with
 * the sliders at their defaults you get the preset exactly.
 *
 * Renderer: ZTFX_Claymation.h, shared with tests/claymation_preview.cpp.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Claymation.h"
#include "ZTFX_License.h"

using namespace ztfx;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 1

// INPUT is 0. Order here is the order in the AE UI. Append only.
enum {
    CL_INPUT = 0,
    CL_PRESET,          // 1
    CL_SIMPLIFY,        // 2
    CL_COLOURS,         // 3
    CL_KEEP,            // 4
    CL_T_SCULPT,        // 5
    CL_VOLUME,          // 6
    CL_CREASE,          // 7
    CL_LINEART,         // 8
    CL_FINGER,          // 9
    CL_FINGERSIZE,      // 10
    CL_TOOL,            // 11
    CL_LUMPS,           // 12
    CL_END_SCULPT,      // 13
    CL_T_LIGHT,         // 14
    CL_LANGLE,          // 15
    CL_LHEIGHT,         // 16
    CL_SHEEN,           // 17
    CL_OCCL,            // 18
    CL_SSS,             // 19
    CL_SAT,             // 20
    CL_WARMTH,          // 21
    CL_END_LIGHT,       // 22
    CL_T_STOP,          // 23
    CL_HOLD,            // 24
    CL_BUMP,            // 25
    CL_RESCULPT,        // 26
    CL_FLICKER,         // 27
    CL_END_STOP,        // 28
    CL_BACKGROUND,      // 29
    CL_BACKDROP,        // 30
    CL_SEED,            // 31
    CL_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Claymation v%d.%d\rFootage redrawn as stop-motion clay: sculpted pieces, "
               "creases, fingerprints, clay ropes for line art, satin studio light.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    out_data->out_flags  = PF_OutFlag_NON_PARAM_VARY;                // must match Glo
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;  // must match Glo2
    return PF_Err_NONE;
}

#define CL_PCT(NAME, MAX, SMAX, DFLT, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, 0, MAX, 0, SMAX, DFLT, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;
    const clay::Controls D;

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", 5, D.preset, "Custom|Plasticine|Soft Clay|Glossy Polymer|Warm Studio", CL_PRESET);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Clay Simplify", 2, 200, 4, 60, D.simplify, PF_Precision_TENTHS, 0, 0, CL_SIMPLIFY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Colour Count", 2, 32, 3, 24, D.colours, PF_Precision_INTEGER, 0, 0, CL_COLOURS);
    CL_PCT("Keep Detail", 100, 100, D.keep, CL_KEEP);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Sculpt", 0, CL_T_SCULPT);
    CL_PCT("Volume", 300, 200, D.volume, CL_VOLUME);
    CL_PCT("Crease Depth", 300, 200, D.crease, CL_CREASE);
    CL_PCT("Line Art To Clay", 200, 200, D.lineArt, CL_LINEART);
    CL_PCT("Fingerprints", 200, 100, D.fingerprints, CL_FINGER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Fingerprint Size", 4, 200, 8, 80, D.fpSize, PF_Precision_TENTHS, 0, 0, CL_FINGERSIZE);
    CL_PCT("Tool Marks", 200, 100, D.toolMarks, CL_TOOL);
    CL_PCT("Surface Lumps", 300, 200, D.lumps, CL_LUMPS);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CL_END_SCULPT);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Lighting", 0, CL_T_LIGHT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Light Angle", D.lightAngle, CL_LANGLE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Light Height", 3, 90, 5, 90, D.lightHeight, PF_Precision_INTEGER, 0, 0, CL_LHEIGHT);
    CL_PCT("Sheen", 300, 200, D.sheen, CL_SHEEN);
    CL_PCT("Occlusion", 200, 150, D.occlusion, CL_OCCL);
    CL_PCT("Subsurface Warmth", 300, 200, D.sss, CL_SSS);
    CL_PCT("Saturation", 300, 200, D.saturation, CL_SAT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Warmth", -100, 100, -100, 100, D.warmth, PF_Precision_INTEGER, PF_ValueDisplayFlag_PERCENT, 0, CL_WARMTH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CL_END_LIGHT);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Stop Motion", 0, CL_T_STOP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Hold Frames", 1, 4, 1, 4, D.hold, PF_Precision_INTEGER, 0, 0, CL_HOLD);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Camera Bump (px)", 0, 40, 0, 8, D.bump, PF_Precision_TENTHS, 0, 0, CL_BUMP);
    CL_PCT("Re-sculpt Each Drawing", 100, 100, D.resculpt, CL_RESCULPT);
    CL_PCT("Light Flicker", 300, 100, D.flicker, CL_FLICKER);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(CL_END_STOP);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Background", 3, D.background, "Keep|Clay Backdrop|Transparent", CL_BACKGROUND);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Backdrop Colour", (A_u_char)(D.backdrop[0] * 255 + 0.5f), (A_u_char)(D.backdrop[1] * 255 + 0.5f),
                 (A_u_char)(D.backdrop[2] * 255 + 0.5f), CL_BACKDROP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Seed", 0, 9999, 0, 100, D.seed, PF_Precision_INTEGER, 0, 0, CL_SEED);

    out_data->num_params = CL_NUM_PARAMS;
    return PF_Err_NONE;
}

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    PF_Err err = PF_Err_NONE;
    Img now, dst;
    now.init(&params[CL_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (!now.base) { now.w = 0; now.h = 0; }

    auto f = [&](int i) { return (float)params[i]->u.fs_d.value; };
    clay::Controls C;
    C.preset = params[CL_PRESET]->u.pd.value;
    C.simplify = f(CL_SIMPLIFY); C.colours = f(CL_COLOURS); C.keep = f(CL_KEEP);
    C.volume = f(CL_VOLUME); C.crease = f(CL_CREASE); C.lineArt = f(CL_LINEART);
    C.fingerprints = f(CL_FINGER); C.fpSize = f(CL_FINGERSIZE); C.toolMarks = f(CL_TOOL); C.lumps = f(CL_LUMPS);
    C.lightAngle = (float)FIX_2_FLOAT(params[CL_LANGLE]->u.ad.value);
    C.lightHeight = f(CL_LHEIGHT); C.sheen = f(CL_SHEEN); C.occlusion = f(CL_OCCL); C.sss = f(CL_SSS);
    C.saturation = f(CL_SAT); C.warmth = f(CL_WARMTH);
    C.hold = f(CL_HOLD); C.bump = f(CL_BUMP); C.resculpt = f(CL_RESCULPT); C.flicker = f(CL_FLICKER);
    C.background = params[CL_BACKGROUND]->u.pd.value;
    { const PF_Pixel c = params[CL_BACKDROP]->u.cd.value; C.backdrop[0] = c.red / 255.0f; C.backdrop[1] = c.green / 255.0f; C.backdrop[2] = c.blue / 255.0f; }
    C.seed = f(CL_SEED);

    // the drawing on show: frames are held on ones to fours
    const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    const int hold = std::max(1, std::min(4, (int)(C.hold + 0.5f)));
    const A_long ct = in_data->current_time;
    const A_long frame = ct >= 0 ? ct / step : -((-ct + step - 1) / step);
    const A_long held = frame >= 0 ? (frame / hold) * hold : -(((-frame + hold - 1) / hold) * hold);
    const int drawing = (int)(held / hold);

    const clay::Params P = clay::resolve(C, dsx(in_data), drawing);

    if (held != frame) {
        PF_ParamDef hd; AEFX_CLR_STRUCT(hd);
        err = PF_CHECKOUT_PARAM(in_data, CL_INPUT, held * step, step, ts, &hd);
        if (!err) {
            Img src; src.init(&hd.u.ld);
            if (src.base && src.w == dst.w && src.h == dst.h) clay::render(src, dst, P);
            else clay::render(now, dst, P);
            const PF_Err e2 = PF_CHECKIN_PARAM(in_data, &hd);
            if (!err) err = e2;
        }
        return err;
    }
    clay::render(now, dst, P);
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
