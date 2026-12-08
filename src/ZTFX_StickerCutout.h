/*
 * ZTFX_StickerCutout.h - everything ZT Sticker Cutout draws.
 *
 * A die-cut vinyl sticker is four physical things stacked up, and this file
 * builds them in that order:
 *
 *   1. a CUT PATH. Printers offset the artwork outline by about an eighth of an
 *      inch and round it, so the blade never has to turn a sharp corner. Here
 *      that is a signed Euclidean distance field of the subject mask (exact,
 *      Felzenszwalb-Huttenlocher lower-envelope transform), so "border width"
 *      is one threshold on distance and every outer corner comes out round
 *      for free. A box-blur "grow" cannot do this: it gives uneven width and
 *      flat spots on diagonals.
 *   2. the PRINT: artwork on white stock - mild posterise, a halftone screen or
 *      paper tooth, ink pooling darker toward the edge of the printed area.
 *   3. the LAMINATE: a clear film whose reflection is a band that slides across
 *      as the light, the sticker or the camera moves. It is computed from a
 *      real reflection vector per point, so it answers the comp camera.
 *   4. the DIE CUT: the blade rolls the edge down (an embossed lip), and a
 *      corner that has been picked at curls over a cylinder and shows the
 *      backing. The curl is a genuine cylinder fold, not a gradient wedge.
 *
 * The sticker then sits on a plane in comp 3D, a hair above the surface it is
 * stuck to. Its shadow is drawn on that surface, so sticker and shadow part
 * company under a moving camera exactly as far as the Lift says they should.
 *
 * WHERE THE SUBJECT COMES FROM. With a layer that has transparency the alpha is
 * the subject. Otherwise it is found from the picture (stkDetect below): the
 * colours along the frame border are clustered into a background model, each
 * pixel is scored by how far its colour is from every background cluster, and
 * the score is thresholded (Otsu), reduced to its large connected pieces and
 * hole-filled. This is a colour-contrast saliency, not a segmentation network.
 * It works when the subject differs in colour from what touches the frame
 * edges; it fails on a subject that matches the background, and on a busy
 * background it takes whatever stands out most. When it finds nothing usable it
 * stickers the whole frame instead of drawing garbage.
 *
 * Everything is closed form in time and has no state.
 */

#ifndef ZTFX_STICKERCUTOUT_H
#define ZTFX_STICKERCUTOUT_H

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"

namespace ztfx {

enum { STK_SRC_AUTO = 1, STK_SRC_ALPHA, STK_SRC_DETECT, STK_SRC_FRAME };
enum { STK_PRINT_CLEAN = 1, STK_PRINT_HALFTONE, STK_PRINT_GRAIN };
enum { STK_FIN_GLOSS = 1, STK_FIN_MATTE, STK_FIN_HOLO, STK_FIN_CHROME };
enum { STK_FOIL_SMOOTH = 1, STK_FOIL_SHARDS, STK_FOIL_SPARKLE };
enum { STK_PLAY_HELD = 1, STK_PLAY_AUTO, STK_PLAY_LOOP, STK_PLAY_PROGRESS };
enum { STK_STYLE_SLAP = 1, STK_STYLE_PEEL };
enum { STK_CMP_OVER = 1, STK_CMP_SURFACE, STK_CMP_ONLY, STK_CMP_MASK };
enum { STK_PRESET_COUNT = 9 };

struct StkCol {
    float r, g, b;
    StkCol() : r(1), g(1), b(1) {}
    StkCol(float R, float G, float B) : r(R), g(G), b(B) {}
};
inline bool stkSame(const StkCol& a, const StkCol& b) {
    return std::fabs(a.r - b.r) + std::fabs(a.g - b.g) + std::fabs(a.b - b.b) < 0.004f;
}

/*
 * Values are in the units the user sees (percent, degrees, full-resolution
 * pixels). The member initialisers ARE the UI defaults: the plugin's
 * ParamsSetup reads them from a default-constructed struct, so the two cannot
 * drift apart. Call stkApplyPreset, then stkScalePixels, then render.
 */
struct StickerParams {
    int   preset = 1;

    // Cut-Out
    int   source = STK_SRC_AUTO;
    float threshold = 50, centreBias = 50, steady = 4;
    float subjX = 0.5f, subjY = 0.5f;    // Subject Centre, 0..1 across the layer
    float smooth = 9, grow = 2, bridge = 10;
    float cornerR = 36, inset = 8;

    // Border
    float  borderW = 14;
    StkCol borderCol = StkCol(1, 1, 1);
    float  outlineW = 0;
    StkCol outlineCol = StkCol(1.0f, 0.25f, 0.5f);
    float  outlineGlow = 0, keyline = 0, lip = 55;

    // Print
    int   printStyle = STK_PRINT_GRAIN;
    float posterise = 20, dotSize = 5, screenAngle = 45, texture = 40;
    float inkEdge = 35, inkEdgeW = 10, saturation = 110, inkFade = 0, stock = 0;

    // Laminate
    int   finish = STK_FIN_GLOSS;
    float sheen = 45, sheenWidth = 30, sheenAngle = 25;
    float sweepSpeed = 0.25f, sheenOffset = 0, camResponse = 100;
    float foil = 70, rainbow = 100;
    int   foilPattern = STK_FOIL_SMOOTH;

    // Peel
    float  peel = 14, peelAngle = 135, curlR = 22;
    StkCol backCol = StkCol(0.96f, 0.96f, 0.94f);
    float  peelShadow = 55;

    // Shadow & Light
    float  lightAngle = -45, lift = 6;
    float  dropShadow = 45, shadowDist = 16, shadowSoft = 14, contact = 55;
    StkCol shadowCol = StkCol(0.04f, 0.04f, 0.08f);

    // Hand-Placed
    float wobShift = 1.5f, wobRot = 0.8f, wobFps = 12, warp = 30, warpSize = 260;

    // Wear
    float scuffs = 12, dust = 10, edgeWear = 8;

    // Placement
    float posOffX = 0, posOffY = 0;      // buffer pixels from the layer centre
    float scale = 100, rotation = 0, tilt = 0, swing = 0, depth = 0;
    int   growBounds = 1;

    // Stick-On
    int   playMode = STK_PLAY_HELD;
    float progress = 100;
    int   style = STK_STYLE_SLAP;
    float duration = 0.5f, loopLen = 3.0f;

    // Sticker Sheet
    int    sheetOn = 0;
    float  copySize = 28, spacing = 125, copyRot = 8, sheetDepth = 900;
    float  sheetFade = 35;
    StkCol sheetCol = StkCol(0.91f, 0.89f, 0.86f);
    float  sheetPaper = 85, farSoft = 1.0f, drift = 12, nearDust = 12;

    // Backdrop
    StkCol surfaceCol = StkCol(0.23f, 0.25f, 0.31f);
    float  bdDim = 25, bdBlur = 3, bdDesat = 20;
    int    liftOut = 1;

    // 3D Space
    CamAE cam;

    int   composite = STK_CMP_OVER;
    float opacity = 100;
    int   seed = 7;

    float time = 0;      // seconds
    float ds = 1;        // downsample factor, set by stkScalePixels
};

/*
 * Presets are starting points, not lock-outs. A preset names target values for
 * a handful of look controls; whatever the user has moved away from its default
 * is applied ON TOP (sliders add their offset, colours and popups win outright
 * once changed). So every control stays live in every preset.
 */
inline void stkApplyPreset(StickerParams& P) {
    static const StickerParams D;
    if (P.preset <= 1 || P.preset > STK_PRESET_COUNT) return;
    StickerParams T;
    switch (P.preset) {
    case 2:  // Holographic Foil
        T.finish = STK_FIN_HOLO; T.foil = 80; T.foilPattern = STK_FOIL_SHARDS;
        T.borderCol = StkCol(0.93f, 0.95f, 1.0f); T.sheen = 60; T.sheenWidth = 22;
        T.printStyle = STK_PRINT_CLEAN; T.posterise = 12; T.saturation = 118;
        T.sweepSpeed = 0.35f; break;
    case 3:  // Kraft Paper
        T.borderCol = StkCol(0.74f, 0.58f, 0.40f); T.stock = 85;
        T.finish = STK_FIN_MATTE; T.sheen = 14; T.printStyle = STK_PRINT_GRAIN;
        T.texture = 90; T.saturation = 78; T.inkFade = 18; T.posterise = 38;
        T.inkEdge = 60; T.lip = 35; T.backCol = StkCol(0.82f, 0.69f, 0.52f);
        T.edgeWear = 22; break;
    case 4:  // Neon Outline
        T.borderW = 5; T.borderCol = StkCol(0.04f, 0.04f, 0.08f);
        T.outlineW = 6; T.outlineCol = StkCol(0.10f, 1.0f, 0.85f);
        T.outlineGlow = 90; T.saturation = 130; T.bdDim = 62; T.bdDesat = 45;
        T.dropShadow = 20; T.sheen = 30; T.lip = 20; T.printStyle = STK_PRINT_CLEAN;
        T.peel = 0; break;
    case 5:  // Vintage Worn
        T.borderCol = StkCol(0.95f, 0.91f, 0.80f); T.inkFade = 55;
        T.saturation = 74; T.printStyle = STK_PRINT_HALFTONE; T.texture = 55;
        T.dotSize = 4; T.posterise = 42; T.scuffs = 60; T.dust = 50;
        T.edgeWear = 60; T.finish = STK_FIN_MATTE; T.sheen = 16; T.peel = 9;
        T.wobRot = 1.6f; T.backCol = StkCol(0.90f, 0.86f, 0.74f); break;
    case 6:  // Chrome
        T.finish = STK_FIN_CHROME; T.foil = 88; T.borderCol = StkCol(0.84f, 0.87f, 0.92f);
        T.outlineW = 3; T.outlineCol = StkCol(0.08f, 0.09f, 0.13f);
        T.sheen = 70; T.sheenWidth = 16; T.posterise = 45; T.lip = 85;
        T.printStyle = STK_PRINT_CLEAN; T.sweepSpeed = 0.4f; break;
    case 7:  // Peeling Label
        T.peel = 40; T.curlR = 38; T.peelShadow = 78; T.borderW = 18;
        T.lift = 9; T.dropShadow = 55; T.shadowDist = 22; T.rotation = -3;
        T.sheen = 38; break;
    case 8:  // Matte Black Vinyl
        T.borderCol = StkCol(0.07f, 0.07f, 0.08f); T.finish = STK_FIN_MATTE;
        T.sheen = 26; T.sheenWidth = 46; T.outlineW = 2;
        T.outlineCol = StkCol(0.92f, 0.92f, 0.90f); T.saturation = 96;
        T.contact = 72; T.printStyle = STK_PRINT_CLEAN; T.lip = 70; break;
    case 9:  // Comic Halftone
        T.printStyle = STK_PRINT_HALFTONE; T.texture = 92; T.dotSize = 7;
        T.posterise = 72; T.keyline = 3; T.borderW = 16; T.outlineW = 4;
        T.outlineCol = StkCol(0.07f, 0.07f, 0.10f); T.saturation = 128;
        T.sheen = 34; T.inkEdge = 20; break;
    default: break;
    }
#define STK_F(f) P.f = T.f + (P.f - D.f)
#define STK_C(f) if (stkSame(P.f, D.f)) P.f = T.f
#define STK_I(f) if (P.f == D.f) P.f = T.f
    STK_F(borderW); STK_C(borderCol); STK_F(outlineW); STK_C(outlineCol);
    STK_F(outlineGlow); STK_F(keyline); STK_F(lip);
    STK_I(printStyle); STK_F(posterise); STK_F(dotSize); STK_F(texture);
    STK_F(inkEdge); STK_F(saturation); STK_F(inkFade); STK_F(stock);
    STK_I(finish); STK_F(sheen); STK_F(sheenWidth); STK_F(sweepSpeed);
    STK_F(foil); STK_I(foilPattern);
    STK_F(peel); STK_F(curlR); STK_C(backCol); STK_F(peelShadow);
    STK_F(lift); STK_F(dropShadow); STK_F(shadowDist); STK_F(contact);
    STK_F(wobRot); STK_F(scuffs); STK_F(dust); STK_F(edgeWear);
    STK_F(rotation); STK_F(bdDim); STK_F(bdDesat);
#undef STK_F
#undef STK_C
#undef STK_I
    auto pos = [](float& v, float hi) { v = clampf(v, 0.0f, hi); };
    pos(P.borderW, 400); pos(P.outlineW, 200); pos(P.outlineGlow, 200); pos(P.keyline, 40);
    pos(P.lip, 100); pos(P.posterise, 100); pos(P.texture, 100); pos(P.inkEdge, 100);
    pos(P.saturation, 200); pos(P.inkFade, 100); pos(P.stock, 100); pos(P.sheen, 100);
    pos(P.foil, 100); pos(P.peel, 100); pos(P.peelShadow, 100); pos(P.lift, 200);
    pos(P.dropShadow, 100); pos(P.shadowDist, 400); pos(P.contact, 100);
    pos(P.scuffs, 100); pos(P.dust, 100); pos(P.edgeWear, 100); pos(P.bdDim, 100);
    pos(P.bdDesat, 100); pos(P.wobRot, 30);
    P.dotSize = clampf(P.dotSize, 2.0f, 60.0f);
    P.sheenWidth = clampf(P.sheenWidth, 3.0f, 100.0f);
    P.curlR = clampf(P.curlR, 2.0f, 400.0f);
}

// Pixel-valued controls are typed at full resolution; scale them to the buffer.
inline void stkScalePixels(StickerParams& P, float ds) {
    P.ds = ds;
    P.smooth *= ds; P.grow *= ds; P.bridge *= ds; P.cornerR *= ds;
    P.borderW *= ds; P.outlineW *= ds; P.keyline *= ds;
    P.dotSize *= ds; P.inkEdgeW *= ds; P.curlR *= ds;
    P.lift *= ds; P.shadowDist *= ds; P.shadowSoft *= ds;
    P.wobShift *= ds; P.warpSize *= ds;
    P.depth *= ds; P.sheetDepth *= ds; P.farSoft *= ds; P.drift *= ds;
    P.bdBlur *= ds;
}

// How far outside the layer the current settings can draw, full-res pixels.
// Call on preset-applied, UNSCALED params (FrameSetup multiplies by ds itself).
inline float stkMargin(const StickerParams& P) {
    if (!P.growBounds) return 0.0f;
    const float glow = P.outlineGlow > 0.5f ? (P.outlineW * 1.8f + 8.0f) * 2.0f : 0.0f;
    const float sh = P.dropShadow > 0.5f ? P.shadowDist + P.shadowSoft * 1.2f : P.lift;
    const float m = P.grow + P.borderW + P.outlineW + std::max(glow, sh)
                  + P.wobShift + 4.0f;
    return clampf(m, 0.0f, 600.0f);
}

/* ------------------------------------------------------------- sampling */

inline float stkBilinC(const Plane& p, float x, float y) {      // clamped
    x = clampf(x, 0.0f, (float)(p.w - 1));
    y = clampf(y, 0.0f, (float)(p.h - 1));
    const int x0 = (int)x, y0 = (int)y;
    const int x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float fx = x - x0, fy = y - y0;
    const float* r0 = p.row(y0); const float* r1 = p.row(y1);
    return lerpf(lerpf(r0[x0], r0[x1], fx), lerpf(r1[x0], r1[x1], fx), fy);
}

// Zero outside. Four planes share one set of weights.
inline void stkBilin4(const Plane& A, const Plane& B, const Plane& C, const Plane& D,
                      float x, float y, float o[4]) {
    const int w = A.w, h = A.h;
    if (!(x > -1.0f && y > -1.0f && x < (float)w && y < (float)h)) {
        o[0] = o[1] = o[2] = o[3] = 0.0f; return;
    }
    const float fx0 = std::floor(x), fy0 = std::floor(y);
    const int x0 = (int)fx0, y0 = (int)fy0;
    const float fx = x - fx0, fy = y - fy0;
    const float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy);
    const float w01 = (1 - fx) * fy, w11 = fx * fy;
    if (x0 >= 0 && y0 >= 0 && x0 + 1 < w && y0 + 1 < h) {
        const size_t i = (size_t)y0 * w + x0, j = i + (size_t)w;
        o[0] = A.v[i] * w00 + A.v[i + 1] * w10 + A.v[j] * w01 + A.v[j + 1] * w11;
        o[1] = B.v[i] * w00 + B.v[i + 1] * w10 + B.v[j] * w01 + B.v[j + 1] * w11;
        o[2] = C.v[i] * w00 + C.v[i + 1] * w10 + C.v[j] * w01 + C.v[j + 1] * w11;
        o[3] = D.v[i] * w00 + D.v[i + 1] * w10 + D.v[j] * w01 + D.v[j + 1] * w11;
        return;
    }
    o[0] = o[1] = o[2] = o[3] = 0.0f;
    const int xs[2] = { x0, x0 + 1 }, ys[2] = { y0, y0 + 1 };
    const float ws[4] = { w00, w10, w01, w11 };
    for (int k = 0; k < 4; ++k) {
        const int xx = xs[k & 1], yy = ys[k >> 1];
        if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
        const size_t i = (size_t)yy * w + xx;
        o[0] += A.v[i] * ws[k]; o[1] += B.v[i] * ws[k];
        o[2] += C.v[i] * ws[k]; o[3] += D.v[i] * ws[k];
    }
}
inline float stkBilin0(const Plane& p, float x, float y) {
    const int w = p.w, h = p.h;
    if (!(x > -1.0f && y > -1.0f && x < (float)w && y < (float)h)) return 0.0f;
    const float fx0 = std::floor(x), fy0 = std::floor(y);
    const int x0 = (int)fx0, y0 = (int)fy0;
    const float fx = x - fx0, fy = y - fy0;
    auto tap = [&](int xx, int yy) -> float {
        return (xx < 0 || yy < 0 || xx >= w || yy >= h) ? 0.0f : p.v[(size_t)yy * w + xx];
    };
    return lerpf(lerpf(tap(x0, y0), tap(x0 + 1, y0), fx),
                 lerpf(tap(x0, y0 + 1), tap(x0 + 1, y0 + 1), fx), fy);
}

