/*
 * ZTFX_FXStudio2D_Presets_Slash.h -- family 5 of 8: SLASH AND SPEED.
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

/* ------------------------------------------------------- Crescent Slash ---
 * The R3 green slash: a crescent that draws on from one end in two drawings,
 * fat in the belly and needle-sharp at both ends, with thin spikes peeling
 * off behind it and wedges cut into its tail; pale streaks ride inside it.
 * Then the tail chases the head and it is gone in under half a second.
 */
inline void fxsPreset_CrescentSlash(FxsPreset& P) {
    P.dur = 12.0f;
    P.look.glow = 0.4f; P.look.glowRadius = 0.07f; P.look.bloom = 0.5f; P.look.bloomRadius = 0.025f;

    // echo: a thin dark arc just outside the main one, a drawing late
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 60.0f; L.z = 0.15f; L.ox = -0.04f; L.oy = 0.05f;
        L.shape.variant = 1; L.shape.len = 3.3f; L.shape.wid = 0.09f; L.shape.arc = 1.9f;
        L.shape.taper = 0.8f; L.shape.sub = 0.5f; L.shape.jag = 0.0f; L.shape.travel = 1.0f; L.shape.ecc = 0.80f;
        fxsFlat(L.tone, 0x0E8F2A);
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.08f; L.time.t1 = 1.0f; L.time.grow = 0.30f; L.time.breakAt = 0.40f; L.time.redraw = 0.4f;
    }
    // the slash
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 60.0f;
        L.shape.variant = 1; L.shape.len = 3.1f; L.shape.wid = 0.40f; L.shape.arc = 1.8f;
        L.shape.taper = 0.62f; L.shape.sub = 0.9f; L.shape.jag = 0.6f; L.shape.travel = 1.0f; L.shape.ecc = 0.70f;
        fxsTones3(L.tone, 0x12B832, 0x35F354, 0xDFFFD8, 0.50f, 0.97f);
        L.tone.wDepth = 0.5f; L.tone.wLight = 0.5f; L.tone.depth = 0.05f;
        L.tone.hi = hex(0xF2FFEC); L.tone.chips = 0.8f;
        L.edge.wobble = 0.007f; L.edge.wobbleFreq = 2.2f;
        L.time.grow = 0.26f; L.time.breakAt = 0.42f; L.time.redraw = 0.4f;
        L.outer.count = 12; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f; L.outer.speed = 0.9f;
        L.outer.spread = 80.0f; L.outer.drag = 2.0f; L.outer.life = 0.6f; L.outer.stagger = 0.3f;
        L.outer.startR = 0.5f; L.outer.tone = 1; L.outer.core = 4; L.outer.zSpread = 0.5f;
    }
}

/* --------------------------------------------------------- Double Slash ---
 * Two crossing cuts, the second a beat after the first, in a cold palette.
 */
inline void fxsPreset_DoubleSlash(FxsPreset& P) {
    P.dur = 16.0f;
    P.look.glow = 0.7f; P.look.glowRadius = 0.10f; P.look.bloom = 0.7f; P.look.bloomRadius = 0.03f;

    for (int k = 0; k < 2; ++k) {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = k ? 232.0f : 128.0f;
        L.ox = k ? 0.06f : -0.06f; L.z = k ? -0.12f : 0.12f;
        L.shape.variant = 1; L.shape.len = k ? 2.5f : 2.2f; L.shape.wid = k ? 0.34f : 0.30f;
        L.shape.arc = k ? 1.5f : 1.9f; L.shape.taper = 0.6f; L.shape.sub = 0.8f; L.shape.jag = 0.5f;
        L.shape.travel = 1.0f; L.shape.ecc = 0.6f;
        fxsTones3(L.tone, 0x2A7BFF, 0x7FD6FF, 0xFFFFFF, 0.40f, 0.85f);
        L.tone.wDepth = 0.5f; L.tone.wLight = 0.5f; L.tone.depth = 0.05f; L.tone.chips = 0.7f;
        L.edge.wobble = 0.006f;
        L.time.t0 = k ? 0.26f : 0.0f; L.time.t1 = k ? 1.0f : 0.72f;
        L.time.grow = 0.28f; L.time.breakAt = 0.42f; L.time.redraw = 0.4f;
        L.outer.count = 9; L.outer.shape = PSH_STREAK; L.outer.size = 0.02f; L.outer.speed = 0.9f;
        L.outer.spread = 70.0f; L.outer.drag = 2.0f; L.outer.life = 0.6f; L.outer.stagger = 0.3f;
        L.outer.startR = 0.4f; L.outer.tone = 1; L.outer.core = 4; L.outer.zSpread = 0.4f;
    }
    // the crossing point flashes
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.shape.variant = 1; L.shape.len = 0.34f; L.shape.lobes = 5; L.shape.sub = 1.0f; L.shape.round = 0.1f;
        fxsTones2(L.tone, 0xBFE9FF, 0xFFFFFF, 0.4f); L.tone.depth = 0.03f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.28f; L.time.t1 = 0.62f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
    }
}

