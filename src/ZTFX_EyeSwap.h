/*
 * ZTFX_EyeSwap.h - replace the eyes in a shot with a designed eye from a
 * library of about 100 pre-rigged eyes (anime, manga, cartoon, stylized,
 * realistic human).
 *
 * Every design is data (ZTFX_EyeSwapDesigns.inc, generated from
 * eyeswap/designs.json by eyeswap/gen_eyes.py): lid shape, iris colours and
 * pattern, pupil shape, highlight layout, lashes and a render style. The same
 * renderer draws all of them, so every eye is rigged the same way: it looks
 * around, blinks, dilates and follows the head.
 *
 * The eye is a real eyeball, not a flat sticker:
 *   - a sphere behind the lids; the iris is a disc on it, so a look to the
 *     side foreshortens it;
 *   - a cornea that refracts the iris (Snell, n = 1.336), so the iris
 *     magnifies and shifts against the limbus as the eye turns;
 *   - reflections of the plate itself on the wet surface (a blurred mirror
 *     of the frame, Fresnel weighted) and a specular hot spot from the key
 *     light, so the eye picks up the shot's own light and colour.
 *
 * Placement: two eye centres (keyframe them, pick-whip them to an AE track,
 * or let the built-in tracker follow them from a reference frame). Cover
 * Original paints over the actor's own eye with skin rebuilt from a ring
 * around it, so a smaller design leaves no trace of the old eye.
 *
 * Deterministic: motion is closed-form in time; the tracker re-runs from the
 * reference frame and caches its path per effect instance.
 */
#pragma once

#include "ZTFX_Common.h"
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>

namespace ztfx {
namespace eyesw {

enum Family { FA_ANIME = 0, FA_MANGA, FA_CARTOON, FA_STYLIZED, FA_REAL };
enum Gradient { GR_VERTICAL = 0, GR_RADIAL, GR_FLAT };
enum Pattern { PA_FIBRES = 0, PA_RINGS, PA_SPIRAL, PA_STARBURST, PA_FACETS, PA_GALAXY, PA_DOTS, PA_SEGMENTS, PA_NONE, PA_REAL,
               PA_TOMOE, PA_PINWHEEL, PA_SIGIL };
enum PupilShape { PU_ROUND = 0, PU_SLIT, PU_BAR, PU_STAR, PU_HEART, PU_CROSS, PU_DIAMOND, PU_FLOWER, PU_RING, PU_CROSSHAIR, PU_SPIRAL, PU_NONE };
enum HlType { HL_OVAL = 0, HL_DOT, HL_STAR4, HL_STAR6, HL_WINDOW, HL_CRESCENT, HL_HEART, HL_STREAK };
enum RStyle { RS_CEL = 0, RS_SOFT, RS_INK, RS_REAL };

struct Highlight { int type; float x, y, w, h, rot, op; };

struct Design {
    const char* name; int family;
    // shape
    float openH, tilt, upperArc, lowerArc, droop, sharp;
    // iris
    float irSize, irTall;
    float colTop[3], colMid[3], colBot[3];
    int gradient, pattern; float patCount, patStrength;
    float ringCol[3];
    float limbal; float limbalCol[3];
    float collarette, crypts, glow; float glowCol[3];
    // pupil
    int pupShape; float pupSize; float pupCol[3]; float pupOutline;
    // sclera
    float sclCol[3]; float sclShadow;
    // highlights
    int nHl; Highlight hl[5];
    // lashes
    float lashWeight; int lashCount; float lashLen, lashLower, crease; float lashCol[3];
    // render
    int style; float tone, outline;
};

#include "ZTFX_EyeSwapDesigns.inc"   // kDesigns[], kNumDesigns
inline int numDesigns() { return (int)(sizeof(kDesigns) / sizeof(kDesigns[0])); }

enum Eyes { EY_ONE = 1, EY_TWO, EY_NUM = EY_TWO };
enum Track { TR_OFF = 1, TR_REF, TR_NUM = TR_REF };
enum Look { LK_STILL = 1, LK_GLANCE, LK_POINT, LK_NUM = LK_POINT };
enum Output { OU_OVER = 1, OU_EYE_ONLY, OU_TRACKER, OU_NUM = OU_TRACKER };

struct Params {
    int design = 1;                 // 1-based
    float hueShift = 0;             // degrees
    float irisScale = 1, pupilScale = 1, highlights = 1, lashScale = 1;
    int eyes = EY_TWO;
    float e1x = 0, e1y = 0, e2x = 0, e2y = 0;   // eye centres (buffer px)
    float width = 180;              // eye width (buffer px)
    float eye2Size = 1;
    float tilt = 0;                 // degrees, head roll
    float open = 1;                 // openness
    bool  mirror = true;
    int   lookMode = LK_GLANCE;
    float lookX = 0, lookY = 0;     // look target (buffer px)
    float range = 0.6f, glanceRate = 1;
    bool  autoBlink = true; float blinkEvery = 3.5f, blink = 0;
    float reflect = 0.6f, refract = 1, spec = 1, lightDeg = -45, wet = 0.6f, glowAmt = 1;
    float cover = 1, coverSize = 1.35f, match = 0.6f, soft = 1, grain = 0.3f;
    float opacity = 1;
    int output = OU_OVER;
    // automatic mode (build 2)
    int find = 1;                   // 1 = automatically, 2 = manual centres
    int replace = 1;                // 1 = iris and pupil, 2 = whole eye
    float sensitivity = 50, matchShot = 1, shotHl = 1;
    int style = 0;                  // 0 = auto, 1 = colour, 2 = manga ink
    bool showFound = false;
    uint32_t seed = 3;
    float time = 0;
    float pxScale = 1;              // buffer px per px@1080 (search range, grain)
};

// ------------------------------------------------------------- small maths
struct V3 { float x, y, z; };
inline V3 v3(float x, float y, float z) { return V3{ x, y, z }; }
inline float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 norm3(V3 a) { const float l = std::sqrt(std::max(1e-12f, dot3(a, a))); return v3(a.x / l, a.y / l, a.z / l); }
inline float sm01(float x) { x = saturate(x); return x * x * (3 - 2 * x); }
inline float aa(float d, float w) { return saturate(d / std::max(1e-6f, w) + 0.5f); }   // signed distance -> coverage
inline float rnd(uint32_t s, int i, int k) { return hash2(s * 2654435761u + (uint32_t)k * 40503u, (uint32_t)i); }
inline float lumf(const float* c) { return 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]; }
inline void mix3(float* o, const float* a, const float* b, float t) { for (int i = 0; i < 3; ++i) o[i] = a[i] + (b[i] - a[i]) * t; }
inline void over3(float* o, const float* c, float a) { for (int i = 0; i < 3; ++i) o[i] += (c[i] - o[i]) * a; }

inline void hueRotate(float* c, float deg) {
    if (std::fabs(deg) < 0.01f) return;
    const float a = deg * kPI / 180.0f, cs = std::cos(a), sn = std::sin(a);
    const float k = 1.0f / 3.0f, sq = std::sqrt(k);
    const float m00 = cs + (1 - cs) * k, m01 = k * (1 - cs) - sq * sn, m02 = k * (1 - cs) + sq * sn;
    const float m10 = k * (1 - cs) + sq * sn, m11 = cs + k * (1 - cs), m12 = k * (1 - cs) - sq * sn;
    const float m20 = k * (1 - cs) - sq * sn, m21 = k * (1 - cs) + sq * sn, m22 = cs + k * (1 - cs);
    const float r = c[0], g = c[1], b = c[2];
    c[0] = saturate(m00 * r + m01 * g + m02 * b); c[1] = saturate(m10 * r + m11 * g + m12 * b); c[2] = saturate(m20 * r + m21 * g + m22 * b);
}

// ------------------------------------------------------------- plate access
struct Plate {
    const PF_Pixel* base = nullptr; int w = 0, h = 0, rb = 0;
    bool ok() const { return base && w > 0 && h > 0; }
    const PF_Pixel& at(int x, int y) const {
        x = std::min(std::max(x, 0), w - 1); y = std::min(std::max(y, 0), h - 1);
        return *reinterpret_cast<const PF_Pixel*>(reinterpret_cast<const char*>(base) + (size_t)y * rb + (size_t)x * sizeof(PF_Pixel));
    }
    void rgb(float x, float y, float* o) const {
        x -= 0.5f; y -= 0.5f;
        const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
        const float fx = x - x0, fy = y - y0;
        o[0] = o[1] = o[2] = 0;
        for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
            const PF_Pixel& p = at(x0 + i, y0 + j);
            const float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            o[0] += p.red / 255.0f * wgt; o[1] += p.green / 255.0f * wgt; o[2] += p.blue / 255.0f * wgt;
        }
    }
};

// a blurred, downsampled copy of the plate: what the cornea mirrors
struct Env {
    int w = 0, h = 0, f = 8; std::vector<float> c;
    void build(const Plate& P) {
        f = std::max(4, std::min(P.w, P.h) / 120);
        w = std::max(1, P.w / f); h = std::max(1, P.h / f);
        c.assign((size_t)w * h * 3, 0.0f);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            float s[3] = { 0, 0, 0 }; int n = 0;
            for (int j = 0; j < f; j += 2) for (int i = 0; i < f; i += 2) {
                const PF_Pixel& p = P.at(x * f + i, y * f + j);
                s[0] += p.red; s[1] += p.green; s[2] += p.blue; ++n;
            }
            for (int k = 0; k < 3; ++k) c[((size_t)y * w + x) * 3 + k] = s[k] / (255.0f * n);
        }
        // two box passes
        std::vector<float> t(c.size());
        for (int pass = 0; pass < 2; ++pass) {
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) for (int k = 0; k < 3; ++k) {
                float s = 0; int n = 0;
                for (int i = -1; i <= 1; ++i) { const int xx = x + i; if (xx < 0 || xx >= w) continue; s += c[((size_t)y * w + xx) * 3 + k]; ++n; }
                t[((size_t)y * w + x) * 3 + k] = s / n;
            }
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) for (int k = 0; k < 3; ++k) {
                float s = 0; int n = 0;
                for (int j = -1; j <= 1; ++j) { const int yy = y + j; if (yy < 0 || yy >= h) continue; s += t[((size_t)yy * w + x) * 3 + k]; ++n; }
                c[((size_t)y * w + x) * 3 + k] = s / n;
            }
        }
    }
    void at(float px, float py, float* o) const {   // px, py in plate pixels
        if (c.empty()) { o[0] = o[1] = o[2] = 0.5f; return; }
        float x = px / f - 0.5f, y = py / f - 0.5f;
        x = clampf(x, 0, (float)(w - 1)); y = clampf(y, 0, (float)(h - 1));
        const int x0 = std::min((int)x, w - 1), y0 = std::min((int)y, h - 1);
        const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
        const float fx = x - x0, fy = y - y0;
        for (int k = 0; k < 3; ++k) {
            const float a = c[((size_t)y0 * w + x0) * 3 + k], b = c[((size_t)y0 * w + x1) * 3 + k];
            const float cc = c[((size_t)y1 * w + x0) * 3 + k], d = c[((size_t)y1 * w + x1) * 3 + k];
            o[k] = lerpf(lerpf(a, b, fx), lerpf(cc, d, fx), fy);
        }
    }
};

