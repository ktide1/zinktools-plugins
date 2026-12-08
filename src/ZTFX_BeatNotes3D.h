/*
 * ZTFX_BeatNotes3D.h — a rhythm-game note highway that lives in comp 3D.
 *
 * WHAT IT IS
 *
 *   A beat clock (BPM, offset, subdivision) lays out steps in time. A seeded
 *   pattern decides which steps carry a note and in which of up to four lanes.
 *   Every note has ONE authoritative number, its hit time. Everything drawn is a
 *   function of (hit time - song time):
 *
 *        > 0   the note is on the highway, at  u = 1 - (hit - now) / approach
 *              along a straight lane from far depth to the judgement line
 *              (linear scroll, the way real rhythm games place notes: position
 *              is interpolated from the clock, never integrated per frame);
 *        = 0   it is exactly on its receptor;
 *        < 0   it has resolved: shock ring, spark shards, flash, receptor pulse,
 *              all aged by (now - hit).
 *
 *   Nothing is simulated and nothing is remembered between frames, so scrubbing
 *   backwards is exact and the burst lands on the beat by construction.
 *
 * THREE DEPTH LAYERS, ONE SORT
 *
 *   far field   small notes scattered in a depth slab behind the subject,
 *               drifting toward the lens, fogged and desaturated;
 *   playfield   lanes, receptors, travelling notes, bursts;
 *   fly-bys     huge notes that cross the lens, heavily defocused.
 *
 *   All three become "instances" (a shape on a plane in world space), are sorted
 *   back to front by camera depth and drawn once. Defocus and glow are ANALYTIC:
 *   every shape is a signed distance field in its own plane, so depth of field is
 *   a wider edge ramp and glow is a falloff of the same distance. There is no
 *   full-frame blur anywhere, which is why a 1080p frame stays cheap and why a
 *   note can be out of focus by its own distance rather than by its layer's.
 *
 * WHY A PLANE AND NOT A BILLBOARD
 *
 *   Each pixel under an instance casts the camera ray onto the instance's plane
 *   and evaluates the shape there. Orbit the camera and a note foreshortens to a
 *   sliver; tilt the notes flat and they lie on the highway. A sprite would do
 *   neither.
 *
 * Distinct from ZT Arrow Volley (ballistic arrows that land and stick), ZT Splat
 * Rhythm (paint splats per beat) and ZT Echo Rings (sonar ribbons round a
 * subject): none of those has lanes, an approach, or a judgement moment.
 */

#ifndef ZTFX_BEATNOTES3D_H
#define ZTFX_BEATNOTES3D_H

#include "ZTFX_Geo3D.h"

#include <algorithm>
#include <vector>

namespace ztfx {

enum { BN3_PLAY_AUTO = 1, BN3_PLAY_PROGRESS, BN3_PLAY_LOOP };
enum { BN3_SH_ARROW = 1, BN3_SH_CHEVRON, BN3_SH_RING, BN3_SH_DIAMOND, BN3_SH_BAR,
       BN3_SH_MIX, BN3_SH_SHOCK = 20, BN3_SH_FLASH };
enum { BN3_AL_LDUR = 1, BN3_AL_DRUL, BN3_AL_UP, BN3_AL_TRAVEL };
enum { BN3_STYLE_RANDOM = 1, BN3_STYLE_STAIRS, BN3_STYLE_ZIGZAG, BN3_STYLE_MIRROR };
enum { BN3_LAY_HIGHWAY = 1, BN3_LAY_EYEROW };
enum { BN3_FLY_LENS = 1, BN3_FLY_CORNER };
enum { BN3_COL_LANE = 1, BN3_COL_RAINBOW, BN3_COL_SINGLE };
enum { BN3_MAN_OFF = 1, BN3_MAN_ALL, BN3_MAN_L1, BN3_MAN_L2, BN3_MAN_L3, BN3_MAN_L4 };

struct BeatNotes3DParams {
    CamAE cam;
    float ds = 1.0f;                    // downsample, for internal pixel constants
    float time = 0.0f;                  // layer time, seconds

    /* beat clock */
    int   playMode = BN3_PLAY_AUTO;
    float progress = 0.0f;              // 0..1 of the song, Progress mode
    float songBeats = 32.0f;            // song / loop length
    float bpm = 120.0f;
    float beatOffset = 0.0f;            // seconds
    int   subdivision = 2;              // 1 quarter, 2 eighth, 3 triplet, 4 sixteenth
    float approachBeats = 2.0f;

    /* pattern */
    int   lanes = 4;
    float density = 0.55f;
    float chord = 0.15f;
    float holdBeats = 1.0f;             // tail length of a Bar note
    int   style = BN3_STYLE_RANDOM;
    int   manualMode = BN3_MAN_OFF;
    float manualTime = 1.0f;            // seconds on the song clock

    /* note shape */
    int   shape = BN3_SH_ARROW;
    int   arrowLayout = BN3_AL_DRUL;
    float noteSize = 190.0f;            // px across at the judgement line
    float thickness = 0.22f;            // tube radius, fraction of half-size
    float coreWidth = 0.60f;
    float bevel = 0.5f;
    float outline = 0.2f;
    float chroma = 3.0f;                // px
    float tilt = 0.0f;                  // deg: 0 upright, 90 flat on the highway
    float approachRing = 3.0f;          // start scale of a Target Ring's approach ring

    /* highway */
    int   layout = BN3_LAY_HIGHWAY;
    float jx = 960.0f, jy = 820.0f, jz = 0.0f;
    float spacing = 240.0f;
    float hwLength = 2600.0f;
    float pitch = 8.0f;
    float yaw = 0.0f;
    float eyeX = 960.0f, eyeY = 430.0f;

    /* receptors and beams */
    bool  receptors = true;
    float receptorPulse = 0.6f;
    float rowPop = 1.0f;
    bool  beams = true;
    float beamBright = 0.35f;

    /* hit burst */
    bool  burst = true;
    float burstBeats = 0.6f;
    float ringSize = 2.2f;              // x note size
    int   sparks = 10;
    float flash = 0.7f;

    /* far field */
    bool  farOn = true;
    int   farCount = 26;
    float farSize = 150.0f;
    float farNear = 900.0f, farFar = 4200.0f;
    float farDrift = 500.0f;            // px / second toward the lens
    float farBright = 0.60f;
    float farDesat = 0.55f;

    /* fly-bys */
    bool  flyOn = true;
    int   flyMode = BN3_FLY_LENS;
    int   flyShape = BN3_SH_CHEVRON;
    float flyEvery = 2.0f;              // beats
    float flySize = 520.0f;
    float flySpread = 0.8f;
    float flyTumble = 35.0f;
    float flyBlur = 14.0f;              // px