// Box-downsample by an integer factor (edge blocks average what they have).
inline void stkDown(const Plane& s, int n, Plane& d) {
    const int dw = (s.w + n - 1) / n, dh = (s.h + n - 1) / n;
    d.init(dw, dh);
    for (int y = 0; y < dh; ++y) {
        float* dr = d.row(y);
        const int ya = y * n, yb = std::min(s.h, ya + n);
        for (int x = 0; x < dw; ++x) {
            const int xa = x * n, xb = std::min(s.w, xa + n);
            float sum = 0;
            for (int yy = ya; yy < yb; ++yy) {
                const float* sr = s.row(yy);
                for (int xx = xa; xx < xb; ++xx) sum += sr[xx];
            }
            dr[x] = sum / (float)((yb - ya) * (xb - xa));
        }
    }
}

/* ------------------------------------------- exact Euclidean distance */

/*
 * Distance from every pixel to the nearest pixel where set[i] == target
 * (Felzenszwalb & Huttenlocher, "Distance Transforms of Sampled Functions").
 * Rows first with two sweeps, then the lower envelope of parabolas down each
 * column. Exact, linear time, and no INF anywhere - the web build is compiled
 * with fast-math, which is allowed to assume infinities do not exist.
 */
inline void stkDist(const std::vector<uint8_t>& set, uint8_t target,
                    int w, int h, Plane& out) {
    const float BIG = 1.0e6f;
    out.init(w, h);
    for (int y = 0; y < h; ++y) {
        const uint8_t* s = &set[(size_t)y * w];
        float* o = out.row(y);
        float d = BIG;
        for (int x = 0; x < w; ++x) { d = (s[x] == target) ? 0.0f : d + 1.0f; o[x] = d; }
        d = BIG;
        for (int x = w - 1; x >= 0; --x) {
            d = (s[x] == target) ? 0.0f : d + 1.0f;
            if (d < o[x]) o[x] = d;
        }
    }
    std::vector<float> f((size_t)h), z((size_t)h + 1), res((size_t)h);
    std::vector<int> v((size_t)h);
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y) {
            const float g = std::min(out.v[(size_t)y * w + x], BIG);
            f[y] = g * g;
        }
        int k = 0;
        v[0] = 0; z[0] = -1.0e30f; z[1] = 1.0e30f;
        for (int q = 1; q < h; ++q) {
            float s;
            for (;;) {
                const int p = v[k];
                s = ((f[q] + (float)q * (float)q) - (f[p] + (float)p * (float)p))
                  / (2.0f * (float)(q - p));
                if (k > 0 && s <= z[k]) --k; else break;
            }
            ++k; v[k] = q; z[k] = s; z[k + 1] = 1.0e30f;
        }
        k = 0;
        for (int q = 0; q < h; ++q) {
            while (z[k + 1] < (float)q) ++k;
            const float dq = (float)(q - v[k]);
            res[q] = dq * dq + f[v[k]];
        }
        for (int y = 0; y < h; ++y) out.v[(size_t)y * w + x] = std::sqrt(res[y]);
    }
}

/* ------------------------------------------------- subject detection */

struct StkBgModel {
    float mu[6][3];
    float sig[6];
    float bgness[6];      // 0 = probably the subject touching an edge, 1 = background
    int   k = 0;
};

inline void stkFeat(float r, float g, float b, float f[3]) {
    const float y = 0.299f * r + 0.587f * g + 0.114f * b;
    f[0] = y; f[1] = 1.6f * (r - y); f[2] = 1.6f * (b - y);
}
// Colour distance to the background model. A cluster that is only weakly
// "background" costs extra to match, so the judgement is continuous: nothing
// flips from background to subject because one count crossed a line.
inline float stkBgDist(const StkBgModel& m, const float f[3]) {
    float best = 1.0e9f;
    for (int k = 0; k < m.k; ++k) {
        if (m.bgness[k] <= 0.0f) continue;
        const float a = f[0] - m.mu[k][0], b = f[1] - m.mu[k][1], c = f[2] - m.mu[k][2];
        const float d = std::max(0.0f, std::sqrt(a * a + b * b + c * c) - 1.5f * m.sig[k])
                      + 0.30f * (1.0f - m.bgness[k]);
        if (d < best) best = d;
    }
    return best < 1.0e8f ? best : 0.0f;
}

// Block-averaged colour features of the source, lw x lh, 3 floats per pixel,
// plus the darkest luma in each block: averaging erases a two-pixel ink line,
// the minimum keeps it, and ink lines are what fence a cel character in.
inline void stkLowRes(const Img& s, int lw, int lh, std::vector<float>& feat,
                      std::vector<float>& dark) {
    feat.assign((size_t)lw * lh * 3, 0.0f);
    dark.assign((size_t)lw * lh, 1.0f);
    const int st = std::max(1, s.w / (lw * 3));
    for (int j = 0; j < lh; ++j) {
        const int ya = j * s.h / lh, yb = std::max(ya + 1, (j + 1) * s.h / lh);
        for (int i = 0; i < lw; ++i) {
            const int xa = i * s.w / lw, xb = std::max(xa + 1, (i + 1) * s.w / lw);
            float r = 0, g = 0, b = 0, mn = 255.0f; int n = 0;
            for (int y = ya; y < yb && y < s.h; y += st) {
                const PF_Pixel* row = s.row(y);
                for (int x = xa; x < xb && x < s.w; x += st) {
                    r += row[x].red; g += row[x].green; b += row[x].blue; ++n;
                    const float l = 0.299f * row[x].red + 0.587f * row[x].green + 0.114f * row[x].blue;
                    if (l < mn) mn = l;
                }
            }
            const float inv = n ? 1.0f / (255.0f * (float)n) : 0.0f;
            stkFeat(r * inv, g * inv, b * inv, &feat[((size_t)j * lw + i) * 3]);
            dark[(size_t)j * lw + i] = mn / 255.0f;
        }
    }
}

/*
 * Background model: k-means (k = 6, fixed quantile seeding so the same frames
 * always give the same clusters) over the pixels in a band along the four frame
 * edges, pooled over every frame handed in. How "background" a cluster is rises
 * with the number of edges it appears on and with its share of the border. That
 * is what lets a bust shot work: the character's colours touch the bottom edge
 * only, so they form a cluster that scores low.
 *
 * bf = border features (3 per sample), side = which edge(s) each sample is on.
 */
inline void stkBgFit(const std::vector<float>& bf, const std::vector<uint8_t>& side,
                     StkBgModel& m) {
    const int n = (int)side.size();
    const int K = 6;
    m.k = K;
    std::vector<int> order((size_t)n);
    for (int i = 0; i < n; ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const float ya = bf[(size_t)a * 3], yb = bf[(size_t)b * 3];
        return ya < yb || (ya == yb && a < b);
    });
    for (int k = 0; k < K; ++k) {
        const int pick = order[(size_t)std::min(n - 1, (2 * k + 1) * n / (2 * K))];
        for (int c = 0; c < 3; ++c) m.mu[k][c] = bf[(size_t)pick * 3 + c];
    }
    std::vector<int> lab((size_t)n, 0);
    for (int it = 0; it < 8; ++it) {
        float sum[6][3] = {}; int cnt[6] = {};
        for (int i = 0; i < n; ++i) {
            const float* f = &bf[(size_t)i * 3];
            int best = 0; float bd = 1.0e9f;
            for (int k = 0; k < K; ++k) {
                const float a = f[0] - m.mu[k][0], b = f[1] - m.mu[k][1], c = f[2] - m.mu[k][2];
                const float d = a * a + b * b + c * c;
                if (d < bd) { bd = d; best = k; }
            }
            lab[i] = best; ++cnt[best];
            sum[best][0] += f[0]; sum[best][1] += f[1]; sum[best][2] += f[2];
        }
        for (int k = 0; k < K; ++k)
            if (cnt[k]) for (int c = 0; c < 3; ++c) m.mu[k][c] = sum[k][c] / (float)cnt[k];
    }
    int cnt[6] = {}; float var[6] = {}; int sideCnt[6][4] = {}; int sideTot[4] = {};
    for (int i = 0; i < n; ++i) {
        const float* f = &bf[(size_t)i * 3];
        const int k = lab[i];
        const float a = f[0] - m.mu[k][0], b = f[1] - m.mu[k][1], c = f[2] - m.mu[k][2];
        var[k] += a * a + b * b + c * c; ++cnt[k];
        for (int s = 0; s < 4; ++s) if (side[i] & (1 << s)) { ++sideCnt[k][s]; ++sideTot[s]; }
    }
    float bestB = 0; int top = 0;
    for (int k = 0; k < K; ++k) {
        m.sig[k] = cnt[k] ? std::min(0.08f, std::sqrt(var[k] / (float)cnt[k])) : 0.0f;
        float spread = 0;
        for (int s = 0; s < 4; ++s)
            if (sideTot[s]) spread += std::min(1.0f, (float)sideCnt[k][s] / (0.10f * (float)sideTot[s]));
        const float share = n ? (float)cnt[k] / (float)n : 0.0f;
        m.bgness[k] = cnt[k] ? saturate(std::max(spread - 1.0f, share / 0.25f)) : 0.0f;
        if (m.bgness[k] > bestB) bestB = m.bgness[k];
        if (cnt[k] > cnt[top]) top = k;
    }
    if (bestB < 0.5f) m.bgness[top] = 1.0f;       // something has to be the background
}

