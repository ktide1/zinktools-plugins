/*
 * ZTFX_WeaponMorph.h - morph one image into another under covering VFX.
 *
 * WHAT THE REFERENCE SHOWS (tests/plates/weapon_morph/sheet_a.png, sheet_b.png,
 * keys.png, resolve.png). The weapon is never cross-faded. It CHARGES: light
 * creeps in from its silhouette edge until the whole shape is white-hot and
 * over-exposed; thin orbit arcs and speed streaks wrap it, bits break off the
 * edge. The hot shape swells into a round core, a HUD ring flashes round it and
 * the frame blows out. The new weapon then COOLS out of a white silhouette of
 * its own shape: edges stay hot longest, detail fades back in, motes drift.
 *
 * HOW IT IS BUILT.
 *   - Both images are measured once (alpha, or keyed against the border when
 *     the layer is opaque): exact signed distance field, centroid, RMS radius,
 *     deepest inside distance. The SDF/measure code is Silhouette Swap's
 *     (ztsil::swMeasure / swBuildSdf), reused rather than copied.
 *   - The morph is a FIELD, not a fade: at shape weight e the distance is
 *     lerp(dA, dB) sampled through a warp that slides both images onto a shared
 *     centre and size, with a union term mid-way and an optional round CORE
 *     term (the reference's orb). The PIXELS ride the same warp, so A's real
 *     artwork moves and scales toward B and B's grows out of A - Silhouette
 *     Swap only ever draws a flat two-tone silhouette.
 *   - One event clock: CHARGE (heat creeps in from the edge), MOVE (pose to
 *     pose curve: anticipation, eased move, overshoot, settle wobbles, smear),
 *     COOL (B fades out of white, edges last). Flash sits where the shape
 *     crosses half way, so the swap is always hidden.
 *   - Nine styles. Real ones paint into a float film of reflected colour and
 *     HDR emitted light, finished the RiSirius way (practical_particles/
 *     photo.h): black-body colour, three-scale bloom, roll-off into white,
 *     plate grain. 2D ones use ZTFX_Cel.h primitives + flat bands + ink, held
 *     drawings with boil, impact frames; the smoke style is ZT Anime Smoke's
 *     shape-layer engine (ztfx::animesmoke).
 *       Energy Core, Cyber Hologram (per-cell digital rebuild + scan beam),
 *       Flame (rising black-body flame volume), Lightning (branching bolts),
 *       Ash Dissolve (burn front, flakes leave where pixels vanish, B
 *       reassembles), Anime Energy, Anime Flame, Anime Lightning, Anime Smoke.
 *   - Particle overlay: one emitter model (count, size, speed, direction,
 *     spread, outward push, gravity, drag, turbulence, life, colour over life,
 *     shape, blend, emit from edge / fill / core / source / target). The
 *     styles' own sparks, embers, motes and flakes are presets of the same
 *     emitter. Stateless: every particle is a closed-form function of time.
 *   - 3D card: the whole picture is drawn in card space, then the card is
 *     placed in comp space (tilt, spin and tumble during the morph) and seen
 *     through the comp camera (ZTFX_CamAE + ZTFX_Geo3D). Particles get their
 *     own depth, are projected separately and hidden behind the card. Bloom is
 *     done after projection, in screen space, as a lens would.
 *
 * Deterministic and stateless: a pure function of (Params, time, layers).
 * Sizes: user pixels arrive in buffer px (ds applied by the caller); internal
 * widths are multiples of P.px (buffer px per full-res px, never below 0.5ds).
 */
#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"
#include "ZTFX_Geo3D.h"
#include "ZTFX_Cel.h"
#include "ZTFX_SilhouetteSwap.h"     // ztsil::SwView, SwShape, swMeasure, swBuildSdf, detail::swSample
#include "ZTFX_AnimeSmoke.h"
#include "practical_particles/photo.h"
#include <thread>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>

namespace ztfx {
namespace wm {

namespace photo = ztfx::practical::photo;
using ztsil::SwView;
using ztsil::SwShape;

/* ================================================================ menus */
enum Style {
    ST_ENERGY = 0, ST_CYBER, ST_FLAME, ST_LIGHTNING, ST_ASH,
    ST_CEL_ENERGY, ST_CEL_FLAME, ST_CEL_LIGHTNING, ST_CEL_SMOKE, ST_COUNT
};
static const char* const kStyleMenu =
    "Energy Core|Cyber Hologram|Flame|Lightning|Ash Dissolve|"
    "Anime Energy (2D)|Anime Flame (2D)|Anime Lightning (2D)|Anime Smoke Poof (2D)";
inline bool isCel(int s) { return s >= ST_CEL_ENERGY; }
inline bool usesSdfMorph(int s) { return s != ST_CYBER && s != ST_ASH; }

enum Play { PL_PROGRESS = 0, PL_AUTO, PL_PINGPONG, PL_REPEAT, PL_COUNT };
static const char* const kPlayMenu = "Progress Slider|Auto (once)|Loop A-B-A (ping-pong)|Loop A-B (repeat)";

enum TimingPreset {
    TP_ANIME_SNAP = 0, TP_SNAPPY_HIT, TP_HEAVY_WINDUP, TP_SOFT_MORPH, TP_WHIP, TP_POP,
    TP_BOUNCE, TP_SLOW_REVEAL, TP_LINEAR, TP_COUNT
};
static const char* const kTimingMenu =
    "Anime Snap|Snappy Hit|Heavy Wind-Up|Soft Morph|Whip|Pop|Bounce Settle|Slow Reveal|Linear (no ease)";

enum Palette { PA_STYLE = 0, PA_VIOLET, PA_CYAN, PA_GOLD, PA_CRIMSON, PA_EMERALD, PA_WHITE, PA_CUSTOM, PA_COUNT };
static const char* const kPaletteMenu = "Style Colours|Violet|Cyan|Gold|Crimson|Emerald|White|Custom";

enum Fit { FT_ASIS = 0, FT_CENTRE, FT_FIT, FT_COUNT };
static const char* const kFitMenu = "As Is (layer space)|Centre on Source|Fit to Source Size";

enum NoTarget { NT_MIRROR = 0, NT_ORB, NT_SAME, NT_COUNT };
static const char* const kNoTargetMenu = "Mirror Source|Energy Orb|Same Source";

enum Held { HD_STYLE = 0, HD_1, HD_2, HD_3, HD_COUNT };
static const char* const kHeldMenu = "Style Default|On 1s|On 2s|On 3s";

enum Output { OU_FINAL = 0, OU_FX_ONLY, OU_MORPH_ONLY, OU_MATTE, OU_COUNT };
static const char* const kOutputMenu = "Final|FX Only|Morph Only (no FX)|Shape Matte";

enum Composite { CP_AUTO = 0, CP_ALPHA, CP_OVER, CP_COUNT };
static const char* const kCompositeMenu = "Auto|Morph on Transparent|Over Original";

enum EmitFrom { EF_EDGE = 0, EF_FILL, EF_CORE, EF_SRC_EDGE, EF_DST_EDGE, EF_COUNT };
static const char* const kEmitFromMenu = "Morph Edge|Inside Shape|Core|Source Edge|Target Edge";

enum EmitWhen { EW_FLASH = 0, EW_WHOLE, EW_CHARGE, EW_COOL, EW_ALWAYS, EW_COUNT };
static const char* const kEmitWhenMenu = "Around Flash|Whole Morph|Charge|Cool|Always";

enum PShape { PSH_DOT = 0, PSH_STREAK, PSH_STAR, PSH_SQUARE, PSH_RING, PSH_FLAKE, PSH_CEL_DOT, PSH_CEL_STAR, PSH_COUNT };
static const char* const kPShapeMenu = "Soft Dot|Spark Streak|Star|Square Bit|Ring|Ember Flake|Cel Dot (2D)|Cel Star (2D)";

enum PColour { PC_STYLE = 0, PC_RAMP, PC_SOURCE, PC_COUNT };
static const char* const kPColourMenu = "Style Colours|Start to End|Source Pixels";

enum PBlend { PB_ADD = 0, PB_SCREEN, PB_NORMAL, PB_COUNT };
static const char* const kPBlendMenu = "Add (glow)|Screen|Normal";

enum PSizeLife { PZ_SHRINK = 0, PZ_GROW, PZ_CONST, PZ_POP, PZ_COUNT };
static const char* const kPSizeMenu = "Shrink|Grow|Constant|Pop";

/* ================================================================ params */
struct RGB { float r = 1, g = 1, b = 1; };
inline RGB rgb(float r, float g, float b) { RGB c; c.r = r; c.g = g; c.b = b; return c; }
inline RGB mixc(const RGB& a, const RGB& b, float t) { return rgb(lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t)); }
inline RGB mulc(const RGB& a, float k) { return rgb(a.r * k, a.g * k, a.b * k); }

// One emitter. The overlay is one of these; every style's own sparks, embers,
// motes and flakes are presets of the same model.
struct Emitter {
    bool  on = false;
    int   count = 300;
    int   from = EF_EDGE, when = EW_FLASH, shape = PSH_DOT, colour = PC_STYLE, blend = PB_ADD, sizeLife = PZ_SHRINK;
    float size = 4.0f, sizeVar = 0.5f;           // px (buffer), fraction
    float speed = 260.0f, speedVar = 0.5f;       // px/s, fraction
    float dirDeg = 0.0f, spreadDeg = 360.0f;     // 0 = up, clockwise
    float outward = 1.0f;                        // 0 = direction only, 1 = along the edge normal
    float gravity = 0.0f, drag = 0.6f;           // px/s^2 (+ down), 1/s
    float turb = 30.0f, turbScale = 160.0f;      // px, px
    float life = 0.8f, lifeVar = 0.4f;           // s, fraction
    RGB   c0 = rgb(1.0f, 0.95f, 0.8f), c1 = rgb(1.0f, 0.4f, 0.1f);
    float glow = 1.0f, opacity = 1.0f, twinkle = 0.0f, trail = 1.0f;
    float depthSpread = 0.0f;                    // px either side of the card (3D)
    uint32_t seed = 1;
    bool  cel = false;
};

struct Params {
    int   style = ST_ENERGY;
    int   palette = PA_STYLE;
    RGB   customGlow = rgb(0.62f, 0.36f, 1.0f), customAccent = rgb(1.0f, 0.85f, 1.0f);

    // timing
    int   play = PL_AUTO;
    float progress = 0.5f;          // Progress Slider (0..1)
    float start = 0.0f;             // s
    float duration = 1.6f;          // s, the whole event
    float holdA = 12.0f, holdB = 24.0f;   // frames @ comp rate (loops / auto delay)
    float t = 0.0f;                 // current time, s
    float fps = 24.0f;              // comp frame rate
    int   heldOn = HD_STYLE;

    // pose to pose
    int   timing = TP_ANIME_SNAP;
    float anticipation = 1.0f, overshoot = 1.0f, wobbles = 1.0f;   // multipliers on the preset
    float easeAdd = 0.0f, favorAdd = 0.0f;                         // offsets on the preset
    float chargeLen = 1.0f, coolLen = 1.0f;                        // multipliers
    float smear = 1.0f;

    // morph
    int   fit = FT_ASIS, noTarget = NT_MIRROR;
    float tOffX = 0, tOffY = 0, tScale = 1.0f, tRotDeg = 0.0f;
    float coreRound = 0.6f;         // how far the mid-morph swells into a round core
    float spinTurns = 0.0f;         // in-plane spin during the move
    float pop = 0.15f;              // size bump mid-way
    float edgeBreak = 1.0f;         // edge noise during the hot phase

    // look
    float intensity = 1.0f, glow = 1.0f, flash = 1.0f, bloom = 1.0f;
    float fxAmount = 1.0f, fxSize = 1.0f, fxSpeed = 1.0f;
    float streakAngleDeg = 60.0f;   // wind / streak direction (0 = up, clockwise)
    float grain = 1.0f;
    float inkWidth = 1.0f, boil = 1.0f, impact = 1.0f;
    int   celBands = 2;
    bool  hudRing = true;
    uint32_t seed = 1;

    int   output = OU_FINAL, composite = CP_AUTO;
    float opacity = 1.0f;

    Emitter overlay;

    // 3D card
    bool  card3D = false;
    float pivotX = 0, pivotY = 0;   // buffer px
    float cardZ = 0;                // buffer px
    float tiltXDeg = 0, tiltYDeg = 0, rollDeg = 0;
    float flipDeg = 0;              // Y spin through the move (180 = flip over)
    float tumbleDeg = 0;            // X wobble through the move

