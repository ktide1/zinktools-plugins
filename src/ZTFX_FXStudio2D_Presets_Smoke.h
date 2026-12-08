/*
 * ZTFX_FXStudio2D_Presets_Smoke.h -- family 3 of 8: SMOKE AND DUST.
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

/* ----------------------------------------------------------- Puff Burst ---
 * The R3 smoke hit: a tight cluster of round lobes pops out, each lobe with
 * its own crescent shadow and a line where it sits on its neighbour, a hole
 * opens in the middle, and the ring thins into torn pieces.
 */
inline void fxsPreset_PuffBurst(FxsPreset& P) {
    P.dur = 22.0f;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;

    // trailing clump off to one side (the small group in the reference)
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.ox = 0.50f; L.oy = 0.22f; L.dir = 120.0f; L.z = 0.15f;
        L.shape.count = 5; L.shape.len = 0.20f; L.shape.wid = 0.11f; L.shape.var = 0.5f;
        L.shape.sub = 0.5f; L.shape.jag = 0.7f; L.shape.spread = 200.0f; L.shape.asym = 0.6f;
        fxsTones3(L.tone, 0x8E9098, 0xBDBFC6, 0xEFF0F3, 0.16f, 0.50f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 1.6f; L.tone.lineTone = 0;
        L.edge.wobble = 0.006f; L.edge.erode = 0.7f; L.edge.holeSize = 0.10f;
        L.time.t0 = 0.04f; L.time.t1 = 0.85f; L.time.grow = 0.22f; L.time.breakAt = 0.45f;
        L.time.redraw = 0.30f; L.time.driftX = 0.18f; L.time.driftY = 0.06f;
    }
    // the main cluster
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.dir = 300.0f;
        L.shape.count = 11; L.shape.len = 0.50f; L.shape.wid = 0.235f; L.shape.var = 0.45f;
        L.shape.sub = 0.75f; L.shape.jag = 0.22f; L.shape.spread = 360.0f; L.shape.inner = 0.62f;
        L.shape.asym = 0.2f; L.shape.curl = 0.25f;
        fxsTones3(L.tone, 0x8E9098, 0xB4B6BE, 0xF1F2F5, 0.16f, 0.56f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 2.2f; L.tone.lineTone = 0;
        L.tone.lightDir = 320.0f;
        L.edge.wobble = 0.008f; L.edge.wobbleFreq = 2.5f; L.edge.erode = 0.55f; L.edge.holeSize = 0.14f;
        L.time.grow = 0.20f; L.time.breakAt = 0.50f; L.time.redraw = 0.30f; L.time.expand = 0.18f;
    }
}

/* ---------------------------------------------------- Cauliflower Plume ---
 * A rising column of rolling smoke.  SUSTAINED: lobes are born at the base,
 * swell as they climb and thin out at the top; a low roll of smaller lobes
 * hides the base.
 */