/*
 * Fill `M` (field resolution, 1 = subject) from the picture. Returns false
 * when nothing usable was found. `prev` are earlier frames, newest first.
 *
 * Each frame gets a saliency map made of three things:
 *   - minimum barrier distance to the frame edge (Zhang et al., "Minimum
 *     Barrier Salient Object Detection at 80 FPS"): the cheapest path from a
 *     pixel to the border, where a path costs the RANGE of values it passes
 *     through. Sky reaches the edge through sky for nothing; a figure has to
 *     climb over its own outline. Seeded from the top, left and right edges
 *     only - a figure is very often cut off by the bottom of frame and must
 *     not count as touching the background there.
 *   - colour distance from a model of the border colours (stkBgFit).
 *   - ink density: how much hard edge there is nearby. Cel characters carry
 *     line work, painted backgrounds mostly do not.
 * and a centre prior tilts the lot toward Subject Centre.
 *
 * Steadiness: the maps of several frames are averaged before thresholding, and
 * with four or more frames the decision is made three times over (for now, one
 * frame ago, two frames ago) and put to a vote, so a piece has to be there for
 * more than one frame to make it onto the sticker. No state is kept - it is
 * recomputed from the frames each time, so scrubbing is safe.
 */
inline bool stkDetect(const Img& src, const Img* prev, int nPrev,
                      float threshold01, float centreBias01,
                      float centreX01, float centreY01,
                      int orgX, int orgY, int fs, Plane& M) {
    if (src.w < 16 || src.h < 16 || !src.base) return false;
    const int lw = std::max(24, std::min(src.w, src.w >= src.h ? 176 : 176 * src.w / src.h));
    const int lh = std::max(24, std::min(src.h, lw * src.h / src.w));
    const size_t ln = (size_t)lw * lh;
    const int band = std::max(2, (int)(0.06f * (float)std::min(lw, lh) + 0.5f));

    const float pcu = centreX01 * 2 - 1, pcv = centreY01 * 2 - 1;
    auto prior = [&](float u, float v) {      // u, v in -1..1 across the frame
        const float du = u - pcu, dv = v - pcv;
        const float g = std::exp(-(du * du + dv * dv) / (2.0f * 0.55f * 0.55f));
        return lerpf(1.0f, g, centreBias01);
    };
    auto p97 = [&](const Plane& p) {
        float mx = 0;
        for (size_t i = 0; i < ln; ++i) mx = std::max(mx, p.v[i]);
        if (mx <= 0.0f) return 0.0f;
        int hist[256] = {};
        for (size_t i = 0; i < ln; ++i) ++hist[std::min(255, (int)(p.v[i] / mx * 255.0f))];
        int acc = 0, b97 = 255;
        for (int b = 0; b < 256; ++b) { acc += hist[b]; if ((float)acc >= 0.97f * (float)ln) { b97 = b; break; } }
        return mx * ((float)b97 + 0.5f) / 255.0f;
    };

    /* ---- one saliency map per frame ---- */
    std::vector<Plane> S;
    std::vector<float> feat0, feat, dark, bf, I(ln), D(ln), U(ln), Lo(ln);
    std::vector<uint8_t> side;
    const float inkW = 0.30f;
    for (int fi = 0; fi <= nPrev; ++fi) {
        const Img& im = fi == 0 ? src : prev[fi - 1];
        if (!im.base || im.w != src.w || im.h != src.h) continue;
        stkLowRes(im, lw, lh, feat, dark);
        if (fi == 0) feat0 = feat;
        bf.clear(); side.clear();
        for (int j = 0; j < lh; ++j)
            for (int i = 0; i < lw; ++i) {
                uint8_t s = 0;
                if (j < band) s |= 1;
                if (j >= lh - band) s |= 2;
                if (i < band) s |= 4;
                if (i >= lw - band) s |= 8;
                if (!s) continue;
                const float* p = &feat[((size_t)j * lw + i) * 3];
                bf.push_back(p[0]); bf.push_back(p[1]); bf.push_back(p[2]); side.push_back(s);
            }
        StkBgModel model;
        stkBgFit(bf, side, model);

        Plane sal, ink, mbd; sal.init(lw, lh); ink.init(lw, lh); mbd.init(lw, lh);
        for (size_t i = 0; i < ln; ++i) sal.v[i] = stkBgDist(model, &feat[i * 3]);
        for (int c = 0; c < 4; ++c) {
            const float cw = c == 3 ? 0.7f : 1.0f;
            for (size_t i = 0; i < ln; ++i) {
                I[i] = c == 3 ? dark[i] : feat[i * 3 + c];
                U[i] = Lo[i] = I[i]; D[i] = 1.0e6f;
            }
            for (int i = 0; i < lw; ++i) D[i] = 0.0f;
            for (int j = 0; j < lh; ++j) { D[(size_t)j * lw] = 0.0f; D[(size_t)j * lw + lw - 1] = 0.0f; }
            auto relax = [&](size_t x, size_t y) {
                if (D[y] >= 1.0e5f) return;
                const float u = std::max(U[y], I[x]), l = std::min(Lo[y], I[x]);
                if (u - l < D[x]) { D[x] = u - l; U[x] = u; Lo[x] = l; }
            };
            for (int pass = 0; pass < 4; ++pass) {
                if (!(pass & 1)) {
                    for (int j = 0; j < lh; ++j)
                        for (int i = 0; i < lw; ++i) {
                            const size_t x = (size_t)j * lw + i;
                            if (i > 0) relax(x, x - 1);
                            if (j > 0) relax(x, x - lw);
                        }
                } else {
                    for (int j = lh - 1; j >= 0; --j)
                        for (int i = lw - 1; i >= 0; --i) {
                            const size_t x = (size_t)j * lw + i;
                            if (i < lw - 1) relax(x, x + 1);
                            if (j < lh - 1) relax(x, x + lw);
                        }
                }
            }
            for (size_t i = 0; i < ln; ++i) mbd.v[i] += cw * std::min(D[i], 2.0f);
        }
        for (int j = 1; j < lh - 1; ++j)
            for (int i = 1; i < lw - 1; ++i) {
                const size_t c = (size_t)j * lw + i;
                ink.v[c] = std::fabs(feat[(c + 1) * 3] - feat[(c - 1) * 3])
                         + std::fabs(feat[(c + lw) * 3] - feat[(c - lw) * 3]);
            }
        blurPlane(sal, 1.2f);
        blurPlane(mbd, 1.2f);
        blurPlane(ink, 3.0f);
        const float salP = p97(sal), mbdP = p97(mbd);
        // a plate with nothing standing out of it has no subject to cut
        if (fi == 0 && salP < 0.06f && mbdP < 0.25f) return false;
        const float norm = std::max(0.06f, salP), mbdNorm = std::max(0.25f, mbdP);
        const float inkNorm = std::max(0.01f, p97(ink));
        for (int j = 0; j < lh; ++j)
            for (int i = 0; i < lw; ++i) {
                const size_t c = (size_t)j * lw + i;
                const float s = 0.4f * std::min(1.0f, sal.v[c] / norm)
                              + 0.6f * std::min(1.0f, mbd.v[c] / mbdNorm);
                const float e = std::min(1.0f, ink.v[c] / inkNorm);
                sal.v[c] = (s * (1.0f - inkW) + s * e * inkW + 0.12f * e * inkW)
                         * prior(((float)i + 0.5f) / lw * 2 - 1, ((float)j + 0.5f) / lh * 2 - 1);
            }
        S.push_back(sal);
    }
    if (S.empty() || feat0.empty()) return false;

    /* ---- threshold + large connected pieces + hole fill, on one map ---- */
    std::vector<int> label(ln), stack;
    std::vector<uint8_t> reach(ln);
    auto pieces = [&](const Plane& sal, std::vector<uint8_t>& bin) -> bool {
        int h2[64] = {};
        for (size_t i = 0; i < ln; ++i) ++h2[std::min(63, (int)(saturate(sal.v[i]) * 63.999f))];
        float total = 0, sumAll = 0;
        for (int b = 0; b < 64; ++b) { total += h2[b]; sumAll += (float)b * h2[b]; }
        float wB = 0, sumB = 0, bestVar = -1; int bestB = 16;
        for (int b = 0; b < 63; ++b) {
            wB += h2[b]; sumB += (float)b * h2[b];
            const float wF = total - wB;
            if (wB < 1 || wF < 1) continue;
            const float mB = sumB / wB, mF = (sumAll - sumB) / wF;
            const float var = wB * wF * (mB - mF) * (mB - mF);
            if (var > bestVar) { bestVar = var; bestB = b; }
        }
        const float otsu = ((float)bestB + 1.0f) / 64.0f;
        const float thr = clampf(otsu * lerpf(0.45f, 1.55f, threshold01), 0.03f, 0.96f);

        bin.assign(ln, 0);
        for (size_t i = 0; i < ln; ++i) bin[i] = sal.v[i] > thr ? 1 : 0;
        std::fill(label.begin(), label.end(), 0);
        std::vector<float> score(1, 0.0f);
        for (size_t s0 = 0; s0 < ln; ++s0) {
            if (!bin[s0] || label[s0]) continue;
            const int id = (int)score.size(); score.push_back(0.0f);
            stack.clear(); stack.push_back((int)s0); label[s0] = id;
            while (!stack.empty()) {
                const int p = stack.back(); stack.pop_back();
                const int px = p % lw, py = p / lw;
                const float u = ((float)px + 0.5f) / lw * 2 - 1 - pcu, v = ((float)py + 0.5f) / lh * 2 - 1 - pcv;
                score[id] += std::exp(-(u * u + v * v) / (2.0f * 0.6f * 0.6f));
                const int nb[4] = { px > 0 ? p - 1 : -1, px < lw - 1 ? p + 1 : -1,
                                    py > 0 ? p - lw : -1, py < lh - 1 ? p + lw : -1 };
                for (int q : nb) if (q >= 0 && bin[q] && !label[q]) { label[q] = id; stack.push_back(q); }
            }
        }
        float bestScore = 0;
        for (size_t i = 1; i < score.size(); ++i) bestScore = std::max(bestScore, score[i]);
        const float keep = std::max(0.25f * bestScore, 0.002f * (float)ln);
        for (size_t i = 0; i < ln; ++i) bin[i] = (label[i] && score[label[i]] >= keep) ? 1 : 0;
        std::fill(reach.begin(), reach.end(), 0);
        stack.clear();
        auto seed = [&](int p) { if (!bin[p] && !reach[p]) { reach[p] = 1; stack.push_back(p); } };
        for (int i = 0; i < lw; ++i) { seed(i); seed((lh - 1) * lw + i); }
        for (int j = 0; j < lh; ++j) { seed(j * lw); seed(j * lw + lw - 1); }
        while (!stack.empty()) {
            const int p = stack.back(); stack.pop_back();
            const int px = p % lw, py = p / lw;
            if (px > 0) seed(p - 1);
            if (px < lw - 1) seed(p + 1);
            if (py > 0) seed(p - lw);
            if (py < lh - 1) seed(p + lw);
        }
        size_t on = 0, edgeOn = 0, edgeAll = 0;
        for (int j = 0; j < lh; ++j)
            for (int i = 0; i < lw; ++i) {
                const size_t c = (size_t)j * lw + i;
                const bool in = bin[c] || !reach[c];
                bin[c] = in ? 1 : 0; on += in;
                if (j == 0 || i == 0 || j == lh - 1 || i == lw - 1) { ++edgeAll; edgeOn += in; }
            }
        const float frac = (float)on / (float)ln;
        // a "subject" that is most of the frame, or that runs along most of
        // its border, is the background wearing a disguise
        return frac >= 0.012f && frac <= 0.80f && (float)edgeOn <= 0.45f * (float)edgeAll;
    };

    /* ---- average over time, decide, vote ---- */
    const int n = (int)S.size();
    const int V = n >= 4 ? 3 : 1;
    const int W = n - (V - 1);
    static const float voteW[3] = { 1.0f, 0.75f, 0.6f };
    Plane vote, avg; vote.init(lw, lh); avg.init(lw, lh);
    std::vector<uint8_t> bin;
    float voteSum = 0;
    for (int k = 0; k < V; ++k) {
        float ws = 0;
        std::fill(avg.v.begin(), avg.v.end(), 0.0f);
        for (int j = k; j < k + W; ++j) {
            const float wj = j == k ? 1.0f : 0.7f;
            for (size_t i = 0; i < ln; ++i) avg.v[i] += wj * S[(size_t)j].v[i];
            ws += wj;
        }
        for (size_t i = 0; i < ln; ++i) avg.v[i] /= ws;
        const bool ok = pieces(avg, bin);
        if (k == 0 && !ok) return false;
        if (!ok) continue;
        for (size_t i = 0; i < ln; ++i) vote.v[i] += voteW[k] * (float)bin[i];
        voteSum += voteW[k];
    }
    Plane LM; LM.init(lw, lh);
    size_t on = 0;
    for (size_t i = 0; i < ln; ++i) { const bool in = vote.v[i] > 0.5f * voteSum; LM.v[i] = in ? 1.0f : 0.0f; on += in; }
    if ((float)on < 0.012f * (float)ln) return false;
    Plane LB = LM;                       // hard low-res decision
    blurPlane(LM, 1.0f);

    // Refine at field resolution with a joint bilateral vote: near the edge of
    // the low-res mask each pixel sides with the low-res neighbours whose
    // colour it shares, which snaps the cut onto the real colour edge.
    for (int j = 0; j < M.h; ++j) {
        float* mr = M.row(j);
        const int sy = (int)(((float)j + 0.5f) * (float)fs) - orgY;
        for (int i = 0; i < M.w; ++i) {
            const int sx = (int)(((float)i + 0.5f) * (float)fs) - orgX;
            if (sx < 0 || sy < 0 || sx >= src.w || sy >= src.h) { mr[i] = 0.0f; continue; }
            const float lx = ((float)sx + 0.5f) * (float)lw / (float)src.w - 0.5f;
            const float ly = ((float)sy + 0.5f) * (float)lh / (float)src.h - 0.5f;
            const float lm = stkBilinC(LM, lx, ly);
            if (lm > 0.9f) { mr[i] = 1.0f; continue; }
            if (lm < 0.1f) { mr[i] = 0.0f; continue; }
            const PF_Pixel* p = src.row(sy) + sx;
            float f[3];
            stkFeat(p->red / 255.0f, p->green / 255.0f, p->blue / 255.0f, f);
            const int cx = (int)(lx + 0.5f), cy = (int)(ly + 0.5f);
            float num = 0, den = 0;
            for (int oy = -2; oy <= 2; ++oy)
                for (int ox = -2; ox <= 2; ++ox) {
                    const int qx = cx + ox, qy = cy + oy;
                    if (qx < 0 || qy < 0 || qx >= lw || qy >= lh) continue;
                    const size_t q = (size_t)qy * lw + qx;
                    const float a = f[0] - feat0[q * 3], b = f[1] - feat0[q * 3 + 1], c = f[2] - feat0[q * 3 + 2];
                    const float dx = (float)qx - lx, dy = (float)qy - ly;
                    const float wq = std::exp(-(dx * dx + dy * dy) * 0.22f - (a * a + b * b + c * c) * 90.0f);
                    num += wq * LB.v[q]; den += wq;
                }
            mr[i] = (den > 1.0e-6f ? num / den : lm) > 0.5f ? 1.0f : 0.0f;
        }
    }
    return true;
}

