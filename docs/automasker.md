# ZT Auto Masker

ZT Auto Masker splits a character image into one layer per body part (hair, face, eyes, top, arms, legs, feet) with the hidden areas painted in, and brings them back as a comp over your layer. This version is set up for 12 GB mid range cards like the RTX 3060, about 15 to 60 minutes per image. Warning: it is very GPU intensive, it can fail, and the masks are not always accurate. NVIDIA only; Install.bat downloads about 20 GB once.

| | |
|---|---|
| Category in AE | Effect > Zink Rig |
| Released | 2026-11-26 |
| Source | [`src/ZT_AutoMasker.cpp`](../src/ZT_AutoMasker.cpp) |
| Platforms | Windows (NVIDIA GPU, Python engine in `tools/automasker`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_AutoMasker
```

Result: `build/out/Release/ZT_AutoMasker.aex`

## Engine

The `.aex` hands the frame to a local Python engine in [`tools/automasker`](../tools/automasker). `install.ps1` sets up Python, PyTorch and the See-through models from their official sources (see `tools/automasker/THIRD-PARTY.txt`); `run.bat` starts it.

## How to use


### Install - Windows

```text
ZT Auto Masker  (RTX 5090 / 24 GB+)
==============

One character image in, one transparent layer per body part out: hair, face, eyes, mouth, neck, top,
arms, legs, feet. The parts behind other parts are painted in, so you can move them without holes.
The layers come back into After Effects as a new comp, placed exactly over your original layer.


!!! WARNING - READ THIS FIRST !!!
---------------------------------
* VERY GPU INTENSIVE. It runs a large AI model on your graphics card. Your PC can be slow and hot
  while it works, and After Effects open at the same time makes it slower.
* IT CAN FAIL. Running out of GPU memory, an old NVIDIA driver, or a busy GPU can stop a job.
  If a job fails, close other GPU programs and try a lower GPU Profile.
* IT IS NOT ACCURATE ALL THE TIME. It is built for anime-style characters on a plain background.
  Parts can be missed, merged or split oddly, and painted-in areas are a guess. Check the result.
* NVIDIA ONLY, WINDOWS ONLY. Needs about 30 GB of free disk space and downloads about 20 GB once.


WHICH DOWNLOAD IS THIS
----------------------
This is the RTX 5090 / 24 GB+ version. It is set up for: RTX 5090, 4090, 3090 or any NVIDIA card with 24 GB or more
Expected time per image: about 2-4 minutes (estimate; not measured on a 5090)

All three versions contain the same files; only the starting GPU profile differs. The installer checks
your card and offers the profile that fits it, and the effect has a GPU Profile menu you can change
any time:

  RTX 5090 class (24 GB+)   full quality, nothing swapped out of the GPU      about 2-4 min (estimate)
  RTX 3060 class (12 GB)    full quality, parts of the model wait in RAM       about 15-20 min, up to 1 hour with AE open
  Low VRAM (6-8 GB)         model swapped into the GPU piece by piece, smaller  about 12 min on a 3060 (measured);
                            working size; least accurate (can invent parts)     slower on smaller cards, can fail on 6 GB


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt      this file
  LICENSE.txt                the licence agreement
  THIRD-PARTY.txt            the open-source AI it uses, and their licences
  Install.bat                sets up the AI engine (run once)
  engine\                    the engine files Install.bat uses
  Plug-ins\ZinkTools\        the effect


INSTALLING
----------
1. You need: an NVIDIA graphics card with 6 GB or more, a current NVIDIA driver, Python 3.10, 3.11 or
   3.12 from python.org (tick "Add python.exe to PATH" when installing it), and about 30 GB free.

2. Double-click Install.bat. It asks where to put the engine (it suggests the drive with the most free
   space), then downloads Python packages and the AI weights. This can take 10-40 minutes. If your
   internet drops, run it again: finished files are kept.

3. CLOSE AFTER EFFECTS COMPLETELY. Open your After Effects plug-ins folder, usually

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

   and drag the folder  Plug-ins\ZinkTools  from this zip into it.

4. Start After Effects. In Edit > Preferences > Scripting & Expressions, tick
   "Allow Scripts to Write Files and Access Network" (the effect needs it to start the engine and
   bring the layers back; nothing is sent over the network).


USING IT
--------
1. Put a character image in a comp (a still image works best; for video, it uses the frame at the
   current time).
2. Effect > Zink Rig > ZT Auto Masker.
3. Pick a GPU Profile (or leave "As installed") and click "Mask this layer...".
4. Keep After Effects open. When the job is done, a new comp "<layer> parts" appears above your layer
   with every part as its own layer, and the original layer is switched off.

Jobs and their logs are in the "jobs" folder inside the engine folder you chose. If a job fails,
mask.log in that job's folder says why.

There is no licence key and nothing to activate. The effect itself never connects to the internet;
only Install.bat downloads (Python packages, the See-through code from GitHub, and the AI weights from
Hugging Face).


UNINSTALL
---------
Delete the engine folder you chose, %APPDATA%\ZinkTools\AutoMasker, and ZT_AutoMasker.aex.
```