// ------------------------------------------------------------- motion (closed form)
inline void glanceAt(const Params& P, float t, float& ox, float& oy) {
    const float rate = std::max(0.05f, P.glanceRate);
    float tc = 0; int k = 0, start = 0; float st = 0;
    auto target = [&](int i, float& x, float& y) {
        if (i <= 0) { x = 0; y = 0; return; }
        const float a = rnd(P.seed + 5u, i, 1) * 6.2832f, r = std::sqrt(rnd(P.seed + 5u, i, 2));
        const bool back = rnd(P.seed + 5u, i, 3) < 0.35f;
        x = back ? 0.0f : std::cos(a) * r; y = back ? 0.0f : std::sin(a) * r * 0.55f;
    };
    while (true) {
        const float dur = (0.6f + 2.2f * rnd(P.seed + 5u, k, 4)) / rate;
        if (tc + dur > t || k > 100000) { st = tc; break; }
        tc += dur; ++k;
    }
    (void)start;
    float px, py, nx, ny; target(k - 1, px, py); target(k, nx, ny);
    const float f = sm01((t - st) / 0.07f);
    ox = lerpf(px, nx, f); oy = lerpf(py, ny, f);
    if (k == 0) { ox = nx; oy = ny; }
}

inline float autoBlinkAt(const Params& P, float t) {
    if (!P.autoBlink) return 0.0f;
    const float every = std::max(0.3f, P.blinkEvery);
    const int k = (int)std::floor(t / every);
    float c = 0;
    for (int j = k - 1; j <= k + 1; ++j) {
        if (j < 0) continue;
        const float tb = j * every + every * 0.5f * rnd(P.seed + 7u, j, 1);
        const float u = t - tb;
        if (u >= 0 && u < 0.07f) c = std::max(c, sm01(u / 0.07f));
        else if (u >= 0.07f && u < 0.10f) c = 1.0f;
        else if (u >= 0.10f && u < 0.20f) c = std::max(c, 1.0f - sm01((u - 0.10f) / 0.10f));
        if (rnd(P.seed + 7u, j, 2) < 0.2f) {
            const float u2 = u - 0.26f;
            if (u2 >= 0 && u2 < 0.06f) c = std::max(c, sm01(u2 / 0.06f));
            else if (u2 >= 0.06f && u2 < 0.16f) c = std::max(c, 1.0f - sm01((u2 - 0.06f) / 0.1f));
        }
    }
    return c;
}

// ------------------------------------------------------------- shapes
// sparkle star with n arms (4 or 6); long vertical arm for 4
inline float starN(float dx, float dy, float len, float wid, int n) {
    const float r = std::sqrt(dx * dx + dy * dy);
    if (r >= len * 1.05f) return 0.0f;
    float a = std::atan2(dy, dx);
    const float seg = 2 * kPI / n;
    a = std::fabs(std::fmod(a + kPI * 2 + seg * 0.5f, seg) - seg * 0.5f);   // angle to nearest arm
    float L = len;
    if (n == 4) { const float ax = std::fabs(dx), ay = std::fabs(dy); L = (ay > ax) ? len : len * 0.66f; }
    const float t = saturate(1.0f - r / L);
    const float half = wid * t * t;          // tapered arm half-width
    const float d = r * std::sin(a);
    const float arm = saturate((half - d) / std::max(0.35f, wid * 0.2f) + 0.5f) * (r < L ? 1.0f : 0.0f);
    const float core = std::exp(-r * r / (wid * wid * 2.2f));
    return saturate(std::max(arm, core));
}

inline float heartSD(float x, float y) {   // >0 inside; ~unit heart centred on 0, point down (y down)
    float px = std::fabs(x) * 0.95f, py = -y * 0.95f + 0.55f;   // to y up, tip at py = 0
    float d;
    if (py + px > 1.0f) d = std::sqrt((px - 0.25f) * (px - 0.25f) + (py - 0.75f) * (py - 0.75f)) - 0.35355f;
    else {
        const float a = px * px + (py - 1.0f) * (py - 1.0f);
        const float m = 0.5f * std::max(px + py, 0.0f);
        const float b = (px - m) * (px - m) + (py - m) * (py - m);
        d = std::sqrt(std::min(a, b)) * (px - py > 0 ? 1.0f : -1.0f);
    }
    return -d;
}

// pupil: >0 inside (in iris-radius units, scaled by pupil radius s)
inline float pupilSD(int shape, float x, float y, float s, float tall) {
    const float r = std::sqrt(x * x + y * y);
    switch (shape) {
    case PU_ROUND: return s - r;
    case PU_SLIT: { const float w = s * 0.32f, h = 1.05f * tall; return std::min(w * std::sqrt(saturate(1 - (y / h) * (y / h))) - std::fabs(x), h - std::fabs(y)); }
    case PU_BAR: { const float w = s * 1.25f, h = s * 0.32f; return std::min(w - std::fabs(x), h * std::sqrt(saturate(1 - (x / w) * (x / w))) - std::fabs(y)); }
    case PU_DIAMOND: return s * 0.95f - (std::fabs(x) * 1.2f + std::fabs(y) * 0.85f);
    case PU_CROSS: { const float w = s * 0.28f; return std::max(std::min(w - std::fabs(x), s * 1.1f - std::fabs(y)), std::min(w - std::fabs(y), s * 1.1f - std::fabs(x))); }
    case PU_STAR: { const float a = std::atan2(y, x) + kPI * 0.5f; const float k = 0.5f + 0.5f * std::cos(a * 5); return s * (0.55f + 0.6f * k * k * k) - r; }
    case PU_FLOWER: { const float a = std::atan2(y, x); const float k = 0.5f + 0.5f * std::cos(a * 6); return s * (0.7f + 0.35f * k) - r; }
    case PU_HEART: return heartSD(x / (s * 1.1f), y / (s * 1.1f)) * s;
    case PU_RING: return std::min(s - r, r - s * 0.6f) > 0 ? std::min(s - r, r - s * 0.6f) : std::min(s - r, r - s * 0.6f);
    case PU_CROSSHAIR: {
        const float ring = std::min(s - r, r - s * 0.78f);
        const float lw = s * 0.07f;
        const float lines = std::max(std::min(lw - std::fabs(x), s * 1.6f - std::fabs(y)), std::min(lw - std::fabs(y), s * 1.6f - std::fabs(x)));
        const float dot = s * 0.18f - r;
        return std::max(std::max(ring, lines), dot);
    }
    case PU_SPIRAL: {
        if (r > s) return s - r;
        const float a = std::atan2(y, x);
        const float ph = fractf(r / s * 2.5f - a / (2 * kPI));
        return (0.18f - std::fabs(ph - 0.5f)) * s * 0.8f + (r < s * 0.12f ? s : 0.0f);
    }
    default: return -1.0f;
    }
}

// ------------------------------------------------------------- eye geometry
// eye-local units: half the eye width; u across (-1 outer corner .. +1 inner
// corner), v down. The opening is between the upper and lower lid curves.
struct Shape {
    float o = 0.5f;            // openH (height / width)
    float Hu = 0.5f, Hl = 0.5f;// lid heights above / below the baseline
    float t = 0;               // tan(tilt): outer corner y = -t, inner = +t
    float nU = 2, nL = 2, pU = 1, pL = 1, sU = 0.12f, sL = -0.15f, droop = 0;
    void set(const Design& D, float openness) {
        o = clampf(D.openH, 0.15f, 0.9f);
        const float a = clampf(0.56f + 0.18f * (D.upperArc - D.lowerArc), 0.38f, 0.78f);
        Hu = 2 * o * a * openness; Hl = 2 * o * (1 - a) * std::min(1.0f, 0.4f + 0.6f * openness);
        t = std::tan(clampf(D.tilt, -25, 25) * kPI / 180.0f) * 0.6f;
        nU = lerpf(5.0f, 2.0f, saturate(D.upperArc));
        nL = lerpf(5.0f, 2.0f, saturate(D.lowerArc));
        pU = lerpf(0.45f, 1.35f, saturate(D.sharp));
        pL = lerpf(0.55f, 1.25f, saturate(D.sharp));
        droop = saturate(D.droop);
        if (D.family == FA_REAL) { pU = std::max(pU, 1.05f); pL = std::max(pL, 1.15f); nU = std::min(nU, 2.4f); nL = std::min(nL, 2.2f); sU = 0.18f; }
    }
    static float warp(float u, float s) { return (u - s) / (1 - s * u); }
    float prof(float u, float n, float p, float s) const {
        const float w = warp(clampf(u, -1, 1), s);
        const float b = 1 - std::pow(std::fabs(w), n);
        return b > 0 ? std::pow(b, p) : 0.0f;
    }
    float base(float u) const { return -t * (-u); }     // outer (u=-1) at -t (up for +tilt)
    float upper(float u) const {
        float y = base(u) - Hu * prof(u, nU, pU, sU);
        if (droop > 0 && u < 0.3f) { const float k = sm01((0.3f - u) / 1.3f); y += droop * Hu * 0.45f * k; }
        return y;
    }
    float lower(float u) const { return base(u) + Hl * prof(u, nL, pL, sL); }
};

struct Inst {                 // one eye on screen
    float cx, cy, scale;      // px per unit (half width in px)
    float cs, sn;             // rotation
    bool mirror;
    float gx, gy;             // gaze -1..1
    float blink;              // 0..1
    void toLocal(float x, float y, float& u, float& v) const {
        const float dx = x - cx, dy = y - cy;
        u = (dx * cs + dy * sn) / scale; v = (-dx * sn + dy * cs) / scale;
        if (mirror) u = -u;      // the right-hand eye is mirrored: its outer corner is on the right
    }
    void toScreen(float u, float v, float& x, float& y) const {
        if (mirror) u = -u;
        u *= scale; v *= scale;
        x = cx + u * cs - v * sn; y = cy + u * sn + v * cs;
    }
};