/* ------------------------------------------------------ plane mapping */

/*
 * Screen pixel -> local coordinates on a plane in comp space. The ray through
 * pixel (sx, sy) is X*(sx-cx)/dist + Y*(sy-cy)/dist + Z, so every dot product
 * with it is affine in (sx, sy) and the whole inverse costs three of those and
 * one divide per pixel.
 */
struct StkMap {
    float nA = 0, nB = 0, nC = 1, aA = 0, aB = 0, aC = 0, bA = 0, bB = 0, bC = 0;
    float w0n = 1, w0a = 0, w0b = 0, invS = 1;
    inline bool at(float sx, float sy, float& a, float& b) const {
        const float dn = nA * sx + nB * sy + nC;
        if (dn > -1.0e-6f && dn < 1.0e-6f) return false;
        const float t = w0n / dn;
        if (t <= 0.0f) return false;
        a = (t * (aA * sx + aB * sy + aC) - w0a) * invS;
        b = (t * (bA * sx + bB * sy + bC) - w0b) * invS;
        return true;
    }
};
inline StkMap stkMakeMap(const CamAE& c, const V3& O, const V3& e1, const V3& e2,
                         const V3& n, float S) {
    const V3 X(c.xx, c.xy, c.xz), Y(c.yx, c.yy, c.yz), Z(c.zx, c.zy, c.zz);
    StkMap m;
    auto form = [&](const V3& v, float& A, float& B, float& C) {
        A = g3Dot(X, v) / c.dist; B = g3Dot(Y, v) / c.dist;
        C = g3Dot(Z, v) - A * c.cx - B * c.cy;
    };
    form(n, m.nA, m.nB, m.nC);
    form(e1, m.aA, m.aB, m.aC);
    form(e2, m.bA, m.bB, m.bC);
    const V3 w0 = O - V3(c.px, c.py, c.pz);
    m.w0n = g3Dot(w0, n); m.w0a = g3Dot(w0, e1); m.w0b = g3Dot(w0, e2);
    m.invS = 1.0f / std::max(1.0e-4f, S);
    return m;
}

inline void stkHue(float h, float& r, float& g, float& b) {
    h = fractf(h) * 6.0f;
    r = saturate(std::fabs(h - 3.0f) - 1.0f);
    g = saturate(2.0f - std::fabs(h - 2.0f));
    b = saturate(2.0f - std::fabs(h - 4.0f));
}

// What the render found and did, for the preview's numeric guards.
struct StkStats {
    int   sourceUsed = 0;          // STK_SRC_ALPHA / DETECT / FRAME
    bool  detectOk = false;
    float maskFrac = 0;            // cut mask area / buffer area
    float stickerFrac = 0;         // sticker (art + border) area / buffer area
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
    float progress = 1;
};

/* ============================================================ the render */

