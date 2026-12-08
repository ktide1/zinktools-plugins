/*
 * ZTFX_Stick.h - the tracker, the follow filter and the renderer of ZT Stick.
 *
 * ZT Stick pins an FX layer to a moving spot on another layer's artwork. This
 * header is everything that decides WHERE the spot is and what the picture
 * looks like; ZT_Stick.cpp only reads parameters, checks frames out of After
 * Effects and answers layer-transform questions. tests/stick_preview.cpp calls
 * the same functions on synthetic and real frames.
 *
 * HOW THE SPOT IS FOUND (stateless: every frame is solved from scratch against
 * the Reference Time frame, so scrubbing and farm renders match)
 *
 *   1. From the follow picture at the reference time a round PATCH around the
 *      stick point is kept as a small image pyramid. If the clicked point is on
 *      flat colour the patch is moved to the best-textured place nearby
 *      (Shi-Tomasi corner score, "Snap To Detail"); the offset back to the
 *      clicked point is remembered, so the picture still sits where the user
 *      clicked.
 *   2. In the follow picture at the wanted time the patch is searched for with
 *      zero-mean normalised cross-correlation (ZNCC), weighted by a round
 *      window and by the patch's own alpha. Coarse to fine: every position of
 *      the search window at the top pyramid level (about a tenth of the patch
 *      across), the best five candidates carried down level by level, the last
 *      step at full resolution with a parabola fit for the sub-pixel part.
 *      ZNCC ignores brightness and contrast changes, so a flash or a grade on
 *      the follow layer does not throw it.
 *   3. If the match is weak, or rotation is wanted, the patch is also tried
 *      turned in 30 degree steps, then the angle (and the size) are refined by
 *      a small direct search. Three satellite patches around the point then
 *      give a longer lever arm for the final rotation and scale (a pinned
 *      Procrustes fit), when they have artwork under them and agree.
 *   4. The score of the last match is the CONFIDENCE.
 *
 * FEEL. The solved spot at a short run of neighbouring frames is combined with
 * fixed weights: the step response of a damped spring (Lag / Overshoot), a
 * gaussian (Smooth). No state is carried from frame to frame.
 *
 * Portable C++17, no I/O, no platform headers.
 */

#pragma once

#include "ZTFX_Common.h"

#include <map>

namespace ztstick {

using namespace ztfx;

enum { STK_FOLLOW_POS = 1, STK_FOLLOW_ROT, STK_FOLLOW_SCALE };
enum { STK_MOTION_AUTO = 1, STK_MOTION_PIXELS, STK_MOTION_XFORM };
enum { STK_LOST_HOLD = 1, STK_LOST_FADE, STK_LOST_KEEP };
enum { STK_MARK_NONE = 1, STK_MARK_RING, STK_MARK_SPARK, STK_MARK_CROSS };

constexpr int kStkHoldFrames = 24;   // Hold Last Good looks this far back
constexpr int kStkFadeFrames = 6;    // Fade Out takes this long
constexpr int kStkMaxLag     = 24;   // longest spring window, frames
constexpr int kStkMaxLevels  = 6;
constexpr int kStkChain      = 8;    // frames walked back to settle a look-alike

inline float stkWrapPi(float a) {
    while (a > kPI) a -= 2.0f * kPI;
    while (a < -kPI) a += 2.0f * kPI;
    return a;
}

// ------------------------------------------------------------- pyramid ----
// A crop of one picture as a "feature" pyramid. The feature is one number per
// pixel, alpha * (0.235 + 0.765 * luma): transparent is 0, opaque black is
// 0.235, opaque white is 1, so black line art on nothing still has an edge.
struct StkPyr {
    int L = 0;                 // top level
    int x0 = 0, y0 = 0;        // level-0 origin, picture pixels
    int w[kStkMaxLevels] = {0, 0, 0, 0, 0, 0};
    int h[kStkMaxLevels] = {0, 0, 0, 0, 0, 0};
    std::vector<float> f[kStkMaxLevels];
    std::vector<float> a[kStkMaxLevels];   // alpha, reference only
};

inline void stkBuildPyr(const Img& img, float cx, float cy, float ext, float reach,
                        int L, bool wantAlpha, StkPyr& p) {
    L = std::max(0, std::min(L, kStkMaxLevels - 1));
    const int step = 1 << L;
    const float lx = std::max(cx - ext, -reach), hx = std::min(cx + ext, (float)img.w + reach);
    const float ly = std::max(cy - ext, -reach), hy = std::min(cy + ext, (float)img.h + reach);
    const int X0 = (int)std::floor(lx / step) * step;
    const int Y0 = (int)std::floor(ly / step) * step;
    int X1 = (int)std::ceil(hx / step) * step, Y1 = (int)std::ceil(hy / step) * step;
    if (X1 < X0 + step) X1 = X0 + step;
    if (Y1 < Y0 + step) Y1 = Y0 + step;
    p.L = L; p.x0 = X0; p.y0 = Y0;
    p.w[0] = X1 - X0; p.h[0] = Y1 - Y0;
    const int W = p.w[0], H = p.h[0];
    p.f[0].assign((size_t)W * H, 0.0f);
    if (wantAlpha) p.a[0].assign((size_t)W * H, 0.0f); else p.a[0].clear();
    const int xa = std::max(0, -X0), xb = std::min(W, img.w - X0);
    const float k = 1.0f / (255.0f * 255.0f);
#pragma omp parallel for schedule(static)
    for (int y = 0; y < H; ++y) {
        const int Y = Y0 + y;
        if (Y < 0 || Y >= img.h) continue;
        const PF_Pixel* sp = img.row(Y) + X0;
        float* fp = &p.f[0][(size_t)y * W];
        for (int x = xa; x < xb; ++x) {
            const PF_Pixel& s = sp[x];
            const float lum = 0.299f * s.red + 0.587f * s.green + 0.114f * s.blue;
            fp[x] = (float)s.alpha * (60.0f + 0.765f * lum) * k;
        }
        if (wantAlpha) {
            float* ap = &p.a[0][(size_t)y * W];
            for (int x = xa; x < xb; ++x) ap[x] = sp[x].alpha * (1.0f / 255.0f);
        }
    }
    for (int l = 1; l <= L; ++l) {
        const int w2 = p.w[l - 1] / 2, h2 = p.h[l - 1] / 2, wp = p.w[l - 1];
        p.w[l] = w2; p.h[l] = h2;
        for (int pass = 0; pass < (wantAlpha ? 2 : 1); ++pass) {
            const std::vector<float>& src = pass ? p.a[l - 1] : p.f[l - 1];
            std::vector<float>& dst = pass ? p.a[l] : p.f[l];
            dst.assign((size_t)w2 * h2, 0.0f);
            for (int y = 0; y < h2; ++y) {
                const float* r0 = &src[(size_t)(2 * y) * wp];
                const float* r1 = r0 + wp;
                float* d = &dst[(size_t)y * w2];
                for (int x = 0; x < w2; ++x)
                    d[x] = 0.25f * (r0[2 * x] + r0[2 * x + 1] + r1[2 * x] + r1[2 * x + 1]);
            }
        }
    }
    for (int l = L + 1; l < kStkMaxLevels; ++l) { p.w[l] = p.h[l] = 0; p.f[l].clear(); p.a[l].clear(); }
}

inline float stkSamp(const std::vector<float>& v, int w, int h, float x, float y) {
    if (w <= 0 || h <= 0) return 0.0f;
    x = clampf(x, 0.0f, (float)(w - 1));
    y = clampf(y, 0.0f, (float)(h - 1));
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float fx = x - x0, fy = y - y0;
    const float* r0 = &v[(size_t)y0 * w];
    const float* r1 = &v[(size_t)y1 * w];
    return (r0[x0] * (1 - fx) + r0[x1] * fx) * (1 - fy) + (r1[x0] * (1 - fx) + r1[x1] * fx) * fy;
}

// ------------------------------------------------------------ template ----
// The reference patch as it would look turned by `ang` and sized by `scl`,
// sampled on the pixel grid of pyramid level l, with its weights.
struct StkTmpl {
    int n = 0;
    std::vector<float> W, WT;
    float sw = 0, mt = 0, vt = 0;
    bool textured = false;
};

// (px, py): patch centre in reference-picture pixels.
inline void stkBuildTmpl(const StkPyr& r, int l, float px, float py, int n,
                         float ang, float scl, StkTmpl& t) {
    const int side = 2 * n + 1;
    t.n = n;
    t.W.assign((size_t)side * side, 0.0f);
    t.WT.assign((size_t)side * side, 0.0f);
    const float inv = 1.0f / (float)(1 << l);
    const float tcx = (px - r.x0 + 0.5f) * inv - 0.5f;
    const float tcy = (py - r.y0 + 0.5f) * inv - 0.5f;
    const float c = std::cos(ang) / scl, s = std::sin(ang) / scl;
    const float rn = 1.0f / ((float)n + 0.5f);
    double sw = 0, swt = 0, swtt = 0;
    std::vector<float> T((size_t)side * side);
    for (int dy = -n; dy <= n; ++dy)
        for (int dx = -n; dx <= n; ++dx) {
            const size_t k = (size_t)(dy + n) * side + (dx + n);
            const float rr = std::sqrt((float)(dx * dx + dy * dy)) * rn;
            const float win = 1.0f - smoothstepf(0.7f, 1.0f, rr);
            if (win <= 0.0f) { T[k] = 0.0f; continue; }
            // current = reference turned by +ang, so look back through -ang
            const float ox = c * dx + s * dy, oy = -s * dx + c * dy;
            const float tv = stkSamp(r.f[l], r.w[l], r.h[l], tcx + ox, tcy + oy);
            const float av = r.a[l].empty() ? 1.0f
                           : stkSamp(r.a[l], r.w[l], r.h[l], tcx + ox, tcy + oy);
            const float w = win * (0.3f + 0.7f * av);
            T[k] = tv; t.W[k] = w;
            sw += w; swt += (double)w * tv; swtt += (double)w * tv * tv;
        }
    t.sw = (float)sw;
    t.mt = sw > 0 ? (float)(swt / sw) : 0.0f;
    t.vt = (float)std::max(0.0, swtt - swt * (double)t.mt);
    for (size_t k = 0; k < T.size(); ++k) t.WT[k] = t.W[k] * (T[k] - t.mt);
    // "textured": standard deviation above about 2.5 levels of 255
    t.textured = sw > 0 && (t.vt / t.sw) > 1.0e-4f;
}

// ZNCC of the template against the crop with the template centre on pixel
// (i, j) of level l. -2 = the patch does not fit in the crop.
// contrast (optional): how strong the picture's detail is there next to the
// patch's own, as a ratio of standard deviations.
inline float stkScore(const StkPyr& c, int l, int i, int j, const StkTmpl& t,
                      float* contrast = nullptr) {
    const int n = t.n, w = c.w[l], h = c.h[l];
    if (i - n < 0 || j - n < 0 || i + n >= w || j + n >= h) return -2.0f;
    if (!t.textured) return 0.0f;
    const int side = 2 * n + 1;
    float sc = 0, scc = 0, stc = 0;
    const float* W = t.W.data();
    const float* WT = t.WT.data();
    for (int dy = 0; dy < side; ++dy) {
        const float* row = &c.f[l][(size_t)(j - n + dy) * w + (i - n)];
        float a0 = 0, a1 = 0, a2 = 0;
        for (int dx = 0; dx < side; ++dx) {
            const float v = row[dx], wv = W[dx] * v;
            a0 += wv; a1 += wv * v; a2 += WT[dx] * v;
        }
        sc += a0; scc += a1; stc += a2;
        W += side; WT += side;
    }
    const float varc = scc - sc * sc / t.sw;
    if (contrast) *contrast = 0.0f;
    if (varc < 1.0e-4f * t.sw) return 0.0f;        // nothing there to compare
    if (contrast) *contrast = std::sqrt(varc / t.vt);
    return stc / std::sqrt(varc * t.vt);
}

struct StkHit { float score = -2.0f; int i = 0, j = 0; float sx = 0, sy = 0; };

inline float stkParabola(float sm, float s0, float sp) {
    if (sm < -1.5f || sp < -1.5f) return 0.0f;
    const float den = sm - 2.0f * s0 + sp;
    if (den > -1.0e-7f) return 0.0f;
    return clampf(0.5f * (sm - sp) / den, -0.5f, 0.5f);
}

inline StkHit stkSearch(const StkPyr& c, int l, const StkTmpl& t,
                        int i0, int i1, int j0, int j1, bool subpix) {
    StkHit b;
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            const float s = stkScore(c, l, i, j, t);
            if (s > b.score) { b.score = s; b.i = i; b.j = j; }
        }
    if (subpix && b.score > -1.5f && b.score < 0.9995f) {
        b.sx = stkParabola(stkScore(c, l, b.i - 1, b.j, t), b.score, stkScore(c, l, b.i + 1, b.j, t));
        b.sy = stkParabola(stkScore(c, l, b.i, b.j - 1, t), b.score, stkScore(c, l, b.i, b.j + 1, t));
    }
    return b;
}

