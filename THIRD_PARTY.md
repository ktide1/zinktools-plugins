# Third-party notices

Not included in this repository (download them yourself; see the README):

- **Adobe After Effects C++ SDK** - Adobe's licence. Needed to build; not redistributable.
- **ONNX Runtime (DirectML build)** - Microsoft, MIT. Used by the AI plug-ins at run time.
- **DirectML** - Microsoft, its own licence.
- **AI models** - each keeps its own licence. Full list with sources, revisions and SHA-256: [models/ZT-AI-NOTICE.txt](models/ZT-AI-NOTICE.txt),
  licence texts beside it in `models/`. `tools/get_models` downloads them; models whose licence does not allow
  re-hosting (for example the DeepGHS eye detector, OpenRAIL) come straight from the author's page.
- **ZT Auto Masker engine dependencies** - See-through (Apache-2.0 code, CreativeML OpenRAIL++-M weights), PyTorch,
  diffusers, transformers: see [tools/automasker/THIRD-PARTY.txt](tools/automasker/THIRD-PARTY.txt).

Included:

- `src/ZTFX_MepCineSubs.h` contains glyph outlines generated from **Bodoni Moda** (Copyright 2020 The Bodoni Moda
  Project Authors, https://github.com/indestructible-type/Bodoni), SIL Open Font License 1.1 (https://scripts.sil.org/OFL).
- `models/face_transfer/` holds the LivePortrait notice and licence for ZT Face Transfer's portrait models (MIT).
