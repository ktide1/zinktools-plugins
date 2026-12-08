/*
 * ZTFX_PoseToPose.h - the whole of ZT Pose to Pose: two drawings of a character
 * in, an anime-timed move between them out.
 *
 * Shared by ZT_PoseToPose.cpp and tests/posetopose_preview.cpp, so the offline
 * preview runs the very code the plugin runs. Portable C++17, CPU only, no
 * file or network I/O, no state between frames: every frame is a pure function
 * of (the two drawings, the parameters, the frame number).
 *
 * HOW IT WORKS
 *
 * 1. Correspondence. Up to ten manual point pairs (a spot on pose A, the same
 *    spot on pose B). With fewer than three, Auto Match derives pairs from the
 *    two silhouettes: centroid, extremal points (top, bottom, left, right, the
 *    four diagonals) and the farthest points along the principal axes, matched
 *    in order. A pair whose B point disagrees with the overall fit by more
 *    than Auto Match Tolerance is replaced by the fitted position: a raised
 *    hand must not be matched to the head just because both are "the top".
 *
 * 2. The move of each pair. The pairs' best-fit rotation / scale / shift is
 *    interpolated as a ROTATION (angle, not a straight blend of positions, the
 *    point of as-rigid-as-possible shape interpolation, Alexa et al. 2000), the
 *    remainder is added linearly, and each pair bulges onto an arc. The same
 *    formula evaluated below 0 or above 1 gives the anticipation and the
 *    overshoot for free.
 *
 * 3. The warp. Rigid / similarity moving least squares (Schaefer, McPhail and
 *    Warren 2006, closed form) carries pose A's mesh from its points to the
 *    moving points, and pose B's mesh from ITS points to the same moving
 *    points, so both drawings are always in the same in-between shape. The mesh
 *    is drawn FORWARD (triangles with a shared-edge rule), so there are no
 *    holes and no seams.
 *
 * 4. Timing. One master curve: hold A, anticipation (below 0), the move with
 *    slow-out / slow-in and a favoured breakdown, overshoot (above 1), a damped
 *    settle that lands exactly on 1, hold B. Pairs can start one after another
 *    (successive breaking of joints). Holds are held on 1s / 2s / 3s; the move
 *    is always on ones.
 *
 * 5. Smear. On the fastest frames of the move each mesh node is drawn at a
 *    slightly EARLIER time the further it sits on the trailing side of its own
 *    part, so the part stretches from where it was to where it is, along its
 *    own arc; a part that is not moving has nothing to stretch. Multiples draws
 *    hard-edged earlier copies instead, Speed Lines draws streaks along the
 *    paths. The change from drawing A to drawing B is a hard cut placed under
 *    that smear (or a short dissolve, or a full morph).
 *
 * Coordinates: "layer space" is the input layer's pixel grid at the current
 * resolution. Every pixel-valued parameter in PoseParams is in FULL-resolution
 * pixels and is multiplied by ds here.
 */

#pragma once
#include "ZTFX_Common.h"

#include <cfloat>

namespace ztpose {

using namespace ztfx;

constexpr int PP_MANUAL    = 10;   // manual pairs
constexpr int PP_AUTO      = 13;   // auto candidates
constexpr int PP_MAX_PAIRS = PP_MANUAL + PP_AUTO;
constexpr int PP_K         = 9;    // time samples across a smear

enum { PP_PLAY_AUTO = 1, PP_PLAY_PROGRESS, PP_PLAY_LOOP };
enum { PP_NOB_MIRROR = 1, PP_NOB_LEAN, PP_NOB_TURN };
enum { PP_BLEND_CUT = 1, PP_BLEND_DISSOLVE, PP_BLEND_MORPH };
enum { PP_SMEAR_STRETCH = 1, PP_SMEAR_MULTI, PP_SMEAR_LINES, PP_SMEAR_BOTH, PP_SMEAR_NONE };
enum { PP_ARC_AWAY = 1, PP_ARC_UP, PP_ARC_DOWN };
enum { PP_LEAD_ROOT = 1, PP_LEAD_TIP, PP_LEAD_TOP, PP_LEAD_BOTTOM };
enum { PP_COMP_ANIM = 1, PP_COMP_ONION, PP_COMP_GUIDES };
enum { PP_LINE_ART = 1, PP_LINE_CUSTOM };
constexpr int PP_PRESET_COUNT = 9;

// ------------------------------------------------------------------ params
// The default member initialisers ARE the plugin defaults: ParamsSetup reads
// them from a default-constructed PoseParams.
struct PoseParams {
    int   preset = 1;

    int   noPoseB = PP_NOB_LEAN;
    float noPoseBAmount = 1.0f;

    int   play = PP_PLAY_AUTO;
    float progress = 0.5f;          // 0..1 (Play = Progress %)
    float durationFrames = 0.0f;    // 0 = the sum of the phases

    bool  autoMatch = true;
    float autoTol = 0.15f;          // of the silhouette size
    float stiffness = 1.0f;         // 1 rigid .. 0 similarity (parts may scale)
    float falloff = 1.0f;           // MLS weight exponent
    float bOffX = 0.0f, bOffY = 0.0f;   // px, where pose B's layer sits

    bool  manOn[PP_MANUAL] = { false, false, false, false, false, false, false, false, false, false };
    float manAx[PP_MANUAL] = { 0 }, manAy[PP_MANUAL] = { 0 };   // px, full res
    float manBx[PP_MANUAL] = { 0 }, manBy[PP_MANUAL] = { 0 };

    float holdA = 4, antFrames = 4, moveFrames = 4, overFrames = 2, settleFrames = 6, holdB = 8;
    int   heldOn = 2;               // 1, 2 or 3
    float antAmount = 0.12f;
    float overAmount = 0.10f;
    float wobbles = 2.0f;
    float ease = 0.6f;              // 0 even spacing .. 1 strong slow-out / slow-in
    float favor = 0.0f;             // -1 breakdown near A .. +1 near B

    float arc = 0.25f;
    int   arcDir = PP_ARC_AWAY;
    int   lead = PP_LEAD_ROOT;
    float overlap = 0.5f;           // frames between the first and the last pair starting

    int   blend = PP_BLEND_CUT;
    float cutPoint = 0.5f;
    float dissolve = 0.3f;

    int   smearStyle = PP_SMEAR_STRETCH;
    int   smearFrames = 2;
    float smearLength = 1.0f;       // in frames of travel
    float smearTaper = 0.4f;
    float protect = 0.25f;
    int   multiCount = 3;
    float multiOpacity = 1.0f;
    float multiFade = 0.3f;
    int   lineCount = 40;
    float lineWidth = 3.0f;         // px
    int   lineColourMode = PP_LINE_ART;
    float lineR = 255, lineG = 255, lineB = 255;
    float lineOpacity = 0.9f;

    float boil = 0.0f;              // px
    float boilScale = 60.0f;        // px
    int   boilEvery = 3;            // frames
    int   seed = 1;

    bool  showGuides = false;
    float gaR = 60, gaG = 170, gaB = 255;     // pose A guide colour
    float gbR = 255, gbG = 90, gbB = 110;     // pose B guide colour
    float guideSize = 1.0f;
    float guideOpacity = 0.9f;
    int   composite = PP_COMP_ANIM;
    float onionOpacity = 0.35f;
    float meshPx = 8.0f;            // px
    float expand = 150.0f;          // px, used by the plugin's FrameSetup

