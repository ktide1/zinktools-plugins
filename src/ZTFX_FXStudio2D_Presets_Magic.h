/*
 * ZTFX_FXStudio2D_Presets_Magic.h -- family 7 of 8: MAGIC AND ENERGY.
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

/* ----------------------------------------------------------- Energy Orb ---
 * A held ball of energy.  SUSTAINED.  A dark uneven shell, a few large hot
 * patches, drawn swirl strokes turning inside it, a white-hot centre, small
 * arcs crawling off the surface, and two broken rings turning round it.
 * Reference: R1 blue orb (dark crescents and swirls inside a bright ball).
 */
inline void fxsPreset_EnergyOrb(FxsPreset& P) {
    P.dur = 14.0f; P.loop = true;
    P.look.glow = 0.7f; P.look.glowRadius = 0.14f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.03f;

    // turning rings
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.15f;
        L.shape.variant = 1; L.shape.count = 2; L.shape.len = 0.86f; L.shape.wid = 0.034f;
        L.shape.ecc = 0.42f; L.shape.jag = 0.4f; L.shape.sub = 0.9f; L.shape.lobes = 3;
        L.shape.var = 1.0f; L.shape.spin = 0.6f;
        fxsFlat(L.tone, 0xC792FF);
        L.edge.wobble = 0.004f;
        L.time.loop = true; L.time.cycle = 1.2f; L.time.redraw = 0.5f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // crawling arcs
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = 0.36f;
        L.shape.variant = 2; L.shape.count = 5; L.shape.len = 0.50f; L.shape.wid = 0.016f;
        L.shape.jag = 0.8f; L.shape.sub = 0.5f; L.shape.lobes = 6; L.shape.spread = 120.0f; L.shape.var = 0.6f;
        fxsTones2(L.tone, 0xE39BFF, 0xFFFFFF, 0.5f); L.tone.depth = 0.008f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // the orb
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.shape.variant = 2; L.shape.len = 0.46f; L.shape.lobes = 9; L.shape.jag = 0.22f;
        fxsTones4(L.tone, 0x4A18B4, 0x9A36EC, 0xE874FF, 0xFFFFFF, 0.24f, 0.62f, 1.02f);
        L.tone.wDepth = 0.86f; L.tone.depth = 0.34f; L.tone.wCell = 0.22f; L.tone.cell = 0.21f;
        L.tone.chips = 1.0f; L.tone.hi = hex(0xFFFFFF);
        L.edge.wobble = 0.010f; L.edge.wobbleFreq = 3.2f;
        L.time.loop = true; L.time.cycle = 0.8f; L.time.redraw = 0.5f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.inner.count = 9; L.inner.shape = PSH_DOT; L.inner.size = 0.035f; L.inner.speed = 0.36f;
        L.inner.loop = true; L.inner.cycle = 1.1f; L.inner.tone = 4; L.inner.drag = 0.5f;
        L.outer.count = 12; L.outer.shape = PSH_DOT; L.outer.size = 0.028f; L.outer.speed = 0.55f;
        L.outer.startR = 0.42f; L.outer.loop = true; L.outer.cycle = 1.4f; L.outer.tone = 2; L.outer.core = 4;
        L.outer.gravity = -0.12f; L.outer.drag = 1.0f; L.outer.zSpread = 0.4f; L.outer.twinkle = 0.2f;
    }
    // swirl strokes turning inside the ball
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.z = -0.05f;
        L.shape.variant = 3; L.shape.count = 3; L.shape.len = 0.36f; L.shape.wid = 0.075f;
        L.shape.turns = 0.8f; L.shape.taper = 0.7f; L.shape.round = 0.2f; L.shape.spread = 360.0f;
        L.shape.var = 0.6f; L.shape.travel = 0.9f; L.shape.ecc = 0.9f;
        fxsTones2(L.tone, 0xF4B4FF, 0xFFFFFF, 0.6f); L.tone.depth = 0.02f;
        L.edge.wobble = 0.006f;
        L.time.loop = true; L.time.cycle = 1.0f; L.time.redraw = 0.3f; L.time.grow = 0.5f; L.time.breakAt = 0.5f;
    }
}

/* ------------------------------------------------------------ Charge Up ---
 * Power gathering.  SUSTAINED.  Nothing here is a closed ring: open brush
 * arcs with fat bellies and needle ends are sucked in and shrink, streaks and
 * tailed drops fly IN from all round, and an uneven core swells and throws
 * short spikes.  Reference: R2 charge shots (inward streaks, spiky core).
 */