inline void renderStickerCutout(const StickerParams& P, const Img& src,
                                const Img* prev, int nPrev,
                                int orgX, int orgY, Img& dst,
                                StkStats* stats = nullptr) {
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0) return;
    const float ds = std::max(0.01f, P.ds);
    const float inv = 1.0f / ds;
    const uint32_t seed = (uint32_t)P.seed * 7919u + 13u;
    const bool hasSrc = src.base && src.w > 0 && src.h > 0;
    const float srcCx = (float)orgX + (float)src.w * 0.5f;
    const float srcCy = (float)orgY + (float)src.h * 0.5f;

    auto passthrough = [&]() {
        for (int y = 0; y < h; ++y) {
            PF_Pixel* dp = dst.row(y);
            const int sy = y - orgY;
            const PF_Pixel* sp = (hasSrc && sy >= 0 && sy < src.h) ? src.row(sy) : nullptr;
            for (int x = 0; x < w; ++x) {
                const int sx = x - orgX;
                if (sp && sx >= 0 && sx < src.w) dp[x] = sp[sx];
                else { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; }
            }
        }
    };
    if (!hasSrc) { passthrough(); return; }

    /* ------------------------------------------------ 1. the cut mask */
    int source = P.source;
    if (source == STK_SRC_AUTO) {
        size_t clear = 0, seen = 0;
        for (int y = 0; y < src.h; y += 4) {
            const PF_Pixel* sp = src.row(y);
            for (int x = 0; x < src.w; x += 4) { ++seen; if (sp[x].alpha < 250) ++clear; }
        }
        source = (seen && (float)clear > 0.005f * (float)seen) ? STK_SRC_ALPHA : STK_SRC_DETECT;
    }

    const int fs = std::max(w, h) > 2800 ? 4 : (std::max(w, h) > 700 ? 2 : 1);
    const int fw = (w + fs - 1) / fs, fh = (h + fs - 1) / fs;
    Plane SD;                              // signed distance to the cut, buffer px
    bool detectOk = false;
    float artK = 1.0f;                     // art shrink (Whole Frame inset)

    if (source != STK_SRC_FRAME) {
        Plane M; M.init(fw, fh);
        if (source == STK_SRC_DETECT) {
            detectOk = stkDetect(src, prev, nPrev, P.threshold * 0.01f,
                                 P.centreBias * 0.01f, P.subjX, P.subjY, orgX, orgY, fs, M);
            if (!detectOk) source = STK_SRC_FRAME;
        } else {
            for (int j = 0; j < fh; ++j) {
                float* mr = M.row(j);
                for (int i = 0; i < fw; ++i) {
                    float sum = 0; int n = 0;
                    for (int yy = j * fs; yy < std::min(h, (j + 1) * fs); ++yy) {
                        const int sy = yy - orgY;
                        if (sy < 0 || sy >= src.h) { n += fs; continue; }
                        const PF_Pixel* sp = src.row(sy);
                        for (int xx = i * fs; xx < std::min(w, (i + 1) * fs); ++xx) {
                            const int sx = xx - orgX; ++n;
                            if (sx >= 0 && sx < src.w) sum += sp[sx].alpha;
                        }
                    }
                    mr[i] = n ? sum / (255.0f * (float)n) : 0.0f;
                }
            }
        }
        if (source != STK_SRC_FRAME) {
            if (P.smooth / (float)fs >= 0.6f) blurPlane(M, P.smooth / (float)fs * 0.6f);
            const size_t fn = (size_t)fw * fh;
            std::vector<uint8_t> in(fn);
            size_t any = 0;
            for (size_t i = 0; i < fn; ++i) { in[i] = M.v[i] > 0.5f ? 1 : 0; any += in[i]; }
            if (!any) {
                if (stats) { stats->sourceUsed = source; stats->detectOk = detectOk; }
                passthrough(); return;
            }
            // a die line has no islands inside it: fill enclosed holes
            auto fillHoles = [&]() -> size_t {
                std::vector<uint8_t> reach(fn, 0);
                std::vector<int> stack;
                auto seedF = [&](int p) { if (!in[(size_t)p] && !reach[(size_t)p]) { reach[(size_t)p] = 1; stack.push_back(p); } };
                for (int i = 0; i < fw; ++i) { seedF(i); seedF((fh - 1) * fw + i); }
                for (int j = 0; j < fh; ++j) { seedF(j * fw); seedF(j * fw + fw - 1); }
                while (!stack.empty()) {
                    const int p = stack.back(); stack.pop_back();
                    const int px = p % fw, py = p / fw;
                    if (px > 0) seedF(p - 1);
                    if (px < fw - 1) seedF(p + 1);
                    if (py > 0) seedF(p - fw);
                    if (py < fh - 1) seedF(p + fw);
                }
                size_t filled = 0;
                for (size_t i = 0; i < fn; ++i) if (!in[i] && !reach[i]) { in[i] = 1; ++filled; }
                return filled;
            };
            if (source == STK_SRC_DETECT) fillHoles();
            Plane dOut, dIn;
            const float g = P.bridge / (float)fs;
            if (g >= 0.75f) {              // morphological closing by a disc
                stkDist(in, 1, fw, fh, dOut);
                std::vector<uint8_t> dil(fn);
                for (size_t i = 0; i < fn; ++i) dil[i] = dOut.v[i] <= g ? 1 : 0;
                stkDist(dil, 0, fw, fh, dIn);
                for (size_t i = 0; i < fn; ++i) in[i] = (dil[i] && dIn.v[i] > g) ? 1 : 0;
                // dist to a disc-dilated set is dist - radius, exactly
                for (size_t i = 0; i < fn; ++i) dIn.v[i] = std::max(0.0f, dIn.v[i] - g);
                bool outside = false;
                for (size_t i = 0; i < fn && !outside; ++i) outside = !dil[i];
                if (!outside) for (size_t i = 0; i < fn; ++i) dIn.v[i] = 1.0e6f;
                // bridging a gap can close a ring: fill what it enclosed
                if (source == STK_SRC_DETECT && fillHoles() > 0) stkDist(in, 0, fw, fh, dIn);
            } else {
                stkDist(in, 0, fw, fh, dIn);
            }
            stkDist(in, 1, fw, fh, dOut);
            Plane sdf; sdf.init(fw, fh);
            for (size_t i = 0; i < fn; ++i)
                sdf.v[i] = (in[i] ? -(std::min(dIn.v[i], 1.0e5f) - 0.5f) : dOut.v[i] - 0.5f)
                         * (float)fs - P.grow;
            blurPlane(sdf, 1.0f);
            if (fs == 1) SD = sdf;
            else {
                SD.init(w, h);
                const float k = 1.0f / (float)fs;
                for (int y = 0; y < h; ++y) {
                    float* o = SD.row(y);
                    const float fy = ((float)y + 0.5f) * k - 0.5f;
                    for (int x = 0; x < w; ++x)
                        o[x] = stkBilinC(sdf, ((float)x + 0.5f) * k - 0.5f, fy);
                }
            }
        }
    }
    const bool wholeFrame = source == STK_SRC_FRAME;
    if (wholeFrame) {
        artK = clampf(1.0f - 2.0f * P.inset * 0.01f, 0.2f, 1.0f);
        const float hx = (float)src.w * 0.5f * artK, hy = (float)src.h * 0.5f * artK;
        const float r = std::min(P.cornerR, std::min(hx, hy));
        SD.init(w, h);
        for (int y = 0; y < h; ++y) {
            float* o = SD.row(y);
            const float qy = std::fabs((float)y + 0.5f - srcCy) - (hy - r);
            for (int x = 0; x < w; ++x) {
                const float qx = std::fabs((float)x + 0.5f - srcCx) - (hx - r);
                const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
                o[x] = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
            }
        }
    }
    const float invArtK = 1.0f / artK;
    const bool alphaSrc = source == STK_SRC_ALPHA;

    const float bw = P.borderW, ow = P.outlineW;
    const float edgeW = bw + ow;           // cut mask edge -> sticker edge

    /* ------------------------------------------- 2. extent and timing */
    int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
    size_t nMask = 0, nStick = 0;
    for (int y = 0; y < h; ++y) {
        const float* s = SD.row(y);
        for (int x = 0; x < w; ++x) {
            if (s[x] < 0.0f) ++nMask;
            if (s[x] < edgeW) {
                ++nStick;
                if (x < bx0) bx0 = x; if (x > bx1) bx1 = x;
                if (y < by0) by0 = y; if (y > by1) by1 = y;
            }
        }
    }
    if (stats) {
        stats->sourceUsed = source; stats->detectOk = detectOk;
        stats->maskFrac = (float)nMask / (float)((size_t)w * h);
        stats->stickerFrac = (float)nStick / (float)((size_t)w * h);
        stats->bx0 = (float)bx0; stats->by0 = (float)by0;
        stats->bx1 = (float)bx1; stats->by1 = (float)by1;
    }
    if (bx1 < bx0) { passthrough(); return; }
    const float pivX = 0.5f * (float)(bx0 + bx1), pivY = 0.5f * (float)(by0 + by1);
    const float bbW = (float)(bx1 - bx0 + 1), bbH = (float)(by1 - by0 + 1);
    const float halfDiag = 0.5f * std::sqrt(bbW * bbW + bbH * bbH);

    float prog = 1.0f;
    const float dur = std::max(0.02f, P.duration);
    if (P.playMode == STK_PLAY_AUTO) prog = saturate(P.time / dur);
    else if (P.playMode == STK_PLAY_LOOP) {
        const float L = std::max(P.loopLen, 2.0f * dur + 0.1f);
        const float ph = P.time - std::floor(P.time / L) * L;
        prog = saturate(std::min(ph / dur, (L - ph) / dur));
    } else if (P.playMode == STK_PLAY_PROGRESS) prog = saturate(P.progress * 0.01f);
    if (stats) stats->progress = prog;
    const float ease = 1.0f - (1.0f - prog) * (1.0f - prog) * (1.0f - prog);
    float animScale = 1.0f, animLift = 1.0f, animRot = 0.0f, animAlpha = 1.0f;
    float peelAmt = P.peel * 0.01f;
    if (P.style == STK_STYLE_SLAP) {
        animScale = 1.0f + 0.55f * (1.0f - ease)
                  - 0.035f * std::sin(kPI * saturate((prog - 0.7f) / 0.3f));
        animLift = 1.0f + 10.0f * (1.0f - ease);
        animRot = (1.0f - ease) * (hash1(seed + 91u) < 0.5f ? -10.0f : 10.0f);
        animAlpha = smoothstepf(0.0f, 0.12f, prog);
    } else {
        peelAmt = lerpf(1.0f, peelAmt, ease);
        animLift = 1.0f + 3.0f * (1.0f - ease);
        animAlpha = smoothstepf(0.0f, 0.2f, prog);
    }
    if (animAlpha <= 0.0005f) { passthrough(); return; }

    /* --------------------------------------------- 3. plane and light */
    const CamAE& cam = P.cam;
    const uint32_t wstep = seed + (uint32_t)(int)std::floor(P.time * std::max(1.0f, P.wobFps)) * 977u;
    const float wobX = (hash1(wstep + 1u) - 0.5f) * 2.0f * P.wobShift;
    const float wobY = (hash1(wstep + 2u) - 0.5f) * 2.0f * P.wobShift;
    const float wobR = (hash1(wstep + 3u) - 0.5f) * 2.0f * P.wobRot;

    const float roll = (P.rotation + wobR + animRot) * kPI / 180.0f;
    const float pitch = P.tilt * kPI / 180.0f, yaw = P.swing * kPI / 180.0f;
    auto tiltVec = [&](V3 v) {
        v = g3Rot(v, V3(1, 0, 0), pitch);
        return g3Rot(v, V3(0, 1, 0), yaw);
    };
    const V3 e1 = tiltVec(V3(std::cos(roll), std::sin(roll), 0));
    const V3 e2 = tiltVec(V3(-std::sin(roll), std::cos(roll), 0));
    const V3 nrm = tiltVec(V3(0, 0, 1));
    const V3 f1 = tiltVec(V3(1, 0, 0)), f2 = tiltVec(V3(0, 1, 0));   // sheet: no roll

    const float scl = std::max(0.02f, P.scale * 0.01f) * animScale;
    const float ancX = pivX + P.posOffX + wobX, ancY = pivY + P.posOffY + wobY;
    const float liftEff = P.lift * animLift;
    float kS = 1, kH = 1, kF = 1;
    const V3 Ost = g3Anchor(cam, ancX, ancY, P.depth, &kS);
    const V3 Osh = g3Anchor(cam, ancX, ancY, P.depth + liftEff, &kH);
    const V3 Ofar = g3Anchor(cam, cam.cx, cam.cy, P.depth + std::max(0.0f, P.sheetDepth), &kF);
    const StkMap mapSt = stkMakeMap(cam, Ost, e1, e2, nrm, scl * kS);
    const StkMap mapSh = stkMakeMap(cam, Osh, e1, e2, nrm, scl * kH);
    const StkMap mapFar = stkMakeMap(cam, Ofar, f1, f2, nrm, kF);

    // light comes FROM lightAngle (AE angle, 0 = up); local = in the sticker's own axes
    const float la = P.lightAngle * kPI / 180.0f - kPI * 0.5f;
    const float lcx = std::cos(la), lcy = std::sin(la);
    const float cr = std::cos(roll), sr = std::sin(roll);
    const float Llx = lcx * cr + lcy * sr, Lly = -lcx * sr + lcy * cr;
    const float Ll = 1.0f / std::sqrt(1.0f + 1.2f * 1.2f);
    const float L3x = Llx * Ll, L3y = Lly * Ll, L3z = 1.2f * Ll;

    // camera in the sticker's local frame (buffer px, +z toward the viewer)
    const V3 cp = V3(cam.px, cam.py, cam.pz) - Ost;
    const float sS = scl * kS;
    const float camLx = g3Dot(cp, e1) / sS, camLy = g3Dot(cp, e2) / sS, camLz = -g3Dot(cp, nrm) / sS;
    const float restX = cam.cx - (pivX + P.posOffX), restY = cam.cy - (pivY + P.posOffY);
    const float userScl = std::max(0.02f, P.scale * 0.01f);
    const float realRestZ = cam.dist / userScl;
    // The reflection is worked out from a canonical viewing distance plus the
    // camera's DEPARTURE from its rest pose, so a neutral camera of any focal
    // length gives the very same sheen as no camera at all.
    const float restZ = 1.39f * (float)src.w / userScl;
    const float resp = P.camResponse * 0.01f;
    const float camX = restX + (camLx - restX) * resp;
    const float camY = restY + (camLy - restY) * resp;
    const float camZ = std::max(20.0f, restZ + (camLz - realRestZ) * resp);

    /* ----------------------------------------------- 4. laminate setup */
    const float sAng = P.sheenAngle * kPI / 180.0f - kPI * 0.5f;
    const float sca = std::cos(sAng), ssa = std::sin(sAng);
    const float halfRange = halfDiag / restZ;
    const float sCentre = -(restX * sca + restY * ssa) / restZ;
    const float sweep = fractf(P.time * P.sweepSpeed + P.sheenOffset * 0.01f + 0.35f);
    const float s0 = sCentre + lerpf(-1.5f, 1.5f, sweep) * halfRange;
    const float sWid = std::max(0.02f, P.sheenWidth * 0.01f) * halfRange * 0.9f;
    float finishGain = 1.0f, finishWide = 1.0f;
    if (P.finish == STK_FIN_MATTE) { finishGain = 0.35f; finishWide = 2.6f; }
    const float sheenAmt = P.sheen * 0.01f * finishGain;
    const float foilAmt = (P.finish == STK_FIN_HOLO || P.finish == STK_FIN_CHROME) ? P.foil * 0.01f : 0.0f;
    const float rainbowK = P.rainbow * 0.01f;

    /* ---------------------------------------------------- 5. paper warp */
    const int wg = 8;
    const int cw2 = w / wg + 2, ch2 = h / wg + 2;
    Plane WH, WX, WY;
    const float warpAmp = P.warp * 0.01f * 9.0f * ds;
    const bool warpOn = warpAmp > 0.05f;
    if (warpOn) {
        WH.init(cw2, ch2); WX.init(cw2, ch2); WY.init(cw2, ch2);
        const float fq = 1.0f / std::max(8.0f, P.warpSize);
        for (int j = 0; j < ch2; ++j)
            for (int i = 0; i < cw2; ++i)
                WH.at(i, j) = (fbm2((float)(i * wg) * fq + 11.0f, (float)(j * wg) * fq + 5.0f, seed + 401u) - 0.5f)
                            * 2.0f * warpAmp;
        for (int j = 0; j < ch2; ++j)
            for (int i = 0; i < cw2; ++i) {
                const int i0 = std::max(0, i - 1), i1 = std::min(cw2 - 1, i + 1);
                const int j0 = std::max(0, j - 1), j1 = std::min(ch2 - 1, j + 1);
                WX.at(i, j) = (WH.at(i1, j) - WH.at(i0, j)) / (float)((i1 - i0) * wg);
                WY.at(i, j) = (WH.at(i, j1) - WH.at(i, j0)) / (float)((j1 - j0) * wg);
            }
    }

    /* --------------------------------------------------- 6. peel setup */
    const float pa = P.peelAngle * kPI / 180.0f - kPI * 0.5f;
    const float pux = std::cos(pa), puy = std::sin(pa);
    float smin = 1.0e9f, smax = -1.0e9f;
    for (int y = by0; y <= by1; y += 2) {
        const float* s = SD.row(y);
        for (int x = bx0; x <= bx1; x += 2) {
            if (s[x] >= edgeW) continue;
            const float d = (float)x * pux + (float)y * puy;
            if (d < smin) smin = d; if (d > smax) smax = d;
        }
    }
    const bool peelOn = peelAmt > 0.002f && smax > smin;
    const float foldAt = smax + 1.0f - peelAmt * (smax - smin + 2.0f);
    const float Rc = std::max(2.0f, P.curlR * (1.0f + 1.5f * (1.0f - ease) * (P.style == STK_STYLE_PEEL ? 1.0f : 0.0f)));
    const float piR = kPI * Rc;

    /* --------------------------------------- 7. shade the sticker face */
    const float satK = P.saturation * 0.01f;
    const float post = P.posterise * 0.01f;
    const float fade = P.inkFade * 0.01f;
    const float tex = P.texture * 0.01f;
    const float inkE = P.inkEdge * 0.01f;
    const float inkW = std::max(1.0f, P.inkEdgeW);
    const float stock = P.stock * 0.01f;
    const float lipAmt = P.lip * 0.01f;
    const float lipW = clampf(bw * 0.3f + 2.0f * ds, 2.5f * ds, 7.0f * ds);
    const float scuff = P.scuffs * 0.01f, dustA = P.dust * 0.01f, wear = P.edgeWear * 0.01f;
    const float wearW = (4.0f + 16.0f * wear) * ds;
    const float hta = P.screenAngle * kPI / 180.0f;
    const float htc = std::cos(hta), hts = std::sin(hta);
    const float htF = 2.0f * kPI / std::max(2.0f * ds, P.dotSize);
    const float postN = lerpf(14.0f, 4.0f, post);
    const float postMix = std::min(1.0f, post * 1.6f);

    auto sdGrad = [&](int ix, int iy, float& gx, float& gy) {
        ix = std::min(std::max(ix, 1), w - 2); iy = std::min(std::max(iy, 1), h - 2);
        const float* r = SD.row(iy);
        gx = (r[ix + 1] - r[ix - 1]) * 0.5f;
        gy = (SD.row(iy + 1)[ix] - SD.row(iy - 1)[ix]) * 0.5f;
        const float l = std::sqrt(gx * gx + gy * gy);
        if (l > 1.0e-3f) { gx /= l; gy /= l; } else { gx = gy = 0.0f; }
    };

    // Colour of the printed face at sticker point (px, py). (n0x, n0y, n0z) is
    // the surface normal before warp and lip (flat = 0, 0, 1). Returns coverage.
    auto shadeFront = [&](float px, float py, float sd, float n0x, float n0y, float n0z,
                          float& R, float& G, float& B) -> float {
        float e = sd - edgeW;
        const float tx = px * inv, ty = py * inv;      // texture space: full-res px
        float wn = 0.0f, nearE = 0.0f;
        if (wear > 0.004f && e > -wearW - 2.0f) {
            wn = 0.6f * fbm2(tx * 0.11f, ty * 0.11f, seed + 61u) + 0.4f * vnoise2(tx * 0.7f, ty * 0.7f, seed + 62u);
            nearE = 1.0f - smoothstepf(0.0f, wearW, -e);
            e += wear * 3.0f * ds * saturate(wn * 2.4f - 0.9f);      // nibbled edge
        }
        const float cov = saturate(0.5f - e);
        if (cov <= 0.0f) return 0.0f;

        float gx, gy;
        sdGrad((int)(px + 0.5f), (int)(py + 0.5f), gx, gy);

        // artwork
        float s4[4];
        sampleBilinear(src, srcCx + (px - srcCx) * invArtK - (float)orgX,
                       srcCy + (py - srcCy) * invArtK - (float)orgY, s4);
        float r = s4[1] / 255.0f, g = s4[2] / 255.0f, b = s4[3] / 255.0f;
        const float sa = alphaSrc ? s4[0] / 255.0f : 1.0f;
        float lum = 0.299f * r + 0.587f * g + 0.114f * b;
        r = lum + (r - lum) * satK; g = lum + (g - lum) * satK; b = lum + (b - lum) * satK;
        if (post > 0.004f) {
            r = lerpf(r, std::floor(r * postN + 0.5f) / postN, postMix);
            g = lerpf(g, std::floor(g * postN + 0.5f) / postN, postMix);
            b = lerpf(b, std::floor(b * postN + 0.5f) / postN, postMix);
        }
        if (fade > 0.004f) {
            r = lerpf(r, r * 0.74f + 0.215f, fade);
            g = lerpf(g, g * 0.74f + 0.195f, fade);
            b = lerpf(b, b * 0.70f + 0.150f, fade);
        }
        r = saturate(r); g = saturate(g); b = saturate(b);
        float paper = 1.0f;
        if (P.printStyle == STK_PRINT_HALFTONE && tex > 0.004f) {
            const float u = (tx * htc + ty * hts) * htF * ds, v = (-tx * hts + ty * htc) * htF * ds;
            const float dot = 0.5f + 0.5f * std::cos(u) * std::cos(v);
            lum = 0.299f * r + 0.587f * g + 0.114f * b;
            const float ink = smoothstepf(-0.2f, 0.2f, dot - lum);
            const float k = lerpf(1.0f, lerpf(1.10f, 0.60f, ink), tex);
            r *= k; g *= k; b *= k;
        } else if (P.printStyle == STK_PRINT_GRAIN && tex > 0.004f) {
            const float n1 = vnoise2(tx * 0.9f, ty * 0.9f, seed + 71u);
            const float n2 = vnoise2(tx * 0.07f, ty * 0.55f, seed + 72u);
            const float gr = (n1 - 0.5f) * 0.24f + (n2 - 0.5f) * 0.12f;
            const float k = 1.0f + tex * gr;
            r *= k; g *= k; b *= k;
            paper = 1.0f + tex * gr * 0.45f;
        }
        if (inkE > 0.004f && sd < 0.0f) {
            const float k = 1.0f - 0.5f * inkE * (1.0f - smoothstepf(0.0f, inkW, -sd));
            r *= k; g *= k; b *= k;
        }
        const float br = P.borderCol.r * paper, bg = P.borderCol.g * paper, bb = P.borderCol.b * paper;
        if (stock > 0.004f) {
            r = lerpf(r, r * br, stock); g = lerpf(g, g * bg, stock); b = lerpf(b, b * bb, stock);
        }
        // regions: art | border | outline
        const float tArt = saturate(0.5f - (alphaSrc ? sd - 1.5f * (float)fs : sd)) * sa;
        r = lerpf(br, r, tArt); g = lerpf(bg, g, tArt); b = lerpf(bb, b, tArt);
        if (P.keyline > 0.05f) {
            const float kl = saturate(P.keyline * 0.5f + 0.5f - std::fabs(sd)) * 0.92f;
            r = lerpf(r, 0.07f, kl); g = lerpf(g, 0.07f, kl); b = lerpf(b, 0.09f, kl);
        }
        float lit = 1.0f;          // how much of the lighting the outline ignores
        if (ow > 0.05f) {
            const float tB = saturate(0.5f - (sd - bw));
            r = lerpf(P.outlineCol.r, r, tB); g = lerpf(P.outlineCol.g, g, tB); b = lerpf(P.outlineCol.b, b, tB);
            lit = lerpf(1.0f - saturate(P.outlineGlow * 0.01f), 1.0f, tB);
        }

        // wear
        if (wear > 0.004f && nearE > 0.0f) {
            const float m = saturate((wn + nearE * 0.9f - (1.35f - 0.8f * wear)) * 6.0f);
            const float core = 0.84f + 0.12f * wn;
            r = lerpf(r, core, m); g = lerpf(g, core * 0.98f, m); b = lerpf(b, core * 0.93f, m);
            const float dirt = 1.0f - 0.3f * wear * nearE * wn;
            r *= dirt; g *= dirt; b *= dirt;
        }
        float scratch = 0.0f;
        if (scuff > 0.004f) {
            for (int k = 0; k < 3; ++k) {
                const float ang = hash1(seed + 300u + (uint32_t)k) * kPI;
                const float ca = std::cos(ang), sn = std::sin(ang);
                const float uu = tx * ca + ty * sn, vv = -tx * sn + ty * ca;
                const float sp = 31.0f + 19.0f * (float)k;
                const float row = std::floor(vv / sp);
                const uint32_t id = (uint32_t)(int)row * 131u + (uint32_t)k * 17u + seed;
                if (hash1(id) > scuff * 0.95f) continue;
                const float off = (hash1(id + 5u) - 0.5f) * sp * 0.6f
                                + (vnoise1(uu * 0.012f, id) - 0.5f) * 9.0f;
                const float d = std::fabs(vv - (row + 0.5f) * sp - off);
                const float gate = smoothstepf(0.56f, 0.70f, vnoise1(uu * 0.011f + hash1(id + 9u) * 20.0f, id + 3u));
                scratch = std::max(scratch, saturate((0.9f - d) * ds + 0.5f) * gate);
            }
            const float a = scratch * 0.5f;
            r = lerpf(r, r * 0.6f + 0.36f, a); g = lerpf(g, g * 0.6f + 0.36f, a); b = lerpf(b, b * 0.6f + 0.36f, a);
        }
        if (dustA > 0.004f) {
            const float cs = 29.0f;
            const float cxi = std::floor(tx / cs), cyi = std::floor(ty / cs);
            const uint32_t id = (uint32_t)(int)cxi * 7349u + (uint32_t)(int)cyi * 3571u + seed + 500u;
            if (hash1(id) < dustA * 0.7f) {
                const float rad = 0.6f + 1.5f * hash1(id + 1u);
                const float dx = tx - (cxi + 0.15f + 0.7f * hash1(id + 2u)) * cs;
                const float dy = ty - (cyi + 0.15f + 0.7f * hash1(id + 3u)) * cs;
                const float a = saturate((rad - std::sqrt(dx * dx + dy * dy)) * ds + 0.5f) * 0.8f;
                const float sc = hash1(id + 4u) < 0.7f ? 0.14f : 0.88f;
                r = lerpf(r, sc, a); g = lerpf(g, sc, a); b = lerpf(b, sc * 0.95f, a);
            }
        }

        // surface normal: curl + paper warp + the die-cut lip
        float nx = n0x, ny = n0y, nz = n0z;
        if (warpOn) {
            const float gxw = stkBilinC(WX, px / (float)wg, py / (float)wg);
            const float gyw = stkBilinC(WY, px / (float)wg, py / (float)wg);
            nx -= gxw; ny -= gyw;
        }
        if (lipAmt > 0.004f && e < 0.0f && e > -lipW) {
            const float sl = lipAmt * 0.75f * std::sin(kPI * saturate(-e / lipW));
            nx += gx * sl; ny += gy * sl;
        }
        const float nl = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz);
        nx *= nl; ny *= nl; nz *= nl;
        const float nDotL = nx * L3x + ny * L3y + nz * L3z;
        const float diff = clampf(1.0f + 1.25f * (nDotL - L3z), 0.45f, 1.45f);
        const float dk = lerpf(1.0f, diff, lit);
        r *= dk; g *= dk; b *= dk;

        // laminate reflection
        float vx = camX - (px - pivX), vy = camY - (py - pivY), vz = camZ;
        const float vl = 1.0f / std::sqrt(vx * vx + vy * vy + vz * vz);
        vx *= vl; vy *= vl; vz *= vl;
        const float nv = nx * vx + ny * vy + nz * vz;
        const float rx = 2.0f * nv * nx - vx, ry = 2.0f * nv * ny - vy;
        const float rz = std::max(0.25f, 2.0f * nv * nz - vz);
        const float s = (rx * sca + ry * ssa) / rz;

        if (foilAmt > 0.004f) {
            const float rel = (s - sCentre) / std::max(1.0e-4f, halfRange);
            if (P.finish == STK_FIN_HOLO) {
                float ph = rel * 0.9f * rainbowK + P.time * P.sweepSpeed * 0.6f + P.sheenOffset * 0.01f;
                float spark = 0.0f;
                if (P.foilPattern == STK_FOIL_SMOOTH) {
                    ph += 0.35f * fbm2(tx * 0.006f, ty * 0.006f, seed + 801u);
                } else if (P.foilPattern == STK_FOIL_SHARDS) {
                    // jittered cells, nearest site: each shard is its own little mirror
                    const float cs = 78.0f;
                    const float gxi = std::floor(tx / cs), gyi = std::floor(ty / cs);
                    float best = 1.0e9f; uint32_t bid = 0;
                    for (int oy = -1; oy <= 1; ++oy)
                        for (int ox = -1; ox <= 1; ++ox) {
                            const uint32_t id = (uint32_t)(int)(gxi + ox) * 9281u + (uint32_t)(int)(gyi + oy) * 6113u + seed + 811u;
                            const float qx = (gxi + ox + hash1(id)) * cs - tx;
                            const float qy = (gyi + oy + hash1(id + 1u)) * cs - ty;
                            const float d = qx * qx + qy * qy;
                            if (d < best) { best = d; bid = id; }
                        }
                    ph += hash1(bid + 2u) * 0.38f;
                    spark = 0.6f * smoothstepf(0.8f, 1.0f, std::sin((rel * 3.0f + hash1(bid + 3u) * 6.283f) + P.time * 1.3f));
                } else {
                    const float cs = 5.0f;
                    const uint32_t id = (uint32_t)(int)std::floor(tx / cs) * 9281u + (uint32_t)(int)std::floor(ty / cs) * 6113u + seed + 821u;
                    ph += hash1(id) * 0.5f;
                    spark = smoothstepf(0.9f, 1.0f, std::sin(rel * 9.0f + hash1(id + 1u) * 6.283f + P.time * 2.0f))
                          * (hash1(id + 2u) < 0.35f ? 1.0f : 0.0f);
                }
                float hr, hg, hb;
                stkHue(ph, hr, hg, hb);
                // Foil shows through wherever the ink is thin: fully on the bare
                // stock of the border, partly through light ink, hardly at all
                // through dark ink. A pastel multiply tints light areas and a
                // small screen lifts the darks, so the picture stays readable.
                lum = 0.299f * r + 0.587f * g + 0.114f * b;
                const float a = foilAmt * lerpf(0.42f, 1.0f, smoothstepf(0.25f, 0.95f, lum) * (1.0f - 0.35f * tArt) + 0.0f);
                r = lerpf(r, r * lerpf(1.0f, hr, 0.50f) + 0.13f * hr, a);
                g = lerpf(g, g * lerpf(1.0f, hg, 0.50f) + 0.13f * hg, a);
                b = lerpf(b, b * lerpf(1.0f, hb, 0.50f) + 0.13f * hb, a);
                const float sp2 = spark * a * 0.45f;
                r += sp2; g += sp2; b += sp2;
            } else {
                // chrome: a horizon map, indexed by the reflection and by the
                // artwork's own tone so the picture survives as relief
                lum = 0.299f * r + 0.587f * g + 0.114f * b;
                const float t = fractf(0.5f + rel * 0.42f * rainbowK + (lum - 0.5f) * 0.55f
                                       + P.time * P.sweepSpeed * 0.25f + P.sheenOffset * 0.01f);
                static const RampStop chrome[] = {
                    {0.00f, 0.10f, 0.12f, 0.18f}, {0.22f, 0.52f, 0.58f, 0.68f},
                    {0.45f, 0.97f, 0.98f, 1.00f}, {0.50f, 0.16f, 0.13f, 0.12f},
                    {0.62f, 0.50f, 0.42f, 0.36f}, {0.82f, 0.92f, 0.90f, 0.86f},
                    {1.00f, 0.10f, 0.12f, 0.18f} };
                float c0, c1, c2;
                sampleRamp(chrome, 7, t, c0, c1, c2);
                const float a = foilAmt;
                r = lerpf(r, c0 * lerpf(1.0f, 0.45f + r, 0.62f), a);
                g = lerpf(g, c1 * lerpf(1.0f, 0.45f + g, 0.62f), a);
                b = lerpf(b, c2 * lerpf(1.0f, 0.45f + b, 0.62f), a);
            }
        }
        if (sheenAmt > 0.004f) {
            const float z1 = (s - s0) / (sWid * finishWide);
            const float z2 = (s - s0 - 2.4f * sWid) / (0.32f * sWid * finishWide);
            float gl = std::exp(-z1 * z1) + 0.45f * std::exp(-z2 * z2);
            gl += 0.10f * saturate(0.5f - (s - sCentre) / std::max(1.0e-4f, halfRange) * 0.5f);
            gl = saturate(gl * sheenAmt * (1.0f + 0.9f * scratch)) * lit * 0.9f;
            r = 1.0f - (1.0f - saturate(r)) * (1.0f - gl);
            g = 1.0f - (1.0f - saturate(g)) * (1.0f - gl);
            b = 1.0f - (1.0f - saturate(b)) * (1.0f - gl);
        }
        R = saturate(r); G = saturate(g); B = saturate(b);
        return cov;
    };

    Plane sR, sG, sB, sA, FL;
    sR.init(w, h); sG.init(w, h); sB.init(w, h); sA.init(w, h);
    if (peelOn) FL.init(w, h);
    const int rx0 = std::max(0, bx0 - 2), rx1 = std::min(w - 1, bx1 + 2);
    const int ry0 = std::max(0, by0 - 2), ry1 = std::min(h - 1, by1 + 2);
    // the folded flap can land outside the sticker's own box
    const int px0 = peelOn ? 0 : rx0, px1 = peelOn ? w - 1 : rx1;
    const int py0 = peelOn ? 0 : ry0, py1 = peelOn ? h - 1 : ry1;

