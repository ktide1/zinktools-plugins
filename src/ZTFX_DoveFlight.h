/*
 * ZTFX_DoveFlight.h - white doves built from real feathers, flying in comp 3D.
 *
 * WHAT THE REFERENCE PANELS DRAW
 *
 * The manga doves are not sprites and not a blurred white shape. Zoomed in:
 *   - every flight feather (10 primaries, ~12 secondaries, the tail fan) is
 *     its own outlined blade, and the blades overlap in a fixed order, so the
 *     lines you see are "this feather's edge lying on that one";
 *   - inside each blade there are short barb strokes running in from the
 *     trailing edge, longer where the wing turns away from the light;
 *   - the covert rows over the arm read as scallops;
 *   - the body is almost line-free white, with one heavier outer contour;
 *   - the near dove shows its feet and a fully fanned tail (landing flare).
 *
 * So the bird here is a rig: body + head (analytic ellipsoids, ray cast per
 * pixel), two wings with humerus / forearm / hand bones that fold, and cards
 * for every feather rooted on those bones. The flap cycle drives the bones;
 * the feathers follow, so a flap seen from any camera angle is right by
 * construction. Each card is projected through the real comp camera and
 * rasterised through a homography with pixel-true anti-aliasing (inside
 * function divided by its screen gradient), which is what gives constant-width
 * ink lines at any distance.
 *
 * Flight is closed form per bird (index, seed, time): no state, exact scrub.
 */
#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_CamAE.h"
#include <vector>
#include <algorithm>
#include <cmath>

