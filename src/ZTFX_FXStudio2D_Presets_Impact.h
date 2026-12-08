/*
 * ZTFX_FXStudio2D_Presets_Impact.h -- family 4 of 8: IMPACT AND EXPLOSION.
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

/* ------------------------------------------------------------ Hit Spark ---
 * The classic contact hit, 8-10 frames: a spiky white flash for two drawings,
 * uneven spikes that shoot out along one dominant diagonal and detach, a thin
 * broken ring, and capsule sparks thrown wide.
 */
inline void fxsPreset_HitSpark(FxsPreset& P) {
    P.dur = 11.0f;
    P.look.glow = 0.8f; P.look.glowRadius = 0.10f; P.look.bloom = 0.8f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.02f; P.look.distRadius = 0.9f;

    // broken ring
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.10f;
        L.shape.count = 1; L.shape.len = 0.80f; L.shape.wid = 0.035f; L.shape.jag = 0.5f; L.shape.sub = 0.75f;
        L.shape.lobes = 4; L.shape.var = 0.8f; L.shape.ecc = 0.9f;
        fxsFlat(L.tone, 0xFFE9A8);
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.05f; L.time.t1 = 0.85f; L.time.redraw = 0.6f;
    }
    // spikes
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 35.0f;
        L.shape.count = 9; L.shape.len = 0.95f; L.shape.wid = 0.085f; L.shape.inner = 0.05f;
        L.shape.spread = 360.0f; L.shape.var = 0.7f; L.shape.travel = 0.35f; L.shape.asym = 0.9f;
        fxsTones2(L.tone, 0xFFC830, 0xFFFDF0, 0.5f);
        L.tone.depth = 0.022f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.9f; L.time.grow = 0.18f; L.time.redraw = 0.5f;
        L.outer.count = 18; L.outer.shape = PSH_STREAK; L.outer.size = 0.030f; L.outer.speed = 1.5f;
        L.outer.spread = 360.0f; L.outer.gravity = 0.15f; L.outer.drag = 2.6f; L.outer.life = 0.75f;
        L.outer.stagger = 0.08f; L.outer.startR = 0.15f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.zSpread = 0.5f;
    }
    // flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 35.0f; L.z = -0.10f;
        L.shape.variant = 1; L.shape.len = 0.50f; L.shape.lobes = 7; L.shape.sub = 1.0f;
        L.shape.round = 0.1f; L.shape.asym = 0.5f;
        fxsTones2(L.tone, 0xFFF0B0, 0xFFFFFF, 0.35f);
        L.tone.depth = 0.05f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.45f; L.time.grow = 0.15f; L.time.breakAt = 0.3f; L.time.redraw = 1.0f;
    }
}

/* ----------------------------------------------------------- Star Burst ---
 * A bigger, slower impact star: a fat uneven star mass that holds for a few
 * drawings and collapses, long needles behind it, a shock ring, and glints.
 */
inline void fxsPreset_StarBurst(FxsPreset& P) {
    P.dur = 16.0f;
    P.look.glow = 0.5f; P.look.glowRadius = 0.10f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.025f; P.look.distRadius = 1.2f;

    // shock ring
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.2f;
        L.shape.count = 1; L.shape.len = 1.25f; L.shape.wid = 0.06f; L.shape.jag = 0.4f; L.shape.sub = 0.6f;
        L.shape.lobes = 5; L.shape.var = 0.8f;
        fxsFlat(L.tone, 0xFF9BD0);
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.08f; L.time.t1 = 0.95f; L.time.redraw = 0.5f;
    }
    // needles
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 20.0f; L.z = 0.1f;
        L.shape.variant = 3; L.shape.count = 16; L.shape.len = 1.25f; L.shape.wid = 0.045f;
        L.shape.inner = 0.25f; L.shape.var = 0.75f; L.shape.travel = 0.5f; L.shape.asym = 0.4f;
        L.shape.spread = 360.0f;
        fxsFlat(L.tone, 0xFFE27A);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.04f; L.time.t1 = 0.85f; L.time.grow = 0.22f; L.time.redraw = 0.6f;
    }
    // the star mass
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 20.0f;
        L.shape.variant = 1; L.shape.len = 0.95f; L.shape.lobes = 6; L.shape.sub = 0.85f;
        L.shape.round = 0.2f; L.shape.asym = 0.45f;
        // the white core is held to the middle: depth and centre-to-rim both
        // feed the tone, so the first drawings keep a pink rim and a yellow
        // body instead of whiting out
        fxsTones3(L.tone, 0xFF5AA8, 0xFFD23C, 0xFFFDF0, 0.36f, 0.80f);
        L.tone.wDepth = 0.55f; L.tone.depth = 0.20f; L.tone.wAlong = 0.45f;
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.0f; L.time.t1 = 0.80f; L.time.grow = 0.12f; L.time.breakAt = 0.5f; L.time.redraw = 0.8f;
        L.outer.count = 14; L.outer.shape = PSH_STAR; L.outer.size = 0.11f; L.outer.speed = 1.3f;
        L.outer.drag = 2.8f; L.outer.life = 0.8f; L.outer.stagger = 0.15f; L.outer.startR = 0.3f;
        L.outer.tone = 2; L.outer.core = 4; L.outer.twinkle = 0.3f; L.outer.zSpread = 0.6f;
    }
}

