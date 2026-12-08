/*
 * ZTFX_FXStudio2D_Presets_Fire.h -- family 2 of 8: FIRE AND HEAT.
 *
 * Ten slots, in the order they appear in the Preset popup.  THE ORDER IS
 * SHIPPED: never reorder, rename the table, or remove a slot.  To author a
 * preset, write its builder above the table and replace that slot's nullptr.
 * Only this file changes; nothing here touches the engine or the registry.
 *
 * How to read a recipe: AUTHORING.md.  Units: 1.0 = the user's Size (300 px).
 * Degrees: 0 = up, clockwise.  Times: fractions of the effect's life.
 */
#pragma once
#include "ZTFX_FXStudio2D.h"

namespace ztfx {
namespace fxs {

/* --------------------------------------------------------- Flame Tongue ---
 * A standing fire.  SUSTAINED: it grows in, then burns for as long as the
 * layer lasts (Progress 50% is the hold), and dies back on release.
 * Built the way cel fire is drawn: a dark outer flame shape, a mid shape
 * inside it, a hot core inside that - three separate drawings, each a row of
 * S-curled tongues whose tops pinch off and rise.
 */
inline void fxsPreset_FlameTongue(FxsPreset& P) {
    P.dur = 20.0f; P.loop = true;
    P.look.glow = 0.45f; P.look.glowRadius = 0.12f; P.look.bloom = 0.35f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.035f; P.look.distRadius = 0.8f;

    // outer flame: the silhouette. Deep red-orange, the tallest and widest.
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.62f; L.emit = EM_LINE; L.emitW = 0.30f; L.z = 0.10f;
        L.shape.count = 7; L.shape.len = 1.45f; L.shape.wid = 0.125f;
        L.shape.taper = 0.55f; L.shape.curl = 0.60f; L.shape.curlFreq = 1.15f;
        L.shape.spread = 30.0f; L.shape.var = 0.62f; L.shape.sub = 0.75f; L.shape.rise = 0.30f;
        L.shape.inner = 0.14f; L.shape.asym = 0.25f;
        fxsTones2(L.tone, 0xD8321A, 0xF2571C, 0.55f);
        L.tone.wDepth = 0.6f; L.tone.wAlong = 0.4f; L.tone.depth = 0.06f;
        L.edge.wobble = 0.012f; L.edge.wobbleFreq = 2.4f;
        L.time.loop = true; L.time.cycle = 0.95f; L.time.redraw = 0.45f;
        L.time.grow = 0.35f; L.time.breakAt = 0.80f;
        // embers that leave the fire and rise
        L.outer.count = 14; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f; L.outer.speed = 1.3f;
        L.outer.spread = 46.0f; L.outer.gravity = -0.25f; L.outer.drag = 0.8f; L.outer.loop = true;
        L.outer.cycle = 1.5f; L.outer.tone = 1; L.outer.core = 4; L.outer.startR = 0.25f;
        L.outer.trail = 0.6f; L.outer.zSpread = 0.4f; L.outer.twinkle = 0.15f;
    }
    // mid flame: orange, sits inside the outer shape
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.64f; L.emit = EM_LINE; L.emitW = 0.22f;
        L.shape.count = 6; L.shape.len = 1.02f; L.shape.wid = 0.095f;
        L.shape.taper = 0.6f; L.shape.curl = 0.55f; L.shape.curlFreq = 1.2f;
        L.shape.spread = 24.0f; L.shape.var = 0.6f; L.shape.sub = 0.6f; L.shape.rise = 0.22f;
        L.shape.inner = 0.12f; L.shape.asym = 0.2f;
        fxsTones2(L.tone, 0xFF8A1E, 0xFFB52E, 0.55f);
        L.tone.wDepth = 0.6f; L.tone.wAlong = 0.4f; L.tone.depth = 0.05f;
        L.edge.wobble = 0.010f; L.edge.wobbleFreq = 2.6f;
        L.time.loop = true; L.time.cycle = 0.80f; L.time.redraw = 0.45f;
        L.time.grow = 0.35f; L.time.breakAt = 0.80f;
    }
    // hot core: yellow into near-white, short and wide at the root
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.66f; L.emit = EM_LINE; L.emitW = 0.14f; L.z = -0.10f;
        L.shape.count = 4; L.shape.len = 0.62f; L.shape.wid = 0.075f;
        L.shape.taper = 0.6f; L.shape.curl = 0.5f; L.shape.curlFreq = 1.3f;
        L.shape.spread = 18.0f; L.shape.var = 0.5f; L.shape.sub = 0.4f; L.shape.rise = 0.14f;
        L.shape.inner = 0.10f;
        fxsTones2(L.tone, 0xFFD84A, 0xFFF6C8, 0.60f);
        L.tone.wDepth = 0.55f; L.tone.wAlong = 0.45f; L.tone.depth = 0.04f;
        L.edge.wobble = 0.008f;
        L.time.loop = true; L.time.cycle = 0.70f; L.time.redraw = 0.45f;
        L.time.grow = 0.35f; L.time.breakAt = 0.80f;
    }
}