namespace ztfx {
namespace dove {

// ------------------------------------------------------------------ enums
enum Mode {
    M_WANDER = 1, M_GLIDE_ACROSS, M_SPIRAL, M_ORBIT, M_SCATTER, M_LAND,
    M_FLY_PAST, M_HOVER, M_MANUAL, M_NUM_MODES = M_MANUAL
};
enum Pose { P_AUTO = 1, P_FLAP, P_GLIDE, P_SOAR, P_HOVER, P_PERCHED };
enum Style { S_MANGA = 1, S_CEL, S_SOFT, S_SILHOUETTE, S_HOLY, S_NUM_STYLES = S_HOLY };
enum Output { O_OVER = 1, O_ONLY, O_INK, O_MATTE };
enum Formation { F_CLUSTER = 1, F_V, F_LINE };

// ------------------------------------------------------------------ vectors
struct V3 {
    float x = 0, y = 0, z = 0;
    V3() {}
    V3(float a, float b, float c) : x(a), y(b), z(c) {}
};
inline V3 operator+(V3 a, V3 b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline V3 operator-(V3 a, V3 b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline V3 operator*(V3 a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
inline V3 operator*(float s, V3 a) { return V3(a.x * s, a.y * s, a.z * s); }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) {
    return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline float len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a) { const float l = len(a); return l > 1e-8f ? a * (1.0f / l) : V3(0, 0, 1); }
// rotate v about unit axis k by angle a (Rodrigues)
inline V3 rotAxis(V3 v, V3 k, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return v * c + cross(k, v) * s + k * (dot(k, v) * (1.0f - c));
}

inline float rnd(uint32_t seed, int i, int purpose) {
    return hash2(seed * 2654435761u + (uint32_t)purpose * 40503u, (uint32_t)i);
}
inline float rnds(uint32_t seed, int i, int purpose) { return rnd(seed, i, purpose) * 2.0f - 1.0f; }

const float DEG = 0.017453293f;
const float PI = 3.14159265f;

inline float smooth01(float x) { x = saturate(x); return x * x * (3.0f - 2.0f * x); }

// ------------------------------------------------------------------ params
struct Params {
    // flock
    int      count = 7;
    uint32_t seed = 11;
    int      mode = M_WANDER;
    V3       center{ 960, 540, 0 };     // comp/buffer px
    float    areaW = 1400, areaH = 600, areaD = 1200;
    V3       target{ 960, 700, 0 };     // land point / manual position
    float    radius = 420;              // spiral / orbit radius
    float    climb = 120;               // spiral climb px/sec
    float    direction = 20;            // glide-across heading, degrees (0 = screen right)
    float    speed = 260;               // px/sec
    float    startTime = 0;             // burst / landing timing (seconds)
    float    duration = 2.5f;           // landing approach length (seconds)
    float    stagger = 0.6f;            // per-bird timing spread (seconds)
    float    spread = 1.0f;             // scatter cone / formation spacing (0..2)
    bool     clockwise = false;
    int      formation = F_CLUSTER;
    // manual path (filled by the host from the keyframed point)
    V3       manPrev, manNow, manNext;  // position at t - dt, t, t + dt
    float    manDt = 1.0f / 24.0f;
    float    manHeading = 0;            // degrees, used when the point is not moving

    // bird
    float size = 220;                   // wingspan px at z = 0
    float sizeVar = 0.25f;
    float flapRate = 5.5f;              // beats / sec
    float flapVar = 0.2f;
    float glide = 0.35f;                // share of time gliding (Auto)
    float flapAmp = 1.0f;               // stroke size
    float bank = 1.0f;                  // roll into turns
    float tailFan = 0.35f;              // 0 closed .. 1 fully fanned (auto adds on hover)
    int   pose = P_AUTO;
    bool  feet = true;                  // show feet on hover / landing / perched

    // look
    int   style = S_MANGA;
    float bodyR = 0.98f, bodyG = 0.98f, bodyB = 0.97f;     // dove colour
    float inkR = 0.06f, inkG = 0.06f, inkB = 0.08f;        // line colour
    float shR = 0.62f, shG = 0.66f, shB = 0.78f;           // shadow colour (cel/soft)
    float ink = 1.6f;                   // line weight px @1080
    float detail = 1.0f;                // barb strokes / scallops amount
    float tone = 1.0f;                  // screentone amount (manga)
    float toneSize = 4.0f;              // screentone pitch px @1080
    V3    light{ 760, 260, 900 };       // light position (the burst), comp px
    float backlight = 0.6f;             // rim / translucency from a light behind
    float glow = 0.0f;                  // bloom amount
    float opacity = 1.0f;
    float aperture = 0, focus = 1500, maxBlur = 20;

    int   output = O_OVER;
    CamAE cam;
    float time = 0;                     // seconds
    float pxScale = 1.0f;               // buffer height / 1080 (line widths)
    float ds = 1.0f;                    // downsample factor (Half res = 0.5) for fixed px motions
};

// ------------------------------------------------------------------ flight
struct BirdState {
    V3    pos, fwd, up, right;
    float flapPhase = 0;   // 0..1
    float flapGate = 1;    // 0 glide pose .. 1 full flapping
    float fold = 0;        // 0 open .. 1 tucked (perched)
    float hover = 0;       // 0 cruise .. 1 hover / landing flare
    float soar = 0;        // wings held up in a V
    float tailFan = 0;
    float feet = 0;        // 0 tucked .. 1 dangling
    float size = 0;
    bool  visible = true;
};

// raw path position for bird i at time t (before orientation)
inline V3 pathPos(const Params& P, int i, float t, float& hoverOut, float& foldOut, bool& vis) {
    const uint32_t S = P.seed;
    hoverOut = 0; foldOut = 0; vis = true;
    const V3 home(P.center.x + rnds(S, i, 10) * P.areaW * 0.5f,
                  P.center.y + rnds(S, i, 11) * P.areaH * 0.5f,
                  P.center.z + rnds(S, i, 12) * P.areaD * 0.5f);
    const float sp = P.speed * (0.8f + 0.4f * rnd(S, i, 13));
    switch (P.mode) {
    default:
    case M_WANDER: {
        // Bounded wandering: each axis is a sum of two slow sines with random
        // phase, scaled to the flock area. The path can never leave the volume
        // (an integrated heading drifts into the lens), and the frequencies are
        // set so the bird's average speed matches Flight Speed.
        const float ax = std::max(P.areaW, 40.0f) * 0.5f, ay = std::max(P.areaH, 40.0f) * 0.5f;
        const float az = std::max(P.areaD, 40.0f) * 0.5f;
        const float amp = std::sqrt(ax * ax + ay * ay * 0.3f + az * az) + 1.0f;
        const float w = sp / amp * 0.9f;
        auto osc = [&](int k) {
            const float w1 = w * (0.55f + 0.35f * rnd(S, i, 40 + k));
            const float w2 = w * (1.10f + 0.60f * rnd(S, i, 50 + k));
            return 0.62f * std::sin(w1 * t + rnd(S, i, 60 + k) * 6.2832f)
                 + 0.38f * std::sin(w2 * t + rnd(S, i, 70 + k) * 6.2832f);
        };
        return V3(P.center.x + ax * osc(0), P.center.y + ay * 0.8f * osc(1), P.center.z + az * osc(2));
    }
    case M_GLIDE_ACROSS: {
        const float a = P.direction * DEG;
        const V3 dir(std::cos(a), std::sin(a), 0.0f);
        const V3 side(-dir.y, dir.x, 0.0f);
        const float L = std::max(P.areaW, 400.0f) * 2.2f;
        float s = std::fmod(sp * t + rnd(S, i, 15) * L, L);
        if (s < 0) s += L;
        s -= L * 0.5f;
        const float lane = rnds(S, i, 16) * P.areaH * 0.5f;
        const float bob = std::sin(t * 1.3f + i) * 14.0f * P.ds;
        return P.center + dir * s + side * lane + V3(0, bob, rnds(S, i, 12) * P.areaD * 0.5f);
    }
    case M_SPIRAL:
    case M_ORBIT: {
        const float R = P.radius * (0.55f + 0.45f * rnd(S, i, 17));
        const float w = sp / std::max(R, 30.0f) * (P.clockwise ? -1.0f : 1.0f);
        const float ang = w * t + rnd(S, i, 18) * 2.0f * PI;
        float y;
        if (P.mode == M_SPIRAL) {
            const float H = std::max(P.areaH, 100.0f) * 1.6f;
            float c = std::fmod(P.climb * t + rnd(S, i, 19) * H, H);
            if (c < 0) c += H;
            y = P.center.y + H * 0.5f - c;
        } else {
            y = P.center.y + rnds(S, i, 11) * P.areaH * 0.25f + std::sin(t * 0.8f + i * 1.7f) * 30.0f * P.ds;
        }
        return V3(P.center.x + std::cos(ang) * R, y, P.center.z + std::sin(ang) * R);
    }
    case M_SCATTER: {
        const float tl = t - (P.startTime + rnd(S, i, 20) * P.stagger);
        // perched cluster on a small disc around the point
        const float ca = rnd(S, i, 21) * 2.0f * PI, cr = std::sqrt(rnd(S, i, 22)) * P.size * 0.9f * (0.6f + P.spread);
        const V3 perch(P.target.x + std::cos(ca) * cr, P.target.y, P.target.z + std::sin(ca) * cr);
        if (tl <= 0) { foldOut = 1; return perch; }
        // launch direction: up and outward, cone set by Spread
        const float az = rnd(S, i, 23) * 2.0f * PI;
        const float el = (35.0f + 50.0f * rnd(S, i, 24)) * DEG / std::max(0.3f, 0.5f + P.spread * 0.5f);
        const V3 dir = norm(V3(std::cos(az) * std::cos(el), -std::sin(el), std::sin(az) * std::cos(el)));
        // fast launch easing into cruise, curving outward
        const float k = 1.6f;
        const float dist = sp * 1.6f * (1.0f - std::exp(-k * tl)) / k + sp * 0.9f * tl;
        const V3 curve = V3(std::cos(az + 1.2f), 0, std::sin(az + 1.2f)) * (dist * 0.15f * rnds(S, i, 25));
        hoverOut = std::max(0.0f, 1.0f - tl / 0.45f);
        foldOut = std::max(0.0f, 1.0f - tl / 0.12f);
        return perch + dir * dist + curve;
    }
    case M_LAND: {
        const float tArr = P.startTime + P.duration + rnd(S, i, 20) * P.stagger;
        const float ca = rnd(S, i, 21) * 2.0f * PI, cr = std::sqrt(rnd(S, i, 22)) * P.size * 0.9f * (0.6f + P.spread);
        const V3 perch(P.target.x + std::cos(ca) * cr, P.target.y, P.target.z + std::sin(ca) * cr);
        const float u = (tArr - t) / std::max(0.3f, P.duration);   // 1 at start .. 0 on arrival
        if (u <= 0) {
            const float after = -u * std::max(0.3f, P.duration);
            foldOut = smooth01(after / 0.5f);
            hoverOut = std::max(0.0f, 1.0f - after / 0.35f);
            return perch;
        }
        // approach from the flock's start position: high, behind, wide
        const V3 from(home.x + (home.x - P.target.x) * 0.6f,
                      std::min(home.y, P.target.y) - P.areaH * 0.6f - rnd(S, i, 26) * 200.0f * P.ds,
                      home.z + P.areaD * 0.4f);
        const float e = 1.0f - u;
        const float ease = 1.0f - (1.0f - e) * (1.0f - e) * (1.0f - e) * 0.0f; // linear-ish, decel below
        const float s = 1.0f - u * u;                                  // decelerates into the perch
        (void)ease;
        V3 p = from + (perch - from) * s;
        p.y -= std::sin(s * PI) * 60.0f * P.ds;                        // gentle arc
        hoverOut = smooth01((0.35f - u) / 0.35f);
        if (t < P.startTime) { vis = false; }
        return p;
    }
    case M_FLY_PAST: {
        const float D = std::max(P.areaD, 600.0f) * 3.0f;
        float s = std::fmod(sp * 1.5f * t + rnd(S, i, 27) * D, D);
        if (s < 0) s += D;
        const float camZ = P.cam.pz;
        const float z = camZ + D + 200.0f * P.ds - s;                // far -> past the lens
        const float lat = (0.25f + 0.75f * rnd(S, i, 28)) * (rnd(S, i, 29) < 0.5f ? -1.0f : 1.0f);
        return V3(P.center.x + lat * P.areaW * 0.5f,
                  P.center.y + rnds(S, i, 11) * P.areaH * 0.5f,
                  z);
    }
    case M_HOVER: {
        hoverOut = 1.0f;
        return home + V3(std::sin(t * 0.9f + i) * 18.0f, std::sin(t * 1.7f + i * 2.1f) * 12.0f,
                         std::cos(t * 0.7f + i) * 18.0f) * P.ds;
    }
    case M_MANUAL: {
        // leader on the keyframed point, followers in formation behind it
        return P.manNow;   // formation offsets applied in birdState (needs heading)
    }
    }
}

inline void basisFromForward(V3 f, float rollRad, V3& fwd, V3& up, V3& right) {
    fwd = norm(f);
    const V3 worldUp(0, -1, 0);
    V3 r = cross(fwd, worldUp);
    if (len(r) < 1e-4f) r = V3(1, 0, 0);
    r = norm(r);
    V3 u = norm(cross(r, fwd));
    // roll about forward
    right = norm(rotAxis(r, fwd, rollRad));
    up = norm(rotAxis(u, fwd, rollRad));
}

inline BirdState birdState(const Params& P, int i) {
    BirdState b;
    const uint32_t S = P.seed;
    const float t = P.time;
    b.size = P.size * (1.0f - P.sizeVar * rnd(S, i, 1));
    const float dt = 1.0f / 24.0f;
    float hv0, fd0, hv1, fd1, hv2, fd2; bool v0, v1, v2;
    V3 p0, p1, p2;
    if (P.mode == M_MANUAL) {
        // leader motion from the keyframed point
        V3 vel = (P.manNext - P.manPrev) * (0.5f / std::max(1e-4f, P.manDt));
        float spd = len(vel);
        V3 f = spd > 8.0f * P.ds ? vel : V3(std::cos(P.manHeading * DEG), 0.0f, std::sin(P.manHeading * DEG));
        V3 fw, up, rt;
        basisFromForward(V3(f.x, f.y * 0.6f, f.z), 0, fw, up, rt);
        // formation offset in the leader's frame
        V3 off(0, 0, 0);
        if (i > 0) {
            const float sp = P.size * (0.9f + P.spread);
            if (P.formation == F_V) {
                const int rank = (i + 1) / 2; const float side = (i % 2) ? 1.0f : -1.0f;
                off = rt * (side * rank * sp * 0.75f) - fw * (rank * sp * 0.6f);
            } else if (P.formation == F_LINE) {
                off = fw * (-(float)i * sp * 0.8f) + rt * (rnds(S, i, 30) * sp * 0.15f);
            } else {
                off = rt * (rnds(S, i, 31) * sp * 1.4f) + up * (rnds(S, i, 32) * sp * 0.8f)
                    - fw * (rnd(S, i, 33) * sp * 1.6f);
            }
            off = off + V3(std::sin(t * 1.1f + i) * 10.0f, std::sin(t * 1.6f + i * 1.9f) * 8.0f, 0.0f) * P.ds;
        }
        p1 = P.manNow + off;
        p0 = p1 - vel * dt; p2 = p1 + vel * dt;
        if (spd <= 8.0f * P.ds) { p0 = p1 - f * 0.01f; p2 = p1 + f * 0.01f; }
        hv0 = hv1 = hv2 = (spd <= 8.0f * P.ds) ? 1.0f : smooth01((80.0f * P.ds - spd) / (80.0f * P.ds));
        fd0 = fd1 = fd2 = 0; v0 = v1 = v2 = true;
    } else {
        Params Q = P;
        p0 = pathPos(Q, i, t - dt, hv0, fd0, v0);
        p1 = pathPos(Q, i, t, hv1, fd1, v1);
        p2 = pathPos(Q, i, t + dt, hv2, fd2, v2);
    }
    b.visible = v1;
    b.pos = p1;
    V3 vel = (p2 - p0) * (0.5f / dt);
    V3 acc = (p2 - p1 * 2.0f + p0) * (1.0f / (dt * dt));
    float spd = len(vel);
    b.hover = hv1;
    b.fold = fd1;

    // heading: velocity, but a hovering / perched bird keeps a stable yaw
    V3 f = vel;
    const float yawSeed = rnd(S, i, 34) * 2.0f * PI;
    V3 calm(std::cos(yawSeed), 0, std::sin(yawSeed));
    if (P.mode == M_LAND) {
        // a landed bird keeps the yaw it came in on
        float h0, f0; bool vv;
        const V3 a = pathPos(P, i, P.startTime + 0.01f, h0, f0, vv);
        const V3 c = pathPos(P, i, P.startTime + P.duration + P.stagger + 5.0f, h0, f0, vv);
        const V3 d(c.x - a.x, 0, c.z - a.z);
        if (len(d) > 1.0f) calm = norm(d);
    } else if (P.mode == M_SCATTER) {
        const float az = rnd(S, i, 23) * 2.0f * PI;
        calm = V3(std::cos(az), 0, std::sin(az));
    }
    if (P.mode == M_MANUAL && spd <= 8.0f * P.ds)
        calm = V3(std::cos(P.manHeading * DEG), 0, std::sin(P.manHeading * DEG));
    const float still = smooth01((60.0f * P.ds - spd) / (60.0f * P.ds));
    f = norm(norm(f) * (1.0f - still) + calm * still + V3(0, 0, 0));
    if (spd < 1.0f) f = calm;
    // flatten pitch a little so dives and climbs stay graceful
    f = norm(V3(f.x, f.y * 0.75f, f.z));
    // hover / landing flare: pitch the body up 45-60 degrees
    const float flare = std::max(b.hover, P.pose == P_HOVER ? 1.0f : 0.0f) * (1.0f - b.fold);
    {
        V3 fw, up, rt;
        basisFromForward(f, 0, fw, up, rt);
        f = norm(rotAxis(fw, rt, 52.0f * DEG * flare));
    }
    // bank from lateral acceleration
    V3 fw, up, rt;
    basisFromForward(f, 0, fw, up, rt);
    const float lat = dot(acc, rt);
    float roll = std::atan2(lat, 980.0f * P.ds) * P.bank;
    roll = clampf(roll, -65.0f * DEG, 65.0f * DEG) * (1.0f - b.fold) * (1.0f - flare * 0.7f);
    basisFromForward(f, roll, b.fwd, b.up, b.right);

    // wing cycle
    const float rate = P.flapRate * (1.0f + P.flapVar * rnds(S, i, 2)) * (1.0f + 0.6f * flare);
    b.flapPhase = fractf(t * rate + rnd(S, i, 3));
    float gate;
    switch (P.pose) {
    case P_FLAP: gate = 1; break;
    case P_GLIDE: case P_SOAR: gate = 0; break;
    case P_HOVER: gate = 1; break;
    case P_PERCHED: gate = 0; b.fold = 1; break;
    default: {
        // climbing birds flap, descending ones glide; noise decides the rest
        const float climbing = clampf(-vel.y / std::max(60.0f * P.ds, P.speed), -1.0f, 1.0f);
        const float n = vnoise1(t * 0.45f + rnd(S, i, 4) * 13.0f, S + 55u);
        gate = smooth01((n - P.glide + 0.12f + climbing * 0.45f) / 0.24f);
        gate = std::max(gate, flare);
        break;
    }
    }
    b.flapGate = gate * (1.0f - b.fold);
    b.soar = (P.pose == P_SOAR) ? 1.0f : 0.0f;
    b.tailFan = clampf(P.tailFan + flare * 0.5f + (1.0f - gate) * 0.08f, 0.0f, 1.0f) * (1.0f - b.fold * 0.8f);
    b.feet = P.feet ? std::max(flare, b.fold) : 0.0f;
    // flap bob: body rises on the downstroke
    const float bob = std::sin(b.flapPhase * 2.0f * PI) * b.size * 0.03f * b.flapGate;
    b.pos = b.pos + b.up * bob;
    return b;
}

// wing pose from cycle: elevation (rad), fold (0..1), sweep (rad), twist
struct WingPose { float elev, fold, sweep, twist; };
inline WingPose wingPose(const BirdState& b, const Params& P) {
    WingPose w;
    // flapping: downstroke 0..0.45 extended, upstroke folded partly
    const float ph = b.flapPhase;
    float elevFlap, foldFlap, sweepFlap;
    const float amp = P.flapAmp;
    if (ph < 0.45f) {
        const float s = smooth01(ph / 0.45f);
        elevFlap = lerpf(68.0f, -48.0f, s) * DEG;
        foldFlap = 0.06f * (1.0f - s);
        sweepFlap = lerpf(-6.0f, 8.0f, s) * DEG;
    } else {
        const float s = smooth01((ph - 0.45f) / 0.55f);
        elevFlap = lerpf(-48.0f, 68.0f, s) * DEG;
        foldFlap = 0.52f * std::sin(s * PI);
        sweepFlap = lerpf(8.0f, -6.0f, s) * DEG;
    }
    elevFlap *= amp;
    // hover stroke is bigger and wings reach forward
    if (b.hover > 0) {
        elevFlap = lerpf(elevFlap, elevFlap * 0.8f - 6.0f * DEG, b.hover);
        sweepFlap = lerpf(sweepFlap, sweepFlap - 18.0f * DEG, b.hover);
    }
    const float elevGlide = lerpf(7.0f, 32.0f, b.soar) * DEG;
    const float foldGlide = lerpf(0.04f, 0.10f, b.soar);
    w.elev = lerpf(elevGlide, elevFlap, b.flapGate);
    w.fold = lerpf(foldGlide, foldFlap, b.flapGate);
    w.sweep = lerpf(2.0f * DEG, sweepFlap, b.flapGate);
    w.twist = (ph < 0.45f ? -6.0f : 10.0f) * DEG * b.flapGate;
    // perched: tucked
    w.fold = lerpf(w.fold, 1.0f, b.fold);
    w.elev = lerpf(w.elev, 4.0f * DEG, b.fold);
    w.sweep = lerpf(w.sweep, 0.0f, b.fold);
    return w;
}

// ------------------------------------------------------------------ drawing
struct Scratch {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<float> r, g, b, a, ink;   // premultiplied colour, ink-only alpha
    void begin(int X0, int Y0, int W, int H) {
        x0 = X0; y0 = Y0; w = W; h = H;
        const size_t n = (size_t)std::max(0, W) * std::max(0, H);
        r.assign(n, 0); g.assign(n, 0); b.assign(n, 0); a.assign(n, 0); ink.assign(n, 0);
    }
    // "over": the new fragment lies on top
    inline void over(int x, int y, float cr, float cg, float cb, float ca, float ci) {
        const int lx = x - x0, ly = y - y0;
        if (lx < 0 || ly < 0 || lx >= w || ly >= h || ca <= 0.0f) return;
        const size_t k = (size_t)ly * w + lx;
        const float ia = 1.0f - ca;
        r[k] = cr * ca + r[k] * ia;
        g[k] = cg * ca + g[k] * ia;
        b[k] = cb * ca + b[k] * ia;
        a[k] = ca + a[k] * ia;
        ink[k] = ci * ca + ink[k] * ia;
    }
};

// screen -> card uv (u along the shaft 0..1, v across 0..1)
struct Homog {
    float m[9];
    bool build(const float* x, const float* y) {
        const float dx1 = x[1] - x[2], dx2 = x[3] - x[2], dx3 = x[0] - x[1] + x[2] - x[3];
        const float dy1 = y[1] - y[2], dy2 = y[3] - y[2], dy3 = y[0] - y[1] + y[2] - y[3];
        float a, b, c, d, e, f, g, h;
        if (std::fabs(dx3) < 1e-6f && std::fabs(dy3) < 1e-6f) {
            a = x[1] - x[0]; b = x[2] - x[1]; c = x[0];
            d = y[1] - y[0]; e = y[2] - y[1]; f = y[0]; g = 0; h = 0;
        } else {
            const float den = dx1 * dy2 - dy1 * dx2;
            if (std::fabs(den) < 1e-9f) return false;
            g = (dx3 * dy2 - dy3 * dx2) / den;
            h = (dx1 * dy3 - dy1 * dx3) / den;
            a = x[1] - x[0] + g * x[1]; b = x[3] - x[0] + h * x[3]; c = x[0];
            d = y[1] - y[0] + g * y[1]; e = y[3] - y[0] + h * y[3]; f = y[0];
        }
        const float A = e - f * h, B = -(b - c * h), C = b * f - c * e;
        const float D = -(d - f * g), E = a - c * g, F = -(a * f - c * d);
        const float G = d * h - e * g, Hc = -(a * h - b * g), I = a * e - b * d;
        const float det = a * A + b * D + c * G;
        if (std::fabs(det) < 1e-12f) return false;
        const float inv = 1.0f / det;
        m[0] = A * inv; m[1] = B * inv; m[2] = C * inv;
        m[3] = D * inv; m[4] = E * inv; m[5] = F * inv;
        m[6] = G * inv; m[7] = Hc * inv; m[8] = I * inv;
        return true;
    }
    inline bool map(float sx, float sy, float& u, float& v) const {
        const float w = m[6] * sx + m[7] * sy + m[8];
        if (std::fabs(w) < 1e-9f) return false;
        u = (m[0] * sx + m[1] * sy + m[2]) / w;
        v = (m[3] * sx + m[4] * sy + m[5]) / w;
        return true;
    }
};

// feather kinds shape the blade differently
enum FeatherKind { K_PRIMARY = 0, K_SECONDARY, K_COVERT, K_TAIL, K_MASS, K_SCALLOP };

struct Card {
    V3 root, dir, wdir, nrm;   // nrm: the face that points "up/out" of the wing or body
    float len = 1, width = 1;
    float u0 = 0, u1 = 1;      // this card's slice of the feather's length
    float bend = 0;            // second half direction
    int kind = K_SECONDARY;
    float emarg = 0;           // outer primary notch
    float shaft = -0.3f;       // rachis position across (v -1..1)
    float shadeBias = 0;       // darker for inner layers
    float ink = 1;             // line weight multiplier
};

// half-width profile at u for a feather kind (v in -1..1, leading edge negative)
inline float profile(const Card& c, float u, float side) {
    if (u < 0.0f || u > 1.0f) return 0.0f;
    float w;
    switch (c.kind) {
    case K_PRIMARY: {
        w = 0.45f + 0.55f * smooth01(u / 0.22f);
        w *= 1.0f - c.emarg * 0.42f * smooth01((u - 0.45f) / 0.25f);
        const float tip = 0.80f;
        if (u > tip) { const float q = (u - tip) / (1.0f - tip); w *= std::sqrt(std::max(0.0f, 1.0f - q * q)); }
        if (side < 0) w *= 0.55f;                       // narrow leading vane
        break;
    }
    case K_SECONDARY: {
        w = 0.55f + 0.45f * smooth01(u / 0.18f);
        const float tip = 0.82f;
        if (u > tip) { const float q = (u - tip) / (1.0f - tip); w *= std::sqrt(std::max(0.0f, 1.0f - q * q)) * 0.75f + 0.25f * (1.0f - q); }
        if (side < 0) w *= 0.8f;
        break;
    }
    case K_TAIL: {
        w = 0.55f + 0.45f * smooth01(u / 0.25f);
        const float tip = 0.86f;
        if (u > tip) { const float q = (u - tip) / (1.0f - tip); w *= std::sqrt(std::max(0.0f, 1.0f - q * q)); }
        break;
    }
    case K_COVERT:
    case K_SCALLOP: {
        // short rounded shield
        const float tip = 0.55f;
        w = 0.6f + 0.4f * smooth01(u / 0.3f);
        if (u > tip) { const float q = (u - tip) / (1.0f - tip); w *= std::sqrt(std::max(0.0f, 1.0f - q * q)); }
        break;
    }
    default: // K_MASS
        w = 1.0f;
        break;
    }
    return w;
}

struct Light {
    V3 L;          // unit direction toward the light
    V3 toCam;      // unit direction toward the camera
    float back;    // how much the light is behind the bird (0..1)
};

// fill colour for a surface normal (already facing the camera)
inline void shade(const Params& P, V3 n, const Light& lt, float bias, float thin, int sx, int sy,
                  float& r, float& g, float& b, float& toneInk, float rimScale = 1.0f) {
    const float diff = dot(n, lt.L);
    // translucency: light passing through thin feathers from behind
    const float trans = std::max(0.0f, -diff) * thin * lt.back;
    const float rim = std::pow(1.0f - std::fabs(dot(n, lt.toCam)), 3.0f) * lt.back * rimScale;
    const float lit = saturate(0.64f + 0.36f * diff - bias);
    toneInk = 0;
    switch (P.style) {
    case S_MANGA: {
        r = P.bodyR; g = P.bodyG; b = P.bodyB;
        // screentone dots in the shadow side
        const float dark = saturate((0.46f - lit) / 0.30f) * 0.75f * P.tone - P.backlight * trans * 0.8f;
        if (dark > 0.02f) {
            const float pitch = std::max(2.0f, P.toneSize * P.pxScale);
            const float ca = 0.7071f;
            const float rx = (sx * ca + sy * ca) / pitch, ry = (-sx * ca + sy * ca) / pitch;
            const float fx = rx - std::floor(rx) - 0.5f, fy = ry - std::floor(ry) - 0.5f;
            const float d = std::sqrt(fx * fx + fy * fy) * pitch;
            const float rad = std::sqrt(saturate(dark)) * pitch * 0.52f;
            toneInk = saturate(rad - d + 0.5f) * 0.85f;
        }
        break;
    }
    case S_CEL: {
        const float k = smooth01((lit - 0.40f) / 0.06f);
        r = lerpf(P.shR, P.bodyR, k); g = lerpf(P.shG, P.bodyG, k); b = lerpf(P.shB, P.bodyB, k);
        break;
    }
    case S_SOFT: {
        const float k = saturate(lit * 1.1f);
        r = lerpf(P.shR, P.bodyR, k); g = lerpf(P.shG, P.bodyG, k); b = lerpf(P.shB, P.bodyB, k);
        break;
    }
    case S_SILHOUETTE: {
        r = P.inkR; g = P.inkG; b = P.inkB;
        break;
    }
    case S_HOLY: default: {
        const float k = saturate(0.75f + 0.25f * lit);
        r = lerpf(1.0f, P.bodyR, 0.4f) * k; g = lerpf(0.96f, P.bodyG, 0.4f) * k; b = lerpf(0.86f, P.bodyB, 0.4f) * k;
        break;
    }
    }
    // glow from behind: warm light leaking through the edges
    if (P.style != S_SILHOUETTE) {
        const float gl = P.backlight * (trans * 0.55f + rim * 0.65f);
        r += gl * 1.0f; g += gl * 0.95f; b += gl * 0.82f;
    } else {
        // silhouettes only catch a thin rim on the body, never on flat cards
        const float gl = P.backlight * rim * 1.4f * (rimScale > 0.99f ? 1.0f : 0.0f);
        r += gl; g += gl * 0.95f; b += gl * 0.8f;
    }
}

inline float inkWidthPx(const Params& P, float birdPx) {
    // far birds get finer pens, like the panel
    const float k = clampf(birdPx / 380.0f, 0.38f, 1.0f);
    return std::max(0.55f, P.ink * P.pxScale * k);
}

// rasterise one card (one slice of a feather) into the scratch
inline void drawCard(const Params& P, Scratch& sc, const Card& c, const Light& lt,
                     float inkPx, bool lod, int W, int H) {
    // corners in uv order (0,0) (1,0) (1,1) (0,1): u along length, v across
    const V3 a0 = c.root + c.dir * (c.len * c.u0);
    const V3 a1 = c.root + c.dir * (c.len * c.u1);
    float X[4], Y[4], dep;
    const V3 cw[4] = { a0 - c.wdir * c.width, a1 - c.wdir * c.width,
                       a1 + c.wdir * c.width, a0 + c.wdir * c.width };
    for (int k = 0; k < 4; ++k)
        if (!P.cam.project(cw[k].x, cw[k].y, cw[k].z, X[k], Y[k], dep)) return;
    Homog Hm;
    if (!Hm.build(X, Y)) return;
    float minX = X[0], maxX = X[0], minY = Y[0], maxY = Y[0];
    for (int k = 1; k < 4; ++k) {
        minX = std::min(minX, X[k]); maxX = std::max(maxX, X[k]);
        minY = std::min(minY, Y[k]); maxY = std::max(maxY, Y[k]);
    }
    const int x0 = std::max({ 0, sc.x0, (int)std::floor(minX) - 2 });
    const int x1 = std::min({ W - 1, sc.x0 + sc.w - 1, (int)std::ceil(maxX) + 2 });
    const int y0 = std::max({ 0, sc.y0, (int)std::floor(minY) - 2 });
    const int y1 = std::min({ H - 1, sc.y0 + sc.h - 1, (int)std::ceil(maxY) + 2 });
    if (x0 > x1 || y0 > y1) return;
    if ((int64_t)(x1 - x0 + 1) * (y1 - y0 + 1) > 4000000) return;

    // shading normal faces the camera (cards are two-sided)
    V3 nF = c.nrm;
    const float facing = dot(nF, lt.toCam);
    if (facing < 0) nF = nF * -1.0f;
    // screen length of the feather, for stroke spacing
    float rx, ry, rd, tx2, ty2, td;
    float lenPx = 40, widPx = 8;
    if (P.cam.project(c.root.x, c.root.y, c.root.z, rx, ry, rd)) {
        const V3 tip = c.root + c.dir * c.len;
        const V3 sd = c.root + c.dir * (c.len * 0.5f) + c.wdir * c.width;
        if (P.cam.project(tip.x, tip.y, tip.z, tx2, ty2, td))
            lenPx = std::sqrt((tx2 - rx) * (tx2 - rx) + (ty2 - ry) * (ty2 - ry));
        float sx2, sy2, sd2;
        const V3 mid = c.root + c.dir * (c.len * 0.5f);
        float mx, my, md;
        if (P.cam.project(sd.x, sd.y, sd.z, sx2, sy2, sd2) && P.cam.project(mid.x, mid.y, mid.z, mx, my, md))
            widPx = std::sqrt((sx2 - mx) * (sx2 - mx) + (sy2 - my) * (sy2 - my));
    }
    const float du = c.u1 - c.u0;
    const bool manga = P.style == S_MANGA;
    const bool lines = P.style != S_SILHOUETTE;
    const float inkW = inkPx * c.ink;
    const float spacing = std::max(2.4f, 4.4f * P.pxScale * clampf(lenPx / 220.0f, 0.5f, 1.0f));

    auto inside = [&](float sxp, float syp, float& u, float& v, float& F) -> bool {
        float hu, hv;
        if (!Hm.map(sxp, syp, hu, hv)) return false;
        u = c.u0 + hu * du;
        v = hv * 2.0f - 1.0f;
        // feather inside function: positive inside, crossing 0 on the edge
        const float side = v < 0 ? -1.0f : 1.0f;
        const float wv = profile(c, u, side);
        float Fi = (wv - std::fabs(v));
        // root end: open for slices that continue, closed at the feather's base
        if (c.u0 <= 0.0f) Fi = std::min(Fi, u * 6.0f);
        else Fi = std::min(Fi, (hu + 0.02f) * 6.0f);
        if (c.u1 < 1.0f) Fi = std::min(Fi, (1.02f - hu) * 6.0f);
        F = Fi;
        return true;
    };

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            float u, v, F;
            if (!inside(px, py, u, v, F)) continue;
            if (F < -0.25f) continue;
            float u1, v1, F1, u2, v2, F2;
            if (!inside(px + 1.0f, py, u1, v1, F1) || !inside(px, py + 1.0f, u2, v2, F2)) continue;
            const float gx = F1 - F, gy = F2 - F;
            const float g = std::sqrt(gx * gx + gy * gy) + 1e-6f;
            const float dpx = F / g;                     // signed distance to the edge, px
            const float cov = saturate(dpx + 0.5f);
            if (cov <= 0.0f) continue;

            // camber: the vane curls across its width
            V3 n = norm(nF + c.wdir * (v * 0.35f) + c.dir * (-0.12f));
            float fr, fg, fb, toneInk;
            const float thin = (c.kind == K_PRIMARY || c.kind == K_SECONDARY || c.kind == K_TAIL)
                             ? (0.6f + 0.4f * u) : 0.35f;
            shade(P, n, lt, c.shadeBias, thin, x, y, fr, fg, fb, toneInk, 0.25f);

            float inkA = 0;
            if (lines && c.kind != K_MASS) {
                // outline
                inkA = std::max(inkA, saturate(inkW - dpx + 0.5f));
                if (!lod) {
                    // rachis (shaft) line
                    const float gvx = v1 - v, gvy = v2 - v;
                    const float gv = std::sqrt(gvx * gvx + gvy * gvy) + 1e-6f;
                    if (c.kind != K_COVERT && c.kind != K_SCALLOP && u > 0.02f && u < 0.86f) {
                        const float ds = std::fabs(v - c.shaft) / gv;
                        const float sw = inkW * 0.45f * (1.0f - u * 0.6f);
                        inkA = std::max(inkA, saturate(sw - ds + 0.5f) * 0.9f);
                    }
                    // barb strokes from the trailing edge inward (manga hatching)
                    if (P.detail > 0.01f && (manga || P.style == S_CEL || P.style == S_SOFT)) {
                        const float side = v < 0.0f ? -1.0f : 1.0f;
                        const float wv = profile(c, u, side);
                        const float across = std::fabs(v) / std::max(0.05f, wv);
                        // barbs slant toward the tip
                        const float q = (u * lenPx - std::fabs(v - c.shaft) * widPx * 1.2f) / spacing;
                        const float fq = std::fabs(q - std::floor(q) - 0.5f) * spacing;
                        // stroke reaches further in where the feather is in shadow
                        const float lit = saturate(0.5f + 0.5f * dot(n, lt.L) - c.shadeBias);
                        float reach = (0.14f + 0.40f * (1.0f - lit)) * P.detail;
                        if (c.kind == K_COVERT || c.kind == K_SCALLOP) reach *= 0.5f;
                        const float edgeIn = saturate((across - (1.0f - reach)) / std::max(0.05f, reach));
                        const float hashCut = hash2((uint32_t)std::floor(q) * 7919u + (uint32_t)(c.root.x * 3.0f), 17u);
                        const float strokeLen = edgeIn * (hashCut > 0.25f ? 1.0f : 0.0f);
                        const float sw = std::max(0.3f, inkW * 0.30f);
                        float s = saturate(sw - fq + 0.5f) * strokeLen;
                        if (!manga) s *= (P.style == S_SOFT ? 0.18f : 0.35f);
                        inkA = std::max(inkA, s * (0.65f + 0.35f * u));
                    }
                }
            }
            // scallop rows: the outline IS the drawing; soften the fill line
            inkA = std::max(inkA, toneInk);
            if (P.style == S_SOFT) inkA *= 0.45f;
            if (P.style == S_HOLY) inkA *= 0.35f;
            float ir = P.inkR, ig = P.inkG, ib = P.inkB;
            if (P.style == S_HOLY) { ir = 0.85f; ig = 0.68f; ib = 0.32f; }
            if (P.style == S_SOFT) { ir = P.shR * 0.55f; ig = P.shG * 0.55f; ib = P.shB * 0.6f; }
            const float cr = lerpf(fr, ir, inkA), cg = lerpf(fg, ig, inkA), cb = lerpf(fb, ib, inkA);
            sc.over(x, y, cr, cg, cb, cov, inkA);
        }
    }
}

// ellipsoid primitive for the body / head / neck
struct Ell { V3 c, a1, a2, a3; float r1, r2, r3; };

inline bool rayEll(const Ell& e, V3 O, V3 D, float& rho, float& tHit, V3& n) {
    const V3 oc = O - e.c;
    const V3 o(dot(oc, e.a1) / e.r1, dot(oc, e.a2) / e.r2, dot(oc, e.a3) / e.r3);
    const V3 d(dot(D, e.a1) / e.r1, dot(D, e.a2) / e.r2, dot(D, e.a3) / e.r3);
    const float dd = dot(d, d), od = dot(o, d), oo = dot(o, o);
    const float r2 = oo - od * od / std::max(1e-12f, dd);
    rho = std::sqrt(std::max(0.0f, r2));
    if (rho >= 1.0f) { tHit = 0; return false; }
    const float disc = od * od - dd * (oo - 1.0f);
    tHit = (-od - std::sqrt(std::max(0.0f, disc))) / dd;
    const V3 p = o + d * tHit;
    n = norm(e.a1 * (p.x / e.r1) + e.a2 * (p.y / e.r2) + e.a3 * (p.z / e.r3));
    return true;
}

inline V3 camRay(const CamAE& c, float sx, float sy) {
    const V3 R(c.xx, c.xy, c.xz), Dn(c.yx, c.yy, c.yz), F(c.zx, c.zy, c.zz);
    return norm(R * ((sx - c.cx) / c.dist) + Dn * ((sy - c.cy) / c.dist) + F);
}

inline float smaxk(float a, float b, float k) {
    const float h = saturate(0.5f + 0.5f * (a - b) / k);
    return lerpf(b, a, h) + k * h * (1.0f - h);
}

inline void drawBody(const Params& P, Scratch& sc, const Ell* ells, int nE, const Light& lt,
                     float inkPx, float bodyPx, int W, int H, const BirdState& b) {
    // screen bbox from the ellipsoid centres +- radius
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (int k = 0; k < nE; ++k) {
        float sx, sy, d;
        if (!P.cam.project(ells[k].c.x, ells[k].c.y, ells[k].c.z, sx, sy, d)) return;
        const float rr = std::max({ ells[k].r1, ells[k].r2, ells[k].r3 }) * P.cam.scaleAt(d) * 1.2f + 3.0f;
        minX = std::min(minX, sx - rr); maxX = std::max(maxX, sx + rr);
        minY = std::min(minY, sy - rr); maxY = std::max(maxY, sy + rr);
    }
    const int x0 = std::max({ 0, sc.x0, (int)minX }), x1 = std::min({ W - 1, sc.x0 + sc.w - 1, (int)maxX });
    const int y0 = std::max({ 0, sc.y0, (int)minY }), y1 = std::min({ H - 1, sc.y0 + sc.h - 1, (int)maxY });
    if (x0 > x1 || y0 > y1) return;
    const V3 O(P.cam.px, P.cam.py, P.cam.pz);
    const float k = std::max(1.5f, bodyPx * 0.06f);
    const bool lines = P.style != S_SILHOUETTE;
    const bool manga = P.style == S_MANGA;

    auto field = [&](float sx, float sy, float* rhos) {
        const V3 D = camRay(P.cam, sx, sy);
        for (int e = 0; e < nE; ++e) { float t; V3 n; rayEll(ells[e], O, D, rhos[e], t, n); }
    };
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            float r0[4], rX[4], rY[4];
            field(px, py, r0);
            bool any = false;
            for (int e = 0; e < nE; ++e) if (r0[e] < 1.25f) any = true;
            if (!any) continue;
            field(px + 1, py, rX); field(px, py + 1, rY);
            // per-primitive signed px distance, smooth-unioned
            float dU = -1e9f; int best = 0; float bestD = -1e9f;
            for (int e = 0; e < nE; ++e) {
                const float F = 1.0f - r0[e];
                const float gx = (1.0f - rX[e]) - F, gy = (1.0f - rY[e]) - F;
                const float g = std::sqrt(gx * gx + gy * gy) + 1e-6f;
                const float d = F / g;
                dU = (e == 0) ? d : smaxk(dU, d, k);
                if (d > bestD) { bestD = d; best = e; }
            }
            const float cov = saturate(dU + 0.5f);
            if (cov <= 0) continue;
            // nearest hit for the normal: closest t among hits
            const V3 D = camRay(P.cam, px, py);
            float tBest = 1e30f; V3 nBest = lt.toCam;
            for (int e = 0; e < nE; ++e) {
                float rho, t; V3 n;
                if (rayEll(ells[e], O, D, rho, t, n) && t < tBest) { tBest = t; nBest = n; }
            }
            if (tBest > 1e29f) nBest = norm(lt.toCam + (D * -1.0f) * 0.0f);
            (void)best;
            float fr, fg, fb, toneInk;
            shade(P, nBest, lt, 0.0f, 0.15f, x, y, fr, fg, fb, toneInk);
            float inkA = 0;
            if (lines) {
                inkA = saturate(inkPx * 1.35f - dU + 0.5f);       // heavier outer contour
                // a few soft breast / back feather strokes on the shadow side
                if (manga && P.detail > 0.01f) {
                    const float lit = saturate(0.5f + 0.5f * dot(nBest, lt.L));
                    const float sp = std::max(2.5f, 4.0f * P.pxScale);
                    const float q = (px * 0.8f + py * 0.6f) / sp;
                    const float fq = std::fabs(q - std::floor(q) - 0.5f) * sp;
                    const float reach = saturate((0.30f - lit) / 0.2f) * P.detail;
                    const float edge = saturate((inkPx * 4.0f - dU) / (inkPx * 4.0f));
                    const float cut = hash2((uint32_t)std::floor(q) * 2654435761u, 5u) > 0.45f ? 1.0f : 0.0f;
                    inkA = std::max(inkA, saturate(0.35f * inkPx - fq + 0.5f) * reach * edge * cut * 0.7f);
                }
                inkA = std::max(inkA, toneInk);
            }
            if (P.style == S_SOFT) inkA *= 0.45f;
            if (P.style == S_HOLY) inkA *= 0.35f;
            float ir = P.inkR, ig = P.inkG, ib = P.inkB;
            if (P.style == S_HOLY) { ir = 0.85f; ig = 0.68f; ib = 0.32f; }
            if (P.style == S_SOFT) { ir = P.shR * 0.55f; ig = P.shG * 0.55f; ib = P.shB * 0.6f; }
            sc.over(x, y, lerpf(fr, ir, inkA), lerpf(fg, ig, inkA), lerpf(fb, ib, inkA), cov, inkA);
        }
    }
    (void)b;
}