    float px = 1.0f;                // buffer px per full-res px (line widths)
    float ds = 1.0f;
};

struct Stats {
    float m = 0, e = 0, H = 0, flash = 0;
    double bodyCover = 0;           // sum of body coverage (px)
    int   particles = 0;
    bool  idle = false;
    float aRad = 0, bRad = 0;
};

/* ============================================================ utilities */
template <class F>
inline void wmParallel(int n, F fn) {
    if (n <= 0) return;
    int nt = (int)std::thread::hardware_concurrency();
    nt = std::max(1, std::min(nt, 16));
    if (n < 64 || nt == 1) { fn(0, n); return; }
    nt = std::min(nt, std::max(1, n / 16));
    std::vector<std::thread> th;
    const int chunk = (n + nt - 1) / nt;
    for (int i = 1; i < nt; ++i) {
        const int a = i * chunk, b = std::min(n, a + chunk);
        if (a < b) th.emplace_back([=]() { fn(a, b); });
    }
    fn(0, std::min(n, chunk));
    for (auto& t : th) t.join();
}

inline float h01(uint32_t a, uint32_t b) { return hash2(a, b); }
inline float hs(uint32_t a, uint32_t b) { return hash2(a, b) * 2.0f - 1.0f; }
inline float sstep(float a, float b, float x) { return smoothstepf(a, b, x); }
inline float bell(float x, float c, float w) { const float u = (x - c) / std::max(1e-4f, w); return std::exp(-u * u); }
inline float aaf(float d) { return saturate(0.5f - d); }        // coverage of a signed distance, px
inline float lumi(const RGB& c) { return 0.3f * c.r + 0.59f * c.g + 0.11f * c.b; }
inline float rnoise(float x, float y, uint32_t s) { return 1.0f - std::fabs(2.0f * fbm2(x, y, s) - 1.0f); }   // ridged

/* ================================================================ palette */
struct Pal {
    RGB glow, hot, accent, ink, dark;
};
inline Pal paletteFor(const Params& P) {
    Pal p;
    p.ink = rgb(0.05f, 0.03f, 0.10f);
    p.dark = rgb(0.10f, 0.05f, 0.18f);
    switch (P.style) {
        case ST_CYBER:         p.glow = rgb(0.10f, 0.85f, 1.00f); p.accent = rgb(1.0f, 0.25f, 0.85f); break;
        case ST_FLAME:         p.glow = rgb(1.00f, 0.42f, 0.08f); p.accent = rgb(1.0f, 0.85f, 0.35f); break;
        case ST_LIGHTNING:     p.glow = rgb(0.35f, 0.62f, 1.00f); p.accent = rgb(0.85f, 0.95f, 1.0f); break;
        case ST_ASH:           p.glow = rgb(1.00f, 0.45f, 0.12f); p.accent = rgb(0.55f, 0.85f, 1.0f); break;
        case ST_CEL_FLAME:     p.glow = rgb(1.00f, 0.45f, 0.10f); p.accent = rgb(1.0f, 0.88f, 0.30f); break;
        case ST_CEL_LIGHTNING: p.glow = rgb(0.30f, 0.80f, 1.00f); p.accent = rgb(0.78f, 0.96f, 1.0f); break;
        case ST_CEL_SMOKE:     p.glow = rgb(0.70f, 0.55f, 1.00f); p.accent = rgb(1.0f, 0.92f, 0.55f); break;
        case ST_CEL_ENERGY:
        case ST_ENERGY:
        default:               p.glow = rgb(0.62f, 0.34f, 1.00f); p.accent = rgb(0.95f, 0.80f, 1.0f); break;
    }
    switch (P.palette) {
        case PA_VIOLET:  p.glow = rgb(0.62f, 0.34f, 1.00f); p.accent = rgb(0.95f, 0.80f, 1.0f); break;
        case PA_CYAN:    p.glow = rgb(0.10f, 0.80f, 1.00f); p.accent = rgb(0.80f, 1.00f, 1.0f); break;
        case PA_GOLD:    p.glow = rgb(1.00f, 0.70f, 0.15f); p.accent = rgb(1.00f, 0.95f, 0.70f); break;
        case PA_CRIMSON: p.glow = rgb(1.00f, 0.12f, 0.18f); p.accent = rgb(1.00f, 0.70f, 0.60f); break;
        case PA_EMERALD: p.glow = rgb(0.15f, 1.00f, 0.45f); p.accent = rgb(0.80f, 1.00f, 0.80f); break;
        case PA_WHITE:   p.glow = rgb(0.85f, 0.90f, 1.00f); p.accent = rgb(1.00f, 1.00f, 1.0f); break;
        case PA_CUSTOM:  p.glow = P.customGlow; p.accent = P.customAccent; break;
        default: break;
    }
    p.hot = mixc(p.accent, rgb(1, 1, 1), 0.65f);
    p.dark = mixc(mulc(p.glow, 0.22f), rgb(0.04f, 0.03f, 0.06f), 0.5f);
    p.ink = mixc(mulc(p.glow, 0.12f), rgb(0.03f, 0.02f, 0.06f), 0.7f);
    return p;
}

/* ================================================================ timing */
struct TimingRow { float ant, ov, wob, ease, favor, charge, cool; };
inline TimingRow timingRow(int preset) {
    //                       ant   ov    wob  ease  favor charge cool
    static const TimingRow k[TP_COUNT] = {
        /* Anime Snap    */ { 0.10f, 0.08f, 1.0f, 0.75f, 0.35f, 0.36f, 0.34f },
        /* Snappy Hit    */ { 0.05f, 0.12f, 0.0f, 0.90f, 0.60f, 0.30f, 0.30f },
        /* Heavy Wind-Up */ { 0.22f, 0.06f, 1.0f, 0.70f, 0.20f, 0.42f, 0.32f },
        /* Soft Morph    */ { 0.00f, 0.00f, 0.0f, 0.45f, 0.00f, 0.32f, 0.38f },
        /* Whip          */ { 0.12f, 0.18f, 1.5f, 0.95f, 0.70f, 0.32f, 0.30f },
        /* Pop           */ { 0.08f, 0.25f, 2.0f, 0.80f, 0.40f, 0.30f, 0.34f },
        /* Bounce Settle */ { 0.06f, 0.22f, 3.0f, 0.65f, 0.25f, 0.30f, 0.40f },
        /* Slow Reveal   */ { 0.00f, 0.03f, 0.0f, 0.55f, -0.30f, 0.30f, 0.48f },
        /* Linear        */ { 0.00f, 0.00f, 0.0f, 0.00f, 0.00f, 0.33f, 0.33f },
    };
    return k[std::max(0, std::min(TP_COUNT - 1, preset))];
}

inline float poseEase(float x, float k, float gamma) {
    x = saturate(x);
    if (gamma != 1.0f) x = std::pow(x, gamma);
    if (k <= 1.0001f) return x;
    const float a = std::pow(x, k), b = std::pow(1.0f - x, k);
    return a / (a + b);
}

struct Curve {
    float ant = 0, ov = 0, wob = 0, k = 1, gamma = 1;
    float c = 0.35f, cl = 0.35f;     // charge / cool fractions of the event
    float move() const { return std::max(0.06f, 1.0f - c - cl); }
};

inline Curve makeCurve(const Params& P) {
    const TimingRow R = timingRow(P.timing);
    Curve C;
    C.ant = std::max(0.0f, R.ant * P.anticipation);
    C.ov = std::max(0.0f, R.ov * P.overshoot);
    C.wob = std::max(0.0f, R.wob * P.wobbles);
    const float ease = clampf(R.ease + P.easeAdd, 0.0f, 1.0f);
    const float favor = clampf(R.favor + P.favorAdd, -1.0f, 1.0f);
    C.k = 1.0f + 3.0f * ease;
    C.gamma = std::pow(2.0f, -1.5f * favor);
    C.c = clampf(R.charge * P.chargeLen, 0.0f, 0.7f);
    C.cl = clampf(R.cool * P.coolLen, 0.0f, 0.7f);
    if (C.c + C.cl > 0.9f) { const float s = 0.9f / (C.c + C.cl); C.c *= s; C.cl *= s; }
    return C;
}

// Shape curve over the move window, q in 0..1. Below 0 = anticipation (A pulls
// in), above 1 = overshoot (B pops past and settles). Same formulas as the
// Pose to Pose master curve, compressed into one normalised leg.
inline float shapeCurve(const Curve& C, float q) {
    if (q <= 0.0f) return 0.0f;
    if (q >= 1.0f) return 1.0f;
    const float qa = C.ant > 0.0f ? 0.22f : 0.0f;
    const float qs = C.ov > 0.0f ? 0.70f : 1.0f;
    if (q < qa) { const float x = q / qa; return -C.ant * x * x * (3.0f - 2.0f * x); }
    if (q < qs) return lerpf(-C.ant, 1.0f + C.ov, poseEase((q - qa) / (qs - qa), C.k, C.gamma));
    const float y = (q - qs) / (1.0f - qs);
    if (C.wob > 0.01f) { const float f = (1.0f - y) * (1.0f - y); return 1.0f + C.ov * std::cos(kPI * C.wob * y) * f; }
    return 1.0f + C.ov * 0.5f * (1.0f + std::cos(kPI * y));
}

struct Clock {
    float m = 0;            // event fraction 0..1
    float e = 0, es = 0;    // raw and clamped shape weight
    float H = 0;            // heat level 0..1
    float flash = 0;        // 0..1
    float mf = 0.5f;        // m at the swap (shape half way)
    float speed = 0;        // |de/dm| / (1/move), ~1 = average move speed
    float sizeK = 1.0f;     // anticipation shrink / overshoot pop
    bool  idle = false;     // nothing happening: copy A (or B)
    bool  showB = false;    // idle at the end: show B
    bool  swapAB = false;   // return leg of a ping-pong
    float tFx = 0;          // seconds, held to the drawing rate, for continuous FX
    int   drawing = 0;      // held drawing index (boil)
    float eventSec = 1.6f;
    float tEvent = 0;       // seconds since the event began (held)
};

inline int heldFor(const Params& P) {
    if (P.heldOn == HD_1) return 1;
    if (P.heldOn == HD_2) return 2;
    if (P.heldOn == HD_3) return 3;
    return isCel(P.style) ? 2 : 1;
}

inline void curveAt(const Curve& C, float m, float& e, float& es) {
    const float q = (m - C.c) / C.move();
    e = shapeCurve(C, q);
    es = saturate(e);
}

inline Clock makeClock(const Params& P) {
    Clock K;
    const Curve C = makeCurve(P);
    const float fps = P.fps > 1.0f ? P.fps : 24.0f;
    const int held = heldFor(P);
    // held time: drawings change every `held` frames at 24 fps (anime timing),
    // and never faster than the comp
    const float step = (held <= 1) ? (1.0f / fps) : (float)held / 24.0f;
    const double tq = (held <= 1) ? P.t : std::floor(P.t / step + 1e-4) * step;
    K.drawing = (int)std::floor(P.t / step + 1e-4);
    K.tFx = (float)tq;
    K.eventSec = std::max(0.05f, P.duration);
    const float hA = std::max(0.0f, P.holdA) / fps, hB = std::max(0.0f, P.holdB) / fps;
    const float D = K.eventSec;

    float m = 0.0f;
    if (P.play == PL_PROGRESS) {
        m = saturate(P.progress);
        K.tEvent = m * D;
        if (m <= 0.0f) K.idle = true;
        if (m >= 1.0f) { K.idle = true; K.showB = true; }
    } else {
        double local = tq - P.start;
        if (P.play == PL_AUTO) {
            local -= hA;
            if (local < 0.0) { K.idle = true; }
            else if (local >= D) { K.idle = true; K.showB = true; m = 1.0f; }
            else m = (float)(local / D);
        } else {
            const double per = (P.play == PL_PINGPONG) ? 2.0 * (hA + D + hB) : (hA + D + hB);
            double ph = std::fmod(local, per); if (ph < 0) ph += per;
            if (ph < hA) K.idle = true;
            else if (ph < hA + D) m = (float)((ph - hA) / D);
            else if (ph < hA + D + hB) { K.idle = true; K.showB = true; m = 1.0f; }
            else if (P.play == PL_PINGPONG) {
                const double q = ph - (hA + D + hB);
                K.swapAB = true;
                if (q < hA) { K.idle = true; }                       // hold on B (now the source)
                else if (q < hA + D) m = (float)((q - hA) / D);
                else { K.idle = true; K.showB = true; m = 1.0f; }    // back on A
            }
        }
        K.tEvent = std::max(0.0f, m) * D;
    }
    K.m = m;
    if (K.idle) { K.e = K.es = K.showB ? 1.0f : 0.0f; return K; }

    curveAt(C, m, K.e, K.es);
    // the swap: first point where the shape reaches half way
    {
        float lo = C.c, hi = C.c + C.move();
        for (int i = 0; i <= 64; ++i) {
            const float mm = C.c + C.move() * (float)i / 64.0f;
            float e, es; curveAt(C, mm, e, es);
            if (e >= 0.5f) { hi = mm; break; }
            lo = mm;
        }
        K.mf = 0.5f * (lo + hi);
    }
    // heat: rises through the charge, holds through the move, falls in the cool
    const float mvEnd = C.c + C.move();
    if (m < C.c) K.H = std::pow(saturate(m / std::max(1e-3f, C.c)), 1.35f);
    else if (m <= mvEnd) K.H = 1.0f;
    else K.H = std::pow(1.0f - saturate((m - mvEnd) / std::max(1e-3f, C.cl)), 1.15f);
    if (C.c <= 1e-3f && m < mvEnd) K.H = std::max(K.H, sstep(0.0f, 0.04f, m));
    K.flash = bell(m, K.mf, std::max(0.035f, C.move() * 0.28f));
    {
        const float d = 0.004f;
        float e0, e1, s0, s1; curveAt(C, m - d, e0, s0); curveAt(C, m + d, e1, s1);
        K.speed = std::fabs(e1 - e0) / (2.0f * d) * C.move();
    }
    K.sizeK = 1.0f + (K.e - K.es) * 1.6f;      // anticipation shrinks A, overshoot pops B
    return K;
}

/* ================================================================ shapes */
// A measured image and where it sits on the canvas. shape = piv + R(-rot) * (canvas - cpiv) / scale
struct Shape {
    SwShape S;
    const SwView* view = nullptr;
    bool  synth = false;            // energy orb: no pixels, palette colour
    RGB   synthCol;
    float pivX = 0, pivY = 0, cpX = 0, cpY = 0;
    float cr = 1, sr = 0, scale = 1;
    bool  flipX = false;
    float ccx = 0, ccy = 0, crad = 1;   // canvas centroid and RMS radius
    float maxDepth = 1;                  // canvas px
    float bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;   // canvas bbox (approx, rotated corners)
    float reach = 1;                     // centroid to farthest bbox corner, canvas px

    void toShape(float x, float y, float& sx, float& sy) const {
        float dx = (x - cpX) / scale, dy = (y - cpY) / scale;
        const float rx = cr * dx + sr * dy, ry = -sr * dx + cr * dy;
        sx = pivX + (flipX ? -rx : rx); sy = pivY + ry;
    }
    void toCanvas(float sx, float sy, float& x, float& y) const {
        float rx = sx - pivX; const float ry = sy - pivY;
        if (flipX) rx = -rx;
        const float dx = cr * rx - sr * ry, dy = sr * rx + cr * ry;
        x = cpX + dx * scale; y = cpY + dy * scale;
    }
    float sdf(float x, float y) const {        // canvas px
        float sx, sy; toShape(x, y, sx, sy);
        return ztsil::detail::swSample(S.sdf, sx, sy) * scale;
    }
    // premultiplied colour + alpha at a canvas point, 0..1
    void colour(float x, float y, float o[4]) const {
        float sx, sy; toShape(x, y, sx, sy);
        if (synth) {
            const float a = saturate(0.5f - ztsil::detail::swSample(S.sdf, sx, sy));
            o[0] = synthCol.r * a; o[1] = synthCol.g * a; o[2] = synthCol.b * a; o[3] = a; return;
        }
        o[0] = o[1] = o[2] = o[3] = 0.0f;
        if (!view || !view->valid()) return;
        const float fx = sx - 0.5f + 0.5f, fy = sy;   // pixel centres at integers
        const int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
        const float ux = fx - x0, uy = fy - y0;
        for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
            const int px = x0 + i, py = y0 + j;
            if (px < 0 || py < 0 || px >= view->w || py >= view->h) continue;
            const float w = (i ? ux : 1 - ux) * (j ? uy : 1 - uy);
            float c[4]; view->get(px, py, c);
            if (S.keyed) c[3] = S.alpha.at(std::min(px, S.alpha.w - 1), std::min(py, S.alpha.h - 1));
            o[0] += c[0] * c[3] * w; o[1] += c[1] * c[3] * w; o[2] += c[2] * c[3] * w; o[3] += c[3] * w;
        }
    }
    float alphaAt(float x, float y) const {     // the measured (hole-filled) alpha
        float sx, sy; toShape(x, y, sx, sy);
        const int ix = (int)std::lround(sx), iy = (int)std::lround(sy);
        if (ix < 0 || iy < 0 || ix >= S.alpha.w || iy >= S.alpha.h) return 0.0f;
        return S.alpha.at(ix, iy);
    }
};

inline void finishShape(Shape& s) {
    float mn = 0.0f;
    for (float v : s.S.sdf.v) mn = std::min(mn, v);
    s.maxDepth = std::max(1.0f, -mn * s.scale);
    s.toCanvas(s.S.cx, s.S.cy, s.ccx, s.ccy);
    s.crad = std::max(2.0f, s.S.r * s.scale);
    float xs[4], ys[4];
    s.toCanvas(s.S.bx0, s.S.by0, xs[0], ys[0]); s.toCanvas(s.S.bx1, s.S.by0, xs[1], ys[1]);
    s.toCanvas(s.S.bx0, s.S.by1, xs[2], ys[2]); s.toCanvas(s.S.bx1, s.S.by1, xs[3], ys[3]);
    s.bx0 = std::min({xs[0], xs[1], xs[2], xs[3]}); s.bx1 = std::max({xs[0], xs[1], xs[2], xs[3]});
    s.by0 = std::min({ys[0], ys[1], ys[2], ys[3]}); s.by1 = std::max({ys[0], ys[1], ys[2], ys[3]});
    s.reach = 1.0f;
    for (int i = 0; i < 4; ++i) s.reach = std::max(s.reach, std::hypot(xs[i] - s.ccx, ys[i] - s.ccy));
}

inline void measureView(const SwView& v, Shape& s, float ds) {
    ztsil::swMeasure(v, 0, 0, v.w, v.h, s.S);
    ztsil::swBuildSdf(s.S, false, 0.0f, ds);
    s.view = &v;
}


/* ============================================================ morph field */
// Where the morph is at one moment: shared centre and size, spin, how round.
struct MX {
    float e = 0;                    // shape weight 0..1
    float cx = 0, cy = 0, r = 1;    // shared centre and size
    float ca = 1, sa = 0;           // spin
    float roundW = 0, coreK = 0.9f, unionW = 0;
    float depthRef = 1;             // deepest inside distance at this moment, canvas px
    int   only = -1;                // -1 morph, 0 = A alone, 1 = B alone (Cyber, Ash)
};

inline MX makeMX(const Shape& A, const Shape& B, const Params& P, float e, float es, float sizeK) {
    MX X;
    X.e = es;
    X.cx = lerpf(A.ccx, B.ccx, es);
    X.cy = lerpf(A.ccy, B.ccy, es);
    const float b = 4.0f * es * (1.0f - es);
    X.r = std::max(2.0f, lerpf(A.crad, B.crad, es)) * sizeK * (1.0f + P.pop * b * b);
    const float th = 2.0f * kPI * P.spinTurns * poseEase(es, 2.0f, 1.0f);
    X.ca = std::cos(th); X.sa = std::sin(th);
    X.roundW = saturate(P.coreRound) * std::pow(b, 1.5f);
    X.unionW = 0.45f * b;
    const float dr = lerpf(A.maxDepth / A.crad, B.maxDepth / B.crad, es) * X.r;
    X.depthRef = std::max(2.0f, lerpf(dr, X.r * X.coreK, X.roundW));
    (void)e;
    return X;
}
// One image alone at its own place (Cyber, Ash), shrunk/popped by the curve.
inline MX makeSingle(const Shape& S, int which, float sizeK) {
    MX X;
    X.e = (float)which; X.only = which;
    X.cx = S.ccx; X.cy = S.ccy; X.r = S.crad * sizeK;
    X.depthRef = std::max(2.0f, S.maxDepth * sizeK);
    return X;
}

// Signed distance (canvas px, negative inside) of the morph at (x, y). pa / pb
// receive the canvas points where A's and B's pixels are read for this pixel.
inline float fieldAt(const Shape& A, const Shape& B, const MX& X, float x, float y,
                     float* pa = nullptr, float* pb = nullptr) {
    const float px = x - X.cx, py = y - X.cy;
    const float ux = X.ca * px + X.sa * py, uy = -X.sa * px + X.ca * py;
    if (X.only == 0 || X.only == 1) {
        const Shape& S = X.only == 0 ? A : B;
        const float k = S.crad / X.r;
        const float sx = S.ccx + ux * k, sy = S.ccy + uy * k;
        if (pa) { pa[0] = sx; pa[1] = sy; }
        if (pb) { pb[0] = sx; pb[1] = sy; }
        return S.sdf(sx, sy) / k;
    }
    float dA = 0.0f, dB = 0.0f;
    const bool needA = X.e < 1.0f, needB = X.e > 0.0f;
    if (needA) {
        const float k = A.crad / X.r;
        const float ax = A.ccx + ux * k, ay = A.ccy + uy * k;
        dA = A.sdf(ax, ay) / k;
        if (pa) { pa[0] = ax; pa[1] = ay; }
    }
    if (needB) {
        const float k = B.crad / X.r;
        const float bx = B.ccx + ux * k, by = B.ccy + uy * k;
        dB = B.sdf(bx, by) / k;
        if (pb) { pb[0] = bx; pb[1] = by; }
    }
    float d = needA ? (needB ? dA + (dB - dA) * X.e : dA) : dB;
    if (needA && needB && X.unionW > 0.0f) d += (std::min(dA, dB) - d) * X.unionW;
    if (X.roundW > 0.0f) {
        const float dc = std::sqrt(ux * ux + uy * uy) - X.r * X.coreK;
        d = lerpf(d, dc, X.roundW);
    }
    return d;
}

inline void fieldGrad(const Shape& A, const Shape& B, const MX& X, float x, float y, float& gx, float& gy) {
    const float h = 1.5f;
    gx = fieldAt(A, B, X, x + h, y) - fieldAt(A, B, X, x - h, y);
    gy = fieldAt(A, B, X, x, y + h) - fieldAt(A, B, X, x, y - h);
    const float l = std::sqrt(gx * gx + gy * gy);
    if (l > 1e-5f) { gx /= l; gy /= l; } else { gx = 0; gy = -1; }
}

