/*
 * ZTFX_FXStudio2D_Presets_Core.h -- the preset REGISTRY of ZT 2D FX Studio.
 *
 * This file contains no presets.  It includes the eight family files, each of
 * which exports a table of exactly ten slots, and turns them into
 *   - the Preset popup string (fxsPresetMenu) and its item count,
 *   - popup value <-> preset index mapping,
 *   - fxsBuildPreset(index, P) / fxsFindPreset(name).
 * The plugin and the preview harness both get presets ONLY through here.
 *
 * THE ORDER IS SHIPPED AND NEVER CHANGES.  Saved projects store the popup's
 * integer value, so:
 *   popup 1                      Custom
 *   popup 2 + 11*f               a separator line (not selectable)
 *   popup 3 + 11*f + s           family f (0..7), slot s (0..9)
 *   preset index                 f*10 + s   (0..79)
 * with families in this order: Electric, Fire, Smoke, Impact, Slash, Liquid,
 * Magic, Particles.  89 popup items in total.  A slot whose builder is still
 * nullptr keeps its name in the popup and renders nothing.  Preset authors
 * add builders inside their own family file and never edit this one.
 * A ninth family, if there ever is one, is appended after Particles.
 */
#pragma once
#include "ZTFX_FXStudio2D.h"
#include "ZTFX_FXStudio2D_Presets_Electric.h"
#include "ZTFX_FXStudio2D_Presets_Fire.h"
#include "ZTFX_FXStudio2D_Presets_Smoke.h"
#include "ZTFX_FXStudio2D_Presets_Impact.h"
#include "ZTFX_FXStudio2D_Presets_Slash.h"
#include "ZTFX_FXStudio2D_Presets_Liquid.h"
#include "ZTFX_FXStudio2D_Presets_Magic.h"
#include "ZTFX_FXStudio2D_Presets_Particles.h"

namespace ztfx {
namespace fxs {

struct FxsFamily {
    const char* name;                 // popup-facing family name
    const char* key;                  // harness key (lower case, one word)
    const FxsPresetEntry* slots;      // exactly kFxsSlotsPerFamily entries
};

static const int kFxsFamilyCount = 8;
static const int kFxsSlotsPerFamily = 10;
static const int kFxsPresetCount = kFxsFamilyCount * kFxsSlotsPerFamily;        // 80
static const int kFxsPopupCount = 1 + kFxsFamilyCount * (kFxsSlotsPerFamily + 1); // 89
static const int kFxsPopupCustom = 1;

static const FxsFamily kFxsFamilies[kFxsFamilyCount] = {
    { "Electric",              "electric",  kFxsFamily_Electric },
    { "Fire and Heat",         "fire",      kFxsFamily_Fire },
    { "Smoke and Dust",        "smoke",     kFxsFamily_Smoke },
    { "Impact and Explosion",  "impact",    kFxsFamily_Impact },
    { "Slash and Speed",       "slash",     kFxsFamily_Slash },
    { "Liquid",                "liquid",    kFxsFamily_Liquid },
    { "Magic and Energy",      "magic",     kFxsFamily_Magic },
    { "Particles and Ambient", "particles", kFxsFamily_Particles },
};

inline const FxsPresetEntry& fxsEntry(int index) {
    index = index < 0 ? 0 : (index >= kFxsPresetCount ? kFxsPresetCount - 1 : index);
    return kFxsFamilies[index / kFxsSlotsPerFamily].slots[index % kFxsSlotsPerFamily];
}

// Popup value (1-based) -> preset index 0..79, or -1 for Custom / a separator.
inline int fxsPopupToIndex(int popup) {
    if (popup < 3 || popup > kFxsPopupCount) return -1;
    const int k = popup - 2;                       // 0-based from the first separator
    const int f = k / (kFxsSlotsPerFamily + 1), s = k % (kFxsSlotsPerFamily + 1) - 1;
    if (s < 0 || f >= kFxsFamilyCount) return -1;
    return f * kFxsSlotsPerFamily + s;
}
inline int fxsIndexToPopup(int index) {
    return 3 + (index / kFxsSlotsPerFamily) * (kFxsSlotsPerFamily + 1) + index % kFxsSlotsPerFamily;
}

// "Custom|(-|Arc Bolt|...".  Built once from the family tables.
inline const std::string& fxsPresetMenu() {
    static const auto menu = [] {
        std::string items = "Custom";
        for (int f = 0; f < kFxsFamilyCount; ++f) {
            items += "|(-";
            for (int s = 0; s < kFxsSlotsPerFamily; ++s) {
                items += "|";
                items += kFxsFamilies[f].slots[s].name;
            }
        }
        return items;
    }();
    return menu;
}

// Fill P with preset `index`.  Returns false (and leaves P empty) for an
// unauthored slot.
inline bool fxsBuildPreset(int index, FxsPreset& P) {
    P = FxsPreset();
    if (index < 0 || index >= kFxsPresetCount) { P.name = "Custom"; return false; }
    const FxsPresetEntry& e = fxsEntry(index);
    P.name = e.name;
    if (!e.build) return false;
    e.build(P);
    P.name = e.name;
    return true;
}

inline bool fxsNameEq(const char* a, const char* b) {
    // case-insensitive, ignoring spaces
    for (;;) {
        while (*a == ' ') ++a;
        while (*b == ' ') ++b;
        char ca = *a, cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) return false;
        if (!ca) return true;
        ++a; ++b;
    }
}
inline int fxsFindPreset(const char* name) {
    for (int i = 0; i < kFxsPresetCount; ++i) if (fxsNameEq(fxsEntry(i).name, name)) return i;
    return -1;
}
inline int fxsFindFamily(const char* key) {
    for (int f = 0; f < kFxsFamilyCount; ++f)
        if (fxsNameEq(kFxsFamilies[f].key, key) || fxsNameEq(kFxsFamilies[f].name, key)) return f;
    return -1;
}

} // namespace fxs
} // namespace ztfx
