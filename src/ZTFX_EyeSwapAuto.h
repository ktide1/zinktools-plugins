#pragma once
// ZT Eye Swap, automatic mode: the eyes are found in every frame (ZTFX_EyeFind.h) and the design goes
// into exactly the eye the shot drew.
//   Iris And Pupil: the design's iris and pupil are painted into the shot's own iris ellipse, clipped by
//     the shot's own lids, so size, shape, position and every eye movement are the shot's. The paint is
//     then matched to the shot: tinted by the light on the eye white, outlined in the shot's own ink,
//     softened to the shot's edge blur, given its grain, and the shot's own catchlights are kept on top.
//   Whole Eye: the designed eye (lids, lashes, eyeball) replaces the shot's, placed, sized, tilted,
//     opened and aimed from what was found.
#include "ZTFX_EyeSwap.h"
#include "ZTFX_EyeFind.h"

namespace ztfx {
namespace eyesw {
using eyefind::EyeFit;

inline float smoothstep01(float a, float b, float x) { return sm01((x - a) / std::max(1e-6f, b - a)); }

inline void paintIris(const Params& P, const Design& D, const Plate& src, const EyeFit& F, PF_Pixel* outBase, int outRB) {
    Inst I{}; I.cx = F.icx; I.cy = F.icy; I.scale = std::max(1.0f, F.irx); I.cs = 1; I.sn = 0; I.mirror = false; I.gx = I.gy = 0; I.blink = 0;
    Params Q = P; Q.open = 1;
    EyeCtx C; setupCtx(C, D, Q, I);
    const Design& M = C.Dm;
    const float m = saturate(P.matchShot);
    C.hasLine = m > 0;
    for (int i = 0; i < 3; ++i) C.lineCol[i] = F.line[i];
    const float irx = std::max(1.0f, F.irx * P.irisScale), iry = std::max(1.0f, F.iry * P.irisScale);
    const float rmin = std::min(irx, iry);
    // the shot's softness: a linear edge 3.2 sigma wide matches a blurred step
    const float edgePx = F.manga ? 1.0f : lerpf(1.0f, std::max(1.0f, F.blur * 3.2f), m) * P.soft;
    const float extraSigma = F.manga ? 0.0f : std::sqrt(std::max(0.0f, F.blur * F.blur - 0.35f)) * m;
    // manga: screentone dots at about the page's own scale, turned 45 degrees like printed tone
    const float pitch = clampf(rmin * 0.09f, 2.5f, 7.0f);
    float tint[3];
    for (int i = 0; i < 3; ++i) tint[i] = lerpf(1.0f, clampf(F.sclera[i] / std::max(0.05f, M.sclCol[i]), 0.3f, 1.3f), m);
    const float lidH = std::max(F.oh, iry * 2.0f);
    const float pad = edgePx + 3 * extraSigma + 2;
    // design catchlights can reach past the rim: cover the opening around the iris
    const int x0 = std::max(0, (int)std::floor(F.icx - irx * 1.6f - pad)), x1 = std::min(src.w, (int)std::ceil(F.icx + irx * 1.6f + pad));
    const int y0 = std::max(0, (int)std::floor(F.icy - iry * 1.6f - pad)), y1 = std::min(src.h, (int)std::ceil(F.icy + iry * 1.6f + pad));
    if (x1 <= x0 || y1 <= y0) return;
    const int w = x1 - x0, h = y1 - y0;
    std::vector<float> col((size_t)w * h * 3, 0.0f), alpha((size_t)w * h, 0.0f), open((size_t)w * h, 0.0f);
    const uint32_t frameSeed = (uint32_t)(P.time * 24.0f + 0.5f) * 31u + P.seed;
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        const size_t k = (size_t)(y - y0) * w + (x - x0);
        const float fx = x + 0.5f, fy = y + 0.5f;
        const float op = F.open(fx, fy);
        open[k] = op;
        if (op <= 0) continue;
        float ix = (fx - F.icx) / irx, iy = (fy - F.icy) / iry;
        const float rho = std::sqrt(ix * ix + iy * iy);
        float irisA = aa((1.0f - rho) * rmin, edgePx);
        // iris the ellipse misses (an iris running into tears or a lid corner): cover it too
        // (the iris body colour, not the dark limbal ring, so a covered sliver reads as more iris)
        // Not the top: there the mask runs into lid shadow, which is not iris.
        const float miss = (rho < 1.35f && iy > -0.35f) ? F.irisIn(fx, fy) * aa((1.35f - rho) * rmin, edgePx) * saturate((iy + 0.35f) * 4.0f) : 0.0f;
        if (miss > irisA) {
            irisA = miss;
            if (rho > 0.8f) { ix *= 0.8f / rho; iy *= 0.8f / rho; }
        }
        if (irisA <= 0) continue;
        const float tY = F.topAt(fx);
        const float fromTop = std::isnan(tY) ? 1.0f : (fy - tY) / lidH;
        const float lidK = (C.cel || C.ink ? (1.0f - aa(fromTop - 0.26f, 1.5f / lidH)) * 0.38f
                                           : 0.5f * std::exp(-std::max(0.0f, fromTop) / 0.28f)) * std::max(0.35f, M.sclShadow);
        float ic[3];
        irisColour(C, Q, ix, iy, 1.0f / rmin, 1.0f, lidK, ic);
        if (C.ink) { const float L = lumf(ic); ic[0] = ic[1] = ic[2] = L; }
        for (int i = 0; i < 3; ++i) col[k * 3 + i] = saturate(ic[i] * tint[i]);
        if (F.manga && m > 0) {
            // Ink the design like the page: dark = solid ink, mid tones = screentone, light = paper, with the
            // iris outlined in ink as wide as the page's own outline. Match Shot below 100 brings the colour back.
            float c = saturate((1.0f - lumf(ic)) * 1.15f);
            c = std::max(c, aa((rho - (1.0f - F.ringW / rmin)) * rmin, 1.0f));
            float inkA;
            if (c > 0.88f) inkA = 1.0f;
            else if (c < 0.08f) inkA = 0.0f;
            else {
                const float u = (fx + fy) * 0.70710678f / pitch, v = (fx - fy) * 0.70710678f / pitch;
                const float h = 0.5f + 0.25f * (std::cos(6.2831853f * u) + std::cos(6.2831853f * v));
                inkA = saturate((c - h) / 0.15f + 0.5f);
            }
            for (int i = 0; i < 3; ++i) col[k * 3 + i] = lerpf(col[k * 3 + i], lerpf(F.sclera[i], F.line[i], inkA), m);
        }
        alpha[k] = irisA;
    }
    // the shot's softness inside the paint too (normalised, so the rim does not darken)
    if (extraSigma > 0.05f) {
        std::vector<float> wsum = alpha, ch[3];
        for (int c = 0; c < 3; ++c) { ch[c].resize(alpha.size()); for (size_t i = 0; i < alpha.size(); ++i) ch[c][i] = col[i * 3 + c] * alpha[i]; eyefind::gaussBlur(ch[c], w, h, extraSigma); }
        eyefind::gaussBlur(wsum, w, h, extraSigma);
        for (size_t i = 0; i < alpha.size(); ++i) if (alpha[i] > 0 && wsum[i] > 1e-4f) for (int c = 0; c < 3; ++c) col[i * 3 + c] = ch[c][i] / wsum[i];
    }
    Canvas cv; cv.init(x0, y0, w, h);
    const float wc[3] = { 1, 1, 1 };
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        const size_t k = (size_t)(y - y0) * w + (x - x0);
        const float op = open[k];
        if (op <= 0) continue;
        float c[3] = { col[k * 3], col[k * 3 + 1], col[k * 3 + 2] };
        float a = alpha[k];
        if (a > 0) {
            // the shot's grain
            if (F.noise > 0 && m > 0) {
                const float g = (hash2((uint32_t)(x * 7919 + y * 104729), frameSeed) - 0.5f) * 3.46f * F.noise * m;
                for (int i = 0; i < 3; ++i) c[i] = saturate(c[i] + g);
            }
            // the shot's own catchlights stay on top
            if (P.shotHl > 0 && !F.manga) {
                const PF_Pixel& q = src.at(x, y);
                const float o[3] = { q.red / 255.0f, q.green / 255.0f, q.blue / 255.0f };
                const float Lo = lumf(o), sat = std::max({ o[0], o[1], o[2] }) - std::min({ o[0], o[1], o[2] });
                const float k2 = smoothstep01(0.0f, 0.12f, Lo - std::max(F.irisLum + 0.28f, 0.7f)) * smoothstep01(0.0f, 0.15f, 0.3f - sat) * P.shotHl;
                for (int i = 0; i < 3; ++i) c[i] = lerpf(c[i], o[i], saturate(k2));
            }
        }
        // the design's catchlights, riding on the iris
        float hl = 0;
        if (M.nHl > 0 && P.highlights > 0) {
            const float pw2 = (C.real ? 2.2f : 1.1f) * P.soft + F.blur * m;
            for (int j = 0; j < M.nHl && j < 5; ++j) {
                const Highlight& H = M.hl[j];
                const float hx = F.icx + H.x * irx, hy = F.icy + H.y * iry;
                const float hw = std::max(0.5f, H.w * irx), hh = std::max(0.5f, (H.h > 0 ? H.h : H.w) * irx);
                hl = std::max(hl, saturate(hlAlpha(H, x + 0.5f - hx, y + 0.5f - hy, hw, hh, pw2) * H.op * P.highlights * (C.real ? 0.85f : 1.0f)));
            }
        }
        float rgb[3]; float A = a;
        for (int i = 0; i < 3; ++i) rgb[i] = c[i] * a;
        if (hl > 0) { for (int i = 0; i < 3; ++i) rgb[i] = wc[i] * hl + rgb[i] * (1 - hl); A = hl + A * (1 - hl); }
        float* p = cv.px(x, y);
        for (int i = 0; i < 3; ++i) p[i] = rgb[i] * op;
        p[3] = A * op;
    }
    compositeCanvas(cv, outBase, outRB, saturate(P.opacity));
}

