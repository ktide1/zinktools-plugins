/*
 * ZTFX_BlockWipe3D.h — a block-by-block transition whose blocks are real tiles
 * in comp 3D.
 *
 * From the shot change in a rhythm-game anime edit: the picture breaks into
 * hard, axis-aligned pixel blocks of mixed sizes (1x / 2x / 4x of a base cell)
 * that drop out to white along a ragged front, a few strays leading and
 * trailing it, and the next shot arrives the same way a beat behind. The whole
 * thing is over in four to six frames, held on twos.
 *
 * Nothing else in the suite does this. ZT Auto Mosaic is a censor anchored to a
 * region, ZT Shatter / Cel Mosaic are static three-slider mosaics, ZT Dissolve
 * Glow / Shake are per-pixel noise dissolves and ZT Camera Blocks is a mograph
 * field. None of them takes a picture apart block by block and hands over to
 * another one.
 *
 * WHAT MAKES IT READ
 *
 *   the grid is a quadtree    a uniform grid looks like a spreadsheet. Top
 *          cells are (base << depth) and each one either stays whole or splits
 *          in four, level by level — and a large block that the front is about
 *          to reach splits anyway ("Front Detail"), so the wipe frays into
 *          small blocks exactly where the eye is.
 *   every block has ONE number    its `order`: where on the 0..1 wipe it
 *          leaves. Direction, radial distance, noise or the block's own
 *          luminance give the base; ragged noise bends the front, per-block
 *          jitter roughens it, and a few blocks are thrown far ahead (leaders)
 *          or held back (trailers). The front is a scalar that sweeps past
 *          those numbers, so the whole transition is closed-form in Progress.
 *   the ends are exact    the front's travel is widened by precisely the
 *          amount of jitter, stray reach, exit time and reveal lag in play, so
 *          Progress 0 is the untouched picture and Progress 100 is the reveal,
 *          with no leftover block either side.
 *   a block is a box, not a sprite    it has a face (the picture), four sides
 *          and a back, is projected through the comp camera vertex by vertex,
 *          and is drawn back to front. Pop is the reference look; Flip, Fall
 *          Back, Fly To Lens and Shrink are the same block leaving in depth.
 *   it steps    Hold Frames evaluates the whole effect on twos or threes, so
 *          the front lands in two or three states rather than gliding.
 *
 * DEPTH LAYERS. Far loose blocks sit behind the layer plane and are only seen
 * through the holes; the plane itself (static tiles, flips) is the mid layer;
 * mid / near loose blocks and tiles flying at the lens are in front. Each
 * parallaxes by its own depth under the camera, fogs with distance, and — with
 * Depth of Field on — is blurred by its distance from the focus depth.
 *
 * COORDINATES are ZTFX_CamAE's: buffer pixels, +y down, +z away from the lens,
 * and (u, v, 0) lands on pixel (u, v) under the neutral camera. A tile at rest
 * is therefore the source pixels it covers, bit for bit.
 *
 * Output planes are PREMULTIPLIED and are the finished frame (reveal, shadows,
 * tiles, loose blocks, glow). bwWriteOut() turns them into an AE world.
 */

#ifndef ZTFX_BLOCKWIPE3D_H
#define ZTFX_BLOCKWIPE3D_H

#include "ZTFX_Geo3D.h"

namespace ztfx {

enum { BW_PLAY_PROGRESS = 1, BW_PLAY_AUTO, BW_PLAY_LOOP };
enum { BW_STEP_SMOOTH = 1, BW_STEP_HOLD, BW_STEP_FIXED };
enum { BW_SHAPE_LINEAR = 1, BW_SHAPE_RADIAL, BW_SHAPE_NOISE, BW_SHAPE_LUMA };
enum { BW_EXIT_POP = 1, BW_EXIT_FLIP, BW_EXIT_FALL, BW_EXIT_FLY, BW_EXIT_SHRINK,
       BW_EXIT_MIXED };
enum { BW_AXIS_H = 1, BW_AXIS_V, BW_AXIS_FRONT, BW_AXIS_RANDOM };
enum { BW_HINGE_CENTRE = 1, BW_HINGE_LEAD, BW_HINGE_TRAIL };
enum { BW_BACK_EDGE = 1, BW_BACK_SOURCE, BW_BACK_REVEAL };
enum { BW_REVEAL_NONE = 1, BW_REVEAL_COLOUR, BW_REVEAL_LAYER,
       BW_REVEAL_COLOUR_THEN_LAYER };
enum { BW_LOOSE_AUTO = 1, BW_LOOSE_SOURCE, BW_LOOSE_REVEAL };

struct BlockWipeParams {
    CamAE cam;

    // ---- master. `progress` is already resolved (play mode + stepping).
    float progress = 0.5f;                 // 0 = picture, 1 = reveal
    float time = 0.0f;                     // seconds (the HELD time when stepping)
    bool  invert = false;                  // build in instead of out

    // ---- the front
    int   shape = BW_SHAPE_LINEAR;
    float dirDeg = 75.0f;                  // AE angle: 0 = up, 90 = right
    float rcx = 960.0f, rcy = 540.0f;      // radial centre, buffer px
    bool  reverse = false;
    float ragged = 0.30f;                  // front bend, fraction of the wipe
    float raggedScale = 260.0f;            // px
    float jitter = 0.14f;                  // per-block roughness, fraction
    float leaders = 0.06f;                 // share of blocks thrown ahead
    float trailers = 0.06f;                // share of blocks held back
    float strayReach = 0.20f;              // how far, fraction of the wipe

    // ---- blocks
    float cell = 48.0f;                    // base block, px
    int   levels = 2;                      // 0 = uniform, 2 = 1x / 2x / 4x
    float largeMix = 0.35f;                // chance a block stays whole per level
    float frontDetail = 0.60f;             // chance a large block splits at the front
    float gap = 0.0f;                      // px, opens as the front arrives
    float bevel = 0.0f;                    // 0..1, ditto
    float thickness = 10.0f;               // px
    float edgeRGB[3] = { 0.86f, 0.90f, 0.95f };

    // ---- how a block leaves
    int   exitStyle = BW_EXIT_POP;
    float exitDur = 0.25f;                 // fraction of the wipe (ignored by Pop)
    int   flipAxis = BW_AXIS_FRONT;
    float flipTurn = 90.0f;                // degrees
    int   hinge = BW_HINGE_CENTRE;
    float travel = 600.0f;                 // px of depth for Fall / Fly
    float spread = 0.40f;
    float gravity = 120.0f;                // px
    float tumble = 90.0f;                  // degrees
    float exitFade = 0.30f;
    int   backFace = BW_BACK_EDGE;
    float shading = 0.60f;

    // ---- lead-in: what a block does just before the front takes it
    bool  mosaicOn = true;
    float leadBand = 0.08f;                // fraction of the wipe
    int   mosaicCells = 2;                 // cells across a base block
    int   colourSteps = 6;                 // 0 / 1 = off
    float wash = 0.25f;                    // tint toward the reveal colour
    float smear = 0.5f;                    // share of rows that streak (0 = off)
    float smearLen = 220.0f;               // px a streak holds one pixel for
    float smearRows = 10.0f;               // px height of one streak row

    // ---- what is behind
    int   reveal = BW_REVEAL_COLOUR;
    float revealRGB[3] = { 1.0f, 1.0f, 1.0f };
    float revealLag = 0.35f;               // Colour Then Layer: gap between fronts

    // ---- shadow
    bool  shadowOn = true;
    float shadowOpacity = 0.45f;
    float shadowSoft = 14.0f;              // px
    float shadowDist = 18.0f;              // px
    float shadowDeg = 135.0f;              // AE angle the shadow falls toward

    // ---- glow on the front
    bool  glowOn = false;
    float glowRGB[3] = { 0.55f, 0.95f, 1.0f };
    float glow = 0.8f;
    float glowBand = 0.08f;                // fraction of the wipe
    float glowRadius = 24.0f;              // px
    float rimWidth = 3.0f;                 // px

    // ---- loose blocks in three depth layers
    bool  looseOn = true;
    int   farCount = 14, midCount = 10, nearCount = 5;
    float farDepth = 700.0f, midDepth = -140.0f, nearDepth = -520.0f;   // px
    float looseSize = 44.0f;               // px on screen at rest
    float drift = 90.0f;                   // px
    float looseLife = 0.30f;               // fraction of the wipe
    int   looseColour = BW_LOOSE_AUTO;

