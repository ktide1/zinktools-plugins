# ZT Clash Storm

ZT Clash Storm draws a manga exchange of blows between two points: fat ink crescents, wind lines, barbs, black sparks and white contact bursts that wrap both fighters, redrawn on twos. Place Fighter A and Fighter B, keyframe Fury, and choose black ink on paper or white ink on black.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-11-26 |
| Source | [`src/ZT_ClashStorm.cpp`](../src/ZT_ClashStorm.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_ClashStorm
```

Result: `build/out/Release/ZT_ClashStorm.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_ClashStorm
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT CLASH STORM
--------------

Two fighters trading blows too fast to see, drawn as a manga panel that moves:
fat brush crescents, wind lines, barbs, hatch patches, black sparks, shards and
white contact bursts. Effect menu: Zink Manga > ZT Clash Storm.
Match name Zink ZT Clash Storm.



USE IT IN 4 STEPS
-----------------

1. Apply it to the shot (or an adjustment layer above it).
2. Put Fighter A and Fighter B on the two characters.
3. Set Storm Size so the arcs wrap both of them (70% fills a 16:9 frame).
4. Keyframe Fury 0 -> 100 -> 0 across the exchange.


CONTROLS
--------

  Fury                         Master amount. 0 is an exact passthrough.
  Fighter A / B                Blows land between and around these two points.
  Storm Size                   Radius of the storm, % of layer height. Brush width scales with it.
  Slashes On Screen            How many cuts are alive at once.
  Slash Life (frames)          How long one cut lasts: tip shoots out, fills in, tail eats it.
  Drawn FPS                    Hold clock. 12 in a 24 fps comp = drawn on twos.
  Brush Thickness, Arc Sweep, Arc Squash Shape of the crescents.
  Straight Cuts                Share of hits that are straight slashes instead of arcs.
  Split Highlights             White split line inside the fat strokes.
  Barbs, Wind Lines, Contact Bursts, Sparks And Shards Amount of each detail.
  Boil                         How much each hold is redrawn.
  Style                        Black Ink On Paper, or White Ink On Black (colours swapped).
  Ink Colour / Paper Colour    The two colours.
  Paper Wash                   Fades the shot toward the paper colour under the storm so ink reads.
  Composite                    Over Input, or Storm Only (alpha) for stacking.


WHAT IT DOES NOT DO
-------------------

- It does not find the fighters. You place the two points.
- It does not move, smear or shake the footage. Stack ZT Shake Studio or an
  impact frame for that.
- Strokes do not go behind the characters. Use Storm Only on a layer under a
  cutout for that.
- 8-bpc.
```


### Install - Windows

```text
ZT Clash Storm
==============

ZT Clash Storm draws a manga exchange of blows between two points: fat ink crescents, wind lines, barbs, black sparks and white contact bursts that wrap both fighters, redrawn on twos. Place Fighter A and Fighter B, keyframe Fury, and choose black ink on paper or white ink on black.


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

     Effect > Zink Manga > ZT Clash Storm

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

Two fighters trading blows too fast to see, drawn as a manga panel that moves:
fat brush crescents, wind lines, barbs, hatch patches, black sparks, shards and
white contact bursts. Effect menu: **Zink Manga > ZT Clash Storm**.
Match name `Zink ZT Clash Storm`.

Reference: `tests\plates\clashstorm\ref_manga_panel.png`.

## Use it in 4 steps

1. Apply it to the shot (or an adjustment layer above it).
2. Put **Fighter A** and **Fighter B** on the two characters.
3. Set **Storm Size** so the arcs wrap both of them (70% fills a 16:9 frame).
4. Keyframe **Fury** 0 -> 100 -> 0 across the exchange.

## Controls

| Control | What it does |
|---|---|
| Fury | Master amount. 0 is an exact passthrough. |
| Fighter A / B | Blows land between and around these two points. |
| Storm Size | Radius of the storm, % of layer height. Brush width scales with it. |
| Slashes On Screen | How many cuts are alive at once. |
| Slash Life (frames) | How long one cut lasts: tip shoots out, fills in, tail eats it. |
| Drawn FPS | Hold clock. 12 in a 24 fps comp = drawn on twos. |
| Brush Thickness, Arc Sweep, Arc Squash | Shape of the crescents. |
| Straight Cuts | Share of hits that are straight slashes instead of arcs. |
| Split Highlights | White split line inside the fat strokes. |
| Barbs, Wind Lines, Contact Bursts, Sparks And Shards | Amount of each detail. |
| Boil | How much each hold is redrawn. |
| Style | Black Ink On Paper, or White Ink On Black (colours swapped). |
| Ink Colour / Paper Colour | The two colours. |
| Paper Wash | Fades the shot toward the paper colour under the storm so ink reads. |
| Composite | Over Input, or Storm Only (alpha) for stacking. |

## What it does not do

- It does not find the fighters. You place the two points.
- It does not move, smear or shake the footage. Stack ZT Shake Studio or an
  impact frame for that.
- Strokes do not go behind the characters. Use Storm Only on a layer under a
  cutout for that.
- 8-bpc.

## How it is built

`ZTFX_ClashStorm.h` holds the whole renderer; `ZT_ClashStorm.cpp` only reads the
controls. Every hit is hashed from (seed, index), so any frame renders alone.

## Verification (2026-11-26)

- Offline preview `tests\clashstorm_preview.cpp`: 11 guards pass; pictures viewed.
- Host test `tests\clashstorm_host_test.cpp` on the built `.aex`: 9 checks pass,
  including bit-exact match with the header and Half resolution.
- 1080p frame: about 60 ms.
- Not yet run inside After Effects.
- Known gap against the reference: the arcs are rounder and more orbital than
  the panel's blocky, S-shaped masses.
