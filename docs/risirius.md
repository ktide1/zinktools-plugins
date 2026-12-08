# ZT RiSirius

ZT RiSirius is a particle effect with 216 ready-made shots: rain, snow, embers, sparks, petals, bubbles, splashes, leaves and more. Pick a preset, set position, density and size, and it follows the comp camera.

| | |
|---|---|
| Category in AE | Effect > Zink Mograph |
| Released | 2026-12-04 |
| Source | [`src/ZT_PracticalParticles.cpp`](../src/ZT_PracticalParticles.cpp) |
| Platforms | Windows (its preset browser is a Win32 window) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_PracticalParticles
```

Result: `build/out/Release/ZT_RiSirius.aex`

## How to use


### How To Use

```text
ZT RiSirius
===========

ZT RiSirius 2.4

Working with an After Effects camera

Apply RiSirius to an untransformed, comp-sized 2D solid. Enable Particles only for an overlay. Add a camera in the same comp and view Active Camera. Use comp camera is enabled by default. Try moving the camera sideways on a bubble preset or orbiting Tidal Hook. Depth spread changes the thickness of the effect. Emitter Z places it in comp pixels, with positive values extending away from a default camera. Turn off Use comp camera to recall the 2.3 framing in a comp containing a camera.

Keeping the solid 2D avoids applying AE's layer camera transform a second time. Camera support covers position, orientation and lens zoom. Other AE 3D layers composite with the resulting layer in AE's stacking order. The effect supplies no per-particle depth buffer to AE and does not simulate lens depth of field. The water surface presets project their geometry and droplets. The blue burner projects its individual jets at ordinary viewing angles. Other fire views reconstruct thickness from orthogonal emission profiles. The side views approximate the flame volume.


This Windows x64 After Effects effect contains 216 original shots across 22 families. It has its own AE match name, so projects can use it alongside ZT Offline Particles 1.x. All recipes and rendering code are compiled into the AEX. It works offline and uses the CPU.

1. Apply Effect â†’ Zink Mograph â†’ ZT RiSirius to footage, a precomp or a comp-sized solid.
2. Choose a Shot preset. Wiper Edge Runoff works directly on footage and refracts the image underneath the sliding beads. Pallet Slat Snap throws tumbling splinters in short bursts. Cutoff Wheel Exit gives sparks a bright contact point and a cooling tail.
3. Set Position, Particle density and Particle size for the shot. Shutter angle adjusts streaks on rain, spray, embers and hot metal. Incident light controls material brightness.
4. Enable Particles only to render a transparent element. Set Random seed for another repeatable arrangement. Playback speed at zero holds the initial arrangement.

| Shot family | Visible behavior |
|---|---|
| Rain curtains and snow | Shutter-length streaks or tumbling flakes cross the frame at different depths. |
| Rain on glass and rising bubbles | Beads pause and slip on glass. Bubbles oscillate and rise according to size. |
| Spray fans and drop impacts | Connected spray sheets shed short filaments and ballistic droplets. Pool impacts displace a surface, expand a crown, rebound into a jet, and send out damped ripples. |
| Ice, wood and chips | Pellets rebound. Splinters and mineral fragments rotate and change their lit silhouette. |
| Water currents and airborne motes | Particles pass through localized currents and differently lit areas. |
| Embers and hot metal | Embers drift upward and cool. Abrasive sparks spread from the contact point. |
| Leaves, seeds, fibres, paper and foil | Separate profiles model tumbling faces, seed tufts, curved strands and folded paper. |
| Glints, insect flight and surface grains | Narrow highlights sweep across facets, insects hover and grains make short hops. |

The renderer reconstructs each frame directly from time, seed and shot settings. It composites premultiplied 8-bit pixels, with eight depth strata and a bounded particle count. Rain, liquid and debris use procedural approximations. For water impacts, a finite-difference radial wave solver supplies the spreading surface disturbance. A time-dependent mesh represents the crown and rebound jet. Fans use a parametric sheet in three dimensions with edge breakup and detached droplets. These are prescribed effects for a flat pool and authored spray sources. The renderer does not simulate arbitrary moving colliders, a full 3D FLIP tank, or foam transport. Clear water samples the input image for refraction and uses fixed studio lighting for reflections. An isolated transparent layer carries highlights and coverage; apply directly to footage to see that footage refract.

