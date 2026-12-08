/*
 * ZTFX_FXStudio2D_Presets_Liquid.h -- family 6 of 8: LIQUID.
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

/* --------------------------------------------------------- Splash Crown ---
 * Something drops into water: a crown of fat fingers shoots up and out, each
 * one narrowing to a neck with a small bead on it; the tops pinch off and fly
 * on as drops while the crown sinks back, and a ripple spreads on the surface.
 */
inline void fxsPreset_SplashCrown(FxsPreset& P) {
    P.dur = 22.0f;
    P.look.glow = 0.15f; P.look.glowRadius = 0.06f; P.look.bloom = 0.1f; P.look.bloomRadius = 0.02f;

    // front fingers (layer 0 carries the palette)
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.42f; L.emit = EM_LINE; L.emitW = 0.34f;
        L.shape.variant = 2; L.shape.count = 6; L.shape.len = 1.05f; L.shape.wid = 0.165f;
        L.shape.taper = 0.38f; L.shape.round = 0.12f; L.shape.curl = 0.30f; L.shape.spread = 112.0f;
        L.shape.var = 0.6f; L.shape.sub = 0.45f; L.shape.rise = 0.55f; L.shape.gravity = 0.35f;
        L.shape.inner = 0.085f; L.shape.asym = 0.35f;
        // two tones only: a third (white) tone fills the whole fused base and
        // turns the crown into a white mound.  The light comes from the chips.
        fxsTones2(L.tone, 0x2B8FE6, 0x6CC8F8, 0.5f);
        L.tone.wDepth = 1.0f; L.tone.wAlong = 0.0f; L.tone.depth = 0.06f; L.tone.chips = 1.0f;
        L.tone.hi = hex(0xF4FDFF);
        L.edge.wobble = 0.007f;
        L.time.grow = 0.28f; L.time.breakAt = 0.42f; L.time.redraw = 0.3f;
        L.outer.count = 16; L.outer.shape = PSH_DROPLET; L.outer.size = 0.075f; L.outer.sizeVar = 0.75f;
        L.outer.speed = 1.5f; L.outer.spread = 120.0f; L.outer.gravity = 1.2f; L.outer.drag = 1.2f;
        L.outer.life = 0.8f; L.outer.stagger = 0.14f; L.outer.startR = 0.25f; L.outer.tone = 1;
        L.outer.core = 4; L.outer.zSpread = 0.4f; L.outer.trail = 0.8f;
    }
    // back fingers (darker, behind)
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.39f; L.emit = EM_LINE; L.emitW = 0.26f; L.z = 0.12f;
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 0.78f; L.shape.wid = 0.150f;
        L.shape.taper = 0.4f; L.shape.round = 0.12f; L.shape.curl = 0.25f; L.shape.spread = 80.0f;
        L.shape.var = 0.5f; L.shape.sub = 0.3f; L.shape.rise = 0.4f; L.shape.gravity = 0.3f;
        L.shape.inner = 0.07f;
        fxsFlat(L.tone, 0x1D6BC4);
        L.edge.wobble = 0.007f;
        L.time.grow = 0.30f; L.time.breakAt = 0.42f; L.time.redraw = 0.3f;
    }
    // surface ripple
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = 0.44f; L.z = 0.2f;
        L.shape.count = 2; L.shape.len = 1.25f; L.shape.wid = 0.06f; L.shape.ecc = 0.26f;
        L.shape.jag = 0.3f; L.shape.sub = 0.5f; L.shape.lobes = 4; L.shape.var = 0.8f; L.shape.travel = 0.8f;
        fxsFlat(L.tone, 0x8FD4FA);
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.05f; L.time.redraw = 0.4f;
    }
}

/* -------------------------------------------------------- Droplet Spray ---
 * A slosh flicked up and to the right: a few fat fingers of liquid leave the
 * origin, neck, and throw their tops off as drops (R3 drops: a round head with
 * a tail, pale core inside a coloured rim, a few big, most small).
 */
