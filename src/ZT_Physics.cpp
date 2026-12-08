/*
 * ZT Physics - bone-chain follow-through physics for any cutout layer.
 *
 * Drop it on a hair strand, ponytail, tail, ribbon, scarf, cape strip, earring,
 * antenna, ear, or a whole fringe of separate locks. With no setup it finds each
 * separate shape in the alpha, lays a bone chain along it from root to tip, and
 * the artwork then lags, overshoots and settles when the layer moves (its own
 * keyframes, its parent, a null), on top of an idle sway / wind wave.
 *
 * WHY it is built this way: follow-through is a simulation, and After Effects
 * must be able to render any frame in any order. So nothing is stored between
 * frames. Every render re-simulates the chains from rest over a settle window
 * of past frames, reading the layer's real world transform (and the Driver
 * Point) at each of them. The pose is a pure function of the timeline: scrubbing
 * backwards, RAM previews and farm renders all match.
 *
 * The rig, the solver, the skinning and the bone overlay all live in
 * ZTFX_Physics.h (shared with tests/physics_preview.cpp). This file only reads
 * parameters and the motion history.
 */

#include "ZTFX_Common.h"
#include "ZTFX_Physics.h"
#include "ZTFX_WalkFollow.h"
#include "ZTFX_Cutout.h"
#include "AE_GeneralPlug.h"   // AEGP suites: the layer's own transform over time, and its masks
#include <memory>
#include <mutex>              // std::call_once for the one-time AEGP registration
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include "ZTFX_License.h"

// Content fingerprint of a checked-out frame (a sparse sample of its pixels).
// History frames are checked back in at once and After Effects reuses that
// memory for the next checkout, so a buffer ADDRESS says nothing about which
// picture is in it - only the pixels do.
static unsigned long long ztpFrameHash(const PF_LayerDef& ld) {
    unsigned long long h = 1469598103934665603ULL ^ (unsigned long long)ld.width ^ ((unsigned long long)ld.height << 20);
    if (!ld.data || ld.width <= 0 || ld.height <= 0) return h;
    const int sx = ld.width > 96 ? ld.width / 96 : 1, sy = ld.height > 96 ? ld.height / 96 : 1;
    for (int y = sy / 2; y < ld.height; y += sy) {
        const PF_Pixel* row = reinterpret_cast<const PF_Pixel*>(reinterpret_cast<const char*>(ld.data) + (size_t)y * ld.rowbytes);
        for (int x = sx / 2; x < ld.width; x += sx) {
            const PF_Pixel& p = row[x];
            h ^= (unsigned long long)p.alpha | ((unsigned long long)p.red << 8) | ((unsigned long long)p.green << 16) | ((unsigned long long)p.blue << 24);
            h *= 1099511628211ULL;
        }
    }
    return h;
}

// Static-artwork probe (2026-12-01 speed-up). Each past-frame checkout makes
// After Effects render the whole upstream stack at that time, and the default
// Motion Source (Auto) asks for Artwork History (24) of them every frame. For
// the most common setup - a still drawing moved by its layer transform - every
// one of those pictures equals the current one, and the full loop then finds
// no artwork motion at all. So look at three of them first (the newest, the
// middle and the oldest): when all three are the current picture, the artwork
// is treated as still and the other checkouts are skipped. If any probe differs
// or cannot be read, the full loop runs exactly as before.
// Diagnostics: set the environment variable ZT_PHYS_DEBUG to a file path and
// every render appends one line there. Unset (the normal case) costs nothing.
static const char* ztpDbgPath() {
    static const char* p = std::getenv("ZT_PHYS_DEBUG");
    return (p && *p) ? p : nullptr;
}
static void ztpDbg(const char* fmt, ...) {
    const char* path = ztpDbgPath();
    if (!path) return;
    FILE* f = std::fopen(path, "a");
    if (!f) return;
    va_list ap; va_start(ap, fmt); std::vfprintf(f, fmt, ap); va_end(ap);
    std::fputc(10, f); std::fclose(f);
}

static unsigned long long ztpImgHash(const ztfx::Img& m) {
    PF_LayerDef ld; AEFX_CLR_STRUCT(ld);
    ld.data = m.base; ld.width = m.w; ld.height = m.h; ld.rowbytes = m.rowbytes;
    return ztpFrameHash(ld);
}

static AEGP_PluginID ztpPluginID(const AEGP_UtilitySuite6* utS);

/*
 * PAST FRAMES WITH THE EFFECTS ABOVE (2026-12-01). PF_CHECKOUT_PARAM of a
 * classic effect's own input at another time returns the RAW layer: no Puppet,
 * no ZT Walk Cycle, nothing above this effect. So a walk cycle on the same
 * layer was invisible to the artwork history. AEGP_NewFromUpstreamOfEffect
 * renders the layer at any time with exactly the effects before this one (the
 * SDK says the synchronous render works normally on a render thread). The
 * result covers the layer's nominal bounds, so it is pasted at the input's
 * source origin into an input-sized buffer and lines up with the current
 * frame even when an effect above expands the layer. Any failure falls back to
 * the old checkout, so other hosts behave exactly as before.
 */
// True while the current thread renders through SmartRender.
static thread_local bool gSmartPass = false;

struct ZtpPastFrames {
    PF_InData* in = nullptr;
    int w = 0, h = 0, ox = 0, oy = 0;
    SPBasicSuite* bas = nullptr;
    const AEGP_PFInterfaceSuite1* pfS = nullptr;
    const AEGP_UtilitySuite6* utS = nullptr;
    const AEGP_EffectSuite5* efS = nullptr;
    const AEGP_LayerRenderOptionsSuite2* roS = nullptr;
    const AEGP_RenderSuite5* rS = nullptr;
    const AEGP_WorldSuite3* wS = nullptr;
    AEGP_EffectRefH effH = nullptr;
    AEGP_LayerRenderOptionsH opt = nullptr;
    bool upstream = false;
    std::vector<PF_Pixel> buf;
    PF_ParamDef ck;
    bool held = false;
    const ztfx::Img* fill = nullptr;   // the current input: fills what the render left out
    bool noClassic = false;            // Smart render: PF_CHECKOUT_PARAM of a layer is not allowed

    ZtpPastFrames(PF_InData* in_, int w_, int h_) : in(in_), w(w_), h(h_) {
        AEFX_CLR_STRUCT(ck);
        if (!in || w <= 0 || h <= 0 || !in->pica_basicP || in->appl_id == ZT_APPID_PREMIERE) return;
        bas = in->pica_basicP;
        if (!bas->AcquireSuite || !bas->ReleaseSuite) { bas = nullptr; return; }
        auto get = [&](const char* name, int ver, const void** out) {
            if (bas->AcquireSuite(name, ver, out) != kSPNoError || !*out) *out = nullptr;
        };
        get(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1, reinterpret_cast<const void**>(&pfS));
        get(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, reinterpret_cast<const void**>(&utS));
        get(kAEGPEffectSuite, kAEGPEffectSuiteVersion5, reinterpret_cast<const void**>(&efS));
        get(kAEGPLayerRenderOptionsSuite, kAEGPLayerRenderOptionsSuiteVersion2, reinterpret_cast<const void**>(&roS));
        get(kAEGPRenderSuite, kAEGPRenderSuiteVersion5, reinterpret_cast<const void**>(&rS));
        get(kAEGPWorldSuite, kAEGPWorldSuiteVersion3, reinterpret_cast<const void**>(&wS));
        if (!pfS || !utS || !efS || !roS || !rS || !wS || !pfS->AEGP_GetNewEffectForEffect ||
            !efS->AEGP_DisposeEffect || !roS->AEGP_NewFromUpstreamOfEffect || !roS->AEGP_Dispose ||
            !roS->AEGP_SetTime || !roS->AEGP_SetTimeStep || !roS->AEGP_SetWorldType ||
            !roS->AEGP_SetDownsampleFactor || !rS->AEGP_RenderAndCheckoutLayerFrame ||
            !rS->AEGP_GetReceiptWorld || !rS->AEGP_CheckinFrame || !wS->AEGP_GetSize ||
            !wS->AEGP_GetRowBytes || !wS->AEGP_GetBaseAddr8) return;
        const AEGP_PluginID pid = ztpPluginID(utS);
        if (pid == 0L) return;
        if (pfS->AEGP_GetNewEffectForEffect(pid, in->effect_ref, &effH) != A_Err_NONE || !effH) { effH = nullptr; return; }
        if (roS->AEGP_NewFromUpstreamOfEffect(pid, effH, &opt) != A_Err_NONE || !opt) { opt = nullptr; return; }
        const A_short fx = (A_short)std::max(1L, in->downsample_x.num ? (long)((in->downsample_x.den + in->downsample_x.num / 2) / in->downsample_x.num) : 1L);
        const A_short fy = (A_short)std::max(1L, in->downsample_y.num ? (long)((in->downsample_y.den + in->downsample_y.num / 2) / in->downsample_y.num) : 1L);
        if (roS->AEGP_SetWorldType(opt, AEGP_WorldType_8) != A_Err_NONE) return;
        roS->AEGP_SetDownsampleFactor(opt, fx, fy);
        ox = (int)in->pre_effect_source_origin_x;
        oy = (int)in->pre_effect_source_origin_y;
        upstream = true;
    }
    ~ZtpPastFrames() {
        release();
        if (opt && roS) roS->AEGP_Dispose(opt);
        if (effH && efS) efS->AEGP_DisposeEffect(effH);
        if (bas) {
            if (wS) bas->ReleaseSuite(kAEGPWorldSuite, kAEGPWorldSuiteVersion3);
            if (rS) bas->ReleaseSuite(kAEGPRenderSuite, kAEGPRenderSuiteVersion5);
            if (roS) bas->ReleaseSuite(kAEGPLayerRenderOptionsSuite, kAEGPLayerRenderOptionsSuiteVersion2);
            if (efS) bas->ReleaseSuite(kAEGPEffectSuite, kAEGPEffectSuiteVersion5);
            if (utS) bas->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
            if (pfS) bas->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
        }
    }
    ZtpPastFrames(const ZtpPastFrames&) = delete;
    ZtpPastFrames& operator=(const ZtpPastFrames&) = delete;

    void release() { if (held) { PF_CHECKIN_PARAM(in, &ck); held = false; } }

    bool renderUpstream(A_long t, A_long step) {
        A_Time tt; tt.value = t; tt.scale = in->time_scale;
        A_Time ts; ts.value = step; ts.scale = in->time_scale;
        if (roS->AEGP_SetTime(opt, tt) != A_Err_NONE || roS->AEGP_SetTimeStep(opt, ts) != A_Err_NONE) return false;
        AEGP_FrameReceiptH rc = nullptr;
        if (rS->AEGP_RenderAndCheckoutLayerFrame(opt, nullptr, nullptr, &rc) != A_Err_NONE || !rc) return false;
        AEGP_WorldH wh = nullptr; A_long ww = 0, wh_ = 0; A_u_long rb = 0; PF_Pixel8* base = nullptr;
        const bool ok = rS->AEGP_GetReceiptWorld(rc, &wh) == A_Err_NONE && wh &&
                        wS->AEGP_GetSize(wh, &ww, &wh_) == A_Err_NONE &&
                        wS->AEGP_GetRowBytes(wh, &rb) == A_Err_NONE &&
                        wS->AEGP_GetBaseAddr8(wh, &base) == A_Err_NONE && base && ww > 0 && wh_ > 0;
        if (ok) {
            // AE renders only the part of the layer that is visible in the comp
            // (a layer swung half off screen comes back cropped), so place the
            // picture by its rendered region, and fill what was left out with
            // the current input: off-screen parts then read as "unchanged"
            // instead of "vanished", which would look like artwork motion.
            A_LRect rr; rr.left = 0; rr.top = 0; rr.right = ww; rr.bottom = wh_;
            if (rS->AEGP_GetRenderedRegion) {
                A_LRect q;
                if (rS->AEGP_GetRenderedRegion(rc, &q) == A_Err_NONE && q.right - q.left == ww && q.bottom - q.top == wh_) rr = q;
            }
            if (fill && fill->base && fill->w == w && fill->h == h) {
                buf.resize((size_t)w * h);
                for (int y = 0; y < h; ++y) std::memcpy(buf.data() + (size_t)y * w, fill->row(y), (size_t)w * sizeof(PF_Pixel));
            } else {
                buf.assign((size_t)w * h, PF_Pixel{ 0, 0, 0, 0 });
            }
            const int px0 = (int)rr.left + ox, py0 = (int)rr.top + oy;
            for (int y = 0; y < (int)wh_; ++y) {
                const int dy = y + py0;
                if (dy < 0 || dy >= h) continue;
                const PF_Pixel* sr = reinterpret_cast<const PF_Pixel*>(reinterpret_cast<const char*>(base) + (size_t)y * rb);
                PF_Pixel* dr = buf.data() + (size_t)dy * w;
                const int x0 = std::max(0, -px0), x1 = std::min((int)ww, w - px0);
                if (x1 > x0) std::memcpy(dr + x0 + px0, sr + x0, (size_t)(x1 - x0) * sizeof(PF_Pixel));
            }
            lastL = (int)rr.left; lastT = (int)rr.top;
        }
        rS->AEGP_CheckinFrame(rc);
        lastW = (int)ww; lastH = (int)wh_;
        return ok;
    }
    int lastW = 0, lastH = 0, lastL = 0, lastT = 0;

    // The input at time t (effects above included when possible), sized like the input.
    bool get(A_long t, A_long step, ztfx::Img& out) {
        release();
        if (upstream && renderUpstream(t, step)) {
            out.base = buf.data(); out.w = w; out.h = h; out.rowbytes = w * (int)sizeof(PF_Pixel);
            return true;
        }
        if (noClassic) return false;
        AEFX_CLR_STRUCT(ck);
        if (PF_CHECKOUT_PARAM(in, 0 /* the input layer */, t, step, in->time_scale, &ck) != PF_Err_NONE) return false;
        held = true;
        if (!ck.u.ld.data) return false;
        out.init(&ck.u.ld);
        return true;
    }
};

static bool ztpArtStill(ZtpPastFrames& pf, A_long evalTime, A_long tStep,
                        int A, int w, int h, unsigned long long nowHash) {
    const int probes[3] = { 1, (A + 1) / 2, A };
    for (int i = 0; i < 3; ++i) {
        if (i > 0 && probes[i] == probes[i - 1]) continue;
        const A_long tk = evalTime - (A_long)probes[i] * tStep;
        ztfx::Img m;
        const bool same = pf.get(tk, tStep, m) && m.w == w && m.h == h && ztpImgHash(m) == nowHash;
        pf.release();
        if (!same) return false;
    }
    return true;
}

using namespace ztfx;
using namespace ztphys;

#define MAJOR_VERSION 1
#define MINOR_VERSION 0
#define BUG_VERSION   0
#define STAGE_VERSION PF_Stage_DEVELOP
#define BUILD_VERSION 6

// Motion Source popup (1-based)
enum { PHM_AUTO = 1, PHM_LAYER, PHM_ARTWORK, PHM_DRIVER, PHM_ALL };

/*
 * The two "moves by itself" defaults. In After Effects a freshly applied
 * effect must leave the layer exactly as it was, so both are off. The browser
 * live preview has nothing animating the layer, so there (and only there) the
 * built-in Preview Motion and a gentle sway are on by default; otherwise the
 * page would open on a still picture. Nothing else differs between the builds.
 */
#ifdef __EMSCRIPTEN__
#define ZTP_DEFAULT_PREVIEW_MOTION PH_PV_SIDE
#define ZTP_DEFAULT_SWAY_DEG       6
#else
#define ZTP_DEFAULT_PREVIEW_MOTION PH_PV_NONE
#define ZTP_DEFAULT_SWAY_DEG       0
#endif

/*
 * Param INDICES (the order in Effect Controls) and DISK IDs are two different
 * things here, on purpose.
 *
 * After Effects matches a saved project's values to params by each param's
 * ID (uu.id, the last argument of every PF_ADD_* macro), not by its position:
 * "You can re-order parameters in future versions of your plug-in and not
 * cause users to re-apply your effect, if you maintain the parameter's ID
 * across versions" (AE SDK, PF_ParamDef). v2 shipped with ID == index for all
 * 134 params. v2.1 puts the "Edit Rig" button FIRST, so everything below it
 * moves down one index, while every shipped param keeps its v2 ID:
 *
 *     index 1           Edit Rig button      disk ID 135 (new)
 *     index i, 2..135   the v2 params        disk ID i - 1 (unchanged)
 *
 * The enum below is the INDEX (what params[] is addressed by). PX_ID() turns
 * an index into its disk ID and is the only thing ParamsSetup passes to AE.
 * Never renumber a disk ID. New params: append at the end of the enum with
 * the next free ID (136, 137, ...) - see PX_ID.
 */
enum {
    PX_INPUT = 0,
    PX_EDIT_RIG,                 // disk ID 135
    PX_PRESET,                   // disk ID 1
    PX_AMOUNT,                   // disk ID 2
    PX_T_PHYS,                   // disk ID 27
    PX_INERTIA,                  // disk ID 28
    PX_STRENGTH,                 // disk ID 29
    PX_SHAPE_HOLD,               // disk ID 30
    PX_DAMPING,                  // disk ID 31
    PX_MASS,                     // disk ID 32
    PX_TIP_WEIGHT,               // disk ID 33
    PX_TIP_LOOSE,                // disk ID 34
    PX_FALLOFF_CURVE,            // disk ID 35
    PX_STRETCH,                  // disk ID 36
    PX_BEND_LIMIT,               // disk ID 37
    PX_GRAVITY,                  // disk ID 38
    PX_GRAVITY_DIR,              // disk ID 39
    PX_WINDOW,                   // disk ID 40
    PX_HOLD,                     // disk ID 41
    PX_STAGGER,                  // disk ID 42
    PX_VARIATION,                // disk ID 43
    PX_SEED,                     // disk ID 44
    PX_T_PHYS_END,               // disk ID 45
    PX_T_WIND,                   // disk ID 66
    PX_WIND_DIR,                 // disk ID 67
    PX_WIND_FORCE,               // disk ID 68
    PX_WIND_LAYER,               // disk ID 203
    PX_GUST,                     // disk ID 69
    PX_GUST_SPEED,               // disk ID 70
    PX_GUST_TRAVEL,              // disk ID 71
    PX_WIND_SWIRL,               // disk ID 187
    PX_AIR_DRAG,                 // disk ID 186
    PX_T_WIND_END,               // disk ID 72
    PX_T_COLLIDE,                // disk ID 73
    PX_COLLIDE_LAYER,            // disk ID 192
    PX_COLLIDE_MARGIN,           // disk ID 193
    PX_COLLIDE,                  // disk ID 74
    PX_COL_CENTRE,               // disk ID 75
    PX_COL_LAYER,                // disk ID 202
    PX_COL_RADIUS,               // disk ID 76
    PX_FLOOR,                    // disk ID 188
    PX_FLOOR_POINT,              // disk ID 189
    PX_FLOOR_LAYER,              // disk ID 201
    PX_FLOOR_ANGLE,              // disk ID 190
    PX_FLOOR_BOUNCE,             // disk ID 191
    PX_T_COLLIDE_END,            // disk ID 77
    PX_T_SWAY,                   // disk ID 57
    PX_SW_STRENGTH,              // disk ID 58
    PX_SW_BEND,                  // disk ID 59
    PX_SW_TIP_BOOST,             // disk ID 60
    PX_SW_SPEED,                 // disk ID 61
    PX_SW_LAG,                   // disk ID 62
    PX_SW_CURL,                  // disk ID 63
    PX_SW_PHASE_VAR,             // disk ID 64
    PX_TARGET,                   // disk ID 194
    PX_TARGET_POINT,             // disk ID 195
    PX_TARGET_LAYER,             // disk ID 200
    PX_TARGET_STRENGTH,          // disk ID 196
    PX_T_SWAY_END,               // disk ID 65
    PX_T_MOTION,                 // disk ID 46
    PX_MOTION_SRC,               // disk ID 47
    PX_MOTION_SCALE,             // disk ID 49
    PX_ROT_RESP,                 // disk ID 50
    PX_DRIVER,                   // disk ID 48
    PX_DRIVER_LAYER,             // disk ID 204
    PX_CONTROLLER,               // disk ID 162
    PX_CONTROLLER_MIX,           // disk ID 163
    PX_SETTINGS_FROM,            // disk ID 165
    PX_FOLLOW_OUTER,             // disk ID 158
    PX_OUTER_USE,                // disk ID 164
    PX_MOTION_DELAY,             // disk ID 159
    PX_ART_HISTORY,              // disk ID 98
    PX_ART_SMOOTH,               // disk ID 99
    PX_T_MOTION_END,             // disk ID 51
    PX_T_HITS,                   // disk ID 168
    PX_KICK,                     // disk ID 169
    PX_KICK_DIR,                 // disk ID 170
    PX_HIT_SHAPE,                // disk ID 206
    PX_KICK_STRENGTH,            // disk ID 171
    PX_HIT_START,                // disk ID 207
    PX_MARKER_KICKS,             // disk ID 172
    PX_MARKER_STRENGTH,          // disk ID 173
    PX_MARKER_LAYER,             // disk ID 205
    PX_AUDIO_LAYER,              // disk ID 174
    PX_AUDIO_BOUNCE,             // disk ID 175
    PX_AUDIO_MODE,               // disk ID 176
    PX_AUDIO_SENS,               // disk ID 177
    PX_WALK_BOUNCE,              // disk ID 166
    PX_T_HITS_END,               // disk ID 178
    PX_T_TIMING,                 // disk ID 179
    PX_CUT_SAFE,                 // disk ID 180
    PX_FREEZE,                   // disk ID 181
    PX_RELEASE,                  // disk ID 182
    PX_SIM_SPEED,                // disk ID 183
    PX_EASE_IN,                  // disk ID 208
    PX_FAST_DRAFT,               // disk ID 209
    PX_T_TIMING_END,             // disk ID 184
    PX_T_PREVIEW,                // disk ID 52
    PX_PV_MODE,                  // disk ID 53
    PX_PV_AMOUNT,                // disk ID 54
    PX_PV_SPEED,                 // disk ID 55
    PX_PV_LOOP,                  // disk ID 137
    PX_PV_LOOP_LEN,              // disk ID 138
    PX_PV_START,                 // disk ID 139
    PX_PRESET_SPACE,             // disk ID 151
    PX_T_PREVIEW_END,            // disk ID 56
    PX_T_CHAINS,                 // disk ID 3
    PX_SETUP,                    // disk ID 4
    PX_MAX_CHAINS,               // disk ID 5
    PX_BONES,                    // disk ID 6
    PX_ROOT_SIDE,                // disk ID 7
    PX_ROOT_POINT,               // disk ID 8
    PX_ALPHA_THRESH,             // disk ID 9
    PX_MIN_SHAPE,                // disk ID 10
    PX_ROOT_DEPTH,               // disk ID 11
    PX_ANCHOR_FEATHER,           // disk ID 154
    PX_ANCHOR_FADE,              // disk ID 155
    PX_HANDLE_FALLOFF,           // disk ID 127
    PX_HANDLE_REACH,             // disk ID 128
    PX_PIN_SOFT,                 // disk ID 129
    PX_T_CHAINS_END,             // disk ID 12
    PX_T_MANUAL,                 // disk ID 13
    PX_M1_ON,                    // disk ID 14
    PX_M1_ROOT,                  // disk ID 15
    PX_M1_TIP,                   // disk ID 16
    PX_M2_ON,                    // disk ID 17
    PX_M2_ROOT,                  // disk ID 18
    PX_M2_TIP,                   // disk ID 19
    PX_M3_ON,                    // disk ID 20
    PX_M3_ROOT,                  // disk ID 21
    PX_M3_TIP,                   // disk ID 22
    PX_M4_ON,                    // disk ID 23
    PX_M4_ROOT,                  // disk ID 24
    PX_M4_TIP,                   // disk ID 25
    PX_T_MANUAL_END,             // disk ID 26
    PX_T_ROUND,                  // disk ID 101
    PX_BODY_TYPE,                // disk ID 102
    PX_ROUND_RATIO,              // disk ID 103
    PX_ROUND_AMOUNT,             // disk ID 104
    PX_BULGE,                    // disk ID 105
    PX_PROFILE,                  // disk ID 106
    PX_CORE_SIZE,                // disk ID 107
    PX_SQUASH,                   // disk ID 108
    PX_KEEP_VOLUME,              // disk ID 109
    PX_WOBBLE,                   // disk ID 110
    PX_RIM_HOLD,                 // disk ID 132
    PX_SKIRT,                    // disk ID 133
    PX_RB1_ON,                   // disk ID 113
    PX_RB1_CENTRE,               // disk ID 114
    PX_RB1_RADIUS,               // disk ID 115
    PX_RB2_ON,                   // disk ID 116
    PX_RB2_CENTRE,               // disk ID 117
    PX_RB2_RADIUS,               // disk ID 118
    PX_RB3_ON,                   // disk ID 119
    PX_RB3_CENTRE,               // disk ID 120
    PX_RB3_RADIUS,               // disk ID 121
    PX_RB4_ON,                   // disk ID 122
    PX_RB4_CENTRE,               // disk ID 123
    PX_RB4_RADIUS,               // disk ID 124
    PX_T_ROUND_END,              // disk ID 111
    PX_T_ATTACH,                 // disk ID 141
    PX_PART,                     // disk ID 142
    PX_SOCKET,                   // disk ID 143
    PX_PIVOT_X,                  // disk ID 144
    PX_PIVOT_Y,                  // disk ID 145
    PX_PART_SCALE,               // disk ID 146
    PX_PART_ROTATE,              // disk ID 147
    PX_PART_FRONT,               // disk ID 148
    PX_T_ATTACH_END,             // disk ID 149
    PX_T_DEFORM,                 // disk ID 78
    PX_INFLUENCE,                // disk ID 79
    PX_RADIUS,                   // disk ID 80
    PX_RAD_FALLOFF,              // disk ID 81
    PX_ROOT_BLEND,               // disk ID 82
    PX_VOLUME,                   // disk ID 83
    PX_FEATHER,                  // disk ID 84
    PX_MESH,                     // disk ID 85
    PX_EXPAND,                   // disk ID 86
    PX_T_DEFORM_END,             // disk ID 87
    PX_T_OUTPUT,                 // disk ID 88
    PX_SHOW_BONES,               // disk ID 89
    PX_BONE_COLOUR,              // disk ID 90
    PX_BONE_SIZE,                // disk ID 91
    PX_BONE_OPACITY,             // disk ID 92
    PX_DIM_ART,                  // disk ID 93
    PX_COMPOSITE,                // disk ID 94
    PX_MIX,                      // disk ID 95
    PX_T_OUTPUT_END,             // disk ID 96
    PX_T_ADVANCED,               // disk ID 198
    PX_GRAPH,                    // disk ID 150
    PX_RIG_REVISION,             // disk ID 152
    PX_T_ADVANCED_END,           // disk ID 199
    PX_T_FORCES2,                // disk ID 185
    PX_T_FORCES2_END,            // disk ID 197
    PX_T_LINK,                   // disk ID 157
    PX_T_LINK_END,               // disk ID 160
    PX_T_CTRL,                   // disk ID 161
    PX_T_CTRL_END,               // disk ID 167
    PX_T_ARTWORK,                // disk ID 97
    PX_T_ARTWORK_END,            // disk ID 100
    PX_T_LOOP,                   // disk ID 136
    PX_T_LOOP_END,               // disk ID 140
    PX_T_ANCHOR,                 // disk ID 153
    PX_T_ANCHOR_END,             // disk ID 156
    PX_T_HANDLES,                // disk ID 126
    PX_T_HANDLES_END,            // disk ID 130
    PX_T_RIM,                    // disk ID 131
    PX_T_RIM_END,                // disk ID 134
    PX_T_RBM,                    // disk ID 112
    PX_T_RBM_END,                // disk ID 125
    PX_NUM_PARAMS
};

