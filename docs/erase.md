# ZT Erase

ZT Erase takes the character, or anything you click on, out of the shot and paints the background back in behind it. Small things such as a ribbon, a sign or a logo come out clean. A large removal leaves a soft fill that works behind new layers. After installing, run the included Get Models.bat once to download its model files (about 443 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-12-04 |
| Source | [`src/ZT_Erase.cpp`](../src/ZT_Erase.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_Erase
```

Result: `build/out/Release/ZT_Erase.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_erase.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Erase
========

Takes the character, or whatever you click on, out of the shot and paints the background back in.
- View: Clean Background | Show What Gets Removed | Removed Part Only.
- Remove: The Character (Automatic) | What I Click On | Character + What I Click On. Click Size and Click Points (Click 1-3) work like Click Matte.
- Edge: Cover Extra (px) widens the removed area (raise it if an outline is left behind), Blend Edge (px).
- Transparent parts of the layer are filled too, so a cut-out layer becomes a full plate.
- Small things (a ribbon, a sign, a logo, a watermark) come out clean. A character that fills half the frame leaves a soft, blurry fill: fine behind a new character, parallax or blur, not as a finished background.
- The fill network runs on the CPU: about 4 s for a new frame, 10 s more the first time. Each frame is filled on its own, so on moving video the fill can shimmer; best on stills, held frames and locked-off shots.
```


### Install - Windows

```text
ZT Erase
========

ZT Erase takes the character, or anything you click on, out of the shot and paints the background back in behind it. Small things such as a ribbon, a sign or a logo come out clean. A large removal leaves a soft fill that works behind new layers.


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
   (about 443 MB for this effect). The script downloads them from
   assets.zinktools.com into  Plug-ins\ZinkTools  here, checks each one, and
   reuses any you already have from another ZT effect. Windows may ask you to
   confirm running it: choose "More info" then "Run anyway", or "Run".

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Erase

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
