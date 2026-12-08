/*
 * ZTFX_EyeSparkle.h - an eye animator for cut-out eyes, with sparkles that fit.
 *
 * Put it on a cut-out eye (the eye opening: white + iris, cut from the face).
 * It finds the iris itself - Otsu threshold on luminance inside the opening,
 * the biggest dark blob away from the cut edge, an ellipse from its moments,
 * with the top allowed to be hidden under the lid - or takes a separate Iris
 * Layer, or a circle you place. Then it:
 *   - refills the white where the iris was (row-averaged white, so the lid
 *     shadow gradient survives) and redraws the iris where it looks now,
 *     clipped by the opening: look at a point, auto glances (holds with quick
 *     saccades), or an offset; the pupil dilates by a radial remap;
 *   - blinks (auto or keyed): the upper lid comes down in lid colour with a
 *     lash line, the lower lid rises a little;
 *   - shades the eye: lid shadow over the top of the iris, a glow in the lower
 *     iris, a limbal ring, a wet line along the lower lid, welling tears;
 *   - sparkles like the panel: a hard white catchlight crossing the iris edge,
 *     a four-point star with a long vertical arm and a small companion, starry
 *     specks inside the iris, twinkles popping on the lash line.
 * Catchlights follow the light, not the iris, so they slide less than the
 * iris when it looks around (as they do on a real cornea).
 */
#pragma once

#include "ZTFX_Common.h"
#include <vector>
#include <algorithm>
#include <cmath>

namespace ztfx {
namespace eyesp {

enum IrisFrom { IF_AUTO = 1, IF_LAYER, IF_MANUAL, IF_SHOT, IF_NUM = IF_SHOT };   // IF_SHOT: eyes found in a whole shot (ZTFX_EyeSparkleShot.h)
enum LookMode { LM_STILL = 1, LM_POINT, LM_GLANCE, LM_OFFSET, LM_NUM = LM_OFFSET };
enum Style { S_ANIME = 1, S_MANGA, S_REAL, S_NUM = S_REAL };
enum Output { O_OVER = 1, O_SPARKLES_ONLY, O_IRIS_FOUND, O_NUM = O_IRIS_FOUND };

struct Params {
    int   irisFrom = IF_AUTO;
    float manX = 0, manY = 0, manR = 40;   // manual circle (buffer px)
    float tall = 1.12f;                   // iris height / width
    float shotX = 0, shotY = 0, shotRx = 0, shotRy = 0;   // IF_SHOT: the iris ellipse the eye finder measured (buffer px)
    uint32_t salt = 0;                    // IF_SHOT: per-eye change to specks and lash twinkles (glances and blinks stay shared)
    float inkOutline = 0;                 // IF_SHOT on a manga panel: sparkles get an ink outline this wide (px), so white reads on paper
    float refill = 1.1f;                  // the old iris is painted out to this x its ellipse (a manga ring sits on the ellipse)
    int   lookMode = LM_GLANCE;
    float targetX = 0, targetY = 0;       // look-at point (buffer px)
    float offX = 0, offY = 0;             // -1..1 of range
    float range = 0.35f;                  // of the opening half-width
    float glanceRate = 1.0f;
    float pupil = 1.0f;                   // pupil size multiplier
    bool  autoBlink = true;
    float blinkEvery = 3.5f;
    float blink = 0;                      // 0..1 keyed closure
    float lid[3] = { 0.98f, 0.86f, 0.80f };
    float lash = 1.0f;                    // x the measured top line
    int   style = S_ANIME;
    float catchlight = 1.0f, catchSize = 1.0f;
    float lightAngle = -50;               // degrees: where the light is, from the iris centre
    float star = 1.0f, starSize = 1.0f;
    float specks = 0.6f;
    float twinkle = 1.0f;
    float lashSparkles = 0.5f;
    float spark[3] = { 1.0f, 1.0f, 1.0f };
    float lidShadow = 0.6f;
    float irisGlow = 0.5f;
    float glowCol[3] = { 0.55f, 0.75f, 1.0f };
    float limbal = 0.5f;
    float wetLine = 0.5f;
    float tears = 0.0f;
    float opacity = 1;
    int   output = O_OVER;
    uint32_t seed = 9;
    float time = 0;
    float pxScale = 1;
};

// ------------------------------------------------------------- helpers
inline float smooth01(float x) { x = saturate(x); return x * x * (3.0f - 2.0f * x); }
inline float rnd(uint32_t s, int i, int k) { return hash2(s * 2654435761u + (uint32_t)k * 40503u, (uint32_t)i); }
inline float lum(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }

struct RGBA { float r = 0, g = 0, b = 0, a = 0; };   // straight colour

struct Layer {
    const PF_Pixel* base = nullptr; int w = 0, h = 0, rb = 0;
    bool ok() const { return base && w > 0 && h > 0; }
    const PF_Pixel& at(int x, int y) const { return *reinterpret_cast<const PF_Pixel*>(reinterpret_cast<const char*>(base) + (size_t)y * rb + (size_t)x * sizeof(PF_Pixel)); }
    // bilinear, straight colour out (premultiplied internally)
    RGBA sample(float x, float y) const {
        RGBA o; if (!ok()) return o;
        x -= 0.5f; y -= 0.5f;
        const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
        const float fx = x - x0, fy = y - y0;
        float r = 0, g = 0, b = 0, a = 0;
        for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
            const int xi = x0 + i, yi = y0 + j;
            if (xi < 0 || yi < 0 || xi >= w || yi >= h) continue;
            const float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            const PF_Pixel& p = at(xi, yi);
            const float pa = p.alpha / 255.0f * wgt;
            r += p.red / 255.0f * pa; g += p.green / 255.0f * pa; b += p.blue / 255.0f * pa; a += pa;
        }
        if (a > 1e-5f) { o.r = r / a; o.g = g / a; o.b = b / a; }
        o.a = a;
        return o;
    }
};

// ------------------------------------------------------------- analysis
struct Eye {
    int W = 0, H = 0;
    std::vector<float> A;                // opening (alpha)
    std::vector<int> top, bot;           // opening extents per column (-1 if empty)
    int x0 = 0, x1 = -1, y0 = 0, y1 = -1;// opening bounds
    float ecx = 0, ecy = 0, ehw = 1, ehh = 1;   // opening centre and half sizes
    // iris (as found)
    bool  haveIris = false;
    float icx = 0, icy = 0, irx = 1, iry = 1;
    float T = 0.5f;                      // Otsu luminance threshold
    std::vector<float> rowR, rowG, rowB; // white of the eye per row
    std::vector<unsigned char> blob;     // the iris pixels that were found (debug view)
    float lashPx = 2.0f;                 // thickness of the drawn top line (measured)
    std::vector<float> irisMask;         // IF_SHOT: the pixels the eye finder called iris (0..1), when it has them
    float maskAt(float x, float y) const {   // bilinear, buffer px
        if (irisMask.empty()) return 0;
        x -= 0.5f; y -= 0.5f;
        const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
        const float fx = x - x0, fy = y - y0;
        auto at = [&](int xx, int yy) { return (xx < 0 || yy < 0 || xx >= W || yy >= H) ? 0.0f : irisMask[(size_t)yy * W + xx]; };
        return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
    }
};

inline void analyse(const Params& P, const Layer& src, const Layer* irisLayer, Eye& E) {
    const int W = src.w, H = src.h;
    E.W = W; E.H = H;
    E.A.assign((size_t)W * H, 0.0f);
    E.top.assign(W, -1); E.bot.assign(W, -1);
    E.x0 = W; E.x1 = -1; E.y0 = H; E.y1 = -1;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const float a = src.at(x, y).alpha / 255.0f;
        E.A[(size_t)y * W + x] = a;
        if (a > 0.5f) {
            if (E.top[x] < 0) E.top[x] = y;
            E.bot[x] = y;
            E.x0 = std::min(E.x0, x); E.x1 = std::max(E.x1, x); E.y0 = std::min(E.y0, y); E.y1 = std::max(E.y1, y);
        }
    }
    if (E.x1 < E.x0) return;
    E.ecx = 0.5f * (E.x0 + E.x1 + 1); E.ecy = 0.5f * (E.y0 + E.y1 + 1);
    E.ehw = std::max(1.0f, 0.5f * (E.x1 - E.x0 + 1)); E.ehh = std::max(1.0f, 0.5f * (E.y1 - E.y0 + 1));