    // ---- depth
    float fog = 0.40f;
    float fogRGB[3] = { 1.0f, 1.0f, 1.0f };
    float fogDist = 1200.0f;               // px of depth to full fog
    bool  dofOn = false;
    float focusDepth = 0.0f;               // px
    float dofRatio = 0.012f;               // blur px per px of depth off focus

    bool     blocksOnly = false;           // no reveal fill, no shadow
    uint32_t seed = 1;
};

/* ------------------------------------------------------------------ timing */

// The time a held frame shows: `hold` = 2 is "on twos".
inline float bwHeldTime(float t, float frameDur, int hold) {
    if (hold <= 1 || frameDur <= 1e-6f) return t;
    const float frame = std::floor(t / frameDur + 1e-3f);
    return std::floor(frame / (float)hold) * (float)hold * frameDur;
}

// Play mode -> 0..1. Auto runs once from `start`; Loop repeats with a gap.
inline float bwPlayProgress(int mode, float progress01, float t,
                            float start, float dur, float gap) {
    if (mode == BW_PLAY_PROGRESS) return saturate(progress01);
    const float d = std::max(1e-3f, dur);
    if (mode == BW_PLAY_AUTO) return saturate((t - start) / d);
    const float period = d + std::max(0.0f, gap);
    float ph = std::fmod(t - start, period);
    if (ph < 0.0f) ph += period;
    return saturate(ph / d);
}

// Fixed Steps: the wipe lands on `steps` evenly spaced states. 0 and 1 survive.
inline float bwStepProgress(float p, int steps) {
    if (steps < 1) return p;
    if (p >= 1.0f) return 1.0f;
    return std::floor(p * (float)steps + 1e-4f) / (float)steps;
}

/* ---------------------------------------------------------------- sampling */

/*
 * Premultiplied RGBA (0..1) at a continuous position, where pixel i spans
 * [i, i+1). Outside the image is transparent, not edge-clamped: a tile that
 * overhangs the layer must not smear the border column.
 *
 * A position that lands on a pixel centre (which is every position under the
 * neutral camera) is read without interpolation, so float error in the
 * projection can never soften a tile that has not moved.
 */
inline void bwFetch(const Img& im, float px, float py, float o[4]) {
    if (!im.base || px < 0.0f || py < 0.0f || px > (float)im.w || py > (float)im.h) {
        o[0] = o[1] = o[2] = o[3] = 0.0f;
        return;
    }
    const float x = px - 0.5f, y = py - 0.5f;
    const float rx = std::floor(x + 0.5f), ry = std::floor(y + 0.5f);
    if (std::fabs(x - rx) < 2e-3f && std::fabs(y - ry) < 2e-3f) {
        const int ix = std::min(std::max((int)rx, 0), im.w - 1);
        const int iy = std::min(std::max((int)ry, 0), im.h - 1);
        const PF_Pixel* p = im.px(ix, iy);
        const float a = p->alpha / 255.0f;
        o[0] = p->red / 255.0f * a; o[1] = p->green / 255.0f * a;
        o[2] = p->blue / 255.0f * a; o[3] = a;
        return;
    }
    float s[4];
    sampleBilinear(im, x, y, s);
    const float a = s[0] / 255.0f;
    o[0] = s[1] / 255.0f * a; o[1] = s[2] / 255.0f * a;
    o[2] = s[3] / 255.0f * a; o[3] = a;
}

/* -------------------------------------------------------------- rasteriser */

/*
 * Rasterise a convex projected quad (vertices in perimeter order, UVs
 * (0,0) (1,0) (1,1) (0,1)), calling fn(x, y, coverage, u, v) per pixel.
 *
 * g3Tri is the wrong tool here: it is additive, interpolates UVs in screen
 * space and bleeds a pixel for seams. A tile is OPAQUE and carries a picture,
 * so this one is different in three ways:
 *
 *   coverage is a box filter per edge pair   sat(d0+.5) + sat(d2+.5) - 1 for
 *          the two opposite edges, times the same for the other pair. For an
 *          integer rectangle that is exactly 1 inside and 0 outside (so a tile
 *          at rest is its pixels), and a quad seen edge-on correctly goes to 0
 *          instead of leaving a half-covered line.
 *   UVs come from the quad's homography   a planar quad under perspective IS
 *          a homography, so the inverse map is perspective-correct for free
 *          and a tile flying at the lens does not swim.
 *   `bleed` widens every edge   two static tiles that share an edge under a
 *          moved camera each cover a seam pixel 50%, and 50% over 50% is 75%:
 *          a hairline grid. Half a pixel of bleed makes both cover it fully.
 */
template <typename Fn>
inline void bwRaster(int w, int h, const float qx[4], const float qy[4],
                     float bleed, Fn fn) {
    float area = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) & 3;
        area += qx[i] * qy[j] - qx[j] * qy[i];
    }
    area *= 0.5f;
    if (std::fabs(area) < 0.02f) return;
    const float sgn = area > 0.0f ? 1.0f : -1.0f;

    float ex[4], ey[4], il[4];
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) & 3;
        ex[i] = qx[j] - qx[i]; ey[i] = qy[j] - qy[i];
        const float l = std::sqrt(ex[i] * ex[i] + ey[i] * ey[i]);
        il[i] = l > 1e-6f ? sgn / l : 0.0f;
    }

    const float pad = 1.0f + bleed;
    int xa = (int)std::floor(std::min(std::min(qx[0], qx[1]), std::min(qx[2], qx[3])) - pad);
    int xb = (int)std::ceil (std::max(std::max(qx[0], qx[1]), std::max(qx[2], qx[3])) + pad);
    int ya = (int)std::floor(std::min(std::min(qy[0], qy[1]), std::min(qy[2], qy[3])) - pad);
    int yb = (int)std::ceil (std::max(std::max(qy[0], qy[1]), std::max(qy[2], qy[3])) + pad);
    xa = std::max(0, xa); xb = std::min(w - 1, xb);
    ya = std::max(0, ya); yb = std::min(h - 1, yb);
    if (xa > xb || ya > yb) return;

    // unit square -> quad (Heckbert), then invert by adjugate
    const double x0 = qx[0], y0 = qy[0], x1 = qx[1], y1 = qy[1];
    const double x2 = qx[2], y2 = qy[2], x3 = qx[3], y3 = qy[3];
    const double sx = x0 - x1 + x2 - x3, sy = y0 - y1 + y2 - y3;
    double a, b, c, d, e, f, g, hh;
    if (std::fabs(sx) < 1e-9 && std::fabs(sy) < 1e-9) {
        a = x1 - x0; b = x3 - x0; c = x0;
        d = y1 - y0; e = y3 - y0; f = y0;
        g = 0.0; hh = 0.0;
    } else {
        const double dx1 = x1 - x2, dx2 = x3 - x2, dy1 = y1 - y2, dy2 = y3 - y2;
        const double det = dx1 * dy2 - dy1 * dx2;
        if (std::fabs(det) < 1e-12) return;
        g  = (sx * dy2 - dx2 * sy) / det;
        hh = (dx1 * sy - sx * dy1) / det;
        a = x1 - x0 + g * x1; b = x3 - x0 + hh * x3; c = x0;
        d = y1 - y0 + g * y1; e = y3 - y0 + hh * y3; f = y0;
    }
    const float i0 = (float)(e - f * hh),  i1 = (float)(c * hh - b),  i2 = (float)(b * f - c * e);
    const float i3 = (float)(f * g - d),   i4 = (float)(a - c * g),   i5 = (float)(c * d - a * f);
    const float i6 = (float)(d * hh - e * g), i7 = (float)(b * g - a * hh), i8 = (float)(a * e - b * d);

    for (int y = ya; y <= yb; ++y) {
        const float py = (float)y + 0.5f;
        for (int x = xa; x <= xb; ++x) {
            const float px = (float)x + 0.5f;
            float dd[4];
            for (int i = 0; i < 4; ++i)
                dd[i] = (ex[i] * (py - qy[i]) - ey[i] * (px - qx[i])) * il[i] + bleed;
            const float cu = saturate(dd[0] + 0.5f) + saturate(dd[2] + 0.5f) - 1.0f;
            const float cv = saturate(dd[1] + 0.5f) + saturate(dd[3] + 0.5f) - 1.0f;
            if (cu <= 0.0f || cv <= 0.0f) continue;
            const float cov = saturate(cu) * saturate(cv);
            if (cov <= 0.002f) continue;
            const float wq = i6 * px + i7 * py + i8;
            float u = 0.5f, v = 0.5f;
            if (std::fabs(wq) > 1e-12f) {
                u = (i0 * px + i1 * py + i2) / wq;
                v = (i3 * px + i4 * py + i5) / wq;
            }
            fn(x, y, cov, saturate(u), saturate(v));
        }
    }
}

