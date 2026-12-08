// ZTFX_BeatTrack.h - beat tracker v2 for the ZT Auto Edit suite.
//
// v1 peak-picked loud onsets only: it caught ~62% of beats on real songs and
// read 16-28 ms late. v2 is a proper beat tracker, still stateless/scrub-safe
// (fixed blocks, each analysed with context on both sides):
//   1. log-band spectrogram (512-pt STFT, 10 ms hop, 12 kHz mono)
//   2. SuperFlux onset envelope (flux against a frequency max-filtered past
//      frame, so vibrato and sustained notes don't fire) + low/mid/high splits
//   3. tempo from the onset autocorrelation with a log-normal prior at 120 BPM
//   4. dynamic-programming beat grid (Ellis 2007): beats stay on the grid even
//      where the music is quiet, so a soft beat is not "missed"
//   5. each beat snapped to the real attack within +-30 ms
//   6. kick / snare / other from the band balance at the beat, downbeats from
//      the strongest kick phase, accents = strong off-grid onsets (vocal chops,
//      fills), drops = biggest loudness jump.
// Timing is calibrated on synthetic clicks (tests/autoedit_beats --clicks).
#pragma once
#include "ZTFX_AutoEdit.h"
#include <complex>
#include <array>

namespace ztae {
namespace bt {

static const int kN = 512;                 // STFT size (42.7 ms at 12 kHz)
static const int kNB = 40;                 // log bands
static const float kLatency = 0.0f;        // seconds added to every hit (calibrated)

inline void fft(std::complex<float>* a, int n) {
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        float ang = -2.0f * kPIf / len;
        std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (int j = 0; j < len / 2; ++j) {
                std::complex<float> u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl;
            }
        }
    }
}

struct Bands {
    int lo[kNB], hi[kNB];
    int groupOf[kNB];   // 0 low (<160 Hz), 1 mid, 2 high (>2.5 kHz)
    Bands() {
        const float f0 = 35.0f, f1 = 5800.0f, bw = kRate / kN;
        int prev = 1;
        for (int b = 0; b < kNB; ++b) {
            float fe = f0 * std::pow(f1 / f0, (b + 1.0f) / kNB);
            int e = std::max(prev + 1, (int)std::lround(fe / bw));
            e = std::min(e, kN / 2);
            lo[b] = prev; hi[b] = e; prev = e;
            float fc = 0.5f * (lo[b] + hi[b]) * bw;
            groupOf[b] = fc < 160.0f ? 0 : (fc > 2500.0f ? 2 : 1);
        }
    }
};
inline const Bands& bands() { static const Bands B; return B; }

struct Analysis {
    int H = 0;                     // hops
    double t0 = 0;                 // absolute time of hop 0 centre
    std::vector<float> O;          // normalised onset envelope
    std::vector<float> g[3];       // low / mid / high flux
    std::vector<float> rms;
};

// x: mono kRate samples whose first sample is at absolute time ts.
inline void analyse(const float* x, int n, double ts, Analysis& A) {
    const int hop = kHop;
    const int H = (n - kN) / hop + 1;
    A.H = std::max(0, H);
    if (A.H < 16) { A.H = 0; return; }
    A.t0 = ts + (double)(kN / 2) / kRate;   // frame centre
    const Bands& B = bands();
    static const auto win = [] {
        std::array<float, kN> window{};
        for (int i = 0; i < kN; ++i)
            window[i] = 0.5f - 0.5f * std::cos(2.0f * kPIf * i / (kN - 1));
        return window;
    }();
    std::vector<float> S((size_t)A.H * kNB);
    A.rms.assign(A.H, 0.0f);
    std::vector<std::complex<float>> buf(kN);
    for (int h = 0; h < A.H; ++h) {
        const float* p = x + (size_t)h * hop;
        double e = 0;
        for (int i = 0; i < kN; ++i) { buf[i] = std::complex<float>(p[i] * win[i], 0.0f); }
        for (int i = (kN - hop) / 2; i < (kN + hop) / 2; ++i) e += (double)p[i] * p[i];
        A.rms[h] = (float)std::sqrt(e / hop);
        fft(buf.data(), kN);
        float* s = &S[(size_t)h * kNB];
        for (int b = 0; b < kNB; ++b) {
            float m = 0;
            for (int k = B.lo[b]; k < B.hi[b]; ++k) m += std::norm(buf[k]);
            m /= (float)(B.hi[b] - B.lo[b]);
            s[b] = std::log1p(1000.0f * std::sqrt(m));
        }
    }
    // SuperFlux: diff against frame h-2, max-filtered over +-1 band
    A.O.assign(A.H, 0.0f);
    for (int k = 0; k < 3; ++k) A.g[k].assign(A.H, 0.0f);
    for (int h = 2; h < A.H; ++h) {
        const float* c = &S[(size_t)h * kNB];
        const float* q = &S[(size_t)(h - 2) * kNB];
        float acc = 0, gg[3] = {0, 0, 0};
        for (int b = 0; b < kNB; ++b) {
            float r = q[b];
            if (b > 0) r = std::max(r, q[b - 1]);
            if (b < kNB - 1) r = std::max(r, q[b + 1]);
            float d = std::max(0.0f, c[b] - r);
            acc += d; gg[B.groupOf[b]] += d;
        }
        A.O[h] = acc;
        for (int k = 0; k < 3; ++k) A.g[k][h] = gg[k];
    }
    // remove the slow trend (local mean over +-0.5 s), keep positive part
    std::vector<double> cs(A.H + 1, 0.0);
    for (int h = 0; h < A.H; ++h) cs[h + 1] = cs[h] + A.O[h];
    std::vector<float> o2(A.H);
    for (int h = 0; h < A.H; ++h) {
        int a = std::max(0, h - 50), b = std::min(A.H, h + 51);
        float m = (float)((cs[b] - cs[a]) / (b - a));
        o2[h] = std::max(0.0f, A.O[h] - m);
    }
    // normalise by the 98th percentile
    std::vector<float> t(o2);
    int qi = std::min(A.H - 1, (int)(A.H * 0.98f));
    std::nth_element(t.begin(), t.begin() + qi, t.end());
    float p = std::max(1e-4f, t[qi]);
    for (int h = 0; h < A.H; ++h) A.O[h] = o2[h] / p;
}