    // test hooks (the preview harness only; the plugin never sets them)
    float testForceU = -1000.0f;    // > -999: every pair sits at this u
    bool  testNoShortcut = false;   // never take the "nothing moved" copy path
};

// ----------------------------------------------------------------- presets
struct PosePresetRow {
    float holdA, ant, mv, ov, st;
    float antAmt, ovAmt, wob, ease, favor, arc, overlap;
    int   smearFrames;
    float smearLen, taper;
    int   style;      // 0 = leave the popup alone
    int   blend;      // 0 = leave the popup alone
};

inline const PosePresetRow& posePresetRow(int preset) {
    static const PosePresetRow T[PP_PRESET_COUNT] = {
        //  hA ant mv ov st   antA   ovA  wob  ease  favor  arc  ovl  sf  slen taper style blend
        {   4,  4,  4, 2,  6, 0.12f, 0.10f, 2, 0.60f,  0.0f, 0.25f, 0.5f, 2, 1.0f, 0.40f, 0, 0 },                 // Anime Snap
        {   3,  2,  2, 1,  4, 0.06f, 0.16f, 2, 0.30f,  0.3f, 0.15f, 0.25f, 1, 1.3f, 0.30f, 0, 0 },                 // Snappy Hit
        {   4,  9,  3, 3,  9, 0.28f, 0.12f, 2, 0.70f,  0.2f, 0.30f, 0.75f, 2, 1.2f, 0.45f, PP_SMEAR_BOTH, 0 },     // Heavy Wind-Up
        {   4,  3,  8, 3,  8, 0.05f, 0.04f, 1, 0.85f,  0.0f, 0.35f, 1.0f, 1, 0.5f, 0.30f, 0, PP_BLEND_DISSOLVE }, // Soft Turn
        {   4,  3,  3, 2,  8, 0.18f, 0.22f, 3, 0.50f,  0.4f, 0.60f, 1.5f, 2, 1.6f, 0.70f, 0, 0 },                 // Whip
        {   3,  1,  2, 2,  3, 0.04f, 0.25f, 1, 0.20f,  0.5f, 0.00f, 0.0f, 1, 0.8f, 0.20f, PP_SMEAR_MULTI, 0 },    // Pop
        {   4,  3,  4, 3, 14, 0.10f, 0.20f, 5, 0.55f,  0.0f, 0.25f, 0.75f, 2, 1.0f, 0.40f, 0, 0 },                // Bounce Settle
        {   6,  6, 12, 4, 10, 0.06f, 0.03f, 1, 0.90f, -0.25f, 0.30f, 1.25f, 1, 0.4f, 0.30f, 0, PP_BLEND_MORPH },   // Slow Reveal
        {   4,  0,  6, 0,  0, 0.00f, 0.00f, 0, 0.00f,  0.0f, 0.00f, 0.0f, 1, 0.0f, 0.00f, PP_SMEAR_NONE, 0 },     // Robot
    };
    return T[std::min(PP_PRESET_COUNT, std::max(1, preset)) - 1];
}

// The preset is a starting point: each slider multiplies the preset's value by
// (slider / slider default), so at default sliders you get the preset and a
// moved slider scales it. Favor (default 0) adds instead. The Smear Style and
// Blend popups follow the preset only while they are left at their defaults.
inline PoseParams poseResolve(const PoseParams& P) {
    PoseParams E = P;
    const PoseParams D;
    const PosePresetRow& R = posePresetRow(P.preset);
    auto sc = [](float presetV, float userV, float defV) { return presetV * (userV / defV); };
    auto fr = [](float v, float lo) { return std::max(lo, std::floor(v + 0.5f)); };
    E.holdA        = fr(sc(R.holdA, P.holdA, D.holdA), 0);
    E.antFrames    = fr(sc(R.ant, P.antFrames, D.antFrames), 0);
    E.moveFrames   = fr(sc(R.mv, P.moveFrames, D.moveFrames), 1);
    E.overFrames   = fr(sc(R.ov, P.overFrames, D.overFrames), 0);
    E.settleFrames = fr(sc(R.st, P.settleFrames, D.settleFrames), 0);
    E.holdB        = fr(P.holdB, 0);
    E.antAmount    = clampf(sc(R.antAmt, P.antAmount, D.antAmount), 0.0f, 1.0f);
    E.overAmount   = clampf(sc(R.ovAmt, P.overAmount, D.overAmount), 0.0f, 1.0f);
    E.wobbles      = clampf(sc(R.wob, P.wobbles, D.wobbles), 0.0f, 12.0f);
    E.ease         = clampf(sc(R.ease, P.ease, D.ease), 0.0f, 1.0f);
    E.favor        = clampf(R.favor + P.favor, -1.0f, 1.0f);
    E.arc          = clampf(sc(R.arc, P.arc, D.arc), 0.0f, 2.0f);
    E.overlap      = clampf(sc(R.overlap, P.overlap, D.overlap), 0.0f, 24.0f);
    E.smearFrames  = std::min(4, std::max(1, (int)(sc((float)R.smearFrames, (float)P.smearFrames, (float)D.smearFrames) + 0.5f)));
    E.smearLength  = clampf(sc(R.smearLen, P.smearLength, D.smearLength), 0.0f, 4.0f);
    E.smearTaper   = clampf(sc(R.taper, P.smearTaper, D.smearTaper), 0.0f, 1.0f);
    if (R.style && P.smearStyle == D.smearStyle) E.smearStyle = R.style;
    if (R.blend && P.blend == D.blend) E.blend = R.blend;
    if (E.antFrames < 0.5f) E.antAmount = 0.0f;
    if (E.overFrames + E.settleFrames < 0.5f) E.overAmount = 0.0f;

    // Duration: stretch the five phases to that many frames, keeping their balance.
    if (P.durationFrames >= 1.0f) {
        const float sum = E.holdA + E.antFrames + E.moveFrames + E.overFrames + E.settleFrames;
        const float k = P.durationFrames / std::max(1.0f, sum);
        E.holdA = fr(E.holdA * k, 0);
        E.antFrames = (E.antFrames > 0) ? fr(E.antFrames * k, 1) : 0;
        E.moveFrames = fr(E.moveFrames * k, 1);
        E.overFrames = (E.overFrames > 0) ? fr(E.overFrames * k, 1) : 0;
        E.settleFrames = (E.settleFrames > 0) ? fr(E.settleFrames * k, 1) : 0;
    }
    E.heldOn = std::min(3, std::max(1, P.heldOn));
    E.multiCount = std::min(5, std::max(2, P.multiCount));
    E.boilEvery = std::max(1, P.boilEvery);
    return E;
}

// ------------------------------------------------------------------- clock
// Everything below takes the RESOLVED params (poseResolve).
struct PoseClock {
    float hA = 0, an = 0, mv = 1, ov = 0, st = 0, hB = 0, tail = 0;
    float antAmt = 0, ovAmt = 0, wob = 0, easeK = 1, gamma = 1;
    int   heldOn = 1, play = PP_PLAY_AUTO;
    int   smearFirst = 0, smearLast = -1;      // leg-local frame numbers that smear
    float leg() const { return hA + an + mv + ov + st + tail; }
};

inline float poseEase(float x, float k, float gamma) {
    x = saturate(x);
    if (gamma != 1.0f) x = std::pow(x, gamma);
    if (k <= 1.0001f) return x;
    const float a = std::pow(x, k), b = std::pow(1.0f - x, k);
    return a / (a + b);
}

// The master curve of one leg: 0 = pose A, 1 = pose B, below 0 = anticipation,
// above 1 = overshoot. f = frames since the leg began (may be fractional).
inline float poseCurve(const PoseClock& C, double fd) {
    float f = (float)fd;
    if (f <= C.hA) return 0.0f;
    f -= C.hA;
    const float a0 = (C.an > 0) ? -C.antAmt : 0.0f;
    if (f < C.an) {
        const float x = f / C.an;
        return a0 * (x * x * (3.0f - 2.0f * x));
    }
    f -= C.an;
    const float peak = 1.0f + C.ovAmt;
    if (f < C.mv) return lerpf(a0, peak, poseEase(f / C.mv, C.easeK, C.gamma));
    f -= C.mv;
    if (C.ovAmt <= 0.0f) return 1.0f;
    const bool wob = (C.wob > 0.01f && C.st > 0);
    if (f < C.ov) {
        const float x = f / C.ov;
        return wob ? 1.0f + C.ovAmt * std::cos(x * kPI * 0.5f)
                   : 1.0f + C.ovAmt * 0.5f * (1.0f + std::cos(x * kPI));
    }
    f -= C.ov;
    if (wob && f < C.st) {
        const float y = f / C.st;
        const float fall = (1.0f - y) * (1.0f - y);
        if (C.ov <= 0) return 1.0f + C.ovAmt * std::cos(kPI * C.wob * y) * fall;
        const float d = clampf(C.st / (2.0f * C.wob * C.ov), 0.15f, 0.6f);
        return 1.0f - C.ovAmt * d * std::sin(kPI * C.wob * y) * fall;
    }
    return 1.0f;
}

inline PoseClock poseClock(const PoseParams& E) {
    PoseClock C;
    C.hA = E.holdA; C.an = E.antFrames; C.mv = std::max(1.0f, E.moveFrames);
    C.ov = E.overFrames; C.st = E.settleFrames; C.hB = E.holdB;
    C.tail = std::ceil(E.overlap - 1e-4f);
    if (C.tail < 0) C.tail = 0;
    C.antAmt = E.antAmount; C.ovAmt = E.overAmount; C.wob = E.wobbles;
    C.easeK = 1.0f + 3.0f * E.ease;
    C.gamma = std::pow(2.0f, -1.5f * E.favor);
    C.heldOn = E.heldOn; C.play = E.play;
    // the smear sits on the fastest drawings of the move: the contiguous run
    // of Smear Frames drawings that covers the most travel
    const int s1 = (int)(C.hA + C.an), n = (int)C.mv;
    const int want = std::min(n, E.smearFrames);
    float best = -1.0f; int bestAt = 1;
    for (int a = 1; a + want - 1 <= n; ++a) {
        float sum = 0;
        for (int k = a; k < a + want; ++k)
            sum += std::fabs(poseCurve(C, s1 + k) - poseCurve(C, s1 + k - 1));
        if (sum > best + 1e-6f) { best = sum; bestAt = a; }
    }
    C.smearFirst = s1 + bestAt;
    C.smearLast = s1 + bestAt + want - 1;
    return C;
}

// u at an absolute time (frames since Start; fractional allowed).
inline float poseU(const PoseClock& C, double f) {
    if (C.play == PP_PLAY_LOOP) {
        const double half = (double)C.leg() + C.hB, per = 2.0 * half;
        if (per <= 0.0) return 0.0f;
        double m = std::fmod(f, per);
        if (m < 0) m += per;
        return (m < half) ? poseCurve(C, m) : 1.0f - poseCurve(C, m - half);
    }
    if (f <= 0.0) return 0.0f;
    return poseCurve(C, f);
}

struct PoseFrame {
    double fq = 0;        // the (held) time this frame's drawing belongs to
    bool   move = false;  // a drawing of the move (always on ones)
    bool   smear = false;
    long long index = 0;  // integer frame number
    float  g = 0;         // the master curve at fq
};

// Which drawing does this frame show? Holds, anticipation and settle are held
// on 1s / 2s / 3s from the start of their phase; the move is on ones.
inline PoseFrame poseFrame(const PoseClock& C, double fRaw) {
    PoseFrame F;
    const long long n = (long long)std::floor(fRaw + 1e-3);
    F.index = n;
    long long local = n, base = 0;
    if (C.play == PP_PLAY_LOOP) {
        const long long half = (long long)(C.leg() + C.hB);
        if (half > 0) {
            long long q = n / half;
            if (n < 0 && (n % half) != 0) --q;
            local = n - q * half; base = q * half;
        }
    }
    const long long s0 = (long long)C.hA, s1 = s0 + (long long)C.an, s2 = s1 + (long long)C.mv;
    if (local > s1 && local <= s2) {
        F.move = true;
        F.fq = (double)n;
        F.smear = (local >= C.smearFirst && local <= C.smearLast);
    } else {
        const long long ps = (local <= s0) ? 0 : (local <= s1 ? s0 : s2);
        const long long H = std::max(1, C.heldOn);
        long long k = (local - ps) / H;
        if (local - ps < 0) k = 0;
        F.fq = (double)(base + ps + k * H);
    }
    F.g = poseU(C, F.fq);
    return F;
}

inline float poseTotalFrames(const PoseParams& Praw) {
    return poseClock(poseResolve(Praw)).leg();
}

// How far outside the layer the settings can reach, full-res px (FrameSetup).
inline float poseMargin(const PoseParams& Praw, int fullW, int fullH) {
    const PoseParams E = poseResolve(Praw);
    const float reach = std::max(E.antAmount, E.overAmount) * 0.5f * (float)std::max(fullW, fullH);
    return clampf(E.expand + reach, 0.0f, 2000.0f);
}

// ------------------------------------------------------------ a drawing
struct PoseDrawing {
    Img   img;
    float offX = 0, offY = 0;       // layer-space position of img pixel (0,0)
    int   gs = 8, gw = 0, gh = 0;   // cell size (px), node counts
    std::vector<float> rx, ry;      // node rest positions, layer space
    std::vector<float> cov;         // per cell: mean alpha 0..1
    std::vector<uint8_t> active;    // per cell: has any alpha
    std::vector<uint8_t> used;      // per node: touches an active cell
    // local shape of the artwork around each node (built on demand for the smear)
    bool  haveLocal = false;
    std::vector<float> lcx, lcy, lxx, lxy, lyy;
    int cw() const { return gw - 1; }
    int ch() const { return gh - 1; }
};

inline void poseBuildDrawing(const Img& img, float offX, float offY, int gs, PoseDrawing& D) {
    D.img = img; D.offX = offX; D.offY = offY;
    D.gs = std::max(2, gs);
    const int cw = (img.w + D.gs - 1) / D.gs, ch = (img.h + D.gs - 1) / D.gs;
    D.gw = cw + 1; D.gh = ch + 1;
    D.rx.resize((size_t)D.gw * D.gh); D.ry.resize((size_t)D.gw * D.gh);
    for (int j = 0; j < D.gh; ++j)
        for (int i = 0; i < D.gw; ++i) {
            // cell edges sit half a pixel off the pixel centres, so no centre
            // ever lies exactly on a rest edge
            D.rx[(size_t)j * D.gw + i] = offX + (float)(i * D.gs) - 0.5f;
            D.ry[(size_t)j * D.gw + i] = offY + (float)(j * D.gs) - 0.5f;
        }
    D.cov.assign((size_t)cw * ch, 0.0f);
    D.active.assign((size_t)cw * ch, 0);
    D.used.assign((size_t)D.gw * D.gh, 0);
    D.haveLocal = false;
    if (!img.base || img.w <= 0 || img.h <= 0) return;
    std::vector<unsigned> sum((size_t)cw);
    const float inv = 1.0f / (255.0f * (float)(D.gs * D.gs));
    for (int j = 0; j < ch; ++j) {
        std::fill(sum.begin(), sum.end(), 0u);
        const int y1 = std::min(img.h, (j + 1) * D.gs);
        for (int y = j * D.gs; y < y1; ++y) {
            const PF_Pixel* sp = img.row(y);
            for (int i = 0; i < cw; ++i) {
                const int x1 = std::min(img.w, (i + 1) * D.gs);
                unsigned s = 0;
                for (int x = i * D.gs; x < x1; ++x) s += sp[x].alpha;
                sum[(size_t)i] += s;
            }
        }
        for (int i = 0; i < cw; ++i) {
            if (!sum[(size_t)i]) continue;
            const size_t c = (size_t)j * cw + i;
            D.cov[c] = (float)sum[(size_t)i] * inv;
            D.active[c] = 1;
            const size_t k = (size_t)j * D.gw + i;
            D.used[k] = D.used[k + 1] = D.used[k + D.gw] = D.used[k + D.gw + 1] = 1;
        }
    }
}

// Local centre and spread of the artwork around every node: which way is
// "across" a limb and how wide it is, without knowing what a limb is.
inline void poseBuildLocal(PoseDrawing& D, float sigmaPx) {
    if (D.haveLocal) return;
    const int cw = D.cw(), ch = D.ch();
    Plane m0, mx, my, mxx, mxy, myy;
    m0.init(cw, ch); mx.init(cw, ch); my.init(cw, ch); mxx.init(cw, ch); mxy.init(cw, ch); myy.init(cw, ch);
    for (int j = 0; j < ch; ++j)
        for (int i = 0; i < cw; ++i) {
            const float a = D.cov[(size_t)j * cw + i];
            if (a <= 0.0f) continue;
            // cell-grid units keep the sums small; converted back below
            const float x = (float)i + 0.5f, y = (float)j + 0.5f;
            m0.at(i, j) = a; mx.at(i, j) = a * x; my.at(i, j) = a * y;
            mxx.at(i, j) = a * x * x; mxy.at(i, j) = a * x * y; myy.at(i, j) = a * y * y;
        }
    const float sg = std::max(1.0f, sigmaPx / (float)D.gs);
    blurPlane(m0, sg); blurPlane(mx, sg); blurPlane(my, sg);
    blurPlane(mxx, sg); blurPlane(mxy, sg); blurPlane(myy, sg);
    const size_t nn = (size_t)D.gw * D.gh;
    D.lcx.assign(nn, 0); D.lcy.assign(nn, 0); D.lxx.assign(nn, 1); D.lxy.assign(nn, 0); D.lyy.assign(nn, 1);
    const float g = (float)D.gs;
    for (int j = 0; j < D.gh; ++j)
        for (int i = 0; i < D.gw; ++i) {
            const size_t k = (size_t)j * D.gw + i;
            if (!D.used[k]) continue;
            float s0 = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
            for (int dj = -1; dj <= 0; ++dj)
                for (int di = -1; di <= 0; ++di) {
                    const int ci = i + di, cj = j + dj;
                    if (ci < 0 || cj < 0 || ci >= cw || cj >= ch) continue;
                    s0 += m0.at(ci, cj); sx += mx.at(ci, cj); sy += my.at(ci, cj);
                    sxx += mxx.at(ci, cj); sxy += mxy.at(ci, cj); syy += myy.at(ci, cj);
                }
            if (s0 < 1e-6f) { D.lcx[k] = D.rx[k]; D.lcy[k] = D.ry[k]; D.lxx[k] = D.lyy[k] = g * g; continue; }
            const float cx = sx / s0, cy = sy / s0;
            D.lcx[k] = D.offX + cx * g - 0.5f;
            D.lcy[k] = D.offY + cy * g - 0.5f;
            D.lxx[k] = std::max(0.0f, sxx / s0 - cx * cx) * g * g;
            D.lxy[k] = (sxy / s0 - cx * cy) * g * g;
            D.lyy[k] = std::max(0.0f, syy / s0 - cy * cy) * g * g;
        }
    D.haveLocal = true;
}

// --------------------------------------------------------------- silhouette
// Candidate order (matched index to index between the two poses):
// 0 centroid, 1 top, 2 bottom, 3 left, 4 right, 5 upper-left, 6 upper-right,
// 7 lower-left, 8 lower-right, 9 +major axis, 10 -major, 11 +minor, 12 -minor
struct PoseSil {
    bool  ok = false;
    float area = 0, size = 1, cx = 0, cy = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;       // bbox, layer space
    float ux = 0, uy = -1;                      // major axis (pointing up)
    bool  axisOk = false;
    float px[PP_AUTO] = { 0 }, py[PP_AUTO] = { 0 };
    bool  has[PP_AUTO] = { false, false, false, false, false, false, false, false, false, false, false, false, false };
};

inline void poseSilhouette(const PoseDrawing& D, PoseSil& S) {
    S = PoseSil();
    const int cw = D.cw(), ch = D.ch();
    if (cw <= 0 || ch <= 0) return;
    float thr = 0.35f;
    for (int pass = 0; pass < 2; ++pass) {
        double n = 0, sx = 0, sy = 0;
        for (size_t c = 0; c < D.cov.size(); ++c)
            if (D.cov[c] > thr) { n += 1; sx += (double)(c % cw); sy += (double)(c / cw); }
        if (n >= 4) break;
        thr = 0.02f;
    }
    const float g = (float)D.gs;
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
    float bx0 = FLT_MAX, by0 = FLT_MAX, bx1 = -FLT_MAX, by1 = -FLT_MAX;
    for (int j = 0; j < ch; ++j)
        for (int i = 0; i < cw; ++i) {
            if (D.cov[(size_t)j * cw + i] <= thr) continue;
            const double x = D.offX + (i + 0.5) * g - 0.5, y = D.offY + (j + 0.5) * g - 0.5;
            n += 1; sx += x; sy += y; sxx += x * x; sxy += x * y; syy += y * y;
            bx0 = std::min(bx0, (float)x); bx1 = std::max(bx1, (float)x);
            by0 = std::min(by0, (float)y); by1 = std::max(by1, (float)y);
        }
    if (n < 4) return;
    S.ok = true;
    S.area = (float)n * g * g;
    S.size = std::sqrt(S.area);
    S.cx = (float)(sx / n); S.cy = (float)(sy / n);
    S.x0 = bx0 - 0.5f * g; S.x1 = bx1 + 0.5f * g; S.y0 = by0 - 0.5f * g; S.y1 = by1 + 0.5f * g;
    const double cxx = sxx / n - (double)S.cx * S.cx, cxy = sxy / n - (double)S.cx * S.cy;
    const double cyy = syy / n - (double)S.cy * S.cy;
    const double tr = cxx + cyy, det = cxx * cyy - cxy * cxy;
    const double disc = std::sqrt(std::max(0.0, tr * tr * 0.25 - det));
    const double l1 = tr * 0.5 + disc, l2 = std::max(1e-9, tr * 0.5 - disc);
    double ax = cxy, ay = l1 - cxx;
    if (std::fabs(ax) + std::fabs(ay) < 1e-9) { ax = (cxx >= cyy) ? 1.0 : 0.0; ay = (cxx >= cyy) ? 0.0 : 1.0; }
    const double al = std::sqrt(ax * ax + ay * ay);
    ax /= al; ay /= al;
    if (ay > 0 || (std::fabs(ay) < 1e-6 && ax < 0)) { ax = -ax; ay = -ay; }
    S.ux = (float)ax; S.uy = (float)ay;
    S.axisOk = (l1 / l2) > 1.44;     // spread ratio 1.2: a round blob has no axis worth trusting

    const float mnx = -S.uy, mny = S.ux;          // minor axis, pointing right when major points up
    const float r = 0.70710678f;
    const float dx[PP_AUTO] = { 0, 0, 0, -1, 1, -r, r, -r, r, S.ux, -S.ux, mnx, -mnx };
    const float dy[PP_AUTO] = { 0, -1, 1, 0, 0, -r, -r, r, r, S.uy, -S.uy, mny, -mny };
    S.px[0] = S.cx; S.py[0] = S.cy; S.has[0] = true;
    for (int k = 1; k < PP_AUTO; ++k) {
        if (k >= 9 && !S.axisOk) continue;
        float tmax = -FLT_MAX;
        for (int j = 0; j < ch; ++j)
            for (int i = 0; i < cw; ++i) {
                if (D.cov[(size_t)j * cw + i] <= thr) continue;
                const float x = D.offX + (i + 0.5f) * g - 0.5f, y = D.offY + (j + 0.5f) * g - 0.5f;
                tmax = std::max(tmax, (x - S.cx) * dx[k] + (y - S.cy) * dy[k]);
            }
        double wx = 0, wy = 0, wn = 0;
        for (int j = 0; j < ch; ++j)
            for (int i = 0; i < cw; ++i) {
                if (D.cov[(size_t)j * cw + i] <= thr) continue;
                const float x = D.offX + (i + 0.5f) * g - 0.5f, y = D.offY + (j + 0.5f) * g - 0.5f;
                if ((x - S.cx) * dx[k] + (y - S.cy) * dy[k] >= tmax - 1.25f * g) { wx += x; wy += y; wn += 1; }
            }
        if (wn > 0) { S.px[k] = (float)(wx / wn); S.py[k] = (float)(wy / wn); S.has[k] = true; }
    }
}

// ------------------------------------------------------------------- pairs
struct PosePairs {
    int   n = 0, nManual = 0, nReplaced = 0;
    float ax[PP_MAX_PAIRS], ay[PP_MAX_PAIRS], bx[PP_MAX_PAIRS], by[PP_MAX_PAIRS];
    bool  manual[PP_MAX_PAIRS];
    float delay[PP_MAX_PAIRS];             // frames
    float nx[PP_MAX_PAIRS], ny[PP_MAX_PAIRS];   // arc bulge vector (px at mid-move)
    float resx[PP_MAX_PAIRS], resy[PP_MAX_PAIRS];
    float pcx = 0, pcy = 0, qcx = 0, qcy = 0, theta = 0, logS = 0;
};

// Best-fit rotation + scale + shift taking the A points onto the B points.
struct PoseSim { float pcx = 0, pcy = 0, qcx = 0, qcy = 0, c = 1, s = 0; };   // q = qc + [c -s; s c](p - pc)

inline PoseSim poseFitSim(const float* ax, const float* ay, const float* bx, const float* by,
                          const bool* use, int n) {
    PoseSim G;
    double m = 0, px = 0, py = 0, qx = 0, qy = 0;
    for (int i = 0; i < n; ++i) {
        if (use && !use[i]) continue;
        m += 1; px += ax[i]; py += ay[i]; qx += bx[i]; qy += by[i];
    }
    if (m < 1) return G;
    G.pcx = (float)(px / m); G.pcy = (float)(py / m); G.qcx = (float)(qx / m); G.qcy = (float)(qy / m);
    double a = 0, b = 0, mu = 0;
    for (int i = 0; i < n; ++i) {
        if (use && !use[i]) continue;
        const double x = ax[i] - G.pcx, y = ay[i] - G.pcy, X = bx[i] - G.qcx, Y = by[i] - G.qcy;
        a += x * X + y * Y; b += x * Y - y * X; mu += x * x + y * y;
    }
    if (m >= 2 && mu > 1e-3) { G.c = (float)(a / mu); G.s = (float)(b / mu); }
    return G;
}
inline void poseSimApply(const PoseSim& G, float x, float y, float& X, float& Y) {
    const float dx = x - G.pcx, dy = y - G.pcy;
    X = G.qcx + G.c * dx - G.s * dy;
    Y = G.qcy + G.s * dx + G.c * dy;
}

// An exact map for a synthesised pose B (No Pose B = Lean / Turn).
struct PoseAffine { bool on = false; float m00 = 1, m01 = 0, m10 = 0, m11 = 1, bx = 0, by = 0; };
inline void poseAffineApply(const PoseAffine& T, float x, float y, float& X, float& Y) {
    const float dx = x - T.bx, dy = y - T.by;
    X = T.bx + T.m00 * dx + T.m01 * dy;
    Y = T.by + T.m10 * dx + T.m11 * dy;
}

inline void poseBuildPairs(const PoseParams& E, float ds, const PoseSil& SA, const PoseSil& SB,
                           bool synthB, const PoseAffine& T, PosePairs& S) {
    S = PosePairs();
    // manual pairs (meaningless against a synthesised pose B, so skipped there)
    if (!synthB)
        for (int m = 0; m < PP_MANUAL; ++m) {
            if (!E.manOn[m]) continue;
            const int k = S.n++;
            S.ax[k] = E.manAx[m] * ds; S.ay[k] = E.manAy[m] * ds;
            S.bx[k] = E.manBx[m] * ds; S.by[k] = E.manBy[m] * ds;
            S.manual[k] = true;
        }
    S.nManual = S.n;

    if (E.autoMatch && S.nManual < 3 && SA.ok && (SB.ok || T.on)) {
        float cax[PP_AUTO], cay[PP_AUTO], cbx[PP_AUTO], cby[PP_AUTO];
        bool use[PP_AUTO];
        int nc = 0;
        const bool axes = T.on ? SA.axisOk : (SA.axisOk && SB.axisOk);
        for (int k = 0; k < PP_AUTO; ++k) {
            if (k >= 9 && !axes) continue;
            if (!SA.has[k]) continue;
            if (T.on) {
                cax[nc] = SA.px[k]; cay[nc] = SA.py[k];
                poseAffineApply(T, SA.px[k], SA.py[k], cbx[nc], cby[nc]);
            } else {
                if (!SB.has[k]) continue;
                cax[nc] = SA.px[k]; cay[nc] = SA.py[k]; cbx[nc] = SB.px[k]; cby[nc] = SB.py[k];
            }
            use[nc] = true;
            ++nc;
        }
        if (!T.on && nc >= 3) {
            // two rounds: fit, throw out what disagrees, fit again
            const float tol = std::max(0.02f, E.autoTol) * SB.size;
            for (int round = 0; round < 2; ++round) {
                const PoseSim G = poseFitSim(cax, cay, cbx, cby, round ? use : nullptr, nc);
                int kept = 0;
                for (int i = 0; i < nc; ++i) {
                    float X, Y;
                    poseSimApply(G, cax[i], cay[i], X, Y);
                    const float d = std::sqrt((X - cbx[i]) * (X - cbx[i]) + (Y - cby[i]) * (Y - cby[i]));
                    use[i] = d <= tol;
                    if (use[i]) ++kept;
                }
                if (kept < 2) { for (int i = 0; i < nc; ++i) use[i] = true; break; }
            }
            const PoseSim G = poseFitSim(cax, cay, cbx, cby, use, nc);
            for (int i = 0; i < nc; ++i)
                if (!use[i]) { poseSimApply(G, cax[i], cay[i], cbx[i], cby[i]); ++S.nReplaced; }
            // Two neighbouring points must not be asked to move apart by more
            // than the distance between them: that is what tears or folds a
            // drawing. Where they are, the one that disagrees more with the
            // overall fit gives way.
            for (int guard = 0; guard < nc; ++guard) {
                float worst = 0.8f; int wi = -1, wj = -1;
                for (int i = 0; i < nc; ++i)
                    for (int j = i + 1; j < nc; ++j) {
                        const float dpx = cax[j] - cax[i], dpy = cay[j] - cay[i];
                        const float dp = std::sqrt(dpx * dpx + dpy * dpy);
                        if (dp < 1.0f) continue;
                        const float ex = (cbx[j] - cbx[i]) - (G.c * dpx - G.s * dpy);
                        const float ey = (cby[j] - cby[i]) - (G.s * dpx + G.c * dpy);
                        const float ratio = std::sqrt(ex * ex + ey * ey) / dp;
                        if (ratio > worst) { worst = ratio; wi = i; wj = j; }
                    }
                if (wi < 0) break;
                float Xi, Yi, Xj, Yj;
                poseSimApply(G, cax[wi], cay[wi], Xi, Yi);
                poseSimApply(G, cax[wj], cay[wj], Xj, Yj);
                const float ri = (Xi - cbx[wi]) * (Xi - cbx[wi]) + (Yi - cby[wi]) * (Yi - cby[wi]);
                const float rj = (Xj - cbx[wj]) * (Xj - cbx[wj]) + (Yj - cby[wj]) * (Yj - cby[wj]);
                if (ri >= rj) { cbx[wi] = Xi; cby[wi] = Yi; } else { cbx[wj] = Xj; cby[wj] = Yj; }
                ++S.nReplaced;
            }
        }
        const float minSep = 0.06f * SA.size;
        for (int i = 0; i < nc && S.n < PP_MAX_PAIRS; ++i) {
            bool dup = false;
            for (int k = 0; k < S.n && !dup; ++k) {
                const float d = std::sqrt((S.ax[k] - cax[i]) * (S.ax[k] - cax[i]) + (S.ay[k] - cay[i]) * (S.ay[k] - cay[i]));
                if (d < minSep) dup = true;
            }
            if (dup) continue;
            const int k = S.n++;
            S.ax[k] = cax[i]; S.ay[k] = cay[i]; S.bx[k] = cbx[i]; S.by[k] = cby[i];
            S.manual[k] = false;
        }
    }
    if (S.n == 0) return;

    // the body's overall rotation / scale / shift, and what is left over per pair
    const PoseSim G = poseFitSim(S.ax, S.ay, S.bx, S.by, nullptr, S.n);
    S.pcx = G.pcx; S.pcy = G.pcy; S.qcx = G.qcx; S.qcy = G.qcy;
    float th = std::atan2(G.s, G.c), sc = std::sqrt(G.c * G.c + G.s * G.s);
    if (S.n < 2 || sc < 0.2f || sc > 5.0f || std::fabs(th) > 2.6f) { th = 0.0f; sc = 1.0f; }
    S.theta = th; S.logS = std::log(sc);
    const float c = std::cos(th) * sc, s = std::sin(th) * sc;
    float maxR = 1e-3f, ymin = FLT_MAX, ymax = -FLT_MAX;
    const float bodyX = 0.5f * (S.pcx + S.qcx), bodyY = 0.5f * (S.pcy + S.qcy);
    for (int i = 0; i < S.n; ++i) {
        const float dx = S.ax[i] - S.pcx, dy = S.ay[i] - S.pcy;
        S.resx[i] = S.bx[i] - (S.qcx + c * dx - s * dy);
        S.resy[i] = S.by[i] - (S.qcy + s * dx + c * dy);
        maxR = std::max(maxR, std::sqrt(dx * dx + dy * dy));
        ymin = std::min(ymin, S.ay[i]); ymax = std::max(ymax, S.ay[i]);
    }
    const float size = std::max(8.0f, SA.ok ? SA.size : maxR * 2.0f);
    for (int i = 0; i < S.n; ++i) {
        const float dx = S.ax[i] - S.pcx, dy = S.ay[i] - S.pcy;
        float rank = 0.0f;
        switch (E.lead) {
            case PP_LEAD_TIP:    rank = 1.0f - std::sqrt(dx * dx + dy * dy) / maxR; break;
            case PP_LEAD_TOP:    rank = (ymax > ymin) ? (S.ay[i] - ymin) / (ymax - ymin) : 0.0f; break;
            case PP_LEAD_BOTTOM: rank = (ymax > ymin) ? 1.0f - (S.ay[i] - ymin) / (ymax - ymin) : 0.0f; break;
            case PP_LEAD_ROOT:
            default:             rank = std::sqrt(dx * dx + dy * dy) / maxR; break;
        }
        S.delay[i] = saturate(rank) * E.overlap;

        // the arc: a bulge square to the chord, on the side the rule picks
        const float chx = S.bx[i] - S.ax[i], chy = S.by[i] - S.ay[i];
        const float chord = std::sqrt(chx * chx + chy * chy);
        S.nx[i] = S.ny[i] = 0.0f;
        if (chord > 0.5f && E.arc > 0.0f) {
            float px = -chy / chord, py = chx / chord;
            const float mx = 0.5f * (S.ax[i] + S.bx[i]) - bodyX, my = 0.5f * (S.ay[i] + S.by[i]) - bodyY;
            float amp = 0.5f * E.arc * chord;
            if (E.arcDir == PP_ARC_UP)        { if (py > 0) { px = -px; py = -py; } }
            else if (E.arcDir == PP_ARC_DOWN) { if (py < 0) { px = -px; py = -py; } }
            else {
                const float side = px * mx + py * my;
                if (side < 0) { px = -px; py = -py; }
                // the core of the body has no "away": fade the arc in toward the extremities
                amp *= saturate(std::fabs(side) / (0.12f * size));
            }
            S.nx[i] = px * amp; S.ny[i] = py * amp;
        }
    }
}

// Where pair i is at move amount u (0 = on pose A, 1 = on pose B; outside that
// range the same path runs on: anticipation and overshoot).
inline void posePath(const PosePairs& S, int i, float u, float& x, float& y) {
    if (u == 0.0f) { x = S.ax[i]; y = S.ay[i]; return; }
    if (u == 1.0f) { x = S.bx[i]; y = S.by[i]; return; }
    const float ang = u * S.theta, sc = std::exp(u * S.logS);
    const float c = std::cos(ang) * sc, s = std::sin(ang) * sc;
    const float dx = S.ax[i] - S.pcx, dy = S.ay[i] - S.pcy;
    const float bulge = 4.0f * u * (1.0f - u);
    x = lerpf(S.pcx, S.qcx, u) + c * dx - s * dy + u * S.resx[i] + S.nx[i] * bulge;
    y = lerpf(S.pcy, S.qcy, u) + s * dx + c * dy + u * S.resy[i] + S.ny[i] * bulge;
}

// ---------------------------------------------------- moving least squares
/*
 * Schaefer, McPhail, Warren 2006, closed form. For a point v and handles
 * p_i -> q_i with weights w_i = 1 / |p_i - v|^(2 alpha):
 *     p* = sum w p / sum w,  q* likewise,  ph = p - p*,  qh = q - q*
 *     a = sum w (ph . qh),   b = sum w (ph x qh),   mu = sum w |ph|^2
 * similarity:  f(v) = q* + [a -b; b a] (v - p*) / mu
 * rigid:       f(v) = q* + [a -b; b a] (v - p*) / sqrt(a^2 + b^2)
 * Stiffness blends the scale between the two. K target sets share the weights.
 * outX/outY: K * nodes. rot (optional): cos, sin of the k = 0 rotation.
 */
inline void poseSolveNodes(const PoseDrawing& D, const float* hx, const float* hy, int n,
                           const float* tx, const float* ty, int K,
                           float stiffness, float alpha,
                           std::vector<float>& outX, std::vector<float>& outY,
                           std::vector<float>* rot) {
    const size_t nn = (size_t)D.gw * D.gh;
    outX.resize(nn * (size_t)K); outY.resize(nn * (size_t)K);
    if (rot) rot->assign(nn * 2, 0.0f);
    const bool plainAlpha = std::fabs(alpha - 1.0f) < 1e-3f;
#pragma omp parallel for schedule(static)
    for (int j = 0; j < D.gh; ++j) {
        float w[PP_MAX_PAIRS];
        for (int i = 0; i < D.gw; ++i) {
            const size_t k = (size_t)j * D.gw + i;
            const float vx = D.rx[k], vy = D.ry[k];
            if (!D.used[k] || n <= 0) {
                for (int q = 0; q < K; ++q) { outX[(size_t)q * nn + k] = vx; outY[(size_t)q * nn + k] = vy; }
                if (rot) { (*rot)[k * 2] = 1.0f; (*rot)[k * 2 + 1] = 0.0f; }
                continue;
            }
            int hit = -1;
            float ws = 0, psx = 0, psy = 0;
            for (int h = 0; h < n; ++h) {
                const float dx = hx[h] - vx, dy = hy[h] - vy;
                const float d2 = dx * dx + dy * dy;
                if (d2 < 1e-6f) { hit = h; break; }
                w[h] = plainAlpha ? 1.0f / d2 : std::pow(d2, -alpha);
                ws += w[h]; psx += w[h] * hx[h]; psy += w[h] * hy[h];
            }
            if (hit >= 0) {
                for (int q = 0; q < K; ++q) {
                    outX[(size_t)q * nn + k] = tx[q * PP_MAX_PAIRS + hit];
                    outY[(size_t)q * nn + k] = ty[q * PP_MAX_PAIRS + hit];
                }
                if (rot) { (*rot)[k * 2] = 1.0f; (*rot)[k * 2 + 1] = 0.0f; }
                continue;
            }
            const float iw = 1.0f / ws;
            psx *= iw; psy *= iw;
            float mu = 0;
            for (int h = 0; h < n; ++h) {
                const float dx = hx[h] - psx, dy = hy[h] - psy;
                mu += w[h] * (dx * dx + dy * dy);
            }
            for (int q = 0; q < K; ++q) {
                const float* TX = tx + q * PP_MAX_PAIRS;
                const float* TY = ty + q * PP_MAX_PAIRS;
                float qsx = 0, qsy = 0;
                for (int h = 0; h < n; ++h) { qsx += w[h] * TX[h]; qsy += w[h] * TY[h]; }
                qsx *= iw; qsy *= iw;
                float a = 0, b = 0;
                for (int h = 0; h < n; ++h) {
                    const float px = hx[h] - psx, py = hy[h] - psy, qx = TX[h] - qsx, qy = TY[h] - qsy;
                    a += w[h] * (px * qx + py * qy);
                    b += w[h] * (px * qy - py * qx);
                }
                const float len = std::sqrt(a * a + b * b);
                float c = 1.0f, s = 0.0f, scale = 1.0f;
                if (len > 1e-12f && mu > 1e-12f) {
                    c = a / len; s = b / len;
                    scale = lerpf(len / mu, 1.0f, saturate(stiffness));
                }
                const float dx = vx - psx, dy = vy - psy;
                outX[(size_t)q * nn + k] = qsx + scale * (c * dx - s * dy);
                outY[(size_t)q * nn + k] = qsy + scale * (s * dx + c * dy);
                if (q == 0 && rot) { (*rot)[k * 2] = c; (*rot)[k * 2 + 1] = s; }
            }
        }
    }
}

// Fold repair. Two points that pass close to each other squeeze the mesh
// between them, and a squeezed cell can turn inside out. Wherever a cell has
// lost most of its area, the displacement of its corners (and their
// neighbours) is relaxed toward the average around them until it opens again.
// Costs nothing when nothing is squeezed.
inline void poseUnfold(const PoseDrawing& D, float* x, float* y, float minRatio = 0.14f, int maxIter = 24) {
    const int cw = D.cw(), ch = D.ch(), gw = D.gw, gh = D.gh;
    const size_t nn = (size_t)gw * gh;
    const float restA = (float)(D.gs * D.gs);
    std::vector<uint8_t> mark;
    std::vector<float> dx, dy;
    for (int it = 0; it < maxIter; ++it) {
        bool any = false;
        if (mark.empty()) mark.assign(nn, 0); else std::fill(mark.begin(), mark.end(), (uint8_t)0);
        for (int j = 0; j < ch; ++j)
            for (int i = 0; i < cw; ++i) {
                if (!D.active[(size_t)j * cw + i]) continue;
                const size_t k00 = (size_t)j * gw + i, k10 = k00 + 1, k01 = k00 + gw, k11 = k01 + 1;
                const float a1 = (x[k10] - x[k00]) * (y[k11] - y[k00]) - (y[k10] - y[k00]) * (x[k11] - x[k00]);
                const float a2 = (x[k11] - x[k00]) * (y[k01] - y[k00]) - (y[k11] - y[k00]) * (x[k01] - x[k00]);
                if (std::min(a1, a2) >= minRatio * restA) continue;
                any = true;
                for (int q = -1; q <= 2; ++q)
                    for (int r = -1; r <= 2; ++r) {
                        const int ni = i + r, nj = j + q;
                        if (ni >= 0 && nj >= 0 && ni < gw && nj < gh) mark[(size_t)nj * gw + ni] = 1;
                    }
            }
        if (!any) break;
        if (dx.empty()) { dx.resize(nn); dy.resize(nn); }
        for (size_t k = 0; k < nn; ++k) { dx[k] = x[k] - D.rx[k]; dy[k] = y[k] - D.ry[k]; }
        for (int j = 0; j < gh; ++j)
            for (int i = 0; i < gw; ++i) {
                const size_t k = (size_t)j * gw + i;
                if (!mark[k]) continue;
                float sx = 0, sy = 0; int n = 0;
                if (i > 0) { sx += dx[k - 1]; sy += dy[k - 1]; ++n; }
                if (i + 1 < gw) { sx += dx[k + 1]; sy += dy[k + 1]; ++n; }
                if (j > 0) { sx += dx[k - gw]; sy += dy[k - gw]; ++n; }
                if (j + 1 < gh) { sx += dx[k + gw]; sy += dy[k + gw]; ++n; }
                if (!n) continue;
                x[k] = D.rx[k] + sx / (float)n;
                y[k] = D.ry[k] + sy / (float)n;
            }
    }
}

// ------------------------------------------------------------- rasteriser
namespace detail {

// Premultiplied bilinear sample; outside the image is transparent.
inline void samplePremul(const Img& img, float x, float y, float out[4]) {
    const float fx0 = std::floor(x), fy0 = std::floor(y);
    const int x0 = (int)fx0, y0 = (int)fy0;
    const float fx = x - fx0, fy = y - fy0;
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    if (x0 < -1 || y0 < -1 || x0 >= img.w || y0 >= img.h) return;
    if (x0 >= 0 && y0 >= 0 && x0 + 1 < img.w && y0 + 1 < img.h) {
        const PF_Pixel* r0 = img.row(y0) + x0;
        const PF_Pixel* r1 = img.row(y0 + 1) + x0;
        if (!(r0[0].alpha | r0[1].alpha | r1[0].alpha | r1[1].alpha)) return;
        const float w00 = (1 - fx) * (1 - fy) * r0[0].alpha, w10 = fx * (1 - fy) * r0[1].alpha;
        const float w01 = (1 - fx) * fy * r1[0].alpha, w11 = fx * fy * r1[1].alpha;
        const float a = w00 + w10 + w01 + w11;
        if (a <= 1e-4f) return;
        const float inv = 1.0f / a;
        out[0] = a;
        out[1] = (w00 * r0[0].red + w10 * r0[1].red + w01 * r1[0].red + w11 * r1[1].red) * inv;
        out[2] = (w00 * r0[0].green + w10 * r0[1].green + w01 * r1[0].green + w11 * r1[1].green) * inv;
        out[3] = (w00 * r0[0].blue + w10 * r0[1].blue + w01 * r1[0].blue + w11 * r1[1].blue) * inv;
        return;
    }
    const float wts[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
    const int xs[4] = { x0, x0 + 1, x0, x0 + 1 };
    const int ys[4] = { y0, y0, y0 + 1, y0 + 1 };
    for (int k = 0; k < 4; ++k) {
        if (wts[k] <= 0.0f) continue;
        if (xs[k] < 0 || ys[k] < 0 || xs[k] >= img.w || ys[k] >= img.h) continue;
        const PF_Pixel* p = img.px(xs[k], ys[k]);
        const float wa = wts[k] * p->alpha;
        out[0] += wa;
        out[1] += wa * p->red; out[2] += wa * p->green; out[3] += wa * p->blue;
    }
    if (out[0] > 1e-4f) {
        const float inv = 1.0f / out[0];
        out[1] *= inv; out[2] *= inv; out[3] *= inv;
    }
}

struct RasterStyle { float alphaMul = 1.0f; float tint = 0.0f; float tr = 0, tg = 0, tb = 0; };

// straight-alpha "over"
inline void blendPx(PF_Pixel& d, float r, float g, float b, float a) {
    if (a <= 0.0005f) return;
    if (a > 1.0f) a = 1.0f;
    if (d.alpha == 0 || a >= 0.998f) {
        d.alpha = to8x(a * 255.0f); d.red = to8x(r); d.green = to8x(g); d.blue = to8x(b);
        return;
    }
    const float da = d.alpha * (1.0f / 255.0f);
    const float oa = a + da * (1.0f - a);
    const float wS = a / oa, wD = 1.0f - wS;
    d.red = to8x(r * wS + d.red * wD);
    d.green = to8x(g * wS + d.green * wD);
    d.blue = to8x(b * wS + d.blue * wD);
    d.alpha = to8x(oa * 255.0f);
}

// One edge in a canonical vertex order, so the two triangles sharing it compute
// EXACTLY negated values and a pixel centre on the edge is drawn once.
struct Edge { float x0, y0, dx, dy, sg; bool owner; };
inline Edge makeEdge(float ax, float ay, float bx, float by, float sgn) {
    Edge e;
    if (ax < bx || (ax == bx && ay < by)) { e.x0 = ax; e.y0 = ay; e.dx = bx - ax; e.dy = by - ay; e.sg = sgn; e.owner = true; }
    else { e.x0 = bx; e.y0 = by; e.dx = ax - bx; e.dy = ay - by; e.sg = -sgn; e.owner = false; }
    if (sgn < 0) e.owner = !e.owner;
    return e;
}
inline float edgeAt(const Edge& e, float px, float py) {
    return e.sg * (e.dx * (py - e.y0) - e.dy * (px - e.x0));
}

inline void rasterTri(const Img& src, Img& dst,
                      const float* X, const float* Y, const float* U, const float* V,
                      const RasterStyle& st) {
    const float area = (X[1] - X[0]) * (Y[2] - Y[0]) - (Y[1] - Y[0]) * (X[2] - X[0]);
    if (std::fabs(area) < 1e-5f) return;
    const float sgn = area > 0 ? 1.0f : -1.0f;
    const float invA = 1.0f / std::fabs(area);
    int x0 = (int)std::ceil(std::min(X[0], std::min(X[1], X[2])));
    int x1 = (int)std::floor(std::max(X[0], std::max(X[1], X[2])));
    int y0 = (int)std::ceil(std::min(Y[0], std::min(Y[1], Y[2])));
    int y1 = (int)std::floor(std::max(Y[0], std::max(Y[1], Y[2])));
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > dst.w - 1) x1 = dst.w - 1;
    if (y1 > dst.h - 1) y1 = dst.h - 1;
    const Edge E0 = makeEdge(X[1], Y[1], X[2], Y[2], sgn);
    const Edge E1 = makeEdge(X[2], Y[2], X[0], Y[0], sgn);
    const Edge E2 = makeEdge(X[0], Y[0], X[1], Y[1], sgn);
    for (int y = y0; y <= y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        const float py = (float)y;
        for (int x = x0; x <= x1; ++x) {
            const float px = (float)x;
            const float e0 = edgeAt(E0, px, py);
            if (e0 < 0 || (e0 == 0 && !E0.owner)) continue;
            const float e1 = edgeAt(E1, px, py);
            if (e1 < 0 || (e1 == 0 && !E1.owner)) continue;
            const float e2 = edgeAt(E2, px, py);
            if (e2 < 0 || (e2 == 0 && !E2.owner)) continue;
            const float l0 = e0 * invA, l1 = e1 * invA, l2 = e2 * invA;
            float c[4];
            samplePremul(src, l0 * U[0] + l1 * U[1] + l2 * U[2], l0 * V[0] + l1 * V[1] + l2 * V[2], c);
            const float a = c[0] * st.alphaMul * (1.0f / 255.0f);
            if (a <= 0.0005f) continue;
            if (st.tint > 0.0f) {
                c[1] = lerpf(c[1], st.tr, st.tint); c[2] = lerpf(c[2], st.tg, st.tint);
                c[3] = lerpf(c[3], st.tb, st.tint);
            }
            blendPx(dp[x], c[1], c[2], c[3], a);
        }
    }
}

// A capsule with a width that changes along it (speed lines, guide strokes).
inline void drawSeg(Img& dst, float ax, float ay, float bx, float by, float ra, float rb,
                    float r, float g, float b, float op) {
    const float dx = bx - ax, dy = by - ay;
    const float len2 = dx * dx + dy * dy;
    const float rm = std::max(ra, rb);
    const int x0 = std::max(0, (int)std::floor(std::min(ax, bx) - rm - 1));
    const int x1 = std::min(dst.w - 1, (int)std::ceil(std::max(ax, bx) + rm + 1));
    const int y0 = std::max(0, (int)std::floor(std::min(ay, by) - rm - 1));
    const int y1 = std::min(dst.h - 1, (int)std::ceil(std::max(ay, by) + rm + 1));
    for (int y = y0; y <= y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = x0; x <= x1; ++x) {
            const float px = (float)x - ax, py = (float)y - ay;
            const float t = len2 > 1e-6f ? clampf((px * dx + py * dy) / len2, 0.0f, 1.0f) : 0.0f;
            const float qx = px - dx * t, qy = py - dy * t;
            const float d = std::sqrt(qx * qx + qy * qy);
            const float cov = clampf(lerpf(ra, rb, t) - d + 0.5f, 0.0f, 1.0f);
            if (cov > 0.0f) blendPx(dp[x], r, g, b, cov * op);
        }
    }
}
inline void drawDisc(Img& dst, float cx, float cy, float rad, float ring,
                     float r, float g, float b, float op) {
    const int x0 = std::max(0, (int)std::floor(cx - rad - 2)), x1 = std::min(dst.w - 1, (int)std::ceil(cx + rad + 2));
    const int y0 = std::max(0, (int)std::floor(cy - rad - 2)), y1 = std::min(dst.h - 1, (int)std::ceil(cy + rad + 2));
    for (int y = y0; y <= y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = x0; x <= x1; ++x) {
            const float d = std::sqrt(((float)x - cx) * ((float)x - cx) + ((float)y - cy) * ((float)y - cy));
            float cov = clampf(rad - d + 0.5f, 0.0f, 1.0f);
            if (ring > 0.0f) cov *= clampf(d - (rad - ring) + 0.5f, 0.0f, 1.0f);
            if (cov > 0.0f) blendPx(dp[x], r, g, b, cov * op);
        }
    }
}

} // namespace detail

