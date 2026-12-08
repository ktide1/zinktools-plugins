/*
 * ZTFX_PixelArt.h — footage to pixel art, the way a sprite artist would do it.
 *
 * A mosaic averages a block and stops. Pixel art is a chain of DECISIONS made
 * at the low resolution, and every stage here is one of them:
 *
 *   1. SAMPLE    Each cell is filled from a small set of sub-samples, not one
 *                average: Dominant picks the majority colour so an edge lands
 *                on one side or the other instead of going grey; Edge-Aware is
 *                detail-preserving downscaling (weight each sample by how far
 *                it is from the neighbourhood average, Weber et al. 2016);
 *                Keep Lines lets a minority of dark line-art win the cell.
 *   2. SIMPLIFY  Bilateral or median on the sub-sample image, so film grain
 *                and compression noise cannot flip a cell from frame to frame.
 *   3. GRADE     Levels / contrast / saturation, then the sprite artist's
 *                HUE-SHIFTED RAMP: shadows are pushed toward a cool tint and
 *                highlights toward a warm one, so the palette that follows is
 *                built out of ramps rather than straight dark-to-light greys.
 *   4. PALETTE   A fixed limited palette, or one cut from the picture (median
 *                cut, optionally refined by k-means in Oklab) pooled over
 *                several earlier frames so it slides instead of jumping.
 *   5. DITHER    Between the TWO palette colours that bracket the cell
 *                (pair dithering, after Yliluoma), never by adding noise:
 *                Bayer 2/4/8, a void-and-cluster blue-noise rank map, or
 *                Floyd-Steinberg. "Gradients Only" keeps flat cel fills and
 *                hard edges clean and dithers only where the picture really
 *                has a slope.
 *   6. CLEAN-UP  Orphan pixels are absorbed into their neighbours, and a
 *                one-cell outline is laid on the darker side of strong
 *                luminance edges and around the alpha silhouette. Selective
 *                outlining takes a darker palette shade of the fill it borders
 *                instead of flat black.
 *   7. HOLD      The picture updates on 2s or 3s (done by the caller choosing
 *                which frame to hand in; see pxHeldFrame).
 *   8. PRESENT   Hard nearest-neighbour cells, optional grid lines and tile
 *                bevel, a sprite-sheet layout, a scan-in reveal, and the whole
 *                grid as a plane in comp 3D with a chunkier backdrop plane
 *                behind it and floating pixels in front.
 *
 * Everything is a pure function of the frames handed in, the parameters and
 * the seed. No state is kept between frames.
 *
 * AT REST THE PLANE IS EXACT. With a neutral camera and Plane Depth 0 every
 * cell edge lands on a pixel boundary and the fast path is plain nearest
 * neighbour. Under a moving camera the cells are filtered over one output
 * pixel's footprint only (the "sharp bilinear" pixel-art filter), so they stay
 * hard-edged in perspective without crawling.
 */

#ifndef ZTFX_PIXELART_H
#define ZTFX_PIXELART_H

#include "ZTFX_Common.h"
#include "ZTFX_Geo3D.h"

namespace ztfx {
namespace zpx {

/* ------------------------------------------------------------- choices */

enum { GRID_ACROSS = 1, GRID_SIZE };
enum { SAMP_AVERAGE = 1, SAMP_DOMINANT, SAMP_EDGE, SAMP_POINT };
enum { SIMP_OFF = 1, SIMP_BILATERAL, SIMP_MEDIAN };
enum { PAL_ADAPTIVE = 1, PAL_GREEN4, PAL_GREY4, PAL_HOME16, PAL_PC16, PAL_PC4,
       PAL_CONSOLE56, PAL_MASTER64, PAL_ARCADE16, PAL_PASTEL, PAL_NEON,
       PAL_SEPIA, PAL_ONEBIT, PAL_CUSTOM, PAL_COUNT = PAL_CUSTOM };
enum { ADAPT_MEDIANCUT = 1, ADAPT_KMEANS };
enum { DITH_NONE = 1, DITH_BAYER2, DITH_BAYER4, DITH_BAYER8, DITH_BLUE, DITH_FS };
enum { OUT_OFF = 1, OUT_INSIDE, OUT_OUTSIDE };
enum { OSRC_BOTH = 1, OSRC_ALPHA, OSRC_LUMA };
enum { OCOL_SELECTIVE = 1, OCOL_SOLID, OCOL_DARKEST };
enum { REV_OFF = 1, REV_AUTO, REV_PROGRESS, REV_LOOP };
enum { RSTY_RASTER = 1, RSTY_ROWS, RSTY_COLUMNS, RSTY_REFINE, RSTY_RANDOM, RSTY_CENTRE };
enum { RFROM_FOOTAGE = 1, RFROM_BLACK, RFROM_CLEAR };
enum { LAY_SINGLE = 1, LAY_SHEET };
enum { BACK_OFF = 1, BACK_COPY, BACK_SKY, BACK_SOLID };
enum { CMP_ONLY = 1, CMP_OVER };
enum { PRE_NONE = 1, PRE_GREEN, PRE_HOME16, PRE_CONSOLE, PRE_RPG16, PRE_NEON,
       PRE_PASTEL, PRE_SEPIA, PRE_ONEBIT, PRE_PC4, PRE_TILES, PRE_SHEET,
       PRE_COUNT = PRE_SHEET };

constexpr int kMaxPal   = 64;
constexpr int kMaxPool  = 8;
constexpr int kMaxSheet = 16;
constexpr int kMaxCustom = 6;

struct C3 {
    float r = 0, g = 0, b = 0;
    C3() {}
    C3(float R, float G, float B) : r(R), g(G), b(B) {}
};
inline C3 operator+(const C3& a, const C3& b) { return C3(a.r + b.r, a.g + b.g, a.b + b.b); }
inline C3 operator-(const C3& a, const C3& b) { return C3(a.r - b.r, a.g - b.g, a.b - b.b); }
inline C3 operator*(const C3& a, float s) { return C3(a.r * s, a.g * s, a.b * s); }
inline float c3Dot(const C3& a, const C3& b) { return a.r * b.r + a.g * b.g + a.b * b.b; }
inline C3 c3Lerp(const C3& a, const C3& b, float t) {
    return C3(lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t));
}
inline C3 c3Sat(const C3& a) { return C3(saturate(a.r), saturate(a.g), saturate(a.b)); }
inline float c3Luma(const C3& c) { return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b; }
inline C3 c3Hex(uint32_t h) {
    return C3((float)((h >> 16) & 255u) / 255.0f, (float)((h >> 8) & 255u) / 255.0f,
              (float)(h & 255u) / 255.0f);
}

/* Oklab (Ottosson 2020): distances in it track what the eye calls "close",
 * which is what both the palette search and the dither pairing need. C3 is
 * reused as (L, a, b). */
inline float srgbToLinear(float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}
inline C3 toLab(const C3& s) {
    const float r = srgbToLinear(saturate(s.r));
    const float g = srgbToLinear(saturate(s.g));
    const float b = srgbToLinear(saturate(s.b));
    const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float n = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    return C3(0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * n,
              1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * n,
              0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * n);
}

/* ----------------------------------------------------------- parameters */

struct PixelArtParams {
    int   preset = PRE_NONE;
    float presetAmount = 1.0f;

    // pixel grid
    int   gridMode = GRID_ACROSS;
    float across = 240.0f;        // cells across the layer
    float pixelSize = 8.0f;       // full-resolution pixels per cell
    bool  snap = true;            // whole-pixel cells
    float wide = 1.0f;            // cell width : height
    int   sampler = SAMP_DOMINANT;
    float detail = 0.5f;
    float keepLines = 0.35f;

    // simplify & grade
    int   simplify = SIMP_BILATERAL;
    float simpAmount = 0.5f;
    float bright = 0.0f, contrast = 0.10f, sat = 0.15f;

    // palette
    int   palette = PAL_ADAPTIVE;
    float palSize = 24.0f;
    int   adaptMethod = ADAPT_KMEANS;
    float memory = 4.0f;          // earlier updates pooled into the palette
    float autoLevels = 0.30f;
    float colourBits = 5.0f;      // bits per channel of the "hardware"
    C3    bitDark = C3(0.07f, 0.06f, 0.12f);
    C3    bitLight = C3(0.93f, 0.91f, 0.80f);
    float customCount = 6.0f;
    C3    custom[kMaxCustom];

    // hue-shifted ramps
    float hueShift = 0.35f;
    C3    shadowTint = C3(0.20f, 0.28f, 0.78f);
    C3    highTint = C3(1.00f, 0.80f, 0.36f);

    // dither
    int   dither = DITH_BAYER4;
    float dithStrength = 0.60f;
    float gradOnly = 0.75f;
    float dithScale = 1.0f;
    float pairReach = 0.30f;

    // clean-up & outline
    float orphan = 1.0f;          // 0 off, 1 lone pixels, 2 tips, 3 strong
    bool  protectDither = true;
    int   outline = OUT_INSIDE;
    int   outSrc = OSRC_BOTH;
    float outThresh = 0.50f;
    int   outColMode = OCOL_SELECTIVE;
    C3    outCol = C3(0.07f, 0.05f, 0.12f);
    float outDarken = 0.45f;
    float outStrength = 1.0f;

    // animation & reveal
    float hold = 2.0f;            // frames per update (read by the caller)
    int   reveal = REV_OFF;
    float progress = 0.5f;
    float duration = 1.5f;
    int   revStyle = RSTY_RASTER;
    int   revFrom = RFROM_FOOTAGE;
    float scanGlow = 0.8f;
    C3    scanCol = C3(0.75f, 1.0f, 0.85f);
    float scanLen = 0.06f;

    // sprite sheet
    int   layout = LAY_SINGLE;
    float cols = 3.0f, rows = 3.0f;
    float sheetStep = 1.0f;       // updates between tiles (read by the caller)
    float sheetPad = 2.0f;        // cells
    C3    sheetBg = C3(0.16f, 0.30f, 0.36f);
    float sheetChecker = 0.25f;
    bool  sheetNumbers = true;

    // pixels
    float gridLines = 0.0f;
    float gridLineW = 1.0f;       // buffer pixels
    C3    gridCol = C3(0.04f, 0.04f, 0.07f);
    float bevel = 0.0f;
    float alphaThresh = 0.5f;

    // depth layers
    float planeZ = 0.0f;          // buffer pixels, + is away
    int   backdrop = BACK_COPY;
    float backZ = 600.0f;         // buffer pixels behind the plane
    float backChunk = 3.0f;       // backdrop cell = this many plane cells
    float backDim = 0.35f;
    float haze = 0.25f;
    C3    hazeCol = C3(0.36f, 0.42f, 0.62f);
    C3    skyTop = C3(0.10f, 0.12f, 0.32f);
    C3    skyBot = C3(0.95f, 0.62f, 0.50f);
    float motes = 0.0f;
    float moteZ = 350.0f;         // buffer pixels toward the viewer
    float moteSize = 2.0f;        // cells
    float moteSpeed = 0.30f;
    C3    moteCol = C3(1.0f, 0.96f, 0.80f);

    int   composite = CMP_ONLY;
    float mixOrig = 0.0f;
    uint32_t seed = 1u;
    float time = 0.0f;            // seconds
    float ds = 1.0f;              // downsample factor
    CamAE cam;
    bool  forceGeneric = false;   // test hook: skip the at-rest fast path