/* ------------------------------------------------------- Shockwave Ring ---
 * The ring is the hero: one heavy stroke that leaves the centre on drawing
 * one, thins as it travels and breaks into pointed arcs.  A thinner ring a
 * beat behind it, a two-drawing pinch of light at the centre and short dust
 * capsules pushed along in front.
 */
inline void fxsPreset_ShockwaveRing(FxsPreset& P) {
    P.dur = 16.0f;
    P.look.glow = 0.5f; P.look.glowRadius = 0.09f; P.look.bloom = 0.2f; P.look.bloomRadius = 0.025f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.045f; P.look.distRadius = 1.6f;

    // the wave
    {
        FxsLayer& L = P.add(ENG_RING);
        L.shape.count = 1; L.shape.len = 1.65f; L.shape.wid = 0.22f; L.shape.jag = 0.5f; L.shape.sub = 0.30f;
        L.shape.lobes = 5; L.shape.var = 0.55f; L.shape.ecc = 0.92f;
        fxsTones3(L.tone, 0x4FA9FF, 0xBFE6FF, 0xFFFFFF, 0.35f, 0.80f);
        L.tone.depth = 0.035f;
        L.edge.wobble = 0.010f; L.edge.wobbleFreq = 2.2f;
        L.time.t0 = 0.04f; L.time.t1 = 0.95f; L.time.redraw = 0.5f;
        // dust capsules pushed along in front of it
        L.outer.count = 13; L.outer.shape = PSH_STREAK; L.outer.size = 0.055f; L.outer.sizeVar = 0.8f;
        L.outer.speed = 1.7f; L.outer.speedVar = 0.5f; L.outer.drag = 2.2f; L.outer.life = 0.7f;
        L.outer.stagger = 0.06f; L.outer.startR = 0.35f; L.outer.trail = 0.9f; L.outer.tone = 1;
        L.outer.core = 4; L.outer.zSpread = 0.4f;
    }
    // a thin echo behind it
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.25f;
        L.shape.count = 1; L.shape.len = 1.15f; L.shape.wid = 0.06f; L.shape.jag = 0.5f; L.shape.sub = 0.7f;
        L.shape.lobes = 5; L.shape.var = 0.8f; L.shape.ecc = 0.92f;
        fxsFlat(L.tone, 0x2F6FE0);
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.22f; L.time.t1 = 1.0f; L.time.redraw = 0.5f;
    }
    // pinch of light at the centre
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 300.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 0.42f; L.shape.lobes = 6; L.shape.sub = 1.0f;
        L.shape.round = 0.1f; L.shape.asym = 0.6f; L.shape.ecc = 0.75f;
        fxsTones2(L.tone, 0xBFE6FF, 0xFFFFFF, 0.45f); L.tone.depth = 0.05f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.34f; L.time.grow = 0.2f; L.time.breakAt = 0.3f; L.time.redraw = 1.0f;
    }
}

/* ---------------------------------------------------------- Ground Slam ---
 * Seen from the side: the hit lands on a ground line.  Straight dust spikes
 * shoot up in an uneven comb, a flat shock ring runs out along the floor,
 * dust rolls outward both ways and chips are thrown up and fall back.
 */