// ----------------------------------------------------------- reference ----
struct StkRef {
    StkPyr pyr;
    int   L = 0;
    float sx = 0, sy = 0;        // the stick point the user clicked
    float cx = 0, cy = 0;        // patch centre (whole pixels)
    float n0 = 8;                // patch half size, pixels
    float satR = 0, satN = 0;    // satellite ring radius and half size
    float satOx[3] = {0, 0, 0}, satOy[3] = {0, 0, 0};
    bool  satOk[3] = {false, false, false};
    bool  textured = false;
    bool  snapped = false;
    int   w = 0, h = 0;
};

inline int stkLevelN(const StkRef& R, int l) {
    return std::max(2, (int)(R.n0 / (float)(1 << l) + 0.5f));
}

// patchPx: patch width in picture pixels. snapPx: how far the patch may move
// off the clicked point to find detail (0 = stay).
inline void stkBuildRef(const Img& img, float stickX, float stickY, float patchPx,
                        float snapPx, StkRef& R) {
    patchPx = clampf(patchPx, 12.0f, 400.0f);
    R.w = img.w; R.h = img.h;
    R.sx = stickX; R.sy = stickY;
    R.n0 = std::floor(patchPx * 0.5f);
    R.satR = patchPx * 0.9f;
    R.satN = std::floor(patchPx * 0.375f);
    int L = 0;
    while (L < 4 && patchPx / (float)(1 << (L + 1)) >= 9.0f) ++L;
    R.L = L;
    const float ext = snapPx + (R.satR + R.satN) * 2.0f + 8.0f + (float)(1 << L);
    stkBuildPyr(img, stickX, stickY, ext, ext, L, true, R.pyr);

    R.cx = std::floor(stickX + 0.5f);
    R.cy = std::floor(stickY + 0.5f);
    R.snapped = false;

    // Snap To Detail: smaller eigenvalue of the gradient structure tensor over a
    // patch-sized box, at level 1 (or 0 for tiny patches).
    if (snapPx >= 1.0f) {
        const int l = std::min(1, L);
        const int w = R.pyr.w[l], h = R.pyr.h[l];
        const std::vector<float>& F = R.pyr.f[l];
        const float inv = 1.0f / (float)(1 << l);
        // summed-area tables of Ix^2, Iy^2, IxIy
        std::vector<double> sxx((size_t)(w + 1) * (h + 1), 0.0), syy(sxx), sxy(sxx);
        for (int y = 0; y < h; ++y) {
            double rxx = 0, ryy = 0, rxy = 0;
            for (int x = 0; x < w; ++x) {
                float gx = 0, gy = 0;
                if (x > 0 && x < w - 1 && y > 0 && y < h - 1) {
                    gx = 0.5f * (F[(size_t)y * w + x + 1] - F[(size_t)y * w + x - 1]);
                    gy = 0.5f * (F[(size_t)(y + 1) * w + x] - F[(size_t)(y - 1) * w + x]);
                }
                rxx += gx * gx; ryy += gy * gy; rxy += gx * gy;
                const size_t k = (size_t)(y + 1) * (w + 1) + (x + 1), up = (size_t)y * (w + 1) + (x + 1);
                sxx[k] = sxx[up] + rxx; syy[k] = syy[up] + ryy; sxy[k] = sxy[up] + rxy;
            }
        }
        const int nb = std::max(2, (int)(R.n0 * inv * 0.8f));
        auto box = [&](const std::vector<double>& S, int x, int y) {
            const int xa = std::max(0, x - nb), xb = std::min(w, x + nb + 1);
            const int ya = std::max(0, y - nb), yb = std::min(h, y + nb + 1);
            return S[(size_t)yb * (w + 1) + xb] - S[(size_t)ya * (w + 1) + xb]
                 - S[(size_t)yb * (w + 1) + xa] + S[(size_t)ya * (w + 1) + xa];
        };
        auto lam = [&](int x, int y) {
            const double a = box(sxx, x, y), b = box(sxy, x, y), d = box(syy, x, y);
            const double tr = a + d, det = a * d - b * b;
            return (float)(0.5 * (tr - std::sqrt(std::max(0.0, tr * tr - 4.0 * det))));
        };
        const int ci = (int)std::floor((R.cx - R.pyr.x0 + 0.5f) * inv);
        const int cj = (int)std::floor((R.cy - R.pyr.y0 + 0.5f) * inv);
        auto lamMax = [&](int x, int y) {
            const double a = box(sxx, x, y), b = box(sxy, x, y), d = box(syy, x, y);
            const double tr = a + d, det = a * d - b * b;
            return (float)(0.5 * (tr + std::sqrt(std::max(0.0, tr * tr - 4.0 * det))));
        };
        const float here = lam(ci, cj);
        float best = -1.0f; int bi = ci, bj = cj;
        // Two rounds: the asked radius, then 2.5x wider if the best spot found is
        // still only an edge (two parallel ink lines of a limb: a patch slides
        // along those and cannot tell where it is).
        for (int round = 0; round < 2; ++round) {
            const int rad = std::max(1, (int)(snapPx * inv * (round ? 2.5f : 1.0f) + 0.5f));
            best = -1.0f; bi = ci; bj = cj;
            for (int j = cj - rad; j <= cj + rad; ++j)
                for (int i = ci - rad; i <= ci + rad; ++i) {
                    if (i < 0 || j < 0 || i >= w || j >= h) continue;
                    const float d2 = (float)((i - ci) * (i - ci) + (j - cj) * (j - cj)) / (float)(rad * rad);
                    if (d2 > 1.0f) continue;
                    const float s = lam(i, j) * (1.0f - 0.5f * d2);
                    if (s > best) { best = s; bi = i; bj = j; }
                }
            if (lam(bi, bj) >= 0.08f * lamMax(bi, bj)) break;
        }
        // move only for a clear gain: the clicked spot wins a near tie
        if (best > here * 1.6f + 1.0e-6f && (bi != ci || bj != cj)) {
            R.cx = std::floor(R.pyr.x0 + (bi + 0.5f) * (float)(1 << l) - 0.5f + 0.5f);
            R.cy = std::floor(R.pyr.y0 + (bj + 0.5f) * (float)(1 << l) - 0.5f + 0.5f);
            R.snapped = true;
        }
    }

    StkTmpl t;
    stkBuildTmpl(R.pyr, 0, R.cx, R.cy, (int)R.n0, 0.0f, 1.0f, t);
    R.textured = t.textured;
    const int sn = std::max(2, (int)(R.satN / (float)(1 << std::min(1, L)) + 0.5f));
    for (int k = 0; k < 3; ++k) {
        const float a = (90.0f + 120.0f * k) * kPI / 180.0f;
        R.satOx[k] = std::floor(R.satR * std::cos(a) + 0.5f);
        R.satOy[k] = std::floor(R.satR * std::sin(a) + 0.5f);
        stkBuildTmpl(R.pyr, std::min(1, L), R.cx + R.satOx[k], R.cy + R.satOy[k], sn, 0.0f, 1.0f, t);
        R.satOk[k] = t.textured;
    }
}

