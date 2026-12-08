/*
 * ZTFX_PaperFlip.h - the whole of ZT Paper Flip: a pose-to-pose transition
 * done the way a papercraft / stop-motion cut-out animator would do it.
 *
 * Shared by ZT_PaperFlip.cpp and tests/paperflip_preview.cpp, so the offline
 * preview runs the very code the plugin runs. Portable C++17, CPU only, no
 * file or network I/O, no state between frames: every frame is a pure function
 * of (the two drawings, the parameters, the frame number).
 *
 * HOW IT WORKS
 *
 * 1. The cut-out. Each pose becomes a paper card: the drawing printed on paper
 *    that was cut out around its silhouette with a thin white margin. The
 *    margin is an exact distance field (Felzenszwalb-Huttenlocher EDT) from the
 *    drawing's alpha, pushed in and out by two octaves of noise so the scissor
 *    line wanders and the edge looks slightly torn. A faint darker band sits on
 *    the cut edge (the paper's thickness) and a paper grain is baked into the
 *    card, so the grain travels WITH the card when it turns instead of
 *    swimming over it.
 *
 * 2. The fold. Every style is a small set of flat paper pieces in 3D, each one
 *    a rectangle of a card (a half, a strip, the whole thing) rotated about a
 *    hinge line. A plane seen through a pinhole camera is a homography, so each
 *    piece is drawn by inverse-mapping every output pixel through one 3x3
 *    matrix. The sign of that matrix's determinant says whether we see the
 *    front (the drawing) or the back (plain paper / card colour, or the other
 *    pose for a card flip). Pieces are painted back to front. Faces are lit by
 *    their normal (flat = unchanged, so the held poses are pixel-exact), and
 *    creases get a valley shade or a ridge highlight.
 *
 *      Flip       one card turns over; pose B is printed on its back
 *      Book Page  pose A is a page that turns away and is lifted off; pose B
 *                 is the page underneath
 *      Fold       A folds in half along the hinge, the folded card is swapped
 *                 for B (replacement animation), B unfolds
 *      Accordion  2-4 strips fold up like a fan, swap, the fan opens as B
 *      Pop-Up     A tips back into the page, B springs up out of it
 *
 * 3. The shadow. Each piece also casts a soft shadow onto the background as if
 *    it hovered above it: the higher a point lifts toward the camera, the
 *    further and softer its shadow falls (still one affine map per piece).
 *
 * 4. Timing. Stop-motion: the whole transition is shot on 2s or 3s (a new
 *    "photograph" every 2 or 3 frames at 24 fps, whatever the comp rate), each
 *    photograph a little out of register like a hand-moved cut-out, eased in
 *    and out, overshooting and settling. All closed form in the frame number.
 *
 * Coordinates: "layer space" is the input layer's pixel grid at the current
 * resolution. Every pixel-valued parameter in PaperParams is in FULL-resolution
 * pixels and is multiplied by ds here.
 */

#pragma once
#include "ZTFX_Common.h"

#include <cfloat>

namespace ztpaper {

using namespace ztfx;

enum { PFL_PLAY_AUTO = 1, PFL_PLAY_PROGRESS, PFL_PLAY_LOOP };
enum { PFL_STYLE_PRESET = 1, PFL_STYLE_FLIP, PFL_STYLE_BOOK, PFL_STYLE_FOLD, PFL_STYLE_ACCORDION, PFL_STYLE_POPUP };
enum { PFL_HINGE_PRESET = 1, PFL_HINGE_LEFT, PFL_HINGE_RIGHT, PFL_HINGE_TOP, PFL_HINGE_BOTTOM, PFL_HINGE_CENTRE };
enum { PFL_STRIPS_PRESET = 1, PFL_STRIPS_2, PFL_STRIPS_3, PFL_STRIPS_4 };
enum { PFL_PRESET_CARD = 1, PFL_PRESET_BOOK, PFL_PRESET_FOLD, PFL_PRESET_ACCORDION, PFL_PRESET_POPUP, PFL_PRESET_SHAKY };
constexpr int   PFL_PRESET_COUNT = 6;
constexpr float PFL_ANIM_FPS = 24.0f;      // timing is in frames at 24 fps, whatever the comp rate

// ------------------------------------------------------------------ params
// The default member initialisers ARE the plugin defaults: ParamsSetup reads
// them from a default-constructed PaperParams.
struct PaperParams {
    int   preset = PFL_PRESET_CARD;
    int   style = PFL_STYLE_PRESET;
    int   hinge = PFL_HINGE_PRESET;
    int   play = PFL_PLAY_AUTO;
    float progress = 0.5f;          // 0..1 (Play = Progress %)
    float durationFrames = 24.0f;   // frames @24 of the whole transition
    int   heldOn = 2;               // 1, 2 or 3 (2 = follow the preset)
    float holdFrames = 12.0f;       // frames @24 each pose holds in Loop A-B-A

    int   strips = PFL_STRIPS_PRESET;
    float perspective = 0.5f;       // 0 flat .. 1 strong
    float ease = 0.6f;              // 0 even .. 1 strong slow-in / slow-out
    float overshoot = 1.0f;         // x the preset's overshoot
    float wobble = 1.0f;            // x the preset's hand-moved jitter
    int   seed = 1;

    float borderWidth = 16.0f;      // px
    float roughness = 0.4f;         // 0 clean scissor cut .. 1 torn
    float borderR = 251, borderG = 249, borderB = 243;
    float grain = 0.35f;            // 0..1
    float backR = 228, backG = 219, backB = 203;

    float shadowDist = 16.0f;       // px
    float shadowAngle = 135.0f;     // degrees, AE convention (0 = up), toward the shadow
    float shadowSoft = 10.0f;       // px
    float shadowOpacity = 0.45f;    // 0..1

    float expand = 0.0f;            // px, used by the plugin's FrameSetup

