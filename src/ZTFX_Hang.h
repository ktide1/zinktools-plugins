/*
 * ZTFX_Hang.h -- the renderer behind ZT Hang.
 *
 * A drawing strung between two pinned ends. Put the effect on a chain, rope,
 * necklace, power line, string of flags or banner drawn out straight, and it
 * hangs: it sags under its own length, swings when either end or the whole
 * layer moves, and settles.
 *
 * WHY IT IS NOT ZT PHYSICS. Physics chains have one fixed root and a free tip.
 * This one is held at BOTH ends, which is a different solve (the length between
 * two moving pins is what makes the sag) and a different skin (the artwork is
 * laid along the whole curve, not hinged from one end).
 *
 * HOW IT IS BUILT
 *   - THE ART AXIS is found from the drawing: the long direction of its alpha,
 *     end to end. That line is what gets bent.
 *   - THE ROPE is a chain of nodes with a fixed total length, held at both pins,
 *     with gravity, drag, an optional wind and an optional stiffness. It is
 *     re-run from rest over a window of past frames reading where the pins
 *     really were, so nothing is stored and any frame renders alone.
 *   - THE SKIN lays the artwork along the rope: every output pixel finds the
 *     nearest point on the curve, and reads the drawing at the same distance
 *     along and the same distance off the axis.
 *
 * Shared with tests/hang_preview.cpp.
 */

#pragma once

#include "ZTFX_Common.h"
#include "ZTFX_Xf2.h"

namespace ztfx {
namespace hang {

struct V2 { float x = 0, y = 0; };

struct Params {
    float slack     = 0.10f;   // extra length over the straight drawing
    float gravity   = 1.0f;
    float drag      = 0.35f;   // 0 = swings for ever, 1 = hangs dead
    float stiffness = 0.0f;    // 0 = chain, 1 = springy rod
    float wind      = 0.0f;
    float windSpeed = 1.0f;
    float plumb     = 0.0f;    // 0 = art stays square to the rope (chain), 1 = art hangs straight down (flags)
    int   direction = 1;       // 1 auto, 2 across, 3 up-down
    int   nodes     = 32;
    uint32_t seed   = 1u;
};

// The drawing's axis, in source pixels.
struct Art {
    bool  ok = false;
    float ax = 0, ay = 0, bx = 0, by = 0;   // the two ends
    float halfW = 0;                        // furthest paint from the axis
    float length() const { return std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay)); }
};

