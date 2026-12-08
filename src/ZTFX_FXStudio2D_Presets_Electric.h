/*
 * ZTFX_FXStudio2D_Presets_Electric.h -- family 1 of 8: ELECTRIC.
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

/* ------------------------------------------------------------- Arc Bolt ---
 * An arc of electricity jumping between two points, left to right.
 * Reference: R1 blue arcs off the orb (wandering, thick-thin, loose side
 * tendrils), R3 yellow lightning passes.
 * Life: 2-drawing contact flash at both ends -> the arc is redrawn every hold
 * -> it thins and breaks into dashes -> sparks fall off the far end.
 * NOTE curl stays 0 on pinned arcs: the bow term lands on every other node
 * and turns the run into a sawtooth.
 */
inline void fxsPreset_ArcBolt(FxsPreset& P) {
    P.dur = 16.0f;
    P.look.glow = 0.8f; P.look.glowRadius = 0.11f; P.look.bloom = 0.45f; P.look.bloomRadius = 0.03f;

    // back arcs: thinner, darker, wandering wider, set back in depth
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.ox = -0.95f; L.dir = 90.0f; L.z = 0.25f;
        L.shape.variant = 1;                 // pinned at both ends
        L.shape.count = 2; L.shape.len = 1.9f; L.shape.wid = 0.013f;
        L.shape.jag = 1.0f; L.shape.sub = 0.7f; L.shape.lobes = 5; L.shape.var = 0.0f;
        L.shape.spread = 0.0f; L.shape.curl = 0.0f;
        fxsFlat(L.tone, 0x4B5BE8);
        L.edge.wobble = 0.0f;
        L.time.redraw = 1.0f; L.time.grow = 0.10f; L.time.breakAt = 0.55f;
    }
    // main arc: white core inside a pale blue edge; few, long runs
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.ox = -0.95f; L.dir = 90.0f;
        L.shape.variant = 1;
        L.shape.count = 1; L.shape.len = 1.9f; L.shape.wid = 0.036f;
        L.shape.jag = 0.9f; L.shape.sub = 1.0f; L.shape.lobes = 6; L.shape.var = 0.0f;
        L.shape.spread = 0.0f; L.shape.curl = 0.0f;
        fxsTones2(L.tone, 0x58B4FF, 0xFFFFFF, 0.5f);
        L.tone.depth = 0.011f;               // the white core starts 3 px in
        L.edge.wobble = 0.0f;
        L.time.redraw = 1.0f; L.time.grow = 0.10f; L.time.breakAt = 0.55f;
        // sparks thrown from the near contact
        L.outer.count = 16; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f;
        L.outer.speed = 0.7f; L.outer.spread = 360.0f; L.outer.gravity = 0.35f;
        L.outer.drag = 2.5f; L.outer.life = 0.6f; L.outer.stagger = 0.3f;
        L.outer.startR = 0.0f; L.outer.tone = 0; L.outer.core = 1; L.outer.zSpread = 0.3f;
    }
    // loose tendrils leaving each contact and dying in the air
    for (int e = 0; e < 2; ++e) {
        FxsLayer& L = P.add(ENG_BOLT);
        L.ox = e ? 0.95f : -0.95f; L.dir = e ? 300.0f : 55.0f; L.z = -0.12f;
        L.shape.variant = 0;
        L.shape.count = 2; L.shape.len = 0.62f; L.shape.wid = 0.014f;
        L.shape.jag = 0.5f; L.shape.sub = 0.6f; L.shape.lobes = 6; L.shape.var = 0.7f;
        L.shape.spread = 110.0f; L.shape.curl = 0.6f; L.shape.taper = 0.6f;
        fxsFlat(L.tone, 0xA8DCFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = e ? 0.06f : 0.0f; L.time.t1 = 0.8f;
        L.time.redraw = 1.0f; L.time.grow = 0.15f; L.time.breakAt = 0.45f;
    }
    // contact flashes: a small lopsided spiky burst at each end, 3 drawings long
    for (int e = 0; e < 2; ++e) {
        FxsLayer& L = P.add(ENG_BLOB);
        L.ox = e ? 0.95f : -0.95f;
        L.dir = e ? 250.0f : 60.0f;
        L.shape.variant = 1;                 // flash
        L.shape.len = e ? 0.36f : 0.26f; L.shape.lobes = e ? 7 : 6; L.shape.sub = 1.0f;
        L.shape.round = 0.0f; L.shape.asym = 1.0f; L.shape.ecc = 0.8f;
        fxsTones2(L.tone, 0x9AD8FF, 0xFFFFFF, 0.45f);
        L.tone.depth = 0.03f;
        L.edge.wobble = 0.0f;
        L.time.t0 = e ? 0.06f : 0.0f; L.time.t1 = e ? 0.62f : 0.5f;
        L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.35f;
    }
}

/* ---------------------------------------------------- Forked Lightning ---
 * A strike from above that forks on the way down and flashes where it lands.
 * Life: the trunk draws on top to bottom in 2 drawings -> ground flash and
 * debris sparks -> the bolt re-rolls each hold, thinning -> dashes -> gone.
 */
