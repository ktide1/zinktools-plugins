/*
 * ZTFX_Physics.h - bone-chain follow-through physics for a cutout layer.
 *
 * Everything ZT Physics does lives here so tests/physics_preview.cpp runs the
 * very same code as the plugin:
 *
 *   1. RIG      physBuildRig()   alpha -> connected shapes -> a bone chain per
 *                                shape (geodesic bands from the root = a medial
 *                                axis without thinning), plus an ownership map.
 *   1b. ARTWORK MOTION           the same detection run on the input as it was
 *                                at past frames (physDetectArt), matched chain
 *                                to chain across time (physArtResolve), so
 *                                motion INSIDE the layer - Puppet pins or any
 *                                effect above this one - drives the roots and
 *                                the unconstrained pose just as a layer move
 *                                does.
 *   2. SIMULATE physSimulate()   world-space particles per joint, re-simulated
 *                                from rest over a settle window every render, so
 *                                the pose is a pure function of the timeline.
 *                                Spine-style inertia / strength / damping / mass
 *                                / wind / gravity at a fixed ~1/120 s step,
 *                                Verlet + root-outward length constraints, bend
 *                                limit, optional collision circle.
 *   3. DEFORM   physDeform()     the artwork is skinned to a Catmull-Rom curve
 *                                through the joints (a moving frame along the
 *                                curve, so a bent chain is ONE smooth curve),
 *                                evaluated on a coarse mesh that is then
 *                                forward-rasterised. A forward mesh is used
 *                                instead of a fixed-point inverse because the
 *                                target bends past 90 degrees, where
 *                                x = p - D(x) stops converging.
 *   4. OVERLAY  physDrawBones()  tapered bones, joint dots, root ring.
 *
 * Units: all geometry is in FULL-RESOLUTION layer pixels; `ds` (the downsample
 * factor) is applied only where the mesh meets the pixel buffers.
 *
 * Portable C++17. No file, network, thread or platform calls.
 */

#pragma once

#include "ZTFX_Common.h"

#include <cctype>
#include <cfloat>
#include <climits>
#include <cstdlib>
#include <deque>
#include <functional>
#include <queue>
#include <utility>

namespace ztphys {

using namespace ztfx;

constexpr int PH_MAXB   = 16;                 // bones per chain
constexpr int PH_MAXJ   = PH_MAXB + 1;        // joints per chain
constexpr int PH_MAXCH  = 24;                 // chains (auto rigging uses at most 12)
constexpr int PH_SUB    = 6;                  // skin samples per bone
constexpr int PH_MAXS   = PH_MAXB * PH_SUB + 1;
constexpr int PH_MANUAL = 4;
constexpr int PH_GRID   = 256;                // analysis grid, longest side
constexpr int PH_MAXBD  = 12;                 // round bodies (auto + manual)
constexpr int PH_RBM    = 4;                  // manual round bodies
constexpr int PH_MAXTR  = PH_MAXCH + PH_MAXBD;   // things tracked through artwork history

enum { PH_SETUP_EVERY = 1, PH_SETUP_LARGEST, PH_SETUP_MANUAL, PH_SETUP_MASKS };
enum { PH_ROOT_TOP = 1, PH_ROOT_BOTTOM, PH_ROOT_LEFT, PH_ROOT_RIGHT, PH_ROOT_POINT };
enum { PH_PV_NONE = 1, PH_PV_SIDE, PH_PV_NOD, PH_PV_CIRCLE, PH_PV_HOP, PH_PV_SHAKE,
       // appended 2026-11-25 (popup order = these values; never reorder)
       PH_PV_CHEST_BOUNCE, PH_PV_BREATHE, PH_PV_WALK_BOB, PH_PV_RUN_BOB, PH_PV_JUMP_LAND,
       PH_PV_DOUBLE_JUMP, PH_PV_HEAD_TURN, PH_PV_HEAD_TILT, PH_PV_DANCE_GROOVE, PH_PV_FIGURE_EIGHT,
       PH_PV_BOUNCE, PH_PV_EARTHQUAKE, PH_PV_IMPACT, PH_PV_RECOIL, PH_PV_WOBBLE_SPIN,
       PH_PV_PENDULUM, PH_PV_SWING_ARC, PH_PV_ZIGZAG, PH_PV_DASH_STOP, PH_PV_WHIP_TURN,
       PH_PV_FLOAT_DRIFT, PH_PV_WATER_BOB, PH_PV_SHIVER, PH_PV_HEARTBEAT, PH_PV_NOD_YES,
       PH_PV_SHAKE_NO, PH_PV_WIND_GUST, PH_PV_STOMP, PH_PV_LEAN, PH_PV_FLINCH,
       PH_PV_BUMPY_ROAD, PH_PV_GALLOP, PH_PV_SQUARE_PATH, PH_PV_TRIANGLE_PATH, PH_PV_SPIRAL,
       PH_PV_POGO, PH_PV_HIP_SHAKE, PH_PV_PUNCH, PH_PV_SPIN_360, PH_PV_WANDER,
       PH_PV_ROCK, PH_PV_HOVER, PH_PV_ELASTIC_POP, PH_PV_TURBULENCE,
       // appended 2026-12-02: adult cycles. Popup order = these values; never reorder.
       // Each one is a different acceleration, so hair, chest and rear jiggle differently.
       PH_PV_BACKSHOTS, PH_PV_SLOW_BACKSHOTS, PH_PV_FAST_BACKSHOTS, PH_PV_DEEP_BACKSHOTS,
       PH_PV_CHEEK_CLAP, PH_PV_GRIND_CIRCLE, PH_PV_COWGIRL, PH_PV_MATING_PRESS,
       PH_PV_PRONE_ROCK, PH_PV_STANDING_REAR, PH_PV_LAP_RIDE, PH_PV_SPANK,
       PH_PV_ORAL_BOB, PH_PV_CLIMAX, PH_PV_SIDE_SPOON, PH_PV_WALL_PRESS,
       PH_PV_ALL_FOURS,
       PH_PV_COUNT_PLUS1 };
enum { PH_LOOP_FREE = 1, PH_LOOP_SEAMLESS, PH_LOOP_ONCE };
#define PH_PV_MENU "None|Sway Side to Side|Nod|Circle|Hop|Shake|"     "Chest Bounce|Breathe|Walk Bob|Run Bob|Jump and Land|"     "Double Jump|Head Turn|Head Tilt|Dance Groove|Figure Eight|"     "Bounce in Place|Earthquake|Impact Hit|Recoil|Wobble Spin|"     "Pendulum|Swing Arc|Zigzag|Dash and Stop|Whip Turn|"     "Float Drift|Bob on Water|Shiver|Heartbeat|Nod Yes|"     "Shake No|Wind Gust|Stomp|Lean|Flinch|"     "Bumpy Road|Gallop|Square Path|Triangle Path|Spiral|"     "Pogo|Hip Shake|Punch|Spin 360|Random Wander|"     "Rock|Hover|Elastic Pop|Turbulence|"     "Backshots|Slow Backshots|Fast Backshots|Deep Backshots|"     "Cheek Clap|Grind Circle|Cowgirl Bounce|Mating Press|"     "Prone Rock|Standing Rear|Lap Ride|Spank|"     "Oral Bob|Climax Pulse|Side Spoon|Wall Press|All Fours"
enum { PH_INF_SHAPE = 1, PH_INF_RADIUS, PH_INF_HANDLES };
// per-chain material (a "[cloth]" tag in a rig mask's name)
enum { PH_MAT_NONE = 0, PH_MAT_HAIR, PH_MAT_CLOTH, PH_MAT_RIBBON, PH_MAT_JELLY, PH_MAT_RUBBER,
       PH_MAT_CHAIN, PH_MAT_TAIL, PH_MAT_STIFF, PH_MAT_COUNT };
constexpr int PH_EXT_CHAINS = 24, PH_EXT_PINS = 16, PH_EXT_BODIES = 8;
enum { PH_COMP_DEFORMED = 1, PH_COMP_BONES, PH_COMP_ONION };
enum { PH_PRESET_COUNT = 11 };
enum { PH_BODY_AUTO = 1, PH_BODY_CHAIN, PH_BODY_ROUND };

// 2D affine: x' = a*x + c*y + tx,  y' = b*x + d*y + ty
struct Xf {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    void apply(float x, float y, float& ox, float& oy) const {
        ox = a * x + c * y + tx; oy = b * x + d * y + ty;
    }
    void applyLin(float x, float y, float& ox, float& oy) const {
        ox = a * x + c * y; oy = b * x + d * y;
    }
};
inline Xf xfInverse(const Xf& m) {
    Xf r;
    float det = m.a * m.d - m.b * m.c;
    if (std::fabs(det) < 1e-9f) return r;            // degenerate: identity
    const float id = 1.0f / det;
    r.a = m.d * id;  r.b = -m.b * id;
    r.c = -m.c * id; r.d = m.a * id;
    r.tx = -(r.a * m.tx + r.c * m.ty);
    r.ty = -(r.b * m.tx + r.d * m.ty);
    return r;
}
inline Xf xfLerp(const Xf& p, const Xf& q, float t) {
    Xf r;
    r.a = lerpf(p.a, q.a, t);   r.b = lerpf(p.b, q.b, t);
    r.c = lerpf(p.c, q.c, t);   r.d = lerpf(p.d, q.d, t);
    r.tx = lerpf(p.tx, q.tx, t); r.ty = lerpf(p.ty, q.ty, t);
    return r;
}

// One frame of the motion that drives the roots.
struct PhysMotion {
    Xf    m;                  // layer (full-res px) -> world (comp px)
    float dx = 0, dy = 0;     // driver point, full-res layer px
};

struct PhysArtHistory;
struct PhysTrackHistory;
struct PhysPinHistory;

// samples[0] is W frames before the evaluated time, samples[n-1] is the
// evaluated time itself (n = Settle Window + 1).
struct PhysInput {
    const PhysMotion* samples = nullptr;
    int    nSamples = 0;
    float  fps = 24.0f;
    double timeSec = 0.0;     // evaluated (already hold-quantised) time
    const PhysArtHistory* art = nullptr;   // optional: the artwork at past frames
    const PhysTrackHistory* track = nullptr; // optional: the same for a drawn (mask) rig
    const PhysPinHistory* pins = nullptr;    // optional: Puppet pins over the window (wins over both)
    int subdivisions = 1;                   // transform and driver samples per timeline frame
};

// Collide With Layer: a coarse signed distance field of another layer's alpha,
// positive outside the body, negative inside, in THIS layer's full-res px.
// toGrid maps this layer's full-res px to grid cells (the body rides with the
// layer, like the collision circle).
struct PhysSdf {
    int w = 0, h = 0;
    Xf toGrid;
    float pxPerCell = 1.0f;
    std::vector<float> d;                 // cells, signed distance in cells
    float at(float gx, float gy) const {  // bilinear, clamped
        gx = std::min(std::max(gx, 0.0f), (float)(w - 1));
        gy = std::min(std::max(gy, 0.0f), (float)(h - 1));
        const int x0 = std::min((int)gx, w - 2 < 0 ? 0 : w - 2), y0 = std::min((int)gy, h - 2 < 0 ? 0 : h - 2);
        const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
        const float fx = gx - (float)x0, fy = gy - (float)y0;
        const float a = d[(size_t)y0 * w + x0], b = d[(size_t)y0 * w + x1];
        const float c = d[(size_t)y1 * w + x0], e = d[(size_t)y1 * w + x1];
        return (a + (b - a) * fx) + ((c + (e - c) * fx) - (a + (b - a) * fx)) * fy;
    }
    // signed distance (px) and outward normal (layer px) at a layer-space point
    bool sample(float lx, float ly, float& dist, float& nx, float& ny) const {
        if (w < 2 || h < 2) return false;
        float gx, gy;
        toGrid.apply(lx, ly, gx, gy);
        const float c = at(gx, gy);
        const float ddx = at(gx + 1.0f, gy) - at(gx - 1.0f, gy);
        const float ddy = at(gx, gy + 1.0f) - at(gx, gy - 1.0f);
        // grid gradient -> layer gradient (transpose of the linear part)
        float lgx = toGrid.a * ddx + toGrid.b * ddy, lgy = toGrid.c * ddx + toGrid.d * ddy;
        const float gl = std::sqrt(lgx * lgx + lgy * lgy);
        if (gl < 1e-6f) { nx = 0.0f; ny = -1.0f; } else { nx = lgx / gl; ny = lgy / gl; }
        dist = c * pxPerCell;
        return true;
    }
    // Build from an alpha grid (1 = inside). Two-pass chamfer (3-4) distance.
    void build(const std::vector<unsigned char>& inside, int W, int H) {
        w = W; h = H;
        d.assign((size_t)W * H, 0.0f);
        if (W < 2 || H < 2) return;
        const float BIG = 1e9f;
        std::vector<float> dOut((size_t)W * H), dIn((size_t)W * H);
        auto pass = [&](std::vector<float>& D, bool wantInside) {
            for (int i = 0; i < W * H; ++i) D[(size_t)i] = ((inside[(size_t)i] != 0) == wantInside) ? 0.0f : BIG;
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x) {
                    float& v = D[(size_t)y * W + x];
                    if (x > 0) v = std::min(v, D[(size_t)y * W + x - 1] + 1.0f);
                    if (y > 0) {
                        v = std::min(v, D[(size_t)(y - 1) * W + x] + 1.0f);
                        if (x > 0) v = std::min(v, D[(size_t)(y - 1) * W + x - 1] + 1.4142f);
                        if (x < W - 1) v = std::min(v, D[(size_t)(y - 1) * W + x + 1] + 1.4142f);
                    }
                }
            for (int y = H - 1; y >= 0; --y)
                for (int x = W - 1; x >= 0; --x) {
                    float& v = D[(size_t)y * W + x];
                    if (x < W - 1) v = std::min(v, D[(size_t)y * W + x + 1] + 1.0f);
                    if (y < H - 1) {
                        v = std::min(v, D[(size_t)(y + 1) * W + x] + 1.0f);
                        if (x < W - 1) v = std::min(v, D[(size_t)(y + 1) * W + x + 1] + 1.4142f);
                        if (x > 0) v = std::min(v, D[(size_t)(y + 1) * W + x - 1] + 1.4142f);
                    }
                }
        };
        pass(dOut, true);    // distance to the nearest inside cell
        pass(dIn, false);    // distance to the nearest outside cell
        for (size_t i = 0; i < d.size(); ++i)
            d[i] = inside[i] ? -(dIn[i] - 0.5f) : (dOut[i] - 0.5f);
    }
};

struct PhysParams {
    bool anchorMotion = false;                  // AE enables Fixed Anchors for new instances
    int   preset = 1;
    float amount = 1.0f;

    // chains
    int   setup = PH_SETUP_EVERY;
    int   maxChains = 8;
    int   bones = 6;
    int   rootSide = PH_ROOT_TOP;
    float rootPtX = 0, rootPtY = 0;       // full-res layer px
    float alphaThresh = 0.20f;
    float minShape = 0.0005f;             // fraction of the layer area
    float rootDepth = 0.04f;              // fraction of the shape's extent
    bool  manOn[PH_MANUAL] = { false, false, false, false };
    float manRx[PH_MANUAL] = { 0, 0, 0, 0 }, manRy[PH_MANUAL] = { 0, 0, 0, 0 };
    float manTx[PH_MANUAL] = { 0, 0, 0, 0 }, manTy[PH_MANUAL] = { 0, 0, 0, 0 };

    // round bodies: a round form is ONE mass on a spring under a dome, so it
    // keeps its volume instead of creasing like a bent chain
    int   bodyType = PH_BODY_AUTO;
    float roundRatio = 1.6f;              // length / mean width below this = round
    float roundAmount = 1.0f;
    float bulge = 0.3f;
    float profile = 0.6f;
    float coreSize = 0.2f;
    float squash = 0.35f;
    float keepVolume = 1.0f;
    float wobble = 0.4f;
    float rimHold = 0.45f;                // 1 = the outline never moves, 0 = the whole form travels
    float skirt = 0.8f;                   // soft skirt outside the rim, in radii
    bool  rbOn[PH_RBM] = { false, false, false, false };
    float rbX[PH_RBM] = { 0, 0, 0, 0 }, rbY[PH_RBM] = { 0, 0, 0, 0 }, rbR[PH_RBM] = { 80, 80, 80, 80 };

    // physics
    float inertia = 0.50f;
    float strength = 0.50f;
    float shapeHold = 0.50f;
    float damping = 0.60f;
    float mass = 1.0f;
    float tipWeight = 0.5f;
    float tipLoose = 0.45f;
    float falloffCurve = 1.0f;
    float stretch = 0.0f;
    float bendLimit = 30.0f * kPI / 180.0f;
    float gravity = 0.0f;
    float gravDir = kPI;                  // AE angle, 180 = down
    int   window = 48;
    int   hold = 1;
    float stagger = 1.0f;                 // frames
    float variation = 0.2f;
    int   seed = 1;

    // motion
    float motionScale = 1.0f;
    float rotResp = 1.0f;
    float artSmooth = 0.5f;               // artwork-motion jitter deadband, 0..1
    int   pvMode = PH_PV_NONE;
    float pvAmount = 120.0f;              // full-res px
    float pvSpeed = 1.0f;
    int   pvLoop = PH_LOOP_FREE;            // Free / Seamless Loop / Once
    float pvLoopLen = 2.0f;               // seconds (Seamless Loop)
    float pvStart = 0.0f;                 // seconds (Seamless Loop phase, Once start)

    // sway
    float swStrength = 0.0f;                // radians
    float swBend = 1.0f;
    float swTipBoost = 0.5f;
    float swSpeed = 0.6f;                 // Hz
    float swLag = 0.5f;                   // cycles of delay root -> tip
    float swCurl = 0.0f;                  // radians
    float swPhaseVar = 0.5f;

    // wind
    float windDir = kPI * 0.5f;           // AE angle, 90 = blowing right
    float windForce = 0.0f;
    float gust = 0.3f;
    float gustSpeed = 0.8f;
    float gustTravel = 1.0f;

    // collision
    bool  collide = false;
    float colX = 0, colY = 0, colR = 80.0f;

    // v3 forces (2026-12-01). Every default leaves the solve exactly as before.
    float simSpeed = 1.0f;                // physics clock rate (0.1 slow-mo .. 4 fast)
    float airDrag = 0.0f;                 // 0..2: bones stream behind fast world motion
    float windSwirl = 0.0f;               // 0..1: wind direction wanders with the gusts
    bool  floorOn = false;
    float floorX = 0, floorY = 0;         // layer px, a point on the floor line
    float floorAng = 0.0f;                // radians, 0 = level; "up" is the free side
    float floorBounce = 0.2f;             // 0..1
    const PhysSdf* colSdf = nullptr;      // Collide With Layer: signed distance (px) of the body's alpha
    float colMargin = 6.0f;               // px kept between joints and that body
    bool  targetOn = false;
    float targetX = 0, targetY = 0;       // layer px
    float targetStrength = 0.4f;          // 0..2
    float poseMix = 1.0f;                 // Ease In: 0 = rest pose, 1 = full physics

    // deformation
    int   influence = PH_INF_SHAPE;
    float radius = 120.0f;
    float radFalloff = 1.5f;
    float rootBlend = 0.20f;
    float volume = 0.0f;
    float feather = 24.0f;                // px
    float meshPx = 8.0f;
    float handleFalloff = 2.5f;           // rig handles: weight = 1 / distance^falloff
    float handleReach = 500.0f;           // px through the artwork
    float pinSoft = 30.0f;                // px: how far a pin's hold fades (non-handle modes)
    float anchorFeather = 0.0f;           // px: the root fade starts this far BEHIND the anchor (0 = hard edge, as before)
    int anchorFade = 1;                   // 1 Smooth (as before) | 2 Softer | 3 Long Tail | 4 Linear

    // output
    bool  showBones = false;
    float boneR = 255, boneG = 120, boneB = 125;
    float boneSize = 1.0f;
    float boneOpacity = 0.9f;
    float dimArt = 0.55f;
    int   composite = PH_COMP_DEFORMED;
    float mix = 1.0f;
};

// ------------------------------------------------------------------ presets
// A preset scales / offsets the physics and sway values; the individual
// controls stay live on top of it.
struct PhysPreset {
    float inertiaMul, strengthMul, dampMul, massMul, tipWeightAdd, tipLooseMul,
          bendMul, stretchAdd, gravityAdd, swayMul, swaySpeedMul, swayLagMul,
          curlAdd, windAdd, gustAdd, swayAdd;   // swayAdd in degrees
};
inline const PhysPreset& physPresetTable(int preset) {
    static const PhysPreset T[PH_PRESET_COUNT] = {
        // inert str   damp  mass  tipW  loose bend  strch grav  sway  speed lag   curl   wind  gust
        { 1.00f, 1.00f, 1.00f, 1.0f, 0.0f, 1.0f, 1.0f, 0.00f, 0.00f, 1.0f, 1.0f, 1.0f, 0.00f, 0.00f, 0.0f, 0.0f },  // Hair Strand
        { 1.00f, 0.55f, 1.35f, 2.2f, 1.0f, 0.7f, 0.6f, 0.00f, 0.00f, 0.5f, 0.7f, 0.8f, 0.00f, 0.00f, 0.0f, 0.0f },  // Heavy Braid
        { 1.00f, 0.50f, 0.70f, 0.6f, 0.0f, 1.3f, 1.6f, 0.00f, 0.00f, 1.7f, 1.2f, 2.0f, 0.00f, 0.00f, 0.3f, 0.0f },  // Ribbon
        { 0.90f, 1.25f, 0.90f, 1.2f, 0.0f, 1.0f, 1.2f, 0.00f, 0.00f, 2.2f, 0.6f, 1.6f, 0.45f, 0.00f, 0.0f, 0.0f },  // Tail
        { 1.00f, 0.45f, 1.50f, 1.6f, 0.5f, 1.1f, 0.8f, 0.00f, 0.00f, 1.0f, 0.6f, 2.4f, 0.00f, 0.08f, 0.4f, 0.0f },  // Cape / Cloth Strip
        { 1.10f, 0.12f, 0.35f, 1.4f, 2.0f, 0.3f, 2.5f, 0.00f, 0.80f, 0.0f, 1.0f, 1.0f, 0.00f, 0.00f, 0.0f, 0.0f },  // Earring / Charm
        { 0.80f, 2.60f, 0.55f, 0.5f, 0.0f, 0.7f, 0.5f, 0.00f, 0.00f, 0.3f, 2.5f, 0.6f, 0.00f, 0.00f, 0.0f, 0.0f },  // Antenna
        { 1.00f, 1.50f, 0.22f, 0.8f, 0.5f, 1.0f, 1.3f, 0.30f, 0.00f, 1.2f, 1.7f, 1.0f, 0.00f, 0.00f, 0.0f, 4.0f },  // Jelly Wobble
        { 1.00f, 0.80f, 1.00f, 1.0f, 0.0f, 1.0f, 1.0f, 0.00f, 0.00f, 1.8f, 0.7f, 1.4f, 0.00f, 0.10f, 0.5f, 5.0f },  // Gentle Breeze
        { 1.00f, 0.70f, 0.80f, 0.8f, 0.0f, 1.2f, 1.3f, 0.00f, 0.00f, 2.6f, 1.7f, 1.6f, 0.00f, 0.45f, 0.9f, 9.0f },  // Windy
        { 1.15f, 0.30f, 2.80f, 2.0f, 0.0f, 1.2f, 1.2f, 0.00f, 0.00f, 2.2f, 0.35f, 2.2f, 0.10f, 0.00f, 0.2f, 7.0f }, // Underwater
    };
    if (preset < 1) preset = 1;
    if (preset > PH_PRESET_COUNT) preset = PH_PRESET_COUNT;
    return T[preset - 1];
}
inline PhysParams physApplyPreset(const PhysParams& in) {
    PhysParams P = in;
    const PhysPreset& S = physPresetTable(in.preset);
    P.inertia    = clampf(in.inertia * S.inertiaMul, 0.0f, 1.0f);
    P.strength   = clampf(in.strength * S.strengthMul, 0.0f, 2.0f);
    P.shapeHold  = clampf(in.shapeHold * std::sqrt(S.strengthMul), 0.0f, 2.0f);
    P.damping    = clampf(in.damping * S.dampMul, 0.0f, 3.0f);
    P.mass       = clampf(in.mass * S.massMul, 0.1f, 20.0f);
    P.tipWeight  = in.tipWeight + S.tipWeightAdd;
    P.tipLoose   = clampf(in.tipLoose * S.tipLooseMul, 0.0f, 0.97f);
    P.bendLimit  = clampf(in.bendLimit * S.bendMul, 0.02f, kPI);
    P.stretch    = clampf(in.stretch + S.stretchAdd, 0.0f, 1.0f);
    P.gravity    = in.gravity + S.gravityAdd;
    // additive on purpose: Sway Strength defaults to 0, and a breeze preset
    // that only multiplied it would do nothing
    P.swStrength = in.swStrength * S.swayMul + S.swayAdd * kPI / 180.0f;
    P.swSpeed    = in.swSpeed * S.swaySpeedMul;
    P.swLag      = in.swLag * S.swayLagMul;
    P.swCurl     = in.swCurl + S.curlAdd;
    P.windForce  = in.windForce + S.windAdd;
    P.gust       = clampf(in.gust + S.gustAdd, 0.0f, 2.0f);
    return P;
}

// --------------------------------------------------------------------- rig
struct PhysChain {
    int   n = 0;                           // joints (bones + 1)
    float rx[PH_MAXJ], ry[PH_MAXJ];        // rest joints, full-res layer px
    float reachRatio = 0;                  // named part influence, relative to length
    float radPx = 0;                       // [r=px]: nothing farther than this from the bone moves (0 = off)
    float len = 0;                         // rest length
    int   label = -1;                      // ownership label, -1 = by radius
    float phase = 0, kMul = 1, mMul = 1, stagger = 0;
    float inMul = 1, dMul = 1, looseMul = 1, bendMul = 1;   // material multipliers
};

// A round body: an ellipse fitted to a round shape (or placed by hand).
struct PhysBody {
    float cx = 0, cy = 0;                  // centre, full-res layer px
    float ex = 1, ey = 0;                  // unit major axis
    float ra = 1, rb = 1;                  // radii along / across that axis
    float tx = 0, ty = 0;                  // the point artwork motion is read from
    int   label = -1;                      // ownership label, -1 = everything inside
    float kMul = 1, mMul = 1;
    float inMul = 1, dMul = 1, stagger = 0;
    bool  press = false;                   // [press]: pushes on touching round bodies that press too
};

// ---------------------------------------------------------- rig from outside
// A rig handed in as plain data (the Rig Editor stores it as masks on the
// layer; the plugin reads them with AEGP, the preview harness builds them by
// hand). Everything in full-resolution layer pixels.
struct PhysExtChain {
    float reachRatio = 0;
    float radPx = 0;                       // [r=px] influence radius, 0 = off
    int   n = 0;
    float x[PH_MAXJ], y[PH_MAXJ];          // joints in order, [0] = root
    int   material = PH_MAT_NONE;
    float strengthMul = 1.0f;
    float delay = -1.0f;                   // frames; < 0 = the effect's own stagger
};
struct PhysExtPin {
    float cx = 0, cy = 0, rad = 0;         // centre and mean radius (rad 0 = a point)
    std::vector<float> px, py;             // outline polygon
};
struct PhysExtBody {
    float cx = 0, cy = 0, ex = 1, ey = 0, ra = 1, rb = 1;
    int   material = PH_MAT_NONE;
    float strengthMul = 1.0f;
    bool  press = false;                   // [press]
};
// A rigid object ("ZT Rigid"): everything inside the outline moves as ONE
// piece with the bone segment that holds it - a sword in a hand never bends.
struct PhysExtRigid {
    std::vector<float> px, py;             // outline polygon
    float cx = 0, cy = 0;                  // centroid
    int   chain = -1;                      // [bone=N] (stored 0-based), -1 = nearest
    int   seg = -1;                        // [seg=K]  (stored 0-based), -1 = nearest
    float feather = -1.0f;                 // [f=px] soft edge, < 0 = automatic
};
struct PhysExtRig {
    std::vector<PhysExtChain> chains;
    std::vector<PhysExtPin> pins;
    std::vector<PhysExtBody> bodies;
    std::vector<PhysExtRigid> rigids;
    bool empty() const { return chains.empty() && pins.empty() && bodies.empty() && rigids.empty(); }
};

