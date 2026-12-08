/*
 * ZTFX_Kagenashi.h - shading removal for cel-painted artwork (the whole picture
 * maths of ZT Kagenashi; the plugin .cpp only reads controls).
 *
 * Kagenashi ("no shadow") paints every area of a character in ONE flat colour:
 * the normal colour of the colour design, with no shade tone and no highlight.
 * Zenkage ("all shadow") paints every area in its shade colour instead.
 *
 * Given artwork that is ALREADY shaded, the job is to find, for every paint
 * area, which tones are the same material (base + shade + highlight) and put
 * the base colour everywhere. One frame is solved on its own, with no state:
 *
 *   1 ink      thin dark valleys of the luma (closing minus image), gated by
 *              RELATIVE depth so a thin sliver of shade is not taken for ink
 *   2 palette  the frame's flat tones: peaks of a global colour histogram.
 *              Cel paint piles up on a few exact colours; gradients, texture
 *              and soft edges do not. Global, so it holds still frame to frame
 *   3 patches  connected pixels of one palette tone
 *   4 graph    two patches are neighbours when they touch without a dark valley
 *              between them, along a real length of edge (a one-pixel leak
 *              through an unclosed line is not a contact)
 *   5 links    decided per TONE over the whole frame: a tone is a shade of the
 *              brighter tone it shares most of its edge with, when the pair
 *              reads as one material (Oklab: limited lightness step, limited
 *              chroma step that grows with it). A brighter tone that covers
 *              little is a highlight and goes the other way. Every threshold
 *              is a soft one, so colours slide instead of flipping
 *   6 local    a patch takes its tone's paint colour where it touches paint of
 *              the same material; a proven shade tone that sits alone inside
 *              ink takes it as well
 *   7 paint    patch pixels take the flat; ink, soft edges and small details
 *              take what happened to the nearest patch pixel, weighted by how
 *              much of them is paint, so lines and eye parts survive
 *
 * Everything is a deterministic function of the frame. No random numbers.
 */

#pragma once

#include "ZTFX_Common.h"


namespace ztkage {

using namespace ztfx;

enum { KG_KAGENASHI = 1, KG_COLOUR_LINES, KG_NO_LINES, KG_ZENKAGE, KG_ZENKAGE_RIM };
enum { KG_APPLY_FRAME = 1, KG_APPLY_ALPHA };
enum { KG_SHOW_RESULT = 1, KG_SHOW_LINES, KG_SHOW_SHAPES };

struct KageParams {
    int   style = KG_KAGENASHI;
    float amount = 1.0f;          // 0..1, 0 is the untouched input
    float strength = 1.0f;        // 0..2, 1 is the default tolerance
    float keepHi = 0.5f;          // 0..1, how strictly brighter tones are protected
    float lineRGB[3] = { 226.0f, 62.0f, 40.0f };
    float lineWeight = 0.0f;      // -1 thin .. 0 keep .. +1 thicken
    float flatSat = 0.0f;         // -1..1
    float flatBright = 0.0f;      // -1..1

    float lineDepth = 0.30f;      // how much darker than its surroundings ink is (0..1)
    int   lineRadius = 3;         // buffer pixels, half the widest line
    int   minArea = 24;           // buffer pixels: smaller shapes are details
    float maxAreaFrac = 0.10f;    // a gradient covering more of the frame than this is background
    float soft = 1.0f;            // 0..1, how far smooth gradients are flattened
    int   palette = 0;            // 0 = no limit
    bool  enclosed = true;        // paint proven shade tones that sit alone inside ink
    float background = 0.0f;      // 0..1, how far unlined (painted background) areas are flattened too

    float shadowRGB[3] = { 138.0f, 146.0f, 196.0f };
    float shadowDepth = 1.0f;     // 0..1
    float rimRGB[3] = { 255.0f, 244.0f, 220.0f };
    float rimWidth = 6.0f;        // buffer pixels
    float rimAngle = 0.785398f;   // radians, AE convention (0 = light from above)
    float rimBright = 0.6f;       // 0..1
    int   applyTo = KG_APPLY_FRAME;
    int   show = KG_SHOW_RESULT;
    float scale = 1.0f;           // buffer pixels per full-resolution pixel
};

// ------------------------------------------------------------------ colour
struct KgLab { float L, a, b; };

inline float kgLin(float c255) {
    const float c = c255 * (1.0f / 255.0f);
    return c <= 0.04045f ? c * (1.0f / 12.92f) : std::pow((c + 0.055f) * (1.0f / 1.055f), 2.4f);
}
inline KgLab kgOklab(float r, float g, float b) {
    const float R = kgLin(r), G = kgLin(g), B = kgLin(b);
    const float l = std::cbrt(0.4122214708f * R + 0.5363325363f * G + 0.0514459929f * B);
    const float m = std::cbrt(0.2119034982f * R + 0.6806995451f * G + 0.1073969566f * B);
    const float s = std::cbrt(0.0883024619f * R + 0.2817188376f * G + 0.6299787005f * B);
    KgLab o;
    o.L = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
    o.a = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
    o.b = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
    return o;
}
inline float kgLabDist(const KgLab& p, const KgLab& q) {
    const float dL = p.L - q.L, da = p.a - q.a, db = p.b - q.b;
    return std::sqrt(dL * dL + da * da + db * db);
}

inline int kgR(uint32_t c) { return (int)(c & 255u); }
inline int kgG(uint32_t c) { return (int)((c >> 8) & 255u); }
inline int kgB(uint32_t c) { return (int)((c >> 16) & 255u); }
inline uint32_t kgPack(int r, int g, int b) {
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16);
}
inline uint32_t kgMix(uint32_t p, uint32_t q, float f) {
    return kgPack((int)(lerpf((float)kgR(p), (float)kgR(q), f) + 0.5f),
                  (int)(lerpf((float)kgG(p), (float)kgG(q), f) + 0.5f),
                  (int)(lerpf((float)kgB(p), (float)kgB(q), f) + 0.5f));
}
inline int kgMaxDiff(uint32_t p, uint32_t q) {
    const int dr = std::abs(kgR(p) - kgR(q));
    const int dg = std::abs(kgG(p) - kgG(q));
    const int db = std::abs(kgB(p) - kgB(q));
    return std::max(dr, std::max(dg, db));
}
inline int kgLuma(uint32_t c) { return (77 * kgR(c) + 150 * kgG(c) + 29 * kgB(c)) >> 8; }

// Move c to `moved` but never past `target` (per channel).
inline int kgToward(int c, float moved, int target) {
    const int lo = std::min(c, target), hi = std::max(c, target);
    const int v = (int)std::floor(moved + 0.5f);
    return v < lo ? lo : (v > hi ? hi : v);
}

// ------------------------------------------------------- min / max filters
// Byte-wise max / min of two rows, eight bytes at a time in plain integer
// arithmetic (the same code and the same result on every compiler, including
// the WebAssembly build, which has no auto-vectoriser to lean on).
inline uint64_t kgGeMask(uint64_t x, uint64_t y) {       // 0xFF in every byte where x >= y
    const uint64_t H = 0x8080808080808080ull;
    const uint64_t t = (x | H) - (y & ~H);
    const uint64_t ge = ((x & ~y) | (~(x ^ y) & t)) & H;
    return (ge >> 7) * 0xFFull;
}
inline void kgRowMax(uint8_t* d, const uint8_t* s, int n) {
    int x = 0;
    for (; x + 8 <= n; x += 8) {
        uint64_t a, b;
        std::memcpy(&a, d + x, 8); std::memcpy(&b, s + x, 8);
        const uint64_t m = kgGeMask(a, b);
        a = (a & m) | (b & ~m);
        std::memcpy(d + x, &a, 8);
    }
    for (; x < n; ++x) d[x] = d[x] > s[x] ? d[x] : s[x];
}
inline void kgRowMin(uint8_t* d, const uint8_t* s, int n) {
    int x = 0;
    for (; x + 8 <= n; x += 8) {
        uint64_t a, b;
        std::memcpy(&a, d + x, 8); std::memcpy(&b, s + x, 8);
        const uint64_t m = kgGeMask(a, b);
        a = (b & m) | (a & ~m);
        std::memcpy(d + x, &a, 8);
    }
    for (; x < n; ++x) d[x] = d[x] < s[x] ? d[x] : s[x];
}
inline void kgMinMaxH(const uint8_t* s, uint8_t* d, int w, int h, int r, bool isMax) {
    std::vector<uint8_t> pad((size_t)w + 2 * (size_t)r);
    for (int y = 0; y < h; ++y) {
        const uint8_t* sp = s + (size_t)y * w;
        uint8_t* dp = d + (size_t)y * w;
        for (int k = 0; k < r; ++k) { pad[k] = sp[0]; pad[(size_t)r + w + k] = sp[w - 1]; }
        std::memcpy(pad.data() + r, sp, (size_t)w);
        const uint8_t* p0 = pad.data();
        std::memcpy(dp, p0, (size_t)w);
        for (int k = 1; k <= 2 * r; ++k) {
            if (isMax) kgRowMax(dp, p0 + k, w); else kgRowMin(dp, p0 + k, w);
        }
    }
}
inline void kgMinMaxV(const uint8_t* s, uint8_t* d, int w, int h, int r, bool isMax) {
    for (int y = 0; y < h; ++y) {
        uint8_t* dp = d + (size_t)y * w;
        std::memcpy(dp, s + (size_t)y * w, (size_t)w);
        for (int k = -r; k <= r; ++k) {
            if (!k) continue;
            const int yy = std::min(std::max(y + k, 0), h - 1);
            if (yy == y) continue;
            if (isMax) kgRowMax(dp, s + (size_t)yy * w, w); else kgRowMin(dp, s + (size_t)yy * w, w);
        }
    }
}