/* ================================================================ films */
// Card content is painted into float films, resolved once at the end.
// c = premultiplied reflected/painted colour + cover (0..1), e = emitted light
// (1 = white paper, unbounded).
struct Film {
    int w = 0, h = 0;
    std::vector<float> c, e;
    void reset(int W, int H) { w = W; h = H; c.assign((size_t)W * H * 4, 0.0f); e.assign((size_t)W * H * 3, 0.0f); }
    inline bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    inline float* C(int x, int y) { return &c[((size_t)y * w + x) * 4]; }
    inline float* E(int x, int y) { return &e[((size_t)y * w + x) * 3]; }
    inline void over(int x, int y, float r, float g, float b, float a) {
        if (a <= 0.0f || !in(x, y)) return;
        a = std::min(a, 1.0f);
        float* p = C(x, y); const float k = 1.0f - a;
        p[0] = r * a + p[0] * k; p[1] = g * a + p[1] * k; p[2] = b * a + p[2] * k; p[3] = a + p[3] * k;
    }
    inline void add(int x, int y, float r, float g, float b) {
        if (!in(x, y)) return;
        float* p = E(x, y); p[0] += r; p[1] += g; p[2] += b;
    }
};

// Stroke accumulator: per-pixel MAX coverage of one object, resolved once, so
// joints of a polyline never double up (house gotcha #17).
struct Acc {
    int w = 0, h = 0;
    std::vector<float> a, u;
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
    void init(int W, int H) { w = W; h = H; a.assign((size_t)W * H, 0.0f); u.assign((size_t)W * H, 0.0f); x0 = W; y0 = H; x1 = y1 = -1; }
    void seg(float ax, float ay, float bx, float by, float ra, float rb, float ua, float ub) {
        const float rm = std::max(ra, rb) + 1.5f;
        const int bx0 = std::max(0, (int)std::floor(std::min(ax, bx) - rm)), bx1 = std::min(w - 1, (int)std::ceil(std::max(ax, bx) + rm));
        const int by0 = std::max(0, (int)std::floor(std::min(ay, by) - rm)), by1 = std::min(h - 1, (int)std::ceil(std::max(ay, by) + rm));
        if (bx0 > bx1 || by0 > by1) return;
        const float vx = bx - ax, vy = by - ay, L2 = std::max(1e-6f, vx * vx + vy * vy);
        for (int y = by0; y <= by1; ++y) {
            float* ar = &a[(size_t)y * w]; float* urow = &u[(size_t)y * w];
            for (int x = bx0; x <= bx1; ++x) {
                const float t = saturate(((x - ax) * vx + (y - ay) * vy) / L2);
                const float dx = x - (ax + vx * t), dy = y - (ay + vy * t);
                const float r = lerpf(ra, rb, t);
                const float cv = saturate(r - std::sqrt(dx * dx + dy * dy) + 0.5f);
                if (cv > ar[x]) { ar[x] = cv; urow[x] = lerpf(ua, ub, t); }
            }
        }
        x0 = std::min(x0, bx0); x1 = std::max(x1, bx1); y0 = std::min(y0, by0); y1 = std::max(y1, by1);
    }
    void poly(const std::vector<float>& xy, const std::vector<float>& rad, float u0, float u1) {
        const int n = (int)rad.size();
        for (int i = 0; i + 1 < n; ++i)
            seg(xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], rad[i], rad[i + 1],
                lerpf(u0, u1, (float)i / (n - 1)), lerpf(u0, u1, (float)(i + 1) / (n - 1)));
    }
    template <class F> void resolve(F fn) {
        for (int y = y0; y <= y1; ++y) {
            float* ar = &a[(size_t)y * w]; float* urow = &u[(size_t)y * w];
            for (int x = x0; x <= x1; ++x) if (ar[x] > 0.0f) { fn(x, y, ar[x], urow[x]); ar[x] = 0.0f; urow[x] = 0.0f; }
        }
        x0 = w; y0 = h; x1 = y1 = -1;
    }
};

/* ============================================================ particles */
struct Part {
    float x = 0, y = 0, z = 0;      // card space + depth offset
    float vx = 0, vy = 0;           // px/s (streak direction)
    float size = 2;
    float a = 1;
    RGB   col;                      // emitted (glow) or painted colour
    float emit = 1;                 // HDR multiplier for emitted particles
    int   shape = PSH_DOT, blend = PB_ADD;
    float rot = 0, trail = 1;
};

/* ================================================================ context */
struct Ctx {
    const Params& P;
    Pal pal;
    Clock K;
    Curve C;
    const Shape* A = nullptr;
    const Shape* B = nullptr;
    MX X;                    // the morph now
    MX Xa, Xb;               // single images (Cyber, Ash)
    int W = 0, H = 0;
    float px = 1;
    uint32_t seed = 1;
    bool cel = false, wantBody = true, wantFx = true, matte = false;
    Film F;
    Plane cov;               // body coverage (arcs pass behind it)
    Acc acc;
    int rx0 = 0, ry0 = 0, rx1 = -1, ry1 = -1;    // working region
    float rMax = 1;          // largest radius involved
    std::vector<Part> parts;
    bool impactNow = false;
    Ctx(const Params& p) : P(p) {}
};

inline MX mxAtM(const Ctx& c, float m) {
    float e, es; curveAt(c.C, m, e, es);
    const float sizeK = 1.0f + (e - es) * 1.6f;
    return makeMX(*c.A, *c.B, c.P, e, es, sizeK);
}

/* ======================================================= body: SDF styles */
inline void bodySdf(Ctx& c) {
    const Params& P = c.P;
    const Shape& A = *c.A; const Shape& B = *c.B;
    const MX X = c.X;
    const Clock& K = c.K;
    const Pal& pal = c.pal;
    const int st = P.style;
    const float r = X.r;
    const float Hh = K.H;
    // smear: union with the shape a little earlier in the move, on the fast drawings
    std::vector<MX> echoes;
    if (P.smear > 0.0f && K.speed > 1.2f && K.es > 0.02f && K.es < 0.98f) {
        const int n = 3;
        for (int i = 1; i <= n; ++i) {
            const float mm = K.m - (0.025f * P.smear * c.C.move()) * (float)i;
            echoes.push_back(mxAtM(c, mm));
        }
    }
    const float edgeAmt = 0.05f * r * Hh * P.edgeBreak * (st == ST_FLAME ? 1.6f : st == ST_LIGHTNING ? 1.1f : isCel(st) ? 0.0f : 0.8f);
    const float boilAmt = isCel(st) ? (1.2f * c.px + 0.012f * r) * P.boil * (0.4f + 0.6f * Hh) : 0.0f;
    const float nsc = 1.0f / std::max(4.0f, 0.22f * r);
    const float tf = K.tFx * P.fxSpeed;
    const uint32_t sd = c.seed;
    const uint32_t drawSeed = sd + (uint32_t)K.drawing * 7919u;
    const float flick = (st == ST_LIGHTNING || st == ST_CEL_LIGHTNING) ? 0.75f + 0.5f * h01((uint32_t)K.drawing, sd + 5u) : 1.0f;
    const float rimW = std::max(0.25f * c.px, std::max(2.0f * c.px, 0.07f * r) * P.glow);   // Glow 0 must not divide by 0 (NaN blooms over the frame)
    const float reach = rimW * 5.0f + 4.0f;
    const float wB = sstep(0.38f, 0.62f, K.es);
    const RGB fill = mixc(pal.hot, rgb(1, 1, 1), 0.4f);
    const float I = P.intensity;
    double coverSum = 0.0;
    std::vector<double> rowSum((size_t)std::max(0, c.ry1 - c.ry0 + 1), 0.0);

    wmParallel(c.ry1 - c.ry0 + 1, [&](int ya, int yb) {
        for (int yy = ya; yy < yb; ++yy) {
            const int y = c.ry0 + yy;
            float* covRow = c.cov.row(y);
            double rs = 0.0;
            for (int x = c.rx0; x <= c.rx1; ++x) {
                float fx = (float)x, fy = (float)y;
                float pa[2] = { fx, fy }, pb[2] = { fx, fy };
                float d = fieldAt(A, B, X, fx, fy, pa, pb);
                if (d > reach + edgeAmt + boilAmt + 2.0f && echoes.empty()) continue;
                if (edgeAmt > 0.0f) {
                    const float yy2 = (st == ST_FLAME) ? fy * nsc + tf * 1.8f : fy * nsc;
                    d += edgeAmt * (fbm2(fx * nsc, yy2, sd + 11u) - 0.5f) * 2.0f;
                }
                if (boilAmt > 0.0f) d += boilAmt * (vnoise2(fx * nsc * 1.7f, fy * nsc * 1.7f, drawSeed) - 0.5f) * 2.0f;
                bool smeared = false;
                for (const MX& Xe : echoes) {
                    const float de = fieldAt(A, B, Xe, fx, fy);
                    if (de < d) { d = de; smeared = true; }
                }
                const float cv = aaf(d);
                if (cv > 0.0f) {
                    covRow[x] = cv; rs += cv;
                    if (c.matte) { c.F.over(x, y, 1, 1, 1, cv); continue; }
                    // the artwork, carried by the warp
                    float ca[4] = {0, 0, 0, 0}, cb[4] = {0, 0, 0, 0};
                    if (wB < 1.0f) A.colour(pa[0], pa[1], ca);
                    if (wB > 0.0f) B.colour(pb[0], pb[1], cb);
                    float col[4];
                    for (int k = 0; k < 4; ++k) col[k] = ca[k] * (1.0f - wB) + cb[k] * wB;
                    // where neither image has pixels (between the shapes) the core colour fills in
                    const float miss = 1.0f - saturate(col[3]);
                    float R = col[0] + fill.r * miss, G = col[1] + fill.g * miss, Bc = col[2] + fill.b * miss;
                    if (smeared) { R = lerpf(R, fill.r, 0.6f); G = lerpf(G, fill.g, 0.6f); Bc = lerpf(Bc, fill.b, 0.6f); }
                    const float depthN = saturate(-d / (0.85f * X.depthRef));
                    float heat = sstep(0.0f, 1.0f, 2.0f * Hh - depthN);
                    if (smeared) heat = std::max(heat, 0.8f * Hh);
                    float er = 0, eg = 0, eb = 0;
                    if (!isCel(st)) {
                        const float veins = fbm2(fx * nsc * 2.2f, fy * nsc * 2.2f + tf * 0.7f, sd + 23u);
                        float hv = saturate(heat * (0.8f + 0.45f * veins));
                        RGB ecol;
                        if (st == ST_FLAME) {
                            float bb[3]; photo::blackbody(950.0f + 1700.0f * std::pow(hv, 1.15f), bb);     // tops out orange-yellow, not white
                            ecol = rgb(bb[0], bb[1], bb[2]);
                            const float charK = (1.0f - 0.55f * Hh * (1.0f - hv)) * (1.0f - 0.85f * hv);   // burning material: emission replaces albedo
                            R *= charK; G *= charK * 0.92f; Bc *= charK * 0.85f;
                        } else {
                            ecol = mixc(pal.glow, pal.hot, saturate(hv * 1.25f));
                            // the cold artwork picks up the energy's tint as it charges
                            const float tint = 0.35f * Hh * (1.0f - hv);
                            const float l = 0.3f * R + 0.59f * G + 0.11f * Bc;
                            R = lerpf(R, l * pal.glow.r * 1.5f, tint); G = lerpf(G, l * pal.glow.g * 1.5f, tint); Bc = lerpf(Bc, l * pal.glow.b * 1.5f, tint);
                        }
                        const float Ie = I * hv * (0.35f + 5.0f * std::pow(hv, 1.6f)) * flick * (st == ST_FLAME ? 0.14f : 1.0f);   // fire stays orange through bloom + spill
                        er = ecol.r * Ie; eg = ecol.g * Ie; eb = ecol.b * Ie;
                        if (st == ST_LIGHTNING) {
                            const float rn = rnoise(fx * nsc * 1.6f, fy * nsc * 1.6f, drawSeed + 31u);
                            const float line = sstep(0.80f, 0.95f, rn) * Hh * flick;
                            er += pal.hot.r * line * 3.0f * I; eg += pal.hot.g * line * 3.0f * I; eb += pal.hot.b * line * 3.0f * I;
                        }
                        // inner edge light
                        const float inner = std::exp(-std::max(0.0f, -d) / (1.5f * c.px + 0.015f * r)) * Hh * P.glow;
                        er += pal.glow.r * inner * 1.2f * I; eg += pal.glow.g * inner * 1.2f * I; eb += pal.glow.b * inner * 1.2f * I;
                        if (c.wantBody) c.F.over(x, y, R, G, Bc, cv);
                        else c.F.over(x, y, 0, 0, 0, cv * 0.0f);
                        c.F.add(x, y, er * cv, eg * cv, eb * cv);
                    } else {
                        // 2D: the drawing goes flat white from the edge in, one hard band of colour ahead of it
                        const float hb = heat + 0.10f * (vnoise2(fx * nsc * 3.0f, fy * nsc * 3.0f, drawSeed + 3u) - 0.5f);
                        RGB band = (st == ST_CEL_FLAME) ? rgb(1.0f, 0.62f, 0.18f) : pal.accent;
                        RGB top = (st == ST_CEL_FLAME) ? rgb(1.0f, 0.97f, 0.80f) : rgb(1.0f, 1.0f, 1.0f);
                        const float kTop = sstep(0.52f, 0.56f, hb), kBand = sstep(0.24f, 0.28f, hb);
                        float r2 = lerpf(R, band.r, kBand), g2 = lerpf(G, band.g, kBand), b2 = lerpf(Bc, band.b, kBand);
                        r2 = lerpf(r2, top.r, kTop); g2 = lerpf(g2, top.g, kTop); b2 = lerpf(b2, top.b, kTop);
                        if (!c.wantBody) { r2 = top.r; g2 = top.g; b2 = top.b; }
                        c.F.over(x, y, r2, g2, b2, c.wantBody ? cv : cv * kBand);
                        c.F.add(x, y, pal.glow.r * kBand * 0.25f * cv, pal.glow.g * kBand * 0.25f * cv, pal.glow.b * kBand * 0.25f * cv);
                    }
                }
                // outside: the rim glow (real) or flat glow bands (2D)
                if (d > -1.0f && Hh > 0.0f && !c.matte && c.wantFx) {
                    const float dd = std::max(0.0f, d);
                    if (!isCel(st)) {
                        RGB gc = pal.glow;
                        if (st == ST_FLAME) { float bb[3]; photo::blackbody(1500.0f, bb); gc = rgb(bb[0], bb[1], bb[2]); }
                        const float g = std::exp(-dd / rimW) * Hh * P.glow * I * 0.9f * flick * (1.0f - cv * 0.5f);
                        c.F.add(x, y, gc.r * g, gc.g * g, gc.b * g);
                    } else if (d > 0.0f) {
                        const int nb = std::max(1, std::min(3, P.celBands));
                        const float bw = (3.0f * c.px + 0.045f * r) * P.glow * (0.6f + 0.4f * Hh);
                        float a = 0.0f; RGB bc = pal.glow;
                        for (int b = 0; b < nb; ++b) {
                            const float edge = bw * (float)(b + 1);
                            const float inside = aaf(d - edge);
                            if (inside > 0.0f) {
                                const float lv = 1.0f - (float)b / (float)nb;
                                a = std::max(a, inside * (0.55f + 0.4f * lv) * Hh);
                                if (b == 0) bc = mixc(pal.accent, rgb(1, 1, 1), 0.5f);
                                else if (b == 1) bc = (st == ST_CEL_FLAME) ? rgb(1.0f, 0.55f, 0.12f) : pal.accent;
                                else bc = pal.glow;
                                break;
                            }
                        }
                        if (a > 0.0f) { c.F.over(x, y, bc.r, bc.g, bc.b, a * (1.0f - cv)); c.F.add(x, y, pal.glow.r * a * 0.15f, pal.glow.g * a * 0.15f, pal.glow.b * a * 0.15f); }
                    }
                }
            }
            rowSum[(size_t)yy] = rs;
        }
    });
    for (double v : rowSum) coverSum += v;
    (void)coverSum;
}

