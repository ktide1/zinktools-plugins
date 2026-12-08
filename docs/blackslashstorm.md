# ZT Black Slash Storm

ZT Black Slash Storm builds clean vector slashes the way you would from shape layers: tapered ink crescents placed by eight Styles, with a gap between layers, clipped highlights, barbs and echo lines. Set Shape Layers, shape each stroke with length, thickness, taper, curve and waves, then keyframe Progress or let it loop.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-11-26 |
| Source | [`src/ZT_BlackSlashStorm.cpp`](../src/ZT_BlackSlashStorm.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_BlackSlashStorm
```

Result: `build/out/Release/ZT_BlackSlashStorm.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_BlackSlashStorm
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT BLACK SLASH STORM
--------------------

Automated shape-layer slashes: a few clean tapered crescents placed by a Style,
with barbs, echo lines, highlights and waves. Flat fills only. It is built the
way ZT Anime Smoke is, for cuts instead of smoke.

After Effects menu: Zink Manga > ZT Black Slash Storm. Match name
Zink ZT Black Slash Storm.


USE IT IN 4 STEPS
-----------------

1. Apply it to the shot (or an adjustment layer above it).
2. Pick a Style and put Center where the exchange happens.
3. Set Shape Layers, then shape the slashes with Scale, Thickness, Curve
   and Tip Taper.
4. Leave Auto Progress on for a looping storm, or turn it off and keyframe
   Progress 0 to 100 to draw the slashes on and wipe them off by hand.


STYLES
------

  Cross Exchange                     Two families of crescents crossing in an X.
  Orbit Ring                         Arcs wrapping round the centre.
  Fan Flurry                         A fan of cuts from one side.
  Parallel Barrage                   Parallel cuts stacked across the frame, alternating direction.
  Spiral Arms                        Arms curling in toward the centre.
  S-Curve Pass                       Long S-curves passing each other.
  Crescent Stack                     Crescents stacked like a rising moon.
  Starburst                          Straight cuts thrown out from the centre.


CONTROLS
--------

  Center, Scale, Rotation            Where the whole arrangement sits, how big, which way it faces.
  Shape Layers                       How many slashes, 1 to 12.
  Progress                           One slash's life by hand: tip runs out, stroke fills, tail eats it. 0 and 100 are empty.
  Auto Progress, Slash Duration      Loops every slash's life on its own.
  Layer Stagger                      0 = all slashes together, 100 = one after another.
  Slash Length, Thickness, Tip Taper Size and sharpness of each slash.
  Curve, S Curve                     Scales the Style's own bend (negative flips it); adds an S bend.
  Crescent                           0 = band centred on its path, 100 = moon shape bulging to the outside.
  Spread, Layer Spacing              Angle and distance between the slashes.
  Variation                          The only randomness. 0 = perfectly regular.
  Barbs, Barb Size                   Clean teeth along the outer edge, evenly spaced. 0 = none.
  Echo Lines, Echo Spacing           Thin lines riding beside each slash. 0 = none.
  Highlight                          A lighter band clipped inside each slash. 0 = none.
  Layer Gap                          Paper-coloured gap around each slash so overlaps read as separate layers.
  Wave Type, Height, Width, Speed    A coherent wave bending the strokes. None = rigid.
  Slash Fill, Highlight And Gap Fill The two colours.
  Paper Wash                         Fades the shot toward the second colour under the slashes.
  Shape FPS                          Hold clock for the redraw: Comp, 24, 12, 8 or 6.
  Composite                          Over Input, Slashes Only (alpha), or Debug Shapes (one colour per shape layer).


WHAT IT DOES NOT DO
-------------------

- It does not create real After Effects shape layers. The slashes are drawn by
  the effect, so you edit them with these controls and not with the pen tool.
- It does not find the fighters. You place Center.
- No sparks, shards, hatching or bursts. ZT Clash Storm has those.
- Slashes do not go behind the characters. Use Slashes Only on a layer under a
  cutout for that.
- 8-bpc.


HOW IT DIFFERS FROM ZT CLASH STORM
----------------------------------

ZT Clash Storm is a separate effect: a random stream of hits between two
fighter points, with sparks, shards, hatching and bursts, on one Fury slider.
ZT Black Slash Storm scatters nothing. You choose a Style, a number of shape
layers and the shape of each stroke.
```


### Install - Windows

```text
ZT Black Slash Storm
====================

ZT Black Slash Storm builds clean vector slashes the way you would from shape layers: tapered ink crescents placed by eight Styles, with a gap between layers, clipped highlights, barbs and echo lines. Set Shape Layers, shape each stroke with length, thickness, taper, curve and waves, then keyframe Progress or let it loop.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  HOW TO USE.txt           every parameter, plus recipes
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.
   

4. Start After Effects. The effect appears under

     Effect > Zink Manga > ZT Black Slash Storm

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

* Updating from an earlier download that asked for a code? Replace the old .aex
  with this one. "ZT Licence.aex" from that download is no longer needed - you
  can delete it.

* This plugin is Windows only. It will not run on macOS.
```

## How it works (developer notes)

Automated shape-layer slashes: a few clean tapered crescents placed by a Style,
with barbs, echo lines, highlights and waves. Flat fills only. It is built the
way ZT Anime Smoke is, for cuts instead of smoke.

After Effects menu: **Zink Manga > ZT Black Slash Storm**. Match name
`Zink ZT Black Slash Storm`.

## Use it in 4 steps

1. Apply it to the shot (or an adjustment layer above it).
2. Pick a **Style** and put **Center** where the exchange happens.
3. Set **Shape Layers**, then shape the slashes with Scale, Thickness, Curve
   and Tip Taper.
4. Leave **Auto Progress** on for a looping storm, or turn it off and keyframe
   **Progress** 0 to 100 to draw the slashes on and wipe them off by hand.

## Styles

| Style | What it builds |
|---|---|
| Cross Exchange | Two families of crescents crossing in an X. |
| Orbit Ring | Arcs wrapping round the centre. |
| Fan Flurry | A fan of cuts from one side. |
| Parallel Barrage | Parallel cuts stacked across the frame, alternating direction. |
| Spiral Arms | Arms curling in toward the centre. |
| S-Curve Pass | Long S-curves passing each other. |
| Crescent Stack | Crescents stacked like a rising moon. |
| Starburst | Straight cuts thrown out from the centre. |

## Controls

| Control | What it does |
|---|---|
| Center, Scale, Rotation | Where the whole arrangement sits, how big, which way it faces. |
| Shape Layers | How many slashes, 1 to 12. |
| Progress | One slash's life by hand: tip runs out, stroke fills, tail eats it. 0 and 100 are empty. |
| Auto Progress, Slash Duration | Loops every slash's life on its own. |
| Layer Stagger | 0 = all slashes together, 100 = one after another. |
| Slash Length, Thickness, Tip Taper | Size and sharpness of each slash. |
| Curve, S Curve | Scales the Style's own bend (negative flips it); adds an S bend. |
| Crescent | 0 = band centred on its path, 100 = moon shape bulging to the outside. |
| Spread, Layer Spacing | Angle and distance between the slashes. |
| Variation | The only randomness. 0 = perfectly regular. |
| Barbs, Barb Size | Clean teeth along the outer edge, evenly spaced. 0 = none. |
| Echo Lines, Echo Spacing | Thin lines riding beside each slash. 0 = none. |
| Highlight | A lighter band clipped inside each slash. 0 = none. |
| Layer Gap | Paper-coloured gap around each slash so overlaps read as separate layers. |
| Wave Type, Height, Width, Speed | A coherent wave bending the strokes. None = rigid. |
| Slash Fill, Highlight And Gap Fill | The two colours. |
| Paper Wash | Fades the shot toward the second colour under the slashes. |
| Shape FPS | Hold clock for the redraw: Comp, 24, 12, 8 or 6. |
| Composite | Over Input, Slashes Only (alpha), or Debug Shapes (one colour per shape layer). |

## What it does not do

- It does not create real After Effects shape layers. The slashes are drawn by
  the effect, so you edit them with these controls and not with the pen tool.
- It does not find the fighters. You place Center.
- No sparks, shards, hatching or bursts. ZT Clash Storm has those.
- Slashes do not go behind the characters. Use Slashes Only on a layer under a
  cutout for that.
- 8-bpc.

## How it differs from ZT Clash Storm

ZT Clash Storm is a separate effect: a random stream of hits between two
fighter points, with sparks, shards, hatching and bursts, on one Fury slider.
ZT Black Slash Storm scatters nothing. You choose a Style, a number of shape
layers and the shape of each stroke.

## How it is built

`ZTFX_BlackSlashStorm.h` holds the whole renderer; `ZT_BlackSlashStorm.cpp` only reads
the controls. Each slash is a closed polygon around a curved centreline, filled
with an anti-aliased scanline fill, painted back to front.

## Verification (2026-11-26)

- Offline preview `tests\blackslashstorm_preview.cpp`: 10 guards pass; sheets viewed.
- Host test `tests\blackslashstorm_host_test.cpp` on the built `.aex` (suite build
  and the static store build): 9 checks pass, including bit-exact match with
  the header and Half resolution.
- 1080p frame with 12 shape layers: about 35 ms.
- Not yet run inside After Effects.
