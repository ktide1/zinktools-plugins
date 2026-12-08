# ZT Cursed Energy

A cursed-energy aura moved by a real fluid simulation. It wraps a fist, an arm, a held blade, the upper body or the whole figure in ink tendrils, ink-outlined flame, a teal glow or a purple miasma blob, drawn on twos and blown back as the character moves.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-12-07 |
| Source | [`src/ZT_CursedEnergy.cpp`](../src/ZT_CursedEnergy.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_CursedEnergy
```

Result: `build/out/Release/ZT_CursedEnergy.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_CursedEnergy
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Cursed Energy
================

A cursed-energy aura moved by a real fluid simulation. It wraps a fist, an arm, a held blade, the upper body or the whole figure in ink tendrils, ink-outlined flame, a teal glow or a purple miasma blob, drawn on twos and blown back as the character moves.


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

     Effect > Zink Tools > ZT Cursed Energy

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
ZT Cursed Energy - how to use
=============================

GET STARTED
-----------
1. Put the effect on a character layer that has transparency around the
   character (a cut-out, a roto, or a precomp with a matte). Use a comp-size
   layer so the aura has room; it is cut where the layer ends.
   On a plate with no transparency, choose the cut-out as Character Matte:
   the aura then goes behind the character, over the plate.

2. Pick a Style:
     Ink Tendrils         black dry-brush tendrils and loops round the shape
     Ink-Outlined Flame   coloured flame with a thick ragged ink outline,
                          streaming in flag-like strips
     Glow Aura            translucent glow, white-hot inner edge, jagged ink line
     Miasma Blob          soft purple smoke blob, no line
     Glow + Ink Loops     soft glow with wide ink loops
   Colours = From Style keeps the style's own colour. Pick a preset (Cursed
   Teal, Cursed Pink, Miasma Purple, Crimson, Black Ink, Gold, Toxic Green,
   Spirit Blue) or Custom Colour.

3. Pick a Focus (what the aura wraps):
     Full Body / Upper Body   no points needed
     Hand / Fist              Point A on the fist, then set Focus Radius
     Arm                      Point A on the hand, Point B on the shoulder
     Weapon / Blade           Point A on the tip, Point B on the hilt. The line
                              between them always gets the aura, so a thin
                              blade still burns even if the matte lost it.

4. Shape it:
     Aura Size        how far the flames reach
     Intensity        how much energy; animate it to grow the aura in or out
     Flow Direction   Rising, Along Arm / Blade, or Custom Angle (Flow Angle)
     Stream Length    how hard the flames are pushed along the flow
     Boil             turbulence and swirl
     Speed            how fast the fluid moves
     Trail Motion     when the layer moves, the flames blow back behind it