inline void fxsPreset_DropletSpray(FxsPreset& P) {
    P.dur = 20.0f;
    P.look.glow = 0.2f; P.look.glowRadius = 0.07f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.02f;

    // the slosh they leave from
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.dir = 48.0f; L.emit = EM_POINT; L.ox = -0.95f; L.oy = 0.65f;
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 1.35f; L.shape.wid = 0.125f;
        L.shape.taper = 0.42f; L.shape.round = 0.2f; L.shape.curl = 0.45f; L.shape.spread = 46.0f;
        L.shape.var = 0.55f; L.shape.sub = 0.55f; L.shape.rise = 0.7f; L.shape.gravity = 0.35f;
        L.shape.inner = 0.0f; L.shape.asym = 0.3f;
        fxsTones3(L.tone, 0x2B8FE6, 0x6CC8F8, 0xD8F4FF, 0.42f, 0.96f);
        L.tone.depth = 0.06f; L.tone.chips = 0.8f; L.tone.hi = hex(0xF4FDFF);
        L.edge.wobble = 0.008f;
        L.time.t1 = 0.8f; L.time.grow = 0.3f; L.time.breakAt = 0.35f; L.time.redraw = 0.3f;
    }
    // small drops, far
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 52.0f; L.ox = -0.95f; L.oy = 0.65f; L.z = 0.3f;
        fxsTones2(L.tone, 0x2B8FE6, 0x58B4F0, 0.5f); L.tone.hi = hex(0xBFE8FF);
        L.outer.count = 26; L.outer.shape = PSH_DROPLET; L.outer.size = 0.06f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 3.3f; L.outer.speedVar = 0.6f; L.outer.spread = 58.0f; L.outer.gravity = 1.4f;
        L.outer.drag = 1.0f; L.outer.life = 0.85f; L.outer.stagger = 0.14f; L.outer.tone = 1;
        L.outer.core = 4; L.outer.zSpread = 0.5f; L.outer.trail = 0.6f; L.outer.startR = 0.3f;
    }
    // big drops, near
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 46.0f; L.ox = -0.95f; L.oy = 0.65f; L.z = -0.25f;
        fxsTones2(L.tone, 0x2B8FE6, 0x58B4F0, 0.5f); L.tone.hi = hex(0xA8E0FB);
        L.outer.count = 7; L.outer.shape = PSH_DROPLET; L.outer.size = 0.21f; L.outer.sizeVar = 0.5f;
        L.outer.speed = 2.9f; L.outer.speedVar = 0.45f; L.outer.spread = 44.0f; L.outer.gravity = 1.3f;
        L.outer.drag = 0.9f; L.outer.life = 0.9f; L.outer.stagger = 0.10f; L.outer.tone = 1;
        L.outer.core = 4; L.outer.zSpread = 0.3f; L.outer.trail = 0.32f; L.outer.startR = 0.5f;
    }
}

/* ------------------------------------------------------------ Goo Splat ---
 * A lump of sticky goo lands (R3 purple goo): an uneven mass with holes torn
 * in it, short fingers with beads thrown out all round, then slow drips that
 * lengthen downward while the mass is eaten into pieces.
 */
