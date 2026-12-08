/*
 * ZTFX_TrackHUD.h — a machine-vision tracking overlay: it finds or is given
 * targets, and draws the instrument that is watching them.
 *
 * WHERE THE TARGETS COME FROM (all three mix freely)
 *
 *   manual    up to six points the user parents or keyframes.
 *   auto      found in the footage each frame by one cue: motion against an
 *             earlier frame, brightness, or closeness to a picked colour. The
 *             cue is averaged onto a coarse grid, smoothed, thresholded and
 *             split into connected blobs; blobs outside the size limits are
 *             dropped. Detection is a PURE FUNCTION OF THE FRAMES IT READS —
 *             no memory of earlier renders — so scrubbing, RAM preview and
 *             multi-machine renders agree. IDs come from a spatial ordering
 *             (left to right, top to bottom, size rank, or a zone code that
 *             depends only on where the blob is), so a blob keeps its number
 *             while others come and go.
 *   hands     a procedural 21-landmark hand (wrist, four joints per finger —
 *             the usual hand-tracker topology) built from a wrist point, a
 *             palm direction, size, spread and per-finger curl. It is real 3D
 *             geometry: curled fingers go into depth and foreshorten.
 *
 * WHAT MAKES IT READ AS A TRACKER RATHER THAN A STICKER
 *
 *   it has to ACQUIRE    a marker that is simply there is a graphic. Each
 *          target first searches (large, loose, spinning, wandering, trailing
 *          nested echo circles that share one tangent point), then snaps
 *          tight with an overshoot, then holds with a small jitter. Signal
 *          Loss makes targets drop out and re-acquire on a closed-form cycle.
 *   the lines stay thin    about 1.5 px at 1080p, drawn with a one-pixel
 *          anti-aliased edge and no soft falloff. Glow is a light pass on top,
 *          never the body of the line. Barrel curve is applied to the
 *          GEOMETRY, not by resampling the picture, so it costs no sharpness.
 *   the numbers move    confidence flickers at tracker rate, coordinates are
 *          the real projected position, telemetry columns scroll.
 *   it has depth    every target sits at a depth in comp 3D, binned into
 *          far / mid / near layers that parallax under the comp camera, fade
 *          with fog and can blur by distance from a focus depth.
 *
 * Text is a built-in 5x7 pixel font (digits, A-Z, a few symbols) rendered as
 * area-covered cells, so it holds at any size control without a font file.
 *
 * Everything is closed-form in time: no state, no rand().
 */

#ifndef ZTFX_TRACKHUD_H
#define ZTFX_TRACKHUD_H

#include "ZTFX_Geo3D.h"
#include <cstdio>

namespace ztfx {

enum { TH_MAX_MANUAL = 6, TH_MAX_AUTO = 12 };
enum { TH_PLAY_AUTO = 1, TH_PLAY_PROGRESS, TH_PLAY_LOOP };
enum { TH_CUE_OFF = 1, TH_CUE_MOTION, TH_CUE_BRIGHT, TH_CUE_COLOUR };
enum { TH_ORDER_LR = 1, TH_ORDER_TB, TH_ORDER_SIZE, TH_ORDER_ZONE };
enum { TH_LABEL_OFF = 1, TH_LABEL_ID, TH_LABEL_ID_CONF, TH_LABEL_FULL };
enum { TH_TELE_OFF = 1, TH_TELE_CORNERS, TH_TELE_SIDES, TH_TELE_BOTH };
enum { TH_HANDS_OFF = 1, TH_HANDS_ONE, TH_HANDS_TWO };

/* ================================================================ detect */

struct THBlob {
    float x = 0, y = 0;          // cue-weighted centroid, buffer px
    float bw = 0, bh = 0;        // bounding box, buffer px
    float strength = 0;          // 0..1 above threshold
    float area = 0;              // buffer px^2
    int   id = 0;                // label number
};

struct THDetectParams {
    int   cue = TH_CUE_OFF;
    float sensitivity = 0.6f;            // 0..1
    float keyR = 255, keyG = 120, keyB = 20;   // picked colour, 0..255
    float minPx = 24.0f, maxPx = 400.0f; // blob diameter limits, buffer px
    int   maxCount = 4;
    int   order = TH_ORDER_LR;
};

/*
 * Find blobs in `cur` (and `prev` for the motion cue). Pure: the result
 * depends on nothing but these pixels and D.
 *
 * The cue is pooled onto cells (~1/192 of the long side) before anything else.
 * Working per pixel would make the blob edge follow noise and grain, and the
 * centroid would shimmer; pooling is what makes the same object give the same
 * blob on consecutive frames. Rows of cells are independent, so the pooling
 * loop is safe to run in parallel and gives identical results at any thread
 * count.
 */
inline void thDetect(const Img& cur, const Img* prev,
                     const THDetectParams& D, std::vector<THBlob>& out) {
    out.clear();
    if (D.cue == TH_CUE_OFF || D.maxCount <= 0 || cur.w < 8 || cur.h < 8 || !cur.base) return;
    if (D.cue == TH_CUE_MOTION &&
        (!prev || !prev->base || prev->w != cur.w || prev->h != cur.h)) return;

    const int w = cur.w, h = cur.h;
    const int cell = std::max(2, (int)std::lround((float)std::max(w, h) / 192.0f));
    const int gw = (w + cell - 1) / cell, gh = (h + cell - 1) / cell;

    Plane cuePl; cuePl.init(gw, gh);
    const int cueMode = D.cue;
    const float kr = D.keyR, kg = D.keyG, kb = D.keyB;

#pragma omp parallel for schedule(static)
    for (int gy = 0; gy < gh; ++gy) {
        const int y0 = gy * cell, y1 = std::min(h, y0 + cell);
        float* crow = cuePl.row(gy);
        for (int gx = 0; gx < gw; ++gx) {
            const int x0 = gx * cell, x1 = std::min(w, x0 + cell);
            float sum = 0.0f;
            for (int y = y0; y < y1; ++y) {
                const PF_Pixel* cp = cur.row(y);
                const PF_Pixel* pp = (cueMode == TH_CUE_MOTION) ? prev->row(y) : nullptr;
                for (int x = x0; x < x1; ++x) {
                    const float a = cp[x].alpha / 255.0f;
                    float v;
                    if (cueMode == TH_CUE_MOTION) {
                        v = std::fabs(luma255(&cp[x]) - luma255(&pp[x])) / 255.0f;
                    } else if (cueMode == TH_CUE_BRIGHT) {
                        v = luma255(&cp[x]) / 255.0f;
                    } else {
                        const float dr = cp[x].red - kr, dg = cp[x].green - kg,
                                    db = cp[x].blue - kb;
                        v = 1.0f - std::sqrt(dr * dr + dg * dg + db * db) / 441.673f;
                    }
                    sum += v * a;
                }
            }
            crow[gx] = sum / (float)((y1 - y0) * (x1 - x0));
        }
    }
    // speckle removal: one 3x3 box. A lone hot cell is diluted below threshold,
    // a real blob is barely touched.
    boxBlurH(cuePl, 1); boxBlurV(cuePl, 1);

    const float s = saturate(D.sensitivity);
    float thr;
    if (cueMode == TH_CUE_MOTION)      thr = lerpf(0.22f, 0.012f, s);
    else if (cueMode == TH_CUE_BRIGHT) thr = lerpf(0.97f, 0.40f, s);
    else                               thr = lerpf(0.97f, 0.72f, s);

    // Gap-spanning mask. Frame differencing lights only what CHANGED, so a
    // plain moving object shows up as two crescents (where it arrived and
    // where it left) with nothing between. Growing the mask before labelling
    // joins fragments closer than about the smallest blob size into one
    // target; the centroid, box and area are still measured on the original
    // cells, so the growth never inflates a blob.
    std::vector<unsigned char> grown((size_t)gw * gh, 0);
    {
        const int rr = (cueMode == TH_CUE_MOTION)
            ? std::max(1, std::min(6, (int)std::lround(D.minPx / (float)cell))) : 0;
        std::vector<unsigned char> tmp((size_t)gw * gh, 0);
        for (int gy = 0; gy < gh; ++gy)
            for (int gx = 0; gx < gw; ++gx) {
                unsigned char m = 0;
                for (int k = std::max(0, gx - rr); k <= std::min(gw - 1, gx + rr) && !m; ++k)
                    m = cuePl.v[(size_t)gy * gw + k] > thr ? 1 : 0;
                tmp[(size_t)gy * gw + gx] = m;
            }
        for (int gy = 0; gy < gh; ++gy)
            for (int gx = 0; gx < gw; ++gx) {
                unsigned char m = 0;
                for (int k = std::max(0, gy - rr); k <= std::min(gh - 1, gy + rr) && !m; ++k)
                    m = tmp[(size_t)k * gw + gx];
                grown[(size_t)gy * gw + gx] = m;
            }
    }

    // connected components, 8-neighbour, raster seed order (deterministic)
    std::vector<int> label((size_t)gw * gh, 0);
    std::vector<int> stack;
    struct Acc { double sw, sx, sy, sv; int n, x0, y0, x1, y1, seed; };
    std::vector<Acc> comps;
    for (int gy = 0; gy < gh; ++gy) {
        for (int gx = 0; gx < gw; ++gx) {
            const size_t i0 = (size_t)gy * gw + gx;
            if (label[i0] || !grown[i0]) continue;
            Acc a; a.sw = a.sx = a.sy = a.sv = 0; a.n = 0;
            a.x0 = gw; a.x1 = -1; a.y0 = gh; a.y1 = -1; a.seed = (int)i0;
            const int id = (int)comps.size() + 1;
            label[i0] = id; stack.push_back((int)i0);
            while (!stack.empty()) {
                const int i = stack.back(); stack.pop_back();
                const int x = i % gw, y = i / gw;
                const float v = cuePl.v[(size_t)i];
                if (v > thr) {
                    const double wgt = (double)(v - thr) + 1e-4;
                    a.sw += wgt; a.sx += wgt * (x + 0.5); a.sy += wgt * (y + 0.5);
                    a.sv += v; ++a.n;
                    a.x0 = std::min(a.x0, x); a.x1 = std::max(a.x1, x);
                    a.y0 = std::min(a.y0, y); a.y1 = std::max(a.y1, y);
                }
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!dx && !dy) continue;
                        const int nx = x + dx, ny = y + dy;
                        if (nx < 0 || ny < 0 || nx >= gw || ny >= gh) continue;
                        const size_t ni = (size_t)ny * gw + nx;
                        if (label[ni] || !grown[ni]) continue;
                        label[ni] = id; stack.push_back((int)ni);
                    }
                }
            }
            comps.push_back(a);
        }
    }

    struct Cand { THBlob b; float score; int seed; int zone; };
    std::vector<Cand> cands;
    for (const Acc& a : comps) {
        if (a.n <= 0) continue;
        const float areaPx = (float)a.n * (float)(cell * cell);
        // size = equivalent diameter for a solid blob; for motion, where only
        // the changed rim is lit, the box is the honest measure of the object
        const float boxD = 0.5f * (float)((a.x1 - a.x0 + 1) + (a.y1 - a.y0 + 1)) * (float)cell;
        const float diam = cueMode == TH_CUE_MOTION ? boxD : std::sqrt(areaPx * 4.0f / kPI);
        if (diam < D.minPx || diam > D.maxPx) continue;
        Cand c;
        c.b.x = (float)(a.sx / a.sw) * cell;
        c.b.y = (float)(a.sy / a.sw) * cell;
        c.b.bw = (float)(a.x1 - a.x0 + 1) * cell;
        c.b.bh = (float)(a.y1 - a.y0 + 1) * cell;
        const float mean = (float)(a.sv / a.n);
        c.b.strength = saturate((mean - thr) / std::max(0.02f, (cueMode == TH_CUE_MOTION ? 0.25f : 1.0f - thr)));
        c.b.area = areaPx;
        c.score = areaPx * (0.35f + c.b.strength);
        c.seed = a.seed;
        const int zx = std::min(7, std::max(0, (int)(c.b.x / (float)w * 8.0f)));
        const int zy = std::min(5, std::max(0, (int)(c.b.y / (float)h * 6.0f)));
        c.zone = zy * 8 + zx + 1;
        cands.push_back(c);
    }
    // keep the strongest N (ties broken by raster seed so the choice is total)
    std::sort(cands.begin(), cands.end(), [](const Cand& p, const Cand& q) {
        if (p.score != q.score) return p.score > q.score;
        return p.seed < q.seed;
    });
    if ((int)cands.size() > D.maxCount) cands.resize((size_t)D.maxCount);
    for (size_t i = 0; i < cands.size(); ++i) cands[i].b.id = (int)i + 1;   // size rank

    if (D.order == TH_ORDER_LR) {
        std::sort(cands.begin(), cands.end(), [](const Cand& p, const Cand& q) {
            if (p.b.x != q.b.x) return p.b.x < q.b.x;
            return p.seed < q.seed;
        });
    } else if (D.order == TH_ORDER_TB || D.order == TH_ORDER_ZONE) {
        std::sort(cands.begin(), cands.end(), [](const Cand& p, const Cand& q) {
            if (p.b.y != q.b.y) return p.b.y < q.b.y;
            return p.seed < q.seed;
        });
    }
    for (size_t i = 0; i < cands.size(); ++i) {
        if (D.order == TH_ORDER_ZONE)      cands[i].b.id = cands[i].zone;
        else if (D.order != TH_ORDER_SIZE) cands[i].b.id = (int)i + 1;
        out.push_back(cands[i].b);
    }
}