// ------------------------------------------------------------- skin rebuild (Cover Original)
struct Skin {
    // the actor's eye region rebuilt from the skin around it: a push-pull
    // (pyramid) fill of the ellipse from everything outside it, so skin
    // gradients, shadow from the brow and the light carry straight across
    float cx = 0, cy = 0, rx = 1, ry = 1, cs = 1, sn = 0;
    int ox = 0, oy = 0, w = 0, h = 0;
    std::vector<float> rgb;
    float mean[3] = { 0.8f, 0.65f, 0.55f }; float lum = 0.6f, noise = 0.01f;
    float ell(float x, float y, float& lx, float& ly) const {
        const float dx = x - cx, dy = y - cy;
        lx = (dx * cs + dy * sn) / rx; ly = (-dx * sn + dy * cs) / ry;
        return std::sqrt(lx * lx + ly * ly);
    }
    void build(const Plate& P, float x0, float y0, float hx, float hy, float c, float s, int bx0, int by0, int bx1, int by1) {
        cx = x0; cy = y0; rx = std::max(2.0f, hx); ry = std::max(2.0f, hy); cs = c; sn = s;
        ox = bx0; oy = by0; w = std::max(1, bx1 - bx0); h = std::max(1, by1 - by0);
        // level 0: known colour * weight
        struct Lv { int w, h; std::vector<float> c, wt; };
        std::vector<Lv> L(1);
        L[0].w = w; L[0].h = h; L[0].c.assign((size_t)w * h * 3, 0.0f); L[0].wt.assign((size_t)w * h, 0.0f);
        double ms[3] = { 0, 0, 0 }, mw = 0, nv = 0; int nn = 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            float lx, ly; const float r = ell(ox + x + 0.5f, oy + y + 0.5f, lx, ly);
            const float k = saturate((r - 1.0f) / 0.08f);           // known outside the ellipse
            const PF_Pixel& q = P.at(ox + x, oy + y);
            const float col[3] = { q.red / 255.0f, q.green / 255.0f, q.blue / 255.0f };
            const size_t i = (size_t)y * w + x;
            for (int j = 0; j < 3; ++j) L[0].c[i * 3 + j] = col[j] * k;
            L[0].wt[i] = k;
            if (r > 1.0f && r < 1.5f) {
                for (int j = 0; j < 3; ++j) ms[j] += col[j];
                mw += 1;
                // grain: difference to the right/down neighbours
                const PF_Pixel& a = P.at(ox + x + 1, oy + y), & b = P.at(ox + x, oy + y + 1);
                const float d = (2 * (q.red + q.green + q.blue) - (a.red + a.green + a.blue) - (b.red + b.green + b.blue)) / (3 * 255.0f);
                nv += d * d; ++nn;
            }
        }
        if (mw > 0) for (int j = 0; j < 3; ++j) mean[j] = (float)(ms[j] / mw);
        lum = lumf(mean);
        noise = nn ? (float)std::sqrt(nv / nn) * 0.4f : 0.01f;
        // push: halve until tiny
        while (L.back().w > 2 || L.back().h > 2) {
            const Lv& a = L.back(); Lv b; b.w = std::max(1, (a.w + 1) / 2); b.h = std::max(1, (a.h + 1) / 2);
            b.c.assign((size_t)b.w * b.h * 3, 0.0f); b.wt.assign((size_t)b.w * b.h, 0.0f);
            for (int y = 0; y < a.h; ++y) for (int x = 0; x < a.w; ++x) {
                const size_t i = (size_t)y * a.w + x, o = (size_t)(y / 2) * b.w + (x / 2);
                for (int j = 0; j < 3; ++j) b.c[o * 3 + j] += a.c[i * 3 + j];
                b.wt[o] += a.wt[i];
            }
            for (size_t i = 0; i < b.wt.size(); ++i) {   // keep weights in 0..1 (premultiplied)
                const float k = b.wt[i] > 1.0f ? 1.0f / b.wt[i] : 1.0f;
                for (int j = 0; j < 3; ++j) b.c[i * 3 + j] *= k;
                b.wt[i] *= k;
            }
            L.push_back(std::move(b));
            if (L.size() > 20) break;
        }
        // pull: fill each level from the coarser one (bilinear)
        for (int l = (int)L.size() - 2; l >= 0; --l) {
            Lv& a = L[l]; const Lv& b = L[l + 1];
            for (int y = 0; y < a.h; ++y) for (int x = 0; x < a.w; ++x) {
                const size_t i = (size_t)y * a.w + x;
                const float wv = a.wt[i];
                if (wv >= 0.999f) continue;
                float fx = (x + 0.5f) * 0.5f - 0.5f, fy = (y + 0.5f) * 0.5f - 0.5f;
                fx = clampf(fx, 0, (float)(b.w - 1)); fy = clampf(fy, 0, (float)(b.h - 1));
                const int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, b.w - 1), y1 = std::min(y0 + 1, b.h - 1);
                const float tx = fx - x0, ty = fy - y0;
                float cc[3], cw = 0;
                for (int j = 0; j < 3; ++j) {
                    auto C = [&](int xx, int yy) { return b.c[((size_t)yy * b.w + xx) * 3 + j]; };
                    cc[j] = lerpf(lerpf(C(x0, y0), C(x1, y0), tx), lerpf(C(x0, y1), C(x1, y1), tx), ty);
                }
                auto Wt = [&](int xx, int yy) { return b.wt[(size_t)yy * b.w + xx]; };
                cw = lerpf(lerpf(Wt(x0, y0), Wt(x1, y0), tx), lerpf(Wt(x0, y1), Wt(x1, y1), tx), ty);
                const float s2 = cw > 1e-6f ? 1.0f / cw : 0.0f;
                for (int j = 0; j < 3; ++j) a.c[i * 3 + j] = a.c[i * 3 + j] + (1 - wv) * cc[j] * s2 * std::min(1.0f, cw > 0 ? 1.0f : 0.0f);
                a.wt[i] = wv + (1 - wv) * (cw > 1e-6f ? 1.0f : 0.0f);
            }
        }
        rgb.assign((size_t)w * h * 3, 0.0f);
        for (size_t i = 0; i < (size_t)w * h; ++i) {
            const float k = L[0].wt[i] > 1e-6f ? 1.0f / L[0].wt[i] : 0.0f;
            for (int j = 0; j < 3; ++j) rgb[i * 3 + j] = k > 0 ? saturate(L[0].c[i * 3 + j] * k) : mean[j];
        }
    }
    float cover(float x, float y, float feather) const {
        float lx, ly; const float r = ell(x, y, lx, ly);
        return saturate((1.0f - r) / std::max(1e-3f, feather) + 0.08f / std::max(1e-3f, feather));
    }
    void colour(int x, int y, float* o) const {
        x = std::min(std::max(x - ox, 0), w - 1); y = std::min(std::max(y - oy, 0), h - 1);
        const float* c = &rgb[((size_t)y * w + x) * 3];
        o[0] = c[0]; o[1] = c[1]; o[2] = c[2];
    }
};

// ------------------------------------------------------------- the eye shader
struct EyeCtx {
    const Design* D; Design Dm;    // design with the overrides applied
    Shape S, S0;                   // S = with blink, S0 = open (no blink)
    float rI = 0.5f;               // iris radius (units)
    float Re = 1.05f;              // eyeball radius
    float vc = 0;                  // eyeball centre v
    V3 gaze;                       // gaze direction (screen frame, +z to camera)
    float ca, sa, cb, sb;          // gaze rotation (yaw a, pitch b)
    float pupilS = 0.35f;
    float lightX, lightY;          // key light direction (screen, unit)
    bool ink = false, cel = false, real = false;
    bool hasLine = false; float lineCol[3] = { 0, 0, 0 };   // the shot's own ink for the iris outline (auto mode)
};

inline void setupCtx(EyeCtx& C, const Design& D, const Params& P, const Inst& I) {
    C.D = &D; C.Dm = D;
    Design& M = C.Dm;
    for (float* c : { M.colTop, M.colMid, M.colBot, M.ringCol, M.glowCol, M.limbalCol }) hueRotate(c, P.hueShift);
    C.S0.set(M, P.open);
    C.S0.Hu *= clampf(1.0f - 0.28f * I.gy, 0.55f, 1.35f);   // the upper lid rides with the eye
    C.S0.Hl *= clampf(1.0f + 0.12f * I.gy, 0.8f, 1.2f);
    C.S = C.S0;
    C.ink = M.style == RS_INK; C.cel = M.style == RS_CEL; C.real = M.style == RS_REAL;
    // the real iris is ~39% of the eye's width; drawn ones are bigger
    float r = M.irSize * M.openH;
    if (M.family == FA_REAL) r = std::max(r, 0.36f);
    C.rI = clampf(r * P.irisScale, 0.12f, 0.66f);
    C.Re = std::max(1.0f, C.rI * 1.9f);
    C.vc = (C.S0.lower(0) + C.S0.upper(0)) * 0.5f + 0.04f;
    const float yaw = I.gx * 0.62f, pitch = I.gy * 0.45f;   // radians at full range
    C.ca = std::cos(yaw); C.sa = std::sin(yaw); C.cb = std::cos(pitch); C.sb = std::sin(pitch);
    C.pupilS = clampf(M.pupSize * P.pupilScale, 0.0f, 0.85f);
    const float la = P.lightDeg * kPI / 180.0f;
    C.lightX = std::cos(la) * (I.mirror ? -1.0f : 1.0f); C.lightY = std::sin(la);
}

// rotate screen-frame vector into the gaze frame (inverse of yaw then pitch)
inline V3 toGaze(const EyeCtx& C, V3 p) {
    // forward rotation R = Ry(yaw) * Rx(pitch) maps +z to the gaze; apply R^T
    // R^T = Rx(-pitch) * Ry(-yaw)
    const float x1 = C.ca * p.x - C.sa * p.z, z1 = C.sa * p.x + C.ca * p.z, y1 = p.y;
    const float y2 = C.cb * y1 - C.sb * z1, z2 = C.sb * y1 + C.cb * z1;
    return v3(x1, y2, z2);
}

// screen point of the iris centre (for highlights)
inline void irisCentre(const EyeCtx& C, float& u, float& v) {
    // gaze = R*(0,0,1): yaw about y then pitch about x
    // R = Ry(yaw) Rx(pitch): Rx(pitch)*(0,0,1) = (0, -sin p, cos p)?  keep it consistent with toGaze:
    // toGaze is R^T with x1 = ca x - sa z ; so R maps (0,0,1) to (sa*cb', ...). Solve numerically:
    // the front pole p satisfies toGaze(p) = (0,0,1).
    const float z2 = 1.0f, y2 = 0.0f;
    const float y1 = C.cb * y2 + C.sb * z2, z1 = -C.sb * y2 + C.cb * z2;
    const float x = C.ca * 0.0f + C.sa * z1, z = -C.sa * 0.0f + C.ca * z1;
    (void)z;
    u = x * C.Re * 0.98f; v = C.vc + y1 * C.Re * 0.98f;
}

