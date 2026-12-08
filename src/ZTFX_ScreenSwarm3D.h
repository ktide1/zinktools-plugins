/*
 * ZTFX_ScreenSwarm3D.h — a swarm of solid handheld devices with live screens.
 *
 * From the device-swarm section of an anime-in-3D edit: on black, hundreds of
 * old phones, handheld TVs and walkie-talkies tumble through space under a warm
 * key and a violet rim; one hero device at a time swings up to the lens with
 * footage playing on its screen; the swarm scatters and finally arranges itself
 * into a formation across the frame.
 *
 * ZT Sprite Swarm scatters flat copies of a layer, ZT Spell Cards is a ring of
 * flat glowing cards, ZT Card Orbit is cards on an orbit. None of them models a
 * SOLID object. The whole read of this shot is that the things have thickness:
 * a device turning edge-on shows a lit side wall instead of vanishing, and the
 * screen is a rectangle set into a body rather than the body itself.
 *
 * HOW A DEVICE IS DRAWN
 *
 *   Each device is ray-cast, not rasterised. The body is an exact rounded-rect
 *   prism (two caps, four flat walls, four quarter-cylinder corners) and the
 *   antennas, knobs and hinge are capped cylinders; every pixel takes the
 *   nearest hit, so the faces of one device order themselves with no sorting
 *   and the screen texture is perspective-correct at every pixel with no
 *   subdivision. Keys, bezel, dial rings and speaker slots are 2D distance
 *   fields on the front cap that tilt the shading normal, which is what makes
 *   them catch the two lights like raised plastic.
 *
 *   Devices are drawn back to front, each into its own tile. The tile is blurred
 *   by the device's own circle of confusion and composited ONCE (guide gotcha
 *   17), so a defocused near device is a large soft shape that still occludes
 *   what is behind it, and the hero in focus stays the sharpest thing on screen.
 *
 *   Screens sample a mip pyramid of the source layer at the level that matches
 *   the screen's size on the picture. A 12-pixel screen showing a 1920-wide
 *   frame without that is pure shimmer.
 *
 * COORDINATES are ZTFX_CamAE's: buffer pixels, +y down, +z away from the viewer.
 * A device's own frame has x right, y toward its top and z out of its face, with
 * the body spanning y = -1..1.
 */

#ifndef ZTFX_SCREENSWARM3D_H
#define ZTFX_SCREENSWARM3D_H

#include "ZTFX_Geo3D.h"

namespace ztfx {

/* ------------------------------------------------------- screen textures */

// A mip pyramid over a source image. Level 0 may point straight at the caller's
// pixels (no copy) or be a reduced copy, see swBuildTex.
struct SwTex {
    std::vector<std::vector<PF_Pixel> > store;
    std::vector<Img> lv;
    bool valid() const { return !lv.empty() && lv[0].w > 0 && lv[0].h > 0; }
};

inline void swHalve(const Img& s, std::vector<PF_Pixel>& buf, Img& d) {
    d.w = std::max(1, s.w / 2);
    d.h = std::max(1, s.h / 2);
    buf.resize((size_t)d.w * d.h);
    d.base = buf.data();
    d.rowbytes = (int)(d.w * sizeof(PF_Pixel));
    for (int y = 0; y < d.h; ++y) {
        const PF_Pixel* r0 = s.row(std::min(y * 2, s.h - 1));
        const PF_Pixel* r1 = s.row(std::min(y * 2 + 1, s.h - 1));
        PF_Pixel* o = d.row(y);
        for (int x = 0; x < d.w; ++x) {
            const int x0 = std::min(x * 2, s.w - 1), x1 = std::min(x * 2 + 1, s.w - 1);
            o[x].alpha = (A_u_char)((r0[x0].alpha + r0[x1].alpha + r1[x0].alpha + r1[x1].alpha + 2) >> 2);
            o[x].red   = (A_u_char)((r0[x0].red   + r0[x1].red   + r1[x0].red   + r1[x1].red   + 2) >> 2);
            o[x].green = (A_u_char)((r0[x0].green + r0[x1].green + r1[x0].green + r1[x1].green + 2) >> 2);
            o[x].blue  = (A_u_char)((r0[x0].blue  + r0[x1].blue  + r1[x0].blue  + r1[x1].blue  + 2) >> 2);
        }
    }
}

/*
 * Build the pyramid. With skip == 0 level 0 REFERENCES src, which must then
 * outlive the texture (true for the input and for a layer held for the whole of
 * Render). With skip >= 1 level 0 is src halved that many times and owned here,
 * so the caller may check the source back in immediately; that is how the
 * time-staggered copies are kept cheap.
 */
inline void swBuildTex(SwTex& T, const Img& src, int skip) {
    T.store.clear(); T.lv.clear();
    if (!src.base || src.w <= 0 || src.h <= 0) return;
    T.store.reserve(20); T.lv.reserve(20);
    Img cur = src;
    for (int k = 0; k < skip && std::max(cur.w, cur.h) > 8; ++k) {
        T.store.push_back(std::vector<PF_Pixel>());
        Img d; swHalve(cur, T.store.back(), d);
        cur = d;
    }
    T.lv.push_back(cur);
    while (std::max(cur.w, cur.h) > 2 && T.lv.size() < 14) {
        T.store.push_back(std::vector<PF_Pixel>());
        Img d; swHalve(cur, T.store.back(), d);
        T.lv.push_back(d);
        cur = d;
    }
}

// Trilinear lookup, uv in 0..1, rgb out in 0..1 already multiplied by alpha (a
// transparent part of a screen source shows as an unlit screen).
inline void swSample(const SwTex& T, float u, float v, float lod, float rgb[3]) {
    const int n = (int)T.lv.size();
    lod = clampf(lod, 0.0f, (float)(n - 1));
    const int l0 = (int)lod;
    const float f = lod - (float)l0;
    float a[4];
    const Img& i0 = T.lv[l0];
    sampleBilinear(i0, u * (float)i0.w - 0.5f, v * (float)i0.h - 0.5f, a);
    if (f > 0.02f && l0 + 1 < n) {
        float b[4];
        const Img& i1 = T.lv[l0 + 1];
        sampleBilinear(i1, u * (float)i1.w - 0.5f, v * (float)i1.h - 0.5f, b);
        for (int k = 0; k < 4; ++k) a[k] = lerpf(a[k], b[k], f);
    }
    const float al = a[0] * (1.0f / (255.0f * 255.0f));
    rgb[0] = a[1] * al; rgb[1] = a[2] * al; rgb[2] = a[3] * al;
}

/* ----------------------------------------------------------- quaternions */

struct SwQ { float w = 1, x = 0, y = 0, z = 0; };

inline SwQ swQAxis(const V3& axis, float ang) {
    const V3 k = g3Norm(axis);
    const float s = std::sin(ang * 0.5f);
    SwQ q; q.w = std::cos(ang * 0.5f); q.x = k.x * s; q.y = k.y * s; q.z = k.z * s;
    return q;
}
inline SwQ swQMul(const SwQ& a, const SwQ& b) {
    SwQ q;
    q.w = a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z;
    q.x = a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y;
    q.y = a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x;
    q.z = a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w;
    return q;
}
inline V3 swQRot(const SwQ& q, const V3& v) {
    const V3 u(q.x, q.y, q.z);
    const V3 t = g3Cross(u, v) * 2.0f;
    return v + t * q.w + g3Cross(u, t);
}
// Shortest-path slerp between two FIXED orientations. Never feed this a
// continuously spinning input: the shortest path flips when the two pass
// antipodal and the device pops. swBuildDevices keeps both ends constant and
// unwinds the tumble as an angle instead.
inline SwQ swQSlerp(const SwQ& a, SwQ b, float t) {
    float d = a.w*b.w + a.x*b.x + a.y*b.y + a.z*b.z;
    if (d < 0.0f) { d = -d; b.w = -b.w; b.x = -b.x; b.y = -b.y; b.z = -b.z; }
    float ka = 1.0f - t, kb = t;
    if (d < 0.9995f) {
        const float th = std::acos(clampf(d, -1.0f, 1.0f));
        const float is = 1.0f / std::sin(th);
        ka = std::sin((1.0f - t) * th) * is;
        kb = std::sin(t * th) * is;
    }
    SwQ q;
    q.w = a.w*ka + b.w*kb; q.x = a.x*ka + b.x*kb;
    q.y = a.y*ka + b.y*kb; q.z = a.z*ka + b.z*kb;
    const float l = std::sqrt(q.w*q.w + q.x*q.x + q.y*q.y + q.z*q.z);
    if (l > 1e-6f) { q.w /= l; q.x /= l; q.y /= l; q.z /= l; }
    return q;
}
// Quaternion of the rotation whose columns are the orthonormal vectors X, Y, Z.
inline SwQ swQFromBasis(const V3& X, const V3& Y, const V3& Z) {
    SwQ q;
    const float tr = X.x + Y.y + Z.z;
    if (tr > 0.0f) {
        const float s = std::sqrt(tr + 1.0f) * 2.0f;
        q.w = 0.25f * s; q.x = (Y.z - Z.y) / s; q.y = (Z.x - X.z) / s; q.z = (X.y - Y.x) / s;
    } else if (X.x > Y.y && X.x > Z.z) {
        const float s = std::sqrt(1.0f + X.x - Y.y - Z.z) * 2.0f;
        q.w = (Y.z - Z.y) / s; q.x = 0.25f * s; q.y = (Y.x + X.y) / s; q.z = (Z.x + X.z) / s;
    } else if (Y.y > Z.z) {
        const float s = std::sqrt(1.0f + Y.y - X.x - Z.z) * 2.0f;
        q.w = (Z.x - X.z) / s; q.x = (Y.x + X.y) / s; q.y = 0.25f * s; q.z = (Z.y + Y.z) / s;
    } else {
        const float s = std::sqrt(1.0f + Z.z - X.x - Y.y) * 2.0f;
        q.w = (X.y - Y.x) / s; q.x = (Z.x + X.z) / s; q.y = (Z.y + Y.z) / s; q.z = 0.25f * s;
    }
    return q;
}

/* ------------------------------------------------------------ parameters */

enum { SW_DRIFT = 1, SW_VORTEX, SW_BURST, SW_STREAM };
enum { SW_ROW = 1, SW_GRID, SW_ARC, SW_RING };
enum { SW_CANDYBAR = 0, SW_FLIP, SW_TV, SW_RADIO };
enum { SW_PLAY_AUTO = 1, SW_PLAY_PROGRESS, SW_PLAY_LOOP };

struct ScreenSwarmParams {
    CamAE cam;
    float ds = 1.0f;                 // buffer px per comp px