/* -------------------------------------------------------------- Fireball ---
 * A burning ball travelling to the right, its flames streaming back.
 * SUSTAINED.  The Direction control turns the whole thing; animate Position
 * to throw it.  Ball = one uneven mass with flake-shaped hot patches inside;
 * tail = two rows of tongues pointing against the travel.
 */
inline void fxsPreset_Fireball(FxsPreset& P) {
    P.dur = 12.0f; P.loop = true;
    P.look.glow = 0.45f; P.look.glowRadius = 0.13f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.030f; P.look.distRadius = 0.7f;

    // tail, outer: long dark-red flames streaming back
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.dir = 270.0f; L.ox = 0.30f; L.emit = EM_LINE; L.emitW = 0.30f; L.z = 0.12f;
        L.shape.count = 6; L.shape.len = 1.65f; L.shape.wid = 0.15f;
        L.shape.taper = 0.6f; L.shape.curl = 0.42f; L.shape.curlFreq = 1.0f;
        L.shape.spread = 14.0f; L.shape.var = 0.6f; L.shape.sub = 0.8f; L.shape.rise = 0.34f;
        L.shape.inner = 0.40f; L.shape.asym = 0.15f;   // the base mass wraps the ball: its dark rim
        fxsTones2(L.tone, 0xC82A16, 0xEE4E1A, 0.5f);
        L.tone.wDepth = 0.5f; L.tone.wAlong = 0.5f; L.tone.depth = 0.06f;
        L.edge.wobble = 0.012f;
        L.time.loop = true; L.time.cycle = 0.55f; L.time.redraw = 0.5f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.outer.count = 12; L.outer.shape = PSH_STREAK; L.outer.size = 0.024f; L.outer.speed = 1.6f;
        L.outer.spread = 30.0f; L.outer.drag = 0.6f; L.outer.loop = true; L.outer.cycle = 0.9f;
        L.outer.tone = 1; L.outer.core = 4; L.outer.startR = 0.3f; L.outer.zSpread = 0.4f;
    }
    // tail, inner: orange
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.dir = 270.0f; L.ox = 0.20f; L.emit = EM_LINE; L.emitW = 0.19f;
        L.shape.count = 5; L.shape.len = 1.0f; L.shape.wid = 0.10f;
        L.shape.taper = 0.6f; L.shape.curl = 0.4f; L.shape.curlFreq = 1.1f;
        L.shape.spread = 10.0f; L.shape.var = 0.55f; L.shape.sub = 0.6f; L.shape.rise = 0.25f;
        fxsTones2(L.tone, 0xFF8A1E, 0xFFC03A, 0.55f);
        L.tone.wDepth = 0.5f; L.tone.wAlong = 0.5f; L.tone.depth = 0.05f;
        L.edge.wobble = 0.010f;
        L.time.loop = true; L.time.cycle = 0.48f; L.time.redraw = 0.5f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // the ball: sits INSIDE the tail's dark base mass (that is its rim), so
    // ball and tail are one drawing.  Orange, a yellow inner shape, a small
    // off-centre white core.
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.ox = 0.22f; L.dir = 90.0f; L.z = -0.08f;
        L.shape.variant = 2; L.shape.len = 0.31f; L.shape.lobes = 7; L.shape.jag = 0.45f;
        L.shape.ecc = 0.92f;
        fxsTones3(L.tone, 0xFF8A1E, 0xFFC83C, 0xFFF6CC, 0.30f, 0.74f);
        L.tone.wDepth = 0.85f; L.tone.depth = 0.20f; L.tone.wCell = 0.18f; L.tone.cell = 0.22f;
        L.tone.chips = 0.0f;
        L.edge.wobble = 0.014f; L.edge.wobbleFreq = 3.2f;
        L.time.loop = true; L.time.cycle = 0.5f; L.time.redraw = 0.6f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* A flame row, the shared way cel fire is laid down in this family: one call
 * per drawing (outer, mid, core).  Only fills fields; every preset below then
 * changes what makes it its own. */