// index -> disk ID. Since 2026-12-01 the Effect Controls are grouped by job
// (forces, motion, rig, output) and the order no longer matches the IDs, so
// the IDs are a frozen table: a saved project matches params by these.
#define PX_EDIT_RIG_ID 135
static constexpr A_long kPxDiskId[PX_NUM_PARAMS] = {
    0 /* PX_INPUT */,
    135 /* PX_EDIT_RIG */,
    1 /* PX_PRESET */,
    2 /* PX_AMOUNT */,
    27 /* PX_T_PHYS */,
    28 /* PX_INERTIA */,
    29 /* PX_STRENGTH */,
    30 /* PX_SHAPE_HOLD */,
    31 /* PX_DAMPING */,
    32 /* PX_MASS */,
    33 /* PX_TIP_WEIGHT */,
    34 /* PX_TIP_LOOSE */,
    35 /* PX_FALLOFF_CURVE */,
    36 /* PX_STRETCH */,
    37 /* PX_BEND_LIMIT */,
    38 /* PX_GRAVITY */,
    39 /* PX_GRAVITY_DIR */,
    40 /* PX_WINDOW */,
    41 /* PX_HOLD */,
    42 /* PX_STAGGER */,
    43 /* PX_VARIATION */,
    44 /* PX_SEED */,
    45 /* PX_T_PHYS_END */,
    66 /* PX_T_WIND */,
    67 /* PX_WIND_DIR */,
    68 /* PX_WIND_FORCE */,
    203 /* PX_WIND_LAYER */,
    69 /* PX_GUST */,
    70 /* PX_GUST_SPEED */,
    71 /* PX_GUST_TRAVEL */,
    187 /* PX_WIND_SWIRL */,
    186 /* PX_AIR_DRAG */,
    72 /* PX_T_WIND_END */,
    73 /* PX_T_COLLIDE */,
    192 /* PX_COLLIDE_LAYER */,
    193 /* PX_COLLIDE_MARGIN */,
    74 /* PX_COLLIDE */,
    75 /* PX_COL_CENTRE */,
    202 /* PX_COL_LAYER */,
    76 /* PX_COL_RADIUS */,
    188 /* PX_FLOOR */,
    189 /* PX_FLOOR_POINT */,
    201 /* PX_FLOOR_LAYER */,
    190 /* PX_FLOOR_ANGLE */,
    191 /* PX_FLOOR_BOUNCE */,
    77 /* PX_T_COLLIDE_END */,
    57 /* PX_T_SWAY */,
    58 /* PX_SW_STRENGTH */,
    59 /* PX_SW_BEND */,
    60 /* PX_SW_TIP_BOOST */,
    61 /* PX_SW_SPEED */,
    62 /* PX_SW_LAG */,
    63 /* PX_SW_CURL */,
    64 /* PX_SW_PHASE_VAR */,
    194 /* PX_TARGET */,
    195 /* PX_TARGET_POINT */,
    200 /* PX_TARGET_LAYER */,
    196 /* PX_TARGET_STRENGTH */,
    65 /* PX_T_SWAY_END */,
    46 /* PX_T_MOTION */,
    47 /* PX_MOTION_SRC */,
    49 /* PX_MOTION_SCALE */,
    50 /* PX_ROT_RESP */,
    48 /* PX_DRIVER */,
    204 /* PX_DRIVER_LAYER */,
    162 /* PX_CONTROLLER */,
    163 /* PX_CONTROLLER_MIX */,
    165 /* PX_SETTINGS_FROM */,
    158 /* PX_FOLLOW_OUTER */,
    164 /* PX_OUTER_USE */,
    159 /* PX_MOTION_DELAY */,
    98 /* PX_ART_HISTORY */,
    99 /* PX_ART_SMOOTH */,
    51 /* PX_T_MOTION_END */,
    168 /* PX_T_HITS */,
    169 /* PX_KICK */,
    170 /* PX_KICK_DIR */,
    206 /* PX_HIT_SHAPE */,
    171 /* PX_KICK_STRENGTH */,
    207 /* PX_HIT_START */,
    172 /* PX_MARKER_KICKS */,
    173 /* PX_MARKER_STRENGTH */,
    205 /* PX_MARKER_LAYER */,
    174 /* PX_AUDIO_LAYER */,
    175 /* PX_AUDIO_BOUNCE */,
    176 /* PX_AUDIO_MODE */,
    177 /* PX_AUDIO_SENS */,
    166 /* PX_WALK_BOUNCE */,
    178 /* PX_T_HITS_END */,
    179 /* PX_T_TIMING */,
    180 /* PX_CUT_SAFE */,
    181 /* PX_FREEZE */,
    182 /* PX_RELEASE */,
    183 /* PX_SIM_SPEED */,
    208 /* PX_EASE_IN */,
    209 /* PX_FAST_DRAFT */,
    184 /* PX_T_TIMING_END */,
    52 /* PX_T_PREVIEW */,
    53 /* PX_PV_MODE */,
    54 /* PX_PV_AMOUNT */,
    55 /* PX_PV_SPEED */,
    137 /* PX_PV_LOOP */,
    138 /* PX_PV_LOOP_LEN */,
    139 /* PX_PV_START */,
    151 /* PX_PRESET_SPACE */,
    56 /* PX_T_PREVIEW_END */,
    3 /* PX_T_CHAINS */,
    4 /* PX_SETUP */,
    5 /* PX_MAX_CHAINS */,
    6 /* PX_BONES */,
    7 /* PX_ROOT_SIDE */,
    8 /* PX_ROOT_POINT */,
    9 /* PX_ALPHA_THRESH */,
    10 /* PX_MIN_SHAPE */,
    11 /* PX_ROOT_DEPTH */,
    154 /* PX_ANCHOR_FEATHER */,
    155 /* PX_ANCHOR_FADE */,
    127 /* PX_HANDLE_FALLOFF */,
    128 /* PX_HANDLE_REACH */,
    129 /* PX_PIN_SOFT */,
    12 /* PX_T_CHAINS_END */,
    13 /* PX_T_MANUAL */,
    14 /* PX_M1_ON */,
    15 /* PX_M1_ROOT */,
    16 /* PX_M1_TIP */,
    17 /* PX_M2_ON */,
    18 /* PX_M2_ROOT */,
    19 /* PX_M2_TIP */,
    20 /* PX_M3_ON */,
    21 /* PX_M3_ROOT */,
    22 /* PX_M3_TIP */,
    23 /* PX_M4_ON */,
    24 /* PX_M4_ROOT */,
    25 /* PX_M4_TIP */,
    26 /* PX_T_MANUAL_END */,
    101 /* PX_T_ROUND */,
    102 /* PX_BODY_TYPE */,
    103 /* PX_ROUND_RATIO */,
    104 /* PX_ROUND_AMOUNT */,
    105 /* PX_BULGE */,
    106 /* PX_PROFILE */,
    107 /* PX_CORE_SIZE */,
    108 /* PX_SQUASH */,
    109 /* PX_KEEP_VOLUME */,
    110 /* PX_WOBBLE */,
    132 /* PX_RIM_HOLD */,
    133 /* PX_SKIRT */,
    113 /* PX_RB1_ON */,
    114 /* PX_RB1_CENTRE */,
    115 /* PX_RB1_RADIUS */,
    116 /* PX_RB2_ON */,
    117 /* PX_RB2_CENTRE */,
    118 /* PX_RB2_RADIUS */,
    119 /* PX_RB3_ON */,
    120 /* PX_RB3_CENTRE */,
    121 /* PX_RB3_RADIUS */,
    122 /* PX_RB4_ON */,
    123 /* PX_RB4_CENTRE */,
    124 /* PX_RB4_RADIUS */,
    111 /* PX_T_ROUND_END */,
    141 /* PX_T_ATTACH */,
    142 /* PX_PART */,
    143 /* PX_SOCKET */,
    144 /* PX_PIVOT_X */,
    145 /* PX_PIVOT_Y */,
    146 /* PX_PART_SCALE */,
    147 /* PX_PART_ROTATE */,
    148 /* PX_PART_FRONT */,
    149 /* PX_T_ATTACH_END */,
    78 /* PX_T_DEFORM */,
    79 /* PX_INFLUENCE */,
    80 /* PX_RADIUS */,
    81 /* PX_RAD_FALLOFF */,
    82 /* PX_ROOT_BLEND */,
    83 /* PX_VOLUME */,
    84 /* PX_FEATHER */,
    85 /* PX_MESH */,
    86 /* PX_EXPAND */,
    87 /* PX_T_DEFORM_END */,
    88 /* PX_T_OUTPUT */,
    89 /* PX_SHOW_BONES */,
    90 /* PX_BONE_COLOUR */,
    91 /* PX_BONE_SIZE */,
    92 /* PX_BONE_OPACITY */,
    93 /* PX_DIM_ART */,
    94 /* PX_COMPOSITE */,
    95 /* PX_MIX */,
    96 /* PX_T_OUTPUT_END */,
    198 /* PX_T_ADVANCED */,
    150 /* PX_GRAPH */,
    152 /* PX_RIG_REVISION */,
    199 /* PX_T_ADVANCED_END */,
    185 /* PX_T_FORCES2 */,
    197 /* PX_T_FORCES2_END */,
    157 /* PX_T_LINK */,
    160 /* PX_T_LINK_END */,
    161 /* PX_T_CTRL */,
    167 /* PX_T_CTRL_END */,
    97 /* PX_T_ARTWORK */,
    100 /* PX_T_ARTWORK_END */,
    136 /* PX_T_LOOP */,
    140 /* PX_T_LOOP_END */,
    153 /* PX_T_ANCHOR */,
    156 /* PX_T_ANCHOR_END */,
    126 /* PX_T_HANDLES */,
    130 /* PX_T_HANDLES_END */,
    131 /* PX_T_RIM */,
    134 /* PX_T_RIM_END */,
    112 /* PX_T_RBM */,
    125 /* PX_T_RBM_END */,
};
static constexpr A_long PX_ID(int index) { return kPxDiskId[index]; }
// Compile-time guards on the v2 disk IDs: an edit that shifts them breaks
// every saved project, so it must not build.
static_assert(PX_ID(PX_PRESET) == 1, "Preset keeps disk ID 1");
static_assert(PX_ID(PX_AMOUNT) == 2, "Amount keeps disk ID 2");
static_assert(PX_ID(PX_SETUP) == 4, "Chain Setup keeps disk ID 4");
static_assert(PX_ID(PX_MIX) == 95, "Mix keeps disk ID 95");
static_assert(PX_ID(PX_T_ARTWORK) == 97, "Artwork topic keeps disk ID 97");
static_assert(PX_ID(PX_RB4_RADIUS) == 124, "Round Body 4 Radius keeps disk ID 124");
static_assert(PX_ID(PX_SKIRT) == 133, "Skirt Width keeps disk ID 133");
static_assert(PX_ID(PX_T_RIM_END) == 134, "last v2 param keeps disk ID 134");
static_assert(PX_ID(PX_T_ATTACH) == 141,"attachment follows all shipped parameters");
static_assert(PX_ID(PX_T_LOOP) == 136 && PX_ID(PX_T_LOOP_END) == 140, "loop params take the next free IDs");
static_assert(PX_ID(PX_EDIT_RIG) == 135, "the button's ID is new and unique");

static PF_Err About(PF_InData* in_data, PF_OutData* out_data,
                    PF_ParamDef* params[], PF_LayerDef* output) {
    // return_msg holds 255 characters: keep this short (snprintf truncates safely)
    std::snprintf(out_data->return_msg, sizeof(out_data->return_msg),
               "ZT Physics v%d.%d\rFollow-through for cutout layers: chains lag, overshoot "
               "and settle when the layer moves. Scrub-safe.\r"
               "Edit Rig... opens the ZT Rig Editor panel. If nothing opens, install the "
               "ZT Rig Editor extension and restart After Effects.",
               MAJOR_VERSION, MINOR_VERSION);
    return PF_Err_NONE;
}

static PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    out_data->my_version = PF_VERSION(MAJOR_VERSION, MINOR_VERSION, BUG_VERSION,
                                      STAGE_VERSION, BUILD_VERSION);
    // WIDE_TIME_INPUT: the Driver Point and the input layer itself (artwork
    // motion) are checked out at past frames.
    // NON_PARAM_VARY: the pose changes with time with nothing keyframed.
    // I_EXPAND_BUFFER: a swinging tip leaves the layer bounds.   (= 518)
    out_data->out_flags  = PF_OutFlag_I_USE_AUDIO |     // Audio Bounce (must match Glo in gen_pipl)
                           PF_OutFlag_WIDE_TIME_INPUT | PF_OutFlag_NON_PARAM_VARY |
                           PF_OutFlag_I_EXPAND_BUFFER;
    // SmartFX (v3.2): the render tells AE what else it depends on (the layer's
    // motion over the Settle Window, parents, linked layers, the main Physics)
    // through a GUID mix-in, so the cache never serves stale physics. The
    // classic Render stays as the path for hosts without Smart Render.
    out_data->out_flags2 = PF_OutFlag2_SUPPORTS_SMART_RENDER | PF_OutFlag2_I_MIX_GUID_DEPENDENCIES |
                           PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
    return PF_Err_NONE;
}

// Output margin in buffer pixels: what the settings can actually reach, plus
// the user's own Expand Output on top.
static void marginFor(PF_InData* in_data, PF_ParamDef* params[], int& mX, int& mY) {
    float m = (float)params[PX_EXPAND]->u.fs_d.value;
    if (params[PX_PV_MODE]->u.pd.value > PH_PV_NONE)          // the 2026-11-25 presets reach up to 1.4x Amount
        m += (float)params[PX_PV_AMOUNT]->u.fs_d.value * (params[PX_PV_MODE]->u.pd.value > PH_PV_SHAKE ? 1.5f : 1.0f);
    m = clampf(m, 0.0f, 2400.0f);
    mX = (int)(m * dsx(in_data) + 0.5f);
    mY = (int)(m * dsy(in_data) + 0.5f);
}

static PF_Err FrameSetup(PF_InData* in_data, PF_OutData* out_data,
                         PF_ParamDef* params[], PF_LayerDef* output) {
    int mX = 0, mY = 0;
    marginFor(in_data, params, mX, mY);
    out_data->width  = params[PX_INPUT]->u.ld.width  + 2 * mX;
    out_data->height = params[PX_INPUT]->u.ld.height + 2 * mY;
    out_data->origin.h = (A_short)mX;
    out_data->origin.v = (A_short)mY;
    return PF_Err_NONE;
}

#define ZP_SLIDER(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, ID) \
    AEFX_CLR_STRUCT(def); \
    PF_ADD_FLOAT_SLIDERX(NAME, VMIN, VMAX, SMIN, SMAX, DFLT, PREC, 0, 0, PX_ID(ID))