/* ------------------------------------------------------------ frame state */

struct BWTile {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // rest rectangle, buffer px
    float order = 0;                       // where on the wipe it leaves
    uint32_t id = 0;
};

// Everything derived once per render.
struct BWFrame {
    const BlockWipeParams* P = nullptr;
    const Img* src = nullptr;
    const Img* rev = nullptr;              // null = no reveal layer
    int   w = 0, h = 0;
    float lx0 = 0, ly0 = 0, lw = 0, lh = 0; // the layer inside the buffer
    float dirx = 1, diry = 0, halfExt = 1;
    float rmax = 1;
    int   cell = 48, levels = 2, gx0 = 0, gy0 = 0;
    float front = 0, exitDur = 0;
    bool  restCam = true;
    V3    light;
    float ndl0 = 1.0f;
    float revCol[3] = { 1, 1, 1 };         // what "the reveal colour" means here
};

inline void bwFetchSrc(const BWFrame& F, float bx, float by, float o[4]) {
    bwFetch(*F.src, bx - F.lx0, by - F.ly0, o);
}
// The reveal layer is stretched over the layer rectangle, whatever its size.
inline void bwFetchRev(const BWFrame& F, float bx, float by, float o[4]) {
    if (!F.rev) {
        const bool in = bx >= F.lx0 && by >= F.ly0 && bx <= F.lx0 + F.lw && by <= F.ly0 + F.lh;
        o[0] = in ? F.revCol[0] : 0.0f; o[1] = in ? F.revCol[1] : 0.0f;
        o[2] = in ? F.revCol[2] : 0.0f; o[3] = in ? 1.0f : 0.0f;
        return;
    }
    bwFetch(*F.rev, (bx - F.lx0) * (float)F.rev->w / F.lw,
                    (by - F.ly0) * (float)F.rev->h / F.lh, o);
}

inline uint32_t bwNodeId(int ix, int iy, int level, uint32_t seed) {
    return ((uint32_t)ix * 73856093u) ^ ((uint32_t)iy * 19349663u)
         ^ ((uint32_t)(level + 1) * 83492791u) ^ (seed * 2654435761u);
}

/*
 * Base order at a point: 0 where the wipe starts, 1 where it ends. `half` is
 * the radius the Luminance mode averages over, so a 4x block is ordered by the
 * brightness of the whole block and not of its centre pixel.
 */
inline float bwBaseOrder(const BWFrame& F, float cx, float cy, float half) {
    const BlockWipeParams& P = *F.P;
    float o = 0.5f;
    switch (P.shape) {
        case BW_SHAPE_RADIAL: {
            const float dx = cx - P.rcx, dy = cy - P.rcy;
            o = saturate(std::sqrt(dx * dx + dy * dy) / F.rmax);
            break;
        }
        case BW_SHAPE_NOISE: {
            const float s = std::max(8.0f, P.raggedScale);
            o = saturate((fbm2(cx / s + 31.7f, cy / s + 11.3f, P.seed + 55u) - 0.5f) * 1.9f + 0.5f);
            break;
        }
        case BW_SHAPE_LUMA: {
            static const float ox[5] = { 0, -0.5f, 0.5f, -0.5f, 0.5f };
            static const float oy[5] = { 0, -0.5f, -0.5f, 0.5f, 0.5f };
            float sum = 0.0f;
            for (int k = 0; k < 5; ++k) {
                float c[4];
                bwFetchSrc(F, std::floor(cx + ox[k] * half) + 0.5f,
                              std::floor(cy + oy[k] * half) + 0.5f, c);
                sum += 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
            }
            o = saturate(sum / 5.0f);
            break;
        }
        default: {
            const float d = (cx - (F.lx0 + F.lw * 0.5f)) * F.dirx
                          + (cy - (F.ly0 + F.lh * 0.5f)) * F.diry;
            o = saturate(d / F.halfExt * 0.5f + 0.5f);
            break;
        }
    }
    return P.reverse ? 1.0f - o : o;
}

inline float bwRaggedAt(const BWFrame& F, float cx, float cy, uint32_t seed) {
    const float s = std::max(8.0f, F.P->raggedScale);
    return (fbm2(cx / s, cy / s, seed + 101u) - 0.5f) * F.P->ragged;
}

/*
 * The quadtree. A node either becomes a tile or splits in four.
 *
 * The split test must be MONOTONE in the front position: once a node has
 * split it stays split for the rest of the wipe, and a node that leaves whole
 * was never going to split. Otherwise a block in mid-flight would suddenly
 * turn into four, or four into one. "Stays whole" is a per-node constant, and
 * the front-detail split fires when the front comes within `band` of the
 * node's own order — the front only moves one way, so that never un-fires.
 */
inline void bwSplit(const BWFrame& F, float front, uint32_t seed,
                    int ix, int iy, int level, std::vector<BWTile>& out) {
    const BlockWipeParams& P = *F.P;
    const int size = F.cell << level;
    const float fx0 = (float)(F.gx0 + ix * size), fy0 = (float)(F.gy0 + iy * size);
    const float fx1 = fx0 + (float)size, fy1 = fy0 + (float)size;
    const float cx0 = std::max(fx0, F.lx0), cy0 = std::max(fy0, F.ly0);
    const float cx1 = std::min(fx1, F.lx0 + F.lw), cy1 = std::min(fy1, F.ly0 + F.lh);
    if (cx1 <= cx0 || cy1 <= cy0) return;

    const uint32_t id = bwNodeId(ix, iy, level, seed);
    const float mx = (fx0 + fx1) * 0.5f, my = (fy0 + fy1) * 0.5f;
    float order = bwBaseOrder(F, mx, my, (float)size * 0.5f)
                + bwRaggedAt(F, mx, my, seed)
                + (hash1(id + 3u) - 0.5f) * P.jitter;
    const float hs = hash1(id + 5u);
    if (hs < P.leaders)              order -= P.strayReach * (0.35f + 0.65f * hash1(id + 7u));
    else if (hs > 1.0f - P.trailers) order += P.strayReach * (0.35f + 0.65f * hash1(id + 7u));

    if (level > 0) {
        const bool stayLarge = hash1(id + 11u) < P.largeMix;
        const float band = 0.18f;
        const bool nearSplit = (order - front) < band && hash1(id + 13u) < P.frontDetail;
        if (!stayLarge || nearSplit) {
            for (int b = 0; b < 2; ++b)
                for (int a = 0; a < 2; ++a)
                    bwSplit(F, front, seed, ix * 2 + a, iy * 2 + b, level - 1, out);
            return;
        }
    }
    BWTile t;
    t.x0 = cx0; t.y0 = cy0; t.x1 = cx1; t.y1 = cy1;
    t.order = order; t.id = id;
    out.push_back(t);
}

inline void bwBuildTiles(const BWFrame& F, float front, uint32_t seed,
                         std::vector<BWTile>& out) {
    out.clear();
    const int size = F.cell << F.levels;
    const int nx = ((int)F.lw + size - 1) / size + 1;
    const int ny = ((int)F.lh + size - 1) / size + 1;
    for (int iy = 0; iy < ny; ++iy)
        for (int ix = 0; ix < nx; ++ix)
            bwSplit(F, front, seed, ix, iy, F.levels, out);
}

/* -------------------------------------------------------------------- box */

// One thing to draw: a tile or a loose block, as an oriented box whose front
// face (the z = 0 side, toward the lens at rest) carries the picture.
struct BWBox {
    V3    O;                               // centre of the front face
    V3    ex = V3(1, 0, 0), ey = V3(0, 1, 0), ez = V3(0, 0, 1);
    float hw = 0, hh = 0, T = 0;
    float tx0 = 0, ty0 = 0, tx1 = 0, ty1 = 0;   // picture rectangle, buffer px
    bool  flat = false;                    // flat colour instead of the picture
    float col[3] = { 1, 1, 1 };
    float mosaic = 0, lead = 0, rim = 0, opacity = 1, fogK = 0, e = 0;
    float axx = 1, axy = 0;                // flip axis, for the back face
    float depth = 0, blur = 0;
    int   serial = 0;
    bool  replace = false;                 // static tile: overwrite, do not blend
    bool  sides = true;
    bool  castsShadow = false;
    float bleed = 0;
};