inline FxsLayer& fxsFireRow(FxsPreset& P, int variant, float oy, float emitW, int count,
                            float len, float wid, uint32_t c0, uint32_t c1, float cycle) {
    FxsLayer& L = P.add(ENG_TONGUE);
    L.oy = oy; L.emit = EM_LINE; L.emitW = emitW;
    L.shape.variant = variant; L.shape.count = count; L.shape.len = len; L.shape.wid = wid;
    L.shape.taper = 0.58f; L.shape.curl = 0.55f; L.shape.curlFreq = 1.2f;
    L.shape.spread = 26.0f; L.shape.var = 0.62f; L.shape.sub = 0.6f; L.shape.rise = 0.24f;
    L.shape.asym = 0.25f;
    fxsTones2(L.tone, c0, c1, 0.55f);
    L.tone.wDepth = 0.6f; L.tone.wAlong = 0.4f; L.tone.depth = 0.05f;
    L.edge.wobble = 0.010f; L.edge.wobbleFreq = 2.5f;
    L.time.loop = true; L.time.cycle = cycle; L.time.redraw = 0.45f;
    L.time.grow = 0.35f; L.time.breakAt = 0.80f;
    return L;
}

/* ---------------------------------------------------------- Flame Burst ---
 * ONE-SHOT, 16 frames.  A gout of fire thrown up and out from a point: a pale
 * spiky flash drawing, then a fan of licks that shoots to full size at once,
 * pinches into teardrops and sinks back, with flame flecks thrown clear.
 * Reference: the R2 flame burst (12.6 s) - sharp wedges first, curls after.
 */
inline void fxsPreset_FlameBurst(FxsPreset& P) {
    P.dur = 16.0f;
    P.look.glow = 0.5f; P.look.glowRadius = 0.12f; P.look.bloom = 0.25f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.03f; P.look.distRadius = 0.8f;

    // outer licks: dark red, all round but tallest upward
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.25f; L.z = 0.10f;
        L.shape.count = 9; L.shape.len = 1.75f; L.shape.wid = 0.16f; L.shape.taper = 0.6f;
        L.shape.curl = 0.5f; L.shape.curlFreq = 1.0f; L.shape.spread = 150.0f; L.shape.var = 0.7f;
        L.shape.sub = 0.9f; L.shape.rise = 0.45f; L.shape.inner = 0.20f; L.shape.asym = 0.35f;
        fxsTones2(L.tone, 0xC92C16, 0xF0531A, 0.5f);
        L.tone.wDepth = 0.6f; L.tone.wAlong = 0.4f; L.tone.depth = 0.07f;
        L.edge.wobble = 0.014f; L.edge.wobbleFreq = 2.2f; L.edge.erode = 0.5f; L.edge.holeSize = 0.12f;
        L.time.t0 = 0.04f; L.time.t1 = 0.92f; L.time.grow = 0.16f; L.time.breakAt = 0.45f; L.time.redraw = 0.5f;
        L.time.driftY = -0.22f;
        L.outer.count = 16; L.outer.shape = PSH_PETAL; L.outer.size = 0.07f; L.outer.speed = 1.5f;
        L.outer.spread = 150.0f; L.outer.gravity = -0.1f; L.outer.drag = 2.6f; L.outer.life = 0.7f;
        L.outer.stagger = 0.15f; L.outer.startR = 0.3f; L.outer.tone = 1; L.outer.core = -1;
        L.outer.spin = 0.3f; L.outer.zSpread = 0.4f;
    }
    // mid licks: orange, fewer, narrower fan
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.25f;
        L.shape.count = 7; L.shape.len = 1.25f; L.shape.wid = 0.125f; L.shape.taper = 0.6f;
        L.shape.curl = 0.5f; L.shape.curlFreq = 1.1f; L.shape.spread = 115.0f; L.shape.var = 0.65f;
        L.shape.sub = 0.7f; L.shape.rise = 0.3f; L.shape.inner = 0.16f; L.shape.asym = 0.3f;
        fxsTones2(L.tone, 0xFF8A1E, 0xFFB933, 0.55f);
        L.tone.wDepth = 0.6f; L.tone.wAlong = 0.4f; L.tone.depth = 0.06f;
        L.edge.wobble = 0.012f; L.edge.erode = 0.5f; L.edge.holeSize = 0.10f;
        L.time.t0 = 0.04f; L.time.t1 = 0.80f; L.time.grow = 0.16f; L.time.breakAt = 0.40f; L.time.redraw = 0.5f;
        L.time.driftY = -0.18f;
    }
    // core mass: yellow with flake patches that die back to islands
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.oy = 0.20f; L.z = -0.08f;
        L.shape.len = 0.30f; L.shape.lobes = 7; L.shape.jag = 0.5f; L.shape.ecc = 0.85f;
        fxsTones2(L.tone, 0xFFD23C, 0xFFF7D0, 0.62f);
        L.tone.wDepth = 0.8f; L.tone.depth = 0.16f; L.tone.wCell = 0.22f; L.tone.cell = 0.2f;
        L.tone.heat0 = 0.20f; L.tone.heat1 = -0.5f;
        L.edge.wobble = 0.014f; L.edge.erode = 0.7f; L.edge.holeSize = 0.09f;
        L.time.t0 = 0.04f; L.time.t1 = 0.72f; L.time.grow = 0.2f; L.time.breakAt = 0.30f; L.time.redraw = 0.6f;
        L.time.driftY = -0.10f;
    }
    // the first drawing: a pale uneven spiky flash, two drawings long
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.oy = 0.22f; L.dir = 10.0f; L.z = -0.15f;
        L.shape.variant = 1; L.shape.len = 0.95f; L.shape.lobes = 6; L.shape.sub = 1.0f;
        L.shape.round = 0.1f; L.shape.asym = 0.6f;
        fxsTones2(L.tone, 0xFFE27A, 0xFFFBEA, 0.45f);
        L.tone.depth = 0.05f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.26f; L.time.grow = 0.3f; L.time.breakAt = 0.4f; L.time.redraw = 1.0f;
    }
}

