# Mac test host

A tiny command-line host that loads a built `.plugin` bundle and drives it the way After Effects does
(global set-up, controls, render) on raw frames, with After Effects closed. It was used to check the macOS
builds: every plug-in should load, list its controls and render.

Build (from the repository root, after building the plug-ins):

```bash
clang++ -std=c++17 -O2 -I"$HOME/AfterEffectsSDK/Examples/Headers" -I"$HOME/AfterEffectsSDK/Examples/Headers/SP" -I"$HOME/AfterEffectsSDK/Examples/Util" tools/mac_test_host/seq_host.cpp -o seq_host
```

Run one plug-in over frames stored as packed 8-bit ARGB (alpha, red, green, blue per pixel, frames back to back):

```bash
./seq_host build_mac_x86_64/ZT_Genga.plugin in.argb out.argb 480 270 6 0 6
```

Arguments: bundle, input file, output file, width, height, frames in the input, first frame to render, how many.
Controls can follow as `"Name=value"` (menus by number, points as `x,y`, colours as `r,g,b`).
It prints the effect version, the number of controls and the time per frame. `ZT_SEQ_SCHEMA=1` also lists every control.
