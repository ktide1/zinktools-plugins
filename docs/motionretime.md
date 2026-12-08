# ZT Motion Retime

ZT Motion Retime makes new in-between frames with a neural network, for slow motion, speed ramps and smoothing anime drawn on twos and threes. Skip Held Frames finds repeated drawings and spreads the motion evenly. It protects scene cuts, so frames never blend across an edit. After installing, run the included Get Models.bat once to download its model files (about 56 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-12-04 |
| Source | [`src/ZT_MotionRetime.cpp`](../src/ZT_MotionRetime.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_MotionRetime
```

Result: `build/out/Release/ZT_MotionRetime.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_motionretime.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Motion Retime
================

Effect > Zink Tools > ZT Motion Retime.

Smooth anime drawn on twos and threes: apply it and leave Playback Speed (%) at 100. Skip Held Frames (on)
finds the frames where the drawing repeats and spreads the motion evenly across the hold.

Slow motion and speed ramps: lower Playback Speed (%), or keyframe the source frame.

- Motion Detail: AI Model (Best) is the default. It makes each in-between frame with a neural network
  (about 30 ms a frame at 960x540 on a graphics card). The other choices use the classic motion search,
  which is also used if the model file is missing.
- Skip Held Frames: holds longer than 5 frames are left alone, so a real pause stays a pause.
- Scene cuts are protected: frames never blend across an edit.

Updating from an earlier ZT Motion Retime: delete the old  Plug-ins\ZinkTools\ZT_MotionRetime.aex.
The effect now lives in  Plug-ins\ZinkTools\ZT AI  beside its model files. Projects keep working.
```


### Install - Windows

```text
ZT Motion Retime
================

ZT Motion Retime makes new in-between frames with a neural network, for slow motion, speed ramps and smoothing anime drawn on twos and threes. Skip Held Frames finds repeated drawings and spreads the motion evenly. It protects scene cuts, so frames never blend across an edit.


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

     Effect > Zink Tools > ZT Motion Retime

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark. The
effect itself never connects to the internet; only Get Models.bat downloads.


GRAPHICS CARD
-------------
The effect uses your graphics card through DirectML (any DirectX 12 card from
NVIDIA, AMD or Intel) and falls back to the processor when there is none.
The model files are only read from your disk. After Get Models.bat has run,
nothing is downloaded again.


UPDATING FROM AN EARLIER ZT MOTION RETIME
-----------------------------------------
Delete the old file  Plug-ins\ZinkTools\ZT_MotionRetime.aex  first. The effect now
lives in  Plug-ins\ZinkTools\ZT AI  beside its model files. Old projects keep working.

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

ZT Motion Retime generates intermediate frames locally in After Effects for Windows x64. It estimates motion independently from each source frame toward the other. It warps both images toward the requested time, scores disagreements, and preserves neighborhoods that agree across the source frames. The two endpoint frames come directly from the input.

## Use it in a shot

1. Apply **Zink Tools → ZT Motion Retime** to the footage layer or to a precomp containing the upstream effects you want to retime. Layer-time checkout samples the source of the effect. A precomp makes a finished effect stack available at both source times.
2. **Playback Speed** defaults to 50%. At this setting, one output second advances half a source second. Provide enough layer duration for the output you want. An effect cannot extend a layer's out point. For example, put footage into a longer precomp and apply the retimer to that precomp layer.
3. For a speed ramp, choose **Keyframed Source Frame**. Keyframe the fractional source-frame index directly. For example, keyframe frame 0 at output frame 0 and frame 12 at output frame 24. Descending source values play backward. Two equal source-frame values produce a freeze. In Playback Speed mode the rate multiplies the current time, so keyframe Source Frame for precise ramp timing.
4. Enter **Source FPS** when source cadence differs from the comp. Zero uses the local comp frame duration. **Standard** uses the smaller motion-analysis grid. **Fine** increases its resolution on larger inputs. Both synthesize at the output dimensions. **Protect Scene Cuts** chooses the nearer original frame across a detected cut.

## Verification

The shipped AEX has SHA-256 `20de5b2f7db3bb647337caaee2e9db257a305c6c65cdd26d241879a831be1c40`. Its registration has version 524291, flags 6, and flags2 0. The Windows x64 build imports KERNEL32.dll. The render code takes its input from AE layer checkouts and writes to the output buffer. It uses a CPU matcher with no model download.

The SDK test host loaded the shipping AEX and exercised its exported entry point. It verified endpoint identity, speed mapping, independent 12 fps source sampling, fractional-frame timing, scene-cut protection, padded rows, semi-transparent premultiplied color, full and half resolution, and balanced checkin after a failed checkout. The same tests passed in a fresh build from the packaged source. A live AE timeline was outside this verification.

| Reference shot | Expected motion | Held-out 50% result | Dissolve at 50% |
| --- | --- | ---: | ---: |
| NASA Eileen Collins portrait from scikit-image's astronaut fixture, crop moves 32 px horizontally and 12 px vertically | A single face, badge and shuttle translate together | 1.866 | 37.264 |
| Original chronograph plate, dial moves 40 px horizontally and 8 px vertically over a stationary scale | Face of dial moves while the ruled scale and lettering stay fixed | 0.279 | 3.855 |

The table gives RGB mean absolute error per channel in 8-bit units against a directly generated reference frame. Both fixtures are 448 × 252, opaque, Standard detail. The comparison sheets show the two supplied source frames and generated frames at 25%, 50%, and 75%. The paired movies use 25 phases followed in reverse at 24 fps. Comparison is against known motion ground truth. No original Time Warper render was available for pixel-equivalence measurement.

Opening the first comparison sheets exposed a smear across stationary ruler marks below the dial. A test for identical local neighborhoods reduced the midpoint RGB error from 2.162 to 0.279 and restored those fixed details. At the portrait's entering image border, extrapolation still produces a small streak. Partially occluded thin lines near the dial can soften. Fast nonlinear motion, repetitive detail and same-color scene cuts are harder cases. Rendering uses classic 8-bpc CPU pixels. The AE host handles higher-depth project conversion.

## Withheld animated frames

An additional test used the 25 fps, 853 × 480 official *Big Buck Bunny* trailer. Within a single shot of the squirrel lifting a stone beside a butterfly, every odd-numbered frame from 625 through 647 was withheld. The SDK host gave the shipping plug-in only the preceding and following decoded frames and asked for a 50% intermediate. Across all 12 withheld frames, mean RGB absolute error was **3.962** levels out of 255 for ZT Motion Retime and **6.370** for a 50% dissolve. All 12 improved on whole-frame error. On frame 627, the fast paw and stone still smear, and the butterfly edge ghosts. Across the following cut between frames 649 and 650, the 25% and 75% requests reproduced their nearer source frame exactly.

The comparison sheet shows identical crops of the reference, generated output, and dissolve. The metrics use complete decoded RGB frames. The JSON report lists every result and the SHA-256 of the source clip and AEX. The source archive includes the evaluator. To reproduce, run `python tests/motionretime_withheld.py <downloaded-trailer.mov> <absolute-host.exe> <absolute-plugin.aex> <output-directory>` with OpenCV, NumPy and Pillow.

Source frames are (c) copyright 2008, Blender Foundation / www.bigbuckbunny.org, used under Creative Commons Attribution 3.0. The sheet includes cropped excerpts and new interpolations. [Official trailer download](https://download.blender.org/peach/trailer/trailer_480p.mov) · [Attribution and license](https://peach.blender.org/about/)

## Render speed

Intel Core i7-14700K, Windows x64, 8-bpc, Standard. The native test host timed the completed render call with synthetic source layers already in memory, no render cache, one cold frame, then 12 distinct source phases per plate. Host-side source decoding, other effects and AE scheduling add time in a project.

| Fixture | Resolution | Cold ms | Median ms | p95 ms |
| --- | --- | ---: | ---: | ---: |
| Pan | 960 × 540 | 16.04 | 15.29 | 15.93 |
| Pan | 1920 × 1080 | 38.47 | 38.63 | 59.79 |
| Moving foreground | 960 × 540 | 12.56 | 12.39 | 13.01 |
| Moving foreground | 1920 × 1080 | 29.46 | 24.63 | 25.55 |

## Rebuild

Extract the source archive. Install Visual Studio 2022 C++ Build Tools, the Windows SDK, CMake 3.24 or later, and the Adobe After Effects SDK. Run the following from the extracted directory, substituting the SDK root that contains the Examples folder.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 "-DAE_SDK=(local test file)
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

To regenerate the evidence, run `tests/motionretime_visual.py` with the absolute host executable, AEX, and an output directory as its three arguments. The script uses Python, NumPy, Pillow, scikit-image and FFmpeg. The plug-in itself needs none of those tools.