/* ----------------------------------------------------------- Fire Trail ---
 * SUSTAINED.  The fire left behind something that travelled to the right: a
 * low hot streak along the ground with torn ends, flames tall at the head
 * (right) and dying to nothing down the tail (left), all swept back.
 * Reference: the R2 fire wall's first drawing (15.8 s), a horizontal jet.
 */
inline void fxsPreset_FireTrail(FxsPreset& P) {
    P.dur = 14.0f; P.loop = true;
    P.look.glow = 0.5f; P.look.glowRadius = 0.11f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.03f; P.look.distRadius = 0.6f;

    // outer flames along the trail, leaning back, tall at the head
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.30f, 1.05f, 13, 0.95f, 0.085f, 0xD0301A, 0xF2571C, 0.70f);
        L.z = 0.10f; L.ox = 0.05f; L.oy = 0.29f;
        L.shape.asym = 1.0f; L.shape.spread = 16.0f; L.shape.curl = 0.8f; L.shape.sub = 0.8f;
        L.shape.rise = 0.30f; L.shape.inner = 0.0f;
        L.outer.count = 16; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f; L.outer.speed = 1.1f;
        L.outer.spread = 50.0f; L.outer.gravity = -0.2f; L.outer.drag = 0.8f; L.outer.loop = true;
        L.outer.cycle = 1.1f; L.outer.tone = 1; L.outer.core = 4; L.outer.trail = 0.7f;
        L.outer.zSpread = 0.4f; L.outer.twinkle = 0.15f;
    }
    // mid flames
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.31f, 0.92f, 10, 0.62f, 0.07f, 0xFF8A1E, 0xFFB933, 0.60f);
        L.ox = 0.12f; L.oy = 0.29f;
        L.shape.asym = 1.0f; L.shape.spread = 14.0f; L.shape.curl = 0.75f; L.shape.inner = 0.0f;
    }
    // the ground streak: hot ribbons shooting along the trail, tails torn
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.ox = -1.25f; L.oy = 0.30f; L.dir = 90.0f; L.z = -0.05f;
        L.shape.variant = 0; L.shape.count = 4; L.shape.len = 2.55f; L.shape.wid = 0.15f;
        L.shape.taper = 0.6f; L.shape.round = 0.3f; L.shape.curl = 0.03f; L.shape.spread = 3.0f;
        L.shape.inner = 0.035f; L.shape.var = 0.55f; L.shape.sub = 0.6f; L.shape.jag = 0.5f;
        L.shape.travel = 0.85f;
        fxsTones3(L.tone, 0xF2571C, 0xFFB52E, 0xFFF2B8, 0.30f, 0.72f);
        L.tone.wDepth = 0.7f; L.tone.wAlong = 0.3f; L.tone.depth = 0.035f;
        L.edge.wobble = 0.008f;
        L.time.loop = true; L.time.cycle = 0.75f; L.time.redraw = 0.5f; L.time.grow = 0.45f; L.time.breakAt = 0.5f;
    }
    // hot core flames at the head only
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.32f, 0.36f, 5, 0.42f, 0.06f, 0xFFD84A, 0xFFF6C8, 0.50f);
        L.ox = 0.66f; L.oy = 0.30f; L.z = -0.10f;
        L.shape.asym = 0.7f; L.shape.spread = 14.0f; L.shape.inner = 0.05f; L.shape.sub = 0.4f;
    }
}

/* ----------------------------------------------------------- Ember Rise ---
 * SUSTAINED.  No flame body at all: a low bed of small licks that pinch off
 * almost completely, and above it three depths of embers climbing - far
 * dots, mid capsule sparks, a few near flame flecks that flip as they rise.
 */
