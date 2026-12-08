# ZT Genga

ZT Genga turns a finished anime shot back into a key animation sheet. It scans the shot's own shadows and highlights and redraws the frame as pencil genga with colour-pencil shadow guides, or as clean line art with flat pastel shadow fills on a printed sheet with peg marks. Adds a seconds and koma counter, cut number, stamp, time sheet and your own notes, with shading styles from kagenashi to zenkage.

| | |
|---|---|
| Category in AE | Effect > Zink Anime |
| Released | 2026-11-26 |
| Source | [`src/ZT_Genga.cpp`](../src/ZT_Genga.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_Genga
```

Result: `build/out/Release/ZT_Genga.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_Genga
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT GENGA - HOW TO USE
=====================

What it does
------------
ZT Genga reads a finished anime frame the way a colour designer would: it finds
the line art, the paint regions and each region's base colour. Anything darker
than its region's base is a shadow from the shot, anything brighter a highlight.
It then redraws the frame as production paperwork. It never invents shadows the
shot does not have, unless you give it a normal map (see below).

Quick start
-----------
1. Apply Effect > Zink Anime > ZT Genga to an anime clip.
2. Pick a Look. Colour Genga (Flat Fills) and Genga (Key Drawing) are the two
   drawing looks.
3. If the shot is soft or hazy and few shadows show, raise
   Scan > Shadow Sensitivity.

Looks
-----
Genga (Key Drawing)        pencil line art on paper, shadows as blue
                           colour-pencil outlines and hatching, second shadows
                           pink, highlights outlined in red
Genga + Colour Wash        the same over a light wash of the cel's colours
Line Test                  grey pencil test shot under a rostrum camera
Finished Colour            the re-shaded finished cel
Shadow Guide               the colour designer's flat shadow guide
Scan Report                what the scan found (blue = shadow, violet = second
                           shadow, red = highlight)
Colour Genga (Flat Fills)  clean line art with flat pastel fills: pale blue
                           shadows, peach on skin, a deeper second tone, pale
                           yellow highlights edged in red, on a printed sheet
                           with red peg marks and a TITLE / C. / TIME header

Shading Style
-------------
From The Shot, Kagenashi (No Shadow), One Shadow, Two Shadows, Zenkage (All
Shadow), Backlit Rim (Gyakko), Kage Touch (Hatched Edge), Solid Black (Beta),
Soft Brush, Highlights Only.

Main controls
-------------
Shadows From      Auto, Shot Only, Normal Map Only, Shot + Normal Map
Light From        light direction for made shadows and the backlit rim
Shadow Tone       the shadow colour on the Finished Colour look
Reveal Footage    blend back to the untouched footage (Reveal: fade, wipe,
                  or paint in region by region)
Scan              Shadow Sensitivity, Line Sensitivity, Shading Reach and more
Pencils           line and colour-pencil colours, hand wobble, grain, fill
Paper             paper colour (genga white, correction yellow and pink...),
                  tooth, peg holes, layout frame
Timers and Notes  counter (seconds + koma, timecode, frame), Hold Drawings
                  (on 1s to 4s), cut number, stamp, time sheet strip, shadow
                  labels, and Edit Notes... for your own notes in any colour
Colour Genga Fills  Shadow Fill and Skin Shadow Fill colours, Fill Outline

New shadows from a normal map
-----------------------------
Under "Auto Shader 2 (Normal Map)", pick a normal map layer (for example ZT Auto
Shader 2 with Output set to Raw Normal, precomposed). New shadows are then cut
from the lighting on that map. Without a normal map only the shot's own shadows
are used.

Recipes
-------
- Clean coloured genga sheet: Look = Colour Genga (Flat Fills), untick
  Timers and Notes > Label Shadow Areas, Hold Drawings = On 2s.
- Pencil key drawing: Look = Genga (Key Drawing), Stamp = GENGA.
- Before / after: keyframe Reveal Footage from 100 to 0 with Reveal Style = Wipe.

Limits
------
- Background art is drawn too, not only the characters.
- Skin is found by colour, so a shot lit blue or red gets blue fills on skin.
- Soft, hazy or heavily glowing shots give few shadows; raise Shadow
  Sensitivity or use a normal map.
```


### Install - Windows

```text
ZT Genga
========

Turns a finished anime shot back into a key animation sheet. It scans the shot's own
shadows and highlights and redraws the frame as a genga: pencil line art with
colour-pencil shadow guides, or flat colour fills on a printed sheet with peg marks.
It also adds the production paperwork: a seconds + koma counter, cut number, stamp,
time sheet strip and your own notes.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  HOW TO USE.txt           the looks, the main controls and recipes
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.

4. Start After Effects. The effect appears under

     Effect > Zink Anime > ZT Genga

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