inline void fxsPreset_GooSplat(FxsPreset& P) {
    P.dur = 28.0f;
    P.look.glow = 0.15f; P.look.glowRadius = 0.06f; P.look.bloom = 0.1f; P.look.bloomRadius = 0.02f;

    // the mass
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 180.0f;
        L.shape.variant = 0; L.shape.count = 5; L.shape.len = 0.56f; L.shape.lobes = 8;
        L.shape.jag = 0.95f; L.shape.inner = 0.55f; L.shape.ecc = 0.82f; L.shape.asym = 0.4f;
        fxsTones2(L.tone, 0xB030C8, 0xD860EA, 0.6f);
        L.tone.depth = 0.10f; L.tone.chips = 1.0f; L.tone.chipSize = 0.8f; L.tone.hi = hex(0xFFF0FF);
        L.edge.wobble = 0.022f; L.edge.wobbleFreq = 2.4f; L.edge.holes = 0.42f; L.edge.holeSize = 0.15f;
        L.edge.erode = 0.6f;
        L.time.grow = 0.14f; L.time.breakAt = 0.72f; L.time.redraw = 0.2f;
    }
    // splat fingers, behind the mass, same colour as its rim so they fuse
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.emit = EM_RING; L.emitW = 0.30f; L.z = 0.04f;
        L.shape.variant = 2; L.shape.count = 8; L.shape.len = 0.62f; L.shape.wid = 0.085f;
        L.shape.taper = 0.4f; L.shape.round = 0.35f; L.shape.curl = 0.5f; L.shape.spread = 50.0f;
        L.shape.var = 0.85f; L.shape.sub = 0.5f; L.shape.rise = 0.25f; L.shape.gravity = 0.25f;
        fxsFlat(L.tone, 0xB030C8);
        L.edge.wobble = 0.010f;
        L.time.grow = 0.16f; L.time.breakAt = 0.6f; L.time.redraw = 0.2f;
        L.outer.count = 12; L.outer.shape = PSH_DROPLET; L.outer.size = 0.07f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 1.2f; L.outer.gravity = 0.5f; L.outer.drag = 3.0f; L.outer.life = 0.7f;
        L.outer.stagger = 0.05f; L.outer.startR = 0.4f; L.outer.tone = 0; L.outer.core = -1;
        L.outer.zSpread = 0.3f; L.outer.trail = 0.6f;
    }
    // slow drips
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.dir = 180.0f; L.oy = 0.18f; L.emit = EM_LINE; L.emitW = 0.36f; L.z = 0.02f;
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 0.42f; L.shape.wid = 0.060f;
        L.shape.taper = 0.25f; L.shape.round = 0.55f; L.shape.curl = 0.10f; L.shape.spread = 6.0f;
        L.shape.var = 0.7f; L.shape.rise = 0.25f; L.shape.gravity = 0.55f;
        fxsFlat(L.tone, 0xB030C8);
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.12f; L.time.grow = 0.3f; L.time.expand = 1.6f; L.time.breakAt = 0.75f; L.time.redraw = 0.1f;
    }
}

/* ---------------------------------------------------------- Water Burst ---
 * A geyser: a tall narrow column of water punches straight up, a white core
 * inside it, its tops tear off and arc over as drops, a ripple spreads at the foot.
 */
inline void fxsPreset_WaterBurst(FxsPreset& P) {
    P.dur = 20.0f;
    P.look.glow = 0.2f; P.look.glowRadius = 0.07f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.02f;

    // main column
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.75f; L.emit = EM_LINE; L.emitW = 0.26f;
        L.shape.variant = 2; L.shape.count = 5; L.shape.len = 2.0f; L.shape.wid = 0.21f;
        L.shape.taper = 0.25f; L.shape.round = 0.25f; L.shape.curl = 0.16f; L.shape.curlFreq = 0.8f; L.shape.spread = 34.0f;
        L.shape.var = 0.6f; L.shape.sub = 0.6f; L.shape.rise = 0.5f; L.shape.gravity = 0.5f;
        L.shape.inner = 0.10f; L.shape.asym = 0.25f;
        fxsTones2(L.tone, 0x2B8FE6, 0x6CC8F8, 0.5f);
        L.tone.depth = 0.07f; L.tone.chips = 0.5f; L.tone.hi = hex(0xF4FDFF);
        L.edge.wobble = 0.010f;
        L.time.grow = 0.25f; L.time.breakAt = 0.45f; L.time.redraw = 0.4f;
        L.outer.count = 24; L.outer.shape = PSH_DROPLET; L.outer.size = 0.08f; L.outer.sizeVar = 0.75f;
        L.outer.speed = 2.3f; L.outer.speedVar = 0.6f; L.outer.spread = 64.0f; L.outer.gravity = 1.9f;
        L.outer.drag = 1.0f; L.outer.life = 0.8f; L.outer.stagger = 0.18f; L.outer.startR = 0.3f;
        L.outer.tone = 1; L.outer.core = 4; L.outer.zSpread = 0.4f; L.outer.trail = 0.8f;
    }
    // back column: wider, darker
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.75f; L.emit = EM_LINE; L.emitW = 0.30f; L.z = 0.15f;
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 1.5f; L.shape.wid = 0.26f;
        L.shape.taper = 0.3f; L.shape.round = 0.3f; L.shape.curl = 0.2f; L.shape.spread = 56.0f;
        L.shape.var = 0.5f; L.shape.sub = 0.5f; L.shape.rise = 0.3f; L.shape.gravity = 0.4f; L.shape.inner = 0.10f;
        fxsFlat(L.tone, 0x1D6BC4);
        L.edge.wobble = 0.010f;
        L.time.grow = 0.28f; L.time.breakAt = 0.45f; L.time.redraw = 0.4f;
    }
    // white core
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.75f; L.emit = EM_LINE; L.emitW = 0.08f; L.z = -0.05f;
        L.shape.variant = 1; L.shape.count = 3; L.shape.len = 1.35f; L.shape.wid = 0.055f;
        L.shape.taper = 0.8f; L.shape.curl = 0.4f; L.shape.spread = 14.0f;
        L.shape.var = 0.6f; L.shape.sub = 0.6f; L.shape.rise = 0.4f;
        fxsFlat(L.tone, 0xE6FAFF);
        L.edge.wobble = 0.008f;
        L.time.t1 = 0.75f; L.time.grow = 0.3f; L.time.breakAt = 0.4f; L.time.redraw = 0.5f;
    }
    // ripple at the foot
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = 0.80f; L.z = 0.25f;
        L.shape.count = 2; L.shape.len = 1.1f; L.shape.wid = 0.07f; L.shape.ecc = 0.24f;
        L.shape.jag = 0.3f; L.shape.sub = 0.5f; L.shape.lobes = 4; L.shape.var = 0.8f; L.shape.travel = 0.8f;
        fxsFlat(L.tone, 0x8FD4FA);
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.05f; L.time.redraw = 0.4f;
    }
}

