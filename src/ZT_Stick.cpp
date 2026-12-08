/*
 * ZT Stick - pin any FX layer to a moving spot on another layer's artwork.
 *
 * In a cutout animation the hand, eye, sword tip or hair is moved by Puppet
 * pins, a rig effect, a precomp or the layer's own transform. A glow, an ember
 * burst, a 2D FX element or a sticker has to stay on that spot, which normally
 * means motion tracking, nulls and expressions, redone whenever the animation
 * changes.
 *
 * ZT Stick goes on the FX layer. Pick the Follow Layer, click the Stick Point
 * on it at the Reference Time, and the FX layer's picture rides that spot. Each
 * frame is solved on its own against the reference frame (no tracker to run,
 * nothing baked, scrub-safe): a patch of the follow layer's pixels is found
 * again by correlation, and the follow layer's own transform is added through
 * AEGP. With no Follow Layer the effect follows a spot of its own input and
 * can draw a built-in marker on it.
 *
 * All the tracking, filtering and drawing is in ZTFX_Stick.h. This file reads
 * the controls, checks frames out and answers layer-transform questions.
 * Everything AEGP degrades silently (Premiere, the browser preview).
 */

#include "ZTFX_Common.h"
#include "ZTFX_License.h"
#include "ZTFX_Cutout.h"
#include "ZTFX_Stick.h"
#include "AE_GeneralPlug.h"

using namespace ztfx;
using namespace ztstick;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 3

// The browser preview has no second layer to follow, so there the effect shows
// itself by riding a marker on the sample footage. Nothing else differs.
#ifdef __EMSCRIPTEN__
#define STK_MARKER_DEFAULT STK_MARK_RING
#else
#define STK_MARKER_DEFAULT STK_MARK_NONE
#endif

enum {
    SK_INPUT = 0,
    SK_FOLLOW_LAYER,
    SK_STICK_POINT,
    SK_REF_TIME,
    SK_ANCHOR,
    SK_FOLLOW,
    SK_MOTION,
    SK_SHOW,

    SK_T_TRACK,
    SK_PATCH,
    SK_SEARCH,
    SK_SNAP,
    SK_CONF,
    SK_LOST,
    SK_T_TRACK_END,

    SK_T_FEEL,
    SK_OFFSET,
    SK_LAG,
    SK_OVERSHOOT,
    SK_SMOOTH,
    SK_HELD,
    SK_ROT_MOTION,
    SK_SCALE_SPEED,
    SK_T_FEEL_END,

    SK_T_MARK,
    SK_MARKER,
    SK_MARK_SIZE,
    SK_MARK_COLOR,
    SK_MARK_OPACITY,
    SK_T_MARK_END,

    SK_T_OUT,
    SK_ROTATION,
    SK_SCALE,
    SK_AMOUNT,
    SK_ROOM,
    SK_T_OUT_END,

    SK_NUM_PARAMS
};

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    PF_SPRINTF(out_data->return_msg,
               "ZT Stick v%d.%d\rPins this layer's picture to a moving spot on another layer's "
               "artwork. Pick the Follow Layer, click the Stick Point on it at the Reference "
               "Time, done: no tracker, no nulls, nothing baked. Follows Puppet, rig effects, "
               "precomp animation and layer transforms. Scrub-safe.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // WIDE_TIME_INPUT: the follow layer (or the input) is read at the reference
    //                  time and at neighbouring frames.
    // NON_PARAM_VARY:  the picture moves with nothing keyframed.
    // I_EXPAND_BUFFER: the picture travels off its own layer.          (= 518)
    out_data->out_flags  = PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY |
                           PF_OutFlag_I_EXPAND_BUFFER;
    out_data->out_flags2 = 0;
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }

// Output margin, buffer pixels: Room To Travel, plus the marker's own reach.
static void marginFor(PF_InData* in_data, PF_ParamDef* params[], int& mX, int& mY) {
    float m = slider(params, SK_ROOM);
    if (params[SK_MARKER]->u.pd.value > STK_MARK_NONE)
        m = std::max(m, slider(params, SK_MARK_SIZE) * 2.4f);
    m = clampf(m, 0.0f, 2000.0f);
    mX = (int)(m * dsx(in_data) + 0.5f);
    mY = (int)(m * dsy(in_data) + 0.5f);
}