/* ---------------------------------------------------------- Sword Trail ---
 * Not a cut but the smear a blade leaves: a long shallow arc whose outer rim
 * is a thin hard line of light (the edge) with a wide see-through wake
 * hanging inside it, a drawing late and full of holes, and a small glint
 * where the swing stops.
 */
inline void fxsPreset_SwordTrail(FxsPreset& P) {
    P.dur = 14.0f;
    P.look.glow = 0.5f; P.look.glowRadius = 0.08f; P.look.bloom = 0.25f; P.look.bloomRadius = 0.02f;

    // translucent wake, sitting just inside the edge (layer 0: the palette)
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 320.0f; L.z = 0.15f; L.ox = 0.14f; L.oy = 0.17f;
        L.shape.variant = 1; L.shape.len = 3.3f; L.shape.wid = 0.52f; L.shape.arc = 1.5f; L.shape.ecc = 0.9f;
        L.shape.taper = 0.5f; L.shape.round = 0.3f; L.shape.sub = 0.4f; L.shape.jag = 0.9f; L.shape.travel = 1.0f;
        fxsTones3(L.tone, 0x3C6CFF, 0x79AEFF, 0xD6ECFF, 0.45f, 0.93f);
        L.tone.wDepth = 0.15f; L.tone.wLight = 0.85f; L.tone.depth = 0.05f; L.tone.opacity = 0.6f;
        L.edge.wobble = 0.010f; L.edge.wobbleFreq = 2.0f; L.edge.holes = 0.22f; L.edge.holeSize = 0.24f;
        L.time.t0 = 0.05f; L.time.t1 = 1.0f; L.time.grow = 0.28f; L.time.breakAt = 0.32f; L.time.redraw = 0.4f;
    }
    // the edge
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 320.0f;
        L.shape.variant = 1; L.shape.len = 3.5f; L.shape.wid = 0.12f; L.shape.arc = 1.5f; L.shape.ecc = 0.9f;
        L.shape.taper = 0.75f; L.shape.round = 0.2f; L.shape.sub = 0.3f; L.shape.jag = 0.0f; L.shape.travel = 1.0f;
        fxsTones2(L.tone, 0xA9D2FF, 0xFFFFFF, 0.4f); L.tone.depth = 0.02f;
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.0f; L.time.t1 = 0.85f; L.time.grow = 0.28f; L.time.breakAt = 0.42f; L.time.redraw = 0.3f;
        L.outer.count = 9; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f; L.outer.speed = 0.8f;
        L.outer.spread = 70.0f; L.outer.drag = 2.0f; L.outer.life = 0.6f; L.outer.stagger = 0.3f;
        L.outer.startR = 0.5f; L.outer.tone = 0; L.outer.core = 4; L.outer.zSpread = 0.5f;
    }
    // glint where the swing stops
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 50.0f; L.z = -0.15f; L.ox = 1.44f; L.oy = -0.50f;
        L.shape.variant = 1; L.shape.len = 0.36f; L.shape.lobes = 4; L.shape.sub = 1.0f; L.shape.round = 0.0f;
        L.shape.asym = 0.8f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.24f; L.time.t1 = 0.62f; L.time.grow = 0.2f; L.time.breakAt = 0.3f; L.time.redraw = 1.0f;
    }
}

/* ----------------------------------------------------------- Claw Marks ---
 * Four raking cuts side by side, each a beat after the last: straight-ish
 * strokes with a slight bow, unequal lengths, sharp both ends, split tails.
 * Dark red body, hot pale core, a few flecks torn out along the cuts.
 */
