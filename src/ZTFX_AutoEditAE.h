/*
 * ZTFX_AutoEditAE.h - After Effects glue shared by the ZT Auto Edit suite:
 * the "Music" parameter group every plugin carries (same names, same order,
 * so one expression or copy-paste drives all four), reading the song layer's
 * audio through PF_CHECKOUT_LAYER_AUDIO, the pixel view (8/16 bpc) and the
 * beat meter overlay.
 */
#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_AutoEdit.h"
#include "ZTFX_BeatTrack.h"
#include "AE_EffectSuites.h"
#include "SPBasic.h"
#include <tuple>
#include <mutex>
#include <map>
#include <memory>

#include <cstring>
#include <vector>

namespace ztae {

// ------------------------------------------------------------- pixel view --
struct View {
    uint8_t* base = nullptr;
    int w = 0, h = 0, rowbytes = 0;
    bool deep = false;
    void init(PF_LayerDef* Ld) {
        base = reinterpret_cast<uint8_t*>(Ld->data); w = Ld->width; h = Ld->height; rowbytes = Ld->rowbytes;
        deep = PF_WORLD_IS_DEEP(Ld) != 0;
    }
    bool valid() const { return base && w > 0 && h > 0; }
    int pixBytes() const { return deep ? (int)sizeof(PF_Pixel16) : (int)sizeof(PF_Pixel); }
    // c = { r, g, b, a } 0..1 straight
    inline void get(int x, int y, float c[4]) const {
        if (deep) {
            const PF_Pixel16& p = reinterpret_cast<const PF_Pixel16*>(base + (size_t)y * rowbytes)[x];
            const float k = 1.0f / 32768.0f; c[0] = p.red * k; c[1] = p.green * k; c[2] = p.blue * k; c[3] = p.alpha * k;
        } else {
            const PF_Pixel& p = reinterpret_cast<const PF_Pixel*>(base + (size_t)y * rowbytes)[x];
            const float k = 1.0f / 255.0f; c[0] = p.red * k; c[1] = p.green * k; c[2] = p.blue * k; c[3] = p.alpha * k;
        }
    }
    inline void put(int x, int y, const float c[4]) const {
        if (deep) {
            PF_Pixel16& p = reinterpret_cast<PF_Pixel16*>(base + (size_t)y * rowbytes)[x];
            auto q = [](float v) { return (A_u_short)(sat(v) * 32768.0f + 0.5f); };
            p.red = q(c[0]); p.green = q(c[1]); p.blue = q(c[2]); p.alpha = q(c[3]);
        } else {
            PF_Pixel& p = reinterpret_cast<PF_Pixel*>(base + (size_t)y * rowbytes)[x];
            auto q = [](float v) { return (A_u_char)(sat(v) * 255.0f + 0.5f); };
            p.red = q(c[0]); p.green = q(c[1]); p.blue = q(c[2]); p.alpha = q(c[3]);
        }
    }
    void clear() const { for (int y = 0; y < h; ++y) std::memset(base + (size_t)y * rowbytes, 0, (size_t)pixBytes() * w); }
};

// Edge handling when the frame moves away from the border.
enum EdgeMode { EM_MIRROR = 1, EM_TILE, EM_EXTEND, EM_TRANSPARENT };

inline int edgeIdx(int i, int n, int mode, bool& out) {
    out = false;
    if (i >= 0 && i < n) return i;
    switch (mode) {
        case EM_TILE: { int m = i % n; return m < 0 ? m + n : m; }
        case EM_MIRROR: {
            int p = 2 * n; int m = i % p; if (m < 0) m += p;
            return m < n ? m : p - 1 - m;
        }
        case EM_EXTEND: return i < 0 ? 0 : n - 1;
        default: out = true; return 0;
    }
}

// Premultiplied bilinear sample; returns straight rgba in c.
inline void sampleP(const View& v, float x, float y, int mode, float c[4]) {
    float fx = std::floor(x - 0.5f), fy = std::floor(y - 0.5f);
    float ax = x - 0.5f - fx, ay = y - 0.5f - fy;
    int x0 = (int)fx, y0 = (int)fy;
    float acc[4] = { 0, 0, 0, 0 };
    for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
        float wgt = (i ? ax : 1.0f - ax) * (j ? ay : 1.0f - ay);
        if (wgt <= 0.0f) continue;
        bool o1, o2; int xi = edgeIdx(x0 + i, v.w, mode, o1), yi = edgeIdx(y0 + j, v.h, mode, o2);
        if (o1 || o2) continue;
        float p[4]; v.get(xi, yi, p);
        acc[0] += p[0] * p[3] * wgt; acc[1] += p[1] * p[3] * wgt; acc[2] += p[2] * p[3] * wgt; acc[3] += p[3] * wgt;
    }
    if (acc[3] > 1e-6f) { c[0] = acc[0] / acc[3]; c[1] = acc[1] / acc[3]; c[2] = acc[2] / acc[3]; }
    else { c[0] = c[1] = c[2] = 0.0f; }
    c[3] = acc[3];
}

