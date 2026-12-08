/*
 * ZTFX_InkAura.h - the whole of ZT Ink Aura: an aura around a character
 * PAINTED in sumi-e brush ink. Not a dark glow: every tongue of the aura is a
 * set of tapered brush strokes with dry-brush bristle gaps, ragged edges,
 * fibre striation, wet-to-dry ink density, bleed into the paper and flicked
 * ink droplets, re-painted on every held drawing.
 *
 * Shared by ZT_InkAura.cpp and tests/inkaura_preview.cpp, so the offline
 * preview runs the very code the plugin runs. Portable C++17, CPU only, no file
 * or network I/O, no state between frames: every frame is a pure function of
 * (the layer, the parameters, the time). 8 and 16 bpc.
 *
 * HOW IT WORKS
 *
 * 1. Analysis. The layer's alpha is averaged onto a coarse grid (~220 cells on
 *    the long side, so Half resolution sees the same grid). >= 50 % is figure.
 *    The figure's bounding box sets every size (Aura Size, Stroke Height and
 *    Stroke Width are % of the figure). A figure cut by the layer edge (a
 *    close-up) continues past it, so the aura never wraps round the cut.
 *    Outside distance (EDT) and a blurred-mask normal give, for every
 *    silhouette cell, its outward normal.
 *
 * 2. Tongues. Each held drawing, Stroke Count roots are dart-thrown along the
 *    silhouette (min spacing = perimeter / count). A root's tongue length
 *    follows how much its normal faces Direction (tall over head and
 *    shoulders, short at the sides, a stub under the feet) times a slow noise,
 *    and is cut short where the path runs straight into the figure (gaps
 *    between limbs). The centreline is integrated through a flow field: it
 *    leaves along the normal, bends toward Direction, sways in an S-curve and a
 *    shared curl field (so neighbours lean together), and flicks sideways in
 *    the last third (Flick). A tongue = one heavy main stroke + 1-3 thinner dry
 *    strokes that fan out at the base and converge on the tip, behind a wide
 *    pale wash stroke. A few tongues (Front Strokes %) sink their roots into
 *    the body and are painted over it.
 *
 * 3. The brush. A stroke is rasterised by closest-segment search (per-segment
 *    boxes into a per-stroke scratch), giving arclength s and the signed
 *    distance across the stroke. Width = base x press-in x (1-s)^taper; the
 *    edge is ragged by two octaves of 1-D noise per side; dry-brush gaps are
 *    bristle streaks (noise fast ACROSS the stroke, slow ALONG it) that open
 *    up toward the dry end and at the stroke's flanks; fibre striation runs
 *    along the stroke; density goes wet-heavy at the press to dry-faded at the
 *    tip; wet strokes darken at their edges (pigment migrates there) and bleed
 *    into the paper through a fibre texture. Paper Grain lets the paper tooth
 *    show through the ink. Wash = the same brush, wide, wet, pale, no gaps,
 *    plus a ragged wash shell (Aura Size) with a tide line hugging the figure.
 *
 * 4. Ink droplets. Splatter drops (ragged discs and flicked teardrops pointing
 *    back at the tip) and fine spray land past each tongue tip.
 *
 * 5. Ink Burst (Start/Duration): the first drawing is an impact frame - a huge
 *    spiked ink splat behind the figure, the figure itself knocked out to bare
 *    paper inside a black brush outline. Then radial splash strokes shoot out
 *    and dry up, droplets fly ballistically and shrink, and the boiling aura
 *    grows in with an overshoot. Before Start there is no aura.
 *
 * 6. Character. An inked outline (variable-width brush line with pressure
 *    swell, dry breaks and a slight boil) is painted on the silhouette from a
 *    full-resolution signed distance field. Monochrome Character re-paints the
 *    figure itself as ink wash: luminance posterised into 4 wash tones with
 *    granulation, tide lines and paper grain. Otherwise the figure is
 *    untouched (bit-exact where nothing is painted over it).
 *
 * 7. Seal: a generic square hanko in a layer corner - a red block with
 *    abstract carved marks (no real text), a worn edge and uneven stamp ink.
 *
 * Timing: drawings on 2s/3s/4s of 24 fps whatever the comp rate; every
 * drawing re-paints the strokes (boil), nothing moves smoothly.
 *
 * Composite (back to front): wash shell, wash strokes, ink strokes, accent
 * strokes, back droplets, [burst splat/splash]; the character; its outline;
 * front strokes + droplets; the seal.
 *
 * Coordinates: output pixel (x, y) is layer pixel (x - ox, y - oy); the plugin
 * uses I_EXPAND_BUFFER so the aura has room outside a tight cut-out.
 */

#pragma once
#include "ZTFX_Common.h"
#include "ZTFX_RenderRows.h"
#include "ZTFX_SDF.h"

#include <cfloat>

namespace ztia {

using namespace ztfx;

enum { IA_PRESET_SUMI = 1, IA_PRESET_DRY, IA_PRESET_WET, IA_PRESET_VERMILION, IA_PRESET_INDIGO, IA_PRESET_BURST };
constexpr int IA_PRESET_COUNT = 6;
enum { IA_HOLD_PRESET = 1, IA_HOLD_2, IA_HOLD_3, IA_HOLD_4 };
enum { IA_SW_PRESET = 1, IA_SW_ON, IA_SW_OFF };
enum { IA_SHOW_ALL = 1, IA_SHOW_AURA };
enum { IA_EDGE_AUTO = 1, IA_EDGE_CLOSE, IA_EDGE_OPEN };
enum { IA_SEAL_BR = 1, IA_SEAL_BL, IA_SEAL_TR, IA_SEAL_TL };
constexpr float IA_FPS = 24.0f;          // timing is in frames at 24 fps, whatever the comp rate
constexpr int   IA_K = 28;               // segments per stroke centreline
constexpr int   IA_MAX_TONGUES = 160;

// ------------------------------------------------------------------ params
// The default member initialisers ARE the plugin defaults: ParamsSetup reads
// them from a default-constructed InkParams.
struct InkParams {
    int   preset = IA_PRESET_SUMI;
    float auraSize = 4.0f;          // % of figure: the wash shell all round
    float strokeHeight = 36.0f;     // % of figure: the tallest tongues
    float direction = 0.0f;         // degrees, AE angle (0 = up)
    int   hold = IA_HOLD_PRESET;    // From Preset | On 2s | On 3s | On 4s
    float frontStrokes = 0.12f;     // 0..1 share of side tongues painted over the figure
    int   seed = 1;

    float strokeCount = 26.0f;      // tongues round the figure
    float strokeWidth = 3.6f;       // % of figure, a main stroke's base width
    float taper = 0.6f;             // 0..1 how fast a stroke thins to its point
    float dryness = 0.5f;           // 0..1 bristle gaps (x preset)
    float flick = 0.5f;             // 0..1 tip curl (x preset)

    bool  customInk = false;        // off: the preset's ink and wash colours
    float inkCol[3] = { 22, 20, 24 };
    float washCol[3] = { 84, 82, 88 };
    float wash = 1.0f;              // x preset
    float washSpread = 1.0f;        // x
    float bleed = 0.4f;             // 0..1 (x preset)
    float grain = 0.5f;             // 0..1 paper grain

    float splatter = 0.5f;          // 0..2 (x preset)

    int   accent = IA_SW_PRESET;
    float accentCol[3] = { 206, 46, 30 };
    float accentAmt = 0.18f;        // share of tongues whose main stroke is accent ink

    float outline = 0.5f;           // % of figure (0 = off)
    bool  mono = false;             // Monochrome Character
    int   show = IA_SHOW_ALL;
    int   edges = IA_EDGE_AUTO;

    int   burst = IA_SW_PRESET;     // Ink Burst
    float burstStart = 0.0f;        // seconds (layer time)
    float burstDur = 1.2f;          // seconds

