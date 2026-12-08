/*
 * ZT Eye Swap - replace the eyes in a shot with a designed eye from a library
 * of 122 pre-rigged eyes (anime, manga, cartoon, stylized, realistic human).
 *
 * Pick the eye with the "Open Eye Browser..." button: it opens the ZT Eye
 * Browser panel (a CEP extension, bundle com.zinktools.eyebrowser) on this
 * effect's layer, the same way ZT Physics' Edit Rig button opens the Rig
 * Editor. The browser writes the choice into Eye Design.
 *
 * Find Eyes: Automatically (the default) finds every eye in every frame with
 * the ZT AI eye detector and MobileSAM, fits the iris exactly, and paints the
 * design into it (ZTFX_EyeSwapAuto.h). Manual Centres: place the two eye
 * centres (keyframes, an AE track pick-whipped in, or the built-in tracker,
 * which follows them from a reference frame). The eyes look
 * around, blink, refract and reflect the shot. All drawing lives in
 * ZTFX_EyeSwap.h (shared with the offline harness).
 */

#include "ZTFX_Common.h"
#include "ZTFX_EyeSwapAuto.h"
#include "AE_GeneralPlug.h"
#include "ZTFX_License.h"
#include <mutex>
#include <cstdio>

using namespace ztfx;
using namespace ztfx::eyesw;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// Param indices: APPEND ONLY after the first release.
enum {
    EW_INPUT = 0,
    EW_T_DESIGN, EW_DESIGN, EW_BROWSE, EW_HUE, EW_IRIS_SIZE, EW_PUPIL, EW_HIGHLIGHTS, EW_LASH, EW_T_DESIGN_END,
    EW_T_PLACE, EW_EYES, EW_EYE1, EW_EYE2, EW_WIDTH, EW_EYE2_SIZE, EW_TILT, EW_OPEN, EW_MIRROR, EW_T_PLACE_END,
    EW_T_TRACK, EW_TRACK, EW_REF_TIME, EW_SEARCH, EW_PATCH, EW_FOLLOW, EW_T_TRACK_END,
    EW_T_LOOK, EW_LOOK, EW_TARGET, EW_RANGE, EW_GLANCE, EW_AUTO_BLINK, EW_BLINK_EVERY, EW_BLINK, EW_T_LOOK_END,
    EW_T_LIGHT, EW_REFLECT, EW_REFRACT, EW_SPEC, EW_LIGHT, EW_WET, EW_GLOW, EW_T_LIGHT_END,
    EW_T_BLEND, EW_COVER, EW_COVER_SIZE, EW_MATCH, EW_SOFT, EW_GRAIN, EW_T_BLEND_END,
    EW_SEED, EW_OPACITY, EW_OUTPUT,
    // build 2: automatic eye finding
    EW_T_FIND, EW_FIND, EW_REPLACE, EW_SENS, EW_MATCH_SHOT, EW_SHOT_HL, EW_SHOW_FOUND, EW_STEADY, EW_T_FIND_END,
    EW_STYLE,                        // build 3, appended after the topic so no ID moves
    EW_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Eye Swap v%d.%d\rReplaces the eyes in a shot with one of %d pre-rigged designed eyes "
               "(anime, manga, cartoon, stylized, real) that look, blink, refract and reflect the shot.\r"
               "Open Eye Browser... needs the ZT Eye Browser panel: run Install ZT Eye Browser.bat from the download.",
               MAJOR_VERSION, MINOR_VERSION, numDesigns());
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION, STAGE_VERSION, BUILD_VERSION);
    // WIDE_TIME_INPUT: the tracker reads other frames; NON_PARAM_VARY: glances and blinks move by themselves
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY;   // Glo = 6
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;                   // Glo2 = 134217728
    return PF_Err_NONE;
}

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef*[], PF_LayerDef*) {
    PF_ParamDef def;
    const int N = numDesigns();
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Eye Design", 0, EW_T_DESIGN);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Eye Design", 1, (float)N, 1, (float)N, 13, PF_Precision_INTEGER, 0, 0, EW_DESIGN);
    AEFX_CLR_STRUCT(def); PF_ADD_BUTTON("Eye Browser", "Open Eye Browser...", 0, PF_ParamFlag_SUPERVISE, EW_BROWSE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Iris Hue Shift", -180, 180, -180, 180, 0, PF_Precision_INTEGER, 0, 0, EW_HUE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Iris Size (%)", 50, 160, 70, 130, 100, PF_Precision_INTEGER, 0, 0, EW_IRIS_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Pupil Size (%)", 0, 250, 40, 200, 100, PF_Precision_INTEGER, 0, 0, EW_PUPIL);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Highlights (%)", 0, 150, 0, 100, 100, PF_Precision_INTEGER, 0, 0, EW_HIGHLIGHTS);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Lash Weight (%)", 0, 300, 0, 200, 100, PF_Precision_INTEGER, 0, 0, EW_LASH);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(EW_T_DESIGN_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Placement", 0, EW_T_PLACE);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Eyes", EY_NUM, EY_TWO, "One Eye|Two Eyes", EW_EYES);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Eye 1 Centre", 42, 45, 0, EW_EYE1);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Eye 2 Centre", 58, 45, 0, EW_EYE2);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Eye Width (px)", 4, 4000, 20, 600, 160, PF_Precision_INTEGER, 0, 0, EW_WIDTH);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Eye 2 Size (%)", 30, 200, 70, 130, 100, PF_Precision_INTEGER, 0, 0, EW_EYE2_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Head Tilt", -90, 90, -45, 45, 0, PF_Precision_TENTHS, 0, 0, EW_TILT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Openness (%)", 20, 160, 40, 140, 100, PF_Precision_INTEGER, 0, 0, EW_OPEN);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Mirror Eye 2", TRUE, 0, EW_MIRROR);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(EW_T_PLACE_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Tracking", 0, EW_T_TRACK);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Tracking", TR_NUM, TR_OFF, "Off (Use Eye Centres)|Track From Reference Frame", EW_TRACK);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Reference Time (s)", 0, 3600, 0, 30, 0, PF_Precision_HUNDREDTHS, 0, 0, EW_REF_TIME);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Search Range (px)", 2, 400, 8, 160, 48, PF_Precision_INTEGER, 0, 0, EW_SEARCH);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Track Patch (%)", 40, 300, 60, 200, 120, PF_Precision_INTEGER, 0, 0, EW_PATCH);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Follow Head Roll And Size", TRUE, 0, EW_FOLLOW);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(EW_T_TRACK_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Look And Blink", 0, EW_T_LOOK);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Look", LK_NUM, LK_GLANCE, "Still|Auto Glances|Look At Point", EW_LOOK);
    AEFX_CLR_STRUCT(def); PF_ADD_POINT("Look Target", 50, 60, 0, EW_TARGET);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Look Range (%)", 0, 100, 0, 100, 55, PF_Precision_INTEGER, 0, 0, EW_RANGE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Glance Speed", 0.05, 10, 0.1, 4, 1, PF_Precision_HUNDREDTHS, 0, 0, EW_GLANCE);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Auto Blink", TRUE, 0, EW_AUTO_BLINK);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Blink Every (s)", 0.3, 30, 0.5, 10, 3.5, PF_Precision_TENTHS, 0, 0, EW_BLINK_EVERY);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Lid Closed (%)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, 0, 0, EW_BLINK);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(EW_T_LOOK_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Light And Glass", 0, EW_T_LIGHT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Reflections (%)", 0, 200, 0, 100, 60, PF_Precision_INTEGER, 0, 0, EW_REFLECT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Refraction (%)", 0, 200, 0, 100, 100, PF_Precision_INTEGER, 0, 0, EW_REFRACT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Specular (%)", 0, 200, 0, 100, 100, PF_Precision_INTEGER, 0, 0, EW_SPEC);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Light Direction", -180, 180, -180, 180, -50, PF_Precision_INTEGER, 0, 0, EW_LIGHT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Wet Line (%)", 0, 200, 0, 100, 60, PF_Precision_INTEGER, 0, 0, EW_WET);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Iris Glow (%)", 0, 300, 0, 200, 100, PF_Precision_INTEGER, 0, 0, EW_GLOW);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(EW_T_LIGHT_END);

    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Blend Into Shot", 0, EW_T_BLEND);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Cover Original (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, 0, 0, EW_COVER);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Cover Size (%)", 60, 250, 80, 200, 125, PF_Precision_INTEGER, 0, 0, EW_COVER_SIZE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Match Shot Light (%)", 0, 100, 0, 100, 60, PF_Precision_INTEGER, 0, 0, EW_MATCH);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Edge Softness", 0.3, 6, 0.5, 3, 1, PF_Precision_TENTHS, 0, 0, EW_SOFT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Skin Grain (%)", 0, 200, 0, 100, 30, PF_Precision_INTEGER, 0, 0, EW_GRAIN);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(EW_T_BLEND_END);

    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Random Seed", 0, 9999, 0, 500, 3, PF_Precision_INTEGER, 0, 0, EW_SEED);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Opacity (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, 0, 0, EW_OPACITY);
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Output", OU_NUM, OU_OVER, "Over Shot|Eyes Only|Show Tracker", EW_OUTPUT);

    // Automatic: finds every eye in every frame and fits the design to it (needs the ZT AI models).
    AEFX_CLR_STRUCT(def); PF_ADD_TOPICX("Find Eyes", 0, EW_T_FIND);
    // New instances find the eyes themselves. Projects saved with build 1 (placed by hand) load the
    // value field instead, Manual Centres, so their render does not change.
    AEFX_CLR_STRUCT(def);
    def.param_type = PF_Param_POPUP;
    PF_STRNNCPY(def.PF_DEF_NAME, "Find Eyes", sizeof(def.PF_DEF_NAME));
    def.u.pd.num_choices = 2; def.u.pd.dephault = 1; def.u.pd.value = 2;
    def.u.pd.u.PF_DEF_NAMESPTR = "Automatically|Manual Centres";
    def.flags = PF_ParamFlag_USE_VALUE_FOR_OLD_PROJECTS;
    def.uu.id = EW_FIND;
    { PF_Err e2 = PF_ADD_PARAM(in_data, -1, &def); if (e2) return e2; }
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Replace", 2, 1, "Iris And Pupil|Whole Eye", EW_REPLACE);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Sensitivity", 0, 100, 0, 100, 50, PF_Precision_INTEGER, 0, 0, EW_SENS);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Match Shot (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, 0, 0, EW_MATCH_SHOT);
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Keep Shot Catchlights (%)", 0, 100, 0, 100, 100, PF_Precision_INTEGER, 0, 0, EW_SHOT_HL);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Show Eyes Found", FALSE, 0, EW_SHOW_FOUND);
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Steady Across Frames", TRUE, 0, EW_STEADY);
    AEFX_CLR_STRUCT(def); PF_END_TOPIC(EW_T_FIND_END);
    // Auto tells a black and white manga page from colour per eye; force either when it guesses wrong.
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Shot Style", 3, 1, "Auto|Colour|Manga Ink", EW_STYLE);

    out_data->num_params = EW_NUM_PARAMS;
    return PF_Err_NONE;
}

