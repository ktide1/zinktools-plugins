/*
 * ZTFX_AutoEdit.h - the shared engine of the ZT Auto Edit suite
 * (ZT Auto Shake, ZT Auto Velocity, ZT Auto Exposure, ZT Auto Edit FX).
 *
 * Every plugin in the suite listens to the SAME song layer with the SAME beat
 * detector, so a shake, a speed ramp, an exposure flash and an FX hit placed by
 * four different effects land on exactly the same frame.
 *
 * Portable C++17, no AE calls, no file I/O, no state between frames: the
 * preview harness and the plugins run this very code.
 *
 * BEAT DETECTION (stateless and scrub-safe)
 *   The song is cut into fixed 4-second blocks on the absolute timeline. A
 *   block is always analysed from the same padded audio window
 *   [start-3 s, end+3 s], so its hits never depend on which frame asked for
 *   them: frame 100 and frame 101 see identical hits. Inside a block:
 *     - mono audio at 12 kHz, 10 ms hops aligned to whole seconds;
 *     - three bands per hop: kick (low-pass ~140 Hz), snare/clap/hat
 *       (high-pass ~1.8 kHz) and full band; log-compressed energy;
 *     - onset strength = positive energy flux of each band, weighted;
 *     - adaptive threshold = local mean + k * local deviation over +-0.75 s
 *       (k from Sensitivity), local maxima inside the Min Gap;
 *     - each hit gets a time (s), a strength 0..1 (flux over the window's
 *       95th percentile, times relative loudness), a type (kick / snare /
 *       other) and a DROP flag when the loudness after it jumps well above the
 *       two seconds before it.
 *   BPM mode instead places hits on a grid (Offset + n * 60/BPM), with bar
 *   downbeats strongest.
 *
 * MOTION CURVES
 *   All reactions are closed-form functions of (time since hit, hit seed):
 *   impact shakes are damped sinusoids with a per-hit direction, zoom punches
 *   ease out, exposure flashes have a 0-1 frame attack and an exponential
 *   decay. The velocity remap is the sum of per-hit warps that each integrate
 *   to zero, so the clip slows into (or speeds into) a hit and is back in sync
 *   with the song before the next one.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ztae {

static const float kPIf = 3.14159265358979f;

inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float sat(float v) { return clampf(v, 0.0f, 1.0f); }
inline float smooth01(float x) { x = sat(x); return x * x * (3.0f - 2.0f * x); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

inline uint32_t hashu(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x;
}
inline float hashf(uint32_t x) { return (hashu(x) & 0xFFFFFFu) / 16777216.0f; }
// smooth 1-D value noise in [-1,1]
inline float vnoise(float t, uint32_t seed) {
    float fl = std::floor(t); float f = t - fl; int i = (int)fl;
    float a = hashf(seed * 977u + (uint32_t)i * 2654435761u) * 2.0f - 1.0f;
    float b = hashf(seed * 977u + (uint32_t)(i + 1) * 2654435761u) * 2.0f - 1.0f;
    float u = f * f * (3.0f - 2.0f * f);
    return a + (b - a) * u;
}

// ------------------------------------------------------------------ hits ----
enum HitType { HIT_KICK = 0, HIT_SNARE = 1, HIT_OTHER = 2 };

struct Hit {
    float t = 0.0f;       // seconds, on the timeline of the audio that was read
    float s = 0.0f;       // strength 0..1
    int type = HIT_OTHER;
    bool drop = false;    // the energy jumps after this hit (a drop / chorus start)
    uint32_t seed = 0;    // stable per hit (from its 10 ms slot)
    bool onBeat = true;   // on the tracked beat grid (false = off-grid accent)
    int bar = -1;         // position in the bar 0..3 (0 = downbeat), -1 unknown
    float period = 0.5f;  // beat period in seconds at this hit
};

static const float kRate = 12000.0f;   // analysis sample rate
static const int kHop = 120;           // 10 ms
static const float kBlock = 4.0f;      // seconds per analysis block
static const float kPad = 3.0f;        // seconds of context each side

struct DetectSettings {
    float sensitivity = 50.0f;   // 0..100
    float minGap = 0.15f;        // seconds
    float kickW = 1.0f, snareW = 0.75f, fullW = 0.45f;
};

// Simple biquad (RBJ), direct form I.
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    void lowpass(float fc, float fs, float q = 0.7071f) {
        float w = 2.0f * kPIf * fc / fs, c = std::cos(w), s = std::sin(w), al = s / (2.0f * q), a0 = 1.0f + al;
        b0 = (1.0f - c) * 0.5f / a0; b1 = (1.0f - c) / a0; b2 = b0; a1 = -2.0f * c / a0; a2 = (1.0f - al) / a0;
    }
    void highpass(float fc, float fs, float q = 0.7071f) {
        float w = 2.0f * kPIf * fc / fs, c = std::cos(w), s = std::sin(w), al = s / (2.0f * q), a0 = 1.0f + al;
        b0 = (1.0f + c) * 0.5f / a0; b1 = -(1.0f + c) / a0; b2 = b0; a1 = -2.0f * c / a0; a2 = (1.0f - al) / a0;
    }
    inline float run(float x) {
        float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y; return y;
    }
};

// Analyse mono samples (kRate) that start at absolute time t0 (a multiple of
// 10 ms) and keep hits whose time lies in [coreA, coreB).
inline void detectBlock(const float* x, int n, double t0, double coreA, double coreB,
                        const DetectSettings& ds, std::vector<Hit>& out) {
    const int H = n / kHop;
    if (H < 8) return;
    std::vector<float> eL(H), eH(H), eF(H), rms(H);
    Biquad lp1, lp2, hp1, hp2;
    lp1.lowpass(140.0f, kRate); lp2.lowpass(140.0f, kRate);
    hp1.highpass(1800.0f, kRate); hp2.highpass(1800.0f, kRate);
    for (int h = 0; h < H; ++h) {
        double sl = 0, sh = 0, sf = 0;
        for (int k = 0; k < kHop; ++k) {
            float v = x[h * kHop + k];
            float l = lp2.run(lp1.run(v)), hi = hp2.run(hp1.run(v));
            sl += (double)l * l; sh += (double)hi * hi; sf += (double)v * v;
        }
        sl /= kHop; sh /= kHop; sf /= kHop;
        eL[h] = std::log1p(4000.0f * (float)sl);
        eH[h] = std::log1p(12000.0f * (float)sh);
        eF[h] = std::log1p(3000.0f * (float)sf);
        rms[h] = (float)std::sqrt(sf);
    }
    // onset strength: flux against the max of the two previous hops, each band
    // normalised by its own 95th percentile so hi-hats cannot drown the kick
    std::vector<float> fL(H, 0.0f), fH(H, 0.0f), fF(H, 0.0f), O(H, 0.0f);
    for (int h = 2; h < H; ++h) {
        float pl = std::max(eL[h - 1], eL[h - 2]), ph = std::max(eH[h - 1], eH[h - 2]), pf = std::max(eF[h - 1], eF[h - 2]);
        fL[h] = std::max(0.0f, eL[h] - pl);
        fH[h] = std::max(0.0f, eH[h] - ph);
        fF[h] = std::max(0.0f, eF[h] - pf);
    }
    auto pct = [H](const std::vector<float>& v, float q) {
        std::vector<float> t(v); int i = std::min(H - 1, (int)(H * q));
        std::nth_element(t.begin(), t.begin() + i, t.end()); return std::max(1e-4f, t[i]);
    };
    const float nL = 1.0f / pct(fL, 0.97f), nH = 1.0f / pct(fH, 0.97f), nF = 1.0f / pct(fF, 0.97f);
    for (int h = 0; h < H; ++h) { fL[h] *= nL; fH[h] *= nH; fF[h] *= nF; O[h] = ds.kickW * fL[h] + ds.snareW * fH[h] + ds.fullW * fF[h]; }
    // 95th percentile of O and of rms in the whole window (normalisation)
    std::vector<float> tmp(O);
    std::nth_element(tmp.begin(), tmp.begin() + (int)(H * 0.95f), tmp.end());
    float p95 = std::max(1e-4f, tmp[(int)(H * 0.95f)]);
    std::vector<float> tr(rms);
    std::nth_element(tr.begin(), tr.begin() + (int)(H * 0.95f), tr.end());
    float r95 = std::max(1e-5f, tr[(int)(H * 0.95f)]);
    // prefix sums for local mean / deviation
    std::vector<double> c1(H + 1, 0.0), c2(H + 1, 0.0), cr(H + 1, 0.0);
    for (int h = 0; h < H; ++h) { c1[h + 1] = c1[h] + O[h]; c2[h + 1] = c2[h] + (double)O[h] * O[h]; cr[h + 1] = cr[h] + rms[h]; }
    // loudness jump ratio for every hop: next 1.5 s over previous 2 s
    std::vector<float> jump(H, 0.0f);
    for (int h = 0; h < H; ++h) {
        int pa = std::max(0, h - 200), pb = h, na = h, nb = std::min(H, h + 150);
        if (pb - pa > 50 && nb - na > 50) {
            double before = (cr[pb] - cr[pa]) / (pb - pa), after = (cr[nb] - cr[na]) / (nb - na);
            jump[h] = after > 0.45 * r95 ? (float)(after / (before + 1e-4)) : 0.0f;
        }
    }
    const int W = 75;                                    // +-0.75 s
    const float k = 2.2f - 1.9f * clampf(ds.sensitivity / 100.0f, 0.0f, 1.0f);
    const int gap = std::max(2, (int)std::lround(ds.minGap * 100.0f));
    const double hopSec = (double)kHop / kRate;
    for (int h = 2; h < H - 1; ++h) {
        double t = t0 + (h + 0.5) * hopSec;
        if (t < coreA || t >= coreB) continue;
        float v = O[h];
        if (v <= 0.0f) continue;
        int a = std::max(0, h - W), b = std::min(H, h + W + 1);
        double m = (c1[b] - c1[a]) / (b - a), var = (c2[b] - c2[a]) / (b - a) - m * m;
        float thr = (float)(m + k * std::sqrt(std::max(0.0, var))) + 0.02f;
        const float sens01 = clampf(ds.sensitivity / 100.0f, 0.0f, 1.0f);
        if (v < thr || v < p95 * (0.95f - 0.8f * sens01)) continue;
        bool peak = true;
        for (int j = std::max(0, h - gap); j <= std::min(H - 1, h + gap) && peak; ++j)
            if (j != h && (O[j] > v || (O[j] == v && j < h))) peak = false;
        if (!peak) continue;
        Hit e;
        e.t = (float)t;
        float rel = (v - thr) / std::max(1e-4f, p95 * 1.6f - thr);
        int ra = std::max(0, h - 5), rb = std::min(H, h + 15);
        float loud = (float)((cr[rb] - cr[ra]) / (rb - ra)) / r95;
        e.s = sat(0.35f + 0.65f * sat(rel)) * sat(0.25f + 0.85f * loud);
        float kl = ds.kickW * fL[h], sn = ds.snareW * fH[h];
        e.type = (kl > sn * 1.1f) ? HIT_KICK : (sn > kl * 1.1f ? HIT_SNARE : HIT_OTHER);
        // drop: next 1.5 s much louder than the previous 2 s, and the biggest
        // such jump within +-1.5 s (so a build-up gives one drop, not three)
        if (jump[h] > 1.9f) {
            float mx = 0.0f;
            for (int j = std::max(0, h - 150); j <= std::min(H - 1, h + 150); ++j) mx = std::max(mx, jump[j]);
            e.drop = jump[h] >= 0.9f * mx;
            if (e.drop) e.s = std::max(e.s, 0.95f);
        }
        long long slot = (long long)std::floor(t * 100.0 + 0.5);
        e.seed = hashu((uint32_t)(slot * 2654435761LL) ^ 0x9e3779b9u);
        out.push_back(e);
    }
}

// The audio window (seconds) needed to know every hit in [a, b].
inline void blockRange(double a, double b, int& k0, int& k1) {
    k0 = (int)std::floor(a / kBlock); k1 = (int)std::floor(b / kBlock);
}
inline double audioStart(int k0) { return k0 * (double)kBlock - kPad; }
inline double audioEnd(int k1) { return (k1 + 1) * (double)kBlock + kPad; }

// x holds mono kRate audio starting at audioStart(k0) (silence where the song
// has none). Fills hits of blocks k0..k1, sorted, de-duplicated.
inline void detectRange(const float* x, int n, int k0, int k1, const DetectSettings& ds, std::vector<Hit>& hits) {
    hits.clear();
    const double base = audioStart(k0);
    for (int k = k0; k <= k1; ++k) {
        double s0 = k * (double)kBlock - kPad, s1 = (k + 1) * (double)kBlock + kPad;
        int i0 = (int)std::lround((s0 - base) * kRate), i1 = (int)std::lround((s1 - base) * kRate);
        i0 = std::max(0, i0); i1 = std::min(n, i1);
        if (i1 - i0 < kHop * 8) continue;
        detectBlock(x + i0, i1 - i0, base + (double)i0 / kRate, k * (double)kBlock, (k + 1) * (double)kBlock, ds, hits);
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.t < b.t; });
    std::vector<Hit> o;
    for (auto& h : hits) {
        if (!o.empty() && h.t - o.back().t < ds.minGap * 0.8f) { if (h.s > o.back().s) o.back() = h; }
        else o.push_back(h);
    }
    hits.swap(o);
}

// BPM grid: beats at offset + i * 60/bpm inside [a, b]
inline void bpmHits(double a, double b, float bpm, float offset, int beatsPerBar, std::vector<Hit>& hits) {
    hits.clear();
    if (bpm < 20.0f) bpm = 20.0f;
    const double p = 60.0 / bpm;
    long long i0 = (long long)std::floor((a - offset) / p) - 1, i1 = (long long)std::ceil((b - offset) / p) + 1;
    for (long long i = i0; i <= i1; ++i) {
        Hit e; e.t = (float)(offset + i * p);
        int inBar = (int)(((i % beatsPerBar) + beatsPerBar) % beatsPerBar);
        e.s = inBar == 0 ? 1.0f : (inBar == beatsPerBar / 2 ? 0.75f : 0.55f);
        e.type = (inBar % 2 == 0) ? HIT_KICK : HIT_SNARE;
        e.bar = inBar; e.onBeat = true; e.period = (float)p;
        e.seed = hashu((uint32_t)(i * 7919LL + 13));
        hits.push_back(e);
    }
}

// Which hits a plugin reacts to.
enum HitFilter { HF_ALL = 1, HF_STRONG, HF_KICKS, HF_SNARES, HF_DROPS, HF_BEATS, HF_DOWNBEATS, HF_ACCENTS };
inline bool passes(const Hit& h, int filter, float minStrength) {
    if (h.s < minStrength) return false;
    switch (filter) {
        case HF_STRONG: return h.s >= 0.62f || h.drop;
        case HF_KICKS:  return h.type == HIT_KICK || h.drop;
        case HF_SNARES: return h.type == HIT_SNARE || h.drop;
        case HF_DROPS:  return h.drop || h.s >= 0.9f;
        case HF_BEATS:  return h.onBeat || h.drop;
        case HF_DOWNBEATS: return (h.onBeat && h.bar == 0) || h.drop;
        case HF_ACCENTS: return !h.onBeat || h.drop;
        default: return true;
    }
}

// ----------------------------------------------------------- reactions ----
// Damped impact: sharp kick out then ringing back. u = seconds since the hit.
inline float impactEnv(float u, float decay) {
    if (u < 0.0f || decay <= 0.0f) return 0.0f;
    return std::exp(-u * 4.6f / decay);
}

struct Shake2 { float x = 0, y = 0, rot = 0, zoom = 0, blurX = 0, blurY = 0; };

// Shake kinds, chosen per hit by the style.
enum ShakeKind { SK_IMPACT = 0, SK_RUMBLE, SK_ZOOM, SK_TWIST, SK_WHIP, SK_BOUNCE, SK_JITTER, SK_SSHAKE, SK_GOOD };

// CSS-style cubic bezier easing y(x) for control points (x1,y1),(x2,y2).
inline float cubicBezierY(float x, float x1, float y1, float x2, float y2) {
    x = sat(x);
    float t = x;
    for (int i = 0; i < 8; ++i) {   // Newton on x(t) = x
        float it = 1 - t;
        float xt = 3 * it * it * t * x1 + 3 * it * t * t * x2 + t * t * t;
        float dx = 3 * it * it * x1 + 6 * it * t * (x2 - x1) + 3 * t * t * (1 - x2);
        if (std::fabs(dx) < 1e-5f) break;
        t = sat(t - (xt - x) / dx);
    }
    float it = 1 - t;
    return 3 * it * it * t * y1 + 3 * it * t * t * y2 + t * t * t;
}

// Offset of one hit's shake at u seconds after it. amp in px, freq in Hz.
inline void shakeOne(int kind, float u, float dur, float amp, float freq, float rotAmp, float zoomAmp,
                     uint32_t seed, Shake2& o) {
    if (u < 0.0f || u > dur) return;
    float env = impactEnv(u, dur);
    float fade = 1.0f - smooth01((u - dur * 0.8f) / (dur * 0.2f + 1e-4f));
    env *= fade;
    float ang = hashf(seed) * 2.0f * kPIf;
    float dx = std::cos(ang), dy = std::sin(ang);
    float ph = u * freq;
    switch (kind) {
        case SK_IMPACT: {   // first swing is the hardest, alternating, plus a bit of jitter
            float s = std::cos(2.0f * kPIf * ph);
            float jx = vnoise(ph * 2.3f, seed + 11u), jy = vnoise(ph * 2.3f, seed + 23u);
            o.x += amp * env * (dx * s + 0.35f * jx);
            o.y += amp * env * (dy * s + 0.35f * jy);
            o.rot += rotAmp * env * vnoise(ph * 1.7f, seed + 31u);
            o.zoom += zoomAmp * env * 0.5f;
            break;
        }
        case SK_RUMBLE: {   // noisy, both axes, sustained
            float e2 = std::sqrt(env);
            o.x += amp * e2 * vnoise(ph * 2.0f, seed + 3u);
            o.y += amp * e2 * vnoise(ph * 2.0f, seed + 7u);
            o.rot += rotAmp * e2 * vnoise(ph * 1.3f, seed + 9u);
            break;
        }
        case SK_ZOOM: {     // scale punch with a little position jitter
            float s = std::exp(-u * 9.0f / std::max(0.05f, dur)) * (1.0f + 0.35f * std::cos(2.0f * kPIf * ph));
            o.zoom += zoomAmp * s * fade;
            o.x += amp * 0.3f * env * vnoise(ph * 2.0f, seed + 5u);
            o.y += amp * 0.3f * env * vnoise(ph * 2.0f, seed + 6u);
            break;
        }
        case SK_TWIST: {    // rotational shake
            float s = std::cos(2.0f * kPIf * ph);
            o.rot += rotAmp * 1.6f * env * s * (hashf(seed + 1u) < 0.5f ? -1.0f : 1.0f);
            o.zoom += zoomAmp * 0.6f * env;
            o.x += amp * 0.25f * env * vnoise(ph * 2.0f, seed + 8u);
            break;
        }
        case SK_WHIP: {     // one fast directional throw that snaps back (motion-blurred)
            float th = u / std::max(0.02f, dur);
            float p = th < 0.18f ? smooth01(th / 0.18f) : 1.0f - smooth01((th - 0.18f) / 0.6f);
            float s = p * (th < 0.78f ? 1.0f : 0.0f) - 0.18f * std::sin(kPIf * sat((th - 0.6f) / 0.4f)) ;
            o.x += amp * 2.2f * dx * s; o.y += amp * 2.2f * dy * s;
            break;
        }
        case SK_SSHAKE: {   // Sapphire-S_Shake-like: smooth random motion, X wider than Y,
                            // amplitude keyed up on the hit and eased back down (Zink's edits)
            float att = sat(u / 0.03f);
            float e = att * std::pow(1.0f - smooth01(u / std::max(0.05f, dur)), 1.6f);
            float nx = vnoise(ph, seed + 41u) + 0.35f * vnoise(ph * 2.6f, seed + 42u);
            float ny = vnoise(ph, seed + 43u) + 0.35f * vnoise(ph * 2.6f, seed + 44u);
            o.x += amp * e * nx * 1.35f; o.y += amp * e * ny * 0.8f;
            o.rot += rotAmp * e * vnoise(ph * 0.8f, seed + 45u);
            o.zoom += zoomAmp * e * std::max(0.0f, 1.0f - u * 8.0f);
            break;
        }
        case SK_GOOD: {     // "good shake": S_Shake ~8 Hz, Y random wider than X (144:99),
                            // reflect edges, amplitude falls on a (.08,.93,.11,.95) bezier -
                            // almost all of it gone in the first frames, a long faint tail.
                            // (impact-edit tutorial preset, RESEARCH2.md reference 1)
            float att = sat(u / 0.006f);
            float e = att * (1.0f - cubicBezierY(u / std::max(0.05f, dur), 0.08f, 0.93f, 0.11f, 0.95f));
            float nx = vnoise(ph, seed + 61u) + 0.3f * vnoise(ph * 2.3f, seed + 62u);
            float ny = vnoise(ph, seed + 63u) + 0.3f * vnoise(ph * 2.3f, seed + 64u);
            o.x += amp * e * nx * 0.82f; o.y += amp * e * ny * 1.2f;
            o.rot += rotAmp * e * vnoise(ph * 0.9f, seed + 65u);
            o.zoom += zoomAmp * e * std::max(0.0f, 1.0f - u * 10.0f);
            break;
        }
        case SK_JITTER: {   // wiggle(50,amp)-style: a fresh random offset every frame slot, linear decay
            long long slot = (long long)std::floor(u * freq);
            uint32_t s1 = hashu(seed + (uint32_t)(slot * 7919LL));
            float lin = sat(1.0f - u / std::max(0.02f, dur));
            float jx = hashf(s1) * 2.0f - 1.0f, jy = hashf(s1 + 1u) * 2.0f - 1.0f;
            o.x += amp * lin * jx; o.y += amp * lin * jy;
            o.rot += rotAmp * lin * (hashf(s1 + 2u) * 2.0f - 1.0f);
            o.zoom += zoomAmp * lin * hashf(s1 + 3u);
            break;
        }
        case SK_BOUNCE: {   // vertical drop-and-bounce (bass hit)
            float s = std::fabs(std::sin(2.0f * kPIf * ph * 0.5f + kPIf * 0.5f));
            o.y += amp * env * (s - 0.3f);
            o.zoom += zoomAmp * env * 0.4f;
            break;
        }
    }
}

// --------------------------------------------------------------- velocity --
// One hit's time warp G(u) in seconds (source = t + sum G). G is 0 outside
// [-pre, post], so the clip is back in sync after every hit. Shapes:
enum VelShape { VS_SLOW_INTO = 1, VS_FAST_INTO, VS_FREEZE, VS_REWIND, VS_PULSE };

// smooth bump w: 0 at -pre, 1 at 0, 0 at post (C1)
inline float bumpW(float u, float pre, float post) {
    if (u <= -pre || u >= post) return 0.0f;
    if (u < 0.0f) return smooth01(1.0f + u / pre);
    return 1.0f - smooth01(u / post);
}

// minSpeed: the slowest speed reached (0.05..0.9). Returns G(u).
inline float velWarp(int shape, float u, float pre, float post, float minSpeed, float strength) {
    if (pre < 0.02f || post < 0.02f) return 0.0f;
    float w = bumpW(u, pre, post);
    if (w <= 0.0f) return 0.0f;
    // smoothstep slope max = 1.5/len -> pick amplitude so the slow side reaches minSpeed
    switch (shape) {
        case VS_SLOW_INTO: {     // slow-mo into the hit, catch up after (lags behind)
            float A = (1.0f - minSpeed) * pre / 1.5f;
            return -A * w * strength;
        }
        case VS_FAST_INTO: {     // rushes into the hit, then slow-mo after it (runs ahead)
            float A = (1.0f - minSpeed) * post / 1.5f;
            return A * w * strength;
        }
        case VS_FREEZE: {        // holds on the hit frame for a moment, then catches up
            float hold = std::min(post * 0.45f, 0.25f);
            float g;
            if (u < 0.0f) g = 0.0f;
            else if (u < hold) g = -u;                                   // frozen
            else { float r = (u - hold) / std::max(0.02f, post - hold); g = -hold * (1.0f - smooth01(r)); }
            return g * strength;
        }
        case VS_REWIND: {        // after the hit: snap back a few frames, replay
            if (u < 0.0f) return 0.0f;
            float r = u / post;
            float back = std::min(0.35f, post * 0.5f);
            float g = r < 0.25f ? -back * 2.0f * (r / 0.25f) * u / std::max(1e-3f, u)
                                : -back * 2.0f * (1.0f - smooth01((r - 0.25f) / 0.75f));
            return g * 0.5f * strength;
        }
        case VS_PULSE: {         // fast-slow-fast wobble around the hit
            float A = (1.0f - minSpeed) * std::min(pre, post) / 3.0f;
            float s = std::sin(kPIf * (u + pre) / (pre + post));
            return -A * s * std::sin(2.0f * kPIf * (u + pre) / (pre + post)) * strength;
        }
    }
    return 0.0f;
}

// ---------------------------------------------------------------- exposure --
// Flash envelope: attack over `attack` s, exponential decay to ~1 % at `decay`.
inline float flashEnv(float u, float attack, float decay) {
    if (u < -attack || decay <= 0.0f) return 0.0f;
    if (u < 0.0f) return smooth01(1.0f + u / std::max(1e-3f, attack));
    if (u > decay) return 0.0f;
    float e = std::exp(-u * 4.6f / decay);
    return e * (1.0f - smooth01((u - decay * 0.85f) / (decay * 0.15f + 1e-4f)));
}

// Gather the hits that touch time t (helper used by every plugin).
inline void hitsNear(const std::vector<Hit>& all, float t, float back, float fwd,
                     int filter, float minS, std::vector<Hit>& out) {
    out.clear();
    for (auto& h : all) if (h.t >= t - back && h.t <= t + fwd && passes(h, filter, minS)) out.push_back(h);
}

} // namespace ztae