inline void fxsPreset_ClawMarks(FxsPreset& P) {
    P.dur = 13.0f;
    P.look.glow = 0.45f; P.look.glowRadius = 0.07f; P.look.bloom = 0.25f; P.look.bloomRadius = 0.02f;

    static const float offs[4] = { -0.50f, -0.14f, 0.20f, 0.52f };   // uneven spacing on purpose
    static const float lens[4] = { 1.75f, 2.35f, 2.15f, 1.45f };
    static const float wids[4] = { 0.15f, 0.22f, 0.19f, 0.12f };
    static const float angs[4] = { 205.0f, 211.0f, 214.0f, 221.0f };  // they splay slightly
    for (int k = 0; k < 4; ++k) {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = angs[k];
        // start points lie on a line across the stroke direction, upper right
        L.ox = 0.55f + offs[k] * 0.86f; L.oy = -0.95f + offs[k] * 0.52f + 0.12f * (float)(k & 1);
        L.z = -0.12f + 0.08f * (float)k;
        L.shape.variant = 0; L.shape.len = lens[k]; L.shape.wid = wids[k]; L.shape.curl = (k < 2) ? 0.22f : 0.14f;
        L.shape.taper = 0.75f; L.shape.round = 0.2f; L.shape.sub = 0.5f; L.shape.jag = 0.5f; L.shape.travel = 0.85f;
        fxsTones3(L.tone, 0xA3122A, 0xFF4A3C, 0xFFE9D2, 0.35f, 0.90f);
        L.tone.wDepth = 0.7f; L.tone.wLight = 0.3f; L.tone.depth = 0.035f;
        L.edge.wobble = 0.005f; L.edge.wobbleFreq = 2.5f;
        L.time.t0 = 0.05f * (float)k; L.time.t1 = 0.80f + 0.06f * (float)k;
        L.time.grow = 0.24f; L.time.breakAt = 0.50f; L.time.redraw = 0.35f;
        if (k == 1) {
            L.outer.count = 14; L.outer.shape = PSH_SHARD; L.outer.size = 0.045f; L.outer.speed = 1.0f;
            L.outer.spread = 70.0f; L.outer.gravity = 0.4f; L.outer.drag = 2.2f; L.outer.life = 0.7f;
            L.outer.stagger = 0.3f; L.outer.startR = 0.5f; L.outer.tone = 0; L.outer.zSpread = 0.5f;
        }
    }
}

/* --------------------------------------------------------- Dash Streaks ---
 * A body leaving fast to the right: a handful of long parallel streaks of
 * very unequal length snap out along the path, a fat one in the middle, a
 * kick of dust where the feet were and capsule sparks dragged along.
 */
