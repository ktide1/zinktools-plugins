# ZT Particle Breakup

ZT Particle Breakup turns any layer into coloured dust that blows away. Animate Progress and choose Wind Sweep, Radial Burst or Patch Erosion, with wind, turbulence, drag and gravity. Play it backwards to assemble the layer out of dust.

| | |
|---|---|
| Category in AE | Effect > Zink Generate |
| Released | 2026-12-04 |
| Source | [`src/ZT_ParticleBreakup.cpp`](../src/ZT_ParticleBreakup.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_ParticleBreakup
```

Result: `build/out/Release/ZT_ParticleBreakup.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_ParticleBreakup
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT Particle Breakup
===================

ZT Particle Breakup

ZT Particle Breakup 1.0 converts visible layer pixels into colored dust. It samples premultiplied color and alpha from a seeded grid, releases fragments along a moving front and moves them with wind, turbulence, drag and gravity. The layer can be scrubbed or reversed by animating one parameter.

Use in After Effects

1. With After Effects closed, copy the Windows x64 AEX into the desired After Effects plug-ins folder. Restart After Effects.
2. Place text, an image or a cutout in a composition-sized transparent precomp. Apply Zink Tools > ZT Particle Breakup to that precomp. Its bounds define the space available for flying particles.
3. Animate Progress from 0 to 100. Choose Wind Sweep, Radial Burst or Patch Erosion. Wind Direction uses screen coordinates, with 0 deg pointing right and 90 deg down. Drag Burst Origin to choose the center of the radial mode.
4. Set Grain Size in pixels at 1080p. Increase Travel to send dust farther. Spread fans it out, Turbulence bends the flow, Air Drag slows it and positive Gravity pulls it down. The Output popup offers composite, remaining source, particles and a white release-edge matte.

The optional Make Particle Breakup Demo.jsx builds a six-second composition with editable DUST text, a dark background and Progress keyframes. Run it with File > Scripts > Run Script File after installation. The script was syntax-checked; its AE interface was not exercised.

Visual reference and scope

The visual reference is the publisher's DUST animation. The title progressively loses its left edge; warm fragments lift off that edge, travel diagonally downward and clear the source. The 3D subject and burst clips provided additional cues for preserving material colors and varying launch direction. The demo uses different artwork, timing and unknown compositing settings. The reference is visible at the end of this paragraph. [Publisher product page](https://aescripts.com/disintegration-pro/) · [DUST motion reference](https://aescripts.com/media/author/author_media/mahicg/DisintegrationPro/d1.gif)

| AEX fixture | Release | Observation |
| --- | --- | --- |
| Editable-style orange title, early | Wind sweep begins at the leading edge | Other letters stay intact. |
| Title, middle | Letter fragments travel together and spread | Larger grains hold bright areas; fine grains soften the plume. |
| Metallic relief, middle | Irregular broad front crosses a round opaque center | Released particles retain the cool source colors. |
| Title and relief, late | The last source fragments detach | Dust thins to transparent by 100% Progress. |
| Alternative seed and reversed wind | Release starts from the other side | The plume follows the changed wind on consecutive frames. |

The first render dissipated close to the emitting letters. The second pass increased grain coverage, added fine fragments with their own velocities, and lengthened travel and lifetime. The result has a broader, more diffuse plume than the publisher example. This independent renderer implements 2D source breakup. Third-party path following, custom texture layers, 2.5D depth/defocus, GPU acceleration and native 32-bpc processing are outside this build. The supplied original AEX was not executed.

Verification

The native SDK harness loads the delivered AEX and calls setup, parameter setup, render and shutdown. Tests cover exact neutral passthrough, a transparent endpoint, scrub-repeat equality, seed variation, output passes, premultiplied translucent colors, three release modes, and the radial center at Half. The 640x360 full / 320x180 half radial alpha difference averaged 9.70 levels out of 255 after a 2x2 box reduction. The final contact sheets and a decoded preview strip were opened and inspected. Interactive AE rendering, preview cache behavior, saved-project reopening, and parity against an original AEX render are unverified.

The Windows x64 binary exports EntryPointFunc and imports KERNEL32.dll. The rendering path uses CPU memory and has no networking code or external models. Its 8-bpc CPU render is independent per frame and advertises threaded rendering. The test runs measured one frame at a time.

| Frame | First measured frame | Median | p95 |
| --- | ---: | ---: | ---: |
| 960x540 | 7.15 ms | 4.82 ms | 6.86 ms |
| 1920x1080 | 11.69 ms | 8.14 ms | 12.14 ms |
| 3840x2160 | 30.72 ms | 23.32 ms | 31.96 ms |

Intel Core i7-14700K, Windows x64, Release MSVC 19.44, 8-bpc RGBA input, high host quality. Synthetic relief medal on transparency, default Wind Sweep, seed 17. Each row has four warmup frames and 36 changing Progress values from 20 to 69. The first measured frame follows setup and fixture allocation. Times cover SDK render calls only.

Rebuild and reproduce

The source archive includes the effect, shared headers, generated PiPL, isolated CMake project, starter script, SDK test runner and review script. Supply Adobe's After Effects C++ SDK, Visual Studio 2022 C++ build tools, CMake and the Windows SDK. Run from the extracted source root.

`powershell
cmake -S particle_breakup -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT="(local test file)
cmake --build build --config Release
New-Item -ItemType Directory -Force frames
build/Release/particle_breakup_host.exe build/Release/ZT_ParticleBreakup.aex frames
python particle_breakup/review.py frames review
`

The optional Python media step requires NumPy, Pillow, FFmpeg and the Windows Segoe UI font. The native plug-in itself does not use those dependencies.
```


### Install - Windows

```text
ZT Particle Breakup
===================

ZT Particle Breakup turns any layer into coloured dust that blows away. Animate Progress and choose Wind Sweep, Radial Burst or Patch Erosion, with wind, turbulence, drag and gravity. Play it backwards to assemble the layer out of dust.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  LICENSE.txt              the licence agreement
  HOW TO USE.txt           the controls
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Particle Breakup

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark, and it
never connects to the internet.


IF THE EFFECT DOES NOT APPEAR
-----------------------------
* Make sure After Effects was fully restarted, and that the .aex file is inside
  the Plug-ins folder (a subfolder of it is fine).

* You do NOT need the Visual C++ redistributable for this plugin. It is
  statically linked, so there is no separate runtime to install.

* An older Zink Tools release left in the Plug-ins folder can stop After
  Effects loading anything at all. Remove it first.

* This plugin is Windows only. It will not run on macOS.
```

## How it works (developer notes)

ZT Particle Breakup 1.0 converts visible layer pixels into colored dust. It samples premultiplied color and alpha from a seeded grid, releases fragments along a moving front and moves them with wind, turbulence, drag and gravity. The layer can be scrubbed or reversed by animating one parameter.

## Use in After Effects

1. With After Effects closed, copy the Windows x64 AEX into the desired After Effects plug-ins folder. Restart After Effects.
2. Place text, an image or a cutout in a composition-sized transparent precomp. Apply **Zink Tools → ZT Particle Breakup** to that precomp. Its bounds define the space available for flying particles.
3. Animate **Progress** from 0 to 100. Choose **Wind Sweep**, **Radial Burst** or **Patch Erosion**. **Wind Direction** uses screen coordinates, with 0° pointing right and 90° down. Drag **Burst Origin** to choose the center of the radial mode.
4. Set **Grain Size** in pixels at 1080p. Increase **Travel** to send dust farther. **Spread** fans it out, **Turbulence** bends the flow, **Air Drag** slows it and positive **Gravity** pulls it down. The **Output** popup offers composite, remaining source, particles and a white release-edge matte.

The optional **Make Particle Breakup Demo.jsx** builds a six-second composition with editable DUST text, a dark background and Progress keyframes. Run it with File → Scripts → Run Script File after installation. The script was syntax-checked; its AE interface was not exercised.

## Visual reference and scope

The visual reference is the publisher's DUST animation. The title progressively loses its left edge; warm fragments lift off that edge, travel diagonally downward and clear the source. The 3D subject and burst clips provided additional cues for preserving material colors and varying launch direction. The demo uses different artwork, timing and unknown compositing settings. The reference is visible at the end of this paragraph. [Publisher product page](https://aescripts.com/disintegration-pro/) · [DUST motion reference](https://aescripts.com/media/author/author_media/mahicg/DisintegrationPro/d1.gif)

| AEX fixture | Release | Observation |
| --- | --- | --- |
| Editable-style orange title, early | Wind sweep begins at the leading edge | Other letters stay intact. |
| Title, middle | Letter fragments travel together and spread | Larger grains hold bright areas; fine grains soften the plume. |
| Metallic relief, middle | Irregular broad front crosses a round opaque center | Released particles retain the cool source colors. |
| Title and relief, late | The last source fragments detach | Dust thins to transparent by 100% Progress. |
| Alternative seed and reversed wind | Release starts from the other side | The plume follows the changed wind on consecutive frames. |

The first render dissipated close to the emitting letters. The second pass increased grain coverage, added fine fragments with their own velocities, and lengthened travel and lifetime. The result has a broader, more diffuse plume than the publisher example. This independent renderer implements 2D source breakup. Third-party path following, custom texture layers, 2.5D depth/defocus, GPU acceleration and native 32-bpc processing are outside this build. The supplied original AEX was not executed.

## Verification

The native SDK harness loads the delivered AEX and calls setup, parameter setup, render and shutdown. Tests cover exact neutral passthrough, a transparent endpoint, scrub-repeat equality, seed variation, output passes, premultiplied translucent colors, three release modes, and the radial center at Half. The 640×360 full / 320×180 half radial alpha difference averaged 9.70 levels out of 255 after a 2×2 box reduction. The final contact sheets and a decoded preview strip were opened and inspected. Interactive AE rendering, preview cache behavior, saved-project reopening, and parity against an original AEX render are unverified.

The Windows x64 binary exports EntryPointFunc and imports KERNEL32.dll. The rendering path uses CPU memory and has no networking code or external models. Its 8-bpc CPU render is independent per frame and advertises threaded rendering. The test runs measured one frame at a time.

| Frame | First measured frame | Median | p95 |
| --- | ---: | ---: | ---: |
| 960×540 | 7.15 ms | 4.82 ms | 6.86 ms |
| 1920×1080 | 11.69 ms | 8.14 ms | 12.14 ms |
| 3840×2160 | 30.72 ms | 23.32 ms | 31.96 ms |

Intel Core i7-14700K, Windows x64, Release MSVC 19.44, 8-bpc RGBA input, high host quality. Synthetic relief medal on transparency, default Wind Sweep, seed 17. Each row has four warmup frames and 36 changing Progress values from 20 to 69. The first measured frame follows setup and fixture allocation. Times cover SDK render calls only.

## Rebuild and reproduce

The source archive includes the effect, shared headers, generated PiPL, isolated CMake project, starter script, SDK test runner and review script. Supply Adobe's After Effects C++ SDK, Visual Studio 2022 C++ build tools, CMake and the Windows SDK. Run from the extracted source root.

```powershell
cmake -S particle_breakup -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT="(local test file)
cmake --build build --config Release
New-Item -ItemType Directory -Force frames
build/Release/particle_breakup_host.exe build/Release/ZT_ParticleBreakup.aex frames
python particle_breakup/review.py frames review
```

The optional Python media step requires NumPy, Pillow, FFmpeg and the Windows Segoe UI font. The native plug-in itself does not use those dependencies.
