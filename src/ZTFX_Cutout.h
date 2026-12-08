/*
 * ZTFX_Cutout.h — shared separated-limb ("cutout") rigging for the ZT
 * animator family.
 *
 * WHY THIS EXISTS
 * Every animator in this suite can pose a single flat drawing by warping it.
 * That is convenient and it is always a compromise: a warp cannot make one
 * arm pass cleanly in front of a torso, and pushing it hard smears the line
 * art. The professional answer is the one riggers have always used — cut the
 * character into limb layers and move each one RIGIDLY. No warp, no smear,
 * and limbs overlap properly because they are composited in depth order.
 *
 * This header is the shared implementation so that ZT Walk Cycle, ZT Arm Anim,
 * ZT Leg Anim and the rest all take the same limb layers, with the same
 * conventions, and can be stacked on the same rig.
 *
 * THE CONVENTION (this is the part to get right)
 * Each limb layer is a FULL-SIZE layer with that limb still in its original
 * position — exactly what you get by duplicating the character layer and
 * masking away everything except the arm. Do NOT crop or re-centre the
 * pieces. Because the art is still in place, the rig points you already
 * placed on the drawing define each bone, and no extra per-limb anchor
 * controls are needed: the bone's REST segment says where the limb is, its
 * POSED segment says where it should go, and the pixels are carried across by
 * that rigid transform.
 *
 * Bones with no layer assigned simply are not drawn, so a partial cutout is
 * fine — leave the warped drawing switched on underneath and only the limbs
 * you have actually cut will be replaced.
 */

#pragma once
#include "ZTFX_Common.h"

namespace ztfx {

// Getting at a limb layer.
//
// The SDK states that layer params other than param[0] are NOT filled in at
// render time and must be checked out explicitly. In practice After Effects
// does populate them for classic effects, and the rest of this suite relies on
// that. Rather than bet on either behaviour: take the direct pointer when it
// is valid, and fall back to a real checkout when it is not. Every slot must
// be released again with cutReleaseLayers().
/*
 * CRASH FIX 2026-08-11. These members MUST have default initialisers.
 *
 * Call sites declare `CutLayerSlot slots[N];` on the stack and then acquire
 * only SOME of them - ZT Room Box skips any surface whose checkbox is off.
 * cutReleaseLayers() walks all N and tests `checkedOut`. As a POD with no
 * initialisers that byte was uninitialised STACK GARBAGE, so a skipped slot
 * could test true and hand PF_CHECKIN_PARAM a garbage PF_ParamDef - which is
 * exactly what took After Effects down when the Floor checkbox was unticked
 * (slot 0 never acquired). Zero-init makes a skipped slot inert everywhere at
 * once, for every plugin using this header, present and future.
 */
struct CutLayerSlot {
    PF_LayerDef* ld         = nullptr;
    PF_ParamDef  hold       = {};
    bool         checkedOut = false;
};

inline void cutAcquireLayer(PF_InData* in_data, PF_ParamDef* params[],
                            int paramId, CutLayerSlot& slot) {
    slot.ld = nullptr;
    slot.checkedOut = false;
    if (paramId < 0 || !in_data) return;
    PF_LayerDef* direct = &params[paramId]->u.ld;
    if (direct->data) { slot.ld = direct; return; }
    AEFX_CLR_STRUCT(slot.hold);
    const A_long step = in_data->time_step ? in_data->time_step : 1;
    if (PF_CHECKOUT_PARAM(in_data, paramId, in_data->current_time, step,
                          in_data->time_scale, &slot.hold) == PF_Err_NONE) {
        if (slot.hold.u.ld.data) {
            slot.ld = &slot.hold.u.ld;
            slot.checkedOut = true;
        } else {
            PF_CHECKIN_PARAM(in_data, &slot.hold);
        }
    }
}

inline void cutReleaseLayers(PF_InData* in_data, CutLayerSlot* slots, int n) {
    for (int i = 0; i < n; ++i) {
        if (slots[i].checkedOut) {
            PF_CHECKIN_PARAM(in_data, &slots[i].hold);
            slots[i].checkedOut = false;
            slots[i].ld = nullptr;
        }
    }
}

/*
 * Scoped version of the above, for the common "one layer, used for the whole of
 * Render()" case.
 *
 * ADDED 2026-08-15, after depth maps were reported dead across the suite. Nine
 * plugins read `params[N]->u.ld.data` directly with NO fallback, so whenever
 * After Effects declined to populate the layer param they did not fail loudly --
 * they silently fell back to flat depth (or a procedural dome, in ZT Depth
 * Warp's case), which is indistinguishable from "the depth map does nothing".
 *
 * They were written that way because the manual release is easy to get wrong:
 * every early return in Render() has to remember it. This RAII wrapper removes
 * that reason. Acquire once at the top, use `ld()` wherever the old code used
 * `&params[N]->u.ld`, and the check-in happens on every path automatically.
 */
struct CutLayerScope {
    PF_InData*   in = nullptr;
    CutLayerSlot slot;

