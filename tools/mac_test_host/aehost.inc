/*
 * aehost.inc - a minimal After Effects host: LoadLibrary a real .aex and
 * drive GLOBAL_SETUP / PARAMS_SETUP / RENDER with AE closed. Shared by the
 * host-driven tests so the callback boilerplate exists once.
 */
// windows.h defines max/min as macros, which swallow std::max in any test
// that includes this. NOMINMAX must come first.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dlfcn.h>
#include <algorithm>
#include "AEConfig.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_Macros.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>

static const A_u_long TIME_SCALE = 24;

/* ------------------------------------------------------------- the host -- */
static std::vector<PF_ParamDef> g_declared;
static PF_LayerDef g_inputLd;

static PF_Err cbAddParam(PF_ProgPtr, PF_ParamIndex, PF_ParamDefPtr def) {
    if (def) g_declared.push_back(*def);
    return PF_Err_NONE;
}
static PF_Err cbCheckoutParam(PF_ProgPtr, PF_ParamIndex index, A_long,
                              A_long, A_u_long, PF_ParamDef* def) {
    if (!def) return PF_Err_BAD_CALLBACK_PARAM;
    AEFX_CLR_STRUCT(*def);
    def->param_type = PF_Param_LAYER;
    if (index == 0) { def->u.ld = g_inputLd; return PF_Err_NONE; }
    return PF_Err_INVALID_INDEX;
}
static PF_Err cbCheckinParam(PF_ProgPtr, PF_ParamDef*) { return PF_Err_NONE; }
static PF_Err cbAbort(PF_ProgPtr) { return PF_Err_NONE; }
static PF_Err cbProgress(PF_ProgPtr, A_long, A_long) { return PF_Err_NONE; }
static PF_Err cbRegisterUI(PF_ProgPtr, PF_CustomUIInfo*) { return PF_Err_NONE; }
static PF_Err cbCopy(PF_ProgPtr, PF_EffectWorld* src, PF_EffectWorld* dst,
                     PF_Rect*, PF_Rect*) {
    if (!src || !dst || !src->data || !dst->data) return PF_Err_BAD_CALLBACK_PARAM;
    const int w = src->width < dst->width ? src->width : dst->width;
    const int h = src->height < dst->height ? src->height : dst->height;
    for (int y = 0; y < h; ++y)
        std::memcpy((char*)dst->data + (size_t)y * dst->rowbytes,
                    (char*)src->data + (size_t)y * src->rowbytes,
                    sizeof(PF_Pixel) * (size_t)w);
    return PF_Err_NONE;
}
static PF_Err cbFill(PF_ProgPtr, const PF_Pixel* color, const PF_Rect*, PF_EffectWorld* dst) {
    if (!dst || !dst->data) return PF_Err_BAD_CALLBACK_PARAM;
    PF_Pixel c; std::memset(&c, 0, sizeof(c));
    if (color) c = *color;
    for (int y = 0; y < dst->height; ++y) {
        PF_Pixel* r = (PF_Pixel*)((char*)dst->data + (size_t)y * dst->rowbytes);
        for (int x = 0; x < dst->width; ++x) r[x] = c;
    }
    return PF_Err_NONE;
}
static PF_Err cbNewWorld(PF_ProgPtr, A_long w, A_long h, PF_NewWorldFlags, PF_EffectWorld* wd) {
    if (!wd) return PF_Err_BAD_CALLBACK_PARAM;
    AEFX_CLR_STRUCT(*wd);
    wd->data = (PF_PixelPtr)std::calloc((size_t)w * h, sizeof(PF_Pixel));
    wd->width = w; wd->height = h; wd->rowbytes = (A_long)(sizeof(PF_Pixel) * w);
    wd->extent_hint.right = w; wd->extent_hint.bottom = h;
    return wd->data ? PF_Err_NONE : PF_Err_OUT_OF_MEMORY;
}
static PF_Err cbDisposeWorld(PF_ProgPtr, PF_EffectWorld* wd) {
    if (wd && wd->data) { std::free(wd->data); wd->data = 0; }
    return PF_Err_NONE;
}
static PF_Handle cbNewHandle(A_u_longlong sz) {
    void** h = (void**)std::malloc(sizeof(void*));
    if (!h) return 0;
    *h = std::calloc(1, (size_t)(sz ? sz : 1));
    return (PF_Handle)h;
}
static void* cbLockHandle(PF_Handle h) { return h ? *(void**)h : 0; }
static void  cbUnlockHandle(PF_Handle) {}
static void  cbDisposeHandle(PF_Handle h) { if (h) { std::free(*(void**)h); std::free(h); } }