// Draw a drawing's mesh with its nodes at (px, py) (layer space) into dst,
// whose pixel (ox, oy) is the layer's (0, 0). cellMask (optional) limits the
// cells drawn. A cell none of whose corners moved is copied straight across.
inline int poseRasterMesh(const PoseDrawing& D, const float* px, const float* py,
                          Img& dst, int ox, int oy, const detail::RasterStyle& st,
                          const uint8_t* cellMask, bool allowCopy) {
    const int cw = D.cw(), ch = D.ch();
    const bool plain = allowCopy && st.alphaMul == 1.0f && st.tint == 0.0f;
    const int iox = (int)std::lround(D.offX) + ox, ioy = (int)std::lround(D.offY) + oy;
    const bool intOff = (D.offX == std::floor(D.offX)) && (D.offY == std::floor(D.offY));
    int drawn = 0;
    for (int j = 0; j < ch; ++j)
        for (int i = 0; i < cw; ++i) {
            const size_t c = (size_t)j * cw + i;
            if (!D.active[c]) continue;
            if (cellMask && !cellMask[c]) continue;
            const size_t k00 = (size_t)j * D.gw + i, k10 = k00 + 1;
            const size_t k01 = k00 + (size_t)D.gw, k11 = k01 + 1;
            if (plain && intOff &&
                px[k00] == D.rx[k00] && py[k00] == D.ry[k00] && px[k10] == D.rx[k10] && py[k10] == D.ry[k10] &&
                px[k01] == D.rx[k01] && py[k01] == D.ry[k01] && px[k11] == D.rx[k11] && py[k11] == D.ry[k11]) {
                const int sy1 = std::min(D.img.h, (j + 1) * D.gs), sx1 = std::min(D.img.w, (i + 1) * D.gs);
                for (int sy = j * D.gs; sy < sy1; ++sy) {
                    const int dy = sy + ioy;
                    if (dy < 0 || dy >= dst.h) continue;
                    const PF_Pixel* sp = D.img.row(sy);
                    PF_Pixel* dp = dst.row(dy);
                    for (int sx = i * D.gs; sx < sx1; ++sx) {
                        const int dx = sx + iox;
                        if (dx < 0 || dx >= dst.w) continue;
                        const PF_Pixel& s = sp[sx];
                        if (!s.alpha) continue;
                        if (s.alpha == 255 || dp[dx].alpha == 0) dp[dx] = s;
                        else detail::blendPx(dp[dx], s.red, s.green, s.blue, s.alpha * (1.0f / 255.0f));
                    }
                }
                ++drawn;
                continue;
            }
            const size_t t[2][3] = { { k00, k10, k11 }, { k00, k11, k01 } };
            for (int q = 0; q < 2; ++q) {
                float X[3], Y[3], U[3], V[3];
                for (int v = 0; v < 3; ++v) {
                    X[v] = px[t[q][v]] + (float)ox; Y[v] = py[t[q][v]] + (float)oy;
                    U[v] = D.rx[t[q][v]] - D.offX; V[v] = D.ry[t[q][v]] - D.offY;
                }
                detail::rasterTri(D.img, dst, X, Y, U, V, st);
            }
            ++drawn;
        }
    return drawn;
}