inline void fxsPreset_GroundSlam(FxsPreset& P) {
    P.dur = 22.0f;
    P.look.glow = 0.3f; P.look.glowRadius = 0.08f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.02f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.03f; P.look.distRadius = 1.0f;

    // dust rolling out along the floor
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.z = 0.15f; L.emit = EM_LINE; L.emitW = 1.25f; L.oy = 0.02f; L.dir = 0.0f;
        L.shape.variant = 2; L.shape.count = 21; L.shape.len = 0.42f; L.shape.wid = 0.25f; L.shape.var = 1.0f;
        L.shape.sub = 1.0f; L.shape.jag = 0.3f; L.shape.rise = 0.16f;
        fxsTones3(L.tone, 0x7A6452, 0xC2A88A, 0xF1E3C8, 0.22f, 0.56f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 2.0f; L.tone.lineTone = 0;
        L.tone.lightDir = 340.0f;
        L.edge.wobble = 0.008f; L.edge.erode = 0.6f;
        L.time.t0 = 0.08f; L.time.t1 = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.55f; L.time.redraw = 0.3f;
    }
    // flat shock ring on the floor
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.05f;
        L.shape.count = 1; L.shape.len = 1.7f; L.shape.wid = 0.10f; L.shape.ecc = 0.22f; L.shape.jag = 0.4f;
        L.shape.sub = 0.7f; L.shape.lobes = 4; L.shape.var = 0.9f;
        fxsTones2(L.tone, 0xFFC56A, 0xFFF6DC, 0.5f); L.tone.depth = 0.02f;
        L.edge.wobble = 0.005f;
        L.time.t0 = 0.04f; L.time.t1 = 0.80f; L.time.redraw = 0.5f;
    }
    // the upward spikes
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.emit = EM_LINE; L.emitW = 0.55f; L.dir = 0.0f;
        L.shape.variant = 1; L.shape.count = 9; L.shape.len = 1.7f; L.shape.wid = 0.10f; L.shape.taper = 0.8f;
        L.shape.spread = 80.0f; L.shape.var = 0.85f; L.shape.asym = 0.5f;
        fxsTones3(L.tone, 0xE0862E, 0xFFD27A, 0xFFFBEA, 0.30f, 0.70f);
        L.tone.wDepth = 0.6f; L.tone.wAlong = 0.4f; L.tone.depth = 0.03f;
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.0f; L.time.t1 = 0.75f; L.time.grow = 0.14f; L.time.breakAt = 0.35f; L.time.redraw = 0.5f;
    }
    // chips thrown up
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.z = -0.2f; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.4f;
        L.shape.count = 13; L.shape.len = 1.25f; L.shape.wid = 0.075f; L.shape.var = 0.8f; L.shape.spread = 120.0f;
        L.shape.gravity = 1.1f; L.shape.spin = 1.4f; L.shape.ecc = 0.7f;
        fxsTones2(L.tone, 0x4A3A30, 0x8C735E, 0.5f); L.tone.wDepth = 0.0f; L.tone.wAlong = 1.0f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.04f; L.time.t1 = 1.0f;
    }
    // contact flash, squashed on the floor
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 350.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 0.75f; L.shape.lobes = 8; L.shape.sub = 1.0f; L.shape.round = 0.1f;
        L.shape.asym = 0.6f; L.shape.ecc = 0.45f;
        fxsTones2(L.tone, 0xFFE2A0, 0xFFFFFF, 0.4f); L.tone.depth = 0.05f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.30f; L.time.grow = 0.2f; L.time.breakAt = 0.3f; L.time.redraw = 1.0f;
    }
}

/* -------------------------------------------------------- Cel Explosion ---
 * The R4 explosion.  Drawing 1: an oversized pale spiky flash.  Drawing 2-3:
 * the spiky first drawing - a ragged hot star with darker strokes radiating
 * inside it and one long spike.  Then the cloud: a rolling lobed mass that is
 * born almost entirely in the hottest tone and COOLS IN CELL PATCHES - flake
 * shaped cells drop to the two shadow tones one by one, the seams between
 * cells stay bright, and the hot tone shrinks to islands before the mass is
 * eaten away.  Cracks of lightning crawl round it and bubbles rise at the end.
 * The cell term is used NEGATIVE so the cell borders are the hot seams.
 */
