# ZT Upscaler

ZT Upscaler cleans and sharpens low-resolution anime and footage with a neural upscaler. Choose Anime (Fast) for clips, Detail for live action, or Anime (Best) for the sharpest lines on stills, then keep the layer the same size or grow it 1.5x to 4x. After installing, run the included Get Models.bat once to download its model files (about 58 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-12-04 |
| Source | [`src/ZT_AIUpscaler.cpp`](../src/ZT_AIUpscaler.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_AIUpscaler
```

Result: `build/out/Release/ZT_AIUpscaler.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_upscaler.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Upscaler
===========

- Footage Type: Anime (Fast) for long clips, Detail (live action, CG, painted backgrounds), or
  Anime (Best, Slower): a full-size anime model with much sharper lines. It takes seconds per frame,
  so use it for stills and held frames.
- Size: Same Size (Clean Up) removes compression mush without changing size. 1.5x, 2x, 3x, 4x make the
  layer itself bigger around its centre, so a 720p clip at 1.5x fills a 1080p comp with no Scale change.
- AI Strength mixes with a plain enlargement, Sharpen adds edge contrast, Split Compare shows
  plain on the left and AI on the right.

Layers over 4K are refused. In Half/Quarter comp resolution the effect works on the reduced frame, so
judge quality at Full.
```


### Install - Windows

```text
ZT Upscaler
===========

ZT Upscaler cleans and sharpens low-resolution anime and footage with a neural upscaler. Choose Anime (Fast) for clips, Detail for live action, or Anime (Best) for the sharpest lines on stills, then keep the layer the same size or grow it 1.5x to 4x.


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
   (about 58 MB for this effect). The script downloads them from
   assets.zinktools.com into  Plug-ins\ZinkTools  here, checks each one, and
   reuses any you already have from another ZT effect. Windows may ask you to
   confirm running it: choose "More info" then "Run anyway", or "Run".

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Upscaler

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