    CutLayerScope(PF_InData* in_data, PF_ParamDef* params[], int paramId)
        : in(in_data) { cutAcquireLayer(in_data, params, paramId, slot); }
    ~CutLayerScope() { if (in) cutReleaseLayers(in, &slot, 1); }

    PF_LayerDef* ld() const { return slot.ld; }
    bool valid() const { return slot.ld != nullptr && slot.ld->data != nullptr; }

    CutLayerScope(const CutLayerScope&) = delete;
    CutLayerScope& operator=(const CutLayerScope&) = delete;
};

// One limb: the bone that drives it and the layer its pixels come from.
//
// Every member carries a default so that `CutBone cb[N];` can never leave a
// field holding garbage — the manual-adjust fields in particular must read as
// "no adjustment" in the many call sites that fill this struct field by field.
struct CutBone {
    float r0x = 0.0f, r0y = 0.0f, r1x = 0.0f, r1y = 0.0f;   // rest segment
    float p0x = 0.0f, p0y = 0.0f, p1x = 0.0f, p1y = 0.0f;   // posed segment
    PF_LayerDef* layer = nullptr;   // null / no data = not assigned
    float extent = 0.0f;            // how far from the bone this art reaches

    // MANUAL CORRECTION — the animator's escape hatch.
    //
    // A procedural pose is a guess about a drawing the plugin cannot see. When
    // it guesses wrong the limb lands off the body, and no amount of tuning the
    // gait fixes a mismatch between the rig's idea of a hip and where the hip
    // was actually drawn. These four values are a rigid transform applied to
    // the limb's art in POSED space, about the posed bone origin, so the fix is
    // "nudge this leg back onto the hip" rather than "re-solve the walk".
    float adjDX = 0.0f, adjDY = 0.0f;   // pixel offset
    float adjRot = 0.0f;                // radians, about the posed origin
    float adjScale = 1.0f;              // about the posed origin
};

// Rigid inverse map for one bone: posed space -> rest space.
struct CutXform { float c, s, r0x, r0y, p0x, p0y; };

inline CutXform cutSolve(const CutBone& b, bool stretch) {
    CutXform x;
    const float rdx = b.r1x - b.r0x, rdy = b.r1y - b.r0y;
    const float pdx = b.p1x - b.p0x, pdy = b.p1y - b.p0y;
    const float rl = std::sqrt(rdx * rdx + rdy * rdy);
    const float pl = std::sqrt(pdx * pdx + pdy * pdy);
    const float th = std::atan2(rdy, rdx) - std::atan2(pdy, pdx);
    // stretch = let a lengthened bone stretch its art (foreshortening);
    // otherwise the limb stays rigid and only rotates.
    const float sc = (stretch && pl > 1e-4f) ? clampf(rl / pl, 0.25f, 4.0f) : 1.0f;
    x.c = std::cos(th) * sc;
    x.s = std::sin(th) * sc;
    x.r0x = b.r0x; x.r0y = b.r0y;
    x.p0x = b.p0x; x.p0y = b.p0y;
    return x;
}

// Undo one bone's manual adjustment: screen point -> the point it would have
// been at before the nudge. Backward map, so every stage runs in reverse.
inline void cutUndoAdjust(const CutBone& b, float Lx, float Ly,
                          float& outX, float& outY) {
    const float vx = Lx - b.p0x - b.adjDX;
    const float vy = Ly - b.p0y - b.adjDY;
    if (b.adjRot == 0.0f && b.adjScale == 1.0f) {
        outX = b.p0x + vx; outY = b.p0y + vy; return;
    }
    const float c = std::cos(-b.adjRot), s = std::sin(-b.adjRot);
    const float inv = (std::fabs(b.adjScale) > 1e-4f) ? 1.0f / b.adjScale : 1.0f;
    outX = b.p0x + (vx * c - vy * s) * inv;
    outY = b.p0y + (vx * s + vy * c) * inv;
}

// HOW FAR THIS LIMB'S ART ACTUALLY REACHES.
//
// The draw box used to be the posed bone grown by an extent derived from the
// bone's own influence radius. That is a guess about the art made from the
// skeleton, and for a short bone carrying big art it guesses far too small —
// which is exactly why assigning a head layer made the head vanish: the head
// bone is short, so its box was a sliver and the head fell outside it. Hands,
// feet and hair were being clipped the same way, less visibly.
//
// The layer knows the answer. Scan its alpha for a bounding box and measure the
// furthest corner from the REST origin; that distance, divided by the pose's
// scale, is how far the art can reach from the POSED origin. Strided because a
// bounding box does not need every pixel, then padded by the stride so the scan
// can never come in under the true extent.
inline float cutAlphaExtent(const Img& lay, float r0x, float r0y, float poseScale) {
    const int stride = (lay.w > 1400 || lay.h > 1400) ? 4 : 2;
    int bx0 = lay.w, by0 = lay.h, bx1 = -1, by1 = -1;
    for (int y = 0; y < lay.h; y += stride) {
        const PF_Pixel* p = lay.row(y);
        for (int x = 0; x < lay.w; x += stride) {
            if (p[x].alpha == 0) continue;
            if (x < bx0) bx0 = x;
            if (x > bx1) bx1 = x;
            if (y < by0) by0 = y;
            if (y > by1) by1 = y;
        }
    }
    if (bx1 < 0) return 0.0f;                 // fully transparent layer
    bx0 -= stride; by0 -= stride;
    bx1 += stride; by1 += stride;

    float far2 = 0.0f;
    const float cxs[2] = { (float)bx0, (float)bx1 };
    const float cys[2] = { (float)by0, (float)by1 };
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 2; ++j) {
            const float dx = cxs[i] - r0x, dy = cys[j] - r0y;
            far2 = std::max(far2, dx * dx + dy * dy);
        }
    }
    const float sc = (std::fabs(poseScale) > 1e-4f) ? std::fabs(poseScale) : 1.0f;
    return std::sqrt(far2) / sc + 2.0f;
}