inline void fxsPreset_CelExplosion(FxsPreset& P) {
    P.dur = 32.0f;
    P.look.glow = 0.45f; P.look.glowRadius = 0.10f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.03f; P.look.distRadius = 1.2f;

    // the cloud (layer 0 carries the palette)
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.dir = 20.0f;
        L.shape.count = 34; L.shape.len = 0.80f; L.shape.wid = 0.27f; L.shape.var = 0.65f;
        L.shape.sub = 0.9f; L.shape.jag = 0.0f; L.shape.asym = 0.45f; L.shape.rise = 0.10f;
        L.shape.curl = 0.25f;
        fxsTones4(L.tone, 0x7A3596, 0xA854C4, 0xFF63E6, 0xFFCBA2, 0.30f, 0.65f, 0.76f);
        L.tone.wDepth = 0.12f; L.tone.depth = 0.04f; L.tone.wLight = 0.50f;
        L.tone.wCell = -0.30f; L.tone.cell = 0.34f;
        L.tone.heat0 = 0.92f; L.tone.heat1 = -0.08f;
        L.tone.innerLine = 2.2f; L.tone.lineTone = 2;
        L.tone.outline = true; L.tone.outlineW = 0.010f; L.tone.outlineCol = hex(0xFF63E6);
        L.tone.hi = hex(0xFFF1E0);
        L.edge.wobble = 0.016f; L.edge.wobbleFreq = 2.6f; L.edge.erode = 0.65f; L.edge.holeSize = 0.20f;
        L.time.t0 = 0.10f; L.time.t1 = 1.0f; L.time.grow = 0.10f; L.time.breakAt = 0.70f;
        L.time.redraw = 0.3f; L.time.expand = 0.30f;
    }
    // lightning cracks crawling round the mass
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.z = 0.12f; L.emit = EM_RING; L.emitW = 0.60f;
        L.shape.variant = 2; L.shape.count = 5; L.shape.len = 1.0f; L.shape.wid = 0.020f;
        L.shape.jag = 0.6f; L.shape.sub = 0.6f; L.shape.spread = 150.0f; L.shape.lobes = 8; L.shape.var = 0.6f;
        fxsTones2(L.tone, 0xFF63E6, 0xFFF1FF, 0.5f); L.tone.depth = 0.010f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.30f; L.time.t1 = 0.92f; L.time.grow = 0.10f; L.time.breakAt = 0.6f; L.time.redraw = 1.0f;
    }
    // the spiky first drawing
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 62.0f; L.z = -0.05f;
        L.shape.variant = 1; L.shape.len = 1.25f; L.shape.lobes = 10; L.shape.sub = 1.0f;
        L.shape.round = 0.25f; L.shape.asym = 0.55f; L.shape.ecc = 0.8f;
        fxsTones3(L.tone, 0xFF63E6, 0xFFCBA2, 0xFFF1E0, 0.20f, 0.80f);
        L.tone.depth = 0.10f; L.tone.wDepth = 0.75f; L.tone.wCell = 0.25f; L.tone.cell = 0.10f;
        L.edge.wobble = 0.006f; L.edge.breakup = 0.004f;
        L.time.t0 = 0.05f; L.time.t1 = 0.24f; L.time.grow = 0.2f; L.time.breakAt = 0.75f; L.time.redraw = 1.0f;
        L.outer.count = 22; L.outer.shape = PSH_SHARD; L.outer.size = 0.045f; L.outer.speed = 1.9f;
        L.outer.drag = 3.0f; L.outer.gravity = 0.25f; L.outer.life = 0.9f; L.outer.stagger = 0.05f;
        L.outer.startR = 0.3f; L.outer.tone = 0; L.outer.zSpread = 0.5f;
    }
    // strokes radiating inside the first drawing, and its long spikes
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 62.0f; L.z = -0.08f;
        L.shape.variant = 3; L.shape.count = 17; L.shape.len = 0.85f; L.shape.wid = 0.05f;
        L.shape.inner = 0.12f; L.shape.var = 0.8f; L.shape.travel = 0.25f; L.shape.asym = 0.8f;
        fxsFlat(L.tone, 0xE23BD0);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.05f; L.time.t1 = 0.30f; L.time.grow = 0.3f; L.time.redraw = 0.8f;
    }
    // the flash: one drawing, bigger than everything after it
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 62.0f; L.z = -0.2f;
        L.shape.variant = 1; L.shape.len = 2.1f; L.shape.lobes = 9; L.shape.sub = 1.0f;
        L.shape.round = 0.0f; L.shape.asym = 0.6f;
        fxsTones2(L.tone, 0xF3B4F2, 0xFFFFFF, 0.5f); L.tone.depth = 0.12f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.085f; L.time.grow = 0.5f; L.time.breakAt = 0.9f; L.time.redraw = 1.0f;
    }
    // bubbles left rising as it clears
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = -0.3f; L.emit = EM_DISC; L.emitW = 0.75f;
        fxsTones2(L.tone, 0xFF8CEC, 0xFFE6FA, 0.5f); L.tone.hi = hex(0xFFE6FA);
        L.time.t0 = 0.50f; L.time.t1 = 1.0f;
        L.outer.count = 16; L.outer.shape = PSH_BUBBLE; L.outer.size = 0.10f; L.outer.sizeVar = 0.8f;
        L.outer.speed = 0.35f; L.outer.gravity = -0.45f; L.outer.drag = 1.0f; L.outer.life = 0.6f;
        L.outer.stagger = 0.4f; L.outer.tone = 0; L.outer.zSpread = 0.6f;
    }
}

/* ------------------------------------------------------- Mushroom Blast ---
 * A slow, tall one.  A stem of fire-smoke climbs out of a ground flash, the
 * cap rolls open above it and keeps rising while its hot tone cools in cell
 * patches, and a skirt of dust runs out along the floor.
 */