inline void fxsPreset_CauliflowerPlume(FxsPreset& P) {
    P.dur = 24.0f; P.loop = true;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;

    // back column: darker, set back
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.85f; L.dir = 4.0f; L.z = 0.25f; L.ox = 0.08f;
        L.shape.variant = 1; L.shape.count = 18; L.shape.len = 1.9f; L.shape.wid = 0.32f;
        L.shape.var = 0.5f; L.shape.sub = 0.55f; L.shape.jag = 0.0f; L.shape.inner = 0.36f;
        L.shape.curl = 0.25f; L.shape.curlFreq = 0.8f;
        fxsTones3(L.tone, 0x4B4A52, 0x67666F, 0x8B8A94, 0.16f, 0.52f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 2.0f; L.tone.lineTone = 0;
        L.edge.wobble = 0.010f;
        L.time.loop = true; L.time.cycle = 3.2f; L.time.redraw = 0.25f; L.time.grow = 0.5f; L.time.breakAt = 0.8f;
    }
    // front column
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.88f; L.dir = 356.0f;
        L.shape.variant = 1; L.shape.count = 24; L.shape.len = 1.75f; L.shape.wid = 0.30f;
        L.shape.var = 0.6f; L.shape.sub = 0.8f; L.shape.jag = 0.0f; L.shape.inner = 0.30f;
        L.shape.curl = 0.25f; L.shape.curlFreq = 0.9f;
        fxsTones3(L.tone, 0x77757E, 0xA3A2AB, 0xD9D8DE, 0.16f, 0.50f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 2.2f; L.tone.lineTone = 0;
        L.edge.wobble = 0.010f;
        L.time.loop = true; L.time.cycle = 2.6f; L.time.redraw = 0.25f; L.time.grow = 0.5f; L.time.breakAt = 0.8f;
    }
    // base roll
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.92f; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 0.42f; L.z = -0.15f;
        L.shape.variant = 2; L.shape.count = 8; L.shape.len = 0.14f; L.shape.wid = 0.15f;
        L.shape.var = 0.5f; L.shape.sub = 0.6f; L.shape.jag = 0.0f;
        fxsTones3(L.tone, 0x77757E, 0xA9A8B1, 0xE3E2E8, 0.16f, 0.50f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 2.0f; L.tone.lineTone = 0;
        L.edge.wobble = 0.008f;
        L.time.redraw = 0.35f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* The two-tone lobe fill every smoke in this family starts from: tone 0 is
 * the line and the deepest shadow, tone 1 the crescent shadow, tone 2 lit. */
inline void fxsSmokeTone(FxsTone& T, uint32_t c0, uint32_t c1, uint32_t c2, float line) {
    fxsTones3(T, c0, c1, c2, 0.16f, 0.52f);
    T.wDepth = 0.0f; T.wLight = 1.0f; T.innerLine = line; T.lineTone = 0;
}

/* ------------------------------------------------------------ Dust Kick ---
 * ONE-SHOT, 18 frames.  What a foot or a skid throws up: a low fan of dust
 * shot back and up to the left of the contact point, one-sided, with hooked
 * tails on its leading lobes, a small bright clump at the contact itself and
 * a handful of grit.  Reference: the R1 tan dust (29.5 s..31 s) for colour
 * and lobe size; the R3 trailing clump for the tails.
 */
inline void fxsPreset_DustKick(FxsPreset& P) {
    P.dur = 18.0f;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;

    // the long low streak along the ground: darker, flat, behind
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.34f; L.ox = 0.45f; L.dir = 276.0f; L.z = 0.25f;
        L.shape.count = 9; L.shape.len = 1.55f; L.shape.wid = 0.15f; L.shape.var = 0.7f;
        L.shape.sub = 0.5f; L.shape.jag = 0.5f; L.shape.spread = 30.0f; L.shape.asym = 0.4f;
        L.shape.ecc = 0.6f;
        fxsSmokeTone(L.tone, 0x66553F, 0x968266, 0xBFAD8E, 1.8f);
        L.tone.lightDir = 330.0f;
        L.edge.wobble = 0.008f; L.edge.erode = 0.65f; L.edge.holeSize = 0.10f;
        L.time.t1 = 0.9f; L.time.grow = 0.18f; L.time.breakAt = 0.45f; L.time.redraw = 0.30f;
        L.time.driftX = -0.25f;
    }
    // the thrown fan: its biggest lobe sits on the contact point, the rest
    // are flung back and up, one-sided, with hooked tails on the leading lobes
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.30f; L.ox = 0.45f; L.dir = 298.0f; L.z = -0.05f;
        L.shape.count = 13; L.shape.len = 1.05f; L.shape.wid = 0.25f; L.shape.var = 0.7f;
        L.shape.sub = 0.7f; L.shape.jag = 0.45f; L.shape.spread = 70.0f; L.shape.asym = 0.3f;
        L.shape.ecc = 0.8f; L.shape.rise = 0.10f;
        fxsSmokeTone(L.tone, 0x7A6650, 0xB8A283, 0xE8D9B8, 2.0f);
        L.tone.lightDir = 330.0f;
        L.edge.wobble = 0.009f; L.edge.wobbleFreq = 2.4f; L.edge.erode = 0.65f; L.edge.holeSize = 0.12f;
        L.time.grow = 0.20f; L.time.breakAt = 0.45f; L.time.redraw = 0.30f; L.time.expand = 0.20f;
        L.time.driftX = -0.06f; L.time.driftY = -0.03f;
        // grit
        L.outer.count = 12; L.outer.shape = PSH_SHARD; L.outer.size = 0.035f; L.outer.speed = 1.5f;
        L.outer.spread = 55.0f; L.outer.gravity = 0.55f; L.outer.drag = 1.6f; L.outer.life = 0.8f;
        L.outer.stagger = 0.08f; L.outer.tone = 0; L.outer.core = -1; L.outer.zSpread = 0.4f;
    }
}