/* ===================================================== body: Cyber rebuild */
// Not an SDF blend: the picture is rebuilt cell by cell. A scan sweeps down the
// shape; every cell flips from A to B as it passes, glowing as a solid block
// for the few frames it is switching. Holo scanlines, contour lines and an RGB
// split ride on top while hot; horizontal glitch slices tear the frame.
inline void bodyCyber(Ctx& c) {
    const Params& P = c.P; const Shape& A = *c.A; const Shape& B = *c.B;
    const Clock& K = c.K; const Pal& pal = c.pal;
    const float r = std::max(A.crad, B.crad);
    const float cs = std::max(3.0f, (7.0f * c.px + 0.035f * r) * P.fxSize);
    const float top = std::min(A.by0, B.by0), bot = std::max(A.by1, B.by1);
    const float sweep = 0.55f * c.C.move(), win = 0.05f;
    const float act = sstep(0.0f, 0.15f, K.H) * (1.0f - sstep(0.85f, 1.0f, std::fabs(K.m - K.mf) / std::max(0.05f, sweep)));
    const uint32_t sd = c.seed, dseed = sd + (uint32_t)K.drawing * 104729u;
    const float sliceH = cs * 2.0f;
    const float scanP = std::max(2.0f, 3.0f * c.px);
    const float iso = std::max(4.0f, 7.0f * c.px);
    const float co = 2.5f * c.px * K.H * P.fxAmount;
    const float I = P.intensity;
    wmParallel(c.ry1 - c.ry0 + 1, [&](int ya, int yb) {
        for (int yy = ya; yy < yb; ++yy) {
            const int y = c.ry0 + yy;
            float* covRow = c.cov.row(y);
            const int slice = (int)std::floor(y / sliceH);
            float off = 0.0f;
            if (h01((uint32_t)slice, dseed) > 0.78f) off = hs((uint32_t)slice * 7u, dseed + 1u) * cs * 5.0f * act * P.fxAmount;
            for (int x = c.rx0; x <= c.rx1; ++x) {
                const float fx = (float)x + off, fy = (float)y;
                const float ix = std::floor(fx / cs), iy = std::floor(fy / cs);
                const float ccx = (ix + 0.5f) * cs, ccy = (iy + 0.5f) * cs;
                const float yN = saturate((ccy - top) / std::max(1.0f, bot - top));
                const uint32_t cell = (uint32_t)((int)ix * 73856093) ^ (uint32_t)((int)iy * 19349663);
                const float thr = K.mf + (yN - 0.5f) * sweep + (h01(cell, sd + 9u) - 0.5f) * 0.08f;
                const float s = (K.m - thr) / win;          // <-1 A, >1 B
                float pa[2], pb[2];
                const float dA = fieldAt(A, B, c.Xa, fx, fy, pa, nullptr);
                const float dB = fieldAt(A, B, c.Xb, fx, fy, nullptr, pb);
                float cv = 0.0f, col[4] = {0, 0, 0, 0}, d = 1e9f;
                float e3[3] = {0, 0, 0};
                if (s < -1.0f || s > 1.0f) {
                    const bool isB = s > 1.0f;
                    d = isB ? dB : dA;
                    cv = aaf(d);
                    if (cv > 0.0f) {
                        const Shape& S = isB ? B : A;
                        const float* p = isB ? pb : pa;
                        S.colour(p[0], p[1], col);
                        if (co > 0.05f) {    // RGB split
                            float cl[4], cr[4]; S.colour(p[0] - co, p[1], cl); S.colour(p[0] + co, p[1], cr);
                            col[0] = cl[0]; col[2] = cr[2];
                        }
                        const float hh = K.H;
                        const float l = 0.3f * col[0] + 0.59f * col[1] + 0.11f * col[2];
                        const float tint = 0.75f * hh;
                        col[0] = lerpf(col[0], l * pal.glow.r * 1.3f, tint);
                        col[1] = lerpf(col[1], l * pal.glow.g * 1.3f, tint);
                        col[2] = lerpf(col[2], l * pal.glow.b * 1.3f, tint);
                        const float scan = 0.5f + 0.5f * std::sin(fy * 2.0f * kPI / scanP + K.tFx * 9.0f);
                        const float lines = sstep(0.42f, 0.5f, std::fabs(fractf(-d / iso) - 0.5f)) * sstep(0.0f, 2.0f, -d);
                        const float ee = hh * I * (0.25f + 0.55f * scan + 1.1f * lines + 1.6f * std::exp(-std::fabs(d) / (1.5f * c.px)));
                        e3[0] = pal.glow.r * ee; e3[1] = pal.glow.g * ee; e3[2] = pal.glow.b * ee;
                        const float miss = 1.0f - saturate(col[3]);
                        col[0] += pal.glow.r * 0.4f * miss; col[1] += pal.glow.g * 0.4f * miss; col[2] += pal.glow.b * 0.4f * miss;
                    }
                } else {
                    // switching: a solid lit block where either shape owns the cell
                    const float dAc = fieldAt(A, B, c.Xa, ccx, ccy), dBc = fieldAt(A, B, c.Xb, ccx, ccy);
                    if (std::min(dAc, dBc) < 0.0f) {
                        const float gx = std::fabs(fx - ccx), gy = std::fabs(fy - ccy);
                        const float border = sstep(cs * 0.5f - 1.2f * c.px, cs * 0.5f - 0.3f * c.px, std::max(gx, gy));
                        cv = 1.0f; d = std::min(dAc, dBc);
                        const float pulse = 1.0f - std::fabs(s);
                        const float lit = (0.6f + 1.8f * pulse) * (0.7f + 0.6f * h01(cell, dseed + 4u)) * I;
                        col[0] = pal.glow.r * 0.25f; col[1] = pal.glow.g * 0.25f; col[2] = pal.glow.b * 0.25f; col[3] = 1.0f;
                        const float k = lit * (1.0f - 0.8f * border);
                        RGB ec = mixc(pal.glow, pal.hot, pulse);
                        e3[0] = ec.r * k; e3[1] = ec.g * k; e3[2] = ec.b * k;
                    }
                }
                if (cv > 0.0f) {
                    covRow[x] = cv;
                    if (c.matte) { c.F.over(x, y, 1, 1, 1, cv); continue; }
                    if (c.wantBody) c.F.over(x, y, col[0], col[1], col[2], cv);
                    c.F.add(x, y, e3[0] * cv, e3[1] * cv, e3[2] * cv);
                }
                // outer glow while hot
                if (!c.matte && c.wantFx && K.H > 0.0f) {
                    const float dd = std::max(0.0f, std::min(dA, dB));
                    const float g = std::exp(-dd / (0.05f * r * P.glow + 1.0f)) * K.H * P.glow * 0.6f * I * (1.0f - cv * 0.6f);
                    c.F.add(x, y, pal.glow.r * g, pal.glow.g * g, pal.glow.b * g);
                }
            }
        }
    });
}

/* ======================================================= body: Ash dissolve */
// A burns away behind a glowing front that sweeps down-wind; every pixel the
// front passes leaves as a flake (see ashParticles). B reassembles behind a
// second, cooler front a beat later.
struct AshFront { float m0, m1; };
inline float ashThr(const Shape& S, const Params& P, float x, float y, uint32_t sd) {
    const float a = P.streakAngleDeg * kPI / 180.0f;
    const float wx = std::sin(a), wy = -std::cos(a);
    const float proj = ((x - S.ccx) * wx + (y - S.ccy) * wy) / std::max(1.0f, S.reach);
    const float n = fbm2(x / std::max(4.0f, 0.2f * S.crad), y / std::max(4.0f, 0.2f * S.crad), sd + 77u);
    return saturate(0.5f + 0.5f * proj) * 0.72f + n * 0.28f;
}
inline AshFront ashBurnA(const Ctx& c) { return { 0.04f, c.K.mf + 0.06f }; }
inline AshFront ashBuildB(const Ctx& c) { return { c.K.mf - 0.04f, std::min(0.97f, c.K.mf + 0.42f) }; }
inline float ashLevel(const AshFront& f, float m) { return lerpf(-0.12f, 1.12f, saturate((m - f.m0) / std::max(1e-3f, f.m1 - f.m0))); }

inline void bodyAsh(Ctx& c) {
    const Params& P = c.P; const Shape& A = *c.A; const Shape& B = *c.B;
    const Clock& K = c.K; const Pal& pal = c.pal;
    const float burn = ashLevel(ashBurnA(c), K.m), build = ashLevel(ashBuildB(c), K.m);
    const float bandA = 0.05f, bandB = 0.06f;
    const float I = P.intensity;
    wmParallel(c.ry1 - c.ry0 + 1, [&](int ya, int yb) {
        for (int yy = ya; yy < yb; ++yy) {
            const int y = c.ry0 + yy;
            float* covRow = c.cov.row(y);
            for (int x = c.rx0; x <= c.rx1; ++x) {
                const float fx = (float)x, fy = (float)y;
                float pa[2], pb[2];
                const float dA = fieldAt(A, B, c.Xa, fx, fy, pa, nullptr);
                const float dB = fieldAt(A, B, c.Xb, fx, fy, nullptr, pb);
                float covTot = 0.0f;
                // A, burning
                if (dA < 1.0f && burn < 1.1f) {
                    const float thr = ashThr(A, P, pa[0], pa[1], c.seed);
                    const float alive = thr - burn;
                    const float cv = aaf(dA) * sstep(-0.004f, 0.006f, alive);
                    if (cv > 0.0f) {
                        float col[4]; A.colour(pa[0], pa[1], col);
                        const float charK = lerpf(0.25f, 1.0f, sstep(0.0f, 0.16f, alive));
                        if (c.matte) c.F.over(x, y, 1, 1, 1, cv);
                        else {
                            if (c.wantBody) c.F.over(x, y, col[0] * charK, col[1] * charK * 0.95f, col[2] * charK * 0.9f, cv);
                            const float ember = 1.0f - sstep(0.0f, bandA, alive);
                            if (ember > 0.0f && burn > -0.1f) {
                                float bb[3]; photo::blackbody(1100.0f + 2600.0f * ember, bb);
                                const float k = ember * ember * 3.5f * I * cv;
                                c.F.add(x, y, bb[0] * k, bb[1] * k, bb[2] * k);
                            }
                        }
                        covTot = std::max(covTot, cv);
                    }
                }
                // B, assembling
                if (dB < 1.0f && build > -0.12f) {
                    const float thr = ashThr(B, P, pb[0], pb[1], c.seed + 5u);
                    const float vis = build - thr;
                    const float cv = aaf(dB) * sstep(-0.004f, 0.006f, vis);
                    if (cv > 0.0f) {
                        float col[4]; B.colour(pb[0], pb[1], col);
                        if (c.matte) c.F.over(x, y, 1, 1, 1, cv);
                        else {
                            const float hotB = 1.0f - sstep(0.0f, bandB, vis);
                            if (c.wantBody) c.F.over(x, y, col[0], col[1], col[2], cv);
                            if (hotB > 0.0f) {
                                const float k = hotB * 2.4f * I * cv;
                                RGB ec = mixc(pal.accent, rgb(1, 1, 1), hotB);
                                c.F.add(x, y, ec.r * k, ec.g * k, ec.b * k);
                            }
                        }
                        covTot = std::max(covTot, cv);
                    }
                }
                if (covTot > 0.0f) covRow[x] = covTot;
            }
        }
    });
}

/* =========================================================== FX: strokes */
// Resolve the accumulator as emitted light (real) or flat paint (2D).
inline void resolveGlow(Ctx& c, const RGB& col, float I, float taperTail) {
    c.acc.resolve([&](int x, int y, float a, float u) {
        const float t = taperTail > 0.0f ? lerpf(1.0f - taperTail, 1.0f, u) : 1.0f;
        const float k = a * I * t;
        c.F.add(x, y, col.r * k, col.g * k, col.b * k);
    });
}
inline void resolvePaint(Ctx& c, const RGB& col, float alpha, float glow) {
    c.acc.resolve([&](int x, int y, float a, float) {
        c.F.over(x, y, col.r, col.g, col.b, a * alpha);
        if (glow > 0.0f) c.F.add(x, y, col.r * a * glow, col.g * a * glow, col.b * a * glow);
    });
}

// Thin tilted orbit rings round the core (reference: the arcs wrapping the gun).
// The half of each ring behind the body is hidden by it.
inline void fxOrbits(Ctx& c) {
    const Params& P = c.P; const Clock& K = c.K; const MX& X = c.X; const Pal& pal = c.pal;
    const float vis = sstep(0.15f, 0.65f, K.H) * (K.m < K.mf ? 1.0f : 1.0f - sstep(K.mf, std::min(1.0f, K.mf + 0.35f), K.m));
    if (vis <= 0.01f) return;
    const int n = std::max(1, (int)std::lround(4.0f * P.fxAmount));
    const float r = X.r;
    for (int i = 0; i < n; ++i) {
        const uint32_t s = c.seed * 31u + (uint32_t)i * 977u;
        const float rho = r * (1.25f + 0.55f * h01(s, 1u)) * P.fxSize;
        const float tilt = 0.55f + 0.35f * h01(s, 2u);          // ring seen at an angle: minor/major
        const float beta = h01(s, 3u) * kPI;                     // in-plane angle of the major axis
        const float spinRate = (h01(s, 4u) < 0.5f ? -1.0f : 1.0f) * (2.2f + 2.5f * h01(s, 5u)) * P.fxSpeed;
        const float head = h01(s, 6u) * 6.2832f + spinRate * K.tFx;
        const float span = (1.6f + 2.4f * h01(s, 7u)) * (0.4f + 0.6f * sstep(0.1f, 0.6f, K.H));
        const int segs = 72;
        const float cb = std::cos(beta), sb = std::sin(beta);
        std::vector<float> fr, bk;     // front / back runs drawn separately
        std::vector<float> rf, rb;
        auto flush = [&](std::vector<float>& xy, std::vector<float>& rr, bool back) {
            if (rr.size() >= 2) {
                c.acc.poly(xy, rr, 0.0f, 1.0f);
                const float occl = back ? 1.0f : 0.0f;
                c.acc.resolve([&](int x, int y, float a, float u) {
                    float k = a * vis * P.intensity * (0.4f + 0.8f * u) * 1.6f;
                    if (occl > 0.0f) k *= 1.0f - c.cov.at(x, y);
                    RGB col = mixc(pal.glow, pal.hot, 0.55f + 0.45f * u);
                    if (c.cel) { c.F.over(x, y, col.r, col.g, col.b, saturate(a * vis * (u > 0.25f ? 1.0f : u * 4.0f)) * (1.0f - occl * c.cov.at(x, y))); }
                    else c.F.add(x, y, col.r * k, col.g * k, col.b * k);
                });
            }
            xy.clear(); rr.clear();
        };
        bool lastBack = false; bool first = true;
        std::vector<float> xy; std::vector<float> rr;
        for (int k = 0; k <= segs; ++k) {
            const float u = (float)k / segs;                      // 0 tail .. 1 head
            const float th = head - span * (1.0f - u);
            const float ex = rho * std::cos(th), ey = rho * std::sin(th) * tilt;
            const float x = X.cx + ex * cb - ey * sb, y = X.cy + ex * sb + ey * cb;
            const bool back = std::sin(th) < 0.0f;
            if (!first && back != lastBack) {
                xy.push_back(x); xy.push_back(y); rr.push_back(rr.empty() ? 0.3f : rr.back());
                flush(xy, rr, lastBack);
            }
            const float w = (1.0f + 3.6f * u) * c.px * (c.cel ? 1.4f : 1.0f);      // reference arcs ~9 px wide at 1080
            xy.push_back(x); xy.push_back(y); rr.push_back(w);
            lastBack = back; first = false;
        }
        flush(xy, rr, lastBack);
        (void)fr; (void)bk; (void)rf; (void)rb;
    }
}

// Streaks converging on the core (real) / anime speed lines (2D).
inline void fxStreaks(Ctx& c) {
    const Params& P = c.P; const Clock& K = c.K; const MX& X = c.X; const Pal& pal = c.pal;
    const float vis = sstep(0.05f, 0.45f, K.H) * (1.0f - sstep(K.mf + 0.05f, std::min(1.0f, K.mf + 0.3f), K.m) * 0.85f);
    if (vis <= 0.01f) return;
    const int n = std::max(2, (int)std::lround((c.cel ? 26.0f : 44.0f) * P.fxAmount));
    const float r = X.r;
    const float ang = P.streakAngleDeg * kPI / 180.0f;
    const float wx = std::sin(ang), wy = -std::cos(ang);
    for (int i = 0; i < n; ++i) {
        const uint32_t s = c.seed * 131u + (uint32_t)i * 7919u;
        const float life = (0.22f + 0.25f * h01(s, 1u)) / std::max(0.1f, P.fxSpeed);
        const float ph = fractf(K.tFx / life + h01(s, 2u));
        const int gen = (int)std::floor(K.tFx / life + h01(s, 2u));
        const uint32_t g = s + (uint32_t)gen * 4099u;
        // half converge on the core, half stream past along the wind (reference: both)
        const bool conv = h01(g, 3u) < 0.55f;
        float hx, hy, dx, dy;
        const float len = r * (0.25f + 0.55f * h01(g, 4u)) * P.fxSize;
        if (conv) {
            const float th = h01(g, 5u) * 6.2832f;
            const float rad = r * lerpf(3.0f, 0.75f, ph) * P.fxSize;
            dx = -std::cos(th); dy = -std::sin(th);
            hx = X.cx + std::cos(th) * rad; hy = X.cy + std::sin(th) * rad;
        } else {
            const float side = hs(g, 6u) * r * 2.2f * P.fxSize;
            const float along = lerpf(-3.2f, 3.2f, ph) * r * P.fxSize;
            dx = wx; dy = wy;
            hx = X.cx + wx * along - wy * side; hy = X.cy + wy * along + wx * side;
        }
        const float fade = std::sin(kPI * ph) * vis;
        if (fade <= 0.01f) continue;
        const float w = (c.cel ? 2.6f : 2.2f) * c.px * (0.6f + 0.9f * h01(g, 7u));   // reference dashes ~6-8 px at 1080
        c.acc.seg(hx - dx * len, hy - dy * len, hx, hy, 0.25f * w, w, 0.0f, 1.0f);
        if (c.cel) resolvePaint(c, rgb(1, 1, 1), fade, 0.05f);
        else {
            const RGB col = mixc(pal.glow, pal.hot, 0.6f);
            c.acc.resolve([&](int x, int y, float a, float u) {
                const float k = a * fade * P.intensity * 1.4f * u * (1.0f - 0.7f * c.cov.at(x, y));
                c.F.add(x, y, col.r * k, col.g * k, col.b * k);
            });
        }
    }
}

// A HUD ring with ticks and gaps that flashes round the core at the swap.
inline void fxHud(Ctx& c) {
    const Params& P = c.P; const Clock& K = c.K; const MX& X = c.X; const Pal& pal = c.pal;
    if (!P.hudRing) return;
    const float a = bell(K.m, K.mf + 0.05f, 0.14f) * sstep(0.2f, 0.5f, K.H);
    if (a <= 0.02f) return;
    const float grow = sstep(K.mf - 0.2f, K.mf + 0.3f, K.m);
    const float R = X.r * (1.45f + 0.35f * grow) * P.fxSize;
    const float spin = K.tFx * 0.8f * P.fxSpeed;
    const int segs = 180;
    std::vector<float> xy; std::vector<float> rr;
    auto flushRing = [&]() { if (rr.size() >= 2) c.acc.poly(xy, rr, 0, 1); xy.clear(); rr.clear(); };
    for (int k = 0; k <= segs; ++k) {
        const float th = spin + 6.2832f * k / segs;
        const float gap = fractf(th / 6.2832f * 6.0f);
        if (gap > 0.86f) { flushRing(); continue; }
        xy.push_back(X.cx + R * std::cos(th)); xy.push_back(X.cy + R * std::sin(th)); rr.push_back(0.7f * c.px);
    }
    flushRing();
    for (int t = 0; t < 72; ++t) {     // ticks
        const float th = -spin * 0.6f + 6.2832f * t / 72.0f;
        const float L = (t % 6 == 0 ? 0.10f : 0.045f) * R;
        const float r0 = R * 1.06f;
        c.acc.seg(X.cx + r0 * std::cos(th), X.cy + r0 * std::sin(th), X.cx + (r0 + L) * std::cos(th), X.cy + (r0 + L) * std::sin(th), 0.5f * c.px, 0.5f * c.px, 1, 1);
    }
    const float R2 = R * 0.86f;       // inner dashed ring
    for (int k = 0; k < 48; ++k) {
        const float th0 = spin * -1.3f + 6.2832f * k / 48.0f, th1 = th0 + 6.2832f / 48.0f * 0.5f;
        c.acc.seg(X.cx + R2 * std::cos(th0), X.cy + R2 * std::sin(th0), X.cx + R2 * std::cos(th1), X.cy + R2 * std::sin(th1), 0.45f * c.px, 0.45f * c.px, 1, 1);
    }
    if (c.cel) resolvePaint(c, mixc(pal.accent, rgb(1, 1, 1), 0.5f), a, 0.1f);
    else resolveGlow(c, mixc(pal.glow, pal.hot, 0.5f), a * 1.5f * P.intensity, 0.0f);
}