inline void fxsPreset_ForkedLightning(FxsPreset& P) {
    P.dur = 18.0f;
    P.look.glow = 1.0f; P.look.glowRadius = 0.13f; P.look.bloom = 0.9f; P.look.bloomRadius = 0.035f;

    // far forks: thin violet side branches behind the trunk
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.oy = -1.25f; L.dir = 180.0f; L.z = 0.3f;
        L.shape.count = 2; L.shape.len = 1.7f; L.shape.wid = 0.013f;
        L.shape.jag = 0.7f; L.shape.sub = 0.9f; L.shape.lobes = 8; L.shape.spread = 50.0f;
        L.shape.var = 0.5f;
        fxsFlat(L.tone, 0x7A5CF0);
        L.edge.wobble = 0.0f;
        L.time.redraw = 1.0f; L.time.grow = 0.16f; L.time.breakAt = 0.45f; L.time.t1 = 0.85f;
    }
    // trunk
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.oy = -1.25f; L.dir = 180.0f;
        L.shape.count = 1; L.shape.len = 2.35f; L.shape.wid = 0.040f;
        L.shape.jag = 0.62f; L.shape.sub = 1.0f; L.shape.lobes = 11; L.shape.spread = 6.0f;
        L.shape.var = 0.0f; L.shape.taper = 0.25f;
        fxsTones2(L.tone, 0xB9A4FF, 0xFFFFFF, 0.5f);
        L.tone.depth = 0.012f;
        L.edge.wobble = 0.0f;
        L.time.redraw = 1.0f; L.time.grow = 0.14f; L.time.breakAt = 0.5f;
    }
    // ground flash where it lands
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.oy = 1.0f; L.dir = 0.0f;
        L.shape.variant = 1; L.shape.len = 0.46f; L.shape.lobes = 7; L.shape.sub = 1.0f;
        L.shape.round = 0.1f; L.shape.asym = 0.7f; L.shape.ecc = 0.75f;
        fxsTones2(L.tone, 0xCDBEFF, 0xFFFFFF, 0.4f);
        L.tone.depth = 0.04f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.10f; L.time.t1 = 0.60f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
        L.outer.count = 22; L.outer.shape = PSH_STREAK; L.outer.size = 0.024f;
        L.outer.speed = 1.0f; L.outer.spread = 150.0f; L.outer.gravity = 0.45f; L.outer.drag = 2.2f;
        L.outer.life = 0.9f; L.outer.stagger = 0.1f; L.outer.tone = 0; L.outer.core = 1; L.outer.zSpread = 0.4f;
    }
}

/* ------------------------------------------------------ Chain Lightning ---
 * One discharge hopping across four points, each hop a beat later than the
 * last.  Reference: R1 cyan lightning (flat, thick-thin, tapered branches).
 * Life: hop 1 strikes -> node flash -> hop 2 -> hop 3; every hop is redrawn on
 * each hold, thins and breaks into dashes in the order it arrived.
 * Nodes: A(-1.50, 0.30) B(-0.55,-0.45) C(0.35, 0.35) D(1.40,-0.30).
 */
inline void fxsPreset_ChainLightning(FxsPreset& P) {
    P.dur = 20.0f;
    P.look.glow = 0.8f; P.look.glowRadius = 0.10f; P.look.bloom = 0.4f; P.look.bloomRadius = 0.03f;
    static const float nx[4] = { -1.50f, -0.55f, 0.35f, 1.40f };
    static const float ny[4] = {  0.30f, -0.45f, 0.35f, -0.30f };
    static const float hdir[3] = { 51.7f, 131.6f, 58.2f };
    static const float hlen[3] = { 1.21f, 1.204f, 1.235f };

    // a thin dark echo of the middle hop, behind
    {
        const int h = 1;
        FxsLayer& L = P.add(ENG_BOLT);
        L.ox = nx[h]; L.oy = ny[h]; L.dir = hdir[h]; L.z = 0.3f;
        L.shape.variant = 1; L.shape.count = 3; L.shape.len = hlen[h]; L.shape.wid = 0.011f;
        L.shape.jag = 1.0f; L.shape.sub = 0.8f; L.shape.lobes = 5; L.shape.var = 0.0f;
        L.shape.spread = 0.0f; L.shape.curl = 0.0f;
        fxsFlat(L.tone, 0x1C8F9E);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.12f; L.time.t1 = 0.9f; L.time.redraw = 1.0f; L.time.grow = 0.12f; L.time.breakAt = 0.5f;
    }
    // the three hops
    for (int h = 0; h < 3; ++h) {
        FxsLayer& L = P.add(ENG_BOLT);
        L.ox = nx[h]; L.oy = ny[h]; L.dir = hdir[h];
        L.shape.variant = 1; L.shape.count = 1; L.shape.len = hlen[h];
        L.shape.wid = 0.040f - 0.006f * (float)h;
        L.shape.jag = 1.15f; L.shape.sub = 1.0f; L.shape.lobes = 7; L.shape.var = 0.0f;
        L.shape.spread = 0.0f; L.shape.curl = 0.0f;
        fxsTones2(L.tone, 0x2FE6DC, 0xF4FFFF, 0.5f);
        L.tone.depth = 0.012f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.11f * (float)h; L.time.t1 = 0.74f + 0.13f * (float)h;
        L.time.redraw = 1.0f; L.time.grow = 0.14f; L.time.breakAt = 0.5f;
    }
    // node flashes: lopsided spiky hits where each hop lands, with sparks
    for (int n = 0; n < 4; ++n) {
        FxsLayer& L = P.add(ENG_BLOB);
        L.ox = nx[n]; L.oy = ny[n]; L.dir = 40.0f + 97.0f * (float)n; L.z = -0.1f;
        L.shape.variant = 1;
        L.shape.len = (n == 0) ? 0.20f : 0.24f + 0.04f * (float)n;
        L.shape.lobes = 6 + (n & 1); L.shape.sub = 1.0f; L.shape.round = 0.0f; L.shape.asym = 1.0f;
        L.shape.ecc = 0.85f;
        fxsTones2(L.tone, 0x7CF5EC, 0xFFFFFF, 0.42f);
        L.tone.depth = 0.03f;
        L.edge.wobble = 0.0f;
        const float t0 = (n == 0) ? 0.0f : 0.11f * (float)(n - 1) + 0.035f;
        L.time.t0 = t0; L.time.t1 = t0 + 0.40f;
        L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
        if (n > 0) {
            L.outer.count = 9; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f;
            L.outer.speed = 0.75f; L.outer.gravity = 0.3f; L.outer.drag = 2.4f;
            L.outer.life = 1.0f; L.outer.stagger = 0.15f; L.outer.tone = 0; L.outer.core = 1;
            L.outer.zSpread = 0.3f;
        }
    }
}

