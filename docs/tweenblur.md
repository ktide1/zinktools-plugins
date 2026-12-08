# ZT Tween Blur

ZT Tween Blur makes motion blur from real in-between frames. A neural network draws the frames between each drawing and its neighbours and averages them like an open camera shutter, so moving things smear along their true path and still things stay sharp. It works on anime drawn on twos and threes and never blurs across a cut. After installing, run the included Get Models.bat once to download its model files (about 56 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-12-04 |
| Source | [`src/ZT_TweenBlur.cpp`](../src/ZT_TweenBlur.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_TweenBlur
```

Result: `build/out/Release/ZT_TweenBlur.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_tweenblur.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Tween Blur
=============

Effect > Zink Tools > ZT Tween Blur.

Apply it to a clip. Each frame is blurred along the real motion between it and the drawings around it.

- Shutter Angle: 180 is a film camera. 360 smears across the whole gap between drawings. 0 is off.
- Quality: how many in-between frames are made for each frame: 4, 8 or 16. More is smoother and slower.
- Blur Direction: Both Ways (a normal shutter), Behind Only (a trail behind the motion) or Ahead Only.
- Skip Held Frames: anime repeats each drawing for two or three frames. With this on the blur runs between
  drawings, not between repeated frames, so held frames still get blur.
- Protect Cuts: never blurs across a scene cut.
- Blur Amount: mixes the blur with the original frame.

It uses the same model as ZT Motion Retime (zt_retime.onnx). If you already have that effect, Get Models
finds the file and does not download it again.
Speed: one model run per in-between frame, so Good costs about 8 times a ZT Motion Retime frame.
Use Draft while you work and switch to Good or Best to render.
```


### Install - Windows

```text
ZT Tween Blur
=============

ZT Tween Blur makes motion blur from real in-between frames. A neural network draws the frames between each drawing and its neighbours and averages them like an open camera shutter, so moving things smear along their true path and still things stay sharp. It works on anime drawn on twos and threes and never blurs across a cut.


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
   (about 56 MB for this effect). The script downloads them from
   assets.zinktools.com into  Plug-ins\ZinkTools  here, checks each one, and
   reuses any you already have from another ZT effect. Windows may ask you to
   confirm running it: choose "More info" then "Run anyway", or "Run".

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Tween Blur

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
