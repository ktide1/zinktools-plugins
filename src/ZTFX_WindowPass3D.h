/*
 * ZTFX_WindowPass3D.h — a travelling wall whose openings are depth portals.
 *
 * From the anime-in-3D edit: a truck drags a long pale concrete slab across the
 * frame, and through each rounded opening a DIFFERENT clip is visible, set back
 * inside the slab so it slides against the window frame as the slab passes.
 * Later a train car does the same job with doors.
 *
 * ZT Panel Bars slides flat bars with footage in the gaps (no depth at all);
 * ZT Facade Run 3D textures a static building front; ZT Wall Plane is an opaque
 * wall object. None is a MOVING wall with real thickness whose holes look into
 * footage placed BEHIND it — which is the whole effect.
 *
 * HOW IT IS DRAWN — per-pixel rays, not quads.
 *
 *   Every pixel fires the comp camera's ray at the slab, which is a box in comp
 *   space: front face n = 0, back face n = Thickness, in a slab frame (s along
 *   the travel axis, v down, n into the wall). Rays are exact, so a slab that
 *   runs past both edges of frame needs no subdivision and there is no
 *   screen-space UV interpolation to go wrong (ZTFX_Geo3D's g3Tri warns about
 *   precisely that case).
 *
 *     hit the front face outside an opening  -> surface shader (concrete etc.)
 *     hit it inside an opening               -> keep going through the tunnel:
 *         leaves the rounded outline before n = Thickness -> it struck the
 *             REVEAL, the cut edge of the wall. Found by bisection on the
 *             rounded-rect distance, shaded with the outline's own normal.
 *         crosses the glass plane              -> mullions, tint, reflection
 *         reaches the back face still inside   -> carry on to the interior
 *             plane at Interior Depth and sample the footage THERE.
 *
 *   That last intersection is the parallax. Nothing is faked with an offset:
 *   the same ray that found the window frame finds the footage, so the footage
 *   moves against the frame by exactly the amount geometry says (this is the
 *   "interior mapping" idea — intersect the view ray with the room behind the
 *   window — done on the CPU with a real camera). Room Box mode goes the whole
 *   way and intersects floor, ceiling and side walls too.
 *
 *   Light is one direction. The reveal face turned toward it is bright, the
 *   one turned away is in shade, and the SAME direction is traced back from
 *   the footage plane through the opening, so the wall drops a window-shaped
 *   shadow onto the footage that shifts with the light.
 *
 * LAYERS IN DEPTH: far skyline cards (two rows, world-fixed), the slab with its
 * ground contact shadow, and near posts that wipe the lens. Far and near are
 * evaluated analytically with soft edges, so their depth-of-field and motion
 * blur cost nothing; the slab layer gets a real directional blur along its
 * projected travel axis.
 *
 * Units: every length in the params struct is in full-resolution comp pixels.
 * `ds` (the render downsample) is folded into the slab's world scale once, so
 * texture constants never need to know about it.
 */
#ifndef ZTFX_WINDOWPASS3D_H
#define ZTFX_WINDOWPASS3D_H

#include "ZTFX_Geo3D.h"

