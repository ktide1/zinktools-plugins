/*
 * ZTFX_PixelAura.h - the whole of ZT Pixel Aura: an aura around a character
 * drawn as retro 16-bit sprite art. Not a pixelate filter on a glow: the fire
 * is DRAWN on a coarse sprite-pixel grid, nearest-neighbour, with a small
 * indexed palette, hard bands, ordered dithering and a dark outline.
 *
 * Shared by ZT_PixelAura.cpp and tests/pixelaura_preview.cpp, so the offline
 * preview runs the very code the plugin runs. Portable C++17, CPU only, no file
 * or network I/O, no state between frames: every frame is a pure function of
 * (the layer, the parameters, the time). 8 and 16 bpc.
 *
 * HOW IT WORKS
 *
 * 1. The sprite grid. Pixel Size screen pixels (x downsample) make one sprite
 *    pixel ("cell"). The grid is anchored to the layer's own pixel (0,0), so it
 *    does not crawl when the buffer grows, and Half resolution has the same
 *    cells at half the size. Each cell's character coverage is the mean alpha
 *    of its pixels; >= 50 % is a character cell. The figure's size (cells) sets
 *    every other size: Aura Size and Flame Height are % of the figure.
 *
 * 2. The flame field, on the grid.
 *      Base   = 1 on character cells, a shell 1 - d/aura outside (d = exact
 *               distance to the character in cells, wobbled by noise).
 *      Rise   = Base dragged along Direction with a linear fall-off of
 *               1/len per cell (one ordered pass along the direction, O(cells)).
 *               len varies across the flame by a row of discrete TONGUES:
 *               jittered triangles, each with its own height that re-rolls
 *               every sprite drawing. The top of the head and shoulders
 *               shoot tall pointed tongues; sides and feet keep a thin shell.
 *      Erode  = integer-grid value noise that scrolls along Direction a few
 *               cells per drawing, biting harder toward the tips, so tongue
 *               tips break off into detached licks the way sprite fire does.
 *    Intensity -> one of 5 palette bands (outer dark .. core white) with a 4x4
 *    Bayer ordered dither between neighbouring bands, nothing in between.
 *    A one-cell dark outline wraps the whole flame mass.
 *
 * 3. Extras, all on the same grid: a 1-cell rim light on the character's edge
 *    (top and sides, not the underside), rising embers (single cells or 2x2,
 *    with a 1-3 cell trail that cools through the palette), Gold Legend's
 *    four-point twinkles, a banded pulsing ground glow under the feet, and the
 *    Power-Up: the aura flares from nothing over Start/Duration with an
 *    overshoot, two-frame screen flashes in the palette's white (one solid with
 *    the figure as a dark silhouette, one 50 % dither) at the start and when it
 *    reaches full size, and pixel shockwave rings that break up by dithering.
 *
 * 4. Timing. Everything steps on sprite drawings: Frame Hold = on 2s/3s/4s/6s/8s
 *    of 24 fps, whatever the comp rate (the flash is 2 frames at 24). Palette
 *    Cycle rotates the middle bands' colours (outline band and core stay put).
 *
 * 5. Composite: ground glow, flames, outline, rings, back embers, THEN the
 *    character (untouched, bit-exact where nothing covers it, or pixelated to
 *    the grid on request), then rim, front flames (tongues licking up over the
 *    body from its lower edges, Front Flames % of the tongues), their outline,
 *    front embers and twinkles.
 *
 * Coordinates: output pixel (x, y) is layer pixel (x - ox, y - oy); the plugin
 * uses I_EXPAND_BUFFER so the flames have room outside a tight cut-out.
 */

#pragma once
#include "ZTFX_Common.h"
#include "ZTFX_SDF.h"

#include <cfloat>

namespace ztpa {

using namespace ztfx;

enum { PA_PRESET_HERO = 1, PA_PRESET_RAGE, PA_PRESET_COOL, PA_PRESET_TOXIC, PA_PRESET_SHADOW, PA_PRESET_GOLD };
constexpr int PA_PRESET_COUNT = 6;
enum { PA_HOLD_2 = 1, PA_HOLD_3, PA_HOLD_4, PA_HOLD_6, PA_HOLD_8 };
enum { PA_SW_PRESET = 1, PA_SW_ON, PA_SW_OFF };
enum { PA_SHOW_ALL = 1, PA_SHOW_AURA };
enum { PA_EDGE_AUTO = 1, PA_EDGE_CLOSE, PA_EDGE_OPEN };
constexpr int   PA_NPAL = 5;
constexpr float PA_FPS = 24.0f;      // timing is in frames at 24 fps, whatever the comp rate
constexpr int   PA_MAX_SPARKS = 200;

// ------------------------------------------------------------------ params
// The default member initialisers ARE the plugin defaults: ParamsSetup reads
// them from a default-constructed AuraParams.
struct AuraParams {
    int   preset = PA_PRESET_HERO;
    float pixelSize = 8.0f;         // screen px (full res) per sprite pixel
    float auraSize = 5.0f;          // % of figure: the shell all round
    float flameHeight = 30.0f;      // % of figure: the tallest tongues
    float direction = 0.0f;         // degrees, AE angle (0 = up)
    int   frameHold = PA_HOLD_4;    // sprite drawings on 4s
    float turbulence = 1.0f;        // x the preset's
    float frontFlames = 0.15f;      // 0..1 share of tongues drawn in front
    int   seed = 1;

    bool  customPalette = false;    // off: the preset's palette
    float pal[PA_NPAL][3] = { { 232, 120, 24 }, { 255, 186, 36 }, { 255, 230, 84 }, { 255, 248, 176 }, { 255, 255, 255 } };
    float outlineCol[3] = { 72, 26, 12 };
    float dither = 1.0f;            // 0..1
    bool  outline = true;
    float cycle = 0.0f;             // palette cycle, steps per second (0 = off)

    float rimWidth = 1.0f;          // sprite pixels (0 = off)
    bool  rimCustom = false;
    float rimCol[3] = { 255, 240, 140 };

    float sparks = 24.0f;           // embers alive at once
    float sparkSpeed = 1.0f;        // x
    int   twinkle = PA_SW_PRESET;   // Gold Legend's sparkle

    float groundGlow = 0.6f;        // 0..1

    bool  powerUp = false;
    float puStart = 0.0f;           // seconds (layer time)
    float puDuration = 1.0f;        // seconds
    bool  flash = true;
    float rings = 3.0f;             // shockwave rings

