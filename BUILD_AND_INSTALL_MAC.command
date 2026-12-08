#!/bin/bash
# ZinkTools plug-ins -- macOS build + install. Double-click in Finder.
#
#   1. builds every plugin for Intel (x86_64), then Apple Silicon (arm64)
#      -- one arch at a time, so an 8 GB Mac does not run out of memory
#   2. KEEPS GOING past plugins that fail, and lists them in ZT_BUILD_REPORT.txt
#   3. joins both arches into universal bundles, ad-hoc signs them (free)
#   4. installs to ~/Library/Application Support/Adobe/After Effects/<ver>/Plug-ins/ZTUfoFX
#      (any previous ZTUfoFX install there is moved to ~/Documents/ZT Plugin Backups)
#
# The first full build takes HOURS on an old Mac. Rerunning is incremental:
# only changed plugins rebuild, so keep this folder.
#
# Needs: Command Line Tools (xcode-select --install), CMake, the AE SDK.
cd "$(dirname "$0")"
ROOT="$(pwd)"
REPORT="$ROOT/ZT_BUILD_REPORT.txt"
pause() { read -n1 -p "Press any key to close."; echo; }

echo "== ZT Suite for macOS =="

# --- tools ------------------------------------------------------------------
if ! xcrun --find clang >/dev/null 2>&1; then
  echo "Command Line Tools are missing. Installing - rerun this when it finishes."
  xcode-select --install || true; pause; exit 1
fi
for c in /Applications/CMake.app/Contents/bin /opt/homebrew/bin /usr/local/bin; do
  command -v cmake >/dev/null 2>&1 || { [ -x "$c/cmake" ] && export PATH="$c:$PATH"; }
done
if ! command -v cmake >/dev/null 2>&1; then
  echo "CMake not found. Get the .dmg from https://cmake.org/download/ ,"
  echo "drag CMake.app to Applications, then rerun this."; pause; exit 1
fi

# --- AE SDK -----------------------------------------------------------------
SDK="${1:-}"
[ -z "$SDK" ] && [ -f "$ROOT/.sdk_path" ] && SDK="$(cat "$ROOT/.sdk_path")"
if [ -z "$SDK" ] || [ ! -f "$SDK/Examples/Headers/AE_Effect.h" ]; then
  SDK=""
  for c in "$HOME/AfterEffectsSDK" "$HOME/Developer/AfterEffectsSDK" "$HOME/Desktop/AfterEffectsSDK" \
           "$HOME/Downloads/AfterEffectsSDK" "$ROOT/../AfterEffectsSDK" "$ROOT/AfterEffectsSDK"; do
    [ -f "$c/Examples/Headers/AE_Effect.h" ] && SDK="$c" && break
  done
fi
if [ -z "$SDK" ]; then
  echo "Where is the After Effects SDK? (the folder that contains 'Examples')"
  echo "Drag the folder into this window, then press Return."
  read -r SDK; SDK="${SDK%/}"; SDK="${SDK%\ }"; SDK="${SDK//\\ / }"; SDK="${SDK//\'/}"
fi
[ -f "$SDK/Examples/Headers/AE_Effect.h" ] || { echo "Not an AE SDK: $SDK"; pause; exit 1; }
echo "$SDK" > "$ROOT/.sdk_path"
echo "SDK : $SDK"

# --- memory-aware parallelism ----------------------------------------------
MEM_GB=$(( $(sysctl -n hw.memsize) / 1073741824 ))
CPUS=$(sysctl -n hw.ncpu)
JOBS=$(( MEM_GB / 3 )); [ "$JOBS" -lt 1 ] && JOBS=1; [ "$JOBS" -gt "$CPUS" ] && JOBS=$CPUS
echo "Mac : $(sysctl -n machdep.cpu.brand_string 2>/dev/null), ${MEM_GB} GB, building $JOBS at a time"
echo

: > "$REPORT"
echo "ZT macOS build report  $(date)" >> "$REPORT"
echo "macOS $(sw_vers -productVersion)  $(uname -m)  ${MEM_GB} GB  clang: $(clang --version | head -1)" >> "$REPORT"

