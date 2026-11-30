#!/bin/bash
# Alpha D-NOX - installer for macOS (VST3 + Audio Unit + stand-alone app)
# Installs system-wide in /Library/Audio/Plug-Ins (seen by FL Studio, DaVinci Resolve,
# Logic, Ableton...), removes the download quarantine and re-signs ad-hoc.
DIR="$(cd "$(dirname "$0")" && pwd)"

echo ""
echo "=== Alpha D-NOX - installazione ==="
echo "Ti verra' chiesta la password del Mac (serve per scrivere in /Library)."
echo ""

install_one () {
  local SRC="$1" DEST="$2"
  if [ -d "$SRC" ]; then
    sudo mkdir -p "$DEST"
    sudo rm -rf "$DEST/$(basename "$SRC")"
    sudo cp -R "$SRC" "$DEST/"
    sudo xattr -dr com.apple.quarantine "$DEST/$(basename "$SRC")" 2>/dev/null
    sudo codesign --force --deep --sign - "$DEST/$(basename "$SRC")" >/dev/null 2>&1
    echo "  OK  $DEST/$(basename "$SRC")"
  fi
}

install_one "$DIR/Alpha D-NOX.vst3"      "/Library/Audio/Plug-Ins/VST3"
install_one "$DIR/Alpha D-NOX.component" "/Library/Audio/Plug-Ins/Components"
install_one "$DIR/Alpha D-NOX.app"       "/Applications"

# remove old per-user copies to avoid duplicates
rm -rf "$HOME/Library/Audio/Plug-Ins/VST3/Alpha D-NOX.vst3" "$HOME/Library/Audio/Plug-Ins/Components/Alpha D-NOX.component" 2>/dev/null

# refresh the Audio Unit cache
killall -9 AudioComponentRegistrar >/dev/null 2>&1

echo ""
echo "Fatto. L'app stand-alone e' in Applicazioni (Alpha D-NOX)."
echo "Riavvia la DAW:"
echo "  - FL Studio: Options > Manage plugins > Find more plugins"
echo "  - DaVinci Resolve: riavvia; trovi Alpha D-NOX in Fairlight > Effects > Audio FX"
echo ""
read -n 1 -s -r -p "Premi un tasto per chiudere..."
echo ""