/* ----------------------------------------------------------- Drip Trail ---
 * SUSTAINED.  A wet edge that keeps dripping: stems creep down from a ledge of
 * liquid, bead at the end, the bead lets go and falls.
 */
inline void fxsPreset_DripTrail(FxsPreset& P) {
    P.dur = 14.0f; P.loop = true;
    P.look.glow = 0.1f; P.look.glowRadius = 0.05f; P.look.bloom = 0.1f; P.look.bloomRadius = 0.02f;

    // front stems
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.dir = 180.0f; L.oy = -0.85f; L.emit = EM_LINE; L.emitW = 0.78f;
        L.shape.variant = 2; L.shape.count = 6; L.shape.len = 1.0f; L.shape.wid = 0.10f;
        L.shape.taper = 0.22f; L.shape.round = 0.75f; L.shape.curl = 0.06f; L.shape.spread = 3.0f;
        L.shape.var = 0.85f; L.shape.rise = 0.6f; L.shape.gravity = 1.1f; L.shape.inner = 0.0f;
        L.shape.asym = 0.2f;
        fxsTones2(L.tone, 0xB80F2E, 0xE8334F, 0.55f);
        L.tone.depth = 0.035f; L.tone.chips = 0.7f; L.tone.hi = hex(0xFFB8C4);
        L.edge.wobble = 0.004f;
        L.time.loop = true; L.time.cycle = 1.7f; L.time.grow = 0.4f; L.time.breakAt = 0.8f; L.time.redraw = 0.1f;
    }
    // the ledge they hang from: drawn over the stem roots (one short stem of
    // its own in the middle, the rest is the base mass)
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.dir = 180.0f; L.oy = -0.87f; L.emit = EM_LINE; L.emitW = 1.12f; L.z = -0.02f;
        L.shape.variant = 2; L.shape.count = 1; L.shape.len = 0.30f; L.shape.wid = 0.07f;
        L.shape.taper = 0.25f; L.shape.round = 0.7f; L.shape.curl = 0.05f; L.shape.spread = 3.0f;
        L.shape.var = 0.5f; L.shape.rise = 0.5f; L.shape.gravity = 1.0f; L.shape.inner = 0.075f;
        fxsTones2(L.tone, 0xB80F2E, 0xE8334F, 0.55f);
        L.tone.depth = 0.035f; L.tone.chips = 0.0f; L.tone.hi = hex(0xFFB8C4);
        L.edge.wobble = 0.006f;
        L.time.loop = true; L.time.cycle = 2.3f; L.time.grow = 0.4f; L.time.breakAt = 0.8f; L.time.redraw = 0.1f;
    }
    // back stems, darker and thinner
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.dir = 180.0f; L.oy = -0.88f; L.emit = EM_LINE; L.emitW = 0.80f; L.z = 0.2f;
        L.shape.variant = 2; L.shape.count = 5; L.shape.len = 0.55f; L.shape.wid = 0.05f;
        L.shape.taper = 0.22f; L.shape.round = 0.7f; L.shape.curl = 0.06f; L.shape.spread = 3.0f;
        L.shape.var = 0.7f; L.shape.rise = 0.4f; L.shape.gravity = 0.8f; L.shape.inner = 0.0f;
        fxsFlat(L.tone, 0x7A0A1E);
        L.edge.wobble = 0.004f;
        L.time.loop = true; L.time.cycle = 2.1f; L.time.grow = 0.4f; L.time.breakAt = 0.8f; L.time.redraw = 0.1f;
    }
    // drops in free fall
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 180.0f; L.oy = -0.35f; L.emit = EM_LINE; L.emitW = 0.9f; L.z = -0.15f;
        fxsTones2(L.tone, 0xB80F2E, 0xE8334F, 0.5f); L.tone.hi = hex(0xFFB8C4);
        L.outer.count = 7; L.outer.shape = PSH_DROPLET; L.outer.size = 0.085f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 0.25f; L.outer.speedVar = 0.5f; L.outer.spread = 4.0f; L.outer.gravity = 1.7f;
        L.outer.drag = 0.0f; L.outer.loop = true; L.outer.cycle = 1.3f; L.outer.tone = 1; L.outer.core = 4;
        L.outer.trail = 0.9f; L.outer.zSpread = 0.3f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* ---------------------------------------------------------- Ink Spatter ---
 * A loaded brush flicked at the page: one wet blot with rounded spikes thrown
 * toward the upper right, satellite blots, flung needles, and a scatter of
 * dots that stop dead where they land.  A mark that stays, then is eaten away.
 */