    /* colour and glow */
    int   colMode = BN3_COL_RAINBOW;
    float laneCol[4][3] = { {1.0f, 0.27f, 0.78f}, {0.24f, 0.78f, 1.0f},
                            {0.75f, 1.0f, 0.27f}, {1.0f, 0.59f, 0.20f} };
    float rainbowSpread = 0.6f;
    float rainbowDrift = 0.25f;
    float glow = 0.9f;
    float glowRadius = 0.6f;            // fraction of half-size... of note size
    float opacity = 1.0f;

    /* depth */
    float fogCol[3] = { 0.08f, 0.12f, 0.24f };
    float fog = 0.45f;
    bool  dof = true;
    float focus = 0.0f;
    float dofAmount = 4.0f;             // px of blur per 1000 px of depth

    /* combo */
    bool  combo = false;
    float comboX = 960.0f, comboY = 150.0f;
    float comboSize = 90.0f;

    uint32_t seed = 7;
};

struct BN3Stats {
    int   combo = 0;        // notes resolved so far
    int   onHighway = 0;    // notes travelling this frame
    int   bursts = 0;       // bursts alive this frame
    int   instances = 0;
    float songTime = 0.0f;
};

struct BN3Clock {
    float tl = 0;           // song time measured from the first step
    float beatLen = 0.5f;
    float stepLen = 0.25f;
    int   sub = 2;
    int   loopSteps = 0;    // > 0: the pattern repeats with this period
};

inline BN3Clock bn3Clock(const BeatNotes3DParams& P) {
    BN3Clock c;
    c.beatLen = 60.0f / clampf(P.bpm, 20.0f, 400.0f);
    c.sub = std::max(1, std::min(4, P.subdivision));
    c.stepLen = c.beatLen / (float)c.sub;
    const float songSec = std::max(1.0f, P.songBeats) * c.beatLen;
    const float T = (P.playMode == BN3_PLAY_PROGRESS)
                  ? clampf(P.progress, 0.0f, 1.0f) * songSec : P.time;
    c.tl = T - P.beatOffset;
    c.loopSteps = (P.playMode == BN3_PLAY_LOOP)
                ? std::max(1, (int)(std::max(1.0f, P.songBeats) * (float)c.sub + 0.5f)) : 0;
    return c;
}

// Which lanes carry a note on step k (bitmask). The pattern is a pure function
// of (seed, k): on-beat steps are likelier than off-beat ones, so lowering
// Density thins the syncopation before it thins the pulse.
inline int bn3StepLanes(const BeatNotes3DParams& P, const BN3Clock& c, int k, int n) {
    if (k < 0 || n < 1) return 0;
    const int kk = c.loopSteps > 0 ? k % c.loopSteps : k;
    const uint32_t s = P.seed * 0x9E3779B1u + (uint32_t)kk * 2246822519u;
    const float d = saturate(P.density);
    const bool onBeat = (kk % c.sub) == 0;
    const float p = d >= 0.999f ? 1.0f : (onBeat ? std::sqrt(d) : d * d);
    if (hash1(s + 11u) >= p) return 0;
    int lane = 0;
    switch (P.style) {
        case BN3_STYLE_STAIRS: lane = kk % n; break;
        case BN3_STYLE_ZIGZAG: {
            const int per = std::max(1, 2 * (n - 1));
            const int m = kk % per;
            lane = m < n ? m : per - m;
        } break;
        default: lane = std::min(n - 1, (int)(hash1(s + 12u) * (float)n)); break;
    }
    int mask = 1 << lane;
    if (P.style == BN3_STYLE_MIRROR) mask |= 1 << (n - 1 - lane);
    if (n > 1 && hash1(s + 13u) < saturate(P.chord)) {
        const int other = (lane + 1 + std::min(n - 2, (int)(hash1(s + 14u) * (float)(n - 1)))) % n;
        mask |= 1 << other;
    }
    return mask;
}

// Notes resolved at or before the current song time. Monotone in the clock.
inline int bn3ComboAt(const BeatNotes3DParams& P) {
    const BN3Clock c = bn3Clock(P);
    const int n = std::max(1, std::min(4, P.lanes));
    if (c.tl < 0.0f) return 0;
    const int kMax = std::min(20000, (int)std::floor(c.tl / c.stepLen + 1e-4f));
    int count = 0;
    for (int k = 0; k <= kMax; ++k) {
        int m = bn3StepLanes(P, c, k, n);
        while (m) { count += m & 1; m >>= 1; }
    }
    if (P.manualMode != BN3_MAN_OFF && (P.manualTime - P.beatOffset) <= c.tl)
        count += (P.manualMode == BN3_MAN_ALL) ? n : 1;
    return count;
}

/* ------------------------------------------------------------------ shapes */

inline float bn3SegD(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay;
    const float qx = px - ax, qy = py - ay;
    const float t = clampf((qx * vx + qy * vy) / (vx * vx + vy * vy + 1e-9f), 0.0f, 1.0f);
    const float dx = qx - vx * t, dy = qy - vy * t;
    return std::sqrt(dx * dx + dy * dy);
}

// Intersection of two half-spaces as a distance: exact outside the corner too
// (plain max() under-reads there and the glow grows a spike along the bisector).
inline float bn3Box(float a, float b) {
    const float ua = std::max(a, 0.0f), ub = std::max(b, 0.0f);
    return std::sqrt(ua * ua + ub * ub) + std::min(std::max(a, b), 0.0f);
}

// One arm of a mitred V, in coordinates folded about x = 0 (ax = |x|) with the
// apex of the centre line at the origin. (dx, dy) is the arm's unit direction,
// len its length, hw its half-width. The far end is cut square; at the fold the
// two mirrored arms meet in a sharp outer tip and a sharp inner notch.
inline float bn3Arm(float ax, float qy, float dx, float dy, float len, float hw) {
    const float along = ax * dx + qy * dy;
    const float perp  = ax * dy - qy * dx;          // > 0 on the outer side
    // beyond the outer tip the nearest point is the tip itself
    if (perp > hw && ax - dy * (perp - hw) < 0.0f) {
        const float ty = qy + hw / dx;
        return std::sqrt(ax * ax + ty * ty);
    }
    return bn3Box(std::fabs(perp) - hw, along - len);
}

/*
 * Signed distance to the SURFACE of the neon tube (negative inside), in local
 * units where the shape fits a unit circle and "up" is -y. `tw` returns the
 * tube radius used, so the shader can turn distance into a 0..1 position
 * across the tube (edge .. spine).
 */
inline float bn3Edge(int shape, float x, float y, float th, float approach, float& tw) {
    tw = th;
    switch (shape) {
        // Arrow and chevron are MITRED bands, not round capsules: the head is
        // two straight arms meeting in a point and cut square at the ends, the
        // way the reference's block arrows are drawn. |x| folds the two arms
        // into one, which is what makes the inner and outer corners sharp.
        case BN3_SH_ARROW: {
            const float ax = std::fabs(x);
            const float head = bn3Arm(ax, y + 0.84f, 0.6958f, 0.7183f, 0.891f, th);
            const float stem = bn3Box(ax - th, std::fabs(y - 0.12f) - 0.72f);
            return std::min(head, stem);
        }
        case BN3_SH_CHEVRON: {
            tw = th * 1.7f;
            return bn3Arm(std::fabs(x), y + 0.40f, 0.6971f, 0.7170f, 1.004f, tw);
        }
        case BN3_SH_RING: {
            const float r = std::sqrt(x * x + y * y);
            float d = std::fabs(r - 0.80f) - th;
            d = std::min(d, std::fabs(r - 0.44f) - th * 0.8f);
            d = std::min(d, r - 0.15f);
            if (approach > 0.0f) d = std::min(d, std::fabs(r - approach) - th * 0.4f);
            return d;
        }
        case BN3_SH_DIAMOND: {
            const float m = std::fabs(x) + std::fabs(y);
            float d = std::fabs(m - 0.92f) * 0.7071f - th;
            d = std::min(d, (m - 0.32f) * 0.7071f);
            return d;
        }
        case BN3_SH_BAR: {
            tw = th * 1.5f;
            return bn3SegD(x, y, -0.85f, 0.0f, 0.85f, 0.0f) - tw;
        }
        case BN3_SH_SHOCK: {
            const float r = std::sqrt(x * x + y * y);
            return std::fabs(r - 0.80f) - th;
        }
        default: {                                  // BN3_SH_FLASH: glow only
            tw = 0.05f;
            return std::sqrt(x * x + y * y) - 0.05f;
        }
    }
}

inline void bn3Hue(float h, float& r, float& g, float& b) {
    const float f = fractf(h) * 6.0f;
    r = saturate(std::fabs(f - 3.0f) - 1.0f);
    g = saturate(2.0f - std::fabs(f - 2.0f));
    b = saturate(2.0f - std::fabs(f - 4.0f));
}

/* --------------------------------------------------------------- instances */

struct BN3Inst {
    V3    pos;
    V3    U = V3(1, 0, 0), V = V3(0, 1, 0);   // unit, orthogonal: the note's plane
    float half = 50.0f;       // world units per local unit
    float squash = 1.0f;      // local x scale, for the flip-in
    float rot = 0.0f;         // in-plane rotation, radians
    int   shape = BN3_SH_ARROW;
    float th = 0.16f;
    float approach = 0.0f;
    float cr = 1, cg = 1, cb = 1;
    bool  rainbow = false;
    float hue0 = 0.0f;
    float alpha = 1.0f;
    float coreMul = 1.0f;
    float reach = 0.6f;       // glow extent beyond the tube, local units
    float glowAmt = 0.9f;
    float blurPx = 0.0f;
    float fogF = 0.0f;
    float desat = 0.0f;
    float depth = 0.0f;       // sort key
    int   order = 0;          // tie-break, keeps the sort deterministic
};

inline void bn3DrawInst(const BeatNotes3DParams& P, const BN3Inst& I, float hueTime,
                        int w, int h, Plane& R, Plane& G, Plane& B, Plane& A) {
    const CamAE& cam = P.cam;
    if (I.alpha <= 0.003f || I.half <= 0.01f) return;
    const P3 pc = g3Project(cam, I.pos);
    if (!pc.ok) return;
    const float pxLocal = 1.0f / (pc.scale * I.half);      // local units per px
    if (pxLocal > 2.0f) return;                            // sub-pixel speck
    const float aa = 0.75f * pxLocal;
    const float soft = std::max(aa, std::min(I.blurPx * pxLocal, 1.6f));
    const float th = I.th;
    const float reach = std::max(0.02f, I.reach);
    const float chromaL = std::min(0.25f, std::max(0.0f, P.chroma) * pxLocal);
    const bool  useChroma = chromaL > 0.25f * pxLocal && I.shape != BN3_SH_FLASH;

    // Everything the kernel can touch: the unit shape, its tube, an approach
    // ring if there is one, the glow, the defocus ramp and the colour split.
    float shapeR = 1.0f + th * 1.7f;
    if (I.approach > 0.0f) shapeR = std::max(shapeR, I.approach + th);
    const float ext = shapeR + reach + soft + chromaL;
    const float extW = ext * I.half;

    int xa = 0, xb = w - 1, ya = 0, yb = h - 1;
    {
        const V3 c0 = I.pos - I.U * extW - I.V * extW, c1 = I.pos + I.U * extW - I.V * extW;
        const V3 c2 = I.pos + I.U * extW + I.V * extW, c3 = I.pos - I.U * extW + I.V * extW;
        const P3 q0 = g3Project(cam, c0), q1 = g3Project(cam, c1);
        const P3 q2 = g3Project(cam, c2), q3 = g3Project(cam, c3);
        // A corner behind the lens (a fly-by mid-pass) has no projection; the
        // box is then the whole frame and the per-pixel ray test does the work.
        if (q0.ok && q1.ok && q2.ok && q3.ok) {
            const float minx = std::min(std::min(q0.x, q1.x), std::min(q2.x, q3.x));
            const float maxx = std::max(std::max(q0.x, q1.x), std::max(q2.x, q3.x));
            const float miny = std::min(std::min(q0.y, q1.y), std::min(q2.y, q3.y));
            const float maxy = std::max(std::max(q0.y, q1.y), std::max(q2.y, q3.y));
            if (maxx < 0.0f || maxy < 0.0f || minx > (float)w || miny > (float)h) return;
            xa = std::max(0, (int)std::floor(minx) - 1);
            xb = std::min(w - 1, (int)std::ceil(maxx) + 1);
            ya = std::max(0, (int)std::floor(miny) - 1);
            yb = std::min(h - 1, (int)std::ceil(maxy) + 1);
        }
    }
    if (xa > xb || ya > yb) return;

    const V3 E(cam.px, cam.py, cam.pz);
    const V3 N = g3Cross(I.U, I.V);
    const float num = g3Dot(I.pos - E, N);
    const float invHalf = 1.0f / I.half;
    const float cr_ = std::cos(I.rot), sr_ = std::sin(I.rot);
    const float invSq = 1.0f / std::max(0.02f, I.squash);
    const float invDist = 1.0f / cam.dist;
    const float ext2 = ext * ext;

    // Depth fog pulls the colour toward the fog tint and thins the note;
    // desaturation is the far field's own dimming.
    const float fogF = saturate(I.fogF);
    const float alpha = I.alpha * (1.0f - 0.7f * fogF);
    const float heat = 0.96f * I.coreMul * (1.0f - 0.5f * fogF);
    const float coreW = clampf(P.coreWidth, 0.02f, 0.98f);
    const float bevel = saturate(P.bevel);
    const float outline = saturate(P.outline);
    const float sN = std::min(1.0f, soft / std::max(0.01f, th));
    const float hueT = hueTime * P.rainbowDrift + I.hue0;

#pragma omp parallel for schedule(dynamic, 8) if ((yb - ya) > 48)
    for (int y = ya; y <= yb; ++y) {
        float* rr = R.row(y); float* gg = G.row(y);
        float* bb = B.row(y); float* aa_ = A.row(y);
        const float cv = ((float)y + 0.5f - cam.cy) * invDist;
        for (int x = xa; x <= xb; ++x) {
            const float cu = ((float)x + 0.5f - cam.cx) * invDist;
            const V3 dir(cu * cam.xx + cv * cam.yx + cam.zx,
                         cu * cam.xy + cv * cam.yy + cam.zy,
                         cu * cam.xz + cv * cam.yz + cam.zz);
            const float den = g3Dot(dir, N);
            if (std::fabs(den) < 1e-7f) continue;
            const float t = num / den;
            if (t <= 0.02f) continue;
            const V3 hit = E + dir * t - I.pos;
            const float lx = g3Dot(hit, I.U) * invHalf;
            const float ly = g3Dot(hit, I.V) * invHalf;
            if (lx * lx + ly * ly > ext2) continue;

            float e[3], tw = th;
            {
                const float qx = (cr_ * lx + sr_ * ly) * invSq, qy = -sr_ * lx + cr_ * ly;
                e[1] = bn3Edge(I.shape, qx, qy, th, I.approach, tw);
            }
            if (e[1] > reach + soft + chromaL) continue;
            if (useChroma) {
                const float ax = lx - chromaL, bx = lx + chromaL;
                e[0] = bn3Edge(I.shape, (cr_ * ax + sr_ * ly) * invSq, -sr_ * ax + cr_ * ly,
                               th, I.approach, tw);
                e[2] = bn3Edge(I.shape, (cr_ * bx + sr_ * ly) * invSq, -sr_ * bx + cr_ * ly,
                               th, I.approach, tw);
            } else {
                e[0] = e[2] = e[1];
            }

            float base[3] = { I.cr, I.cg, I.cb };
            if (I.rainbow) {
                bn3Hue(hueT + P.rainbowSpread * (lx * 0.30f + ly * 0.22f),
                       base[0], base[1], base[2]);
            }
            if (I.desat > 0.0f || fogF > 0.0f) {
                const float lum = 0.30f * base[0] + 0.59f * base[1] + 0.11f * base[2];
                for (int c = 0; c < 3; ++c) {
                    base[c] = lerpf(base[c], lum, saturate(I.desat));
                    base[c] = lerpf(base[c], lerpf(P.fogCol[c], lum, 0.35f), fogF * 0.75f);
                }
            }

            float out[3], covMax = 0.0f, glowSum = 0.0f, cover[3];
            for (int c = 0; c < 3; ++c) {
                const float ec = e[c];
                const float cov = (I.shape == BN3_SH_FLASH)
                                ? 0.0f : 1.0f - smoothstepf(-soft, soft, ec);
                // position across the tube: 0 at the surface, 1 on the spine
                const float tt = saturate((-ec + soft * 0.5f) / (tw + soft * 0.5f));
                const float core = smoothstepf(1.0f - coreW - sN * 0.5f,
                                               1.0f - coreW * 0.4f + sN * 0.5f, tt) * heat;
                // Bevel: the tube is not one flat colour. An outer rim band a
                // hue-step away from the body, then the body, then the core —
                // the nested contours the big reference chevrons are built of.
                const float edgeBand = 1.0f - smoothstepf(0.0f, 0.16f, tt);
                const float rimCol = (0.50f * base[c] + 0.50f * base[(c + 2) % 3]) * 0.85f;
                const float inBody = smoothstepf(0.24f - sN * 0.2f, 0.40f + sN * 0.2f, tt);
                float body = lerpf(base[c] * 1.08f, lerpf(rimCol, base[c] * 1.12f, inBody), bevel);
                body *= (1.0f - outline * edgeBand);
                body = lerpf(body, 1.0f, saturate(core));

                // glow: a wide saturated skirt plus a tight near-white halo,
                // both forced to exactly zero at `reach` so the box never shows
                const float eo = std::max(0.0f, ec);
                const float xg = saturate(1.0f - eo / reach);
                const float wide = xg * xg * xg * 0.55f;
                const float tight = xg * std::exp(-eo / (reach * 0.10f + soft * 0.5f)) * 0.9f;
                const float gl = (base[c] * (wide + tight * 0.45f) + tight * 0.55f)
                               * I.glowAmt * (1.0f - cov);

                cover[c] = cov * alpha;
                out[c] = body * cover[c] + gl * alpha;
                covMax = std::max(covMax, cover[c]);
                glowSum += gl * alpha;
            }
            const float ga = saturate(glowSum * 0.3333f);
            if (covMax <= 0.0015f && ga <= 0.0015f) continue;
            rr[x] = rr[x] * (1.0f - cover[0]) + out[0];
            gg[x] = gg[x] * (1.0f - cover[1]) + out[1];
            bb[x] = bb[x] * (1.0f - cover[2]) + out[2];
            aa_[x] = 1.0f - (1.0f - aa_[x]) * (1.0f - covMax) * (1.0f - ga);
        }
    }
}

/*
 * A tapered streak in 3D whose brightness runs from alphaA at `a` to alphaB at
 * `b`. g3Seg has one alpha for the whole capsule, so a beam that should fade
 * into the fog has to be chopped into pieces, and the overlapping round caps
 * add up into beads. One capsule with a gradient has no joints to bead at.
 */
inline void bn3Beam(Plane& R, Plane& G, Plane& B, Plane& A, int w, int h,
                    const CamAE& cam, const V3& a, const V3& b, float radWorld,
                    float cr, float cg, float cb, float alphaA, float alphaB) {
    if (alphaA <= 0.002f && alphaB <= 0.002f) return;
    const P3 pa = g3Project(cam, a), pb = g3Project(cam, b);
    if (!pa.ok || !pb.ok) return;
    const float ra = std::max(0.6f, radWorld * pa.scale);
    const float rb = std::max(0.6f, radWorld * pb.scale);
    const float rmax = std::max(ra, rb);
    const int xa = std::max(0, (int)std::floor(std::min(pa.x, pb.x) - rmax - 1.0f));
    const int xb = std::min(w - 1, (int)std::ceil(std::max(pa.x, pb.x) + rmax + 1.0f));
    const int ya = std::max(0, (int)std::floor(std::min(pa.y, pb.y) - rmax - 1.0f));
    const int yb = std::min(h - 1, (int)std::ceil(std::max(pa.y, pb.y) + rmax + 1.0f));
    if (xa > xb || ya > yb) return;
    const float sx = pb.x - pa.x, sy = pb.y - pa.y;
    const float sl2 = sx * sx + sy * sy + 1e-6f;
    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float qx = (float)x - pa.x, qy = (float)y - pa.y;
            const float t = clampf((qx * sx + qy * sy) / sl2, 0.0f, 1.0f);
            const float dx = qx - sx * t, dy = qy - sy * t;
            const float rr = lerpf(ra, rb, t);
            const float d2 = (dx * dx + dy * dy) / (rr * rr);
            if (d2 >= 1.0f) continue;
            const float cov = smoothstepf(1.0f, 0.0f, d2) * saturate(lerpf(alphaA, alphaB, t));
            if (cov <= 0.002f) continue;
            g3AddPix(R, G, B, A, w, x, y, cr * cov, cg * cov, cb * cov, cov);
        }
    }
}