/* -------------------------------------------------------- Orb Discharge ---
 * A ball of lightning that swells, then lets go in every direction.
 * Reference: R1 blue orb with arcs leaving it for the frame edges.
 * Life: streaks gather and arcs crawl on a swelling orb (anticipation) ->
 * spiky flash -> long bolts thrown all round + a broken ring -> the orb is
 * eaten away, bolts thin to dashes, sparks trail.
 */
inline void fxsPreset_OrbDischarge(FxsPreset& P) {
    P.dur = 22.0f;
    P.look.glow = 0.8f; P.look.glowRadius = 0.12f; P.look.bloom = 0.35f; P.look.bloomRadius = 0.03f;
    const float tB = 0.27f;                      // the moment it lets go

    // gathering streaks (anticipation)
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = 0.2f;
        fxsTones2(L.tone, 0x4F8CFF, 0xD6ECFF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.t0 = 0.0f; L.time.t1 = tB + 0.02f;
        L.outer.count = 22; L.outer.shape = PSH_STREAK; L.outer.size = 0.024f;
        L.outer.speed = -1.0f; L.outer.speedVar = 0.5f; L.outer.startR = 0.2f; L.outer.drag = 0.0f;
        L.outer.life = 0.55f; L.outer.stagger = 0.6f; L.outer.trail = 1.5f;
        L.outer.tone = 0; L.outer.core = 4; L.outer.zSpread = 0.5f;
    }
    // far bolts: thin, dark, behind
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.z = 0.3f; L.emit = EM_RING; L.emitW = 0.16f;
        L.shape.count = 6; L.shape.len = 1.45f; L.shape.wid = 0.013f;
        L.shape.jag = 0.6f; L.shape.sub = 0.8f; L.shape.lobes = 8; L.shape.spread = 50.0f;
        L.shape.var = 0.8f; L.shape.curl = 0.5f; L.shape.taper = 0.5f;
        fxsFlat(L.tone, 0x3348D8);
        L.edge.wobble = 0.0f;
        L.time.t0 = tB; L.time.t1 = 0.92f; L.time.redraw = 1.0f; L.time.grow = 0.12f; L.time.breakAt = 0.4f;
    }
    // broken ring thrown off at the release
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.1f;
        L.shape.variant = 0; L.shape.count = 1; L.shape.len = 1.15f; L.shape.wid = 0.07f;
        L.shape.ecc = 0.92f; L.shape.jag = 0.6f; L.shape.var = 1.0f; L.shape.sub = 0.85f; L.shape.lobes = 4;
        fxsFlat(L.tone, 0x6FB6FF);
        L.edge.wobble = 0.006f;
        L.time.t0 = tB; L.time.t1 = 0.75f; L.time.redraw = 0.6f;
    }
    // main bolts: few, long, white core
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = 0.14f;
        L.shape.count = 4; L.shape.len = 1.9f; L.shape.wid = 0.036f;
        L.shape.jag = 0.48f; L.shape.sub = 1.0f; L.shape.lobes = 9; L.shape.spread = 85.0f;
        L.shape.var = 0.9f; L.shape.curl = 0.7f; L.shape.taper = 0.35f;
        fxsTones2(L.tone, 0x4FA0FF, 0xFFFFFF, 0.5f);
        L.tone.depth = 0.011f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tB; L.time.t1 = 1.0f; L.time.redraw = 1.0f; L.time.grow = 0.12f; L.time.breakAt = 0.42f;
        L.outer.count = 26; L.outer.shape = PSH_STREAK; L.outer.size = 0.024f;
        L.outer.speed = 1.7f; L.outer.gravity = 0.25f; L.outer.drag = 2.6f; L.outer.life = 0.7f;
        L.outer.stagger = 0.1f; L.outer.startR = 0.25f; L.outer.tone = 0; L.outer.core = 1;
        L.outer.zSpread = 0.5f;
    }
    // arcs crawling on the orb while it swells
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = 0.20f; L.z = -0.05f;
        L.shape.variant = 2; L.shape.count = 5; L.shape.len = 0.34f; L.shape.wid = 0.014f;
        L.shape.jag = 0.8f; L.shape.sub = 0.5f; L.shape.lobes = 5; L.shape.spread = 150.0f; L.shape.var = 0.7f;
        fxsFlat(L.tone, 0xD6ECFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.52f; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.7f;
    }
    // the orb: dark shell, hot patches, white centre; eaten away after release
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.z = -0.05f;
        L.shape.variant = 0; L.shape.len = 0.19f; L.shape.lobes = 9; L.shape.jag = 0.25f;
        fxsTones4(L.tone, 0x1E3FD0, 0x3F8CFF, 0x9AD8FF, 0xFFFFFF, 0.24f, 0.56f, 0.90f);
        L.tone.wDepth = 0.80f; L.tone.depth = 0.16f; L.tone.wCell = 0.30f; L.tone.cell = 0.10f;
        L.tone.heat0 = -0.1f; L.tone.heat1 = 0.25f;
        L.edge.wobble = 0.010f; L.edge.wobbleFreq = 3.5f; L.edge.erode = 0.9f; L.edge.holeSize = 0.10f;
        L.time.t0 = 0.0f; L.time.t1 = 0.62f; L.time.grow = 0.12f; L.time.expand = 1.0f;
        L.time.breakAt = 0.5f; L.time.redraw = 0.6f;
    }
    // the release flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 320.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 0.80f; L.shape.lobes = 7; L.shape.sub = 1.0f;
        L.shape.round = 0.05f; L.shape.asym = 0.6f;
        fxsTones2(L.tone, 0x9AD8FF, 0xFFFFFF, 0.40f);
        L.tone.depth = 0.05f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tB - 0.02f; L.time.t1 = tB + 0.30f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
    }
}