inline void fxsPreset_EmberRise(FxsPreset& P) {
    P.dur = 20.0f; P.loop = true;
    P.look.glow = 0.7f; P.look.glowRadius = 0.07f; P.look.bloom = 0.4f; P.look.bloomRadius = 0.02f;

    // far embers: many, small, slow
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = 0.75f; L.emit = EM_LINE; L.emitW = 0.55f; L.z = 0.45f;
        fxsTones2(L.tone, 0xC8361A, 0xF2641E, 0.5f); L.tone.hi = hex(0xFFD070);
        L.time.loop = true;
        L.outer.count = 46; L.outer.shape = PSH_DOT; L.outer.size = 0.020f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 1.5f; L.outer.speedVar = 0.6f; L.outer.spread = 60.0f; L.outer.gravity = -0.5f;
        L.outer.drag = 0.4f; L.outer.loop = true; L.outer.cycle = 3.4f; L.outer.tone = 1; L.outer.core = -1;
        L.outer.twinkle = 0.25f; L.outer.zSpread = 0.3f;
    }
    // the bed: tiny licks, nearly all of each one pinches off and floats up
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.78f, 0.42f, 9, 0.34f, 0.045f, 0xE0401A, 0xFF9426, 0.85f);
        L.shape.sub = 1.0f; L.shape.rise = 0.42f; L.shape.var = 0.7f; L.shape.spread = 40.0f;
        L.shape.inner = 0.0f; L.shape.curl = 0.7f; L.shape.len = 0.5f;
        L.tone.depth = 0.022f;
        L.edge.wobble = 0.006f;
    }
    // mid embers: capsule sparks with a hot core
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = 0.74f; L.emit = EM_LINE; L.emitW = 0.40f;
        fxsTones2(L.tone, 0xF2641E, 0xFFA42A, 0.5f); L.tone.hi = hex(0xFFF0B0);
        L.time.loop = true;
        L.outer.count = 30; L.outer.shape = PSH_STREAK; L.outer.size = 0.030f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 1.5f; L.outer.speedVar = 0.55f; L.outer.spread = 75.0f; L.outer.gravity = -0.8f;
        L.outer.drag = 1.6f; L.outer.loop = true; L.outer.cycle = 2.3f; L.outer.tone = 1; L.outer.core = 4;
        L.outer.trail = 0.35f; L.outer.twinkle = 0.12f; L.outer.zSpread = 0.3f;
    }
    // near flecks: few, big, pointed, flipping
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = 0.72f; L.emit = EM_LINE; L.emitW = 0.30f; L.z = -0.35f;
        fxsTones2(L.tone, 0xFF7A1C, 0xFFC23A, 0.5f); L.tone.hi = hex(0xFFF6D0);
        L.time.loop = true;
        L.outer.count = 9; L.outer.shape = PSH_PETAL; L.outer.size = 0.060f; L.outer.sizeVar = 0.5f;
        L.outer.speed = 2.1f; L.outer.speedVar = 0.5f; L.outer.spread = 30.0f; L.outer.gravity = -0.2f;
        L.outer.drag = 0.5f; L.outer.loop = true; L.outer.cycle = 1.9f; L.outer.tone = 1; L.outer.core = 4;
        L.outer.spin = 0.6f; L.outer.zSpread = 0.2f;
    }
}

/* -------------------------------------------------------- Torch Flicker ---
 * SUSTAINED.  One flame on one wick: a fat teardrop with a single hero lick
 * and two short side licks, re-drawn hard every hold so it gutters, and a
 * large pale core.  Small on purpose; nothing rises off it but the odd spark.
 */
