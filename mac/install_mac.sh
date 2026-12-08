#!/bin/bash
# Install built .plugin bundles for After Effects.
#
#   ./install_mac.sh [AE_version]
#   ZT_ARCH=arm64 ./install_mac.sh          pick a specific arch's build dir
#                                           (default: universal if built, else this Mac's arch)
#
# ONE DESTINATION, AND THE OLD INSTALL IS REMOVED FIRST.
#
# An earlier version of this script copied every bundle into BOTH the user
# plug-ins folder and the application Effects folder. After Effects scans both,
# so that presented 752 bundles implementing 376 duplicate effects -- doubling
# the startup scan and giving AE two modules claiming the same match name. It
# also never deleted anything, so a retired plugin stayed forever and an update
# left AE loading the union of every release ever installed.
#
# The user folder is the destination because it needs no sudo and is confirmed
# working (ZT Duotone loaded from it on 2026-08-12). Anything this script finds
# in the application folder from a previous run is removed.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
# Universal bundles (made by lipo_universal.sh) are preferred when present and
# no arch is asked for: they run on Intel and Apple Silicon alike.
if [ -z "${ZT_ARCH:-}" ] && ls "$HERE/../build_mac_universal/"*.plugin >/dev/null 2>&1; then
  ARCH=universal; BUILD="$HERE/../build_mac_universal"
else
  ARCH="${ZT_ARCH:-$(uname -m)}"
  TAG=$(echo "$ARCH" | tr -d ';' | tr ';' '_')
  BUILD="$HERE/../build_mac_$TAG"
  [ -d "$BUILD" ] || BUILD="$HERE/../build_mac"
fi

VER="${1:-}"
if [ -z "$VER" ]; then
  VER=$(ls "$HOME/Library/Application Support/Adobe/After Effects" 2>/dev/null | sort -V | tail -1)
fi
[ -n "$VER" ] || { echo "Could not detect the AE version. Pass it: ./install_mac.sh 26.3"; exit 1; }

COUNT=$(find "$BUILD" -name "*.plugin" -maxdepth 2 | wc -l | tr -d ' ')
[ "$COUNT" -gt 0 ] || { echo "No .plugin bundles in $BUILD - build first."; exit 1; }

DEST="$HOME/Library/Application Support/Adobe/After Effects/$VER/Plug-ins/ZTUfoFX"

# --- remove the previous install (backed up outside the scanned tree) -------
if [ -d "$DEST" ]; then
  BACKUP="$HOME/Documents/ZT Plugin Backups/ZTUfoFX-$(date +%Y-%m-%d_%H%M%S)"
  echo "Removing previous install -> $BACKUP"
  mkdir -p "$(dirname "$BACKUP")"
  mv "$DEST" "$BACKUP"
fi

# --- sweep any copy a previous version of this script left in the app folder -
APPDIR=$(ls -d "/Applications/Adobe After Effects "*/Plug-ins/Effects/ZTUfoFX 2>/dev/null | head -1)
if [ -n "$APPDIR" ] && [ -d "$APPDIR" ]; then
  echo "Found a duplicate install in the application folder:"
  echo "  $APPDIR"
  echo "AE scans both locations, so leaving it there loads every effect twice."
  if sudo rm -rf "$APPDIR" 2>/dev/null; then
    echo "  removed."
  else
    echo "  COULD NOT REMOVE (needs sudo). Delete it by hand, or AE will load duplicates:"
    echo "    sudo rm -rf \"$APPDIR\""
  fi
fi

echo "Installing $COUNT bundles ($ARCH) -> $DEST"
mkdir -p "$DEST"
find "$BUILD" -name "*.plugin" -maxdepth 2 -exec cp -R {} "$DEST/" \;

# Quarantine must go or Gatekeeper blocks every bundle during AE's scan.
xattr -dr com.apple.quarantine "$DEST" 2>/dev/null || true

# Ad-hoc signature. Enough for THIS machine only -- a bundle downloaded from the
# internet needs a real Developer ID signature and notarisation, which ad-hoc
# signing does not provide.
for p in "$DEST"/*.plugin; do codesign --force --sign - "$p" 2>/dev/null || true; done

echo "installed: $COUNT plugins"
echo "Restart After Effects."