TIMING
------
Animate On holds the drawings on twos, threes or fours (From Style picks the
style's own). Drive = Progress runs the aura from a Progress slider instead of
layer time, so you can scrub, hold or reverse it; Progress Span (sec) is how
much aura time the slider covers.


LOOK
----
Fill, Ink Outline, Glow, Tendrils, Tendril Width and Body Tint set each part's
strength (0 turns a part off). Orbit sets how fast the tendrils circle the shape.
Seed gives a different but equally good aura.


LAYERING AND PASSES
-------------------
In Front sets how much of the aura (front tendrils, strips, body tint) crosses
over the character. Output:
  Composite      the character with its aura
  Effect Only    just the aura, the character cut out
  Behind Pass    the aura for a layer under the character
  Front Pass     only the parts that go over the character
  Aura Matte     grey coverage, for your own colour work


TIPS
----
* A 1080p frame takes about a tenth of a second. Half resolution previews work.
* Put Point A and Point B on a tracked null (pick-whip) so the aura follows a
  moving hand or sword.
```

## How it works (developer notes)

`Effect > Zink Tools > ZT Cursed Energy` (match name `Zink ZT Cursed Energy`, Glo 6, Glo2 134217728, eVER 524291).
Files: `ZT_CursedEnergy.cpp` (params only), `ZTFX_CursedEnergy.h` (renderer), `cursedenergy/CMakeLists.txt`
(standalone build into `build_cursedenergy/`, static CRT: the .aex imports only KERNEL32), `tests/cursedenergy_preview.cpp`,
`tests/cursedenergy_host_test.cpp`, `tests/cursedenergy_sheets.py`, `tests/cursedenergy_make_plates.py`,
`tests/cursedenergy_run.sh`, plates and references in `tests/plates/cursedenergy/`.

The anime cursed-energy aura from seven reference frames, in their four looks plus a combined one. It
**hugs and morphs to the shape it wraps**: a fist, an arm, a held blade, the upper body, or the whole
figure. Since v2 (2026-12-07) the motion is a real 2D fluid simulation (the ZT Fluid Aura solver, copied
into this header): heat is emitted from the edge of the focused shape, so tongues peel off, rise, curl and
burn out along the flow, and the layer's own motion blows them back. It is drawn on 2s/3s.

## New plugin or upgrade? (keep-the-better-one check)

New plugin. What existed:

- **ZT Fluid Aura** (Dark / Cursed style): a fluid simulation that emits flames from the whole silhouette
  and rises. Cursed Energy v2 now uses the same solver (its own copy) for its motion. Its Dark style is one look (near-black fill, purple bands, magenta line). It cannot target a
  fist, an arm or a blade, has no flag-like strips along a direction, no ink tendrils and no teal glow with
  a hot inner edge. Its guide also lists "flames don't trail a moving character". Keep it for burst-open
  power-up flames.
- **ZT Ink Aura**: sumi-e brush tongues around the whole figure on paper. A different look (painted
  brush strokes, seal, monochrome repaint) and also whole-figure only.
- **ZT Cursed Fill / ZT Cursed Ink**: treatments of a shape you have already drawn (they read the layer's
  alpha as the energy itself). They generate no aura around a character.

None of them does what the references show (an aura that wraps only a fist or runs along a sword, in
these looks), so nothing is retired. Cursed Fill/Ink stay as treatments for hand-drawn energy shapes.

## Use it in 4 steps

1. Put it on a character layer that has alpha (a cut-out, a roto, a ZT Matte precomp), comp-sized so the
   aura has room. On an opaque plate, pick the cut-out as **Character Matte** instead: the aura goes
   behind the character, over the plate.
2. Pick a **Style**. **Colours = From Style** gives the reference colour; pick another preset or Custom.
3. Pick a **Focus**. Hand / Fist: put **Point A** on the fist and set **Focus Radius**. Arm: Point A on
   the hand, **Point B** on the shoulder. Weapon / Blade: Point A on the tip, Point B on the hilt (the
   line between them always emits, so a thin sword that the matte lost still gets its aura). Upper Body
   and Full Body need no points.
4. Shape and time it: **Aura Size** (how far the flames reach), **Intensity** (emission and opacity;
   keyframe it to grow the aura in or out), **Flow Direction** (Rising, Along Arm / Blade, Custom Angle: the
   direction the fluid's buoyancy pushes), **Stream Length** (buoyancy strength), **Boil** (turbulence and
   swirl), **Speed** (sim time rate), **Trail Motion** (the layer's motion becomes a wind the other way).
   **Drive = Progress** scrubs the simulation with a keyframed Progress slider instead of layer time.

## Styles (what each reference became)

| Reference | Style | What is drawn |
|---|---|---|
| Black dry-brush tendrils and loops round a figure (ref 1, ref 7) | Ink Tendrils | iso-lines of warped copies of the aura field, cut into strokes; frayed clumpy ends; bristle gaps along the stroke; some cross in front |
| Pink fill, thick ragged black outline, streaming along arm and sword (ref 2) | Ink-Outlined Flame | fill with a light core, a 20 px brushy ink rim, torn into flag strips and loose patches along the flow; strips cross over the arm in front |
| Purple translucent blob round a reaching hand (ref 3) | Miasma Blob | soft-edged, denser at its edge, smoky inside, no line |
| Teal glow, hot inner edge, jagged black outline, wobbling silhouette (refs 4, 5) | Glow Aura | translucent teal body, white-hot band just inside a jagged ink line, soft outer glow, lobed boiling edge, light teal tint over the focused body |
| Cyan glow with black ink loops (ref 6) | Glow + Ink Loops | soft glow plus three wide, smooth ink loops |

Colours: Cursed Teal, Cursed Pink, Miasma Purple, Crimson, Black Ink, Gold, Toxic Green, Spirit Blue,
Custom (one colour; hot / deep / ink tones are derived from it).

## Passes (Output)

Composite, Effect Only (aura with the character cut out, plus the front parts), Behind Pass (all of the
behind aura, unmasked, for a layer under the character), Front Pass (front tendrils, strips and body
tint, for a layer over it), Aura Matte (grey coverage). **In Front** scales how much goes in front.

## How it works (short)

1. The layer alpha (or Character Matte) is max-pooled onto a 4 px @1080 grid and multiplied by the Focus
   weight (disc round the fist, capsule along the arm or blade, a taper down the body for Upper Body).
2. A 2D fluid (velocity + heat: semi-Lagrangian advection, MacCormack heat, buoyancy along the flow,
   curl-noise turbulence, vorticity confinement, red-black SOR pressure projection) runs on a domain cropped
   to the focused shape plus room to flow (up to 192 cells, on a layer-space lattice). Heat is emitted in
   patches from the edge band of the focused shape. The layer's motion (centroid now minus one frame
   earlier, read through the host) is a wind the other way.
3. Every frame re-simulates a 1.5 s window whose start snaps to 0.67 s blocks and cross-fades the next
   block's run in (the Fluid Aura scheme): continuous motion, and each frame is a pure function of its time.
4. The heat is upsampled to the draw grid with a hug band round the focused shape (so the aura always wraps
   it), and its contour becomes a signed px distance F. Fill, hot edge, ink rim and glow are functions of F.
   Tendrils are iso-lines of a smoothed copy of the heat at lower levels (further out), cut into strokes.

Every size is px @1080 of the layer height and follows Half/Third/Quarter res. Nothing is stored between
frames: a frame depends only on the layer, the layer one frame earlier (Trail Motion), params and time.

## Render time

About 120 ms per 1920x1080 frame on this machine (harness mean over 87 renders; host test 106 ms through
the .aex): two 1.5-2.2 s fluid runs per frame, side by side on two threads, plus the drawing.

## What it does NOT do

- It does not find hands or swords by itself: Point A / Point B are placed by you (keyframe them, or
  link them to a tracker / null by expression).
- The layer is not expanded: give a tight cut-out a comp-sized precomp or the aura is clipped at the
  layer edge.
- Trail Motion follows the centroid of the focused shape; a limb swinging while the body stays put trails
  less than you might expect. Flow Direction / Custom Angle covers that.
- The simulation sees the CURRENT frame's shape for its whole 1.5 s window (like Fluid Aura): on a fast
  move the flames are re-simulated round the new pose, not left behind in the old one. Trail Motion's wind
  is what makes them lean back.
- On an opaque layer with no Character Matte, Full Body has no outside to draw in.
- 8 bpc only.

## Verification actually done (v2, fluid motion, 2026-12-07)

- Rebuilt (standalone CMake, MSVC 2019, static CRT; KERNEL32 only). Params unchanged (40), so old projects
  load as before; only the motion and the aura's shape changed.
- Rendered offline and viewed beside the references (`compare_reference_vs_plugin.png`), every style on two
  plates, and the review clip `cursedenergy_review.mp4` (6 x 3 s: Glow Upper Body, Flame along the arm and
  blade, Ink Tendrils, Miasma on the fist, Glow + Ink Loops on the hand, and a full-body character sliding
  left and right with Trail Motion). Sampled every 6th frame of each clip and looked at them: tongues rise,
  curl and peel off; the moving clip leans its flames behind the motion. Fixed while looking: flames reached
  a third of Aura Size (sim scale and cooling), aura body too thin (hug band contour now at its width),
  tendrils were scribbly heat contours (now iso-lines of a smoothed heat field), pink front strips covered
  the whole arm (halved).
- Harness guards: all 15 pass (Hand focus touches nothing far from the fist, holds on twos, deterministic,
  Progress drive, passes, Intensity 0 bit-exact passthrough, Half res within 0.65/255, Character Matte).
- Host test against the built .aex staged in a clean folder: all pass (flags, 40 params, bit-exact with the
  header, Point A read, Half res 0.92/255, Trail Motion: aura mean x 734 moving vs 843 still, 106 ms). The
  trail check now counts every row: the fluid's wind blows flames out of the old "top 35 % of rows" band.
- Installed into AE Beta `Plug-ins\ZTUfoFX\` with AE closed (sha256 30679A65...). **Not seen in AE.**

## Verification of v1 (noise boil, 2026-12-07, superseded)

- Compiled (standalone CMake, MSVC 2019, static CRT; `dumpbin /dependents` shows KERNEL32 only).
- Rendered offline and viewed: every style on two plates, each reference look beside its reference
  (`tests/cursedenergy_out/compare_reference_vs_plugin.png`), focus modes, 12-frame motion sequences for
  three looks, every Output, Half vs Full, colours, Trail Motion, Character Matte over an opaque plate,
  and a 15 s clip (`tests/cursedenergy_out/cursedenergy_review.mp4`). Defects found and fixed while looking:
  aura too small; tendrils thin scratchy lines; flame one solid tube with no strips; hot glow edge dull;
  ink missing round flame holes; flat cut and straight ink lines at the Upper Body cut-off; flame strips and
  ink lines painted across the whole torso on Full Body.
- Harness guards (all pass): every style changes the image, Hand focus draws nothing far from the fist,
  Hand draws less than Full, holds repeat on twos and change on the next drawing, deterministic, Progress
  drive ignores time, Front Pass holds front tendrils, Effect Only leaves the body out, Intensity 0 is a
  bit-exact passthrough, Half res within 0.37/255, Character Matte draws behind on an opaque plate.
- Host test against the built .aex staged in a clean folder (all pass): flags 6 / 134217728 / 524291,
  40 params, default render bit-exact with the header and every pixel written, Intensity 0 passthrough,
  Point A read (Hand focus draws only round the fist), Half res within 0.60/255, Trail Motion checks out
  frame 61 and the flames lean behind the motion, 40 ms per 1080p frame.
- **Not seen in AE.** Not installed, not on the site, browser live preview not built.

Known gaps against the references (v2): the Ink Tendrils ribbons are still thinner than ref 1's fat
knotted strokes (Tendril Width goes to 400 %); the Glow arm aura rises as several tongues rather than
ref 4's single tall one over the shoulder; the Miasma blob on a fist is smaller than ref 3's (raise Aura
Size); the references are stills, so the fluid's speed was judged on its own.