/* ================================================================ params */

struct THCol { float r = 1, g = 1, b = 1; };

struct TrackHUDParams {
    CamAE cam;
    float ds = 1.0f;                 // buffer px per full-res px (for readouts)
    float time = 0.0f;               // seconds
    uint32_t seed = 1;

    // master
    int   playMode = TH_PLAY_AUTO;
    float progress = 1.0f;           // 0..1 (Progress mode)
    float acquire = 0.9f;            // seconds for one target to search + lock
    float stagger = 0.35f;           // delay between targets, fraction of acquire
    float loopLen = 4.0f;            // seconds (Loop mode)
    float searchSize = 3.4f;         // marker scale while searching
    float overshoot = 0.5f;          // 0..1
    float jitter = 0.8f;             // px, hold jitter
    float lossRate = 0.0f;           // 0..1 chance a hold cycle drops out

    // manual targets
    int   manualCount = 3;
    float mx[TH_MAX_MANUAL] = { 0, 0, 0, 0, 0, 0 };
    float my[TH_MAX_MANUAL] = { 0, 0, 0, 0, 0, 0 };
    float mz[TH_MAX_MANUAL] = { 0, 0, 0, 0, 0, 0 };

    // auto targets (blobs are found by thDetect and passed to the renderer)
    float autoDepth = 0.0f;
    float autoLayers = 0.0f;         // 0..1 spread of auto targets across layers

    // hands
    int   hands = TH_HANDS_OFF;
    float wristX[2] = { 0, 0 }, wristY[2] = { 0, 0 };
    float palmDir[2] = { 0, 0 };     // radians, AE convention (0 = up)
    float handSize = 360.0f;
    float spread = 0.5f;
    float curl[5] = { 0.15f, 0.1f, 0.1f, 0.15f, 0.2f };   // thumb..pinky, -1..1
    float palmPitch = 15.0f;         // degrees, tips away from lens
    float handDepth = -300.0f;
    float jointSize = 14.0f;
    float forearm = 0.8f;            // forearm line behind the wrist, fraction of Hand Size; 0 = none

    // marker stack
    bool  reticle = true;
    float retR = 76.0f;
    int   retGaps = 0;
    float retSpin = 40.0f;           // deg/s
    int   dialTicks = 0;
    int   lockArcs = 3;
    int   echoes = 4;
    bool  lockRing = false;
    float lockR = 7.0f;
    bool  box = false;
    float boxW = 640.0f, boxH = 600.0f;
    float bracket = 1.0f;            // corner length, fraction of half side; 1 = full outline
    float ghostOff = 120.0f;         // px, 0 with ghostDepth 0 = no ghost
    float ghostDepth = 900.0f;
    float crossReach = 0.0f;         // 0 = no crosshair
    int   contactTicks = 3;          // short strokes that flash round a target as it snaps
    bool  link = false;              // hair line joining locked targets in order

    // label
    int   label = TH_LABEL_ID;
    float leaderAng = 0.9f;          // radians, AE convention
    float leaderLen = 0.0f;          // 0 = text sits beside the ring, no leader
    float textPx = 11.0f;            // glyph height
    float flicker = 0.6f;

    // telemetry
    int   tele = TH_TELE_BOTH;
    float scroll = 3.0f;             // rows per second
    float margin = 36.0f;
    bool  status = true;
    float markSpacing = 320.0f;      // 0 = no registration marks

    // look
    THCol primary, secondary, alert;
    float lineWeight = 1.5f;
    float glow = 0.3f;
    float opacity = 1.0f;
    float chroma = 1.2f;             // px of fringe at the frame corner
    float barrel = 0.2f;             // 0..1

    // depth
    float layerSep = 600.0f;
    float fog = 0.3f;
    float focusDepth = 0.0f;
    float dofBlur = 0.0f;            // px of blur per 1000 units from focus

    TrackHUDParams() {
        primary.r = 1.0f;  primary.g = 0.36f; primary.b = 0.13f;
        secondary.r = 0.93f; secondary.g = 0.95f; secondary.b = 0.97f;
        alert.r = 1.0f; alert.g = 0.16f; alert.b = 0.12f;
    }
};

/* ============================================================ primitives */

struct THCtx {
    Plane *R = nullptr, *G = nullptr, *B = nullptr, *A = nullptr;
    int w = 0, h = 0;
    float bcx = 0, bcy = 0, bk = 0, bInvR2 = 0;     // barrel
    double zSum = 0; int zN = 0; bool dirty = false;

    // Barrel curve on geometry: pull points toward the centre by k r^2. Lines
    // are re-drawn through the curve rather than the picture being resampled,
    // which is why the overlay keeps its edge.
    void warp(float& x, float& y) const {
        if (bk <= 0.0f) return;
        const float dx = x - bcx, dy = y - bcy;
        const float s = 1.0f - bk * (dx * dx + dy * dy) * bInvR2;
        x = bcx + dx * s; y = bcy + dy * s;
    }
    void add(int x, int y, const THCol& c, float cov) {
        const size_t i = (size_t)y * w + x;
        R->v[i] += c.r * cov; G->v[i] += c.g * cov; B->v[i] += c.b * cov;
        A->v[i] += cov;
    }
    void over(int x, int y, const THCol& c, float cov) {
        const size_t i = (size_t)y * w + x;
        const float k = 1.0f - cov;
        R->v[i] = c.r * cov + R->v[i] * k; G->v[i] = c.g * cov + G->v[i] * k;
        B->v[i] = c.b * cov + B->v[i] * k; A->v[i] = cov + A->v[i] * k;
    }
};

