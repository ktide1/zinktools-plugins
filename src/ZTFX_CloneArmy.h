/*
 * ZTFX_CloneArmy.h -- the renderer behind ZT Clone Army.
 *
 * The anime shadow-clone moment: one character layer becomes a formation of
 * copies. Every copy can be the SAME layer at a DIFFERENT TIME, so the crowd
 * moves out of sync instead of in lock-step, and each copy can pop in out of a
 * crisp cel-shaded smoke puff.
 *
 * HOW IT IS BUILT
 *   - THE FORMATION is a set of slots on a ground plane: u is sideways (in
 *     units of Spacing), r is depth (rows behind the original; negative is in
 *     front). The original stands in slot (0,0). Formation Angle turns the slots
 *     on the ground, Random Placement jitters them.
 *   - PERSPECTIVE. A slot r rows back is drawn at scale s = 1 / (1 + 0.5*D*r)
 *     (D = Depth Spread) and its feet slide toward the Horizon line by the same
 *     factor, which is exactly a pinhole camera looking at a flat floor. Far
 *     clones also fog toward Depth Fog Colour.
 *   - TIME. Clone k samples the layer k * Time Offset frames in the past (plus
 *     jitter), never before the layer's start. Clones that share a time share
 *     one checked-out frame. The plan lists the distinct offsets; the plugin
 *     checks each out once.
 *   - SPAWN. Spawn Progress sweeps a threshold across the clones in Spawn
 *     Order. Each clone's smoke puff is timed from the frame its threshold was
 *     crossed, read from the progress value at the last 14 frames, so the puff
 *     plays out over ~12 frames whatever the keyframes look like.
 *   - SMOKE is a signed-distance cluster of round lobes with hard edges, a
 *     dark outline, a shadow tone and a highlight tone picked per lobe from the
 *     light direction, and noise holes that eat it away as it dissolves. Nothing
 *     is blurred, so it reads as drawn.
 *   - COMPOSITING is premultiplied float, back to front, one row at a time on a
 *     thread pool. Pixels are 8-bit straight-alpha ARGB on the way in and out.
 *
 * No AE calls in here. Shared with tests/clonearmy_preview.cpp.
 */

#pragma once

#include "ZTFX_Common.h"
#include <thread>

namespace ztfx {
namespace clonearmy {

enum Formation  { F_LINE = 1, F_WEDGE, F_RING, F_ROWS, F_PYRAMID, F_SWARM, F_SPIRAL };
enum Style      { S_SOLID = 1, S_SHADOW, S_GHOST, S_HOLO };
enum Mirror     { M_NONE = 1, M_ALT, M_RANDOM };
enum SpawnStyle { SP_POP = 1, SP_SPLIT, SP_SLIDE, SP_FADE };
enum SpawnOrder { SO_CENTRE = 1, SO_LR, SO_RANDOM, SO_BACK };

constexpr int   kHistory  = 14;     // spawn-progress samples read back (frames)
constexpr float kPuffLife = 12.0f;  // frames a smoke puff lasts

struct Params {
    int   formation   = F_WEDGE;
    int   clones      = 8;
    float spacing     = 260.0f;     // output px between neighbouring front slots
    float centreX     = -1.0f;      // output px; <0 = layer centre
    float centreY     = -1.0f;
    float angle       = 0.0f;       // degrees, turns the formation on the ground
    float depth       = 0.6f;       // 0 flat .. 2 steep
    float horizon     = 0.30f;      // fraction of layer height
    float randomPlace = 0.15f;      // 0..1

    float offsetPer   = 3.0f;       // frames per clone
    float jitter      = 0.0f;       // frames
    int   mirror      = M_NONE;
    float scaleVar    = 0.06f;      // 0..1

    int   style       = S_SOLID;
    float tint[3]     = {0.24f, 0.20f, 0.43f};
    float tintAmt     = 0.0f;
    float fog[3]      = {0.55f, 0.60f, 0.72f};
    float fogAmt      = 0.40f;
    float rim[3]      = {1.0f, 0.92f, 0.72f};
    float rimWidth    = 3.0f;       // output px
    float rimAngle    = 315.0f;     // degrees the light comes FROM, 0 = above, clockwise
    float contact     = 0.5f;

    float spawn       = 1.0f;
    int   spawnStyle  = SP_POP;
    int   spawnOrder  = SO_CENTRE;
    float smoke       = 0.8f;
    float smokeCol[3] = {0.95f, 0.95f, 0.97f};

    bool  showOriginal  = true;
    bool  originalFront = false;
    uint32_t seed       = 1u;