inline void fxsPreset_MushroomBlast(FxsPreset& P) {
    P.dur = 44.0f;
    P.look.glow = 0.45f; P.look.glowRadius = 0.10f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.02f; P.look.distRadius = 0.8f;

    // the cap
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = -0.50f; L.dir = 0.0f;
        L.shape.count = 22; L.shape.len = 0.66f; L.shape.wid = 0.22f; L.shape.var = 0.6f; L.shape.sub = 0.8f;
        L.shape.ecc = 0.50f; L.shape.asym = 0.2f; L.shape.curl = 0.2f; L.shape.jag = 0.0f;
        fxsTones4(L.tone, 0x5A2A2A, 0xB6431F, 0xFF8A1E, 0xFFE68A, 0.26f, 0.52f, 0.78f);
        L.tone.wDepth = 0.10f; L.tone.depth = 0.04f; L.tone.wLight = 0.50f; L.tone.wCell = -0.30f; L.tone.cell = 0.30f;
        L.tone.heat0 = 0.80f; L.tone.heat1 = -0.25f; L.tone.lightDir = 180.0f;
        L.tone.innerLine = 2.0f; L.tone.lineTone = 0;
        L.edge.wobble = 0.012f; L.edge.erode = 0.6f; L.edge.holeSize = 0.2f;
        L.time.t0 = 0.10f; L.time.t1 = 1.0f; L.time.grow = 0.16f; L.time.breakAt = 0.70f; L.time.redraw = 0.3f;
        L.time.expand = 0.30f; L.time.driftY = -0.80f;
    }
    // the stem
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.z = 0.1f; L.dir = 0.0f; L.oy = 0.1f;
        L.shape.variant = 1; L.shape.count = 18; L.shape.len = 1.5f; L.shape.wid = 0.24f; L.shape.var = 0.5f;
        L.shape.sub = 0.5f; L.shape.inner = 0.02f; L.shape.curl = 0.2f; L.shape.jag = 0.0f;
        fxsTones3(L.tone, 0x4A2626, 0x9A3B1E, 0xF07A1C, 0.30f, 0.62f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 0.8f; L.tone.heat0 = 0.25f; L.tone.heat1 = -0.2f;
        L.tone.lightDir = 180.0f; L.tone.innerLine = 2.0f; L.tone.lineTone = 0;
        L.edge.wobble = 0.010f; L.edge.erode = 0.5f;
        L.time.t0 = 0.04f; L.time.t1 = 0.95f; L.time.grow = 0.2f; L.time.breakAt = 0.65f; L.time.redraw = 0.3f;
    }
    // dust skirt
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.z = 0.2f; L.emit = EM_LINE; L.emitW = 1.1f; L.oy = 0.12f; L.dir = 0.0f;
        L.shape.variant = 2; L.shape.count = 20; L.shape.len = 0.30f; L.shape.wid = 0.20f; L.shape.var = 1.0f;
        L.shape.sub = 1.0f; L.shape.jag = 0.25f; L.shape.rise = 0.1f;
        fxsTones2(L.tone, 0x3C2A2E, 0x6E4A44, 0.45f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 1.8f; L.tone.lineTone = 0;
        L.edge.wobble = 0.008f; L.edge.erode = 0.6f;
        L.time.t0 = 0.06f; L.time.t1 = 0.9f; L.time.grow = 0.25f; L.time.breakAt = 0.5f; L.time.redraw = 0.3f;
    }
    // ground flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 0.0f; L.z = -0.1f; L.oy = 0.08f;
        L.shape.variant = 1; L.shape.len = 0.95f; L.shape.lobes = 8; L.shape.sub = 1.0f; L.shape.round = 0.1f;
        L.shape.asym = 0.7f; L.shape.ecc = 0.6f;
        fxsTones2(L.tone, 0xFFC04A, 0xFFF8D8, 0.45f); L.tone.depth = 0.08f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.16f; L.time.grow = 0.3f; L.time.breakAt = 0.5f; L.time.redraw = 1.0f;
    }
    // embers lifted with the cap
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = -0.25f; L.oy = -0.3f; L.emit = EM_DISC; L.emitW = 0.5f; L.dir = 0.0f;
        fxsTones2(L.tone, 0xFF8A1E, 0xFFE68A, 0.5f); L.tone.hi = hex(0xFFF3C0);
        L.time.t0 = 0.12f; L.time.t1 = 1.0f;
        L.outer.count = 26; L.outer.shape = PSH_DOT; L.outer.size = 0.03f; L.outer.speed = 0.9f;
        L.outer.spread = 200.0f; L.outer.gravity = -0.35f; L.outer.drag = 2.0f; L.outer.life = 0.6f;
        L.outer.stagger = 0.4f; L.outer.tone = 0; L.outer.core = 4; L.outer.twinkle = 0.25f; L.outer.zSpread = 0.6f;
    }
}

/* ---------------------------------------------------- Flash Frame Burst ---
 * The three-drawing impact frame.  1: a huge white spiky flash.  2: its
 * NEGATIVE - a near-black ragged shape with a white rim where the flash was.
 * 3 on: focus needles left hanging round an empty centre, wiping outward.
 */