// multipliers a material puts on the effect's own settings
struct PhysMaterial { float inertia, strength, damping, mass, tipLoose, bend; };
inline const PhysMaterial& physMaterial(int m) {
    static const PhysMaterial T[PH_MAT_COUNT] = {
        { 1.00f, 1.00f, 1.00f, 1.0f, 1.0f, 1.0f },    // none  - the effect's own settings
        { 1.00f, 1.00f, 1.00f, 1.0f, 1.0f, 1.0f },    // hair
        { 1.00f, 0.45f, 1.50f, 1.6f, 1.1f, 0.8f },    // cloth
        { 1.00f, 0.50f, 0.70f, 0.6f, 1.3f, 1.6f },    // ribbon
        { 1.10f, 0.55f, 0.30f, 0.9f, 1.2f, 1.5f },    // jelly  - soft, rings for a long time
        { 0.90f, 1.80f, 0.45f, 0.9f, 0.8f, 1.1f },    // rubber - snappy, bouncy
        { 1.15f, 0.25f, 0.50f, 2.2f, 0.5f, 2.5f },    // chain  - heavy, loose links
        { 0.90f, 1.25f, 0.90f, 1.2f, 1.0f, 1.2f },    // tail
        { 0.55f, 2.80f, 1.30f, 0.6f, 0.4f, 0.4f },    // stiff
    };
    if (m < 0 || m >= PH_MAT_COUNT) m = 0;
    return T[m];
}

// One vertex of a mask path. Tangents are RELATIVE to the vertex (as After
// Effects stores them); all zero = a straight corner.
struct PhysMaskVert { float x, y, inx, iny, outx, outy; };

namespace detail {
inline void resamplePolyline(const std::vector<float>& x, const std::vector<float>& y,
                             int n, float* ox, float* oy);
inline void flattenMask(const PhysMaskVert* v, int n, bool closed, int perSeg,
                        std::vector<float>& ox, std::vector<float>& oy, bool& curved) {
    ox.clear(); oy.clear(); curved = false;
    if (n <= 0) return;
    const int nSeg = closed ? n : n - 1;
    for (int sgm = 0; sgm < nSeg; ++sgm) {
        const PhysMaskVert& a = v[sgm];
        const PhysMaskVert& b = v[(sgm + 1) % n];
        const bool straight = std::fabs(a.outx) + std::fabs(a.outy) + std::fabs(b.inx) + std::fabs(b.iny) < 1e-3f;
        if (!straight) curved = true;
        const int steps = straight ? 1 : perSeg;
        for (int k = 0; k < steps; ++k) {
            const float u = (float)k / (float)steps, iu = 1.0f - u;
            const float w0 = iu * iu * iu, w1 = 3.0f * iu * iu * u, w2 = 3.0f * iu * u * u, w3 = u * u * u;
            ox.push_back(a.x * w0 + (a.x + a.outx) * w1 + (b.x + b.inx) * w2 + b.x * w3);
            oy.push_back(a.y * w0 + (a.y + a.outy) * w1 + (b.y + b.iny) * w2 + b.y * w3);
        }
    }
    if (!closed) { ox.push_back(v[n - 1].x); oy.push_back(v[n - 1].y); }
}
} // namespace detail

/*
 * Turn one mask into a rig element by its NAME. Returns false when the name is
 * not a rig mask (the mask is then simply ignored).
 *
 *   prefix (case-insensitive; spaces, '_' and '-' are ignored):
 *     "ZT Bone"   a chain. Vertices in order are the joints, first = root.
 *                 Closed paths are read as open (no closing segment).
 *                   2 straight vertices  -> subdivided into `bones` bones
 *                   3+ straight vertices -> the vertices ARE the joints
 *                                           (more than 17: resampled evenly to 17)
 *                   any curved segment   -> the curve is sampled and resampled
 *                                           evenly to max(vertices, bones + 1) joints
 *     "ZT Pin"    a pinned region (the path is closed for you). One vertex or
 *                 a tiny path = a point pin.
 *     "ZT Round"  a round body: centre = centroid of the outline, radii from
 *                 the ellipse fitted to it.
 *     "ZT Rigid"  (or "ZT Object") a rigid object: everything inside the
 *                 outline moves as one piece with the bone segment holding it
 *                 (a weapon in a hand). [bone=N] picks the Nth "ZT Bone" mask,
 *                 [seg=K] its Kth bone; without them the nearest bone is used.
 *                 [f=px] softens the edge. With no bones at all it simply
 *                 never deforms.
 *   tags, anywhere in the name, each in its own square brackets:
 *     [r=120]   (ZT Bone) influence radius in px: pixels farther than this
 *               from the bone do not move with it
 *     [hair] [cloth] [ribbon] [jelly] [rubber] [chain] [tail] [stiff]
 *     [s=1.5]   strength multiplier (0.05 .. 20)
 *     [d=4]     this chain's delay in frames (0 .. 12), replacing Stagger
 *     [press]   (ZT Round) touching round bodies that all press push on each
 *               other instead of passing through
 */
inline bool physAddMask(PhysExtRig& E, const char* name, const PhysMaskVert* v, int n,
                        bool closed, int bones) {
    if (!name || !v || n < 1) return false;
    // lower-case; keep a squeezed copy for the prefix test
    char low[160], sq[160];
    int nl = 0, ns = 0;
    for (const char* c = name; *c && nl < 158; ++c) {
        const char ch = (char)std::tolower((unsigned char)*c);
        low[nl++] = ch;
        if (ch != ' ' && ch != '_' && ch != '-' && ch != '\t') sq[ns++] = ch;
    }
    low[nl] = 0; sq[ns] = 0;
    int kind = 0;
    if (!std::strncmp(sq, "ztbone", 6)) kind = 1;
    else if (!std::strncmp(sq, "ztpin", 5)) kind = 2;
    else if (!std::strncmp(sq, "ztround", 7)) kind = 3;
    else if (!std::strncmp(sq, "ztrigid", 7) || !std::strncmp(sq, "ztobject", 8)) kind = 4;
    if (!kind) return false;

    int material = PH_MAT_NONE; float sMul = 1.0f, delay = -1.0f, reachRatio = 0, radPx = 0, feather = -1.0f;
    int boneTag = -1, segTag = -1;
    bool press = false;
    static const char* kMat[PH_MAT_COUNT] = { "", "hair", "cloth", "ribbon", "jelly", "rubber", "chain", "tail", "stiff" };
    for (const char* c = low; *c; ++c) {
        if (*c != '[') continue;
        const char* e = std::strchr(c, ']');
        if (!e) break;
        char tag[32]; int nt = 0;
        for (const char* q = c + 1; q < e && nt < 30; ++q) if (*q != ' ') tag[nt++] = *q;
        tag[nt] = 0;
        if (tag[0] == 's' && tag[1] == '=') sMul = clampf((float)std::atof(tag + 2), 0.05f, 20.0f);
        else if (!std::strncmp(tag, "reach=", 6)) reachRatio = clampf((float)std::atof(tag + 6), 0.05f, 2.0f);
        else if (tag[0] == 'd' && tag[1] == '=') delay = clampf((float)std::atof(tag + 2), 0.0f, 12.0f);
        else if (tag[0] == 'r' && tag[1] == '=') radPx = clampf((float)std::atof(tag + 2), 0.0f, 20000.0f);
        else if (tag[0] == 'f' && tag[1] == '=') feather = clampf((float)std::atof(tag + 2), 0.0f, 500.0f);
        else if (!std::strncmp(tag, "bone=", 5)) boneTag = std::max(0, std::atoi(tag + 5)) - 1;
        else if (!std::strncmp(tag, "seg=", 4)) segTag = std::max(0, std::atoi(tag + 4)) - 1;
        else if (!std::strcmp(tag, "press")) press = true;
        else for (int m = 1; m < PH_MAT_COUNT; ++m) if (!std::strcmp(tag, kMat[m])) material = m;
        c = e;
    }
    bones = std::min(PH_MAXB, std::max(2, bones));
    std::vector<float> fx, fy;
    bool curved = false;

    if (kind == 1) {
        if (n < 2 || (int)E.chains.size() >= PH_EXT_CHAINS) return false;
        detail::flattenMask(v, n, false, 16, fx, fy, curved);
        PhysExtChain C;
        if (!curved && n >= 3 && n <= PH_MAXJ) {
            C.n = n;
            for (int j = 0; j < n; ++j) { C.x[j] = v[j].x; C.y[j] = v[j].y; }
        } else {
            int J = (!curved && n == 2) ? bones + 1 : std::max(n, bones + 1);
            J = std::min(PH_MAXJ, std::max(3, J));
            C.n = J;
            detail::resamplePolyline(fx, fy, J, C.x, C.y);
        }
        float len = 0;
        for (int j = 1; j < C.n; ++j) len += std::sqrt((C.x[j] - C.x[j - 1]) * (C.x[j] - C.x[j - 1]) + (C.y[j] - C.y[j - 1]) * (C.y[j] - C.y[j - 1]));
        if (len < 2.0f) return false;
        C.material = material; C.strengthMul = sMul; C.delay = delay; C.reachRatio = reachRatio;
        C.radPx = radPx;
        E.chains.push_back(C);
        if (reachRatio > 0 && (int)E.pins.size() < PH_EXT_PINS) {
            PhysExtPin root;
            root.cx = C.x[0]; root.cy = C.y[0]; root.rad = std::max(2.0f, len * 0.025f);
            E.pins.push_back(root);
        }
        return true;
    }
    detail::flattenMask(v, n, true, 12, fx, fy, curved);
    if (fx.empty()) return false;
    // length-weighted centroid and covariance of the outline
    double sw = 0, mx = 0, my = 0;
    const size_t m = fx.size();
    std::vector<double> wl(m, 1.0);
    if (m > 1) for (size_t i = 0; i < m; ++i) {
        const size_t a = (i + m - 1) % m, b = (i + 1) % m;
        wl[i] = 0.5 * (std::sqrt((double)(fx[i] - fx[a]) * (fx[i] - fx[a]) + (double)(fy[i] - fy[a]) * (fy[i] - fy[a])) +
                       std::sqrt((double)(fx[b] - fx[i]) * (fx[b] - fx[i]) + (double)(fy[b] - fy[i]) * (fy[b] - fy[i])));
        if (wl[i] <= 0) wl[i] = 1e-6;
    }
    for (size_t i = 0; i < m; ++i) { sw += wl[i]; mx += wl[i] * fx[i]; my += wl[i] * fy[i]; }
    mx /= sw; my /= sw;
    double cxx = 0, cxy = 0, cyy = 0, rsum = 0;
    for (size_t i = 0; i < m; ++i) {
        const double dx = fx[i] - mx, dy = fy[i] - my;
        cxx += wl[i] * dx * dx; cxy += wl[i] * dx * dy; cyy += wl[i] * dy * dy;
        rsum += wl[i] * std::sqrt(dx * dx + dy * dy);
    }
    cxx /= sw; cxy /= sw; cyy /= sw; rsum /= sw;
    if (kind == 4) {
        if (E.rigids.size() >= 32 || fx.size() < 3) return false;
        PhysExtRigid G;
        G.px = fx; G.py = fy; G.cx = (float)mx; G.cy = (float)my;
        G.chain = boneTag; G.seg = segTag; G.feather = feather;
        E.rigids.push_back(G);
        return true;
    }
    if (kind == 2) {
        if ((int)E.pins.size() >= PH_EXT_PINS) return false;
        PhysExtPin Pn;
        Pn.cx = (float)mx; Pn.cy = (float)my; Pn.rad = (float)rsum;
        Pn.px = fx; Pn.py = fy;
        E.pins.push_back(Pn);
        return true;
    }
    if ((int)E.bodies.size() >= PH_EXT_BODIES || rsum < 2.0) return false;
    const double tr = cxx + cyy, df = std::sqrt(std::max(0.0, (cxx - cyy) * (cxx - cyy) * 0.25 + cxy * cxy));
    const double l1 = std::max(1e-6, tr * 0.5 + df), l2 = std::max(1e-6, tr * 0.5 - df);
    double ax = 1, ay = 0;
    if (l1 > l2 * 1.08) {
        ax = cxy; ay = l1 - cxx;
        if (std::fabs(ax) + std::fabs(ay) < 1e-9) { ax = l1 - cyy; ay = cxy; }
        const double al = std::sqrt(ax * ax + ay * ay);
        if (al > 1e-12) { ax /= al; ay /= al; } else { ax = 1; ay = 0; }
    }
    PhysExtBody B;
    B.cx = (float)mx; B.cy = (float)my; B.ex = (float)ax; B.ey = (float)ay;
    // points spread along an ellipse's outline have variance a^2 / 2 on each axis
    B.ra = (float)std::sqrt(2.0 * l1);
    B.rb = (float)std::sqrt(2.0 * (l1 > l2 * 1.08 ? l2 : l1));
    B.material = material; B.strengthMul = sMul; B.press = press;
    E.bodies.push_back(B);
    return true;
}

struct PhysPin { float cx = 0, cy = 0, rad = 0; };
// a rigid object resolved against the rig: bound to chain/seg at parameter t
struct PhysRigid {
    std::vector<float> px, py;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // outline bounds
    int   chain = -1, seg = 0;             // chain -1 = follows the layer only
    float t = 0;                           // anchor along the segment, 0..1
    float feather = -1.0f;
};



struct PhysRig {
    int   aw = 0, ah = 0;                  // analysis grid
    float cell = 1;                        // full-res px per analysis cell
    float fullW = 0, fullH = 0;            // full-res layer size
    std::vector<int16_t> label;            // per cell: owning chain or -1
    int   nChains = 0;
    int   nShapes = 0;                     // shapes found (before Max Chains)
    PhysChain ch[PH_MAXCH];
    int   nBodies = 0;
    PhysBody bd[PH_MAXBD];
    // rig handles
    bool  fromMasks = false;               // chains came from the outside rig
    bool  handleMode = false;              // influence = geodesic handle blend
    std::vector<PhysPin> pins;
    std::vector<PhysRigid> rigids;
    int   nFields = 0;                    // per chain (handle mode), then one for all pins
    int   pinField = -1;
    std::vector<float> hdist;              // nFields * (aw*ah): distance through the artwork, px
};

struct PhysPose {
    float px[PH_MAXCH][PH_MAXJ], py[PH_MAXCH][PH_MAXJ];   // posed joints (layer, full-res)
    float tx[PH_MAXCH][PH_MAXJ], ty[PH_MAXCH][PH_MAXJ];   // target pose, same space
    Xf    preview;                                         // rigid preview motion at the evaluated time
    float box[PH_MAXBD], boy[PH_MAXBD];                    // round bodies: offset of the mass, layer px
};

struct PhysStats {
    bool  identity = false;      // output was a straight copy of the input
    float maxDisp = 0;           // largest mesh-node displacement, px (buffer)
    float maxJump = 0;           // largest neighbour-node displacement step / node spacing
    int   trisDrawn = 0;
};