/* --------------------------------------------------------- Crackle Aura ---
 * Electricity crawling over a body.  SUSTAINED.  No mass at all: a broken
 * tall oval of dashes, arcs that crawl off it and are redrawn every hold,
 * short spikes that pop and vanish, and sparks.  Reference: R3 yellow
 * lightning passes; R1 arcs round the figure.
 */
inline void fxsPreset_CrackleAura(FxsPreset& P) {
    P.dur = 12.0f; P.loop = true;
    P.look.glow = 0.75f; P.look.glowRadius = 0.10f; P.look.bloom = 0.35f; P.look.bloomRadius = 0.03f;

    // the broken oval: flickering dashes that outline the body
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.2f;
        L.shape.variant = 1; L.shape.count = 2; L.shape.len = 0.62f; L.shape.wid = 0.030f;
        L.shape.ecc = 1.45f; L.shape.jag = 1.0f; L.shape.var = 1.0f; L.shape.sub = 1.0f; L.shape.lobes = 7;
        L.shape.spin = 0.2f;
        fxsFlat(L.tone, 0xE8901A);
        L.edge.wobble = 0.006f;
        L.time.loop = true; L.time.cycle = 0.6f; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // far crawl: thin amber arcs
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.z = 0.3f; L.emit = EM_RING; L.emitW = 0.50f;
        L.shape.variant = 2; L.shape.count = 6; L.shape.len = 0.62f; L.shape.wid = 0.012f;
        L.shape.jag = 0.7f; L.shape.sub = 0.6f; L.shape.lobes = 6; L.shape.spread = 170.0f; L.shape.var = 0.8f;
        fxsFlat(L.tone, 0xF0A020);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // spikes that pop off the outline
    {
        FxsLayer& L = P.add(ENG_TONGUE);
        L.emit = EM_RING; L.emitW = 0.60f; L.z = 0.1f;
        L.shape.variant = 1; L.shape.count = 8; L.shape.len = 0.42f; L.shape.wid = 0.030f;
        L.shape.taper = 0.9f; L.shape.spread = 50.0f; L.shape.var = 0.9f; L.shape.asym = 0.5f;
        fxsFlat(L.tone, 0xFFE45C);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.33f; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // near crawl: few, thick, white core
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = 0.56f; L.z = -0.15f;
        L.shape.variant = 2; L.shape.count = 3; L.shape.len = 0.95f; L.shape.wid = 0.030f;
        L.shape.jag = 0.55f; L.shape.sub = 0.9f; L.shape.lobes = 7; L.shape.spread = 150.0f; L.shape.var = 0.7f;
        L.shape.taper = 0.5f;
        fxsTones2(L.tone, 0xFFD21F, 0xFFFDF0, 0.5f); L.tone.depth = 0.010f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
        L.outer.count = 14; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f; L.outer.speed = 0.6f;
        L.outer.startR = 0.55f; L.outer.gravity = 0.2f; L.outer.drag = 2.0f;
        L.outer.loop = true; L.outer.cycle = 0.45f; L.outer.tone = 0; L.outer.core = 1;
        L.outer.zSpread = 0.4f; L.outer.twinkle = 0.3f;
    }
    // two more from closer in, so the roots never sit on an even cross
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = 0.42f; L.ox = 0.06f; L.z = -0.05f;
        L.shape.variant = 2; L.shape.count = 2; L.shape.len = 0.75f; L.shape.wid = 0.022f;
        L.shape.jag = 0.6f; L.shape.sub = 0.8f; L.shape.lobes = 6; L.shape.spread = 160.0f; L.shape.var = 0.8f;
        L.shape.taper = 0.5f;
        fxsTones2(L.tone, 0xFFD21F, 0xFFFDF0, 0.5f); L.tone.depth = 0.008f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // glints
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.emit = EM_DISC; L.emitW = 0.75f; L.z = -0.25f;
        fxsFlat(L.tone, 0xFFF2A8); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.3f; L.time.breakAt = 0.8f;
        L.outer.count = 9; L.outer.shape = PSH_STAR; L.outer.size = 0.10f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 0.06f; L.outer.loop = true; L.outer.cycle = 0.30f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.twinkle = 0.55f; L.outer.zSpread = 0.4f;
    }
}

/* ----------------------------------------------------------- Ground Zap ---
 * A discharge that hits the floor and runs along it both ways.
 * Reference: R1 lightning running along the street (wide, low, with short
 * kicks standing up off the surface).
 * Life: flat contact flash -> two runs shoot left and right along the ground
 * and are redrawn each hold -> short arcs kick up along the line -> a flat
 * ring spreads -> dashes, sparks hop and fall.
 */
