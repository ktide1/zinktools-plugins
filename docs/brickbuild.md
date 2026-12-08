# ZT Brick Build

ZT Brick Build rebuilds footage or a character out of plastic toy bricks with real studs, merged brick lengths and a toy brick palette, seen from the top or as a brick wall. Keyframe Build Progress and the bricks drop in one by one with a bounce, or keyframe Burst to blow them apart.

| | |
|---|---|
| Category in AE | Effect > Zink Stylize |
| Released | 2026-11-26 |
| Source | [`src/ZT_BrickBuild.cpp`](../src/ZT_BrickBuild.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_BrickBuild
```

Result: `build/out/Release/ZT_BrickBuild.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_BrickBuild
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT BRICK BUILD
--------------

Rebuilds footage or a cut-out character out of plastic toy bricks, then animates
the build. Bricks drop in one at a time, bounce and settle with their studs
catching the light, or burst apart from a point. It is under Zink Stylize.

It is not a mosaic filter. Same-coloured neighbouring cells are merged into real
bricks (1x1 up to 1x4 and 2x2), the seams are staggered the way a real build is,
and every brick is shaded as moulded plastic, with bevelled edges, dark seams and
studs that cast small shadows.

---

ZT BRICK BUILD (ZINK ZT BRICK BUILD)
------------------------------------

USE IT IN 3 STEPS
-----------------

1. Apply it to footage, or to a character layer with alpha.
2. Pick a View and a Stud Size (px). About 24 at 1080p reads well; go
   smaller for more detail.
3. Keyframe Build Progress from 0 to 100 to build it, or Burst from 0 to
   100 to blow it apart.

CONTROLS
--------

| # | Control | What it does |
|---|---|---|
| 1 | View | Top-Down Studs: looking down on a baseplate. Brick Wall: side-on bricks in running bond, with studs on any brick that has nothing on top of it. |
| 2 | Stud Size (px) | One stud cell, in 1080p pixels. Brick Wall cells are 1.2 studs tall, the real brick proportion. |
| 3 | Bricks | 1x1 Only, Mixed Lengths (1x1 to 1x4, vertical runs too in the top view), Mixed + 2x2 (adds 2x2 in the top view; adds 1x6 and 1x8 in the wall view). |
| 4 | Palette | Toy Brick Classic (43 typical toy-brick plastics), Footage Colours (cut from the frame), Pastel, Greyscale. Matching is nearest colour in OKLab. |
| 5 | Colour Count | How many colours Footage Colours may use. |
| 6 | Dither | Ordered dither between the two nearest palette colours. Off by default. |
| 7 | Alpha Threshold | A cell needs at least this much coverage to get a brick. A character builds as a character. |
| 9 | Light Angle | Where the light comes from (0 = top). Drives the stud highlights, bevels, cast shadows and drop shadows. |
| 10 | Stud Highlight | Contrast of the studs: highlight crescent, shadowed side, cast shadow. |
| 11 | Bevel | Rounded brick edges. |
| 12 | Gloss | Sharp specular on edges and studs, plus a soft sheen across each brick. |
| 13 | Gap Shadow | How dark the seams between bricks are. |
| 14 | Ambient Occlusion | Darkening into seams and around studs, and the shadow the bricks cast on the baseplate. |
| 15 | Wear | Small per-brick colour variation and faint scuffs. Seeded. |
| 18 | Build Progress | 0 = no bricks, 100 = complete and still. A placed brick never leaves as this rises. |
| 19 | Build Order | Bottom Up, Top Down, Random, Centre Out, Wipe. Bricks arrive at an even rate whatever the order. |
| 20 | Wipe Angle | Direction the Wipe order travels (90 = left to right). |
| 21 | Drop Height (px) | How far above its spot each brick starts. |
| 22 | Drop Duration | How much of the progress range one brick's fall takes. Longer means more bricks in the air at once. |
| 23 | Bounce | Two small bounces on landing. 0 = lands dead. |
| 24 | Shadow While Falling | The shadow each falling brick throws on its landing spot: faint and soft while high, darker and tighter as it comes down. |
| 27 | Burst | Bricks fly off from Burst Centre, nearest first, then fall and fade. 100 = all gone. |
| 28 | Burst Centre | Where the burst starts. |
| 29 | Burst Force | How hard they are thrown. |
| 30 | Spin | How much they tumble. |
| 31 | Gravity | How fast they fall away. |
| 33 | Baseplate | What shows where there is no brick: None (transparent, cast shadows kept as alpha), Green Baseplate, Grey Baseplate, Keep Footage (the source, so the bricks build over the footage). |
| 34 | Seed | Layout variation, build jitter, wear, burst directions. |

The numbers are the parameter indices (0 is the input; 8, 16, 17, 25, 26 and 32
are the topic open and close markers for Plastic, Build and Burst Apart).

TIPS
----

- For a character: put it on the cut-out layer, use Baseplate None and
  composite it over anything. The brick shadows stay as alpha.
- For footage turning into bricks: Keep Footage, Wipe or Centre Out,
  and keyframe Build Progress.
- A build followed by a burst: keyframe Build Progress 0 to 100, hold, then
  Burst 0 to 100.
- Shading off (Stud Highlight, Bevel, Gloss, Gap Shadow, Ambient Occlusion, Wear
  all 0) gives flat cells in exact palette colours, if you want a clean brick
  mosaic for further grading.

WHAT IT DOES NOT DO
-------------------

- The layout is worked out from each frame. On moving footage the colours and
  the brick merges change from frame to frame, the way any per-frame mosaic
  does. It is steadiest on held frames, slow footage, or a still character.
- Footage Colours is cut per frame, so it can shift slightly over a shot.
  The fixed palettes do not.
- It draws within the layer bounds. Bursting bricks that leave the layer are
  cut off; precompose into a bigger comp if they need to fly further.
- It is a 2D picture of bricks, with no camera. The top-down drop and the burst
  suggest height with scale and shadows, and the wall view shows no top faces.
- Burst bricks pass through each other and do not land.
- At small stud sizes the picture is only as readable as the cell grid allows.
  Thin line art disappears below about 30 studs across a face.
- 8-bpc.

---
```


### Install - Windows

```text
ZT Brick Build
==============

ZT Brick Build rebuilds footage or a character out of plastic toy bricks with real studs, merged brick lengths and a toy brick palette, then animates the build brick by brick with drops and bounces, or bursts it apart.
```

## How it works (developer notes)

Rebuilds footage or a cut-out character out of plastic toy bricks, then animates
the build. Bricks drop in one at a time, bounce and settle with their studs
catching the light, or burst apart from a point. It is under **Zink Stylize**.

It is not a mosaic filter. Same-coloured neighbouring cells are merged into real
bricks (1x1 up to 1x4 and 2x2), the seams are staggered the way a real build is,
and every brick is shaded as moulded plastic, with bevelled edges, dark seams and
studs that cast small shadows.

---

## ZT Brick Build (`Zink ZT Brick Build`)

### Use it in 3 steps

1. Apply it to footage, or to a character layer with alpha.
2. Pick a **View** and a **Stud Size (px)**. About 24 at 1080p reads well; go
   smaller for more detail.
3. Keyframe **Build Progress** from 0 to 100 to build it, or **Burst** from 0 to
   100 to blow it apart.

### Controls

| # | Control | What it does |
|---|---|---|
| 1 | View | **Top-Down Studs**: looking down on a baseplate. **Brick Wall**: side-on bricks in running bond, with studs on any brick that has nothing on top of it. |
| 2 | Stud Size (px) | One stud cell, in 1080p pixels. Brick Wall cells are 1.2 studs tall, the real brick proportion. |
| 3 | Bricks | **1x1 Only**, **Mixed Lengths** (1x1 to 1x4, vertical runs too in the top view), **Mixed + 2x2** (adds 2x2 in the top view; adds 1x6 and 1x8 in the wall view). |
| 4 | Palette | **Toy Brick Classic** (43 typical toy-brick plastics), **Footage Colours** (cut from the frame), **Pastel**, **Greyscale**. Matching is nearest colour in OKLab. |
| 5 | Colour Count | How many colours **Footage Colours** may use. |
| 6 | Dither | Ordered dither between the two nearest palette colours. Off by default. |
| 7 | Alpha Threshold | A cell needs at least this much coverage to get a brick. A character builds as a character. |
| 9 | Light Angle | Where the light comes from (0 = top). Drives the stud highlights, bevels, cast shadows and drop shadows. |
| 10 | Stud Highlight | Contrast of the studs: highlight crescent, shadowed side, cast shadow. |
| 11 | Bevel | Rounded brick edges. |
| 12 | Gloss | Sharp specular on edges and studs, plus a soft sheen across each brick. |
| 13 | Gap Shadow | How dark the seams between bricks are. |
| 14 | Ambient Occlusion | Darkening into seams and around studs, and the shadow the bricks cast on the baseplate. |
| 15 | Wear | Small per-brick colour variation and faint scuffs. Seeded. |
| 18 | Build Progress | 0 = no bricks, 100 = complete and still. A placed brick never leaves as this rises. |
| 19 | Build Order | **Bottom Up**, **Top Down**, **Random**, **Centre Out**, **Wipe**. Bricks arrive at an even rate whatever the order. |
| 20 | Wipe Angle | Direction the **Wipe** order travels (90 = left to right). |
| 21 | Drop Height (px) | How far above its spot each brick starts. |
| 22 | Drop Duration | How much of the progress range one brick's fall takes. Longer means more bricks in the air at once. |
| 23 | Bounce | Two small bounces on landing. 0 = lands dead. |
| 24 | Shadow While Falling | The shadow each falling brick throws on its landing spot: faint and soft while high, darker and tighter as it comes down. |
| 27 | Burst | Bricks fly off from **Burst Centre**, nearest first, then fall and fade. 100 = all gone. |
| 28 | Burst Centre | Where the burst starts. |
| 29 | Burst Force | How hard they are thrown. |
| 30 | Spin | How much they tumble. |
| 31 | Gravity | How fast they fall away. |
| 33 | Baseplate | What shows where there is no brick: **None** (transparent, cast shadows kept as alpha), **Green Baseplate**, **Grey Baseplate**, **Keep Footage** (the source, so the bricks build over the footage). |
| 34 | Seed | Layout variation, build jitter, wear, burst directions. |

The numbers are the parameter indices (0 is the input; 8, 16, 17, 25, 26 and 32
are the topic open and close markers for **Plastic**, **Build** and **Burst Apart**).

### Tips

- For a character: put it on the cut-out layer, use **Baseplate None** and
  composite it over anything. The brick shadows stay as alpha.
- For footage turning into bricks: **Keep Footage**, **Wipe** or **Centre Out**,
  and keyframe Build Progress.
- A build followed by a burst: keyframe Build Progress 0 to 100, hold, then
  Burst 0 to 100.
- Shading off (Stud Highlight, Bevel, Gloss, Gap Shadow, Ambient Occlusion, Wear
  all 0) gives flat cells in exact palette colours, if you want a clean brick
  mosaic for further grading.

### What it does not do

- The layout is worked out from each frame. On moving footage the colours and
  the brick merges change from frame to frame, the way any per-frame mosaic
  does. It is steadiest on held frames, slow footage, or a still character.
- **Footage Colours** is cut per frame, so it can shift slightly over a shot.
  The fixed palettes do not.
- It draws within the layer bounds. Bursting bricks that leave the layer are
  cut off; precompose into a bigger comp if they need to fly further.
- It is a 2D picture of bricks, with no camera. The top-down drop and the burst
  suggest height with scale and shadows, and the wall view shows no top faces.
- Burst bricks pass through each other and do not land.
- At small stud sizes the picture is only as readable as the cell grid allows.
  Thin line art disappears below about 30 studs across a face.
- 8-bpc.

---

## Verification (2026-11-26)

- Offline preview `tests\brickbuild_preview.cpp`: 10 guards pass. Progress 0
  matches the baseplate alone byte for byte. Progress 100 places every brick and
  does not change with the drop settings. No placed brick leaves across 201
  progress steps x 5 orders x 2 views. Bricks sit exactly where coverage reaches
  Alpha Threshold, and empty areas are fully transparent. Two renders are
  identical. With shading off every opaque pixel is an exact palette colour (4
  palettes x 2 views, dither on). Footage Colours keeps to Colour Count, merged
  bricks tile the grid, and Burst 100 leaves nothing.
- Speed: 1920x1080 at stud 16, layout plus render, about 20 ms complete,
  mid-build or mid-burst on this machine.
- Sheets viewed in `tests\plates\brickbuild\`: `brick_views.png` (4 sources x
  both views), `brick_looks.png`, `brick_palettes.png`, `brick_build_top.png`,
  `brick_build_wall.png`, `brick_build_wipe_footage.png`, `brick_burst.png`,
  `brick_burst_close.png`, `brick_crops_2x.png`, `brick_1080_top.png`,
  `brick_1080_wall.png`.
- A scratch host load of the built `.aex` ((local test file)):
  flags match the PiPL, 34 params declared in order, the output matches the
  header pixel for pixel, and Half resolution renders.
- It has not run inside After Effects.