// AA capsule between two world points (legs, toes, beak)
inline void drawCapsule(const Params& P, Scratch& sc, V3 a, V3 bpt, float radW,
                        float fr, float fg, float fb, float inkPx, int W, int H) {
    float ax, ay, ad, bx, by, bd;
    if (!P.cam.project(a.x, a.y, a.z, ax, ay, ad)) return;
    if (!P.cam.project(bpt.x, bpt.y, bpt.z, bx, by, bd)) return;
    const float ra = std::max(0.6f, radW * P.cam.scaleAt(ad));
    const float rb = std::max(0.5f, radW * P.cam.scaleAt(bd) * 0.8f);
    const int x0 = std::max({ 0, sc.x0, (int)(std::min(ax, bx) - ra - 2) });
    const int x1 = std::min({ W - 1, sc.x0 + sc.w - 1, (int)(std::max(ax, bx) + ra + 2) });
    const int y0 = std::max({ 0, sc.y0, (int)(std::min(ay, by) - ra - 2) });
    const int y1 = std::min({ H - 1, sc.y0 + sc.h - 1, (int)(std::max(ay, by) + ra + 2) });
    const float ex = bx - ax, ey = by - ay, el2 = ex * ex + ey * ey + 1e-6f;
    const bool lines = P.style != S_SILHOUETTE;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float qx = x + 0.5f - ax, qy = y + 0.5f - ay;
            const float t = clampf((qx * ex + qy * ey) / el2, 0.0f, 1.0f);
            const float dx = qx - ex * t, dy = qy - ey * t;
            const float rr = lerpf(ra, rb, t);
            const float d = rr - std::sqrt(dx * dx + dy * dy);
            const float cov = saturate(d + 0.5f);
            if (cov <= 0) continue;
            float inkA = lines ? saturate(inkPx * 0.8f - d + 0.5f) : 0.0f;
            if (P.style == S_SOFT || P.style == S_HOLY) inkA *= 0.4f;
            float r = fr, g = fg, b = fb;
            if (P.style == S_SILHOUETTE) { r = P.inkR; g = P.inkG; b = P.inkB; }
            sc.over(x, y, lerpf(r, P.inkR, inkA), lerpf(g, P.inkG, inkA), lerpf(b, P.inkB, inkA), cov, inkA);
        }
}