inline Art findArt(const Img& src, int direction) {
    Art a;
    int x0 = src.w, x1 = -1, y0 = src.h, y1 = -1;
    for (int y = 0; y < src.h; ++y) {
        const PF_Pixel* sp = src.row(y);
        for (int x = 0; x < src.w; ++x) if (sp[x].alpha > 16) {
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    }
    if (x1 < x0 || y1 < y0) return a;
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    const bool across = direction == 2 || (direction != 3 && bw >= bh);
    // each end sits at the middle of the paint in the first / last slice
    auto centre = [&](bool first) {
        double sum = 0, wsum = 0;
        if (across) {
            const int span = std::max(1, bw * 6 / 100);
            const int xa = first ? x0 : x1 - span + 1, xb = first ? x0 + span - 1 : x1;
            for (int y = y0; y <= y1; ++y) { const PF_Pixel* sp = src.row(y);
                for (int x = xa; x <= xb; ++x) { sum += (double)y * sp[x].alpha; wsum += sp[x].alpha; } }
            return wsum > 0 ? (float)(sum / wsum) : 0.5f * (y0 + y1);
        }
        const int span = std::max(1, bh * 6 / 100);
        const int ya = first ? y0 : y1 - span + 1, yb = first ? y0 + span - 1 : y1;
        for (int y = ya; y <= yb; ++y) { const PF_Pixel* sp = src.row(y);
            for (int x = x0; x <= x1; ++x) { sum += (double)x * sp[x].alpha; wsum += sp[x].alpha; } }
        return wsum > 0 ? (float)(sum / wsum) : 0.5f * (x0 + x1);
    };
    if (across) { a.ax = (float)x0; a.ay = centre(true); a.bx = (float)x1 + 1.0f; a.by = centre(false); }
    else        { a.ax = centre(true); a.ay = (float)y0; a.bx = centre(false); a.by = (float)y1 + 1.0f; }
    const float L = a.length();
    if (L < 4.0f) return a;
    const float ux = (a.bx - a.ax) / L, uy = (a.by - a.ay) / L;
    float hw = 0;
    for (int y = y0; y <= y1; ++y) { const PF_Pixel* sp = src.row(y);
        for (int x = x0; x <= x1; ++x) if (sp[x].alpha > 16) {
            const float d = std::fabs((x + 0.5f - a.ax) * -uy + (y + 0.5f - a.ay) * ux);
            if (d > hw) hw = d;
        } }
    a.halfW = hw + 1.5f;
    a.ok = true;
    return a;
}

// ------------------------------------------------------------- the rope ----
// A, B: where the two pins were at each past frame, oldest first, last = now,
// in whatever space gravity points straight down in (world). restLen is the
// rope's full length in that space. Returns the nodes, first at A, last at B.
//
// The rope is solved in THREE dimensions and seen from the front. A rope held
// at both ends cannot swing sideways in the picture plane, it can only skew;
// what the eye reads as a hanging line swinging is the belly coming toward and
// away from the camera, which shows up as the sag getting shallower and deeper.
// So wind blows mostly along depth, and only x and y are handed back.
inline void simulate(const std::vector<V2>& A, const std::vector<V2>& B, float dt, float restLen,
                     const Params& P, double tNow, std::vector<V2>& nodes) {
    const int N = std::max(4, std::min(96, P.nodes));
    nodes.assign((size_t)N, V2());
    const int n = (int)std::min(A.size(), B.size());
    if (n < 1 || restLen <= 0.0f) return;
    const float seg = restLen / (N - 1);
    const float G = 27.0f * restLen * std::max(0.0f, P.gravity);
    std::vector<float> px((size_t)N), py((size_t)N), pz((size_t)N, 0.0f), qx((size_t)N), qy((size_t)N), qz((size_t)N, 0.0f);

    auto constrain = [&](const V2& a, const V2& b, int iters) {
        const float abx = b.x - a.x, aby = b.y - a.y;
        const float ab = std::sqrt(abx * abx + aby * aby);
        if (ab >= restLen * 0.9995f) {
            // taut (or stretched): the only shape is the straight line
            for (int i = 0; i < N; ++i) { const float u = (float)i / (N - 1); px[i] = a.x + abx * u; py[i] = a.y + aby * u; pz[i] = 0.0f; }
            return;
        }
        for (int it = 0; it < iters; ++it) {
            px[0] = a.x; py[0] = a.y; pz[0] = 0; px[N - 1] = b.x; py[N - 1] = b.y; pz[N - 1] = 0;
            for (int j = 0; j < N - 1; ++j) {
                const int i = (it & 1) ? (N - 2 - j) : j;        // sweep both ways in turn
                const float dx = px[i + 1] - px[i], dy = py[i + 1] - py[i], dz = pz[i + 1] - pz[i];
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (d < 1e-6f) continue;
                const float e = (d - seg) / d;
                const float wp = i == 0 ? 0.0f : 0.5f, wq = i == N - 2 ? 0.0f : 0.5f;
                const float ws = wp + wq;
                if (ws <= 0.0f) continue;
                px[i] += dx * e * wp / ws; py[i] += dy * e * wp / ws; pz[i] += dz * e * wp / ws;
                px[i + 1] -= dx * e * wq / ws; py[i + 1] -= dy * e * wq / ws; pz[i + 1] -= dz * e * wq / ws;
            }
            if (P.stiffness > 0.0f) {
                // resist folding: neighbours-but-one want to stay two segments apart
                const float want = 2.0f * seg;
                for (int i = 0; i < N - 2; ++i) {
                    const float dx = px[i + 2] - px[i], dy = py[i + 2] - py[i], dz = pz[i + 2] - pz[i];
                    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (d < 1e-6f || d >= want) continue;
                    const float e = (d - want) / d * 0.5f * P.stiffness;
                    if (i != 0)     { px[i] += dx * e; py[i] += dy * e; pz[i] += dz * e; }
                    if (i != N - 3) { px[i + 2] -= dx * e; py[i + 2] -= dy * e; pz[i + 2] -= dz * e; }
                }
            }
            // No node may be further from a pin than the rope between them. This
            // is what stops the rope stretching: a nearly taut rope is very
            // sensitive, and 1.5% of stretch on one shows up as a deep sag.
            for (int i = 1; i < N - 1; ++i) {
                for (int e = 0; e < 2; ++e) {
                    const V2& pin = e ? b : a;
                    const float lim = seg * (float)(e ? (N - 1 - i) : i);
                    const float dx = px[i] - pin.x, dy = py[i] - pin.y, dz = pz[i];
                    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (d > lim && d > 1e-6f) { px[i] = pin.x + dx * lim / d; py[i] = pin.y + dy * lim / d; pz[i] = dz * lim / d; }
                }
            }
            px[0] = a.x; py[0] = a.y; pz[0] = 0; px[N - 1] = b.x; py[N - 1] = b.y; pz[N - 1] = 0;
        }
    };

    // start from the shape it would hang in: straight if taut, a sag if not
    {
        const V2 a = A[0], b = B[0];
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        const float sag = restLen > d ? std::sqrt(3.0f * d * (restLen - d) / 8.0f + (d < 1.0f ? restLen * restLen * 0.2f : 0.0f)) : 0.0f;
        for (int i = 0; i < N; ++i) {
            const float u = (float)i / (N - 1);
            px[i] = a.x + dx * u;
            py[i] = a.y + dy * u + sag * 4.0f * u * (1.0f - u);
        }
        // let it find its real resting curve with heavy drag
        const float h = 1.0f / 120.0f;
        qx = px; qy = py;
        for (int s = 0; s < 240; ++s) {
            for (int i = 1; i < N - 1; ++i) {
                const float vx = (px[i] - qx[i]) * 0.90f, vy = (py[i] - qy[i]) * 0.90f;
                qx[i] = px[i]; qy[i] = py[i];
                px[i] += vx; py[i] += vy + G * h * h;
            }
            constrain(a, b, 20);
        }
        qx = px; qy = py; qz = pz;
    }

    const int sub = 8;
    const float h = dt / sub;
    const float keep = std::exp(-lerpf(0.3f, 9.0f, saturate(P.drag)) * h);
    for (int k = 1; k < n; ++k) {
        for (int s = 0; s < sub; ++s) {
            const float f = (float)(s + 1) / sub;
            V2 a, b;
            a.x = lerpf(A[(size_t)k - 1].x, A[(size_t)k].x, f); a.y = lerpf(A[(size_t)k - 1].y, A[(size_t)k].y, f);
            b.x = lerpf(B[(size_t)k - 1].x, B[(size_t)k].x, f); b.y = lerpf(B[(size_t)k - 1].y, B[(size_t)k].y, f);
            const double ts = tNow - (double)(n - 1 - k) * dt - (double)(sub - 1 - s) * h;
            for (int i = 1; i < N - 1; ++i) {
                const float vx = (px[i] - qx[i]) * keep, vy = (py[i] - qy[i]) * keep, vz = (pz[i] - qz[i]) * keep;
                qx[i] = px[i]; qy[i] = py[i]; qz[i] = pz[i];
                float ax = 0.0f, az = 0.0f;
                if (P.wind != 0.0f) {
                    const float tw = (float)ts * P.windSpeed;
                    // gusts: mostly along depth, a little along the rope's own plane
                    az = P.wind * G * 2.2f * (vnoise1(tw * 0.9f + i * 0.05f, P.seed) - 0.5f
                                             + 0.5f * (vnoise1(tw * 2.7f + i * 0.13f, P.seed + 11u) - 0.5f));
                    ax = P.wind * G * 0.5f * (vnoise1(tw * 1.3f + i * 0.09f, P.seed + 5u) - 0.5f);
                }
                px[i] += vx + ax * h * h;
                py[i] += vy + G * h * h;
                pz[i] += vz + az * h * h;
            }
            qx[0] = px[0]; qy[0] = py[0]; qx[N - 1] = px[N - 1]; qy[N - 1] = py[N - 1];
            constrain(a, b, 28);
        }
    }
    for (int i = 0; i < N; ++i) { nodes[(size_t)i].x = px[i]; nodes[(size_t)i].y = py[i]; }
}

inline float chainLength(const std::vector<V2>& n) {
    float L = 0;
    for (size_t i = 1; i < n.size(); ++i)
        L += std::sqrt((n[i].x - n[i - 1].x) * (n[i].x - n[i - 1].x) + (n[i].y - n[i - 1].y) * (n[i].y - n[i - 1].y));
    return L;
}

// ------------------------------------------------------------- the skin ----
// Premultiplied bilinear read; outside the source is clear.
inline void samplePremult(const Img& img, float x, float y, float out[4]) {
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    x -= 0.5f; y -= 0.5f;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    const float fx = x - x0, fy = y - y0;
    for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
        const int xx = x0 + i, yy = y0 + j;
        if (xx < 0 || yy < 0 || xx >= img.w || yy >= img.h) continue;
        const PF_Pixel* p = img.px(xx, yy);
        const float w = (i ? fx : 1.0f - fx) * (j ? fy : 1.0f - fy);
        const float a = p->alpha / 255.0f * w;
        out[0] += a; out[1] += p->red / 255.0f * a; out[2] += p->green / 255.0f * a; out[3] += p->blue / 255.0f * a;
    }
}