// 3-pass box blur of one float plane (~gaussian).
inline void boxBlur(std::vector<float>& v, int w, int h, int rad) {
    if (rad < 1) return;
    std::vector<float> tmp(v.size());
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            float acc = 0; int n = 0;
            for (int x = -rad; x <= rad; ++x) { int xi = std::min(w - 1, std::max(0, x)); acc += v[(size_t)y * w + xi]; ++n; }
            for (int x = 0; x < w; ++x) {
                tmp[(size_t)y * w + x] = acc / n;
                int xa = std::max(0, x - rad), xb = std::min(w - 1, x + rad + 1);
                acc += v[(size_t)y * w + xb] - v[(size_t)y * w + xa];
            }
        }
        for (int x = 0; x < w; ++x) {
            float acc = 0; int n = 0;
            for (int y = -rad; y <= rad; ++y) { int yi = std::min(h - 1, std::max(0, y)); acc += tmp[(size_t)yi * w + x]; ++n; }
            for (int y = 0; y < h; ++y) {
                v[(size_t)y * w + x] = acc / n;
                int ya = std::max(0, y - rad), yb = std::min(h - 1, y + rad + 1);
                acc += tmp[(size_t)yb * w + x] - tmp[(size_t)ya * w + x];
            }
        }
    }
}

// --------------------------------------------------------- Music params ----
// Every plugin in the suite adds this block (in this order) at index `base`.
enum {
    MB_TOPIC = 0, MB_LAYER, MB_SOURCE, MB_REACT, MB_TEMPO, MB_SENS, MB_MINS, MB_GAP, MB_SYNC,
    MB_BPM, MB_BOFF, MB_BAR, MB_METER, MB_END, MB_COUNT
};
enum { SRC_SONG = 1, SRC_BPM };

#define ZTAE_ADD_MUSIC(BASE, DEFREACT)                                                              \
    AEFX_CLR_STRUCT(def); PF_ADD_TOPIC("Music (beat source)", (BASE) + ztae::MB_TOPIC);              \
    AEFX_CLR_STRUCT(def); PF_ADD_LAYER("Song Layer", PF_LayerDefault_NONE, (BASE) + ztae::MB_LAYER); \
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Beat Source", 2, 1, "Song Layer (auto detect)|BPM Grid", (BASE) + ztae::MB_SOURCE); \
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("React To", 8, (DEFREACT), "Every Hit (beats + accents)|Strong Hits|Kicks (bass)|Snares and Claps|Drops Only|Beats Only (on the grid)|Downbeats (1 per bar)|Off-beat Accents", (BASE) + ztae::MB_REACT); \
    AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Tempo", 4, 1, "Auto|Half Time|Double Time|Near the BPM below", (BASE) + ztae::MB_TEMPO); \
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Sensitivity", 0, 100, 0, 100, 50, PF_Precision_INTEGER, 0, 0, (BASE) + ztae::MB_SENS); \
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Ignore Hits Below %", 0, 100, 0, 100, 15, PF_Precision_INTEGER, 0, 0, (BASE) + ztae::MB_MINS); \
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Min Frames Between Hits", 1, 48, 1, 24, 4, PF_Precision_INTEGER, 0, 0, (BASE) + ztae::MB_GAP); \
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Sync Offset (frames)", -24, 24, -6, 6, 0, PF_Precision_INTEGER, 0, 0, (BASE) + ztae::MB_SYNC); \
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("BPM", 40, 260, 60, 200, 120, PF_Precision_TENTHS, 0, 0, (BASE) + ztae::MB_BPM); \
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("First Beat (s)", -10, 600, 0, 4, 0, PF_Precision_HUNDREDTHS, 0, 0, (BASE) + ztae::MB_BOFF); \
    AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Beats per Bar", 1, 8, 1, 8, 4, PF_Precision_INTEGER, 0, 0, (BASE) + ztae::MB_BAR); \
    AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Show Beat Meter", 0, 0, (BASE) + ztae::MB_METER);   \
    AEFX_CLR_STRUCT(def); PF_END_TOPIC((BASE) + ztae::MB_END);