inline void fxsPreset_ChargeUp(FxsPreset& P) {
    P.dur = 16.0f; P.loop = true;
    P.look.glow = 0.8f; P.look.glowRadius = 0.14f; P.look.bloom = 0.35f; P.look.bloomRadius = 0.035f;

    // far inbound streaks: many, thin, dark
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = 0.45f;
        fxsFlat(L.tone, 0x2A63E0); L.tone.hi = hex(0x8FD0FF);
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.outer.count = 30; L.outer.shape = PSH_STREAK; L.outer.size = 0.018f; L.outer.sizeVar = 0.6f;
        L.outer.speed = -1.6f; L.outer.speedVar = 0.4f; L.outer.startR = 0.25f; L.outer.drag = 0.0f;
        L.outer.loop = true; L.outer.cycle = 0.7f; L.outer.tone = 0; L.outer.core = -1;
        L.outer.trail = 1.8f; L.outer.zSpread = 0.3f;
    }
    // brush arcs closing in from two sides: open strokes with needle ends that
    // turn as they shrink.  Never a closed ring (spread < 360).
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.3f; L.dir = 215.0f;
        L.shape.variant = 2; L.shape.count = 2; L.shape.len = 1.15f; L.shape.wid = 0.085f;
        L.shape.jag = 0.9f; L.shape.sub = 0.5f; L.shape.lobes = 3; L.shape.var = 1.0f; L.shape.ecc = 0.9f;
        L.shape.spread = 125.0f; L.shape.spin = -0.45f;
        fxsFlat(L.tone, 0x2F6CF0);
        L.edge.wobble = 0.010f; L.edge.wobbleFreq = 2.4f;
        L.time.loop = true; L.time.cycle = 0.8f; L.time.redraw = 0.7f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.2f; L.dir = 40.0f;
        L.shape.variant = 2; L.shape.count = 2; L.shape.len = 1.40f; L.shape.wid = 0.12f;
        L.shape.jag = 0.9f; L.shape.sub = 0.45f; L.shape.lobes = 3; L.shape.var = 1.0f; L.shape.ecc = 0.88f;
        L.shape.spread = 165.0f; L.shape.spin = 0.55f;
        fxsTones2(L.tone, 0x2F8CF5, 0xBFF2FF, 0.55f); L.tone.depth = 0.022f;
        L.edge.wobble = 0.012f; L.edge.wobbleFreq = 2.4f;
        L.time.loop = true; L.time.cycle = 1.05f; L.time.redraw = 0.7f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // inbound streaks: the main pull
    {
        FxsLayer& L = P.add(ENG_NONE);
        fxsTones2(L.tone, 0x45C4FF, 0xC8F6FF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.outer.count = 22; L.outer.shape = PSH_STREAK; L.outer.size = 0.030f; L.outer.sizeVar = 0.7f;
        L.outer.speed = -1.35f; L.outer.speedVar = 0.5f; L.outer.startR = 0.16f; L.outer.drag = 0.0f;
        L.outer.loop = true; L.outer.cycle = 0.55f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.trail = 1.6f; L.outer.zSpread = 0.5f;
    }
    // a few fat tailed drops in front
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = -0.3f;
        fxsFlat(L.tone, 0x8FE4FF); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.outer.count = 7; L.outer.shape = PSH_DROPLET; L.outer.size = 0.085f; L.outer.sizeVar = 0.6f;
        L.outer.speed = -1.25f; L.outer.speedVar = 0.4f; L.outer.startR = 0.18f; L.outer.drag = 0.0f;
        L.outer.loop = true; L.outer.cycle = 0.75f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.trail = 2.4f; L.outer.zSpread = 0.2f;
    }
    // core spikes: uneven, one dominant diagonal
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 25.0f;
        L.shape.variant = 0; L.shape.count = 7; L.shape.len = 0.50f; L.shape.wid = 0.07f;
        L.shape.inner = 0.06f; L.shape.var = 0.9f; L.shape.travel = 0.0f; L.shape.asym = 0.8f;
        fxsFlat(L.tone, 0xC8F6FF);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.35f; L.time.redraw = 1.0f; L.time.grow = 0.5f; L.time.breakAt = 0.8f;
    }
    // the core: swells as the charge builds
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.z = -0.1f;
        L.shape.variant = 2; L.shape.len = 0.17f; L.shape.lobes = 7; L.shape.jag = 0.4f;
        fxsTones3(L.tone, 0x1F6BF0, 0x6FDCFF, 0xFFFFFF, 0.30f, 0.70f);
        L.tone.wDepth = 0.85f; L.tone.depth = 0.12f; L.tone.wCell = 0.2f; L.tone.cell = 0.09f;
        L.edge.wobble = 0.012f; L.edge.wobbleFreq = 4.0f;
        L.time.loop = true; L.time.cycle = 0.45f; L.time.redraw = 0.7f; L.time.grow = 0.2f; L.time.breakAt = 0.8f;
        L.time.expand = 1.6f;
    }
    // arcs crawling on the core
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = 0.20f; L.z = -0.15f;
        L.shape.variant = 2; L.shape.count = 3; L.shape.len = 0.42f; L.shape.wid = 0.013f;
        L.shape.jag = 0.7f; L.shape.sub = 0.5f; L.shape.lobes = 5; L.shape.spread = 150.0f; L.shape.var = 0.8f;
        fxsFlat(L.tone, 0xE8FBFF);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* ----------------------------------------------------------- Power Aura ---
 * The aura of a powered-up figure.  SUSTAINED.  Not a fire: the envelope is a
 * translucent mass with a BRIGHT RIM and a darker inside (the figure shows
 * through), sharp straight spikes shoot up the sides, streaks rise fast,
 * chips lift off the floor and a flat ring turns at the feet.
 * Construction: rim-lit flame envelope (tone 0 = the bright edge).
 */
inline void fxsPreset_PowerAura(FxsPreset& P) {
    P.dur = 14.0f; P.loop = true;
    P.look.glow = 0.8f; P.look.glowRadius = 0.14f; P.look.bloom = 0.25f; P.look.bloomRadius = 0.03f;
    const float gy = 1.25f;

    // ignition: a flat ring kicked out along the floor
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = gy; L.z = 0.3f;
        L.shape.variant = 0; L.shape.len = 1.6f; L.shape.wid = 0.08f; L.shape.ecc = 0.22f;
        L.shape.jag = 0.5f; L.shape.var = 1.0f; L.shape.sub = 0.8f; L.shape.lobes = 4;
        fxsFlat(L.tone, 0xFFE27A);
        L.time.t0 = 0.0f; L.time.t1 = 0.34f; L.time.redraw = 0.5f;
    }
    // the far envelope: wide, tall, see-through
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.62f; L.z = 0.25f;
        L.shape.variant = 0; L.shape.count = 7; L.shape.len = 3.5f; L.shape.wid = 0.22f;
        L.shape.taper = 0.75f; L.shape.curl = 0.30f; L.shape.curlFreq = 0.9f; L.shape.spread = 16.0f;
        L.shape.var = 0.55f; L.shape.sub = 0.5f; L.shape.rise = 0.5f; L.shape.inner = 0.30f; L.shape.asym = 0.25f;
        fxsTones2(L.tone, 0xFFC42E, 0xD9620A, 0.5f); L.tone.depth = 0.030f;
        L.tone.opacity = 0.50f;
        L.edge.wobble = 0.012f; L.edge.wobbleFreq = 2.2f;
        L.time.loop = true; L.time.cycle = 0.9f; L.time.redraw = 0.45f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // floor ring turning at the feet
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = gy; L.z = 0.1f;
        L.shape.variant = 1; L.shape.count = 2; L.shape.len = 0.85f; L.shape.wid = 0.06f; L.shape.ecc = 0.22f;
        L.shape.jag = 0.7f; L.shape.var = 1.0f; L.shape.sub = 0.95f; L.shape.lobes = 3; L.shape.spin = 0.6f;
        fxsFlat(L.tone, 0xFFE27A);
        L.edge.wobble = 0.006f;
        L.time.loop = true; L.time.cycle = 1.0f; L.time.redraw = 0.6f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // the near envelope: narrower, hotter rim
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.46f;
        L.shape.variant = 0; L.shape.count = 6; L.shape.len = 2.9f; L.shape.wid = 0.16f;
        L.shape.taper = 0.8f; L.shape.curl = 0.35f; L.shape.curlFreq = 1.1f; L.shape.spread = 12.0f;
        L.shape.var = 0.6f; L.shape.sub = 0.6f; L.shape.rise = 0.6f; L.shape.inner = 0.22f; L.shape.asym = -0.3f;
        fxsTones2(L.tone, 0xFFF0A0, 0xF08A14, 0.5f); L.tone.depth = 0.024f;
        L.tone.opacity = 0.62f;
        L.edge.wobble = 0.010f; L.edge.wobbleFreq = 2.6f;
        L.time.loop = true; L.time.cycle = 0.7f; L.time.redraw = 0.45f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // straight spikes shooting up through it
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.oy = gy; L.ox = 0.07f; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.36f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.count = 3; L.shape.len = 2.9f; L.shape.wid = 0.05f;
        L.shape.taper = 0.6f; L.shape.spread = 14.0f; L.shape.var = 0.95f; L.shape.asym = 0.6f;
        fxsFlat(L.tone, 0xFFF8D0); L.tone.opacity = 0.85f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.40f; L.time.redraw = 0.8f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // chips lifting off the floor
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.8f; L.z = -0.2f;
        L.shape.count = 8; L.shape.len = 0.25f; L.shape.wid = 0.045f; L.shape.var = 0.8f; L.shape.ecc = 0.6f;
        L.shape.spread = 50.0f; L.shape.rise = 1.3f; L.shape.spin = 0.7f;
        fxsTones2(L.tone, 0x8A4A12, 0xFFD46A, 0.5f); L.tone.wDepth = 0.0f; L.tone.wAlong = 1.0f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 1.3f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // fast rising streaks
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.7f; L.z = -0.3f;
        fxsTones2(L.tone, 0xFFE27A, 0xFFFFFF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.outer.count = 20; L.outer.shape = PSH_STREAK; L.outer.size = 0.026f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 2.0f; L.outer.speedVar = 0.5f; L.outer.spread = 8.0f; L.outer.drag = 0.6f;
        L.outer.loop = true; L.outer.cycle = 0.6f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.trail = 0.9f; L.outer.zSpread = 0.5f;
    }
}

