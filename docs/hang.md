# ZT Hang

ZT Hang strings a straight drawing between two pins so it sags, swings and settles: chains, ropes, necklaces, power lines and strings of flags. It reacts to layer motion or keyframed pins, with slack, wind, stiffness and a Hang Straight Down control for flags and pendants.

| | |
|---|---|
| Category in AE | Effect > Zink Rig |
| Released | 2026-11-26 |
| Source | [`src/ZT_Hang.cpp`](../src/ZT_Hang.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_Hang
```

Result: `build/out/Release/ZT_Hang.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_Hang
./mac/install_mac.sh
```

## How to use


### How To Use

```text
ZT HANG (ZINK ZT HANG)
----------------------

A drawing strung between two pins: a chain, rope, necklace, power line, string
of flags, banner. Draw it out straight; the effect hangs it.


USE IT IN 3 STEPS
-----------------

1. Apply it to a layer whose drawing runs straight across (or straight down).
2. Set Slack. It sags at once.
3. Animate the layer, or untick Pins On The Drawing's Ends and keyframe
   Pin A / Pin B. It swings and settles.


CONTROLS
--------

  Slack                        Extra length over the straight drawing. 0 with the pins on the ends leaves the drawing unchanged.
  Pins On The Drawing's Ends   On: the pins sit on the two ends of the artwork. Off: use Pin A and Pin B.
  Pin A / Pin B                The two held ends. Bring them together for a deep loop.
  Hang Straight Down           0: the art stays square to the rope (chain links). 100: whatever sits off the line drops plumb (flags, pendants).
  Gravity, Drag, Stiffness     Weight, how fast the swing dies, and resistance to folding.
  Swing With Layer Motion      The rope reacts to the layer's own movement.
  Wind / Wind Speed            Gusts. The sag lifts and drops as the line swings toward and away from the camera.
  Drawing Runs                 Auto, Across, or Up And Down.
  Extra Room                   Adds space around the layer if the rope gets cut off.


WHAT IT DOES NOT DO
-------------------

- The rope does not collide with anything, including itself.
- The whole layer is treated as one rope. Two ropes need two layers.
- Tight bends fold the artwork on the inside of the bend.
- 8-bpc.
```


### Install - Windows

```text
ZT Hang
=======

ZT Hang strings a straight drawing between two pins so it sags, swings and settles: chains, ropes, necklaces, power lines and strings of flags. It reacts to layer motion or keyframed pins, with slack, wind, stiffness and a Hang Straight Down control for flags and pendants.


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

     Effect > Zink Rig > ZT Hang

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