// Crisp anti-aliased capsule: full coverage inside the half width, a one-pixel
// linear edge, nothing beyond. Coverage is ADDED (and normalised when the layer
// is merged) so abutting segments of one polyline do not double up at joints
// into bright beads the way an over-blend would leave dark ones.
inline void thLineRaw(THCtx& c, float x0, float y0, float x1, float y1,
                      float hw, const THCol& col, float alpha) {
    if (alpha <= 0.003f) return;
    hw = std::max(0.2f, hw);
    const float peak = std::min(1.0f, hw * 2.0f) * alpha;
    const float ext = hw + 1.0f;
    const int xa = std::max(0, (int)std::floor(std::min(x0, x1) - ext));
    const int xb = std::min(c.w - 1, (int)std::ceil(std::max(x0, x1) + ext));
    const int ya = std::max(0, (int)std::floor(std::min(y0, y1) - ext));
    const int yb = std::min(c.h - 1, (int)std::ceil(std::max(y0, y1) + ext));
    if (xa > xb || ya > yb) return;
    const float sx = x1 - x0, sy = y1 - y0;
    const float sl2 = sx * sx + sy * sy + 1e-6f;
    const float e2 = (hw + 0.5f) * (hw + 0.5f);
    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float qx = (float)x - x0, qy = (float)y - y0;
            const float t = clampf((qx * sx + qy * sy) / sl2, 0.0f, 1.0f);
            const float dx = qx - sx * t, dy = qy - sy * t;
            const float d2 = dx * dx + dy * dy;
            if (d2 >= e2) continue;
            const float cov = std::min(1.0f, hw + 0.5f - std::sqrt(d2)) * peak;
            if (cov > 0.002f) c.add(x, y, col, cov);
        }
    }
    c.dirty = true;
}

// A line through the barrel curve. Butt-joined pieces: each piece is trimmed
// so consecutive capsules do not overlap by a full round cap.
inline void thLine(THCtx& c, float x0, float y0, float x1, float y1,
                   float hw, const THCol& col, float alpha) {
    if (alpha <= 0.003f) return;
    const float len = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
    const int n = (c.bk > 0.0f && len > 48.0f) ? std::min(24, 1 + (int)(len / 48.0f)) : 1;
    float px = x0, py = y0; c.warp(px, py);
    if (n == 1) {
        float qx = x1, qy = y1; c.warp(qx, qy);
        thLineRaw(c, px, py, qx, qy, hw, col, alpha);
        return;
    }
    // a curved line is drawn as a max-blend-free strip: accumulate into the
    // same additive buffer but shorten each piece by the cap overlap
    for (int i = 1; i <= n; ++i) {
        const float t = (float)i / (float)n;
        float qx = lerpf(x0, x1, t), qy = lerpf(y0, y1, t); c.warp(qx, qy);
        float ax = px, ay = py;
        if (i > 1) {                       // start just past the previous cap
            const float dx = qx - px, dy = qy - py;
            const float l = std::sqrt(dx * dx + dy * dy) + 1e-6f;
            const float cut = std::min(l * 0.5f, hw + 0.5f);
            ax += dx / l * cut; ay += dy / l * cut;
        }
        thLineRaw(c, ax, ay, qx, qy, hw, col, alpha);
        px = qx; py = qy;
    }
}

/*
 * Circle / broken ring. n = 0 draws the whole circle; otherwise n equal arcs,
 * each covering `frac` of its slot, turned by `rot`. Only the pixels of the
 * annulus are visited (two spans per row), so a 300 px search circle costs its
 * perimeter, not its area.
 */
inline void thArc(THCtx& c, float cx, float cy, float r, float hw, int n,
                  float frac, float rot, const THCol& col, float alpha) {
    if (alpha <= 0.003f || r < 0.5f) return;
    c.warp(cx, cy);
    hw = std::max(0.2f, hw);
    const float peak = std::min(1.0f, hw * 2.0f) * alpha;
    const float ro = r + hw + 0.5f, ri = std::max(0.0f, r - hw - 0.5f);
    const int ya = std::max(0, (int)std::floor(cy - ro));
    const int yb = std::min(c.h - 1, (int)std::ceil(cy + ro));
    const bool broken = n > 0 && frac < 0.999f;
    const float slot = broken ? 6.2831853f / (float)n : 0.0f;
    const float arcPx = slot * r;                 // arc length of one slot
    for (int y = ya; y <= yb; ++y) {
        const float dy = (float)y - cy;
        const float o2 = ro * ro - dy * dy;
        if (o2 <= 0.0f) continue;
        const float xo = std::sqrt(o2);
        const float i2 = ri * ri - dy * dy;
        const float xi = i2 > 0.0f ? std::sqrt(i2) : -1.0f;
        for (int side = 0; side < 2; ++side) {
            float fa, fb;
            if (xi < 0.0f) { if (side) break; fa = cx - xo; fb = cx + xo; }
            else if (side == 0) { fa = cx - xo; fb = cx - xi; }
            else { fa = cx + xi; fb = cx + xo; }
            const int xa = std::max(0, (int)std::floor(fa));
            const int xb = std::min(c.w - 1, (int)std::ceil(fb));
            for (int x = xa; x <= xb; ++x) {
                const float dx = (float)x - cx;
                const float d = std::fabs(std::sqrt(dx * dx + dy * dy) - r);
                float cov = hw + 0.5f - d;
                if (cov <= 0.0f) continue;
                cov = std::min(1.0f, cov);
                if (broken) {
                    const float f = fractf((std::atan2(dy, dx) - rot) / slot);
                    if (f >= frac) continue;
                    const float e = std::min(f, frac - f) * arcPx;
                    cov *= saturate(e + 0.5f);
                }
                cov *= peak;
                if (cov > 0.002f) c.add(x, y, col, cov);
            }
        }
    }
    c.dirty = true;
}

// Opaque disc, composited OVER what is there (joint dots sit on their bones).
inline void thDisc(THCtx& c, float cx, float cy, float r, const THCol& col, float alpha) {
    if (alpha <= 0.003f || r < 0.2f) return;
    c.warp(cx, cy);
    const float peak = std::min(1.0f, r * 2.0f) * alpha;
    const int xa = std::max(0, (int)std::floor(cx - r - 1.0f));
    const int xb = std::min(c.w - 1, (int)std::ceil(cx + r + 1.0f));
    const int ya = std::max(0, (int)std::floor(cy - r - 1.0f));
    const int yb = std::min(c.h - 1, (int)std::ceil(cy + r + 1.0f));
    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float dx = (float)x - cx, dy = (float)y - cy;
            const float cov = saturate(r + 0.5f - std::sqrt(dx * dx + dy * dy)) * peak;
            if (cov > 0.002f) c.over(x, y, col, cov);
        }
    }
    c.dirty = true;
}

// Axis-aligned rectangle with exact area coverage (the pixel-font cell).
inline void thRect(THCtx& c, float x0, float y0, float x1, float y1,
                   const THCol& col, float alpha) {
    const int xa = std::max(0, (int)std::floor(x0));
    const int xb = std::min(c.w - 1, (int)std::ceil(x1) - 1);
    const int ya = std::max(0, (int)std::floor(y0));
    const int yb = std::min(c.h - 1, (int)std::ceil(y1) - 1);
    for (int y = ya; y <= yb; ++y) {
        const float cy = std::min(y1, (float)y + 1.0f) - std::max(y0, (float)y);
        if (cy <= 0.0f) continue;
        for (int x = xa; x <= xb; ++x) {
            const float cxv = std::min(x1, (float)x + 1.0f) - std::max(x0, (float)x);
            if (cxv <= 0.0f) continue;
            const float cov = cxv * cy * alpha;
            if (cov > 0.002f) c.add(x, y, col, cov);
        }
    }
    c.dirty = true;
}

/* ------------------------------------------------------------ pixel font */

// 5x7, one byte per row, bit 4 = leftmost column.
inline const unsigned char* thGlyph(char ch) {
    static const unsigned char kUpper[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}
    };
    static const unsigned char kDigit[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}
    };
    static const unsigned char kPlus[7]  = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static const unsigned char kMinus[7] = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const unsigned char kSlash[7] = {0x01,0x01,0x02,0x04,0x08,0x10,0x10};
    static const unsigned char kColon[7] = {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00};
    static const unsigned char kDot[7]   = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const unsigned char kLBr[7]   = {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E};
    static const unsigned char kRBr[7]   = {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E};
    static const unsigned char kPct[7]   = {0x18,0x19,0x02,0x04,0x08,0x13,0x03};
    static const unsigned char kLt[7]    = {0x02,0x04,0x08,0x10,0x08,0x04,0x02};
    static const unsigned char kGt[7]    = {0x08,0x04,0x02,0x01,0x02,0x04,0x08};
    static const unsigned char kUnder[7] = {0x00,0x00,0x00,0x00,0x00,0x00,0x1F};
    static const unsigned char kEq[7]    = {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00};
    static const unsigned char kHash[7]  = {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A};
    static const unsigned char kBar[7]   = {0x04,0x04,0x04,0x04,0x04,0x04,0x04};
    static const unsigned char kStar[7]  = {0x00,0x04,0x15,0x0E,0x15,0x04,0x00};
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if (ch >= 'A' && ch <= 'Z') return kUpper[ch - 'A'];
    if (ch >= '0' && ch <= '9') return kDigit[ch - '0'];
    switch (ch) {
        case '+': return kPlus;  case '-': return kMinus; case '/': return kSlash;
        case ':': return kColon; case '.': return kDot;   case '[': return kLBr;
        case ']': return kRBr;   case '%': return kPct;   case '<': return kLt;
        case '>': return kGt;    case '_': return kUnder; case '=': return kEq;
        case '#': return kHash;  case '|': return kBar;   case '*': return kStar;
        default:  return nullptr;                          // space and unknowns
    }
}

inline float thTextWidth(const char* s, float px) {
    int n = 0; while (s[n]) ++n;
    return n > 0 ? ((float)n * 6.0f - 1.0f) * (px / 7.0f) : 0.0f;
}