// ------------------------------------------------------------ union-find
inline int kgFind(std::vector<int>& par, int x) {
    while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; }
    return x;
}
inline void kgUnite(std::vector<int>& par, int a, int b) {
    a = kgFind(par, a); b = kgFind(par, b);
    if (a == b) return;
    if (a < b) par[b] = a; else par[a] = b;     // lower index wins: order independent
}

// How long two patches touch, and how much of that is a smooth (gradient)
// continuation. Open addressing, keys are never zero.
struct KgPairs {
    std::vector<uint64_t> key;
    std::vector<int> cnt, smooth;
    size_t mask = 0;
    void init(size_t patches) {
        size_t cap = 1024;
        while (cap < patches * 8 + 1024) cap <<= 1;
        key.assign(cap, 0); cnt.assign(cap, 0); smooth.assign(cap, 0); mask = cap - 1;
    }
    void add(int a, int b, bool isSmooth) {
        if (a > b) std::swap(a, b);
        const uint64_t k = ((uint64_t)(uint32_t)(a + 1) << 32) | (uint64_t)(uint32_t)(b + 1);
        size_t h = (size_t)((k * 0x9E3779B97F4A7C15ull) >> 20) & mask;
        for (;;) {
            if (key[h] == k) break;
            if (key[h] == 0) { key[h] = k; break; }
            h = (h + 1) & mask;
        }
        ++cnt[h];
        if (isSmooth) ++smooth[h];
    }
};

struct KgTone {                 // one flat colour of the frame
    float r = 0, g = 0, b = 0;
    KgLab lab;
    float chroma = 0;
    float iso = 1.0f;           // 1 = an exact flat colour, 0 = a slice of a continuum (paint, gradient)
    float fig = 0.0f;           // 1 = its shapes are bounded by ink (figure paint), 0 = unlined (background)
    double n = 0, sr = 0, sg = 0, sb = 0;
};
struct KgPatch {                // connected pixels of one tone, big enough to be a shape
    int area = 0;
    int tone = 0;
    float painted = 0.0f;       // 0 = keeps its own tone, 1 = takes its tone's paint colour
    int shape = -1;             // the linked patches it belongs to (lowest patch index)
    float f = 1.0f;             // how far it is flattened
    float grad = 0.0f;          // 0 = a flat cel tone, 1 = a band of a smooth gradient
    float gf = 1.0f;            // how far the gradient part is flattened (Soft Shading, size)
    float own = 1.0f;           // how exactly its pixels take the tone colour (its tone's iso)
    float figure = 0.0f;        // 1 = figure paint (inked), 0 = unlined background
    bool linked = false;        // touches paint of its own material
};
struct KgEdge { int a, b, cnt, smooth; };

/*
 * Is `lo` a shade tone of `hi` (the brighter one)?  Cel shade keeps the hue
 * family and steps down in lightness; the chroma step allowed grows with the
 * lightness step and with how saturated the paint is. A shade is not much
 * greyer than its base, and not wildly more saturated.
 */
inline bool kgShadeOf(const KgTone& hi, const KgTone& lo, float S, float loosen) {
    const float dL = hi.lab.L - lo.lab.L;
    if (dL > 0.30f * S * (loosen > 1.0f ? 1.6f : 1.0f)) return false;
    if (hi.chroma > 0.03f && lo.chroma < 0.45f * hi.chroma) return false;
    if (lo.chroma > 2.5f * hi.chroma + 0.04f) return false;
    if (hi.chroma > 0.03f && lo.chroma > 0.03f &&
        hi.lab.a * lo.lab.a + hi.lab.b * lo.lab.b < 0.766f * hi.chroma * lo.chroma) return false;   // 40 degrees of hue
    const float da = hi.lab.a - lo.lab.a, db = hi.lab.b - lo.lab.b;
    const float d = std::sqrt(da * da + db * db);
    return d <= loosen * S * (0.020f + 0.25f * std::fabs(dL) + 0.10f * std::max(hi.chroma, lo.chroma));
}
/*
 * Is the bright tone `hi` a highlight on `lo`?  A tinted shine keeps part of the
 * paint's chroma. A neutral white on coloured paint is a design detail (eye
 * white, glint, tooth, spark) and stays unless Keep Highlights is low.
 */
inline bool kgHighlightOf(const KgTone& hi, const KgTone& lo, float S, float keepHi) {
    const float dL = hi.lab.L - lo.lab.L;
    if (dL > 0.30f * S) return false;
    const float mul = saturate(2.0f * (1.0f - keepHi));
    if (mul <= 0.0f) return false;
    if (keepHi < 0.25f && hi.chroma < 0.035f) return true;       // white speculars go too
    if (lo.chroma > 0.03f) {
        const float keepRatio = 0.35f * smoothstepf(0.1f, 0.5f, keepHi) + 1.3f * std::max(0.0f, keepHi - 0.5f);
        if (hi.chroma < keepRatio * lo.chroma) return false;
    }
    const float da = hi.lab.a - lo.lab.a, db = hi.lab.b - lo.lab.b;
    const float d = std::sqrt(da * da + db * db);
    return d <= mul * S * (0.020f + 0.25f * dL + 0.10f * std::max(hi.chroma, lo.chroma));
}

inline void kgSatBright(float& r, float& g, float& b, float sat, float bright) {
    if (sat != 0.0f) {
        const float y = 0.299f * r + 0.587f * g + 0.114f * b;
        const float k = 1.0f + sat;
        r = y + (r - y) * k; g = y + (g - y) * k; b = y + (b - y) * k;
    }
    if (bright > 0.0f) {
        r = lerpf(r, 255.0f, bright * 0.6f); g = lerpf(g, 255.0f, bright * 0.6f); b = lerpf(b, 255.0f, bright * 0.6f);
    } else if (bright < 0.0f) {
        const float k = 1.0f + bright * 0.7f;
        r *= k; g *= k; b *= k;
    }
    r = clampf(r, 0.0f, 255.0f); g = clampf(g, 0.0f, 255.0f); b = clampf(b, 0.0f, 255.0f);
}

// Optional report for the preview harness.
struct KageStats {
    int tones = 0, patches = 0, bigPatches = 0, links = 0, remapped = 0, inkPixels = 0;
};

// Optional per-pixel maps of the solve, for effects built on top of it (ZT Genga).
// Asking for them changes nothing in the picture kageRender writes.
struct KageMaps {
    int w = 0, h = 0;
    std::vector<uint32_t> flat;     // the solved picture before zenkage / diagnostics (r | g<<8 | b<<16)
    std::vector<uint8_t> ink;       // 0..255 line strength
    std::vector<uint8_t> blob;      // 255 = compact dark drawing (pupil, dot), not a line
    std::vector<uint8_t> figure;    // 255 = paint bounded by ink (figure), 0 = unlined background / none
    std::vector<uint8_t> cel;       // 0..255: 255 = a flat tone with hard borders, 0 = a band of a smooth gradient
    std::vector<uint8_t> exact;     // 0..255: how exactly the tone is one colour (0 = a slice of texture / painted art)
    std::vector<int> shape;         // linked paint region of the pixel (or of its nearest patch), -1 = none
    int shapes = 0;                 // shape ids are < shapes
};

