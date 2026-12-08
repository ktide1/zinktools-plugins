/*
 * ZTFX_MangaPanelSwap.h - the whole of ZT Manga Panel Swap: a pose-to-pose
 * transition printed as a black-and-white manga page.
 *
 * Shared by ZT_MangaPanelSwap.cpp and tests/mangapanelswap_preview.cpp, so the
 * offline preview runs the very code the plugin runs. Portable C++17, CPU
 * only, no file or network I/O, no state between frames: every frame is a pure
 * function of (the two drawings, the parameters, the frame number).
 *
 * HOW IT WORKS
 *
 * 1. Print conversion. Each pose is turned into three fields at layer size:
 *      alpha  the drawing's coverage
 *      tone   its luminance over paper white, lightly smoothed
 *      ink    a line field whose 0.5 iso-line is the edge of an ink stroke:
 *             inner lines from a difference of gaussians of the tone (the dark
 *             side of every edge, the art's own line work), the silhouette from
 *             the gradient of the blurred alpha (a heavier outer contour). A slow
 *             noise moves the threshold and the contour weight a little, like
 *             pen pressure, so the line weight varies.
 *    Sampling re-thresholds the ink field at 0.5, so lines stay crisp even in a
 *    3x close-up. Tone is printed as a page: solid blacks below the black level,
 *    then flat screentone patches (AM dots on a rotated grid, 45 degrees by
 *    default), or a gradient tone, or pen hatching, or line art only. Dots live
 *    in PANEL space, not image space, so a zoomed close-up keeps the same dot
 *    pitch, as print does. One hue can be kept in colour (the accent).
 *
 * 2. The page. A seeded layout cuts the frame into 3-7 convex panels with
 *    half-planes: Vertical Strips, Diagonal Slash, Grid, or Action Burst
 *    (wedges from a point near the character). Each panel is drawn by its
 *    signed distance to its own edges, so the white gutter (inner edges half a
 *    gutter, the page edge a whole one) and the black border are exact and
 *    antialiased at any size.
 *
 * 3. The move (p = 0 .. 1 over Duration):
 *      0.00-0.06  the colour frame is printed (colour -> manga)
 *      0.06-0.15  the frame cracks into panels: gutters open, pieces jolt apart
 *                 (an inverted impact frame on the first crack, if on)
 *      0.15-0.47  wave A: panel after panel slams in, in manga reading order
 *                 (right to left, top to bottom), each a different crop of
 *                 pose A (close-up on the face, mid, full) with focus lines /
 *                 action lines / sparkle tone and an SFX burst behind
 *      0.48-0.79  wave B: the same with crops of pose B, from new directions
 *      0.80-0.90  the B panels recompose: their crops widen back to the frame,
 *                 the gutters close, one full frame of pose B
 *      0.90-1.00  the print fades back to full colour (unless Stay Manga)
 *    Each slam is eased in, hits, overshoots and settles; the landing drawing
 *    shakes the page. The whole thing is shot on 1s, 2s or 3s at 24 fps,
 *    whatever the comp rate, and the speed lines are redrawn every drawing.
 *
 * Coordinates: "layer space" is the input layer's pixel grid at the current
 * resolution, pixel (x, y) at integer (x, y). Every pixel-valued parameter in
 * MangaParams is in FULL-resolution pixels and is multiplied by ds here.
 */

#pragma once
#include "ZTFX_Common.h"

#include <cfloat>

namespace ztmanga {

using namespace ztfx;

enum { MPS_PLAY_AUTO = 1, MPS_PLAY_PROGRESS, MPS_PLAY_LOOP };
enum { MPS_PRESET_SHONEN = 1, MPS_PRESET_SHOJO, MPS_PRESET_STRIPS, MPS_PRESET_BURST, MPS_PRESET_GRID, MPS_PRESET_INK };
constexpr int MPS_PRESET_COUNT = 6;
enum { MPS_LAYOUT_PRESET = 1, MPS_LAYOUT_STRIPS, MPS_LAYOUT_SLASH, MPS_LAYOUT_GRID, MPS_LAYOUT_BURST };
enum { MPS_COUNT_PRESET = 1 };          // popup 2..6 -> 3..7 panels
enum { MPS_TONE_PRESET = 1, MPS_TONE_FLAT, MPS_TONE_GRADIENT, MPS_TONE_HATCH, MPS_TONE_NONE };
enum { MPS_LINES_PRESET = 1, MPS_LINES_FOCUS, MPS_LINES_ACTION, MPS_LINES_SPARKLE, MPS_LINES_NONE };
enum { MPS_SW_PRESET = 1, MPS_SW_ON, MPS_SW_OFF };
constexpr float MPS_ANIM_FPS = 24.0f;   // timing is in frames at 24 fps, whatever the comp rate

// ------------------------------------------------------------------ params
// The default member initialisers ARE the plugin defaults: ParamsSetup reads
// them from a default-constructed MangaParams.
struct MangaParams {
    int   preset = MPS_PRESET_SHONEN;
    int   play = MPS_PLAY_AUTO;
    float progress = 0.5f;          // 0..1 (Play = Progress %)
    float durationFrames = 60.0f;   // frames @24 of the whole transition
    int   heldOn = 2;               // 1, 2 or 3 (2 = follow the preset)
    float holdFrames = 12.0f;       // frames @24 each pose holds in Loop A-B-A
    bool  stayManga = false;
    float colourReturn = 1.0f;      // 0..1 how much colour comes back at the end

    int   panelCount = MPS_COUNT_PRESET;
    int   layout = MPS_LAYOUT_PRESET;
    float gutter = 16.0f;           // px, x the preset's gutter scale
    float border = 5.0f;            // px, x the preset's border scale
    float overshoot = 1.0f;         // x the preset's slam overshoot
    float stagger = 1.0f;           // x the preset's panel-to-panel offset
    int   impact = MPS_SW_PRESET;
    float shake = 1.0f;             // x the preset's page shake
    int   seed = 1;

    float lineThreshold = 0.35f;    // 0 (every edge) .. 1 (only the strongest)
    float lineWeight = 1.5f;        // px, inner lines
    float outlineWeight = 4.0f;     // px, silhouette contour
    float blacks = 0.5f;            // 0..1 how much goes solid black

    int   toneStyle = MPS_TONE_PRESET;
    float dotSize = 8.0f;           // px, screen pitch (60-85 lpi on a 1080 page)
    float screenAngle = 45.0f;      // degrees
    float toneContrast = 0.5f;      // 0..1

    int   lines = MPS_LINES_PRESET;
    float linesAmount = 1.0f;       // 0..2
    float linesDensity = 1.0f;      // 0.25..3
    int   burst = MPS_SW_PRESET;

    bool  accentOn = false;
    float accentHue = 0.0f;         // degrees, 0 = red
    float accentRange = 24.0f;      // degrees either side

    // test hook (the preview harness only; the plugin never sets it)
    float testForceP = -1.0f;       // >= 0: the transition sits at this progress
};

// ----------------------------------------------------------------- presets
struct MangaPresetRow {
    int   layout, count, heldOn, tone, lines, burst, impact;
    float overshoot, stagger, shake, tilt, lineMul, gutterMul, borderMul, slide;
};

inline const MangaPresetRow& mangaPresetRow(int preset) {
    static const MangaPresetRow T[MPS_PRESET_COUNT] = {
        // layout             n  held tone                lines                burst impact  ov     stag  shake tilt  line  gut   bord  slide
        { MPS_LAYOUT_SLASH,   5, 2, MPS_TONE_FLAT,     MPS_LINES_FOCUS,    1, 1,   0.22f, 1.00f, 1.0f, 6.0f, 1.10f, 1.0f, 1.0f, 0.085f },  // Shonen Slam
        { MPS_LAYOUT_GRID,    4, 2, MPS_TONE_GRADIENT, MPS_LINES_SPARKLE,  0, 0,   0.05f, 1.00f, 0.0f, 0.0f, 0.75f, 1.5f, 0.5f, 0.120f },  // Shojo Soft
        { MPS_LAYOUT_STRIPS,  5, 2, MPS_TONE_FLAT,     MPS_LINES_ACTION,   0, 0,   0.16f, 0.85f, 0.6f, 0.0f, 1.00f, 1.0f, 1.0f, 0.080f },  // Vertical Strips
        { MPS_LAYOUT_BURST,   6, 2, MPS_TONE_FLAT,     MPS_LINES_FOCUS,    1, 1,   0.26f, 0.90f, 1.4f, 8.0f, 1.15f, 0.9f, 1.2f, 0.080f },  // Action Burst
        { MPS_LAYOUT_GRID,    6, 2, MPS_TONE_FLAT,     MPS_LINES_FOCUS,    0, 0,   0.14f, 1.00f, 0.5f, 3.0f, 1.00f, 1.0f, 1.0f, 0.090f },  // Grid Reveal
        { MPS_LAYOUT_SLASH,   4, 3, MPS_TONE_HATCH,    MPS_LINES_ACTION,   0, 1,   0.18f, 1.00f, 0.8f, 4.0f, 1.25f, 1.0f, 1.2f, 0.090f },  // Ink Only
    };
    return T[std::min(MPS_PRESET_COUNT, std::max(1, preset)) - 1];
}

// What a frame actually uses, after the preset is applied.
struct MangaLook {
    int   layout = MPS_LAYOUT_SLASH;
    int   count = 5;
    int   heldOn = 2;
    int   tone = MPS_TONE_FLAT;
    int   lines = MPS_LINES_FOCUS;
    bool  burst = true;
    bool  impact = true;
    float ov = 0.2f;
    float staggerK = 1.0f;
    float shake = 1.0f;
    float tiltDeg = 6.0f;
    float lineMul = 1.0f;
    float gutterPx = 16.0f;         // full-res px
    float borderPx = 5.0f;          // full-res px
    float slide = 0.085f;           // one slam, in p units
};

// The preset is a starting point. Popups follow it while on "From Preset";
// Held On follows it while left at its default (2s); Overshoot, Stagger,
// Shake, Gutter and Border scale it.
inline MangaLook mangaResolve(const MangaParams& P) {
    const MangaPresetRow& R = mangaPresetRow(P.preset);
    const MangaParams D;
    MangaLook L;
    L.layout = (P.layout > MPS_LAYOUT_PRESET) ? P.layout : R.layout;
    L.count  = (P.panelCount > MPS_COUNT_PRESET) ? (P.panelCount + 1) : R.count;
    L.count  = std::min(7, std::max(3, L.count));
    L.heldOn = (P.heldOn == D.heldOn) ? R.heldOn : P.heldOn;
    L.heldOn = std::min(3, std::max(1, L.heldOn));
    L.tone   = (P.toneStyle > MPS_TONE_PRESET) ? P.toneStyle : R.tone;
    L.lines  = (P.lines > MPS_LINES_PRESET) ? P.lines : R.lines;
    L.burst  = (P.burst == MPS_SW_PRESET) ? (R.burst != 0) : (P.burst == MPS_SW_ON);
    L.impact = (P.impact == MPS_SW_PRESET) ? (R.impact != 0) : (P.impact == MPS_SW_ON);
    L.ov       = clampf(R.overshoot * std::max(0.0f, P.overshoot), 0.0f, 0.8f);
    L.staggerK = clampf(R.stagger * std::max(0.0f, P.stagger), 0.0f, 1.0f);
    L.shake    = R.shake * std::max(0.0f, P.shake);
    L.tiltDeg  = R.tilt;
    L.lineMul  = R.lineMul;
    L.gutterPx = std::max(0.0f, P.gutter) * R.gutterMul;
    L.borderPx = std::max(0.0f, P.border) * R.borderMul;
    L.slide    = R.slide;
    return L;
}

// ------------------------------------------------------------------- clock
struct MangaClock {
    double    p = 0.0;          // 0 = pose A at rest .. 1 = pose B at rest
    double    dur = 60.0;       // frames @24
    bool      inTrans = false;
    bool      swap = false;     // Loop A-B-A return leg: B is the start pose
    long long drawing = 0;      // index of the drawing (seeds the boil)
    int       H = 2;            // held on
};

inline long long mpsFloorDiv(long long a, long long b) {
    long long q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) --q;
    return q;
}