// Grow a draw box to cover a bone's manual adjustment.
inline void cutGrowForAdjust(const CutBone& b, float& minX, float& minY,
                             float& maxX, float& maxY) {
    const float sc = std::max(1.0f, std::fabs(b.adjScale));
    const float cx = b.p0x, cy = b.p0y;
    minX = cx + (minX - cx) * sc + b.adjDX;
    maxX = cx + (maxX - cx) * sc + b.adjDX;
    minY = cy + (minY - cy) * sc + b.adjDY;
    maxY = cy + (maxY - cy) * sc + b.adjDY;
    if (b.adjRot != 0.0f) {
        // A rotated box needs the circumscribing box; half the diagonal about
        // the pivot is the cheap conservative bound.
        const float hw = (maxX - minX) * 0.5f, hh = (maxY - minY) * 0.5f;
        const float mx = (minX + maxX) * 0.5f, my = (minY + maxY) * 0.5f;
        const float d = std::sqrt(hw * hw + hh * hh);
        minX = mx - d; maxX = mx + d;
        minY = my - d; maxY = my + d;
    }
}

// Composite one rigidly-transformed limb layer over dst.
// Only the box around the POSED bone is touched, which both bounds the cost
// and stops a limb layer bleeding pixels that belong to a different limb.
inline void cutDrawBone(Img& dst, const CutBone& b, int ox, int oy,
                        float opacity, bool stretch) {
    if (!b.layer || !b.layer->data) return;
    Img lay;
    lay.init(b.layer);
    if (lay.w <= 0 || lay.h <= 0) return;

    const CutXform X = cutSolve(b, stretch);
    const float poseSc = std::sqrt(X.c * X.c + X.s * X.s);
    const float ext = std::max(b.extent, cutAlphaExtent(lay, b.r0x, b.r0y, poseSc));

    float minX = std::min(b.p0x, b.p1x) - ext;
    float maxX = std::max(b.p0x, b.p1x) + ext;
    float minY = std::min(b.p0y, b.p1y) - ext;
    float maxY = std::max(b.p0y, b.p1y) + ext;
    cutGrowForAdjust(b, minX, minY, maxX, maxY);
    int ix0 = (int)std::floor(minX) + ox, ix1 = (int)std::ceil(maxX) + ox;
    int iy0 = (int)std::floor(minY) + oy, iy1 = (int)std::ceil(maxY) + oy;
    if (ix1 < 0 || iy1 < 0 || ix0 >= dst.w || iy0 >= dst.h) return;
    ix0 = std::max(0, ix0); iy0 = std::max(0, iy0);
    ix1 = std::min(dst.w - 1, ix1); iy1 = std::min(dst.h - 1, iy1);

    const bool adjusted = (b.adjDX != 0.0f || b.adjDY != 0.0f
                        || b.adjRot != 0.0f || b.adjScale != 1.0f);

    for (int y = iy0; y <= iy1; ++y) {
        PF_Pixel* dp = dst.row(y);
        const float Ly = (float)(y - oy);
        for (int x = ix0; x <= ix1; ++x) {
            float Lx = (float)(x - ox), Ay = Ly;
            if (adjusted) cutUndoAdjust(b, Lx, Ly, Lx, Ay);
            const float vx = Lx - X.p0x, vy = Ay - X.p0y;
            const float sx = X.r0x + vx * X.c - vy * X.s;
            const float sy = X.r0y + vx * X.s + vy * X.c;
            if (sx < -1.0f || sy < -1.0f ||
                sx > (float)lay.w || sy > (float)lay.h) continue;
            float c[4];
            sampleBilinear(lay, sx, sy, c);
            const float a = (c[0] / 255.0f) * opacity;
            if (a <= 0.002f) continue;
            dp[x].red   = to8x(lerpf((float)dp[x].red,   c[1], a));
            dp[x].green = to8x(lerpf((float)dp[x].green, c[2], a));
            dp[x].blue  = to8x(lerpf((float)dp[x].blue,  c[3], a));
            dp[x].alpha = to8x((float)dp[x].alpha
                             + (255.0f - (float)dp[x].alpha) * a);
        }
    }
}

