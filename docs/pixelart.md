# ZT Pixel Art

Turns footage into real pixel art with crisp sprite edges instead of a blurry mosaic, using limited retro or adaptive palettes, dithering only in gradients, outlines, orphan clean-up, held frames, a sprite sheet layout, a scan-in reveal and a 3D pixel plane.

| | |
|---|---|
| Category in AE | Effect > Zink Stylize |
| Released | 2026-11-21 |
| Source | [`src/ZT_PixelArt.cpp`](../src/ZT_PixelArt.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_PixelArt
```

Result: `build/out/Release/ZT_PixelArt.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_PixelArt
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Pixel Art
============

Turns footage into real pixel art with crisp sprite edges instead of a blurry mosaic, using limited retro or adaptive palettes, dithering only in gradients, outlines, orphan clean-up, held frames, a sprite sheet layout, a scan-in reveal and a 3D pixel plane.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.
   

4. Start After Effects. The effect appears under

     Effect > Zink Stylize > ZT Pixel Art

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
