#!/bin/bash
# ZT UfoFX -- macOS build.
#
#   ./build_mac.sh <AE_SDK_PATH> [ZT_PluginName]
#
# Architecture comes from ZT_ARCH, defaulting to this machine's own:
#
#   ./build_mac.sh /path/to/SDK                    native (x86_64 on an Intel Mac)
#   ZT_ARCH=arm64 ./build_mac.sh /path/to/SDK      cross-compile for Apple Silicon
#   ZT_ARCH="arm64;x86_64" ./build_mac.sh /path/to/SDK    universal, one pass
#
# ONE ARCH AT A TIME on a low-memory machine. Cross-compiling arm64 from an
# Intel Mac needs no extra toolchain -- the SDK carries both slices and it is
# just a target flag. You cannot RUN the result there, only build it.
#
# Each arch gets its own build dir, so the two can coexist and be lipo'd later.
set -e

SDK="${1:?usage: ./build_mac.sh /path/to/AfterEffectsSDK [ZT_PluginName]}"
ONLY="${2:-}"
ARCH="${ZT_ARCH:-$(uname -m)}"
HERE="$(cd "$(dirname "$0")" && pwd)"
TAG=$(echo "$ARCH" | tr -d ';' | tr ';' '_')
BUILD="$HERE/../build_mac_$TAG"

echo "== environment =="
echo "host arch : $(uname -m)"
echo "target    : $ARCH"
echo "clang     : $(clang --version | head -1)"
echo "cmake     : $(cmake --version | head -1)"
# Rez ships with the Command Line Tools on macOS 15+ -- full Xcode is NOT required.
echo "Rez       : $(xcrun --find Rez 2>/dev/null || echo 'NOT FOUND')"
echo "build dir : $BUILD"

ARGS=(-S "$HERE" -B "$BUILD" -DAE_SDK_ROOT="$SDK" -DCMAKE_BUILD_TYPE=Release
      -DCMAKE_OSX_ARCHITECTURES="$ARCH")
[ -n "$ONLY" ] && ARGS+=(-DZT_PLUGIN="$ONLY")

cmake "${ARGS[@]}"
cmake --build "$BUILD" --config Release -j2

echo
echo "== result =="
COUNT=$(find "$BUILD" -name "*.plugin" -maxdepth 2 | wc -l | tr -d ' ')
echo "bundles built: $COUNT"

FIRST=$(find "$BUILD" -name "*.plugin" -maxdepth 2 | head -1)
if [ -n "$FIRST" ]; then
  NAME=$(basename "$FIRST" .plugin)
  echo "--- $NAME ---"
  lipo -info "$FIRST/Contents/MacOS/$NAME" || true
  nm -gU "$FIRST/Contents/MacOS/$NAME" | grep -i entry || true
  echo -n "PkgInfo: "; cat "$FIRST/Contents/PkgInfo"; echo
fi

echo
echo "Install with:  ZT_ARCH=$ARCH ./mac/install_mac.sh"