static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data,
                          PF_ParamDef* params[], PF_LayerDef* output) {
    PF_ParamDef def;

    // First control in Effect Controls: opens the ZT Rig Editor panel on this
    // layer. New disk ID (135); every param below keeps its v2 ID.
    AEFX_CLR_STRUCT(def);
    PF_ADD_BUTTON("Rig Editor", "Edit Rig...", 0, PF_ParamFlag_SUPERVISE, PX_ID(PX_EDIT_RIG));

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Preset", PH_PRESET_COUNT, 1,
                 "Hair Strand|Heavy Braid|Ribbon|Tail|Cape / Cloth Strip|Earring / Charm|"
                 "Antenna|Jelly Wobble|Gentle Breeze|Windy|Underwater", PX_ID(PX_PRESET));
    ZP_SLIDER("Amount", 0, 200, 0, 150, 100, PF_Precision_TENTHS, PX_AMOUNT);

    // ================= physics =================

    // --------------------------------------------------------------- physics
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Physics", 0, PX_ID(PX_T_PHYS));
    ZP_SLIDER("Inertia", 0, 100, 0, 100, 50, PF_Precision_TENTHS, PX_INERTIA);
    ZP_SLIDER("Strength", 0, 200, 0, 100, 50, PF_Precision_TENTHS, PX_STRENGTH);
    ZP_SLIDER("Shape Hold", 0, 100, 0, 100, 50, PF_Precision_TENTHS, PX_SHAPE_HOLD);
    ZP_SLIDER("Damping", 0, 300, 0, 150, 60, PF_Precision_TENTHS, PX_DAMPING);
    ZP_SLIDER("Mass", 0.1, 10, 0.2, 4, 1, PF_Precision_HUNDREDTHS, PX_MASS);
    ZP_SLIDER("Tip Weight", 0, 500, 0, 300, 50, PF_Precision_TENTHS, PX_TIP_WEIGHT);
    ZP_SLIDER("Tip Looseness", 0, 97, 0, 97, 45, PF_Precision_TENTHS, PX_TIP_LOOSE);
    ZP_SLIDER("Falloff Curve", 0.1, 4, 0.25, 3, 1, PF_Precision_HUNDREDTHS, PX_FALLOFF_CURVE);
    ZP_SLIDER("Stretch", 0, 100, 0, 60, 0, PF_Precision_TENTHS, PX_STRETCH);
    ZP_SLIDER("Bend Limit (deg per joint)", 2, 180, 5, 90, 30, PF_Precision_TENTHS, PX_BEND_LIMIT);
    ZP_SLIDER("Gravity", -200, 200, 0, 100, 0, PF_Precision_TENTHS, PX_GRAVITY);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Gravity Direction", 180, PX_ID(PX_GRAVITY_DIR));
    ZP_SLIDER("Settle Window (frames)", 8, 240, 8, 120, 48, PF_Precision_INTEGER, PX_WINDOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hold", 3, 1, "On 1s|On 2s|On 3s", PX_ID(PX_HOLD));
    ZP_SLIDER("Stagger (frames)", 0, 12, 0, 6, 1, PF_Precision_TENTHS, PX_STAGGER);
    ZP_SLIDER("Variation", 0, 100, 0, 100, 20, PF_Precision_TENTHS, PX_VARIATION);
    ZP_SLIDER("Seed", 0, 9999, 0, 100, 1, PF_Precision_INTEGER, PX_SEED);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_PHYS_END));

    // ================= forces =================

    // ================= forces =================

    // ------------------------------------------------------------------ wind
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Wind & Air", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_WIND));
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Wind Direction", 90, PX_ID(PX_WIND_DIR));
    ZP_SLIDER("Wind Force", 0, 200, 0, 100, 0, PF_Precision_TENTHS, PX_WIND_FORCE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Wind From Layer (fan)", PF_LayerDefault_NONE, PX_ID(PX_WIND_LAYER));
    ZP_SLIDER("Gustiness", 0, 200, 0, 100, 30, PF_Precision_TENTHS, PX_GUST);
    ZP_SLIDER("Gust Speed", 0, 8, 0, 4, 0.8, PF_Precision_HUNDREDTHS, PX_GUST_SPEED);
    ZP_SLIDER("Gust Travel (root to tip)", 0, 5, 0, 3, 1, PF_Precision_HUNDREDTHS, PX_GUST_TRAVEL);
    ZP_SLIDER("Wind Swirl", 0, 100, 0, 100, 0, PF_Precision_TENTHS, PX_WIND_SWIRL);
    ZP_SLIDER("Air Drag", 0, 200, 0, 100, 0, PF_Precision_TENTHS, PX_AIR_DRAG);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_WIND_END));

    // ------------------------------------------------------------- collision
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Collision & Floor", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_COLLIDE));
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Collide With Layer (body)", PF_LayerDefault_NONE, PX_ID(PX_COLLIDE_LAYER));
    ZP_SLIDER("Collide Margin (px)", 0, 200, 0, 60, 6, PF_Precision_TENTHS, PX_COLLIDE_MARGIN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Collide", 0, 0, PX_ID(PX_COLLIDE));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Collide Centre", 50, 35, 0, PX_ID(PX_COL_CENTRE));
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Collide Centre From Layer", PF_LayerDefault_NONE, PX_ID(PX_COL_LAYER));
    ZP_SLIDER("Collide Radius (px)", 1, 2000, 10, 500, 80, PF_Precision_TENTHS, PX_COL_RADIUS);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Floor", 0, 0, PX_ID(PX_FLOOR));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Floor Point", 50, 95, 0, PX_ID(PX_FLOOR_POINT));
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Floor From Layer", PF_LayerDefault_NONE, PX_ID(PX_FLOOR_LAYER));
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Floor Angle", 0, PX_ID(PX_FLOOR_ANGLE));
    ZP_SLIDER("Floor Bounce", 0, 100, 0, 100, 20, PF_Precision_TENTHS, PX_FLOOR_BOUNCE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_COLLIDE_END));

    // ------------------------------------------------------------------ sway
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Sway & Reach", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_SWAY));
    ZP_SLIDER("Sway Strength (deg)", 0, 90, 0, 45, ZTP_DEFAULT_SWAY_DEG, PF_Precision_TENTHS, PX_SW_STRENGTH);
    ZP_SLIDER("Sway Bend", 0.1, 4, 0.25, 3, 1, PF_Precision_HUNDREDTHS, PX_SW_BEND);
    ZP_SLIDER("Tip Boost", 0, 300, 0, 200, 50, PF_Precision_TENTHS, PX_SW_TIP_BOOST);
    ZP_SLIDER("Sway Speed (Hz)", 0, 6, 0, 3, 0.6, PF_Precision_HUNDREDTHS, PX_SW_SPEED);
    ZP_SLIDER("Sway Lag (root to tip)", 0, 3, 0, 2, 0.5, PF_Precision_HUNDREDTHS, PX_SW_LAG);
    ZP_SLIDER("Curl (deg)", -180, 180, -90, 90, 0, PF_Precision_TENTHS, PX_SW_CURL);
    ZP_SLIDER("Chain Phase Variation", 0, 100, 0, 100, 50, PF_Precision_TENTHS, PX_SW_PHASE_VAR);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Tip Target", 0, 0, PX_ID(PX_TARGET));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Target Point", 70, 30, 0, PX_ID(PX_TARGET_POINT));
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Target Layer (reach for it)", PF_LayerDefault_NONE, PX_ID(PX_TARGET_LAYER));
    ZP_SLIDER("Target Strength", 0, 200, 0, 100, 40, PF_Precision_TENTHS, PX_TARGET_STRENGTH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_SWAY_END));

    // ================= motion: what the bones react to =================

    // ================= motion: what the bones react to =================

    // ---------------------------------------------------------------- motion
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Motion", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_MOTION));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Motion Source", 5, PHM_AUTO,
                 "Auto: Layer + Artwork|Layer Transform|Artwork Motion (Puppet / effects above)|"
                 "Driver Point|All", PX_ID(PX_MOTION_SRC));
    ZP_SLIDER("Motion Scale", 0, 400, 0, 200, 100, PF_Precision_TENTHS, PX_MOTION_SCALE);
    ZP_SLIDER("Rotation Response", 0, 100, 0, 100, 100, PF_Precision_TENTHS, PX_ROT_RESP);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Driver Point (keyframe or link it)", 50, 50, 0, PX_ID(PX_DRIVER));
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Driver Layer", PF_LayerDefault_NONE, PX_ID(PX_DRIVER_LAYER));
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Controller Layer", PF_LayerDefault_NONE, PX_ID(PX_CONTROLLER));
    ZP_SLIDER("Controller Mix", 0, 200, 0, 100, 100, PF_Precision_TENTHS, PX_CONTROLLER_MIX);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Copy Settings From", PF_LayerDefault_NONE, PX_ID(PX_SETTINGS_FROM));
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Follow Outer Comps", 1, 0, PX_ID(PX_FOLLOW_OUTER));
    ZP_SLIDER("Precomp Use (0 = first found)", 0, 16, 0, 8, 0, PF_Precision_INTEGER, PX_OUTER_USE);
    ZP_SLIDER("Motion Delay (frames)", 0, 60, 0, 12, 0, PF_Precision_TENTHS, PX_MOTION_DELAY);
    ZP_SLIDER("Artwork History (frames)", 4, 120, 4, 60, 24, PF_Precision_INTEGER, PX_ART_HISTORY);
    ZP_SLIDER("Artwork Smoothing", 0, 100, 0, 100, 50, PF_Precision_TENTHS, PX_ART_SMOOTH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_MOTION_END));

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Hits & Rhythm", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_HITS));
    ZP_SLIDER("Kick (keyframe 0 > 100 > 0)", 0, 100, 0, 100, 0, PF_Precision_TENTHS, PX_KICK);
    AEFX_CLR_STRUCT(def);
    PF_ADD_ANGLE("Hit Direction", 180, PX_ID(PX_KICK_DIR));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Hit Feel", 4, 1, "Snappy|Soft|Bouncy|Heavy", PX_ID(PX_HIT_SHAPE));
    ZP_SLIDER("Kick Strength (px)", 0, 1000, 0, 300, 80, PF_Precision_TENTHS, PX_KICK_STRENGTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Hit On Layer Start", 0, 0, PX_ID(PX_HIT_START));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Marker Kicks", 4, 1, "Off|Layer Markers|Comp Markers|Layer + Comp Markers", PX_ID(PX_MARKER_KICKS));
    ZP_SLIDER("Marker Kick Strength (px)", 0, 1000, 0, 300, 60, PF_Precision_TENTHS, PX_MARKER_STRENGTH);
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Markers From Layer", PF_LayerDefault_NONE, PX_ID(PX_MARKER_LAYER));
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Audio Layer", PF_LayerDefault_NONE, PX_ID(PX_AUDIO_LAYER));
    ZP_SLIDER("Audio Bounce (px)", 0, 1000, 0, 200, 0, PF_Precision_TENTHS, PX_AUDIO_BOUNCE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Audio Reacts To", 2, 2, "Everything|Bass Only", PX_ID(PX_AUDIO_MODE));
    ZP_SLIDER("Audio Sensitivity", 0, 400, 0, 200, 100, PF_Precision_TENTHS, PX_AUDIO_SENS);
    ZP_SLIDER("Walk Cycle Step Bounce (px)", 0, 400, 0, 120, 0, PF_Precision_TENTHS, PX_WALK_BOUNCE);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_HITS_END));

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Timing", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_TIMING));
    ZP_SLIDER("Cut-Safe Jump (px/frame)", 0, 2000, 0, 500, 0, PF_Precision_INTEGER, PX_CUT_SAFE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Freeze", 0, 0, PX_ID(PX_FREEZE));
    ZP_SLIDER("Release (frames)", 0, 60, 0, 24, 6, PF_Precision_TENTHS, PX_RELEASE);
    ZP_SLIDER("Simulation Speed", 0.1, 4, 0.25, 2, 1, PF_Precision_HUNDREDTHS, PX_SIM_SPEED);
    ZP_SLIDER("Ease In (frames)", 0, 120, 0, 30, 0, PF_Precision_TENTHS, PX_EASE_IN);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Fast Draft Preview", 1, 0, PX_ID(PX_FAST_DRAFT));
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_TIMING_END));

    // --------------------------------------------------------------- preview
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Motion Presets", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_PREVIEW));
    AEFX_CLR_STRUCT(def);
    // name kept: the Rig Editor reads this param by name
    PF_ADD_POPUP("Preview Motion (tuning only)", PH_PV_COUNT_PLUS1 - 1, ZTP_DEFAULT_PREVIEW_MOTION,
                 PH_PV_MENU, PX_ID(PX_PV_MODE));
    ZP_SLIDER("Preview Amount (px)", 0, 600, 0, 300, 120, PF_Precision_TENTHS, PX_PV_AMOUNT);
    ZP_SLIDER("Preview Speed", 0.1, 4, 0.25, 3, 1, PF_Precision_HUNDREDTHS, PX_PV_SPEED);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Loop", 3, PH_LOOP_FREE, "Free (speed as set)|Seamless Loop|Once, then Settle", PX_ID(PX_PV_LOOP));
    ZP_SLIDER("Loop Length (s)", 0.1, 60, 0.25, 10, 2, PF_Precision_HUNDREDTHS, PX_PV_LOOP_LEN);
    ZP_SLIDER("Start Time (s)", -60, 600, 0, 20, 0, PF_Precision_HUNDREDTHS, PX_PV_START);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Motion Preset Space",2,1,"Fixed Anchors|Move Whole Layer",PX_ID(PX_PRESET_SPACE));
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_PREVIEW_END));

    // ================= the rig =================

    // ================= the rig: chains, anchors, bodies, limbs =================

    // ---------------------------------------------------------------- chains
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Rig (chains, anchor, handles)", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_CHAINS));
    AEFX_CLR_STRUCT(def);
    // SUPERVISE (a flag only; type, range and ID unchanged): picking
    // "From Masks (Rig Editor)" on a layer with no rig yet opens the editor.
    def.flags = PF_ParamFlag_SUPERVISE;
    PF_ADD_POPUP("Chain Setup", 4, PH_SETUP_EVERY,
                 "Auto: Every Shape|Auto: Largest Shape|Manual Points|From Masks (Rig Editor)", PX_ID(PX_SETUP));
    ZP_SLIDER("Max Chains", 1, 12, 1, 12, 8, PF_Precision_INTEGER, PX_MAX_CHAINS);
    ZP_SLIDER("Bones", 2, PH_MAXB, 2, PH_MAXB, 6, PF_Precision_INTEGER, PX_BONES);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Root Side", 5, PH_ROOT_TOP,
                 "Top|Bottom|Left|Right|Nearest Root Point", PX_ID(PX_ROOT_SIDE));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Root Point", 50, 10, 0, PX_ID(PX_ROOT_POINT));
    ZP_SLIDER("Alpha Threshold", 1, 95, 1, 95, 20, PF_Precision_TENTHS, PX_ALPHA_THRESH);
    ZP_SLIDER("Ignore Specks Below (% area)", 0, 5, 0, 1, 0.05, PF_Precision_HUNDREDTHS, PX_MIN_SHAPE);
    ZP_SLIDER("Root Depth", 0, 40, 0, 25, 4, PF_Precision_TENTHS, PX_ROOT_DEPTH);
    ZP_SLIDER("Anchor Feather (px)", 0, 1000, 0, 200, 0, PF_Precision_TENTHS, PX_ANCHOR_FEATHER);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Anchor Fade", 4, 1, "Smooth|Softer|Long Tail|Linear", PX_ID(PX_ANCHOR_FADE));
    ZP_SLIDER("Handle Falloff", 0.5, 6, 1, 5, 2.5, PF_Precision_HUNDREDTHS, PX_HANDLE_FALLOFF);
    ZP_SLIDER("Handle Reach (px)", 10, 4000, 50, 1500, 500, PF_Precision_INTEGER, PX_HANDLE_REACH);
    ZP_SLIDER("Pin Softness (px)", 0, 400, 0, 200, 30, PF_Precision_TENTHS, PX_PIN_SOFT);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_CHAINS_END));

    // ---------------------------------------------------------------- manual
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Manual Chains", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_MANUAL));
    {
        static const int kRootX[PH_MANUAL] = { 50, 35, 65, 50 };
        static const int kRootY[PH_MANUAL] = { 20, 20, 20, 45 };
        static const int kTipX[PH_MANUAL]  = { 50, 30, 70, 50 };
        static const int kTipY[PH_MANUAL]  = { 80, 75, 75, 90 };
        char nm[48];
        for (int m = 0; m < PH_MANUAL; ++m) {
            PF_SPRINTF(nm, "Chain %d", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_CHECKBOXX(nm, m == 0 ? 1 : 0, 0, PX_ID(PX_M1_ON + m * 3));
            PF_SPRINTF(nm, "Chain %d Root", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_POINT(nm, kRootX[m], kRootY[m], 0, PX_ID(PX_M1_ROOT + m * 3));
            PF_SPRINTF(nm, "Chain %d Tip", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_POINT(nm, kTipX[m], kTipY[m], 0, PX_ID(PX_M1_TIP + m * 3));
        }
    }
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_MANUAL_END));

    // ------------------------------------------------ round bodies (appended)
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Round Bodies", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_ROUND));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Body Type", 3, PH_BODY_AUTO, "Auto|Chain|Round", PX_ID(PX_BODY_TYPE));
    ZP_SLIDER("Round Below Ratio", 1, 4, 1, 3, 1.6, PF_Precision_HUNDREDTHS, PX_ROUND_RATIO);
    ZP_SLIDER("Round Amount", 0, 300, 0, 200, 100, PF_Precision_TENTHS, PX_ROUND_AMOUNT);
    ZP_SLIDER("Bulge", 0, 100, 0, 100, 30, PF_Precision_TENTHS, PX_BULGE);
    ZP_SLIDER("Profile", 0, 100, 0, 100, 60, PF_Precision_TENTHS, PX_PROFILE);
    ZP_SLIDER("Core Size", 0, 90, 0, 90, 20, PF_Precision_TENTHS, PX_CORE_SIZE);
    ZP_SLIDER("Squash & Stretch", 0, 100, 0, 100, 35, PF_Precision_TENTHS, PX_SQUASH);
    ZP_SLIDER("Keep Volume", 0, 100, 0, 100, 100, PF_Precision_TENTHS, PX_KEEP_VOLUME);
    ZP_SLIDER("Wobble (rotation)", 0, 100, 0, 100, 40, PF_Precision_TENTHS, PX_WOBBLE);
    ZP_SLIDER("Rim Hold", 0, 100, 0, 100, 45, PF_Precision_TENTHS, PX_RIM_HOLD);
    ZP_SLIDER("Skirt Width (% of radius)", 5, 300, 20, 200, 80, PF_Precision_TENTHS, PX_SKIRT);
    {
        static const int kCx[PH_RBM] = { 42, 58, 50, 50 };
        static const int kCy[PH_RBM] = { 45, 45, 60, 30 };
        char nm[48];
        for (int m = 0; m < PH_RBM; ++m) {
            PF_SPRINTF(nm, "Round Body %d", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_CHECKBOXX(nm, 0, 0, PX_ID(PX_RB1_ON + m * 3));
            PF_SPRINTF(nm, "Round Body %d Centre", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_POINT(nm, kCx[m], kCy[m], 0, PX_ID(PX_RB1_CENTRE + m * 3));
            PF_SPRINTF(nm, "Round Body %d Radius (px)", m + 1);
            AEFX_CLR_STRUCT(def);
            PF_ADD_FLOAT_SLIDERX(nm, 2, 2000, 10, 600, 90, PF_Precision_TENTHS, 0, 0,
                                 PX_ID(PX_RB1_RADIUS + m * 3));
        }
    }
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_ROUND_END));

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Attach a Precomp Limb", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_ATTACH));
    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Limb Precomp", PF_LayerDefault_NONE, PX_ID(PX_PART));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POINT("Joint on Body",50,65,0,PX_ID(PX_SOCKET));
    ZP_SLIDER("Limb Pivot X (%)",0,100,0,100,50,PF_Precision_HUNDREDTHS,PX_PIVOT_X);
    ZP_SLIDER("Limb Pivot Y (%)",0,100,0,100,5,PF_Precision_HUNDREDTHS,PX_PIVOT_Y);
    ZP_SLIDER("Limb Scale (%)",1,500,1,200,100,PF_Precision_TENTHS,PX_PART_SCALE);
    ZP_SLIDER("Inherit Joint Rotation",0,100,0,100,100,PF_Precision_TENTHS,PX_PART_ROTATE);
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Limb in Front",0,0,PX_ID(PX_PART_FRONT));
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_ATTACH_END));

    // ================= deformation + output =================

    // ----------------------------------------------------------- deformation
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Deformation", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_DEFORM));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Influence", 3, PH_INF_SHAPE, "Own Shape|Radius|Rig Handles (pins + bones)", PX_ID(PX_INFLUENCE));
    ZP_SLIDER("Radius (px)", 4, 2000, 10, 600, 120, PF_Precision_TENTHS, PX_RADIUS);
    ZP_SLIDER("Radius Falloff", 0.1, 6, 0.25, 4, 1.5, PF_Precision_HUNDREDTHS, PX_RAD_FALLOFF);
    ZP_SLIDER("Root Blend", 0, 100, 0, 60, 20, PF_Precision_TENTHS, PX_ROOT_BLEND);
    ZP_SLIDER("Volume (keep area when stretched)", 0, 100, 0, 100, 0, PF_Precision_TENTHS, PX_VOLUME);
    ZP_SLIDER("Edge Feather (px)", 0, 200, 0, 100, 24, PF_Precision_TENTHS, PX_FEATHER);
    ZP_SLIDER("Mesh Detail (px)", 3, 32, 4, 24, 8, PF_Precision_INTEGER, PX_MESH);
    ZP_SLIDER("Expand Output (px)", 0, 2000, 0, 800, 200, PF_Precision_INTEGER, PX_EXPAND);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_DEFORM_END));

    // ---------------------------------------------------------------- output
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Output", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_OUTPUT));
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Show Bones", 0, 0, PX_ID(PX_SHOW_BONES));
    AEFX_CLR_STRUCT(def);
    PF_ADD_COLOR("Bone Colour", 255, 120, 125, PX_ID(PX_BONE_COLOUR));
    ZP_SLIDER("Bone Size", 25, 400, 25, 300, 100, PF_Precision_TENTHS, PX_BONE_SIZE);
    ZP_SLIDER("Bone Opacity", 0, 100, 0, 100, 90, PF_Precision_TENTHS, PX_BONE_OPACITY);
    ZP_SLIDER("Dim Artwork Under Bones", 0, 100, 0, 100, 55, PF_Precision_TENTHS, PX_DIM_ART);
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Composite", 3, PH_COMP_DEFORMED,
                 "Deformed|Bones Only|Rest vs Deformed (onion skin)", PX_ID(PX_COMPOSITE));
    ZP_SLIDER("Mix", 0, 100, 0, 100, 100, PF_Precision_TENTHS, PX_MIX);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_OUTPUT_END));

    // ================= advanced (moved here 2026-12-01; disk IDs kept) =================
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPICX("Advanced", PF_ParamFlag_START_COLLAPSED, PX_ID(PX_T_ADVANCED));
    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("Graph Sampling",2,2,"Whole Frames|Subframe Curves",PX_ID(PX_GRAPH));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    def.flags = PF_ParamFlag_CANNOT_TIME_VARY;
    PF_ADD_SLIDER("Rig Revision",0,1000000,0,1000000,0,PX_ID(PX_RIG_REVISION));
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(PX_ID(PX_T_ADVANCED_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_FORCES2));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_FORCES2_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_LINK));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_LINK_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_CTRL));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_CTRL_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_ARTWORK));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_ARTWORK_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_LOOP));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_LOOP_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_ANCHOR));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_ANCHOR_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_HANDLES));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_HANDLES_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_RIM));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_RIM_END));
    // empty since v3.4 (merged into another group); hidden, disk IDs kept
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_ADD_TOPIC("-", PX_ID(PX_T_RBM));
    AEFX_CLR_STRUCT(def);
    def.ui_flags = PF_PUI_INVISIBLE;
    PF_END_TOPIC(PX_ID(PX_T_RBM_END));

    out_data->num_params = PX_NUM_PARAMS;
    return PF_Err_NONE;
}

/*
 * The layer's own layer-to-world transform at past times, via AEGP - the
 * pattern proven in ZT_Jiggle, with the suites held for the whole history
 * rather than re-acquired per frame.
 *
 * Degrades silently to "no layer motion" whenever anything is missing:
 * Premiere, a host without the suites, or a host (the browser preview) whose
 * suite table has no AEGP_GetEffectLayer. Every function pointer is checked,
 * because a host is free to hand back a partly filled suite.
 */

/*
 * ZT LINK HELPER (v3, 2026-12-01). Everything the link features need from the
 * host, acquired once per render and released on exit: this effect's AEGP
 * handle, its layer and comp, layer-picker params -> layers, world transforms
 * at any time, layer/comp marker times, and another effect's params by match
 * name (Walk Cycle, a main ZT Physics). Every call is checked; a host without
 * these suites just reports "nothing linked".
 */
struct ZtpLink {
    PF_InData* in = nullptr;
    SPBasicSuite* bas = nullptr;
    const AEGP_PFInterfaceSuite1* pfS = nullptr;
    const AEGP_LayerSuite9* lsS = nullptr;
    const AEGP_StreamSuite5* stS = nullptr;
    const AEGP_EffectSuite5* efS = nullptr;
    const AEGP_KeyframeSuite5* kfS = nullptr;
    const AEGP_CompSuite12* csS = nullptr;
    const AEGP_UtilitySuite6* utS = nullptr;
    AEGP_PluginID pid = 0;
    AEGP_EffectRefH self = nullptr;
    AEGP_LayerH layer = nullptr;
    AEGP_CompH comp = nullptr;
    bool ok = false;