/* --------------------------------------------------- Magic Circle Burst ---
 * A circle that draws itself on, turns, then goes off.
 * Reference: R2 magic rings (line rings, inscribed figure, ticks) - drawn
 * here with uneven line weight and wobble rather than vector-clean.
 * Life: the rings sweep on and the star is ruled in side by side (8 frames)
 * -> it turns, motes lift off the line -> spiky flash, needles thrown, a
 * broken ring leaves -> the circle thins away, glints drift up.
 */
inline void fxsPreset_MagicCircleBurst(FxsPreset& P) {
    P.dur = 30.0f;
    P.look.glow = 0.8f; P.look.glowRadius = 0.11f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.03f;
    const float tB = 0.50f;

    // outer rim with ticks and small marks
    {
        FxsLayer& L = P.add(ENG_GLYPH);
        L.z = 0.1f;
        L.shape.variant = 2; L.shape.count = 1; L.shape.len = 1.0f; L.shape.wid = 0.030f;
        L.shape.lobes = 9; L.shape.sub = 1.0f; L.shape.spin = -0.12f;
        fxsFlat(L.tone, 0xFFB93C);
        L.edge.wobble = 0.006f; L.edge.wobbleFreq = 2.5f;
        L.time.t0 = 0.0f; L.time.t1 = 0.86f; L.time.grow = 0.34f; L.time.breakAt = 0.62f; L.time.redraw = 0.4f;
        // motes lifting off the line while it charges
        L.emit = EM_RING; L.emitW = 0.9f;
        L.outer.count = 16; L.outer.shape = PSH_DOT; L.outer.size = 0.035f; L.outer.speed = 0.1f;
        L.outer.gravity = -0.5f; L.outer.drag = 0.5f; L.outer.life = 0.35f; L.outer.stagger = 0.5f;
        L.outer.tone = 0; L.outer.core = 4; L.outer.twinkle = 0.2f; L.outer.zSpread = 0.3f;
        L.tone.hi = hex(0xFFFFFF);
    }
    // the main figure: double ring and a six-point star
    {
        FxsLayer& L = P.add(ENG_GLYPH);
        L.shape.variant = 1; L.shape.count = 3; L.shape.len = 0.90f; L.shape.wid = 0.036f;
        L.shape.lobes = 6; L.shape.inner = 0.64f; L.shape.sub = 0.0f; L.shape.spin = 0.16f;
        fxsFlat(L.tone, 0xFFDC6A);
        L.edge.wobble = 0.006f; L.edge.wobbleFreq = 2.5f;
        L.time.t0 = 0.03f; L.time.t1 = 0.88f; L.time.grow = 0.36f; L.time.breakAt = 0.6f; L.time.redraw = 0.4f;
    }
    // the small inner seal, turning the other way
    {
        FxsLayer& L = P.add(ENG_GLYPH);
        L.z = -0.1f;
        L.shape.variant = 0; L.shape.count = 1; L.shape.len = 0.30f; L.shape.wid = 0.030f;
        L.shape.lobes = 3; L.shape.inner = 0.95f; L.shape.spin = -0.5f;
        fxsFlat(L.tone, 0xFFF3B8);
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.12f; L.time.t1 = 0.80f; L.time.grow = 0.3f; L.time.breakAt = 0.6f; L.time.redraw = 0.4f;
    }
    // the burst: broken ring leaving
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.2f;
        L.shape.variant = 0; L.shape.len = 1.75f; L.shape.wid = 0.10f; L.shape.jag = 0.9f; L.shape.var = 1.0f;
        L.shape.sub = 1.0f; L.shape.lobes = 5;
        fxsFlat(L.tone, 0xFFB93C);
        L.edge.wobble = 0.006f;
        L.time.t0 = tB; L.time.t1 = 0.92f; L.time.redraw = 0.5f;
    }
    // needles thrown outward
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 20.0f; L.z = -0.15f;
        L.shape.variant = 3; L.shape.count = 13; L.shape.len = 0.95f; L.shape.wid = 0.06f;
        L.shape.inner = 0.35f; L.shape.var = 0.85f; L.shape.travel = 0.9f; L.shape.asym = 0.7f;
        fxsTones2(L.tone, 0xFFD056, 0xFFFFFF, 0.5f); L.tone.depth = 0.012f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tB; L.time.t1 = 0.90f; L.time.grow = 0.2f; L.time.redraw = 0.3f;
    }
    // the flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 300.0f; L.z = -0.2f;
        L.shape.variant = 1; L.shape.len = 0.85f; L.shape.lobes = 8; L.shape.sub = 1.0f;
        L.shape.round = 0.05f; L.shape.asym = 0.6f;
        fxsTones3(L.tone, 0xFFB93C, 0xFFF0A8, 0xFFFFFF, 0.25f, 0.55f); L.tone.depth = 0.08f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tB - 0.02f; L.time.t1 = tB + 0.26f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
    }
    // glints drifting up afterwards
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = -0.3f;
        fxsFlat(L.tone, 0xFFE9A0); L.tone.hi = hex(0xFFFFFF);
        L.time.t0 = tB; L.time.t1 = 1.0f;
        L.outer.count = 24; L.outer.shape = PSH_STAR; L.outer.size = 0.12f; L.outer.sizeVar = 0.8f;
        L.outer.speed = 1.5f; L.outer.gravity = -0.35f; L.outer.drag = 3.0f; L.outer.life = 0.8f;
        L.outer.stagger = 0.15f; L.outer.startR = 0.2f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.twinkle = 0.3f; L.outer.zSpread = 0.6f;
    }
}

