# ZT Pixel Aura

A retro 16-bit sprite aura drawn on a real pixel grid: flame tongues in a small hard-banded palette with dithering, a pixel outline and rim light, rising embers, a ground glow and a power-up with screen flashes and pixel shockwave rings. Six palettes, animated on 4s like sprite art.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-11-22 |
| Source | [`src/ZT_PixelAura.cpp`](../src/ZT_PixelAura.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_PixelAura
```

Result: `build/out/Release/ZT_PixelAura.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_PixelAura
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT PIXEL AURA - HOW TO USE
==========================

What it does
------------
A retro 16-bit sprite aura drawn on a real pixel grid: flame tongues in a small
palette with hard colour bands and dithering, a 1-pixel outline and rim light,
rising embers, a ground glow, and a power-up mode with screen flashes and pixel
shockwave rings. It animates on 4s like sprite art. Your character stays untouched.

Quick start
-----------
1. Apply Effect > Zink Anime FX > ZT Pixel Aura to a character with transparency.
2. Pick a Preset. The aura draws behind the character, with a few flames in front.

Presets
-------
Hero Flame    orange and yellow with a white-hot core
Rage          crimson to hot yellow, taller and wilder
Cool Ki       blue and cyan with an ice-white core, calmer
Toxic         purple and green
Shadow        black-purple flames with a white outline
Gold Legend   amber and gold with pixel twinkles

Main controls
-------------
Pixel Size     size of one sprite pixel in screen pixels
Aura Size / Flame Height / Direction   shape of the aura (Direction 0 = up)
Frame Hold     2s to 8s - how long each sprite drawing holds
Turbulence     how wild the flames are
Front Flames   how many licks pass in front of the character
Palette        Custom Palette, colours 1-5, outline colour and on/off, dither,
               palette cycle speed
Rim Light      width and colour
Sparks         amount, speed, twinkles
Ground Glow    the pulsing pixel glow under the feet
Power-Up       flare the aura over Start / Duration with flashes and rings
Character      Pixelate Character (match the sprite look), Show (aura only, etc.),
               Layer Edges (Auto / treat layer edges as cut-offs)

Recipes
-------
- Fighting-game power-up: Rage, Power-Up on, Duration 1.2, Shockwave Rings 3.
- Full sprite look: Pixelate Character on, Pixel Size 6.
- Aura only, for compositing: Show = Aura Only.
```


### Install - Windows

```text
ZT Pixel Aura
=============

A retro 16-bit sprite aura drawn on a real pixel grid: flame tongues in a small hard-banded palette with dithering, a pixel outline and rim light, rising embers, a ground glow and a power-up with screen flashes and pixel shockwave rings. Six palettes, animated on 4s like sprite art.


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

     Effect > Zink Anime FX > ZT Pixel Aura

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