// True when at least one limb layer is actually connected, so a plugin can
// skip the whole cutout path when the user has not cut anything up yet.
inline bool cutAnyAssigned(const CutBone* bones, int n) {
    for (int i = 0; i < n; ++i)
        if (bones[i].layer && bones[i].layer->data) return true;
    return false;
}

// ---------------------------------------------------------------------------
// THE SHARED SLOT SET
//
// Every animator exposes the SAME eight slots in the same order, so one cut-up
// character wires into any of them identically. A plugin articulates whatever
// it is actually about — Leg Anim moves the legs, Arm Anim moves the arms —
// and every other part simply rides the torso bone. That matters: without it,
// turning cutout on in Leg Anim would make the head and arms disappear,
// because nothing would draw them.
//
// Draw order is a number per slot, low = furthest back, so it can be typed to
// match whatever order the PSD layers are stacked in.
// ---------------------------------------------------------------------------
/*
 * SLOTS ARE APPEND-ONLY. The first eight are the original set and their indices
 * are stored in saved comps as Depth Order values -- reordering them moves every
 * existing cutout rig's draw order.
 *
 * The second ten exist because the skeleton grew joints the slots could not
 * address. Legs have had a knee for a long time and arms gained an elbow, but a
 * cutout could only ever be a WHOLE arm or a WHOLE leg, so the joint was
 * invisible to the rigid path -- a bent elbow could only be drawn by the warp.
 * Splitting at the joint is what makes cutout mode able to hold a pose the mesh
 * has to smear.
 */
/*
 * The soft PAIRS are slots of their own because a pair is not a bigger version
 * of a single piece. ZTFX_Soft.h drives left and right on separate springs with
 * the right side listening a few frames later -- a perfectly mirrored bounce is
 * the loudest tell that motion was generated rather than animated, and one
 * merged shape cannot produce that asymmetry at all. The original single
 * `ZTC_BREAST` stays for art cut as one piece.
 */