// the designed whole eye placed from what was found
inline std::vector<EyeJob> wholeEyeJobs(const Params& P, const Design& D, const eyefind::Fits& fits) {
    std::vector<EyeJob> jobs;
    for (size_t e = 0; e < fits.eyes.size(); ++e) {
        const EyeFit& F = fits.eyes[e];
        EyeJob J; Inst& I = J.I;
        J.width = std::max(4.0f, F.ow * 1.04f);
        I.cx = F.ocx; I.cy = F.ocy; I.scale = J.width * 0.5f;
        const float tilt = F.tilt + P.tilt * kPI / 180.0f;
        I.cs = std::cos(tilt); I.sn = std::sin(tilt);
        // the eye on the right of a pair is mirrored (its outer corner is on the right)
        bool right = false;
        for (size_t o = 0; o < fits.eyes.size(); ++o) {
            if (o == e) continue;
            const float dx = F.ocx - fits.eyes[o].ocx, dy = F.ocy - fits.eyes[o].ocy;
            if (std::fabs(dx) < F.ow * 5 && std::fabs(dy) < F.ow * 1.2f && dx > 0) right = true;
        }
        I.mirror = right && P.mirror;
        const float du = ((F.icx - I.cx) * I.cs + (F.icy - I.cy) * I.sn) / I.scale;
        const float dv = (-(F.icx - I.cx) * I.sn + (F.icy - I.cy) * I.cs) / I.scale;
        const float gx = clampf(du / 0.62f, -1, 1), gy = clampf(dv / 0.45f, -1, 1) * 0.6f;
        I.gx = I.mirror ? -gx : gx; I.gy = gy;
        I.blink = saturate(P.blink);
        jobs.push_back(J);
    }
    (void)D;
    return jobs;
}