// coverage of one drawn catchlight at offset (dx, dy) from its centre; w, hh its half size
inline float hlAlpha(const Highlight& H, float dx, float dy, float w, float hh, float pw2) {
    const float rot = H.rot * kPI / 180.0f, c = std::cos(rot), s = std::sin(rot);
    const float lx = (dx * c + dy * s), ly = (-dx * s + dy * c);
    float a = 0;
    switch (H.type) {
    case HL_OVAL: case HL_STREAK: {
        const float e = std::sqrt((lx / w) * (lx / w) + (ly / hh) * (ly / hh));
        a = aa((1 - e) * std::min(w, hh), pw2);
        if (H.type == HL_STREAK) a *= sm01(1 - std::fabs(lx / w));
        break;
    }
    case HL_DOT: a = aa(w - std::sqrt(dx * dx + dy * dy), pw2); break;
    case HL_STAR4: a = starN(lx, ly, hh, w * 0.22f, 4); break;
    case HL_STAR6: a = starN(lx, ly, std::max(w, hh), std::max(w, hh) * 0.18f, 6); break;
    case HL_WINDOW: {
        const float bx = w - std::fabs(lx), by = hh - std::fabs(ly);
        const float box = std::min(bx, by);
        const float bar = std::min(std::fabs(lx), std::fabs(ly)) - std::min(w, hh) * 0.09f;
        a = aa(std::min(box, bar), pw2);
        break;
    }
    case HL_CRESCENT: {
        const float e1 = std::sqrt((lx / w) * (lx / w) + (ly / hh) * (ly / hh));
        const float e2 = std::sqrt(((lx - w * 0.35f) / w) * ((lx - w * 0.35f) / w) + ((ly + hh * 0.25f) / hh) * ((ly + hh * 0.25f) / hh));
        a = aa(std::min(1 - e1, e2 - 1) * std::min(w, hh), pw2);
        break;
    }
    case HL_HEART: a = aa(heartSD(lx / w, ly / hh) * std::min(w, hh), pw2); break;
    default: break;
    }
    return a;
}

// The design's iris at iris-local (ix, iy): the unit circle is the rim. pw is one pixel in iris
// units; lidShade is how much the upper lid darkens this point. Shared by the drawn eye and the
// automatic iris swap, so both paint exactly the same iris.
inline void irisColour(const EyeCtx& C, const Params& P, float ix, float iy, float pw, float tall, float lidShade, float* ic) {
    const Design& M = C.Dm;
    const float rho = std::sqrt(ix * ix + iy * iy), th = std::atan2(iy, ix);
    // base colour
    if (M.gradient == GR_VERTICAL) {
        const float t = clampf((iy + 1) * 0.5f, 0, 1);
        if (C.cel) {
            // cel bands are arcs, as drawn: the dark top follows the lid, the light is a crescent below
            std::memcpy(ic, M.colMid, sizeof(float) * 3);
            const float pw0 = pw;
            const float topArc = iy + 0.18f + 0.30f * ix * ix;            // < 0 above the arc
            over3(ic, M.colTop, aa(-topArc, pw0 * 1.2f));
            const float cx0 = ix, cy0 = (iy - 0.95f) / 0.85f;
            const float cres = 1.0f - std::sqrt(cx0 * cx0 * 0.8f + cy0 * cy0);  // > 0 inside the low circle
            over3(ic, M.colBot, aa(cres * 0.5f, pw0 * 1.2f));
        } else if (t < 0.5f) mix3(ic, M.colTop, M.colMid, sm01(t * 2)); else mix3(ic, M.colMid, M.colBot, sm01(t * 2 - 1));
    } else if (M.gradient == GR_RADIAL) {
        const float t = saturate(rho);
        // radial: colTop next to the pupil, colMid between, colBot at the rim
        if (t < 0.5f) mix3(ic, M.colTop, M.colMid, sm01(t * 2)); else mix3(ic, M.colMid, M.colBot, sm01(t * 2 - 1));
    } else std::memcpy(ic, M.colMid, sizeof(float) * 3);

    const float ps = C.pupilS;
    const float str = M.patStrength;
    const int n = std::max(1, (int)(M.patCount + 0.5f));
    switch (M.pattern) {
    case PA_FIBRES: {
        const float f = 0.5f + 0.5f * std::sin(th * n * 2 + std::sin(th * 5 + rho * 4) * 1.5f);
        const float k = (f - 0.5f) * str * 0.5f * saturate((rho - ps) * 3);
        for (int i = 0; i < 3; ++i) ic[i] = saturate(ic[i] * (1 + k));
        break;
    }
    case PA_RINGS: {
        // concentric drawn rings between the pupil and the rim
        const float r0 = std::max(ps, 0.12f), span = (1.0f - r0);
        const float pos = (rho - r0) / span * n;
        const float d = std::fabs(fractf(pos + 0.5f) - 0.5f) * span / n;     // distance to nearest ring (iris units)
        const float lw = std::max(pw * 0.8f, 0.018f + 0.012f * str);
        const float line = (rho > r0 && rho < 0.97f) ? aa(lw - d, pw) : 0.0f;
        over3(ic, M.ringCol, line * saturate(0.35f + str));
        // a soft band between rings
        const float band = 0.5f + 0.5f * std::cos(pos * 2 * kPI);
        for (int i = 0; i < 3; ++i) ic[i] = saturate(ic[i] * (1.0f - 0.12f * str * band));
        break;
    }
    case PA_SPIRAL: {
        const float ph = fractf(th / (2 * kPI) * std::max(1, n / 4) + rho * 2.2f);
        const float d = std::fabs(ph - 0.5f);
        over3(ic, M.ringCol, aa(0.12f - d, pw * 4) * str * saturate((rho - ps) * 6));
        break;
    }
    case PA_STARBURST: {
        const float k = std::pow(std::fabs(std::cos(th * n * 0.5f)), 6.0f) * saturate(1.2f - rho) * saturate((rho - ps * 0.8f) * 5);
        over3(ic, M.ringCol, k * str);
        break;
    }
    case PA_FACETS: {
        const float seg = 2 * kPI / n;
        const float fi = std::floor((th + kPI) / seg);
        const float shade = 0.75f + 0.5f * hash2((uint32_t)fi, 77u + (uint32_t)n);
        const float inner = rho < 0.55f ? 1.0f : 0.8f;
        for (int i = 0; i < 3; ++i) ic[i] = saturate(ic[i] * lerpf(1.0f, shade * inner, str));
        const float a = std::fabs(fractf((th + kPI) / seg) - 0.5f) * seg * rho;
        over3(ic, M.ringCol, aa(pw * 0.8f - std::fabs(a - seg * 0.5f * rho), pw) * str * 0.8f);
        over3(ic, M.ringCol, aa(pw * 0.8f - std::fabs(rho - 0.55f), pw) * str * 0.6f);
        break;
    }
    case PA_GALAXY: {
        const float sw = th + rho * 3.0f;
        const float neb = fbm2(std::cos(sw) * rho * 3 + 5, std::sin(sw) * rho * 3 + 5, 9u);
        over3(ic, M.ringCol, saturate(neb * 1.6f - 0.55f) * str);
        // stars
        const float gx = ix * 14, gy = iy * 14;
        const int cx = (int)std::floor(gx), cy = (int)std::floor(gy);
        const float hx = hash2((uint32_t)(cx * 73856093) ^ (uint32_t)(cy * 19349663), 5u);
        if (hx > 0.72f) {
            const float ox = cx + 0.5f + (hash2((uint32_t)cx, (uint32_t)cy) - 0.5f) * 0.6f, oy = cy + 0.5f + (hash2((uint32_t)cy, (uint32_t)cx + 9u) - 0.5f) * 0.6f;
            const float d = std::sqrt((gx - ox) * (gx - ox) + (gy - oy) * (gy - oy));
            const float tw = 0.6f + 0.4f * std::sin(P.time * 3 + hx * 40);
            const float w1[3] = { 1, 1, 1 };
            over3(ic, w1, aa(0.09f + 0.06f * hx - d, pw * 14) * tw);
        }
        break;
    }
    case PA_DOTS: {
        const float rr = 0.62f, seg = 2 * kPI / n;
        const float a = (std::floor((th + kPI) / seg) + 0.5f) * seg - kPI;
        const float dx = ix - std::cos(a) * rr, dy = iy - std::sin(a) * rr;
        const float d = std::sqrt(dx * dx + dy * dy);
        over3(ic, M.ringCol, aa(0.07f + 0.05f * str - d, pw) * saturate(0.4f + str));
        break;
    }
    case PA_SEGMENTS: {
        const float seg = 2 * kPI / n;
        const float a = std::fabs(fractf((th + kPI) / seg) - 0.5f) * seg * rho;   // distance to segment centre line
        const float gap = std::fabs(a - seg * 0.5f * rho);
        over3(ic, M.ringCol, aa(0.025f + 0.02f * str - gap, pw) * saturate((rho - ps) * 8));
        over3(ic, M.ringCol, aa(0.02f - std::fabs(rho - (ps + 1) * 0.5f), pw) * str);
        break;
    }
    case PA_TOMOE: {
        // commas on a ring round the pupil: a round head and a tail that sweeps back and out
        const float rr = 0.56f, lw = std::max(pw * 0.9f, 0.022f);
        over3(ic, M.ringCol, aa(lw - std::fabs(rho - rr), pw) * 0.9f);
        float k = 0;
        for (int j = 0; j < n; ++j) {
            const float a = -kPI * 0.5f + 2 * kPI * j / n + P.time * 0.0f;
            const float hx = std::cos(a) * rr, hy = std::sin(a) * rr;
            const float head = 0.115f + 0.03f * str - std::sqrt((ix - hx) * (ix - hx) + (iy - hy) * (iy - hy));
            float d = th - a; while (d < -kPI) d += 2 * kPI; while (d > kPI) d -= 2 * kPI;
            float tail = -1;
            if (d > 0 && d < 0.95f) {
                const float t = d / 0.95f;
                tail = (0.11f + 0.03f * str) * (1 - t) - std::fabs(rho - (rr + 0.13f * t));
            }
            k = std::max(k, aa(std::max(head, tail), pw));
        }
        over3(ic, M.ringCol, k);
        break;
    }
    case PA_PINWHEEL: {
        // curved blades from the pupil to the rim, joined by a dark core
        const float ph = n * (th - 1.9f * rho) / (2 * kPI);
        const float d = std::fabs(fractf(ph) - 0.5f);
        const float wdt = (0.2f + 0.08f * str) * (1.15f - rho * 0.55f);
        float k = (rho > ps * 0.8f && rho < 0.93f) ? aa((wdt - d) * rho * 2 * kPI / n, pw) : 0.0f;
        k = std::max(k, aa(ps * 1.9f - rho, pw));
        k = std::max(k, aa(0.035f - std::fabs(rho - 0.9f), pw) * 0.8f);
        over3(ic, M.ringCol, k);
        break;
    }
    case PA_SIGIL: {
        // a winged sigil: a narrow diamond at the centre and two swept wings, each with a second feather
        const float ax = std::fabs(ix);
        float sd = 0.9f - (ax / 0.11f + std::fabs(iy + 0.05f) / 0.42f);
        sd *= 0.06f;
        const float w1 = 0.05f + 0.02f * str, w2 = 0.035f + 0.015f * str;
        const float y1 = 0.16f - 0.62f * ax * ax, y2 = 0.34f - 0.55f * ax * ax;
        if (ax > 0.1f && ax < 0.86f) sd = std::max(sd, w1 - std::fabs(iy - y1));
        if (ax > 0.18f && ax < 0.72f) sd = std::max(sd, w2 - std::fabs(iy - y2));
        over3(ic, M.ringCol, aa(sd, pw) * saturate(0.5f + str));
        break;
    }
    case PA_REAL: default: break;
    }
    if (M.pattern == PA_REAL || M.crypts > 0 || M.collarette > 0) {
        // realistic stroma: fine radial fibres, crypts, collarette, furrows
        const float fib = fbm2(th * 18.0f, rho * 2.5f, 13u) * 0.65f + fbm2(th * 45.0f, rho * 6.0f, 17u) * 0.35f;
        const float k = (fib - 0.5f) * (M.pattern == PA_REAL ? 0.9f : 0.4f);
        for (int i = 0; i < 3; ++i) ic[i] = saturate(ic[i] * (1 + k));
        const float cr = M.collarette;
        if (cr > 0) {
            const float cR = ps + (1 - ps) * 0.32f + 0.04f * (fbm2(th * 6, 1.3f, 23u) - 0.5f);
            const float inside = 1.0f - sm01((rho - cR) / 0.05f);
            const float lift = (M.colBot[0] + M.colBot[1] + M.colBot[2] > M.colTop[0] + M.colTop[1] + M.colTop[2]) ? 1.0f : 0.0f;
            float cc[3]; mix3(cc, M.colMid, M.colBot, 0.8f);
            over3(ic, cc, inside * cr * 0.7f * (0.6f + 0.4f * lift));
            const float ridge = std::exp(-(rho - cR) * (rho - cR) / 0.0012f);
            for (int i = 0; i < 3; ++i) ic[i] = saturate(ic[i] * (1 + 0.25f * cr * ridge));
        }
        if (M.crypts > 0) {
            const float cn = fbm2(ix * 7.0f + 3, iy * 7.0f + 1, 29u);
            const float hole = sm01((cn - 0.62f) / 0.08f) * saturate((rho - ps - 0.08f) * 4) * saturate((0.9f - rho) * 6);
            for (int i = 0; i < 3; ++i) ic[i] *= 1 - 0.45f * M.crypts * hole;
        }
        // contraction furrows near the rim
        const float fur = std::pow(std::fabs(std::sin(rho * 34.0f + fbm2(th * 4, 0.5f, 31u) * 3)), 18.0f) * sm01((rho - 0.7f) / 0.15f);
        for (int i = 0; i < 3; ++i) ic[i] *= 1 - 0.18f * fur;
    }
    // glow (lower iris for drawn styles, around the pupil for glowing eyes)
    if (M.glow > 0 && P.glowAmt > 0) {
        const float g = M.glow * P.glowAmt * (C.real ? sm01(1.0f - rho) : sm01((iy + 0.1f) / 1.0f) * 0.7f + 0.3f * sm01(1 - rho));
        for (int i = 0; i < 3; ++i) ic[i] = std::min(1.0f, ic[i] + M.glowCol[i] * g * 0.6f);
    }
    // limbal ring
    if (M.limbal > 0) {
        const float l = C.real ? sm01((rho - (1 - M.limbal * 1.2f)) / (M.limbal * 1.2f + 1e-3f))
                               : aa(rho - (1 - M.limbal), pw);
        over3(ic, M.limbalCol, l * (C.real ? 0.85f : 1.0f));
    }
    // iris outline
    if (M.outline > 0 && !C.real) {
        const float ow = 0.02f + 0.05f * M.outline;
        const float l = aa(rho - (1 - ow), pw);
        float oc[3] = { M.colTop[0] * 0.25f, M.colTop[1] * 0.25f, M.colTop[2] * 0.25f };
        if (C.ink) oc[0] = oc[1] = oc[2] = 0.05f;
        if (C.hasLine) std::memcpy(oc, C.lineCol, sizeof(oc));
        over3(ic, oc, l);
    }
    for (int i = 0; i < 3; ++i) ic[i] *= 1 - lidShade;
    // pupil
    if (M.pupShape != PU_NONE && ps > 0.01f) {
        const float sd = pupilSD(M.pupShape, ix, iy, ps, tall);
        const float pa = aa(sd, pw * 1.2f);
        if (M.pupOutline > 0) {
            const float lw = 0.03f + 0.05f * M.pupOutline;
            const float ring = aa(lw - std::fabs(sd), pw);
            const float lc[3] = { std::min(1.0f, M.ringCol[0] * 0.5f + 0.5f), std::min(1.0f, M.ringCol[1] * 0.5f + 0.5f), std::min(1.0f, M.ringCol[2] * 0.5f + 0.5f) };
            over3(ic, lc, ring * M.pupOutline);
        }
        over3(ic, M.pupCol, pa);
    }
}

