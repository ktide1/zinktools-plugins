# ZT Eye Sparkle

Animates the eyes in any shot or manga panel: finds each eye and its iris by itself, looks around, blinks, and adds catchlights, star sparkles and wet highlights that fit the drawing, outlined in ink on manga. Also works on cut-out eyes. After installing, run the included Get Models.bat once to download its model files (about 119 MB).

| | |
|---|---|
| Category in AE | Effect > Zink Anime |
| Released | 2026-12-05 |
| Source | [`src/ZT_EyeSparkle.cpp`](../src/ZT_EyeSparkle.cpp) |
| Platforms | Windows (ONNX Runtime + DirectML; models via `tools/get_models`) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK -DONNXRUNTIME_DIR=C:/onnxruntime-directml
cmake --build build --config Release --target ZT_EyeSparkle
```

Result: `build/out/Release/ZT_EyeSparkle.aex`

## Models

This effect runs open AI models. Fetch them once (Windows PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File tools/get_models/get_models.ps1 -List tools/get_models/models_eyesparkle.txt -Root build/models
```

That fills `build/models/Plug-ins/ZinkTools/ZT AI/ZTAIAssets`. Copy that `ZT AI` folder next to the installed `.aex`. Model credits and licences: [`models/ZT-AI-NOTICE.txt`](../models/ZT-AI-NOTICE.txt).

## How to use


### Install - Windows

```text
ZT Eye Sparkle
==============

Animates the eyes in any shot or manga panel: finds each eye and its iris by itself, looks around, blinks, and adds catchlights, star sparkles and wet highlights that fit the drawing, outlined in ink on manga. Also works on cut-out eyes.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  LICENSE.txt              the licence agreement
  HOW TO USE.txt           the controls
  Plug-ins\ZinkTools\      the effect
  Get Models.bat           fetches the model files (run this first)
  engine\                  the script Get Models.bat runs, and its file list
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

4. Start After Effects. The effect appears under

     Effect > Zink Tools > ZT Eye Sparkle

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark. The
effect itself never connects to the internet; only Get Models.bat downloads.


GRAPHICS CARD
-------------
The effect uses your graphics card through DirectML (any DirectX 12 card from
NVIDIA, AMD or Intel) and falls back to the processor when there is none.
The model files are only read from your disk. After Get Models.bat has run,
nothing is downloaded again.


UPDATING FROM THE FIRST ZT EYE SPARKLE
--------------------------------------
Copy the ZinkTools folder over the old one and run Get Models.bat once.
Comps made with the first release open and render as before.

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
ZT Eye Sparkle
==============

An eye animator with sparkles that fit the drawing. Put it on a whole shot or a manga panel and it finds every eye by itself, or put it on an eye you have cut out. The iris looks around, the eyes blink, and catchlights, star sparkles and wet highlights are added in the style of the art.

FIRST, GET THE MODELS (once)
1. Unzip the whole download to a folder.
2. Double-click "Get Models.bat". It downloads the eye finder (an anime eye detector, fetched from its author's page) and MobileSAM, plus the runtime that runs them, into Plug-ins\ZinkTools\ZT AI\ZTAIAssets. Files you already have from ZT Eye Swap or another ZT AI effect are reused.
3. Copy the Plug-ins\ZinkTools folder into your After Effects Plug-ins folder and restart After Effects.
Cut-out eyes, Iris Layer and Manual Circle work without the models.

ON A WHOLE SHOT OR A MANGA PANEL
1. Put Effect > Zink Tools > ZT Eye Sparkle on the footage or panel layer. Find Iris From is Auto: on a layer that fills the frame it finds every eye, cuts each one out along its exact opening and measures its iris. Nothing to place or track.
2. Set Output to Show Found Iris to see what it found: the opening in grey, the iris in red, the fitted iris outline in green.
3. Black-and-white manga is recognised by itself: the inked iris ring is fitted exactly, sparkles are drawn white with an ink outline in the panel's line weight, shading is screentone, and blinks close in paper colour. Shot Style (in Find Eyes In Shot) can force Colour or Manga Ink.
4. Lid Colour left at its default takes the skin colour from the shot around each eye.
5. Find Eyes In Shot: Sensitivity (higher finds smaller or harder eyes), Shot Style, Steady Between Frames (smooths the fit with the frames either side, never across a cut).

ON A CUT-OUT EYE
1. Cut out the eye opening (the white and the iris, without the skin) onto its own layer and apply the effect to it. Leave a little transparent space around it for the lash twinkles.
2. Find Iris From:
   - Auto: the iris is found for you.
   - Iris Layer: apply the effect to a layer with the whites only and pick your iris layer. Both layers must be the same size and position. Hide the iris layer itself.
   - Manual Circle: place Iris Centre and Iris Radius yourself.
   - Find Eyes In Shot: use the eye finder even on a cut-out layer.

MOVE, BLINK, SPARKLE
- Look: Auto Glances (holds, then quick darts), Look At Point (follows Look Target; both eyes turn to it), Offset (keyframe Look X and Look Y) or Still. Look Range sets how far it moves; Pupil Size widens or narrows the pupil.
- Blinking: Auto Blink blinks every few seconds. Keyframe Lid Closed for your own blinks or a squint.
- Sparkles: Style (Anime, Manga, Real), Catchlight, Light Angle, Star, Iris Specks, Twinkle Speed, Lash Sparkles, Sparkle Colour.
- Shading: Lid Shadow, Iris Glow, Limbal Ring, Wet Line, Tears.
- Output: Over Layer, Sparkles Only (transparent), Show Found Iris.

GOOD TO KNOW
- An eye that is closed, turned away or fully behind hair is left alone; the effect never guesses.
- On a shot the first frame takes a second or two while the models load, then about half a second per frame with Steady Between Frames on.
- A huge catchlight that runs into the white can make the found iris a little small on that eye; lower Look Range if the edge shows when it looks around.
- Projects made with the first release open unchanged.
```