// "Show Eyes Found": detector box (blue), opening outline (green), iris ellipse (yellow)
inline void drawFound(const Params& P, const Plate& src, const eyefind::Fits& fits, PF_Pixel* outBase, int outRB) {
    auto put = [&](int x, int y, int r, int g, int b) {
        if (x < 0 || y < 0 || x >= src.w || y >= src.h) return;
        PF_Pixel& q = outRow(outBase, outRB, y)[x]; q.alpha = 255; q.red = (A_u_char)r; q.green = (A_u_char)g; q.blue = (A_u_char)b;
    };
    const int t = std::max(1, (int)std::lround(P.pxScale * 1.5f));
    for (const EyeFit& F : fits.eyes) {
        const int bx0 = (int)F.box.x, by0 = (int)F.box.y, bx1 = (int)(F.box.x + F.box.w), by1 = (int)(F.box.y + F.box.h);
        for (int x = bx0; x <= bx1; ++x) for (int j = 0; j < t; ++j) { put(x, by0 + j, 70, 140, 255); put(x, by1 - j, 70, 140, 255); }
        for (int y = by0; y <= by1; ++y) for (int j = 0; j < t; ++j) { put(bx0 + j, y, 70, 140, 255); put(bx1 - j, y, 70, 140, 255); }
        const int x0 = std::max(0, (int)F.ox), x1 = std::min(src.w, (int)(F.ox + F.side) + 1);
        const int y0 = std::max(0, (int)F.oy), y1 = std::min(src.h, (int)(F.oy + F.side) + 1);
        for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
            const float fx = x + 0.5f, fy = y + 0.5f;
            const bool in = F.open(fx, fy) >= 0.5f;
            const bool edge = in && (F.open(fx - t, fy) < 0.5f || F.open(fx + t, fy) < 0.5f || F.open(fx, fy - t) < 0.5f || F.open(fx, fy + t) < 0.5f);
            if (edge) put(x, y, 60, 255, 110);
            const float ix = (fx - F.icx) / F.irx, iy = (fy - F.icy) / F.iry;
            const float d = (std::sqrt(ix * ix + iy * iy) - 1.0f) * std::min(F.irx, F.iry);
            if (std::fabs(d) < 0.5f * t + 0.25f) put(x, y, 255, F.irisFree ? 230 : 150, 40);
        }
        const int cx = (int)std::lround(F.icx), cy = (int)std::lround(F.icy);
        for (int k = -3 * t; k <= 3 * t; ++k) { put(cx + k, cy, 255, 230, 40); put(cx, cy + k, 255, 230, 40); }
    }
}