static double h_sin(double v){return std::sin(v);}   static double h_cos(double v){return std::cos(v);}
static double h_tan(double v){return std::tan(v);}   static double h_atan(double v){return std::atan(v);}
static double h_atan2(double y,double x){return std::atan2(y,x);}
static double h_asin(double v){return std::asin(v);} static double h_acos(double v){return std::acos(v);}
static double h_sqrt(double v){return std::sqrt(v);} static double h_pow(double a,double b){return std::pow(a,b);}
static double h_exp(double v){return std::exp(v);}   static double h_log(double v){return std::log(v);}
static double h_log10(double v){return std::log10(v);} static double h_floor(double v){return std::floor(v);}
static double h_ceil(double v){return std::ceil(v);} static double h_fabs(double v){return std::fabs(v);}
static double h_fmod(double a,double b){return std::fmod(a,b);}
static double h_hypot(double a,double b){return std::sqrt(a*a+b*b);}

static void fillUtils(PF_UtilCallbacks& u) {
    std::memset(&u, 0, sizeof(u));
    u.copy = cbCopy; u.fill = cbFill;
    u.new_world = cbNewWorld; u.dispose_world = cbDisposeWorld;
    u.host_new_handle = cbNewHandle; u.host_lock_handle = cbLockHandle;
    u.host_unlock_handle = cbUnlockHandle; u.host_dispose_handle = cbDisposeHandle;
    u.ansi.sprintf = (int (*)(A_char*, const A_char*, ...))std::sprintf;
    u.ansi.strcpy  = (A_char* (*)(A_char*, const A_char*))std::strcpy;
    u.ansi.sin=h_sin; u.ansi.cos=h_cos; u.ansi.tan=h_tan; u.ansi.atan=h_atan;
    u.ansi.atan2=h_atan2; u.ansi.asin=h_asin; u.ansi.acos=h_acos;
    u.ansi.sqrt=h_sqrt; u.ansi.pow=h_pow; u.ansi.exp=h_exp; u.ansi.log=h_log;
    u.ansi.log10=h_log10; u.ansi.floor=h_floor; u.ansi.ceil=h_ceil;
    u.ansi.fabs=h_fabs; u.ansi.fmod=h_fmod; u.ansi.hypot=h_hypot;
}

/*
 * Apply the declared defaults to the declared VALUES.
 *
 * PF_ADD_* writes a parameter's default into `dephault` (and, for a point,
 * into x_dephault/y_dephault as a PERCENTAGE of the layer). After Effects then seeds
 * `value` from it. This host never did, so every parameter a test did not set
 * explicitly rendered at ZERO -- which for most effects means no scale, no
 * opacity, no count, and an output that looks like the plugin is broken when
 * it is only unconfigured. Call this right after PF_Cmd_PARAMS_SETUP.
 *
 * Opt-in rather than automatic, because the existing host tests were written
 * against the zero-filled behaviour and their assertions may rely on it.
 */
static void applyParamDefaults(std::vector<PF_ParamDef>& p, int layerW, int layerH) {
    for (size_t i = 1; i < p.size(); ++i) {
        switch (p[i].param_type) {
        case PF_Param_SLIDER:       p[i].u.sd.value  = p[i].u.sd.dephault;  break;
        case PF_Param_FIX_SLIDER:   p[i].u.fd.value  = p[i].u.fd.dephault;  break;
        case PF_Param_FLOAT_SLIDER: p[i].u.fs_d.value = p[i].u.fs_d.dephault; break;
        case PF_Param_CHECKBOX:     p[i].u.bd.value  = p[i].u.bd.dephault;  break;
        case PF_Param_COLOR:        p[i].u.cd.value  = p[i].u.cd.dephault;  break;
        case PF_Param_POPUP:        p[i].u.pd.value  = p[i].u.pd.dephault;  break;
        case PF_Param_ANGLE:        p[i].u.ad.value  = p[i].u.ad.dephault;  break;
        case PF_Param_POINT:
            // x_dephault/y_dephault are percentages of the layer; value is in pixels.
            p[i].u.td.x_value = (PF_Fixed)(((double)p[i].u.td.x_dephault / 65536.0)
                                           * 0.01 * layerW * 65536.0);
            p[i].u.td.y_value = (PF_Fixed)(((double)p[i].u.td.y_dephault / 65536.0)
                                           * 0.01 * layerH * 65536.0);
            break;
        default: break;
        }
    }
}

typedef PF_Err (*EntryFn)(PF_Cmd, PF_InData*, PF_OutData*, PF_ParamDef*[], PF_LayerDef*, void*);