/* ---------------------------------------------------------- Smoke Trail ---
 * SUSTAINED.  The smoke left behind something travelling to the right: lobes
 * are born small and dark at the head, swell and lift as they fall behind,
 * and the far end is eaten into holes.  A darker strand runs behind it.
 */
inline void fxsPreset_SmokeTrail(FxsPreset& P) {
    P.dur = 20.0f; P.loop = true;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;

    // back strand: darker, thinner, lags lower
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.ox = 1.05f; L.oy = 0.10f; L.dir = 268.0f; L.z = 0.25f;
        L.shape.variant = 1; L.shape.count = 24; L.shape.len = 2.2f; L.shape.wid = 0.20f;
        L.shape.var = 0.7f; L.shape.sub = 0.5f; L.shape.jag = 0.0f; L.shape.inner = 0.12f;
        L.shape.curl = 0.12f; L.shape.curlFreq = 0.9f; L.shape.rise = 0.10f;
        fxsSmokeTone(L.tone, 0x34343C, 0x4C4B55, 0x6B6A75, 2.0f);
        L.edge.wobble = 0.010f; L.edge.holes = 0.15f; L.edge.holeSize = 0.16f;
        L.time.loop = true; L.time.cycle = 2.4f; L.time.redraw = 0.25f; L.time.grow = 0.5f; L.time.breakAt = 0.8f;
    }
    // main strand
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.ox = 1.10f; L.oy = 0.05f; L.dir = 272.0f;
        L.shape.variant = 1; L.shape.count = 32; L.shape.len = 2.3f; L.shape.wid = 0.24f;
        L.shape.var = 0.75f; L.shape.sub = 0.7f; L.shape.jag = 0.22f; L.shape.inner = 0.10f;
        L.shape.curl = 0.14f; L.shape.curlFreq = 0.8f; L.shape.rise = 0.34f;
        fxsSmokeTone(L.tone, 0x5A5962, 0x86858F, 0xC2C1CA, 2.2f);
        L.edge.wobble = 0.010f; L.edge.holes = 0.12f; L.edge.holeSize = 0.14f;
        L.time.loop = true; L.time.cycle = 2.0f; L.time.redraw = 0.25f; L.time.grow = 0.5f; L.time.breakAt = 0.8f;
    }
}

/* ----------------------------------------------------- Impact Dust Ring ---
 * ONE-SHOT, 20 frames.  Something landed: a ring of dust lying on the ground
 * (squashed to an ellipse) rushes outward, opens in the middle and thins to
 * torn pieces, with a thin shock line running ahead of it and grit thrown up.
 * Reference: the R3 smoke ring (ref/r3/smoke_a.png), laid on the ground.
 */