    float unit        = 1.0f;       // output px per full-res px (downsample)
    int   frame       = 0;          // current frame number (hologram flicker)
    int   layerFrame  = 1 << 30;    // frames since the layer's start (offset clamp)
    std::vector<float> spawnHist;   // progress at t-13 .. t, oldest first; empty = no puffs
    bool  debugIds    = false;      // test only: flat colour per item, red = id + 1
};

struct Box {
    int x0 = 0, y0 = 0, x1 = -1, y1 = -1;   // inclusive
    bool ok() const { return x1 >= x0 && y1 >= y0; }
};

// Bounding box of pixels with alpha above a threshold.
inline Box alphaBox(const Img& im, int thr = 8) {
    Box b; b.x0 = im.w; b.y0 = im.h; b.x1 = -1; b.y1 = -1;
    for (int y = 0; y < im.h; ++y) {
        const PF_Pixel* p = im.row(y);
        int lo = -1, hi = -1;
        for (int x = 0; x < im.w; ++x) if (p[x].alpha > thr) { lo = x; break; }
        if (lo < 0) continue;
        for (int x = im.w - 1; x >= lo; --x) if (p[x].alpha > thr) { hi = x; break; }
        b.x0 = std::min(b.x0, lo); b.x1 = std::max(b.x1, hi);
        b.y0 = std::min(b.y0, y);  b.y1 = std::max(b.y1, y);
    }
    if (b.x1 < 0) { b = Box(); }
    return b;
}

// One thing that gets drawn: the original or a clone (body, contact shadow, puff).
struct Item {
    bool  original = false;
    int   id = 0;              // 0 = original, 1..N clones (slot order)
    float u = 0, r = 0;        // ground slot (after angle / random)
    float depthKey = 0;        // larger = farther, drawn first
    int   offset = 0;          // frames back
    int   frameSlot = 0;       // index into Plan::offsets
    // body transform: screen = Q + k * F * (src - Pv), F = (flip, 1)
    float Qx = 0, Qy = 0, Pvx = 0, Pvy = 0, k = 1, flip = 1;
    float alpha = 1;           // body opacity (spawn fade)
    float fogT = 0;            // 0 near .. 1 far
    float s = 1;               // final (spawned) scale
    float tx = 0, ty = 0;      // final screen feet position
    bool  visible = true;      // body drawn at all
    // contact shadow
    float shX = 0, shY = 0, shRx = 0, shRy = 0, shA = 0;
    // smoke puff
    float puffX = 0, puffY = 0, puffR = 0, puffPh = -1;  // ph in [0,1) when live
    uint32_t puffSeed = 0;
};

struct Plan {
    std::vector<Item> items;     // back to front
    std::vector<int>  offsets;   // distinct frame offsets, offsets[0] == 0
    float ax = 0, ay = 0;        // feet anchor of the original (layer px)
    float bodyH = 0, bodyW = 0, bodyCY = 0;
    bool  passthrough = false;
};

inline float easeOutCubic(float e) { e = saturate(e); const float q = 1 - e; return 1 - q * q * q; }
inline float easeOutBack(float e) {
    e = saturate(e); const float c1 = 1.70158f, c3 = c1 + 1.0f, q = e - 1.0f;
    return 1.0f + c3 * q * q * q + c1 * q * q;
}

// Ground slots for N clones, nearest first. Original is at (0,0) and not listed.
inline std::vector<std::pair<float, float>> slots(int formation, int N, uint32_t seed) {
    std::vector<std::pair<float, float>> s;
    s.reserve((size_t)N);
    switch (formation) {
    case F_LINE:
        for (int k = 1; k <= N; ++k) { const int j = (k + 1) / 2; s.push_back({(k & 1 ? 1.0f : -1.0f) * j, 0.0f}); }
        break;
    case F_WEDGE:
        for (int k = 1; k <= N; ++k) { const int j = (k + 1) / 2; s.push_back({(k & 1 ? 1.0f : -1.0f) * j * 0.8f, j * 0.85f}); }
        break;
    case F_RING: {
        const float R = std::max(1.3f, (float)N * 0.95f / (2.0f * kPI));
        for (int k = 1; k <= N; ++k) {
            const float th = 2.0f * kPI * ((float)k - 0.5f) / (float)N;
            s.push_back({R * std::sin(th), R * std::cos(th) * 0.85f});
        }
        break;
    }
    case F_ROWS: {
        int wr = std::max(3, (int)std::lround(std::sqrt((float)N * 1.7f)));
        if (!(wr & 1)) ++wr;
        const int half = wr / 2;
        // front row flanks the original
        for (int j = 1; j <= half && (int)s.size() < N; ++j) {
            s.push_back({(float)j, 0.0f});
            if ((int)s.size() < N) s.push_back({-(float)j, 0.0f});
        }
        for (int row = 1; (int)s.size() < N; ++row) {
            const float st = (row & 1) ? 0.5f : 0.0f;
            std::vector<float> us;
            for (int i = -half; i <= half; ++i) us.push_back((float)i + st);
            if (st > 0) us.push_back(-(float)half - 0.5f);
            std::sort(us.begin(), us.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b) || (std::fabs(a) == std::fabs(b) && a > b); });
            for (float u : us) { if ((int)s.size() >= N) break; s.push_back({u * 0.95f, row * 0.8f}); }
        }
        break;
    }
    case F_PYRAMID:
        for (int row = 1; (int)s.size() < N; ++row) {
            std::vector<float> us;
            for (int i = 0; i <= row; ++i) us.push_back(-(float)row * 0.5f + (float)i);
            std::sort(us.begin(), us.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b) || (std::fabs(a) == std::fabs(b) && a > b); });
            for (float u : us) { if ((int)s.size() >= N) break; s.push_back({u * 0.9f, row * 0.8f}); }
        }
        break;
    case F_SWARM: {
        const float R = 0.75f * std::sqrt((float)N) + 1.0f;
        uint32_t c = 0;
        for (int k = 0; k < N; ++k) {
            float bu = 0, br = 0, bestD = -1;
            for (int a = 0; a < 60; ++a, ++c) {          // best of many candidates: blue-noise spread
                const float u = (hash2(seed + 11u, c * 2u) * 2.0f - 1.0f) * R * 1.3f;
                const float r = -0.35f * R + hash2(seed + 11u, c * 2u + 1u) * 1.5f * R;
                float d = std::sqrt(u * u + r * r);
                for (auto& q : s) d = std::min(d, std::sqrt((u - q.first) * (u - q.first) + (r - q.second) * (r - q.second) * 1.6f));
                if (d > bestD) { bestD = d; bu = u; br = r; }
                if (a >= 12 && bestD > 0.95f) break;
            }
            s.push_back({bu, br});
        }
        std::sort(s.begin(), s.end(), [](const std::pair<float, float>& a, const std::pair<float, float>& b) {
            return a.first * a.first + a.second * a.second < b.first * b.first + b.second * b.second; });
        break;
    }
    case F_SPIRAL:
    default:
        for (int k = 1; k <= N; ++k) {
            const float a = (float)k * 0.95f + kPI;            // start behind-left, curl round
            const float rad = 0.75f + 0.36f * (float)k;
            s.push_back({rad * std::sin(a) * 1.1f, rad * std::cos(a) * 0.8f + 0.25f * (float)k * 0.25f});
        }
        break;
    }
    return s;
}

