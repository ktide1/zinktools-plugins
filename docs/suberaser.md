# ZT Sub Eraser

ZT Sub Eraser removes burned-in subtitles and logos from footage. It finds the subtitle lines by itself, then rebuilds the picture behind them from nearby frames where that area is clear, and fills the rest from the surrounding image. Add a box for a corner logo. Works best when the camera or the scene moves.

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-11-26 |
| Source | [`src/ZT_SubEraser.cpp`](../src/ZT_SubEraser.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_SubEraser
```

Result: `build/out/Release/ZT_SubEraser.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_SubEraser
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT SUB ERASER
-------------

Removes burned-in subtitles (hardsubs) and corner logos or watermarks from
anime footage by rebuilding the pixels behind them. Under Zink Tools
(Zink ZT Sub Eraser).

It works in two passes:

1. From other frames. It looks at nearby frames (both directions, nearest
   first), lines each one up with this frame, and takes the pixels that were
   *not* covered there. This is a real reconstruction, not a guess. It works
   when the camera pans or tilts under a fixed subtitle, or when the
   subtitle changes or disappears within the search window.
2. From the picture. Whatever is still missing is filled from the
   surrounding image: patches are copied in along edges, then smoothed with a
   multi-scale PatchMatch pass.

Pixels outside the mask and its Edge Blend ring stay exactly as they were.

USE IT IN 3 STEPS
-----------------

1. Apply it to the footage layer. In the default mode it finds white text
   with a dark outline in the bottom third of the frame.
2. Set View to Mask Over Footage and check that every letter and its
   outline are covered. If the subtitles are yellow, change Text Colour. If
   they sit elsewhere, move the Area edges. For a logo, switch Mode to
   Box Region and place the box.
3. Set View back to Result. Raise Temporal Search if the camera moves
   slowly or the subtitle changes soon after this frame.

CONTROLS
--------

| Control | What it does |
|---|---|
| Mode | Subtitles (auto-detect), Box Region (a fixed rectangle), or both. |
| Area Top / Bottom / Left / Right % | Where subtitles are searched for. Text outside this area is ignored. |
| Text Colour | White, Yellow, Any Bright, or Custom (uses Custom Colour). |
| Colour Tolerance | How far a pixel's colour can be from the text colour. |
| Text Has Dark Outline | On: letters must have a dark outline. This rejects most of the picture. Off: a sharp drop in brightness on both sides of a stroke is enough. |
| Sensitivity | Higher accepts dimmer text and weaker outlines. |
| Min / Max Stroke (px) | Thickness of a letter stroke, at 1080p. |
| Grow Mask (px) | Extra margin past the outline, for compression ringing and soft shadows. |
| Box Centre / Width / Height / Feather | The rectangle used in Box Region mode, plus its soft edge. |
| Temporal Search (frames) | How many frames each way to look for the clean background. 0 uses the picture only. |
| Spatial Fill | Patch Fill (best) or Smooth Fill (fast blur-like fill). |
| Patch Size / Search Radius | Patch size, and how far from the hole Patch Fill looks for patches (at 1080p). |
| Edge Blend (px) | Soft transition between the rebuilt area and the original. |
| Grain Match | Adds back grain to picture-filled areas to match the noise around them. |
| View | Result, Mask, Mask Over Footage, or Split Before/After. |

Pixel sizes are given at 1080p and are scaled for Half or Quarter resolution
previews.

HOW IT FINDS SUBTITLES
----------------------

A pixel counts as text when it matches the text colour and a short walk
in some direction hits a bright-to-dark edge on both sides within the stroke
range, with the dark outline just past each edge. These pixels are grouped
into letters. A letter is rejected if its bright area runs on into a wide
bright region, like a white coat between line art. Letters must line up
with neighbours into a text line, and isolated blobs are dropped. The mask
is then widened by the measured outline thickness plus Grow Mask, so the
outline and its anti-aliased fringe are removed with the text.

On the frames it borrows from, detection is more eager and the mask wider.
A letter missed there would otherwise be copied straight back in.

WHAT IT DOES NOT DO
-------------------

- It cannot recover what was never visible. On a static shot where the
  same subtitle stays up for the whole search window, every pixel comes from
  the Spatial Fill. Patch Fill gives a plausible, soft continuation of floors,
  walls and flat colour. It does not redraw faces, hands or line art hidden
  under two lines of text. On those frames it is only about as accurate as a
  blur (PSNR within ±1.2 dB of a blur fill), just sharper.
- Horizontal pans help less than you would expect. The camera slides the
  background along the text line, so a pixel only uncovers when the pan moves
  further than the line is long. In the 29 px/frame pan test, 27% of the fill
  came from other frames. A tilt or diagonal move uncovers far more (90% in
  the tilt test).
- Characters that move differently from the background are lined up per
  32 px tile. A tile that straddles a character edge and the background can
  bring in a few wrong pixels at that edge.
- Text without an outline on a bright background, text that touches the
  frame edge, and stylised karaoke or sign typesetting are not detected. Use
  Box Region for those.
- The Box Region is one fixed rectangle; it does not track a moving logo.
- 8-bpc. Reads up to 2 × Temporal Search frames per render.

---
```


### Install - Windows

```text
ZT Sub Eraser
=============

ZT Sub Eraser removes burned-in subtitles and logos from footage. It finds the subtitle lines by itself, then rebuilds the picture behind them from nearby frames where that area is clear, and fills the rest from the surrounding image.
```

## How it works (developer notes)

Removes burned-in subtitles (hardsubs) and corner logos or watermarks from
anime footage by rebuilding the pixels behind them. Under **Zink Tools**
(`Zink ZT Sub Eraser`).

It works in two passes:

1. **From other frames.** It looks at nearby frames (both directions, nearest
   first), lines each one up with this frame, and takes the pixels that were
   *not* covered there. This is a real reconstruction, not a guess. It works
   when the camera pans or tilts under a fixed subtitle, or when the
   subtitle changes or disappears within the search window.
2. **From the picture.** Whatever is still missing is filled from the
   surrounding image: patches are copied in along edges, then smoothed with a
   multi-scale PatchMatch pass.

Pixels outside the mask and its Edge Blend ring stay exactly as they were.

### Use it in 3 steps

1. Apply it to the footage layer. In the default mode it finds white text
   with a dark outline in the bottom third of the frame.
2. Set **View** to **Mask Over Footage** and check that every letter and its
   outline are covered. If the subtitles are yellow, change **Text Colour**. If
   they sit elsewhere, move the **Area** edges. For a logo, switch **Mode** to
   **Box Region** and place the box.
3. Set **View** back to **Result**. Raise **Temporal Search** if the camera moves
   slowly or the subtitle changes soon after this frame.

### Controls

| Control | What it does |
|---|---|
| Mode | Subtitles (auto-detect), Box Region (a fixed rectangle), or both. |
| Area Top / Bottom / Left / Right % | Where subtitles are searched for. Text outside this area is ignored. |
| Text Colour | White, Yellow, Any Bright, or Custom (uses Custom Colour). |
| Colour Tolerance | How far a pixel's colour can be from the text colour. |
| Text Has Dark Outline | On: letters must have a dark outline. This rejects most of the picture. Off: a sharp drop in brightness on both sides of a stroke is enough. |
| Sensitivity | Higher accepts dimmer text and weaker outlines. |
| Min / Max Stroke (px) | Thickness of a letter stroke, at 1080p. |
| Grow Mask (px) | Extra margin past the outline, for compression ringing and soft shadows. |
| Box Centre / Width / Height / Feather | The rectangle used in Box Region mode, plus its soft edge. |
| Temporal Search (frames) | How many frames each way to look for the clean background. 0 uses the picture only. |
| Spatial Fill | Patch Fill (best) or Smooth Fill (fast blur-like fill). |
| Patch Size / Search Radius | Patch size, and how far from the hole Patch Fill looks for patches (at 1080p). |
| Edge Blend (px) | Soft transition between the rebuilt area and the original. |
| Grain Match | Adds back grain to picture-filled areas to match the noise around them. |
| View | Result, Mask, Mask Over Footage, or Split Before/After. |

Pixel sizes are given at 1080p and are scaled for Half or Quarter resolution
previews.

### How it finds subtitles

A pixel counts as text when it matches the text colour **and** a short walk
in some direction hits a bright-to-dark edge on both sides within the stroke
range, with the dark outline just past each edge. These pixels are grouped
into letters. A letter is rejected if its bright area runs on into a wide
bright region, like a white coat between line art. Letters must line up
with neighbours into a text line, and isolated blobs are dropped. The mask
is then widened by the measured outline thickness plus Grow Mask, so the
outline and its anti-aliased fringe are removed with the text.

On the frames it borrows from, detection is more eager and the mask wider.
A letter missed there would otherwise be copied straight back in.

### What it does not do

- **It cannot recover what was never visible.** On a static shot where the
  same subtitle stays up for the whole search window, every pixel comes from
  the Spatial Fill. Patch Fill gives a plausible, soft continuation of floors,
  walls and flat colour. It does not redraw faces, hands or line art hidden
  under two lines of text. On those frames it is only about as accurate as a
  blur (PSNR within ±1.2 dB of a blur fill), just sharper.
- **Horizontal pans help less than you would expect.** The camera slides the
  background along the text line, so a pixel only uncovers when the pan moves
  further than the line is long. In the 29 px/frame pan test, 27% of the fill
  came from other frames. A tilt or diagonal move uncovers far more (90% in
  the tilt test).
- Characters that move differently from the background are lined up per
  32 px tile. A tile that straddles a character edge and the background can
  bring in a few wrong pixels at that edge.
- Text without an outline on a bright background, text that touches the
  frame edge, and stylised karaoke or sign typesetting are not detected. Use
  Box Region for those.
- The Box Region is one fixed rectangle; it does not track a moving logo.
- 8-bpc. Reads up to 2 × Temporal Search frames per render.

---

## Verification (2026-11-26)

Offline preview `tests\suberaser_preview.cpp` uses the same `ZTFX_SubEraser.h`
as the plugin. The test clips are real anime frames (Kagenashi preview,
upscaled to 1080p). Subtitles are burned in with PIL (Arial/Trebuchet/Verdana
Bold, 3–4 px black outline, one with a soft shadow, one yellow), then
x264-encoded (CRF 18, 4:2:0). Each clip has a clean ground truth. Scripts:
`tests\plates\suberaser\mkdata.py` and `runall.sh`. All 19 runs pass. Full
numbers are in `suberaser_metrics.txt`.

| Case (1080p, Temporal Search 8) | Recall | Result PSNR | Blur fill PSNR | Rebuilt from frames |
|---|---|---|---|---|
| Camera tilt + pan, white subs | 1.000 | 30.9 dB | 18.2 dB | 90 % (41.9 dB) |
| Static shot, subtitle appears 6 frames earlier | 0.999 | 34.5 dB | 14.2 dB | 99 % |
| Same, yellow subtitle | 1.000 | 32.6 dB | 14.5 dB | 98 % |
| Fast horizontal pan (29 px/frame) | 1.000 | 15.9 dB | 15.9 dB | 27 % (27.6 dB) |
| Corner logo, Box Region | 1.000 | 29.0 dB | 15.5 dB | 82 % |
| Static, Temporal Search 0 (Patch Fill only) | 0.999 | 15.3 dB | 14.2 dB | 0 % |

- In every run, pixels outside the mask and blend ring are bit-identical.
- False-positive share of the mask is 0.0–0.8 %. A clean frame of the same
  shot gives an empty mask, and Subtitles + Box on the logo clip finds no
  lines.
- Half resolution (960×540, sizes scaled) gives the same behaviour: tilt
  27.8 dB, static 33.8 dB.
- Time per 1080p frame with two subtitle lines and Temporal Search 8 is
  0.3–0.8 s on the dev machine (16 threads). Frames with nothing detected
  take about 10 ms.
- Sheets (burned | mask: green = from frames, red = from the picture |
  result | clean) in `tests\plates\suberaser\`.
- **It has not run inside After Effects.** The frame fetching via
  `PF_CHECKOUT_PARAM` follows ZT Afterimage but has not been tested in a host.