// --------------------------------------------------------------- the rig
struct Unit {              // one depth-sorted group
    float depth = 0;
    std::vector<Card> cards;
    int type = 0;          // 0 cards, 1 body, 2 legs
};

// build one wing's cards (side = +1 right, -1 left) in back-to-front stack order
inline void buildWing(const Params& P, const BirdState& b, int side, const Light& lt,
                      std::vector<Card>& out, V3& midOut, bool lod) {
    const float s = (float)side;
    const WingPose wp = wingPose(b, P);
    const float H = b.size * 0.5f;                 // half span
    const float L = b.size * 0.58f;                // body length
    const V3 f = b.fwd, u = b.up, r = b.right * s;

    // wing plane: span axis rotated up by elevation around the forward axis
    const V3 S0 = norm(r * std::cos(wp.elev) + u * std::sin(wp.elev));
    const V3 N0 = norm(u * std::cos(wp.elev) - r * std::sin(wp.elev));
    // sweep: positive swings the tips back, the same on both sides
    const V3 Sp = norm(S0 * std::cos(wp.sweep) - f * std::sin(wp.sweep));
    // wing normal re-orthogonalised against the swept span, chord axis points back
    const V3 N = norm(N0 - Sp * dot(N0, Sp));
    V3 Cb = norm(cross(N, Sp));
    if (dot(Cb, f) > 0) Cb = Cb * -1.0f;

    auto dir2 = [&](float angDeg) {            // in-plane direction: 0 = span, 90 = back
        const float a = angDeg * DEG;
        return norm(Sp * std::cos(a) + Cb * std::sin(a));
    };
    const float fo = wp.fold;
    // bone angles: extended -> folded
    const float aHum = lerpf(12.0f, 72.0f, fo);
    const float aFore = lerpf(-6.0f, -128.0f, fo);
    const float aHand = lerpf(6.0f, 96.0f, fo);
    const V3 shoulder = b.pos + f * (L * 0.10f) + u * (L * 0.07f) + r * (L * 0.08f);
    const V3 elbow = shoulder + dir2(aHum) * (H * 0.17f);
    const V3 wrist = elbow + dir2(aFore) * (H * 0.23f);
    const V3 tipHand = wrist + dir2(aHand) * (H * 0.17f);
    midOut = elbow;

    // twist the hand feathers: down/up-stroke pitch
    const V3 Nh = norm(rotAxis(N, dir2(aHand), wp.twist * s));
    const float spread = 1.0f - fo;            // feather fan opens with the wing

    auto mk = [&](V3 root, V3 dir, V3 nrm, float length, float width, int kind,
                  float bend, float shaft, float bias, float inkM, float emarg) {
        // two slices so the blade can curve back toward its tip
        V3 wd = norm(cross(nrm, dir));
        if (dot(wd, f) < 0) wd = wd * -1.0f;       // leading edge (v<0) toward the head
        wd = wd * -1.0f;
        Card c;
        c.root = root; c.dir = dir; c.wdir = wd; c.nrm = nrm; c.len = length; c.width = width;
        c.kind = kind; c.shaft = shaft; c.shadeBias = bias; c.ink = inkM; c.emarg = emarg;
        if (bend == 0.0f || lod) { c.u0 = 0; c.u1 = 1; out.push_back(c); return; }
        Card a = c; a.u0 = 0; a.u1 = 0.52f; out.push_back(a);
        // second slice: start at the midpoint, curved back toward the trailing side
        const V3 mid = root + dir * (length * 0.5f);
        const V3 d2 = norm(dir * std::cos(bend) + Cb * std::sin(bend));
        Card bb = c; bb.root = mid - d2 * (length * 0.5f); bb.dir = d2;
        bb.u0 = 0.48f; bb.u1 = 1.0f;
        out.push_back(bb);
    };

    // ---- primaries: outer first (they lie underneath the inner ones from above)
    const int NP = lod ? 6 : 10;
    for (int k = NP - 1; k >= 0; --k) {
        const float q = (float)k / (NP - 1);            // 0 inner .. 1 outermost
        const V3 root = wrist + (tipHand - wrist) * (0.15f + 0.85f * q);
        const float extA = lerpf(58.0f, -3.0f, q);       // fan angle when open
        const float ang = lerpf(98.0f, extA, spread) + hash2(k + 3u, b.size > 0 ? 9u : 1u) * 2.0f;
        float length = H * (0.44f + 0.16f * q) * (k == NP - 1 ? 0.94f : 1.0f);
        const float width = H * lerpf(0.066f, 0.050f, q);
        const float emarg = q > 0.6f ? (q - 0.6f) / 0.4f : 0.0f;
        mk(root, dir2(ang), Nh, length, width, K_PRIMARY, lerpf(5.0f, 11.0f, q) * DEG,
           -0.35f, 0.04f * (1.0f - q), 1.0f, emarg);
    }
    // ---- secondaries along the forearm (outer first)
    const int NS = lod ? 6 : 11;
    for (int k = NS - 1; k >= 0; --k) {
        const float q = (float)k / (NS - 1);            // 0 at elbow .. 1 at wrist
        const V3 root = elbow + (wrist - elbow) * q;
        const float ang = lerpf(96.0f, lerpf(104.0f, 74.0f, q), spread);
        mk(root, dir2(ang), N, H * lerpf(0.36f, 0.38f, q), H * 0.085f, K_SECONDARY,
           -3.0f * DEG, -0.2f, 0.06f, 0.95f, 0.0f);
    }
    // tertials near the body
    if (!lod) for (int k = 2; k >= 0; --k) {
        const V3 root = shoulder + (elbow - shoulder) * (0.35f + 0.3f * k);
        mk(root, dir2(lerpf(100.0f, 112.0f - k * 4.0f, spread)), N, H * (0.28f + 0.02f * k), H * 0.08f,
           K_SECONDARY, 0.0f, -0.1f, 0.08f, 0.9f, 0.0f);
    }
    // arm mass (lesser coverts area) as flat fill
    {
        auto massQuad = [&](V3 a, V3 bq, float wa) {
            Card c;
            c.root = a; c.dir = norm(bq - a); c.len = len(bq - a);
            c.wdir = Cb * -1.0f; c.nrm = N; c.width = wa; c.kind = K_MASS; c.ink = 0;
            // shift so the quad sits behind the leading edge
            c.root = c.root + Cb * wa;
            out.push_back(c);
        };
        massQuad(shoulder - Sp * (H * 0.02f), elbow + dir2(aFore) * (H * 0.02f), H * 0.09f);
        massQuad(elbow, wrist + dir2(aHand) * (H * 0.03f), H * 0.075f);
    }
    // greater coverts over the secondaries
    const float lift = H * 0.004f;
    const int NG = lod ? 0 : 11;
    for (int k = NG - 1; k >= 0; --k) {
        const float q = (float)k / std::max(1, NG - 1);
        const V3 root = elbow + (wrist - elbow) * q + N * lift + Cb * (H * 0.035f);
        mk(root, dir2(lerpf(96.0f, lerpf(102.0f, 80.0f, q), spread)), N, H * 0.17f, H * 0.068f,
           K_COVERT, 0.0f, 0.0f, 0.0f, 0.8f, 0.0f);
    }
    // primary coverts over the hand
    const int NC = lod ? 0 : 7;
    for (int k = NC - 1; k >= 0; --k) {
        const float q = (float)k / std::max(1, NC - 1);
        const V3 root = wrist + (tipHand - wrist) * (0.1f + 0.8f * q) + N * lift;
        mk(root, dir2(lerpf(98.0f, lerpf(52.0f, 8.0f, q), spread)), Nh, H * 0.15f, H * 0.045f,
           K_COVERT, 0.0f, 0.0f, 0.0f, 0.8f, 0.0f);
    }
    // lesser covert scallops along the leading edge (rows of small shields)
    if (!lod && P.detail > 0.05f) {
        for (int row = 1; row >= 0; --row) {
            const int NL = 9 - row * 2;
            for (int k = NL - 1; k >= 0; --k) {
                const float q = (k + 0.5f) / NL;
                const V3 a = (q < 0.45f) ? shoulder + (elbow - shoulder) * (q / 0.45f)
                                         : elbow + (wrist - elbow) * ((q - 0.45f) / 0.55f);
                const V3 root = a + Cb * (H * (0.012f + 0.035f * row)) + N * (lift * (2.0f + row));
                mk(root, dir2(lerpf(96.0f, 94.0f, spread)), N, H * (0.075f + 0.02f * row), H * 0.038f,
                   K_SCALLOP, 0.0f, 0.0f, 0.0f, 0.7f, 0.0f);
            }
        }
    }
    // seen from below, the stack order flips
    const V3 toCamV = norm(V3(P.cam.px, P.cam.py, P.cam.pz) - elbow);
    if (dot(N, toCamV) < 0) std::reverse(out.begin(), out.end());
    (void)lt;
}

