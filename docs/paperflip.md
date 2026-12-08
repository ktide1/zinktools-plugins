# ZT Paper Flip

Turns a character into a paper cut-out and flips, folds or pops it into a second pose like a hand-moved stop-motion card: torn white border, paper grain, a cast shadow that lifts with the card. Card flip, book page, fold, accordion fan, pop-up and shaky spin styles.

| | |
|---|---|
| Category in AE | Effect > Zink Anime FX |
| Released | 2026-11-22 |
| Source | [`src/ZT_PaperFlip.cpp`](../src/ZT_PaperFlip.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_PaperFlip
```

Result: `build/out/Release/ZT_PaperFlip.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_PaperFlip
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT PAPER FLIP - HOW TO USE
==========================

What it does
------------
Turns your character into a paper cut-out (torn white border, paper grain, a soft
cast shadow) and flips, folds or pops it into a second pose, timed like hand-moved
stop-motion: held on 2s, a little wobble each held frame, overshoot and settle.

Quick start
-----------
1. Put pose A (a character with transparency) in your comp and apply
   Effect > Zink Anime FX > ZT Paper Flip.
2. Put pose B in the comp too, turn its eye off, and pick it in "Pose B".
   With no Pose B, the effect flips to a mirrored copy of pose A.
3. Set "Start (s)" to when the move should begin. Pick a Preset. Done.

Tip: Pose B is read as its source pixels. To move, scale or mirror it, precompose
it first and pick the precomp.

Presets
-------
Card Flip        the card turns in perspective and shows B on its back
Book Page        A turns away like a page; B is underneath
Fold Swap        the card folds in half, swaps, and unfolds as B
Accordion        the card folds into a 4-strip fan and opens as B
Pop-Up Book      A tips into the page and B springs up out of it
Shaky Stop-Motion  a 540 degree spin on 3s with strong hand wobble

Main controls
-------------
Style / Hinge         override the preset's move and which edge it turns on
Play                  Auto (uses Start and Duration), Progress % (keyframe it
                      yourself), Loop A-B-A (plays back and forth)
Duration (frames @24) length of the move; timing is the same at any frame rate
Held On               1s, 2s or 3s - how long each drawing holds
Fold and Motion       strips, perspective, ease, overshoot, hand wobble, seed
Paper Cut-out         border width and roughness, border colour, grain, back colour
Cast Shadow           distance, direction, softness, opacity
Output                extra room around the layer if the shadow or card gets cut off

Recipes
-------
- Snappy reaction: Card Flip, Duration 12, Held On 2s.
- Storybook scene change: Book Page on a full-frame layer, Duration 36.
- Craft-video feel: Shaky Stop-Motion, Paper Grain 70, Border Width 22.
```


### Install - Windows

```text
ZT Paper Flip
=============

Turns a character into a paper cut-out and flips, folds or pops it into a second pose like a hand-moved stop-motion card: torn white border, paper grain, a cast shadow that lifts with the card. Card flip, book page, fold, accordion fan, pop-up and shaky spin styles.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  HOW TO USE.txt           every parameter, plus recipes
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.
   

4. Start After Effects. The effect appears under

     Effect > Zink Anime FX > ZT Paper Flip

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
