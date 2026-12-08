# ZT Manga Edit

Builds a whole manga-edit shot from one panel: keys the paper out, tones the ink and moves a three-plane camera from a start time and a shot length, with no keyframes. 23 shot looks add skies, fire, lightning, light rays, streaks, foliage, newsprint, impact frames, particles and transitions, or plug in your own backdrop, foreground and print layers.

| | |
|---|---|
| Category in AE | Effect > Zink AMV |
| Released | 2026-11-20 |
| Source | [`src/ZT_MangaEdit.cpp`](../src/ZT_MangaEdit.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_MangaEdit
```

Result: `build/out/Release/ZT_MangaEdit.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_MangaEdit
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Manga Edit
=============

Builds a whole manga-edit shot from one panel. It keys the paper out of the drawing, tones the ink, and moves a three-plane camera across backdrop, subject and foreground with no keyframes: set a start time and a shot length. 23 shot looks add procedural skies, fire, lightning, light rays, anamorphic streaks, defocused foliage, ink and newsprint, impact frames, particles and transitions, and each one can be adjusted or replaced with your own backdrop, foreground and print layers.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.
   

4. Start After Effects. The effect appears under

     Effect > Zink AMV > ZT Manga Edit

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

* Updating from an earlier download that asked for a code? Replace the old .aex
  with this one. "ZT Licence.aex" from that download is no longer needed - you
  can delete it.

* This plugin is Windows only. It will not run on macOS.
```

## How it works (developer notes)

One effect that builds a whole manga-edit shot from one panel.
`Effects > Zink AMV > ZT Manga Edit` · match `Zink ZT Manga Edit` · feature id
`zt.amv.manga_edit` · Glo 4 · 122 params · 8 bpc.

Built 2026-11-20 from (local test file)).mp4` (a 35.7 s, 1024x576 edit;
the last 4 s are the TikTok end card). Reference frames used for the comparison
are in `tests/plates/mangaedit/ref_*.png`.

## How to use it

1. Put a manga panel in a comp: ink on white paper, or a cutout PNG with alpha.
   Scale it to fill the comp (precompose if you scale the layer, so the effect
   sees a comp-sized frame).
2. Apply ZT Manga Edit and pick a **Shot Look**.
3. Set **Shot Timing > Start Time** to where the shot starts on the layer and
   **Shot Length** to how long it runs. The camera move and the transitions
   run off those two numbers; nothing needs a keyframe.
4. Drag **Light > Light Position** to where the light is in the drawing (the
   sun, the doorway, the hit). Rays, streak, ghost, shafts, explosion and orb
   all sit on that point.

Control convention, same as ZT Finish Stack: sliders ending in **+** add to what
the look set, sliders ending in **%** scale it, popups offer **From Look**, and
the colour swatches apply only when **Look Sets Colors** is off (or the look is
Custom). **Output** shows each stage on its own.

## The shot table (reference time -> look)

| Ref time (s) | What is on screen | Shot Look |
|---|---|---|
| 0.3 - 1.3 | Dark figure against a blown-out sky, defocused leaves in front, rays, dust, a caption | Backlit Silhouette |
| 1.3 - 2.5 | Teal day scene, soft bush and tree in front, thin blue streak, opens on a white flash | Blue Meadow |
| 2.5 - 3.9 | Fire over a dark plate, red anamorphic streak, embers | Inferno |
| 3.9 - 5.1 | White paper with a text block, then an ink splat wipes to the next shot | Paper Memory |
| 5.2 - 5.9 | White-out zoom blur into a flower field | Flower Rush |
| 6.0 - 6.7 | Vivid cloud sky, purple flowers in front | Summer Sky |
| 6.8 - 7.3, 22.9 - 23.6 | Blue-white close-up with sparkles | Cold Close-Up |
| 7.3, 8.0 - 8.2 | One or two black-and-white threshold frames | Impact Cut |
| 7.5 - 7.7 | Red glowing outline and arcs on black | Crimson Neon |
| 8.3 - 8.8 | Thick orange bolts over a desaturated figure | Flame Bolts |
| 9.0 - 9.2 | Red star flare on a dusk sky | Blood Flare |
| 9.5 - 10.1 | White-hot blast with debris | Detonation |
| 10.1 - 10.8 | Red lightning, black silhouettes, rocks | Red Storm |
| 10.8 - 13.1 | Dark brick wall, red light shafts, script over it | Brick Shafts |
| 13.1 - 14.1 | Warm black-and-white close-up, heavy vignette | Sepia Ink |
| 14.1 - 16.0 | Blue day, trunk in front, newsprint haze on one side | Newsprint Ghost |
| 16.6 - 17.9 | Colour sky with an ink and newsprint mass on the left | Ink Mass |
| 18.0 - 20.2 | White ground, dark mass, red glowing orb | Red Orb |
| 20.3 - 21.9 | Dark red hall, vertical light pillar | Dark Throne |
| 22.0 - 22.8 | Figures against a white doorway | White Doorway |
| 23.7 - 27.1 | Washed-out memory, pale blue | High-Key Memory |
| 27.2 - 28.4 | Pastel flower field, warm soft blooms in front | Flower Grave |
| 28.5 - 30.6 | Lavender close-up, rainbow ghost, blue streak, bars | Lavender Flare |

## Stage order

subject matte (paper key) -> tone -> camera warp of the subject plane ->
backdrop on the far plane, light wrap, backlight -> focus falloff -> foreground
occluder on the near plane -> ink mass -> light pass (rays, streak, ghost,
shafts) -> energy (fire, lightning, fire bolts, neon outline, explosion, orb)
-> impact frames -> halftone, print, paper -> particles -> bloom, diffusion,
grade, vignette, grain, bars, fringe -> transition in / out.

## What it does not do

- It does not contain any artwork, footage or fonts. The fire, sky, flowers,
  leaves and print are procedural. The reference uses real fire plates, painted
  skies and photographed flowers; the procedural ones are stand-ins for those,
  and the **Backdrop Layer**, **Foreground Layer** and **Print Layer** inputs
  exist so real ones can be plugged in.
- Print overlays are pseudo-glyph strokes. They read as body text at overlay
  size; headline-size letters need the Print Layer.
- The camera is three flat planes (backdrop, subject, foreground). It does not
  cut the panel into depth layers; for that, pre-cut the panel and stack
  several layers, or use ZT Anime Parallax first.
- The paper key separates subject from paper by flooding near-white in from
  the frame edge. A panel with a grey or toned background has no paper to find
  and is treated as one plane (use **Subject Matte** or a cutout to split it).
- 8 bpc only. No 16 / 32 bpc path, no GPU path.
- One effect = one shot. A whole edit is one instance per panel layer.

## Verification (2026-11-20)

- `tests/mangaedit_preview.cpp`: 52 guards pass (both plates, every look,
  passthrough, paper key, transition, camera, half-res within 6.8 / 255).
  Sheets: `bash tests/mangaedit_sheets.sh` -> `tests/out/mangaedit/sheet_*.jpg`.
- `tests/mangaedit_host_test.cpp`: 14 / 14 against the built `.aex` staged
  beside the current `license\ZTLicense.dll`, including a Backdrop Layer served
  only through `checkout_param` and a half-resolution render.
- NOT yet seen in live After Effects.

**Trap found on the way:** `build\out\Release` holds an old `ZTLicense.dll`
(SHA a3e9678f...) and a `lease.bin` from 2026-09-03. Any host test run against
a plugin in that folder renders with the "ZT UNLICENSED" watermark, which shows
up as a ~2 / 255 mean difference and fails passthrough checks. Stage the `.aex`
beside `license\ZTLicense.dll` instead, as `tests/out/mangaedit/_stage` does.
