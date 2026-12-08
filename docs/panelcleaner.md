# ZT Panel Cleaner

ZT Panel Cleaner tidies a cut-out character or a manga or anime panel. It removes halo, specks and colour fringe, flattens the paint, takes out screentone and re-inks the lines. After installing, run the included Get Models.bat once to download its model files (about 219 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-12-04 |
| Source | [`src/ZT_PanelCleaner.cpp`](../src/ZT_PanelCleaner.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_PanelCleaner
```

Result: `build/out/Release/ZT_PanelCleaner.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_panelcleaner.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Panel Cleaner
================

Effects > Zink Tools > ZT Panel Cleaner. Put it on a cut-out character or on a whole manga / anime panel.

- Cut-Out From: Layer Alpha (the layer is already matted), AI Character Matte (cuts the character out
  itself), or Leave Alpha Alone (whole panels).
- Clean Edge: Remove Halo eats a rim of leftover background (green screen, white paper). Auto only acts
  when the rim is bright or strongly coloured, so a dark drawn outline is never eaten; for a dark or dull
  halo choose "Use Halo Colour Below" and pick it. Halo Reach is how thick a rim it will eat. Edge Choke
  skips dark ink. Remove Colour Fringe recolours see-through edge pixels from the solid ones beside them.
  Edge Smooth takes out stair-steps. Remove Specks / Fill Pinholes clear stray islands and holes.
- Clean Paint: Remove Noise (compression blocks, grain), Flatten Colour (pushes shading towards flat
  cel fills), Remove Screentone (blurs dot tone to a flat grey or colour; off by default).
- Lines: Re-Ink Lines darkens the drawn lines found by the line network, in their own colour or in
  Ink Colour. Line Weight thickens or thins that ink.
- Finish: Sharpen, Clean Whites, Clean Blacks, Colour Pop, and Split Position for the Split Compare view.

Speed on the RTX 3060: about 0.15 s a frame at 1080p once loaded, 0.8 s for the first frame.
Limits: a halo wider than Halo Reach is left alone in that spot (raise the reach); screentone dots that
touch a line stay; Clean Whites also lifts lifted grey tone towards white. For a full AI repaint stack
ZT Upscaler set to Same Size after it.
```


### Install - Windows

```text
ZT Panel Cleaner
================

ZT Panel Cleaner tidies a cut-out character or a manga or anime panel. It removes halo, specks and colour fringe, flattens the paint, takes out screentone and re-inks the lines.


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
   (about 219 MB for this effect). The script downloads them from
   assets.zinktools.com into  Plug-ins\ZinkTools  here, checks each one, and
   reuses any you already have from another ZT effect. Windows may ask you to
   confirm running it: choose "More info" then "Run anyway", or "Run".

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Panel Cleaner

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