// --------------------------------------------------------------- track ----
// One solved frame, in follow-picture pixels.
struct StkRaw {
    float x = 0, y = 0;        // where the clicked stick point is now
    float cx = 0, cy = 0;      // where the patch centre is now
    float ang = 0, scl = 1;
    float conf = 0;
    bool  have = false;
    bool  amb = false;         // a look-alike elsewhere scored nearly as well
};

struct StkCand { float score; int i, j, hyp; };

inline StkRaw stkTrackOnce(const StkRef& R, const Img& img, int modeAsked, float range,
                           const StkRaw* hint) {
    StkRaw out;
    out.have = true;
    const float ddx = R.sx - R.cx, ddy = R.sy - R.cy;     // patch centre -> click
    // A snapped patch sits off the clicked point, and that offset turns with the
    // artwork: read the turn even when only Position is asked for.
    const int mode = (modeAsked == STK_FOLLOW_POS && ddx * ddx + ddy * ddy > 2.25f)
                   ? (int)STK_FOLLOW_ROT : modeAsked;
    auto finish = [&](float CX, float CY, float ang, float scl, float conf) {
        const float c = std::cos(ang) * scl, s = std::sin(ang) * scl;
        out.cx = CX; out.cy = CY; out.ang = ang; out.scl = scl;
        out.x = CX + c * ddx - s * ddy;
        out.y = CY + s * ddx + c * ddy;
        out.conf = clampf(conf, 0.0f, 1.0f);
    };
    if (!R.textured) { finish(R.cx, R.cy, 0.0f, 1.0f, 0.0f); return out; }

    const bool local = hint != nullptr;
    const float pcx = local ? hint->cx : R.cx, pcy = local ? hint->cy : R.cy;
    const float a0 = local ? hint->ang : 0.0f;
    const float s0 = (local && mode >= STK_FOLLOW_SCALE) ? hint->scl : 1.0f;
    const float rng = local ? std::min(range, std::max(R.n0 * 1.2f, 12.0f)) : range;
    const int L = R.L, lr = std::min(1, L);
    const float reach = (mode >= STK_FOLLOW_ROT ? 1.6f * R.satR + R.satN : R.n0)
                      + 8.0f + (float)(2 << L);

    StkPyr C;
    stkBuildPyr(img, pcx, pcy, rng + reach, reach, L, false, C);
    auto toLvl = [&](float X, int x0, int l) { return (X - x0 + 0.5f) / (float)(1 << l) - 0.5f; };
    auto toImg = [&](float i, int x0, int l) { return x0 + (i + 0.5f) * (float)(1 << l) - 0.5f; };

    StkTmpl t;
    // Nothing moved: say so exactly, so a still frame stays a bit-exact copy.
    if (!local) {
        stkBuildTmpl(R.pyr, 0, R.cx, R.cy, (int)R.n0, 0.0f, 1.0f, t);
        const float s = stkScore(C, 0, (int)R.cx - C.x0, (int)R.cy - C.y0, t);
        if (s >= 0.9995f) { finish(R.cx, R.cy, 0.0f, 1.0f, 1.0f); return out; }
    }

    const int nL = stkLevelN(R, L);
    const int ci = (int)std::floor(toLvl(pcx, C.x0, L) + 0.5f);
    const int cj = (int)std::floor(toLvl(pcy, C.y0, L) + 0.5f);
    const int rr = (int)std::ceil(rng / (float)(1 << L)) + 1;
    const int i0 = std::max(nL, ci - rr), i1 = std::min(C.w[L] - 1 - nL, ci + rr);
    const int j0 = std::max(nL, cj - rr), j1 = std::min(C.h[L] - 1 - nL, cj + rr);
    if (i1 < i0 || j1 < j0) { finish(pcx, pcy, a0, s0, 0.0f); return out; }
    const int mw = i1 - i0 + 1, mh = j1 - j0 + 1;
    std::vector<float> map((size_t)mw * mh);

    bool ambLast = false, amb = false;
    // Coarse pass for a list of trial (angle, size) pairs; the best candidate is
    // refined to the end.
    auto solve = [&](const float* angs, const float* scls, int nA, float& oCX, float& oCY,
                     float& oAng, float& oScl) -> float {
        std::vector<StkCand> cands;
        for (int hyp = 0; hyp < nA; ++hyp) {
            StkTmpl tc;
            stkBuildTmpl(R.pyr, L, R.cx, R.cy, nL, angs[hyp], scls[hyp], tc);
            if (!tc.textured) continue;
#pragma omp parallel for schedule(static)
            for (int j = 0; j < mh; ++j)
                for (int i = 0; i < mw; ++i)
                    map[(size_t)j * mw + i] = stkScore(C, L, i0 + i, j0 + j, tc);
            for (int j = 0; j < mh; ++j)
                for (int i = 0; i < mw; ++i) {
                    const float s = map[(size_t)j * mw + i];
                    if (s < 0.2f) continue;
                    bool peak = true;
                    for (int v = -1; v <= 1 && peak; ++v)
                        for (int u = -1; u <= 1; ++u) {
                            if (!u && !v) continue;
                            const int x = i + u, y = j + v;
                            if (x < 0 || y < 0 || x >= mw || y >= mh) continue;
                            const float q = map[(size_t)y * mw + x];
                            // strict on one side so a plateau yields one peak
                            if (q > s || (q == s && (v < 0 || (v == 0 && u < 0)))) { peak = false; break; }
                        }
                    if (peak) cands.push_back({ s, i0 + i, j0 + j, hyp });
                }
        }
        if (cands.empty()) return -1.0f;
        std::sort(cands.begin(), cands.end(), [](const StkCand& a, const StkCand& b) {
            if (a.score != b.score) return a.score > b.score;
            if (a.hyp != b.hyp) return a.hyp < b.hyp;
            if (a.j != b.j) return a.j < b.j;
            return a.i < b.i;
        });
        // top five, kept apart
        StkCand top[5]; int nTop = 0;
        for (size_t k = 0; k < cands.size() && nTop < 5; ++k) {
            bool far = true;
            for (int q = 0; q < nTop; ++q)
                if (std::abs(top[q].i - cands[k].i) <= 2 && std::abs(top[q].j - cands[k].j) <= 2) far = false;
            if (far) top[nTop++] = cands[k];
        }
        // carry each down to level lr
        float bestS = -2.0f; int bi = 0, bj = 0, bh = 0;
        float candS[5] = { -2.0f, -2.0f, -2.0f, -2.0f, -2.0f }; int candI[5] = {0, 0, 0, 0, 0}, candJ[5] = {0, 0, 0, 0, 0};
        for (int q = 0; q < nTop; ++q) {
            int i = top[q].i, j = top[q].j;
            float s = top[q].score;
            for (int l = L - 1; l >= lr; --l) {
                StkTmpl tl;
                stkBuildTmpl(R.pyr, l, R.cx, R.cy, stkLevelN(R, l), angs[top[q].hyp], scls[top[q].hyp], tl);
                const int wd = (l == L - 1) ? 1 : 0;      // a little wider on the first step down
                const StkHit hit = stkSearch(C, l, tl, 2 * i - 1 - wd, 2 * i + 2 + wd, 2 * j - 1 - wd, 2 * j + 2 + wd, false);
                if (hit.score < -1.5f) { s = -2.0f; break; }
                i = hit.i; j = hit.j; s = hit.score;
            }
            candS[q] = s; candI[q] = i; candJ[q] = j;
            if (s > bestS) { bestS = s; bi = i; bj = j; bh = top[q].hyp; }
        }
        if (bestS < -1.5f) return -1.0f;
        // Half resolution blurs look-alikes together: let the runner-up contest
        // the winner at full resolution before anything is built on it.
        if (lr > 0) {
            int q1 = -1, q2 = -1;
            for (int q = 0; q < nTop; ++q) {
                if (candS[q] < -1.5f) continue;
                if (q1 < 0 || candS[q] > candS[q1]) { q2 = q1; q1 = q; }
                else if (q2 < 0 || candS[q] > candS[q2]) q2 = q;
            }
            if (q2 >= 0 && candS[q2] >= candS[q1] - 0.15f) {
                float f0[2] = { -2.0f, -2.0f };
                const int qq[2] = { q1, q2 };
                for (int k = 0; k < 2; ++k) {
                    StkTmpl t0;
                    stkBuildTmpl(R.pyr, 0, R.cx, R.cy, (int)R.n0, angs[top[qq[k]].hyp], scls[top[qq[k]].hyp], t0);
                    f0[k] = stkSearch(C, 0, t0, 2 * candI[qq[k]] - 1, 2 * candI[qq[k]] + 2,
                                      2 * candJ[qq[k]] - 1, 2 * candJ[qq[k]] + 2, false).score;
                }
                if (f0[1] > f0[0] + 0.02f) { bestS = candS[q2]; bi = candI[q2]; bj = candJ[q2]; bh = top[q2].hyp; }
            }
        }
        // A second place that looks almost as good (the other eye, the other
        // hand): remember it, the solver then prefers the one that continues
        // the path from a frame where there was no doubt.
        ambLast = false;
        {
            const int apart = stkLevelN(R, lr);
            for (int q = 0; q < nTop; ++q)
                if (bestS < 0.93f && candS[q] >= std::max(0.6f, bestS - 0.25f) &&
                    (std::abs(candI[q] - bi) > apart || std::abs(candJ[q] - bj) > apart)) ambLast = true;
        }

        float ang = angs[bh], scl = scls[bh];
        int i = bi, j = bj;
        const int nr = stkLevelN(R, lr);
        auto evalAS = [&](float a, float sc) {
            StkTmpl te;
            stkBuildTmpl(R.pyr, lr, R.cx, R.cy, nr, a, sc, te);
            return stkSearch(C, lr, te, i - 1, i + 1, j - 1, j + 1, false);
        };
        const bool wantScl = mode >= STK_FOLLOW_SCALE;
        const bool wantRot = mode >= STK_FOLLOW_ROT || nA > 1 || ang != 0.0f;
        if (wantRot) {
            // The patch alone can be round (a gem, an eye) and say nothing about
            // a turn. When rotation is wanted, the angle and size are read from a
            // WIDE template: the same centre, out to the satellite ring, one or
            // two pyramid levels up. If that has nothing in it, or does not match
            // (the surroundings are not part of the same object), the patch is used.
            const float wideR = R.satR + R.satN;
            int lw = lr;
            while (lw < L && wideR / (float)(1 << lw) > 16.0f) ++lw;
            const int nw = std::max(3, (int)(wideR / (float)(1 << lw) + 0.5f));
            const float X = toImg((float)i, C.x0, lr), Y = toImg((float)j, C.y0, lr);
            const int wi = (int)std::floor(toLvl(X, C.x0, lw) + 0.5f);
            const int wj = (int)std::floor(toLvl(Y, C.y0, lw) + 0.5f);
            auto evalW = [&](float a, float sc) {
                StkTmpl te;
                stkBuildTmpl(R.pyr, lw, R.cx, R.cy, nw, a, sc, te);
                if (!te.textured) return StkHit();
                return stkSearch(C, lw, te, wi - 1, wi + 1, wj - 1, wj + 1, false);
            };
            bool useWide = false;
            if (mode >= STK_FOLLOW_ROT) {
                float bestW = -2.0f, bestA = ang;
                for (int k = 0; k < 24; ++k) {
                    const float a = ang + (float)k * (kPI / 12.0f);
                    const float sc = evalW(a, scl).score;
                    if (sc > bestW + 1e-6f) { bestW = sc; bestA = a; }
                }
                if (bestW >= 0.45f) { useWide = true; ang = bestA; }
            }
            auto evalBoth = [&](float a, float sc) { return useWide ? evalW(a, sc) : evalAS(a, sc); };
            // Direct search over angle (and size) together: step to the best
            // neighbour until the middle wins, then a parabola along each axis.
            static const float dA[3] = { 12.0f, 5.0f, 2.0f };
            static const float dS[3] = { 1.12f, 1.05f, 1.02f };
            for (int pass = (useWide ? 1 : 0); pass < 3; ++pass) {
                const float d = dA[pass] * kPI / 180.0f;
                const float lg = std::log(dS[pass]);
                for (int mv = 0; mv < 5; ++mv) {
                    StkHit g[3][3];
                    int ba = 1, bs = 1;
                    g[1][1] = evalBoth(ang, scl);
                    for (int qs = wantScl ? 0 : 1; qs <= (wantScl ? 2 : 1); ++qs)
                        for (int qa = 0; qa < 3; ++qa) {
                            if (qa == 1 && qs == 1) continue;
                            g[qa][qs] = evalBoth(ang + d * (qa - 1), scl * std::exp(lg * (qs - 1)));
                            if (g[qa][qs].score > g[ba][bs].score + 1e-6f) { ba = qa; bs = qs; }
                        }
                    if ((ba != 1 || bs != 1) && mv < 4) {
                        ang += d * (ba - 1);
                        scl = clampf(scl * std::exp(lg * (bs - 1)), 0.4f, 2.5f);
                        if (!useWide) { i = g[ba][bs].i; j = g[ba][bs].j; }
                        continue;
                    }
                    ang += d * stkParabola(g[0][1].score, g[1][1].score, g[2][1].score);
                    if (wantScl)
                        scl = clampf(scl * std::exp(lg * stkParabola(g[1][0].score, g[1][1].score, g[1][2].score)), 0.4f, 2.5f);
                    if (!useWide) { i = g[1][1].i; j = g[1][1].j; }
                    break;
                }
            }
            const StkHit hf = evalAS(ang, scl);
            if (hf.score > -1.5f) { i = hf.i; j = hf.j; }
        }

        // full resolution, sub-pixel
        // ZNCC does not care how strong the detail is, so a faint blob (a cloud,
        // a soft shadow) can correlate well with a crisp patch. The final score
        // is cut when the contrast there is under about half, or over twice,
        // the patch's own.
        auto fine = [&](float a, float sc, int ii, int jj, bool fromLr) {
            StkTmpl t0;
            stkBuildTmpl(R.pyr, 0, R.cx, R.cy, (int)R.n0, a, sc, t0);
            StkHit hh = (fromLr && lr > 0)
                ? stkSearch(C, 0, t0, 2 * ii - 1, 2 * ii + 2, 2 * jj - 1, 2 * jj + 2, true)
                : stkSearch(C, 0, t0, ii - 1, ii + 1, jj - 1, jj + 1, true);
            if (hh.score > 0.0f && hh.score < 0.9995f) {
                float cr = 0.0f;
                stkScore(C, 0, hh.i, hh.j, t0, &cr);
                const float q = cr > 1.0f ? 1.0f / cr : cr;
                hh.score *= smoothstepf(0.3f, 0.6f, q);
            }
            return hh;
        };
        StkHit h0 = fine(ang, scl, i, j, true);
        if (h0.score < -1.5f) return -1.0f;
        float CX = toImg(h0.i + h0.sx, C.x0, 0), CY = toImg(h0.j + h0.sy, C.y0, 0);
        float conf = h0.score;

        // Satellites: a longer lever arm for the angle and the size, and the only
        // evidence of a turn when the patch itself is round.
        if (mode >= STK_FOLLOW_ROT) {
            const int nsr = std::max(2, (int)(R.satN / (float)(1 << lr) + 0.5f));
            // Look for the satellites where (a, sc) says they are, within reachPx.
            // Returns how many were found; fills the fitted angle and size.
            auto satFit = [&](float a, float sc, float reachPx, bool refine, float& fa, float& fs, float& sum) {
                float qx[3] = {0, 0, 0}, qy[3] = {0, 0, 0}, qw[3] = {0, 0, 0};
                int good = 0;
                sum = 0.0f; fa = a; fs = sc;
                const float cs = std::cos(a) * sc, sn = std::sin(a) * sc;
                const int rs = std::max(2, (int)std::ceil(reachPx / (float)(1 << lr)));
                for (int k = 0; k < 3; ++k) {
                    if (!R.satOk[k]) continue;
                    const float rx = R.cx + R.satOx[k], ry = R.cy + R.satOy[k];
                    const float px = CX + cs * R.satOx[k] - sn * R.satOy[k];
                    const float py = CY + sn * R.satOx[k] + cs * R.satOy[k];
                    StkTmpl ts;
                    stkBuildTmpl(R.pyr, lr, rx, ry, nsr, a, sc, ts);
                    if (!ts.textured) continue;
                    const int si = (int)std::floor(toLvl(px, C.x0, lr) + 0.5f);
                    const int sj = (int)std::floor(toLvl(py, C.y0, lr) + 0.5f);
                    StkHit hs = stkSearch(C, lr, ts, si - rs, si + rs, sj - rs, sj + rs, lr == 0 || !refine);
                    if (hs.score < 0.6f) continue;
                    float fx = toImg(hs.i + hs.sx, C.x0, lr), fy = toImg(hs.j + hs.sy, C.y0, lr);
                    if (refine && lr > 0) {
                        stkBuildTmpl(R.pyr, 0, rx, ry, (int)R.satN, a, sc, ts);
                        hs = stkSearch(C, 0, ts, 2 * hs.i - 1, 2 * hs.i + 2, 2 * hs.j - 1, 2 * hs.j + 2, true);
                        if (hs.score < 0.6f) continue;
                        fx = toImg(hs.i + hs.sx, C.x0, 0); fy = toImg(hs.j + hs.sy, C.y0, 0);
                    }
                    qx[k] = fx - CX; qy[k] = fy - CY; qw[k] = hs.score;
                    sum += hs.score;
                    ++good;
                }
                if (good >= 2) {
                    double A = 0, B = 0, N = 0;
                    for (int k = 0; k < 3; ++k) {
                        if (qw[k] <= 0) continue;
                        A += qw[k] * (R.satOx[k] * qx[k] + R.satOy[k] * qy[k]);
                        B += qw[k] * (R.satOx[k] * qy[k] - R.satOy[k] * qx[k]);
                        N += qw[k] * (R.satOx[k] * R.satOx[k] + R.satOy[k] * R.satOy[k]);
                    }
                    if (N > 0 && (A != 0 || B != 0)) {
                        fa = (float)std::atan2(B, A);
                        if (wantScl) fs = clampf((float)(std::sqrt(A * A + B * B) / N), 0.4f, 2.5f);
                    } else good = 0;
                }
                return good;
            };
            const float nearPx = 3.0f + 0.15f * R.n0 * 2.0f;
            float a2 = ang, s2 = scl, sum = 0;
            const int good = satFit(ang, scl, nearPx, true, a2, s2, sum);
            // a refinement only: a fit that disagrees with the wide template is a
            // false match on look-alike detail (fingers, folds), not news
            if (good >= 2 && std::fabs(stkWrapPi(a2 - ang)) < 0.14f && std::fabs(std::log(s2 / scl)) < 0.09f) {
                const StkHit h2 = fine(a2, s2, h0.i, h0.j, false);
                if (h2.score >= conf - 0.02f) {
                    ang = a2; scl = s2; conf = h2.score;
                    CX = toImg(h2.i + h2.sx, C.x0, 0); CY = toImg(h2.j + h2.sy, C.y0, 0);
                }
            }
        }
        oCX = CX; oCY = CY; oAng = ang; oScl = scl;
        return conf;
    };

    float CX = pcx, CY = pcy, ang = a0, scl = s0;
    float conf = solve(&a0, &s0, 1, CX, CY, ang, scl);
    amb = ambLast;
    const float weak = mode >= STK_FOLLOW_ROT ? 0.6f : 0.75f;
    auto retry = [&](const float* angs, const float* scls, int n) {
        float CX2 = pcx, CY2 = pcy, ang2 = a0, scl2 = s0;
        const float conf2 = solve(angs, scls, n, CX2, CY2, ang2, scl2);
        // found by trying many poses over the whole window: only a strong match counts
        if (conf2 > conf + 0.03f && conf2 >= 0.8f) { conf = conf2; CX = CX2; CY = CY2; ang = ang2; scl = scl2; amb = ambLast; }
    };
    // Weak? The spot may have changed size: try it smaller and bigger.
    float sBase = s0;
    if (conf < weak && mode >= STK_FOLLOW_SCALE) {
        const float angs[2] = { a0, a0 }, scls[2] = { s0 * 0.72f, s0 * 1.38f };
        retry(angs, scls, 2);
        if (conf >= 0.5f) sBase = scl;
    }
    // Still weak? It may have turned: try the patch at 30 degree steps.
    if (conf < weak) {
        float angs[11], scls[11];
        for (int k = 0; k < 11; ++k) { angs[k] = a0 + (float)(k + 1) * (kPI / 6.0f); scls[k] = sBase; }
        retry(angs, scls, 11);
    }
    if (conf < 0.0f) { finish(pcx, pcy, a0, s0, 0.0f); return out; }
    finish(CX, CY, stkWrapPi(ang), scl, conf);
    out.amb = amb && !local;
    return out;
}