inline void fxsPreset_DashStreaks(FxsPreset& P) {
    P.dur = 12.0f;
    P.look.glow = 0.4f; P.look.glowRadius = 0.07f; P.look.bloom = 0.2f; P.look.bloomRadius = 0.02f;

    // thin streaks
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 90.0f; L.z = 0.15f; L.ox = -1.5f; L.emit = EM_LINE; L.emitW = 0.42f;
        L.shape.variant = 0; L.shape.count = 9; L.shape.len = 3.0f; L.shape.wid = 0.045f; L.shape.curl = 0.0f;
        L.shape.taper = 0.6f; L.shape.round = 0.2f; L.shape.sub = 0.0f; L.shape.jag = 0.0f; L.shape.travel = 1.0f;
        L.shape.spread = 3.0f; L.shape.inner = 0.05f; L.shape.var = 0.95f;
        fxsTones2(L.tone, 0x8FD0FF, 0xFFFFFF, 0.5f); L.tone.depth = 0.008f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 1.0f; L.time.grow = 0.22f; L.time.breakAt = 0.35f; L.time.redraw = 0.2f;
    }
    // the fat middle streak
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 90.0f; L.ox = -1.4f; L.oy = 0.03f;
        L.shape.variant = 0; L.shape.len = 3.1f; L.shape.wid = 0.20f; L.shape.curl = 0.03f;
        L.shape.taper = 0.8f; L.shape.round = 0.2f; L.shape.sub = 0.6f; L.shape.jag = 0.6f; L.shape.travel = 1.0f;
        fxsTones3(L.tone, 0x3B8CFF, 0xA9DCFF, 0xFFFFFF, 0.35f, 0.75f);
        L.tone.wDepth = 0.8f; L.tone.wLight = 0.2f; L.tone.depth = 0.04f;
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.0f; L.time.t1 = 0.8f; L.time.grow = 0.20f; L.time.breakAt = 0.35f; L.time.redraw = 0.3f;
        L.outer.count = 12; L.outer.shape = PSH_STREAK; L.outer.size = 0.03f; L.outer.speed = 2.2f;
        L.outer.spread = 14.0f; L.outer.drag = 1.6f; L.outer.life = 0.6f; L.outer.stagger = 0.3f;
        L.outer.trail = 1.6f; L.outer.tone = 1; L.outer.core = 4; L.outer.zSpread = 0.5f;
    }
    // the kick of dust left behind
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.dir = 285.0f; L.z = -0.1f; L.ox = -1.35f; L.oy = 0.28f;
        L.shape.variant = 0; L.shape.count = 7; L.shape.len = 0.34f; L.shape.wid = 0.17f; L.shape.var = 0.7f;
        L.shape.sub = 0.7f; L.shape.jag = 0.3f; L.shape.spread = 150.0f; L.shape.asym = 0.6f; L.shape.rise = 0.12f;
        L.shape.ecc = 0.7f;
        fxsTones3(L.tone, 0x6C7896, 0xAEB9D2, 0xE9EEF8, 0.22f, 0.56f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 1.8f; L.tone.lineTone = 0;
        L.edge.wobble = 0.008f; L.edge.erode = 0.6f;
        L.time.t0 = 0.05f; L.time.t1 = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.5f; L.time.redraw = 0.3f;
        L.time.driftX = -0.25f;
    }
}

/* ---------------------------------------------------------- Speed Lines ---
 * Sustained focus lines: needles of unequal length and weight flicker in a
 * ring round an empty centre, re-drawn on every hold, in two depths.  Leave
 * it on for as long as the shot needs.
 */
inline void fxsPreset_SpeedLines(FxsPreset& P) {
    P.dur = 12.0f; P.loop = true;
    P.look.glow = 0.25f; P.look.glowRadius = 0.06f; P.look.bloom = 0.1f; P.look.bloomRadius = 0.02f;

    // far: many thin
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 25.0f; L.z = 0.35f;
        L.shape.variant = 3; L.shape.count = 46; L.shape.len = 1.5f; L.shape.wid = 0.022f; L.shape.inner = 1.25f;
        L.shape.var = 0.9f; L.shape.travel = 0.25f; L.shape.asym = 0.35f;
        fxsFlat(L.tone, 0xC9D6F2);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.42f; L.time.grow = 0.35f; L.time.breakAt = 0.8f; L.time.redraw = 1.0f;
    }
    // near: few fat
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 70.0f; L.z = -0.25f;
        L.shape.variant = 3; L.shape.count = 15; L.shape.len = 1.7f; L.shape.wid = 0.075f; L.shape.inner = 1.45f;
        L.shape.var = 0.9f; L.shape.travel = 0.3f; L.shape.asym = 0.6f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.33f; L.time.grow = 0.35f; L.time.breakAt = 0.8f; L.time.redraw = 1.0f;
    }
}

/* ---------------------------------------------------------- Wind Swoosh ---
 * Air, not steel: three soft pale trails that curve off the same way at
 * different times, round-ended and full of holes, a small curl that winds up
 * at the end of the gust, and leaves carried along.
 */
