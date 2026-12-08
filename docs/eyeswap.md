# ZT Eye Swap

Swap the eyes in any shot or manga panel for one of 122 eye designs, from anime replicas to realistic. It finds every eye by itself and paints the new one into the exact shape of the old, matched to the shot's resolution, lines and grain (ink and screentone on manga), following every eye movement. After installing, run the included Get Models.bat once to download its model files (about 119 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Anime |
| Released | 2026-12-06 |
| Source | [`src/ZT_EyeSwap.cpp`](../src/ZT_EyeSwap.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_EyeSwap
```

Result: `build/out/Release/ZT_EyeSwap.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_eyeswap.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### Install - Windows

```text
ZT Eye Swap
===========

Swap the eyes in any shot or manga panel for one of 122 eye designs, from anime replicas to realistic. It finds every eye by itself and paints the new one into the exact shape of the old, matched to the shot's resolution, lines and grain (ink and screentone on manga), following every eye movement.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  LICENSE.txt              the licence agreement
  HOW TO USE.txt           the controls
  Plug-ins\ZinkTools\      the effect
  Get Models.bat           fetches the model files (run this first)
  engine\                  the script Get Models.bat runs, and its file list
  ZT Eye Browser\          the eye browser panel
  Install ZT Eye Browser.bat  installs the panel
  THIRD-PARTY.txt          the models and runtime this effect uses, and their licences


INSTALLING
----------
0. FIRST: double-click  Get Models.bat  in this folder (after unzipping).
   The effect runs on neural network files that are too big for this zip
   (about 119 MB for this effect). The script downloads them from
   assets.zinktools.com, and the eye detector from its author on
   huggingface.co, into  Plug-ins\ZinkTools  here, checks each one, and
   reuses any you already have from another ZT effect. Windows may ask you to
   confirm running it: choose "More info" then "Run anyway", or "Run".

1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this download into that folder.
   If Windows asks to merge with an existing ZinkTools folder, say yes.

4. Double-click  Install ZT Eye Browser.bat . It copies the ZT Eye Browser
   panel to your Adobe extensions folder (for your Windows user only) and
   turns on After Effects' switch for loading panels like it.

5. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Eye Swap

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark. The
effect itself never connects to the internet; only Get Models.bat downloads.


GRAPHICS CARD
-------------
The effect uses your graphics card through DirectML (any DirectX 12 card from
NVIDIA, AMD or Intel) and falls back to the processor when there is none.
The model files are only read from your disk. After Get Models.bat has run,
nothing is downloaded again.


UPDATING FROM THE FIRST ZT EYE SWAP
-----------------------------------
Copy the ZinkTools folder over the old one and run the Eye Browser installer
again (it now shows 122 eyes). Comps made with the first release open with
Find Eyes set to Manual Centres, so they render exactly as before.

IF THE EFFECT DOES NOT APPEAR
-----------------------------
* Make sure After Effects was fully restarted, and that the .aex file is inside
  the Plug-ins folder (a subfolder of it is fine).

* You do NOT need the Visual C++ redistributable for this plugin. It is
  statically linked, so there is no separate runtime to install.

* An older Zink Tools release left in the Plug-ins folder can stop After
  Effects loading anything at all. Remove it first.

* If the effect shows a red "missing" message on the layer, the model files are
  not beside it: run Get Models.bat, then copy the ZinkTools folder again.

* This plugin is Windows only. It will not run on macOS.
```


### How To Use

```text
ZT Eye Swap
===========

Replaces the eyes in your shot or manga panel with one of 122 eye designs: anime (including 22 close copies of well-known anime eye styles), manga ink, cartoon, stylized and realistic human. By default it finds every eye in every frame by itself and paints the new eye into the exact shape of the old one, at the shot's resolution, line colour, softness and grain, following the eye wherever it looks.

FIRST, GET THE MODELS AND INSTALL THE EYE BROWSER (once)
1. Unzip the whole download to a folder.
2. Double-click "Get Models.bat". It downloads the eye finder (an anime eye detector, fetched from its author's page) and MobileSAM, plus the runtime that runs them, into Plug-ins\ZinkTools\ZT AI\ZTAIAssets. Files you already have from another ZT AI effect are reused.
3. Double-click "Install ZT Eye Browser.bat". It copies the "ZT Eye Browser" panel into your Adobe extensions folder for your Windows user.
4. Copy the Plug-ins\ZinkTools folder into your After Effects Plug-ins folder and restart After Effects.

USE IT
1. Put Effect > Zink Tools > ZT Eye Swap on your footage layer. That is all: Find Eyes is set to Automatically, so every visible eye is found, fitted and replaced on every frame. No centres, no tracking, no keyframes.
2. Click "Open Eye Browser..." to pick the eye:
   - search ("ringed", "pinwheel", "slit", "star", "hazel", "cat"...), filter by family or iris colour;
   - click an eye to preview it, double-click (or Enter, or Apply To Layer) to use it;
   - arrows move, F favourites, R random.
   The choice goes into Eye Design, so you can keyframe it and undo it. You can also type a number from 1 to 122.
3. Tick Show Eyes Found to see what it found: a blue box per eye, the eye opening in green and the fitted iris in yellow.

FIND EYES
- Find Eyes: Automatically, or Manual Centres (place the eyes yourself, as in the first release).
- Replace: Iris And Pupil swaps only the iris inside the actor's own lids and lashes (the most invisible result). Whole Eye replaces the eye white, lids and lashes with the design, warped to the found opening.
- Sensitivity: higher finds smaller or harder eyes, lower ignores doubtful ones.
- Match Shot (%): how far the new iris takes on the shot's own softness, grain, line colour and white colour.
- Keep Shot Catchlights (%): keeps the shot's own white highlights on top of the new iris.
- Steady Across Frames: smooths the fit with the frames either side so the iris does not shimmer. It never smooths across a cut.
- Shot Style: Auto, Colour or Manga Ink. Auto recognises black-and-white manga panels by itself: there the inked iris ring is fitted exactly (not the pupil), and the new eye is drawn in ink and screentone in the panel's own line weight, so it matches the page.

LOOK AND FEEL
- Eye Design topic: Iris Hue Shift, Iris Size, Pupil Size, Highlights, Lash Weight.
- Light And Glass: Reflections, Refraction, Specular, Wet Line, Iris Glow.
- Output: Over Shot, Eyes Only (on transparent, for your own compositing), Show Tracker.
- Manual Centres mode keeps every control of the first release: Placement, Tracking, Look And Blink, Blend Into Shot.

GOOD TO KNOW
- An eye that is closed, turned away or fully behind hair is left alone; the effect never guesses.
- The first frame takes a second or two while the models load. After that it is about a third of a second per frame for two eyes on a recent graphics card.
- Hair falling across an eye can make the fit slip on that frame. Steady Across Frames hides most of it; for a stubborn frame, use Manual Centres.
```

## How it works (developer notes)

Replaces the eyes in a shot with one of 122 pre-rigged eye designs: 67 anime (22 of them close copies of well-known anime eye styles, ids 101-122), 10 manga ink, 8 cartoon, 17 stylized and 20 realistic human eyes. By default (build 2) it finds every eye on every frame by itself and paints the design into the exact shape of the actor's eye. Every design looks around, blinks and follows the head. Each is drawn as a real eyeball: the cornea refracts the iris and the wet surface reflects the shot.

Effect > Zink Tools > **ZT Eye Swap** (match name `Zink ZT Eye Swap`, file `ZT_EyeSwap.aex`). The browser panel is **ZT Eye Browser** (bundle `com.zinktools.eyebrowser`, Window > Extensions > ZT Eye Browser).

## Use it

1. Apply ZT Eye Swap to the footage layer.
2. Set **Eye 1 Centre** and **Eye 2 Centre** on the actor's eyes, and **Eye Width** to the width of one eye. Set **Head Tilt** if the head is rolled, and **Eye 2 Size** if one eye is nearer the camera.
3. Click **Open Eye Browser...**. The ZT Eye Browser panel opens on this layer, like the Rig Editor does for ZT Physics.
   - Search, filter by family (Anime, Manga, Cartoon, Stylized, Real, Favourites) and by iris colour.
   - Click an eye for the big preview. Double-click it, press Enter or press **Apply To Layer**.
   - The number goes into **Eye Design**, so it can be keyframed and undone.
   - Keys: arrows move, Enter applies, F favourites, R picks a random eye, / searches.
   - **Use Selected Layer** points the browser at the selected layer. On a layer without the effect, **Add To Layer** adds ZT Eye Swap first.
4. Moving shots:
   - **Tracking > Track From Reference Frame** follows both eyes from **Reference Time**. Place the eye centres on that frame.
   - With **Follow Head Roll And Size**, the head's roll and its distance to the camera come from the two tracked eyes.
   - **Output > Show Tracker** shows the tracked patches.
   - Or pick-whip the eye centres to an After Effects track, or keyframe them.

## Automatic mode (build 2, the default)

**Find Eyes > Automatically** needs no placement. Per frame, per eye (`ZTFX_EyeFind.h`, `ztfx::eyefind`):

1. The anime eye detector (`zt_eyes.onnx`, deepghs eye_detect_v1.0_s, OpenRAIL, fetched from its author by Get Models) gives a box. Sensitivity 0-100 maps to a score threshold `0.62 - 0.5*s/100`.
2. A 1024 crop, 1.6x the box, goes through MobileSAM (`zt_select_encoder/decoder.onnx`) with a box prompt. Of its four masks the most solid one that stays in the box is the eye **opening**.
3. GrabCut (own C++, `grabCut()`, matches OpenCV on 99.9% of pixels) splits the opening into white and iris: iris seed at the centre of darkness, white seeds at the corners. Catchlights count as iris, a thin-band trim removes the lid-shadow band.
4. The iris rim is traced with 96 rays from the seed and fitted with an upright least-squares ellipse plus outlier rejection. Upward rays are skipped on the first try because the lid hides the top of an anime iris.
5. From the shot it measures the white colour, the line colour, the iris brightness, the edge softness (blur sigma from the rim profile) and the grain. Results are cached per frame.

Render (`ZTFX_EyeSwapAuto.h`):

- **Iris And Pupil:** the design's iris colour (`irisColour`, shared with manual mode) in the fitted ellipse, shaded by the lid shadow from the opening's top edge, tinted to the shot's white, edge blurred to the shot's softness, grain added, the shot's own catchlights kept, clipped by the opening. Iris pixels GrabCut found outside the fitted ellipse (an iris running into tears) are covered with the iris body colour too, except in the top third where the mask runs into lid shadow. The actor's lids and lashes stay.
- **Whole Eye:** the full design drawn with the manual renderer, placed from the opening's corners, width, tilt and gaze, the right eye of a pair mirrored.
- **Steady Across Frames:** fits of t-1 and t+1 come from checkouts of the input. Radii take the median of 3. A centre that jumps more than 0.3r against agreeing neighbours is replaced. A one-frame dropout is bridged. It never smooths across a cut.
- An eye that is closed or not found is left alone.

Speed: about 240-330 ms a frame for two eyes after the models load (encode ~40 ms on the GPU, GrabCut ~50 ms per eye).

Params added after Output (append-only): Find Eyes topic, Find Eyes (Automatically | Manual Centres), Replace (Iris And Pupil | Whole Eye), Sensitivity, Match Shot (%), Keep Shot Catchlights (%), Show Eyes Found, Steady Across Frames. Projects saved with build 1 open with Find Eyes = Manual Centres (PF_ParamFlag_USE_VALUE_FOR_OLD_PROJECTS), so their render does not change; new instances default to Automatically.

Debug: `ZT_EYEFIND_STATS=1` prints timings to stderr, `ZT_EYEFIND_DUMP=<dir>` writes the fit planes.

## Controls

- **Eye Design:**
  - Eye Design (1-122) and the browser button;
  - Iris Hue Shift, Iris Size, Pupil Size, Highlights, Lash Weight.
- **Placement:** Eyes (one or two), the two centres, Eye Width, Eye 2 Size, Head Tilt, Openness, Mirror Eye 2 (the right-hand eye is mirrored so both outer corners point outwards).
- **Tracking:** Track From Reference Frame, Reference Time, Search Range (how far an eye can move in one frame), Track Patch, Follow Head Roll And Size.
- **Look And Blink:** Still, Auto Glances or Look At Point; Look Range, Glance Speed, Auto Blink, Blink Every, Lid Closed (for keyed blinks and squints). The upper lid rides up and down with the eye.
- **Light And Glass:** Reflections (of the shot, Fresnel-weighted), Refraction (iris parallax through the cornea), Specular, Light Direction, Wet Line, Iris Glow.
- **Blend Into Shot:**
  - Cover Original rebuilds the skin over the actor's own eye with a push-pull fill from the skin around it, so a smaller design leaves no trace.
  - Cover Size sets how much of that skin is rebuilt.
  - Match Shot Light dims or brightens the eye to the skin around it.
  - Also Edge Softness and Skin Grain.
- Random Seed, Opacity, **Output** (Over Shot, Eyes Only, Show Tracker).

## How it is built

- `ZTFX_EyeSwap.h` holds the renderer, the skin fill and the tracker. `ZT_EyeSwap.cpp` holds the controls, the browser button and the tracker's frame checkouts.
- **Designs:**
  - `eyeswap/designs.json` is the library: lid shape, iris colours, pattern and limbal ring, pupil shape, highlight layout, lashes and render style. It was researched from anime, manga and western eye styles and from real iris anatomy, with generic names only.
  - `python eyeswap/gen_eyes.py` turns it into `ZTFX_EyeSwapDesigns.inc` (the plugin's table) and `eyebrowser/designs.js` (the browser's list).
  - `eyeswap_preview.exe <out> thumbs` renders the browser's thumbnails and large previews, which are converted to `eyebrowser/thumbs/` and `eyebrowser/large/`.
  - After changing designs.json, rerun all three steps.
- **Eye:**
  - eye-local units, half the eye width;
  - lids are two profile curves (arc, corner sharpness, tilt, outer droop);
  - a sphere behind them with the iris as a disc on it (foreshortens when the eye turns);
  - the iris pattern is sampled through a Snell refraction at the cornea onto the iris plane;
  - reflections come from a blurred, downsampled copy of the frame;
  - cel styles get arc-shaped bands, ink gets screentone inside the iris, real gets stroma, crypts, collarette, furrows, hair lashes, caruncle and a lid margin.
- **Tracker:**
  - normalised cross-correlation of a luminance patch per eye, frame to frame from the reference frame;
  - each frame is scored against both the reference patch and the previous frame's patch;
  - sub-pixel peak;
  - the path is cached per effect instance, so scrubbing and re-renders are cheap and repeatable.
- **Browser button:** `openEyeBrowser()` works the same way as ZT Physics' `openRigEditor()`. It uses app.settings `ZT Eye Browser/target`, a CSXS event `com.zinktools.eyebrowser.load`, and the Window menu command only when the panel is not already open.

## What it does not do

- The tracker follows position (and roll and size from two eyes). It does not follow strong perspective turns of the head or occlusions. Key the centres or use an AE track for those.
- Cover Original rebuilds smooth skin. Hair or glasses crossing the eye are painted over inside the cover ellipse.
- Reflections use the frame itself as the environment, a plausible stand-in for what the eye would see rather than the room behind the camera.

## Verification (2026-12-06, build 1)

- **Built:** `build_eyeswap\` (standalone `eyeswap\CMakeLists.txt`, static CRT). Registered in the root `CMakeLists.txt` and `gen_pipl.ps1` (Glo 6, Glo2 134217728, Ver 524289).
- **Rendered and looked at:**
  - all 100 designs, as thumbnails and large previews;
  - 16 designs in a synthetic face;
  - look grids, a blink;
  - refraction and reflections on and off;
  - a tracked moving face;
  - half res and HD.
  - Run `tests\eyeswap_preview.cpp`, then make the sheets with `python tests\eyeswap_sheets.py tests\out\eyeswap`.
- **Guards (all pass):**
  - all designs distinct;
  - Cover Original changes the shot;
  - Eyes Only is transparent outside the eyes;
  - refraction and reflections change the eye;
  - deterministic;
  - glances move;
  - half res matches;
  - 1920x1080 with two eyes in about 110 ms;
  - the tracker stays within 4% of the eye width on a rolling, moving face;
  - tracking is repeatable.
- **Real .aex in the offline host** (`seq_host`, frame checkouts answered): 54 params. Tracking a moving plate found the eye centre exactly at frames 0, 12 and 23.
- **Browser panel:** tested in a browser outside After Effects (grid, filters, search, keyboard, preview). Installed to `%APPDATA%\Adobe\CEP\extensions\com.zinktools.eyebrowser`.
- **Installed** in AE (Beta) `Plug-ins\ZTUfoFX\` on 2026-12-06.
- **Not yet seen in After Effects.**

## Verification (2026-12-06, build 2)

- Offline host ((local test file)) with the real .aex, contact sheets in (local test file): clips 153, 111, 80 (left eye), 21, 228, 216, 300, 9, 189 fit well. Clips without visible eyes (63, 14, 51, 186) pass through untouched. Sequences on 153 and 80 checked for motion.
- Weak spots: translucent hair across an eye (clip 80 right eye) slips on some frames; a mostly hair-covered eye (147) is fitted only in part; Whole Eye can leave small slivers of the old eye at the corners.
- Not yet run inside After Effects itself.

## Build 3 (2026-12-06): manga ink panels

- New param **Shot Style** (`EW_STYLE`, appended after the Find Eyes topic): Auto | Colour | Manga Ink. Auto detects
  black-and-white ink inside each eye box (`looksInked`: little colour, some ink, lots of paper).
- Manga fit (`fitManga` in ZTFX_EyeFind.h): an ellipse search for the inked iris ring (dark inside the edge, paper
  outside), so the ring is the iris, not the pupil. The opening is the paper around it, cut to the box's width,
  under quadratic lid curves. `EyeFit::manga` and `ringW` (ring line width, frame px) are set.
- Manga paint: Iris And Pupil draws the design in ink and 45 degree screentone, in the ring's own line weight,
  with no colour and no shot catchlights. Whole Eye output is re-inked (`inkOver`).
- `steady()` moved from ZTFX_EyeSwapAuto.h into ZTFX_EyeFind.h (shared with ZT Eye Sparkle build 2).
- Verified offline: the manga panel ((local test file)) with designs 13, 101, 108, 1, 111, 15 and
  Whole Eye; the colour regression sheet (clips 300, 153, 111, 216, 80, 21, 9, 228) is unchanged, with no colour
  shot read as manga. Not run inside After Effects.
