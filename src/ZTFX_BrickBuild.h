/*
 * ZTFX_BrickBuild.h -- the renderer behind ZT Brick Build.
 *
 * Footage or a character rebuilt out of plastic toy bricks, and the build
 * animated: bricks drop in one at a time, bounce and settle, or burst apart.
 *
 * HOW IT IS BUILT
 *   1. GRID. The layer is cut into stud cells (square seen from above; one stud
 *      wide and 1.2 studs tall seen from the side, the real proportion of a
 *      toy brick). Each cell takes the mean colour and coverage of the footage
 *      under it. Cells under Alpha Threshold get no brick, so a cut-out
 *      character builds as a character.
 *   2. PALETTE. Each cell snaps to the nearest palette colour in OKLab (a
 *      perceptual space), optionally with ordered dithering between the two
 *      nearest. "Footage Colours" cuts its palette from the cells by k-means.
 *   3. LAYOUT. Same-coloured neighbouring cells are merged into real bricks
 *      (1x1 .. 1x4, 2x2; 1x6 / 1x8 in the wall view). The split points are
 *      chosen so seams do not line up with the row underneath, the way real
 *      builds are staggered. Greedy and seeded, so it is deterministic.
 *   4. SCHEDULE. Every brick gets a slot in the build from Build Order, ranked
 *      so bricks arrive at an even rate. Build Progress p places brick i over
 *      [start_i, start_i + Drop Duration], with start_i <= 1 - Drop Duration,
 *      so p = 0 has no bricks, p = 1 has every brick, and a placed brick stays
 *      placed for every larger p.
 *   5. DRAWING. Settled bricks are shaded per pixel from brick-local
 *      coordinates (bevelled body, seams, studs as small cylinders with a
 *      highlight crescent and a cast shadow; in the wall view, studs along the
 *      top of any brick with nothing on it). Falling and bursting bricks are
 *      rotated sprites run through the same shader with the light rotated into
 *      the brick's frame, drawn on top with drop shadows.
 *
 * The image is processed in 16-row chunks across threads; every pixel is a pure
 * function of the layout and parameters, so the result is deterministic.
 *
 * Shared with tests/brickbuild_preview.cpp. No AE calls in here.
 */

#pragma once

#include "ZTFX_Common.h"
#include <atomic>
#include <thread>