inline void fxsPreset_FlashFrameBurst(FxsPreset& P) {
    P.dur = 10.0f;
    P.look.glow = 0.5f; P.look.glowRadius = 0.12f; P.look.bloom = 0.2f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.03f; P.look.distRadius = 1.4f;

    // focus needles round the gap
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 40.0f; L.z = 0.2f;
        L.shape.variant = 3; L.shape.count = 30; L.shape.len = 1.2f; L.shape.wid = 0.05f;
        L.shape.inner = 0.55f; L.shape.var = 0.85f; L.shape.travel = 0.35f; L.shape.asym = 0.7f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.18f; L.time.t1 = 1.0f; L.time.grow = 0.12f; L.time.redraw = 0.7f;
    }
    // the negative drawing
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 220.0f;
        L.shape.variant = 1; L.shape.len = 1.7f; L.shape.lobes = 8; L.shape.sub = 1.0f; L.shape.round = 0.0f;
        L.shape.asym = 0.95f; L.shape.ecc = 0.5f;
        fxsFlat(L.tone, 0x0B0A10);
        L.tone.outline = true; L.tone.outlineW = 0.022f; L.tone.outlineCol = hex(0xFFFFFF);
        L.edge.wobble = 0.004f; L.edge.breakup = 0.004f;
        L.time.t0 = 0.19f; L.time.t1 = 0.62f; L.time.grow = 0.3f; L.time.breakAt = 0.55f; L.time.redraw = 1.0f;
        L.outer.count = 20; L.outer.shape = PSH_SHARD; L.outer.size = 0.05f; L.outer.speed = 1.8f;
        L.outer.drag = 3.0f; L.outer.life = 0.9f; L.outer.stagger = 0.05f; L.outer.startR = 0.5f;
        L.outer.tone = 0; L.outer.zSpread = 0.4f;
    }
    // the flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 40.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 2.5f; L.shape.lobes = 7; L.shape.sub = 1.0f; L.shape.round = 0.0f;
        L.shape.asym = 0.9f; L.shape.ecc = 0.75f;
        fxsTones2(L.tone, 0xFFF3C4, 0xFFFFFF, 0.3f); L.tone.depth = 0.06f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.20f; L.time.grow = 0.5f; L.time.breakAt = 0.95f; L.time.redraw = 1.0f;
    }
}

/* --------------------------------------------------------- Crater Burst ---
 * The ground itself breaks.  Cracks run out from the point, a fan of curling
 * earth tongues is thrown up and pinches off, heavy chunks tumble high and
 * fall, and a broken rim is left sitting on the floor.
 */
inline void fxsPreset_CraterBurst(FxsPreset& P) {
    P.dur = 26.0f;
    P.look.glow = 0.3f; P.look.glowRadius = 0.08f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.02f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.02f; P.look.distRadius = 0.9f;

    // the earth fan (layer 0: the palette)
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.emit = EM_LINE; L.emitW = 0.50f; L.dir = 0.0f;
        L.shape.variant = 0; L.shape.count = 7; L.shape.len = 1.6f; L.shape.wid = 0.20f; L.shape.taper = 0.6f;
        L.shape.curl = 0.5f; L.shape.curlFreq = 0.8f; L.shape.spread = 100.0f; L.shape.var = 0.75f;
        L.shape.sub = 0.7f; L.shape.rise = 0.5f; L.shape.inner = 0.10f; L.shape.asym = 0.5f;
        fxsTones3(L.tone, 0x5A3E32, 0xA87850, 0xFFB050, 0.34f, 0.80f);
        L.tone.wDepth = 0.45f; L.tone.wAlong = 0.55f; L.tone.depth = 0.05f;
        L.tone.heat0 = 0.15f; L.tone.heat1 = -0.3f;
        L.edge.wobble = 0.008f; L.edge.breakup = 0.004f;
        L.time.t0 = 0.03f; L.time.t1 = 0.85f; L.time.grow = 0.2f; L.time.breakAt = 0.40f; L.time.redraw = 0.4f;
    }
    // cracks along the floor, right and left
    for (int k = 0; k < 2; ++k) {
        FxsLayer& L = P.add(ENG_BOLT);
        L.z = 0.1f; L.dir = k ? 268.0f : 93.0f; L.oy = 0.03f;
        L.shape.variant = 0; L.shape.count = k ? 2 : 3; L.shape.len = k ? 1.5f : 1.9f; L.shape.wid = 0.034f;
        L.shape.jag = 0.45f; L.shape.sub = 0.7f; L.shape.spread = 15.0f; L.shape.lobes = k ? 7 : 8;
        L.shape.var = 0.6f; L.shape.taper = 0.6f;
        fxsTones2(L.tone, 0x8A3418, 0xFFC060, 0.6f); L.tone.depth = 0.012f; L.tone.heat1 = -0.6f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 1.0f; L.time.grow = 0.14f; L.time.breakAt = 0.85f; L.time.redraw = 0.0f;
    }
    // broken rim left on the floor
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.05f; L.oy = 0.04f;
        L.shape.variant = 1; L.shape.count = 1; L.shape.len = 1.0f; L.shape.wid = 0.10f; L.shape.ecc = 0.24f;
        L.shape.jag = 0.7f; L.shape.sub = 0.5f; L.shape.lobes = 5; L.shape.var = 1.0f;
        fxsTones2(L.tone, 0x5A3E32, 0xA87850, 0.5f); L.tone.depth = 0.02f;
        L.edge.wobble = 0.006f; L.edge.breakup = 0.004f;
        L.time.t0 = 0.06f; L.time.t1 = 1.0f; L.time.grow = 0.15f; L.time.breakAt = 0.8f; L.time.redraw = 0.0f;
    }
    // heavy chunks
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.z = -0.25f; L.dir = 8.0f;
        L.shape.count = 11; L.shape.len = 2.1f; L.shape.wid = 0.22f; L.shape.var = 0.85f; L.shape.spread = 105.0f;
        L.shape.gravity = 2.0f; L.shape.spin = 0.9f; L.shape.ecc = 0.75f;
        fxsTones3(L.tone, 0x3A2A26, 0x6E4E3E, 0xB08A66, 0.35f, 0.70f); L.tone.wDepth = 0.3f; L.tone.depth = 0.03f;
        L.tone.wAlong = 0.7f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.03f; L.time.t1 = 1.0f;
        L.outer.count = 22; L.outer.shape = PSH_DOT; L.outer.size = 0.03f; L.outer.speed = 1.5f;
        L.outer.spread = 130.0f; L.outer.gravity = 1.2f; L.outer.drag = 1.6f; L.outer.life = 0.8f;
        L.outer.stagger = 0.1f; L.outer.tone = 1; L.outer.zSpread = 0.5f;
    }
    // hot burst at the break point
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 0.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 1.1f; L.shape.lobes = 5; L.shape.sub = 1.0f; L.shape.round = 0.1f;
        L.shape.asym = 0.9f; L.shape.ecc = 0.55f;
        fxsTones2(L.tone, 0xFF9A3C, 0xFFF0C8, 0.45f); L.tone.depth = 0.06f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.24f; L.time.grow = 0.25f; L.time.breakAt = 0.4f; L.time.redraw = 1.0f;
    }
}

