#!/bin/bash
# Join a separately-built x86_64 and arm64 tree into universal bundles.
#
#   ./lipo_universal.sh
#
# Only needed for a build that must run on both Intel and Apple Silicon from one
# folder. Two machines with their own copies do not need this.
#
# Expects build_mac_x86_64/ and build_mac_arm64/ to exist, and writes
# build_mac_universal/.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
X="$HERE/../build_mac_x86_64"
A="$HERE/../build_mac_arm64"
U="$HERE/../build_mac_universal"

[ -d "$X" ] || { echo "missing $X"; exit 1; }
[ -d "$A" ] || { echo "missing $A"; exit 1; }

rm -rf "$U"; mkdir -p "$U"
n=0
for b in "$X"/*.plugin; do
  NAME=$(basename "$b" .plugin)
  [ -d "$A/$NAME.plugin" ] || { echo "skip $NAME (no arm64 build)"; continue; }
  cp -R "$b" "$U/"
  lipo -create "$X/$NAME.plugin/Contents/MacOS/$NAME"                "$A/$NAME.plugin/Contents/MacOS/$NAME"        -output "$U/$NAME.plugin/Contents/MacOS/$NAME"
  codesign --force --sign - "$U/$NAME.plugin" 2>/dev/null || true
  n=$((n+1))
done
echo "universal bundles: $n  ->  $U"
[ "$n" -gt 0 ] && lipo -info "$(ls -d "$U"/*.plugin | head -1)/Contents/MacOS/$(basename "$(ls -d "$U"/*.plugin | head -1)" .plugin)"