// Puff age (frames since progress crossed th) from the progress history; <0 if no puff.
inline float puffAge(const std::vector<float>& h, float th) {
    const int n = (int)h.size();
    if (n == 0 || h[n - 1] <= th) return -1.0f;
    for (int j = 1; j < n; ++j) {
        const float pNew = h[n - j], pOld = h[n - 1 - j];
        if (pOld <= th) {
            const float den = pNew - pOld;
            // q: where between the two frames the threshold was crossed. The
            // first frame the clone shows is age 0.
            const float q = den > 1e-6f ? saturate((th - pOld) / den) : 0.0f;
            return std::max(0.0f, (float)j - q - 1.0f);
        }
    }
    return -1.0f;   // was already past threshold before the window: long gone
}

// Build the plan. cur = the current-time frame (for anchor / body size).
inline Plan plan(const Params& P, const Box& curBox, int W, int H) {
    Plan pl;
    pl.offsets.push_back(0);
    const int N = std::max(0, std::min(60, P.clones));
    if (N == 0 || P.spawn <= 0.0f || W <= 0 || H <= 0) { pl.passthrough = true; return pl; }

    if (curBox.ok()) {
        pl.ax = 0.5f * (curBox.x0 + curBox.x1); pl.ay = (float)curBox.y1;
        pl.bodyH = (float)(curBox.y1 - curBox.y0 + 1); pl.bodyW = (float)(curBox.x1 - curBox.x0 + 1);
        pl.bodyCY = 0.5f * (curBox.y0 + curBox.y1);
    } else {
        pl.ax = W * 0.5f; pl.ay = H * 0.8f; pl.bodyH = H * 0.5f; pl.bodyW = H * 0.25f; pl.bodyCY = H * 0.55f;
    }
    const float ox = pl.ax + (P.centreX >= 0 ? P.centreX - W * 0.5f : 0.0f);
    const float oy = pl.ay + (P.centreY >= 0 ? P.centreY - H * 0.5f : 0.0f);
    const float hy = P.horizon * (float)H;
    const float D = std::max(0.0f, P.depth);
    const float ang = P.angle * kPI / 180.0f, ca = std::cos(ang), sa = std::sin(ang);

    auto sl = slots(P.formation, N, P.seed);
    const float sp = std::max(0.0f, P.spacing);

    // scale for a slot; clamp so near clones never balloon past 1.4x
    auto scaleAt = [&](float r) {
        const float den = std::max(1.0f / 1.4f, 1.0f + 0.5f * D * r);
        return 1.0f / den;
    };

    float rMax = 0.0f;
    std::vector<Item> clones;
    clones.reserve((size_t)N);
    for (int k = 0; k < N; ++k) {
        float u = sl[(size_t)k].first, r = sl[(size_t)k].second;
        const uint32_t ck = P.seed * 7919u + (uint32_t)k * 131u;
        u += (hash2(ck, 1u) - 0.5f) * P.randomPlace * 1.2f;
        r += (hash2(ck, 2u) - 0.5f) * P.randomPlace * 0.9f;
        const float ru = u * ca - r * sa, rr = u * sa + r * ca;
        Item it; it.u = ru; it.r = rr;
        clones.push_back(it);
    }
    // Nobody stands much nearer the camera than the original: a ring, swarm or
    // spiral is pushed back so its front edge is just ahead of slot 0.
    float rMin = 0.0f;
    for (auto& it : clones) rMin = std::min(rMin, it.r);
    const float rShift = std::max(0.0f, -0.5f - rMin);
    for (int k = 0; k < N; ++k) {
        const uint32_t ck = P.seed * 7919u + (uint32_t)k * 131u;
        Item& it = clones[(size_t)k];
        const float ru = it.u, rr = it.r + rShift;
        it = Item(); it.id = k + 1; it.u = ru; it.r = rr;
        rMax = std::max(rMax, rr);
        float s = scaleAt(rr);
        s *= 1.0f + (hash2(ck, 3u) - 0.5f) * 2.0f * P.scaleVar * 0.35f;
        it.s = std::max(0.05f, s);
        const float lift = rr * sp * 0.25f * std::max(0.0f, 1.0f - D * 2.0f);
        it.tx = ox + ru * sp * scaleAt(rr);
        it.ty = hy + (oy - hy) * scaleAt(rr) - lift;
        it.flip = 1.0f;
        if (P.mirror == M_ALT && (k & 1) == 0) it.flip = -1.0f;
        if (P.mirror == M_RANDOM && hash2(ck, 4u) < 0.5f) it.flip = -1.0f;
        float off = (float)(k + 1) * P.offsetPer + (hash2(ck, 5u) * 2.0f - 1.0f) * P.jitter;
        int io = (int)std::lround(std::max(0.0f, off));
        io = std::min(io, std::max(0, P.layerFrame));
        it.offset = io;
        it.depthKey = rr + std::fabs(ru) * 0.01f;
    }
    for (auto& it : clones) it.fogT = rMax > 1e-3f ? saturate(it.r / std::max(rMax, 1.0f)) : 0.0f;

    // spawn order rank -> threshold
    std::vector<int> ord((size_t)N);
    for (int i = 0; i < N; ++i) ord[(size_t)i] = i;
    auto key = [&](int i) -> float {
        const Item& it = clones[(size_t)i];
        switch (P.spawnOrder) {
        case SO_LR:     return it.tx;
        case SO_RANDOM: return hash2(P.seed * 31u + 7u, (uint32_t)i);
        case SO_BACK:   return -it.r;
        default:        return std::sqrt(it.u * it.u + it.r * it.r);
        }
    };
    std::stable_sort(ord.begin(), ord.end(), [&](int a, int b) { return key(a) < key(b); });
    const float win = clampf(1.5f / (float)N, 0.08f, 0.45f);
    const float cyOff = pl.bodyCY - pl.ay;     // body centre relative to feet (negative)
    for (int rank = 0; rank < N; ++rank) {
        Item& it = clones[(size_t)ord[(size_t)rank]];
        const float th = N > 1 ? (float)rank / (float)(N - 1) * (1.0f - win) : 0.0f;
        const float e = saturate((P.spawn - th) / win);
        it.Pvx = pl.ax; it.Pvy = pl.ay; it.Qx = it.tx; it.Qy = it.ty; it.k = it.s; it.alpha = 1.0f;
        it.visible = e > 0.0f;
        const float age = P.smoke > 0.0f ? puffAge(P.spawnHist, th) : -1.0f;
        switch (P.spawnStyle) {
        case SP_POP: {
            // grow out of the body centre with an overshoot
            it.Pvy = pl.bodyCY;
            it.Qy = it.ty + it.s * cyOff;
            // while its puff is up, the clone pops out of the smoke over ~4 frames
            float g = e;
            if (age >= 0.0f && age < kPuffLife) g = std::min(g, saturate((age - 0.5f) / 4.0f));
            it.k = it.s * easeOutBack(g);
            it.alpha = saturate(g * 5.0f);
            break;
        }
        case SP_SPLIT: {
            const float q = easeOutCubic(e);
            it.Qx = lerpf(pl.ax, it.tx, q); it.Qy = lerpf(pl.ay, it.ty, q);
            it.k = lerpf(1.0f, it.s, q);
            break;
        }
        case SP_SLIDE: {
            const float q = easeOutCubic(e);
            it.Qx = lerpf(pl.ax, it.tx, q);
            break;
        }
        case SP_FADE:
        default:
            it.alpha = e;
            break;
        }
        if (it.k < 0.01f) it.visible = false;
        // contact shadow under the final feet
        it.shX = it.Qx + it.k * it.flip * (pl.ax - it.Pvx);
        it.shY = it.Qy + it.k * (pl.ay - it.Pvy);
        it.shRx = it.k * pl.bodyW * 0.36f;
        it.shRy = it.shRx * 0.16f;
        it.shA = P.contact * 0.6f * it.alpha;
        // smoke
        if (P.smoke > 0.0f) {
            if (age >= 0.0f && age < kPuffLife) {
                it.puffPh = age / kPuffLife;
                it.puffX = it.tx;
                it.puffY = it.ty + it.s * cyOff * 0.85f;
                it.puffR = it.s * std::max(pl.bodyH, pl.bodyW) * 0.68f * (0.45f + 0.55f * std::min(1.5f, P.smoke));
                it.puffSeed = P.seed * 977u + (uint32_t)it.id * 7349u;
            }
        }
    }

    // distinct offsets (offsets[0] == 0 already)
    for (auto& it : clones) {
        auto f = std::find(pl.offsets.begin(), pl.offsets.end(), it.offset);
        if (f == pl.offsets.end()) { pl.offsets.push_back(it.offset); it.frameSlot = (int)pl.offsets.size() - 1; }
        else it.frameSlot = (int)(f - pl.offsets.begin());
    }

    pl.items = clones;
    if (P.showOriginal) {
        Item o; o.original = true; o.id = 0; o.depthKey = P.originalFront ? -1e9f : 0.0f;
        o.Pvx = o.Qx = pl.ax; o.Pvy = o.Qy = pl.ay;
        pl.items.push_back(o);
    }
    std::stable_sort(pl.items.begin(), pl.items.end(), [](const Item& a, const Item& b) { return a.depthKey > b.depthKey; });
    return pl;
}