namespace ztfx {

enum { WP_PLAY_AUTO = 1, WP_PLAY_PROGRESS, WP_PLAY_LOOP };
enum { WP_STYLE_SLAB = 1, WP_STYLE_TRAIN, WP_STYLE_FILM, WP_STYLE_BILLBOARD };
enum { WP_INT_CARD = 1, WP_INT_ROOM, WP_INT_PLATE };
enum { WP_ASSIGN_CYCLE = 1, WP_ASSIGN_LAYERS, WP_ASSIGN_INPUT, WP_ASSIGN_SHUFFLE };
enum { WP_MAT_CONCRETE = 1, WP_MAT_METAL, WP_MAT_PLAIN };
enum { WP_FAST_NONE = 1, WP_FAST_RIVETS, WP_FAST_BOLTS };
struct WpCol { float r = 0, g = 0, b = 0; };

struct WindowPassParams {
    CamAE cam;
    float ds = 1.0f;                 // render downsample (buffer px per comp px)
    float time = 0.0f;               // seconds
    float frameDur = 1.0f / 24.0f;   // seconds per frame, for the shutter
    uint32_t seed = 1;
    // ---- travel
    int   playMode = WP_PLAY_AUTO;
    float progress = 0.5f;           // 0..1, Progress mode
    float speed = 420.0f;            // comp px / second along the slab axis
    float travelDist = 6000.0f;      // what Progress 0..100 (and one Loop) covers
    float startOffset = 0.0f;
    float shutter = 0.5f;            // fraction of the frame the shutter is open
    // ---- slab (buffer px for cx/cy, comp px for the rest)
    int   style = WP_STYLE_SLAB;
    float cx = 960, cy = 540;        // anchor on screen, BUFFER pixels
    float depth = 0.0f;              // comp px behind the layer plane
    float length = 4600.0f;
    float height = 760.0f;
    float thickness = 36.0f;
    float heading = 0.0f;            // degrees about the vertical axis
    bool  endless = false;
    // ---- windows
    int   count = 6;
    float pitch = 720.0f;
    float winW = 370.0f, winH = 205.0f;
    float vPlace = 0.5f;             // 0 top .. 1 bottom
    float corner = 0.14f;            // fraction of the short half-side
    float alternate = 0.0f;          // odd windows shrink by this fraction
    // ---- interior / footage
    int   interiorMode = WP_INT_CARD;
    float interiorDepth = 160.0f;    // behind the wall's back face
    float footageScale = 1.45f;      // card size relative to its window
    int   assign = WP_ASSIGN_CYCLE;
    const Img* src[5] = { nullptr, nullptr, nullptr, nullptr, nullptr }; // input, layers 1-4
    float pan = 0.5f;                // per-window crop offset inside the source
    WpCol interiorCol;
    float footageShadow = 0.45f;
    // ---- reveal & trim
    WpCol revealCol;
    float revealAO = 0.6f;
    float frameW = 0.0f;
    WpCol frameCol;
    int   mullions = 0;
    float mullionW = 10.0f;
    // ---- glass
    bool  glass = false;
    WpCol glassTint;
    float reflection = 0.5f;
    // ---- surface
    int   material = WP_MAT_CONCRETE;
    WpCol surfaceCol;
    float texture = 0.7f;
    float seamSpacing = 250.0f;
    float seamDepth = 0.6f;
    int   fasteners = WP_FAST_NONE;
    float grime = 0.5f;
    WpCol grimeCol;
    float edgeWear = 0.35f;
    float capRail = 46.0f;
    // ---- style details
    int   doorEvery = 3;
    float doorsOpen = 0.0f;
    float detail = 1.0f;
    // ---- light
    float lightAngle = 115.0f;       // 0 = from the right, 90 = from above
    float lightElev = 48.0f;         // 0 = raking along the wall, 90 = head-on
    float lightInt = 1.0f;
    float ambient = 0.42f;
    float passingShade = 0.3f;
    float groundShadow = 0.5f;
    float groundDrop = 120.0f;
    // ---- depth layers
    float skyOpacity = 0.0f;
    float skyDist = 3800.0f;
    float skyHeight = 520.0f;
    WpCol skyCol;
    float postOpacity = 0.0f;
    float postDist = 900.0f;
    float postSpacing = 620.0f;
    float postWidth = 34.0f;
    WpCol postCol;
    bool  braces = true;
    float layerDrift = 1.0f;
    // ---- atmosphere
    float fog = 0.25f;
    WpCol fogCol;
    float dof = 0.35f;
    float focus = 0.0f;
};

/* ------------------------------------------------------------- travel */

// Offset of the slab along its own axis, comp px. Closed-form in time.
inline float wpTravelOffset(const WindowPassParams& P) {
    const float dist = std::max(1.0f, P.travelDist);
    switch (P.playMode) {
        case WP_PLAY_PROGRESS:
            return P.startOffset + (saturate(P.progress) - 0.5f) * dist;
        case WP_PLAY_LOOP:
            return P.startOffset + (fractf(P.speed * P.time / dist) - 0.5f) * dist;
        default:
            return P.startOffset + P.speed * P.time;
    }
}

/* ------------------------------------------------------------ context */

struct WpRay { float ou, ov, on, du, dv, dn; };   // slab-local, comp px

struct WpHit {
    float r = 0, g = 0, b = 0, a = 0;   // premultiplied
    int   id = 0;                       // what was hit, for edge anti-aliasing
};

enum { WP_KIND_WINDOW = 0, WP_KIND_LEAF, WP_KIND_GAP, WP_KIND_HOLE };
struct WpOpen {
    float cs = 0, cv = 0, hw = 1, hh = 1, r = 0;     // the hole in the wall
    float ccs = 0, ccv = 0, chw = 1, chh = 1;        // the footage card behind it
    int   kind = WP_KIND_WINDOW;
    int   slot = 0;
    int   part = 0;
};

struct WpCtx {
    const WindowPassParams* P = nullptr;
    V3    O, U, V, N;            // slab frame in world (buffer px)
    float k = 1.0f;              // world units per comp px on the slab
    float travel = 0.0f;
    float T = 36.0f, H = 760.0f, D = 196.0f;
    float s0 = -2300.0f, s1 = 2300.0f;
    float sFirst = 0.0f;
    float winCv = 0.0f;
    float railH = 0.0f;
    bool  flip = false;          // camera is behind the wall
    float Lu = 0, Lv = -0.7f, Ln = -0.7f;   // unit vector TOWARD the light, local
    // ray basis: local ray dir = A + B*sx + C*sy
    float oU = 0, oV = 0, oN = 0;
    float aU = 0, aV = 0, aN = 0, bU = 0, bV = 0, bN = 0, cU = 0, cV = 0, cN = 0;
    int   avail[5] = { 0, 0, 0, 0, 0 };
    int   nAvail = 0;
    float fogStart = 0.0f, fogInv = 0.0f;
    uint32_t seed = 1;
    // door geometry (Train Car)
    float doorW = 0, doorH = 0, doorCv = 0;
    // extras
    float roofH = 0, underH = 0;
};

inline int wpPosMod(int a, int m) { const int r = a % m; return r < 0 ? r + m : r; }

inline void wpBuildCtx(const WindowPassParams& P, WpCtx& c) {
    c.P = &P;
    c.seed = P.seed * 7919u + 13u;
    float kA = 1.0f;
    c.O = g3Anchor(P.cam, P.cx, P.cy, P.depth * P.ds, &kA);
    c.k = std::max(1e-4f, kA * P.ds);
    const float hd = P.heading * kPI / 180.0f;
    c.U = V3(std::cos(hd), 0.0f, std::sin(hd));
    c.V = V3(0.0f, 1.0f, 0.0f);
    c.N = V3(-std::sin(hd), 0.0f, std::cos(hd));
    c.travel = wpTravelOffset(P);
    c.T = std::max(1.0f, P.thickness);
    c.H = std::max(8.0f, P.height);
    c.D = c.T + std::max(0.0f, P.interiorDepth);
    c.s0 = -0.5f * std::max(8.0f, P.length);
    c.s1 = -c.s0;
    const int cnt = std::max(1, P.count);
    c.sFirst = -0.5f * (float)(cnt - 1) * P.pitch;
    c.railH = clampf(P.capRail, 0.0f, c.H * 0.3f);
    c.winCv = (saturate(P.vPlace) - 0.5f) * std::max(0.0f, c.H - P.winH - 2.0f * c.railH);
    const float az = P.lightAngle * kPI / 180.0f;
    const float el = clampf(P.lightElev, 3.0f, 90.0f) * kPI / 180.0f;
    c.Lu = std::cos(el) * std::cos(az);
    c.Lv = -std::cos(el) * std::sin(az);
    c.Ln = -std::sin(el);
    // camera in slab-local comp px
    const CamAE& cam = P.cam;
    const V3 o(cam.px - c.O.x, cam.py - c.O.y, cam.pz - c.O.z);
    const float ik = 1.0f / c.k;
    c.oU = g3Dot(o, c.U) * ik; c.oV = g3Dot(o, c.V) * ik; c.oN = g3Dot(o, c.N) * ik;
    // world dir = u*X + v*Y + Z with u = (sx - cx)/dist, v = (sy - cy)/dist
    const V3 X(cam.xx, cam.xy, cam.xz), Y(cam.yx, cam.yy, cam.yz), Z(cam.zx, cam.zy, cam.zz);
    const float id = 1.0f / std::max(1.0f, cam.dist);
    const V3 Aw = Z - X * (cam.cx * id) - Y * (cam.cy * id);
    const V3 Bw = X * id, Cw = Y * id;
    c.aU = g3Dot(Aw, c.U); c.aV = g3Dot(Aw, c.V); c.aN = g3Dot(Aw, c.N);
    c.bU = g3Dot(Bw, c.U); c.bV = g3Dot(Bw, c.V); c.bN = g3Dot(Bw, c.N);
    c.cU = g3Dot(Cw, c.U); c.cV = g3Dot(Cw, c.V); c.cN = g3Dot(Cw, c.N);
    // Seen from behind, mirror the wall about its mid-plane: the back shows the
    // same openings, which is what a through-wall with footage in it should do.
    c.flip = c.oN > c.T * 0.5f;
    if (c.flip) {
        c.oN = c.T - c.oN;
        c.aN = -c.aN; c.bN = -c.bN; c.cN = -c.cN;
    }
    // which sources may a window draw from
    c.nAvail = 0;
    const bool anyLayer = P.src[1] || P.src[2] || P.src[3] || P.src[4];
    const bool useInput = P.src[0] && (P.assign == WP_ASSIGN_INPUT || P.assign == WP_ASSIGN_CYCLE ||
                                       P.assign == WP_ASSIGN_SHUFFLE || !anyLayer);
    if (useInput) c.avail[c.nAvail++] = 0;
    if (P.assign != WP_ASSIGN_INPUT)
        for (int i = 1; i < 5; ++i) if (P.src[i]) c.avail[c.nAvail++] = i;
    c.fogStart = 0.0f;
    c.fogInv = 1.0f / (2600.0f * P.ds);
    const float det = clampf(P.detail, 0.2f, 4.0f);
    c.doorW = clampf(P.pitch * 0.46f, 60.0f, std::max(60.0f, P.pitch - 30.0f));
    c.doorH = c.H * 0.78f;
    c.doorCv = c.H * 0.5f - c.railH - c.H * 0.03f - c.doorH * 0.5f;
    c.roofH = (P.style == WP_STYLE_TRAIN) ? c.H * 0.11f * det : 0.0f;
    c.underH = (P.style == WP_STYLE_TRAIN) ? c.H * 0.17f * det : 0.0f;
}

inline WpRay wpMakeRay(const WpCtx& c, float sx, float sy) {
    WpRay r;
    r.ou = c.oU; r.ov = c.oV; r.on = c.oN;
    r.du = c.aU + c.bU * sx + c.cU * sy;
    r.dv = c.aV + c.bV * sx + c.cV * sy;
    r.dn = c.aN + c.bN * sx + c.cN * sy;
    return r;
}

/* ----------------------------------------------------------- openings */

// Signed distance to a rounded rectangle, with its outward gradient.
inline float wpSdRR(float px, float py, float hw, float hh, float r,
                    float& gx, float& gy) {
    const float sxn = px < 0.0f ? -1.0f : 1.0f, syn = py < 0.0f ? -1.0f : 1.0f;
    const float qx = std::fabs(px) - (hw - r), qy = std::fabs(py) - (hh - r);
    if (qx > 0.0f && qy > 0.0f) {
        const float l = std::sqrt(qx * qx + qy * qy);
        gx = sxn * qx / std::max(1e-5f, l); gy = syn * qy / std::max(1e-5f, l);
        return l - r;
    }
    if (qx > qy) { gx = sxn; gy = 0.0f; return qx - r; }
    gx = 0.0f; gy = syn; return qy - r;
}

inline int wpSlotOf(const WpCtx& c, float s) {
    int i = (int)std::floor((s - c.sFirst) / std::max(1.0f, c.P->pitch) + 0.5f);
    if (!c.P->endless) i = std::min(std::max(i, 0), std::max(1, c.P->count) - 1);
    return i;
}

inline bool wpIsDoor(const WpCtx& c, int slot) {
    return c.P->style == WP_STYLE_TRAIN && c.P->doorEvery > 0 &&
           wpPosMod(slot, c.P->doorEvery) == c.P->doorEvery - 1;
}

// Nearest opening to a point on the wall face. Returns its signed distance
// (negative inside), 1e9 when the wall has none nearby.
inline float wpNearest(const WpCtx& c, float s, float v, WpOpen& o,
                       float& gs, float& gv) {
    const WindowPassParams& P = *c.P;
    float best = 1e9f;
    auto consider = [&](const WpOpen& cand) {
        float gx, gy;
        const float d = wpSdRR(s - cand.cs, v - cand.cv, cand.hw, cand.hh, cand.r, gx, gy);
        if (d < best) { best = d; o = cand; gs = gx; gv = gy; }
    };
    const int i = wpSlotOf(c, s);
    const float cs = c.sFirst + (float)i * P.pitch;
    WpOpen w;
    w.slot = i;
    if (wpIsDoor(c, i)) {
        const float dw = c.doorW, dh = c.doorH, vd = c.doorCv;
        const float gap = dw * 0.92f * saturate(P.doorsOpen);
        w.ccs = cs; w.ccv = vd; w.chw = dw * 0.5f; w.chh = dh * 0.5f;
        const float lhw = dw * 0.14f, lhh = dh * 0.24f, lcv = vd - dh * 0.14f;
        for (int side = -1; side <= 1; side += 2) {
            const float lc = cs + (float)side * (dw * 0.25f + gap * 0.5f);
            float lo = lc - lhw, hi = lc + lhw;
            if (side < 0) lo = std::max(lo, cs - dw * 0.5f + 6.0f);
            else          hi = std::min(hi, cs + dw * 0.5f - 6.0f);
            if (hi - lo < 8.0f) continue;
            WpOpen l = w;
            l.kind = WP_KIND_LEAF; l.part = side < 0 ? 1 : 2;
            l.cs = 0.5f * (lo + hi); l.hw = 0.5f * (hi - lo);
            l.cv = lcv; l.hh = lhh; l.r = std::min(l.hw, l.hh) * 0.62f;
            consider(l);
        }
        if (gap > 2.0f) {
            WpOpen g = w;
            g.kind = WP_KIND_GAP; g.part = 3;
            g.cs = cs; g.cv = vd; g.hw = gap * 0.5f; g.hh = dh * 0.5f;
            g.r = std::min(4.0f, g.hw);
            consider(g);
        }
    } else {
        const float sc = (i & 1) ? (1.0f - clampf(P.alternate, 0.0f, 0.9f)) : 1.0f;
        w.kind = WP_KIND_WINDOW; w.part = 0;
        w.cs = cs; w.cv = c.winCv;
        w.hw = std::max(2.0f, P.winW * 0.5f * sc);
        w.hh = std::max(2.0f, P.winH * 0.5f * sc);
        w.r = saturate(P.corner) * std::min(w.hw, w.hh);
        w.ccs = w.cs; w.ccv = w.cv; w.chw = w.hw; w.chh = w.hh;
        consider(w);
    }
    if (P.style == WP_STYLE_FILM) {
        // Four perforations per frame, KS proportions: 0.417 of the perf pitch
        // along the strip, 0.588 of it across.
        const float pp = std::max(8.0f, P.pitch * 0.25f);
        const float det = clampf(P.detail, 0.2f, 2.2f);
        const float hwp = pp * 0.2085f * det, hhp = pp * 0.294f * det;
        const int j = (int)std::floor((s - c.sFirst + P.pitch * 0.5f) / pp);
        WpOpen h;
        h.kind = WP_KIND_HOLE; h.slot = j; h.part = v < 0.0f ? 4 : 5;
        h.cs = c.sFirst - P.pitch * 0.5f + ((float)j + 0.5f) * pp;
        h.cv = (v < 0.0f ? -1.0f : 1.0f) * (c.H * 0.5f - hhp - c.H * 0.035f);
        h.hw = hwp; h.hh = hhp; h.r = std::min(hwp, hhp) * 0.35f;
        consider(h);
    }
    return best;
}

/* ------------------------------------------------------------ surface */

inline float wpPulse(float x, float c, float w) {     // soft bump at c, half-width w
    const float d = std::fabs(x - c) / std::max(1e-4f, w);
    return d >= 1.0f ? 0.0f : (1.0f - d * d) * (1.0f - d * d);
}

// Multiplicative tone of the bare material at a slab-fixed point.
inline float wpMaterial(const WpCtx& c, float s, float v) {
    const WindowPassParams& P = *c.P;
    const float tx = P.texture;
    if (tx <= 0.001f || P.material == WP_MAT_PLAIN) return 1.0f;
    if (P.material == WP_MAT_METAL) {
        const float brushed = vnoise2(s * 0.011f, v * 0.85f, c.seed + 3u) - 0.5f;
        const float cloud = vnoise2(s * 0.0035f, v * 0.006f, c.seed + 9u) - 0.5f;
        return 1.0f + tx * (brushed * 0.07f + cloud * 0.16f);
    }
    // concrete: slow mottling, mid cloud, fine tooth, and scattered dark pits
    const float mott = fbm2(s * 0.0042f, v * 0.0042f, c.seed + 1u) - 0.5f;
    const float mid = vnoise2(s * 0.035f, v * 0.035f, c.seed + 5u) - 0.5f;
    const float tooth = vnoise2(s * 0.61f, v * 0.61f, c.seed + 6u) - 0.5f;
    float tone = 1.0f + tx * (mott * 0.34f + mid * 0.10f + tooth * 0.06f);
    const float cell = 13.0f;
    const float fxs = s / cell, fys = v / cell;
    const float ix = std::floor(fxs), iy = std::floor(fys);
    const uint32_t hx = (uint32_t)(int32_t)ix, hy = (uint32_t)(int32_t)iy;
    const float pick = hash2(hx * 73u + hy * 157u, c.seed + 21u);
    const float dens = 0.02f + 0.11f * saturate(mott * 2.6f + 0.35f);
    if (pick < dens) {
        const float px = (ix + 0.2f + 0.6f * hash2(hx + hy * 31u, c.seed + 22u)) * cell;
        const float py = (iy + 0.2f + 0.6f * hash2(hx * 5u + hy, c.seed + 23u)) * cell;
        const float rad = 0.9f + 2.6f * hash2(hx * 11u + hy * 3u, c.seed + 24u);
        const float dx = (s - px) * 0.75f, dy = v - py;
        const float d2 = (dx * dx + dy * dy) / (rad * rad);
        if (d2 < 1.0f) tone *= 1.0f - tx * 0.62f * (1.0f - d2);
    }
    return tone;
}

inline float wpShade(const WpCtx& c, float diffuse, float occl) {
    const WindowPassParams& P = *c.P;
    const float amb = saturate(P.ambient);
    return amb * occl + P.lightInt * (1.0f - amb) * std::max(0.0f, diffuse) * 1.3f;
}

// The wall's front face. d/gs/gv describe the nearest opening (d > 0 here).
inline void wpWall(const WpCtx& c, float s, float v, float lu, float d,
                   float gs, float gv, const WpOpen& o, float fp, float viewV,
                   float& R, float& G, float& B) {
    const WindowPassParams& P = *c.P;
    const float halfH = c.H * 0.5f;
    float cr = P.surfaceCol.r, cg = P.surfaceCol.g, cb = P.surfaceCol.b;
    float tone = wpMaterial(c, s, v);
    float lift = 0.0f;                        // additive highlights
    const float edgeV = std::min(v + halfH, halfH - v);
    float edgeS = 1e6f;
    if (!P.endless) edgeS = std::min(s - c.s0, c.s1 - s);
    const float edge = std::min(edgeV, edgeS);
    const bool inRail = c.railH > 0.5f && edgeV < c.railH;
    const float aa = fp + 0.6f;
    // ---- panel seams: a dark groove with a lit lip on the side facing the light
    float seamNear = 1e6f, seamSigned = 1e6f;
    const float sp = P.seamSpacing;
    if (sp > 4.0f) {
        const float ref = P.endless ? 0.0f : c.s0;
        const float m = (s - ref) - std::floor((s - ref) / sp) * sp;
        seamSigned = m < sp * 0.5f ? m : m - sp;
        seamNear = std::fabs(seamSigned);
        if (!inRail && P.seamDepth > 0.001f) {
            const float groove = 1.0f - smoothstepf(0.7f, 0.7f + aa, seamNear);
            tone *= 1.0f - 0.5f * P.seamDepth * groove;
            const float side = (c.Lu >= 0.0f) ? -seamSigned : seamSigned;
            lift += 0.10f * P.seamDepth * wpPulse(side, 2.4f + aa * 0.5f, 1.6f + aa);
        }
    }
    // ---- cap rails top and bottom
    if (c.railH > 0.5f) {
        const float into = c.railH - edgeV;               // > 0 inside the rail
        if (into > 0.0f) {
            tone *= 1.035f;
            const float mid = wpPulse(edgeV, c.railH * 0.45f, 1.0f + aa);
            tone *= 1.0f - 0.16f * mid;
            lift += 0.05f * wpPulse(edgeV, c.railH * 0.45f + (v < 0.0f ? -2.2f : 2.2f) * (c.Lv < 0.0f ? 1.0f : -1.0f), 1.2f + aa);
        }
        const float lip = wpPulse(edgeV, c.railH, 1.1f + aa);
        tone *= 1.0f - 0.30f * lip;
        // the rail stands proud: it shades the wall just under the top one
        if (v < 0.0f && into < 0.0f && c.Lv < 0.0f)
            tone *= 1.0f - 0.16f * (1.0f - smoothstepf(0.0f, 14.0f, -into));
    }
    // ---- fasteners along the seams and the rails
    if (P.fasteners != WP_FAST_NONE) {
        const float det = clampf(P.detail, 0.3f, 3.0f);
        const float rr = 3.0f * det, off = 9.0f * det;
        const float fsp = std::max(24.0f, (sp > 4.0f ? sp : 250.0f) * 0.2f);
        float ax = 1e6f, ay = 1e6f;
        if (sp > 4.0f && !inRail) {
            ax = (seamNear - off) * (seamSigned < 0.0f ? -1.0f : 1.0f);
            const float m = (v + halfH) - std::floor((v + halfH) / fsp) * fsp;
            ay = m - fsp * 0.5f;
        } else if (inRail) {
            const float ref = P.endless ? 0.0f : c.s0;
            const float m = (s - ref) - std::floor((s - ref) / fsp) * fsp;
            ax = m - fsp * 0.5f;
            ay = (edgeV - c.railH * 0.74f) * (v < 0.0f ? 1.0f : -1.0f);
        }
        const float rd = std::sqrt(ax * ax + ay * ay);
        if (rd < rr + 2.0f + aa) {
            const float inside = 1.0f - smoothstepf(rr - aa * 0.5f, rr + aa * 0.5f, rd);
            const float lit = (ax * c.Lu + ay * c.Lv) / rr;      // toward the light
            if (P.fasteners == WP_FAST_RIVETS) {
                tone *= 1.0f + inside * 0.34f * clampf(lit, -1.0f, 1.0f);
                // the dome's shadow falls on the far side
                const float sh = wpPulse(rd, rr + 1.2f, 1.4f + aa) * saturate(-lit);
                tone *= 1.0f - 0.35f * sh;
            } else {
                tone *= 1.0f - 0.72f * inside;
                lift += 0.10f * wpPulse(rd, rr, 1.0f + aa) * saturate(-lit);
            }
        }
    }
    // ---- style trim on the face
    if (P.style == WP_STYLE_BILLBOARD) {
        const float bw = 20.0f * clampf(P.detail, 0.3f, 3.0f);
        if (edge < bw) {
            const float t = edge / bw;
            cr = P.frameCol.r; cg = P.frameCol.g; cb = P.frameCol.b;
            // bevelled picture-frame: outer half faces out, inner half faces in
            float nx = 0.0f, ny = 0.0f;
            if (edgeV <= edgeS) ny = v < 0.0f ? -1.0f : 1.0f; else nx = (s - c.s0 < c.s1 - s) ? -1.0f : 1.0f;
            const float face = (t < 0.5f ? 1.0f : -1.0f) * (nx * c.Lu + ny * c.Lv);
            tone = (0.85f + 0.4f * face) * (1.0f - 0.25f * wpPulse(t, 1.0f, 0.12f));
        }
    }
    if (wpIsDoor(c, o.slot)) {
        float gx, gy;
        const float dd = wpSdRR(s - o.ccs, v - o.ccv, o.chw, o.chh, 5.0f, gx, gy);
        if (dd < 0.0f) tone *= 0.965f;                                   // door leaves sit a touch darker
        tone *= 1.0f - 0.55f * (1.0f - smoothstepf(0.8f, 0.8f + aa, std::fabs(dd)));
        const float side = -(gx * c.Lu + gy * c.Lv) * (dd > 0.0f ? 1.0f : -1.0f);
        lift += 0.08f * wpPulse(std::fabs(dd), 2.6f, 1.4f + aa) * saturate(side);
        if (dd < 0.0f && saturate(P.doorsOpen) < 0.01f)
            tone *= 1.0f - 0.5f * (1.0f - smoothstepf(0.6f, 0.6f + aa, std::fabs(s - o.ccs)));
        // kick plate
        if (dd < -3.0f && (o.ccv + o.chh - v) < o.chh * 0.16f) tone *= 0.9f;
    }
    // ---- grime: streaks that start at window sills and corners, and run-off
    //      from the top rail
    if (P.grime > 0.001f) {
        float gsum = 0.0f;
        if (d < 1e8f && o.kind != WP_KIND_HOLE) {
            const float dv = v - (o.cv + o.hh);
            const float across = (s - o.cs) / std::max(1.0f, o.hw);
            if (dv > -3.0f && std::fabs(across) < 1.12f) {
                const float cornerW = 0.30f + 0.70f * smoothstepf(0.62f, 1.0f, std::fabs(across));
                float st = vnoise1(s * 0.31f, c.seed + 41u) * 0.6f + vnoise1(s * 0.083f, c.seed + 42u) * 0.6f;
                st = saturate(st * st * 1.5f);
                const float len = std::max(20.0f, o.hh * (0.9f + 1.6f * vnoise1(s * 0.047f, c.seed + 43u)));
                const float fall = std::exp(-std::max(0.0f, dv) / len) * smoothstepf(-3.0f, 2.0f, dv);
                gsum += cornerW * st * fall * (1.0f - smoothstepf(1.0f, 1.12f, std::fabs(across)));
            }
        }
        {
            float st = vnoise1(s * 0.07f, c.seed + 45u);
            st = st * st * st;
            const float top = v + halfH - c.railH;
            gsum += 0.9f * st * std::exp(-std::max(0.0f, top) / (c.H * 0.30f)) * smoothstepf(-2.0f, 3.0f, top);
            const float low = smoothstepf(c.H * 0.30f, 0.0f, halfH - v);
            gsum += 0.35f * low * vnoise2(s * 0.012f, v * 0.02f, c.seed + 46u);
        }
        const float g = saturate(P.grime * gsum);
        cr = lerpf(cr, cr * P.grimeCol.r, g);
        cg = lerpf(cg, cg * P.grimeCol.g, g);
        cb = lerpf(cb, cb * P.grimeCol.b, g);
    }
    // ---- edge wear: chips along every arris
    if (P.edgeWear > 0.001f) {
        float zone = 1.0f - smoothstepf(0.0f, 9.0f, edge);
        if (d < 1e8f) zone = std::max(zone, 1.0f - smoothstepf(0.0f, 7.0f, d - P.frameW));
        if (!inRail) zone = std::max(zone, 0.55f * (1.0f - smoothstepf(1.0f, 6.0f, seamNear)));
        if (zone > 0.001f) {
            const float n = vnoise2(s * 0.085f, v * 0.085f, c.seed + 51u) * 0.65f +
                            vnoise2(s * 0.37f, v * 0.37f, c.seed + 52u) * 0.35f;
            const float chip = smoothstepf(0.56f - 0.22f * zone, 0.66f - 0.22f * zone, n) * zone * P.edgeWear;
            if (P.material == WP_MAT_METAL) {
                cr = lerpf(cr, 0.27f, chip); cg = lerpf(cg, 0.17f, chip); cb = lerpf(cb, 0.11f, chip);
            } else {
                tone *= 1.0f + 0.22f * chip;
            }
        }
    }
    // ---- frame trim around the opening (a raised, bevelled band)
    if (P.frameW > 0.5f && d < P.frameW + 10.0f && o.kind != WP_KIND_HOLE && o.kind != WP_KIND_GAP) {
        if (d < P.frameW) {
            const float t = d / P.frameW;
            const float face = (t > 0.5f ? 1.0f : -1.0f) * (gs * c.Lu + gv * c.Lv);
            const float cover = 1.0f - smoothstepf(P.frameW - aa, P.frameW, d);
            const float ft = 0.9f + 0.42f * face * smoothstepf(0.0f, 0.5f, std::fabs(t - 0.5f) * 2.0f);
            cr = lerpf(cr, P.frameCol.r, cover); cg = lerpf(cg, P.frameCol.g, cover); cb = lerpf(cb, P.frameCol.b, cover);
            tone = lerpf(tone, ft, cover);
            lift *= 1.0f - cover;
        } else {
            // the trim's own shadow on the wall, thrown away from the light
            const float away = saturate(-(gs * c.Lu + gv * c.Lv) + 0.25f);
            tone *= 1.0f - 0.22f * away * (1.0f - smoothstepf(0.0f, 10.0f, d - P.frameW));
        }
    }
    if (P.material == WP_MAT_METAL && P.texture > 0.001f) {
        // a soft sheen band that rides up and down the panel with the view angle
        const float pos = clampf(-0.12f - viewV * 0.9f, -0.6f, 0.6f);
        lift += 0.10f * P.texture * wpPulse(v / c.H, pos, 0.30f);
    }
    // ---- a soft shadow the slab drives THROUGH (fixed to the world, not to it)
    float shade = 1.0f;
    if (P.passingShade > 0.001f) {
        const float x = (lu + v * 0.75f + c.H * 0.25f) / (c.H * 0.85f);
        shade = 1.0f - P.passingShade * std::exp(-x * x);
    }
    const float lightF = wpShade(c, -c.Ln, 1.0f) * shade;
    R = (cr * tone + lift) * lightF;
    G = (cg * tone + lift) * lightF;
    B = (cb * tone + lift) * lightF;
}

/* ------------------------------------------------------------ footage */

inline int wpSrcFor(const WpCtx& c, int slot) {
    if (c.nAvail <= 0) return -1;
    if (c.P->assign == WP_ASSIGN_SHUFFLE) {
        const int a = (int)(hash2((uint32_t)(slot + 4096), c.seed + 77u) * (float)c.nAvail);
        return c.avail[std::min(a, c.nAvail - 1)];
    }
    return c.avail[wpPosMod(slot, c.nAvail)];
}

// Footage for one window at card coordinates u,v in 0..1 (cover-fit).
inline void wpFootage(const WpCtx& c, int slot, float u, float v, float cardAspect,
                      float& R, float& G, float& B) {
    const WindowPassParams& P = *c.P;
    const int si = wpSrcFor(c, slot);
    const float ir = P.interiorCol.r, ig = P.interiorCol.g, ib = P.interiorCol.b;
    if (si < 0 || !P.src[si] || P.src[si]->w < 2 || P.src[si]->h < 2) {
        const float vg = 1.25f - 0.6f * v;
        R = ir * vg; G = ig * vg; B = ib * vg;
        return;
    }
    const Img& im = *P.src[si];
    const float sa = (float)im.w / (float)im.h;
    float su = 1.0f, sv = 1.0f;                    // fraction of the source in view
    if (sa > cardAspect) su = cardAspect / sa; else sv = sa / cardAspect;
    const float panU = (hash2((uint32_t)(slot + 911), c.seed + 61u) - 0.5f) * (1.0f - su) * saturate(P.pan);
    const float panV = (hash2((uint32_t)(slot + 977), c.seed + 62u) - 0.5f) * (1.0f - sv) * saturate(P.pan);
    const float fu = 0.5f + (saturate(u) - 0.5f) * su + panU;
    const float fv = 0.5f + (saturate(v) - 0.5f) * sv + panV;
    float px[4];
    sampleBilinear(im, fu * (float)(im.w - 1), fv * (float)(im.h - 1), px);
    const float a = px[0] / 255.0f;
    R = lerpf(ir, px[1] / 255.0f, a);
    G = lerpf(ig, px[2] / 255.0f, a);
    B = lerpf(ib, px[3] / 255.0f, a);
}

// How much direct light reaches a point at depth n behind the front face: walk
// back along the light to the front plane and ask whether that is in a hole.
inline float wpSunThrough(const WpCtx& c, float s, float v, float n) {
    const float k = n / std::max(0.05f, -c.Ln);
    WpOpen o; float gx = 0, gy = 0;
    const float d = wpNearest(c, s + c.Lu * k, v + c.Lv * k, o, gx, gy);
    const float soft = 1.5f + 0.10f * n;
    return 1.0f - smoothstepf(-soft, soft, d);
}

inline void wpInterior(const WpCtx& c, const WpRay& r, const WpOpen& o,
                       float& R, float& G, float& B, int& sub) {
    const WindowPassParams& P = *c.P;
    const float tauD = (c.D - r.on) / r.dn;
    float ps = r.ou + r.du * tauD - c.travel, pv = r.ov + r.dv * tauD;
    float pn = c.D;
    const float ir = P.interiorCol.r, ig = P.interiorCol.g, ib = P.interiorCol.b;
    const float fs = std::max(0.2f, P.footageScale);
    sub = 2;
    if (P.interiorMode == WP_INT_ROOM) {
        // a box room behind the window: side walls a pitch apart, floor and
        // ceiling beyond the window's own height
        const float rhw = std::max(o.chw * 1.12f, P.pitch * 0.5f - 2.0f);
        const float v0 = std::max(-c.H * 0.5f, o.ccv - o.chh * 1.55f);
        const float v1 = std::min(c.H * 0.5f, o.ccv + o.chh * 1.55f);
        const float sA = o.ccs - rhw, sB = o.ccs + rhw;
        const float tauT = (c.T - r.on) / r.dn;
        float tHit = tauD; int wall = 0;
        if (r.du > 1e-6f)  { const float t = (sB + c.travel - r.ou) / r.du; if (t > tauT && t < tHit) { tHit = t; wall = 1; } }
        if (r.du < -1e-6f) { const float t = (sA + c.travel - r.ou) / r.du; if (t > tauT && t < tHit) { tHit = t; wall = 2; } }
        if (r.dv > 1e-6f)  { const float t = (v1 - r.ov) / r.dv; if (t > tauT && t < tHit) { tHit = t; wall = 3; } }
        if (r.dv < -1e-6f) { const float t = (v0 - r.ov) / r.dv; if (t > tauT && t < tHit) { tHit = t; wall = 4; } }
        ps = r.ou + r.du * tHit - c.travel; pv = r.ov + r.dv * tHit; pn = r.on + r.dn * tHit;
        const float deep = saturate((pn - c.T) / std::max(1.0f, c.D - c.T));
        const float sun = wpSunThrough(c, ps, pv, pn);
        if (wall == 0) {
            const float u = (ps - sA) / (sB - sA), v = (pv - v0) / (v1 - v0);
            wpFootage(c, o.slot, u, v, (sB - sA) / std::max(1.0f, v1 - v0), R, G, B);
            // corner darkening where the back wall meets the other four
            const float e = std::min(std::min(u, 1.0f - u) * (sB - sA), std::min(v, 1.0f - v) * (v1 - v0));
            const float ao = 1.0f - 0.35f * P.revealAO * (1.0f - smoothstepf(0.0f, 0.22f * (v1 - v0), e));
            const float sh = 1.0f - P.footageShadow * (1.0f - sun);
            R *= ao * sh; G *= ao * sh; B *= ao * sh;
        } else {
            float wt = wall == 3 ? 1.25f : (wall == 4 ? 0.62f : 0.9f);
            if (wall == 3) {                          // floor boards run into the room
                const float m = ps / 46.0f - std::floor(ps / 46.0f);
                wt *= 1.0f - 0.14f * wpPulse(m, 0.5f, 0.06f);
            }
            wt *= lerpf(1.05f, 0.55f, deep) * (0.72f + 0.75f * sun * P.lightInt);
            wt *= 1.0f - 0.3f * P.revealAO * (1.0f - smoothstepf(0.0f, 0.2f, 1.0f - deep));
            R = ir * wt; G = ig * wt; B = ib * wt;
            sub = 4 + wall;
        }
        return;
    }
    if (P.interiorMode == WP_INT_PLATE) {
        // one long plate behind the whole wall, tiled along the travel axis
        const float ph = c.H * fs * 0.8f;
        const int si0 = wpSrcFor(c, 0);
        float aspect = 16.0f / 9.0f;
        if (si0 >= 0 && P.src[si0] && P.src[si0]->h > 0) aspect = (float)P.src[si0]->w / (float)P.src[si0]->h;
        const float pw = ph * aspect;
        const float q = ps / pw + 0.5f;
        const float tile = std::floor(q);
        float u = q - tile;
        if (((int)tile) & 1) u = 1.0f - u;            // mirror so tiles join
        const float v = (pv - c.winCv) / ph + 0.5f;
        if (v < 0.0f || v > 1.0f) { R = ir * 0.45f; G = ig * 0.45f; B = ib * 0.45f; }
        else wpFootage(c, (int)tile, u, v, aspect, R, G, B);
        const float sh = 1.0f - P.footageShadow * (1.0f - wpSunThrough(c, ps, pv, pn));
        R *= sh; G *= sh; B *= sh;
        return;
    }
    // a card per window, centred behind its own opening
    const float cw = 2.0f * o.chw * fs, ch = 2.0f * o.chh * fs;
    const float u = (ps - o.ccs) / cw + 0.5f, v = (pv - o.ccv) / ch + 0.5f;
    const float e = std::min(std::min(u, 1.0f - u) * cw, std::min(v, 1.0f - v) * ch);
    const float cover = saturate(e / 1.5f + 0.5f);
    float fr = 0, fg = 0, fb = 0;
    if (cover > 0.0f) wpFootage(c, o.slot, u, v, cw / std::max(1.0f, ch), fr, fg, fb);
    R = lerpf(ir * 0.4f, fr, cover); G = lerpf(ig * 0.4f, fg, cover); B = lerpf(ib * 0.4f, fb, cover);
    const float sh = 1.0f - P.footageShadow * (1.0f - wpSunThrough(c, ps, pv, pn));
    R *= sh; G *= sh; B *= sh;
}

/* ------------------------------------------------- through an opening */

inline WpHit wpThrough(const WpCtx& c, const WpRay& r, const WpOpen& o, float tau0) {
    const WindowPassParams& P = *c.P;
    WpHit h;
    const float tauT = (c.T - r.on) / r.dn;
    float gx = 0, gy = 0;
    auto sdAt = [&](float tau) {
        return wpSdRR(r.ou + r.du * tau - c.travel - o.cs, r.ov + r.dv * tau - o.cv,
                      o.hw, o.hh, o.r, gx, gy);
    };
    const int base = 64 + (wpPosMod(o.slot, 4096) * 8 + o.part) * 16;
    bool reveal = false;
    float tauH = tauT;
    if (sdAt(tauT) > 0.0f) {
        // the ray left the outline inside the wall: it hit the cut edge
        float lo = tau0, hi = tauT;
        for (int it = 0; it < 11; ++it) {
            const float mid = 0.5f * (lo + hi);
            if (sdAt(mid) > 0.0f) hi = mid; else lo = mid;
        }
        tauH = 0.5f * (lo + hi);
        reveal = true;
    }
    const float tauG = lerpf(tau0, tauT, 0.7f);
    const bool pastGlass = !reveal || tauH > tauG;
    // mullion bars stand in the glass plane
    if (o.kind == WP_KIND_WINDOW && P.mullions > 0 && pastGlass) {
        const float sg = r.ou + r.du * tauG - c.travel;
        const float hwb = std::max(0.5f, P.mullionW * 0.5f);
        for (int j = 1; j <= P.mullions; ++j) {
            const float bx = o.cs - o.hw + 2.0f * o.hw * (float)j / (float)(P.mullions + 1);
            const float dx = sg - bx;
            if (std::fabs(dx) < hwb) {
                const float bev = 1.0f + 0.25f * (dx / hwb) * (c.Lu >= 0.0f ? 1.0f : -1.0f);
                const float sun = wpSunThrough(c, sg, r.ov + r.dv * tauG, c.T * 0.7f);
                const float f = wpShade(c, -c.Ln * sun, 1.0f - 0.4f * P.revealAO) * bev;
                h.r = P.frameCol.r * f; h.g = P.frameCol.g * f; h.b = P.frameCol.b * f; h.a = 1.0f;
                h.id = base + 3;
                return h;
            }
        }
    }
    float cr = 0, cg = 0, cb = 0, ca = 1.0f;
    if (reveal) {
        sdAt(tauH);                                         // refresh the gradient
        const float ps = r.ou + r.du * tauH - c.travel, pv = r.ov + r.dv * tauH;
        const float pn = r.on + r.dn * tauH;
        const float depthF = saturate(pn / c.T);
        // the reveal's normal points INTO the opening
        const float diff = -(gx * c.Lu + gy * c.Lv);
        const float sun = diff > 0.0f ? wpSunThrough(c, ps - gx * 0.75f, pv - gy * 0.75f, pn) : 0.0f;
        const float ao = 1.0f - P.revealAO * (0.25f + 0.6f * smoothstepf(0.0f, 1.0f, depthF));
        const float f = wpShade(c, diff * sun, ao) * wpMaterial(c, ps + pn * 1.7f, pv + pn * 0.9f);
        cr = P.revealCol.r * f; cg = P.revealCol.g * f; cb = P.revealCol.b * f;
        // four sides of a rectangle shade differently, so give each its own id
        h.id = base + 1 + (std::fabs(gx) > std::fabs(gy) ? (gx > 0.0f ? 8 : 9) : (gy > 0.0f ? 10 : 11));
    } else if (o.kind == WP_KIND_HOLE) {
        ca = 0.0f;
        h.id = base + 4;
    } else {
        int sub = 2;
        wpInterior(c, r, o, cr, cg, cb, sub);
        h.id = base + sub;
    }
    if (P.glass && o.kind != WP_KIND_HOLE && o.kind != WP_KIND_GAP && pastGlass) {
        cr *= P.glassTint.r; cg *= P.glassTint.g; cb *= P.glassTint.b;
        if (P.reflection > 0.001f) {
            const float sg = r.ou + r.du * tauG - c.travel, vg = r.ov + r.dv * tauG;
            // bands slide across the pane as the view direction onto it changes,
            // which is what makes a passing window flash
            const float q = (sg - o.cs) / (o.hw * 2.0f) + (vg - o.cv) / (o.hh * 2.0f) * 0.42f
                          + (r.du / r.dn) * 1.35f;
            const float m = q * 0.5f - std::floor(q * 0.5f);
            const float band = wpPulse(m, 0.30f, 0.16f) + 0.55f * wpPulse(m, 0.56f, 0.05f);
            const float graze = 1.0f - 1.0f / std::sqrt(1.0f + (r.du * r.du + r.dv * r.dv) / (r.dn * r.dn));
            const float refl = saturate(P.reflection * (band * 0.55f + 0.06f + graze * 0.8f));
            cr = lerpf(cr, lerpf(1.0f, P.fogCol.r, 0.35f), refl);
            cg = lerpf(cg, lerpf(1.0f, P.fogCol.g, 0.35f), refl);
            cb = lerpf(cb, lerpf(1.0f, P.fogCol.b, 0.35f), refl);
        }
    }
    h.r = cr * ca; h.g = cg * ca; h.b = cb * ca; h.a = ca;
    return h;
}

/* --------------------------------------------- style parts off the box */

inline WpHit wpDecor(const WpCtx& c, float s, float v) {
    const WindowPassParams& P = *c.P;
    WpHit h;
    const float halfH = c.H * 0.5f;
    const bool inLen = P.endless || (s > c.s0 && s < c.s1);
    if (!inLen) return h;
    const float det = clampf(P.detail, 0.2f, 4.0f);
    if (P.style == WP_STYLE_TRAIN) {
        if (v < -halfH && v > -halfH - c.roofH) {
            // roof: a quarter-round rolling back from the body
            float t = (-halfH - v) / c.roofH;
            if (!P.endless) {
                const float endD = std::min(s - c.s0, c.s1 - s);
                const float lim = saturate(endD / (c.roofH * 1.2f));
                if (t > std::sqrt(std::max(0.0f, 1.0f - (1.0f - lim) * (1.0f - lim)))) return h;
            }
            const float ang = t * 1.35f;
            const float diff = -std::sin(ang) * c.Lv - std::cos(ang) * c.Ln;
            float f = wpShade(c, diff, 1.0f - 0.25f * t) * wpMaterial(c, s, v * 3.0f);
            f *= 1.0f - 0.35f * wpPulse(t, 0.0f, 0.07f);
            if (P.seamSpacing > 4.0f) {
                const float ref = P.endless ? 0.0f : c.s0;
                const float m = (s - ref) - std::floor((s - ref) / P.seamSpacing) * P.seamSpacing;
                f *= 1.0f - 0.25f * wpPulse(std::min(m, P.seamSpacing - m), 0.0f, 2.5f);
            }
            h.r = P.surfaceCol.r * 0.62f * f; h.g = P.surfaceCol.g * 0.64f * f; h.b = P.surfaceCol.b * 0.68f * f;
            h.a = 1.0f; h.id = 5;
            return h;
        }
        if (v > halfH && v < halfH + c.underH) {
            const float t = (v - halfH) / c.underH;
            const float lf = wpShade(c, -c.Ln, 1.0f);
            bool solid = t < 0.30f;                              // skirt
            float tone = 0.20f - 0.08f * t;
            if (!solid) {                                         // equipment boxes
                const float cw = 300.0f * det;
                const float q = s / cw, ci = std::floor(q), fx = q - ci;
                const float hh = hash2((uint32_t)(int32_t)ci, c.seed + 81u);
                if (hh > 0.3f && fx > 0.08f && fx < 0.92f && t < 0.42f + 0.4f * hash2((uint32_t)(int32_t)ci, c.seed + 82u)) {
                    solid = true;
                    tone = 0.13f + 0.05f * hh - 0.04f * wpPulse(fx, 0.5f, 0.02f);
                }
            }
            // bogies: two wheels each, a sixth of the way in from either end
            const float wr = c.underH * 0.40f;
            const float wv = halfH + c.underH - wr * 0.95f;
            const float span = P.endless ? 1900.0f * det : (c.s1 - c.s0);
            const float rel = P.endless ? (s - std::floor(s / span) * span) : (s - c.s0);
            for (int b = 0; b < 2; ++b) {
                const float bc = span * (b == 0 ? 0.16f : 0.84f);
                for (int wI = -1; wI <= 1; wI += 2) {
                    const float dx = rel - (bc + (float)wI * wr * 1.3f), dy = v - wv;
                    const float rd = std::sqrt(dx * dx + dy * dy);
                    if (rd < wr) {
                        solid = true;
                        const float turn = std::atan2(dy, dx) - c.travel / std::max(1.0f, wr);
                        tone = 0.10f + 0.10f * wpPulse(rd / wr, 0.86f, 0.10f)
                             + 0.07f * wpPulse(rd / wr, 0.30f, 0.12f)
                             + 0.03f * (rd / wr < 0.8f ? std::cos(turn * 5.0f) : 0.0f);
                    }
                }
            }
            if (solid) {
                h.r = tone * lf; h.g = tone * lf * 1.02f; h.b = tone * lf * 1.08f;
                h.a = 1.0f; h.id = 6;
            }
            return h;
        }
    } else if (P.style == WP_STYLE_BILLBOARD) {
        const float drop = std::max(0.0f, P.groundDrop);
        if (v > halfH && v < halfH + drop) {
            const float lw = 26.0f * det;
            const float q = (s - c.sFirst) / std::max(1.0f, P.pitch) + 0.5f;
            const float fx = (q - std::floor(q)) * P.pitch;      // 0..pitch from a leg
            const float dl = std::min(fx, P.pitch - fx);
            const float lf = wpShade(c, -c.Ln, 1.0f);
            if (dl < lw * 0.5f) {
                const float a = (fx < P.pitch * 0.5f ? fx : fx - P.pitch) / (lw * 0.5f);
                const float f = lf * (0.75f + 0.45f * a * (c.Lu >= 0.0f ? 1.0f : -1.0f));
                h.r = P.frameCol.r * 0.55f * f; h.g = P.frameCol.g * 0.55f * f; h.b = P.frameCol.b * 0.55f * f;
                h.a = 1.0f; h.id = 7;
                return h;
            }
            if (P.braces && drop > 30.0f) {
                // cross bracing between each pair of legs
                const float t = (v - halfH) / drop, u = fx / P.pitch;
                const float bw = 4.5f * det;
                const float nrm = std::sqrt(drop * drop + P.pitch * P.pitch);
                const float d1 = std::fabs(t - u) * drop * P.pitch / nrm;
                const float d2 = std::fabs(t - (1.0f - u)) * drop * P.pitch / nrm;
                if (std::min(d1, d2) < bw) {
                    const float f = lf * (d1 < d2 ? 0.85f : 0.62f);
                    h.r = P.frameCol.r * 0.5f * f; h.g = P.frameCol.g * 0.5f * f; h.b = P.frameCol.b * 0.5f * f;
                    h.a = 1.0f; h.id = 8;
                }
            }
            return h;
        }
    }
    return h;
}

/* ----------------------------------------------------- one slab sample */

inline WpHit wpSlabSample(const WpCtx& c, float sx, float sy) {
    const WindowPassParams& P = *c.P;
    const WpRay r = wpMakeRay(c, sx, sy);
    WpHit h;
    const float halfH = c.H * 0.5f;
    float tauFog = -1.0f;
    if (r.dn > 1e-5f) {
        // slab test against the box
        float tIn = -r.on / r.dn, tOut = (c.T - r.on) / r.dn;
        int face = 0;                                    // 0 front, 1 top, 2 bottom, 3 start, 4 end
        bool miss = false;
        if (std::fabs(r.dv) < 1e-6f) { if (std::fabs(r.ov) > halfH) miss = true; }
        else {
            float a = (-halfH - r.ov) / r.dv, b = (halfH - r.ov) / r.dv;
            const int fa = r.dv > 0.0f ? 1 : 2;
            if (a > b) std::swap(a, b);
            if (a > tIn) { tIn = a; face = fa; }
            if (b < tOut) tOut = b;
        }
        if (!P.endless && !miss) {
            const float u0 = c.s0 + c.travel, u1 = c.s1 + c.travel;
            if (std::fabs(r.du) < 1e-6f) { if (r.ou < u0 || r.ou > u1) miss = true; }
            else {
                float a = (u0 - r.ou) / r.du, b = (u1 - r.ou) / r.du;
                const int fa = r.du > 0.0f ? 3 : 4;
                if (a > b) std::swap(a, b);
                if (a > tIn) { tIn = a; face = fa; }
                if (b < tOut) tOut = b;
            }
        }
        if (!miss && tIn < tOut && tIn > 1e-3f) {
            const float lu = r.ou + r.du * tIn;
            const float s = lu - c.travel, v = r.ov + r.dv * tIn;
            tauFog = tIn;
            if (face == 0) {
                WpOpen o; float gs = 0, gv = 0;
                const float d = wpNearest(c, s, v, o, gs, gv);
                if (d < 0.0f) {
                    h = wpThrough(c, r, o, tIn);
                } else {
                    const float fp = tIn / std::max(1.0f, P.cam.dist);
                    wpWall(c, s, v, lu, d, gs, gv, o, fp, r.dv / r.dn, h.r, h.g, h.b);
                    h.a = 1.0f; h.id = 1;
                }
            } else {
                // the slab's own thickness seen from above, below or the end
                const float pn = r.on + r.dn * tIn;
                float diff = 0.0f;
                if (face == 1) diff = -c.Lv; else if (face == 2) diff = c.Lv;
                else if (face == 3) diff = -c.Lu; else diff = c.Lu;
                const float tx = (face <= 2) ? wpMaterial(c, s, pn * 2.0f + 400.0f) : wpMaterial(c, pn * 2.0f + 900.0f, v);
                const float f = wpShade(c, diff, 0.85f) * tx;
                h.r = P.surfaceCol.r * f; h.g = P.surfaceCol.g * f; h.b = P.surfaceCol.b * f;
                h.a = 1.0f; h.id = 2 + face;
            }
        }
    }
    if (h.id == 0 && r.dn > 1e-5f && P.style != WP_STYLE_SLAB && P.style != WP_STYLE_FILM) {
        const float tau = (c.T * 0.5f - r.on) / r.dn;
        if (tau > 1e-3f) {
            h = wpDecor(c, r.ou + r.du * tau - c.travel, r.ov + r.dv * tau);
            if (h.id != 0) tauFog = tau;
        }
    }
    if (h.id == 0) {
        // contact shadow on the ground under the slab
        if (P.groundShadow > 0.001f && r.dv > 1e-5f) {
            const float gy = halfH + std::max(0.0f, P.groundDrop);
            const float tau = (gy - r.ov) / r.dv;
            if (tau > 1e-3f) {
                const float up = std::max(0.12f, -c.Lv);
                const float side = -c.Lu / up * std::max(0.0f, P.groundDrop) * 0.6f;
                const float gu = r.ou + r.du * tau - c.travel - side;
                const float gn = r.on + r.dn * tau;
                const float spread = c.T * 0.5f + 26.0f + P.groundDrop * 0.8f;
                float a = 1.0f - smoothstepf(0.0f, spread, std::fabs(gn - c.T * 0.5f));
                if (!P.endless) a *= smoothstepf(c.s0 - spread * 0.5f, c.s0 + spread * 0.5f, gu) *
                                     (1.0f - smoothstepf(c.s1 - spread * 0.5f, c.s1 + spread * 0.5f, gu));
                a *= saturate(P.groundShadow) * 0.85f;
                h.a = a;                                  // black, premultiplied
            }
        }
        return h;
    }
    // depth fog on whatever part of the slab this is
    if (P.fog > 0.001f && tauFog > 0.0f && h.a > 0.0f) {
        const float depthRel = tauFog * c.k - P.cam.dist;       // buffer px past the layer plane
        const float f = saturate(P.fog) * saturate((depthRel - c.fogStart) * c.fogInv);
        h.r = lerpf(h.r, P.fogCol.r * h.a, f);
        h.g = lerpf(h.g, P.fogCol.g * h.a, f);
        h.b = lerpf(h.b, P.fogCol.b * h.a, f);
    }
    return h;
}

/* -------------------------------------------------------- far and near */

// Blur radius in buffer px for something `z` buffer-px behind the layer plane.
inline float wpCoC(const WindowPassParams& P, float z) {
    if (P.dof <= 0.001f) return 0.0f;
    const float d = std::max(1.0f, P.cam.dist);
    const float a = std::max(d * 0.05f, d + z), f = std::max(d * 0.05f, d + P.focus * P.ds);
    return P.dof * 46.0f * P.ds * std::fabs(1.0f - f / a);
}

// Skyline card `row` (0 nearer, 1 farther). Premultiplied result.
inline void wpFar(const WpCtx& c, float sx, float sy, int row,
                  float& R, float& G, float& B, float& A) {
    const WindowPassParams& P = *c.P;
    R = G = B = A = 0.0f;
    const CamAE& cam = P.cam;
    const float zf = (P.depth + std::max(50.0f, P.skyDist) * (1.0f + 0.75f * (float)row)) * P.ds;
    const V3 d = V3((sx - cam.cx) / cam.dist * cam.xx + (sy - cam.cy) / cam.dist * cam.yx + cam.zx,
                    (sx - cam.cx) / cam.dist * cam.xy + (sy - cam.cy) / cam.dist * cam.yy + cam.zy,
                    (sx - cam.cx) / cam.dist * cam.xz + (sy - cam.cy) / cam.dist * cam.yz + cam.zz);
    if (d.z < 1e-4f) return;
    const float t = (zf - cam.pz) / d.z;
    if (t < 1.0f) return;
    const float wx = cam.px + d.x * t, wy = cam.py + d.y * t;
    const float kf = (cam.dist + zf) / cam.dist * P.ds;          // world per comp px there
    const float groundY = c.O.y + (c.H * 0.5f + std::max(0.0f, P.groundDrop)) * c.k;
    const float X = (wx - cam.cx) / kf + c.travel * 0.06f * P.layerDrift * (row ? 0.6f : 1.0f)
                  + (row ? 7777.0f : 0.0f);
    const float hgt = (groundY - wy) / kf;                       // comp px above the ground
    const float SH = std::max(10.0f, P.skyHeight) * (row ? 1.35f : 1.0f);
    if (hgt > SH * 1.05f) return;
    const float blur = wpCoC(P, zf) / std::max(1e-3f, P.ds);     // comp px
    const float e = 0.8f / std::max(1e-3f, P.ds) + blur;
    const uint32_t sd = c.seed + 101u + (uint32_t)row * 17u;
    float cov = 0.0f, tint = 0.0f, lights = 0.0f;
    for (int tap = -1; tap <= 1; ++tap) {
        const float x = X + (float)tap * e * 0.55f;
        const float cw = SH * 0.36f;
        const float q = x / cw, ci = std::floor(q), fx = q - ci;
        const float h1 = hash2((uint32_t)(int32_t)ci, sd);
        float Hb = SH * (0.30f + 0.70f * h1 * h1);
        if (fx < 0.07f || fx > 0.95f) Hb *= 0.35f;               // an alley between blocks
        const float q2 = x / (cw * 2.7f) + 0.37f, ci2 = std::floor(q2), fx2 = q2 - ci2;
        const float h2 = hash2((uint32_t)(int32_t)ci2, sd + 5u);
        if (h2 > 0.45f && fx2 > 0.2f && fx2 < 0.8f) Hb = std::max(Hb, SH * (0.25f + 0.45f * h2));
        // a stepped crown on the taller ones
        if (h1 > 0.7f && fx > 0.3f && fx < 0.7f) Hb += SH * 0.07f;
        const float cv = smoothstepf(-e, e, Hb - hgt) * smoothstepf(-e, e, hgt + 2.0f);
        cov += cv;
        if (tap == 0) {
            tint = h1;
            if (blur < 6.0f && hgt > 4.0f && hgt < Hb - 6.0f) {
                const float gx = x / 11.0f, gyv = hgt / 15.0f;
                const float lx = gx - std::floor(gx), ly = gyv - std::floor(gyv);
                const float on = hash2((uint32_t)(int32_t)std::floor(gx) * 131u + (uint32_t)(int32_t)std::floor(gyv), sd + 9u);
                if (on > 0.80f && lx > 0.25f && lx < 0.75f && ly > 0.3f && ly < 0.75f)
                    lights = (1.0f - blur / 6.0f) * (0.5f + 0.5f * on);
            }
        }
    }
    cov *= 1.0f / 3.0f;
    if (cov <= 0.001f) return;
    const float fogF = saturate(P.fog * (0.35f + 0.45f * (float)row) * 1.6f);
    float r = P.skyCol.r * (0.82f + 0.3f * tint), g = P.skyCol.g * (0.82f + 0.3f * tint), b = P.skyCol.b * (0.82f + 0.3f * tint);
    const float lay = saturate(hgt / SH);
    r *= 0.85f + 0.3f * lay; g *= 0.85f + 0.3f * lay; b *= 0.85f + 0.3f * lay;
    r = lerpf(r, 1.0f, lights * 0.5f); g = lerpf(g, 0.86f, lights * 0.5f); b = lerpf(b, 0.6f, lights * 0.5f);
    r = lerpf(r, P.fogCol.r, fogF); g = lerpf(g, P.fogCol.g, fogF); b = lerpf(b, P.fogCol.b, fogF);
    A = cov * saturate(P.skyOpacity) * (row ? 0.85f : 1.0f);
    R = r * A; G = g * A; B = b * A;
}

// Near posts that wipe the lens. Premultiplied result.
inline void wpNear(const WpCtx& c, float sx, float sy, float velocity,
                   float& R, float& G, float& B, float& A) {
    const WindowPassParams& P = *c.P;
    R = G = B = A = 0.0f;
    const CamAE& cam = P.cam;
    const float zn = (P.depth - std::max(0.0f, P.postDist)) * P.ds;
    const float u = (sx - cam.cx) / cam.dist, v = (sy - cam.cy) / cam.dist;
    const float dz = u * cam.xz + v * cam.yz + cam.zz;
    if (dz < 1e-4f) return;
    const float t = (zn - cam.pz) / dz;
    if (t < 1.0f) return;
    const float wx = cam.px + (u * cam.xx + v * cam.yx + cam.zx) * t;
    const float wy = cam.py + (u * cam.xy + v * cam.yy + cam.zy) * t;
    const float kn = std::max(0.02f, (cam.dist + zn) / cam.dist) * P.ds;
    const float drift = 1.5f * P.layerDrift;
    const float X = (wx - cam.cx) / kn - c.travel * drift;
    const float Y = (wy - c.O.y) / kn;
    const float sp = std::max(20.0f, P.postSpacing);
    const float blur = wpCoC(P, zn) / std::max(1e-3f, P.ds);   // comp px on that plane
    const float aa = 0.8f / std::max(1e-3f, P.ds);
    const float mb = std::fabs(velocity) * drift * saturate(P.shutter) * P.frameDur;
    const float eX = aa + blur * 2.0f + mb;
    const float q = X / sp + 0.5f, ci = std::floor(q);
    const float dx = (q - ci - 0.5f) * sp;                          // from the post centre
    const float hw = std::max(1.0f, P.postWidth * 0.5f);
    const float pc = saturate((hw + eX * 0.5f - std::fabs(dx)) / eX) * std::min(1.0f, 2.0f * hw / eX);
    float cov = pc;
    float tone = 0.78f + 0.5f * clampf(dx / (hw + eX * 0.5f), -1.0f, 1.0f) * (c.Lu >= 0.0f ? 1.0f : -1.0f);
    if (P.braces) {
        // one diagonal per bay, alternating, like scaffold bracing
        const float q2 = X / sp, c2 = std::floor(q2), fx = q2 - c2;
        const float bh = sp * 1.25f;
        const float dir = (((int)c2) & 1) ? 1.0f : -1.0f;
        const float yl = Y - dir * (fx - 0.5f) * bh;
        const float ym = (yl / (bh * 1.6f) + 0.5f);
        const float yy = (ym - std::floor(ym) - 0.5f) * bh * 1.6f;
        const float cosA = sp / std::sqrt(sp * sp + bh * bh);
        const float bwid = hw * 0.55f;
        const float eB = aa + blur * 2.0f + mb * (bh / std::sqrt(sp * sp + bh * bh));
        const float dd = std::fabs(yy) * cosA;
        const float bc = saturate((bwid + eB * 0.5f - dd) / eB) * std::min(1.0f, 2.0f * bwid / eB);
        if (bc > cov) tone = lerpf(tone, 0.7f, saturate(bc - cov));
        cov = 1.0f - (1.0f - cov) * (1.0f - bc);
        // a ledger tube near the bottom of frame ties the bays together
        const float ly = Y - c.H * 0.36f;
        const float eL = aa + blur * 2.0f;
        const float lc = saturate((bwid + eL * 0.5f - std::fabs(ly)) / eL) * std::min(1.0f, 2.0f * bwid / eL);
        cov = 1.0f - (1.0f - cov) * (1.0f - lc);
    }
    if (cov <= 0.001f) return;
    A = cov * saturate(P.postOpacity);
    R = P.postCol.r * tone * A; G = P.postCol.g * tone * A; B = P.postCol.b * tone * A;
}

/* ------------------------------------------------------ directional blur */

// Box blur of length `len` px along (dx, dy), unit vector. Bilinear taps.
inline void wpDirBlur(Plane& p, float dx, float dy, float len) {
    if (len < 1.0f || p.w <= 0 || p.h <= 0) return;
    if (std::fabs(dy) * len < 0.75f) { boxBlurH(p, std::max(1, (int)(len * 0.5f + 0.5f))); return; }
    const int taps = std::min(48, std::max(3, (int)(len + 0.5f) | 1));
    const Plane src = p;
    const int w = p.w, h = p.h;
#pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        float* out = p.row(y);
        for (int x = 0; x < w; ++x) {
            float sum = 0.0f;
            for (int k = 0; k < taps; ++k) {
                const float o = ((float)k / (float)(taps - 1) - 0.5f) * len;
                const float fx = clampf((float)x + dx * o, 0.0f, (float)(w - 1));
                const float fy = clampf((float)y + dy * o, 0.0f, (float)(h - 1));
                const int x0 = (int)fx, y0 = (int)fy;
                const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
                const float ax = fx - (float)x0, ay = fy - (float)y0;
                const float* r0 = src.row(y0); const float* r1 = src.row(y1);
                sum += lerpf(lerpf(r0[x0], r0[x1], ax), lerpf(r1[x0], r1[x1], ax), ay);
            }
            out[x] = sum / (float)taps;
        }
    }
}