    float progress = 0.0f;           // 0..1, already resolved (swResolveProgress)
    float time = 0.0f;               // motion clock, seconds x Motion Speed

    /* swarm */
    int   behaviour = SW_DRIFT;
    float cx = 960, cy = 540;        // swarm centre, buffer px
    float volW = 1.3f, volH = 1.3f;  // volume size, fractions of the frame
    float flow = 60.0f;              // px/s
    float vortexTilt = 20.0f;        // degrees
    float burstX = 960, burstY = 540;
    float burstLen = 0.18f;          // fraction of Progress the burst takes
    float tumble = 70.0f;            // deg/s
    float faceCam = 0.35f;

    /* depth layers: counts, and depths as fractions of the camera distance */
    int   nFar = 240, nMid = 100, nNear = 14;
    float farDepth = 0.85f, midDepth = 0.10f, nearDepth = -0.42f;
    float thick = 0.45f;

    /* devices */
    float devSize = 110.0f;          // full height, px at the layer plane
    float sizeVar = 0.35f;
    float mix[4] = { 0.40f, 0.20f, 0.20f, 0.20f };
    float antennas = 0.6f;
    float detail = 1.0f;
    float colA[3] = { 0.20f, 0.20f, 0.24f };
    float colB[3] = { 0.80f, 0.78f, 0.86f };
    float colC[3] = { 0.62f, 0.14f, 0.18f };

    /* screens: tex[source][time slot]; [0][0] is the input layer */
    const SwTex* tex[4][3] = { { nullptr, nullptr, nullptr }, { nullptr, nullptr, nullptr },
                               { nullptr, nullptr, nullptr }, { nullptr, nullptr, nullptr } };
    float screensOn = 0.9f;
    float bright = 1.2f;
    float cropVar = 0.6f;
    float glass = 0.5f;
    float glow = 0.6f;
    float bloom = 0.35f;

    /* hero */
    int   heroCount = 3;
    float heroX = 1229, heroY = 626;
    float heroSize = 0.95f;          // fraction of frame height
    float heroTravel = 0.30f;        // fraction of each turn spent flying in/out
    float heroOvershoot = 0.12f;
    float heroSwing = 0.25f;         // arc of the path, fraction of frame height
    float heroSpin = 270.0f;         // degrees unwound on the way in
    float heroTilt = -24.0f;         // parked roll, degrees
    bool  heroAlternate = true;
    int   heroStyle = 5;             // 0 by seed, 1..4 fixed, 5 cycle
    int   heroSource = 4;            // 0..3 fixed source, 4 cycle
    float heroFill = 0.0f;           // 0..1 hero screen fills the frame

    /* assemble */
    float assemble = 0.0f;
    float autoFrom = 0.80f;          // >= 1 disables
    int   formation = SW_RING;
    int   formCount = 22;
    float formX = 960, formY = 540;
    float formWidth = 0.86f;         // fraction of frame width
    int   formRows = 3;
    float arcBend = 120.0f;
    float loose = 0.55f;
    float dismiss = 1.0f;

    /* lighting */
    float keyAngle = -1.05f;         // radians, AE angle convention (0 = up)
    float keyCol[3] = { 1.0f, 0.56f, 0.36f };
    float keyInt = 1.6f;
    float rimCol[3] = { 0.52f, 0.36f, 1.0f };
    float rimInt = 2.4f;
    float ambient = 0.10f;
    float spec = 0.9f;

    /* lens */
    float fog = 0.30f;
    float fogCol[3] = { 0.02f, 0.01f, 0.05f };
    bool  dof = true;
    float focus = 0.0f;              // fraction of camera distance from the layer plane
    float blur = 3.0f;               // px
    bool  followHero = true;