#pragma omp parallel for schedule(dynamic, 8)
    for (int y = py0; y <= py1; ++y) {
        const float* sdr = SD.row(y);
        float* oR = sR.row(y); float* oG = sG.row(y); float* oB = sB.row(y); float* oA = sA.row(y);
        float* oF = peelOn ? FL.row(y) : nullptr;
        for (int x = px0; x <= px1; ++x) {
            float r = 0, g = 0, b = 0, c = 0;
            if (!peelOn) {
                if (sdr[x] < edgeW + 4.0f) c = shadeFront((float)x, (float)y, sdr[x], 0, 0, 1, r, g, b);
            } else {
                const float xp = (float)x * pux + (float)y * puy - foldAt;
                if (xp <= 0.0f) {
                    if (sdr[x] < edgeW + 4.0f) c = shadeFront((float)x, (float)y, sdr[x], 0, 0, 1, r, g, b);
                    // the flap, folded flat on top
                    const float k = piR - 2.0f * xp;
                    const float fx = (float)x + k * pux, fy = (float)y + k * puy;
                    if (fx > 0 && fy > 0 && fx < (float)(w - 1) && fy < (float)(h - 1))
                        oF[x] = saturate(0.5f - (stkBilinC(SD, fx, fy) - edgeW));
                } else if (xp < Rc) {
                    const float a = std::asin(xp / Rc);
                    // lower half of the curl: still the printed face, tipping away
                    const float k1 = Rc * a - xp;
                    const float qx = (float)x + k1 * pux, qy = (float)y + k1 * puy;
                    if (qx > 0 && qy > 0 && qx < (float)(w - 1) && qy < (float)(h - 1)) {
                        const float sd = stkBilinC(SD, qx, qy);
                        if (sd < edgeW + 4.0f) {
                            const float sn = std::sin(a), cs = std::cos(a);
                            c = shadeFront(qx, qy, sd, -pux * sn, -puy * sn, cs, r, g, b);
                        }
                    }
                    // upper half: the backing, facing up
                    const float k2 = Rc * (kPI - a) - xp;
                    const float fx = (float)x + k2 * pux, fy = (float)y + k2 * puy;
                    if (fx > 0 && fy > 0 && fx < (float)(w - 1) && fy < (float)(h - 1))
                        oF[x] = saturate(0.5f - (stkBilinC(SD, fx, fy) - edgeW));
                }
            }
            oR[x] = r * c; oG[x] = g * c; oB[x] = b * c; oA[x] = c;
        }
    }

    if (peelOn) {
        // the shadow the flap throws on what is still stuck down, then the flap
        Plane FS = FL;
        blurPlane(FS, Rc * 0.4f + 1.5f * ds);
        const float offX = -Llx * Rc * 0.55f, offY = -Lly * Rc * 0.55f;
        const float pShadow = P.peelShadow * 0.01f;
#pragma omp parallel for schedule(dynamic, 8)
        for (int y = 0; y < h; ++y) {
            float* oR = sR.row(y); float* oG = sG.row(y); float* oB = sB.row(y); float* oA = sA.row(y);
            const float* fl = FL.row(y);
            for (int x = 0; x < w; ++x) {
                if (oA[x] > 0.0f && pShadow > 0.0f) {
                    const float sh = stkBilinC(FS, (float)x - offX, (float)y - offY);
                    // deepest right in the crease
                    const float xp = (float)x * pux + (float)y * puy - foldAt;
                    const float crease = 0.35f * std::exp(-std::fabs(xp) / (Rc * 0.35f + 1.0f)) * (xp <= 0.0f ? 1.0f : 0.0f);
                    const float k = 1.0f - pShadow * saturate(sh * 0.85f + crease * saturate(sh * 3.0f));
                    oR[x] *= k; oG[x] *= k; oB[x] *= k;
                }
                const float fc = fl[x];
                if (fc <= 0.0f) continue;
                const float xp = (float)x * pux + (float)y * puy - foldAt;
                float nx = 0, ny = 0, nz = 1, hgt = 1.0f;      // hgt: 0 at the fold, 1 on top
                if (xp > 0.0f && xp < Rc) {
                    const float a = std::asin(xp / Rc);
                    const float th = kPI - a;
                    nx = pux * std::sin(th); ny = puy * std::sin(th); nz = -std::cos(th);
                    hgt = 0.5f * (1.0f - std::cos(th));
                }
                const float nDotL = nx * L3x + ny * L3y + nz * L3z;
                float shade = clampf(0.95f + 0.60f * (nDotL - L3z), 0.42f, 1.10f);
                shade *= lerpf(0.80f, 1.0f, hgt);
                // a soft specular ridge where the curl turns over
                const float ridge = (xp > 0.0f) ? std::exp(-(xp - Rc * 0.55f) * (xp - Rc * 0.55f) / (Rc * Rc * 0.06f + 1.0f)) * 0.10f : 0.0f;
                const float tn = 1.0f + (vnoise2((float)x * inv * 0.8f, (float)y * inv * 0.8f, seed + 77u) - 0.5f) * 0.05f;
                const float br = saturate(P.backCol.r * shade * tn + ridge);
                const float bg = saturate(P.backCol.g * shade * tn + ridge);
                const float bb = saturate(P.backCol.b * shade * tn + ridge);
                oR[x] = br * fc + oR[x] * (1.0f - fc);
                oG[x] = bg * fc + oG[x] * (1.0f - fc);
                oB[x] = bb * fc + oB[x] * (1.0f - fc);
                oA[x] = fc + oA[x] * (1.0f - fc);
            }
        }
    }

    /* -------------------------------------------------------- 8. shadows */
    const float dropAmt = P.dropShadow * 0.01f, contactAmt = P.contact * 0.01f;
    const bool shadowOn = dropAmt > 0.004f || contactAmt > 0.004f;
    Plane shC, shD;
    if (shadowOn) {
        stkDown(sA, 2, shC);
        shD = shC;
        blurPlane(shC, std::max(0.6f, (2.2f * ds + liftEff * 0.22f) * 0.5f));
        blurPlane(shD, std::max(0.6f, P.shadowSoft * (0.6f + 0.4f * animLift) * 0.5f));
    }
    const float shDist = P.shadowDist * (0.55f + 0.45f * animLift);
    const float dropOX = -Llx * shDist, dropOY = -Lly * shDist;
    const float conOX = -Llx * liftEff * 0.3f, conOY = -Lly * liftEff * 0.3f;

    // neon: light spilling off the outline
    Plane GL;
    const float glowAmt = P.outlineGlow * 0.01f;
    const bool glowOn = glowAmt > 0.004f && ow > 0.05f;
    if (glowOn) {
        Plane ring; ring.init(w, h);
        for (int y = ry0; y <= ry1; ++y) {
            const float* s = SD.row(y); float* o = ring.row(y); const float* a = sA.row(y);
            for (int x = rx0; x <= rx1; ++x)
                o[x] = saturate(0.5f - (s[x] - edgeW)) * saturate(0.5f + (s[x] - bw)) * (a[x] > 0.0f ? 1.0f : 0.0f);
        }
        stkDown(ring, 2, GL);
        Plane wide = GL;
        blurPlane(GL, std::max(1.0f, (ow * 0.9f + 3.0f * ds) * 0.5f));
        blurPlane(wide, std::max(2.0f, (ow * 2.6f + 9.0f * ds) * 0.5f));
        for (size_t i = 0; i < GL.v.size(); ++i) GL.v[i] = GL.v[i] * 0.9f + wide.v[i] * 1.5f;
    }

    /* ------------------------------------------------------ 9. backdrop */
    const int cmp = P.composite;
    const float bdDim = P.bdDim * 0.01f * animAlpha, bdDesat = P.bdDesat * 0.01f * animAlpha;
    const bool bdBlurOn = cmp == STK_CMP_OVER && P.bdBlur >= 0.75f;
    Plane bR, bG, bB, bA;                   // half-res blurred input, premultiplied
    const int sw = src.w, sh = src.h;
    if (bdBlurOn) {
        const int hw = (sw + 1) / 2, hh = (sh + 1) / 2;
        bR.init(hw, hh); bG.init(hw, hh); bB.init(hw, hh); bA.init(hw, hh);
        for (int y = 0; y < hh; ++y)
            for (int x = 0; x < hw; ++x) {
                float r = 0, g = 0, b = 0, a = 0; int n = 0;
                for (int yy = y * 2; yy < std::min(sh, y * 2 + 2); ++yy) {
                    const PF_Pixel* sp = src.row(yy);
                    for (int xx = x * 2; xx < std::min(sw, x * 2 + 2); ++xx) {
                        const float al = sp[xx].alpha / 255.0f;
                        r += sp[xx].red * al; g += sp[xx].green * al; b += sp[xx].blue * al; a += al; ++n;
                    }
                }
                const float k = 1.0f / (255.0f * (float)n);
                bR.at(x, y) = r * k; bG.at(x, y) = g * k; bB.at(x, y) = b * k; bA.at(x, y) = a / (float)n;
            }
        const float sg = P.bdBlur * 0.5f;
        blurPlane(bR, sg); blurPlane(bG, sg); blurPlane(bB, sg); blurPlane(bA, sg);
    }
    // Lift Subject Out: paint the hole the subject left with what surrounds it
    // (normalised convolution, coarse to wide), so the sticker reads as taken
    // FROM the picture instead of sitting on a copy of itself.
    const bool liftOut = cmp == STK_CMP_OVER && P.liftOut && !wholeFrame;
    Plane fR, fG, fB;
    const int fg = 8;
    if (liftOut && !alphaSrc) {
        const int qw = (sw + fg - 1) / fg, qh = (sh + fg - 1) / fg;
        Plane wt; wt.init(qw, qh);
        fR.init(qw, qh); fG.init(qw, qh); fB.init(qw, qh);
        for (int y = 0; y < qh; ++y)
            for (int x = 0; x < qw; ++x) {
                const int cx = std::min(sw - 1, x * fg + fg / 2), cy = std::min(sh - 1, y * fg + fg / 2);
                const int bx = std::min(w - 1, std::max(0, cx + orgX)), by = std::min(h - 1, std::max(0, cy + orgY));
                const float known = smoothstepf(6.0f * ds, 12.0f * ds, SD.at(bx, by));
                float r = 0, g = 0, b = 0; int n = 0;
                for (int yy = y * fg; yy < std::min(sh, y * fg + fg); yy += 2) {
                    const PF_Pixel* sp = src.row(yy);
                    for (int xx = x * fg; xx < std::min(sw, x * fg + fg); xx += 2) {
                        r += sp[xx].red; g += sp[xx].green; b += sp[xx].blue; ++n;
                    }
                }
                const float k = known / (255.0f * (float)std::max(1, n));
                fR.at(x, y) = r * k; fG.at(x, y) = g * k; fB.at(x, y) = b * k; wt.at(x, y) = known;
            }
        float sg = 1.5f;
        for (int it = 0; it < 6; ++it, sg *= 2.0f) {
            Plane tr = fR, tg = fG, tb = fB, tw = wt;
            blurPlane(tr, sg); blurPlane(tg, sg); blurPlane(tb, sg); blurPlane(tw, sg);
            bool left = false;
            for (size_t i = 0; i < wt.v.size(); ++i) {
                const float wv = wt.v[i];
                if (wv >= 0.999f) continue;
                if (tw.v[i] > 0.02f) {
                    const float add = (1.0f - wv);
                    const float k = add / tw.v[i];
                    fR.v[i] += tr.v[i] * k; fG.v[i] += tg.v[i] * k; fB.v[i] += tb.v[i] * k;
                    wt.v[i] = 1.0f;
                } else left = true;
            }
            if (!left) break;
        }
        blurPlane(fR, 1.2f); blurPlane(fG, 1.2f); blurPlane(fB, 1.2f);
    }

    /* ------------------------------------------------- 10. sticker sheet */
    const bool sheetOn = P.sheetOn != 0 && cmp != STK_CMP_MASK;
    Plane mR, mG, mB, mA, mS;
    int mN = 1; float mScale = 1.0f, cellW = 1, cellH = 1, mCx = 0, mCy = 0;
    const float copyK = clampf(P.copySize * 0.01f, 0.04f, 1.0f);
    if (sheetOn) {
        mN = std::max(1, std::min(8, (int)(1.0f / copyK + 0.5f)));
        // crop to the sticker's box first: the copies never need more
        const int cx0 = std::max(0, bx0 - 4), cy0 = std::max(0, by0 - 4);
        const int cx1 = std::min(w - 1, bx1 + 4), cy1 = std::min(h - 1, by1 + 4);
        const int cwid = cx1 - cx0 + 1, chgt = cy1 - cy0 + 1;
        Plane t[4];
        const Plane* srcs[4] = { &sR, &sG, &sB, &sA };
        Plane* outs[4] = { &mR, &mG, &mB, &mA };
        for (int c = 0; c < 4; ++c) {
            t[c].init(cwid, chgt);
            for (int y = 0; y < chgt; ++y)
                std::memcpy(t[c].row(y), srcs[c]->row(cy0 + y) + cx0, sizeof(float) * (size_t)cwid);
            stkDown(t[c], mN, *outs[c]);
            const float soft = P.farSoft / (copyK * (float)mN);
            if (soft >= 0.5f) blurPlane(*outs[c], soft);
        }
        mS = mA;
        blurPlane(mS, std::max(1.0f, 5.0f * ds / (copyK * (float)mN)));
        mScale = 1.0f / (copyK * (float)mN);         // far-plane px -> mini px
        mCx = (pivX - (float)cx0) / (float)mN; mCy = (pivY - (float)cy0) / (float)mN;
        const float sp = std::max(0.6f, P.spacing * 0.01f);
        cellW = std::max(8.0f, bbW * copyK * sp); cellH = std::max(8.0f, bbH * copyK * sp);
    }
    const float sheetFade = P.sheetFade * 0.01f, sheetPaper = P.sheetPaper * 0.01f * animAlpha;
    const float copyRot = P.copyRot * kPI / 180.0f;
    const float driftX = P.time * P.drift, driftY = P.time * P.drift * 0.35f;

    /* ---------------------------------------------------- 11. near dust */
    Plane DN;
    const int nDust = (cmp == STK_CMP_MASK) ? 0 : (int)(P.nearDust * 0.8f + 0.5f);
    if (nDust > 0) {
        DN.init(w, h);
        const float zNear = -0.38f * cam.dist;
        for (int i = 0; i < nDust; ++i) {
            const uint32_t id = seed + 9000u + (uint32_t)i * 2654435761u;
            const float h1 = hash1(id), h2 = hash1(id + 1u), h3 = hash1(id + 2u), h4 = hash1(id + 3u);
            const float spanX = (float)w * 1.3f, spanY = (float)h * 1.3f;
            float x = h1 * spanX + P.time * (5.0f + 12.0f * h3) * ds * (h4 < 0.5f ? -1.0f : 1.0f)
                    + std::sin(P.time * 0.5f + h2 * 6.283f) * 14.0f * ds;
            float y = h2 * spanY - P.time * (3.0f + 7.0f * h4) * ds
                    + std::cos(P.time * 0.4f + h1 * 6.283f) * 10.0f * ds;
            x = x - std::floor(x / spanX) * spanX - (float)w * 0.15f;
            y = y - std::floor(y / spanY) * spanY - (float)h * 0.15f;
            const float z = zNear * (0.35f + 0.65f * h3);
            float k = 1.0f;
            const V3 wp = g3Anchor(cam, x, y, z, &k);
            const P3 sp = g3Project(cam, wp);
            if (!sp.ok) continue;
            // nearer = bigger and softer: these are out of focus
            const float rad = (2.5f + 5.0f * h4) * ds * (1.0f + 1.8f * (0.35f + 0.65f * h3)) * sp.scale * k;
            const float al = (0.07f + 0.11f * h1) * animAlpha;
            const int xa = std::max(0, (int)std::floor(sp.x - rad - 1)), xb = std::min(w - 1, (int)std::ceil(sp.x + rad + 1));
            const int ya = std::max(0, (int)std::floor(sp.y - rad - 1)), yb = std::min(h - 1, (int)std::ceil(sp.y + rad + 1));
            const float ir2 = 1.0f / (rad * rad);
            for (int yy = ya; yy <= yb; ++yy) {
                float* dr = DN.row(yy);
                for (int xx = xa; xx <= xb; ++xx) {
                    const float dx = (float)xx - sp.x, dy = (float)yy - sp.y;
                    const float d2 = (dx * dx + dy * dy) * ir2;
                    if (d2 >= 1.0f) continue;
                    const float c = smoothstepf(1.0f, 0.15f, d2) * al;
                    dr[xx] = 1.0f - (1.0f - dr[xx]) * (1.0f - c);
                }
            }
        }
    }

    /* ---------------------------------------------------- 12. composite */
    const float opac = saturate(P.opacity * 0.01f);
    const float shR = P.shadowCol.r, shG = P.shadowCol.g, shB = P.shadowCol.b;
    const float holeA = 2.0f * ds, holeB = 10.0f * ds;

#pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < h; ++y) {
        PF_Pixel* dp = dst.row(y);
        const int sy = y - orgY;
        const PF_Pixel* sp = (sy >= 0 && sy < sh) ? src.row(sy) : nullptr;
        const float* sdr = SD.row(y);
        const float* dn = nDust > 0 ? DN.row(y) : nullptr;
        for (int x = 0; x < w; ++x) {
            const int sx = x - orgX;
            const bool inSrc = sp && sx >= 0 && sx < sw;
            float ia = 0, ir = 0, ig = 0, ib = 0;                 // input, premultiplied
            if (inSrc) {
                ia = sp[sx].alpha / 255.0f;
                ir = sp[sx].red / 255.0f * ia; ig = sp[sx].green / 255.0f * ia; ib = sp[sx].blue / 255.0f * ia;
            }

            if (cmp == STK_CMP_MASK) {
                const float m = saturate(0.5f - sdr[x]);
                const float bdr = saturate(0.5f - (sdr[x] - edgeW));
                const float v = std::max(m, bdr * 0.42f);
                dp[x].alpha = 255; dp[x].red = to8(v); dp[x].green = to8(v); dp[x].blue = to8(lerpf(v, 0.55f, bdr * (1.0f - m) * 0.3f));
                continue;
            }

            // backdrop
            float r = 0, g = 0, b = 0, a = 0;
            if (cmp == STK_CMP_OVER) {
                r = ir; g = ig; b = ib; a = ia;
                if (inSrc) {
                    if (bdBlurOn) {
                        float o[4];
                        stkBilin4(bR, bG, bB, bA, ((float)sx + 0.5f) * 0.5f - 0.5f, ((float)sy + 0.5f) * 0.5f - 0.5f, o);
                        // stkBilin4 is zero outside; at the very edge fall back to the sharp pixel
                        if (sx >= 1 && sy >= 1 && sx < sw - 2 && sy < sh - 2) {
                            r = lerpf(r, o[0], animAlpha); g = lerpf(g, o[1], animAlpha);
                            b = lerpf(b, o[2], animAlpha); a = lerpf(a, o[3], animAlpha);
                        }
                    }
                    if (liftOut) {
                        const float hole = (1.0f - smoothstepf(holeA, holeB, sdr[x])) * animAlpha;
                        if (hole > 0.0f) {
                            if (alphaSrc) { const float k = 1.0f - hole; r *= k; g *= k; b *= k; a *= k; }
                            else {
                                const float qx = ((float)sx + 0.5f) / (float)fg - 0.5f, qy = ((float)sy + 0.5f) / (float)fg - 0.5f;
                                r = lerpf(r, stkBilinC(fR, qx, qy) * a, hole);
                                g = lerpf(g, stkBilinC(fG, qx, qy) * a, hole);
                                b = lerpf(b, stkBilinC(fB, qx, qy) * a, hole);
                            }
                        }
                    }
                    const float l = 0.299f * r + 0.587f * g + 0.114f * b;
                    const float k = 1.0f - bdDim;
                    r = lerpf(r, l, bdDesat) * k; g = lerpf(g, l, bdDesat) * k; b = lerpf(b, l, bdDesat) * k;
                }
            } else if (cmp == STK_CMP_SURFACE) {
                const float tn = 1.0f + (vnoise2((float)x * inv * 0.5f, (float)y * inv * 0.5f, seed + 5u) - 0.5f) * 0.05f;
                r = saturate(P.surfaceCol.r * tn); g = saturate(P.surfaceCol.g * tn); b = saturate(P.surfaceCol.b * tn); a = 1.0f;
                r = lerpf(ir, r, animAlpha); g = lerpf(ig, g, animAlpha); b = lerpf(ib, b, animAlpha); a = lerpf(ia, a, animAlpha);
            }

            const float fxp = (float)x, fyp = (float)y;

            // far: the sheet of copies
            if (sheetOn) {
                float fa2, fb2;
                if (mapFar.at(fxp, fyp, fa2, fb2)) {
                    if (sheetPaper > 0.0f) {
                        r = lerpf(r, P.sheetCol.r, sheetPaper); g = lerpf(g, P.sheetCol.g, sheetPaper);
                        b = lerpf(b, P.sheetCol.b, sheetPaper); a = lerpf(a, 1.0f, sheetPaper);
                    }
                    float u = fa2 + driftX, v = fb2 + driftY;
                    const float row = std::floor(v / cellH);
                    if (((int)row) & 1) u += cellW * 0.5f;
                    const float col = std::floor(u / cellW);
                    const float lx = u - (col + 0.5f) * cellW, ly = v - (row + 0.5f) * cellH;
                    const uint32_t id = (uint32_t)(int)col * 7331u + (uint32_t)(int)row * 1877u + seed + 4000u;
                    const float ang = (hash1(id) - 0.5f) * 2.0f * copyRot;
                    const float ca = std::cos(ang), sn = std::sin(ang);
                    const float qx = (lx * ca + ly * sn) * mScale + mCx, qy = (-lx * sn + ly * ca) * mScale + mCy;
                    const float shadow = stkBilin0(mS, qx + lcx * 4.0f * ds * mScale, qy + lcy * 4.0f * ds * mScale)
                                       * 0.38f * animAlpha;
                    r = lerpf(r, shR * a, shadow); g = lerpf(g, shG * a, shadow); b = lerpf(b, shB * a, shadow);
                    float o[4];
                    stkBilin4(mR, mG, mB, mA, qx, qy, o);
                    if (o[3] > 0.0f) {
                        const float ca2 = o[3] * animAlpha;
                        float cr2 = o[0], cg2 = o[1], cb2 = o[2];       // premultiplied by o[3]
                        cr2 = lerpf(cr2, P.sheetCol.r * o[3], sheetFade);
                        cg2 = lerpf(cg2, P.sheetCol.g * o[3], sheetFade);
                        cb2 = lerpf(cb2, P.sheetCol.b * o[3], sheetFade);
                        r = cr2 * animAlpha + r * (1.0f - ca2); g = cg2 * animAlpha + g * (1.0f - ca2);
                        b = cb2 * animAlpha + b * (1.0f - ca2); a = ca2 + a * (1.0f - ca2);
                    }
                }
            }

            // mid: shadow on the surface, then the sticker
            float la2, lb2;
            if (shadowOn && mapSh.at(fxp, fyp, la2, lb2)) {
                const float qx = pivX + la2, qy = pivY + lb2;
                const float c1 = stkBilin0(shC, (qx - conOX + 0.5f) * 0.5f - 0.5f, (qy - conOY + 0.5f) * 0.5f - 0.5f);
                const float d1 = stkBilin0(shD, (qx - dropOX + 0.5f) * 0.5f - 0.5f, (qy - dropOY + 0.5f) * 0.5f - 0.5f);
                const float sa2 = (1.0f - (1.0f - contactAmt * c1) * (1.0f - dropAmt * d1)) * animAlpha;
                if (sa2 > 0.0f) {
                    if (cmp == STK_CMP_ONLY) {
                        r = shR * sa2 + r * (1.0f - sa2); g = shG * sa2 + g * (1.0f - sa2);
                        b = shB * sa2 + b * (1.0f - sa2); a = sa2 + a * (1.0f - sa2);
                    } else {
                        r = lerpf(r, shR * a, sa2); g = lerpf(g, shG * a, sa2); b = lerpf(b, shB * a, sa2);
                    }
                }
            }
            if (mapSt.at(fxp, fyp, la2, lb2)) {
                float qx = pivX + la2, qy = pivY + lb2;
                if (warpOn && qx > 0 && qy > 0 && qx < (float)w && qy < (float)h) {
                    // the warped sheet stands off its plane: one-step parallax
                    const float hgt = stkBilinC(WH, qx / (float)wg, qy / (float)wg);
                    qx -= ((camLx - la2) / std::max(50.0f, camLz) - (restX - la2) / realRestZ) * hgt;
                    qy -= ((camLy - lb2) / std::max(50.0f, camLz) - (restY - lb2) / realRestZ) * hgt;
                }
                if (glowOn) {
                    const float gl = stkBilin0(GL, (qx + 0.5f) * 0.5f - 0.5f, (qy + 0.5f) * 0.5f - 0.5f) * glowAmt * animAlpha;
                    if (gl > 0.0f) {
                        r += P.outlineCol.r * gl; g += P.outlineCol.g * gl; b += P.outlineCol.b * gl;
                        a = 1.0f - (1.0f - a) * (1.0f - saturate(gl));
                    }
                }
                float o[4];
                stkBilin4(sR, sG, sB, sA, qx, qy, o);
                if (o[3] > 0.0f) {
                    const float k = 1.0f - o[3] * animAlpha;
                    r = o[0] * animAlpha + r * k; g = o[1] * animAlpha + g * k;
                    b = o[2] * animAlpha + b * k; a = o[3] * animAlpha + a * k;
                }
            }

            // near: out-of-focus dust between the lens and the sticker
            if (dn && dn[x] > 0.0f) {
                const float c = dn[x];
                r = 0.97f * c + r * (1.0f - c); g = 0.95f * c + g * (1.0f - c);
                b = 0.90f * c + b * (1.0f - c); a = c + a * (1.0f - c);
            }

            if (opac < 1.0f) {
                r = lerpf(ir, r, opac); g = lerpf(ig, g, opac); b = lerpf(ib, b, opac); a = lerpf(ia, a, opac);
            }
            a = saturate(a);
            const float ua = a > 0.001f ? 1.0f / a : 0.0f;
            dp[x].alpha = to8(a);
            dp[x].red = to8(r * ua); dp[x].green = to8(g * ua); dp[x].blue = to8(b * ua);
        }
    }
}

} // namespace ztfx

#endif // ZTFX_STICKERCUTOUT_H