// ------------------------------------------------------- synthesised pose B
// With no Pose B connected the effect makes one from pose A, so it can still
// show the whole move: a mirror image, a lean about the feet, or a part turn.
struct PoseSynth {
    std::vector<PF_Pixel> px;
    Img   img;
    float offX = 0, offY = 0;
    PoseAffine map;                 // exact for Lean / Turn; off for Mirror
};

inline void poseSynthB(const Img& A, const PoseSil& SA, int mode, float amount, PoseSynth& B) {
    B.map = PoseAffine();
    amount = clampf(amount, 0.0f, 2.0f);
    if (mode == PP_NOB_MIRROR || !SA.ok) {
        // flip about the figure's own centre line, on a whole-pixel offset
        const float twoC = SA.ok ? std::floor(2.0f * SA.cx + 0.5f) : (float)(A.w - 1);
        B.px.resize((size_t)A.w * A.h);
        for (int y = 0; y < A.h; ++y) {
            const PF_Pixel* sp = A.row(y);
            PF_Pixel* dp = B.px.data() + (size_t)y * A.w;
            for (int x = 0; x < A.w; ++x) dp[x] = sp[A.w - 1 - x];
        }
        B.img.base = B.px.data(); B.img.w = A.w; B.img.h = A.h;
        B.img.rowbytes = (int)(sizeof(PF_Pixel) * (size_t)A.w);
        B.offX = twoC - (float)(A.w - 1); B.offY = 0.0f;
        return;
    }
    PoseAffine T;
    T.on = true;
    T.bx = SA.cx; T.by = SA.y1;
    if (mode == PP_NOB_LEAN) {
        const float th = amount * 16.0f * kPI / 180.0f;
        T.m00 = std::cos(th); T.m01 = -std::sin(th); T.m10 = std::sin(th); T.m11 = std::cos(th);
    } else {   // Turn: the figure narrows as if turning away, with a slight tilt
        T.m00 = 1.0f - 0.30f * std::min(amount, 2.0f); T.m01 = -0.08f * amount; T.m10 = 0.0f; T.m11 = 1.0f;
    }
    // bounding box of the transformed figure
    float X0 = FLT_MAX, Y0 = FLT_MAX, X1 = -FLT_MAX, Y1 = -FLT_MAX;
    const float cx[4] = { SA.x0, SA.x1, SA.x0, SA.x1 }, cy[4] = { SA.y0, SA.y0, SA.y1, SA.y1 };
    for (int k = 0; k < 4; ++k) {
        float X, Y;
        poseAffineApply(T, cx[k], cy[k], X, Y);
        X0 = std::min(X0, X); X1 = std::max(X1, X); Y0 = std::min(Y0, Y); Y1 = std::max(Y1, Y);
    }
    const int bx0 = (int)std::floor(X0) - 2, by0 = (int)std::floor(Y0) - 2;
    const int bw = std::min(2 * A.w + 8, std::max(1, (int)std::ceil(X1) + 3 - bx0));
    const int bh = std::min(2 * A.h + 8, std::max(1, (int)std::ceil(Y1) + 3 - by0));
    B.px.assign((size_t)bw * bh, PF_Pixel());
    B.img.base = B.px.data(); B.img.w = bw; B.img.h = bh;
    B.img.rowbytes = (int)(sizeof(PF_Pixel) * (size_t)bw);
    B.offX = (float)bx0; B.offY = (float)by0;
    const float det = T.m00 * T.m11 - T.m01 * T.m10;
    const float i00 = T.m11 / det, i01 = -T.m01 / det, i10 = -T.m10 / det, i11 = T.m00 / det;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < bh; ++y) {
        PF_Pixel* dp = B.px.data() + (size_t)y * bw;
        for (int x = 0; x < bw; ++x) {
            const float dx = (float)(x + bx0) - T.bx, dy = (float)(y + by0) - T.by;
            float c[4];
            detail::samplePremul(A, T.bx + i00 * dx + i01 * dy, T.by + i10 * dx + i11 * dy, c);
            if (c[0] < 0.5f) continue;
            dp[x].alpha = to8x(c[0]); dp[x].red = to8x(c[1]); dp[x].green = to8x(c[2]); dp[x].blue = to8x(c[3]);
        }
    }
    B.map = T;
}

