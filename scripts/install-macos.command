#!/bin/bash
# Alpha D-NOX - installer for macOS (VST3)
# Copies the plugin to ~/Library/Audio/Plug-Ins/VST3 and removes the download quarantine.
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
SRC="$DIR/Alpha D-NOX.vst3"
DEST="$HOME/Library/Audio/Plug-Ins/VST3"

if [ ! -d "$SRC" ]; then
  echo "Non trovo 'Alpha D-NOX.vst3' accanto a questo script."
  exit 1
fi

mkdir -p "$DEST"
rm -rf "$DEST/Alpha D-NOX.vst3"
cp -R "$SRC" "$DEST/"
xattr -dr com.apple.quarantine "$DEST/Alpha D-NOX.vst3" 2>/dev/null || true
codesign --force --deep --sign - "$DEST/Alpha D-NOX.vst3" >/dev/null 2>&1 || true

echo ""
echo "Alpha D-NOX installato in: $DEST"
echo "Apri FL Studio > Options > Manage plugins > Find more plugins."
echo ""