inline void fxsPreset_TorchFlicker(FxsPreset& P) {
    P.dur = 10.0f; P.loop = true;
    P.look.glow = 0.7f; P.look.glowRadius = 0.16f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.02f; P.look.distRadius = 0.6f;

    // outer flame
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.30f, 0.07f, 3, 1.30f, 0.17f, 0xE2441A, 0xFF7A1C, 0.55f);
        L.z = 0.06f;
        L.shape.taper = 0.5f; L.shape.curl = 0.5f; L.shape.curlFreq = 0.9f; L.shape.spread = 22.0f;
        L.shape.var = 0.75f; L.shape.sub = 0.35f; L.shape.rise = 0.16f; L.shape.inner = 0.17f; L.shape.asym = 0.5f;
        L.tone.depth = 0.05f; L.tone.band[0] = 0.5f;
        L.edge.wobble = 0.016f; L.edge.wobbleFreq = 1.8f;
        L.time.redraw = 0.75f;
        L.outer.count = 4; L.outer.shape = PSH_STREAK; L.outer.size = 0.018f; L.outer.speed = 1.2f;
        L.outer.spread = 30.0f; L.outer.gravity = -0.2f; L.outer.drag = 0.8f; L.outer.loop = true;
        L.outer.cycle = 1.3f; L.outer.tone = 1; L.outer.core = 4; L.outer.startR = 0.5f; L.outer.twinkle = 0.3f;
        L.outer.zSpread = 0.2f;
    }
    // mid flame
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.31f, 0.05f, 2, 0.85f, 0.125f, 0xFFA224, 0xFFCE40, 0.47f);
        L.shape.taper = 0.5f; L.shape.curl = 0.45f; L.shape.curlFreq = 0.9f; L.shape.spread = 16.0f;
        L.shape.var = 0.6f; L.shape.sub = 0.25f; L.shape.rise = 0.10f; L.shape.inner = 0.13f; L.shape.asym = 0.4f;
        L.edge.wobble = 0.013f; L.edge.wobbleFreq = 2.0f;
        L.time.redraw = 0.7f;
    }
    // pale core
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.32f, 0.02f, 1, 0.40f, 0.085f, 0xFFE884, 0xFFFBE6, 0.40f);
        L.z = -0.06f;
        L.shape.taper = 0.5f; L.shape.curl = 0.35f; L.shape.var = 0.3f; L.shape.sub = 0.0f; L.shape.inner = 0.085f;
        L.edge.wobble = 0.010f;
        L.time.redraw = 0.7f;
    }
}

/* ----------------------------------------------------------- Blue Flame ---
 * SUSTAINED.  A pressured jet to the right, not a campfire: straight sharp
 * wedges for the dark outer drawing, curled cyan licks inside, a white lance
 * at the root.  Reference: the R2 blue blade flame (12.6 s..13.4 s).
 */
inline void fxsPreset_BlueFlame(FxsPreset& P) {
    P.dur = 10.0f; P.loop = true;
    P.look.glow = 0.4f; P.look.glowRadius = 0.12f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.025f; P.look.distRadius = 0.7f;

    // outer wedges: kite spikes that start at a POINT and flare (a tongue has
    // a fat root, which made this a comet), deep blue
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 90.0f; L.ox = -0.85f; L.z = 0.10f;
        L.shape.variant = 0; L.shape.count = 6; L.shape.len = 1.9f; L.shape.wid = 0.32f;
        L.shape.inner = 0.0f; L.shape.spread = 46.0f; L.shape.var = 0.6f; L.shape.travel = 0.0f;
        L.shape.asym = 0.5f;
        fxsTones2(L.tone, 0x1438B4, 0x1E5CE6, 0.5f);
        L.tone.wDepth = 0.55f; L.tone.wAlong = 0.45f; L.tone.depth = 0.035f;   // some wedges darker than others
        L.edge.wobble = 0.008f; L.edge.wobbleFreq = 2.0f;
        L.time.loop = true; L.time.cycle = 0.42f; L.time.redraw = 0.7f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
        L.outer.count = 14; L.outer.shape = PSH_STAR; L.outer.size = 0.045f; L.outer.speed = 2.2f;
        L.outer.spread = 40.0f; L.outer.drag = 1.0f; L.outer.loop = true; L.outer.cycle = 0.9f;
        L.outer.tone = 1; L.outer.core = 4; L.outer.startR = 0.5f; L.outer.twinkle = 0.3f; L.outer.zSpread = 0.4f;
    }
    // curled licks: bright blue into cyan
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.0f, 0.03f, 6, 1.55f, 0.115f, 0x2A7CFF, 0x58C8FF, 0.45f);
        L.dir = 90.0f; L.ox = -0.80f;
        L.shape.taper = 0.6f; L.shape.curl = 0.6f; L.shape.curlFreq = 1.0f; L.shape.spread = 34.0f;
        L.shape.var = 0.6f; L.shape.sub = 0.8f; L.shape.rise = 0.4f; L.shape.inner = 0.0f; L.shape.asym = 0.3f;
        L.tone.depth = 0.045f;
    }
    // white lance at the root: the same kite spikes, short
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 90.0f; L.ox = -0.85f; L.z = -0.10f;
        L.shape.variant = 0; L.shape.count = 4; L.shape.len = 1.05f; L.shape.wid = 0.15f;
        L.shape.inner = 0.0f; L.shape.spread = 26.0f; L.shape.var = 0.5f; L.shape.travel = 0.08f;
        L.shape.asym = 0.4f;
        fxsTones2(L.tone, 0x9EE4FF, 0xFFFFFF, 0.5f);
        L.tone.wDepth = 1.0f; L.tone.depth = 0.022f;
        L.edge.wobble = 0.005f;
        L.time.loop = true; L.time.cycle = 0.36f; L.time.redraw = 0.7f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
}

/* ------------------------------------------------------------ Fire Ring ---
 * SUSTAINED.  A hoop of fire seen face-on: flames stand out from a circle
 * and are swept round it, a hot broken stroke runs along the hoop itself and
 * turns slowly.
 */
