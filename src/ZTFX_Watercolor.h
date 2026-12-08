/*
 * ZTFX_Watercolor.h - the whole of ZT Watercolor: parameters, presets, renderer.
 *
 * The picture is rebuilt the way a watercolour is painted, as layers of
 * transparent pigment on a sheet of paper, instead of being blurred and having a
 * texture laid over it. Everything is worked in ABSORBANCE (optical density,
 * A = -ln(colour)), so glazes add and the final colour is paper * exp(-A):
 * overlapping washes darken and saturate like real pigment, and every "more
 * pigment here" effect below is a multiplier on that density rather than an RGB
 * tweak (Beer-Lambert; the absorption half of Kubelka-Munk, which is what
 * Curtis et al. 1997 use for glazing, and the same idea as the pigment density
 * modification of Bousseau et al. 2006).
 *
 * Passes, in painting order:
 *   pencil      optional underdrawing, taken from the unwobbled image so the
 *               washes never quite register with it
 *   underwash   a pale wet-in-wet first wash: the abstracted picture heavily
 *               diffused and dragged down the tilt of the board
 *   glaze       the flat washes: morphological closing (removes source line
 *               art), an a-trous bilateral cascade, tonal steps; wobbled by a
 *               low-frequency hand field; bled wet-in-wet in chosen tones
 *   darks       the density above a threshold is a separate, later glaze with
 *               its own shapes, so it gets its own dried rim
 *   details     ink line, dry brush, splatter, salt
 * and on each wash: edge darkening (a relative difference-of-gaussians rim, as
 * pigment migrates to the drying boundary), gaps/overlaps where washes meet,
 * turbulent density, cauliflower blooms, granulation into the valleys of the
 * paper height field weighted by which pigments are present, dry brush skipping
 * over the paper tooth, and reserved paper white.
 *
 * Work is done on a "wash grid" of at most ~640 rows and resampled for the last
 * full-resolution pass, where the paper lives. All sizes are in pixels of a
 * 1080-row frame and scale with the layer height, which makes them follow AE's
 * downsample factor automatically and keeps the look the same in a 960x540
 * browser preview and a 4K comp.
 *
 * Deterministic and stateless: a pure function of (input frame, params, seed,
 * boil step). No file I/O, no threads required, portable C++17.
 */

#pragma once
#ifndef ZTFX_WATERCOLOR_H
#define ZTFX_WATERCOLOR_H

#include "ZTFX_Common.h"
#include "ZTFX_RenderRows.h"

namespace ztfx {

enum { WC_PLAY_PROGRESS = 1, WC_PLAY_AUTO, WC_PLAY_LOOP };
enum { WC_COL_FULL = 1, WC_COL_LIMITED, WC_COL_MONO };
enum { WC_LINE_NONE = 1, WC_LINE_PENCIL, WC_LINE_INK, WC_LINE_BOTH };
enum { WC_PAPER_COLD = 1, WC_PAPER_HOT, WC_PAPER_ROUGH };
enum { WC_RANGE_ALL = 1, WC_RANGE_DARKS, WC_RANGE_MIDS, WC_RANGE_LIGHTS };
enum { WC_CMP_PAPER = 1, WC_CMP_PAINT };

enum {
    WC_PRE_LOOSE = 1, WC_PRE_TIGHT, WC_PRE_INKWASH, WC_PRE_GRANULATING,
    WC_PRE_WETINWET, WC_PRE_STORYBOOK, WC_PRE_SUMI, WC_PRE_BACKGROUND,
    WC_PRE_SALT, WC_PRE_SKETCHBOOK, WC_PRE_COUNT = WC_PRE_SKETCHBOOK
};

/* Every value is in the units the user sees (percent, pixels at 1080 rows,
 * degrees) so the plugin's slider defaults, the presets and the preview all
 * read from one table. */
struct WatercolorParams {
    // ---- painting
    int   playMode   = WC_PLAY_PROGRESS;
    float progress   = 100.0f;   // %
    float duration   = 4.0f;     // s, Auto modes
    float time       = 0.0f;     // s
    float dry        = 85.0f;    // % : 0 wet, 100 bone dry
    float scale      = 100.0f;   // % : size of every mark relative to the sheet
    float brushSize  = 110.0f;   // px: stroke width of the paint-on

    // ---- washes
    float simplify    = 52.0f;
    float detail      = 30.0f;
    float tonalSteps  = 6.0f;
    float stepSoft    = 40.0f;
    float lineRemoval = 4.0f;    // px
    float wobble      = 5.0f;    // px
    float wobbleSize  = 70.0f;   // px
    float underwash   = 35.0f;
    float underSpread = 26.0f;   // px
    float darksStart  = 55.0f;
    float darksDepth  = 100.0f;

    // ---- pigment
    int   colourMode = WC_COL_FULL;
    float pigA[3]  = { 0.13f, 0.36f, 0.66f };   // a granulating blue
    float pigB[3]  = { 0.60f, 0.27f, 0.14f };   // a burnt earth
    float pigC[3]  = { 0.93f, 0.72f, 0.22f };   // a warm yellow
    float mono[3]  = { 0.13f, 0.12f, 0.13f };   // ink black
    float load     = 95.0f;
    float chroma   = 115.0f;
    float maxDark  = 85.0f;

    // ---- edge darkening
    float edgeDark      = 75.0f;
    float edgeWidth     = 4.0f;   // px
    float interiorLight = 12.0f;
    float gapOverlap    = 15.0f;  // + gaps of bare paper, - overlaps

    // ---- granulation
    float gran      = 45.0f;
    float grainSize = 100.0f;
    float granA     = 100.0f;
    float granB     = 80.0f;
    float granC     = 25.0f;
    float floc      = 35.0f;

    // ---- flow and blooms
    float turb          = 40.0f;
    float turbSize      = 160.0f;  // px
    float blooms        = 6.0f;
    float bloomSize     = 120.0f;  // px
    float bloomStrength = 45.0f;
    float bloomCrinkle  = 60.0f;

    // ---- wet in wet
    float bleed      = 40.0f;
    float bleedDist  = 14.0f;      // px
    int   bleedRange = WC_RANGE_DARKS;
    float feather    = 50.0f;
    float tiltAngle  = 180.0f;     // deg, AE convention (0 = up); the LOW side
    float tiltPull   = 30.0f;

    // ---- dry brush
    float dryBrush   = 20.0f;
    float dryRange   = 62.0f;      // % luminance above which strokes break up
    float streak     = 40.0f;
    float brushAngle = 100.0f;     // deg

    // ---- paper white
    float reserve     = 90.0f;     // % luminance left as bare paper (100 = off)
    float liftSoft    = 35.0f;
    float margin      = 3.5f;      // % of height left unpainted round the sheet
    float marginRough = 60.0f;

    // ---- line work
    int   lineMode = WC_LINE_PENCIL;
    float inkCol[3]    = { 0.15f, 0.125f, 0.118f };
    float pencilCol[3] = { 0.37f, 0.36f, 0.385f };
    float lineStrength = 60.0f;
    float lineWeight   = 2.0f;     // px
    float lineSens     = 50.0f;
    float pencilTooth  = 60.0f;

    // ---- splatter and salt
    float splatter      = 14.0f;   // drops
    float splatSize     = 14.0f;   // px
    float splatCol[3]   = { 0.275f, 0.33f, 0.47f };
    float splatStrength = 55.0f;
    float salt          = 0.0f;
    float saltSize      = 7.0f;    // px

    // ---- paper
    int   paper = WC_PAPER_COLD;
    float paperCol[3] = { 0.980f, 0.965f, 0.925f };
    float tooth       = 50.0f;
    float toothSize   = 100.0f;
    float relief      = 35.0f;
    float lightAngle  = 315.0f;    // deg
    float buckle      = 20.0f;
    float buckleSize  = 420.0f;    // px
    float deckle      = 0.0f;
    float deckleRough = 60.0f;

    // ---- boil
    int   boilStep    = 0;         // held-frame index; 0 and constant = no boil
    float boilAmount  = 35.0f;
    bool  paperBoils  = false;