inline void buildTail(const Params& P, const BirdState& b, std::vector<Card>& out, V3& mid, bool lod) {
    const float L = b.size * 0.58f;
    const V3 f = b.fwd, u = b.up, r = b.right;
    const V3 root = b.pos - f * (L * 0.36f) + u * (L * 0.02f);
    // tail pitches down a bit in a flare
    const V3 back = norm(f * -1.0f + u * (-0.15f - 0.35f * b.hover));
    const V3 N = norm(cross(back, r)) * (dot(cross(back, r), u) >= 0 ? 1.0f : -1.0f);
    const int NT = lod ? 6 : 12;
    const float fan = lerpf(9.0f, 58.0f, b.tailFan);    // half-angle, degrees
    mid = root + back * (L * 0.2f);
    // outer feathers first (they sit underneath)
    std::vector<int> order;
    for (int k = 0; k < NT / 2; ++k) { order.push_back(k); order.push_back(NT - 1 - k); }
    for (int idx : order) {
        const float q = (idx + 0.5f) / NT * 2.0f - 1.0f;          // -1..1
        const float a = q * fan * DEG;
        const V3 d = norm(rotAxis(back, N, a));
        Card c;
        c.root = root + r * (q * L * 0.05f); c.dir = d; c.nrm = N;
        c.wdir = norm(cross(N, d)); c.len = L * (0.36f - 0.03f * std::fabs(q));
        c.width = L * 0.05f; c.kind = K_TAIL; c.shaft = 0.0f;
        c.shadeBias = 0.02f; c.ink = 0.95f;
        out.push_back(c);
    }
    // upper tail coverts
    if (!lod) for (int k = 0; k < 5; ++k) {
        const float q = (k + 0.5f) / 5 * 2.0f - 1.0f;
        Card c;
        const V3 d = norm(rotAxis(back, N, q * fan * 0.5f * DEG));
        c.root = root + f * (L * 0.04f) + N * (L * 0.01f); c.dir = d; c.nrm = N;
        c.wdir = norm(cross(N, d)); c.len = L * 0.2f; c.width = L * 0.045f; c.kind = K_COVERT;
        c.ink = 0.8f;
        out.push_back(c);
    }
    const V3 toCamV = norm(V3(P.cam.px, P.cam.py, P.cam.pz) - root);
    if (dot(N, toCamV) < 0) std::reverse(out.begin(), out.end());
}