Water dynamics and flames

The final two sections of the Shot preset menu contain 16 new looks. Position places the source. A size of 100% uses the authored shot scale. Set Playback speed to 0 to hold the effect. Try applying water or heat shimmer directly to the image you want to refract. On a separate transparent layer the effect can supply reflections or emission, while the plate distortion requires input pixels.

| Presets | What to watch |
|---|---|
| Spillway Veil · Glasshouse Atomizer | The larger drops fall away as fine suspended spray spreads. |
| Courtyard Cloudburst · Lamplit Drizzle | Depth, drag, crosswind and exposure determine which individual streaks the camera sees. Lower Shutter angle for shorter streaks. |
| Breakwater Spindrift · Crosswind Whitecaps | A wind pulse lifts fine water and carries it laterally. Use these over existing waves or another source of spray. |
| Plunge Pool Impact · Oblique Spill | A falling water mass strikes a shallow pool. The second trajectory carries lateral momentum into the impact. |
| Tidal Hook · Braided Undertow | A moving guide turns the body of water. Droplets leaving the turn continue with their release velocity. |
| Wick Diffusion | A compact source has a warm body, dark base notch and slender moving tip. |
| Crossdraft Torch | A lateral air current bends progressively older hot parcels away from their anchored root. |
| Blue Burner Crown | A projected ring of jets has shorter blue inner reaction fronts. |
| Shallow Pool Front | Several surface sources feed rising folds of light which turn, stretch and break apart. |
| Hearth Draft | An embedded three-dimensional velocity, fuel and heat simulation drives a six-second fire loop. Crosswind bends the projected flame as it rises. |
| Convection Column | A six-second looping pressure-projected fire study with upward transport, entrainment and cooling. |

Crosswind bends the new looks laterally. Flow breakup changes their small-scale variation. For the baked looks these controls modify the rendered result. The original trajectories and emitter geometry are fixed. Fluid detail trades sampling density for speed on the procedural looks. The pressure-projected column retains its native bake resolution at each setting. Heat shimmer refracts the plate behind the six fire looks. It defaults to 35% and can be set to zero. These four controls apply to the new sections.

What's being simulated

The two splash trajectories are original 3D position-based fluid simulations with a free surface, gravity, density constraints and viscosity. Trajectories ship inside the binary so scrubbing or rendering a late frame never needs to replay a complete fluid simulation. The live renderer reconstructs depth and an optical surface, samples the input for refraction and combines plate and studio lighting. The bending effects use a prescribed moving guide with a detached, gravity-driven spray phase. Mist and gusts use an advected concentration field plus secondary droplets.

Four flame looks follow moving and cooling parcels from localized sources and accumulate emission through the reacting layers. Torch and pool visuals additionally advect the radiance through rotating eddies. Convection Column transports velocity, reactant and heat on three independently pressure-projected planar grids, each 144 x 176 cells. The bake advances three steps per film frame, with a limited advection correction for transported scalars. The renderer interpolates the resulting six-second sequence and applies exposure, time, size, crosswind, fine distortion and compositing locally. No external simulation cache is necessary.

The plug-in uses 8-bit premultiplied layers and screen-space lighting. It has no arbitrary collision-geometry input, freely rotatable 3D volume, or whole-scene lighting solve. The high-speed studies, vendor examples and actual test images show specific behaviors. They do not establish pixel equivalence to Houdini.

Rebuild and verification

Extract the source archive, then run these commands from its root with the Windows SDK, Adobe After Effects C++ SDK, Visual Studio 2022 C++ build tools and CMake available.

`powershell
cmake -S practical_particles -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT="C:/SDK/AfterEffectsSDK"
cmake --build build --config Release
& ./build/Release/practical_particles_host.exe ./build/Release/ZT_RiSirius.aex ./frames check
& ./build/Release/practical_particles_host.exe ./build/Release/ZT_RiSirius.aex ./benchmark bench
`

