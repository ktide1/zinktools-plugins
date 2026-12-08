/* ZTFX_License.h (open-source build)
 *
 * ZinkTools plug-ins are free and need no licence key. This header keeps the
 * entry points every plug-in calls (ZTFX_LICENSE_GATE, Licensed, Watermark*)
 * so the effect code compiles unchanged; Licensed() is always true, so nothing
 * is ever marked. The closed licensing back end is not part of this repository.
 */
#pragma once
#define ZTFX_LICENSE_UNGATED 1
#include <stdint.h>
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_Macros.h"

namespace ztfx_license {
/*
 * FALLBACK MARK - the same 5x7 mark, compiled into every .aex.
 *
 * The DLL owns the real one. This exists because the DLL can be DELETED: the
 * only code able to draw a watermark used to live in the file being removed,
 * so `del ZTLicense.dll` silently unlocked the entire suite - and a user who
 * simply forgot to copy the DLL got an unwatermarked install and no hint that
 * anything was wrong. There is nothing here to delete.
 *
 * Kept byte-compatible with ZTL_Watermark8/16 so the two are indistinguishable.
 */
namespace mark {

inline const unsigned char* Glyph(char c) {
    static const unsigned char kZ[7] = { 0x1F,0x01,0x02,0x04,0x08,0x10,0x1F };
    static const unsigned char kT[7] = { 0x1F,0x04,0x04,0x04,0x04,0x04,0x04 };
    static const unsigned char kU[7] = { 0x11,0x11,0x11,0x11,0x11,0x11,0x0E };
    static const unsigned char kN[7] = { 0x11,0x19,0x15,0x13,0x11,0x11,0x11 };
    static const unsigned char kL[7] = { 0x10,0x10,0x10,0x10,0x10,0x10,0x1F };
    static const unsigned char kI[7] = { 0x1F,0x04,0x04,0x04,0x04,0x04,0x1F };
    static const unsigned char kC[7] = { 0x0E,0x11,0x10,0x10,0x10,0x11,0x0E };
    static const unsigned char kE[7] = { 0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F };
    static const unsigned char kS[7] = { 0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E };
    static const unsigned char kD[7] = { 0x1E,0x11,0x11,0x11,0x11,0x11,0x1E };
    static const unsigned char kSp[7] = { 0,0,0,0,0,0,0 };
    switch (c) {
    case 'Z': return kZ;  case 'T': return kT;  case 'U': return kU;
    case 'N': return kN;  case 'L': return kL;  case 'I': return kI;
    case 'C': return kC;  case 'E': return kE;  case 'S': return kS;
    case 'D': return kD;  default:  return kSp;
    }
}

/* True where the mark inks, in a diagonally-scrolling tiled band. */
inline bool At(A_long x, A_long y, A_long w, A_long h) {
    static const char kText[] = "ZT UNLICENSED ";
    A_long scale = (w > h ? w : h) / 320;
    if (scale < 2) scale = 2;
    const A_long glyphW = 6 * scale;                 /* 5px + 1px gap */
    const A_long glyphH = 7 * scale;
    const A_long textLen = (A_long)(sizeof(kText) - 1);
    const A_long tileW = glyphW * textLen;
    const A_long tileH = glyphH * 5;
    const A_long px = (((x + y) % tileW) + tileW) % tileW;   /* diagonal shear */
    const A_long py = ((y % tileH) + tileH) % tileH;
    if (py >= glyphH) return false;
    const A_long ci = px / glyphW;
    if (ci >= textLen) return false;
    const A_long gx = (px % glyphW) / scale;
    const A_long gy = py / scale;
    if (gx > 4 || gy > 6) return false;
    return ((Glyph(kText[ci])[gy] >> (4 - gx)) & 1) != 0;
}

} /* namespace mark */

/* bitsPerChannel: 8, 16 (0..32768) or 32 (float). Alpha is never touched. */
inline void FallbackWatermarkRaw(void* data, A_long w, A_long h,
                                 A_long rowbytes, int bitsPerChannel) {
    if (!data || w <= 0 || h <= 0) return;
    char* base = reinterpret_cast<char*>(data);
    for (A_long y = 0; y < h; ++y) {
        char* row = base + (size_t)y * (size_t)rowbytes;
        for (A_long x = 0; x < w; ++x) {
            if (!mark::At(x, y, w, h)) continue;
            if (bitsPerChannel == 32) {
                float* p = reinterpret_cast<float*>(row) + (size_t)x * 4u;
                p[1] = (p[1] + 1.0f) * 0.5f;
                p[2] = (p[2] + 1.0f) * 0.5f;
                p[3] = (p[3] + 1.0f) * 0.5f;
            } else if (bitsPerChannel == 16) {
                /* ARGB shorts, 0..32768. [0] is alpha - leave it. */
                A_u_short* p = reinterpret_cast<A_u_short*>(row) + (size_t)x * 4u;
                p[1] = (A_u_short)((p[1] + 32768) / 2);
                p[2] = (A_u_short)((p[2] + 32768) / 2);
                p[3] = (A_u_short)((p[3] + 32768) / 2);
            } else {
                /* PF_Pixel is {alpha, red, green, blue}; alpha untouched so
                 * mattes still composite. */
                PF_Pixel8* p = reinterpret_cast<PF_Pixel8*>(row) + x;
                p->red   = (A_u_char)((p->red   + 255) / 2);
                p->green = (A_u_char)((p->green + 255) / 2);
                p->blue  = (A_u_char)((p->blue  + 255) / 2);
            }
        }
    }
}
} /* namespace ztfx_license */