inline void fxsPreset_ImpactDustRing(FxsPreset& P) {
    P.dur = 20.0f;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;
    P.look.distort = DIS_RIPPLE; P.look.distAmount = 0.012f; P.look.distRadius = 0.5f;

    // far side of the ring: darker, higher on the frame, smaller lobes
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.20f; L.dir = 0.0f; L.z = 0.30f;
        L.shape.count = 9; L.shape.len = 1.05f; L.shape.wid = 0.14f; L.shape.var = 0.5f;
        L.shape.sub = 0.5f; L.shape.jag = 0.0f; L.shape.spread = 175.0f; L.shape.ecc = 0.30f;
        L.shape.rise = 0.05f; L.shape.inner = 0.66f;
        fxsSmokeTone(L.tone, 0x6C5C4A, 0x9C8970, 0xC4B394, 1.8f);
        L.edge.wobble = 0.008f; L.edge.erode = 0.6f; L.edge.holeSize = 0.10f;
        L.time.t0 = 0.03f; L.time.t1 = 0.90f; L.time.grow = 0.25f; L.time.breakAt = 0.45f; L.time.redraw = 0.30f;
        L.time.expand = 0.25f;
    }
    // shock line on the ground, ahead of the dust
    {
        FxsLayer& L = P.add(ENG_RING);
        L.oy = 0.24f;
        L.shape.len = 1.65f; L.shape.wid = 0.045f; L.shape.ecc = 0.30f; L.shape.jag = 0.35f;
        L.shape.var = 0.8f; L.shape.sub = 0.75f; L.shape.lobes = 5;
        fxsFlat(L.tone, 0xF4ECD8);
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.0f; L.time.t1 = 0.55f; L.time.redraw = 0.6f;
    }
    // near side of the ring: the big lit lobes
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.26f; L.dir = 180.0f; L.z = -0.15f;
        L.shape.count = 13; L.shape.len = 1.15f; L.shape.wid = 0.21f; L.shape.var = 0.55f;
        L.shape.sub = 0.7f; L.shape.jag = 0.25f; L.shape.spread = 215.0f; L.shape.ecc = 0.32f;
        L.shape.asym = 0.15f; L.shape.rise = 0.10f; L.shape.inner = 0.60f;
        fxsSmokeTone(L.tone, 0x7A6650, 0xB8A283, 0xE8D9B8, 2.2f);
        L.edge.wobble = 0.009f; L.edge.wobbleFreq = 2.5f; L.edge.erode = 0.6f; L.edge.holeSize = 0.13f;
        L.time.grow = 0.22f; L.time.breakAt = 0.48f; L.time.redraw = 0.30f; L.time.expand = 0.25f;
        L.outer.count = 14; L.outer.shape = PSH_SHARD; L.outer.size = 0.032f; L.outer.speed = 1.3f;
        L.outer.spread = 120.0f; L.outer.gravity = 0.7f; L.outer.drag = 1.8f; L.outer.life = 0.8f;
        L.outer.stagger = 0.06f; L.outer.tone = 0; L.outer.core = -1; L.outer.zSpread = 0.5f;
    }
}

/* ----------------------------------------------------------- Steam Vent ---
 * SUSTAINED.  Steam under pressure: a tight fast jet of white streaks at the
 * nozzle that turns into small quick lobes, widens as it climbs and is
 * already full of holes by the top.  Faster and paler than the plume.
 */