namespace ztfx {
namespace brick {

enum View      { VIEW_TOP = 1, VIEW_WALL = 2 };
enum BrickMode { BR_1X1 = 1, BR_MIXED = 2, BR_MIXED2X2 = 3 };
enum PaletteId { PAL_CLASSIC = 1, PAL_FOOTAGE = 2, PAL_PASTEL = 3, PAL_GREY = 4 };
enum Order     { ORD_BOTTOM_UP = 1, ORD_TOP_DOWN = 2, ORD_RANDOM = 3, ORD_CENTRE = 4, ORD_WIPE = 5 };
enum Plate     { PLATE_NONE = 1, PLATE_GREEN = 2, PLATE_GREY = 3, PLATE_FOOTAGE = 4 };

struct Params {
    int   view       = VIEW_TOP;
    float stud       = 24.0f;    // output px per stud
    int   bricks     = BR_MIXED2X2;
    int   palette    = PAL_CLASSIC;
    int   colours    = 12;       // Footage Colours
    float dither     = 0.0f;     // 0..1
    float alphaThr   = 0.5f;     // 0..1 cell coverage needed for a brick
    // plastic
    float lightDeg   = -45.0f;   // AE angle the light comes FROM (0 = top, clockwise)
    float studHi     = 0.7f;
    float bevel      = 0.5f;
    float gloss      = 0.5f;
    float gap        = 0.6f;
    float ao         = 0.5f;
    float wear       = 0.2f;
    // build
    float progress   = 1.0f;     // 0..1
    int   order      = ORD_BOTTOM_UP;
    float wipeDeg    = 90.0f;    // AE angle the wipe travels toward
    float dropH      = 300.0f;   // output px
    float dropDur    = 0.15f;    // fraction of progress one brick takes
    float bounce     = 0.4f;
    float fallShadow = 0.6f;
    // burst
    float burst      = 0.0f;     // 0..1
    float burstX     = -1.0f;    // output px; <0 = layer centre
    float burstY     = -1.0f;
    float force      = 1.0f;
    float spin       = 0.6f;
    float gravity    = 1.0f;
    int   plate      = PLATE_NONE;
    uint32_t seed    = 1u;
    float unit       = 1.0f;     // output px per 1 px at full resolution (downsample)
};

struct Brick {
    int x = 0, y = 0, w = 1, h = 1;   // cells
    int pal = 0;
    float rgb[3] = {0, 0, 0};
    float tint = 1.0f;                // wear brightness jitter
    uint32_t hs = 0;                  // per-brick hash seed
    float start = 0.0f;               // build start (progress units)
};

struct Layout {
    int cols = 0, rows = 0;
    float cw = 0, ch = 0;             // cell size in px
    float ox = 0, oy = 0;             // grid origin
    std::vector<int> cellBrick;       // brick id or -1
    std::vector<int> cellPal;         // palette index or -1
    std::vector<Brick> bricks;
    std::vector<float> palette;       // rgb triples, 0..1 sRGB
};

enum BrickState { ST_ABSENT = 0, ST_FALLING = 1, ST_PLACED = 2, ST_BURSTING = 3 };

struct Stats {
    int bricks = 0, placed = 0, falling = 0, bursting = 0, absent = 0;
    int paletteSize = 0;
    std::vector<uint8_t> state;       // per brick
};

// ------------------------------------------------------------ colour ----
inline float srgbToLin(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
inline void toOklab(const float rgb[3], float lab[3]) {
    const float r = srgbToLin(rgb[0]), g = srgbToLin(rgb[1]), b = srgbToLin(rgb[2]);
    const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
    const float m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
    const float s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
    lab[0] = 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s;
    lab[1] = 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s;
    lab[2] = 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s;
}

// Typical toy-brick plastic colours (public colour-chart values).
static const uint32_t kClassic[] = {
    0xF4F4F4, 0xA0A5A9, 0x6C6E68, 0x1B2A34, 0xC91A09, 0x720E0F, 0x0055BF, 0x0A3463,
    0x5A93DB, 0x9FC3E9, 0x078BC9, 0x36AEBF, 0xF2CD37, 0xFFF03A, 0xFE8A18, 0xF8BB3D,
    0x237841, 0x4B9F4A, 0xBBE90B, 0x184632, 0xA0BCAC, 0xE4CD9E, 0x958A73, 0x582A12,
    0xAA7D55, 0xD09168, 0xFCC39E, 0xA95500, 0xFC97AC, 0xC870A0, 0x923978, 0xAC78BA,
    0x3F3691, 0xE1D5ED, 0xFF698F, 0x6074A1, 0x9B9A5A, 0xDFEEA5, 0xB3D7D1, 0x008F9B,
    0x352100, 0x7C503A, 0xE6E3E0
};
static const uint32_t kPastel[] = {
    0xF4F4F4, 0xFECCCF, 0xE4ADC8, 0xE1D5ED, 0xC9CAE2, 0x9FC3E9, 0xB3D7D1, 0xADD9A8,
    0xDFEEA5, 0xFFF03A, 0xF3E1A6, 0xFCC39E, 0xF8BB3D, 0xFF9ECD, 0xA0BCAC, 0xAC78BA,
    0x6074A1, 0xA0A5A9
};
static const uint32_t kGrey[] = { 0xF4F4F4, 0xCFD0CE, 0xA0A5A9, 0x6C6E68, 0x42423E, 0x1B2A34 };

inline void loadFixed(const uint32_t* t, int n, std::vector<float>& pal) {
    pal.resize((size_t)n * 3);
    for (int i = 0; i < n; ++i) {
        pal[i * 3 + 0] = ((t[i] >> 16) & 255) / 255.0f;
        pal[i * 3 + 1] = ((t[i] >> 8) & 255) / 255.0f;
        pal[i * 3 + 2] = (t[i] & 255) / 255.0f;
    }
}

// ------------------------------------------------------------ threads ----
template <class F>
inline void parallelChunks(int n, F&& fn) {
    if (n <= 0) return;
    unsigned nt = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    if (nt <= 1 || n == 1) { for (int i = 0; i < n; ++i) fn(i); return; }
    nt = std::min<unsigned>(nt, (unsigned)n);
    std::atomic<int> next(0);
    auto work = [&]() { for (int i; (i = next.fetch_add(1)) < n;) fn(i); };
    std::vector<std::thread> pool;
    for (unsigned i = 1; i < nt; ++i) pool.emplace_back(work);
    work();
    for (auto& t : pool) t.join();
}

// --------------------------------------------------------------- SDF ----
// rounded rectangle [x0,x1]x[y0,y1], radius r; negative inside. Also gradient.
inline float sdRoundRect(float px, float py, float x0, float y0, float x1, float y1, float r,
                         float* gx = nullptr, float* gy = nullptr) {
    const float cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
    const float hx = (x1 - x0) * 0.5f - r, hy = (y1 - y0) * 0.5f - r;
    const float qx = std::fabs(px - cx) - hx, qy = std::fabs(py - cy) - hy;
    const float ax = std::max(qx, 0.0f), ay = std::max(qy, 0.0f);
    const float out = std::sqrt(ax * ax + ay * ay);
    const float d = out + std::min(std::max(qx, qy), 0.0f) - r;
    if (gx) {
        float dx, dy;
        if (out > 1e-5f) { dx = ax / out; dy = ay / out; }
        else if (qx > qy) { dx = 1; dy = 0; } else { dx = 0; dy = 1; }
        *gx = px < cx ? -dx : dx; *gy = py < cy ? -dy : dy;
    }
    return d;
}

inline float pow32(float x) { x *= x; x *= x; x *= x; x *= x; x *= x; return x; }

// ------------------------------------------------------------- shader ----
struct Shader {
    int view = VIEW_TOP;
    float s = 24, ch = 24;           // stud pitch, brick body height (wall)
    float g = 1, cr = 1, bevW = 2;   // gap, corner radius, bevel width
    float studR = 7, tilt = 2;       // stud radius, top-view stud tilt
    float studH = 4;                 // wall-view stud height
    float L[3] = {0, 0, 1};          // world light (towards light), y down
    float Hv[3] = {0, 0, 1};         // half vector
    float specFlat = 0;
    float studHi = 0.7f, gloss = 0.5f, ao = 0.5f, wear = 0.2f;
    uint32_t seed = 1;

    void init(const Params& P, float pitch, float bodyH) {
        view = P.view; s = pitch; ch = bodyH;
        g = std::max(0.7f, s * 0.04f);
        cr = std::max(0.5f, s * 0.05f);
        bevW = s * 0.12f * P.bevel;
        studR = s * 0.3f;
        tilt = s * 0.075f;
        studH = s * 0.2f;
        const float a = P.lightDeg * kPI / 180.0f;
        float lx = std::sin(a), ly = -std::cos(a), lz = 1.15f;
        const float n = std::sqrt(lx * lx + ly * ly + lz * lz);
        L[0] = lx / n; L[1] = ly / n; L[2] = lz / n;
        float hx = L[0], hy = L[1], hz = L[2] + 1.0f;
        const float hn = std::sqrt(hx * hx + hy * hy + hz * hz);
        Hv[0] = hx / hn; Hv[1] = hy / hn; Hv[2] = hz / hn;
        specFlat = pow32(Hv[2]);
        studHi = P.studHi; gloss = P.gloss; ao = P.ao; wear = P.wear; seed = P.seed;
    }
    // light (and half vector) rotated into a frame turned by angle th
    void localLight(float c, float sn, float l[3], float h[3]) const {
        l[0] = c * L[0] + sn * L[1]; l[1] = -sn * L[0] + c * L[1]; l[2] = L[2];
        h[0] = c * Hv[0] + sn * Hv[1]; h[1] = -sn * Hv[0] + c * Hv[1]; h[2] = Hv[2];
    }
    // diffuse relative to a flat face (flat = 1) and specular above flat
    inline void light(float nx, float ny, float nz, const float l[3], const float h[3],
                      float& dif, float& spec) const {
        const float inv = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz);
        nx *= inv; ny *= inv; nz *= inv;
        dif = std::max(0.0f, nx * l[0] + ny * l[1] + nz * l[2]) / l[2];
        spec = std::max(0.0f, pow32(std::max(0.0f, nx * h[0] + ny * h[1] + nz * h[2])) - specFlat);
    }

    // Top-down stud at local offset (dx, dy) from its base centre. Returns
    // true if the stud itself covers the point (shade/spec set); otherwise
    // adds its shadow / occlusion onto the surface to `shadeMul`.
    inline bool stud(float dx, float dy, float relief, const float l[3], const float h[3],
                     float& shade, float& spec, float& shadeMul) const {
        const float r = studR, t = tilt * relief;
        const float ty = dy + t;
        const float dTop2 = dx * dx + ty * ty;
        if (dTop2 < r * r) {
            const float dTop = std::sqrt(dTop2);
            const float rimW = r * 0.24f, er = r - dTop;
            float nx = 0, ny = 0;
            if (er < rimW && dTop > 1e-4f) { const float k = (1.0f - er / rimW) * 1.1f; nx = dx / dTop * k; ny = ty / dTop * k; }
            float dif, sp; light(nx, ny, 1.0f, l, h, dif, sp);
            shade = 1.0f + (dif - 1.0f) * studHi * 1.5f + 0.05f * studHi;
            spec = sp * (0.6f * gloss + 0.6f * studHi);
            return true;
        }
        // cylinder side: the band between the base circle and the raised top
        if (t > 0.0f && std::fabs(dx) < r) {
            const float yb = std::sqrt(std::max(0.0f, r * r - dx * dx));
            if (dy < yb && dy >= yb - t) {
                const float nx = clampf(dx / r, -1.0f, 1.0f);
                const float ny = std::sqrt(std::max(0.0f, 1.0f - nx * nx));
                float dif, sp; light(nx, ny, 0.35f, l, h, dif, sp);
                shade = 1.0f + (dif - 1.0f) * studHi;
                spec = sp * gloss * 0.5f;
                return true;
            }
        }
        // cast shadow of the stud on the surface, away from the light
        const float off = s * 0.16f * relief;
        const float sx = dx + l[0] / l[2] * off, sy = dy + l[1] / l[2] * off;
        const float dS = std::sqrt(sx * sx + sy * sy);
        shadeMul *= 1.0f - (1.0f - smoothstepf(r * 0.85f, r * 1.3f, dS)) * 0.32f * studHi * relief;
        const float dB = std::sqrt(dx * dx + dy * dy);
        shadeMul *= 1.0f - (1.0f - smoothstepf(r, r + s * 0.09f, dB)) * 0.22f * ao * relief;
        return false;
    }

    // Shade one brick at brick-local (lx, ly) px. Out: premultiplied rgba 0..1.
    // Returns coverage. l/h are the light/half vector in the brick's frame.
    inline float shade(const Brick& b, float lx, float ly, const float l[3], const float h[3],
                       float out[4]) const {
        const float W = b.w * s;
        const float Hb = view == VIEW_WALL ? ch : b.h * s;
        const float x0 = g * 0.5f, y0 = g * 0.5f, x1 = W - g * 0.5f, y1 = Hb - g * 0.5f;
        float gx = 0, gy = 0;
        const float d = sdRoundRect(lx, ly, x0, y0, x1, y1, cr, &gx, &gy);
        float cov = saturate(0.5f - d);
        float shadeV = 1.0f, spec = 0.0f, mul = 1.0f;
        bool done = false;

        if (view == VIEW_WALL && ly < y0 + 1.0f) {
            // studs standing on top of the brick
            const int ix = std::min(b.w - 1, std::max(0, (int)std::floor(lx / s)));
            const float scx = (ix + 0.5f) * s, r = studR;
            const float ds = sdRoundRect(lx, ly, scx - r, -studH, scx + r, y0 + 2.0f, std::max(0.5f, s * 0.04f));
            const float sc = saturate(0.5f - ds);
            if (sc > cov) {
                const float nx = clampf((lx - scx) / r, -1.0f, 1.0f);
                float ny = 0.0f;
                const float topBand = s * 0.05f;
                if (ly < -studH + topBand) ny = -0.9f * (1.0f - (ly + studH) / topBand);
                float dif, sp; light(nx, ny, std::sqrt(std::max(0.0f, 1.0f - nx * nx)) + 0.05f, l, h, dif, sp);
                shadeV = 1.0f + (dif - 1.0f) * studHi;
                spec = sp * (0.5f * gloss + 0.4f * studHi);
                const float base = smoothstepf(y0 - s * 0.06f, y0, ly);
                mul *= 1.0f - base * 0.25f * ao;
                cov = sc; done = true;
            }
        }
        if (cov <= 0.0f) return 0.0f;

        if (!done) {
            const float e = -d;
            float nx = 0, ny = 0;
            if (bevW > 0.01f && e < bevW) {
                const float k = (1.0f - std::max(0.0f, e) / bevW) * 1.25f;
                nx = gx * k; ny = gy * k;
            }
            float dif, sp; light(nx, ny, 1.0f, l, h, dif, sp);
            shadeV = dif;
            spec = sp * gloss * 1.4f;
            // soft sheen across the brick toward the light
            const float ext = std::max(W, Hb);
            const float proj = ((lx - W * 0.5f) * l[0] + (ly - Hb * 0.5f) * l[1]) / (ext * std::sqrt(l[0] * l[0] + l[1] * l[1]) + 1e-6f);
            shadeV += gloss * 0.12f * proj;
            if (view == VIEW_WALL) shadeV += gloss * 0.06f * (0.5f - ly / Hb);
            // occlusion in toward the seams
            mul *= 1.0f - ao * 0.2f * (1.0f - smoothstepf(0.0f, s * 0.16f, e));
            if (view == VIEW_TOP) {
                const int ix = std::min(b.w - 1, std::max(0, (int)std::floor(lx / s)));
                const int iy = std::min(b.h - 1, std::max(0, (int)std::floor(ly / s)));
                float ss, ssp;
                if (stud(lx - (ix + 0.5f) * s, ly - (iy + 0.5f) * s, 1.0f, l, h, ss, ssp, mul)) {
                    shadeV = ss; spec = ssp;
                }
            }
        }
        float tint = b.tint, scuff = 0.0f;
        if (wear > 0.0f) {
            const float u = lx / s, v = ly / s;
            const float n1 = vnoise2(u * 7.0f + (b.hs & 255), v * 1.6f, seed ^ b.hs);
            const float n2 = vnoise2(u * 2.2f, v * 9.0f + ((b.hs >> 8) & 255), seed + b.hs * 3u);
            scuff = wear * 0.10f * (smoothstepf(0.80f, 0.97f, n1) + smoothstepf(0.84f, 0.98f, n2));
            tint *= 1.0f - wear * 0.05f * vnoise2(u * 1.3f, v * 1.3f, b.hs);
        }
        const float k = shadeV * mul * tint;
        for (int c = 0; c < 3; ++c) out[c] = (b.rgb[c] * k + spec + scuff) * cov;
        out[3] = cov;
        return cov;
    }
};

// ------------------------------------------------------------- layout ----
inline void sampleCells(const Img& src, Layout& Lt, std::vector<float>& cellRgb, std::vector<float>& cellCov) {
    const int n = Lt.cols * Lt.rows;
    cellRgb.assign((size_t)n * 3, 0.0f); cellCov.assign((size_t)n, 0.0f);
    if (!src.base || src.w <= 0 || src.h <= 0) return;
    parallelChunks(Lt.rows, [&](int cy) {
        const int ya = std::max(0, (int)std::floor(Lt.oy + cy * Lt.ch + 0.5f));
        const int yb = std::min(src.h, (int)std::floor(Lt.oy + (cy + 1) * Lt.ch + 0.5f));
        for (int cx = 0; cx < Lt.cols; ++cx) {
            const int xa = std::max(0, (int)std::floor(Lt.ox + cx * Lt.cw + 0.5f));
            const int xb = std::min(src.w, (int)std::floor(Lt.ox + (cx + 1) * Lt.cw + 0.5f));
            double sa = 0, sr = 0, sg = 0, sb = 0; int cnt = 0;
            for (int y = ya; y < yb; ++y) {
                const PF_Pixel* p = src.row(y);
                for (int x = xa; x < xb; ++x) {
                    const float a = p[x].alpha;
                    sa += a; sr += p[x].red * a; sg += p[x].green * a; sb += p[x].blue * a; ++cnt;
                }
            }
            const int id = cy * Lt.cols + cx;
            if (cnt > 0 && sa > 0) {
                cellCov[id] = (float)(sa / (255.0 * cnt));
                cellRgb[id * 3 + 0] = (float)(sr / sa / 255.0);
                cellRgb[id * 3 + 1] = (float)(sg / sa / 255.0);
                cellRgb[id * 3 + 2] = (float)(sb / sa / 255.0);
            }
        }
    });
}

// k-means in OKLab over the occupied cells, deterministic start by luma quantiles
inline void footagePalette(const std::vector<float>& rgb, const std::vector<uint8_t>& used, int k,
                           std::vector<float>& pal) {
    std::vector<int> ids;
    for (size_t i = 0; i < used.size(); ++i) if (used[i]) ids.push_back((int)i);
    pal.clear();
    if (ids.empty()) { loadFixed(kGrey, 1, pal); return; }
    k = std::max(2, std::min(64, k));
    std::vector<float> lab(ids.size() * 3);
    for (size_t i = 0; i < ids.size(); ++i) toOklab(&rgb[(size_t)ids[i] * 3], &lab[i * 3]);
    std::vector<int> ord(ids.size());
    for (size_t i = 0; i < ord.size(); ++i) ord[i] = (int)i;
    std::stable_sort(ord.begin(), ord.end(), [&](int a, int b) { return lab[a * 3] < lab[b * 3]; });
    k = std::min<int>(k, (int)ids.size());
    std::vector<float> C((size_t)k * 3), S((size_t)k * 4);
    for (int j = 0; j < k; ++j) {
        const int pick = ord[(size_t)((j + 0.5) * ord.size() / k)];
        for (int c = 0; c < 3; ++c) C[j * 3 + c] = lab[pick * 3 + c];
    }
    std::vector<int> asg(ids.size(), 0);
    std::vector<float> rgbSum((size_t)k * 3);
    for (int it = 0; it < 10; ++it) {
        std::fill(S.begin(), S.end(), 0.0f);
        for (size_t i = 0; i < ids.size(); ++i) {
            float best = 1e9f; int bj = 0;
            for (int j = 0; j < k; ++j) {
                const float a = lab[i * 3] - C[j * 3], b = lab[i * 3 + 1] - C[j * 3 + 1], c = lab[i * 3 + 2] - C[j * 3 + 2];
                const float dd = a * a + b * b + c * c;
                if (dd < best) { best = dd; bj = j; }
            }
            asg[i] = bj;
            for (int c = 0; c < 3; ++c) S[bj * 4 + c] += lab[i * 3 + c];
            S[bj * 4 + 3] += 1.0f;
        }
        for (int j = 0; j < k; ++j) if (S[j * 4 + 3] > 0) for (int c = 0; c < 3; ++c) C[j * 3 + c] = S[j * 4 + c] / S[j * 4 + 3];
    }
    // palette colour = mean sRGB of its members
    std::fill(rgbSum.begin(), rgbSum.end(), 0.0f);
    std::vector<float> cnt((size_t)k, 0.0f);
    for (size_t i = 0; i < ids.size(); ++i) { const int j = asg[i]; cnt[j] += 1; for (int c = 0; c < 3; ++c) rgbSum[j * 3 + c] += rgb[(size_t)ids[i] * 3 + c]; }
    for (int j = 0; j < k; ++j) if (cnt[j] > 0) for (int c = 0; c < 3; ++c) pal.push_back(std::round(rgbSum[j * 3 + c] / cnt[j] * 255.0f) / 255.0f);
}

inline Layout buildLayout(const Img& src, int W, int H, const Params& P) {
    Layout Lt;
    const float s = std::max(3.0f, P.stud);
    Lt.cw = s;
    Lt.ch = P.view == VIEW_WALL ? std::max(3.0f, std::round(s * 1.2f)) : s;
    Lt.cols = std::max(1, (int)std::ceil(W / Lt.cw));
    Lt.rows = std::max(1, (int)std::ceil(H / Lt.ch));
    Lt.ox = (W - Lt.cols * Lt.cw) * 0.5f;
    Lt.oy = (H - Lt.rows * Lt.ch) * 0.5f;
    const int n = Lt.cols * Lt.rows;
    std::vector<float> rgb, cov;
    sampleCells(src, Lt, rgb, cov);
    // toy plastic is saturated: a small saturation lift before matching
    for (int i = 0; i < n; ++i) {
        float* c = &rgb[(size_t)i * 3];
        const float m = (c[0] + c[1] + c[2]) / 3.0f;
        for (int k = 0; k < 3; ++k) c[k] = saturate(m + (c[k] - m) * 1.15f);
    }
    std::vector<uint8_t> used((size_t)n);
    for (int i = 0; i < n; ++i) used[i] = cov[i] > 1e-4f && cov[i] >= P.alphaThr;

    switch (P.palette) {
        case PAL_FOOTAGE: footagePalette(rgb, used, P.colours, Lt.palette); break;
        case PAL_PASTEL:  loadFixed(kPastel, (int)(sizeof(kPastel) / 4), Lt.palette); break;
        case PAL_GREY:    loadFixed(kGrey, (int)(sizeof(kGrey) / 4), Lt.palette); break;
        default:          loadFixed(kClassic, (int)(sizeof(kClassic) / 4), Lt.palette); break;
    }
    const int np = (int)Lt.palette.size() / 3;
    std::vector<float> plab((size_t)np * 3);
    for (int j = 0; j < np; ++j) toOklab(&Lt.palette[(size_t)j * 3], &plab[(size_t)j * 3]);
    static const int bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    Lt.cellPal.assign((size_t)n, -1);
    for (int i = 0; i < n; ++i) {
        if (!used[i]) continue;
        float lab[3]; toOklab(&rgb[(size_t)i * 3], lab);
        float b1 = 1e9f, b2 = 1e9f; int j1 = 0, j2 = 0;
        for (int j = 0; j < np; ++j) {
            const float a = lab[0] - plab[j * 3], bb = lab[1] - plab[j * 3 + 1], c = lab[2] - plab[j * 3 + 2];
            const float dd = a * a * 1.3f + bb * bb + c * c;   // lightness weighted a little up
            if (dd < b1) { b2 = b1; j2 = j1; b1 = dd; j1 = j; } else if (dd < b2) { b2 = dd; j2 = j; }
        }
        int pick = j1;
        if (P.dither > 0.0f && np > 1) {
            float e[3], q[3], den = 0, num = 0;
            for (int c = 0; c < 3; ++c) { e[c] = plab[j2 * 3 + c] - plab[j1 * 3 + c]; q[c] = lab[c] - plab[j1 * 3 + c]; den += e[c] * e[c]; num += e[c] * q[c]; }
            const float t = den > 0 ? saturate(num / den) : 0.0f;
            const int cx = i % Lt.cols, cy = i / Lt.cols;
            const float thr = (bayer[(cy & 3) * 4 + (cx & 3)] + 0.5f) / 16.0f;
            if (thr < t * P.dither) pick = j2;
        }
        Lt.cellPal[i] = pick;
    }

    // ---- merge cells into bricks
    Lt.cellBrick.assign((size_t)n, -1);
    auto pal = [&](int x, int y) { return (x < 0 || y < 0 || x >= Lt.cols || y >= Lt.rows) ? -2 : Lt.cellPal[(size_t)y * Lt.cols + x]; };
    auto free_ = [&](int x, int y, int p) { return pal(x, y) == p && p >= 0 && Lt.cellBrick[(size_t)y * Lt.cols + x] < 0; };
    auto add = [&](int x, int y, int w, int h) {
        Brick b; b.x = x; b.y = y; b.w = w; b.h = h; b.pal = pal(x, y);
        const int id = (int)Lt.bricks.size();
        for (int yy = y; yy < y + h; ++yy) for (int xx = x; xx < x + w; ++xx) Lt.cellBrick[(size_t)yy * Lt.cols + xx] = id;
        Lt.bricks.push_back(b);
    };
    const uint32_t sd = P.seed * 2654435761u;
    const bool wall = P.view == VIEW_WALL;
    if (P.bricks == BR_1X1) {
        for (int y = 0; y < Lt.rows; ++y) for (int x = 0; x < Lt.cols; ++x) if (pal(x, y) >= 0) add(x, y, 1, 1);
    } else {
        if (!wall && P.bricks == BR_MIXED2X2) {
            for (int y = 0; y + 1 < Lt.rows; ++y) for (int x = 0; x + 1 < Lt.cols; ++x) {
                const int p = pal(x, y);
                if (p < 0 || !free_(x, y, p) || !free_(x + 1, y, p) || !free_(x, y + 1, p) || !free_(x + 1, y + 1, p)) continue;
                if (hash2((uint32_t)(x * 73856093) ^ (uint32_t)(y * 19349663), sd + 11u) < 0.55f) add(x, y, 2, 2);
            }
        }
        static const int lensTop[] = { 4, 3, 2, 1 };
        static const int lensWall[] = { 8, 6, 4, 3, 2, 1 };
        const int* lens = (wall && P.bricks == BR_MIXED2X2) ? lensWall : lensTop;
        const int nl = (wall && P.bricks == BR_MIXED2X2) ? 6 : 4;
        // wall: build bottom up so each row staggers against the one it sits on
        for (int yi = 0; yi < Lt.rows; ++yi) {
            const int y = wall ? Lt.rows - 1 - yi : yi;
            const int yref = wall ? y + 1 : y - 1;
            auto seamRef = [&](int x) {
                if (yref < 0 || yref >= Lt.rows || x <= 0 || x >= Lt.cols) return false;
                const int a = Lt.cellBrick[(size_t)yref * Lt.cols + x - 1], b = Lt.cellBrick[(size_t)yref * Lt.cols + x];
                return a >= 0 && b >= 0 && a != b;
            };
            for (int x = 0; x < Lt.cols;) {
                const int p = pal(x, y);
                if (!free_(x, y, p)) { ++x; continue; }
                const float hv = hash2((uint32_t)(x * 2246822519u) ^ (uint32_t)(y * 3266489917u), sd);
                // top view: some bricks run vertically
                if (!wall && hv < 0.28f) {
                    int r = 1; while (r < 4 && free_(x, y + r, p)) ++r;
                    if (r >= 2) { if (r == 3 && hv < 0.14f) r = 2; add(x, y, 1, r); ++x; continue; }
                }
                int full = 1; while (x + full < Lt.cols && free_(x + full, y, p)) ++full;
                const int run = std::min(full, 8);
                int L = 1; bool found = false;
                const bool skipLongest = hash2((uint32_t)x * 7919u + (uint32_t)y, sd + 5u) < 0.3f;
                bool skipped = false;
                for (int i = 0; i < nl && !found; ++i) {
                    const int c = lens[i];
                    if (c > run) continue;
                    if (skipLongest && !skipped && c > 1 && c < run) { skipped = true; continue; }
                    if (c == full || !seamRef(x + c)) { L = c; found = true; }
                }
                if (!found) { for (int i = 0; i < nl; ++i) if (lens[i] <= run) { L = lens[i]; break; } }
                add(x, y, L, 1);
                x += L;
            }
        }
    }

    // ---- per brick colour, wear, schedule
    const int nb = (int)Lt.bricks.size();
    std::vector<float> key((size_t)nb);
    const float W2 = W * 0.5f, H2 = H * 0.5f, diag = std::sqrt((float)W * W + (float)H * H) + 1.0f;
    const float wa = P.wipeDeg * kPI / 180.0f, wdx = std::sin(wa), wdy = -std::cos(wa);
    for (int i = 0; i < nb; ++i) {
        Brick& b = Lt.bricks[i];
        for (int c = 0; c < 3; ++c) b.rgb[c] = Lt.palette[(size_t)b.pal * 3 + c];
        b.hs = (uint32_t)(b.y * Lt.cols + b.x) * 747796405u + P.seed * 2891336453u + 1u;
        b.tint = 1.0f + P.wear * 0.10f * (hash1(b.hs) - 0.5f);
        const float j = hash1(b.hs ^ 0x9E3779B9u);
        const float cx = Lt.ox + (b.x + b.w * 0.5f) * Lt.cw, cy = Lt.oy + (b.y + b.h * 0.5f) * Lt.ch;
        const int yBottom = b.y + b.h - 1;
        switch (P.order) {
            case ORD_TOP_DOWN:  key[i] = (float)b.y + 0.55f * (b.x / (float)Lt.cols) + 0.45f * j; break;
            case ORD_RANDOM:    key[i] = j; break;
            case ORD_CENTRE:    key[i] = std::sqrt((cx - W2) * (cx - W2) + (cy - H2) * (cy - H2)) / diag + 0.06f * j; break;
            case ORD_WIPE:      key[i] = (cx * wdx + cy * wdy) / diag + 0.05f * j; break;
            default:            key[i] = (float)(Lt.rows - 1 - yBottom) + 0.55f * (b.x / (float)Lt.cols) + 0.45f * j; break;
        }
    }
    std::vector<int> ord((size_t)nb);
    for (int i = 0; i < nb; ++i) ord[i] = i;
    std::stable_sort(ord.begin(), ord.end(), [&](int a, int b) { return key[a] < key[b]; });
    const float dur = clampf(P.dropDur, 0.01f, 1.0f);
    for (int r = 0; r < nb; ++r) Lt.bricks[ord[r]].start = (nb > 1 ? (float)r / (float)(nb - 1) : 0.0f) * (1.0f - dur);
    return Lt;
}

// ------------------------------------------------------------- motion ----
// height fraction (1 = drop height, 0 = landed) over the brick's own fall f in [0,1]
inline float dropHeight(float f, float bounce) {
    f = saturate(f);
    const float tf = 0.62f + 0.38f * (1.0f - bounce);
    if (f < tf) { const float u = f / tf; return 1.0f - u * u; }
    if (bounce <= 0.0f) return 0.0f;
    const float rem = 1.0f - tf, u = (f - tf) / rem;
    if (u < 0.66f) { const float v = u / 0.66f; return bounce * 0.16f * 4.0f * v * (1.0f - v); }
    const float v = (u - 0.66f) / 0.34f; return bounce * 0.045f * 4.0f * v * (1.0f - v);
}

struct Sprite {
    int id = 0;
    float cx = 0, cy = 0;     // centre, output px
    float k = 1;              // scale
    float c = 1, s = 0;       // rotation cos/sin
    float alpha = 1;
    float shOff = 0, shA = 0; // attached drop shadow offset / strength
    float order = 0;
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;  // bbox incl. shadow
};
struct Landing {             // shadow cast where a falling brick will land
    float x0, y0, x1, y1, blur, a;
};

// ------------------------------------------------------------- render ----
inline Stats render(const Img& src, const Img& dst, const Params& P, const Layout& Lt) {
    Stats st;
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0 || !dst.base) return st;
    const float s = Lt.cw;
    const bool wall = P.view == VIEW_WALL;
    Shader S; S.init(P, s, Lt.ch);
    const int nb = (int)Lt.bricks.size();
    st.bricks = nb; st.paletteSize = (int)Lt.palette.size() / 3;
    st.state.assign((size_t)nb, ST_ABSENT);