inline void fxsPreset_GroundZap(FxsPreset& P) {
    P.dur = 18.0f;
    P.look.glow = 0.8f; P.look.glowRadius = 0.10f; P.look.bloom = 0.4f; P.look.bloomRadius = 0.03f;
    const float gy = 0.45f;                      // the floor line

    // flat ring on the floor
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = gy; L.z = 0.25f;
        L.shape.variant = 0; L.shape.len = 1.5f; L.shape.wid = 0.06f; L.shape.ecc = 0.20f;
        L.shape.jag = 0.6f; L.shape.var = 1.0f; L.shape.sub = 0.8f; L.shape.lobes = 4;
        fxsFlat(L.tone, 0x2B6CF0);
        L.edge.wobble = 0.005f;
        L.time.t0 = 0.05f; L.time.t1 = 0.8f; L.time.redraw = 0.5f;
    }
    // far runs: thin and dark, a little above the line (set back)
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.ox = -1.75f; L.oy = gy - 0.10f; L.dir = 90.0f; L.z = 0.3f;
        L.shape.variant = 1; L.shape.count = 2; L.shape.len = 3.5f; L.shape.wid = 0.012f;
        L.shape.jag = 0.42f; L.shape.sub = 0.5f; L.shape.lobes = 11; L.shape.var = 0.0f;
        L.shape.spread = 0.0f; L.shape.curl = 0.0f;
        fxsFlat(L.tone, 0x2B6CF0);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.04f; L.time.t1 = 0.85f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.45f;
    }
    // the two runs
    for (int s = 0; s < 2; ++s) {
        FxsLayer& L = P.add(ENG_BOLT);
        L.oy = gy; L.dir = s ? 268.0f : 93.0f;
        L.shape.variant = 0; L.shape.count = 2; L.shape.len = s ? 1.75f : 2.0f; L.shape.wid = 0.038f;
        L.shape.jag = 0.36f; L.shape.sub = 0.7f; L.shape.lobes = 9; L.shape.spread = 12.0f;
        L.shape.var = 0.5f; L.shape.curl = s ? -0.15f : 0.15f; L.shape.taper = 0.3f;
        fxsTones2(L.tone, 0x45C8FF, 0xFFFFFF, 0.5f); L.tone.depth = 0.011f;
        L.edge.wobble = 0.0f;
        L.time.redraw = 1.0f; L.time.grow = 0.16f; L.time.breakAt = 0.45f;
    }
    // kicks: short arcs standing up off the floor along the line
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 1.5f; L.z = -0.1f;
        L.shape.variant = 0; L.shape.count = 7; L.shape.len = 0.55f; L.shape.wid = 0.016f;
        L.shape.jag = 0.6f; L.shape.sub = 0.6f; L.shape.lobes = 5; L.shape.spread = 70.0f;
        L.shape.var = 0.95f; L.shape.taper = 0.6f;
        fxsFlat(L.tone, 0xBFEBFF);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.10f; L.time.t1 = 0.9f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.4f;
    }
    // contact flash, squashed onto the floor
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.oy = gy; L.dir = 0.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 0.62f; L.shape.lobes = 6; L.shape.sub = 1.0f;
        L.shape.round = 0.0f; L.shape.asym = 0.8f; L.shape.ecc = 0.5f;
        fxsTones2(L.tone, 0x8FDBFF, 0xFFFFFF, 0.42f); L.tone.depth = 0.035f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = 0.5f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
    }
    // sparks hopping up off the line and falling back
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = gy; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 1.3f; L.z = -0.2f;
        fxsTones2(L.tone, 0x45C8FF, 0xFFFFFF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.t0 = 0.04f; L.time.t1 = 1.0f;
        L.outer.count = 30; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f;
        L.outer.speed = 0.8f; L.outer.spread = 100.0f; L.outer.gravity = 0.7f; L.outer.drag = 1.6f;
        L.outer.life = 0.55f; L.outer.stagger = 0.4f; L.outer.tone = 0; L.outer.core = 4; L.outer.zSpread = 0.5f;
    }
}

/* -------------------------------------------------------- Static Sparks ---
 * Small static popping over an area.  SUSTAINED.  Nothing is big: tiny forked
 * arcs that jump to a new place every hold, four-point glints and short
 * streaks.  Construction: scatter of marks, no central shape.
 */
inline void fxsPreset_StaticSparks(FxsPreset& P) {
    P.dur = 10.0f; P.loop = true;
    P.look.glow = 0.7f; P.look.glowRadius = 0.08f; P.look.bloom = 0.35f; P.look.bloomRadius = 0.025f;

    // far arcs
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_DISC; L.emitW = 1.2f; L.z = 0.35f;
        L.shape.variant = 0; L.shape.count = 7; L.shape.len = 0.42f; L.shape.wid = 0.012f;
        L.shape.jag = 0.8f; L.shape.sub = 0.6f; L.shape.lobes = 5; L.shape.spread = 360.0f; L.shape.var = 0.9f;
        fxsFlat(L.tone, 0x5D7CFF);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // near arcs: white core, forked
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_DISC; L.emitW = 1.05f;
        L.shape.variant = 0; L.shape.count = 4; L.shape.len = 0.72f; L.shape.wid = 0.026f;
        L.shape.jag = 0.7f; L.shape.sub = 1.0f; L.shape.lobes = 6; L.shape.spread = 360.0f; L.shape.var = 0.9f;
        L.shape.taper = 0.5f;
        fxsTones2(L.tone, 0x9FC2FF, 0xFFFFFF, 0.5f); L.tone.depth = 0.008f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // glints
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.emit = EM_DISC; L.emitW = 1.1f; L.z = -0.2f;
        fxsFlat(L.tone, 0xEAF2FF); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.3f; L.time.breakAt = 0.8f;
        L.outer.count = 12; L.outer.shape = PSH_STAR; L.outer.size = 0.19f; L.outer.sizeVar = 0.8f;
        L.outer.speed = 0.05f; L.outer.loop = true; L.outer.cycle = 0.34f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.twinkle = 0.5f; L.outer.zSpread = 0.5f;
    }
    // short streaks spat from the pops
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.emit = EM_DISC; L.emitW = 1.1f; L.z = 0.1f;
        fxsTones2(L.tone, 0x7FA8FF, 0xFFFFFF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.time.grow = 0.3f; L.time.breakAt = 0.8f;
        L.outer.count = 22; L.outer.shape = PSH_STREAK; L.outer.size = 0.026f;
        L.outer.speed = 0.5f; L.outer.gravity = 0.12f; L.outer.drag = 2.5f;
        L.outer.loop = true; L.outer.cycle = 0.40f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.twinkle = 0.25f; L.outer.zSpread = 0.5f;
    }
}