    int      composite = WC_CMP_PAPER;
    float    origMix   = 0.0f;
    uint32_t seed      = 7u;
};

/* A preset is a full set of look values. Preset 1 IS the defaults above, so a
 * fresh instance and "Loose Wash" are the same picture. The plugin then scales
 * each preset value by where the user has put the matching slider relative to
 * its default (wcApply), so a preset is a starting point, not a lock. */
inline WatercolorParams wcPreset(int preset) {
    WatercolorParams P;
    switch (preset) {
    default:
    case WC_PRE_LOOSE: break;
    case WC_PRE_TIGHT:                      // tight illustration
        P.simplify = 38; P.detail = 55; P.tonalSteps = 9; P.stepSoft = 30;
        P.lineRemoval = 3; P.wobble = 1.5f; P.underwash = 18; P.underSpread = 12;
        P.edgeDark = 75; P.edgeWidth = 3; P.gapOverlap = 5; P.gran = 22;
        P.turb = 18; P.blooms = 1; P.bloomStrength = 25; P.bleed = 8;
        P.dryBrush = 10; P.reserve = 93; P.lineMode = WC_LINE_BOTH;
        P.lineStrength = 62; P.lineWeight = 1.6f; P.lineSens = 60;
        P.splatter = 0; P.paper = WC_PAPER_HOT; P.tooth = 35; P.buckle = 8;
        P.margin = 2; P.boilAmount = 20; P.load = 96; P.chroma = 120;
        break;
    case WC_PRE_INKWASH:                    // ink and wash
        P.simplify = 80; P.detail = 8; P.tonalSteps = 4; P.stepSoft = 55;
        P.wobble = 8; P.underwash = 55; P.underSpread = 34; P.load = 62;
        P.chroma = 95; P.maxDark = 60; P.edgeDark = 45; P.gapOverlap = 30;
        P.bleed = 30; P.dryBrush = 20; P.reserve = 82; P.liftSoft = 50;
        P.lineMode = WC_LINE_INK; P.lineStrength = 100; P.lineWeight = 2.6f;
        P.lineSens = 58; P.splatter = 6; P.blooms = 4; P.gran = 30;
        break;
    case WC_PRE_GRANULATING:                // granulating landscape
        P.colourMode = WC_COL_LIMITED; P.simplify = 78; P.detail = 10;
        P.tonalSteps = 5; P.lineRemoval = 6; P.wobble = 7; P.underwash = 42;
        P.gran = 100; P.grainSize = 125; P.floc = 60; P.paper = WC_PAPER_ROUGH;
        P.tooth = 70; P.relief = 45; P.turb = 55; P.blooms = 9;
        P.bloomStrength = 55; P.dryBrush = 60; P.dryRange = 52; P.streak = 70;
        P.lineMode = WC_LINE_NONE; P.splatter = 8; P.edgeDark = 55;
        P.bleed = 45; P.chroma = 105; P.load = 95;
        break;
    case WC_PRE_WETINWET:                   // wet in wet
        P.dry = 35; P.simplify = 88; P.detail = 0; P.tonalSteps = 4;
        P.stepSoft = 80; P.lineRemoval = 7; P.wobble = 9; P.underwash = 60;
        P.underSpread = 46; P.bleed = 95; P.bleedDist = 26;
        P.bleedRange = WC_RANGE_ALL; P.feather = 80; P.tiltPull = 60;
        P.edgeDark = 25; P.gapOverlap = -15; P.blooms = 14; P.bloomSize = 170;
        P.bloomStrength = 70; P.bloomCrinkle = 75; P.turb = 65; P.dryBrush = 0;
        P.lineMode = WC_LINE_NONE; P.splatter = 4; P.gran = 35; P.chroma = 125;
        P.buckle = 40; P.liftSoft = 70;
        break;
    case WC_PRE_STORYBOOK:                  // storybook
        P.simplify = 60; P.detail = 30; P.tonalSteps = 5; P.stepSoft = 50;
        P.wobble = 4; P.underwash = 40; P.load = 78; P.chroma = 135;
        P.maxDark = 68; P.edgeDark = 50; P.gapOverlap = 25; P.gran = 30;
        P.blooms = 3; P.bleed = 25; P.dryBrush = 30; P.reserve = 86;
        P.lineMode = WC_LINE_PENCIL; P.lineStrength = 85; P.lineWeight = 2.4f;
        P.lineSens = 62; P.pencilTooth = 80; P.margin = 7; P.marginRough = 90;
        P.splatter = 10; P.tooth = 60; P.boilAmount = 50;
        break;
    case WC_PRE_SUMI:                       // monochrome sumi-style wash
        P.colourMode = WC_COL_MONO; P.simplify = 85; P.detail = 5;
        P.tonalSteps = 4; P.stepSoft = 65; P.lineRemoval = 5; P.wobble = 7;
        P.underwash = 50; P.underSpread = 40; P.load = 100; P.maxDark = 100;
        P.darksStart = 45; P.darksDepth = 120; P.edgeDark = 40;
        P.gapOverlap = 0; P.bleed = 80; P.bleedDist = 22; P.feather = 85;
        P.bleedRange = WC_RANGE_DARKS; P.tiltPull = 20; P.dryBrush = 75;
        P.dryRange = 48; P.streak = 85; P.reserve = 78; P.liftSoft = 55;
        P.lineMode = WC_LINE_INK; P.lineStrength = 55; P.lineWeight = 3.0f;
        P.lineSens = 35; P.splatter = 5; P.blooms = 5; P.gran = 25;
        P.paper = WC_PAPER_ROUGH; P.tooth = 45; P.margin = 0; P.dry = 75;
        break;
    case WC_PRE_BACKGROUND:                 // background art
        P.simplify = 45; P.detail = 45; P.tonalSteps = 10; P.stepSoft = 70;
        P.lineRemoval = 5; P.wobble = 2; P.underwash = 28; P.underSpread = 18;
        P.load = 108; P.chroma = 118; P.maxDark = 92; P.edgeDark = 35;
        P.edgeWidth = 4; P.gapOverlap = 0; P.gran = 35; P.turb = 30;
        P.blooms = 3; P.bloomStrength = 30; P.bleed = 22; P.dryBrush = 28;
        P.reserve = 96; P.lineMode = WC_LINE_NONE; P.splatter = 0;
        P.paper = WC_PAPER_COLD; P.tooth = 40; P.margin = 0; P.buckle = 10;
        P.boilAmount = 12;
        break;
    case WC_PRE_SALT:                       // salt and splatter
        P.simplify = 80; P.detail = 5; P.tonalSteps = 4; P.wobble = 8;
        P.underwash = 45; P.load = 105; P.chroma = 130; P.reserve = 94;
        P.salt = 70; P.saltSize = 8; P.splatter = 60; P.splatSize = 11;
        P.splatStrength = 75; P.blooms = 10; P.bloomStrength = 60;
        P.turb = 60; P.gran = 60; P.bleed = 60; P.bleedRange = WC_RANGE_ALL;
        P.lineMode = WC_LINE_NONE; P.dryBrush = 15; P.edgeDark = 55;
        break;
    case WC_PRE_SKETCHBOOK:                 // travel sketchbook: line first
        P.simplify = 72; P.detail = 10; P.tonalSteps = 4; P.wobble = 9;
        P.wobbleSize = 55; P.underwash = 30; P.load = 70; P.chroma = 110;
        P.maxDark = 62; P.reserve = 72; P.liftSoft = 60; P.gapOverlap = 45;
        P.edgeDark = 70; P.dryBrush = 50; P.lineMode = WC_LINE_BOTH;
        P.lineStrength = 90; P.lineWeight = 2.0f; P.lineSens = 70;
        P.margin = 9; P.marginRough = 100; P.splatter = 18; P.blooms = 4;
        P.paper = WC_PAPER_COLD; P.tooth = 65; P.deckle = 35;
        break;
    }
    return P;
}

/* A slider acts on top of the preset: at its default it leaves the preset value
 * alone, above or below it scales (or, where there is nothing to scale, adds). */
inline float wcApply(float presetVal, float user, float def) {
    if (def > 1e-4f && presetVal > 1e-4f) return presetVal * user / def;
    return presetVal + (user - def);
}

// ------------------------------------------------------------- helpers ----

inline float wcSample(const Plane& p, float fx, float fy) {
    fx = clampf(fx, 0.0f, (float)(p.w - 1));
    fy = clampf(fy, 0.0f, (float)(p.h - 1));
    const int x0 = (int)fx, y0 = (int)fy;
    const int x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
    const float tx = fx - x0, ty = fy - y0;
    const float* r0 = p.row(y0);
    const float* r1 = p.row(y1);
    return lerpf(lerpf(r0[x0], r0[x1], tx), lerpf(r1[x0], r1[x1], tx), ty);
}

/* Gaussian for ANY sigma. blurPlane's smallest box is already sigma ~1.4, which
 * is far too wide for a line detector on a 480-row plate, so small sigmas are
 * built from 3-tap binomial passes instead. */
inline void wcBlur(Plane& p, float sigma) {
    if (sigma <= 0.05f || p.w < 2 || p.h < 2) return;
    if (sigma >= 1.6f) { blurPlane(p, sigma); return; }
    const float var = sigma * sigma;
    const int passes = std::max(1, (int)std::ceil(var / 0.5f));
    const float a = var / (2.0f * passes), c = 1.0f - 2.0f * a;
    std::vector<float> tmp((size_t)std::max(p.w, p.h));
    for (int k = 0; k < passes; ++k) {
        for (int y = 0; y < p.h; ++y) {
            float* r = p.row(y);
            std::memcpy(tmp.data(), r, sizeof(float) * p.w);
            for (int x = 0; x < p.w; ++x)
                r[x] = c * tmp[x] + a * (tmp[std::max(x - 1, 0)] + tmp[std::min(x + 1, p.w - 1)]);
        }
        // vertical, three rows at a time (in place needs the previous row kept)
        std::vector<float> prev(p.row(0), p.row(0) + p.w), cur((size_t)p.w);
        for (int y = 0; y < p.h; ++y) {
            float* r = p.row(y);
            const float* dn = p.row(std::min(y + 1, p.h - 1));
            std::memcpy(cur.data(), r, sizeof(float) * p.w);
            for (int x = 0; x < p.w; ++x) r[x] = c * cur[x] + a * (prev[x] + dn[x]);
            prev.swap(cur);
        }
    }
}

/* Smooth noise in about [-1,1], evaluated on a coarse lattice and bilinearly
 * enlarged: every field here is low frequency, so there is no reason to pay for
 * value noise at each pixel. */
inline void wcField(Plane& out, int gw, int gh, float cell, int octaves, uint32_t seed) {
    out.init(gw, gh);
    cell = std::max(cell, 2.0f);
    float finest = cell;
    for (int o = 1; o < octaves; ++o) finest /= 2.6f;
    const int st = std::max(1, std::min(32, (int)(finest / 3.0f)));
    const int cw = (gw + st - 1) / st + 2, ch = (gh + st - 1) / st + 2;
    std::vector<float> c((size_t)cw * ch);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            float fx = (float)(x * st) / cell, fy = (float)(y * st) / cell;
            float amp = 1.0f, sum = 0.0f, tot = 0.0f;
            for (int o = 0; o < octaves; ++o) {
                sum += amp * (2.0f * vnoise2(fx + 19.3f * o, fy + 7.1f * o, seed + 101u * (uint32_t)o) - 1.0f);
                tot += amp; amp *= 0.45f; fx *= 2.6f; fy *= 2.6f;
            }
            c[(size_t)y * cw + x] = sum / tot * 1.6f;
        }
    const float inv = 1.0f / (float)st;
    for (int y = 0; y < gh; ++y) {
        const float fy = y * inv; const int y0 = (int)fy; const float ty = fy - y0;
        const float* r0 = &c[(size_t)y0 * cw];
        const float* r1 = &c[(size_t)(y0 + 1) * cw];
        float* o = out.row(y);
        for (int x = 0; x < gw; ++x) {
            const float fx = x * inv; const int x0 = (int)fx; const float tx = fx - x0;
            o[x] = lerpf(lerpf(r0[x0], r0[x0 + 1], tx), lerpf(r1[x0], r1[x0 + 1], tx), ty);
        }
    }
}

