# ZT Rip Clean

ZT Rip Clean repairs low quality anime rips in one effect: it smooths block artifacts, banding, mosquito noise and sharpening halos, puts colour back on the line art, and restores thin lines, with presets for web rips, heavy compression, old DVDs and blurry upscales, and a before and after split.

| | |
|---|---|
| Category in AE | Effect > Zink Tools |
| Released | 2026-11-26 |
| Source | [`src/ZT_RipClean.cpp`](../src/ZT_RipClean.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_RipClean
```

Result: `build/out/Release/ZT_RipClean.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_RipClean
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT RIP CLEAN
------------

One effect that repairs low-quality anime source: YouTube re-uploads, old DVD
rips, heavily compressed clips. It removes block edges, colour banding,
mosquito noise around lines, sharpening halos and chroma bleed, then re-crisps
soft line art. It is under Zink Tools (Zink ZT Rip Clean).

---

USE IT IN 3 STEPS
-----------------

1. Apply it to the rip layer (before any grading or FX).
2. Pick a Preset that matches the source, or leave it on Custom and set
   each topic's Amount.
3. Set View to *Split Before/After* or *Fixes x8* to check what changed,
   then back to *Result*.

PRESETS
-------

A preset replaces only the seven stage Amounts at render time. The knobs
(Strength, Range, Radius and so on) are still yours. The Amount sliders are
ignored while a preset is selected; switch to Custom to use them.

| Preset | Deblock | Deband | Dering | Dehalo | Chroma | Line | Grain |
|---|---|---|---|---|---|---|---|
| Light Web Rip | 60 | 50 | 60 | 60 | 60 | 10 | 0 |
| Heavy Compression | 100 | 80 | 100 | 60 | 80 | 15 | 10 |
| Old DVD | 80 | 60 | 80 | 80 | 100 | 20 | 5 |
| Upscaled Blurry | 40 | 50 | 40 | 40 | 60 | 90 | 5 |

CONTROLS
--------

| Control | What it does |
|---|---|
| Preset | Custom, Light Web Rip, Heavy Compression, Old DVD, Upscaled Blurry. |
| Deblock Amount, Block Size, Strength | Finds the 8 or 16 px block grid and its offset from the picture, then ramps out small steps on block boundaries. Higher Strength fixes bigger steps; large steps and textured spots count as real edges and are left alone. |
| Deband Amount, Range, Threshold, Dither | f3kdb-style. A pixel takes the mean of 8 random references within Range when they are all within Threshold (8-bit levels). Dither stops the 8-bit output from banding again. |
| Dering Amount, Radius | Smooths flat areas within Radius of strong edges (mosquito noise). Neighbours across the edge are excluded, so the line itself stays sharp. |
| Dehalo Amount, Halo Width | Pulls thin bands beside lines that are lighter than the flat fill back to the fill. It measures how haloed the frame is and backs off on clean footage. |
| Chroma Fix Amount, Auto Chroma Shift, Shift X/Y [24, 25] | Re-aligns the colour layer to the line art (Auto correlates edge maps), then rebuilds colour near lines with a luma-guided filter, so red stops at the line. |
| Line Restore Amount, Thickness | Steepens soft edges between their local dark and light values, with no halo. It only acts on blurred edges. Thickness -100 thins lines, +100 thickens them. |
| Grain Amount, Size | Fine mono grain, different each frame. Masks leftover blotches. |
| View, Split Position | Result, Split Before/After (left half is the original), Fixes x8 (absolute change x8). |

Topic start/end markers are indices 2/6, 7/12, 13/16, 17/20, 21/26, 27/30 and
31/34. All Amounts 0 (Custom) is a bit-identical passthrough. Pixel sizes scale
with the preview resolution. The effect is multi-frame-render safe (no shared
state).

ORDER OF OPERATIONS
-------------------

chroma fix -> deblock -> dering -> dehalo -> deband -> line restore -> grain, in
float Y/Cb/Cr, quantised once at the end.

WHAT IT DOES NOT DO
-------------------

- It cannot bring back detail the encoder threw away. At crf 47 it softens the
  blocks, but the mush stays mush.
- Auto Chroma Shift finds whole-pixel offsets and tends to under-read them (a
  real 2 px shift reads as about 1.3). It can also lock onto a colour-graded or
  glow look where colour legitimately does not sit on the lines (the band test
  still reads about 1 px). Turn Auto off and set X/Y by eye in those cases.
- Dehalo fixes light halos only. Dark undershoot is too close to faint line art
  to touch safely. Thin bright details more than about 45 levels above the
  fill, such as eye highlights, are protected on purpose.
- Line Restore above about 30% on sources that are already sharp starts to
  alias diagonal lines. It is for blurry or upscaled sources.
- Deband can flatten genuine low-contrast gradients finer than Threshold.
- 8-bpc. Alpha is passed through, and colour is processed as stored, so the
  effect is meant for opaque footage.
```


### Install - Windows

```text
ZT Rip Clean
============

ZT Rip Clean repairs low quality anime rips in one effect: it smooths block artifacts, banding, mosquito noise and sharpening halos, puts chroma back on the line art, and restores thin lines, with presets for web rips, heavy compression and old DVDs.
```

## How it works (developer notes)

One effect that repairs low-quality anime source: YouTube re-uploads, old DVD
rips, heavily compressed clips. It removes block edges, colour banding,
mosquito noise around lines, sharpening halos and chroma bleed, then re-crisps
soft line art. It is under **Zink Tools** (`Zink ZT Rip Clean`).

Renderer: `ZTFX_RipClean.h` (no AE calls), shared with `tests/ripclean_preview.cpp`.

---

## Use it in 3 steps

1. Apply it to the rip layer (before any grading or FX).
2. Pick a **Preset** that matches the source, or leave it on **Custom** and set
   each topic's Amount.
3. Set **View** to *Split Before/After* or *Fixes x8* to check what changed,
   then back to *Result*.

## Presets

A preset replaces only the seven stage **Amounts** at render time. The knobs
(Strength, Range, Radius and so on) are still yours. The Amount sliders are
ignored while a preset is selected; switch to **Custom** to use them.

| Preset | Deblock | Deband | Dering | Dehalo | Chroma | Line | Grain |
|---|---|---|---|---|---|---|---|
| Light Web Rip | 60 | 50 | 60 | 60 | 60 | 10 | 0 |
| Heavy Compression | 100 | 80 | 100 | 60 | 80 | 15 | 10 |
| Old DVD | 80 | 60 | 80 | 80 | 100 | 20 | 5 |
| Upscaled Blurry | 40 | 50 | 40 | 40 | 60 | 90 | 5 |

## Controls (param index in brackets)

| Control | What it does |
|---|---|
| Preset [1] | Custom, Light Web Rip, Heavy Compression, Old DVD, Upscaled Blurry. |
| **Deblock** Amount [3], Block Size [4], Strength [5] | Finds the 8 or 16 px block grid and its offset from the picture, then ramps out small steps on block boundaries. Higher Strength fixes bigger steps; large steps and textured spots count as real edges and are left alone. |
| **Deband** Amount [8], Range [9], Threshold [10], Dither [11] | f3kdb-style. A pixel takes the mean of 8 random references within Range when they are all within Threshold (8-bit levels). Dither stops the 8-bit output from banding again. |
| **Dering** Amount [14], Radius [15] | Smooths flat areas within Radius of strong edges (mosquito noise). Neighbours across the edge are excluded, so the line itself stays sharp. |
| **Dehalo** Amount [18], Halo Width [19] | Pulls thin bands beside lines that are lighter than the flat fill back to the fill. It measures how haloed the frame is and backs off on clean footage. |
| **Chroma Fix** Amount [22], Auto Chroma Shift [23], Shift X/Y [24, 25] | Re-aligns the colour layer to the line art (Auto correlates edge maps), then rebuilds colour near lines with a luma-guided filter, so red stops at the line. |
| **Line Restore** Amount [28], Thickness [29] | Steepens soft edges between their local dark and light values, with no halo. It only acts on blurred edges. Thickness -100 thins lines, +100 thickens them. |
| **Grain** Amount [32], Size [33] | Fine mono grain, different each frame. Masks leftover blotches. |
| View [35], Split Position [36] | Result, Split Before/After (left half is the original), Fixes x8 (absolute change x8). |

Topic start/end markers are indices 2/6, 7/12, 13/16, 17/20, 21/26, 27/30 and
31/34. All Amounts 0 (Custom) is a bit-identical passthrough. Pixel sizes scale
with the preview resolution. The effect is multi-frame-render safe (no shared
state).

## Order of operations

chroma fix -> deblock -> dering -> dehalo -> deband -> line restore -> grain, in
float Y/Cb/Cr, quantised once at the end.

## How it was tested

`tests/ripclean_preview.cpp` (target `ripclean_preview`):

    python (local test file) (local test file)
    build_tests\Release\ripclean_preview.exe (local test file) tests/plates/ripclean
    ... <sets> <out> stages [amount]      # each stage alone, metric deltas
    ... <sets> <out> dump <set> 7 amounts  # writes dump.rgba for inspection

The test sets are clean 720p shots (kagenashi, silhouetteswap, paperflip, a
wistoria still), each degraded with ffmpeg:

- **web**: unsharp plus H.264 crf 40
- **mpeg2**: MPEG-2 q22
- **dvd**: 2 px chroma shift, 720x480 MPEG-2, then upscaled
- **band**: 6-bit posterize plus H.264 crf 26
- **blur**: half-res plus bicubic upscale
- **heavy**: H.264 crf 47

The repairs are scored with grain off. The guards check that PSNR, SSIM and
each targeted metric improve, that sharpness at clean edges stays at least 95%
of min(degraded, clean), that all-zero amounts give a bit-identical
passthrough, and that 1080p renders in under 1 s (about 0.2 s measured).

| Set | PSNR deg -> fixed | SSIM | Targeted metric |
|---|---|---|---|
| web | 29.24 -> 29.39 | .9166 -> .9186 | blockiness .195 -> .126, halo 8.21 -> 7.93 |
| mpeg2 | 35.01 -> 35.43 | .9803 -> .9820 | blockiness .263 -> .090, ringing 4.17 -> 3.48 |
| dvd | 30.35 -> 31.04 | .9255 -> .9285 | edge chroma error 7.31 -> 6.31 (shift found 1.3 px) |
| band | 41.48 -> 41.60 | .9903 -> .9906 | staircase contours 23318 -> 22118 |
| blur | 32.72 -> 33.06 | .9764 -> .9768 | edge sharpness .70 -> .73 |
| heavy | 25.99 -> 26.06 | .8275 -> .8294 | blockiness .349 -> .192 |

Sheets in `tests/plates/ripclean/`: `<set>_crop.png` shows degraded | repaired
| clean at 3x, and `<set>_full.png` shows degraded | repaired.

## What it does not do

- It cannot bring back detail the encoder threw away. At crf 47 it softens the
  blocks, but the mush stays mush.
- Auto Chroma Shift finds whole-pixel offsets and tends to under-read them (a
  real 2 px shift reads as about 1.3). It can also lock onto a colour-graded or
  glow look where colour legitimately does not sit on the lines (the band test
  still reads about 1 px). Turn Auto off and set X/Y by eye in those cases.
- Dehalo fixes light halos only. Dark undershoot is too close to faint line art
  to touch safely. Thin bright details more than about 45 levels above the
  fill, such as eye highlights, are protected on purpose.
- Line Restore above about 30% on sources that are already sharp starts to
  alias diagonal lines. It is for blurry or upscaled sources.
- Deband can flatten genuine low-contrast gradients finer than Threshold.
- 8-bpc. Alpha is passed through, and colour is processed as stored, so the
  effect is meant for opaque footage.