struct Music {
    int source = SRC_SONG, react = HF_ALL, bar = 4, tempoMode = 0;
    float bpmHint = 0;
    float sens = 50, minS = 0.15f, gapFrames = 4, syncFrames = 0, bpm = 120, firstBeat = 0;
    bool meter = false;
    bool songOk = false;      // audio was read
};

inline void readMusic(PF_ParamDef* params[], int base, Music& m) {
    m.source = params[base + MB_SOURCE]->u.pd.value;
    m.react = params[base + MB_REACT]->u.pd.value;
    {
        int tm = params[base + MB_TEMPO]->u.pd.value;   // 1 auto, 2 half, 3 double, 4 near BPM
        m.tempoMode = tm == 2 ? 1 : (tm == 3 ? 2 : 0);
        m.bpmHint = tm == 4 ? (float)params[base + MB_BPM]->u.fs_d.value : 0.0f;
    }
    m.sens = (float)params[base + MB_SENS]->u.fs_d.value;
    m.minS = (float)params[base + MB_MINS]->u.fs_d.value / 100.0f;
    m.gapFrames = (float)params[base + MB_GAP]->u.fs_d.value;
    m.syncFrames = (float)params[base + MB_SYNC]->u.fs_d.value;
    m.bpm = (float)params[base + MB_BPM]->u.fs_d.value;
    m.firstBeat = (float)params[base + MB_BOFF]->u.fs_d.value;
    m.bar = std::max(1, (int)std::lround(params[base + MB_BAR]->u.fs_d.value));
    m.meter = params[base + MB_METER]->u.bd.value != 0;
}

// Read mono kRate audio of the song layer for effect-layer seconds [t0, t1)
// into x (x[0] = t0). Times before 0 stay silent. Returns the peak level.
inline double readSongAudio(PF_InData* in_data, int layerParam, double t0, double t1, std::vector<float>& x) {
    const int N = std::max(0, (int)std::lround((t1 - t0) * kRate));
    x.assign((size_t)N, 0.0f);
    double rs0 = std::max(0.0, t0);
    const A_u_long ts = in_data->time_scale ? in_data->time_scale : 1;
    A_long st = (A_long)std::llround(rs0 * ts), du = (A_long)std::llround((t1 - rs0) * ts);
    if (du <= 0 || N <= 0) return 0.0;
    PF_LayerAudio au = nullptr;
    PF_Err e = in_data->inter.checkout_layer_audio(in_data->effect_ref, (PF_ParamIndex)layerParam, st, du, ts,
                                                   (PF_UFixed)((A_u_long)kRate << 16), 2, 1, 1, &au);
    if (e != PF_Err_NONE || !au) return 0.0;
    double peak = 0.0;
    PF_SndSamplePtr data = nullptr; A_long ns = 0;
    if (in_data->inter.get_audio_data(in_data->effect_ref, au, &data, &ns, nullptr, nullptr, nullptr, nullptr) == PF_Err_NONE && data && ns > 0) {
        const int16_t* s = reinterpret_cast<const int16_t*>(data);
        const int off = (int)std::lround((rs0 - t0) * kRate);
        for (A_long i = 0; i < ns; ++i) {
            int j = off + (int)i; if (j < 0 || j >= N) continue;
            x[(size_t)j] = s[i] / 32768.0f; peak = std::max(peak, (double)std::fabs(x[(size_t)j]));
        }
    }
    in_data->inter.checkin_layer_audio(in_data->effect_ref, au);
    return peak;
}