// one sample of the eye inside the opening: returns straight colour
inline void shadeOpening(const EyeCtx& C, const Params& P, const Inst& I, const Env* env, float u, float v,
                         float pxU, float* out) {
    const Design& M = C.Dm;
    // ---- eyeball surface
    const float qx = u / C.Re, qy = (v - C.vc) / C.Re;
    float q2 = qx * qx + qy * qy;
    const float z = std::sqrt(std::max(0.02f, 1.0f - std::min(q2, 0.98f)));
    const V3 N = v3(qx, qy, z);
    const V3 Ng = toGaze(C, N);

    // ---- sclera
    float col[3]; std::memcpy(col, M.sclCol, sizeof(col));
    const float h = std::max(0.05f, C.S0.Hu + C.S0.Hl);
    const float fromTop = (v - C.S.upper(u)) / h;
    if (C.cel || C.ink) {
        // hard lid shadow band and a round shade at the corners
        const float band = 1.0f - aa(fromTop - 0.22f, pxU / h * 1.5f);
        const float k = M.sclShadow * 0.35f * band;
        for (int i = 0; i < 3; ++i) col[i] *= 1 - k;
        (void)0;
    } else {
        const float k = M.sclShadow * 0.55f * std::exp(-std::max(0.0f, fromTop) / 0.3f);
        const float sh = (1.0f - z) * 0.55f;
        for (int i = 0; i < 3; ++i) col[i] *= (1 - k) * (1 - sh);
        if (C.real) {
            // warm corners, faint vessels, a pink caruncle at the inner corner
            const float warm = sm01((std::fabs(u) - 0.45f) / 0.5f) * 0.35f;
            col[0] *= 1 - warm * 0.05f; col[1] *= 1 - warm * 0.18f; col[2] *= 1 - warm * 0.22f;
            const float vn = fbm2(u * 9.0f, v * 9.0f, 41u + P.seed);
            const float vein = saturate(1.0f - std::fabs(vn - 0.5f) * 40.0f) * warm * 0.6f;
            col[1] *= 1 - 0.35f * vein; col[2] *= 1 - 0.30f * vein;
            const float car = std::exp(-((u - 0.93f) * (u - 0.93f) / 0.006f + (v - C.S0.base(0.93f)) * (v - C.S0.base(0.93f)) / 0.01f));
            const float pink[3] = { 0.86f, 0.55f, 0.55f };
            over3(col, pink, car * 0.85f);
        }
    }

    // ---- iris on the surface (limbus) and through the cornea (pattern)
    const float tall = std::max(0.8f, M.irTall);
    const float sx = Ng.x * C.Re / C.rI, sy = Ng.y * C.Re / C.rI / tall;
    const float rhoS = std::sqrt(sx * sx + sy * sy);
    const float edgeW = pxU / C.rI * (C.real ? 1.6f : 1.0f) * P.soft;
    float irisA = (Ng.z > 0) ? aa(1.0f - rhoS, edgeW) : 0.0f;
    if (C.real) irisA *= sm01((1.0f - rhoS) / 0.06f + 0.5f) * 0.25f + 0.75f;
    if (irisA > 0) {
        // refraction: view ray (0,0,-1) through the cornea normal, onto the iris plane
        float ix = sx, iy = sy;
        if (P.refract > 0) {
            const V3 Vg = toGaze(C, v3(0, 0, -1));
            const float eta = 1.0f / 1.336f;
            const float cosi = -dot3(Vg, Ng);
            const float k = 1 - eta * eta * (1 - cosi * cosi);
            V3 T = Vg;
            if (k > 0) { const float m = eta * cosi - std::sqrt(k); T = norm3(v3(eta * Vg.x + m * Ng.x, eta * Vg.y + m * Ng.y, eta * Vg.z + m * Ng.z)); }
            // iris plane sits a little behind the limbus
            const float zl = std::sqrt(std::max(0.0f, 1 - (C.rI / C.Re) * (C.rI / C.Re)));
            const float zp = zl - 0.12f * (C.rI / C.Re);
            const float t = (zp - Ng.z) / std::min(-0.05f, T.z);
            const float hx = Ng.x + T.x * t, hy = Ng.y + T.y * t;
            float rx = hx * C.Re / C.rI, ry = hy * C.Re / C.rI / tall;
            const float rr = std::sqrt(rx * rx + ry * ry);
            if (rr > 0.995f) { rx *= 0.995f / rr; ry *= 0.995f / rr; }
            const float s = saturate(P.refract) * (C.real ? 1.0f : 0.55f);
            ix = lerpf(sx, rx, s); iy = lerpf(sy, ry, s);
        }
        float ic[3];
        const float lidK = (C.cel || C.ink ? (1.0f - aa(fromTop - 0.26f, pxU / h * 1.5f)) * 0.38f
                                           : 0.5f * std::exp(-std::max(0.0f, fromTop) / 0.28f)) * std::max(0.35f, M.sclShadow);
        irisColour(C, P, ix, iy, pxU / C.rI, tall, lidK, ic);
        over3(col, ic, irisA);
    }

    // ---- ink: grey; screentone dots in the iris mids only (the white stays clean paper)
    if (C.ink) {
        float L = lumf(col);
        if (M.tone > 0 && irisA > 0) {
            const float cell = clampf(0.045f / pxU, 2.5f, 7.0f);                 // dot pitch in pixels
            const float a = 0.785f;
            const float x = (u * std::cos(a) - v * std::sin(a)) / pxU / cell, y = (u * std::sin(a) + v * std::cos(a)) / pxU / cell;
            const float dx = fractf(x) - 0.5f, dy = fractf(y) - 0.5f;
            const float dotR = std::sqrt(saturate(1.0f - L) * 0.5f);
            const float dotv = aa(dotR - std::sqrt(dx * dx + dy * dy), 1.0f / cell);
            const float toned = 1.0f - dotv;
            const float mid = (L > 0.12f && L < 0.93f) ? 1.0f : 0.0f;
            L = lerpf(L, toned, M.tone * mid * irisA);
        }
        col[0] = col[1] = col[2] = L;
    }

    // ---- wet surface: plate reflection and key-light specular
    const float fres = std::pow(1.0f - z, 4.0f);
    if (env && P.reflect > 0) {
        const float rx = 2 * z * N.x * (I.mirror ? -1.0f : 1.0f), ry = 2 * z * N.y;   // reflected direction (screen)
        float ex, ey;
        I.toScreen(0, C.vc, ex, ey);
        const float span = I.scale * 9.0f;
        float e[3]; env->at(ex - rx * span, ey + ry * span * 0.8f, e);
        const float k = P.reflect * (C.real ? (0.10f + 0.55f * fres) : (0.05f + 0.35f * fres)) * (C.ink ? 0.0f : 1.0f);
        // the eye adds reflected light (screen-like on the dark iris)
        for (int i = 0; i < 3; ++i) col[i] = col[i] + (e[i] - col[i] * e[i]) * k * 1.4f;
    }
    if (P.spec > 0) {
        const V3 L = norm3(v3(C.lightX * 0.55f, C.lightY * 0.55f, 0.9f));
        const V3 H = norm3(v3(L.x, L.y, L.z + 1.0f));
        const float nh = std::max(0.0f, dot3(N, H));
        const float s = std::pow(nh, C.real ? 900.0f : 320.0f) * (C.real ? 1.6f : 0.0f) + std::pow(nh, 40.0f) * 0.06f * (C.ink ? 0 : 1);
        for (int i = 0; i < 3; ++i) col[i] = std::min(1.0f, col[i] + s * P.spec);
    }

    // ---- design highlights (drawn catchlights), riding with the iris
    if (M.nHl > 0 && P.highlights > 0) {
        float icu, icv; irisCentre(C, icu, icv);
        const float follow = C.real ? 0.75f : 1.0f;
        const float bu = lerpf(0.0f, icu, follow), bv = lerpf(C.vc, icv, follow);
        for (int k = 0; k < M.nHl && k < 5; ++k) {
            const Highlight& H = M.hl[k];
            const float hx = bu + H.x * C.rI, hy = bv + H.y * C.rI * tall;
            const float w = std::max(0.01f, H.w * C.rI), hh = std::max(0.01f, (H.h > 0 ? H.h : H.w) * C.rI);
            const float pw2 = pxU * (C.real ? 2.2f : 1.1f) * P.soft;
            float a = hlAlpha(H, u - hx, v - hy, w, hh, pw2);
            a *= H.op * P.highlights;
            if (C.real) a *= 0.85f;
            const float wc[3] = { 1, 1, 1 };
            over3(col, wc, saturate(a));
        }
    }
    std::memcpy(out, col, sizeof(float) * 3);
}