inline float projDepth(const Params& P, V3 p) {
    float sx, sy, d;
    if (!P.cam.project(p.x, p.y, p.z, sx, sy, d)) return 1e9f;
    return d;
}

// draw one bird into the scratch (which is sized to its screen box)
inline void drawBird(const Params& P, const BirdState& b, Scratch& sc, int W, int H, float birdPx) {
    const float L = b.size * 0.58f;
    Light lt;
    lt.toCam = norm(V3(P.cam.px, P.cam.py, P.cam.pz) - b.pos);
    lt.L = norm(P.light - b.pos);
    lt.back = saturate(-dot(lt.L, lt.toCam) * 0.8f + 0.35f);
    const float inkPx = inkWidthPx(P, birdPx);
    const bool lod = birdPx < 70.0f;

    // tiny birds: a soft dart is all the eye can read
    std::vector<Unit> units;
    Unit wR, wL, tail, body, legs;
    V3 mR, mL, mT;
    buildWing(P, b, +1, lt, wR.cards, mR, lod);
    buildWing(P, b, -1, lt, wL.cards, mL, lod);
    buildTail(P, b, tail.cards, mT, lod);
    const float dB = projDepth(P, b.pos);
    const float bias = L * 0.18f;
    auto depthRule = [&](V3 m) {       // near-side parts stay in front, the rest behind the body
        const float d = projDepth(P, m);
        return (d < dB - bias) ? d : dB + 1.0f + (d - dB) * 0.001f;
    };
    wR.depth = depthRule(mR); wL.depth = depthRule(mL); tail.depth = depthRule(mT);
    body.type = 1; body.depth = dB;
    units.push_back(wR); units.push_back(wL); units.push_back(tail); units.push_back(body);
    if (b.feet > 0.05f) {
        legs.type = 2;
        const V3 legPos = b.pos - b.up * (L * 0.12f) + b.fwd * (L * 0.03f);
        legs.depth = depthRule(legPos) - 0.5f;
        units.push_back(legs);
    }
    std::stable_sort(units.begin(), units.end(), [](const Unit& a, const Unit& c) { return a.depth > c.depth; });

    for (const Unit& un : units) {
        if (un.type == 0) {
            for (const Card& c : un.cards) drawCard(P, sc, c, lt, inkPx, lod, W, H);
        } else if (un.type == 1) {
            // body, neck, head: ellipsoids along the body frame
            Ell e[3];
            e[0].c = b.pos - b.fwd * (L * 0.04f);
            e[0].a1 = b.fwd; e[0].a2 = b.up; e[0].a3 = b.right;
            e[0].r1 = L * 0.29f; e[0].r2 = L * 0.122f; e[0].r3 = L * 0.118f;
            const V3 headC = b.pos + b.fwd * (L * 0.31f) + b.up * (L * 0.09f);
            e[1].c = (e[0].c + headC) * 0.5f + b.up * (L * 0.02f);
            e[1].a1 = norm(headC - e[0].c); e[1].a3 = b.right; e[1].a2 = norm(cross(e[1].a3, e[1].a1));
            e[1].r1 = L * 0.14f; e[1].r2 = L * 0.075f; e[1].r3 = L * 0.072f;
            e[2].c = headC; e[2].a1 = b.fwd; e[2].a2 = b.up; e[2].a3 = b.right;
            e[2].r1 = L * 0.078f; e[2].r2 = L * 0.068f; e[2].r3 = L * 0.064f;
            drawBody(P, sc, e, 3, lt, inkPx, birdPx, W, H, b);
            // beak
            const V3 beakA = headC + b.fwd * (L * 0.06f) - b.up * (L * 0.012f);
            const V3 beakB = headC + b.fwd * (L * 0.13f) - b.up * (L * 0.026f);
            const bool lines = P.style == S_MANGA || P.style == S_CEL;
            // the head hides the beak when it points away from the lens
            const bool beakSeen = projDepth(P, beakB) < projDepth(P, headC) + L * 0.03f;
            if (beakSeen) drawCapsule(P, sc, beakA, beakB, L * 0.017f,
                        P.style == S_MANGA ? P.bodyR : (lines ? 0.80f : 0.86f),
                        P.style == S_MANGA ? P.bodyG : (lines ? 0.66f : 0.66f),
                        P.style == S_MANGA ? P.bodyB : (lines ? 0.62f : 0.55f), inkPx * 0.8f, W, H);
            // eyes: one per side, shown when that side faces the camera
            for (int sd = -1; sd <= 1; sd += 2) {
                const V3 en = norm(b.right * (float)sd * 0.85f + b.fwd * 0.45f + b.up * 0.2f);
                if (dot(en, lt.toCam) < 0.12f) continue;
                const V3 ep = headC + en * (L * 0.07f);
                drawCapsule(P, sc, ep, ep + b.fwd * (L * 0.001f), L * 0.013f,
                            P.inkR, P.inkG, P.inkB, 0.0f, W, H);
            }
        } else {
            // legs and toes, dangling forward-down in a flare
            const float drop = b.feet;
            const bool lines = P.style == S_MANGA;
            const float lr = lines ? P.bodyR : 0.88f, lg = lines ? P.bodyG : 0.52f, lb = lines ? P.bodyB : 0.52f;
            for (int sd = -1; sd <= 1; sd += 2) {
                const V3 hip = b.pos - b.up * (L * 0.10f) + b.right * ((float)sd * L * 0.06f) - b.fwd * (L * 0.02f);
                const V3 down = norm(b.up * -1.0f * (0.7f + 0.3f * drop) + b.fwd * (0.25f + 0.35f * drop));
                const V3 ankle = hip + down * (L * (0.06f + 0.12f * drop));
                drawCapsule(P, sc, hip, ankle, L * 0.016f, lr, lg, lb, inkPx * 0.7f, W, H);
                // three forward toes spread, one back
                for (int t = -1; t <= 2; ++t) {
                    V3 td;
                    if (t == 2) td = norm(b.fwd * -1.0f + down * 0.4f);
                    else td = norm(rotAxis(norm(b.fwd + down * 0.6f), down, (float)t * 28.0f * DEG));
                    const float tl = L * (t == 2 ? 0.045f : 0.07f) * (0.6f + 0.4f * drop);
                    drawCapsule(P, sc, ankle, ankle + td * tl, L * 0.009f, lr, lg, lb, inkPx * 0.55f, W, H);
                }
            }
        }
    }
}