inline void fxsPreset_InkSpatter(FxsPreset& P) {
    P.dur = 18.0f;
    P.look.glow = 0.0f; P.look.glowRadius = 0.04f; P.look.bloom = 0.0f; P.look.bloomRadius = 0.02f;

    // the blot
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 60.0f; L.ox = -0.35f; L.oy = 0.2f;
        // smooth uneven mass: BLOB spikes (sub) read as leaves, not as ink
        L.shape.variant = 0; L.shape.count = 7; L.shape.len = 0.50f; L.shape.lobes = 7;
        L.shape.sub = 0.0f; L.shape.jag = 1.0f; L.shape.inner = 0.80f; L.shape.ecc = 0.9f;
        fxsFlat(L.tone, 0x4B3FD0);
        L.edge.wobble = 0.030f; L.edge.wobbleFreq = 2.6f; L.edge.erode = 0.85f; L.edge.holeSize = 0.11f;
        L.edge.holes = 0.12f;
        L.time.grow = 0.10f; L.time.breakAt = 0.62f; L.time.redraw = 0.08f;
    }
    // flung needles
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 60.0f; L.ox = -0.35f; L.oy = 0.2f; L.z = 0.1f;
        L.shape.variant = 1; L.shape.count = 8; L.shape.len = 1.1f; L.shape.wid = 0.085f;
        L.shape.inner = 0.25f; L.shape.spread = 110.0f; L.shape.var = 0.8f; L.shape.travel = 0.2f;
        L.shape.asym = 0.7f; L.shape.taper = 1.0f;
        fxsFlat(L.tone, 0x4B3FD0);
        L.edge.wobble = 0.004f;
        L.time.t1 = 0.7f; L.time.grow = 0.2f; L.time.redraw = 0.1f;
    }
    // dots that land and stay
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 60.0f; L.ox = -0.35f; L.oy = 0.2f; L.z = -0.1f;
        fxsFlat(L.tone, 0x4B3FD0);
        L.outer.count = 46; L.outer.shape = PSH_DOT; L.outer.size = 0.085f; L.outer.sizeVar = 0.9f;
        L.outer.speed = 2.1f; L.outer.speedVar = 0.85f; L.outer.spread = 170.0f; L.outer.gravity = 0.05f;
        L.outer.drag = 4.0f; L.outer.life = 0.92f; L.outer.stagger = 0.04f; L.outer.startR = 0.2f;
        L.outer.tone = 0; L.outer.zSpread = 0.3f;
    }
    // a few long drops
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 55.0f; L.ox = -0.35f; L.oy = 0.2f; L.z = -0.2f;
        fxsFlat(L.tone, 0x4B3FD0);
        L.outer.count = 9; L.outer.shape = PSH_DROPLET; L.outer.size = 0.12f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 2.4f; L.outer.speedVar = 0.5f; L.outer.spread = 80.0f; L.outer.gravity = 0.1f;
        L.outer.drag = 3.5f; L.outer.life = 0.85f; L.outer.stagger = 0.05f; L.outer.startR = 0.4f;
        L.outer.tone = 0; L.outer.trail = 1.6f; L.outer.zSpread = 0.2f;
    }
}