#define ZT_CUT_SLOTS 23
enum {
    ZTC_LEG_R = 0, ZTC_LEG_L, ZTC_CHEST, ZTC_BREAST,
    ZTC_COAT, ZTC_ARM_R, ZTC_ARM_L, ZTC_HEAD,
    // appended 2026-08-14 -- never insert above this line
    ZTC_FARM_R, ZTC_FARM_L, ZTC_SHIN_R, ZTC_SHIN_L,
    ZTC_HAND_R, ZTC_HAND_L, ZTC_FOOT_R, ZTC_FOOT_L,
    ZTC_NECK, ZTC_HAIR,
    // soft pairs, appended 2026-08-14
    ZTC_BREAST_R, ZTC_BREAST_L, ZTC_ASS, ZTC_ASS_R, ZTC_ASS_L
};

// Default depth, read straight off a typical cutout PSD (bottom layer first).
// The appended parts sit just in front of the limb they belong to, which is how
// a hand-stacked PSD orders them: forearm over arm, shin over thigh.
static const float kCutDefaultOrder[ZT_CUT_SLOTS] = {
    1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f,
    6.5f, 7.5f, 1.5f, 2.5f, 6.8f, 7.8f, 1.8f, 2.8f,
    2.9f, 8.5f,
    4.05f, 4.1f, 2.6f, 2.65f, 2.7f
};

struct CutPart {
    CutBone bone[2];
    int     nBones;
    float   order;
    bool    used;
};

inline float cutDistSeg(float px, float py, float ax, float ay,
                        float bx, float by) {
    const float vx = bx - ax, vy = by - ay;
    const float wx = px - ax, wy = py - ay;
    const float vv = vx * vx + vy * vy;
    float t = (vv > 1e-6f) ? (wx * vx + wy * vy) / vv : 0.0f;
    t = clampf(t, 0.0f, 1.0f);
    const float dx = wx - vx * t, dy = wy - vy * t;
    return std::sqrt(dx * dx + dy * dy);
}

