/*
 * ZTFX_ItanoCircus.h - the whole missile-swarm choreography, shared by the
 * plugin (ZT_ItanoCircus.cpp) and the offline preview (tests/itanocircus_preview.cpp).
 *
 * What is built here, and why (the rules are in the research notes that came
 * with this plugin; numbers in brackets refer to them):
 *
 *   - Every missile is a pure function of volley time: position = f(missile, u).
 *     The smoke trail is that same function evaluated at earlier u, so the trail
 *     IS the recorded path and a frame never depends on another frame.      [R1,R4]
 *   - No path is a straight line from launch to target: each one fans out,
 *     arcs, coils and only then closes on the target.                       [R1]
 *   - Three flight characters: a straight one that flies at where the target
 *     WAS, a clever one that flies at where it WILL be, and a wild one that
 *     zigzags to be seen. Some fly past and never hit.                      [R2]
 *   - The swarm lives in depth. Far missiles are small and slow on screen, near
 *     ones large and fast, and the size change is pushed beyond true
 *     perspective (telephoto far, fisheye near).                            [R3]
 *   - Smoke is a two-tone cel ribbon that stays on screen, widens, breaks into
 *     puffs and thins away from its oldest end.                             [R4]
 *   - Impacts are clusters of round, flashing fireballs that are eaten into
 *     crescents, with a spray of white specks.                              [R6]
 *
 * Units: everything is sized against the frame height (design frame 960x540),
 * so the picture is the same at any resolution or downsample.
 */

#pragma once

#include "ZTFX_Common.h"

namespace ztitano {

using namespace ztfx;

enum { ITC_CLASSIC = 1, ITC_DOGFIGHT, ITC_CLOSE, ITC_BARRAGE, ITC_ACE, ITC_NUM_PRESETS = 5 };
enum { ITC_COMP_OVER = 1, ITC_COMP_ONLY, ITC_COMP_ADD };
enum { ITC_SMOKE_CEL = 1, ITC_SMOKE_SOFT };
enum { ITC_HELD_1 = 1, ITC_HELD_2, ITC_HELD_3, ITC_HELD_MIXED };
enum { ITC_STRAIGHT = 0, ITC_CLEVER, ITC_WILD };

const int kItcMaxMissiles = 80;

struct ItcRGB { float r = 1, g = 1, b = 1; };
inline ItcRGB itcMix(const ItcRGB& a, const ItcRGB& b, float t) {
    ItcRGB o; o.r = lerpf(a.r, b.r, t); o.g = lerpf(a.g, b.g, t); o.b = lerpf(a.b, b.b, t); return o;
}

// A preset is a starting point: the controls scale these.
struct ItcPreset {
    int   count;
    float flight;      // seconds from launch to impact
    float stagger;     // seconds between the first and the last launch
    float fan;         // how far the swarm opens out before it closes in
    float cork;        // corkscrew radius
    float turns;       // corkscrew turns over the flight
    float zig;         // the wild one's zigzag
    float zL, zT;      // launch / target depth, in focal lengths (0 = picture plane)
    float lag;         // seconds the straight ones aim behind the target
    float mixS, mixC, mixW;
    float miss;        // fraction that fly past
    float close;       // fraction that swing past the lens
    float trail;       // seconds the smoke stays
    float boom;        // explosion size
};

inline const ItcPreset& itcPreset(int id) {
    static const ItcPreset k[ITC_NUM_PRESETS] = {
        //  n  flight stag  fan   cork  turns zig   zL    zT    lag   S     C     W     miss  close trail boom
        { 14, 1.50f, 0.45f, 1.00f, 1.0f, 1.5f, 1.0f, 0.90f, 0.10f, 0.25f, 0.35f, 0.30f, 0.35f, 0.12f, 0.20f, 1.5f, 1.0f },  // Classic Swarm
        { 10, 2.40f, 0.90f, 0.70f, 1.2f, 2.6f, 1.2f, 0.25f, 0.00f, 0.60f, 0.25f, 0.40f, 0.35f, 0.30f, 0.25f, 1.9f, 0.9f },  // Dogfight Chase
        {  8, 1.80f, 0.50f, 0.80f, 0.8f, 1.2f, 0.8f, 1.20f, 0.60f, 0.25f, 0.40f, 0.30f, 0.30f, 0.10f, 0.90f, 1.7f, 1.0f },  // Close Pass
        { 36, 1.20f, 0.90f, 1.20f, 0.6f, 1.0f, 0.8f, 0.60f, 0.10f, 0.15f, 0.50f, 0.25f, 0.25f, 0.10f, 0.10f, 1.1f, 0.8f },  // Barrage
        {  2, 2.60f, 0.35f, 0.75f, 2.2f, 2.6f, 1.1f, 0.70f, 0.00f, 0.40f, 0.00f, 0.50f, 0.50f, 0.00f, 0.00f, 2.6f, 1.3f },  // Single Ace
    };
    return k[std::min(std::max(id, 1), (int)ITC_NUM_PRESETS) - 1];
}

// Where the target is over the volley, sampled on an even grid of volley time.
struct ItcTrack {
    float u0 = 0.0f, du = 0.1f;
    std::vector<float> x, y;
    bool empty() const { return x.empty() || x.size() != y.size(); }
    void at(float u, float& ox, float& oy) const {
        const int n = (int)x.size();
        float f = (u - u0) / (du > 1e-6f ? du : 1e-6f);
        f = clampf(f, 0.0f, (float)(n - 1));
        const int i1 = std::min((int)f, n - 1);
        const int i0 = std::max(i1 - 1, 0), i2 = std::min(i1 + 1, n - 1), i3 = std::min(i1 + 2, n - 1);
        const float t = f - (float)i1, t2 = t * t, t3 = t2 * t;
        const float w0 = -0.5f * t3 + t2 - 0.5f * t, w1 = 1.5f * t3 - 2.5f * t2 + 1.0f;
        const float w2 = -1.5f * t3 + 2.0f * t2 + 0.5f * t, w3 = 0.5f * t3 - 0.5f * t2;
        ox = x[(size_t)i0] * w0 + x[(size_t)i1] * w1 + x[(size_t)i2] * w2 + x[(size_t)i3] * w3;
        oy = y[(size_t)i0] * w0 + y[(size_t)i1] * w1 + y[(size_t)i2] * w2 + y[(size_t)i3] * w3;
    }
};

// A gentle path for the target when nothing is keyframed (Target Wander).
// A function of absolute time, so the target's past is as real as its present.
inline void itcWander(float tAbs, float amount, float W, float H, float& dx, float& dy) {
    dx = amount * W * (0.20f * std::sin(tAbs * 0.83f + 0.4f) + 0.07f * std::sin(tAbs * 2.31f + 1.7f));
    dy = amount * H * (0.20f * std::sin(tAbs * 1.27f + 2.1f) + 0.07f * std::cos(tAbs * 2.89f + 0.3f));
}

struct ItcParams {
    int   preset = ITC_CLASSIC;
    float W = 960.0f, H = 540.0f;          // frame, buffer pixels
    float lx = 173.0f, ly = 421.0f;        // launch point, buffer pixels
    float tx = 691.0f, ty = 184.0f;        // target when no track is given
    ItcTrack track;                        // target over volley time
    int   count = 0;                       // 0 = the preset's own
    float u = 0.0f;                        // volley time, seconds (flight)
    float uFx = 0.0f;                      // volley time for explosions / smoke boil
    int   fxFrame = 0;                     // index of the held drawing
    uint32_t seed = 0;

