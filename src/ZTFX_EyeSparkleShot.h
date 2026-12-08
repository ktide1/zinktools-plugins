#pragma once
// ZT Eye Sparkle on a whole shot: every eye the eye finder sees (ZTFX_EyeFind.h, the same finder as ZT Eye
// Swap) becomes its own cut-out eye: the exact opening the finder outlined is the alpha, and the iris is the
// ellipse it measured (colour anime or manga ink). The cut-out animator (ZTFX_EyeSparkle.h) then moves,
// blinks and sparkles that eye, and the result is laid back over the shot through the opening.
#include "ZTFX_EyeSparkle.h"
#include "ZTFX_EyeFind.h"

namespace ztfx {
namespace eyesp {

// The shot's own skin around one eye: the brighter half of what lies just outside the opening, between
// the corners. The closing lid is painted in it, so a blink looks drawn into the shot (paper on manga).
inline void shotLid(const Layer& frame, const eyefind::EyeFit& e, float out[3]) {
    const float x0 = std::min(e.cxl, e.cxr), x1 = std::max(e.cxl, e.cxr);
    const float y0 = e.ocy - e.oh * 1.1f, y1 = e.ocy + e.oh * 1.1f;
    const float step = std::max(1.0f, (x1 - x0) / 48.0f);
    std::vector<std::array<float, 4>> px;   // lum, r, g, b
    for (float y = y0; y <= y1; y += step) for (float x = x0; x <= x1; x += step) {
        const int xi = (int)x, yi = (int)y;
        if (xi < 0 || yi < 0 || xi >= frame.w || yi >= frame.h) continue;
        if (e.open(x, y) > 0.01f) continue;
        const PF_Pixel& p = frame.at(xi, yi);
        if (p.alpha < 128) continue;
        const float r = p.red / 255.0f, g = p.green / 255.0f, b = p.blue / 255.0f;
        px.push_back({ lum(r, g, b), r, g, b });
    }
    if (px.size() < 8) return;   // keep the Lid Colour as set
    std::sort(px.begin(), px.end(), [](const auto& a, const auto& b) { return a[0] < b[0]; });
    // the band from 55% to 90% brightness: skin, not lashes and not the odd white highlight
    const size_t a = px.size() * 55 / 100, b = std::max(a + 1, px.size() * 90 / 100);
    double r = 0, g = 0, bb = 0;
    for (size_t i = a; i < b; ++i) { r += px[i][1]; g += px[i][2]; bb += px[i][3]; }
    const double n = (double)(b - a);
    out[0] = (float)(r / n); out[1] = (float)(g / n); out[2] = (float)(bb / n);
}

// Renders every found eye. lidAuto: take the lid colour from the shot (Lid Colour left at its default).
inline void renderShot(const Params& P, const Layer& frame, const eyefind::Fits& fits, bool lidAuto,
                       PF_Pixel* outBase, int outRowBytes) {
    const int W = frame.w, H = frame.h;
    auto out = [&](int x, int y) -> PF_Pixel& { return *reinterpret_cast<PF_Pixel*>(reinterpret_cast<char*>(outBase) + (size_t)y * outRowBytes + (size_t)x * sizeof(PF_Pixel)); };
    // start from the shot (or nothing, for Sparkles Only)
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        PF_Pixel& o = out(x, y);
        if (P.output == O_SPARKLES_ONLY) { o.alpha = o.red = o.green = o.blue = 0; }
        else o = frame.at(x, y);
    }
    // eyes left to right, so each keeps its own twinkles from frame to frame
    std::vector<const eyefind::EyeFit*> eyes;
    for (const auto& e : fits.eyes) eyes.push_back(&e);
    std::sort(eyes.begin(), eyes.end(), [](const auto* a, const auto* b) { return a->ocx < b->ocx; });
    std::vector<PF_Pixel> cut, res;
    for (size_t i = 0; i < eyes.size(); ++i) {
        const eyefind::EyeFit& e = *eyes[i];
        if (e.opening.empty()) continue;
        // the eye's square, grown so star arms and lash twinkles have room outside the opening
        const float m = e.side * 0.2f;
        const int rx0 = std::max(0, (int)std::floor(e.ox - m)), ry0 = std::max(0, (int)std::floor(e.oy - m));
        const int rx1 = std::min(W, (int)std::ceil(e.ox + e.side + m)), ry1 = std::min(H, (int)std::ceil(e.oy + e.side + m));
        const int cw = rx1 - rx0, ch = ry1 - ry0;
        if (cw < 4 || ch < 4) continue;
        // the cut-out: shot colour, alpha = the opening
        cut.assign((size_t)cw * ch, PF_Pixel{});
        res.assign((size_t)cw * ch, PF_Pixel{});
        // plus the whole iris out to where it is painted out: a ring the opening cuts through would leave a
        // sliver of the old iris behind when the eye looks away
        const float grow = e.manga ? 1.08f + std::min(0.35f, (e.ringW * 0.5f + 1.5f) / std::max(1.0f, std::min(e.irx, e.iry))) : 1.06f;
        const float erx = e.irx * grow, ery = e.iry * grow;
        for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
            PF_Pixel p = frame.at(rx0 + x, ry0 + y);
            const float fx = rx0 + x + 0.5f, fy = ry0 + y + 0.5f;
            const float dx = (fx - e.icx) / erx, dy = (fy - e.icy) / ery;
            const float disk = saturate((1.0f - std::sqrt(dx * dx + dy * dy)) * std::min(erx, ery) + 0.5f);
            p.alpha = (A_u_char)std::lround(255.0f * std::max(saturate(e.open(fx, fy)), disk) * (p.alpha / 255.0f));
            cut[(size_t)y * cw + x] = p;
        }
        Layer L; L.base = cut.data(); L.w = cw; L.h = ch; L.rb = cw * (int)sizeof(PF_Pixel);
        Params Q = P;
        Q.irisFrom = IF_SHOT;
        Q.shotX = e.icx - rx0; Q.shotY = e.icy - ry0; Q.shotRx = e.irx; Q.shotRy = e.iry;
        Q.targetX = P.targetX - rx0; Q.targetY = P.targetY - ry0;
        Q.salt = (uint32_t)i + 1;
        if (e.manga) {
            if (Q.style == S_ANIME) Q.style = S_MANGA;              // ink panel: no coloured glow
            // sparkles outlined in the panel's own line weight, so white reads on white paper
            Q.inkOutline = clampf(std::max(e.ringW * 0.45f, 1.0f), 1.0f, 3.5f);
            // the fitted ellipse runs along the inked ring: move the iris out past the ink so the ring keeps
            // its full weight, and paint the old one out a little beyond that
            const float g = 1.0f + std::min(0.3f, (e.ringW * 0.6f + 1.0f) / std::max(1.0f, std::min(e.irx, e.iry)));
            Q.shotRx = e.irx * g; Q.shotRy = e.iry * g;
            Q.refill = 1.06f;
        }
        if (lidAuto) shotLid(frame, e, Q.lid);
        Eye E;
        analyse(Q, L, nullptr, E);
        if (E.x1 < E.x0) continue;
        // the pixels the finder called iris: they move and are painted out with the ellipse (an iris the
        // ellipse misses, e.g. next to a big catchlight, would otherwise stay behind)
        if (!e.irisGrid.empty()) {
            E.irisMask.assign((size_t)cw * ch, 0.0f);
            for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
                const float v = e.irisIn(rx0 + x + 0.5f, ry0 + y + 0.5f) * saturate(e.open(rx0 + x + 0.5f, ry0 + y + 0.5f) * 2.0f);
                E.irisMask[(size_t)y * cw + x] = v;
                if (Q.output == O_IRIS_FOUND) E.blob[(size_t)y * cw + x] = v > 0.5f ? 1 : 0;
            }
        }
        render(Q, L, nullptr, E, res.data(), cw * (int)sizeof(PF_Pixel));
        // lay it over (straight colour, "over")
        for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
            const PF_Pixel& s = res[(size_t)y * cw + x];
            if (!s.alpha) continue;
            PF_Pixel& o = out(rx0 + x, ry0 + y);
            const float sa = s.alpha / 255.0f, da = o.alpha / 255.0f;
            const float oa = sa + da * (1 - sa);
            if (oa <= 1e-5f) continue;
            const float k = da * (1 - sa);
            o.red = to8((s.red / 255.0f * sa + o.red / 255.0f * k) / oa);
            o.green = to8((s.green / 255.0f * sa + o.green / 255.0f * k) / oa);
            o.blue = to8((s.blue / 255.0f * sa + o.blue / 255.0f * k) / oa);
            o.alpha = to8(oa);
        }
    }
}

}  // namespace eyesp
}  // namespace ztfx
