# ZT Claymation

ZT Claymation redraws footage as stop motion clay: colours become sculpted pieces with soft creases, fingerprints and tool marks, satin clay lighting with occlusion, and line art rolled into clay ropes. Held frames are re-sculpted every drawing, with a small camera bump and light flicker.

| | |
|---|---|
| Category in AE | Effect > Zink Stylize |
| Released | 2026-11-26 |
| Source | [`src/ZT_Claymation.cpp`](../src/ZT_Claymation.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_Claymation
```

Result: `build/out/Release/ZT_Claymation.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_Claymation
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT CLAYMATION
-------------

Footage (anime or live action) redrawn as stop-motion clay. The picture becomes
sculpted plasticine pieces with rounded volume, soft creases where pieces meet,
fingerprints and tool scrapes in the surface, line art rolled into clay ropes,
and satin studio light. Under Zink Stylize, match name Zink ZT Claymation.

Every frame renders from scratch. Everything random is keyed on the drawing
number (frame / Hold Frames) and the Seed, so frames inside one hold are
identical and scrubbing matches a straight render.

---

USE IT IN 3 STEPS
-----------------

1. Apply it to footage or a character layer.
2. Pick a Preset, then set Clay Simplify (piece size) and Colour Count.
3. Leave Hold Frames at 2 for the on-twos stop-motion feel.

CONTROLS
--------

| # | Control | What it does |
|---|---|---|
| 1 | Preset | Custom, Plasticine, Soft Clay, Glossy Polymer, Warm Studio. Every % slider scales its preset's value (slider / default), so the defaults give the preset exactly. |
| 2 | Clay Simplify | The smallest clay piece, roughly its diameter in px. Bigger means fewer, chunkier pieces. |
| 3 | Colour Count | How many clay colours the picture is sorted into (2-32). |
| 4 | Keep Detail | Protects small pieces that stand out (eyes, mouths, highlights) from being merged away. |
| 6 | Volume | How high the pieces puff up: a rounded pillow edge plus a broad dome on big pieces. |
| 7 | Crease Depth | The soft groove where two pieces are pressed together. These are not drawn lines. |
| 8 | Line Art To Clay | Dark thin lines become rolled clay ropes with a round cross-section. Lines also keep the pieces on either side apart. 0 = lines are simplified like everything else. |
| 9-10 | Fingerprints, Fingerprint Size | Whorl and loop prints pressed in at random spots, partly smudged. |
| 11 | Tool Marks | Short scrapes from a modelling tool, running along each piece's edge. Some are toothed. |
| 12 | Surface Lumps | Low undulations, small dents and the clay grain. |
| 15-16 | Light Angle, Light Height | Where the lamp is: 0° = top, clockwise; height in degrees above the set. |
| 17 | Sheen | Wide satin highlight. Glossy Polymer tightens it. |
| 18 | Occlusion | Dark in creases and pits, plus a short contact shadow toward the lamp. |
| 19 | Subsurface Warmth | Light bleeding warm into thin edges, small pieces and ropes. |
| 20-21 | Saturation, Warmth | Clay colour and lamp colour. |
| 24 | Hold Frames | 1-4 (on ones to fours). The input is read at the frame the hold started on. |
| 25 | Camera Bump (px) | A tiny random shift and rotation of the whole frame per drawing. On opaque footage the frame zooms in very slightly so no edge shows. |
| 26 | Re-sculpt Each Drawing | Fingerprints, scrapes, lumps and grain move a little each drawing, and the piece edges boil slightly. 0 = the surface stays put. |
| 27 | Light Flicker | Lamp brightness and angle change a little per drawing. |
| 29 | Background | Keep: the whole layer becomes clay. Clay Backdrop: the background is replaced by a sculpted board in Backdrop Colour, and the subject casts a shadow on it. Transparent: the background is cut away. |
| 30 | Backdrop Colour | The board colour. |
| 31 | Seed | Another set of hand marks and bumps. |

Topic groups occupy indices 5/13 (Sculpt), 14/22 (Lighting), 23/28 (Stop Motion).

WHAT COUNTS AS BACKGROUND
-------------------------

- On a layer with real transparency, the background is the transparent area.
  Transparent pixels stay transparent in Keep and Transparent.
- On opaque footage, the background is any large piece (over 1.5% of the frame)
  that covers at least 10% of the frame border. That is a guess. It works for a
  character in front of a plain wall or sky, but it can also take the body of a
  character cropped by the frame edge. If it guesses wrong, use Keep.

WHAT IT DOES NOT DO
-------------------

- Very busy backgrounds (shop shelves, signs, text) become a dense clay relief,
  not a tidy set. Raise Clay Simplify and lower Colour Count to calm them.
- Text and small symbols melt into blobs.
- Fine faces simplify: anime eyes stay (Keep Detail), but fine eyelash and hair
  lines can merge, and pale skin next to a pale wall can take the wall's tone.
- It is a 2.5D relief lit from the front, not real 3D: pieces never overlap or
  cast shadows across the whole frame, and there is no depth of field.
- A half-res preview is close to full res but not identical (the pieces are
  found again at the lower resolution).
- Hold Frames reads the input at earlier times. Like other non-Smart effects,
  that earlier frame comes without the effects above this one in the stack.
```


### Install - Windows

```text
ZT Claymation
=============

ZT Claymation redraws footage as stop motion clay: colours become sculpted pieces with soft creases, fingerprints and tool marks, satin clay lighting, line art rolled into clay ropes, and held frames that are re-sculpted every drawing.
```

## How it works (developer notes)

Footage (anime or live action) redrawn as stop-motion clay. The picture becomes
sculpted plasticine pieces with rounded volume, soft creases where pieces meet,
fingerprints and tool scrapes in the surface, line art rolled into clay ropes,
and satin studio light. Under **Zink Stylize**, match name `Zink ZT Claymation`.

Every frame renders from scratch. Everything random is keyed on the drawing
number (frame / Hold Frames) and the Seed, so frames inside one hold are
identical and scrubbing matches a straight render.

---

## Use it in 3 steps

1. Apply it to footage or a character layer.
2. Pick a **Preset**, then set **Clay Simplify** (piece size) and **Colour Count**.
3. Leave **Hold Frames** at 2 for the on-twos stop-motion feel.

## Controls

| # | Control | What it does |
|---|---|---|
| 1 | Preset | Custom, Plasticine, Soft Clay, Glossy Polymer, Warm Studio. Every % slider scales its preset's value (slider / default), so the defaults give the preset exactly. |
| 2 | Clay Simplify | The smallest clay piece, roughly its diameter in px. Bigger means fewer, chunkier pieces. |
| 3 | Colour Count | How many clay colours the picture is sorted into (2-32). |
| 4 | Keep Detail | Protects small pieces that stand out (eyes, mouths, highlights) from being merged away. |
| 6 | Volume | How high the pieces puff up: a rounded pillow edge plus a broad dome on big pieces. |
| 7 | Crease Depth | The soft groove where two pieces are pressed together. These are not drawn lines. |
| 8 | Line Art To Clay | Dark thin lines become rolled clay ropes with a round cross-section. Lines also keep the pieces on either side apart. 0 = lines are simplified like everything else. |
| 9-10 | Fingerprints, Fingerprint Size | Whorl and loop prints pressed in at random spots, partly smudged. |
| 11 | Tool Marks | Short scrapes from a modelling tool, running along each piece's edge. Some are toothed. |
| 12 | Surface Lumps | Low undulations, small dents and the clay grain. |
| 15-16 | Light Angle, Light Height | Where the lamp is: 0° = top, clockwise; height in degrees above the set. |
| 17 | Sheen | Wide satin highlight. Glossy Polymer tightens it. |
| 18 | Occlusion | Dark in creases and pits, plus a short contact shadow toward the lamp. |
| 19 | Subsurface Warmth | Light bleeding warm into thin edges, small pieces and ropes. |
| 20-21 | Saturation, Warmth | Clay colour and lamp colour. |
| 24 | Hold Frames | 1-4 (on ones to fours). The input is read at the frame the hold started on. |
| 25 | Camera Bump (px) | A tiny random shift and rotation of the whole frame per drawing. On opaque footage the frame zooms in very slightly so no edge shows. |
| 26 | Re-sculpt Each Drawing | Fingerprints, scrapes, lumps and grain move a little each drawing, and the piece edges boil slightly. 0 = the surface stays put. |
| 27 | Light Flicker | Lamp brightness and angle change a little per drawing. |
| 29 | Background | Keep: the whole layer becomes clay. Clay Backdrop: the background is replaced by a sculpted board in Backdrop Colour, and the subject casts a shadow on it. Transparent: the background is cut away. |
| 30 | Backdrop Colour | The board colour. |
| 31 | Seed | Another set of hand marks and bumps. |

Topic groups occupy indices 5/13 (Sculpt), 14/22 (Lighting), 23/28 (Stop Motion).

## What counts as background

- On a layer with real transparency, the background is the transparent area.
  Transparent pixels stay transparent in Keep and Transparent.
- On opaque footage, the background is any large piece (over 1.5% of the frame)
  that covers at least 10% of the frame border. That is a guess. It works for a
  character in front of a plain wall or sky, but it can also take the body of a
  character cropped by the frame edge. If it guesses wrong, use Keep.

## How it works

1. Lines: a black-hat (closing minus luma) finds dark thin lines; they are
   painted out of the colour field and kept as a rope layer.
2. Pieces: box Kuwahara, k-means in Oklab, a mode filter, connected components
   with the line art as walls, then pieces under the Simplify size are merged
   into the neighbour they share most border with, unless Keep Detail protects them.
3. Height: an exact distance transform gives pillows, grooves and ropes; the
   surface marks are pressed in.
4. Light: wrap diffuse, a satin lobe, two-scale occlusion, a contact-shadow
   march, subsurface warmth, colour smudged across seams, a little dirt.

Engine: `ZTFX_Claymation.h` (no AE calls). Test: `tests/claymation_preview.cpp`.
Sheets: `tests/plates/claymation/`.

## Speed

1920x1080: about 0.6 s per frame on this machine (threaded), including heavy marks.

## What it does not do

- Very busy backgrounds (shop shelves, signs, text) become a dense clay relief,
  not a tidy set. Raise Clay Simplify and lower Colour Count to calm them.
- Text and small symbols melt into blobs.
- Fine faces simplify: anime eyes stay (Keep Detail), but fine eyelash and hair
  lines can merge, and pale skin next to a pale wall can take the wall's tone.
- It is a 2.5D relief lit from the front, not real 3D: pieces never overlap or
  cast shadows across the whole frame, and there is no depth of field.
- A half-res preview is close to full res but not identical (the pieces are
  found again at the lower resolution).
- Hold Frames reads the input at earlier times. Like other non-Smart effects,
  that earlier frame comes without the effects above this one in the stack.

## Test

```
cmake --build build_tests --target claymation_preview --config Release
build_tests\Release\claymation_preview.exe <outdir> (local test file)
```

`inputs.txt` lists raw RGBA inputs (`name file width height frames`). The
first input must be a moving clip, the second opaque footage. Result: 13/13
guards pass (determinism, holds, re-sculpt, alpha, opaque Transparent, no black
holes, half-res, runtime).