// frame24 = (time - Start) * 24, fractional allowed.
inline MangaClock mangaClock(const MangaParams& P, const MangaLook& L, double frame24) {
    MangaClock C;
    const long long H = std::max(1, L.heldOn);
    C.H = (int)H;
    const long long n = (long long)std::floor(frame24 + 1e-4);
    const long long k = mpsFloorDiv(n, H);
    const double fq = (double)(k * H);        // the drawing this frame shows
    C.drawing = k;
    const double dur = std::max(1.0, (double)std::floor(P.durationFrames + 0.5f));
    C.dur = dur;
    if (P.testForceP >= 0.0f) {
        C.p = saturate(P.testForceP);
        C.drawing = (long long)std::floor(C.p * dur / (double)H);
    } else if (P.play == MPS_PLAY_PROGRESS) {
        C.p = saturate(P.progress);
        C.drawing = (long long)std::floor(C.p * dur / (double)H);
    } else if (P.play == MPS_PLAY_LOOP) {
        const double hold = std::max(0.0, (double)std::floor(P.holdFrames + 0.5f));
        const double per = 2.0 * (dur + hold);
        double m = std::fmod(fq, per);
        if (m < 0) m += per;
        if (m < hold)                  { C.p = 0.0; }
        else if (m < hold + dur)       { C.p = (m - hold) / dur; }
        else if (m < 2.0 * hold + dur) { C.p = 1.0; }
        else                           { C.p = (m - 2.0 * hold - dur) / dur; C.swap = true; }
    } else {
        C.p = fq / dur;
    }
    C.p = std::min(1.0, std::max(0.0, C.p));
    C.inTrans = (C.p > 0.0 && C.p < 1.0);
    return C;
}

// The phase table (p units).
constexpr double MPS_T_PRINT1 = 0.06;
constexpr double MPS_T_BREAK0 = 0.06, MPS_T_BREAK1 = 0.15;
constexpr double MPS_T_A0 = 0.15, MPS_T_A1 = 0.47;
constexpr double MPS_T_B0 = 0.48, MPS_T_B1 = 0.79;
constexpr double MPS_T_R0 = 0.80, MPS_T_R1 = 0.90;
constexpr double MPS_T_C0 = 0.90, MPS_T_C1 = 1.00;

// ----------------------------------------------------------- motion curves
inline float mpsSeg(double p, double a, double b) {
    if (b <= a) return p >= b ? 1.0f : 0.0f;
    return saturate((float)((p - a) / (b - a)));
}
inline float mpsSmooth(float x) { x = saturate(x); return x * x * (3.0f - 2.0f * x); }
// A slam: accelerates in (x^1.6), hits at b overshooting by ov, one damped
// swing back to exactly 1 at 1.
inline float mpsSlam(float t, float b, float ov) {
    if (t <= 0.0f) return 0.0f;
    if (t < b) return std::pow(t / b, 1.6f) * (1.0f + ov);
    if (t < 1.0f && ov > 0.0f) {
        const float y = (t - b) / (1.0f - b);
        return 1.0f + ov * std::cos(1.5f * kPI * y) * (1.0f - y) * (1.0f - y);
    }
    return 1.0f;
}
constexpr float MPS_SLAM_HIT = 0.55f;

// ------------------------------------------------------------------ layout
struct MangaSlot {
    std::vector<float> nx, ny, c;           // inside: nx*x + ny*y - c >= 0
    std::vector<uint8_t> outer;             // the page edge (whole gutter) or a cut (half)
    std::vector<float> vx, vy;              // the polygon
    float cx = 0, cy = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0, area = 0;
    int   order = 0;
    float dAx = 1, dAy = 0, distA = 0;      // wave A slides in along -dA from +dA*distA
    float dBx = 0, dBy = 1, distB = 0;
    int   shotA = 0, shotB = 1;             // 0 close-up, 1 mid, 2 full
    bool  burstA = false, burstB = false;
    float tiltA = 0, tiltB = 0;             // degrees
};

namespace detail {

inline void clipPoly(std::vector<float>& xs, std::vector<float>& ys, float nx, float ny, float c) {
    std::vector<float> ox, oy;
    const size_t n = xs.size();
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        const float fi = nx * xs[i] + ny * ys[i] - c, fj = nx * xs[j] + ny * ys[j] - c;
        if (fi >= 0) { ox.push_back(xs[i]); oy.push_back(ys[i]); }
        if ((fi >= 0) != (fj >= 0)) {
            const float t = fi / (fi - fj);
            ox.push_back(xs[i] + t * (xs[j] - xs[i]));
            oy.push_back(ys[i] + t * (ys[j] - ys[i]));
        }
    }
    xs.swap(ox); ys.swap(oy);
}

// Half-plane through (ax,ay)-(bx,by), oriented so (rx,ry) is inside.
inline void addCut(MangaSlot& s, float ax, float ay, float bx, float by, float rx, float ry, bool outer = false) {
    float nx = -(by - ay), ny = bx - ax;
    const float l = std::sqrt(nx * nx + ny * ny);
    if (l < 1e-6f) return;
    nx /= l; ny /= l;
    float c = nx * ax + ny * ay;
    if (nx * rx + ny * ry - c < 0) { nx = -nx; ny = -ny; c = -c; }
    s.nx.push_back(nx); s.ny.push_back(ny); s.c.push_back(c); s.outer.push_back(outer ? 1 : 0);
}

inline void finishSlot(MangaSlot& s, float W, float H) {
    s.vx = { 0, W, W, 0 };
    s.vy = { 0, 0, H, H };
    for (size_t i = 0; i < s.nx.size(); ++i) clipPoly(s.vx, s.vy, s.nx[i], s.ny[i], s.c[i]);
    // the page edges themselves
    addCut(s, 0, 0, W, 0, W * 0.5f, H * 0.5f, true);
    addCut(s, W, 0, W, H, W * 0.5f, H * 0.5f, true);
    addCut(s, W, H, 0, H, W * 0.5f, H * 0.5f, true);
    addCut(s, 0, H, 0, 0, W * 0.5f, H * 0.5f, true);
    // centroid, area, bbox
    double A = 0, cx = 0, cy = 0;
    const size_t n = s.vx.size();
    s.x0 = s.y0 = 1e30f; s.x1 = s.y1 = -1e30f;
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        const double cr = (double)s.vx[i] * s.vy[j] - (double)s.vx[j] * s.vy[i];
        A += cr; cx += (s.vx[i] + s.vx[j]) * cr; cy += (s.vy[i] + s.vy[j]) * cr;
        s.x0 = std::min(s.x0, s.vx[i]); s.x1 = std::max(s.x1, s.vx[i]);
        s.y0 = std::min(s.y0, s.vy[i]); s.y1 = std::max(s.y1, s.vy[i]);
    }
    if (std::fabs(A) > 1e-6 && n >= 3) {
        s.cx = (float)(cx / (3.0 * A)); s.cy = (float)(cy / (3.0 * A)); s.area = (float)std::fabs(0.5 * A);
    } else {
        s.cx = 0.5f * (s.x0 + s.x1); s.cy = 0.5f * (s.y0 + s.y1); s.area = 0;
    }
}

inline float extentAlong(const MangaSlot& s, float dx, float dy) {
    float lo = 1e30f, hi = -1e30f;
    for (size_t i = 0; i < s.vx.size(); ++i) {
        const float v = s.vx[i] * dx + s.vy[i] * dy;
        lo = std::min(lo, v); hi = std::max(hi, v);
    }
    return hi > lo ? hi - lo : 0.0f;
}

}   // namespace detail