    bool  pixelateChar = false;
    int   show = PA_SHOW_ALL;
    int   edges = PA_EDGE_AUTO;       // a figure cut by the layer edge continues past it
};

// ----------------------------------------------------------------- presets
struct PaPresetRow {
    unsigned char pal[PA_NPAL][3];  // outer .. core
    unsigned char outline[3];
    unsigned char rim[3];
    float heightMul, turbMul, tongueMul, auraMul, sparkMul;
    int   twinkle;
};

inline const PaPresetRow& paPresetRow(int preset) {
    static const PaPresetRow T[PA_PRESET_COUNT] = {
        // Hero Flame: orange edge, yellow body, white-hot core
        { { { 232, 120,  24 }, { 255, 186,  36 }, { 255, 230,  84 }, { 255, 248, 176 }, { 255, 255, 255 } },
          {  72,  26,  12 }, { 255, 248, 176 }, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 0 },
        // Rage: crimson edge, red / orange body, hot yellow core; taller, wilder
        { { { 120,  10,  26 }, { 206,  28,  30 }, { 244,  88,  24 }, { 255, 156,  40 }, { 255, 226, 120 } },
          {  34,   4,  12 }, { 255, 156,  40 }, 1.20f, 1.35f, 0.85f, 1.10f, 1.30f, 0 },
        // Cool Ki: deep blue edge, cyan body, ice-white core; calmer, smoother
        { { {  28,  50, 168 }, {  44, 116, 236 }, {  64, 196, 255 }, { 156, 238, 255 }, { 240, 255, 255 } },
          {  10,  14,  64 }, { 156, 238, 255 }, 1.00f, 0.75f, 1.15f, 1.00f, 0.90f, 0 },
        // Toxic: purple edge, green body, lime-white core
        { { { 128,  42, 172 }, { 184,  70, 220 }, {  72, 196,  48 }, { 164, 246,  70 }, { 236, 255, 184 } },
          {  30,   8,  42 }, { 156, 242,  64 }, 0.95f, 1.15f, 0.95f, 1.05f, 1.00f, 0 },
        // Shadow: black-purple flames, white outline and rim
        { { {  14,   8,  22 }, {  36,  14,  56 }, {  64,  26,  96 }, {  98,  44, 140 }, { 150,  84, 196 } },
          { 255, 255, 255 }, { 255, 255, 255 }, 1.05f, 1.10f, 1.00f, 1.00f, 0.80f, 0 },
        // Gold Legend: amber edge, gold body, white core, with twinkles
        { { { 104,  52,   8 }, { 172, 102,  14 }, { 228, 164,  24 }, { 255, 214,  64 }, { 255, 248, 196 } },
          {  58,  30,   8 }, { 255, 236, 120 }, 1.05f, 0.90f, 1.05f, 1.00f, 1.00f, 1 },
    };
    return T[std::min(PA_PRESET_COUNT, std::max(1, preset)) - 1];
}

// What a frame actually uses after the preset is applied. Colours 0..1.
struct PaLook {
    float pal[PA_NPAL][3];
    float outline[3], rim[3], white[3], dark[3];
    float heightMul = 1, turbMul = 1, tongueMul = 1, auraMul = 1, sparkMul = 1;
    bool  twinkle = false;
    int   hold = 4;
};

inline int paHoldFrames(int popup) {
    static const int H[5] = { 2, 3, 4, 6, 8 };
    return H[std::min(5, std::max(1, popup)) - 1];
}

inline float paLuma(const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

inline PaLook paResolve(const AuraParams& P) {
    const PaPresetRow& R = paPresetRow(P.preset);
    PaLook L;
    for (int c = 0; c < 3; ++c) {
        for (int k = 0; k < PA_NPAL; ++k)
            L.pal[k][c] = P.customPalette ? clampf(P.pal[k][c], 0, 255) / 255.0f : R.pal[k][c] / 255.0f;
        L.outline[c] = P.customPalette ? clampf(P.outlineCol[c], 0, 255) / 255.0f : R.outline[c] / 255.0f;
        L.rim[c] = P.rimCustom ? clampf(P.rimCol[c], 0, 255) / 255.0f
                 : (P.customPalette ? L.pal[PA_NPAL - 2][c] : R.rim[c] / 255.0f);
    }
    // "palette white" = the brightest colour in the set, "palette dark" = the darkest
    const float* hi = L.outline; const float* lo = L.outline;
    for (int k = 0; k < PA_NPAL; ++k) {
        if (paLuma(L.pal[k]) > paLuma(hi)) hi = L.pal[k];
        if (paLuma(L.pal[k]) < paLuma(lo)) lo = L.pal[k];
    }
    for (int c = 0; c < 3; ++c) { L.white[c] = hi[c]; L.dark[c] = lo[c]; }
    L.heightMul = R.heightMul; L.turbMul = R.turbMul; L.tongueMul = R.tongueMul;
    L.auraMul = R.auraMul; L.sparkMul = R.sparkMul;
    L.twinkle = (P.twinkle == PA_SW_PRESET) ? (R.twinkle != 0) : (P.twinkle == PA_SW_ON);
    L.hold = paHoldFrames(P.frameHold);
    return L;
}

// How far outside the layer the aura can reach, in full-resolution layer
// pixels (the plugin's I_EXPAND_BUFFER margin). The figure is at most the
// layer, so this always holds the flames; the user cannot ask for more than
// ~2000 px of margin.
inline float paMargin(const AuraParams& P, int layerW, int layerH) {
    const PaPresetRow& R = paPresetRow(P.preset);
    const float fig = std::max((float)layerH, 0.6f * (float)layerW);
    const float over = P.powerUp ? 1.30f : 1.0f;
    const float flame = fig * (clampf(P.auraSize, 0, 100) * R.auraMul + clampf(P.flameHeight, 0, 200) * R.heightMul * 1.15f) / 100.0f * over;
    const float spark = fig * 0.01f * std::max(15.0f, clampf(P.flameHeight, 0, 200) * R.heightMul) * 1.45f * clampf(P.sparkSpeed, 0, 3) * over;
    const float px = std::max(1.0f, P.pixelSize);
    return clampf(std::max(flame, P.sparks > 0 ? spark : 0.0f) + px * 4.0f, px * 4.0f, 2000.0f);
}

// ------------------------------------------------------------------- views
struct PaView {
    uint8_t* base = nullptr;
    int  w = 0, h = 0, rowbytes = 0;
    bool deep = false;
    void init(PF_LayerDef* L) {
        base = reinterpret_cast<uint8_t*>(L->data); w = L->width; h = L->height; rowbytes = L->rowbytes;
        deep = PF_WORLD_IS_DEEP(L) != 0;
    }
    bool valid() const { return base && w > 0 && h > 0; }
    int  pixBytes() const { return deep ? (int)sizeof(PF_Pixel16) : (int)sizeof(PF_Pixel); }
    // o = { r, g, b, a } 0..1
    void get(int x, int y, float o[4]) const {
        if (deep) {
            const PF_Pixel16& p = reinterpret_cast<const PF_Pixel16*>(base + (size_t)y * rowbytes)[x];
            const float k = 1.0f / 32768.0f;
            o[0] = p.red * k; o[1] = p.green * k; o[2] = p.blue * k; o[3] = p.alpha * k;
        } else {
            const PF_Pixel& p = reinterpret_cast<const PF_Pixel*>(base + (size_t)y * rowbytes)[x];
            const float k = 1.0f / 255.0f;
            o[0] = p.red * k; o[1] = p.green * k; o[2] = p.blue * k; o[3] = p.alpha * k;
        }
    }
    float alpha(int x, int y) const {
        if (deep) return reinterpret_cast<const PF_Pixel16*>(base + (size_t)y * rowbytes)[x].alpha / 32768.0f;
        return reinterpret_cast<const PF_Pixel*>(base + (size_t)y * rowbytes)[x].alpha / 255.0f;
    }
    void put(int x, int y, const float c[4]) const {
        if (deep) {
            PF_Pixel16& p = reinterpret_cast<PF_Pixel16*>(base + (size_t)y * rowbytes)[x];
            auto q = [](float v) { return (A_u_short)(saturate(v) * 32768.0f + 0.5f); };
            p.red = q(c[0]); p.green = q(c[1]); p.blue = q(c[2]); p.alpha = q(c[3]);
        } else {
            PF_Pixel& p = reinterpret_cast<PF_Pixel*>(base + (size_t)y * rowbytes)[x];
            p.red = to8(c[0]); p.green = to8(c[1]); p.blue = to8(c[2]); p.alpha = to8(c[3]);
        }
    }
    void clear(int x, int y) const {
        std::memset(base + (size_t)y * rowbytes + (size_t)x * pixBytes(), 0, (size_t)pixBytes());
    }
};

// dst(x,y) = src(sx,sy) bit-exact when the depths match, transparent outside src.
inline void paCopyPx(const PaView& src, int sx, int sy, const PaView& dst, int x, int y) {
    if (!src.valid() || sx < 0 || sy < 0 || sx >= src.w || sy >= src.h) { dst.clear(x, y); return; }
    if (src.deep == dst.deep) {
        std::memcpy(dst.base + (size_t)y * dst.rowbytes + (size_t)x * dst.pixBytes(),
                    src.base + (size_t)sy * src.rowbytes + (size_t)sx * src.pixBytes(), (size_t)dst.pixBytes());
        return;
    }
    float c[4]; src.get(sx, sy, c); dst.put(x, y, c);
}

// ------------------------------------------------------------------- stats
struct PaStats {
    int   gw = 0, gh = 0;
    float cell = 0;
    int   figCells = 0, flameCells = 0, outlineCells = 0, frontCells = 0, rimCells = 0;
    int   sparkCells = 0, twinkleCells = 0, ringCells = 0, glowCells = 0;
    int   flash = 0;                // 0 none, 1 solid, 2 dither
    float scale = 1.0f;             // power-up size 0..~1.15
    long long drawing = 0;          // sprite drawing index
    int   figTop = 0, figBottom = 0, figLeft = 0, figRight = 0;   // char bbox, cells
};

namespace detail {

inline long long floorDiv(long long a, long long b) {
    long long q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) --q;
    return q;
}
inline float H3(uint32_t a, uint32_t b, uint32_t c) {
    return hash1(a * 73856093u ^ (b + 0x9e3779b9u) * 19349663u ^ (c + 0x7f4a7c15u) * 83492791u);
}
inline float bayer4(int x, int y) {
    static const int B[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    return (B[(y & 3) * 4 + (x & 3)] + 0.5f) / 16.0f;
}

// A row of discrete flame tongues across the flame (u = cells across the
// direction). Returns 0..1 height and the index of the tongue that won.
inline float tongue(float u, float Ts, long long drawing, uint32_t seed, int& kBest) {
    const int k0 = (int)std::floor(u / Ts);
    float best = 0.0f; kBest = k0;
    for (int k = k0 - 1; k <= k0 + 1; ++k) {
        const uint32_t ku = (uint32_t)k;
        const float jit = 0.5f * (H3(ku, seed, 1) - 0.5f) + 0.16f * (H3(ku, (uint32_t)drawing, seed + 2) - 0.5f);
        const float cx = ((float)k + 0.5f + jit) * Ts;
        const float hw = Ts * (0.55f + 0.4f * H3(ku, seed, 3));
        const float hgt = 0.35f + 0.65f * H3(ku, seed, 4);
        const float flick = 0.62f + 0.38f * H3(ku, (uint32_t)drawing * 7u + 1u, seed + 5);
        const float prof = 1.0f - std::fabs(u - cx) / hw;
        if (prof <= 0.0f) continue;
        const float v = hgt * flick * std::pow(prof, 0.75f);
        if (v > best) { best = v; kBest = k; }
    }
    return best;
}

// up = max(base, up(c - dir) - step*dec(c)), one ordered pass along dir.
inline void propagate(const std::vector<float>& base, const std::vector<float>& dec, int W, int H,
                      float dx, float dy, std::vector<float>& up) {
    up = base;
    if (W <= 0 || H <= 0) return;
    auto at = [&](int x, int y) -> float { return (x < 0 || y < 0 || x >= W || y >= H) ? 0.0f : up[(size_t)y * W + x]; };
    if (std::fabs(dy) >= std::fabs(dx)) {
        const int sy = dy < 0 ? -1 : 1;                    // rows advance along dir
        const float shift = dx / std::fabs(dy);            // x per row
        const float step = 1.0f / std::fabs(dy);           // cells travelled per row
        const int y0 = sy < 0 ? H - 2 : 1, y1 = sy < 0 ? -1 : H;
        for (int y = y0; y != y1; y += sy) {
            const int yp = y - sy;
            for (int x = 0; x < W; ++x) {
                const float xs = (float)x - shift;
                const int ix = (int)std::floor(xs);
                const float f = xs - (float)ix;
                const float v = at(ix, yp) * (1.0f - f) + at(ix + 1, yp) * f - step * dec[(size_t)y * W + x];
                float& o = up[(size_t)y * W + x];
                if (v > o) o = v;
            }
        }
    } else {
        const int sx = dx < 0 ? -1 : 1;
        const float shift = dy / std::fabs(dx);
        const float step = 1.0f / std::fabs(dx);
        const int x0 = sx < 0 ? W - 2 : 1, x1 = sx < 0 ? -1 : W;
        for (int x = x0; x != x1; x += sx) {
            const int xp = x - sx;
            for (int y = 0; y < H; ++y) {
                const float ys = (float)y - shift;
                const int iy = (int)std::floor(ys);
                const float f = ys - (float)iy;
                const float v = at(xp, iy) * (1.0f - f) + at(xp, iy + 1) * f - step * dec[(size_t)y * W + x];
                float& o = up[(size_t)y * W + x];
                if (v > o) o = v;
            }
        }
    }
}

struct Cell { float c[3]; float a; };   // a is 0 or 1 (hard sprite pixels)

} // namespace detail

// ------------------------------------------------------------------ render
// src: the layer. dst: the (expanded) output; output pixel (x,y) = layer pixel
// (x-ox, y-oy). ds: downsample factor. timeSec: layer time in seconds.
inline void paRender(const PaView& src, const PaView& dst, int ox, int oy, float ds,
                     const AuraParams& P, double timeSec, PaStats* stats) {
    using namespace detail;
    if (!dst.valid()) return;
    if (stats) *stats = PaStats();
    auto clearAll = [&]() { for (int y = 0; y < dst.h; ++y) std::memset(dst.base + (size_t)y * dst.rowbytes, 0, (size_t)dst.pixBytes() * dst.w); };
    auto passThrough = [&]() {
        for (int y = 0; y < dst.h; ++y)
            for (int x = 0; x < dst.w; ++x) paCopyPx(src, x - ox, y - oy, dst, x, y);
    };
    if (!src.valid()) { clearAll(); return; }
    if (!(ds > 0.0f)) ds = 1.0f;

    const PaLook L = paResolve(P);
    const uint32_t seed = (uint32_t)std::max(0, P.seed) * 7919u + 17u;

    // ---- clock: sprite drawings on Frame Hold at 24 fps
    const double f24 = timeSec * (double)PA_FPS;
    const long long frame24 = (long long)std::floor(f24 + 1e-4);
    const long long n = floorDiv(frame24, L.hold);
    const double tStep = (double)(n * L.hold) / (double)PA_FPS;     // the drawing's time
    if (stats) stats->drawing = n;

    // ---- power-up envelope
    float scale = 1.0f;
    int flash = 0;
    long long puDrawing0 = 0;       // drawing index of the power-up start
    double puDurS = std::max(1.0 / PA_FPS, (double)P.puDuration);
    if (P.powerUp) {
        const double tp = tStep - (double)P.puStart;
        const double tp24 = timeSec - (double)P.puStart;
        puDrawing0 = (long long)std::ceil(((double)P.puStart * PA_FPS - 1e-4) / L.hold);
        if (tp < 0.0) scale = 0.0f;
        else if (tp < puDurS) {
            const float p = (float)(tp / puDurS);
            const float rise = 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);
            scale = rise * (1.0f + 0.32f * std::sin(p * kPI));
        }
        if (P.flash && tp24 >= -1e-6) {
            const long long k = (long long)std::floor(tp24 * PA_FPS + 1e-4);
            const long long kEnd = (long long)std::floor(puDurS * PA_FPS + 0.5);
            if (k == 0 || k == kEnd) flash = 1;
            else if (k == 1 || k == kEnd + 1) flash = 2;
        }
    }
    if (stats) { stats->scale = scale; stats->flash = flash; }

    // ---- the sprite grid, anchored to the layer's (0,0)
    const float S = std::max(1.0f, P.pixelSize * ds);
    if (stats) stats->cell = S;
    const int gx0 = (int)std::floor((0 - ox) / S), gx1 = (int)std::floor((dst.w - 1 - ox) / S);
    const int gy0 = (int)std::floor((0 - oy) / S), gy1 = (int)std::floor((dst.h - 1 - oy) / S);
    const int GW = gx1 - gx0 + 1, GH = gy1 - gy0 + 1;
    if (GW <= 0 || GH <= 0) { passThrough(); return; }
    if (stats) { stats->gw = GW; stats->gh = GH; }
    std::vector<int> colCell(dst.w), rowCell(dst.h), colN(GW, 0), rowN(GH, 0);
    for (int x = 0; x < dst.w; ++x) { colCell[x] = std::min(GW - 1, std::max(0, (int)std::floor((x - ox) / S) - gx0)); ++colN[colCell[x]]; }
    for (int y = 0; y < dst.h; ++y) { rowCell[y] = std::min(GH - 1, std::max(0, (int)std::floor((y - oy) / S) - gy0)); ++rowN[rowCell[y]]; }
    const size_t NC = (size_t)GW * GH;
    auto gid = [&](int x, int y) { return (size_t)y * GW + x; };

    // ---- character coverage per cell (+ mean colour for Pixelate Character)
    std::vector<float> cov(NC, 0.0f);
    std::vector<float> ccol(P.pixelateChar ? NC * 3 : 0, 0.0f);
    for (int ly = 0; ly < src.h; ++ly) {
        const int y = ly + oy;
        if (y < 0 || y >= dst.h) continue;
        const int gy = rowCell[y];
        for (int lx = 0; lx < src.w; ++lx) {
            const int x = lx + ox;
            if (x < 0 || x >= dst.w) continue;
            const size_t g = gid(colCell[x], gy);
            if (P.pixelateChar) {
                float c[4]; src.get(lx, ly, c);
                cov[g] += c[3];
                ccol[g * 3 + 0] += c[0] * c[3]; ccol[g * 3 + 1] += c[1] * c[3]; ccol[g * 3 + 2] += c[2] * c[3];
            } else {
                cov[g] += src.alpha(lx, ly);
            }
        }
    }
    // in-layer pixel count per cell: coverage is the mean over the LAYER's pixels
    std::vector<int> inColN(GW, 0), inRowN(GH, 0);
    for (int x = 0; x < dst.w; ++x) if (x - ox >= 0 && x - ox < src.w) ++inColN[colCell[x]];
    for (int y = 0; y < dst.h; ++y) if (y - oy >= 0 && y - oy < src.h) ++inRowN[rowCell[y]];
    int lcx0 = GW, lcx1 = -1, lcy0 = GH, lcy1 = -1;             // the cells that hold layer pixels
    for (int x = 0; x < GW; ++x) if (inColN[x]) { lcx0 = std::min(lcx0, x); lcx1 = std::max(lcx1, x); }
    for (int y = 0; y < GH; ++y) if (inRowN[y]) { lcy0 = std::min(lcy0, y); lcy1 = std::max(lcy1, y); }
    if (lcx1 < 0 || lcy1 < 0) { passThrough(); return; }

    std::vector<uint8_t> chr(NC, 0), ext(NC, 0);
    int bx0 = GW, bx1 = -1, by0 = GH, by1 = -1, nFig = 0;
    double cxSum = 0, cySum = 0;
    for (int y = lcy0; y <= lcy1; ++y)
        for (int x = lcx0; x <= lcx1; ++x) {
            const size_t g = gid(x, y);
            const float cnt = (float)(inColN[x] * inRowN[y]);
            if (P.pixelateChar && cov[g] > 0) for (int c = 0; c < 3; ++c) ccol[g * 3 + c] /= cov[g];
            cov[g] = cnt > 0 ? cov[g] / cnt : 0.0f;
            if (cov[g] >= 0.5f) {
                chr[g] = 1; ++nFig; cxSum += x; cySum += y;
                bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y);
            }
        }
    // A figure cut off by the layer's edge (a close-up, a comp-sized plate)
    // continues past it: the cells outside copy the nearest edge cell, so the
    // aura never wraps round the cut. They are marked ext: never drawn.
    // Auto: an edge counts as a cut when one unbroken run of figure covers
    // >= 22 % of it (a tight full-body crop only touches its edges with a
    // crown of hair, a sole or a fingertip).
    bool openL = false, openR = false, openT = false, openB = false;
    if (P.edges != PA_EDGE_CLOSE) {
        // longest unbroken run of figure along the edge, as a share of it
        auto frac = [&](bool vertical, int at) {
            int run = 0, best = 0, nn = 0;
            const int a0 = vertical ? lcy0 : lcx0, a1 = vertical ? lcy1 : lcx1;
            for (int i = a0; i <= a1; ++i) {
                const bool on = vertical ? chr[gid(at, i)] != 0 : chr[gid(i, at)] != 0;
                run = on ? run + 1 : 0; best = std::max(best, run); ++nn;
            }
            return nn ? (float)best / (float)nn : 0.0f;
        };
        const float need = P.edges == PA_EDGE_OPEN ? 1e-6f : 0.22f;
        openL = frac(true, lcx0) >= need; openR = frac(true, lcx1) >= need;
        openT = frac(false, lcy0) >= need; openB = frac(false, lcy1) >= need;
    }
    for (int y = 0; y < GH; ++y)
        for (int x = 0; x < GW; ++x) {
            if (x >= lcx0 && x <= lcx1 && y >= lcy0 && y <= lcy1) continue;
            if ((x < lcx0 && !openL) || (x > lcx1 && !openR) || (y < lcy0 && !openT) || (y > lcy1 && !openB)) continue;
            const int qx = std::min(lcx1, std::max(lcx0, x)), qy = std::min(lcy1, std::max(lcy0, y));
            if (chr[gid(qx, qy)]) { chr[gid(x, y)] = 1; ext[gid(x, y)] = 1; }
        }
    if (stats) { stats->figCells = nFig; stats->figTop = by0; stats->figBottom = by1; stats->figLeft = bx0; stats->figRight = bx1; }
    if (nFig == 0) { passThrough(); return; }
    const float figH = (float)(by1 - by0 + 1), figW = (float)(bx1 - bx0 + 1);
    const float fig = std::max(figH, 0.6f * figW);
    const float ccx = (float)(cxSum / nFig), ccy = (float)(cySum / nFig);