// Tempo period in hops from the onset autocorrelation (log-normal prior).
inline float tempoPeriod(const Analysis& A, float hintBpm, int mode) {
    const int H = A.H;
    const int lagMin = 100 * 60 / 220, lagMax = 100 * 60 / 50;
    std::vector<double> ac(lagMax + 2, 0.0);
    for (int L = lagMin - 1; L <= lagMax + 1; ++L)
        for (int h = L; h < H; ++h) ac[L] += (double)A.O[h] * A.O[h - L];
    const float centre = hintBpm > 0 ? hintBpm : 120.0f;
    double best = -1; int bl = 50;
    for (int L = lagMin; L <= lagMax; ++L) {
        float bpm = 6000.0f / L;
        float z = std::log2(bpm / centre);
        double w = std::exp(-0.5 * z * z / (hintBpm > 0 ? 0.08 : 0.9));
        // also reward the 2x lag (a real beat repeats every bar half)
        double v = (ac[L] + 0.5 * (2 * L <= lagMax ? ac[2 * L] : 0.0)) * w;
        if (v > best) { best = v; bl = L; }
    }
    // parabolic refinement
    float P = (float)bl;
    if (bl > lagMin && bl < lagMax) {
        double a = ac[bl - 1], b = ac[bl], c = ac[bl + 1], d = a - 2 * b + c;
        if (d < 0) P = (float)(bl + 0.5 * (a - c) / d);
    }
    if (mode == 1) P *= 2.0f;          // half time
    else if (mode == 2) P *= 0.5f;     // double time
    return P;
}

// Best period (hops) of the onset autocorrelation over hops [a, b), with a
// log-normal prior of width sig (octaves) around centreBpm.
inline float periodIn(const Analysis& A, int a, int b, float centreBpm, float sig) {
    const int lagMin = 100 * 60 / 220, lagMax = 100 * 60 / 50;
    a = std::max(0, a); b = std::min(A.H, b);
    std::vector<double> ac(lagMax + 2, 0.0);
    for (int L = lagMin - 1; L <= lagMax + 1; ++L)
        for (int h = a + L; h < b; ++h) ac[L] += (double)A.O[h] * A.O[h - L];
    double best = -1; int bl = (int)std::lround(6000.0f / centreBpm);
    bl = std::min(lagMax, std::max(lagMin, bl));
    for (int L = lagMin; L <= lagMax; ++L) {
        float z = std::log2((6000.0f / L) / centreBpm);
        double v = (ac[L] + 0.5 * (2 * L <= lagMax ? ac[2 * L] : 0.0)) * std::exp(-0.5 * z * z / (sig * sig));
        if (v > best) { best = v; bl = L; }
    }
    float P = (float)bl;
    if (bl > lagMin && bl < lagMax) {
        double x = ac[bl - 1], y = ac[bl], z = ac[bl + 1], d = x - 2 * y + z;
        if (d < 0) P = (float)(bl + std::max(-0.5, std::min(0.5, 0.5 * (x - z) / d)));
    }
    return P;
}

