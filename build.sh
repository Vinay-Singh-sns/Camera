#!/bin/bash
set -euo pipefail
version=$(cat VERSION)
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
arch=$(dpkg --print-architecture)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build --parallel 2
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
chmod 755 "$root"
DESTDIR="$root" cmake --install build
mkdir -p "$root/DEBIAN"
cat > "$root/DEBIAN/control" <<CONTROL
Package: sns-camera
Version: $version
Architecture: $arch
Maintainer: Vinay Singh <Vinay-Singh-sns@users.noreply.github.com>
Depends: libqt6widgets6 (>= 6.4), libqt6network6, libqt6concurrent6, libgstreamer-plugins-base1.0-0, gstreamer1.0-plugins-base, gstreamer1.0-plugins-good, gstreamer1.0-plugins-bad, gstreamer1.0-plugins-ugly, gstreamer1.0-pulseaudio, gstreamer1.0-libav, pkexec, ca-certificates, xdg-utils, qt6-qpa-plugins
Description: Native desktop camera with photo and video controls
CONTROL
dpkg-deb --root-owner-group --build "$root" "sns-camera_${version}_${arch}.deb"