// ------------------------------------------------------------- one eye into a float RGBA buffer
// buf: straight colour + alpha per pixel over the region; dst composite is done by the caller.
struct Canvas {
    int ox = 0, oy = 0, w = 0, h = 0; std::vector<float> c;   // premultiplied rgba over [ox, ox+w) x [oy, oy+h)
    void init(int X, int Y, int W, int H) { ox = X; oy = Y; w = std::max(0, W); h = std::max(0, H); c.assign((size_t)w * h * 4, 0.0f); }
    float* px(int x, int y) { return &c[((size_t)(y - oy) * w + (x - ox)) * 4]; }
    void over(int x, int y, const float* rgb, float a) {
        if (a <= 0) return; float* p = px(x, y); a = std::min(1.0f, a);
        for (int i = 0; i < 3; ++i) p[i] = rgb[i] * a + p[i] * (1 - a);
        p[3] = a + p[3] * (1 - a);
    }
};

inline void drawEye(const Design& D, const Params& P, const Inst& I, const Plate& plate, const Env* env,
                    const Skin& skin, Canvas& cv, int bx0, int by0, int bx1, int by1) {
    EyeCtx C; setupCtx(C, D, P, I);
    const Design& M = C.Dm;
    // blink: the upper lid comes down to the meeting curve, the lower rises a little
    const float bl = saturate(I.blink);
    const Shape& S0 = C.S0;
    const float pxU = 1.0f / I.scale;            // one pixel in eye units
    const float h = S0.Hu + S0.Hl;
    const float lashW = std::max(pxU * 1.2f, M.lashWeight * h * P.lashScale);
    const float gain = lerpf(1.0f, clampf(std::pow(skin.lum / 0.62f, 0.8f), 0.35f, 1.25f), P.match);
    float lashCol[3]; std::memcpy(lashCol, M.lashCol, sizeof(lashCol));
    if (C.ink) lashCol[0] = lashCol[1] = lashCol[2] = 0.04f;
    const float feather = 0.22f;

    for (int y = by0; y < by1; ++y) for (int x = bx0; x < bx1; ++x) {
        const float fx = x + 0.5f, fy = y + 0.5f;
        float u, v; I.toLocal(fx, fy, u, v);
        float rgb[3]; float alpha = 0;
        // Cover Original: rebuilt skin over the actor's eye
        const float cov = skin.cover(fx, fy, feather) * P.cover;
        float base[3]; skin.colour(x, y, base);
        if (P.grain > 0) {
            const float g = (hash2((uint32_t)(x * 7919 + y * 104729), (uint32_t)(P.time * 24.0f + 0.5f) * 31u + P.seed) - 0.5f) * 3.46f * skin.noise * P.grain;
            for (int i = 0; i < 3; ++i) base[i] = saturate(base[i] + g);
        }
        if (cov > 0) cv.over(x, y, base, cov);

        if (u < -1.35f || u > 1.25f) continue;
        const float uc = clampf(u, -1, 1);
        const float yU0 = S0.upper(uc), yL0 = S0.lower(uc);
        const float yM = lerpf(yU0, yL0, 0.78f);
        const float yU = lerpf(yU0, yM, bl), yL = lerpf(yL0, yM, bl * 0.9f);
        const bool inX = u > -1 && u < 1;
        // slope for distance correction
        const float du = 0.01f;
        const float sU = (S0.upper(clampf(uc + du, -1, 1)) - S0.upper(clampf(uc - du, -1, 1))) / (2 * du);
        const float sL = (S0.lower(clampf(uc + du, -1, 1)) - S0.lower(clampf(uc - du, -1, 1))) / (2 * du);
        const float dU = (v - yU) / std::sqrt(1 + sU * sU), dL = (yL - v) / std::sqrt(1 + sL * sL);
        const float aw = pxU * P.soft * (C.real ? 1.3f : 1.0f);
        float open = inX ? std::min(aa(dU, aw), aa(dL, aw)) : 0.0f;
        if (yL - yU < pxU * 0.5f) open = 0;

        // the lid where the eye was (blink): skin with a soft shadow on its lower edge
        const float lidA = inX ? std::min(aa(v - yU0, aw), aa(yU - v, aw)) * aa(yL0 - v, aw) : 0.0f;
        if (lidA > 0) {
            float lc[3]; std::memcpy(lc, base, sizeof(lc));
            const float sh = 0.10f * std::exp(-std::max(0.0f, yU - v) / (h * 0.12f)) * sm01((v - yU0) / (h * 0.25f));
            for (int i = 0; i < 3; ++i) lc[i] *= 1 - sh;
            cv.over(x, y, lc, lidA);
        }
        if (open > 0) {
            float c[3];
            Shape keep = C.S; C.S.Hu = S0.Hu; // shading measures from the moving lid
            shadeOpening(C, P, I, env, u, v + (yU0 - yU) * 0.0f, pxU, c);
            C.S = keep;
            // the upper lid's shadow follows it down
            if (bl > 0) { const float k = 0.4f * bl * std::exp(-std::max(0.0f, v - yU) / (h * 0.25f)); for (int i = 0; i < 3; ++i) c[i] *= 1 - k; }
            for (int i = 0; i < 3; ++i) c[i] = saturate(c[i] * gain);
            cv.over(x, y, c, open);
        }
        // wet line along the lower lid
        if (P.wet > 0 && inX && open > 0 && !C.ink) {
            const float d = std::fabs(v - (yL - pxU * 1.5f));
            const float k = std::exp(-d * d / (pxU * pxU * 2.0f)) * P.wet * 0.35f * (1 - std::fabs(u)) * (1 - bl);
            const float wc[3] = { 1, 1, 1 };
            cv.over(x, y, wc, k);
        }

        // ---- ink: lash line (thicker to the outer corner, a wing past it), spikes, lower line, crease
        float ink = 0;
        {
            // upper lash band above yU
            const float prof = 0.55f + 0.75f * saturate(-uc * 0.6f + 0.4f);
            float tw = lashW * prof * (C.real ? 0.45f : 1.0f);
            float d = yU - v;   // >0 above the lid line
            float band = inX ? std::min(aa(d + pxU * 0.5f, aw), aa(tw - d, aw)) : 0.0f;
            // taper to the inner corner
            band *= sm01((1.0f - uc) / 0.18f);
            // wing past the outer corner
            if (u < -0.92f && !C.real) {
                const float w = (-u - 0.92f) / 0.33f;               // 0..1 along the wing
                if (w < 1) {
                    const float wy = S0.upper(-1) - (1 - bl) * h * 0.08f * w - tw * 0.3f;
                    const float ww = tw * (1 - w) * 0.9f;
                    band = std::max(band, aa(ww * 0.5f - std::fabs(v - wy), aw) * (M.lashWeight > 0.05f ? 1.0f : 0.6f));
                }
            }
            ink = std::max(ink, band * (C.real ? 0.8f : 1.0f));
            // lash clumps flicking out from the outer part of the lid
            if (M.lashCount > 0 && M.lashLen > 0 && !C.real) {
                const int nS = std::min(12, M.lashCount);
                for (int k = 0; k < nS; ++k) {
                    const float t = nS > 1 ? (float)k / (nS - 1) : 0.0f;
                    const float su = -1.0f + 0.66f * std::pow(t, 1.15f) + (rnd(P.seed + 11u, k, 1) - 0.5f) * 0.03f;
                    const float sy = lerpf(S0.upper(su), lerpf(S0.upper(su), S0.lower(su), 0.78f), bl) - tw * 0.55f;
                    const float len = M.lashLen * 2.0f * P.lashScale * (1.0f - 0.5f * t) * (1 - 0.5f * bl);
                    const float ang = lerpf(-2.80f, -1.95f, t);           // left-and-up at the corner, more upright inwards
                    const float ax = std::cos(ang), ay = std::sin(ang);
                    const float dx = u - su, dy = v - sy;
                    const float along = dx * ax + dy * ay;
                    if (along < -tw || along > len) continue;
                    float across = -dx * ay + dy * ax;
                    const float aL = saturate(along / std::max(1e-3f, len));
                    across -= aL * aL * len * 0.28f;                     // the tip curls outward
                    const float wdt = tw * (0.62f - 0.18f * t) * std::pow(1.0f - aL, 1.4f) + pxU * 0.3f;
                    ink = std::max(ink, aa(wdt - std::fabs(across), aw));
                }
            }
            // fine hair lashes for the realistic eyes: clumped, curled, denser and longer to the outer corner
            if (C.real) {
                const int NL = 56;
                for (int k = 0; k < NL; ++k) {
                    const float t = (k + 0.5f) / NL;
                    const int g = k / 3;                                  // clumps of three
                    const float su = -0.99f + 1.78f * std::pow(t, 1.25f) + (rnd(P.seed + 13u, k, 1) - 0.5f) * 0.02f;
                    const float outer = saturate((0.6f - su) / 1.6f);
                    const float sy = lerpf(S0.upper(su), lerpf(S0.upper(su), S0.lower(su), 0.78f), bl) - pxU;
                    const float len = (0.24f + 0.2f * rnd(P.seed + 13u, k, 2)) * h * (0.5f + 0.7f * outer) * P.lashScale * (1 - 0.4f * bl);
                    const float ang = -kPI * 0.5f - 0.85f * outer + (rnd(P.seed + 17u, g, 3) - 0.5f) * 0.35f + (rnd(P.seed + 13u, k, 4) - 0.5f) * 0.12f;
                    const float ax = std::cos(ang), ay = std::sin(ang);
                    const float dx = u - su, dy = v - sy;
                    const float along = dx * ax + dy * ay;
                    if (along < 0 || along > len) continue;
                    const float aL = along / len;
                    float across = -dx * ay + dy * ax + aL * aL * len * 0.35f;   // curls up
                    const float wdt = pxU * (0.75f * (1 - aL) + 0.18f);
                    ink = std::max(ink, aa(wdt - std::fabs(across), pxU) * 0.7f);
                }
                // a few short lower lashes
                for (int k = 0; k < 16; ++k) {
                    const float su = -0.92f + 1.4f * (k + rnd(P.seed + 19u, k, 1) * 0.6f) / 16.0f;
                    const float sy = S0.lower(su) + pxU;
                    const float len = (0.1f + 0.08f * rnd(P.seed + 19u, k, 2)) * h * P.lashScale * M.lashLower * 2.0f;
                    if (len <= pxU) continue;
                    const float ang = kPI * 0.5f + 0.5f * saturate((0.4f - su) / 1.4f);
                    const float ax = std::cos(ang), ay = std::sin(ang);
                    const float dx = u - su, dy = v - sy;
                    const float along = dx * ax + dy * ay;
                    if (along < 0 || along > len) continue;
                    const float across = -dx * ay + dy * ax;
                    ink = std::max(ink, aa(pxU * 0.45f * (1 - along / len) + pxU * 0.12f - std::fabs(across), pxU) * 0.55f * (1 - bl));
                }
            }
            // lower lash line (outer two thirds)
            if (M.lashLower > 0) {
                const float lw = std::max(pxU * 0.8f, lashW * 0.35f * M.lashLower);
                const float d2 = v - yL;
                const float l = std::min(aa(d2 + pxU * 0.3f, aw), aa(lw - d2, aw)) * sm01((0.55f - uc) / 0.5f) * (C.real ? 0.0f : 1.0f);
                ink = std::max(ink, l * M.lashLower * (inX ? 1.0f : 0.0f) * (1 - 0.7f * bl));
                if (C.real && inX) {
                    // the wet lower lid margin: a lighter, pinker band under the opening
                    const float mband = std::min(aa(d2 + pxU * 0.2f, aw), aa(h * 0.07f - d2, aw)) * (1 - std::fabs(uc)) * (1 - bl);
                    const float mc[3] = { std::min(1.0f, base[0] * 1.06f + 0.03f), base[1] * 0.93f, base[2] * 0.92f };
                    cv.over(x, y, mc, mband * 0.6f);
                }
            }
            // crease
            if (M.crease > 0) {
                const float cy = S0.upper(uc) - h * 0.42f - lashW * 0.5f;
                const float lw = std::max(pxU * 0.9f, lashW * 0.25f);
                const float l = aa(lw - std::fabs(v - cy), aw) * sm01((0.75f - std::fabs(uc + 0.15f)) / 0.35f);
                if (C.real) {
                    // a soft fold shadow instead of a line
                    const float k = std::exp(-(v - cy) * (v - cy) / (h * h * 0.02f)) * M.crease * 0.25f * sm01((0.9f - std::fabs(uc)) / 0.4f);
                    const float sc[3] = { base[0] * 0.55f, base[1] * 0.45f, base[2] * 0.42f };
                    cv.over(x, y, sc, k);
                } else ink = std::max(ink, l * M.crease * 0.85f);
            }
        }
        if (ink > 0) {
            float lc[3]; for (int i = 0; i < 3; ++i) lc[i] = lashCol[i] * gain;
            cv.over(x, y, lc, ink);
        }
        (void)alpha; (void)rgb;
    }
}

