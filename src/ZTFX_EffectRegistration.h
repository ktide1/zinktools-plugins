#pragma once
#include "AE_GeneralPlug.h"

namespace ztfx {
// Each effect owns one registration. Only GLOBAL_SETUP writes the ID. AE
// serializes that selector before rendering or dispatching UI callbacks.
struct EffectRegistration {
    AEGP_PluginID id = 0;
    void setup(PF_InData* in, const char* name) {
        if (id || !in || !in->pica_basicP) return;
        const AEGP_UtilitySuite6* suite = nullptr;
        auto* basic = in->pica_basicP;
        if (basic->AcquireSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6,
                                reinterpret_cast<const void**>(&suite)) != kSPNoError) return;
        AEGP_PluginID next = 0;
        if (suite && suite->AEGP_RegisterWithAEGP &&
            !suite->AEGP_RegisterWithAEGP(nullptr, name, &next)) id = next;
        basic->ReleaseSuite(kAEGPUtilitySuite, kAEGPUtilitySuiteVersion6);
    }
};
}
