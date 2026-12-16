# ZT Before After

1. Put ZT Before After LAST on a layer that already has effects. Everything above it is
   the "after". The layer as it came in, with no effects, is the "before".
   There is no second layer to keep in step.

2. Compare picks the view:
     Wipe            a leaning seam; drag Split or let Auto Sweep move it
     Side by Side    both whole pictures at half size
     Top and Bottom  the same, stacked
     Flicker         cuts between the two every Sweep Time
     Difference      only what the effects changed, white on black
     Before Only     the untouched layer

3. Auto Sweep moves the wipe for you: Back and Forth keeps sweeping every
   Sweep Time, One Pass reveals the after once from the layer's first frame.
   Lean tilts the seam. Seam Line and Seam Colour style the line.

4. Labels writes BEFORE / AFTER (or SOURCE / EDIT, RAW / GRADED) in the corners.
   Label Size scales them. A label only shows while its side is wide enough.

5. Effects that make the layer bigger (Glow, shadows, bursts) are fine: the
   wipe, the halves and the labels stay on the layer's own frame.

6. Switch the effect off (or delete it) before your final render.

## Safety check

- Windows file: `ZT_BeforeAfter.aex`, SHA-256 `d7fba37d2a233446e31492441114013c5180b5db6a73a62c69890420af696ffa`
- Windows DLLs it uses: `kernel32.dll`
- Network libraries: none. Web addresses inside: none.
- Full results: [safety/audit.json](../safety/audit.json)
