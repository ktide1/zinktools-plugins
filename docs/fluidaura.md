# ZT Fluid Aura

An aura that really flows: a fluid simulation runs off the edge of your character, so flame tongues peel away from the silhouette and curl upward. It bursts open with a flash, a shockwave ring and flames that rush out, then settles into steady fire and can burn out on cue. Six styles from cel flame to cursed, electric, holy and super, timed by Open At or by animating the Power slider, with a character matte for opaque plates and separate aura, glow, rim light and spark passes.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-12-05 |
| Source | [`src/ZT_FluidAura.cpp`](../src/ZT_FluidAura.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_FluidAura
```

Result: `build/out/Release/ZT_FluidAura.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_FluidAura
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Fluid Aura
=============

An aura that really flows. A fluid simulation runs off the edge of your character, so flame tongues peel away from the silhouette and curl upward. It bursts open with a flash, a shockwave ring and flames that rush out, then settles into steady flowing fire.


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

     Effect > Zink Tools > ZT Fluid Aura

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


### How To Use

```text
ZT Fluid Aura - how to use
==========================

GET STARTED
-----------
1. Put the effect on a character layer that has transparency around the
   character (a cut-out, a roto, or a precomp with a matte).
   On a plate with no transparency, choose the cut-out as Character Matte:
   the aura then burns behind the character, over the plate.
   Leave room above the head: use a comp-size layer or precomp. The flames
   are cut where the layer ends.

2. Pick a Style:
     Cel Flame      3-tone cel fire with an ink line, drawn on twos
     Soft Ki        soft glowing energy
     Dark / Cursed  black-purple flames with a bright edge and dark haze
     Electric       blue energy with lightning arcs
     Holy           white-gold light flames with sparkles
     Super          gold spiky flames, on twos

3. Set Open At (seconds, layer time) to the beat where the aura should burst
   open. Open Length sets how long the burst takes to settle.

4. Shape it with Flame Height, Spread, Turbulence, Swirl, Wind, Rise Speed and
   Emit From Whole Body. Animate On holds the drawings on twos or threes.


THE OPENING
-----------
At Open At the character flashes, a shockwave ring runs out along the
silhouette, and the flames rush outward. They then burn back and settle into
steady flowing flames after about a second. Burst, Shockwave Ring and Flare
set how strong each part is (0 turns it off).

Close At makes the aura lift off and burn out over Close Length. 0 = never.


TIMING
------
  Open At Time    opens at Open At
  Keyframe Power  follows the Power slider: every time Power rises from 0 the
                  aura bursts open; when it drops, the flames lift off
  Always On       already burning, no opening


LAYERING AND PASSES
-------------------
Layering: Behind + Front Wisps (some flames lap over the edge of the body),
Behind Only, or In Front.

Output gives each part on its own for compositing: Composite, Aura Only,
Glow Only, Rim Light Only, Sparks Only, Heat Matte.

Colours: set Colours to Custom to choose your own Core, Mid, Outer and Line
colours.


GOOD TO KNOW
------------
* Scrubbing, RAM preview and final renders always give the same frame.
* Sim Detail: Fast, Standard or Fine. Standard renders a 1920x1080 frame in
  about a quarter of a second on a recent PC.
* The aura follows the character's shape on the current frame, so a
  character moving fast carries the aura with it.
* No flames come from where the character is cut off by the layer edge.
* 8-bit projects. In 16 or 32-bit projects After Effects converts the layer.
```

## How it works (developer notes)

`Effect > Zink Tools > ZT Fluid Aura` (match name `Zink ZT Fluid Aura`, Glo 6, Glo2 134217728, eVER 524291).
Files: `ZT_FluidAura.cpp` (params only), `ZTFX_FluidAura.h` (renderer), `fluidaura/CMakeLists.txt`
(standalone build into `build_fluidaura/`), `tests/fluidaura_preview.cpp`, `tests/fluidaura_host_test.cpp`,
`tests/fluidaura_sheets.py`, `tests/fluidaura_make_plate.py`, plates in `tests/plates/fluidaura/`.

An aura that really flows. A 2D fluid (velocity + heat: semi-Lagrangian advection, MacCormack heat,
buoyancy, curl-noise turbulence, vorticity confinement, red-black SOR pressure projection) is emitted from
the edge of the character's alpha, so flame tongues peel off the silhouette and curl upward. The low-res
heat field is then **drawn**, not blurred: clamped Catmull-Rom upsample, flowing detail warp, threshold bands
with one-pixel anti-aliasing and an ink line on the outer contour.

What it does differently from the older auras (Power / Anime Flame / Anime / Spirit / Battle / Moe Aura):
those are a blurred silhouette or point-centred strokes pushed by noise, with no opening. This one is a
simulation, so the flames have momentum, swirl and burn out; and it opens.

## Use it in 4 steps

1. Put it on a character layer that has alpha (a cut-out, a roto, a ZT Matte precomp). On an opaque plate,
   pick the cut-out as **Character Matte** instead: the aura burns behind the character, over the plate.
   Give the layer room above the head (comp-size precomp); the effect does not expand the layer.
2. Pick a **Style**. Leave **Timing = Open At Time** and set **Open At** to the beat where the aura should
   burst open (layer time, seconds).
3. Shape it: **Flame Height**, **Spread** (emission band, px @1080), **Turbulence**, **Swirl**, **Wind**,
   **Emit From Whole Body**. **Animate On** holds drawings on twos / threes (Cel, Dark, Super default to twos).
4. Set **Close At** if it should burn out. For hand-timed power-ups use **Timing = Keyframe Power** and
   keyframe **Power**: every rise from 0 fires the opening, a drop lifts the flames off.

## Opening and closing

| Time after Open At (Open Length 1 s) | What happens |
|---|---|
| 0 - 0.1 s | impact flash: radial flare + spokes at each character's chest (one per character), body flashes toward the core colour |
| 0 - 0.6 s | shockwave ring runs out along the silhouette (distance field contour), second thinner ring, inner wash |
| 0 - 0.5 s | burst: emission x3.5, the body itself emits, an expansion source in the pressure solve pushes the flames out, radial sparks thrown off |
| 0.5 - 1.2 s | burst flames break up and burn out (subtractive cooling, no speckle) |
| 1.2 s on | steady flowing aura |
| Close At + Close Length | emission fades, flames get an upward lift and faster burn-out, layer returns to itself |

## Styles

| Style | Drawing | Extras |
|---|---|---|
| Cel Flame | 3-tone cel (red / orange / pale yellow) with dark ink line, on twos | embers |
| Soft Ki | soft light ramp, screen blend, blue-white | sparkles |
| Dark / Cursed | near-black fill, purple bands, bright magenta line, dark haze | dark motes |
| Electric | soft blue light | lightning arcs re-drawn 12x/s, with forks |
| Holy | soft white-gold flames, screen | sparkles, strong rim |
| Super | gold 3-tone, very vertical spiky tongues, on twos | embers + a few arcs |

Colours: **Colours = Custom** replaces the style's Core / Mid / Outer / Line colours.

## Passes (Output)

Composite, Aura Only (flames + ring + flare, unmasked, for layering under the character), Glow Only,
Rim Light Only (inside the body edge, lit by nearby flames), Sparks Only, Heat Matte (grey heat field).
**Layering**: Behind + Front Wisps (some tongues lap over the edge of the body, never deep inside it),
Behind Only, In Front.

## Determinism, and why it is built this way

AE renders frames in any order, so nothing is stored. Each render re-simulates from rest: runs start at a
block boundary (blocks of 0.67 s, 1.5 s warm-up), and the run started one block later is cross-faded in
across the block. Every frame inside a block continues the same simulation, so the flames flow instead of
shimmering; when the next block starts, the incoming run becomes the base run, so there is never a pop.
Runs that would start before the opening start AT the opening, so the whole opening is one exact
simulation. All noise is keyed to the absolute frame. A plain sliding window was tried first: runs started
1 s apart differed by 24 % (the fluid is chaotic), which is why it was replaced.

## Render time

Sim grid 192 cells on the long side (Sim Detail: 128 / 192 / 256). Two runs of ~60-75 steps on two threads,
drawing multi-threaded. Measured: ~0.21 s per 1920x1080 frame (host test, Standard), 0.2-0.33 s at
1304x824 with the machine shared with other builds. Fine roughly doubles the sim time. Half res renders
the same simulation (same grid), so it is not much cheaper in the sim part.

## What it does NOT do

- It reads only the current frame's silhouette: a fast-moving character carries its aura rigidly, the
  flames do not trail behind the motion.
- No emission from where the character is cut by the layer edge (a close-up cropped at the bottom has
  no flames along the bottom).
- It does not expand the layer: flames that rise past the top of the layer are cut.
- 8 bpc only, like the rest of the suite.

## Verification actually done (2026-12-05)

- Compiled: `build_fluidaura/Release/ZT_FluidAura.aex` (standalone CMake, PowerShell).
- Offline harness `fluidaura_preview` on two plates (two maids cut from the manga panel with ISNet
  anime-seg, `tests/plates/fluidaura/maids_cut.png`; a matted close-up `closeup_cut.png`): every style on
  both plates, opening strips for Cel / Soft Ki / Super, 8 + 48 consecutive frames, every pass, Half vs
  Full, close, Keyframe Power. 26 guards pass, including: before Open At is a bit-exact passthrough; frame
  50 alone == frame 50 after 49 (bit-exact); 48 steady frames with no spike at block boundaries (mean 3.6,
  max 4.8 /255 frame to frame); Half vs Full mean diff 1.1 /255; long after Close = passthrough.
- Sheets opened and looked at; defects found and fixed in this order: glow washing over the body; front
  wisps as translucent smears over faces (now opaque chosen tongues, edge only); flare between two
  characters (now one per character); burst that could not expand (incompressible: added a divergence
  source), then one that filled the frame; ring covering the inside of the body; flat ink line where
  flames hit the top of the frame; speckled burn-out; ghost glow from invisible heat; Holy as a shapeless
  fog; Dark blobby with islands; Electric arcs invisible; Soft Ki burst lingering as a blue fog.
- Host test `fluidaura_host_test` against the staged .aex: flags/version, 49 params, default render
  bit-exact with the header and every pixel written, scrub, passthrough before open, Half res (0.53 /255),
  Keyframe Power reading the slider at past frames via PF_CHECKOUT_PARAM, Character Matte on an opaque
  panel, 0.21 s per 1080p frame. All pass.
- Match name swept against the installed Plug-ins tree: no collision.
- Static CRT build (`CMAKE_MSVC_RUNTIME_LIBRARY` MultiThreaded): the .aex imports only KERNEL32, so no Visual C++
  redistributable is needed. SHA256 E0653AE6757782C92D87E8BB3C8082FCDCD4E18EBEAF299030F6EEA910F0160F, installed in AE Beta
  Plug-ins/ZTUfoFX and packed in (local test file)
- NOT seen in After Effects. Not on the site yet. No browser live preview built yet
  (`python web\build_web_all.py` not run).

Rebuild / re-test:

```powershell
cmake -S fluidaura -B build_fluidaura -A x64
cmake --build build_fluidaura --config Release
.\build_fluidaura\Release\fluidaura_preview.exe tests\fluidaura_out tests\fluidaura_out\plateA.pam tests\fluidaura_out\plateB.pam
python tests\fluidaura_sheets.py
.\build_fluidaura\Release\fluidaura_host_test.exe build_fluidaura\stage\ZT_FluidAura.aex tests\fluidaura_out\plateA.pam tests\fluidaura_out
```

(plates to PAM: `ffmpeg -i tests\plates\fluidaura\maids_cut.png -pix_fmt rgba -c:v pam -f image2 tests\fluidaura_out\plateA.pam`)