// Draw a string with its top-left at (x, y). `px` is the glyph height. `maxChars`
// limits how many characters are shown (type-on). Horizontal runs of lit cells
// are merged into one rectangle so coverage is exact along a stroke.
inline void thText(THCtx& c, float x, float y, const char* s, float px,
                   const THCol& col, float alpha, int maxChars = 9999,
                   bool rightAlign = false) {
    if (alpha <= 0.003f || px < 2.0f) return;
    const float u = px / 7.0f;
    if (rightAlign) x -= thTextWidth(s, px);
    for (int i = 0; s[i] && i < maxChars; ++i) {
        const unsigned char* g = thGlyph(s[i]);
        if (!g) continue;
        float gx = x + (float)i * 6.0f * u, gy = y;
        {   // warp the glyph as a rigid stamp so the cells stay square
            float wx = gx + 2.5f * u, wy = gy + 3.5f * u;
            c.warp(wx, wy);
            gx = wx - 2.5f * u; gy = wy - 3.5f * u;
        }
        for (int r = 0; r < 7; ++r) {
            const unsigned char bits = g[r];
            int col0 = 0;
            while (col0 < 5) {
                if (!(bits & (0x10 >> col0))) { ++col0; continue; }
                int col1 = col0;
                while (col1 < 5 && (bits & (0x10 >> col1))) ++col1;
                thRect(c, gx + col0 * u, gy + r * u, gx + col1 * u, gy + (r + 1) * u, col, alpha);
                col0 = col1;
            }
        }
    }
}

/* ============================================================ lock state */

struct THState {
    bool  visible = false;
    float scale = 1.0f;      // marker scale: searchSize while hunting, 1 at rest
    float lock = 0.0f;       // 0 searching .. 1 locked
    float lost = 0.0f;       // 1 while the signal is dropped
    float appear = 0.0f;     // fade-in
    float wander = 0.0f;     // 0..1 how loose the marker sits
    float spinExtra = 0.0f;  // extra rotation while hunting, radians
    float conf = 0.0f;       // displayed confidence 0..1
    float u = 0.0f;          // raw acquire phase
};

inline float thBackOut(float v, float overshoot) {
    const float c1 = 3.4f * saturate(overshoot), c3 = c1 + 1.0f;
    const float m = v - 1.0f;
    return 1.0f + c3 * m * m * m + c1 * m * m;
}

// Seconds of master time for the whole set to be locked.
inline float thTotalTime(const TrackHUDParams& P, int nSlots) {
    const float acq = std::max(0.05f, P.acquire);
    return acq * (1.0f + saturate(P.stagger) * (float)std::max(0, nSlots - 1));
}

/*
 * Where one target is in its life. Everything here is a function of
 * (master time, slot, seed): searching -> snap with overshoot -> hold, with
 * optional drop-outs on a hashed cycle. Nothing is remembered.
 */
inline THState thState(const TrackHUDParams& P, int slot, int nSlots, float baseConf) {
    THState s;
    const float acq = std::max(0.05f, P.acquire);
    const float stag = acq * saturate(P.stagger);
    float T;
    if (P.playMode == TH_PLAY_PROGRESS)  T = saturate(P.progress) * thTotalTime(P, nSlots);
    else if (P.playMode == TH_PLAY_LOOP) T = std::fmod(std::max(0.0f, P.time), std::max(0.2f, P.loopLen));
    else                                 T = P.time;
    float u = (T - (float)slot * stag) / acq;
    if (P.playMode == TH_PLAY_PROGRESS && P.progress >= 0.9999f) u = std::max(u, 1.0f);
    s.u = u;
    if (u < 0.0f) return s;
    s.visible = true;

    const uint32_t hs = P.seed * 2654435761u + (uint32_t)slot * 40503u;
    bool lostNow = false;
    if (u >= 1.0f && P.lossRate > 0.001f) {
        const float cyc = 2.0f + 2.0f * hash1(hs + 11u);
        const float ph = P.time / cyc + hash1(hs + 12u);
        const float k = std::floor(ph), cph = ph - k;
        if (hash2((uint32_t)(int32_t)k, hs + 13u) < P.lossRate) {
            if (cph >= 0.15f && cph < 0.45f) lostNow = true;
            else if (cph >= 0.45f && cph < 0.72f) u = 0.25f + 0.75f * (cph - 0.45f) / 0.27f;
        }
    }

    const float us = 0.5f;                          // search / snap split
    const float S = std::max(1.0f, P.searchSize);
    float e;
    if (lostNow) {
        e = 0.0f;
        s.scale = 1.0f + (S - 1.0f) * 0.5f;
        s.wander = 0.8f;
        s.lost = 1.0f;
    } else if (u < us) {
        e = 0.0f;
        const float q = u / us;
        s.scale = S * (1.0f + 0.05f * std::sin(P.time * 9.0f + (float)slot * 1.7f));
        s.wander = 1.0f - 0.45f * q;
    } else {
        const float v = saturate((u - us) / (1.0f - us));
        e = thBackOut(v, P.overshoot);
        s.scale = 1.0f + (S - 1.0f) * (1.0f - e);   // dips under 1 on the overshoot
        s.wander = std::max(0.0f, 1.0f - e) * 0.55f;
    }
    s.lock = saturate(e);
    s.appear = smoothstepf(0.0f, 0.12f, u);
    const float loose = 1.0f - s.lock;
    s.spinExtra = loose * loose * (P.time * 4.0f + (float)slot);

    // confidence: climbs while hunting, sits near its base with tracker-rate
    // flicker (stepped at 10 Hz — a per-frame random would read as noise, a
    // smooth one as an animation curve) plus a slow drift
    const float tick = std::floor(P.time * 10.0f);
    const float fl = (hash2((uint32_t)(int32_t)tick, hs + 21u) - 0.5f) * 0.10f * P.flicker
                   + (vnoise1(P.time * 0.7f, hs + 22u) - 0.5f) * 0.05f * P.flicker;
    if (lostNow) s.conf = 0.03f + 0.10f * hash2((uint32_t)(int32_t)tick, hs + 23u);
    else         s.conf = lerpf(0.10f + 0.35f * saturate(u / us), baseConf, s.lock) + fl * (0.4f + 0.6f * s.lock);
    s.conf = clampf(s.conf, 0.0f, 0.99f);
    return s;
}

/* =============================================================== drawing */

struct THTarget {
    float x = 0, y = 0, z = 0;
    float bw = 0, bh = 0;       // blob box (auto); 0 = use the Box size params
    float conf = 0.9f;
    int   id = 1;
    bool  isAuto = false;
    int   slot = 0;
};

inline float thFog(const TrackHUDParams& P, float z) {
    return 1.0f - saturate(P.fog) * saturate(z / std::max(50.0f, P.layerSep * 2.0f));
}

inline THCol thMix(const THCol& a, const THCol& b, float t) {
    THCol c; c.r = lerpf(a.r, b.r, t); c.g = lerpf(a.g, b.g, t); c.b = lerpf(a.b, b.b, t);
    return c;
}

inline void thBoxOutline(THCtx& c, float cx, float cy, float hx, float hy,
                         float bracket, float hw, const THCol& col, float alpha) {
    const float x0 = cx - hx, x1 = cx + hx, y0 = cy - hy, y1 = cy + hy;
    if (bracket >= 0.995f) {
        thLine(c, x0, y0, x1, y0, hw, col, alpha);
        thLine(c, x1, y0, x1, y1, hw, col, alpha);
        thLine(c, x1, y1, x0, y1, hw, col, alpha);
        thLine(c, x0, y1, x0, y0, hw, col, alpha);
        return;
    }
    const float lx = hx * bracket, ly = hy * bracket;
    const float xs[2] = { x0, x1 }, ys[2] = { y0, y1 };
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 2; ++j) {
            const float sx = i ? -1.0f : 1.0f, sy = j ? -1.0f : 1.0f;
            thLine(c, xs[i], ys[j], xs[i] + sx * lx, ys[j], hw, col, alpha);
            thLine(c, xs[i], ys[j], xs[i], ys[j] + sy * ly, hw, col, alpha);
        }
    }
}