namespace detail {

inline float wrapPi(float a) {
    while (a > kPI) a -= 2.0f * kPI;
    while (a < -kPI) a += 2.0f * kPI;
    return a;
}

// Resample a polyline to n points at equal arc length.
inline void resamplePolyline(const std::vector<float>& x, const std::vector<float>& y,
                             int n, float* ox, float* oy) {
    const int m = (int)x.size();
    std::vector<float> acc((size_t)m, 0.0f);
    for (int i = 1; i < m; ++i)
        acc[i] = acc[i - 1] + std::sqrt((x[i] - x[i - 1]) * (x[i] - x[i - 1]) +
                                        (y[i] - y[i - 1]) * (y[i] - y[i - 1]));
    const float total = acc[m - 1];
    int seg = 0;
    for (int k = 0; k < n; ++k) {
        const float s = total * (float)k / (float)(n - 1);
        while (seg < m - 2 && acc[seg + 1] < s) ++seg;
        const float span = acc[seg + 1] - acc[seg];
        const float t = span > 1e-6f ? clampf((s - acc[seg]) / span, 0.0f, 1.0f) : 0.0f;
        ox[k] = lerpf(x[seg], x[seg + 1], t);
        oy[k] = lerpf(y[seg], y[seg + 1], t);
    }
}

// 8-connected geodesic distance inside one component (cells with comp[i]==id).
inline void geodesic(const std::vector<int>& comp, int id, int aw, int ah,
                     const std::vector<int>& seeds, std::vector<float>& dist) {
    typedef std::pair<float, int> QE;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE> > pq;
    for (size_t k = 0; k < seeds.size(); ++k) {
        dist[(size_t)seeds[k]] = 0.0f;
        pq.push(QE(0.0f, seeds[k]));
    }
    static const int   ox[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
    static const int   oy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    static const float oc[8] = { 1, 1, 1, 1, 1.41421356f, 1.41421356f, 1.41421356f, 1.41421356f };
    while (!pq.empty()) {
        const QE e = pq.top(); pq.pop();
        if (e.first > dist[(size_t)e.second]) continue;
        const int cx = e.second % aw, cy = e.second / aw;
        for (int k = 0; k < 8; ++k) {
            const int nx = cx + ox[k], ny = cy + oy[k];
            if (nx < 0 || ny < 0 || nx >= aw || ny >= ah) continue;
            const int ni = ny * aw + nx;
            if (comp[(size_t)ni] != id) continue;
            const float nd = e.first + oc[k];
            if (nd < dist[(size_t)ni]) { dist[(size_t)ni] = nd; pq.push(QE(nd, ni)); }
        }
    }
}

struct CompInfo { int id, area, x0, y0, x1, y1, first; };

// Distance THROUGH THE ARTWORK from a set of seed cells, on the analysis grid.
// The front travels inside the alpha. It may spill a few cells (`emptyCells`)
// out into empty space, so antialiased edges and the mesh nodes just outside a
// shape ride with it, but it can never come back IN from empty space: a handle
// on one shape does not reach a separate shape next to it, however close, and
// a bone on one finger reaches the next finger only round through the palm.
// (A seed that itself sits on an empty cell - a bone drawn slightly off the
// artwork - may step into the alpha.) Bucketed Dijkstra, integer costs
// 2 (straight) / 3 (diagonal): one field is a single linear pass.
inline void geoField(const std::vector<uint8_t>& solid, int aw, int ah, const std::vector<int>& seeds,
                     float cell, float reachPx, int emptyCells, float* out) {
    const size_t nCells = (size_t)aw * ah;
    std::vector<int> d(nCells, INT_MAX);
    std::vector<uint8_t> run(nCells, 0);          // empty cells crossed since leaving the alpha
    const int RING = 8;
    std::vector<int> bucket[RING];
    for (size_t k = 0; k < seeds.size(); ++k)
        if (seeds[k] >= 0 && seeds[k] < (int)nCells && d[(size_t)seeds[k]] != 0) { d[(size_t)seeds[k]] = 0; bucket[0].push_back(seeds[k]); }
    const int maxUnits = (int)std::min(1.0e8f, reachPx / std::max(0.01f, cell) * 2.0f) + 2;
    if (emptyCells < 1) emptyCells = 1;
    if (emptyCells > 200) emptyCells = 200;
    static const int ox[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
    static const int oy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    int pending = (int)bucket[0].size();
    for (int cur = 0; pending > 0 && cur <= maxUnits; ++cur) {
        std::vector<int>& B = bucket[cur % RING];
        for (size_t q = 0; q < B.size(); ++q) {
            const int i = B[q];
            --pending;
            if (d[(size_t)i] != cur) continue;               // stale entry
            const int cx = i % aw, cy = i / aw;
            const bool fromSolid = solid[(size_t)i] != 0;
            const bool fromSeed = cur == 0;
            for (int k = 0; k < 8; ++k) {
                const int nx = cx + ox[k], ny = cy + oy[k];
                if (nx < 0 || ny < 0 || nx >= aw || ny >= ah) continue;
                const int ni = ny * aw + nx;
                int nrun = 0;
                if (solid[(size_t)ni]) {
                    if (!fromSolid && !fromSeed) continue;   // never back in from empty space
                } else {
                    nrun = (fromSolid ? 0 : (int)run[(size_t)i]) + 1;
                    if (nrun > emptyCells) continue;
                }
                const int nd = cur + (k < 4 ? 2 : 3);
                if (nd < d[(size_t)ni]) {
                    d[(size_t)ni] = nd; run[(size_t)ni] = (uint8_t)nrun;
                    bucket[nd % RING].push_back(ni); ++pending;
                }
            }
        }
        B.clear();
    }
    for (size_t i = 0; i < nCells; ++i)
        out[i] = (d[i] == INT_MAX) ? FLT_MAX : (float)d[i] * 0.5f * cell;
}

// Build one chain's joints from a distance field: centroids of equal-distance
// bands, lightly smoothed, resampled to equal bone lengths.
// `gate` (optional) restricts which cells count (the corridor between a manual
// root and tip).
inline bool chainFromBands(const std::vector<int>& comp, int id, const CompInfo& ci, int aw,
                           const std::vector<float>& cover,
                           const std::vector<float>& dist, float maxDist,
                           const std::vector<float>* gate, float gateMax,
                           float seedX, float seedY, int bones, float cell,
                           PhysChain& out) {
    if (maxDist < 1.5f) return false;
    const int M = bones * 3;
    std::vector<double> sx((size_t)M + 1, 0.0), sy((size_t)M + 1, 0.0);
    std::vector<double> sn((size_t)M + 1, 0.0);
    // centroids are weighted by how much of each cell the artwork covers, so
    // the joints move smoothly (sub-cell) when the artwork moves
    for (int y = ci.y0; y <= ci.y1; ++y)
        for (int x = ci.x0; x <= ci.x1; ++x) {
            const int i = y * aw + x;
            if (comp[(size_t)i] != id) continue;
            const float dd = dist[(size_t)i];
            if (dd > maxDist) continue;
            if (gate && (dd + (*gate)[(size_t)i]) > gateMax) continue;
            int b = (int)(dd / maxDist * (float)M);
            if (b >= M) b = M - 1;
            const double cw = cover[(size_t)i];
            sx[(size_t)b] += cw * x; sy[(size_t)b] += cw * y; sn[(size_t)b] += cw;
            if (dd >= maxDist * (1.0f - 0.4f / (float)M)) { sx[(size_t)M] += cw * x; sy[(size_t)M] += cw * y; sn[(size_t)M] += cw; }
        }
    std::vector<float> px, py;
    px.push_back(seedX); py.push_back(seedY);
    for (int b = 1; b < M; ++b) {
        if (sn[(size_t)b] <= 0.0) continue;
        px.push_back((float)(sx[(size_t)b] / sn[(size_t)b]));
        py.push_back((float)(sy[(size_t)b] / sn[(size_t)b]));
    }
    if (sn[(size_t)M] > 0.0) {
        px.push_back((float)(sx[(size_t)M] / sn[(size_t)M]));
        py.push_back((float)(sy[(size_t)M] / sn[(size_t)M]));
    }
    if (px.size() < 2) return false;
    // two [1 2 1] passes on interior points: band centroids carry cell noise
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<float> qx = px, qy = py;
        for (size_t i = 1; i + 1 < px.size(); ++i) {
            qx[i] = 0.25f * px[i - 1] + 0.5f * px[i] + 0.25f * px[i + 1];
            qy[i] = 0.25f * py[i - 1] + 0.5f * py[i] + 0.25f * py[i + 1];
        }
        px.swap(qx); py.swap(qy);
    }
    out.n = bones + 1;
    resamplePolyline(px, py, out.n, out.rx, out.ry);
    for (int j = 0; j < out.n; ++j) {
        out.rx[j] = (out.rx[j] + 0.5f) * cell;
        out.ry[j] = (out.ry[j] + 0.5f) * cell;
    }
    return true;
}

inline void finishChain(PhysChain& C, int index, const PhysParams& P) {
    C.len = 0;
    for (int j = 1; j < C.n; ++j)
        C.len += std::sqrt((C.rx[j] - C.rx[j - 1]) * (C.rx[j] - C.rx[j - 1]) +
                           (C.ry[j] - C.ry[j - 1]) * (C.ry[j] - C.ry[j - 1]));
    const uint32_t s = (uint32_t)P.seed * 7919u + (uint32_t)index * 131u;
    C.phase   = hash1(s + 1u);
    C.kMul    = 1.0f + P.variation * (hash1(s + 2u) - 0.5f) * 1.2f;
    C.mMul    = 1.0f + P.variation * (hash1(s + 3u) - 0.5f) * 1.2f;
    C.stagger = P.stagger * hash1(s + 4u);
    if (index == 0) C.stagger = 0.0f;
}

} // namespace detail

// Build the analysis grid, find the shapes and lay a chain along each.
// `labels` false skips the ownership map (only the chains are wanted - used
// for the artwork history).
inline void physBuildRig(const Img& src, float ds, const PhysParams& P, PhysRig& R,
                         bool labels = true, const PhysExtRig* ext = nullptr) {
    using namespace detail;
    R.nChains = 0; R.nShapes = 0; R.nBodies = 0;
    R.pins.clear(); R.rigids.clear(); R.nFields = 0; R.pinField = -1; R.hdist.clear();
    // A rig drawn in the editor replaces auto detection; "From Masks" with no
    // rig means nothing is rigged at all.
    const bool extHas = ext && (!ext->chains.empty() || !ext->bodies.empty());
    const bool useMasks = (P.setup == PH_SETUP_MASKS) ||
                          ((P.setup == PH_SETUP_EVERY || P.setup == PH_SETUP_LARGEST) && extHas);
    R.fromMasks = useMasks;
    R.handleMode = useMasks || P.influence == PH_INF_HANDLES;
    if (ds <= 0.0f) ds = 1.0f;
    R.fullW = (float)src.w / ds; R.fullH = (float)src.h / ds;
    R.cell = std::max(1.0f, std::max(R.fullW, R.fullH) / (float)PH_GRID);
    const int aw = std::max(1, (int)std::ceil(R.fullW / R.cell));
    const int ah = std::max(1, (int)std::ceil(R.fullH / R.cell));
    R.aw = aw; R.ah = ah;
    const size_t nCells = (size_t)aw * ah;

    // ---- average alpha per cell ----
    std::vector<float> asum(nCells, 0.0f);
    std::vector<int> acnt(nCells, 0);
    std::vector<int> cxOf((size_t)src.w);
    const float pxPerCell = R.cell * ds;
    for (int x = 0; x < src.w; ++x) cxOf[(size_t)x] = std::min(aw - 1, (int)((float)x / pxPerCell));
    // A cell only needs a handful of samples to know its coverage, so big
    // layers are read on a stride (about 3x3 samples per cell at least). This
    // is the whole per-frame pixel cost of the artwork history.
    const int st = std::max(1, (int)(pxPerCell / 3.0f));
    for (int y = 0; y < src.h; y += st) {
        const PF_Pixel* sp = src.row(y);
        const int cy = std::min(ah - 1, (int)((float)y / pxPerCell));
        float* arow = &asum[(size_t)cy * aw];
        int* crow = &acnt[(size_t)cy * aw];
        for (int x = 0; x < src.w; x += st) {
            arow[cxOf[(size_t)x]] += sp[x].alpha;
            ++crow[cxOf[(size_t)x]];
        }
    }
    std::vector<float> cover(nCells, 0.0f);
    for (size_t i = 0; i < nCells; ++i)
        if (acnt[i] > 0) cover[i] = asum[i] / ((float)acnt[i] * 255.0f);
    std::vector<uint8_t> solid(nCells, 0);
    const float thr = clampf(P.alphaThresh, 0.004f, 0.99f) * 255.0f;
    for (size_t i = 0; i < nCells; ++i)
        solid[i] = (acnt[i] > 0 && asum[i] / (float)acnt[i] >= thr) ? 1 : 0;

    // ---- connected components (8-connected) ----
    std::vector<int> comp(nCells, -1);
    std::vector<CompInfo> comps;
    std::vector<int> stack;
    for (int i0 = 0; i0 < (int)nCells; ++i0) {
        if (!solid[(size_t)i0] || comp[(size_t)i0] >= 0) continue;
        CompInfo ci; ci.id = (int)comps.size(); ci.area = 0; ci.first = i0;
        ci.x0 = aw; ci.y0 = ah; ci.x1 = -1; ci.y1 = -1;
        stack.clear(); stack.push_back(i0); comp[(size_t)i0] = ci.id;
        while (!stack.empty()) {
            const int i = stack.back(); stack.pop_back();
            const int x = i % aw, y = i / aw;
            ++ci.area;
            ci.x0 = std::min(ci.x0, x); ci.x1 = std::max(ci.x1, x);
            ci.y0 = std::min(ci.y0, y); ci.y1 = std::max(ci.y1, y);
            for (int oy = -1; oy <= 1; ++oy)
                for (int ox = -1; ox <= 1; ++ox) {
                    const int nx = x + ox, ny = y + oy;
                    if (nx < 0 || ny < 0 || nx >= aw || ny >= ah) continue;
                    const int ni = ny * aw + nx;
                    if (!solid[(size_t)ni] || comp[(size_t)ni] >= 0) continue;
                    comp[(size_t)ni] = ci.id;
                    stack.push_back(ni);
                }
        }
        comps.push_back(ci);
    }

    const int minArea = std::max(3, (int)(P.minShape * (float)nCells + 0.5f));
    std::vector<int> order;
    for (size_t k = 0; k < comps.size(); ++k)
        if (comps[k].area >= minArea) order.push_back((int)k);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        if (comps[(size_t)a].area != comps[(size_t)b].area)
            return comps[(size_t)a].area > comps[(size_t)b].area;
        return comps[(size_t)a].first < comps[(size_t)b].first;
    });
    R.nShapes = (int)order.size();

    const int bones = std::min(PH_MAXB, std::max(2, P.bones));
    std::vector<int> compChain(comps.size(), -1);       // component -> chain
    std::vector<float> dist(nCells, FLT_MAX);
    std::vector<int> seeds;

    auto cellOf = [&](float fx, float fy, int& cx, int& cy) {
        cx = (int)std::floor(fx / R.cell); cy = (int)std::floor(fy / R.cell);
    };
    // nearest solid cell to a full-res point, within `reach` cells; -1 if none
    auto nearestSolid = [&](float fx, float fy, int reach, int onlyComp) -> int {
        int cx, cy; cellOf(fx, fy, cx, cy);
        int best = -1; float bd = FLT_MAX;
        for (int y = cy - reach; y <= cy + reach; ++y)
            for (int x = cx - reach; x <= cx + reach; ++x) {
                if (x < 0 || y < 0 || x >= aw || y >= ah) continue;
                const int i = y * aw + x;
                if (!solid[(size_t)i]) continue;
                if (onlyComp >= 0 && comp[(size_t)i] != onlyComp) continue;
                const float d = (float)((x - cx) * (x - cx) + (y - cy) * (y - cy));
                if (d < bd) { bd = d; best = i; }
            }
        return best;
    };

    if (useMasks) {
        for (size_t e = 0; ext && e < ext->chains.size() && R.nChains < PH_MAXCH; ++e) {
            const PhysExtChain& X = ext->chains[e];
            if (X.n < 2) continue;
            PhysChain C;
            C.n = std::min(PH_MAXJ, X.n);
            for (int j = 0; j < C.n; ++j) { C.rx[j] = X.x[j]; C.ry[j] = X.y[j]; }
            C.label = -1;
            finishChain(C, R.nChains, P);
            const PhysMaterial& Mt = physMaterial(X.material);
            C.reachRatio = X.reachRatio;
            C.radPx = X.radPx;
            C.inMul = Mt.inertia; C.kMul *= Mt.strength * X.strengthMul; C.dMul = Mt.damping;
            C.mMul *= Mt.mass; C.looseMul = Mt.tipLoose; C.bendMul = Mt.bend;
            if (X.delay >= 0.0f) C.stagger = X.delay;
            R.ch[R.nChains++] = C;
        }
    } else if (P.setup != PH_SETUP_MANUAL) {
        const int want = (P.setup == PH_SETUP_LARGEST) ? 1
                       : std::min(12, std::max(1, P.maxChains));
        for (size_t oi = 0; oi < order.size() && R.nChains + R.nBodies < want; ++oi) {
            const CompInfo& ci = comps[(size_t)order[oi]];
            // ---- root seeds ----
            seeds.clear();
            const int bw = ci.x1 - ci.x0, bh = ci.y1 - ci.y0;
            const int depthV = std::max(0, (int)(P.rootDepth * (float)bh));
            const int depthH = std::max(0, (int)(P.rootDepth * (float)bw));
            int anchor = -1;
            if (P.rootSide == PH_ROOT_POINT) {
                // nearest cell of THIS shape to the root point (whole grid reach)
                float bd = FLT_MAX;
                int cx, cy; cellOf(P.rootPtX, P.rootPtY, cx, cy);
                for (int y = ci.y0; y <= ci.y1; ++y)
                    for (int x = ci.x0; x <= ci.x1; ++x) {
                        const int i = y * aw + x;
                        if (comp[(size_t)i] != ci.id) continue;
                        const float d = (float)((x - cx) * (x - cx) + (y - cy) * (y - cy));
                        if (d < bd) { bd = d; anchor = i; }
                    }
            }
            const float seedRad = std::max(1.5f, P.rootDepth * std::sqrt((float)ci.area));
            double sxs = 0, sys = 0, sws = 0;
            for (int y = ci.y0; y <= ci.y1; ++y)
                for (int x = ci.x0; x <= ci.x1; ++x) {
                    const int i = y * aw + x;
                    if (comp[(size_t)i] != ci.id) continue;
                    bool in = false;
                    switch (P.rootSide) {
                    case PH_ROOT_BOTTOM: in = (y >= ci.y1 - depthV); break;
                    case PH_ROOT_LEFT:   in = (x <= ci.x0 + depthH); break;
                    case PH_ROOT_RIGHT:  in = (x >= ci.x1 - depthH); break;
                    case PH_ROOT_POINT: {
                        const int ax = anchor % aw, ay = anchor / aw;
                        in = anchor >= 0 &&
                             (float)((x - ax) * (x - ax) + (y - ay) * (y - ay)) <= seedRad * seedRad;
                        break; }
                    default:             in = (y <= ci.y0 + depthV); break;
                    }
                    if (in) {
                        const double cw = cover[(size_t)i];
                        seeds.push_back(i); sxs += cw * x; sys += cw * y; sws += cw;
                    }
                }
            if (seeds.empty() || sws <= 0.0) continue;
            const float seedX = (float)(sxs / sws);
            const float seedY = (float)(sys / sws);
            geodesic(comp, ci.id, aw, ah, seeds, dist);
            float maxD = 0.0f;
            for (int y = ci.y0; y <= ci.y1; ++y)
                for (int x = ci.x0; x <= ci.x1; ++x) {
                    const int i = y * aw + x;
                    if (comp[(size_t)i] == ci.id && dist[(size_t)i] < FLT_MAX)
                        maxD = std::max(maxD, dist[(size_t)i]);
                }
            // ---- round or long? length against mean width ----
            const float elong = maxD * maxD / (float)std::max(1, ci.area);
            const bool isRound = (P.bodyType == PH_BODY_ROUND) ||
                               (P.bodyType == PH_BODY_AUTO && elong < P.roundRatio);
            if (isRound && R.nBodies < PH_MAXBD) {
                // ellipse fit: coverage-weighted centroid and covariance
                double sw = 0, mx = 0, my = 0;
                for (int y = ci.y0; y <= ci.y1; ++y)
                    for (int x = ci.x0; x <= ci.x1; ++x) {
                        const int i = y * aw + x;
                        if (comp[(size_t)i] != ci.id) continue;
                        const double cw = cover[(size_t)i];
                        sw += cw; mx += cw * x; my += cw * y;
                    }
                if (sw <= 0.0) continue;
                mx /= sw; my /= sw;
                double cxx = 0, cxy = 0, cyy = 0;
                for (int y = ci.y0; y <= ci.y1; ++y)
                    for (int x = ci.x0; x <= ci.x1; ++x) {
                        const int i = y * aw + x;
                        if (comp[(size_t)i] != ci.id) continue;
                        const double cw = cover[(size_t)i], dx = x - mx, dy = y - my;
                        cxx += cw * dx * dx; cxy += cw * dx * dy; cyy += cw * dy * dy;
                    }
                cxx /= sw; cxy /= sw; cyy /= sw;
                const double tr = cxx + cyy, df = std::sqrt(std::max(0.0, (cxx - cyy) * (cxx - cyy) * 0.25 + cxy * cxy));
                const double l1 = std::max(1e-6, tr * 0.5 + df), l2 = std::max(1e-6, tr * 0.5 - df);
                double ax = 1, ay = 0;
                if (df > 1e-6 * (tr + 1e-9)) {
                    ax = cxy; ay = l1 - cxx;
                    if (std::fabs(ax) + std::fabs(ay) < 1e-9) { ax = l1 - cyy; ay = cxy; }
                    const double al = std::sqrt(ax * ax + ay * ay);
                    if (al > 1e-12) { ax /= al; ay /= al; } else { ax = 1; ay = 0; }
                }
                // a near-circle has no meaningful axis: pin it so it cannot spin
                // from frame to frame
                if (l1 < l2 * 1.08) { ax = 1; ay = 0; }
                const double s1 = std::sqrt(l1), s2 = std::sqrt(l1 < l2 * 1.08 ? l1 : l2);
                // scale the ellipse out until it holds the whole shape (+ half a cell)
                double rmax = 0;
                for (int y = ci.y0; y <= ci.y1; ++y)
                    for (int x = ci.x0; x <= ci.x1; ++x) {
                        const int i = y * aw + x;
                        if (comp[(size_t)i] != ci.id) continue;
                        const double dx = x - mx, dy = y - my;
                        const double a = (dx * ax + dy * ay) / s1, b = (-dx * ay + dy * ax) / s2;
                        rmax = std::max(rmax, a * a + b * b);
                    }
                rmax = std::sqrt(rmax);
                PhysBody B;
                B.cx = (float)(mx + 0.5) * R.cell; B.cy = (float)(my + 0.5) * R.cell;
                B.ex = (float)ax; B.ey = (float)ay;
                B.ra = (float)(s1 * rmax + 0.75) * R.cell; B.rb = (float)(s2 * rmax + 0.75) * R.cell;
                B.tx = B.cx; B.ty = B.cy;
                B.label = PH_MAXCH + R.nBodies;
                const uint32_t hs = (uint32_t)P.seed * 7919u + (uint32_t)(R.nBodies + 40) * 131u;
                B.kMul = 1.0f + P.variation * (hash1(hs + 2u) - 0.5f) * 1.2f;
                B.mMul = 1.0f + P.variation * (hash1(hs + 3u) - 0.5f) * 1.2f;
                compChain[(size_t)ci.id] = B.label;
                R.bd[R.nBodies++] = B;
                continue;
            }
            PhysChain C;
            if (chainFromBands(comp, ci.id, ci, aw, cover, dist, maxD, nullptr, 0.0f,
                               seedX, seedY, bones, R.cell, C)) {
                C.label = R.nChains;
                compChain[(size_t)ci.id] = R.nChains;
                finishChain(C, R.nChains, P);
                R.ch[R.nChains++] = C;
            }
        }
    } else {
        std::vector<float> distT;
        for (int m = 0; m < PH_MANUAL && R.nChains < PH_MAXCH; ++m) {
            if (!P.manOn[m]) continue;
            const float ddx = P.manTx[m] - P.manRx[m], ddy = P.manTy[m] - P.manRy[m];
            if (ddx * ddx + ddy * ddy < 4.0f) continue;
            PhysChain C;
            bool made = false;
            const int ri = nearestSolid(P.manRx[m], P.manRy[m], 3, -1);
            const int ti = (ri >= 0) ? nearestSolid(P.manTx[m], P.manTy[m], 3, comp[(size_t)ri]) : -1;
            int owner = -1;
            if (ri >= 0) owner = comp[(size_t)ri];
            if (ri >= 0 && ti >= 0) {
                const CompInfo& ci = comps[(size_t)owner];
                for (int y = ci.y0; y <= ci.y1; ++y)
                    for (int x = ci.x0; x <= ci.x1; ++x) dist[(size_t)(y * aw + x)] = FLT_MAX;
                distT.assign(nCells, FLT_MAX);
                seeds.assign(1, ri);
                geodesic(comp, owner, aw, ah, seeds, dist);
                seeds.assign(1, ti);
                geodesic(comp, owner, aw, ah, seeds, distT);
                const float D = dist[(size_t)ti];
                if (D < FLT_MAX && D >= 1.5f &&
                    chainFromBands(comp, owner, ci, aw, cover, dist, D, &distT, D * 1.12f + 2.0f,
                                   (float)(ri % aw), (float)(ri / aw), bones, R.cell, C)) {
                    // the user's points are the truth for both ends
                    C.rx[0] = P.manRx[m]; C.ry[0] = P.manRy[m];
                    C.rx[C.n - 1] = P.manTx[m]; C.ry[C.n - 1] = P.manTy[m];
                    made = true;
                }
            }
            if (!made) {
                C.n = bones + 1;
                for (int j = 0; j < C.n; ++j) {
                    const float u = (float)j / (float)bones;
                    C.rx[j] = P.manRx[m] + ddx * u;
                    C.ry[j] = P.manRy[m] + ddy * u;
                }
            }
            C.label = -1;
            if (owner >= 0 && P.influence == PH_INF_SHAPE) {
                C.label = R.nChains;
                if (compChain[(size_t)owner] < 0) compChain[(size_t)owner] = R.nChains;
                else compChain[(size_t)owner] = -2;            // shared: split below
            }
            finishChain(C, R.nChains, P);
            R.ch[R.nChains++] = C;
        }
    }

    // ---- round bodies drawn in the editor ----
    for (size_t e = 0; useMasks && ext && e < ext->bodies.size() && R.nBodies < PH_MAXBD; ++e) {
        const PhysExtBody& X = ext->bodies[e];
        PhysBody B;
        B.cx = X.cx; B.cy = X.cy; B.ex = X.ex; B.ey = X.ey; B.ra = std::max(2.0f, X.ra); B.rb = std::max(2.0f, X.rb);
        B.tx = B.cx; B.ty = B.cy; B.label = -1;
        const PhysMaterial& Mt = physMaterial(X.material);
        const uint32_t hs = (uint32_t)P.seed * 7919u + (uint32_t)(R.nBodies + 40) * 131u;
        B.kMul = (1.0f + P.variation * (hash1(hs + 2u) - 0.5f) * 1.2f) * Mt.strength * X.strengthMul;
        B.mMul = (1.0f + P.variation * (hash1(hs + 3u) - 0.5f) * 1.2f) * Mt.mass;
        B.inMul = Mt.inertia; B.dMul = Mt.damping;
        B.stagger = (R.nBodies == 0) ? 0.0f : P.stagger * hash1(hs + 4u);
        B.press = X.press;
        R.bd[R.nBodies++] = B;
    }
    // ---- manual round bodies (they coexist with any chains) ----
    for (int m = 0; m < PH_RBM && R.nBodies < PH_MAXBD; ++m) {
        if (!P.rbOn[m] || P.rbR[m] < 1.0f) continue;
        PhysBody B;
        B.cx = P.rbX[m]; B.cy = P.rbY[m];
        B.ra = B.rb = P.rbR[m];
        B.tx = B.cx; B.ty = B.cy;
        B.label = -1;
        // artwork motion under a hand-placed body is read from the shape it
        // sits on: that shape's coverage centroid
        const int nearCell = nearestSolid(B.cx, B.cy, 2, -1);
        if (nearCell >= 0) {
            const CompInfo& ci = comps[(size_t)comp[(size_t)nearCell]];
            double sw = 0, mx = 0, my = 0;
            for (int y = ci.y0; y <= ci.y1; ++y)
                for (int x = ci.x0; x <= ci.x1; ++x) {
                    const int i = y * aw + x;
                    if (comp[(size_t)i] != ci.id) continue;
                    const double cw = cover[(size_t)i];
                    sw += cw; mx += cw * x; my += cw * y;
                }
            if (sw > 0.0) { B.tx = (float)(mx / sw + 0.5) * R.cell; B.ty = (float)(my / sw + 0.5) * R.cell; }
        }
        B.stagger = (R.nBodies == 0) ? 0.0f
                  : P.stagger * hash1((uint32_t)P.seed * 7919u + (uint32_t)(R.nBodies + 40) * 131u + 4u);
        R.bd[R.nBodies++] = B;
    }

    // ---- rigid objects: bind each to a bone segment ----
    // Nearest = the segment closest to any outline point (a held weapon
    // touches the hand at its grip, its centroid can be far away).
    if (ext && labels) for (size_t e = 0; e < ext->rigids.size(); ++e) {
        const PhysExtRigid& X = ext->rigids[e];
        PhysRigid G;
        G.px = X.px; G.py = X.py; G.feather = X.feather;
        G.x0 = G.y0 = FLT_MAX; G.x1 = G.y1 = -FLT_MAX;
        for (size_t i = 0; i < X.px.size(); ++i) {
            G.x0 = std::min(G.x0, X.px[i]); G.x1 = std::max(G.x1, X.px[i]);
            G.y0 = std::min(G.y0, X.py[i]); G.y1 = std::max(G.y1, X.py[i]);
        }
        float best = FLT_MAX;
        const int cFrom = (X.chain >= 0 && X.chain < R.nChains) ? X.chain : 0;
        const int cTo = (X.chain >= 0 && X.chain < R.nChains) ? X.chain + 1 : R.nChains;
        for (int c = cFrom; c < cTo; ++c) {
            const PhysChain& C = R.ch[c];
            const int sFrom = (X.seg >= 0 && X.seg < C.n - 1) ? X.seg : 0;
            const int sTo = (X.seg >= 0 && X.seg < C.n - 1) ? X.seg + 1 : C.n - 1;
            for (int s = sFrom; s < sTo; ++s) {
                const float ax = C.rx[s], ay = C.ry[s], bx = C.rx[s + 1] - ax, by = C.ry[s + 1] - ay;
                const float l2 = std::max(1e-6f, bx * bx + by * by);
                for (size_t i = 0; i <= X.px.size(); ++i) {
                    const float qx = i < X.px.size() ? X.px[i] : X.cx, qy = i < X.py.size() ? X.py[i] : X.cy;
                    const float t = clampf(((qx - ax) * bx + (qy - ay) * by) / l2, 0.0f, 1.0f);
                    const float dx = qx - (ax + bx * t), dy = qy - (ay + by * t);
                    const float d = dx * dx + dy * dy;
                    if (d < best) { best = d; G.chain = c; G.seg = s; G.t = t; }
                }
            }
        }
        R.rigids.push_back(G);
    }

    // ---- pins + geodesic handle fields ----
    if (ext) for (size_t e = 0; e < ext->pins.size(); ++e) {
        PhysPin Pn; Pn.cx = ext->pins[e].cx; Pn.cy = ext->pins[e].cy; Pn.rad = ext->pins[e].rad;
        R.pins.push_back(Pn);
    }
    if (labels && ((R.handleMode && R.nChains > 0) || !R.pins.empty())) {
        const int nChainFields = R.handleMode ? R.nChains : 0;
        R.nFields = nChainFields + (R.pins.empty() ? 0 : 1);
        R.pinField = R.pins.empty() ? -1 : nChainFields;
        R.hdist.assign((size_t)R.nFields * nCells, FLT_MAX);
        std::vector<int> sd;
        auto seedCell = [&](float fx, float fy) {
            int i = nearestSolid(fx, fy, 2, -1);
            if (i < 0) {
                int cx, cy; cellOf(fx, fy, cx, cy);
                if (cx < 0 || cy < 0 || cx >= aw || cy >= ah) return;
                i = cy * aw + cx;
            }
            sd.push_back(i);
        };
        const float reach = std::max(R.cell * 4.0f, P.handleReach * 1.05f);
        // spill far enough outside the alpha to cover every mesh node that a
        // drawn cell can touch (drawn cells are dilated by one, so a node can
        // sit up to about three mesh cells from the nearest opaque pixel)
        const int spill = std::max(3, (int)std::ceil(3.2f * std::max(3.0f, P.meshPx) / R.cell) + 1);
        for (int c = 0; c < nChainFields; ++c) {
            const PhysChain& C = R.ch[c];
            sd.clear();
            for (int j = 0; j + 1 < C.n; ++j) {
                const float dx = C.rx[j + 1] - C.rx[j], dy = C.ry[j + 1] - C.ry[j];
                const int steps = std::max(1, (int)(std::sqrt(dx * dx + dy * dy) / (R.cell * 0.5f)));
                for (int k = 0; k <= steps; ++k)
                    seedCell(C.rx[j] + dx * (float)k / (float)steps, C.ry[j] + dy * (float)k / (float)steps);
            }
            geoField(solid, aw, ah, sd, R.cell, reach, spill, &R.hdist[(size_t)c * nCells]);
        }
        if (R.pinField >= 0) {
            sd.clear();
            for (size_t e = 0; e < ext->pins.size(); ++e) {
                const PhysExtPin& X = ext->pins[e];
                seedCell(X.cx, X.cy);
                const size_t m = X.px.size();
                if (m < 3) continue;
                float x0 = FLT_MAX, y0 = FLT_MAX, x1 = -FLT_MAX, y1 = -FLT_MAX;
                for (size_t i = 0; i < m; ++i) { x0 = std::min(x0, X.px[i]); x1 = std::max(x1, X.px[i]); y0 = std::min(y0, X.py[i]); y1 = std::max(y1, X.py[i]); }
                int cx0, cy0, cx1, cy1;
                cellOf(x0, y0, cx0, cy0); cellOf(x1, y1, cx1, cy1);
                cx0 = std::max(0, cx0); cy0 = std::max(0, cy0); cx1 = std::min(aw - 1, cx1); cy1 = std::min(ah - 1, cy1);
                for (int cy = cy0; cy <= cy1; ++cy)
                    for (int cx = cx0; cx <= cx1; ++cx) {
                        const float fx = ((float)cx + 0.5f) * R.cell, fy = ((float)cy + 0.5f) * R.cell;
                        bool in = false;
                        for (size_t i = 0, j = m - 1; i < m; j = i++)
                            if (((X.py[i] > fy) != (X.py[j] > fy)) &&
                                (fx < (X.px[j] - X.px[i]) * (fy - X.py[i]) / (X.py[j] - X.py[i]) + X.px[i])) in = !in;
                        if (in) sd.push_back(cy * aw + cx);
                    }
            }
            // a pin holds for a long way: its field is never cut by Reach
            geoField(solid, aw, ah, sd, R.cell, 1.0e7f, spill, &R.hdist[(size_t)R.pinField * nCells]);
        }
    }

    // ---- ownership map ----
    // Every solid cell of a rigged shape belongs to its chain. Specks and soft
    // edges within reach adopt the nearest chain (so a stray highlight rides
    // with its lock); big unrigged shapes stay rigid.
    if (labels) R.label.assign(nCells, (int16_t)-1); else R.label.clear();
    if (labels && P.influence == PH_INF_SHAPE && R.nChains + R.nBodies > 0) {
        std::vector<uint8_t> blocked(nCells, 0);
        std::vector<int> owned;
        for (size_t i = 0; i < nCells; ++i) {
            const int c = comp[i];
            if (c < 0) continue;
            int lab = compChain[(size_t)c];
            if (lab == -2) {
                // several manual chains share this shape: nearest chain wins
                const float fx = ((float)(i % aw) + 0.5f) * R.cell;
                const float fy = ((float)(i / aw) + 0.5f) * R.cell;
                float bd = FLT_MAX; lab = -1;
                for (int k = 0; k < R.nChains; ++k) {
                    const PhysChain& C = R.ch[k];
                    if (C.label < 0) continue;
                    for (int j = 0; j < C.n; ++j) {
                        const float d = (C.rx[j] - fx) * (C.rx[j] - fx) + (C.ry[j] - fy) * (C.ry[j] - fy);
                        if (d < bd) { bd = d; lab = k; }
                    }
                }
            }
            if (lab >= 0) { R.label[i] = (int16_t)lab; owned.push_back((int)i); }
            else if (comps[(size_t)c].area >= minArea) blocked[i] = 1;
        }
        const int reach = std::max(2, (int)(P.feather / R.cell + 1.5f));
        // 0-1 BFS: empty cells cost 1, speck cells cost 0
        std::vector<int16_t> cost(nCells, (int16_t)32000);
        std::deque<int> dq;
        for (size_t k = 0; k < owned.size(); ++k) { cost[(size_t)owned[k]] = 0; dq.push_back(owned[k]); }
        while (!dq.empty()) {
            const int i = dq.front(); dq.pop_front();
            const int x = i % aw, y = i / aw;
            const int16_t ci = cost[(size_t)i];
            for (int k = 0; k < 4; ++k) {
                const int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
                if (nx < 0 || ny < 0 || nx >= aw || ny >= ah) continue;
                const int ni = ny * aw + nx;
                if (blocked[(size_t)ni]) continue;
                const int16_t step = solid[(size_t)ni] ? 0 : 1;
                const int16_t nc = (int16_t)(ci + step);
                if (nc > reach || nc >= cost[(size_t)ni]) continue;
                cost[(size_t)ni] = nc;
                R.label[(size_t)ni] = R.label[(size_t)i];
                if (step) dq.push_back(ni); else dq.push_front(ni);
            }
        }
    }
}

// ---------------------------------------------------------- artwork motion
// The artwork at past frames: frames[0] is the oldest, frames[count-1] is one
// frame before the evaluated time. A frame that could not be read has
// have == false and takes the pose of its nearest later neighbour.
struct PhysArtFrame { bool have = false; PhysRig rig; };
struct PhysArtHistory { std::vector<PhysArtFrame> frames; };

// Detect the chains (and round bodies) of one past frame. Praw = raw params.
inline void physDetectArt(const Img& frame, float ds, const PhysParams& Praw, PhysArtFrame& F) {
    const PhysParams P = physApplyPreset(Praw);
    physBuildRig(frame, ds, P, F.rig, false);
    F.have = true;
}

// Rest poses over time, matched to the current rig. Track t < PH_MAXCH is
// chain t; track PH_MAXCH + b is round body b (2 points: its tracking point
// and a point one radius along its axis). Sample `count` is the evaluated time.
struct PhysArtResolved {
    int count = 0;
    int subdivisions = 1;
    std::vector<float> x, y;
    size_t at(int k, int t, int j) const { return ((size_t)k * PH_MAXTR + (size_t)t) * PH_MAXJ + (size_t)j; }
};

namespace detail {
inline int trackCount(const PhysRig& R) { return R.nChains + R.nBodies; }
// i-th track of a rig -> its slot, joint count and points
inline int trackGet(const PhysRig& R, int i, int& n, float* x, float* y, float& len) {
    if (i < R.nChains) {
        const PhysChain& C = R.ch[i];
        n = C.n; len = C.len;
        for (int j = 0; j < n; ++j) { x[j] = C.rx[j]; y[j] = C.ry[j]; }
        return i;
    }
    const PhysBody& B = R.bd[i - R.nChains];
    n = 2; len = B.ra + B.rb;
    x[0] = B.tx; y[0] = B.ty;
    x[1] = B.tx + B.ra; y[1] = B.ty;
    return PH_MAXCH + (i - R.nChains);
}
} // namespace detail

namespace detail {
// Detection / tracking wobbles by a fraction of a cell. A deadband with hysteresis
// (a joint only follows once it has really moved) removes that without lagging real
// motion by more than the band, identical inputs give EXACTLY zero motion; then one
// light [1 2 1] pass in time.
inline void artDejitter(PhysArtResolved& A, int count, int nT, const int* slot, const int* nj, float db) {
    if (db > 0.0f && count > 0) {
        std::vector<float> tx((size_t)count + 1), ty((size_t)count + 1);
        for (int i = 0; i < nT; ++i)
            for (int j = 0; j < nj[i]; ++j) {
                float sx = A.x[A.at(0, slot[i], j)], sy = A.y[A.at(0, slot[i], j)];
                for (int k = 1; k <= count; ++k) {
                    const size_t a = A.at(k, slot[i], j);
                    const float dx = A.x[a] - sx, dy = A.y[a] - sy;
                    const float d = std::sqrt(dx * dx + dy * dy);
                    if (d > db) { sx = A.x[a] - dx / d * db; sy = A.y[a] - dy / d * db; }
                    A.x[a] = sx; A.y[a] = sy;
                }
                // one light [1 2 1] pass in time over the interior samples
                for (int k = 0; k <= count; ++k) { tx[(size_t)k] = A.x[A.at(k, slot[i], j)]; ty[(size_t)k] = A.y[A.at(k, slot[i], j)]; }
                for (int k = 1; k < count; ++k) {
                    if (tx[(size_t)k - 1] == tx[(size_t)k] && tx[(size_t)k + 1] == tx[(size_t)k] &&
                        ty[(size_t)k - 1] == ty[(size_t)k] && ty[(size_t)k + 1] == ty[(size_t)k]) continue;
                    A.x[A.at(k, slot[i], j)] = 0.25f * tx[(size_t)k - 1] + 0.5f * tx[(size_t)k] + 0.25f * tx[(size_t)k + 1];
                    A.y[A.at(k, slot[i], j)] = 0.25f * ty[(size_t)k - 1] + 0.5f * ty[(size_t)k] + 0.25f * ty[(size_t)k + 1];
                }
            }
    }
}
} // namespace detail