    // Otsu on luminance inside the opening
    int hist[256] = { 0 }; int n = 0;
    for (int y = E.y0; y <= E.y1; ++y) for (int x = E.x0; x <= E.x1; ++x) {
        if (E.A[(size_t)y * W + x] < 0.5f) continue;
        const PF_Pixel& p = src.at(x, y);
        ++hist[(int)(lum(p.red, p.green, p.blue) + 0.5f) & 255]; ++n;
    }
    {
        double sum = 0; for (int i = 0; i < 256; ++i) sum += i * (double)hist[i];
        double sB = 0, wB = 0, best = -1; int th = 128;
        for (int i = 0; i < 256; ++i) {
            wB += hist[i]; if (wB == 0) continue;
            const double wF = n - wB; if (wF == 0) break;
            sB += i * (double)hist[i];
            const double mB = sB / wB, mF = (sum - sB) / wF;
            const double v = wB * wF * (mB - mF) * (mB - mF);
            if (v > best) { best = v; th = i; }
        }
        E.T = th / 255.0f;
    }
    // the iris
    E.blob.assign((size_t)W * H, 0);
    if (P.irisFrom == IF_MANUAL) {
        E.icx = P.manX; E.icy = P.manY; E.irx = std::max(2.0f, P.manR); E.iry = E.irx * P.tall; E.haveIris = true;
    } else if (P.irisFrom == IF_SHOT) {
        E.icx = P.shotX; E.icy = P.shotY; E.irx = std::max(1.0f, P.shotRx); E.iry = std::max(1.0f, P.shotRy); E.haveIris = P.shotRx >= 1.5f;
    } else if (P.irisFrom == IF_LAYER) {
        if (irisLayer && irisLayer->ok()) {
            double sw = 0, sx = 0, sy = 0, sxx = 0, syy = 0;
            for (int y = 0; y < irisLayer->h; ++y) for (int x = 0; x < irisLayer->w; ++x) {
                const float a = irisLayer->at(x, y).alpha / 255.0f; if (a < 0.5f) continue;
                sw += 1; sx += x + 0.5; sy += y + 0.5; sxx += (x + 0.5) * (x + 0.5); syy += (y + 0.5) * (y + 0.5);
            }
            if (sw > 4) {
                E.icx = (float)(sx / sw); E.icy = (float)(sy / sw);
                E.irx = (float)(2.0 * std::sqrt(std::max(1.0, sxx / sw - (sx / sw) * (sx / sw))));
                E.iry = (float)(2.0 * std::sqrt(std::max(1.0, syy / sw - (sy / sw) * (sy / sw))));
                E.haveIris = true;
            }
        }
    } else {
        // dark pixels away from the cut edge; keep the biggest 4-connected blob
        const int band = std::max(1, (int)(E.ehh * 0.08f));
        std::vector<unsigned char> dark((size_t)W * H, 0);
        for (int y = E.y0; y <= E.y1; ++y) for (int x = E.x0; x <= E.x1; ++x) {
            const size_t k = (size_t)y * W + x;
            if (E.A[k] < 0.5f) continue;
            if (y - E.top[x] < band || E.bot[x] - y < band) continue;
            if (x - E.x0 < band || E.x1 - x < band) continue;
            const PF_Pixel& p = src.at(x, y);
            if (lum(p.red, p.green, p.blue) / 255.0f < E.T) dark[k] = 1;
        }
        std::vector<int> label((size_t)W * H, 0), stack;
        int bestL = 0, bestN = 0, cur = 0;
        for (int y = E.y0; y <= E.y1; ++y) for (int x = E.x0; x <= E.x1; ++x) {
            const size_t k = (size_t)y * W + x;
            if (!dark[k] || label[k]) continue;
            ++cur; int cnt = 0;
            stack.clear(); stack.push_back((int)k); label[k] = cur;
            while (!stack.empty()) {
                const int q = stack.back(); stack.pop_back(); ++cnt;
                const int qx = q % W, qy = q / W;
                const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (auto& d : nb) {
                    const int nx = qx + d[0], ny = qy + d[1];
                    if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
                    const size_t nk = (size_t)ny * W + nx;
                    if (dark[nk] && !label[nk]) { label[nk] = cur; stack.push_back((int)nk); }
                }
            }
            if (cnt > bestN) { bestN = cnt; bestL = cur; }
        }
        if (bestN > 8) {
            double sw = 0, sx = 0, sy = 0, sxx = 0, syy = 0; int minY = H, maxY = -1, minX = W, maxX = -1;
            for (int y = E.y0; y <= E.y1; ++y) for (int x = E.x0; x <= E.x1; ++x) {
                if (label[(size_t)y * W + x] != bestL) continue;
                E.blob[(size_t)y * W + x] = 1;
                sw += 1; sx += x + 0.5; sy += y + 0.5; sxx += (x + 0.5) * (x + 0.5); syy += (y + 0.5) * (y + 0.5);
                minY = std::min(minY, y); maxY = std::max(maxY, y); minX = std::min(minX, x); maxX = std::max(maxX, x);
            }
            const float mx = (float)(sx / sw);
            const float rx = std::max(2.0f, std::max((float)(2.0 * std::sqrt(std::max(1.0, sxx / sw - mx * (double)mx))), 0.5f * (maxX - minX + 1)));
            const float myv = (float)(sy / sw);
            const float ry0 = (float)(2.0 * std::sqrt(std::max(1.0, syy / sw - myv * (double)myv)));
            const float ry = std::max({ ry0, 0.5f * (maxY - minY + 1), rx * P.tall });
            E.icx = mx; E.irx = rx; E.iry = ry;
            E.icy = (maxY + 1) - ry;           // the bottom is visible; the top may be under the lid
            E.haveIris = true;
        }
    }
    // the drawn top line: how many dark pixels from the cut edge down, middle columns, median
    {
        std::vector<int> runs;
        const int a0 = E.x0 + (E.x1 - E.x0) / 5, a1 = E.x1 - (E.x1 - E.x0) / 5;
        for (int x = a0; x <= a1; x += std::max(1, (a1 - a0) / 40)) {
            if (E.top[x] < 0) continue;
            if (E.haveIris && std::fabs(x + 0.5f - E.icx) < E.irx * 1.1f) continue;   // the iris touches the lid there
            int n = 0;
            for (int y = E.top[x]; y <= E.bot[x] && n < 200; ++y, ++n) {
                const PF_Pixel& p = src.at(x, y);
                if (lum(p.red, p.green, p.blue) / 255.0f > std::min(0.45f, E.T * 0.8f)) break;
            }
            runs.push_back(n);
        }
        if (!runs.empty()) { std::nth_element(runs.begin(), runs.begin() + runs.size() / 2, runs.end()); E.lashPx = (float)runs[runs.size() / 2]; }
        else E.lashPx = 0;
        if (E.lashPx < 1.0f) E.lashPx = std::max(1.2f, E.ehh * 0.035f);
        // a found opening can start on a dark iris: then the "line" runs down the whole iris. Lines are thin.
        if (P.irisFrom == IF_SHOT) E.lashPx = std::min(E.lashPx, std::max(1.5f, E.ehh * 0.1f));
    }
    // the white, row by row (outside the iris)
    E.rowR.assign(H, -1); E.rowG.assign(H, -1); E.rowB.assign(H, -1);
    double tr = 0, tg = 0, tb = 0, tn = 0;
    for (int y = E.y0; y <= E.y1; ++y) {
        double r = 0, g = 0, b = 0, c = 0;
        for (int x = E.x0; x <= E.x1; ++x) {
            const size_t k = (size_t)y * W + x;
            if (E.A[k] < 0.9f) continue;
            if (E.haveIris) {
                const float dx = (x + 0.5f - E.icx) / (E.irx * 1.12f), dy = (y + 0.5f - E.icy) / (E.iry * 1.12f);
                if (dx * dx + dy * dy < 1.0f) continue;
            }
            const PF_Pixel& p = src.at(x, y);
            if (lum(p.red, p.green, p.blue) / 255.0f < std::max(E.T, 0.45f)) continue;   // lines and lashes
            r += p.red; g += p.green; b += p.blue; c += 1;
        }
        if (c > 0) { E.rowR[y] = (float)(r / c / 255.0); E.rowG[y] = (float)(g / c / 255.0); E.rowB[y] = (float)(b / c / 255.0); tr += r; tg += g; tb += b; tn += c; }
    }
    const float fr = tn > 0 ? (float)(tr / tn / 255.0) : 0.96f, fg = tn > 0 ? (float)(tg / tn / 255.0) : 0.96f, fb = tn > 0 ? (float)(tb / tn / 255.0) : 0.97f;
    // fill missing rows from the nearest row that had white
    int last = -1;
    for (int y = 0; y < H; ++y) if (E.rowR[y] >= 0) { last = y; } else if (last >= 0) { E.rowR[y] = E.rowR[last]; E.rowG[y] = E.rowG[last]; E.rowB[y] = E.rowB[last]; }
    last = -1;
    for (int y = H - 1; y >= 0; --y) if (E.rowR[y] >= 0) { last = y; } else if (last >= 0) { E.rowR[y] = E.rowR[last]; E.rowG[y] = E.rowG[last]; E.rowB[y] = E.rowB[last]; }
    for (int y = 0; y < H; ++y) if (E.rowR[y] < 0) { E.rowR[y] = fr; E.rowG[y] = fg; E.rowB[y] = fb; }
}