/* ============================================================ FX: lightning */
inline void boltPath(std::vector<float>& out, float ax, float ay, float bx, float by, int levels, float disp, uint32_t s) {
    std::vector<float> pts = { ax, ay, bx, by };
    float d = disp;
    for (int l = 0; l < levels; ++l) {
        std::vector<float> nx;
        const int n = (int)pts.size() / 2;
        for (int i = 0; i + 1 < n; ++i) {
            const float x0 = pts[2 * i], y0 = pts[2 * i + 1], x1 = pts[2 * i + 2], y1 = pts[2 * i + 3];
            const float mx = 0.5f * (x0 + x1), my = 0.5f * (y0 + y1);
            const float sx = -(y1 - y0), sy = x1 - x0;
            const float o = hs(s + (uint32_t)l * 131u, (uint32_t)i * 17u + 3u) * d;
            nx.push_back(x0); nx.push_back(y0);
            nx.push_back(mx + sx * o); nx.push_back(my + sy * o);
        }
        nx.push_back(pts[pts.size() - 2]); nx.push_back(pts.back());
        pts.swap(nx);
        d *= 0.55f;
    }
    out = pts;
}

inline bool edgePoint(Ctx& c, const MX& X, uint32_t s, float& ox, float& oy, float& nx, float& ny);

inline void fxBolts(Ctx& c) {
    const Params& P = c.P; const Clock& K = c.K; const MX& X = c.X; const Pal& pal = c.pal;
    const float act = K.H * (c.cel ? 1.0f : 0.8f + 0.4f * h01((uint32_t)K.drawing, c.seed + 77u));
    if (act <= 0.05f) return;
    const int n = std::max(1, (int)std::lround((c.cel ? 4.0f : 7.0f) * P.fxAmount * (0.5f + 0.5f * K.H + 1.5f * K.flash)));
    const uint32_t dseed = c.seed * 7u + (uint32_t)K.drawing * 2654435761u;
    const float r = X.r;
    for (int i = 0; i < n; ++i) {
        const uint32_t s = dseed + (uint32_t)i * 977u;
        float ax, ay, anx, any;
        if (!edgePoint(c, X, s, ax, ay, anx, any)) continue;
        float bx, by;
        const float kind = h01(s, 1u);
        if (kind < 0.45f) {                          // crawl to another edge point
            float bnx, bny;
            if (!edgePoint(c, X, s + 55u, bx, by, bnx, bny)) continue;
            if (std::hypot(bx - ax, by - ay) > 1.1f * r) { bx = lerpf(ax, bx, 0.5f); by = lerpf(ay, by, 0.5f); }
        } else if (kind < 0.75f || K.flash > 0.4f) { // out from the edge
            const float L = r * (0.35f + 0.8f * h01(s, 2u)) * P.fxSize * (1.0f + K.flash);
            const float th = std::atan2(any, anx) + hs(s, 3u) * 0.7f;
            bx = ax + std::cos(th) * L; by = ay + std::sin(th) * L;
        } else {                                     // to the core
            bx = X.cx + hs(s, 4u) * 0.2f * r; by = X.cy + hs(s, 5u) * 0.2f * r;
        }
        std::vector<float> path;
        boltPath(path, ax, ay, bx, by, c.cel ? 4 : 5, c.cel ? 0.36f : 0.24f, s + 9u);
        const int np = (int)path.size() / 2;
        std::vector<float> rad((size_t)np);
        const float wCore = (c.cel ? 3.2f : 0.9f) * c.px * (0.8f + 0.5f * h01(s, 6u));   // 2D bolts are bold drawn shapes
        for (int k = 0; k < np; ++k) { const float u = (float)k / std::max(1, np - 1); rad[(size_t)k] = wCore * (1.0f - 0.6f * u) + 0.2f; }
        // branches
        std::vector<std::vector<float>> br;
        for (int k = 2; k < np - 2; k += 3) {
            if (h01(s + 3u, (uint32_t)k) > 0.35f) continue;
            const float x0 = path[2 * k], y0 = path[2 * k + 1];
            const float tx = path[2 * k + 2] - x0, ty = path[2 * k + 3] - y0;
            const float th = std::atan2(ty, tx) + hs(s + 5u, (uint32_t)k) * 1.1f;
            const float L = std::hypot(bx - ax, by - ay) * (0.15f + 0.25f * h01(s + 7u, (uint32_t)k));
            std::vector<float> b; boltPath(b, x0, y0, x0 + std::cos(th) * L, y0 + std::sin(th) * L, c.cel ? 2 : 4, 0.28f, s + (uint32_t)k * 31u);
            br.push_back(b);
        }
        const float fade = act * P.intensity;
        if (c.cel) {
            // ink outline, colour band, white core: three flat passes
            auto drawAll = [&](float mul, float add) {
                std::vector<float> rr = rad; for (float& v : rr) v = v * mul + add;
                c.acc.poly(path, rr, 0, 1);
                for (auto& b : br) { const int nb = (int)b.size() / 2; std::vector<float> r2((size_t)nb); for (int k = 0; k < nb; ++k) r2[(size_t)k] = (wCore * 0.6f * (1.0f - (float)k / nb) + 0.2f) * mul + add; c.acc.poly(b, r2, 0, 1); }
            };
            drawAll(2.3f, 3.0f * c.px); resolvePaint(c, pal.ink, std::min(1.0f, act), 0.0f);
            drawAll(2.0f, 1.2f * c.px); resolvePaint(c, pal.glow, std::min(1.0f, act), 0.3f);
            drawAll(1.0f, 0.0f);        resolvePaint(c, rgb(1, 1, 1), std::min(1.0f, act), 0.4f);
        } else {
            std::vector<float> rg = rad; for (float& v : rg) v = v * 5.0f + 2.0f * c.px;
            c.acc.poly(path, rg, 0, 1);
            for (auto& b : br) { const int nb = (int)b.size() / 2; std::vector<float> r2((size_t)nb); for (int k = 0; k < nb; ++k) r2[(size_t)k] = 3.0f * c.px; c.acc.poly(b, r2, 0, 1); }
            resolveGlow(c, pal.glow, fade * 0.35f, 0.0f);
            c.acc.poly(path, rad, 0, 1);
            for (auto& b : br) { const int nb = (int)b.size() / 2; std::vector<float> r2((size_t)nb); for (int k = 0; k < nb; ++k) r2[(size_t)k] = 0.6f * c.px * (1.0f - (float)k / nb) + 0.25f; c.acc.poly(b, r2, 0, 1); }
            resolveGlow(c, mixc(pal.hot, rgb(1, 1, 1), 0.5f), fade * 4.0f, 0.0f);
        }
    }
}

/* =============================================================== FX: flame */
// Real flame: a fuel band on the morph's edge is carried upward through a
// turbulent column at reduced resolution; density sets temperature, colour is
// black body, intensity is HDR (RiSirius flame: blackbody + exposure + bloom).
inline void fxFlameReal(Ctx& c) {
    const Params& P = c.P; const Clock& K = c.K; const MX& X = c.X;
    const float act = K.H;
    if (act <= 0.02f) return;
    const float r = X.r;
    const int q = std::max(2, (int)std::lround(3.0f * std::max(0.5f, c.px)));
    const float flameH = 1.5f * r * P.fxSize;
    const int gx0 = c.rx0, gx1 = c.rx1;
    const int gy0 = std::max(0, (int)(c.ry0 - flameH)), gy1 = c.ry1;
    const int gw = (gx1 - gx0) / q + 2, gh = (gy1 - gy0) / q + 2;
    if (gw < 2 || gh < 2) return;
    std::vector<float> fuel((size_t)gw * gh, 0.0f), dens((size_t)gw * gh, 0.0f);
    const float band = std::max(2.0f * q, 0.06f * r);
    wmParallel(gh, [&](int ja, int jb) {
        for (int j = ja; j < jb; ++j) for (int i = 0; i < gw; ++i) {
            const float x = gx0 + i * q, y = gy0 + j * q;
            const float d = fieldAt(*c.A, *c.B, X, x, y);
            const float f = std::exp(-std::fabs(d) / band) + (d < 0 ? 0.10f : 0.0f);   // fire licks off the edge, the body is not a wall of flame
            fuel[(size_t)j * gw + i] = f * act;
        }
    });
    const int steps = std::max(4, (int)(flameH / q));
    const float tf = K.tFx * P.fxSpeed;
    const float sc = 1.0f / std::max(8.0f, 0.35f * r);
    wmParallel(gh, [&](int ja, int jb) {
        for (int j = ja; j < jb; ++j) for (int i = 0; i < gw; ++i) {
            const float x = gx0 + i * q, y = gy0 + j * q;
            float best = 0.0f;
            for (int k = 0; k < steps; k += 1) {
                const float u = (float)k / steps;
                const float sway = (fbm2(x * sc * 0.8f, (y + tf * 260.0f * c.px) * sc, c.seed + 3u) - 0.5f) * 0.9f * r * u;
                const int si = (int)std::lround((x + sway - gx0) / q), sj = j + k;
                if (si < 0 || si >= gw || sj >= gh) break;
                const float f = fuel[(size_t)sj * gw + si] * std::pow(1.0f - u, 1.6f);
                best = std::max(best, f);
            }
            const float br = fbm2(x * sc * 2.4f, (y + tf * 420.0f * c.px) * sc * 1.6f, c.seed + 9u);
            const float dn = best * sstep(0.18f, 0.62f, br + best * 0.55f - 0.25f);
            // inside the body the sheet is only a lick of heat: fire rises off the edge
            const float dIn = fieldAt(*c.A, *c.B, X, x, y);
            dens[(size_t)j * gw + i] = dn * (1.0f - 0.85f * sstep(0.0f, 2.5f * band, -dIn));
        }
    });
    // splat to the film
    wmParallel(gy1 - gy0 + 1, [&](int ya, int yb) {
        for (int yy = ya; yy < yb; ++yy) {
            const int y = gy0 + yy;
            const float fj = (float)yy / q;
            const int j0 = std::min(gh - 2, (int)fj); const float vj = fj - j0;
            for (int x = gx0; x <= gx1; ++x) {
                const float fi = (float)(x - gx0) / q;
                const int i0 = std::min(gw - 2, (int)fi); const float ui = fi - i0;
                const float d00 = dens[(size_t)j0 * gw + i0], d10 = dens[(size_t)j0 * gw + i0 + 1];
                const float d01 = dens[(size_t)(j0 + 1) * gw + i0], d11 = dens[(size_t)(j0 + 1) * gw + i0 + 1];
                const float dn = lerpf(lerpf(d00, d10, ui), lerpf(d01, d11, ui), vj);
                if (dn <= 0.01f) continue;
                const float T = 1000.0f + 1500.0f * std::pow(saturate(dn), 0.85f);
                float bb[3]; photo::blackbody(T, bb);
                RGB col = rgb(bb[0], bb[1], bb[2]);
                if (P.palette != PA_STYLE) col = mixc(col, mixc(c.pal.glow, c.pal.hot, dn), 0.75f);
                const float Ie = std::pow(dn, 1.25f) * 1.5f * P.intensity;
                c.F.add(x, y, col.r * Ie, col.g * Ie, col.b * Ie);
            }
        }
    });
}

// 2D flame: drawn teardrop tongues lick off the edge (ZTFX_Cel.h primitives),
// unioned with a band round the shape, resolved by celResolve with a fire ramp.
inline void fxFlameCel(Ctx& c) {
    const Params& P = c.P; const Clock& K = c.K; const MX& X = c.X;
    const float act = K.H;
    if (act <= 0.02f) return;
    const float r = X.r;
    const int x0 = c.rx0, y0 = std::max(0, (int)(c.ry0 - 1.2f * r)), x1 = c.rx1, y1 = c.ry1;
    const int w = x1 - x0 + 1, h = y1 - y0 + 1;
    if (w < 4 || h < 4) return;
    Plane F; F.init(w, h);
    std::fill(F.v.begin(), F.v.end(), -1.0f);
    const int n = std::max(4, (int)std::lround(22.0f * P.fxAmount * act));
    for (int i = 0; i < n; ++i) {
        const uint32_t s = c.seed * 17u + (uint32_t)i * 131u;
        const float life = (0.5f + 0.4f * h01(s, 1u)) / std::max(0.1f, P.fxSpeed);
        const float ph = fractf(K.tFx / life + h01(s, 2u));
        const int gen = (int)std::floor(K.tFx / life + h01(s, 2u));
        float ex, ey, nx, ny;
        if (!edgePoint(c, X, s + (uint32_t)gen * 7919u, ex, ey, nx, ny)) continue;
        if (ny > 0.55f) continue;                    // flames lick off the top and the sides
        const float L = r * (0.35f + 0.45f * h01(s + (uint32_t)gen, 3u)) * P.fxSize * act;
        const float len = L * std::sin(kPI * std::min(1.0f, ph * 1.3f));
        const float rise = ph * L * 0.9f;
        const float lean = hs(s, 4u) * 0.35f + nx * 0.4f;
        const float cx = ex - x0 + std::sin(lean) * rise, cy = ey - y0 - rise - len * 0.4f;
        splatTeardrop(F, cx, cy, std::max(2.0f, len), std::max(1.5f, len * 0.36f), kPI + lean, 0.15f);
        if (ph > 0.65f) splatDisc(F, cx + std::sin(lean) * len * 0.8f, cy - len * 0.9f, len * 0.12f * (1.0f - ph), 0.0f);
    }
    // a band hugging the shape so the tongues grow out of it
    const float bandW = (3.0f * c.px + 0.06f * r) * act;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float d = fieldAt(*c.A, *c.B, X, (float)(x + x0), (float)(y + y0));
        if (d > bandW * 2.0f) continue;
        const float v = 1.0f - std::max(0.0f, d) / std::max(1.0f, bandW);
        float& f = F.v[(size_t)y * w + x];
        f = smaxK(f, std::min(v, 1.0f), 0.2f);
    }
    static const RampStop ramp[] = {
        { 0.00f, 0.75f, 0.12f, 0.06f }, { 0.35f, 1.00f, 0.38f, 0.06f },
        { 0.70f, 1.00f, 0.75f, 0.18f }, { 1.00f, 1.00f, 0.97f, 0.80f } };
    CelShade cs;
    cs.thr = 0.0f; cs.soft = 0.02f; cs.bands = 3; cs.core = 0.35f; cs.inkW = 0.06f * P.inkWidth;
    cs.inkR = 0.28f; cs.inkG = 0.04f; cs.inkB = 0.03f; cs.ramp = ramp; cs.rampN = 4;
    const bool tinted = P.palette != PA_STYLE;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float f = F.v[(size_t)y * w + x];
        if (f <= -0.05f) continue;
        float a, rr, gg, bb;
        celResolve(cs, f, 0.5f, a, rr, gg, bb);
        if (a <= 0.0f) continue;
        if (tinted) { const float l = 0.3f * rr + 0.59f * gg + 0.11f * bb; RGB t = mixc(c.pal.glow, rgb(1, 1, 1), l * l); rr = t.r; gg = t.g; bb = t.b; }
        const float inside = c.cov.at(x + x0, y + y0);
        const float aa = a * (1.0f - 0.85f * inside);
        c.F.over(x + x0, y + y0, rr, gg, bb, aa);
        c.F.add(x + x0, y + y0, rr * aa * 0.12f, gg * aa * 0.12f, bb * aa * 0.12f);
    }
}

