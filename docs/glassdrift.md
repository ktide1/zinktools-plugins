# ZT Glass Drift

ZT Glass Drift 1.1 scatters beveled glass through your shot. Each shard refracts the image and catches the light as it turns. Place the foreground pane at your character's depth and the active After Effects 3D camera moves through the field with parallax. Install on Windows x64 by unzipping the download and copying ZT_GlassDrift.aex into your After Effects Support Files/Plug-ins folder with AE closed. Relaunch AE and apply Zink Studio > ZT Glass Drift to a comp-sized 2D adjustment layer above your shot.

| | |
|---|---|
| Category in AE | Effect > Zink Studio |
| Released | 2026-11-27 |
| Source | [`src/ZT_GlassDrift.cpp`](../src/ZT_GlassDrift.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_GlassDrift
```

Result: `build/out/Release/ZT_GlassDrift.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_GlassDrift
./mac/install_mac.sh
```

## How it works (developer notes)

ZT Glass Drift projects rotating, beveled pieces of glass over a shot. The broad faces sample the current image at a slight offset. When a piece turns nearly edge-on, its narrow cut catches the light. The foreground pane has its own position and three rotation controls.

## First shot

1. Install `ZT_GlassDrift.aex` in the Windows After Effects plug-ins directory with After Effects closed. On the next launch, find **ZT Glass Drift** under **Zink Studio** in Effects & Presets.
2. Apply it to a footage layer or a precomp containing the whole shot. Set **Look** to **Crossing Pane** and place **Hero Centre** over a recognizable contour such as an eye, shoulder or sleeve.
3. Adjust **Hero Roll** to set the line of the crossing. **Hero Orientation** and **Hero Tilt** turn the pane toward or away from the viewer. **Refraction** offsets the contour inside the pane. **Magnification** changes its scale. Watch both the edge and the visible image inside the glass.
4. Play the shot. For hand-keyed staging, set **Drift** and **Tumble** to zero and animate the hero controls. For procedural motion blur, set **Shutter Angle** to 120–180 degrees. Three samples give faster feedback and nine give smoother edges in fast tumbles.

## Matching the shots

| Reference moment | Starting look | Adjustment |
|---|---|---|
| Wide field around both figures at the opening | Deep Field | Set Field Size first, then Field Shards and Seed to distribute the silhouettes. |
| Small chips around the shoulder | Needle Splinters | Reduce Hero Size to zero for a field-only pass. Raise Rim Light to separate slivers from dark fabric. |
| Large transparent shard crossing the girl near 0:34 | Crossing Pane | Move Hero Centre onto the shoulder. Increase Hero Size for a frame-spanning pane. Adjust Light Angle while watching the long bevel. |

**Field Shards** sets the base population. Needle Splinters multiplies it by 1.5. **Seed** changes the surrounding shapes and leaves the foreground pane in place. **Time Offset** scrubs the procedural motion. **Corner Glints** concentrates highlights on a cut corner as it turns into the light. **Dispersion** separates the red and blue samples inside the glass.

## Compositing

For a camera move, put Glass Drift on a **comp-sized 2D adjustment layer** above your footage and 3D layers, in the same comp as the camera. Leave its layer transforms at their defaults. **Camera → Active Comp Camera** is the default. Camera position, rotation and zoom project the panes at their individual depths. The hero starts at AE world Z = 0. Set **Hero Centre** to the subject's world X/Y and **Hero Depth (AE Z px)** to its world Z to place the pane at the subject. Set **Drift** and **Tumble** to zero to hold the glass still during the move.

With no active camera the effect uses its original framing. Choose **Camera → Layer Space** for that same framing in a comp with a camera, including when you want AE to move the finished effect as a single 3D card. A camera in a parent comp projects a precomp as a layer. Put Glass Drift in the parent comp when its camera should move through the individual shards.

The renderer sorts panes by camera depth and samples the current input for reflection and refraction. **Composite** includes the footage. **Isolated Glass** puts the sampled shards on transparency. **Coverage Matte** gives geometric coverage. **Edge and Specular** gives the light contribution on transparency. Procedural shutter samples integrate camera and glass movement over the current footage frame.

## Build verification

The Windows x64 binary passed the 8- and 16-bpc native test host, including all looks and outputs, exact bypass, concurrent rendering, shutter sampling and half-resolution positioning. In After Effects Beta 26.5x44, a stationary, flat hero pane matched a native 3D shape of the same dimensions through a truck, dolly, orbit with roll and lens zoom. Thresholded silhouettes had over 99% intersection over union in each visible pose. Both disappeared when the camera passed the plane.
