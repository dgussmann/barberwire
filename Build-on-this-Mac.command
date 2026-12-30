#!/bin/bash
# Compiles Barberwire on this Mac and installs it for the current user.
set -eu
cd "$(dirname "$0")"
if ! xcode-select -p >/dev/null 2>&1; then
    echo "Apple's command line tools are needed. Accept the install window that opens, then run this again."
    xcode-select --install || true
    exit 1
fi
CMAKE="$(command -v cmake || true)"
if [ -z "$CMAKE" ]; then
    echo "Getting CMake (kept inside this folder)..."
    python3 -m venv build-tools
    ./build-tools/bin/pip install -q cmake
    CMAKE="$PWD/build-tools/bin/cmake"
fi
"$CMAKE" -B build -DCMAKE_BUILD_TYPE=Release
"$CMAKE" --build build --config Release -j 6
OUT="$PWD/dist/Barberwire"
mkdir -p "$OUT"
cp -R build/Barberwire_artefacts/Release/VST3/Barberwire.vst3 build/Barberwire_artefacts/Release/AU/Barberwire.component "$OUT/"
codesign --force --deep --sign - "$OUT/Barberwire.vst3"
codesign --force --deep --sign - "$OUT/Barberwire.component"
cp packaging/Install.command "$OUT/"
"$OUT/Install.command"