    explicit ZtpLink(PF_InData* in_) : in(in_) {
        if (!in || !in->pica_basicP || in->appl_id == ZT_APPID_PREMIERE) return;
        bas = in->pica_basicP;
        if (!bas->AcquireSuite || !bas->ReleaseSuite) { bas = nullptr; return; }
        auto get = [&](const char* n, int v, const void** o) { if (bas->AcquireSuite(n, v, o) != kSPNoError || !*o) *o = nullptr; };
        get(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1, reinterpret_cast<const void**>(&pfS));
        get(kAEGPLayerSuite, kAEGPLayerSuiteVersion9, reinterpret_cast<const void**>(&lsS));
        get(kAEGPStreamSuite, kAEGPStreamSuiteVersion5, reinterpret_cast<const void**>(&stS));
        get(kAEGPEffectSuite, kAEGPEffectSuiteVersion5, reinterpret_cast<const void**>(&efS));
        get(kAEGPKeyframeSuite, kAEGPKeyframeSuiteVersion5, reinterpret_cast<const void**>(&kfS));
        get(kAEGPCompSuite, kAEGPCompSuiteVersion12, reinterpret_cast<const void**>(&csS));
        get(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, reinterpret_cast<const void**>(&utS));
        if (!pfS || !lsS || !stS || !efS || !utS) return;
        pid = ztpPluginID(utS);
        if (!pid) return;
        if (pfS->AEGP_GetEffectLayer(in->effect_ref, &layer) != A_Err_NONE || !layer) return;
        if (lsS->AEGP_GetLayerParentComp(layer, &comp) != A_Err_NONE || !comp) return;
        if (pfS->AEGP_GetNewEffectForEffect(pid, in->effect_ref, &self) != A_Err_NONE) self = nullptr;
        ok = self != nullptr;
    }
    ~ZtpLink() {
        if (self && efS) efS->AEGP_DisposeEffect(self);
        if (!bas) return;
        if (utS) bas->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
        if (csS) bas->ReleaseSuite(kAEGPCompSuite, kAEGPCompSuiteVersion12);
        if (kfS) bas->ReleaseSuite(kAEGPKeyframeSuite, kAEGPKeyframeSuiteVersion5);
        if (efS) bas->ReleaseSuite(kAEGPEffectSuite, kAEGPEffectSuiteVersion5);
        if (stS) bas->ReleaseSuite(kAEGPStreamSuite, kAEGPStreamSuiteVersion5);
        if (lsS) bas->ReleaseSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion9);
        if (pfS) bas->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    }
    ZtpLink(const ZtpLink&) = delete;
    ZtpLink& operator=(const ZtpLink&) = delete;

    bool compTime(A_long t, A_u_long scale, A_Time& ct) const {
        ct.value = 0; ct.scale = 1;
        return pfS && pfS->AEGP_ConvertEffectToCompTime(in->effect_ref, t, scale, &ct) == A_Err_NONE;
    }
    // A layer chosen in one of this effect's layer params (none -> nullptr).
    AEGP_LayerH layerFromParam(int paramIndex) const {
        if (!ok) return nullptr;
        AEGP_StreamRefH sH = nullptr;
        if (stS->AEGP_GetNewEffectStreamByIndex(pid, self, paramIndex, &sH) != A_Err_NONE || !sH) return nullptr;
        A_Time ct; compTime(in->current_time, in->time_scale, ct);
        AEGP_StreamValue2 v; AEFX_CLR_STRUCT(v);
        AEGP_LayerH L = nullptr;
        if (stS->AEGP_GetNewStreamValue(pid, sH, AEGP_LTimeMode_CompTime, &ct, FALSE, &v) == A_Err_NONE) {
            const AEGP_LayerIDVal id = v.val.layer_id;
            if (id != AEGP_LayerIDVal_NONE && lsS->AEGP_GetLayerFromLayerID(comp, id, &L) != A_Err_NONE) L = nullptr;
            stS->AEGP_DisposeStreamValue(&v);
        }
        stS->AEGP_DisposeStream(sH);
        return L;
    }
    bool world(AEGP_LayerH L, const A_Time& ct, A_Matrix4& m) const {
        AEFX_CLR_STRUCT(m);
        return L && lsS->AEGP_GetLayerToWorldXform(L, &ct, &m) == A_Err_NONE;
    }
    // First effect with this match name on layer L (dispose with efS->AEGP_DisposeEffect).
    AEGP_EffectRefH findEffect(AEGP_LayerH L, const char* match) const {
        if (!L || !efS->AEGP_GetLayerNumEffects || !efS->AEGP_GetLayerEffectByIndex) return nullptr;
        A_long n = 0;
        if (efS->AEGP_GetLayerNumEffects(L, &n) != A_Err_NONE) return nullptr;
        for (A_long i = 0; i < n; ++i) {
            AEGP_EffectRefH e = nullptr;
            if (efS->AEGP_GetLayerEffectByIndex(pid, L, i, &e) != A_Err_NONE || !e) continue;
            AEGP_InstalledEffectKey key = 0;
            A_char mn[AEGP_MAX_EFFECT_MATCH_NAME_SIZE] = { 0 };
            if (efS->AEGP_GetInstalledKeyFromLayerEffect(e, &key) == A_Err_NONE &&
                efS->AEGP_GetEffectMatchName(key, mn) == A_Err_NONE && std::strcmp(mn, match) == 0) return e;
            efS->AEGP_DisposeEffect(e);
        }
        return nullptr;
    }
    bool read1D(AEGP_EffectRefH e, int idx, const A_Time& ct, double& out) const {
        if (!e) return false;
        AEGP_StreamRefH sH = nullptr;
        if (stS->AEGP_GetNewEffectStreamByIndex(pid, e, idx, &sH) != A_Err_NONE || !sH) return false;
        AEGP_StreamValue2 v; AEFX_CLR_STRUCT(v);
        bool got = false;
        if (stS->AEGP_GetNewStreamValue(pid, sH, AEGP_LTimeMode_CompTime, &ct, FALSE, &v) == A_Err_NONE) {
            out = v.val.one_d; got = true;
            stS->AEGP_DisposeStreamValue(&v);
        }
        stS->AEGP_DisposeStream(sH);
        return got;
    }
    // True when this effect's own param can't change over time (no keyframes and
    // no active expression), so reading it at past frames is pointless.
    bool paramStatic(int paramIndex) const {
        if (!ok || !kfS || !kfS->AEGP_GetStreamNumKFs) return false;
        AEGP_StreamRefH sH = nullptr;
        if (stS->AEGP_GetNewEffectStreamByIndex(pid, self, paramIndex, &sH) != A_Err_NONE || !sH) return false;
        A_long n = -1; A_Boolean expr = FALSE;
        bool st = kfS->AEGP_GetStreamNumKFs(sH, &n) == A_Err_NONE && n == 0;
        if (st && stS->AEGP_GetExpressionState && stS->AEGP_GetExpressionState(pid, sH, &expr) == A_Err_NONE && expr) st = false;
        stS->AEGP_DisposeStream(sH);
        return st;
    }
    static void xfApply(const Xf& m, float x, float y, float& ox, float& oy) {
        ox = x * m.a + y * m.c + m.tx; oy = x * m.b + y * m.d + m.ty;
    }
    static Xf xfFromMatL(const A_Matrix4& m) {
        Xf x; x.a = (float)m.mat[0][0]; x.b = (float)m.mat[0][1]; x.c = (float)m.mat[1][0]; x.d = (float)m.mat[1][1];
        x.tx = (float)m.mat[3][0]; x.ty = (float)m.mat[3][1]; return x;
    }
    static bool xfInvL(const Xf& m, Xf& r) {
        const float det = m.a * m.d - m.b * m.c;
        if (std::fabs(det) < 1e-12f) return false;
        const float id = 1.0f / det;
        r.a = m.d * id; r.b = -m.b * id; r.c = -m.c * id; r.d = m.a * id;
        r.tx = -(m.tx * r.a + m.ty * r.c); r.ty = -(m.tx * r.b + m.ty * r.d);
        return true;
    }
    // Layer L's anchor point (where a null "is") in THIS layer's full-res px.
    bool layerPointIn(AEGP_LayerH L, const A_Time& ct, float& x, float& y) const {
        if (!ok || !L) return false;
        AEGP_StreamRefH sH = nullptr;
        double ax = 0, ay = 0;
        if (stS->AEGP_GetNewLayerStream(pid, L, AEGP_LayerStream_ANCHORPOINT, &sH) == A_Err_NONE && sH) {
            AEGP_StreamValue2 v; AEFX_CLR_STRUCT(v);
            A_Time t = ct;
            if (stS->AEGP_GetNewStreamValue(pid, sH, AEGP_LTimeMode_CompTime, &t, FALSE, &v) == A_Err_NONE) {
                ax = v.val.two_d.x; ay = v.val.two_d.y; stS->AEGP_DisposeStreamValue(&v);
            }
            stS->AEGP_DisposeStream(sH);
        }
        A_Matrix4 mL, mO; Xf inv;
        if (!world(L, ct, mL) || !world(layer, ct, mO) || !xfInvL(xfFromMatL(mO), inv)) return false;
        float wx, wy; xfApply(xfFromMatL(mL), (float)ax, (float)ay, wx, wy);
        xfApply(inv, wx, wy, x, y);
        return true;
    }
    // A point of THIS layer (full-res px) in comp px.
    bool toComp(const A_Time& ct, float x, float y, float& ox, float& oy) const {
        A_Matrix4 mO;
        if (!world(layer, ct, mO)) return false;
        xfApply(xfFromMatL(mO), x, y, ox, oy); return true;
    }
    // Layer markers of another layer, in seconds of THIS layer's time.
    void markerTimesOf(AEGP_LayerH L, std::vector<double>& out) const {
        if (!ok || !L || !kfS || !kfS->AEGP_GetStreamNumKFs || !kfS->AEGP_GetKeyframeTime) return;
        AEGP_StreamRefH sH = nullptr;
        if (stS->AEGP_GetNewLayerStream(pid, L, AEGP_LayerStream_MARKER, &sH) != A_Err_NONE || !sH) return;
        A_long n = 0;
        if (kfS->AEGP_GetStreamNumKFs(sH, &n) == A_Err_NONE)
            for (A_long k = 0; k < n && k < 4096; ++k) {
                A_Time t = { 0, 1 }, lt = { 0, 1 };
                if (kfS->AEGP_GetKeyframeTime(sH, k, AEGP_LTimeMode_CompTime, &t) != A_Err_NONE || !t.scale) continue;
                if (lsS->AEGP_ConvertCompToLayerTime && lsS->AEGP_ConvertCompToLayerTime(layer, &t, &lt) == A_Err_NONE && lt.scale) t = lt;
                out.push_back((double)t.value / (double)t.scale);
            }
        stS->AEGP_DisposeStream(sH);
    }
    // This layer's in point, seconds of layer time.
    bool inPointSec(double& s) const {
        if (!ok || !lsS->AEGP_GetLayerInPoint) return false;
        A_Time t = { 0, 1 };
        if (lsS->AEGP_GetLayerInPoint(layer, AEGP_LTimeMode_LayerTime, &t) != A_Err_NONE || !t.scale) return false;
        s = (double)t.value / (double)t.scale; return true;
    }
    // Marker times in seconds of THIS layer's time (layer and/or comp markers).
    void markerTimes(bool layerMarkers, bool compMarkers, std::vector<double>& out) const {
        if (!ok || !kfS || !kfS->AEGP_GetStreamNumKFs || !kfS->AEGP_GetKeyframeTime) return;
        auto collect = [&](AEGP_StreamRefH sH, bool isComp) {
            A_long n = 0;
            if (kfS->AEGP_GetStreamNumKFs(sH, &n) != A_Err_NONE) return;
            for (A_long k = 0; k < n && k < 4096; ++k) {
                A_Time t = { 0, 1 };
                if (kfS->AEGP_GetKeyframeTime(sH, k, isComp ? AEGP_LTimeMode_CompTime : AEGP_LTimeMode_LayerTime, &t) != A_Err_NONE || !t.scale) continue;
                if (isComp && lsS->AEGP_ConvertCompToLayerTime) {
                    A_Time lt = { 0, 1 };
                    if (lsS->AEGP_ConvertCompToLayerTime(layer, &t, &lt) == A_Err_NONE && lt.scale) t = lt;
                }
                out.push_back((double)t.value / (double)t.scale);
            }
        };
        if (layerMarkers) {
            AEGP_StreamRefH sH = nullptr;
            if (stS->AEGP_GetNewLayerStream(pid, layer, AEGP_LayerStream_MARKER, &sH) == A_Err_NONE && sH) {
                collect(sH, false); stS->AEGP_DisposeStream(sH);
            }
        }
        if (compMarkers && csS && csS->AEGP_GetNewCompMarkerStream) {
            AEGP_StreamRefH sH = nullptr;
            if (csS->AEGP_GetNewCompMarkerStream(pid, comp, &sH) == A_Err_NONE && sH) {
                collect(sH, true); stS->AEGP_DisposeStream(sH);
            }
        }
    }
};

// One hit as a displacement curve: rises fast, eases back (x = seconds since the hit).
static inline float ztpPulse(double x, double tau = 0.07) {
    if (x < 0.0) return 0.0f;
    const double u = x / tau;
    return (float)(u * std::exp(1.0 - u));
}

// 2D affine helpers for the controller (row vectors: world = p * M).
static Xf ztpXfFromMat(const A_Matrix4& m) {
    Xf x; x.a = (float)m.mat[0][0]; x.b = (float)m.mat[0][1]; x.c = (float)m.mat[1][0]; x.d = (float)m.mat[1][1];
    x.tx = (float)m.mat[3][0]; x.ty = (float)m.mat[3][1]; return x;
}
static Xf ztpXfMul(const Xf& p, const Xf& q) {      // p then q
    Xf r;
    r.a = p.a * q.a + p.b * q.c; r.b = p.a * q.b + p.b * q.d;
    r.c = p.c * q.a + p.d * q.c; r.d = p.c * q.b + p.d * q.d;
    r.tx = p.tx * q.a + p.ty * q.c + q.tx; r.ty = p.tx * q.b + p.ty * q.d + q.ty;
    return r;
}
static bool ztpXfInv(const Xf& m, Xf& r) {
    const float det = m.a * m.d - m.b * m.c;
    if (!(std::fabs(det) > 1e-9f)) return false;
    const float id = 1.0f / det;
    r.a = m.d * id; r.b = -m.b * id; r.c = -m.c * id; r.d = m.a * id;
    r.tx = -(m.tx * r.a + m.ty * r.c); r.ty = -(m.tx * r.b + m.ty * r.d);
    return true;
}
static Xf ztpXfLerpId(const Xf& m, float w) {       // identity -> m by w
    Xf r;
    r.a = 1.0f + (m.a - 1.0f) * w; r.b = m.b * w; r.c = m.c * w; r.d = 1.0f + (m.d - 1.0f) * w;
    r.tx = m.tx * w; r.ty = m.ty * w; return r;
}

struct LayerMotion {
    PF_InData* in_data = nullptr;
    const AEGP_PFInterfaceSuite1* pf = nullptr;
    const AEGP_LayerSuite5* ls = nullptr;
    AEGP_LayerH layer = nullptr;
    bool ok = false;
    // Follow Outer Comps (2026-12-01): the precomp layers this layer's comp is
    // used by, innermost first. Their world transforms (with their own parents
    // and nulls) are multiplied in, so Physics inside a precomp feels the
    // precomp being moved in the comp above.
    std::vector<AEGP_LayerH> outer;

    int useIndex = 0;                     // 0 = first found, n = n-th place this comp is used
    explicit LayerMotion(PF_InData* in, bool followOuter = false, int useN = 0) : in_data(in), useIndex(useN) {
        if (!in || !in->pica_basicP || in->appl_id == ZT_APPID_PREMIERE) return;
        if (!in->pica_basicP->AcquireSuite || !in->pica_basicP->ReleaseSuite) return;
        if (in->pica_basicP->AcquireSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1,
                reinterpret_cast<const void**>(&pf)) != kSPNoError) pf = nullptr;
        if (in->pica_basicP->AcquireSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion5,
                reinterpret_cast<const void**>(&ls)) != kSPNoError) ls = nullptr;
        if (!pf || !ls) return;
        if (!pf->AEGP_ConvertEffectToCompTime || !pf->AEGP_GetEffectLayer ||
            !ls->AEGP_GetLayerToWorldXform) return;
        if (pf->AEGP_GetEffectLayer(in->effect_ref, &layer) != A_Err_NONE || !layer) return;
        ok = true;
        if (followOuter) { findOuter(); findWalks(); }
    }
    ~LayerMotion() {
        if (!in_data || !in_data->pica_basicP || !in_data->pica_basicP->ReleaseSuite) return;
        for (AEGP_EffectRefH e : walks) if (e && ef) ef->AEGP_DisposeEffect(e);
        if (st) in_data->pica_basicP->ReleaseSuite(kAEGPStreamSuite, kAEGPStreamSuiteVersion5);
        if (ef) in_data->pica_basicP->ReleaseSuite(kAEGPEffectSuite, kAEGPEffectSuiteVersion5);
        if (ut) in_data->pica_basicP->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
        if (ls) in_data->pica_basicP->ReleaseSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion5);
        if (pf) in_data->pica_basicP->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    }
    LayerMotion(const LayerMotion&);
    LayerMotion& operator=(const LayerMotion&);

    // ZT Walk Cycle on an outer precomp layer (2026-12-04). The walk is a pixel
    // warp inside that effect, so the layer's transform never shows it and the
    // physics two comps down stayed still while the body bounced. One entry per
    // outer layer (null = no walk there); at() adds the body's travel, sway and
    // hip bounce at that layer's own time, exactly like a Transform on it.
    const AEGP_StreamSuite5* st = nullptr;
    const AEGP_EffectSuite5* ef = nullptr;
    const AEGP_UtilitySuite6* ut = nullptr;
    AEGP_PluginID pid = 0;
    std::vector<AEGP_EffectRefH> walks;

    void findWalks() {
        if (outer.empty()) return;
        SPBasicSuite* bas = in_data->pica_basicP;
        if (bas->AcquireSuite(kAEGPStreamSuite, kAEGPStreamSuiteVersion5, reinterpret_cast<const void**>(&st)) != kSPNoError) st = nullptr;
        if (bas->AcquireSuite(kAEGPEffectSuite, kAEGPEffectSuiteVersion5, reinterpret_cast<const void**>(&ef)) != kSPNoError) ef = nullptr;
        if (bas->AcquireSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, reinterpret_cast<const void**>(&ut)) != kSPNoError) ut = nullptr;
        if (!st || !ef || !ut || !ef->AEGP_GetLayerNumEffects || !ef->AEGP_GetLayerEffectByIndex ||
            !ef->AEGP_GetInstalledKeyFromLayerEffect || !ef->AEGP_GetEffectMatchName || !ef->AEGP_DisposeEffect ||
            !st->AEGP_GetNewEffectStreamByIndex || !st->AEGP_GetNewStreamValue) return;
        pid = ztpPluginID(ut);
        if (!pid) return;
        walks.assign(outer.size(), nullptr);
        for (size_t k = 0; k < outer.size(); ++k) {
            A_long n = 0;
            if (ef->AEGP_GetLayerNumEffects(outer[k], &n) != A_Err_NONE) continue;
            for (A_long i = 0; i < n && !walks[k]; ++i) {
                AEGP_EffectRefH e = nullptr;
                if (ef->AEGP_GetLayerEffectByIndex(pid, outer[k], i, &e) != A_Err_NONE || !e) continue;
                AEGP_InstalledEffectKey key = 0;
                A_char mn[AEGP_MAX_EFFECT_MATCH_NAME_SIZE] = { 0 };
                AEGP_EffectFlags flags = AEGP_EffectFlags_ACTIVE;
                if (ef->AEGP_GetEffectFlags) ef->AEGP_GetEffectFlags(e, &flags);
                if ((flags & AEGP_EffectFlags_ACTIVE) &&
                    ef->AEGP_GetInstalledKeyFromLayerEffect(e, &key) == A_Err_NONE &&
                    ef->AEGP_GetEffectMatchName(key, mn) == A_Err_NONE &&
                    std::strcmp(mn, "Zink ZT Walk Cycle") == 0) walks[k] = e;
                else ef->AEGP_DisposeEffect(e);
            }
            if (ztpDbgPath()) ztpDbg("  outer %d: walk cycle %s", (int)k, walks[k] ? "found" : "none");
        }
    }
    // Body offset of the walk on outer layer k: layerT = that layer's own time
    // (what the effect sees), compT = the same moment in the comp holding it.
    bool walkOffset(size_t k, const A_Time& layerT, const A_Time& compT, float& ox, float& oy) const {
        if (k >= walks.size() || !walks[k] || !layerT.scale) return false;
        ztwalk::Settings s;
        for (int i = 0; i < ztwalk::kReadCount; ++i) {
            AEGP_StreamRefH sH = nullptr;
            if (st->AEGP_GetNewEffectStreamByIndex(pid, walks[k], ztwalk::kRead[i], &sH) != A_Err_NONE || !sH) return false;
            AEGP_StreamValue2 v; AEFX_CLR_STRUCT(v);
            const bool got = st->AEGP_GetNewStreamValue(pid, sH, AEGP_LTimeMode_CompTime, &compT, FALSE, &v) == A_Err_NONE;
            if (got) { s.v[i] = v.val.one_d; st->AEGP_DisposeStreamValue(&v); }
            st->AEGP_DisposeStream(sH);
            if (!got) return false;
        }
        const double fps = (in_data->time_scale && in_data->time_step)
            ? (double)in_data->time_scale / (double)in_data->time_step : 24.0;
        ztwalk::bodyOffset(s, (double)layerT.value / (double)layerT.scale, fps, ox, oy);
        return (ox == ox) && (oy == oy);
    }

    void findOuter() {
        SPBasicSuite* bas = in_data->pica_basicP;
        const AEGP_CompSuite12* cs = nullptr; const AEGP_ItemSuite9* is = nullptr; const AEGP_ProjSuite6* ps = nullptr;
        if (bas->AcquireSuite(kAEGPCompSuite, kAEGPCompSuiteVersion12, reinterpret_cast<const void**>(&cs)) != kSPNoError) cs = nullptr;
        if (bas->AcquireSuite(kAEGPItemSuite, kAEGPItemSuiteVersion9, reinterpret_cast<const void**>(&is)) != kSPNoError) is = nullptr;
        if (bas->AcquireSuite(kAEGPProjSuite, kAEGPProjSuiteVersion6, reinterpret_cast<const void**>(&ps)) != kSPNoError) ps = nullptr;
        if (cs && is && ps && cs->AEGP_GetItemFromComp && cs->AEGP_GetCompFromItem && is->AEGP_GetFirstProjItem &&
            is->AEGP_GetNextProjItem && is->AEGP_GetItemType && ps->AEGP_GetProjectByIndex &&
            ls->AEGP_GetLayerParentComp && ls->AEGP_GetLayerSourceItem && ls->AEGP_GetCompNumLayers &&
            ls->AEGP_GetCompLayerByIndex && ls->AEGP_ConvertLayerToCompTime) {
            AEGP_ProjectH proj = nullptr;
            if (ps->AEGP_GetProjectByIndex(0, &proj) == A_Err_NONE && proj) {
                AEGP_LayerH cur = layer;
                for (int depth = 0; depth < 4; ++depth) {
                    AEGP_CompH comp = nullptr; AEGP_ItemH compItem = nullptr;
                    if (ls->AEGP_GetLayerParentComp(cur, &comp) != A_Err_NONE || !comp) break;
                    if (cs->AEGP_GetItemFromComp(comp, &compItem) != A_Err_NONE || !compItem) break;
                    AEGP_LayerH found = nullptr;
                    int seen = 0;
                    AEGP_ItemH it = nullptr;
                    if (is->AEGP_GetFirstProjItem(proj, &it) != A_Err_NONE) it = nullptr;
                    while (it && !found) {
                        AEGP_ItemType ty = AEGP_ItemType_NONE;
                        if (is->AEGP_GetItemType(it, &ty) == A_Err_NONE && ty == AEGP_ItemType_COMP && it != compItem) {
                            AEGP_CompH oc = nullptr; A_long nl = 0;
                            if (cs->AEGP_GetCompFromItem(it, &oc) == A_Err_NONE && oc &&
                                ls->AEGP_GetCompNumLayers(oc, &nl) == A_Err_NONE) {
                                for (A_long q = 0; q < nl && !found; ++q) {
                                    AEGP_LayerH L = nullptr; AEGP_ItemH src = nullptr;
                                    if (ls->AEGP_GetCompLayerByIndex(oc, q, &L) == A_Err_NONE && L &&
                                        ls->AEGP_GetLayerSourceItem(L, &src) == A_Err_NONE && src == compItem) {
                                        // Precomp Use picks which placement to follow (innermost level only)
                                        if (depth > 0 || useIndex <= 1 || ++seen >= useIndex) found = L;
                                    }
                                }
                            }
                        }
                        AEGP_ItemH nx = nullptr;
                        if (is->AEGP_GetNextProjItem(proj, it, &nx) != A_Err_NONE) nx = nullptr;
                        it = nx;
                    }
                    ztpDbg("  outer search depth %d: comp=%p item=%p found=%p", depth, (void*)comp, (void*)compItem, (void*)found);
                    if (!found) break;
                    outer.push_back(found);
                    cur = found;
                }
            }
        }
        ztpDbg("  outer suites cs=%d is=%d ps=%d -> %d outer layers", (int)(cs != nullptr), (int)(is != nullptr), (int)(ps != nullptr), (int)outer.size());
        if (ps) bas->ReleaseSuite(kAEGPProjSuite, kAEGPProjSuiteVersion6);
        if (is) bas->ReleaseSuite(kAEGPItemSuite, kAEGPItemSuiteVersion9);
        if (cs) bas->ReleaseSuite(kAEGPCompSuite, kAEGPCompSuiteVersion12);
    }

    static void mul(const A_Matrix4& a, const A_Matrix4& b, A_Matrix4& r) {   // row vectors: p*a*b
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) {
                double v = 0.0;
                for (int k = 0; k < 4; ++k) v += a.mat[i][k] * b.mat[k][j];
                r.mat[i][j] = v;
            }
    }

    bool at(A_long effTime, A_u_long scale, Xf& m) const {
        if (!ok) return false;
        A_Time ct = { 0, 1 };
        A_Matrix4 xf;
        AEFX_CLR_STRUCT(xf);
        if (pf->AEGP_ConvertEffectToCompTime(in_data->effect_ref, effTime,
                                             scale, &ct) != A_Err_NONE) return false;
        if (ls->AEGP_GetLayerToWorldXform(layer, &ct, &xf) != A_Err_NONE) return false;
        size_t outerK = 0;
        for (AEGP_LayerH L : outer) {     // inner comp time = the precomp layer's layer time
            const size_t k = outerK++;
            A_Time oct = { 0, 1 };
            A_Matrix4 xo, r;
            AEFX_CLR_STRUCT(xo);
            const A_Err e1 = ls->AEGP_ConvertLayerToCompTime(L, &ct, &oct);
            const A_Err e2 = e1 ? e1 : ls->AEGP_GetLayerToWorldXform(L, &oct, &xo);
            if (ztpDbgPath()) {
                static int dbgN = 0;
                if (dbgN++ < 6) ztpDbg("  outer at: ct=%ld/%lu e1=%d oct=%ld/%lu e2=%d xo.t=(%.1f,%.1f)", (long)ct.value, (unsigned long)ct.scale, (int)e1, (long)oct.value, (unsigned long)oct.scale, (int)e2, xo.mat[3][0], xo.mat[3][1]);
            }
            if (e1 || e2) break;
            float wx = 0, wy = 0;
            if (walkOffset(k, ct, oct, wx, wy)) {     // in L's layer pixels, before L's own transform
                xf.mat[3][0] += wx; xf.mat[3][1] += wy;
            }
            mul(xf, xo, r); xf = r; ct = oct;
        }
        // row-vector convention: world = [x y z 1] * M; keep the 2D part
        m.a = (float)xf.mat[0][0]; m.b = (float)xf.mat[0][1];
        m.c = (float)xf.mat[1][0]; m.d = (float)xf.mat[1][1];
        m.tx = (float)xf.mat[3][0]; m.ty = (float)xf.mat[3][1];
        // a collapsed or nonsense matrix would poison the solve
        const float det = m.a * m.d - m.b * m.c;
        if (!(det == det) || std::fabs(det) < 1e-6f || !(m.tx == m.tx) || !(m.ty == m.ty)) return false;
        return true;
    }
};

