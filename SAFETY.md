# Is it safe?

Yes. Here is how you can check it yourself, without trusting anyone.

## The short version

- **The plug-ins don't go online.** The Studio effects below load no networking library and have no web
  address written inside them, so they cannot send or download anything. The AI effects in [src/](src) need
  model files, which a separate script you can read ([tools/get_models](tools/get_models)) downloads once from
  the model authors' pages.
- **They don't start other programs**, change the registry, watch the keyboard or encrypt files.
  Those functions are not in them at all.
- **They write one thing:** effects that draw on the GPU save their compiled shaders in
  `%LOCALAPPDATA%\ZinkTools\shadercache` so they start faster next time. You can delete that folder at any time.
  Fire and Smoke Studio also show a normal Windows save/open box when *you* save or load a preset.
- **Free, no key.** There is no licence check, account or activation, so there is nothing that needs to phone home.
- **66 of the plug-ins are fully open source** in this repository ([src/](src)): read the code or build them
  yourself with the steps in the [README](README.md).

Some antivirus programs flag any unsigned plug-in they have never seen. That is a reputation warning about a
new file, not a detection of anything inside it.

## The Studio effects (Dec 2026)

The 14 Studio effects ([list](studios/README.md)) are free but their source is not published. For them, this
repository publishes the checks instead:

| Check | Result for all 14 |
|---|---|
| Windows DLLs used | only `kernel32`, `user32`, `gdi32`, `dwmapi` (windows and drawing), `d3d11`, `d3dcompiler_47` (GPU), `gdiplus`, `comdlg32` (save/open box) |
| Internet libraries (`ws2_32`, `wininet`, `winhttp`, `urlmon`) | none |
| Starting programs, injecting into other programs | none |
| Registry writes, keyboard hooks, encryption | none |
| Web addresses inside the file | none |
| macOS builds | only Apple's AppKit, Foundation, CoreGraphics and CoreText; no networking, no launching programs |

Per-file results: [safety/audit.json](safety/audit.json). Hashes: [safety/SHA256SUMS.txt](safety/SHA256SUMS.txt).

`LoadLibraryExW`, `GetProcAddress` and the text `mscoree.dll` appear in every plug-in. They come from Microsoft's
standard C++ runtime, which every Visual Studio program includes; the plug-ins do not use them to load anything else.

## Check it yourself

1. **Same file?** Download the ZIP from zinktools.com and compare its SHA-256 with
   [safety/SHA256SUMS.txt](safety/SHA256SUMS.txt):

   ```powershell
   Get-FileHash .\firestudio.zip -Algorithm SHA256
   ```

2. **What does it use?** Run the same audit we ran:

   ```powershell
   pip install pefile
   python safety\audit_plugin.py .\firestudio.zip
   ```

   Or with Visual Studio's own tool: `dumpbin /imports ZT_FireStudio.aex`.

3. **Second opinion:** drop the `.aex` or the ZIP into [VirusTotal](https://www.virustotal.com), which runs
   about 70 antivirus engines on it.

## The Mac installer

`Install ZT Plugins.command` in the Mac ZIP is a plain shell script you can open in any text editor before running.
It copies the `.plugin` files into After Effects' Plug-ins folder (which is why it asks for your Mac password)
and removes the macOS quarantine flag so After Effects will load them. It downloads nothing for these effects.

## Found something?

Open an issue on this repository.
