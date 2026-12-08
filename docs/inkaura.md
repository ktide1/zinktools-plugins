# ZT Ink Aura

A brushed sumi-ink aura: tapered dry-brush strokes that rise and flick from the character, a pale ink wash behind, splatter, an optional vermilion or indigo accent and a seal stamp, boiling on 2s to 4s. Includes an ink-splash burst and an ink-wash look for the character.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-11-22 |
| Source | [`src/ZT_InkAura.cpp`](../src/ZT_InkAura.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_InkAura
```

Result: `build/out/Release/ZT_InkAura.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_InkAura
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT INK AURA - HOW TO USE
========================

What it does
------------
An aura painted in sumi brush ink: tapered dry-brush strokes rise and flick from the
character, a pale ink wash spreads behind, ink drops splatter, and the strokes are
repainted every held drawing (on 2s to 4s) so it boils like hand-painted animation.
Optional vermilion or indigo accent strokes, an inked outline, a seal stamp, an
ink-splash burst and an ink-wash look for the character itself.

Quick start
-----------
1. Apply Effect > Zink Anime FX > ZT Ink Aura to a character with transparency.
   It reads best over a light, paper-like background.
2. Pick a Preset.

Presets
-------
Sumi Black        dense black strokes, grey wash, a few drops, on 3s
Dry Brush Fury    taller, scratchier, heavy splatter, on 2s
Wet Wash Calm     soft wide wash, heavy bleed, on 4s
Vermilion Accent  some strokes in red seal ink, plus a seal stamp
Indigo Spirit     indigo ink over a blue wash
Ink Burst         an ink splat impact frame, splash strokes and flying drops, then
                  the aura boils in

Main controls
-------------
Aura Size / Stroke Height / Direction   shape (Direction 0 = up)
Held On          how long each painted drawing holds
Front Strokes    strokes that pass in front of the character
Brush            stroke count, width, taper, dry brush, tip flick
Ink and Wash     custom ink and wash colours, wash amount and spread, bleed, paper grain
Splatter         amount of drops
Accent Ink       on/off, colour, how many strokes
Character        inked outline width, Monochrome Character (ink-wash look), Show,
                 Layer Edges
Ink Burst        on/off, start, duration
Seal Stamp       on/off, position, colour, size

Recipes
-------
- Calligraphy intro: Ink Burst at the start of the shot, Seal on.
- Brooding hero: Sumi Black, Monochrome Character on, Paper Grain 70.
- On dark backgrounds, black ink disappears - use Indigo Spirit or Vermilion Accent.
```


### Install - Windows

```text
ZT Ink Aura
===========

A brushed sumi-ink aura: tapered dry-brush strokes that rise and flick from the character, a pale ink wash behind, splatter, an optional vermilion or indigo accent and a seal stamp, boiling on 2s to 4s. Includes an ink-splash burst and an ink-wash look for the character.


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

     Effect > Zink Anime FX > ZT Ink Aura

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