/* ---------------------------------------------------------- Rune Sparks ---
 * Small sigils that are written in the air one after another, drift up,
 * turn, and thin away among glints.  Construction: four unequal seals at
 * uneven places and times (never a row), each a different figure.
 */
inline void fxsPreset_RuneSparks(FxsPreset& P) {
    P.dur = 28.0f;
    P.look.glow = 0.75f; P.look.glowRadius = 0.09f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.025f;
    static const float sx[4]  = { -0.85f, 0.10f, 0.95f, -0.25f };
    static const float sy[4]  = {  0.30f, -0.30f, 0.15f, 0.70f };
    static const float sl[4]  = {  0.30f, 0.44f, 0.24f, 0.19f };
    static const float st0[4] = {  0.00f, 0.10f, 0.20f, 0.30f };
    static const int   sv[4]  = { 0, 1, 2, 0 };
    static const int   sn[4]  = { 3, 5, 5, 4 };

    for (int i = 0; i < 4; ++i) {
        FxsLayer& L = P.add(ENG_GLYPH);
        L.ox = sx[i]; L.oy = sy[i]; L.dir = 37.0f * (float)i; L.z = 0.25f - 0.15f * (float)i;
        L.shape.variant = sv[i]; L.shape.count = (i == 1) ? 2 : 1; L.shape.len = sl[i];
        L.shape.wid = 0.026f + 0.006f * (float)(i == 1);
        L.shape.lobes = sn[i]; L.shape.inner = 0.92f; L.shape.sub = (i == 1) ? 0.5f : 0.0f;
        L.shape.spin = (i & 1) ? -0.35f : 0.45f; L.shape.ecc = 1.0f - 0.12f * (float)(i == 2);
        if (i & 1) fxsFlat(L.tone, 0xC8FFF0); else fxsFlat(L.tone, 0x4DF0C0);
        L.tone.hi = hex(0xFFFFFF);
        L.edge.wobble = 0.005f; L.edge.wobbleFreq = 3.0f;
        L.time.t0 = st0[i]; L.time.t1 = st0[i] + 0.66f; L.time.grow = 0.3f; L.time.breakAt = 0.55f;
        L.time.redraw = 0.4f; L.time.driftY = -0.40f - 0.1f * (float)i; L.time.driftX = (i & 1) ? 0.08f : -0.06f;
        // glints shed as it is written and as it goes
        L.outer.count = 8; L.outer.shape = PSH_STAR; L.outer.size = 0.17f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 0.5f; L.outer.gravity = -0.25f; L.outer.drag = 2.5f; L.outer.life = 0.4f;
        L.outer.stagger = 0.75f; L.outer.startR = sl[i] * 0.6f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.twinkle = 0.3f; L.outer.zSpread = 0.3f;
    }
    // a pop of needles as the two larger seals are finished
    for (int k = 0; k < 2; ++k) {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.ox = sx[k]; L.oy = sy[k] - 0.08f; L.dir = 30.0f + 100.0f * (float)k; L.z = -0.2f;
        L.shape.variant = 3; L.shape.count = 7 + 2 * k; L.shape.len = 0.30f + 0.12f * (float)k;
        L.shape.wid = 0.04f; L.shape.inner = sl[k] * 1.08f; L.shape.var = 0.9f; L.shape.travel = 0.9f;
        L.shape.asym = 0.8f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = st0[k] + 0.17f; L.time.t1 = st0[k] + 0.42f; L.time.grow = 0.25f; L.time.redraw = 0.3f;
    }
    // the pen strokes: short streaks flicking between the seals
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.emit = EM_DISC; L.emitW = 0.9f; L.oy = 0.2f;
        fxsTones2(L.tone, 0x4DF0C0, 0xFFFFFF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.outer.count = 26; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f;
        L.outer.speed = 0.45f; L.outer.gravity = -0.3f; L.outer.drag = 2.0f; L.outer.life = 0.3f;
        L.outer.stagger = 0.75f; L.outer.tone = 0; L.outer.core = 4; L.outer.zSpread = 0.5f;
    }
    // motes
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.emit = EM_DISC; L.emitW = 1.0f; L.oy = 0.1f; L.z = -0.3f;
        fxsFlat(L.tone, 0xC8FFF0); L.tone.hi = hex(0xFFFFFF);
        L.outer.count = 22; L.outer.shape = PSH_DOT; L.outer.size = 0.035f;
        L.outer.speed = 0.2f; L.outer.gravity = -0.6f; L.outer.drag = 0.5f; L.outer.life = 0.45f;
        L.outer.stagger = 0.6f; L.outer.tone = 0; L.outer.core = 4; L.outer.twinkle = 0.3f; L.outer.zSpread = 0.6f;
    }
}

/* ----------------------------------------------------------- Beam Blast ---
 * A fat beam fired left to right.
 * Reference: R2 blue beam (flat white core, coloured edge, torn tail), R1
 * for the flat-colour treatment.
 * Life: streaks gather at the muzzle (3 frames) -> spiky muzzle flash, the
 * beam shoots to full length on one drawing -> held with a wobbling edge, a
 * tall ring slides down it, streaks race along -> the tail chases the head
 * and tears into prongs -> gone.
 */