// ------------------------------------------------------------- the browser button
static AEGP_PluginID ewPluginID(const AEGP_UtilitySuite6* utS) {
    static AEGP_PluginID sPluginID = 0L;
    static std::once_flag sOnce;
    static bool sFailed = false;
    if (!utS || !utS->AEGP_RegisterWithAEGP) return 0L;
    std::call_once(sOnce, [&]() {
        if (utS->AEGP_RegisterWithAEGP(nullptr, "ZT Eye Swap", &sPluginID)) sFailed = true;
    });
    return sFailed ? 0L : sPluginID;
}

/*
 * Opens the ZT Eye Browser panel on THIS effect's layer, like ZT Physics'
 * Edit Rig button: the comp item id + 1-based layer index go three ways:
 *   1. app.settings "ZT Eye Browser"/"target" = "compId,layerIndex,timeMs";
 *   2. a CSXS event "com.zinktools.eyebrowser.load" (instant when it is open);
 *   3. the Window menu command, only when the panel is not open already
 *      (its heartbeat "alive" is older than 7 s), so a click never closes it.
 * Nothing in the project changes. Fails silently without AEGP or the panel.
 */
static void openEyeBrowser(PF_InData* in_data) {
    if (!in_data || !in_data->pica_basicP || in_data->appl_id == 'PrMr') return;
    SPBasicSuite* bas = in_data->pica_basicP;
    if (!bas->AcquireSuite || !bas->ReleaseSuite) return;
    const AEGP_PFInterfaceSuite1* pfS = nullptr;
    const AEGP_LayerSuite5* lyS = nullptr;
    const AEGP_CompSuite10* cpS = nullptr;
    const AEGP_ItemSuite9* itS = nullptr;
    const AEGP_UtilitySuite6* utS = nullptr;
    const AEGP_MemorySuite1* meS = nullptr;
    auto get = [&](const char* name, int ver, const void** out) {
        if (bas->AcquireSuite(name, ver, out) != kSPNoError || !*out) *out = nullptr;
    };
    get(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1, reinterpret_cast<const void**>(&pfS));
    get(kAEGPLayerSuite, kAEGPLayerSuiteVersion5, reinterpret_cast<const void**>(&lyS));
    get(kAEGPCompSuite, kAEGPCompSuiteVersion10, reinterpret_cast<const void**>(&cpS));
    get(kAEGPItemSuite, kAEGPItemSuiteVersion9, reinterpret_cast<const void**>(&itS));
    get(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, reinterpret_cast<const void**>(&utS));
    get(kAEGPMemorySuite, kAEGPMemorySuiteVersion1, reinterpret_cast<const void**>(&meS));
    if (pfS && lyS && cpS && itS && utS && meS &&
        pfS->AEGP_GetEffectLayer && lyS->AEGP_GetLayerIndex && lyS->AEGP_GetLayerParentComp &&
        cpS->AEGP_GetItemFromComp && itS->AEGP_GetItemID && utS->AEGP_ExecuteScript && meS->AEGP_FreeMemHandle) {
        const AEGP_PluginID pid = ewPluginID(utS);
        AEGP_LayerH layerH = nullptr; AEGP_CompH compH = nullptr; AEGP_ItemH itemH = nullptr;
        A_long layerIdx = -1, itemId = 0;
        if (pid && !pfS->AEGP_GetEffectLayer(in_data->effect_ref, &layerH) && layerH &&
            !lyS->AEGP_GetLayerIndex(layerH, &layerIdx) &&
            !lyS->AEGP_GetLayerParentComp(layerH, &compH) && compH &&
            !cpS->AEGP_GetItemFromComp(compH, &itemH) && itemH &&
            !itS->AEGP_GetItemID(itemH, &itemId) && layerIdx >= 0) {
            static const char* kScript = R"JS((function(){var S="ZT Eye Browser",C=%ld,L=%ld;try{
var now=new Date().getTime();app.settings.saveSetting(S,"target",C+","+L+","+now);
var alive=0;try{if(app.settings.haveSetting(S,"alive"))alive=parseFloat(app.settings.getSetting(S,"alive"))||0;}catch(e1){}
try{if(typeof CSXSEvent=="undefined")new ExternalObject("lib:PlugPlugExternalObject");
var ev=new CSXSEvent();ev.type="com.zinktools.eyebrowser.load";ev.data=C+","+L+","+now;ev.dispatch();}catch(e2){}
if(now-alive<7000&&now-alive>=0)return "sent";
var id=app.findMenuCommandId(S);if(!(id>0))return "nopanel";app.executeCommand(id);return "opened";
}catch(e){return "error";}})())JS";
            char script[1536];
            const int nw = std::snprintf(script, sizeof(script), kScript, (long)itemId, (long)(layerIdx + 1));
            if (nw > 0 && nw < (int)sizeof(script)) {
                AEGP_MemHandle resH = nullptr, errH = nullptr;
                utS->AEGP_ExecuteScript(pid, script, 0, &resH, &errH);
                if (resH) meS->AEGP_FreeMemHandle(resH);
                if (errH) meS->AEGP_FreeMemHandle(errH);
            }
        }
    }
    if (meS) bas->ReleaseSuite(kAEGPMemorySuite, kAEGPMemorySuiteVersion1);
    if (utS) bas->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
    if (itS) bas->ReleaseSuite(kAEGPItemSuite, kAEGPItemSuiteVersion9);
    if (cpS) bas->ReleaseSuite(kAEGPCompSuite, kAEGPCompSuiteVersion10);
    if (lyS) bas->ReleaseSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion5);
    if (pfS) bas->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
}