## How it works (developer notes)

An eye animator for eyes you have already cut out. It finds the iris, makes it look around, dilates the pupil and blinks. It also shades the eye and adds the panel sparkles: a hard catchlight, a four-point star with a smaller companion, starry specks in the iris and twinkles on the lash line.

Effect > Zink Tools > **ZT Eye Sparkle** (match name `Zink ZT Eye Sparkle`, file `ZT_EyeSparkle.aex`).

## Use it

1. Cut out the eye opening (the white plus the iris, without the skin) onto its own layer. Apply the effect to that layer. Leave a little transparent padding around it if you want the lash twinkles to show above the lid.
2. Pick **Find Iris From**:
   - **Auto (Whole Eye Layer)**: the iris is found for you. This is the default.
     - Inside the opening, the eye is split into dark and light with Otsu's threshold.
     - The biggest dark blob away from the cut edge is the iris; an ellipse is fitted to it.
     - Its top may be hidden under the lid, so the ellipse is fitted from the visible bottom.
     - Set **Output > Show Found Iris** to see the blob in red and the ellipse in green.
   - **Iris Layer**: apply the effect to a layer with the whites only and pick your iris layer. Both layers must be the same size and in the same place (cut from the same frame). Hide the iris layer itself.
   - **Manual Circle**: place **Iris Centre** and **Iris Radius** yourself.
3. Pick a **Look** mode:
   - **Auto Glances** (default): the eye holds still, then darts to a new point in 0.07 s, and often comes back to centre.
   - **Look At Point**: the eye follows **Look Target**.
   - **Offset**: keyframe **Look X** and **Look Y**.
   - **Still**.
   - **Look Range** sets how far the iris can travel. **Pupil Size** widens or narrows the pupil without moving the iris edge.
4. Blinking:
   - **Auto Blink** blinks every **Blink Every** seconds, with jitter and an occasional double blink.
   - Keyframe **Lid Closed** for blinks by hand, or to squint.
   - The upper lid comes down in **Lid Colour**, carrying a lash line as thick as the line drawn on your art (scaled by **Lash Line Weight**). When the eye is shut, the line is the curve where the lids meet.

## Sparkles and shading

- **Style:**
  - **Anime**: hard shapes.
  - **Manga**: the iris goes to grey tones and the shapes are hard white.
  - **Real**: a soft catchlight with a bloom and a dimmer star.
- **Catchlight**: a hard white oval toward **Light Angle**, plus a small dot on the opposite low side. In Anime and Manga it stays locked to the iris. In Real it slides a little less than the iris, as a corneal reflection does.
- **Star**: a four-point sparkle with a long vertical arm, a short horizontal arm, a soft halo, a faint streak down, and a smaller companion. It pulses with **Twinkle Speed**.
- **Iris Specks** are tiny stars inside the iris that twinkle and drift slowly. **Lash Sparkles** pop along the lid line.
- **Shading:**
  - **Lid Shadow** darkens the top of the iris.
  - **Iris Glow** (in **Glow Colour**) lights its lower half.
  - **Limbal Ring** darkens its rim.
  - **Wet Line** adds a bright line along the lower lid.
  - **Tears** adds a lens of water welling up from the lower lid.
- **Output:**
  - **Over Layer**: the animated eye.
  - **Sparkles Only**: the sparkles on transparent, for a glow or add pass.
  - **Show Found Iris**: what the auto finder saw.

## How it is built

`ZTFX_EyeSparkle.h` holds all the analysis and drawing. `ZT_EyeSparkle.cpp` reads the controls and checks out the Iris Layer.

- **Analysis (every frame, deterministic):**
  - the opening is taken from the alpha, with top and bottom per column;
  - the iris is found with an Otsu threshold, 4-connected blobs and moments;
  - the white is averaged per row, so the lid-shadow gradient survives where the old iris is painted over;
  - the thickness of the drawn top line is measured as the median dark run below the cut edge.