/* Max (dilate) / min (erode) of radius r, built from r unit steps that
 * alternate a plus and a square neighbourhood, so the structuring element is an
 * octagon. A plain square one leaves square blocks wherever the picture is busy. */
inline void wcMorph(Plane& p, int r, bool dilate) {
    if (r < 1 || p.w < 2 || p.h < 2) return;
    Plane q; q.init(p.w, p.h);
    for (int it = 0; it < r; ++it) {
        const bool square = (it & 1) != 0;
        for (int y = 0; y < p.h; ++y) {
            const float* c = p.row(y);
            const float* u = p.row(std::max(y - 1, 0));
            const float* d = p.row(std::min(y + 1, p.h - 1));
            float* o = q.row(y);
            for (int x = 0; x < p.w; ++x) {
                const int xa = std::max(x - 1, 0), xb = std::min(x + 1, p.w - 1);
                float m = c[x];
                if (dilate) {
                    m = std::max(std::max(m, c[xa]), std::max(c[xb], std::max(u[x], d[x])));
                    if (square) m = std::max(std::max(m, u[xa]), std::max(std::max(u[xb], d[xa]), d[xb]));
                } else {
                    m = std::min(std::min(m, c[xa]), std::min(c[xb], std::min(u[x], d[x])));
                    if (square) m = std::min(std::min(m, u[xa]), std::min(std::min(u[xb], d[xa]), d[xb]));
                }
                o[x] = m;
            }
        }
        p.v.swap(q.v);
    }
}

/* The flat washes. An a-trous cascade (strides 1,2,4,...) of a 3x3 bilateral:
 * dense at the first level so nothing splits into sub-lattices (guide gotcha
 * 14), wide by the last. Range weights come from the CURRENT iterate, which is
 * what drives regions flat instead of merely smoothing them. */
inline void wcBilateral(Plane& R, Plane& G, Plane& B, int levels, float sigma,
                        Plane* keepR, Plane* keepG, Plane* keepB) {
    const int w = R.w, h = R.h;
    Plane r2, g2, b2; r2.init(w, h); g2.init(w, h); b2.init(w, h);
    float lut[65];
    for (int i = 0; i <= 64; ++i) lut[i] = std::exp(-(float)i / 8.0f);   // d2/s2 in 0..8
    const float inv = 8.0f / (2.0f * sigma * sigma);
    static const float kw[3] = { 1.0f, 2.0f, 1.0f };
    for (int l = 0; l < levels; ++l) {
        const int s = 1 << l;
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            const float* rr[3]; const float* gg[3]; const float* bb[3];
            for (int j = 0; j < 3; ++j) {
                const int yy = std::min(std::max(y + (j - 1) * s, 0), h - 1);
                rr[j] = R.row(yy); gg[j] = G.row(yy); bb[j] = B.row(yy);
            }
            float* orow = r2.row(y); float* ogrow = g2.row(y); float* obrow = b2.row(y);
            for (int x = 0; x < w; ++x) {
                const float cr = rr[1][x], cg = gg[1][x], cb = bb[1][x];
                const int xs[3] = { std::max(x - s, 0), x, std::min(x + s, w - 1) };
                float sr = 0, sg = 0, sb = 0, sw = 0;
                for (int j = 0; j < 3; ++j)
                    for (int i = 0; i < 3; ++i) {
                        const float pr = rr[j][xs[i]], pg = gg[j][xs[i]], pb = bb[j][xs[i]];
                        const float dr = pr - cr, dg = pg - cg, db = pb - cb;
                        const float d2 = (dr * dr + dg * dg + db * db) * inv;
                        const float wt = kw[i] * kw[j] * (d2 >= 64.0f ? 0.0f : lut[(int)d2]);
                        sr += pr * wt; sg += pg * wt; sb += pb * wt; sw += wt;
                    }
                const float k = 1.0f / sw;      // centre weight is 4, never zero
                orow[x] = sr * k; ogrow[x] = sg * k; obrow[x] = sb * k;
            }
        }
        R.v.swap(r2.v); G.v.swap(g2.v); B.v.swap(b2.v);
        if (l == 0 && keepR) { *keepR = R; *keepG = G; *keepB = B; }
    }
}

// Periodic value noise for the paper tile (period in lattice cells).
inline float wcPNoise(float x, float y, int period, uint32_t seed) {
    const float xi = std::floor(x), yi = std::floor(y);
    const float xf = x - xi, yf = y - yi;
    const int X0 = (((int)xi % period) + period) % period, Y0 = (((int)yi % period) + period) % period;
    const int X1 = (X0 + 1) % period, Y1 = (Y0 + 1) % period;
    const float a = hash2((uint32_t)(X0 + Y0 * 131), seed), b = hash2((uint32_t)(X1 + Y0 * 131), seed);
    const float c = hash2((uint32_t)(X0 + Y1 * 131), seed), d = hash2((uint32_t)(X1 + Y1 * 131), seed);
    const float ux = xf * xf * (3.0f - 2.0f * xf), uy = yf * yf * (3.0f - 2.0f * yf);
    return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy);
}

/* The sheet. A tileable HEIGHT FIELD (0 valley .. 1 peak), generated at output
 * scale so it is read one texel per pixel, plus its raking-light relief.
 *   cold press  pebbly dimples, medium tooth
 *   hot press   nearly smooth, fine low grain
 *   rough       bigger, deeper pits with ridged walls */
struct WcPaper {
    enum { N = 512, MASK = N - 1 };
    std::vector<float> h, shade;
    float at(int x, int y) const { return h[(size_t)((y & MASK) * N + (x & MASK))]; }
    float lit(int x, int y) const { return shade[(size_t)((y & MASK) * N + (x & MASK))]; }
    float bil(float fx, float fy) const {
        const float xf = std::floor(fx), yf = std::floor(fy);
        const int x0 = (int)xf, y0 = (int)yf;
        const float tx = fx - xf, ty = fy - yf;
        return lerpf(lerpf(at(x0, y0), at(x0 + 1, y0), tx),
                     lerpf(at(x0, y0 + 1), at(x0 + 1, y0 + 1), tx), ty);
    }
    PF_Err build(int type, float cellPx, float lightDeg, uint32_t seed, PF_InData* host) {
        h.assign((size_t)N * N, 0.0f); shade.assign((size_t)N * N, 0.0f);
        float base = cellPx * (type == WC_PAPER_ROUGH ? 1.9f : (type == WC_PAPER_HOT ? 0.75f : 1.0f));
        base = clampf(base, 1.3f, 96.0f);
        int per[4]; float amp[4];
        const float sizes[4] = { base * 2.6f, base, base * 0.5f, base * 0.27f };
        const float ampCold[4]  = { 0.30f, 0.42f, 0.20f, 0.08f };
        const float ampHot[4]   = { 0.20f, 0.20f, 0.30f, 0.30f };
        const float ampRough[4] = { 0.34f, 0.44f, 0.16f, 0.06f };
        for (int o = 0; o < 4; ++o) {
            per[o] = std::max(2, (int)((float)N / std::max(sizes[o], 1.05f) + 0.5f));
            amp[o] = type == WC_PAPER_ROUGH ? ampRough[o] : (type == WC_PAPER_HOT ? ampHot[o] : ampCold[o]);
            // an octave finer than ~2 px is just white noise on the sheet: fade it out
            if (sizes[o] < 2.2f) { const float k = std::max(sizes[o], 0.0f) / 2.2f; amp[o] *= k * k; }
        }
        if (PF_Err err = ztfx::renderRows(host, N, [&](int y) {
            for (int x = 0; x < N; ++x) {
                float v = 0.0f;
                for (int o = 0; o < 4; ++o) {
                    float n = wcPNoise((float)x * per[o] / N, (float)y * per[o] / N, per[o], seed + 17u * (uint32_t)o);
                    if (type == WC_PAPER_ROUGH && o < 2) n = 1.0f - std::fabs(2.0f * n - 1.0f);   // ridged walls
                    if (type == WC_PAPER_COLD && o == 1) n = n * n * (3.0f - 2.0f * n);            // rounder pebbles
                    v += amp[o] * n;
                }
                h[(size_t)y * N + x] = v;
            }
        }, 128)) return err;
        // Preserve the original accumulation order for every tile.
        double mean = 0.0;
        for (float v : h) mean += v;
        mean /= (double)N * N;
        double var = 0.0;
        for (float v : h) var += (v - mean) * (v - mean);
        const float sd = (float)std::sqrt(var / ((double)N * N)) + 1e-6f;
        const float gain = (type == WC_PAPER_HOT ? 0.10f : (type == WC_PAPER_ROUGH ? 0.24f : 0.19f)) / sd;
        for (float& v : h) {
            float t = 0.5f + (v - (float)mean) * gain;
            if (type == WC_PAPER_ROUGH) t = 0.5f + (t - 0.5f) * (t < 0.5f ? 1.35f : 0.85f);        // deeper pits
            v = saturate(t);
        }
        const float la = (lightDeg - 90.0f) * kPI / 180.0f;
        const float lx = std::cos(la), ly = std::sin(la);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const float gx = at(x + 1, y) - at(x - 1, y), gy = at(x, y + 1) - at(x, y - 1);
                shade[(size_t)y * N + x] = clampf(-(gx * lx + gy * ly) * 4.0f, -1.0f, 1.0f);
            }
        return PF_Err_NONE;
    }
};

inline void wcAbsorb(const float c[3], float k[3]) {
    for (int i = 0; i < 3; ++i) k[i] = -std::log(clampf(c[i], 0.03f, 0.995f));
}