inline float bwFaceShade(const BWFrame& F, const V3& n) {
    const float k = std::max(0.0f, g3Dot(n, F.light)) / F.ndl0;
    return lerpf(1.0f, clampf(0.30f + 0.70f * k, 0.30f, 1.35f), F.P->shading);
}

inline void bwBlend(Plane& R, Plane& G, Plane& B, Plane& A, int w, int x, int y,
                    const float c[4], float cov, float opacity, bool replace) {
    const size_t i = (size_t)y * w + x;
    if (replace) {
        const float k = cov, ik = 1.0f - cov;
        R.v[i] = R.v[i] * ik + c[0] * k; G.v[i] = G.v[i] * ik + c[1] * k;
        B.v[i] = B.v[i] * ik + c[2] * k; A.v[i] = A.v[i] * ik + c[3] * k;
    } else {
        const float s = cov * opacity, ia = 1.0f - c[3] * s;
        R.v[i] = c[0] * s + R.v[i] * ia; G.v[i] = c[1] * s + G.v[i] * ia;
        B.v[i] = c[2] * s + B.v[i] * ia; A.v[i] = c[3] * s + A.v[i] * ia;
    }
}

/*
 * The picture on a tile's front face.
 *
 * Mosaic is a crossfade to the same face sampled at coarse cell centres, so it
 * comes on as the front approaches rather than snapping; the colour steps and
 * the wash toward the reveal colour ride the same amount. The cell size is
 * fixed in pixels, so a 4x block shows 4x as many mosaic cells as a 1x block
 * and the two read as one surface.
 */
inline void bwFrontColour(const BWFrame& F, const BWBox& b, float u, float v,
                          float shade, float c[4]) {
    const BlockWipeParams& P = *F.P;
    const float fw = b.tx1 - b.tx0, fh = b.ty1 - b.ty0;
    if (b.flat) {
        c[0] = b.col[0]; c[1] = b.col[1]; c[2] = b.col[2]; c[3] = 1.0f;
    } else {
        // Streak smear: rows across the wipe direction hold one pixel from
        // further ahead and drag it back toward the front, the "pixel stretch"
        // that rides a block wipe. Rows are in layer space, so a streak runs
        // unbroken through neighbouring tiles; they follow whichever picture
        // axis the wipe mostly travels along, because a stretch that is not
        // axis-aligned stops reading as held pixels. A streaked row shows the
        // held pixel clean, not mosaicked.
        float sdx = 0.0f, sdy = 0.0f;
        bool streak = false;
        if (P.smear > 0.001f && b.lead > 0.001f && P.smearLen > 1.0f) {
            const float px = b.tx0 + u * fw - F.lx0, py = b.ty0 + v * fh - F.ly0;
            const bool horiz = std::fabs(F.dirx) >= std::fabs(F.diry);
            const float ax = horiz ? (F.dirx < 0.0f ? -1.0f : 1.0f) : 0.0f;
            const float ay = horiz ? 0.0f : (F.diry < 0.0f ? -1.0f : 1.0f);
            const float s = px * ax + py * ay, cr = horiz ? py : px;
            const int band = (int)std::floor(cr / std::max(1.0f, P.smearRows));
            const uint32_t hb = (uint32_t)(band + 100000) * 2654435761u + P.seed * 977u;
            if (hash1(hb) < P.smear) {
                const float L = P.smearLen * (0.35f + 0.65f * hash1(hb + 7u));
                const float off = hash1(hb + 13u);
                const float anchor = (std::floor(s / L + off) + 1.0f - off) * L;
                const float d = (anchor - s) * b.lead;
                sdx = d * ax; sdy = d * ay;
                streak = true;
            }
        }
        bwFetchSrc(F, b.tx0 + u * fw + sdx, b.ty0 + v * fh + sdy, c);
        if (b.mosaic > 0.001f && !streak) {
            const float cs = std::max(1.0f, (float)F.cell / (float)std::max(1, P.mosaicCells));
            const float nu = std::max(1.0f, std::floor(fw / cs + 0.5f));
            const float nv = std::max(1.0f, std::floor(fh / cs + 0.5f));
            const float mu = (std::floor(std::min(u, 0.9999f) * nu) + 0.5f) / nu;
            const float mv = (std::floor(std::min(v, 0.9999f) * nv) + 0.5f) / nv;
            float m[4];
            bwFetchSrc(F, b.tx0 + mu * fw, b.ty0 + mv * fh, m);
            if (P.colourSteps >= 2 && m[3] > 1e-4f) {
                const float q = (float)(P.colourSteps - 1);
                for (int k = 0; k < 3; ++k)
                    m[k] = std::floor(m[k] / m[3] * q + 0.5f) / q * m[3];
            }
            for (int k = 0; k < 3; ++k) m[k] = lerpf(m[k], F.revCol[k] * m[3], P.wash);
            for (int k = 0; k < 4; ++k) c[k] = lerpf(c[k], m[k], b.mosaic);
        }
    }
    const float du0 = u * fw, du1 = (1.0f - u) * fw, dv0 = v * fh, dv1 = (1.0f - v) * fh;
    const float bev = P.bevel * b.lead;
    if (bev > 0.001f) {
        const float bw = std::max(1.0f, 0.12f * std::min(fw, fh));
        const float hl = std::max(saturate(1.0f - du0 / bw), saturate(1.0f - dv0 / bw));
        const float sh = std::max(saturate(1.0f - du1 / bw), saturate(1.0f - dv1 / bw));
        const float k = (hl - sh) * bev * 0.6f;
        for (int q = 0; q < 3; ++q)
            c[q] = k > 0.0f ? c[q] + (c[3] - c[q]) * k : c[q] * (1.0f + k);
    }
    for (int q = 0; q < 3; ++q) c[q] = std::min(c[3], c[q] * shade);
    if (b.fogK > 0.001f)
        for (int q = 0; q < 3; ++q) c[q] = lerpf(c[q], P.fogRGB[q] * c[3], b.fogK);
    if (b.rim > 0.001f && P.rimWidth > 0.05f) {
        const float d = std::min(std::min(du0, du1), std::min(dv0, dv1));
        const float k = saturate(1.0f - d / P.rimWidth) * b.rim * saturate(P.glow);
        if (k > 0.0f) {
            for (int q = 0; q < 3; ++q) c[q] = lerpf(c[q], P.glowRGB[q], k);
            c[3] = lerpf(c[3], 1.0f, k);
        }
    }
}

/*
 * Draw one box. It is convex, so back-face culling is the whole visibility
 * problem: the faces that point at the lens cannot overlap each other.
 */