    // ---- direction (AE angle: 0 = up, clockwise)
    const float ang = P.direction * kPI / 180.0f;
    float dx = std::sin(ang), dy = -std::cos(ang);
    if (std::fabs(dx) < 1e-4f) dx = 0.0f;
    if (std::fabs(dy) < 1e-4f) dy = 0.0f;
    const float px_ = -dy, py_ = dx;                       // across the flame

    const float turb = clampf(P.turbulence, 0.0f, 4.0f) * L.turbMul;
    const float aCells = std::max(1.0f, clampf(P.auraSize, 0, 100) / 100.0f * fig * L.auraMul) * scale;
    const float fCells = clampf(P.flameHeight, 0, 200) / 100.0f * fig * L.heightMul * scale;
    const float Ts = clampf(fig * 0.075f * L.tongueMul, 2.5f, 60.0f);   // tongue spacing (cells)
    const float nsU = std::max(1.6f, Ts * 0.55f), nsV = nsU * 1.5f;     // erosion noise scale
    const float riseCells = std::max(1.0f, std::round(Ts * 0.35f));      // noise scroll per drawing
    const int   NP = PA_NPAL;
    const float dith = saturate(P.dither);

    // back / front sprite layers
    std::vector<Cell> back(NC, Cell{ { 0, 0, 0 }, 0.0f }), front(NC, Cell{ { 0, 0, 0 }, 0.0f });
    auto setCell = [&](std::vector<Cell>& layer, int x, int y, const float* c) {
        if (x < 0 || y < 0 || x >= GW || y >= GH) return false;
        Cell& o = layer[gid(x, y)];
        o.c[0] = c[0]; o.c[1] = c[1]; o.c[2] = c[2]; o.a = 1.0f;
        return true;
    };
    // palette cycling: the middle bands' colours rotate outward
    const long long cyc = (P.cycle > 0.0f) ? (long long)std::floor(tStep * (double)P.cycle + 1e-6) : 0;
    auto bandCol = [&](int b) -> const float* {
        b = std::min(NP - 1, std::max(0, b));
        if (cyc != 0 && b >= 1 && b <= NP - 2) {
            const long long m = NP - 2;
            long long r = ((long long)(b - 1) + cyc) % m; if (r < 0) r += m;
            b = 1 + (int)r;
        }
        return L.pal[b];
    };