// -------------------------------------------------------------------- stats
struct PoseStats {
    int   pairs = 0, manualPairs = 0, replaced = 0;
    float pairAx[PP_MAX_PAIRS], pairAy[PP_MAX_PAIRS], pairBx[PP_MAX_PAIRS], pairBy[PP_MAX_PAIRS];
    float curX[PP_MAX_PAIRS], curY[PP_MAX_PAIRS];   // where each pair is this frame
    float g = 0;              // master curve this frame
    float mix = 0;            // 0 = drawing A, 1 = drawing B
    bool  move = false, smear = false, synthB = false;
    float minJac = 1.0f;      // smallest deformed / rest triangle area ratio (unsmeared warp)
    float maxTravel = 0;      // px moved by the fastest node across the smear span
    int   smearNodes = 0;     // nodes that actually lagged
    int   ghosts = 0, lines = 0;
    double frameQ = 0;
};

// ------------------------------------------------------------- the render
namespace detail {

struct Solved {
    std::vector<float> x, y;       // K * nodes
    std::vector<float> rot;        // k = 0 rotation per node
    std::vector<float> fx, fy;     // final node positions (after smear / boil)
    std::vector<float> lag;        // per node 0..1
    int K = 1;
    bool moved = false;
};

inline void clearImg(Img& d) {
    for (int y = 0; y < d.h; ++y) std::memset(d.row(y), 0, sizeof(PF_Pixel) * (size_t)d.w);
}

// straight-alpha mix of two same-size images into dst: (1-m) * a + m * b, premultiplied
inline void mixImages(const Img& a, const Img& b, float m, Img& dst) {
    for (int y = 0; y < dst.h; ++y) {
        const PF_Pixel* ap = a.row(y);
        const PF_Pixel* bp = b.row(y);
        PF_Pixel* dp = dst.row(y);
        for (int x = 0; x < dst.w; ++x) {
            const float wa = (1.0f - m) * ap[x].alpha, wb = m * bp[x].alpha;
            const float oa = wa + wb;
            if (oa < 0.5f) continue;
            const float inv = 1.0f / oa;
            blendPx(dp[x], (ap[x].red * wa + bp[x].red * wb) * inv, (ap[x].green * wa + bp[x].green * wb) * inv,
                    (ap[x].blue * wa + bp[x].blue * wb) * inv, oa * (1.0f / 255.0f));
        }
    }
}

} // namespace detail