/* ------------------------------------------------------------------- render */

inline float bn3BackOut(float t) {                 // overshoot and settle
    t = saturate(t);
    const float s = 1.70158f, u = t - 1.0f;
    return 1.0f + u * u * ((s + 1.0f) * u + s);
}

inline void renderBeatNotes3D(const BeatNotes3DParams& P, int w, int h,
                              Plane& R, Plane& G, Plane& B, Plane& A,
                              BN3Stats* stats = nullptr) {
    const float DEG = kPI / 180.0f;
    const CamAE& cam = P.cam;
    const BN3Clock clk = bn3Clock(P);
    const float tl = clk.tl;
    const float ds = std::max(0.01f, P.ds);
    const int n = std::max(1, std::min(4, P.lanes));
    const float approach = std::max(0.05f, P.approachBeats * clk.beatLen);
    const float burstDur = std::max(0.02f, P.burstBeats * clk.beatLen);
    const float holdDur = std::max(0.0f, P.holdBeats * clk.beatLen);
    const bool eyeRow = P.layout == BN3_LAY_EYEROW;

    if (stats) { *stats = BN3Stats(); stats->songTime = tl; stats->combo = bn3ComboAt(P); }
    if (P.opacity <= 0.002f) return;

    /* ---- highway frame ---- */
    float wpp = 1.0f;
    const V3 J = eyeRow ? g3Anchor(cam, P.eyeX, P.eyeY, P.jz, &wpp)
                        : g3Anchor(cam, P.jx, P.jy, P.jz, &wpp);
    const float pt = (eyeRow ? 0.0f : P.pitch) * DEG, yw = P.yaw * DEG;
    const V3 yAxis(0, 1, 0);
    const V3 dir = g3Norm(g3Rot(V3(0, -std::sin(pt), std::cos(pt)), yAxis, yw));  // toward far
    const V3 rowAxis = g3Norm(g3Rot(V3(1, 0, 0), yAxis, yw));
    const float tl_ = clampf(P.tilt, -90.0f, 90.0f) * DEG;
    // upright the note faces the viewer; tilted fully it lies on the highway
    // with its foot toward the lens
    V3 noteV = g3Norm(yAxis * std::cos(tl_) - dir * std::sin(tl_));
    noteV = g3Norm(noteV - rowAxis * g3Dot(noteV, rowAxis));
    const float half = std::max(1.0f, P.noteSize * 0.5f * wpp);
    const float spacing = P.spacing * wpp;
    const float th = clampf(P.thickness, 0.03f, 0.45f);
    const float fogRange = 2500.0f * ds;
    const float maxBlur = 90.0f * ds;

    auto lanePos = [&](int l) {
        return J + rowAxis * (((float)l - 0.5f * (float)(n - 1)) * spacing);
    };
    auto laneRGB = [&](int l, float& r, float& g, float& b) {
        if (P.colMode == BN3_COL_RAINBOW) {
            bn3Hue(tl * P.rainbowDrift + (float)l * 0.19f * P.rainbowSpread + 0.08f, r, g, b);
        } else {
            const int i = (P.colMode == BN3_COL_SINGLE) ? 0 : (l & 3);
            r = P.laneCol[i][0]; g = P.laneCol[i][1]; b = P.laneCol[i][2];
        }
    };
    auto laneShape = [&](int l) {
        if (P.shape != BN3_SH_MIX) return P.shape;
        static const int mix[4] = { BN3_SH_ARROW, BN3_SH_RING, BN3_SH_DIAMOND, BN3_SH_CHEVRON };
        return mix[l & 3];
    };
    auto laneRot = [&](int l) {
        // local "up" is -y; these turn it to face left / down / up / right
        static const float L = -90.0f, D = 180.0f, U = 0.0f, Rt = 90.0f;
        static const float ldur[4] = { L, D, U, Rt };
        static const float drul[4] = { D, Rt, U, L };
        float a = 0.0f;
        switch (P.arrowLayout) {
            case BN3_AL_LDUR: a = ldur[l & 3]; break;
            case BN3_AL_DRUL: a = drul[l & 3]; break;
            case BN3_AL_TRAVEL: a = D; break;
            default: a = U; break;
        }
        return a * DEG;
    };
    auto fogAt = [&](float z) {
        return P.fog <= 0.0f ? 0.0f
             : 1.0f - std::exp(-P.fog * 1.6f * std::max(0.0f, z) / fogRange);
    };
    auto blurAt = [&](float z) {
        return P.dof ? std::min(maxBlur, P.dofAmount * std::fabs(z - P.focus) / 1000.0f)
                     : 0.0f;
    };

    std::vector<BN3Inst> inst;
    inst.reserve(128);
    auto push = [&](BN3Inst& I) {
        const P3 p = g3Project(cam, I.pos);
        if (!p.ok) return;
        I.depth = p.depth;
        I.order = (int)inst.size();
        inst.push_back(I);
    };
    auto baseInst = [&](const V3& pos, int l, int shape) {
        BN3Inst I;
        I.pos = pos; I.U = rowAxis; I.V = noteV;
        I.half = half; I.shape = shape; I.th = th;
        I.rot = (shape == BN3_SH_ARROW || shape == BN3_SH_CHEVRON) ? laneRot(l) : 0.0f;
        laneRGB(l, I.cr, I.cg, I.cb);
        I.rainbow = P.colMode == BN3_COL_RAINBOW;
        I.hue0 = (float)l * 0.19f * P.rainbowSpread + 0.08f;
        I.reach = std::max(0.02f, P.glowRadius * 2.0f);
        I.glowAmt = P.glow;
        I.blurPx = blurAt(pos.z);
        I.fogF = fogAt(pos.z);
        return I;
    };

    /* ---- gather note events in the window that can still be seen ---- */
    struct Ev { float th; int lane; uint32_t id; };
    std::vector<Ev> evs;
    const float tailWin = std::max(std::max(burstDur, holdDur), 0.8f);
    {
        const int k0 = std::max(0, (int)std::floor((tl - tailWin) / clk.stepLen) - 1);
        const int k1 = (int)std::ceil((tl + approach) / clk.stepLen) + 1;
        for (int k = k0; k <= k1 && k - k0 < 4096; ++k) {
            const int m = bn3StepLanes(P, clk, k, n);
            for (int l = 0; l < n; ++l)
                if (m & (1 << l))
                    evs.push_back({ (float)k * clk.stepLen, l, (uint32_t)k * 4u + (uint32_t)l });
        }
        if (P.manualMode != BN3_MAN_OFF) {
            const float mt = P.manualTime - P.beatOffset;
            for (int l = 0; l < n; ++l) {
                if (P.manualMode != BN3_MAN_ALL && (P.manualMode - BN3_MAN_L1) != l) continue;
                evs.push_back({ mt, l, 0xA5A50000u + (uint32_t)l });
            }
        }
    }

    float sinceHit[4] = { 1e9f, 1e9f, 1e9f, 1e9f };
    float lastHit = 1e9f;
    for (const Ev& e : evs) {
        const float age = tl - e.th;
        if (age >= 0.0f) {
            sinceHit[e.lane] = std::min(sinceHit[e.lane], age);
            lastHit = std::min(lastHit, age);
        }
    }

    /* ---- lane guide beams (emissive, under everything) ---- */
    if (P.beams && P.beamBright > 0.002f) {
        for (int l = 0; l < n; ++l) {
            float r, g, b; laneRGB(l, r, g, b);
            const float pulse = 1.0f + 2.2f * std::exp(-sinceHit[l] * 7.0f);
            const V3 a0 = lanePos(l), a1 = a0 + dir * P.hwLength;
            const float al0 = P.beamBright * pulse * (1.0f - 0.85f * fogAt(a0.z)) * P.opacity;
            const float al1 = P.beamBright * 0.5f * (1.0f - 0.85f * fogAt(a1.z)) * P.opacity;
            bn3Beam(R, G, B, A, w, h, cam, a0, a1, half * 0.16f, r, g, b, al0 * 0.6f, al1 * 0.6f);
            bn3Beam(R, G, B, A, w, h, cam, a0, a1, half * 0.05f,
                    lerpf(r, 1.0f, 0.6f), lerpf(g, 1.0f, 0.6f), lerpf(b, 1.0f, 0.6f), al0, al1);
        }
        // the judgement line itself
        const V3 e0 = lanePos(0) - rowAxis * (spacing * 0.6f);
        const V3 e1 = lanePos(n - 1) + rowAxis * (spacing * 0.6f);
        const float jl = saturate(P.beamBright * (0.6f + 1.8f * std::exp(-lastHit * 7.0f)));
        g3Seg(R, G, B, A, w, h, cam, e0, e1, half * 0.035f, 1.0f, 1.0f, 1.0f, jl * P.opacity);
    }

    struct Spark { V3 a, b; float rad, r, g, bl, al; };
    std::vector<Spark> sparkSegs;

    /* ---- playfield: travelling notes, tails, bursts ---- */
    for (const Ev& e : evs) {
        const int l = e.lane;
        const int shape = laneShape(l);
        const V3 jl = lanePos(l);
        const V3 start = jl + dir * P.hwLength;
        const float dt = e.th - tl;                         // > 0: still coming
        const bool isBar = shape == BN3_SH_BAR;
        const float hold = isBar ? holdDur : 0.0f;

        if (dt > 0.0f && dt <= approach) {
            const float u = 1.0f - dt / approach;
            BN3Inst I = baseInst(g3Lerp(start, jl, u), l, shape);
            I.alpha = smoothstepf(0.0f, 0.12f, u);
            if (shape == BN3_SH_RING)
                I.approach = 0.80f * lerpf(std::max(1.0f, P.approachRing), 1.0f, u);
            push(I);
            if (stats) ++stats->onHighway;
        } else if (isBar && dt <= 0.0f && -dt < hold) {
            BN3Inst I = baseInst(jl, l, shape);             // head parked while held
            push(I);
        }
        if (isBar && hold > 0.0f) {
            // the tail is the stretch of lane between the head and where the
            // note's END currently is; both clamped to the visible highway
            const float uh = clampf(1.0f - dt / approach, 0.0f, 1.0f);
            const float ut = clampf(1.0f - (dt + hold) / approach, 0.0f, 1.0f);
            if (uh > ut + 1e-4f && dt + hold > 0.0f && dt <= approach) {
                float r, g, b; laneRGB(l, r, g, b);
                const V3 p0 = g3Lerp(start, jl, ut), p1 = g3Lerp(start, jl, uh);
                const float al0 = 0.8f * smoothstepf(0.0f, 0.12f, ut + 0.02f)
                                * (1.0f - 0.7f * fogAt(p0.z)) * P.opacity;
                const float al1 = 0.8f * (1.0f - 0.7f * fogAt(p1.z)) * P.opacity;
                bn3Beam(R, G, B, A, w, h, cam, p0, p1, half * 0.34f, r, g, b, al0, al1);
                bn3Beam(R, G, B, A, w, h, cam, p0, p1, half * 0.12f, 1, 1, 1, al0, al1);
            }
        }

        const float age = -dt;
        if (P.burst && age >= 0.0f && age < burstDur) {
            const float p = age / burstDur;
            const float ease = 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);
            if (stats) ++stats->bursts;
            float lr, lg, lb; laneRGB(l, lr, lg, lb);
            // the note's ghost: swells and is gone inside the first third
            if (p < 0.35f && !isBar) {
                BN3Inst I = baseInst(jl, l, shape);
                const float q = p / 0.35f;
                I.half = half * (1.0f + 0.55f * q);
                I.alpha = (1.0f - q) * (1.0f - q);
                I.coreMul = 1.3f;
                push(I);
            }
            {   // shock ring
                BN3Inst I = baseInst(jl, l, BN3_SH_SHOCK);
                I.half = half * (0.7f + std::max(0.0f, P.ringSize) * 1.25f * ease);
                I.th = 0.11f * (1.0f - p) * half / std::max(1.0f, I.half) * 2.2f + 0.004f;
                I.alpha = (1.0f - p) * std::sqrt(1.0f - p);
                I.reach = 0.25f;
                I.rot = 0.0f;
                push(I);
            }
            if (P.flash > 0.002f) {
                BN3Inst I = baseInst(jl, l, BN3_SH_FLASH);
                I.half = half * (1.6f + 0.8f * ease);
                I.reach = 1.0f;
                I.glowAmt = 1.6f * P.flash;
                I.alpha = (1.0f - p) * (1.0f - p) * (1.0f - p);
                I.cr = lerpf(lr, 1.0f, 0.5f); I.cg = lerpf(lg, 1.0f, 0.5f);
                I.cb = lerpf(lb, 1.0f, 0.5f);
                I.rainbow = false;
                push(I);
            }
            const int ns = std::max(0, std::min(64, P.sparks));
            for (int i = 0; i < ns; ++i) {
                const uint32_t s = P.seed * 7919u + e.id * 2654435761u + (uint32_t)i * 40503u;
                const float ang = (hash1(s + 1u) + (float)i) / (float)ns * 6.2831853f;
                const float sp = 0.55f + 0.9f * hash1(s + 2u);
                const float kick = (hash1(s + 3u) - 0.5f) * 0.9f;
                const V3 d3 = g3Norm(rowAxis * std::cos(ang) + noteV * std::sin(ang)
                                     - dir * kick);
                // a shard is a streak: bright head, tail fading to nothing, and
                // every one a different length and reach, or the burst reads as
                // the tick marks of a clock face
                const float r1 = half * (0.4f + std::max(0.0f, P.ringSize) * (0.5f + 1.6f * sp) * ease);
                const float len = half * (0.5f + 2.2f * hash1(s + 4u)) * (1.0f - p * p)
                                * std::min(1.0f, 0.3f + ease);
                Spark k;
                k.a = jl + d3 * std::max(0.0f, r1 - len); k.b = jl + d3 * r1;
                k.rad = half * (0.035f + 0.04f * hash1(s + 5u)) * (1.0f - 0.5f * p);
                const float wmix = 0.65f * (1.0f - p);
                k.r = lerpf(lr, 1.0f, wmix); k.g = lerpf(lg, 1.0f, wmix);
                k.bl = lerpf(lb, 1.0f, wmix);
                k.al = (1.0f - p) * (1.0f - 0.7f * fogAt(jl.z));
                sparkSegs.push_back(k);
            }
        }
    }

    /* ---- receptor row ---- */
    if (P.receptors) {
        for (int l = 0; l < n; ++l) {
            // Row Pop-in staggers across the lanes: each receptor flips open
            // from a sliver and overshoots, as the row does in the reference.
            const float stag = n > 1 ? (float)l / (float)(n - 1) : 0.0f;
            const float a = saturate(saturate(P.rowPop) * 1.5f - 0.5f * stag);
            if (a <= 0.001f) continue;
            const int shape = laneShape(l);
            BN3Inst I = baseInst(lanePos(l), l, shape == BN3_SH_BAR ? BN3_SH_BAR : shape);
            const float pulse = std::exp(-sinceHit[l] * 6.5f) * saturate(P.receptorPulse);
            I.half = half * bn3BackOut(a) * (1.0f + 0.28f * pulse);
            I.squash = smoothstepf(0.0f, 0.55f, a);
            if (eyeRow) {
                I.alpha = 1.0f;                       // the row IS the picture here
                I.coreMul = 1.0f + 0.3f * pulse;
            } else {
                I.alpha = 0.55f + 0.45f * pulse;      // a quiet socket until struck
                I.coreMul = 0.25f + 1.0f * pulse;
                I.glowAmt = P.glow * (0.45f + 0.9f * pulse);
            }
            // sit a hair behind the notes so a landing note draws over its socket
            I.pos = I.pos + dir * (half * 0.02f);
            push(I);
        }
    }

    /* ---- far field ---- */
    if (P.farOn && P.farCount > 0) {
        const float zN = std::min(P.farNear, P.farFar);
        const float range = std::max(50.0f * ds, std::fabs(P.farFar - P.farNear));
        const float beatPh = fractf(tl / clk.beatLen);
        const float beatKick = std::exp(-beatPh * 5.0f);
        const int fc = std::min(400, P.farCount);
        for (int i = 0; i < fc; ++i) {
            const uint32_t s = P.seed * 2654435761u + (uint32_t)i * 40503u + 911u;
            const float h0 = hash1(s + 1u), h1 = hash1(s + 2u), h2 = hash1(s + 3u);
            const float h3 = hash1(s + 4u), h4 = hash1(s + 5u);
            const float ph = fractf(h2 + P.farDrift * tl / range);
            const float z = zN + range * (1.0f - ph);            // comes toward the lens
            const float edge = smoothstepf(0.0f, 0.12f, ph) * smoothstepf(1.0f, 0.88f, ph);
            if (edge <= 0.003f) continue;
            const float sx = (h0 * 1.3f - 0.15f) * (float)w;
            const float sy = (h1 * 1.3f - 0.15f) * (float)h;
            const int lane = (int)(h3 * 3.999f);
            static const int shapes[4] = { BN3_SH_ARROW, BN3_SH_RING, BN3_SH_DIAMOND,
                                           BN3_SH_CHEVRON };
            const int shape = (P.shape == BN3_SH_MIX || P.shape == BN3_SH_BAR)
                            ? shapes[(int)(h4 * 3.999f)] : P.shape;
            BN3Inst I = baseInst(g3Anchor(cam, sx, sy, z), lane, shape);
            I.U = V3(1, 0, 0); I.V = V3(0, 1, 0);
            I.half = std::max(0.5f, P.farSize * 0.5f * (0.6f + 0.8f * h4));
            I.rot = (float)((int)(h4 * 97.0f) & 3) * 90.0f * DEG;
            I.alpha = edge * saturate(P.farBright * (1.0f + 0.5f * beatKick));
            I.desat = saturate(P.farDesat);
            I.coreMul = 0.5f;
            I.glowAmt = P.glow * 0.6f;
            I.hue0 = h3;
            push(I);
        }
    }

    /* ---- fly-bys ---- */
    if (P.flyOn && P.flySize > 0.5f) {
        const float period = std::max(0.125f, P.flyEvery) * clk.beatLen;
        const bool lens = P.flyMode != BN3_FLY_CORNER;
        const float life = period * (lens ? 2.5f : 3.0f);
        const int j0 = (int)std::floor((tl - life) / period);
        const int j1 = (int)std::floor(tl / period);
        const int fshape = (P.flyShape >= BN3_SH_ARROW && P.flyShape <= BN3_SH_BAR)
                         ? P.flyShape : BN3_SH_CHEVRON;
        for (int j = j0; j <= j1; ++j) {
            const float tau = (tl - (float)j * period) / life;
            if (tau < 0.0f || tau >= 1.0f) continue;
            const uint32_t s = P.seed * 6151u + (uint32_t)j * 2246822519u + 77u;
            const float h0 = hash1(s + 1u), h1 = hash1(s + 2u), h2 = hash1(s + 3u);
            const float h3 = hash1(s + 4u);
            if (lens) {
                // straight at the lens from behind the playfield, offset to one
                // side so it sweeps OUT of frame as it grows
                const float zS = 0.40f * cam.dist, zE = -0.90f * cam.dist;
                const float z = lerpf(zS, zE, std::pow(tau, 1.25f));
                const float side = (j & 1) ? 1.0f : -1.0f;
                const float ox = side * (0.17f + 0.16f * h0) * (float)w * P.flySpread;
                const float oy = (h1 - 0.5f) * 0.42f * (float)h * P.flySpread;
                BN3Inst I = baseInst(V3(cam.cx + ox, cam.cy + oy, z), (int)(h2 * 3.999f), fshape);
                const float tb = P.flyTumble * DEG;
                const float a1 = tb * ((h2 * 2.0f - 1.0f) + 0.8f * (tau - 0.5f) * side);
                const float a2 = tb * 0.6f * (h3 * 2.0f - 1.0f);
                V3 U(1, 0, 0), V(0, 1, 0);
                U = g3Rot(U, V3(0, 1, 0), a1);
                V = g3Rot(V, V3(1, 0, 0), a2);
                V = g3Norm(V - U * g3Dot(V, U));
                I.U = g3Norm(U); I.V = V;
                I.half = P.flySize * 0.5f;
                I.rot = ((float)((int)(h3 * 97.0f) & 3) * 90.0f
                         + (h0 - 0.5f) * 50.0f + side * tau * 25.0f) * DEG;
                const float camDepth = z + cam.dist;       // rest-pose distance to lens
                I.alpha = smoothstepf(0.0f, 0.12f, tau)
                        * smoothstepf(0.10f * cam.dist, 0.24f * cam.dist, camDepth);
                I.blurPx = std::min(maxBlur * 1.5f, I.blurPx + P.flyBlur
                                    * saturate((zS - z) / (zS - zE) * 1.6f));
                I.fogF = 0.0f;
                I.hue0 = h2;
                push(I);
            } else {
                // Corner Pops: a cluster of targets snaps in at one corner on the beat
                const int corner = (int)(h0 * 3.999f);
                const float kx = (corner & 1) ? 0.93f : 0.07f;
                const float ky = (corner & 2) ? 0.90f : 0.10f;
                for (int i = 0; i < 3; ++i) {
                    const float hi = hash1(s + 20u + (uint32_t)i);
                    const float hj = hash1(s + 30u + (uint32_t)i);
                    const float pop = bn3BackOut(saturate(tau * 9.0f - (float)i * 0.45f))
                                    * (1.0f - smoothstepf(0.86f, 1.0f, tau));
                    if (pop <= 0.002f) continue;
                    const float sz = P.flySize * 0.5f * (1.0f - 0.28f * (float)i);
                    const float sx = kx * (float)w + (hi - 0.5f) * P.flySize * 1.3f;
                    const float sy = ky * (float)h + (hj - 0.5f) * P.flySize * 1.3f;
                    BN3Inst I = baseInst(g3Anchor(cam, sx, sy, -(60.0f + 90.0f * (float)i) * ds),
                                         (j + i) & 3, P.flyShape == BN3_SH_CHEVRON
                                                      ? BN3_SH_RING : fshape);
                    I.U = V3(1, 0, 0); I.V = V3(0, 1, 0);
                    I.half = std::max(0.5f, sz * pop);
                    I.alpha = saturate(pop * 1.5f);
                    I.hue0 = h2 + 0.21f * (float)i;
                    I.fogF = 0.0f;
                    push(I);
                }
            }
        }
    }

    /* ---- draw: one global back-to-front sort across all three layers ---- */
    std::sort(inst.begin(), inst.end(), [](const BN3Inst& a, const BN3Inst& b) {
        if (a.depth != b.depth) return a.depth > b.depth;
        return a.order < b.order;
    });
    for (BN3Inst& I : inst) {
        I.alpha *= saturate(P.opacity);
        bn3DrawInst(P, I, tl, w, h, R, G, B, A);
    }
    if (stats) stats->instances = (int)inst.size();

    for (const Spark& k : sparkSegs)
        bn3Beam(R, G, B, A, w, h, cam, k.a, k.b, k.rad, k.r, k.g, k.bl, 0.0f, k.al * P.opacity);

    /* ---- combo readout: seven-segment digits built from capsules ---- */
    if (P.combo) {
        static const unsigned char seg7[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66,
                                                0x6D, 0x7D, 0x07, 0x7F, 0x6F };
        // segment end points in a 0.5 x 1 cell: a b c d e f g
        static const float sp[7][4] = {
            {0, 0, .5f, 0}, {.5f, 0, .5f, .5f}, {.5f, .5f, .5f, 1}, {0, 1, .5f, 1},
            {0, .5f, 0, 1}, {0, 0, 0, .5f}, {0, .5f, .5f, .5f} };
        int value = stats ? stats->combo : bn3ComboAt(P);
        int digits[6], nd = 0;
        do { digits[nd++] = value % 10; value /= 10; } while (value > 0 && nd < 6);
        float cw = 1.0f;
        const V3 c0 = g3Anchor(cam, P.comboX, P.comboY, P.jz, &cw);
        const float pop = 1.0f + 0.35f * std::exp(-lastHit * 9.0f);
        const float H = P.comboSize * cw * pop;
        const float adv = H * 0.78f;
        const float x0 = -0.5f * (adv * (float)(nd - 1) + H * 0.5f);
        for (int d = 0; d < nd; ++d) {
            const int dg = digits[nd - 1 - d];
            const float ox = x0 + adv * (float)d, oy = -0.5f * H;
            for (int sgi = 0; sgi < 7; ++sgi) {
                if (!(seg7[dg] & (1 << sgi))) continue;
                // pull each stroke in from its ends so the corners stay open
                float ax = sp[sgi][0], ay = sp[sgi][1], bx = sp[sgi][2], by = sp[sgi][3];
                const float ix = (bx - ax) * 0.14f, iy = (by - ay) * 0.14f;
                ax += ix; bx -= ix; ay += iy; by -= iy;
                const V3 a = c0 + V3(ox + ax * H, oy + ay * H, 0);
                const V3 b = c0 + V3(ox + bx * H, oy + by * H, 0);
                g3Seg(R, G, B, A, w, h, cam, a, b, H * 0.11f, 0.55f, 0.75f, 1.0f, 0.35f * P.opacity);
                g3Seg(R, G, B, A, w, h, cam, a, b, H * 0.05f, 1, 1, 1, P.opacity);
            }
        }
    }
}

} // namespace ztfx

#endif // ZTFX_BEATNOTES3D_H