// One target's whole marker stack.
inline void thDrawTarget(THCtx& c, const TrackHUDParams& P, const THTarget& tg,
                         int nSlots, int& lockedOut, int& lostOut) {
    const THState st = thState(P, tg.slot, nSlots, tg.conf);
    if (!st.visible) return;
    if (st.lock > 0.9f) ++lockedOut;
    if (st.lost > 0.5f) ++lostOut;

    float wpp = 1.0f;
    const V3 world = g3Anchor(P.cam, tg.x, tg.y, tg.z, &wpp);
    const P3 pr = g3Project(P.cam, world);
    if (!pr.ok) return;
    const float sc = clampf(pr.scale * wpp, 0.05f, 12.0f);   // 1 at rest

    const uint32_t hs = P.seed * 2654435761u + (uint32_t)tg.slot * 40503u;
    const float r0 = P.retR * sc;
    // loose wander while hunting + fine jitter always (a held lock is never
    // perfectly still; that residual twitch is what sells it as measured)
    const float wx = (vnoise1(P.time * 2.3f, hs + 31u) - 0.5f) * 1.8f * r0 * st.wander
                   + (hash2((uint32_t)(int32_t)std::floor(P.time * 24.0f), hs + 33u) - 0.5f) * 2.0f * P.jitter * sc;
    const float wy = (vnoise1(P.time * 2.3f, hs + 32u) - 0.5f) * 1.8f * r0 * st.wander
                   + (hash2((uint32_t)(int32_t)std::floor(P.time * 24.0f), hs + 34u) - 0.5f) * 2.0f * P.jitter * sc;
    const float cx = pr.x + wx, cy = pr.y + wy;

    const float blink = st.lost > 0.5f ? (fractf(P.time * 6.0f) < 0.5f ? 1.0f : 0.3f) : 1.0f;
    const float a = P.opacity * thFog(P, tg.z) * st.appear * blink;
    if (a <= 0.004f) return;
    const THCol main = thMix(P.primary, P.alert, st.lost);
    const THCol& pale = P.secondary;
    const float hw = std::max(0.3f, P.lineWeight * 0.5f * clampf(sc, 0.6f, 2.5f));
    const float r = r0 * st.scale;
    const float rot = P.retSpin * (kPI / 180.0f) * P.time + st.spinExtra + (float)tg.slot * 0.9f;
    const float L = st.lock;

    c.zSum += tg.z; ++c.zN;

    if (P.reticle) {
        // search echoes: nested circles sharing one tangent point, closing down
        // onto the target as the lock comes in
        if (P.echoes > 0 && L < 0.985f) {
            const float ea = rot * 0.35f + (float)tg.slot * 2.1f;
            const float dx = std::cos(ea), dy = std::sin(ea);
            const float qx = cx + dx * r, qy = cy + dy * r;
            const int E = std::min(8, P.echoes);
            for (int k = 1; k <= E; ++k) {
                const float f = (float)k / (float)(E + 1);
                const float rk = lerpf(r, r0 * 0.45f, f);
                thArc(c, qx - dx * rk, qy - dy * rk, rk, hw * 0.85f, 0, 1.0f, 0.0f, main,
                      a * (1.0f - L) * (1.0f - 0.55f * f));
            }
        }
        const int gaps = std::max(0, std::min(12, P.retGaps));
        const float frac = gaps > 0 ? clampf(0.88f - 0.22f * (1.0f - L), 0.2f, 1.0f) : 1.0f;
        thArc(c, cx, cy, r, hw, gaps, frac, rot, main, a * (0.75f + 0.25f * L));
        if (gaps > 0) {
            // a dot in each gap
            const float slotA = 6.2831853f / (float)gaps;
            for (int i = 0; i < gaps; ++i) {
                const float ga = rot + ((float)i + frac + (1.0f - frac) * 0.5f) * slotA;
                thDisc(c, cx + std::cos(ga) * r, cy + std::sin(ga) * r, hw * 1.5f + 0.4f, pale, a * L);
            }
        }
        // dial ticks inside the ring
        const int nt = std::max(0, std::min(96, P.dialTicks));
        for (int i = 0; i < nt; ++i) {
            const float ta = -rot * 0.5f + (float)i * 6.2831853f / (float)nt;
            const float tx = std::cos(ta), ty = std::sin(ta);
            const float ra = r * ((i % 4 == 0) ? 0.56f : 0.62f), rb = r * 0.74f;
            thLine(c, cx + tx * ra, cy + ty * ra, cx + tx * rb, cy + ty * rb, hw * 0.75f, pale, a * L * 0.9f);
        }
        // heavy lock arcs, counter-rotating
        // (unequal lengths, riding just inside the hair ring)
        const int na = std::max(0, std::min(8, P.lockArcs));
        for (int i = 0; i < na; ++i) {
            const float fr = 0.09f + 0.20f * hash1(hs + 71u + (uint32_t)i * 29u);
            const float st0 = -rot * 0.7f + (float)tg.slot
                            + ((float)i + 0.5f * hash1(hs + 73u + (uint32_t)i * 31u)) * 6.2831853f / (float)na;
            thArc(c, cx, cy, r * 0.955f, hw * 1.8f, 1, fr, st0, pale, a * L);
        }
    }

    if (P.lockRing && L > 0.02f) {
        const float rl = P.lockR * sc * (0.35f + 0.65f * thBackOut(L, 0.6f));
        thArc(c, cx, cy, rl, std::max(hw * 1.5f, rl * 0.2f), 0, 1.0f, 0.0f, main, a * L);
        thDisc(c, cx, cy, rl * 0.34f, main, a * L);
    }

    // contact ticks: a few short strokes and one arc scrap thrown off at the snap
    if (P.contactTicks > 0) {
        const float bell = 4.0f * L * (1.0f - L);
        if (bell > 0.02f) {
            const int nt2 = std::min(12, P.contactTicks);
            for (int i = 0; i < nt2; ++i) {
                const float ta = hash1(hs + 91u + (uint32_t)i * 37u) * 6.2831853f;
                const float ra = r0 * (1.25f + 0.5f * hash1(hs + 93u + (uint32_t)i * 41u));
                const float rb = ra + r0 * (0.25f + 0.35f * hash1(hs + 95u + (uint32_t)i * 43u));
                const float dx = std::cos(ta), dy = std::sin(ta);
                thLine(c, cx + dx * ra, cy + dy * ra, cx + dx * rb, cy + dy * rb, hw * 1.3f,
                       (i & 1) ? pale : main, a * bell);
            }
            thArc(c, cx, cy, r0 * 1.35f, hw, 1, 0.12f, rot * 1.3f, main, a * bell);
        }
    }

    if (P.crossReach > 0.5f) {
        const float reach = P.crossReach * sc * (0.5f + 0.5f * st.scale);
        const float ca = (1.0f - L) * rot * 0.3f;
        for (int i = 0; i < 4; ++i) {
            const float aa = ca + (float)i * kPI * 0.5f;
            const float dx = std::cos(aa), dy = std::sin(aa);
            const float ra = r * 1.10f, rb = ra + reach;
            thLine(c, cx + dx * ra, cy + dy * ra, cx + dx * rb, cy + dy * rb, hw * 0.8f, main, a * 0.9f);
            const float cap = hw * 2.0f + 2.5f * sc;       // end tick
            thLine(c, cx + dx * rb - dy * cap, cy + dy * rb + dx * cap,
                      cx + dx * rb + dy * cap, cy + dy * rb - dx * cap, hw * 0.8f, main, a * 0.9f);
        }
    }

    if (P.box) {
        const float bs = 1.0f + (st.scale - 1.0f) * 0.6f;
        const float hx = (tg.bw > 0.0f ? tg.bw * 0.5f * 1.12f + 6.0f * P.ds : P.boxW * 0.5f) * sc * bs;
        const float hy = (tg.bh > 0.0f ? tg.bh * 0.5f * 1.12f + 6.0f * P.ds : P.boxH * 0.5f) * sc * bs;
        if (P.bracket >= 0.995f) {
            // full outline: two edges in the pale colour, two in the primary
            thLine(c, cx - hx, cy - hy, cx + hx, cy - hy, hw, pale, a);
            thLine(c, cx + hx, cy - hy, cx + hx, cy + hy, hw, pale, a);
            thLine(c, cx + hx, cy + hy, cx - hx, cy + hy, hw, main, a);
            thLine(c, cx - hx, cy + hy, cx - hx, cy - hy, hw, main, a);
        } else {
            thBoxOutline(c, cx, cy, hx, hy, saturate(P.bracket), hw, main, a);
        }
        // measuring ticks down both sides
        for (int i = -2; i <= 2; ++i) {
            const float ty = cy + hy * 0.4f * (float)i;
            const float tl = (i == 0 ? 9.0f : 5.0f) * sc * std::max(1.0f, P.lineWeight * 0.66f);
            const float off = 5.0f * sc;
            thLine(c, cx - hx - off - tl, ty, cx - hx - off, ty, hw * 0.75f, pale, a * 0.7f * L);
            thLine(c, cx + hx + off, ty, cx + hx + off + tl, ty, hw * 0.75f, pale, a * 0.7f * L);
        }
        // ghost box at its own depth, tied back corner to corner
        if (std::fabs(P.ghostOff) > 0.5f || std::fabs(P.ghostDepth) > 0.5f) {
            float wpp2 = 1.0f;
            const float gz = tg.z + P.ghostDepth;
            const V3 gw3 = g3Anchor(P.cam, tg.x + P.ghostOff, tg.y - P.ghostOff * 0.6f, gz, &wpp2);
            const P3 gp = g3Project(P.cam, gw3);
            if (gp.ok) {
                const float sc2 = clampf(gp.scale * wpp2, 0.05f, 12.0f);
                const float gx = gp.x + wx, gy = gp.y + wy;
                // the back face shrinks with its depth (anchoring alone would keep it full size)
                const float gk = 1.0f / (1.0f + std::max(-0.5f, P.ghostDepth / (1500.0f * std::max(0.01f, P.ds))));
                const float ghx = hx / sc * sc2 * gk, ghy = hy / sc * sc2 * gk;
                const float ga = a * 0.5f * (0.4f + 0.6f * L) * thFog(P, gz) / std::max(0.05f, thFog(P, tg.z));
                thBoxOutline(c, gx, gy, ghx, ghy, 1.0f, hw * 0.8f, pale, ga);
                for (int i = 0; i < 4; ++i) {
                    const float sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? 1.0f : -1.0f;
                    thLine(c, cx + sx * hx, cy + sy * hy, gx + sx * ghx, gy + sy * ghy,
                           hw * 0.7f, sx < 0.0f ? main : pale, ga * (sx < 0.0f ? 1.2f : 0.6f));
                }
            }
        }
    }

    const float lv = std::max(L, st.lost);
    if (P.label != TH_LABEL_OFF && lv > 0.25f) {
        const float grow = saturate((lv - 0.25f) / 0.45f);
        const float dx = std::cos(P.leaderAng - kPI * 0.5f), dy = std::sin(P.leaderAng - kPI * 0.5f);
        const float len = P.leaderLen * sc;
        const float sx = dx >= 0.0f ? 1.0f : -1.0f;
        const float ax = cx + dx * r * 1.04f, ay = cy + dy * r * 1.04f;
        const float bx = cx + dx * (r + len), by = cy + dy * (r + len);
        const float ex = bx + sx * len * 0.35f;
        const float g1 = saturate(grow * 1.6f), g2 = saturate(grow * 1.6f - 0.6f);
        if (len >= 1.0f) {
            thLine(c, ax, ay, lerpf(ax, bx, g1), lerpf(ay, by, g1), hw * 0.8f, main, a * 0.9f);
            if (g2 > 0.0f) thLine(c, bx, by, lerpf(bx, ex, g2), by, hw * 0.8f, main, a * 0.9f);
            thDisc(c, ax, ay, hw * 1.4f + 0.3f, main, a);
        }

        const float px = std::max(3.0f, P.textPx * clampf(sc, 0.6f, 2.0f));
        const float lh = px * 9.0f / 7.0f;
        char l1[32], l2[32], l3[40];
        std::snprintf(l1, sizeof(l1), "%s-%02d", tg.isAuto ? "A" : "T", tg.id % 100);
        if (st.lost > 0.5f)   std::snprintf(l2, sizeof(l2), "SIGNAL LOST");
        else if (L < 0.9f)    std::snprintf(l2, sizeof(l2), "ACQ %02d%%", (int)(st.conf * 100.0f));
        else                  std::snprintf(l2, sizeof(l2), "CONF 0.%02d", (int)(st.conf * 100.0f));
        std::snprintf(l3, sizeof(l3), "X %04d Y %04d",
                      (int)std::lround(std::max(0.0f, cx / std::max(0.01f, P.ds))),
                      (int)std::lround(std::max(0.0f, cy / std::max(0.01f, P.ds))));
        const int rows = P.label == TH_LABEL_ID ? 1 : (P.label == TH_LABEL_ID_CONF ? 2 : 3);
        const float tx = ex + sx * px * 0.6f;
        const float ty = by - lh * 0.5f * (float)rows + (lh - px) * 0.5f;
        const int shown = (int)(saturate((lv - 0.45f) / 0.45f) * 40.0f);
        const bool ra = sx < 0.0f;
        const float ta = a * saturate(grow * 2.0f - 1.0f);
        thText(c, tx, ty, l1, px, st.lost > 0.5f ? P.alert : pale, ta, shown, ra);
        if (rows >= 2) thText(c, tx, ty + lh, l2, px, st.lost > 0.5f ? P.alert : pale, ta, shown - 5, ra);
        if (rows >= 3) thText(c, tx, ty + lh * 2.0f, l3, px, pale, ta * 0.85f, shown - 12, ra);
    }
}

