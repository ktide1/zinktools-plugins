# ZT Physics

ZT Physics makes cutout artwork lag, overshoot and settle when the layer, its parent or Puppet moves it. Click Edit Rig on the effect to place chains and anchor points right on your artwork, with round bodies that jiggle and keep their volume.

| | |
|---|---|
| Category in AE | Effect > Zink Rig |
| Released | 2026-11-21 |
| Source | [`src/ZT_Physics.cpp`](../src/ZT_Physics.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_Physics
```

Result: `build/out/Release/ZT_Physics.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_Physics
./mac/install_mac.sh
```

## How to use


### Install - Windows

```text
ZT Physics
==========

ZT Physics makes cutout artwork lag, overshoot and settle when the layer, its parent or Puppet moves it. Click Edit Rig on the effect to place chains and anchor points right on your artwork, with round bodies that jiggle and keep their volume.


IN THIS DOWNLOAD
----------------
  INSTALL - Windows.txt    this file
  LICENSE.txt              the licence agreement
  Plug-ins\ZinkTools\      the effect
  ZT Rig Editor.zip        the Rig Editor + Physics Chains panels
  Install ZT Rig Editor.bat  installs both panels (unzip the panel zip first)
  RIG EDITOR - HOW TO USE.txt
  PHYSICS CHAINS - HOW TO USE.txt


INSTALLING
----------
1. CLOSE AFTER EFFECTS COMPLETELY. Quit the app, not just the project.

2. Open your After Effects plug-ins folder. Usually:

     C:\Program Files\Adobe\Adobe After Effects <version>\Support Files\Plug-ins

3. Drag the folder  Plug-ins\ZinkTools  from this zip into that folder.
   

4. Start After Effects. The effect appears under

     Effect > Zink Rig > ZT Physics

That is it. There is no licence key, no code to enter and nothing to activate:
the plugin works as soon as After Effects loads it, with no watermark, and it
never connects to the internet.


THE PANELS (optional)
---------------------
Unzip "ZT Rig Editor.zip" next to "Install ZT Rig Editor.bat", double-click the
.bat, restart After Effects. Then use the "Edit Rig..." button on the effect, or
Window > Extensions > ZT Rig Editor / ZT Physics Chains.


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


### Rig Editor - How To Use

```text
ZT RIG EDITOR  (comes with ZT Physics)

Set the physics up by clicking points on your artwork instead of typing numbers.

INSTALL (once)
1. Install ZT Physics first (see INSTALL - Windows.txt).
2. Unzip "ZT Rig Editor.zip" in this folder.
3. Double-click "Install ZT Rig Editor.bat".
4. Restart After Effects.

OPEN IT
Add ZT Physics to your cutout layer and click the "Edit Rig..." button at the top of
the effect. The editor opens with that layer already loaded. (It is also under
Window > Extensions > ZT Rig Editor.)

TOOLS
Chain   Click the root (the part that stays attached), then keep clicking toward the
        tip. Right-click, Enter or double-click ends it. Backspace drops the last point.
Anchor  Click to drop a hold point: that part of the layer stays still.
        Drag instead of clicking to hold a whole area.
Round   Drag a circle over anything round that should jiggle but keep its shape.
Move    Drag a point, a whole chain, or a round body's edge.
Delete  Click a point, chain or anchor to remove it (or press Del).
Test    Drag the artwork to feel the rig. Slide, Shake and Spin play a test motion.
Undo / Redo  Ctrl+Z and Ctrl+Shift+Z.   Mesh shows the deform grid.   Fit re-frames.

SETTINGS
Chains: All changes every chain; Selected changes only the chain you clicked
(material, strength, delay). Dynamics, Forces and Wave set the effect itself.

APPLY
Press Apply Rig. Move the layer or its parent and the rig reacts.
PUPPET: to make a drawn rig react to Puppet pins (Puppet above ZT Physics), set
Motion Source to "Artwork Motion" or "All". Each drawn joint then follows the artwork
under it. Draw the rig with the Puppet pins at rest; it is made for Puppet moves around
that pose (shakes, bobs, head turns), not for poses far away from where you drew it. The editor saves the rig as masks named "ZT Bone", "ZT Pin" and "ZT Round" on
the layer; keep those names and leave their mode on None if you edit them by hand.
"Remove from layer" deletes them.
```


### Physics Chains - How To Use

```text
ZT PHYSICS CHAINS  (comes with ZT Physics, installed with the ZT Rig Editor)

Make Puppet pins swing with physics: tails, hair strands, ropes, antennae, ribbons.
Open it: Window > Extensions > ZT Physics Chains.

1. PINS & BONE CHAIN
- Select your layer and use the Puppet Position Pin tool (Ctrl+P). Click pins from
  the ROOT (the end that stays attached) to the TIP. 5-10 pins is plenty.
- Select the pins (or just the layer: then all its pins are used), type a chain
  name and press "Build Bone Chain from Selected Pins".
- Root: which pin is the root. "First pin placed" = the order you clicked.
  Top/Bottom/Left/Right-most pick the root by position and order the rest by distance.
- Move, rotate or parent the layer (or animate the root pin) and the chain swings.
- Parent + Link: the chain's root follows a pin of another chain (hair on a head,
  a tassel on a tail tip). Unlink frees it.
- + Master Null: a null at the root; animate or parent it and the root follows.
  "Shy nulls" makes rig nulls shy.
- Select Roots selects every chain's root pin.
- Delay f: frames of delay added per bone. Elastic %: how much each bone follows
  the swing of the bone before it (higher = whippier).
- No pins? "Auto rig (no pins)" puts the ZT Physics effect on the layer, which finds
  the chains itself. "Chain -> ZT Physics effect" hands a pin chain to that effect as a
  ZT Bone mask (mesh deform instead of Puppet).

2. LIVE PHYSICS PREVIEW & SETTINGS
- Sliders change the chain in the comp live (turn off "Send slider changes to AE live"
  if a heavy comp gets slow, then press Apply / Update Physics).
- Inertia: how much the chain lags. Strength: spring stiffness. Damping: how fast the
  swing dies. Mass: heavier = slower. Stretch: 0 keeps the bone lengths.
  Tip Falloff: looser toward the tip. Max Bend: bend limit per bone (degrees).
  Gravity Y / Wind X: steady pull (percent of the chain length). Turbulence: random
  flutter. Physics Mix: 0 = no physics. Animate Wave: idle wave down the chain.
- Presets: Save stores your own; Live Sync Same Preset sends changes to every chain in
  the comp using the same preset.
- The settings are sliders on the layer named "ZTP <chain>: ...". You can keyframe them.

FINISH
- Bake Keyframes: keys on every frame of the work area, physics off (fast renders).
- Restore Live: baked keys removed, the pins' own keys back, physics on again.
- Remove Physics: physics off, the pins go back to where you placed them
  (the chain is kept: Restore Live turns it back on). Del removes the chain entirely.

Tips: long comps render faster after Bake. Don't rename pins after building (rebuild if you do).
```
