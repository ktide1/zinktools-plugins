#pragma once
// ZT Eye Swap's automatic eye finder: where each eye is in a frame, the exact shape of its opening,
// and the exact ellipse of its iris, so a designed iris can be painted into precisely that space.
//
//   1. zt_eyes.onnx (DeepGHS anime eye detector) gives a box per eye.
//   2. MobileSAM (zt_select_*.onnx), prompted with that box on a 1024 crop, outlines the eye opening.
//   3. GrabCut inside the opening splits the iris from the white: the whites that reach the corners
//      are seeded as background, the centre of darkness as iris.
//   4. An ellipse is fitted to the iris edge where it meets the white (the lids hide the rest).
//
// Everything is in frame pixels (continuous: pixel x covers [x, x+1)). Results are cached per frame.
// GrabCut follows Rother et al. 2004 and OpenCV's grabcut.cpp (Apache 2.0); max-flow is
// Boykov-Kolmogorov 2004. Both are written out here because the plug-in does not link OpenCV.
#include "zt_ai/detect.h"
#include <deque>
#include <chrono>

namespace ztfx {
namespace eyefind {

constexpr int G = 256;        // working grid per eye
constexpr int GO = 512;       // stored opening mask

struct EyeFit {
    ztai::Box box;                      // detector box
    float ox = 0, oy = 0, side = 1;     // crop square in the frame
    float icx = 0, icy = 0, irx = 1, iry = 1;   // iris ellipse (frame px)
    std::vector<uint8_t> opening;       // GO x GO coverage 0..255 over the crop square
    std::vector<float> top;             // G: top of the opening per grid column (frame y), or -1
    std::vector<uint8_t> irisGrid;      // G x G: the pixels GrabCut called iris (0/255), grown by about a pixel
    float sclera[3] = { 1, 1, 1 };      // the shot's eye white (0..1)
    float line[3] = { 0.1f, 0.08f, 0.08f };   // the shot's lash-line ink
    float irisLum = 0.4f;               // median brightness of the shot's iris
    float blur = 0.6f;                  // edge blur of the shot (sigma, frame px)
    float noise = 0;                    // grain in the white (sd, 0..1)
    // the opening as a whole (for Whole Eye)
    float ocx = 0, ocy = 0, ow = 1, oh = 1, tilt = 0;   // centre, width between corners, height, radians
    float cxl = 0, cyl = 0, cxr = 0, cyr = 0;           // left and right corners
    bool irisFree = false;              // the iris edge was seen against the white (ellipse is measured)
    bool manga = false;                 // black and white ink: the iris is an inked ring or a filled shape on paper
    float ringW = 0;                    // manga: width of the inked iris outline (frame px)
    float toGridX(float x) const { return (x - ox) / side * G - 0.5f; }
    float toGridY(float y) const { return (y - oy) / side * G - 0.5f; }
    float fromGridX(float g) const { return ox + (g + 0.5f) * side / G; }
    float fromGridY(float g) const { return oy + (g + 0.5f) * side / G; }
    // soft opening coverage (0..1) at a frame position
    float open(float x, float y) const {
        const float gx = (x - ox) / side * GO - 0.5f, gy = (y - oy) / side * GO - 0.5f;
        if (gx < -1 || gy < -1 || gx > GO || gy > GO) return 0;
        const int x0 = (int)std::floor(gx), y0 = (int)std::floor(gy);
        const float fx = gx - x0, fy = gy - y0;
        auto at = [&](int xx, int yy) -> float {
            if (xx < 0 || yy < 0 || xx >= GO || yy >= GO) return 0.0f;
            return opening[(size_t)yy * GO + xx] * (1.0f / 255.0f);
        };
        return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
    }
    // the found iris pixels (0..1) at a frame position: covers iris the fitted ellipse misses
    float irisIn(float x, float y) const {
        if (irisGrid.empty()) return 0;
        const float gx = toGridX(x), gy = toGridY(y);
        if (gx < -1 || gy < -1 || gx > G || gy > G) return 0;
        const int x0 = (int)std::floor(gx), y0 = (int)std::floor(gy);
        const float fx = gx - x0, fy = gy - y0;
        auto at = [&](int xx, int yy) -> float {
            if (xx < 0 || yy < 0 || xx >= G || yy >= G) return 0.0f;
            return irisGrid[(size_t)yy * G + xx] * (1.0f / 255.0f);
        };
        return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
    }
    // top of the opening above a frame x (frame y), interpolated; NaN when the column is outside
    float topAt(float x) const {
        const float g = toGridX(x);
        const int a = std::clamp((int)std::floor(g), 0, G - 1), b = std::min(a + 1, G - 1);
        const float t = std::clamp(g - a, 0.0f, 1.0f);
        const float ta = top[a], tb = top[b];
        if (ta < 0 && tb < 0) return std::nanf("");
        if (ta < 0) return tb; if (tb < 0) return ta;
        return ta + (tb - ta) * t;
    }
};
// every eye found in one frame, and the frame's colour make-up (to tell a cut from a move)
struct Fits { std::vector<EyeFit> eyes; std::array<float, 48> tone{}; };

// ------------------------------------------------------------------ small image helpers on the grid
using Mask = std::vector<uint8_t>;
inline void boxMinMax(Mask& m, int w, int h, int r, bool dilate) {
    if (r <= 0) return;
    Mask t(m.size());
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        uint8_t v = dilate ? 0 : 1;
        for (int k = -r; k <= r; ++k) {
            const int xx = x + k;
            const uint8_t s = (xx < 0 || xx >= w) ? 0 : m[(size_t)y * w + xx];
            v = dilate ? (uint8_t)(v | s) : (uint8_t)(v & s);
        }
        t[(size_t)y * w + x] = v;
    }
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        uint8_t v = dilate ? 0 : 1;
        for (int k = -r; k <= r; ++k) {
            const int yy = y + k;
            const uint8_t s = (yy < 0 || yy >= h) ? 0 : t[(size_t)yy * w + x];
            v = dilate ? (uint8_t)(v | s) : (uint8_t)(v & s);
        }
        m[(size_t)y * w + x] = v;
    }
}
inline Mask eroded(const Mask& m, int w, int h, int r) { Mask o = m; boxMinMax(o, w, h, r, false); return o; }
inline Mask dilated(const Mask& m, int w, int h, int r) { Mask o = m; boxMinMax(o, w, h, r, true); return o; }

// connected components (8-neighbour); returns labels (0 = background) and the count
inline int components(const Mask& m, int w, int h, std::vector<int>& lab) {
    lab.assign(m.size(), 0);
    int n = 0; std::vector<int> stack;
    for (int i = 0; i < w * h; ++i) {
        if (!m[i] || lab[i]) continue;
        ++n; lab[i] = n; stack.push_back(i);
        while (!stack.empty()) {
            const int p = stack.back(); stack.pop_back();
            const int px = p % w, py = p / w;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                const int x = px + dx, y = py + dy;
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                const int q = y * w + x;
                if (m[q] && !lab[q]) { lab[q] = n; stack.push_back(q); }
            }
        }
    }
    return n;
}
inline Mask biggest(const Mask& m, int w, int h) {
    std::vector<int> lab; const int n = components(m, w, h, lab);
    if (n <= 1) return m;
    std::vector<int> cnt(n + 1, 0);
    for (int v : lab) ++cnt[v];
    int best = 1; for (int i = 2; i <= n; ++i) if (cnt[i] > cnt[best]) best = i;
    Mask o(m.size()); for (size_t i = 0; i < m.size(); ++i) o[i] = lab[i] == best;
    return o;
}
inline Mask fillHoles(const Mask& m, int w, int h) {
    // background reachable from the border (4-neighbour) stays background
    Mask out(m.size(), 1); std::vector<int> stack;
    auto push = [&](int x, int y) { const int i = y * w + x; if (!m[i] && out[i]) { out[i] = 0; stack.push_back(i); } };
    for (int x = 0; x < w; ++x) { push(x, 0); push(x, h - 1); }
    for (int y = 0; y < h; ++y) { push(0, y); push(w - 1, y); }
    while (!stack.empty()) {
        const int p = stack.back(); stack.pop_back();
        const int x = p % w, y = p / w;
        if (x > 0) push(x - 1, y); if (x < w - 1) push(x + 1, y);
        if (y > 0) push(x, y - 1); if (y < h - 1) push(x, y + 1);
    }
    return out;
}
// exact Euclidean distance to the nearest zero (Felzenszwalb & Huttenlocher)
inline std::vector<float> distance(const Mask& m, int w, int h) {
    const float INF = 1e12f;
    std::vector<float> f(std::max(w, h)), d(std::max(w, h)), g((size_t)w * h);
    std::vector<int> v(std::max(w, h)); std::vector<float> z(std::max(w, h) + 1);
    auto pass = [&](int n) {
        int k = 0; v[0] = 0; z[0] = -INF; z[1] = INF;
        for (int q = 1; q < n; ++q) {
            float s;
            for (;;) {
                s = ((f[q] + (float)q * q) - (f[v[k]] + (float)v[k] * v[k])) / (2.0f * q - 2.0f * v[k]);
                if (s <= z[k] && k > 0) --k; else break;
            }
            if (s <= z[k]) { v[0] = q; z[0] = -INF; z[1] = INF; k = 0; continue; }
            ++k; v[k] = q; z[k] = s; z[k + 1] = INF;
        }
        k = 0;
        for (int q = 0; q < n; ++q) { while (z[k + 1] < q) ++k; d[q] = (float)(q - v[k]) * (q - v[k]) + f[v[k]]; }
    };
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y) f[y] = m[(size_t)y * w + x] ? INF : 0.0f;
        pass(h);
        for (int y = 0; y < h; ++y) g[(size_t)y * w + x] = d[y];
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) f[x] = g[(size_t)y * w + x];
        pass(w);
        for (int x = 0; x < w; ++x) g[(size_t)y * w + x] = std::sqrt(std::min(d[x], 1e10f));
    }
    return g;
}
inline void gaussBlur(std::vector<float>& a, int w, int h, float sigma) {
    if (sigma <= 0.05f) return;
    const int r = std::max(1, (int)std::ceil(sigma * 3));
    std::vector<float> k(2 * r + 1); float s = 0;
    for (int i = -r; i <= r; ++i) { k[i + r] = std::exp(-0.5f * i * i / (sigma * sigma)); s += k[i + r]; }
    for (float& v : k) v /= s;
    std::vector<float> t(a.size());
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float acc = 0;
        for (int i = -r; i <= r; ++i) acc += k[i + r] * a[(size_t)y * w + std::clamp(x + i, 0, w - 1)];
        t[(size_t)y * w + x] = acc;
    }
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float acc = 0;
        for (int i = -r; i <= r; ++i) acc += k[i + r] * t[(size_t)std::clamp(y + i, 0, h - 1) * w + x];
        a[(size_t)y * w + x] = acc;
    }
}