// Every hit of the song over the whole effect layer, from one whole-song
// analysis (ZTFX_BeatTrack.h). Ask AE about the entire audio layer before
// reusing a result. Two songs may have identical probes and different beats.
struct SongStateSuite {
    SPBasicSuite* broker;
    const PF_ParamUtilsSuite3* suite = nullptr;
    explicit SongStateSuite(PF_InData* in) : broker(in->pica_basicP) {
        if (broker && broker->AcquireSuite(kPFParamUtilsSuite, kPFParamUtilsSuiteVersion3,
            reinterpret_cast<const void**>(&suite)) != kSPNoError) suite = nullptr;
    }
    ~SongStateSuite() { if (suite) broker->ReleaseSuite(kPFParamUtilsSuite, kPFParamUtilsSuiteVersion3); }
};
inline std::shared_ptr<const std::vector<Hit>> songHits(PF_InData* in_data, int layerParam, const Music& m, float fps) {
    const A_u_long tsc = in_data->time_scale ? in_data->time_scale : 1;
    double dur = (double)in_data->total_time / (double)tsc;
    if (!(dur > 0.1)) dur = 600.0;
    dur = std::min(dur, 900.0);
    using Key = std::tuple<uintptr_t,int,double,float,float,float,int,float>;
    const Key key{reinterpret_cast<uintptr_t>(in_data->effect_ref), layerParam, dur,
                  fps, m.sens, m.gapFrames, m.tempoMode, m.bpmHint};
    struct Entry { PF_State state; std::shared_ptr<const std::vector<Hit>> hits; };
    static std::mutex mu;
    static std::map<Key,Entry> cache;
    SongStateSuite api(in_data);
    PF_State state{};
    const bool canCache = api.suite && api.suite->PF_GetCurrentState(in_data->effect_ref,
        layerParam, nullptr, nullptr, &state) == PF_Err_NONE;
    if (canCache) {
        Entry previous{};
        {
            std::lock_guard<std::mutex> lock(mu);
            auto it = cache.find(key);
            if (it != cache.end()) previous = it->second;
        }
        A_Boolean same = 0;
        if (previous.hits && !api.suite->PF_AreStatesIdentical(in_data->effect_ref,
            &previous.state, &state, &same) && same) return previous.hits;
    }
    std::vector<float> x;
    if (readSongAudio(in_data, layerParam, 0.0, dur, x) < 1e-4) return nullptr;
    bt::Settings st; st.sensitivity = m.sens; st.minGap = std::max(0.05f, m.gapFrames / std::max(1.0f, fps));
    st.tempoMode = m.tempoMode; st.bpmHint = m.bpmHint;
    auto hits = std::make_shared<std::vector<Hit>>();
    bt::analyseSong(x.data(), (int)x.size(), 0.0, st, *hits);
    if (canCache) {
        std::lock_guard<std::mutex> lock(mu);
        if (cache.size() >= 12 && !cache.count(key)) cache.erase(cache.begin());
        cache[key] = {state, hits};
    }
    return hits;
}

// Read the song layer's audio and return every hit in [t-back, t+fwd]
// (layer seconds), unfiltered. Hit times are shifted by Sync Offset.
inline void fetchHits(PF_InData* in_data, int layerParam, Music& m, double t, double back, double fwd,
                      float fps, std::vector<Hit>& hits) {
    hits.clear();
    const double sync = m.syncFrames / std::max(1.0f, fps);
    const double a = t - back - sync, b = t + fwd - sync;
    if (m.source == SRC_BPM) {
        bpmHits(a, b, m.bpm, m.firstBeat, m.bar, hits);
        for (auto& h : hits) h.t = (float)(std::floor((h.t + sync) * fps + 0.5) / fps);
        m.songOk = true;
        return;
    }
    int k0, k1; blockRange(a, b, k0, k1);
    double s0 = audioStart(k0), s1 = audioEnd(k1);
    const int N = (int)std::lround((s1 - s0) * kRate);
#ifdef __EMSCRIPTEN__
    // Browser live preview (zinktools.com): the web host has no audio, so react to a
    // built-in demo beat - 120 BPM, a drop on the first beat of every second bar.
    if (!in_data->inter.checkout_layer_audio || true) {
        bpmHits(a, b, 120.0f, 0.0f, 4, hits);
        for (auto& h : hits) {
            long long beat = (long long)std::llround(h.t * 2.0);
            h.drop = (((beat % 8) + 8) % 8) == 0;
            if (h.drop) h.s = 1.0f;
            h.t = (float)(std::floor((h.t + sync) * fps + 0.5) / fps);
        }
        m.songOk = true;
        return;
    }
#endif
    if (!in_data->inter.checkout_layer_audio) return;
    {   // v2: whole-song beat tracking, cached (see songHits)
        std::shared_ptr<const std::vector<Hit>> all = songHits(in_data, layerParam, m, fps);
        if (!all) return;
        for (const Hit& h0 : *all) {
            if (h0.t < a - 0.1 || h0.t > b + 0.1) continue;
            Hit h = h0;
            h.t = (float)(std::floor((h.t + sync) * fps + 0.5) / fps);
            hits.push_back(h);
        }
        m.songOk = true;
        return;
    }
    if (N <= 0) return;
    std::vector<float> x((size_t)N, 0.0f);
    // AE may refuse times before 0: read from max(0, s0) and leave the rest silent
    double rs0 = std::max(0.0, s0);
    const A_u_long ts = in_data->time_scale ? in_data->time_scale : 1;
    A_long st = (A_long)std::llround(rs0 * ts), du = (A_long)std::llround((s1 - rs0) * ts);
    if (du <= 0) return;
    PF_LayerAudio au = nullptr;
    PF_Err e = in_data->inter.checkout_layer_audio(in_data->effect_ref, (PF_ParamIndex)layerParam, st, du, ts,
                                                   (PF_UFixed)((A_u_long)kRate << 16), 2, 1, 1, &au);
    if (e != PF_Err_NONE || !au) return;
    PF_SndSamplePtr data = nullptr; A_long ns = 0;
    if (in_data->inter.get_audio_data(in_data->effect_ref, au, &data, &ns, nullptr, nullptr, nullptr, nullptr) == PF_Err_NONE && data && ns > 0) {
        const int16_t* s = reinterpret_cast<const int16_t*>(data);
        const int off = (int)std::lround((rs0 - s0) * kRate);
        double peak = 0.0;
        for (A_long i = 0; i < ns; ++i) {
            int j = off + (int)i; if (j < 0 || j >= N) continue;
            x[(size_t)j] = s[i] / 32768.0f; peak = std::max(peak, (double)std::fabs(x[(size_t)j]));
        }
        m.songOk = peak > 1e-4;
    }
    in_data->inter.checkin_layer_audio(in_data->effect_ref, au);
    if (!m.songOk) return;
    DetectSettings ds; ds.sensitivity = m.sens; ds.minGap = std::max(0.05f, m.gapFrames / std::max(1.0f, fps));
    detectRange(x.data(), N, k0, k1, ds, hits);
    // snap each hit to the nearest frame: the flash lands ON the hit's frame, never one late
    for (auto& h : hits) h.t = (float)(std::floor((h.t + sync) * fps + 0.5) / fps);
}