The 216 menu entries are in practical_particles/looks.inl. To reproduce the new suite benchmarks use the host's fluidbench mode. This records 72 successive frames for each of three detail settings at 960 x 540 and 1920 x 1080 after warm-up. Use stress for the 4K extreme-settings and one-pixel checks. The SDK test host does not include the application timeline, additional layers, or preview caching. Regenerating the splash uses NumPy, SciPy and Numba. Regenerating the original convection field requires NumPy and OpenCV. The Hearth Draft generator uses all four packages. The supplied AEX and ordinary source rebuild use the included data.

Hearth Draft

Hearth Draft transports reactant, heat, and velocity on a 134 x 106 x 54 cell grid at 48 substeps per second, with a pressure projection, buoyancy, cooling, air entrainment, limited advection and ray-integrated emission. Its six-second baked cycle runs inside the AEX. Applying it to the original footage enables heat shimmer. Set the crosswind low and try incident light from 50 to 80 percent for a dimmer flame. The new look is appended after Convection Column. The AE category is Zink Mograph. The effect retains the previous match name for saved projects.

Harbour Bow Fan in build 5

Slot 43 renders a moving bow displacing a shallow pool. The 3D pressure solve is baked at 96 samples per second. The effect reconstructs the water surface between samples and renders fine spray separately. Use Fluid detail for preview resolution and Shutter angle for droplet streak length. The surface reflects studio lighting on black and refracts the input when Particles only is disabled.

Particle materials in build 6

The spray fans now emit finite streams that separate into drops. Ice, chips,
wood, petals and foil shade continuously as their surface turns toward the light.
Glass and spray sample the input with bilinear refraction. Select Particles only
to see the reflected light against black. To run the material fixtures after a
Release build, run ctest --test-dir build-practical-particles -C Release --output-on-failure
from the repository root.

Visual preset browser

In Effect Controls, expand ZT RiSirius and click Preset library > Browse presets....
Scroll the grid, select a collection, or type part of a preset or family name.
Hover over a tile to play its local preview. Click it to apply that shot to the
current effect instance. Escape cancels. The check mark identifies the current
shot. Previews use a fixed seed and framing with exposure adjusted for thumbnail visibility.
```


### Install - Windows

```text
ZT RiSirius
===========

ZT RiSirius is a particle effect with 216 ready-made shots: rain, snow, embers, sparks, petals, bubbles, splashes, leaves and more. Pick a preset, set position, density and size, and it follows the comp camera.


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

     Effect > Zink Mograph > ZT RiSirius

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

## Working with an After Effects camera

Apply RiSirius to an untransformed, comp-sized **2D solid**. Enable **Particles only** for an overlay. Add a camera in the same comp and view **Active Camera**. **Use comp camera** is enabled by default. Try moving the camera sideways on a bubble preset or orbiting Tidal Hook. **Depth spread** changes the thickness of the effect. **Emitter Z** places it in comp pixels, with positive values extending away from a default camera. Turn off **Use comp camera** to recall the 2.3 framing in a comp containing a camera.

Keeping the solid 2D avoids applying AE's layer camera transform a second time. Camera support covers position, orientation and lens zoom. Other AE 3D layers composite with the resulting layer in AE's stacking order. The effect supplies no per-particle depth buffer to AE and does not simulate lens depth of field. The water surface presets project their geometry and droplets. The blue burner projects its individual jets at ordinary viewing angles. Other fire views reconstruct thickness from orthogonal emission profiles. The side views approximate the flame volume.


This Windows x64 After Effects effect contains 216 original shots across 22 families. It has its own AE match name, so projects can use it alongside ZT Offline Particles 1.x. All recipes and rendering code are compiled into the AEX. It works offline and uses the CPU.

1. Apply **Effect → Zink Mograph → ZT RiSirius** to footage, a precomp or a comp-sized solid.
2. Choose a **Shot preset**. **Wiper Edge Runoff** works directly on footage and refracts the image underneath the sliding beads. **Pallet Slat Snap** throws tumbling splinters in short bursts. **Cutoff Wheel Exit** gives sparks a bright contact point and a cooling tail.
3. Set **Position**, **Particle density** and **Particle size** for the shot. **Shutter angle** adjusts streaks on rain, spray, embers and hot metal. **Incident light** controls material brightness.
4. Enable **Particles only** to render a transparent element. Set **Random seed** for another repeatable arrangement. **Playback speed** at zero holds the initial arrangement.

