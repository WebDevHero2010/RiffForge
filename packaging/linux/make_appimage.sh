#!/usr/bin/env bash
# Builds RiffForge-<version>-x86_64.AppImage from a compiled RiffForge binary (used by CI).
# Usage: packaging/linux/make_appimage.sh <path/to/RiffForge> <version> [output-dir]
set -euo pipefail
BIN="$1"; VERSION="$2"; OUT_DIR="${3:-$PWD}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

TOOL="$WORK/linuxdeploy-x86_64.AppImage"
curl -fsSL -o "$TOOL" https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
chmod +x "$TOOL"

APPDIR="$WORK/AppDir"
install -Dm755 "$BIN" "$APPDIR/usr/bin/RiffForge"
install -Dm644 "$HERE/riffforge.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/riffforge.png"
install -Dm644 "$HERE/riffforge.desktop" "$APPDIR/usr/share/applications/riffforge.desktop"

OUTPUT_NAME="RiffForge-${VERSION}-x86_64.AppImage"
# APPIMAGE_EXTRACT_AND_RUN lets linuxdeploy run where FUSE isn't available (CI runners, containers).
( cd "$WORK" && APPIMAGE_EXTRACT_AND_RUN=1 LDAI_OUTPUT="$OUTPUT_NAME" OUTPUT="$OUTPUT_NAME" "$TOOL" \
      --appdir "$APPDIR" \
      --executable "$APPDIR/usr/bin/RiffForge" \
      --desktop-file "$APPDIR/usr/share/applications/riffforge.desktop" \
      --icon-file "$APPDIR/usr/share/icons/hicolor/256x256/apps/riffforge.png" \
      --output appimage )
mkdir -p "$OUT_DIR"
mv "$WORK/$OUTPUT_NAME" "$OUT_DIR/"
echo "Created $OUT_DIR/$OUTPUT_NAME"