static PF_Err UserChangedParam(PF_InData* in_data, PF_OutData*, PF_ParamDef*[], void* extra) {
    const PF_UserChangedParamExtra* ex = reinterpret_cast<const PF_UserChangedParamExtra*>(extra);
    if (ex && ex->param_index == EW_BROWSE) openEyeBrowser(in_data);
    return PF_Err_NONE;
}

// ------------------------------------------------------------- render
static inline float F(PF_ParamDef* p) { return (float)p->u.fs_d.value; }
static inline float PX(PF_ParamDef* p) { return (float)FIX_2_FLOAT(p->u.td.x_value); }
static inline float PY(PF_ParamDef* p) { return (float)FIX_2_FLOAT(p->u.td.y_value); }

// a point param at another time (falls back to the current value)
static void pointAt(PF_InData* in_data, int idx, A_long t, float& x, float& y, PF_ParamDef* now) {
    x = PX(now); y = PY(now);
    if (!in_data->inter.checkout_param) return;
    PF_ParamDef d; AEFX_CLR_STRUCT(d);
    if (PF_CHECKOUT_PARAM(in_data, idx, t, in_data->time_step, in_data->time_scale, &d) == PF_Err_NONE) {
        if (d.param_type == PF_Param_POINT) { x = (float)FIX_2_FLOAT(d.u.td.x_value); y = (float)FIX_2_FLOAT(d.u.td.y_value); }
        PF_CHECKIN_PARAM(in_data, &d);
    }
}