inline void fxsPreset_SteamVent(FxsPreset& P) {
    P.dur = 12.0f; P.loop = true;
    P.look.glow = 0.15f; P.look.glowRadius = 0.10f; P.look.bloom = 0.0f;
    P.look.distort = DIS_HEAT; P.look.distAmount = 0.02f; P.look.distRadius = 0.5f;

    // back billow: bluer, wider, slower
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.80f; L.dir = 6.0f; L.z = 0.20f;
        L.shape.variant = 1; L.shape.count = 16; L.shape.len = 1.9f; L.shape.wid = 0.22f;
        L.shape.var = 0.6f; L.shape.sub = 0.5f; L.shape.jag = 0.0f; L.shape.inner = 0.10f;
        L.shape.curl = 0.35f; L.shape.curlFreq = 1.1f;
        fxsSmokeTone(L.tone, 0x7F8EA3, 0xA9B8CB, 0xCFDAE6, 1.6f);
        L.edge.wobble = 0.012f; L.edge.holes = 0.30f; L.edge.holeSize = 0.13f;
        L.time.loop = true; L.time.cycle = 1.5f; L.time.redraw = 0.35f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // front billow: white
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.80f; L.dir = 358.0f;
        L.shape.variant = 1; L.shape.count = 20; L.shape.len = 1.65f; L.shape.wid = 0.17f;
        L.shape.var = 0.6f; L.shape.sub = 0.7f; L.shape.jag = 0.25f; L.shape.inner = 0.04f;
        L.shape.curl = 0.30f; L.shape.curlFreq = 1.3f;
        fxsSmokeTone(L.tone, 0x9FB0C4, 0xD3DEE9, 0xFFFFFF, 1.8f);
        L.tone.band[1] = 0.44f;
        L.edge.wobble = 0.010f; L.edge.holes = 0.22f; L.edge.holeSize = 0.10f;
        L.time.loop = true; L.time.cycle = 1.05f; L.time.redraw = 0.35f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // the pressure jet at the nozzle: straight white streaks
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.oy = 0.82f; L.dir = 0.0f; L.z = -0.10f;
        L.shape.variant = 3; L.shape.count = 9; L.shape.len = 1.0f; L.shape.wid = 0.05f;
        L.shape.inner = 0.02f; L.shape.spread = 24.0f; L.shape.var = 0.7f; L.shape.travel = 0.6f;
        L.shape.asym = 0.0f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.33f; L.time.redraw = 0.8f; L.time.grow = 0.3f; L.time.breakAt = 0.8f;
        L.outer.count = 10; L.outer.shape = PSH_DOT; L.outer.size = 0.022f; L.outer.speed = 1.3f;
        L.outer.spread = 30.0f; L.outer.gravity = 0.3f; L.outer.drag = 1.2f; L.outer.loop = true;
        L.outer.cycle = 0.7f; L.outer.tone = 0; L.outer.zSpread = 0.3f;
    }
}

/* --------------------------------------------------------- Debris Cloud ---
 * ONE-SHOT, 24 frames.  A wall or the ground gives way: a dark heavy cloud
 * bursts and hangs, and angular chunks are thrown out of it in two depths,
 * tumbling and falling, long after the cloud has stopped growing.
 * Reference: the R1 rubble shots (33 s..35 s) - chunks against dust.
 */
inline void fxsPreset_DebrisCloud(FxsPreset& P) {
    P.dur = 24.0f;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;

    // far chunks: small, dark
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.z = 0.40f; L.dir = 0.0f;
        L.shape.count = 14; L.shape.len = 1.45f; L.shape.wid = 0.095f; L.shape.var = 0.7f;
        L.shape.ecc = 0.7f; L.shape.spread = 300.0f; L.shape.gravity = 0.55f; L.shape.rise = 0.25f;
        L.shape.spin = 1.0f;
        fxsTones2(L.tone, 0x2E2A2C, 0x4A4444, 0.5f); L.tone.wDepth = 0.0f; L.tone.wAlong = 1.0f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.02f; L.time.grow = 0.15f;
    }
    // the cloud: dark, heavy, lit from above left
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.dir = 20.0f;
        L.shape.count = 13; L.shape.len = 0.62f; L.shape.wid = 0.27f; L.shape.var = 0.55f;
        L.shape.sub = 0.75f; L.shape.jag = 0.30f; L.shape.spread = 360.0f; L.shape.asym = 0.7f;
        L.shape.ecc = 0.85f; L.shape.rise = 0.14f; L.shape.curl = 0.2f;
        fxsSmokeTone(L.tone, 0x3A3436, 0x62595A, 0x9A8F8A, 2.2f);
        L.edge.wobble = 0.010f; L.edge.wobbleFreq = 2.4f; L.edge.erode = 0.6f; L.edge.holeSize = 0.15f;
        L.time.grow = 0.18f; L.time.breakAt = 0.55f; L.time.redraw = 0.30f; L.time.expand = 0.22f;
        // dust flecks
        L.outer.count = 18; L.outer.shape = PSH_DOT; L.outer.size = 0.022f; L.outer.speed = 1.3f;
        L.outer.gravity = 0.35f; L.outer.drag = 2.2f; L.outer.life = 0.7f; L.outer.stagger = 0.1f;
        L.outer.tone = 1; L.outer.zSpread = 0.5f;
    }
    // a second, smaller burst low on one side
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.ox = -0.42f; L.oy = 0.26f; L.dir = 290.0f; L.z = -0.10f;
        L.shape.count = 6; L.shape.len = 0.26f; L.shape.wid = 0.15f; L.shape.var = 0.5f;
        L.shape.sub = 0.6f; L.shape.jag = 0.5f; L.shape.spread = 200.0f; L.shape.asym = 0.6f;
        fxsSmokeTone(L.tone, 0x4A4344, 0x7A7070, 0xB4A9A2, 1.8f);
        L.edge.wobble = 0.008f; L.edge.erode = 0.65f; L.edge.holeSize = 0.10f;
        L.time.t0 = 0.08f; L.time.t1 = 0.85f; L.time.grow = 0.2f; L.time.breakAt = 0.45f; L.time.redraw = 0.30f;
        L.time.driftX = -0.15f;
    }
    // near chunks: few, big, lighter faces
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.z = -0.35f; L.dir = 350.0f;
        L.shape.count = 8; L.shape.len = 1.7f; L.shape.wid = 0.20f; L.shape.var = 0.6f;
        L.shape.ecc = 0.75f; L.shape.spread = 240.0f; L.shape.gravity = 0.8f; L.shape.rise = 0.35f;
        L.shape.spin = 0.8f;
        fxsTones2(L.tone, 0x4E4644, 0x8C8078, 0.5f); L.tone.wDepth = 0.0f; L.tone.wAlong = 1.0f;
        L.edge.wobble = 0.0f;
        L.time.t0 = 0.02f; L.time.grow = 0.15f;
    }
}