/* --------------------------------------------------------- Ripple Rings ---
 * SUSTAINED.  Rings spreading on a water surface seen at a low angle: each one
 * a broken stroke with a dark underside, and a small bead that hops in the
 * middle.
 */
inline void fxsPreset_RippleRings(FxsPreset& P) {
    P.dur = 16.0f; P.loop = true;
    P.look.glow = 0.2f; P.look.glowRadius = 0.06f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.02f;

    // lit strokes
    {
        FxsLayer& L = P.add(ENG_RING);
        L.shape.variant = 0; L.shape.count = 3; L.shape.len = 1.45f; L.shape.wid = 0.085f; L.shape.ecc = 0.30f;
        L.shape.jag = 0.25f; L.shape.sub = 0.55f; L.shape.lobes = 4; L.shape.var = 0.9f;
        fxsTones2(L.tone, 0x4FB0F2, 0xDDF6FF, 0.5f); L.tone.depth = 0.016f;
        L.edge.wobble = 0.005f;
        L.time.loop = true; L.time.cycle = 1.9f; L.time.grow = 0.4f; L.time.breakAt = 0.8f; L.time.redraw = 0.3f;
    }
    // dark undersides
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = 0.035f; L.z = 0.1f;
        L.shape.variant = 0; L.shape.count = 3; L.shape.len = 1.47f; L.shape.wid = 0.12f; L.shape.ecc = 0.30f;
        L.shape.jag = 0.25f; L.shape.sub = 0.35f; L.shape.lobes = 3; L.shape.var = 0.8f;
        fxsFlat(L.tone, 0x1D5FB8);
        L.edge.wobble = 0.005f;
        L.time.loop = true; L.time.cycle = 1.9f; L.time.grow = 0.4f; L.time.breakAt = 0.8f; L.time.redraw = 0.3f;
    }
    // the bead that hops in the middle
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = 0.02f; L.z = -0.05f;
        L.shape.variant = 2; L.shape.count = 2; L.shape.len = 0.34f; L.shape.wid = 0.06f;
        L.shape.taper = 0.4f; L.shape.round = 0.6f; L.shape.curl = 0.1f; L.shape.spread = 20.0f;
        L.shape.var = 0.6f; L.shape.rise = 0.35f; L.shape.gravity = 0.1f;
        fxsTones2(L.tone, 0x4FB0F2, 0xDDF6FF, 0.5f); L.tone.depth = 0.02f;
        L.edge.wobble = 0.003f;
        L.time.loop = true; L.time.cycle = 0.95f; L.time.grow = 0.4f; L.time.breakAt = 0.8f; L.time.redraw = 0.2f;
        L.outer.count = 5; L.outer.shape = PSH_DROPLET; L.outer.size = 0.045f; L.outer.speed = 0.7f;
        L.outer.spread = 80.0f; L.outer.gravity = 0.7f; L.outer.drag = 1.0f; L.outer.loop = true;
        L.outer.cycle = 0.95f; L.outer.tone = 1; L.outer.zSpread = 0.2f;
    }
}

/* ----------------------------------------------------------- Wave Crest ---
 * A breaking wave travelling right: one thick curling stroke of water with a
 * pale top edge, torn at its tail, spray fingers off the lip, foam at the foot.
 */