// Per-hop beat period: one global tempo (prior at 120 BPM or the user's hint),
// then local 12 s windows that may drift but never jump an octave.
inline void localPeriods(const Analysis& A, float hintBpm, int mode, std::vector<float>& Pv) {
    const int H = A.H;
    float P0 = periodIn(A, 0, H, hintBpm > 0 ? hintBpm : 120.0f, hintBpm > 0 ? 0.28f : 0.95f);
    if (mode == 1) P0 *= 2.0f; else if (mode == 2) P0 *= 0.5f;
    P0 = std::max(12.0f, std::min(240.0f, P0));
    const float bpm0 = 6000.0f / P0;
    std::vector<float> wc, wp;
    const int W = 1200, S = 200;
    for (int c = 0; c < H; c += S) {
        float p = periodIn(A, c - W / 2, c + W / 2, bpm0, 0.12f);
        if (p > P0 * 1.3f || p < P0 / 1.3f) p = P0;
        wc.push_back((float)c); wp.push_back(p);
    }
    // median of 5 windows
    std::vector<float> sm(wp.size());
    for (size_t i = 0; i < wp.size(); ++i) {
        std::vector<float> t;
        for (int j = -2; j <= 2; ++j) { int k = (int)i + j; if (k >= 0 && k < (int)wp.size()) t.push_back(wp[k]); }
        std::nth_element(t.begin(), t.begin() + t.size() / 2, t.end()); sm[i] = t[t.size() / 2];
    }
    Pv.assign(H, P0);
    for (int h = 0; h < H; ++h) {
        float f = (float)h / S; int i = (int)f; float u = f - i;
        if (i + 1 < (int)sm.size()) Pv[h] = sm[i] * (1 - u) + sm[i + 1] * u; else if (!sm.empty()) Pv[h] = sm.back();
    }
}

// Ellis DP beat tracker over the whole analysis window. Returns hop indices.
inline void dpBeats(const Analysis& A, const std::vector<float>& Pv, std::vector<int>& beats) {
    const int H = A.H;
    beats.clear();
    if (H < (int)(3 * Pv[0])) return;
    const float alpha = 200.0f;
    std::vector<float> score(H), local(H);
    std::vector<int> back(H, -1);
    for (int h = 0; h < H; ++h) {
        const float sg = std::max(1.0f, Pv[h] / 32.0f);
        const int R = (int)std::ceil(3 * sg);
        float s = 0, w = 0;
        for (int j = -R; j <= R; ++j) { int q = h + j; if (q < 0 || q >= H) continue; float g = std::exp(-0.5f * j * j / (sg * sg)); s += g * A.O[q]; w += g; }
        local[h] = s / w;
    }
    for (int h = 0; h < H; ++h) {
        const float P = Pv[h];
        const int lo = (int)std::floor(P * 0.5f), hi = (int)std::ceil(P * 2.0f);
        float bestv = -1e9f; int bi = -1;
        for (int p = h - hi; p <= h - lo; ++p) {
            if (p < 0) continue;
            float d = std::log((h - p) / P);
            float v = score[p] - alpha * d * d;
            if (v > bestv) { bestv = v; bi = p; }
        }
        score[h] = local[h] + (bi >= 0 ? std::max(0.0f, bestv) : 0.0f);
        back[h] = bi >= 0 && bestv > 0 ? bi : -1;
    }
    // start from the best score in the last period
    int end = H - 1; float bv = -1e9f;
    for (int h = std::max(0, H - (int)Pv[H - 1] - 1); h < H; ++h) if (score[h] > bv) { bv = score[h]; end = h; }
    for (int h = end; h >= 0; h = back[h]) { beats.push_back(h); if (back[h] < 0) break; }
    std::reverse(beats.begin(), beats.end());
}

struct Settings {
    float sensitivity = 50.0f;   // accents: more/fewer off-grid hits
    float bpmHint = 0.0f;        // 0 = auto
    int tempoMode = 0;           // 0 auto, 1 half, 2 double
    float minGap = 0.12f;
};