/* ---------------------------------------------------------- Ground Roll ---
 * ONE-SHOT, 28 frames.  A low bank of dust rolling outward along the ground
 * from a line (a shock front, a landing craft, a door blown in): two rows of
 * lobes spreading sideways, the back row taller and darker, both sliding
 * with the push and breaking up from the ends.
 */
inline void fxsPreset_GroundRoll(FxsPreset& P) {
    P.dur = 28.0f;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;

    // back row
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.36f; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 1.35f; L.z = 0.25f;
        L.shape.variant = 2; L.shape.count = 13; L.shape.len = 0.34f; L.shape.wid = 0.24f;
        L.shape.var = 0.6f; L.shape.sub = 0.6f; L.shape.jag = 0.08f; L.shape.rise = 0.12f;
        fxsSmokeTone(L.tone, 0x5E564E, 0x8A8074, 0xB6AB9C, 2.0f);
        L.edge.wobble = 0.010f; L.edge.erode = 0.6f; L.edge.holeSize = 0.14f;
        L.time.grow = 0.20f; L.time.breakAt = 0.50f; L.time.redraw = 0.30f; L.time.expand = 0.25f;
        L.time.driftY = -0.06f;
    }
    // front row
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.42f; L.dir = 0.0f; L.emit = EM_LINE; L.emitW = 1.55f; L.z = -0.15f;
        L.shape.variant = 2; L.shape.count = 12; L.shape.len = 0.20f; L.shape.wid = 0.26f;
        L.shape.var = 0.95f; L.shape.sub = 0.8f; L.shape.jag = 0.25f; L.shape.rise = 0.05f;
        fxsSmokeTone(L.tone, 0x7C7166, 0xB3A898, 0xE6DDCC, 2.2f);
        L.edge.wobble = 0.009f; L.edge.erode = 0.6f; L.edge.holeSize = 0.12f;
        L.time.t0 = 0.03f; L.time.grow = 0.20f; L.time.breakAt = 0.52f; L.time.redraw = 0.30f; L.time.expand = 0.20f;
        L.outer.count = 14; L.outer.shape = PSH_DOT; L.outer.size = 0.024f; L.outer.speed = 0.9f;
        L.outer.spread = 150.0f; L.outer.gravity = 0.25f; L.outer.drag = 2.0f; L.outer.life = 0.7f;
        L.outer.stagger = 0.2f; L.outer.tone = 1; L.outer.zSpread = 0.4f;
    }
}

