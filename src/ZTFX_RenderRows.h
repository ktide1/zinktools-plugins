#pragma once
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include <algorithm>
#include <new>

namespace ztfx {
// AE owns the worker pool and schedules it alongside overlapping frames. Each job
// owns a disjoint band. The caller waits for all bands before the next pass.
template<class Draw>
PF_Err renderRows(PF_InData* host, int height, const Draw& draw, int maxBands = 8) {
    if (height < 32 || !host || !host->utils || !host->utils->iterate_generic) {
        for (int y = 0; y < height; ++y) draw(y);
        return PF_Err_NONE;
    }
    struct Work { int height; const Draw* draw; } work{height, &draw};
    auto band = [](void* data, A_long, A_long i, A_long count) -> PF_Err {
        const Work& w = *static_cast<const Work*>(data);
        const int first = int(static_cast<long long>(w.height) * i / count);
        const int last = int(static_cast<long long>(w.height) * (i + 1) / count);
        try {
            for (int y = first; y < last; ++y) (*w.draw)(y);
        } catch (const std::bad_alloc&) {
            return PF_Err_OUT_OF_MEMORY;
        } catch (...) {
            return PF_Err_INTERNAL_STRUCT_DAMAGED;
        }
        return PF_Err_NONE;
    };
    return host->utils->iterate_generic(std::min(maxBands, (height + 7) / 8), &work, band);
}
}

