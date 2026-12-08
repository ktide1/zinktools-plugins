# ZT Slosh

ZT Slosh fills a drawn bottle, glass or flask with liquid that stays level when the layer tips, piles up when the layer is shoved, then rocks and settles. It finds the inside of the drawing by itself, with fill level, colours, waves, bubbles and an extra tilt you can keyframe.

| | |
|---|---|
| Category in AE | Effect > Zink Rig |
| Released | 2026-11-26 |
| Source | [`src/ZT_Slosh.cpp`](../src/ZT_Slosh.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_Slosh
```

Result: `build/out/Release/ZT_Slosh.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_Slosh
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT SLOSH (ZINK ZT SLOSH)
------------------------

Liquid inside a drawn container: a bottle, glass, flask, potion, tank.


USE IT IN 3 STEPS
-----------------

1. Apply it to the container layer.
2. Set Fill Level and the two colours.
3. Animate the layer (position, rotation, or a parent). The liquid stays level
   when the layer tips, piles up when it is shoved, rocks and settles.


CONTROLS
--------

  Fill Level                   Share of the inside that is liquid. 0 is an exact passthrough.
  Liquid Colour / Surface Colour Body colour and the lit band along the top.
  Slosh Amount                 How hard the layer's motion pushes the liquid.
  Rocking Speed                How fast it rocks back and forth (per second).
  Settle                       How quickly the rocking dies away.
  Wave Height / Idle Ripple    Waves while stirred up, and a ripple at rest.
  Extra Tilt                   Tilt by hand, on top of the simulated tilt. Keyframe it if the layer itself does not move.
  Wall Thickness               Keeps the liquid in from the edge of the drawing.
  Surface Band, Depth Shade, Glint, Bubbles Shading.
  Liquid Layering              Auto puts liquid behind an outline drawing and in front of a solid one.
  Show Inside                  Shows what the effect thinks the inside of the container is.


HOW IT FINDS THE INSIDE
-----------------------

A pixel is inside when it is paint, or when there is paint to its left, to its
right and below it. That covers a solid silhouette, a closed outline and an
open-topped glass. If it picks the wrong area, check Show Inside.


WHAT IT DOES NOT DO
-------------------

- Liquid never pours out or splashes free of the container.
- The inside is found along the layer's own left / right / down, so a container
  drawn lying on its side needs the drawing rotated upright first.
- One body of liquid per layer.
- 8-bpc.
```


### Install - Windows

```text
ZT Slosh
========

ZT Slosh fills a drawn bottle, glass or flask with liquid that stays level when the layer tips, piles up when the layer is shoved, then rocks and settles. It finds the inside of the drawing by itself, with fill level, colours, waves, bubbles and an extra tilt you can keyframe.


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

     Effect > Zink Rig > ZT Slosh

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