/* ------------------------------------------------------ Plasma Tendrils ---
 * Soft curling tendrils lashing out of a hot core and being wiped back.
 * SUSTAINED.  Ribbons, not bolts: smooth S-curves with needle ends.
 * Reference: R1 magenta energy (flat pink/violet, curling tapered arms).
 */
inline void fxsPreset_PlasmaTendrils(FxsPreset& P) {
    P.dur = 14.0f; P.loop = true;
    P.look.glow = 0.75f; P.look.glowRadius = 0.12f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.03f;

    // far arms, curling the other way
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.z = 0.3f;
        L.shape.variant = 2; L.shape.count = 5; L.shape.len = 1.45f; L.shape.wid = 0.085f;
        L.shape.taper = 0.7f; L.shape.round = 0.2f; L.shape.curl = -1.1f; L.shape.curlFreq = 0.8f;
        L.shape.spread = 360.0f; L.shape.var = 0.8f; L.shape.travel = 0.9f; L.shape.sub = 0.2f;
        fxsFlat(L.tone, 0x6A1FD0);
        L.edge.wobble = 0.008f;
        L.time.loop = true; L.time.cycle = 1.5f; L.time.redraw = 0.3f; L.time.grow = 0.35f; L.time.breakAt = 0.5f;
    }
    // main arms
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 1.25f; L.shape.wid = 0.14f;
        L.shape.taper = 0.6f; L.shape.round = 0.2f; L.shape.curl = 1.0f; L.shape.curlFreq = 1.0f;
        L.shape.spread = 360.0f; L.shape.var = 0.7f; L.shape.travel = 0.9f; L.shape.sub = 0.45f;
        fxsTones3(L.tone, 0xD02BE0, 0xFF7AE6, 0xFFFFFF, 0.40f, 0.85f);
        L.tone.depth = 0.035f;
        L.edge.wobble = 0.008f;
        L.time.loop = true; L.time.cycle = 1.1f; L.time.redraw = 0.3f; L.time.grow = 0.35f; L.time.breakAt = 0.5f;
        L.outer.count = 16; L.outer.shape = PSH_DOT; L.outer.size = 0.04f; L.outer.speed = 1.1f;
        L.outer.startR = 0.25f; L.outer.drag = 1.5f; L.outer.loop = true; L.outer.cycle = 0.9f;
        L.outer.tone = 1; L.outer.core = 2; L.outer.zSpread = 0.5f; L.outer.twinkle = 0.2f;
    }
    // hair-thin arcs between the arms
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.emit = EM_RING; L.emitW = 0.16f; L.z = -0.1f;
        L.shape.variant = 2; L.shape.count = 4; L.shape.len = 0.75f; L.shape.wid = 0.010f;
        L.shape.jag = 0.5f; L.shape.sub = 0.5f; L.shape.lobes = 6; L.shape.spread = 120.0f; L.shape.var = 0.8f;
        fxsFlat(L.tone, 0xFFC4F4);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.35f; L.time.breakAt = 0.8f;
    }
    // the core
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.z = -0.15f;
        L.shape.variant = 2; L.shape.len = 0.19f; L.shape.lobes = 7; L.shape.jag = 0.45f;
        fxsTones3(L.tone, 0xD02BE0, 0xFF9CEE, 0xFFFFFF, 0.36f, 0.80f);
        L.tone.wDepth = 1.0f; L.tone.depth = 0.12f;
        L.edge.wobble = 0.012f; L.edge.wobbleFreq = 4.0f;
        L.time.loop = true; L.time.cycle = 0.5f; L.time.redraw = 0.7f; L.time.grow = 0.35f; L.time.breakAt = 0.8f;
    }
}

/* ----------------------------------------------------------- Tesla Ring ---
 * A flat coil ring with arcs jumping across it and standing up off it.
 * SUSTAINED.  Reference: R1 ring energy field (wide flat rings, thin arcs),
 * R2 ground rings.
 */