// hint: a neighbouring frame already solved; searched near it first, and over
// the whole range from the reference only if that fails.
inline StkRaw stkTrack(const StkRef& R, const Img& img, int mode, float range,
                       const StkRaw* hint, float thr) {
    if (hint && hint->have && hint->conf >= thr) {
        const StkRaw r = stkTrackOnce(R, img, mode, range, hint);
        if (r.conf >= std::max(thr, 0.6f)) return r;
    }
    return stkTrackOnce(R, img, mode, range, nullptr);
}

// -------------------------------------------------------------- solver ----
struct StickParams {
    // which frames
    int   heldOn = 1;                 // 1, 2, 3
    // tracking, in follow-picture buffer pixels
    float stickX = 0, stickY = 0;
    float patch = 64, range = 240, snap = 0;
    float confThr = 0.6f;
    int   follow = STK_FOLLOW_POS;
    int   lost = STK_LOST_HOLD;
    bool  pixels = true;              // false = layer transform only
    // feel
    float lag = 0, overshoot = 0, smooth = 0;       // 0..1
    float rotMotion = 0, scaleSpeed = 0;            // amounts
    float refSpeed = 50;                            // px per frame that doubles the size
    float amount = 1;
};

// What the solver needs from its surroundings.
struct StkHost {
    virtual ~StkHost() {}
    // The follow picture at a frame. false = not available.
    virtual bool fetch(int frame, Img& img) = 0;
    virtual void release() = 0;
    // A follow-picture point at a frame, in this layer's buffer pixels.
    virtual void toSelf(int frame, float fx, float fy, float& sx, float& sy) = 0;
};