static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef* output) {
    int mX = 0, mY = 0;
    marginFor(in_data, params, mX, mY);
    out_data->width  = params[SK_INPUT]->u.ld.width  + 2 * mX;
    out_data->height = params[SK_INPUT]->u.ld.height + 2 * mY;
    out_data->origin.h = (A_short)mX;
    out_data->origin.v = (A_short)mY;
    return PF_Err_NONE;
}

#define SK_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, ID)

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Follow Layer", PF_LayerDefault_NONE, SK_FOLLOW_LAYER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Stick Point", 50, 50, 0, SK_STICK_POINT);
    SK_SLIDER("Reference Time (s)", 0, 36000, 0, 30, 0, PF_Precision_HUNDREDTHS, SK_REF_TIME);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Anchor On This Layer", 50, 50, 0, SK_ANCHOR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Follow", 3, STK_FOLLOW_POS,
                 "Position|Position + Rotation|Position + Rotation + Scale", SK_FOLLOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Motion From", 3, STK_MOTION_AUTO,
                 "Auto (Pixels + Layer Transform)|Pixels Only|Layer Transform Only", SK_MOTION);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Show Tracker", 0, 0, SK_SHOW);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Tracking", PF_ParamFlag_START_COLLAPSED, SK_T_TRACK);
    SK_SLIDER("Patch Size (Auto at 0)", 0, 400, 0, 200, 0, PF_Precision_INTEGER, SK_PATCH);
    SK_SLIDER("Search Range % (Auto at 0)", 0, 100, 0, 100, 0, PF_Precision_INTEGER, SK_SEARCH);
    SK_SLIDER("Snap To Detail %", 0, 200, 0, 100, 50, PF_Precision_INTEGER, SK_SNAP);
    SK_SLIDER("Confidence Threshold %", 0, 100, 20, 95, 60, PF_Precision_INTEGER, SK_CONF);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("When Lost", 3, STK_LOST_HOLD, "Hold Last Good|Fade Out|Keep Going", SK_LOST);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SK_T_TRACK_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Feel", 0, SK_T_FEEL);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Offset (drag from centre)", 50, 50, 0, SK_OFFSET);
    SK_SLIDER("Lag", 0, 100, 0, 100, 0, PF_Precision_INTEGER, SK_LAG);
    SK_SLIDER("Overshoot", 0, 100, 0, 100, 0, PF_Precision_INTEGER, SK_OVERSHOOT);
    SK_SLIDER("Smooth", 0, 100, 0, 100, 0, PF_Precision_INTEGER, SK_SMOOTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Held On", 3, 1, "1s|2s|3s", SK_HELD);
    SK_SLIDER("Rotate With Motion %", -100, 100, 0, 100, 0, PF_Precision_INTEGER, SK_ROT_MOTION);
    SK_SLIDER("Scale With Speed %", -100, 300, 0, 200, 0, PF_Precision_INTEGER, SK_SCALE_SPEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SK_T_FEEL_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Marker", PF_ParamFlag_START_COLLAPSED, SK_T_MARK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Marker", 4, STK_MARKER_DEFAULT, "None|Glow Ring|Spark|Crosshair", SK_MARKER);
    SK_SLIDER("Marker Size", 2, 1000, 5, 300, 60, PF_Precision_INTEGER, SK_MARK_SIZE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Marker Colour", 255, 190, 70, SK_MARK_COLOR);
    SK_SLIDER("Marker Opacity %", 0, 100, 0, 100, 100, PF_Precision_INTEGER, SK_MARK_OPACITY);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SK_T_MARK_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Picture", PF_ParamFlag_START_COLLAPSED, SK_T_OUT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Rotation", 0, SK_ROTATION);
    SK_SLIDER("Scale %", 1, 1000, 10, 300, 100, PF_Precision_TENTHS, SK_SCALE);
    SK_SLIDER("Stick Amount %", 0, 100, 0, 100, 100, PF_Precision_INTEGER, SK_AMOUNT);
    SK_SLIDER("Room To Travel", 0, 2000, 0, 1000, 300, PF_Precision_INTEGER, SK_ROOM);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(SK_T_OUT_END);

    out_data->num_params = SK_NUM_PARAMS;
    return PF_Err_NONE;
}