| Shot family | Visible behavior |
|---|---|
| Rain curtains and snow | Shutter-length streaks or tumbling flakes cross the frame at different depths. |
| Rain on glass and rising bubbles | Beads pause and slip on glass. Bubbles oscillate and rise according to size. |
| Spray fans and drop impacts | Connected spray sheets shed short filaments and ballistic droplets. Pool impacts displace a surface, expand a crown, rebound into a jet, and send out damped ripples. |
| Ice, wood and chips | Pellets rebound. Splinters and mineral fragments rotate and change their lit silhouette. |
| Water currents and airborne motes | Particles pass through localized currents and differently lit areas. |
| Embers and hot metal | Embers drift upward and cool. Abrasive sparks spread from the contact point. |
| Leaves, seeds, fibres, paper and foil | Separate profiles model tumbling faces, seed tufts, curved strands and folded paper. |
| Glints, insect flight and surface grains | Narrow highlights sweep across facets, insects hover and grains make short hops. |

The renderer reconstructs each frame directly from time, seed and shot settings. It composites premultiplied 8-bit pixels, with eight depth strata and a bounded particle count. Rain, liquid and debris use procedural approximations. For water impacts, a finite-difference radial wave solver supplies the spreading surface disturbance. A time-dependent mesh represents the crown and rebound jet. Fans use a parametric sheet in three dimensions with edge breakup and detached droplets. These are prescribed effects for a flat pool and authored spray sources. The renderer does not simulate arbitrary moving colliders, a full 3D FLIP tank, or foam transport. Clear water samples the input image for refraction and uses fixed studio lighting for reflections. An isolated transparent layer carries highlights and coverage; apply directly to footage to see that footage refract.

## Water dynamics and flames

The final two sections of the Shot preset menu contain 16 new looks. Position places the source. A size of 100% uses the authored shot scale. Set Playback speed to 0 to hold the effect. Try applying water or heat shimmer directly to the image you want to refract. On a separate transparent layer the effect can supply reflections or emission, while the plate distortion requires input pixels.

| Presets | What to watch |
|---|---|
| Spillway Veil � Glasshouse Atomizer | The larger drops fall away as fine suspended spray spreads. |
| Courtyard Cloudburst � Lamplit Drizzle | Depth, drag, crosswind and exposure determine which individual streaks the camera sees. Lower Shutter angle for shorter streaks. |
| Breakwater Spindrift � Crosswind Whitecaps | A wind pulse lifts fine water and carries it laterally. Use these over existing waves or another source of spray. |
| Plunge Pool Impact � Oblique Spill | A falling water mass strikes a shallow pool. The second trajectory carries lateral momentum into the impact. |
| Tidal Hook � Braided Undertow | A moving guide turns the body of water. Droplets leaving the turn continue with their release velocity. |
| Wick Diffusion | A compact source has a warm body, dark base notch and slender moving tip. |
| Crossdraft Torch | A lateral air current bends progressively older hot parcels away from their anchored root. |
| Blue Burner Crown | A projected ring of jets has shorter blue inner reaction fronts. |
| Shallow Pool Front | Several surface sources feed rising folds of light which turn, stretch and break apart. |
| Hearth Draft | An embedded three-dimensional velocity, fuel and heat simulation drives a six-second fire loop. Crosswind bends the projected flame as it rises. |
| Convection Column | A six-second looping pressure-projected fire study with upward transport, entrainment and cooling. |

**Crosswind** bends the new looks laterally. **Flow breakup** changes their small-scale variation. For the baked looks these controls modify the rendered result. The original trajectories and emitter geometry are fixed. **Fluid detail** trades sampling density for speed on the procedural looks. The pressure-projected column retains its native bake resolution at each setting. **Heat shimmer** refracts the plate behind the six fire looks. It defaults to 35% and can be set to zero. These four controls apply to the new sections.