// ------------------------------------------------------------- motion
// auto glances: holds of random length, joined by quick eased saccades
inline void glanceAt(const Params& P, float t, float& ox, float& oy) {
    const float rate = std::max(0.05f, P.glanceRate);
    float tc = 0; int k = 0;
    float px = 0, py = 0, nx = 0, ny = 0, start = 0;
    auto target = [&](int i, float& x, float& y) {
        if (i <= 0) { x = 0; y = 0; return; }
        const float a = rnd(P.seed + 5u, i, 1) * 6.2832f, r = std::sqrt(rnd(P.seed + 5u, i, 2));
        const bool back = rnd(P.seed + 5u, i, 3) < 0.35f;      // often glance back to centre
        x = back ? 0.0f : std::cos(a) * r; y = back ? 0.0f : std::sin(a) * r * 0.55f;
    };
    while (true) {
        const float dur = (0.6f + 2.2f * rnd(P.seed + 5u, k, 4)) / rate;
        if (tc + dur > t || k > 100000) { start = tc; break; }
        tc += dur; ++k;
    }
    target(k - 1, px, py); target(k, nx, ny);
    const float sac = 0.07f;
    const float f = smooth01((t - start) / sac);
    ox = lerpf(px, nx, f); oy = lerpf(py, ny, f);
    if (k == 0) { ox = nx; oy = ny; }
}

