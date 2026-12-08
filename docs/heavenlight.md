# ZT Heaven Light

A heaven-opening sky: volumetric 3D clouds part around a light source, god rays pour through the gap and cross-star sparkles twinkle in the air. Pick a Real or Manga look (screentone and inked clouds), choose Drift, Roll In, Part Open, Rise or Pulse and animate Progress, and fly a comp camera through the clouds. Every pass has its own output for compositing, and Behind Input keeps a cut-out character in front.

| | |
|---|---|
| Category in AE | Effect > Zink Light |
| Released | 2026-12-05 |
| Source | [`src/ZT_HeavenLight.cpp`](../src/ZT_HeavenLight.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_HeavenLight
```

Result: `build/out/Release/ZT_HeavenLight.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_HeavenLight
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Heaven Light
===============

A heaven-opening sky: volumetric clouds part around a light source, god rays
pour through the gap, and cross-star sparkles twinkle in the air. Two looks:
Real (soft lit clouds, warm core) and Manga (screentone, inked clouds,
white-out burst).


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  HOW TO USE.txt           a short how-to
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Heaven Light

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark, and it
never connects to the internet.


IF THE EFFECT DOES NOT APPEAR
-----------------------------
* Make sure After Effects was fully restarted, and that the .aex file is inside
  the Plug-ins folder (a subfolder of it is fine).

* You do NOT need the Visual C++ redistributable for this plugin. It is
  statically linked, so there is no separate runtime to install.

* The clouds render on the graphics card (DirectX 11). With no suitable
  graphics card the effect switches to the processor by itself; it is slower
  but looks the same. On a Mac the clouds always render on the processor
  (there is no DirectX), at a lower internal resolution, so they are a little softer.

* An older Zink Tools release left in the Plug-ins folder can stop After
  Effects loading anything at all. Remove it first.

* This plugin is Windows only. It will not run on macOS.
```


### How To Use

```text
ZT Heaven Light: how to use
===========================

QUICK START
-----------
1. Put the effect on a solid (Layer > New > Solid, comp size). With the
   default Composite: Replace Input it paints a full sky.
2. Pick a Look: Real or Manga.
3. Pick an Animation, then keyframe Progress from 0 to 100 over the reveal.
   With no keyframes, Speed keeps the clouds drifting on their own.
4. Move Light Position to where the light should break through.

Add a 3D camera to the comp and leave Use Comp Camera on: the clouds are a real
3D volume, so the camera can push in, orbit or crane through them.


ANIMATION (Progress 0 to 100)
-----------------------------
  Drift       clouds drift past a steady light
  Roll In     the cloud sea rolls up from below toward the light
  Part Open   the clouds part outward and the opening widens (default)
  Rise        the clouds sink away and reveal the burst
  Pulse       the light swells and flashes, the rays breathe


OUTPUT (one pass at a time, for your own compositing)
-----------------------------------------------------
  All                  the finished picture
  Volumetric Clouds    clouds only
  God-Light Burst      the rays, blocked where clouds sit in front of the light
  Sparkles             the stars (and soft bokeh in Real)
  Core Glow            the glow and white-out
  Cloud Matte          cloud opacity, as a matte

Each pass also has its own amount slider in its group.


COMPOSITE
---------
  Replace Input   paints the sky over the layer
  Over Input      clouds and light over your footage
  Behind Input    keeps a cut-out character (a layer with alpha) in front
  Effect Only     the effect alone, with transparency


TIPS
----
* Manga: Tone Size sets the screentone dot size, Ink Lines the outline weight.
* Cloud Quality: Draft while you work, High for the final render.
* Renderer: leave it on GPU. It falls back to the processor by itself.
* The effect makes the sky and the light only. Put your own characters or art
  on top, or use Behind Input on a cut-out layer.
```

## How it works (developer notes)

Heaven-opening light for After Effects. It renders volumetric clouds around a
light source, radial god rays occluded by those clouds, cross-star sparkles,
and a core glow. There are two looks: Real (soft lit volume, warm core) and
Manga (ink-edged clouds, screentone, white-out burst).

Match name `Zink ZT Heaven Light`, category **Zink Tools**. Keyless: it works
straight after install, with no activation step.

## Use it in 4 steps

1. Put the effect on a solid, an adjustment layer or footage.
   - With the default **Composite: Replace Input**, it paints a full sky.
   - On footage, use **Over Input** to put clouds and light over the shot.
   - Use **Behind Input** to keep a cut-out character in front.
2. Pick the **Look** (Real / Manga) and the **Animation**.
3. Keyframe **Progress** from 0 to 100 over the reveal. Without keyframes,
   **Speed** keeps the clouds drifting.
4. Place the light with **Light Position**. Add a 3D camera and leave
   **Use Comp Camera** on: the clouds are a real volume, so the camera can
   push in, orbit or crane through them.

## Animation modes (Progress 0 → 100)

| Mode | What it does |
|---|---|
| Drift | Clouds drift past a steady light. |
| Roll In | The cloud sea rolls up from below toward the light. |
| Part Open | The clouds part outward from the light and the opening widens. This is the default. |
| Rise | The clouds sink away and reveal the burst. |
| Pulse | The light swells and flashes, and the rays breathe. |

## Passes (Output menu)

Each pass has its own amount slider.

| Output | Contents |
|---|---|
| All | Final composite. |
| Volumetric Clouds | Clouds only, premultiplied on black. |
| God-Light Burst | Radial rays, blocked where clouds stand in front of the light. |
| Sparkles | 4/6/8-point stars, plus bokeh in Real. |
| Core Glow | Core glow and white-out. |
| Cloud Matte | Cloud opacity, as a matte for your own grading. |

## Stage order

1. Clouds are ray-marched on the GPU (Direct3D 11 compute).
   - Volume: a Perlin-Worley 128³ noise volume.
   - Lighting: a point-light lightmarch, dual-lobe Henyey-Greenstein scattering, powder and ambient occlusion.
2. Light visibility: a screen-space march of the cloud transmittance in front of the light.
3. Rays, core glow and white-out are built from that visibility.
4. Sparkles are placed in 3D around the light and projected through the comp camera. Clouds hide the ones behind them.
5. The look and composite are applied.
   - Manga: halftone at 45°, ink from cloud contours, and a white-out that fades into the dots.

If the GPU is missing or lost, the effect falls back to the CPU on its own (or
choose **Renderer: CPU**). The CPU path uses a 64³ volume, marched at reduced
resolution and upsampled, and stays close to the GPU frame.

## What it does not do

- No doves, stairs, figures or architecture: it makes the sky and light only.
  Composite your own art with **Behind Input** or a layer on top.
- Manga cloud outlines are smooth blobs. They are not the hand-drawn scalloped
  billow of a real panel.
- Under Multi-Frame Rendering, frames render one at a time, because the
  comp-camera read is not thread-safe.
- Clouds are a procedural volume, not a simulation: they do not react to
  layers in the comp.

## Performance (RTX 3060)

| Frame | Time |
|---|---|
| 960×540, Normal quality, cloud march | about 15–30 ms |
| 1920×1080, Normal quality | about 0.3 s |
| First frame (builds the noise volume and the shader) | about 0.8 s |

## Verification done

- Offline harness `tests/heavenlight_preview.cpp`: 109 checks pass.
  - Every look × mode × Progress, all 6 outputs and 4 composites.
  - Two 48-frame sequences with no pops.
  - Five comp-camera moves (default camera = no camera).
  - GPU vs CPU, Full vs Half.
  - No NaN or black frames.
- Host test `tests/heavenlight_host_test.cpp` loads the built `.aex`: 15 checks pass.
  - Flags match the PiPL; params; all modes, views and composites.
  - Effect Only alpha; the clock and Progress move the picture.
  - CPU renderer, half resolution.
- Contact sheets checked against the reference panels:
  `tests/out/heavenlight/compare_reference_vs_plugin.jpg`.
- Not yet seen inside After Effects.

## Build

```
cmake -S heavenlight -B build_heavenlight -A x64
cmake --build build_heavenlight --config Release
build_heavenlight\Release\heavenlight_preview.exe tests\out\heavenlight\full tests\plates\heavenlight
build_heavenlight\Release\heavenlight_host_test.exe build_heavenlight\out\Release\ZT_HeavenLight.aex tests\out\heavenlight\host
```