/* -------------------------------------------------------- Radial Spikes ---
 * A crystal burst that STAYS: long faceted kites jump out in an upward fan,
 * hold for several drawings with a dark back row behind a bright front row,
 * then are eaten from the root outward while chips fall away.
 */
inline void fxsPreset_RadialSpikes(FxsPreset& P) {
    P.dur = 18.0f;
    P.look.glow = 0.5f; P.look.glowRadius = 0.09f; P.look.bloom = 0.2f; P.look.bloomRadius = 0.025f;

    // front row (layer 0: the palette)
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 350.0f; L.z = -0.1f;
        L.shape.variant = 0; L.shape.count = 9; L.shape.len = 1.15f; L.shape.wid = 0.20f; L.shape.inner = 0.0f;
        L.shape.spread = 210.0f; L.shape.var = 0.75f; L.shape.travel = 0.04f; L.shape.asym = 0.7f;
        fxsTones3(L.tone, 0x2B5BE0, 0x58C4FF, 0xF2FCFF, 0.40f, 0.86f);
        L.tone.wDepth = 0.55f; L.tone.depth = 0.05f; L.tone.wAlong = 0.45f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.92f; L.time.grow = 0.10f; L.time.redraw = 0.0f;
    }
    // back row: darker, longer, thinner
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 12.0f; L.z = 0.25f;
        L.shape.variant = 0; L.shape.count = 13; L.shape.len = 1.5f; L.shape.wid = 0.12f; L.shape.inner = 0.0f;
        L.shape.spread = 250.0f; L.shape.var = 0.8f; L.shape.travel = 0.04f; L.shape.asym = 0.5f;
        fxsTones2(L.tone, 0x1B2F9A, 0x2B5BE0, 0.55f);
        L.tone.wDepth = 0.0f; L.tone.wAlong = 1.0f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.03f; L.time.t1 = 1.0f; L.time.grow = 0.10f; L.time.redraw = 0.0f;
    }
    // chips
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.z = -0.3f; L.dir = 350.0f;
        L.shape.count = 12; L.shape.len = 1.3f; L.shape.wid = 0.06f; L.shape.var = 0.8f; L.shape.spread = 220.0f;
        L.shape.gravity = 0.8f; L.shape.spin = 1.6f; L.shape.ecc = 0.45f;
        fxsTones2(L.tone, 0x58C4FF, 0xF2FCFF, 0.5f); L.tone.wDepth = 0.0f; L.tone.wAlong = 1.0f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.05f; L.time.t1 = 1.0f;
    }
    // birth flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 350.0f; L.z = -0.2f;
        L.shape.variant = 1; L.shape.len = 0.55f; L.shape.lobes = 6; L.shape.sub = 1.0f; L.shape.round = 0.0f;
        L.shape.asym = 0.7f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.2f; L.time.grow = 0.3f; L.time.breakAt = 0.4f; L.time.redraw = 1.0f;
    }
}

/* ----------------------------------------------------------- Dome Blast ---
 * A half-dome of energy swelling off the ground: a translucent body with a
 * bright rim, torn open by holes as it dies, a heavier shell arc running
 * ahead of it, crawling arcs over the surface and dust rolling at its foot.
 */
