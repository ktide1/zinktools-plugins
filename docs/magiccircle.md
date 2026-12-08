# ZT Magic Circle

Draws ornate magic circles over your footage in 3D: 11 designs whose inner and outer rings counter-rotate, placed at any angle and following the comp camera. Seven activations (Draw On, Rune Type-In, Spin Up, Flash Ignite, Stack Rise, Shatter Out, Sword Pierce) play from a start time or a Progress slider. Choose a 2D Cel look with ink, banded glow and held drawings, or a Real look with bloom, embers, light on the footage and matched grain, plus separate passes for compositing.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-12-05 |
| Source | [`src/ZT_MagicCircle.cpp`](../src/ZT_MagicCircle.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_MagicCircle
```

Result: `build/out/Release/ZT_MagicCircle.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_MagicCircle
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Magic Circle
===============

Ornate magic circles drawn over your footage: glowing seals beside a character,
or a sword thrust through a ring. The circle sits in 3D, follows the comp
camera, and turns on with one of seven activations.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  HOW TO USE.txt           the controls in plain words
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Magic Circle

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
ZT Magic Circle - how to use
============================

Effect > Zink Tools > ZT Magic Circle


IN FOUR STEPS
-------------
1. Put the effect on your footage layer, or on an adjustment layer above it.

2. Pick a Design, a Look (2D Cel or Real) and an Activation.

3. Place the circle with Position, Z Position, Radius, Tilt X, Tilt Y and
   Rotation. Turn on Use Comp Camera and the circle follows your 3D camera.

4. Timing:
   Automatic (from Start Time)  the activation plays over Activation Length,
                                starting at Start Time. Put Start Time on a beat.
   Progress Slider              keyframe Progress from 0 to 100%.


DESIGNS
-------
Ring Stack, Pentagram Seal, Hexagram, Octagram, Heptagram, Rune Bands,
Clockwork, Compass Rose, Ornate Seal (default), Ornate Bloom, Sigil Lattice.

Line Weight makes every line heavier or finer. Rune Density adds or removes
glyphs. Seed changes the runes. The inner and outer rings turn in opposite
directions (Ring Spin, Counter Rotation).


ACTIVATIONS
-----------
Draw On        each stroke is drawn by a hot pen tip, ring by ring.
Rune Type-In   the rings appear, then the glyphs type in one by one.
Spin Up        the rings whip up to speed with motion blur, then settle.
Flash Ignite   a one-beat flash, then the circle holds.
Stack Rise     the circle's layers lift apart in 3D (Stack Height).
Shatter Out    lit cracks spread, then the pieces fly apart and fade.
Sword Pierce   a burst from the centre: a hole, cracks, a shock ring, a beam
               and an energy ball. Burst Toward sets its direction.


LOOKS
-----
2D Cel   inked like anime and manga: an ink outline, a rim in the glow colour,
         a pale core, banded glow and a flat Disc Fill. It moves in held
         drawings (Hold Drawings, default 12 fps) with a slight Line Boil.
         The Manga Ink palette knocks a busy panel back behind the circle.

Real     bright emission with bloom, embers and sparks, light cast on your
         footage (Light on Plate) and grain matched to your footage
         (Plate Grain). On bright shots the glow backs off so the circle
         never flattens the picture to white.

Palettes: Custom Colours, Arcane Blue, Royal Gold, Crimson, Violet, Emerald,
Manga Ink. Pick Custom Colours to set Line, Glow and Ink colours yourself.


OUTPUTS
-------
Composite        the finished result over the layer.
Circle Only      the circle on transparent, no footage.
Lines Pass       the strokes only.
Glow Pass        the glow and the disc fill only.
Energy Pass      the energy ball, beam and sparks only.
Light on Plate   only the light the circle casts on your footage.
Matte            a white matte of the circle, for track mattes.


GOOD TO KNOW
------------
* To put the circle behind a character, place a cut-out (roto) of the
  character on a layer above the effect.
* Light on Plate is a soft cast light, not a full relight.
* The 11 designs are built in. Seed and Rune Density give each one variations.
```

## How it works (developer notes)

Effect: **ZT Magic Circle** · match name `Zink ZT Magic Circle` · category **Zink Tools**.
Keyless: it works as soon as it is installed. It makes no network calls.

It draws ornate magic circles over a layer: glowing seals beside a character, or a sword thrust through a ring. The circle sits in 3D and follows the comp camera. Its inner and outer rings counter-rotate. It turns on with one of seven activations.

## Use it in 4 steps

1. Put the effect on your footage layer, or on an adjustment layer above it.
2. Pick a **Design**, a **Look** (2D Cel or Real) and an **Activation**.
3. Place the circle. Use **Position**, **Z Position**, **Radius** and the **Tilt X / Tilt Y / Rotation** controls. Turn on **Use Comp Camera** to have the circle follow a 3D camera.
4. Timing has two modes:
   - **Automatic (from Start Time)**: the activation plays over **Activation Length (sec)**, starting at Start Time.
   - **Progress Slider**: keyframe **Progress** from 0 to 100%.

## Designs (11)

Ring Stack · Pentagram Seal · Hexagram · Octagram · Heptagram · Rune Bands · Clockwork · Compass Rose · Ornate Seal (default) · Ornate Bloom · Sigil Lattice.

All designs are built from anti-aliased pen strokes whose widths scale with the circle. Use **Line Weight** to make lines heavier or finer. **Rune Density** adds or removes glyphs. **Seed** changes the runes.

## Activations

| Activation | What happens |
|---|---|
| Draw On | Each stroke is drawn by a hot pen tip, ring by ring. |
| Rune Type-In | Rings appear first, then the glyphs type in one by one. |
| Spin Up | The rings whip up to speed with motion blur, then settle. |
| Flash Ignite | A one-beat flash, then the circle holds. |
| Stack Rise | The four layers lift apart in 3D (**Stack Height**). |
| Shatter Out | Lit cracks spread, then the pieces fly apart and fade. |
| Sword Pierce | Burst from the centre: a hole, radial cracks, a shock ring, a beam and an energy ball. The ball travels along the circle normal; the **Burst Toward** menu sets its direction. |

## Looks

- **2D Cel**: drawn the way manga and anime are inked.
  - Lines: an ink outline, a rim in the glow colour and a pale core.
  - Glow: banded, like cel shading.
  - Disc Fill: a flat wash over the disc.
  - Motion: held drawings (**Hold Drawings (fps)**, default 12) with a slight boil (**Line Boil**).
  - Palette: the **Manga Ink** palette knocks a busy panel back behind the circle.
- **Real**: HDR emission.
  - Bloom at three sizes, highlights rolled off like film.
  - Embers and sparks.
  - Light cast on the plate.
  - Grain measured from your plate and matched.
  - On bright plates the halo and the cast light back off, so the circle never flattens the shot to white.

Palettes: Custom Colours, Arcane Blue, Royal Gold, Crimson, Violet, Emerald, Manga Ink.

## Outputs (for compositing)

| Output | Contents |
|---|---|
| Composite | The finished result over the layer. |
| Circle Only | The circle with no plate, on transparent. |
| Lines Pass | The strokes only. |
| Glow Pass | Glow and wash only. |
| Energy Pass | Energy ball, beam and sparks only. |
| Light on Plate | Only the light the circle casts on the footage. |
| Matte | A white matte of the circle, for track mattes. |

## What it does not do

- It does not cut the circle behind your character. Put a roto of the character above the effect layer to place the circle behind them.
- It does not do depth of field or object-accurate shadows. Light on Plate is a soft cast light, not a relight.
- It cannot load custom shapes. The 11 designs are built in; Seed and Rune Density vary them.
- It renders in 8 bits per channel.

## Verification done

- **Build**: built standalone (`magiccircle\CMakeLists.txt` into `build_magiccircle\`).
- **Offline harness** (`tests\magiccircle_preview.cpp`, 13 guards passing). It rendered:
  - every design in both looks, on a dark plate, a bright plate and a manga panel;
  - every activation as 8-frame strips;
  - every output;
  - comp-camera views;
  - Full vs Half resolution.
  
  The sheets were viewed beside the reference panels; the defects found were fixed and re-rendered.
- **Host test** (`tests\magiccircle_host_test.cpp`, 12 checks passing). It loads the built `.aex` and checks:
  - the PiPL flags against GlobalSetup;
  - the parameter count and the defaults;
  - that every design, activation and output renders in both looks;
  - Progress timing and Half resolution.
- **Not yet done**: it has not been opened inside After Effects.

## Build

```powershell
cmake -S magiccircle -B build_magiccircle -G "Visual Studio 17 2022" -A x64
cmake --build build_magiccircle --config Release
.\build_magiccircle\Release\magiccircle_preview.exe tests\plates\magiccircle tests\magiccircle_out
```