inline void fxsPreset_WindSwoosh(FxsPreset& P) {
    P.dur = 22.0f;
    P.look.glow = 0.3f; P.look.glowRadius = 0.08f; P.look.bloom = 0.1f; P.look.bloomRadius = 0.02f;

    // the gusts
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 78.0f; L.ox = -1.4f; L.oy = 0.45f; L.emit = EM_LINE; L.emitW = 0.42f;
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 3.0f; L.shape.wid = 0.21f; L.shape.curl = -0.5f;
        L.shape.curlFreq = 0.7f; L.shape.taper = 0.45f; L.shape.round = 0.9f; L.shape.sub = 0.3f; L.shape.jag = 0.3f;
        L.shape.travel = 1.0f; L.shape.spread = 22.0f; L.shape.var = 0.9f;
        fxsTones2(L.tone, 0x9FE3D4, 0xF1FFFA, 0.5f);
        L.tone.wDepth = 0.4f; L.tone.wLight = 0.6f; L.tone.depth = 0.03f; L.tone.opacity = 0.9f;
        L.edge.wobble = 0.012f; L.edge.wobbleFreq = 1.8f; L.edge.holes = 0.25f; L.edge.holeSize = 0.20f;
        L.time.t0 = 0.0f; L.time.t1 = 0.9f; L.time.grow = 0.45f; L.time.breakAt = 0.45f; L.time.redraw = 0.4f;
    }
    // the curl at the end of the gust
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 200.0f; L.z = -0.15f; L.ox = 0.95f; L.oy = -0.55f;
        L.shape.variant = 3; L.shape.len = 0.50f; L.shape.wid = 0.085f; L.shape.turns = 1.3f; L.shape.ecc = 0.85f;
        L.shape.taper = 0.6f; L.shape.round = 0.6f; L.shape.sub = 0.2f; L.shape.jag = 0.0f; L.shape.travel = 1.0f;
        fxsTones2(L.tone, 0x9FE3D4, 0xF1FFFA, 0.5f);
        L.tone.wDepth = 0.4f; L.tone.wLight = 0.6f; L.tone.depth = 0.02f;
        L.edge.wobble = 0.008f; L.edge.wobbleFreq = 2.0f;
        L.time.t0 = 0.28f; L.time.t1 = 1.0f; L.time.grow = 0.45f; L.time.breakAt = 0.5f; L.time.redraw = 0.4f;
    }
    // leaves on the wind
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 70.0f; L.z = -0.3f; L.ox = -1.2f; L.oy = 0.2f; L.emit = EM_LINE; L.emitW = 0.35f;
        fxsTones2(L.tone, 0x6FCF8A, 0xD8FFE0, 0.5f); L.tone.hi = hex(0xD8FFE0);
        L.time.t0 = 0.05f; L.time.t1 = 1.0f;
        L.outer.count = 11; L.outer.shape = PSH_PETAL; L.outer.size = 0.085f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 2.6f; L.outer.speedVar = 0.5f; L.outer.spread = 26.0f; L.outer.gravity = -0.35f;
        L.outer.drag = 1.2f; L.outer.life = 0.7f; L.outer.stagger = 0.3f; L.outer.spin = 1.2f;
        L.outer.tone = 0; L.outer.core = 4; L.outer.zSpread = 0.6f;
    }
}

/* ----------------------------------------------------------- Spin Slash ---
 * A full turn of the blade seen in perspective: one fat arc that runs most
 * of the way round a flattened circle, a second arc a beat later from the
 * other side closing the loop, and a thin speed ring thrown outward.
 */