// ------------------------------------------------------------ beat meter --
// A strip at the bottom: 2 s of past and future hits as bars (height =
// strength; orange kick, cyan snare, white other, red outline = drop), the
// current frame as a line, and a red bar when the song layer is unreadable.
inline void drawMeter(const View& d, const std::vector<Hit>& all, double t, int react, float minS, bool ok, float ds) {
    const int H = std::max(12, (int)(70 * ds)), y0 = d.h - H - (int)(10 * ds);
    if (y0 < 0) return;
    const float span = 2.0f;
    for (int y = y0; y < y0 + H; ++y) for (int x = 0; x < d.w; ++x) {
        float c[4]; d.get(x, y, c);
        c[0] *= 0.35f; c[1] *= 0.35f; c[2] *= 0.35f; c[3] = std::max(c[3], 0.85f);
        if (!ok) { c[0] = 0.6f; c[1] = 0.05f; c[2] = 0.05f; }
        d.put(x, y, c);
    }
    if (!ok) return;
    for (auto& h : all) {
        float u = (float)(h.t - t);
        if (u < -span || u > span) continue;
        int cx = (int)((u / span * 0.5f + 0.5f) * d.w);
        bool pass = passes(h, react, minS);
        float col[4] = { 1, 1, 1, 1 };
        if (h.type == HIT_KICK) { col[0] = 1.0f; col[1] = 0.55f; col[2] = 0.1f; }
        else if (h.type == HIT_SNARE) { col[0] = 0.2f; col[1] = 0.85f; col[2] = 1.0f; }
        if (!pass) { col[0] *= 0.35f; col[1] *= 0.35f; col[2] *= 0.35f; }
        int bh = (int)(h.s * (H - 4)), half = std::max(1, (int)(3 * ds));
        for (int y = y0 + H - 2 - bh; y < y0 + H - 2; ++y) for (int x = cx - half; x <= cx + half; ++x) {
            if (x < 0 || x >= d.w || y < 0 || y >= d.h) continue;
            float c2[4] = { col[0], col[1], col[2], 1.0f };
            if (h.drop && (x == cx - half || x == cx + half)) { c2[0] = 1; c2[1] = 0.1f; c2[2] = 0.1f; }
            d.put(x, y, c2);
        }
    }
    int mx = d.w / 2;
    for (int y = y0; y < y0 + H; ++y) { float c[4] = { 1, 1, 0.2f, 1 }; if (mx < d.w) d.put(mx, y, c); }
}

} // namespace ztae
