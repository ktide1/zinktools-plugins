# ZT Stained Glass

ZT Stained Glass rebuilds your footage as a leaded stained glass window, cutting pieces that follow the picture and lighting them from behind, with controls for cut pattern, glass type and palette, lead came, painted line work, sun glow and rays, and assemble or shatter animation.

| | |
|---|---|
| Category in AE | Effect > Zink Stylize |
| Released | 2026-11-21 |
| Source | [`src/ZT_StainedGlass.cpp`](../src/ZT_StainedGlass.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_StainedGlass
```

Result: `build/out/Release/ZT_StainedGlass.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_StainedGlass
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Stained Glass
================

ZT Stained Glass rebuilds your footage as a leaded stained glass window, cutting pieces that follow the picture and lighting them from behind, with controls for cut pattern, glass type and palette, lead came, painted line work, sun glow and rays, and assemble or shatter animation.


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

     Effect > Zink Stylize > ZT Stained Glass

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