    uint32_t seed = 7;
};

inline float swResolveProgress(int mode, float progressParam, float seconds, float duration) {
    const float d = std::max(0.05f, duration);
    if (mode == SW_PLAY_PROGRESS) return saturate(progressParam);
    if (mode == SW_PLAY_LOOP) return fractf(seconds / d);
    return saturate(seconds / d);
}

/* ---------------------------------------------------------- device model */

struct SwStyleDef {
    float a, c, r;               // half width, half thickness, corner radius
    float scx, scy, shw, shh;    // screen centre and half size
    float srad, bezel;           // screen corner radius, bezel width
};
inline SwStyleDef swStyle(int s) {
    switch (s & 3) {
        case SW_CANDYBAR: { const SwStyleDef d = { 0.46f, 0.11f, 0.14f, 0.0f, 0.36f, 0.33f, 0.37f, 0.04f, 0.045f }; return d; }
        case SW_FLIP:     { const SwStyleDef d = { 0.50f, 0.13f, 0.20f, 0.0f, 0.50f, 0.36f, 0.32f, 0.05f, 0.050f }; return d; }
        case SW_TV:       { const SwStyleDef d = { 0.58f, 0.20f, 0.10f, 0.0f, 0.42f, 0.43f, 0.32f, 0.08f, 0.085f }; return d; }
        default:          { const SwStyleDef d = { 0.42f, 0.22f, 0.08f, 0.0f, 0.56f, 0.31f, 0.20f, 0.03f, 0.055f }; return d; }
    }
}

struct SwDev {
    V3    pos;
    SwQ   q;
    float size = 60.0f;          // world units per device unit (half the height)
    int   style = 0;
    int   layer = 0;             // 0 far, 1 mid, 2 near
    float depth = 1.0f;          // along the camera axis
    float coc = 0.0f;            // blur radius, px
    float alpha = 1.0f;
    float hero = 0.0f;           // 0..1 how far into its hero move
    float fill = 0.0f;           // 0..1 screen-fills-frame
    int   heroIndex = -1;
    int   member = -1;           // formation slot, -1 if none
    int   src = 0, slot = 0;
    float zoom = 1.0f, offU = 0.5f, offV = 0.5f;
    bool  screenOn = true;
    bool  antenna = false;
    int   colour = 0;
    uint32_t hs = 0;
};

struct SwScene {
    float heroPresence = 0.0f;
    float heroDepth = 0.0f;
    float focusDepth = 1000.0f;
    float assemble = 0.0f;
    int   activeHero = -1;
};

inline float swEaseBack(float x, float overshoot) {
    x = saturate(x);
    const float c1 = overshoot * 17.0f, c3 = c1 + 1.0f;
    const float m = x - 1.0f;
    return 1.0f + c3 * m * m * m + c1 * m * m;
}

// Where formation slot m of n sits (offset from the formation centre, world
// units on the layer plane), the roll that follows the formation's line, and
// the room each device has across its width.
inline void swFormation(const ScreenSwarmParams& P, int m, int n, float W, float tm,
                        float& ox, float& oy, float& roll, float& pitch) {
    const float width = std::max(8.0f, P.formWidth * W);
    const float u = ((float)m + 0.5f) / (float)n;
    roll = 0.0f;
    switch (P.formation) {
        case SW_GRID: {
            const int rows = std::max(1, std::min(P.formRows, n));
            const int cols = (n + rows - 1) / rows;
            pitch = width / (float)cols;
            const int r = m / cols, c = m % cols;
            const int inRow = (r == rows - 1) ? (n - cols * (rows - 1)) : cols;
            ox = ((float)c + 0.5f - (float)inRow * 0.5f) * pitch;
            oy = ((float)r + 0.5f - (float)rows * 0.5f) * pitch * 2.1f;
        } break;
        case SW_ARC: {
            const float bend = clampf(P.arcBend, 2.0f, 340.0f) * kPI / 180.0f;
            const float rad = width / (2.0f * std::sin(std::min(bend, kPI) * 0.5f));
            const float a = (u - 0.5f) * bend;
            pitch = rad * bend / (float)n;
            ox = rad * std::sin(a);
            oy = rad * (1.0f - std::cos(a)) - rad * (1.0f - std::cos(bend * 0.5f)) * 0.5f;
            roll = a;
        } break;
        case SW_RING: {
            const float a = u * 2.0f * kPI + tm * 0.10f;
            const float rx = width * 0.5f, ry = width * 0.5f * 0.50f;
            pitch = 2.0f * kPI * std::sqrt((rx * rx + ry * ry) * 0.5f) / (float)n;
            ox = rx * std::cos(a);
            oy = ry * std::sin(a);
            roll = std::sin(a) * 0.35f * (std::cos(a) > 0 ? 1.0f : -1.0f);
        } break;
        default: {
            pitch = width / (float)n;
            ox = (u - 0.5f) * width;
            oy = 0.0f;
        } break;
    }
}

/*
 * Every device's pose for this frame. Closed-form in (progress, time, seed,
 * index): no state, so scrubbing and multi-machine renders agree.
 */
inline void swBuildDevices(const ScreenSwarmParams& P, int w, int h,
                           std::vector<SwDev>& out, SwScene& sc) {
    out.clear();
    const float W = (float)w, H = (float)h;
    const float dist = std::max(1.0f, P.cam.dist);
    const float DEG = kPI / 180.0f;
    const int nFar = std::max(0, std::min(P.nFar, 800));
    const int nMid = std::max(0, std::min(P.nMid, 400));
    const int nNear = std::max(0, std::min(P.nNear, 100));
    const int n = nFar + nMid + nNear;
    if (n <= 0) return;
    const float p = saturate(P.progress);
    const float tm = P.time;

    const V3 eye(P.cam.px, P.cam.py, P.cam.pz);
    const V3 camX(P.cam.xx, P.cam.xy, P.cam.xz);
    const V3 camY(P.cam.yx, P.cam.yy, P.cam.yz);
    const V3 camZ(P.cam.zx, P.cam.zy, P.cam.zz);

    /* --- the show: assemble amount and whose hero turn it is --- */
    const float aF = P.autoFrom < 0.999f ? saturate(P.autoFrom) : 1.0f;
    float A = saturate(P.assemble);
    if (aF < 1.0f) A = std::max(A, saturate((p - aF) / std::max(0.02f, 1.0f - aF)));
    sc.assemble = A;

    const int nHero = std::max(0, std::min(P.heroCount, 8));
    float w0 = 0.03f;
    if (P.behaviour == SW_BURST) w0 = std::max(w0, saturate(P.burstLen) * 0.8f);
    float w1 = aF < 1.0f ? aF - 0.04f : 0.97f;
    if (w1 < w0 + 0.05f) w1 = w0 + 0.05f;
    const float turn = nHero > 0 ? (w1 - w0) / (float)nHero : 1.0f;
    const float fill = saturate(P.heroFill);
    const int fillHero = nHero > 0
        ? std::max(0, std::min(nHero - 1, (int)std::floor((p - w0) / turn))) : -1;
    float heroE[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    int heroDev[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    for (int k = 0; k < nHero; ++k) {
        const float u = (p - (w0 + turn * (float)k)) / turn;
        const float tr = clampf(P.heroTravel, 0.05f, 0.5f);
        float e = 0.0f;
        if (u > 0.0f && u < 1.0f) {
            if (u < tr) e = swEaseBack(u / tr, P.heroOvershoot);
            else if (u > 1.0f - tr) e = 1.0f - smoothstepf(0.0f, 1.0f, (u - (1.0f - tr)) / tr);
            else e = 1.0f;
        }
        if (k == fillHero) e = lerpf(e, 1.0f, smoothstepf(0.0f, 0.18f, fill));
        heroE[k] = e;
        // heroes come out of the mid layer, so the move starts from the crowd
        // (evenly strided from one hashed start, so no two heroes share a device)
        const uint32_t hk = P.seed * 747796405u + 2891336453u;
        if (nMid > 0) {
            const int stride = std::max(1, nMid / nHero);
            heroDev[k] = nFar + (((int)(hash1(hk) * (float)nMid)) + k * stride) % nMid;
        } else {
            const int stride = std::max(1, n / nHero);
            heroDev[k] = (((int)(hash1(hk) * (float)n)) + k * stride) % n;
        }
    }

    const int nForm = std::max(0, std::min(P.formCount, n));
    const V3 formC = g3Anchor(P.cam, P.formX, P.formY, 0.0f);

    // Burst: everything leaves one point and decelerates into its drift place.
    const float burstB = P.behaviour == SW_BURST
        ? saturate(p / std::max(0.01f, P.burstLen)) : 1.0f;
    const V3 burstO = g3Anchor(P.cam, P.burstX, P.burstY, 0.0f);

    const float tl = P.vortexTilt * DEG;
    const V3 vE0(1, 0, 0), vE1(0, std::cos(tl), std::sin(tl)), vAx(0, -std::sin(tl), std::cos(tl));

    float mixSum = 0.0f;
    for (int k = 0; k < 4; ++k) mixSum += std::max(0.0f, P.mix[k]);

    int avail[4]; int nAvail = 0;
    for (int k = 0; k < 4; ++k) if (P.tex[k][0] && P.tex[k][0]->valid()) avail[nAvail++] = k;

    sc.heroPresence = 0.0f; sc.heroDepth = dist; sc.activeHero = -1;
    out.reserve((size_t)n);

    for (int i = 0; i < n; ++i) {
        const uint32_t s = P.seed * 2654435761u + (uint32_t)i * 40503u + 977u;
        float hh[16];
        for (int k = 0; k < 16; ++k) hh[k] = hash1(s + (uint32_t)k * 7919u);

        SwDev d;
        d.hs = s;
        d.layer = i < nFar ? 0 : (i < nFar + nMid ? 1 : 2);
        const float layerZ = (d.layer == 0 ? P.farDepth : (d.layer == 1 ? P.midDepth : P.nearDepth));
        float z0 = (layerZ + (hh[0] - 0.5f) * P.thick) * dist;
        z0 = std::max(z0, -0.80f * dist);

        // style from the mix weights
        d.style = SW_CANDYBAR;
        if (mixSum > 1e-4f) {
            float r = hh[1] * mixSum;
            for (int k = 0; k < 4; ++k) {
                const float wk = std::max(0.0f, P.mix[k]);
                if (r < wk || k == 3) { d.style = k; break; }
                r -= wk;
            }
            // k == 3 fallthrough may land on a zero weight: walk back to a used one
            while (d.style > 0 && P.mix[d.style] <= 0.0f) --d.style;
        }
        d.antenna = hh[2] < P.antennas;
        d.colour = hh[3] < 0.40f ? 0 : (hh[3] < 0.75f ? 1 : 2);
        d.screenOn = hh[4] < P.screensOn;

        int heroK = -1;
        for (int k = 0; k < nHero; ++k) if (heroDev[k] == i) { heroK = k; break; }
        d.heroIndex = heroK;
        if (heroK >= 0) {
            static const int cyc[4] = { SW_RADIO, SW_CANDYBAR, SW_TV, SW_FLIP };
            if (P.heroStyle >= 1 && P.heroStyle <= 4) d.style = P.heroStyle - 1;
            else if (P.heroStyle == 5) d.style = cyc[heroK & 3];
            d.screenOn = true;
            d.antenna = true;
        }
        const SwStyleDef st = swStyle(d.style);

        float size = 0.5f * P.devSize * (1.0f + P.sizeVar * (hh[5] * 2.0f - 1.0f) * 0.9f);
        size = std::max(2.0f * P.ds, size);

        // formation membership: mid layer first, so the formation is built out
        // of the devices that are already at a readable size
        const int rank = d.layer == 1 ? (i - nFar) : (d.layer == 0 ? nMid + i : i);
        d.member = rank < nForm ? rank : -1;
        const bool special = heroK >= 0 || d.member >= 0;

        /* --- home position in the swarm --- */
        const float kz = std::max(0.12f, (dist + z0) / dist);     // frustum widening
        const float halfW = 0.5f * P.volW * W * kz, halfH = 0.5f * P.volH * H * kz;
        float vis = 1.0f;
        V3 pos;
        const float wob = std::sin(tm * (0.4f + hh[6]) + hh[7] * 6.28f);
        if (P.behaviour == SW_VORTEX) {
            const float rho = std::sqrt(hh[8]) ;
            const float rpx = std::max(40.0f * P.ds, rho * 0.5f * P.volW * W);
            const float om = P.flow / (rpx + 0.12f * P.volW * W);
            const float th = hh[9] * 6.2831853f + om * tm;
            const float ell = (P.volH * H) / std::max(1.0f, P.volW * W);
            pos = V3(P.cx, P.cy, 0) + vE0 * (rpx * kz * std::cos(th))
                + vE1 * (rpx * kz * ell * std::sin(th)) + vAx * (z0 + wob * 0.03f * dist);
        } else if (P.behaviour == SW_STREAM) {
            const float zA = (P.farDepth + P.thick * 0.5f) * dist, zB = -1.06f * dist;
            const float span = std::max(10.0f, zA - zB);
            const float f = fractf(hh[0] + P.flow * 4.0f * tm / span);
            const float z = zA - f * span;
            // world-fixed lanes, so a device flies straight past the lens
            pos = V3(P.cx + (hh[8] - 0.5f) * P.volW * W * 1.4f,
                     P.cy + (hh[9] - 0.5f) * P.volH * H * 1.4f, z);
            vis = smoothstepf(0.0f, 0.08f, f);
        } else {
            // Drift (also the resting place Burst decelerates into): each device
            // wanders on its own heading and wraps inside the volume, fading at
            // the wrap so nothing pops.
            const float ang = hh[10] * 6.2831853f;
            const float spd = P.flow * (0.35f + 0.9f * hh[11]);
            const float ux = fractf(hh[8] + std::cos(ang) * spd * tm / std::max(1.0f, P.volW * W));
            const float uy = fractf(hh[9] + std::sin(ang) * spd * tm / std::max(1.0f, P.volH * H));
            pos = V3(P.cx + (ux * 2.0f - 1.0f) * halfW, P.cy + (uy * 2.0f - 1.0f) * halfH,
                     z0 + wob * 0.03f * dist);
            vis = smoothstepf(0.0f, 0.04f, ux) * smoothstepf(1.0f, 0.96f, ux)
                * smoothstepf(0.0f, 0.04f, uy) * smoothstepf(1.0f, 0.96f, uy);
            if (P.behaviour == SW_BURST) {
                const float b = saturate(burstB * 1.35f - hh[12] * 0.35f);
                const float e = 1.0f - (1.0f - b) * (1.0f - b) * (1.0f - b);
                pos = g3Lerp(burstO, pos, e);
                size *= smoothstepf(0.0f, 0.25f, b);
                vis *= smoothstepf(0.0f, 0.06f, b);
            }
        }

        /* --- orientation: a resting pose plus a tumble about the device's own
               axis. Both blend targets below are constants, and the tumble is
               unwound as an ANGLE, so nothing ever pops. --- */
        const SwQ qFace = swQMul(swQAxis(V3(0, 0, 1), (hh[13] - 0.5f) * 2.2f),
                          swQMul(swQAxis(V3(0, 1, 0), (hh[14] - 0.5f) * 1.3f),
                                 swQAxis(V3(1, 0, 0), (hh[15] - 0.5f) * 0.9f)));
        const V3 tAxis = g3Norm(V3(hh[6] - 0.5f, hh[7] - 0.5f + 0.35f, (hh[12] - 0.5f) * 0.7f));
        const float om = P.tumble * DEG * (0.35f + 1.3f * hh[11]);
        float tAng;
        if (special) {
            // bounded rocking: can be unwound to zero without spinning up
            tAng = (1.0f - 0.7f * saturate(P.faceCam)) * 2.6f * std::sin(om * 0.6f * tm + hh[10] * 6.28f);
        } else {
            // full rotation, time-warped so it lingers face-on
            const float th = hh[10] * 6.2831853f + om * tm;
            tAng = th - 0.9f * saturate(P.faceCam) * std::sin(th);
        }

        /* --- assemble --- */
        float eA = 0.0f, eAc = 0.0f;
        SwQ qB = qFace;
        if (A > 0.0f) {
            if (d.member >= 0) {
                const float am = saturate(A * 1.5f - hh[12] * 0.5f);
                eA = swEaseBack(am, 0.06f);
                eAc = saturate(eA);
                float ox, oy, roll, pitch;
                swFormation(P, d.member, nForm, W, tm, ox, oy, roll, pitch);
                const V3 slot = formC + V3(ox, oy, 0);
                // loose: each device keeps a little of its own attitude and bob
                const float L = saturate(P.loose);
                const V3 bob(std::sin(tm * 0.7f + hh[6] * 6.28f) * pitch * 0.10f * L,
                             std::cos(tm * 0.6f + hh[7] * 6.28f) * pitch * 0.14f * L,
                             (hh[14] - 0.5f) * pitch * 1.2f * L);
                pos = g3Lerp(pos, slot + bob, eA);
                const float fit = pitch * 0.62f / (2.0f * st.a);        // half height that fits
                const float sForm = clampf(fit, size * 0.6f, size * 3.0f);
                size = lerpf(size, sForm, eAc);
                const SwQ qForm = swQMul(swQAxis(V3(0, 0, 1), roll + (hh[13] - 0.5f) * 1.6f * L),
                                  swQMul(swQAxis(V3(0, 1, 0), (hh[14] - 0.5f) * 1.5f * L
                                                 + 0.25f * L * std::sin(tm * 0.8f + hh[9] * 6.28f)),
                                         swQAxis(V3(1, 0, 0), (hh[15] - 0.5f) * 1.0f * L)));
                qB = swQSlerp(qFace, qForm, eAc);
                vis = lerpf(vis, 1.0f, eAc);
            } else if (P.dismiss > 0.0f) {
                // the rest fly outward and thin away, leaving the formation alone
                const float dm = saturate(A * 1.4f - hh[12] * 0.4f) * saturate(P.dismiss);
                const V3 away = pos - V3(P.cx, P.cy, pos.z);
                pos = pos + away * (dm * dm * 1.6f);
                vis *= 1.0f - smoothstepf(0.15f, 0.85f, dm);
            }
        }

        /* --- hero --- */
        float eH = 0.0f, eHc = 0.0f, gFill = 0.0f;
        if (heroK >= 0) {
            eH = heroE[heroK];
            eHc = saturate(eH);
            const float side = (P.heroAlternate && (heroK & 1)) ? -1.0f : 1.0f;
            const float hx = P.cx + (P.heroX - P.cx) * side;
            const float D = std::max(0.05f * dist,
                                     2.0f * size * dist / std::max(8.0f, P.heroSize * H));
            const V3 park = g3Anchor(P.cam, hx, P.heroY, D - dist);
            const float arc = std::sin(kPI * eHc) * P.heroSwing * H
                            * lerpf(1.0f, D / dist, eHc);
            pos = g3Lerp(pos, park, eHc) + V3(0, arc, 0);
            // the overshoot carries it on TOWARD THE LENS by a bounded share of
            // what distance is left; extrapolating the path instead puts a
            // large, close hero straight through the camera
            pos = pos + (eye - pos) * clampf((eH - eHc) * 1.5f, 0.0f, 0.5f);
            const SwQ qPark = swQMul(swQAxis(V3(0, 0, 1), P.heroTilt * DEG * side),
                              swQMul(swQAxis(V3(0, 1, 0), (0.36f + 0.07f * std::sin(tm * 0.9f + (float)heroK)) * side
                                                          + (eH - eHc) * 2.0f),
                                     swQAxis(V3(1, 0, 0), -0.14f + 0.05f * std::sin(tm * 0.7f + 2.0f))));
            qB = swQSlerp(qB, qPark, eHc);
            vis = lerpf(vis, 1.0f, eHc);

            if (heroK == fillHero && fill > 0.0f) {
                // push in until the SCREEN covers the frame, locked to the lens
                gFill = smoothstepf(0.0f, 1.0f, fill);
                const float Df = dist * size * std::min(st.shw / (W * 0.5f), st.shh / (H * 0.5f)) * 0.985f;
                const V3 pf = eye + camZ * Df + camX * (-st.scx * size) + camY * (st.scy * size);
                pos = g3Lerp(pos, pf, gFill);
                qB = swQSlerp(qB, swQFromBasis(camX, camY, camZ), gFill);
            }
        }

        const float unwind = (1.0f - eAc * (1.0f - 0.12f * saturate(P.loose))) * (1.0f - eHc);
        SwQ q = swQMul(qB, swQAxis(tAxis, tAng * unwind));
        if (heroK >= 0)
            q = swQMul(q, swQAxis(V3(0, 1, 0), P.heroSpin * DEG * (1.0f - eHc) * (1.0f - gFill)));

        d.pos = pos; d.q = q; d.size = size;
        d.hero = eHc; d.fill = gFill;
        d.alpha = saturate(vis);
        d.depth = g3Dot(pos - eye, camZ);

        // screen source, time slot and crop
        if (nAvail > 0) {
            int pick = avail[(int)(hash1(s + 501u) * (float)nAvail) % nAvail];
            if (heroK >= 0) {
                if (P.heroSource >= 0 && P.heroSource <= 3) {
                    pick = (P.tex[P.heroSource][0] && P.tex[P.heroSource][0]->valid())
                         ? P.heroSource : avail[0];
                } else {
                    pick = avail[heroK % nAvail];
                }
            }
            d.src = pick;
            const int slot = (int)(hash1(s + 613u) * 3.0f) % 3;
            d.slot = (heroK < 0 && P.tex[pick][slot] && P.tex[pick][slot]->valid()) ? slot : 0;
        } else {
            d.src = -1;
        }
        d.zoom = heroK >= 0 ? 1.0f : 1.0f + P.cropVar * 1.6f * hash1(s + 709u);
        d.offU = heroK >= 0 ? 0.5f : hash1(s + 811u);
        d.offV = heroK >= 0 ? 0.5f : hash1(s + 907u);

        if (heroK >= 0 && eHc > sc.heroPresence) {
            sc.heroPresence = eHc; sc.heroDepth = d.depth; sc.activeHero = heroK;
        }
        out.push_back(d);
    }

    /* --- lens: focus distance, then each device's circle of confusion --- */
    const float baseF = std::max(0.05f * dist, dist * (1.0f + P.focus));
    // Follow Hero pulls focus HALF way to the hero. The hero itself is exempted
    // from blur below, and racking all the way to a device parked at a tenth of
    // the camera distance melts the swarm behind it into mush; in the reference
    // the chips behind the hero are soft but still read as devices.
    sc.focusDepth = P.followHero
        ? lerpf(baseF, std::max(0.02f * dist, sc.heroDepth), 0.5f * sc.heroPresence) : baseF;
    const float maxCoc = 48.0f * P.ds;
    for (size_t k = 0; k < out.size(); ++k) {
        SwDev& d = out[k];
        if (!P.dof || d.depth < 1.0f) { d.coc = 0.0f; continue; }
        float c = P.blur * dist * std::fabs(1.0f / sc.focusDepth - 1.0f / d.depth);
        if (P.followHero) c *= 1.0f - d.hero;      // the hero is always the sharpest thing
        c *= 1.0f - d.fill;
        d.coc = clampf(c, 0.0f, maxCoc);
    }
}

/* -------------------------------------------------------------- geometry */

// 2D signed distance to a rounded box, with its gradient.
inline float swSdBox(float px, float py, float hx, float hy, float r, float& gx, float& gy) {
    const float sx = px < 0.0f ? -1.0f : 1.0f, sy = py < 0.0f ? -1.0f : 1.0f;
    const float qx = std::fabs(px) - hx + r, qy = std::fabs(py) - hy + r;
    if (qx > 0.0f && qy > 0.0f) {
        const float l = std::sqrt(qx * qx + qy * qy);
        gx = sx * qx / std::max(l, 1e-6f); gy = sy * qy / std::max(l, 1e-6f);
        return l - r;
    }
    if (qx > qy) { gx = sx; gy = 0.0f; return qx - r; }
    gx = 0.0f; gy = sy; return qy - r;
}

enum { SW_PART_FRONT = 0, SW_PART_BACK, SW_PART_WALL, SW_PART_CYL };

/*
 * Ray against a rounded-rect prism: half extents (a, b, c), corner radius r in
 * the xy plane. The shape is convex, so the first valid entering surface IS the
 * hit and the candidates can be tested in any order.
 */
inline bool swPrism(const V3& o, const V3& d, float a, float b, float c, float r,
                    float& tOut, V3& n, int& part) {
    // bounding slab first: most rays in a tile miss
    float t0 = 0.0f, t1 = 1e30f;
    const float oo[3] = { o.x, o.y, o.z }, dd[3] = { d.x, d.y, d.z }, ee[3] = { a, b, c };
    for (int k = 0; k < 3; ++k) {
        if (std::fabs(dd[k]) < 1e-7f) {
            if (std::fabs(oo[k]) > ee[k]) return false;
        } else {
            const float inv = 1.0f / dd[k];
            float ta = (-ee[k] - oo[k]) * inv, tb = (ee[k] - oo[k]) * inv;
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta); t1 = std::min(t1, tb);
            if (t0 > t1) return false;
        }
    }
    float gx, gy;
    if (std::fabs(d.z) > 1e-7f) {
        const float zf = d.z < 0.0f ? c : -c;
        const float t = (zf - o.z) / d.z;
        if (t > 0.0f) {
            const float x = o.x + d.x * t, y = o.y + d.y * t;
            if (swSdBox(x, y, a, b, r, gx, gy) <= 0.0f) {
                tOut = t; n = V3(0, 0, zf > 0.0f ? 1.0f : -1.0f);
                part = zf > 0.0f ? SW_PART_FRONT : SW_PART_BACK;
                return true;
            }
        }
    }
    if (std::fabs(d.x) > 1e-7f) {
        const float xf = d.x < 0.0f ? a : -a;
        const float t = (xf - o.x) / d.x;
        if (t > 0.0f && std::fabs(o.y + d.y * t) <= b - r && std::fabs(o.z + d.z * t) <= c) {
            tOut = t; n = V3(xf > 0.0f ? 1.0f : -1.0f, 0, 0); part = SW_PART_WALL; return true;
        }
    }
    if (std::fabs(d.y) > 1e-7f) {
        const float yf = d.y < 0.0f ? b : -b;
        const float t = (yf - o.y) / d.y;
        if (t > 0.0f && std::fabs(o.x + d.x * t) <= a - r && std::fabs(o.z + d.z * t) <= c) {
            tOut = t; n = V3(0, yf > 0.0f ? 1.0f : -1.0f, 0); part = SW_PART_WALL; return true;
        }
    }
    const float qa = d.x * d.x + d.y * d.y;
    if (qa < 1e-9f) return false;
    bool hit = false;
    for (int k = 0; k < 4; ++k) {
        const float sx = (k & 1) ? 1.0f : -1.0f, sy = (k & 2) ? 1.0f : -1.0f;
        const float ccx = sx * (a - r), ccy = sy * (b - r);
        const float ex = o.x - ccx, ey = o.y - ccy;
        const float qb = ex * d.x + ey * d.y;
        const float qc = ex * ex + ey * ey - r * r;
        const float disc = qb * qb - qa * qc;
        if (disc < 0.0f) continue;
        const float t = (-qb - std::sqrt(disc)) / qa;
        if (t <= 0.0f || (hit && t >= tOut)) continue;
        const float x = o.x + d.x * t - ccx, y = o.y + d.y * t - ccy;
        if (x * sx < 0.0f || y * sy < 0.0f) continue;
        if (std::fabs(o.z + d.z * t) > c) continue;
        tOut = t; n = V3(x / r, y / r, 0); part = SW_PART_WALL; hit = true;
    }
    return hit;
}

struct SwCyl { V3 a, b; float r = 0.1f; int mat = 0; };
enum { SW_MAT_RUBBER = 0, SW_MAT_METAL, SW_MAT_KNOB, SW_MAT_BODY };

// Ray against a flat-capped cylinder (after Inigo Quilez's analytic
// intersector). d must be unit length. cap reports whether an end was hit.
inline bool swCylHit(const V3& o, const V3& d, const SwCyl& c, float& tOut, V3& n, bool& cap) {
    const V3 ba = c.b - c.a, oc = o - c.a;
    const float baba = g3Dot(ba, ba), bard = g3Dot(ba, d), baoc = g3Dot(ba, oc);
    const float k2 = baba - bard * bard;
    const float k1 = baba * g3Dot(oc, d) - baoc * bard;
    const float k0 = baba * g3Dot(oc, oc) - baoc * baoc - c.r * c.r * baba;
    float hq = k1 * k1 - k2 * k0;
    if (hq < 0.0f || std::fabs(k2) < 1e-9f) return false;
    hq = std::sqrt(hq);
    float t = (-k1 - hq) / k2;
    const float y = baoc + t * bard;
    if (y > 0.0f && y < baba) {
        if (t <= 0.0f) return false;
        tOut = t; cap = false;
        n = (oc + d * t - ba * (y / baba)) * (1.0f / c.r);
        return true;
    }
    if (std::fabs(bard) < 1e-9f) return false;
    t = ((y < 0.0f ? 0.0f : baba) - baoc) / bard;
    if (t > 0.0f && std::fabs(k1 + k2 * t) < hq) {
        tOut = t; cap = true;
        n = ba * ((y < 0.0f ? -1.0f : 1.0f) / std::sqrt(baba));
        return true;
    }
    return false;
}

inline int swStyleCyls(int style, const SwStyleDef& st, bool antenna, SwCyl* c) {
    int n = 0;
    switch (style & 3) {
        case SW_CANDYBAR:
            if (antenna) { c[n].a = V3(0.28f, 0.90f, -0.02f); c[n].b = V3(0.28f, 1.30f, -0.02f); c[n].r = 0.075f; c[n].mat = SW_MAT_RUBBER; ++n; }
            break;
        case SW_FLIP:
            c[n].a = V3(-0.43f, 0.03f, st.c * 0.55f); c[n].b = V3(0.43f, 0.03f, st.c * 0.55f); c[n].r = 0.085f; c[n].mat = SW_MAT_BODY; ++n;
            if (antenna) { c[n].a = V3(0.36f, 0.90f, -0.04f); c[n].b = V3(0.36f, 1.24f, -0.04f); c[n].r = 0.060f; c[n].mat = SW_MAT_RUBBER; ++n; }
            break;
        case SW_TV:
            c[n].a = V3(-0.25f, -0.30f, st.c - 0.02f); c[n].b = V3(-0.25f, -0.30f, st.c + 0.10f); c[n].r = 0.155f; c[n].mat = SW_MAT_KNOB; ++n;
            c[n].a = V3(0.25f, -0.30f, st.c - 0.02f);  c[n].b = V3(0.25f, -0.30f, st.c + 0.10f);  c[n].r = 0.155f; c[n].mat = SW_MAT_KNOB; ++n;
            if (antenna) {
                c[n].a = V3(0.44f, 0.90f, -0.10f); c[n].b = V3(0.70f, 2.02f, -0.10f); c[n].r = 0.022f; c[n].mat = SW_MAT_METAL; ++n;
                c[n].a = V3(0.70f, 2.02f, -0.10f); c[n].b = V3(0.716f, 2.09f, -0.10f); c[n].r = 0.048f; c[n].mat = SW_MAT_METAL; ++n;
            }
            break;
        default:
            c[n].a = V3(0.20f, 0.90f, 0.0f); c[n].b = V3(0.20f, 1.17f, 0.0f); c[n].r = 0.115f; c[n].mat = SW_MAT_KNOB; ++n;
            if (antenna) { c[n].a = V3(-0.20f, 0.90f, 0.0f); c[n].b = V3(-0.20f, 1.82f, 0.0f); c[n].r = 0.090f; c[n].mat = SW_MAT_RUBBER; ++n; }
            break;
    }
    return n;
}

/* --------------------------------------------------------- front surface */

struct SwSurf {
    float ar, ag, ab;        // albedo
    float tx, ty;            // normal tilt in the face plane
    float spec, gloss;
    float er, eg, eb;        // emissive (LEDs)
    float scr;               // screen coverage 0..1
    float su, sv;            // screen uv, v down
    float sd;                // signed distance to the screen edge
};

// A keypad: `cols` x `rows` raised keys filling the rectangle x0..x1, y0..y1.
inline void swKeys(float x, float y, float x0, float x1, float y0, float y1,
                   int cols, int rows, float fill, float fw, float detail, SwSurf& S) {
    if (x < x0 || x > x1 || y < y0 || y > y1) return;
    const float cw = (x1 - x0) / (float)cols, ch = (y1 - y0) / (float)rows;
    const float lx = (fractf((x - x0) / cw) - 0.5f) * cw;
    const float ly = (fractf((y - y0) / ch) - 0.5f) * ch;
    const float kw = cw * 0.5f * fill, kh = ch * 0.5f * fill;
    float gx, gy;
    const float dk = swSdBox(lx, ly, kw, kh, std::min(kw, kh) * 0.45f, gx, gy);
    const float m = smoothstepf(fw, -fw, dk) * detail;
    if (m <= 0.0f) return;
    // keys are a shade lighter than the shell and catch light on their bevel
    const float lum = (S.ar + S.ag + S.ab) * 0.3333f;
    const float kr = lum * 0.55f + 0.10f;
    S.ar = lerpf(S.ar, kr, m); S.ag = lerpf(S.ag, kr, m); S.ab = lerpf(S.ab, kr * 1.05f, m);
    const float bev = smoothstepf(-std::min(kw, kh) * 0.7f, 0.0f, dk) * m;
    S.tx += gx * bev * 0.9f; S.ty += gy * bev * 0.9f;
    // a legend bar, only once a key is several pixels across
    const float leg = smoothstepf(kw * 0.55f, kw * 0.45f, std::fabs(lx))
                    * smoothstepf(kh * 0.30f, kh * 0.18f, std::fabs(ly))
                    * saturate((kw / std::max(fw, 1e-5f) - 4.0f) * 0.25f) * m;
    S.ar += leg * 0.42f; S.ag += leg * 0.42f; S.ab += leg * 0.42f;
    S.spec *= 1.0f + 0.5f * m;
}

// Horizontal speaker slots filling a rectangle.
inline void swGrille(float x, float y, float x0, float x1, float y0, float y1,
                     int slots, float fw, float detail, SwSurf& S) {
    float gx, gy;
    const float dr = swSdBox(x - (x0 + x1) * 0.5f, y - (y0 + y1) * 0.5f,
                             (x1 - x0) * 0.5f, (y1 - y0) * 0.5f, 0.02f, gx, gy);
    if (dr > 0.0f) return;
    const float ch = (y1 - y0) / (float)slots;
    const float ly = (fractf((y - y0) / ch) - 0.5f) * ch;
    const float m = smoothstepf(ch * 0.22f + fw, ch * 0.22f - fw, std::fabs(ly))
                  * saturate((ch / std::max(fw, 1e-5f) - 1.5f) * 0.6f) * detail;
    S.ar *= 1.0f - 0.72f * m; S.ag *= 1.0f - 0.72f * m; S.ab *= 1.0f - 0.72f * m;
    S.ty -= (ly > 0.0f ? 1.0f : -1.0f) * m * 0.5f;
}

// A raised ring (nav pad, dial surround).
inline void swRing(float x, float y, float cx, float cy, float rad, float wid,
                   float fw, float detail, float lift, SwSurf& S) {
    const float dx = x - cx, dy = y - cy;
    const float l = std::sqrt(dx * dx + dy * dy);
    const float dr = std::fabs(l - rad) - wid;
    const float m = smoothstepf(fw, -fw, dr) * detail;
    if (m <= 0.0f || l < 1e-5f) return;
    const float sgn = l > rad ? 1.0f : -1.0f;
    const float bev = smoothstepf(-wid, 0.0f, dr) * m;
    S.tx += dx / l * sgn * bev * 0.9f; S.ty += dy / l * sgn * bev * 0.9f;
    S.ar = lerpf(S.ar, S.ar * 0.6f + lift, m); S.ag = lerpf(S.ag, S.ag * 0.6f + lift, m);
    S.ab = lerpf(S.ab, S.ab * 0.6f + lift, m);
    S.spec *= 1.0f + 0.8f * m;
}

inline void swDot(float x, float y, float cx, float cy, float rad, float fw, float detail,
                  float r, float g, float b, float emit, SwSurf& S) {
    const float dx = x - cx, dy = y - cy;
    const float m = smoothstepf(fw, -fw, std::sqrt(dx * dx + dy * dy) - rad) * detail;
    if (m <= 0.0f) return;
    S.ar = lerpf(S.ar, r * 0.3f, m); S.ag = lerpf(S.ag, g * 0.3f, m); S.ab = lerpf(S.ab, b * 0.3f, m);
    S.er += r * emit * m; S.eg += g * emit * m; S.eb += b * emit * m;
}

/*
 * Everything on the face of a device: screen, bezel, keys, dials, slots, LEDs.
 * fw is one pixel's width in device units, so every edge here is antialiased
 * analytically and detail smaller than a pixel fades out instead of shimmering.
 */
inline void swFront(int style, const SwStyleDef& st, float x, float y, float fw,
                    float detail, const float body[3], SwSurf& S) {
    S.ar = body[0]; S.ag = body[1]; S.ab = body[2];
    S.tx = 0; S.ty = 0; S.spec = 1.0f; S.gloss = 1.0f;
    S.er = S.eg = S.eb = 0; S.scr = 0; S.su = S.sv = 0.5f;

    float gx, gy;
    const float dS = swSdBox(x - st.scx, y - st.scy, st.shw, st.shh, st.srad, gx, gy);
    S.sd = dS;

    // bezel: a dark glossy surround, with a lip where it meets the shell
    const float dB = dS - st.bezel;
    const float mB = smoothstepf(fw, -fw, dB);
    if (mB > 0.0f) {
        const float tr = style == SW_TV ? 0.30f : 0.16f;
        const float lumB = (body[0] + body[1] + body[2]) * 0.333f * tr + 0.012f;
        S.ar = lerpf(S.ar, lumB, mB); S.ag = lerpf(S.ag, lumB, mB); S.ab = lerpf(S.ab, lumB * 1.1f, mB);
        S.spec = lerpf(S.spec, 1.7f, mB);
        const float lip = smoothstepf(-st.bezel * 0.45f, 0.0f, dB) * mB * detail;
        S.tx += gx * lip * 0.8f; S.ty += gy * lip * 0.8f;
        // the screen sits in a recess: the inner edge leans inward
        const float rec = smoothstepf(st.bezel * 0.45f, 0.0f, dS) * (dS > 0.0f ? 1.0f : 0.0f) * mB * detail;
        S.tx -= gx * rec * 0.7f; S.ty -= gy * rec * 0.7f;
    }
    S.scr = smoothstepf(fw, -fw, dS);
    S.su = (x - (st.scx - st.shw)) / (2.0f * st.shw);
    S.sv = ((st.scy + st.shh) - y) / (2.0f * st.shh);

    if (detail <= 0.001f) return;
    switch (style & 3) {
        case SW_CANDYBAR:
            swGrille(x, y, -0.13f, 0.13f, 0.815f, 0.875f, 1, fw, detail, S);          // earpiece
            swRing(x, y, 0.0f, -0.20f, 0.125f, 0.035f, fw, detail, 0.16f, S);          // nav pad
            swDot(x, y, 0.0f, -0.20f, 0.055f, fw, detail, 0.5f, 0.5f, 0.55f, 0.0f, S);
            swKeys(x, y, -0.40f, -0.18f, -0.26f, -0.12f, 1, 1, 0.80f, fw, detail, S);  // soft keys
            swKeys(x, y, 0.18f, 0.40f, -0.26f, -0.12f, 1, 1, 0.80f, fw, detail, S);
            swKeys(x, y, -0.38f, 0.38f, -0.93f, -0.40f, 3, 4, 0.78f, fw, detail, S);
            break;
        case SW_FLIP: {
            // the fold: a groove right across the body
            const float hg = smoothstepf(0.022f + fw, 0.022f - fw, std::fabs(y - 0.03f)) * detail;
            S.ar *= 1.0f - 0.75f * hg; S.ag *= 1.0f - 0.75f * hg; S.ab *= 1.0f - 0.75f * hg;
            swDot(x, y, 0.33f, 0.915f, 0.035f, fw, detail, 0.3f, 0.3f, 0.4f, 0.0f, S);
            swKeys(x, y, -0.26f, 0.26f, -0.30f, -0.12f, 1, 1, 0.82f, fw, detail, S);   // nav bar
            swKeys(x, y, -0.41f, 0.41f, -0.92f, -0.36f, 3, 4, 0.80f, fw, detail, S);
        } break;
        case SW_TV:
            swRing(x, y, -0.25f, -0.30f, 0.195f, 0.022f, fw, detail, 0.22f, S);        // dial surrounds
            swRing(x, y, 0.25f, -0.30f, 0.195f, 0.022f, fw, detail, 0.22f, S);
            swGrille(x, y, -0.44f, 0.44f, -0.93f, -0.58f, 6, fw, detail, S);
            swDot(x, y, 0.47f, -0.05f, 0.028f, fw, detail, 1.0f, 0.25f, 0.15f, 2.2f, S);
            swKeys(x, y, -0.50f, -0.12f, -0.08f, 0.02f, 3, 1, 0.70f, fw, detail, S);   // band switches
            break;
        default:
            swDot(x, y, -0.30f, 0.27f, 0.035f, fw, detail, 0.2f, 1.0f, 0.3f, 2.2f, S); // status LEDs
            swDot(x, y, 0.30f, 0.27f, 0.035f, fw, detail, 1.0f, 0.2f, 0.15f, 2.2f, S);
            swKeys(x, y, -0.36f, 0.36f, -0.52f, 0.18f, 3, 4, 0.80f, fw, detail, S);
            swGrille(x, y, -0.33f, 0.33f, -0.93f, -0.62f, 5, fw, detail, S);
            break;
    }
}

/* ---------------------------------------------------------- per-device ctx */

struct SwCtx {
    const ScreenSwarmParams* P = nullptr;
    const SwDev* d = nullptr;
    SwStyleDef st;
    V3 o;                     // camera position, device units
    V3 Xl, Yl, Zl;            // camera axes in the device frame
    V3 Lk, Lr;                // directions TO the key and rim lights, device frame
    float fw = 0.01f;         // one pixel in device units
    float detail = 1.0f;
    float body[3];
    float glowCol[3];
    SwCyl cyl[4]; int nCyl = 0;
    const SwTex* tex = nullptr;
    float u0 = 0, v0 = 0, uw = 1, vh = 1, lod = 0;
    float fog = 0.0f;
    float W = 1920, H = 1080;
};

inline void swMakeCtx(const ScreenSwarmParams& P, const SwDev& d, int w, int h,
                      float tileScale, SwCtx& C) {
    C.P = &P; C.d = &d; C.st = swStyle(d.style);
    C.W = (float)w; C.H = (float)h;
    const V3 ax = swQRot(d.q, V3(1, 0, 0));
    const V3 ay = swQRot(d.q, V3(0, -1, 0));
    const V3 az = swQRot(d.q, V3(0, 0, -1));
    auto toLocal = [&](const V3& v) { return V3(g3Dot(v, ax), g3Dot(v, ay), g3Dot(v, az)); };
    const V3 eye(P.cam.px, P.cam.py, P.cam.pz);
    C.o = toLocal(eye - d.pos) * (1.0f / d.size);
    C.Xl = toLocal(V3(P.cam.xx, P.cam.xy, P.cam.xz));
    C.Yl = toLocal(V3(P.cam.yx, P.cam.yy, P.cam.yz));
    C.Zl = toLocal(V3(P.cam.zx, P.cam.zy, P.cam.zz));

    // key: from the side the angle control points to, and from the viewer's
    // side of the scene; rim: opposite, and from behind
    const float kx = std::cos(P.keyAngle - kPI * 0.5f), ky = std::sin(P.keyAngle - kPI * 0.5f);
    C.Lk = toLocal(g3Norm(V3(kx * 0.80f, ky * 0.80f, -0.62f)));
    C.Lr = toLocal(g3Norm(V3(-kx * 0.85f, -ky * 0.85f, 0.30f)));

    const float ppu = d.size * P.cam.dist / std::max(1.0f, d.depth) / std::max(1.0f, tileScale);
    C.fw = 0.6f / std::max(0.5f, ppu);
    // sub-pixel keys and slots fade out rather than alias
    C.detail = saturate(P.detail) * smoothstepf(7.0f, 26.0f, ppu);

    const float* bc = d.colour == 0 ? P.colA : (d.colour == 1 ? P.colB : P.colC);
    const float tint = 0.88f + 0.24f * hash1(d.hs + 31u);
    for (int k = 0; k < 3; ++k) C.body[k] = bc[k] * tint;

    C.nCyl = swStyleCyls(d.style, C.st, d.antenna, C.cyl);

    C.tex = nullptr;
    C.glowCol[0] = C.glowCol[1] = C.glowCol[2] = 0.0f;
    if (d.screenOn && d.src >= 0 && P.tex[d.src][d.slot] && P.tex[d.src][d.slot]->valid()) {
        C.tex = P.tex[d.src][d.slot];
        const Img& L0 = C.tex->lv[0];
        const float ta = (float)L0.w / (float)L0.h, sa = C.st.shw / C.st.shh;
        float uw = 1.0f, vh = 1.0f;
        if (ta > sa) uw = sa / ta; else vh = ta / sa;        // cover fit
        uw /= d.zoom; vh /= d.zoom;
        C.uw = uw; C.vh = vh;
        C.u0 = (1.0f - uw) * d.offU; C.v0 = (1.0f - vh) * d.offV;
        // mip level: source texels per picture pixel across the screen, taken
        // on the foreshortened axis so a turned screen blurs instead of crawling
        const V3 toEye = g3Norm(eye - d.pos);
        const float facing = std::max(0.22f, std::fabs(g3Dot(toEye, az)));
        const float pxAcross = std::max(0.5f, 2.0f * C.st.shw * ppu * facing);
        const float tpp = uw * (float)L0.w / pxAcross;
        C.lod = std::max(0.0f, std::log2(std::max(1.0f, tpp)) + 0.25f);
        float avg[3];
        swSample(*C.tex, C.u0 + uw * 0.5f, C.v0 + vh * 0.5f, 20.0f, avg);
        float mid[3];
        swSample(*C.tex, C.u0 + uw * 0.5f, C.v0 + vh * 0.5f,
                 std::max(0.0f, (float)C.tex->lv.size() - 3.0f), mid);
        for (int k = 0; k < 3; ++k) C.glowCol[k] = (avg[k] * 0.5f + mid[k] * 0.5f) * P.bright;
    }

    // fog thickens with distance past the mid layer
    const float fz = std::max(0.0f, d.depth / P.cam.dist - 0.75f);
    C.fog = saturate(1.0f - std::exp(-P.fog * 1.9f * fz));
}

// One ray. out = premultiplied r, g, b, coverage, emissive fraction.
inline void swShade(const SwCtx& C, float fx, float fy, float out[5]) {
    const ScreenSwarmParams& P = *C.P;
    const SwStyleDef& st = C.st;
    const float u = (fx - P.cam.cx) / P.cam.dist, v = (fy - P.cam.cy) / P.cam.dist;
    const V3 dir = g3Norm(C.Xl * u + C.Yl * v + C.Zl);

    float tBest = 1e30f; V3 n; int part = -1; int cyl = -1; bool cap = false;
    {
        float t; V3 nn; int pp;
        if (swPrism(C.o, dir, st.a, 1.0f, st.c, st.r, t, nn, pp)) { tBest = t; n = nn; part = pp; }
    }
    for (int k = 0; k < C.nCyl; ++k) {
        float t; V3 nn; bool cp;
        if (swCylHit(C.o, dir, C.cyl[k], t, nn, cp) && t < tBest) {
            tBest = t; n = nn; part = SW_PART_CYL; cyl = k; cap = cp;
        }
    }
    if (part < 0) { out[0] = out[1] = out[2] = out[3] = out[4] = 0.0f; return; }

    const V3 p = C.o + dir * tBest;
    const V3 V = dir * -1.0f;
    float alb[3] = { C.body[0], C.body[1], C.body[2] };
    float spec = 1.0f, gloss = 28.0f;
    float em[3] = { 0, 0, 0 };
    float emFrac = 0.0f;
    float scr = 0.0f, su = 0.5f, sv = 0.5f;
    float gx, gy;

    if (part == SW_PART_FRONT) {
        SwSurf S;
        swFront(C.d->style, st, p.x, p.y, C.fw, C.detail, C.body, S);
        alb[0] = S.ar; alb[1] = S.ag; alb[2] = S.ab;
        spec = S.spec;
        em[0] = S.er; em[1] = S.eg; em[2] = S.eb;
        scr = S.scr; su = S.su; sv = S.sv;
        // rounded front edge
        const float dE = swSdBox(p.x, p.y, st.a, 1.0f, st.r, gx, gy);
        const float bev = smoothstepf(-0.055f, 0.0f, dE);
        n = g3Norm(V3(S.tx + gx * bev * 1.3f, S.ty + gy * bev * 1.3f, 1.0f));
        // screen light spilling onto the bezel and shell around it
        if (S.sd > 0.0f && P.glow > 0.0f) {
            const float sp = std::exp(-S.sd / 0.16f) * P.glow * 0.55f;
            em[0] += C.glowCol[0] * sp * (0.25f + alb[0]);
            em[1] += C.glowCol[1] * sp * (0.25f + alb[1]);
            em[2] += C.glowCol[2] * sp * (0.25f + alb[2]);
        }
    } else if (part == SW_PART_BACK) {
        const float dE = swSdBox(p.x, p.y, st.a, 1.0f, st.r, gx, gy);
        const float bev = smoothstepf(-0.055f, 0.0f, dE);
        float tx = gx * bev * 1.3f, ty = gy * bev * 1.3f;
        // battery door seam and a small lens, so the back is not a blank slab
        float g2x, g2y;
        const float dD = std::fabs(swSdBox(p.x, p.y + 0.30f, st.a * 0.72f, 0.52f, 0.06f, g2x, g2y)) - 0.012f;
        const float mD = smoothstepf(C.fw, -C.fw, dD) * C.detail;
        const float ldx = p.x, ldy = p.y - 0.62f;
        const float mL = smoothstepf(C.fw, -C.fw, std::sqrt(ldx * ldx + ldy * ldy) - 0.09f) * C.detail;
        const float dark = 1.0f - 0.6f * mD - 0.8f * mL;
        alb[0] *= dark; alb[1] *= dark; alb[2] *= dark;
        spec *= 1.0f + 1.5f * mL;
        n = g3Norm(V3(tx, ty, -1.0f));
    } else if (part == SW_PART_WALL) {
        // side wall: rounds over into the faces, with a moulding seam
        const float az = std::fabs(p.z);
        const float bev = smoothstepf(st.c - 0.05f, st.c, az);
        n = g3Norm(V3(n.x, n.y, (p.z > 0.0f ? 1.0f : -1.0f) * bev * 1.2f));
        const float seam = smoothstepf(0.016f + C.fw, 0.016f - C.fw, az) * C.detail;
        const float dk = 0.86f * (1.0f - 0.55f * seam);
        alb[0] *= dk; alb[1] *= dk; alb[2] *= dk;
    } else {
        const SwCyl& c = C.cyl[cyl];
        n = g3Norm(n);
        if (c.mat == SW_MAT_RUBBER) { alb[0] = alb[1] = 0.035f; alb[2] = 0.04f; spec = 0.5f; gloss = 14.0f; }
        else if (c.mat == SW_MAT_METAL) { alb[0] = alb[1] = 0.55f; alb[2] = 0.60f; spec = 2.6f; gloss = 70.0f; }
        else if (c.mat == SW_MAT_KNOB) {
            alb[0] = alb[1] = 0.07f; alb[2] = 0.08f; spec = 1.6f; gloss = 40.0f;
            const V3 rel = p - c.a;
            if (cap) {
                // pointer line across the cap
                const V3 ba = g3Norm(c.b - c.a);
                const V3 e0 = g3Perp(ba);
                const float lx = g3Dot(rel, e0);
                const float m = smoothstepf(0.022f + C.fw, 0.022f - C.fw, std::fabs(lx)) * C.detail;
                alb[0] += 0.6f * m; alb[1] += 0.6f * m; alb[2] += 0.6f * m;
            } else {
                // knurling
                const V3 ba = g3Norm(c.b - c.a);
                const V3 e0 = g3Perp(ba), e1 = g3Cross(ba, e0);
                const float ang = std::atan2(g3Dot(n, e1), g3Dot(n, e0));
                const float kn = 0.5f + 0.5f * std::sin(ang * 22.0f);
                const float m = C.detail * saturate((c.r / std::max(C.fw, 1e-5f) - 6.0f) * 0.2f);
                const float f = 1.0f + (kn - 0.5f) * 1.2f * m;
                alb[0] *= f; alb[1] *= f; alb[2] *= f;
            }
        }
    }

    /* --- two lights --- */
    const float nV = saturate(g3Dot(n, V));
    const float nk = g3Dot(n, C.Lk), nr = g3Dot(n, C.Lr);
    const float kd = saturate(nk) * 0.85f + saturate(nk * 0.5f + 0.5f) * 0.15f;
    const float rd = saturate(nr);
    const float fres = (1.0f - nV) * (1.0f - nV) * (1.0f - nV);
    const float rimWrap = saturate(nr + 0.6f);
    const V3 hk = g3Norm(C.Lk + V), hr = g3Norm(C.Lr + V);
    float col[3];
    const float sAmt = P.spec * spec;

    if (scr > 0.0f) {
        // glass: nearly black, very glossy
        const float gl = 0.018f;
        alb[0] = lerpf(alb[0], gl, scr); alb[1] = lerpf(alb[1], gl, scr); alb[2] = lerpf(alb[2], gl * 1.2f, scr);
        gloss = lerpf(gloss, 120.0f, scr);
    }
    const float sk = std::pow(saturate(g3Dot(n, hk)), gloss);
    const float sr = std::pow(saturate(g3Dot(n, hr)), gloss);
    for (int k = 0; k < 3; ++k) {
        const float diff = P.ambient * (0.6f + 0.4f * P.rimCol[k])
                         + P.keyCol[k] * P.keyInt * kd
                         + P.rimCol[k] * P.rimInt * (rd * 0.8f + fres * 0.55f * rimWrap);
        const float sp = sAmt * (P.keyCol[k] * P.keyInt * sk * 0.9f
                               + P.rimCol[k] * P.rimInt * (sr * 0.9f + fres * 0.30f * rimWrap));
        col[k] = alb[k] * diff + sp + em[k];
    }

    if (scr > 0.0f) {
        const float g = C.d->fill;
        float pic[3] = { 0.0f, 0.0f, 0.0f };
        if (C.tex) {
            float tu = C.u0 + saturate(su) * C.uw, tv = C.v0 + saturate(sv) * C.vh;
            float lod = C.lod;
            if (g > 0.0f) {
                // filling the frame: the screen becomes a window onto the whole
                // source, so at 100% the picture IS the source frame
                tu = lerpf(tu, fx / C.W, g); tv = lerpf(tv, fy / C.H, g);
                lod *= 1.0f - g;
            }
            swSample(*C.tex, tu, tv, lod, pic);
            const float br = lerpf(P.bright, 1.0f, g);
            // the tube/LCD falls off slightly into the recess
            const float inset = std::min(std::min(su, 1.0f - su) * 2.0f * st.shw,
                                         std::min(sv, 1.0f - sv) * 2.0f * st.shh);
            const float edge = lerpf(0.70f + 0.30f * smoothstepf(0.0f, 0.07f, inset), 1.0f, g);
            pic[0] *= br * edge; pic[1] *= br * edge; pic[2] *= br * edge;
        }
        // reflection streak: a diagonal band that slides as the device turns
        const float band = su * 0.75f + sv * 0.55f + V.x * 1.3f - V.y * 0.8f;
        const float streak = (smoothstepf(0.30f, 0.46f, band) * smoothstepf(0.74f, 0.58f, band) * 0.14f
                            + smoothstepf(0.86f, 0.92f, band) * smoothstepf(1.02f, 0.96f, band) * 0.07f)
                           * P.glass * (0.55f + 2.2f * fres) * (1.0f - g);
        const float keep = 1.0f - g;       // glass shading fades out as the screen takes over
        float scrCol[3];
        for (int k = 0; k < 3; ++k) {
            const float refl = (col[k] * P.glass * 0.9f
                              + streak * (0.55f + 0.25f * P.keyCol[k] + 0.20f * P.rimCol[k])) * keep;
            scrCol[k] = pic[k] + refl;
        }
        const float lumAll = scrCol[0] + scrCol[1] + scrCol[2] + 1e-5f;
        emFrac = scr * (pic[0] + pic[1] + pic[2]) / lumAll;
        for (int k = 0; k < 3; ++k) col[k] = lerpf(col[k], scrCol[k], scr);
    }

    // fog (never on a screen that is taking over the frame)
    const float fg = C.fog * (1.0f - C.d->fill);
    for (int k = 0; k < 3; ++k) col[k] = lerpf(col[k], P.fogCol[k], fg);

    out[0] = std::max(0.0f, col[0]); out[1] = std::max(0.0f, col[1]); out[2] = std::max(0.0f, col[2]);
    out[3] = 1.0f;
    out[4] = emFrac * (1.0f - fg);
}

/* ------------------------------------------------------------------ tiles */

struct SwTile {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // frame rect covered, [x0, x1)
    int tw = 0, th = 0, scale = 1;        // tile resolution = rect / scale
    Plane r, g, b, a, e;
    bool used = false;
};

inline void swRenderTile(const ScreenSwarmParams& P, const SwDev& d, int w, int h, SwTile& T) {
    T.used = false;
    if (d.alpha <= 0.004f || d.depth < 2.0f) return;
    const SwStyleDef st = swStyle(d.style);
    const V3 ax = swQRot(d.q, V3(1, 0, 0));
    const V3 ay = swQRot(d.q, V3(0, -1, 0));
    const V3 az = swQRot(d.q, V3(0, 0, -1));

    // screen bounds of the device's box (antenna included)
    const float ex = st.a + 0.30f, ez = st.c + 0.14f;
    const float yTop = d.antenna ? 2.15f : 1.20f;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
    bool all = true;
    for (int k = 0; k < 8; ++k) {
        const V3 c = d.pos + (ax * ((k & 1) ? ex : -ex) + ay * ((k & 2) ? yTop : -1.0f)
                              + az * ((k & 4) ? ez : -ez)) * d.size;
        const P3 s = g3Project(P.cam, c);
        if (!s.ok) { all = false; break; }
        bx0 = std::min(bx0, s.x); bx1 = std::max(bx1, s.x);
        by0 = std::min(by0, s.y); by1 = std::max(by1, s.y);
    }
    if (!all) { bx0 = 0; by0 = 0; bx1 = (float)w; by1 = (float)h; }

    const float sigma = d.coc * 0.5f;
    const float margin = sigma > 0.4f ? std::ceil(sigma * 3.2f) + 2.0f : 1.0f;
    int x0 = (int)std::floor(bx0 - margin), y0 = (int)std::floor(by0 - margin);
    int x1 = (int)std::ceil(bx1 + margin) + 1, y1 = (int)std::ceil(by1 + margin) + 1;
    x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(w, x1); y1 = std::min(h, y1);
    if (x0 >= x1 || y0 >= y1) return;

    // a heavily defocused device carries no detail: render it small, blur less
    int scale = 1;
    while (scale < 8 && sigma / (float)scale > 3.0f) scale *= 2;
    T.x0 = x0; T.y0 = y0; T.x1 = x1; T.y1 = y1; T.scale = scale;
    T.tw = (x1 - x0 + scale - 1) / scale; T.th = (y1 - y0 + scale - 1) / scale;
    T.r.init(T.tw, T.th); T.g.init(T.tw, T.th); T.b.init(T.tw, T.th);
    T.a.init(T.tw, T.th); T.e.init(T.tw, T.th);

    SwCtx C;
    swMakeCtx(P, d, w, h, (float)scale, C);

    // supersample only what will actually be seen sharp
    const float sLocal = sigma / (float)scale;
    const float ppuT = d.size * P.cam.dist / std::max(1.0f, d.depth);
    int ss = sLocal > 1.2f ? 1 : ((sLocal > 0.5f || ppuT > 45.0f) ? 2 : 3);
    if ((size_t)T.tw * T.th > 260000u) ss = std::min(ss, 2);
    if (d.fill >= 0.999f) ss = 1;                  // exact pixel centres: the frame IS the source
    const float inv = 1.0f / (float)(ss * ss);
    const float op = d.alpha;

    for (int ty = 0; ty < T.th; ++ty) {
        float* pr = T.r.row(ty); float* pg = T.g.row(ty); float* pb = T.b.row(ty);
        float* pa = T.a.row(ty); float* pe = T.e.row(ty);
        for (int tx = 0; tx < T.tw; ++tx) {
            float acc[5] = { 0, 0, 0, 0, 0 };
            for (int j = 0; j < ss; ++j) {
                for (int i = 0; i < ss; ++i) {
                    const float fx = (float)x0 + ((float)tx + ((float)i + 0.5f) / (float)ss) * (float)scale;
                    const float fy = (float)y0 + ((float)ty + ((float)j + 0.5f) / (float)ss) * (float)scale;
                    float o[5];
                    swShade(C, fx, fy, o);
                    if (o[3] <= 0.0f) continue;
                    acc[0] += o[0]; acc[1] += o[1]; acc[2] += o[2]; acc[3] += 1.0f;
                    acc[4] += o[4] * (o[0] + o[1] + o[2]) * 0.3333f;
                }
            }
            const float k = inv * op;
            pr[tx] = acc[0] * k; pg[tx] = acc[1] * k; pb[tx] = acc[2] * k;
            pa[tx] = acc[3] * k; pe[tx] = acc[4] * k;
        }
    }
    if (sLocal >= 0.5f) {
        blurPlane(T.r, sLocal); blurPlane(T.g, sLocal); blurPlane(T.b, sLocal);
        blurPlane(T.a, sLocal); blurPlane(T.e, sLocal);
    }
    T.used = true;
}

// Bilinear read of a reduced tile at frame pixel (x, y).
inline float swTileAt(const Plane& p, const SwTile& T, int x, int y) {
    const float fx = ((float)(x - T.x0) + 0.5f) / (float)T.scale - 0.5f;
    const float fy = ((float)(y - T.y0) + 0.5f) / (float)T.scale - 0.5f;
    const float cx = clampf(fx, 0.0f, (float)(T.tw - 1)), cy = clampf(fy, 0.0f, (float)(T.th - 1));
    const int xa = (int)cx, ya = (int)cy;
    const int xb = std::min(xa + 1, T.tw - 1), yb = std::min(ya + 1, T.th - 1);
    const float ux = cx - (float)xa, uy = cy - (float)ya;
    return lerpf(lerpf(p.at(xa, ya), p.at(xb, ya), ux), lerpf(p.at(xa, yb), p.at(xb, yb), ux), uy);
}

/* ----------------------------------------------------------------- render */

/*
 * Fill R, G, B (premultiplied) and A with the swarm. Planes must be w x h and
 * zeroed. Deterministic: the per-device tiles are independent of one another, so
 * the result is the same at any thread count.
 */
inline void renderScreenSwarm(const ScreenSwarmParams& P, int w, int h,
                              Plane& R, Plane& G, Plane& B, Plane& A) {
    if (w <= 0 || h <= 0) return;
    std::vector<SwDev> devs;
    SwScene sc;
    swBuildDevices(P, w, h, devs, sc);
    const int n = (int)devs.size();
    if (n <= 0) return;

    // back to front; the index breaks ties so the order never depends on the
    // sort implementation
    std::vector<int> order((size_t)n);
    for (int i = 0; i < n; ++i) order[(size_t)i] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        if (devs[(size_t)a].depth != devs[(size_t)b].depth)
            return devs[(size_t)a].depth > devs[(size_t)b].depth;
        return a < b;
    });