inline void fxsPreset_SpinSlash(FxsPreset& P) {
    P.dur = 16.0f;
    P.look.glow = 0.5f; P.look.glowRadius = 0.09f; P.look.bloom = 0.25f; P.look.bloomRadius = 0.025f;

    // speed ring
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.2f;
        L.shape.count = 1; L.shape.len = 1.7f; L.shape.wid = 0.045f; L.shape.ecc = 0.36f; L.shape.jag = 0.3f;
        L.shape.sub = 0.85f; L.shape.lobes = 5; L.shape.var = 0.9f; L.shape.spin = 0.25f;
        fxsFlat(L.tone, 0x8E3BFF);
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.12f; L.time.t1 = 1.0f; L.time.redraw = 0.4f;
    }
    // far half: the arc behind the body
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 350.0f; L.z = 0.12f; L.oy = -0.36f;
        L.shape.variant = 1; L.shape.len = 3.4f; L.shape.wid = 0.20f; L.shape.arc = 3.3f; L.shape.ecc = 0.36f;
        L.shape.taper = 0.7f; L.shape.round = 0.2f; L.shape.sub = 0.6f; L.shape.jag = 0.3f; L.shape.travel = 1.0f;
        fxsTones2(L.tone, 0x7A2BE0, 0xC88BFF, 0.55f);
        L.tone.wDepth = 0.5f; L.tone.wLight = 0.5f; L.tone.depth = 0.04f;
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.0f; L.time.t1 = 0.70f; L.time.grow = 0.34f; L.time.breakAt = 0.40f; L.time.redraw = 0.4f;
    }
    // near half: the hero arc in front, a beat later
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 172.0f; L.z = -0.12f; L.oy = 0.40f;
        L.shape.variant = 1; L.shape.len = 3.9f; L.shape.wid = 0.42f; L.shape.arc = 3.5f; L.shape.ecc = 0.36f;
        L.shape.taper = 0.62f; L.shape.round = 0.2f; L.shape.sub = 0.9f; L.shape.jag = 0.6f; L.shape.travel = 1.0f;
        fxsTones3(L.tone, 0x9A35FF, 0xE07BFF, 0xFFF0FF, 0.45f, 0.92f);
        L.tone.wDepth = 0.5f; L.tone.wLight = 0.5f; L.tone.depth = 0.05f;
        L.tone.hi = hex(0xFFF6FF); L.tone.chips = 0.8f;
        L.edge.wobble = 0.007f; L.edge.wobbleFreq = 2.2f;
        L.time.t0 = 0.16f; L.time.t1 = 1.0f; L.time.grow = 0.30f; L.time.breakAt = 0.42f; L.time.redraw = 0.4f;
        L.outer.count = 14; L.outer.shape = PSH_STREAK; L.outer.size = 0.024f; L.outer.speed = 1.1f;
        L.outer.spread = 200.0f; L.outer.drag = 2.0f; L.outer.life = 0.6f; L.outer.stagger = 0.3f;
        L.outer.startR = 0.9f; L.outer.tone = 1; L.outer.core = 4; L.outer.zSpread = 0.5f;
    }
}

/* ---------------------------------------------------------- Thrust Cone ---
 * A straight stab, authored pointing up (turn it with Rotation).  A lance
 * of light with a white core, a narrow cone of wedges flaring off its tip,
 * and two flat shock rings left along the shaft as it punches through.
 */
inline void fxsPreset_ThrustCone(FxsPreset& P) {
    P.dur = 12.0f;
    P.look.glow = 0.55f; P.look.glowRadius = 0.09f; P.look.bloom = 0.25f; P.look.bloomRadius = 0.025f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.02f; P.look.distRadius = 0.8f;

    // shock rings round the shaft
    for (int k = 0; k < 2; ++k) {
        FxsLayer& L = P.add(ENG_RING);
        L.z = k ? 0.1f : 0.2f; L.oy = k ? -0.05f : 0.55f;
        L.shape.count = 1; L.shape.len = k ? 0.85f : 0.55f; L.shape.wid = k ? 0.075f : 0.05f; L.shape.ecc = 0.26f;
        L.shape.jag = 0.4f; L.shape.sub = 0.7f; L.shape.lobes = 4; L.shape.var = 0.9f;
        fxsTones2(L.tone, 0xFFB648, 0xFFF7DE, 0.5f); L.tone.depth = 0.015f;
        L.edge.wobble = 0.004f;
        L.time.t0 = k ? 0.14f : 0.04f; L.time.t1 = k ? 1.0f : 0.8f; L.time.redraw = 0.5f;
    }
    // the cone of spikes thrown forward past the tip
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 0.0f; L.oy = 0.9f;
        L.shape.variant = 0; L.shape.count = 7; L.shape.len = 1.7f; L.shape.wid = 0.10f; L.shape.inner = 0.5f;
        L.shape.spread = 38.0f; L.shape.var = 0.85f; L.shape.travel = 0.4f; L.shape.asym = 0.0f;
        fxsTones2(L.tone, 0xFF9A2E, 0xFFE9A6, 0.5f); L.tone.wDepth = 0.0f; L.tone.wAlong = 1.0f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.06f; L.time.t1 = 0.85f; L.time.grow = 0.2f; L.time.redraw = 0.5f;
    }
    // the lance
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 0.0f; L.z = -0.1f; L.oy = 1.25f;
        L.shape.variant = 0; L.shape.len = 3.0f; L.shape.wid = 0.34f; L.shape.curl = 0.0f;
        L.shape.taper = 0.85f; L.shape.round = 0.2f; L.shape.sub = 0.7f; L.shape.jag = 0.7f; L.shape.travel = 1.0f;
        fxsTones3(L.tone, 0xFF9A2E, 0xFFDB6E, 0xFFFFFF, 0.30f, 0.72f);
        L.tone.depth = 0.06f;
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.0f; L.time.t1 = 0.75f; L.time.grow = 0.18f; L.time.breakAt = 0.30f; L.time.redraw = 0.3f;
        L.outer.count = 9; L.outer.shape = PSH_STREAK; L.outer.size = 0.034f; L.outer.speed = 2.6f;
        L.outer.spread = 44.0f; L.outer.drag = 1.8f; L.outer.life = 0.6f; L.outer.stagger = 0.2f;
        L.outer.startR = 0.9f; L.outer.trail = 0.8f; L.outer.tone = 1; L.outer.core = 4; L.outer.zSpread = 0.5f;
    }
}

