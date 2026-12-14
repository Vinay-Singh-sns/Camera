#!/bin/bash
set -euo pipefail
version=$(cat VERSION)
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
arch=$1
case "$arch" in
    amd64|arm64) ;;
    *) exit 1 ;;
esac
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/DEBIAN" "$root/usr/bin" "$root/usr/share/applications"
sed "s/@VERSION@/$version/g" camera.py > "$root/usr/bin/sns-camera"
chmod 755 "$root" "$root/usr/bin/sns-camera"
python3 -m py_compile "$root/usr/bin/sns-camera"
rm -r "$root/usr/bin/__pycache__"
cat > "$root/DEBIAN/control" <<CONTROL
Package: sns-camera
Version: $version
Architecture: $arch
Maintainer: Vinay Singh <Vinay-Singh-sns@users.noreply.github.com>
Depends: python3, python3-gi, python3-gst-1.0, gir1.2-gtk-3.0, gir1.2-gdkpixbuf-2.0, gir1.2-gstreamer-1.0, gstreamer1.0-gtk3, gstreamer1.0-plugins-base, gstreamer1.0-plugins-good, gstreamer1.0-plugins-bad, gstreamer1.0-plugins-ugly, gstreamer1.0-pulseaudio, v4l-utils, pkexec, xdg-utils, ca-certificates
Description: SNS Camera for USB and integrated V4L2 webcams
CONTROL
cat > "$root/usr/share/applications/sns-camera.desktop" <<DESKTOP
[Desktop Entry]
Name=SNS Camera
Type=Application
Exec=/usr/bin/sns-camera
Icon=camera-photo
Terminal=false
Categories=AudioVideo;Photography;
DESKTOP
dpkg-deb --root-owner-group --build "$root" "sns-camera_${version}_${arch}.deb"