struct StkPose { float x = 0, y = 0, ang = 0, scl = 1, conf = 0; };

struct StkResult {
    float x = 0, y = 0;          // the spot, this layer's buffer pixels
    float ang = 0, scl = 1;
    float opacity = 1;
    float conf = 0;              // match score of the frame shown
    bool  lost = false;          // below the threshold
    bool  held = false;          // shown from an earlier good frame
    bool  pixels = false;        // pixel tracking ran
    int   tracks = 0;            // pictures searched (cost)
    // for Show Tracker, this layer's buffer pixels
    float boxX = 0, boxY = 0, boxHalf = 0, boxAng = 0;
    float winX = 0, winY = 0, winHalf = 0;
    float refX = 0, refY = 0;
    float rawX = 0, rawY = 0;
    bool  snapped = false;
};

struct StkSolver {
    const StickParams& P;
    StkHost& H;
    StkRef R;
    int refFrame = 0, base = 0;
    bool pixels = false;
    int tracks = 0;
    std::map<int, StkRaw> raw, full;
    float refDirX = 1, refDirY = 0;

    StkSolver(const StickParams& p, StkHost& h) : P(p), H(h) {}

    void begin(int ref, int evalFrame) {
        refFrame = ref; base = evalFrame;
        pixels = false;
        if (P.pixels) {
            Img img;
            if (H.fetch(refFrame, img)) {
                if (img.base && img.w > 0 && img.h > 0) {
                    stkBuildRef(img, P.stickX, P.stickY, P.patch, P.snap, R);
                    pixels = true;
                }
                H.release();
            }
        }
        if (!pixels) { R.sx = R.cx = P.stickX; R.sy = R.cy = P.stickY; R.n0 = P.patch * 0.5f; }
        float ax, ay, bx, by;
        H.toSelf(refFrame, R.sx, R.sy, ax, ay);
        H.toSelf(refFrame, R.sx + 64.0f, R.sy, bx, by);
        refDirX = bx - ax; refDirY = by - ay;
        if (std::fabs(refDirX) + std::fabs(refDirY) < 1e-6f) { refDirX = 64.0f; refDirY = 0.0f; }
    }

    StkRaw still() const {
        StkRaw r; r.x = R.sx; r.y = R.sy; r.cx = R.cx; r.cy = R.cy; r.conf = 1.0f; r.have = true;
        return r;
    }

    // One frame searched over the whole range, on its own.
    const StkRaw& fullAt(int f) {
        std::map<int, StkRaw>::iterator it = full.find(f);
        if (it != full.end()) return it->second;
        StkRaw r = still();
        if (f != refFrame) {
            r.have = false; r.conf = 0.0f;
            Img img;
            if (H.fetch(f, img)) {
                if (img.base && img.w > 0 && img.h > 0) { r = stkTrackOnce(R, img, P.follow, P.range, nullptr); ++tracks; }
                H.release();
            }
        }
        return full[f] = r;
    }

    // The whole-range answer had a look-alike. Walk back to a frame with no
    // doubt and follow the spot forward from there, a short step at a time. If
    // that path arrives, it is the answer; otherwise the whole-range one stands.
    StkRaw settle(int f, const StkRaw& r) {
        const float ok = std::max(P.confThr, 0.6f);
        int g = f - 1;
        for (; g >= f - kStkChain; --g) {
            const StkRaw& a = fullAt(g);
            if (a.have && !a.amb && a.conf >= ok) break;
        }
        if (g < f - kStkChain) return r;
        StkRaw h = fullAt(g);
        for (int q = g + 1; q <= f; ++q) {
            Img img;
            if (!H.fetch(q, img)) return r;
            StkRaw n;
            const bool good = img.base && img.w > 0 && img.h > 0;
            if (good) { n = stkTrackOnce(R, img, P.follow, P.range, &h); ++tracks; }
            H.release();
            if (!good || n.conf < ok) return r;
            h = n;
        }
        return h;
    }

    const StkRaw& rawAt(int f) {
        std::map<int, StkRaw>::iterator it = raw.find(f);
        if (it != raw.end()) return it->second;
        StkRaw r = still();
        if (pixels && f != refFrame) {
            const int nb = f < base ? f + 1 : f - 1;
            std::map<int, StkRaw>::iterator hn = (f == base) ? raw.end() : raw.find(nb);
            const StkRaw* hint = (hn != raw.end() && hn->second.have) ? &hn->second : nullptr;
            Img img;
            if (H.fetch(f, img)) {
                bool doubt = false;
                if (img.base && img.w > 0 && img.h > 0) {
                    r = stkTrack(R, img, P.follow, P.range, hint, P.confThr);
                    ++tracks;
                    doubt = r.amb;
                } else if (hint) r = *hint; else r.conf = 0.0f;
                H.release();
                if (doubt) { full[f] = r; r = settle(f, r); }
            } else if (hint) {
                r = *hint;                 // before the layer starts: stay put
            } else {
                r.conf = 0.0f;
            }
        }
        return raw[f] = r;
    }

