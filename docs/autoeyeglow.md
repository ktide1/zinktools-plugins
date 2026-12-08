# ZT Auto Eye Glow

ZT Auto Eye Glow finds the eyes on every frame by itself and makes them glow: tinted iris, bloom, an anamorphic streak and a light trail that follows the eyes through the shot. No masks, no tracking and no keyframes. Pick a colour or let each eye glow in its own colour. After installing, run the included Get Models.bat once to download its model files (about 77 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-12-04 |
| Source | [`src/ZT_AutoEyeGlow.cpp`](../src/ZT_AutoEyeGlow.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_AutoEyeGlow
```

Result: `build/out/Release/ZT_AutoEyeGlow.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_autoeyeglow.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Auto Eye Glow
================

Effect > Zink Tools > ZT Auto Eye Glow.

Apply it to a clip with a character in it. The eyes are found on every frame and glow straight away.

- View: Final, Glow Only (the glow by itself on a clear background, to put on its own layer with Add or
  Screen), or Show Eyes Found (boxes around what it found).
- Which Eyes: All Eyes, Biggest Two (one character in a crowd), Left One or Right One.
- Sensitivity: raise it if eyes are missed, lower it if something that is not an eye glows.
- Fill Missed Frames: when the eyes are lost for a single frame they are filled in from the frames around it.
- Colour: Picked Colour uses Glow Colour for every eye. Eye's Own Colour makes each eye glow in its own hue.
  Iris Tint recolours the iris itself. Core Brightness is the hot centre.
- Glow: Glow Size and Glow Strength for the bloom, Streak Length and Streak Strength for the sideways flare.
- Light Trail: set Trail Length (frames) above 0 and the glow leaves a ribbon along the path the eyes took
  over the last frames. It shows when the head moves, and it stops at a scene cut.
- Flicker and Flicker Speed make the glow pulse.

It is drawn for anime and illustration. Closed eyes and eyes hidden by hair are not found.
The first frame takes about half a second while the model loads. After that about 15 to 30 ms a frame.
```


### Install - Windows

```text
ZT Auto Eye Glow
================

ZT Auto Eye Glow finds the eyes on every frame by itself and makes them glow: tinted iris, bloom, an anamorphic streak and a light trail that follows the eyes through the shot. No masks, no tracking and no keyframes. Pick a colour or let each eye glow in its own colour.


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
   (about 77 MB for this effect). The script downloads them from
   assets.zinktools.com,
   and the detector model from its author on huggingface.co, into  Plug-ins\ZinkTools  here, checks each one, and
   reuses any you already have from another ZT effect. Windows may ask you to
   confirm running it: choose "More info" then "Run anyway", or "Run".

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Auto Eye Glow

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