/* ---------------------------------------------------------------- render */

// Velocity of the slab along its axis in comp px / second. Progress mode has no
// clock of its own, so Speed stands in as the velocity the blur assumes.
inline float wpVelocity(const WindowPassParams& P) { return P.speed; }

// Where the slab's centre lands on screen (buffer px); for guards and the UI.
inline bool wpSlabCentreScreen(const WindowPassParams& P, float& sx, float& sy) {
    WpCtx c; wpBuildCtx(P, c);
    const P3 p = g3Project(P.cam, c.O + c.U * (c.travel * c.k));
    sx = p.x; sy = p.y;
    return p.ok;
}

/*
 * Fill R,G,B,A (premultiplied, w*h) with the far skyline, the slab and the near
 * posts. Deterministic and independent of thread count: every pixel is a pure
 * function of the parameters.
 */
inline void renderWindowPass(const WindowPassParams& P, int w, int h,
                             Plane& R, Plane& G, Plane& B, Plane& A) {
    if (w <= 0 || h <= 0) return;
    WpCtx c; wpBuildCtx(P, c);
    Plane sR, sG, sB, sA;
    sR.init(w, h); sG.init(w, h); sB.init(w, h); sA.init(w, h);
    std::vector<int> ids((size_t)w * h, 0);
    // ---- slab layer, one ray per pixel
#pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < h; ++y) {
        const size_t o = (size_t)y * w;
        for (int x = 0; x < w; ++x) {
            const WpHit hit = wpSlabSample(c, (float)x + 0.5f, (float)y + 0.5f);
            sR.v[o + x] = hit.r; sG.v[o + x] = hit.g; sB.v[o + x] = hit.b; sA.v[o + x] = hit.a;
            ids[o + x] = hit.id;
        }
    }
    // ---- wherever two different things meet, take four more rays
    {
        Plane eR = sR, eG = sG, eB = sB, eA = sA;
        static const float kOff[4][2] = { { -0.375f, -0.125f }, { 0.125f, -0.375f },
                                          { 0.375f, 0.125f }, { -0.125f, 0.375f } };
#pragma omp parallel for schedule(dynamic, 8)
        for (int y = 0; y < h; ++y) {
            const size_t o = (size_t)y * w;
            for (int x = 0; x < w; ++x) {
                const int me = ids[o + x];
                const bool edge = (x > 0 && ids[o + x - 1] != me) || (x < w - 1 && ids[o + x + 1] != me) ||
                                  (y > 0 && ids[o + x - w] != me) || (y < h - 1 && ids[o + x + w] != me);
                if (!edge) continue;
                float r = 0, g = 0, b = 0, a = 0;
                for (int k = 0; k < 4; ++k) {
                    const WpHit hit = wpSlabSample(c, (float)x + 0.5f + kOff[k][0], (float)y + 0.5f + kOff[k][1]);
                    r += hit.r; g += hit.g; b += hit.b; a += hit.a;
                }
                eR.v[o + x] = r * 0.25f; eG.v[o + x] = g * 0.25f; eB.v[o + x] = b * 0.25f; eA.v[o + x] = a * 0.25f;
            }
        }
        sR.v.swap(eR.v); sG.v.swap(eG.v); sB.v.swap(eB.v); sA.v.swap(eA.v);
    }
    // ---- motion blur along the projected travel axis
    const float vel = wpVelocity(P);
    if (P.shutter > 0.001f && std::fabs(vel) > 0.5f) {
        const P3 p0 = g3Project(P.cam, c.O + c.U * (c.travel * c.k));
        const P3 p1 = g3Project(P.cam, c.O + c.U * ((c.travel + 20.0f) * c.k));
        if (p0.ok && p1.ok) {
            const float vx = (p1.x - p0.x) / 20.0f, vy = (p1.y - p0.y) / 20.0f;
            const float per = std::sqrt(vx * vx + vy * vy);
            const float len = std::min(400.0f * P.ds, std::fabs(vel) * saturate(P.shutter) * P.frameDur * per);
            if (len >= 1.0f && per > 1e-5f) {
                wpDirBlur(sR, vx / per, vy / per, len); wpDirBlur(sG, vx / per, vy / per, len);
                wpDirBlur(sB, vx / per, vy / per, len); wpDirBlur(sA, vx / per, vy / per, len);
            }
        }
    }
    // ---- depth of field on the slab layer
    {
        const float sig = wpCoC(P, P.depth * P.ds) * 0.5f;
        if (sig >= 0.5f) { blurPlane(sR, sig); blurPlane(sG, sig); blurPlane(sB, sig); blurPlane(sA, sig); }
    }
    // ---- far, slab, near: back to front
    const bool drawFar = P.skyOpacity > 0.001f, drawNear = P.postOpacity > 0.001f;