inline float wcProgressOf(const WatercolorParams& P) {
    const float d = std::max(P.duration, 0.05f);
    if (P.playMode == WC_PLAY_AUTO) return saturate(P.time / d);
    if (P.playMode == WC_PLAY_LOOP) {
        const float cyc = d * 1.4f;                       // paint, then hold the finished sheet
        const float ph = P.time - std::floor(P.time / cyc) * cyc;
        return saturate(ph / d);
    }
    return saturate(P.progress / 100.0f);
}

/* Paint-on. A layer is laid in bands a brush wide, one band after another,
 * alternating direction like a real wash; `pl` is the layer's own 0..1 time. */
struct WcSweep {
    float nx, ny, tx, ty, q0, qSpan, a0, aSpan, bw, pl; int nb; uint32_t seed;
    void init(float angDeg, float bandW, int gw, int gh, float layerTime, uint32_t s) {
        const float a = (angDeg - 90.0f) * kPI / 180.0f;
        tx = std::cos(a); ty = std::sin(a); nx = -ty; ny = tx;
        if (ny < 0.0f || (ny == 0.0f && nx < 0.0f)) { nx = -nx; ny = -ny; }   // always work down the sheet
        const float cx[4] = { 0, (float)gw, 0, (float)gw }, cy[4] = { 0, 0, (float)gh, (float)gh };
        float qmin = 1e9f, qmax = -1e9f, amin = 1e9f, amax = -1e9f;
        for (int i = 0; i < 4; ++i) {
            const float q = cx[i] * nx + cy[i] * ny, al = cx[i] * tx + cy[i] * ty;
            qmin = std::min(qmin, q); qmax = std::max(qmax, q);
            amin = std::min(amin, al); amax = std::max(amax, al);
        }
        bw = std::max(bandW, 3.0f);
        q0 = qmin - bw * 0.5f; qSpan = qmax - qmin + bw;
        nb = std::max(1, (int)std::ceil(qSpan / bw));
        a0 = amin; aSpan = std::max(amax - amin, 1.0f);
        pl = layerTime; seed = s;
    }
    float at(float x, float y) const {
        if (pl >= 1.0f) return 1.0f;
        if (pl <= 0.0f) return 0.0f;
        const float al = x * tx + y * ty;
        float bf = (x * nx + y * ny - q0) / bw;
        bf += 0.45f * (vnoise1(al / (bw * 2.5f), seed + (uint32_t)(int)std::floor(bf) * 31u) - 0.5f);
        const float bi = std::floor(bf);
        float an = (al - a0) / aSpan;
        if (((int)bi) & 1) an = 1.0f - an;
        an += 0.05f * (vnoise2(x / (bw * 0.35f), y / (bw * 0.35f), seed + 5u) - 0.5f)
            + 0.012f * (hash2((uint32_t)(int)x * 7u + (uint32_t)(int)y * 131u, seed) - 0.5f);
        const float tb = pl * (float)nb * 1.02f - bi;     // this band's own 0..1
        return saturate((tb * 1.12f - an) * aSpan / (bw * 0.22f));
    }
};

/* Cauliflower blooms (back-runs): water let into a damp wash pushes the pigment
 * outward, leaving a paler patch with a crinkled dark fringe that is sharp on
 * the outside and soft on the inside. Multiplies the density plane. */
inline void wcBlooms(Plane& D, const WatercolorParams& P, float uG, float gx, float gy, uint32_t seed) {
    const int n = (int)clampf(P.blooms, 0.0f, 80.0f);
    const float k = clampf(P.bloomStrength / 100.0f, 0.0f, 2.0f);
    if (n <= 0 || k <= 0.0f) return;
    const float cr = clampf(P.bloomCrinkle / 100.0f, 0.0f, 1.5f);
    const float pull = 1.0f + 0.7f * clampf(P.tiltPull / 100.0f, 0.0f, 2.0f);
    for (int i = 0; i < n; ++i) {
        const uint32_t s = seed + (uint32_t)i * 7919u;
        const float cx = hash1(s) * D.w, cy = hash1(s + 1u) * D.h;
        const float R = std::max(3.0f, P.bloomSize * uG * 0.5f * (0.45f + 1.0f * hash1(s + 2u)));
        const float ext = R * pull * 1.5f;
        const int x0 = std::max(0, (int)(cx - ext)), x1 = std::min(D.w - 1, (int)(cx + ext));
        const int y0 = std::max(0, (int)(cy - ext)), y1 = std::min(D.h - 1, (int)(cy + ext));
        const float nf1 = 1.0f / (R * 0.55f), nf2 = 1.0f / (R * 0.17f);
        for (int y = y0; y <= y1; ++y) {
            float* row = D.row(y);
            for (int x = x0; x <= x1; ++x) {
                const float dx = x - cx, dy = y - cy;
                const float al = (dx * gx + dy * gy) / pull;          // drawn out down the tilt
                const float pe = -dx * gy + dy * gx;
                const float sr = std::sqrt(al * al + pe * pe) / R;
                if (sr > 1.6f) continue;
                const float n1 = vnoise2(x * nf1 + 31.0f * i, y * nf1, s + 9u) - 0.5f;
                const float n2 = fbm2(x * nf2, y * nf2 + 17.0f * i, s + 11u) - 0.5f;
                const float s2 = sr * (1.0f + cr * (0.7f * n1 + 0.55f * n2));
                if (s2 >= 1.07f) continue;
                const float light = k * 0.42f * (1.0f - smoothstepf(0.72f, 1.0f, s2)) * (0.75f + 0.25f * s2);
                const float fr = s2 <= 1.0f ? std::exp(-(1.0f - s2) / 0.085f) : saturate(1.0f - (s2 - 1.0f) / 0.07f);
                row[x] *= (1.0f - light) * (1.0f + k * 0.55f * fr * (0.5f + 1.0f * vnoise2(x * nf1 * 0.7f, y * nf1 * 0.7f, s + 13u)));
            }
        }
    }
}

/* Salt: crystals dropped in a wet wash drink the water round them and leave
 * pale, roughly star-shaped flecks with a faint darker halo, in sprinkles. */
inline void wcSalt(Plane& D, const WatercolorParams& P, float uG, uint32_t seed) {
    const float amt = clampf(P.salt / 100.0f, 0.0f, 3.0f);
    if (amt <= 0.0f) return;
    const int n = (int)(amt * 900.0f * (float)D.w / (float)std::max(D.h, 1) / 1.78f);
    const int nc = std::max(1, n / 45);
    for (int i = 0; i < n; ++i) {
        const uint32_t s = seed + (uint32_t)i * 2654435761u;
        const uint32_t c = seed + 77u + (uint32_t)(i % nc) * 40503u;
        const float spread = D.h * (0.07f + 0.16f * hash1(c + 2u));
        const float cx = hash1(c) * D.w + (hash1(s) + hash1(s + 1u) + hash1(s + 2u) - 1.5f) * spread;
        const float cy = hash1(c + 1u) * D.h + (hash1(s + 3u) + hash1(s + 4u) + hash1(s + 5u) - 1.5f) * spread;
        const float r = std::max(1.0f, P.saltSize * uG * 0.5f * (0.4f + 1.1f * hash1(s + 6u)));
        const float pts = (float)(4 + (int)(hash1(s + 7u) * 3.0f)), ph = hash1(s + 8u) * 6.2832f;
        const int e = (int)(r * 1.9f) + 1;
        const int ix = (int)cx, iy = (int)cy;
        for (int y = std::max(0, iy - e); y <= std::min(D.h - 1, iy + e); ++y) {
            float* row = D.row(y);
            for (int x = std::max(0, ix - e); x <= std::min(D.w - 1, ix + e); ++x) {
                const float dx = x - cx, dy = y - cy;
                const float d = std::sqrt(dx * dx + dy * dy) / r;
                if (d > 1.8f) continue;
                const float sdist = d * (1.0f + 0.32f * std::cos(pts * std::atan2(dy, dx) + ph));
                const float core = 0.82f * (1.0f - smoothstepf(0.3f, 1.0f, sdist));
                const float q = (sdist - 1.2f) / 0.22f;
                row[x] *= (1.0f - core) * (1.0f + 0.3f * std::exp(-q * q));
            }
        }
    }
}

/* Splatter: flicks of a loaded brush. Drops land along a throw direction,
 * shrinking as they go, and each dries with a darker rim like any small wash. */
inline void wcSplatter(Plane& S, const WatercolorParams& P, float uG, float appear, uint32_t seed) {
    const int n = (int)clampf(P.splatter, 0.0f, 600.0f);
    if (n <= 0 || appear <= 0.0f) return;
    const int nf = std::max(1, (n + 11) / 12);
    for (int i = 0; i < n; ++i) {
        if ((float)(i + 1) / (float)n > appear + 1e-4f) break;
        const uint32_t s = seed + (uint32_t)i * 9176u, fs = seed + 31u + (uint32_t)(i % nf) * 6007u;
        const float ox = hash1(fs) * S.w, oy = hash1(fs + 1u) * S.h;
        const float ang = hash1(fs + 2u) * 6.2832f, len = S.h * (0.10f + 0.28f * hash1(fs + 3u));
        const float t = std::pow(hash1(s), 0.7f);
        const float px = ox + std::cos(ang) * t * len - std::sin(ang) * (hash1(s + 1u) - 0.5f) * len * 0.45f * (0.2f + t);
        const float py = oy + std::sin(ang) * t * len + std::cos(ang) * (hash1(s + 1u) - 0.5f) * len * 0.45f * (0.2f + t);
        const float hsz = hash1(s + 2u);
        const float r = std::max(0.7f, P.splatSize * uG * 0.5f * (0.22f + 1.7f * hsz * hsz) * (1.25f - 0.6f * t));
        const int e = (int)(r * 1.35f) + 1, ix = (int)px, iy = (int)py;
        const float nfq = 1.0f / std::max(r * 0.7f, 1.0f);
        for (int y = std::max(0, iy - e); y <= std::min(S.h - 1, iy + e); ++y) {
            float* row = S.row(y);
            for (int x = std::max(0, ix - e); x <= std::min(S.w - 1, ix + e); ++x) {
                const float dx = x - px, dy = y - py;
                float d = std::sqrt(dx * dx + dy * dy) / r;
                d *= 1.0f + 0.4f * (vnoise2(x * nfq, y * nfq, s + 3u) - 0.5f);
                if (d >= 1.0f) continue;
                const float cov = (0.6f + 0.4f * smoothstepf(0.5f, 0.92f, d)) * saturate((1.0f - d) * r);
                if (cov > row[x]) row[x] = cov;
            }
        }
    }
}