    // Lost handling. age = how many frames back the pose comes from, -1 = none.
    StkRaw resolved(int f, int& age) {
        const StkRaw& r = rawAt(f);
        age = 0;
        if (P.lost == STK_LOST_KEEP || r.conf >= P.confThr) return r;
        for (int k = 1; k <= kStkHoldFrames; ++k) {
            const StkRaw& q = rawAt(f - k);
            if (q.conf >= P.confThr) { age = k; return q; }
        }
        age = -1;
        return r;
    }

    StkPose pose(int f, const StkRaw& r) {
        StkPose p;
        H.toSelf(f, r.x, r.y, p.x, p.y);
        float bx, by;
        H.toSelf(f, r.x + 64.0f, r.y, bx, by);
        const float vx = bx - p.x, vy = by - p.y;
        float dAng = 0, dScl = 1;
        const float l0 = std::sqrt(refDirX * refDirX + refDirY * refDirY);
        const float l1 = std::sqrt(vx * vx + vy * vy);
        if (l0 > 1e-6f && l1 > 1e-6f) {
            dAng = std::atan2(vy, vx) - std::atan2(refDirY, refDirX);
            dScl = l1 / l0;
        }
        p.ang = P.follow >= STK_FOLLOW_ROT ? stkWrapPi(r.ang + dAng) : 0.0f;
        p.scl = P.follow >= STK_FOLLOW_SCALE ? r.scl * dScl : 1.0f;
        p.conf = r.conf;
        return p;
    }
};

// Step response of the follow spring at t frames.
inline double stkSpringStep(double t, double w, double z) {
    if (t <= 0) return 0.0;
    if (z >= 0.999) return 1.0 - std::exp(-w * t) * (1.0 + w * t);
    const double wd = w * std::sqrt(1.0 - z * z);
    return 1.0 - std::exp(-z * w * t) * (std::cos(wd * t) + (z * w / wd) * std::sin(wd * t));
}

// Weights over frame offsets [-nBack .. +nFwd] (index 0 = -nBack).
inline void stkWeights(float lag, float overshoot, float smooth,
                       std::vector<double>& W, int& nBack, int& nFwd) {
    lag = saturate(lag); overshoot = saturate(overshoot); smooth = saturate(smooth);
    std::vector<double> hl(1, 1.0);
    if (lag > 0.001f) {
        const double z = 1.0 - 0.65 * overshoot;                    // damping ratio
        const double wMin = std::max(0.25, 3.2 / (z * kStkMaxLag)); // rings out inside the window
        const double wMax = 2.5;
        const double w = 1.0 / (1.0 / wMax + lag * (1.0 / wMin - 1.0 / wMax));
        int N = (int)std::ceil(4.0 / (z * w));
        N = std::max(2, std::min(kStkMaxLag, N));
        hl.assign((size_t)N + 1, 0.0);
        double sum = 0;
        for (int k = 0; k <= N; ++k) {
            hl[(size_t)k] = stkSpringStep(k + 1.0, w, z) - stkSpringStep((double)k, w, z);
            sum += hl[(size_t)k];
        }
        for (int k = 0; k <= N; ++k) hl[(size_t)k] /= sum;
    }
    int m = 0;
    std::vector<double> gs(1, 1.0);
    if (smooth > 0.001f) {
        const double sig = 0.4 + smooth * 1.8;
        m = std::max(1, std::min(4, (int)std::ceil(sig * 1.8)));
        gs.assign((size_t)(2 * m + 1), 0.0);
        double sum = 0;
        for (int k = -m; k <= m; ++k) { gs[(size_t)(k + m)] = std::exp(-0.5 * k * k / (sig * sig)); sum += gs[(size_t)(k + m)]; }
        for (size_t k = 0; k < gs.size(); ++k) gs[k] /= sum;
    }
    const int N = (int)hl.size() - 1;
    nBack = N + m; nFwd = m;
    W.assign((size_t)(nBack + nFwd + 1), 0.0);
    for (int k = 0; k <= N; ++k)             // lag index k = offset -k
        for (int q = -m; q <= m; ++q)
            W[(size_t)(-k + q + nBack)] += hl[(size_t)k] * gs[(size_t)(q + m)];
}

// Solve one frame. `frame` and `refFrame` are whole frame numbers of this layer.
inline void stkSolve(const StickParams& P, StkHost& H, int frame, int refFrame, StkResult& out) {
    const int n = std::max(1, std::min(3, P.heldOn));
    const int fe = (int)std::floor((double)frame / n) * n;
    StkSolver S(P, H);
    S.begin(refFrame, fe);

    std::vector<double> W;
    int nBack = 0, nFwd = 0;
    stkWeights(P.lag, P.overshoot, P.smooth, W, nBack, nFwd);
    const bool wantVel = std::fabs(P.rotMotion) > 1e-4f || std::fabs(P.scaleSpeed) > 1e-4f;
    const int lo = -nBack - (wantVel ? 1 : 0), hi = nFwd + (wantVel ? 1 : 0);

    // the frame shown first, then outward, so each search starts from a neighbour
    int age0 = 0;
    const StkRaw r0 = S.resolved(fe, age0);
    const StkRaw rawNow = S.rawAt(fe);
    std::vector<StkPose> ps((size_t)(hi - lo + 1));
    ps[(size_t)(0 - lo)] = S.pose(fe, r0);
    for (int j = -1; j >= lo; --j) { int a; const StkRaw r = S.resolved(fe + j, a); ps[(size_t)(j - lo)] = S.pose(fe + j, r); }
    for (int j = 1; j <= hi; ++j)  { int a; const StkRaw r = S.resolved(fe + j, a); ps[(size_t)(j - lo)] = S.pose(fe + j, r); }

    const StkPose& p0 = ps[(size_t)(0 - lo)];
    auto filt = [&](int shift, float& x, float& y, float& ang, float& lscl) {
        double sx = 0, sy = 0, sa = 0, sl = 0;
        for (int j = -nBack; j <= nFwd; ++j) {
            const double w = W[(size_t)(j + nBack)];
            const StkPose& p = ps[(size_t)(j + shift - lo)];
            sx += w * p.x; sy += w * p.y;
            sa += w * stkWrapPi(p.ang - p0.ang);
            sl += w * std::log(std::max(1e-4f, p.scl));
        }
        x = (float)sx; y = (float)sy; ang = p0.ang + (float)sa; lscl = (float)sl;
    };
    float x, y, ang, lscl;
    filt(0, x, y, ang, lscl);
    float scl = std::exp(lscl);
    if (nBack == 0 && nFwd == 0) { x = p0.x; y = p0.y; ang = p0.ang; scl = p0.scl; }   // exact

    if (wantVel) {
        float xa, ya, aa, la, xb, yb, ab, lb;
        filt(-1, xa, ya, aa, la);
        filt(+1, xb, yb, ab, lb);
        const float vx = 0.5f * (xb - xa), vy = 0.5f * (yb - ya);
        const float sp = std::sqrt(vx * vx + vy * vy);
        const float rs = std::max(1e-3f, P.refSpeed);
        const float wv = smoothstepf(0.004f * rs, 0.03f * rs, sp);
        if (sp > 1e-5f) ang += P.rotMotion * wv * std::atan2(vy, vx);
        scl *= clampf(1.0f + P.scaleSpeed * sp / rs, 0.2f, 5.0f);
    }

    // Stick Amount: 0 = the spot as it was at the reference time
    if (P.amount < 0.9999f) {
        float rx, ry;
        H.toSelf(refFrame, S.R.sx, S.R.sy, rx, ry);
        x = lerpf(rx, x, P.amount); y = lerpf(ry, y, P.amount);
        ang *= P.amount; scl = std::exp(std::log(std::max(1e-4f, scl)) * P.amount);
    }

    out.x = x; out.y = y; out.ang = ang; out.scl = scl;
    out.conf = rawNow.conf;
    out.lost = rawNow.conf < P.confThr;
    out.held = out.lost && age0 > 0;
    out.pixels = S.pixels;
    out.opacity = 1.0f;
    if (P.lost == STK_LOST_HOLD) {
        if (age0 < 0) out.opacity = 0.0f;
        else out.opacity = clampf((float)(kStkHoldFrames + 1 - age0) / 4.0f, 0.0f, 1.0f);
    } else if (P.lost == STK_LOST_FADE) {
        if (age0 < 0) out.opacity = 0.0f;
        else out.opacity = clampf(1.0f - (float)age0 / (float)kStkFadeFrames, 0.0f, 1.0f);
    }

    // Show Tracker geometry
    H.toSelf(fe, rawNow.cx, rawNow.cy, out.boxX, out.boxY);
    float ex, ey;
    H.toSelf(fe, rawNow.cx + 64.0f, rawNow.cy, ex, ey);
    const float mapScale = std::sqrt((ex - out.boxX) * (ex - out.boxX) + (ey - out.boxY) * (ey - out.boxY)) / 64.0f;
    out.boxAng = std::atan2(ey - out.boxY, ex - out.boxX) + rawNow.ang;
    out.boxHalf = S.R.n0 * mapScale * rawNow.scl;
    H.toSelf(fe, S.R.cx, S.R.cy, out.winX, out.winY);
    out.winHalf = (P.range + S.R.n0) * mapScale;
    H.toSelf(fe, S.R.sx, S.R.sy, out.refX, out.refY);
    H.toSelf(fe, rawNow.x, rawNow.y, out.rawX, out.rawY);
    out.snapped = S.R.snapped;
    out.tracks = S.tracks;
}