// Cut a W x H page into L.count panels. (fcx, fcy): where the character is
// (the Action Burst centre). Deterministic in the seed.
inline void mangaLayout(float W, float H, float fcx, float fcy, const MangaLook& L, int seed,
                        std::vector<MangaSlot>& out) {
    using namespace detail;
    out.clear();
    const int N = L.count;
    const uint32_t sd = (uint32_t)seed * 2654435761u + 17u;
    auto rnd = [&](int i) -> float { return hash2((uint32_t)i * 7919u + 3u, sd); };   // [0,1)
    auto sgn = [&](int i) -> float { return rnd(i) * 2.0f - 1.0f; };                  // [-1,1)

    if (L.layout == MPS_LAYOUT_STRIPS) {
        std::vector<float> xt(N + 1), xb(N + 1);
        for (int i = 0; i <= N; ++i) {
            const float base = W * (float)i / N;
            const float j = (i == 0 || i == N) ? 0.0f : 0.16f * W / N * sgn(10 + i);
            const float t = (i == 0 || i == N) ? 0.0f : 0.10f * W / N * sgn(40 + i);
            xt[i] = base + j + t; xb[i] = base + j - t;
        }
        for (int i = 0; i < N; ++i) {
            MangaSlot s;
            const float rx = 0.25f * (xt[i] + xb[i] + xt[i + 1] + xb[i + 1]), ry = 0.5f * H;
            if (i > 0)     addCut(s, xt[i], 0, xb[i], H, rx, ry);
            if (i < N - 1) addCut(s, xt[i + 1], 0, xb[i + 1], H, rx, ry);
            finishSlot(s, W, H);
            out.push_back(s);
        }
    } else if (L.layout == MPS_LAYOUT_SLASH) {
        // steep parallel-ish slashes, cut at equal-area positions
        const float phi = (64.0f + 8.0f * sgn(1)) * kPI / 180.0f;      // from horizontal, leaning right
        const float dx = std::cos(phi), dy = std::sin(phi);
        const float nx = -dy, ny = dx;
        std::vector<float> sv;
        sv.reserve(96 * 64);
        for (int j = 0; j < 64; ++j)
            for (int i = 0; i < 96; ++i) {
                const float x = (i + 0.5f) / 96.0f * W, y = (j + 0.5f) / 64.0f * H;
                sv.push_back(nx * x + ny * y);
            }
        std::sort(sv.begin(), sv.end());
        const float ccen = nx * 0.5f * W + ny * 0.5f * H;
        std::vector<float> cut(N + 1);
        for (int i = 0; i <= N; ++i) {
            float q = (float)i / N;
            if (i > 0 && i < N) q += 0.18f / N * sgn(20 + i);
            const size_t k = (size_t)std::min((double)sv.size() - 1, std::max(0.0, (double)q * (sv.size() - 1)));
            cut[i] = sv[k];
        }
        cut[0] -= 1e4f; cut[N] += 1e4f;
        // each inner cut gets its own small rotation about its anchor
        struct Ln { float ax, ay, bx, by; };
        std::vector<Ln> ln(N + 1);
        for (int i = 1; i < N; ++i) {
            const float ang = phi + (5.0f * kPI / 180.0f) * sgn(30 + i);
            const float ax = 0.5f * W + nx * (cut[i] - ccen), ay = 0.5f * H + ny * (cut[i] - ccen);
            ln[i] = { ax, ay, ax + std::cos(ang), ay + std::sin(ang) };
        }
        for (int i = 0; i < N; ++i) {
            MangaSlot s;
            const float mid = 0.5f * (std::max(cut[i], sv.front()) + std::min(cut[i + 1], sv.back()));
            const float rx = 0.5f * W + nx * (mid - ccen), ry = 0.5f * H + ny * (mid - ccen);
            if (i > 0)     addCut(s, ln[i].ax, ln[i].ay, ln[i].bx, ln[i].by, rx, ry);
            if (i < N - 1) addCut(s, ln[i + 1].ax, ln[i + 1].ay, ln[i + 1].bx, ln[i + 1].by, rx, ry);
            finishSlot(s, W, H);
            out.push_back(s);
        }
    } else if (L.layout == MPS_LAYOUT_GRID) {
        static const int land[5][4] = { { 1, 2, 0, 0 }, { 2, 2, 0, 0 }, { 2, 3, 0, 0 }, { 3, 3, 0, 0 }, { 3, 4, 0, 0 } };
        static const int tall[5][4] = { { 1, 2, 0, 0 }, { 2, 2, 0, 0 }, { 2, 1, 2, 0 }, { 2, 2, 2, 0 }, { 2, 3, 2, 0 } };
        const int* rows = (W >= H) ? land[N - 3] : tall[N - 3];
        int R = 0;
        while (R < 4 && rows[R] > 0) ++R;
        std::vector<float> yl(R + 1), yr(R + 1);
        for (int r = 0; r <= R; ++r) {
            const float base = H * (float)r / R;
            const float j = (r == 0 || r == R) ? 0.0f : 0.12f * H / R * sgn(50 + r);
            const float t = (r == 0 || r == R) ? 0.0f : 0.05f * H * sgn(60 + r);
            yl[r] = base + j + t; yr[r] = base + j - t;
        }
        int idx = 0;
        for (int r = 0; r < R; ++r) {
            const int C = rows[r];
            std::vector<float> xt(C + 1), xb(C + 1);
            for (int c = 0; c <= C; ++c) {
                const float base = W * (float)c / C;
                const float j = (c == 0 || c == C) ? 0.0f : 0.14f * W / C * sgn(70 + r * 10 + c);
                const float t = (c == 0 || c == C) ? 0.0f : 0.07f * W / C * sgn(90 + r * 10 + c);
                xt[c] = base + j + t; xb[c] = base + j - t;
            }
            for (int c = 0; c < C; ++c) {
                MangaSlot s;
                const float rx = 0.25f * (xt[c] + xb[c] + xt[c + 1] + xb[c + 1]);
                const float ry = 0.25f * (yl[r] + yr[r] + yl[r + 1] + yr[r + 1]);
                if (r > 0)     addCut(s, 0, yl[r], W, yr[r], rx, ry);
                if (r < R - 1) addCut(s, 0, yl[r + 1], W, yr[r + 1], rx, ry);
                // the column cut: x at the row's top and bottom
                const float yT = 0.5f * (yl[r] + yr[r]), yB = 0.5f * (yl[r + 1] + yr[r + 1]);
                auto colX = [&](int cc, float y) { return xt[cc] + (xb[cc] - xt[cc]) * (y / std::max(1.0f, H)); };
                if (c > 0)     addCut(s, colX(c, yT), yT, colX(c, yB), yB, rx, ry);
                if (c < C - 1) addCut(s, colX(c + 1, yT), yT, colX(c + 1, yB), yB, rx, ry);
                finishSlot(s, W, H);
                out.push_back(s);
                ++idx;
            }
        }
    } else {
        // Action Burst: wedges from a point near the character, angled cuts
        const float cx = clampf(fcx + 0.05f * W * sgn(2), 0.3f * W, 0.7f * W);
        const float cy = clampf(fcy + 0.05f * H * sgn(3), 0.3f * H, 0.7f * H);
        std::vector<float> th(N + 1);
        const float th0 = -0.5f * kPI + 0.4f * sgn(4);
        for (int i = 0; i < N; ++i) th[i] = th0 + 2.0f * kPI * ((float)i + 0.17f * sgn(80 + i)) / N;
        th[N] = th[0] + 2.0f * kPI;
        for (int i = 0; i < N; ++i) {
            MangaSlot s;
            const float bis = 0.5f * (th[i] + th[i + 1]);
            const float rx = cx + std::cos(bis) * 10.0f, ry = cy + std::sin(bis) * 10.0f;
            addCut(s, cx, cy, cx + std::cos(th[i]), cy + std::sin(th[i]), rx, ry);
            addCut(s, cx, cy, cx + std::cos(th[i + 1]), cy + std::sin(th[i + 1]), rx, ry);
            finishSlot(s, W, H);
            if (s.vx.size() >= 3) out.push_back(s);
        }
    }

    // ---- reading order: right to left, top to bottom (burst: clockwise from the top)
    const int n = (int)out.size();
    std::vector<int> ord(n);
    for (int i = 0; i < n; ++i) ord[i] = i;
    std::vector<float> key(n);
    for (int i = 0; i < n; ++i) {
        const MangaSlot& s = out[i];
        if (L.layout == MPS_LAYOUT_BURST) {
            float a = std::atan2(s.cy - fcy, s.cx - fcx) + 0.5f * kPI;
            while (a < 0) a += 2.0f * kPI;
            while (a >= 2.0f * kPI) a -= 2.0f * kPI;
            key[i] = a;
        } else if (L.layout == MPS_LAYOUT_GRID) {
            key[i] = std::floor(s.cy / std::max(1.0f, H) * 3.0f) * 1e6f - s.cx;
        } else {
            key[i] = -s.cx + 0.25f * s.cy;
        }
    }
    std::stable_sort(ord.begin(), ord.end(), [&](int a, int b) { return key[a] < key[b]; });
    for (int k = 0; k < n; ++k) out[ord[k]].order = k;

    // ---- slide directions, distances, shots, bursts, tilts
    const float pcx = 0.5f * W, pcy = 0.5f * H;
    const int rA = (int)(rnd(5) * 3.0f) % 3;
    int bigA = -1, bigB = -1, bigB2 = -1;
    for (int i = 0; i < n; ++i) {
        MangaSlot& s = out[i];
        float dx = s.cx - pcx, dy = s.cy - pcy;
        if (L.layout == MPS_LAYOUT_BURST) { dx = s.cx - fcx; dy = s.cy - fcy; }
        float l = std::sqrt(dx * dx + dy * dy);
        if (l < 0.05f * std::min(W, H)) { dx = (s.order & 1) ? -1.0f : 1.0f; dy = 0.0f; l = 1.0f; }
        dx /= l; dy /= l;
        if (L.layout == MPS_LAYOUT_STRIPS) {            // strips drop from the top / rise from the bottom
            s.dAx = 0; s.dAy = (s.order & 1) ? 1.0f : -1.0f;
            s.dBx = 0; s.dBy = -s.dAy;
        } else if (L.layout == MPS_LAYOUT_SLASH) {      // slashes slide along their cut
            const float phi = std::atan2(1.0f, 0.5f);
            float ux = std::cos(phi), uy = std::sin(phi);
            if (s.order & 1) { ux = -ux; uy = -uy; }
            s.dAx = ux; s.dAy = uy;
            s.dBx = -ux; s.dBy = -uy;
            (void)dx;
        } else {                                        // grid / burst: in from outside, then sideways
            s.dAx = dx; s.dAy = dy;
            const float sg = (s.order & 1) ? 1.0f : -1.0f;
            s.dBx = -dy * sg; s.dBy = dx * sg;
        }
        s.distA = extentAlong(s, s.dAx, s.dAy) * 1.02f + 0.03f * std::min(W, H);
        s.distB = extentAlong(s, s.dBx, s.dBy) * 1.02f + 0.03f * std::min(W, H);
        s.shotA = (s.order + rA) % 3;
        s.shotB = (s.shotA + 1 + (rnd(200 + i) > 0.5f ? 1 : 0)) % 3;
        s.tiltA = L.tiltDeg * sgn(300 + i);
        s.tiltB = L.tiltDeg * sgn(400 + i);
        if (bigA < 0 || s.area > out[bigA].area) bigA = i;
    }
    for (int i = 0; i < n; ++i) {
        if (i == bigA) continue;
        if (bigB < 0 || out[i].area > out[bigB].area) bigB = i;
    }
    for (int i = 0; i < n; ++i) {
        if (i == bigA || i == bigB) continue;
        if (bigB2 < 0 || out[i].area > out[bigB2].area) bigB2 = i;
    }
    if (L.burst && n > 0) {
        out[bigA].burstA = true;
        if (out[bigA].shotA == 2) out[bigA].shotA = 1;       // a burst sits behind a close-up or mid shot
        if (bigB >= 0) { out[bigB].burstB = true; if (out[bigB].shotB == 2) out[bigB].shotB = 0; }
        if (bigB2 >= 0 && n >= 5) out[bigB2].burstB = true;
    }
}