/* --------------------------------------------------- Afterimage Ribbons ---
 * One swing and the three ghosts it leaves: the same crescent repeated
 * behind itself, each copy later, thinner, flatter in tone, more see-through
 * and shifted toward violet, each wiping off in turn.
 */
inline void fxsPreset_AfterimageRibbons(FxsPreset& P) {
    P.dur = 20.0f;
    P.look.glow = 0.45f; P.look.glowRadius = 0.08f; P.look.bloom = 0.2f; P.look.bloomRadius = 0.02f;

    static const uint32_t gcol[3] = { 0x58B6FF, 0x7C8CFF, 0xB07CFF };
    for (int k = 2; k >= 0; --k) {   // farthest ghost first
        const float g = (float)(k + 1);
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 300.0f - 7.0f * g; L.z = 0.14f * g;
        L.ox = 0.27f * g; L.oy = 0.17f * g;
        L.shape.variant = 1; L.shape.len = 2.9f - 0.12f * g; L.shape.wid = 0.30f - 0.05f * g;
        L.shape.arc = 2.0f; L.shape.ecc = 0.75f;
        L.shape.taper = 0.7f; L.shape.round = 0.2f; L.shape.sub = 0.3f; L.shape.jag = 0.2f; L.shape.travel = 1.0f;
        fxsFlat(L.tone, gcol[k]);
        L.tone.opacity = 0.95f - 0.17f * g;
        L.edge.wobble = 0.008f; L.edge.wobbleFreq = 2.0f; L.edge.holes = 0.10f * g; L.edge.holeSize = 0.2f;
        L.time.t0 = 0.11f * g; L.time.t1 = std::min(1.0f, 0.62f + 0.13f * g);
        L.time.grow = 0.30f; L.time.breakAt = 0.45f; L.time.redraw = 0.4f;
    }
    // the swing itself
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.dir = 300.0f;
        L.shape.variant = 1; L.shape.len = 2.9f; L.shape.wid = 0.34f; L.shape.arc = 2.0f; L.shape.ecc = 0.75f;
        L.shape.taper = 0.64f; L.shape.round = 0.2f; L.shape.sub = 0.8f; L.shape.jag = 0.5f; L.shape.travel = 1.0f;
        fxsTones3(L.tone, 0x2FB9FF, 0x9BE8FF, 0xFFFFFF, 0.42f, 0.90f);
        L.tone.wDepth = 0.5f; L.tone.wLight = 0.5f; L.tone.depth = 0.05f; L.tone.chips = 0.6f;
        L.edge.wobble = 0.006f;
        L.time.t0 = 0.0f; L.time.t1 = 0.62f; L.time.grow = 0.28f; L.time.breakAt = 0.42f; L.time.redraw = 0.4f;
    }
}

/* The ten slots.  Slot order is the popup order and is shipped. */
static const FxsPresetEntry kFxsFamily_Slash[10] = {
    { "Crescent Slash",      fxsPreset_CrescentSlash },
    { "Double Slash",        fxsPreset_DoubleSlash },
    { "Sword Trail",         fxsPreset_SwordTrail },
    { "Claw Marks",          fxsPreset_ClawMarks },
    { "Dash Streaks",        fxsPreset_DashStreaks },
    { "Speed Lines",         fxsPreset_SpeedLines },
    { "Wind Swoosh",         fxsPreset_WindSwoosh },
    { "Spin Slash",          fxsPreset_SpinSlash },
    { "Thrust Cone",         fxsPreset_ThrustCone },
    { "Afterimage Ribbons",  fxsPreset_AfterimageRibbons },
};

} // namespace fxs
} // namespace ztfx