/* ------------------------------------------------------------------ hand */

/*
 * 21 landmarks in the layout hand trackers use: 0 wrist, then four per digit
 * from the base outward (thumb 1-4, index 5-8, middle 9-12, ring 13-16,
 * pinky 17-20). Built in the hand's own frame — d along the palm, l across
 * it, n away from the lens — so curl bends each finger about its own knuckle
 * axis INTO depth, and Palm Pitch tips the whole hand. That is what makes it
 * foreshorten like a hand instead of like a drawing of one.
 */
inline void thBuildHand(const TrackHUDParams& P, int which, const V3& wrist,
                        float unit, V3 out[21]) {
    const float ang = P.palmDir[which] - kPI * 0.5f;
    // Backs of the hands to the lens (the first-person view): hand 1 is the
    // left hand, thumb toward +x; hand 2 mirrors it.
    const float side = which == 0 ? 1.0f : -1.0f;
    const V3 d0(std::cos(ang), std::sin(ang), 0.0f);
    const V3 l(-d0.y * side, d0.x * side, 0.0f);         // toward the thumb
    const V3 n0(0.0f, 0.0f, 1.0f);
    const float pitch = P.palmPitch * (kPI / 180.0f);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const V3 d = d0 * cp + n0 * sp;                      // +pitch tips the fingers away
    const V3 n = n0 * cp - d0 * sp;
    const float S = P.handSize * unit;

    out[0] = wrist;
    // along-palm, across-palm (toward thumb +), segment lengths; as fractions of S
    static const float kBase[5][2] = { {0.10f, 0.13f}, {0.50f, 0.14f}, {0.52f, 0.03f},
                                       {0.49f, -0.08f}, {0.44f, -0.18f} };
    static const float kSeg[5][3] = { {0.17f, 0.13f, 0.11f}, {0.22f, 0.13f, 0.10f},
                                      {0.25f, 0.15f, 0.10f}, {0.23f, 0.14f, 0.10f},
                                      {0.17f, 0.10f, 0.09f} };
    static const float kFan[5] = { 2.6f, 1.0f, 0.25f, -0.45f, -1.15f };
    const uint32_t hs = P.seed * 2654435761u + 7777u + (uint32_t)which * 911u;
    for (int f = 0; f < 5; ++f) {
        const V3 base = wrist + d * (kBase[f][0] * S) + l * (kBase[f][1] * S);
        // fan the finger in the palm plane (about n), thumb far more than the rest
        const float fan = kFan[f] * (0.06f + 0.26f * saturate(P.spread)) + (f == 0 ? 0.35f : 0.0f);
        V3 dir = g3Norm(d * std::cos(fan) + l * std::sin(fan));
        // this finger's knuckle axis; a NEGATIVE turn about it bends toward +n,
        // i.e. the finger curls away from the lens, into the palm
        const V3 axis = g3Norm(g3Cross(n, dir));
        // a living hand is never frozen: a slow breath on the curl
        const float breathe = (vnoise1(P.time * 0.9f, hs + (uint32_t)f * 17u) - 0.5f) * 0.10f;
        const float cu = clampf(P.curl[f] + breathe, -1.0f, 1.0f);
        static const float kBend[3] = { 1.20f, 1.70f, 1.05f };   // radians at full curl
        V3 p = base;
        out[1 + f * 4] = p;
        for (int j = 0; j < 3; ++j) {
            dir = g3Rot(dir, axis, -cu * kBend[j] * (f == 0 ? 0.55f : 1.0f));
            p = p + dir * (kSeg[f][j] * S);
            out[2 + f * 4 + j] = p;
        }
    }
}

inline void thDrawHand(THCtx& c, const TrackHUDParams& P, int which, int slot,
                       int nSlots, int& lockedOut, int& lostOut) {
    const THState st = thState(P, slot, nSlots, 0.93f);
    if (!st.visible) return;
    if (st.lock > 0.9f) ++lockedOut;
    if (st.lost > 0.5f) ++lostOut;
    float wpp = 1.0f;
    const V3 wrist = g3Anchor(P.cam, P.wristX[which], P.wristY[which], P.handDepth, &wpp);
    V3 lm[21];
    thBuildHand(P, which, wrist, wpp, lm);

    const float blink = st.lost > 0.5f ? (fractf(P.time * 6.0f) < 0.5f ? 1.0f : 0.3f) : 1.0f;
    const float a = P.opacity * thFog(P, P.handDepth) * st.appear * blink;
    if (a <= 0.004f) return;
    const THCol main = thMix(P.primary, P.alert, st.lost);
    c.zSum += P.handDepth; ++c.zN;

    float sx[21], sy[21], ss[21]; bool ok[21];
    const uint32_t hs = P.seed * 2654435761u + 5555u + (uint32_t)which * 313u;
    const uint32_t tick = (uint32_t)(int32_t)std::floor(P.time * 24.0f);
    for (int i = 0; i < 21; ++i) {
        const P3 p = g3Project(P.cam, lm[i]);
        ok[i] = p.ok;
        ss[i] = clampf(p.scale * wpp, 0.05f, 12.0f);
        // landmark jitter: independent per joint, like a real per-frame estimate
        const float j = P.jitter * 0.7f * ss[i] + st.wander * P.handSize * 0.03f * ss[i];
        sx[i] = p.x + (hash2(tick, hs + (uint32_t)i * 2u) - 0.5f) * 2.0f * j;
        sy[i] = p.y + (hash2(tick, hs + (uint32_t)i * 2u + 1u) - 0.5f) * 2.0f * j;
    }
    // bones grow out from the wrist as the lock comes in
    const float grow = st.lost > 0.5f ? 1.0f : saturate(st.u * 1.25f);
    auto bone = [&](int i0, int i1, float t0, float t1, float wmul, float amul) {
        if (!ok[i0] || !ok[i1]) return;
        const float g = saturate((grow - t0) / std::max(0.001f, t1 - t0));
        if (g <= 0.0f) return;
        const float hw = std::max(0.35f, P.lineWeight * wmul * 0.25f * (ss[i0] + ss[i1]));
        thLine(c, sx[i0], sy[i0], lerpf(sx[i0], sx[i1], g), lerpf(sy[i0], sy[i1], g), hw, main, a * amul);
    };
    // forearm: one heavy line running back from the wrist
    if (P.forearm > 0.01f && ok[0]) {
        const float fa = P.palmDir[which] - kPI * 0.5f;
        const float fl = P.forearm * P.handSize * wpp;
        const P3 fp = g3Project(P.cam, wrist - V3(std::cos(fa), std::sin(fa), 0.0f) * fl);
        if (fp.ok) {
            const float g = saturate(grow * 2.5f);
            thLine(c, sx[0], sy[0], lerpf(sx[0], fp.x, g), lerpf(sy[0], fp.y, g),
                   std::max(0.35f, P.lineWeight * 2.2f * ss[0] * 0.5f), main, a);
        }
    }
    // Topology as hand trackers draw it: the wrist goes only to the thumb base
    // and to the two outer knuckles; the knuckle line closes the palm; middle
    // and ring fingers hang off that line. Heavy in the palm, hair-thin at the tips.
    bone(0, 1, 0.0f, 0.4f, 2.2f, 1.0f);
    bone(0, 5, 0.0f, 0.4f, 2.2f, 1.0f);
    bone(0, 17, 0.0f, 0.4f, 2.2f, 1.0f);
    bone(5, 9, 0.4f, 0.5f, 2.0f, 1.0f); bone(9, 13, 0.45f, 0.55f, 2.0f, 1.0f); bone(13, 17, 0.5f, 0.6f, 2.0f, 1.0f);
    for (int f = 0; f < 5; ++f) {
        const int b = 1 + f * 4;
        bone(b, b + 1, 0.4f, 0.6f, f == 0 ? 1.8f : 1.2f, 1.0f);
        bone(b + 1, b + 2, 0.6f, 0.8f, 0.9f, 0.9f);
        bone(b + 2, b + 3, 0.8f, 1.0f, 0.7f, 0.8f);
    }
    // joints: pale ring, coloured core, sized by rank and by distance
    static const float kRank[4] = { 0.78f, 0.50f, 0.42f, 0.30f };
    for (int i = 20; i >= 0; --i) {
        if (!ok[i]) continue;
        const int j = i == 0 ? -1 : (i - 1) % 4;
        const float reach = i == 0 ? 0.0f : 0.4f + 0.2f * (float)j;
        const float pop = saturate((grow - reach + 0.10f) / 0.10f);
        if (pop <= 0.0f) continue;
        const float rr = P.jointSize * (i == 0 ? 1.15f : kRank[j]) * ss[i] * (0.5f + 0.5f * pop);
        if (j <= 0) {            // wrist and finger bases: solid pale ring, coloured core
            thDisc(c, sx[i], sy[i], rr, P.secondary, a * pop);
            thDisc(c, sx[i], sy[i], rr * 0.52f, main, a * pop);
        } else if (j == 3) {     // fingertip: a bare dot
            thDisc(c, sx[i], sy[i], std::max(0.9f, rr), P.secondary, a * pop * 0.9f);
        } else {                 // finger joints: hair ring round a small core
            thDisc(c, sx[i], sy[i], rr * 0.45f, main, a * pop);
            thArc(c, sx[i], sy[i], rr, std::max(0.35f, P.lineWeight * 0.35f), 0, 1.0f, 0.0f, P.secondary, a * pop);
        }
    }
}