inline void fxsPreset_TeslaRing(FxsPreset& P) {
    P.dur = 14.0f; P.loop = true;
    P.look.glow = 0.55f; P.look.glowRadius = 0.11f; P.look.bloom = 0.25f; P.look.bloomRadius = 0.03f;
    const float R = 1.0f, ecc = 0.34f;

    // ignition: one flat ring thrown outward as it starts
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.2f;
        L.shape.variant = 0; L.shape.len = 1.7f; L.shape.wid = 0.07f; L.shape.ecc = ecc;
        L.shape.jag = 0.5f; L.shape.var = 1.0f; L.shape.sub = 0.8f; L.shape.lobes = 4;
        fxsFlat(L.tone, 0x8F7CFF);
        L.time.t0 = 0.0f; L.time.t1 = 0.32f; L.time.redraw = 0.5f;
    }
    // the coil: two broken rings turning
    {
        FxsLayer& L = P.add(ENG_RING);
        L.z = 0.1f;
        L.shape.variant = 1; L.shape.count = 2; L.shape.len = R; L.shape.wid = 0.075f; L.shape.ecc = ecc;
        L.shape.jag = 0.8f; L.shape.var = 1.0f; L.shape.sub = 0.95f; L.shape.lobes = 3; L.shape.spin = 0.45f;
        fxsTones2(L.tone, 0x6A5CFF, 0xF0EEFF, 0.5f); L.tone.depth = 0.034f;
        L.edge.wobble = 0.006f;
        L.time.loop = true; L.time.cycle = 1.6f; L.time.redraw = 0.6f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // arcs hanging under the ring (behind)
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.dir = 180.0f; L.emit = EM_LINE; L.emitW = 0.85f; L.z = 0.25f;
        L.shape.variant = 0; L.shape.count = 4; L.shape.len = 0.50f; L.shape.wid = 0.011f;
        L.shape.jag = 0.6f; L.shape.sub = 0.5f; L.shape.lobes = 5; L.shape.spread = 60.0f; L.shape.var = 0.9f;
        fxsFlat(L.tone, 0x5142D8);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // the arc across the ring, rim to rim
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.ox = -R; L.dir = 90.0f;
        L.shape.variant = 1; L.shape.count = 1; L.shape.len = 2.0f * R; L.shape.wid = 0.030f;
        L.shape.jag = 0.6f; L.shape.sub = 0.9f; L.shape.lobes = 7; L.shape.var = 0.0f;
        L.shape.spread = 0.0f; L.shape.curl = 0.0f;
        fxsTones2(L.tone, 0xA79CFF, 0xFFFFFF, 0.5f); L.tone.depth = 0.010f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
    // arcs standing up off the ring
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.95f; L.z = -0.1f;
        L.shape.variant = 0; L.shape.count = 5; L.shape.len = 0.95f; L.shape.wid = 0.020f;
        L.shape.jag = 0.5f; L.shape.sub = 0.8f; L.shape.lobes = 7; L.shape.spread = 44.0f; L.shape.var = 0.9f;
        L.shape.taper = 0.5f; L.shape.curl = 0.5f;
        fxsTones2(L.tone, 0x8F7CFF, 0xFFFFFF, 0.5f); L.tone.depth = 0.008f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.redraw = 1.0f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
        L.outer.count = 18; L.outer.shape = PSH_STREAK; L.outer.size = 0.022f; L.outer.speed = 0.9f;
        L.outer.spread = 50.0f; L.outer.gravity = 0.35f; L.outer.drag = 1.8f;
        L.outer.loop = true; L.outer.cycle = 0.6f; L.outer.tone = 0; L.outer.core = 1; L.outer.zSpread = 0.5f;
    }
    // contact knots where the cross arc meets the rim
    for (int e = 0; e < 2; ++e) {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.ox = e ? R : -R; L.dir = e ? 60.0f : 300.0f; L.z = -0.15f;
        L.shape.variant = 0; L.shape.count = 5; L.shape.len = 0.26f; L.shape.wid = 0.05f;
        L.shape.var = 0.9f; L.shape.travel = 0.2f; L.shape.asym = 0.8f;
        fxsFlat(L.tone, 0xF0EEFF);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.25f + 0.08f * (float)e; L.time.redraw = 1.0f;
        L.time.grow = 0.3f; L.time.breakAt = 0.8f;
    }
}

/* ----------------------------------------------------- Lightning Strike ---
 * The heavy one: a thin leader finds the ground, then a fat three-tone
 * return stroke, a hit flash, dust and flung chips.
 * Reference: R1 strike on the street (white-hot trunk, flash, lit dust),
 * R4 for the flash-then-cloud order.
 * Life: leader crawls down (anticipation, 4 frames) -> return stroke at full
 * width on one drawing + ground flash -> redrawn each hold while thinning ->
 * dashes; dust rolls out, chips fall.
 */