/*
 * THE RIG EDITOR'S MASKS. The editor panel stores a rig on the layer itself as
 * masks named "ZT Bone ...", "ZT Pin ..." and "ZT Round ..." (grammar in
 * ZTFX_Physics.h, physAddMask). This reads every mask's name and outline at the
 * current time and hands them to the header; the header decides what each is.
 *
 * Pattern from ZT_Stretch.cpp readMaskOutline. Everything is acquired and
 * released inside this one call and every function pointer is checked: a host
 * without mask suites (Premiere, the browser preview, zt_clip) just reports
 * "no masks" and the effect behaves exactly as it does with no rig.
 */
// An effect has no AEGP plugin id of its own; registering once gets one.
// Shared by the mask reader (render) and the Edit Rig button (UI thread).
static AEGP_PluginID ztpPluginID(const AEGP_UtilitySuite6* utS) {
    static AEGP_PluginID sPluginID = 0L;
    static std::once_flag sOnce;
    static bool sFailed = false;
    if (!utS || !utS->AEGP_RegisterWithAEGP) return 0L;
    std::call_once(sOnce, [&]() {
        if (utS->AEGP_RegisterWithAEGP(nullptr, "ZT Physics", &sPluginID)) sFailed = true;
    });
    return sFailed ? 0L : sPluginID;
}

static void readMaskRig(PF_InData* in_data, int bones, PhysExtRig& E) {
    if (!in_data || !in_data->pica_basicP || in_data->appl_id == ZT_APPID_PREMIERE) return;
    SPBasicSuite* bas = in_data->pica_basicP;
    if (!bas->AcquireSuite || !bas->ReleaseSuite) return;

    const AEGP_PFInterfaceSuite1* pfS = nullptr;
    const AEGP_MaskSuite6* mkS = nullptr;
    const AEGP_StreamSuite5* stS = nullptr;
    const AEGP_MaskOutlineSuite3* moS = nullptr;
    const AEGP_UtilitySuite6* utS = nullptr;
    const AEGP_DynamicStreamSuite4* dsS = nullptr;
    const AEGP_MemorySuite1* meS = nullptr;

    auto get = [&](const char* name, int ver, const void** out) -> bool {
        if (bas->AcquireSuite(name, ver, out) != kSPNoError || !*out) { *out = nullptr; return false; }
        return true;
    };
    const bool ok =
        get(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1, reinterpret_cast<const void**>(&pfS)) &&
        get(kAEGPMaskSuite, kAEGPMaskSuiteVersion6, reinterpret_cast<const void**>(&mkS)) &&
        get(kAEGPStreamSuite, kAEGPStreamSuiteVersion5, reinterpret_cast<const void**>(&stS)) &&
        get(kAEGPMaskOutlineSuite, kAEGPMaskOutlineSuiteVersion3, reinterpret_cast<const void**>(&moS)) &&
        get(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, reinterpret_cast<const void**>(&utS)) &&
        get(kAEGPDynamicStreamSuite, kAEGPDynamicStreamSuiteVersion4, reinterpret_cast<const void**>(&dsS)) &&
        get(kAEGPMemorySuite, kAEGPMemorySuiteVersion1, reinterpret_cast<const void**>(&meS));
    auto releaseAll = [&]() {
        if (meS) bas->ReleaseSuite(kAEGPMemorySuite, kAEGPMemorySuiteVersion1);
        if (dsS) bas->ReleaseSuite(kAEGPDynamicStreamSuite, kAEGPDynamicStreamSuiteVersion4);
        if (utS) bas->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
        if (moS) bas->ReleaseSuite(kAEGPMaskOutlineSuite, kAEGPMaskOutlineSuiteVersion3);
        if (stS) bas->ReleaseSuite(kAEGPStreamSuite, kAEGPStreamSuiteVersion5);
        if (mkS) bas->ReleaseSuite(kAEGPMaskSuite, kAEGPMaskSuiteVersion6);
        if (pfS) bas->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    };
    if (!ok ||
        !pfS->AEGP_GetEffectLayer || !pfS->AEGP_ConvertEffectToCompTime ||
        !mkS->AEGP_GetLayerNumMasks || !mkS->AEGP_GetLayerMaskByIndex || !mkS->AEGP_DisposeMask ||
        !stS->AEGP_GetNewMaskStream || !stS->AEGP_GetNewStreamValue || !stS->AEGP_DisposeStreamValue ||
        !stS->AEGP_DisposeStream || !stS->AEGP_GetStreamName ||
        !moS->AEGP_GetMaskOutlineNumSegments || !moS->AEGP_IsMaskOutlineOpen ||
        !moS->AEGP_GetMaskOutlineVertexInfo ||
        !utS->AEGP_RegisterWithAEGP || !dsS->AEGP_GetNewStreamRefForMask ||
        !meS->AEGP_LockMemHandle || !meS->AEGP_UnlockMemHandle || !meS->AEGP_FreeMemHandle) {
        releaseAll();
        return;
    }

    const AEGP_PluginID sPluginID = ztpPluginID(utS);
    if (sPluginID == 0L) { releaseAll(); return; }

    AEGP_LayerH layerH = nullptr;
    if (pfS->AEGP_GetEffectLayer(in_data->effect_ref, &layerH) || !layerH) { releaseAll(); return; }
    A_Time compTime = { 0, 1 };
    pfS->AEGP_ConvertEffectToCompTime(in_data->effect_ref, in_data->current_time,
                                      in_data->time_scale, &compTime);

    // UTF-16 stream name -> plain ASCII (anything else becomes '?')
    auto readName = [&](AEGP_StreamRefH sH, char* name) {
        name[0] = 0;
        AEGP_MemHandle memH = nullptr;
        if (stS->AEGP_GetStreamName(sPluginID, sH, 0, &memH) || !memH) return;
        void* ptr = nullptr;
        if (!meS->AEGP_LockMemHandle(memH, &ptr) && ptr) {
            const A_UTF16Char* w = reinterpret_cast<const A_UTF16Char*>(ptr);
            int k = 0;
            for (; k < 158 && w[k]; ++k) name[k] = (w[k] < 128) ? (char)w[k] : '?';
            name[k] = 0;
            meS->AEGP_UnlockMemHandle(memH);
        }
        meS->AEGP_FreeMemHandle(memH);
    };
    auto isRigName = [](const char* name) {
        char a = 0, b2 = 0;
        for (const char* c = name; *c; ++c) {
            char ch = *c;
            if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
            if (ch == ' ' || ch == '_' || ch == '-' || ch == '\t') continue;
            if (!a) a = ch; else { b2 = ch; break; }
        }
        return a == 'z' && b2 == 't';
    };
    // read one mask-outline stream at the current time and hand it to the header
    auto addOutline = [&](AEGP_StreamRefH outlineS, const char* name) {
        AEGP_StreamValue2 sv;
        AEFX_CLR_STRUCT(sv);
        if (stS->AEGP_GetNewStreamValue(sPluginID, outlineS, AEGP_LTimeMode_CompTime, &compTime, 0, &sv)) return;
        AEGP_MaskOutlineValH outlineH = sv.val.mask;
        A_long nSeg = 0;
        A_Boolean isOpen = 1;
        if (outlineH && !moS->AEGP_GetMaskOutlineNumSegments(outlineH, &nSeg) && nSeg > 0) {
            moS->AEGP_IsMaskOutlineOpen(outlineH, &isOpen);
            A_long nVert = isOpen ? nSeg + 1 : nSeg;
            if (nVert > 512) nVert = 512;
            std::vector<PhysMaskVert> V((size_t)nVert);
            bool good = true;
            for (A_long i = 0; i < nVert && good; ++i) {
                AEGP_MaskVertex mv;
                AEFX_CLR_STRUCT(mv);
                if (moS->AEGP_GetMaskOutlineVertexInfo(outlineH, i, &mv)) { good = false; break; }
                // tangents are stored relative to their vertex
                V[(size_t)i].x = (float)mv.x;            V[(size_t)i].y = (float)mv.y;
                V[(size_t)i].inx = (float)mv.tan_in_x;   V[(size_t)i].iny = (float)mv.tan_in_y;
                V[(size_t)i].outx = (float)mv.tan_out_x; V[(size_t)i].outy = (float)mv.tan_out_y;
            }
            if (good) physAddMask(E, name, V.data(), (int)nVert, isOpen ? false : true, bones);
        }
        stS->AEGP_DisposeStreamValue(&sv);
    };

    /*
     * WALK THE LAYER'S OWN STREAM TREE: layer -> "ADBE Mask Parade" -> each
     * "ADBE Mask Atom" -> its name, and its "ADBE Mask Shape" child. The name
     * and the outline come from the SAME stream object, so they cannot be
     * paired wrongly.
     *
     * The first version took the name from AEGP_GetNewStreamRefForMask and the
     * outline from AEGP_GetNewMaskStream on a mask handle from
     * AEGP_GetLayerMaskByIndex. In the first real run (After Effects 26.5) a
     * "ZT Bone" outline arrived under the "ZT Pin" name: the second chain
     * never moved and a pin sat on its centroid. Which of the two calls was
     * one mask off was not pinned down; reading both from one stream removes
     * the question.
     */
    bool walked = false;
    if (dsS->AEGP_GetNewStreamRefForLayer && dsS->AEGP_GetNewStreamRefByMatchname &&
        dsS->AEGP_GetNumStreamsInGroup && dsS->AEGP_GetNewStreamRefByIndex) {
        AEGP_StreamRefH layerS = nullptr, paradeS = nullptr;
        if (!dsS->AEGP_GetNewStreamRefForLayer(sPluginID, layerH, &layerS) && layerS) {
            if (!dsS->AEGP_GetNewStreamRefByMatchname(sPluginID, layerS, "ADBE Mask Parade", &paradeS) && paradeS) {
                A_long nAtoms = 0;
                if (!dsS->AEGP_GetNumStreamsInGroup(paradeS, &nAtoms)) {
                    walked = true;
                    if (nAtoms > 96) nAtoms = 96;
                    for (A_long mi = 0; mi < nAtoms; ++mi) {
                        AEGP_StreamRefH atomS = nullptr;
                        if (dsS->AEGP_GetNewStreamRefByIndex(sPluginID, paradeS, mi, &atomS) || !atomS) continue;
                        char name[160];
                        readName(atomS, name);
                        if (isRigName(name)) {
                            AEGP_StreamRefH shapeS = nullptr;
                            if (!dsS->AEGP_GetNewStreamRefByMatchname(sPluginID, atomS, "ADBE Mask Shape", &shapeS) && shapeS) {
                                addOutline(shapeS, name);
                                stS->AEGP_DisposeStream(shapeS);
                            }
                        }
                        stS->AEGP_DisposeStream(atomS);
                    }
                }
                stS->AEGP_DisposeStream(paradeS);
            }
            stS->AEGP_DisposeStream(layerS);
        }
    }
    // Fallback (older hosts where the walk is unavailable): the mask suite.
    if (!walked) {
        A_long nMasks = 0;
        if (!mkS->AEGP_GetLayerNumMasks(layerH, &nMasks) && nMasks > 0) {
            if (nMasks > 96) nMasks = 96;
            for (A_long mi = 0; mi < nMasks; ++mi) {
                AEGP_MaskRefH maskH = nullptr;
                if (mkS->AEGP_GetLayerMaskByIndex(layerH, mi, &maskH) || !maskH) continue;
                char name[160];
                name[0] = 0;
                AEGP_StreamRefH nameH = nullptr;
                if (!dsS->AEGP_GetNewStreamRefForMask(sPluginID, maskH, &nameH) && nameH) {
                    readName(nameH, name);
                    stS->AEGP_DisposeStream(nameH);
                }
                if (isRigName(name)) {
                    AEGP_StreamRefH streamH = nullptr;
                    if (!stS->AEGP_GetNewMaskStream(sPluginID, maskH, AEGP_MaskStream_OUTLINE, &streamH) && streamH) {
                        addOutline(streamH, name);
                        stS->AEGP_DisposeStream(streamH);
                    }
                }
                mkS->AEGP_DisposeMask(maskH);
            }
        }
    }
    releaseAll();
}

/*
 * THE EDIT RIG BUTTON. Opens the ZT Rig Editor panel (a CEP extension, bundle
 * com.zinktools.rigeditor, Window > Extensions > "ZT Rig Editor") on THIS
 * effect's layer.
 *
 * The effect knows its own layer; ExtendScript does not know which effect was
 * clicked. So the effect resolves comp item ID + 1-based layer index with
 * AEGP and hands them over three ways, each enough on its own:
 *   1. app.settings "ZT Rig Editor"/"target" = "compId,layerIndex,timeMs"
 *      (the panel reads it when it opens, and on every 3 s heartbeat);
 *   2. a CSXS event "com.zinktools.rigeditor.load" (instant if it is open);
 *   3. the Window menu command, run only when the panel is NOT already open
 *      (its heartbeat "alive" is older than 7 s), so a click never toggles an
 *      open panel shut.
 * Nothing in the project is modified (no selection change, no undo entry).
 *
 * mode 0 = the button; mode 1 = Chain Setup was switched to "From Masks": only
 * opens when the layer carries no ZT Bone / Pin / Round mask yet.
 *
 * Fails silently: no AEGP suites (Premiere, the browser preview), no panel
 * installed (findMenuCommandId gives 0), or any script error. About says how
 * to install the panel.
 */