inline void fxsPreset_FireRing(FxsPreset& P) {
    P.dur = 16.0f; P.loop = true;
    P.look.glow = 0.5f; P.look.glowRadius = 0.11f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.03f; P.look.distRadius = 0.6f;

    // outer flames round the hoop
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.0f, 0.72f, 17, 0.95f, 0.07f, 0xD0301A, 0xF2571C, 0.80f);
        L.emit = EM_RING; L.z = 0.08f;
        L.shape.spread = 70.0f; L.shape.var = 0.65f; L.shape.sub = 0.8f; L.shape.rise = 0.26f;
        L.shape.curl = 0.8f; L.shape.inner = 0.0f;
        L.outer.count = 16; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f; L.outer.speed = 0.8f;
        L.outer.spread = 360.0f; L.outer.gravity = -0.3f; L.outer.drag = 0.8f; L.outer.loop = true;
        L.outer.cycle = 1.3f; L.outer.tone = 1; L.outer.core = 4; L.outer.startR = 0.8f;
        L.outer.zSpread = 0.4f; L.outer.twinkle = 0.15f;
    }
    // mid flames
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.0f, 0.73f, 14, 0.62f, 0.055f, 0xFF8A1E, 0xFFB933, 0.68f);
        L.emit = EM_RING;
        L.shape.spread = 60.0f; L.shape.var = 0.6f; L.shape.sub = 0.6f; L.shape.curl = 0.7f; L.shape.inner = 0.0f;
    }
    // the hoop: a hot stroke of uneven weight, broken, turning
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = -0.06f;
        L.shape.variant = 1; L.shape.len = 0.74f; L.shape.wid = 0.13f; L.shape.jag = 0.35f;
        L.shape.var = 0.6f; L.shape.sub = 0.12f; L.shape.lobes = 4; L.shape.spin = 0.25f;
        fxsTones3(L.tone, 0xFF9A24, 0xFFD84A, 0xFFF8D8, 0.25f, 0.75f);
        L.tone.depth = 0.035f;
        L.edge.wobble = 0.012f; L.edge.wobbleFreq = 2.6f;
        L.time.loop = true; L.time.cycle = 2.4f; L.time.redraw = 0.5f; L.time.grow = 0.35f; L.time.breakAt = 0.8f;
    }
}

/* --------------------------------------------------------- Inferno Wall ---
 * SUSTAINED.  A wall of fire across the frame.  Back to front: dark smoke
 * rolling above, tall straight dark-red blades (the angular silhouettes of
 * the reference), curled orange flames, a low yellow bed that reads as the
 * burning ground.  Reference: the R2 fire wall (16.5 s onward).
 */
inline void fxsPreset_InfernoWall(FxsPreset& P) {
    P.dur = 24.0f; P.loop = true;
    P.look.glow = 0.5f; P.look.glowRadius = 0.14f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.04f; P.look.distRadius = 0.9f;

    // smoke behind and above
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.55f; L.dir = 8.0f; L.emit = EM_LINE; L.emitW = 1.3f; L.z = 0.40f;
        L.shape.variant = 1; L.shape.count = 44; L.shape.len = 1.55f; L.shape.wid = 0.34f;
        L.shape.var = 0.55f; L.shape.sub = 0.6f; L.shape.jag = 0.0f; L.shape.inner = 0.1f; L.shape.curl = 0.2f;
        fxsTones3(L.tone, 0x140A0A, 0x24100E, 0x3A1810, 0.18f, 0.55f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.lightDir = 180.0f; L.tone.innerLine = 2.0f;
        L.edge.wobble = 0.012f;
        L.time.loop = true; L.time.cycle = 3.0f; L.time.redraw = 0.25f; L.time.grow = 0.5f; L.time.breakAt = 0.8f;
    }
    // tall straight blades
    {
        FxsLayer& L = fxsFireRow(P, 1, 0.70f, 1.45f, 17, 1.75f, 0.14f, 0xA81E12, 0xD0301A, 0.90f);
        L.z = 0.22f;
        L.shape.taper = 0.5f; L.shape.spread = 46.0f; L.shape.var = 0.8f; L.shape.asym = 0.2f; L.shape.inner = 0.0f;
        L.tone.depth = 0.05f;
        L.edge.wobble = 0.016f; L.edge.wobbleFreq = 1.6f;
        L.time.redraw = 0.6f;
    }
    // curled flames
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.72f, 1.40f, 19, 1.30f, 0.12f, 0xE8481A, 0xFF7E1C, 0.85f);
        L.z = 0.10f;
        L.shape.spread = 34.0f; L.shape.var = 0.7f; L.shape.sub = 0.8f; L.shape.rise = 0.34f; L.shape.inner = 0.0f;
        L.outer.count = 30; L.outer.shape = PSH_STREAK; L.outer.size = 0.024f; L.outer.speed = 1.7f;
        L.outer.spread = 50.0f; L.outer.gravity = -0.3f; L.outer.drag = 0.7f; L.outer.loop = true;
        L.outer.cycle = 1.6f; L.outer.tone = 1; L.outer.core = 4; L.outer.startR = 0.3f; L.outer.trail = 0.6f;
        L.outer.zSpread = 0.5f; L.outer.twinkle = 0.15f;
    }
    // orange-yellow flames
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.74f, 1.32f, 15, 0.82f, 0.105f, 0xFF9A24, 0xFFC43A, 0.72f);
        L.shape.spread = 28.0f; L.shape.var = 0.65f; L.shape.sub = 0.6f; L.shape.inner = 0.0f;
    }
    // the bed: low, wide, yellow into near-white
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.74f, 1.50f, 16, 0.46f, 0.10f, 0xFFDC50, 0xFFF8D0, 0.60f);
        L.z = -0.12f;
        // the base mass hides the scalloped roots of every row above it
        L.shape.spread = 22.0f; L.shape.var = 0.55f; L.shape.sub = 0.35f; L.shape.rise = 0.12f; L.shape.inner = 0.10f;
        L.tone.band[0] = 0.62f;
    }
}