inline void fxsPreset_LightningStrike(FxsPreset& P) {
    P.dur = 22.0f;
    P.look.glow = 0.9f; P.look.glowRadius = 0.14f; P.look.bloom = 0.45f; P.look.bloomRadius = 0.035f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.02f; P.look.distRadius = 0.9f;
    const float top = -1.80f, gy = 0.95f, tS = 0.17f;

    // the leader
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.oy = top; L.dir = 180.0f; L.z = 0.1f;
        L.shape.count = 1; L.shape.len = 2.70f; L.shape.wid = 0.014f;
        L.shape.jag = 0.5f; L.shape.sub = 0.7f; L.shape.lobes = 10; L.shape.spread = 4.0f;
        L.shape.var = 0.0f; L.shape.taper = 0.3f; L.shape.curl = 0.2f;
        fxsFlat(L.tone, 0xFFE9A8);
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.0f; L.time.t1 = tS + 0.02f; L.time.redraw = 0.25f; L.time.grow = 0.95f; L.time.breakAt = 0.98f;
    }
    // dust rolling out along the ground
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = gy + 0.02f; L.dir = 0.0f; L.z = 0.2f;
        L.shape.variant = 0; L.shape.count = 11; L.shape.len = 0.95f; L.shape.wid = 0.20f;
        L.shape.var = 0.6f; L.shape.sub = 0.4f; L.shape.jag = 0.25f; L.shape.ecc = 0.36f; L.shape.rise = 0.16f;
        L.shape.asym = 0.3f;
        // a 4th tone behind a band nothing reaches: core bloom only takes the top
        // tone, and lit dust must not bloom
        fxsTones4(L.tone, 0x3A2618, 0x7A5230, 0xB98A52, 0xB98A52, 0.16f, 0.54f, 4.0f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.lightDir = 0.0f;
        L.tone.innerLine = 2.0f; L.tone.lineTone = 0;
        L.edge.wobble = 0.008f; L.edge.erode = 0.3f;
        L.time.t0 = tS + 0.02f; L.time.t1 = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.62f; L.time.redraw = 0.3f;
        L.time.expand = 0.25f;
    }
    // far forks
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.oy = top; L.dir = 180.0f; L.z = 0.3f;
        L.shape.count = 3; L.shape.len = 1.9f; L.shape.wid = 0.014f;
        L.shape.jag = 0.6f; L.shape.sub = 0.9f; L.shape.lobes = 8; L.shape.spread = 70.0f; L.shape.var = 0.6f;
        fxsFlat(L.tone, 0xE0791C);
        L.edge.wobble = 0.0f;
        L.time.t0 = tS; L.time.t1 = 0.8f; L.time.redraw = 1.0f; L.time.grow = 0.12f; L.time.breakAt = 0.4f;
    }
    // the return stroke: fat, three tones
    {
        FxsLayer& L = P.add(ENG_BOLT);
        L.oy = top; L.dir = 180.0f;
        L.shape.count = 1; L.shape.len = 2.78f; L.shape.wid = 0.085f;
        L.shape.jag = 0.46f; L.shape.sub = 1.0f; L.shape.lobes = 9; L.shape.spread = 5.0f;
        L.shape.var = 0.0f; L.shape.taper = 0.05f; L.shape.curl = 0.2f;
        fxsTones3(L.tone, 0xFFA21F, 0xFFE780, 0xFFFFFF, 0.32f, 0.72f);
        L.tone.depth = 0.034f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tS; L.time.t1 = 1.0f; L.time.redraw = 1.0f; L.time.grow = 0.06f; L.time.breakAt = 0.32f;
    }
    // flat ring on the ground
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = gy; L.z = 0.05f;
        L.shape.variant = 0; L.shape.len = 1.55f; L.shape.wid = 0.07f; L.shape.ecc = 0.22f;
        L.shape.jag = 0.5f; L.shape.var = 1.0f; L.shape.sub = 0.8f; L.shape.lobes = 4;
        fxsFlat(L.tone, 0xFFE780);
        L.edge.wobble = 0.005f;
        L.time.t0 = tS; L.time.t1 = 0.7f; L.time.redraw = 0.5f;
    }
    // chips flung up
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.oy = gy; L.dir = 0.0f; L.z = -0.2f;
        L.shape.count = 11; L.shape.len = 1.15f; L.shape.wid = 0.10f; L.shape.var = 0.8f; L.shape.ecc = 0.6f;
        L.shape.spread = 130.0f; L.shape.gravity = 1.1f; L.shape.rise = 0.3f; L.shape.spin = 1.2f;
        fxsTones2(L.tone, 0x8A5A30, 0xE8B870, 0.5f); L.tone.wDepth = 0.0f; L.tone.wAlong = 1.0f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tS + 0.01f; L.time.t1 = 1.0f;
    }
    // ground flash
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.oy = gy; L.dir = 0.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 0.95f; L.shape.lobes = 8; L.shape.sub = 1.0f;
        L.shape.round = 0.05f; L.shape.asym = 0.8f; L.shape.ecc = 0.62f;
        fxsTones3(L.tone, 0xFFB52E, 0xFFF0A0, 0xFFFFFF, 0.25f, 0.6f); L.tone.depth = 0.07f;
        L.edge.wobble = 0.0f;
        L.time.t0 = tS; L.time.t1 = tS + 0.36f; L.time.redraw = 1.0f; L.time.grow = 0.2f; L.time.breakAt = 0.3f;
        L.outer.count = 28; L.outer.shape = PSH_STREAK; L.outer.size = 0.028f;
        L.outer.speed = 1.5f; L.outer.spread = 150.0f; L.outer.gravity = 0.6f; L.outer.drag = 2.2f;
        L.outer.life = 1.0f; L.outer.stagger = 0.1f; L.outer.tone = 0; L.outer.core = 2; L.outer.zSpread = 0.5f;
    }
}

/* The ten slots.  Slot order is the popup order and is shipped. */
static const FxsPresetEntry kFxsFamily_Electric[10] = {
    { "Arc Bolt",          fxsPreset_ArcBolt },
    { "Forked Lightning",  fxsPreset_ForkedLightning },
    { "Chain Lightning",   fxsPreset_ChainLightning },
    { "Orb Discharge",     fxsPreset_OrbDischarge },
    { "Crackle Aura",      fxsPreset_CrackleAura },
    { "Ground Zap",        fxsPreset_GroundZap },
    { "Static Sparks",     fxsPreset_StaticSparks },
    { "Plasma Tendrils",   fxsPreset_PlasmaTendrils },
    { "Tesla Ring",        fxsPreset_TeslaRing },
    { "Lightning Strike",  fxsPreset_LightningStrike },
};

} // namespace fxs
} // namespace ztfx