// Analyse one block: x spans [ts, ts+n/kRate); emits hits whose time is in
// [coreA, coreB).
inline void detectBlock(const float* x, int n, double ts, double coreA, double coreB,
                        const Settings& st, std::vector<Hit>& out) {
    Analysis A; analyse(x, n, ts, A);
    if (!A.H) return;
    const double hs = (double)kHop / kRate;
    // silence: nothing to track
    std::vector<float> r(A.rms);
    int qi = (int)(A.H * 0.9f); std::nth_element(r.begin(), r.begin() + qi, r.end());
    const float r90 = r[qi];
    if (r90 < 1e-4f) return;
    std::vector<float> Pv; localPeriods(A, st.bpmHint, st.tempoMode, Pv);
    std::vector<int> bh; dpBeats(A, Pv, bh);
    // per-group normalisers
    float gn[3];
    for (int k = 0; k < 3; ++k) {
        std::vector<float> t(A.g[k]); int q = (int)(A.H * 0.97f);
        std::nth_element(t.begin(), t.begin() + q, t.end()); gn[k] = 1.0f / std::max(1e-4f, t[q]);
    }
    std::vector<double> cr(A.H + 1, 0.0);
    for (int h = 0; h < A.H; ++h) cr[h + 1] = cr[h] + A.rms[h];
    auto meanR = [&](int a, int b) { a = std::max(0, a); b = std::min(A.H, b); return b > a ? (float)((cr[b] - cr[a]) / (b - a)) : 0.0f; };
    // snap each beat to the strongest onset within +-3 hops; drop beats in silence
    struct B { int h; float s, kl, sn, hi; };
    std::vector<B> beats;
    for (int h : bh) {
        int bi = h; float bv = A.O[h];
        for (int j = h - 3; j <= h + 3; ++j) if (j >= 0 && j < A.H && A.O[j] > bv * 1.15f) { bv = A.O[j]; bi = j; }
        if (meanR(bi - 10, bi + 10) < 0.08f * r90) continue;
        B b; b.h = bi; b.s = bv;
        auto gmax = [&](int k) { float m = 0; for (int j = bi - 2; j <= bi + 2; ++j) if (j >= 0 && j < A.H) m = std::max(m, A.g[k][j] * gn[k]); return m; };
        b.kl = gmax(0); b.sn = gmax(1) * 0.6f + gmax(2) * 0.4f; b.hi = gmax(2);
        beats.push_back(b);
    }
    // bar phase: which of 4 phases carries the most kick
    int phase = 0;
    if (beats.size() >= 8) {
        float acc[4] = {0, 0, 0, 0};
        for (size_t i = 0; i < beats.size(); ++i) acc[i % 4] += beats[i].kl + 0.5f * beats[i].s;
        for (int k = 1; k < 4; ++k) if (acc[k] > acc[phase]) phase = k;
    }
    // drop detection (loudness jump), as in v1
    std::vector<float> jump(A.H, 0.0f);
    for (int h = 0; h < A.H; ++h) {
        float before = meanR(h - 200, h), after = meanR(h, h + 150);
        if (h > 50 && h + 50 < A.H) jump[h] = after > 0.55f * r90 ? after / (before + 1e-4f) : 0.0f;
    }
    auto isDrop = [&](int h) {
        if (jump[h] < 1.9f) return false;
        float mx = 0; for (int j = std::max(0, h - 150); j <= std::min(A.H - 1, h + 150); ++j) mx = std::max(mx, jump[j]);
        return jump[h] >= 0.9f * mx;
    };
    // beat strength 0..1: onset relative, scaled by loudness
    std::vector<float> bs;
    for (auto& b : beats) bs.push_back(b.s);
    float bsMax = 1.0f;
    if (!bs.empty()) { std::vector<float> t(bs); int q = (int)(t.size() * 0.9f); std::nth_element(t.begin(), t.begin() + q, t.end()); bsMax = std::max(0.05f, t[q]); }
    auto emit = [&](int h, float s, int type, bool onBeat, int bar, bool drop) {
        double t = A.t0 + h * hs + kLatency;
        if (t < coreA || t >= coreB) return;
        Hit e; e.t = (float)t; e.s = s; e.type = type; e.drop = drop;
        e.onBeat = onBeat; e.bar = bar;
        e.period = Pv[std::min(A.H - 1, std::max(0, h))] * (float)hs;
        long long slot = (long long)std::floor(t * 100.0 + 0.5);
        e.seed = hashu((uint32_t)(slot * 2654435761LL) ^ 0x9e3779b9u);
        out.push_back(e);
    };
    for (size_t i = 0; i < beats.size(); ++i) {
        auto& b = beats[i];
        float loud = meanR(b.h - 5, b.h + 15) / std::max(1e-5f, r90);
        float s = sat(0.3f + 0.7f * sat(b.s / bsMax)) * sat(0.3f + 0.8f * loud);
        int type = b.kl > b.sn * 1.15f ? HIT_KICK : (b.sn > b.kl * 1.15f ? HIT_SNARE : HIT_OTHER);
        int bar = (int)((i + 4 - phase) % 4);
        bool d = isDrop(b.h);
        if (d) s = std::max(s, 0.95f);
        if (bar == 0) s = std::min(1.0f, s * 1.08f + 0.04f);
        emit(b.h, s, type, true, bar, d);
    }
    // accents: strong onset peaks away from the grid
    const float sens = clampf(st.sensitivity / 100.0f, 0.0f, 1.0f);
    const float thr = 1.05f - 0.75f * sens;     // fraction of the p98 envelope
    const int gap = std::max(3, (int)std::lround(st.minGap * 100.0f));
    size_t bi = 0;
    for (int h = 2; h < A.H - 2; ++h) {
        float v = A.O[h];
        if (v < thr) continue;
        bool peak = true;
        for (int j = h - gap; j <= h + gap && peak; ++j) if (j >= 0 && j < A.H && j != h && (A.O[j] > v || (A.O[j] == v && j < h))) peak = false;
        if (!peak) continue;
        while (bi + 1 < beats.size() && beats[bi + 1].h <= h) ++bi;
        int dmin = 1 << 30;
        for (size_t k = (bi > 0 ? bi - 1 : 0); k < std::min(beats.size(), bi + 2); ++k) dmin = std::min(dmin, std::abs(beats[k].h - h));
        if (dmin < (int)std::max(4.0f, Pv[h] * 0.22f)) continue;   // that's the beat itself
        float kl = A.g[0][h] * gn[0], sn = A.g[1][h] * gn[1] * 0.6f + A.g[2][h] * gn[2] * 0.4f;
        int type = kl > sn * 1.15f ? HIT_KICK : (sn > kl * 1.15f ? HIT_SNARE : HIT_OTHER);
        float loud = meanR(h - 5, h + 15) / std::max(1e-5f, r90);
        float s = sat(0.25f + 0.5f * sat(v / 2.0f)) * sat(0.3f + 0.8f * loud);
        emit(h, s, type, false, -1, isDrop(h));
    }
}