// ------------------------------------------------------------- tracker
// Normalised cross-correlation of a luminance patch, frame to frame from the
// reference frame, matched against both the reference patch and the last
// frame's patch (so it follows slow changes without drifting).
struct Lum {
    int w = 0, h = 0, f = 1; std::vector<float> L;
    void build(const Plate& P, int factor) {
        f = std::max(1, factor); w = std::max(1, P.w / f); h = std::max(1, P.h / f);
        L.assign((size_t)w * h, 0.0f);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            float s = 0; int n = 0;
            for (int j = 0; j < f; ++j) for (int i = 0; i < f; ++i) { const PF_Pixel& p = P.at(x * f + i, y * f + j); s += 0.299f * p.red + 0.587f * p.green + 0.114f * p.blue; ++n; }
            L[(size_t)y * w + x] = s / (255.0f * n);
        }
    }
    float at(int x, int y) const { x = std::min(std::max(x, 0), w - 1); y = std::min(std::max(y, 0), h - 1); return L[(size_t)y * w + x]; }
    float bil(float x, float y) const {
        const int x0 = (int)std::floor(x), y0 = (int)std::floor(y); const float fx = x - x0, fy = y - y0;
        return lerpf(lerpf(at(x0, y0), at(x0 + 1, y0), fx), lerpf(at(x0, y0 + 1), at(x0 + 1, y0 + 1), fx), fy);
    }
};

struct Patch {
    int hw = 8, hh = 5; std::vector<float> v; float mean = 0, sd = 1;
    void grab(const Lum& L, float cx, float cy) {   // cx, cy in Lum pixels
        v.resize((size_t)(2 * hw + 1) * (2 * hh + 1));
        double s = 0, s2 = 0; size_t k = 0;
        for (int j = -hh; j <= hh; ++j) for (int i = -hw; i <= hw; ++i) { const float a = L.bil(cx + i, cy + j); v[k++] = a; s += a; s2 += a * a; }
        const double n = (double)v.size();
        mean = (float)(s / n); sd = (float)std::sqrt(std::max(1e-9, s2 / n - (s / n) * (s / n)));
    }
};

inline float ncc(const Lum& L, const Patch& T, int cx, int cy) {
    double s = 0, s2 = 0, st = 0; size_t k = 0;
    for (int j = -T.hh; j <= T.hh; ++j) for (int i = -T.hw; i <= T.hw; ++i) {
        const float a = L.at(cx + i, cy + j); const float t = T.v[k++] - T.mean;
        s += a; s2 += a * a; st += a * t;
    }
    const double n = (double)T.v.size();
    const double m = s / n, sd = std::sqrt(std::max(1e-9, s2 / n - m * m));
    return (float)(st / (n * sd * T.sd));
}

// best match of T (and Tprev) around (px, py) within r Lum pixels; subpixel
inline void match(const Lum& L, const Patch& T, const Patch* Tp, float px, float py, int r, float& ox, float& oy, float& score) {
    const int cx = (int)std::lround(px), cy = (int)std::lround(py);
    std::vector<float> S((size_t)(2 * r + 1) * (2 * r + 1), -2.0f);
    float best = -3; int bi = 0, bj = 0;
    for (int j = -r; j <= r; ++j) for (int i = -r; i <= r; ++i) {
        float s = ncc(L, T, cx + i, cy + j);
        if (Tp) s = 0.6f * s + 0.4f * ncc(L, *Tp, cx + i, cy + j);
        // gentle prior towards no motion
        s -= 0.0008f * (i * i + j * j) / std::max(1, r);
        S[(size_t)(j + r) * (2 * r + 1) + (i + r)] = s;
        if (s > best) { best = s; bi = i; bj = j; }
    }
    auto at = [&](int i, int j) { i = std::min(std::max(i, -r), r); j = std::min(std::max(j, -r), r); return S[(size_t)(j + r) * (2 * r + 1) + (i + r)]; };
    float sx = 0, sy = 0;
    if (bi > -r && bi < r) { const float a = at(bi - 1, bj), b = at(bi, bj), c = at(bi + 1, bj); const float d = a - 2 * b + c; if (d < -1e-6f) sx = clampf(0.5f * (a - c) / d, -0.5f, 0.5f); }
    if (bj > -r && bj < r) { const float a = at(bi, bj - 1), b = at(bi, bj), c = at(bi, bj + 1); const float d = a - 2 * b + c; if (d < -1e-6f) sy = clampf(0.5f * (a - c) / d, -0.5f, 0.5f); }
    ox = cx + bi + sx; oy = cy + bj + sy; score = best;
}

struct TrackPath {                 // positions per frame offset from the reference frame
    std::vector<float> fwd, bwd;   // x1,y1,x2,y2 per step (fwd[0..] = ref+1.., bwd = ref-1..)
    std::vector<Patch> lastF, lastB;
    size_t key = 0;
    bool seeded = false;
    float sx1 = 0, sy1 = 0, sx2 = 0, sy2 = 0;
};

class TrackCache {
public:
    static TrackCache& get() { static TrackCache c; return c; }
    std::mutex m;
    std::map<uintptr_t, TrackPath> paths;
};

// ------------------------------------------------------------- tracker run
// getLum(k, Lum&, factor) fills the luminance of frame k (false if missing).
// Returns tracked centres for frame curK in out[4] (x1,y1,x2,y2).
struct TrackSpec {
    int refK = 0, curK = 0, nEyes = 2;
    float s[4] = { 0, 0, 0, 0 };     // seeds at the reference frame (buffer px)
    float eyeW = 180, searchPx = 40, patch = 1.0f;
    int maxSteps = 3000;
};

