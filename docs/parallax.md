# ZT Parallax

ZT Parallax turns a single frame into a 2.5D camera move. It estimates depth, splits the picture into crisp layers and fills what the camera uncovers, with 11 motions such as sway, orbit, dolly and handheld. On a 3D layer it can follow the comp camera. After installing, run the included Get Models.bat once to download its model files (about 297 MB).

| | |
|---|---|
| Category in AE | Effect > Zink 3D |
| Released | 2026-12-04 |
| Source | [`src/ZT_AIParallax.cpp`](../src/ZT_AIParallax.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_AIParallax
```

Result: `build/out/Release/ZT_AIParallax.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_parallax.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Parallax
===========

Apply to a still or a held frame and pick a Motion: Sway Sideways, Sway Up and Down, Orbit, Figure
Eight, Dolly In, Dolly Out, Push Pull, Slide Across, Rise Up, Handheld, Breathing Zoom.

- Amount / Speed / Start scale, pace and offset the motion. Dolly In/Out, Slide Across and Rise Up
  run once across the layer's length; the others loop every 4 s at Speed 100.
- Manual Camera: Shift X, Shift Y, Dolly. Keyframe these for your own move; they add to the motion.
- Depth: Still Plane is the depth that does not move, Depth Strength scales the whole effect,
  Depth Soften hides tearing, Show Depth displays the map.
- Framing: Auto Fit Edges zooms in just enough that the frame edge never shows. Extra Crop In adds
  more. Edges chooses Stretch, Mirror or Transparent if you turn Auto Fit off.

- Definition: Method is Crisp Layers (default) or Classic Stretch. Crisp Layers snaps the depth to
  the drawing's own outlines and to the AI character matte, moves each ink line with the shape it
  outlines, and fills what the move uncovers from the surface behind instead of stretching the picture.
  Edge Snap is how far it looks for the real edge, Outline Guard how wide an ink line it keeps whole,
  Show Filled Areas paints the invented pixels magenta, Character Edges (AI Matte) can be turned off
  for shots with no character.

Crisp Layers costs about 0.03 s/frame at 720p and 0.08 s at 1080p after the first frame (Classic 0.01).
What a move uncovers was never drawn: at Shift 10 or Amount over about 250 the filled strip is a soft
guess. Turn on Show Filled Areas to see how much of the frame is invented.
```


### Install - Windows

```text
ZT Parallax
===========

ZT Parallax turns a single frame into a 2.5D camera move. It estimates depth, splits the picture into crisp layers and fills what the camera uncovers, with 11 motions such as sway, orbit, dolly and handheld. On a 3D layer it can follow the comp camera.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  LICENSE.txt              the licence agreement
  HOW TO USE.txt           the controls
  Plug-ins\ZinkTools\      the effect
  Get Models.bat           fetches the model files (run this first)
  engine\                  the script Get Models.bat runs, and its file list
  THIRD-PARTY.txt          the models and runtime this effect uses, and their licences


INSTALLING
----------
0. FIRST: double-click  Get Models.bat  in this folder (after unzipping).
   The effect runs on neural network files that are too big for this zip
   (about 297 MB for this effect). The script downloads them from
   assets.zinktools.com into  Plug-ins\ZinkTools  here, checks each one, and
   reuses any you already have from another ZT effect. Windows may ask you to
   confirm running it: choose "More info" then "Run anyway", or "Run".

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Parallax

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark. The
effect itself never connects to the internet; only Get Models.bat downloads.


GRAPHICS CARD
-------------
The effect uses your graphics card through DirectML (any DirectX 12 card from
NVIDIA, AMD or Intel) and falls back to the processor when there is none.
The model files are only read from your disk. After Get Models.bat has run,
nothing is downloaded again.


IF THE EFFECT DOES NOT APPEAR
-----------------------------
* Make sure After Effects was fully restarted, and that the .aex file is inside
  the Plug-ins folder (a subfolder of it is fine).

* You do NOT need the Visual C++ redistributable for this plugin. It is
  statically linked, so there is no separate runtime to install.

* An older Zink Tools release left in the Plug-ins folder can stop After
  Effects loading anything at all. Remove it first.

* If the effect shows a red "missing" message on the layer, the model files are
  not beside it: run Get Models.bat, then copy the ZinkTools folder again.

* This plugin is Windows only. It will not run on macOS.
```