/* =============================================================== FX: smoke */
// ZT Anime Smoke's shape layers: a poof that blooms over the swap and clears.
inline void fxSmoke(Ctx& c) {
    namespace as = ztfx::animesmoke;
    const Params& P = c.P; const Clock& K = c.K; const MX& X = c.X;
    // smoke lifecycle: 0 nothing, 0.55 fully developed (at the swap), 1 remnants
    const float m0 = std::max(0.0f, K.mf - 0.30f);
    float sp;
    if (K.m < m0) return;
    if (K.m < K.mf) sp = 0.55f * sstep(0.0f, 1.0f, (K.m - m0) / std::max(1e-3f, K.mf - m0));
    else sp = 0.55f + 0.45f * saturate((K.m - K.mf) / std::max(1e-3f, 1.0f - K.mf));
    const float reach = std::max(c.A->reach, c.B->reach);
    const float S = reach * 0.85f * P.fxSize;
    const int ssx = 2;
    const float half = S * 2.4f;
    const int bx0 = std::max(0, (int)(X.cx - half)), by0 = std::max(0, (int)(X.cy - half));
    const int bx1 = std::min(c.W - 1, (int)(X.cx + half)), by1 = std::min(c.H - 1, (int)(X.cy + half));
    const int w = bx1 - bx0 + 1, h = by1 - by0 + 1;
    if (w < 4 || h < 4) return;
    as::SmokeRecipe rc;
    rc.style = as::SmokeStyle::ExplosionBloom;
    rc.center = { (X.cx - bx0) * ssx, (X.cy - by0) * ssx };
    rc.scale = S * ssx;
    rc.layer_count = 6;
    rc.seed = 77u + c.seed;
    rc.progress = sp;
    rc.t_shape = K.tFx;
    rc.base_phase = K.tFx * 0.15f * P.fxSpeed;
    rc.wave_a_height *= S * ssx / 360.0f; rc.wave_a_width *= S * ssx / 360.0f;
    rc.wave_b_height *= S * ssx / 360.0f; rc.wave_b_width *= S * ssx / 360.0f;
    rc.spacing *= S * ssx / 360.0f;
    rc.frame_width = (float)w * ssx;
    const RGB back = mixc(rgb(0.62f, 0.62f, 0.68f), c.pal.glow, 0.25f), front = mixc(rgb(0.97f, 0.96f, 0.95f), c.pal.accent, 0.12f);
    auto to8b = [](const RGB& v) { as::Rgb8 o; o.r = (uint8_t)(saturate(v.r) * 255); o.g = (uint8_t)(saturate(v.g) * 255); o.b = (uint8_t)(saturate(v.b) * 255); return o; };
    rc.fill_back = to8b(back); rc.fill_front = to8b(front);
    std::vector<as::ShapeLayer> layers = as::build_smoke_layers(rc);
    // the explosion family leaves its centre open: add two rolling masses over the swap
    const float cover = sstep(0.0f, 0.5f, sp) * (1.0f - sstep(0.62f, 0.95f, sp));
    if (cover > 0.01f) {
        for (int k = 0; k < 2; ++k) {
            as::ShapeLayer L;
            L.form = as::BaseForm::Blob; L.irregularity = 0.12f; L.seed = rc.seed + 900u + (uint32_t)k;
            L.center = { rc.center.x + (k ? 0.18f : -0.12f) * S * ssx, rc.center.y + (k ? -0.10f : 0.08f) * S * ssx };
            L.width = S * ssx * (1.55f - 0.35f * k) * cover; L.height = L.width * 0.82f;
            L.waves[0].shape = as::WaveShape::Semicircle; L.waves[0].height = 0.09f * S * ssx; L.waves[0].width = 0.36f * S * ssx;
            L.waves[0].phase = K.tFx * 0.3f + 0.4f * k; L.waves[1].enabled = false; L.waves[2].enabled = false;
            L.fill = to8b(mixc(back, front, k ? 1.0f : 0.6f));
            L.shadow = true; L.shadow_color = to8b(mixc(back, front, 0.25f)); L.shadow_offset = { 0.06f * S * ssx, 0.08f * S * ssx };
            layers.push_back(L);
        }
    }
    as::RgbaImage img; img.reset(w * ssx, h * ssx);
    as::render_shape_layers_rgba(layers, K.tFx, img);
    const float ink = 0.0f; (void)ink;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float a = 0, rr = 0, gg = 0, bb = 0;
        for (int j = 0; j < ssx; ++j) for (int i = 0; i < ssx; ++i) {
            const size_t idx = (size_t)(y * ssx + j) * (w * ssx) + (x * ssx + i);
            const float aa = img.alpha[idx] / 255.0f;
            a += aa; rr += img.color[idx].r / 255.0f * aa; gg += img.color[idx].g / 255.0f * aa; bb += img.color[idx].b / 255.0f * aa;
        }
        a /= ssx * ssx;
        if (a <= 0.0f) continue;
        const float k = 1.0f / (a * ssx * ssx);
        c.F.over(x + bx0, y + by0, rr * k, gg * k, bb * k, a * P.opacity);
        c.cov.row(y + by0)[x + bx0] = std::max(c.cov.at(x + bx0, y + by0), a);
    }
}

/* ========================================================== particle model */
inline bool edgePoint(Ctx& c, const MX& X, uint32_t s, float& ox, float& oy, float& nx, float& ny) {
    const Shape& A = *c.A; const Shape& B = *c.B;
    const float R = std::max(X.r * 3.0f, 8.0f);
    for (int t = 0; t < 14; ++t) {
        float x = X.cx + hs(s, 100u + t * 2u) * R, y = X.cy + hs(s, 101u + t * 2u) * R;
        float d = fieldAt(A, B, X, x, y);
        if (std::fabs(d) > 0.9f * X.r) continue;
        for (int it = 0; it < 4; ++it) {
            float gx, gy; fieldGrad(A, B, X, x, y, gx, gy);
            x -= gx * d; y -= gy * d;
            d = fieldAt(A, B, X, x, y);
        }
        if (std::fabs(d) > 2.0f) continue;
        fieldGrad(A, B, X, x, y, nx, ny);
        ox = x; oy = y;
        return true;
    }
    return false;
}
inline bool fillPoint(Ctx& c, const MX& X, uint32_t s, float& ox, float& oy) {
    const float R = std::max(X.r * 2.5f, 8.0f);
    for (int t = 0; t < 24; ++t) {
        const float x = X.cx + hs(s, 300u + t * 2u) * R, y = X.cy + hs(s, 301u + t * 2u) * R;
        if (fieldAt(*c.A, *c.B, X, x, y) < 0.0f) { ox = x; oy = y; return true; }
    }
    return false;
}

inline RGB styleColour(const Ctx& c, float u, uint32_t s) {
    const Pal& p = c.pal;
    switch (c.P.style) {
        case ST_FLAME: case ST_ASH: { float bb[3]; photo::blackbody(lerpf(2600.0f, 1200.0f, u), bb); return rgb(bb[0], bb[1], bb[2]); }
        case ST_CEL_FLAME: return u < 0.5f ? rgb(1.0f, 0.9f, 0.45f) : rgb(1.0f, 0.5f, 0.12f);
        default: return mixc(p.hot, p.glow, saturate(u * 1.2f + 0.2f * h01(s, 3u)));
    }
}

// Emit an emitter's particles for this moment into c.parts (card space).
inline void runEmitter(Ctx& c, const Emitter& E) {
    if (!E.on || E.count <= 0) return;
    const Clock& K = c.K;
    const float D = K.eventSec;
    float w0 = 0.0f, w1 = 1.0f;
    const float mv = c.C.move();
    switch (E.when) {
        case EW_FLASH:  w0 = K.mf - 0.45f * mv; w1 = K.mf + 0.35f * mv; break;
        case EW_WHOLE:  w0 = 0.0f; w1 = 1.0f; break;
        case EW_CHARGE: w0 = 0.0f; w1 = K.mf; break;
        case EW_COOL:   w0 = K.mf; w1 = 1.0f; break;
        default: break;
    }
    const float da = E.dirDeg * kPI / 180.0f;
    const float dX = std::sin(da), dY = -std::cos(da);
    const int n = std::min(E.count, 20000);
    for (int i = 0; i < n; ++i) {
        const uint32_t s = E.seed * 2654435761u + (uint32_t)i * 40503u + 17u;
        const float life = std::max(0.02f, E.life * (1.0f + E.lifeVar * hs(s, 1u)));
        float age, mb;
        uint32_t gs = s;
        if (E.when == EW_ALWAYS) {
            const float cyc = std::fmod(K.tFx / life + h01(s, 2u), 1.0f);
            const int gen = (int)std::floor(K.tFx / life + h01(s, 2u));
            age = cyc * life; mb = K.m; gs = s + (uint32_t)gen * 7919u;
            if (K.idle) continue;
        } else {
            mb = w0 + (w1 - w0) * h01(s, 2u);
            age = (K.m - mb) * D;
            if (age < 0.0f || age > life) continue;
        }
        const MX Xb = (E.when == EW_ALWAYS) ? c.X : mxAtM(c, saturate(mb));
        float x0 = Xb.cx, y0 = Xb.cy, nx = 0.0f, ny = -1.0f;
        bool ok = true;
        switch (E.from) {
            case EF_EDGE: ok = edgePoint(c, Xb, gs, x0, y0, nx, ny); break;
            case EF_FILL: ok = fillPoint(c, Xb, gs, x0, y0); if (ok) { nx = x0 - Xb.cx; ny = y0 - Xb.cy; const float l = std::max(1e-3f, std::hypot(nx, ny)); nx /= l; ny /= l; } break;
            case EF_CORE: { const float th = h01(gs, 7u) * 6.2832f, rr = Xb.r * 0.25f * std::sqrt(h01(gs, 8u));
                            x0 = Xb.cx + std::cos(th) * rr; y0 = Xb.cy + std::sin(th) * rr; nx = std::cos(th); ny = std::sin(th); } break;
            case EF_SRC_EDGE: ok = edgePoint(c, makeSingle(*c.A, 0, 1.0f), gs, x0, y0, nx, ny); break;
            case EF_DST_EDGE: ok = edgePoint(c, makeSingle(*c.B, 1, 1.0f), gs, x0, y0, nx, ny); break;
            default: break;
        }
        if (!ok) continue;
        // launch direction: the chosen direction with spread, pushed toward the edge normal
        const float spread = E.spreadDeg * kPI / 180.0f * hs(gs, 9u) * 0.5f;
        const float cs = std::cos(spread), sn = std::sin(spread);
        float vx = dX * cs - dY * sn, vy = dX * sn + dY * cs;
        if (E.outward > 0.0f) {
            const float nxs = nx * cs - ny * sn, nys = nx * sn + ny * cs;
            vx = lerpf(vx, nxs, E.outward); vy = lerpf(vy, nys, E.outward);
            const float l = std::max(1e-3f, std::hypot(vx, vy)); vx /= l; vy /= l;
        }
        const float sp = std::max(0.0f, E.speed * (1.0f + E.speedVar * hs(gs, 10u)));
        vx *= sp; vy *= sp;
        // closed-form motion with drag and gravity
        const float k = std::max(0.0f, E.drag), t = age;
        float px, py, cvx, cvy;
        if (k > 1e-3f) {
            const float ek = std::exp(-k * t), f1 = (1.0f - ek) / k;
            px = x0 + vx * f1; py = y0 + vy * f1 + E.gravity * (t - f1) / k;
            cvx = vx * ek; cvy = vy * ek + E.gravity * f1;
        } else {
            px = x0 + vx * t; py = y0 + vy * t + 0.5f * E.gravity * t * t;
            cvx = vx; cvy = vy + E.gravity * t;
        }
        if (E.turb > 0.0f) {
            const float ts = 1.0f / std::max(4.0f, E.turbScale);
            const float g = std::min(1.0f, t * 2.0f);
            px += E.turb * g * (fbm2(x0 * ts + t * 0.6f, y0 * ts, E.seed + 51u) - 0.5f) * 2.0f;
            py += E.turb * g * (fbm2(x0 * ts, y0 * ts + t * 0.6f, E.seed + 53u) - 0.5f) * 2.0f;
        }
        const float u = age / life;
        float sz = E.size * (1.0f + E.sizeVar * hs(gs, 11u));
        switch (E.sizeLife) {
            case PZ_SHRINK: sz *= 1.0f - 0.85f * u; break;
            case PZ_GROW: sz *= 0.3f + 1.2f * u; break;
            case PZ_POP: sz *= std::sin(kPI * std::min(1.0f, u * 1.2f)) * 1.3f; break;
            default: break;
        }
        if (sz <= 0.05f) continue;
        float a = E.opacity * sstep(0.0f, 0.08f, u) * (1.0f - sstep(0.55f, 1.0f, u));
        if (E.twinkle > 0.0f) a *= 1.0f - E.twinkle * h01(gs, (uint32_t)K.drawing * 3u + 1u);
        if (a <= 0.005f) continue;
        Part p;
        p.x = px; p.y = py; p.z = E.depthSpread * hs(gs, 12u);
        p.vx = cvx; p.vy = cvy; p.size = sz; p.a = a;
        p.shape = E.shape; p.blend = E.blend; p.emit = E.glow; p.trail = E.trail;
        p.rot = h01(gs, 13u) * 6.2832f + t * 3.0f * hs(gs, 14u);
        if (E.colour == PC_RAMP) p.col = mixc(E.c0, E.c1, u);
        else if (E.colour == PC_SOURCE) {
            float ca[4]; const Shape& S = (mb < K.mf) ? *c.A : *c.B;
            const MX Xs = (mb < K.mf) ? c.Xa : c.Xb; (void)Xs;
            S.colour(x0, y0, ca);
            p.col = ca[3] > 0.05f ? rgb(ca[0] / ca[3], ca[1] / ca[3], ca[2] / ca[3]) : styleColour(c, u, gs);
        } else p.col = styleColour(c, u, gs);
        c.parts.push_back(p);
    }
}

// Ash: flakes leave A exactly where and when the front eats its pixels; B's
// pixels arrive as flakes running the same flight backwards.
inline void ashParticles(Ctx& c) {
    const Params& P = c.P; const Clock& K = c.K;
    const int n = std::max(0, (int)std::lround(1600.0f * P.fxAmount));
    const AshFront fa = ashBurnA(c), fb = ashBuildB(c);
    const float a = P.streakAngleDeg * kPI / 180.0f;
    const float wx = std::sin(a), wy = -std::cos(a);
    const float D = K.eventSec;
    for (int pass = 0; pass < 2; ++pass) {
        const Shape& S = pass == 0 ? *c.A : *c.B;
        const MX& Xs = pass == 0 ? c.Xa : c.Xb;
        const AshFront& f = pass == 0 ? fa : fb;
        const int cnt = pass == 0 ? n : n / 2;
        for (int i = 0; i < cnt; ++i) {
            const uint32_t s = c.seed * 977u + (uint32_t)i * 2246822519u + (uint32_t)pass * 101u;
            float x = 0, y = 0; bool ok = false;
            for (int t = 0; t < 10 && !ok; ++t) {
                x = S.bx0 + h01(s, 20u + t) * (S.bx1 - S.bx0); y = S.by0 + h01(s, 40u + t) * (S.by1 - S.by0);
                ok = S.alphaAt(x, y) > 0.5f;
            }
            if (!ok) continue;
            // canvas point of this pixel right now (Xs scales about the centre)
            const float k = Xs.r / S.crad;
            const float cx = Xs.cx + (x - S.ccx) * k, cy = Xs.cy + (y - S.ccy) * k;
            const float thr = ashThr(S, P, x, y, c.seed + (pass ? 5u : 0u));
            const float mr = f.m0 + (f.m1 - f.m0) * saturate((thr + 0.12f) / 1.24f);
            const float life = (0.7f + 0.8f * h01(s, 3u)) * (pass ? 0.6f : 1.0f);
            float age = (pass == 0 ? (K.m - mr) : (mr - K.m)) * D;
            if (age < 0.0f || age > life) continue;
            const float sp = (120.0f + 260.0f * h01(s, 4u)) * c.px * P.fxSpeed;
            const float side = hs(s, 5u) * 0.6f;
            const float vx = (wx - wy * side) * sp, vy = (wy + wx * side) * sp - 40.0f * c.px;
            const float tt = age;
            const float drag = 0.8f;
            const float f1 = (1.0f - std::exp(-drag * tt)) / drag;
            float px = cx + vx * f1, py = cy + vy * f1;
            const float ts = 1.0f / std::max(8.0f, 0.4f * S.crad);
            px += 40.0f * c.px * tt * (fbm2(x * ts + tt, y * ts, c.seed + 61u) - 0.5f) * 2.0f;
            py += 40.0f * c.px * tt * (fbm2(x * ts, y * ts + tt, c.seed + 63u) - 0.5f) * 2.0f;
            const float u = age / life;
            Part p;
            p.x = px; p.y = py; p.z = 0.0f;
            p.vx = vx; p.vy = vy; p.rot = h01(s, 6u) * 6.28f + tt * 4.0f;
            p.size = (1.2f + 2.2f * h01(s, 7u)) * c.px * P.fxSize * (1.0f - 0.5f * u);
            p.shape = PSH_FLAKE;
            float col[4]; S.colour(x, y, col);
            const float hot = pass == 0 ? std::max(0.0f, 1.0f - u * 3.5f) : std::max(0.0f, 1.0f - u * 2.0f);
            if (pass == 0) {
                // a hot ember first, then grey ash
                if (h01(s, 8u) < 0.35f && hot > 0.0f) {
                    float bb[3]; photo::blackbody(1200.0f + 1500.0f * hot, bb);
                    p.col = rgb(bb[0], bb[1], bb[2]); p.blend = PB_ADD; p.emit = 1.6f * hot; p.a = 1.0f;
                } else {
                    const float l = col[3] > 0.01f ? (0.3f * col[0] + 0.59f * col[1] + 0.11f * col[2]) / col[3] : 0.4f;
                    p.col = rgb(0.10f + 0.25f * l, 0.09f + 0.23f * l, 0.09f + 0.22f * l); p.blend = PB_NORMAL; p.a = 0.9f * (1.0f - u);
                }
            } else {
                p.col = mixc(c.pal.accent, rgb(1, 1, 1), 0.4f); p.blend = PB_ADD; p.emit = 1.4f; p.a = (1.0f - u);
            }
            c.parts.push_back(p);
        }
    }
}