// ------------------------------------------------------------------ Boykov-Kolmogorov max-flow
class MaxFlow {
    static constexpr int NONE = -1, TERM = -2, ORPHAN = -3;
    struct Arc { int head, next, sister; double cap; };
    struct Node { int first = -1, parent = NONE, ts = 0, dist = 0; bool sink = false, active = false; double tr = 0; };
    std::vector<Arc> arcs; std::vector<Node> nodes;
    std::deque<int> queue, orphans;
    int time = 0;
    void activate(int i) { if (!nodes[i].active) { nodes[i].active = true; queue.push_back(i); } }
    int nextActive() {
        while (!queue.empty()) {
            const int i = queue.front(); queue.pop_front(); nodes[i].active = false;
            if (nodes[i].parent != NONE) return i;
        }
        return -1;
    }
    void orphanFront(int i) { nodes[i].parent = ORPHAN; orphans.push_front(i); }
    void orphanBack(int i) { nodes[i].parent = ORPHAN; orphans.push_back(i); }
    void augment(int mid) {
        double b = arcs[mid].cap;
        int i = arcs[arcs[mid].sister].head;
        for (;;) { const int a = nodes[i].parent; if (a == TERM) break; b = std::min(b, arcs[arcs[a].sister].cap); i = arcs[a].head; }
        b = std::min(b, nodes[i].tr);
        i = arcs[mid].head;
        for (;;) { const int a = nodes[i].parent; if (a == TERM) break; b = std::min(b, arcs[a].cap); i = arcs[a].head; }
        b = std::min(b, -nodes[i].tr);
        arcs[arcs[mid].sister].cap += b; arcs[mid].cap -= b;
        i = arcs[arcs[mid].sister].head;
        for (;;) {
            const int a = nodes[i].parent; if (a == TERM) break;
            arcs[a].cap += b; arcs[arcs[a].sister].cap -= b;
            if (arcs[arcs[a].sister].cap <= 0) orphanFront(i);
            i = arcs[a].head;
        }
        nodes[i].tr -= b; if (nodes[i].tr <= 0) orphanFront(i);
        i = arcs[mid].head;
        for (;;) {
            const int a = nodes[i].parent; if (a == TERM) break;
            arcs[arcs[a].sister].cap += b; arcs[a].cap -= b;
            if (arcs[a].cap <= 0) orphanFront(i);
            i = arcs[a].head;
        }
        nodes[i].tr += b; if (nodes[i].tr >= 0) orphanFront(i);
    }
    void adopt(int i) {
        ++nAdopt;
        const bool sink = nodes[i].sink;
        int best = NONE; int dmin = INT32_MAX;
        for (int a0 = nodes[i].first; a0 >= 0; a0 = arcs[a0].next) {
            if (!(sink ? arcs[a0].cap > 0 : arcs[arcs[a0].sister].cap > 0)) continue;
            int j = arcs[a0].head;
            if (nodes[j].sink != sink || nodes[j].parent == NONE) continue;
            int d = 0;
            for (;;) {
                if (nodes[j].ts == time) { d += nodes[j].dist; break; }
                const int a = nodes[j].parent; ++d;
                if (a == TERM) { nodes[j].ts = time; nodes[j].dist = 1; break; }
                if (a == ORPHAN) { d = INT32_MAX; break; }
                j = arcs[a].head;
            }
            if (d < INT32_MAX) {
                if (d < dmin) { best = a0; dmin = d; }
                for (j = arcs[a0].head; nodes[j].ts != time; j = arcs[nodes[j].parent].head) { nodes[j].ts = time; nodes[j].dist = d--; }
            }
        }
        if ((nodes[i].parent = best) != NONE) { nodes[i].ts = time; nodes[i].dist = dmin + 1; return; }
        for (int a0 = nodes[i].first; a0 >= 0; a0 = arcs[a0].next) {
            const int j = arcs[a0].head;
            const int a = nodes[j].parent;
            if (nodes[j].sink != sink || a == NONE) continue;
            if (sink ? arcs[a0].cap > 0 : arcs[arcs[a0].sister].cap > 0) activate(j);
            if (a != TERM && a != ORPHAN && arcs[a].head == i) orphanBack(j);
        }
    }
public:
    long long nAug = 0, nGrow = 0, nAdopt = 0;
    void reset(int n, int edgeHint) { nodes.assign(n, Node()); arcs.clear(); arcs.reserve(edgeHint * 2); queue.clear(); orphans.clear(); time = 0; }
    void terminal(int i, double source, double sink) { nodes[i].tr += source - sink; }
    void edge(int i, int j, double cap, double rev) {
        const int a = (int)arcs.size();
        arcs.push_back({ j, nodes[i].first, a + 1, cap }); nodes[i].first = a;
        arcs.push_back({ i, nodes[j].first, a, rev }); nodes[j].first = a + 1;
    }
    void solve() {
        for (int i = 0; i < (int)nodes.size(); ++i) {
            Node& n = nodes[i];
            if (n.tr > 0) { n.sink = false; n.parent = TERM; n.ts = 0; n.dist = 1; activate(i); }
            else if (n.tr < 0) { n.sink = true; n.parent = TERM; n.ts = 0; n.dist = 1; activate(i); }
            else n.parent = NONE;
        }
        int cur = -1;
        for (;;) {
            int i = cur;
            if (i < 0 || nodes[i].parent == NONE) { i = nextActive(); if (i < 0) break; }
            int mid = -1;
            if (!nodes[i].sink) {
                for (int a = nodes[i].first; a >= 0; a = arcs[a].next) {
                    if (arcs[a].cap <= 0) continue;
                    const int j = arcs[a].head;
                    if (nodes[j].parent == NONE) { nodes[j].sink = false; nodes[j].parent = arcs[a].sister; nodes[j].ts = nodes[i].ts; nodes[j].dist = nodes[i].dist + 1; activate(j); }
                    else if (nodes[j].sink) { mid = a; break; }
                    else if (nodes[j].ts <= nodes[i].ts && nodes[j].dist > nodes[i].dist) { nodes[j].parent = arcs[a].sister; nodes[j].ts = nodes[i].ts; nodes[j].dist = nodes[i].dist + 1; }
                }
            } else {
                for (int a = nodes[i].first; a >= 0; a = arcs[a].next) {
                    if (arcs[arcs[a].sister].cap <= 0) continue;
                    const int j = arcs[a].head;
                    if (nodes[j].parent == NONE) { nodes[j].sink = true; nodes[j].parent = arcs[a].sister; nodes[j].ts = nodes[i].ts; nodes[j].dist = nodes[i].dist + 1; activate(j); }
                    else if (!nodes[j].sink) { mid = arcs[a].sister; break; }
                    else if (nodes[j].ts <= nodes[i].ts && nodes[j].dist > nodes[i].dist) { nodes[j].parent = arcs[a].sister; nodes[j].ts = nodes[i].ts; nodes[j].dist = nodes[i].dist + 1; }
                }
            }
            ++time; ++nGrow;
            if (mid >= 0) {
                ++nAug;
                cur = i;
                augment(mid);
                while (!orphans.empty()) { const int o = orphans.front(); orphans.pop_front(); adopt(o); }
            } else cur = -1;
        }
    }
    // source side = foreground (free nodes count as foreground, like Kolmogorov's default)
    bool source(int i) const { return nodes[i].parent == NONE || !nodes[i].sink; }
};