// --------------------------------------------------------------- AEGP ----
// x' = a x + c y + tx,  y' = b x + d y + ty
struct SkAff { double a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0; };

static bool affInvert(const SkAff& m, SkAff& o) {
    const double det = m.a * m.d - m.b * m.c;
    if (std::fabs(det) < 1e-12) return false;
    o.a = m.d / det;  o.b = -m.b / det;
    o.c = -m.c / det; o.d = m.a / det;
    o.tx = -(o.a * m.tx + o.c * m.ty);
    o.ty = -(o.b * m.tx + o.d * m.ty);
    return true;
}
static SkAff affMul(const SkAff& A, const SkAff& B) {   // A after B
    SkAff o;
    o.a = A.a * B.a + A.c * B.b;  o.b = A.b * B.a + A.d * B.b;
    o.c = A.a * B.c + A.c * B.d;  o.d = A.b * B.c + A.d * B.d;
    o.tx = A.a * B.tx + A.c * B.ty + A.tx;
    o.ty = A.b * B.tx + A.d * B.ty + A.ty;
    return o;
}

// The follow layer and this layer, as After Effects places them. Finds the
// layer the Follow Layer control points at (the control's stream holds a layer
// id) the way ZT_SakuraUltimate.cpp does. Every suite and every function
// pointer is checked: Premiere has none of them, and the browser host answers
// some suites with only a few functions filled in.
struct SkAegp {
    PF_InData* in = nullptr;
    SPBasicSuite* sp = nullptr;
    const AEGP_PFInterfaceSuite1* pfS = nullptr;
    const AEGP_LayerSuite9*       laS = nullptr;
    const AEGP_StreamSuite6*      stS = nullptr;
    const AEGP_EffectSuite4*      efS = nullptr;
    const AEGP_UtilitySuite6*     utS = nullptr;
    AEGP_LayerH self = nullptr, follow = nullptr;
    bool ok = false;