    const float dur = clampf(P.dropDur, 0.01f, 1.0f);
    const float diag = std::sqrt((float)W * W + (float)H * H) + 1.0f;
    const float bcx = P.burstX >= 0 ? P.burstX : W * 0.5f, bcy = P.burstY >= 0 ? P.burstY : H * 0.5f;
    std::vector<uint8_t> isStatic((size_t)nb, 0);
    std::vector<Sprite> sprites; std::vector<Landing> lands;
    const float bodyH = wall ? Lt.ch : 0.0f;
    const float u = P.unit > 0 ? P.unit : 1.0f;

    for (int i = 0; i < nb; ++i) {
        const Brick& b = Lt.bricks[i];
        float f = (P.progress - b.start) / dur;
        if (P.progress >= 1.0f) f = std::max(f, 1.0f);   // complete means complete
        if (f <= 0.0f || P.progress <= 0.0f) { st.state[i] = ST_ABSENT; ++st.absent; continue; }
        const float bw = b.w * s, bh = wall ? bodyH : b.h * s;
        const float x0 = Lt.ox + b.x * Lt.cw, y0 = Lt.oy + b.y * Lt.ch;
        float cx = x0 + bw * 0.5f, cy = y0 + bh * 0.5f;
        // burst
        const float dX = cx - bcx, dY = cy - bcy, dist = std::sqrt(dX * dX + dY * dY);
        const float delay = 0.35f * saturate(dist / (diag * 0.6f));
        const float tb = P.burst > 0.0f ? saturate((P.burst - delay) / (1.0f - 0.35f)) : 0.0f;
        const bool falling = f < 1.0f;
        if (!falling && tb <= 0.0f) { st.state[i] = ST_PLACED; ++st.placed; isStatic[i] = 1; continue; }

        Sprite sp; sp.id = i;
        float alpha = 1.0f, z = 0.0f, k = 1.0f, ang = 0.0f;
        if (falling) {
            st.state[i] = ST_FALLING; ++st.falling;
            const float hgt = dropHeight(f, P.bounce);
            z = hgt;
            cy -= hgt * P.dropH;
            if (!wall) k = 1.0f + 0.35f * hgt;
            alpha = smoothstepf(0.0f, 0.12f, f);
            // landing shadow
            if (P.fallShadow > 0.0f) {
                const float off = s * 0.12f + hgt * P.dropH * 0.18f;
                const float ox = -S.L[0] / S.L[2] * off, oy = -S.L[1] / S.L[2] * off;
                Landing ld; ld.x0 = x0 + ox; ld.y0 = y0 + oy; ld.x1 = x0 + bw + ox; ld.y1 = y0 + bh + oy;
                // far up: faint and soft; it darkens and tightens as the brick comes down
                const float nearG = (1.0f - hgt) * (1.0f - hgt);
                ld.blur = s * 0.08f + hgt * s * 0.45f;
                ld.a = P.fallShadow * (0.04f + 0.5f * nearG) * alpha;
                lands.push_back(ld);
            }
            sp.order = 1.0f - hgt;
        }
        if (tb > 0.0f) {
            if (!falling) { st.state[i] = ST_BURSTING; ++st.bursting; }
            const float T = tb * 1.3f;
            float dx = dX, dy = dY;
            if (dist < 1e-3f) { const float a = hash1(b.hs + 3u) * 2.0f * kPI; dx = std::cos(a); dy = std::sin(a); }
            const float dn = std::sqrt(dx * dx + dy * dy); dx /= dn; dy /= dn;
            const float near = 1.0f - saturate(dist / (diag * 0.6f));
            const float sp0 = P.force * u * 900.0f * (0.45f + 0.9f * hash1(b.hs + 7u)) * (0.35f + 0.65f * near);
            const float vx = dx * sp0, vy = dy * sp0 - P.force * u * 380.0f * hash1(b.hs + 9u);
            cx += vx * T; cy += vy * T + 0.5f * P.gravity * u * 2600.0f * T * T;
            ang = P.spin * (hash1(b.hs + 13u) - 0.5f) * 2.0f * 3.5f * kPI * T;
            if (!wall) k *= 1.0f + 0.55f * T * hash1(b.hs + 17u);
            z = std::max(z, 0.25f + T);
            alpha *= 1.0f - smoothstepf(0.6f, 1.0f, tb);
            sp.order = 2.0f + tb;
        }
        if (alpha <= 0.002f) continue;
        sp.cx = cx; sp.cy = cy; sp.k = k; sp.c = std::cos(ang); sp.s = std::sin(ang); sp.alpha = alpha;
        sp.shOff = s * 0.10f + z * s * 0.5f;
        sp.shA = (falling && tb <= 0.0f) ? 0.0f : std::max(0.15f, P.fallShadow) * 0.45f * (1.0f - smoothstepf(0.0f, 1.6f, z));
        // bbox of the rotated, scaled brick (studs included) plus shadow
        const float top = wall ? S.studH : 0.0f;
        const float hx = bw * 0.5f * k, hy0 = (bh * 0.5f + top) * k, hy1 = bh * 0.5f * k;
        const float ac = std::fabs(sp.c), as = std::fabs(sp.s);
        const float hyM = std::max(hy0, hy1);
        const float ex = hx * ac + hyM * as + 2.0f, ey = hx * as + hyM * ac + 2.0f;
        const float shx = -S.L[0] / S.L[2] * sp.shOff, shy = -S.L[1] / S.L[2] * sp.shOff;
        const float pad = sp.shA > 0 ? s * 0.25f : 0.0f;
        sp.bx0 = cx - ex + std::min(0.0f, shx) - pad; sp.bx1 = cx + ex + std::max(0.0f, shx) + pad;
        sp.by0 = cy - ey + std::min(0.0f, shy) - pad; sp.by1 = cy + ey + std::max(0.0f, shy) + pad;
        sprites.push_back(sp);
    }
    std::stable_sort(sprites.begin(), sprites.end(), [](const Sprite& a, const Sprite& b) { return a.order < b.order; });

