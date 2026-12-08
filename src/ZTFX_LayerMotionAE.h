/*
 * ZTFX_LayerMotionAE.h -- the layer's own layer-to-world transform at any
 * effect time, read through AEGP. Include from a plugin .cpp only.
 *
 * Same pattern as ZT Physics / ZT Jiggle: suites are held for the whole history
 * read, every function pointer is checked, and it degrades silently to "no
 * layer motion" in Premiere, in the browser preview, or on any host that hands
 * back a partly filled suite.
 */
#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_Xf2.h"
#include "AE_GeneralPlug.h"

namespace ztfx {

struct LayerMotionAE {
    PF_InData* in_data = nullptr;
    const AEGP_PFInterfaceSuite1* pf = nullptr;
    const AEGP_LayerSuite5* ls = nullptr;
    AEGP_LayerH layer = nullptr;
    bool ok = false;

    explicit LayerMotionAE(PF_InData* in) : in_data(in) {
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
    }
    ~LayerMotionAE() {
        if (!in_data || !in_data->pica_basicP || !in_data->pica_basicP->ReleaseSuite) return;
        if (ls) in_data->pica_basicP->ReleaseSuite(kAEGPLayerSuite, kAEGPLayerSuiteVersion5);
        if (pf) in_data->pica_basicP->ReleaseSuite(kAEGPPFInterfaceSuite, kAEGPPFInterfaceSuiteVersion1);
    }
    LayerMotionAE(const LayerMotionAE&);
    LayerMotionAE& operator=(const LayerMotionAE&);

    // Layer -> world at an effect time. Full-resolution layer pixels in, comp pixels out.
    bool at(A_long effTime, Xf2& m) const {
        if (!ok) return false;
        A_Time ct = { 0, 1 };
        A_Matrix4 xf;
        AEFX_CLR_STRUCT(xf);
        if (pf->AEGP_ConvertEffectToCompTime(in_data->effect_ref, effTime,
                                             in_data->time_scale, &ct) != A_Err_NONE) return false;
        if (ls->AEGP_GetLayerToWorldXform(layer, &ct, &xf) != A_Err_NONE) return false;
        // row-vector convention: world = [x y z 1] * M; keep the 2D part
        m.a = (float)xf.mat[0][0]; m.b = (float)xf.mat[0][1];
        m.c = (float)xf.mat[1][0]; m.d = (float)xf.mat[1][1];
        m.tx = (float)xf.mat[3][0]; m.ty = (float)xf.mat[3][1];
        const float det = m.a * m.d - m.b * m.c;
        if (!(det == det) || std::fabs(det) < 1e-6f || !(m.tx == m.tx) || !(m.ty == m.ty)) return false;
        return true;
    }
};

} // namespace ztfx