#pragma omp parallel for schedule(dynamic, 8)
    for (int y = 0; y < h; ++y) {
        const size_t o = (size_t)y * w;
        for (int x = 0; x < w; ++x) {
            float r = 0, g = 0, b = 0, a = 0;
            const float fx = (float)x + 0.5f, fy = (float)y + 0.5f;
            const float sa = saturate(sA.v[o + x]);
            if (drawFar && sa < 0.999f) {
                for (int row = 1; row >= 0; --row) {
                    float lr, lg, lb, la;
                    wpFar(c, fx, fy, row, lr, lg, lb, la);
                    r = lr + r * (1.0f - la); g = lg + g * (1.0f - la);
                    b = lb + b * (1.0f - la); a = la + a * (1.0f - la);
                }
            }
            r = sR.v[o + x] + r * (1.0f - sa); g = sG.v[o + x] + g * (1.0f - sa);
            b = sB.v[o + x] + b * (1.0f - sa); a = sa + a * (1.0f - sa);
            if (drawNear) {
                float lr, lg, lb, la;
                wpNear(c, fx, fy, vel, lr, lg, lb, la);
                r = lr + r * (1.0f - la); g = lg + g * (1.0f - la);
                b = lb + b * (1.0f - la); a = la + a * (1.0f - la);
            }
            R.v[o + x] = r; G.v[o + x] = g; B.v[o + x] = b; A.v[o + x] = a;
        }
    }
}

} // namespace ztfx

#endif // ZTFX_WINDOWPASS3D_H