inline void physArtResolve(const PhysRig& R, const PhysArtHistory& H, const PhysParams& P,
                           PhysArtResolved& A) {
    using namespace detail;
    const int count = (int)H.frames.size();
    const int nT = trackCount(R);
    A.count = count;
    A.x.assign((size_t)(count + 1) * PH_MAXTR * PH_MAXJ, 0.0f);
    A.y.assign((size_t)(count + 1) * PH_MAXTR * PH_MAXJ, 0.0f);
    int slot[PH_MAXTR], nj[PH_MAXTR]; float tlen[PH_MAXTR];
    float bx[PH_MAXJ], by[PH_MAXJ];
    for (int i = 0; i < nT; ++i) {
        slot[i] = trackGet(R, i, nj[i], bx, by, tlen[i]);
        for (int j = 0; j < nj[i]; ++j) { A.x[A.at(count, slot[i], j)] = bx[j]; A.y[A.at(count, slot[i], j)] = by[j]; }
    }
    // ---- match backwards in time, each frame against the one after it ----
    // (shapes reorder when their areas change, so index order means nothing)
    for (int k = count - 1; k >= 0; --k) {
        const PhysArtFrame& F = H.frames[(size_t)k];
        const int nQ = F.have ? trackCount(F.rig) : 0;
        bool used[PH_MAXTR]; int pick[PH_MAXTR];
        for (int c = 0; c < PH_MAXTR; ++c) { used[c] = false; pick[c] = -1; }
        for (int pass = 0; pass < nT && nQ > 0; ++pass) {
            float best = FLT_MAX; int bc = -1, bq = -1;
            for (int i = 0; i < nT; ++i) {
                if (pick[i] >= 0) continue;
                const int n = nj[i];
                const float* rx = &A.x[A.at(k + 1, slot[i], 0)];
                const float* ry = &A.y[A.at(k + 1, slot[i], 0)];
                float rcx = 0, rcy = 0;
                for (int j = 0; j < n; ++j) { rcx += rx[j]; rcy += ry[j]; }
                rcx /= (float)n; rcy /= (float)n;
                const float limit = 0.5f * tlen[i] + 6.0f * R.cell;
                for (int q = 0; q < nQ; ++q) {
                    if (used[q]) continue;
                    int qn; float qx[PH_MAXJ], qy[PH_MAXJ], ql;
                    trackGet(F.rig, q, qn, qx, qy, ql);
                    if (qn != n) continue;
                    float qcx = 0, qcy = 0;
                    for (int j = 0; j < n; ++j) { qcx += qx[j]; qcy += qy[j]; }
                    qcx /= (float)n; qcy /= (float)n;
                    const float dRoot = std::sqrt((qx[0] - rx[0]) * (qx[0] - rx[0]) + (qy[0] - ry[0]) * (qy[0] - ry[0]));
                    const float dCen = std::sqrt((qcx - rcx) * (qcx - rcx) + (qcy - rcy) * (qcy - rcy));
                    const float dTip = std::sqrt((qx[n - 1] - rx[n - 1]) * (qx[n - 1] - rx[n - 1]) +
                                                 (qy[n - 1] - ry[n - 1]) * (qy[n - 1] - ry[n - 1]));
                    const float cost = dRoot + 0.5f * dCen + 0.25f * dTip;
                    if (cost < limit && cost < best) { best = cost; bc = i; bq = q; }
                }
            }
            if (bc < 0) break;
            pick[bc] = bq; used[bq] = true;
        }
        for (int i = 0; i < nT; ++i) {
            if (pick[i] >= 0) {
                int qn; float ql;
                trackGet(F.rig, pick[i], qn, bx, by, ql);
                for (int j = 0; j < nj[i]; ++j) { A.x[A.at(k, slot[i], j)] = bx[j]; A.y[A.at(k, slot[i], j)] = by[j]; }
            } else {                                       // no match: hold the later pose
                for (int j = 0; j < nj[i]; ++j) {
                    A.x[A.at(k, slot[i], j)] = A.x[A.at(k + 1, slot[i], j)];
                    A.y[A.at(k, slot[i], j)] = A.y[A.at(k + 1, slot[i], j)];
                }
            }
        }
    }
    // ---- de-jitter (see detail::artDejitter) ----
    artDejitter(A, count, nT, slot, nj, clampf(P.artSmooth, 0.0f, 1.0f) * 0.5f * R.cell);
}

/*
 * ARTWORK MOTION FOR A DRAWN RIG. Chains drawn in the Rig Editor are not
 * re-detected (they would not match the drawing), so each drawn joint is
 * TRACKED instead: an 11x11 patch of the current frame around the joint (widened
 * until it sees structure both ways) is looked
 * for in every past frame (alpha-weighted luminance on the analysis grid, SSD
 * with a parabolic sub-cell fit). Where Puppet (or any effect above) moved the
 * artwork, the joint's rest position moves with it, exactly like a detected
 * chain's does - so the root is dragged and the chain lags and swings.
 * A flat patch (no texture) or a weak match holds the later position.
 */
struct PhysTrackGrid {
    int w = 0, h = 0; float cell = 1; std::vector<float> v;
    float at(int x, int y) const { return (x < 0 || y < 0 || x >= w || y >= h) ? 0.0f : v[(size_t)y * w + x]; }
};
struct PhysTrackHistory {
    PhysTrackGrid now;                       // the evaluated frame
    std::vector<PhysTrackGrid> frames;       // oldest first, like PhysArtHistory
    std::vector<char> have;                  // 0 = not read / same picture as now
};
inline float physTrackCell(int bufW, int bufH, float ds) {
    const float k = ds > 0.0f ? ds : 1.0f;
    return std::max(1.0f, std::max((float)bufW / k, (float)bufH / k) / (float)PH_GRID);
}
inline void physTrackGridBuild(const Img& img, float ds, float cell, PhysTrackGrid& G) {
    const float k0 = ds > 0.0f ? ds : 1.0f;
    G.cell = cell;
    G.w = std::max(1, (int)std::ceil((float)img.w / k0 / cell));
    G.h = std::max(1, (int)std::ceil((float)img.h / k0 / cell));
    G.v.assign((size_t)G.w * G.h, 0.0f);
    const float k = cell * k0, q = 0.25f * k;
    float o[4];
    for (int gy = 0; gy < G.h; ++gy)
        for (int gx = 0; gx < G.w; ++gx) {
            const float cx = (gx + 0.5f) * k, cy = (gy + 0.5f) * k;
            float acc = 0.0f;
            for (int s = 0; s < 4; ++s) {
                sampleBilinear(img, cx + ((s & 1) ? q : -q), cy + ((s & 2) ? q : -q), o);
                const float lum = (0.3f * o[1] + 0.59f * o[2] + 0.11f * o[3]) / 255.0f;
                acc += o[0] / 255.0f * (0.25f + 0.75f * lum);
            }
            G.v[(size_t)gy * G.w + gx] = 0.25f * acc;
        }
}
// Where is the artwork that sits at (px,py) (full px) in `now` found in `past`?
// (gxs,gys) = the previous answer, the search starts there.
inline bool physTrackPoint(const PhysTrackGrid& now, const PhysTrackGrid& past, float px, float py,
                           float gxs, float gys, float& outX, float& outY) {
    const int R = 5, S = 3, N = 2 * R + 1;
    const float c = now.cell;
    const int cx = (int)std::floor(px / c), cy = (int)std::floor(py / c);
    // Pick the finest sampling stride whose patch has structure in BOTH directions
    // (a patch inside a flat strip only sees the stripes across it - the aperture
    // problem - so it widens until it reaches the strip's edges).
    float T[N][N], var = 0.0f;
    int st = 0;
    for (int s = 1; s <= 8; s *= 2) {
        float mean = 0.0f;
        for (int dy = -R; dy <= R; ++dy)
            for (int dx = -R; dx <= R; ++dx) { T[dy + R][dx + R] = now.at(cx + dx * s, cy + dy * s); mean += T[dy + R][dx + R]; }
        mean /= (float)(N * N);
        float sxx = 0.0f, syy = 0.0f, sxy = 0.0f;
        var = 0.0f;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                var += (T[y][x] - mean) * (T[y][x] - mean);
                if (x + 1 < N && y + 1 < N) {
                    const float gx = T[y][x + 1] - T[y][x], gy = T[y + 1][x] - T[y][x];
                    sxx += gx * gx; syy += gy * gy; sxy += gx * gy;
                }
            }
        // smallest eigenvalue of the structure tensor
        const float tr = sxx + syy, det = sxx * syy - sxy * sxy;
        const float lmin = 0.5f * tr - std::sqrt(std::max(0.0f, 0.25f * tr * tr - det));
        if (lmin > 0.02f) { st = s; break; }
    }
    if (st == 0 || var < 0.02f) return false;                     // flat: nothing to lock on to
    const float cs = c * (float)st;                                // one search step, full px
    const int ox0 = (int)std::lround((gxs - px) / c), oy0 = (int)std::lround((gys - py) / c);
    float E[2 * S + 1][2 * S + 1], best = FLT_MAX, sum = 0.0f;
    int bx = 0, by = 0;
    for (int oy = -S; oy <= S; ++oy)
        for (int ox = -S; ox <= S; ++ox) {
            float e = 0.0f;
            for (int dy = -R; dy <= R; ++dy)
                for (int dx = -R; dx <= R; ++dx) {
                    const float d = T[dy + R][dx + R] -
                        past.at(cx + ox0 + (ox + dx) * st, cy + oy0 + (oy + dy) * st);
                    e += d * d;
                }
            E[oy + S][ox + S] = e; sum += e;
            // remaining ties go to the offset nearest the last answer
            const float ep = e + 0.004f * var * (float)(ox * ox + oy * oy);
            if (ep < best) { best = ep; bx = ox; by = oy; }
        }
    const float avg = sum / (float)((2 * S + 1) * (2 * S + 1));
    const float bestRaw = E[by + S][bx + S];
    if (!(bestRaw < 0.6f * avg) && bestRaw > 0.05f * var) return false;   // ambiguous: hold
    float fx = 0.0f, fy = 0.0f;
    const bool exact = bestRaw <= 1e-6f * (var + 1e-3f);     // the same picture: no sub-step guess
    if (!exact && bx > -S && bx < S) {
        const float a = E[by + S][bx + S - 1], b = E[by + S][bx + S], d = E[by + S][bx + S + 1], den = a - 2 * b + d;
        if (den > 1e-6f) fx = clampf(0.5f * (a - d) / den, -0.5f, 0.5f);
    }
    if (!exact && by > -S && by < S) {
        const float a = E[by + S - 1][bx + S], b = E[by + S][bx + S], d = E[by + S + 1][bx + S], den = a - 2 * b + d;
        if (den > 1e-6f) fy = clampf(0.5f * (a - d) / den, -0.5f, 0.5f);
    }
    outX = px + (float)ox0 * c + ((float)bx + fx) * cs;
    outY = py + (float)oy0 * c + ((float)by + fy) * cs;
    return true;
}

// Rest poses over time for a drawn rig, same layout as physArtResolve.
inline void physArtTrack(const PhysRig& R, const PhysTrackHistory& H, const PhysParams& P, PhysArtResolved& A) {
    using namespace detail;
    const int count = (int)H.frames.size(), nT = trackCount(R);
    A.count = count;
    A.x.assign((size_t)(count + 1) * PH_MAXTR * PH_MAXJ, 0.0f);
    A.y.assign((size_t)(count + 1) * PH_MAXTR * PH_MAXJ, 0.0f);
    int slot[PH_MAXTR], nj[PH_MAXTR]; float tlen[PH_MAXTR];
    float bx[PH_MAXJ], by[PH_MAXJ];
    for (int i = 0; i < nT; ++i) {
        slot[i] = trackGet(R, i, nj[i], bx, by, tlen[i]);
        for (int j = 0; j < nj[i]; ++j) { A.x[A.at(count, slot[i], j)] = bx[j]; A.y[A.at(count, slot[i], j)] = by[j]; }
    }
    for (int i = 0; i < nT; ++i) {
        const int nTrack = i < R.nChains ? nj[i] : 1;       // a round body moves with its tracking point
        for (int j = 0; j < nTrack; ++j) {
            const float px = A.x[A.at(count, slot[i], j)], py = A.y[A.at(count, slot[i], j)];
            float gx = px, gy = py;
            for (int k = count - 1; k >= 0; --k) {
                float nx, ny;
                if (H.have[(size_t)k] && physTrackPoint(H.now, H.frames[(size_t)k], px, py, gx, gy, nx, ny)) { gx = nx; gy = ny; }
                A.x[A.at(k, slot[i], j)] = gx; A.y[A.at(k, slot[i], j)] = gy;
            }
        }
        if (nTrack == 1)
            for (int k = 0; k < count; ++k)
                for (int j = 1; j < nj[i]; ++j) {
                    A.x[A.at(k, slot[i], j)] = A.x[A.at(count, slot[i], j)] + A.x[A.at(k, slot[i], 0)] - A.x[A.at(count, slot[i], 0)];
                    A.y[A.at(k, slot[i], j)] = A.y[A.at(count, slot[i], j)] + A.y[A.at(k, slot[i], 0)] - A.y[A.at(count, slot[i], 0)];
                }
    }
    artDejitter(A, count, nT, slot, nj, clampf(P.artSmooth, 0.0f, 1.0f) * 0.5f * R.cell);
}

/*
 * PUPPET PINS. After Effects hands a (non-Smart) effect the RAW layer when it
 * asks for past frames, so Puppet motion cannot be seen in the pixels of the
 * history. The pins themselves can be read, though: the plugin reads every
 * Puppet pin above ZT Physics over the history window, and each joint moves by
 * the inverse-distance-weighted motion of the pins around it (relative to now).
 * That works for drawn and auto rigs alike and costs nothing to render.
 */
struct PhysPinHistory {
    int nPins = 0, count = 0;               // samples 0..count, count = the evaluated time
    std::vector<float> x, y;                // [k * nPins + i], full-res layer px
    std::vector<int> mesh;
    std::vector<float> bindX,bindY;
    int subdivisions = 1;
};
inline void physPinToCurrent(const PhysPinHistory& h,float& x,float& y){
    if(int(h.bindX.size())!=h.nPins || h.nPins==0)return;
    int near=0;float best=FLT_MAX;
    for(int i=0;i<h.nPins;i++){float dx=x-h.bindX[i],dy=y-h.bindY[i],d=dx*dx+dy*dy;if(d<best){best=d;near=i;}}
    float sx=0,sy=0,sum=0;
    for(int i=0;i<h.nPins;i++){
        if(h.mesh[i]!=h.mesh[near])continue;
        const float dx=x-h.bindX[i],dy=y-h.bindY[i],w=1.f/std::max(.01f,dx*dx+dy*dy);
        const size_t now=size_t(h.count)*h.nPins+i;
        sx+=w*(h.x[now]-h.bindX[i]);sy+=w*(h.y[now]-h.bindY[i]);sum+=w;
    }
    x+=sx/sum;y+=sy/sum;
}
inline void physArtPins(const PhysRig& R, const PhysPinHistory& H, PhysArtResolved& A) {
    using namespace detail;
    const int count = H.count, nT = trackCount(R), np = H.nPins;
    A.count = count;
    A.subdivisions = H.subdivisions;
    A.x.assign((size_t)(count + 1) * PH_MAXTR * PH_MAXJ, 0.0f);
    A.y.assign((size_t)(count + 1) * PH_MAXTR * PH_MAXJ, 0.0f);
    float bx[PH_MAXJ], by[PH_MAXJ];
    std::vector<float> w((size_t)np);
    for (int i = 0; i < nT; ++i) {
        int n; float len;
        const int slot = trackGet(R, i, n, bx, by, len);
        for (int j = 0; j < n; ++j) {
            float ws = 0.0f;
            for (int q = 0; q < np; ++q) {
                const float dx = bx[j] - H.x[(size_t)count * np + q], dy = by[j] - H.y[(size_t)count * np + q];
                w[(size_t)q] = 1.0f / std::max(.01f, dx*dx + dy*dy);
            }
            const int nearest=int(std::max_element(w.begin(),w.end())-w.begin());
            for(int q=0;q<np;q++) {
                if(!H.mesh.empty() && H.mesh[q]!=H.mesh[nearest]) w[q]=0;
                ws+=w[q];
            }
            for (int k = 0; k <= count; ++k) {
                float ox = 0.0f, oy = 0.0f;
                if (ws > 0.0f && k < count)
                    for (int q = 0; q < np; ++q) {
                        ox += w[(size_t)q] * (H.x[(size_t)k * np + q] - H.x[(size_t)count * np + q]);
                        oy += w[(size_t)q] * (H.y[(size_t)k * np + q] - H.y[(size_t)count * np + q]);
                    }
                if (ws > 0.0f) { ox /= ws; oy /= ws; }
                A.x[A.at(k, slot, j)] = bx[j] + ox;
                A.y[A.at(k, slot, j)] = by[j] + oy;
            }
        }
    }
}

// Adds a second artwork-motion source on top of the first (2026-12-01).
// Puppet pins (read from their streams) and the pixels of past frames are
// independent: After Effects hands a non-SmartFX effect its past frames WITHOUT
// the effects above it, so the pixels carry only what moves inside the source
// (a precomp's own animation - a walk cycle, a video) while the pins carry the
// Puppet deformation. Each track point therefore gets the pin position plus the
// pixel motion relative to now, resampled onto the pins' timeline.
inline void physArtAddMotion(const PhysRig& R, PhysArtResolved& dst, const PhysArtResolved& src) {
    using namespace detail;
    if (dst.count <= 0 || src.count <= 0) return;
    const int nT = trackCount(R);
    const float dsub = (float)std::max(1, dst.subdivisions), ssub = (float)std::max(1, src.subdivisions);
    for (int k = 0; k < dst.count; ++k) {
        const float back = (float)(dst.count - k) / dsub;                 // frames before now
        const float s = clampf((float)src.count - back * ssub, 0.0f, (float)src.count);
        const int s0 = (int)s, s1 = std::min(s0 + 1, src.count);
        const float f = s - (float)s0;
        for (int i = 0; i < nT; ++i) {
            int n; float len; float bx[PH_MAXJ], by[PH_MAXJ];
            const int slot = trackGet(R, i, n, bx, by, len);
            for (int j = 0; j < n; ++j) {
                const float sx = lerpf(src.x[src.at(s0, slot, j)], src.x[src.at(s1, slot, j)], f);
                const float sy = lerpf(src.y[src.at(s0, slot, j)], src.y[src.at(s1, slot, j)], f);
                dst.x[dst.at(k, slot, j)] += sx - src.x[src.at(src.count, slot, j)];
                dst.y[dst.at(k, slot, j)] += sy - src.y[src.at(src.count, slot, j)];
            }
        }
    }
}

// Points of one track at time tau (linear between samples; before the window
// the oldest sample holds).
inline void physArtRestAt(const PhysArtResolved& A, int slot, int n, double tau, double timeSec,
                          float fps, float* rx, float* ry) {
    float f = (float)((double)A.count + (tau - timeSec) * (double)fps * A.subdivisions);
    if (f < 0.0f) f = 0.0f;
    if (f > (float)A.count) f = (float)A.count;
    int k0 = (int)f;
    if (k0 >= A.count) k0 = A.count > 0 ? A.count - 1 : 0;
    const float t = f - (float)k0;
    const int k1 = std::min(A.count, k0 + 1);
    for (int j = 0; j < n; ++j) {
        rx[j] = lerpf(A.x[A.at(k0, slot, j)], A.x[A.at(k1, slot, j)], t);
        ry[j] = lerpf(A.y[A.at(k0, slot, j)], A.y[A.at(k1, slot, j)], t);
    }
}

// ----------------------------------------------------------- preview motion
// Eased move-and-hold between -1 and +1: a fast move takes `moveFrac` of each
// half cycle and the rest is a hold, so lag, overshoot and settle all show.
inline float physMoveHold(float cycles, float moveFrac) {
    const float ph = fractf(cycles) * 2.0f;                 // 0..2
    const float half = ph < 1.0f ? ph : ph - 1.0f;
    const float s = smoothstepf(0.0f, moveFrac, half) * 2.0f - 1.0f;   // -1 -> +1
    return ph < 1.0f ? s : -s;
}

namespace detail {
// smooth 1-D value noise in [-1, 1], periodic over `period` cells (so it loops)
inline float pvNoise(float x, uint32_t seed, int period) {
    const float fl = std::floor(x);
    int i0 = (int)fl % period; if (i0 < 0) i0 += period;
    const int i1 = (i0 + 1) % period;
    const float t = x - fl, s = t * t * (3.0f - 2.0f * t);
    const float a = hash1((uint32_t)i0 * 747796405u + seed) * 2.0f - 1.0f;
    const float b = hash1((uint32_t)i1 * 747796405u + seed) * 2.0f - 1.0f;
    return a + (b - a) * s;
}
inline float pvSin(float c) { return std::sin(2.0f * kPI * c); }
inline float pvCos(float c) { return std::cos(2.0f * kPI * c); }
// a quick hit that decays: 0 at u=0, peak soon after, then rings out
inline float pvKick(float u, float decay, float rings) {
    if (u <= 0.0f) return 0.0f;
    return std::exp(-u * decay) * std::sin(kPI * std::min(1.0f, u * 12.0f) * 0.5f) * std::cos(2.0f * kPI * u * rings);
}
// triangle wave -1..1
inline float pvTri(float c) { const float f = fractf(c); return f < 0.5f ? 4.0f * f - 1.0f : 3.0f - 4.0f * f; }
// point on a closed polygon path (n corners on the unit circle), u in [0,1)
inline void pvPoly(float u, int n, float& x, float& y) {
    const float f = fractf(u) * (float)n; const int k = (int)f; const float t = f - (float)k;
    const float a0 = 2.0f * kPI * (float)k / (float)n - kPI * 0.5f, a1 = 2.0f * kPI * (float)(k + 1) / (float)n - kPI * 0.5f;
    const float e = smoothstepf(0.0f, 1.0f, t);
    x = lerpf(std::cos(a0), std::cos(a1), e); y = lerpf(std::sin(a0), std::sin(a1), e);
}
// Thrust in amplitude units. Starts and ends at 0 so a Seamless Loop has no pop.
// pullFrac of the cycle eases out to -outA (the withdraw). slamFrac then
// ease-out slams to +inA and stops dead — that stop is what the flesh overshoots.
inline float pvThrust(float u, float pullFrac, float slamFrac, float outA, float inA) {
    u = fractf(u);
    const float slamEnd = std::min(0.98f, pullFrac + slamFrac);
    if (u < pullFrac) {
        const float t = smoothstepf(0.0f, 1.0f, u / std::max(pullFrac, 1.0e-3f));
        return lerpf(0.0f, -outA, t);
    }
    if (u < slamEnd) {
        const float t = (u - pullFrac) / std::max(slamEnd - pullFrac, 1.0e-3f);
        const float e = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        return lerpf(-outA, inA, e);
    }
    const float t = smoothstepf(0.0f, 1.0f, (u - slamEnd) / std::max(1.0f - slamEnd, 1.0e-3f));
    return lerpf(inA, 0.0f, t);
}
// Two lateral hits per cycle. 0 at the start, the middle and the end.
inline float pvClap(float u) {
    const float ph = fractf(u) * 2.0f;
    const float h = ph < 1.0f ? ph : ph - 1.0f;
    const float sgn = ph < 1.0f ? 1.0f : -1.0f;
    float s;
    if (h < 0.18f) {
        const float t = h / 0.18f;
        s = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    } else if (h < 0.62f) {
        s = 1.0f;
    } else {
        s = 1.0f - smoothstepf(0.62f, 1.0f, h);
    }
    return sgn * s;
}
// n short downward pumps per cycle, each one back to 0 before the next.
inline float pvPump(float u, int n) {
    const float p = fractf(u * (float)n);
    if (p < 0.22f) {
        const float t = p / 0.22f;
        return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    }
    return 1.0f - smoothstepf(0.22f, 1.0f, p);
}
} // namespace detail

/*
 * One cycle of a motion preset: offset (ox, oy) in px for amount A, rotation in
 * radians about a pivot at (layer centre x, centre y + pivY * half height).
 * Every preset is periodic in c (cycles), so a whole number of cycles loops.
 */
