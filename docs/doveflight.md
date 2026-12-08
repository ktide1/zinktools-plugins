# ZT Dove Flight 3D

White doves with real feathers flying in 3D through the comp camera: wander, spiral, orbit, scatter, land or follow a path, in manga ink, cel or soft light.

| | |
|---|---|
| Category in AE | Effect > Zink 3D |
| Released | 2026-12-05 |
| Source | [`src/ZT_DoveFlight3D.cpp`](../src/ZT_DoveFlight3D.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_DoveFlight3D
```

Result: `build/out/Release/ZT_DoveFlight3D.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_DoveFlight3D
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Dove Flight 3D
=================

White doves with real feathers flying in 3D through the comp camera: wander, spiral, orbit, scatter, land or follow a path, in manga ink, cel or soft light.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  HOW TO USE.txt           how to use the effect
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Dove Flight 3D

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark, and it
never connects to the internet.


IF THE EFFECT DOES NOT APPEAR
-----------------------------
* Make sure After Effects was fully restarted, and that the .aex file is inside
  the Plug-ins folder (a subfolder of it is fine).

* An older Zink Tools release left in the Plug-ins folder can stop After
  Effects loading anything at all. Remove it first.

* This plugin is Windows only. It will not run on macOS.
```


### How To Use

```text
ZT Dove Flight 3D

White doves built from real feathers, flying in 3D through the comp camera.

1. Apply it to a comp-sized solid or straight onto your footage. Leave the layer 2D: the effect places the birds in 3D itself.
2. Pick a Flight Mode, then set Doves and Wingspan. Flock Centre, Centre Depth and the Area sliders set where the flock flies.
3. Add a camera if you want one. With Use Comp Camera on, moving the camera shows the birds from the new angle.
4. Pick a Style. Put Light Position on your light burst: the side of each bird facing away from it gets screentone, and Backlight Glow makes the edges glow.

Flight modes
- Wander: each bird loops slowly inside the area.
- Glide Across: the flock crosses the frame along one heading.
- Spiral Ascend: the birds circle and climb.
- Orbit: the birds circle at one height.
- Scatter Burst: the doves sit on the Perch point, then burst up and out at the start time.
- Fly In & Land: the flock arrives, flares and lands on the Perch point.
- Fly Past Camera: the birds pass the lens.
- Hover In Place: wings beating, tail fanned, feet down.
- Manual Path: keyframe Perch / Manual Point and the flock follows it, banking into turns.

Styles: Manga Ink, Cel 2-Tone, Soft Feather, Silhouette, Holy Glow.
Wing Pose can force flapping, gliding, soaring, hovering or perched wings for every bird.
Output: Over Layer, Doves Only (transparent), Ink Lines Only, Matte.
```