    float chaos = 0.5f;                    // 0..1, 0.5 = the preset as designed
    float trail = 1.0f;                    // x the preset's smoke life
    float speed = 1.0f;
    float stagger = 1.0f;

    float mixS = 1.0f, mixC = 1.0f, mixW = 1.0f, miss = 1.0f;
    float cork = 1.0f, fan = 1.0f, lag = 1.0f;
    float depth = 1.0f, close = 1.0f, lens = 1.0f;

    int   smokeLook = ITC_SMOKE_CEL;
    float width = 1.0f, puff = 1.0f, smokeOpacity = 0.96f;
    ItcRGB smoke  = { 244 / 255.0f, 246 / 255.0f, 250 / 255.0f };
    ItcRGB shade  = { 136 / 255.0f, 154 / 255.0f, 192 / 255.0f };

    float missileSize = 1.0f, glow = 1.0f;
    ItcRGB body   = { 236 / 255.0f, 238 / 255.0f, 242 / 255.0f };
    ItcRGB flame  = { 255 / 255.0f, 196 / 255.0f, 110 / 255.0f };

    bool  booms = true;
    float boomSize = 1.0f, flash = 1.0f, sparks = 1.0f;
    ItcRGB hot    = { 255 / 255.0f, 246 / 255.0f, 196 / 255.0f };
    ItcRGB fire   = { 238 / 255.0f, 88 / 255.0f, 34 / 255.0f };