inline void fxsPreset_BeamBlast(FxsPreset& P) {
    P.dur = 20.0f;
    P.look.glow = 0.85f; P.look.glowRadius = 0.14f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.035f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.015f; P.look.distRadius = 0.6f;
    const float mx = -1.85f, tF = 0.13f;

    // gathering at the muzzle
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.ox = mx; L.z = 0.1f;
        fxsTones2(L.tone, 0x45B8FF, 0xFFFFFF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.t0 = 0.0f; L.time.t1 = tF + 0.03f;
        L.outer.count = 16; L.outer.shape = PSH_STREAK; L.outer.size = 0.026f;
        L.outer.speed = -0.8f; L.outer.speedVar = 0.5f; L.outer.startR = 0.06f; L.outer.drag = 0.0f;
        L.outer.life = 0.6f; L.outer.stagger = 0.5f; L.outer.trail = 1.6f; L.outer.tone = 0; L.outer.core = 4;
    }
    // the beam body: deep edge, bright fill
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.ox = mx; L.dir = 90.0f; L.z = 0.1f;
        L.shape.variant = 0; L.shape.count = 1; L.shape.len = 4.4f; L.shape.wid = 0.50f;
        L.shape.taper = 0.10f; L.shape.round = 0.85f; L.shape.curl = 0.0f; L.shape.travel = 1.0f;
        L.shape.sub = 0.7f; L.shape.jag = 0.5f;
        fxsTones2(L.tone, 0x2548D8, 0x49B4FF, 0.5f); L.tone.depth = 0.045f;
        L.edge.wobble = 0.009f; L.edge.wobbleFreq = 1.2f;
        L.time.t0 = tF; L.time.t1 = 1.0f; L.time.grow = 0.10f; L.time.breakAt = 0.5f; L.time.redraw = 0.6f;
    }
    // the white core, moving on its own
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.ox = mx; L.dir = 90.0f;
        L.shape.variant = 0; L.shape.count = 1; L.shape.len = 4.3f; L.shape.wid = 0.24f;
        L.shape.taper = 0.25f; L.shape.round = 0.7f; L.shape.curl = 0.0f; L.shape.travel = 1.0f;
        L.shape.sub = 0.4f; L.shape.jag = 0.3f;
        fxsTones2(L.tone, 0xBFEAFF, 0xFFFFFF, 0.5f); L.tone.depth = 0.03f;
        L.edge.wobble = 0.006f; L.edge.wobbleFreq = 1.7f;
        L.time.t0 = tF; L.time.t1 = 0.96f; L.time.grow = 0.10f; L.time.breakAt = 0.45f; L.time.redraw = 0.6f;
    }
    // tall rings sliding down the beam
    {
        FxsLayer& L = P.add(ENG_RING);
        L.ox = mx + 0.55f; L.z = -0.05f;
        L.shape.variant = 0; L.shape.count = 2; L.shape.len = 0.22f; L.shape.wid = 0.10f; L.shape.ecc = 3.2f;
        L.shape.jag = 1.0f; L.shape.var = 1.0f; L.shape.sub = 1.0f; L.shape.lobes = 3; L.shape.travel = 1.2f;
        fxsFlat(L.tone, 0x9AD8FF);
        L.edge.wobble = 0.005f;
        L.time.t0 = tF; L.time.t1 = 0.85f; L.time.redraw = 0.5f; L.time.driftX = 1.6f;
    }
    // wedges blown back off the muzzle
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.ox = mx; L.dir = 90.0f; L.z = -0.1f;
        L.shape.variant = 0; L.shape.count = 9; L.shape.len = 0.85f; L.shape.wid = 0.09f;
        L.shape.inner = 0.12f; L.shape.spread = 150.0f; L.shape.var = 0.85f; L.shape.travel = 0.5f;
        L.shape.asym = 0.5f;
        fxsFlat(L.tone, 0x9AD8FF);
        L.edge.wobble = 0.0f;
        L.time.t0 = tF; L.time.t1 = 0.7f; L.time.grow = 0.2f; L.time.redraw = 0.5f;
    }
    // muzzle flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.ox = mx; L.dir = 90.0f; L.z = -0.15f;
        L.shape.variant = 1; L.shape.len = 0.80f; L.shape.lobes = 7; L.shape.sub = 1.0f;
        L.shape.round = 0.05f; L.shape.asym = 0.8f;
        fxsTones2(L.tone, 0x9AD8FF, 0xFFFFFF, 0.4f); L.tone.depth = 0.06f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tF - 0.02f; L.time.t1 = tF + 0.30f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
    }
    // streaks racing along the beam
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.ox = mx; L.dir = 90.0f; L.emit = EM_LINE; L.emitW = 0.34f; L.z = -0.3f;
        fxsTones2(L.tone, 0x6FC8FF, 0xFFFFFF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.t0 = tF; L.time.t1 = 1.0f;
        L.outer.count = 30; L.outer.shape = PSH_STREAK; L.outer.size = 0.030f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 4.2f; L.outer.speedVar = 0.5f; L.outer.spread = 5.0f; L.outer.drag = 0.8f;
        L.outer.life = 0.45f; L.outer.stagger = 0.55f; L.outer.trail = 2.0f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.zSpread = 0.5f;
    }
}

/* --------------------------------------------------------- Shield Shell ---
 * A protective bubble.  SUSTAINED.  A bright rim, a see-through body with a
 * few lighter panels, torn holes, curved lines that give it volume, a hit
 * rippling on its surface and thin arcs crawling round the rim.
 * Reference: R1 cyan shell (flat cyan, torn black holes, lightning on it),
 * R2 bubble shield (rim + highlights + ripple).
 */