    // test hooks (the preview harness only; the plugin never sets them)
    float testForceP = -1.0f;       // >= 0: the transition sits at this progress
};

// ----------------------------------------------------------------- presets
struct PaperPresetRow {
    int   style, hinge, strips, heldOn;
    float overshoot, wobble, ease;
};

inline const PaperPresetRow& paperPresetRow(int preset) {
    static const PaperPresetRow T[PFL_PRESET_COUNT] = {
        // style                 hinge               strips heldOn  ov     wob   ease
        { PFL_STYLE_FLIP,      PFL_HINGE_LEFT,   3,     2,   0.10f, 1.0f, 0.60f },   // Card Flip
        { PFL_STYLE_BOOK,      PFL_HINGE_LEFT,   3,     2,   0.08f, 0.8f, 0.55f },   // Book Page
        { PFL_STYLE_FOLD,      PFL_HINGE_LEFT,   3,     2,   0.14f, 1.0f, 0.60f },   // Fold Swap
        { PFL_STYLE_ACCORDION, PFL_HINGE_LEFT,   4,     2,   0.10f, 1.0f, 0.50f },   // Accordion
        { PFL_STYLE_POPUP,     PFL_HINGE_BOTTOM, 3,     2,   0.20f, 1.0f, 0.50f },   // Pop-Up Book
        { PFL_STYLE_FLIP,      PFL_HINGE_CENTRE, 3,     3,   0.16f, 3.0f, 0.35f },   // Shaky Stop-Motion
    };
    return T[std::min(PFL_PRESET_COUNT, std::max(1, preset)) - 1];
}

// What a frame actually uses, after the preset is applied.
struct PaperLook {
    int   style = PFL_STYLE_FLIP;
    int   hinge = PFL_HINGE_LEFT;   // never PRESET
    int   strips = 3;
    int   heldOn = 2;
    float ov = 0.1f;                // overshoot amount (fraction of the move)
    float wobPx = 2.0f;             // per-photograph register jitter, full-res px
    float wobDeg = 1.0f;            // per-photograph angle jitter of moving pieces
    float easeK = 2.8f;
};

// The preset is a starting point. Style / Hinge / Strips follow it while set to
// "From Preset"; Held On follows it while left at its default (2s); Overshoot
// and Wobble scale it; Ease and Perspective are taken as they are.
inline PaperLook paperResolve(const PaperParams& P) {
    const PaperPresetRow& R = paperPresetRow(P.preset);
    const PaperParams D;
    PaperLook L;
    L.style  = (P.style  > PFL_STYLE_PRESET)  ? P.style  : R.style;
    L.hinge  = (P.hinge  > PFL_HINGE_PRESET)  ? P.hinge  : R.hinge;
    L.strips = (P.strips > PFL_STRIPS_PRESET) ? P.strips : R.strips;
    L.strips = std::min(4, std::max(2, L.strips));
    L.heldOn = (P.heldOn == D.heldOn) ? R.heldOn : P.heldOn;
    L.heldOn = std::min(3, std::max(1, L.heldOn));
    L.ov     = clampf(R.overshoot * std::max(0.0f, P.overshoot), 0.0f, 0.6f);
    const float wob = R.wobble * std::max(0.0f, P.wobble);
    L.wobPx  = 2.0f * wob;
    L.wobDeg = 1.1f * wob;
    const float e = (P.ease == D.ease) ? R.ease : P.ease;
    L.easeK  = 1.0f + 1.6f * saturate(e);
    return L;
}

// ------------------------------------------------------------------- clock
struct PaperClock {
    double    p = 0.0;          // 0 = pose A at rest .. 1 = pose B at rest
    bool      inTrans = false;  // a photograph of the move (jitter on)
    bool      swap = false;     // Loop A-B-A return leg: B is the start pose
    long long drawing = 0;      // index of the photograph (seeds the jitter)
};

inline long long pfFloorDiv(long long a, long long b) {
    long long q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) --q;
    return q;
}