### What's being simulated

The two splash trajectories are original 3D position-based fluid simulations with a free surface, gravity, density constraints and viscosity. Trajectories ship inside the binary so scrubbing or rendering a late frame never needs to replay a complete fluid simulation. The live renderer reconstructs depth and an optical surface, samples the input for refraction and combines plate and studio lighting. The bending effects use a prescribed moving guide with a detached, gravity-driven spray phase. Mist and gusts use an advected concentration field plus secondary droplets.

Four flame looks follow moving and cooling parcels from localized sources and accumulate emission through the reacting layers. Torch and pool visuals additionally advect the radiance through rotating eddies. Convection Column transports velocity, reactant and heat on three independently pressure-projected planar grids, each 144 � 176 cells. The bake advances three steps per film frame, with a limited advection correction for transported scalars. The renderer interpolates the resulting six-second sequence and applies exposure, time, size, crosswind, fine distortion and compositing locally. No external simulation cache is necessary.

The plug-in uses 8-bit premultiplied layers and screen-space lighting. It has no arbitrary collision-geometry input, freely rotatable 3D volume, or whole-scene lighting solve. The high-speed studies, vendor examples and actual test images show specific behaviors. They do not establish pixel equivalence to Houdini.

## Rebuild and verification

Extract the source archive, then run these commands from its root with the Windows SDK, Adobe After Effects C++ SDK, Visual Studio 2022 C++ build tools and CMake available.

```powershell
cmake -S practical_particles -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT="C:/SDK/AfterEffectsSDK"
cmake --build build --config Release
& ./build/Release/practical_particles_host.exe ./build/Release/ZT_PracticalParticles.aex ./frames check
& ./build/Release/practical_particles_host.exe ./build/Release/ZT_PracticalParticles.aex ./benchmark bench
```

The 216 menu entries are in `practical_particles/looks.inl`. To reproduce the new suite benchmarks use the host's `fluidbench` mode. This records 72 successive frames for each of three detail settings at 960 � 540 and 1920 � 1080 after warm-up. Use `stress` for the 4K extreme-settings and one-pixel checks. The SDK test host does not include the application timeline, additional layers, or preview caching. Regenerating the splash uses NumPy, SciPy and Numba. Regenerating the original convection field requires NumPy and OpenCV. The Hearth Draft generator uses all four packages. The supplied AEX and ordinary source rebuild use the included data.

### Hearth Draft

Hearth Draft transports reactant, heat, and velocity on a 134 x 106 x 54 cell grid at 48 substeps per second, with a pressure projection, buoyancy, cooling, air entrainment, limited advection and ray-integrated emission. Its six-second baked cycle runs inside the AEX. Applying it to the original footage enables heat shimmer. Set the crosswind low and try incident light from 50 to 80 percent for a dimmer flame. The new look is appended after Convection Column. The AE category is Zink Mograph. The effect retains the previous match name for saved projects.

## Harbour Bow Fan in build 5

Slot 43 renders a moving bow displacing a shallow pool. The 3D pressure solve is baked at 96 samples per second. The effect reconstructs the water surface between samples and renders fine spray separately. Use Fluid detail for preview resolution and Shutter angle for droplet streak length. The surface reflects studio lighting on black and refracts the input when Particles only is disabled.

## Particle materials in build 6

The spray fans now emit finite streams that separate into drops. Ice, chips,
wood, petals and foil shade continuously as their surface turns toward the light.
Glass and spray sample the input with bilinear refraction. Select Particles only
to see the reflected light against black. To run the material fixtures after a
Release build, run `ctest --test-dir build-practical-particles -C Release --output-on-failure`
from the repository root.

## Visual preset browser

In Effect Controls, expand ZT RiSirius and click **Preset library > Browse presets...**.
Scroll the grid, select a collection, or type part of a preset or family name.
Hover over a tile to play its local preview. Click it to apply that shot to the
current effect instance. Escape cancels. The check mark identifies the current
shot. Previews use a fixed seed and framing with exposure adjusted for thumbnail visibility.