inline void fxsPreset_DomeBlast(FxsPreset& P) {
    P.dur = 28.0f;
    P.look.glow = 0.6f; P.look.glowRadius = 0.11f; P.look.bloom = 0.2f; P.look.bloomRadius = 0.03f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.03f; P.look.distRadius = 1.3f;

    // the body: one very fat half-ring
    {
        FxsLayer& L = P.add(ENG_RING);
        L.dir = 0.0f; L.z = 0.1f;
        L.shape.variant = 1; L.shape.count = 1; L.shape.len = 0.66f; L.shape.wid = 0.95f; L.shape.spread = 180.0f;
        L.shape.jag = 0.4f; L.shape.sub = 0.0f; L.shape.var = 0.3f;
        fxsTones3(L.tone, 0x13B9C9, 0x37E6E0, 0xD9FFF6, 0.30f, 0.86f);
        L.tone.wDepth = 0.85f; L.tone.depth = 0.30f; L.tone.wCell = 0.14f; L.tone.cell = 0.40f;
        L.tone.heat0 = 0.25f; L.tone.heat1 = -0.25f; L.tone.opacity = 0.85f;
        L.edge.wobble = 0.014f; L.edge.wobbleFreq = 2.0f; L.edge.erode = 0.8f;
        L.edge.holeSize = 0.30f;
        L.time.t0 = 0.04f; L.time.t1 = 0.95f; L.time.grow = 0.12f; L.time.breakAt = 0.45f; L.time.redraw = 0.3f;
        L.time.expand = 0.3f;
    }
    // shell arc ahead of it
    {
        FxsLayer& L = P.add(ENG_RING);
        L.dir = 0.0f; L.z = -0.1f;
        L.shape.count = 2; L.shape.len = 1.75f; L.shape.wid = 0.085f; L.shape.spread = 180.0f; L.shape.jag = 0.4f;
        L.shape.sub = 0.75f; L.shape.lobes = 4; L.shape.var = 0.9f; L.shape.travel = 0.8f;
        fxsTones2(L.tone, 0x37E6E0, 0xF2FFFB, 0.5f); L.tone.depth = 0.02f;
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.02f; L.time.t1 = 0.9f; L.time.redraw = 0.5f;
    }
    // arcs crawling over the surface
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.dir = 0.0f; L.z = -0.2f;
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 1.0f; L.shape.wid = 0.018f; L.shape.jag = 0.6f;
        L.shape.sub = 0.6f; L.shape.spread = 150.0f; L.shape.lobes = 9; L.shape.var = 0.5f;
        fxsTones2(L.tone, 0x9FFFF0, 0xFFFFFF, 0.5f); L.tone.depth = 0.010f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.10f; L.time.t1 = 0.8f; L.time.grow = 0.12f; L.time.breakAt = 0.6f; L.time.redraw = 1.0f;
    }
    // dust at the foot
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.z = -0.05f; L.emit = EM_LINE; L.emitW = 1.3f; L.oy = 0.04f; L.dir = 0.0f;
        L.shape.variant = 2; L.shape.count = 22; L.shape.len = 0.26f; L.shape.wid = 0.19f; L.shape.var = 1.0f;
        L.shape.sub = 1.0f; L.shape.jag = 0.25f; L.shape.rise = 0.08f;
        fxsTones3(L.tone, 0x1D5F78, 0x4FA6B4, 0xBFEDE8, 0.22f, 0.58f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 1.8f; L.tone.lineTone = 0;
        L.tone.lightDir = 0.0f;
        L.edge.wobble = 0.008f; L.edge.erode = 0.6f;
        L.time.t0 = 0.06f; L.time.t1 = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.55f; L.time.redraw = 0.3f;
    }
    // motes lifted off the dome
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = -0.3f; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.8f; L.oy = -0.2f;
        fxsTones2(L.tone, 0x37E6E0, 0xF2FFFB, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.t0 = 0.15f; L.time.t1 = 1.0f;
        L.outer.count = 22; L.outer.shape = PSH_STREAK; L.outer.size = 0.026f; L.outer.speed = 0.9f;
        L.outer.spread = 60.0f; L.outer.drag = 1.5f; L.outer.life = 0.5f; L.outer.stagger = 0.45f;
        L.outer.tone = 0; L.outer.core = 4; L.outer.zSpread = 0.6f;
    }
}

/* The ten slots.  Slot order is the popup order and is shipped. */
static const FxsPresetEntry kFxsFamily_Impact[10] = {
    { "Hit Spark",           fxsPreset_HitSpark },
    { "Star Burst",          fxsPreset_StarBurst },
    { "Shockwave Ring",      fxsPreset_ShockwaveRing },
    { "Ground Slam",         fxsPreset_GroundSlam },
    { "Cel Explosion",       fxsPreset_CelExplosion },
    { "Mushroom Blast",      fxsPreset_MushroomBlast },
    { "Flash Frame Burst",   fxsPreset_FlashFrameBurst },
    { "Crater Burst",        fxsPreset_CraterBurst },
    { "Radial Spikes",       fxsPreset_RadialSpikes },
    { "Dome Blast",          fxsPreset_DomeBlast },
};

} // namespace fxs
} // namespace ztfx