// ------------------------------------------------------------- pose fields
struct PoseField {
    int   w = 0, h = 0;
    Plane A, L, E;                  // alpha, tone luminance over paper, ink field
    Img   src;                      // the drawing; canvas (x, y) = src (x - offX, y - offY)
    int   offX = 0, offY = 0;
    bool  valid = false, opaque = false;
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0, bw = 1, bh = 1;
    float headX = 0, headY = 0, midX = 0, midY = 0, fullX = 0, fullY = 0;
};

namespace detail {

// True separable gaussian (float sigma). The box-triple blur quantises small
// sigmas to whole radii, which would make a DoG of close sigmas vanish.
inline void gaussBlur(Plane& p, float sigma) {
    if (sigma < 0.3f || p.w <= 0 || p.h <= 0) return;
    if (sigma > 6.0f) { blurPlane(p, sigma); return; }
    const int r = (int)std::ceil(3.0f * sigma);
    std::vector<float> k((size_t)(2 * r + 1));
    float s = 0;
    for (int i = -r; i <= r; ++i) { k[(size_t)(i + r)] = std::exp(-(float)(i * i) / (2.0f * sigma * sigma)); s += k[(size_t)(i + r)]; }
    for (float& v : k) v /= s;
    const int W = p.w, H = p.h;
    std::vector<float> tmp((size_t)W * H);
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < H; ++y) {
        const float* row = p.row(y);
        float* o = &tmp[(size_t)y * W];
        for (int x = 0; x < W; ++x) {
            float a = 0;
            for (int i = -r; i <= r; ++i) a += k[(size_t)(i + r)] * row[std::min(W - 1, std::max(0, x + i))];
            o[x] = a;
        }
    }
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < H; ++y) {
        float* o = p.row(y);
        for (int x = 0; x < W; ++x) {
            float a = 0;
            for (int i = -r; i <= r; ++i) a += k[(size_t)(i + r)] * tmp[(size_t)std::min(H - 1, std::max(0, y + i)) * W + x];
            o[x] = a;
        }
    }
}

inline float sampleP(const Plane& p, float x, float y, float outside) {
    if (!(x > -1.0f && y > -1.0f && x < (float)p.w && y < (float)p.h)) return outside;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - (float)x0, fy = y - (float)y0;
    auto at = [&](int xx, int yy) -> float {
        return (xx < 0 || yy < 0 || xx >= p.w || yy >= p.h) ? outside : p.v[(size_t)yy * p.w + xx];
    };
    const float a = at(x0, y0), b = at(x0 + 1, y0), c = at(x0, y0 + 1), d = at(x0 + 1, y0 + 1);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

// straight colour 0..1 of the drawing at canvas (x, y); alpha in out[3]
inline void sampleSrc(const PoseField& F, float x, float y, float out[4]) {
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    const float sx = x - (float)F.offX, sy = y - (float)F.offY;
    if (!F.src.base || !(sx > -1.0f && sy > -1.0f && sx < (float)F.src.w && sy < (float)F.src.h)) return;
    const int x0 = (int)std::floor(sx), y0 = (int)std::floor(sy);
    const float fx = sx - (float)x0, fy = sy - (float)y0;
    const float wt[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
    const int xs[4] = { x0, x0 + 1, x0, x0 + 1 }, ys[4] = { y0, y0, y0 + 1, y0 + 1 };
    float r = 0, g = 0, b = 0, a = 0;
    for (int i = 0; i < 4; ++i) {
        if (xs[i] < 0 || ys[i] < 0 || xs[i] >= F.src.w || ys[i] >= F.src.h || wt[i] <= 0) continue;
        const PF_Pixel& p = F.src.row(ys[i])[xs[i]];
        const float pa = p.alpha * wt[i];
        r += p.red * pa; g += p.green * pa; b += p.blue * pa; a += pa;
    }
    if (a > 0.0f) { out[0] = r / a / 255.0f; out[1] = g / a / 255.0f; out[2] = b / a / 255.0f; out[3] = a / 255.0f; }
}

}   // namespace detail

// Print one drawing. The canvas is W x H (the effect layer); the drawing's
// pixel (0,0) sits at canvas (offX, offY).
inline void mangaBuildField(const Img& src, int offX, int offY, int W, int H, float ds,
                            const MangaParams& P, const MangaLook& L, uint32_t seed, PoseField& F) {
    using namespace detail;
    F = PoseField();
    F.w = W; F.h = H; F.src = src; F.offX = offX; F.offY = offY;
    if (W <= 0 || H <= 0) return;
    F.A.init(W, H); F.L.init(W, H); F.E.init(W, H);
    Plane Lraw; Lraw.init(W, H);
    long long nOpaque = 0;
    #pragma omp parallel for schedule(static) reduction(+:nOpaque)
    for (int y = 0; y < H; ++y) {
        const int sy = y - offY;
        const PF_Pixel* r = (src.base && sy >= 0 && sy < src.h) ? src.row(sy) : nullptr;
        float* ar = F.A.row(y);
        float* lr = Lraw.row(y);
        for (int x = 0; x < W; ++x) {
            const int sx = x - offX;
            float a = 0, Y = 1;
            if (r && sx >= 0 && sx < src.w) {
                const PF_Pixel& p = r[sx];
                a = p.alpha / 255.0f;
                Y = (0.299f * p.red + 0.587f * p.green + 0.114f * p.blue) / 255.0f;
            }
            ar[x] = a;
            lr[x] = a * Y + (1.0f - a);
            if (a > 0.98f) ++nOpaque;
        }
    }
    F.opaque = (double)nOpaque > 0.97 * (double)W * (double)H;
    if (ds <= 0.0f) ds = 1.0f;

    // tone
    F.L.v = Lraw.v;
    gaussBlur(F.L, std::max(0.5f, 1.1f * ds));

    // inner lines: difference of gaussians of the tone, the dark side of each edge
    const float lw = std::max(0.2f, P.lineWeight * L.lineMul);
    const float s1 = std::max(0.45f, 0.62f * lw * ds);
    Plane g1, g2;
    g1.v = Lraw.v; g1.w = W; g1.h = H;
    g2.v = Lraw.v; g2.w = W; g2.h = H;
    gaussBlur(g1, s1);
    gaussBlur(g2, s1 * 1.6f);
    const float t = saturate(P.lineThreshold);
    const float thr = 0.004f + 0.06f * t * t;
    const float gain = 0.5f / thr;

    // silhouette: gradient magnitude of the blurred alpha, ~1 on the edge
    const float ow = std::max(0.0f, P.outlineWeight * std::sqrt(L.lineMul));
    const float so = std::max(0.5f, ow * ds / 2.35f);
    Plane Ab;
    const bool wantOutline = ow > 0.05f && !F.opaque;
    if (wantOutline) { Ab.v = F.A.v; Ab.w = W; Ab.h = H; gaussBlur(Ab, so); }
    const float gnorm = so * 2.5066f;
    const uint32_t s1n = seed * 7919u + 101u, s2n = seed * 104729u + 7u;
    const float inv45 = 1.0f / (45.0f * ds), inv70 = 1.0f / (70.0f * ds);

    #pragma omp parallel for schedule(static)
    for (int y = 0; y < H; ++y) {
        const float* a1 = g1.row(y);
        const float* a2 = g2.row(y);
        float* e = F.E.row(y);
        for (int x = 0; x < W; ++x) {
            const float D = a1[x] - a2[x];
            const float pres = 0.55f + 0.9f * vnoise2((float)x * inv45, (float)y * inv45, s1n);   // pen pressure
            float ei = 0.5f + (-D - thr * pres) * gain;
            if (wantOutline) {
                const int xm = std::max(0, x - 1), xp = std::min(W - 1, x + 1);
                const int ym = std::max(0, y - 1), yp = std::min(H - 1, y + 1);
                const float gx = 0.5f * (Ab.at(xp, y) - Ab.at(xm, y));
                const float gy = 0.5f * (Ab.at(x, yp) - Ab.at(x, ym));
                const float gm = std::sqrt(gx * gx + gy * gy) * gnorm;
                const float wv = 0.8f + 0.45f * vnoise2((float)x * inv70, (float)y * inv70, s2n);
                // gm = exp(-d^2/2s^2): raising it to 1/wv^2 scales the stroke width by wv
                const float eo = (gm > 1e-4f) ? std::pow(std::min(1.0f, gm), 1.0f / (wv * wv)) : 0.0f;
                ei = std::max(ei, eo);
            }
            e[x] = saturate(ei);
        }
    }

    // where to point the camera
    int bx0 = W, by0 = H, bx1 = -1, by1 = -1;
    for (int y = 0; y < H; ++y) {
        const float* ar = F.A.row(y);
        for (int x = 0; x < W; ++x)
            if (ar[x] > 0.5f) { bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y); }
    }
    F.valid = bx1 >= 0;
    if (F.opaque || !F.valid) {
        // no silhouette to frame: aim at where the line work is
        double sx = 0, sy = 0, sw = 0;
        for (int y = 0; y < H; y += 2) {
            const float* er = F.E.row(y);
            for (int x = 0; x < W; x += 2) if (er[x] > 0.5f) { sx += x; sy += y; sw += 1; }
        }
        const float ex = sw > 0 ? (float)(sx / sw) : 0.5f * W, ey = sw > 0 ? (float)(sy / sw) : 0.5f * H;
        F.bx0 = 0; F.by0 = 0; F.bx1 = (float)W; F.by1 = (float)H; F.bw = (float)W; F.bh = (float)H;
        F.fullX = 0.5f * W; F.fullY = 0.5f * H;
        F.midX = 0.5f * (ex + 0.5f * W); F.midY = 0.5f * (ey + 0.5f * H);
        F.headX = ex; F.headY = clampf(ey - 0.08f * H, 0.15f * H, 0.85f * H);
        F.valid = true;
        return;
    }
    F.bx0 = (float)bx0; F.by0 = (float)by0; F.bx1 = (float)bx1 + 1; F.by1 = (float)by1 + 1;
    F.bw = F.bx1 - F.bx0; F.bh = F.by1 - F.by0;
    auto rowsCentroid = [&](float f0, float f1) -> float {
        const int ya = (int)(F.by0 + f0 * F.bh), yb = (int)(F.by0 + f1 * F.bh);
        double s = 0, w = 0;
        for (int y = std::max(0, ya); y < std::min(H, yb); ++y) {
            const float* ar = F.A.row(y);
            for (int x = bx0; x <= bx1; ++x) if (ar[x] > 0.5f) { s += x; w += 1; }
        }
        return w > 0 ? (float)(s / w) : 0.5f * (F.bx0 + F.bx1);
    };
    F.headX = rowsCentroid(0.0f, 0.2f);  F.headY = F.by0 + 0.12f * F.bh;
    F.midX  = rowsCentroid(0.12f, 0.55f); F.midY = F.by0 + 0.32f * F.bh;
    F.fullX = 0.5f * (F.bx0 + F.bx1);   F.fullY = 0.5f * (F.by0 + F.by1);
}

