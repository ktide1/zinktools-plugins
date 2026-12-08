# ZT Clone Army

ZT Clone Army multiplies a character into a formation of clones: line, wedge, ring, crowd rows, pyramid, swarm or spiral. Each clone can be the same layer at a different moment, so the crowd moves out of sync, with depth fog, rim light, contact shadows and a spawn animation with cel smoke puffs.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-11-26 |
| Source | [`src/ZT_CloneArmy.cpp`](../src/ZT_CloneArmy.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_CloneArmy
```

Result: `build/out/Release/ZT_CloneArmy.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_CloneArmy
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT CLONE ARMY
-------------

The anime shadow-clone moment in one effect. Put it on a character layer and the
character multiplies into a formation of clones. Each clone can be the same layer
at a different time, so the crowd moves out of sync like a real crowd. Clones can
pop in, one after another, each out of a cel-shaded smoke puff.

Category Zink Anime FX, match name Zink ZT Clone Army.

---

USE IT IN 3 STEPS
-----------------

1. Precomp the character so the precomp is comp-sized and the character is a
   cutout with alpha. Apply ZT Clone Army to the precomp layer.
2. Pick a Formation, set Clones, and set Spacing to roughly the
   character's width.
3. Keyframe Spawn Progress from 0% to 100% over about a second. Each clone
   pops in out of a smoke puff, in Spawn Order.

If the character is animated (a walk, an idle, a run cycle), keep Time Offset
Per Clone above 0. Each clone then plays the animation a few frames behind the
one before it.

CONTROLS
--------

| # | Control | What it does |
|---|---|---|
| 1 | Formation | Line, V Wedge, Ring, Crowd Rows, Pyramid (a filled wedge), Swarm, Spiral. |
| 2 | Clones | How many clones, 0 to 60. 0 is an exact passthrough. |
| 3 | Spacing | Pixels between neighbouring clones in the front row. |
| 4 | Formation Centre | Moves the formation. The default is the layer centre, which centres the formation on the character. The original stays where it is. |
| 5 | Formation Angle | Turns the formation on the ground. At 90° a line runs straight back into depth. |
| 6 | Depth Spread | How quickly rows shrink toward the horizon. At 0 rows are flat and stack upward. |
| 7 | Horizon Y | The vanishing line, as a percentage of layer height. Set it to the background's horizon. |
| 8 | Random Placement | Jitters each clone off its slot. |
| | Timing | |
| 10 | Time Offset Per Clone (frames) | Clone *k* shows the layer *k* × this many frames ago. The offset is never earlier than the layer's start. |
| 11 | Random Time Jitter (frames) | Adds a random ± offset to each clone's time. |
| 12 | Mirror | None, Alternate (every other clone flipped), or Random. |
| 13 | Scale Variation | Random size differences, up to about ±35% at 100%. |
| | Look | |
| 16 | Style | Solid Copy, Shadow (dark silhouette in the Tint colour), Ghost (half-transparent and pale), or Hologram (cyan, scanlines, glitching rows). |
| 17–18 | Tint, Tint Amount | Pushes clones toward the Tint colour. Shadow style always uses Tint. |
| 19–20 | Depth Fog Colour, Depth Fog | Far clones fade toward this colour. |
| 21–23 | Rim Light, Rim Width, Rim Light Angle | A hard cel rim on each clone's edge that faces the light. Angle 0 is light from above, measured clockwise. Width 0 turns the rim off. |
| 24 | Contact Shadows | A soft ellipse on the ground under each clone. |
| | Spawn | |
| 27 | Spawn Progress | 0 = no clones (exact passthrough), 100 = all present. Animate it. |
| 28 | Spawn Style | Pop (grows out of its smoke with an overshoot), Split From Original (slides and scales out of the character), Slide Out (slides sideways from behind the character), Fade. |
| 29 | Spawn Order | Centre Out, Left to Right, Random, Back to Front. |
| 30 | Smoke Puffs | Size and opacity of each clone's puff. 0 turns puffs off. |
| 31 | Smoke Colour | Base tone. The shadow, highlight and outline tones are derived from it. |
| 33 | Show Original | Turn it off to keep only the clones. |
| 34 | Original In Front | Draws the character over every clone, whatever its depth. |
| 35 | Seed | Changes the random placement, jitter, mirror, sizes, order and smoke shapes. |

The numbers are AE parameter indices. Indices 9, 14, 15, 25, 26 and 32 are topic
start and end markers.

HOW THE SMOKE IS TIMED
----------------------

Each clone's puff starts on the frame that Spawn Progress crosses that clone's
threshold. To find that frame, the effect reads Spawn Progress at the last 14
frames. The puff swells for about 5 frames, then breaks up into chunks and is gone
by frame 12. A held Spawn Progress shows no puffs. Under Pop, the clone grows out
of the middle of its puff while the puff covers it.

HOW THE DEPTH WORKS
-------------------

Slot *r* rows back is drawn at scale 1 / (1 + 0.5 × Depth Spread × r), and its
feet move toward the Horizon line by the same factor. This matches a camera
looking at a flat floor. Clones are drawn back to front, so nearer clones cover
farther ones. The original stands in the front slot. Ring, Swarm and Spiral are
pushed back so that no clone stands much nearer the camera than the original:
scale is capped at 1.4×.

---

WHAT IT DOES NOT DO
-------------------

- Output stays inside the layer's bounds. Clones that fall outside the layer
  are cut off. Use a comp-sized precomp, not a tightly cropped one.
- Clones are flat 2D copies. They do not turn, and there is no 3D camera.
- The scale anchor is the bottom-centre of the character's current alpha
  bounding box (its feet). A character with a long trailing effect below the feet
  stands slightly high.
- Time offsets are whole frames. Each offset is one more render of the layer at
  that time, so 12 clones on 12 different offsets render the precomp 13 times.
  Drawing the clones takes about 20–45 ms at 1080p. Rendering the precomp at
  those extra times usually costs more.
- Smoke puffs appear at the clone's final spot, including under Split and Slide.
- Puffs need an animated Spawn Progress. A held value shows the clones without
  puffs.
- 8 bpc only.

---
```


### Install - Windows

```text
ZT Clone Army
=============

ZT Clone Army multiplies a character into a formation of clones, each one the same layer at a different moment so the crowd moves out of sync, with depth, fog, rim light, contact shadows and a spawn animation with cel smoke puffs.
```

## How it works (developer notes)

The anime shadow-clone moment in one effect. Put it on a character layer and the
character multiplies into a formation of clones. Each clone can be the same layer
at a different time, so the crowd moves out of sync like a real crowd. Clones can
pop in, one after another, each out of a cel-shaded smoke puff.

Category **Zink Anime FX**, match name `Zink ZT Clone Army`.

---

## Use it in 3 steps

1. Precomp the character so the precomp is **comp-sized** and the character is a
   cutout with alpha. Apply ZT Clone Army to the precomp layer.
2. Pick a **Formation**, set **Clones**, and set **Spacing** to roughly the
   character's width.
3. Keyframe **Spawn Progress** from 0% to 100% over about a second. Each clone
   pops in out of a smoke puff, in **Spawn Order**.

If the character is animated (a walk, an idle, a run cycle), keep **Time Offset
Per Clone** above 0. Each clone then plays the animation a few frames behind the
one before it.

### Controls

| # | Control | What it does |
|---|---|---|
| 1 | Formation | Line, V Wedge, Ring, Crowd Rows, Pyramid (a filled wedge), Swarm, Spiral. |
| 2 | Clones | How many clones, 0 to 60. 0 is an exact passthrough. |
| 3 | Spacing | Pixels between neighbouring clones in the front row. |
| 4 | Formation Centre | Moves the formation. The default is the layer centre, which centres the formation on the character. The original stays where it is. |
| 5 | Formation Angle | Turns the formation on the ground. At 90° a line runs straight back into depth. |
| 6 | Depth Spread | How quickly rows shrink toward the horizon. At 0 rows are flat and stack upward. |
| 7 | Horizon Y | The vanishing line, as a percentage of layer height. Set it to the background's horizon. |
| 8 | Random Placement | Jitters each clone off its slot. |
| | **Timing** | |
| 10 | Time Offset Per Clone (frames) | Clone *k* shows the layer *k* × this many frames ago. The offset is never earlier than the layer's start. |
| 11 | Random Time Jitter (frames) | Adds a random ± offset to each clone's time. |
| 12 | Mirror | None, Alternate (every other clone flipped), or Random. |
| 13 | Scale Variation | Random size differences, up to about ±35% at 100%. |
| | **Look** | |
| 16 | Style | Solid Copy, Shadow (dark silhouette in the Tint colour), Ghost (half-transparent and pale), or Hologram (cyan, scanlines, glitching rows). |
| 17–18 | Tint, Tint Amount | Pushes clones toward the Tint colour. Shadow style always uses Tint. |
| 19–20 | Depth Fog Colour, Depth Fog | Far clones fade toward this colour. |
| 21–23 | Rim Light, Rim Width, Rim Light Angle | A hard cel rim on each clone's edge that faces the light. Angle 0 is light from above, measured clockwise. Width 0 turns the rim off. |
| 24 | Contact Shadows | A soft ellipse on the ground under each clone. |
| | **Spawn** | |
| 27 | Spawn Progress | 0 = no clones (exact passthrough), 100 = all present. Animate it. |
| 28 | Spawn Style | Pop (grows out of its smoke with an overshoot), Split From Original (slides and scales out of the character), Slide Out (slides sideways from behind the character), Fade. |
| 29 | Spawn Order | Centre Out, Left to Right, Random, Back to Front. |
| 30 | Smoke Puffs | Size and opacity of each clone's puff. 0 turns puffs off. |
| 31 | Smoke Colour | Base tone. The shadow, highlight and outline tones are derived from it. |
| 33 | Show Original | Turn it off to keep only the clones. |
| 34 | Original In Front | Draws the character over every clone, whatever its depth. |
| 35 | Seed | Changes the random placement, jitter, mirror, sizes, order and smoke shapes. |

The numbers are AE parameter indices. Indices 9, 14, 15, 25, 26 and 32 are topic
start and end markers.

### How the smoke is timed

Each clone's puff starts on the frame that Spawn Progress crosses that clone's
threshold. To find that frame, the effect reads Spawn Progress at the last 14
frames. The puff swells for about 5 frames, then breaks up into chunks and is gone
by frame 12. A held Spawn Progress shows no puffs. Under Pop, the clone grows out
of the middle of its puff while the puff covers it.

### How the depth works

Slot *r* rows back is drawn at scale `1 / (1 + 0.5 × Depth Spread × r)`, and its
feet move toward the Horizon line by the same factor. This matches a camera
looking at a flat floor. Clones are drawn back to front, so nearer clones cover
farther ones. The original stands in the front slot. Ring, Swarm and Spiral are
pushed back so that no clone stands much nearer the camera than the original:
scale is capped at 1.4×.

---

## What it does not do

- **Output stays inside the layer's bounds.** Clones that fall outside the layer
  are cut off. Use a comp-sized precomp, not a tightly cropped one.
- Clones are flat 2D copies. They do not turn, and there is no 3D camera.
- The scale anchor is the bottom-centre of the character's current alpha
  bounding box (its feet). A character with a long trailing effect below the feet
  stands slightly high.
- Time offsets are whole frames. Each offset is one more render of the layer at
  that time, so 12 clones on 12 different offsets render the precomp 13 times.
  Drawing the clones takes about 20–45 ms at 1080p. Rendering the precomp at
  those extra times usually costs more.
- Smoke puffs appear at the clone's final spot, including under Split and Slide.
- Puffs need an animated Spawn Progress. A held value shows the clones without
  puffs.
- 8 bpc only.

---

## Files

- `ZT_CloneArmy.cpp`: the AE plugin. Sets up params, checks out each distinct
  time once, and reads Spawn Progress history.
- `ZTFX_CloneArmy.h`: the renderer, with no AE calls. Contains the formation
  plan, perspective, styles, the smoke puffs, and the threaded compositor.
- `tests/clonearmy_preview.cpp`: renders offline, runs the guards, and writes
  tiles. Contact sheets are in `tests/plates/clonearmy/`.

Guards: Clones 0 and Spawn 0 are exact passthroughs. The count of visible figures
matches Clones (±original). Depth order is checked pixel-by-pixel with ID colours.
Distinct time offsets are checked and clamp to the layer start. No pixels fall
outside the clone, shadow and puff bounds. The same seed renders identically. A
1080p render with 12 clones finishes in under 1.5 s.