// The styles' own particles: presets of the overlay emitter.
inline void styleParticles(Ctx& c) {
    const Params& P = c.P;
    const float r = c.X.r;
    const float amt = P.fxAmount;
    auto base = [&](int count) { Emitter E; E.on = true; E.count = std::max(0, (int)std::lround(count * amt)); E.seed = c.seed * 13u + (uint32_t)count; E.size *= c.px * P.fxSize; return E; };
    switch (P.style) {
        case ST_ENERGY: {
            Emitter sh = base(160); sh.from = EF_EDGE; sh.when = EW_CHARGE; sh.shape = PSH_STREAK; sh.size = 1.4f * c.px * P.fxSize;
            sh.speed = 2.2f * r * P.fxSpeed; sh.outward = 1.0f; sh.drag = 2.5f; sh.life = 0.45f; sh.glow = 2.4f; sh.turb = 0.0f;
            runEmitter(c, sh);
            Emitter mo = base(70); mo.from = EF_FILL; mo.when = EW_ALWAYS; mo.shape = PSH_DOT; mo.size = (2.0f + 0.012f * r) * c.px * P.fxSize; mo.sizeVar = 0.8f;
            mo.speed = 0.25f * r; mo.outward = 1.0f; mo.drag = 0.3f; mo.life = 1.8f; mo.glow = 0.9f; mo.turb = 0.15f * r; mo.sizeLife = PZ_POP; mo.twinkle = 0.3f;
            runEmitter(c, mo);
            Emitter bu = base(220); bu.from = EF_CORE; bu.when = EW_FLASH; bu.shape = PSH_STREAK; bu.size = 1.2f * c.px * P.fxSize;
            bu.speed = 4.5f * r * P.fxSpeed; bu.drag = 3.0f; bu.life = 0.5f; bu.glow = 2.0f; bu.turb = 0.0f;
            runEmitter(c, bu);
        } break;
        case ST_CYBER: {
            Emitter px = base(260); px.from = EF_EDGE; px.when = EW_WHOLE; px.shape = PSH_SQUARE; px.size = (2.0f + 0.01f * r) * c.px * P.fxSize;
            px.speed = 0.6f * r; px.dirDeg = 0; px.spreadDeg = 40; px.outward = 0.4f; px.drag = 1.5f; px.life = 0.7f; px.glow = 1.3f; px.turb = 0.0f; px.sizeLife = PZ_CONST; px.twinkle = 0.6f;
            runEmitter(c, px);
        } break;
        case ST_FLAME: {
            Emitter em = base(260); em.from = EF_EDGE; em.when = EW_WHOLE; em.shape = PSH_STREAK; em.size = 1.3f * c.px * P.fxSize;
            em.speed = 0.9f * r * P.fxSpeed; em.dirDeg = 0; em.spreadDeg = 50; em.outward = 0.25f; em.gravity = -0.9f * r; em.drag = 0.8f;
            em.life = 1.1f; em.glow = 1.8f; em.turb = 0.18f * r; em.turbScale = 0.4f * r; em.twinkle = 0.25f;
            runEmitter(c, em);
        } break;
        case ST_LIGHTNING: {
            Emitter sp = base(180); sp.from = EF_EDGE; sp.when = EW_WHOLE; sp.shape = PSH_STREAK; sp.size = 1.0f * c.px * P.fxSize;
            sp.speed = 2.0f * r * P.fxSpeed; sp.outward = 1.0f; sp.gravity = 1.4f * r; sp.drag = 1.2f; sp.life = 0.5f; sp.glow = 2.4f; sp.turb = 0.0f;
            runEmitter(c, sp);
        } break;
        case ST_ASH: ashParticles(c); break;
        case ST_CEL_ENERGY: case ST_CEL_SMOKE: {
            Emitter st = base(P.style == ST_CEL_SMOKE ? 26 : 40); st.from = EF_EDGE; st.when = P.style == ST_CEL_SMOKE ? EW_COOL : EW_WHOLE; st.shape = PSH_CEL_STAR;
            st.size = (5.0f + 0.03f * r) * c.px * P.fxSize; st.sizeVar = 0.6f; st.speed = 0.9f * r; st.outward = 1.0f; st.drag = 2.0f; st.life = 0.7f;
            st.sizeLife = PZ_POP; st.blend = PB_NORMAL; st.turb = 0.0f; st.cel = true;
            runEmitter(c, st);
            Emitter dt = base(60); dt.from = EF_EDGE; dt.when = EW_FLASH; dt.shape = PSH_CEL_DOT; dt.size = (2.0f + 0.012f * r) * c.px * P.fxSize;
            dt.speed = 1.6f * r; dt.outward = 1.0f; dt.drag = 2.2f; dt.life = 0.55f; dt.blend = PB_NORMAL; dt.turb = 0.0f; dt.cel = true;
            runEmitter(c, dt);
        } break;
        case ST_CEL_FLAME: {
            Emitter em = base(60); em.from = EF_EDGE; em.when = EW_WHOLE; em.shape = PSH_CEL_DOT; em.size = (2.0f + 0.012f * r) * c.px * P.fxSize;
            em.speed = 0.7f * r; em.dirDeg = 0; em.spreadDeg = 40; em.outward = 0.2f; em.gravity = -0.6f * r; em.drag = 0.6f; em.life = 0.9f;
            em.blend = PB_NORMAL; em.turb = 0.12f * r; em.cel = true; em.sizeLife = PZ_SHRINK;
            runEmitter(c, em);
        } break;
        case ST_CEL_LIGHTNING: {
            Emitter sp = base(50); sp.from = EF_EDGE; sp.when = EW_WHOLE; sp.shape = PSH_STREAK; sp.size = 1.6f * c.px * P.fxSize;
            sp.speed = 1.8f * r; sp.outward = 1.0f; sp.drag = 2.0f; sp.life = 0.35f; sp.blend = PB_NORMAL; sp.turb = 0.0f; sp.cel = true;
            runEmitter(c, sp);
        } break;
        default: break;
    }
}

/* ============================================================== 3D card */
struct Card {
    bool on = false;
    V3 O, ex, ey, ez;            // pivot (world) and card axes
    float u0 = 0, v0 = 0;        // pivot in card px
    bool coin = false;           // flipped card: the back face shows the target the right way round
    bool toWorld(float u, float v, float w, V3& out) const {
        out = O + ex * (u - u0) + ey * (v - v0) + ez * w; return true;
    }
};
inline Card makeCard(const Params& P, const Clock& K) {
    Card cd; cd.on = P.card3D;
    const float es = K.es;
    const float yaw = (P.tiltYDeg + P.flipDeg * poseEase(es, 2.2f, 1.0f)) * kPI / 180.0f;
    const float pitch = (P.tiltXDeg + P.tumbleDeg * std::sin(kPI * es) * std::sin(2.0f * kPI * es + 0.6f)) * kPI / 180.0f;
    const float roll = P.rollDeg * kPI / 180.0f;
    auto R = [&](V3 v) {
        v = g3Rot(v, V3(0, 0, 1), roll);
        v = g3Rot(v, V3(1, 0, 0), pitch);
        v = g3Rot(v, V3(0, 1, 0), yaw);
        return v;
    };
    cd.ex = R(V3(1, 0, 0)); cd.ey = R(V3(0, 1, 0)); cd.ez = R(V3(0, 0, 1));
    cd.u0 = P.pivotX; cd.v0 = P.pivotY;
    cd.coin = std::fabs(P.flipDeg) > 0.01f;
    cd.O = V3(P.pivotX, P.pivotY, P.cardZ);
    return cd;
}

// Resample the card films into screen films through the camera.
inline void projectCard(const Card& cd, const CamAE& cam, const Film& in, Film& out, Plane& depth, Plane& cover) {
    const int W = in.w, H = in.h;
    out.reset(W, H); depth.init(W, H); cover.init(W, H);
    const V3 Pc(cam.px, cam.py, cam.pz);
    const V3 Z(cam.zx, cam.zy, cam.zz);
    wmParallel(H, [&](int ya, int yb) {
        for (int y = ya; y < yb; ++y) for (int x = 0; x < W; ++x) {
            const V3 D = g3Ray(cam, (float)x, (float)y);
            const float den = g3Dot(D, cd.ez);
            float* dr = depth.row(y);
            dr[x] = 1e9f;
            if (std::fabs(den) < 1e-6f) continue;
            const float t = g3Dot(cd.O - Pc, cd.ez) / den;
            if (t <= 0.0f) continue;
            const V3 Hh = Pc + D * t;
            const V3 L = Hh - cd.O;
            const float lu = g3Dot(L, cd.ex);
            const float u = cd.u0 + ((cd.coin && den < 0.0f) ? -lu : lu), v = cd.v0 + g3Dot(L, cd.ey);
            if (u < -1.0f || v < -1.0f || u > W || v > H) continue;
            const int x0 = (int)std::floor(u), y0 = (int)std::floor(v);
            const float fu = u - x0, fv = v - y0;
            float c4[4] = {0, 0, 0, 0}, e3[3] = {0, 0, 0};
            for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
                const int sx = x0 + i, sy = y0 + j;
                if (sx < 0 || sy < 0 || sx >= W || sy >= H) continue;
                const float w = (i ? fu : 1 - fu) * (j ? fv : 1 - fv);
                const float* cp = &in.c[((size_t)sy * W + sx) * 4];
                const float* ep = &in.e[((size_t)sy * W + sx) * 3];
                for (int k = 0; k < 4; ++k) c4[k] += cp[k] * w;
                for (int k = 0; k < 3; ++k) e3[k] += ep[k] * w;
            }
            float* oc = &out.c[((size_t)y * W + x) * 4];
            float* oe = &out.e[((size_t)y * W + x) * 3];
            for (int k = 0; k < 4; ++k) oc[k] = c4[k];
            for (int k = 0; k < 3; ++k) oe[k] = e3[k];
            dr[x] = t * g3Dot(D, Z);
            cover.row(y)[x] = c4[3];
        }
    });
}

/* ========================================================= particle stamp */
inline void stampParts(Ctx& c, Film& F, const Card* cd, const CamAE* cam, const Plane* depth, const Plane* cover) {
    const Params& P = c.P;
    const float I = P.intensity;
    for (const Part& p : c.parts) {
        float sx = p.x, sy = p.y, scale = 1.0f, occl = 1.0f;
        float vx = p.vx, vy = p.vy;
        if (cd && cd->on && cam) {
            V3 w; cd->toWorld(p.x, p.y, p.z, w);
            const P3 q = g3Project(*cam, w);
            if (!q.ok) continue;
            V3 w2; cd->toWorld(p.x + p.vx * 0.02f, p.y + p.vy * 0.02f, p.z, w2);
            const P3 q2 = g3Project(*cam, w2);
            sx = q.x; sy = q.y; scale = q.scale;
            if (q2.ok) { vx = (q2.x - q.x) / 0.02f; vy = (q2.y - q.y) / 0.02f; }
            const int ix = (int)sx, iy = (int)sy;
            if (depth && cover && ix >= 0 && iy >= 0 && ix < F.w && iy < F.h && q.depth > depth->at(ix, iy) + 2.0f)
                occl = 1.0f - cover->at(ix, iy);
        }
        const float a = p.a * occl * P.opacity;
        if (a <= 0.003f) continue;
        const float s = std::max(0.35f, p.size * scale);
        const bool cel = p.shape == PSH_CEL_DOT || p.shape == PSH_CEL_STAR || (c.cel && p.blend == PB_NORMAL);
        const float sp = std::hypot(vx, vy);
        // streak geometry
        float tx = 0, ty = 0, len = 0;
        if (p.shape == PSH_STREAK) {
            len = std::min(60.0f * c.px * scale, sp * 0.035f * p.trail) + s;
            if (sp > 1e-3f) { tx = vx / sp; ty = vy / sp; } else { tx = 0; ty = -1; }
        }
        const float ext = (p.shape == PSH_STREAK ? len : 0.0f) + s * (p.shape == PSH_STAR || p.shape == PSH_CEL_STAR ? 3.2f : 1.6f) + 1.5f;
        const int x0 = std::max(0, (int)std::floor(sx - ext)), x1 = std::min(F.w - 1, (int)std::ceil(sx + ext));
        const int y0 = std::max(0, (int)std::floor(sy - ext)), y1 = std::min(F.h - 1, (int)std::ceil(sy + ext));
        const float cr = std::cos(p.rot), sr = std::sin(p.rot);
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            const float dx = x - sx, dy = y - sy;
            float k = 0.0f;
            switch (p.shape) {
                case PSH_DOT: { const float q = (dx * dx + dy * dy) / (s * s); k = q < 1.0f ? (1.0f - q) * (1.0f - q) : 0.0f; } break;
                case PSH_STREAK: {
                    const float t = clampf(-(dx * tx + dy * ty), 0.0f, len);
                    const float qx = dx + tx * t, qy = dy + ty * t;
                    const float w = s * (1.0f - 0.7f * t / std::max(1e-3f, len));
                    const float dd = std::sqrt(qx * qx + qy * qy);
                    k = cel ? aaf(dd - w) : std::max(0.0f, 1.0f - dd / std::max(0.4f, w)) * (1.0f - 0.6f * t / std::max(1e-3f, len));
                } break;
                case PSH_STAR: case PSH_CEL_STAR: {
                    const float u = cr * dx + sr * dy, v = -sr * dx + cr * dy;
                    const float au = std::fabs(u), av = std::fabs(v);
                    if (cel) {
                        // four-point star: |u|^0.5 + |v|^0.5 < s^0.5 shaped as a diamond-ish astroid
                        const float q = std::sqrt(au / (s * 2.6f)) + std::sqrt(av / (s * 2.6f));
                        k = saturate((1.0f - q) * s * 2.0f);
                    } else {
                        const float core = std::max(0.0f, 1.0f - (dx * dx + dy * dy) / (0.36f * s * s));
                        const float arms = std::max(0.0f, 1.0f - av / (0.18f * s)) * std::max(0.0f, 1.0f - au / (3.0f * s))
                                         + std::max(0.0f, 1.0f - au / (0.18f * s)) * std::max(0.0f, 1.0f - av / (3.0f * s));
                        k = std::min(1.0f, core + 0.7f * arms);
                    }
                } break;
                case PSH_SQUARE: { const float u = cr * dx + sr * dy, v = -sr * dx + cr * dy; k = aaf(std::max(std::fabs(u), std::fabs(v)) - s); } break;
                case PSH_RING: { const float dd = std::sqrt(dx * dx + dy * dy); k = std::max(0.0f, 1.0f - std::fabs(dd - s) / std::max(0.6f, 0.25f * s)); } break;
                case PSH_FLAKE: { const float u = cr * dx + sr * dy, v = -sr * dx + cr * dy; const float q = (u * u) / (s * s) + (v * v) / (0.2f * s * s); k = aaf((std::sqrt(q) - 1.0f) * s); } break;
                case PSH_CEL_DOT: default: { const float dd = std::sqrt(dx * dx + dy * dy); k = aaf(dd - s); } break;
            }
            if (k <= 0.0f) continue;
            const float aa = k * a;
            if (p.blend == PB_NORMAL || cel) {
                F.over(x, y, p.col.r, p.col.g, p.col.b, aa);
                if (!c.cel && p.emit > 0.0f && p.blend != PB_NORMAL) F.add(x, y, p.col.r * aa * 0.3f, p.col.g * aa * 0.3f, p.col.b * aa * 0.3f);
            } else {
                const float g = aa * p.emit * I * (p.blend == PB_SCREEN ? 0.6f : 1.5f);
                F.add(x, y, p.col.r * g, p.col.g * g, p.col.b * g);
            }
        }
    }
}