inline void kageRender(const Img& src, Img& dst, const KageParams& P, KageStats* stats = nullptr, KageMaps* maps = nullptr) {
    const int w = std::min(src.w, dst.w), h = std::min(src.h, dst.h);
    if (w <= 0 || h <= 0) return;
    const size_t N = (size_t)w * (size_t)h;

    const float amount = saturate(P.amount);
    if (amount <= 0.0f) {
        for (int y = 0; y < h; ++y) std::memcpy(dst.row(y), src.row(y), sizeof(PF_Pixel) * (size_t)w);
        return;
    }

    const float S = clampf(P.strength, 0.0f, 2.0f);
    const float keepHi = saturate(P.keepHi);
    const int   rad = std::min(std::max(P.lineRadius, 1), 12);
    const int   minArea = std::max(P.minArea, 2);
    const bool  zenkage = P.style == KG_ZENKAGE || P.style == KG_ZENKAGE_RIM;
    const bool  colourLines = P.style == KG_COLOUR_LINES;
    const bool  noLines = P.style == KG_NO_LINES;
    const int   eps = 12;                       // levels: the width of one flat tone

    // ---------------------------------------------------------- 0 unpack
    std::vector<uint32_t> col(N);
    std::vector<uint8_t> al(N), L(N);
    bool anyClear = false;
    for (int y = 0; y < h; ++y) {
        const PF_Pixel* sp = src.row(y);
        const size_t o = (size_t)y * w;
        for (int x = 0; x < w; ++x) {
            const uint32_t c = (uint32_t)sp[x].red | ((uint32_t)sp[x].green << 8) | ((uint32_t)sp[x].blue << 16);
            col[o + x] = c;
            al[o + x] = sp[x].alpha;
            if (sp[x].alpha < 8) { L[o + x] = 255; anyClear = true; }   // outside reads as paper
            else L[o + x] = (uint8_t)kgLuma(c);
        }
    }

    // ------------------------------------------------------------- 1 ink
    // closing(L) - L is positive only on dark things thinner than the window.
    std::vector<uint8_t> t0(N), t1(N), Lcl(N), Lmn(N), ink(N);
    kgMinMaxH(L.data(), t0.data(), w, h, rad, true);
    kgMinMaxV(t0.data(), t1.data(), w, h, rad, true);
    kgMinMaxH(t1.data(), t0.data(), w, h, rad, false);
    kgMinMaxV(t0.data(), Lcl.data(), w, h, rad, false);
    kgMinMaxH(L.data(), t0.data(), w, h, rad, false);
    kgMinMaxV(t0.data(), Lmn.data(), w, h, rad, false);
    {
        const float rho0 = clampf(P.lineDepth, 0.05f, 0.95f);
        uint8_t confLut[257];                   // conf(depth / paper)
        for (int i = 0; i <= 256; ++i)
            confLut[i] = (uint8_t)(255.0f * smoothstepf(0.8f * rho0, 1.1f * rho0, (float)i / 256.0f) + 0.5f);
        int inkCount = 0;
        for (size_t i = 0; i < N; ++i) {
            const int paper = Lcl[i], bh = paper - (int)L[i], D = paper - (int)Lmn[i];
            int v = 0;
            if (bh > 0 && D >= 12 && al[i] >= 8) {
                const int conf = confLut[std::min(256, (D << 8) / std::max(paper, 1))];
                const int absK = D >= 24 ? 255 : (D - 12) * 21;
                v = (std::min(bh, D) * 255 / D) * conf / 255 * absK / 255;
            }
            ink[i] = (uint8_t)v;
        }
        // Hairlines: a valley no wider than a pixel or two is a drawn line even
        // when it is faint (colour-traced lines, soft video). A sliver of shade
        // is wider than that, so the narrow window does not see it.
        const int rf = std::max(1, rad / 2);
        std::vector<uint8_t> LclF(N), LmnF(N);
        kgMinMaxH(L.data(), t0.data(), w, h, rf, true);
        kgMinMaxV(t0.data(), t1.data(), w, h, rf, true);
        kgMinMaxH(t1.data(), t0.data(), w, h, rf, false);
        kgMinMaxV(t0.data(), LclF.data(), w, h, rf, false);
        kgMinMaxH(L.data(), t0.data(), w, h, rf, false);
        kgMinMaxV(t0.data(), LmnF.data(), w, h, rf, false);
        for (int i = 0; i <= 256; ++i)
            confLut[i] = (uint8_t)(255.0f * smoothstepf(0.4f * rho0, 0.6f * rho0, (float)i / 256.0f) + 0.5f);
        for (size_t i = 0; i < N; ++i) {
            const int paper = LclF[i], bh = paper - (int)L[i], D = paper - (int)LmnF[i];
            if (bh > 0 && D >= 14 && al[i] >= 8) {
                const int conf = confLut[std::min(256, (D << 8) / std::max(paper, 1))];
                const int absK = D >= 24 ? 255 : (D - 14) * 25;
                const int v = (std::min(bh, D) * 255 / D) * conf / 255 * absK / 255;
                if (v > ink[i]) ink[i] = (uint8_t)v;
            }
            if (ink[i] > 128) ++inkCount;
        }
        if (stats) stats->inkPixels = inkCount;
    }
    // ink grown by one pixel (the soft fringe of a line is not paint) and by the
    // line radius (where a darker loose pixel may be part ink)
    std::vector<uint8_t> inkEdge(N), inkNear(N);
    kgMinMaxH(ink.data(), t0.data(), w, h, 1, true);
    kgMinMaxV(t0.data(), inkEdge.data(), w, h, 1, true);
    kgMinMaxH(ink.data(), t0.data(), w, h, rad, true);
    kgMinMaxV(t0.data(), inkNear.data(), w, h, rad, true);

    // Compact dark blobs (pupils, dots, small black shapes) pass the valley test
    // but are drawing, not line: they are never recoloured, thinned or removed.
    std::vector<uint8_t> blob(N, 0);
    {
        std::vector<int> il(N, -1);
        std::vector<int> ipar;
        for (int y = 0; y < h; ++y) {
            const size_t o = (size_t)y * w;
            for (int x = 0; x < w; ++x) {
                const size_t i = o + x;
                if (ink[i] <= 128) continue;
                int l = -1;
                auto join = [&](size_t j) {
                    const int u = il[j];
                    if (u < 0) return;
                    if (l < 0) l = u; else if (l != u) kgUnite(ipar, l, u);
                };
                if (x > 0) join(i - 1);
                if (y > 0) {
                    join(i - w);
                    if (x > 0) join(i - w - 1);
                    if (x < w - 1) join(i - w + 1);
                }
                if (l < 0) { l = (int)ipar.size(); ipar.push_back(l); }
                il[i] = l;
            }
        }
        const size_t nc = ipar.size();
        if (nc) {
            std::vector<int> x0(nc, w), x1(nc, -1), y0(nc, h), y1(nc, -1), ar(nc, 0);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const size_t i = (size_t)y * w + x;
                    if (il[i] < 0) continue;
                    const int r = kgFind(ipar, il[i]);
                    il[i] = r;
                    x0[r] = std::min(x0[r], x); x1[r] = std::max(x1[r], x);
                    y0[r] = std::min(y0[r], y); y1[r] = std::max(y1[r], y);
                    ++ar[r];
                }
            const int span = (5 * (2 * rad + 1)) / 2;
            for (size_t i = 0; i < N; ++i) {
                if (il[i] < 0) continue;
                const int r = il[i];
                if (std::max(x1[r] - x0[r], y1[r] - y0[r]) < span) blob[i] = 255;
            }
            kgMinMaxH(blob.data(), t0.data(), w, h, 2, true);
            kgMinMaxV(t0.data(), blob.data(), w, h, 2, true);
        }
    }

    // --------------------------------------------------------- 2 palette
    // 6 bits a channel. A flat tone (plus grain and codec noise) sits inside a
    // seed bin and the two bins around it each way: +-8..12 levels. Strongest
    // bins seed first.
    std::vector<KgTone> tones(1);               // tone 0 = none
    std::vector<uint16_t> toneOf(N, 0);
    {
        enum { Q = 64 };
        std::vector<uint32_t> hist((size_t)Q * Q * Q, 0u);
        std::vector<uint32_t> hsum((size_t)Q * Q * Q * 3, 0u);
        for (size_t i = 0; i < N; ++i) {
            if (al[i] < 8 || ink[i] > 25 || inkEdge[i] > 128) continue;
            const uint32_t c = col[i];
            const size_t b = ((size_t)(kgR(c) >> 2) << 12) | ((size_t)(kgG(c) >> 2) << 6) | (size_t)(kgB(c) >> 2);
            ++hist[b];
            hsum[b * 3] += (uint32_t)kgR(c); hsum[b * 3 + 1] += (uint32_t)kgG(c); hsum[b * 3 + 2] += (uint32_t)kgB(c);
        }
        const uint32_t seedMin = (uint32_t)std::max(6, minArea / 3);
        std::vector<uint32_t> seeds;             // bins that may seed, strongest first
        for (uint32_t b = 0; b < (uint32_t)(Q * Q * Q); ++b)
            if (hist[b] >= seedMin) seeds.push_back(b);
        std::stable_sort(seeds.begin(), seeds.end(), [&](uint32_t a, uint32_t b) {
            return hist[a] != hist[b] ? hist[a] > hist[b] : a < b;
        });
        std::vector<uint16_t> binTone((size_t)Q * Q * Q, 0);
        for (size_t k = 0; k < seeds.size() && tones.size() < 4000; ++k) {
            const uint32_t b = seeds[k];
            if (binTone[b]) continue;
            const int br = (int)(b >> 12), bg = (int)((b >> 6) & 63u), bb = (int)(b & 63u);
            KgTone t;
            const uint16_t id = (uint16_t)tones.size();
            for (int dr = -2; dr <= 2; ++dr)
                for (int dg = -2; dg <= 2; ++dg)
                    for (int db = -2; db <= 2; ++db) {
                        const int r = br + dr, g = bg + dg, bl = bb + db;
                        if (r < 0 || g < 0 || bl < 0 || r >= Q || g >= Q || bl >= Q) continue;
                        const size_t q = ((size_t)r << 12) | ((size_t)g << 6) | (size_t)bl;
                        if (binTone[q] || !hist[q]) continue;
                        binTone[q] = id;
                        t.n += hist[q]; t.sr += hsum[q * 3]; t.sg += hsum[q * 3 + 1]; t.sb += hsum[q * 3 + 2];
                    }
            t.r = (float)(t.sr / t.n); t.g = (float)(t.sg / t.n); t.b = (float)(t.sb / t.n);
            // an exact colour stands alone in colour space; a slice of a
            // gradient or of painted texture has as much again just outside it
            {
                double inside = 0, shell = 0;
                for (int dr = -3; dr <= 3; ++dr)
                    for (int dg = -3; dg <= 3; ++dg)
                        for (int db = -3; db <= 3; ++db) {
                            const int r = br + dr, g = bg + dg, bl = bb + db;
                            if (r < 0 || g < 0 || bl < 0 || r >= Q || g >= Q || bl >= Q) continue;
                            const double n = hist[((size_t)r << 12) | ((size_t)g << 6) | (size_t)bl];
                            if (std::max(std::abs(dr), std::max(std::abs(dg), std::abs(db))) == 3) shell += n; else inside += n;
                        }
                t.iso = 1.0f - smoothstepf(0.12f, 0.40f, (float)(shell / std::max(1.0, inside)));
            }
            t.lab = kgOklab(t.r, t.g, t.b);
            t.chroma = std::sqrt(t.lab.a * t.lab.a + t.lab.b * t.lab.b);
            tones.push_back(t);
        }
        for (size_t i = 0; i < N; ++i) {
            if (al[i] < 8 || ink[i] > 25 || inkEdge[i] > 128) continue;
            const uint32_t c = col[i];
            toneOf[i] = binTone[((size_t)(kgR(c) >> 2) << 12) | ((size_t)(kgG(c) >> 2) << 6) | (size_t)(kgB(c) >> 2)];
        }
    }
    const int nTones = (int)tones.size();
    if (stats) stats->tones = nTones - 1;

    // --------------------------------------------------------- 3 patches
    std::vector<int> lab(N, -1);
    std::vector<KgPatch> big;
    {
        std::vector<int> par;
        par.reserve(N / 8 + 16);
        for (int y = 0; y < h; ++y) {
            const size_t o = (size_t)y * w;
            for (int x = 0; x < w; ++x) {
                const size_t i = o + x;
                const uint16_t t = toneOf[i];
                if (!t) continue;
                int l = -1;
                if (x > 0 && toneOf[i - 1] == t) l = lab[i - 1];
                if (y > 0 && toneOf[i - w] == t) {
                    const int u = lab[i - w];
                    if (l < 0) l = u;
                    else if (l != u) kgUnite(par, l, u);
                }
                if (l < 0) { l = (int)par.size(); par.push_back(l); }
                lab[i] = l;
            }
        }
        const int nProv = (int)par.size();
        // area, and how much of it is interior: a strip one or two pixels wide
        // (the soft edge between two tones) has none and is not a shape
        std::vector<int> area((size_t)nProv, 0), inner((size_t)nProv, 0);
        for (int y = 0; y < h; ++y) {
            const size_t o = (size_t)y * w;
            for (int x = 0; x < w; ++x) {
                const size_t i = o + x;
                if (lab[i] < 0) continue;
                const int r = kgFind(par, lab[i]);
                lab[i] = r;
                ++area[r];
                const uint16_t t = toneOf[i];
                if (x > 0 && x < w - 1 && y > 0 && y < h - 1 &&
                    toneOf[i - 1] == t && toneOf[i + 1] == t && toneOf[i - w] == t && toneOf[i + w] == t) ++inner[r];
            }
        }
        const int minInner = std::max(1, minArea / 8);
        std::vector<int> bigOf((size_t)nProv, -1);
        int patches = 0;
        for (size_t i = 0; i < N; ++i) {
            const int r = lab[i];
            if (r < 0) continue;
            if (area[r] < minArea || inner[r] < minInner) { lab[i] = -1; continue; }
            if (bigOf[r] < 0) {
                bigOf[r] = (int)big.size();
                KgPatch p; p.area = area[r]; p.tone = toneOf[i];
                big.push_back(p);
            }
            lab[i] = bigOf[r];
        }
        for (int r = 0; r < nProv; ++r) if (area[r] > 0) ++patches;
        if (stats) { stats->patches = patches; stats->bigPatches = (int)big.size(); }
    }
    const int nBig = (int)big.size();
    // Figure paint is bounded by ink (or by the cut-out's edge); a painted
    // background is not. Per tone: the share of its shapes' outline that is ink.
    {
        std::vector<double> bnd((size_t)nTones, 0.0), inkB((size_t)nTones, 0.0);
        for (int y = 1; y < h - 1; ++y) {
            const size_t o = (size_t)y * w;
            for (int x = 1; x < w - 1; ++x) {
                const size_t i = o + x;
                const int a = lab[i];
                if (a < 0) continue;
                const size_t nb[4] = { i - 1, i + 1, i - (size_t)w, i + (size_t)w };
                bool edge = false, inked = false;
                for (int q = 0; q < 4; ++q) {
                    if (lab[nb[q]] == a) continue;
                    edge = true;
                    if (al[nb[q]] < 8 || inkEdge[nb[q]] > 128) inked = true;
                }
                if (!edge) continue;
                bnd[big[a].tone] += 1.0;
                if (inked) inkB[big[a].tone] += 1.0;
            }
        }
        for (int t = 1; t < nTones; ++t)
            tones[t].fig = bnd[t] > 0.0 ? smoothstepf(0.25f, 0.50f, (float)(inkB[t] / bnd[t])) : 0.0f;
    }

    // ----------------------------------------------------------- 4 graph
    // Walk right and down from every patch pixel across at most `reach` loose
    // pixels. Landing on another patch is a contact unless the walk crossed
    // ink or dipped darker than both ends (a faint line the ink test missed).
    std::vector<KgEdge> edges;
    if (nBig > 1 && S > 0.0f) {
        KgPairs pairs;
        pairs.init((size_t)nBig);
        const int reach = rad + 2;
        const int dipThr = 12;
        for (int y = 0; y < h; ++y) {
            const size_t o = (size_t)y * w;
            for (int x = 0; x < w; ++x) {
                const size_t i = o + x;
                const int A = lab[i];
                if (A < 0) continue;
                for (int dir = 0; dir < 2; ++dir) {
                    const int step = dir ? w : 1;
                    const int room = dir ? (h - 1 - y) : (w - 1 - x);
                    const int lim = std::min(reach, room);
                    int minL = 255;
                    size_t j = i;
                    for (int d = 1; d <= lim; ++d) {
                        j += step;
                        const int B = lab[j];
                        if (B >= 0) {
                            if (B != A) {
                                if (d == 1) pairs.add(A, B, kgMaxDiff(col[i], col[j]) <= 8);
                                else if (std::min((int)L[i], (int)L[j]) - minL <= dipThr) pairs.add(A, B, false);
                            }
                            break;
                        }
                        if (al[j] < 8 || ink[j] > 128) break;
                        if (L[j] < minL) minL = L[j];
                    }
                }
            }
        }
        for (size_t s = 0; s <= pairs.mask; ++s) {
            if (!pairs.key[s]) continue;
            KgEdge e;
            e.a = (int)(pairs.key[s] >> 32) - 1; e.b = (int)(pairs.key[s] & 0xFFFFFFFFu) - 1;
            e.cnt = pairs.cnt[s]; e.smooth = pairs.smooth[s];
            edges.push_back(e);
        }
        // hash order depends on nothing but the keys, still: sort for a fixed order
        std::sort(edges.begin(), edges.end(), [](const KgEdge& p, const KgEdge& q) {
            return p.a != q.a ? p.a < q.a : p.b < q.b;
        });
    }

    // ----------------------------------------------------------- 5 links
    // Decided per TONE, over the whole frame: all the edge that tone s shares
    // with tone b, against all the edge s has. One decision for every patch of
    // a colour, and every threshold a soft one, is what keeps the result from
    // flickering: nothing here flips, it slides.
    std::vector<int> toneParent((size_t)nTones, -1), toneRoot((size_t)nTones, 0);
    std::vector<float> toneGrad((size_t)nTones, 0.0f), toneStr((size_t)nTones, 0.0f);
    std::vector<float> paint((size_t)nTones * 3, 0.0f);      // what a linked patch of the tone is painted
    int links = 0;
    const int minContact = std::max(3, (int)(3.0f * P.scale + 0.5f));
    for (int t = 1; t < nTones; ++t) {
        toneRoot[t] = t;
        paint[(size_t)t * 3] = tones[t].r; paint[(size_t)t * 3 + 1] = tones[t].g; paint[(size_t)t * 3 + 2] = tones[t].b;
    }
    {
        struct TP { uint32_t key; double cnt, smooth; };
        std::vector<TP> tp;
        tp.reserve(edges.size());
        // (patch, other tone) once each, for "how much area of s touches b"
        std::vector<uint64_t> touch;
        touch.reserve(edges.size() * 2);
        for (size_t k = 0; k < edges.size(); ++k) {
            const KgEdge& e = edges[k];
            const int ta = big[e.a].tone, tb = big[e.b].tone;
            if (ta == tb) continue;
            TP r; r.key = ((uint32_t)std::min(ta, tb) << 16) | (uint32_t)std::max(ta, tb);
            r.cnt = e.cnt; r.smooth = e.smooth;
            tp.push_back(r);
            if (e.cnt >= minContact) {
                touch.push_back(((uint64_t)(uint32_t)e.a << 16) | (uint64_t)(uint32_t)tb);
                touch.push_back(((uint64_t)(uint32_t)e.b << 16) | (uint64_t)(uint32_t)ta);
            }
        }
        std::sort(tp.begin(), tp.end(), [](const TP& p, const TP& q) { return p.key < q.key; });
        size_t m = 0;
        for (size_t k = 0; k < tp.size(); ++k) {
            if (m && tp[m - 1].key == tp[k].key) { tp[m - 1].cnt += tp[k].cnt; tp[m - 1].smooth += tp[k].smooth; }
            else tp[m++] = tp[k];
        }
        tp.resize(m);
        std::sort(touch.begin(), touch.end());
        touch.erase(std::unique(touch.begin(), touch.end()), touch.end());
        // touching area, keyed (tone of patch << 16 | other tone)
        std::vector<std::pair<uint32_t, double>> ta;
        ta.reserve(touch.size());
        for (size_t k = 0; k < touch.size(); ++k) {
            const int patch = (int)(touch[k] >> 16), other = (int)(touch[k] & 0xFFFFu);
            ta.push_back(std::make_pair(((uint32_t)big[patch].tone << 16) | (uint32_t)other, (double)big[patch].area));
        }
        std::sort(ta.begin(), ta.end(), [](const std::pair<uint32_t, double>& p, const std::pair<uint32_t, double>& q) { return p.first < q.first; });
        m = 0;
        for (size_t k = 0; k < ta.size(); ++k) {
            if (m && ta[m - 1].first == ta[k].first) ta[m - 1].second += ta[k].second;
            else ta[m++] = ta[k];
        }
        ta.resize(m);
        auto touchArea = [&](int from, int to) -> double {
            const uint32_t key = ((uint32_t)from << 16) | (uint32_t)to;
            size_t lo = 0, hi = ta.size();
            while (lo < hi) { const size_t mid = (lo + hi) / 2; if (ta[mid].first < key) lo = mid + 1; else hi = mid; }
            return lo < ta.size() && ta[lo].first == key ? ta[lo].second : 0.0;
        };

        std::vector<double> per((size_t)nTones, 0.0), smo((size_t)nTones, 0.0);
        for (size_t k = 0; k < tp.size(); ++k) {
            const int a = (int)(tp[k].key >> 16), b = (int)(tp[k].key & 0xFFFFu);
            per[a] += tp[k].cnt; per[b] += tp[k].cnt;
            smo[a] += tp[k].smooth; smo[b] += tp[k].smooth;
        }
        /*
         * hi is the brighter tone of a pair. Three readings:
         *   lo is a shade of hi            -> lo is painted hi
         *   hi is a highlight on lo        -> hi is painted lo
         *   both hold (the usual case)     -> which one is the base is a matter
         *     of how much of each there is. That is settled softly: between a
         *     highlight-sized share (8%) and a base-sized share (30%) the flat
         *     both are painted slides from lo's colour to hi's.
         */
        std::vector<double> score((size_t)nTones, 0.0), pullCnt((size_t)nTones, 0.0);
        std::vector<float> linkGrad((size_t)nTones, 0.0f), pullAmt((size_t)nTones, 0.0f), childPull((size_t)nTones, 0.0f);
        std::vector<int> pullTone((size_t)nTones, 0);
        const double minC = 6.0 * std::max(1.0f, P.scale);
        for (size_t k = 0; k < tp.size(); ++k) {
            const int a = (int)(tp[k].key >> 16), b = (int)(tp[k].key & 0xFFFFu);
            if (tp[k].cnt < minC) continue;
            const bool aHi = tones[a].lab.L >= tones[b].lab.L;
            const int hi = aHi ? a : b, lo = aHi ? b : a;
            const double aHiT = touchArea(hi, lo), aLoT = touchArea(lo, hi);
            if (aHiT <= 0.0 || aLoT <= 0.0) continue;
            const bool canShade = kgShadeOf(tones[hi], tones[lo], S, 1.0f);
            const bool canHl = kgHighlightOf(tones[hi], tones[lo], S, keepHi);
            if (!canShade && !canHl) continue;
            const float wBase = smoothstepf(0.08f, 0.30f, (float)(aHiT / aLoT));
            const float fracLo = smoothstepf(0.10f, 0.22f, (float)(tp[k].cnt / per[lo]));
            const float fracHi = smoothstepf(0.10f, 0.22f, (float)(tp[k].cnt / per[hi]));
            const float gradLink = smoothstepf(0.3f, 0.7f, (float)(tp[k].smooth / tp[k].cnt));
            int child, parent; float str, pull = 0.0f;
            if (canShade && canHl) {
                if (wBase >= 0.5f) { child = lo; parent = hi; str = fracLo; pull = (1.0f - wBase) * fracLo; }
                else               { child = hi; parent = lo; str = fracHi; pull = wBase * fracHi; }
            } else if (canShade) { child = lo; parent = hi; str = wBase * fracLo; }
            else                 { child = hi; parent = lo; str = (1.0f - wBase) * fracHi; }
            if (str <= 0.0f) continue;
            const double sc = tp[k].cnt * str;
            if (sc > score[child]) {
                score[child] = sc; toneParent[child] = parent; toneStr[child] = str;
                linkGrad[child] = gradLink; childPull[child] = pull; pullCnt[child] = tp[k].cnt;
            }
        }
        // a chain is cut where its tone is no longer the same material as its top
        for (int t = 1; t < nTones; ++t) {
            int r = toneParent[t], top = t;
            for (int hop = 0; hop < 12 && r > 0 && r != t; ++hop) { top = r; r = toneParent[r]; }
            if (top == t) continue;
            const bool rHi = tones[top].lab.L >= tones[t].lab.L;
            if (!kgShadeOf(rHi ? tones[top] : tones[t], rHi ? tones[t] : tones[top], S, 1.4f)) {
                // try the direct parent alone; else stand alone
                const int p = toneParent[t];
                const bool pHi = tones[p].lab.L >= tones[t].lab.L;
                if (p == top || !kgShadeOf(pHi ? tones[p] : tones[t], pHi ? tones[t] : tones[p], S, 1.4f)) toneStr[t] = 0.0f;
            }
        }
        for (int t = 1; t < nTones; ++t) if (toneStr[t] <= 0.0f) toneParent[t] = -1;
        // the base of a chain leans toward its strongest child when the two are
        // of comparable weight (see above)
        {
            std::vector<double> best((size_t)nTones, 0.0);
            for (int t = 1; t < nTones; ++t) {
                const int p = toneParent[t];
                if (p < 0 || childPull[t] <= 0.0f) continue;
                if (pullCnt[t] > best[p]) { best[p] = pullCnt[t]; pullAmt[p] = childPull[t]; pullTone[p] = t; }
            }
        }
        for (int t = 1; t < nTones; ++t) {
            int r = toneParent[t], top = t;
            float g = linkGrad[t];
            for (int hop = 0; hop < 12 && r > 0 && r != t; ++hop) { top = r; g = std::max(g, linkGrad[r]); r = toneParent[r]; }
            toneRoot[t] = top;
            // how much of a gradient band this tone is: by its own edges, and by
            // the links it was carried up through
            const float grad = per[t] > 0.0 ? (float)(smo[t] / per[t]) : 0.0f;
            toneGrad[t] = std::max(top == t ? 0.0f : g, smoothstepf(0.25f, 0.6f, grad));
        }
        // paint colours, top down (a chain is at most a few tones long)
        for (int t = 1; t < nTones; ++t) {
            if (toneParent[t] >= 0 || pullAmt[t] <= 0.0f) continue;
            const KgTone& c = tones[pullTone[t]];
            paint[(size_t)t * 3]     = lerpf(tones[t].r, c.r, pullAmt[t]);
            paint[(size_t)t * 3 + 1] = lerpf(tones[t].g, c.g, pullAmt[t]);
            paint[(size_t)t * 3 + 2] = lerpf(tones[t].b, c.b, pullAmt[t]);
        }
        for (int pass = 0; pass < 12; ++pass) {
            bool moved = false;
            for (int t = 1; t < nTones; ++t) {
                const int p = toneParent[t];
                if (p < 0) continue;
                const float raw[3] = { tones[t].r, tones[t].g, tones[t].b };
                for (int ch = 0; ch < 3; ++ch) {
                    const float v = lerpf(raw[ch], paint[(size_t)p * 3 + ch], toneStr[t]);
                    if (std::fabs(v - paint[(size_t)t * 3 + ch]) > 0.01f) moved = true;
                    paint[(size_t)t * 3 + ch] = v;
                }
            }
            if (!moved) break;
        }
    }

    // ---------------------------------------------------------- 6 local
    // A patch takes its tone's paint colour when it actually touches paint of
    // the same material (any tone of the same chain).
    {
        std::vector<int> spar((size_t)nBig);
        for (int i = 0; i < nBig; ++i) spar[i] = i;
        for (size_t k = 0; k < edges.size(); ++k) {
            const KgEdge& e = edges[k];
            KgPatch& A = big[e.a];
            KgPatch& B = big[e.b];
            if (e.cnt < minContact) continue;
            if (A.tone == B.tone || toneRoot[A.tone] != toneRoot[B.tone]) continue;
            A.linked = B.linked = true;
            kgUnite(spar, e.a, e.b);
        }
        std::vector<double> linkedArea((size_t)nTones, 0.0), aloneArea((size_t)nTones, 0.0);
        std::vector<int> shapeArea((size_t)nBig, 0);
        for (int i = 0; i < nBig; ++i) {
            KgPatch& p = big[i];
            p.shape = kgFind(spar, i);
            shapeArea[p.shape] += p.area;
            (p.linked ? linkedArea : aloneArea)[p.tone] += p.area;
        }
        // A smooth gradient is flattened as far as Soft Shading says, and not at
        // all when it covers a large part of the frame: that is a sky, a wall,
        // a glow, not the shading of a figure.
        const float soft = saturate(P.soft), guard = clampf(P.maxAreaFrac, 0.001f, 1.0f);
        int remapped = 0;
        for (int i = 0; i < nBig; ++i) {
            KgPatch& p = big[i];
            p.grad = toneGrad[p.tone];
            const float share = (float)shapeArea[p.shape] / (float)N;
            p.gf = soft * (guard >= 0.999f ? 1.0f : 1.0f - smoothstepf(0.5f * guard, guard, share));
            p.f = lerpf(1.0f, p.gf, p.grad);
            p.own = tones[p.tone].iso;
            // figure paint: the tone's own shapes are inked, or its base's are
            // (a shine or a shade shape floating inside its base has no ink of its own)
            const float fig = std::max(std::max(tones[p.tone].fig, tones[toneRoot[p.tone]].fig), saturate(P.background));
            p.figure = fig;
            if (p.linked) { p.painted = fig; if (toneRoot[p.tone] != p.tone && fig > 0.0f) ++links; }
            else if (P.enclosed && toneRoot[p.tone] != p.tone) {
                // the same tone, closed in by ink on its own: still that material's
                // shade, as long as the tone is mostly seen as a shade in this frame
                const double la = linkedArea[p.tone], aa = aloneArea[p.tone];
                p.painted = fig * smoothstepf(0.25f, 0.6f, (float)(la / std::max(1.0, la + aa)));
                if (p.painted > 0.0f) ++remapped;
            }
        }
        if (stats) { stats->links = links; stats->remapped = remapped; }
    }

    // colours: a tone as found (own), and as painted
    std::vector<uint32_t> traw((size_t)nTones, 0u), tref((size_t)nTones, 0u), town((size_t)nTones, 0u), tcol((size_t)nTones, 0u);
    {
        std::vector<float> fin((size_t)nTones * 6, 0.0f);           // own rgb, painted rgb
        for (int t = 1; t < nTones; ++t) {
            fin[(size_t)t * 6] = tones[t].r; fin[(size_t)t * 6 + 1] = tones[t].g; fin[(size_t)t * 6 + 2] = tones[t].b;
            for (int ch = 0; ch < 3; ++ch) fin[(size_t)t * 6 + 3 + ch] = paint[(size_t)t * 3 + ch];
            traw[t] = kgPack((int)(tones[t].r + 0.5f), (int)(tones[t].g + 0.5f), (int)(tones[t].b + 0.5f));
            tref[t] = kgPack((int)(paint[(size_t)t * 3] + 0.5f), (int)(paint[(size_t)t * 3 + 1] + 0.5f), (int)(paint[(size_t)t * 3 + 2] + 0.5f));
        }
        if (P.palette > 0 && nTones > 1) {
            // keep the N most used paint colours, send every other to the nearest
            std::vector<double> use((size_t)nTones * 2, 0.0);
            for (int i = 0; i < nBig; ++i) use[(size_t)big[i].tone * 2 + (big[i].painted > 0.5f ? 1 : 0)] += big[i].area;
            std::vector<int> order;
            for (int k = 2; k < nTones * 2; ++k) if (use[k] > 0) order.push_back(k);
            std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return use[a] > use[b]; });
            std::vector<KgLab> keepLab;
            std::vector<int> keepIx;
            for (size_t k = 0; k < order.size(); ++k) {
                const float* c = &fin[(size_t)(order[k] / 2) * 6 + (order[k] & 1) * 3];
                const KgLab lb = kgOklab(c[0], c[1], c[2]);
                float best = 1e9f; int bi = -1;
                for (size_t q = 0; q < keepLab.size(); ++q) {
                    const float d = kgLabDist(lb, keepLab[q]);
                    if (d < best) { best = d; bi = keepIx[q]; }
                }
                if (bi >= 0 && (best < 0.004f || (int)keepLab.size() >= P.palette)) {
                    const float* s = &fin[(size_t)(bi / 2) * 6 + (bi & 1) * 3];
                    float* d = &fin[(size_t)(order[k] / 2) * 6 + (order[k] & 1) * 3];
                    d[0] = s[0]; d[1] = s[1]; d[2] = s[2];
                } else { keepLab.push_back(lb); keepIx.push_back(order[k]); }
            }
        }
        const float sat = clampf(P.flatSat, -1.0f, 1.0f), bright = clampf(P.flatBright, -1.0f, 1.0f);
        for (int t = 1; t < nTones; ++t) {
            float* c = &fin[(size_t)t * 6];
            kgSatBright(c[0], c[1], c[2], sat, bright);
            kgSatBright(c[3], c[4], c[5], sat, bright);
            town[t] = kgPack((int)(c[0] + 0.5f), (int)(c[1] + 0.5f), (int)(c[2] + 0.5f));
            tcol[t] = kgPack((int)(c[3] + 0.5f), (int)(c[4] + 0.5f), (int)(c[5] + 0.5f));
        }
    }
    // every patch: the colour it is painted, and the same before Saturation /
    // Brightness (the reference its pixels are measured against)
    std::vector<uint32_t> pcol((size_t)nBig), pref((size_t)nBig);
    // the range of tones in every shape (for "is this loose pixel paint of it?")
    std::vector<int> boxLo((size_t)nBig * 3, 255), boxHi((size_t)nBig * 3, 0);
    for (int i = 0; i < nBig; ++i) {
        const KgPatch& p = big[i];
        pcol[i] = kgMix(town[p.tone], tcol[p.tone], p.painted);
        pref[i] = kgMix(traw[p.tone], tref[p.tone], p.painted);
        const int r = p.shape;
        for (int pass = 0; pass < 2; ++pass) {
            const uint32_t c = pass ? pref[i] : traw[p.tone];
            for (int ch = 0; ch < 3; ++ch) {
                const int v = (int)((c >> (ch * 8)) & 255u);
                boxLo[(size_t)r * 3 + ch] = std::min(boxLo[(size_t)r * 3 + ch], v);
                boxHi[(size_t)r * 3 + ch] = std::max(boxHi[(size_t)r * 3 + ch], v);
            }
        }
    }

    // ----------------------------------------------------------- 7 paint
    std::vector<uint32_t> out(col);
    std::vector<int> srcIx(N, -1);        // nearest patch pixel (itself for a patch pixel)
    if (S > 0.0f) {
        const float fadeLo = 45.0f * S, fadeHi = 100.0f * S;
        for (size_t i = 0; i < N; ++i) {
            const int b = lab[i];
            if (b < 0) continue;
            srcIx[i] = (int)i;
            const KgPatch& p = big[b];
            if (p.grad <= 0.001f && p.own >= 0.999f) { out[i] = pcol[b]; continue; }
            // A flat tone: the pixel takes the tone colour as exactly as the tone
            // is exact, then moves with it to the paint colour (texture kept).
            // A gradient band: pulled to the flat, fading out with distance from
            // it, so a long gradient is never cut by a seam.
            const uint32_t c = col[i], own = town[p.tone], pc = pcol[b];
            const float d = (float)kgMaxDiff(c, pref[b]);
            const float pull = p.gf * (1.0f - smoothstepf(fadeLo, fadeHi, d));
            int o3[3];
            for (int ch = 0; ch < 3; ++ch) {
                const int sh = ch * 8;
                const float cc = (float)((c >> sh) & 255u), co = (float)((own >> sh) & 255u), cp = (float)((pc >> sh) & 255u);
                const float cel = lerpf(cc, co, p.own) + (cp - co);
                o3[ch] = (int)(lerpf(cel, lerpf(cc, cp, pull), p.grad) + 0.5f);
            }
            out[i] = kgPack(o3[0], o3[1], o3[2]);
        }
    } else {
        for (size_t i = 0; i < N; ++i) if (lab[i] >= 0) srcIx[i] = (int)i;
    }

    // Loose pixels (ink, soft edges, small details) take the nearest patch
    // pixel. Past the line reach only pixels that are paint of that shape carry
    // on, which is how a wide soft tone edge is crossed.
    auto memberOf = [&](size_t i, int root) -> float {
        const uint32_t c = col[i];
        int outside = 0;
        for (int ch = 0; ch < 3; ++ch) {
            const int v = (int)((c >> (ch * 8)) & 255u);
            outside = std::max(outside, std::max(boxLo[(size_t)root * 3 + ch] - v, v - boxHi[(size_t)root * 3 + ch]));
        }
        return 1.0f - smoothstepf((float)eps * 0.75f, (float)eps * 1.5f, (float)outside);
    };
    {
        const int reach = rad + 3;
        const int farReach = (int)(saturate(P.soft) * 0.25f * (float)std::max(w, h)) + reach;
        std::vector<int> cur, nxt, pick;
        std::vector<uint8_t> queued(N, 0);
        auto consider = [&](size_t i) {
            if (srcIx[i] >= 0 || queued[i] || al[i] < 8) return;
            queued[i] = 1; nxt.push_back((int)i);
        };
        for (int y = 0; y < h; ++y) {
            const size_t o = (size_t)y * w;
            for (int x = 0; x < w; ++x) {
                const size_t i = o + x;
                if (lab[i] < 0) continue;
                if (x > 0) consider(i - 1);
                if (x < w - 1) consider(i + 1);
                if (y > 0) consider(i - w);
                if (y < h - 1) consider(i + w);
            }
        }
        for (int level = 0; level < farReach && !nxt.empty(); ++level) {
            cur.swap(nxt); nxt.clear();
            pick.assign(cur.size(), -1);
            for (size_t k = 0; k < cur.size(); ++k) {
                const size_t i = (size_t)cur[k];
                const int x = (int)(i % (size_t)w), y = (int)(i / (size_t)w);
                const uint32_t c = col[i];
                int best = 1 << 30, bs = -1;
                const size_t nb[4] = { i - 1, i + 1, i - (size_t)w, i + (size_t)w };
                const bool ok[4] = { x > 0, x < w - 1, y > 0, y < h - 1 };
                for (int q = 0; q < 4; ++q) {
                    if (!ok[q]) continue;
                    const int s = srcIx[nb[q]];
                    if (s < 0) continue;
                    const int d = kgMaxDiff(c, col[(size_t)s]);
                    if (d < best) { best = d; bs = s; }
                }
                if (bs >= 0 && level >= reach &&
                    (ink[i] > 25 || memberOf(i, big[lab[(size_t)bs]].shape) < 0.5f)) bs = -1;
                pick[k] = bs;
            }
            for (size_t k = 0; k < cur.size(); ++k) {
                srcIx[(size_t)cur[k]] = pick[k];
                if (pick[k] < 0) queued[(size_t)cur[k]] = 0;      // may be reached from elsewhere
            }
            for (size_t k = 0; k < cur.size(); ++k) {
                if (pick[k] < 0) continue;
                const size_t i = (size_t)cur[k];
                const int x = (int)(i % (size_t)w), y = (int)(i / (size_t)w);
                if (x > 0) consider(i - 1);
                if (x < w - 1) consider(i + 1);
                if (y > 0) consider(i - w);
                if (y < h - 1) consider(i + w);
            }
        }
    }

    {
        const float thin = P.lineWeight < 0.0f ? clampf(-P.lineWeight, 0.0f, 1.0f) * 0.9f : 0.0f;
        const float kr = clampf(P.lineRGB[0], 0.0f, 255.0f), kg = clampf(P.lineRGB[1], 0.0f, 255.0f),
                    kb = clampf(P.lineRGB[2], 0.0f, 255.0f);
        const float simLo = 2.0f * (float)eps, simHi = 5.0f * (float)eps;
        for (size_t i = 0; i < N; ++i) {
            if (lab[i] >= 0 || al[i] < 8) continue;
            const uint32_t c = col[i];
            float ii = (float)ink[i] * (1.0f / 255.0f);
            const int s = srcIx[i];
            const bool isLine = blob[i] == 0;
            float member = 0.0f, pf = 1.0f;   // pf: how far paint of the shape snaps to its flat
            if (s >= 0) {
                const KgPatch& p = big[lab[(size_t)s]];
                pf = p.f * p.own;
                if (S > 0.0f)
                    member = memberOf(i, p.shape) * (1.0f - std::min(1.0f, ii * 4.0f));
                // beside a line, anything darker than the patch it hangs on is
                // partly ink (the bright-side fringe the valley test cannot see)
                if (member < 1.0f && inkNear[i] > 128) {
                    const int Ls = L[(size_t)s], Lk = Lmn[i];
                    if (Ls - Lk >= 24) {
                        const float part = saturate((float)(Ls - (int)L[i]) / (float)(Ls - Lk));
                        ii = std::max(ii, part * (1.0f - member));
                    }
                }
            }
            float inew = ii;
            if (isLine) {
                if (noLines) inew = 0.0f;
                else if (thin > 0.0f) inew = saturate((ii - thin) / (1.0f - thin));
            }
            const bool recolour = colourLines && isLine;
            if (s < 0) {
                // far from any flat: only the line colour can change
                if (recolour && inew > 0.0f)
                    out[i] = kgPack((int)(lerpf((float)kgR(c), kr, inew) + 0.5f),
                                    (int)(lerpf((float)kgG(c), kg, inew) + 0.5f),
                                    (int)(lerpf((float)kgB(c), kb, inew) + 0.5f));
                continue;
            }
            const uint32_t cs = col[(size_t)s], os = out[(size_t)s];
            const float sim = 1.0f - smoothstepf(simLo, simHi, (float)kgMaxDiff(c, cs));
            const float wgt = (1.0f - ii) * lerpf(sim, 1.0f, std::min(1.0f, ii * 4.0f));
            const float invI = 1.0f / std::max(ii, 0.3f);
            const uint32_t flat = pcol[lab[(size_t)s]];
            int o3[3];
            for (int ch = 0; ch < 3; ++ch) {
                const int sh = ch * 8;
                const float cc = (float)((c >> sh) & 255u);
                const float ccs = (float)((cs >> sh) & 255u);
                const float cos_ = (float)((os >> sh) & 255u);
                // paint part follows the patch, ink part stays
                float v = (float)kgToward((int)cc, cc + wgt * (cos_ - ccs), (int)cos_);
                // paint of the shape takes the flat outright (as far as the shape is flattened)
                v = lerpf(v, (float)((flat >> sh) & 255u), pf * member);
                if (inew != ii || recolour) {
                    const float kOld = clampf(ccs + (cc - ccs) * invI, 0.0f, 255.0f);
                    const float kNew = recolour ? (ch == 0 ? kr : (ch == 1 ? kg : kb)) : kOld;
                    v += (ii - inew) * (cos_ - kOld) + inew * (kNew - kOld);
                }
                o3[ch] = (int)std::floor(v + 0.5f);
            }
            out[i] = kgPack(o3[0], o3[1], o3[2]);
        }
    }

    // thicker lines: grow the ink of the finished picture outward
    if (P.lineWeight > 0.0f && !noLines) {
        const float wv = clampf(P.lineWeight, 0.0f, 1.0f);
        const int r1 = std::max(1, (int)(P.scale + 0.5f));
        std::vector<uint32_t> snap(out);
        for (int ring = 0; ring < 2; ++ring) {
            const float a = ring == 0 ? std::min(1.0f, 2.0f * wv) : std::max(0.0f, 2.0f * wv - 1.0f);
            if (a <= 0.0f) break;
            const int rr = r1 * (ring + 1);
            if (ring == 1) snap = out;
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const size_t i = (size_t)y * w + x;
                    if (al[i] < 8 || ink[i] > 230 || inkNear[i] < 128) continue;
                    int bestInk = ink[i]; size_t bj = i;
                    const int y0 = std::max(0, y - rr), y1 = std::min(h - 1, y + rr);
                    const int x0 = std::max(0, x - rr), x1 = std::min(w - 1, x + rr);
                    for (int yy = y0; yy <= y1; ++yy)
                        for (int xx = x0; xx <= x1; ++xx) {
                            const size_t j = (size_t)yy * w + xx;
                            if (ink[j] > bestInk && !blob[j]) { bestInk = ink[j]; bj = j; }
                        }
                    if (bj == i || bestInk < 128) continue;
                    out[i] = kgMix(snap[i], snap[bj], a * (float)(bestInk - ink[i]) * (1.0f / 255.0f));
                }
            }
        }
    }

    // the shape a pixel belongs to: its own patch's chain top, or its nearest one's
    auto shapeOf = [&](size_t i) -> int {
        const int s = srcIx[i];
        return s < 0 ? -1 : big[lab[(size_t)s]].shape;
    };

    if (maps) {
        maps->w = w; maps->h = h; maps->shapes = nBig;
        maps->flat = out; maps->ink = ink; maps->blob = blob;
        maps->figure.assign(N, 0); maps->shape.assign(N, -1);
        maps->cel.assign(N, 0); maps->exact.assign(N, 0);
        for (size_t i = 0; i < N; ++i) {
            const int s = srcIx[i];
            if (s < 0 || al[i] < 8) continue;
            const KgPatch& p = big[lab[(size_t)s]];
            maps->shape[i] = p.shape;
            maps->figure[i] = p.figure >= 0.5f ? 255 : 0;
            maps->cel[i] = (uint8_t)(255.0f * (1.0f - saturate(p.grad)) + 0.5f);
            maps->exact[i] = (uint8_t)(255.0f * saturate(p.own) + 0.5f);
        }
    }

    // ---------------------------------------------------------- zenkage
    if (zenkage) {
        const float dep = saturate(P.shadowDepth);
        const float mr = lerpf(1.0f, clampf(P.shadowRGB[0], 0.0f, 255.0f) / 255.0f, dep);
        const float mg = lerpf(1.0f, clampf(P.shadowRGB[1], 0.0f, 255.0f) / 255.0f, dep);
        const float mb = lerpf(1.0f, clampf(P.shadowRGB[2], 0.0f, 255.0f) / 255.0f, dep);
        uint8_t lr[256], lg[256], lb[256];
        for (int i = 0; i < 256; ++i) {
            lr[i] = (uint8_t)(i * mr + 0.5f); lg[i] = (uint8_t)(i * mg + 0.5f); lb[i] = (uint8_t)(i * mb + 0.5f);
        }
        const bool rim = P.style == KG_ZENKAGE_RIM && P.rimWidth > 0.05f;
        const float lx = std::cos(P.rimAngle - kPI * 0.5f), ly = std::sin(P.rimAngle - kPI * 0.5f);
        const float rb = saturate(P.rimBright);
        const bool silhouetteOnly = P.applyTo == KG_APPLY_ALPHA;
        std::vector<int> shapeArea;
        if (rim && !silhouetteOnly) {
            shapeArea.assign((size_t)nBig, 0);
            for (int i = 0; i < nBig; ++i) shapeArea[big[i].shape] += big[i].area;
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                if (al[i] < 8) continue;
                const uint32_t lit = out[i];
                uint32_t shade = (uint32_t)lr[kgR(lit)] | ((uint32_t)lg[kgG(lit)] << 8) | ((uint32_t)lb[kgB(lit)] << 16);
                if (rim && (anyClear || !silhouetteOnly)) {
                    int me = silhouetteOnly ? -1 : shapeOf(i);
                    if (me >= 0 && big[lab[(size_t)srcIx[i]]].figure < 0.5f) me = -1;   // background shapes get no rim
                    float cover = 0.0f;
                    for (int k = 0; k < 3; ++k) {
                        const float t = P.rimWidth + (float)(k - 1) * 0.6f;
                        if (t <= 0.0f) continue;
                        const int qx = (int)std::floor((float)x + lx * t + 0.5f);
                        const int qy = (int)std::floor((float)y + ly * t + 0.5f);
                        if (qx < 0 || qy < 0 || qx >= w || qy >= h) continue;
                        const size_t j = (size_t)qy * w + qx;
                        if (al[j] < 128) { cover += 1.0f; continue; }
                        if (me < 0) continue;
                        // whole frame: a shape is lit against the larger shape behind it
                        const int other = shapeOf(j);
                        if (other >= 0 && other != me && shapeArea[other] > shapeArea[me]) cover += 1.0f;
                    }
                    cover *= (1.0f / 3.0f) * (1.0f - (float)ink[i] * (1.0f / 255.0f));
                    if (cover > 0.0f) {
                        const uint32_t glow = kgPack((int)lerpf((float)kgR(lit), clampf(P.rimRGB[0], 0.0f, 255.0f), rb),
                                                     (int)lerpf((float)kgG(lit), clampf(P.rimRGB[1], 0.0f, 255.0f), rb),
                                                     (int)lerpf((float)kgB(lit), clampf(P.rimRGB[2], 0.0f, 255.0f), rb));
                        shade = kgMix(shade, glow, cover);
                    }
                }
                out[i] = shade;
            }
        }
    }

    // ------------------------------------------------------ diagnostics
    if (P.show == KG_SHOW_LINES) {
        for (size_t i = 0; i < N; ++i) {
            if (al[i] < 8) continue;
            const int v = 255 - ink[i];
            out[i] = blob[i] && ink[i] > 25 ? kgPack(v, v, 255) : kgPack(v, v, v);
        }
    } else if (P.show == KG_SHOW_SHAPES) {
        for (size_t i = 0; i < N; ++i) {
            if (al[i] < 8) continue;
            const int b = lab[i];
            if (b < 0) { out[i] = ink[i] > 128 ? kgPack(0, 0, 0) : kgPack(70, 70, 70); continue; }
            const uint32_t n = (uint32_t)big[b].shape * 2654435761u + 12345u;
            const uint32_t id = kgPack(90 + (int)(hash1(n) * 165.0f), 90 + (int)(hash1(n + 1u) * 165.0f), 90 + (int)(hash1(n + 2u) * 165.0f));
            out[i] = pref[b] == traw[big[b].tone] ? id : kgMix(id, kgPack(0, 0, 0), 0.3f);   // repainted patches a shade darker
        }
    }

    // ------------------------------------------------------------ write
    const int a256 = (int)(amount * 256.0f + 0.5f);
    for (int y = 0; y < h; ++y) {
        const PF_Pixel* sp = src.row(y);
        PF_Pixel* dp = dst.row(y);
        const size_t o = (size_t)y * w;
        for (int x = 0; x < w; ++x) {
            dp[x].alpha = sp[x].alpha;
            if (al[o + x] < 8) { dp[x].red = sp[x].red; dp[x].green = sp[x].green; dp[x].blue = sp[x].blue; continue; }
            const uint32_t c = out[o + x];
            if (a256 >= 256) {
                dp[x].red = (A_u_char)kgR(c); dp[x].green = (A_u_char)kgG(c); dp[x].blue = (A_u_char)kgB(c);
            } else {
                dp[x].red   = (A_u_char)((int)sp[x].red   + ((kgR(c) - (int)sp[x].red)   * a256 + 128) / 256);
                dp[x].green = (A_u_char)((int)sp[x].green + ((kgG(c) - (int)sp[x].green) * a256 + 128) / 256);
                dp[x].blue  = (A_u_char)((int)sp[x].blue  + ((kgB(c) - (int)sp[x].blue)  * a256 + 128) / 256);
            }
        }
    }
    // anything of dst outside the common rectangle
    if (dst.w > w || dst.h > h) {
        for (int y = 0; y < dst.h; ++y) {
            PF_Pixel* dp = dst.row(y);
            const int x0 = y < h ? w : 0;
            if (x0 < dst.w) std::memset(dp + x0, 0, sizeof(PF_Pixel) * (size_t)(dst.w - x0));
        }
    }
}

} // namespace ztkage