// ------------------------------------------------------------------ frame
struct Planes { Plane R, G, B, A, I; };

inline void renderDoves(const Params& P, int W, int H, Planes& out) {
    out.R.init(W, H); out.G.init(W, H); out.B.init(W, H); out.A.init(W, H); out.I.init(W, H);
    struct Item { float depth; int i; BirdState b; float px; float sx, sy; };
    std::vector<Item> items;
    const int n = std::max(0, std::min(300, P.count));
    for (int i = 0; i < n; ++i) {
        Item it; it.i = i;
        it.b = birdState(P, i);
        if (!it.b.visible) continue;
        float sx, sy, d;
        if (!P.cam.project(it.b.pos.x, it.b.pos.y, it.b.pos.z, sx, sy, d)) continue;
        it.depth = d; it.sx = sx; it.sy = sy;
        it.px = it.b.size * P.cam.scaleAt(d);
        if (it.px < 1.5f) continue;
        // a bird inside the lens would fill the frame with one feather: cull it
        if (d < it.b.size * 0.9f) continue;
        items.push_back(it);
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth > b.depth; });
    Scratch sc;
    for (const Item& it : items) {
        const float rad = it.px * 0.75f + 8.0f;
        const int x0 = std::max(0, (int)(it.sx - rad)), x1 = std::min(W - 1, (int)(it.sx + rad));
        const int y0 = std::max(0, (int)(it.sy - rad)), y1 = std::min(H - 1, (int)(it.sy + rad));
        if (x0 > x1 || y0 > y1) continue;
        sc.begin(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
        drawBird(P, it.b, sc, W, H, it.px);
        // depth of field: blur the whole bird
        if (P.aperture > 0.01f) {
            const float coc = std::min(P.maxBlur, P.aperture * 0.01f * P.maxBlur *
                std::fabs(it.depth - P.focus) / std::max(1.0f, it.depth) * 4.0f);
            if (coc > 0.7f) {
                Plane* ps[5];
                Plane pr, pg, pb, pa, pi;
                pr.w = pg.w = pb.w = pa.w = pi.w = sc.w; pr.h = pg.h = pb.h = pa.h = pi.h = sc.h;
                pr.v = sc.r; pg.v = sc.g; pb.v = sc.b; pa.v = sc.a; pi.v = sc.ink;
                ps[0] = &pr; ps[1] = &pg; ps[2] = &pb; ps[3] = &pa; ps[4] = &pi;
                for (int k = 0; k < 5; ++k) blurPlane(*ps[k], coc * 0.5f);
                sc.r = pr.v; sc.g = pg.v; sc.b = pb.v; sc.a = pa.v; sc.ink = pi.v;
            }
        }
        // composite the bird over everything drawn so far (it is nearer)
        for (int y = 0; y < sc.h; ++y) {
            const int gy = sc.y0 + y;
            float* R = out.R.row(gy); float* G = out.G.row(gy); float* B = out.B.row(gy);
            float* A = out.A.row(gy); float* I = out.I.row(gy);
            for (int x = 0; x < sc.w; ++x) {
                const size_t k = (size_t)y * sc.w + x;
                const float a = sc.a[k] * P.opacity;
                if (a <= 0) continue;
                const int gx = sc.x0 + x;
                const float ia = 1.0f - a;
                R[gx] = sc.r[k] * P.opacity + R[gx] * ia;
                G[gx] = sc.g[k] * P.opacity + G[gx] * ia;
                B[gx] = sc.b[k] * P.opacity + B[gx] * ia;
                I[gx] = sc.ink[k] * P.opacity + I[gx] * ia;
                A[gx] = a + A[gx] * ia;
            }
        }
    }
    // bloom: bright birds bleed light (Holy look, glow slider)
    const float glowAmt = P.glow + (P.style == S_HOLY ? 0.35f : 0.0f);
    if (glowAmt > 0.01f) {
        Plane gr, gg, gb;
        gr.init(W, H); gg.init(W, H); gb.init(W, H);
        for (size_t k = 0; k < gr.v.size(); ++k) {
            const float a = out.A.v[k];
            const float lum = (out.R.v[k] + out.G.v[k] + out.B.v[k]) / 3.0f;
            const float hot = std::max(0.0f, lum - 0.7f * a) * 1.4f;
            gr.v[k] = hot; gg.v[k] = hot * 0.96f; gb.v[k] = hot * 0.84f;
        }
        const float sig = std::max(2.0f, 14.0f * P.pxScale);
        blurPlane(gr, sig); blurPlane(gg, sig); blurPlane(gb, sig);
        Plane wr = gr, wg = gg, wb = gb;
        blurPlane(wr, sig * 3.0f); blurPlane(wg, sig * 3.0f); blurPlane(wb, sig * 3.0f);
        for (size_t k = 0; k < gr.v.size(); ++k) {
            const float add_r = (gr.v[k] * 0.7f + wr.v[k] * 0.6f) * glowAmt;
            const float add_g = (gg.v[k] * 0.7f + wg.v[k] * 0.6f) * glowAmt;
            const float add_b = (gb.v[k] * 0.7f + wb.v[k] * 0.6f) * glowAmt;
            // glow is additive light: raise alpha to carry it on a transparent layer
            const float add = std::max({ add_r, add_g, add_b });
            out.R.v[k] += add_r; out.G.v[k] += add_g; out.B.v[k] += add_b;
            out.A.v[k] = std::min(1.0f, out.A.v[k] + add * 0.5f);
        }
    }
}