// ------------------------------------------------------------------ GrabCut colour models
struct GMM {
    static constexpr int K = 5;
    double coef[K] = {}, mean[K][3] = {}, inv[K][3][3] = {}, det[K] = {};
    double sum[K][3], prod[K][3][3]; int cnt[K], total;
    void begin() { std::memset(sum, 0, sizeof(sum)); std::memset(prod, 0, sizeof(prod)); std::memset(cnt, 0, sizeof(cnt)); total = 0; }
    void add(int k, const float* c) {
        for (int i = 0; i < 3; ++i) { sum[k][i] += c[i]; for (int j = 0; j < 3; ++j) prod[k][i][j] += (double)c[i] * c[j]; }
        ++cnt[k]; ++total;
    }
    void end() {
        for (int k = 0; k < K; ++k) {
            if (!cnt[k]) { coef[k] = 0; continue; }
            coef[k] = (double)cnt[k] / std::max(1, total);
            double c[3][3];
            for (int i = 0; i < 3; ++i) mean[k][i] = sum[k][i] / cnt[k];
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) c[i][j] = prod[k][i][j] / cnt[k] - mean[k][i] * mean[k][j];
            // flat cel colours have near-zero spread: a little white noise keeps the model usable
            for (int i = 0; i < 3; ++i) c[i][i] += 0.5;
            const double d = c[0][0] * (c[1][1] * c[2][2] - c[1][2] * c[2][1]) - c[0][1] * (c[1][0] * c[2][2] - c[1][2] * c[2][0]) + c[0][2] * (c[1][0] * c[2][1] - c[1][1] * c[2][0]);
            det[k] = d;
            inv[k][0][0] = (c[1][1] * c[2][2] - c[1][2] * c[2][1]) / d; inv[k][1][0] = -(c[1][0] * c[2][2] - c[1][2] * c[2][0]) / d; inv[k][2][0] = (c[1][0] * c[2][1] - c[1][1] * c[2][0]) / d;
            inv[k][0][1] = -(c[0][1] * c[2][2] - c[0][2] * c[2][1]) / d; inv[k][1][1] = (c[0][0] * c[2][2] - c[0][2] * c[2][0]) / d; inv[k][2][1] = -(c[0][0] * c[2][1] - c[0][1] * c[2][0]) / d;
            inv[k][0][2] = (c[0][1] * c[1][2] - c[0][2] * c[1][1]) / d; inv[k][1][2] = -(c[0][0] * c[1][2] - c[0][2] * c[1][0]) / d; inv[k][2][2] = (c[0][0] * c[1][1] - c[0][1] * c[1][0]) / d;
        }
    }
    double comp(int k, const float* c) const {
        if (coef[k] <= 0 || det[k] <= 0) return 0;
        const double d[3] = { c[0] - mean[k][0], c[1] - mean[k][1], c[2] - mean[k][2] };
        double m = 0;
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) m += d[i] * inv[k][i][j] * d[j];
        const double e = -0.5 * m - 0.5 * std::log(det[k]);
        return e < -700 ? 0.0 : std::exp(e);   // never a denormal: those are very slow
    }
    double prob(const float* c) const { double p = 0; for (int k = 0; k < K; ++k) p += coef[k] * comp(k, c); return p; }
    int which(const float* c) const { int b = 0; double bp = -1; for (int k = 0; k < K; ++k) { const double p = comp(k, c); if (p > bp) { bp = p; b = k; } } return b; }
    // k-means++ start (fixed seed), ten rounds, then the first model
    void init(const std::vector<const float*>& px) {
        begin();
        if (px.empty()) { end(); return; }
        float ctr[K][3]; uint32_t s = 12345u;
        auto rnd = [&]() { s = s * 1664525u + 1013904223u; return (s >> 8) * (1.0f / 16777216.0f); };
        std::memcpy(ctr[0], px[(size_t)(rnd() * px.size()) % px.size()], sizeof(ctr[0]));
        std::vector<float> dmin(px.size(), 1e30f);
        for (int k = 1; k < K; ++k) {
            double tot = 0;
            for (size_t i = 0; i < px.size(); ++i) {
                const float* c = px[i]; float d = 0; for (int j = 0; j < 3; ++j) d += (c[j] - ctr[k - 1][j]) * (c[j] - ctr[k - 1][j]);
                dmin[i] = std::min(dmin[i], d); tot += dmin[i];
            }
            double r = rnd() * tot; size_t pick = px.size() - 1;
            for (size_t i = 0; i < px.size(); ++i) { r -= dmin[i]; if (r <= 0) { pick = i; break; } }
            std::memcpy(ctr[k], px[pick], sizeof(ctr[k]));
        }
        std::vector<int> lab(px.size(), 0);
        for (int it = 0; it < 10; ++it) {
            double acc[K][3] = {}; int n[K] = {};
            for (size_t i = 0; i < px.size(); ++i) {
                const float* c = px[i]; int b = 0; float bd = 1e30f;
                for (int k = 0; k < K; ++k) { float d = 0; for (int j = 0; j < 3; ++j) d += (c[j] - ctr[k][j]) * (c[j] - ctr[k][j]); if (d < bd) { bd = d; b = k; } }
                lab[i] = b; ++n[b]; for (int j = 0; j < 3; ++j) acc[b][j] += c[j];
            }
            for (int k = 0; k < K; ++k) if (n[k]) for (int j = 0; j < 3; ++j) ctr[k][j] = (float)(acc[k][j] / n[k]);
        }
        for (size_t i = 0; i < px.size(); ++i) add(lab[i], px[i]);
        end();
    }
};

enum { GC_BGD = 0, GC_FGD = 1, GC_PR_BGD = 2, GC_PR_FGD = 3 };
// img: w*h RGB 0..255; mask in/out (GC_* values)
inline void grabCut(const std::vector<float>& img, int w, int h, std::vector<uint8_t>& mask, int iterations) {
    const int n = w * h;
    auto T0 = std::chrono::steady_clock::now();
    auto lap = [&](const char* what) {
        if (!std::getenv("ZT_EYEFIND_STATS")) return;
        auto t = std::chrono::steady_clock::now();
        std::fprintf(stderr, "  %s %.1f ms\n", what, std::chrono::duration<double, std::milli>(t - T0).count()); T0 = t;
    };
    // smoothness weights: left, up-left, up, up-right
    double total = 0; int count = 0;
    auto diff2 = [&](int a, int b) { double d = 0; for (int j = 0; j < 3; ++j) { const double t = img[a * 3 + j] - img[b * 3 + j]; d += t * t; } return d; };
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const int i = y * w + x;
        if (x > 0) { total += diff2(i, i - 1); ++count; }
        if (x > 0 && y > 0) { total += diff2(i, i - w - 1); ++count; }
        if (y > 0) { total += diff2(i, i - w); ++count; }
        if (x < w - 1 && y > 0) { total += diff2(i, i - w + 1); ++count; }
    }
    lap("beta");
    const double beta = total <= 1e-9 ? 0 : 1.0 / (2 * total / std::max(1, count));
    const double gamma = 50, gdiag = gamma / std::sqrt(2.0), lambda = 9 * gamma;
    std::vector<float> wl(n, 0), wul(n, 0), wu(n, 0), wur(n, 0);
    // exp() of a big negative number takes the slow underflow path: anything past e^-60 is zero
    auto ex = [&](double d2) { const double t = beta * d2; return t > 60 ? 0.0 : std::exp(-t); };
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const int i = y * w + x;
        if (x > 0) wl[i] = (float)(gamma * ex(diff2(i, i - 1)));
        if (x > 0 && y > 0) wul[i] = (float)(gdiag * ex(diff2(i, i - w - 1)));
        if (y > 0) wu[i] = (float)(gamma * ex(diff2(i, i - w)));
        if (x < w - 1 && y > 0) wur[i] = (float)(gdiag * ex(diff2(i, i - w + 1)));
    }
    lap("weights");
    GMM bg, fg;
    {
        std::vector<const float*> b, f;
        for (int i = 0; i < n; ++i) ((mask[i] == GC_BGD || mask[i] == GC_PR_BGD) ? b : f).push_back(&img[i * 3]);
        if (b.empty() || f.empty()) return;
        bg.init(b); fg.init(f);
    }
    lap("init");
    MaxFlow mf;
    for (int it = 0; it < iterations; ++it) {
        // assign components, relearn
        GMM nb = bg, nf = fg; nb.begin(); nf.begin();
        for (int i = 0; i < n; ++i) {
            const float* c = &img[i * 3];
            if (mask[i] == GC_BGD || mask[i] == GC_PR_BGD) nb.add(bg.which(c), c); else nf.add(fg.which(c), c);
        }
        nb.end(); nf.end(); bg = nb; fg = nf;
        lap("learn");
        mf.reset(n, n * 4);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const int i = y * w + x; const float* c = &img[i * 3];
            double src, snk;
            if (mask[i] == GC_PR_BGD || mask[i] == GC_PR_FGD) {
                src = -std::log(std::max(1e-300, bg.prob(c)));
                snk = -std::log(std::max(1e-300, fg.prob(c)));
            } else if (mask[i] == GC_BGD) { src = 0; snk = lambda; }
            else { src = lambda; snk = 0; }
            mf.terminal(i, src, snk);
            if (x > 0) mf.edge(i, i - 1, wl[i], wl[i]);
            if (x > 0 && y > 0) mf.edge(i, i - w - 1, wul[i], wul[i]);
            if (y > 0) mf.edge(i, i - w, wu[i], wu[i]);
            if (x < w - 1 && y > 0) mf.edge(i, i - w + 1, wur[i], wur[i]);
        }
        lap("graph");
        mf.solve();
        lap("solve");
        if (std::getenv("ZT_EYEFIND_STATS")) std::fprintf(stderr, "gc it %d: grow %lld aug %lld adopt %lld\n", it, mf.nGrow, mf.nAug, mf.nAdopt);
        for (int i = 0; i < n; ++i)
            if (mask[i] == GC_PR_BGD || mask[i] == GC_PR_FGD) mask[i] = mf.source(i) ? GC_PR_FGD : GC_PR_BGD;
    }
}

// ------------------------------------------------------------------ the finder
inline float lum255(const float* c) { return (0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]) / 255.0f; }

// bicubic (Catmull-Rom) sample of the frame at a continuous position, RGB 0..255
inline void sampleCubic(const Img& im, float x, float y, float* o) {
    x -= 0.5f; y -= 0.5f;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - x0, fy = y - y0;
    auto wts = [](float t, float* w) {
        const float t2 = t * t, t3 = t2 * t;
        w[0] = -0.5f * t3 + t2 - 0.5f * t; w[1] = 1.5f * t3 - 2.5f * t2 + 1; w[2] = -1.5f * t3 + 2 * t2 + 0.5f * t; w[3] = 0.5f * t3 - 0.5f * t2;
    };
    float wx[4], wy[4]; wts(fx, wx); wts(fy, wy);
    float acc[3] = { 0, 0, 0 };
    for (int j = 0; j < 4; ++j) {
        const PF_Pixel* row = im.row(std::clamp(y0 - 1 + j, 0, im.h - 1));
        for (int i = 0; i < 4; ++i) {
            const PF_Pixel& p = row[std::clamp(x0 - 1 + i, 0, im.w - 1)];
            const float k = wx[i] * wy[j];
            acc[0] += p.red * k; acc[1] += p.green * k; acc[2] += p.blue * k;
        }
    }
    for (int i = 0; i < 3; ++i) o[i] = std::clamp(acc[i], 0.0f, 255.0f);
}
inline void sampleLin(const Img& im, float x, float y, float* o) {
    x -= 0.5f; y -= 0.5f;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - x0, fy = y - y0;
    o[0] = o[1] = o[2] = 0;
    for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
        const PF_Pixel& p = im.row(std::clamp(y0 + j, 0, im.h - 1))[std::clamp(x0 + i, 0, im.w - 1)];
        const float k = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
        o[0] += p.red * k; o[1] += p.green * k; o[2] += p.blue * k;
    }
}