using eyefind::steady;   // shared with ZT Eye Sparkle (ZTFX_EyeFind.h)

// The whole automatic frame. fits: the eyes found in this frame (may be empty: the shot passes through).
// Whole Eye on a manga page: what was drawn over the eye is re-inked like the page (solid ink, screentone,
// paper), faded towards the design's colours as Match Shot comes down.
inline void inkOver(const Params& P, const Plate& src, const EyeFit& F, PF_Pixel* outBase, int outRB) {
    const float m = saturate(P.matchShot);
    if (!F.manga || m <= 0) return;
    const float pitch = clampf(std::min(F.irx, F.iry) * 0.09f, 2.5f, 7.0f);
    const int x0 = std::max(0, (int)(F.ocx - F.ow * 0.8f)), x1 = std::min(src.w, (int)(F.ocx + F.ow * 0.8f) + 1);
    const int y0 = std::max(0, (int)(F.ocy - F.ow * 0.65f)), y1 = std::min(src.h, (int)(F.ocy + F.ow * 0.65f) + 1);
    for (int y = y0; y < y1; ++y) {
        PF_Pixel* row = reinterpret_cast<PF_Pixel*>(reinterpret_cast<char*>(outBase) + (size_t)y * outRB);
        for (int x = x0; x < x1; ++x) {
            PF_Pixel& o = row[x]; const PF_Pixel& q = src.at(x, y);
            if (std::abs(o.red - q.red) + std::abs(o.green - q.green) + std::abs(o.blue - q.blue) < 6) continue;
            const float c3[3] = { o.red / 255.0f, o.green / 255.0f, o.blue / 255.0f };
            const float c = saturate((0.95f - lumf(c3)) * 1.25f);   // near-white (rebuilt skin, the white) stays paper
            float inkA;
            if (c > 0.88f) inkA = 1.0f;
            else if (c < 0.08f) inkA = 0.0f;
            else {
                const float fx = x + 0.5f, fy = y + 0.5f;
                const float u = (fx + fy) * 0.70710678f / pitch, v = (fx - fy) * 0.70710678f / pitch;
                inkA = saturate((c - (0.5f + 0.25f * (std::cos(6.2831853f * u) + std::cos(6.2831853f * v)))) / 0.15f + 0.5f);
            }
            float r[3];
            for (int i = 0; i < 3; ++i) r[i] = lerpf(c3[i], lerpf(F.sclera[i], F.line[i], inkA), m);
            o.red = (A_u_char)std::lround(saturate(r[0]) * 255); o.green = (A_u_char)std::lround(saturate(r[1]) * 255); o.blue = (A_u_char)std::lround(saturate(r[2]) * 255);
        }
    }
}

inline void renderAuto(const Params& P, const Plate& src, PF_Pixel* outBase, int outRB, const eyefind::Fits& fits) {
    copyPlate(P, src, outBase, outRB);
    const int n = numDesigns();
    const Design& D = kDesigns[std::min(std::max(P.design, 1), n) - 1];
    if (P.replace == 2) {
        Params Q = P;
        float o = 0; for (const EyeFit& F : fits.eyes) o += clampf((F.oh / std::max(1.0f, F.ow)) / std::max(0.15f, D.openH), 0.35f, 1.4f);
        if (!fits.eyes.empty()) Q.open = P.open * o / fits.eyes.size();
        Q.autoBlink = false;
        drawJobs(Q, src, outBase, outRB, wholeEyeJobs(Q, D, fits));
        for (const EyeFit& F : fits.eyes) inkOver(P, src, F, outBase, outRB);
    } else {
        for (const EyeFit& F : fits.eyes) paintIris(P, D, src, F, outBase, outRB);
    }
    if (P.showFound) drawFound(P, src, fits, outBase, outRB);
}

}  // namespace eyesw
}  // namespace ztfx
