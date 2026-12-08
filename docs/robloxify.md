# ZT Robloxify

ZT Robloxify puts blocky Roblox style R6 and R15 avatars in After Effects, with faces, hair, hats, clothes and an original fight and dance move library that plays on your song's beats. Needs import: install the included panel and Python to build avatars from a picture, load a Roblox look, capture people from a clip and sync to beats.

| | |
|---|---|
| Category in AE | Effect > Zink Rig |
| Released | 2026-11-26 |
| Source | [`src/ZT_Robloxify.cpp`](../src/ZT_Robloxify.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_Robloxify
```

Result: `build/out/Release/ZT_Robloxify.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_Robloxify
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Robloxify
============

Blocky Roblox-style R6 and R15 avatars inside After Effects, with faces, hair, hats and clothes, an original
fight and dance move library that plays on your song's beats, and an avatar builder from a picture.

NEEDS IMPORT: the effect alone gives you the built-in looks and moves. Everything that brings something IN
(Avatar from Image, Load from Roblox, Capture -> Avatar Layers, beat sync) runs through the ZT Robloxify
panel and Python, so install the panel too (step 5) and have Python installed.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt            this file
  LICENSE.txt                      the licence agreement
  Plug-ins\ZinkTools\              the effect
  ZT Robloxify Panel.zip           the panel (avatar import, moves, beats, lighting)
  Install ZT Robloxify Panel.bat   installs the panel for your Windows user


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.

4. Start After Effects. The effect appears under

     Effect > Zink Rig > ZT Robloxify

5. For importing (recommended): unzip "ZT Robloxify Panel.zip" next to the .bat, double-click
   "Install ZT Robloxify Panel.bat", restart After Effects, then open

     Window > Extensions > ZT Robloxify

6. The import tools need Python 3.10 or newer on PATH (python.org, tick "Add python.exe to PATH"), plus:

     pip install numpy opencv-python pillow scipy scikit-image huggingface_hub onnxruntime trimesh

   Capture -> Avatar Layers (finding people in a clip) also needs:

     pip install torch ultralytics

   It downloads its pose model (yolov8n-pose.pt, AGPL-3.0) the first time you use it.

   Optional, advanced: rebuilding UGC hair and hats in 3D uses TripoSR (MIT). Put the TripoSR repository in
   the panel's bin\TripoSR folder (or set ZTRBX_TRIPOSR to where it is). Without it, those items fall back
   to flat pictures.

   FFmpeg on PATH is needed for beat sync and "Remake an edit" (ffmpeg.org).

There is no licence key, no code to enter and nothing to activate. The effect itself never connects to the
internet. "Load from Roblox" in the panel reads a player's PUBLIC look from Roblox's public web pages when you
press it; nothing else is sent anywhere.


IF THE EFFECT DOES NOT APPEAR
-----------------------------
* Make sure After Effects was fully restarted, and that the .aex file is inside the Plug-ins folder
  (a subfolder of it is fine).
* This plugin is Windows only.
```

## How it works (developer notes)

Blocky Roblox-style avatars inside After Effects. The R6 and R15 rigs are built to Roblox's published part sizes and joint positions. The panel adds faces, hair and hats, and clothes (procedural, or a real 585×559 Shirt/Pants template). It also builds an avatar from a picture, plays an original fight/dance move library on the song's beats, and can remake an edit with Roblox avatars.

## Where things are

| What | Where |
|---|---|
| Effect | **Effect > Zink Rig > ZT Robloxify** (`...\Plug-ins\ZTUfoFX\ZT_Robloxify.aex`) |
| Panel | **Window > Extensions > ZT Robloxify** (`%APPDATA%\Adobe\CEP\extensions\com.zinktools.robloxify`) |
| Python tools | the panel's `bin\` folder: `robloxify.py`, `robloxify_render.exe`, `zt_beats.exe` and `yolov8n-pose.pt` |
| Panel jobs output | `Documents\ZT Robloxify\` |
| Research | `robloxify\ROBLOXIFY_STUDY.md`, with rig numbers, templates, faces, emotes and edit styles, all sourced |
| Source | `ZTFX_Roblox.h` (engine), `ZT_Robloxify.cpp`, `tests\robloxify_render.cpp` (offline renderer), `tests\robloxify_host_test.cpp`, `robloxify\` (Python + panel) |

## Panel, top to bottom

1. **Avatar.** Pick a Look (Classic Noob, Default Guy, Hoodie, Anime Fighter, Suit + Shades, Ninja Cape, Twin Tails, Crown + Wings) and a Rig (R15 or R6), then press **New Avatar Layer**. This adds a comp-size solid with the effect. Its Background is set to *Avatar Only*, so it sits over your layers, and it is linked to the song layer.
   - **From Image File…** or **From Selected Footage (at CTI)** runs the image replicator. It samples skin, hair colour and style (spiky, long, curly…), shirt colour and pattern (checks, stripes, jacket), sleeve length, pants or shorts and shoes. Drawn characters get the Anime Eyes face, with the eye colour sampled. The result goes onto the selected avatar layer, or onto a new one.
2. **Moves + beat.** Pick a Move, and optionally a Second Move that swaps in every N beats. Press **Apply Move**. **Selected Layer = Song** points every avatar at that song.
3. **Lighting.** Pick a preset chip (Studio, Cinematic, Anime Rim, Neon Night, Sunset, Horror, Product, Classic). Optionally set a rim colour, rim and key strength, and whether the lights follow the 3D camera. Then press **Apply Lighting**. It goes onto the selected avatar layers, or onto every avatar layer if none is selected.
4. **Remake an edit.** Select the clip layer.
   - **Capture → Avatar Layers** finds each person per frame, builds a matching avatar per person and keyframes the R15 rig (Pose Sliders = *Replace*). Feet Position and Avatar Height follow the person. The layer's opacity goes off on frames with no one.
   - **Lighting** for the remake: *Roblox Studio* (default, closest to the game) or a cinematic preset.
   - **Render Full Remake** does the whole edit offline. It paints the original characters out, composites the avatars, makes a baseplate version and a side-by-side, and imports them above the clip.

## Buttons in the effect (no panel needed)

At the bottom of ZT Robloxify in Effect Controls:
- **Load from Roblox...** asks for a username or ID. In about 5 s the layer shows the player's public look: colours, face, hair and hats, clothes rebuilt from previews.
  - If **Roblox Studio** is installed, the exact body is then read in the background (panel checkbox **Exact body through Roblox Studio**, on by default). Studio opens minimised for about 20 s and never touches your mouse or keyboard. The same layer upgrades itself about a minute later (see below).
- **Avatar from Image...** asks for a picture and builds the look from it onto this layer. The first run loads the AI models, so it takes about 10 to 20 s.
- **Exact Avatar (Roblox Studio export) > Load Studio Export...** lets you pick a glTF you exported from Studio yourself.

All of them need Python on PATH and the ZT Robloxify panel files installed. They don't need the panel to be open.

## Load from Roblox: how "identical" is made

**1. Public look, instant.** This uses Roblox's public web APIs only: no login, no cookies.
- `users`: the username becomes an id.
- `avatar v2`: rig, exact body Color3s, scales, worn items.
- `thumbnails`: item renders and the full-body render.
- Dynamic heads show as Roblox's own picture of the head on a camera-facing card. Headless avatars hide the head.

**2. Exact avatar through Roblox Studio, no clicks** (`robloxify.py exact`, default `--route meshes`):
1. ZT Robloxify opens its **own** Studio, minimised, on a blank place. Your own Studio windows are never touched, and the window you were using gets focus back.
2. The **ZT Robloxify Studio plugin** builds the player's avatar and reads the R15 body meshes itself (AssetService EditableMesh). It posts them over localhost with where every worn item sits, then ZT closes that Studio. This takes about 10 to 20 s.
3. Roblox refuses plugins the head, accessories and clothing images. Hair, hats and dynamic heads are therefore rebuilt in 3D from their pictures. The shirt and pants are the rebuilt classic templates, projected onto each limb's box (front, back, sides, top, bottom) the way the template is defined.
4. Checked against Studio's own glTF export on 3 avatars: body geometry and joints are identical, and clothes look the same. Bundle bodies get a real LowerTorso, where the old export needed a stand-in.

**Old route** (`--route export`, not in the UI): clicks through Studio's **Save / Export > Export as glTF** with the real mouse and keyboard for about a minute. It gives Roblox's baked clothing texture, but breaks if you touch the PC while it runs.

Old route, step by step:

1. ZT Robloxify opens its **own** Studio window with a blank export place. Your own Studio windows are never touched.
2. The **ZT Robloxify Studio plugin** (installed into `%LOCALAPPDATA%\Roblox\Plugins`) gets the job over localhost. It builds the player's avatar with Roblox's own avatar builder, selects it, and reports where every accessory sits.
3. The helper clicks Studio's **Save / Export > Export as glTF**, handles the export dialogs and the Save box, then closes its Studio window. This takes over the real mouse and keyboard for about a minute in total. Any mouse or keyboard input while it runs breaks the export, which then reports "Studio did not write the glTF file" and keeps the public look. That's why it is opt-in.
4. The glTF becomes a mesh pack: the exact R15 body meshes with the **exact clothing texture** Studio bakes (shirt, pants, T-shirt, prints, chains), on the player's real joint layout.
5. **Items Roblox refuses to export** (marketplace dynamic heads, UGC hair and accessories) are rebuilt in 3D from their public pictures with **TripoSR**. That's a local GPU image-to-3D model (MIT licence), installed in (local test file), with weights in (local test file).
   - Each rebuilt item is fitted to the size and placement Studio reported.
   - Heads are recoloured to the player's skin.
   - Hair gets a face opening cut.
6. A body part a bundle refuses to export gets a stand-in block coloured from the clothes around it.

The pack lives in `%APPDATA%\ZT Robloxify\mesh\slot_N.ztrbxm` (one slot per player). The effect reads it through **Exact Body Slot**. It renders with the same lighting, 3D camera, moves, mocap and beat sync as the blocky rigs.

**Manual Studio route** (if the automatic one fails): in Studio, click **ZT Robloxify > Spawn Avatar** and type the name. Right-click the avatar > **Save / Export > Export as glTF**. Then in AE, press **Load Studio Export...**.

**CLI:**
```
python robloxify.py roblox <name|id> out.json
python robloxify.py exact <name|id> out.json
python robloxify.py studio export.gltf out.json
```

## Cinematic Lighting (effect group, appended at the end)

A three-light rig on the avatar:
- A **key** light, with real self-shadows, the ground shadow and plastic highlights.
- A cool **fill**.
- A coloured **rim** from behind.

Plus ambient occlusion (darkening in armpits, under the head, between the legs) and a soft **contact shadow** under the feet.

| Control | What it does |
|---|---|
| **Light Preset** | *Classic* (the older Look lighting), *Roblox Studio* (default), *Cinematic* (warm key, blue fill, strong rim), *Anime Rim* (cel-style cyan rim), *Neon Night* (magenta key, cyan rim), *Sunset* (low orange key), *Horror Under-light* (green from below, red rim), *Product Studio* (bright and even), *Custom* (sliders only). |
| **Lights Follow Camera** | On: the rig is placed relative to the camera, so an orbiting 3D camera keeps the same key/rim look from every angle. Off: the lights stay fixed in the scene and the camera walks round them. |
| **Key / Fill / Rim %**, **Tints** | Multipliers on the preset. A tint multiplies the preset's own colour, so use white to keep it. |
| **Key Angle / Height (offset)** | Swing the key around the avatar or raise it. Shadows follow. |
| **Rim Width %** | Width of the rim band. The rim is drawn only as a thin screen-space line on the silhouette and depth edges facing the rim light, capped at about 1/70 of the frame height. It never fills a face of a block, at any strength. |
| **Ambient, Highlights, Glossiness, Ambient Occlusion, Contact Shadow %** | Fine-tuning. |

Notes:
- *Neon Night* uses two rims (magenta left, cyan right) on a dim neutral front, so skin and clothes colours stay readable. *Cinematic* is about a 4:1 key/fill ratio with a warm key, cool fill, warm rim and the key pooling on the upper body.
- Highlights: the key is treated as a near light, so plastic gets a small sharp hot spot that slides with the key, not a whole glowing face.
- Self-shadows: the key casts between parts (an arm across the torso, the head onto the shoulders, hats onto the head). They are on via *Self Shadows* in the Look group.
- The rim only shows while the rim light is **behind** the subject. Once a fixed-light orbit brings the camera round to that side, it turns into a plain front light, with no glare and no rim.
- Keep the effect layer **2D**. AE warns if an effect that reads the camera sits on a 3D layer. Turn on *3D Camera* inside the effect instead.

## 3D Camera (effect group, appended at the end)

Turn on **3D Camera (follow the comp camera)**. The avatar then stands in the comp's 3D space:
- Its feet are at Feet Position x/y plus **Avatar Z**.
- **Y/X/Z Rotation** turns it, and **Scale** sets the px per stud.
- It is drawn through the comp's active camera, so orbit, dolly and zoom go around it with the faces, accessories and shadow correct from every side.

With no camera in the comp, AE's default view is used. Turned off, the effect is the flat render as before, and the Placement & Camera group applies.

Several avatars can share one 3D scene: one layer each, all on the same camera. Each is still its own 2D layer, so layer order, not depth, decides which one draws on top when they overlap.

Proof: (local test file)
obloxify\cam3d_proof.mp4`. In it, an AE camera orbits 360°; left is 3D on, right is 3D off.

## The effect

- **Avatar:** rig, the six body colours (like Roblox Body Colors), width, height and head size.
- **Clothing:** 10 shirt styles (T-Shirt, Long Sleeve, Hoodie, Open Jacket, Tank, Suit + Tie, Gi, Striped, Jersey, Checkered) and 5 pants styles, with colours and a shading amount.
  - **Shirt / Pants Template Layer:** drop a real classic clothing template (585×559) in. The torso, arm and leg faces map like Roblox's, and on R15 each part takes its slice.
- **Face:** 17 classic-style faces (Smile, Chill, Super Happy, Man, Woman, Check It, Beast Mode, Epic Grin…), Anime Eyes, **Dynamic (Animated)**, a Custom Face Layer, or Blank.
  - Expression is *Auto* (each move sets it: angry on strikes, hurt on hits, happy on dances) or forced.
  - Blink can be turned on.
  - *Mouth Opens On Hits* makes the mouth react to the music.
- **Hair & Accessories:**
  - Hair: 11 styles.
  - Hats: cap, fedora, top hat, beanie, crown, winged helm, headphones, horns, halo, headband.
  - Face: shades, glasses, mask.
  - Back: sword, cape, wings.
  - Ponytails, twin tails, long hair, cape and wings swing with lagging secondary motion (*Hair / Cape Swing %*).
- **Animation:** Move, Second Move, Switch Every, Move Speed (×beats), Start Offset, Intensity, Mirror, Facing. Timing is *On the Beat* or *Free*.
- **Placement & Camera:** Feet Position, Avatar Height %, Camera Orbit and Pitch, FOV. *Zoom Punch On Hits* is a 1-beat hit.
- **Look:**
  - Lighting: Roblox Plastic (Future-style sun, sky ambient, self shadows), Classic Flat 2008, or Toon.
  - Sun direction, Ground Shadow, Outline.
  - Background: Over This Layer, Baseplate + Sky, or Avatar Only.
  - Quality: 1×, 2× or 3× anti-aliasing.
- **Pose Sliders:** the root (X/Y/Z, lean, turn, roll) plus Swing/Twist/Out for 14 joints. Keyframe these to hand-animate, like Moon Animator. *Add to the Move* layers your keys on top of the library move; *Replace* plays mocap.
- **Music (beat source):** the shared ZT block. Use a Song Layer (auto beats) or a BPM grid. *React To* defaults to the beat grid.

### Moves (all original keyframe work, timed in beats)

- **Locomotion:** Idle, Idle (Classic R6), Walk, Run, Walk (Classic R6 stiff), Jump, Fall, Sit, Tool Hold, Climb.
- **Fight:** Fight Stance, Jab, Cross, M1 Combo (4 hits), Uppercut, Roundhouse Kick, Front Kick, Downslam, Dash, Block, Hit Reaction, Knockback + Get Up, Charge Up, Barrage.
  - Every strike's contact lands on a beat.
- **Emotes:** Dance (Default), Dance 2 (Sway), Dance 3 (Robot), Floss, Hype, Arm Swing Hop, Heel Tap Griddy, Shuffle, Head Bop, Wave, Cheer, Point, Salute, Laugh, Tilt, Shy, Stadium, Godlike, T-Pose.
- **Auto:**
  - **Fight Combo Loop** (24 beats): stance, M1 combo, uppercut, roundhouse, barrage, downslam, hit, dash.
  - **Dance Mix:** the emote changes every 8 beats.

## Command line (same engine)

```
python robloxify.py avatar  photo.png avatar.json            # or clip.mp4@3.5 for a frame
python robloxify.py dance   avatar.json song.mp3 out.mp4 --move "Dance Mix" --secs 15
python robloxify.py remake  edit.mp4 outdir --bg both --light 3 --cape auto   # backdrop: original / baseplate / both; light preset; cape: auto|on|off (on = coat / haori as a flaring cape)
python robloxify.py capture clip.mp4 capture.json              # what the panel keys
```

## Proofs (2026-11-24)

The source is the 12 s Tanjiro TikTok edit ((local test file)).

| Proof | Path |
|---|---|
| Avatar built from one frame (spiky dark hair, teal/black checkered jacket, anime eyes) doing Dance Mix to the edit's song | (local test file) |
| Edit remade, original next to the remake | (local test file) |
| Remake over the original backdrop | `...\remake\src_roblox_original.mp4` |
| Remake on the baseplate | `...\remake\src_roblox_baseplate.mp4` |
| Multi-person fight clip | (local test file) |
| Every move × R15 / R6 / exact headless mesh avatar (45 moves each) | (local test file)
obloxify\extreme\moves_r15_035.jpg`, `moves_r6_035.jpg`, `moves_exact_035.jpg`, close-ups `exact_big.jpg` |
| 8 face styles × 8 expressions | `...\extreme
aces_expr.jpg` |
| Lighting: presets in AE, 3D camera orbit follow / fixed | (local test file)
obloxifyeteste_presets.jpg`, `ae_light_cam.jpg`; CLI `...\extreme\lightcam.jpg`, `dbg.png` (rim 300% stays on the edges) |
| Round 2 (rim band, presets, shadows, highlights, hair, remake colours) | (local test file)
obloxify
3\` |
| Round 3: every hair style × 4 angles, remake 6-frame strip | (local test file)
obloxify
4\hair_all.jpg`, `remake_strip6.jpg` |
| **Showcase** (16.6 s, phone-friendly) | (local test file)
obloxify\showcase.mp4` |
| Remake with Cinematic lighting | (local test file)
obloxify
emake_v2\src_roblox_sbs.mp4`, frames `sbs_v2_pair.jpg` |
| In-AE frames and project | (local test file) (`rbx_test.aep`) |

## Honest limits

- **Pose model:** it is YOLOv8n-pose, small and fast. It misses heavily stylised or FX-covered frames and extreme close-ups. Those frames keep the original picture, and the edit stays intact.
  - For better capture on anime, put `yolo11x-pose.pt` (Ultralytics) into the panel's `bin\`. It is picked up automatically.
- **Depth from one 2D view:** depth is guessed per bone, so a limb pointing at the camera can flip front/back. Fix it with the Pose Slider keys.
- **Paint-out:** in the offline remake the hole is filled from neighbouring frames of the same shot, aligned for pans. A per-pixel median outvotes overlays and stray haori edges, and inpaint covers only what no frame shows. Large flaring silhouettes can still leave a sliver of the original at the edge.
- **Remake motion:** limbs the pose model misses in a frame hold their last measured angle instead of snapping straight. The fit is still per-bone from one 2D view, so it is close, not exact. In AE, Capture lays the avatars over the clip without painting the original out. Use your matte or roto under them.
- **Body shape:** the built-in rigs are blocky (R6/R15). Exact Rthro, dynamic-head and layered bodies come through the Studio export (*Load from Roblox* with Studio installed). Marketplace items Roblox refuses to export are rebuilt from pictures, so they are close, not 1:1. The built-in Dynamic face is a drawn animated face, not FACS.
- **Classic decals** (Woman Face, Epic Grin, Winning Smile) stay static on *Auto*, as in Roblox. A forced expression swaps their mouth and brows.
- **Studio automation** drives Studio's export menu with the mouse for about 10 s. On some avatars (seen: `builderman`) the right-click menu doesn't open in time. The layer then keeps the public look; use the manual route above.
