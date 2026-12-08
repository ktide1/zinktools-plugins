# ZT Face Transfer

ZT Face Transfer animates a face in footage or a still with expression, gaze and head sliders, 40 motion presets, auto blink and performance capture from another layer. It works on drawn and real faces and runs on the GPU. After installing, run the included Get Models.bat once to download its model files (about 565 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Rig |
| Released | 2026-12-04 |
| Source | [`src/ZT_FaceTransfer.cpp`](../src/ZT_FaceTransfer.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_FaceTransfer
```

Result: `build/out/Release/ZT_FaceTransfer.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_facetransfer.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Face Transfer
================

ZT Face Transfer 3

Neural face animation for After Effects: expression, gaze and head control, 40 motion presets, auto blink, performance capture from another layer, AI sharpening for large faces. Runs on the GPU.

Apply Zink Tools > ZT Face Transfer to footage or an adjustment layer. The largest confident face is found on every frame, edited and blended back. With everything at its default the frame passes through untouched; so does a frame where no face is found. Left and right always mean as seen in the image.

Controls

Output
- View - Result, Split Compare (left half original), Face Region (outlines the edited square).
- Mix - overall strength of the edit.
- Sharp Faces - Auto / Off / Always. Runs a super-resolution network on the generated face (512 > 1024). Auto turns it on when the face region is larger than about 590 px in the frame.
- Detail Lock - keeps the original pixels wherever the edit did not change the picture, so hair, background and untouched skin stay exactly as shot. Costs one extra generator pass per new frame; set to 0 for speed.
- Face Region % - size of the edited square (100 = default). Raise it if you see a seam, lower it to protect the surroundings.
- Edge Softness - width of the blend at the region's edge.

Eyes - Lids (−100 closed … +100 wide), Left Lid / Right Lid offsets, Gaze X / Gaze Y, Cross Eyes. Auto Blink adds natural blinks: Blinks per Minute, Blink Length, Blink Seed (changes the timing).

Brows - Both Brows, Left Brow, Right Brow, Furrow.

Mouth - Smile, Open, Wide, Pucker, Upper Lip, Lower Lip.

Head - Turn, Nod, Tilt in degrees (positive = right as seen by the viewer / up / clockwise); Neck, Shift X, Shift Y, Size. The model is reliable to roughly ±25 deg.

Motion Presets - pick one of 40 animations; it plays from the layer's time and adds to the sliders.
- Amount %, Speed %, Start (s) (when the preset begins), Play (Loop / Once / Ping Pong).
- Eyes: Blink, Double Blink, Slow Blink, Wink Left, Wink Right, Look Around, Eye Roll, Shifty Eyes.
- Brows: Brow Flash, Brow Wiggle, Skeptical, Frown.
- Mouth: Smile, Big Grin, Laugh, Talking, Fast Talk, Chew, Kiss, Yawn.
- Head: Nod Yes, Shake No, Head Tilt, Look Up, Look Away, Double Take, Head Bob, Idle Sway.
- Emotion: Surprise, Shock, Angry, Sad, Sleepy, Suspicious, Flirty, Thinking, Confused, Sigh.
- Life: Breathing, Alive (sway, breathing, blinks and small glances together).

Performance Capture - choose a Performer Layer and a neutral Rest Frame (frame number from the effect layer's time origin). The performer's change relative to the rest frame is added to the subject. Follow Eyes / Follow Mouth / Follow Face set how much of each region follows; Follow Head (default 0) adds the performer's head rotation; Carry Position and Size also follows head position and scale. Intensity % exaggerates or tones down; Smoothing (frames) averages the performer over neighbouring frames to calm jitter.

Limits (as of 2026-12-04)

- Speed on the RTX 3060: about 0.35-0.45 s per frame, plus about 0.3 s when Detail Lock sees a new frame and about 0.6 s when Sharp Faces runs. Without a usable GPU, or with the environment variable ZT_FACE_CPU set, it falls back to the CPU (several seconds per frame). ZT_FACE_DEBUG prints which networks reached the GPU.
- Sharp Faces sharpens eyes, lashes, teeth and edges well but smooths fine skin texture somewhat; Detail Lock keeps real skin wherever the edit left it alone.
- Single brows move less than both brows together. Neck, Shift and Size move the whole head region and can ghost the shoulders at high values.
- Slider strengths were set by eye. Performance Capture has only been tested with a synthetic performer clip.
- Windows x64, 8-bit. Keep the AEX and its sibling FaceTransferAssets folder (about 600 MB) together.

Files

ZT_FaceTransfer.cpp (panel, presets timing, auto blink, performer checkouts), face_transfer/portrait.h (crop, networks, slider mapping, detail lock, upscale, paste-back), face_transfer/presets.h (the 40 presets), face_transfer/tracker.h (OpenSeeFace detector and landmarks; ONNX Runtime 1.24.4 with DirectML 1.15.4), face_transfer/gridsample3d.h (CPU operator for the generator's two 3-D grid-sample nodes). ZTFX_FaceTransfer.h and face_transfer/delaunator.hpp are the retired mesh warp and are no longer included.

Tools: face_transfer/tools/patch_generator.py (makes warping_spade_zt.onnx), face_transfer/tools/export_upscaler.py (makes zt_upscale_x4.onnx from Real-ESRGAN weights), face_transfer/install_ae_beta.ps1 (copies a build into After Effects (Beta); AE must be closed). Model sources are the CMake cache paths ZT_FACE_PORTRAIT_ROOT, ZT_FACE_UPSCALER_ROOT, ZT_FACE_ORT_DML_ROOT, ZT_FACE_DML_ROOT. Licences ship in FaceTransferAssets. After changing BUILD_VERSION, update Ver in gen_pipl.ps1 and run it with -Only ZT_FaceTransfer.

Harness: tests/facetransfer_host_test.cpp - aex subject.argb performer.argb|none out.argb width height frames restframe ["Name=value" ...], tightly packed ARGB8, 24 fps.

Build 7 (2026-12-04): Face Finder
- The finder now searches the whole layer and then overlapping windows, so a small face in a big layer or
  precomp is found. An orange banner says when no face was found (Warn When No Face).
- Tight close-ups and faces half covered by hair are still missed. Set Find Face to By Hand, put
  Face Point on the nose and set Face Width % until the yellow frame in View > Face Region holds the head.
- Speed: the generator runs on the GPU but needs video memory. With After Effects holding 11 of 12 GB it
  took 1.2 s per frame on an RTX 3060 (plus 1 s when Sharp Faces upscales). Multi-frame rendering would not
  help; freeing video memory does (Edit > Purge > All Memory, lower preview resolution, close other GPU apps).
```


### Install - Windows

```text
ZT Face Transfer
================

ZT Face Transfer animates a face in footage or a still with expression, gaze and head sliders, 40 motion presets, auto blink and performance capture from another layer. It works on drawn and real faces and runs on the GPU.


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
   (about 565 MB for this effect). The script downloads them from
   assets.zinktools.com into  Plug-ins\ZinkTools  here, checks each one, and
   reuses any you already have from another ZT effect. Windows may ask you to
   confirm running it: choose "More info" then "Run anyway", or "Run".

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Face Transfer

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

## How it works (developer notes)

Neural face animation for After Effects: expression, gaze and head control, 40 motion presets, auto blink, performance capture from another layer, AI sharpening for large faces. Runs on the GPU.

Apply **Zink Tools → ZT Face Transfer** to footage or an adjustment layer. The largest confident face is found on every frame, edited and blended back. With everything at its default the frame passes through untouched; so does a frame where no face is found. Left and right always mean as seen in the image.

## Controls

**Output**
- **View** — Result, Split Compare (left half original), Face Region (outlines the edited square).
- **Mix** — overall strength of the edit.
- **Sharp Faces** — Auto / Off / Always. Runs a super-resolution network on the generated face (512 → 1024). Auto turns it on when the face region is larger than about 590 px in the frame.
- **Detail Lock** — keeps the original pixels wherever the edit did not change the picture, so hair, background and untouched skin stay exactly as shot. Costs one extra generator pass per new frame; set to 0 for speed.
- **Face Region %** — size of the edited square (100 = default). Raise it if you see a seam, lower it to protect the surroundings.
- **Edge Softness** — width of the blend at the region's edge.

**Eyes** — Lids (−100 closed … +100 wide), Left Lid / Right Lid offsets, Gaze X / Gaze Y, Cross Eyes. **Auto Blink** adds natural blinks: Blinks per Minute, Blink Length, Blink Seed (changes the timing).

**Brows** — Both Brows, Left Brow, Right Brow, Furrow.

**Mouth** — Smile, Open, Wide, Pucker, Upper Lip, Lower Lip.

**Head** — Turn, Nod, Tilt in degrees (positive = right as seen by the viewer / up / clockwise); Neck, Shift X, Shift Y, Size. The model is reliable to roughly ±25°.

**Motion Presets** — pick one of 40 animations; it plays from the layer's time and adds to the sliders.
- **Amount %**, **Speed %**, **Start (s)** (when the preset begins), **Play** (Loop / Once / Ping Pong).
- Eyes: Blink, Double Blink, Slow Blink, Wink Left, Wink Right, Look Around, Eye Roll, Shifty Eyes.
- Brows: Brow Flash, Brow Wiggle, Skeptical, Frown.
- Mouth: Smile, Big Grin, Laugh, Talking, Fast Talk, Chew, Kiss, Yawn.
- Head: Nod Yes, Shake No, Head Tilt, Look Up, Look Away, Double Take, Head Bob, Idle Sway.
- Emotion: Surprise, Shock, Angry, Sad, Sleepy, Suspicious, Flirty, Thinking, Confused, Sigh.
- Life: Breathing, Alive (sway, breathing, blinks and small glances together).

**Performance Capture** — choose a **Performer Layer** and a neutral **Rest Frame** (frame number from the effect layer's time origin). The performer's change relative to the rest frame is added to the subject. **Follow Eyes / Follow Mouth / Follow Face** set how much of each region follows; **Follow Head** (default 0) adds the performer's head rotation; **Carry Position and Size** also follows head position and scale. **Intensity %** exaggerates or tones down; **Smoothing (frames)** averages the performer over neighbouring frames to calm jitter.

## Limits (as of 2026-12-04)

- Speed on the RTX 3060: about 0.35–0.45 s per frame, plus about 0.3 s when Detail Lock sees a new frame and about 0.6 s when Sharp Faces runs. Without a usable GPU, or with the environment variable `ZT_FACE_CPU` set, it falls back to the CPU (several seconds per frame). `ZT_FACE_DEBUG` prints which networks reached the GPU.
- Sharp Faces sharpens eyes, lashes, teeth and edges well but smooths fine skin texture somewhat; Detail Lock keeps real skin wherever the edit left it alone.
- Single brows move less than both brows together. Neck, Shift and Size move the whole head region and can ghost the shoulders at high values.
- Slider strengths were set by eye. Performance Capture has only been tested with a synthetic performer clip.
- Windows x64, 8-bit. Keep the AEX and its sibling FaceTransferAssets folder (about 600 MB) together.

## Files

`ZT_FaceTransfer.cpp` (panel, presets timing, auto blink, performer checkouts), `face_transfer/portrait.h` (crop, networks, slider mapping, detail lock, upscale, paste-back), `face_transfer/presets.h` (the 40 presets), `face_transfer/tracker.h` (OpenSeeFace detector and landmarks; ONNX Runtime 1.24.4 with DirectML 1.15.4), `face_transfer/gridsample3d.h` (CPU operator for the generator's two 3-D grid-sample nodes). `ZTFX_FaceTransfer.h` and `face_transfer/delaunator.hpp` are the retired mesh warp and are no longer included.

Tools: `face_transfer/tools/patch_generator.py` (makes `warping_spade_zt.onnx`), `face_transfer/tools/export_upscaler.py` (makes `zt_upscale_x4.onnx` from Real-ESRGAN weights), `face_transfer/install_ae_beta.ps1` (copies a build into After Effects (Beta); AE must be closed). Model sources are the CMake cache paths `ZT_FACE_PORTRAIT_ROOT`, `ZT_FACE_UPSCALER_ROOT`, `ZT_FACE_ORT_DML_ROOT`, `ZT_FACE_DML_ROOT`. Licences ship in FaceTransferAssets. After changing BUILD_VERSION, update `Ver` in `gen_pipl.ps1` and run it with `-Only ZT_FaceTransfer`.

Harness: `tests/facetransfer_host_test.cpp` — `aex subject.argb performer.argb|none out.argb width height frames restframe ["Name=value" ...]`, tightly packed ARGB8, 24 fps.

## Build 7 (2026-12-04): Face Finder
- The finder now searches the whole layer and then overlapping windows, so a small face in a big layer or
  precomp is found. An orange banner says when no face was found (Warn When No Face).
- Tight close-ups and faces half covered by hair are still missed. Set **Find Face** to By Hand, put
  **Face Point** on the nose and set **Face Width %** until the yellow frame in View > Face Region holds the head.
- Speed: the generator runs on the GPU but needs video memory. With After Effects holding 11 of 12 GB it
  took 1.2 s per frame on an RTX 3060 (plus 1 s when Sharp Faces upscales). Multi-frame rendering would not
  help; freeing video memory does (Edit > Purge > All Memory, lower preview resolution, close other GPU apps).
