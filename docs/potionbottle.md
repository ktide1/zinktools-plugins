# ZT Potion Bottle

A glass potion bottle with liquid that keeps its volume, stays level and sloshes when the layer moves, in real glass, manga ink or cel.

| | |
|---|---|
| Category in AE | Effect > Zink 3D |
| Released | 2026-12-05 |
| Source | [`src/ZT_PotionBottle.cpp`](../src/ZT_PotionBottle.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_PotionBottle
```

Result: `build/out/Release/ZT_PotionBottle.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_PotionBottle
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Potion Bottle
================

A glass potion bottle with liquid that keeps its volume, stays level and sloshes when the layer moves, in real glass, manga ink or cel.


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

     Effect > Zink Tools > ZT Potion Bottle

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
ZT Potion Bottle

A glass potion bottle with real liquid in it. The liquid keeps its volume, stays level when the bottle tips, and sloshes when the layer moves.

1. Apply it to your footage or a solid and pick a Bottle Shape: Round Flask, Cone Flask, Tall Vial, Wine Bottle, Heart or Square. Set Position, Size, Width and Rotation.
2. Make it move: animate the layer (position, rotation, parenting, expressions) or keyframe the effect's Position. The liquid leans against the push, rings back and settles. Auto Shake rocks it with no keyframes at all.
3. Use your own drawing: Use Layer As Bottle fills a bottle drawn on the layer, either a solid shape or a closed outline.

Looks
- Real Glass: the footage behind bends through the glass, the liquid deepens in colour where it is thick, with highlights, a glow and a caustic.
- Manga Ink: outlines, screentone and hard white highlights.
- Cel: flat colour with one hard shadow.

Other controls: Fill, Liquid Colour, Colour Depth, Inner Glow, Glitter, Bubbles, Slosh Amount, Rocking Speed, Settle, Wave Height, Stopper (None, Cork, Crystal Star), Charm (Star Charms, Heart Charm), Sparkles Around, Steam, Light Direction.
Output: Over Layer, Bottle Only, Liquid Only.
```

## How it works (developer notes)

A glass potion bottle with real liquid in it. The liquid keeps its volume, stays level when the bottle tips, and sloshes when the layer moves. Effect > Zink Tools > **ZT Potion Bottle** (match name `Zink ZT Potion Bottle`, file `ZT_PotionBottle.aex`).

## Use it

1. Apply it to your plate (or a solid) and pick a **Bottle Shape**: Round Flask, Cone Flask, Tall Vial, Wine Bottle, Heart or Square. Then set **Position**, **Size**, **Width** and **Rotation**.
2. **Make it move.** Animate the layer (position, rotation, parenting, expressions), or keyframe the effect's **Position**. The liquid leans against the push, rings back and settles.
   - It reads where the bottle was over the last 3 seconds every frame, so scrubbing matches a straight render.
   - **Auto Shake** rocks it with no keyframes at all.
3. **Use your own drawing.** **Use Layer As Bottle** fills a drawing on the layer, either a solid silhouette or a closed outline.
   - The inside is found with ZT Slosh's cup rule.
   - The liquid is drawn over the art at **Liquid Opacity**, and glass highlights are added on top.

## Looks

| Look | What you get |
|---|---|
| Real Glass | The plate behind is bent by the glass. The glass has a tint, a Fresnel rim, a dark refracted edge and one long specular streak plus a thin one. The liquid colour deepens through its thickness (Beer absorption), glows from inside, and has a caustic at the bottom. The surface is an ellipse seen from slightly above, with a bright front meniscus. |
| Manga Ink | Ink outline and inner wall line. Light screentone on the glass, a deeper tone in the liquid, hard white highlight shapes, and white sparkle dots in the liquid as in the panel. |
| Cel | Flat liquid with one hard shadow tone, pale tinted glass, and a hard white streak. |

## Controls worth knowing

- **Fill** is the share of the inside that is liquid.
- **Colour Depth** sets how dark the thick parts get. **Inner Glow** adds an emissive core and a bloom.
- **Glitter** and **Glitter Size** add twinkling stars that swirl slowly with the liquid. **Bubbles** rise and swell when it is shaken.
- **Slosh Amount**, **Rocking Speed**, **Settle** and **Wave Height** shape the motion. The spring is ZT Slosh's.
- **Stopper** can be None, Cork or Crystal Star. With **None**, **Steam** rises from the neck.
- **Charm** is Star Charms (two, as in the panel) or a Heart Charm on a string from the neck. It swings with the same spring as the liquid.
- **Sparkles Around** adds twinkles outside the bottle.
- **Light Direction** sets which side gets the streak and the lit side.
- **Output:**
  - **Bottle Only** puts the bottle on transparent.
  - **Liquid Only** gives the liquid alone, for grading or a holdout.

## How it is built

`ZTFX_PotionBottle.h` holds all the drawing. `ZT_PotionBottle.cpp` reads the controls and the motion history.

- **Shape:** each preset is a signed distance in bottle units. A table of half-widths at each height gives a cylinder normal. The highlights are computed in the bottle's own frame, so a round bottle shows one long streak at any rotation. The streak fades where the glass turns toward the top or bottom.
- **Liquid:** cavity pixels are projected on "down": gravity minus the container's acceleration, from `slosh::simulate`. A histogram picks the level that keeps the fill share. Waves ride the surface and are scaled by how stirred the spring is.
- **Motion history:** the layer's layer-to-world transform via AEGP, combined with the effect's Position read with `PF_CHECKOUT_PARAM` at each past frame, plus Auto Shake. Where AEGP is missing (Premiere, the test host), the Position and Auto Shake still drive it.

## What it does not do

- The liquid is a surface-and-level model, not a fluid simulation. It does not pour out of an open bottle.
- In-effect **Rotation** tilts the bottle and keeps the liquid level, but rotating it does not shake the liquid. Moving the layer or Position does.
- Use Layer As Bottle treats the layer's vertical as the bottle's axis for the round shading.
- Steam and sparkles stay inside the layer's bounds.

## Verification (2026-12-05, build 1)

- **Built:** `build_potionbottle\` (standalone project `potionbottle\CMakeLists.txt`). It is also listed in the root `CMakeLists.txt` and `gen_pipl.ps1` (Glo 4, Glo2 134217728, Ver 524289).
- **Rendered offline and looked at:** `tests\potionbottle_preview.cpp`, with sheets from `python tests\potionbottle_sheets.py tests\out\potionbottle`. The run covers:
  - every shape in each look;
  - a slosh sequence driven by the real `slosh::simulate` (a sharp push, then ringing down), in Real and Manga;
  - a tilted bottle with the liquid kept level;
  - fill levels;
  - Layer mode on an outline drawing;
  - the Outputs;
  - an HD frame.
- **Guards:** the looks differ, a push makes the liquid lean (0.52 rad), renders are deterministic, Half resolution matches Full, and an HD frame takes about 250 ms.
- **Host test against the built .aex:** `tests\potionbottle_host_test.cpp` passed 23 of 23. It checks:
  - flags and 45 params;
  - the default render;
  - a still bottle stays still;
  - Auto Shake moves the liquid;
  - Fill changes the level;
  - every shape and look renders and differs;
  - the Outputs and Half resolution.
- **Fixed during review:**
  - The specular streak blew out into a wide white band on rotated bottles. It is now computed in the bottle's frame.
  - The flask's streaks pinched to a point at the bottom.
  - The Cel shadow formed a rectangular block.
  - The test host found that the "Bottle" topic and popup had the same name. The popup is now **Bottle Shape**.
- **Not yet seen in After Effects.** It is not installed in AE and not on the site.
