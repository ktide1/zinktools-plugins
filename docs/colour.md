# ZT Colour

ZT Colour paints colour onto greyscale manga pages, greyscale anime frames and line art, then adds cel shading, 30 looks named after anime and click-on colour points. It can also match a reference layer. The colouring model is Manga Light Colorizer by sharky172, licensed CC BY-NC-SA 4.0: use it for non-commercial work only. After installing, run the included Get Models.bat once to download its model files (about 321 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Color |
| Released | 2026-12-04 |
| Source | [`src/ZT_AIColour.cpp`](../src/ZT_AIColour.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_AIColour
```

Result: `build/out/Release/ZT_AIColour.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_colour.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Colour
=========

Effect > Zink Tools > ZT Colour.

Put it on a greyscale manga page, a greyscale anime frame or line art and it paints colour in. On footage that already has colour it keeps those colours. Then:

- Shading Style, Shadow Depth, Shadow Edge Softness, Shadow Tint: cel shading drawn from the picture's own light and dark.
- Style: 30 looks named after shows (Jujutsu Kaisen, Demon Slayer, Your Name, Cyberpunk Edgerunners ...), with Style Amount. Look Sets Shading + Lines lets the look choose the shading and tint the line work.
- Colour Points: six points, each with On, Position and Colour. A point floods the drawn area it sits in and stops at drawn lines. Point Reach sets how far it spreads, Point Strength how much it replaces.
- Reference Layer and Match Reference pull the palette towards another layer.
- Saturation and Alpha.

Best on stills and held frames.

The colouring model is Manga Light Colorizer by sharky172 (CC BY-NC-SA 4.0). It is for non-commercial work only: see MODEL-LICENCE.txt.
```


### Install - Windows

```text
ZT Colour
=========

ZT Colour paints colour onto greyscale manga pages, greyscale anime frames and line art, then adds cel shading, 30 looks named after anime and click-on colour points. It can also match a reference layer. The colouring model is Manga Light Colorizer by sharky172, licensed CC BY-NC-SA 4.0: use it for non-commercial work only.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  LICENSE.txt              the licence agreement
  HOW TO USE.txt           the controls
  Plug-ins\ZinkTools\      the effect
  Get Models.bat           fetches the model files (run this first)
  engine\                  the script Get Models.bat runs, and its file list
  THIRD-PARTY.txt          the models and runtime this effect uses, and their licences
  MODEL-LICENCE.txt        credit and licence for the colouring model (non-commercial)


INSTALLING
----------
0. FIRST: double-click  Get Models.bat  in this folder (after unzipping).
   The effect runs on neural network files that are too big for this zip
   (about 321 MB for this effect). The script downloads the engine from
   assets.zinktools.com and the colouring model from its author's page on
   huggingface.co, puts them in  Plug-ins\ZinkTools  here, checks each one,
   and reuses any you already have. Windows may ask you to confirm running
   it: choose "More info" then "Run anyway", or "Run".

   Without the colouring model the effect still runs: it keeps the picture's
   own colours and does the shading, looks and colour points.

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Colour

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