// Draw ONE layer skinned across a CHAIN of bones.
//
// Most people do not cut a character at the elbow and the knee — they cut off
// a whole arm and a whole leg, because that is what the drawing supports. A
// whole arm still has to bend in the middle, so it cannot be moved by a single
// rigid transform. This blends between the chain's bones by distance, so the
// limb rotates rigidly along its length and only deforms across the joint
// itself, which is exactly where a real cutout rig puts its joint patch.
//
// All entries share bones[0].layer.
//
// THE BEND BUG THIS SOLVES — same one ZTFX_Skin.h documents, which the cutout
// path never received. The old version averaged the mapped COORDINATES from
// each bone's rigid transform. That is componentwise matrix averaging in
// disguise, and the average of two rotation matrices is not a rotation: at a
// 90-degree bend the blend carries a scale of cos(45) = 0.707, so the limb
// loses thirty percent of its width right at the joint, and at a full fold it
// collapses to nothing. It is why limb mode still warped heavily on a knee
// strike even though every limb had a real layer assigned — the "warp" was not
// the warp path at all, it was this blend eating the joint.
//
// The fix is the same: blend the ROTATION and renormalise. Summing unit vectors
// and dividing by the sum's own length is the shortest-arc mean, exact for one
// bone, always determinant 1 — so a knee can fold flat and keep its width.
inline void cutDrawChain(Img& dst, const CutBone* bones, int n, int ox, int oy,
                         float opacity, bool stretch, float falloff) {
    if (n <= 0) return;
    PF_LayerDef* src = bones[0].layer;
    if (!src || !src->data) return;
    Img lay;
    lay.init(src);
    if (lay.w <= 0 || lay.h <= 0) return;
    if (n == 1) { cutDrawBone(dst, bones[0], ox, oy, opacity, stretch); return; }

    const int m = (n > 4) ? 4 : n;
    CutXform X[4];
    float rad[4], uc[4], us[4], usc[4];
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (int i = 0; i < m; ++i) {
        X[i] = cutSolve(bones[i], stretch);
        // cutSolve folds the scale into c/s; split it back out so the rotation
        // can be averaged as a direction and the scale as a number.
        const float mag = std::sqrt(X[i].c * X[i].c + X[i].s * X[i].s);
        usc[i] = (mag > 1e-6f) ? mag : 1.0f;
        uc[i] = (mag > 1e-6f) ? X[i].c / mag : 1.0f;
        us[i] = (mag > 1e-6f) ? X[i].s / mag : 0.0f;

        const float dx = bones[i].r1x - bones[i].r0x;
        const float dy = bones[i].r1y - bones[i].r0y;
        rad[i] = std::max(6.0f, std::sqrt(dx * dx + dy * dy) * 0.60f);

        const float ext = std::max(bones[i].extent,
                                   cutAlphaExtent(lay, bones[i].r0x, bones[i].r0y, usc[i]));
        float aX0 = std::min(bones[i].p0x, bones[i].p1x) - ext;
        float aX1 = std::max(bones[i].p0x, bones[i].p1x) + ext;
        float aY0 = std::min(bones[i].p0y, bones[i].p1y) - ext;
        float aY1 = std::max(bones[i].p0y, bones[i].p1y) + ext;
        cutGrowForAdjust(bones[i], aX0, aY0, aX1, aY1);
        minX = std::min(minX, aX0); maxX = std::max(maxX, aX1);
        minY = std::min(minY, aY0); maxY = std::max(maxY, aY1);
    }
    int ix0 = (int)std::floor(minX) + ox, ix1 = (int)std::ceil(maxX) + ox;
    int iy0 = (int)std::floor(minY) + oy, iy1 = (int)std::ceil(maxY) + oy;
    if (ix1 < 0 || iy1 < 0 || ix0 >= dst.w || iy0 >= dst.h) return;
    ix0 = std::max(0, ix0); iy0 = std::max(0, iy0);
    ix1 = std::min(dst.w - 1, ix1); iy1 = std::min(dst.h - 1, iy1);

    // The chain shares one layer, so one adjustment governs the whole limb;
    // take it from the root bone.
    const CutBone& adj = bones[0];
    const bool adjusted = (adj.adjDX != 0.0f || adj.adjDY != 0.0f
                        || adj.adjRot != 0.0f || adj.adjScale != 1.0f);

    // Softening the near field rounds the inside of a hard bend: it stops one
    // bone owning the pixels right against it and lets its neighbour share.
    const float jointRound = 0.12f;

    for (int y = iy0; y <= iy1; ++y) {
        PF_Pixel* dp = dst.row(y);
        const float Ly = (float)(y - oy);
        for (int x = ix0; x <= ix1; ++x) {
            float Lx = (float)(x - ox), Ay = Ly;
            if (adjusted) cutUndoAdjust(adj, Lx, Ly, Lx, Ay);

            float sumW = 0.0f;
            float cAcc = 0.0f, sAcc = 0.0f, scAcc = 0.0f;
            float pxAcc = 0.0f, pyAcc = 0.0f, rxAcc = 0.0f, ryAcc = 0.0f;
            for (int i = 0; i < m; ++i) {
                const float d = cutDistSeg(Lx, Ay, bones[i].p0x, bones[i].p0y,
                                           bones[i].p1x, bones[i].p1y);
                float q = d / rad[i];
                q = std::sqrt(q * q + jointRound * jointRound);
                const float wg = 1.0f / (0.02f + std::pow(q, falloff));
                cAcc += uc[i] * wg;  sAcc += us[i] * wg;  scAcc += usc[i] * wg;
                pxAcc += X[i].p0x * wg; pyAcc += X[i].p0y * wg;
                rxAcc += X[i].r0x * wg; ryAcc += X[i].r0y * wg;
                sumW += wg;
            }
            if (sumW < 1e-6f) continue;
            const float inv = 1.0f / sumW;
            const float mag = std::sqrt(cAcc * cAcc + sAcc * sAcc);
            if (mag < 1e-6f) continue;
            const float rc = cAcc / mag, rs = sAcc / mag;   // THE FIX
            const float sc = scAcc * inv;
            const float pxv = pxAcc * inv, pyv = pyAcc * inv;
            const float rxv = rxAcc * inv, ryv = ryAcc * inv;

            const float vx = Lx - pxv, vy = Ay - pyv;
            const float fx = rxv + (vx * rc - vy * rs) * sc;
            const float fy = ryv + (vx * rs + vy * rc) * sc;
            if (fx < -1.0f || fy < -1.0f ||
                fx > (float)lay.w || fy > (float)lay.h) continue;
            float c[4];
            sampleBilinear(lay, fx, fy, c);
            const float a = (c[0] / 255.0f) * opacity;
            if (a <= 0.002f) continue;
            dp[x].red   = to8x(lerpf((float)dp[x].red,   c[1], a));
            dp[x].green = to8x(lerpf((float)dp[x].green, c[2], a));
            dp[x].blue  = to8x(lerpf((float)dp[x].blue,  c[3], a));
            dp[x].alpha = to8x((float)dp[x].alpha
                             + (255.0f - (float)dp[x].alpha) * a);
        }
    }
}