- **Moving the iris:** the old iris is painted over with the row-averaged white. The iris is then redrawn where it looks now, clipped by the opening. The art's own top line stays on top.
  - The pupil is a radial remap, so the iris edge does not move.
  - Pixels hidden under the lid are filled by mirroring the visible half.
- **Motion:** glances and blinks are closed-form in time, so scrubbing matches a straight render.

## What it does not do

- In Auto mode the iris must be the darkest large shape in the opening. Very pale irises on a dark eye white need **Manual Circle** or an **Iris Layer**.
- The redrawn iris above the lid line is mirrored from the visible part. A highly asymmetric iris design can look slightly different when the eye looks up.
- The output is the layer's size, so sparkles past the layer edge are cut off. Pad the cut-out.
- The Iris Layer must be the same size and position as the eye layer.

## Verification (2026-12-05, build 1)

- **Built:** `build_eyesparkle\` (standalone project `eyesparkle\CMakeLists.txt`). It is also listed in the root `CMakeLists.txt` and `gen_pipl.ps1` (Glo 4, Glo2 134217728, Ver 524289).
- **Rendered offline and looked at:** `tests\eyesparkle_preview.cpp`, with sheets from `python tests\eyesparkle_sheets.py tests\out\eyesparkle`. It uses two drawn cut-out eyes, one anime colour and one manga ink with screentone. The run covers:
  - the found iris;
  - each style;
  - a 3x3 look grid;
  - a glance sequence;
  - a blink sequence;
  - pupil sizes;
  - tears;
  - Sparkles Only;
  - a separate Iris Layer;
  - Manual Circle with Look At Point;
  - half res and HD.
- **Guards:**
  - the iris is found within 2 px on both eyes;
  - a still eye with nothing added matches the art (mean difference 0.16/255);
  - left and right differ;
  - auto blink closes the eye;
  - the Iris Layer moves;
  - renders are deterministic;
  - half res matches full;
  - a 1920x1080 eye layer takes about 290 ms.
- **Host test against the built .aex:** `tests\eyesparkle_host_test.cpp` passed 21 of 21. It checks:
  - flags and 47 params;
  - the default adds sparkles;
  - glances change over time;
  - Lid Closed shuts the eye;
  - all look modes and styles render and differ;
  - the Iris Layer is checked out by index and moves;
  - the Outputs and Half resolution.
- **Fixed during review:**
  - Manual Circle left a ghost of the old iris.
  - A fully shut eye had no lid line.
  - The catchlight slid off the iris on far looks in the drawn styles.
  - The redrawn iris covered the art's own top line.
- **Not yet seen in After Effects.** It is not installed in AE and not on the site.

## Build 2 (2026-12-06): Find Eyes In Shot

- **Find Iris From** gains a fourth choice, *Find Eyes In Shot*; *Auto* (renamed "Auto (Cut-out Eye or Shot)") uses
  it by itself when more than 85% of the layer is opaque, so the effect works dropped on a whole shot or manga panel.
  A cut-out eye still takes the build-1 path, unchanged.
- New topic **Find Eyes In Shot** (appended): Sensitivity, Shot Style (Auto | Colour | Manga Ink), Steady Between
  Frames. Glo is now 6 (WIDE_TIME_INPUT for Steady), Ver 524290.
- How (ZTFX_EyeSparkleShot.h): ZT Eye Swap's finder (ZTFX_EyeFind.h: eye detector + MobileSAM + GrabCut, or the
  manga ring fit) gives each eye's opening and iris. Each eye becomes a cut-out (alpha = opening plus the iris disk),
  with the measured ellipse (`IF_SHOT`, `Params::shotX..shotRy`) and the finder's iris pixels (`Eye::irisMask`, moved
  and painted out with the ellipse). The build-1 animator renders it; the result goes back over the shot.
- Shot details: lid colour comes from the shot's skin around each eye when Lid Colour is at its default; each eye
  gets its own speck and twinkle seed (`salt`), glances and blinks stay shared; the measured line width is capped
  (a found opening can start on a dark iris).
- Manga panels: sparkles get an ink outline in the panel's line weight (`inkOutline`), shading is screentone, no
  glow, and the iris is moved out past its inked ring so the ring keeps its weight.
- Needs the ZT AI models (Get Models.bat in the ZIP: zt_eyes.onnx from its author, MobileSAM, runtime). Cut-out,
  Iris Layer and Manual Circle need nothing.
- Verified offline: manga panel (looks, blinks, outlined sparkles), clips 153, 300, 111, 9, 80 (80 = sunglasses,
  nothing found, passed through), host test 21/21. Known weak spot: clip 300's right eye, where a huge catchlight
  joins the white, shows some white stair-steps when the iris looks away. Not run inside After Effects.