static void openRigEditor(PF_InData* in_data, int mode) {
    if (!in_data || !in_data->pica_basicP || in_data->appl_id == ZT_APPID_PREMIERE) return;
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
        cpS->AEGP_GetItemFromComp && itS->AEGP_GetItemID && utS->AEGP_ExecuteScript &&
        meS->AEGP_FreeMemHandle) {
        const AEGP_PluginID pid = ztpPluginID(utS);
        AEGP_LayerH layerH = nullptr;
        AEGP_CompH compH = nullptr;
        AEGP_ItemH itemH = nullptr;
        A_long layerIdx = -1, itemId = 0;
        if (pid && !pfS->AEGP_GetEffectLayer(in_data->effect_ref, &layerH) && layerH &&
            !lyS->AEGP_GetLayerIndex(layerH, &layerIdx) &&
            !lyS->AEGP_GetLayerParentComp(layerH, &compH) && compH &&
            !cpS->AEGP_GetItemFromComp(compH, &itemH) && itemH &&
            !itS->AEGP_GetItemID(itemH, &itemId) && layerIdx >= 0) {
            static const char* kScript = R"JS((function(){var S="ZT Rig Editor",C=%ld,L=%ld,M=%d,i;try{
if(M==1){var c=null;for(i=1;i<=app.project.numItems;i++){var it=app.project.item(i);if(it instanceof CompItem&&it.id==C){c=it;break;}}
if(!c||L<1||L>c.numLayers)return "nolayer";var mp=c.layer(L).property("ADBE Mask Parade");
if(mp)for(i=1;i<=mp.numProperties;i++){var n=String(mp.property(i).name).toLowerCase().replace(/[\s_\-]/g,"");
if(n.indexOf("ztbone")==0||n.indexOf("ztpin")==0||n.indexOf("ztround")==0)return "hasrig";}}
var now=new Date().getTime();app.settings.saveSetting(S,"target",C+","+L+","+now);
var alive=0;try{if(app.settings.haveSetting(S,"alive"))alive=parseFloat(app.settings.getSetting(S,"alive"))||0;}catch(e1){}
try{if(typeof CSXSEvent=="undefined")new ExternalObject("lib:PlugPlugExternalObject");
var ev=new CSXSEvent();ev.type="com.zinktools.rigeditor.load";ev.data=C+","+L+","+now;ev.dispatch();}catch(e2){}
if(now-alive<7000&&now-alive>=0)return "sent";
var id=app.findMenuCommandId(S);if(!(id>0))return "nopanel";app.executeCommand(id);return "opened";
}catch(e){return "error";}})())JS";
            char script[2048];
            const int nw = std::snprintf(script, sizeof(script), kScript,
                                         (long)itemId, (long)(layerIdx + 1), mode);
            if (nw <= 0 || nw >= (int)sizeof(script)) script[0] = 0;
            if (script[0]) {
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

static PF_Err UserChangedParam(PF_InData* in_data, PF_OutData* out_data,
                               PF_ParamDef* params[], void* extra) {
    const PF_UserChangedParamExtra* ex = reinterpret_cast<const PF_UserChangedParamExtra*>(extra);
    if (!ex) return PF_Err_NONE;
    if (ex->param_index == PX_EDIT_RIG) {
        openRigEditor(in_data, 0);
    } else if (ex->param_index == PX_SETUP && params && params[PX_SETUP] &&
               params[PX_SETUP]->u.pd.value == PH_SETUP_MASKS) {
        openRigEditor(in_data, 1);
    }
    return PF_Err_NONE;
}

static inline float slider(PF_ParamDef* params[], int id) { return (float)params[id]->u.fs_d.value; }
static inline float angleRad(PF_ParamDef* params[], int id) {
    return (float)FIX_2_FLOAT(params[id]->u.ad.value) * kPI / 180.0f;
}

/*
 * Puppet pins above this effect, read over the history window (AEGP streams).
 * A non-Smart effect gets the RAW layer when it checks out past frames, so the
 * Puppet deformation is invisible in the pixels of the history; the pins
 * themselves are not. Every "ADBE FreePin3" before the first ZT Physics on the
 * layer is walked: ARAP group > meshes > Deform > pins > Position. Values are
 * post-expression (pins driven by ZT Physics Chains expressions count too).
 * H.count = A samples back, H.count itself = the evaluated time.
 */
static void readPuppetPins(PF_InData* in_data, A_long evalTime, A_long tStep, A_u_long scale,int A, PhysPinHistory& H) {
    H.nPins = 0; H.count = 0; H.x.clear(); H.y.clear();
    if (!in_data || !in_data->pica_basicP || in_data->appl_id == ZT_APPID_PREMIERE || A < 1) return;
    SPBasicSuite* bas = in_data->pica_basicP;
    if (!bas->AcquireSuite || !bas->ReleaseSuite) return;
    const AEGP_PFInterfaceSuite1* pfS = nullptr;
    const AEGP_StreamSuite5* stS = nullptr;
    const AEGP_UtilitySuite6* utS = nullptr;
    const AEGP_DynamicStreamSuite4* dsS = nullptr;
    auto get = [&](const char* name, int ver, const void** out) -> bool {
        if (bas->AcquireSuite(name, ver, out) != kSPNoError || !*out) { *out = nullptr; return false; }
        return true;
    };
    const bool ok =
        get(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1, reinterpret_cast<const void**>(&pfS)) &&
        get(kAEGPStreamSuite, kAEGPStreamSuiteVersion5, reinterpret_cast<const void**>(&stS)) &&
        get(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6, reinterpret_cast<const void**>(&utS)) &&
        get(kAEGPDynamicStreamSuite, kAEGPDynamicStreamSuiteVersion4, reinterpret_cast<const void**>(&dsS));
    auto releaseAll = [&]() {
        if (dsS) bas->ReleaseSuite(kAEGPDynamicStreamSuite, kAEGPDynamicStreamSuiteVersion4);
        if (utS) bas->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
        if (stS) bas->ReleaseSuite(kAEGPStreamSuite, kAEGPStreamSuiteVersion5);
        if (pfS) bas->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    };
    if (!ok || !pfS->AEGP_GetEffectLayer || !pfS->AEGP_ConvertEffectToCompTime ||
        !stS->AEGP_GetNewStreamValue || !stS->AEGP_DisposeStreamValue || !stS->AEGP_DisposeStream ||
        !dsS->AEGP_GetNewStreamRefForLayer || !dsS->AEGP_GetNumStreamsInGroup || !dsS->AEGP_GetNewStreamRefByIndex ||
        !dsS->AEGP_GetNewStreamRefByMatchname || !dsS->AEGP_GetMatchName || !utS->AEGP_RegisterWithAEGP) {
        releaseAll(); return;
    }
    const AEGP_PluginID pid = ztpPluginID(utS);
    AEGP_LayerH layerH = nullptr;
    if (pid == 0L || pfS->AEGP_GetEffectLayer(in_data->effect_ref, &layerH) || !layerH) { releaseAll(); return; }

    std::vector<AEGP_StreamRefH> pins;                 // Position streams, disposed at the end
    auto child = [&](AEGP_StreamRefH parent, const char* mn) -> AEGP_StreamRefH {
        AEGP_StreamRefH s = nullptr;
        if (dsS->AEGP_GetNewStreamRefByMatchname(pid, parent, mn, &s) != A_Err_NONE) return nullptr;
        return s;
    };
    auto count = [&](AEGP_StreamRefH g) -> A_long {
        A_long n = 0;
        if (dsS->AEGP_GetNumStreamsInGroup(g, &n) != A_Err_NONE) return 0;
        return n;
    };
    AEGP_StreamRefH root = nullptr, parade = nullptr;
    if (dsS->AEGP_GetNewStreamRefForLayer(pid, layerH, &root) == A_Err_NONE && root) {
        parade = child(root, "ADBE Effect Parade");
        if (parade) {
            const A_long nfx = count(parade);
            for (A_long e = 0; e < nfx; ++e) {
                AEGP_StreamRefH fx = nullptr;
                if (dsS->AEGP_GetNewStreamRefByIndex(pid, parade, e, &fx) != A_Err_NONE || !fx) continue;
                A_char mn[AEGP_MAX_STREAM_MATCH_NAME_SIZE] = { 0 };
                dsS->AEGP_GetMatchName(fx, mn);
                const bool self = std::strcmp(mn, "Zink ZT Physics") == 0;
                if (!self && std::strcmp(mn, "ADBE FreePin3") == 0) {
                    AEGP_StreamRefH arap = child(fx, "ADBE FreePin3 ARAP Group");
                    AEGP_StreamRefH meshes = arap ? child(arap, "ADBE FreePin3 Mesh Group") : nullptr;
                    const A_long nm = meshes ? count(meshes) : 0;
                    for (A_long m = 0; m < nm; ++m) {
                        const int meshId=int(pins.size());
                        AEGP_StreamRefH mesh = nullptr;
                        if (dsS->AEGP_GetNewStreamRefByIndex(pid, meshes, m, &mesh) != A_Err_NONE || !mesh) continue;
                        AEGP_StreamRefH deform = child(mesh, "ADBE FreePin3 PosPins");
                        const A_long np = deform ? count(deform) : 0;
                        for (A_long q = 0; q < np && pins.size() < 256; ++q) {
                            AEGP_StreamRefH atom = nullptr;
                            if (dsS->AEGP_GetNewStreamRefByIndex(pid, deform, q, &atom) != A_Err_NONE || !atom) continue;
                            AEGP_StreamRefH pos = child(atom, "ADBE FreePin3 PosPin Position");
                            if (pos) {pins.push_back(pos);H.mesh.push_back(meshId);}
                            stS->AEGP_DisposeStream(atom);
                        }
                        if (deform) stS->AEGP_DisposeStream(deform);
                        stS->AEGP_DisposeStream(mesh);
                    }
                    if (meshes) stS->AEGP_DisposeStream(meshes);
                    if (arap) stS->AEGP_DisposeStream(arap);
                }
                stS->AEGP_DisposeStream(fx);
                if (self) break;                              // only what is ABOVE this effect
            }
            stS->AEGP_DisposeStream(parade);
        }
        stS->AEGP_DisposeStream(root);
    }
    if (!pins.empty()) {
        const int np = (int)pins.size();
        H.nPins = np; H.count = A;
        H.x.resize((size_t)(A + 1) * np); H.y.resize((size_t)(A + 1) * np);
        H.bindX.resize(np);H.bindY.resize(np);
        std::vector<char> valid(np);
        for (int k = A; k >= -1; --k) {
            const A_long tk = k<0 ? 0 : evalTime - (A_long)(A - k) * tStep;
            A_Time ct = { 0, 1 };
            const bool timeOK=!pfS->AEGP_ConvertEffectToCompTime(in_data->effect_ref, tk, scale, &ct);
            for (int q = 0; q < np; ++q) {
                AEGP_StreamValue2 v;
                AEFX_CLR_STRUCT(v);
                bool got=timeOK && !stS->AEGP_GetNewStreamValue(pid,pins[q],AEGP_LTimeMode_CompTime,&ct,FALSE,&v);
                const size_t next=size_t(std::min(A,k+1))*np+q;
                float x=H.x[next],y=H.y[next];
                if(got){if(std::isfinite(v.val.two_d.x)&&std::isfinite(v.val.two_d.y)){
                    x=float(v.val.two_d.x);y=float(v.val.two_d.y);if(k==A)valid[q]=1;
                }stS->AEGP_DisposeStreamValue(&v);}
                if(k<0){H.bindX[q]=x;H.bindY[q]=y;}
                else {H.x[size_t(k)*np+q]=x;H.y[size_t(k)*np+q]=y;}
            }
        }
        // Only publish pins whose current position was actually available.
        int kept=0;for(char ok:valid)kept+=ok;
        if(kept!=np){
            for(int k=0;k<=A;k++){int col=0;for(int q=0;q<np;q++)if(valid[q]){
                H.x[size_t(k)*kept+col]=H.x[size_t(k)*np+q];H.y[size_t(k)*kept+col++]=H.y[size_t(k)*np+q];
            }}
            int col=0;for(int q=0;q<np;q++)if(valid[q]){H.bindX[col]=H.bindX[q];H.bindY[col]=H.bindY[q];H.mesh[col++]=H.mesh[q];}
            H.bindX.resize(kept);H.bindY.resize(kept);H.mesh.resize(kept);H.nPins=kept;
        }
    }
    for (AEGP_StreamRefH s : pins) stS->AEGP_DisposeStream(s);
    releaseAll();
}

// Copy Settings From: what the "main" Physics hands to the others.
static const int kCopySliders[] = { PX_AMOUNT, PX_INERTIA, PX_STRENGTH, PX_SHAPE_HOLD, PX_DAMPING, PX_MASS,
    PX_TIP_WEIGHT, PX_TIP_LOOSE, PX_FALLOFF_CURVE, PX_STRETCH, PX_BEND_LIMIT, PX_GRAVITY,
    PX_SW_STRENGTH, PX_SW_BEND, PX_SW_TIP_BOOST, PX_SW_SPEED, PX_SW_LAG, PX_SW_CURL, PX_SW_PHASE_VAR,
    PX_WIND_FORCE, PX_GUST, PX_GUST_SPEED, PX_GUST_TRAVEL, PX_SIM_SPEED, PX_AIR_DRAG, PX_WIND_SWIRL };
static const int kCopyAngles[] = { PX_GRAVITY_DIR, PX_WIND_DIR };

static PF_Err Render(PF_InData* in_data, PF_OutData* out_data,
                     PF_ParamDef* params[], PF_LayerDef* output) {
    Img src, dst;
    src.init(&params[PX_INPUT]->u.ld);
    dst.init(output);
    if (dst.w <= 0 || dst.h <= 0 || !dst.base) return PF_Err_NONE;
    if (src.w <= 0 || src.h <= 0 || !src.base) {
        for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);
        return PF_Err_NONE;
    }

    const float ds = dsx(in_data);
    const float invDs = 1.0f / (ds > 0.0f ? ds : 1.0f);
    const int ox = in_data->output_origin_x, oy = in_data->output_origin_y;

    // ---- Copy Settings From (v3): a "main" ZT Physics on another layer drives
    //      this one's dynamics, forces and sway. Its values are read at this
    //      time and written into this render's param copies before P is built.
    ZtpLink link(in_data);
    if (link.ok) {
        AEGP_LayerH mainL = link.layerFromParam(PX_SETTINGS_FROM);
        if (mainL && mainL != link.layer) {
            AEGP_EffectRefH mainE = link.findEffect(mainL, "Zink ZT Physics");
            if (mainE) {
                A_Time ct; link.compTime(in_data->current_time, in_data->time_scale, ct);
                double v = 0.0;
                for (int id : kCopySliders) if (link.read1D(mainE, id, ct, v)) params[id]->u.fs_d.value = v;
                for (int id : kCopyAngles)  if (link.read1D(mainE, id, ct, v)) params[id]->u.ad.value = FLOAT2FIX(v);
                if (link.read1D(mainE, PX_PRESET, ct, v)) params[PX_PRESET]->u.pd.value = (A_long)(v + 0.5);
                link.efS->AEGP_DisposeEffect(mainE);
            }
        }
    }

    // ---- parameters (everything in full-resolution units) ----
    PhysParams P;
    P.preset    = params[PX_PRESET]->u.pd.value;
    P.amount    = slider(params, PX_AMOUNT) / 100.0f;

    P.setup     = params[PX_SETUP]->u.pd.value;
    P.maxChains = (int)(slider(params, PX_MAX_CHAINS) + 0.5f);
    P.bones     = (int)(slider(params, PX_BONES) + 0.5f);
    P.rootSide  = params[PX_ROOT_SIDE]->u.pd.value;
    P.rootPtX   = (float)FIX_2_FLOAT(params[PX_ROOT_POINT]->u.td.x_value) * invDs;
    P.rootPtY   = (float)FIX_2_FLOAT(params[PX_ROOT_POINT]->u.td.y_value) * invDs;
    P.alphaThresh = slider(params, PX_ALPHA_THRESH) / 100.0f;
    P.minShape  = slider(params, PX_MIN_SHAPE) / 100.0f;
    P.rootDepth = slider(params, PX_ROOT_DEPTH) / 100.0f;
    for (int m = 0; m < PH_MANUAL; ++m) {
        P.manOn[m] = params[PX_M1_ON + m * 3]->u.bd.value != 0;
        P.manRx[m] = (float)FIX_2_FLOAT(params[PX_M1_ROOT + m * 3]->u.td.x_value) * invDs;
        P.manRy[m] = (float)FIX_2_FLOAT(params[PX_M1_ROOT + m * 3]->u.td.y_value) * invDs;
        P.manTx[m] = (float)FIX_2_FLOAT(params[PX_M1_TIP + m * 3]->u.td.x_value) * invDs;
        P.manTy[m] = (float)FIX_2_FLOAT(params[PX_M1_TIP + m * 3]->u.td.y_value) * invDs;
    }

    P.inertia   = slider(params, PX_INERTIA) / 100.0f;
    P.strength  = slider(params, PX_STRENGTH) / 100.0f;
    P.shapeHold = slider(params, PX_SHAPE_HOLD) / 100.0f;
    P.damping   = slider(params, PX_DAMPING) / 100.0f;
    P.mass      = slider(params, PX_MASS);
    P.tipWeight = slider(params, PX_TIP_WEIGHT) / 100.0f;
    P.tipLoose  = slider(params, PX_TIP_LOOSE) / 100.0f;
    P.falloffCurve = slider(params, PX_FALLOFF_CURVE);
    P.stretch   = slider(params, PX_STRETCH) / 100.0f;
    P.bendLimit = slider(params, PX_BEND_LIMIT) * kPI / 180.0f;
    P.gravity   = slider(params, PX_GRAVITY) / 100.0f;
    P.gravDir   = angleRad(params, PX_GRAVITY_DIR);
    P.window    = std::min(240, std::max(8, (int)(slider(params, PX_WINDOW) + 0.5f)));
    P.hold      = std::min(3, std::max(1, (int)params[PX_HOLD]->u.pd.value));
    P.stagger   = slider(params, PX_STAGGER);
    P.variation = slider(params, PX_VARIATION) / 100.0f;
    P.seed      = (int)(slider(params, PX_SEED) + 0.5f);

    const int motionSrc = params[PX_MOTION_SRC]->u.pd.value;
    P.motionScale = slider(params, PX_MOTION_SCALE) / 100.0f;
    P.rotResp   = slider(params, PX_ROT_RESP) / 100.0f;
    P.pvMode    = params[PX_PV_MODE]->u.pd.value;
    P.pvAmount  = slider(params, PX_PV_AMOUNT);
    P.pvSpeed   = slider(params, PX_PV_SPEED);
    P.pvLoop    = params[PX_PV_LOOP]->u.pd.value;
    P.pvLoopLen = slider(params, PX_PV_LOOP_LEN);
    P.pvStart   = slider(params, PX_PV_START);

    P.swStrength = slider(params, PX_SW_STRENGTH) * kPI / 180.0f;
    P.swBend    = slider(params, PX_SW_BEND);
    P.swTipBoost = slider(params, PX_SW_TIP_BOOST) / 100.0f;
    P.swSpeed   = slider(params, PX_SW_SPEED);
    P.swLag     = slider(params, PX_SW_LAG);
    P.swCurl    = slider(params, PX_SW_CURL) * kPI / 180.0f;
    P.swPhaseVar = slider(params, PX_SW_PHASE_VAR) / 100.0f;

    P.windDir   = angleRad(params, PX_WIND_DIR);
    P.windForce = slider(params, PX_WIND_FORCE) / 100.0f;
    P.gust      = slider(params, PX_GUST) / 100.0f;
    P.gustSpeed = slider(params, PX_GUST_SPEED);
    P.gustTravel = slider(params, PX_GUST_TRAVEL);

    P.collide   = params[PX_COLLIDE]->u.bd.value != 0;
    P.colX      = (float)FIX_2_FLOAT(params[PX_COL_CENTRE]->u.td.x_value) * invDs;
    P.colY      = (float)FIX_2_FLOAT(params[PX_COL_CENTRE]->u.td.y_value) * invDs;
    P.colR      = slider(params, PX_COL_RADIUS);

    P.influence = params[PX_INFLUENCE]->u.pd.value;
    P.radius    = slider(params, PX_RADIUS);
    P.radFalloff = slider(params, PX_RAD_FALLOFF);
    P.rootBlend = slider(params, PX_ROOT_BLEND) / 100.0f;
    P.volume    = slider(params, PX_VOLUME) / 100.0f;
    P.feather   = slider(params, PX_FEATHER);
    P.meshPx    = slider(params, PX_MESH);

    P.showBones = params[PX_SHOW_BONES]->u.bd.value != 0;
    const PF_Pixel bc = params[PX_BONE_COLOUR]->u.cd.value;
    P.boneR = bc.red; P.boneG = bc.green; P.boneB = bc.blue;
    P.boneSize  = slider(params, PX_BONE_SIZE) / 100.0f;
    P.boneOpacity = slider(params, PX_BONE_OPACITY) / 100.0f;
    P.dimArt    = slider(params, PX_DIM_ART) / 100.0f;
    P.composite = params[PX_COMPOSITE]->u.pd.value;
    P.mix       = slider(params, PX_MIX) / 100.0f;

    P.artSmooth = slider(params, PX_ART_SMOOTH) / 100.0f;
    P.bodyType  = params[PX_BODY_TYPE]->u.pd.value;
    P.roundRatio = slider(params, PX_ROUND_RATIO);
    P.roundAmount = slider(params, PX_ROUND_AMOUNT) / 100.0f;
    P.bulge     = slider(params, PX_BULGE) / 100.0f;
    P.profile   = slider(params, PX_PROFILE) / 100.0f;
    P.coreSize  = slider(params, PX_CORE_SIZE) / 100.0f;
    P.squash    = slider(params, PX_SQUASH) / 100.0f;
    P.keepVolume = slider(params, PX_KEEP_VOLUME) / 100.0f;
    P.wobble    = slider(params, PX_WOBBLE) / 100.0f;
    P.handleFalloff = slider(params, PX_HANDLE_FALLOFF);
    P.anchorMotion = params[PX_PRESET_SPACE]->u.pd.value != 2;
    P.handleReach = slider(params, PX_HANDLE_REACH);
    P.pinSoft   = slider(params, PX_PIN_SOFT);
    P.anchorFeather = slider(params, PX_ANCHOR_FEATHER);
    P.anchorFade    = params[PX_ANCHOR_FADE]->u.pd.value;

    // ---- v3 forces ----
    P.simSpeed  = slider(params, PX_SIM_SPEED);
    P.airDrag   = slider(params, PX_AIR_DRAG) / 100.0f;
    P.windSwirl = slider(params, PX_WIND_SWIRL) / 100.0f;
    P.floorOn   = params[PX_FLOOR]->u.bd.value != 0;
    P.floorX    = (float)FIX_2_FLOAT(params[PX_FLOOR_POINT]->u.td.x_value) * invDs;
    P.floorY    = (float)FIX_2_FLOAT(params[PX_FLOOR_POINT]->u.td.y_value) * invDs;
    P.floorAng  = angleRad(params, PX_FLOOR_ANGLE);
    P.floorBounce = slider(params, PX_FLOOR_BOUNCE) / 100.0f;
    P.colMargin = slider(params, PX_COLLIDE_MARGIN);
    P.targetOn  = params[PX_TARGET]->u.bd.value != 0;
    P.targetX   = (float)FIX_2_FLOAT(params[PX_TARGET_POINT]->u.td.x_value) * invDs;
    P.targetY   = (float)FIX_2_FLOAT(params[PX_TARGET_POINT]->u.td.y_value) * invDs;
    P.targetStrength = slider(params, PX_TARGET_STRENGTH) / 100.0f;

    // ---- v3.1 layer links: points that follow another layer (a null, a hand, a fan)
    if (link.ok) {
        A_Time ctL; link.compTime(in_data->current_time, in_data->time_scale, ctL);
        float lx, ly;
        AEGP_LayerH tl = link.layerFromParam(PX_TARGET_LAYER);
        if (tl && tl != link.layer && link.layerPointIn(tl, ctL, lx, ly)) { P.targetOn = true; P.targetX = lx; P.targetY = ly; }
        AEGP_LayerH fl = link.layerFromParam(PX_FLOOR_LAYER);
        if (fl && fl != link.layer && link.layerPointIn(fl, ctL, lx, ly)) { P.floorOn = true; P.floorX = lx; P.floorY = ly; }
        AEGP_LayerH cl = link.layerFromParam(PX_COL_LAYER);
        if (cl && cl != link.layer && link.layerPointIn(cl, ctL, lx, ly)) { P.collide = true; P.colX = lx; P.colY = ly; }
        AEGP_LayerH wl = link.layerFromParam(PX_WIND_LAYER);
        if (wl && wl != link.layer && link.layerPointIn(wl, ctL, lx, ly)) {
            // the fan blows from its anchor toward this layer's middle (comp space)
            const float mx = src.w * 0.5f * invDs, my = src.h * 0.5f * invDs;
            float fx, fy, mxc, myc;
            if (link.toComp(ctL, lx, ly, fx, fy) && link.toComp(ctL, mx, my, mxc, myc)) {
                const float dx = mxc - fx, dy = myc - fy;
                if (dx * dx + dy * dy > 1.0f) P.windDir = std::atan2(dy, dx) + kPI * 0.5f;
            }
        }
    }

    // Collide With Layer: the chosen layer's alpha (at this time) becomes a
    // coarse signed distance field in THIS layer's full-res px, through both
    // layers' world transforms, so a body on another layer keeps hair / cloth
    // outside it even when the two layers are scaled or placed differently.
    PhysSdf colSdf;
    {
        PF_ParamDef ck;
        AEFX_CLR_STRUCT(ck);
        const bool smartCol = params[PX_COLLIDE_LAYER]->u.ld.data != nullptr;   // Smart path: already checked out
        if (smartCol || PF_CHECKOUT_PARAM(in_data, PX_COLLIDE_LAYER, in_data->current_time, in_data->time_step,
                              in_data->time_scale, &ck) == PF_Err_NONE) {
            PF_LayerDef* L = smartCol ? &params[PX_COLLIDE_LAYER]->u.ld : &ck.u.ld;
            // the layer itself as its own "body" would push every bone out of itself
            const bool selfPick = link.ok && link.layerFromParam(PX_COLLIDE_LAYER) == link.layer;
            if (!selfPick && L->data && L->width > 1 && L->height > 1) {
                Xf ourToOther;                     // our full-res px -> other layer full-res px
                bool mapped = false;
                if (link.ok) {
                    AEGP_LayerH other = link.layerFromParam(PX_COLLIDE_LAYER);
                    A_Time ct; link.compTime(in_data->current_time, in_data->time_scale, ct);
                    A_Matrix4 mo, mt;
                    Xf inv;
                    if (other && link.world(link.layer, ct, mo) && link.world(other, ct, mt) &&
                        ztpXfInv(ztpXfFromMat(mt), inv)) {
                        ourToOther = ztpXfMul(ztpXfFromMat(mo), inv);
                        mapped = true;
                    }
                }
                (void)mapped;                      // unmapped: same size and place (identity)
                const int cell = std::max(1, (int)std::ceil((double)std::max(L->width, L->height) / 200.0));
                const int GW = (L->width + cell - 1) / cell, GH = (L->height + cell - 1) / cell;
                std::vector<unsigned char> inside((size_t)GW * GH, 0);
                const bool deep = PF_WORLD_IS_DEEP(L) != 0;
                for (int gy = 0; gy < GH; ++gy)
                    for (int gx = 0; gx < GW; ++gx) {
                        const int x = std::min(L->width - 1, gx * cell + cell / 2);
                        const int y = std::min(L->height - 1, gy * cell + cell / 2);
                        const char* row = reinterpret_cast<const char*>(L->data) + (size_t)y * L->rowbytes;
                        const float a = deep ? reinterpret_cast<const PF_Pixel16*>(row)[x].alpha / 32768.0f
                                             : reinterpret_cast<const PF_Pixel8*>(row)[x].alpha / 255.0f;
                        inside[(size_t)gy * GW + gx] = a > 0.5f ? 1 : 0;
                    }
                colSdf.build(inside, GW, GH);
                // our full-res px -> other full-res px -> its checkout px (downsampled) -> cells
                const float toCell = ds / (float)cell;
                Xf g = ourToOther;
                g.a *= toCell; g.b *= toCell; g.c *= toCell; g.d *= toCell; g.tx *= toCell; g.ty *= toCell;
                colSdf.toGrid = g;
                const float det = std::fabs(g.a * g.d - g.b * g.c);
                colSdf.pxPerCell = det > 1e-9f ? 1.0f / std::sqrt(det) : 1.0f;
                P.colSdf = &colSdf;
            }
            if (!smartCol) PF_CHECKIN_PARAM(in_data, &ck);
        }
    }
    P.rimHold   = slider(params, PX_RIM_HOLD) / 100.0f;
    P.skirt     = slider(params, PX_SKIRT) / 100.0f;
    for (int m = 0; m < PH_RBM; ++m) {
        P.rbOn[m] = params[PX_RB1_ON + m * 3]->u.bd.value != 0;
        P.rbX[m]  = (float)FIX_2_FLOAT(params[PX_RB1_CENTRE + m * 3]->u.td.x_value) * invDs;
        P.rbY[m]  = (float)FIX_2_FLOAT(params[PX_RB1_CENTRE + m * 3]->u.td.y_value) * invDs;
        P.rbR[m]  = slider(params, PX_RB1_RADIUS + m * 3);
    }

    // ---- motion history: Settle Window past frames up to the evaluated one ----
    const A_long tStep = in_data->time_step > 0 ? in_data->time_step : 1;
    const float fps = (in_data->time_scale && in_data->time_step > 0)
        ? (float)in_data->time_scale / (float)in_data->time_step : 24.0f;
    // Hold: evaluate at the start of the held drawing (floor toward -infinity)
    A_long evalTime = in_data->current_time;
    if (P.hold > 1) {
        const A_long span = tStep * (A_long)P.hold;
        A_long q = evalTime / span;
        if (evalTime < 0 && (evalTime % span) != 0) --q;
        evalTime = q * span;
    }

    // Fast Draft Preview: in Draft quality the settle window is halved and the
    // graph is sampled once per frame (Best quality / the render queue: unchanged).
    const bool draftFast = params[PX_FAST_DRAFT]->u.bd.value != 0 && in_data->quality == PF_Quality_LO;
    if (draftFast) P.window = std::max(8, P.window / 2);
    // Ease In: the physics fades in over the first frames after the layer's in point.
    {
        const float easeF = slider(params, PX_EASE_IN);
        double inSec = 0.0;
        if (easeF > 0.0f && link.inPointSec(inSec)) {
            const double now = in_data->time_scale ? (double)in_data->current_time / in_data->time_scale : 0.0;
            float u = (float)((now - inSec) * fps / easeF);
            u = clampf(u, 0.0f, 1.0f);
            P.poseMix = u * u * (3.0f - 2.0f * u);
        }
    }
    // Controls that never change (no keyframes, no expression) are not read
    // back at every past frame: that was up to ~1000 checkouts per render.
    const bool kickStatic   = link.paramStatic(PX_KICK);
    const bool driverStatic = link.paramStatic(PX_DRIVER);
    const bool freezeStatic = link.paramStatic(PX_FREEZE);

    // The whole simulation as a function of the evaluated time, so Freeze can
    // render the held pose and the live one and blend them on release.
    auto simAt = [&](A_long evalTime, Img& dst, PhysPose* poseOut = nullptr,
                     const PhysPose* blendFrom = nullptr, float blendW = 1.0f, bool simOnly = false) {
    const int W = P.window;
    int sub=(params[PX_GRAPH]->u.pd.value==2 && !draftFast)?std::clamp(int(std::ceil(120.f/fps)),1,4):1;
    const long long maxTick=std::abs((long long)evalTime)+(long long)std::max(W,120)*tStep;
    if(maxTick*sub>INT_MAX || (unsigned long long)in_data->time_scale*sub>UINT_MAX)sub=1;
    const A_u_long graphScale=in_data->time_scale*sub;
    const A_long graphNow=evalTime*sub;
    const int N=W*sub;
    std::vector<PhysMotion> samples((size_t)N + 1);
    // ---- the Rig Editor's masks (pins apply in every Chain Setup) ----
    PhysExtRig ext;
    readMaskRig(in_data, P.bones, ext);
    const bool maskRig = (P.setup == PH_SETUP_MASKS) ||
        ((P.setup == PH_SETUP_EVERY || P.setup == PH_SETUP_LARGEST) &&
         (!ext.chains.empty() || !ext.bodies.empty()));

    const bool wantLayer  = (motionSrc == PHM_AUTO || motionSrc == PHM_LAYER || motionSrc == PHM_ALL);
    // a mask rig is fixed in layer space: there is no artwork to follow, so
    // the (costly) past-frame checkouts are skipped altogether
    const bool wantArt    = !maskRig &&
                            (motionSrc == PHM_AUTO || motionSrc == PHM_ARTWORK || motionSrc == PHM_ALL);
    // a drawn rig follows Puppet / effects above only when asked (Artwork or All):
    // its joints are tracked through the past frames (physArtTrack)
    // (Auto included since 2026-12-01: a walk cycle or video inside the source
    //  moves the pixels, and a still drawing costs only the three-frame probe)
    const bool wantTrack  = maskRig && (motionSrc == PHM_AUTO || motionSrc == PHM_ARTWORK || motionSrc == PHM_ALL);
    AEGP_LayerH driverL = link.ok ? link.layerFromParam(PX_DRIVER_LAYER) : nullptr;
    if (driverL == link.layer) driverL = nullptr;
    const bool wantDriver = (motionSrc == PHM_DRIVER || motionSrc == PHM_ALL) || (driverL && motionSrc == PHM_AUTO);

    if (wantLayer) {
        LayerMotion lm(in_data, params[PX_FOLLOW_OUTER]->u.bd.value != 0, (int)(slider(params, PX_OUTER_USE) + 0.5f));
        // Motion Delay: follow the layer's motion this many frames late (one
        // frame = tStep * sub ticks on the graph clock)
        const A_long delayTicks = (A_long)std::llround((double)slider(params, PX_MOTION_DELAY) * (double)tStep * (double)sub);
        const A_long g0 = graphNow - delayTicks;
        Xf last;
        bool have = lm.at(g0, graphScale, last);
        if (have) {
            samples[(size_t)N].m = last;
            for (int k = N - 1; k >= 0; --k) {
                Xf m;
                if (lm.at(g0 - (A_long)(N - k) * tStep, graphScale, m)) last = m;
                samples[(size_t)k].m = last;      // a failed read repeats its neighbour
            }
        }
        // !have: every sample keeps the identity transform = no layer motion
    }
    // ================= v3 motion add-ons on the layer samples =================
    // sample k's time on the graph clock (Motion Delay included)
    const A_long v3Delay = (A_long)std::llround((double)slider(params, PX_MOTION_DELAY) * (double)tStep * (double)sub);
    auto sampleTicks = [&](int k) -> A_long { return graphNow - v3Delay - (A_long)(N - k) * tStep; };
    auto sampleSec = [&](int k) -> double { return (double)sampleTicks(k) / (double)graphScale; };

    // Cut-Safe: a jump bigger than the limit in one frame is a cut or a snap,
    // not motion; everything before it is treated as already settled.
    {
        const float lim = slider(params, PX_CUT_SAFE);
        if (lim > 0.0f) {
            const float perSample = lim / (float)sub;
            for (int k = N; k >= 1; --k) {
                const Xf& a = samples[(size_t)k].m; const Xf& b = samples[(size_t)k - 1].m;
                const float dt = std::hypot(a.tx - b.tx, a.ty - b.ty);
                const float dm = std::fabs(a.a - b.a) + std::fabs(a.b - b.b) + std::fabs(a.c - b.c) + std::fabs(a.d - b.d);
                if (dt > perSample || dm > 0.35f) {
                    for (int j = 0; j < k; ++j) samples[(size_t)j].m = a;
                    break;
                }
            }
        }
    }

    // Controller Layer: another layer's motion is added as if it were a parent.
    if (link.ok) {
        AEGP_LayerH ctl = link.layerFromParam(PX_CONTROLLER);
        const float cmix = slider(params, PX_CONTROLLER_MIX) / 100.0f;
        if (ctl && ctl != link.layer && cmix > 0.0f) {
            A_Time ctNow; A_Matrix4 Mn;
            if (link.compTime(sampleTicks(N), graphScale, ctNow) && link.world(ctl, ctNow, Mn)) {
                Xf inv;
                if (ztpXfInv(ztpXfFromMat(Mn), inv)) {
                    for (int k = 0; k <= N; ++k) {
                        A_Time ct; A_Matrix4 Mk;
                        if (!link.compTime(sampleTicks(k), graphScale, ct) || !link.world(ctl, ct, Mk)) continue;
                        const Xf rel = ztpXfLerpId(ztpXfMul(inv, ztpXfFromMat(Mk)), cmix);
                        samples[(size_t)k].m = ztpXfMul(samples[(size_t)k].m, rel);
                    }
                }
            }
        }
    }

    // Hits: Kick keyframes, markers, audio and Walk Cycle steps become a short
    // jolt of the layer that only the physics feels (the layer does not move).
    {
        const float hdir = angleRad(params, PX_KICK_DIR) - kPI * 0.5f;   // 0 deg = up, 180 = down
        const int feel = params[PX_HIT_SHAPE]->u.pd.value;
        auto hitPulse = [feel](double x, double tau) -> float {
            switch (feel) {
            case 2: return ztpPulse(x, tau * 2.4);                                   // Soft
            case 3: return ztpPulse(x, tau) - 0.6f * ztpPulse(x - 4.0 * tau, tau)    // Bouncy: hit, rebound,
                         + 0.3f * ztpPulse(x - 8.0 * tau, tau);                      // smaller hit
            case 4: return 1.4f * ztpPulse(x, tau * 1.6);                            // Heavy
            default: return ztpPulse(x, tau);                                         // Snappy (v3)
            }
        };
        const float hx = std::cos(hdir), hy = std::sin(hdir);
        std::vector<float> jx((size_t)N + 1, 0.0f), jy((size_t)N + 1, 0.0f);
        bool any = false;
        // Kick (keyframed 0..100)
        const float kickPx = slider(params, PX_KICK_STRENGTH);
        if (kickPx > 0.0f && kickStatic) {
            const float v = slider(params, PX_KICK) / 100.0f;      // a constant Kick: same value at every sample
            if (v != 0.0f) for (int k = 0; k <= N; ++k) { jx[(size_t)k] += hx * kickPx * v; jy[(size_t)k] += hy * kickPx * v; any = true; }
        } else if (kickPx > 0.0f) {
            for (int k = 0; k <= N; ++k) {
                PF_ParamDef ck; AEFX_CLR_STRUCT(ck);
                if (PF_CHECKOUT_PARAM(in_data, PX_KICK, sampleTicks(k), tStep, graphScale, &ck) != PF_Err_NONE) continue;
                const float v = (float)ck.u.fs_d.value / 100.0f;
                PF_CHECKIN_PARAM(in_data, &ck);
                if (v != 0.0f) { jx[(size_t)k] += hx * kickPx * v; jy[(size_t)k] += hy * kickPx * v; any = true; }
            }
        }
        // Marker kicks
        const int mk = params[PX_MARKER_KICKS]->u.pd.value;
        const float mPx = slider(params, PX_MARKER_STRENGTH);
        AEGP_LayerH markL = link.ok ? link.layerFromParam(PX_MARKER_LAYER) : nullptr;
        if ((mk > 1 || markL) && mPx > 0.0f && link.ok) {
            std::vector<double> times;
            if (mk > 1) link.markerTimes(mk == 2 || mk == 4, mk == 3 || mk == 4, times);
            if (markL && markL != link.layer) link.markerTimesOf(markL, times);   // e.g. beat markers on the music layer
            for (int k = 0; k <= N && !times.empty(); ++k) {
                const double t = sampleSec(k);
                float a = 0.0f;
                for (double tm : times) if (t >= tm && t - tm < 1.0) a += hitPulse(t - tm, 0.07);
                if (a != 0.0f) { jx[(size_t)k] += hx * mPx * a; jy[(size_t)k] += hy * mPx * a; any = true; }
            }
        }
        // Hit On Layer Start: one kick where the layer begins (a pop-in, a cut-in)
        double inSec = 0.0;
        if (params[PX_HIT_START]->u.bd.value && kickPx > 0.0f && link.inPointSec(inSec)) {
            for (int k = 0; k <= N; ++k) {
                const double t = sampleSec(k);
                if (t >= inSec && t - inSec < 1.0) {
                    const float a = hitPulse(t - inSec, 0.07);
                    jx[(size_t)k] += hx * kickPx * a; jy[(size_t)k] += hy * kickPx * a; any = true;
                }
            }
        }
        // Walk Cycle steps (ZT Walk Cycle on this layer): a downward hit at every footfall
        const float wPx = slider(params, PX_WALK_BOUNCE);
        if (wPx > 0.0f && link.ok) {
            AEGP_EffectRefH wc = link.findEffect(link.layer, "Zink ZT Walk Cycle");
            if (wc) {
                A_Time ct; link.compTime(in_data->current_time, in_data->time_scale, ct);
                double steps = 2.0, offs = 0.0;
                link.read1D(wc, 17, ct, steps);          // Steps / Second
                link.read1D(wc, 18, ct, offs);           // Cycle Offset %
                link.efS->AEGP_DisposeEffect(wc);
                const double cycSec = std::max(0.05, steps) * 0.5, phase0 = offs / 100.0;
                for (int k = 0; k <= N; ++k) {
                    const double t = sampleSec(k);
                    float a = 0.0f;
                    for (int foot = 0; foot < 2; ++foot) {   // left at phase 0, right at 0.5
                        const double ph = foot * 0.5;
                        const double n = std::floor(t * cycSec + phase0 - ph);
                        for (int back = 0; back < 3; ++back) {
                            const double tc = (n - back + ph - phase0) / cycSec;
                            if (t >= tc && t - tc < 1.0) a += hitPulse(t - tc, 0.06);
                        }
                    }
                    if (a != 0.0f) { jy[(size_t)k] += wPx * a; any = true; }   // footfall = down
                }
            }
        }
        // Audio Bounce: loudness (or bass) of the chosen layer's audio
        const float aPx = slider(params, PX_AUDIO_BOUNCE);
        if (aPx > 0.0f) {
            const double t0 = sampleSec(0) - 0.1, t1 = sampleSec(N) + 0.05;
            const A_long sc = 1000;
            const A_long start = (A_long)std::floor(t0 * sc), dur = std::max<A_long>(1, (A_long)std::ceil((t1 - t0) * sc));
            const A_long rate = 22050;
            PF_LayerAudio aud = nullptr;
            if (PF_CHECKOUT_LAYER_AUDIO(in_data, PX_AUDIO_LAYER, start, dur, (A_u_long)sc, (PF_UFixed)((A_u_long)rate << 16), 2, 1, 1, &aud) == PF_Err_NONE && aud) {
                PF_SndSamplePtr data = nullptr; A_long ns = 0;
                if (PF_GET_AUDIO_DATA(in_data, aud, &data, &ns, nullptr, nullptr, nullptr, nullptr) == PF_Err_NONE && data && ns > 0) {
                    const short* smp = reinterpret_cast<const short*>(data);
                    const bool bass = params[PX_AUDIO_MODE]->u.pd.value == 2;
                    const float sens = slider(params, PX_AUDIO_SENS) / 100.0f;
                    // one-pole low-pass for "bass", then an attack/release envelope
                    std::vector<float> env((size_t)ns);
                    const float lpA = bass ? 1.0f - std::exp(-2.0f * kPI * 160.0f / (float)rate) : 1.0f;
                    const float att = 1.0f - std::exp(-1.0f / (0.005f * rate)), rel = 1.0f - std::exp(-1.0f / (0.12f * rate));
                    float lp = 0.0f, e = 0.0f;
                    for (A_long i = 0; i < ns; ++i) {
                        const float x = (float)smp[i] / 32768.0f;
                        lp += (x - lp) * lpA;
                        const float a = std::fabs(lp) * (bass ? 2.5f : 1.0f);
                        e += (a - e) * (a > e ? att : rel);
                        env[(size_t)i] = e;
                    }
                    for (int k = 0; k <= N; ++k) {
                        const double ti = (sampleSec(k) - (double)start / sc) * rate;
                        const A_long i = std::min<A_long>(ns - 1, std::max<A_long>(0, (A_long)ti));
                        const float a = std::min(1.5f, env[(size_t)i] * 3.0f * sens);
                        if (a > 0.0f) { jx[(size_t)k] += hx * aPx * a; jy[(size_t)k] += hy * aPx * a; any = true; }
                    }
                }
                PF_CHECKIN_LAYER_AUDIO(in_data, aud);
            }
        }
        if (any) for (int k = 0; k <= N; ++k) { samples[(size_t)k].m.tx += jx[(size_t)k]; samples[(size_t)k].m.ty += jy[(size_t)k]; }
    }

    if (wantDriver) {
        float lastX = (float)FIX_2_FLOAT(params[PX_DRIVER]->u.td.x_value) * invDs;
        float lastY = (float)FIX_2_FLOAT(params[PX_DRIVER]->u.td.y_value) * invDs;
        for (int k = N; k >= 0; --k) {
            const A_long tk = graphNow - (A_long)(N - k) * tStep;
            if (!driverL && !driverStatic && (k!=N || evalTime!=in_data->current_time)) {
                PF_ParamDef ck;
                AEFX_CLR_STRUCT(ck);
                if (PF_CHECKOUT_PARAM(in_data, PX_DRIVER, tk, tStep, graphScale, &ck)
                        == PF_Err_NONE) {
                    lastX = (float)FIX_2_FLOAT(ck.u.td.x_value) * invDs;
                    lastY = (float)FIX_2_FLOAT(ck.u.td.y_value) * invDs;
                    PF_CHECKIN_PARAM(in_data, &ck);
                }
            } else {
                lastX = (float)FIX_2_FLOAT(params[PX_DRIVER]->u.td.x_value) * invDs;
                lastY = (float)FIX_2_FLOAT(params[PX_DRIVER]->u.td.y_value) * invDs;
            }
            if (driverL) {                        // Driver Layer: its anchor, at each sample time
                A_Time ct; float lx, ly;
                if (link.compTime(tk, graphScale, ct) && link.layerPointIn(driverL, ct, lx, ly)) { lastX = lx; lastY = ly; }
            }
            samples[(size_t)k].dx = lastX;
            samples[(size_t)k].dy = lastY;
        }
    }

    /*
     * ARTWORK MOTION. The input layer as it was at each of the last few frames
     * (with every effect above this one applied - Puppet included) is checked
     * out and run through the same chain detection, on the ~256 analysis grid.
     * The header matches chain to chain across those frames, so a lock that
     * Puppet swings drags its chain's root and rest pose with it and the
     * simulated chain lags behind.
     *
     * Each checkout makes After Effects render the upstream stack at that
     * time, so this is only done when the Motion Source asks for it, and only
     * over Artwork History frames (the Settle Window may be longer; the older
     * part then holds the oldest artwork sample). A frame that cannot be read
     * takes its newer neighbour's pose. A host that hands back the current
     * frame for every time (the browser preview with a still) costs nothing:
     * the same buffer is never detected twice.
     */
    // Puppet pins above this effect: the real artwork motion (see readPuppetPins)
    PhysPinHistory pinHist;
    pinHist.subdivisions=sub;
    if (wantArt || wantTrack || (maskRig && motionSrc==PHM_AUTO))
        readPuppetPins(in_data, graphNow, tStep, graphScale,
                       // pins are cheap stream reads (no rendering), so they cover the whole
                       // Settle Window: capped at Artwork History, an eased pin move that began
                       // earlier was frozen at its old pose and the reaction started late (2026-12-01)
                       sub*W, pinHist);
    const bool havePins = pinHist.nPins > 0;
    if (havePins && ztpDbgPath()) {
        const int c = pinHist.count, np = pinHist.nPins, sb = std::max(1, pinHist.subdivisions);
        auto px = [&](int k) { k = std::max(0, k); return pinHist.x[(size_t)k * np]; };
        auto py = [&](int k) { k = std::max(0, k); return pinHist.y[(size_t)k * np]; };
        ztpDbg("  pins=%d count=%d sub=%d pin0 now=(%.2f,%.2f) -1f=(%.2f,%.2f) -4f=(%.2f,%.2f)", np, c, sb,
               px(c), py(c), px(c - sb), py(c - sb), px(c - 4 * sb), py(c - 4 * sb));
    }
    if(havePins) {
        for(auto& c:ext.chains)for(int j=0;j<c.n;j++)physPinToCurrent(pinHist,c.x[j],c.y[j]);
        for(auto& b:ext.bodies)physPinToCurrent(pinHist,b.cx,b.cy);
        for(auto& p:ext.pins){physPinToCurrent(pinHist,p.cx,p.cy);for(size_t j=0;j<p.px.size();j++)physPinToCurrent(pinHist,p.px[j],p.py[j]);}
        for(auto& g:ext.rigids){physPinToCurrent(pinHist,g.cx,g.cy);for(size_t j=0;j<g.px.size();j++)physPinToCurrent(pinHist,g.px[j],g.py[j]);}
        for(int j=0;j<PH_MANUAL;j++)if(P.manOn[j]){
            physPinToCurrent(pinHist,P.manRx[j],P.manRy[j]);physPinToCurrent(pinHist,P.manTx[j],P.manTy[j]);
        }
        for(int j=0;j<PH_RBM;j++)if(P.rbOn[j])physPinToCurrent(pinHist,P.rbX[j],P.rbY[j]);
    }

    PhysArtHistory hist;
    if (wantArt) {                       // pins and pixels add up (physArtAddMotion)
        const int A = std::min(120, std::max(4, (int)(slider(params, PX_ART_HISTORY) + 0.5f)));
        hist.frames.resize((size_t)A);
        std::vector<unsigned long long> seenPtr;   // content fingerprints (see ztpFrameHash)
        std::vector<int> seenIdx;
        ZtpPastFrames pf(in_data, src.w, src.h);
        pf.fill = &src; pf.noClassic = gSmartPass;
        unsigned long long nowHash = ztpImgHash(src);
        if (pf.upstream) {               // compare like with like: now through the same pipeline
            Img n;
            const unsigned long long srcHash = nowHash;
            if (pf.get(evalTime, tStep, n) && n.w == src.w && n.h == src.h) nowHash = ztpImgHash(n);
            ztpDbg("  upstream now: world=%dx%d at %d,%d srcHash==upHash %d", pf.lastW, pf.lastH, pf.lastL, pf.lastT, (int)(srcHash == nowHash));
            pf.release();
        }
        const bool still = ztpArtStill(pf, evalTime, tStep, A, src.w, src.h, nowHash);
        int dGot = 0, dSize = 0, dDiff = 0;
        for (int k = A - 1; k >= 0 && !still; --k) {             // newest first
            const A_long tk = evalTime - (A_long)(A - k) * tStep;
            Img past;
            if (!pf.get(tk, tStep, past)) { pf.release(); continue; }
            ++dGot;
            if (past.w != src.w || past.h != src.h) ++dSize;
            if (past.w == src.w && past.h == src.h) {
                const unsigned long long hh = ztpImgHash(past);
                if (hh != nowHash) ++dDiff;
                if (hh != nowHash) {     // the current picture again = no artwork motion
                    int hit = -1;
                    for (size_t q = 0; q < seenPtr.size(); ++q)
                        if (seenPtr[q] == hh) { hit = seenIdx[q]; break; }
                    if (hit >= 0) {
                        hist.frames[(size_t)k] = hist.frames[(size_t)hit];
                    } else {
                        physDetectArt(past, ds, P, hist.frames[(size_t)k]);
                        seenPtr.push_back(hh);
                        seenIdx.push_back(k);
                    }
                }
            }
            pf.release();
        }
        ztpDbg("  art: upstream=%d still=%d got=%d sizeMismatch=%d differ=%d of %d", (int)pf.upstream, (int)still, dGot, dSize, dDiff, A);
    }

    PhysTrackHistory track;
    if (wantTrack) {                     // pins and pixels add up (physArtAddMotion)
        const int A = std::min(120, std::max(4, (int)(slider(params, PX_ART_HISTORY) + 0.5f)));
        const float cell = physTrackCell(src.w, src.h, ds);
        ZtpPastFrames pf(in_data, src.w, src.h);
        pf.fill = &src; pf.noClassic = gSmartPass;
        unsigned long long nowHash = ztpImgHash(src);
        bool nowBuilt = false;
        if (pf.upstream) {               // now through the same pipeline as the past frames
            Img n;
            if (pf.get(evalTime, tStep, n) && n.w == src.w && n.h == src.h) {
                physTrackGridBuild(n, ds, cell, track.now);
                nowHash = ztpImgHash(n);
                nowBuilt = true;
            }
            pf.release();
        }
        if (!nowBuilt) physTrackGridBuild(src, ds, cell, track.now);
        track.frames.resize((size_t)A);
        track.have.assign((size_t)A, 0);
        std::vector<unsigned long long> seenPtr;   // content fingerprints (see ztpFrameHash)
        std::vector<int> seenIdx;
        const bool still = ztpArtStill(pf, evalTime, tStep, A, src.w, src.h, nowHash);
        int dGot = 0, dSize = 0, dDiff = 0;
        for (int k = A - 1; k >= 0 && !still; --k) {             // newest first
            const A_long tk = evalTime - (A_long)(A - k) * tStep;
            Img past;
            if (!pf.get(tk, tStep, past)) { pf.release(); continue; }
            const unsigned long long hh = ztpImgHash(past);
            ++dGot; if (past.w != src.w || past.h != src.h) ++dSize; if (hh != nowHash) ++dDiff;
            if (past.w == src.w && past.h == src.h && hh != nowHash) {
                int hit = -1;
                for (size_t q = 0; q < seenPtr.size(); ++q)
                    if (seenPtr[q] == hh) { hit = seenIdx[q]; break; }
                if (hit >= 0) {
                    track.frames[(size_t)k] = track.frames[(size_t)hit];
                    track.have[(size_t)k] = track.have[(size_t)hit];
                } else {
                    physTrackGridBuild(past, ds, cell, track.frames[(size_t)k]);
                    track.have[(size_t)k] = 1;
                    seenPtr.push_back(hh);
                    seenIdx.push_back(k);
                }
            }
            pf.release();
        }
        ztpDbg("  track: upstream=%d nowFromUpstream=%d still=%d got=%d sizeMismatch=%d differ=%d of %d", (int)pf.upstream, (int)nowBuilt, (int)still, dGot, dSize, dDiff, A);
    }

    PhysInput in;
    in.art = wantArt ? &hist : nullptr;
    in.track = wantTrack ? &track : nullptr;
    in.pins = havePins ? &pinHist : nullptr;
    in.samples = samples.data();
    in.nSamples = N + 1;
    in.subdivisions = sub;
    in.fps = fps;
    in.timeSec = in_data->time_scale ? (double)evalTime / (double)in_data->time_scale : 0.0;

    CutLayerScope part(in_data,params,PX_PART);
    PhysAttachment a;
    if(part.valid()){
        a.part.init(part.ld());a.x=float(FIX_2_FLOAT(params[PX_SOCKET]->u.td.x_value))*invDs;
        a.y=float(FIX_2_FLOAT(params[PX_SOCKET]->u.td.y_value))*invDs;
        if(havePins)physPinToCurrent(pinHist,a.x,a.y);
        a.pivotX=slider(params,PX_PIVOT_X)/100.f;a.pivotY=slider(params,PX_PIVOT_Y)/100.f;
        a.scale=std::max(.01f,slider(params,PX_PART_SCALE)/100.f);
        a.turn=slider(params,PX_PART_ROTATE)/100.f;a.front=params[PX_PART_FRONT]->u.bd.value!=0;
    }
    PhysStats dbgStats;
    physRender(src,dst,ox,oy,ds,P,in,nullptr,poseOut,ztpDbgPath()?&dbgStats:nullptr,ext.empty()?nullptr:&ext,part.valid()?&a:nullptr,
               blendFrom,blendW,simOnly);
    if (ztpDbgPath())
        ztpDbg("follow=%d delay=%.1f", (int)params[PX_FOLLOW_OUTER]->u.bd.value, slider(params, PX_MOTION_DELAY));
    if (ztpDbgPath())
        ztpDbg("t=%ld/%lu eval=%ld src=%dx%d origin=%d,%d motion=%d maskRig=%d wantLayer=%d wantArt=%d wantTrack=%d pins=%d N=%d sub=%d layer0=(%.1f,%.1f) layerNow=(%.1f,%.1f) maxDisp=%.2f identity=%d",
               (long)in_data->current_time, (unsigned long)in_data->time_scale, (long)evalTime, src.w, src.h,
               (int)in_data->pre_effect_source_origin_x, (int)in_data->pre_effect_source_origin_y, motionSrc, (int)maskRig,
               (int)wantLayer, (int)wantArt, (int)wantTrack, pinHist.nPins, N, sub,
               samples[0].m.tx, samples[0].m.ty, samples[(size_t)N].m.tx, samples[(size_t)N].m.ty,
               dbgStats.maxDisp, (int)dbgStats.identity);
    };

    // ---- Freeze & Release (v3): hold the pose from where Freeze turned on,
    //      then ease back to the live simulation over Release frames.
    auto frozenAt = [&](A_long t) -> bool {
        if (freezeStatic) return params[PX_FREEZE]->u.bd.value != 0;
        PF_ParamDef ck; AEFX_CLR_STRUCT(ck);
        if (PF_CHECKOUT_PARAM(in_data, PX_FREEZE, t, tStep, in_data->time_scale, &ck) != PF_Err_NONE) return false;
        const bool f = ck.u.bd.value != 0;
        PF_CHECKIN_PARAM(in_data, &ck);
        return f;
    };
    auto runStart = [&](A_long t) -> A_long {           // first frame of the frozen run that contains t
        A_long s = t;
        if (freezeStatic) return std::min<A_long>(t, 0);  // on for the whole layer: hold from its start
        for (int k = 0; k < 900 && frozenAt(s - tStep); ++k) s -= tStep;
        return s;
    };
    const bool frozenNow = params[PX_FREEZE]->u.bd.value != 0;
    const int releaseFrames = (int)(slider(params, PX_RELEASE) + 0.5f);
    if (frozenNow) {
        simAt(runStart(evalTime), dst);
        return PF_Err_NONE;
    }
    A_long lastFrozen = 0; int since = 0;
    for (int k = 1; k <= releaseFrames; ++k)
        if (frozenAt(evalTime - (A_long)k * tStep)) { lastFrozen = evalTime - (A_long)k * tStep; since = k; break; }
    if (since > 0) {
        // blend the POSES (held -> live), not two finished pictures: no double image
        PhysPose held{};
        simAt(runStart(lastFrozen), dst, &held, nullptr, 1.0f, true);
        float w = (float)since / (float)(releaseFrames + 1);
        w = w * w * (3.0f - 2.0f * w);                  // smooth hand-over
        simAt(evalTime, dst, nullptr, &held, w);
        return PF_Err_NONE;
    }
    simAt(evalTime, dst);
    return PF_Err_NONE;
}