inline void bwDrawBox(const BWFrame& F, Plane& R, Plane& G, Plane& B, Plane& A,
                      const BWBox& b) {
    const BlockWipeParams& P = *F.P;
    const CamAE& cam = P.cam;
    const int w = F.w, h = F.h;
    static const float sgx[4] = { -1, 1, 1, -1 }, sgy[4] = { -1, -1, 1, 1 };

    V3 wc[8]; P3 pc[8];
    const bool solid = b.sides && b.T > 0.05f;
    for (int i = 0; i < 4; ++i) {
        wc[i] = b.O + b.ex * (sgx[i] * b.hw) + b.ey * (sgy[i] * b.hh);
        pc[i] = g3Project(cam, wc[i]);
        if (!pc[i].ok) return;
        if (solid) {
            wc[i + 4] = wc[i] + b.ez * b.T;
            pc[i + 4] = g3Project(cam, wc[i + 4]);
            if (!pc[i + 4].ok) return;
        }
    }
    const V3 eye(cam.px, cam.py, cam.pz);
    auto visible = [&](const V3& centre, const V3& n) {
        return g3Dot(n, centre - eye) < 0.0f;
    };
    auto quadOf = [&](int i0, int i1, int i2, int i3, float qx[4], float qy[4]) {
        qx[0] = pc[i0].x; qy[0] = pc[i0].y; qx[1] = pc[i1].x; qy[1] = pc[i1].y;
        qx[2] = pc[i2].x; qy[2] = pc[i2].y; qx[3] = pc[i3].x; qy[3] = pc[i3].y;
    };
    float qx[4], qy[4];

    if (solid) {
        // back
        const V3 bc = b.O + b.ez * b.T;
        if (visible(bc, b.ez)) {
            const float shade = bwFaceShade(F, b.ez);
            quadOf(4, 5, 6, 7, qx, qy);
            bwRaster(w, h, qx, qy, 0.0f, [&](int x, int y, float cov, float u, float v) {
                float c[4];
                if (b.flat || P.backFace == BW_BACK_EDGE) {
                    c[0] = P.edgeRGB[0]; c[1] = P.edgeRGB[1]; c[2] = P.edgeRGB[2]; c[3] = 1.0f;
                    if (b.flat) { c[0] = b.col[0] * 0.7f; c[1] = b.col[1] * 0.7f; c[2] = b.col[2] * 0.7f; }
                } else if (P.backFace == BW_BACK_SOURCE) {
                    bwFetchSrc(F, b.tx0 + u * (b.tx1 - b.tx0), b.ty0 + v * (b.ty1 - b.ty0), c);
                    c[0] *= 0.45f; c[1] *= 0.45f; c[2] *= 0.45f;
                } else {
                    // Reflect across the flip axis, so that after a half turn
                    // the back shows the reveal picture the right way round
                    // and in register with the reveal behind it.
                    const float fw = b.tx1 - b.tx0, fh = b.ty1 - b.ty0;
                    const float lx = (u - 0.5f) * fw, ly = (v - 0.5f) * fh;
                    const float dp = lx * b.axx + ly * b.axy;
                    const float rx = 2.0f * dp * b.axx - lx, ry = 2.0f * dp * b.axy - ly;
                    bwFetchRev(F, (b.tx0 + b.tx1) * 0.5f + rx, (b.ty0 + b.ty1) * 0.5f + ry, c);
                }
                for (int q = 0; q < 3; ++q) c[q] = std::min(c[3], c[q] * shade);
                if (b.fogK > 0.001f)
                    for (int q = 0; q < 3; ++q) c[q] = lerpf(c[q], P.fogRGB[q] * c[3], b.fogK);
                bwBlend(R, G, B, A, w, x, y, c, cov, b.opacity, false);
            });
        }
        // sides: top, right, bottom, left
        static const int si[4][4] = { {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7} };
        const V3 mid = b.O + b.ez * (b.T * 0.5f);
        const V3 sn[4] = { b.ey * -1.0f, b.ex, b.ey, b.ex * -1.0f };
        const float so[4] = { b.hh, b.hw, b.hh, b.hw };
        for (int s = 0; s < 4; ++s) {
            if (!visible(mid + sn[s] * so[s], sn[s])) continue;
            const float shade = bwFaceShade(F, sn[s]);
            float c[4];
            for (int q = 0; q < 3; ++q) {
                const float base = b.flat ? b.col[q] * 0.8f : P.edgeRGB[q];
                c[q] = lerpf(std::min(1.0f, base * shade), P.fogRGB[q], b.fogK);
            }
            c[3] = 1.0f;
            quadOf(si[s][0], si[s][1], si[s][2], si[s][3], qx, qy);
            bwRaster(w, h, qx, qy, 0.0f, [&](int x, int y, float cov, float, float) {
                bwBlend(R, G, B, A, w, x, y, c, cov, b.opacity, false);
            });
        }
    }
    // front
    const V3 fn = b.ez * -1.0f;
    if (visible(b.O, fn)) {
        const float shade = bwFaceShade(F, fn);
        quadOf(0, 1, 2, 3, qx, qy);
        bwRaster(w, h, qx, qy, b.bleed, [&](int x, int y, float cov, float u, float v) {
            float c[4];
            bwFrontColour(F, b, u, v, shade, c);
            bwBlend(R, G, B, A, w, x, y, c, cov, b.opacity, b.replace);
        });
    }
}

// Max-accumulate a quad's coverage into a mask (shadow, glow).
inline void bwMaskQuad(Plane& M, int w, int h, const float qx[4], const float qy[4],
                       float value) {
    if (value <= 0.002f) return;
    bwRaster(w, h, qx, qy, 0.0f, [&](int x, int y, float cov, float, float) {
        float& m = M.v[(size_t)y * w + x];
        m = std::max(m, cov * value);
    });
}

/* ------------------------------------------------------------- tile state */

enum { BW_TILE_GONE = 0, BW_TILE_STATIC, BW_TILE_BOX };

/*
 * Where a tile is in its life, and the box it is if it has to be drawn as one.
 *
 *   e <= 0        still part of the picture. If nothing in the lead-in touches
 *                 it, it is STATIC and the caller copies its pixels.
 *   0 < e < 1     leaving, in the chosen style.
 *   e >= 1        gone.
 */
inline int bwTileBox(const BWFrame& F, const BWTile& t, BWBox& b) {
    const BlockWipeParams& P = *F.P;
    const float e = F.exitDur > 1e-6f ? (F.front - t.order) / F.exitDur
                                       : (F.front > t.order ? 1.0f : 0.0f);
    if (e >= 1.0f) return BW_TILE_GONE;
    const bool moving = e > 0.0f;
    const float lead = t.order - F.front;
    const float prox = moving ? 1.0f
                     : (P.leadBand > 1e-5f ? saturate(1.0f - lead / P.leadBand) : 0.0f);
    const float rim = !P.glowOn ? 0.0f
                    : (moving ? 1.0f - e
                              : (P.glowBand > 1e-5f ? saturate(1.0f - lead / P.glowBand) : 0.0f));

    const float cx = (t.x0 + t.x1) * 0.5f, cy = (t.y0 + t.y1) * 0.5f;
    float hw = (t.x1 - t.x0) * 0.5f, hh = (t.y1 - t.y0) * 0.5f;

    b = BWBox();
    b.O = V3(cx, cy, 0.0f);
    b.tx0 = t.x0; b.ty0 = t.y0; b.tx1 = t.x1; b.ty1 = t.y1;
    b.hw = hw; b.hh = hh;
    b.e = std::max(0.0f, e);

    const bool pre = prox > 0.0f && (P.mosaicOn || P.smear > 0.001f || P.gap > 0.01f || P.bevel > 0.001f);
    if (!moving && !pre && rim <= 0.0f) {
        b.replace = true; b.sides = false;
        b.bleed = F.restCam ? 0.0f : 0.5f;
        return BW_TILE_STATIC;
    }

    const float g = std::min(P.gap * prox * 0.5f, std::max(0.0f, std::min(hw, hh) - 0.5f));
    hw -= g; hh -= g;
    b.hw = hw; b.hh = hh;
    b.tx0 = cx - hw; b.tx1 = cx + hw; b.ty0 = cy - hh; b.ty1 = cy + hh;
    b.T = P.thickness;
    b.mosaic = P.mosaicOn ? prox : 0.0f;
    b.lead = prox;
    b.rim = rim;
    if (!moving) return BW_TILE_BOX;

    b.castsShadow = true;
    int style = P.exitStyle;
    if (style == BW_EXIT_MIXED) {
        static const int pick[4] = { BW_EXIT_FLIP, BW_EXIT_FALL, BW_EXIT_FLY, BW_EXIT_SHRINK };
        style = pick[std::min(3, (int)(hash1(t.id + 17u) * 4.0f))];
    }
    const float h1 = hash1(t.id + 21u), h2 = hash1(t.id + 23u), h3 = hash1(t.id + 29u);

    // the way the front is travelling at this tile
    float Dx = F.dirx, Dy = F.diry;
    if (P.shape == BW_SHAPE_RADIAL) {
        const float rx = cx - P.rcx, ry = cy - P.rcy;
        const float rl = std::sqrt(rx * rx + ry * ry);
        if (rl > 1e-3f) { Dx = rx / rl; Dy = ry / rl; }
    }
    if (P.reverse) { Dx = -Dx; Dy = -Dy; }

    V3 off(0, 0, 0), piv(0, 0, 0), axis(0, 0, 1);
    float ang = 0.0f, scale = 1.0f;
    const float sm = e * e * (3.0f - 2.0f * e);

    if (style == BW_EXIT_FLIP) {
        int ax = P.flipAxis;
        if (ax == BW_AXIS_RANDOM) ax = h1 < 0.5f ? BW_AXIS_H : BW_AXIS_V;
        if (ax == BW_AXIS_H)      axis = V3(1, 0, 0);
        else if (ax == BW_AXIS_V) axis = V3(0, 1, 0);
        else                      axis = g3Norm(V3(-Dy, Dx, 0));
        // in-plane normal to the axis, pointing the way the front travels
        V3 n(-axis.y, axis.x, 0);
        if (n.x * Dx + n.y * Dy < 0.0f) n = n * -1.0f;
        const float sgn = (g3Cross(axis, n).z > 0.0f) ? 1.0f : -1.0f;
        float dir = sgn;                         // leading edge swings toward the lens
        if (P.flipAxis == BW_AXIS_RANDOM && h2 < 0.5f) dir = -dir;
        ang = P.flipTurn * kPI / 180.0f * sm * dir;
        if (P.hinge != BW_HINGE_CENTRE) {
            const float ext = std::fabs(n.x) * hw + std::fabs(n.y) * hh;
            piv = n * (P.hinge == BW_HINGE_LEAD ? ext : -ext);
        } else {
            off.z = -0.5f * std::max(hw, hh) * std::sin(kPI * sm);
        }
        b.axx = axis.x; b.axy = axis.y;
    } else if (style == BW_EXIT_FALL) {
        const float k = e * e;
        off = V3(Dx * P.spread * P.travel * 0.3f * k,
                 Dy * P.spread * P.travel * 0.3f * k + P.gravity * k,
                 P.travel * k);
        const float th = h1 * 2.0f * kPI;
        axis = g3Norm(V3(std::cos(th), std::sin(th), 0.35f * (h2 - 0.5f)));
        ang = P.tumble * kPI / 180.0f * k * (0.5f + h3);
    } else if (style == BW_EXIT_FLY) {
        const float k = e * e;
        off = V3((cx - (F.lx0 + F.lw * 0.5f)) * P.spread * k,
                 (cy - (F.ly0 + F.lh * 0.5f)) * P.spread * k,
                 -P.travel * k);
        const float th = h1 * 2.0f * kPI;
        axis = g3Norm(V3(std::cos(th), std::sin(th), 0.35f * (h2 - 0.5f)));
        ang = P.tumble * kPI / 180.0f * k * (0.5f + h3);
    } else {                                     // shrink (Pop never gets here)
        scale = 1.0f - sm;
        axis = V3(0, 0, 1);
        ang = P.tumble * kPI / 180.0f * sm * (h1 < 0.5f ? -1.0f : 1.0f);
    }

    if (std::fabs(ang) > 1e-6f) {
        b.ex = g3Rot(V3(1, 0, 0), axis, ang);
        b.ey = g3Rot(V3(0, 1, 0), axis, ang);
        b.ez = g3Rot(V3(0, 0, 1), axis, ang);
        b.O = b.O + piv - g3Rot(piv, axis, ang);
    }
    b.O = b.O + off;
    b.hw = hw * scale; b.hh = hh * scale; b.T = P.thickness * scale;
    if (P.exitFade > 0.001f) b.opacity = 1.0f - smoothstepf(1.0f - P.exitFade, 1.0f, e);
    return BW_TILE_BOX;
}

