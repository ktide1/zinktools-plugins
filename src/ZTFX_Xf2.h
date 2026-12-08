/*
 * ZTFX_Xf2.h -- a 2D affine transform (layer -> world), plain maths only.
 * Shared by the motion-reactive effects (ZT Slosh, ZT Hang) and their offline
 * previews, which have no After Effects to ask.
 */
#pragma once
#include <cmath>

namespace ztfx {

struct Xf2 {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    void apply(float x, float y, float& ox, float& oy) const {
        ox = a * x + c * y + tx; oy = b * x + d * y + ty;
    }
    void applyLin(float x, float y, float& ox, float& oy) const {
        ox = a * x + c * y; oy = b * x + d * y;
    }
    float scale() const { return std::sqrt(std::fabs(a * d - b * c)); }
    Xf2 inverse() const {
        Xf2 r;
        const float det = a * d - b * c;
        if (std::fabs(det) < 1e-9f) return r;
        const float id = 1.0f / det;
        r.a = d * id; r.b = -b * id; r.c = -c * id; r.d = a * id;
        r.tx = -(r.a * tx + r.c * ty);
        r.ty = -(r.b * tx + r.d * ty);
        return r;
    }
};

} // namespace ztfx