/* ------------------------------------------------------------ Wisp Curl ---
 * SUSTAINED.  Thin smoke off something small and nearly out: no lobes at all,
 * just two or three drawn strokes that climb, snake and are wiped off from
 * below, with a small spiral curl turning over near the top.
 */
inline void fxsPreset_WispCurl(FxsPreset& P) {
    P.dur = 18.0f; P.loop = true;
    P.look.glow = 0.0f; P.look.bloom = 0.0f;

    // back wisps: darker, thinner
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.oy = 0.80f; L.ox = 0.04f; L.dir = 6.0f; L.z = 0.20f;
        L.shape.variant = 2; L.shape.count = 2; L.shape.len = 1.75f; L.shape.wid = 0.055f;
        L.shape.taper = 0.6f; L.shape.round = 0.3f; L.shape.curl = -0.25f; L.shape.curlFreq = 1.5f;
        L.shape.spread = 10.0f; L.shape.inner = 0.02f; L.shape.var = 0.6f; L.shape.travel = 1.0f;
        fxsFlat(L.tone, 0x7C8090);
        // the big wave-warp is what makes the strokes snake
        L.edge.wobble = 0.050f; L.edge.wobbleFreq = 1.3f;
        L.time.loop = true; L.time.cycle = 3.4f; L.time.redraw = 0.25f; L.time.grow = 0.6f; L.time.breakAt = 0.5f;
    }
    // the main wisp: two tones across the stroke
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.oy = 0.80f; L.dir = 356.0f;
        L.shape.variant = 2; L.shape.count = 3; L.shape.len = 1.55f; L.shape.wid = 0.085f;
        L.shape.taper = 0.6f; L.shape.round = 0.3f; L.shape.curl = 0.3f; L.shape.curlFreq = 1.3f;
        L.shape.spread = 12.0f; L.shape.inner = 0.015f; L.shape.var = 0.6f; L.shape.travel = 1.0f;
        L.shape.sub = 0.3f;
        fxsTones2(L.tone, 0xA2A6B6, 0xE4E6EE, 0.5f);
        L.tone.wDepth = 0.4f; L.tone.wLight = 0.6f; L.tone.depth = 0.02f;
        L.edge.wobble = 0.055f; L.edge.wobbleFreq = 1.5f;
        L.time.loop = true; L.time.cycle = 2.8f; L.time.redraw = 0.25f; L.time.grow = 0.6f; L.time.breakAt = 0.5f;
    }
    // the curl turning over near the top
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.oy = -0.50f; L.ox = 0.12f; L.dir = 200.0f; L.z = -0.10f;
        L.shape.variant = 3; L.shape.count = 1; L.shape.len = 0.36f; L.shape.wid = 0.075f;
        L.shape.taper = 0.6f; L.shape.round = 0.3f; L.shape.turns = 1.15f; L.shape.ecc = 0.85f;
        L.shape.travel = 1.0f;
        fxsTones2(L.tone, 0xA2A6B6, 0xE4E6EE, 0.5f);
        L.tone.wDepth = 0.4f; L.tone.wLight = 0.6f; L.tone.depth = 0.02f;
        L.edge.wobble = 0.008f;
        L.time.loop = true; L.time.cycle = 2.8f; L.time.redraw = 0.25f; L.time.grow = 0.6f; L.time.breakAt = 0.5f;
    }
}

/* ------------------------------------------------------------ Mist Bank ---
 * SUSTAINED.  A low, wide, half-transparent bank that drifts.  Drawn the way
 * layout mist is: long tapered horizontal bands stacked on each other and
 * sliding in opposite directions at two depths, over one flat scalloped body.
 * No shaded balls.  Meant to sit over footage at the bottom of a shot.
 */