// =============================================================== SmartFX
// The SmartFX path wraps the classic Render: PreRender checks the parameters
// out once, asks for the input / limb / body layers, sizes the output like
// FrameSetup did, and mixes everything the physics reads behind AE's back into
// the cache GUID. SmartRender rebuilds the params[] array and calls Render.
struct ZtpSmartFrame {
    PF_ParamDef vals[PX_NUM_PARAMS];
    PF_LRect src{}, out{};
    bool hasPart = false, hasCol = false;
    PF_Quality quality = PF_Quality_HI;
};
enum { ZTP_CK_INPUT = 0, ZTP_CK_PART = 1, ZTP_CK_COL = 2 };

struct ZtpHash {
    unsigned long long h = 1469598103934665603ULL;
    void bytes(const void* p, size_t n) {
        const unsigned char* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ULL; }
    }
    void f(float v) { bytes(&v, sizeof v); }
    void d(double v) { bytes(&v, sizeof v); }
    void l(long long v) { bytes(&v, sizeof v); }
    void xf(const Xf& m) { f(m.a); f(m.b); f(m.c); f(m.d); f(m.tx); f(m.ty); }
    void mat(const A_Matrix4& m) { for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) d(m.mat[r][c]); }
};

static bool ztpIsLayerParam(int i) {
    switch (i) {
    case PX_INPUT: case PX_PART: case PX_COLLIDE_LAYER: case PX_AUDIO_LAYER: case PX_CONTROLLER:
    case PX_SETTINGS_FROM: case PX_TARGET_LAYER: case PX_FLOOR_LAYER: case PX_COL_LAYER:
    case PX_WIND_LAYER: case PX_DRIVER_LAYER: case PX_MARKER_LAYER:
        return true;
    default: return false;
    }
}