    PixelArtParams() {
        custom[0] = c3Hex(0x1b1530u); custom[1] = c3Hex(0x5a3a6eu);
        custom[2] = c3Hex(0xc0506au); custom[3] = c3Hex(0xf2a65au);
        custom[4] = c3Hex(0x6fc2b0u); custom[5] = c3Hex(0xf7f1d5u);
    }
};

/*
 * A preset is a set of OFFSETS from the defaults, not a lock-out: every slider
 * keeps working on top of it, and a popup the user has moved off its default
 * wins over the preset's choice. Preset Amount scales the slider offsets.
 */
inline PixelArtParams presetTarget(int id) {
    PixelArtParams t;
    switch (id) {
        case PRE_GREEN:
            t.palette = PAL_GREEN4; t.across = 160; t.dither = DITH_BAYER4;
            t.dithStrength = 0.85f; t.gradOnly = 0.35f; t.outline = OUT_OFF;
            t.gridLines = 0.35f; t.autoLevels = 0.85f; t.hueShift = 0.0f;
            t.hold = 3; t.keepLines = 0.6f;
            break;
        case PRE_HOME16:
            t.palette = PAL_HOME16; t.across = 320; t.wide = 2.0f;
            t.dither = DITH_BAYER2; t.dithStrength = 0.55f; t.gradOnly = 0.70f;
            t.outline = OUT_OFF; t.hueShift = 0.10f; t.autoLevels = 0.55f;
            t.sat = 0.30f; t.hold = 3;
            break;
        case PRE_CONSOLE:
            t.palette = PAL_CONSOLE56; t.across = 256; t.dither = DITH_NONE;
            t.outColMode = OCOL_DARKEST; t.orphan = 2; t.sat = 0.35f;
            t.contrast = 0.22f; t.hueShift = 0.15f;
            break;
        case PRE_RPG16:
            t.palSize = 32; t.across = 320; t.sampler = SAMP_EDGE;
            t.dither = DITH_BAYER8; t.dithStrength = 0.45f; t.hueShift = 0.75f;
            t.sat = 0.25f; t.detail = 0.65f;
            break;
        case PRE_NEON:
            t.palette = PAL_NEON; t.across = 200; t.dither = DITH_BLUE;
            t.dithStrength = 0.75f; t.gradOnly = 0.30f; t.outColMode = OCOL_SOLID;
            t.sat = 0.55f; t.contrast = 0.30f; t.hueShift = 0.0f;
            break;
        case PRE_PASTEL:
            t.palette = PAL_PASTEL; t.dither = DITH_NONE; t.outline = OUT_OFF;
            t.simpAmount = 0.85f; t.contrast = -0.10f; t.bright = 0.10f;
            t.hueShift = 0.15f; t.orphan = 2;
            break;
        case PRE_SEPIA:
            t.palette = PAL_SEPIA; t.across = 280; t.dither = DITH_FS;
            t.dithStrength = 0.85f; t.gradOnly = 0.0f; t.outline = OUT_OFF;
            t.autoLevels = 0.65f; t.hueShift = 0.0f; t.orphan = 0;
            break;
        case PRE_ONEBIT:
            t.palette = PAL_ONEBIT; t.across = 320; t.dither = DITH_BLUE;
            t.dithStrength = 1.0f; t.gradOnly = 0.0f; t.outline = OUT_OFF;
            t.autoLevels = 0.75f; t.keepLines = 0.8f; t.orphan = 0;
            t.hueShift = 0.0f; t.contrast = 0.25f;
            break;
        case PRE_PC4:
            t.palette = PAL_PC4; t.across = 200; t.dither = DITH_BAYER4;
            t.dithStrength = 0.9f; t.gradOnly = 0.15f; t.outline = OUT_OFF;
            t.sat = 0.45f; t.hueShift = 0.0f; t.autoLevels = 0.5f;
            break;
        case PRE_TILES:
            t.across = 96; t.palSize = 12; t.dither = DITH_NONE;
            t.gridLines = 0.5f; t.bevel = 0.6f; t.hold = 3; t.orphan = 2;
            break;
        case PRE_SHEET:
            t.layout = LAY_SHEET; t.across = 320; t.palSize = 20;
            t.dithStrength = 0.45f;
            break;
        default: break;
    }
    return t;
}

inline void resolvePreset(PixelArtParams& P) {
    if (P.preset <= PRE_NONE || P.preset > PRE_COUNT) return;
    const float amt = saturate(P.presetAmount);
    if (amt <= 0.001f) return;
    const PixelArtParams d;
    const PixelArtParams t = presetTarget(P.preset);
#define ZPX_F(f) P.f += (t.f - d.f) * amt
#define ZPX_I(f) if (P.f == d.f) P.f = t.f
    ZPX_F(across); ZPX_F(wide); ZPX_F(detail); ZPX_F(keepLines);
    ZPX_F(simpAmount); ZPX_F(bright); ZPX_F(contrast); ZPX_F(sat);
    ZPX_F(palSize); ZPX_F(autoLevels); ZPX_F(hueShift);
    ZPX_F(dithStrength); ZPX_F(gradOnly); ZPX_F(orphan);
    ZPX_F(gridLines); ZPX_F(bevel); ZPX_F(hold);
    ZPX_I(sampler); ZPX_I(palette); ZPX_I(dither); ZPX_I(outline);
    ZPX_I(outColMode); ZPX_I(layout);
#undef ZPX_F
#undef ZPX_I
    P.across = clampf(P.across, 16.0f, 1024.0f);
    P.wide = clampf(P.wide, 1.0f, 3.0f);
    P.detail = saturate(P.detail); P.keepLines = saturate(P.keepLines);
    P.simpAmount = saturate(P.simpAmount);
    P.bright = clampf(P.bright, -1.0f, 1.0f);
    P.contrast = clampf(P.contrast, -1.0f, 1.0f);
    P.sat = clampf(P.sat, -1.0f, 1.0f);
    P.palSize = clampf(P.palSize, 2.0f, (float)kMaxPal);
    P.autoLevels = saturate(P.autoLevels); P.hueShift = saturate(P.hueShift);
    P.dithStrength = saturate(P.dithStrength); P.gradOnly = saturate(P.gradOnly);
    P.orphan = clampf(P.orphan, 0.0f, 3.0f);
    P.gridLines = saturate(P.gridLines); P.bevel = saturate(P.bevel);
    P.hold = clampf(P.hold, 1.0f, 12.0f);
}

/* --------------------------------------------------------- frame timing */

// Frames per picture update, and the frame a given frame holds on.
inline int pxHoldFrames(const PixelArtParams& P) {
    return std::max(1, std::min(12, (int)(P.hold + 0.5f)));
}
inline int pxHeldFrame(int frame, int hold) {
    if (hold < 1) hold = 1;
    int q = frame / hold;
    if (frame < 0 && frame % hold != 0) --q;
    return q * hold;
}
// How many earlier updates the palette pools (0 when the palette is fixed or
// the sprite sheet already supplies earlier frames).
inline int pxPoolCount(const PixelArtParams& P) {
    if (P.palette != PAL_ADAPTIVE && P.autoLevels <= 0.001f) return 0;
    if (P.layout == LAY_SHEET) return 0;
    return std::max(0, std::min(kMaxPool, (int)(P.memory + 0.5f)));
}
inline int pxSheetTiles(const PixelArtParams& P) {
    if (P.layout != LAY_SHEET) return 0;
    const int c = std::max(1, std::min(4, (int)(P.cols + 0.5f)));
    const int r = std::max(1, std::min(4, (int)(P.rows + 0.5f)));
    return std::min(kMaxSheet, c * r);
}
inline int pxSheetStepFrames(const PixelArtParams& P) {
    return pxHoldFrames(P) * std::max(1, std::min(8, (int)(P.sheetStep + 0.5f)));
}

/*
 * The frames one render needs. `main` is the held frame the picture is made
 * from; `cur` is the live frame (what a scan-in reveals FROM, and what Over
 * Input composites onto). pool[] are earlier updates for the palette, sheet[i]
 * the frame i tiles before the newest. Any of the extras may be null.
 */
struct PixelArtFrames {
    const Img* main = nullptr;
    const Img* cur = nullptr;
    const Img* pool[kMaxPool] = {};
    int nPool = 0;
    const Img* sheet[kMaxSheet] = {};
};

struct PixelArtStats {
    int gw = 0, gh = 0;
    float cellW = 0, cellH = 0;
    int palN = 0;
    C3  pal[kMaxPal];
    bool fastPath = false;
    std::vector<uint8_t> canvas;      // gw*gh RGBA, straight alpha
};

/* ----------------------------------------------------------------- grid */

struct Grid {
    int gw = 1, gh = 1;
    float cw = 1, ch = 1;     // buffer pixels per cell
    float ox = 0, oy = 0;     // left/top of cell (0,0) in buffer pixels
};

inline Grid makeGrid(const PixelArtParams& P, int w, int h) {
    Grid G;
    const float ds = std::max(0.01f, P.ds);
    float cellFull = (P.gridMode == GRID_SIZE)
        ? P.pixelSize
        : ((float)w / ds) / std::max(8.0f, P.across);
    float wideFull = cellFull * clampf(P.wide, 1.0f, 3.0f);
    if (P.snap) {
        cellFull = std::max(1.0f, std::floor(cellFull + 0.5f));
        wideFull = std::max(1.0f, std::floor(wideFull + 0.5f));
    }
    G.ch = std::max(1.0f, cellFull * ds);
    G.cw = std::max(1.0f, wideFull * ds);
    // keep the cell count sane on huge layers
    if ((float)w / G.cw > 1024.0f) G.cw = (float)w / 1024.0f;
    if ((float)h / G.ch > 1024.0f) G.ch = (float)h / 1024.0f;
    G.gw = std::max(1, (int)std::ceil((float)w / G.cw - 1e-3f));
    G.gh = std::max(1, (int)std::ceil((float)h / G.ch - 1e-3f));
    G.ox = ((float)w - (float)G.gw * G.cw) * 0.5f;
    G.oy = ((float)h - (float)G.gh * G.ch) * 0.5f;
    if (P.snap) { G.ox = std::floor(G.ox); G.oy = std::floor(G.oy); }
    return G;
}

/* --------------------------------------------------------------- sample */

struct Cells {
    int n = 0, m = 0;
    std::vector<C3> c;        // gamma RGB 0..1
    std::vector<float> a;     // 0..1
};

inline float median9(float* v, int n) {
    std::nth_element(v, v + n / 2, v + n);
    return v[n / 2];
}

/*
 * Frame -> n x m cells. The frame is first box-averaged to ss x ss sub-samples
 * per cell (alpha-weighted), simplified there, and each cell then chooses its
 * colour from its own sub-samples.
 */
inline void sampleCells(const Img& src, int n, int m, float cw, float ch,
                        float ox, float oy, const PixelArtParams& P, Cells& out) {
    out.n = n; out.m = m;
    out.c.assign((size_t)n * m, C3());
    out.a.assign((size_t)n * m, 0.0f);
    if (n <= 0 || m <= 0 || src.w <= 0 || src.h <= 0 || !src.base) return;

    const int ss = std::max(1, std::min(4, (int)std::floor(std::min(cw, ch))));
    const int ww = n * ss, wh = m * ss;
    const size_t wn = (size_t)ww * wh;
    std::vector<float> wr(wn, 0.0f), wg(wn, 0.0f), wb(wn, 0.0f), wa(wn, 0.0f), wc(wn, 0.0f);

    std::vector<int> bx((size_t)src.w), by((size_t)src.h);
    for (int x = 0; x < src.w; ++x)
        bx[x] = std::min(ww - 1, std::max(0, (int)std::floor(((float)x + 0.5f - ox) / cw * (float)ss)));
    for (int y = 0; y < src.h; ++y)
        by[y] = std::min(wh - 1, std::max(0, (int)std::floor(((float)y + 0.5f - oy) / ch * (float)ss)));

    for (int y = 0; y < src.h; ++y) {
        const PF_Pixel* sp = src.row(y);
        const size_t ro = (size_t)by[y] * ww;
        float* pr = &wr[ro]; float* pg = &wg[ro]; float* pb = &wb[ro];
        float* pa = &wa[ro]; float* pc = &wc[ro];
        for (int x = 0; x < src.w; ++x) {
            const int i = bx[x];
            const float a = (float)sp[x].alpha;
            pr[i] += (float)sp[x].red * a;
            pg[i] += (float)sp[x].green * a;
            pb[i] += (float)sp[x].blue * a;
            pa[i] += a;
            pc[i] += 1.0f;
        }
    }
    for (size_t i = 0; i < wn; ++i) {
        if (wc[i] <= 0.0f) continue;
        const float sa = wa[i];
        if (sa > 0.0f) {
            const float inv = 1.0f / (sa * 255.0f);
            wr[i] *= inv; wg[i] *= inv; wb[i] *= inv;
        }
        wa[i] = sa / (wc[i] * 255.0f);
    }
    // sub-samples that fall wholly outside the frame copy their neighbour
    for (int y = 0; y < wh; ++y) {
        const size_t ro = (size_t)y * ww;
        int last = -1;
        for (int x = 0; x < ww; ++x) {
            if (wc[ro + x] > 0.0f) { last = x; continue; }
            if (last >= 0) {
                wr[ro + x] = wr[ro + last]; wg[ro + x] = wg[ro + last];
                wb[ro + x] = wb[ro + last]; wa[ro + x] = wa[ro + last]; wc[ro + x] = -1.0f;
            }
        }
        last = -1;
        for (int x = ww - 1; x >= 0; --x) {
            if (wc[ro + x] != 0.0f) { last = x; continue; }
            if (last >= 0) {
                wr[ro + x] = wr[ro + last]; wg[ro + x] = wg[ro + last];
                wb[ro + x] = wb[ro + last]; wa[ro + x] = wa[ro + last]; wc[ro + x] = -1.0f;
            }
        }
    }
    {
        int last = -1;
        for (int pass = 0; pass < 2; ++pass) {
            last = -1;
            for (int k = 0; k < wh; ++k) {
                const int y = pass == 0 ? k : wh - 1 - k;
                const size_t ro = (size_t)y * ww;
                if (wc[ro] != 0.0f) { last = y; continue; }
                if (last < 0) continue;
                const size_t so = (size_t)last * ww;
                for (int x = 0; x < ww; ++x) {
                    wr[ro + x] = wr[so + x]; wg[ro + x] = wg[so + x];
                    wb[ro + x] = wb[so + x]; wa[ro + x] = wa[so + x]; wc[ro + x] = -1.0f;
                }
            }
        }
    }

    /* SIMPLIFY at sub-sample resolution. */
    const float amt = saturate(P.simpAmount);
    if (P.simplify == SIMP_BILATERAL && amt > 0.01f && ss >= 1) {
        const int R = amt > 0.7f ? 3 : 2;
        const float sr = lerpf(0.05f, 0.30f, amt);
        const float inv = 1.0f / (3.0f * sr * sr);
        const int passes = amt > 0.45f ? 2 : 1;
        for (int p = 0; p < passes; ++p) {
            const std::vector<float> cr = wr, cg = wg, cb = wb;
            #pragma omp parallel for
            for (int y = 0; y < wh; ++y) {
                const int y0 = std::max(0, y - R), y1 = std::min(wh - 1, y + R);
                for (int x = 0; x < ww; ++x) {
                    const size_t i = (size_t)y * ww + x;
                    const float r0 = cr[i], g0 = cg[i], b0 = cb[i];
                    const int x0 = std::max(0, x - R), x1 = std::min(ww - 1, x + R);
                    float sR = 0, sG = 0, sB = 0, sW = 0;
                    for (int yy = y0; yy <= y1; ++yy) {
                        const size_t ro = (size_t)yy * ww;
                        for (int xx = x0; xx <= x1; ++xx) {
                            const float dr = cr[ro + xx] - r0, dg = cg[ro + xx] - g0,
                                        db = cb[ro + xx] - b0;
                            float wgt = 1.0f - (dr * dr + dg * dg + db * db) * inv;
                            if (wgt <= 0.0f) continue;
                            wgt *= wgt;
                            sR += cr[ro + xx] * wgt; sG += cg[ro + xx] * wgt;
                            sB += cb[ro + xx] * wgt; sW += wgt;
                        }
                    }
                    const float k = 1.0f / sW;       // the centre tap has weight 1
                    wr[i] = sR * k; wg[i] = sG * k; wb[i] = sB * k;
                }
            }
        }
    } else if (P.simplify == SIMP_MEDIAN && amt > 0.01f) {
        const int R = amt > 0.6f ? 2 : 1;
        const std::vector<float> cr = wr, cg = wg, cb = wb;
        #pragma omp parallel for
        for (int y = 0; y < wh; ++y) {
            float vr[25], vg[25], vb[25];
            const int y0 = std::max(0, y - R), y1 = std::min(wh - 1, y + R);
            for (int x = 0; x < ww; ++x) {
                const int x0 = std::max(0, x - R), x1 = std::min(ww - 1, x + R);
                int k = 0;
                for (int yy = y0; yy <= y1; ++yy)
                    for (int xx = x0; xx <= x1; ++xx) {
                        const size_t j = (size_t)yy * ww + xx;
                        vr[k] = cr[j]; vg[k] = cg[j]; vb[k] = cb[j]; ++k;
                    }
                const size_t i = (size_t)y * ww + x;
                const float mix = saturate(amt * 1.6f);
                wr[i] = lerpf(cr[i], median9(vr, k), mix);
                wg[i] = lerpf(cg[i], median9(vg, k), mix);
                wb[i] = lerpf(cb[i], median9(vb, k), mix);
            }
        }
    }

    /* plain means first: the average sampler's answer and the guidance image */
    const float invSS = 1.0f / (float)(ss * ss);
    for (int cy = 0; cy < m; ++cy)
        for (int cx = 0; cx < n; ++cx) {
            float sR = 0, sG = 0, sB = 0, sA = 0;
            for (int j = 0; j < ss; ++j) {
                const size_t ro = (size_t)(cy * ss + j) * ww + (size_t)cx * ss;
                for (int i = 0; i < ss; ++i) {
                    sR += wr[ro + i]; sG += wg[ro + i]; sB += wb[ro + i]; sA += wa[ro + i];
                }
            }
            const size_t ci = (size_t)cy * n + cx;
            out.c[ci] = C3(sR * invSS, sG * invSS, sB * invSS);
            out.a[ci] = sA * invSS;
        }
    if (ss < 2) return;

    const std::vector<C3> mean = out.c;
    const float detail = saturate(P.detail);
    const float keep = saturate(P.keepLines);
    const float lineFrac = lerpf(0.55f, 0.12f, keep);
    const float lambda = lerpf(0.3f, 2.0f, detail);
    const int nS = ss * ss;

    for (int cy = 0; cy < m; ++cy)
        for (int cx = 0; cx < n; ++cx) {
            const size_t ci = (size_t)cy * n + cx;
            C3 s[16]; float l[16];
            int k = 0;
            for (int j = 0; j < ss; ++j) {
                const size_t ro = (size_t)(cy * ss + j) * ww + (size_t)cx * ss;
                for (int i = 0; i < ss; ++i) {
                    s[k] = C3(wr[ro + i], wg[ro + i], wb[ro + i]);
                    l[k] = c3Luma(s[k]); ++k;
                }
            }
            const C3 M = mean[ci];
            const float Lm = c3Luma(M);
            C3 D, Lg; int nd = 0, nl = 0;
            for (int i = 0; i < nS; ++i) {
                if (l[i] < Lm) { D = D + s[i]; ++nd; } else { Lg = Lg + s[i]; ++nl; }
            }
            if (nd) D = D * (1.0f / (float)nd);
            if (nl) Lg = Lg * (1.0f / (float)nl);
            const float split = (nd && nl) ? c3Luma(Lg) - c3Luma(D) : 0.0f;

            C3 pick = M;
            if (P.sampler == SAMP_DOMINANT) {
                if (split > 0.06f) {
                    const C3 dom = nd > nl ? D : Lg;
                    pick = c3Lerp(M, dom, saturate(0.4f + detail * 1.2f));
                }
            } else if (P.sampler == SAMP_EDGE) {
                // guidance: 3x3 mean of the plain cell averages
                C3 g; int gc = 0;
                for (int yy = std::max(0, cy - 1); yy <= std::min(m - 1, cy + 1); ++yy)
                    for (int xx = std::max(0, cx - 1); xx <= std::min(n - 1, cx + 1); ++xx) {
                        g = g + mean[(size_t)yy * n + xx]; ++gc;
                    }
                g = g * (1.0f / (float)gc);
                C3 acc; float wsum = 0;
                for (int i = 0; i < nS; ++i) {
                    const C3 d = s[i] - g;
                    const float dist = std::sqrt(c3Dot(d, d)) * 0.57735f;
                    const float wgt = std::pow(dist, lambda) + 0.002f;
                    acc = acc + s[i] * wgt; wsum += wgt;
                }
                pick = acc * (1.0f / wsum);
            } else if (P.sampler == SAMP_POINT) {
                pick = s[(ss / 2) * ss + ss / 2];
            }
            // line art: a dark minority may still own the cell
            if (keep > 0.01f && split > 0.18f && nd <= nl &&
                (float)nd >= lineFrac * (float)nS) {
                pick = c3Lerp(pick, D, saturate(keep * 2.0f));
            }
            out.c[ci] = pick;
        }
}

/* ---------------------------------------------------------------- grade */

struct Grade {
    float lo = 0, hi = 1;
    float bright = 0, contrast = 0, sat = 0;
    float hueShift = 0;
    C3 shadowPush, highPush;
};

inline C3 gradeColour(C3 c, const Grade& G) {
    const float k = 1.0f / std::max(0.05f, G.hi - G.lo);
    c = C3((c.r - G.lo) * k, (c.g - G.lo) * k, (c.b - G.lo) * k);
    const float cf = G.contrast >= 0.0f ? 1.0f + G.contrast * 1.5f : 1.0f + G.contrast * 0.8f;
    const float bo = G.bright * 0.5f;
    c = C3((c.r - 0.5f) * cf + 0.5f + bo, (c.g - 0.5f) * cf + 0.5f + bo,
           (c.b - 0.5f) * cf + 0.5f + bo);
    float l = c3Luma(c);
    const float sf = 1.0f + G.sat;
    c = C3(l + (c.r - l) * sf, l + (c.g - l) * sf, l + (c.b - l) * sf);
    c = c3Sat(c);
    if (G.hueShift > 0.001f) {
        l = c3Luma(c);
        // strongest in the lower-mid shadows and upper-mid lights; pure black
        // and pure white have no room to take a tint and are left alone
        const float ws = saturate((0.5f - l) * 2.0f);
        const float wh = saturate((l - 0.5f) * 2.0f);
        const float as = ws * (1.0f - ws * 0.55f) * 1.6f;
        const float ah = wh * (1.0f - wh * 0.55f) * 1.6f;
        c = c + (G.shadowPush * as + G.highPush * ah) * (G.hueShift * 0.42f);
        c = c3Sat(c);
    }
    return c;
}

/* -------------------------------------------------------------- palette */

struct Pal {
    int n = 0;
    C3 rgb[kMaxPal];
    C3 lab[kMaxPal];
    bool ramp = false;        // matched on lightness only
};

inline C3 palKey(const Pal& pal, const C3& rgb) {
    C3 l = toLab(rgb);
    if (pal.ramp) { l.g = 0; l.b = 0; }
    return l;
}
inline void palFinish(Pal& pal) {
    for (int i = 0; i < pal.n; ++i) pal.lab[i] = palKey(pal, pal.rgb[i]);
    // darkest first; insertion sort keeps equal entries in a fixed order
    for (int i = 1; i < pal.n; ++i) {
        const C3 r = pal.rgb[i], l = pal.lab[i];
        int j = i - 1;
        while (j >= 0 && pal.lab[j].r > l.r) {
            pal.rgb[j + 1] = pal.rgb[j]; pal.lab[j + 1] = pal.lab[j]; --j;
        }
        pal.rgb[j + 1] = r; pal.lab[j + 1] = l;
    }
}
inline int palNearest(const Pal& pal, const C3& key) {
    int best = 0; float bd = 1e30f;
    for (int i = 0; i < pal.n; ++i) {
        const C3 d = pal.lab[i] - key;
        const float e = c3Dot(d, d);
        if (e < bd) { bd = e; best = i; }
    }
    return best;
}
inline void palAdd(Pal& pal, uint32_t hex) {
    if (pal.n < kMaxPal) pal.rgb[pal.n++] = c3Hex(hex);
}

inline void fixedPalette(const PixelArtParams& P, Pal& pal) {
    pal.n = 0; pal.ramp = false;
    switch (P.palette) {
        case PAL_GREEN4: {
            static const uint32_t k[] = { 0x0d2b12u, 0x2f6030u, 0x86a61eu, 0xc6d84au };
            for (uint32_t h : k) palAdd(pal, h);
            pal.ramp = true;
        } break;
        case PAL_GREY4: {
            static const uint32_t k[] = { 0x1a1c18u, 0x5a5e54u, 0xa3a898u, 0xe3e6d5u };
            for (uint32_t h : k) palAdd(pal, h);
            pal.ramp = true;
        } break;
        case PAL_HOME16: {
            static const uint32_t k[] = {
                0x000000u, 0xffffffu, 0x813338u, 0x75cec8u, 0x8e3c97u, 0x56ac4du,
                0x2e2c9bu, 0xedf171u, 0x8e5029u, 0x553800u, 0xc46c71u, 0x4a4a4au,
                0x7b7b7bu, 0xa9ff9fu, 0x706debu, 0xb2b2b2u };
            for (uint32_t h : k) palAdd(pal, h);
        } break;
        case PAL_PC16:
            for (int i = 0; i < 16; ++i) {
                const uint32_t base = (i & 8) ? 0x55u : 0x00u;
                uint32_t r = ((i & 4) ? 0xaau : 0u) + base;
                uint32_t g = ((i & 2) ? 0xaau : 0u) + base;
                const uint32_t b = ((i & 1) ? 0xaau : 0u) + base;
                if (i == 6) g = 0x55u;                  // dark yellow reads as brown
                palAdd(pal, (r << 16) | (g << 8) | b);
            }
            break;
        case PAL_PC4: {
            static const uint32_t k[] = { 0x000000u, 0x55ffffu, 0xff55ffu, 0xffffffu };
            for (uint32_t h : k) palAdd(pal, h);
        } break;
        case PAL_CONSOLE56: {
            // four brightness tiers of twelve hues, built in a luma/chroma
            // space the way a composite-video console makes its colours
            static const float tierY[4] = { 0.27f, 0.48f, 0.72f, 0.89f };
            static const float tierS[4] = { 0.30f, 0.34f, 0.27f, 0.13f };
            for (int t = 0; t < 4; ++t)
                for (int hh = 0; hh < 12; ++hh) {
                    const float th = ((float)hh * 30.0f + 15.0f) * kPI / 180.0f;
                    const float I = tierS[t] * std::cos(th), Q = tierS[t] * std::sin(th);
                    const C3 c = c3Sat(C3(tierY[t] + 0.956f * I + 0.621f * Q,
                                          tierY[t] - 0.272f * I - 0.647f * Q,
                                          tierY[t] - 1.106f * I + 1.703f * Q));
                    if (pal.n < kMaxPal) pal.rgb[pal.n++] = c;
                }
            static const uint32_t g[] = { 0x000000u, 0x2c2c2cu, 0x606060u, 0x9a9a9au,
                                          0xc8c8c8u, 0xffffffu, 0x0c1038u, 0x38100cu };
            for (uint32_t h : g) palAdd(pal, h);
        } break;
        case PAL_MASTER64:
            for (int r = 0; r < 4; ++r)
                for (int g = 0; g < 4; ++g)
                    for (int b = 0; b < 4; ++b)
                        palAdd(pal, ((uint32_t)(r * 85) << 16) | ((uint32_t)(g * 85) << 8) |
                                    (uint32_t)(b * 85));
            break;
        case PAL_ARCADE16: {
            static const uint32_t k[] = {
                0x14121fu, 0x3a2a4du, 0x7a3048u, 0xc8483cu, 0xf08a3cu, 0xf8d060u,
                0xf6f0d8u, 0x9cd65au, 0x3c9a5au, 0x1f5c5eu, 0x2a3f8au, 0x3f7fd8u,
                0x6cc8f0u, 0xd870a8u, 0x8a8f9cu, 0x4a4f60u };
            for (uint32_t h : k) palAdd(pal, h);
        } break;
        case PAL_PASTEL: {
            static const uint32_t k[] = {
                0x4a4458u, 0x6f7fa8u, 0x8d86a8u, 0xf7c6c7u, 0xfbe3c2u, 0xfff6c9u,
                0xcdeccbu, 0xb5e3e0u, 0xbcd4f2u, 0xd3c4f0u, 0xf3c4e6u, 0xfffaf2u };
            for (uint32_t h : k) palAdd(pal, h);
        } break;
        case PAL_NEON: {
            static const uint32_t k[] = {
                0x0a0618u, 0x2a0f52u, 0xff2a6du, 0xff7a1au, 0xfff01fu, 0x39ff88u,
                0x05d9e8u, 0x2e6bffu, 0xb14bffu, 0xf5f5ffu };
            for (uint32_t h : k) palAdd(pal, h);
        } break;
        case PAL_SEPIA: {
            const C3 c0(0.10f, 0.065f, 0.04f), c1(0.56f, 0.42f, 0.27f), c2(0.97f, 0.92f, 0.80f);
            for (int i = 0; i < 8; ++i) {
                const float t = (float)i / 7.0f;
                pal.rgb[pal.n++] = t < 0.5f ? c3Lerp(c0, c1, t * 2.0f)
                                            : c3Lerp(c1, c2, (t - 0.5f) * 2.0f);
            }
            pal.ramp = true;
        } break;
        case PAL_ONEBIT:
            pal.rgb[pal.n++] = P.bitDark; pal.rgb[pal.n++] = P.bitLight;
            pal.ramp = true;
            break;
        case PAL_CUSTOM:
        default: {
            const int n = std::max(2, std::min(kMaxCustom, (int)(P.customCount + 0.5f)));
            for (int i = 0; i < n; ++i) pal.rgb[pal.n++] = P.custom[i];
        } break;
    }
    palFinish(pal);
}

struct Bin { C3 rgb; C3 lab; float w = 0; };

/*
 * Median cut over the occupied histogram bins, then (K-Means) a few Lloyd
 * iterations in Oklab. Median cut alone gives the even, slightly flat palette
 * of an indexed-colour paint program; the refinement pulls entries onto the
 * colours the picture actually spends area on.
 */
inline void adaptivePalette(std::vector<Bin>& bins, int K, int method, Pal& pal) {
    pal.n = 0; pal.ramp = false;
    K = std::max(2, std::min(kMaxPal, K));
    const int nb = (int)bins.size();
    if (nb == 0) {
        pal.rgb[pal.n++] = C3(0, 0, 0); pal.rgb[pal.n++] = C3(1, 1, 1);
        palFinish(pal); return;
    }
    std::vector<int> order((size_t)nb);
    for (int i = 0; i < nb; ++i) order[i] = i;
    struct Box { int lo, hi; };
    std::vector<Box> boxes;
    boxes.push_back({ 0, nb });
    static const float axW[3] = { 0.80f, 1.00f, 0.60f };
    while ((int)boxes.size() < K) {
        int best = -1, bestAxis = 0; float bestScore = 0.0f;
        for (int b = 0; b < (int)boxes.size(); ++b) {
            if (boxes[b].hi - boxes[b].lo < 2) continue;
            float mn[3] = { 9, 9, 9 }, mx[3] = { -9, -9, -9 }, wsum = 0;
            for (int i = boxes[b].lo; i < boxes[b].hi; ++i) {
                const Bin& q = bins[order[i]];
                const float v[3] = { q.rgb.r, q.rgb.g, q.rgb.b };
                for (int a = 0; a < 3; ++a) { mn[a] = std::min(mn[a], v[a]); mx[a] = std::max(mx[a], v[a]); }
                wsum += q.w;
            }
            int axis = 0; float ext = 0;
            for (int a = 0; a < 3; ++a) {
                const float e = (mx[a] - mn[a]) * axW[a];
                if (e > ext) { ext = e; axis = a; }
            }
            const float score = ext * std::sqrt(wsum);
            if (score > bestScore) { bestScore = score; best = b; bestAxis = axis; }
        }
        if (best < 0 || bestScore <= 0.0f) break;
        const Box bx = boxes[best];
        const int axis = bestAxis;
        std::sort(order.begin() + bx.lo, order.begin() + bx.hi,
                  [&bins, axis](int a, int b) {
                      const float va = axis == 0 ? bins[a].rgb.r : (axis == 1 ? bins[a].rgb.g : bins[a].rgb.b);
                      const float vb = axis == 0 ? bins[b].rgb.r : (axis == 1 ? bins[b].rgb.g : bins[b].rgb.b);
                      return va != vb ? va < vb : a < b;
                  });
        float total = 0;
        for (int i = bx.lo; i < bx.hi; ++i) total += bins[order[i]].w;
        float run = 0; int cut = bx.lo + 1;
        for (int i = bx.lo; i < bx.hi - 1; ++i) {
            run += bins[order[i]].w;
            cut = i + 1;
            if (run >= total * 0.5f) break;
        }
        boxes[best] = { bx.lo, cut };
        boxes.push_back({ cut, bx.hi });
    }
    const int n = (int)boxes.size();
    std::vector<C3> cen((size_t)n);
    for (int b = 0; b < n; ++b) {
        C3 s; float wsum = 0;
        for (int i = boxes[b].lo; i < boxes[b].hi; ++i) {
            const Bin& q = bins[order[i]];
            s = s + q.rgb * q.w; wsum += q.w;
        }
        cen[b] = s * (1.0f / std::max(1e-6f, wsum));
    }
    if (method == ADAPT_KMEANS) {
        std::vector<C3> lab((size_t)n), acc((size_t)n);
        std::vector<float> aw((size_t)n);
        for (int it = 0; it < 8; ++it) {
            for (int b = 0; b < n; ++b) { lab[b] = toLab(cen[b]); acc[b] = C3(); aw[b] = 0; }
            for (int i = 0; i < nb; ++i) {
                int bi = 0; float bd = 1e30f;
                for (int b = 0; b < n; ++b) {
                    const C3 d = lab[b] - bins[i].lab;
                    const float e = c3Dot(d, d);
                    if (e < bd) { bd = e; bi = b; }
                }
                acc[bi] = acc[bi] + bins[i].rgb * bins[i].w; aw[bi] += bins[i].w;
            }
            for (int b = 0; b < n; ++b)
                if (aw[b] > 0.0f) cen[b] = acc[b] * (1.0f / aw[b]);
        }
    }
    for (int b = 0; b < n; ++b) pal.rgb[pal.n++] = cen[b];
    palFinish(pal);
}

/* --------------------------------------------------------------- dither */

// Bayer threshold of a (2^k)x(2^k) matrix, in (0,1).
inline float bayerThr(int x, int y, int k) {
    int v = 0;
    for (int b = 0; b < k; ++b) {
        const int xb = ((x ^ y) >> b) & 1, yb = (y >> b) & 1;
        v |= (xb << (2 * (k - b - 1) + 1)) | (yb << (2 * (k - b - 1)));
    }
    return ((float)v + 0.5f) / (float)(1 << (2 * k));
}

constexpr int kBlueN = 32;

/*
 * A 32x32 blue-noise rank map by progressive void filling: each new point goes
 * where the accumulated (toroidal gaussian) energy of the points so far is
 * lowest, and its insertion order is its threshold. That is the "void" half of
 * void-and-cluster, which is enough to give thresholds whose every level set
 * is evenly spread with no grid structure. Built per render (about a million
 * operations) so nothing is cached between frames.
 */
inline void makeBlueRanks(uint32_t seed, std::vector<float>& thr) {
    const int N = kBlueN, NN = N * N;
    thr.assign((size_t)NN, 0.0f);
    std::vector<float> e((size_t)NN);
    for (int i = 0; i < NN; ++i) e[i] = hash2((uint32_t)i, seed * 7919u + 13u) * 1e-3f;
    float kern[11][11];
    for (int j = -5; j <= 5; ++j)
        for (int i = -5; i <= 5; ++i)
            kern[j + 5][i + 5] = std::exp(-(float)(i * i + j * j) / (2.0f * 1.9f * 1.9f));
    for (int rank = 0; rank < NN; ++rank) {
        int bi = 0; float be = 1e30f;
        for (int i = 0; i < NN; ++i) if (e[i] < be) { be = e[i]; bi = i; }
        thr[bi] = ((float)rank + 0.5f) / (float)NN;
        e[bi] = 1e30f;
        const int bx = bi % N, byy = bi / N;
        for (int j = -5; j <= 5; ++j) {
            const int yy = (byy + j + N) % N;
            for (int i = -5; i <= 5; ++i) {
                const int xx = (bx + i + N) % N;
                float& t = e[(size_t)yy * N + xx];
                if (t < 1e29f) t += kern[j + 5][i + 5];
            }
        }
    }
}

/*
 * Cells -> palette indices, cleaned and outlined, written as RGBA.
 * 255 in the index plane means "transparent cell".
 */
inline void quantiseCells(const Cells& cells, const Pal& pal, const PixelArtParams& P,
                          const std::vector<float>& blue, uint8_t* rgba, int stride) {
    const int n = cells.n, m = cells.m;
    const size_t N = (size_t)n * m;
    if (n <= 0 || m <= 0 || pal.n <= 0) return;
    const float aT = clampf(P.alphaThresh, 0.02f, 0.98f);

    std::vector<C3> key(N);
    std::vector<uint8_t> idx(N, 255), dith(N, 0);
    for (size_t i = 0; i < N; ++i) key[i] = palKey(pal, cells.c[i]);

    /* where is the picture a GRADIENT? Steps bigger than an edge are thrown
     * away, then the signed steps are averaged: noise cancels, a slope adds. */
    const float strength = saturate(P.dithStrength);
    std::vector<float> mask;
    const bool wantDither = P.dither != DITH_NONE && strength > 0.005f && pal.n > 1;
    if (wantDither) {
        mask.assign(N, 1.0f);
        const float go = saturate(P.gradOnly);
        if (go > 0.005f) {
            Plane gx, gy; gx.init(n, m); gy.init(n, m);
            std::vector<uint8_t> ex(N, 0), ey(N, 0);     // an edge to the right / below
            const float edgeT = 0.025f;
            for (int y = 0; y < m; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t i = (size_t)y * n + x;
                    const float L = key[i].r;
                    if (x + 1 < n) {
                        const float d = key[i + 1].r - L;
                        if (std::fabs(d) > edgeT) ex[i] = 1; else gx.v[i] = d;
                    }
                    if (y + 1 < m) {
                        const float d = key[i + (size_t)n].r - L;
                        if (std::fabs(d) > edgeT) ey[i] = 1; else gy.v[i] = d;
                    }
                }
            // and keep dither two cells clear of any hard edge: the soft
            // roll-off of an anti-aliased outline is not a gradient
            std::vector<uint8_t> touch(N, 0);
            for (int y = 0; y < m; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t i = (size_t)y * n + x;
                    if (ex[i] || ey[i] || (x > 0 && ex[i - 1]) || (y > 0 && ey[i - (size_t)n]))
                        touch[i] = 1;
                }
            // the roll-off cells do not vote on anyone else's slope either
            for (int y = 0; y < m; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t i = (size_t)y * n + x;
                    if (x + 1 < n && (touch[i] || touch[i + 1])) { ex[i] = 1; gx.v[i] = 0.0f; }
                    if (y + 1 < m && (touch[i] || touch[i + (size_t)n])) { ey[i] = 1; gy.v[i] = 0.0f; }
                }
            // average along runs that STOP at an edge, so a flat fill never
            // borrows the slope of the gradient next door
            const int RR = 3;
            for (int pl = 0; pl < 2; ++pl) {
                Plane& g = pl ? gy : gx;
                Plane t; t.init(n, m);
                for (int y = 0; y < m; ++y)
                    for (int x = 0; x < n; ++x) {
                        const size_t ro = (size_t)y * n;
                        float sum = g.v[ro + x]; int c = 1;
                        for (int k = 1; k <= RR; ++k) {
                            const int xx = x - k;
                            if (xx < 0 || ex[ro + xx]) break;
                            sum += g.v[ro + xx]; ++c;
                        }
                        for (int k = 1; k <= RR; ++k) {
                            const int xx = x + k;
                            if (xx >= n || ex[ro + xx - 1]) break;
                            sum += g.v[ro + xx]; ++c;
                        }
                        t.v[ro + x] = sum / (float)c;
                    }
                for (int y = 0; y < m; ++y)
                    for (int x = 0; x < n; ++x) {
                        float sum = t.v[(size_t)y * n + x]; int c = 1;
                        for (int k = 1; k <= RR; ++k) {
                            const int yy = y - k;
                            if (yy < 0 || ey[(size_t)yy * n + x]) break;
                            sum += t.v[(size_t)yy * n + x]; ++c;
                        }
                        for (int k = 1; k <= RR; ++k) {
                            const int yy = y + k;
                            if (yy >= m || ey[(size_t)(yy - 1) * n + x]) break;
                            sum += t.v[(size_t)yy * n + x]; ++c;
                        }
                        g.v[(size_t)y * n + x] = sum / (float)c;
                    }
            }
            for (int y = 0; y < m; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t i = (size_t)y * n + x;
                    bool near = false;
                    for (int j = -1; j <= 1 && !near; ++j)
                        for (int k = -1; k <= 1 && !near; ++k) {
                            const int xx = x + k, yy = y + j;
                            if (xx < 0 || yy < 0 || xx >= n || yy >= m) continue;
                            if (touch[(size_t)yy * n + xx]) near = true;
                        }
                    const float g = std::sqrt(gx.v[i] * gx.v[i] + gy.v[i] * gy.v[i]);
                    const float gm = near ? 0.0f : smoothstepf(0.0007f, 0.0028f, g);
                    mask[i] = lerpf(1.0f, gm, go);
                }
        }
    }

    const int dsc = std::max(1, std::min(4, (int)(P.dithScale + 0.5f)));
    // how far apart two colours may be and still be dithered together; every
    // colour may always reach its own nearest neighbour, or a two-ink palette
    // could never dither at all
    const float reach = lerpf(0.06f, 0.70f, saturate(P.pairReach));
    float reach2[kMaxPal];
    for (int i = 0; i < pal.n; ++i) {
        float nn = 1e30f;
        for (int j = 0; j < pal.n; ++j) {
            if (j == i) continue;
            const C3 d = pal.lab[j] - pal.lab[i];
            const float e = c3Dot(d, d);
            if (e > 1e-8f) nn = std::min(nn, e);
        }
        reach2[i] = std::max(reach * reach, nn < 1e29f ? nn * 1.69f : 0.0f);
    }

    if (wantDither && P.dither == DITH_FS) {
        std::vector<C3> err(N);
        for (int y = 0; y < m; ++y) {
            const bool rev = (y & 1) != 0;
            for (int k = 0; k < n; ++k) {
                const int x = rev ? n - 1 - k : k;
                const size_t i = (size_t)y * n + x;
                if (cells.a[i] < aT) continue;
                const float s = strength * mask[i];
                const C3 want = key[i] + err[i];
                const int pi = palNearest(pal, want);
                idx[i] = (uint8_t)pi;
                if (s <= 0.01f) continue;
                dith[i] = 1;
                C3 e = (want - pal.lab[pi]) * s;
                e = C3(clampf(e.r, -0.25f, 0.25f), clampf(e.g, -0.25f, 0.25f),
                       clampf(e.b, -0.25f, 0.25f));
                const int dir = rev ? -1 : 1;
                const int xa = x + dir, xb = x - dir;
                if (xa >= 0 && xa < n) err[i + dir] = err[i + dir] + e * (7.0f / 16.0f);
                if (y + 1 < m) {
                    const size_t j = i + (size_t)n;
                    if (xb >= 0 && xb < n) err[j - dir] = err[j - dir] + e * (3.0f / 16.0f);
                    err[j] = err[j] + e * (5.0f / 16.0f);
                    if (xa >= 0 && xa < n) err[j + dir] = err[j + dir] + e * (1.0f / 16.0f);
                }
            }
        }
    } else {
        const int bk = P.dither == DITH_BAYER2 ? 1 : (P.dither == DITH_BAYER4 ? 2 : 3);
        for (int y = 0; y < m; ++y)
            for (int x = 0; x < n; ++x) {
                const size_t i = (size_t)y * n + x;
                if (cells.a[i] < aT) continue;
                const C3 c = key[i];
                const int i1 = palNearest(pal, c);
                idx[i] = (uint8_t)i1;
                if (!wantDither) continue;
                const float s = strength * mask[i];
                if (s <= 0.01f) continue;
                // the partner: the palette colour that, mixed with the
                // nearest one, lands closest to the cell
                const C3 p1 = pal.lab[i1];
                const C3 dc = c - p1;
                int i2 = -1; float bestE = c3Dot(dc, dc), bestT = 0;
                for (int j = 0; j < pal.n; ++j) {
                    if (j == i1) continue;
                    const C3 v = pal.lab[j] - p1;
                    const float vv = c3Dot(v, v);
                    if (vv > reach2[i1] || vv < 1e-8f) continue;
                    const float t = clampf(c3Dot(dc, v) / vv, 0.0f, 0.5f);
                    if (t <= 0.0f) continue;
                    const C3 r = dc - v * t;
                    const float e = c3Dot(r, r) + vv * 0.01f * t;
                    if (e < bestE) { bestE = e; i2 = j; bestT = t; }
                }
                if (i2 < 0) continue;
                // canonical order (lower index = darker) so the pattern does
                // not flip phase where the nearest colour changes over
                const int ia = std::min(i1, i2), ib = std::max(i1, i2);
                float q = (i1 == ia) ? bestT : 1.0f - bestT;      // share of ib
                q = 0.5f + (q - 0.5f) / s;
                if (q <= 0.0f || q >= 1.0f) { idx[i] = (uint8_t)(q <= 0.0f ? ia : ib); continue; }
                float thr;
                if (P.dither == DITH_BLUE && !blue.empty())
                    thr = blue[(size_t)((y / dsc) % kBlueN) * kBlueN + (size_t)((x / dsc) % kBlueN)];
                else
                    thr = bayerThr(x / dsc, y / dsc, bk);
                idx[i] = (uint8_t)(q > thr ? ib : ia);
                dith[i] = 1;
            }
    }

    /* CLEAN-UP: a cell with too few neighbours of its own colour is absorbed
     * into the colour most of its neighbours share. */
    const int level = (int)(clampf(P.orphan, 0.0f, 3.0f) + 0.5f);
    if (level > 0) {
        const int passes = level >= 3 ? 2 : 1;
        for (int p = 0; p < passes; ++p) {
            const std::vector<uint8_t> prev = idx;
            for (int y = 0; y < m; ++y)
                for (int x = 0; x < n; ++x) {
                    const size_t i = (size_t)y * n + x;
                    const uint8_t me = prev[i];
                    if (me == 255) continue;
                    if (P.protectDither && dith[i]) continue;
                    uint8_t nb[8]; int cnt = 0, same = 0;
                    for (int j = -1; j <= 1; ++j)
                        for (int k = -1; k <= 1; ++k) {
                            if (!j && !k) continue;
                            const int xx = x + k, yy = y + j;
                            if (xx < 0 || yy < 0 || xx >= n || yy >= m) continue;
                            const uint8_t v = prev[(size_t)yy * n + xx];
                            if (v == 255) continue;
                            nb[cnt++] = v;
                            if (v == me) ++same;
                        }
                    if (same >= level || cnt < 3) continue;
                    int bestC = 0; uint8_t bestV = me; float bestD = 1e30f;
                    for (int a = 0; a < cnt; ++a) {
                        if (nb[a] == me) continue;
                        int c = 0;
                        for (int b = 0; b < cnt; ++b) if (nb[b] == nb[a]) ++c;
                        const C3 d = pal.lab[nb[a]] - pal.lab[me];
                        const float dd = c3Dot(d, d);
                        if (c > bestC || (c == bestC && dd < bestD)) { bestC = c; bestV = nb[a]; bestD = dd; }
                    }
                    if (bestC >= 2) idx[i] = bestV;
                }
        }
    }

    /* write fills */
    for (size_t i = 0; i < N; ++i) {
        uint8_t* o = rgba + i / (size_t)n * (size_t)stride + (i % (size_t)n) * 4;
        if (idx[i] == 255) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
        const C3& c = pal.rgb[idx[i]];
        o[0] = to8(c.r); o[1] = to8(c.g); o[2] = to8(c.b); o[3] = 255;
    }

    /* OUTLINE */
    if (P.outline == OUT_OFF || P.outStrength <= 0.005f) return;
    const float T = lerpf(0.36f, 0.05f, saturate(P.outThresh));
    const float T2 = T * T;
    const bool useAlpha = P.outSrc != OSRC_LUMA;
    const bool useLuma = P.outSrc != OSRC_ALPHA && P.outline == OUT_INSIDE;
    const float os = saturate(P.outStrength);
    const float dk = saturate(P.outDarken) * os;
    static const int ox4[4] = { 1, -1, 0, 0 }, oy4[4] = { 0, 0, 1, -1 };
    auto lineColour = [&](int fill) -> C3 {
        const C3 base = pal.rgb[fill];
        if (P.outColMode == OCOL_DARKEST) return c3Lerp(base, pal.rgb[0], os);
        if (P.outColMode == OCOL_SOLID) {
            const int s = palNearest(pal, palKey(pal, c3Lerp(base, P.outCol, os)));
            return pal.rgb[s];
        }
        // selective: the nearest palette shade that is clearly darker than
        // the fill it borders
        const C3 want = palKey(pal, base * (1.0f - dk));
        const float Lf = pal.lab[fill].r;
        int best = -1; float bd = 1e30f;
        for (int j = 0; j < pal.n; ++j) {
            if (pal.lab[j].r > Lf - 0.03f) continue;
            const C3 d = pal.lab[j] - want;
            const float e = c3Dot(d, d);
            if (e < bd) { bd = e; best = j; }
        }
        return best >= 0 ? pal.rgb[best] : base;
    };
    for (int y = 0; y < m; ++y)
        for (int x = 0; x < n; ++x) {
            const size_t i = (size_t)y * n + x;
            uint8_t* o = rgba + (size_t)y * stride + (size_t)x * 4;
            if (P.outline == OUT_OUTSIDE) {
                if (idx[i] != 255 || !useAlpha) continue;
                int fill = -1;
                for (int d = 0; d < 4 && fill < 0; ++d) {
                    const int xx = x + ox4[d], yy = y + oy4[d];
                    if (xx < 0 || yy < 0 || xx >= n || yy >= m) continue;
                    if (idx[(size_t)yy * n + xx] != 255) fill = idx[(size_t)yy * n + xx];
                }
                if (fill < 0) continue;
                const C3 c = lineColour(fill);
                o[0] = to8(c.r); o[1] = to8(c.g); o[2] = to8(c.b); o[3] = 255;
                continue;
            }
            if (idx[i] == 255) continue;
            bool edge = false;
            for (int d = 0; d < 4 && !edge; ++d) {
                const int xx = x + ox4[d], yy = y + oy4[d];
                if (xx < 0 || yy < 0 || xx >= n || yy >= m) continue;
                const size_t j = (size_t)yy * n + xx;
                if (idx[j] == 255) { edge = useAlpha; continue; }
                if (!useLuma) continue;
                if (key[i].r >= key[j].r - 0.02f) continue;     // only the darker side
                const C3 dd = key[i] - key[j];
                if (c3Dot(dd, dd) > T2) edge = true;
            }
            if (!edge) continue;
            const C3 c = lineColour(idx[i]);
            o[0] = to8(c.r); o[1] = to8(c.g); o[2] = to8(c.b);
        }
}

/* ----------------------------------------------------------- the render */

static const uint8_t kDigit3x5[10][5] = {
    {7,5,5,5,7}, {2,6,2,2,7}, {7,1,7,4,7}, {7,1,7,1,7}, {5,5,7,1,1},
    {7,4,7,1,7}, {7,4,7,5,7}, {7,1,2,2,2}, {7,5,7,5,7}, {7,5,7,1,7} };

inline bool camIsNeutral(const CamAE& c) {
    if (!c.hasCamera) return true;
    const float e = 1e-4f;
    return std::fabs(c.px - c.cx) < 1e-2f && std::fabs(c.py - c.cy) < 1e-2f &&
           std::fabs(c.pz + c.dist) < 1e-2f &&
           std::fabs(c.xx - 1) < e && std::fabs(c.yy - 1) < e && std::fabs(c.zz - 1) < e &&
           std::fabs(c.xy) < e && std::fabs(c.xz) < e && std::fabs(c.yx) < e &&
           std::fabs(c.yz) < e && std::fabs(c.zx) < e && std::fabs(c.zy) < e;
}

// The pixel-art texture filter: hard cells, with the transition between two
// cells exactly one output-pixel footprint wide.
inline void sharpTaps(float g, float fw, int& i0, float& w1) {
    const float fl = std::floor(g);
    const float f = g - fl;
    fw = std::max(fw, 1e-5f);
    const float t = clampf(f / fw, 0.0f, 0.5f) + clampf((f - 1.0f) / fw + 0.5f, 0.0f, 0.5f);
    const float s = fl + t - 0.5f;
    const float sf = std::floor(s);
    i0 = (int)sf;
    w1 = s - sf;
}

inline void renderPixelArt(const PixelArtParams& P, const PixelArtFrames& F, Img& dst,
                           PixelArtStats* stats = nullptr) {
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0 || !dst.base) return;
    const Img* mainP = F.main ? F.main : F.cur;
    if (!mainP || !mainP->base || mainP->w <= 0 || mainP->h <= 0) {
        for (int y = 0; y < h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)w);
        return;
    }
    const Img& mainF = *mainP;
    const Img& curF = (F.cur && F.cur->base) ? *F.cur : mainF;
    const float aT = clampf(P.alphaThresh, 0.02f, 0.98f);

    const Grid G = makeGrid(P, w, h);
    const int gw = G.gw, gh = G.gh;
    const size_t GN = (size_t)gw * gh;

    /* ---- layout: one picture, or a sheet of earlier frames */
    struct Tile { int x, y, n, m, age; };
    std::vector<Tile> tiles;
    const int pad = std::max(0, std::min(16, (int)(P.sheetPad + 0.5f)));
    int cols = 1, rows = 1;
    bool sheet = false;
    if (P.layout == LAY_SHEET) {
        cols = std::max(1, std::min(4, (int)(P.cols + 0.5f)));
        rows = std::max(1, std::min(4, (int)(P.rows + 0.5f)));
        const int tw = (gw - pad * (cols + 1)) / cols;
        const int th = (gh - pad * (rows + 1)) / rows;
        if (tw >= 6 && th >= 6) {
            sheet = true;
            int sw = tw, sh = (int)((float)tw * (float)gh / (float)gw + 0.5f);
            if (sh > th) { sh = th; sw = (int)((float)th * (float)gw / (float)gh + 0.5f); }
            sw = std::max(4, std::min(tw, sw)); sh = std::max(4, std::min(th, sh));
            const int total = std::min(kMaxSheet, cols * rows);
            const int offX = (gw - (cols * tw + (cols + 1) * pad)) / 2;
            const int offY = (gh - (rows * th + (rows + 1) * pad)) / 2;
            for (int k = 0; k < total; ++k) {
                Tile t;
                const int cx = k % cols, cy = k / cols;
                t.x = offX + pad + cx * (tw + pad) + (tw - sw) / 2;
                t.y = offY + pad + cy * (th + pad) + (th - sh) / 2;
                t.n = sw; t.m = sh; t.age = total - 1 - k;
                tiles.push_back(t);
            }
        }
    }
    if (!sheet) tiles.push_back({ 0, 0, gw, gh, 0 });

    /* ---- sample every tile */
    std::vector<Cells> cells(tiles.size());
    for (size_t k = 0; k < tiles.size(); ++k) {
        const Tile& t = tiles[k];
        if (!sheet) {
            sampleCells(mainF, gw, gh, G.cw, G.ch, G.ox, G.oy, P, cells[k]);
        } else {
            const Img* f = nullptr;
            for (int a = t.age; a >= 0 && !f; --a) {
                const Img* c = a == 0 ? &mainF : F.sheet[a];
                if (c && c->base && c->w == mainF.w && c->h == mainF.h) f = c;
            }
            if (!f) f = &mainF;
            sampleCells(*f, t.n, t.m, (float)f->w / (float)t.n, (float)f->h / (float)t.m,
                        0.0f, 0.0f, P, cells[k]);
        }
    }

    /* ---- earlier frames, point sampled at the cell centres, for the palette */
    std::vector<C3> poolS;
    if (!sheet) {
        for (int k = 0; k < F.nPool && k < kMaxPool; ++k) {
            const Img* f = F.pool[k];
            if (!f || !f->base || f->w != mainF.w || f->h != mainF.h) continue;
            for (int cy = 0; cy < gh; ++cy) {
                const int sy = std::min(f->h - 1, std::max(0, (int)(G.oy + ((float)cy + 0.5f) * G.ch)));
                const PF_Pixel* sp = f->row(sy);
                for (int cx = 0; cx < gw; ++cx) {
                    const int sx = std::min(f->w - 1, std::max(0, (int)(G.ox + ((float)cx + 0.5f) * G.cw)));
                    if ((float)sp[sx].alpha < aT * 255.0f) continue;
                    poolS.push_back(C3((float)sp[sx].red / 255.0f, (float)sp[sx].green / 255.0f,
                                       (float)sp[sx].blue / 255.0f));
                }
            }
        }
    }

    /* ---- grade */
    Grade gr;
    gr.bright = P.bright; gr.contrast = P.contrast; gr.sat = P.sat;
    gr.hueShift = saturate(P.hueShift);
    {
        const float ls = c3Luma(P.shadowTint), lh = c3Luma(P.highTint);
        gr.shadowPush = P.shadowTint - C3(ls, ls, ls);
        gr.highPush = P.highTint - C3(lh, lh, lh);
    }
    if (P.autoLevels > 0.001f) {
        float hist[256]; std::memset(hist, 0, sizeof(hist));
        float total = 0;
        for (const Cells& c : cells)
            for (size_t i = 0; i < c.c.size(); ++i) {
                if (c.a[i] < aT) continue;
                hist[(int)(saturate(c3Luma(c.c[i])) * 255.0f)] += 1.0f; total += 1.0f;
            }
        for (const C3& c : poolS) { hist[(int)(saturate(c3Luma(c)) * 255.0f)] += 1.0f; total += 1.0f; }
        if (total > 16.0f) {
            float run = 0; int lo = 0, hi = 255;
            for (int i = 0; i < 256; ++i) { run += hist[i]; if (run >= total * 0.01f) { lo = i; break; } }
            run = 0;
            for (int i = 255; i >= 0; --i) { run += hist[i]; if (run >= total * 0.01f) { hi = i; break; } }
            if (hi - lo > 24) {
                gr.lo = lerpf(0.0f, (float)lo / 255.0f, saturate(P.autoLevels));
                gr.hi = lerpf(1.0f, (float)hi / 255.0f, saturate(P.autoLevels));
            }
        }
    }
    for (Cells& c : cells)
        for (size_t i = 0; i < c.c.size(); ++i) c.c[i] = gradeColour(c.c[i], gr);

    /* ---- palette */
    Pal pal;
    if (P.palette == PAL_ADAPTIVE) {
        const int HB = 32 * 32 * 32;
        std::vector<float> hw((size_t)HB, 0.0f), hr((size_t)HB, 0.0f),
                           hg((size_t)HB, 0.0f), hb((size_t)HB, 0.0f);
        auto add = [&](const C3& c) {
            const int ri = std::min(31, (int)(c.r * 32.0f)), gi = std::min(31, (int)(c.g * 32.0f)),
                      bi = std::min(31, (int)(c.b * 32.0f));
            const size_t i = (size_t)((ri << 10) | (gi << 5) | bi);
            hw[i] += 1.0f; hr[i] += c.r; hg[i] += c.g; hb[i] += c.b;
        };
        for (const Cells& c : cells)
            for (size_t i = 0; i < c.c.size(); ++i) if (c.a[i] >= aT) add(c.c[i]);
        for (const C3& c : poolS) add(gradeColour(c, gr));
        std::vector<Bin> bins;
        for (int i = 0; i < HB; ++i) {
            if (hw[i] <= 0.0f) continue;
            Bin b;
            const float inv = 1.0f / hw[i];
            b.rgb = C3(hr[i] * inv, hg[i] * inv, hb[i] * inv);
            b.lab = toLab(b.rgb);
            b.w = std::pow(hw[i], 0.75f);     // small accents still get a say
            bins.push_back(b);
        }
        adaptivePalette(bins, (int)(P.palSize + 0.5f), P.adaptMethod, pal);
        // the "hardware" only has so many levels per channel
        const int bits = std::max(2, std::min(8, (int)(P.colourBits + 0.5f)));
        if (bits < 8) {
            const float lv = (float)((1 << bits) - 1);
            for (int i = 0; i < pal.n; ++i)
                pal.rgb[i] = C3(std::floor(pal.rgb[i].r * lv + 0.5f) / lv,
                                std::floor(pal.rgb[i].g * lv + 0.5f) / lv,
                                std::floor(pal.rgb[i].b * lv + 0.5f) / lv);
            palFinish(pal);
        }
    } else {
        fixedPalette(P, pal);
    }

    /* ---- quantise into the canvas */
    std::vector<uint8_t> canvas(GN * 4, 0);
    std::vector<float> blue;
    if (P.dither == DITH_BLUE) makeBlueRanks(P.seed, blue);

    if (sheet) {
        const float chk = saturate(P.sheetChecker);
        for (int y = 0; y < gh; ++y)
            for (int x = 0; x < gw; ++x) {
                const float k = (((x >> 2) + (y >> 2)) & 1) ? 1.0f - chk * 0.45f : 1.0f;
                uint8_t* o = &canvas[((size_t)y * gw + x) * 4];
                o[0] = to8(P.sheetBg.r * k); o[1] = to8(P.sheetBg.g * k);
                o[2] = to8(P.sheetBg.b * k); o[3] = 255;
            }
    }
    for (size_t k = 0; k < tiles.size(); ++k) {
        const Tile& t = tiles[k];
        quantiseCells(cells[k], pal, P, blue,
                      &canvas[((size_t)t.y * gw + t.x) * 4], gw * 4);
    }
    if (sheet) {
        const C3 ink = pal.rgb[0], paper = pal.rgb[pal.n - 1];
        for (size_t k = 0; k < tiles.size(); ++k) {
            const Tile& t = tiles[k];
            // one-cell frame; the newest tile gets the light one
            const C3 fc = t.age == 0 ? paper : ink;
            for (int y = t.y - 1; y <= t.y + t.m; ++y)
                for (int x = t.x - 1; x <= t.x + t.n; ++x) {
                    if (x < 0 || y < 0 || x >= gw || y >= gh) continue;
                    if (x >= t.x && x < t.x + t.n && y >= t.y && y < t.y + t.m) continue;
                    uint8_t* o = &canvas[((size_t)y * gw + x) * 4];
                    o[0] = to8(fc.r); o[1] = to8(fc.g); o[2] = to8(fc.b); o[3] = 255;
                }
            if (!P.sheetNumbers || t.n < 14 || t.m < 10) continue;
            const int num = (int)k + 1;
            const int d1 = num / 10, d0 = num % 10;
            const int nd = d1 ? 2 : 1;
            // a dark plate, then the digits in the lightest colour
            for (int y = 0; y < 7; ++y)
                for (int x = 0; x < nd * 4 + 1; ++x) {
                    uint8_t* o = &canvas[((size_t)(t.y + y) * gw + t.x + x) * 4];
                    o[0] = to8(ink.r); o[1] = to8(ink.g); o[2] = to8(ink.b); o[3] = 255;
                }
            for (int q = 0; q < nd; ++q) {
                const int dg = (nd == 2 && q == 0) ? d1 : d0;
                for (int y = 0; y < 5; ++y)
                    for (int x = 0; x < 3; ++x) {
                        if (!((kDigit3x5[dg][y] >> (2 - x)) & 1)) continue;
                        uint8_t* o = &canvas[((size_t)(t.y + 1 + y) * gw + t.x + 1 + q * 4 + x) * 4];
                        o[0] = to8(paper.r); o[1] = to8(paper.g); o[2] = to8(paper.b); o[3] = 255;
                    }
            }
        }
    }

    /* ---- scan-in reveal */
    std::vector<uint8_t> hid;
    {
        float p = 1.0f; bool active = false;
        const float dur = std::max(0.05f, P.duration);
        if (P.reveal == REV_AUTO) { p = P.time / dur; active = p < 1.0f; }
        else if (P.reveal == REV_PROGRESS) { p = saturate(P.progress); active = true; }
        else if (P.reveal == REV_LOOP) {
            p = std::min(1.0f, fractf(P.time / (dur * 1.6f)) * 1.6f); active = true;
        }
        p = saturate(p);
        if (active && P.revStyle == RSTY_REFINE) {
            const int B = 1 << (int)(clampf((1.0f - p) * 5.0f + 0.5f, 0.0f, 5.0f));
            if (B > 1) {
                const std::vector<uint8_t> prev = canvas;
                for (int y = 0; y < gh; ++y)
                    for (int x = 0; x < gw; ++x) {
                        const int sx = std::min(gw - 1, (x / B) * B + B / 2);
                        const int sy = std::min(gh - 1, (y / B) * B + B / 2);
                        std::memcpy(&canvas[((size_t)y * gw + x) * 4],
                                    &prev[((size_t)sy * gw + sx) * 4], 4);
                    }
            }
        } else if (active) {
            hid.assign(GN, 0);
            const float len = clampf(P.scanLen, 0.002f, 0.5f);
            const float pp = p * (1.0f + len);
            const float glow = saturate(P.scanGlow);
            for (int y = 0; y < gh; ++y)
                for (int x = 0; x < gw; ++x) {
                    float o;
                    switch (P.revStyle) {
                        case RSTY_ROWS:    o = (float)y / (float)gh; break;
                        case RSTY_COLUMNS: o = (float)x / (float)gw; break;
                        case RSTY_RANDOM:  o = hash2((uint32_t)(y * gw + x), P.seed * 31u + 5u); break;
                        case RSTY_CENTRE: {
                            const float dx = std::fabs(((float)x + 0.5f) / (float)gw - 0.5f) * 2.0f;
                            const float dy = std::fabs(((float)y + 0.5f) / (float)gh - 0.5f) * 2.0f;
                            o = std::max(dx, dy) * 0.999f;
                        } break;
                        default:           o = (float)(y * gw + x) / (float)GN; break;
                    }
                    const size_t i = (size_t)y * gw + x;
                    if (o >= pp) { hid[i] = 1; continue; }
                    const float g = (1.0f - (pp - o) / len) * glow;
                    if (g <= 0.0f || p >= 1.0f) continue;
                    uint8_t* c = &canvas[i * 4];
                    if (!c[3]) continue;
                    c[0] = to8(lerpf((float)c[0] / 255.0f, P.scanCol.r, g));
                    c[1] = to8(lerpf((float)c[1] / 255.0f, P.scanCol.g, g));
                    c[2] = to8(lerpf((float)c[2] / 255.0f, P.scanCol.b, g));
                }
        }
    }
    const bool anyHidden = !hid.empty();

    /* ---- backdrop texture: the canvas again, in bigger cells, dimmed and
     *      hazed. Mirror-tiled so it has no edge to run out of. */
    const int chunk = std::max(1, std::min(16, (int)(P.backChunk + 0.5f)));
    const int bw = std::max(1, (gw + chunk - 1) / chunk), bh = std::max(1, (gh + chunk - 1) / chunk);
    std::vector<uint8_t> back;
    const int backMode = P.backdrop;
    if (backMode == BACK_COPY || backMode == BACK_SKY) {
        back.assign((size_t)bw * bh * 4, 0);
        const float dim = 1.0f - saturate(P.backDim), hz = saturate(P.haze);
        C3 band[6];
        for (int i = 0; i < 6; ++i) {
            const C3 c = c3Lerp(P.skyTop, P.skyBot, (float)i / 5.0f);
            band[i] = pal.rgb[palNearest(pal, palKey(pal, c))];
        }
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x) {
                uint8_t* o = &back[((size_t)y * bw + x) * 4];
                C3 c; float a = 1.0f;
                if (backMode == BACK_COPY) {
                    const int sx = std::min(gw - 1, x * chunk + chunk / 2);
                    const int sy = std::min(gh - 1, y * chunk + chunk / 2);
                    const uint8_t* s = &canvas[((size_t)sy * gw + sx) * 4];
                    c = C3((float)s[0] / 255.0f, (float)s[1] / 255.0f, (float)s[2] / 255.0f);
                    a = (float)s[3] / 255.0f;
                } else {
                    const float q = ((float)y + 0.5f) / (float)bh * 5.0f;
                    const int bi = std::min(4, (int)q);
                    int pick = (q - (float)bi > bayerThr(x, y, 2)) ? bi + 1 : bi;
                    // the outermost rows repeat beyond the frame: keep them solid
                    if (y == 0) pick = 0; else if (y == bh - 1) pick = 5;
                    c = band[pick];
                    if (y > 0 && y < bh * 6 / 10 && hash2((uint32_t)(y * bw + x), P.seed * 131u + 9u) < 0.012f)
                        c = pal.rgb[pal.n - 1];
                }
                c = c3Lerp(c * dim, P.hazeCol, hz);
                o[0] = to8(c.r); o[1] = to8(c.g); o[2] = to8(c.b); o[3] = to8(a);
            }
    }

    /* ---- present */
    const CamAE& cam = P.cam;
    const float planeZ = clampf(P.planeZ, -cam.dist * 0.8f, 60000.0f);
    const float backZ = planeZ + std::max(1.0f, P.backZ);
    const bool fast = !P.forceGeneric && camIsNeutral(cam) && std::fabs(planeZ) < 1e-3f;
    const float lineAmt = saturate(P.gridLines);
    const float lineW = std::max(0.0f, P.gridLineW);
    const float bev = saturate(P.bevel);
    const bool over = P.composite == CMP_OVER;
    const float mixO = saturate(P.mixOrig);

    // one cell of the plane, premultiplied; hidden cells show what the scan
    // has not reached yet
    auto planeCell = [&](int ix, int iy, float u, float v, float o[4]) {
        if (ix < 0 || iy < 0 || ix >= gw || iy >= gh) { o[0] = o[1] = o[2] = o[3] = 0; return; }
        const size_t i = (size_t)iy * gw + ix;
        if (anyHidden && hid[i]) {
            if (P.revFrom == RFROM_FOOTAGE) {
                float s4[4];
                sampleBilinear(curF, u - 0.5f, v - 0.5f, s4);
                const float a = s4[0] / 255.0f;
                o[0] = s4[1] / 255.0f * a; o[1] = s4[2] / 255.0f * a;
                o[2] = s4[3] / 255.0f * a; o[3] = a;
            } else if (P.revFrom == RFROM_BLACK) { o[0] = o[1] = o[2] = 0; o[3] = 1; }
            else { o[0] = o[1] = o[2] = o[3] = 0; }
            return;
        }
        const uint8_t* c = &canvas[i * 4];
        const float a = (float)c[3] / 255.0f;
        o[0] = (float)c[0] / 255.0f * a; o[1] = (float)c[1] / 255.0f * a;
        o[2] = (float)c[2] / 255.0f * a; o[3] = a;
    };
    auto planeSample = [&](float u, float v, float fu, float fv, float o[4]) {
        const float gx = (u - G.ox) / G.cw, gy = (v - G.oy) / G.ch;
        const float fwx = std::max(1e-5f, fu / G.cw), fwy = std::max(1e-5f, fv / G.ch);
        int ix, iy; float wx, wy;
        sharpTaps(gx, fwx, ix, wx); sharpTaps(gy, fwy, iy, wy);
        o[0] = o[1] = o[2] = o[3] = 0;
        for (int j = 0; j < 2; ++j) {
            const float wj = j ? wy : 1.0f - wy;
            if (wj <= 0.0005f) continue;
            for (int i = 0; i < 2; ++i) {
                const float wi = (i ? wx : 1.0f - wx) * wj;
                if (wi <= 0.0005f) continue;
                float c[4];
                planeCell(ix + i, iy + j, u, v, c);
                o[0] += c[0] * wi; o[1] += c[1] * wi; o[2] += c[2] * wi; o[3] += c[3] * wi;
            }
        }
        if (o[3] <= 0.0f) return;
        const float fx = gx - std::floor(gx), fy = gy - std::floor(gy);
        const float cellPx = 1.0f / std::max(fwx, fwy);        // cell size on screen
        if (bev > 0.005f && cellPx >= 3.0f) {
            const float bx = std::max(fwx, 0.14f), byy = std::max(fwy, 0.14f);
            const float fade = bev * smoothstepf(3.0f, 5.0f, cellPx);
            float k = 1.0f;
            if (fx > 1.0f - bx || fy > 1.0f - byy) k = 1.0f - 0.32f * fade;
            else if (fx < bx || fy < byy) k = 1.0f + 0.30f * fade;
            if (k > 1.0f) {
                const float add = (k - 1.0f) * o[3];
                o[0] = std::min(o[3], o[0] + add * (1.0f - o[0] / std::max(1e-4f, o[3])));
                o[1] = std::min(o[3], o[1] + add * (1.0f - o[1] / std::max(1e-4f, o[3])));
                o[2] = std::min(o[3], o[2] + add * (1.0f - o[2] / std::max(1e-4f, o[3])));
            } else { o[0] *= k; o[1] *= k; o[2] *= k; }
        }
        if (lineAmt > 0.005f && lineW > 0.01f && cellPx >= 2.0f) {
            const float lwx = lineW / G.cw, lwy = lineW / G.ch;
            float lx = clampf((lwx - fx) / fwx + 0.5f, 0.0f, 1.0f);
            float ly = clampf((lwy - fy) / fwy + 0.5f, 0.0f, 1.0f);
            lx = std::max(lx, std::min(clampf((fx - 1.0f) / fwx + 0.5f, 0.0f, 1.0f), lwx / fwx));
            ly = std::max(ly, std::min(clampf((fy - 1.0f) / fwy + 0.5f, 0.0f, 1.0f), lwy / fwy));
            const float ln = (1.0f - (1.0f - lx) * (1.0f - ly)) * lineAmt *
                             smoothstepf(2.0f, 3.5f, cellPx);
            o[0] = lerpf(o[0], P.gridCol.r * o[3], ln);
            o[1] = lerpf(o[1], P.gridCol.g * o[3], ln);
            o[2] = lerpf(o[2], P.gridCol.b * o[3], ln);
        }
        // the layer's own edge
        const float ex = clampf(std::min(u, (float)w - u) / std::max(fu, 1e-4f) + 0.5f, 0.0f, 1.0f);
        const float ey = clampf(std::min(v, (float)h - v) / std::max(fv, 1e-4f) + 0.5f, 0.0f, 1.0f);
        const float e = ex * ey;
        if (e < 1.0f) { o[0] *= e; o[1] *= e; o[2] *= e; o[3] *= e; }
    };
    auto backSample = [&](float u, float v, float fu, float fv, float o[4]) {
        o[0] = o[1] = o[2] = o[3] = 0;
        if (backMode == BACK_OFF) return;
        if (backMode == BACK_SOLID) {
            o[0] = P.hazeCol.r; o[1] = P.hazeCol.g; o[2] = P.hazeCol.b; o[3] = 1; return;
        }
        const float bcw = G.cw * (float)chunk, bch = G.ch * (float)chunk;
        const float gx = (u - G.ox) / bcw, gy = (v - G.oy) / bch;
        int ix, iy; float wx, wy;
        sharpTaps(gx, fu / bcw, ix, wx); sharpTaps(gy, fv / bch, iy, wy);
        for (int j = 0; j < 2; ++j) {
            const float wj = j ? wy : 1.0f - wy;
            if (wj <= 0.0005f) continue;
            int yy = iy + j;
            if (backMode == BACK_SKY) yy = std::max(0, std::min(bh - 1, yy));
            else { yy = ((yy % (2 * bh)) + 2 * bh) % (2 * bh); if (yy >= bh) yy = 2 * bh - 1 - yy; }
            for (int i = 0; i < 2; ++i) {
                const float wi = (i ? wx : 1.0f - wx) * wj;
                if (wi <= 0.0005f) continue;
                int xx = ((ix + i) % (2 * bw) + 2 * bw) % (2 * bw);
                if (xx >= bw) xx = 2 * bw - 1 - xx;
                const uint8_t* c = &back[((size_t)yy * bw + xx) * 4];
                const float a = (float)c[3] / 255.0f * wi;
                o[0] += (float)c[0] / 255.0f * a; o[1] += (float)c[1] / 255.0f * a;
                o[2] += (float)c[2] / 255.0f * a; o[3] += a;
            }
        }
    };
    auto writePix = [&](PF_Pixel& d, const PF_Pixel* cp, float o[4]) {
        float a = saturate(o[3]);
        float r = o[0], g = o[1], b = o[2];
        if (cp && (over || mixO > 0.001f)) {
            const float ca = (float)cp->alpha / 255.0f;
            const float cr = (float)cp->red / 255.0f * ca, cg = (float)cp->green / 255.0f * ca,
                        cb = (float)cp->blue / 255.0f * ca;
            if (over) { const float ia = 1.0f - a; r += cr * ia; g += cg * ia; b += cb * ia; a += ca * ia; }
            if (mixO > 0.001f) {
                r = lerpf(r, cr, mixO); g = lerpf(g, cg, mixO);
                b = lerpf(b, cb, mixO); a = lerpf(a, ca, mixO);
            }
        }
        d.alpha = to8(a);
        if (a > 0.0015f) {
            const float inv = 1.0f / a;
            d.red = to8(r * inv); d.green = to8(g * inv); d.blue = to8(b * inv);
        } else { d.red = d.green = d.blue = 0; }
    };

    if (fast) {
        // at rest: every output pixel is exactly one cell
        std::vector<int> cxm((size_t)w), cym((size_t)h);
        std::vector<float> lxm((size_t)w, 0.0f), lym((size_t)h, 0.0f);
        std::vector<int8_t> bxm((size_t)w, 0), bym((size_t)h, 0);
        const bool lines = lineAmt > 0.005f && lineW > 0.01f && std::min(G.cw, G.ch) >= 2.0f;
        const float lineFade = smoothstepf(2.0f, 3.5f, std::min(G.cw, G.ch));
        const bool bevOn = bev > 0.005f && std::min(G.cw, G.ch) >= 3.0f;
        const float bevFade = bev * smoothstepf(3.0f, 5.0f, std::min(G.cw, G.ch));
        for (int x = 0; x < w; ++x) {
            const float g = ((float)x + 0.5f - G.ox) / G.cw;
            const float fl = std::floor(g), f = g - fl;
            cxm[x] = std::max(0, std::min(gw - 1, (int)fl));
            if (lines) lxm[x] = clampf((lineW / G.cw - f) * G.cw + 0.5f, 0.0f, 1.0f);
            if (bevOn) {
                const float b = std::max(1.0f / G.cw, 0.14f);
                bxm[x] = (int8_t)(f > 1.0f - b ? -1 : (f < b ? 1 : 0));
            }
        }
        for (int y = 0; y < h; ++y) {
            const float g = ((float)y + 0.5f - G.oy) / G.ch;
            const float fl = std::floor(g), f = g - fl;
            cym[y] = std::max(0, std::min(gh - 1, (int)fl));
            if (lines) lym[y] = clampf((lineW / G.ch - f) * G.ch + 0.5f, 0.0f, 1.0f);
            if (bevOn) {
                const float b = std::max(1.0f / G.ch, 0.14f);
                bym[y] = (int8_t)(f > 1.0f - b ? -1 : (f < b ? 1 : 0));
            }
        }
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            PF_Pixel* dp = dst.row(y);
            const PF_Pixel* cp = (y < curF.h) ? curF.row(y) : nullptr;
            const int cy = cym[y];
            const uint8_t* crow = &canvas[(size_t)cy * gw * 4];
            const uint8_t* hrow = anyHidden ? &hid[(size_t)cy * gw] : nullptr;
            for (int x = 0; x < w; ++x) {
                const int cx = cxm[x];
                const PF_Pixel* cpx = (cp && x < curF.w) ? cp + x : nullptr;
                float o[4];
                const uint8_t* c = crow + (size_t)cx * 4;
                if (hrow && hrow[cx]) {
                    if (P.revFrom == RFROM_FOOTAGE && cpx) {
                        const float a = (float)cpx->alpha / 255.0f;
                        o[0] = (float)cpx->red / 255.0f * a; o[1] = (float)cpx->green / 255.0f * a;
                        o[2] = (float)cpx->blue / 255.0f * a; o[3] = a;
                    } else if (P.revFrom == RFROM_BLACK) { o[0] = o[1] = o[2] = 0; o[3] = 1; }
                    else { o[0] = o[1] = o[2] = o[3] = 0; }
                } else {
                    const float a = (float)c[3] / 255.0f;
                    o[0] = (float)c[0] / 255.0f * a; o[1] = (float)c[1] / 255.0f * a;
                    o[2] = (float)c[2] / 255.0f * a; o[3] = a;
                }
                if (o[3] > 0.0f) {
                    if (bevOn) {
                        const int bb = (bxm[x] < 0 || bym[y] < 0) ? -1 : ((bxm[x] > 0 || bym[y] > 0) ? 1 : 0);
                        if (bb < 0) {
                            const float k = 1.0f - 0.32f * bevFade;
                            o[0] *= k; o[1] *= k; o[2] *= k;
                        } else if (bb > 0) {
                            const float add = 0.30f * bevFade * o[3];
                            const float ia = 1.0f / std::max(1e-4f, o[3]);
                            o[0] = std::min(o[3], o[0] + add * (1.0f - o[0] * ia));
                            o[1] = std::min(o[3], o[1] + add * (1.0f - o[1] * ia));
                            o[2] = std::min(o[3], o[2] + add * (1.0f - o[2] * ia));
                        }
                    }
                    if (lines) {
                        const float ln = (1.0f - (1.0f - lxm[x]) * (1.0f - lym[y])) * lineAmt * lineFade;
                        if (ln > 0.0f) {
                            o[0] = lerpf(o[0], P.gridCol.r * o[3], ln);
                            o[1] = lerpf(o[1], P.gridCol.g * o[3], ln);
                            o[2] = lerpf(o[2], P.gridCol.b * o[3], ln);
                        }
                    }
                }
                if (o[3] < 0.999f && backMode != BACK_OFF) {
                    float b[4];
                    backSample((float)x + 0.5f, (float)y + 0.5f, 1.0f, 1.0f, b);
                    const float ia = 1.0f - o[3];
                    o[0] += b[0] * ia; o[1] += b[1] * ia; o[2] += b[2] * ia; o[3] += b[3] * ia;
                }
                writePix(dp[x], cpx, o);
            }
        }
    } else {
        // the plane and the backdrop are both z = const planes in comp space,
        // sized so each fills the frame at rest (g3Anchor's convention)
        const float kP = (cam.dist + planeZ) / cam.dist;
        const float kB = (cam.dist + backZ) / cam.dist;
        auto mapRow = [&](float sy, float Z, float k, std::vector<float>& U, std::vector<float>& V) {
            const float b = (sy - cam.cy) / cam.dist;
            for (int x = 0; x <= w; ++x) {
                const float a = ((float)x + 0.5f - cam.cx) / cam.dist;
                const float dx = a * cam.xx + b * cam.yx + cam.zx;
                const float dy = a * cam.xy + b * cam.yy + cam.zy;
                const float dz = a * cam.xz + b * cam.yz + cam.zz;
                if (dz < 1e-5f) { U[x] = 1e30f; V[x] = 1e30f; continue; }
                const float t = (Z - cam.pz) / dz;
                if (t <= 0.0f) { U[x] = 1e30f; V[x] = 1e30f; continue; }
                U[x] = cam.cx + (cam.px + dx * t - cam.cx) / k;
                V[x] = cam.cy + (cam.py + dy * t - cam.cy) / k;
            }
        };
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            std::vector<float> U0((size_t)w + 1), V0((size_t)w + 1), U1((size_t)w + 1), V1((size_t)w + 1);
            std::vector<float> A0((size_t)w + 1), B0((size_t)w + 1), A1((size_t)w + 1), B1((size_t)w + 1);
            mapRow((float)y + 0.5f, planeZ, kP, U0, V0);
            mapRow((float)y + 1.5f, planeZ, kP, U1, V1);
            if (backMode != BACK_OFF) {
                mapRow((float)y + 0.5f, backZ, kB, A0, B0);
                mapRow((float)y + 1.5f, backZ, kB, A1, B1);
            }
            PF_Pixel* dp = dst.row(y);
            const PF_Pixel* cp = (y < curF.h) ? curF.row(y) : nullptr;
            for (int x = 0; x < w; ++x) {
                float o[4] = { 0, 0, 0, 0 };
                if (U0[x] < 1e29f && U0[x + 1] < 1e29f && U1[x] < 1e29f) {
                    const float fu = std::fabs(U0[x + 1] - U0[x]) + std::fabs(U1[x] - U0[x]);
                    const float fv = std::fabs(V0[x + 1] - V0[x]) + std::fabs(V1[x] - V0[x]);
                    if (U0[x] > -fu && U0[x] < (float)w + fu && V0[x] > -fv && V0[x] < (float)h + fv)
                        planeSample(U0[x], V0[x], fu, fv, o);
                }
                if (o[3] < 0.999f && backMode != BACK_OFF &&
                    A0[x] < 1e29f && A0[x + 1] < 1e29f && A1[x] < 1e29f) {
                    const float fu = std::fabs(A0[x + 1] - A0[x]) + std::fabs(A1[x] - A0[x]);
                    const float fv = std::fabs(B0[x + 1] - B0[x]) + std::fabs(B1[x] - B0[x]);
                    float b[4];
                    backSample(A0[x], B0[x], fu, fv, b);
                    const float ia = 1.0f - o[3];
                    o[0] += b[0] * ia; o[1] += b[1] * ia; o[2] += b[2] * ia; o[3] += b[3] * ia;
                }
                writePix(dp[x], (cp && x < curF.w) ? cp + x : nullptr, o);
            }
        }
    }

    /* ---- floating pixels: hard squares between the plane and the lens */
    const int nMotes = std::max(0, std::min(400, (int)(P.motes + 0.5f)));
    if (nMotes > 0) {
        struct Mote { float x, y, half, depth; };
        std::vector<Mote> ms;
        ms.reserve((size_t)nMotes);
        const float zr = clampf(P.moteZ, 0.0f, cam.dist * 0.8f);
        for (int i = 0; i < nMotes; ++i) {
            const uint32_t id = (uint32_t)i * 2654435761u + P.seed * 977u;
            const float h1 = hash1(id), h2 = hash1(id + 1u), h3 = hash1(id + 2u),
                        h4 = hash1(id + 3u), h5 = hash1(id + 4u);
            // drift upward in whole-cell steps so a mote moves like a sprite
            float fy = fractf(h2 - P.time * P.moteSpeed * (0.35f + h3) * 0.25f);
            float px = h1 * (float)w, py = fy * (float)h;
            px = G.ox + std::floor((px - G.ox) / G.cw) * G.cw;
            py = G.oy + std::floor((py - G.oy) / G.ch) * G.ch;
            if (hash2(id, (uint32_t)std::floor(P.time * 3.0f + h5 * 7.0f)) < 0.18f) continue;   // twinkle
            const float z = planeZ - zr * (0.12f + 0.88f * h4);
            float wpp = 1.0f;
            const float sizePx = std::max(1.0f, std::floor(P.moteSize * (0.5f + h5) + 0.5f)) * G.ch;
            const V3 a = g3Anchor(cam, px + sizePx * 0.5f, py + sizePx * 0.5f, z, &wpp);
            const P3 s = g3Project(cam, a);
            if (!s.ok) continue;
            ms.push_back({ s.x, s.y, sizePx * wpp * s.scale * 0.5f, s.depth });
        }
        std::sort(ms.begin(), ms.end(), [](const Mote& a, const Mote& b) {
            return a.depth != b.depth ? a.depth > b.depth : a.x < b.x;
        });
        PF_Pixel mc; mc.alpha = 255; mc.red = to8(P.moteCol.r); mc.green = to8(P.moteCol.g);
        mc.blue = to8(P.moteCol.b);
        for (const Mote& q : ms) {
            const int x0 = std::max(0, (int)std::floor(q.x - q.half + 0.5f));
            const int x1 = std::min(w, (int)std::floor(q.x + q.half + 0.5f));
            const int y0 = std::max(0, (int)std::floor(q.y - q.half + 0.5f));
            const int y1 = std::min(h, (int)std::floor(q.y + q.half + 0.5f));
            for (int y = y0; y < y1; ++y) {
                PF_Pixel* dp = dst.row(y);
                for (int x = x0; x < x1; ++x) dp[x] = mc;
            }
        }
    }

    if (stats) {
        stats->gw = gw; stats->gh = gh; stats->cellW = G.cw; stats->cellH = G.ch;
        stats->palN = pal.n; stats->fastPath = fast;
        for (int i = 0; i < pal.n; ++i) stats->pal[i] = pal.rgb[i];
        stats->canvas = canvas;
    }
}

} // namespace zpx
} // namespace ztfx

#endif // ZTFX_PIXELART_H