/*
 * A:        pose A (the effect's input)
 * Bopt:     pose B, or null to synthesise one (No Pose B)
 * dst:      output; pixel (ox, oy) of dst is layer pixel (0, 0)
 * frameRaw: frames since Start (Auto / Loop). Ignored by Play = Progress %.
 */
inline void poseRender(const Img& A, const Img* Bopt, Img& dst, int ox, int oy, float ds,
                       const PoseParams& Praw, double frameRaw, PoseStats* stats) {
    using namespace detail;
    if (!dst.base || dst.w <= 0 || dst.h <= 0) return;
    clearImg(dst);
    if (stats) *stats = PoseStats();
    if (!A.base || A.w <= 0 || A.h <= 0) return;
    if (ds <= 0.0f) ds = 1.0f;

    const PoseParams E = poseResolve(Praw);
    const PoseClock C = poseClock(E);
    if (E.play == PP_PLAY_PROGRESS) frameRaw = (double)saturate(E.progress) * (double)C.leg();
    const PoseFrame F = poseFrame(C, frameRaw);
    const int gs = std::max(2, (int)(E.meshPx * ds + 0.5f));

    // ---- the two drawings ----
    PoseDrawing DA, DB;
    poseBuildDrawing(A, 0.0f, 0.0f, gs, DA);
    PoseSil SA, SB;
    poseSilhouette(DA, SA);
    PoseSynth synth;
    const bool synthB = !(Bopt && Bopt->base && Bopt->w > 0 && Bopt->h > 0);
    if (synthB) {
        poseSynthB(A, SA, E.noPoseB, E.noPoseBAmount, synth);
        poseBuildDrawing(synth.img, synth.offX, synth.offY, gs, DB);
    } else {
        poseBuildDrawing(*Bopt, std::floor(E.bOffX * ds + 0.5f), std::floor(E.bOffY * ds + 0.5f), gs, DB);
    }
    poseSilhouette(DB, SB);

    // ---- pairs and where each one is now ----
    PosePairs S;
    poseBuildPairs(E, ds, SA, SB, synthB, synth.map, S);

    const bool forced = E.testForceU > -999.0f;
    const float g = forced ? E.testForceU : F.g;
    const bool isLoop = (E.play == PP_PLAY_LOOP);
    auto uAt = [&](double f, int i) -> float {
        if (forced) return E.testForceU;
        const double fd = f - (double)S.delay[i];
        // a delayed pair must not reach back before the start (it would read the loop's end)
        return (!isLoop && fd <= 0.0) ? 0.0f : poseU(C, fd);
    };

    const int style = E.smearStyle;
    const bool smearOn = !forced && F.smear && style != PP_SMEAR_NONE && E.smearLength > 0.001f && S.n > 0;
    const bool wantStretch = smearOn && (style == PP_SMEAR_STRETCH || style == PP_SMEAR_BOTH);
    const bool wantMulti = smearOn && (style == PP_SMEAR_MULTI || style == PP_SMEAR_BOTH);
    const bool wantLines = smearOn && style == PP_SMEAR_LINES && E.lineCount > 0;
    const int K = smearOn ? PP_K : 1;
    // Stretch + Multiples: the stretch covers the near half of the span and
    // the ghosts trail on behind it
    const float span = E.smearLength * (style == PP_SMEAR_BOTH ? 2.0f : 1.0f);
    const float stretchFrac = (style == PP_SMEAR_BOTH) ? 0.5f : 1.0f;

    std::vector<float> tx((size_t)K * PP_MAX_PAIRS, 0.0f), ty((size_t)K * PP_MAX_PAIRS, 0.0f);
    bool anyMoved = false;
    for (int k = 0; k < K; ++k) {
        const double fk = F.fq - (double)span * (double)k / (double)std::max(1, K - 1);
        for (int i = 0; i < S.n; ++i) {
            const float u = uAt(K > 1 ? fk : F.fq, i);
            posePath(S, i, u, tx[(size_t)k * PP_MAX_PAIRS + i], ty[(size_t)k * PP_MAX_PAIRS + i]);
            if (u != 0.0f) anyMoved = true;
        }
    }

    // ---- which drawing(s) ----
    // The change of drawing follows where the pairs really are (their average,
    // late starters included), so it lands under the smear and not before it.
    float gm = g;
    if (!forced && S.n > 0) {
        gm = 0.0f;
        for (int i = 0; i < S.n; ++i) gm += uAt(F.fq, i);
        gm /= (float)S.n;
    }
    float mix = 0.0f;
    if (E.blend == PP_BLEND_CUT) mix = (gm >= E.cutPoint) ? 1.0f : 0.0f;
    else if (E.blend == PP_BLEND_DISSOLVE) {
        const float hw = 0.5f * std::max(0.01f, E.dissolve);
        mix = smoothstepf(E.cutPoint - hw, E.cutPoint + hw, gm);
    } else mix = saturate(gm);
    const bool needA = mix < 1.0f || E.composite == PP_COMP_ONION;
    const bool needB = mix > 0.0f || E.composite == PP_COMP_ONION;

    // line boil: a tiny re-draw wobble on every drawing that is not part of the move
    const float boilPx = (!F.move && !forced) ? E.boil * ds : 0.0f;
    const uint32_t boilSeed = (uint32_t)E.seed * 7919u +
        (uint32_t)(long long)std::floor((double)F.index / (double)E.boilEvery) * 977u;

    int smearNodes = 0;
    float maxTravel = 0.0f, minJac = 1.0f;

    auto solve = [&](PoseDrawing& D, bool isA, Solved& R) {
        const size_t nn = (size_t)D.gw * D.gh;
        const float* hx = isA ? S.ax : S.bx;
        const float* hy = isA ? S.ay : S.by;
        R.K = K;
        // Is this drawing sitting exactly on its own pose? Then nothing moves.
        bool rest = true;
        for (int k = 0; k < K && rest; ++k)
            for (int i = 0; i < S.n; ++i)
                if (tx[(size_t)k * PP_MAX_PAIRS + i] != hx[i] || ty[(size_t)k * PP_MAX_PAIRS + i] != hy[i]) { rest = false; break; }
        R.fx = D.rx; R.fy = D.ry;
        R.moved = false;
        if (!(rest && !E.testNoShortcut) && S.n > 0) {
            poseSolveNodes(D, hx, hy, S.n, tx.data(), ty.data(), K, E.stiffness, E.falloff, R.x, R.y,
                           wantStretch ? &R.rot : nullptr);
            for (int k = 0; k < K; ++k) poseUnfold(D, R.x.data() + (size_t)k * nn, R.y.data() + (size_t)k * nn);
            // snap sub-thousandth-of-a-pixel results back onto the rest pose
            for (size_t k = 0; k < nn; ++k) {
                float X = R.x[k], Y = R.y[k];
                if (!E.testNoShortcut && std::fabs(X - D.rx[k]) < 2e-3f && std::fabs(Y - D.ry[k]) < 2e-3f) {
                    X = D.rx[k]; Y = D.ry[k];
                } else R.moved = true;
                R.fx[k] = X; R.fy[k] = Y;
            }
            // fold check on the plain warp
            const int cw = D.cw(), ch = D.ch();
            for (int j = 0; j < ch; ++j)
                for (int i = 0; i < cw; ++i) {
                    if (!D.active[(size_t)j * cw + i]) continue;
                    const size_t k00 = (size_t)j * D.gw + i, k10 = k00 + 1, k01 = k00 + D.gw, k11 = k01 + 1;
                    const float restA = (float)(D.gs * D.gs);
                    const float a1 = (R.fx[k10] - R.fx[k00]) * (R.fy[k11] - R.fy[k00]) - (R.fy[k10] - R.fy[k00]) * (R.fx[k11] - R.fx[k00]);
                    const float a2 = (R.fx[k11] - R.fx[k00]) * (R.fy[k01] - R.fy[k00]) - (R.fy[k11] - R.fy[k00]) * (R.fx[k01] - R.fx[k00]);
                    minJac = std::min(minJac, std::min(a1, a2) / restA);
                }
        }
        // ---- smear: per-node time lag ----
        R.lag.assign(nn, 0.0f);
        if (smearOn && R.moved && K > 1) {
            const float* ox_ = R.x.data() + (size_t)(K - 1) * nn;
            const float* oy_ = R.y.data() + (size_t)(K - 1) * nn;
            float mt = 0.0f;
            for (size_t k = 0; k < nn; ++k) {
                if (!D.used[k]) continue;
                const float dx = R.x[k] - ox_[k], dy = R.y[k] - oy_[k];
                mt = std::max(mt, dx * dx + dy * dy);
            }
            mt = std::sqrt(mt);
            maxTravel = std::max(maxTravel, mt);
            const float thr = E.protect * mt;
            if (wantStretch || wantLines || wantMulti) {
                if (wantStretch) poseBuildLocal(D, std::max(1.5f * (float)D.gs, 0.045f * std::sqrt(std::max(1.0f, isA ? SA.area : SB.area))));
                for (size_t k = 0; k < nn; ++k) {
                    if (!D.used[k]) continue;
                    const float dx = R.x[k] - ox_[k], dy = R.y[k] - oy_[k];
                    const float tr = std::sqrt(dx * dx + dy * dy);
                    const float pw = smoothstepf(thr * 0.6f + 0.75f, thr * 1.4f + 1.5f, tr);
                    if (pw <= 0.0f) continue;
                    float lag = pw;
                    if (wantStretch) {
                        const float vx = dx / tr, vy = dy / tr;
                        // travel direction back in the drawing's own (rest) frame
                        const float c = R.rot[k * 2], s = R.rot[k * 2 + 1];
                        const float rvx = c * vx + s * vy, rvy = -s * vx + c * vy;
                        const float ex = D.rx[k] - D.lcx[k], ey = D.ry[k] - D.lcy[k];
                        const float var = rvx * rvx * D.lxx[k] + 2.0f * rvx * rvy * D.lxy[k] + rvy * rvy * D.lyy[k];
                        const float half = 1.7320508f * std::sqrt(std::max(var, 0.25f * (float)(D.gs * D.gs)));
                        // leading edge of the part: no lag. trailing edge: all of it.
                        // (squared: most of the part stays close to where it really is)
                        const float back = saturate(0.5f - 0.5f * (ex * rvx + ey * rvy) / half);
                        lag = pw * back * back;
                        const float li = lag * stretchFrac * (float)(K - 1);
                        const int k0 = std::min(K - 2, (int)li);
                        const float fr = li - (float)k0;
                        float X = lerpf(R.x[(size_t)k0 * nn + k], R.x[(size_t)(k0 + 1) * nn + k], fr);
                        float Y = lerpf(R.y[(size_t)k0 * nn + k], R.y[(size_t)(k0 + 1) * nn + k], fr);
                        // taper: the tail narrows toward the part's centre line
                        const float across = -ex * rvy + ey * rvx;       // signed distance across the travel
                        const float nxw = -vy, nyw = vx;
                        const float pull = E.smearTaper * lag * across;
                        X -= nxw * pull; Y -= nyw * pull;
                        R.fx[k] = X; R.fy[k] = Y;
                        if (lag > 0.02f) ++smearNodes;
                    }
                    R.lag[k] = lag;
                }
            }
        }
        // ---- line boil ----
        if (boilPx > 0.0f) {
            const float inv = 1.0f / std::max(4.0f, E.boilScale * ds);
            for (size_t k = 0; k < nn; ++k) {
                if (!D.used[k]) continue;
                R.fx[k] += (vnoise2(D.rx[k] * inv + 31.0f, D.ry[k] * inv + 17.0f, boilSeed) - 0.5f) * 2.0f * boilPx;
                R.fy[k] += (vnoise2(D.rx[k] * inv + 5.0f, D.ry[k] * inv + 71.0f, boilSeed + 101u) - 0.5f) * 2.0f * boilPx;
            }
        }
    };

    Solved RA, RB;
    if (needA) solve(DA, true, RA);
    if (needB) solve(DB, false, RB);

    if (stats) {
        stats->pairs = S.n; stats->manualPairs = S.nManual; stats->replaced = S.nReplaced;
        for (int i = 0; i < S.n; ++i) {
            stats->pairAx[i] = S.ax[i]; stats->pairAy[i] = S.ay[i];
            stats->pairBx[i] = S.bx[i]; stats->pairBy[i] = S.by[i];
            stats->curX[i] = tx[(size_t)i]; stats->curY[i] = ty[(size_t)i];
        }
        stats->g = g; stats->mix = mix; stats->move = F.move; stats->smear = smearOn;
        stats->synthB = synthB; stats->minJac = minJac; stats->maxTravel = maxTravel;
        stats->smearNodes = smearNodes; stats->frameQ = F.fq;
    }
    (void)anyMoved;

    const RasterStyle plainStyle;
    if (E.composite != PP_COMP_GUIDES) {
        // ---- onion skin: both poses, tinted, under the current drawing ----
        if (E.composite == PP_COMP_ONION) {
            RasterStyle sa, sb;
            sa.alphaMul = sb.alphaMul = saturate(E.onionOpacity);
            sa.tint = sb.tint = 0.65f;
            sa.tr = E.gaR; sa.tg = E.gaG; sa.tb = E.gaB;
            sb.tr = E.gbR; sb.tg = E.gbG; sb.tb = E.gbB;
            poseRasterMesh(DA, DA.rx.data(), DA.ry.data(), dst, ox, oy, sa, nullptr, false);
            poseRasterMesh(DB, DB.rx.data(), DB.ry.data(), dst, ox, oy, sb, nullptr, false);
        }

        // the drawing that carries the smear extras: the one on screen
        PoseDrawing& DM = (mix >= 0.5f) ? DB : DA;
        Solved& RM = (mix >= 0.5f) ? RB : RA;
        const size_t nnM = (size_t)DM.gw * DM.gh;

        // ---- speed lines, under the drawing ----
        if (wantLines && RM.moved) {
            int eligible = 0;
            for (size_t k = 0; k < nnM; ++k) if (RM.lag[k] > 0.5f) ++eligible;
            const float prob = eligible > 0 ? (float)E.lineCount / (float)eligible : 0.0f;
            const uint32_t ls = (uint32_t)E.seed * 2654435761u + (uint32_t)F.index * 40503u;
            int made = 0;
            for (size_t k = 0; k < nnM; ++k) {
                if (RM.lag[k] <= 0.5f) continue;
                if (hash2((uint32_t)k, ls) >= prob) continue;
                float c[4] = { 255.0f, E.lineR, E.lineG, E.lineB };
                if (E.lineColourMode == PP_LINE_ART) {
                    samplePremul(DM.img, DM.rx[k] - DM.offX + 0.5f, DM.ry[k] - DM.offY + 0.5f, c);
                    if (c[0] < 96.0f) continue;
                }
                const float len = 0.45f + 0.55f * hash2((uint32_t)k, ls + 11u);
                const float wid = std::max(0.5f, E.lineWidth * ds * (0.6f + 0.8f * hash2((uint32_t)k, ls + 23u)) * 0.5f);
                const int segs = std::max(1, (int)(len * (float)(K - 1) + 0.5f));
                for (int q = 0; q < segs; ++q) {
                    const float t0 = (float)q / (float)segs, t1 = (float)(q + 1) / (float)segs;
                    drawSeg(dst, RM.x[(size_t)q * nnM + k] + ox, RM.y[(size_t)q * nnM + k] + oy,
                            RM.x[(size_t)(q + 1) * nnM + k] + ox, RM.y[(size_t)(q + 1) * nnM + k] + oy,
                            wid * (1.0f - t0), wid * (1.0f - t1), c[1], c[2], c[3], saturate(E.lineOpacity));
                }
                ++made;
            }
            if (stats) stats->lines = made;
        }

        // ---- multiples: hard-edged earlier copies of the moving parts, oldest first ----
        if (wantMulti && RM.moved) {
            const int cw = DM.cw(), ch = DM.ch();
            std::vector<uint8_t> mask((size_t)cw * ch, 0);
            bool any = false;
            for (int j = 0; j < ch; ++j)
                for (int i = 0; i < cw; ++i) {
                    const size_t k00 = (size_t)j * DM.gw + i;
                    // a ghost of a part that is not moving would only re-draw it in place
                    const float dx = RM.x[k00] - RM.x[(size_t)(K - 1) * nnM + k00];
                    const float dy = RM.y[k00] - RM.y[(size_t)(K - 1) * nnM + k00];
                    const float lim = E.protect * maxTravel + 1.0f;
                    const bool moving = (dx * dx + dy * dy) > lim * lim;
                    if (DM.active[(size_t)j * cw + i] && moving) {
                        mask[(size_t)j * cw + i] = 1; any = true;
                    }
                }
            if (any) {
                std::vector<float> gx(nnM), gy(nnM);
                const int n = E.multiCount;
                for (int jg = n; jg >= 1; --jg) {
                    const float fr = (style == PP_SMEAR_BOTH) ? 0.5f + 0.5f * (float)jg / (float)n : (float)jg / (float)n;
                    const float li = fr * (float)(K - 1);
                    const int k0 = std::min(K - 2, (int)li);
                    const float f = li - (float)k0;
                    for (size_t k = 0; k < nnM; ++k) {
                        gx[k] = lerpf(RM.x[(size_t)k0 * nnM + k], RM.x[(size_t)(k0 + 1) * nnM + k], f);
                        gy[k] = lerpf(RM.y[(size_t)k0 * nnM + k], RM.y[(size_t)(k0 + 1) * nnM + k], f);
                    }
                    RasterStyle gsty;
                    gsty.alphaMul = saturate(E.multiOpacity * (1.0f - E.multiFade * (float)jg / (float)n));
                    poseRasterMesh(DM, gx.data(), gy.data(), dst, ox, oy, gsty, mask.data(), false);
                    if (stats) ++stats->ghosts;
                }
            }
        }

        // ---- the drawing itself ----
        if (mix <= 0.0f) {
            poseRasterMesh(DA, RA.fx.data(), RA.fy.data(), dst, ox, oy, plainStyle, nullptr, true);
        } else if (mix >= 1.0f) {
            poseRasterMesh(DB, RB.fx.data(), RB.fy.data(), dst, ox, oy, plainStyle, nullptr, true);
        } else {
            std::vector<PF_Pixel> bufA((size_t)dst.w * dst.h), bufB((size_t)dst.w * dst.h);
            Img ia, ib;
            ia.base = bufA.data(); ia.w = dst.w; ia.h = dst.h; ia.rowbytes = (int)(sizeof(PF_Pixel) * (size_t)dst.w);
            ib = ia; ib.base = bufB.data();
            poseRasterMesh(DA, RA.fx.data(), RA.fy.data(), ia, ox, oy, plainStyle, nullptr, true);
            poseRasterMesh(DB, RB.fx.data(), RB.fy.data(), ib, ox, oy, plainStyle, nullptr, true);
            mixImages(ia, ib, mix, dst);
        }
    }

    // ---- guides: the pairs, their arcs, and where each one is now ----
    if (E.showGuides || E.composite == PP_COMP_GUIDES) {
        const float gz = std::max(0.25f, E.guideSize) * ds;
        const float op = saturate(E.guideOpacity);
        const float u0 = -E.antAmount, u1 = 1.0f + E.overAmount;
        for (int i = 0; i < S.n; ++i) {
            const int steps = 40;
            float lx = 0, ly = 0;
            for (int q = 0; q <= steps; ++q) {
                const float u = lerpf(u0, u1, (float)q / (float)steps);
                float x, y;
                posePath(S, i, u, x, y);
                if (q > 0) {
                    const bool inside = (u >= 0.0f && u <= 1.0f);
                    const float m = saturate(u);
                    drawSeg(dst, lx + ox, ly + oy, x + ox, y + oy, 1.1f * gz, 1.1f * gz,
                            lerpf(E.gaR, E.gbR, m), lerpf(E.gaG, E.gbG, m), lerpf(E.gaB, E.gbB, m),
                            op * (inside ? 1.0f : 0.45f));
                }
                lx = x; ly = y;
            }
            const float rr = (S.manual[i] ? 7.0f : 5.0f) * gz;
            drawDisc(dst, S.ax[i] + ox, S.ay[i] + oy, rr + 1.5f * gz, 0.0f, 0, 0, 0, op * 0.6f);
            drawDisc(dst, S.ax[i] + ox, S.ay[i] + oy, rr, S.manual[i] ? 0.0f : 2.5f * gz, E.gaR, E.gaG, E.gaB, op);
            drawDisc(dst, S.bx[i] + ox, S.by[i] + oy, rr + 1.5f * gz, 0.0f, 0, 0, 0, op * 0.6f);
            drawDisc(dst, S.bx[i] + ox, S.by[i] + oy, rr, S.manual[i] ? 0.0f : 2.5f * gz, E.gbR, E.gbG, E.gbB, op);
            // the breakdown position: a white dot with a dark rim
            drawDisc(dst, tx[(size_t)i] + ox, ty[(size_t)i] + oy, 4.5f * gz, 0.0f, 20, 20, 24, op);
            drawDisc(dst, tx[(size_t)i] + ox, ty[(size_t)i] + oy, 3.0f * gz, 0.0f, 255, 255, 255, op);
        }
    }
}

} // namespace ztpose