// Draw every assigned part, furthest back first. A part with two bones and
// only one layer is a whole limb and gets skinned across the joint.
inline void cutDrawParts(Img& dst, CutPart* parts, int n, int ox, int oy,
                         float opacity, bool stretch, float falloff) {
    int idx[ZT_CUT_SLOTS * 2];
    int m = 0;
    for (int i = 0; i < n && m < ZT_CUT_SLOTS * 2; ++i) {
        if (!parts[i].used) continue;
        if (!parts[i].bone[0].layer || !parts[i].bone[0].layer->data) continue;
        idx[m++] = i;
    }
    // insertion sort by depth; n is tiny
    for (int a = 1; a < m; ++a) {
        const int key = idx[a];
        int b = a - 1;
        while (b >= 0 && parts[idx[b]].order > parts[key].order) {
            idx[b + 1] = idx[b];
            --b;
        }
        idx[b + 1] = key;
    }
    for (int k = 0; k < m; ++k) {
        CutPart& p = parts[idx[k]];
        if (p.nBones >= 2) {
            const bool split = p.bone[1].layer && p.bone[1].layer->data
                            && p.bone[1].layer != p.bone[0].layer;
            if (split) {
                cutDrawBone(dst, p.bone[0], ox, oy, opacity, stretch);
                cutDrawBone(dst, p.bone[1], ox, oy, opacity, stretch);
            } else {
                CutBone chain[2] = { p.bone[0], p.bone[1] };
                chain[1].layer = p.bone[0].layer;
                cutDrawChain(dst, chain, 2, ox, oy, opacity, stretch, falloff);
            }
        } else {
            cutDrawBone(dst, p.bone[0], ox, oy, opacity, stretch);
        }
    }
}

// Fill a CutBone from a plain rest/posed segment pair.
inline void cutSetBone(CutBone& b, float r0x, float r0y, float r1x, float r1y,
                       float p0x, float p0y, float p1x, float p1y,
                       PF_LayerDef* layer, float extent) {
    b.r0x = r0x; b.r0y = r0y; b.r1x = r1x; b.r1y = r1y;
    b.p0x = p0x; b.p0y = p0y; b.p1x = p1x; b.p1y = p1y;
    b.layer = layer;
    b.extent = extent;
}

// ---------------------------------------------------------------------------
// PER-LIMB MANUAL ADJUSTMENT
// ---------------------------------------------------------------------------

struct CutAdjust {
    float dx = 0.0f, dy = 0.0f;   // pixels, already downsample-scaled
    float rotDeg = 0.0f;
    float scalePct = 100.0f;
};

inline bool cutAdjustIsIdentity(const CutAdjust& a) {
    return a.dx == 0.0f && a.dy == 0.0f && a.rotDeg == 0.0f && a.scalePct == 100.0f;
}

// Stamp an adjustment onto every bone of a part. A whole limb shares one layer
// so it must share one adjustment, or the two halves would slide apart.
inline void cutApplyAdjust(CutPart& p, const CutAdjust& a) {
    if (cutAdjustIsIdentity(a)) return;
    const float rot = a.rotDeg * kPI / 180.0f;
    const float sc = a.scalePct / 100.0f;
    for (int i = 0; i < p.nBones && i < 2; ++i) {
        p.bone[i].adjDX = a.dx;
        p.bone[i].adjDY = a.dy;
        p.bone[i].adjRot = rot;
        p.bone[i].adjScale = (std::fabs(sc) > 1e-4f) ? sc : 1.0f;
    }
}

// ---------------------------------------------------------------------------
// MASTER RIG TRANSFORM
//
// Position, scale and rotation for the WHOLE solved rig, about a centre. The
// rig points are placed on the drawing and the pose is solved from them, so
// there was previously no way to say "the same performance, but smaller and
// over there" — the only option was to drag every handle. This transforms the
// posed skeleton after solving, which moves the warp and the cutout limbs
// together because both read the same bones.
// ---------------------------------------------------------------------------