    std::vector<SwTile> tiles((size_t)n);
#pragma omp parallel for schedule(dynamic, 4)
    for (int i = 0; i < n; ++i) {
        swRenderTile(P, devs[(size_t)i], w, h, tiles[(size_t)i]);
    }

    Plane E; E.init(w, h);      // screen light, for the bloom
    for (int oi = 0; oi < n; ++oi) {
        const SwTile& T = tiles[(size_t)order[(size_t)oi]];
        if (!T.used) continue;
        for (int y = T.y0; y < T.y1; ++y) {
            float* rr = R.row(y); float* gg = G.row(y); float* bb = B.row(y);
            float* aa = A.row(y); float* ee = E.row(y);
            for (int x = T.x0; x < T.x1; ++x) {
                float tr, tg, tb, ta, te;
                if (T.scale == 1) {
                    const int tx = x - T.x0, ty = y - T.y0;
                    ta = T.a.at(tx, ty);
                    if (ta <= 0.0015f) continue;
                    tr = T.r.at(tx, ty); tg = T.g.at(tx, ty); tb = T.b.at(tx, ty); te = T.e.at(tx, ty);
                } else {
                    ta = swTileAt(T.a, T, x, y);
                    if (ta <= 0.0015f) continue;
                    tr = swTileAt(T.r, T, x, y); tg = swTileAt(T.g, T, x, y);
                    tb = swTileAt(T.b, T, x, y); te = swTileAt(T.e, T, x, y);
                }
                ta = saturate(ta);
                const float ia = 1.0f - ta;
                rr[x] = rr[x] * ia + tr; gg[x] = gg[x] * ia + tg; bb[x] = bb[x] * ia + tb;
                aa[x] = aa[x] * ia + ta; ee[x] = ee[x] * ia + te;
            }
        }
    }

