# ZT Interval Particles

Build particle bursts in After Effects with your own artwork or 136 presets for elemental attacks, weather, and more. Use a PNG, shape layer, or animated precomp as the particle. Choose a motion path, adjust spin and burst timing, and preview the result. On Windows, install the included AEX in the After Effects Plug-ins folder and reopen AE.

| | |
|---|---|
| Category in AE | Effect > Zink Mograph |
| Released | 2026-11-27 |
| Source | [`src/ZT_IntervalParticles.cpp`](../src/ZT_IntervalParticles.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_IntervalParticles
```

Result: `build/out/Release/ZT_IntervalParticles.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_IntervalParticles
./mac/install_mac.sh
```

## How it works (developer notes)

In After Effects on Windows, apply **Effect → Zink Mograph → ZT Interval Particles** to a comp-sized solid, adjustment layer, or footage. Choose a look in **Preset** or click its thumbnail in **Visual presets**. Drag **Emitter position** to place it. Enable **Particles only** for an element with its own alpha.

### Make a particle from your own artwork

1. Draw a particle on a transparent shape layer or add footage with alpha. Precompose the artwork if the look includes effects, masks, multiple layers, or animated shapes.
2. Put that source in the same comp as the solid carrying Interval Particles. Turn off the source layer's eye if you only want to see the emitted copies.
3. In **Particle designer**, set **Particle shape** to **Layer artwork**. Pick the source under **Particle artwork**. Its visible bounds are trimmed and its aspect ratio is preserved. Animated sources use the current comp frame for every copy.
4. Pick a **Preset** for the emission pattern, or choose a **Motion path**. Use **Stamp size**, **Orientation**, **Stamp rotation**, and **Spin** to place the artwork in motion. The default blend and palette preserve the source colors and alpha.
5. For procedural particles, choose any of the 31 built-in shapes. Select **Custom gradient** to vary the two colors across particles. Keyframe the designer controls in Effect Controls. To reuse your settings, select the effect and use **Animation → Save Animation Preset**. In another comp, select the artwork source again.

### Browse the library

**Preset** has 136 entries. The arrows at the foot of **Visual presets** switch families and select the first look on that page. Click a thumbnail to apply it.

The original six are followed by ten looks each in Fire, Water, Ice, Lightning, Earth, Wind, Weather, Nature, Arcane, Attacks, Cosmic, Technology, and Celebration. The new looks combine 18 motion paths with different stamps, colors, directions, sizes, speeds, spread, and emission densities. **Particles per burst** scales each recipe relative to its default density. Artwork uses a texture of up to 256 pixels on its longest edge.

### Original six

| Preset | Motion |
| --- | --- |
| Arc Portal | Two rotating filaments with particles shedding from the rim |
| Forge Sparks | An upward fan that slows and falls under gravity |
| Circuit Break | Five narrow, angled streams of icy sparks |
| Star Shells | Groups of radial sparks expanding from successive burst centers |
| Nebula Current | Three braided currents of teal dust |
| Lens Cinders | Warm motes drifting at different apparent depths and sizes |

### Time a burst

For a pop every half second in a 24 fps comp, set **Frames between bursts** to 12 and **Birth window** to 0%. Set **Lifetime** to 0.125 seconds for an empty gap between pops. Turn **Pre-roll** off to start the first burst at the layer's time origin. Increase **Birth window** to spread births through each interval. Leave **Pre-roll** on for a stream already in motion at frame zero.

Batch `n` starts at `n × interval`. Each particle is born at `(n + u × window) × interval`, where `u` is derived from the seed, batch and particle index. A particle lives for 52–100% of the chosen lifetime. Every frame can be calculated independently, including when scrubbing backward. Controls are evaluated at the current frame, so animating the seed, interval or emitter position also changes existing particles.

### Shape and render

**Emission and depth** adds humanized, accelerating, decelerating, triplet and BPM timing. The two changing-rate patterns repeat every four beats. Triplets distribute each burst's particle budget across three births. BPM mode takes its tempo from the slider. It can be linked to an AE expression. At 120 BPM and 24 fps, one beat is 12 frames.

For a deeper **Nebula Current**, try **Volume depth** at 110%, **Orbit yaw** at 28° and **Aperture** at 1.7. Animate yaw to see near and far particles move against each other. This camera is internal to the effect. **Cinder edge feather** at 96% fades the rectangular corners of Lens Cinders. **Golden-angle shells** spaces Star Shells' rays over a sphere. These controls default to the original look.

### Emit from artwork and steer the flow

1. Make a comp-sized precomp containing a shape, painted alpha, or masked image. Choose **Layer inputs → Emit from → Layer alpha** and pick that precomp under **Emitter alpha layer**. Transparent pixels emit nothing. For particles resting on the outline, start with Arc Portal and set spread, launch speed and curl to zero.
2. Choose a **Flow map (RG)** layer. Red pushes right, green pushes down, and RGB (128,128,0) is stationary. Alpha scales the strength. Set **Map speed** to 500 for a clearly visible drift. Speed is expressed in pixels per second at 1080 comp height. A 64 × 64 velocity grid is sampled along each trajectory in eight steps.
3. Select a second silhouette under **Morph target alpha** and animate **Morph** from 0 to 100%. The same seeded particle moves to the same target sample on every seek. The two silhouettes each use 4,096 samples weighted by their full-resolution alpha.

Inputs are fitted to the frame in layer space. Precompose transformed artwork to bake its placement into the source. The field and masks are read at the current frame. Animated maps reshape existing particles. The original six presets work with the layer inputs off.

### Cataclysm embers

In **ZT Cataclysm**, load a baked scene and set **Ember finish → Interval glow**. Compare **Output → Embers** with **Beauty RGBA**. Both finishes use the ember positions in the same gas bake, including their movement around the solver's obstacles. Interval glow projects those positions through Cataclysm's AE camera and uses the shared particle renderer. Float projects retain values above 1 in this pass. Classic stays the default.

### Rendering controls

**Emitter and forces** controls spread, launch speed, gravity, drag and curl. The ballistic presets use linear drag. With drag coefficient `d` and age `t`, velocity contributes displacement proportional to `(1 − exp(−dt)) / d`. Gravity contributes `(t − (1 − exp(−dt)) / d) / d`. At zero drag the terms become `t` and `t²/2`.

**Particle finish** controls sprite size, velocity streak length, halo, exposure and tint. Dense overlapping particles feed a bloom pass. Burst density scales down automatically if the live batch window exceeds 98,304 particle candidates.

**Automatic** prefers Direct3D 11 with hardware compute and falls back to CPU. **GPU required** reports an error if hardware rendering is unavailable. Particle motion and rasterization run on the GPU. Bloom and the final composite run on the CPU. The effect supports multi-frame rendering and 8-bpc processing. The browser preview uses the CPU renderer.