    int   seal = IA_SW_PRESET;
    int   sealPos = IA_SEAL_BR;
    float sealCol[3] = { 200, 36, 28 };
    float sealSize = 9.0f;          // % of the layer's short side
};

// ----------------------------------------------------------------- presets
struct IaPresetRow {
    unsigned char ink[3], wash[3];
    float heightMul, countMul, dryMul, washMul, bleedMul, splatMul, flickMul, widthMul, turb;
    int   hold;                     // frames at 24
    int   accentOn, sealOn, burstOn;
};

inline const IaPresetRow& iaPresetRow(int preset) {
    static const IaPresetRow T[IA_PRESET_COUNT] = {
        // Sumi Black: balanced black strokes over a grey wash
        { { 22, 20, 24 }, { 84, 82, 88 },   1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 3, 0, 0, 0 },
        // Dry Brush Fury: taller, more, scratchier strokes, lots of splatter, on 2s
        { { 14, 12, 14 }, { 96, 92, 92 },   1.30f, 1.35f, 1.70f, 0.55f, 0.40f, 2.00f, 1.50f, 0.90f, 1.40f, 2, 0, 0, 0 },
        // Wet Wash Calm: soft, wide, wet, bleeding, few drops, on 4s
        { { 34, 34, 40 }, { 104, 108, 116 }, 0.95f, 0.90f, 0.30f, 1.70f, 2.20f, 0.35f, 0.55f, 1.25f, 0.70f, 4, 0, 0, 0 },
        // Vermilion Accent: sumi with a few red seal-ink strokes + a seal
        { { 22, 20, 24 }, { 90, 86, 86 },   1.00f, 1.00f, 1.00f, 0.90f, 1.00f, 1.10f, 1.00f, 1.00f, 1.00f, 3, 1, 1, 0 },
        // Indigo Spirit: indigo ink, blue wash
        { { 22, 30, 72 }, { 70, 92, 150 },  1.05f, 1.00f, 0.90f, 1.30f, 1.30f, 0.80f, 1.10f, 1.00f, 1.00f, 3, 0, 0, 0 },
        // Ink Burst: splash in, then a lively sumi aura on 2s
        { { 20, 18, 22 }, { 84, 82, 88 },   1.10f, 1.10f, 1.20f, 0.90f, 1.00f, 1.50f, 1.20f, 1.00f, 1.10f, 2, 0, 0, 1 },
    };
    return T[std::min(IA_PRESET_COUNT, std::max(1, preset)) - 1];
}

// What a frame actually uses after the preset is applied. Colours 0..1.
struct IaLook {
    float ink[3], wash[3], accent[3], seal[3], paper[3];
    float heightMul = 1, countMul = 1, widthMul = 1, turb = 1, flick = 0.5f;
    float dry = 0.5f, washDens = 0.3f, bleed = 0.4f, splat = 0.5f;
    int   hold = 3;
    bool  accentOn = false, sealOn = false, burstOn = false;
};

inline IaLook iaResolve(const InkParams& P) {
    const IaPresetRow& R = iaPresetRow(P.preset);
    IaLook L;
    for (int c = 0; c < 3; ++c) {
        L.ink[c]    = P.customInk ? clampf(P.inkCol[c], 0, 255) / 255.0f : R.ink[c] / 255.0f;
        L.wash[c]   = P.customInk ? clampf(P.washCol[c], 0, 255) / 255.0f : R.wash[c] / 255.0f;
        L.accent[c] = clampf(P.accentCol[c], 0, 255) / 255.0f;
        L.seal[c]   = clampf(P.sealCol[c], 0, 255) / 255.0f;
    }
    L.paper[0] = 0.955f; L.paper[1] = 0.935f; L.paper[2] = 0.885f;   // warm rice paper
    L.heightMul = R.heightMul; L.countMul = R.countMul; L.widthMul = R.widthMul; L.turb = R.turb;
    L.flick    = saturate(P.flick * R.flickMul);
    L.dry      = saturate(P.dryness * R.dryMul);
    L.washDens = clampf(0.30f * P.wash * R.washMul, 0.0f, 0.9f);
    L.bleed    = clampf(P.bleed * R.bleedMul, 0.0f, 1.5f);
    L.splat    = clampf(P.splatter * R.splatMul, 0.0f, 4.0f);
    static const int H[4] = { 0, 2, 3, 4 };
    L.hold     = P.hold <= IA_HOLD_PRESET || P.hold > IA_HOLD_4 ? R.hold : H[P.hold - 1];
    L.accentOn = P.accent == IA_SW_PRESET ? R.accentOn != 0 : P.accent == IA_SW_ON;
    L.sealOn   = P.seal == IA_SW_PRESET ? R.sealOn != 0 : P.seal == IA_SW_ON;
    L.burstOn  = P.burst == IA_SW_PRESET ? R.burstOn != 0 : P.burst == IA_SW_ON;
    return L;
}

// How far outside the layer the aura can reach, in full-resolution layer
// pixels (the plugin's I_EXPAND_BUFFER margin). The figure is at most the
// layer, so this always holds the strokes; capped at ~2000 px.
inline float iaMargin(const InkParams& P, int layerW, int layerH) {
    const IaPresetRow& R = iaPresetRow(P.preset);
    const IaLook L = iaResolve(P);
    const float fig = std::max((float)layerH, 0.6f * (float)layerW);
    const float shell = clampf(P.auraSize, 0, 50) / 100.0f * clampf(P.washSpread, 0, 4) * 1.5f;
    const float tongue = clampf(P.strokeHeight, 0, 150) / 100.0f * R.heightMul * 1.30f * 1.08f;
    const float width = clampf(P.strokeWidth, 0, 10) / 100.0f * R.widthMul * 3.2f * std::max(1.0f, clampf(P.washSpread, 0, 4));
    const float splat = L.splat > 0 ? 0.10f : 0.0f;
    float reach = fig * (std::max(shell, tongue + splat) + width);
    if (L.burstOn) reach = std::max(reach, fig * 1.12f);
    return clampf(reach + 8.0f, 8.0f, 2000.0f);
}

// ------------------------------------------------------------------- views
struct IaView {
    uint8_t* base = nullptr;
    int  w = 0, h = 0, rowbytes = 0;
    bool deep = false;
    void init(PF_LayerDef* Ld) {
        base = reinterpret_cast<uint8_t*>(Ld->data); w = Ld->width; h = Ld->height; rowbytes = Ld->rowbytes;
        deep = PF_WORLD_IS_DEEP(Ld) != 0;
    }
    bool valid() const { return base && w > 0 && h > 0; }
    int  pixBytes() const { return deep ? (int)sizeof(PF_Pixel16) : (int)sizeof(PF_Pixel); }
    // o = { r, g, b, a } 0..1, straight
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
inline void iaCopyPx(const IaView& src, int sx, int sy, const IaView& dst, int x, int y) {
    if (!src.valid() || sx < 0 || sy < 0 || sx >= src.w || sy >= src.h) { dst.clear(x, y); return; }
    if (src.deep == dst.deep) {
        std::memcpy(dst.base + (size_t)y * dst.rowbytes + (size_t)x * dst.pixBytes(),
                    src.base + (size_t)sy * src.rowbytes + (size_t)sx * src.pixBytes(), (size_t)dst.pixBytes());
        return;
    }
    float c[4]; src.get(sx, sy, c); dst.put(x, y, c);
}

// ------------------------------------------------------------------- stats
struct IaStats {
    float figPx = 0;                // figure size, output px
    float cell = 0;
    int   tongues = 0, strokes = 0, frontStrokes = 0, accentStrokes = 0, drops = 0;
    int   splashStrokes = 0;
    long long drawing = 0;
    long long burstK = -999;        // drawings since the burst started (<0 before)
    bool  impact = false;
    float scale = 1.0f;             // aura growth 0..~1.1
    bool  sealDrawn = false;
    float ccx = 0, ccy = 0;         // figure centroid, output px
};

namespace detail {

struct V2 { float x, y; };

inline long long floorDiv(long long a, long long b) {
    long long q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) --q;
    return q;
}
inline float H3(uint32_t a, uint32_t b, uint32_t c) {
    return hash1(a * 73856093u ^ (b + 0x9e3779b9u) * 19349663u ^ (c + 0x7f4a7c15u) * 83492791u);
}
inline float wrapPi(float a) {
    while (a > kPI) a -= 2.0f * kPI;
    while (a < -kPI) a += 2.0f * kPI;
    return a;
}
// paper tooth, 0..1 (high = raised fibre / pore that ink skips)
inline float paperTex(float Lx, float Ly, uint32_t seed) {
    const float f1 = vnoise2(Lx * 0.42f, Ly * 0.06f, seed);
    const float f2 = vnoise2(Lx * 0.06f + 13.1f, Ly * 0.42f, seed + 1u);
    const float pore = vnoise2(Lx * 0.85f, Ly * 0.85f, seed + 2u);
    return saturate(0.55f * std::max(f1, f2) + 0.45f * pore);
}
// long paper fibres for bleed / feathering, 0..1
inline float fibreTex(float Lx, float Ly, uint32_t seed) {
    const float a = vnoise2(Lx * 0.30f, Ly * 0.045f, seed + 5u);
    const float b = vnoise2(Lx * 0.045f + 7.7f, Ly * 0.30f, seed + 6u);
    const float c = vnoise2((Lx + Ly) * 0.21f, (Lx - Ly) * 0.032f, seed + 7u);
    const float m = std::max(std::max(a, b), c);
    return m * m;
}

// a brush stroke, in output pixels
struct Stroke {
    V2    p[IA_K + 1];
    int   np = 0;
    float W = 1;            // half-width at full press (output px)
    float taperExp = 1;
    float press = 0.6f;     // width at the very start, x W (pressing in)
    float dens = 0.9f, dry = 0.5f, wet = 0.4f, rag = 0.6f, bleed = 0.4f;
    int   col = 0;          // 0 ink, 1 wash, 2 accent
    bool  front = false;
    uint32_t seed = 0;
    float len = 1;          // output px
    float bristles = 7;     // bristle bands across the stroke
    float fade = 1;         // overall multiplier (burst splash drying)
};

struct Drop {
    V2 c; V2 d;             // centre, unit direction of travel (tail points back)
    float r = 1, elong = 1, dens = 0.9f;
    int col = 0;
    bool front = false;
    uint32_t seed = 0;
};

// premultiplied RGBA, 16-bit, over a bounding box of the output
struct InkBuf {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<uint16_t> v;
    std::vector<uint8_t> occ;       // 1 = hidden behind a fully opaque figure pixel (skip the work)
    bool hidden(int x, int y) const { return !occ.empty() && occ[(size_t)(y - y0) * w + (x - x0)] != 0; }
    void init(int bx0, int by0, int bx1, int by1, int dw, int dh) {   // inclusive box, clamped
        bx0 = std::max(0, bx0); by0 = std::max(0, by0); bx1 = std::min(dw - 1, bx1); by1 = std::min(dh - 1, by1);
        if (bx1 < bx0 || by1 < by0) { w = h = 0; v.clear(); return; }
        x0 = bx0; y0 = by0; w = bx1 - bx0 + 1; h = by1 - by0 + 1;
        v.assign((size_t)w * h * 4, 0);
    }
    bool in(int x, int y) const { return x >= x0 && y >= y0 && x < x0 + w && y < y0 + h; }
    void over(int x, int y, const float c[3], float a) {
        if (a <= 0.0f || !in(x, y)) return;
        a = std::min(1.0f, a);
        uint16_t* q = &v[((size_t)(y - y0) * w + (x - x0)) * 4];
        const float k = 1.0f - a;
        for (int i = 0; i < 3; ++i) q[i] = (uint16_t)std::lround(std::min(65535.0f, q[i] * k + c[i] * a * 65535.0f));
        q[3] = (uint16_t)std::lround(std::min(65535.0f, q[3] * k + a * 65535.0f));
    }
    // premultiplied 0..1
    void get(int x, int y, float o[4]) const {
        if (!in(x, y)) { o[0] = o[1] = o[2] = o[3] = 0.0f; return; }
        const uint16_t* q = &v[((size_t)(y - y0) * w + (x - x0)) * 4];
        const float k = 1.0f / 65535.0f;
        o[0] = q[0] * k; o[1] = q[1] * k; o[2] = q[2] * k; o[3] = q[3] * k;
    }
};

struct BBox {
    float x0 = FLT_MAX, y0 = FLT_MAX, x1 = -FLT_MAX, y1 = -FLT_MAX;
    void add(float x, float y, float r) { x0 = std::min(x0, x - r); y0 = std::min(y0, y - r); x1 = std::max(x1, x + r); y1 = std::max(y1, y + r); }
    bool empty() const { return x1 < x0; }
};

inline float strokeWidthAt(const Stroke& S, float s) {
    const float pressIn = S.press + (1.0f - S.press) * smoothstepf(0.0f, 0.16f, s);
    return S.W * pressIn * std::pow(std::max(0.0f, 1.0f - s), S.taperExp);
}

inline float strokeReach(const Stroke& S) {
    return S.W * 1.45f + (S.bleed > 0.0f ? S.W * 2.2f + 2.0f : 0.0f) + 2.0f;
}

// the ink of one stroke at (s, signed lateral distance), 0..1 alpha
inline float strokeInk(const Stroke& S, float s, float lat, float Lx, float Ly, float grain, uint32_t pseed) {
    const float wS = strokeWidthAt(S, s);
    const float d = std::fabs(lat);
    const float side = lat >= 0.0f ? 1.0f : 0.0f;
    const float sl = s * S.len;
    const float W = std::max(0.5f, S.W);
    const float r1 = vnoise1(sl / (W * 0.85f) + side * 17.3f, S.seed + 3u) - 0.5f;
    const float r2 = vnoise1(sl / (W * 0.22f) + side * 5.1f, S.seed + 4u) - 0.5f;
    const float ragK = S.rag * (0.55f + 0.9f * s);
    const float edge = wS * (1.0f + ragK * (0.42f * r1 + 0.30f * r2));
    float a = 0.0f;
    if (wS > 0.05f) {
        float cov = saturate(edge - d + 0.5f);
        if (cov > 0.0f) {
            const float q = clampf(lat / std::max(wS, 0.5f), -1.3f, 1.3f);
            const float qb = (q + 1.3f) * S.bristles;
            if (S.dry > 0.0f) {
                // bristle streaks: fast across, slow along; open toward the dry end and the flanks
                const float B = 0.62f * vnoise2(qb, sl / (W * 7.0f), S.seed + 5u)
                              + 0.38f * vnoise2(qb * 2.7f, sl / (W * 2.4f), S.seed + 6u);
                float lvl = S.dry * (0.92f * smoothstepf(0.14f, 0.96f, s) + 0.26f * q * q * smoothstepf(0.04f, 0.45f, s));
                lvl = std::min(lvl, 0.93f);
                cov *= smoothstepf(lvl - 0.045f, lvl + 0.045f, B);
            }
            const float stri = 1.0f - 0.16f * vnoise2(qb * 4.6f, sl / (W * 1.3f), S.seed + 7u);
            float dens = S.dens * (1.0f - 0.48f * std::pow(s, 1.4f) * (0.35f + 0.65f * S.dry))
                       + 0.10f * (1.0f - smoothstepf(0.0f, 0.12f, s));
            dens += S.wet * 0.32f * smoothstepf(0.55f, 1.0f, std::fabs(q)) * S.dens;   // wet edge
            a = cov * saturate(dens * stri);
        }
    }
    // bleed into the paper past the edge, along the fibres, wet part only
    if (S.bleed > 0.0f && d > edge - 0.5f) {
        const float fall = std::exp(-(d - edge) / (W * 0.55f + 1.0f));
        const float fib = fibreTex(Lx, Ly, pseed);
        const float bl = S.bleed * (0.25f + 0.75f * S.wet) * (1.0f - 0.8f * s) * fall * (0.25f + 0.75f * fib) * 0.42f * S.dens;
        a = std::max(a, bl);
    }
    if (grain > 0.0f && a > 0.0f) {
        const float t = paperTex(Lx, Ly, pseed);
        a *= 1.0f - grain * (0.22f + 0.40f * S.dry) * smoothstepf(0.55f, 0.88f, t);
    }
    return a * S.fade;
}

// rasterise one stroke into a buffer (closest-segment search per pixel)
struct Scratch { std::vector<float> best, sv, lat; };

template <class ToL>
inline void drawStroke(const Stroke& S, InkBuf& buf, const float col[3], float grain, uint32_t pseed, ToL toL, Scratch& sc) {
    if (S.np < 2 || buf.w <= 0) return;
    const float R = strokeReach(S);
    BBox bb;
    for (int i = 0; i < S.np; ++i) bb.add(S.p[i].x, S.p[i].y, R);
    const int bx0 = std::max(buf.x0, (int)std::floor(bb.x0)), by0 = std::max(buf.y0, (int)std::floor(bb.y0));
    const int bx1 = std::min(buf.x0 + buf.w - 1, (int)std::ceil(bb.x1)), by1 = std::min(buf.y0 + buf.h - 1, (int)std::ceil(bb.y1));
    if (bx1 < bx0 || by1 < by0) return;
    const int bw = bx1 - bx0 + 1, bh = by1 - by0 + 1;
    const size_t N = (size_t)bw * bh;
    sc.best.assign(N, FLT_MAX); sc.sv.resize(N); sc.lat.resize(N);
    const float segN = (float)(S.np - 1);
    for (int i = 0; i + 1 < S.np; ++i) {
        const V2 a = S.p[i], b = S.p[i + 1];
        const float ex = b.x - a.x, ey = b.y - a.y;
        const float l2 = ex * ex + ey * ey;
        const float il = l2 > 1e-8f ? 1.0f / std::sqrt(l2) : 0.0f;
        const float wseg = std::max(strokeWidthAt(S, (float)i / segN), strokeWidthAt(S, (float)(i + 1) / segN));
        const float rr = std::min(R, wseg * 1.45f + (S.bleed > 0.0f ? S.W * 2.2f + 2.0f : 0.0f) + 2.0f);
        const int sx0 = std::max(bx0, (int)std::floor(std::min(a.x, b.x) - rr)), sx1 = std::min(bx1, (int)std::ceil(std::max(a.x, b.x) + rr));
        const int sy0 = std::max(by0, (int)std::floor(std::min(a.y, b.y) - rr)), sy1 = std::min(by1, (int)std::ceil(std::max(a.y, b.y) + rr));
        for (int y = sy0; y <= sy1; ++y) {
            const float py = (float)y + 0.5f;
            for (int x = sx0; x <= sx1; ++x) {
                const float px = (float)x + 0.5f;
                float t = l2 > 1e-8f ? ((px - a.x) * ex + (py - a.y) * ey) / l2 : 0.0f;
                t = clampf(t, 0.0f, 1.0f);
                const float qx = a.x + t * ex - px, qy = a.y + t * ey - py;
                const float d2 = qx * qx + qy * qy;
                const size_t k = (size_t)(y - by0) * bw + (x - bx0);
                if (d2 < sc.best[k]) {
                    sc.best[k] = d2;
                    sc.sv[k] = ((float)i + t) / segN;
                    const float cr = (ex * (py - a.y) - ey * (px - a.x)) * il;
                    const float dd = std::sqrt(d2);
                    sc.lat[k] = cr >= 0.0f ? dd : -dd;
                }
            }
        }
    }
    const float R2 = R * R;
    for (int y = by0; y <= by1; ++y)
        for (int x = bx0; x <= bx1; ++x) {
            const size_t k = (size_t)(y - by0) * bw + (x - bx0);
            if (sc.best[k] > R2 || buf.hidden(x, y)) continue;
            float Lx, Ly; toL((float)x + 0.5f, (float)y + 0.5f, Lx, Ly);
            const float a = strokeInk(S, sc.sv[k], sc.lat[k], Lx, Ly, grain, pseed);
            if (a > 0.002f) buf.over(x, y, col, a);
        }
}

inline float dropInk(const Drop& D, float px, float py) {
    const float rx = px - D.c.x, ry = py - D.c.y;
    const float u = rx * D.d.x + ry * D.d.y, v = -rx * D.d.y + ry * D.d.x;
    const float r = std::max(0.35f, D.r);
    float un, vn;
    if (u < 0.0f && D.elong > 1.0f) {
        un = u / (r * D.elong);
        const float narrow = std::max(0.12f, 1.0f + un * 0.85f);   // tail narrows back toward the tip it flew from
        vn = v / (r * narrow);
    } else { un = u / r; vn = v / r; }
    const float dist = std::sqrt(un * un + vn * vn);
    const float th = std::atan2(vn, un);
    const float edge = 1.0f + 0.30f * (vnoise2(std::cos(th) * 2.2f + 5.0f, std::sin(th) * 2.2f + 5.0f, D.seed) - 0.5f);
    const float cov = saturate((edge - dist) * r + 0.5f);
    return cov * D.dens * (0.86f + 0.2f * smoothstepf(0.55f, 1.0f, dist));
}
inline float dropReach(const Drop& D) { return std::max(0.35f, D.r) * (std::max(1.0f, D.elong) + 1.4f) + 2.0f; }

template <class ToL>
inline void drawDrop(const Drop& D, InkBuf& buf, const float col[3], float grain, uint32_t pseed, ToL toL) {
    const float R = dropReach(D);
    const int x0 = std::max(buf.x0, (int)std::floor(D.c.x - R)), x1 = std::min(buf.x0 + buf.w - 1, (int)std::ceil(D.c.x + R));
    const int y0 = std::max(buf.y0, (int)std::floor(D.c.y - R)), y1 = std::min(buf.y0 + buf.h - 1, (int)std::ceil(D.c.y + R));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            if (buf.hidden(x, y)) continue;
            float a = dropInk(D, (float)x + 0.5f, (float)y + 0.5f);
            if (a <= 0.002f) continue;
            if (grain > 0.0f) {
                float Lx, Ly; toL((float)x + 0.5f, (float)y + 0.5f, Lx, Ly);
                a *= 1.0f - grain * 0.25f * smoothstepf(0.55f, 0.85f, paperTex(Lx, Ly, pseed));
            }
            buf.over(x, y, col, a);
        }
}

// the seal's ink at local coords u,v in [-0.5, 0.5] (rotated), 0..1
inline float sealInk(float u, float v, uint32_t seed, float sizePx) {
    // worn, slightly irregular square edge
    const float th = std::atan2(v, u);
    const float wob = 0.012f * (vnoise2(std::cos(th) * 5.0f + 3.0f, std::sin(th) * 5.0f + 3.0f, seed + 1u) - 0.5f) * 2.0f;
    const float box = std::max(std::fabs(u), std::fabs(v));
    const float aa = 1.0f / std::max(4.0f, sizePx);
    float a = saturate((0.5f + wob - box) / aa + 0.5f);
    if (a <= 0.0f) return 0.0f;
    // inner frame line, carved out
    const float fr = std::fabs(box - 0.425f);
    float carve = saturate((0.018f - fr) / aa + 0.5f);
    // abstract carved marks: bars on a 4x4 grid, never a real glyph
    const float g0 = -0.34f, gs = 0.68f / 4.0f;
    for (int m = 0; m < 7; ++m) {
        const uint32_t mu = (uint32_t)m;
        const int ci = (int)(H3(mu, seed, 11) * 4.0f), cj = (int)(H3(mu, seed, 12) * 4.0f);
        const bool horiz = H3(mu, seed, 13) < 0.55f;
        const int len = 1 + (int)(H3(mu, seed, 14) * 2.99f);
        const float th2 = gs * (0.16f + 0.10f * H3(mu, seed, 15));
        float x0, x1, y0, y1;
        if (horiz) {
            x0 = g0 + gs * ci + gs * 0.15f; x1 = std::min(-g0, g0 + gs * (ci + len) - gs * 0.15f);
            const float cy = g0 + gs * (cj + 0.5f); y0 = cy - th2; y1 = cy + th2;
        } else {
            y0 = g0 + gs * cj + gs * 0.15f; y1 = std::min(-g0, g0 + gs * (cj + len) - gs * 0.15f);
            const float cx = g0 + gs * (ci + 0.5f); x0 = cx - th2; x1 = cx + th2;
        }
        const float dx = std::max(x0 - u, u - x1), dy = std::max(y0 - v, v - y1);
        const float sd = std::max(dx, dy) - 0.006f * (vnoise2(u * 40.0f, v * 40.0f, seed + 20u + mu) - 0.5f);
        carve = std::max(carve, saturate(-sd / aa + 0.5f));
    }
    a *= 1.0f - carve;
    // uneven stamp ink: mottling + specks where the paper missed the ink
    const float mot = vnoise2(u * 9.0f, v * 9.0f, seed + 30u);
    const float speck = vnoise2(u * 38.0f, v * 38.0f, seed + 31u);
    a *= 0.80f + 0.20f * mot;
    a *= smoothstepf(0.10f, 0.20f, speck) * 0.85f + 0.15f;
    return a * 0.94f;
}

} // namespace detail