inline void fxsPreset_ShieldShell(FxsPreset& P) {
    P.dur = 14.0f; P.loop = true;
    P.look.glow = 0.7f; P.look.glowRadius = 0.12f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.03f;
    const float R = 0.98f;

    // pop: a ring thrown off as it comes up
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.2f;
        L.shape.variant = 0; L.shape.len = 1.6f; L.shape.wid = 0.08f; L.shape.jag = 0.5f; L.shape.var = 1.0f;
        L.shape.sub = 0.85f; L.shape.lobes = 4;
        fxsFlat(L.tone, 0x8FFFF0);
        L.time.t0 = 0.0f; L.time.t1 = 0.32f; L.time.redraw = 0.5f;
    }
    // the shell
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.shape.variant = 2; L.shape.len = R; L.shape.lobes = 14; L.shape.jag = 0.07f;
        fxsTones3(L.tone, 0xD8FFF8, 0x0E9AA0, 0x3FDDD0, 0.32f, 0.79f);
        L.tone.wDepth = 0.60f; L.tone.depth = 0.085f; L.tone.wCell = 0.25f; L.tone.cell = 0.50f;
        L.tone.chips = 1.0f; L.tone.chipSize = 1.2f; L.tone.hi = hex(0xFFFFFF);
        L.tone.opacity = 0.62f;
        L.edge.wobble = 0.008f; L.edge.wobbleFreq = 2.2f; L.edge.holes = 0.30f; L.edge.holeSize = 0.34f;
        L.time.loop = true; L.time.cycle = 1.2f; L.time.redraw = 0.35f; L.time.grow = 0.25f; L.time.breakAt = 0.8f;
        L.outer.count = 14; L.outer.shape = PSH_SHARD; L.outer.size = 0.045f; L.outer.speed = 0.35f;
        L.outer.startR = R; L.outer.gravity = -0.15f; L.outer.drag = 1.0f; L.outer.loop = true; L.outer.cycle = 1.2f;
        L.outer.tone = 0; L.outer.zSpread = 0.4f; L.outer.twinkle = 0.2f;
    }
    // volume lines: flat arcs across the ball
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = 0.12f; L.z = -0.05f;
        L.shape.variant = 1; L.shape.count = 2; L.shape.len = R * 0.93f; L.shape.wid = 0.030f; L.shape.ecc = 0.30f;
        L.shape.jag = 0.3f; L.shape.var = 1.0f; L.shape.sub = 1.0f; L.shape.lobes = 3; L.shape.spin = 0.4f;
        fxsFlat(L.tone, 0xB8FFF4); L.tone.opacity = 0.85f;
        L.edge.wobble = 0.005f;
        L.time.loop = true; L.time.cycle = 1.8f; L.time.redraw = 0.5f; L.time.grow = 0.25f; L.time.breakAt = 0.8f;
    }
    // the hit: ripples spreading on the surface, up and to the right
    {
        FxsLayer& L = P.add(ENG_RING);
        L.ox = 0.38f; L.oy = -0.34f; L.z = -0.1f;
        L.shape.variant = 0; L.shape.count = 1; L.shape.len = 0.50f; L.shape.wid = 0.07f; L.shape.ecc = 0.7f;
        L.shape.jag = 0.9f; L.shape.var = 1.0f; L.shape.sub = 1.0f; L.shape.lobes = 3;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.005f;
        L.time.loop = true; L.time.cycle = 0.75f; L.time.redraw = 0.5f; L.time.grow = 0.25f; L.time.breakAt = 0.8f;
    }
    // ... and the spiky mark at its centre
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.ox = 0.38f; L.oy = -0.34f; L.dir = 50.0f; L.z = -0.15f;
        L.shape.variant = 0; L.shape.count = 5; L.shape.len = 0.20f; L.shape.wid = 0.04f;
        L.shape.var = 0.9f; L.shape.travel = 0.6f; L.shape.asym = 1.0f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.75f; L.time.redraw = 0.6f; L.time.grow = 0.25f; L.time.breakAt = 0.8f;
    }
    // arcs crawling on the rim
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = R * 0.97f; L.z = -0.2f;
        L.shape.variant = 2; L.shape.count = 3; L.shape.len = 0.55f; L.shape.wid = 0.014f;
        L.shape.jag = 0.6f; L.shape.sub = 0.6f; L.shape.lobes = 6; L.shape.spread = 200.0f; L.shape.var = 0.8f;
        fxsFlat(L.tone, 0xF0FFFC);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.25f; L.time.breakAt = 0.8f;
    }
    // where it meets the floor
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = R * 0.96f; L.z = 0.1f;
        L.shape.variant = 1; L.shape.count = 1; L.shape.len = 0.62f; L.shape.wid = 0.045f; L.shape.ecc = 0.16f;
        L.shape.jag = 0.6f; L.shape.var = 1.0f; L.shape.sub = 0.9f; L.shape.lobes = 4; L.shape.spin = -0.3f;
        fxsFlat(L.tone, 0x8FFFF0);
        L.edge.wobble = 0.004f;
        L.time.loop = true; L.time.cycle = 1.4f; L.time.redraw = 0.6f; L.time.grow = 0.25f; L.time.breakAt = 0.8f;
    }
}

/* --------------------------------------------------------- Portal Swirl ---
 * A turning hole.  SUSTAINED.  Spiral arms thrown round a dark void with a
 * bright torn rim; streaks are pulled in, glints sit in the dark.
 * Reference: R2 purple portal (concentric swirl, bright rim, dark centre),
 * R1 magenta energy for the flat pink/violet arms.
 */
