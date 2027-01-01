#!/usr/bin/env bash
set -e

VERSION="$(grep -m1 'project(Arkiv VERSION' CMakeLists.txt | sed -E 's/.*VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/')"
VERSION="${VERSION:-1.6.0}"

cmake -B build-macos -DCMAKE_BUILD_TYPE=Release
cmake --build build-macos -j"$(sysctl -n hw.ncpu)"

APP_BUNDLE="build-macos/Arkiv.app"
DMG_OUT="installer/Arkiv-${VERSION}.dmg"
PORTABLE_ZIP="installer/Arkiv-${VERSION}-macOS-Portable.zip"
mkdir -p installer

SEVEN_Z_BIN="$(command -v 7zz || command -v 7z || true)"
if [ -n "$SEVEN_Z_BIN" ]; then
    mkdir -p "$APP_BUNDLE/Contents/Resources/Assets"
for d in ui filetypes; do
    if [ -d "Assets/$d" ]; then
        cp -r "Assets/$d" "$APP_BUNDLE/Contents/Resources/Assets/"
    fi
done
    cp "$SEVEN_Z_BIN" "$APP_BUNDLE/Contents/Resources/Assets/7zz"
    chmod +x "$APP_BUNDLE/Contents/Resources/Assets/7zz"
fi

rm -f "$DMG_OUT" "$PORTABLE_ZIP"
hdiutil create -volname "Arkiv" -srcfolder "$APP_BUNDLE" -ov -format UDZO "$DMG_OUT"

# Build Portable macOS Package (.zip containing standalone Arkiv.app)
ditto -c -k --sequesterRsrc --keepParent "$APP_BUNDLE" "$PORTABLE_ZIP"

echo "macOS DMG & Portable packages created in installer/"