    int   composite = ITC_COMP_OVER;
};

struct ItcV3 { float x = 0, y = 0, z = 0; };

struct ItcMissile {
    uint32_t id = 0;
    int   type = ITC_STRAIGHT;
    bool  miss = false, close = false;
    float delay = 0, flight = 1, endS = 1;
    float fanAng = 0, fanMag = 0, fanSwirl = 0;
    float corkR = 0, corkPh = 0, corkTurns = 0;
    float zigAmp = 0, zigFreq = 0, zigPh = 0;
    float weave = 0;
    float lag = 0, lead = 0;
    float scx = 0, scy = 0;                // where around the target it lands
    float missOff = 0;
    float passX = 0, passY = 0, passZ = 0; // the point by the lens it swings through
    float size = 1, boomR = 1, boomLife = 0.85f;
};

struct ItcCtx {
    int   n = 0;
    float unit = 1, f = 864, cx = 480, cy = 270;
    float zL = 0, zT = 0, depth = 1, lens = 1;
    ItcV3 Lw;
    float spread = 0;
    float window = 0;      // volley seconds until the last missile is spent
    float trailLife = 1.5f;
    float total = 0;       // volley seconds until nothing is left on screen
    std::vector<ItcMissile> m;
};

inline float itcPersp(const ItcCtx& C, float z) { return C.f / std::max(C.f + z, 0.14f * C.f); }

// "Angle animation": sizes are pushed past true perspective. Far things are
// drawn flatter (long lens), near things swell (wide lens).
inline float itcLens(const ItcCtx& C, float k) {
    if (k > 1.0f) return std::min(k * (1.0f + 0.40f * C.lens * (k - 1.0f)), 12.0f);
    return std::pow(k, 1.0f - 0.30f * clampf(C.lens, 0.0f, 2.0f));
}
inline void itcProject(const ItcCtx& C, const ItcV3& p, float& sx, float& sy, float& sc) {
    const float k = itcPersp(C, p.z);
    sx = C.cx + p.x * k; sy = C.cy + p.y * k; sc = itcLens(C, k);
}
inline ItcV3 itcUnproject(const ItcCtx& C, float sx, float sy, float z) {
    const float k = itcPersp(C, z);
    ItcV3 o; o.x = (sx - C.cx) / k; o.y = (sy - C.cy) / k; o.z = z; return o;
}

inline void itcTarget(const ItcParams& P, float u, float& x, float& y) {
    if (P.track.empty()) { x = P.tx; y = P.ty; return; }
    P.track.at(u, x, y);
}

inline void itcBuild(const ItcParams& P, ItcCtx& C) {
    const ItcPreset& pr = itcPreset(P.preset);
    C.n = std::min(std::max(P.count > 0 ? P.count : pr.count, 1), kItcMaxMissiles);
    C.unit = std::max(P.H, 1.0f) / 540.0f;
    C.f = 0.9f * std::max(P.W, P.H);
    C.cx = 0.5f * P.W; C.cy = 0.5f * P.H;
    C.depth = clampf(P.depth, 0.0f, 3.0f);
    C.lens = clampf(P.lens, 0.0f, 2.0f);
    C.zL = pr.zL * C.depth * C.f;
    C.zT = pr.zT * C.depth * C.f;
    C.Lw = itcUnproject(C, P.lx, P.ly, C.zL);

    const float chaosK = clampf(P.chaos, 0.0f, 1.0f) * 2.0f;
    const float speed = clampf(P.speed, 0.1f, 10.0f);
    const float flight = pr.flight / speed;
    const float stagger = pr.stagger * clampf(P.stagger, 0.0f, 10.0f) / speed;
    C.spread = pr.fan * clampf(P.fan, 0.0f, 4.0f) * (0.35f + 0.65f * chaosK);
    C.trailLife = pr.trail * clampf(P.trail, 0.0f, 10.0f);

    float wS = pr.mixS * std::max(0.0f, P.mixS), wC = pr.mixC * std::max(0.0f, P.mixC), wW = pr.mixW * std::max(0.0f, P.mixW);
    // a preset with none of a kind still answers to its control
    if (pr.mixS <= 0.0f && P.mixS > 1.001f) wS = 0.3f * (P.mixS - 1.0f);
    float wSum = wS + wC + wW;
    if (wSum <= 1e-5f) { wS = 1.0f; wSum = 1.0f; }
    const float missFrac = clampf(pr.miss * P.miss, 0.0f, 1.0f);
    const float closeFrac = clampf(pr.close * P.close, 0.0f, 1.0f);
    const float H = P.H;

    C.m.assign((size_t)C.n, ItcMissile());
    C.window = 0.0f;
    const float ph0 = hash2(P.seed, 101u);
    for (int i = 0; i < C.n; ++i) {
        ItcMissile& M = C.m[(size_t)i];
        const uint32_t id = (uint32_t)i * 2654435761u + P.seed * 40503u + 17u;
        M.id = id;
        auto h = [id](uint32_t k) { return hash2(id, k); };

        // characters dealt evenly through the volley, not by luck
        const float pick = fractf(((float)i + 0.5f) * 0.6180340f + ph0) * wSum;
        M.type = pick < wS ? ITC_STRAIGHT : (pick < wS + wC ? ITC_CLEVER : ITC_WILD);
        M.miss = fractf(((float)i + 0.5f) * 0.7548777f + ph0 * 3.0f) < missFrac && C.n > 1;
        M.close = fractf(((float)i + 0.5f) * 0.5698403f + ph0 * 5.0f) < closeFrac;

        // ripple fire: one after another, slightly uneven
        const float rank = C.n > 1 ? ((float)i + (h(1u) - 0.5f) * 0.8f) / (float)(C.n - 1) : 0.0f;
        M.delay = stagger * saturate(rank);
        const float tf = M.type == ITC_CLEVER ? 0.90f : (M.type == ITC_WILD ? 1.12f : 1.0f);
        M.flight = std::max(0.15f, flight * tf * (0.88f + 0.24f * h(2u)));
        M.endS = M.miss ? 1.45f : 1.0f;

        // launched in pairs that leave side by side, in every direction
        M.fanAng = 2.3999632f * (float)(i >> 1) + ph0 * 6.2831853f + (float)(i & 1) * 0.38f;
        const float tfan = M.type == ITC_STRAIGHT ? 0.55f : (M.type == ITC_CLEVER ? 0.95f : 1.15f);
        M.fanMag = tfan * (0.55f + 0.60f * h(3u));
        // the way out turns as it goes, so the bloom is arcs and not spokes
        M.fanSwirl = (h(23u) < 0.5f ? -1.0f : 1.0f) * (1.2f + 1.6f * h(24u)) * (0.5f + 0.5f * chaosK);

        const float tcork = M.type == ITC_STRAIGHT ? 0.55f : (M.type == ITC_CLEVER ? 0.85f : 1.20f);
        M.corkR = pr.cork * clampf(P.cork, 0.0f, 4.0f) * tcork * 0.055f * H * (0.55f + 0.9f * h(4u)) * (0.6f + 0.4f * chaosK);
        M.corkPh = h(5u) * 6.2831853f;
        M.corkTurns = pr.turns * (0.7f + 0.6f * h(6u)) * (h(7u) < 0.5f ? -1.0f : 1.0f);

        if (M.type == ITC_WILD) {
            M.zigAmp = pr.zig * 0.105f * H * (0.7f + 0.6f * h(8u)) * (0.5f + 0.5f * chaosK);
            M.zigFreq = 2.4f + 1.8f * h(9u);
            M.zigPh = h(10u) * 6.2831853f;
        }
        M.weave = 0.07f * H * chaosK * (0.5f + h(11u));

        const float lagBase = pr.lag * clampf(P.lag, 0.0f, 4.0f);
        if (M.type == ITC_STRAIGHT) { M.lag = lagBase; M.lead = 0.0f; }
        else if (M.type == ITC_CLEVER) { M.lag = 0.0f; M.lead = 0.30f + 0.45f * lagBase; }
        else { M.lag = lagBase * 1.5f; M.lead = 0.0f; }

        const float sr = 0.045f * H * (0.6f + 0.8f * chaosK) * std::sqrt((float)std::min(C.n, 40) / 14.0f + 0.3f);
        const float sa = h(12u) * 6.2831853f, sm = std::sqrt(h(13u));
        M.scx = std::cos(sa) * sr * sm; M.scy = std::sin(sa) * sr * sm;
        // wide of the target on the side its own fan is already carrying it
        M.missOff = (0.30f + 0.15f * h(14u)) * H * (std::cos(M.fanAng + M.fanSwirl / 1.45f) < 0.0f ? -1.0f : 1.0f);

        // the close ones swing through a point beside the lens
        M.passX = (0.12f + 0.76f * h(16u)) * P.W;
        M.passY = (h(17u) < 0.5f ? 0.10f + 0.22f * h(18u) : 0.68f + 0.22f * h(18u)) * P.H;
        M.passZ = -C.f * (0.60f + 0.18f * h(19u)) * clampf(C.depth, 0.0f, 1.0f);

        M.size = 0.8f + 0.4f * h(20u);
        M.boomR = pr.boom * (0.7f + 0.7f * h(21u));
        M.boomLife = 0.70f + 0.35f * h(22u);
        C.window = std::max(C.window, M.delay + M.flight * M.endS);
    }
    C.total = C.window + std::max(C.trailLife, 1.25f) + 0.05f;
}

inline float itcDetonation(const ItcMissile& M) { return M.delay + M.flight; }

// Where missile M is at volley time u (world). False before it launches.
// aimOut (optional): the world point it is steering at.
inline bool itcPos(const ItcParams& P, const ItcCtx& C, const ItcMissile& M, float u, ItcV3& p, ItcV3* aimOut = nullptr) {
    float s = (u - M.delay) / M.flight;
    if (s < 0.0f) return false;
    s = std::min(s, M.endS);
    if (M.close && s < 1.0f) s -= 0.42f * std::sin(6.2831853f * s) / 6.2831853f;
    const float sc = saturate(s);

    // the straight ones chase where the target was, the clever ones where it
    // is going; both close on where it IS as they arrive
    const float ua = u - M.lag * (1.0f - sc);
    float tx, ty;
    itcTarget(P, ua, tx, ty);
    if (M.lead > 0.0f) {
        float px, py;
        itcTarget(P, ua - 0.12f, px, py);
        const float k = M.lead * (1.0f - sc) / 0.12f;
        tx += (tx - px) * k; ty += (ty - py) * k;
    }
    ItcV3 A = itcUnproject(C, tx + M.scx, ty + M.scy, C.zT);
    if (aimOut) *aimOut = A;

    float dx = A.x - C.Lw.x, dy = A.y - C.Lw.y, dz = A.z - C.Lw.z;
    const float D = std::max(std::sqrt(dx * dx + dy * dy + dz * dz), 1.0f);
    const float ax = dx / D, ay = dy / D, az = dz / D;
    // n1 lies in the picture plane, n2 points mostly into depth
    float n1x = ay, n1y = -ax;
    const float nl = std::sqrt(n1x * n1x + n1y * n1y);
    if (nl < 1e-3f) { n1x = 1.0f; n1y = 0.0f; } else { n1x /= nl; n1y /= nl; }
    const float n2x = -az * n1y, n2y = az * n1x, n2z = ax * n1y - ay * n1x;

    // boosters: a pop off the rail, then faster and faster into the target
    const float e = s <= 1.0f ? 0.55f * s + 0.45f * s * s * s : 1.0f + (s - 1.0f) * 1.9f;
    p.x = C.Lw.x + dx * e; p.y = C.Lw.y + dy * e; p.z = C.Lw.z + dz * e;

    // a missile that will miss keeps turning all the way out, past the target
    const float sv = s / M.endS;
    const float bell = std::sin(kPI * sv);
    // fan: leave toward the target, bloom outward, curl back in
    const float envF = sv * std::pow(1.0f - sv, 1.6f) * 5.65f;
    const float R = C.spread * M.fanMag * (0.30f * P.H + 0.16f * D) * envF;
    const float fa = M.fanAng + M.fanSwirl * sv;
    float l1 = std::cos(fa) * R, l2 = std::sin(fa) * R;
    // corkscrew about the path
    const float cph = M.corkPh + 6.2831853f * M.corkTurns * s;
    const float cr = M.corkR * std::pow(std::max(bell, 0.0f), 0.6f);
    l1 += std::cos(cph) * cr; l2 += std::sin(cph) * cr;
    // the wild one: hard zigzags
    if (M.zigAmp > 0.0f) {
        const float zp = M.zigPh + 6.2831853f * M.zigFreq * s;
        const float zz = (std::sin(zp) + 0.28f * std::sin(3.0f * zp)) * M.zigAmp * std::pow(std::max(bell, 0.0f), 0.6f);
        l1 += zz; l2 += 0.35f * zz * std::cos(zp * 0.5f);
    }
    // nobody flies a ruled line
    l1 += (vnoise1(s * 2.6f + 3.0f, M.id + 31u) - 0.5f) * 2.0f * M.weave * bell;
    l2 += (vnoise1(s * 2.2f + 9.0f, M.id + 37u) - 0.5f) * 2.0f * M.weave * bell;
    // a gentle bow so even the straight one arcs
    l1 += (hash2(M.id, 41u) < 0.5f ? -1.0f : 1.0f) * 0.045f * D * bell * (0.6f + 0.8f * hash2(M.id, 43u));
    if (M.miss) l1 += M.missOff * s * s;

    const float dk = 0.25f + 0.75f * std::min(C.depth, 1.5f);
    p.x += n1x * l1 + n2x * l2 * dk;
    p.y += n1y * l1 + n2y * l2 * dk;
    p.z += n2z * l2 * dk;

    if (M.close) {
        const float b = std::pow(std::max(bell, 0.0f), 1.6f) * 0.92f;
        const ItcV3 W = itcUnproject(C, M.passX, M.passY, M.passZ);
        p.x = lerpf(p.x, W.x, b); p.y = lerpf(p.y, W.y, b); p.z = lerpf(p.z, W.z, b);
    }
    p.z = std::max(p.z, -0.80f * C.f);
    return true;
}

// Missile i on screen at volley time u. sc is its drawn size factor.
inline bool itcScreen(const ItcParams& P, const ItcCtx& C, int i, float u, float& sx, float& sy, float& sc) {
    ItcV3 p;
    if (i < 0 || i >= C.n || !itcPos(P, C, C.m[(size_t)i], u, p)) return false;
    itcProject(C, p, sx, sy, sc);
    return true;
}

// ------------------------------------------------------------- drawing ----
struct ItcLayers {
    Plane A, B;                // smoke: alpha, and lit share x alpha (painted over, far to near)
    Plane SA, SB;              // one stretch of one ribbon: silhouette, lit side
    int sx0 = 0, sy0 = 0, sx1 = -1, sy1 = -1;   // what that stretch touched
    Plane PR, PG, PB, PA;      // opaque paint, premultiplied
    Plane G;                   // additive glow
    int w = 0, h = 0;
    bool smokeAny = false, paintAny = false, glowAny = false;
    void init(int W, int H) {
        w = W; h = H;
        A.init(W, H); B.init(W, H); SA.init(W, H); SB.init(W, H); PR.init(W, H); PG.init(W, H); PB.init(W, H); PA.init(W, H); G.init(W, H);
    }
};

// A round-ended, tapering stroke of smoke between two trail samples.
inline void itcCone(ItcLayers& L, float x0, float y0, float r0, float a0,
                    float x1, float y1, float r1, float a1, float lx, float ly) {
    const float rm = std::max(r0, r1);
    if (rm <= 0.02f || (a0 <= 0.003f && a1 <= 0.003f)) return;
    const float pad = rm + 1.5f;
    const int bx0 = std::max(0, (int)std::floor(std::min(x0, x1) - pad));
    const int bx1 = std::min(L.w - 1, (int)std::ceil(std::max(x0, x1) + pad));
    const int by0 = std::max(0, (int)std::floor(std::min(y0, y1) - pad));
    const int by1 = std::min(L.h - 1, (int)std::ceil(std::max(y0, y1) + pad));
    if (bx0 > bx1 || by0 > by1) return;
    const float ex = x1 - x0, ey = y1 - y0;
    const float inv = 1.0f / (ex * ex + ey * ey + 1e-6f);
    // The lit side is measured from the stroke's centre LINE, not from its
    // round ends, so where two strokes of one ribbon meet no arc of shade shows.
    const float el = std::sqrt(ex * ex + ey * ey);
    const bool line = el > 0.05f;
    const float nx = line ? -ey / el : 0.0f, ny = line ? ex / el : 0.0f;
    L.smokeAny = true;
    if (L.sx1 < L.sx0) { L.sx0 = bx0; L.sx1 = bx1; L.sy0 = by0; L.sy1 = by1; }
    else { L.sx0 = std::min(L.sx0, bx0); L.sx1 = std::max(L.sx1, bx1); L.sy0 = std::min(L.sy0, by0); L.sy1 = std::max(L.sy1, by1); }
    for (int y = by0; y <= by1; ++y) {
        float* ar = L.SA.row(y); float* br = L.SB.row(y);
        const float qy = (float)y + 0.5f - y0;
        for (int x = bx0; x <= bx1; ++x) {
            const float qx = (float)x + 0.5f - x0;
            const float t = saturate((qx * ex + qy * ey) * inv);
            const float r = r0 + (r1 - r0) * t;
            const float ddx = qx - ex * t, ddy = qy - ey * t;
            const float d2 = ddx * ddx + ddy * ddy;
            const float rr = r + 0.5f;
            if (d2 >= rr * rr) continue;
            const float al = a0 + (a1 - a0) * t;
            const float d = std::sqrt(d2);
            const float cov = std::min(rr - d, 1.0f) * std::min(1.0f, r + 0.5f) * al;
            if (cov > ar[x]) ar[x] = cov;
            // the lit side: a smaller stroke pushed toward the light
            float dl;
            if (line) dl = std::fabs((qx - lx * r * 0.33f) * nx + (qy - ly * r * 0.33f) * ny);
            else { const float sx2 = ddx - lx * r * 0.33f, sy2 = ddy - ly * r * 0.33f; dl = std::sqrt(sx2 * sx2 + sy2 * sy2); }
            const float covB = saturate(r * 0.66f + 0.45f - dl + 0.5f) * al;
            if (covB > br[x]) br[x] = covB;
        }
    }
}

// Lay the finished stretch over the smoke already there, so a ribbon that
// crosses another keeps its own shaded side, and clear the stretch planes.
inline void itcFlushStretch(ItcLayers& L) {
    if (L.sx1 < L.sx0) return;
    for (int y = L.sy0; y <= L.sy1; ++y) {
        float* sa = L.SA.row(y); float* sb = L.SB.row(y);
        float* a = L.A.row(y); float* b = L.B.row(y);
        for (int x = L.sx0; x <= L.sx1; ++x) {
            const float c = sa[x];
            if (c <= 0.0f) continue;
            const float lit = std::min(sb[x], c), k = 1.0f - std::min(c, 1.0f);
            b[x] = lit + b[x] * k;
            a[x] = c + a[x] * k;
            sa[x] = 0.0f; sb[x] = 0.0f;
        }
    }
    L.sx0 = L.sy0 = 0; L.sx1 = L.sy1 = -1;
}

inline void itcPaintPx(ItcLayers& L, int x, int y, float cov, const ItcRGB& c) {
    const float k = 1.0f - cov;
    float& a = L.PA.at(x, y);
    L.PR.at(x, y) = c.r * cov + L.PR.at(x, y) * k;
    L.PG.at(x, y) = c.g * cov + L.PG.at(x, y) * k;
    L.PB.at(x, y) = c.b * cov + L.PB.at(x, y) * k;
    a = cov + a * k;
}

// Opaque capsule (a disc when both ends meet).
inline void itcCapsule(ItcLayers& L, float x0, float y0, float x1, float y1, float r, const ItcRGB& c, float alpha = 1.0f) {
    if (r <= 0.05f || alpha <= 0.003f) return;
    const float pad = r + 1.0f;
    const int bx0 = std::max(0, (int)std::floor(std::min(x0, x1) - pad));
    const int bx1 = std::min(L.w - 1, (int)std::ceil(std::max(x0, x1) + pad));
    const int by0 = std::max(0, (int)std::floor(std::min(y0, y1) - pad));
    const int by1 = std::min(L.h - 1, (int)std::ceil(std::max(y0, y1) + pad));
    if (bx0 > bx1 || by0 > by1) return;
    const float ex = x1 - x0, ey = y1 - y0;
    const float inv = 1.0f / (ex * ex + ey * ey + 1e-6f);
    L.paintAny = true;
    for (int y = by0; y <= by1; ++y)
        for (int x = bx0; x <= bx1; ++x) {
            const float qx = (float)x + 0.5f - x0, qy = (float)y + 0.5f - y0;
            const float t = saturate((qx * ex + qy * ey) * inv);
            const float ddx = qx - ex * t, ddy = qy - ey * t;
            const float cov = saturate(r + 0.5f - std::sqrt(ddx * ddx + ddy * ddy)) * std::min(1.0f, r + 0.5f) * alpha;
            if (cov > 0.0f) itcPaintPx(L, x, y, cov, c);
        }
}

// Additive glow whose kernel reaches exactly zero at its edge.
inline void itcGlow(ItcLayers& L, float cx, float cy, float r, float amp) {
    if (r <= 0.3f || amp <= 0.003f) return;
    const int bx0 = std::max(0, (int)std::floor(cx - r)), bx1 = std::min(L.w - 1, (int)std::ceil(cx + r));
    const int by0 = std::max(0, (int)std::floor(cy - r)), by1 = std::min(L.h - 1, (int)std::ceil(cy + r));
    if (bx0 > bx1 || by0 > by1) return;
    const float ir2 = 1.0f / (r * r);
    L.glowAny = true;
    for (int y = by0; y <= by1; ++y) {
        float* g = L.G.row(y);
        const float qy = (float)y + 0.5f - cy;
        for (int x = bx0; x <= bx1; ++x) {
            const float qx = (float)x + 0.5f - cx;
            const float k = 1.0f - (qx * qx + qy * qy) * ir2;
            if (k > 0.0f) g[x] += amp * k * k * k;
        }
    }
}

// One impact: a cluster of round fireballs that flash, swell, are eaten into
// crescents and leave a spray of white specks.
//   b = seconds since impact, px = buffer pixels per design pixel at this depth
inline void itcBoom(ItcLayers& L, const ItcParams& P, float cx, float cy, float R, float b, float life,
                    uint32_t id, int fxFrame, float px) {
    if (b < 0.0f || b >= life * 1.3f || R < 0.4f) return;
    const float a01 = b / life;

    // the flash: one hard frame of white, then a quick falling glow
    const float fl = 1.0f - smoothstepf(0.0f, 0.11f, b);
    if (P.flash > 0.0f) {
        itcGlow(L, cx, cy, R * (2.2f + 1.0f * P.flash), 2.0f * fl * P.flash);
        const float g2 = 1.0f - saturate(a01 * 1.6f);
        itcGlow(L, cx, cy, R * 1.9f, 0.55f * g2 * g2 * P.flash);
    }

    const ItcRGB smokeDark = itcMix(P.shade, ItcRGB{ 0.16f, 0.14f, 0.16f }, 0.62f);
    const ItcRGB midBase = itcMix(P.hot, P.fire, 0.45f);
    const int nb = 3 + (int)(hash2(id, 51u) * 2.99f);
    const ItcRGB white = { 1.0f, 1.0f, 1.0f };
    for (int k = 0; k < nb; ++k) {
        const float bk = b - 0.045f * (float)k;
        if (bk < 0.0f) continue;
        const float lk = life * (0.85f + 0.3f * hash2(id + (uint32_t)k, 52u));
        const float ak = bk / lk;
        if (ak >= 1.0f) continue;
        const float grow = 1.0f - std::exp(-bk / 0.07f);
        const float Rk = R * (k == 0 ? 0.95f : 0.50f + 0.40f * hash2(id + (uint32_t)k, 53u)) * grow * (1.0f + 0.22f * ak);
        if (Rk < 0.5f) continue;
        const float oa = hash2(id + (uint32_t)k, 54u) * 6.2831853f;
        const float od = k == 0 ? 0.0f : R * (0.55f + 0.45f * hash2(id + (uint32_t)k, 55u)) * (0.55f + 0.45f * grow);
        const float bxc = cx + std::cos(oa) * od, byc = cy + std::sin(oa) * od - R * 0.30f * ak;
        // the hole that eats it into a crescent
        const float ha = hash2(id + (uint32_t)k, 56u) * 6.2831853f;
        const float Rh = Rk * 1.42f * smoothstepf(0.26f, 1.0f, ak);
        const float hxc = bxc + std::cos(ha) * Rk * 0.34f, hyc = byc + std::sin(ha) * Rk * 0.34f;

        float thH = 0.52f * (1.0f - 1.25f * ak), thM = 0.80f * (1.0f - 0.55f * ak);
        if (bk < 0.05f) { thH = 1.05f; thM = 1.05f; }                              // born white
        else if (bk < 0.20f && ((fxFrame + k) & 1)) { thH = 0.82f; thM = 1.05f; }  // and it flickers
        const float cool = smoothstepf(0.40f, 0.95f, ak);
        const ItcRGB deep = itcMix(P.fire, smokeDark, cool);
        const ItcRGB mid = itcMix(midBase, P.fire, cool);
        const ItcRGB hotc = itcMix(white, P.hot, saturate(bk / 0.12f));

        const float ext = Rk * 1.16f + 1.0f;
        const int bx0 = std::max(0, (int)std::floor(bxc - ext)), bx1 = std::min(L.w - 1, (int)std::ceil(bxc + ext));
        const int by0 = std::max(0, (int)std::floor(byc - ext)), by1 = std::min(L.h - 1, (int)std::ceil(byc + ext));
        if (bx0 > bx1 || by0 > by1) continue;
        const float inR = 1.0f / Rk;
        const uint32_t ns = id * 31u + (uint32_t)k * 7u + (uint32_t)(fxFrame / 2) * 131u;
        L.paintAny = true;
        for (int y = by0; y <= by1; ++y)
            for (int x = bx0; x <= bx1; ++x) {
                const float qx = (float)x + 0.5f - bxc, qy = (float)y + 0.5f - byc;
                const float d = std::sqrt(qx * qx + qy * qy);
                if (d > ext) continue;
                const float bump = (vnoise2(qx * inR * 2.4f + 40.0f, qy * inR * 2.4f + 40.0f, ns) - 0.5f) * 0.26f;
                const float q = d * inR / (1.0f + bump);
                float cov = saturate((1.0f - q) * Rk + 0.5f);
                if (cov <= 0.0f) continue;
                if (Rh > 0.5f) {
                    const float hx = (float)x + 0.5f - hxc, hy = (float)y + 0.5f - hyc;
                    cov *= 1.0f - saturate(Rh * (1.0f + bump) - std::sqrt(hx * hx + hy * hy) + 0.5f);
                    if (cov <= 0.0f) continue;
                }
                const float tm = saturate((thM - q) * Rk + 0.5f), th = saturate((thH - q) * Rk + 0.5f);
                const ItcRGB c = itcMix(itcMix(deep, mid, tm), hotc, th);
                itcPaintPx(L, x, y, cov, c);
            }
    }

    // white specks thrown clear
    const int nsp = (int)((5.0f + 6.0f * hash2(id, 61u)) * clampf(P.sparks, 0.0f, 4.0f) + 0.5f);
    if (a01 < 0.9f)
        for (int k = 0; k < nsp; ++k) {
            const uint32_t sid = id * 131u + (uint32_t)k * 2654435761u;
            const float ang = hash2(sid, 62u) * 6.2831853f;
            const float far = R * (0.8f + (1.2f + 2.4f * hash2(sid, 63u)) * (1.0f - std::exp(-b / 0.22f)));
            const float sx = cx + std::cos(ang) * far, sy = cy + std::sin(ang) * far + R * 0.9f * b * b;
            const float r = px * (0.9f + 1.4f * hash2(sid, 64u)) * (1.0f - a01 / 0.9f);
            const float tail = std::min(far * 0.12f, 4.0f * r) * std::exp(-b / 0.15f);
            itcCapsule(L, sx - std::cos(ang) * tail, sy - std::sin(ang) * tail, sx, sy, r, white);
        }
}

struct ItcStats {
    long long smokePx = 0, paintPx = 0, glowPx = 0;
    int flying = 0, booms = 0;
    bool any = false;
};

// Render one frame. src may be null (Effect Only). Writes every pixel of dst.
inline void itcRender(const ItcParams& P, const ItcCtx& C, const Img* src, const Img& dst, ItcStats* stats = nullptr) {
    const int w = dst.w, h = dst.h;
    if (w <= 0 || h <= 0 || !dst.base) return;
    const bool haveSrc = src && src->base && src->w > 0 && src->h > 0;
    auto passThrough = [&]() {
        for (int y = 0; y < h; ++y) {
            PF_Pixel* d = dst.row(y);
            if (haveSrc && P.composite != ITC_COMP_ONLY && y < src->h) {
                const int n = std::min(w, src->w);
                std::memcpy(d, src->row(y), sizeof(PF_Pixel) * (size_t)n);
                if (n < w) std::memset(d + n, 0, sizeof(PF_Pixel) * (size_t)(w - n));
            } else std::memset(d, 0, sizeof(PF_Pixel) * (size_t)w);
        }
    };
    if (stats) *stats = ItcStats();
    const float u = P.u;
    if (!(u >= 0.0f) || u > C.total || C.n <= 0) { passThrough(); return; }

    ItcLayers L;
    L.init(w, h);
    const float unit = C.unit;
    const float lightX = -0.53f, lightY = -0.85f;
    const float W0 = 3.9f * unit * clampf(P.width, 0.0f, 8.0f);
    const float life = C.trailLife;
    const float puff = clampf(P.puff, 0.0f, 3.0f);
    const float margin = 0.25f * (float)std::max(w, h);

    // ---- smoke: the recorded path of every missile ----
    if (life > 0.01f && W0 > 0.01f) {
        struct Samp { float x, y, r, a, z; };
        struct Stretch { float z; int first, count; };
        std::vector<Samp> samp;
        std::vector<Stretch> stretch;
        const float boil = (float)(P.fxFrame & 3) * 1.7f;
        const int kStretch = 14;
        for (int i = 0; i < C.n; ++i) {
            const ItcMissile& M = C.m[(size_t)i];
            const float uEnd = M.delay + M.flight * M.endS;
            const float uHead = std::min(u, uEnd);
            const float uTail = std::max(M.delay, u - life);
            if (uHead - uTail <= 1e-4f) continue;
            const int steps = std::min(360, std::max(2, (int)std::ceil((uHead - uTail) * 84.0f)));
            const float pf = 7.0f + 5.0f * hash2(M.id, 71u), pp = hash2(M.id, 72u) * 6.2831853f;
            const int first = (int)samp.size();
            for (int k = 0; k <= steps; ++k) {
                const float uu = uTail + (uHead - uTail) * (float)k / (float)steps;
                ItcV3 p;
                if (!itcPos(P, C, M, uu, p)) continue;
                float sx, sy, sc;
                itcProject(C, p, sx, sy, sc);
                if (sc > 1.0f) sc = std::pow(sc, 0.78f);   // near smoke swells less than the missile does
                const float age = u - uu, a01 = age / life;
                // old smoke drifts and curls a little
                const float dr = age * 5.0f * unit * sc * puff;
                sx += (vnoise1(uu * 3.1f, M.id + 81u) - 0.5f) * 2.0f * dr;
                sy += (vnoise1(uu * 3.1f + 50.0f, M.id + 83u) - 0.5f) * 2.0f * dr - age * 2.0f * unit * sc;
                // thin behind the nozzle, swelling as it ages, thinning as it dies
                const float lump = 0.5f + 0.5f * std::sin(6.2831853f * uu * pf + pp + boil);
                const float nz = vnoise1(uu * 23.0f, M.id + 85u);
                const float bumpy = 1.0f + puff * smoothstepf(0.02f, 0.25f, age) * (0.42f * (lump - 0.45f) + 0.34f * (nz - 0.5f));
                float r = W0 * sc * (0.30f + 0.70f * smoothstepf(0.0f, 0.14f, age)) * (1.0f + 0.85f * saturate(a01)) * bumpy;
                r *= 1.0f - 0.62f * smoothstepf(0.55f, 1.0f, a01);
                const float al = 1.0f - smoothstepf(0.80f, 1.0f, a01);
                // the oldest stretch breaks into separate puffs
                if (a01 > 0.58f) r *= smoothstepf(0.0f, 0.22f, nz * 0.6f + lump * 0.4f - (a01 - 0.58f) * 2.0f);
                samp.push_back({ sx, sy, std::max(r, 0.0f), al, p.z });
            }
            const int nS = (int)samp.size() - first;
            for (int k = 0; k + 1 < nS; k += kStretch) {
                const int cnt = std::min(kStretch, nS - 1 - k);
                stretch.push_back({ samp[(size_t)(first + k + cnt / 2)].z, first + k, cnt });
            }
        }
        // far smoke first, so near ribbons lie over it; ties keep launch order
        std::stable_sort(stretch.begin(), stretch.end(), [](const Stretch& a, const Stretch& b) { return a.z > b.z; });
        for (size_t si = 0; si < stretch.size(); ++si) {
            const Stretch& S = stretch[si];
            for (int k = 0; k < S.count; ++k) {
                const Samp& a = samp[(size_t)(S.first + k)];
                const Samp& b = samp[(size_t)(S.first + k + 1)];
                const bool off = (std::max(a.x, b.x) < -margin) || (std::min(a.x, b.x) > (float)w + margin) ||
                                 (std::max(a.y, b.y) < -margin) || (std::min(a.y, b.y) > (float)h + margin);
                if (!off) itcCone(L, a.x, a.y, a.r, a.a, b.x, b.y, b.r, b.a, lightX, lightY);
            }
            itcFlushStretch(L);
        }
        if (L.smokeAny && P.smokeLook == ITC_SMOKE_SOFT) {
            blurPlane(L.A, 1.7f * unit);
            blurPlane(L.B, 2.3f * unit);
        }
    }

    // ---- missiles, far ones first ----
    struct Head { float z; int i; };
    std::vector<Head> order;
    order.reserve((size_t)C.n);
    for (int i = 0; i < C.n; ++i) {
        const ItcMissile& M = C.m[(size_t)i];
        const float uEnd = M.delay + M.flight * M.endS;
        if (u < M.delay || u >= uEnd) continue;
        ItcV3 p;
        if (!itcPos(P, C, M, u, p)) continue;
        order.push_back({ p.z, i });
    }
    std::sort(order.begin(), order.end(), [](const Head& a, const Head& b) { return a.z != b.z ? a.z > b.z : a.i < b.i; });
    const ItcRGB ink = { 0.10f, 0.11f, 0.15f };
    const ItcRGB nose = itcMix(P.fire, ItcRGB{ 0.75f, 0.10f, 0.08f }, 0.5f);
    for (size_t oi = 0; oi < order.size(); ++oi) {
        const ItcMissile& M = C.m[(size_t)order[oi].i];
        ItcV3 p, q;
        itcPos(P, C, M, u, p);
        float hx, hy, sc, bx, by, sc2;
        itcProject(C, p, hx, hy, sc);
        const float back = std::max(u - 0.02f, M.delay);
        itcPos(P, C, M, back, q);
        itcProject(C, q, bx, by, sc2);
        float dx = hx - bx, dy = hy - by;
        const float dl = std::sqrt(dx * dx + dy * dy);
        if (dl < 1e-3f) { dx = 1.0f; dy = 0.0f; } else { dx /= dl; dy /= dl; }
        // a missile that misses burns out at the end of its run
        const float s = (u - M.delay) / M.flight;
        const float burn = M.miss ? 1.0f - smoothstepf(M.endS - 0.3f, M.endS, s) : 1.0f;
        const float len = 11.0f * unit * sc * M.size * clampf(P.missileSize, 0.0f, 8.0f);
        const float rb = len * 0.17f;
        const float tx = hx - dx * len, ty = hy - dy * len;
        if (stats) ++stats->flying;
        if (len >= 3.5f) {
            const float ol = std::max(0.7f, 0.16f * rb);
            if (len >= 13.0f) {   // fins, only when it is close enough to see them
                const float fx = -dy * rb * 2.5f, fy = dx * rb * 2.5f;
                const float f0x = tx + dx * len * 0.16f, f0y = ty + dy * len * 0.16f;
                itcCapsule(L, f0x - fx, f0y - fy, f0x + fx, f0y + fy, rb * 0.42f + ol, ink);
                itcCapsule(L, f0x - fx, f0y - fy, f0x + fx, f0y + fy, rb * 0.42f, itcMix(P.body, ink, 0.45f));
            }
            itcCapsule(L, tx, ty, hx, hy, rb + ol, ink);
            itcCapsule(L, tx, ty, hx, hy, rb, P.body);
            itcCapsule(L, hx - dx * len * 0.24f, hy - dy * len * 0.24f, hx, hy, rb * 0.94f, nose);
            if (rb > 2.0f)        // a line of shade along the belly
                itcCapsule(L, tx - lightX * rb * 0.5f, ty - lightY * rb * 0.5f,
                           hx - dx * len * 0.3f - lightX * rb * 0.5f, hy - dy * len * 0.3f - lightY * rb * 0.5f,
                           rb * 0.36f, itcMix(P.body, ink, 0.35f));
        }
        const float gl = clampf(P.glow, 0.0f, 4.0f) * burn;
        if (gl > 0.0f) {
            const float flick = 0.82f + 0.36f * hash2(M.id, 91u + (uint32_t)P.fxFrame);
            const float gr = std::max(len * 0.85f, 2.6f * unit) * flick;
            const float ex = tx - dx * rb, ey = ty - dy * rb;
            itcGlow(L, ex, ey, gr * (0.6f + 0.6f * gl), 1.5f * gl);
            itcGlow(L, ex - dx * gr * 0.5f, ey - dy * gr * 0.5f, gr * 0.6f, 0.9f * gl);
        }
    }

    // ---- impacts ----
    if (P.booms) {
        for (int i = 0; i < C.n; ++i) {
            const ItcMissile& M = C.m[(size_t)i];
            if (M.miss) continue;
            const float uDet = itcDetonation(M);
            if (u < uDet) continue;
            const float b = std::max(P.uFx - uDet, 0.0f);
            if (b >= M.boomLife * 1.3f) continue;
            ItcV3 p;
            if (!itcPos(P, C, M, uDet, p)) continue;
            float sx, sy, sc;
            itcProject(C, p, sx, sy, sc);
            const float R = 24.0f * unit * std::pow(sc, 0.85f) * M.boomR * clampf(P.boomSize, 0.0f, 8.0f);
            itcBoom(L, P, sx, sy, R, b, M.boomLife, M.id, P.fxFrame, unit * sc);
            if (stats) ++stats->booms;
        }
    }

    if (!L.smokeAny && !L.paintAny && !L.glowAny) { passThrough(); return; }
    if (stats) stats->any = true;

    // ---- composite ----
    const float op = clampf(P.smokeOpacity, 0.0f, 1.0f);
    const int mode = P.composite;
    long long nSmoke = 0, nPaint = 0, nGlow = 0;
    for (int y = 0; y < h; ++y) {
        PF_Pixel* d = dst.row(y);
        const PF_Pixel* sp = (haveSrc && y < src->h) ? src->row(y) : nullptr;
        const float* A = L.A.row(y); const float* B = L.B.row(y);
        const float* PR = L.PR.row(y); const float* PG = L.PG.row(y); const float* PB = L.PB.row(y); const float* PA = L.PA.row(y);
        const float* G = L.G.row(y);
        for (int x = 0; x < w; ++x) {
            PF_Pixel s; s.alpha = 0; s.red = 0; s.green = 0; s.blue = 0;
            if (sp && x < src->w && mode != ITC_COMP_ONLY) s = sp[x];
            const float sa = saturate(A[x]) * op, pa = PA[x], g = G[x];
            if (sa <= 0.002f && pa <= 0.002f && g <= 0.004f) { d[x] = s; continue; }
            float ea = 0.0f, er = 0.0f, eg = 0.0f, eb = 0.0f;       // premultiplied effect
            if (sa > 0.002f) {
                const float lit = saturate(B[x] / std::max(A[x], 1e-4f));
                ea = sa;
                er = lerpf(P.shade.r, P.smoke.r, lit) * sa;
                eg = lerpf(P.shade.g, P.smoke.g, lit) * sa;
                eb = lerpf(P.shade.b, P.smoke.b, lit) * sa;
                ++nSmoke;
            }
            if (pa > 0.002f) {
                const float k = 1.0f - pa;
                er = PR[x] + er * k; eg = PG[x] + eg * k; eb = PB[x] + eb * k; ea = pa + ea * k;
                ++nPaint;
            }
            if (g > 0.004f) {
                er += P.flame.r * g; eg += P.flame.g * g; eb += P.flame.b * g;
                // a hot core goes to white rather than to a flat clipped colour
                const float wv = saturate(g - 1.0f) * 0.8f;
                er += wv; eg += wv; eb += wv;
                ea = std::max(ea, saturate(g));
                ++nGlow;
            }
            const float a0 = s.alpha / 255.0f;
            if (mode == ITC_COMP_ADD) {
                d[x].alpha = to8(std::max(a0, ea));
                d[x].red = to8(s.red / 255.0f * a0 + er);
                d[x].green = to8(s.green / 255.0f * a0 + eg);
                d[x].blue = to8(s.blue / 255.0f * a0 + eb);
                if (d[x].alpha > 0 && a0 < 0.999f) {       // back to straight alpha
                    const float ia = 255.0f / (float)d[x].alpha;
                    d[x].red = to8x(d[x].red * ia); d[x].green = to8x(d[x].green * ia); d[x].blue = to8x(d[x].blue * ia);
                }
                continue;
            }
            ea = saturate(ea);
            const float k = a0 * (1.0f - ea), oa = ea + k;
            if (oa <= 1e-4f) { d[x].alpha = 0; d[x].red = 0; d[x].green = 0; d[x].blue = 0; continue; }
            d[x].alpha = to8(oa);
            d[x].red = to8((er + s.red / 255.0f * k) / oa);
            d[x].green = to8((eg + s.green / 255.0f * k) / oa);
            d[x].blue = to8((eb + s.blue / 255.0f * k) / oa);
        }
    }
    if (stats) { stats->smokePx = nSmoke; stats->paintPx = nPaint; stats->glowPx = nGlow; }
}

// Volley time and held drawings from the clock.
//   elapsed  seconds since the volley's Start Time (Auto) or Progress x total (Manual)
//   frameDur seconds per frame;  held  ITC_HELD_*
inline void itcHold(float elapsed, float frameDur, int held, float& u, float& uFx, int& fxFrame) {
    const float fd = frameDur > 1e-5f ? frameDur : 1.0f / 24.0f;
    const int nMove = held == ITC_HELD_2 ? 2 : (held == ITC_HELD_3 ? 3 : 1);
    const int nFx = held == ITC_HELD_MIXED ? 2 : nMove;
    if (elapsed < 0.0f) { u = uFx = -1.0f; fxFrame = 0; return; }
    const float fi = std::floor(elapsed / fd + 1e-3f);
    // on 1s the flight is simply the clock (so it stays smooth at any frame rate)
    u = nMove == 1 ? elapsed : std::floor(fi / (float)nMove) * (float)nMove * fd;
    fxFrame = (int)std::floor(fi / (float)nFx);
    uFx = nFx == 1 ? elapsed : (float)fxFrame * (float)nFx * fd;
}


// ------------------------------------------------------------ the clock ----
// What the plugin's Timing controls say, turned into the volleys to draw. With
// Repeat on, the volley before the current one is still drawn while its smoke
// is on screen, so a repeat never cuts a trail off.
struct ItcClock {
    bool   manual = false;
    float  progress = 0.5f;                        // 0..1 (Manual)
    double now = 0.0, start = 0.0, repeat = 0.0;   // seconds (Auto); repeat 0 = once
    float  frameDur = 1.0f / 24.0f;
    int    held = ITC_HELD_MIXED;
    uint32_t seed = 0;
    float  wander = 0.0f;                          // Target Wander, 0..1
};

struct ItcVolley { ItcParams P; ItcCtx C; double t0 = 0.0; };

// targetAt(double seconds, float& x, float& y): the Target Point at a layer
// time, buffer pixels. Fills out[0..n), oldest first; returns n (0, 1 or 2).
template <class TargetAt>
inline int itcVolleys(const ItcParams& base, const ItcClock& K, TargetAt&& targetAt, ItcVolley out[2]) {
    int n = 0;
    auto add = [&](double t0, float elapsed, uint32_t vi) {
        ItcVolley& V = out[n];
        V.P = base;
        V.P.seed = K.seed * 7919u + 5u + vi * 104729u;      // every volley flies differently
        itcBuild(V.P, V.C);
        if (K.manual) elapsed = saturate(K.progress) * V.C.total;
        itcHold(elapsed, K.frameDur, K.held, V.P.u, V.P.uFx, V.P.fxFrame);
        if (!(V.P.u >= 0.0f) || V.P.u > V.C.total) return;
        // Manual: the target's past, as if the volley had played at normal speed up to now
        V.t0 = K.manual ? K.now - (double)V.P.u : t0;
        const int N = 40;
        ItcTrack& T = V.P.track;
        T.u0 = -1.0f;                                       // room for Chase Lag before launch
        T.du = (V.C.window + 1.2f) / (float)N;
        T.x.resize((size_t)N + 1); T.y.resize((size_t)N + 1);
        for (int k = 0; k <= N; ++k) {
            const double tAbs = V.t0 + (double)(T.u0 + T.du * (float)k);
            float x = base.tx, y = base.ty;
            targetAt(tAbs, x, y);
            if (K.wander > 0.0f) {
                float dx, dy;
                itcWander((float)tAbs, K.wander, base.W, base.H, dx, dy);
                x += dx; y += dy;
            }
            T.x[(size_t)k] = x; T.y[(size_t)k] = y;
        }
        ++n;
    };
    if (K.manual) { add(0.0, 0.0f, 0u); return n; }
    const double elapsed = K.now - K.start;
    if (elapsed < 0.0) return 0;
    if (K.repeat > 0.02) {
        const double vi = std::floor(elapsed / K.repeat + 1e-9);
        const double e = elapsed - vi * K.repeat;
        if (vi >= 1.0) add(K.start + (vi - 1.0) * K.repeat, (float)(e + K.repeat), (uint32_t)(vi - 1.0));
        add(K.start + vi * K.repeat, (float)e, (uint32_t)vi);
    } else add(K.start, (float)elapsed, 0u);
    return n;
}

// Draw the volleys, oldest underneath. Writes every pixel of dst.
inline void itcRenderVolleys(const ItcParams& base, const ItcVolley* V, int n, const Img* src, const Img& dst,
                             ItcStats* stats = nullptr) {
    if (n <= 0) {
        ItcParams q = base; q.u = -1.0f;
        ItcCtx c;
        itcRender(q, c, src, dst, stats);
        return;
    }
    if (n == 1) { itcRender(V[0].P, V[0].C, src, dst, stats); return; }
    std::vector<PF_Pixel> scratch((size_t)dst.w * (size_t)dst.h);
    Img mid;
    mid.base = scratch.data(); mid.w = dst.w; mid.h = dst.h;
    mid.rowbytes = (int)(sizeof(PF_Pixel) * (size_t)dst.w);
    ItcStats a, b;
    itcRender(V[0].P, V[0].C, src, mid, &a);
    ItcParams top = V[1].P;
    if (top.composite == ITC_COMP_ONLY) top.composite = ITC_COMP_OVER;   // over the older volley, not over the input
    itcRender(top, V[1].C, &mid, dst, &b);
    if (stats) {
        stats->smokePx = a.smokePx + b.smokePx; stats->paintPx = a.paintPx + b.paintPx; stats->glowPx = a.glowPx + b.glowPx;
        stats->flying = a.flying + b.flying; stats->booms = a.booms + b.booms; stats->any = a.any || b.any;
    }
}

} // namespace ztitano