inline void fxsPreset_MistBank(FxsPreset& P) {
    P.dur = 30.0f; P.loop = true;
    P.look.glow = 0.2f; P.look.glowRadius = 0.18f; P.look.bloom = 0.0f;

    // body: one FLAT tone of fused lobes, so it reads as a scalloped band and
    // not as a pile of shaded balls
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.ox = 1.5f; L.oy = 0.42f; L.dir = 270.0f; L.emit = EM_LINE; L.emitW = 0.04f; L.z = 0.35f;
        L.shape.variant = 1; L.shape.count = 34; L.shape.len = 3.0f; L.shape.wid = 0.20f;
        L.shape.var = 0.5f; L.shape.sub = 0.3f; L.shape.jag = 0.0f; L.shape.inner = 0.0f;
        L.shape.curl = 0.05f; L.shape.curlFreq = 0.8f;
        fxsFlat(L.tone, 0x8D99AC); L.tone.opacity = 0.58f;
        L.edge.wobble = 0.020f; L.edge.wobbleFreq = 1.4f; L.edge.holes = 0.2f; L.edge.holeSize = 0.25f;
        L.time.loop = true; L.time.cycle = 8.0f; L.time.redraw = 0.2f; L.time.grow = 0.5f; L.time.breakAt = 0.8f;
    }
    // far bands: long tapered strokes sliding left, stacked
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.ox = 1.9f; L.oy = 0.36f; L.dir = 270.0f; L.z = 0.20f;
        L.shape.variant = 0; L.shape.count = 6; L.shape.len = 3.6f; L.shape.wid = 0.20f;
        L.shape.taper = 0.35f; L.shape.round = 0.4f; L.shape.curl = 0.02f; L.shape.spread = 2.0f;
        L.shape.inner = 0.16f; L.shape.var = 0.6f; L.shape.travel = 1.0f;
        fxsTones2(L.tone, 0x9CA8BA, 0xBCC6D4, 0.5f);
        L.tone.wDepth = 0.3f; L.tone.wLight = 0.7f; L.tone.depth = 0.04f; L.tone.opacity = 0.64f;
        L.edge.wobble = 0.030f; L.edge.wobbleFreq = 1.1f; L.edge.holes = 0.15f; L.edge.holeSize = 0.3f;
        L.time.loop = true; L.time.cycle = 6.5f; L.time.redraw = 0.2f; L.time.grow = 0.7f; L.time.breakAt = 0.45f;
    }
    // near bands: paler, fatter, sliding right
    {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.ox = -1.9f; L.oy = 0.50f; L.dir = 90.0f; L.z = -0.20f;
        L.shape.variant = 0; L.shape.count = 5; L.shape.len = 3.7f; L.shape.wid = 0.26f;
        L.shape.taper = 0.35f; L.shape.round = 0.4f; L.shape.curl = -0.02f; L.shape.spread = 2.0f;
        L.shape.inner = 0.12f; L.shape.var = 0.6f; L.shape.travel = 1.0f;
        fxsTones2(L.tone, 0xC2CCDA, 0xE8EDF4, 0.5f);
        L.tone.wDepth = 0.3f; L.tone.wLight = 0.7f; L.tone.depth = 0.05f; L.tone.opacity = 0.72f;
        L.edge.wobble = 0.034f; L.edge.wobbleFreq = 1.0f; L.edge.holes = 0.12f; L.edge.holeSize = 0.3f;
        L.time.loop = true; L.time.cycle = 5.0f; L.time.redraw = 0.2f; L.time.grow = 0.7f; L.time.breakAt = 0.45f;
    }
}

/* The ten slots.  Slot order is the popup order and is shipped. */
static const FxsPresetEntry kFxsFamily_Smoke[10] = {
    { "Puff Burst",          fxsPreset_PuffBurst },
    { "Cauliflower Plume",   fxsPreset_CauliflowerPlume },
    { "Dust Kick",           fxsPreset_DustKick },
    { "Smoke Trail",         fxsPreset_SmokeTrail },
    { "Impact Dust Ring",    fxsPreset_ImpactDustRing },
    { "Steam Vent",          fxsPreset_SteamVent },
    { "Debris Cloud",        fxsPreset_DebrisCloud },
    { "Ground Roll",         fxsPreset_GroundRoll },
    { "Wisp Curl",           fxsPreset_WispCurl },
    { "Mist Bank",           fxsPreset_MistBank },
};

} // namespace fxs
} // namespace ztfx