// ------------------------------------------------------------------ render
// src: the layer. dst: the (expanded) output; output pixel (x,y) = layer pixel
// (x-ox, y-oy). ds: downsample factor. timeSec: layer time in seconds.
inline PF_Err iaRender(const IaView& src, const IaView& dst, int ox, int oy, float ds,
                     const InkParams& P, double timeSec, IaStats* stats, PF_InData* host = nullptr) {
    using namespace detail;
    if (!dst.valid()) return PF_Err_NONE;
    if (stats) *stats = IaStats();
    auto clearAll = [&]() { for (int y = 0; y < dst.h; ++y) std::memset(dst.base + (size_t)y * dst.rowbytes, 0, (size_t)dst.pixBytes() * dst.w); };
    auto passThrough = [&]() {
        for (int y = 0; y < dst.h; ++y)
            for (int x = 0; x < dst.w; ++x) iaCopyPx(src, x - ox, y - oy, dst, x, y);
    };
    if (!src.valid()) { clearAll(); return PF_Err_NONE; }
    if (!(ds > 0.0f)) ds = 1.0f;

    const IaLook L = iaResolve(P);
    const uint32_t seed = (uint32_t)std::max(0, P.seed) * 7919u + 17u;
    const uint32_t pseed = seed + 9001u;                       // paper texture: never boils
    auto toL = [&](float x, float y, float& Lx, float& Ly) { Lx = (x - (float)ox) / ds; Ly = (y - (float)oy) / ds; };

    // ---- clock: drawings on 2s/3s/4s at 24 fps
    const double f24 = timeSec * (double)IA_FPS;
    const long long frame24 = (long long)std::floor(f24 + 1e-4);
    const long long n = floorDiv(frame24, L.hold);
    const double tStep = (double)(n * L.hold) / (double)IA_FPS;
    const uint32_t nu = (uint32_t)n;
    if (stats) stats->drawing = n;

    // ---- ink burst envelope
    float scale = 1.0f;
    long long bk = -999;
    float pB = 2.0f;
    const double bDur = std::max(1.0 / IA_FPS, (double)P.burstDur);
    if (L.burstOn) {
        const long long d0 = (long long)std::ceil(((double)P.burstStart * IA_FPS - 1e-4) / L.hold);
        bk = n - d0;
        pB = (float)((tStep - (double)P.burstStart) / bDur);
        if (bk < 0) scale = 0.0f;
        else if (pB < 1.0f) {
            const float g = saturate((pB - 0.28f) / 0.72f);
            const float c1 = 1.9f, c3 = c1 + 1.0f;                          // ease-out-back
            scale = g <= 0.0f ? 0.0f : 1.0f + c3 * std::pow(g - 1.0f, 3.0f) + c1 * std::pow(g - 1.0f, 2.0f);
            scale = std::max(0.0f, scale);
        }
    }
    const bool impact = L.burstOn && bk == 0;
    const bool splashLive = L.burstOn && bk >= 1 && pB < 1.0f;
    if (stats) { stats->scale = scale; stats->burstK = bk; stats->impact = impact; }

    // ---- analysis grid (output px per cell; same cell count at any resolution)
    const float cs = std::max(1.0f, (float)std::max(src.w, src.h) / 220.0f);
    const int LW = (int)std::ceil((float)src.w / cs), LH = (int)std::ceil((float)src.h / cs);
    const float figUB = std::max((float)src.h, 0.6f * (float)src.w);
    const float shellUB = figUB * clampf(P.auraSize, 0, 50) / 100.0f * clampf(P.washSpread, 0, 4) * 1.5f;
    const int pad = std::min(160, (int)std::ceil(shellUB / cs) + 3);
    const int GW = LW + 2 * pad, GH = LH + 2 * pad;
    const size_t NC = (size_t)GW * GH;
    auto gid = [&](int x, int y) { return (size_t)y * GW + x; };
    if (stats) stats->cell = cs;

    std::vector<float> cov(NC, 0.0f);
    std::vector<int> colN(GW, 0), rowN(GH, 0);
    std::vector<int> colOf(src.w), rowOf(src.h);
    for (int x = 0; x < src.w; ++x) { colOf[x] = std::min(LW - 1, (int)((float)x / cs)) + pad; ++colN[colOf[x]]; }
    for (int y = 0; y < src.h; ++y) { rowOf[y] = std::min(LH - 1, (int)((float)y / cs)) + pad; ++rowN[rowOf[y]]; }
    for (int y = 0; y < src.h; ++y) {
        const int gy = rowOf[y];
        for (int x = 0; x < src.w; ++x) cov[gid(colOf[x], gy)] += src.alpha(x, y);
    }
    std::vector<uint8_t> chr(NC, 0), ext(NC, 0);
    int bx0 = GW, bx1 = -1, by0 = GH, by1 = -1, nFig = 0;
    double cxSum = 0, cySum = 0;
    const int lcx0 = pad, lcx1 = pad + LW - 1, lcy0 = pad, lcy1 = pad + LH - 1;
    for (int y = lcy0; y <= lcy1; ++y)
        for (int x = lcx0; x <= lcx1; ++x) {
            const size_t g = gid(x, y);
            const float cnt = (float)(colN[x] * rowN[y]);
            cov[g] = cnt > 0 ? cov[g] / cnt : 0.0f;
            if (cov[g] >= 0.5f) {
                chr[g] = 1; ++nFig; cxSum += x; cySum += y;
                bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y);
            }
        }
    if (nFig == 0) { passThrough(); return PF_Err_NONE; }

    // a figure cut by the layer edge continues past it (Auto: one unbroken run
    // of figure covers >= 22 % of that edge)
    bool openL = false, openR = false, openT = false, openB = false;
    if (P.edges != IA_EDGE_CLOSE) {
        auto frac = [&](bool vertical, int at) {
            int run = 0, best = 0, nn = 0;
            const int a0 = vertical ? lcy0 : lcx0, a1 = vertical ? lcy1 : lcx1;
            for (int i = a0; i <= a1; ++i) {
                const bool on = vertical ? chr[gid(at, i)] != 0 : chr[gid(i, at)] != 0;
                run = on ? run + 1 : 0; best = std::max(best, run); ++nn;
            }
            return nn ? (float)best / (float)nn : 0.0f;
        };
        const float need = P.edges == IA_EDGE_OPEN ? 1e-6f : 0.22f;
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

    const float figCells = std::max((float)(by1 - by0 + 1), 0.6f * (float)(bx1 - bx0 + 1));
    const float fig = figCells * cs;                            // output px
    auto cellX = [&](float gx) { return (gx - (float)pad + 0.5f) * cs + (float)ox; };
    auto cellY = [&](float gy) { return (gy - (float)pad + 0.5f) * cs + (float)oy; };
    const float ccx = cellX((float)(cxSum / nFig)), ccy = cellY((float)(cySum / nFig));
    if (stats) { stats->figPx = fig; stats->ccx = ccx; stats->ccy = ccy; }

    // ---- direction (AE angle: 0 = up, clockwise)
    const float ang = P.direction * kPI / 180.0f;
    const float dx = std::sin(ang), dy = -std::cos(ang);
    const float px_ = -dy, py_ = dx;                            // across the flow
    const float dirA = std::atan2(dy, dx);
    const float turb = L.turb;

    // ---- distance outside the figure + outward normals
    Plane D; D.init(GW, GH);
    for (size_t g = 0; g < NC; ++g) D.v[g] = chr[g] ? 0.0f : 1e20f;
    edt2dSquared(D);
    for (size_t g = 0; g < NC; ++g) D.v[g] = std::sqrt(D.v[g]);
    Plane M; M.init(GW, GH);
    for (size_t g = 0; g < NC; ++g) M.v[g] = chr[g] ? 1.0f : 0.0f;
    blurPlane(M, 1.6f);
    auto normalAt = [&](int x, int y, float& nx, float& ny) {
        const int xa = std::max(0, x - 1), xb = std::min(GW - 1, x + 1), ya = std::max(0, y - 1), yb = std::min(GH - 1, y + 1);
        nx = -(M.at(xb, y) - M.at(xa, y)); ny = -(M.at(x, yb) - M.at(x, ya));
        const float l = std::sqrt(nx * nx + ny * ny);
        if (l < 1e-6f) { nx = dx; ny = dy; return; }      // flat interior: face the flow
        nx /= l; ny /= l;
    };

    // silhouette cells (not on a cut edge)
    std::vector<int> boundary;
    for (int y = 0; y < GH; ++y)
        for (int x = 0; x < GW; ++x) {
            const size_t g = gid(x, y);
            if (!chr[g] || ext[g]) continue;
            const bool open = (x == 0 || !chr[g - 1]) || (x == GW - 1 || !chr[g + 1]) ||
                              (y == 0 || !chr[g - GW]) || (y == GH - 1 || !chr[g + GW]);
            if (open) boundary.push_back((int)g);
        }

    // ---- geometry
    std::vector<Stroke> strokes;                                 // in paint order within a layer
    std::vector<Drop> drops;
    strokes.reserve(512); drops.reserve(1024);
    const float Wbase = clampf(P.strokeWidth, 0.0f, 10.0f) / 100.0f * fig * L.widthMul * 0.5f;   // half-width
    const float taperExp = 0.30f + 1.25f * saturate(P.taper);
    const float splat = L.splat;
    const float fp = saturate(P.frontStrokes);
    int nTongue = 0, nFront = 0, nAccent = 0, nSplash = 0;

    // centreline integration through the flow field
    auto integrate = [&](Stroke& S, V2 root, float vx, float vy, float len, uint32_t ts, float swayAmp, float flickAmt, float follow) {
        float a = std::atan2(vy, vx);
        const float ph = H3(ts, nu, seed + 51u) * 2.0f * kPI;
        const float fr = 1.0f + 1.3f * H3(ts, nu, seed + 52u);
        const float fsign = H3(ts, nu, seed + 53u) < 0.5f ? -1.0f : 1.0f;
        V2 p = root;
        S.p[0] = p;
        const float step = len / (float)IA_K;
        for (int j = 1; j <= IA_K; ++j) {
            const float s = (float)j / (float)IA_K;
            const float fld = (vnoise2(p.x / (fig * 0.22f), p.y / (fig * 0.22f) + (float)n * 0.41f, seed + 5u) - 0.5f) * 0.8f * turb;
            const float sway = swayAmp * std::sin(ph + s * fr * 2.0f * kPI) * turb;
            const float flk = fsign * flickAmt * std::pow(smoothstepf(0.58f, 1.0f, s), 1.4f);
            const float target = dirA + fld + sway + flk;
            const float rate = follow * (0.10f + 0.30f * s);
            a += wrapPi(target - a) * rate;
            p.x += std::cos(a) * step; p.y += std::sin(a) * step;
            S.p[j] = p;
        }
        S.np = IA_K + 1;
        S.len = len;
    };
    auto sampleMain = [&](const Stroke& S, float s, V2& p, V2& nrm) {
        const float f = clampf(s, 0.0f, 1.0f) * (float)(S.np - 1);
        const int i = std::min(S.np - 2, (int)f);
        const float t = f - (float)i;
        p.x = S.p[i].x + (S.p[i + 1].x - S.p[i].x) * t; p.y = S.p[i].y + (S.p[i + 1].y - S.p[i].y) * t;
        float tx = S.p[i + 1].x - S.p[i].x, ty = S.p[i + 1].y - S.p[i].y;
        const float l = std::sqrt(tx * tx + ty * ty);
        if (l > 1e-6f) { tx /= l; ty /= l; } else { tx = dx; ty = dy; }
        nrm.x = -ty; nrm.y = tx;
    };
    auto addSplatter = [&](const Stroke& S, uint32_t ts, bool front, float amount) {
        if (amount <= 0.0f) return;
        V2 tip = S.p[S.np - 1], prev = S.p[S.np - 3];
        float tx = tip.x - prev.x, ty = tip.y - prev.y;
        const float l = std::sqrt(tx * tx + ty * ty);
        if (l > 1e-6f) { tx /= l; ty /= l; } else { tx = dx; ty = dy; }
        const float W = std::max(0.8f, S.W);
        const int nd = (int)std::floor(amount * (1.0f + 4.0f * H3(ts, nu, seed + 60u)) + H3(ts, nu, seed + 61u));
        for (int k = 0; k < nd; ++k) {
            const uint32_t ku = (uint32_t)k;
            Drop d;
            const float h1 = H3(ts * 31u + ku, nu, seed + 62u), h2 = H3(ts * 31u + ku, nu, seed + 63u), h3 = H3(ts * 31u + ku, nu, seed + 64u);
            const float spread = (h2 - 0.5f) * 1.3f;
            const float ddx = tx * std::cos(spread) - ty * std::sin(spread), ddy = tx * std::sin(spread) + ty * std::cos(spread);
            const float dist = W * (0.6f + 7.0f * h1 * h1);
            d.c = { tip.x + ddx * dist, tip.y + ddy * dist };
            d.d = { ddx, ddy };
            d.r = W * (0.10f + 0.48f * h3 * h3);
            d.elong = H3(ts * 31u + ku, nu, seed + 65u) < 0.45f ? 1.6f + 2.0f * h1 : 1.0f;
            d.dens = 0.88f;
            d.front = front;
            d.seed = seed + ts * 131u + ku * 7u + nu * 977u;
            drops.push_back(d);
        }
        // fine spray
        const int nsp = (int)std::floor(amount * 5.0f * H3(ts, nu, seed + 66u));
        for (int k = 0; k < nsp; ++k) {
            const uint32_t ku = (uint32_t)k + 100u;
            Drop d;
            const float a = H3(ts * 31u + ku, nu, seed + 67u) * 2.0f * kPI;
            const float rr = W * (1.0f + 5.0f * H3(ts * 31u + ku, nu, seed + 68u));
            d.c = { tip.x + std::cos(a) * rr + tx * W * 2.0f, tip.y + std::sin(a) * rr + ty * W * 2.0f };
            d.d = { tx, ty };
            d.r = std::max(0.45f * ds, W * 0.06f * (0.5f + H3(ts * 31u + ku, nu, seed + 69u)));
            d.elong = 1.0f; d.dens = 0.85f; d.front = front;
            d.seed = seed + ts * 137u + ku * 11u;
            drops.push_back(d);
        }
    };

    // ---- the boiling aura tongues
    std::vector<Stroke> washS, inkS, accS, frontS;
    if (scale > 0.0f && !boundary.empty()) {
        const int want = std::min(IA_MAX_TONGUES, std::max(1, (int)std::lround(clampf(P.strokeCount, 1, 200) * L.countMul)));
        const float perim = (float)boundary.size() * cs;
        const float minSp = perim / (float)want * 0.62f;
        // per-drawing shuffled order -> new roots every drawing (boil)
        std::vector<std::pair<float, int>> order(boundary.size());
        for (size_t i = 0; i < boundary.size(); ++i) order[i] = { H3((uint32_t)boundary[i], nu, seed + 1u), boundary[i] };
        std::sort(order.begin(), order.end());
        std::vector<V2> roots;
        std::vector<int> rootCell;
        for (size_t i = 0; i < order.size() && (int)roots.size() < want; ++i) {
            const int g = order[i].second;
            const V2 p = { cellX((float)(g % GW)), cellY((float)(g / GW)) };
            bool ok = true;
            for (const V2& q : roots) { const float ex = q.x - p.x, ey = q.y - p.y; if (ex * ex + ey * ey < minSp * minSp) { ok = false; break; } }
            if (ok) { roots.push_back(p); rootCell.push_back(g); }
        }
        float projTop = -FLT_MAX, projBot = FLT_MAX;
        for (int c = 0; c < 4; ++c) {
            const float qx = cellX((float)((c & 1) ? bx1 : bx0)), qy = cellY((float)((c & 2) ? by1 : by0));
            projTop = std::max(projTop, qx * dx + qy * dy); projBot = std::min(projBot, qx * dx + qy * dy);
        }
        const float Hmax = clampf(P.strokeHeight, 0.0f, 150.0f) / 100.0f * fig * L.heightMul * scale;
        for (size_t r = 0; r < roots.size(); ++r) {
            const int g = rootCell[r];
            const int gx = g % GW, gy = g / GW;
            const uint32_t ts = (uint32_t)g * 2654435761u + 7u;       // tongue id (cell-stable)
            float nx, ny; normalAt(gx, gy, nx, ny);
            const float e = nx * dx + ny * dy;
            const V2 R = roots[r];
            // tall where the silhouette faces the flow, a stub underneath
            const float face = 0.08f + 0.92f * smoothstepf(-0.45f, 0.95f, e);
            const float u = (R.x * px_ + R.y * py_) / fig;
            const float slow = 0.70f + 0.60f * vnoise2(u * 5.5f, (float)n * 0.31f, seed + 9u);
            const float hJ = 0.70f + 0.30f * H3(ts, nu, seed + 10u);
            float len = Hmax * face * slow * hJ;
            // a path that runs straight back into the figure is a gap between limbs
            float vx = nx + dx * 0.9f, vy = ny + dy * 0.9f;
            { const float l = std::sqrt(vx * vx + vy * vy); if (l < 1e-4f) { vx = px_; vy = py_; } else { vx /= l; vy /= l; } }
            {
                bool blocked = false;
                const int steps = 8;
                for (int k = 2; k <= steps && !blocked; ++k) {
                    const float t = fig * 0.10f * (float)k / (float)steps;
                    const int qx = (int)std::floor((R.x + vx * t - (float)ox) / cs) + pad;
                    const int qy = (int)std::floor((R.y + vy * t - (float)oy) / cs) + pad;
                    if (qx < 0 || qy < 0 || qx >= GW || qy >= GH) break;
                    if (chr[gid(qx, qy)]) blocked = true;
                }
                if (blocked) len *= 0.35f;
            }
            len = std::max(len, fig * 0.05f * scale);
            if (len < 2.0f) continue;
            ++nTongue;
            const float W = std::max(0.6f, Wbase * (0.55f + 0.55f * face) * (0.8f + 0.4f * H3(ts, nu, seed + 11u)) * std::min(1.0f, 0.4f + 0.6f * scale));
            const float projR = R.x * dx + R.y * dy;
            const bool lowEnough = (projR - projBot) / std::max(1.0f, projTop - projBot) < 0.68f;   // never across the face
            const bool front = fp > 0.0f && e < 0.5f && lowEnough && H3(ts, nu, seed + 12u) < fp;
            const float sink = front ? W * 2.2f + fig * 0.03f : W * 1.6f;
            const V2 root = { R.x - nx * sink, R.y - ny * sink };
            const float flen = front ? len * 0.72f : len;

            Stroke S;
            S.W = front ? W * 0.85f : W;
            S.taperExp = taperExp;
            S.press = 0.55f + 0.2f * H3(ts, nu, seed + 13u);
            S.dens = 1.0f;
            S.dry = L.dry;
            S.wet = 0.25f + 0.55f * (1.0f - L.dry);
            S.rag = 0.45f + 0.5f * L.dry;
            S.bleed = L.bleed;
            S.front = front;
            S.seed = seed + ts * 3u + nu * 101u;
            S.bristles = 6.0f + 3.0f * H3(ts, nu, seed + 14u);
            const float swayAmp = (0.15f + 0.25f * H3(ts, nu, seed + 15u)) * 0.45f;
            const float flickAmt = L.flick * (0.6f + 0.8f * H3(ts, nu, seed + 16u)) * 1.5f;
            integrate(S, root, vx, vy, flen + sink, ts, swayAmp, flickAmt, 1.0f);
            const bool isAccent = L.accentOn && H3(ts, nu, seed + 17u) < saturate(P.accentAmt);
            S.col = isAccent ? 2 : 0;

            // wash behind the tongue: the same path, wide, wet, pale
            if (L.washDens > 0.0f && !front) {
                Stroke Wsh = S;
                Wsh.W = W * 2.1f * clampf(P.washSpread, 0.1f, 4.0f);
                Wsh.taperExp = 0.55f;
                Wsh.press = 0.8f;
                Wsh.dens = L.washDens * (0.75f + 0.5f * H3(ts, nu, seed + 18u));
                Wsh.dry = 0.0f; Wsh.wet = 1.0f; Wsh.rag = 0.9f;
                Wsh.bleed = std::max(0.25f, L.bleed);
                Wsh.col = 1;
                Wsh.seed = S.seed + 77u;
                Wsh.len = S.len * 1.05f;
                for (int j = 1; j < Wsh.np; ++j) {          // a touch longer than the ink
                    Wsh.p[j].x = S.p[0].x + (S.p[j].x - S.p[0].x) * 1.06f;
                    Wsh.p[j].y = S.p[0].y + (S.p[j].y - S.p[0].y) * 1.06f;
                }
                washS.push_back(Wsh);
            }
            // companions: thinner, drier, fanned at the base, converging on the tip
            const int nComp = 1 + (int)(H3(ts, nu, seed + 19u) * 2.999f);
            std::vector<Stroke>& dstList = front ? frontS : inkS;
            if (isAccent) { accS.push_back(S); ++nAccent; }
            else dstList.push_back(S);
            for (int c = 0; c < nComp; ++c) {
                const uint32_t cu = ts * 7u + (uint32_t)c + 1u;
                Stroke C = S;
                C.col = 0;
                const float side = (c % 2 == 0) ? 1.0f : -1.0f;
                const float off0 = W * (1.0f + 1.5f * H3(cu, nu, seed + 20u)) * side;
                const float lenS = 0.45f + 0.42f * H3(cu, nu, seed + 21u);
                C.W = W * (0.30f + 0.35f * H3(cu, nu, seed + 22u));
                C.dry = saturate(L.dry + 0.25f);
                C.dens = 0.86f;
                C.press = 0.5f;
                C.seed = S.seed + cu * 13u;
                C.bristles = 4.0f + 2.0f * H3(cu, nu, seed + 23u);
                const float wph = H3(cu, nu, seed + 24u) * 6.283f;
                for (int j = 0; j <= IA_K; ++j) {
                    const float s = (float)j / (float)IA_K;
                    const float sm = s * lenS;
                    V2 p, nrm; sampleMain(S, sm, p, nrm);
                    const float off = off0 * std::pow(1.0f - sm, 0.9f) + W * 0.35f * std::sin(wph + s * 5.0f);
                    C.p[j] = { p.x + nrm.x * off, p.y + nrm.y * off };
                }
                C.np = IA_K + 1;
                C.len = S.len * lenS;
                dstList.push_back(C);
            }
            if (front) ++nFront;
            addSplatter(S, ts, front, splat * (0.4f + 0.8f * face));
        }
    }

    // ---- ink burst: splash strokes + flying drops (behind the figure)
    std::vector<Stroke> splashS;
    if (splashLive && !boundary.empty()) {
        const uint32_t bs = seed + 7777u;                           // fixed through the burst
        const int M = 22;
        const float grow = 1.0f - std::pow(1.0f - saturate(pB / 0.38f), 3.0f);
        const float fade = 1.0f - smoothstepf(0.45f, 0.92f, pB);
        for (int i = 0; i < M && fade > 0.0f; ++i) {
            const uint32_t iu = (uint32_t)i;
            const int g = boundary[std::min(boundary.size() - 1, (size_t)(H3(iu, bs, 1) * boundary.size()))];
            const int gx = g % GW, gy = g / GW;
            float nx, ny; normalAt(gx, gy, nx, ny);
            const V2 R = { cellX((float)gx), cellY((float)gy) };
            float rx = R.x - ccx, ry = R.y - ccy;
            const float rl = std::sqrt(rx * rx + ry * ry);
            if (rl > 1e-3f) { rx /= rl; ry /= rl; } else { rx = nx; ry = ny; }
            float vx = rx * 0.7f + nx * 0.3f, vy = ry * 0.7f + ny * 0.3f;
            const float vl = std::sqrt(vx * vx + vy * vy); vx /= vl; vy /= vl;
            const float len = fig * (0.30f + 0.45f * H3(iu, bs, 2)) * grow;
            if (len < 2.0f) continue;
            Stroke S;
            S.W = std::max(0.8f, Wbase * (1.2f + 0.8f * H3(iu, bs, 3)));
            S.taperExp = 0.8f;
            S.press = 0.9f;
            S.dens = 0.96f;
            S.dry = saturate(0.25f + 0.75f * pB);
            S.wet = 0.6f * (1.0f - pB);
            S.rag = 0.7f;
            S.bleed = L.bleed * 0.6f;
            S.fade = fade;
            S.seed = bs + iu * 31u + nu * 7u;
            S.bristles = 7.0f;
            const V2 root = { R.x - nx * S.W * 1.5f, R.y - ny * S.W * 1.5f };
            // straight, fast: no flick, a little wobble, falls slightly
            float a = std::atan2(vy, vx);
            V2 p = root; S.p[0] = p;
            const float step = len / (float)IA_K;
            for (int j = 1; j <= IA_K; ++j) {
                a += (H3(iu, (uint32_t)j, bs + 4u) - 0.5f) * 0.05f;
                p.x += std::cos(a) * step; p.y += std::sin(a) * step + step * 0.12f * (float)j / (float)IA_K;
                S.p[j] = p;
            }
            S.np = IA_K + 1; S.len = len;
            splashS.push_back(S);
            ++nSplash;
        }
        // drops fly out ballistically and shrink
        const float tSec = pB * (float)bDur;
        for (int i = 0; i < 46; ++i) {
            const uint32_t iu = (uint32_t)i;
            const float th = H3(iu, bs, 10) * 2.0f * kPI;
            const float sp = fig * (0.55f + 0.85f * H3(iu, bs, 11));       // px per (burst) second-ish
            const float tt = saturate(pB / 0.85f);
            const float travel = sp * (1.0f - std::pow(1.0f - tt, 2.0f)) * 0.9f;
            const float r0 = fig * (0.18f + 0.12f * H3(iu, bs, 12));
            const float vx = std::cos(th), vy = std::sin(th);
            Drop d;
            d.c = { ccx + vx * (r0 + travel), ccy + vy * (r0 + travel) + fig * 0.22f * tt * tt };
            float mx = vx, my = vy + 0.5f * tt;
            const float ml = std::sqrt(mx * mx + my * my); mx /= ml; my /= ml;
            d.d = { mx, my };
            d.r = fig * (0.004f + 0.012f * H3(iu, bs, 13)) * (1.0f - 0.6f * tt);
            d.elong = 1.0f + 3.0f * (1.0f - tt);
            d.dens = 0.92f * (1.0f - smoothstepf(0.6f, 1.0f, pB));
            d.seed = bs + iu * 17u;
            if (d.dens > 0.01f) drops.push_back(d);
            (void)tSec;
        }
    }

    // ---- impact splat (the first burst drawing): a spiked ink blot
    std::vector<float> splatR;
    float splatMax = 0.0f;
    if (impact) {
        const uint32_t bs = seed + 7777u;
        const int NA = 2048;
        splatR.assign(NA, 0.0f);
        const float R0 = fig * 0.44f;
        const int arms = 24;
        for (int k = 0; k < NA; ++k) {
            const float th = (float)k / (float)NA * 2.0f * kPI;
            float r = R0 * (1.0f + 0.14f * (vnoise2(std::cos(th) * 3.0f + 9.0f, std::sin(th) * 3.0f + 9.0f, bs + 40u) - 0.5f) * 2.0f);
            for (int i = 0; i < arms; ++i) {
                const uint32_t iu = (uint32_t)i;
                const float a = H3(iu, bs, 41) * 2.0f * kPI;
                const float w = 0.025f + 0.07f * H3(iu, bs, 42);
                const float l = fig * (0.12f + 0.55f * H3(iu, bs, 43) * H3(iu, bs, 44));
                const float df = wrapPi(th - a);
                r = std::max(r, R0 + l * std::exp(-(df * df) / (w * w)) - fig * 0.02f);
            }
            splatR[k] = r;
            splatMax = std::max(splatMax, r);
        }
        // droplets at the arm ends + a ring of spray
        for (int i = 0; i < arms; ++i) {
            const uint32_t iu = (uint32_t)i;
            const float a = H3(iu, bs, 41) * 2.0f * kPI;
            const float l = fig * (0.12f + 0.55f * H3(iu, bs, 43) * H3(iu, bs, 44));
            Drop d;
            const float gap = fig * (0.03f + 0.08f * H3(iu, bs, 45));
            d.c = { ccx + std::cos(a) * (R0 + l + gap), ccy + std::sin(a) * (R0 + l + gap) };
            d.d = { std::cos(a), std::sin(a) };
            d.r = fig * (0.008f + 0.014f * H3(iu, bs, 46));
            d.elong = 1.4f + 1.5f * H3(iu, bs, 47);
            d.dens = 0.95f; d.seed = bs + iu * 5u;
            drops.push_back(d);
        }
        for (int i = 0; i < 60; ++i) {
            const uint32_t iu = (uint32_t)i + 500u;
            const float a = H3(iu, bs, 48) * 2.0f * kPI;
            const float rr = R0 * (1.05f + 0.9f * H3(iu, bs, 49));
            Drop d;
            d.c = { ccx + std::cos(a) * rr, ccy + std::sin(a) * rr };
            d.d = { std::cos(a), std::sin(a) };
            d.r = fig * (0.002f + 0.006f * H3(iu, bs, 50));
            d.elong = 1.0f; d.dens = 0.9f; d.seed = bs + iu * 3u;
            drops.push_back(d);
        }
    }

    // ---- buffers over what is actually painted
    const float shellW = clampf(P.auraSize, 0.0f, 50.0f) / 100.0f * fig * clampf(P.washSpread, 0.0f, 4.0f) * std::min(1.0f, scale);
    BBox bbB, bbF;
    for (const Stroke& S : washS) for (int i = 0; i < S.np; ++i) bbB.add(S.p[i].x, S.p[i].y, strokeReach(S));
    for (const Stroke& S : inkS)  for (int i = 0; i < S.np; ++i) bbB.add(S.p[i].x, S.p[i].y, strokeReach(S));
    for (const Stroke& S : accS)  for (int i = 0; i < S.np; ++i) bbB.add(S.p[i].x, S.p[i].y, strokeReach(S));
    for (const Stroke& S : splashS) for (int i = 0; i < S.np; ++i) bbB.add(S.p[i].x, S.p[i].y, strokeReach(S));
    for (const Stroke& S : frontS) for (int i = 0; i < S.np; ++i) bbF.add(S.p[i].x, S.p[i].y, strokeReach(S));
    for (const Drop& d : drops) (d.front ? bbF : bbB).add(d.c.x, d.c.y, dropReach(d));
    if (shellW > 0.5f && L.washDens > 0.0f) {
        bbB.add(cellX((float)bx0), cellY((float)by0), shellW * 1.6f + cs);
        bbB.add(cellX((float)bx1), cellY((float)by1), shellW * 1.6f + cs);
    }
    if (impact) bbB.add(ccx, ccy, splatMax + 2.0f);
    InkBuf back, front;
    if (!bbB.empty()) back.init((int)std::floor(bbB.x0), (int)std::floor(bbB.y0), (int)std::ceil(bbB.x1), (int)std::ceil(bbB.y1), dst.w, dst.h);
    if (!bbF.empty()) front.init((int)std::floor(bbF.x0), (int)std::floor(bbF.y0), (int)std::ceil(bbF.x1), (int)std::ceil(bbF.y1), dst.w, dst.h);

    // back-layer pixels under a fully opaque figure pixel are never seen
    if (back.w > 0 && P.show != IA_SHOW_AURA && !impact) {
        back.occ.assign((size_t)back.w * back.h, 0);
        for (int y = std::max(back.y0, oy); y < std::min(back.y0 + back.h, oy + src.h); ++y)
            for (int x = std::max(back.x0, ox); x < std::min(back.x0 + back.w, ox + src.w); ++x)
                if (src.alpha(x - ox, y - oy) >= 0.9999f) back.occ[(size_t)(y - back.y0) * back.w + (x - back.x0)] = 1;
    }
    const float grain = saturate(P.grain);
    auto colOf3 = [&](int c) -> const float* { return c == 1 ? L.wash : (c == 2 ? L.accent : L.ink); };

    // impact splat
    if (impact && back.w > 0) {
        const int NA = (int)splatR.size();
        for (int y = back.y0; y < back.y0 + back.h; ++y)
            for (int x = back.x0; x < back.x0 + back.w; ++x) {
                const float rx = (float)x + 0.5f - ccx, ry = (float)y + 0.5f - ccy;
                const float r = std::sqrt(rx * rx + ry * ry);
                if (r > splatMax + 1.0f) continue;
                float th = std::atan2(ry, rx); if (th < 0) th += 2.0f * kPI;
                const int k = std::min(NA - 1, (int)(th / (2.0f * kPI) * (float)NA));
                float a = saturate(splatR[k] - r + 0.5f) * 0.97f;
                if (a <= 0.0f) continue;
                float Lx, Ly; toL((float)x + 0.5f, (float)y + 0.5f, Lx, Ly);
                a *= 1.0f - grain * 0.35f * smoothstepf(0.55f, 0.85f, paperTex(Lx, Ly, pseed));
                back.over(x, y, L.ink, a);
            }
    }

    // wash shell: ragged pale ink hugging the figure, with a tide line
    if (shellW > 0.5f && L.washDens > 0.0f && back.w > 0 && !impact) {
        const int x0 = std::max(back.x0, (int)std::floor(cellX((float)bx0) - shellW * 1.6f - cs));
        const int x1 = std::min(back.x0 + back.w - 1, (int)std::ceil(cellX((float)bx1) + shellW * 1.6f + cs));
        const int y0 = std::max(back.y0, (int)std::floor(cellY((float)by0) - shellW * 1.6f - cs));
        const int y1 = std::min(back.y0 + back.h - 1, (int)std::ceil(cellY((float)by1) + shellW * 1.6f + cs));
        const float figL = fig / ds;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float gxf = ((float)x + 0.5f - (float)ox) / cs + (float)pad - 0.5f;
                const float gyf = ((float)y + 0.5f - (float)oy) / cs + (float)pad - 0.5f;
                const int ix = (int)std::floor(gxf), iy = (int)std::floor(gyf);
                if (ix < 0 || iy < 0 || ix + 1 >= GW || iy + 1 >= GH) continue;
                const float fx = gxf - (float)ix, fy = gyf - (float)iy;
                const float dd = (D.at(ix, iy) * (1 - fx) + D.at(ix + 1, iy) * fx) * (1 - fy) +
                                 (D.at(ix, iy + 1) * (1 - fx) + D.at(ix + 1, iy + 1) * fx) * fy;
                const float dPx = dd * cs;
                if (dPx > shellW * 1.6f || back.hidden(x, y)) continue;
                float Lx, Ly; toL((float)x + 0.5f, (float)y + 0.5f, Lx, Ly);
                const float wob = (fbm2(Lx / (figL * 0.045f), Ly / (figL * 0.045f) + (float)n * 0.6f, seed + 31u) - 0.5f) * shellW * 1.1f;
                const float v = dPx + wob;
                const float body = 1.0f - smoothstepf(shellW * 0.70f, shellW * 1.0f, v);
                if (body <= 0.0f) continue;
                const float tide = std::exp(-std::pow((v - shellW * 0.88f) / (shellW * 0.07f + 0.6f), 2.0f));
                const float fib = fibreTex(Lx, Ly, pseed);
                float a = L.washDens * (0.85f * body + 0.45f * tide * body) * (0.8f + 0.35f * fib);
                a *= 1.0f - grain * 0.3f * smoothstepf(0.55f, 0.85f, paperTex(Lx, Ly, pseed));
                back.over(x, y, L.wash, a);
            }
    }

    Scratch sc;
    for (const Stroke& S : washS) drawStroke(S, back, L.wash, grain, pseed, toL, sc);
    for (const Stroke& S : inkS) drawStroke(S, back, colOf3(S.col), grain, pseed, toL, sc);
    for (const Stroke& S : splashS) drawStroke(S, back, L.ink, grain, pseed, toL, sc);
    for (const Stroke& S : accS) drawStroke(S, back, L.accent, grain, pseed, toL, sc);
    int nDrops = 0;
    for (const Drop& d : drops) if (!d.front) { drawDrop(d, back, colOf3(d.col), grain, pseed, toL); ++nDrops; }
    for (const Stroke& S : frontS) drawStroke(S, front, colOf3(S.col), grain, pseed, toL, sc);
    for (const Drop& d : drops) if (d.front) { drawDrop(d, front, colOf3(d.col), grain, pseed, toL); ++nDrops; }

    if (stats) {
        stats->tongues = nTongue; stats->frontStrokes = (int)frontS.size(); stats->accentStrokes = nAccent;
        stats->strokes = (int)(inkS.size() + accS.size() + frontS.size() + washS.size() + splashS.size());
        stats->drops = nDrops; stats->splashStrokes = nSplash;
    }

    // ---- character outline: signed distance at output resolution
    const float OW = clampf(P.outline, 0.0f, 5.0f) / 100.0f * fig;   // full line width, output px
    const bool doOutline = OW > 0.3f;
    const int opad = doOutline ? (int)std::ceil(OW * 1.5f) + 3 : 0;
    const int OWd = src.w + 2 * opad, OHd = src.h + 2 * opad;
    Plane dOut, dIn;
    if (doOutline) {
        auto maskAt = [&](int px, int py) -> bool {
            int lx = px - opad, ly = py - opad;
            if (lx < 0) { if (!openL) return false; lx = 0; }
            if (ly < 0) { if (!openT) return false; ly = 0; }
            if (lx >= src.w) { if (!openR) return false; lx = src.w - 1; }
            if (ly >= src.h) { if (!openB) return false; ly = src.h - 1; }
            return src.alpha(lx, ly) >= 0.5f;
        };
        dOut.init(OWd, OHd); dIn.init(OWd, OHd);
        for (int y = 0; y < OHd; ++y)
            for (int x = 0; x < OWd; ++x) {
                const bool m = maskAt(x, y);
                dOut.at(x, y) = m ? 0.0f : 1e20f;
                dIn.at(x, y) = m ? 1e20f : 0.0f;
            }
        edt2dSquared(dOut); edt2dSquared(dIn);
    }
    const float figLo = fig / ds;
    auto outlineAt = [&](int x, int y) -> float {
        if (!doOutline) return 0.0f;
        const int px = x - ox + opad, py = y - oy + opad;
        if (px < 0 || py < 0 || px >= OWd || py >= OHd) return 0.0f;
        const float o2 = dOut.at(px, py), i2 = dIn.at(px, py);
        const bool inside = o2 == 0.0f;
        float sd = inside ? -(std::sqrt(i2) - 0.5f) : (std::sqrt(o2) - 0.5f);
        const int lx = x - ox, ly = y - oy;
        if (std::fabs(sd) < 1.0f && lx >= 0 && ly >= 0 && lx < src.w && ly < src.h) {
            const float al = src.alpha(lx, ly);
            if (al > 0.0f && al < 1.0f) sd = 0.5f - al;
        }
        if (std::fabs(sd) > OW * 1.6f + 2.0f) return 0.0f;
        float Lx, Ly; toL((float)x + 0.5f, (float)y + 0.5f, Lx, Ly);
        const float sc1 = figLo * 0.05f;
        const float wv = 0.7f * vnoise2(Lx / sc1, Ly / sc1, seed + 400u) + 0.3f * vnoise2(Lx / sc1 + 31.0f, Ly / sc1 + (float)n * 1.7f, seed + 401u);
        float wf = 0.30f + 1.15f * wv;
        const float kz = vnoise2(Lx / (figLo * 0.022f), Ly / (figLo * 0.022f) + (float)n * 2.3f, seed + 410u);
        if (kz < 0.20f * (0.3f + L.dry)) wf *= 0.25f + 0.75f * smoothstepf(0.0f, 0.20f * (0.3f + L.dry), kz);
        const float w = OW * wf;
        const float c = -0.18f * w;
        float a = saturate(w * 0.5f - std::fabs(sd - c) + 0.5f);
        if (a <= 0.0f) return 0.0f;
        a *= 0.95f;
        a *= 1.0f - 0.45f * L.dry * smoothstepf(0.58f, 0.82f, vnoise2(Lx * 0.45f, Ly * 0.12f + (float)n * 3.1f, seed + 420u));
        a *= 1.0f - grain * 0.35f * smoothstepf(0.5f, 0.85f, paperTex(Lx, Ly, pseed));
        return a;
    };

    // ---- seal
    bool sealOn = L.sealOn;
    float sealC[2] = { 0, 0 }, sealS = 0, sealRot = 0;
    if (sealOn) {
        sealS = clampf(P.sealSize, 1.0f, 40.0f) / 100.0f * (float)std::min(src.w, src.h);
        const float inset = 0.04f * (float)std::min(src.w, src.h) + sealS * 0.5f;
        const bool right = P.sealPos == IA_SEAL_BR || P.sealPos == IA_SEAL_TR;
        const bool bottom = P.sealPos == IA_SEAL_BR || P.sealPos == IA_SEAL_BL;
        sealC[0] = (float)ox + (right ? (float)src.w - inset : inset);
        sealC[1] = (float)oy + (bottom ? (float)src.h - inset : inset);
        sealRot = (H3(seed, 3, 99) - 0.5f) * 0.09f;
        if (sealS < 3.0f) sealOn = false;
    }
    if (stats) stats->sealDrawn = sealOn;
    const float sCos = std::cos(sealRot), sSin = std::sin(sealRot);
    auto sealAt = [&](int x, int y) -> float {
        if (!sealOn) return 0.0f;
        const float rx = (float)x + 0.5f - sealC[0], ry = (float)y + 0.5f - sealC[1];
        if (std::fabs(rx) > sealS * 0.8f || std::fabs(ry) > sealS * 0.8f) return 0.0f;
        const float u = (rx * sCos + ry * sSin) / sealS, v = (-rx * sSin + ry * sCos) / sealS;
        return sealInk(u, v, seed + 5150u, sealS);
    };

    // ---- monochrome character: posterised ink-wash tones on paper
    auto monoChar = [&](float cp[4], float Lx, float Ly) {
        const float luma = 0.299f * cp[0] + 0.587f * cp[1] + 0.114f * cp[2];
        float tn = (1.0f - luma) + 0.10f * (fbm2(Lx / 14.0f, Ly / 14.0f, seed + 300u) - 0.5f);
        static const float thr[3] = { 0.24f, 0.47f, 0.70f };
        static const float lev[4] = { 0.0f, 0.22f, 0.48f, 0.86f };
        int band = 0;
        for (int k = 0; k < 3; ++k) if (tn >= thr[k]) band = k + 1;
        float ink = lev[band];
        // tide line on the dark side of a wash boundary
        if (band > 0 && tn - thr[band - 1] < 0.03f) ink = std::min(1.0f, ink + 0.09f);
        const float pt = paperTex(Lx, Ly, pseed);
        ink *= 1.0f - grain * 0.35f * smoothstepf(0.5f, 0.85f, pt);
        ink = std::min(1.0f, ink * (0.92f + 0.16f * vnoise2(Lx / 3.0f, Ly / 3.0f, seed + 301u)));
        for (int c = 0; c < 3; ++c) {
            const float paper = L.paper[c] * (1.0f - grain * 0.06f * pt);
            cp[c] = paper * (1.0f - ink) + L.ink[c] * ink;
        }
    };

    // ---- composite, per output pixel (every pixel written)
    const bool showChar = P.show != IA_SHOW_AURA;
    // the only area anything is painted: buffers, the layer (+ outline pad), the seal
    int ux0 = ox - opad - 1, uy0 = oy - opad - 1, ux1 = ox + src.w + opad, uy1 = oy + src.h + opad;
    auto grow = [&](int a0, int b0, int a1, int b1) { ux0 = std::min(ux0, a0); uy0 = std::min(uy0, b0); ux1 = std::max(ux1, a1); uy1 = std::max(uy1, b1); };
    if (back.w > 0) grow(back.x0, back.y0, back.x0 + back.w, back.y0 + back.h);
    if (front.w > 0) grow(front.x0, front.y0, front.x0 + front.w, front.y0 + front.h);
    if (sealOn) grow((int)(sealC[0] - sealS), (int)(sealC[1] - sealS), (int)(sealC[0] + sealS) + 1, (int)(sealC[1] + sealS) + 1);
    if (PF_Err err = ztfx::renderRows(host, dst.h, [&](int y) {
        const int ly = y - oy;
        const bool rowLive = y >= uy0 && y <= uy1;
        for (int x = 0; x < dst.w; ++x) {
            const int lx = x - ox;
            if (!rowLive || x < ux0 || x > ux1) {
                if (showChar) iaCopyPx(src, lx, ly, dst, x, y); else dst.clear(x, y);
                continue;
            }
            const bool inL = lx >= 0 && ly >= 0 && lx < src.w && ly < src.h;
            // past an edge where the figure is cut, the frame has ended: nothing drawn
            const bool cut = (lx < 0 && openL) || (lx >= src.w && openR) || (ly < 0 && openT) || (ly >= src.h && openB);
            float B[4], F[4];
            back.get(x, y, B); front.get(x, y, F);
            if (cut) { B[0] = B[1] = B[2] = B[3] = 0; F[0] = F[1] = F[2] = F[3] = 0; }
            const float aO = cut ? 0.0f : outlineAt(x, y);
            const float aS = sealAt(x, y);
            if (showChar && !P.mono && !impact && B[3] <= 0.0f && F[3] <= 0.0f && aO <= 0.0f && aS <= 0.0f) {
                iaCopyPx(src, lx, ly, dst, x, y);      // untouched
                continue;
            }
            float cp[4] = { 0, 0, 0, 0 };
            if (inL) src.get(lx, ly, cp);
            if (cp[3] > 0.0f && (P.mono || impact)) {
                float Lx, Ly; toL((float)x + 0.5f, (float)y + 0.5f, Lx, Ly);
                if (impact) {                           // knocked out to bare paper
                    const float pt = paperTex(Lx, Ly, pseed);
                    for (int c = 0; c < 3; ++c) cp[c] = L.paper[c] * (1.0f - grain * 0.06f * pt);
                } else monoChar(cp, Lx, Ly);
            }
            float o[4];                                 // premultiplied
            if (showChar || impact) {
                const float ca = cp[3];
                for (int c = 0; c < 3; ++c) o[c] = cp[c] * ca + B[c] * (1.0f - ca);
                o[3] = ca + B[3] * (1.0f - ca);
            } else {
                const float k = 1.0f - cp[3];           // knocked out where the figure goes
                for (int c = 0; c < 4; ++c) o[c] = B[c] * k;
            }
            if (aO > 0.0f) { for (int c = 0; c < 3; ++c) o[c] = L.ink[c] * aO + o[c] * (1.0f - aO); o[3] = aO + o[3] * (1.0f - aO); }
            if (F[3] > 0.0f) { for (int c = 0; c < 3; ++c) o[c] = F[c] + o[c] * (1.0f - F[3]); o[3] = F[3] + o[3] * (1.0f - F[3]); }
            if (aS > 0.0f) { for (int c = 0; c < 3; ++c) o[c] = L.seal[c] * aS + o[c] * (1.0f - aS); o[3] = aS + o[3] * (1.0f - aS); }
            float s4[4] = { 0, 0, 0, 0 };
            if (o[3] > 1e-6f) { for (int c = 0; c < 3; ++c) s4[c] = o[c] / o[3]; s4[3] = o[3]; }
            dst.put(x, y, s4);
        }
    })) return err;
    return PF_Err_NONE;
}

} // namespace ztia
