#!/bin/bash
# Installs Dubplay (VST3 + AU) for the current user and clears the macOS download quarantine. Quit your DAW first.
set -e
cd "$(dirname "$0")"
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"; AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3_DIR" "$AU_DIR"
# delete first: overwriting a signed plug-in in place can stop macOS from loading it
rm -rf "$VST3_DIR/Dubplay.vst3" "$AU_DIR/Dubplay.component"
cp -R "Dubplay.vst3" "$VST3_DIR/"; cp -R "Dubplay.component" "$AU_DIR/"
xattr -dr com.apple.quarantine "$VST3_DIR/Dubplay.vst3" "$AU_DIR/Dubplay.component" 2>/dev/null || true
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo ""
echo "Installed Dubplay (VST3 + AU). Reopen your DAW and rescan plug-ins."