// ------------------------------------------------------------- the shading
struct ShadeCtx {
    float ca = 0.7071f, sa = 0.7071f;   // screen angle
    float invCell = 1.0f / 7.0f, aaInv = 7.0f / 4.4f, cell = 7.0f;
    float contrastF = 1.15f, blackL = 0.19f, t1 = 0.46f, t2 = 0.76f;
    int   tone = MPS_TONE_FLAT;
    float paper[3] = { 252.0f / 255, 250.0f / 255, 245.0f / 255 };
    float ink[3]   = { 16.0f / 255, 15.0f / 255, 19.0f / 255 };
    bool  accent = false;
    float accHue = 0.0f, accRange = 24.0f;
    float ds = 1.0f;
};

inline float mpsHalftone(const ShadeCtx& S, float k, float tx, float ty) {
    if (k <= 0.004f) return 0.0f;
    if (k >= 0.996f) return 1.0f;
    const float u = (tx * S.ca + ty * S.sa) * S.invCell, v = (-tx * S.sa + ty * S.ca) * S.invCell;
    const float spot = 0.5f * (std::cos(2.0f * kPI * u) + std::cos(2.0f * kPI * v));
    return saturate((spot - (1.0f - 2.0f * k)) * S.aaInv + 0.5f);
}

// pen hatching: one direction below t2, cross-hatched below t1
inline float mpsHatch(const ShadeCtx& S, float Lc, float tx, float ty) {
    float ink = 0.0f;
    const float sp = S.cell * 1.15f;
    if (Lc < S.t2) {
        const float w = saturate((S.t2 - Lc) / std::max(0.01f, S.t2 - S.blackL));
        const float u = (tx * S.ca + ty * S.sa) / sp;
        const float d = std::fabs(u - std::floor(u) - 0.5f) * sp;
        const float hw = 0.35f * S.ds + w * sp * 0.30f;
        ink = std::max(ink, saturate(hw - d + 0.5f));
    }
    if (Lc < S.t1) {
        const float w = saturate((S.t1 - Lc) / std::max(0.01f, S.t1 - S.blackL));
        const float u = (tx * S.sa - ty * S.ca) / sp;
        const float d = std::fabs(u - std::floor(u) - 0.5f) * sp;
        const float hw = 0.35f * S.ds + w * sp * 0.26f;
        ink = std::max(ink, saturate(hw - d + 0.5f));
    }
    return ink;
}

// tone ink (0 paper .. 1 ink) for a tone luminance at panel point (tx, ty)
inline float mpsTone(const ShadeCtx& S, float Ls, float tx, float ty) {
    const float Lc = saturate(0.5f + (Ls - 0.5f) * S.contrastF);
    const float beta = smoothstepf(S.blackL + 0.02f, S.blackL - 0.02f, Lc);
    float t = 0.0f;
    switch (S.tone) {
        case MPS_TONE_FLAT: {
            const float k = (Lc < S.t1) ? 0.36f : (Lc < S.t2 ? 0.15f : 0.0f);   // dots, never the 50% checkerboard
            t = mpsHalftone(S, k, tx, ty);
        } break;
        case MPS_TONE_GRADIENT: {
            const float hi = S.t2 + 0.14f;
            const float k = 0.62f * std::pow(saturate((hi - Lc) / std::max(0.01f, hi - S.blackL)), 1.25f);
            t = mpsHalftone(S, k, tx, ty);
        } break;
        case MPS_TONE_HATCH: t = mpsHatch(S, Lc, tx, ty); break;
        default: break;
    }
    return std::max(beta, t);
}

inline void rgb2hs(float r, float g, float b, float& hDeg, float& s) {
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    const float d = mx - mn;
    s = mx > 1e-5f ? d / mx : 0.0f;
    if (d < 1e-5f) { hDeg = 0.0f; return; }
    float h;
    if (mx == r)      h = (g - b) / d;
    else if (mx == g) h = 2.0f + (b - r) / d;
    else              h = 4.0f + (r - g) / d;
    h *= 60.0f;
    if (h < 0) h += 360.0f;
    hDeg = h;
}

/*
 * The printed colour of a drawing at content point (cx, cy) (canvas space),
 * with the screen laid in panel space at (tx, ty). bgInk: what is printed
 * behind the character (speed lines, burst, sparkle tone). zoom: how much the
 * panel magnifies the drawing (keeps the line edge crisp).
 */
inline void mangaShade(const PoseField& F, const ShadeCtx& S, float cx, float cy, float tx, float ty,
                       float zoom, float bgInk, float out[3]) {
    using namespace detail;
    const float a = sampleP(F.A, cx, cy, 0.0f);
    const float Ls = sampleP(F.L, cx, cy, 1.0f);
    const float E = sampleP(F.E, cx, cy, 0.0f);
    const float aw = 0.11f / std::max(1.0f, zoom);
    const float lineInk = smoothstepf(0.5f - aw, 0.5f + aw, E);
    const float charInk = mpsTone(S, Ls, tx, ty);
    float ink;
    if (F.opaque) ink = 1.0f - (1.0f - charInk) * (1.0f - 0.92f * bgInk);
    else          ink = bgInk + (charInk - bgInk) * a;
    const float tot = 1.0f - (1.0f - ink) * (1.0f - lineInk);
    for (int c = 0; c < 3; ++c) out[c] = S.paper[c] + (S.ink[c] - S.paper[c]) * tot;
    if (S.accent && a > 0.01f) {
        float col[4];
        sampleSrc(F, cx, cy, col);
        if (col[3] > 0.01f) {
            float h, s;
            rgb2hs(col[0], col[1], col[2], h, s);
            float dh = std::fabs(h - S.accHue);
            dh = std::min(dh, 360.0f - dh);
            const float w = smoothstepf(S.accRange, S.accRange * 0.6f, dh) * smoothstepf(0.16f, 0.34f, s) * a * (1.0f - lineInk);
            if (w > 0.0f) {
                // flatten it a little: a printed spot colour, darkened where the tone is black
                const float k = 1.0f - 0.85f * smoothstepf(S.blackL + 0.02f, S.blackL - 0.02f, saturate(0.5f + (Ls - 0.5f) * S.contrastF));
                for (int c = 0; c < 3; ++c) out[c] = out[c] + (col[c] * k - out[c]) * w;
            }
        }
    }
}

