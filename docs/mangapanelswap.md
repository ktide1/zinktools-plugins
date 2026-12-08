# ZT Manga Panel Swap

A pose-to-pose transition printed as a black-and-white manga page: ink lines, screentone dots, panels that crack and slam in with close-ups of the first pose, then of the second, focus lines, SFX bursts and an impact frame, before colour returns on the new pose.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-11-22 |
| Source | [`src/ZT_MangaPanelSwap.cpp`](../src/ZT_MangaPanelSwap.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_MangaPanelSwap
```

Result: `build/out/Release/ZT_MangaPanelSwap.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_MangaPanelSwap
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT MANGA PANEL SWAP - HOW TO USE
================================

What it does
------------
A pose-to-pose transition printed as a black-and-white manga page. The frame turns
into ink lines and screentone, cracks into panels, close-ups of pose A slam in, then
close-ups of pose B, with focus lines, SFX bursts and an impact frame. The panels
widen back into one frame of pose B and colour returns.

Quick start
-----------
1. Apply Effect > Zink Anime FX > ZT Manga Panel Swap to pose A. For a full-screen
   page, use a comp-sized layer (precompose your character with its background).
2. Pick your second pose in "Pose B" (turn that layer's eye off). With no Pose B it
   swaps to a mirrored copy of pose A.
3. Set "Start (s)". Pick a Preset.

Presets
-------
Shonen Slam     5 diagonal panels, dot tones, focus lines, bursts, heavy shake
Shojo Soft      4-panel grid, soft gradient tones, sparkles and bubbles, gentle
Vertical Strips tall strips dropping and rising, vertical action lines
Action Burst    6 wedges radiating from the character, the biggest impact
Grid Reveal     a clean 6-panel grid
Ink Only        pen cross-hatching instead of dots, on 3s

Main controls
-------------
Play / Start / Duration / Held On   timing (Auto, Progress %, Loop A-B-A)
Stay Manga          keep the manga print at the end instead of returning to colour
Colour Return %     how much colour comes back
Panels              count, layout, gutter, border, slam overshoot, stagger,
                    impact frame, page shake, seed
Ink                 line threshold and weight, outline weight, solid blacks
Screentone          flat / gradient / hatching / lines only, dot size, angle, contrast
Speed Lines         focus / action / sparkle / none, amount, density, SFX burst
Colour Accent       keep one hue in colour (for example a red scarf), hue and range

Recipes
-------
- Rival reveal: Shonen Slam, Duration 48, Keep Accent Colour on the character's
  signature colour.
- Romance beat: Shojo Soft, Stay Manga on.
- Flashback page: Ink Only, Stay Manga on, Colour Return 0.
```


### Install - Windows

```text
ZT Manga Panel Swap
===================

A pose-to-pose transition printed as a black-and-white manga page: ink lines, screentone dots, panels that crack and slam in with close-ups of the first pose, then of the second, focus lines, SFX bursts and an impact frame, before colour returns on the new pose.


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

     Effect > Zink Anime FX > ZT Manga Panel Swap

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
