# ZT Infinite Frame

Extend the edges of a shot before adding camera shake, rotation or a zoom-out. Adjust the padding on each side in After Effects, or let the Smart Overscan panel measure your move and recover missing borders from nearby frames. A confidence view shows where the extension used recovered footage or inferred detail.

| | |
|---|---|
| Category in AE | Effect > Zink Studio |
| Released | 2026-11-27 |
| Source | [`src/ZT_InfiniteFrame.cpp`](../src/ZT_InfiniteFrame.cpp) |
| Platforms | Windows; macOS (built and render-tested on macOS 26, not yet run inside After Effects on a Mac) |

## Build only this plug-in

Windows (Developer PowerShell for VS 2022, from the repo folder):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DAE_SDK_ROOT=C:/AfterEffectsSDK
cmake --build build --config Release --target ZT_InfiniteFrame
```

Result: `build/out/Release/ZT_InfiniteFrame.aex`

macOS (Terminal, from the repo folder):

```bash
./mac/build_mac.sh ~/AfterEffectsSDK ZT_InfiniteFrame
./mac/install_mac.sh
```

## How it works (developer notes)

ZT Infinite Frame prepares extra footage around a layer before a shake, rotation, zoom-out or camera move. Four padding values enlarge the layer’s render bounds. The artwork stays at native sampling. On padded sides the effect reconstructs across a narrow strip inside the source. Upstream pixels already available beyond the nominal edge take priority.

## Install and prepare a shot

1. With After Effects closed, copy `Plug-ins/ZT_InfiniteFrame.aex` into the application’s Plug-ins directory. Copy the contents of `Scripts/ScriptUI Panels` into the application's corresponding Scripts/ScriptUI Panels directory. Keep the worker directory alongside the panel. Restart After Effects.
2. Apply **Zink Studio → ZT Infinite Frame** to the footage or precomp. Place it before any Transform or shake effect. Set the composition work area to the shot and select its layer.
3. Open **Window → ZT Infinite Frame** and choose **Analyze shake over work area**. Adjust the four padding sliders directly for a shake produced inside another effect. A 1920 × 1080 shot with 10% on each horizontal side and 15% on each vertical side prepares 2304 × 1404 pixels.
4. For a fast preview, scrub with **Hybrid Auto**. For a finishing pass, select the bake engine in the panel and choose **Bake extension**. After the panel captures the upstream layer, a separate worker prepares the shot and attaches the expanded footage. Inspect **Confidence** before approving the composite.

## Choose the reconstruction

| Engine | What it uses |
|---|---|
| Hybrid Auto | In the effect, upstream pixels, aligned artist footage, immediate neighbors and edge geometry. In a bake, longer-range recovery and optional local video synthesis fill unresolved areas. |
| Smart Edge | Measured boundary slopes and gradual colour changes for backgrounds. Complex textures warrant a bake. |
| Temporal Recovery | In a bake, tracked features and projective alignment followed by bidirectional flow, occlusion checks and multi-frame fusion. |
| Anime Extend | Directed contours and boundary colours. Thin dark troughs carry more directional evidence than a broad colour boundary. |
| Reference Extend | Artist artwork on the prepared canvas. Place original pixel (0, 0) at (left padding, top padding) in that artwork. Transparent guide pixels allow fallback. |
| AI Extend | A local Wan VACE joint video bake conditioned on the original frames and any supplied reference. Useful when the neighboring footage contains little additional coverage. |
| Hybrid Ultra | Searches up to 24 registered donors, fuses reliable real pixels, then applies joint video diffusion only to remaining gaps. Hybrid Auto uses a smaller donor set and the configured model fallback. |

**View → Pixel Source** displays original/upstream pixels in green, an artist reference in blue, recovered pixels in purple and inferred areas in orange. **Confidence** grades the added area. Green indicates source or strong correspondence. Lower confidence identifies extrapolation and video synthesis that need an artist’s eye. These values are heuristic.

**Character guide** uses a local anime foreground model to reject donor pixels where the foreground classification disagrees. **Depth %** penalizes inconsistent relative depth. A white **Protection mask** keeps temporal and AI changes out of a region. **Source Seam Overlap (px)** defaults to 12 source pixels on each padded side. The outer half of that strip is reconstructed and the inner half blends back into the source. All pixels farther inside are preserved. Increase the overlap for a thicker embedded border. Set it to zero to retain every source pixel. Use an artist canvas for specific anatomy, lettering or offscreen architecture that must match a design.

## Camera analysis and timing

Hybrid Auto combines methods within each frame. Reliable donor footage and artist references take priority. For the remaining border, the worker follows measured straight edges and uses the local colour and fine texture of the surface. When video diffusion is enabled, it compares each proposed region with the observed seam, the geometric reconstruction and registered neighboring footage. Rejected pixels keep the fallback reconstruction. The bake manifest records how many pixels were synthesized and rejected on each exposure.

For anime, **Character → Auto** uses the cached foreground model when the video synthesis and cel options are active. **On** explicitly requests the model. It can reject detached or unsupported silhouettes. Exact offscreen anatomy still requires visible donor footage or artist reference.

The panel projects all four comp corners back onto the layer at frame times, between frames and over the shutter interval. In 3D it uses the active camera and intersects the layer plane. The panel honours the evaluated transform, including parenting, position, rotation, anchor, scale and expressions. Increase **Samples / frame** and **Safety px** for fast or discontinuous expression motion. A sampled range can miss an extremum between samples. Internal offsets in third-party effects require manual padding. Precompose layers with track mattes or composition-dependent expressions before capturing a bake if their appearance depends on other visible layers.

The live effect estimates translation between immediate neighbors. The temporal worker estimates projective camera motion, checks forward and backward flow, and fuses agreeing samples within the selected search radius. Failed shot registration splits the cache at that point. Repeated source images reuse the same baked drawing. A flash or rapid style change can start a separate reconstruction segment.

## Local bake setup

The native effect works on its own. The panel starts `python.exe` from PATH. The tested worker environment used 64-bit Python 3.10 on Windows. The base bake uses OpenCV, NumPy and Pillow. From **ZT Infinite Frame Tools** run:

```powershell
python -m pip install -r requirements-base.txt
```

For video synthesis, neural flow or depth, install CUDA-enabled PyTorch and torchvision compatible with the GPU first. The tested pair was torch 2.5.1+cu121 and torchvision 0.20.1+cu121. Then run:

```powershell
python -m pip install -r requirements-models.txt
python prepare_models.py --raft --vace --depth --character
```

Select only the model flags you need. Model preparation downloads into the local Torch and Hugging Face caches. Generation uses those cached files offline. The video model download is about 19 GB. **VRAM GB** limits the PyTorch allocation for video inference. Low-memory mode streams weights between RAM and GPU. RAFT and video diffusion use CUDA on a supported device. Live geometric rendering and the DIS optical-flow path use the CPU.

The bake sequence and confidence maps are SDR PNG files. Native source, reference and live processing support 8-, 16- and 32-bpc. For HDR finishes, use a colour-matched high-depth reference or supply externally managed extended footage through **Reference or Baked Canvas**.

## Cache, review and reopening

Bakes live beside the saved project under **ZT Infinite Frame/Cache**. Unsaved projects use Documents. Model processing occurs while the bake runs. After attachment the project reads the saved sequence, so it can scrub, reopen and render without running inference again. Copy these sequences with the project when moving it. Source snapshots and job requests are under **Jobs**. A SHA-256 cache key covers source content, references, masks, worker version and settings. Per-file checksums validate a reused bake.

**Attach finished bake** reconnects a cache folder containing `manifest.json`. **Clear unused bake** removes the chosen generated entry after checking whether the current project references it. Other projects can share files, so check their dependencies before removing an entry. The worker also accepts a job JSON from the command line using `python bake.py job.json`.

## Verification and limits

Build 6 reconstructs through the original perimeter in live rendering, temporal recovery and local AI bakes. Adjacent lines and broad colour shapes retain their order as they extend. Re-bake old sequences to use the updated reconstruction throughout. When the panel attaches a new sequence it reads the overlap recorded in the bake. The default overlap removed all four sides of a four-pixel black and transparent test frame in the native effect and in the bake. The measurements below describe earlier builds and the zero-overlap preservation path.

The x64 binary was loaded in a native SDK harness and a private After Effects Beta installation. The harness tested expanded and tiled SmartFX output, concurrent-safe per-frame state, padded row storage, negative upstream origins, reference alignment, half-resolution bounds and byte-exact preservation of original pixels including HDR values and hidden RGB. The real AE test compared the source with the effect on and off at all three project bit depths.

The AE panel measured a shake with position wiggle, animated scale, rotation and shutter sampling. It requested 115, 112, 128 and 111 pixels on the left, right, top and bottom. Four independently sampled AE renders filled the whole composition. A second test used an angled 3D layer and an animated camera and also filled the corners. The panel captured three upstream source frames pixel-for-pixel, launched the separate worker, and attached a lossless extension and confidence sequence. A saved project reopened with an identical baked frame. The AE render queue rendered five matching frames with Multi-Frame Rendering off and on.

The withheld-artwork test pans a 288 × 152 crop across a larger finished anime frame. On the middle exposure, the temporal bake recovered 59.3% of the missing border. The mean RGB error there was 0.24 on a 0–255 scale. The remaining 40.7% stayed marked as uncertain. The confidence map, original hold test, hard cut, cache reuse and saved-project reopening were checked separately. A local VACE bake processed a moving anime shot with a held exposure. Drawing holds and all source pixels survived the bake unchanged.

In a 360-frame shake test across anime and live action, the temporal hybrid filled every exposed corner and preserved all 120 held-frame pairs exactly. Across 355 evaluated transitions the additional border change relative to the withheld footage averaged 5.56 on a 0–255 scale. The worst transition reached 62.35. This long test used temporal and geometric reconstruction. A separate seven-exposure test exercised local video diffusion. The straight-line overlap score on the withheld test drawing improved from 0.17 to 0.75 in the bake and from 0.65 to 0.72 in live preview.

The comparison sheet includes the withheld image, native extension, real temporal recovery and video synthesis. Some inferred lines still turn incorrectly at corners. Small bright objects at the grass boundary can leave a streak, and video diffusion can invent trim or anatomy. Wider reference footage or an artist plate gives the most reliable result for those areas.

The video backend uses the joint masked-video interface from Wan VACE. Disney’s Unboxed is a research reference for combining geometric recovery with video synthesis. This implementation uses projective registration and dense flow for correspondence. [Wan VACE](https://github.com/ali-vilab/VACE) · [Unboxed](https://studios.disneyresearch.com/2025/05/23/unboxed-geometrically-and-temporally-consistent-video-outpainting/)
