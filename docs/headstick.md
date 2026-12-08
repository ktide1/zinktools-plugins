# ZT Head Stick

ZT Head Stick finds heads on every frame and sticks something to them: another layer such as a sticker, emoji or hat, a blur, pixels, a colour block, an eye bar, or a spotlight that dims everything else. It follows every head by itself, with no tracking pass. After installing, run the included Get Models.bat once to download its model files (about 77 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-12-04 |
| Source | [`src/ZT_HeadStick.cpp`](../src/ZT_HeadStick.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_HeadStick
```

Result: `build/out/Release/ZT_HeadStick.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_headstick.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### How To Use

```text
ZT Head Stick
=============

Effect > Zink Tools > ZT Head Stick.

Apply it to a clip. Heads are found on every frame and whatever you choose is stuck to them.

- Put On The Head:
    Sticker Layer   another layer from the comp (an emoji, a hat, a PNG). Choose it under Sticker > Sticker
                    Layer. You can turn that layer's eye off: the effect reads it directly.
    Blur            blurs the head. Amount is how strong.
    Pixelate        mosaic blocks. Amount is the block size.
    Colour Block    fills the head area with Colour. Amount is how solid.
    Eye Bar         a bar across the eyes in Colour.
    Spotlight       dims everything except the head. Amount is how dark.
- Which Heads: All Heads (up to 8), Biggest, Leftmost or Rightmost.
- Sensitivity: raise it if heads are missed.
- Smoothing (frames): steadies the position. Keep it low (0 to 3) so the cover keeps up with fast moves.
- Placement: Size (100 = the head), Move Sideways and Move Up Or Down (in head sizes, for a hat or a bar
  that sits too high), Shape and Soft Edge.
- Sticker: Sticker Rotation and Sticker Opacity. At Size 100 the sticker is as wide as the head.

Do not rely on it alone to hide a face that must stay hidden: check every frame.
The first frame takes about half a second while the model loads. After that about 15 ms a frame.
```


### Install - Windows

```text
ZT Head Stick
=============

ZT Head Stick finds heads on every frame and sticks something to them: another layer such as a sticker, emoji or hat, a blur, pixels, a colour block, an eye bar, or a spotlight that dims everything else. It follows every head by itself, with no tracking pass.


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

     Effect > Zink Tools > ZT Head Stick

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