// least-squares upright ellipse A x^2 + C y^2 + D x + E y = 1 through edge points
inline bool fitUpright(const std::vector<float>& xs, const std::vector<float>& ys, float& cx, float& cy, float& rx, float& ry) {
    const size_t n = xs.size(); if (n < 8) return false;
    double mx = 0, my = 0; for (size_t i = 0; i < n; ++i) { mx += xs[i]; my += ys[i]; } mx /= n; my /= n;
    double M[4][5] = {};
    for (size_t i = 0; i < n; ++i) {
        const double x = xs[i] - mx, y = ys[i] - my;
        const double r[4] = { x * x, y * y, x, y };
        for (int a = 0; a < 4; ++a) { for (int b = 0; b < 4; ++b) M[a][b] += r[a] * r[b]; M[a][4] += r[a]; }
    }
    for (int c = 0; c < 4; ++c) {   // Gauss-Jordan with partial pivoting
        int p = c; for (int r = c + 1; r < 4; ++r) if (std::fabs(M[r][c]) > std::fabs(M[p][c])) p = r;
        if (std::fabs(M[p][c]) < 1e-12) return false;
        for (int k = 0; k < 5; ++k) std::swap(M[c][k], M[p][k]);
        for (int r = 0; r < 4; ++r) if (r != c) { const double f = M[r][c] / M[c][c]; for (int k = c; k < 5; ++k) M[r][k] -= f * M[c][k]; }
    }
    const double A = M[0][4] / M[0][0], C = M[1][4] / M[1][1], D = M[2][4] / M[2][2], E = M[3][4] / M[3][3];
    if (A <= 0 || C <= 0) return false;
    const double x0 = -D / (2 * A), y0 = -E / (2 * C), Gv = 1 + A * x0 * x0 + C * y0 * y0;
    if (Gv <= 0) return false;
    cx = (float)(x0 + mx); cy = (float)(y0 + my); rx = (float)std::sqrt(Gv / A); ry = (float)std::sqrt(Gv / C);
    return std::isfinite(rx) && std::isfinite(ry);
}

class Finder {
    ztai::Detector eyes{ L"zt_eyes.onnx", 0x45594557u };
    std::unique_ptr<Ort::Session> encoder, decoder;
    ztai::Cache<Fits> cache{ 24 };
public:
    double lastMs = 0;
    void reset() { eyes.reset(); encoder.reset(); decoder.reset(); cache.clear(); }

    // Every eye in the frame scoring above the sensitivity threshold, fitted. Caller holds ztai::lock().
    // style: 0 = decide per eye (black and white ink or colour), 1 = always colour, 2 = always manga ink
    std::shared_ptr<Fits> find(const Img& frame, float sensitivity, int maxEyes = 6, int style = 0) {
        const float minScore = 0.62f - 0.5f * std::clamp(sensitivity, 0.0f, 100.0f) / 100.0f;
        uint64_t key = ztai::fingerprint(frame, 0x45464954u) ^ ((uint64_t)(minScore * 1000) * 0x9E3779B97F4A7C15ull) ^ (uint64_t)maxEyes ^ ((uint64_t)style << 40);
        if (auto hit = cache.find(key)) return hit;
        auto seen = eyes.find(frame, 0.12f);
        auto out = std::make_shared<Fits>();
        out->tone = seen->tone;
        std::vector<ztai::Box> boxes;
        for (const ztai::Box& b : seen->boxes) if (b.score >= minScore && b.w >= 5 && b.h >= 4) boxes.push_back(b);
        if ((int)boxes.size() > maxEyes) boxes.resize(maxEyes);
        for (const ztai::Box& b : boxes) {
            EyeFit f;
            if (fit(frame, b, f, style)) out->eyes.push_back(std::move(f));
        }
        return cache.put(key, std::move(*out));
    }