// ------------------------------------------------------------- drawing ----
// Straight-alpha "over" of one colour sample (0..1) onto an output pixel.
inline void stkOver(PF_Pixel* d, float r, float g, float b, float a) {
    if (a <= 0.0005f) return;
    if (a > 1.0f) a = 1.0f;
    const float da = d->alpha * (1.0f / 255.0f);
    const float oa = a + da * (1.0f - a);
    if (oa <= 0.0f) return;
    const float k = da * (1.0f - a);
    d->red   = to8((r * a + d->red   * (1.0f / 255.0f) * k) / oa);
    d->green = to8((g * a + d->green * (1.0f / 255.0f) * k) / oa);
    d->blue  = to8((b * a + d->blue  * (1.0f / 255.0f) * k) / oa);
    d->alpha = to8(oa);
}

inline float stkSegDist(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
    const float l2 = vx * vx + vy * vy;
    const float t = l2 > 0 ? clampf((wx * vx + wy * vy) / l2, 0.0f, 1.0f) : 0.0f;
    const float dx = wx - vx * t, dy = wy - vy * t;
    return std::sqrt(dx * dx + dy * dy);
}

// A line with a dark edge so it reads over any picture. Output-buffer pixels.
inline void stkLine(const Img& dst, float ax, float ay, float bx, float by, float width,
                    float r, float g, float b, float a) {
    const float pad = width + 2.5f;
    const int x0 = std::max(0, (int)std::floor(std::min(ax, bx) - pad));
    const int x1 = std::min(dst.w - 1, (int)std::ceil(std::max(ax, bx) + pad));
    const int y0 = std::max(0, (int)std::floor(std::min(ay, by) - pad));
    const int y1 = std::min(dst.h - 1, (int)std::ceil(std::max(ay, by) + pad));
    const float hw = width * 0.5f;
    for (int y = y0; y <= y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = x0; x <= x1; ++x) {
            const float d = stkSegDist((float)x, (float)y, ax, ay, bx, by);
            const float core = saturate(hw + 0.5f - d);
            const float edge = saturate(hw + 1.6f - d);
            if (edge <= 0.0f) continue;
            stkOver(dp + x, 0.0f, 0.0f, 0.0f, (edge - core) * 0.6f * a);
            stkOver(dp + x, r, g, b, core * a);
        }
    }
}

inline void stkCircle(const Img& dst, float cx, float cy, float rad, float width,
                      float r, float g, float b, float a) {
    const float pad = rad + width + 2.5f;
    const int x0 = std::max(0, (int)std::floor(cx - pad)), x1 = std::min(dst.w - 1, (int)std::ceil(cx + pad));
    const int y0 = std::max(0, (int)std::floor(cy - pad)), y1 = std::min(dst.h - 1, (int)std::ceil(cy + pad));
    const float hw = width * 0.5f;
    for (int y = y0; y <= y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = x0; x <= x1; ++x) {
            const float d = std::fabs(std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy)) - rad);
            const float core = saturate(hw + 0.5f - d);
            const float edge = saturate(hw + 1.6f - d);
            if (edge <= 0.0f) continue;
            stkOver(dp + x, 0.0f, 0.0f, 0.0f, (edge - core) * 0.6f * a);
            stkOver(dp + x, r, g, b, core * a);
        }
    }
}

inline void stkFillRect(const Img& dst, float xa, float ya, float xb, float yb,
                        float r, float g, float b, float a) {
    const int x0 = std::max(0, (int)std::floor(xa + 0.5f)), x1 = std::min(dst.w, (int)std::floor(xb + 0.5f));
    const int y0 = std::max(0, (int)std::floor(ya + 0.5f)), y1 = std::min(dst.h, (int)std::floor(yb + 0.5f));
    for (int y = y0; y < y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = x0; x < x1; ++x) stkOver(dp + x, r, g, b, a);
    }
}

// 3x5 digits, cell = `s` pixels.
inline void stkNumber(const Img& dst, float x, float y, int value, float s,
                      float r, float g, float b) {
    static const char* F[10] = { "111101101101111", "010110010010111", "111001111100111", "111001111001111",
                                 "101101111001001", "111100111001111", "111100111101111", "111001001001001",
                                 "111101111101111", "111101111001111" };
    value = std::max(0, std::min(999, value));
    int digs[3], nd = 0;
    do { digs[nd++] = value % 10; value /= 10; } while (value && nd < 3);
    stkFillRect(dst, x - s, y - s, x + nd * 4 * s, y + 6 * s, 0.0f, 0.0f, 0.0f, 0.6f);
    for (int k = nd - 1; k >= 0; --k) {
        const char* gph = F[digs[k]];
        for (int rr = 0; rr < 5; ++rr)
            for (int q = 0; q < 3; ++q)
                if (gph[rr * 3 + q] == '1')
                    stkFillRect(dst, x + q * s, y + rr * s, x + (q + 1) * s, y + (rr + 1) * s, r, g, b, 1.0f);
        x += 4 * s;
    }
}

struct StkMarker {
    int   type = STK_MARK_NONE;
    float size = 40;                    // radius, buffer pixels
    float r = 1, g = 0.8f, b = 0.3f;
    float opacity = 1;
    float time = 0;                     // seconds, for the pulse
    float ang = 0;
};

// Built-in marker centred on (cx, cy), output-buffer pixels.
inline void stkDrawMarker(const Img& dst, float cx, float cy, const StkMarker& M) {
    if (M.type <= STK_MARK_NONE || M.opacity <= 0.001f || M.size < 0.5f) return;
    const float R = M.size;
    if (M.type == STK_MARK_CROSS) {
        const float lw = std::max(1.5f, R * 0.07f);
        const float c = std::cos(M.ang), s = std::sin(M.ang);
        stkCircle(dst, cx, cy, R * 0.62f, lw, M.r, M.g, M.b, M.opacity);
        for (int k = 0; k < 4; ++k) {
            const float ux = k == 0 ? 1.0f : k == 1 ? 0.0f : k == 2 ? -1.0f : 0.0f;
            const float uy = k == 0 ? 0.0f : k == 1 ? 1.0f : k == 2 ? 0.0f : -1.0f;
            const float dx = c * ux - s * uy, dy = s * ux + c * uy;
            stkLine(dst, cx + dx * R * 0.3f, cy + dy * R * 0.3f, cx + dx * R * 1.1f, cy + dy * R * 1.1f,
                    lw, M.r, M.g, M.b, M.opacity);
        }
        stkCircle(dst, cx, cy, lw * 0.5f, lw, 1.0f, 1.0f, 1.0f, M.opacity);
        return;
    }
    const float reach = M.type == STK_MARK_RING ? R * 2.3f : R * 1.5f;
    const int x0 = std::max(0, (int)std::floor(cx - reach)), x1 = std::min(dst.w - 1, (int)std::ceil(cx + reach));
    const int y0 = std::max(0, (int)std::floor(cy - reach)), y1 = std::min(dst.h - 1, (int)std::ceil(cy + reach));
    if (M.type == STK_MARK_RING) {
        // a bright ring, a soft halo, and a fainter ripple that swells and fades
        const float pulse = 1.0f + 0.05f * std::sin(M.time * 2.0f * kPI * 1.1f);
        const float rr = R * pulse;
        const float th = 0.055f * R + 0.8f, gl = 0.38f * R + 1.0f;
        const float ph = fractf(M.time * 0.9f);
        const float rip = R * (1.05f + 1.0f * ph), ripA = (1.0f - ph) * (1.0f - ph) * 0.55f;
        const float rth = 0.04f * R + 0.8f;
        for (int y = y0; y <= y1; ++y) {
            PF_Pixel* dp = dst.row(y);
            for (int x = x0; x <= x1; ++x) {
                const float d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
                if (d > reach) continue;
                const float e = (d - rr) / th, e2 = (d - rr) / gl, e3 = (d - rip) / rth;
                const float ring = std::exp(-e * e);
                const float halo = std::exp(-e2 * e2) * 0.42f + (d < rr ? 0.07f : 0.0f);
                const float rp = std::exp(-e3 * e3) * ripA;
                const float edge = 1.0f - smoothstepf(reach * 0.85f, reach, d);
                const float a = saturate(ring + halo + rp) * edge * M.opacity;
                const float wht = saturate(ring * ring * 0.9f);
                stkOver(dp + x, lerpf(M.r, 1.0f, wht), lerpf(M.g, 1.0f, wht), lerpf(M.b, 1.0f, wht), a);
            }
        }
        return;
    }
    // Spark: a four-point star with a hot core and two short diagonal rays
    {
        const float tw = 1.0f + 0.14f * std::sin(M.time * 2.0f * kPI * 2.3f);
        const float a0 = M.ang + 0.25f * std::sin(M.time * 2.0f * kPI * 0.35f);
        const float c = std::cos(a0), s = std::sin(a0);
        const float len = R * 1.35f * tw, th = 0.05f * R + 0.7f, core = 0.2f * R + 1.0f;
        for (int y = y0; y <= y1; ++y) {
            PF_Pixel* dp = dst.row(y);
            for (int x = x0; x <= x1; ++x) {
                const float px = x - cx, py = y - cy;
                const float u = c * px + s * py, v = -s * px + c * py;
                const float d2 = u * u + v * v;
                if (d2 > reach * reach) continue;
                auto ray = [&](float along, float across, float l, float w) {
                    const float f = saturate(1.0f - std::fabs(along) / l);
                    const float q = across / (w * (0.25f + 0.75f * f));
                    return f * f * std::exp(-q * q);
                };
                const float ud = (u + v) * 0.70710678f, vd = (v - u) * 0.70710678f;
                const float star = ray(u, v, len, th) + ray(v, u, len, th)
                                 + 0.55f * (ray(ud, vd, len * 0.45f, th) + ray(vd, ud, len * 0.45f, th));
                const float glow = std::exp(-d2 / (core * core)) + 0.3f * std::exp(-d2 / (0.3f * R * R));
                const float a = saturate(star + glow) * M.opacity;
                const float wht = saturate((star + glow) * 0.75f - 0.2f);
                stkOver(dp + x, lerpf(M.r, 1.0f, wht), lerpf(M.g, 1.0f, wht), lerpf(M.b, 1.0f, wht), a);
            }
        }
    }
}