template <class GetLum>
inline bool trackEyes(uintptr_t inst, const TrackSpec& T, GetLum getLum, float* out, float* outScore = nullptr) {
    for (int i = 0; i < 4; ++i) out[i] = T.s[i];
    if (T.curK == T.refK) return true;
    const int f = std::max(1, std::min(6, (int)std::lround(T.eyeW / 80.0f)));
    const int hw = std::max(4, (int)std::lround(T.eyeW * T.patch * 0.5f / f));
    const int hh = std::max(3, (int)std::lround(hw * 0.6f));
    const int r = std::max(2, std::min(48, (int)std::lround(T.searchPx / f)));
    size_t key = 1469598103934665603ull;
    auto mixk = [&](double v) { key = (key ^ std::hash<long long>()((long long)std::llround(v * 64))) * 1099511628211ull; };
    mixk(T.refK); mixk(T.nEyes); for (float v : T.s) mixk(v); mixk(f); mixk(hw); mixk(hh); mixk(r);

    TrackCache& TC = TrackCache::get();
    std::lock_guard<std::mutex> lock(TC.m);
    TrackPath& P = TC.paths[inst];
    if (P.key != key) { P = TrackPath(); P.key = key; }
    const bool fwd = T.curK > T.refK;
    std::vector<float>& path = fwd ? P.fwd : P.bwd;
    std::vector<Patch>& last = fwd ? P.lastF : P.lastB;
    const int need = std::min(T.maxSteps, std::abs(T.curK - T.refK));
    static thread_local std::vector<Patch> refPatch;
    // reference patches (rebuilt when the path is empty)
    std::vector<Patch>& RP = fwd ? P.lastF : P.lastB;
    (void)RP;
    if (P.fwd.empty() && P.bwd.empty() && !P.seeded) P.seeded = true;
    // the reference patches live at index [nEyes..2*nEyes) of 'last'
    if (last.size() != (size_t)(2 * T.nEyes)) {
        Lum L0; if (!getLum(T.refK, L0, f)) return false;
        last.assign((size_t)(2 * T.nEyes), Patch());
        for (int e = 0; e < T.nEyes; ++e) {
            Patch p; p.hw = hw; p.hh = hh; p.grab(L0, T.s[e * 2] / f - 0.5f + 0.5f / f, T.s[e * 2 + 1] / f - 0.5f + 0.5f / f);
            last[e] = p; last[T.nEyes + e] = p;
        }
        path.clear();
    }
    float cur[4]; for (int i = 0; i < 4; ++i) cur[i] = T.s[i];
    if (!path.empty()) for (int i = 0; i < 4; ++i) cur[i] = path[path.size() - 4 + i];
    float worst = 1;
    while ((int)(path.size() / 4) < need) {
        const int step = (int)(path.size() / 4) + 1;
        const int k = T.refK + (fwd ? step : -step);
        Lum L; if (!getLum(k, L, f)) { for (int i = 0; i < 4; ++i) path.push_back(cur[i]); continue; }
        for (int e = 0; e < T.nEyes; ++e) {
            float ox, oy, sc;
            const float px = cur[e * 2] / f - 0.5f + 0.5f / f, py = cur[e * 2 + 1] / f - 0.5f + 0.5f / f;
            match(L, last[T.nEyes + e], &last[e], px, py, r, ox, oy, sc);
            worst = std::min(worst, sc);
            if (sc > 0.2f) { cur[e * 2] = (ox + 0.5f - 0.5f / f) * f; cur[e * 2 + 1] = (oy + 0.5f - 0.5f / f) * f; }
            Patch p; p.hw = hw; p.hh = hh; p.grab(L, (cur[e * 2]) / f - 0.5f + 0.5f / f, cur[e * 2 + 1] / f - 0.5f + 0.5f / f);
            last[e] = p;
        }
        for (int i = 0; i < 4; ++i) path.push_back(cur[i]);
    }
    const size_t at = (size_t)(need - 1) * 4;
    for (int i = 0; i < 4; ++i) out[i] = path[at + i];
    if (outScore) *outScore = worst;
    return true;
}

// ------------------------------------------------------------- one frame
struct FrameEyes {
    float pos[4] = { 0, 0, 0, 0 };   // eye centres now (buffer px)
    float roll = 0;                  // extra head roll (deg) from the tracker
    float scale = 1;                 // extra size from the tracker
    bool tracked = false; float patchW = 0, patchH = 0;
};

// one eye to draw: where it is on screen and how wide
struct EyeJob { Inst I; float width; };

inline PF_Pixel* outRow(PF_Pixel* base, int rb, int y) { return reinterpret_cast<PF_Pixel*>(reinterpret_cast<char*>(base) + (size_t)y * rb); }

// premultiplied float canvas over the straight 8-bit output
inline void compositeCanvas(Canvas& cv, PF_Pixel* outBase, int outRB, float op) {
    for (int y = cv.oy; y < cv.oy + cv.h; ++y) {
        PF_Pixel* o = outRow(outBase, outRB, y);
        for (int x = cv.ox; x < cv.ox + cv.w; ++x) {
            const float* c = cv.px(x, y);
            const float a = c[3] * op;
            if (a <= 0) continue;
            PF_Pixel& q = o[x];
            const float A = q.alpha / 255.0f;
            const float outA = a + A * (1 - a);
            float rgb[3] = { q.red / 255.0f * A, q.green / 255.0f * A, q.blue / 255.0f * A };
            for (int i = 0; i < 3; ++i) rgb[i] = c[i] * op + rgb[i] * (1 - a);
            const float inv = outA > 1e-5f ? 1.0f / outA : 0.0f;
            q.alpha = to8x(outA * 255.0f);
            q.red = to8x(rgb[0] * inv * 255.0f); q.green = to8x(rgb[1] * inv * 255.0f); q.blue = to8x(rgb[2] * inv * 255.0f);
        }
    }
}

inline void copyPlate(const Params& P, const Plate& src, PF_Pixel* outBase, int outRB) {
    for (int y = 0; y < src.h; ++y) {
        PF_Pixel* o = outRow(outBase, outRB, y);
        for (int x = 0; x < src.w; ++x) { o[x] = src.at(x, y); if (P.output == OU_EYE_ONLY) o[x].alpha = o[x].red = o[x].green = o[x].blue = 0; }
    }
}

// draw whole designed eyes (cover, lids, lashes, eyeball) at the given places
inline void drawJobs(const Params& P, const Plate& src, PF_Pixel* outBase, int outRB, const std::vector<EyeJob>& jobs) {
    const int W = src.w, H = src.h;
    const int n = numDesigns();
    const Design& D = kDesigns[std::min(std::max(P.design, 1), n) - 1];
    Env env; if (P.reflect > 0) env.build(src);
    for (const EyeJob& J : jobs) {
        const Inst& I = J.I; const float width = J.width;
        // skin from a ring round the old eye
        Skin skin;
        const float hx = P.coverSize * width * 0.5f, hy = hx * 0.52f;
        const float R = std::max(hx * 1.3f, width * 0.85f);
        const int x0 = std::max(0, (int)std::floor(I.cx - R)), x1 = std::min(W, (int)std::ceil(I.cx + R));
        const int y0 = std::max(0, (int)std::floor(I.cy - R)), y1 = std::min(H, (int)std::ceil(I.cy + R));
        if (x1 <= x0 || y1 <= y0) continue;
        skin.build(src, I.cx, I.cy + width * 0.03f, hx, hy, I.cs, I.sn, x0, y0, x1, y1);
        Canvas cv; cv.init(x0, y0, x1 - x0, y1 - y0);
        drawEye(D, P, I, src, P.reflect > 0 ? &env : nullptr, skin, cv, x0, y0, x1, y1);
        compositeCanvas(cv, outBase, outRB, saturate(P.opacity) * (P.output == OU_TRACKER ? 0.55f : 1.0f));
    }
}

// gaze for the look mode (before mirroring), -1..1 scaled by Look Range
inline void lookFor(const Params& P, float cx, float cy, float width, float cs, float sn, float& lx, float& ly) {
    lx = ly = 0;
    if (P.lookMode == LK_GLANCE) glanceAt(P, P.time, lx, ly);
    if (P.lookMode == LK_POINT) {
        const float dx = P.lookX - cx, dy = P.lookY - cy;
        const float ux = (dx * cs + dy * sn) / (width * 2.5f), uy = (-dx * sn + dy * cs) / (width * 2.5f);
        const float m = std::sqrt(ux * ux + uy * uy);
        lx = m > 1 ? ux / m : ux; ly = m > 1 ? uy / m : uy;
    }
    lx *= P.range; ly *= P.range;
}

inline void renderFrame(const Params& P, const Plate& src, PF_Pixel* outBase, int outRB, const FrameEyes& F) {
    const int W = src.w, H = src.h;
    copyPlate(P, src, outBase, outRB);
    const float blink = std::max(saturate(P.blink), autoBlinkAt(P, P.time));
    const float rollDeg = P.tilt + F.roll;
    const float rr = rollDeg * kPI / 180.0f, cs = std::cos(rr), sn = std::sin(rr);
    const int nE = P.eyes == EY_ONE ? 1 : 2;
    std::vector<EyeJob> jobs;
    for (int e = 0; e < nE; ++e) {
        EyeJob J; Inst& I = J.I;
        I.cx = F.pos[e * 2]; I.cy = F.pos[e * 2 + 1];
        J.width = std::max(4.0f, P.width * (e == 1 ? P.eye2Size : 1.0f) * F.scale);
        I.scale = J.width * 0.5f; I.cs = cs; I.sn = sn;
        I.mirror = (e == 1) && P.mirror;
        float lx, ly; lookFor(P, I.cx, I.cy, J.width, cs, sn, lx, ly);
        I.gx = I.mirror ? -lx : lx; I.gy = ly;
        I.blink = blink;
        jobs.push_back(J);
    }
    drawJobs(P, src, outBase, outRB, jobs);
    if (P.output == OU_TRACKER) {
        auto put = [&](int x, int y, int r, int g, int b) { if (x < 0 || y < 0 || x >= W || y >= H) return; PF_Pixel& q = outRow(outBase, outRB, y)[x]; q.alpha = 255; q.red = (A_u_char)r; q.green = (A_u_char)g; q.blue = (A_u_char)b; };
        const int t = std::max(1, (int)std::lround(P.pxScale * 2));
        for (int e = 0; e < nE; ++e) {
            const int cx = (int)std::lround(F.pos[e * 2]), cy = (int)std::lround(F.pos[e * 2 + 1]);
            const int hw = (int)std::lround(F.patchW * 0.5f), hh = (int)std::lround(F.patchH * 0.5f);
            for (int k = -hw; k <= hw; ++k) for (int j = 0; j < t; ++j) { put(cx + k, cy - hh + j, 80, 255, 120); put(cx + k, cy + hh - j, 80, 255, 120); }
            for (int k = -hh; k <= hh; ++k) for (int j = 0; j < t; ++j) { put(cx - hw + j, cy + k, 80, 255, 120); put(cx + hw - j, cy + k, 80, 255, 120); }
            for (int k = -8 * t; k <= 8 * t; ++k) for (int j = 0; j < t; ++j) { put(cx + k, cy + j, 255, 230, 60); put(cx + j, cy + k, 255, 230, 60); }
        }
    }
}

}  // namespace eyesw
}  // namespace ztfx
