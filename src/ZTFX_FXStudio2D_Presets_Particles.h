/*
 * ZTFX_FXStudio2D_Presets_Particles.h -- family 8 of 8: PARTICLES AND AMBIENT.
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

/* --------------------------------------------------------- Spark Shower ---
 * Sparks pouring from a point and falling: grinder, weld, broken cable.
 * SUSTAINED.  Three depths so they separate under a camera move; a small
 * flickering hot spot where they come from.  Few enough that each streak
 * reads as its own drawn mark, a handful of them fat.
 */
inline void fxsPreset_SparkShower(FxsPreset& P) {
    P.dur = 10.0f; P.loop = true;
    P.look.glow = 0.8f; P.look.glowRadius = 0.09f; P.look.bloom = 0.6f; P.look.bloomRadius = 0.025f;

    for (int k = 0; k < 3; ++k) {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = -0.7f; L.ox = -0.3f; L.dir = 128.0f; L.z = k == 0 ? 0.45f : (k == 1 ? 0.0f : -0.45f);
        fxsTones2(L.tone, k == 0 ? 0xF0701A : 0xFFB52E, 0xFFE27A, 0.5f); L.tone.hi = hex(0xFFFBE6);
        L.outer.count = k == 0 ? 26 : (k == 1 ? 18 : 6);
        L.outer.shape = PSH_STREAK;
        L.outer.size = k == 0 ? 0.022f : (k == 1 ? 0.036f : 0.075f);
        L.outer.sizeVar = 0.6f; L.outer.speed = k == 2 ? 2.6f : 2.1f; L.outer.speedVar = 0.75f;
        L.outer.spread = k == 2 ? 80.0f : 115.0f; L.outer.gravity = 1.9f; L.outer.drag = 1.6f;
        L.outer.loop = true; L.outer.cycle = k == 2 ? 0.85f : 1.05f; L.outer.tone = k == 0 ? 0 : 1;
        L.outer.core = k == 0 ? -1 : 4; L.outer.trail = k == 2 ? 0.55f : 0.8f; L.outer.zSpread = 0.25f;
        L.outer.twinkle = 0.10f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // sparks that have burnt out to dots
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = -0.7f; L.ox = -0.3f; L.dir = 135.0f; L.z = 0.2f;
        fxsFlat(L.tone, 0xFF8A1E);
        L.outer.count = 22; L.outer.shape = PSH_DOT; L.outer.size = 0.026f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 2.3f; L.outer.speedVar = 0.6f; L.outer.spread = 130.0f; L.outer.gravity = 2.4f;
        L.outer.drag = 1.4f; L.outer.loop = true; L.outer.cycle = 1.4f; L.outer.tone = 0;
        L.outer.twinkle = 0.3f; L.outer.zSpread = 0.5f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // hot spot
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.oy = -0.7f; L.ox = -0.3f; L.dir = 128.0f;
        L.shape.variant = 2; L.shape.len = 0.17f; L.shape.lobes = 6; L.shape.sub = 0.8f;
        L.shape.round = 0.2f; L.shape.asym = 0.6f;
        fxsTones2(L.tone, 0xFFD23C, 0xFFFFFF, 0.4f); L.tone.depth = 0.02f;
        L.edge.wobble = 0.0f;
        L.time.loop = true; L.time.cycle = 0.3f; L.time.redraw = 1.0f; L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* -------------------------------------------------------- Streak Sparks ---
 * The R3 capsule sparks: a volley of flat round-ended dashes crossing the
 * whole frame, well apart from each other, in two hues; most are short thin
 * dashes, a few are very fat and close to the lens.  One-shot.
 */
inline void fxsPreset_StreakSparks(FxsPreset& P) {
    P.dur = 14.0f;
    P.look.glow = 0.4f; P.look.glowRadius = 0.08f; P.look.bloom = 0.2f; P.look.bloomRadius = 0.025f;

    for (int k = 0; k < 4; ++k) {
        // k: 0 thin far yellow, 1 thin far tan, 2 mid yellow, 3 fat near tan
        FxsLayer& L = P.add(ENG_NONE);
        L.ox = -1.7f; L.oy = 0.2f; L.dir = 80.0f; L.emit = EM_DISC; L.emitW = 1.35f;
        L.z = k < 2 ? 0.6f : (k == 2 ? 0.0f : -0.6f);
        fxsFlat(L.tone, (k == 1 || k == 3) ? 0xE9A93C : 0xFFD21E);
        L.outer.count = k == 0 ? 10 : (k == 1 ? 7 : (k == 2 ? 8 : 4));
        L.outer.shape = PSH_STREAK;
        L.outer.size = k < 2 ? 0.030f : (k == 2 ? 0.062f : 0.19f);
        L.outer.sizeVar = k == 3 ? 0.4f : 0.5f; L.outer.speed = k == 3 ? 4.2f : 3.4f; L.outer.speedVar = 0.6f;
        L.outer.spread = 30.0f; L.outer.gravity = 0.08f; L.outer.drag = 0.5f;
        L.outer.life = 0.7f; L.outer.stagger = 0.3f; L.outer.tone = 0; L.outer.core = -1;
        L.outer.trail = k < 2 ? 0.42f : (k == 2 ? 0.50f : 0.80f); L.outer.zSpread = 0.3f;
    }
}

/* ---------------------------------------------------------- Petal Drift ---
 * SUSTAINED.  Petals carried across the frame on a slow wind, flipping as they
 * go: pointed leaves with a pale midrib (R3 petals), three depths.
 */
inline void fxsPreset_PetalDrift(FxsPreset& P) {
    P.dur = 12.0f; P.loop = true;
    P.look.glow = 0.15f; P.look.glowRadius = 0.06f; P.look.bloom = 0.0f; P.look.bloomRadius = 0.02f;

    for (int k = 0; k < 3; ++k) {
        // layer 0 = the mid petals (carries the palette), 1 = far, 2 = near
        FxsLayer& L = P.add(ENG_NONE);
        L.ox = -0.5f; L.oy = -0.35f; L.dir = k == 2 ? 118.0f : 110.0f; L.emit = EM_DISC; L.emitW = 1.7f;
        L.z = k == 0 ? 0.0f : (k == 1 ? 0.55f : -0.55f);
        fxsTones2(L.tone, k == 1 ? 0xC2527F : 0xFF8FB4, 0xFFC2D6, 0.5f);
        L.tone.hi = hex(k == 1 ? 0xE58AAE : 0xFFE6EE);
        L.outer.count = k == 0 ? 11 : (k == 1 ? 18 : 4);
        L.outer.shape = PSH_PETAL;
        L.outer.size = k == 0 ? 0.15f : (k == 1 ? 0.075f : 0.34f);
        L.outer.sizeVar = 0.45f; L.outer.speed = k == 2 ? 1.6f : 1.2f; L.outer.speedVar = 0.5f;
        L.outer.spread = 40.0f; L.outer.gravity = 0.45f; L.outer.drag = 0.3f;
        L.outer.loop = true; L.outer.cycle = k == 0 ? 3.4f : (k == 1 ? 4.4f : 2.8f);
        L.outer.spin = k == 2 ? 0.55f : 0.8f; L.outer.tone = 0; L.outer.core = 4; L.outer.zSpread = 0.3f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* ------------------------------------------------------ Glitter Twinkle ---
 * SUSTAINED.  A field of glitter that stays where it is and winks: drawn
 * four-point glints that are simply absent on some drawings, fine dots
 * between them, everything sinking very slowly.
 */
inline void fxsPreset_GlitterTwinkle(FxsPreset& P) {
    P.dur = 10.0f; P.loop = true;
    P.look.glow = 0.7f; P.look.glowRadius = 0.07f; P.look.bloom = 0.4f; P.look.bloomRadius = 0.02f;

    // glints
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 180.0f; L.emit = EM_DISC; L.emitW = 1.5f;
        fxsTones2(L.tone, 0xFFD86B, 0xFFF3C4, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.outer.count = 22; L.outer.shape = PSH_STAR; L.outer.size = 0.13f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 0.10f; L.outer.spread = 30.0f; L.outer.gravity = 0.10f; L.outer.drag = 0.0f;
        L.outer.loop = true; L.outer.cycle = 1.1f; L.outer.spin = 1.0f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.twinkle = 0.45f; L.outer.zSpread = 0.5f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // a few big glints near the lens
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 180.0f; L.emit = EM_DISC; L.emitW = 1.3f; L.z = -0.5f;
        fxsTones2(L.tone, 0xFFE9A0, 0xFFF3C4, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.outer.count = 5; L.outer.shape = PSH_STAR; L.outer.size = 0.34f; L.outer.sizeVar = 0.4f;
        L.outer.speed = 0.08f; L.outer.spread = 30.0f; L.outer.gravity = 0.08f; L.outer.drag = 0.0f;
        L.outer.loop = true; L.outer.cycle = 0.8f; L.outer.spin = 0.5f; L.outer.tone = 0; L.outer.core = 4;
        L.outer.twinkle = 0.35f; L.outer.zSpread = 0.2f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // fine dust
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = 180.0f; L.emit = EM_DISC; L.emitW = 1.6f; L.z = 0.4f;
        fxsFlat(L.tone, 0xE8B84A);
        L.outer.count = 70; L.outer.shape = PSH_DOT; L.outer.size = 0.024f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 0.15f; L.outer.spread = 40.0f; L.outer.gravity = 0.15f; L.outer.drag = 0.0f;
        L.outer.loop = true; L.outer.cycle = 2.2f; L.outer.tone = 0; L.outer.twinkle = 0.55f;
        L.outer.zSpread = 0.5f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* --------------------------------------------------------------- Embers ---
 * SUSTAINED.  Embers lifting off a fire below the frame: dull red dots far
 * away, short bright dashes with a pale core in the middle, a few big ones
 * near the lens, and dark flakes of ash tumbling up among them.
 */
inline void fxsPreset_Embers(FxsPreset& P) {
    P.dur = 12.0f; P.loop = true;
    P.look.glow = 0.9f; P.look.glowRadius = 0.08f; P.look.bloom = 0.5f; P.look.bloomRadius = 0.02f;

    for (int k = 0; k < 3; ++k) {
        // layer 0 = mid dashes (carries the palette), 1 = far dots, 2 = near
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = 1.2f; L.dir = k == 1 ? 12.0f : 6.0f; L.emit = EM_LINE; L.emitW = 1.1f;
        L.z = k == 0 ? 0.0f : (k == 1 ? 0.5f : -0.5f);
        fxsTones2(L.tone, k == 1 ? 0xD0401A : 0xFF8A1E, 0xFFC04A, 0.5f); L.tone.hi = hex(0xFFF1B8);
        L.outer.count = k == 0 ? 20 : (k == 1 ? 34 : 5);
        L.outer.shape = k == 0 ? PSH_STREAK : PSH_DOT;
        L.outer.size = k == 0 ? 0.065f : (k == 1 ? 0.038f : 0.13f);
        L.outer.sizeVar = 0.6f; L.outer.speed = k == 2 ? 2.9f : 2.4f; L.outer.speedVar = 0.6f;
        L.outer.spread = 34.0f; L.outer.gravity = -0.35f; L.outer.drag = 0.6f;
        L.outer.loop = true; L.outer.cycle = k == 0 ? 2.6f : (k == 1 ? 3.4f : 2.1f);
        L.outer.tone = 0; L.outer.core = k == 1 ? -1 : 4; L.outer.trail = 0.30f;
        L.outer.twinkle = k == 1 ? 0.25f : 0.10f; L.outer.zSpread = 0.3f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
    // ash
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = 1.2f; L.dir = -5.0f; L.emit = EM_LINE; L.emitW = 1.0f; L.z = 0.25f;
        fxsFlat(L.tone, 0x5E4B46);
        L.outer.count = 9; L.outer.shape = PSH_SHARD; L.outer.size = 0.08f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 2.0f; L.outer.speedVar = 0.5f; L.outer.spread = 40.0f; L.outer.gravity = -0.2f;
        L.outer.drag = 0.8f; L.outer.loop = true; L.outer.cycle = 3.6f; L.outer.spin = 0.6f; L.outer.tone = 0;
        L.outer.zSpread = 0.4f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* -------------------------------------------------------- Debris Chunks ---
 * Something hits the ground: angular lumps of rock are thrown up and out,
 * tumble and fall, three sizes at three depths, grit between them and a low
 * roll of dust where they came from.
 */
inline void fxsPreset_DebrisChunks(FxsPreset& P) {
    P.dur = 22.0f;
    P.look.glow = 0.0f; P.look.glowRadius = 0.05f; P.look.bloom = 0.0f; P.look.bloomRadius = 0.02f;

    // main chunks
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.oy = 0.7f; L.emit = EM_LINE; L.emitW = 0.25f;
        L.shape.count = 12; L.shape.len = 1.7f; L.shape.wid = 0.19f; L.shape.var = 0.75f; L.shape.ecc = 0.8f;
        L.shape.spread = 105.0f; L.shape.gravity = 1.7f; L.shape.rise = 0.5f; L.shape.spin = 0.7f;
        fxsTones3(L.tone, 0x4A3A33, 0x9A7F6C, 0xD9C2AA, 0.42f, 0.80f);
        L.tone.wDepth = 0.55f; L.tone.wAlong = 0.45f; L.tone.depth = 0.035f;
        L.edge.wobble = 0.003f;
        L.time.grow = 0.08f; L.time.redraw = 0.0f;
        L.outer.count = 34; L.outer.shape = PSH_SHARD; L.outer.size = 0.045f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 2.3f; L.outer.speedVar = 0.6f; L.outer.spread = 120.0f; L.outer.gravity = 1.9f;
        L.outer.drag = 1.4f; L.outer.life = 0.85f; L.outer.stagger = 0.08f; L.outer.spin = 1.2f;
        L.outer.tone = 1; L.outer.zSpread = 0.5f;
    }
    // small chunks, far
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.oy = 0.7f; L.emit = EM_LINE; L.emitW = 0.35f; L.z = 0.4f;
        L.shape.count = 16; L.shape.len = 2.0f; L.shape.wid = 0.075f; L.shape.var = 0.7f; L.shape.ecc = 0.7f;
        L.shape.spread = 130.0f; L.shape.gravity = 1.5f; L.shape.rise = 0.6f; L.shape.spin = 1.2f;
        fxsFlat(L.tone, 0x6B574B);
        L.edge.wobble = 0.0f;
        L.time.grow = 0.08f; L.time.redraw = 0.0f;
    }
    // two or three big ones, near
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.oy = 0.75f; L.emit = EM_LINE; L.emitW = 0.2f; L.z = -0.45f;
        L.shape.count = 3; L.shape.len = 1.3f; L.shape.wid = 0.36f; L.shape.var = 0.5f; L.shape.ecc = 0.85f;
        L.shape.spread = 80.0f; L.shape.gravity = 1.9f; L.shape.rise = 0.5f; L.shape.spin = 0.4f;
        fxsTones3(L.tone, 0x4A3A33, 0xA88B76, 0xE2CCB4, 0.40f, 0.84f);
        L.tone.wDepth = 0.55f; L.tone.wAlong = 0.45f; L.tone.depth = 0.05f;
        L.edge.wobble = 0.004f;
        L.time.grow = 0.08f; L.time.redraw = 0.0f;
    }
    // dust at the foot
    {
        FxsLayer& L = P.add(ENG_PUFF);
        L.oy = 0.72f; L.z = 0.1f;
        L.shape.variant = 0; L.shape.count = 8; L.shape.len = 0.50f; L.shape.wid = 0.15f; L.shape.var = 0.6f;
        L.shape.sub = 0.4f; L.shape.jag = 0.25f; L.shape.ecc = 0.45f; L.shape.rise = 0.15f;
        fxsTones3(L.tone, 0x3E322C, 0x6E5C51, 0x97826F, 0.16f, 0.54f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f; L.tone.innerLine = 2.0f; L.tone.lineTone = 0;
        L.edge.wobble = 0.008f; L.edge.erode = 0.6f;
        L.time.t0 = 0.02f; L.time.t1 = 0.85f; L.time.grow = 0.2f; L.time.breakAt = 0.45f; L.time.redraw = 0.3f;
    }
}

/* --------------------------------------------------------------- Shards ---
 * Glass or ice breaking: a white snap frame, then long slivers flying out all
 * round from one point, each a different flat tone with a dark edge, turning
 * slowly; needle streaks, fine chips and a few glints.  No gravity: it is the
 * instant of the break.
 */
inline void fxsPreset_Shards(FxsPreset& P) {
    P.dur = 16.0f;
    P.look.glow = 0.35f; P.look.glowRadius = 0.07f; P.look.bloom = 0.3f; P.look.bloomRadius = 0.02f;

    // slivers
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.dir = 30.0f;
        L.shape.count = 15; L.shape.len = 1.7f; L.shape.wid = 0.27f; L.shape.var = 0.75f; L.shape.ecc = 0.32f;
        L.shape.spread = 360.0f; L.shape.gravity = 0.12f; L.shape.spin = 0.30f;
        fxsTones3(L.tone, 0x3F9FD8, 0x9FDDF7, 0xF2FCFF, 0.36f, 0.80f);
        L.tone.wDepth = 0.35f; L.tone.wAlong = 0.65f; L.tone.depth = 0.022f;
        L.edge.wobble = 0.0f;
        L.time.grow = 0.08f; L.time.redraw = 0.0f;
        L.outer.count = 40; L.outer.shape = PSH_SHARD; L.outer.size = 0.05f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 2.6f; L.outer.speedVar = 0.7f; L.outer.gravity = 0.15f; L.outer.drag = 2.2f;
        L.outer.life = 0.8f; L.outer.stagger = 0.05f; L.outer.spin = 1.5f; L.outer.startR = 0.1f;
        L.outer.tone = 1; L.outer.zSpread = 0.6f;
    }
    // two or three big panes, near
    {
        FxsLayer& L = P.add(ENG_SHARD);
        L.dir = 200.0f; L.z = -0.5f;
        L.shape.count = 3; L.shape.len = 1.5f; L.shape.wid = 0.50f; L.shape.var = 0.5f; L.shape.ecc = 0.45f;
        L.shape.spread = 360.0f; L.shape.gravity = 0.15f; L.shape.spin = 0.2f;
        fxsTones2(L.tone, 0x9FDDF7, 0xE4F8FF, 0.5f);
        L.tone.depth = 0.03f; L.tone.opacity = 0.9f;
        L.edge.wobble = 0.0f;
        L.time.grow = 0.08f; L.time.redraw = 0.0f;
    }
    // needle streaks
    {
        FxsLayer& L = P.add(ENG_RADIAL);
        L.dir = 30.0f; L.z = 0.2f;
        L.shape.variant = 3; L.shape.count = 11; L.shape.len = 0.9f; L.shape.wid = 0.035f; L.shape.inner = 0.15f;
        L.shape.var = 0.7f; L.shape.travel = 0.6f; L.shape.asym = 0.5f;
        fxsFlat(L.tone, 0xE4F8FF);
        L.edge.wobble = 0.0f;
        L.time.t1 = 0.6f; L.time.grow = 0.2f; L.time.redraw = 0.2f;
    }
    // the snap frame
    {
        FxsLayer& L = P.add(ENG_BLOB);
        L.dir = 30.0f; L.z = -0.1f;
        L.shape.variant = 1; L.shape.len = 0.75f; L.shape.lobes = 7; L.shape.sub = 1.0f; L.shape.round = 0.0f;
        L.shape.asym = 0.5f;
        fxsFlat(L.tone, 0xFFFFFF);
        L.edge.wobble = 0.0f;
        L.time.t1 = 0.28f; L.time.grow = 0.1f; L.time.redraw = 1.0f;
    }
    // glints
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.emit = EM_DISC; L.emitW = 1.0f; L.z = -0.3f;
        fxsFlat(L.tone, 0xFFFFFF); L.tone.hi = hex(0xFFFFFF);
        L.outer.count = 7; L.outer.shape = PSH_STAR; L.outer.size = 0.22f; L.outer.sizeVar = 0.6f;
        L.outer.speed = 0.3f; L.outer.drag = 1.0f; L.outer.life = 0.3f; L.outer.stagger = 0.6f;
        L.outer.tone = 0; L.outer.twinkle = 0.2f; L.outer.zSpread = 0.3f;
        L.time.t0 = 0.1f;
    }
}

/* ----------------------------------------------------- Confetti Ribbons ---
 * A party popper: paper chips in four colours are blown up and out, stall,
 * and tumble down; curly paper streamers unroll through them.
 */
inline void fxsPreset_ConfettiRibbons(FxsPreset& P) {
    P.dur = 36.0f;
    P.look.glow = 0.1f; P.look.glowRadius = 0.05f; P.look.bloom = 0.0f; P.look.bloomRadius = 0.02f;

    static const uint32_t kCol[4] = { 0xFF4F6D, 0xFFD23C, 0x3FC8F2, 0x7BE06A };
    for (int k = 0; k < 4; ++k) {
        FxsLayer& L = P.add(ENG_NONE);
        L.oy = 0.9f; L.dir = -8.0f + 5.0f * (float)k; L.z = -0.45f + 0.3f * (float)k;
        fxsFlat(L.tone, kCol[k]);
        L.outer.count = k == 0 ? 14 : 18;
        L.outer.shape = (k & 1) ? PSH_PETAL : PSH_SHARD;
        L.outer.size = k == 0 ? 0.17f : (0.125f - 0.015f * (float)k);
        L.outer.sizeVar = 0.45f; L.outer.speed = 3.0f; L.outer.speedVar = 0.6f;
        L.outer.spread = 70.0f; L.outer.gravity = 2.1f; L.outer.drag = 3.2f;
        L.outer.life = 0.9f; L.outer.stagger = 0.08f; L.outer.spin = 1.6f; L.outer.tone = 0;
        L.outer.zSpread = 0.3f;
    }
    // streamers
    for (int k = 0; k < 2; ++k) {
        FxsLayer& L = P.add(ENG_RIBBON);
        L.oy = 0.75f; L.dir = k == 0 ? -20.0f : 16.0f; L.z = k == 0 ? 0.1f : -0.2f;
        L.emit = EM_LINE; L.emitW = 0.45f;
        L.shape.variant = 2; L.shape.count = 2; L.shape.len = 2.3f; L.shape.wid = 0.065f;
        L.shape.curl = k == 0 ? 1.3f : -1.1f; L.shape.curlFreq = 2.4f; L.shape.spread = 70.0f;
        L.shape.taper = 0.15f; L.shape.round = 0.9f; L.shape.var = 0.6f; L.shape.travel = 1.0f;
        fxsTones2(L.tone, k == 0 ? 0xD93A8C : 0x3FA3EE, k == 0 ? 0xFF8FC2 : 0x9FDDF7, 0.5f);
        L.tone.wDepth = 0.0f; L.tone.wLight = 1.0f;
        L.edge.wobble = 0.006f;
        L.time.t1 = 0.9f; L.time.grow = 0.35f; L.time.breakAt = 0.04f; L.time.redraw = 0.15f; L.time.driftY = 0.5f;
    }
}

/* -------------------------------------------------------- Star Sparkles ---
 * A "ting": one big drawn four-point glint, a thin hand-drawn ring that opens
 * round it, and smaller glints that pop one after another nearby.  One-shot.
 */
inline void fxsPreset_StarSparkles(FxsPreset& P) {
    P.dur = 20.0f;
    P.look.glow = 0.45f; P.look.glowRadius = 0.09f; P.look.bloom = 0.15f; P.look.bloomRadius = 0.02f;

    // the hero glint
    {
        FxsLayer& L = P.add(ENG_NONE);
        fxsTones2(L.tone, 0xFFE27A, 0xFFF6CF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.outer.count = 1; L.outer.shape = PSH_STAR; L.outer.size = 0.95f; L.outer.sizeVar = 0.0f;
        L.outer.speed = 0.0f; L.outer.drag = 0.0f; L.outer.life = 0.8f; L.outer.stagger = 0.0f;
        L.outer.spin = 0.0f; L.outer.tone = 0; L.outer.core = 4;
        L.time.t1 = 0.85f;
    }
    // the ring that opens round it
    {
        FxsLayer& L = P.add(ENG_GLYPH);
        L.z = 0.15f; L.dir = 40.0f;
        L.shape.variant = 0; L.shape.count = 1; L.shape.len = 0.42f; L.shape.wid = 0.022f; L.shape.lobes = 0;
        L.shape.sub = 0.0f; L.shape.spin = 0.15f;
        fxsFlat(L.tone, 0xFFE27A);
        L.edge.wobble = 0.004f;
        L.time.t0 = 0.04f; L.time.t1 = 0.6f; L.time.grow = 0.35f; L.time.expand = 0.9f; L.time.breakAt = 0.4f;
        L.time.redraw = 0.4f;
    }
    // satellites, popping in turn
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.emit = EM_DISC; L.emitW = 1.25f; L.z = -0.3f;
        fxsTones2(L.tone, 0xFFD23C, 0xFFF6CF, 0.5f); L.tone.hi = hex(0xFFFFFF);
        L.outer.count = 9; L.outer.shape = PSH_STAR; L.outer.size = 0.42f; L.outer.sizeVar = 0.65f;
        L.outer.speed = 0.15f; L.outer.drag = 1.0f; L.outer.life = 0.34f; L.outer.stagger = 0.62f;
        L.outer.spin = 0.0f; L.outer.tone = 0; L.outer.core = 4; L.outer.zSpread = 0.4f;
        L.time.t0 = 0.08f;
    }
    // sparkle dust thrown off the hero
    {
        FxsLayer& L = P.add(ENG_NONE);
        L.z = 0.3f;
        fxsFlat(L.tone, 0xFFD23C);
        L.outer.count = 26; L.outer.shape = PSH_DOT; L.outer.size = 0.035f; L.outer.sizeVar = 0.7f;
        L.outer.speed = 1.3f; L.outer.speedVar = 0.7f; L.outer.gravity = 0.2f; L.outer.drag = 3.0f;
        L.outer.life = 0.7f; L.outer.stagger = 0.1f; L.outer.startR = 0.15f; L.outer.tone = 0;
        L.outer.twinkle = 0.35f; L.outer.zSpread = 0.5f;
    }
}

/* ----------------------------------------------------------- Dust Motes ---
 * SUSTAINED.  Dust hanging in a shaft of light: fine specks far away, soft
 * larger ones in the middle, a few big faint out-of-focus discs close to the
 * lens, all drifting very slowly up and across.
 */
inline void fxsPreset_DustMotes(FxsPreset& P) {
    P.dur = 12.0f; P.loop = true;
    P.look.glow = 0.5f; P.look.glowRadius = 0.06f; P.look.bloom = 0.0f; P.look.bloomRadius = 0.02f;

    for (int k = 0; k < 3; ++k) {
        // layer 0 = mid motes (carries the palette), 1 = far specks, 2 = near discs
        FxsLayer& L = P.add(ENG_NONE);
        L.dir = k == 2 ? 55.0f : 70.0f; L.emit = EM_DISC; L.emitW = k == 2 ? 1.6f : 1.9f;
        L.z = k == 0 ? 0.0f : (k == 1 ? 0.6f : -0.6f);
        fxsFlat(L.tone, k == 0 ? 0xEADFC4 : (k == 1 ? 0xBFB294 : 0xFFF4DA));
        L.tone.opacity = k == 0 ? 0.95f : (k == 1 ? 0.8f : 0.30f);
        L.outer.count = k == 0 ? 34 : (k == 1 ? 70 : 7);
        L.outer.shape = PSH_DOT;
        L.outer.size = k == 0 ? 0.050f : (k == 1 ? 0.024f : 0.26f);
        L.outer.sizeVar = 0.6f; L.outer.speed = k == 2 ? 0.55f : 0.35f; L.outer.speedVar = 0.6f;
        L.outer.spread = 70.0f; L.outer.gravity = -0.08f; L.outer.drag = 0.0f;
        L.outer.loop = true; L.outer.cycle = k == 0 ? 5.0f : (k == 1 ? 6.5f : 4.2f);
        L.outer.tone = 0; L.outer.twinkle = k == 1 ? 0.12f : 0.0f; L.outer.zSpread = 0.4f;
        L.time.grow = 0.4f; L.time.breakAt = 0.8f;
    }
}

/* The ten slots.  Slot order is the popup order and is shipped. */
static const FxsPresetEntry kFxsFamily_Particles[10] = {
    { "Spark Shower",        fxsPreset_SparkShower },
    { "Streak Sparks",       fxsPreset_StreakSparks },
    { "Petal Drift",         fxsPreset_PetalDrift },
    { "Glitter Twinkle",     fxsPreset_GlitterTwinkle },
    { "Embers",              fxsPreset_Embers },
    { "Debris Chunks",       fxsPreset_DebrisChunks },
    { "Shards",              fxsPreset_Shards },
    { "Confetti Ribbons",    fxsPreset_ConfettiRibbons },
    { "Star Sparkles",       fxsPreset_StarSparkles },
    { "Dust Motes",          fxsPreset_DustMotes },
};

} // namespace fxs
} // namespace ztfx