inline float autoBlinkAt(const Params& P, float t) {
    if (!P.autoBlink) return 0.0f;
    const float every = std::max(0.3f, P.blinkEvery);
    // blink k happens at k*every + jitter
    const int k = (int)std::floor(t / every);
    float c = 0;
    for (int j = k - 1; j <= k + 1; ++j) {
        if (j < 0) continue;
        const float tb = j * every + every * 0.5f * rnd(P.seed + 7u, j, 1);
        const float u = t - tb;
        // close in 0.07 s, hold 0.03, open in 0.10
        if (u >= 0 && u < 0.07f) c = std::max(c, smooth01(u / 0.07f));
        else if (u >= 0.07f && u < 0.10f) c = 1.0f;
        else if (u >= 0.10f && u < 0.20f) c = std::max(c, 1.0f - smooth01((u - 0.10f) / 0.10f));
        // a double blink now and then
        if (rnd(P.seed + 7u, j, 2) < 0.2f) {
            const float u2 = u - 0.26f;
            if (u2 >= 0 && u2 < 0.06f) c = std::max(c, smooth01(u2 / 0.06f));
            else if (u2 >= 0.06f && u2 < 0.16f) c = std::max(c, 1.0f - smooth01((u2 - 0.06f) / 0.1f));
        }
    }
    return c;
}

// ------------------------------------------------------------- sparkle shapes
// four-point star: long vertical arm, shorter horizontal arm, bright core
inline float starShape(float dx, float dy, float len, float wid, float hRatio) {
    const float ax = std::fabs(dx), ay = std::fabs(dy);
    // tapered diamond arms (crisp, like a drawn sparkle)
    const float v = saturate(1.0f - ay / len) ;
    const float vArm = saturate((wid * v * v - ax) / std::max(0.4f, wid * 0.25f) + 0.5f) * (ay < len ? 1.0f : 0.0f);
    const float hl = len * hRatio;
    const float h = saturate(1.0f - ax / hl);
    const float hArm = saturate((wid * h * h - ay) / std::max(0.4f, wid * 0.25f) + 0.5f) * (ax < hl ? 1.0f : 0.0f);
    const float core = std::exp(-(dx * dx + dy * dy) / (wid * wid * 2.5f));
    return saturate(std::max(std::max(vArm, hArm), core));
}