// ------------------------------------------------------------ the frame
struct MangaInst {
    int   slot = 0, pose = 0, wave = 0;     // wave: 0 the cracked full frame, 1 A crops, 2 B crops
    int   z = 0;
    float fx = 0, fy = 0, zoom = 1, ct = 1, st = 0;   // camera: content = f + R * (q / zoom)
    float ox = 0, oy = 0;                   // slide offset
    float gIn = 0, gOut = 0, bw = 0;        // gutter shrink (inner, page edge), border width
    bool  deco = false, burst = false;
    float dirX = 1, dirY = 0;               // the slam direction (action lines)
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;   // screen bbox
};

struct MangaFrame {
    bool  panels = false;   // false: one full frame (fullPose) mixed with colour by mix
    int   fullPose = 0;
    float mix = 0.0f;       // 0 colour .. 1 print (full-frame mode)
    float camZoom = 1.0f;
    bool  impact = false;
    float shakeX = 0, shakeY = 0;
    std::vector<MangaInst> inst;
};

struct MangaStats {
    double p = 0;
    bool   inTrans = false, swap = false, panels = false, impact = false;
    long long drawing = 0;
    int    slots = 0, instances = 0, layout = 0, heldOn = 0;
    float  mix = 0, shake = 0;
};

// camera of a shot of pose F in slot s
inline void mangaShot(const PoseField& F, const MangaSlot& s, int shot, float& fx, float& fy, float& zoom) {
    const float sw = std::max(1.0f, s.x1 - s.x0), sh = std::max(1.0f, s.y1 - s.y0);
    if (shot == 0) {
        const float crop = 0.30f * F.bh;
        fx = F.headX; fy = F.headY;
        zoom = std::max(sw, sh) / std::max(1.0f, crop);
    } else if (shot == 1) {
        const float crop = 0.58f * F.bh;
        fx = F.midX; fy = F.midY;
        zoom = std::max(sw, sh) / std::max(1.0f, crop);
    } else {
        fx = F.fullX; fy = F.fullY;
        zoom = std::max(sw / std::max(1.0f, 1.08f * F.bw), sh / std::max(1.0f, 1.08f * F.bh));
    }
    zoom = clampf(zoom, 0.55f, 6.0f);
}

inline void mangaBuildFrame(const MangaParams& P, const MangaLook& L, const MangaClock& C,
                            const std::vector<MangaSlot>& slots, const PoseField* pf[2],
                            float W, float H, float ds, MangaFrame& F) {
    F = MangaFrame();
    const double p = C.p;
    const double hp = (double)C.H / std::max(1.0, C.dur);          // one drawing, in p
    const float minWH = std::min(W, H);
    const float G = L.gutterPx * ds, BW = L.borderPx * ds;
    const uint32_t sd = (uint32_t)P.seed * 40503u + 11u;

    if (p < MPS_T_BREAK0) {
        F.panels = false; F.fullPose = 0;
        F.mix = mpsSmooth(mpsSeg(p, 0.0, MPS_T_PRINT1));
        return;
    }
    if (p >= MPS_T_R1) {
        F.panels = false; F.fullPose = 1;
        F.mix = P.stayManga ? 1.0f : 1.0f - saturate(P.colourReturn) * mpsSmooth(mpsSeg(p, MPS_T_C0, MPS_T_C1));
        if (P.stayManga) F.mix = 1.0f;
        return;
    }

    const int n = (int)slots.size();
    const float gb = 1.0f - std::pow(1.0f - mpsSeg(p, MPS_T_BREAK0, MPS_T_BREAK1), 3.0f);   // the crack opens
    const float r = mpsSmooth(mpsSeg(p, MPS_T_R0, MPS_T_R1));                                  // recompose
    float gScale = gb * (1.0f - r);
    if (G * gScale < 0.5f && BW * std::min(1.0f, gb * 1.6f) * (1.0f - r) < 0.5f) {
        // no visible gutter yet / any more: one frame
        F.panels = false;
        F.fullPose = (p >= MPS_T_R0) ? 1 : 0;
        F.mix = 1.0f;
        F.impact = L.impact && p >= MPS_T_BREAK0 && p < MPS_T_BREAK0 + hp;
        return;
    }
    F.panels = true;
    F.mix = 1.0f;

    const float dS = std::max(0.02f, L.slide);
    auto waveStart = [&](int order, double w0, double w1) -> double {
        const double span = (w1 - w0) - dS;
        const double stag = n > 1 ? span / (n - 1) * (double)L.staggerK : 0.0;
        return w0 + order * stag;
    };
    const float jolt = std::sin(kPI * mpsSeg(p, MPS_T_BREAK0, MPS_T_BREAK1)) * 0.012f * minWH;
    double firstBLand = 1e9;
    float shake = 0.0f;
    float shX = 0.0f, shY = 0.0f;

    for (int i = 0; i < n; ++i) {
        const MangaSlot& s = slots[i];
        const double tA0 = waveStart(s.order, MPS_T_A0, MPS_T_A1);
        const double tB0 = waveStart(s.order, MPS_T_B0, MPS_T_B1);
        const float tA = (float)((p - tA0) / dS), tB = (float)((p - tB0) / dS);
        const bool settledA = tA >= 1.0f, settledB = tB >= 1.0f;
        firstBLand = std::min(firstBLand, tB0 + MPS_SLAM_HIT * dS);
        auto base = [&](MangaInst& I) {
            I.slot = i; I.gIn = 0.5f * G * gScale; I.gOut = G * gScale;
            I.bw = BW * std::min(1.0f, gb * 1.6f) * (1.0f - r);
        };
        // wave 0: the cracked full frame of pose A
        if (!settledA && !settledB) {
            MangaInst I; base(I);
            I.wave = 0; I.pose = 0; I.z = 0;
            I.fx = s.cx; I.fy = s.cy; I.zoom = 1.0f;
            float dx = s.cx - 0.5f * W, dy = s.cy - 0.5f * H;
            const float l = std::sqrt(dx * dx + dy * dy);
            if (l > 1e-3f) { dx /= l; dy /= l; }
            I.ox = dx * jolt; I.oy = dy * jolt;
            F.inst.push_back(I);
        }
        auto crop = [&](int wave, float t) {
            MangaInst I; base(I);
            I.wave = wave; I.pose = (wave == 1) ? 0 : 1; I.z = wave * 100 + s.order;
            const PoseField& pfx = *pf[I.pose];
            const int shot = (wave == 1) ? s.shotA : s.shotB;
            float fx, fy, zm;
            mangaShot(pfx, s, shot, fx, fy, zm);
            float tilt = (wave == 1 ? s.tiltA : s.tiltB) * kPI / 180.0f;
            if (wave == 2 && r > 0.0f) {
                // recompose: the crop widens back to the full frame
                fx = fx + (s.cx - fx) * r; fy = fy + (s.cy - fy) * r;
                zm = std::exp(std::log(zm) * (1.0f - r));
                tilt *= (1.0f - r);
            }
            I.fx = fx; I.fy = fy; I.zoom = zm; I.ct = std::cos(tilt); I.st = std::sin(tilt);
            const float sl = mpsSlam(t, MPS_SLAM_HIT, L.ov);
            const float dx = (wave == 1) ? s.dAx : s.dBx, dy = (wave == 1) ? s.dAy : s.dBy;
            const float dist = (wave == 1) ? s.distA : s.distB;
            I.ox = dx * dist * (1.0f - sl); I.oy = dy * dist * (1.0f - sl);
            I.dirX = dx; I.dirY = dy;
            I.deco = (r < 1.0f);
            I.burst = (wave == 1) ? s.burstA : s.burstB;
            F.inst.push_back(I);
            // the landing drawing shakes the page
            const double land = (wave == 1 ? tA0 : tB0) + MPS_SLAM_HIT * dS;
            if (p >= land && p < land + hp && L.shake > 0.0f) {
                const float amp = L.shake * 0.011f * minWH * (I.burst ? 1.4f : 1.0f);
                const uint32_t k = (uint32_t)(i * 31 + wave * 7);
                shX += amp * (0.6f * dx + 0.8f * (hash2(k, sd) - 0.5f) * 2.0f);
                shY += amp * (0.6f * dy + 0.8f * (hash2(k + 1u, sd) - 0.5f) * 2.0f);
                shake += amp;
            }
        };
        if (tA >= 0.0f && !settledB) crop(1, tA);
        if (tB >= 0.0f) crop(2, tB);
    }
    // impact frames: the first crack, and the first B panel hitting the page
    F.impact = L.impact && ((p >= MPS_T_BREAK0 && p < MPS_T_BREAK0 + hp) ||
                            (p >= firstBLand && p < firstBLand + hp));
    F.shakeX = shX;         // already in current-resolution px (minWH is)
    F.shakeY = shY;
    (void)shake;

    // screen bboxes; top first
    for (MangaInst& I : F.inst) {
        const MangaSlot& s = slots[I.slot];
        I.bx0 = s.x0 + I.ox - 2.0f; I.bx1 = s.x1 + I.ox + 2.0f;
        I.by0 = s.y0 + I.oy - 2.0f; I.by1 = s.y1 + I.oy + 2.0f;
    }
    std::stable_sort(F.inst.begin(), F.inst.end(), [](const MangaInst& a, const MangaInst& b) { return a.z > b.z; });
}

// ------------------------------------------------------------ decorations
struct DecoCtx {
    int   lines = MPS_LINES_FOCUS;
    float amount = 1.0f, density = 1.0f, ds = 1.0f;
    uint32_t seed = 1;
    long long drawing = 0;
};