    SkAegp(PF_InData* in_data, int layerParam) : in(in_data) {
        if (!in_data || !in_data->pica_basicP || in_data->appl_id == ZT_APPID_PREMIERE) return;
        sp = in_data->pica_basicP;
        if (!sp->AcquireSuite || !sp->ReleaseSuite) { sp = nullptr; return; }
        if (sp->AcquireSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1,
                             reinterpret_cast<const void**>(&pfS)) != kSPNoError) pfS = nullptr;
        if (sp->AcquireSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion9,
                             reinterpret_cast<const void**>(&laS)) != kSPNoError) laS = nullptr;
        if (sp->AcquireSuite(kAEGPStreamSuite, kAEGPStreamSuiteVersion6,
                             reinterpret_cast<const void**>(&stS)) != kSPNoError) stS = nullptr;
        if (sp->AcquireSuite(kAEGPEffectSuite, kAEGPEffectSuiteVersion4,
                             reinterpret_cast<const void**>(&efS)) != kSPNoError) efS = nullptr;
        if (sp->AcquireSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6,
                             reinterpret_cast<const void**>(&utS)) != kSPNoError) utS = nullptr;
        if (!pfS || !laS || !stS || !efS || !utS) return;
        if (!pfS->AEGP_ConvertEffectToCompTime || !pfS->AEGP_GetEffectLayer ||
            !pfS->AEGP_GetNewEffectForEffect || !laS->AEGP_GetLayerParentComp ||
            !laS->AEGP_GetLayerFromLayerID || !laS->AEGP_GetLayerToWorldXform ||
            !stS->AEGP_GetNewEffectStreamByIndex || !stS->AEGP_GetNewStreamValue ||
            !stS->AEGP_DisposeStreamValue || !stS->AEGP_DisposeStream ||
            !efS->AEGP_DisposeEffect || !utS->AEGP_RegisterWithAEGP) return;

        // One registration for the life of the process (an id, not render state).
        static AEGP_PluginID sId = 0;
        static bool sFailed = false;
        if (!sId && !sFailed) {
            if (utS->AEGP_RegisterWithAEGP(nullptr, "ZT Stick", &sId) || !sId) sFailed = true;
        }
        if (sFailed || !sId) return;

        A_Time ct = { 0, 1 };
        AEGP_CompH comp = nullptr;
        AEGP_EffectRefH eff = nullptr;
        A_Err e = pfS->AEGP_ConvertEffectToCompTime(in_data->effect_ref, in_data->current_time,
                                                    in_data->time_scale, &ct);
        if (!e) e = pfS->AEGP_GetEffectLayer(in_data->effect_ref, &self);
        if (!e && self) e = laS->AEGP_GetLayerParentComp(self, &comp);
        if (!e) e = pfS->AEGP_GetNewEffectForEffect(sId, in_data->effect_ref, &eff);
        AEGP_LayerIDVal id = 0;
        if (!e && eff) {
            AEGP_StreamRefH sh = nullptr;
            if (!stS->AEGP_GetNewEffectStreamByIndex(sId, eff, layerParam, &sh) && sh) {
                AEGP_StreamValue2 sv;
                AEFX_CLR_STRUCT(sv);
                if (!stS->AEGP_GetNewStreamValue(sId, sh, AEGP_LTimeMode_CompTime, &ct, 0, &sv)) {
                    id = sv.val.layer_id;
                    stS->AEGP_DisposeStreamValue(&sv);
                }
                stS->AEGP_DisposeStream(sh);
            }
        }
        if (eff) efS->AEGP_DisposeEffect(eff);
        if (!e && self && comp && id != 0 &&
            !laS->AEGP_GetLayerFromLayerID(comp, id, &follow) && follow)
            ok = true;
    }

    ~SkAegp() {
        if (!sp) return;
        if (utS) sp->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
        if (efS) sp->ReleaseSuite(kAEGPEffectSuite, kAEGPEffectSuiteVersion4);
        if (stS) sp->ReleaseSuite(kAEGPStreamSuite, kAEGPStreamSuiteVersion6);
        if (laS) sp->ReleaseSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
        if (pfS) sp->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    }

    // Follow-layer point -> this layer's point (full resolution) at an effect time.
    bool followToSelf(A_long effTime, SkAff& out) const {
        if (!ok) return false;
        A_Time ct = { 0, 1 };
        if (pfS->AEGP_ConvertEffectToCompTime(in->effect_ref, effTime, in->time_scale, &ct)) return false;
        A_Matrix4 mf, ms;
        AEFX_CLR_STRUCT(mf);
        AEFX_CLR_STRUCT(ms);
        if (laS->AEGP_GetLayerToWorldXform(follow, &ct, &mf)) return false;
        if (laS->AEGP_GetLayerToWorldXform(self, &ct, &ms)) return false;
        SkAff F, S, Si;
        F.a = mf.mat[0][0]; F.b = mf.mat[0][1]; F.c = mf.mat[1][0]; F.d = mf.mat[1][1];
        F.tx = mf.mat[3][0]; F.ty = mf.mat[3][1];
        S.a = ms.mat[0][0]; S.b = ms.mat[0][1]; S.c = ms.mat[1][0]; S.d = ms.mat[1][1];
        S.tx = ms.mat[3][0]; S.ty = ms.mat[3][1];
        if (!affInvert(S, Si)) return false;
        out = affMul(Si, F);
        return true;
    }

    SkAegp(const SkAegp&) = delete;
    SkAegp& operator=(const SkAegp&) = delete;
};