    /* --- bloom off the screens: quarter-res, tinted by what is under it --- */
    float fillMax = 0.0f;
    for (int i = 0; i < n; ++i) fillMax = std::max(fillMax, devs[(size_t)i].fill);
    const float bloomAmt = P.bloom * (1.0f - fillMax);
    if (bloomAmt > 0.004f) {
        const int q = 4;
        const int bw = (w + q - 1) / q, bh = (h + q - 1) / q;
        Plane br, bg, bb2;
        br.init(bw, bh); bg.init(bw, bh); bb2.init(bw, bh);
        for (int y = 0; y < bh; ++y) {
            for (int x = 0; x < bw; ++x) {
                float sr = 0, sg = 0, sb = 0; int cnt = 0;
                for (int j = 0; j < q; ++j) {
                    const int yy = y * q + j; if (yy >= h) break;
                    for (int i = 0; i < q; ++i) {
                        const int xx = x * q + i; if (xx >= w) break;
                        const float e = E.at(xx, yy);
                        if (e > 0.0f) {
                            const float l = (R.at(xx, yy) + G.at(xx, yy) + B.at(xx, yy)) * 0.3333f + 1e-5f;
                            const float k = e / l;
                            sr += R.at(xx, yy) * k; sg += G.at(xx, yy) * k; sb += B.at(xx, yy) * k;
                        }
                        ++cnt;
                    }
                }
                const float ic = cnt ? 1.0f / (float)cnt : 0.0f;
                br.at(x, y) = sr * ic; bg.at(x, y) = sg * ic; bb2.at(x, y) = sb * ic;
            }
        }
        const float sig = std::max(1.0f, (6.0f * P.ds + 0.22f * P.devSize) / (float)q);
        Plane wr = br, wg = bg, wb = bb2;
        blurPlane(br, sig); blurPlane(bg, sig); blurPlane(bb2, sig);
        blurPlane(wr, sig * 3.5f); blurPlane(wg, sig * 3.5f); blurPlane(wb, sig * 3.5f);
        for (int y = 0; y < h; ++y) {
            const float fy = clampf(((float)y + 0.5f) / (float)q - 0.5f, 0.0f, (float)(bh - 1));
            const int ya = (int)fy, yb = std::min(ya + 1, bh - 1);
            const float uy = fy - (float)ya;
            float* rr = R.row(y); float* gg = G.row(y); float* bb = B.row(y); float* aa = A.row(y);
            for (int x = 0; x < w; ++x) {
                const float fx = clampf(((float)x + 0.5f) / (float)q - 0.5f, 0.0f, (float)(bw - 1));
                const int xa = (int)fx, xb = std::min(xa + 1, bw - 1);
                const float ux = fx - (float)xa;
                auto bl = [&](const Plane& p) {
                    return lerpf(lerpf(p.at(xa, ya), p.at(xb, ya), ux),
                                 lerpf(p.at(xa, yb), p.at(xb, yb), ux), uy);
                };
                const float gr = (bl(br) * 0.6f + bl(wr) * 0.9f) * bloomAmt;
                const float gg2 = (bl(bg) * 0.6f + bl(wg) * 0.9f) * bloomAmt;
                const float gb = (bl(bb2) * 0.6f + bl(wb) * 0.9f) * bloomAmt;
                rr[x] += gr; gg[x] += gg2; bb[x] += gb;
                const float halo = saturate(std::max(gr, std::max(gg2, gb)));
                aa[x] = 1.0f - (1.0f - saturate(aa[x])) * (1.0f - halo);
            }
        }
    }

    // keep the planes a valid premultiplied image for g3Composite
    for (size_t k = 0; k < R.v.size(); ++k) {
        const float a = saturate(A.v[k]);
        A.v[k] = a;
        R.v[k] = clampf(R.v[k], 0.0f, a); G.v[k] = clampf(G.v[k], 0.0f, a); B.v[k] = clampf(B.v[k], 0.0f, a);
    }
}

} // namespace ztfx

#endif // ZTFX_SCREENSWARM3D_H