    std::vector<int> bandB(NC, -1), bandF(NC, -1);
    int nFlame = 0, nFront = 0, nOutline = 0, nRim = 0, nSpark = 0, nTw = 0, nRing = 0, nGlow = 0;

    if (scale > 0.0f) {
        // ---- distance to the character (cells)
        Plane D; D.init(GW, GH);
        for (size_t g = 0; g < NC; ++g) D.v[g] = chr[g] ? 0.0f : 1e20f;
        edt2dSquared(D);

        // ---- base field, tongue lengths
        std::vector<float> base(NC), base2(NC), dec(NC), dec2(NC);
        std::vector<int> kTongue(NC);
        for (int y = 0; y < GH; ++y)
            for (int x = 0; x < GW; ++x) {
                const size_t g = gid(x, y);
                const float gxw = (float)(x + gx0), gyw = (float)(y + gy0);     // layer-anchored cell coords
                const float u = gxw * px_ + gyw * py_;
                const float v = -(gxw * dx + gyw * dy);
                const float d = std::sqrt(D.v[g]);
                const float wob = turb * 0.45f * (vnoise2(u / nsU, (v + (float)n * riseCells * 0.5f) / nsU, seed + 11u) - 0.5f) * aCells;
                const float shell = chr[g] ? 0.0f : saturate(1.0f - (d + wob) / aCells);
                base[g] = chr[g] ? 1.0f : shell;
                base2[g] = shell;
                int kb = 0;
                const float tg = tongue(u, Ts, n, seed, kb);
                kTongue[g] = kb;
                const float len = std::max(0.75f, fCells * (0.16f + 0.84f * tg) * 1.25f);
                dec[g] = 1.0f / len;
                dec2[g] = 1.0f / std::max(0.75f, len * 0.42f);
            }
        std::vector<float> up, up2;
        if (dx == 0.0f && dy == 0.0f) { up = base; up2 = base2; }
        else { propagate(base, dec, GW, GH, dx, dy, up); propagate(base2, dec2, GW, GH, dx, dy, up2); }

        // front licks also bite a little way in over the side edges, in
        // patches that drift up with the fire (not a strip along the edge)
        if (P.frontFlames > 0.0f) {
            Plane DI; DI.init(GW, GH);
            for (size_t g = 0; g < NC; ++g) DI.v[g] = chr[g] ? 1e20f : 0.0f;
            edt2dSquared(DI);
            for (int y = 0; y < GH; ++y)
                for (int x = 0; x < GW; ++x) {
                    const size_t g = gid(x, y);
                    if (!chr[g]) continue;
                    const float dI = std::sqrt(DI.v[g]);
                    const float lick = std::max(1.6f, 0.9f / dec[g] * 0.14f);
                    const float gxw = (float)(x + gx0), gyw = (float)(y + gy0);
                    const float u = gxw * px_ + gyw * py_, v = -(gxw * dx + gyw * dy);
                    const float patch = smoothstepf(0.42f, 0.62f, vnoise2(u / Ts + 3.7f, (v - (float)n * riseCells) / (Ts * 0.9f), seed + 41u));
                    const float side = (0.95f - (dI - 0.5f) / lick) * patch;
                    if (side > up2[g]) up2[g] = side;
                }
        }

        // ---- erosion + bands
        const float thr0 = 0.10f;
        const float fp = saturate(P.frontFlames);
        for (int y = 0; y < GH; ++y)
            for (int x = 0; x < GW; ++x) {
                const size_t g = gid(x, y);
                const int gxw = x + gx0, gyw = y + gy0;
                const float u = (float)gxw * px_ + (float)gyw * py_;
                const float v = -((float)gxw * dx + (float)gyw * dy);
                if (ext[g]) continue;
                const bool inChar = chr[g] != 0;
                float U = inChar ? up2[g] : up[g];
                if (U <= thr0) continue;
                if (inChar) {
                    // each tongue licks in front for a few drawings, then drops back
                    const int k = kTongue[g];
                    const long long ep = floorDiv(n + (long long)(H3((uint32_t)k, seed, 78) * 3.0f), 3);
                    if (!(fp > 0.0f && H3((uint32_t)k, (uint32_t)ep, seed + 77u) < fp)) continue;
                }
                const float N1 = vnoise2(u / nsU, (v - (float)n * riseCells) / nsV, seed + 23u);
                const float N2 = H3((uint32_t)gxw, (uint32_t)gyw, (uint32_t)n * 131u + seed);   // per-pixel crackle
                const float I = U - turb * (0.10f + 0.62f * (1.0f - U)) * N1 - 0.05f * turb * (N2 - 0.5f);
                if (I <= thr0) continue;
                const float e = saturate((I - thr0) / (1.0f - thr0));
                const float q = std::pow(e, 1.15f) * (float)NP + dith * (bayer4(gxw, gyw) - 0.5f);
                const int b = std::min(NP - 1, std::max(0, (int)std::floor(q)));
                if (inChar) { bandF[g] = b; ++nFront; }
                else { bandB[g] = b; ++nFlame; }
            }
    }