inline void fxsPreset_WaveCrest(FxsPreset& P) {
    P.dur = 24.0f;
    P.look.glow = 0.2f; P.look.glowRadius = 0.07f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.02f;

    // the wave body
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 22.0f; L.ox = -0.3f; L.oy = -0.1f;
        L.shape.variant = 1; L.shape.len = 3.3f; L.shape.wid = 0.95f; L.shape.arc = 2.7f; L.shape.ecc = 0.85f;
        L.shape.taper = 0.45f; L.shape.round = 0.5f; L.shape.sub = 0.6f; L.shape.jag = 0.4f; L.shape.travel = 0.85f;
        fxsTones3(L.tone, 0x1763C0, 0x3FA3EE, 0xCFF1FF, 0.30f, 0.80f);
        L.tone.wDepth = 0.35f; L.tone.wLight = 0.65f; L.tone.depth = 0.10f; L.tone.chips = 0.8f;
        L.tone.hi = hex(0xF4FDFF);
        L.edge.wobble = 0.014f;
        L.time.grow = 0.35f; L.time.breakAt = 0.55f; L.time.redraw = 0.35f; L.time.driftX = 0.5f;
    }
    // spray off the lip
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.dir = 50.0f; L.ox = 0.25f; L.oy = -0.25f; L.emit = EM_LINE; L.emitW = 0.45f; L.z = -0.08f;
        L.shape.variant = 2; L.shape.count = 6; L.shape.len = 0.55f; L.shape.wid = 0.06f;
        L.shape.taper = 0.5f; L.shape.round = 0.3f; L.shape.curl = 0.5f; L.shape.spread = 50.0f;
        L.shape.var = 0.7f; L.shape.sub = 0.6f; L.shape.rise = 0.5f; L.shape.gravity = 0.4f;
        fxsTones2(L.tone, 0x6CC8F8, 0xE6FAFF, 0.5f); L.tone.depth = 0.02f;
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.10f; L.time.t1 = 0.85f; L.time.grow = 0.3f; L.time.breakAt = 0.4f; L.time.redraw = 0.4f;
        L.time.driftX = 0.6f;
        L.outer.count = 18; L.outer.shape = PSH_DROPLET; L.outer.size = 0.07f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 1.6f; L.outer.spread = 80.0f; L.outer.gravity = 1.2f; L.outer.drag = 1.2f;
        L.outer.life = 0.8f; L.outer.stagger = 0.2f; L.outer.tone = 0; L.outer.zSpread = 0.4f;
    }
    // foam at the foot
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.ox = 0.75f; L.oy = 0.62f; L.emit = EM_LINE; L.emitW = 0.7f; L.z = -0.15f;
        L.shape.variant = 2; L.shape.count = 9; L.shape.len = 0.22f; L.shape.wid = 0.19f;
        L.shape.var = 0.9f; L.shape.sub = 0.5f; L.shape.jag = 0.0f; L.shape.rise = 0.04f;
        fxsTones3(L.tone, 0x1763C0, 0x6CC8F8, 0xDDF6FF, 0.14f, 0.62f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.lightDir = 340.0f;
        L.tone.innerLine = 2.0f; L.tone.lineTone = 0;
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.12f; L.time.grow = 0.3f; L.time.breakAt = 0.5f; L.time.redraw = 0.3f; L.time.driftX = 0.5f;
    }
}

/* ---------------------------------------------------------- Bubble Rise ---
 * SUSTAINED.  Bubbles climbing from below: thin drawn rings with a highlight
 * chip, a few big near the lens, many small far away, fizz dots between them.
 */
