# ZT Element Slash

Elemental sword slashes for After Effects: a razor-thin blade cut with a wake of water, fire, wind, lightning, ice, light, dark energy, blood, ink or petals that curls, sprays and fades. Pick Element, Look (2D Cel or Real) and Shape (arc, crescent, thrust, spin, cross, a two-point path or a followed point), then set Start Time on the hit. Separate core, body, spray and glow passes and the comp 3D camera are supported.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-12-05 |
| Source | [`src/ZT_ElementSlash.cpp`](../src/ZT_ElementSlash.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_ElementSlash
```

Result: `build/out/Release/ZT_ElementSlash.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_ElementSlash
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Element Slash
================

Elemental sword slashes: a razor-thin blade cut with a wake of water, fire, wind, lightning, ice, light, dark energy, blood, ink or petals that curls, sprays and fades, drawn as 2D cel animation or as a realistic pass.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  HOW TO USE.txt           how to set up a slash
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Element Slash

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
ZT Element Slash - how to use
=============================

The blade cuts along a path with a thin razor core. Behind it a wake of layered
sheets grows, curls, peels off, throws spray and fades. It is drawn as a 3D
ribbon, so it can tilt into depth and it follows the comp camera.

Elements: Water, Fire, Wind, Lightning, Ice, Light, Dark, Blood, Ink, Petal
Looks:    2D Cel (crisp drawings held on 2s) or Real (refraction, glow, sparks)
Shapes:   Arc, Crescent, Thrust, Spin, X-Cross, Two-Point Path, Follow Point


SET UP A SLASH IN 4 STEPS
-------------------------
1. Put the effect on your shot layer. To blend it yourself, put it on a solid
   and set Composite to Effect Only.

2. Pick Element, Look and Shape. Move Position onto the swing, set Size to the
   reach of the sword and turn Angle to match the swing.

3. Set Start Time to the frame of the hit. Duration covers the whole slash:
   wind-up, strike, linger and fade. To time it by hand instead, set Timing
   Mode to Progress and keyframe Progress from 0 to 100.

4. Shape the wake. Sheet Width and Sheet Layers set how much water (or fire,
   or smoke) the blade drags. Curls, Droplets, Mist / Spray and Impact Burst
   set what breaks off it. Tilt lays the slash into depth.


GOOD STARTING POINTS
--------------------
Manga panel water cut     Water, 2D Cel, Crescent, Sheet Layers 4 to 5
Realistic water           Water, Real, Arc
Fire sword                Fire, Real, Arc, Glow 120 %, Exposure +0.5
Stab or lunge             any element, Thrust
Spin attack               Spin, Arc Span 300 to 340
Cross cut                 X-Cross
Cut between two points    Two-Point Path, move Point A and Point B, adjust Bend
Cut that follows a sword  Follow Point: paste a track onto Follow Point;
                          Follow Trail sets how long the trail stays
Cursed blade              Dark, Real
Brush cut                 Ink, 2D Cel

In 2D Cel, Cel Drawings sets the hold: on 1s, 2s (default), 3s or every frame.
Use Comp Camera makes the slash follow a 3D camera in the comp.
Depth pushes the slash toward or away from the camera.


COMPOSITING IN STAGES
---------------------
Output gives one pass at a time. Duplicate the layer once per pass and set
Composite to Effect Only on each copy:
  Body Only    the sheets (Normal; under the character if the cut goes behind)
  Spray Only   droplets, embers, shards, petals (Normal, over the character)
  Core Only    the razor line (Add or Screen)
  Glow Only    the bloom (Add, grade it on its own)
Effect Only output is premultiplied, so the passes stack cleanly.


GOOD TO KNOW
------------
* It does not track the sword for you. Track it first, then feed the track
  into Follow Point or Point A / Point B.
* For a cut that wraps behind a character, put the Body pass under a cut-out
  copy of the character.
* The Real look bends only the layer the effect sits on. To bend the whole
  shot, apply it to an adjustment layer or a precomp of the shot.
* Lightning and Light glow, so they look strongest on mid to dark shots. On a
  white page, use 2D Cel.
```

## How it works (developer notes)

An elemental sword slash for After Effects. The blade cuts along a path with a thin razor core.
Behind it, a wake of layered sheets grows, curls, peels off, throws spray and dissolves. It is
drawn as a swept 3D ribbon, so it tilts in depth and follows the comp camera.

- **Effect:** `Effect > Zink Tools > ZT Element Slash` (match name `Zink ZT Element Slash`)
- **Elements:** Water, Fire, Wind, Lightning, Ice, Light, Dark, Blood, Ink, Petal
- **Looks:** 2D Cel (crisp sakuga drawings held on 2s) or Real (refraction, Fresnel, glow, black-body sparks)
- **Shapes:** Arc, Crescent, Thrust, Spin, X-Cross, Two-Point Path, Follow Point
- Keyless: it renders as soon as it is installed. Stateless: any frame renders on its own.

## Use it in 4 steps

1. Put it on the shot layer, or on a solid with **Composite: Effect Only** if you want to blend it yourself.
2. Pick **Element**, **Look** and **Shape**. Move **Position** onto the swing, set **Size** to the
   sword's reach and turn **Angle** to match the swing direction.
3. Set **Start Time** to the frame of the hit. **Duration** covers the whole slash: anticipation,
   strike (about the first quarter), linger, then dissipation. To time it by hand, set
   **Timing Mode: Progress** and keyframe **Progress** from 0 to 100.
4. Shape the wake. **Sheet Width** and **Sheet Layers** set how much water the blade drags.
   **Curls**, **Droplets**, **Mist / Spray** and **Impact Burst** set what breaks off it.
   **Tilt** lays the slash into depth.

## Which settings for which shot

| Shot | Settings |
|---|---|
| Manga / Flowing Waters panel | Water, 2D Cel, Crescent, Sheet Layers 4-5, Speed Lines 100-150 % |
| Anime fight, realistic water | Water, Real, Arc, Refraction 100 %, Mist 100-150 % |
| Fire sword | Fire, Real, Arc, Glow 120 %, Exposure +0.5 |
| Stab or lunge | any element, Thrust (coiled helix plus a parallel-line burst at the tip) |
| Spin attack | Spin, Arc Span 300-340 |
| Cross cut | X-Cross |
| Slash between two characters | Two-Point Path: put Point A and Point B on them, then adjust Bend |
| Slash that follows a tracked sword tip | Follow Point: link or paste the track onto **Follow Point**. **Follow Trail** sets how much of the trail stays visible |
| Dark or cursed blade | Dark, Real |
| Gore hit | Blood, Real, Impact Burst 150 % |
| Sumi-e brush cut | Ink, 2D Cel |
| Petal blade | Petal, Real, Droplets 150 % |

- In 2D Cel, **Cel Drawings** sets the hold: on 1s, 2s (default) or 3s, or every comp frame.
- The 3D camera is used when **Use Comp Camera** is on and the comp has one.
- **Depth** pushes the slash toward or away from the camera.

## Compositing it in stages

**Output** gives one pass at a time. Duplicate the layer once for each pass, then set
**Composite: Effect Only** on each copy:

1. **Body Only:** the sheets. Use Normal blend, under the character if the cut goes behind them.
2. **Spray Only:** droplets, embers, shards and petals. Use Normal, over the character.
3. **Core Only:** the razor line. Use Add or Screen.
4. **Glow Only:** emission bloom. Use Add, and grade it separately.

Effect Only output is premultiplied, so it stacks cleanly.

## What it doesn't do

- It doesn't track the sword. Use a tracker, then feed the result into Follow Point or Point A / B.
- It doesn't roto your character. For a cut that wraps behind someone, put the Body pass under a
  roto'd copy of the character.
- Real-look water refracts only the layer the effect is on. It can't see layers below it unless
  you apply the effect to an adjustment layer or a precomp of the shot.
- Lightning and Light are additive and look strongest on mid-to-dark plates. On a white page,
  use 2D Cel.

## How it was checked

- `tests/elementslash_preview.cpp` renders every element in both looks, all shapes, frame strips,
  every pass and Half resolution, on three plates (colour anime, dark manga, white manga page).
  `tests/elementslash_sheets.py` makes the contact sheets, including
  `compare_reference_vs_plugin.png` beside the Flowing Waters panel.
  Guards: every element changes the picture; every shape draws; an edge-on tilt collapses;
  progress 0 and 1 are exact passthroughs; no black or white frames; Half vs Full is within
  7/255; Effect Only is premultiplied; every pass has content; renders are deterministic.
- `tests/elementslash_host_test.cpp` loads the built `ZT_ElementSlash.aex` from a clean folder
  through a minimal AE host. Checks: flags 6 / 134217730 and version 524291; 49 params; the
  default render matches the header bit for bit, with every pixel written; passthroughs;
  all 20 element/look combinations and all 7 shapes draw; Half res is within 7/255;
  Effect Only is premultiplied; each pass has content; Follow Point reads its trail and checks
  every checkout back in.
- Not yet seen inside After Effects itself.

## Build

```powershell
cmake -S elementslash -B build_elementslash -G "Visual Studio 17 2022" -A x64
cmake --build build_elementslash --config Release
build_elementslash\Release\elementslash_preview.exe tests\elementslash_out tests\plates\elementslash all
python tests\elementslash_sheets.py tests\elementslash_out
build_elementslash\Release\elementslash_host_test.exe <staged folder>\ZT_ElementSlash.aex
```

**Files:** `ZTFX_ElementSlash.h` (the renderer, shared with the tests), `ZT_ElementSlash.cpp`
(the AE wrapper) and `ZT_ElementSlash.rc` (generated with `gen_pipl.ps1 -Only ZT_ElementSlash`).