/* ------------------------------------------------------------- telemetry */

inline void thScrollColumn(THCtx& c, const TrackHUDParams& P, float x, float y,
                           int rows, float px, bool rightAlign, uint32_t salt, float alpha) {
    // A column of counters crawling upward. The row index is floor(t * speed),
    // so the numbers are a pure function of time and scrub exactly.
    const float lh = px * 9.0f / 7.0f;
    const float ph = P.time * P.scroll;
    const float base = std::floor(ph), sub = ph - base;
    for (int r = 0; r <= rows; ++r) {
        const uint32_t k = (uint32_t)(int32_t)base + (uint32_t)r + salt * 977u + P.seed * 131u;
        const int v = (int)(hash1(k) * 999999.0f);
        const int q = (int)(hash1(k + 5u) * 255.0f);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%06d/[%03d]", v, q);
        float fade = 1.0f;
        if (r == 0) fade = 1.0f - sub;
        if (r == rows) fade = sub;
        thText(c, x, y + ((float)r - sub) * lh, buf, px, P.secondary, alpha * fade * 0.8f, 9999, rightAlign);
    }
}

inline void thDrawTelemetry(THCtx& c, const TrackHUDParams& P, int w, int h,
                            int nTargets, int locked, int lost) {
    const float a = P.opacity * 0.85f;
    const float px = std::max(3.0f, P.textPx);
    const float lh = px * 9.0f / 7.0f;
    const float m = P.margin;
    const THCol& pale = P.secondary;
    char buf[64];
    const uint32_t tk = (uint32_t)(int32_t)std::floor(P.time * std::max(0.1f, P.scroll)) + P.seed * 31u;
    const int frame = (int)std::floor(P.time * 24.0f);

    if (P.tele == TH_TELE_CORNERS || P.tele == TH_TELE_BOTH) {
        // Everything sits on the bottom edge and the top is left clean: one
        // bright readout at the left, then counters that get fainter rightward.
        const float by = (float)h - m - px;
        std::snprintf(buf, sizeof(buf), "HRZ +/-: %02d", 60 + (int)(hash1(tk + 3u) * 30.0f));
        thText(c, m, by, buf, px, pale, a);
        for (int k = 0; k < 2; ++k) {
            std::snprintf(buf, sizeof(buf), "%06d[%03d]", (int)(hash1(tk + 20u + (uint32_t)k * 7u) * 999999.0f),
                          (int)(hash1(tk + 21u + (uint32_t)k * 7u) * 255.0f));
            thText(c, (float)w * (k ? 0.69f : 0.31f) - thTextWidth(buf, px) * 0.5f, by, buf, px, pale, a * 0.4f);
        }
        std::snprintf(buf, sizeof(buf), "[X:%03d] [Y:%03d] [Z:%02d]",
                      (int)(hash1(tk + 6u) * 999.0f), (int)(hash1(tk + 7u) * 999.0f),
                      (int)(hash1(tk + 8u) * 99.0f));
        thText(c, (float)w - m, by, buf, px, pale, a * 0.4f, 9999, true);
    }
    if (P.tele == TH_TELE_SIDES || P.tele == TH_TELE_BOTH) {
        std::snprintf(buf, sizeof(buf), "L +/-: %03d", 600 + (int)(hash1(tk + 9u) * 200.0f));
        thText(c, m, (float)h * 0.5f - px * 0.5f, buf, px, pale, a);
        std::snprintf(buf, sizeof(buf), "R +/-: %03d", 700 + (int)(hash1(tk + 10u) * 200.0f));
        thText(c, (float)w - m, (float)h * 0.5f - px * 0.5f, buf, px, pale, a, 9999, true);
    }
    if (P.status) {
        // Split status: label block right-aligned left of centre, state block
        // left-aligned right of centre, two rows of sample marks between them.
        const char* word = lost > 0 ? "SIGNAL LOST" : (locked >= nTargets && nTargets > 0 ? "TRACKING"
                         : (locked > 0 ? "ACQUIRING" : "SEARCHING"));
        const float y = (float)h * 0.72f;
        const float xl = (float)w * 0.37f, xr = (float)w * 0.63f;
        const THCol col = lost > 0 ? P.alert : pale;
        const float bl = (lost > 0 && fractf(P.time * 3.0f) > 0.5f) ? 0.45f : 1.0f;
        thText(c, xl, y, "STATUS:", px, pale, a, 9999, true);
        thText(c, xl, y + lh, "L +/- R +/-", px, pale, a * 0.8f, 9999, true);
        thText(c, xr, y, word, px, col, a * bl);
        std::snprintf(buf, sizeof(buf), "LOCK %02d/%02d", locked, nTargets);
        thText(c, xr, y + lh, buf, px, pale, a * 0.8f);
        const int nx = 9;
        const float gx0 = xl + px * 3.0f, gx1 = xr - px * 3.0f;
        const float arm = std::max(1.2f, px * 0.18f);
        const float mhw = std::max(0.3f, P.lineWeight * 0.35f);
        const int live = (int)std::floor(P.time * 4.0f) % (nx * 2);
        for (int r = 0; r < 2; ++r) {
            for (int i = 0; i < nx; ++i) {
                const float x = lerpf(gx0, gx1, (float)i / (float)(nx - 1));
                const float yy = y + px * 0.5f + (float)r * lh;
                const bool on = (r * nx + i) == live;
                const bool gone = hash1(P.seed * 53u + (uint32_t)(r * nx + i) * 19u) < 0.3f;
                if (gone && !on) continue;
                const THCol& mc = on ? P.primary : pale;
                thLine(c, x - arm, yy - arm, x + arm, yy + arm, mhw, mc, a * (on ? 1.0f : 0.7f));
                thLine(c, x - arm, yy + arm, x + arm, yy - arm, mhw, mc, a * (on ? 1.0f : 0.7f));
            }
        }
    }
}

// Small registration crosses on a regular lattice at a fixed depth.
inline void thDrawMarks(THCtx& c, const TrackHUDParams& P, int w, int h, float z) {
    if (P.markSpacing < 8.0f) return;
    const float sp = P.markSpacing;
    const float a = P.opacity * 0.5f * thFog(P, z);
    const float arm = std::max(1.5f, 3.0f * P.ds * std::max(1.0f, P.lineWeight * 0.66f));
    const float hw = std::max(0.3f, P.lineWeight * 0.35f);
    const int nx = (int)((float)w / sp) + 4, ny = (int)((float)h / sp) + 4;
    const float ox = (float)w * 0.5f - std::floor(nx * 0.5f) * sp;
    const float oy = (float)h * 0.5f - std::floor(ny * 0.5f) * sp;
    bool any = false;
    for (int j = 0; j <= ny; ++j) {
        for (int i = 0; i <= nx; ++i) {
            float wpp = 1.0f;
            const V3 wp = g3Anchor(P.cam, ox + (float)i * sp, oy + (float)j * sp, z, &wpp);
            const P3 p = g3Project(P.cam, wp);
            if (!p.ok || p.x < -8 || p.y < -8 || p.x > w + 8 || p.y > h + 8) continue;
            const float s = clampf(p.scale * wpp, 0.3f, 4.0f);
            // a few lattice points blink out, so it is a sampled field not wallpaper
            const uint32_t k = (uint32_t)(i * 73 + j * 151) + P.seed * 17u;
            const float tw = hash2(k, (uint32_t)(int32_t)std::floor(P.time * 2.0f + hash1(k) * 5.0f)) < 0.12f ? 0.25f : 1.0f;
            thLine(c, p.x - arm * s, p.y - arm * s, p.x + arm * s, p.y + arm * s, hw, P.secondary, a * tw);
            thLine(c, p.x - arm * s, p.y + arm * s, p.x + arm * s, p.y - arm * s, hw, P.secondary, a * tw);
            any = true;
        }
    }
    if (any) { c.zSum += z; ++c.zN; }
}

/* ================================================================ render */