// frame24 = (time - Start) * 24, fractional allowed.
inline PaperClock paperClock(const PaperParams& P, const PaperLook& L, double frame24) {
    PaperClock C;
    const long long H = std::max(1, L.heldOn);
    const long long n = (long long)std::floor(frame24 + 1e-4);
    const long long k = pfFloorDiv(n, H);
    const double fq = (double)(k * H);        // the photograph this frame shows
    C.drawing = k;
    const double dur = std::max(1.0, (double)std::floor(P.durationFrames + 0.5f));
    if (P.testForceP >= 0.0f) {
        C.p = saturate(P.testForceP);
    } else if (P.play == PFL_PLAY_PROGRESS) {
        C.p = saturate(P.progress);
    } else if (P.play == PFL_PLAY_LOOP) {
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

// ----------------------------------------------------------- motion curves
inline float pfEase(float x, float k) {
    x = saturate(x);
    if (k <= 1.0001f) return x;
    const float a = std::pow(x, k), b = std::pow(1.0f - x, k);
    return a / (a + b);
}
inline float pfSeg(double p, double a, double b) {
    if (b <= a) return p >= b ? 1.0f : 0.0f;
    return saturate((float)((p - a) / (b - a)));
}
// 0 before a; eased to 1+ov at b; one damped swing back to exactly 1 at c.
inline float pfMoveSettle(double p, double a, double b, double c, float ov, float k) {
    if (p <= a) return 0.0f;
    if (p < b) return pfEase((float)((p - a) / (b - a)), k) * (1.0f + ov);
    if (p < c && ov > 0.0f) {
        const float y = (float)((p - b) / (c - b));
        return 1.0f + ov * std::cos(1.5f * kPI * y) * (1.0f - y) * (1.0f - y);
    }
    return 1.0f;
}

// ------------------------------------------------------------- paper card
struct PaperCard {
    int   w = 0, h = 0;
    float offX = 0, offY = 0;           // layer-space position of card pixel (0,0)
    std::vector<uint8_t> px;            // premultiplied r,g,b,a
    std::vector<uint8_t> grain;         // 0..255 paper grain, for the back face
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;   // layer-space bbox of the paper
    bool  empty = true;
};

namespace detail {

// 1-D squared distance transform of sampled function f (Felzenszwalb & Huttenlocher 2012).
inline void edt1d(const double* f, int n, double* d, int* v, double* z) {
    int k = 0;
    v[0] = 0; z[0] = -1e30; z[1] = 1e30;
    for (int q = 1; q < n; ++q) {
        double s = ((f[q] + (double)q * q) - (f[v[k]] + (double)v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        while (s <= z[k]) {
            --k;
            s = ((f[q] + (double)q * q) - (f[v[k]] + (double)v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        }
        ++k; v[k] = q; z[k] = s; z[k + 1] = 1e30;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < q) ++k;
        d[q] = ((double)q - v[k]) * ((double)q - v[k]) + f[v[k]];
    }
}

// Squared euclidean distance (px^2) from every pixel to the nearest "inside" pixel.
inline void edt2d(const std::vector<uint8_t>& inside, int w, int h, std::vector<float>& out) {
    const double INF = 1e20;
    std::vector<double> g((size_t)w * h);
    // columns
    #pragma omp parallel for schedule(static)
    for (int x = 0; x < w; ++x) {
        std::vector<double> f((size_t)h), d((size_t)h), z((size_t)h + 1);
        std::vector<int> v((size_t)h);
        for (int y = 0; y < h; ++y) f[y] = inside[(size_t)y * w + x] ? 0.0 : INF;
        edt1d(f.data(), h, d.data(), v.data(), z.data());
        for (int y = 0; y < h; ++y) g[(size_t)y * w + x] = d[y];
    }
    out.assign((size_t)w * h, 0.0f);
    // rows
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        std::vector<double> d((size_t)w), z((size_t)w + 1);
        std::vector<int> v((size_t)w);
        edt1d(&g[(size_t)y * w], w, d.data(), v.data(), z.data());
        for (int x = 0; x < w; ++x) out[(size_t)y * w + x] = (float)std::min(d[x], 1e18);
    }
}

inline void clearImg(Img& dst) {
    for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);
}

// 3x3 helpers (row-major)
inline void mul33(const double* a, const double* b, double* o) {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            o[r * 3 + c] = a[r * 3 + 0] * b[0 * 3 + c] + a[r * 3 + 1] * b[1 * 3 + c] + a[r * 3 + 2] * b[2 * 3 + c];
}
inline double det33(const double* m) {
    return m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
}
inline bool inv33(const double* m, double* o) {
    const double d = det33(m);
    if (std::fabs(d) < 1e-18) return false;
    const double id = 1.0 / d;
    o[0] = (m[4] * m[8] - m[5] * m[7]) * id;
    o[1] = (m[2] * m[7] - m[1] * m[8]) * id;
    o[2] = (m[1] * m[5] - m[2] * m[4]) * id;
    o[3] = (m[5] * m[6] - m[3] * m[8]) * id;
    o[4] = (m[0] * m[8] - m[2] * m[6]) * id;
    o[5] = (m[2] * m[3] - m[0] * m[5]) * id;
    o[6] = (m[3] * m[7] - m[4] * m[6]) * id;
    o[7] = (m[1] * m[6] - m[0] * m[7]) * id;
    o[8] = (m[0] * m[4] - m[1] * m[3]) * id;
    return true;
}

}   // namespace detail

/*
 * Cut a drawing out of paper.
 * art:   the drawing, straight alpha; its pixel (0,0) sits at layer (offX, offY)
 * seed:  the card's own scissor line (pose A and pose B are cut differently)
 */
inline void paperBuildCard(const Img& art, float offX, float offY, float ds,
                           const PaperParams& P, uint32_t seed, PaperCard& C) {
    using namespace detail;
    C = PaperCard();
    if (!art.base || art.w <= 0 || art.h <= 0) return;
    if (ds <= 0.0f) ds = 1.0f;
    const float bw = std::max(0.0f, P.borderWidth) * ds;
    const float rough = saturate(P.roughness);
    const int pad = (int)std::ceil(bw * (1.0f + 0.75f * rough) + 3.0f);
    C.w = art.w + 2 * pad; C.h = art.h + 2 * pad;
    C.offX = offX - (float)pad; C.offY = offY - (float)pad;
    const int W = C.w, Hh = C.h;

    std::vector<uint8_t> inside((size_t)W * Hh, 0);
    for (int y = 0; y < art.h; ++y) {
        const PF_Pixel* r = art.row(y);
        uint8_t* o = &inside[(size_t)(y + pad) * W + pad];
        for (int x = 0; x < art.w; ++x) o[x] = r[x].alpha >= 128 ? 1 : 0;
    }
    std::vector<float> d2;
    if (bw > 0.0f) edt2d(inside, W, Hh, d2);

    C.px.assign((size_t)W * Hh * 4, 0);
    C.grain.assign((size_t)W * Hh, 128);
    const float bR = clampf(P.borderR, 0, 255) / 255.0f, bG = clampf(P.borderG, 0, 255) / 255.0f, bB = clampf(P.borderB, 0, 255) / 255.0f;
    const float grainAmt = saturate(P.grain);
    const uint32_t s1 = seed * 7919u + 11u, s2 = seed * 104729u + 23u, s3 = seed * 1299709u + 5u, s4 = seed * 15485863u + 3u;
    const float reach = bw * (1.0f + 0.75f * rough) + 2.0f;
    const float edgeBand = std::max(1.0f, 1.6f * ds);
    const float inv255 = 1.0f / 255.0f;

    int bx0 = W, by0 = Hh, bx1 = -1, by1 = -1;
    #pragma omp parallel for schedule(dynamic, 16)
    for (int y = 0; y < Hh; ++y) {
        const int ay = y - pad;
        const PF_Pixel* arow = (ay >= 0 && ay < art.h) ? art.row(ay) : nullptr;
        const float ly = (float)y + C.offY;
        uint8_t* o = &C.px[(size_t)y * W * 4];
        uint8_t* go = &C.grain[(size_t)y * W];
        int rx0 = W, rx1 = -1;
        for (int x = 0; x < W; ++x) {
            const int ax = x - pad;
            float aa = 0, ar = 0, ag = 0, ab = 0;
            if (arow && ax >= 0 && ax < art.w) {
                const PF_Pixel& s = arow[ax];
                aa = s.alpha * inv255; ar = s.red * inv255; ag = s.green * inv255; ab = s.blue * inv255;
            }
            float paperA = 0.0f, edgeShade = 1.0f;
            if (bw > 0.0f) {
                const float d = std::sqrt(d2[(size_t)y * W + x]);
                if (d <= 0.0f) {
                    paperA = 1.0f;
                } else if (d < reach) {
                    const float lx = (float)x + C.offX;
                    const float nx = lx / ds, ny = ly / ds;
                    // the scissor line wanders (slow) and the fibres tear (fast)
                    const float wander = fbm2(nx / 38.0f, ny / 38.0f, s1) - 0.5f;
                    const float tear = vnoise2(nx / 3.1f, ny / 3.1f, s2) - 0.5f;
                    float r = bw * (1.0f + 1.25f * rough * wander) + rough * std::min(bw, 10.0f * ds) * 0.55f * tear;
                    r = std::max(r, 0.35f * bw);
                    paperA = saturate(r - d + 0.5f);
                    // the cut edge: a faint darker band, the paper's thickness
                    edgeShade = 1.0f - 0.10f * saturate((d - (r - edgeBand)) / edgeBand);
                }
            }
            const float A = std::max(paperA, aa);
            if (A <= 0.0f) continue;
            const float lx = (float)x + C.offX;
            const float nx = lx / ds, ny = ly / ds;
            const float g = 0.55f * vnoise2(nx / 1.35f, ny / 1.35f, s3) + 0.45f * fbm2(nx / 7.0f, ny / 7.0f, s4);
            const float gm = 1.0f - grainAmt * 0.20f * (g - 0.5f) * 2.0f;
            // drawing printed on the paper: art over paper, grain shows a little through the ink
            const float pr = bR * edgeShade, pg = bG * edgeShade, pb = bB * edgeShade;
            const float paperMix = (paperA > 0.0f) ? (1.0f - aa) : 0.0f;
            const float gmArt = 1.0f - grainAmt * 0.09f * (g - 0.5f) * 2.0f;
            float cr, cg, cb;
            if (paperA > 0.0f) {
                cr = ar * aa * gmArt + pr * paperMix * gm;
                cg = ag * aa * gmArt + pg * paperMix * gm;
                cb = ab * aa * gmArt + pb * paperMix * gm;
            } else {   // no border: the drawing alone, straight colour
                cr = ar * gmArt; cg = ag * gmArt; cb = ab * gmArt;
            }
            o[x * 4 + 0] = to8(saturate(cr) * A);
            o[x * 4 + 1] = to8(saturate(cg) * A);
            o[x * 4 + 2] = to8(saturate(cb) * A);
            o[x * 4 + 3] = to8(A);
            go[x] = to8(saturate(g));
            if (x < rx0) rx0 = x;
            if (x > rx1) rx1 = x;
        }
        if (rx1 >= 0) {
            #pragma omp critical(ztpaper_bbox)
            {
                bx0 = std::min(bx0, rx0); bx1 = std::max(bx1, rx1);
                by0 = std::min(by0, y);   by1 = std::max(by1, y);
            }
        }
    }
    if (bx1 >= 0) {
        C.empty = false;
        C.bx0 = (float)bx0 + C.offX; C.bx1 = (float)bx1 + 1.0f + C.offX;
        C.by0 = (float)by0 + C.offY; C.by1 = (float)by1 + 1.0f + C.offY;
    }
}

// Bilinear sample of a card at layer position (lx, ly): premultiplied 0..1 rgba.
inline void cardSample(const PaperCard& C, double lx, double ly, float out[4], float* grain = nullptr) {
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    if (grain) *grain = 0.5f;
    const double x = lx - C.offX, y = ly - C.offY;
    if (!(x > -1.0 && y > -1.0 && x < (double)C.w && y < (double)C.h)) return;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = (float)(x - x0), fy = (float)(y - y0);
    const float wt[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
    const int xs[4] = { x0, x0 + 1, x0, x0 + 1 }, ys[4] = { y0, y0, y0 + 1, y0 + 1 };
    float g = 0.0f, gw = 0.0f;
    for (int i = 0; i < 4; ++i) {
        if (xs[i] < 0 || ys[i] < 0 || xs[i] >= C.w || ys[i] >= C.h || wt[i] <= 0.0f) continue;
        const size_t k = (size_t)ys[i] * C.w + xs[i];
        const uint8_t* p = &C.px[k * 4];
        out[0] += p[0] * wt[i]; out[1] += p[1] * wt[i]; out[2] += p[2] * wt[i]; out[3] += p[3] * wt[i];
        g += C.grain[k] * wt[i]; gw += wt[i];
    }
    const float s = 1.0f / 255.0f;
    out[0] *= s; out[1] *= s; out[2] *= s; out[3] *= s;
    if (grain && gw > 0.0f) *grain = g / gw * s;
}

// --------------------------------------------------------------- the pieces
struct PaperCrease {
    bool  alongX = true;   // the crease line is vertical (distance measured in x)
    float c = 0;           // local coordinate of the crease line
    float amt = 0;         // 0..1
    float width = 10;      // px
    bool  ridge = false;   // ridge: highlight line + soft shade; valley: dark shade
};

struct PaperPiece {
    const PaperCard* card = nullptr;       // front face: this drawing
    const PaperCard* backCard = nullptr;   // back face: the other drawing (Flip), else plain paper
    bool   backMirrorX = true;
    double backAxis = 0;
    double O[3] = { 0, 0, 0 }, U[3] = { 1, 0, 0 }, V[3] = { 0, 1, 0 };   // world = O + uU + vV
    // the piece is the part of the card inside this local rectangle (half-open)
    double cu0 = -1e30, cu1 = 1e30, cv0 = -1e30, cv1 = 1e30;
    // Pop-Up: the page line; points beyond it are under the page
    bool   floorOn = false, floorAlongY = true;
    double floorC = 0, floorDir = -1;
    PaperCrease cr[3];
    int    nCrease = 0;
    float  gradAmt = 0;                     // shade toward the hinge (a page lifting)
    bool   gradAlongX = true;
    float  gradC = 0, gradLen = 1;
    bool   skip = false;
    // computed per frame
    double M[9], Mi[9], S[9], Si[9];
    bool   back = false, haveM = false, haveS = false;
    float  shade = 1.0f;
    double depth = 0;
    int    order = 0;
    int    bx0 = 0, by0 = 0, bx1 = -1, by1 = -1;   // dst-space bbox of the piece
    int    sx0 = 0, sy0 = 0, sx1 = -1, sy1 = -1;   // dst-space bbox of its shadow

    void addCrease(bool alongX, float c, float amt, float width, bool ridge) {
        if (nCrease >= 3 || amt <= 0.001f) return;
        PaperCrease& k = cr[nCrease++];
        k.alongX = alongX; k.c = c; k.amt = amt; k.width = std::max(1.0f, width); k.ridge = ridge;
    }
};

// world point = (along coordinate swung about a hinge) ; cross coordinate unchanged.
// local c on the hinge axis c0 sits at world (cW, zW); +1 of local c moves (ca, sa) in (along, z).
inline void pfHinge(PaperPiece& pc, bool alongX, double c0, double cW, double zW, double ca, double sa,
                    double tx = 0, double ty = 0, double tz = 0) {
    if (alongX) {
        pc.U[0] = ca; pc.U[1] = 0; pc.U[2] = sa;
        pc.V[0] = 0;  pc.V[1] = 1; pc.V[2] = 0;
        pc.O[0] = cW - c0 * ca + tx; pc.O[1] = ty; pc.O[2] = zW - c0 * sa + tz;
    } else {
        pc.U[0] = 1; pc.U[1] = 0;  pc.U[2] = 0;
        pc.V[0] = 0; pc.V[1] = ca; pc.V[2] = sa;
        pc.O[0] = tx; pc.O[1] = cW - c0 * ca + ty; pc.O[2] = zW - c0 * sa + tz;
    }
}
inline void pfClip(PaperPiece& pc, bool alongX, double lo, double hi) {
    if (alongX) { pc.cu0 = lo; pc.cu1 = hi; } else { pc.cv0 = lo; pc.cv1 = hi; }
}

struct PaperHinge { bool alongX = true; int dir = 1; };   // dir: the free part lies on +dir side
inline PaperHinge pfHingeOf(int hinge) {
    PaperHinge h;
    switch (hinge) {
        case PFL_HINGE_RIGHT:  h.alongX = true;  h.dir = -1; break;
        case PFL_HINGE_TOP:    h.alongX = false; h.dir = 1;  break;
        case PFL_HINGE_BOTTOM: h.alongX = false; h.dir = -1; break;
        default:               h.alongX = true;  h.dir = 1;  break;   // Left (and Centre)
    }
    return h;
}

struct PaperStats {
    double p = 0;
    bool   inTrans = false, swap = false;
    long long drawing = 0;
    int    pieces = 0, backPieces = 0;
    int    style = 0, hinge = 0;
};

// The pieces of one frame. cA = the pose being left, cB = the pose arrived at.
inline void paperBuildPieces(const PaperParams& P, const PaperLook& L, const PaperClock& C,
                             const PaperCard& cA, const PaperCard& cB, float ds,
                             std::vector<PaperPiece>& out) {
    out.clear();
    const double p = C.p;
    const float k = L.easeK;
    const uint32_t sd = (uint32_t)P.seed * 2654435761u + 977u;
    auto jit = [&](int idx) -> double {      // per-photograph angle jitter, degrees
        if (!C.inTrans) return 0.0;
        return (double)((hash2((uint32_t)(C.drawing * 7919 + 13), sd + (uint32_t)idx * 101u) - 0.5f) * 2.0f * L.wobDeg);
    };
    const double D2R = (double)kPI / 180.0;
    (void)ds;

    // union bbox (pop-up page line, flip axis)
    const PaperCard& bbA = cA.empty ? cB : cA;
    const PaperCard& bbB = cB.empty ? cA : cB;
    const double ux0 = std::min(bbA.bx0, bbB.bx0), ux1 = std::max(bbA.bx1, bbB.bx1);
    const double uy0 = std::min(bbA.by0, bbB.by0), uy1 = std::max(bbA.by1, bbB.by1);

    int style = L.style;
    int hinge = L.hinge;

    if (style == PFL_STYLE_FLIP) {
        // ---------------------------------------------------- one card turns over
        const bool spin = (hinge == PFL_HINGE_CENTRE);
        const PaperHinge h = pfHingeOf(spin ? PFL_HINGE_LEFT : hinge);
        const double c0 = std::floor(h.alongX ? 0.5 * (ux0 + ux1) : 0.5 * (uy0 + uy1)) + 0.5;
        const double half = 0.5 * (h.alongX ? (ux1 - ux0) : (uy1 - uy0));
        const float g = pfMoveSettle(p, 0.0, 0.72, 1.0, spin ? L.ov * 0.35f : L.ov, k);
        double th = spin ? 540.0 * g : 180.0 * g;
        if (C.inTrans && g > 0.0f) th += jit(0);
        const double t = th * D2R;
        PaperPiece pc;
        pc.card = &cA; pc.backCard = &cB; pc.backMirrorX = h.alongX; pc.backAxis = c0;
        const double lift = -0.6 * half * std::fabs(std::sin(t));
        pfHinge(pc, h.alongX, c0, c0, 0.0, std::cos(t), -h.dir * std::sin(t), 0, 0, lift);
        out.push_back(pc);
        return;
    }

    if (hinge == PFL_HINGE_CENTRE) hinge = (style == PFL_STYLE_POPUP) ? PFL_HINGE_BOTTOM : PFL_HINGE_LEFT;
    const PaperHinge h = pfHingeOf(hinge);

    if (style == PFL_STYLE_BOOK) {
        // ------------------------------------- A is a page that turns away from B
        const PaperCard& pg = cA;
        const double e0 = h.alongX ? (h.dir > 0 ? pg.bx0 : pg.bx1) : (h.dir > 0 ? pg.by0 : pg.by1);
        const double ext = h.alongX ? (pg.bx1 - pg.bx0) : (pg.by1 - pg.by0);
        const float g = pfMoveSettle(p, 0.0, 0.50, 0.64, L.ov, k);
        double th = (g <= 1.0f) ? 180.0 * g : 180.0 * (2.0 - g);     // lands and bounces
        if (C.inTrans && g > 0.0f) th += jit(0);
        th = std::min(180.0, th);
        const double t = th * D2R;
        const float r = pfSeg(p, 0.60, 0.90);
        const double rr = (double)(r * r);
        // B, the page underneath: revealed as the turning page's free edge sweeps past
        PaperPiece under;
        under.card = &cB;
        // replacement: B is laid down under the page once the page is well up
        // (a straight wipe would show B's corners as a hard rectangle)
        under.skip = (g < 0.30f) && p < 0.5;
        under.addCrease(h.alongX, (float)e0, 0.45f * (float)saturate((float)std::sin(t) * 1.5f), (float)(0.06 * ext), false);
        out.push_back(under);
        // the page; after it lands it is lifted off and slid away
        if (r < 0.999f && !(p >= 1.0)) {
            PaperPiece page;
            page.card = &cA;
            const double away = -h.dir * rr * 1.3 * ext;
            const double lift = -0.12 * ext * std::sin((double)kPI * r);
            pfHinge(page, h.alongX, e0, e0, 0.0, std::cos(t), -h.dir * std::sin(t),
                    h.alongX ? away : 0.0, h.alongX ? 0.0 : away, lift);
            page.gradAmt = 0.22f * (float)std::fabs(std::sin(t));
            page.gradAlongX = h.alongX; page.gradC = (float)e0; page.gradLen = (float)ext;
            out.push_back(page);
        }
        return;
    }

    // Fold / Accordion / Pop-Up share the two-stage clock: A folds away, B unfolds.
    if (style == PFL_STYLE_FOLD || style == PFL_STYLE_ACCORDION) {
        const float s1 = pfEase(pfSeg(p, 0.0, 0.36), k);
        const float s2 = pfMoveSettle(p, 0.50, 0.84, 1.0, L.ov * 0.5f, k);
        const bool onB = (p >= 0.5);
        const PaperCard& cd = onB ? cB : cA;
        const float closed = onB ? (1.0f - s2) : s1;     // 0 flat .. 1 fully folded
        const bool moving = C.inTrans && closed != 0.0f;
        const double e0lo = h.alongX ? cd.bx0 : cd.by0, e0hi = h.alongX ? cd.bx1 : cd.by1;
        const double ext = e0hi - e0lo;
        if (style == PFL_STYLE_FOLD) {
            const double c0 = std::floor(0.5 * (e0lo + e0hi)) + 0.5;
            double th = 180.0 * closed + (moving ? jit(1) : 0.0);
            const double t = th * D2R;
            const float fa = saturate((float)std::fabs(th) / 60.0f);
            PaperPiece st;                // the half that stays down
            st.card = &cd;
            if (h.dir > 0) pfClip(st, h.alongX, -1e30, c0); else pfClip(st, h.alongX, c0, 1e30);
            st.addCrease(h.alongX, (float)c0, 0.55f * fa, (float)(0.05 * ext), false);
            out.push_back(st);
            PaperPiece fl;                // the half that folds over
            fl.card = &cd;
            if (h.dir > 0) pfClip(fl, h.alongX, c0, 1e30); else pfClip(fl, h.alongX, -1e30, c0);
            pfHinge(fl, h.alongX, c0, c0, 0.0, std::cos(t), -h.dir * std::sin(t), 0, 0, -0.25 * fa);
            fl.addCrease(h.alongX, (float)c0, 0.9f * fa, (float)(1.4f * ds + 0.5f), true);
            fl.addCrease(h.alongX, (float)c0, 0.35f * fa, (float)(0.07 * ext), false);
            out.push_back(fl);
        } else {
            const int N = L.strips;
            const double sw = ext / N;
            const double a0 = (h.dir > 0) ? e0lo : e0hi;
            const double ph = (74.0 * closed + (moving ? jit(2) : 0.0)) * D2R;
            const double cph = std::cos(ph), sph = std::sin(ph);
            const float fa = saturate((float)std::fabs(ph / D2R) / 50.0f);
            // fold lines on half pixels, so a flat fan is pixel-exact and no pixel is in two strips
            double bnd[5];
            for (int i = 0; i <= N; ++i) bnd[i] = std::floor(a0 + h.dir * i * sw) + 0.5;
            double along = bnd[0], zi = 0.0;
            for (int i = 0; i < N; ++i) {
                PaperPiece s;
                s.card = &cd;
                const double ci0 = bnd[i], ci1 = bnd[i + 1];
                const double wi = std::fabs(ci1 - ci0);
                double lo = std::min(ci0, ci1), hi = std::max(ci0, ci1);
                const bool first = (i == 0), last = (i == N - 1);
                if (h.dir > 0) { if (first) lo = -1e30; if (last) hi = 1e30; }
                else           { if (first) hi = 1e30;  if (last) lo = -1e30; }
                pfClip(s, h.alongX, lo, hi);
                const double zs = (i % 2 == 0) ? -1.0 : 1.0;          // even strips rise toward camera
                pfHinge(s, h.alongX, ci0, along, zi, cph, h.dir * zs * sph);
                along += h.dir * wi * cph;
                zi += zs * wi * sph;
                // the strip's two folds: where it rises it starts in a valley and ends on a ridge
                const bool startRidge = (zs > 0);
                if (i > 0)     s.addCrease(h.alongX, (float)ci0, (startRidge ? 0.8f : 0.5f) * fa,
                                           startRidge ? (float)(1.4f * ds + 0.5f) : (float)(0.12 * sw), startRidge);
                if (i < N - 1) s.addCrease(h.alongX, (float)ci1, (!startRidge ? 0.8f : 0.5f) * fa,
                                           !startRidge ? (float)(1.4f * ds + 0.5f) : (float)(0.12 * sw), !startRidge);
                out.push_back(s);
            }
        }
        return;
    }

    // ------------------------------------------------------------------ Pop-Up
    {
        const double c0 = h.alongX ? (h.dir > 0 ? ux0 : ux1) : (h.dir > 0 ? uy0 : uy1);
        const double ext = h.alongX ? (ux1 - ux0) : (uy1 - uy0);
        // A tips back and slips under the page line; B springs up out of it
        const float a = pfSeg(p, 0.0, 0.42);
        const double thA = 96.0 * (double)(a * a) + ((C.inTrans && a > 0.0f && a < 1.0f) ? jit(3) : 0.0);
        const float b = pfMoveSettle(p, 0.24, 0.76, 1.0, L.ov * 0.6f, k);
        const double thB = 96.0 * (1.0 - (double)b) + ((C.inTrans && b > 0.0f) ? jit(4) : 0.0);
        auto stand = [&](const PaperCard& cd, double th) {
            if (th >= 95.5) return;
            PaperPiece s;
            s.card = &cd;
            const double t = th * D2R;
            pfHinge(s, h.alongX, c0, c0, 0.0, std::cos(t), h.dir * std::sin(t));   // + = tips back
            s.floorOn = true; s.floorAlongY = !h.alongX; s.floorC = c0; s.floorDir = h.dir;
            s.addCrease(h.alongX, (float)c0, 0.5f * saturate((float)std::fabs(th) / 45.0f), (float)(0.05 * ext), false);
            out.push_back(s);
        };
        stand(cA, thA);
        stand(cB, thB);
    }
}

// How far outside the layer the settings can reach, full-res px (FrameSetup).
inline float paperMargin(const PaperParams& P, int fullW, int fullH) {
    const PaperLook L = paperResolve(P);
    const float md = (float)std::max(fullW, fullH);
    float reach = 0.3f;
    switch (L.style) {
        case PFL_STYLE_BOOK:      reach = 1.05f; break;
        case PFL_STYLE_FLIP:      reach = (L.hinge == PFL_HINGE_CENTRE) ? 0.3f : 0.35f; break;
        case PFL_STYLE_FOLD:      reach = 0.25f; break;
        case PFL_STYLE_ACCORDION: reach = 0.25f; break;
        case PFL_STYLE_POPUP:     reach = 0.3f; break;
        default: break;
    }
    reach *= 0.6f + 0.8f * saturate(P.perspective);
    const float m = P.borderWidth * 1.8f + std::fabs(P.shadowDist) * 2.0f + P.shadowSoft * 3.0f
                  + L.wobPx * 4.0f + reach * md + std::max(0.0f, P.expand);
    return clampf(m, 0.0f, 2000.0f);
}

/*
 * A:        pose A (the effect's input), straight alpha
 * Bopt:     pose B, or null for "pose A mirrored"
 * dst:      output; pixel (ox, oy) of dst is layer pixel (0, 0). Every pixel is written.
 * frame24:  (time - Start) in frames at 24 fps. Ignored by Play = Progress %.
 */
inline void paperRender(const Img& A, const Img* Bopt, Img& dst, int ox, int oy, float ds,
                        const PaperParams& P, double frame24, PaperStats* stats) {
    using namespace detail;
    if (!dst.base || dst.w <= 0 || dst.h <= 0) return;
    if (stats) *stats = PaperStats();
    if (!A.base || A.w <= 0 || A.h <= 0) { clearImg(dst); return; }
    if (ds <= 0.0f) ds = 1.0f;

    const PaperLook L = paperResolve(P);
    const PaperClock Ck = paperClock(P, L, frame24);

    // ---- the two cut-outs ----
    std::vector<PF_Pixel> mirrorBuf;
    Img mirrorImg;
    const Img* B = (Bopt && Bopt->base && Bopt->w > 0 && Bopt->h > 0) ? Bopt : nullptr;
    if (!B) {
        // pose A flipped left-right about the middle of its own drawing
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
    PaperCard cardA, cardB;
    const uint32_t seed = (uint32_t)P.seed;
    paperBuildCard(A, 0.0f, 0.0f, ds, P, seed * 2u + 1u, cardA);
    paperBuildCard(*B, 0.0f, 0.0f, ds, P, seed * 2u + 2u, cardB);
    if (cardA.empty && cardB.empty) { clearImg(dst); return; }
    const PaperCard* c0 = &cardA;
    const PaperCard* c1 = &cardB;
    if (Ck.swap) std::swap(c0, c1);

    std::vector<PaperPiece> pcs;
    paperBuildPieces(P, L, Ck, *c0, *c1, ds, pcs);

    // ---- camera and the hand-moved register jitter ----
    const double maxDim = (double)std::max(std::max(A.w, A.h), std::max(B->w, B->h));
    const PaperCard& bA = c0->empty ? *c1 : *c0;
    const PaperCard& bB = c1->empty ? *c0 : *c1;
    const double cx = 0.5 * (std::min(bA.bx0, bB.bx0) + std::max(bA.bx1, bB.bx1));
    const double cy = 0.5 * (std::min(bA.by0, bB.by0) + std::max(bA.by1, bB.by1));
    const double ps = 1.0 - (double)saturate(P.perspective);
    const double Dcam = maxDim * (1.15 + 4.0 * ps * ps);
    double J[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    if (Ck.inTrans && (L.wobPx > 0.0f || L.wobDeg > 0.0f)) {
        const uint32_t sd = (uint32_t)P.seed * 40503u + 7u;
        const uint32_t dk = (uint32_t)(Ck.drawing * 2654435761ll);
        const double jx = (hash2(dk + 1u, sd) - 0.5f) * 2.0f * L.wobPx * ds;
        const double jy = (hash2(dk + 2u, sd) - 0.5f) * 2.0f * L.wobPx * ds;
        const double jr = (hash2(dk + 3u, sd) - 0.5f) * 2.0f * L.wobDeg * 0.3f * (double)kPI / 180.0;
        const double c = std::cos(jr), s = std::sin(jr);
        // rotate about the centre, then shift
        J[0] = c; J[1] = -s; J[2] = cx - c * cx + s * cy + jx;
        J[3] = s; J[4] = c;  J[5] = cy - s * cx - c * cy + jy;
    }
    const double h0 = 1.2 * maxDim;                       // how high the cut-out hovers
    const double sa = (double)P.shadowAngle * (double)kPI / 180.0;
    const double shx = (double)P.shadowDist * ds * std::sin(sa), shy = -(double)P.shadowDist * ds * std::cos(sa);
    const double Lx = -0.45, Ly = -0.55, Lz = -0.70;      // light from upper left, in front
    const double Ln = 1.0 / std::sqrt(Lx * Lx + Ly * Ly + Lz * Lz);
    const double n0L = 0.70 * Ln;                         // a card lying flat: unchanged

    double minZ = 0.0;
    int order = 0;
    for (PaperPiece& pc : pcs) {
        pc.order = order++;
        if (pc.skip || !pc.card || pc.card->empty) { pc.skip = true; continue; }
        const double* U = pc.U; const double* V = pc.V; const double* O = pc.O;
        const double H[9] = {
            Dcam * U[0] + cx * U[2], Dcam * V[0] + cx * V[2], Dcam * O[0] + cx * O[2],
            Dcam * U[1] + cy * U[2], Dcam * V[1] + cy * V[2], Dcam * O[1] + cy * O[2],
            U[2], V[2], Dcam + O[2] };
        mul33(J, H, pc.M);
        pc.haveM = inv33(pc.M, pc.Mi);
        if (!pc.haveM) { pc.skip = true; continue; }
        pc.back = det33(pc.M) < 0.0;
        // lighting by the visible face's normal
        double nx = U[1] * V[2] - U[2] * V[1], ny = U[2] * V[0] - U[0] * V[2], nz = U[0] * V[1] - U[1] * V[0];
        const double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-12) { nx /= -nl; ny /= -nl; nz /= -nl; }      // the front's normal (toward camera when flat)
        if (pc.back) { nx = -nx; ny = -ny; nz = -nz; }
        const double ndl = (nx * Lx + ny * Ly + nz * Lz) * Ln;
        pc.shade = clampf((float)(1.0 + 0.42 * (ndl - n0L)), 0.6f, 1.07f);
        // the local rectangle actually drawn: clip  x  card (and mirrored back card)
        double lu0 = pc.card->offX, lu1 = pc.card->offX + pc.card->w;
        double lv0 = pc.card->offY, lv1 = pc.card->offY + pc.card->h;
        if (pc.backCard && !pc.backCard->empty) {
            const PaperCard& bc = *pc.backCard;
            if (pc.backMirrorX) {
                lu0 = std::min(lu0, 2.0 * pc.backAxis - (bc.offX + bc.w)); lu1 = std::max(lu1, 2.0 * pc.backAxis - bc.offX);
                lv0 = std::min(lv0, (double)bc.offY); lv1 = std::max(lv1, (double)(bc.offY + bc.h));
            } else {
                lv0 = std::min(lv0, 2.0 * pc.backAxis - (bc.offY + bc.h)); lv1 = std::max(lv1, 2.0 * pc.backAxis - bc.offY);
                lu0 = std::min(lu0, (double)bc.offX); lu1 = std::max(lu1, (double)(bc.offX + bc.w));
            }
        }
        lu0 = std::max(lu0, pc.cu0); lu1 = std::min(lu1, pc.cu1);
        lv0 = std::max(lv0, pc.cv0); lv1 = std::min(lv1, pc.cv1);
        if (lu1 <= lu0 || lv1 <= lv0) { pc.skip = true; continue; }
        // depth (painter's order) at the rectangle's middle, and the screen bbox
        const double mu = 0.5 * (lu0 + lu1), mv = 0.5 * (lv0 + lv1);
        pc.depth = O[2] + mu * U[2] + mv * V[2];
        double sx0 = 1e30, sy0 = 1e30, sx1 = -1e30, sy1 = -1e30;
        const double cu[4] = { lu0, lu1, lu0, lu1 }, cvv[4] = { lv0, lv0, lv1, lv1 };
        for (int q = 0; q < 4; ++q) {
            const double* m = pc.M;
            const double w = m[6] * cu[q] + m[7] * cvv[q] + m[8];
            if (w <= 1e-9) { sx0 = -1e30; sy0 = -1e30; sx1 = 1e30; sy1 = 1e30; break; }
            const double X = (m[0] * cu[q] + m[1] * cvv[q] + m[2]) / w, Y = (m[3] * cu[q] + m[4] * cvv[q] + m[5]) / w;
            sx0 = std::min(sx0, X); sx1 = std::max(sx1, X); sy0 = std::min(sy0, Y); sy1 = std::max(sy1, Y);
            const double z = O[2] + cu[q] * U[2] + cvv[q] * V[2];
            minZ = std::min(minZ, z);
        }
        pc.bx0 = (int)std::max(0.0, std::floor(sx0 + ox) - 2);  pc.bx1 = (int)std::min((double)dst.w - 1, std::ceil(sx1 + ox) + 2);
        pc.by0 = (int)std::max(0.0, std::floor(sy0 + oy) - 2);  pc.by1 = (int)std::min((double)dst.h - 1, std::ceil(sy1 + oy) + 2);
        // the shadow: each point slides along the light by how high it floats
        const double Hs[9] = {
            U[0] - shx * U[2] / h0, V[0] - shx * V[2] / h0, O[0] + shx - shx * O[2] / h0,
            U[1] - shy * U[2] / h0, V[1] - shy * V[2] / h0, O[1] + shy - shy * O[2] / h0,
            0, 0, 1 };
        mul33(J, Hs, pc.S);
        pc.haveS = inv33(pc.S, pc.Si);
        if (pc.haveS) {
            double a0 = 1e30, b0 = 1e30, a1 = -1e30, b1 = -1e30;
            for (int q = 0; q < 4; ++q) {
                const double* m = pc.S;
                const double X = m[0] * cu[q] + m[1] * cvv[q] + m[2], Y = m[3] * cu[q] + m[4] * cvv[q] + m[5];
                a0 = std::min(a0, X); a1 = std::max(a1, X); b0 = std::min(b0, Y); b1 = std::max(b1, Y);
            }
            pc.sx0 = (int)std::max(0.0, std::floor(a0 + ox) - 2);  pc.sx1 = (int)std::min((double)dst.w - 1, std::ceil(a1 + ox) + 2);
            pc.sy0 = (int)std::max(0.0, std::floor(b0 + oy) - 2);  pc.sy1 = (int)std::min((double)dst.h - 1, std::ceil(b1 + oy) + 2);
        }
    }
    std::vector<const PaperPiece*> draw;
    for (const PaperPiece& pc : pcs) if (!pc.skip) draw.push_back(&pc);
    std::stable_sort(draw.begin(), draw.end(), [](const PaperPiece* a, const PaperPiece* b) {
        if (std::fabs(a->depth - b->depth) > 1e-6) return a->depth > b->depth;   // far first
        return a->order < b->order;
    });
    if (stats) {
        stats->p = Ck.p; stats->inTrans = Ck.inTrans; stats->swap = Ck.swap; stats->drawing = Ck.drawing;
        stats->pieces = (int)draw.size(); stats->style = L.style; stats->hinge = L.hinge;
        for (const PaperPiece* pc : draw) if (pc->back) ++stats->backPieces;
    }

    // a piece's local point, if the pixel lands on it (clip, page line)
    auto localOf = [](const PaperPiece& pc, const double* Mi, double X, double Y, double& u, double& v) -> bool {
        const double hw = Mi[6] * X + Mi[7] * Y + Mi[8];
        if (std::fabs(hw) < 1e-15) return false;
        u = (Mi[0] * X + Mi[1] * Y + Mi[2]) / hw;
        v = (Mi[3] * X + Mi[4] * Y + Mi[5]) / hw;
        if (u < pc.cu0 || u >= pc.cu1 || v < pc.cv0 || v >= pc.cv1) return false;
        if (pc.floorOn) {
            const double along = pc.floorAlongY ? (pc.O[1] + u * pc.U[1] + v * pc.V[1])
                                                : (pc.O[0] + u * pc.U[0] + v * pc.V[0]);
            if (pc.floorDir * (along - pc.floorC) < -0.25) return false;
        }
        return true;
    };
    auto faceAlpha = [](const PaperPiece& pc, double u, double v) -> float {
        float s[4];
        if (pc.back && pc.backCard) {
            if (pc.backMirrorX) cardSample(*pc.backCard, 2.0 * pc.backAxis - u, v, s);
            else                cardSample(*pc.backCard, u, 2.0 * pc.backAxis - v, s);
        } else {
            cardSample(*pc.card, u, v, s);
        }
        return s[3];
    };

    // ---- cast shadow, onto the background ----
    const float shOp = saturate(P.shadowOpacity);
    Plane shadow;
    const bool wantShadow = shOp > 0.0f && !draw.empty();
    if (wantShadow) {
        shadow.init(dst.w, dst.h);
        #pragma omp parallel for schedule(dynamic, 8)
        for (int y = 0; y < dst.h; ++y) {
            float* srow = shadow.row(y);
            const double Y = (double)(y - oy);
            for (const PaperPiece* pp : draw) {
                const PaperPiece& pc = *pp;
                if (!pc.haveS || y < pc.sy0 || y > pc.sy1) continue;
                for (int x = pc.sx0; x <= pc.sx1; ++x) {
                    double u, v;
                    if (!localOf(pc, pc.Si, (double)(x - ox), Y, u, v)) continue;
                    const float a = faceAlpha(pc, u, v);
                    if (a > 0.0f) srow[x] = 1.0f - (1.0f - srow[x]) * (1.0f - a);
                }
            }
        }
        const double lift = std::max(0.0, -minZ) / h0;
        const float sigma = std::max(0.0f, P.shadowSoft) * ds * (float)(0.75 + 1.2 * lift);
        blurPlane(shadow, sigma);
    }

    // ---- the pieces, back to front, over the shadow ----
    const float bkR = clampf(P.backR, 0, 255) / 255.0f, bkG = clampf(P.backG, 0, 255) / 255.0f, bkB = clampf(P.backB, 0, 255) / 255.0f;
    const float grainAmt = saturate(P.grain);
    const float shR = 22.0f / 255.0f, shG = 18.0f / 255.0f, shB = 28.0f / 255.0f;
    #pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < dst.h; ++y) {
        PF_Pixel* orow = dst.row(y);
        const double Y = (double)(y - oy);
        const float* srow = wantShadow ? shadow.row(y) : nullptr;
        for (int x = 0; x < dst.w; ++x) {
            float acc[4] = { 0, 0, 0, 0 };    // premultiplied r,g,b,a
            if (srow) {
                const float sa2 = srow[x] * shOp;
                acc[0] = shR * sa2; acc[1] = shG * sa2; acc[2] = shB * sa2; acc[3] = sa2;
            }
            const double X = (double)(x - ox);
            for (const PaperPiece* pp : draw) {
                const PaperPiece& pc = *pp;
                if (x < pc.bx0 || x > pc.bx1 || y < pc.by0 || y > pc.by1) continue;
                double u, v;
                if (!localOf(pc, pc.Mi, X, Y, u, v)) continue;
                float s[4];
                float m = pc.shade;
                for (int q = 0; q < pc.nCrease; ++q) {
                    const PaperCrease& k = pc.cr[q];
                    const float d = (float)std::fabs((k.alongX ? u : v) - (double)k.c);
                    if (k.ridge) {
                        const float t = d / k.width;
                        m *= 1.0f + 0.30f * k.amt * std::exp(-t * t);
                    } else {
                        m *= 1.0f - 0.42f * k.amt * std::exp(-d / k.width);
                    }
                }
                if (pc.gradAmt > 0.0f) {
                    const float d = (float)std::fabs((pc.gradAlongX ? u : v) - (double)pc.gradC);
                    m *= 1.0f - pc.gradAmt * (1.0f - saturate(d / std::max(1.0f, pc.gradLen)));
                }
                if (!pc.back) {
                    cardSample(*pc.card, u, v, s);
                } else if (pc.backCard) {
                    if (pc.backMirrorX) cardSample(*pc.backCard, 2.0 * pc.backAxis - u, v, s);
                    else                cardSample(*pc.backCard, u, 2.0 * pc.backAxis - v, s);
                } else {
                    // plain paper back: card colour, its own grain, a ghost of the print showing through
                    float g;
                    cardSample(*pc.card, u, v, s, &g);
                    if (s[3] > 0.0f) {
                        const float lum = (0.3f * s[0] + 0.59f * s[1] + 0.11f * s[2]) / s[3];
                        const float thr = 1.0f - 0.06f * (1.0f - saturate(lum));
                        const float gm = 1.0f - grainAmt * 0.22f * (g - 0.5f) * 2.0f;
                        s[0] = bkR * gm * thr * s[3]; s[1] = bkG * gm * thr * s[3]; s[2] = bkB * gm * thr * s[3];
                    }
                }
                if (s[3] <= 0.0f) continue;
                if (m != 1.0f) { s[0] *= m; s[1] *= m; s[2] *= m; }
                const float ia = 1.0f - s[3];
                acc[0] = s[0] + acc[0] * ia; acc[1] = s[1] + acc[1] * ia;
                acc[2] = s[2] + acc[2] * ia; acc[3] = s[3] + acc[3] * ia;
            }
            PF_Pixel& o = orow[x];
            if (acc[3] <= 1e-5f) { o.alpha = 0; o.red = o.green = o.blue = 0; continue; }
            const float ia = 1.0f / acc[3];
            o.alpha = to8(saturate(acc[3]));
            o.red   = to8(saturate(acc[0] * ia));
            o.green = to8(saturate(acc[1] * ia));
            o.blue  = to8(saturate(acc[2] * ia));
        }
    }
}

}   // namespace ztpaper