    // static occupancy per cell
    const int cols = Lt.cols, rows = Lt.rows;
    auto cellStatic = [&](int cx, int cy) -> int {
        if (cx < 0 || cy < 0 || cx >= cols || cy >= rows) return -1;
        const int id = Lt.cellBrick[(size_t)cy * cols + cx];
        return (id >= 0 && isStatic[id]) ? id : -1;
    };
    // plate colour
    float plate[3] = {0, 0, 0};
    if (P.plate == PLATE_GREEN) { plate[0] = 0x3A / 255.0f; plate[1] = 0x8A / 255.0f; plate[2] = 0x45 / 255.0f; }
    if (P.plate == PLATE_GREY)  { plate[0] = 0xA0 / 255.0f; plate[1] = 0xA5 / 255.0f; plate[2] = 0xA9 / 255.0f; }
    const bool studPlate = P.plate == PLATE_GREEN || P.plate == PLATE_GREY;
    const float l0[3] = { S.L[0], S.L[1], S.L[2] }, h0[3] = { S.Hv[0], S.Hv[1], S.Hv[2] };
    const float shDirX = S.L[0] / std::sqrt(S.L[0] * S.L[0] + S.L[1] * S.L[1] + 1e-9f);
    const float shDirY = S.L[1] / std::sqrt(S.L[0] * S.L[0] + S.L[1] * S.L[1] + 1e-9f);
    const float castStr = 0.18f + 0.5f * P.ao;

