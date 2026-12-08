# ZT Weapon Morph

One layer morphs into another under covering VFX, like an anime weapon transformation: a gun charges up, collapses into a glowing core, flashes and opens out as a sword, and the shape really flows from one outline to the other. Pick a Target Layer and one of nine styles (Energy Core, Cyber Hologram, Flame, Lightning, Ash Dissolve and four drawn 2D anime looks with ink and impact frames), then let it play by itself, loop back and forth or follow a Progress slider with pose to pose timing presets. A full particle overlay and a 3D card that flips through the comp camera are built in.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-12-07 |
| Source | [`src/ZT_WeaponMorph.cpp`](../src/ZT_WeaponMorph.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_WeaponMorph
```

Result: `build/out/Release/ZT_WeaponMorph.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_WeaponMorph
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Weapon Morph
===============

One layer morphs into another under covering VFX: a gun charges up, collapses into a glowing core, flashes and opens out as a sword. The shape really flows from one outline to the other.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  HOW TO USE.txt           how to use the effect
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Weapon Morph

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark, and it
never connects to the internet.


IF THE EFFECT DOES NOT APPEAR
-----------------------------
* Make sure After Effects was fully restarted, and that the .aex file is inside
  the Plug-ins folder (a subfolder of it is fine).

* You do NOT need the Visual C++ redistributable for this plugin. It is
  statically linked, so there is no separate runtime to install.

* An older Zink Tools release left in the Plug-ins folder can stop After
  Effects loading anything at all. Remove it first.

* This plugin is Windows only. It will not run on macOS.
```


### How To Use

```text
ZT Weapon Morph: how to use
===========================

The layer the effect is on morphs into another layer, the Target Layer, under
covering VFX: a gun charges up, collapses into a glowing core, flashes, and
opens out as a sword. The shape really flows from one outline to the other; it
is not a crossfade.


QUICK START
-----------
1. Put both images in the comp, for example a gun and a sword, each cut out
   with alpha. You can turn the target layer's eye off; the effect still reads it.
2. Apply ZT Weapon Morph to the source layer and pick the other layer as
   Target Layer.
3. Pick a Style.
4. Pick how it plays (Play):
     Auto (once)           plays the morph from Start Time over Duration (default)
     Progress Slider       follows Progress (%); animate it 0 to 100
     Loop A-B-A (ping-pong) goes back and forth between the two images
     Loop A-B (repeat)     repeats source to target
   Hold Source / Hold Target (frames) set the rest between loops.

If the source is a full-frame plate rather than a cut-out, Composite: Auto
draws the morph over the original frame.


STYLES
------
  Energy Core            heat creeps in, tilted orbit arcs wrap the shape,
                         light dashes stream past, it collapses to a white
                         core, flashes, and the target opens out of the core
  Cyber Hologram         a scan beam rebuilds the shape cell by cell, with
                         glitch slices, RGB split, scanlines and a HUD ring
  Flame                  fire rises from the edges, the body chars and glows,
                         embers fly off
  Lightning              bolts crawl over the edge and branch out
  Ash Dissolve           a burn front eats the source into drifting embers,
                         a second front builds the target from motes
  Anime Energy (2D)      flat cel version with drawn arcs, speed lines and a
                         one-frame impact frame
  Anime Flame (2D)       drawn flame tongues with ink, the body in fire bands
  Anime Lightning (2D)   bold drawn bolts with ink and an impact frame
  Anime Smoke Poof (2D)  a drawn smoke burst hides the swap and clears

The realistic styles glow and bloom; the 2D styles use flat bands and ink only.


TIMING (POSE TO POSE)
---------------------
Timing Preset: Anime Snap, Snappy Hit, Heavy Wind-Up, Soft Morph, Whip, Pop,
Bounce Settle, Slow Reveal or Linear. Anticipation, Overshoot and Settle
Wobbles scale the preset; Ease and Favor shift it. Charge Length and Cool
Length set the heat-up and settle. Smear adds echoes on the fastest frames.
Drawings On holds each drawing for 1, 2 or 3 frames (Style Default: 1s for
realistic, 2s for anime).


TARGET AND SHAPE
----------------
If No Target: Mirror Source, Energy Orb or Same Source.
Target Fit: As Is (layer space), Centre on Source or Fit to Source Size, then
Target Offset, Scale and Rotation.
Core Roundness, Spin (turns), Pop and Edge Break-Up shape the morph itself.


PARTICLE OVERLAY
----------------
Turn on Particle Overlay On for a full particle system over the style's own FX:
where it emits from and when, count, size and size over life, speed,
direction, spread, gravity, drag, turbulence, life, shape (dot, streak, star,
square, ring, ember, cel dot, cel star), colour ramp or source pixels, glow,
opacity, blend, twinkle and trails.


3D CARD
-------
Turn on 3D Card On to put the morph on a card in comp space, seen through the
comp camera (Use Comp Camera) or the Lens setting. Tilt, roll and move the
card; Flip During Morph turns it over like a coin, and the back face shows the
target the right way round. Particles with Depth Spread pass in front of and
behind the card.


LOOK AND OUTPUT
---------------
Palette, Intensity, Glow, Flash, Bloom, FX Amount, FX Size, FX Speed, Wind /
Streak Angle, HUD Ring, Grain and Seed. The Anime 2D group sets Glow Bands,
Line Boil, Ink Width and Impact Frames.
Output: Final, FX Only, Morph Only (no FX) or Shape Matte.


GOOD TO KNOW
------------
* At Progress 0 the layer is returned untouched; at 100 it is the target.
* Sizes follow the comp resolution, so Half and Quarter preview match Full.
* In Auto and the loops the effect follows comp time, so nothing needs
  animating by hand.
```

## How it works (developer notes)

Effect: **ZT Weapon Morph** · match name `Zink ZT Weapon Morph` · category **Zink Tools**.
It is keyless and works as soon as it is installed. It makes no network calls.

It morphs the layer it is applied to into another layer, the **Target Layer**, under covering VFX. A gun charges up, collapses into a glowing core, flashes, and opens out as a sword. The shape really flows from one silhouette to the other; it is not a crossfade. Both images' own pixels are carried through the warp, and the VFX hide the moment of change.

## Use it in 4 steps

1. Put both images in the comp: for example a gun and a sword, each cut out with alpha.
   - Hide the target layer by turning its eye off. The effect still reads it.
2. Apply **ZT Weapon Morph** to the source layer and pick the other layer as **Target Layer**.
3. Pick a **Style**.
4. Timing:
   - **Auto (once)** (the default) plays the morph from **Start Time (sec)** over **Duration (sec)**.
   - **Progress Slider** follows the **Progress (%)** slider. Keyframe it 0 → 100.
   - **Loop A-B-A (ping-pong)** ping-pongs between the two images forever.
   - **Loop A-B (repeat)** repeats source → target.

   **Hold Source / Hold Target (frames)** set the rest between loops.

If the source is a full-frame plate rather than a cut-out, **Composite: Auto** draws the morph over the original frame. **Morph on Transparent** keeps only the morph and its FX.

## Styles

| Style | What covers the change |
|---|---|
| Energy Core | Heat creeps in from the edge. Thick tilted orbit arcs wrap the shape, half of each hidden behind it. Light dashes stream past and the shape collapses into a white core. A flash goes off, then the target opens out of the core. This matches the reference morph. |
| Cyber Hologram | Each cell of the grid rebuilds as a scan beam sweeps over it. Adds glitch slices, RGB split, scanlines and a HUD ring. |
| Flame | Fire rises from the edges (black-body colour), the body chars and glows amber, and embers fly off. |
| Lightning | Bolts crawl over the edge and branch out, with crackle veins inside the shape. |
| Ash Dissolve | A burn front eats the source into embers that drift on the wind. A second front builds the target out of motes. |
| Anime Energy (2D) | Flat cel version of Energy: banded glow, drawn speed lines and arcs, and a hard flash with a 1-frame impact frame. |
| Anime Flame (2D) | Drawn teardrop flame tongues with ink, the body in flat fire bands. |
| Anime Lightning (2D) | Bold drawn bolts (ink, colour band, white core) and an impact frame. |
| Anime Smoke Poof (2D) | A drawn anime smoke burst hides the swap, then clears to show the target. |

The realistic styles render light in HDR: a three-scale bloom, spill past white, a soft roll-off and grain. The 2D styles use flat bands and ink only, with no soft glow.

## Timing (Pose to Pose)

- **Timing Preset**: Anime Snap, Snappy Hit, Heavy Wind-Up, Soft Morph, Whip, Pop, Bounce Settle, Slow Reveal, Linear (no ease). Each sets anticipation, ease, overshoot and settle.
- **Anticipation / Overshoot / Settle Wobbles (%)** scale that preset. 100% is the preset as designed.
- **Ease (+/-)** adjusts the easing, and **Favor (Source to Target)** shifts it towards either pose.
- **Charge Length / Cool Length (%)** set how long the heat-up and the settle take.
- **Smear (%)** adds smear echoes on the fastest frames.
- **Drawings On**:
  - **Style Default** picks 1s for realistic styles and 2s for anime.
  - **On 1s / On 2s / On 3s** hold each drawing for that many frames at 24 fps.

## Target Placement and Morph Shape

**If No Target** controls what happens with no target set:
- **Mirror Source** morphs into a flipped copy of the source.
- **Energy Orb** bursts into a glowing orb.
- **Same Source** morphs into itself, so only the FX show.

**Target Fit** places the target:
- **As Is (layer space)** leaves it where it sits in the comp.
- **Centre on Source** centres it on the source.
- **Fit to Source Size** centres it and scales it to the source's size.

The **Target Offset**, **Scale** and **Rotation** controls adjust its placement further.

**Core Roundness** sets how round the shape gets mid-morph. **Spin (turns)** spins it as it morphs. **Pop** adds a burst of size at the swap, and **Edge Break-Up** adds noise to the hot edge.

## Particle Overlay

Turn on **Particle Overlay On** for a full particle system on top of the style's own FX.

- Emission:
  - **Emit From**: the morph edge, the inside of the shape, the core, or the source or target edge.
  - **Emit When**: around the flash, the whole morph, the charge, the cool, or always.
  - **Particle Count**.
- Size:
  - **Particle Size (px)** and **Size Variation (%)**.
  - **Size over Life** curve.
- Motion:
  - **Particle Speed (px/sec)** and **Speed Variation (%)**.
  - **Direction**, **Spread (deg)** and **Push from Edge (%)**.
  - **Gravity (px/sec2)**, **Drag**, **Turbulence (px)** and **Turbulence Scale (px)**.
- Life: **Life (sec)** and **Life Variation (%)**.
- Look:
  - **Particle Shape**: Soft Dot, Spark Streak, Star, Square Bit, Ring, Ember Flake, Cel Dot (2D), Cel Star (2D).
  - **Particle Colour**: Style Colours, Start to End, or Source Pixels. **Start Colour** and **End Colour** set the ramp.
  - **Particle Glow (%)**, **Particle Opacity (%)**, **Particle Blend** and **Twinkle (%)**.
  - **Trail Length (%)**.
- 3D: **Depth Spread (px, 3D)** gives particles depth on the 3D card.
- **Particle Seed** gives a different particle layout.

The particles are computed in closed form at each time, so scrubbing and multi-frame rendering always give the same picture.

## 3D Card

Turn on **3D Card On** to render the morph on a card in comp space.
- The card is seen through the comp camera when **Use Comp Camera** is on and the comp has a camera. Otherwise the **Lens** setting applies.
- **Card Pivot**, **Card Z**, **Tilt X**, **Tilt Y** and **Card Roll** place the card.
- **Flip During Morph (deg)** turns the card over during the move. The back face shows the target the right way round, like the two faces of a coin.
- **Tumble During Morph (deg)** rocks the card about its X axis.
- Particles with a depth spread pass behind and in front of the card.

## Look and Output

- **Palette**: Style Colours, Violet, Cyan, Gold, Crimson, Emerald, White, or Custom.
- **Intensity, Glow, Flash, Bloom (%)**.
- **FX Amount, FX Size, FX Speed (%)**.
- **Wind / Streak Angle**.
- **HUD Ring** on or off.
- **Grain (%)**.
- **Seed**.

The **Anime 2D** group sets the anime styles:
- **Glow Bands**.
- **Line Boil (%)** and **Ink Width (%)**.
- **Impact Frames**: how many black-and-white frames play at the flash.

**Output** choices:
- **Final**.
- **FX Only**: for a separate glow pass.
- **Morph Only (no FX)**: the shape without FX.
- **Shape Matte**.

## Notes

- At Progress 0 the layer is returned untouched, bit for bit. At 100 the result is the target as placed.
- All pixel sizes follow the comp's resolution, so Half and Quarter resolution match Full.
- In Auto and the loops the effect follows comp time, so nothing needs keyframing.