inline void fxsPreset_BubbleRise(FxsPreset& P) {
    P.dur = 12.0f; P.loop = true;
    P.look.glow = 0.3f; P.look.glowRadius = 0.06f; P.look.bloom = 0.1f; P.look.bloomRadius = 0.02f;

    for (int k = 0; k < 3; ++k) {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = 1.1f; L.dir = k == 1 ? -4.0f : 5.0f; L.emit = EM_LINE; L.emitW = k == 2 ? 0.9f : 0.75f;
        L.z = k == 0 ? 0.0f : (k == 1 ? 0.45f : -0.45f);
        fxsTones2(L.tone, k == 1 ? 0x3F9AD8 : 0x8FDCFA, 0xDDF6FF, 0.5f); L.tone.hi = hex(0xF4FDFF);
        L.outer.count = k == 0 ? 12 : (k == 1 ? 22 : 4);
        L.outer.shape = PSH_BUBBLE;
        L.outer.size = k == 0 ? 0.12f : (k == 1 ? 0.055f : 0.27f);
        L.outer.sizeVar = 0.6f; L.outer.speed = k == 2 ? 2.7f : 2.3f; L.outer.speedVar = 0.5f;
        L.outer.spread = 16.0f; L.outer.gravity = -0.3f; L.outer.drag = 0.4f;
        L.outer.loop = true; L.outer.cycle = k == 0 ? 2.6f : (k == 1 ? 3.2f : 2.2f);
        L.outer.tone = 0; L.outer.zSpread = 0.25f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // fizz
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = 1.1f; L.emit = EM_LINE; L.emitW = 0.6f; L.z = 0.2f;
        fxsFlat(L.tone, 0xDDF6FF);
        L.outer.count = 26; L.outer.shape = PSH_DOT; L.outer.size = 0.022f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 2.6f; L.outer.speedVar = 0.6f; L.outer.spread = 12.0f; L.outer.gravity = -0.3f;
        L.outer.drag = 0.3f; L.outer.loop = true; L.outer.cycle = 1.7f; L.outer.tone = 0;
        L.outer.twinkle = 0.15f; L.outer.zSpread = 0.4f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* -------------------------------------------------------- Liquid Ribbon ---
 * A band of water thrown through the air in a long curve: thick in the belly,
 * needle at both ends, a pale edge and highlight streaks riding in it, thin
 * strands peeling off its tail, a thinner second strand beside it.
 */
inline void fxsPreset_LiquidRibbon(FxsPreset& P) {
    P.dur = 20.0f;
    P.look.glow = 0.2f; P.look.glowRadius = 0.07f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.02f;

    // main band
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 62.0f; L.ox = -1.35f; L.oy = 0.55f;
        L.shape.variant = 2; L.shape.len = 2.9f; L.shape.wid = 0.34f; L.shape.curl = 0.9f; L.shape.curlFreq = 0.9f;
        L.shape.taper = 0.5f; L.shape.round = 0.45f; L.shape.sub = 0.55f; L.shape.jag = 0.3f; L.shape.travel = 0.9f;
        fxsTones3(L.tone, 0x1D6BC4, 0x3FA3EE, 0xBFEAFF, 0.32f, 0.82f);
        L.tone.wDepth = 0.45f; L.tone.wLight = 0.55f; L.tone.depth = 0.07f; L.tone.chips = 1.0f;
        L.tone.hi = hex(0xF4FDFF);
        L.edge.wobble = 0.012f;
        L.time.grow = 0.35f; L.time.breakAt = 0.5f; L.time.redraw = 0.3f;
        L.outer.count = 16; L.outer.shape = PSH_DROPLET; L.outer.size = 0.075f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 2.6f; L.outer.speedVar = 0.6f; L.outer.spread = 50.0f; L.outer.gravity = 1.6f;
        L.outer.drag = 0.8f; L.outer.life = 0.8f; L.outer.stagger = 0.2f; L.outer.startR = 0.4f;
        L.outer.tone = 1; L.outer.core = 4; L.outer.zSpread = 0.4f; L.outer.trail = 0.8f;
    }
    // second strand, behind
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 54.0f; L.ox = -1.30f; L.oy = 0.50f; L.z = 0.2f;
        L.shape.variant = 2; L.shape.len = 2.4f; L.shape.wid = 0.10f; L.shape.curl = 1.1f; L.shape.curlFreq = 1.4f;
        L.shape.taper = 0.6f; L.shape.round = 0.4f; L.shape.sub = 0.3f; L.shape.travel = 0.95f;
        fxsFlat(L.tone, 0x1D6BC4);
        L.edge.wobble = 0.010f;
        L.time.t0 = 0.06f; L.time.grow = 0.4f; L.time.breakAt = 0.5f; L.time.redraw = 0.3f;
    }
}

/* The ten slots.  Slot order is the popup order and is shipped. */
static const FxsPresetEntry kFxsFamily_Liquid[10] = {
    { "Splash Crown",        fxsPreset_SplashCrown },
    { "Droplet Spray",       fxsPreset_DropletSpray },
    { "Goo Splat",           fxsPreset_GooSplat },
    { "Water Burst",         fxsPreset_WaterBurst },
    { "Drip Trail",          fxsPreset_DripTrail },
    { "Ink Spatter",         fxsPreset_InkSpatter },
    { "Ripple Rings",        fxsPreset_RippleRings },
    { "Wave Crest",          fxsPreset_WaveCrest },
    { "Bubble Rise",         fxsPreset_BubbleRise },
    { "Liquid Ribbon",       fxsPreset_LiquidRibbon },
};

} // namespace fxs
} // namespace ztfx