static const float kBlock2 = 8.0f;   // seconds per block
static const float kPad2 = 16.0f;    // context each side (tempo + DP need it)

inline void blockRange2(double a, double b, int& k0, int& k1) {
    k0 = (int)std::floor(a / kBlock2); k1 = (int)std::floor(b / kBlock2);
}
inline double audioStart2(int k0) { return k0 * (double)kBlock2 - kPad2; }
inline double audioEnd2(int k1) { return (k1 + 1) * (double)kBlock2 + kPad2; }

// x holds mono kRate audio starting at audioStart2(k0). Hits of blocks k0..k1.
inline void detectRange2(const float* x, int n, int k0, int k1, const Settings& st, std::vector<Hit>& hits) {
    hits.clear();
    const double base = audioStart2(k0);
    for (int k = k0; k <= k1; ++k) {
        double s0 = k * (double)kBlock2 - kPad2, s1 = (k + 1) * (double)kBlock2 + kPad2;
        int i0 = (int)std::lround((s0 - base) * kRate), i1 = (int)std::lround((s1 - base) * kRate);
        i0 = std::max(0, i0); i1 = std::min(n, i1);
        if (i1 - i0 < kN * 4) continue;
        detectBlock(x + i0, i1 - i0, base + (double)i0 / kRate, k * (double)kBlock2, (k + 1) * (double)kBlock2, st, hits);
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.t < b.t; });
    // block seams: two beats closer than 40% of a period are the same beat
    std::vector<Hit> o;
    for (auto& h : hits) {
        float mg = h.onBeat ? std::max(0.12f, 0.4f * h.period) : st.minGap * 0.8f;
        if (!o.empty() && h.t - o.back().t < mg) {
            if (h.onBeat && !o.back().onBeat) o.back() = h;
            else if (h.onBeat == o.back().onBeat && h.s > o.back().s) o.back() = h;
        } else o.push_back(h);
    }
    hits.swap(o);
}

// Whole-song analysis: one global grid (consistent phase), local tempo drift.
// x: mono kRate samples starting at absolute time ts.
inline void analyseSong(const float* x, int n, double ts, const Settings& st, std::vector<Hit>& hits) {
    hits.clear();
    detectBlock(x, n, ts, -1e30, 1e30, st, hits);
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.t < b.t; });
    std::vector<Hit> o;
    for (auto& h : hits) {
        if (!o.empty() && h.t - o.back().t < 0.06f) { if (h.onBeat && !o.back().onBeat) o.back() = h; }
        else o.push_back(h);
    }
    hits.swap(o);
}

}  // namespace bt
}  // namespace ztae