/* ------------------------------------------------------------------ render */

inline void renderBlockWipe3D(const BlockWipeParams& P, const Img* src, const Img* rev,
                              int orgX, int orgY, int w, int h,
                              Plane& R, Plane& G, Plane& B, Plane& A) {
    const size_t N = (size_t)w * (size_t)h;
    R.w = G.w = B.w = A.w = w; R.h = G.h = B.h = A.h = h;
    R.v.assign(N, 0.0f); G.v.assign(N, 0.0f); B.v.assign(N, 0.0f); A.v.assign(N, 0.0f);
    if (!src || !src->base || src->w <= 0 || src->h <= 0 || w <= 0 || h <= 0) return;

    /* ---- frame state ---- */
    BWFrame F;
    F.P = &P; F.src = src;
    F.rev = (rev && rev->base && rev->w > 0 && rev->h > 0) ? rev : nullptr;
    F.w = w; F.h = h;
    F.lx0 = (float)orgX; F.ly0 = (float)orgY; F.lw = (float)src->w; F.lh = (float)src->h;
    {
        const float a = P.dirDeg * kPI / 180.0f - kPI * 0.5f;
        F.dirx = std::cos(a); F.diry = std::sin(a);
        F.halfExt = std::max(1.0f, std::fabs(F.dirx) * F.lw * 0.5f + std::fabs(F.diry) * F.lh * 0.5f);
        float rm = 1.0f;
        for (int k = 0; k < 4; ++k) {
            const float dx = F.lx0 + ((k & 1) ? F.lw : 0.0f) - P.rcx;
            const float dy = F.ly0 + ((k & 2) ? F.lh : 0.0f) - P.rcy;
            rm = std::max(rm, std::sqrt(dx * dx + dy * dy));
        }
        F.rmax = rm;
    }
    F.cell = std::max(2, (int)(P.cell + 0.5f));
    F.levels = std::min(5, std::max(0, P.levels));
    {
        const int size = F.cell << F.levels;
        const int nx = (src->w + size - 1) / size, ny = (src->h + size - 1) / size;
        F.gx0 = orgX - (nx * size - src->w) / 2;
        F.gy0 = orgY - (ny * size - src->h) / 2;
    }
    F.light = g3Norm(V3(-0.35f, -0.55f, -0.76f));
    F.ndl0 = std::max(0.05f, g3Dot(V3(0, 0, -1), F.light));
    for (int k = 0; k < 3; ++k)
        F.revCol[k] = (P.reveal == BW_REVEAL_NONE) ? P.fogRGB[k] : P.revealRGB[k];
    {
        // Rest pose: the layer plane lands on itself. Tested, not assumed, so a
        // camera that is merely CALLED neutral still takes the general path.
        const P3 a = g3Project(P.cam, V3(0, 0, 0));
        const P3 b = g3Project(P.cam, V3((float)w, (float)h, 0));
        F.restCam = a.ok && b.ok && std::fabs(a.x) < 1e-3f && std::fabs(a.y) < 1e-3f
                 && std::fabs(b.x - (float)w) < 1e-3f && std::fabs(b.y - (float)h) < 1e-3f;
    }

    /* ---- the front. Its travel is widened by exactly what is in play, so
     *      p = 0 leaves every block in and p = 1 takes every block out. ---- */
    const bool lagOn = P.reveal == BW_REVEAL_COLOUR_THEN_LAYER && F.rev && !P.blocksOnly;
    const float lag = lagOn ? std::max(0.0f, P.revealLag) : 0.0f;
    const bool anyLoose = P.looseOn && (P.farCount + P.midCount + P.nearCount) > 0
                       && P.looseLife > 1e-4f;
    const float looseM = anyLoose ? P.looseLife * 0.5f : 0.0f;
    const float rough = 0.5f * P.ragged + 0.5f * P.jitter;
    const float lo = -(rough + (P.leaders > 0.0f ? P.strayReach : 0.0f)) - looseM;
    const float hi = 1.0f + rough + (P.trailers > 0.0f ? P.strayReach : 0.0f) + looseM;
    F.exitDur = (P.exitStyle == BW_EXIT_POP) ? 0.0f : std::max(0.0f, P.exitDur);
    float p = saturate(P.progress);
    if (P.invert) p = 1.0f - p;
    F.front = lo + p * (hi - lo + F.exitDur + lag + 1e-4f);

    const float cxL = F.lx0 + F.lw * 0.5f, cyL = F.ly0 + F.lh * 0.5f;
    const int ix0 = std::max(0, orgX), iy0 = std::max(0, orgY);
    const int ix1 = std::min(w, orgX + src->w), iy1 = std::min(h, orgY + src->h);

    /* ---- 1. what is behind ---- */
    if (!P.blocksOnly && P.reveal != BW_REVEAL_NONE) {
        const bool direct = P.reveal == BW_REVEAL_LAYER && F.rev;
        const bool colour = P.reveal == BW_REVEAL_COLOUR || P.reveal == BW_REVEAL_COLOUR_THEN_LAYER;
        if (direct || colour) {
            #pragma omp parallel for
            for (int y = iy0; y < iy1; ++y) {
                for (int x = ix0; x < ix1; ++x) {
                    const size_t i = (size_t)y * w + x;
                    if (direct) {
                        float c[4];
                        bwFetchRev(F, (float)x + 0.5f, (float)y + 0.5f, c);
                        R.v[i] = c[0]; G.v[i] = c[1]; B.v[i] = c[2]; A.v[i] = c[3];
                    } else {
                        R.v[i] = P.revealRGB[0]; G.v[i] = P.revealRGB[1];
                        B.v[i] = P.revealRGB[2]; A.v[i] = 1.0f;
                    }
                }
            }
        }
        if (lagOn) {
            // The next shot builds in by blocks of its own, a beat behind.
            std::vector<BWTile> rt;
            const float front2 = F.front - lag;
            bwBuildTiles(F, front2, P.seed + 977u, rt);
            for (size_t k = 0; k < rt.size(); ++k) {
                const BWTile& t = rt[k];
                if (!(front2 > t.order)) continue;
                const int xa = std::max(ix0, (int)t.x0), xb = std::min(ix1, (int)t.x1);
                const int ya = std::max(iy0, (int)t.y0), yb = std::min(iy1, (int)t.y1);
                for (int y = ya; y < yb; ++y) {
                    for (int x = xa; x < xb; ++x) {
                        const size_t i = (size_t)y * w + x;
                        float c[4];
                        bwFetchRev(F, (float)x + 0.5f, (float)y + 0.5f, c);
                        R.v[i] = c[0]; G.v[i] = c[1]; B.v[i] = c[2]; A.v[i] = c[3];
                    }
                }
            }
        }
    }

    /* ---- 2. tiles ---- */
    std::vector<BWTile> tiles;
    bwBuildTiles(F, F.front, P.seed, tiles);

    std::vector<BWBox> farL, nearL;      // behind the plane / on or in front of it
    std::vector<BWBox> statics;          // static tiles under a moved camera
    std::vector<const BWTile*> fast;     // static tiles at rest: copy pixels
    int serial = 0;
    for (size_t k = 0; k < tiles.size(); ++k) {
        BWBox b;
        const int st = bwTileBox(F, tiles[k], b);
        if (st == BW_TILE_GONE) continue;
        b.serial = serial++;
        if (st == BW_TILE_STATIC) {
            if (F.restCam) fast.push_back(&tiles[k]);
            else statics.push_back(b);
            continue;
        }
        if (b.O.z > 0.5f) {
            b.fogK = P.fog * saturate(b.O.z / std::max(1.0f, P.fogDist));
            farL.push_back(b);
        } else {
            nearL.push_back(b);
        }
    }

    /* ---- 3. loose blocks: far / mid / near ----
     * Each has a home on the picture and is alive while the front is within
     * half a Life either side of it, so the loose blocks travel WITH the front
     * and the frame is clean at both ends. */
    if (anyLoose) {
        const int counts[3] = { P.farCount, P.midCount, P.nearCount };
        const float depths[3] = { P.farDepth, P.midDepth, P.nearDepth };
        const float life = P.looseLife;
        for (int L = 0; L < 3; ++L) {
            for (int i = 0; i < counts[L]; ++i) {
                const uint32_t id = (uint32_t)(L * 4099 + i) * 2654435761u + P.seed * 40503u + 7919u;
                const float hx = F.lx0 + hash1(id + 1u) * F.lw;
                const float hy = F.ly0 + hash1(id + 2u) * F.lh;
                const float o = bwBaseOrder(F, hx, hy, (float)F.cell * 0.5f)
                              + bwRaggedAt(F, hx, hy, P.seed);
                const float a = (F.front - (o - life * 0.5f)) / life;
                if (a <= 0.0f || a >= 1.0f) continue;
                const float env = std::min(1.0f, std::min(a / 0.2f, (1.0f - a) / 0.3f));
                static const float mult[4] = { 0.5f, 1.0f, 1.0f, 2.0f };
                const float sizePx = P.looseSize * mult[std::min(3, (int)(hash1(id + 3u) * 4.0f))];

                const float z = depths[L] * (0.75f + 0.5f * hash1(id + 4u));
                float wpp = 1.0f;
                const float dAmt = P.drift * (0.5f + hash1(id + 5u));
                const float wob = (vnoise1(P.time * 0.7f + hash1(id + 6u) * 40.0f, id) - 0.5f);
                const float along = (a - 0.5f) * 2.0f * dAmt + wob * P.drift * 0.3f;
                const float side = (hash1(id + 8u) - 0.5f) * dAmt * 0.6f * a;
                float Dx = F.dirx, Dy = F.diry;
                if (P.reverse) { Dx = -Dx; Dy = -Dy; }
                const float sx = hx + Dx * along - Dy * side;
                const float sy = hy + Dy * along + Dx * side;
                const V3 pos = g3Anchor(P.cam, sx, sy, z, &wpp);

                BWBox b;
                b.O = pos;
                b.hw = b.hh = sizePx * 0.5f * env * wpp;
                b.T = P.thickness * 0.6f * wpp * env;
                b.flat = true;
                b.castsShadow = true;
                b.e = 1.0f - env;
                b.serial = serial++;
                bool useReveal = P.looseColour == BW_LOOSE_REVEAL;
                if (P.looseColour == BW_LOOSE_AUTO) useReveal = (o - F.front) > 0.0f;
                if (useReveal) {
                    b.col[0] = F.revCol[0]; b.col[1] = F.revCol[1]; b.col[2] = F.revCol[2];
                } else {
                    float c[4];
                    bwFetchSrc(F, std::floor(hx) + 0.5f, std::floor(hy) + 0.5f, c);
                    if (c[3] < 0.05f) continue;
                    b.col[0] = c[0] / c[3]; b.col[1] = c[1] / c[3]; b.col[2] = c[2] / c[3];
                }
                if (b.hw < 0.3f) continue;
                if (z > 0.5f) {
                    b.fogK = P.fog * saturate(z / std::max(1.0f, P.fogDist));
                    farL.push_back(b);
                } else {
                    nearL.push_back(b);
                }
            }
        }
    }

    /* ---- depth sort + blur radius ---- */
    auto prep = [&](std::vector<BWBox>& L) {
        size_t n = 0;
        for (size_t k = 0; k < L.size(); ++k) {
            const P3 c = g3Project(P.cam, L[k].O);
            if (!c.ok) continue;
            L[k].depth = c.depth;
            L[k].blur = P.dofOn ? std::fabs(L[k].O.z - P.focusDepth) * P.dofRatio : 0.0f;
            L[n++] = L[k];
        }
        L.resize(n);
        std::sort(L.begin(), L.end(), [](const BWBox& x, const BWBox& y) {
            if (x.depth != y.depth) return x.depth > y.depth;
            return x.serial < y.serial;
        });
    };
    prep(farL); prep(nearL);

    /* ---- shadows ----
     * A box in front of the plane drops its footprint ONTO the plane (z = 0)
     * and that is projected, so the shadow is the block's true size and stays
     * put under a moving camera. A box behind the plane shadows what is behind
     * it. Two masks, because a block behind the picture cannot darken the
     * picture. */
    const bool shadows = P.shadowOn && !P.blocksOnly && P.shadowOpacity > 0.005f;
    Plane shFar, shNear;
    bool anyFarSh = false, anyNearSh = false;
    if (shadows) {
        const float sa = P.shadowDeg * kPI / 180.0f - kPI * 0.5f;
        const float sdx = std::cos(sa), sdy = std::sin(sa);
        const float refH = std::max(4.0f, (float)(F.cell << F.levels));
        static const float sgx[4] = { -1, 1, 1, -1 }, sgy[4] = { -1, -1, 1, 1 };
        auto cast = [&](const std::vector<BWBox>& L, Plane& M, bool& any, bool onPlane) {
            for (size_t k = 0; k < L.size(); ++k) {
                const BWBox& b = L[k];
                if (!b.castsShadow) continue;
                const float hgt = 0.3f + 0.7f * saturate(std::fabs(b.O.z) / refH);
                float qx[4], qy[4]; bool ok = true;
                for (int i = 0; i < 4 && ok; ++i) {
                    V3 c = b.O + b.ex * (sgx[i] * b.hw) + b.ey * (sgy[i] * b.hh);
                    if (onPlane) c.z = 0.0f;
                    c.x += sdx * P.shadowDist * hgt; c.y += sdy * P.shadowDist * hgt;
                    const P3 s = g3Project(P.cam, c);
                    ok = s.ok; qx[i] = s.x; qy[i] = s.y;
                }
                if (!ok) continue;
                if (!any) { M.init(w, h); any = true; }
                bwMaskQuad(M, w, h, qx, qy, b.opacity * (1.0f - 0.5f * b.e));
            }
        };
        cast(farL, shFar, anyFarSh, false);
        cast(nearL, shNear, anyNearSh, true);
    }
    auto applyShadow = [&](Plane& M) {
        blurPlane(M, P.shadowSoft);
        #pragma omp parallel for
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                const float k = 1.0f - saturate(M.v[i]) * saturate(P.shadowOpacity);
                R.v[i] *= k; G.v[i] *= k; B.v[i] *= k;
            }
        }
    };

    /* ---- a depth-sorted list, with depth of field ----
     * Boxes are drawn far to near. With DoF on, consecutive boxes that share a
     * blur level are drawn into a scratch layer, blurred once and composited —
     * one pass per level actually present, not per box. Level 0 (in focus)
     * goes straight to the frame. */
    Plane sR, sG, sB, sA;
    auto drawList = [&](std::vector<BWBox>& L) {
        const float stepPx = 2.0f;
        int cur = 0; bool dirty = false;
        auto flush = [&]() {
            if (!dirty) return;
            const float rad = (float)cur * stepPx;
            blurPlane(sR, rad); blurPlane(sG, rad); blurPlane(sB, rad); blurPlane(sA, rad);
            #pragma omp parallel for
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const size_t i = (size_t)y * w + x;
                    const float ia = 1.0f - saturate(sA.v[i]);
                    R.v[i] = sR.v[i] + R.v[i] * ia; G.v[i] = sG.v[i] + G.v[i] * ia;
                    B.v[i] = sB.v[i] + B.v[i] * ia; A.v[i] = sA.v[i] + A.v[i] * ia;
                    sR.v[i] = sG.v[i] = sB.v[i] = sA.v[i] = 0.0f;
                }
            }
            dirty = false;
        };
        for (size_t k = 0; k < L.size(); ++k) {
            const int lvl = std::min(16, (int)(L[k].blur / stepPx + 0.5f));
            if (lvl != cur) { flush(); cur = lvl; }
            if (lvl == 0) {
                bwDrawBox(F, R, G, B, A, L[k]);
            } else {
                if (sR.v.size() != N) { sR.init(w, h); sG.init(w, h); sB.init(w, h); sA.init(w, h); }
                bwDrawBox(F, sR, sG, sB, sA, L[k]);
                dirty = true;
            }
        }
        flush();
    };

    /* ---- 4. far layer: seen only through the holes ---- */
    if (anyFarSh) applyShadow(shFar);
    drawList(farL);

    /* ---- 5. the picture plane ---- */
    {
        const int nf = (int)fast.size();
        #pragma omp parallel for
        for (int k = 0; k < nf; ++k) {
            const BWTile& t = *fast[k];
            const int xa = std::max(0, (int)t.x0), xb = std::min(w, (int)t.x1);
            const int ya = std::max(0, (int)t.y0), yb = std::min(h, (int)t.y1);
            for (int y = ya; y < yb; ++y) {
                const int syy = y - orgY;
                if (syy < 0 || syy >= src->h) continue;
                const PF_Pixel* sp = src->row(syy);
                for (int x = xa; x < xb; ++x) {
                    const int sxx = x - orgX;
                    if (sxx < 0 || sxx >= src->w) continue;
                    const size_t i = (size_t)y * w + x;
                    const float a = sp[sxx].alpha / 255.0f;
                    R.v[i] = sp[sxx].red / 255.0f * a; G.v[i] = sp[sxx].green / 255.0f * a;
                    B.v[i] = sp[sxx].blue / 255.0f * a; A.v[i] = a;
                }
            }
        }
        for (size_t k = 0; k < statics.size(); ++k) bwDrawBox(F, R, G, B, A, statics[k]);
    }
    if (anyNearSh) applyShadow(shNear);
    if (P.dofOn) {
        const float r0 = std::fabs(P.focusDepth) * P.dofRatio;
        if (r0 >= 0.75f) { blurPlane(R, r0); blurPlane(G, r0); blurPlane(B, r0); blurPlane(A, r0); }
    }

    /* ---- 6. everything on or in front of the plane ---- */
    drawList(nearL);

    /* ---- 7. glow on the front: emissive, so additive and unsorted ---- */
    if (P.glowOn && P.glow > 0.005f && P.glowRadius >= 0.5f) {
        Plane M; bool any = false;
        static const float sgx[4] = { -1, 1, 1, -1 }, sgy[4] = { -1, -1, 1, 1 };
        auto mark = [&](const std::vector<BWBox>& L) {
            for (size_t k = 0; k < L.size(); ++k) {
                const BWBox& b = L[k];
                if (b.rim <= 0.002f) continue;
                float qx[4], qy[4]; bool ok = true;
                for (int i = 0; i < 4 && ok; ++i) {
                    const P3 s = g3Project(P.cam, b.O + b.ex * (sgx[i] * b.hw) + b.ey * (sgy[i] * b.hh));
                    ok = s.ok; qx[i] = s.x; qy[i] = s.y;
                }
                if (!ok) continue;
                if (!any) { M.init(w, h); any = true; }
                bwMaskQuad(M, w, h, qx, qy, b.rim * b.opacity);
            }
        };
        mark(farL); mark(nearL);
        if (any) {
            blurPlane(M, P.glowRadius);
            #pragma omp parallel for
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    const size_t i = (size_t)y * w + x;
                    const float g = saturate(M.v[i] * P.glow * 1.4f);
                    if (g <= 0.0f) continue;
                    R.v[i] = std::min(1.0f, R.v[i] + P.glowRGB[0] * g);
                    G.v[i] = std::min(1.0f, G.v[i] + P.glowRGB[1] * g);
                    B.v[i] = std::min(1.0f, B.v[i] + P.glowRGB[2] * g);
                    A.v[i] = 1.0f - (1.0f - saturate(A.v[i])) * (1.0f - g);
                }
            }
        }
    }
    (void)cxL; (void)cyL;
}

