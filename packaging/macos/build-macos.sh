#!/usr/bin/env bash
set -e

VERSION="1.1.0"
cmake -B build-macos -DCMAKE_BUILD_TYPE=Release
cmake --build build-macos -j"$(sysctl -n hw.ncpu)"

APP_BUNDLE="build-macos/Arkiv.app"
DMG_OUT="installer/Arkiv-${VERSION}.dmg"
PORTABLE_ZIP="installer/Arkiv-${VERSION}-macOS-Portable.zip"
mkdir -p installer

if command -v 7zz >/dev/null 2>&1; then
    mkdir -p "$APP_BUNDLE/Contents/Resources/Assets"
    cp "$(command -v 7zz)" "$APP_BUNDLE/Contents/Resources/Assets/7zz"
    chmod +x "$APP_BUNDLE/Contents/Resources/Assets/7zz"
fi

rm -f "$DMG_OUT" "$PORTABLE_ZIP"
hdiutil create -volname "Arkiv" -srcfolder "$APP_BUNDLE" -ov -format UDZO "$DMG_OUT"

# Build Portable macOS Package (.zip containing standalone Arkiv.app)
ditto -c -k --sequesterRsrc --keepParent "$APP_BUNDLE" "$PORTABLE_ZIP"

echo "macOS DMG & Portable packages created in installer/"