inline void physPreviewOffset(int mode, float c, float A, float& ox, float& oy, float& rot, float& pivY) {
    using namespace detail;
    ox = oy = rot = 0.0f; pivY = 0.0f;
    const float R = A / 120.0f;                      // rotation scales with Amount like Nod does
    const float u = fractf(c);
    switch (mode) {
    case PH_PV_SIDE:   ox = A * physMoveHold(c, 0.30f); break;
    case PH_PV_NOD:    oy = A * 0.6f * physMoveHold(c, 0.32f);
                       rot = 0.10f * R * physMoveHold(c, 0.32f); break;
    case PH_PV_CIRCLE: ox = A * pvCos(c); oy = A * 0.6f * pvSin(c); break;
    case PH_PV_HOP: {
        const float h = fractf(c * 1.5f) / 0.55f;                  // hop, then rest
        if (h < 1.0f) oy = -A * 4.0f * h * (1.0f - h);
        break; }
    case PH_PV_SHAKE: {
        const float s = fractf(c * 1.2f);
        const float env = std::exp(-s * 5.0f) * smoothstepf(0.0f, 0.04f, s);
        ox = A * 0.6f * env * pvSin(s * 9.0f);
        oy = A * 0.25f * env * std::sin(2.0f * kPI * s * 7.0f + 1.3f);
        break; }

    // ---- 40 more (2026-11-25) ----
    case PH_PV_CHEST_BOUNCE: {                        // two quick bounces per cycle, like a jog step
        const float b = fractf(c * 2.0f);
        oy = A * 0.35f * (b < 0.35f ? -std::sin(kPI * b / 0.35f) : 0.18f * std::sin(kPI * (b - 0.35f) / 0.65f));
        break; }
    case PH_PV_BREATHE:      oy = -A * 0.12f * (0.5f - 0.5f * pvCos(c)); rot = 0.01f * R * pvSin(c); break;
    case PH_PV_WALK_BOB:     oy = -A * 0.18f * std::fabs(pvSin(c)); ox = A * 0.12f * pvSin(c); rot = 0.025f * R * pvSin(c); break;
    case PH_PV_RUN_BOB:      oy = -A * 0.35f * std::fabs(pvSin(c * 2.0f)); ox = A * 0.08f * pvSin(c * 2.0f); rot = 0.05f * R * pvSin(c * 2.0f); break;
    case PH_PV_JUMP_LAND: {
        if (u < 0.12f)      oy = A * 0.25f * std::sin(kPI * u / 0.12f);                 // crouch
        else if (u < 0.55f) { const float h = (u - 0.12f) / 0.43f; oy = -A * 1.4f * 4.0f * h * (1.0f - h); }
        else if (u < 0.68f) oy = A * 0.35f * std::sin(kPI * (u - 0.55f) / 0.13f);       // land squash
        break; }
    case PH_PV_DOUBLE_JUMP: {
        if (u < 0.3f)       { const float h = u / 0.3f; oy = -A * 0.9f * 4.0f * h * (1.0f - h); }
        else if (u < 0.65f) { const float h = (u - 0.3f) / 0.35f; oy = -A * 1.2f * 4.0f * h * (1.0f - h); }
        else if (u < 0.75f) oy = A * 0.3f * std::sin(kPI * (u - 0.65f) / 0.1f);
        break; }
    case PH_PV_HEAD_TURN:    rot = 0.22f * R * physMoveHold(c, 0.28f); pivY = 0.8f; break;
    case PH_PV_HEAD_TILT:    rot = 0.16f * R * pvSin(c); pivY = 0.9f; ox = A * 0.05f * pvSin(c); break;
    case PH_PV_DANCE_GROOVE: ox = A * 0.45f * pvSin(c); oy = -A * 0.2f * std::fabs(pvSin(c * 2.0f)); rot = 0.06f * R * pvSin(c); break;
    case PH_PV_FIGURE_EIGHT: ox = A * pvSin(c); oy = A * 0.45f * pvSin(c * 2.0f); break;
    case PH_PV_BOUNCE:       oy = -A * 0.8f * std::fabs(pvSin(c * 1.5f)); break;
    case PH_PV_EARTHQUAKE:   ox = A * 0.25f * pvNoise(c * 40.0f, 11u, 40); oy = A * 0.18f * pvNoise(c * 40.0f, 23u, 40);
                             rot = 0.03f * R * pvNoise(c * 25.0f, 37u, 25); break;
    case PH_PV_IMPACT:       ox = -A * 0.6f * pvKick(u, 6.0f, 2.0f); oy = A * 0.15f * pvKick(u, 6.0f, 1.5f); break;
    case PH_PV_RECOIL: {
        const float k = u < 0.06f ? u / 0.06f : std::exp(-(u - 0.06f) * 6.0f);
        ox = -A * 0.7f * k * smoothstepf(0.0f, 1.0f, std::min(1.0f, u / 0.06f)); rot = -0.08f * R * k; pivY = 0.6f; break; }
    case PH_PV_WOBBLE_SPIN:  rot = 0.35f * R * pvSin(c * 3.0f) * pvSin(c); break;
    case PH_PV_PENDULUM:     rot = 0.35f * R * pvSin(c); pivY = -1.0f; break;
    case PH_PV_SWING_ARC:    ox = A * pvSin(c); oy = -A * 0.3f * pvSin(c) * pvSin(c); rot = 0.08f * R * pvSin(c); break;
    case PH_PV_ZIGZAG:       ox = A * pvTri(c * 2.0f); oy = A * 0.5f * pvTri(c); break;
    case PH_PV_DASH_STOP: {
        float s;
        if (u < 0.12f) s = smoothstepf(0.0f, 1.0f, u / 0.12f);          // dash right
        else if (u < 0.5f) s = 1.0f;                                    // hard stop, hold
        else s = 1.0f - smoothstepf(0.5f, 1.0f, u);                     // drift back
        ox = A * (s * 2.0f - 1.0f); break; }
    case PH_PV_WHIP_TURN:    rot = 0.4f * R * (u < 0.1f ? std::sin(kPI * 0.5f * u / 0.1f) : 1.0f - smoothstepf(0.4f, 1.0f, u)) - 0.2f * R; break;
    case PH_PV_FLOAT_DRIFT:  ox = A * 0.5f * pvSin(c); oy = A * 0.3f * pvSin(c * 2.0f + 0.25f); rot = 0.03f * R * pvSin(c); break;
    case PH_PV_WATER_BOB:    oy = A * 0.2f * pvSin(c); rot = 0.05f * R * pvSin(c + 0.25f); ox = A * 0.06f * pvSin(c); break;
    case PH_PV_SHIVER:       ox = A * 0.06f * pvNoise(c * 60.0f, 5u, 60); oy = A * 0.04f * pvNoise(c * 60.0f, 9u, 60); break;
    case PH_PV_HEARTBEAT: {
        const float p1 = std::exp(-std::pow((u - 0.10f) / 0.035f, 2.0f)), p2 = std::exp(-std::pow((u - 0.24f) / 0.035f, 2.0f));
        oy = -A * 0.25f * (p1 + 0.7f * p2); break; }
    case PH_PV_NOD_YES:      oy = A * 0.12f * std::fabs(pvSin(c * 3.0f)); rot = 0.05f * R * std::fabs(pvSin(c * 3.0f)); pivY = 0.8f; break;
    case PH_PV_SHAKE_NO:     rot = 0.12f * R * pvSin(c * 3.0f); ox = A * 0.05f * pvSin(c * 3.0f); pivY = 0.8f; break;
    case PH_PV_WIND_GUST: {
        const float g = smoothstepf(0.0f, 0.25f, u) * (1.0f - smoothstepf(0.55f, 0.9f, u));
        ox = A * 0.6f * g * (1.0f + 0.25f * pvNoise(c * 24.0f, 3u, 24)); rot = 0.05f * R * g; break; }
    case PH_PV_STOMP:        oy = u < 0.08f ? A * 0.5f * (u / 0.08f) : A * 0.5f * (1.0f - smoothstepf(0.08f, 0.9f, u)); break;
    case PH_PV_LEAN:         rot = 0.15f * R * physMoveHold(c, 0.4f); pivY = 1.0f; break;
    case PH_PV_FLINCH: {
        const float k = u < 0.05f ? u / 0.05f : std::exp(-(u - 0.05f) * 5.0f);
        ox = -A * 0.35f * k; oy = -A * 0.2f * k; rot = -0.06f * R * k; break; }
    case PH_PV_BUMPY_ROAD:   oy = -A * 0.15f * std::fabs(pvNoise(c * 16.0f, 17u, 16)) - A * 0.05f * std::fabs(pvSin(c * 8.0f)); break;
    case PH_PV_GALLOP:       oy = -A * 0.3f * std::fabs(pvSin(c * 2.0f)); rot = 0.08f * R * pvSin(c * 2.0f + 0.15f); ox = A * 0.05f * pvSin(c * 2.0f); break;
    case PH_PV_SQUARE_PATH:  { float x, y; pvPoly(u + 0.125f, 4, x, y); ox = A * 0.7f * x; oy = A * 0.7f * y; break; }
    case PH_PV_TRIANGLE_PATH:{ float x, y; pvPoly(u, 3, x, y); ox = A * 0.8f * x; oy = A * 0.8f * y; break; }
    case PH_PV_SPIRAL: {
        const float r = A * (0.2f + 0.8f * (0.5f - 0.5f * pvCos(c)));      // grows and shrinks: loops
        ox = r * pvCos(c * 4.0f); oy = r * 0.6f * pvSin(c * 4.0f); break; }
    case PH_PV_POGO: {
        const float h = fractf(c * 2.0f);
        oy = -A * 1.2f * 4.0f * h * (1.0f - h) + (h < 0.08f ? A * 0.2f * std::sin(kPI * h / 0.08f) : 0.0f); break; }
    case PH_PV_HIP_SHAKE: {
        const float burst = smoothstepf(0.0f, 0.05f, u) * (1.0f - smoothstepf(0.45f, 0.5f, u));
        ox = A * 0.25f * burst * pvSin(c * 12.0f); rot = 0.04f * R * burst * pvSin(c * 12.0f); pivY = -0.5f; break; }
    case PH_PV_PUNCH: {
        const float k = u < 0.07f ? smoothstepf(0.0f, 1.0f, u / 0.07f) : (u < 0.2f ? 1.0f : 1.0f - smoothstepf(0.2f, 0.6f, u));
        ox = A * 0.8f * k; rot = 0.04f * R * k; break; }
    case PH_PV_SPIN_360:     rot = 2.0f * kPI * smoothstepf(0.0f, 0.5f, u) * std::min(1.0f, R); break;
    case PH_PV_WANDER:       ox = A * 0.7f * pvNoise(c * 4.0f, 41u, 4); oy = A * 0.5f * pvNoise(c * 4.0f, 59u, 4); rot = 0.05f * R * pvNoise(c * 3.0f, 71u, 3); break;
    case PH_PV_ROCK:         rot = 0.12f * R * pvSin(c); pivY = 1.0f; ox = A * 0.15f * pvSin(c); break;
    case PH_PV_HOVER:        oy = A * 0.15f * pvSin(c * 2.0f); ox = A * 0.04f * pvSin(c); break;
    case PH_PV_ELASTIC_POP:  oy = -A * 0.5f * pvKick(u, 5.0f, 2.5f); break;
    case PH_PV_TURBULENCE:   ox = A * 0.35f * pvNoise(c * 10.0f, 83u, 10); oy = A * 0.35f * pvNoise(c * 10.0f, 97u, 10); rot = 0.06f * R * pvNoise(c * 8.0f, 101u, 8); break;

    // ---- adult cycles (2026-12-02). +x is the thrust, +y is down. ----
    // A long withdraw, a hard stop at the end of the slam, then a settle so the flesh rings.
    case PH_PV_BACKSHOTS: {
        const float s = pvThrust(u, 0.64f, 0.12f, 0.50f, 0.75f);
        ox = A * s; oy = A * 0.16f * std::max(s, 0.0f); rot = 0.05f * R * s; pivY = 0.25f; break; }
    case PH_PV_SLOW_BACKSHOTS: {
        const float s = pvThrust(u, 0.78f, 0.08f, 0.34f, 0.42f);
        ox = A * s; oy = A * 0.08f * std::max(s, 0.0f); rot = 0.035f * R * s; pivY = 0.25f; break; }
    case PH_PV_FAST_BACKSHOTS: {
        const float s = pvThrust(fractf(u * 2.0f), 0.52f, 0.14f, 0.40f, 0.70f);
        ox = A * s; oy = A * 0.10f * std::max(s, 0.0f); rot = 0.04f * R * s; break; }
    case PH_PV_DEEP_BACKSHOTS: {
        float s;
        if (u < 0.40f) s = lerpf(0.0f, -0.28f, smoothstepf(0.0f, 1.0f, u / 0.40f));
        else if (u < 0.52f) {
            const float t = (u - 0.40f) / 0.12f;
            s = lerpf(-0.28f, 0.88f, 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t));
        } else if (u < 0.82f) s = 0.88f;
        else s = lerpf(0.88f, 0.0f, smoothstepf(0.82f, 1.0f, u));
        ox = A * s; oy = A * 0.10f * std::max(s, 0.0f); rot = 0.04f * R * s; pivY = 0.2f; break; }
    case PH_PV_CHEEK_CLAP: {
        const float s = pvClap(u);
        ox = A * 0.72f * s; oy = A * 0.18f * std::fabs(s); rot = 0.06f * R * s; pivY = -0.1f; break; }
    case PH_PV_GRIND_CIRCLE:
        ox = A * 0.38f * pvSin(c); oy = A * 0.28f * pvCos(c); rot = 0.055f * R * pvSin(c); pivY = 0.35f; break;
    case PH_PV_COWGIRL: {
        float y;
        if (u < 0.40f) y = -0.62f * smoothstepf(0.0f, 1.0f, u / 0.40f);
        else if (u < 0.52f) {
            const float t = (u - 0.40f) / 0.12f;
            y = lerpf(-0.62f, 0.38f, 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t));
        } else if (u < 0.72f) y = 0.38f;
        else y = lerpf(0.38f, 0.0f, smoothstepf(0.72f, 1.0f, u));
        oy = A * y; ox = A * 0.08f * y; rot = 0.05f * R * y; pivY = 0.15f; break; }
    case PH_PV_MATING_PRESS: {
        const float p = pvPump(u, 4);
        oy = A * 0.34f * p; ox = A * 0.06f * p; rot = 0.03f * R * p; pivY = 0.4f; break; }
    case PH_PV_PRONE_ROCK: {
        const float s = pvThrust(u, 0.60f, 0.16f, 0.70f, 1.0f);
        rot = 0.22f * R * s; ox = A * 0.20f * s; pivY = 0.75f; break; }
    case PH_PV_STANDING_REAR: {
        const float s = pvThrust(u, 0.58f, 0.14f, 0.36f, 0.58f);
        ox = A * s; oy = A * 0.32f * s; rot = 0.045f * R * s; pivY = 0.1f; break; }
    case PH_PV_LAP_RIDE: {
        const float bump = std::exp(-std::pow((u - 0.62f) / 0.045f, 2.0f));
        ox = A * 0.36f * pvSin(c); oy = A * 0.16f * pvCos(c) + A * 0.42f * bump; rot = 0.04f * R * pvSin(c); pivY = 0.3f; break; }
    case PH_PV_SPANK: {
        const float k = pvKick(u, 3.2f, 3.5f);
        ox = A * 0.75f * k; oy = A * 0.12f * k; rot = 0.12f * R * k; pivY = 0.15f; break; }
    case PH_PV_ORAL_BOB: {
        const float s = pvThrust(u, 0.68f, 0.14f, 0.30f, 0.55f);
        oy = A * s; rot = 0.08f * R * s; pivY = -0.75f; break; }
    case PH_PV_CLIMAX: {
        const float env = std::sin(kPI * u);
        const float w = std::sin(2.0f * kPI * 7.0f * u * u);
        ox = A * 0.62f * env * w; oy = A * 0.14f * env * w; rot = 0.04f * R * env * w; break; }
    case PH_PV_SIDE_SPOON: {
        const float rock = physMoveHold(c, 0.28f);
        const float thrust = (u > 0.55f && u < 0.88f) ? std::sin(kPI * (u - 0.55f) / 0.33f) : 0.0f;
        ox = A * 0.30f * rock + A * 0.22f * thrust; oy = A * 0.12f * rock; rot = 0.09f * R * rock; pivY = 0.55f; break; }
    case PH_PV_WALL_PRESS: {
        float x;
        if (u < 0.14f) {
            const float t = u / 0.14f;
            x = 0.75f * (1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t));
        } else if (u < 0.78f) {
            const float w = (u - 0.14f) / 0.64f;
            x = 0.75f + 0.07f * std::sin(2.0f * kPI * 4.0f * w);
        } else x = lerpf(0.75f, 0.0f, smoothstepf(0.78f, 1.0f, u));
        ox = A * x; oy = A * 0.08f * x; rot = 0.03f * R * x; pivY = 0.2f; break; }
    case PH_PV_ALL_FOURS: {
        const float s = pvThrust(u, 0.48f, 0.10f, 0.35f, 0.70f);
        ox = A * 0.55f * s; oy = A * 0.48f * std::max(s, 0.0f); rot = 0.07f * R * s; pivY = 0.2f; break; }
    default: break;
    }
}

/*
 * Loop playback:
 *   Free           cycles = time * speed (the classic tuning preview)
 *   Seamless Loop  the speed is rounded so a whole number of cycles fits Loop
 *                  Length: the motion, and the physics answering it, repeat
 *                  exactly every Loop Length (the sim is a pure function of the
 *                  recent motion), so a comp of that length loops cleanly.
 *   Once           one cycle starting at Start Time, eased in and out, then the
 *                  layer stays put and the physics settles.
 */
// cycles after which a preset really repeats (the original Hop / Shake use 1.5 / 1.2 inner rates)
inline int physPreviewPeriod(int mode) { return mode == PH_PV_HOP ? 2 : (mode == PH_PV_SHAKE ? 5 : 1); }

inline Xf physPreviewXf(const PhysParams& P, double tau, float fullW, float fullH) {
    Xf m;
    if (P.pvMode <= PH_PV_NONE || P.pvAmount == 0.0f) return m;
    float c, env = 1.0f;
    const double rate = (double)P.pvSpeed * 0.4;                    // cycles per second
    if (P.pvLoop == PH_LOOP_SEAMLESS) {
        const double L = std::max(0.05, (double)P.pvLoopLen);
        const double per = (double)physPreviewPeriod(P.pvMode);       // cycles per repeat
        const double n = std::max(1.0, std::floor(L * rate / per + 0.5));
        c = (float)(std::fmod((tau - (double)P.pvStart) * n * per / L, 1.0e6 * per));
    } else if (P.pvLoop == PH_LOOP_ONCE) {
        const double t = tau - (double)P.pvStart;
        const double per = (double)physPreviewPeriod(P.pvMode);
        if (t <= 0.0 || t * rate >= per) return m;
        c = (float)(t * rate);
        const float q = (float)((double)c / per);
        env = smoothstepf(0.0f, 0.06f, q) * (1.0f - smoothstepf(0.94f, 1.0f, q));
    } else {
        c = (float)(tau * rate);
    }
    float ox, oy, rot, pivY;
    physPreviewOffset(P.pvMode, c, P.pvAmount, ox, oy, rot, pivY);
    rot = std::remainder(rot, 2.0f * kPI);                        // a full spin is no rotation at all
    ox *= env; oy *= env; rot *= env;
    const float px = fullW * 0.5f, py = fullH * 0.5f * (1.0f + clampf(pivY, -1.0f, 1.0f));
    const float cs = std::cos(rot), sn = std::sin(rot);
    m.a = cs; m.b = sn; m.c = -sn; m.d = cs;
    m.tx = px - (cs * px - sn * py) + ox;
    m.ty = py - (sn * px + cs * py) + oy;
    return m;
}

// --------------------------------------------------------------- simulation
inline PhysMotion physSampleMotion(const PhysInput& in, double tau) {
    PhysMotion r;
    if (!in.samples || in.nSamples <= 0) return r;
    const int W = in.nSamples - 1;
    float f = (float)((double)W + (tau - in.timeSec) * (double)in.fps * in.subdivisions);
    if (f <= 0.0f) return in.samples[0];
    if (f >= (float)W) return in.samples[W];
    const int i0 = (int)f;
    const float t = f - (float)i0;
    r.m = xfLerp(in.samples[i0].m, in.samples[i0 + 1].m, t);
    r.dx = lerpf(in.samples[i0].dx, in.samples[i0 + 1].dx, t);
    r.dy = lerpf(in.samples[i0].dy, in.samples[i0 + 1].dy, t);
    return r;
}

struct PhysTargetCtx {
    const PhysChain* C = nullptr;
    const PhysParams* P = nullptr;      // preset already applied
    const PhysInput* in = nullptr;
    float fullW = 0, fullH = 0;
    int   chainIndex = 0;
    PhysMotion end;                     // motion sample at the chain's end time
    float restAng[PH_MAXJ];             // rest bone angles
    float restLen[PH_MAXJ];
    const PhysArtResolved* art = nullptr;   // artwork motion, or null
    float endRx[PH_MAXJ], endRy[PH_MAXJ];   // artwork rest at the chain's end time
};

// Sway pose in layer space (rest joints + closed-form wave, forward kinematics).
inline void physSwayPose(const PhysTargetCtx& X, double tau, float* lx, float* ly) {
    const PhysChain& C = *X.C;
    const PhysParams& P = *X.P;
    const int nb = C.n - 1;
    lx[0] = C.rx[0]; ly[0] = C.ry[0];
    // with artwork motion the rest chain itself moves in time
    float ax[PH_MAXJ], ay[PH_MAXJ];
    if (X.art) {
        physArtRestAt(*X.art, X.chainIndex, C.n, tau, X.in->timeSec, X.in->fps, ax, ay);
        const float ms = P.motionScale;
        for (int j = 0; j < C.n; ++j) {
            ax[j] = X.endRx[j] + ms * (ax[j] - X.endRx[j]);
            ay[j] = X.endRy[j] + ms * (ay[j] - X.endRy[j]);
        }
        lx[0] = ax[0]; ly[0] = ay[0];
    }
    const bool on = (P.swStrength != 0.0f || P.swCurl != 0.0f);
    float accum = 0.0f;
    const float chainPh = C.phase * P.swPhaseVar;
    for (int j = 1; j <= nb; ++j) {
        if (on) {
            const float u = (float)j / (float)nb;
            const float ph = 2.0f * kPI * ((float)(tau * (double)P.swSpeed) - P.swLag * u + chainPh);
            const float gustN = vnoise1((float)(tau * (double)P.gustSpeed) + (float)X.chainIndex * 7.31f
                                        - u * P.gustTravel, (uint32_t)P.seed + 911u);
            const float amp = std::max(0.0f, 1.0f + P.gust * (2.0f * gustN - 1.0f));
            const float prof = std::pow(u, std::max(0.05f, P.swBend)) * (1.0f + P.swTipBoost * u);
            accum += (P.swStrength * amp * prof * std::sin(ph)
                      + P.swCurl * u * u * (0.5f + 0.5f * std::sin(ph - 1.2f))) / (float)nb * 2.0f;
        }
        if (X.art) {
            const float bx = ax[j] - ax[j - 1], by = ay[j] - ay[j - 1];
            if (!on) { lx[j] = lx[j - 1] + bx; ly[j] = ly[j - 1] + by; continue; }
            const float cs = std::cos(accum), sn = std::sin(accum);
            lx[j] = lx[j - 1] + bx * cs - by * sn;
            ly[j] = ly[j - 1] + bx * sn + by * cs;
            continue;
        }
        const float a = X.restAng[j] + accum;
        lx[j] = lx[j - 1] + std::cos(a) * X.restLen[j];
        ly[j] = ly[j - 1] + std::sin(a) * X.restLen[j];
    }
}

// World-space target pose at time tau. Also returns the layer->world scale.
inline void physTargets(const PhysTargetCtx& X, double tau, float* Tx, float* Ty,
                        Xf* mOut = nullptr, Xf* pvOut = nullptr) {
    const PhysParams& P = *X.P;
    const int n = X.C->n;
    float lx[PH_MAXJ], ly[PH_MAXJ];
    physSwayPose(X, tau, lx, ly);
    const Xf pv = physPreviewXf(P, tau, X.fullW, X.fullH);
    const PhysMotion mt = physSampleMotion(*X.in, tau);
    const float ms = P.motionScale, rr = P.rotResp;
    float ddx, ddy;
    X.end.m.applyLin(mt.dx - X.end.dx, mt.dy - X.end.dy, ddx, ddy);
    float r0ex = 0, r0ey = 0, r0tx = 0, r0ty = 0;
    for (int j = 0; j < n; ++j) {
        float qx, qy, ex, ey, wx, wy;
        pv.apply(lx[j], ly[j], qx, qy);
        X.end.m.apply(qx, qy, ex, ey);
        mt.m.apply(qx, qy, wx, wy);
        if (j == 0) { r0ex = ex; r0ey = ey; r0tx = wx; r0ty = wy; }
        Tx[j] = ex + ms * ((r0tx - r0ex) + rr * ((wx - r0tx) - (ex - r0ex)) + ddx);
        Ty[j] = ey + ms * ((r0ty - r0ey) + rr * ((wy - r0ty) - (ey - r0ey)) + ddy);
    }
    if (mOut) *mOut = mt.m;
    if (pvOut) *pvOut = pv;
}