/* ================================================================ finish */
// Real: three-scale bloom of the emitted light, spill past white, roll-off
// (photo::finish's response), plate grain; 2D: banded flat glow, hard flash.
inline void finishOut(Ctx& c, Film& F, const SwView& plate, bool overPlate, Img& dst) {
    const Params& P = c.P; const Clock& K = c.K; const Pal& pal = c.pal;
    const int W = F.w, H = F.h;
    const float s1080 = (float)H / 1080.0f;
    // flash: a lens flare-ish radial blow-out at the swap
    // Ash burns away: a small ember glint, never the energy blow-out
    float fl = c.wantFx ? K.flash * P.flash * (P.style == ST_ASH ? 0.18f : 1.0f) : 0.0f;
    // the flash bell never quite reaches 0: give it a floor so its tail really ends,
    // and in 2D make it a hard hit (on for a frame or two, then gone), never a faint stamp
    fl = std::max(0.0f, fl - 0.03f * P.flash) / 0.97f;
    if (c.cel) fl = K.flash > 0.35f ? std::min(1.0f, P.flash) : 0.0f;
    const float fR = std::max(4.0f, c.X.r * 1.1f);
    const float fRcel = std::max(4.0f, 1.3f * std::max(c.A->crad, c.B->crad));   // rest size, not the swollen mid-morph core
    std::vector<float> halo; int hw = 0, hh = 0;
    if (!c.cel && P.bloom > 0.0f && c.wantFx) {
        hw = std::max(2, W / 2); hh = std::max(2, H / 2);
        std::vector<float> half((size_t)hw * hh * 3, 0.0f);
        for (int y = 0; y < hh; ++y) for (int x = 0; x < hw; ++x) for (int k = 0; k < 3; ++k) {
            const int x0 = std::min(W - 1, 2 * x), y0 = std::min(H - 1, 2 * y), x1 = std::min(W - 1, x0 + 1), y1 = std::min(H - 1, y0 + 1);
            half[((size_t)y * hw + x) * 3 + k] = 0.25f * (F.e[((size_t)y0 * W + x0) * 3 + k] + F.e[((size_t)y0 * W + x1) * 3 + k] +
                                                          F.e[((size_t)y1 * W + x0) * 3 + k] + F.e[((size_t)y1 * W + x1) * 3 + k]);
        }
        std::vector<float> a = half, b = half, cc = half;
        photo::boxBlur(a, hw, hh, 3, std::max(1, (int)(2.0f * s1080 + 0.5f)));
        photo::boxBlur(b, hw, hh, 3, std::max(2, (int)(7.0f * s1080 + 0.5f)));
        photo::boxBlur(cc, hw, hh, 3, std::max(3, (int)(24.0f * s1080 + 0.5f)));
        halo.resize(half.size());
        // a large flat fire must keep its colour: a gentler halo than the energy core's blow-out
        const float bloomK = P.bloom * (P.style == ST_FLAME ? 0.45f : 1.0f);
        for (size_t i = 0; i < halo.size(); ++i) { const float v = bloomK * (0.55f * a[i] + 0.32f * b[i] + 0.20f * cc[i]); halo[i] = (v == v) ? v : 0.0f; }
    }
    std::vector<float> celGlow; int gw = 0, gh = 0, gq = 4;
    if (c.cel && c.wantFx) {
        gq = std::max(2, (int)std::lround(4.0f * s1080));
        gw = W / gq + 1; gh = H / gq + 1;
        celGlow.assign((size_t)gw * gh, 0.0f);
        for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x) {
            const int sx = std::min(W - 1, x * gq), sy = std::min(H - 1, y * gq);
            const float* e = &F.e[((size_t)sy * W + sx) * 3];
            celGlow[(size_t)y * gw + x] = std::max({e[0], e[1], e[2]});
        }
        photo::boxBlur(celGlow, gw, gh, 1, std::max(1, (int)(10.0f * s1080 / gq * 4.0f + 0.5f)));
    }
    auto haloAt = [&](int x, int y, int ch) -> float {
        if (halo.empty()) return 0.0f;
        const float fx = clampf((x + 0.5f) * 0.5f - 0.5f, 0.0f, (float)(hw - 1)), fy = clampf((y + 0.5f) * 0.5f - 0.5f, 0.0f, (float)(hh - 1));
        const int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, hw - 1), y1 = std::min(y0 + 1, hh - 1);
        const float u = fx - x0, v = fy - y0;
        auto g = [&](int xx, int yy) { return halo[((size_t)yy * hw + xx) * 3 + ch]; };
        return (g(x0, y0) * (1 - u) + g(x1, y0) * u) * (1 - v) + (g(x0, y1) * (1 - u) + g(x1, y1) * u) * v;
    };
    auto celAt = [&](int x, int y) -> float {
        if (celGlow.empty()) return 0.0f;
        const float fx = clampf((float)x / gq, 0.0f, (float)(gw - 1)), fy = clampf((float)y / gq, 0.0f, (float)(gh - 1));
        const int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, gw - 1), y1 = std::min(y0 + 1, gh - 1);
        const float u = fx - x0, v = fy - y0;
        auto g = [&](int xx, int yy) { return celGlow[(size_t)yy * gw + xx]; };
        return (g(x0, y0) * (1 - u) + g(x1, y0) * u) * (1 - v) + (g(x0, y1) * (1 - u) + g(x1, y1) * u) * v;
    };
    const int bands = std::max(1, std::min(4, P.celBands + 1));
    const bool impact = c.impactNow;
    const uint32_t gseed = c.seed + (uint32_t)K.drawing * 31u;
    const RGB flashCol = mixc(pal.hot, rgb(1, 1, 1), 0.5f);
    wmParallel(H, [&](int ya, int yb) {
        for (int y = ya; y < yb; ++y) {
            PF_Pixel* row = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const float* cp = &F.c[((size_t)y * W + x) * 4];
                const float* ep = &F.e[((size_t)y * W + x) * 3];
                float base[4] = {0, 0, 0, 0};
                if (overPlate && plate.valid() && x < plate.w && y < plate.h) { plate.get(x, y, base); }
                // premultiplied base under the painted film
                float o[3], a;
                const float bA = base[3];
                for (int k = 0; k < 3; ++k) o[k] = cp[k] + (1.0f - cp[3]) * base[k] * bA;
                a = cp[3] + (1.0f - cp[3]) * bA;
                float L[3] = { ep[0], ep[1], ep[2] };
                for (float& v : L) if (!(v == v) || v > 1e6f) v = 0.0f;           // a NaN would bloom over the whole frame
                for (float& v : o) if (!(v == v)) v = 0.0f;
                if (!(a == a)) a = 0.0f;
                if (!c.cel) {
                    for (int k = 0; k < 3; ++k) L[k] += haloAt(x, y, k);
                    if (fl > 0.001f) {
                        const float dx = x - c.X.cx, dy = y - c.X.cy;
                        const float q = (dx * dx + dy * dy) / (fR * fR);
                        const float f = fl * (2.6f / std::pow(1.0f + q, 1.25f) + 0.10f);
                        L[0] += flashCol.r * f; L[1] += flashCol.g * f; L[2] += flashCol.b * f;
                    }
                    const float peak = std::max({L[0], L[1], L[2]});
                    if (peak > 0.84f) { const float spill = (peak - 0.84f) * 0.42f; for (float& v : L) v += spill; }
                    for (int k = 0; k < 3; ++k) o[k] += L[k];
                    for (float& v : o) v = v < 0.80f ? v : 0.80f + 0.20f * (1.0f - std::exp(-(v - 0.80f) / 0.20f));
                    const float lp = std::min(1.0f, std::max({L[0], L[1], L[2]}));
                    a = a + (1.0f - a) * lp;
                    if (P.grain > 0.0f && a > 0.01f) {
                        const float g = photo::grainNoise((uint32_t)x, (uint32_t)y, gseed) * 0.012f * P.grain * a;
                        for (float& v : o) v += g;
                    }
                } else {
                    // flat glow bands from the blurred emitted light, then the drawing
                    const float gv = celAt(x, y) * P.glow;
                    if (gv > 0.02f) {
                        const float q = std::floor(saturate(gv * 1.6f) * bands) / bands;
                        if (q > 0.0f) {
                            const float ga = q * 0.55f * (1.0f - cp[3] * 0.8f);
                            for (int k = 0; k < 3; ++k) o[k] = o[k] * (1.0f - ga) + (&pal.glow.r)[k] * ga;
                            a = a + (1.0f - a) * ga;
                        }
                    }
                    for (int k = 0; k < 3; ++k) o[k] += std::min(0.35f, ep[k]) * 0.6f;
                    if (fl > 0.001f) {
                        const float dx = x - c.X.cx, dy = y - c.X.cy;
                        // hard anime flash: a white disc about the weapon's size inside one accent ring
                        const float v = 1.0f / (1.0f + (dx * dx + dy * dy) / (fRcel * fRcel));
                        const float ring = (v > 0.62f ? 1.0f : v > 0.42f ? 0.8f : 0.0f) * fl;
                        if (ring > 0.0f) {
                            const RGB rc = v > 0.62f ? rgb(1, 1, 1) : mixc(pal.accent, rgb(1, 1, 1), 0.35f);
                            for (int k = 0; k < 3; ++k) o[k] = o[k] * (1.0f - ring) + (&rc.r)[k] * ring;
                            a = a + (1.0f - a) * ring;
                        }
                    }
                }
                if (impact) {
                    // impact frame: everything hot goes white, everything else ink
                    const float l = a > 1e-4f ? (0.3f * o[0] + 0.59f * o[1] + 0.11f * o[2]) / a : 0.0f;
                    const float wv = sstep(0.42f, 0.5f, l) * (a > 0.02f ? 1.0f : 0.0f);
                    for (int k = 0; k < 3; ++k) o[k] = lerpf((&pal.ink.r)[k], 1.0f, wv);
                    a = 1.0f;
                }
                a = saturate(a * (overPlate ? 1.0f : P.opacity));
                PF_Pixel& d = row[x];
                if (a <= 1e-4f) { d.alpha = 0; d.red = d.green = d.blue = 0; continue; }
                const float inv = (overPlate || impact) ? 1.0f : 1.0f / std::max(a, 1e-4f) * P.opacity;
                d.alpha = to8(a);
                if (overPlate || impact) { d.red = to8(o[0]); d.green = to8(o[1]); d.blue = to8(o[2]); }
                else { d.red = to8(o[0] * inv); d.green = to8(o[1] * inv); d.blue = to8(o[2] * inv); }
            }
        }
    });
}

/* ================================================================ render */
// A: the layer the effect is on. Bopt: the Target Layer (may be null).
inline void render(const SwView& Asrc, const SwView* Bopt, Img& dst, const Params& P, const CamAE& cam, Stats* stats = nullptr) {
    const int W = dst.w, H = dst.h;
    if (W <= 0 || H <= 0) return;
    Ctx c(P);
    c.W = W; c.H = H; c.px = std::max(0.25f, P.px); c.seed = P.seed * 2654435761u + 12345u;
    c.cel = isCel(P.style);
    c.pal = paletteFor(P);
    c.C = makeCurve(P);
    c.K = makeClock(P);

    // ---- measure both images (exact SDF, centroid, radius)
    Shape SA, SB;
    measureView(Asrc, SA, P.ds);
    SA.pivX = SA.cpX = 0; SA.pivY = SA.cpY = 0;
    finishShape(SA);
    const bool haveB = Bopt && Bopt->valid();
    if (haveB) {
        measureView(*Bopt, SB, P.ds);
    } else if (P.noTarget == NT_ORB) {
        SB.S = SwShape(); SB.S.W = Asrc.w; SB.S.H = Asrc.h; SB.S.alpha.init(Asrc.w, Asrc.h);
        const float rr = SA.crad * 0.85f;
        for (int y = 0; y < Asrc.h; ++y) for (int x = 0; x < Asrc.w; ++x)
            SB.S.alpha.row(y)[x] = saturate(rr - std::hypot(x - SA.ccx, y - SA.ccy) + 0.5f);
        ztsil::swBuildSdf(SB.S, false, 0.0f, P.ds);
        SB.S.cx = SA.ccx; SB.S.cy = SA.ccy; SB.S.r = rr * 0.7071f;
        SB.S.bx0 = SA.ccx - rr; SB.S.bx1 = SA.ccx + rr; SB.S.by0 = SA.ccy - rr; SB.S.by1 = SA.ccy + rr; SB.S.valid = true;
        SB.synth = true; SB.synthCol = mixc(c.pal.hot, rgb(1, 1, 1), 0.3f);
    } else {
        measureView(Asrc, SB, P.ds);
        SB.flipX = P.noTarget == NT_MIRROR;
    }
    // where B sits on the canvas
    {
        const float rot = P.tRotDeg * kPI / 180.0f;
        SB.cr = std::cos(rot); SB.sr = std::sin(rot);
        SB.pivX = SB.S.cx; SB.pivY = SB.S.cy;
        float sc = std::max(0.01f, P.tScale);
        int fit = P.fit;
        if (!haveB) fit = FT_CENTRE;
        if (fit == FT_FIT && SB.S.r > 1.0f) sc *= SA.S.r / SB.S.r;
        SB.scale = sc;
        if (fit == FT_ASIS) { SB.cpX = SB.S.cx + P.tOffX; SB.cpY = SB.S.cy + P.tOffY; }
        else { SB.cpX = SA.ccx + P.tOffX; SB.cpY = SA.ccy + P.tOffY; }
        if (SB.synth) { SB.scale = 1.0f; SB.cr = 1; SB.sr = 0; SB.cpX = SB.pivX; SB.cpY = SB.pivY; }
        finishShape(SB);
    }
    const Shape* pA = &SA; const Shape* pB = &SB;
    if (c.K.swapAB) std::swap(pA, pB);
    c.A = pA; c.B = pB;
    if (stats) { stats->aRad = SA.crad; stats->bRad = SB.crad; stats->m = c.K.m; stats->e = c.K.e; stats->H = c.K.H; stats->flash = c.K.flash; stats->idle = c.K.idle; }

    const bool aOpaque = SA.S.keyed;
    const bool overPlate = P.composite == CP_OVER || (P.composite == CP_AUTO && aOpaque);

    // ---- idle: the source untouched, or the target at rest
    if (c.K.idle && P.output != OU_FX_ONLY) {
        const Shape& S = c.K.showB ? *c.B : *c.A;
        const bool isSrc = (&S == &SA) && !S.flipX;
        if (isSrc && P.output == OU_FINAL && !P.card3D) {
            for (int y = 0; y < H; ++y) {
                PF_Pixel* d = dst.row(y);
                for (int x = 0; x < W; ++x) {
                    if (x < Asrc.w && y < Asrc.h) { float q[4]; Asrc.get(x, y, q); d[x].alpha = to8(q[3]); d[x].red = to8(q[0]); d[x].green = to8(q[1]); d[x].blue = to8(q[2]); }
                    else { d[x].alpha = d[x].red = d[x].green = d[x].blue = 0; }
                }
            }
            if (Asrc.deep == false && Asrc.base) {   // bit exact copy for 8 bpc
                for (int y = 0; y < std::min(H, Asrc.h); ++y)
                    std::memcpy(dst.row(y), Asrc.base + (size_t)y * Asrc.rowbytes, (size_t)std::min(W, Asrc.w) * sizeof(PF_Pixel));
            }
            return;
        }
    }

    c.X = c.K.idle ? makeMX(*c.A, *c.B, P, c.K.e, c.K.es, 1.0f) : makeMX(*c.A, *c.B, P, c.K.e, c.K.es, c.K.sizeK);
    {
        const float kA = c.K.e < 0.0f ? c.K.sizeK : 1.0f, kB = c.K.e > 1.0f ? c.K.sizeK : 1.0f;
        c.Xa = makeSingle(*c.A, 0, kA); c.Xb = makeSingle(*c.B, 1, kB);
    }
    c.wantBody = P.output != OU_FX_ONLY;
    c.wantFx = P.output == OU_FINAL || P.output == OU_FX_ONLY;
    c.matte = P.output == OU_MATTE;
    if (c.K.idle) c.wantFx = false;
    c.impactNow = c.wantFx && c.cel && P.impact > 0.0f && (P.style == ST_CEL_ENERGY || P.style == ST_CEL_LIGHTNING)
                  && std::fabs(c.K.m - c.K.mf) * c.K.eventSec < (P.impact * 1.1f) / std::max(1.0f, P.fps);

    // ---- working region
    c.rMax = std::max({c.A->crad, c.B->crad, c.X.r});
    const float sizeMax = std::max(1.0f, c.K.sizeK) * (1.0f + P.pop);
    const float fxR = c.wantFx ? (2.3f * c.rMax * std::max(1.0f, P.fxSize) + 0.12f * c.rMax * P.glow * 6.0f) : 4.0f;
    float rx0 = 1e9f, ry0 = 1e9f, rx1 = -1e9f, ry1 = -1e9f;
    auto addDisc = [&](float x, float y, float R) { rx0 = std::min(rx0, x - R); rx1 = std::max(rx1, x + R); ry0 = std::min(ry0, y - R); ry1 = std::max(ry1, y + R); };
    addDisc(c.A->ccx, c.A->ccy, c.A->reach * sizeMax * 1.05f + fxR * 0.5f);
    addDisc(c.B->ccx, c.B->ccy, c.B->reach * sizeMax * 1.05f + fxR * 0.5f);
    addDisc(c.X.cx, c.X.cy, std::max(c.A->reach, c.B->reach) * sizeMax + fxR);
    c.rx0 = std::max(0, (int)std::floor(rx0)); c.ry0 = std::max(0, (int)std::floor(ry0));
    c.rx1 = std::min(W - 1, (int)std::ceil(rx1)); c.ry1 = std::min(H - 1, (int)std::ceil(ry1));

    c.F.reset(W, H);
    c.cov.init(W, H);
    c.acc.init(W, H);

    // ---- body
    if (c.rx0 <= c.rx1 && c.ry0 <= c.ry1) {
        if (P.style == ST_CYBER && !c.K.idle) bodyCyber(c);
        else if (P.style == ST_ASH && !c.K.idle) bodyAsh(c);
        else bodySdf(c);
    }
    // ---- style FX in card space
    if (c.wantFx) {
        switch (P.style) {
            case ST_ENERGY: fxOrbits(c); fxStreaks(c); fxHud(c); break;
            case ST_CYBER: {
                // scan beam across the shapes where the rebuild is right now
                const float top = std::min(c.A->by0, c.B->by0), bot = std::max(c.A->by1, c.B->by1);
                const float sweep = 0.55f * c.C.move();
                const float yN = (c.K.m - c.K.mf) / sweep + 0.5f;
                if (yN > -0.05f && yN < 1.05f) {
                    const float y = top + (bot - top) * yN;
                    const float xL = std::min(c.A->bx0, c.B->bx0) - 0.3f * c.rMax, xR = std::max(c.A->bx1, c.B->bx1) + 0.3f * c.rMax;
                    c.acc.seg(xL, y, xR, y, 1.0f * c.px, 1.0f * c.px, 0, 1);
                    resolveGlow(c, c.pal.hot, 3.0f * P.intensity, 0.0f);
                    c.acc.seg(xL, y, xR, y, 9.0f * c.px, 9.0f * c.px, 0, 1);
                    resolveGlow(c, c.pal.glow, 0.25f * P.intensity, 0.0f);
                }
                fxHud(c);
            } break;
            case ST_FLAME: fxFlameReal(c); break;
            case ST_LIGHTNING: fxBolts(c); break;
            case ST_ASH: break;
            case ST_CEL_ENERGY: fxOrbits(c); fxStreaks(c); break;
            case ST_CEL_FLAME: fxFlameCel(c); break;
            case ST_CEL_LIGHTNING: fxBolts(c); break;
            case ST_CEL_SMOKE: fxSmoke(c); break;
            default: break;
        }
        styleParticles(c);
        if (P.overlay.on) {
            Emitter E = P.overlay;
            if (c.cel && (E.shape == PSH_DOT || E.shape == PSH_STAR)) { /* leave as chosen */ }
            runEmitter(c, E);
        }
    }

    // ---- 3D card, particles, finish
    Card cd = makeCard(P, c.K);
    Film* out = &c.F;
    Film screen; Plane depth, cover;
    if (cd.on) {
        projectCard(cd, cam, c.F, screen, depth, cover);
        out = &screen;
    }
    if (stats) {
        double s = 0; for (float v : c.cov.v) s += v;
        stats->bodyCover = s; stats->particles = (int)c.parts.size();
    }
    stampParts(c, *out, cd.on ? &cd : nullptr, cd.on ? &cam : nullptr, cd.on ? &depth : nullptr, cd.on ? &cover : nullptr);
    if (c.matte) {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* row = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const float a = out->c[((size_t)y * W + x) * 4 + 3];
                row[x].alpha = 255; row[x].red = row[x].green = row[x].blue = to8(a);
            }
        }
        return;
    }
    finishOut(c, *out, Asrc, overPlate && P.output == OU_FINAL, dst);
}

}   // namespace wm
}   // namespace ztfx
