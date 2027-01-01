#!/usr/bin/env bash
set -e

APP_NAME="arkiv"
VERSION="$(grep -m1 'project(Arkiv VERSION' CMakeLists.txt | sed -E 's/.*VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/')"
VERSION="${VERSION:-1.6.1}"
ARCH="$(dpkg --print-architecture 2>/dev/null || echo amd64)"
PKG_DIR="installer/${APP_NAME}_${VERSION}_${ARCH}"
PORTABLE_DIR="installer/Arkiv-${VERSION}-Linux-${ARCH}-Portable"

cmake -B build-linux -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build-linux -j"$(nproc)"

rm -rf "$PKG_DIR"
DESTDIR="$(pwd)/$PKG_DIR" cmake --install build-linux

mkdir -p "$PKG_DIR/usr/share/arkiv/Assets"
for d in ui filetypes png; do
    if [ -d "Assets/$d" ]; then
        cp -r "Assets/$d" "$PKG_DIR/usr/share/arkiv/Assets/"
    fi
done
if [ -d "Assets/linux/hicolor" ]; then
    mkdir -p "$PKG_DIR/usr/share/icons"
    cp -r Assets/linux/hicolor "$PKG_DIR/usr/share/icons/"
fi

mkdir -p "$PKG_DIR/DEBIAN"
cat > "$PKG_DIR/DEBIAN/control" <<EOF
Package: $APP_NAME
Version: $VERSION
Section: utils
Priority: optional
Architecture: $ARCH
Depends: libwxgtk3.2-1t64 | libwxgtk3.2-1, 7zip | p7zip-full
Maintainer: MO-AF Al-Ammari <support@arkivstudio.com>
Description: Modern cross-platform archive manager
 Fast, lightweight archive manager supporting 7Z, ZIP, RAR, TAR, WIM, ISO and more.
EOF

mkdir -p installer
dpkg-deb --build "$PKG_DIR" "installer/${APP_NAME}_${VERSION}_${ARCH}.deb"

# Build Portable Linux Package
rm -rf "$PORTABLE_DIR"
mkdir -p "$PORTABLE_DIR/Assets"
cp build-linux/Arkiv "$PORTABLE_DIR/Arkiv"
chmod +x "$PORTABLE_DIR/Arkiv"
for d in ui filetypes png; do
    if [ -d "Assets/$d" ]; then
        cp -r "Assets/$d" "$PORTABLE_DIR/Assets/"
    fi
done
cat > "$PORTABLE_DIR/Arkiv.sh" <<'EOF'
#!/usr/bin/env bash
DIR="$(cd "$(dirname "${BASH_SOURCE}")" && pwd)"
exec "$DIR/Arkiv" "$@"
EOF
chmod +x "$PORTABLE_DIR/Arkiv.sh"
tar -czf "${PORTABLE_DIR}.tar.gz" -C installer "Arkiv-${VERSION}-Linux-${ARCH}-Portable"
rm -rf "$PORTABLE_DIR"

echo "Linux .deb & Portable packages created in installer/"