/* ---- keyless on every platform ---- */

/* The gated Windows branches pulled in <windows.h>, and some plugins (TRUE /
 * FALSE, etc.) quietly rely on getting it from here. Keep that include surface
 * so ungating changes behaviour, not what compiles. */
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef far
#undef far
#endif
#ifdef near
#undef near
#endif
#endif

namespace ztfx_license {

inline bool Licensed() { return true; }

inline const char* StatusText() {
    return "No licence needed - this plugin works as installed.";
}

inline void RequestActivation() { /* nothing to activate on this platform */ }

/*
 * The marking entry points Windows exposes, kept present and FUNCTIONAL rather
 * than stubbed to nothing.
 *
 * Nothing reaches them while Licensed() is true -- every caller checks first --
 * but leaving them working means re-gating is a one-line change and means a
 * null-pointer call can never be introduced by a future edit here. The cost is
 * a few unused inline functions the linker drops.
 *
 * `Api::check` is deliberately absent: its return type ZTL_Status comes from
 * license/ZTLicense.h, which is Windows-only and stays off this platform.
 */
inline void MacWm8 (void* d, int32_t w, int32_t h, int32_t rb) { FallbackWatermarkRaw(d, w, h, rb, 8);  }
inline void MacWm16(void* d, int32_t w, int32_t h, int32_t rb) { FallbackWatermarkRaw(d, w, h, rb, 16); }
inline void MacWm32(void* d, int32_t w, int32_t h, int32_t rb) { FallbackWatermarkRaw(d, w, h, rb, 32); }

struct Api {
    void (*wm8) (void*, int32_t, int32_t, int32_t);
    void (*wm16)(void*, int32_t, int32_t, int32_t);
    void (*wm32)(void*, int32_t, int32_t, int32_t);
    bool ok;
};

inline const Api& GetApi() {
    static const Api a = { &MacWm8, &MacWm16, &MacWm32, true };
    return a;
}

inline void WatermarkRaw(void* data, A_long w, A_long h,
                         A_long rowbytes, int bitsPerChannel) {
    FallbackWatermarkRaw(data, w, h, rowbytes, bitsPerChannel);
}

inline void WatermarkOutput(PF_LayerDef* output, bool deep) {
    if (!output || !output->data) return;
    WatermarkRaw(output->data, output->width, output->height,
                 output->rowbytes, deep ? 16 : 8);
}

struct Guard {
    PF_Cmd       cmd;
    PF_LayerDef* output;

    Guard(PF_Cmd c, PF_InData*, PF_OutData*, PF_LayerDef* out)
        : cmd(c), output(out) {}

    /*
     * Keyed off Licensed(), exactly like the Windows destructor, so the policy
     * lives in ONE place. Licensed() returns true on this platform, so this
     * never marks -- but flipping that one function re-gates macOS completely,
     * with no second switch to remember.
     *
     * The old ZTFX_MAC_DEV_NOMARK build flag is gone: it existed to see clean
     * frames past an unconditional mark, and there is no mark to see past now.
     * A compile flag that silently unlocks a binary is exactly what this file
     * refuses to have.
     */
    ~Guard() {
        if (cmd != PF_Cmd_RENDER) return;
        if (Licensed()) return;
        if (!output || !output->data) return;
        FallbackWatermarkRaw(output->data, output->width, output->height,
                             output->rowbytes,
                             PF_WORLD_IS_DEEP(output) ? 16 : 8);
    }

    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
};

} /* namespace ztfx_license */



/*
 * The gate. Relies on cmd / in_data / out_data / output being in scope, which
 * they are at every existing call site (the standard AE entry signature).
 *
 * Costs one cached status lookup per entry-point call and a destructor that
 * does nothing when licensed.
 */
#define ZTFX_LICENSE_GATE() \
    ::ztfx_license::Guard ztfx_license_guard_(cmd, in_data, out_data, output)
