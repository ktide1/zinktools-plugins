# ZT Silhouette Swap

A bold two-tone poster transition: the character floods into a flat silhouette with a hard rim light, morphs into the second pose, then opens back into full colour. Sun circles, halftone and stripe fills, speed slashes, outline echoes and iris, diagonal or burst wipes.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-11-22 |
| Source | [`src/ZT_SilhouetteSwap.cpp`](../src/ZT_SilhouetteSwap.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_SilhouetteSwap
```

Result: `build/out/Release/ZT_SilhouetteSwap.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_SilhouetteSwap
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT SILHOUETTE SWAP - HOW TO USE
===============================

What it does
------------
A bold two-tone poster transition. The background floods in, the character becomes
a flat silhouette with a hard rim light, the silhouette reshapes into the second
pose, and it opens back into full colour. Graphic sun circle, halftone or stripe
fill, speed slashes and outline echoes, like a title sequence or eyecatch.

Quick start
-----------
1. Apply Effect > Zink Anime FX > ZT Silhouette Swap to pose A (a character with
   transparency). Use a comp-sized layer for a full-screen poster.
2. Pick your second pose in "Pose B" (turn that layer's eye off). With no Pose B it
   swaps to a mirrored copy.
3. Set "Start (s)". Pick a Preset.

Presets
-------
Poster Red     cream background, black silhouette, red rim and red sun, halftone
Noir Rim       slate and black with a white rim and white slashes, stripes
Sunset Duo     orange background, purple silhouette, big yellow sun
Neon Pop       navy, pink silhouette, cyan rim, burst wipe, half spin
Eyecatch Spin  yellow and black, white sun, a full spin with a pop
Ink Stamp      paper and ink with a vermilion rim, rough printed edges

Main controls
-------------
Play / Start / Duration / Held On   timing (Auto, Progress %, Loop A-B-A)
Colours        tick Custom Colours, then set Colour 1 (silhouette), Colour 2 (rim
               and accents) and Background
Rim Light      light angle, rim width, pattern (none / halftone / stripes), size
Wipe and Morph wipe shape, morph smoothness, spin, pop, flash frame, edge roughness
Accents        slash count, sun circle and size, outline echoes

Recipes
-------
- Episode eyecatch: Eyecatch Spin, Duration 48, Held On 2s.
- Villain reveal: Noir Rim, Light Angle 200, Slash Count 16.
- Note: the middle of the morph is a graphic blob on purpose - it reads as a shape
  change at speed. Keep Duration short (36-60) so it flashes by.
```


### Install - Windows

```text
ZT Silhouette Swap
==================

A bold two-tone poster transition: the character floods into a flat silhouette with a hard rim light, morphs into the second pose, then opens back into full colour. Sun circles, halftone and stripe fills, speed slashes, outline echoes and iris, diagonal or burst wipes.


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

     Effect > Zink Anime FX > ZT Silhouette Swap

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
