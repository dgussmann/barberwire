#!/bin/bash
# Installs Barberwire for the current user and clears the macOS download quarantine.
set -eu
cd "$(dirname "$0")"
VST3_DIR="${HOME:?}/Library/Audio/Plug-Ins/VST3"; AU_DIR="${HOME:?}/Library/Audio/Plug-Ins/Components"
mkdir -p "${VST3_DIR:?}" "${AU_DIR:?}"
rm -rf "${VST3_DIR:?}/Barberwire.vst3" "${AU_DIR:?}/Barberwire.component"
cp -R Barberwire.vst3 "${VST3_DIR:?}/"; cp -R Barberwire.component "${AU_DIR:?}/"
xattr -dr com.apple.quarantine "${VST3_DIR:?}/Barberwire.vst3" "${AU_DIR:?}/Barberwire.component" 2>/dev/null || true
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo ""; echo "Installed Barberwire (VST3 + AU). Quit and reopen your DAW to rescan."