// Re-simulate one chain from rest over the settle window. Outputs the posed
// and target joints in full-res LAYER space (preview motion included).
inline void physSimChain(const PhysRig& R, int ci, const PhysParams& P, const PhysInput& in,
                         float* outX, float* outY, float* tgtX, float* tgtY,
                         const PhysArtResolved* art = nullptr) {
    using detail::wrapPi;
    const PhysChain& C = R.ch[ci];
    const int n = C.n, nb = n - 1;
    const int W = std::max(1, (in.nSamples - 1)/in.subdivisions);
    const float fps = std::max(1.0f, in.fps);
    const int nsub = std::max(1, (int)std::ceil(120.0f / fps - 1e-3f));
    const float h = 1.0f / (fps * (float)nsub);
    const float stagF = std::min(C.stagger, (float)W * 0.25f);
    const double tEnd = in.timeSec - (double)(stagF / fps);
    const double t0w = in.timeSec - (double)W / (double)fps;
    const int steps = std::max(0, (int)std::floor((tEnd - t0w) / (double)h + 0.5));
    const double tStart = tEnd - (double)steps * (double)h;

    PhysTargetCtx X;
    X.C = &C; X.P = &P; X.in = &in; X.fullW = R.fullW; X.fullH = R.fullH; X.chainIndex = ci;
    X.end = physSampleMotion(in, tEnd);
    X.restAng[0] = 0; X.restLen[0] = 0;
    for (int j = 1; j < n; ++j) {
        const float dx = C.rx[j] - C.rx[j - 1], dy = C.ry[j] - C.ry[j - 1];
        X.restAng[j] = std::atan2(dy, dx);
        X.restLen[j] = std::sqrt(dx * dx + dy * dy);
    }
    if (art && art->count > 0) {
        X.art = art;
        physArtRestAt(*art, ci, n, tEnd, in.timeSec, fps, X.endRx, X.endRy);
    }

    float px[PH_MAXJ], py[PH_MAXJ], qx[PH_MAXJ], qy[PH_MAXJ];   // joints now / one step ago
    float Tx[PH_MAXJ], Ty[PH_MAXJ];                             // target pose
    float th[PH_MAXJ], om[PH_MAXJ], sc[PH_MAXJ], vs[PH_MAXJ];   // bend offset + speed, stretch + speed
    float aAct[PH_MAXJ], aT[PH_MAXJ];
    physTargets(X, tStart, Tx, Ty);
    for (int j = 0; j < n; ++j) {
        px[j] = qx[j] = Tx[j]; py[j] = qy[j] = Ty[j];
        th[j] = om[j] = sc[j] = vs[j] = 0.0f; aAct[j] = aT[j] = 0.0f;
    }

    /*
     * The model is Spine's physics constraint run down a bone chain. Each bone
     * carries one number, its bend away from where its parent says it should
     * point, and that number has:
     *   inertia   - when the bone's base moves, the tip tries to stay where it
     *               was in the world (0 = rigid, 1 = stays entirely);
     *   strength  - a spring returning the bend to zero;
     *   damping, mass, wind and gravity as torques.
     * A child is solved after its parent from the parent's NEW position, so
     * lag cascades root to tip (the travelling follow-through) and the system
     * is triangular: every stage is a plain damped oscillator, nothing can
     * feed back and flutter. Bone lengths are exact by construction.
     */
    float restWorld = 0.0f;
    for (int j = 1; j < n; ++j)
        restWorld += std::sqrt((Tx[j] - Tx[j - 1]) * (Tx[j] - Tx[j - 1]) + (Ty[j] - Ty[j - 1]) * (Ty[j] - Ty[j - 1]));
    // short things are stiffer than long ones (a leaf against a ponytail)
    const float lenK = clampf(std::sqrt(350.0f / std::max(20.0f, restWorld)), 0.7f, 1.8f);
    const float fHz = (0.6f + 5.0f * clampf(P.strength, 0.0f, 2.0f)) * lenK;
    const float kBase = (2.0f * kPI * fHz) * (2.0f * kPI * fHz) * std::max(0.05f, C.kMul);
    const float inert = clampf(P.inertia * C.inMul, 0.0f, 1.0f);
    const float hold = clampf(P.shapeHold, 0.0f, 1.0f);
    const float bendLim = clampf(P.bendLimit * C.bendMul, 0.02f, kPI);
    const float gdx = std::cos(P.gravDir - kPI * 0.5f), gdy = std::sin(P.gravDir - kPI * 0.5f);
    const float wdx0 = std::cos(P.windDir - kPI * 0.5f), wdy0 = std::sin(P.windDir - kPI * 0.5f);
    // Simulation Speed: the bones' own clock runs faster / slower than the
    // layer's (the motion they react to stays on the real timeline).
    const float spd = clampf(P.simSpeed, 0.05f, 4.0f);
    const float hs = h * spd;
    float kJ[PH_MAXJ], imJ[PH_MAXJ], dampJ[PH_MAXJ];
    for (int j = 0; j < n; ++j) {
        const float u = (float)j / (float)nb;
        const float loose = 1.0f - clampf(P.tipLoose * C.looseMul, 0.0f, 0.97f)
                                   * std::pow(u, std::max(0.1f, P.falloffCurve));
        const float m = std::max(0.1f, P.mass * std::max(0.1f, C.mMul))
                      * (1.0f + std::max(-0.9f, P.tipWeight * u));
        imJ[j] = 1.0f / m;
        kJ[j] = kBase * loose * loose;
        // explicit-integration stability
        const float lim = 0.45f / (imJ[j] * hs * hs);
        if (kJ[j] > lim) kJ[j] = lim;
        // Damping is a damping RATIO, so a loose heavy tip rings as readily as
        // the stiff root instead of going dead (0.5 -> ratio 0.3, 1.4 = critical)
        const float w0 = std::sqrt(kJ[j] * imJ[j]);
        dampJ[j] = std::exp(-2.0f * (0.6f * std::max(0.0f, P.damping * C.dMul)) * std::max(2.0f, w0) * hs);
    }
    const bool useWind = P.windForce != 0.0f;
    const bool useGrav = P.gravity != 0.0f;
    const bool useStretch = P.stretch > 0.0005f;
    // v3 forces
    const float drag = clampf(P.airDrag, 0.0f, 2.0f);
    const bool useDrag = drag > 0.0f;
    const bool useSwirl = useWind && P.windSwirl > 0.0f;
    const bool useFloor = P.floorOn;
    const bool useSdf = P.colSdf && P.colSdf->w > 1 && P.colSdf->h > 1;
    const bool useTarget = P.targetOn && P.targetStrength > 0.0f;
    float lvx[PH_MAXJ], lvy[PH_MAXJ];        // joint world velocity last step (px/s)
    for (int j = 0; j < n; ++j) lvx[j] = lvy[j] = 0.0f;
    // A contact (floor / body) turns the bone about its base so the tip sits
    // on the surface; Bounce sends the bend speed back out instead of killing it.
    auto contact = [&](int j, float nx2, float ny2, float lenNow, float aBase, float bounce) {
        const float na = std::atan2(ny2 - py[j - 1], nx2 - px[j - 1]);
        const float corr = wrapPi(na - aAct[j]);
        th[j] += corr;
        if (om[j] * corr < 0.0f) om[j] = -om[j] * bounce; else om[j] *= 0.6f;
        aAct[j] = aBase + th[j];
        px[j] = px[j - 1] + std::cos(aAct[j]) * lenNow;
        py[j] = py[j - 1] + std::sin(aAct[j]) * lenNow;
    };

    for (int s = 1; s <= steps; ++s) {
        const double tau = tStart + (double)s * (double)h;
        Xf mNow, pvNow;
        physTargets(X, tau, Tx, Ty, &mNow, &pvNow);
        for (int j = 0; j < n; ++j) { qx[j] = px[j]; qy[j] = py[j]; }
        px[0] = Tx[0]; py[0] = Ty[0];                    // the root is kinematic
        // wind, optionally swirling: its direction wanders with a slow noise
        float wdx = wdx0, wdy = wdy0;
        if (useSwirl) {
            const float sw = vnoise1((float)(tau * (double)(0.35f * std::max(0.05f, P.gustSpeed))) + (float)ci * 3.17f,
                                     (uint32_t)P.seed + 4271u);
            const float wa = P.windDir - kPI * 0.5f + clampf(P.windSwirl, 0.0f, 1.0f) * kPI * (2.0f * sw - 1.0f);
            wdx = std::cos(wa); wdy = std::sin(wa);
        }
        // floor line in world space (rides with the layer)
        float fpx = 0, fpy = 0, fnx = 0, fny = -1;
        if (useFloor) {
            const float ca = std::cos(P.floorAng), sa = std::sin(P.floorAng);
            float l0x, l0y, l1x, l1y, l2x, l2y, w0x, w0y, w1x, w1y, w2x, w2y;
            pvNow.apply(P.floorX, P.floorY, l0x, l0y);
            pvNow.apply(P.floorX + ca * 100.0f, P.floorY + sa * 100.0f, l1x, l1y);
            pvNow.apply(P.floorX + sa * 100.0f, P.floorY - ca * 100.0f, l2x, l2y);   // the up side
            mNow.apply(l0x, l0y, w0x, w0y); mNow.apply(l1x, l1y, w1x, w1y); mNow.apply(l2x, l2y, w2x, w2y);
            fpx = w0x; fpy = w0y;
            const float dx = w1x - w0x, dy = w1y - w0y;
            const float dl = std::sqrt(dx * dx + dy * dy);
            if (dl > 1e-5f) {
                fnx = -dy / dl; fny = dx / dl;
                if (fnx * (w2x - w0x) + fny * (w2y - w0y) < 0.0f) { fnx = -fnx; fny = -fny; }
            }
        }
        // tip target in world space
        float tgx = 0, tgy = 0;
        if (useTarget) {
            float lx, ly;
            pvNow.apply(P.targetX, P.targetY, lx, ly);
            mNow.apply(lx, ly, tgx, tgy);
        }
        // world <-> layer for the body field
        Xf toLayer, toWorld;
        float worldPerPx = 1.0f;
        if (useSdf) {
            const Xf pm = xfInverse(pvNow), mm = xfInverse(mNow);
            // world -> layer = mm then pm
            toLayer.a = mm.a * pm.a + mm.b * pm.c; toLayer.b = mm.a * pm.b + mm.b * pm.d;
            toLayer.c = mm.c * pm.a + mm.d * pm.c; toLayer.d = mm.c * pm.b + mm.d * pm.d;
            toLayer.tx = mm.tx * pm.a + mm.ty * pm.c + pm.tx; toLayer.ty = mm.tx * pm.b + mm.ty * pm.d + pm.ty;
            toWorld = xfInverse(toLayer);
            worldPerPx = std::max(0.01f, std::sqrt(std::fabs(toWorld.a * toWorld.d - toWorld.b * toWorld.c)));
        }
        float colCx = 0, colCy = 0, colRad = 0;
        if (P.collide && P.colR > 0.5f) {
            float lx, ly;
            pvNow.apply(P.colX, P.colY, lx, ly);
            mNow.apply(lx, ly, colCx, colCy);
            colRad = P.colR * std::max(0.01f, std::sqrt(std::fabs(mNow.a * mNow.d - mNow.b * mNow.c)));
        }
        for (int j = 1; j < n; ++j) {
            const float tdx = Tx[j] - Tx[j - 1], tdy = Ty[j] - Ty[j - 1];
            const float tlen = std::max(1e-4f, std::sqrt(tdx * tdx + tdy * tdy));
            aT[j] = std::atan2(tdy, tdx);
            const float parentDev = (j == 1) ? 0.0f : wrapPi(aAct[j - 1] - aT[j - 1]);
            const float aBase = aT[j] + parentDev;
            // ---- inertia: the tip tries to stay where it was ----
            const float sdx = qx[j] - px[j - 1], sdy = qy[j] - py[j - 1];
            const float sd = std::sqrt(sdx * sdx + sdy * sdy);
            if (inert > 0.0f && sd > 1e-4f) {
                th[j] += inert * wrapPi(std::atan2(sdy, sdx) - (aBase + th[j]));
                if (useStretch) sc[j] += inert * (sd / tlen - (1.0f + sc[j]));
            }
            // ---- spring, wind, gravity ----
            const float a0 = aBase + th[j];
            const float cs0 = std::cos(a0), sn0 = std::sin(a0);
            float torque = -kJ[j] * (hold * th[j] + (1.0f - hold) * (th[j] + parentDev));
            if (useGrav) torque += P.gravity * 40.0f * (cs0 * gdy - sn0 * gdx);
            if (useDrag) {
                // air resistance against the joint's world velocity: the bone
                // trails behind fast moves and streams out on a swing
                const float vperp = -sn0 * lvx[j] + cs0 * lvy[j];
                const float vlen = std::sqrt(lvx[j] * lvx[j] + lvy[j] * lvy[j]);
                float dq = -drag * 0.12f * vperp * std::min(1.0f, vlen / 400.0f + 0.25f);
                const float cap = 0.8f / std::max(1e-4f, imJ[j] * hs * hs);
                dq = clampf(dq, -cap, cap);
                torque += dq;
            }
            if (useTarget) {
                // the tip reaches toward a point (look-at / grab), the root not at all
                const float u = (float)j / (float)nb;
                const float want = std::atan2(tgy - py[j - 1], tgx - px[j - 1]);
                const float lim2 = 0.45f / (imJ[j] * hs * hs);
                const float g = std::min(clampf(P.targetStrength, 0.0f, 2.0f) * kBase * u * u, 0.5f * lim2);
                torque += g * wrapPi(want - a0);
            }
            if (useWind) {
                const float u = (float)j / (float)nb;
                const float gn = vnoise1((float)(tau * (double)P.gustSpeed) + (float)ci * 7.31f
                                         - u * P.gustTravel, (uint32_t)P.seed + 911u);
                const float wa = P.windForce * 40.0f * std::max(0.0f, 1.0f + P.gust * (2.0f * gn - 1.0f));
                torque += wa * (cs0 * wdy - sn0 * wdx);
            }
            om[j] += torque * imJ[j] * hs;
            th[j] += om[j] * hs;
            om[j] *= dampJ[j];
            // bend limit; the root bone is held tighter, it is the attachment
            const float lim = (j == 1) ? bendLim * 0.6f : bendLim;
            if (th[j] > lim) { th[j] = lim; if (om[j] > 0) om[j] = 0; }
            if (th[j] < -lim) { th[j] = -lim; if (om[j] < 0) om[j] = 0; }
            float lenNow = tlen;
            if (useStretch) {
                vs[j] += -kJ[j] * sc[j] * imJ[j] * hs;
                sc[j] += vs[j] * hs;
                vs[j] *= dampJ[j];
                sc[j] = clampf(sc[j], -0.6f * P.stretch, P.stretch);
                lenNow = tlen * (1.0f + sc[j]);
            } else sc[j] = 0.0f;
            aAct[j] = aBase + th[j];
            px[j] = px[j - 1] + std::cos(aAct[j]) * lenNow;
            py[j] = py[j - 1] + std::sin(aAct[j]) * lenNow;
            // ---- collision circle (rides with the layer) ----
            // The bone is a fixed length, so "push the joint out" means: turn
            // the bone about its base until the tip sits ON the circle (the
            // nearer of the two crossings), or straight away from the centre
            // when the base is so deep inside that the tip cannot reach the rim.
            if (colRad > 0.0f) {
                const float ex = px[j] - colCx, ey = py[j] - colCy;
                if (ex * ex + ey * ey < colRad * colRad) {
                    const float bx = px[j - 1], by = py[j - 1];
                    const float ux = colCx - bx, uy = colCy - by;
                    const float d = std::sqrt(ux * ux + uy * uy);
                    float nx2 = px[j], ny2 = py[j];
                    if (d > 1e-3f) {
                        const float kx = ux / d, ky = uy / d;
                        const float along = (d * d + lenNow * lenNow - colRad * colRad) / (2.0f * d);
                        const float h2 = lenNow * lenNow - along * along;
                        if (h2 >= 0.0f) {
                            const float hh = std::sqrt(h2);
                            const float ax = bx + kx * along - ky * hh, ay = by + ky * along + kx * hh;
                            const float cx = bx + kx * along + ky * hh, cy = by + ky * along - kx * hh;
                            const float da = (ax - px[j]) * (ax - px[j]) + (ay - py[j]) * (ay - py[j]);
                            const float dc = (cx - px[j]) * (cx - px[j]) + (cy - py[j]) * (cy - py[j]);
                            if (da <= dc) { nx2 = ax; ny2 = ay; } else { nx2 = cx; ny2 = cy; }
                        } else {
                            nx2 = bx - kx * lenNow; ny2 = by - ky * lenNow;
                        }
                    }
                    const float na = std::atan2(ny2 - py[j - 1], nx2 - px[j - 1]);
                    th[j] += wrapPi(na - aAct[j]);
                    om[j] *= 0.3f;
                    aAct[j] = aBase + th[j];
                    px[j] = px[j - 1] + std::cos(aAct[j]) * lenNow;
                    py[j] = py[j - 1] + std::sin(aAct[j]) * lenNow;
                }
            }
            // ---- floor: joints stay on the free side of the line ----
            if (useFloor) {
                const float dj = (px[j] - fpx) * fnx + (py[j] - fpy) * fny;
                if (dj < 0.0f) {
                    const float bx = px[j - 1], by = py[j - 1];
                    const float db = (bx - fpx) * fnx + (by - fpy) * fny;
                    float nx2, ny2;
                    if (db <= -lenNow) { nx2 = bx + fnx * lenNow; ny2 = by + fny * lenNow; }
                    else {
                        const float ftx = bx - db * fnx, fty = by - db * fny;   // foot of the base on the line
                        const float half = std::sqrt(std::max(0.0f, lenNow * lenNow - db * db));
                        const float lx = -fny, ly = fnx;
                        const float ax = ftx + lx * half, ay = fty + ly * half, cx = ftx - lx * half, cy = fty - ly * half;
                        const float da = (ax - px[j]) * (ax - px[j]) + (ay - py[j]) * (ay - py[j]);
                        const float dc = (cx - px[j]) * (cx - px[j]) + (cy - py[j]) * (cy - py[j]);
                        if (da <= dc) { nx2 = ax; ny2 = ay; } else { nx2 = cx; ny2 = cy; }
                    }
                    contact(j, nx2, ny2, lenNow, aBase, clampf(P.floorBounce, 0.0f, 1.0f));
                }
            }
            // ---- another layer's body (alpha): pushed out along its surface ----
            if (useSdf) {
                float lx, ly, dist, nx, ny;
                toLayer.apply(px[j], py[j], lx, ly);
                if (P.colSdf->sample(lx, ly, dist, nx, ny) && dist < P.colMargin) {
                    const float push = P.colMargin - dist;
                    float wx, wy;
                    toWorld.applyLin(nx, ny, wx, wy);
                    const float wl = std::sqrt(wx * wx + wy * wy);
                    if (wl > 1e-6f) { wx /= wl; wy /= wl; }
                    contact(j, px[j] + wx * push * worldPerPx, py[j] + wy * push * worldPerPx, lenNow, aBase, 0.15f);
                }
            }
        }
        for (int j = 0; j < n; ++j) {
            lvx[j] = (px[j] - qx[j]) / h;
            lvy[j] = (py[j] - qy[j]) / h;
        }
    }

    // ---- back to layer space ----
    if (X.art) {
        /*
         * With artwork motion the simulated chain is carried over as BEND: how
         * far each bone has turned from its target (and stretched), re-applied
         * to the chain detected in the CURRENT frame. The root therefore sits
         * exactly on the artwork, bone lengths are the current ones, and the
         * sub-pixel difference between the smoothed history and this frame's
         * detection cannot leak into the picture.
         */
        const float amt = clampf(P.amount, 0.0f, 2.0f);
        const float sgn = (X.end.m.a * X.end.m.d - X.end.m.b * X.end.m.c) < 0.0f ? -1.0f : 1.0f;
        PhysTargetCtx N = X;
        N.art = nullptr;                              // the current frame's own chain
        float lx[PH_MAXJ], ly[PH_MAXJ];
        physSwayPose(N, in.timeSec, lx, ly);
        const Xf pvNow = physPreviewXf(P, in.timeSec, R.fullW, R.fullH);
        for (int j = 0; j < n; ++j) pvNow.apply(lx[j], ly[j], tgtX[j], tgtY[j]);
        outX[0] = tgtX[0]; outY[0] = tgtY[0];
        for (int j = 1; j < n; ++j) {
            const float bx = tgtX[j] - tgtX[j - 1], by = tgtY[j] - tgtY[j - 1];
            const float dev = (steps > 0) ? sgn * amt * wrapPi(aAct[j] - aT[j]) : 0.0f;
            const float lenK2 = 1.0f + amt * sc[j];
            if (dev == 0.0f && lenK2 == 1.0f) {
                // keep the exact-rest path free of trig round-off
                outX[j] = outX[j - 1] + bx; outY[j] = outY[j - 1] + by;
                continue;
            }
            const float cs = std::cos(dev), sn = std::sin(dev);
            outX[j] = outX[j - 1] + (bx * cs - by * sn) * lenK2;
            outY[j] = outY[j - 1] + (bx * sn + by * cs) * lenK2;
        }
        return;
    }
    const Xf inv = xfInverse(X.end.m);
    const Xf pvEndInv = xfInverse(physPreviewXf(P, tEnd, R.fullW, R.fullH));
    const Xf pvNow = physPreviewXf(P, in.timeSec, R.fullW, R.fullH);
    const float amt = clampf(P.amount, 0.0f, 2.0f);
    for (int j = 0; j < n; ++j) {
        const float wx = lerpf(Tx[j], px[j], amt), wy = lerpf(Ty[j], py[j], amt);
        float ax, ay, bx, by;
        inv.apply(wx, wy, ax, ay);  pvEndInv.apply(ax, ay, bx, by);  pvNow.apply(bx, by, outX[j], outY[j]);
        inv.apply(Tx[j], Ty[j], ax, ay); pvEndInv.apply(ax, ay, bx, by); pvNow.apply(bx, by, tgtX[j], tgtY[j]);
    }
}

// A round body is ONE mass on a spring: it lags behind its anchor (the body's
// centre riding the layer / the artwork / the driver), overshoots and settles.
// Same Inertia / Strength / Damping / Mass / Gravity / Wind as the chains.
// Output: the mass's offset from its anchor, in layer px (before preview motion).
struct PhysBodySim {
    const PhysRig* R = nullptr; const PhysParams* P = nullptr; const PhysInput* in = nullptr;
    const PhysArtResolved* art = nullptr;
    int bi = 0, steps = 0, s = 0, slot = 0;
    float h = 0, fps = 1, ms = 1;
    double tEnd = 0, tStart = 0;
    PhysMotion end;
    bool useArt = false;
    float e0x[2] = { 0, 0 }, e0y[2] = { 0, 0 };
    float ax0 = 0, ay0 = 0, ox = 0, oy = 0, vx = 0, vy = 0;
    float radW = 1, im = 1, k = 1, hs = 1, damp = 1, bdrag = 0, inert = 0;
    float gdx = 0, gdy = 0, wdx = 0, wdy = 0;
    bool useWind = false, useGrav = false;

    void anchor(double tau, float& wx, float& wy) const {
        const PhysBody& B = R->bd[bi];
        float lx = B.cx, ly = B.cy;
        if (useArt) {
            float ax[2], ay[2];
            physArtRestAt(*art, slot, 2, tau, in->timeSec, fps, ax, ay);
            lx += ms * (ax[0] - e0x[0]); ly += ms * (ay[0] - e0y[0]);
        }
        const Xf pv = physPreviewXf(*P, tau, R->fullW, R->fullH);
        const PhysMotion mt = physSampleMotion(*in, tau);
        float qx, qy, ex, ey, tx, ty, ddx, ddy;
        pv.apply(lx, ly, qx, qy);
        end.m.apply(qx, qy, ex, ey);
        mt.m.apply(qx, qy, tx, ty);
        end.m.applyLin(mt.dx - end.dx, mt.dy - end.dy, ddx, ddy);
        wx = ex + ms * ((tx - ex) + ddx);
        wy = ey + ms * ((ty - ey) + ddy);
    }
    void setup(const PhysRig& Rr, int b, const PhysParams& Pp, const PhysInput& inp, const PhysArtResolved* ar) {
        R = &Rr; bi = b; P = &Pp; in = &inp; art = ar;
        const PhysBody& B = R->bd[bi];
        const int W = std::max(1, (in->nSamples - 1)/in->subdivisions);
        fps = std::max(1.0f, in->fps);
        const int nsub = std::max(1, (int)std::ceil(120.0f / fps - 1e-3f));
        h = 1.0f / (fps * (float)nsub);
        // neighbouring bodies answer a moment apart (the existing Stagger)
        tEnd = in->timeSec - (double)(std::min(B.stagger, (float)W * 0.25f) / fps);
        steps = std::max(0, (int)std::floor((tEnd - (in->timeSec - (double)W / (double)fps)) / (double)h + 0.5));
        tStart = tEnd - (double)steps * (double)h;
        end = physSampleMotion(*in, tEnd);
        ms = P->motionScale;
        slot = PH_MAXCH + bi;
        useArt = art && art->count > 0;
        if (useArt) physArtRestAt(*art, slot, 2, tEnd, in->timeSec, fps, e0x, e0y);
        anchor(tStart, ax0, ay0);
        const float rMean = 0.5f * (B.ra + B.rb);
        const float scale0 = std::sqrt(std::fabs(end.m.a * end.m.d - end.m.b * end.m.c));
        radW = std::max(1.0f, rMean * std::max(0.01f, scale0));
        const float lenK = clampf(std::sqrt(350.0f / std::max(20.0f, 2.0f * radW)), 0.7f, 1.8f);
        // a soft mass, not a stiff rod: about half the chain's root frequency reads as flesh / jelly
        const float fHz = 0.5f * (0.6f + 5.0f * clampf(P->strength, 0.0f, 2.0f)) * lenK;
        im = 1.0f / std::max(0.1f, P->mass * std::max(0.1f, B.mMul));
        k = (2.0f * kPI * fHz) * (2.0f * kPI * fHz) * std::max(0.05f, B.kMul);
        hs = h * clampf(P->simSpeed, 0.05f, 4.0f);
        if (k * im * hs * hs > 0.45f) k = 0.45f / (im * hs * hs);
        const float w0 = std::sqrt(k * im);
        // lighter damping than a chain: a jiggle has to ring once or twice to read
        damp = std::exp(-2.0f * (0.4f * std::max(0.0f, P->damping * B.dMul)) * std::max(2.0f, w0) * hs);
        bdrag = clampf(P->airDrag, 0.0f, 2.0f);
        inert = clampf(P->inertia * B.inMul * 1.5f, 0.0f, 1.0f);
        gdx = std::cos(P->gravDir - kPI * 0.5f); gdy = std::sin(P->gravDir - kPI * 0.5f);
        wdx = std::cos(P->windDir - kPI * 0.5f); wdy = std::sin(P->windDir - kPI * 0.5f);
        useWind = P->windForce != 0.0f; useGrav = P->gravity != 0.0f;
        s = 0; ox = oy = vx = vy = 0;
    }
    // one sub-step; false once this body has run all of its steps
    bool step() {
        if (s >= steps) return false;
        ++s;
        const double tau = tStart + (double)s * (double)h;
        float ax1, ay1;
        anchor(tau, ax1, ay1);
        // inertia: the mass tries to stay where it was while the anchor moves
        ox -= inert * (ax1 - ax0); oy -= inert * (ay1 - ay0);
        const float ax0p = ax0, ay0p = ay0;
        ax0 = ax1; ay0 = ay1;
        float fx = -k * ox, fy = -k * oy;
        if (useGrav) { fx += P->gravity * 40.0f * radW * gdx; fy += P->gravity * 40.0f * radW * gdy; }
        if (useWind) {
            const float gn = vnoise1((float)(tau * (double)P->gustSpeed) + (float)(bi + 20) * 7.31f,
                                     (uint32_t)P->seed + 911u);
            const float wa = P->windForce * 40.0f * radW * std::max(0.0f, 1.0f + P->gust * (2.0f * gn - 1.0f));
            float wx = wdx, wy = wdy;
            if (P->windSwirl > 0.0f) {
                const float sw = vnoise1((float)(tau * (double)(0.35f * std::max(0.05f, P->gustSpeed))) + (float)(bi + 20) * 3.17f,
                                         (uint32_t)P->seed + 4271u);
                const float an = P->windDir - kPI * 0.5f + clampf(P->windSwirl, 0.0f, 1.0f) * kPI * (2.0f * sw - 1.0f);
                wx = std::cos(an); wy = std::sin(an);
            }
            fx += wa * wx; fy += wa * wy;
        }
        if (bdrag > 0.0f) {
            // drag on the mass against its world velocity (anchor + jiggle)
            const float wvx = vx + (ax1 - ax0p) / h, wvy = vy + (ay1 - ay0p) / h;
            const float c = std::min(bdrag * 2.0f, 0.8f / std::max(1e-4f, im * hs));
            fx -= c * wvx; fy -= c * wvy;
        }
        vx += fx * im * hs; vy += fy * im * hs;
        ox += vx * hs; oy += vy * hs;
        vx *= damp; vy *= damp;
        const float d = std::sqrt(ox * ox + oy * oy), cap = 1.5f * radW;
        if (d > cap) { ox *= cap / d; oy *= cap / d; }
        return true;
    }
    void finish(float& outX, float& outY) const {
        // world offset -> layer px (linear parts only; preview motion is applied later)
        const Xf inv = xfInverse(end.m);
        const Xf pvInv = xfInverse(physPreviewXf(*P, tEnd, R->fullW, R->fullH));
        float lx, ly;
        inv.applyLin(ox, oy, lx, ly);
        pvInv.applyLin(lx, ly, outX, outY);
        const float amt = clampf(P->amount, 0.0f, 2.0f) * clampf(P->roundAmount, 0.0f, 3.0f);
        outX *= amt; outY *= amt;
    }
};

inline void physSimBody(const PhysRig& R, int bi, const PhysParams& P, const PhysInput& in,
                        const PhysArtResolved* art, float& outX, float& outY) {
    PhysBodySim S;
    S.setup(R, bi, P, in, art);
    while (S.step()) {}
    S.finish(outX, outY);
}

/*
 * PRESS: round bodies tagged [press] that touch push on each other. They are
 * stepped together; after every sub-step two touching masses may not close the
 * gap between them by more than a small squeeze (the lighter one gives way
 * more), and the closing speed is taken out with a little bounce. One side
 * swinging into the other shoves it, the way two soft forms crowd each other.
 */
inline void physSimPressGroup(const PhysRig& R, const std::vector<int>& ids, const PhysParams& P,
                              const PhysInput& in, const PhysArtResolved* art, PhysPose& pose) {
    const int n = (int)ids.size();
    std::vector<PhysBodySim> S((size_t)n);
    int most = 0;
    for (int i = 0; i < n; ++i) { S[(size_t)i].setup(R, ids[(size_t)i], P, in, art); most = std::max(most, S[(size_t)i].steps); }
    // pairs that touch at rest: centres closer than the sum of the radii (+30%)
    struct Pair { int a, b; };
    std::vector<Pair> pairs;
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j) {
            const PhysBody& A = R.bd[ids[(size_t)i]]; const PhysBody& B = R.bd[ids[(size_t)j]];
            const float ra = 0.5f * (A.ra + A.rb), rb = 0.5f * (B.ra + B.rb);
            const float d = std::sqrt((A.cx - B.cx) * (A.cx - B.cx) + (A.cy - B.cy) * (A.cy - B.cy));
            if (d < 1.3f * (ra + rb)) pairs.push_back({ i, j });
        }
    for (int it = 0; it < most; ++it) {
        // line the ends up: a body with fewer steps (Stagger) starts later
        for (int i = 0; i < n; ++i) if (most - it <= S[(size_t)i].steps) S[(size_t)i].step();
        for (const Pair& pr : pairs) {
            PhysBodySim& A = S[(size_t)pr.a]; PhysBodySim& B = S[(size_t)pr.b];
            float nx = B.ax0 - A.ax0, ny = B.ay0 - A.ay0;
            const float nl = std::sqrt(nx * nx + ny * ny);
            if (nl < 1e-3f) continue;
            nx /= nl; ny /= nl;
            const float allow = 0.12f * std::min(A.radW, B.radW);          // a little squeeze is allowed
            const float closing = (A.ox - B.ox) * nx + (A.oy - B.oy) * ny;  // > 0: the gap shrinks
            if (closing <= allow) continue;
            const float wa = A.im / (A.im + B.im), wb = 1.0f - wa;
            const float pen = closing - allow;
            A.ox -= nx * pen * wa; A.oy -= ny * pen * wa;
            B.ox += nx * pen * wb; B.oy += ny * pen * wb;
            const float rv = (A.vx - B.vx) * nx + (A.vy - B.vy) * ny;
            if (rv > 0.0f) {
                const float jn = rv * 1.3f;                                    // restitution 0.3
                A.vx -= nx * jn * wa; A.vy -= ny * jn * wa;
                B.vx += nx * jn * wb; B.vy += ny * jn * wb;
            }
        }
    }
    for (int i = 0; i < n; ++i) S[(size_t)i].finish(pose.box[ids[(size_t)i]], pose.boy[ids[(size_t)i]]);
}

inline void physSimulate(const PhysRig& R, const PhysParams& P, const PhysInput& in, PhysPose& pose) {
    pose.preview = physPreviewXf(P, in.timeSec, R.fullW, R.fullH);
    PhysArtResolved art;
    // a rig drawn in the editor is fixed in layer space, so there is no
    // artwork to follow: its motion sources are the layer and the driver
    // a rig drawn in the editor is not re-detected: its joints are tracked through
    // the artwork instead (Puppet pins / effects above move it)
    const bool usePins = (R.nChains + R.nBodies) > 0 && in.pins && in.pins->nPins > 0 && in.pins->count > 0;
    const bool useArt = usePins || ((R.nChains + R.nBodies) > 0 &&
        (R.fromMasks ? (in.track && !in.track->frames.empty()) : (in.art && !in.art->frames.empty())));
    if (usePins) {
        physArtPins(R, *in.pins, art);
        // pixel motion of the source (precomp animation, video) on top of Puppet
        PhysArtResolved px;
        if (R.fromMasks && in.track && !in.track->frames.empty()) physArtTrack(R, *in.track, P, px);
        else if (!R.fromMasks && in.art && !in.art->frames.empty()) physArtResolve(R, *in.art, P, px);
        physArtAddMotion(R, art, px);
    }
    else if (useArt) {
        if (R.fromMasks) physArtTrack(R, *in.track, P, art);
        else physArtResolve(R, *in.art, P, art);
    }
    for (int c = 0; c < R.nChains; ++c)
        physSimChain(R, c, P, in, pose.px[c], pose.py[c], pose.tx[c], pose.ty[c],
                     useArt ? &art : nullptr);
    std::vector<int> pressIds;
    for (int b = 0; b < R.nBodies; ++b) {
        if (R.bd[b].press) { pressIds.push_back(b); continue; }
        physSimBody(R, b, P, in, useArt ? &art : nullptr, pose.box[b], pose.boy[b]);
    }
    if (pressIds.size() == 1) physSimBody(R, pressIds[0], P, in, useArt ? &art : nullptr, pose.box[pressIds[0]], pose.boy[pressIds[0]]);
    else if (pressIds.size() > 1) physSimPressGroup(R, pressIds, P, in, useArt ? &art : nullptr, pose);
    // The synthetic motion drives the springs in world space. Present only the
    // relative deformation in layer space so real layer/Puppet animation survives.
    if (P.anchorMotion && P.pvMode > PH_PV_NONE) {
        const Xf inv = xfInverse(pose.preview);
        for (int c = 0; c < R.nChains; ++c) {
            for (int j = 0; j < R.ch[c].n; ++j) {
                inv.apply(pose.px[c][j], pose.py[c][j], pose.px[c][j], pose.py[c][j]);
                inv.apply(pose.tx[c][j], pose.ty[c][j], pose.tx[c][j], pose.ty[c][j]);
            }
        }
        pose.preview = Xf{};
    }
}

// ------------------------------------------------------------ round bodies
/*
 * The deformation that keeps a round form round. The mass has moved by (ox,oy);
 * the picture is mapped by
 *
 *      x  ->  x + w(r) * ( offset + (L - I)(x - centre) )
 *
 * w is a DOME: 1 over a rigid-ish core, falling to exactly 0 (with zero slope)
 * at the rim, so the near surface slides over a base that stays attached - the
 * highlight travels across the form like on a ball while the outline stays put.
 * L is a squash-and-stretch that keeps area (stretch s along the motion, 1/s
 * across) plus a small roll. The offset is clamped against the dome's steepest
 * slope so the mapping can never fold: the slide alone keeps the Jacobian
 * determinant inside [0.6, 1.4]; squash and roll are capped so the whole map
 * stays above 0.5 at default settings (measured by the preview guard).
 */
struct PhysBodyDef {
    float cx = 0, cy = 0, ex = 1, ey = 0, ra = 1, rb = 1;
    float ox = 0, oy = 0;                 // clamped offset, layer px
    float l00 = 0, l01 = 0, l10 = 0, l11 = 0;   // L - I
    float core = 0, profile = 0, gamma = 1;
    float rimHold = 1, skirt = 0;         // see physBodyWeight
    float reach = 1;                      // normalised radius where the weight reaches 0
};
inline float physBodyDome(const PhysBodyDef& D, float r) {
    // the dome ends a little INSIDE the fitted rim, so the antialiased
    // silhouette itself never moves at all
    r *= (1.0f / 0.955f);
    if (r >= 1.0f) return 0.0f;
    const float core = clampf(D.core, 0.0f, 0.9f);
    const float rr = r <= core ? 0.0f : (r - core) / (1.0f - core);
    const float q = 1.0f - rr * rr;
    const float wS = q * std::sqrt(std::sqrt(q));             // (1 - r^2)^1.25, a sphere cap with a soft rim
    const float wM = 1.0f - rr * rr * (3.0f - 2.0f * rr);     // smoothstep falloff
    const float w = lerpf(wM, wS, clampf(D.profile, 0.0f, 1.0f));
    return D.gamma == 1.0f ? w : std::pow(w, D.gamma);
}
/*
 * Rim Hold. At 1 the weight is the dome: the outline never moves and only the
 * near surface slides (subtle). At 0 the whole form, outline included, rides
 * with the mass: weight 1 everywhere inside, then easing to 0 across a soft
 * skirt OUTSIDE the rim so the artwork around it stretches smoothly instead of
 * tearing. In between is a blend: the form visibly travels and squashes while
 * its centre still leads its edge (the parallax that reads as volume).
 */