# --- build -----------------------------------------------------------------
for ARCH in x86_64 arm64; do
  B="$ROOT/build_mac_$ARCH"
  LOG="$ROOT/build_$ARCH.log"
  echo "== building $ARCH  (log: build_$ARCH.log) =="
  cmake -S "$ROOT/mac" -B "$B" -DAE_SDK_ROOT="$SDK" -DZT_SRC_DIR="$ROOT/src" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$ARCH" > "$LOG" 2>&1 \
    || { echo "CMake configure failed - see $LOG"; tail -20 "$LOG"; cp "$LOG" "$ROOT/CONFIGURE_FAILED.log"; pause; exit 1; }
  # -k: keep going past failing plugins
  cmake --build "$B" --config Release -j"$JOBS" -- -k >> "$LOG" 2>&1
  OK=$(find "$B" -maxdepth 1 -name "*.plugin" | wc -l | tr -d ' ')
  echo "   $OK bundles built for $ARCH"
  echo "" >> "$REPORT"; echo "[$ARCH] built: $OK" >> "$REPORT"
done

# --- failures (first error per plugin) -------------------------------------
echo "" >> "$REPORT"; echo "== FAILED PLUGINS (first error each) ==" >> "$REPORT"
grep -hE "^/.*\.(cpp|h|inl|inc):[0-9]+:[0-9]+: error:" "$ROOT"/build_*.log 2>/dev/null \
  | sed -E "s|$ROOT/||" | awk -F: '!seen[$1]++' | head -200 >> "$REPORT"
grep -hE "make\[2\]: \*\*\* \[.*\] Error" "$ROOT"/build_*.log 2>/dev/null \
  | sed -E 's/.*CMakeFiles\/([^/]+)\.dir.*/\1/' | sort -u > "$ROOT/.failed"
echo "" >> "$REPORT"; echo "failed targets: $(wc -l < "$ROOT/.failed" | tr -d ' ')" >> "$REPORT"
cat "$ROOT/.failed" >> "$REPORT"

# --- universal + sign --------------------------------------------------------
U="$ROOT/build_mac_universal"; rm -rf "$U"; mkdir -p "$U"; N=0
for b in "$ROOT"/build_mac_x86_64/*.plugin; do
  [ -d "$b" ] || continue
  NAME=$(basename "$b" .plugin)
  [ -d "$ROOT/build_mac_arm64/$NAME.plugin" ] || continue
  cp -R "$b" "$U/"
  lipo -create "$b/Contents/MacOS/$NAME" "$ROOT/build_mac_arm64/$NAME.plugin/Contents/MacOS/$NAME" \
       -output "$U/$NAME.plugin/Contents/MacOS/$NAME" && \
  codesign --force --sign - "$U/$NAME.plugin" >/dev/null 2>&1 && N=$((N+1))
done
echo; echo "universal + signed: $N"
echo "" >> "$REPORT"; echo "universal + signed: $N" >> "$REPORT"
[ "$N" -gt 0 ] || { echo "Nothing to install. Open an issue at https://github.com/ktide1/zinktools-plugins/issues with ZT_BUILD_REPORT.txt attached."; open -R "$REPORT"; pause; exit 1; }

# --- install -----------------------------------------------------------------
VER=$(ls "$HOME/Library/Application Support/Adobe/After Effects" 2>/dev/null | sort -V | tail -1)
if [ -z "$VER" ]; then
  echo "No After Effects version folder found - open AE once, then rerun."
  echo "(Built bundles are in build_mac_universal/ either way.)"; pause; exit 1
fi
DEST="$HOME/Library/Application Support/Adobe/After Effects/$VER/Plug-ins/ZTUfoFX"
if [ -d "$DEST" ]; then
  BK="$HOME/Documents/ZT Plugin Backups/ZTUfoFX-$(date +%Y-%m-%d_%H%M%S)"
  mkdir -p "$(dirname "$BK")"; mv "$DEST" "$BK"; echo "previous install moved to: $BK"
fi
mkdir -p "$DEST"
cp -R "$U"/*.plugin "$DEST/"
xattr -dr com.apple.quarantine "$DEST" 2>/dev/null || true
echo "installed $N plugins -> $DEST" | tee -a "$REPORT"

echo
echo "Done. Restart After Effects."
[ -s "$ROOT/.failed" ] && echo "Some plug-ins failed. Open an issue at https://github.com/ktide1/zinktools-plugins/issues with ZT_BUILD_REPORT.txt attached."
open -R "$REPORT"
pause