struct CutMaster {
    float cx = 0.0f, cy = 0.0f;   // centre it pivots and scales about
    float dx = 0.0f, dy = 0.0f;   // pixels
    float scale = 1.0f;
    float rot = 0.0f;             // radians
};

inline bool cutMasterIsIdentity(const CutMaster& m) {
    return m.dx == 0.0f && m.dy == 0.0f && m.scale == 1.0f && m.rot == 0.0f;
}

inline void cutMasterPoint(const CutMaster& m, float x, float y,
                           float& outX, float& outY) {
    const float vx = (x - m.cx) * m.scale, vy = (y - m.cy) * m.scale;
    if (m.rot == 0.0f) {
        outX = m.cx + vx + m.dx; outY = m.cy + vy + m.dy; return;
    }
    const float c = std::cos(m.rot), s = std::sin(m.rot);
    outX = m.cx + vx * c - vy * s + m.dx;
    outY = m.cy + vx * s + vy * c + m.dy;
}

// Inverse — for backward-mapped warps, which need to ask "which pre-master
// point does this screen pixel come from".
inline void cutMasterUnpoint(const CutMaster& m, float x, float y,
                             float& outX, float& outY) {
    float vx = x - m.dx - m.cx, vy = y - m.dy - m.cy;
    if (m.rot != 0.0f) {
        const float c = std::cos(-m.rot), s = std::sin(-m.rot);
        const float tx = vx * c - vy * s;
        vy = vx * s + vy * c;
        vx = tx;
    }
    const float inv = (std::fabs(m.scale) > 1e-4f) ? 1.0f / m.scale : 1.0f;
    outX = m.cx + vx * inv;
    outY = m.cy + vy * inv;
}

// Move a bone's POSED segment only. The rest segment must stay where the art
// is, because that is what the backward map samples.
inline void cutMasterBone(const CutMaster& m, CutBone& b) {
    if (cutMasterIsIdentity(m)) return;
    cutMasterPoint(m, b.p0x, b.p0y, b.p0x, b.p0y);
    cutMasterPoint(m, b.p1x, b.p1y, b.p1x, b.p1y);
    b.extent *= std::max(0.05f, std::fabs(m.scale));
}

// ---------------------------------------------------------------------------
// PROPORTION CLAMP
//
// The pose banks are authored in normalised body units and multiplied up by a
// size guess. When that guess does not match the drawing the limb overshoots —
// the "limbs fly" complaint, worst on Sit Rig where the poses reach furthest.
// Clamping the POSED length against the REST length fixes it at the source: a
// limb can never be asked to be longer than the limb that was drawn, whatever
// the pose bank says.
// ---------------------------------------------------------------------------

// reachPct 100 = the posed bone may be exactly as long as the rest bone.
inline void cutClampBone(CutBone& b, float reachPct, float minPct) {
    if (reachPct <= 0.0f) return;   // disabled — never clamp unless asked
    const float rdx = b.r1x - b.r0x, rdy = b.r1y - b.r0y;
    const float restLen = std::sqrt(rdx * rdx + rdy * rdy);
    if (restLen < 1e-3f) return;
    float pdx = b.p1x - b.p0x, pdy = b.p1y - b.p0y;
    const float poseLen = std::sqrt(pdx * pdx + pdy * pdy);
    if (poseLen < 1e-3f) return;
    const float hi = restLen * std::max(0.05f, reachPct / 100.0f);
    const float lo = restLen * std::max(0.02f, minPct / 100.0f);
    const float want = clampf(poseLen, lo, hi);
    if (std::fabs(want - poseLen) < 1e-3f) return;
    const float k = want / poseLen;
    b.p1x = b.p0x + pdx * k;
    b.p1y = b.p0y + pdy * k;
}

// Clamp an IK goal to what the chain can actually reach, BEFORE solving.
// An unreachable goal is what makes a two-bone solver snap the limb straight
// and fling the foot; pulling the goal in first keeps the knee bent.
inline void cutClampGoal(float rootX, float rootY, float chainLen,
                         float& goalX, float& goalY, float reachPct) {
    const float dx = goalX - rootX, dy = goalY - rootY;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float maxD = chainLen * std::max(0.05f, reachPct / 100.0f);
    if (d <= maxD || d < 1e-4f) return;
    const float k = maxD / d;
    goalX = rootX + dx * k;
    goalY = rootY + dy * k;
}

} // namespace ztfx
