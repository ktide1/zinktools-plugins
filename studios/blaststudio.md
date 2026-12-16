# ZT Blast Studio

1. Make a solid the size of your comp (Layer > New > Solid) and apply Effect > Zink 3D > ZT Blast Studio to it.

2. Pick a look from the Preset menu, or press the Preset Browser button to
   see every look playing and apply one. (The browser opens on Windows and Mac.)

3. Move it in 3D. The X, Y and Z position and X, Y and Z rotation controls
   place the effect in depth and turn it. They keyframe like any other control,
   so you can fly it past the camera or spin it on the beat.

4. Every look is only a starting point. Its values are ordinary controls:
   change them, keyframe them, or switch to another look and keep your keyframes.

5. To lay it over other layers, set the effect's output to show the effect only
   (transparent background), then stack it where you want it in the comp.

6. Gold Arc: draw a mask on the layer with the Pen tool (mask mode None), then choose it under Gold Arc > Mask Path. Impacts burst along the curve, in order.

36 looks in all. Everything renders inside After Effects; nothing is downloaded.

## Safety check

- Windows file: `ZT_BlastStudio.aex`, SHA-256 `3cc9c1d5d328e205b9e60b2b007afd634083cf11f594b1bfd3cf8a5736dc9126`
- Windows DLLs it uses: `d3d11.dll`, `d3dcompiler_47.dll`, `dwmapi.dll`, `gdiplus.dll`, `kernel32.dll`, `user32.dll`
- Network libraries: none. Web addresses inside: none.
- Full results: [safety/audit.json](../safety/audit.json)