// ------------------------------------------------------------ renderer ----

/* Values per wash-grid cell handed to the full-resolution pass. */
enum { WCK_UR, WCK_UG, WCK_UB,      // under layer: underwash + ink + splatter (absorbance)
       WCK_GR, WCK_GG, WCK_GB,      // glaze layer: mids + darks (absorbance)
       WCK_GRAN,                    // granulation weight from the pigments present
       WCK_DRY,                     // dry-brush threshold
       WCK_PENCIL,                  // pencil coverage
       WCK_SHADE,                   // buckle shading
       WCK_N };

inline PF_Err renderWatercolor(const WatercolorParams& Pin, const Img& src, Img& dst, PF_InData* host = nullptr) {
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0 || !dst.base) return PF_Err_NONE;
    if (!src.base || src.w <= 0 || src.h <= 0) {
        for (int y = 0; y < h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)w);
        return PF_Err_NONE;
    }
    WatercolorParams P = Pin;
    const float origMix = saturate(P.origMix / 100.0f);

    // ---- units and the wash grid ------------------------------------------
    const float uF = std::max(0.02f, (float)h / 1080.0f * clampf(P.scale, 10.0f, 400.0f) / 100.0f);
    const int f = std::max(1, (h + 639) / 640);
    const int gw = (w + f - 1) / f, gh = (h + f - 1) / f;
    const float uG = uF / (float)f;
    const size_t gn = (size_t)gw * gh;

    const float prog = wcProgressOf(P);
    const float wet = 1.0f - saturate(P.dry / 100.0f);
    const uint32_t seed = P.seed * 2654435761u + 12345u;
    const float boil = saturate(P.boilAmount / 100.0f);
    const uint32_t bseed = seed + 0x9E37u + (uint32_t)P.boilStep * 977u;

    const float ga = (P.tiltAngle - 90.0f) * kPI / 180.0f;
    const float gdx = std::cos(ga), gdy = std::sin(ga);            // toward the low side
    const float pull = clampf(P.tiltPull / 100.0f, 0.0f, 2.0f);

    // ---- 1. source onto the wash grid (straight colour, alpha-weighted) ----
    Plane sR, sG, sB, sA;
    sR.init(gw, gh); sG.init(gw, gh); sB.init(gw, gh); sA.init(gw, gh);
    for (int gy = 0; gy < gh; ++gy) {
        float* r = sR.row(gy); float* g = sG.row(gy); float* b = sB.row(gy); float* a = sA.row(gy);
        for (int gx = 0; gx < gw; ++gx) {
            float ar = 0, ag = 0, ab = 0, aa = 0; int cnt = 0;
            for (int j = 0; j < f; ++j) {
                const int yy = std::min(gy * f + j, std::min(h, src.h) - 1);
                const PF_Pixel* sp = src.row(yy);
                for (int i = 0; i < f; ++i) {
                    const PF_Pixel& p = sp[std::min(gx * f + i, std::min(w, src.w) - 1)];
                    const float al = p.alpha * (1.0f / 255.0f);
                    ar += p.red * al; ag += p.green * al; ab += p.blue * al; aa += al; ++cnt;
                }
            }
            if (aa > 1e-4f) { const float k = 1.0f / (255.0f * aa); r[gx] = ar * k; g[gx] = ag * k; b[gx] = ab * k; }
            else { r[gx] = g[gx] = b[gx] = 1.0f; }
            a[gx] = aa / (float)cnt;
        }
    }

    // luminance of the UNWOBBLED image, for the line work
    Plane L0;
    const bool wantPencil = P.lineMode == WC_LINE_PENCIL || P.lineMode == WC_LINE_BOTH;
    const bool wantInk = P.lineMode == WC_LINE_INK || P.lineMode == WC_LINE_BOTH;
    if ((wantPencil || wantInk) && P.lineStrength > 0.0f) {
        L0.init(gw, gh);
        for (size_t i = 0; i < gn; ++i) {
            const float l = 0.299f * sR.v[i] + 0.587f * sG.v[i] + 0.114f * sB.v[i];
            L0.v[i] = lerpf(1.0f, l, sA.v[i]);
        }
    }

    // ---- 2. hand wobble: the washes are redrawn, not traced ---------------
    {
        const float amp = clampf(P.wobble, 0.0f, 80.0f) * uG;
        if (amp > 0.01f) {
            const float cell = std::max(6.0f, P.wobbleSize * uG);
            Plane dx, dy, bx, by;
            wcField(dx, gw, gh, cell, 2, seed + 1u); wcField(dy, gw, gh, cell, 2, seed + 2u);
            if (boil > 0.0f) { wcField(bx, gw, gh, cell, 2, bseed + 3u); wcField(by, gw, gh, cell, 2, bseed + 4u); }
            Plane wr, wg, wb, wa; wr.init(gw, gh); wg.init(gw, gh); wb.init(gw, gh); wa.init(gw, gh);
            for (int y = 0; y < gh; ++y)
                for (int x = 0; x < gw; ++x) {
                    float ox = dx.at(x, y), oy = dy.at(x, y);
                    if (boil > 0.0f) { ox = lerpf(ox, bx.at(x, y), boil); oy = lerpf(oy, by.at(x, y), boil); }
                    const float fx = x + ox * amp, fy = y + oy * amp;
                    wr.at(x, y) = wcSample(sR, fx, fy); wg.at(x, y) = wcSample(sG, fx, fy);
                    wb.at(x, y) = wcSample(sB, fx, fy); wa.at(x, y) = wcSample(sA, fx, fy);
                }
            sR.v.swap(wr.v); sG.v.swap(wg.v); sB.v.swap(wb.v); sA.v.swap(wa.v);
        }
    }

    // ---- 3. take the source's own line art out of the washes --------------
    {
        const int r = P.lineRemoval > 0.05f ? std::min(12, std::max(1, (int)(P.lineRemoval * uG + 0.5f))) : 0;
        if (r > 0) {
            Plane* ch[3] = { &sR, &sG, &sB };
            for (Plane* p : ch) { wcMorph(*p, r, true); wcMorph(*p, r, false); }   // closing
        }
    }

    // ---- 4. flat washes ----------------------------------------------------
    {
        const float simp = saturate(P.simplify / 100.0f), det = saturate(P.detail / 100.0f);
        if (simp > 0.005f) {
            const int levels = 1 + (int)(simp * 4.0f + 0.5f);
            Plane kR, kG, kB;
            const bool keep = det > 0.005f && levels > 1;
            const float sig = 0.035f + 0.085f * simp;
            wcBilateral(sR, sG, sB, levels, sig, keep ? &kR : nullptr, &kG, &kB);
            // a second, shorter cascade is what turns "smoothed" into "flat": the
            // first pass has already pulled each region toward one colour
            if (levels > 2) wcBilateral(sR, sG, sB, levels - 1, sig * 0.8f, nullptr, nullptr, nullptr);
            if (keep)
                for (size_t i = 0; i < gn; ++i) {
                    sR.v[i] = lerpf(sR.v[i], kR.v[i], det); sG.v[i] = lerpf(sG.v[i], kG.v[i], det);
                    sB.v[i] = lerpf(sB.v[i], kB.v[i], det);
                }
        }
    }

    // ---- shared low-frequency fields --------------------------------------
    Plane nMargin, nWet, nDry, nTurb, nTurbU, nBuckle;
    wcField(nMargin, gw, gh, std::max(8.0f, 0.085f * gh), 3, seed + 21u);
    wcField(nWet, gw, gh, std::max(8.0f, 0.22f * gh), 2, seed + 22u);
    wcField(nDry, gw, gh, std::max(8.0f, 0.16f * gh), 2, seed + 23u);
    {
        const float cell = std::max(8.0f, P.turbSize * uG);
        Plane a, b;
        wcField(a, gw, gh, cell, 3, seed + 24u); wcField(nTurbU, gw, gh, cell * 1.7f, 2, seed + 25u);
        if (boil > 0.0f) {
            wcField(b, gw, gh, cell, 3, bseed + 26u);
            for (size_t i = 0; i < gn; ++i) a.v[i] = lerpf(a.v[i], b.v[i], boil * 0.6f);
        }
        nTurb.v.swap(a.v); nTurb.w = gw; nTurb.h = gh;
    }
    const float buckleAmt = clampf(P.buckle / 100.0f, 0.0f, 2.0f);
    const float buckleCell = std::max(16.0f, P.buckleSize * uG);
    if (buckleAmt > 0.0f) wcField(nBuckle, gw, gh, buckleCell, 2, seed + 27u);

    // ---- 5. colour to pigment ---------------------------------------------
    float kA[3], kB[3], kC[3], kMono[3], kInk[3], kPencil[3], kSplat[3];
    wcAbsorb(P.pigA, kA); wcAbsorb(P.pigB, kB); wcAbsorb(P.pigC, kC); wcAbsorb(P.mono, kMono);
    wcAbsorb(P.inkCol, kInk); wcAbsorb(P.pencilCol, kPencil); wcAbsorb(P.splatCol, kSplat);
    /* Non-negative least squares for "how much of each pigment mixes this
     * colour". A plain 3x3 inverse goes negative for most colours and clamping
     * that is not the best fit (greens came out brown), so every non-empty
     * subset of the three is solved by its own pseudo-inverse and the best
     * all-positive answer wins. */
    float pinv[7][3][3]; int psub[7][3]; int pcnt[7]; bool pok[7];
    {
        const float* K[3] = { kA, kB, kC };
        for (int m = 1; m <= 7; ++m) {
            int n = 0; for (int q = 0; q < 3; ++q) if (m & (1 << q)) psub[m - 1][n++] = q;
            pcnt[m - 1] = n; pok[m - 1] = false;
            float G[3][3] = { { 0 } };
            for (int a = 0; a < n; ++a) for (int b = 0; b < n; ++b)
                for (int c = 0; c < 3; ++c) G[a][b] += K[psub[m - 1][a]][c] * K[psub[m - 1][b]][c];
            float Gi[3][3] = { { 0 } };
            if (n == 1) { if (G[0][0] > 1e-6f) { Gi[0][0] = 1.0f / G[0][0]; pok[m - 1] = true; } }
            else if (n == 2) {
                const float det = G[0][0] * G[1][1] - G[0][1] * G[1][0];
                if (std::fabs(det) > 1e-6f) { Gi[0][0] = G[1][1] / det; Gi[1][1] = G[0][0] / det; Gi[0][1] = -G[0][1] / det; Gi[1][0] = -G[1][0] / det; pok[m - 1] = true; }
            } else {
                const float det = G[0][0] * (G[1][1] * G[2][2] - G[1][2] * G[2][1]) - G[0][1] * (G[1][0] * G[2][2] - G[1][2] * G[2][0])
                                + G[0][2] * (G[1][0] * G[2][1] - G[1][1] * G[2][0]);
                if (std::fabs(det) > 1e-7f) {
                    const float q = 1.0f / det; pok[m - 1] = true;
                    Gi[0][0] = (G[1][1] * G[2][2] - G[1][2] * G[2][1]) * q; Gi[0][1] = (G[0][2] * G[2][1] - G[0][1] * G[2][2]) * q; Gi[0][2] = (G[0][1] * G[1][2] - G[0][2] * G[1][1]) * q;
                    Gi[1][0] = (G[1][2] * G[2][0] - G[1][0] * G[2][2]) * q; Gi[1][1] = (G[0][0] * G[2][2] - G[0][2] * G[2][0]) * q; Gi[1][2] = (G[0][2] * G[1][0] - G[0][0] * G[1][2]) * q;
                    Gi[2][0] = (G[1][0] * G[2][1] - G[1][1] * G[2][0]) * q; Gi[2][1] = (G[0][1] * G[2][0] - G[0][0] * G[2][1]) * q; Gi[2][2] = (G[0][0] * G[1][1] - G[0][1] * G[1][0]) * q;
                }
            }
            for (int a = 0; a < 3; ++a) for (int c = 0; c < 3; ++c) {
                float v = 0.0f;
                if (a < n) for (int b = 0; b < n; ++b) v += Gi[a][b] * K[psub[m - 1][b]][c];
                pinv[m - 1][a][c] = v;
            }
        }
    }
    const float mA = (kA[0] + kA[1] + kA[2]) / 3.0f, mB = (kB[0] + kB[1] + kB[2]) / 3.0f, mC = (kC[0] + kC[1] + kC[2]) / 3.0f;
    const float mMono = std::max(0.05f, (kMono[0] + kMono[1] + kMono[2]) / 3.0f);
    const float gA = clampf(P.granA / 100.0f, 0.0f, 3.0f), gB = clampf(P.granB / 100.0f, 0.0f, 3.0f), gC = clampf(P.granC / 100.0f, 0.0f, 3.0f);

    const float chroma = clampf(P.chroma / 100.0f, 0.0f, 3.0f);
    const float load = clampf(P.load / 100.0f, 0.0f, 3.0f) * (1.0f + 0.28f * wet);   // wet paint reads darker
    const float rhoMax = std::max(0.2f, clampf(P.maxDark / 100.0f, 0.0f, 2.0f) * 3.2f);
    const float steps = clampf(P.tonalSteps, 2.0f, 24.0f);
    const float stepS = 0.5f * saturate(P.stepSoft / 100.0f);
    const float rsvT = clampf(P.reserve / 100.0f, 0.0f, 1.0f);
    const float rsvS = 0.01f + 0.16f * saturate(P.liftSoft / 100.0f);
    const bool rsvOn = rsvT < 0.999f;
    const float marginPx = clampf(P.margin / 100.0f, 0.0f, 0.45f) * gh;
    const float marginR = clampf(P.marginRough / 100.0f, 0.0f, 2.0f);

    Plane aR, aG, aB, granW, lumW, edgeBand, keepW;
    aR.init(gw, gh); aG.init(gw, gh); aB.init(gw, gh); granW.init(gw, gh); lumW.init(gw, gh); edgeBand.init(gw, gh); keepW.init(gw, gh);
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            const size_t i = (size_t)y * gw + x;
            float c[3] = { sR.v[i], sG.v[i], sB.v[i] };
            float L = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
            for (int k = 0; k < 3; ++k) c[k] = L + (c[k] - L) * chroma;
            // tonal steps: a wash is one value, a graded wash is a few of them
            {
                const float xq = L * steps, fl = std::floor(xq), fr = xq - fl;
                const float q = (fl + smoothstepf(0.5f - stepS, 0.5f + stepS, fr)) / steps;
                const float k = L > 1e-3f ? q / L : 0.0f;
                for (int j = 0; j < 3; ++j) c[j] = saturate(c[j] * k);
                L = q;
            }
            lumW.v[i] = L;
            float A[3];
            for (int k = 0; k < 3; ++k) A[k] = -std::log(clampf(c[k], 0.012f, 1.0f)) * load;
            // paper white: above the threshold the paint is simply left off
            float keep = sA.v[i];
            if (rsvOn) keep *= 1.0f - smoothstepf(rsvT - rsvS, rsvT + rsvS * 0.5f, L);
            // the painting stops short of the sheet edge, raggedly
            float band = 0.0f;
            if (marginPx > 0.25f) {
                const float de = (float)std::min(std::min(x, gw - 1 - x), std::min(y, gh - 1 - y));
                const float edge = marginPx * (1.0f + marginR * 0.85f * nMargin.v[i]);
                const float mk = smoothstepf(0.0f, 1.5f + 1.5f * uG, de - edge);
                keep *= mk;
                band = mk * (1.0f - smoothstepf(0.0f, marginPx * 1.6f + 4.0f, de - edge));
            }
            edgeBand.v[i] = band; keepW.v[i] = keep;
            float rho = (A[0] + A[1] + A[2]) / 3.0f;
            if (rho > 1e-5f) {                                   // soft ceiling on the darkest dark
                const float knee = rhoMax * 0.6f, span = rhoMax - knee;
                const float capd = rho < knee ? rho : knee + span * (1.0f - std::exp(-(rho - knee) / span));
                const float k = capd / rho * keep;
                A[0] *= k; A[1] *= k; A[2] *= k; rho = capd * keep;
            }
            // which pigments would mix this colour?
            float gwgt = 0.6f;
            if (rho > 1e-5f) {
                float best = 1e30f, ld[3] = { 0, 0, 0 };
                const float* K[3] = { kA, kB, kC };
                for (int m = 0; m < 7; ++m) {
                    if (!pok[m]) continue;
                    float l[3] = { 0, 0, 0 }; bool neg = false;
                    for (int a = 0; a < pcnt[m]; ++a) {
                        const float v = pinv[m][a][0] * A[0] + pinv[m][a][1] * A[1] + pinv[m][a][2] * A[2];
                        if (v < 0.0f) { neg = true; break; }
                        l[psub[m][a]] = v;
                    }
                    if (neg) continue;
                    float res = 0.0f;
                    for (int c2 = 0; c2 < 3; ++c2) {
                        const float e = l[0] * K[0][c2] + l[1] * K[1][c2] + l[2] * K[2][c2] - A[c2];
                        res += e * e;
                    }
                    if (res < best) { best = res; ld[0] = l[0]; ld[1] = l[1]; ld[2] = l[2]; }
                }
                const float la = ld[0], lb = ld[1], lc = ld[2];
                const float da = la * mA, db = lb * mB, dc = lc * mC, dsum = da + db + dc;
                if (dsum > 1e-5f) {
                    gwgt = (da * gA + db * gB + dc * gC) / dsum;
                    if (P.colourMode == WC_COL_LIMITED) {       // repaint it with just those three
                        const float k = rho / dsum;
                        for (int j2 = 0; j2 < 3; ++j2) A[j2] = (la * kA[j2] + lb * kB[j2] + lc * kC[j2]) * k;
                    }
                }
            }
            if (P.colourMode == WC_COL_MONO) {
                const float k = rho / mMono;
                A[0] = kMono[0] * k; A[1] = kMono[1] * k; A[2] = kMono[2] * k;
                gwgt = gA;
            }
            aR.v[i] = A[0]; aG.v[i] = A[1]; aB.v[i] = A[2]; granW.v[i] = gwgt;
        }
    }

    // ---- 6. underwash and wet-in-wet copies -------------------------------
    const float uw = clampf(P.underwash / 100.0f, 0.0f, 0.95f);
    const float sigU = std::max(0.8f, P.underSpread * uG * (1.0f + 0.6f * wet));
    const float bleedAmt = clampf(P.bleed / 100.0f, 0.0f, 2.0f);
    const float sigB = std::max(0.6f, P.bleedDist * uG * (1.0f + wet));
    Plane uR = aR, uG_ = aG, uB = aB;
    if (uw > 0.0f) { wcBlur(uR, sigU); wcBlur(uG_, sigU); wcBlur(uB, sigU); }
    const bool doBleed = bleedAmt > 0.005f || wet > 0.01f;
    Plane wR, wG, wB, fX, fY;
    if (doBleed) {
        wR = aR; wG = aG; wB = aB;
        wcBlur(wR, sigB); wcBlur(wG, sigB); wcBlur(wB, sigB);
        const float fc = std::max(3.0f, sigB * 1.1f);
        wcField(fX, gw, gh, fc, 2, seed + 41u); wcField(fY, gw, gh, fc, 2, seed + 42u);
    }
    const float feather = clampf(P.feather / 100.0f, 0.0f, 2.0f) * sigB * 1.6f;
    const float driftB = pull * sigB * 1.4f, driftU = pull * sigU * 0.9f;

    // glaze = flat wash, bled where the paper was still wet
    if (doBleed) {
        for (int y = 0; y < gh; ++y)
            for (int x = 0; x < gw; ++x) {
                const size_t i = (size_t)y * gw + x;
                const float fx = x - gdx * driftB + fX.v[i] * feather, fy = y - gdy * driftB + fY.v[i] * feather;
                const float br = wcSample(wR, fx, fy), bg = wcSample(wG, fx, fy), bb = wcSample(wB, fx, fy);
                const float rho = (br + bg + bb) / 3.0f;
                float tone = 1.0f;
                switch (P.bleedRange) {
                    case WC_RANGE_DARKS:  tone = smoothstepf(0.35f, 1.0f, rho); break;
                    case WC_RANGE_MIDS:   tone = smoothstepf(0.15f, 0.45f, rho) * (1.0f - smoothstepf(0.8f, 1.3f, rho)); break;
                    case WC_RANGE_LIGHTS: tone = smoothstepf(0.02f, 0.12f, rho) * (1.0f - smoothstepf(0.3f, 0.7f, rho)); break;
                    default: break;
                }
                const float patch = smoothstepf(-0.45f, 0.35f, nWet.v[i]);
                const float m = saturate(bleedAmt * patch * tone + wet * wet * 0.9f);
                aR.v[i] = lerpf(aR.v[i], br, m); aG.v[i] = lerpf(aG.v[i], bg, m); aB.v[i] = lerpf(aB.v[i], bb, m);
            }
    }

    // ---- 7. mids and darks as separate glazes, each with its dried rim -----
    const float rho0 = std::max(0.05f, clampf(P.darksStart / 100.0f, 0.0f, 2.0f) * 2.0f);
    const float darkDepth = clampf(P.darksDepth / 100.0f, 0.0f, 3.0f);
    Plane mid, dark, midB, darkB;
    mid.init(gw, gh); dark.init(gw, gh);
    for (size_t i = 0; i < gn; ++i) {
        const float rho = (aR.v[i] + aG.v[i] + aB.v[i]) / 3.0f;
        mid.v[i] = std::min(rho, rho0); dark.v[i] = std::max(0.0f, rho - rho0);
    }
    const float edgeK = clampf(P.edgeDark / 100.0f, 0.0f, 3.0f) * lerpf(0.2f, 1.0f, 1.0f - wet);
    const float sigE = std::max(0.7f, P.edgeWidth * uG);
    const bool doEdge = edgeK > 0.005f;
    if (doEdge) { midB = mid; darkB = dark; wcBlur(midB, sigE); wcBlur(darkB, sigE * 0.85f); }
    const float inLight = clampf(P.interiorLight / 100.0f, 0.0f, 0.9f);
    const float gapK = clampf(P.gapOverlap / 100.0f, -2.0f, 2.0f);

    // density multipliers: turbulence, blooms, salt
    Plane dens; dens.init(gw, gh);
    const float turbK = clampf(P.turb / 100.0f, 0.0f, 2.0f) * 0.55f;
    for (size_t i = 0; i < gn; ++i) {
        float d = 1.0f + turbK * nTurb.v[i];
        if (buckleAmt > 0.0f) d -= 0.16f * buckleAmt * nBuckle.v[i];      // pigment pools in the troughs
        dens.v[i] = std::max(0.15f, d);
    }
    wcBlooms(dens, P, uG, gdx, gdy, seed + 300u);

    // paint-on
    const bool painting = prog < 0.9995f;
    auto phase = [&](float a, float b) { return saturate((prog - a) / (b - a)); };
    const float plPencil = phase(0.0f, 0.12f), plUnder = phase(0.08f, 0.38f), plMid = phase(0.36f, 0.66f);
    const float plDark = phase(0.64f, 0.86f), plDetail = phase(0.84f, 1.0f);
    WcSweep swU, swM, swD;
    const float bw = std::max(4.0f, P.brushSize * uG);
    swU.init(90.0f, bw * 2.2f, gw, gh, plUnder, seed + 61u);
    swM.init(P.brushAngle, bw * 1.3f, gw, gh, plMid, seed + 62u);
    swD.init(P.brushAngle + 55.0f, bw * 0.8f, gw, gh, plDark, seed + 63u);

    if (plDetail > 0.0f || !painting) wcSalt(dens, P, uG, seed + 400u);

    Plane splat;
    if (P.splatter >= 1.0f && P.splatStrength > 0.0f) {
        splat.init(gw, gh);
        wcSplatter(splat, P, uG, painting ? plDetail : 1.0f, seed + 500u);
    }

    // ---- 8. line work -------------------------------------------------------
    Plane lnPencil, lnInk;
    if (L0.w > 0) {
        const float s1 = std::max(0.45f, P.lineWeight * uG * 0.5f);
        Plane g1 = L0, g2 = L0;
        wcBlur(g1, s1); wcBlur(g2, s1 * 1.6f + 0.6f);
        const float sens = saturate(P.lineSens / 100.0f);
        const float thr = lerpf(0.07f, 0.006f, sens);
        const float ls = clampf(P.lineStrength / 100.0f, 0.0f, 3.0f);
        if (wantPencil) lnPencil.init(gw, gh);
        if (wantInk) lnInk.init(gw, gh);
        for (int y = 0; y < gh; ++y)
            for (int x = 0; x < gw; ++x) {
                const size_t i = (size_t)y * gw + x;
                const float d = g2.v[i] - g1.v[i];                 // > 0 on a dark line or the dark side of an edge
                const float xn = (float)x / gw, yn = (float)y / gh;
                if (wantPencil) {
                    float e = smoothstepf(thr * 0.6f, thr * 0.6f + 0.055f, d) * ls * 0.9f;
                    if (painting) e *= saturate((plPencil * 1.35f - (0.75f * xn + 0.25f * yn)) * 9.0f);
                    lnPencil.v[i] = e;
                }
                if (wantInk) {
                    float e = smoothstepf(thr, thr + 0.016f, d) * ls;
                    if (painting) e *= saturate((plDetail * 1.35f - (0.6f * xn + 0.4f * yn)) * 9.0f);
                    lnInk.v[i] = e;
                }
            }
    }

    // ---- 9. assemble the per-cell record ------------------------------------
    std::vector<float> pack(gn * WCK_N);
    const float dryAmt = clampf(P.dryBrush / 100.0f, 0.0f, 2.0f);
    const float dryT = clampf(P.dryRange / 100.0f, 0.0f, 1.0f);
    const float splatK = clampf(P.splatStrength / 100.0f, 0.0f, 3.0f);
    const float bla = (P.lightAngle - 90.0f) * kPI / 180.0f;
    const float blx = std::cos(bla), bly = std::sin(bla);
    const int bstep = std::max(1, (int)(buckleCell / 6.0f));
    #pragma omp parallel for
    for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
            const size_t i = (size_t)y * gw + x;
            float* o = &pack[i * WCK_N];
            const float rho = mid.v[i] + dark.v[i];
            // glaze multiplier
            float m1 = 0.0f, m2 = 0.0f;
            if (rho > 1e-5f) {
                float rimM = 0.0f, rimD = 0.0f;
                if (doEdge) {
                    rimM = saturate(std::fabs(mid.v[i] - midB.v[i]) / (0.5f * (mid.v[i] + midB.v[i]) + 0.10f) * 4.0f);
                    rimD = saturate(std::fabs(dark.v[i] - darkB.v[i]) / (0.5f * (dark.v[i] + darkB.v[i]) + 0.14f) * 3.2f);
                    rimM = rimM * rimM * (3.0f - 2.0f * rimM);
                }
                m1 = mid.v[i] / rho * (1.0f + edgeK * 1.1f * rimM) * (1.0f - inLight * (1.0f - rimM));
                m2 = dark.v[i] / rho * darkDepth * (1.0f + edgeK * 0.8f * rimD);
                if (gapK != 0.0f) {
                    const int xa = std::max(x - 1, 0), xb = std::min(x + 1, gw - 1);
                    const int ya = std::max(y - 1, 0), yb = std::min(y + 1, gh - 1);
                    const float gxm = mid.at(xb, y) - mid.at(xa, y) + 2.0f * (dark.at(xb, y) - dark.at(xa, y));
                    const float gym = mid.at(x, yb) - mid.at(x, ya) + 2.0f * (dark.at(x, yb) - dark.at(x, ya));
                    const float gm = saturate(std::sqrt(gxm * gxm + gym * gym) * 2.2f);
                    const float gq = gapK > 0.0f ? (1.0f - saturate(gapK) * 0.85f * gm) : (1.0f - gapK * 0.6f * gm);
                    m1 *= gq; m2 *= gq;
                }
                if (painting) { m1 *= swM.at((float)x, (float)y); m2 *= swD.at((float)x, (float)y); }
            }
            const float d = dens.v[i];
            const float mg = (1.0f - uw) * (m1 + m2) * d;
            o[WCK_GR] = aR.v[i] * mg; o[WCK_GG] = aG.v[i] * mg; o[WCK_GB] = aB.v[i] * mg;
            // underwash, dragged toward the low side of the board
            float ur = 0.0f, ug = 0.0f, ub = 0.0f;
            if (uw > 0.0f) {
                const float fx = x - gdx * driftU, fy = y - gdy * driftU;
                float mu = uw * (1.0f + turbK * 0.8f * nTurbU.v[i]) * (0.5f + 0.5f * d)
                              * (0.12f + 0.88f * keepW.v[i]);      // the first wash is still cut round the whites
                if (painting) mu *= swU.at((float)x, (float)y);
                ur = wcSample(uR, fx, fy) * mu; ug = wcSample(uG_, fx, fy) * mu; ub = wcSample(uB, fx, fy) * mu;
            }
            if (splat.w > 0) { const float s = splat.v[i] * splatK * 0.9f; ur += s * kSplat[0]; ug += s * kSplat[1]; ub += s * kSplat[2]; }
            if (lnInk.w > 0) { const float s = lnInk.v[i] * 0.85f; ur += s * kInk[0]; ug += s * kInk[1]; ub += s * kInk[2]; }
            o[WCK_UR] = ur; o[WCK_UG] = ug; o[WCK_UB] = ub;
            o[WCK_GRAN] = granW.v[i];
            // dry brush: light passages, in patches, and wherever the paint runs out at the margin
            float dm = dryAmt * smoothstepf(dryT - 0.12f, dryT + 0.14f, lumW.v[i]) * smoothstepf(-0.05f, 0.55f, nDry.v[i]);
            dm = std::max(dm, edgeBand.v[i] * marginR * 0.8f);
            o[WCK_DRY] = saturate(dm);
            o[WCK_PENCIL] = lnPencil.w > 0 ? lnPencil.v[i] : 0.0f;
            float sh = 1.0f;
            if (buckleAmt > 0.0f) {
                const float nx = nBuckle.at(std::min(x + bstep, gw - 1), y) - nBuckle.at(std::max(x - bstep, 0), y);
                const float ny = nBuckle.at(x, std::min(y + bstep, gh - 1)) - nBuckle.at(x, std::max(y - bstep, 0));
                sh = 1.0f - 0.10f * buckleAmt * (nx * blx + ny * bly);
            }
            o[WCK_SHADE] = sh;
        }
    }

    // ---- 10. the sheet -------------------------------------------------------
    WcPaper paper;
    const float toothCell = 5.0f * uF * clampf(P.toothSize, 20.0f, 500.0f) / 100.0f;
    if (PF_Err err = paper.build(P.paper, toothCell, P.lightAngle, seed + 900u, host)) return err;
    const int pox = P.paperBoils ? (int)(hash1(bseed + 5u) * 512.0f) : 0;
    const int poy = P.paperBoils ? (int)(hash1(bseed + 6u) * 512.0f) : 0;
    const float granK = clampf(P.gran / 100.0f, 0.0f, 3.0f) * (1.0f - 0.6f * wet) * 1.1f;
    const float flocK = clampf(P.floc / 100.0f, 0.0f, 2.0f);
    const float toothK = clampf(P.tooth / 100.0f, 0.0f, 2.0f);
    const float reliefK = clampf(P.relief / 100.0f, 0.0f, 3.0f) * 0.030f * (0.4f + 0.6f * std::min(toothK, 1.5f));
    const float gscale = 100.0f / clampf(P.grainSize, 25.0f, 400.0f);      // grain lookup scale vs the tooth
    const bool grainNative = std::fabs(gscale - 1.0f) < 0.01f;
    const float pencilTooth = saturate(P.pencilTooth / 100.0f);
    const float stretch = 1.0f + clampf(P.streak / 100.0f, 0.0f, 2.0f) * 7.0f;
    const float baA = (P.brushAngle - 90.0f) * kPI / 180.0f;
    const float bca = std::cos(baA), bsa = std::sin(baA);
    const float deckPx = clampf(P.deckle / 100.0f, 0.0f, 2.0f) * 0.055f * (float)h;
    const float deckR = clampf(P.deckleRough / 100.0f, 0.0f, 2.0f);
    const float invF = 1.0f / (float)f;
    const bool paintOnly = P.composite == WC_CMP_PAINT;

    float expLut[1026];
    for (int i = 0; i < 1026; ++i) expLut[i] = std::exp(-(float)i / 128.0f);   // 0..8

    if (PF_Err err = ztfx::renderRows(host, h, [&](int y) {
        PF_Pixel* dp = dst.row(y);
        const PF_Pixel* sp = src.row(std::min(y, src.h - 1));
        float v[WCK_N];
        const float gyf = std::min((y + 0.5f) * invF - 0.5f, (float)(gh - 1));
        const int gy0 = std::max(0, (int)gyf), gy1 = std::min(gy0 + 1, gh - 1);
        const float ty = clampf(gyf - gy0, 0.0f, 1.0f);
        for (int x = 0; x < w; ++x) {
            const float* c;
            if (f == 1) c = &pack[((size_t)y * gw + x) * WCK_N];
            else {
                const float gxf = std::min((x + 0.5f) * invF - 0.5f, (float)(gw - 1));
                const int gx0 = std::max(0, (int)gxf), gx1 = std::min(gx0 + 1, gw - 1);
                const float tx = clampf(gxf - gx0, 0.0f, 1.0f);
                const float* p00 = &pack[((size_t)gy0 * gw + gx0) * WCK_N];
                const float* p10 = &pack[((size_t)gy0 * gw + gx1) * WCK_N];
                const float* p01 = &pack[((size_t)gy1 * gw + gx0) * WCK_N];
                const float* p11 = &pack[((size_t)gy1 * gw + gx1) * WCK_N];
                const float w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
                for (int k = 0; k < WCK_N; ++k) v[k] = p00[k] * w00 + p10[k] * w10 + p01[k] * w01 + p11[k] * w11;
                c = v;
            }
            const int px = x + pox, py = y + poy;
            const float hp = paper.at(px, py);
            // granulation: pigment settles in the valleys; clumps a little on its own
            const float valley = grainNative ? hp : paper.bil(px * gscale + 37.0f, py * gscale + 11.0f);
            const float speck = paper.bil(py * 0.57f + 173.3f, px * 0.57f + 71.7f);
            // (a heavy wash buries the paper, so the grain fades as the load goes up)
            const float thin = 1.0f / (1.0f + 0.45f * (c[WCK_UR] + c[WCK_UG] + c[WCK_UB] + c[WCK_GR] + c[WCK_GG] + c[WCK_GB]) / 3.0f);
            float g = 1.0f + thin * (granK * c[WCK_GRAN] * ((0.5f - valley) * 1.15f + flocK * (speck - 0.5f) * 0.9f)
                                     + toothK * 0.26f * (0.5f - hp));
            if (g < 0.25f) g = 0.25f;
            // dry brush: the glaze only catches the peaks, in streaks along the stroke
            float cover = 1.0f;
            if (c[WCK_DRY] > 0.004f) {
                const float al = x * bca + y * bsa, ac = -x * bsa + y * bca;
                const float st = paper.bil(al / stretch * 0.6f + 0.21f * ac, ac * 0.6f + 91.0f);
                const float hh = saturate(0.5f + (0.5f * (hp - 0.5f) + 0.75f * (st - 0.5f)) * 2.6f);
                const float t = c[WCK_DRY] * 0.80f;
                cover = smoothstepf(t - 0.10f, t + 0.06f, hh);
            }
            float A[3] = { (c[WCK_UR] + c[WCK_GR] * cover) * g, (c[WCK_UG] + c[WCK_GG] * cover) * g,
                           (c[WCK_UB] + c[WCK_GB] * cover) * g };
            if (c[WCK_PENCIL] > 0.003f) {       // graphite catches on the tooth
                const float gate = lerpf(1.0f, smoothstepf(0.30f, 0.62f, hp + (speck - 0.5f) * 0.5f), pencilTooth);
                const float pc = c[WCK_PENCIL] * gate * 0.7f;
                A[0] += pc * kPencil[0]; A[1] += pc * kPencil[1]; A[2] += pc * kPencil[2];
            }
            float T[3];
            for (int k = 0; k < 3; ++k) {
                const float a = clampf(A[k], 0.0f, 7.99f) * 128.0f;
                const int ia = (int)a;
                T[k] = lerpf(expLut[ia], expLut[ia + 1], a - ia);
            }
            float alpha = 1.0f, pshade = c[WCK_SHADE] * (1.0f + reliefK * paper.lit(px, py) * 4.0f);
            // deckled edge: the torn, feathered boundary of a handmade sheet
            if (deckPx > 0.5f) {
                const float de = (float)std::min(std::min(x, w - 1 - x), std::min(y, h - 1 - y));
                if (de < deckPx * 2.4f) {
                    const float n = fbm2(x / (deckPx * 0.9f), y / (deckPx * 0.9f), seed + 700u) - 0.5f;
                    const float fn = paper.at(px * 3 + 9, py * 3 + 5) - 0.5f;
                    const float edge = deckPx * (0.55f + deckR * (0.95f * n + 0.22f * fn));
                    alpha = smoothstepf(0.0f, 1.0f + deckPx * 0.10f, de - edge);
                    pshade *= 1.0f - 0.10f * (1.0f - smoothstepf(0.0f, deckPx * 0.9f, de - edge));
                }
            }
            float r, gg, b, a;
            if (paintOnly) {
                const float tmin = std::min(T[0], std::min(T[1], T[2]));
                a = (1.0f - tmin);
                if (a > 1e-3f) { const float k = 1.0f / a; r = (T[0] - tmin) * k; gg = (T[1] - tmin) * k; b = (T[2] - tmin) * k; }
                else { r = gg = b = 0.0f; a = 0.0f; }
                a *= alpha;
            } else {
                r = P.paperCol[0] * pshade * T[0]; gg = P.paperCol[1] * pshade * T[1]; b = P.paperCol[2] * pshade * T[2];
                a = alpha;
            }
            const PF_Pixel& s = sp[std::min(x, src.w - 1)];
            if (origMix > 0.0f) {
                r = lerpf(r, s.red / 255.0f, origMix); gg = lerpf(gg, s.green / 255.0f, origMix);
                b = lerpf(b, s.blue / 255.0f, origMix); a = lerpf(a, s.alpha / 255.0f, origMix);
            }
            dp[x].alpha = to8(a); dp[x].red = to8(r); dp[x].green = to8(gg); dp[x].blue = to8(b);
        }
    }, 128)) return err;
    return PF_Err_NONE;
}

} // namespace ztfx

#endif // ZTFX_WATERCOLOR_H