/* --------------------------------------------------------- Heat Shimmer ---
 * SUSTAINED.  Almost nothing is drawn: the effect is the plate bending.
 * Two GHOST layers (a row of tall licks and a rising column of lobes) feed
 * the heat-distortion mask; over them a few thin pale wisps climb and curl,
 * the only ink in the preset.  Look at it over footage, not over black.
 */
inline void fxsPreset_HeatShimmer(FxsPreset& P) {
    P.dur = 20.0f; P.loop = true;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.085f; P.look.distRadius = 0.55f;

    // visible wisps (layer 0, so Layer slots take a pale tone from it)
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.oy = 0.75f; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.55f; L.z = -0.10f;
        L.shape.variant = 2; L.shape.count = 7; L.shape.len = 1.25f; L.shape.wid = 0.024f;
        L.shape.taper = 0.7f; L.shape.round = 0.3f; L.shape.curl = 0.5f; L.shape.curlFreq = 1.6f;
        L.shape.spread = 14.0f; L.shape.var = 0.7f; L.shape.travel = 1.0f;
        fxsFlat(L.tone, 0xFFE9C8); L.tone.opacity = 0.56f;   // the mid-life guard counts alpha > 0.5
        L.edge.wobble = 0.010f;
        L.time.loop = true; L.time.cycle = 2.2f; L.time.redraw = 0.3f; L.time.grow = 0.6f; L.time.breakAt = 0.5f;
    }
    // ghost: tall licks
    {
        FxsLayer& L = fxsFireRow(P, 0, 0.80f, 0.60f, 9, 1.75f, 0.16f, 0xFFFFFF, 0xFFFFFF, 1.3f);
        L.shape.spread = 22.0f; L.shape.sub = 0.7f; L.shape.rise = 0.4f; L.shape.inner = 0.2f;
        L.tone.ghost = true;
        L.edge.wobble = 0.02f;
    }
    // ghost: a rising column of lobes, so the haze has body between the licks
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.80f; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.45f; L.z = 0.15f;
        L.shape.variant = 1; L.shape.count = 16; L.shape.len = 1.6f; L.shape.wid = 0.24f;
        L.shape.var = 0.6f; L.shape.inner = 0.2f; L.shape.curl = 0.4f;
        L.tone.ghost = true;
        L.time.loop = true; L.time.cycle = 2.0f; L.time.redraw = 0.3f; L.time.grow = 0.5f; L.time.breakAt = 0.8f;
    }
}

/* The ten slots.  Slot order is the popup order and is shipped. */
static const FxsPresetEntry kFxsFamily_Fire[10] = {
    { "Flame Tongue",        fxsPreset_FlameTongue },
    { "Fireball",            fxsPreset_Fireball },
    { "Flame Burst",         fxsPreset_FlameBurst },
    { "Fire Trail",          fxsPreset_FireTrail },
    { "Ember Rise",          fxsPreset_EmberRise },
    { "Torch Flicker",       fxsPreset_TorchFlicker },
    { "Blue Flame",          fxsPreset_BlueFlame },
    { "Fire Ring",           fxsPreset_FireRing },
    { "Inferno Wall",        fxsPreset_InfernoWall },
    { "Heat Shimmer",        fxsPreset_HeatShimmer },
};

} // namespace fxs
} // namespace ztfx