// ---------------------------------------------------------------- host ----
struct SkHost : StkHost {
    PF_InData*   in_data = nullptr;
    int          layerParam = SK_INPUT;
    PF_LayerDef* nowLd = nullptr;        // the follow picture at the current time, if in hand
    int          nowFrame = 0;
    A_long       step = 1, rem = 0;
    PF_ParamDef  ck;
    bool         out = false;
    const SkAegp* xf = nullptr;
    bool         fixedXf = false;        // Pixels Only: placement as at the reference time
    int          refFrame = 0;
    float        ds = 1.0f;
    std::map<int, SkAff> cache;

    A_long timeOf(int frame) const { return (A_long)frame * step + rem; }

    bool fetch(int frame, Img& img) override {
        if (frame == nowFrame && nowLd && nowLd->data) { img.init(nowLd); return true; }
        AEFX_CLR_STRUCT(ck);
        if (PF_CHECKOUT_PARAM(in_data, layerParam, timeOf(frame), step,
                              in_data->time_scale, &ck) != PF_Err_NONE) return false;
        if (!ck.u.ld.data) { PF_CHECKIN_PARAM(in_data, &ck); return false; }
        img.init(&ck.u.ld);
        out = true;
        return true;
    }
    ~SkHost() override { release(); }
    void release() override {
        if (out) { PF_CHECKIN_PARAM(in_data, &ck); out = false; }
    }
    const SkAff& aff(int frame) {
        std::map<int, SkAff>::iterator it = cache.find(frame);
        if (it != cache.end()) return it->second;
        SkAff m;
        if (xf && xf->ok) xf->followToSelf(timeOf(frame), m);   // identity when it fails
        return cache[frame] = m;
    }
    void toSelf(int frame, float fx, float fy, float& sx, float& sy) override {
        if (!xf || !xf->ok) { sx = fx; sy = fy; return; }
        const SkAff& m = aff(fixedXf ? refFrame : frame);
        const double x = fx / ds, y = fy / ds;
        sx = (float)((m.a * x + m.c * y + m.tx) * ds);
        sy = (float)((m.b * x + m.d * y + m.ty) * ds);
    }
};

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[SK_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (src.w <= 0 || src.h <= 0 || !src.base) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);
        return PF_Err_NONE;
    }

    const float ds = dsx(in_data);
    const int ox = in_data->output_origin_x, oy = in_data->output_origin_y;

    // ---- the follow picture: the chosen layer, or this layer's own input ----
    // (cutAcquireLayer / cutReleaseLayers inside a scope object, so the layer is
    // checked back in on every path out of Render)
    CutLayerScope followScope(in_data, params, SK_FOLLOW_LAYER);
    PF_LayerDef* followLd = followScope.ld();
    const bool hasFollow = followScope.valid() && followLd->width > 0 && followLd->height > 0;
    const int fw = hasFollow ? followLd->width : src.w;
    const int fh = hasFollow ? followLd->height : src.h;
    const float big = (float)std::max(fw, fh);           // buffer pixels

    const int motion = params[SK_MOTION]->u.pd.value;
    SkAegp xf(hasFollow ? in_data : nullptr, SK_FOLLOW_LAYER);

    // ---- frames ----
    const A_long step = in_data->time_step > 0 ? in_data->time_step : 1;
    const A_long nowF = (A_long)std::floor((double)in_data->current_time / (double)step);
    const double refSec = (double)slider(params, SK_REF_TIME);
    const int refFrame = (int)std::floor(refSec * (double)in_data->time_scale / (double)step + 0.5);

    SkHost host;
    host.in_data = in_data;
    host.layerParam = hasFollow ? (int)SK_FOLLOW_LAYER : (int)SK_INPUT;
    host.nowLd = hasFollow ? followLd : &params[SK_INPUT]->u.ld;
    host.nowFrame = (int)nowF;
    host.step = step;
    host.rem = in_data->current_time - nowF * step;
    host.xf = xf.ok ? &xf : nullptr;
    host.fixedXf = motion == STK_MOTION_PIXELS;
    host.refFrame = refFrame;
    host.ds = ds > 0.0f ? ds : 1.0f;

    // ---- controls ----
    StickParams P;
    P.heldOn = params[SK_HELD]->u.pd.value;
    P.follow = params[SK_FOLLOW]->u.pd.value;
    P.lost   = params[SK_LOST]->u.pd.value;
    P.pixels = motion != STK_MOTION_XFORM;
    const float patchUser = slider(params, SK_PATCH);
    P.patch = patchUser >= 1.0f ? patchUser * ds : clampf(0.045f * big, 16.0f, 200.0f);
    const float searchUser = slider(params, SK_SEARCH);
    P.range = (searchUser >= 1.0f ? searchUser * 0.01f : 0.25f) * big;
    P.snap = slider(params, SK_SNAP) * 0.01f * P.patch;
    P.confThr = slider(params, SK_CONF) * 0.01f;
    P.lag = slider(params, SK_LAG) * 0.01f;
    P.overshoot = slider(params, SK_OVERSHOOT) * 0.01f;
    P.smooth = slider(params, SK_SMOOTH) * 0.01f;
    P.rotMotion = slider(params, SK_ROT_MOTION) * 0.01f;
    P.scaleSpeed = slider(params, SK_SCALE_SPEED) * 0.01f;
    P.refSpeed = 0.03f * (float)std::max(src.w, src.h);
    P.amount = slider(params, SK_AMOUNT) * 0.01f;

    // The Stick Point is clicked in THIS layer's space. Carry it onto the follow
    // layer as the two layers sat at the reference time.
    float stX = (float)FIX_2_FLOAT(params[SK_STICK_POINT]->u.td.x_value);
    float stY = (float)FIX_2_FLOAT(params[SK_STICK_POINT]->u.td.y_value);
    if (host.xf) {
        SkAff inv;
        if (affInvert(host.aff(refFrame), inv)) {
            const double x = stX / host.ds, y = stY / host.ds;
            stX = (float)((inv.a * x + inv.c * y + inv.tx) * host.ds);
            stY = (float)((inv.b * x + inv.d * y + inv.ty) * host.ds);
        }
    }
    P.stickX = stX; P.stickY = stY;

    StkResult res;
    stkSolve(P, host, (int)nowF, refFrame, res);
    host.release();

    // ---- the picture ----
    StkFrame F;
    F.movePicture = hasFollow;
    F.ax = (float)FIX_2_FLOAT(params[SK_ANCHOR]->u.td.x_value);
    F.ay = (float)FIX_2_FLOAT(params[SK_ANCHOR]->u.td.y_value);
    const float offX = (float)FIX_2_FLOAT(params[SK_OFFSET]->u.td.x_value) - 0.5f * (float)src.w;
    const float offY = (float)FIX_2_FLOAT(params[SK_OFFSET]->u.td.y_value) - 0.5f * (float)src.h;
    F.tx = res.x + offX;
    F.ty = res.y + offY;
    F.ang = res.ang + (float)FIX_2_FLOAT(params[SK_ROTATION]->u.ad.value) * kPI / 180.0f;
    F.scl = res.scl * slider(params, SK_SCALE) * 0.01f;
    F.opacity = res.opacity;
    F.marker.type = params[SK_MARKER]->u.pd.value;
    F.marker.size = slider(params, SK_MARK_SIZE) * ds;
    const PF_Pixel mc = params[SK_MARK_COLOR]->u.cd.value;
    F.marker.r = mc.red / 255.0f; F.marker.g = mc.green / 255.0f; F.marker.b = mc.blue / 255.0f;
    F.marker.opacity = slider(params, SK_MARK_OPACITY) * 0.01f;
    F.marker.time = in_data->time_scale ? (float)((double)in_data->current_time / (double)in_data->time_scale) : 0.0f;
    F.marker.ang = F.ang;
    F.markScale = res.scl;
    F.showTracker = params[SK_SHOW]->u.bd.value != 0;
    F.ds = ds;
    F.res = res;
    F.confThr = P.confThr;

    stkRender(src, dst, ox, oy, F);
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
            case PF_Cmd_FRAME_SETUP:  err = FrameSetup(in_data, out_data, params, output); break;
            case PF_Cmd_RENDER:       err = Render(in_data, out_data, params, output); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