    bool fit(const Img& frame, const ztai::Box& box, EyeFit& F, int style = 0) {
        F.box = box;
        auto T0 = std::chrono::steady_clock::now();
        auto lap = [&](const char* what) {
            if (!std::getenv("ZT_EYEFIND_STATS")) return;
            auto t = std::chrono::steady_clock::now();
            std::fprintf(stderr, "fit %s %.1f ms\n", what, std::chrono::duration<double, std::milli>(t - T0).count()); T0 = t;
        };
        const float s = std::max(box.w, box.h) * 1.6f;
        F.side = s; F.ox = box.cx() - s * 0.5f; F.oy = box.cy() - s * 0.5f;
        // ---- 1024 crop for MobileSAM
        constexpr int N = 1024;
        std::vector<float> crop((size_t)N * N * 3);
        concurrency::parallel_for(0, N, [&](int y) {
            for (int x = 0; x < N; ++x) sampleCubic(frame, F.ox + (x + 0.5f) * s / N, F.oy + (y + 0.5f) * s / N, &crop[((size_t)y * N + x) * 3]);
        });
        lap("crop");
        {
            // black and white ink (a manga page): its own fit, no MobileSAM
            std::vector<float> g((size_t)G * G * 3, 0.f), Lg((size_t)G * G);
            for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) {
                float acc[3] = { 0, 0, 0 };
                for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) { const size_t q = (size_t)(y * 4 + j) * N + x * 4 + i; for (int c = 0; c < 3; ++c) acc[c] += crop[q * 3 + c]; }
                for (int c = 0; c < 3; ++c) g[((size_t)y * G + x) * 3 + c] = acc[c] / 16.0f;
            }
            {
                std::vector<float> ch[3] = { std::vector<float>((size_t)G * G), std::vector<float>((size_t)G * G), std::vector<float>((size_t)G * G) };
                for (size_t i = 0; i < Lg.size(); ++i) for (int c = 0; c < 3; ++c) ch[c][i] = g[i * 3 + c];
                for (int c = 0; c < 3; ++c) gaussBlur(ch[c], G, G, 1.0f);
                for (size_t i = 0; i < Lg.size(); ++i) { const float c3[3] = { ch[0][i], ch[1][i], ch[2][i] }; Lg[i] = lum255(c3); }
            }
            const bool ink = style == 2 || (style == 0 && looksInked(F, box, g, Lg, s));
            if (ink) { const bool ok = fitManga(frame, box, F, g, Lg, s); lap("manga"); return ok; }
        }
        if (!encoder) encoder = std::make_unique<Ort::Session>(ztai::runtime().open(L"zt_select_encoder.onnx"));
        if (!decoder) decoder = std::make_unique<Ort::Session>(ztai::runtime().open(L"zt_select_decoder.onnx"));
        auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        std::vector<float> emb;
        {
            const int64_t dims[] = { N, N, 3 };
            auto t = Ort::Value::CreateTensor<float>(memory, crop.data(), crop.size(), dims, 3);
            const char* in = "input_image"; const char* outn = "image_embeddings";
            auto r = encoder->Run(Ort::RunOptions{ nullptr }, &in, &t, 1, &outn, 1);
            const float* d = r[0].GetTensorData<float>(); emb.assign(d, d + (size_t)256 * 64 * 64);
        }
        lap("encode");
        const float k = N / s;
        std::vector<float> coords = { (box.x - F.ox) * k, (box.y - F.oy) * k, (box.x + box.w - F.ox) * k, (box.y + box.h - F.oy) * k };
        std::vector<float> labels = { 2, 3 };
        std::vector<float> previous((size_t)256 * 256, 0.f); float hasPrev = 0, orig[2] = { (float)N, (float)N };
        const int64_t dE[] = { 1, 256, 64, 64 }, dC[] = { 1, 2, 2 }, dL[] = { 1, 2 }, dP[] = { 1, 1, 256, 256 }, d1[] = { 1 }, d2[] = { 2 };
        std::array<Ort::Value, 6> ins{
            Ort::Value::CreateTensor<float>(memory, emb.data(), emb.size(), dE, 4),
            Ort::Value::CreateTensor<float>(memory, coords.data(), coords.size(), dC, 3),
            Ort::Value::CreateTensor<float>(memory, labels.data(), labels.size(), dL, 2),
            Ort::Value::CreateTensor<float>(memory, previous.data(), previous.size(), dP, 4),
            Ort::Value::CreateTensor<float>(memory, &hasPrev, 1, d1, 1),
            Ort::Value::CreateTensor<float>(memory, orig, 2, d2, 1) };
        const char* names[] = { "image_embeddings", "point_coords", "point_labels", "mask_input", "has_mask_input", "orig_im_size" };
        const char* outs[] = { "masks", "iou_predictions" };
        auto res = decoder->Run(Ort::RunOptions{ nullptr }, names, ins.data(), 6, outs, 2);
        auto shape = res[0].GetTensorTypeAndShapeInfo().GetShape();
        if (shape.size() != 4 || shape[2] != N || shape[3] != N) return false;
        lap("decode");
        // The decoder offers four outlines. Take the most solid one (no holes, no stray bits) that stays in
        // the eye box: a hair strand over the eye breaks up some offers but rarely all of them.
        const float* allLogits = res[0].GetTensorData<float>();
        const float* scores = res[1].GetTensorData<float>();
        const int offers = (int)std::min<int64_t>(4, shape[1]);
        int pick = 0; float pickQ = -1; size_t area0 = 0;
        {
            const float bx0 = (box.x - F.ox) * k / 4, by0 = (box.y - F.oy) * k / 4, bx1 = (box.x + box.w - F.ox) * k / 4, by1 = (box.y + box.h - F.oy) * k / 4;
            const float mx = (bx1 - bx0) * 0.12f, my = (by1 - by0) * 0.12f;
            for (int o = 0; o < offers; ++o) {
                const float* lg = allLogits + (size_t)o * N * N;
                Mask m((size_t)G * G); size_t a = 0, in = 0;
                for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) {
                    const bool v = lg[(size_t)(4 * y + 2) * N + 4 * x + 2] > 0;
                    m[(size_t)y * G + x] = v; a += v;
                    if (v && x >= bx0 - mx && x <= bx1 + mx && y >= by0 - my && y <= by1 + my) ++in;
                }
                if (o == 0) area0 = a;
                if (a < 12 || in < a * 0.85f) continue;
                if (o > 0 && (a < area0 * 0.6f || a > area0 * 1.6f + 20)) continue;
                const Mask big = biggest(m, G, G), filled = fillHoles(big, G, G);
                size_t kept = 0, full = 0;
                for (size_t i = 0; i < m.size(); ++i) { kept += big[i] && m[i]; full += filled[i]; }
                const float solid = full ? (float)kept / full * ((float)kept / a) : 0.0f;
                const float q = solid * (0.5f + 0.5f * scores[o]);
                if (q > pickQ + 0.02f) { pickQ = q; pick = o; }
            }
        }
        const float* logits = allLogits + (size_t)pick * N * N;
        Mask op1024((size_t)N * N);
        for (size_t i = 0; i < op1024.size(); ++i) op1024[i] = logits[i] > 0;
        op1024 = biggest(op1024, N, N);
        size_t area = 0; for (uint8_t v : op1024) area += v;
        if (area < 200) return false;
        // stored soft opening at 512
        F.opening.assign((size_t)GO * GO, 0);
        for (int y = 0; y < GO; ++y) for (int x = 0; x < GO; ++x) {
            const int a = op1024[(size_t)(2 * y) * N + 2 * x] + op1024[(size_t)(2 * y) * N + 2 * x + 1] + op1024[(size_t)(2 * y + 1) * N + 2 * x] + op1024[(size_t)(2 * y + 1) * N + 2 * x + 1];
            F.opening[(size_t)y * GO + x] = (uint8_t)(a * 255 / 4);
        }
        // ---- the 256 working grid
        std::vector<float> sm((size_t)G * G * 3, 0.f);
        Mask op((size_t)G * G, 0);
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) {
            float acc[3] = { 0, 0, 0 }; int on = 0;
            for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
                const size_t q = (size_t)(y * 4 + j) * N + x * 4 + i;
                for (int c = 0; c < 3; ++c) acc[c] += crop[q * 3 + c];
                on += op1024[q];
            }
            for (int c = 0; c < 3; ++c) sm[((size_t)y * G + x) * 3 + c] = acc[c] / 16.0f;
            op[(size_t)y * G + x] = on >= 8;
        }
        op = biggest(op, G, G);
        std::vector<float> L((size_t)G * G);
        {
            std::vector<float> ch[3] = { std::vector<float>((size_t)G * G), std::vector<float>((size_t)G * G), std::vector<float>((size_t)G * G) };
            for (size_t i = 0; i < L.size(); ++i) for (int c = 0; c < 3; ++c) ch[c][i] = sm[i * 3 + c];
            for (int c = 0; c < 3; ++c) gaussBlur(ch[c], G, G, 1.0f);
            for (size_t i = 0; i < L.size(); ++i) { const float c3[3] = { ch[0][i], ch[1][i], ch[2][i] }; L[i] = lum255(c3); }
        }
        Mask inner = eroded(op, G, G, 2);
        { size_t c = 0; for (uint8_t v : inner) c += v; if (c < 20) inner = op; }
        int xmin = G, xmax = -1; std::vector<float> Lin;
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) if (inner[(size_t)y * G + x]) { xmin = std::min(xmin, x); xmax = std::max(xmax, x); Lin.push_back(L[(size_t)y * G + x]); }
        if (xmax < xmin || Lin.size() < 12) return false;
        const int ow = xmax - xmin + 1;
        std::sort(Lin.begin(), Lin.end());
        const float p90 = Lin[std::min(Lin.size() - 1, (size_t)(Lin.size() * 0.92f))];
        // iris seed: the centre of darkness well inside the opening (the lash line hugs the rim)
        const std::vector<float> dt = distance(op, G, G);
        float dmax = 0; for (float d : dt) dmax = std::max(dmax, d);
        Mask deep((size_t)G * G, 0); int nDeep = 0;
        for (size_t i = 0; i < deep.size(); ++i) { deep[i] = op[i] && dt[i] > std::max(2.0f, dmax * 0.38f); nDeep += deep[i]; }
        if (!nDeep) return false;
        double sw = 0, sx = 0, sy = 0;
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) {
            const size_t i = (size_t)y * G + x; if (!deep[i]) continue;
            const float d = std::max(0.0f, p90 - L[i]); const double wgt = d * d;
            sw += wgt; sx += wgt * x; sy += wgt * y;
        }
        if (sw < 1e-6) { sw = 0; sx = sy = 0; for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) if (deep[(size_t)y * G + x]) { sw += 1; sx += x; sy += y; } }
        const float ccx = (float)(sx / sw), ccy = (float)(sy / sw);
        std::vector<float> Lb = L; gaussBlur(Lb, G, G, 1.5f);
        int px = -1, py = -1; float best = 1e9f;
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) {
            const size_t i = (size_t)y * G + x; if (!deep[i]) continue;
            const float v = Lb[i] + ((x - ccx) * (x - ccx) + (y - ccy) * (y - ccy)) / ((ow * 0.25f) * (ow * 0.25f)) * 0.15f;
            if (v < best) { best = v; px = x; py = y; }
        }
        // ---- GrabCut inside the opening
        std::vector<uint8_t> gc((size_t)G * G, GC_BGD);
        for (size_t i = 0; i < gc.size(); ++i) if (op[i]) gc[i] = GC_PR_FGD;
        Mask whiteish((size_t)G * G, 0);
        for (size_t i = 0; i < whiteish.size(); ++i) {
            const float* c = &sm[i * 3];
            const float range = std::max({ c[0], c[1], c[2] }) - std::min({ c[0], c[1], c[2] });
            whiteish[i] = inner[i] && L[i] > p90 - 0.12f && range < 70;
        }
        std::vector<int> lab; const int nl = components(whiteish, G, G, lab);
        std::vector<uint8_t> seedLab(nl + 1, 0);
        const int band = (int)(ow * 0.2f);
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) {
            const int l = lab[(size_t)y * G + x]; if (!l) continue;
            if ((x >= xmin && x < xmin + band) || (x > xmax - band && x <= xmax)) seedLab[l] = 1;
        }
        int nSeeds = 0; for (int l = 1; l <= nl; ++l) nSeeds += seedLab[l];
        for (size_t i = 0; i < gc.size(); ++i) if (lab[i] && seedLab[lab[i]]) gc[i] = GC_BGD;
        const int r = std::max(2, (int)(ow * 0.03f));
        for (int y = py - r; y <= py + r; ++y) for (int x = px - r; x <= px + r; ++x)
            if (x >= 0 && y >= 0 && x < G && y < G && (x - px) * (x - px) + (y - py) * (y - py) <= r * r) gc[(size_t)y * G + x] = GC_FGD;
        for (size_t i = 0; i < gc.size(); ++i) if (!op[i]) gc[i] = GC_BGD;
        lap("grid");
        const std::vector<uint8_t> gcInit = gc;
        grabCut(sm, G, G, gc, 4);
        Mask iris((size_t)G * G);
        for (size_t i = 0; i < iris.size(); ++i) iris[i] = (gc[i] == GC_FGD || gc[i] == GC_PR_FGD) && op[i];
        iris = dilated(eroded(iris, G, G, 1), G, G, 1);
        {
            std::vector<int> l2; components(iris, G, G, l2);
            const int want = l2[(size_t)py * G + px];
            if (want) for (size_t i = 0; i < iris.size(); ++i) iris[i] = l2[i] == want;
            else iris = biggest(iris, G, G);
        }
        iris = fillHoles(iris, G, G);
        for (size_t i = 0; i < iris.size(); ++i) iris[i] = iris[i] && op[i];
        // The white is what GrabCut left that reaches a corner of the eye. Whites that do not (catchlights,
        // a light band drawn across the iris) belong to the iris; so does lid shadow, trimmed below.
        Mask white((size_t)G * G, 0);
        {
            Mask rest((size_t)G * G);
            for (size_t i = 0; i < rest.size(); ++i) rest[i] = op[i] && !iris[i];
            std::vector<int> lw; const int nw = components(rest, G, G, lw);
            std::vector<uint8_t> corner(nw + 1, 0);
            for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) {
                const int l = lw[(size_t)y * G + x];
                if (l && ((x >= xmin && x < xmin + std::max(1, band)) || (x > xmax - std::max(1, band) && x <= xmax))) corner[l] = 1;
            }
            int any = 0; for (int l = 1; l <= nw; ++l) any += corner[l];
            for (size_t i = 0; i < white.size(); ++i) white[i] = lw[i] && (corner[lw[i]] || !any);
            Mask m((size_t)G * G);
            for (size_t i = 0; i < m.size(); ++i) m[i] = op[i] && !white[i];
            std::vector<int> l2; components(m, G, G, l2);
            const int want = l2[(size_t)py * G + px];
            if (want) { for (size_t i = 0; i < m.size(); ++i) m[i] = l2[i] == want; iris = m; }
        }
        {
            // Lid shadow across the top of the white often joins the iris as a thin band. The iris is the
            // thick part: an opening with a disc half its own inscribed radius keeps it and drops the band.
            const std::vector<float> di = distance(iris, G, G);
            float r0 = 0; for (float d : di) r0 = std::max(r0, d);
            const float rr = 0.55f * r0;
            if (r0 >= 4) {
                Mask core((size_t)G * G), notCore((size_t)G * G);
                for (size_t i = 0; i < core.size(); ++i) { core[i] = di[i] > rr; notCore[i] = !core[i]; }
                const std::vector<float> dc = distance(notCore, G, G);
                Mask opened((size_t)G * G);
                for (size_t i = 0; i < opened.size(); ++i) opened[i] = iris[i] && dc[i] <= rr + 0.5f;
                std::vector<int> l3; components(opened, G, G, l3);
                const int want = l3[(size_t)py * G + px];
                if (want) for (size_t i = 0; i < opened.size(); ++i) opened[i] = l3[i] == want;
                else opened = biggest(opened, G, G);
                size_t ar = 0; for (uint8_t v : opened) ar += v;
                if (ar >= 6) iris = opened;
            }
        }
        {
            // keep the iris pixels for the paint, grown by about one frame pixel (the anti-aliased rim), inside the opening
            const int grow = std::max(1, (int)std::lround(G / std::max(1.0f, F.side)));
            const Mask big = dilated(iris, G, G, grow);
            F.irisGrid.assign((size_t)G * G, 0);
            for (size_t i = 0; i < big.size(); ++i) F.irisGrid[i] = (big[i] && op[i]) ? 255 : 0;
        }
        if (const char* dump = std::getenv("ZT_EYEFIND_DUMP")) {   // offline debugging: the grid, the opening, GrabCut, the iris
            static int count = 0; char path[512];
            std::snprintf(path, sizeof(path), "%s/eye%03d.raw", dump, count++);
            if (FILE* fp = std::fopen(path, "wb")) {
                std::vector<uint8_t> b((size_t)G * G * 7);
                for (size_t i = 0; i < (size_t)G * G; ++i) {
                    for (int c = 0; c < 3; ++c) b[i * 7 + c] = (uint8_t)std::lround(sm[i * 3 + c]);
                    b[i * 7 + 3] = op[i] * 255; b[i * 7 + 4] = gcInit[i]; b[i * 7 + 5] = gc[i]; b[i * 7 + 6] = iris[i] * 255;
                }
                std::fwrite(b.data(), 1, b.size(), fp); std::fclose(fp);
            }
        }
        // ---- first guess from the mask: the widest row gives the centre line and the half width
        int y0 = G, y1 = -1;
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) if (iris[(size_t)y * G + x]) { y0 = std::min(y0, y); y1 = std::max(y1, y); }
        if (y1 < y0) return false;
        std::vector<float> widths(y1 - y0 + 1, 0), lo(y1 - y0 + 1, 0), hi(y1 - y0 + 1, 0);
        int nIris = 0;
        for (int y = y0; y <= y1; ++y) {
            int a2 = G, b2 = -1;
            for (int x = 0; x < G; ++x) if (iris[(size_t)y * G + x]) { a2 = std::min(a2, x); b2 = std::max(b2, x); ++nIris; }
            if (b2 >= a2) { widths[y - y0] = (float)(b2 - a2); lo[y - y0] = (float)a2; hi[y - y0] = (float)b2; }
        }
        if (nIris < 6) return false;
        int rbest = 0; float wbest = -1;
        for (int i = 0; i < (int)widths.size(); ++i) {
            float acc = 0;
            for (int j = -1; j <= 1; ++j) { const int t = i + j; if (t >= 0 && t < (int)widths.size()) acc += widths[t]; }
            acc /= 3.0f;
            if (acc > wbest) { wbest = acc; rbest = i; }
        }
        float cy = (float)(y0 + rbest), rx = wbest * 0.5f + 0.5f;
        float cx = (lo[rbest] + hi[rbest]) * 0.5f;
        auto opAt = [&](int x, int y) { return x >= 0 && y >= 0 && x < G && y < G && op[(size_t)y * G + x]; };
        const bool below = opAt((int)cx, y1 + 1), above = opAt((int)cx, y0 - 1);
        float ry;
        if (below && y1 - cy > rx * 0.6f) ry = (y1 - cy) + 0.5f;
        else if (above && cy - y0 > rx * 0.6f) ry = (cy - y0) + 0.5f;
        else ry = rx * 1.18f;
        ry = std::clamp(ry, rx * 0.85f, rx * 1.6f);
        const float maskRatio = ry / rx;
        // ---- the rim, measured: rays from the iris seed; where a ray first leaves the iris into the
        // white, that is the rim. Rays that run into a lid (or along lid shadow) say nothing.
        Mask inM((size_t)G * G);
        for (size_t i = 0; i < inM.size(); ++i) inM[i] = op[i] && !white[i];
        std::vector<float> ex, ey;
        auto castRays = [&](bool up) {
            ex.clear(); ey.clear();
            constexpr int RAYS = 96;
            for (int r = 0; r < RAYS; ++r) {
                const float th = 2 * 3.14159265f * r / RAYS, dx = std::cos(th), dy = std::sin(th);
                if (!up && dy < -0.45f) continue;   // upwards: the lid or a catchlight, rarely the rim
                float t = 0; int lastX = px, lastY = py;
                for (t = 0.5f; t < G; t += 0.5f) {
                    const int x = (int)std::lround(px + dx * t), y = (int)std::lround(py + dy * t);
                    if (x < 0 || y < 0 || x >= G || y >= G) break;
                    const size_t i = (size_t)y * G + x;
                    if (inM[i]) { lastX = x; lastY = y; continue; }
                    if (white[i]) { ex.push_back((lastX + x) * 0.5f); ey.push_back((lastY + y) * 0.5f); }
                    break;
                }
            }
        };
        F.irisFree = false;
        float rfx = 0, rfy = 0, rfa = 0, rfb = 0; bool rimOk = false;
        auto fixedRatio = [&](const std::vector<float>& xs, const std::vector<float>& ys, float q) {
            // circle in (x, y/q): x^2 + (y/q)^2 = 2 cx x + 2 (cy/q) (y/q) + c
            double M[3][4] = {};
            for (size_t i = 0; i < xs.size(); ++i) {
                const double x = xs[i], y = ys[i] / q, r[3] = { 2 * x, 2 * y, 1 }, rhs = x * x + y * y;
                for (int a2 = 0; a2 < 3; ++a2) { for (int b2 = 0; b2 < 3; ++b2) M[a2][b2] += r[a2] * r[b2]; M[a2][3] += r[a2] * rhs; }
            }
            for (int c = 0; c < 3; ++c) {
                int pv = c; for (int r = c + 1; r < 3; ++r) if (std::fabs(M[r][c]) > std::fabs(M[pv][c])) pv = r;
                if (std::fabs(M[pv][c]) < 1e-12) return false;
                for (int k2 = 0; k2 < 4; ++k2) std::swap(M[c][k2], M[pv][k2]);
                for (int r = 0; r < 3; ++r) if (r != c) { const double f = M[r][c] / M[c][c]; for (int k2 = c; k2 < 4; ++k2) M[r][k2] -= f * M[c][k2]; }
            }
            const double ccx = M[0][3] / M[0][0], ccyq = M[1][3] / M[1][1], c0 = M[2][3] / M[2][2];
            const double r2 = c0 + ccx * ccx + ccyq * ccyq;
            if (r2 <= 0) return false;
            rfx = (float)ccx; rfy = (float)(ccyq * q); rfa = (float)std::sqrt(r2); rfb = rfa * q;
            return true;
        };
        for (int attempt = 0; attempt < 2 && !rimOk; ++attempt) {
            castRays(attempt == 1);
            if (ex.size() >= 8) {
                std::vector<float> xs = ex, ys = ey;
                for (int pass = 0; pass < 3; ++pass) {
                    const float keep[4] = { rfx, rfy, rfa, rfb };
                    bool ok = fitUpright(xs, ys, rfx, rfy, rfa, rfb) && rfb / rfa > 0.6f && rfb / rfa < 1.9f;
                    if (!ok) ok = fixedRatio(xs, ys, maskRatio);
                    if (!ok) { rfx = keep[0]; rfy = keep[1]; rfa = keep[2]; rfb = keep[3]; break; }
                    // drop the points far off this ellipse and fit again
                    std::vector<float> nx, ny;
                    const float tol = std::max(1.5f, 0.1f * std::min(rfa, rfb));
                    for (size_t i = 0; i < ex.size(); ++i) {
                        const float u = (ex[i] - rfx) / rfa, v = (ey[i] - rfy) / rfb;
                        if (std::fabs(std::sqrt(u * u + v * v) - 1.0f) * std::min(rfa, rfb) <= tol) { nx.push_back(ex[i]); ny.push_back(ey[i]); }
                    }
                    if (nx.size() < 8) { if (pass == 0) rimOk = false; break; }
                    xs.swap(nx); ys.swap(ny);
                    rimOk = ok;
                }
                if (rimOk) {
                    // the inliers must wrap some of the way round and the ellipse must hold the seed
                    int bins[12] = {};
                    for (size_t i = 0; i < xs.size(); ++i) {
                        const float a2 = std::atan2((ys[i] - rfy) / rfb, (xs[i] - rfx) / rfa);
                        bins[std::clamp((int)((a2 + 3.14159265f) / (2 * 3.14159265f) * 12), 0, 11)] = 1;
                    }
                    int cover = 0; for (int b2 : bins) cover += b2;
                    const float su = (px - rfx) / rfa, sv = (py - rfy) / rfb;
                    rimOk = cover >= 3 && su * su + sv * sv < 1.0f && rfa >= 1.5f && rfa < ow * 0.6f;
                }
            }
        }
        if (rimOk) { cx = rfx; cy = rfy; rx = rfa; ry = rfb; F.irisFree = true; }
        finish(frame, F, op, white, iris, L, sm, s, cx, cy, rx, ry);
        lap("fit");
        return true;
    }

    // A manga page: almost no colour in the eye box, and both real ink and real paper.
    static bool looksInked(const EyeFit& F, const ztai::Box& box, const std::vector<float>& g, const std::vector<float>& L, float s) {
        const float k = G / s;
        const int x0 = std::max(0, (int)((box.x - F.ox) * k)), x1 = std::min(G - 1, (int)((box.x + box.w - F.ox) * k));
        const int y0 = std::max(0, (int)((box.y - F.oy) * k)), y1 = std::min(G - 1, (int)((box.y + box.h - F.oy) * k));
        std::vector<float> range; int dark = 0, bright = 0, n = 0;
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            const size_t i = (size_t)y * G + x; const float* c = &g[i * 3];
            range.push_back(std::max({ c[0], c[1], c[2] }) - std::min({ c[0], c[1], c[2] }));
            dark += L[i] < 0.4f; bright += L[i] > 0.7f; ++n;
        }
        if (n < 50) return false;
        std::nth_element(range.begin(), range.begin() + (size_t)(range.size() * 0.95f), range.end());
        return range[(size_t)(range.size() * 0.95f)] < 22.0f && dark > n * 0.04f && bright > n * 0.25f;
    }

    // Manga eye: the iris is an inked ring (or a filled ink shape) on white paper, the white of the eye is
    // the paper between the lid lines. The ellipse whose edge is ink with paper just outside it, sized
    // like an iris (bigger than a pupil, narrower than the eye), is the iris.
    static bool fitManga(const Img& frame, const ztai::Box& box, EyeFit& F, const std::vector<float>& sm, const std::vector<float>& L, float s) {
        const float k = G / s;
        const float bx0 = (box.x - F.ox) * k, by0 = (box.y - F.oy) * k, bw = box.w * k, bh = box.h * k;
        std::vector<float> D((size_t)G * G);
        for (size_t i = 0; i < D.size(); ++i) D[i] = std::clamp((0.78f - L[i]) / 0.58f, 0.0f, 1.0f);
        auto Db = [&](float x, float y) -> float {
            x = std::clamp(x, 0.0f, G - 1.001f); y = std::clamp(y, 0.0f, G - 1.001f);
            const int xi = (int)x, yi = (int)y; const float fx = x - xi, fy = y - yi;
            const float* r0 = &D[(size_t)yi * G + xi]; const float* r1 = r0 + G;
            return (r0[0] * (1 - fx) + r0[1] * fx) * (1 - fy) + (r1[0] * (1 - fx) + r1[1] * fx) * fy;
        };
        constexpr int A = 64; float ca[A], sa[A], wa[A];
        for (int a = 0; a < A; ++a) {
            const float th = 2 * 3.14159265f * a / A; ca[a] = std::cos(th); sa[a] = std::sin(th);
            wa[a] = sa[a] < -0.6f ? 0.35f : (sa[a] > 0.75f ? 0.5f : 1.0f);   // lids cover the top and bottom
        }
        auto score = [&](float cx, float cy, float rx, float ry) {
            const float t = std::max(1.5f, 0.14f * std::min(rx, ry));
            float acc = 0, wsum = 0;
            for (int a = 0; a < A; ++a) {
                const float dr = Db(cx + ca[a] * rx, cy + sa[a] * ry);
                const float di = Db(cx + ca[a] * (rx - t), cy + sa[a] * (ry - t));
                const float dq = Db(cx + ca[a] * (rx + 1.2f * t), cy + sa[a] * (ry + 1.2f * t));
                acc += wa[a] * std::clamp(std::max(dr, di) - dq, -0.5f, 1.0f); wsum += wa[a];
            }
            return acc / wsum;
        };
        auto okShape = [&](float rx, float ry) { return rx >= 2 && rx <= bw * 0.4f && ry >= bh * 0.15f && ry <= bh * 0.7f && rx / ry > 0.6f && rx / ry < 1.25f; };
        float best = -9, p[4] = { 0, 0, 0, 0 };
        const float asps[5] = { 0.7f, 0.8f, 0.9f, 1.0f, 1.1f };
        for (int iy = 0; iy < 9; ++iy) for (int ix = 0; ix < 15; ++ix) for (int ir = 0; ir < 9; ++ir) for (float asp : asps) {
            const float cy = by0 + bh * (0.25f + 0.5f * iy / 8), cx = bx0 + bw * (0.15f + 0.7f * ix / 14);
            const float ry = bh * (0.2f + 0.4f * ir / 8), rx = ry * asp;
            if (!okShape(rx, ry)) continue;
            const float sc = score(cx, cy, rx, ry);
            if (sc > best) { best = sc; p[0] = cx; p[1] = cy; p[2] = rx; p[3] = ry; }
        }
        float step[4] = { bw * 0.03f, bh * 0.03f, bw * 0.02f, bh * 0.02f };
        for (int it = 0; it < 60; ++it) {
            bool better = false;
            for (int q = 0; q < 4; ++q) for (int sg = -1; sg <= 1; sg += 2) {
                float c[4] = { p[0], p[1], p[2], p[3] }; c[q] += sg * step[q];
                if (!okShape(c[2], c[3])) continue;
                const float sc = score(c[0], c[1], c[2], c[3]);
                if (sc > best) { best = sc; std::copy(c, c + 4, p); better = true; }
            }
            if (!better) { for (float& v : step) v *= 0.5f; if (step[0] < 0.05f) break; }
        }
        if (best < 0.22f) return false;
        const float cx = p[0], cy = p[1], rx = p[2], ry = p[3];
        const float t = std::max(1.5f, 0.14f * std::min(rx, ry));
        auto rho = [&](int x, int y) { const float u = (x - cx) / rx, v = (y - cy) / ry; return std::sqrt(u * u + v * v); };
        // the white of the eye: paper outside the iris, cut off by the lid lines (ink grown a little to close gaps)
        const float py0 = by0 - bh * 0.05f, py1 = by0 + bh * 1.05f;
        // The corners of a drawn eye are often open, so the paper of the eye runs on into the paper of the
        // face. The detector's box holds the corners: the white stops at its sides.
        auto inPad = [&](int x, int y) { return x >= bx0 && x <= bx0 + bw && y >= py0 && y <= py1; };
        Mask ink((size_t)G * G), disk((size_t)G * G), cand((size_t)G * G);
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) { const size_t i = (size_t)y * G + x; ink[i] = L[i] < 0.45f; disk[i] = rho(x, y) <= 1.0f; }
        const Mask inkG = dilated(ink, G, G, 2);
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) { const size_t i = (size_t)y * G + x; cand[i] = L[i] > 0.62f && !disk[i] && !inkG[i] && inPad(x, y); }
        std::vector<int> lab; const int nl = components(cand, G, G, lab);
        std::vector<uint8_t> keep(nl + 1, 0);
        const float band = 1.0f + 4.0f * t / std::min(rx, ry);
        for (int y = 0; y < G; ++y) for (int x = 0; x < G; ++x) {
            const int l = lab[(size_t)y * G + x]; if (!l) continue;
            const float r = rho(x, y), dy = (y - cy) / ry;
            if (r <= band && std::fabs(dy) < 0.7f) keep[l] = 1;
        }
        Mask sclera((size_t)G * G, 0);
        for (size_t i = 0; i < sclera.size(); ++i) sclera[i] = lab[i] && keep[lab[i]];
        // the lid curves across the eye from the columns where the white shows, smoothed as parabolas
        std::vector<double> xs, ts, bs;
        int sx0 = G, sx1 = -1;
        for (int x = 0; x < G; ++x) {
            int a = -1, b = -1;
            for (int y = 0; y < G; ++y) if (sclera[(size_t)y * G + x]) { if (a < 0) a = y; b = y; }
            if (a < 0) continue;
            xs.push_back(x); ts.push_back(a - 1.5); bs.push_back(b + 1.5); sx0 = std::min(sx0, x); sx1 = std::max(sx1, x);
        }
        auto quad = [&](const std::vector<double>& ys, double* c) {
            double M[3][4] = {};
            for (size_t i = 0; i < xs.size(); ++i) { const double r[3] = { 1, xs[i], xs[i] * xs[i] }; for (int a = 0; a < 3; ++a) { for (int b = 0; b < 3; ++b) M[a][b] += r[a] * r[b]; M[a][3] += r[a] * ys[i]; } }
            for (int c2 = 0; c2 < 3; ++c2) {
                int pv = c2; for (int r = c2 + 1; r < 3; ++r) if (std::fabs(M[r][c2]) > std::fabs(M[pv][c2])) pv = r;
                if (std::fabs(M[pv][c2]) < 1e-9) return false;
                for (int q = 0; q < 4; ++q) std::swap(M[c2][q], M[pv][q]);
                for (int r = 0; r < 3; ++r) if (r != c2) { const double f = M[r][c2] / M[c2][c2]; for (int q = c2; q < 4; ++q) M[r][q] -= f * M[c2][q]; }
            }
            for (int a = 0; a < 3; ++a) c[a] = M[a][3] / M[a][a];
            return true;
        };
        double ct[3], cb[3];
        const bool lids = xs.size() >= 6 && (sx1 - sx0) > rx * 0.8f && quad(ts, ct) && quad(bs, cb);
        Mask op((size_t)G * G, 0);
        const int ex0 = (int)std::floor(std::min<float>(lids ? (float)sx0 : cx - rx, cx - rx)), ex1 = (int)std::ceil(std::max<float>(lids ? (float)sx1 : cx + rx, cx + rx));
        for (int y = 0; y < G; ++y) for (int x = std::max(0, ex0); x <= std::min(G - 1, ex1); ++x) {
            const size_t i = (size_t)y * G + x;
            bool in;
            if (lids) {
                const double top = ct[0] + ct[1] * x + ct[2] * x * x, bot = cb[0] + cb[1] * x + cb[2] * x * x;
                in = (y >= top && y <= bot && (disk[i] || sclera[i] || !ink[i])) || sclera[i];
                if (in && !disk[i] && !sclera[i] && (x < sx0 || x > sx1)) in = false;
            } else in = disk[i];
            op[i] = in && inPad(x, y);
        }
        op = fillHoles(biggest(op, G, G), G, G);
        size_t area = 0; for (uint8_t v : op) area += v;
        if (area < 30) return false;
        Mask iris((size_t)G * G), white((size_t)G * G);
        for (size_t i = 0; i < op.size(); ++i) { iris[i] = disk[i] && op[i]; white[i] = sclera[i] && op[i]; }
        F.opening.assign((size_t)GO * GO, 0);
        {
            std::vector<float> o((size_t)G * G); for (size_t i = 0; i < o.size(); ++i) o[i] = op[i];
            gaussBlur(o, G, G, 0.5f);
            for (int y = 0; y < GO; ++y) for (int x = 0; x < GO; ++x) F.opening[(size_t)y * GO + x] = (uint8_t)std::lround(std::clamp(o[(size_t)(y / 2) * G + x / 2], 0.0f, 1.0f) * 255);
        }
        F.irisGrid.assign((size_t)G * G, 0);
        { const Mask big = dilated(iris, G, G, 1); for (size_t i = 0; i < big.size(); ++i) F.irisGrid[i] = (big[i] && op[i]) ? 255 : 0; }
        F.manga = true; F.irisFree = true;
        finish(frame, F, op, white, iris, L, sm, s, cx, cy, rx, ry);
        // the inked outline: how far ink runs inward from the iris edge at its middle height
        std::vector<float> runs;
        for (int sg = -1; sg <= 1; sg += 2) {
            // first ink inward from just outside the edge, then how long it lasts
            float start = -1, end = -1;
            for (float d = -1.5f; d < rx * 0.6f; d += 0.5f) {
                const bool on = Db(cx + sg * (rx - d), cy) > 0.5f;
                if (on && start < 0) start = d;
                if (start >= 0) { if (on) end = d; else break; }
                if (start < 0 && d > rx * 0.25f) break;
            }
            if (start >= 0) runs.push_back(std::max(0.5f, end - std::max(0.0f, start) + 0.5f));
        }
        const float rw = runs.empty() ? t : (runs.size() == 2 ? std::min(runs[0], runs[1]) : runs[0]);
        F.ringW = std::clamp(rw, std::max(1.0f, std::min(rx, ry) * 0.05f), std::min(rx, ry) * 0.3f) * s / G;
        F.blur = std::min(F.blur, 0.8f); F.noise = 0;
        return true;
    }

    // Shared by both fits: the iris ellipse into frame px, the opening as a whole, and how the shot looks.
    static void finish(const Img& frame, EyeFit& F, const Mask& op, const Mask& white, const Mask& iris, const std::vector<float>& L,
                       const std::vector<float>& sm, float s, float cx, float cy, float rx, float ry) {
        const float g2f = s / G;
        F.icx = F.fromGridX(cx); F.icy = F.fromGridY(cy); F.irx = rx * g2f; F.iry = ry * g2f;
        // ---- the opening as a whole
        int lx = G, rxp = -1, lyS = 0, ryS = 0, oy0 = G, oy1 = -1;
        F.top.assign(G, -1.0f);
        for (int x = 0; x < G; ++x) {
            int t = -1, b = -1;
            for (int y = 0; y < G; ++y) if (op[(size_t)y * G + x]) { if (t < 0) t = y; b = y; }
            if (t < 0) continue;
            F.top[x] = F.fromGridY((float)t - 0.5f);
            if (x < lx) { lx = x; lyS = (t + b) / 2; }
            if (x > rxp) { rxp = x; ryS = (t + b) / 2; }
            oy0 = std::min(oy0, t); oy1 = std::max(oy1, b);
        }
        F.cxl = F.fromGridX((float)lx - 0.5f); F.cyl = F.fromGridY((float)lyS);
        F.cxr = F.fromGridX((float)rxp + 0.5f); F.cyr = F.fromGridY((float)ryS);
        F.ocx = (F.cxl + F.cxr) * 0.5f; F.ocy = F.fromGridY((oy0 + oy1) * 0.5f);
        F.ow = std::hypot(F.cxr - F.cxl, F.cyr - F.cyl); F.oh = (oy1 - oy0 + 1) * g2f;
        F.tilt = std::atan2(F.cyr - F.cyl, F.cxr - F.cxl);
        // ---- what the shot looks like: its white, its ink, its iris brightness, its softness and grain
        {
            const Mask sIn = eroded(white, G, G, 1);
            std::vector<std::pair<float, int>> ws;
            for (size_t i = 0; i < sIn.size(); ++i) if (sIn[i]) ws.push_back({ L[i], (int)i });
            if (ws.size() >= 4) {
                std::sort(ws.begin(), ws.end());
                double a[3] = { 0, 0, 0 }; int c = 0;
                for (size_t q = ws.size() / 2; q < ws.size(); ++q) { for (int j = 0; j < 3; ++j) a[j] += sm[(size_t)ws[q].second * 3 + j]; ++c; }
                for (int j = 0; j < 3; ++j) F.sclera[j] = (float)(a[j] / c / 255.0);
            }
            const Mask ring = dilated(op, G, G, 2);
            std::vector<std::pair<float, int>> rs;
            for (size_t i = 0; i < ring.size(); ++i) if (ring[i] && !op[i]) rs.push_back({ L[i], (int)i });
            if (rs.size() >= 4) {
                std::sort(rs.begin(), rs.end());
                double a[3] = { 0, 0, 0 }; const size_t m = std::max<size_t>(1, rs.size() / 8);
                for (size_t q = 0; q < m; ++q) for (int j = 0; j < 3; ++j) a[j] += sm[(size_t)rs[q].second * 3 + j];
                for (int j = 0; j < 3; ++j) F.line[j] = (float)(a[j] / m / 255.0);
            }
            std::vector<float> il;
            for (size_t i = 0; i < iris.size(); ++i) if (iris[i]) il.push_back(L[i]);
            if (!il.empty()) { std::nth_element(il.begin(), il.begin() + il.size() / 2, il.end()); F.irisLum = il[il.size() / 2]; }
        }
        measureSoftness(frame, F);
    }

    // Edge blur: across the iris rim on both sides (sclera to iris), the steepest slope against the
    // contrast gives the blur of a step edge. Grain: what is left in the white after a 3x3 average.
    static void measureSoftness(const Img& frame, EyeFit& F) {
        auto lumAt = [&](float x, float y) { float c[3]; sampleLin(frame, x, y, c); return lum255(c); };
        std::vector<float> sig;
        for (int side = -1; side <= 1; side += 2) {
            const float yy = F.icy;
            const float xa = F.icx + side * F.irx * 0.7f, xb = F.icx + side * F.irx * 1.3f;
            if (F.open(xb, yy) < 0.9f) continue;                  // the rim must meet the white here
            const int n = 48; float prof[n];
            for (int i = 0; i < n; ++i) prof[i] = lumAt(xa + (xb - xa) * i / (n - 1.0f), yy);
            const float step = std::fabs(xb - xa) / (n - 1.0f);
            float lo = 1, hi = 0, g = 0;
            for (int i = 0; i < n; ++i) { lo = std::min(lo, prof[i]); hi = std::max(hi, prof[i]); }
            for (int i = 1; i < n; ++i) g = std::max(g, std::fabs(prof[i] - prof[i - 1]) / step);
            const float c = hi - lo;
            if (c > 0.18f && g > 1e-4f) sig.push_back(c / (g * 2.5066f));
        }
        F.blur = sig.empty() ? 0.6f : std::clamp((sig.size() == 2 ? std::min(sig[0], sig[1]) : sig[0]), 0.3f, 6.0f);
        // grain
        double acc = 0; int cnt = 0;
        const int x0 = std::max(1, (int)(F.icx - F.irx * 3)), x1 = std::min(frame.w - 2, (int)(F.icx + F.irx * 3));
        const int y0 = std::max(1, (int)(F.icy - F.iry * 2)), y1 = std::min(frame.h - 2, (int)(F.icy + F.iry * 2));
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            const float ex = (x + 0.5f - F.icx) / (F.irx * 1.25f), ey = (y + 0.5f - F.icy) / (F.iry * 1.25f);
            if (ex * ex + ey * ey < 1) continue;                  // not the iris
            if (F.open(x + 0.5f, y + 0.5f) < 0.99f || F.open(x - 1.5f, y + 0.5f) < 0.99f || F.open(x + 2.5f, y + 0.5f) < 0.99f ||
                F.open(x + 0.5f, y - 1.5f) < 0.99f || F.open(x + 0.5f, y + 2.5f) < 0.99f) continue;
            auto l = [&](int xx, int yy) { const PF_Pixel& p = frame.row(yy)[xx]; return (0.299f * p.red + 0.587f * p.green + 0.114f * p.blue) / 255.0f; };
            float m = 0; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) m += l(x + i, y + j);
            const float d = l(x, y) - m / 9.0f;
            acc += d * d; ++cnt;
        }
        F.noise = cnt >= 12 ? (float)std::sqrt(acc / cnt) * 1.12f : 0.0f;
    }
};