// What is printed behind the character in a crop panel. q = point relative
// to the panel's centre (panel space); (tx, ty) = the screen point.
inline float mangaDeco(const MangaInst& I, const MangaSlot& s, const DecoCtx& D, const ShadeCtx& S,
                       float qx, float qy, float tx, float ty) {
    const float sw = std::max(1.0f, s.x1 - s.x0), sh = std::max(1.0f, s.y1 - s.y0);
    const float Rp = 0.5f * std::sqrt(sw * sh);
    const float amt = clampf(D.amount, 0.0f, 2.0f);
    // the speed lines are redrawn on every drawing (the boil)
    const uint32_t sd = D.seed * 2246822519u + (uint32_t)(D.drawing * 977) + (uint32_t)I.slot * 131u + (uint32_t)I.wave * 7u;
    float ink = 0.0f;

    if (D.lines == MPS_LINES_FOCUS && amt > 0.0f) {
        const int N = std::max(16, std::min(480, (int)std::lround(130.0f * D.density)));
        const float R0 = Rp * clampf(0.95f - 0.32f * amt, 0.25f, 1.0f);
        const float r = std::sqrt(qx * qx + qy * qy);
        if (r > 0.5f * R0) {
            const float th = std::atan2(qy, qx);
            const float binf = (th + kPI) / (2.0f * kPI) * N;
            const int b = (int)std::floor(binf);
            for (int j = b - 1; j <= b + 1; ++j) {
                const int jj = ((j % N) + N) % N;
                const uint32_t hk = (uint32_t)jj * 2654435761u;
                if (hash2(hk, sd) > 0.30f + 0.45f * std::min(1.0f, amt)) continue;
                const float thj = ((float)j + 0.15f + 0.7f * hash2(hk + 1u, sd)) / N * 2.0f * kPI - kPI;
                const float rj = R0 * (0.75f + 0.75f * hash2(hk + 2u, sd));
                if (r <= rj) continue;
                const float h3 = hash2(hk + 3u, sd);
                const float maxW = (0.12f + 0.55f * h3 * h3) * (kPI / N);
                const float half = maxW * saturate((r - rj) / (0.9f * R0));
                float dth = th - thj;
                if (dth > kPI) dth -= 2.0f * kPI;
                if (dth < -kPI) dth += 2.0f * kPI;
                const float v = saturate(half * r - std::fabs(dth) * r + 0.5f);
                ink = std::max(ink, v);
            }
        }
    } else if (D.lines == MPS_LINES_ACTION && amt > 0.0f) {
        const float dx = I.dirX, dy = I.dirY;
        const float a = qx * dx + qy * dy, c = -qx * dy + qy * dx;
        const float sp = std::max(2.0f, 8.0f * D.ds / std::max(0.25f, D.density));
        const float span = std::max(sw, sh);
        const int b = (int)std::floor(c / sp);
        for (int j = b - 1; j <= b + 1; ++j) {
            const uint32_t hk = (uint32_t)(j + 100000) * 2654435761u;
            if (hash2(hk, sd) > 0.22f + 0.42f * std::min(1.0f, amt)) continue;
            const float cj = ((float)j + 0.5f + 0.35f * (hash2(hk + 1u, sd) - 0.5f)) * sp;
            const float h2 = hash2(hk + 2u, sd);
            const float hwMax = std::min(0.45f * sp, (0.3f + 1.7f * h2 * h2) * D.ds);
            const float a0 = (-0.75f + 1.1f * hash2(hk + 3u, sd)) * span;
            const float len = (0.25f + 0.6f * hash2(hk + 4u, sd)) * span * (0.55f + 0.45f * std::min(1.0f, amt));
            const float u = (a - a0) / std::max(1.0f, len);
            if (u <= 0.0f || u >= 1.0f) continue;
            const float hw = hwMax * std::pow(std::sin(kPI * u), 0.6f);
            ink = std::max(ink, saturate(hw - std::fabs(c - cj) + 0.5f));
        }
    } else if (D.lines == MPS_LINES_SPARKLE) {
        // gradient screentone from the panel's top, sparkles and bubbles punched out of it
        const float v = saturate((qy + 0.5f * sh) / sh);
        const float k = 0.40f * std::pow(1.0f - v, 1.3f) * std::min(1.0f, 0.4f + 0.6f * amt);
        ink = mpsHalftone(S, k, tx, ty);
        const float Sz = 96.0f * D.ds / std::max(0.4f, std::sqrt(D.density));
        const uint32_t ss = D.seed * 3266489917u + (uint32_t)I.slot * 71u + (uint32_t)I.wave * 13u;   // sparkles hold still
        const int ci = (int)std::floor(qx / Sz), cj = (int)std::floor(qy / Sz);
        const uint32_t hk = (uint32_t)(ci + 5000) * 73856093u ^ (uint32_t)(cj + 5000) * 19349663u;
        const float h0 = hash2(hk, ss);
        const float px = ((float)ci + 0.3f + 0.4f * hash2(hk + 1u, ss)) * Sz;
        const float py = ((float)cj + 0.3f + 0.4f * hash2(hk + 2u, ss)) * Sz;
        float lx = qx - px, ly = qy - py;
        if (h0 < 0.55f * std::min(1.0f, amt + 0.2f)) {
            // twinkle: sparkles scale with the drawing (on 2s)
            const float tw = 0.75f + 0.25f * std::sin((float)D.drawing * 1.7f + 6.0f * hash2(hk + 5u, ss));
            const float rr = (0.2f + 0.22f * hash2(hk + 3u, ss)) * Sz * tw;
            if (hash2(hk + 4u, ss) > 0.5f) { const float t = (lx + ly) * 0.7071f; ly = (ly - lx) * 0.7071f; lx = t; }
            const float f = std::sqrt(std::fabs(lx) / rr) + std::sqrt(std::fabs(ly) / rr);
            const float sdist = (1.0f - f) * rr * 0.35f;            // ~px, + inside the star
            const float white = saturate(sdist + 0.5f);
            const float core = saturate(0.16f * rr - std::sqrt(lx * lx + ly * ly) + 0.5f);
            const float edge = saturate(0.55f * D.ds - std::fabs(sdist) + 0.5f) * (f > 0.25f ? 1.0f : 0.0f);
            ink = std::max(ink * (1.0f - std::max(white, core)), 0.9f * edge);
        } else if (h0 < 0.8f) {
            const float rb = (0.08f + 0.16f * hash2(hk + 3u, ss)) * Sz;
            const float d = std::sqrt(lx * lx + ly * ly);
            const float inside = saturate(rb - d + 0.5f);
            const float ring = saturate(0.7f * D.ds - std::fabs(d - rb) + 0.5f);
            ink = std::max(ink * (1.0f - inside), ring);
        }
    }

    if (I.burst) {
        // the SFX burst: a white spiky balloon with an ink outline, behind the character
        const uint32_t bs = D.seed * 668265263u + (uint32_t)I.slot * 97u + (uint32_t)I.wave * 5u;
        const float ang = 2.0f * kPI * hash2(1u, bs);
        const float bcx = std::cos(ang) * 0.22f * Rp, bcy = std::sin(ang) * 0.22f * Rp;
        const float Rb = 0.95f * Rp;
        const int M = 11 + (int)(hash2(2u, bs) * 6.0f);
        const float rot = 2.0f * kPI * hash2(3u, bs);
        const float bx = qx - bcx, by = qy - bcy;
        const float rho = std::sqrt(bx * bx + by * by);
        if (rho < Rb * 1.4f + 6.0f * D.ds) {
            const float dlt = kPI / M;
            auto vert = [&](int k, float& vx, float& vy) {
                const int kk = ((k % (2 * M)) + 2 * M) % (2 * M);
                const float h = hash2(10u + (uint32_t)kk, bs);
                const float rr = (kk & 1) ? Rb * (0.56f + 0.10f * h) : Rb * (0.88f + 0.30f * h);
                const float a = rot + (float)k * dlt;
                vx = std::cos(a) * rr; vy = std::sin(a) * rr;
            };
            float th = std::atan2(by, bx) - rot;
            while (th < 0) th += 2.0f * kPI;
            while (th >= 2.0f * kPI) th -= 2.0f * kPI;
            const int k = (int)std::floor(th / dlt);
            float dmin = 1e30f;
            bool inside = false;
            for (int e = k - 1; e <= k + 1; ++e) {
                float ax, ay, cx2, cy2;
                vert(e, ax, ay); vert(e + 1, cx2, cy2);
                const float ex = cx2 - ax, ey = cy2 - ay;
                const float l2 = ex * ex + ey * ey;
                const float t = l2 > 0 ? clampf(((bx - ax) * ex + (by - ay) * ey) / l2, 0.0f, 1.0f) : 0.0f;
                const float qx2 = ax + t * ex - bx, qy2 = ay + t * ey - by;
                dmin = std::min(dmin, std::sqrt(qx2 * qx2 + qy2 * qy2));
                // in this edge's sector: inside when on the same side of the edge as the centre
                if (e == k) inside = (ex * (by - ay) - ey * (bx - ax)) * (ex * (0.0f - ay) - ey * (0.0f - ax)) >= 0.0f;
            }
            const float sdv = inside ? dmin : -dmin;          // + inside
            const float white = saturate(sdv + 0.5f);
            const float ow = 2.2f * D.ds;
            const float outline = saturate(ow - std::fabs(sdv) + 0.5f);
            ink = std::max(ink * (1.0f - white), outline);
        }
    }
    return ink;
}

// ------------------------------------------------------------- the render
/*
 * A:        pose A (the effect's input), straight alpha
 * Bopt:     pose B, or null for "pose A mirrored"; centred on A's frame
 * dst:      output; pixel (ox, oy) of dst is layer pixel (0, 0). Every pixel is written.
 * frame24:  (time - Start) in frames at 24 fps. Ignored by Play = Progress %.
 */