static eyefind::Finder g_finder;

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[], PF_LayerDef* output) {
    Img dst; dst.init(output);
    PF_LayerDef& in = params[EW_INPUT]->u.ld;
    if (dst.w <= 0 || dst.h <= 0 || !dst.base || !in.data) return PF_Err_NONE;
    if (in.width != dst.w || in.height != dst.h) {
        for (int y = 0; y < std::min((int)in.height, dst.h); ++y)
            std::memcpy(dst.row(y), reinterpret_cast<char*>(in.data) + (size_t)y * in.rowbytes, sizeof(PF_Pixel) * (size_t)std::min((int)in.width, dst.w));
        return PF_Err_NONE;
    }
    const float ds = dsx(in_data);
    Params P;
    P.design = (int)std::lround(F(params[EW_DESIGN]));
    P.hueShift = F(params[EW_HUE]);
    P.irisScale = F(params[EW_IRIS_SIZE]) / 100.0f;
    P.pupilScale = F(params[EW_PUPIL]) / 100.0f;
    P.highlights = F(params[EW_HIGHLIGHTS]) / 100.0f;
    P.lashScale = F(params[EW_LASH]) / 100.0f;
    P.eyes = params[EW_EYES]->u.pd.value;
    P.e1x = PX(params[EW_EYE1]); P.e1y = PY(params[EW_EYE1]);
    P.e2x = PX(params[EW_EYE2]); P.e2y = PY(params[EW_EYE2]);
    P.width = F(params[EW_WIDTH]) * ds;
    P.eye2Size = F(params[EW_EYE2_SIZE]) / 100.0f;
    P.tilt = F(params[EW_TILT]);
    P.open = F(params[EW_OPEN]) / 100.0f;
    P.mirror = params[EW_MIRROR]->u.bd.value != 0;
    P.lookMode = params[EW_LOOK]->u.pd.value;
    P.lookX = PX(params[EW_TARGET]); P.lookY = PY(params[EW_TARGET]);
    P.range = F(params[EW_RANGE]) / 100.0f;
    P.glanceRate = F(params[EW_GLANCE]);
    P.autoBlink = params[EW_AUTO_BLINK]->u.bd.value != 0;
    P.blinkEvery = F(params[EW_BLINK_EVERY]);
    P.blink = F(params[EW_BLINK]) / 100.0f;
    P.reflect = F(params[EW_REFLECT]) / 100.0f;
    P.refract = F(params[EW_REFRACT]) / 100.0f;
    P.spec = F(params[EW_SPEC]) / 100.0f;
    P.lightDeg = F(params[EW_LIGHT]);
    P.wet = F(params[EW_WET]) / 100.0f;
    P.glowAmt = F(params[EW_GLOW]) / 100.0f;
    P.cover = F(params[EW_COVER]) / 100.0f;
    P.coverSize = F(params[EW_COVER_SIZE]) / 100.0f;
    P.match = F(params[EW_MATCH]) / 100.0f;
    P.soft = F(params[EW_SOFT]);
    P.grain = F(params[EW_GRAIN]) / 100.0f;
    P.seed = (uint32_t)(int)F(params[EW_SEED]);
    P.opacity = F(params[EW_OPACITY]) / 100.0f;
    P.output = params[EW_OUTPUT]->u.pd.value;
    const A_long ts = in_data->time_scale ? in_data->time_scale : 1;
    P.time = (float)in_data->current_time / (float)ts;
    P.pxScale = std::max(0.25f, (float)in.height / 1080.0f);

    P.find = params[EW_FIND]->u.pd.value;
    P.replace = params[EW_REPLACE]->u.pd.value;
    P.sensitivity = F(params[EW_SENS]);
    P.matchShot = F(params[EW_MATCH_SHOT]) / 100.0f;
    P.shotHl = F(params[EW_SHOT_HL]) / 100.0f;
    P.showFound = params[EW_SHOW_FOUND]->u.bd.value != 0;
    P.style = params[EW_STYLE]->u.pd.value - 1;

    Plate src; src.base = reinterpret_cast<const PF_Pixel*>(in.data); src.w = in.width; src.h = in.height; src.rb = in.rowbytes;
    if (P.find == 1) {
        // Automatic: find the eyes in this frame (cached per frame) and fit the design to them.
        Img im; im.base = reinterpret_cast<PF_Pixel*>(in.data); im.w = in.width; im.h = in.height; im.rowbytes = in.rowbytes;
        std::shared_ptr<eyefind::Fits> fits, prev, next;
        const bool steadyOn = params[EW_STEADY]->u.bd.value != 0;
        try {
            // the frames either side (raw layer), found the same way; each frame is only ever analysed once
            auto around = [&](int dir) -> std::shared_ptr<eyefind::Fits> {
                const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
                const A_long t = in_data->current_time + dir * step;
                if (t < 0) return nullptr;
                PF_ParamDef d; AEFX_CLR_STRUCT(d);
                if (PF_CHECKOUT_PARAM(in_data, EW_INPUT, t, step, in_data->time_scale, &d) != PF_Err_NONE) return nullptr;
                std::shared_ptr<eyefind::Fits> r;
                if (d.u.ld.data && d.u.ld.width == in.width && d.u.ld.height == in.height) {
                    Img o; o.base = reinterpret_cast<PF_Pixel*>(d.u.ld.data); o.w = d.u.ld.width; o.h = d.u.ld.height; o.rowbytes = d.u.ld.rowbytes;
                    std::lock_guard<std::mutex> guard(ztai::lock());
                    r = g_finder.find(o, P.sensitivity, 6, P.style);
                }
                PF_CHECKIN_PARAM(in_data, &d);
                return r;
            };
            {
                std::lock_guard<std::mutex> guard(ztai::lock());
                fits = g_finder.find(im, P.sensitivity, 6, P.style);
            }
            if (steadyOn && in_data->inter.checkout_param) { prev = around(-1); next = around(+1); }
        } catch (const std::exception& e) {
            PF_SPRINTF(out_data->return_msg, "ZT Eye Swap: %.180s", e.what());
            out_data->out_flags |= PF_OutFlag_DISPLAY_ERROR_MESSAGE;
            copyPlate(P, src, dst.base, dst.rowbytes);
            return PF_Err_NONE;
        }
        const eyefind::Fits use = steadyOn ? steady(*fits, prev.get(), next.get()) : *fits;
        renderAuto(P, src, dst.base, dst.rowbytes, use);
        return PF_Err_NONE;
    }
    FrameEyes FE;
    FE.pos[0] = P.e1x; FE.pos[1] = P.e1y; FE.pos[2] = P.e2x; FE.pos[3] = P.e2y;
    FE.patchW = P.width * F(params[EW_PATCH]) / 100.0f; FE.patchH = FE.patchW * 0.6f;

    if (params[EW_TRACK]->u.pd.value == TR_REF && in_data->inter.checkout_param) {
        const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
        TrackSpec T;
        T.nEyes = P.eyes == EY_ONE ? 1 : 2;
        T.curK = (int)(in_data->current_time / step);
        T.refK = (int)std::lround(F(params[EW_REF_TIME]) * ts / (double)step);
        const A_long refT = (A_long)T.refK * step;
        pointAt(in_data, EW_EYE1, refT, T.s[0], T.s[1], params[EW_EYE1]);
        pointAt(in_data, EW_EYE2, refT, T.s[2], T.s[3], params[EW_EYE2]);
        T.eyeW = P.width; T.searchPx = F(params[EW_SEARCH]) * ds; T.patch = F(params[EW_PATCH]) / 100.0f;
        auto getLum = [&](int k, Lum& L, int f) -> bool {
            if (k == T.curK) { L.build(src, f); return true; }
            PF_ParamDef d; AEFX_CLR_STRUCT(d);
            if (PF_CHECKOUT_PARAM(in_data, EW_INPUT, (A_long)k * step, step, in_data->time_scale, &d) != PF_Err_NONE) return false;
            bool ok = false;
            if (d.u.ld.data && d.u.ld.width == in.width && d.u.ld.height == in.height) {
                Plate p; p.base = reinterpret_cast<const PF_Pixel*>(d.u.ld.data); p.w = d.u.ld.width; p.h = d.u.ld.height; p.rb = d.u.ld.rowbytes;
                L.build(p, f); ok = true;
            }
            PF_CHECKIN_PARAM(in_data, &d);
            return ok;
        };
        float out[4];
        if (trackEyes(reinterpret_cast<uintptr_t>(in_data->effect_ref), T, getLum, out)) {
            for (int i = 0; i < 4; ++i) FE.pos[i] = out[i];
            FE.tracked = true;
            if (T.nEyes == 2 && params[EW_FOLLOW]->u.bd.value) {
                const float sx = T.s[2] - T.s[0], sy = T.s[3] - T.s[1], cx = out[2] - out[0], cy = out[3] - out[1];
                const float s0 = std::sqrt(sx * sx + sy * sy), s1 = std::sqrt(cx * cx + cy * cy);
                if (s0 > 4 && s1 > 4) {
                    FE.roll = (std::atan2(cy, cx) - std::atan2(sy, sx)) * 180.0f / kPI;
                    FE.scale = clampf(s1 / s0, 0.3f, 3.0f);
                }
            }
        }
        if (in_data->inter.abort && in_data->inter.abort(in_data->effect_ref)) return PF_Interrupt_CANCEL;
    }
    renderFrame(P, src, dst.base, dst.rowbytes, FE);
    return PF_Err_NONE;
}

extern "C" DllExport PF_Err EntryPointFunc(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
                                           PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
    PF_Err err = PF_Err_NONE;
    ZTFX_LICENSE_GATE();
    try {
        switch (cmd) {
        case PF_Cmd_ABOUT:              err = About(in_data, out_data, params, output); break;
        case PF_Cmd_GLOBAL_SETUP:       err = GlobalSetup(in_data, out_data, params, output); break;
        case PF_Cmd_PARAMS_SETUP:       err = ParamsSetup(in_data, out_data, params, output); break;
        case PF_Cmd_RENDER:             err = Render(in_data, out_data, params, output); break;
        case PF_Cmd_USER_CHANGED_PARAM: err = UserChangedParam(in_data, out_data, params, extra); break;
        case PF_Cmd_GLOBAL_SETDOWN: {
            std::lock_guard<std::mutex> guard(ztai::lock());
            g_finder.reset();
            ztai::runtimeSlot().reset();
            break;
        }
        default: break;
        }
    } catch (const std::bad_alloc&) { err = PF_Err_OUT_OF_MEMORY; }
      catch (...) { err = PF_Err_INTERNAL_STRUCT_DAMAGED; }
    return err;
}