inline void fxsPreset_PortalSwirl(FxsPreset& P) {
    P.dur = 16.0f; P.loop = true;
    P.look.glow = 0.75f; P.look.glowRadius = 0.13f; P.look.bloom = 0.25f; P.look.bloomRadius = 0.03f;

    // opening flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 200.0f; L.z = 0.3f;
        L.shape.variant = 1; L.shape.len = 0.95f; L.shape.lobes = 8; L.shape.sub = 1.0f;
        L.shape.round = 0.05f; L.shape.asym = 0.6f;
        fxsTones2(L.tone, 0xFF8AF2, 0xFFFFFF, 0.4f); L.tone.depth = 0.06f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.22f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
    }
    // far arms: wide, dark
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.z = 0.3f;
        L.shape.variant = 3; L.shape.count = 4; L.shape.len = 1.30f; L.shape.wid = 0.26f;
        L.shape.turns = 0.85f; L.shape.taper = 0.55f; L.shape.round = 0.2f; L.shape.spread = 360.0f;
        L.shape.var = 0.6f; L.shape.travel = 0.85f; L.shape.ecc = 0.92f; L.shape.sub = 0.3f;
        fxsFlat(L.tone, 0x4A1AB8);
        L.edge.wobble = 0.010f;
        L.time.loop = true; L.time.cycle = 1.7f; L.time.redraw = 0.25f; L.time.grow = 0.45f; L.time.breakAt = 0.5f;
    }
    // main arms
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.z = 0.1f;
        L.shape.variant = 3; L.shape.count = 3; L.shape.len = 1.10f; L.shape.wid = 0.20f;
        L.shape.turns = 1.05f; L.shape.taper = 0.6f; L.shape.round = 0.2f; L.shape.spread = 360.0f;
        L.shape.var = 0.6f; L.shape.travel = 0.85f; L.shape.ecc = 0.92f; L.shape.sub = 0.5f; L.shape.jag = 0.3f;
        fxsTones3(L.tone, 0x9A2CF0, 0xF05CF0, 0xFFE0FF, 0.40f, 0.88f); L.tone.depth = 0.05f;
        L.tone.chips = 0.5f; L.tone.hi = hex(0xFFFFFF);
        L.edge.wobble = 0.010f;
        L.time.loop = true; L.time.cycle = 1.25f; L.time.redraw = 0.25f; L.time.grow = 0.45f; L.time.breakAt = 0.5f;
    }
    // streaks pulled in
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = 0.2f;
        fxsTones2(L.tone, 0xD070FF, 0xFFE0FF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.outer.count = 22; L.outer.shape = PSH_STREAK; L.outer.size = 0.024f; L.outer.sizeVar = 0.6f;
        L.outer.speed = -1.1f; L.outer.speedVar = 0.4f; L.outer.startR = 0.5f; L.outer.drag = 0.0f;
        L.outer.loop = true; L.outer.cycle = 0.8f; L.outer.tone = 0; L.outer.core = 4; L.outer.trail = 1.5f;
        L.outer.zSpread = 0.5f;
    }
    // the void: bright torn rim, dark inside, darker patches
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.z = -0.05f;
        L.shape.variant = 2; L.shape.len = 0.56f; L.shape.lobes = 9; L.shape.jag = 0.22f; L.shape.ecc = 0.92f;
        L.shape.spin = 0.5f;
        fxsTones3(L.tone, 0xFFB0F8, 0x3A0E7A, 0x16062E, 0.30f, 0.72f);
        L.tone.wDepth = 0.60f; L.tone.depth = 0.05f; L.tone.wCell = 0.25f; L.tone.cell = 0.16f;
        L.edge.wobble = 0.014f; L.edge.wobbleFreq = 3.0f;
        L.time.loop = true; L.time.cycle = 0.9f; L.time.redraw = 0.5f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
        L.inner.count = 9; L.inner.shape = PSH_STAR; L.inner.size = 0.09f; L.inner.speed = 0.3f;
        L.inner.loop = true; L.inner.cycle = 1.2f; L.inner.tone = 0; L.inner.twinkle = 0.4f;
    }
    // a tight inner swirl on the void's lip
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.z = -0.1f;
        L.shape.variant = 3; L.shape.count = 2; L.shape.len = 0.50f; L.shape.wid = 0.06f;
        L.shape.turns = 1.3f; L.shape.taper = 0.75f; L.shape.round = 0.2f; L.shape.spread = 360.0f;
        L.shape.var = 0.5f; L.shape.travel = 0.9f; L.shape.ecc = 0.92f;
        fxsFlat(L.tone, 0xFFD6FF);
        L.edge.wobble = 0.006f;
        L.time.loop = true; L.time.cycle = 0.9f; L.time.redraw = 0.3f; L.time.grow = 0.5f; L.time.breakAt = 0.5f;
    }
}

/* --------------------------------------------------------- Spirit Wisps ---
 * Pale wisps rising and curling away.  SUSTAINED.  Each is one soft S-stroke
 * with a needle tail; round-headed tailed drops climb between them.
 * Construction: curving trail ribbons from a line + droplet particles.
 */
inline void fxsPreset_SpiritWisps(FxsPreset& P) {
    P.dur = 16.0f; P.loop = true;
    P.look.glow = 0.8f; P.look.glowRadius = 0.13f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.03f;
    const float gy = 0.85f;

    // far wisps
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.95f; L.z = 0.35f;
        L.shape.variant = 2; L.shape.count = 5; L.shape.len = 1.7f; L.shape.wid = 0.07f;
        L.shape.taper = 0.7f; L.shape.round = 0.2f; L.shape.curl = -0.7f; L.shape.curlFreq = 1.3f;
        L.shape.spread = 30.0f; L.shape.var = 0.7f; L.shape.travel = 0.95f;
        fxsFlat(L.tone, 0x1F8F9A);
        L.edge.wobble = 0.010f;
        L.time.loop = true; L.time.cycle = 2.0f; L.time.redraw = 0.25f; L.time.grow = 0.6f; L.time.breakAt = 0.45f;
    }
    // near wisps
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.70f;
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 1.9f; L.shape.wid = 0.15f;
        L.shape.taper = 0.65f; L.shape.round = 0.2f; L.shape.curl = 0.8f; L.shape.curlFreq = 1.1f;
        L.shape.spread = 34.0f; L.shape.var = 0.7f; L.shape.travel = 0.95f; L.shape.sub = 0.3f;
        fxsTones3(L.tone, 0x2FD0B0, 0xA8FFE8, 0xFFFFFF, 0.42f, 0.90f); L.tone.depth = 0.04f;
        L.edge.wobble = 0.010f;
        L.time.loop = true; L.time.cycle = 1.6f; L.time.redraw = 0.25f; L.time.grow = 0.6f; L.time.breakAt = 0.45f;
    }
    // tailed drops climbing
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.8f; L.z = -0.2f;
        fxsFlat(L.tone, 0x8FFFE0); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.outer.count = 4; L.outer.shape = PSH_DROPLET; L.outer.size = 0.10f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 1.9f; L.outer.speedVar = 0.4f; L.outer.spread = 26.0f; L.outer.drag = 1.2f;
        L.outer.loop = true; L.outer.cycle = 1.5f; L.outer.tone = 0; L.outer.core = 4; L.outer.trail = 1.5f;
        L.outer.zSpread = 0.4f;
    }
    // motes
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = gy - 0.5f; L.emit = EM_DISC; L.emitW = 0.95f; L.z = 0.15f;
        fxsFlat(L.tone, 0xC8FFF0); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
        L.outer.count = 18; L.outer.shape = PSH_DOT; L.outer.size = 0.035f; L.outer.speed = 0.12f;
        L.outer.gravity = -0.55f; L.outer.drag = 0.5f; L.outer.loop = true; L.outer.cycle = 1.4f;
        L.outer.tone = 0; L.outer.core = 4; L.outer.twinkle = 0.35f; L.outer.zSpread = 0.6f;
    }
}

/* ---------------------------------------------------------- Shell Crack ---
 * A shield taking the hit that breaks it.
 * Reference: R1 shell with torn holes; R4 for flash -> pieces order.
 * Life: the shell is up -> impact flash, cracks run out from the hit and
 * STAY (they are not redrawn) -> second, bigger flash -> the shell is eaten
 * into pieces while angular chunks tumble away and fall, a broken ring
 * leaves, chips trail.
 */