// Steady across frames: each eye is compared with the same eye one frame before and after (never across a
// cut). A size that jumps on one frame takes the middle of the three; a centre that jumps off the line
// between its neighbours takes that line; an eye lost on one frame between two that have it is carried over.
inline Fits steady(const Fits& cur, const Fits* prev, const Fits* next) {
    Fits out = cur;
    if (prev && ztai::cutBetween(ztai::Seen{ {}, prev->tone }, ztai::Seen{ {}, cur.tone })) prev = nullptr;
    if (next && ztai::cutBetween(ztai::Seen{ {}, next->tone }, ztai::Seen{ {}, cur.tone })) next = nullptr;
    auto match = [](const Fits* f, float x, float y, float reach) -> const EyeFit* {
        if (!f) return nullptr;
        const EyeFit* best = nullptr; float bd = reach;
        for (const EyeFit& e : f->eyes) { const float d = std::hypot(e.box.cx() - x, e.box.cy() - y); if (d < bd) { bd = d; best = &e; } }
        return best;
    };
    auto med3 = [](float a, float b, float c) { return std::max(std::min(a, b), std::min(std::max(a, b), c)); };
    for (EyeFit& e : out.eyes) {
        const float reach = std::max(e.box.w, e.box.h) * 0.6f;
        const EyeFit* p = match(prev, e.box.cx(), e.box.cy(), reach);
        const EyeFit* n = match(next, e.box.cx(), e.box.cy(), reach);
        if (!p || !n) continue;
        // sizes and the iris position inside the eye, in units of the detector box (it moves with the face)
        const float bw = std::max(1.0f, e.box.w), pw = std::max(1.0f, p->box.w), nw = std::max(1.0f, n->box.w);
        e.irx = med3(p->irx / pw, e.irx / bw, n->irx / nw) * bw; e.iry = med3(p->iry / pw, e.iry / bw, n->iry / nw) * bw;
        const float rx = (e.icx - e.box.cx()) / bw, ry = (e.icy - e.box.cy()) / bw;
        const float px = (p->icx - p->box.cx()) / pw, py = (p->icy - p->box.cy()) / pw;
        const float nx = (n->icx - n->box.cx()) / nw, ny = (n->icy - n->box.cy()) / nw;
        const float mx = (px + nx) * 0.5f, my = (py + ny) * 0.5f;
        const float agree = std::hypot(px - nx, py - ny);   // neighbours that disagree say nothing
        if (std::hypot(rx - mx, ry - my) * bw > 0.3f * std::min(e.irx, e.iry) && agree * bw < 0.3f * std::min(e.irx, e.iry)) {
            e.icx = e.box.cx() + mx * bw; e.icy = e.box.cy() + my * bw;
        }
    }
    if (prev && next) {
        for (const EyeFit& p : prev->eyes) {
            const float reach = std::max(p.box.w, p.box.h) * 0.6f;
            if (match(&out, p.box.cx(), p.box.cy(), reach)) continue;
            const EyeFit* n = match(next, p.box.cx(), p.box.cy(), reach);
            if (!n) continue;
            EyeFit e = p;   // carried over to where the eye is between its neighbours
            const float dx = (n->icx - p.icx) * 0.5f, dy = (n->icy - p.icy) * 0.5f;
            e.icx += dx; e.icy += dy; e.ox += dx; e.oy += dy; e.box.x += dx; e.box.y += dy;
            e.ocx += dx; e.ocy += dy; e.cxl += dx; e.cxr += dx; e.cyl += dy; e.cyr += dy;
            for (float& t : e.top) if (t >= 0) t += dy;
            out.eyes.push_back(std::move(e));
        }
    }
    return out;
}

}  // namespace eyefind
}  // namespace ztfx