// nodes: the rope in DST pixels. art: the axis in SRC pixels. Writes every dst pixel.
// (downX, downY): which way is down in dst pixels, for Plumb.
inline void render(const Img& src, Img& dst, const Art& art, const std::vector<V2>& nodes,
                   float plumb = 0.0f, float downX = 0.0f, float downY = 1.0f) {
    const int W = dst.w, H = dst.h;
    for (int y = 0; y < H; ++y) {
        PF_Pixel* dp = dst.row(y);
        for (int x = 0; x < W; ++x) { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; }
    }
    const int N = (int)nodes.size();
    if (!art.ok || N < 2) return;

    // a smooth curve through the nodes (Catmull-Rom), with how far along the
    // drawing each point sits
    const int UP = 4;
    std::vector<V2> c; std::vector<float> u;
    for (int i = 0; i < N - 1; ++i) {
        const V2& p0 = nodes[(size_t)std::max(0, i - 1)];
        const V2& p1 = nodes[(size_t)i];
        const V2& p2 = nodes[(size_t)i + 1];
        const V2& p3 = nodes[(size_t)std::min(N - 1, i + 2)];
        for (int s = 0; s < UP; ++s) {
            const float t = (float)s / UP, t2 = t * t, t3 = t2 * t;
            V2 q;
            q.x = 0.5f * ((2 * p1.x) + (-p0.x + p2.x) * t + (2 * p0.x - 5 * p1.x + 4 * p2.x - p3.x) * t2 + (-p0.x + 3 * p1.x - 3 * p2.x + p3.x) * t3);
            q.y = 0.5f * ((2 * p1.y) + (-p0.y + p2.y) * t + (2 * p0.y - 5 * p1.y + 4 * p2.y - p3.y) * t2 + (-p0.y + 3 * p1.y - 3 * p2.y + p3.y) * t3);
            c.push_back(q); u.push_back(((float)i + t) / (N - 1));
        }
    }
    c.push_back(nodes[(size_t)N - 1]); u.push_back(1.0f);

    const float La = art.length();
    const float ux = (art.bx - art.ax) / La, uy = (art.by - art.ay) / La;   // along the drawing
    const float vx = -uy, vy = ux;                                          // off the axis
    const float hw = art.halfW;
    // "nearest so far" is only kept over the rope's own bounding box: the output
    // buffer is mostly empty room for the rope to swing into
    int bx0 = W, by0 = H, bx1 = -1, by1 = -1;
    for (const V2& q : c) {
        bx0 = std::min(bx0, (int)std::floor(q.x - hw - 2)); bx1 = std::max(bx1, (int)std::ceil(q.x + hw + 2));
        by0 = std::min(by0, (int)std::floor(q.y - hw - 2)); by1 = std::max(by1, (int)std::ceil(q.y + hw + 2));
    }
    bx0 = std::max(0, bx0); by0 = std::max(0, by0); bx1 = std::min(W - 1, bx1); by1 = std::min(H - 1, by1);
    if (bx1 < bx0 || by1 < by0) return;
    Plane best; best.init(bx1 - bx0 + 1, by1 - by0 + 1);
    for (float& b : best.v) b = 1e9f;

    const int M = (int)c.size() - 1;
    { const float l = std::sqrt(downX * downX + downY * downY); if (l > 1e-6f) { downX /= l; downY /= l; } else { downX = 0; downY = 1; } }
    plumb = saturate(plumb);
    // the planes through each pin, square to the rope there: nothing is drawn behind them
    V2 e0, e1;
    { float dx = c[1].x - c[0].x, dy = c[1].y - c[0].y; float l = std::sqrt(dx * dx + dy * dy); if (l < 1e-6f) l = 1; e0.x = dx / l; e0.y = dy / l;
      dx = c[(size_t)M].x - c[(size_t)M - 1].x; dy = c[(size_t)M].y - c[(size_t)M - 1].y; l = std::sqrt(dx * dx + dy * dy); if (l < 1e-6f) l = 1; e1.x = dx / l; e1.y = dy / l; }
    for (int i = 0; i < M; ++i) {
        const V2 p = c[(size_t)i], q = c[(size_t)i + 1];
        const float dx = q.x - p.x, dy = q.y - p.y;
        const float l2 = dx * dx + dy * dy;
        if (l2 < 1e-8f) continue;
        const float len = std::sqrt(l2), inv = 1.0f / l2;
        const float nx = -dy / len, ny = dx / len;
        int minx = std::max(0, (int)std::floor(std::min(p.x, q.x) - hw - 1)), maxx = std::min(W - 1, (int)std::ceil(std::max(p.x, q.x) + hw + 1));
        int miny = std::max(0, (int)std::floor(std::min(p.y, q.y) - hw - 1)), maxy = std::min(H - 1, (int)std::ceil(std::max(p.y, q.y) + hw + 1));
        for (int y = miny; y <= maxy; ++y) {
            float* br = best.row(y - by0) - bx0;
            PF_Pixel* dp = dst.row(y);
            for (int x = minx; x <= maxx; ++x) {
                const float rx = x + 0.5f - p.x, ry = y + 0.5f - p.y;
                float t, side, dist;
                if (plumb > 0.001f) {
                    // the art's off-axis direction leans from square-to-the-rope toward straight down
                    const float sgn = (nx * downX + ny * downY) >= 0.0f ? 1.0f : -1.0f;
                    float wx = lerpf(nx, downX * sgn, plumb), wy = lerpf(ny, downY * sgn, plumb);
                    const float wl = std::sqrt(wx * wx + wy * wy);
                    if (wl < 1e-4f) continue;
                    wx /= wl; wy /= wl;
                    const float det = dx * wy - dy * wx;
                    if (std::fabs(det) < 1e-5f) continue;
                    t = (rx * wy - ry * wx) / det;
                    side = (dx * ry - dy * rx) / det;
                    if (t < -0.02f || t > 1.02f) continue;
                    dist = std::fabs(side);
                } else {
                    t = (rx * dx + ry * dy) * inv;
                    // nothing is drawn behind either pin
                    const float b0 = (x + 0.5f - c[0].x) * e0.x + (y + 0.5f - c[0].y) * e0.y;
                    const float b1 = (x + 0.5f - c[(size_t)M].x) * e1.x + (y + 0.5f - c[(size_t)M].y) * e1.y;
                    if ((b0 < 0.0f && i < M / 2) || (b1 > 0.0f && i >= M / 2)) continue;
                    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
                    const float ex = rx - dx * t, ey = ry - dy * t;
                    dist = std::sqrt(ex * ex + ey * ey);
                    side = (ex * nx + ey * ny) < 0.0f ? -dist : dist;
                }
                if (dist > hw || dist >= br[x]) continue;
                const float along = lerpf(u[(size_t)i], u[(size_t)i + 1], t) * La;
                float s4[4];
                samplePremult(src, art.ax + ux * along + vx * side, art.ay + uy * along + vy * side, s4);
                br[x] = dist;
                if (s4[0] <= 1e-4f) { dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0; continue; }
                dp[x].alpha = to8(s4[0]);
                dp[x].red = to8(s4[1] / s4[0]); dp[x].green = to8(s4[2] / s4[0]); dp[x].blue = to8(s4[3] / s4[0]);
            }
        }
    }
}

} // namespace hang
} // namespace ztfx
