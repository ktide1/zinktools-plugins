# ZT Matte

ZT Matte cuts anime characters out of their background with no green screen and no rotoscoping. A neural matte finds the character on every frame, with controls to clip, grow, soften and tint-check the edge. When no character is found it can cut out whatever stands nearest the camera instead. After installing, run the included Get Models.bat once to download its model files (about 297 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Matte |
| Released | 2026-12-04 |
| Source | [`src/ZT_AIMatte.cpp`](../src/ZT_AIMatte.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_AIMatte
```

Result: `build/out/Release/ZT_AIMatte.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_matte.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Matte
========

Apply to anime footage. The character gets an alpha channel; no green screen or roto.

- View: Cut Out Character, Background Only, Show Matte, Tint Check (see what was picked), Character on Colour.
- Matte Edge: Clip Background / Clip Character tighten the grey edge, Grow / Shrink moves it, Soften feathers it.
- Look: tint colour and amount for Tint Check, backdrop for Character on Colour.

It only finds characters. A shot with no character comes out empty; that is the model being right.

The model was trained on colour anime. On black-and-white manga panels it found the character in about
half of twelve GEAR 5 screenshots: clear single figures work, crowded panels, silhouettes and tiny figures
come out empty. For those use ZT Depth > Depth Cut-out, which separated the same panels by distance.
```


### Install - Windows

```text
ZT Matte
========

ZT Matte cuts anime characters out of their background with no green screen and no rotoscoping. A neural matte finds the character on every frame, with controls to clip, grow, soften and tint-check the edge. When no character is found it can cut out whatever stands nearest the camera instead.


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

     Effect > Zink Tools > ZT Matte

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
