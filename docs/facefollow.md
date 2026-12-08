# ZT Face Follow

ZT Face Follow finds the character's head on every frame and moves the picture so the head stays on a target point, steadied over the frames around it. Use it for vertical reframes, punch-ins that hold on a face, and locking a shaky close-up. No tracking pass and no keyframes. After installing, run the included Get Models.bat once to download its model files (about 77 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-12-04 |
| Source | [`src/ZT_FaceFollow.cpp`](../src/ZT_FaceFollow.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_FaceFollow
```

Result: `build/out/Release/ZT_FaceFollow.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_facefollow.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Face Follow
==============

Effect > Zink Tools > ZT Face Follow.

Apply it to a clip. The head is found on every frame and the picture is moved so the head sits on Target.

- View: Show Head Found draws the head box and the target cross. An amber box means the head was not seen
  on this frame and its place was worked out from the frames around it.
- Which Head: Biggest, Leftmost, Rightmost, or Nearest To Target.
- Target: where the head should sit. Drag the point in the Composition panel.
- Follow Sideways / Follow Up And Down: 100 holds the head on the target, 0 leaves that direction alone.
- Smoothing (frames): how many frames each side are used to steady the move. 0 locks hard to every frame.
- Zoom: how far the picture is pushed in. Keep Frame Filled can only move the picture as far as the zoom
  gives it room, so raise Zoom for a tighter hold.
- Match Head Size + Head Size: also zooms so the head is always the same height (as a share of the frame).
- Edges: Keep Frame Filled never shows the edge of the footage. Repeat Edge, Mirror and See-Through let the
  picture move freely. For a vertical (9:16) comp, scale the layer to fill the height and choose Repeat Edge
  or See-Through: the comp crops the sides.

A scene cut is never smoothed across. With no head in the shot the picture just sits zoomed about its middle.
The first frame takes about half a second while the model loads. After that about 15 ms a frame.
```


### Install - Windows

```text
ZT Face Follow
==============

ZT Face Follow finds the character's head on every frame and moves the picture so the head stays on a target point, steadied over the frames around it. Use it for vertical reframes, punch-ins that hold on a face, and locking a shaky close-up. No tracking pass and no keyframes.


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

     Effect > Zink Tools > ZT Face Follow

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