inline float physBodyWeight(const PhysBodyDef& D, float r) {
    const float dome = physBodyDome(D, r);
    if (D.rimHold >= 0.999f) return dome;
    float whole = 1.0f;
    if (r > 1.0f) {
        const float t = D.skirt > 1e-4f ? (r - 1.0f) / D.skirt : 2.0f;
        whole = t >= 1.0f ? 0.0f : 1.0f - t * t * (3.0f - 2.0f * t);
    }
    return lerpf(whole, dome, D.rimHold);
}
inline void physBodyPrepare(const PhysBody& B, float ox, float oy, const PhysParams& P, PhysBodyDef& D) {
    D.cx = B.cx; D.cy = B.cy; D.ex = B.ex; D.ey = B.ey;
    D.ra = std::max(1.0f, B.ra); D.rb = std::max(1.0f, B.rb);
    D.core = P.coreSize; D.profile = P.profile;
    D.gamma = 1.0f + 1.5f * clampf(P.bulge, 0.0f, 1.0f);
    D.rimHold = clampf(P.rimHold, 0.0f, 1.0f);
    D.skirt = clampf(P.skirt, 0.05f, 3.0f);
    D.reach = (D.rimHold >= 0.999f) ? 1.0f : 1.0f + D.skirt;
    // steepest slope of the weight, per unit of normalised radius
    float gmax = 1e-3f, prev = physBodyWeight(D, 0.0f);
    const int NS = 160;
    for (int i = 1; i <= NS; ++i) {
        const float w = physBodyWeight(D, D.reach * (float)i / (float)NS);
        gmax = std::max(gmax, std::fabs(w - prev) * (float)NS / D.reach);
        prev = w;
    }
    // the offset in the ellipse's own normalised units
    float ua = (ox * D.ex + oy * D.ey) / D.ra, ub = (-ox * D.ey + oy * D.ex) / D.rb;
    float um = std::sqrt(ua * ua + ub * ub);
    // Soft limit (tanh), so a hard move eases into the bound instead of
    // flattening against it: the slide alone keeps 0.6 <= det <= 1.4.
    const float lim = 0.40f / gmax;
    if (um > 1e-6f) { const float k = lim * std::tanh(um / lim) / um; ox *= k; oy *= k; um *= k; }
    D.ox = ox; D.oy = oy;
    D.l00 = D.l01 = D.l10 = D.l11 = 0.0f;
    const float om = std::sqrt(ox * ox + oy * oy);
    if (om > 1e-5f) {
        const float dx = ox / om, dy = oy / om;
        const float s = 1.0f + clampf(P.squash, 0.0f, 1.0f) * std::min(0.16f, um * 0.6f);
        const float across = lerpf(1.0f, 1.0f / s, clampf(P.keepVolume, 0.0f, 1.0f));
        // S = s * d d^T + across * n n^T
        const float s00 = s * dx * dx + across * dy * dy;
        const float s01 = (s - across) * dx * dy;
        const float s11 = s * dy * dy + across * dx * dx;
        // roll: a ball pushed sideways turns
        const float rMean = 0.5f * (D.ra + D.rb);
        const float phi = clampf(clampf(P.wobble, 0.0f, 1.0f) * 0.35f * ox / rMean, -0.14f, 0.14f);
        const float cs = std::cos(phi), sn = std::sin(phi);
        D.l00 = cs * s00 - sn * s01 - 1.0f;  D.l01 = cs * s01 - sn * s11;
        D.l10 = sn * s00 + cs * s01;         D.l11 = sn * s01 + cs * s11 - 1.0f;
    }
}
// Map one point (layer px). Returns the weight there.
inline float physBodyMap(const PhysBodyDef& D, float x, float y, float& X, float& Y) {
    const float ux = x - D.cx, uy = y - D.cy;
    const float a = (ux * D.ex + uy * D.ey) / D.ra, b = (-ux * D.ey + uy * D.ex) / D.rb;
    const float r = std::sqrt(a * a + b * b);
    X = x; Y = y;
    if (r >= D.reach) return 0.0f;
    const float w = physBodyWeight(D, r);
    if (w <= 0.0f) return 0.0f;
    // squash / roll act about the centre; past the rim they are measured at
    // the rim (not growing with distance) so the skirt only eases them out
    const float k = r > 1.0f ? 1.0f / r : 1.0f;
    X += w * (D.ox + k * (D.l00 * ux + D.l01 * uy));
    Y += w * (D.oy + k * (D.l10 * ux + D.l11 * uy));
    return w;
}

// ---------------------------------------------------------------- skinning
struct PhysSkin {
    int   n = 0;
    float Rx[PH_MAXS], Ry[PH_MAXS], tx[PH_MAXS], ty[PH_MAXS], s[PH_MAXS];   // rest curve + tangent + arc
    float Qx[PH_MAXS], Qy[PH_MAXS], ux[PH_MAXS], uy[PH_MAXS], sig[PH_MAXS]; // posed curve + tangent + stretch
    float len = 1, eps2 = 1;
};

namespace detail {
inline void catmull(const float* jx, const float* jy, int n, int seg, float t, float& ox, float& oy,
                    float& dx, float& dy) {
    auto P = [&](int i, float& x, float& y) {
        if (i < 0) { x = 2.0f * jx[0] - jx[1]; y = 2.0f * jy[0] - jy[1]; }
        else if (i >= n) { x = 2.0f * jx[n - 1] - jx[n - 2]; y = 2.0f * jy[n - 1] - jy[n - 2]; }
        else { x = jx[i]; y = jy[i]; }
    };
    float x0, y0, x1, y1, x2, y2, x3, y3;
    P(seg - 1, x0, y0); P(seg, x1, y1); P(seg + 1, x2, y2); P(seg + 2, x3, y3);
    const float t2 = t * t, t3 = t2 * t;
    ox = 0.5f * ((2.0f * x1) + (-x0 + x2) * t + (2.0f * x0 - 5.0f * x1 + 4.0f * x2 - x3) * t2
                 + (-x0 + 3.0f * x1 - 3.0f * x2 + x3) * t3);
    oy = 0.5f * ((2.0f * y1) + (-y0 + y2) * t + (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3) * t2
                 + (-y0 + 3.0f * y1 - 3.0f * y2 + y3) * t3);
    dx = 0.5f * ((-x0 + x2) + 2.0f * (2.0f * x0 - 5.0f * x1 + 4.0f * x2 - x3) * t
                 + 3.0f * (-x0 + 3.0f * x1 - 3.0f * x2 + x3) * t2);
    dy = 0.5f * ((-y0 + y2) + 2.0f * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3) * t
                 + 3.0f * (-y0 + 3.0f * y1 - 3.0f * y2 + y3) * t2);
}
} // namespace detail

inline void physBuildSkin(const PhysChain& C, const float* posedX, const float* posedY, PhysSkin& S) {
    const int nb = C.n - 1;
    S.n = nb * PH_SUB + 1;
    float rdl[PH_MAXS], qdl[PH_MAXS];
    for (int i = 0; i < S.n; ++i) {
        int seg = i / PH_SUB; float t = (float)(i % PH_SUB) / (float)PH_SUB;
        if (seg >= nb) { seg = nb - 1; t = 1.0f; }
        float dx, dy;
        detail::catmull(C.rx, C.ry, C.n, seg, t, S.Rx[i], S.Ry[i], dx, dy);
        float l = std::sqrt(dx * dx + dy * dy); rdl[i] = l;
        if (l < 1e-6f) { dx = 1; dy = 0; l = 1; }
        S.tx[i] = dx / l; S.ty[i] = dy / l;
        detail::catmull(posedX, posedY, C.n, seg, t, S.Qx[i], S.Qy[i], dx, dy);
        l = std::sqrt(dx * dx + dy * dy); qdl[i] = l;
        if (l < 1e-6f) { dx = S.tx[i]; dy = S.ty[i]; l = 1; }
        S.ux[i] = dx / l; S.uy[i] = dy / l;
        S.sig[i] = (rdl[i] > 1e-4f) ? clampf(qdl[i] / rdl[i], 0.25f, 4.0f) : 1.0f;
    }
    S.s[0] = 0;
    for (int i = 1; i < S.n; ++i)
        S.s[i] = S.s[i - 1] + std::sqrt((S.Rx[i] - S.Rx[i - 1]) * (S.Rx[i] - S.Rx[i - 1]) +
                                        (S.Ry[i] - S.Ry[i - 1]) * (S.Ry[i] - S.Ry[i - 1]));
    S.len = std::max(1e-3f, S.s[S.n - 1]);
    const float spacing = S.len / (float)(S.n - 1);
    S.eps2 = (0.6f * spacing) * (0.6f * spacing);
}

// Where does the rest point (x,y) go? Blend of the rigid frames carried along
// the curve, weighted 1/d^4: near the chain this is the nearest frame, far from
// it a smooth average, and it is continuous everywhere (no nearest-point
// switch, so nothing can tear). Returns the arc position and the distance.
// Weight of a chain's motion at arc length `arc` from its anchor (negative =
// behind the anchor, inside the body). Before 2026-12-01 this was
// smoothstep(0, blendLen, arc): everything behind the anchor was frozen, which
// draws a straight cut across the limb. Anchor Feather starts the fade that far
// behind the anchor; Anchor Fade shapes it. Feather 0 + Smooth is the old curve.
inline float physRootWeight(const PhysParams& P, float arc, float blendLen) {
    const float F = std::max(0.0f, P.anchorFeather);
    const float t = clampf((arc + F) / std::max(1.0f, blendLen + F), 0.0f, 1.0f);
    switch (P.anchorFade) {
        case 2:  return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);   // softer S
        case 3:  return t * t;                                            // long tail: barely moves near the anchor
        case 4:  return t;                                                // linear
        default: return t * t * (3.0f - 2.0f * t);                        // smooth (= smoothstep)
    }
}

inline void physSkinPoint(const PhysSkin& S, float x, float y, float volume,
                          float& ox, float& oy, float& arc, float& dist) {
    float sw = 0, sx = 0, sy = 0, sa = 0, dmin = FLT_MAX;
    for (int i = 0; i < S.n; ++i) {
        const float dx = x - S.Rx[i], dy = y - S.Ry[i];
        const float d2 = dx * dx + dy * dy;
        if (d2 < dmin) dmin = d2;
        const float q = d2 + S.eps2;
        const float w = 1.0f / (q * q);
        const float a = dx * S.tx[i] + dy * S.ty[i];
        const float nn = -dx * S.ty[i] + dy * S.tx[i];
        const float as = a * S.sig[i];
        const float ns = (volume != 0.0f) ? nn * std::pow(S.sig[i], -volume) : nn;
        sx += w * (S.Qx[i] + S.ux[i] * as - S.uy[i] * ns);
        sy += w * (S.Qy[i] + S.uy[i] * as + S.ux[i] * ns);
        sa += w * (S.s[i] + a);
        sw += w;
    }
    const float inv = 1.0f / sw;
    ox = sx * inv; oy = sy * inv; arc = sa * inv; dist = std::sqrt(dmin);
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

// Edge function evaluated in a canonical vertex order, so the two triangles
// sharing an edge compute EXACTLY negated values and every pixel centre on a
// shared edge is drawn once (no seams, no double blending).
inline float edgeFn(float ax, float ay, float bx, float by, float px, float py, bool& owner) {
    if (ax < bx || (ax == bx && ay < by)) {
        owner = true;
        return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
    }
    owner = false;
    return -((ax - bx) * (py - by) - (ay - by) * (px - bx));
}

struct RasterStyle { float alphaMul = 1.0f; float tint = 0.0f; float tr = 0, tg = 0, tb = 0; };

inline void rasterTri(const Img& src, Img& dst,
                      const float* X, const float* Y, const float* U, const float* V,
                      const RasterStyle& st) {
    float area = (X[1] - X[0]) * (Y[2] - Y[0]) - (Y[1] - Y[0]) * (X[2] - X[0]);
    if (std::fabs(area) < 1e-5f) return;
    const float sgn = area > 0 ? 1.0f : -1.0f;
    const float invA = 1.0f / std::fabs(area);
    int x0 = (int)std::ceil(std::min(X[0], std::min(X[1], X[2])));
    int x1 = (int)std::floor(std::max(X[0], std::max(X[1], X[2])));
    int y0 = (int)std::ceil(std::min(Y[0], std::min(Y[1], Y[2])));
    int y1 = (int)std::floor(std::max(Y[0], std::max(Y[1], Y[2])));
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > dst.w - 1) x1 = dst.w - 1; if (y1 > dst.h - 1) y1 = dst.h - 1;
    for (int y = y0; y <= y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        const float py = (float)y;
        for (int x = x0; x <= x1; ++x) {
            const float px = (float)x;
            bool o0, o1, o2;
            const float e0 = sgn * edgeFn(X[1], Y[1], X[2], Y[2], px, py, o0);
            const float e1 = sgn * edgeFn(X[2], Y[2], X[0], Y[0], px, py, o1);
            const float e2 = sgn * edgeFn(X[0], Y[0], X[1], Y[1], px, py, o2);
            if (sgn < 0) { o0 = !o0; o1 = !o1; o2 = !o2; }
            if (e0 < 0 || e1 < 0 || e2 < 0) continue;
            if ((e0 == 0 && !o0) || (e1 == 0 && !o1) || (e2 == 0 && !o2)) continue;
            const float l0 = e0 * invA, l1 = e1 * invA, l2 = e2 * invA;
            const float u = l0 * U[0] + l1 * U[1] + l2 * U[2];
            const float v = l0 * V[0] + l1 * V[1] + l2 * V[2];
            float c[4];
            samplePremul(src, u, v, c);
            float a = c[0] * st.alphaMul * (1.0f / 255.0f);
            if (a <= 0.0005f) continue;
            if (st.tint > 0.0f) {
                c[1] = lerpf(c[1], st.tr, st.tint); c[2] = lerpf(c[2], st.tg, st.tint);
                c[3] = lerpf(c[3], st.tb, st.tint);
            }
            PF_Pixel& d = dp[x];
            if (d.alpha == 0 || a >= 0.998f) {
                d.alpha = to8x(a * 255.0f); d.red = to8x(c[1]); d.green = to8x(c[2]); d.blue = to8x(c[3]);
            } else {
                const float da = d.alpha * (1.0f / 255.0f);
                const float oa = a + da * (1.0f - a);
                const float wS = a / oa, wD = 1.0f - wS;
                d.red = to8x(c[1] * wS + d.red * wD);
                d.green = to8x(c[2] * wS + d.green * wD);
                d.blue = to8x(c[3] * wS + d.blue * wD);
                d.alpha = to8x(oa * 255.0f);
            }
        }
    }
}

} // namespace detail

struct PhysMesh {
    int gs = 8, gw = 0, gh = 0;
    std::vector<float> rx, ry;          // rest node positions, buffer px
    std::vector<float> fx, fy;          // deformed node positions, buffer px (layer origin)
    std::vector<float> bx, by;          // rigid (preview motion only) node positions
    std::vector<uint8_t> active;        // per cell: has any alpha (dilated by one cell)
    std::vector<uint8_t> inked;         // per cell: really holds alpha
};

// Evaluate the forward map on the mesh nodes.
inline void physBuildMesh(const Img& src, float ds, const PhysParams& P, const PhysRig& R,
                          const PhysPose& pose, PhysMesh& M, PhysStats* stats) {
    if (ds <= 0.0f) ds = 1.0f;
    M.gs = std::max(2, (int)(P.meshPx * ds + 0.5f));
    const int gs = M.gs;
    M.gw = (src.w + gs) / gs + 2;
    M.gh = (src.h + gs) / gs + 2;
    const size_t nn = (size_t)M.gw * M.gh;
    M.rx.assign(nn, 0); M.ry.assign(nn, 0); M.fx.assign(nn, 0); M.fy.assign(nn, 0);
    M.bx.assign(nn, 0); M.by.assign(nn, 0);

    // ---- which cells hold any artwork ----
    const int cw = M.gw - 1, chh = M.gh - 1;
    std::vector<uint8_t> raw((size_t)cw * chh, 0);
    // node i sits at i*gs - 0.5 (x) and j*gs - 0.25 (y): never on a pixel centre
    for (int y = 0; y < src.h; ++y) {
        const PF_Pixel* sp = src.row(y);
        const int cy = std::min(chh - 1, (int)(((float)y + 0.25f) / (float)gs));
        uint8_t* rr = &raw[(size_t)cy * cw];
        int cx = 0, nextEdge = gs;      // cell cx covers x in [cx*gs - 0.5, (cx+1)*gs - 0.5)
        for (int x = 0; x < src.w; ++x) {
            if (x >= nextEdge) { ++cx; nextEdge += gs; }
            if (sp[x].alpha) rr[cx] = 1;
        }
    }
    M.inked = raw;
    M.active.assign((size_t)cw * chh, 0);
    for (int y = 0; y < chh; ++y)
        for (int x = 0; x < cw; ++x) {
            uint8_t a = 0;
            for (int oy = -1; oy <= 1 && !a; ++oy)
                for (int ox = -1; ox <= 1 && !a; ++ox) {
                    const int nx = x + ox, ny = y + oy;
                    if (nx < 0 || ny < 0 || nx >= cw || ny >= chh) continue;
                    a = raw[(size_t)ny * cw + nx];
                }
            M.active[(size_t)y * cw + x] = a;
        }

    // ---- skins ----
    std::vector<PhysSkin> skins((size_t)std::max(1, R.nChains));
    for (int c = 0; c < R.nChains; ++c) physBuildSkin(R.ch[c], pose.px[c], pose.py[c], skins[(size_t)c]);
    std::vector<PhysBodyDef> bodies((size_t)std::max(1, R.nBodies));
    for (int b = 0; b < R.nBodies; ++b) physBodyPrepare(R.bd[b], pose.box[b], pose.boy[b], P, bodies[(size_t)b]);

    const Xf& pv = pose.preview;
    const float invDs = 1.0f / ds;
    const float invCell = 1.0f / R.cell;
    const bool handles = R.handleMode && R.nFields > 0;
    const bool byShape = !handles && (P.influence == PH_INF_SHAPE);
    const size_t nCellsA = (size_t)R.aw * R.ah;
    const bool havePins = R.pinField >= 0 && R.hdist.size() >= (size_t)(R.pinField + 1) * nCellsA;
    // bilinear lookup of one geodesic field at a full-res layer position
    auto fieldAt = [&](int f, float fxl, float fyl) -> float {
        const float gx = clampf(fxl * invCell - 0.5f, 0.0f, (float)(R.aw - 1));
        const float gy = clampf(fyl * invCell - 0.5f, 0.0f, (float)(R.ah - 1));
        const int x0 = (int)gx, y0 = (int)gy;
        const int x1 = std::min(R.aw - 1, x0 + 1), y1 = std::min(R.ah - 1, y0 + 1);
        const float tx = gx - (float)x0, ty = gy - (float)y0;
        const float* F = &R.hdist[(size_t)f * nCellsA];
        const float a = F[(size_t)y0 * R.aw + x0], b = F[(size_t)y0 * R.aw + x1];
        const float c = F[(size_t)y1 * R.aw + x0], d = F[(size_t)y1 * R.aw + x1];
        const float big = 1.0e9f;
        const float m = std::min(std::min(a, b), std::min(c, d));
        if (m >= big) return FLT_MAX;
        // an unreached corner must not poison its neighbours
        const float cap = m + 4.0f * R.cell;
        return lerpf(lerpf(std::min(a, cap), std::min(b, cap), tx), lerpf(std::min(c, cap), std::min(d, cap), tx), ty);
    };
    float maxDisp = 0.0f;

    // ---- rigid objects: the rigid motion of each one's bone segment ----
    struct RigidXf { float ax = 0, ay = 0, qx = 0, qy = 0, cs = 1, sn = 0, rw = 0, margin = 0, fe = 0; };
    std::vector<RigidXf> rgx(R.rigids.size());
    for (size_t g = 0; g < R.rigids.size(); ++g) {
        const PhysRigid& G = R.rigids[g];
        RigidXf& T = rgx[g];
        T.margin = std::max(1.0f, P.meshPx * 1.25f);
        T.fe = G.feather >= 0.0f ? std::max(0.5f, G.feather) : std::max(2.0f, P.meshPx * 1.5f);
        if (G.chain < 0 || G.chain >= R.nChains) continue;
        const PhysChain& C = R.ch[G.chain];
        const int s = std::min(std::max(0, G.seg), C.n - 2);
        const float r0x = C.rx[s], r0y = C.ry[s], r1x = C.rx[s + 1], r1y = C.ry[s + 1];
        const float p0x = pose.px[G.chain][s], p0y = pose.py[G.chain][s];
        const float p1x = pose.px[G.chain][s + 1], p1y = pose.py[G.chain][s + 1];
        T.ax = r0x + (r1x - r0x) * G.t; T.ay = r0y + (r1y - r0y) * G.t;
        T.qx = p0x + (p1x - p0x) * G.t; T.qy = p0y + (p1y - p0y) * G.t;
        const float ang = std::atan2(p1y - p0y, p1x - p0x) - std::atan2(r1y - r0y, r1x - r0x);
        T.cs = std::cos(ang); T.sn = std::sin(ang);
        // near the chain's anchor its motion is faded in (Root Blend): so is
        // the object's, or it would tear off the pixels around it
        float arc = 0.0f;
        for (int j = 0; j < s; ++j) arc += std::sqrt((C.rx[j + 1] - C.rx[j]) * (C.rx[j + 1] - C.rx[j]) + (C.ry[j + 1] - C.ry[j]) * (C.ry[j + 1] - C.ry[j]));
        arc += G.t * std::sqrt((r1x - r0x) * (r1x - r0x) + (r1y - r0y) * (r1y - r0y));
        T.rw = physRootWeight(P, arc, std::max(1.0f, P.rootBlend * skins[(size_t)G.chain].len));
    }

    for (int j = 0; j < M.gh; ++j) {
        for (int i = 0; i < M.gw; ++i) {
            const size_t k = (size_t)j * M.gw + i;
            const float X = (float)(i * gs) - 0.5f, Y = (float)(j * gs) - 0.25f;
            M.rx[k] = X; M.ry[k] = Y;
            const float fxl = X * invDs, fyl = Y * invDs;        // full-res layer px
            float bx, by;
            pv.apply(fxl, fyl, bx, by);
            float ddx = 0, ddy = 0;
            // a node no drawn cell touches is never rasterised: skip the work
            {
                bool used = false;
                for (int oj = -1; oj <= 0 && !used; ++oj)
                    for (int oi = -1; oi <= 0 && !used; ++oi) {
                        const int ci = i + oi, cj = j + oj;
                        if (ci < 0 || cj < 0 || ci >= cw || cj >= chh) continue;
                        used = M.active[(size_t)cj * cw + ci] != 0;
                    }
                if (!used) {
                    M.bx[k] = bx * ds; M.by[k] = by * ds; M.fx[k] = M.bx[k]; M.fy[k] = M.by[k];
                    continue;
                }
            }

            float wgt[PH_MAXTR];
            bool any = false;
            for (int c = 0; c < PH_MAXTR; ++c) wgt[c] = 0.0f;
            if (byShape && !R.label.empty()) {
                // tent-weighted 5x5 window over the ownership map
                const float gx = fxl * invCell - 0.5f, gy = fyl * invCell - 0.5f;
                const int cx = (int)std::floor(gx + 0.5f), cy = (int)std::floor(gy + 0.5f);
                float total = 0.0f;
                for (int oy = -2; oy <= 2; ++oy)
                    for (int ox = -2; ox <= 2; ++ox) {
                        const int nx = cx + ox, ny = cy + oy;
                        const float wx = std::max(0.0f, 1.0f - std::fabs((float)nx - gx) / 2.5f);
                        const float wy = std::max(0.0f, 1.0f - std::fabs((float)ny - gy) / 2.5f);
                        const float w = wx * wy;
                        total += w;
                        if (nx < 0 || ny < 0 || nx >= R.aw || ny >= R.ah) continue;
                        const int lab = R.label[(size_t)ny * R.aw + nx];
                        if (lab >= 0 && lab < PH_MAXTR) { wgt[lab] += w; any = true; }
                    }
                if (any && total > 0.0f) {
                    // anything at least a third owned is fully owned: edge
                    // pixels must travel with their shape, not shear off it
                    float sum = 0.0f;
                    for (int c = 0; c < PH_MAXTR; ++c) sum += wgt[c];
                    const float norm = 1.0f / std::max(sum, total * 0.34f);
                    for (int c = 0; c < PH_MAXTR; ++c) wgt[c] *= norm;
                }
            }
            // ---- round bodies first: where a dome covers, the chains let go ----
            float free = 1.0f;
            for (int b = 0; b < R.nBodies; ++b) {
                const float own = (byShape && R.bd[b].label >= 0) ? wgt[R.bd[b].label] : 1.0f;
                if (own <= 0.0f) continue;
                float mx, my;
                const float w = physBodyMap(bodies[(size_t)b], fxl, fyl, mx, my);
                if (w <= 0.0f) continue;
                float qx, qy;
                pv.applyLin(mx - fxl, my - fyl, qx, qy);
                ddx += own * qx; ddy += own * qy;
                free = std::min(free, 1.0f - own * w);
                any = true;
            }
            if (handles) {
                /*
                 * RIG HANDLES. Every chain and the pins are handles; a pixel
                 * follows them in proportion to 1 / distance^falloff, where the
                 * distance is measured THROUGH the artwork. Pins (and anything
                 * out of reach) contribute zero displacement, so a pinned palm
                 * stays put and a bone on one finger cannot drag the next.
                 */
                const float e = 0.5f * R.cell, pw = std::max(0.5f, P.handleFalloff);
                const float reach = std::max(R.cell * 2.0f, P.handleReach);
                float wsum = 0.0f;
                if (havePins) {
                    const float d = fieldAt(R.pinField, fxl, fyl);
                    if (d < 1.0e8f) wsum += std::pow(1.0f / (d + e), pw);
                }
                float hw[PH_MAXCH];
                float craw = 0.0f;
                for (int c = 0; c < R.nChains; ++c) {
                    hw[c] = 0.0f;
                    const float d = fieldAt(c, fxl, fyl);
                    float radius = R.ch[c].reachRatio > 0 ? std::min(reach, std::max(2 * R.cell, R.ch[c].len * R.ch[c].reachRatio)) : reach;
                    if (R.ch[c].radPx > 0) radius = std::min(radius, std::max(2 * R.cell, R.ch[c].radPx));
                    if (d >= radius) continue;
                    const float fade = 1.0f - smoothstepf(0.6f * radius, radius, d);
                    hw[c] = std::pow(1.0f / (d + e), pw) * fade;
                    // without a pin a lone chain would own everything at any
                    // distance; the fade must survive the normalisation
                    craw = std::max(craw, fade);
                    wsum += hw[c];
                }
                if (wsum > 0.0f) {
                    const float inv = craw / wsum;
                    for (int c = 0; c < R.nChains; ++c) {
                        const float wn = hw[c] * inv;
                        if (wn < 0.002f) continue;
                        float sx, sy, arc, dist;
                        physSkinPoint(skins[(size_t)c], fxl, fyl, P.volume, sx, sy, arc, dist);
                        const float blendLen = std::max(1.0f, P.rootBlend * skins[(size_t)c].len);
                        const float w = wn * physRootWeight(P, arc, blendLen) * free;
                        ddx += w * (sx - bx); ddy += w * (sy - by);
                    }
                }
            }
            for (int c = 0; c < R.nChains && !handles; ++c) {
                const bool radial = !byShape || R.ch[c].label < 0;
                if (!radial && wgt[c] <= 0.0f) continue;
                float sx, sy, arc, dist;
                physSkinPoint(skins[(size_t)c], fxl, fyl, P.volume, sx, sy, arc, dist);
                float w = wgt[c];
                if (radial) {
                    const float q = clampf(dist / std::max(1.0f, P.radius), 0.0f, 1.0f);
                    w = std::pow(1.0f - smoothstepf(0.0f, 1.0f, q), std::max(0.1f, P.radFalloff));
                    wgt[c] = w;
                }
                // [r=px]: a hard influence radius around this bone
                if (R.ch[c].radPx > 0) { w *= 1.0f - smoothstepf(0.6f * R.ch[c].radPx, R.ch[c].radPx, dist); wgt[c] = w; }
                if (w <= 0.0f) continue;
                const float blendLen = std::max(1.0f, P.rootBlend * skins[(size_t)c].len);
                const float rootW = physRootWeight(P, arc, blendLen);
                wgt[c] = w * rootW * free;
                ddx += wgt[c] * (sx - bx);
                ddy += wgt[c] * (sy - by);
                any = true;
            }
            if (!byShape && !handles) {
                float sum = 0.0f;
                for (int c = 0; c < R.nChains; ++c) sum += wgt[c];
                if (sum > 1.0f) { ddx /= sum; ddy /= sum; }
            }
            // pins hold in every mode: nothing at a pin moves, easing in around it
            if (havePins && (ddx != 0.0f || ddy != 0.0f)) {
                const float d = fieldAt(R.pinField, fxl, fyl);
                const float soft = std::max(R.cell, handles ? R.cell * 1.5f : P.pinSoft);
                const float hold = d >= 1.0e8f ? 1.0f : smoothstepf(R.cell, soft + R.cell, d);   // one cell of margin is fully held
                ddx *= hold; ddy *= hold;
            }
            // rigid objects last: inside the outline (plus a margin that covers
            // the mesh cells its edge pixels sit in) the bone's rigid motion
            // replaces everything else
            for (size_t g = 0; g < rgx.size(); ++g) {
                const PhysRigid& G = R.rigids[g];
                const RigidXf& T = rgx[g];
                const float pad = T.margin + T.fe;
                if (fxl < G.x0 - pad || fxl > G.x1 + pad || fyl < G.y0 - pad || fyl > G.y1 + pad) continue;
                const size_t m = G.px.size();
                bool in = false;
                float d2 = FLT_MAX;
                for (size_t a = 0, b = m - 1; a < m; b = a++) {
                    const float ax = G.px[a], ay = G.py[a], bx2 = G.px[b], by2 = G.py[b];
                    if (((ay > fyl) != (by2 > fyl)) && (fxl < (bx2 - ax) * (fyl - ay) / (by2 - ay) + ax)) in = !in;
                    const float ex = bx2 - ax, ey = by2 - ay;
                    const float tt = clampf(((fxl - ax) * ex + (fyl - ay) * ey) / std::max(1e-6f, ex * ex + ey * ey), 0.0f, 1.0f);
                    const float qx = fxl - (ax + ex * tt), qy = fyl - (ay + ey * tt);
                    d2 = std::min(d2, qx * qx + qy * qy);
                }
                const float d = in ? 0.0f : std::sqrt(d2);
                const float w = 1.0f - smoothstepf(T.margin, T.margin + T.fe, d);
                if (w <= 0.0f) continue;
                float rx2 = 0.0f, ry2 = 0.0f;
                if (G.chain >= 0) {
                    const float px = fxl - T.ax, py = fyl - T.ay;
                    rx2 = T.rw * (T.qx + T.cs * px - T.sn * py - bx);
                    ry2 = T.rw * (T.qy + T.sn * px + T.cs * py - by);
                }
                ddx += (rx2 - ddx) * w; ddy += (ry2 - ddy) * w;
            }
            M.bx[k] = bx * ds; M.by[k] = by * ds;
            M.fx[k] = (bx + ddx) * ds; M.fy[k] = (by + ddy) * ds;
            const float mdx = M.fx[k] - X, mdy = M.fy[k] - Y;
            const float md = std::sqrt(mdx * mdx + mdy * mdy);
            if (md > maxDisp) maxDisp = md;
        }
    }
    if (stats) {
        stats->maxDisp = maxDisp;
        float mj = 0.0f;
        for (int j = 0; j < M.gh; ++j)
            for (int i = 0; i + 1 < M.gw; ++i) {
                const size_t k = (size_t)j * M.gw + i;
                // only where there is artwork: a step across empty space between
                // two shapes (or two fingers) stretches nothing visible
                if (j >= chh || i >= cw || !M.inked[(size_t)j * cw + i]) continue;
                const float ax = (M.fx[k + 1] - M.rx[k + 1]) - (M.fx[k] - M.rx[k]);
                const float ay = (M.fy[k + 1] - M.ry[k + 1]) - (M.fy[k] - M.ry[k]);
                mj = std::max(mj, std::sqrt(ax * ax + ay * ay) / (float)gs);
                if (j + 1 < M.gh) {
                    const size_t k2 = k + (size_t)M.gw;
                    const float cx = (M.fx[k2] - M.rx[k2]) - (M.fx[k] - M.rx[k]);
                    const float cy = (M.fy[k2] - M.ry[k2]) - (M.fy[k] - M.ry[k]);
                    mj = std::max(mj, std::sqrt(cx * cx + cy * cy) / (float)gs);
                }
            }
        stats->maxJump = mj;
    }
}