    auto over = [](float* d, const float* sp) { const float ia = 1.0f - sp[3]; for (int c = 0; c < 4; ++c) d[c] = sp[c] + d[c] * ia; };
    auto darken = [](float* d, float a) { const float ia = 1.0f - a; d[0] *= ia; d[1] *= ia; d[2] *= ia; d[3] = a + d[3] * ia; };

    const int CH = 16;
    const int nChunks = (H + CH - 1) / CH;
    parallelChunks(nChunks, [&](int ci) {
        const int ya = ci * CH, yb = std::min(H, ya + CH);
        std::vector<float> buf((size_t)(yb - ya) * W * 4);
        // ---- static pass
        for (int y = ya; y < yb; ++y) {
            const float py = y + 0.5f;
            const int cy = (int)std::floor((py - Lt.oy) / Lt.ch);
            for (int x = 0; x < W; ++x) {
                float* o = &buf[((size_t)(y - ya) * W + x) * 4];
                const float px = x + 0.5f;
                const int cx = (int)std::floor((px - Lt.ox) / Lt.cw);
                // baseplate
                float bp[4] = {0, 0, 0, 0};
                if (P.plate == PLATE_FOOTAGE) {
                    if (src.base && x < src.w && y < src.h) { const PF_Pixel* q = src.px(x, y); const float a = q->alpha / 255.0f;
                        bp[0] = q->red / 255.0f * a; bp[1] = q->green / 255.0f * a; bp[2] = q->blue / 255.0f * a; bp[3] = a; }
                } else if (studPlate) {
                    const float gx = (px - Lt.ox) / s, gy = (py - Lt.oy) / s;
                    const float dx = (gx - std::floor(gx) - 0.5f) * s, dy = (gy - std::floor(gy) - 0.5f) * s;
                    float sh = 1, spc = 0, mul = 1;
                    if (S.stud(dx, dy, 0.6f, l0, h0, sh, spc, mul)) mul = sh;
                    for (int c = 0; c < 3; ++c) bp[c] = plate[c] * mul + spc * 0.7f;
                    bp[3] = 1.0f;
                }
                const int id = cellStatic(cx, cy);
                // cast shadow from settled bricks onto the plate
                auto castShadow = [&](float* d) {
                    int occ = 0;
                    for (int k = 1; k <= 4; ++k) {
                        const float qx = px + shDirX * s * 0.11f * k, qy = py + shDirY * s * 0.11f * k;
                        const int qc = cellStatic((int)std::floor((qx - Lt.ox) / Lt.cw), (int)std::floor((qy - Lt.oy) / Lt.ch));
                        if (qc >= 0) ++occ;
                    }
                    if (occ) darken(d, castStr * occ / 4.0f);
                };
                if (id >= 0) {
                    const Brick& b = Lt.bricks[id];
                    const float lx = px - (Lt.ox + b.x * Lt.cw), ly = py - (Lt.oy + b.y * Lt.ch);
                    float col[4];
                    const float cv = S.shade(b, lx, ly, l0, h0, col);
                    for (int c = 0; c < 4; ++c) o[c] = bp[c];
                    if (cv < 1.0f) {
                        castShadow(o);
                        // the seam: deep and dark between bricks
                        darken(o, P.gap * 0.85f);
                    }
                    if (cv > 0.0f) over(o, col);
                } else {
                    for (int c = 0; c < 4; ++c) o[c] = bp[c];
                    castShadow(o);
                    // wall view: studs of the settled brick below stick up into this cell
                    if (wall) {
                        const int below = cellStatic(cx, cy + 1);
                        if (below >= 0) {
                            const Brick& b = Lt.bricks[below];
                            const float lx = px - (Lt.ox + b.x * Lt.cw), ly = py - (Lt.oy + b.y * Lt.ch);
                            if (ly > -S.studH - 1.0f) { float col[4]; if (S.shade(b, lx, ly, l0, h0, col) > 0.0f) over(o, col); }
                        }
                    }
                }
            }
        }
        // ---- landing shadows of falling bricks
        for (const Landing& ld : lands) {
            const int ry0 = std::max(ya, (int)std::floor(ld.y0 - ld.blur)), ry1 = std::min(yb, (int)std::ceil(ld.y1 + ld.blur) + 1);
            if (ry0 >= ry1) continue;
            const int rx0 = std::max(0, (int)std::floor(ld.x0 - ld.blur)), rx1 = std::min(W, (int)std::ceil(ld.x1 + ld.blur) + 1);
            for (int y = ry0; y < ry1; ++y) for (int x = rx0; x < rx1; ++x) {
                const float d = sdRoundRect(x + 0.5f, y + 0.5f, ld.x0, ld.y0, ld.x1, ld.y1, std::max(1.0f, s * 0.08f));
                const float a = ld.a * (1.0f - smoothstepf(-ld.blur, ld.blur, d));
                if (a > 0.001f) darken(&buf[((size_t)(y - ya) * W + x) * 4], a);
            }
        }
        // ---- sprites
        for (const Sprite& sp : sprites) {
            const int ry0 = std::max(ya, (int)std::floor(sp.by0)), ry1 = std::min(yb, (int)std::ceil(sp.by1) + 1);
            if (ry0 >= ry1) continue;
            const int rx0 = std::max(0, (int)std::floor(sp.bx0)), rx1 = std::min(W, (int)std::ceil(sp.bx1) + 1);
            if (rx0 >= rx1) continue;
            const Brick& b = Lt.bricks[sp.id];
            const float bw = b.w * s, bh = wall ? Lt.ch : b.h * s;
            float ll[3], hh[3]; S.localLight(sp.c, sp.s, ll, hh);
            const float ik = 1.0f / sp.k;
            const float shx = -S.L[0] / S.L[2] * sp.shOff, shy = -S.L[1] / S.L[2] * sp.shOff;
            const float blur = s * 0.12f + sp.shOff * 0.3f;
            for (int y = ry0; y < ry1; ++y) for (int x = rx0; x < rx1; ++x) {
                float* o = &buf[((size_t)(y - ya) * W + x) * 4];
                if (sp.shA > 0.0f) {
                    const float qx = x + 0.5f - sp.cx - shx, qy = y + 0.5f - sp.cy - shy;
                    const float lx = (sp.c * qx + sp.s * qy) * ik, ly = (-sp.s * qx + sp.c * qy) * ik;
                    const float d = sdRoundRect(lx, ly, -bw * 0.5f, -bh * 0.5f, bw * 0.5f, bh * 0.5f, s * 0.1f);
                    const float a = sp.shA * sp.alpha * (1.0f - smoothstepf(-blur, blur, d * sp.k));
                    if (a > 0.001f) darken(o, a);
                }
                const float qx = x + 0.5f - sp.cx, qy = y + 0.5f - sp.cy;
                const float lx = (sp.c * qx + sp.s * qy) * ik + bw * 0.5f, ly = (-sp.s * qx + sp.c * qy) * ik + bh * 0.5f;
                if (lx < -1 || ly < -S.studH - 1 || lx > bw + 1 || ly > bh + 1) continue;
                float col[4];
                if (S.shade(b, lx, ly, ll, hh, col) > 0.0f) {
                    for (int c = 0; c < 4; ++c) col[c] *= sp.alpha;
                    over(o, col);
                }
            }
        }
        // ---- out
        for (int y = ya; y < yb; ++y) {
            PF_Pixel* d = dst.row(y);
            const float* r = &buf[(size_t)(y - ya) * W * 4];
            for (int x = 0; x < W; ++x) {
                const float a = saturate(r[x * 4 + 3]);
                PF_Pixel& p = d[x];
                p.alpha = to8(a);
                if (a > 1e-5f) {
                    p.red = to8(r[x * 4 + 0] / a); p.green = to8(r[x * 4 + 1] / a); p.blue = to8(r[x * 4 + 2] / a);
                } else { p.red = p.green = p.blue = 0; }
            }
        }
    });
    return st;
}

} // namespace brick
} // namespace ztfx