// Count of acquisition slots a given setup uses (targets, then hands).
inline int thSlotCount(const TrackHUDParams& P, int nAuto) {
    const int nm = std::max(0, std::min((int)TH_MAX_MANUAL, P.manualCount));
    const int nh = P.hands == TH_HANDS_TWO ? 2 : (P.hands == TH_HANDS_ONE ? 1 : 0);
    return nm + std::max(0, std::min((int)TH_MAX_AUTO, nAuto)) + nh;
}

/*
 * Fill premultiplied R,G,B,A (already sized w x h and zeroed) with the overlay.
 * `blobs` is whatever thDetect returned for this frame (may be empty).
 * Returns the number of targets currently locked, for guards and the status line.
 */
inline int renderTrackHUD(const TrackHUDParams& P, int w, int h,
                          const std::vector<THBlob>& blobs,
                          Plane& R, Plane& G, Plane& B, Plane& A) {
    if (w <= 0 || h <= 0 || P.opacity <= 0.002f) return 0;

    // ---- gather targets
    std::vector<THTarget> tg;
    const int nm = std::max(0, std::min((int)TH_MAX_MANUAL, P.manualCount));
    const int na = std::min((int)TH_MAX_AUTO, (int)blobs.size());
    for (int i = 0; i < nm; ++i) {
        THTarget t; t.x = P.mx[i]; t.y = P.my[i]; t.z = P.mz[i];
        t.id = i + 1; t.slot = i;
        t.conf = 0.86f + 0.11f * hash1(P.seed * 7919u + (uint32_t)i * 13u);
        tg.push_back(t);
    }
    for (int i = 0; i < na; ++i) {
        THTarget t; t.x = blobs[i].x; t.y = blobs[i].y;
        // spread auto targets across far / mid / near by ID, not by order found,
        // so a blob keeps its layer while it keeps its number
        const int pick = (int)(hash1(P.seed * 104729u + (uint32_t)blobs[i].id * 31u) * 3.0f) - 1;
        t.z = P.autoDepth + (float)pick * P.layerSep * saturate(P.autoLayers);
        t.bw = blobs[i].bw; t.bh = blobs[i].bh;
        t.conf = 0.52f + 0.45f * blobs[i].strength;
        t.id = blobs[i].id; t.isAuto = true; t.slot = nm + i;
        tg.push_back(t);
    }
    const int nh = P.hands == TH_HANDS_TWO ? 2 : (P.hands == TH_HANDS_ONE ? 1 : 0);
    const int nSlots = nm + na + nh;

    // ---- depth-sorted element list (far first)
    struct Elem { float z; int kind; int idx; };   // kind 0 target, 1 hand, 2 marks
    std::vector<Elem> el;
    for (int i = 0; i < (int)tg.size(); ++i) { Elem e = { tg[i].z, 0, i }; el.push_back(e); }
    for (int i = 0; i < nh; ++i) { Elem e = { P.handDepth, 1, i }; el.push_back(e); }
    const float markZ = std::max(0.0f, P.layerSep);
    if (P.markSpacing >= 8.0f) { Elem e = { markZ, 2, 0 }; el.push_back(e); }
    std::stable_sort(el.begin(), el.end(), [](const Elem& p, const Elem& q) { return p.z > q.z; });

    Plane lr, lg, lb, la;
    lr.init(w, h); lg.init(w, h); lb.init(w, h); la.init(w, h);
    THCtx c; c.R = &lr; c.G = &lg; c.B = &lb; c.A = &la; c.w = w; c.h = h;
    c.bcx = P.cam.cx; c.bcy = P.cam.cy;
    c.bk = saturate(P.barrel) * 0.07f;
    c.bInvR2 = 1.0f / std::max(1.0f, (float)w * w * 0.25f + (float)h * h * 0.25f);

    // Merge a finished layer into the accumulation: normalise summed coverage
    // (so crossings of same-coloured lines stay that colour instead of
    // clipping toward yellow), blur by distance from focus, composite over.
    auto mergeLayer = [&](bool allowBlur) {
        if (!c.dirty) return;
        const size_t n = lr.v.size();
        for (size_t k = 0; k < n; ++k) {
            const float av = la.v[k];
            if (av > 1.0f) { const float iv = 1.0f / av; lr.v[k] *= iv; lg.v[k] *= iv; lb.v[k] *= iv; la.v[k] = 1.0f; }
        }
        if (allowBlur && P.dofBlur > 0.01f && c.zN > 0) {
            const float zm = (float)(c.zSum / (double)c.zN);
            const float sig = P.dofBlur * std::fabs(zm - P.focusDepth) / 1000.0f;
            if (sig >= 0.5f) { blurPlane(lr, sig); blurPlane(lg, sig); blurPlane(lb, sig); blurPlane(la, sig); }
        }
        for (size_t k = 0; k < n; ++k) {
            const float av = la.v[k];
            if (av <= 0.0f) continue;
            const float ia = 1.0f - saturate(av);
            R.v[k] = lr.v[k] + R.v[k] * ia; G.v[k] = lg.v[k] + G.v[k] * ia;
            B.v[k] = lb.v[k] + B.v[k] * ia; A.v[k] = saturate(av) + A.v[k] * ia;
        }
        std::fill(lr.v.begin(), lr.v.end(), 0.0f); std::fill(lg.v.begin(), lg.v.end(), 0.0f);
        std::fill(lb.v.begin(), lb.v.end(), 0.0f); std::fill(la.v.begin(), la.v.end(), 0.0f);
        c.dirty = false; c.zSum = 0; c.zN = 0;
    };

    // ---- three depth layers, far -> mid -> near
    int locked = 0, lost = 0;
    const float half = std::max(1.0f, P.layerSep * 0.5f);
    for (int bin = 0; bin < 3; ++bin) {
        for (const Elem& e : el) {
            const int b = e.z > half ? 0 : (e.z < -half ? 2 : 1);
            if (b != bin) continue;
            if (e.kind == 0)      thDrawTarget(c, P, tg[(size_t)e.idx], nSlots, locked, lost);
            else if (e.kind == 1) thDrawHand(c, P, e.idx, nm + na + e.idx, nSlots, locked, lost);
            else                  thDrawMarks(c, P, w, h, markZ);
        }
        if (bin == 1 && P.link && tg.size() > 1) {
            // hair line through the locked targets in ID order, with a short
            // cross-tick at each midpoint
            float lx = 0, ly = 0, ll = 0; bool have = false;
            const float lhw = std::max(0.3f, P.lineWeight * 0.4f);
            for (size_t i = 0; i < tg.size(); ++i) {
                const THState ls = thState(P, tg[i].slot, nSlots, tg[i].conf);
                float wpp = 1.0f;
                const P3 lp = g3Project(P.cam, g3Anchor(P.cam, tg[i].x, tg[i].y, tg[i].z, &wpp));
                if (!ls.visible || !lp.ok) { have = false; continue; }
                if (have) {
                    const float la2 = P.opacity * 0.85f * std::min(ll, ls.lock);
                    thLine(c, lx, ly, lp.x, lp.y, lhw, P.secondary, la2);
                    const float mx2 = (lx + lp.x) * 0.5f, my2 = (ly + lp.y) * 0.5f;
                    const float dl = std::max(1.0f, std::sqrt((lp.x - lx) * (lp.x - lx) + (lp.y - ly) * (lp.y - ly)));
                    const float nx2 = -(lp.y - ly) / dl * 5.0f * P.ds, ny2 = (lp.x - lx) / dl * 5.0f * P.ds;
                    thLine(c, mx2 - nx2, my2 - ny2, mx2 + nx2, my2 + ny2, lhw * 1.5f, P.primary, la2);
                }
                lx = lp.x; ly = lp.y; ll = ls.lock; have = true;
            }
        }
        mergeLayer(true);
    }

    // ---- frame-fixed furniture: on the glass, never blurred or fogged
    if (P.tele != TH_TELE_OFF || P.status) {
        thDrawTelemetry(c, P, w, h, nSlots, locked, lost);
        mergeLayer(false);
    }

    // ---- a slight glow: light added on top, the line itself is untouched
    if (P.glow > 0.01f) {
        g3Bloom(R, G, B, A, std::max(1.2f, P.lineWeight * 2.2f + 1.0f * P.ds), P.glow * 0.8f);
    }

    // ---- chromatic edge: red and blue slide apart toward the corners, green
    // stays put, so the centre of frame keeps its edge
    if (P.chroma > 0.05f) {
        const Plane r0 = R, b0 = B, a0 = A;
        const float k = P.chroma * c.bInvR2 / std::sqrt(1.0f / c.bInvR2);   // px at the corner
        const float ccx = P.cam.cx, ccy = P.cam.cy;
        auto samp = [&](const Plane& pl, float x, float y) -> float {
            if (x < 0.0f || y < 0.0f || x > (float)(w - 1) || y > (float)(h - 1)) return 0.0f;
            const int x0 = (int)x, y0 = (int)y;
            const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
            const float fx = x - x0, fy = y - y0;
            return lerpf(lerpf(pl.v[(size_t)y0 * w + x0], pl.v[(size_t)y0 * w + x1], fx),
                         lerpf(pl.v[(size_t)y1 * w + x0], pl.v[(size_t)y1 * w + x1], fx), fy);
        };
#pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const float dx = (float)x - ccx, dy = (float)y - ccy;
                const float s = k * (dx * dx + dy * dy);
                const size_t i = (size_t)y * w + x;
                const float xr = (float)x - dx * s, yr = (float)y - dy * s;
                const float xb = (float)x + dx * s, yb = (float)y + dy * s;
                R.v[i] = samp(r0, xr, yr);
                B.v[i] = samp(b0, xb, yb);
                A.v[i] = std::max(a0.v[i], std::max(samp(a0, xr, yr), samp(a0, xb, yb)));
            }
        }
    }
    return locked;
}

} // namespace ztfx

#endif // ZTFX_TRACKHUD_H