    // ---- ground glow (under the flames)
    if (P.groundGlow > 0.0f && scale > 0.0f && !openB) {     // no ground when the feet are off the bottom
        int nb = 0; double sx = 0;
        const int bandRows = std::max(1, (int)(figH * 0.03f));
        for (int y = std::max(by0, by1 - bandRows); y <= by1; ++y)
            for (int x = bx0; x <= bx1; ++x) if (chr[gid(x, y)]) { sx += x; ++nb; }
        const float gcx = nb ? (float)(sx / nb) : ccx;
        const float gcy = (float)by1 + 0.5f;
        static const float pulseT[4] = { 0.0f, 0.5f, 1.0f, 0.5f };
        const float pulse = pulseT[(int)(((n % 4) + 4) % 4)];
        const float rx = std::max(figW * 0.42f, fig * 0.2f) * (0.94f + 0.12f * pulse) * std::min(1.0f, scale);
        const float ry = std::max(1.5f, rx * 0.2f);
        const float amt = clampf(P.groundGlow, 0.0f, 1.0f) * (0.9f + 0.2f * pulse);
        const int x0 = std::max(0, (int)(gcx - rx - 1)), x1 = std::min(GW - 1, (int)(gcx + rx + 1));
        const int y0 = std::max(0, (int)(gcy - ry - 1)), y1 = std::min(GH - 1, (int)(gcy + ry + 1));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float ex = ((float)x + 0.5f - gcx) / rx, ey = ((float)y + 0.5f - gcy) / ry;
                const float r = std::sqrt(ex * ex + ey * ey);
                const float gv = (1.0f - r) * amt * 1.5f;
                if (gv <= 0.06f) continue;
                const float q = gv * (float)(NP - 1) + dith * (bayer4(x + gx0, y + gy0) - 0.5f);
                const int b = std::min(NP - 2, std::max(0, (int)std::floor(q)));
                if (q < 0.0f) continue;
                setCell(back, x, y, bandCol(b)); ++nGlow;
            }
    }

    // ---- flames + outline into the sprite layers
    for (size_t g = 0; g < NC; ++g) {
        if (bandB[g] >= 0) setCell(back, (int)(g % GW), (int)(g / GW), bandCol(bandB[g]));
    }
    if (P.outline) {
        for (int y = 0; y < GH; ++y)
            for (int x = 0; x < GW; ++x) {
                const size_t g = gid(x, y);
                if (bandB[g] >= 0 || chr[g]) continue;
                const bool nb = (x > 0 && bandB[g - 1] >= 0) || (x < GW - 1 && bandB[g + 1] >= 0) ||
                                (y > 0 && bandB[g - GW] >= 0) || (y < GH - 1 && bandB[g + GW] >= 0);
                if (nb) { setCell(back, x, y, L.outline); ++nOutline; }
            }
    }

    // ---- shockwave rings (power-up), over the flames, behind the figure
    if (P.powerUp && P.rings >= 1.0f) {
        const int R = std::min(8, (int)(P.rings + 0.5f));
        const long long durD = std::max(1LL, (long long)std::floor(puDurS * PA_FPS / L.hold + 0.5));
        const float spd = fig * 0.95f * (float)L.hold / PA_FPS;      // cells per drawing
        const int life = std::max(3, (int)std::ceil(0.55f * PA_FPS / (float)L.hold));
        for (int j = 0; j < R; ++j) {
            const long long launch = puDrawing0 + (long long)std::floor((double)durD * (double)j / (double)R * 0.9 + 0.5);
            const long long age = n - launch;
            if (age < 0 || age >= life) continue;
            const float r = fig * 0.22f + spd * (float)age;
            const float th = age < 2 ? 1.6f : 1.0f;
            const float fade = (float)age / (float)life;                    // dither the ring away
            const int b = std::max(0, NP - 1 - (int)(fade * (float)(NP - 1) * 1.2f));
            const int x0 = std::max(0, (int)(ccx - r - 2)), x1 = std::min(GW - 1, (int)(ccx + r + 2));
            const int y0 = std::max(0, (int)(ccy - r * 0.8f - 2)), y1 = std::min(GH - 1, (int)(ccy + r * 0.8f + 2));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float ex = (float)x + 0.5f - ccx, ey = ((float)y + 0.5f - ccy) / 0.8f;
                    const float dd = std::fabs(std::sqrt(ex * ex + ey * ey) - r);
                    if (dd > th * 0.5f + 0.25f) continue;
                    if (fade > 0.45f && bayer4(x + gx0, y + gy0) < (fade - 0.45f) * 1.9f) continue;
                    if (setCell(back, x, y, bandCol(b))) ++nRing;
                }
        }
    }

    // ---- embers: square sprite pixels with short cooling trails
    const int nS = std::min(PA_MAX_SPARKS, (int)std::lround(std::max(0.0f, P.sparks) * L.sparkMul * std::min(1.0f, scale)));
    if (nS > 0) {
        // spawn on the character's edge facing the direction
        const int ix = (int)std::lround(dx), iy = (int)std::lround(dy);
        std::vector<int> spawn;
        for (int y = 0; y < GH; ++y)
            for (int x = 0; x < GW; ++x) {
                if (!chr[gid(x, y)] || ext[gid(x, y)]) continue;
                const int nx = x + ix, ny = y + iy;
                const bool open = nx < 0 || ny < 0 || nx >= GW || ny >= GH || !chr[gid(nx, ny)];
                if (open) spawn.push_back((int)gid(x, y));
            }
        if (!spawn.empty()) {
            const float reach = std::max(fCells, fig * 0.15f) * clampf(P.sparkSpeed, 0.0f, 3.0f);
            for (int i = 0; i < nS; ++i) {
                const uint32_t iu = (uint32_t)i;
                const float h1 = H3(iu, seed, 101), h2 = H3(iu, seed, 102), h3 = H3(iu, seed, 103);
                const int life = std::max(3, (int)std::lround((20.0f + 22.0f * h1) / (float)L.hold));
                const long long off = (long long)(h2 * life);
                const long long cy = floorDiv(n + off, life);
                const int age = (int)((n + off) - cy * life);
                const uint32_t cu = (uint32_t)cy;
                const int sc = spawn[std::min(spawn.size() - 1, (size_t)(H3(iu, cu, seed + 104) * spawn.size()))];
                const float sx0 = (float)(sc % GW) + 0.5f, sy0 = (float)(sc / GW) + 0.5f;
                const float travel = reach * (0.55f + 0.9f * h3);
                const float per = travel / (float)life;                     // cells per drawing
                const float along = 1.0f + per * (float)age;
                const float wob = (1.0f + 1.2f * H3(iu, cu, seed + 105)) * std::sin((float)age * 1.3f + h1 * 6.283f);
                const float hx = sx0 + dx * along + px_ * wob, hy = sy0 + dy * along + py_ * wob;
                const int hxI = (int)std::floor(hx), hyI = (int)std::floor(hy);
                const float lifeT = (float)age / (float)life;
                const int bHead = std::max(1, NP - 1 - (int)(lifeT * (float)(NP - 1)));
                const bool isFront = H3(iu, cu, seed + 106) < 0.45f;
                std::vector<Cell>& layer = isFront ? front : back;
                const bool big = H3(iu, cu, seed + 107) < 0.25f && lifeT < 0.5f;
                const int trail = std::min(3, std::max(1, (int)std::ceil(per)));
                // an ember never sits over the figure: it shows once it is clear of it
                auto put = [&](int cx, int cy2, int band) {
                    if (cx < 0 || cy2 < 0 || cx >= GW || cy2 >= GH || chr[gid(cx, cy2)]) return;
                    if (setCell(layer, cx, cy2, bandCol(band))) ++nSpark;
                };
                for (int k = trail; k >= 1; --k)                             // trail, coolest first
                    put((int)std::floor(hx - dx * (float)k), (int)std::floor(hy - dy * (float)k), std::max(0, bHead - k));
                put(hxI, hyI, bHead);
                if (big) { put(hxI + 1, hyI, bHead); put(hxI, hyI + 1, bHead); put(hxI + 1, hyI + 1, bHead); }
            }
        }
    }

    // ---- rim light: 1+ sprite pixels on the figure's edge, not the underside
    std::vector<uint8_t> rim(NC, 0);
    const int rimW = (int)std::lround(clampf(P.rimWidth, 0.0f, 6.0f));
    if (rimW > 0 && scale > 0.0f) {
        std::vector<int> dIn(NC, 0);
        for (size_t g = 0; g < NC; ++g) dIn[g] = chr[g] ? 9999 : 0;
        for (int it = 0; it < rimW; ++it)
            for (int y = 0; y < GH; ++y)
                for (int x = 0; x < GW; ++x) {
                    const size_t g = gid(x, y);
                    if (!chr[g] || dIn[g] <= it) continue;
                    const bool open = (x == 0 || dIn[g - 1] <= it) || (x == GW - 1 || dIn[g + 1] <= it) ||
                                      (y == 0 || dIn[g - GW] <= it) || (y == GH - 1 || dIn[g + GW] <= it);
                    if (open) dIn[g] = it + 1;
                }
        for (int y = 0; y < GH; ++y)
            for (int x = 0; x < GW; ++x) {
                const size_t g = gid(x, y);
                if (!chr[g] || ext[g] || dIn[g] > rimW) continue;
                // outward normal from the open neighbours within the rim width
                float nx = 0, ny = 0;
                for (int oy2 = -rimW; oy2 <= rimW; ++oy2)
                    for (int ox2 = -rimW; ox2 <= rimW; ++ox2) {
                        const int qx = x + ox2, qy = y + oy2;
                        const bool open = qx < 0 || qy < 0 || qx >= GW || qy >= GH || !chr[gid(qx, qy)];
                        if (open) { nx += (float)ox2; ny += (float)oy2; }
                    }
                const float nl = std::sqrt(nx * nx + ny * ny);
                if (nl <= 0) continue;
                if ((nx * dx + ny * dy) / nl < 0.30f) continue;    // light from the flames above: top-facing edges only
                // only the OUTER silhouette: an edge that looks into a narrow
                // gap (arm against the body, between the legs) gets no rim
                {
                    const float ux = nx / nl, uy = ny / nl;
                    const int gap = std::max(3, (int)(fig * 0.05f));
                    bool narrow = false;
                    for (int k = rimW + 1; k <= rimW + gap && !narrow; ++k) {
                        const int qx = (int)std::floor((float)x + 0.5f + ux * (float)k);
                        const int qy = (int)std::floor((float)y + 0.5f + uy * (float)k);
                        if (qx < 0 || qy < 0 || qx >= GW || qy >= GH) break;
                        if (chr[gid(qx, qy)]) narrow = true;
                    }
                    if (narrow) continue;
                }
                rim[g] = 1;
                setCell(front, x, y, L.rim); ++nRim;
            }
    }

    // ---- front flames + their outline (over the figure)
    for (size_t g = 0; g < NC; ++g) if (bandF[g] >= 0) setCell(front, (int)(g % GW), (int)(g / GW), bandCol(bandF[g]));
    if (P.outline && nFront > 0) {
        for (int y = 0; y < GH; ++y)
            for (int x = 0; x < GW; ++x) {
                const size_t g = gid(x, y);
                if (!chr[g] || ext[g] || bandF[g] >= 0) continue;
                const bool nb = (x > 0 && bandF[g - 1] >= 0) || (x < GW - 1 && bandF[g + 1] >= 0) ||
                                (y > 0 && bandF[g - GW] >= 0) || (y < GH - 1 && bandF[g + GW] >= 0);
                if (nb) { setCell(front, x, y, L.outline); ++nOutline; }
            }
    }

    // ---- twinkles (Gold Legend): four-point sparkles in the aura
    if (L.twinkle && scale > 0.0f) {
        const int nT = std::max(4, nS / 3);
        const float rx = figW * 0.5f + fCells * 0.35f, ryU = figH * 0.5f + fCells * 0.6f;
        for (int j = 0; j < nT; ++j) {
            const uint32_t ju = (uint32_t)j;
            const int life = 4;
            const long long off = (long long)(H3(ju, seed, 201) * 9.0f);
            const long long period = life + 2 + (long long)(H3(ju, seed, 202) * 4.0f);
            const long long cy = floorDiv(n + off, period);
            const int age = (int)((n + off) - cy * period);
            if (age >= life) continue;
            const uint32_t cu = (uint32_t)cy;
            const float a = H3(ju, cu, seed + 203) * 2.0f * kPI;
            const float rr = 0.55f + 0.45f * std::sqrt(H3(ju, cu, seed + 204));
            const int tx = (int)std::floor(ccx + std::cos(a) * rx * rr);
            const int ty = (int)std::floor(ccy + std::sin(a) * ryU * rr - fCells * 0.15f);
            const int arm = (age == 0 || age == 3) ? 0 : age;     // dot, plus, big plus, dot
            if (setCell(front, tx, ty, L.white)) ++nTw;
            for (int k = 1; k <= arm; ++k) {
                const float* c = (k == arm && arm == 2) ? bandCol(NP - 2) : L.white;
                nTw += setCell(front, tx + k, ty, c) + setCell(front, tx - k, ty, c) + setCell(front, tx, ty + k, c) + setCell(front, tx, ty - k, c);
            }
        }
    }

    if (stats) {
        stats->flameCells = nFlame; stats->frontCells = nFront; stats->outlineCells = nOutline; stats->rimCells = nRim;
        stats->sparkCells = nSpark; stats->twinkleCells = nTw; stats->ringCells = nRing; stats->glowCells = nGlow;
    }

    // ---- composite, per output pixel
    const bool showChar = P.show != PA_SHOW_AURA;
    for (int y = 0; y < dst.h; ++y) {
        const int gy = rowCell[y];
        const int ly = y - oy;
        for (int x = 0; x < dst.w; ++x) {
            const int gx = colCell[x];
            const size_t g = gid(gx, gy);
            const int lx = x - ox;
            const bool inL = lx >= 0 && ly >= 0 && lx < src.w && ly < src.h;
            // past an edge where the figure is cut, the frame has ended: nothing drawn
            const bool cut = (lx < 0 && openL) || (lx >= src.w && openR) || (ly < 0 && openT) || (ly >= src.h && openB);
            static const Cell kEmpty = { { 0, 0, 0 }, 0.0f };
            const Cell& B = cut ? kEmpty : back[g];
            const Cell& F = cut ? kEmpty : front[g];

            // the character pixel (straight alpha)
            float cp[4] = { 0, 0, 0, 0 };
            if (P.pixelateChar) {
                if (chr[g] && !ext[g]) { cp[0] = ccol[g * 3]; cp[1] = ccol[g * 3 + 1]; cp[2] = ccol[g * 3 + 2]; cp[3] = 1.0f; }
            } else if (inL) {
                src.get(lx, ly, cp);
            }

            if (flash == 1) {
                // solid palette white, the figure a dark silhouette
                const float a = showChar ? (P.pixelateChar ? cp[3] : cp[3]) : 0.0f;
                float o[4];
                for (int c = 0; c < 3; ++c) o[c] = lerpf(L.white[c], L.dark[c], a);
                o[3] = 1.0f;
                dst.put(x, y, o);
                continue;
            }

            if (showChar && !P.pixelateChar && B.a == 0.0f && F.a == 0.0f && flash == 0) {
                paCopyPx(src, lx, ly, dst, x, y);      // untouched
                continue;
            }

            float o[4] = { B.c[0], B.c[1], B.c[2], B.a };
            if (flash == 2 && bayer4(gx + gx0, gy + gy0) < 0.5f) { o[0] = L.white[0]; o[1] = L.white[1]; o[2] = L.white[2]; o[3] = 1.0f; }
            if (showChar) {
                const float ca = cp[3];
                const float a = ca + o[3] * (1.0f - ca);
                if (a > 0.0f) for (int c = 0; c < 3; ++c) o[c] = (cp[c] * ca + o[c] * o[3] * (1.0f - ca)) / a;
                o[3] = a;
            } else {
                o[3] *= 1.0f - (P.pixelateChar ? cp[3] : (inL ? cp[3] : 0.0f));   // knocked out where the figure goes
            }
            if (F.a > 0.0f) { o[0] = F.c[0]; o[1] = F.c[1]; o[2] = F.c[2]; o[3] = 1.0f; }
            dst.put(x, y, o);
        }
    }
    (void)rim;
}

} // namespace ztpa