inline void fxsPreset_ShellCrack(FxsPreset& P) {
    P.dur = 26.0f;
    P.look.glow = 0.7f; P.look.glowRadius = 0.12f; P.look.bloom = 0.2f; P.look.bloomRadius = 0.03f;
    const float R = 0.95f, hx = 0.14f, hy = -0.12f, tH = 0.10f, tX = 0.44f;

    // the shell
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.z = 0.05f;
        L.shape.variant = 0; L.shape.len = R; L.shape.lobes = 14; L.shape.jag = 0.07f;
        fxsTones3(L.tone, 0xE4EEFF, 0x3558D0, 0x6A90F4, 0.32f, 0.79f);
        L.tone.wDepth = 0.60f; L.tone.depth = 0.085f; L.tone.wCell = 0.25f; L.tone.cell = 0.50f;
        L.tone.chips = 1.0f; L.tone.chipSize = 1.2f; L.tone.hi = hex(0xFFFFFF);
        L.tone.opacity = 0.78f;
        L.edge.wobble = 0.006f; L.edge.wobbleFreq = 2.2f; L.edge.erode = 1.0f; L.edge.holeSize = 0.26f;
        L.edge.holes = 0.22f;
        L.time.t0 = 0.0f; L.time.t1 = 0.74f; L.time.grow = 0.06f; L.time.breakAt = 0.56f; L.time.redraw = 0.3f;
        L.time.expand = 0.2f;
    }
    // cracks: run out from the hit, then hold still
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.ox = hx; L.oy = hy; L.emit = EM_RING; L.emitW = 0.02f; L.z = 0.0f;
        L.shape.variant = 0; L.shape.count = 6; L.shape.len = 0.80f; L.shape.wid = 0.024f;
        L.shape.jag = 0.7f; L.shape.sub = 1.0f; L.shape.lobes = 7; L.shape.spread = 50.0f;
        L.shape.var = 0.8f; L.shape.taper = 0.5f; L.shape.curl = 0.0f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = tH; L.time.t1 = 0.60f; L.time.grow = 0.45f; L.time.breakAt = 0.85f; L.time.redraw = 0.0f;
    }
    // the shell straining: arcs crawl on the rim between the hit and the break
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = R * 0.97f; L.z = -0.05f;
        L.shape.variant = 2; L.shape.count = 5; L.shape.len = 0.50f; L.shape.wid = 0.016f;
        L.shape.jag = 0.6f; L.shape.sub = 0.7f; L.shape.lobes = 6; L.shape.spread = 190.0f; L.shape.var = 0.8f;
        fxsFlat(L.tone, 0xE4EEFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = tH; L.time.t1 = tX + 0.06f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.8f;
    }
    // broken ring leaving at the break
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.2f;
        L.shape.variant = 0; L.shape.len = 1.8f; L.shape.wid = 0.10f; L.shape.jag = 0.9f; L.shape.var = 1.0f;
        L.shape.sub = 1.0f; L.shape.lobes = 5; L.shape.ecc = 0.9f;
        fxsFlat(L.tone, 0x9AB8FF);
        L.edge.wobble = 0.006f;
        L.time.t0 = tX; L.time.t1 = 0.9f; L.time.redraw = 0.5f;
    }
    // far chunks
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.z = 0.3f; L.emit = EM_DISC; L.emitW = 0.5f;
        L.shape.count = 12; L.shape.len = 1.3f; L.shape.wid = 0.09f; L.shape.var = 0.7f; L.shape.ecc = 0.6f;
        L.shape.spread = 360.0f; L.shape.gravity = 0.5f; L.shape.spin = 0.8f;
        fxsFlat(L.tone, 0x2A46B0);
        L.edge.wobble = 0.0f;
        L.time.t0 = tX; L.time.t1 = 1.0f;
    }
    // near chunks: two tones, a pale edge
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.z = -0.25f; L.emit = EM_DISC; L.emitW = 0.6f;
        L.shape.count = 9; L.shape.len = 1.55f; L.shape.wid = 0.27f; L.shape.var = 0.75f; L.shape.ecc = 0.7f;
        L.shape.spread = 360.0f; L.shape.gravity = 0.75f; L.shape.spin = 0.6f;
        fxsTones2(L.tone, 0xE4EEFF, 0x4A70E0, 0.5f); L.tone.depth = 0.014f; L.tone.opacity = 0.9f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tX; L.time.t1 = 1.0f;
        L.outer.count = 30; L.outer.shape = PSH_SHARD; L.outer.size = 0.045f; L.outer.speed = 1.9f;
        L.outer.gravity = 0.6f; L.outer.drag = 2.4f; L.outer.life = 0.8f; L.outer.stagger = 0.1f;
        L.outer.startR = 0.4f; L.outer.tone = 0; L.outer.zSpread = 0.6f;
    }
    // the hit
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.ox = hx; L.oy = hy; L.dir = 40.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 0.40f; L.shape.lobes = 8; L.shape.sub = 1.0f;
        L.shape.round = 0.0f; L.shape.asym = 1.0f; L.shape.ecc = 0.75f;
        fxsTones2(L.tone, 0xBFD4FF, 0xFFFFFF, 0.4f); L.tone.depth = 0.035f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tH - 0.02f; L.time.t1 = tH + 0.24f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
        L.outer.count = 14; L.outer.shape = PSH_STREAK; L.outer.size = 0.024f; L.outer.speed = 0.9f;
        L.outer.spread = 200.0f; L.outer.gravity = 0.3f; L.outer.drag = 2.4f; L.outer.life = 1.0f;
        L.outer.stagger = 0.1f; L.outer.tone = 0; L.outer.core = 1; L.outer.zSpread = 0.3f;
    }
    // the break
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 60.0f; L.z = -0.15f;
        L.shape.variant = 1; L.shape.len = 1.15f; L.shape.lobes = 9; L.shape.sub = 1.0f;
        L.shape.round = 0.05f; L.shape.asym = 0.5f;
        fxsTones2(L.tone, 0xBFD4FF, 0xFFFFFF, 0.4f); L.tone.depth = 0.08f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tX - 0.02f; L.time.t1 = tX + 0.20f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
    }
}

/* The ten slots.  Slot order is the popup order and is shipped. */
static const FxsPresetEntry kFxsFamily_Magic[10] = {
    { "Energy Orb",          fxsPreset_EnergyOrb },
    { "Charge Up",           fxsPreset_ChargeUp },
    { "Power Aura",          fxsPreset_PowerAura },
    { "Magic Circle Burst",  fxsPreset_MagicCircleBurst },
    { "Rune Sparks",         fxsPreset_RuneSparks },
    { "Beam Blast",          fxsPreset_BeamBlast },
    { "Shield Shell",        fxsPreset_ShieldShell },
    { "Portal Swirl",        fxsPreset_PortalSwirl },
    { "Spirit Wisps",        fxsPreset_SpiritWisps },
    { "Shell Crack",         fxsPreset_ShellCrack },
};

} // namespace fxs
} // namespace ztfx