// Everything the frame depends on that AE cannot see: mixed into the GUID.
static void ztpMixDependencies(PF_InData* in_data, PF_ParamDef* params[], ZtpHash& H) {
    const A_long tStep = in_data->time_step > 0 ? in_data->time_step : 1;
    A_long evalTime = in_data->current_time;
    const int hold = std::min(3, std::max(1, (int)params[PX_HOLD]->u.pd.value));
    if (hold > 1) {
        const A_long span = tStep * hold;
        A_long q = evalTime / span;
        if (evalTime < 0 && (evalTime % span) != 0) --q;
        evalTime = q * span;
    }
    const int W = std::min(240, std::max(8, (int)(params[PX_WINDOW]->u.fs_d.value + 0.5)));
    const int delay = (int)std::ceil(params[PX_MOTION_DELAY]->u.fs_d.value);
    const int rel = (int)(params[PX_RELEASE]->u.fs_d.value + 0.5);
    const int frames = W + delay + 2;
    const A_long t0 = evalTime - (A_long)frames * tStep;
    H.l(evalTime);

    ZtpLink link(in_data);
    // this layer's place in the comp (dragging it in time changes the motion)
    if (link.ok) { A_Time ct; if (link.compTime(evalTime, in_data->time_scale, ct)) { H.l(ct.value); H.l((long long)ct.scale); } }
    // the layer's own motion (parents, outer comps) over the window
    {
        LayerMotion lm(in_data, params[PX_FOLLOW_OUTER]->u.bd.value != 0,
                       (int)(params[PX_OUTER_USE]->u.fs_d.value + 0.5));
        for (A_long t = t0; t <= evalTime; t += tStep) { Xf m; if (lm.at(t, in_data->time_scale, m)) H.xf(m); else H.l(-1); }
    }
    // controls read at past frames (only when they can change)
    auto mixParamOverWindow = [&](int id) {
        if (link.paramStatic(id)) return;
        for (A_long t = t0 - (A_long)rel * tStep; t <= evalTime; t += tStep) {
            PF_ParamDef ck; AEFX_CLR_STRUCT(ck);
            if (PF_CHECKOUT_PARAM(in_data, id, t, tStep, in_data->time_scale, &ck) != PF_Err_NONE) continue;
            H.bytes(&ck.u, sizeof(ck.u.td));
            PF_CHECKIN_PARAM(in_data, &ck);
        }
    };
    mixParamOverWindow(PX_KICK);
    mixParamOverWindow(PX_DRIVER);
    mixParamOverWindow(PX_FREEZE);
    if (!link.ok) return;

    A_Time ctNow; link.compTime(in_data->current_time, in_data->time_scale, ctNow);
    // linked layers: which one, and where it is
    const int perFrame[] = { PX_CONTROLLER, PX_DRIVER_LAYER };
    const int nowOnly[]  = { PX_TARGET_LAYER, PX_FLOOR_LAYER, PX_COL_LAYER, PX_WIND_LAYER, PX_COLLIDE_LAYER, PX_AUDIO_LAYER };
    for (int id : perFrame) {
        AEGP_LayerH L = link.layerFromParam(id);
        H.l(L ? 1 : 0);
        if (!L) continue;
        for (A_long t = t0; t <= evalTime; t += tStep) {
            A_Time ct; A_Matrix4 m;
            if (link.compTime(t, in_data->time_scale, ct) && link.world(L, ct, m)) H.mat(m);
            float x, y; if (link.layerPointIn(L, ct, x, y)) { H.f(x); H.f(y); }
        }
    }
    for (int id : nowOnly) {
        AEGP_LayerH L = link.layerFromParam(id);
        H.l(L ? 1 : 0);
        if (!L) continue;
        A_Matrix4 m; if (link.world(L, ctNow, m)) H.mat(m);
        float x, y; if (link.layerPointIn(L, ctNow, x, y)) { H.f(x); H.f(y); }
    }
    // markers (layer, comp, the marker layer) and the in point
    {
        std::vector<double> times;
        link.markerTimes(true, true, times);
        AEGP_LayerH mL = link.layerFromParam(PX_MARKER_LAYER);
        if (mL) link.markerTimesOf(mL, times);
        for (double t : times) H.d(t);
        double inSec = 0.0; if (link.inPointSec(inSec)) H.d(inSec);
    }
    // the main Physics (Copy Settings From)
    AEGP_LayerH mainL = link.layerFromParam(PX_SETTINGS_FROM);
    if (mainL && mainL != link.layer) {
        AEGP_EffectRefH mainE = link.findEffect(mainL, "Zink ZT Physics");
        if (mainE) {
            double v = 0.0;
            if (link.read1D(mainE, PX_PRESET, ctNow, v)) H.d(v);
            for (int id : kCopySliders) if (link.read1D(mainE, id, ctNow, v)) H.d(v);
            for (int id : kCopyAngles)  if (link.read1D(mainE, id, ctNow, v)) H.d(v);
            link.efS->AEGP_DisposeEffect(mainE);
        }
    }
    // ZT Walk Cycle on this layer (Step Bounce)
    if (params[PX_WALK_BOUNCE]->u.fs_d.value > 0.0) {
        AEGP_EffectRefH wc = link.findEffect(link.layer, "Zink ZT Walk Cycle");
        if (wc) {
            double v = 0.0;
            if (link.read1D(wc, 17, ctNow, v)) H.d(v);
            if (link.read1D(wc, 18, ctNow, v)) H.d(v);
            link.efS->AEGP_DisposeEffect(wc);
        }
    }
}

static PF_Err PreRender(PF_InData* in_data, PF_OutData* out_data, PF_PreRenderExtra* extra) {
    std::unique_ptr<ZtpSmartFrame> f(new ZtpSmartFrame());
    std::memset(f->vals, 0, sizeof f->vals);
    f->quality = in_data->quality;
    PF_ParamDef* params[PX_NUM_PARAMS] = {};
    PF_Err err = PF_Err_NONE;
    for (int i = 1; i < PX_NUM_PARAMS && !err; ++i) {
        params[i] = &f->vals[i];
        if (ztpIsLayerParam(i)) continue;
        err = PF_CHECKOUT_PARAM(in_data, i, in_data->current_time, in_data->time_step, in_data->time_scale, &f->vals[i]);
        if (!err) PF_CHECKIN_PARAM(in_data, &f->vals[i]);   // plain values: the copy stays valid
    }
    params[0] = &f->vals[0];
    if (err) return err;

    PF_RenderRequest req = extra->input->output_request;
    req.rect.left = -1000000; req.rect.top = -1000000; req.rect.right = 1000000; req.rect.bottom = 1000000;
    req.channel_mask = PF_ChannelMask_ARGB;
    req.preserve_rgb_of_zero_alpha = TRUE;
    auto bounds = [&](int paramId, int ckId, PF_LRect& rect) -> PF_Err {
        PF_CheckoutResult cr; AEFX_CLR_STRUCT(cr);
        PF_Err e = extra->cb->checkout_layer(in_data->effect_ref, paramId, ckId, &req,
            in_data->current_time, in_data->time_step, in_data->time_scale, &cr);
        if (e) return e;
        rect = cr.max_result_rect;
        return PF_Err_NONE;
    };
    if ((err = bounds(PX_INPUT, ZTP_CK_INPUT, f->src))) return err;
    PF_LRect r{};
    if (!bounds(PX_PART, ZTP_CK_PART, r)) f->hasPart = r.right > r.left && r.bottom > r.top;
    if (!bounds(PX_COLLIDE_LAYER, ZTP_CK_COL, r)) f->hasCol = r.right > r.left && r.bottom > r.top;

    int mX = 0, mY = 0;
    marginFor(in_data, params, mX, mY);
    f->out = f->src;
    if (f->out.right > f->out.left && f->out.bottom > f->out.top) {
        f->out.left -= mX; f->out.top -= mY; f->out.right += mX; f->out.bottom += mY;
    }
    extra->output->max_result_rect = f->out;
    extra->output->result_rect = f->out;            // the whole layer: the simulation is not tiled
    extra->output->solid = FALSE;
    extra->output->flags |= PF_RenderOutputFlag_RETURNS_EXTRA_PIXELS;

    // the cache key: everything read outside the params and the checked-out layers
    ZtpHash H;
    ztpMixDependencies(in_data, params, H);
    if (extra->cb->GuidMixInPtr) extra->cb->GuidMixInPtr(in_data->effect_ref, sizeof H.h, &H.h);

    extra->output->pre_render_data = f.release();
    extra->output->delete_pre_render_data_func = [](void* d) { delete static_cast<ZtpSmartFrame*>(d); };
    (void)out_data;
    return PF_Err_NONE;
}

static PF_Err SmartRender(PF_InData* in_data, PF_OutData* out_data, PF_SmartRenderExtra* extra) {
    const ZtpSmartFrame* f = static_cast<const ZtpSmartFrame*>(extra->input->pre_render_data);
    if (!f) return PF_Err_INTERNAL_STRUCT_DAMAGED;
    PF_EffectWorld* inW = nullptr; PF_EffectWorld* partW = nullptr; PF_EffectWorld* colW = nullptr; PF_EffectWorld* outW = nullptr;
    PF_Err err = extra->cb->checkout_layer_pixels(in_data->effect_ref, ZTP_CK_INPUT, &inW);
    if (err) return err;
    if (f->hasPart && extra->cb->checkout_layer_pixels(in_data->effect_ref, ZTP_CK_PART, &partW)) partW = nullptr;
    if (f->hasCol && extra->cb->checkout_layer_pixels(in_data->effect_ref, ZTP_CK_COL, &colW)) colW = nullptr;
    err = extra->cb->checkout_output(in_data->effect_ref, &outW);
    if (!err && outW && outW->data) {
        if (PF_WORLD_IS_DEEP(outW) || (inW && PF_WORLD_IS_DEEP(inW))) {
            err = PF_Err_BAD_CALLBACK_PARAM;        // 8 bpc only (the effect never claims deep colour)
        } else {
            PF_ParamDef vals[PX_NUM_PARAMS];
            std::memcpy(vals, f->vals, sizeof vals);
            PF_ParamDef* params[PX_NUM_PARAMS];
            for (int i = 0; i < PX_NUM_PARAMS; ++i) params[i] = &vals[i];
            if (inW) vals[PX_INPUT].u.ld = *inW;
            if (partW) vals[PX_PART].u.ld = *partW;
            if (colW) vals[PX_COLLIDE_LAYER].u.ld = *colW;
            // the classic frame: input at the layer's own origin, output offset by the margin
            PF_InData in2 = *in_data;
            if (f->quality == PF_Quality_LO) in2.quality = PF_Quality_LO;
            const PF_LRect& o = f->out;
            const int outL = (outW->width == o.right - o.left) ? o.left : f->src.left - (outW->width - (f->src.right - f->src.left)) / 2;
            const int outT = (outW->height == o.bottom - o.top) ? o.top : f->src.top - (outW->height - (f->src.bottom - f->src.top)) / 2;
            in2.output_origin_x = (A_short)(f->src.left - outL);
            in2.output_origin_y = (A_short)(f->src.top - outT);
            in2.pre_effect_source_origin_x = -f->src.left;
            in2.pre_effect_source_origin_y = -f->src.top;
            gSmartPass = true;
            try { err = Render(&in2, out_data, params, outW); } catch (...) { err = PF_Err_OUT_OF_MEMORY; }
            gSmartPass = false;
        }
    }
    if (colW) extra->cb->checkin_layer_pixels(in_data->effect_ref, ZTP_CK_COL);
    if (partW) extra->cb->checkin_layer_pixels(in_data->effect_ref, ZTP_CK_PART);
    extra->cb->checkin_layer_pixels(in_data->effect_ref, ZTP_CK_INPUT);
    return err;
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
            case PF_Cmd_SMART_PRE_RENDER: err = PreRender(in_data, out_data, static_cast<PF_PreRenderExtra*>(extra)); break;
            case PF_Cmd_SMART_RENDER:     err = SmartRender(in_data, out_data, static_cast<PF_SmartRenderExtra*>(extra)); break;
            case PF_Cmd_USER_CHANGED_PARAM:
                err = UserChangedParam(in_data, out_data, params, extra); break;
            default: break;
        }
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