// ------------------------------------------------------------- sampling ---
// Premultiplied bilinear, transparent outside. out = {r,g,b,a} 0..1 premultiplied.
inline void sampleP(const Img& im, float x, float y, float o[4]) {
    o[0] = o[1] = o[2] = o[3] = 0.0f;
    if (x <= -1.0f || y <= -1.0f || x >= (float)im.w || y >= (float)im.h) return;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - x0, fy = y - y0;
    const float wts[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
    const int xs[4] = {x0, x0 + 1, x0, x0 + 1}, ys[4] = {y0, y0, y0 + 1, y0 + 1};
    for (int i = 0; i < 4; ++i) {
        if (xs[i] < 0 || ys[i] < 0 || xs[i] >= im.w || ys[i] >= im.h || wts[i] <= 0.0f) continue;
        const PF_Pixel* p = im.px(xs[i], ys[i]);
        const float a = p->alpha * (1.0f / 255.0f) * wts[i];
        o[0] += p->red * (1.0f / 255.0f) * a; o[1] += p->green * (1.0f / 255.0f) * a;
        o[2] += p->blue * (1.0f / 255.0f) * a; o[3] += a;
    }
}
inline float sampleA(const Img& im, float x, float y) {
    if (x <= -1.0f || y <= -1.0f || x >= (float)im.w || y >= (float)im.h) return 0.0f;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - x0, fy = y - y0;
    auto A = [&](int xx, int yy) { return (xx < 0 || yy < 0 || xx >= im.w || yy >= im.h) ? 0.0f : im.px(xx, yy)->alpha * (1.0f / 255.0f); };
    return (A(x0, y0) * (1 - fx) + A(x0 + 1, y0) * fx) * (1 - fy) + (A(x0, y0 + 1) * (1 - fx) + A(x0 + 1, y0 + 1) * fx) * fy;
}

// ---------------------------------------------------------------- smoke ---
struct Puff {
    float cx, cy, R, ph;
    float lx[16], ly[16], lr[16]; int n = 0;   // lobes
    float grow, dissolve, line;
    uint32_t seed;
    float base[3], shade[3], hi[3], ink[3];
    float opacity;
};
inline void buildPuff(const Item& it, const Params& P, Puff& f) {
    f.cx = it.puffX; f.cy = it.puffY; f.R = it.puffR; f.ph = it.puffPh; f.seed = it.puffSeed;
    const float ph = it.puffPh;
    f.grow = easeOutCubic(std::min(1.0f, ph / 0.45f));          // puffs out in the first ~5 frames
    f.dissolve = saturate((ph - 0.35f) / 0.65f);                // then gets eaten away
    const float R = f.R, rise = R * 0.25f * ph;
    f.n = 0;
    // centre lobe
    f.lx[f.n] = f.cx; f.ly[f.n] = f.cy - rise; f.lr[f.n] = R * (0.30f + 0.32f * f.grow); ++f.n;
    const int ring = 8;
    for (int j = 0; j < ring; ++j) {
        const float a = 2.0f * kPI * ((float)j + hash2(f.seed, (uint32_t)j) * 0.5f) / (float)ring;
        const float d = R * (0.12f + 0.50f * f.grow) * (0.75f + 0.35f * hash2(f.seed + 1u, (uint32_t)j));
        f.lx[f.n] = f.cx + std::cos(a) * d * 1.15f;
        f.ly[f.n] = f.cy - rise + std::sin(a) * d * 0.85f;
        f.lr[f.n] = R * (0.20f + 0.16f * hash2(f.seed + 2u, (uint32_t)j)) * (0.45f + 0.55f * f.grow) * (1.0f - 0.35f * f.dissolve);
        ++f.n;
    }
    // satellites thrown outward
    for (int j = 0; j < 5; ++j) {
        const float a = 2.0f * kPI * ((float)j + 0.3f + hash2(f.seed + 3u, (uint32_t)j) * 0.6f) / 5.0f;
        const float d = R * (0.55f + 0.75f * f.grow + 0.25f * ph);
        f.lx[f.n] = f.cx + std::cos(a) * d * 1.2f;
        f.ly[f.n] = f.cy - rise * 1.5f + std::sin(a) * d * 0.8f;
        f.lr[f.n] = R * (0.10f + 0.07f * hash2(f.seed + 4u, (uint32_t)j)) * f.grow * (1.0f - f.dissolve);
        ++f.n;
    }
    f.line = std::max(1.3f * P.unit, R * 0.035f);
    for (int c = 0; c < 3; ++c) {
        f.base[c]  = P.smokeCol[c];
        f.shade[c] = P.smokeCol[c] * (c == 2 ? 0.86f : 0.74f);
        f.hi[c]    = lerpf(P.smokeCol[c], 1.0f, 0.65f);
        f.ink[c]   = P.smokeCol[c] * 0.30f;
    }
    f.opacity = std::min(1.0f, P.smoke * 1.4f);
}
// Evaluate the puff at a pixel: straight colour + coverage. Returns false if empty.
// Tones are crescents that follow the scalloped outline: a pixel is in the
// highlight when stepping toward the light leaves the cloud, in the shadow when
// stepping away from it does. That is how a cel smoke puff is painted.
inline float puffField(const Puff& f, float x, float y) {
    float d = 1e9f;
    for (int i = 0; i < f.n; ++i) {
        if (f.lr[i] <= 0.5f) continue;
        const float dx = x - f.lx[i], dy = y - f.ly[i];
        d = std::min(d, std::sqrt(dx * dx + dy * dy) - f.lr[i]);
    }
    return d;
}
inline bool shadePuff(const Puff& f, float x, float y, float rgb[3], float& a) {
    const float d0 = puffField(f, x, y);
    if (d0 > 2.0f) return false;
    float d = d0 + f.R * 0.025f * (vnoise2(x / (f.R * 0.10f), y / (f.R * 0.10f), f.seed) - 0.5f);
    float hole = 1e9f;
    if (f.dissolve > 0.0f) {
        // break-up: noise below a rising threshold is eaten, in big chunks
        const float n = fbm2(x / (f.R * 0.42f), y / (f.R * 0.42f), f.seed + 99u);
        const float thr = f.dissolve * 1.1f - 0.05f;
        hole = (n - thr) * f.R * 0.6f;      // >0 kept
        d = std::max(d, -hole);
    }
    if (d > 1.0f) return false;
    const float cov = saturate(0.5f - d);
    // light from the upper left
    const float lx = -0.6f, ly = -0.8f;
    const float st = f.R * 0.13f;
    const float* c = f.base;
    const float dSh = puffField(f, x - lx * st * 1.3f, y - ly * st * 1.3f);
    if (dSh > 0.0f || (hole < f.R * 0.08f && f.dissolve > 0.0f)) c = f.shade;
    else {
        const float dHi = puffField(f, x + lx * st * 0.8f, y + ly * st * 0.8f);
        if (dHi > 0.0f && d0 < -f.line * 1.5f) c = f.hi;
    }
    // outline band just inside the edge (thins out as the puff dissolves)
    // holes get a shade-tone lip and only a hairline of ink, so the break-up
    // reads as the cloud thinning, not as scribbles
    const float lw = f.line * (1.0f - 0.45f * f.dissolve);
    const float dOuter = d0 + f.R * 0.025f * (vnoise2(x / (f.R * 0.10f), y / (f.R * 0.10f), f.seed) - 0.5f);
    float ink = saturate((dOuter + lw) + 0.5f);
    if (hole < 1e8f) ink = std::max(ink, 0.55f * saturate((lw * 0.5f - hole) + 0.5f));
    for (int k = 0; k < 3; ++k) rgb[k] = lerpf(c[k], f.ink[k], ink);
    a = cov * f.opacity;
    return a > 0.0f;
}

// Screen box a body can touch, given the alpha box of its frame (glitch slack included).
inline Box bodyBox(const Item& it, const Box& b) {
    Box o;
    if (!b.ok()) return o;
    if (it.original) { o.x0 = b.x0; o.y0 = b.y0; o.x1 = b.x1; o.y1 = b.y1; return o; }
    const float xa = it.Qx + it.k * it.flip * (b.x0 - 1 - it.Pvx), xb = it.Qx + it.k * it.flip * (b.x1 + 1 - it.Pvx);
    o.x0 = (int)std::floor(std::min(xa, xb)) - 1; o.x1 = (int)std::ceil(std::max(xa, xb)) + 1;
    o.y0 = (int)std::floor(it.Qy + it.k * (b.y0 - 1 - it.Pvy)) - 1; o.y1 = (int)std::ceil(it.Qy + it.k * (b.y1 + 1 - it.Pvy)) + 1;
    return o;
}

// ---------------------------------------------------------------- render ---
// frames[i] = the layer at plan.offsets[i] frames back (frames[0] = now).
inline void render(const std::vector<const Img*>& frames, Img& dst, const Params& P, const Plan& pl) {
    const int W = dst.w, H = dst.h;
    const Img& cur = *frames[0];
    if (pl.passthrough) {
        for (int y = 0; y < H; ++y) {
            PF_Pixel* d = dst.row(y);
            if (y < cur.h) { const PF_Pixel* s = cur.row(y); for (int x = 0; x < W; ++x) d[x] = x < cur.w ? s[x] : PF_Pixel{0, 0, 0, 0}; }
            else for (int x = 0; x < W; ++x) d[x] = PF_Pixel{0, 0, 0, 0};
        }
        return;
    }
    // per-frame alpha boxes for culling
    std::vector<Box> fbox(frames.size());
    for (size_t i = 0; i < frames.size(); ++i) fbox[i] = alphaBox(*frames[i], 0);

    struct Prep {
        int bx0, by0, bx1, by1;          // body screen box
        int sx0, sy0, sx1, sy1;          // shadow box
        int px0, py0, px1, py1;          // puff box
        float inv;                       // 1/k
        int ss;                          // supersample grid
        bool puff;
        Puff pf;
        float rimDx, rimDy;              // rim probe step in source px
    };
    const float la = P.rimAngle * kPI / 180.0f;
    const float ldx = std::sin(la), ldy = -std::cos(la);   // toward the light, screen
    std::vector<Prep> prep(pl.items.size());
    for (size_t i = 0; i < pl.items.size(); ++i) {
        const Item& it = pl.items[i]; Prep& p = prep[i];
        p.bx0 = p.by0 = p.sx0 = p.sy0 = p.px0 = p.py0 = 1; p.bx1 = p.by1 = p.sx1 = p.sy1 = p.px1 = p.py1 = 0;
        p.puff = false; p.inv = 1.0f; p.ss = 1; p.rimDx = p.rimDy = 0;
        const Box& b = fbox[(size_t)it.frameSlot];
        if (it.visible && b.ok()) {
            const Box bb = bodyBox(it, b);
            p.bx0 = bb.x0; p.by0 = bb.y0; p.bx1 = bb.x1; p.by1 = bb.y1;
            if (!it.original) {
                p.inv = 1.0f / it.k;
                p.ss = it.k < 0.4f ? 3 : (it.k < 0.75f ? 2 : 1);
                const float rw = P.rimWidth * (P.style == S_HOLO ? 1.6f : 1.0f);
                p.rimDx = ldx * rw * p.inv * it.flip; p.rimDy = ldy * rw * p.inv;
            }
        }
        if (!it.original && it.visible && it.shA > 0.0f && it.shRx > 0.5f) {
            p.sx0 = (int)std::floor(it.shX - it.shRx) - 1; p.sx1 = (int)std::ceil(it.shX + it.shRx) + 1;
            p.sy0 = (int)std::floor(it.shY - it.shRy) - 1; p.sy1 = (int)std::ceil(it.shY + it.shRy) + 1;
        }
        if (it.puffPh >= 0.0f && it.puffR > 1.0f) {
            p.puff = true; buildPuff(it, P, p.pf);
            const float e = it.puffR * 2.4f;
            p.px0 = (int)std::floor(it.puffX - e); p.px1 = (int)std::ceil(it.puffX + e);
            p.py0 = (int)std::floor(it.puffY - e); p.py1 = (int)std::ceil(it.puffY + e);
        }
    }

    const float holo[3] = {0.32f, 0.86f, 1.0f};
    auto rows = [&](int y0, int y1) {
        std::vector<float> acc((size_t)W * 4);
        for (int y = y0; y < y1; ++y) {
            std::fill(acc.begin(), acc.end(), 0.0f);
            for (size_t i = 0; i < pl.items.size(); ++i) {
                const Item& it = pl.items[i]; const Prep& p = prep[i];
                const Img& fr = *frames[(size_t)it.frameSlot];
                // contact shadow (under the body)
                if (y >= p.sy0 && y <= p.sy1) {
                    const int xa = std::max(0, p.sx0), xb = std::min(W - 1, p.sx1);
                    const float dy = (y - it.shY) / std::max(0.5f, it.shRy);
                    for (int x = xa; x <= xb; ++x) {
                        const float dx = (x - it.shX) / it.shRx;
                        const float q = std::sqrt(dx * dx + dy * dy);
                        const float a = it.shA * (1.0f - smoothstepf(0.35f, 1.0f, q));
                        if (a <= 0.0f) continue;
                        float* o = &acc[(size_t)x * 4];
                        const float sc[3] = {0.07f, 0.05f, 0.10f};
                        for (int c = 0; c < 3; ++c) o[c] = sc[c] * a + o[c] * (1 - a);
                        o[3] = a + o[3] * (1 - a);
                    }
                }
                // body
                if (y >= p.by0 && y <= p.by1) {
                    const int xa = std::max(0, p.bx0), xb = std::min(W - 1, p.bx1);
                    if (it.original) {
                        if (y < fr.h) {
                            const PF_Pixel* s = fr.row(y);
                            for (int x = xa; x <= std::min(xb, fr.w - 1); ++x) {
                                const float a = s[x].alpha * (1.0f / 255.0f);
                                if (a <= 0.0f) continue;
                                float* o = &acc[(size_t)x * 4];
                                if (P.debugIds) {
                                    const float r = 1.0f / 255.0f;
                                    o[0] = r * a + o[0] * (1 - a); o[1] = 0; o[2] = 0; o[3] = a + o[3] * (1 - a);
                                    continue;
                                }
                                o[0] = s[x].red * (1.0f / 255.0f) * a + o[0] * (1 - a);
                                o[1] = s[x].green * (1.0f / 255.0f) * a + o[1] * (1 - a);
                                o[2] = s[x].blue * (1.0f / 255.0f) * a + o[2] * (1 - a);
                                o[3] = a + o[3] * (1 - a);
                            }
                        }
                    } else {
                        const float fy = (float)y;
                        const float sy = it.Pvy + (fy - it.Qy) * p.inv;
                        // hologram row glitch
                        float glx = 0.0f;
                        if (P.style == S_HOLO) {
                            const uint32_t band = (uint32_t)std::max(0, (int)(sy / (14.0f * P.unit)));
                            const float h = hash2((uint32_t)P.frame * 92821u + (uint32_t)it.id * 31u, band);
                            if (h > 0.94f) glx = (hash2(band, (uint32_t)P.frame + 5u) - 0.5f) * 24.0f * P.unit * p.inv;
                        }
                        const int ss = p.ss;
                        const float stp = 1.0f / (float)ss;
                        for (int x = xa; x <= xb; ++x) {
                            float s4[4] = {0, 0, 0, 0};
                            float sxc = 0, syc = 0;
                            for (int jy = 0; jy < ss; ++jy) for (int jx = 0; jx < ss; ++jx) {
                                const float ox = ((float)jx + 0.5f) * stp - 0.5f, oy = ((float)jy + 0.5f) * stp - 0.5f;
                                const float sx = it.Pvx + ((float)x + ox - it.Qx) * p.inv * it.flip + glx;
                                const float syy = it.Pvy + (fy + oy - it.Qy) * p.inv;
                                float t4[4]; sampleP(fr, sx, syy, t4);
                                for (int c = 0; c < 4; ++c) s4[c] += t4[c];
                                if (jx == 0 && jy == 0) { sxc = sx; syc = syy; }
                            }
                            const float nrm = 1.0f / (float)(ss * ss);
                            for (int c = 0; c < 4; ++c) s4[c] *= nrm;
                            float a = s4[3];
                            if (a <= 0.002f) continue;
                            float c3[3] = {s4[0] / a, s4[1] / a, s4[2] / a};
                            const float Y = 0.299f * c3[0] + 0.587f * c3[1] + 0.114f * c3[2];
                            if (P.debugIds) {
                                const float v = (float)(it.id + 1) / 255.0f;
                                float* o = &acc[(size_t)x * 4];
                                o[0] = v * a + o[0] * (1 - a); o[1] = 0; o[2] = 0; o[3] = a + o[3] * (1 - a);
                                continue;
                            }
                            float rimAmt = 0.0f;
                            switch (P.style) {
                            case S_SHADOW:
                                for (int c = 0; c < 3; ++c) c3[c] = P.tint[c] * (0.28f + 0.22f * Y);
                                break;
                            case S_GHOST:
                                for (int c = 0; c < 3; ++c) c3[c] = lerpf(c3[c], lerpf(P.tint[c], 1.0f, 0.55f), 0.45f);
                                a *= 0.5f;
                                break;
                            case S_HOLO: {
                                for (int c = 0; c < 3; ++c) c3[c] = holo[c] * (0.30f + 0.95f * Y);
                                const int ln = (int)((float)y / std::max(1.0f, 2.0f * P.unit));
                                a *= (ln & 1) ? 0.40f : 0.80f;
                                break;
                            }
                            default: break;
                            }
                            if (P.style != S_SHADOW && P.tintAmt > 0.0f)
                                for (int c = 0; c < 3; ++c) c3[c] = lerpf(c3[c], P.tint[c] * (0.35f + 0.9f * Y), P.tintAmt);
                            // cel rim on the edge that faces the light
                            if (P.rimWidth > 0.0f && s4[3] > 0.5f) {
                                const float ao = sampleA(fr, sxc + p.rimDx, syc + p.rimDy);
                                rimAmt = saturate((0.5f - ao) * 4.0f) * (P.style == S_HOLO ? 1.0f : 0.92f);
                            }
                            const float fg = it.fogT * P.fogAmt;
                            for (int c = 0; c < 3; ++c) {
                                float v = lerpf(c3[c], P.rim[c], rimAmt);
                                c3[c] = lerpf(v, P.fog[c], fg);
                            }
                            a *= it.alpha;
                            if (P.style == S_HOLO) a = std::max(a, rimAmt * 0.9f * it.alpha * s4[3]);
                            float* o = &acc[(size_t)x * 4];
                            for (int c = 0; c < 3; ++c) o[c] = c3[c] * a + o[c] * (1 - a);
                            o[3] = a + o[3] * (1 - a);
                        }
                    }
                }
                // smoke puff (over its clone)
                if (p.puff && y >= p.py0 && y <= p.py1 && !P.debugIds) {
                    const int xa = std::max(0, p.px0), xb = std::min(W - 1, p.px1);
                    for (int x = xa; x <= xb; ++x) {
                        float rgb[3], a;
                        if (!shadePuff(p.pf, (float)x, (float)y, rgb, a)) continue;
                        const float fg = it.fogT * P.fogAmt * 0.6f;
                        float* o = &acc[(size_t)x * 4];
                        for (int c = 0; c < 3; ++c) o[c] = lerpf(rgb[c], P.fog[c], fg) * a + o[c] * (1 - a);
                        o[3] = a + o[3] * (1 - a);
                    }
                }
            }
            PF_Pixel* d = dst.row(y);
            for (int x = 0; x < W; ++x) {
                const float* o = &acc[(size_t)x * 4];
                const float a = o[3];
                if (a <= 0.0f) { d[x] = PF_Pixel{0, 0, 0, 0}; continue; }
                const float ia = 1.0f / a;
                d[x].alpha = to8(a); d[x].red = to8(o[0] * ia); d[x].green = to8(o[1] * ia); d[x].blue = to8(o[2] * ia);
            }
        }
    };
    unsigned nt = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    if (H < 64 || nt <= 1) { rows(0, H); return; }
    // interleaved bands balance work (clones cluster in the lower half)
    const int band = 16;
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < nt; ++t)
        pool.emplace_back([&, t]() {
            for (int y = (int)t * band; y < H; y += (int)nt * band) rows(y, std::min(H, y + band));
        });
    for (auto& th : pool) th.join();
}

} // namespace clonearmy
} // namespace ztfx