// composite onto the 8-bit output. src may be null (transparent).
template <class RowSrc, class RowDst>
inline void compositeRows(const Params& P, const Planes& pl, int W, int H, RowSrc srcRow, RowDst dstRow) {
    for (int y = 0; y < H; ++y) {
        const PF_Pixel* sp = srcRow(y);
        PF_Pixel* dp = dstRow(y);
        const float* R = pl.R.row(y); const float* G = pl.G.row(y); const float* B = pl.B.row(y);
        const float* A = pl.A.row(y); const float* I = pl.I.row(y);
        for (int x = 0; x < W; ++x) {
            const float a = std::min(1.0f, A[x]);
            switch (P.output) {
            case O_ONLY:
                dp[x].alpha = to8(a);
                dp[x].red = to8(a > 0.001f ? R[x] / a : 0.0f);
                dp[x].green = to8(a > 0.001f ? G[x] / a : 0.0f);
                dp[x].blue = to8(a > 0.001f ? B[x] / a : 0.0f);
                break;
            case O_INK: {
                const float ia2 = std::min(1.0f, I[x]);
                dp[x].alpha = to8(ia2);
                dp[x].red = to8(P.inkR); dp[x].green = to8(P.inkG); dp[x].blue = to8(P.inkB);
                break;
            }
            case O_MATTE:
                dp[x].alpha = 255;
                dp[x].red = dp[x].green = dp[x].blue = to8(a);
                break;
            default: {
                const float sa = sp ? sp[x].alpha / 255.0f : 0.0f;
                const float sr = sp ? sp[x].red / 255.0f : 0.0f;
                const float sg = sp ? sp[x].green / 255.0f : 0.0f;
                const float sb = sp ? sp[x].blue / 255.0f : 0.0f;
                const float ia = 1.0f - a;
                // AE 8-bit layers are straight alpha: blend straight colour
                const float oa = a + sa * ia;
                if (oa <= 1e-5f) { dp[x].alpha = 0; dp[x].red = dp[x].green = dp[x].blue = 0; break; }
                dp[x].alpha = to8(oa);
                dp[x].red = to8((R[x] + sr * sa * ia) / oa);
                dp[x].green = to8((G[x] + sg * sa * ia) / oa);
                dp[x].blue = to8((B[x] + sb * sa * ia) / oa);
                break;
            }
            }
        }
    }
}

} // namespace dove
} // namespace ztfx