inline void mangaRender(const Img& A, const Img* Bopt, Img& dst, int ox, int oy, float ds,
                        const MangaParams& P, double frame24, MangaStats* stats) {
    using namespace detail;
    if (!dst.base || dst.w <= 0 || dst.h <= 0) return;
    if (stats) *stats = MangaStats();
    auto clearAll = [&]() { for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w); };
    if (!A.base || A.w <= 0 || A.h <= 0) { clearAll(); return; }
    if (ds <= 0.0f) ds = 1.0f;

    const MangaLook L = mangaResolve(P);
    const MangaClock Ck = mangaClock(P, L, frame24);
    const int W = A.w, H = A.h;

    // ---- pose B (or A mirrored about the middle of its drawing), centred on A's frame
    std::vector<PF_Pixel> mirrorBuf;
    Img mirrorImg;
    const Img* B = (Bopt && Bopt->base && Bopt->w > 0 && Bopt->h > 0) ? Bopt : nullptr;
    if (!B) {
        int x0 = A.w, x1 = -1;
        for (int y = 0; y < A.h; ++y) {
            const PF_Pixel* r = A.row(y);
            for (int x = 0; x < A.w; ++x) if (r[x].alpha) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
        }
        mirrorBuf.assign((size_t)A.w * A.h, PF_Pixel());
        if (x1 >= 0) {
            for (int y = 0; y < A.h; ++y) {
                const PF_Pixel* r = A.row(y);
                PF_Pixel* o = &mirrorBuf[(size_t)y * A.w];
                for (int x = x0; x <= x1; ++x) o[x] = r[x0 + x1 - x];
            }
        }
        mirrorImg.base = mirrorBuf.data(); mirrorImg.w = A.w; mirrorImg.h = A.h;
        mirrorImg.rowbytes = (int)(sizeof(PF_Pixel) * (size_t)A.w);
        B = &mirrorImg;
    }
    struct Src { const Img* img; int offX, offY; } srcs[2] = {
        { &A, 0, 0 },
        { B, (W - B->w) / 2, (H - B->h) / 2 } };
    if (Ck.swap) std::swap(srcs[0], srcs[1]);

    // ---- the page layout (from pose A's alpha centroid, so the loop's return leg keeps it)
    float fcx = 0.5f * W, fcy = 0.5f * H;
    {
        double sx = 0, sy = 0, sw = 0;
        for (int y = 0; y < H; y += 3) {
            const PF_Pixel* r = A.row(y);
            for (int x = 0; x < W; x += 3) if (r[x].alpha > 128) { sx += x; sy += y; sw += 1; }
        }
        if (sw > 0 && sw < 0.9 * (W / 3.0) * (H / 3.0)) { fcx = (float)(sx / sw); fcy = (float)(sy / sw) - 0.1f * H; }
    }
    std::vector<MangaSlot> slots;
    mangaLayout((float)W, (float)H, fcx, fcy, L, P.seed, slots);

    // ---- which fields this frame needs
    PoseField fields[2];
    const PoseField* pf[2] = { &fields[0], &fields[1] };
    // the frame plan needs the shot framing, so build the fields first when panels are up
    MangaFrame Fr;
    {
        // a cheap first pass to see what is needed (fields are not read when panels are down)
        MangaFrame probe;
        PoseField dummy;
        dummy.bh = (float)H; dummy.bw = (float)W; dummy.headX = dummy.midX = dummy.fullX = 0.5f * W;
        dummy.headY = dummy.midY = dummy.fullY = 0.5f * H;
        const PoseField* pd[2] = { &dummy, &dummy };
        mangaBuildFrame(P, L, Ck, slots, pd, (float)W, (float)H, ds, probe);
        bool need[2] = { false, false };
        if (!probe.panels) { if (probe.mix > 0.0f) need[probe.fullPose] = true; }
        else for (const MangaInst& I : probe.inst) need[I.pose] = true;
        for (int k = 0; k < 2; ++k)
            if (need[k]) mangaBuildField(*srcs[k].img, srcs[k].offX, srcs[k].offY, W, H, ds, P, L,
                                         (uint32_t)P.seed * 2u + (uint32_t)k + 1u, fields[k]);
        mangaBuildFrame(P, L, Ck, slots, pf, (float)W, (float)H, ds, Fr);
    }

    if (stats) {
        stats->p = Ck.p; stats->inTrans = Ck.inTrans; stats->swap = Ck.swap; stats->drawing = Ck.drawing;
        stats->panels = Fr.panels; stats->impact = Fr.impact; stats->slots = (int)slots.size();
        stats->instances = (int)Fr.inst.size(); stats->layout = L.layout; stats->heldOn = L.heldOn;
        stats->mix = Fr.mix; stats->shake = std::sqrt(Fr.shakeX * Fr.shakeX + Fr.shakeY * Fr.shakeY);
    }

    // ---- shading context
    ShadeCtx S;
    S.ds = ds;
    const float ang = P.screenAngle * kPI / 180.0f;
    S.ca = std::cos(ang); S.sa = std::sin(ang);
    S.cell = std::max(2.0f, P.dotSize * ds);
    S.invCell = 1.0f / S.cell;
    S.aaInv = S.cell / 4.4f;
    S.contrastF = 0.6f + 1.1f * saturate(P.toneContrast);
    S.blackL = 0.06f + 0.26f * saturate(P.blacks);
    S.tone = L.tone;
    S.accent = P.accentOn;
    S.accHue = std::fmod(std::fmod(P.accentHue, 360.0f) + 360.0f, 360.0f);
    S.accRange = clampf(P.accentRange, 1.0f, 180.0f);
    DecoCtx D;
    D.lines = L.lines; D.amount = P.linesAmount; D.density = clampf(P.linesDensity, 0.25f, 3.0f);
    D.ds = ds; D.seed = (uint32_t)P.seed; D.drawing = Ck.drawing;

    const float invP[3] = { S.paper[0] + S.ink[0], S.paper[1] + S.ink[1], S.paper[2] + S.ink[2] };

    // ---- full frame
    if (!Fr.panels) {
        const PoseField& F = fields[Fr.fullPose];
        const Src& sc = srcs[Fr.fullPose];
        const float m = Fr.mix;
        #pragma omp parallel for schedule(dynamic, 8)
        for (int y = 0; y < dst.h; ++y) {
            PF_Pixel* orow = dst.row(y);
            const int ly = y - oy;
            const int sy = ly - sc.offY;
            const PF_Pixel* srow = (sy >= 0 && sy < sc.img->h) ? sc.img->row(sy) : nullptr;
            for (int x = 0; x < dst.w; ++x) {
                const int lx = x - ox;
                const int sx = lx - sc.offX;
                PF_Pixel s0 = PF_Pixel();
                if (srow && sx >= 0 && sx < sc.img->w && ly >= 0 && ly < H && lx >= 0 && lx < W) s0 = srow[sx];
                PF_Pixel& o = orow[x];
                if (m <= 0.0f) { o = s0; continue; }
                if (lx < 0 || ly < 0 || lx >= W || ly >= H) { o = PF_Pixel(); continue; }
                float g[3];
                mangaShade(F, S, (float)lx, (float)ly, (float)lx, (float)ly, 1.0f, 0.0f, g);
                if (Fr.impact) for (int c = 0; c < 3; ++c) g[c] = invP[c] - g[c];
                const float sa = s0.alpha / 255.0f;
                const float oa = sa * (1.0f - m) + m;
                const float pr = (s0.red / 255.0f) * sa * (1.0f - m) + g[0] * m;
                const float pg = (s0.green / 255.0f) * sa * (1.0f - m) + g[1] * m;
                const float pb = (s0.blue / 255.0f) * sa * (1.0f - m) + g[2] * m;
                if (oa <= 1e-5f) { o = PF_Pixel(); continue; }
                o.alpha = to8(oa);
                o.red = to8(saturate(pr / oa)); o.green = to8(saturate(pg / oa)); o.blue = to8(saturate(pb / oa));
            }
        }
        return;
    }

    // ---- the page
    const float shX = Fr.shakeX, shY = Fr.shakeY;
    #pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < dst.h; ++y) {
        PF_Pixel* orow = dst.row(y);
        const int ly = y - oy;
        for (int x = 0; x < dst.w; ++x) {
            const int lx = x - ox;
            PF_Pixel& o = orow[x];
            if (lx < 0 || ly < 0 || lx >= W || ly >= H) { o = PF_Pixel(); continue; }
            const float X = (float)lx - shX, Y = (float)ly - shY;
            float acc[3] = { 0, 0, 0 }, accA = 0.0f;
            for (const MangaInst& I : Fr.inst) {
                if (X < I.bx0 || X > I.bx1 || Y < I.by0 || Y > I.by1) continue;
                const MangaSlot& s = slots[I.slot];
                const float px = X - I.ox, py = Y - I.oy;
                float d = 1e30f;
                for (size_t e = 0; e < s.nx.size(); ++e)
                    d = std::min(d, s.nx[e] * px + s.ny[e] * py - s.c[e] - (s.outer[e] ? I.gOut : I.gIn));
                const float cov = saturate(d + 0.5f);
                if (cov <= 0.0f) continue;
                const float bInk = (I.bw > 0.0f) ? saturate(I.bw - d + 0.5f) : 0.0f;
                float g[3] = { S.ink[0], S.ink[1], S.ink[2] };
                if (bInk < 1.0f) {
                    const float qx = px - s.cx, qy = py - s.cy;
                    const float cx = I.fx + (I.ct * qx + I.st * qy) / I.zoom;
                    const float cy = I.fy + (-I.st * qx + I.ct * qy) / I.zoom;
                    const float bg = I.deco ? mangaDeco(I, s, D, S, qx, qy, px, py) : 0.0f;
                    float c3[3];
                    mangaShade(fields[I.pose], S, cx, cy, px, py, I.zoom, bg, c3);
                    for (int c = 0; c < 3; ++c) g[c] = c3[c] + (S.ink[c] - c3[c]) * bInk;
                }
                const float w = (1.0f - accA) * cov;
                for (int c = 0; c < 3; ++c) acc[c] += w * g[c];
                accA += w;
                if (accA >= 0.999f) break;
            }
            for (int c = 0; c < 3; ++c) acc[c] += (1.0f - accA) * S.paper[c];   // the gutters
            if (Fr.impact) for (int c = 0; c < 3; ++c) acc[c] = invP[c] - acc[c];
            o.alpha = 255;
            o.red = to8(saturate(acc[0])); o.green = to8(saturate(acc[1])); o.blue = to8(saturate(acc[2]));
        }
    }
}

}   // namespace ztmanga