/*
 * Premultiplied planes -> an AE world. Every pixel is written (guide gotcha
 * 13): the buffer AE hands over is recycled, not cleared.
 */
inline void bwWriteOut(Img& dst, int w, int h, const Plane& R, const Plane& G,
                       const Plane& B, const Plane& A) {
    #pragma omp parallel for
    for (int y = 0; y < h; ++y) {
        PF_Pixel* dp = dst.row(y);
        const float* r = R.row(y); const float* g = G.row(y);
        const float* b = B.row(y); const float* a = A.row(y);
        for (int x = 0; x < w; ++x) {
            const float av = saturate(a[x]);
            if (av <= 0.002f) {
                dp[x].alpha = 0; dp[x].red = 0; dp[x].green = 0; dp[x].blue = 0;
                continue;
            }
            dp[x].alpha = to8(av);
            dp[x].red   = to8(r[x] / av);
            dp[x].green = to8(g[x] / av);
            dp[x].blue  = to8(b[x] / av);
        }
    }
}

/*
 * How far outside the layer the current settings can draw, in full-res pixels
 * (the caller applies the downsample). Derived from the parameters, not a
 * constant (guide gotcha 21): Pop with nothing loose needs no margin at all,
 * and a Fly To Lens with a wide spread needs a lot.
 */
inline float bwMargin(const BlockWipeParams& P) {
    const float maxBlock = P.cell * (float)(1 << std::min(5, std::max(0, P.levels)));
    float m = 0.0f;
    if (P.glowOn) m += P.glowRadius * 2.0f;
    if (P.looseOn && (P.farCount + P.midCount + P.nearCount) > 0)
        m = std::max(m, P.looseSize + P.drift * 0.75f);
    switch (P.exitStyle) {
        case BW_EXIT_FLIP:  m += maxBlock; break;
        case BW_EXIT_FALL:  m += maxBlock * 0.5f + P.spread * P.travel * 0.3f; break;
        case BW_EXIT_FLY:
        case BW_EXIT_MIXED: m += maxBlock * 1.5f + P.travel * 0.4f + P.spread * 400.0f; break;
        default: break;
    }
    if (P.shadowOn && P.exitStyle != BW_EXIT_POP) m += P.shadowDist + P.shadowSoft * 2.0f;
    return clampf(m, 0.0f, 2000.0f);
}

} // namespace ztfx

#endif // ZTFX_BLOCKWIPE3D_H