// ------------------------------------------------------------- render ----
struct StkFrame {
    bool  movePicture = true;      // false: the input stays where it is
    float ax = 0, ay = 0;          // anchor on this layer, buffer pixels
    float tx = 0, ty = 0;          // where the anchor goes (spot + offset)
    float ang = 0, scl = 1;        // picture rotation, size
    float opacity = 1;
    StkMarker marker;
    float markScale = 1;
    bool  showTracker = false;
    float ds = 1;
    StkResult res;
    float confThr = 0.6f;
};

// Premultiplied bilinear; outside the picture is transparent. Returns alpha 0..255.
inline void stkSamplePremult(const Img& img, float x, float y, float o[4]) {
    o[0] = o[1] = o[2] = o[3] = 0.0f;
    if (x <= -1.0f || y <= -1.0f || x >= (float)img.w || y >= (float)img.h) return;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - x0, fy = y - y0;
    const float wts[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
    for (int k = 0; k < 4; ++k) {
        const int xx = x0 + (k & 1), yy = y0 + (k >> 1);
        if (xx < 0 || yy < 0 || xx >= img.w || yy >= img.h || wts[k] <= 0.0f) continue;
        const PF_Pixel* p = img.px(xx, yy);
        const float wa = wts[k] * p->alpha;
        o[0] += wa; o[1] += wa * p->red; o[2] += wa * p->green; o[3] += wa * p->blue;
    }
}

// Writes every output pixel. (ox, oy) = where the layer's corner sits in dst.
inline void stkRender(const Img& src, const Img& dst, int ox, int oy, const StkFrame& F) {
    if (!dst.base || dst.w <= 0 || dst.h <= 0) return;
    const bool haveSrc = src.base && src.w > 0 && src.h > 0;
    const float S = std::max(1e-3f, F.scl);
    const float op = saturate(F.opacity);
    const float dxT = F.tx - F.ax, dyT = F.ty - F.ay;
    const float rx = std::floor(dxT + 0.5f), ry = std::floor(dyT + 0.5f);
    const bool whole = std::fabs(F.ang) < 1e-6f && std::fabs(S - 1.0f) < 1e-6f &&
                       std::fabs(dxT - rx) < 0.002f && std::fabs(dyT - ry) < 0.002f;
    const bool copy = !F.movePicture || (whole && op >= 0.9999f);
    const int cx = F.movePicture ? (int)rx : 0, cy = F.movePicture ? (int)ry : 0;
    const float c = std::cos(F.ang) / S, s = std::sin(F.ang) / S;

#pragma omp parallel for schedule(static)
    for (int Y = 0; Y < dst.h; ++Y) {
        PF_Pixel* dp = dst.row(Y);
        if (!haveSrc || (F.movePicture && op <= 0.0f)) {
            std::memset(dp, 0, sizeof(PF_Pixel) * (size_t)dst.w);
            continue;
        }
        if (copy) {
            const int sy = Y - oy - cy;
            if (sy < 0 || sy >= src.h) { std::memset(dp, 0, sizeof(PF_Pixel) * (size_t)dst.w); continue; }
            const PF_Pixel* sp = src.row(sy);
            for (int X = 0; X < dst.w; ++X) {
                const int sx = X - ox - cx;
                if (sx < 0 || sx >= src.w) { dp[X].alpha = dp[X].red = dp[X].green = dp[X].blue = 0; }
                else dp[X] = sp[sx];
            }
            continue;
        }
        const float v = (float)(Y - oy) - F.ty;
        for (int X = 0; X < dst.w; ++X) {
            const float u = (float)(X - ox) - F.tx;
            const float sx = F.ax + c * u + s * v, sy = F.ay - s * u + c * v;
            float o[4];
            stkSamplePremult(src, sx, sy, o);
            if (o[0] < 0.5f) { dp[X].alpha = dp[X].red = dp[X].green = dp[X].blue = 0; continue; }
            const float ia = 1.0f / o[0];
            dp[X].alpha = to8x(o[0] * op);
            dp[X].red = to8x(o[1] * ia); dp[X].green = to8x(o[2] * ia); dp[X].blue = to8x(o[3] * ia);
        }
    }

    const float X0 = (float)ox, Y0 = (float)oy;
    if (F.marker.type > STK_MARK_NONE && op > 0.0f) {
        StkMarker M = F.marker;
        M.size *= F.markScale;
        M.opacity *= op;
        stkDrawMarker(dst, F.tx + X0, F.ty + Y0, M);
    }

    if (F.showTracker) {
        const StkResult& r = F.res;
        const float u = std::max(1.0f, 1.6f * F.ds);
        float cr = 0.25f, cg = 1.0f, cb = 0.45f;                       // locked: green
        if (r.lost && r.held) { cr = 1.0f; cg = 0.75f; cb = 0.15f; }   // held: amber
        else if (r.lost)      { cr = 1.0f; cg = 0.25f; cb = 0.2f; }    // lost: red
        if (r.pixels) {
            // search window (clipped so its edge always shows)
            const float wx0 = clampf(r.winX - r.winHalf + X0, 1.0f, dst.w - 2.0f), wx1 = clampf(r.winX + r.winHalf + X0, 1.0f, dst.w - 2.0f);
            const float wy0 = clampf(r.winY - r.winHalf + Y0, 1.0f, dst.h - 2.0f), wy1 = clampf(r.winY + r.winHalf + Y0, 1.0f, dst.h - 2.0f);
            stkLine(dst, wx0, wy0, wx1, wy0, u, 0.6f, 0.8f, 1.0f, 0.7f);
            stkLine(dst, wx1, wy0, wx1, wy1, u, 0.6f, 0.8f, 1.0f, 0.7f);
            stkLine(dst, wx1, wy1, wx0, wy1, u, 0.6f, 0.8f, 1.0f, 0.7f);
            stkLine(dst, wx0, wy1, wx0, wy0, u, 0.6f, 0.8f, 1.0f, 0.7f);
            // where the spot was at the reference time, and the path to now
            stkLine(dst, r.refX + X0, r.refY + Y0, r.rawX + X0, r.rawY + Y0, u * 0.8f, 1.0f, 1.0f, 1.0f, 0.55f);
            stkCircle(dst, r.refX + X0, r.refY + Y0, 3.0f * u, u, 1.0f, 1.0f, 1.0f, 0.9f);
            // the patch
            const float c2 = std::cos(r.boxAng) * r.boxHalf, s2 = std::sin(r.boxAng) * r.boxHalf;
            const float bx = r.boxX + X0, by = r.boxY + Y0;
            const float qx[4] = { bx - c2 + s2, bx + c2 + s2, bx + c2 - s2, bx - c2 - s2 };
            const float qy[4] = { by - s2 - c2, by + s2 - c2, by + s2 + c2, by - s2 + c2 };
            for (int k = 0; k < 4; ++k)
                stkLine(dst, qx[k], qy[k], qx[(k + 1) & 3], qy[(k + 1) & 3], u * 1.4f, cr, cg, cb, 1.0f);
            // confidence bar and number under the patch
            const float bw = std::max(24.0f * u, r.boxHalf * 2.0f), bh = 4.0f * u;
            const float bx0 = bx - bw * 0.5f, by0 = by + r.boxHalf + 5.0f * u;
            stkFillRect(dst, bx0 - u, by0 - u, bx0 + bw + u, by0 + bh + u, 0.0f, 0.0f, 0.0f, 0.65f);
            stkFillRect(dst, bx0, by0, bx0 + bw * saturate(r.conf), by0 + bh, cr, cg, cb, 1.0f);
            const float tx = bx0 + bw * saturate(F.confThr);
            stkFillRect(dst, tx - u * 0.5f, by0 - u, tx + u * 0.5f, by0 + bh + u, 1.0f, 1.0f, 1.0f, 1.0f);
            stkNumber(dst, bx0, by0 + bh + 3.0f * u, (int)(saturate(r.conf) * 100.0f + 0.5f),
                      std::max(1.0f, std::floor(1.5f * u + 0.5f)), cr, cg, cb);
        }
        // the spot itself
        const float px = r.rawX + X0, py = r.rawY + Y0;
        stkCircle(dst, px, py, 5.0f * u, u * 1.4f, cr, cg, cb, 1.0f);
        stkLine(dst, px - 9.0f * u, py, px + 9.0f * u, py, u, cr, cg, cb, 1.0f);
        stkLine(dst, px, py - 9.0f * u, px, py + 9.0f * u, u, cr, cg, cb, 1.0f);
        // where the picture's anchor ends up (after feel and offset)
        stkCircle(dst, F.tx + X0, F.ty + Y0, 2.0f * u, u * 2.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    }
}

} // namespace ztstick