// Draw the mesh into dst (which must already be cleared). `rigid` draws the
// undeformed layer (preview motion only) - used for the onion skin and Mix.
inline int physRasterMesh(const Img& src, Img& dst, int ox, int oy, const PhysMesh& M,
                          bool rigid, const detail::RasterStyle& st) {
    const int cw = M.gw - 1, chh = M.gh - 1;
    const std::vector<float>& PX = rigid ? M.bx : M.fx;
    const std::vector<float>& PY = rigid ? M.by : M.fy;
    int drawn = 0;
    for (int j = 0; j < chh; ++j)
        for (int i = 0; i < cw; ++i) {
            if (!M.active[(size_t)j * cw + i]) continue;
            const size_t k00 = (size_t)j * M.gw + i, k10 = k00 + 1;
            const size_t k01 = k00 + (size_t)M.gw, k11 = k01 + 1;
            const size_t t[2][3] = { { k00, k10, k11 }, { k00, k11, k01 } };
            for (int q = 0; q < 2; ++q) {
                float X[3], Y[3], U[3], V[3];
                for (int v = 0; v < 3; ++v) {
                    X[v] = PX[t[q][v]] + (float)ox; Y[v] = PY[t[q][v]] + (float)oy;
                    U[v] = M.rx[t[q][v]]; V[v] = M.ry[t[q][v]];
                }
                detail::rasterTri(src, dst, X, Y, U, V, st);
                ++drawn;
            }
        }
    return drawn;
}

// ------------------------------------------------------------ bone overlay
namespace detail {
inline void blendPx(PF_Pixel& d, float r, float g, float b, float a) {
    if (a <= 0.0f) return;
    if (a > 1.0f) a = 1.0f;
    const float da = d.alpha * (1.0f / 255.0f);
    const float oa = a + da * (1.0f - a);
    if (oa <= 1e-5f) return;
    const float wS = a / oa, wD = 1.0f - wS;
    d.red = to8x(r * wS + d.red * wD);
    d.green = to8x(g * wS + d.green * wD);
    d.blue = to8x(b * wS + d.blue * wD);
    d.alpha = to8x(oa * 255.0f);
}
// A bone: a kite that swells just after the head and tapers to the tail.
inline void drawBone(Img& dst, float ax, float ay, float bx, float by, float wid,
                     float r, float g, float b, float op) {
    const float dx = bx - ax, dy = by - ay;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.5f) return;
    const float tx = dx / len, ty = dy / len;
    const int x0 = std::max(0, (int)std::floor(std::min(ax, bx) - wid - 2));
    const int x1 = std::min(dst.w - 1, (int)std::ceil(std::max(ax, bx) + wid + 2));
    const int y0 = std::max(0, (int)std::floor(std::min(ay, by) - wid - 2));
    const int y1 = std::min(dst.h - 1, (int)std::ceil(std::max(ay, by) + wid + 2));
    for (int y = y0; y <= y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = x0; x <= x1; ++x) {
            const float px = (float)x - ax, py = (float)y - ay;
            const float u = (px * tx + py * ty) / len;
            const float nrm = std::fabs(-px * ty + py * tx);
            if (u < -0.02f || u > 1.02f) continue;
            const float uc = clampf(u, 0.0f, 1.0f);
            const float half = wid * (uc < 0.16f ? (0.25f + 0.75f * uc / 0.16f)
                                                 : (0.12f + 0.88f * (1.0f - uc) / 0.84f));
            const float endFade = clampf(std::min(u + 0.02f, 1.02f - u) * len, 0.0f, 1.0f);
            const float cov = clampf(half - nrm + 0.5f, 0.0f, 1.0f) * endFade;
            if (cov > 0.0f) blendPx(dp[x], r, g, b, cov * op);
        }
    }
}
// a plain anti-aliased line of constant width (rigid-object outlines)
inline void drawLine(Img& dst, float ax, float ay, float bx, float by, float wid,
                     float r, float g, float b, float op) {
    const float dx = bx - ax, dy = by - ay;
    const float l2 = dx * dx + dy * dy;
    const float half = 0.5f * wid;
    const int x0 = std::max(0, (int)std::floor(std::min(ax, bx) - wid - 2));
    const int x1 = std::min(dst.w - 1, (int)std::ceil(std::max(ax, bx) + wid + 2));
    const int y0 = std::max(0, (int)std::floor(std::min(ay, by) - wid - 2));
    const int y1 = std::min(dst.h - 1, (int)std::ceil(std::max(ay, by) + wid + 2));
    for (int y = y0; y <= y1; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = x0; x <= x1; ++x) {
            const float px = (float)x - ax, py = (float)y - ay;
            const float u = l2 > 1e-6f ? clampf((px * dx + py * dy) / l2, 0.0f, 1.0f) : 0.0f;
            const float qx = px - dx * u, qy = py - dy * u;
            const float cov = clampf(half - std::sqrt(qx * qx + qy * qy) + 0.5f, 0.0f, 1.0f);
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

namespace detail {
// 3x5 glyphs for the rig readout ("B2 P1 R0"); bit 2 is the left column
inline void drawReadout(Img& dst, int x0, int y0, int sc, const char* text) {
    static const unsigned char D[10][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7} };
    static const unsigned char GB[5] = {6,5,6,5,6}, GP[5] = {7,5,7,4,4}, GR[5] = {6,5,6,5,5}, GG[5] = {7,4,5,5,7};
    for (int pass = 0; pass < 2; ++pass) {               // dark shadow, then white
        int x = x0 + (pass ? 0 : sc / 2 + 1);
        const int y = y0 + (pass ? 0 : sc / 2 + 1);
        for (const char* c = text; *c; ++c, x += 4 * sc) {
            const unsigned char* g = nullptr;
            if (*c >= '0' && *c <= '9') g = D[*c - '0'];
            else if (*c == 'B') g = GB; else if (*c == 'P') g = GP; else if (*c == 'R') g = GR; else if (*c == 'G') g = GG;
            if (!g) continue;
            for (int gy = 0; gy < 5; ++gy)
                for (int gx = 0; gx < 3; ++gx) {
                    if (!(g[gy] & (4 >> gx))) continue;
                    for (int py = 0; py < sc; ++py)
                        for (int px = 0; px < sc; ++px) {
                            const int X = x + gx * sc + px, Y = y + gy * sc + py;
                            if (X < 0 || Y < 0 || X >= dst.w || Y >= dst.h) continue;
                            PF_Pixel* q = dst.px(X, Y);
                            q->alpha = 255;
                            q->red = q->green = q->blue = (A_u_char)(pass ? 255 : 20);
                        }
                }
        }
    }
}
} // namespace detail

inline void physDrawBones(Img& dst, int ox, int oy, float ds, const PhysParams& P,
                          const PhysRig& R, const PhysPose& pose) {
    // Rig readout in the layer's top-left corner: Bones (chains), Pins, Round
    // bodies actually in use this frame. It is what to read first when a rig
    // drawn in the editor does not behave: it shows what the effect received.
    {
        char t[32];
        int n = 0;
        auto put = [&](char tag, int v) {
            t[n++] = tag;
            if (v > 99) v = 99;
            if (v >= 10) t[n++] = (char)('0' + v / 10);
            t[n++] = (char)('0' + v % 10);
            t[n++] = ' ';
        };
        put('B', R.nChains); put('P', (int)R.pins.size()); put('R', R.nBodies);
        if (!R.rigids.empty()) put('G', (int)R.rigids.size());
        t[n] = 0;
        const int sc = std::max(1, (int)(3.0f * ds * P.boneSize + 0.5f));
        detail::drawReadout(dst, ox + 4 * sc, oy + 4 * sc, sc, t);
    }
    for (int c = 0; c < R.nChains; ++c) {
        const PhysChain& C = R.ch[c];
        const float boneLen = C.len / (float)std::max(1, C.n - 1) * ds;
        const float wid = clampf(boneLen * 0.11f, 1.5f * std::max(0.5f, ds), 9.0f * ds) * P.boneSize;
        for (int j = 1; j < C.n; ++j)
            detail::drawBone(dst, pose.px[c][j - 1] * ds + ox, pose.py[c][j - 1] * ds + oy,
                             pose.px[c][j] * ds + ox, pose.py[c][j] * ds + oy, wid,
                             P.boneR, P.boneG, P.boneB, P.boneOpacity);
        for (int j = 0; j < C.n; ++j) {
            const float x = pose.px[c][j] * ds + ox, y = pose.py[c][j] * ds + oy;
            detail::drawDisc(dst, x, y, wid * 0.62f, 0.0f, 255, 255, 255, P.boneOpacity * 0.9f);
            detail::drawDisc(dst, x, y, wid * 0.36f, 0.0f, P.boneR * 0.75f, P.boneG * 0.55f, P.boneB * 0.55f,
                             P.boneOpacity);
        }
        // root marker: a ring
        detail::drawDisc(dst, pose.px[c][0] * ds + ox, pose.py[c][0] * ds + oy, wid * 1.7f,
                         std::max(1.2f, wid * 0.35f), 255, 255, 255, P.boneOpacity);
    }
    // rigid objects: an orange outline carried by their bone
    for (size_t g = 0; g < R.rigids.size(); ++g) {
        const PhysRigid& G = R.rigids[g];
        const size_t m = G.px.size();
        if (m < 3) continue;
        float ax = 0, ay = 0, qx0 = 0, qy0 = 0, cs = 1, sn = 0;
        const bool bound = G.chain >= 0 && G.chain < R.nChains;
        if (bound) {
            const PhysChain& C = R.ch[G.chain];
            const int s = std::min(std::max(0, G.seg), C.n - 2);
            ax = C.rx[s] + (C.rx[s + 1] - C.rx[s]) * G.t; ay = C.ry[s] + (C.ry[s + 1] - C.ry[s]) * G.t;
            const float p0x = pose.px[G.chain][s], p0y = pose.py[G.chain][s];
            const float p1x = pose.px[G.chain][s + 1], p1y = pose.py[G.chain][s + 1];
            qx0 = p0x + (p1x - p0x) * G.t; qy0 = p0y + (p1y - p0y) * G.t;
            const float ang = std::atan2(p1y - p0y, p1x - p0x) - std::atan2(C.ry[s + 1] - C.ry[s], C.rx[s + 1] - C.rx[s]);
            cs = std::cos(ang); sn = std::sin(ang);
        }
        auto at = [&](size_t i, float& x, float& y) {
            if (bound) { const float px = G.px[i] - ax, py = G.py[i] - ay; x = qx0 + cs * px - sn * py; y = qy0 + sn * px + cs * py; }
            else pose.preview.apply(G.px[i], G.py[i], x, y);
            x = x * ds + ox; y = y * ds + oy;
        };
        const float wid = std::max(1.0f, 1.6f * ds) * P.boneSize;
        for (size_t i = 0; i < m; ++i) {
            float x0, y0, x1, y1;
            at(i, x0, y0); at((i + 1) % m, x1, y1);
            detail::drawLine(dst, x0, y0, x1, y1, wid, 255, 150, 40, P.boneOpacity);
        }
        if (bound) detail::drawDisc(dst, qx0 * ds + ox, qy0 * ds + oy, wid * 2.6f, 0.0f, 255, 150, 40, P.boneOpacity);
    }
    // pins: a small teal disc with a ring
    for (size_t e = 0; e < R.pins.size(); ++e) {
        float qx, qy;
        pose.preview.apply(R.pins[e].cx, R.pins[e].cy, qx, qy);
        qx = qx * ds + ox; qy = qy * ds + oy;
        const float rr = clampf(R.pins[e].rad * ds * 0.6f, 4.0f * std::max(0.5f, ds), 11.0f * ds) * P.boneSize;
        detail::drawDisc(dst, qx, qy, rr * 1.55f, std::max(1.2f, rr * 0.3f), 255, 255, 255, P.boneOpacity);
        detail::drawDisc(dst, qx, qy, rr, 0.0f, 40, 205, 190, P.boneOpacity);
    }
    // round bodies: the rim, the rest centre, the displaced mass and the line between
    for (int b = 0; b < R.nBodies; ++b) {
        const PhysBody& B = R.bd[b];
        PhysBodyDef D;
        physBodyPrepare(B, pose.box[b], pose.boy[b], P, D);
        const float wid = clampf(0.5f * (B.ra + B.rb) * ds * 0.05f, 1.5f * std::max(0.5f, ds), 6.0f * ds) * P.boneSize;
        float px0 = 0, py0 = 0;
        for (int i = 0; i <= 72; ++i) {
            const float a = (float)i / 72.0f * 2.0f * kPI;
            const float lx = B.cx + std::cos(a) * B.ra * B.ex - std::sin(a) * B.rb * B.ey;
            const float ly = B.cy + std::cos(a) * B.ra * B.ey + std::sin(a) * B.rb * B.ex;
            float qx, qy;
            pose.preview.apply(lx, ly, qx, qy);
            qx = qx * ds + ox; qy = qy * ds + oy;
            if (i > 0 && (i & 1))            // dashed rim
                detail::drawBone(dst, px0, py0, qx, qy, wid * 0.45f, 255, 255, 255, P.boneOpacity * 0.85f);
            px0 = qx; py0 = qy;
        }
        float c0x, c0y, c1x, c1y;
        pose.preview.apply(B.cx, B.cy, c0x, c0y);
        pose.preview.apply(B.cx + D.ox, B.cy + D.oy, c1x, c1y);
        c0x = c0x * ds + ox; c0y = c0y * ds + oy; c1x = c1x * ds + ox; c1y = c1y * ds + oy;
        detail::drawBone(dst, c0x, c0y, c1x, c1y, wid, P.boneR, P.boneG, P.boneB, P.boneOpacity);
        detail::drawDisc(dst, c0x, c0y, wid * 1.5f, std::max(1.2f, wid * 0.4f), 255, 255, 255, P.boneOpacity);
        detail::drawDisc(dst, c1x, c1y, wid * 1.1f, 0.0f, 255, 255, 255, P.boneOpacity * 0.9f);
        detail::drawDisc(dst, c1x, c1y, wid * 0.7f, 0.0f, P.boneR, P.boneG, P.boneB, P.boneOpacity);
    }
}

struct PhysAttachment {
    Img part;
    float x=0,y=0,pivotX=.5f,pivotY=.05f,scale=1,turn=1;
    bool front=false;
};

// Attach to the same triangle the rasterizer draws. Its horizontal tangent
// gives rigid rotation while keeping local squash and shear out of the limb.
inline void physAttach(Img& dst,const PhysMesh& mesh,const PhysAttachment& a,
                       int ox,int oy,float ds,float mix) {
    const float u=clampf((a.x*ds+.5f)/mesh.gs,0,float(mesh.gw-1)-.001f);
    const float v=clampf((a.y*ds+.25f)/mesh.gs,0,float(mesh.gh-1)-.001f);
    const int i=int(u),j=int(v),k=j*mesh.gw+i;
    const float tx=u-i,ty=v-j;
    auto coordinate=[&](const std::vector<float>& f,const std::vector<float>& rest,float& tangent){
        auto p=[&](int index){return lerpf(rest[index],f[index],mix);};
        const float p00=p(k),p11=p(k+mesh.gw+1);
        if(tx>=ty){const float p10=p(k+1);tangent=p10-p00;return p00+tx*tangent+ty*(p11-p10);}
        const float p01=p(k+mesh.gw);tangent=p11-p01;return p00+ty*(p01-p00)+tx*tangent;
    };
    float dx,dy;
    const float cx=ox+coordinate(mesh.fx,mesh.bx,dx),cy=oy+coordinate(mesh.fy,mesh.by,dy);
    const float angle=std::atan2(dy,dx)*a.turn,cs=std::cos(angle),sn=std::sin(angle);
    const float px=a.pivotX*(a.part.w-1),py=a.pivotY*(a.part.h-1);
    const float rad=std::hypot(std::max(px,a.part.w-px),std::max(py,a.part.h-py))*a.scale+2;
    for(int y=std::max(0,int(std::floor(cy-rad)));y<std::min(dst.h,int(std::ceil(cy+rad+1)));y++)
        for(int x=std::max(0,int(std::floor(cx-rad)));x<std::min(dst.w,int(std::ceil(cx+rad+1)));x++){
            auto& d=*dst.px(x,y);if(!a.front && d.alpha==255)continue;
            float sx=px+((x-cx)*cs+(y-cy)*sn)/a.scale,sy=py+((y-cy)*cs-(x-cx)*sn)/a.scale;
            if(sx<=-1||sy<=-1||sx>=a.part.w||sy>=a.part.h)continue;
            float q[4]={};const int ix=int(std::floor(sx)),iy=int(std::floor(sy));
            for(int b=0;b<2;b++)for(int t=0;t<2;t++){
                if(ix+t<0||iy+b<0||ix+t>=a.part.w||iy+b>=a.part.h)continue;
                const auto p=*a.part.px(ix+t,iy+b);
                const float f=(t?sx-ix:1-sx+ix)*(b?sy-iy:1-sy+iy);
                q[0]+=p.alpha*f;q[1]+=p.red*f;q[2]+=p.green*f;q[3]+=p.blue*f;
            }
            const float fg=a.front?1.f:1-d.alpha/255.f,bg=a.front?1-q[0]/255.f:1.f;
            d={to8x(q[0]*fg+d.alpha*bg),to8x(q[1]*fg+d.red*bg),
               to8x(q[2]*fg+d.green*bg),to8x(q[3]*fg+d.blue*bg)};
        }
}
// ------------------------------------------------------------- the effect
// src: the layer. dst: the (possibly expanded) output; the layer's origin sits
// at (ox, oy) in it. P is the RAW parameter set (the preset is applied here).
inline void physRender(const Img& src, Img& dst, int ox, int oy, float ds,
                       const PhysParams& Praw, const PhysInput& in,
                       PhysRig* rigOut = nullptr, PhysPose* poseOut = nullptr,
                       PhysStats* statsOut = nullptr, const PhysExtRig* ext = nullptr,
                       const PhysAttachment* attached = nullptr,
                       const PhysPose* blendFrom = nullptr, float blendW = 1.0f,
                       bool simOnly = false) {
    const PhysParams P = physApplyPreset(Praw);
    if (ds <= 0.0f) ds = 1.0f;

    PhysRig rigLocal;  PhysRig& R = rigOut ? *rigOut : rigLocal;
    PhysPose poseLocal; PhysPose& pose = poseOut ? *poseOut : poseLocal;
    PhysStats stLocal; PhysStats& st = statsOut ? *statsOut : stLocal;
    st = PhysStats();

    physBuildRig(src, ds, P, R, true, ext);
    physSimulate(R, P, in, pose);
    if (blendFrom && blendW < 1.0f) {          // Freeze release: held pose -> live pose
        const float w = clampf(blendW, 0.0f, 1.0f);
        for (int c = 0; c < PH_MAXCH; ++c)
            for (int j = 0; j < PH_MAXJ; ++j) {
                pose.px[c][j] = lerpf(blendFrom->px[c][j], pose.px[c][j], w);
                pose.py[c][j] = lerpf(blendFrom->py[c][j], pose.py[c][j], w);
            }
        for (int b = 0; b < PH_MAXBD; ++b) {
            pose.box[b] = lerpf(blendFrom->box[b], pose.box[b], w);
            pose.boy[b] = lerpf(blendFrom->boy[b], pose.boy[b], w);
        }
        Xf& v = pose.preview; const Xf& f = blendFrom->preview;
        v.a = lerpf(f.a, v.a, w); v.b = lerpf(f.b, v.b, w); v.c = lerpf(f.c, v.c, w);
        v.d = lerpf(f.d, v.d, w); v.tx = lerpf(f.tx, v.tx, w); v.ty = lerpf(f.ty, v.ty, w);
    }
    if (P.poseMix < 1.0f) {                   // Ease In: rest -> simulated
        const float w = clampf(P.poseMix, 0.0f, 1.0f);
        for (int c = 0; c < PH_MAXCH; ++c)
            for (int j = 0; j < PH_MAXJ; ++j) {
                pose.px[c][j] = lerpf(pose.tx[c][j], pose.px[c][j], w);
                pose.py[c][j] = lerpf(pose.ty[c][j], pose.py[c][j], w);
            }
        for (int b = 0; b < PH_MAXBD; ++b) { pose.box[b] *= w; pose.boy[b] *= w; }
    }
    if (simOnly) return;

    PhysMesh M;
    physBuildMesh(src, ds, P, R, pose, M, &st);

    // clear: every output pixel is written
    for (int y = 0; y < dst.h; ++y) std::memset(dst.row(y), 0, sizeof(PF_Pixel) * (size_t)dst.w);

    const bool wantArt = (P.composite != PH_COMP_BONES);
    const float mix = clampf(P.mix, 0.0f, 1.0f);
    if (wantArt) {
        if (st.maxDisp < 0.02f) {
            // rest pose: a straight copy, bit-exact
            st.identity = true;
            for (int y = 0; y < src.h; ++y) {
                const int Y = y + oy;
                if (Y < 0 || Y >= dst.h) continue;
                const int xa = std::max(0, -ox), xb = std::min(src.w, dst.w - ox);
                if (xb > xa)
                    std::memcpy(dst.row(Y) + xa + ox, src.row(y) + xa, sizeof(PF_Pixel) * (size_t)(xb - xa));
            }
        } else {
            detail::RasterStyle plain;
            if (P.composite == PH_COMP_ONION) {
                detail::RasterStyle ghost;
                ghost.alphaMul = 0.38f; ghost.tint = 0.75f; ghost.tr = 90; ghost.tg = 190; ghost.tb = 255;
                physRasterMesh(src, dst, ox, oy, M, true, ghost);
            }
            if (mix >= 0.999f) {
                st.trisDrawn = physRasterMesh(src, dst, ox, oy, M, false, plain);
            } else {
                // cross-fade the deformed render with the undeformed layer
                std::vector<PF_Pixel> ta((size_t)dst.w * dst.h), tb((size_t)dst.w * dst.h);
                std::memset(ta.data(), 0, ta.size() * sizeof(PF_Pixel));
                std::memset(tb.data(), 0, tb.size() * sizeof(PF_Pixel));
                Img A = dst, B = dst;
                A.base = ta.data(); A.rowbytes = (int)(sizeof(PF_Pixel) * (size_t)dst.w);
                B.base = tb.data(); B.rowbytes = A.rowbytes;
                st.trisDrawn = physRasterMesh(src, A, ox, oy, M, false, plain);
                physRasterMesh(src, B, ox, oy, M, true, plain);
                for (int y = 0; y < dst.h; ++y) {
                    PF_Pixel* dp = dst.row(y);
                    const PF_Pixel* ap = A.row(y);
                    const PF_Pixel* bp = B.row(y);
                    for (int x = 0; x < dst.w; ++x) {
                        const float aa = ap[x].alpha * mix, ba = bp[x].alpha * (1.0f - mix);
                        const float oa = aa + ba;
                        if (oa <= 0.01f) continue;
                        const float r = (ap[x].red * aa + bp[x].red * ba) / oa;
                        const float g = (ap[x].green * aa + bp[x].green * ba) / oa;
                        const float b = (ap[x].blue * aa + bp[x].blue * ba) / oa;
                        detail::blendPx(dp[x], r, g, b, oa / 255.0f);
                    }
                }
            }
        }
    }

    if(attached && attached->part.base && wantArt)physAttach(dst,M,*attached,ox,oy,ds,mix);
    if (P.showBones || P.composite == PH_COMP_BONES) {
        if (wantArt && P.dimArt > 0.0f) {
            const float k = clampf(P.dimArt, 0.0f, 1.0f);
            for (int y = 0; y < dst.h; ++y) {
                PF_Pixel* dp = dst.row(y);
                for (int x = 0; x < dst.w; ++x) {
                    if (!dp[x].alpha) continue;
                    dp[x].red   = to8x(lerpf((float)dp[x].red, 122.0f, k));
                    dp[x].green = to8x(lerpf((float)dp[x].green, 126.0f, k));
                    dp[x].blue  = to8x(lerpf((float)dp[x].blue, 136.0f, k));
                }
            }
        }
        physDrawBones(dst, ox, oy, ds, P, R, pose);
    }
}

// Frames of margin the output needs beyond the layer, full-res px.
inline float physMargin(const PhysParams& Praw) {
    return (Praw.pvMode > PH_PV_NONE) ? std::fabs(Praw.pvAmount) : 0.0f;
}

} // namespace ztphys