// ------------------------------------------------------------- render
inline void render(const Params& P, const Layer& src, const Layer* irisLayer, const Eye& E, PF_Pixel* outBase, int outRowBytes) {
    const int W = E.W, H = E.H;
    auto out = [&](int x, int y) -> PF_Pixel& { return *reinterpret_cast<PF_Pixel*>(reinterpret_cast<char*>(outBase) + (size_t)y * outRowBytes + (size_t)x * sizeof(PF_Pixel)); };
    const float t = P.time;
    // where the iris looks now (px)
    float lx = 0, ly = 0;   // -1..1
    switch (P.lookMode) {
    case LM_POINT: {
        const float dx = (P.targetX - E.icx) / std::max(1.0f, E.ehw * 2.0f), dy = (P.targetY - E.icy) / std::max(1.0f, E.ehw * 2.0f);
        const float d = std::sqrt(dx * dx + dy * dy);
        const float k = d > 1e-4f ? std::tanh(d * 1.5f) / d : 0.0f;
        lx = dx * k; ly = dy * k;
        break;
    }
    case LM_GLANCE: glanceAt(P, t, lx, ly); break;
    case LM_OFFSET: lx = P.offX; ly = P.offY; break;
    default: break;
    }
    // micro-saccade jitter keeps a held eye alive
    if (P.lookMode != LM_STILL) {
        lx += (fbm2(t * 2.3f, 1.7f, P.seed + 3u) - 0.5f) * 0.05f;
        ly += (fbm2(4.1f, t * 2.3f, P.seed + 4u) - 0.5f) * 0.04f;
    }
    const float offX = lx * P.range * E.ehw, offY = ly * P.range * E.ehw * 0.6f;
    const float blink = std::max(saturate(P.blink), autoBlinkAt(P, t));
    const float inkPx = std::max(0.5f, E.lashPx * 0.5f * P.lash);
    const float ncx = E.icx + offX, ncy = E.icy + offY;     // the iris centre now
    const float rx = std::max(1.0f, E.irx), ry = std::max(1.0f, E.iry);
    // the light: catchlight sits toward it, slides only 60% with the iris
    const float la = P.lightAngle * 0.017453293f;
    const float ldx = std::cos(la), ldy = std::sin(la);
    const float follow = P.style == S_REAL ? 0.8f : 1.0f;   // drawn eyes keep the shine in the iris
    const float ccx = E.icx + offX * follow + ldx * rx * 0.48f, ccy = E.icy + offY * follow + ldy * ry * 0.42f;
    const float tw = P.twinkle;
    const float og = P.inkOutline;   // outline growth (px)
    const float pulse = 0.88f + 0.12f * std::sin(t * 3.1f * tw + 1.0f);
    const float pupR0 = 0.33f;
    const float pupR1 = clampf(pupR0 * P.pupil, 0.05f, 0.85f);
    // tears: a lens of water along the lower lid
    const float tearH = P.tears * ry * 0.55f;
    // sparkle colour by style
    const float sR = P.spark[0], sG = P.spark[1], sB = P.spark[2];

    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const size_t k = (size_t)y * W + x;
            const float px = x + 0.5f, py = y + 0.5f;
            const PF_Pixel& sp = src.at(x, y);
            const float A = E.A[k];
            float r = sp.red / 255.0f, g = sp.green / 255.0f, b = sp.blue / 255.0f;
            float a = A;
            float addR = 0, addG = 0, addB = 0, addA = 0;   // sparkles (over everything)
            float inkA = 0;                                  // their ink outline (manga), under them
            if (P.output == O_IRIS_FOUND) {
                // debug: the opening grey, the blob red, the fitted ellipse green
                const float dx = (px - E.icx) / rx, dy = (py - E.icy) / ry;
                const float ell = std::fabs(std::sqrt(dx * dx + dy * dy) - 1.0f) * std::min(rx, ry);
                PF_Pixel& o = out(x, y);
                const float gr = lum(r, g, b) * 0.5f;
                float R = gr, G = gr, B = gr;
                if (E.blob[k]) { R = 0.9f; G = 0.2f; B = 0.2f; }
                if (E.haveIris && ell < 1.2f) { R = 0.1f; G = 1.0f; B = 0.3f; }
                o.alpha = (A_u_char)std::max(A * 255.0f, (E.haveIris && ell < 1.2f) ? 255.0f : 0.0f);
                o.red = to8(R); o.green = to8(G); o.blue = to8(B);
                continue;
            }
            const bool inOpen = A > 0.001f;
            const int colTop = (x >= 0 && x < W) ? E.top[x] : -1, colBot = (x >= 0 && x < W) ? E.bot[x] : -1;
            if (inOpen && E.haveIris && P.output == O_OVER) {
                // 1) refill the white where the old iris was (auto mode)
                if (P.irisFrom != IF_LAYER) {
                    const float dx = (px - E.icx) / (rx * P.refill), dy = (py - E.icy) / (ry * P.refill);
                    const float d = std::sqrt(dx * dx + dy * dy);
                    const float m = std::max(saturate((1.0f - d) * std::min(rx, ry) * P.refill / 1.5f + 0.5f), E.maskAt(px, py));
                    // keep line art that is darker than the iris and touches the cut edge (lid lines)
                    const bool edgeLine = colTop >= 0 && (y - colTop) < std::max(2.0f, ry * 0.12f) && lum(r, g, b) < E.T * 0.6f;
                    if (m > 0 && !edgeLine) { r = lerpf(r, E.rowR[y], m); g = lerpf(g, E.rowG[y], m); b = lerpf(b, E.rowB[y], m); }
                }
                // 2) the iris where it looks now, clipped by the opening
                const float qx = px - offX, qy = py - offY;          // where to read it from
                const float dx = (qx - E.icx) / rx, dy = (qy - E.icy) / ry;
                const float d = std::sqrt(dx * dx + dy * dy);
                float im = 0; RGBA ic;
                if (P.irisFrom == IF_LAYER && irisLayer && irisLayer->ok()) {
                    // pupil remap still applies
                    float ds = d;
                    if (d < pupR1) ds = d * pupR0 / pupR1; else if (d < 1.0f) ds = pupR0 + (d - pupR1) * (1.0f - pupR0) / (1.0f - pupR1);
                    const float sc = d > 1e-5f ? ds / d : 1.0f;
                    ic = irisLayer->sample(E.icx + (qx - E.icx) * sc, E.icy + (qy - E.icy) * sc);
                    im = ic.a;
                } else {
                    im = std::max(saturate((1.0f - d) * std::min(rx, ry) / 1.2f + 0.5f), E.maskAt(qx, qy));
                    if (im > 0) {
                        float ds = d;
                        if (d < pupR1) ds = d * pupR0 / pupR1; else if (d < 1.0f) ds = pupR0 + (d - pupR1) * (1.0f - pupR0) / (1.0f - pupR1);
                        const float sc = d > 1e-5f ? ds / d : 1.0f;
                        float sx = E.icx + (qx - E.icx) * sc, sy = E.icy + (qy - E.icy) * sc;
                        // the top of the found iris may be under the lid: mirror the lower half up
                        if (sy < E.icy && colTop >= 0) {
                            const int scol = std::max(0, std::min(W - 1, (int)sx));
                            if (E.top[scol] >= 0 && sy < E.top[scol] + 2) sy = 2.0f * E.icy - sy;
                        }
                        ic = src.sample(sx, sy);
                        if (ic.a < 0.5f) { ic = src.sample(sx, 2.0f * E.icy - sy); }
                        // keep the iris dark: replace any white that sneaks in from the old surround
                        if (P.irisFrom == IF_SHOT) {
                            // soft in brightness and in distance, so a big catchlight that joins the white leaves no stair-steps
                            const float wl = saturate((lum(ic.r, ic.g, ic.b) - std::max(E.T, 0.5f)) / 0.12f + 0.5f);
                            im *= 1.0f - wl * smooth01((d - 0.7f) / 0.15f) * (1.0f - E.maskAt(qx, qy));   // never inside the found iris
                        } else if (lum(ic.r, ic.g, ic.b) > std::max(E.T, 0.5f) && d > 0.75f) im *= 0.0f;
                    }
                }
                if (im > 0.001f) {
                    float ir = ic.r, ig = ic.g, ib = ic.b;
                    // iris shading: lid shadow on top, glow in the lower half, limbal ring
                    const float vrel = (py - ncy) / ry;                   // -1 top .. 1 bottom
                    const float lidDist = colTop >= 0 ? (py - colTop) / ry : 1.0f;
                    const float shadow = P.lidShadow * (1.0f - smooth01(lidDist / 0.6f)) * 0.65f;
                    const float lim = P.limbal * smooth01((d - 0.78f) / 0.2f) * 0.75f;
                    if (P.inkOutline > 0) {
                        // ink panel: the shading is screentone (45 degree dots in the art's scale), no glow
                        const float tone = saturate(shadow + lim * 0.7f);
                        if (tone > 0.02f) {
                            const float pitch = clampf(std::min(rx, ry) * 0.09f, 2.5f, 7.0f);
                            const float u = (px + py) * 0.70710678f / pitch, v = (px - py) * 0.70710678f / pitch;
                            const float fu = u - std::floor(u) - 0.5f, fv = v - std::floor(v) - 0.5f;
                            const float rad = 0.5f * std::sqrt(tone) * 1.13f;
                            const float dot = saturate((rad - std::sqrt(fu * fu + fv * fv)) * pitch + 0.5f);
                            const float l = lerpf(lum(ir, ig, ib), 0.06f, dot);
                            ir = ig = ib = l;
                        }
                    } else {
                        ir *= 1.0f - shadow; ig *= 1.0f - shadow; ib *= 1.0f - shadow;
                        const float gl = P.irisGlow * smooth01((vrel + 0.1f) / 0.9f) * smooth01((1.0f - d) / 0.35f) * (d > pupR1 * 1.1f ? 1.0f : 0.2f);
                        if (P.style == S_MANGA) { const float l = lum(ir, ig, ib) + gl * 0.35f; ir = ig = ib = l; }
                        else { ir += P.glowCol[0] * gl * 0.45f; ig += P.glowCol[1] * gl * 0.45f; ib += P.glowCol[2] * gl * 0.45f; }
                        ir *= 1.0f - lim; ig *= 1.0f - lim; ib *= 1.0f - lim;
                    }
                    // starry specks inside the iris (panel look)
                    if (P.specks > 0.001f) {
                        const float cell = std::max(2.5f, rx * 0.11f);
                        const float rot = t * 0.05f * tw;
                        const float ux = std::cos(rot) * (qx - E.icx) - std::sin(rot) * (qy - E.icy);
                        const float uy = std::sin(rot) * (qx - E.icx) + std::cos(rot) * (qy - E.icy);
                        const int cx = (int)std::floor(ux / cell), cy = (int)std::floor(uy / cell);
                        float best = 0;
                        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
                            const int id = (cx + i) * 7919 + (cy + j) * 104729;
                            if (rnd(P.seed + P.salt * 101u + 11u, id, 1) > 0.32f * P.specks) continue;
                            const float sx = (cx + i + rnd(P.seed + P.salt * 101u + 11u, id, 2)) * cell, sy = (cy + j + rnd(P.seed + P.salt * 101u + 11u, id, 3)) * cell;
                            const float twk = 0.5f + 0.5f * std::sin(t * (2.0f + 4.0f * rnd(P.seed + P.salt * 101u + 11u, id, 4)) * tw + 6.28f * rnd(P.seed + P.salt * 101u + 11u, id, 5));
                            const float rr = cell * (0.10f + 0.16f * rnd(P.seed + P.salt * 101u + 11u, id, 6));
                            const float dd = std::sqrt((ux - sx) * (ux - sx) + (uy - sy) * (uy - sy));
                            best = std::max(best, saturate(rr - dd + 0.5f) * twk);
                        }
                        const float ks = best * P.specks * (d < 0.95f ? 1.0f : 0.0f) * (d > pupR1 * 0.7f ? 1.0f : 0.5f);
                        ir = lerpf(ir, sR, ks); ig = lerpf(ig, sG, ks); ib = lerpf(ib, sB, ks);
                    }
                    float m = im * (A > 0.5f ? 1.0f : A * 2.0f);
                    // the art's own top line stays over the iris
                    if (colTop >= 0 && (py - colTop) < E.lashPx * 1.3f + 1.0f && lum(sp.red, sp.green, sp.blue) / 255.0f < std::min(0.45f, E.T * 0.8f)) m = 0.0f;
                    r = lerpf(r, ir, m); g = lerpf(g, ig, m); b = lerpf(b, ib, m);
                }
            }
            if (inOpen && P.output == O_OVER) {
                // tears welling along the lower lid: a lens that magnifies and a bright edge
                if (tearH > 0.5f && colBot >= 0) {
                    const float up = (colBot - py);                  // px above the lower lid
                    const float wob = std::sin(px * 9.0f / E.ehw + t * 2.0f) * tearH * 0.08f;
                    const float edgeY = tearH + wob;
                    if (up < edgeY) {
                        const float k2 = saturate((edgeY - up) / 1.5f);
                        r = lerpf(r, r * 0.85f + 0.12f, k2 * 0.6f); g = lerpf(g, g * 0.85f + 0.14f, k2 * 0.6f); b = lerpf(b, b * 0.85f + 0.18f, k2 * 0.6f);
                        const float rim = saturate(std::max(0.8f, E.ehh * 0.022f) - std::fabs(up - edgeY) + 0.5f);
                        addR += rim; addG += rim; addB += rim; addA = std::max(addA, rim);
                    }
                }
                // wet line along the lower lid
                if (P.wetLine > 0.001f && colBot >= 0) {
                    const float up = colBot - py;
                    const float wo = std::max(1.0f, E.ehh * 0.05f), wsg = std::max(0.6f, E.ehh * 0.022f);
                    const float wl = std::exp(-(up - wo) * (up - wo) / (2.0f * wsg * wsg));
                    const float k2 = wl * P.wetLine * 0.6f;
                    addR += k2; addG += k2; addB += k2; addA = std::max(addA, k2);
                }
                // blink: the upper lid comes down, the lower lid rises a little
                if (blink > 0.001f && colTop >= 0) {
                    const float span = (float)(colBot - colTop + 1);
                    // the lid edge is a curve: it reaches the corners first
                    const float xr = (px - E.ecx) / E.ehw;
                    const float bow = 1.0f - 0.25f * xr * xr;
                    const float sb = smooth01(blink);
                    const float lowY = colBot - span * sb * 0.14f;
                    const float lidY = colTop + span * 0.86f * sb * (bow + (1.0f - bow) * sb);
                    const float lidK = lidY >= lowY - 0.5f ? 1.0f : saturate(lidY - py + 0.5f);
                    const float lowK = saturate(py - lowY + 0.5f);
                    const float cover = std::max(lidK, lowK);
                    r = lerpf(r, P.lid[0], cover); g = lerpf(g, P.lid[1], cover); b = lerpf(b, P.lid[2], cover);
                    // the lash line rides the closing lid; shut, it is the curve where the lids meet
                    const float lineY = std::min(lidY, lowY);
                    const float lash = saturate(inkPx * (0.8f + 0.4f * blink) - std::fabs(py - lineY) + 0.5f) * smooth01(blink / 0.12f);
                    r = lerpf(r, 0.08f, lash); g = lerpf(g, 0.06f, lash); b = lerpf(b, 0.07f, lash);
                }
            }
            // sparkles on the iris (catchlight, star) - under the lid when it closes
            const float lidOpen = 1.0f - smooth01(blink / 0.5f);
            if (E.haveIris && lidOpen > 0.001f && A > 0.01f) {
                // main catchlight: a hard rounded oval crossing the iris edge
                if (P.catchlight > 0.001f) {
                    const float cr0 = rx * 0.27f * P.catchSize, cr1 = ry * 0.19f * P.catchSize;
                    const float ang = la + 0.4f;
                    const float ux = std::cos(ang) * (px - ccx) + std::sin(ang) * (py - ccy);
                    const float uy = -std::sin(ang) * (px - ccx) + std::cos(ang) * (py - ccy);
                    const float dd = std::sqrt((ux / cr0) * (ux / cr0) + (uy / cr1) * (uy / cr1));
                    float c;
                    if (P.style == S_REAL) c = saturate((1.0f - dd) * 3.0f) * 0.9f + std::exp(-dd * dd * 1.2f) * 0.25f;
                    else c = saturate((1.0f - dd) * std::min(cr0, cr1) + 0.5f);
                    float cg = 0;   // the same shapes grown by the outline width
                    if (og > 0) {
                        const float ddg = std::sqrt((ux / (cr0 + og)) * (ux / (cr0 + og)) + (uy / (cr1 + og)) * (uy / (cr1 + og)));
                        cg = saturate((1.0f - ddg) * std::min(cr0 + og, cr1 + og) + 0.5f);
                    }
                    // a small second dot on the opposite low side
                    const float sx2 = E.icx + offX * follow - ldx * rx * 0.42f, sy2 = E.icy + offY * follow - ldy * ry * 0.38f + ry * 0.1f;
                    const float d2 = std::sqrt((px - sx2) * (px - sx2) + (py - sy2) * (py - sy2)) / (rx * 0.09f * P.catchSize);
                    c = std::max(c, (P.style == S_REAL ? std::exp(-d2 * d2 * 2.0f) * 0.8f : saturate((1.0f - d2) * rx * 0.09f + 0.5f)) * 0.9f);
                    if (og > 0) {
                        const float r2 = rx * 0.09f * P.catchSize + og;
                        cg = std::max(cg, saturate(r2 - std::sqrt((px - sx2) * (px - sx2) + (py - sy2) * (py - sy2)) + 0.5f));
                        inkA = std::max(inkA, cg * P.catchlight * lidOpen);
                    }
                    c *= P.catchlight * lidOpen;
                    addR = std::max(addR, c * sR); addG = std::max(addG, c * sG); addB = std::max(addB, c * sB); addA = std::max(addA, c);
                }
                // the star: long vertical arm, short horizontal, a companion, a faint streak down
                if (P.star > 0.001f) {
                    const float sz = rx * 0.68f * P.starSize * pulse;
                    const float scx = ncx + rx * 0.02f, scy = ncy - ry * 0.08f;
                    const float wid = std::max(0.8f, sz * 0.10f);
                    float s = starShape(px - scx, py - scy, sz, wid, 0.66f);
                    float sg = og > 0 ? starShape(px - scx, py - scy, sz + og * 1.5f, wid + og, 0.66f) : 0.0f;
                    { const float rr = ((px - scx) * (px - scx) + (py - scy) * (py - scy)) / (sz * sz * 0.09f); s = std::max(s, std::exp(-rr) * 0.45f); }
                    const float sz2 = sz * 0.42f * (0.8f + 0.2f * std::sin(t * 4.3f * tw));
                    s = std::max(s, starShape(px - (ncx - rx * 0.52f), py - (ncy - ry * 0.12f), sz2, std::max(0.6f, wid * 0.7f), 0.9f) * 0.95f);
                    if (og > 0) sg = std::max(sg, starShape(px - (ncx - rx * 0.52f), py - (ncy - ry * 0.12f), sz2 + og * 1.5f, std::max(0.6f, wid * 0.7f) + og, 0.9f));
                    // the faint reflection streak below the star
                    const float sdx = std::fabs(px - scx), sdy = py - scy;
                    if (sdy > 0 && sdy < ry * 0.9f) s = std::max(s, saturate(wid * 0.35f - sdx + 0.5f) * (1.0f - sdy / (ry * 0.9f)) * 0.55f);
                    // only inside the iris
                    const float dx = (px - ncx) / rx, dy = (py - ncy) / ry;
                    const float inIris = saturate((1.05f - std::sqrt(dx * dx + dy * dy)) * std::min(rx, ry) / 1.5f + 0.5f);
                    s *= inIris;
                    s *= P.star * lidOpen * (P.style == S_REAL ? 0.55f : 1.0f);
                    if (og > 0) inkA = std::max(inkA, sg * inIris * P.star * lidOpen);
                    addR = std::max(addR, s * sR); addG = std::max(addG, s * sG); addB = std::max(addB, s * sB); addA = std::max(addA, s);
                }
            }
            // lash-line twinkles: pop along the top of the opening, partly outside it
            if (P.lashSparkles > 0.001f && E.x1 >= E.x0) {
                const int N = 6;
                for (int i = 0; i < N; ++i) {
                    const float period = 1.6f / std::max(0.1f, tw);
                    const float ph = t / period + rnd(P.seed + P.salt * 101u + 13u, i, 1);
                    const int gen = (int)std::floor(ph);
                    const float f = ph - gen;
                    const int id = i * 977 + gen * 31;
                    if (rnd(P.seed + P.salt * 101u + 13u, id, 2) > P.lashSparkles) continue;
                    const float u = 0.08f + 0.84f * rnd(P.seed + P.salt * 101u + 13u, id, 3);
                    const int col = std::max(0, std::min(W - 1, (int)(E.x0 + u * (E.x1 - E.x0))));
                    if (E.top[col] < 0) continue;
                    const float lowSide = rnd(P.seed + P.salt * 101u + 13u, id, 5) < 0.25f;
                    const float sx = col + 0.5f, sy = (lowSide ? E.bot[col] + 2.0f : E.top[col] - 2.0f) + (rnd(P.seed + P.salt * 101u + 13u, id, 4) - 0.5f) * E.ehh * 0.12f;
                    const float life = std::sin(3.14159f * f);
                    const float sz = E.ehh * 0.26f * life * (0.6f + 0.6f * rnd(P.seed + P.salt * 101u + 13u, id, 6));
                    if (sz < 0.8f || std::fabs(px - sx) > sz + og * 2.0f || std::fabs(py - sy) > sz + og * 2.0f) continue;
                    const float s = starShape(px - sx, py - sy, sz, std::max(0.6f, sz * 0.12f), 1.0f) * P.lashSparkles * life;
                    if (og > 0) inkA = std::max(inkA, starShape(px - sx, py - sy, sz + og * 1.5f, std::max(0.6f, sz * 0.12f) + og, 1.0f) * P.lashSparkles * life);
                    addR = std::max(addR, s * sR); addG = std::max(addG, s * sG); addB = std::max(addB, s * sB); addA = std::max(addA, s);
                }
            }
            // composite: the ink outline sits under the sparkles; both become one sparkle layer
            if (inkA > 0.001f) {
                const float A1 = saturate(addA), I1 = saturate(inkA) * (1.0f - A1), At = A1 + I1;
                const float cr = A1 > 0 ? std::min(1.0f, addR / std::max(addA, 1e-4f)) : 0, cg2 = A1 > 0 ? std::min(1.0f, addG / std::max(addA, 1e-4f)) : 0, cb = A1 > 0 ? std::min(1.0f, addB / std::max(addA, 1e-4f)) : 0;
                const float ink = 0.06f;
                addR = (cr * A1 + ink * I1) / At * At; addG = (cg2 * A1 + ink * I1) / At * At; addB = (cb * A1 + ink * I1) / At * At; addA = At;
            }
            PF_Pixel& o = out(x, y);
            if (P.output == O_SPARKLES_ONLY) {
                const float aa = saturate(addA) * P.opacity;
                o.alpha = to8(aa);
                o.red = to8(aa > 0 ? std::min(1.0f, addR / std::max(addA, 1e-4f)) : 0); o.green = to8(aa > 0 ? std::min(1.0f, addG / std::max(addA, 1e-4f)) : 0); o.blue = to8(aa > 0 ? std::min(1.0f, addB / std::max(addA, 1e-4f)) : 0);
                continue;
            }
            // mix the change by Opacity, then sparkles over (they may sit outside the opening)
            const float orr = sp.red / 255.0f, og = sp.green / 255.0f, ob = sp.blue / 255.0f;
            r = lerpf(orr, r, P.opacity); g = lerpf(og, g, P.opacity); b = lerpf(ob, b, P.opacity);
            const float sa = saturate(addA) * P.opacity;
            float R = r * a, G = g * a, B = b * a, Aout = a;
            if (sa > 0) {
                const float cr = std::min(1.0f, addR / std::max(addA, 1e-4f)), cg = std::min(1.0f, addG / std::max(addA, 1e-4f)), cb = std::min(1.0f, addB / std::max(addA, 1e-4f));
                R = cr * sa + R * (1 - sa); G = cg * sa + G * (1 - sa); B = cb * sa + B * (1 - sa); Aout = sa + Aout * (1 - sa);
            }
            if (Aout <= 1e-5f) { o.alpha = 0; o.red = o.green = o.blue = 0; continue; }
            o.alpha = to8(Aout); o.red = to8(R / Aout); o.green = to8(G / Aout); o.blue = to8(B / Aout);
        }
    }
}

} // namespace eyesp
} // namespace ztfx
