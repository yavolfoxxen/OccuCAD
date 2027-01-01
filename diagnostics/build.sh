#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Makes the diagnostics app for a Linux PC: one file for all systems, and a package for Ubuntu, Debian and Mint.
# Usage: diagnostics/build.sh [output folder]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-$here/../../build/diagnostics}
mkdir -p "$out"
out=$(cd "$out" && pwd)
version=$(sed -n 's/^VERSION = "\(.*\)"/\1/p' "$here/occucad_diagnostics/__init__.py")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mkdir "$work/zip"
cp -r "$here/occucad_diagnostics" "$work/zip/"
find "$work/zip" -name __pycache__ -prune -exec rm -r {} +
pack() { python3 -m zipapp "$work/zip" -m occucad_diagnostics.start:start -p "$1" -c -o "$2"; }
pack "/usr/bin/env python3" "$out/occucad-diagnostics"
chmod 755 "$out/occucad-diagnostics"

root=$work/deb
mkdir -p "$root/usr/bin"
# The package python3-tk belongs to the Python of the system. A different Python can be first in the path.
pack "/usr/bin/python3" "$root/usr/bin/occucad-diagnostics"
chmod 755 "$root/usr/bin/occucad-diagnostics"
install -Dm644 "$here/occucad-diagnostics.desktop" "$root/usr/share/applications/occucad-diagnostics.desktop"
install -Dm644 "$here/../app/icon.svg" "$root/usr/share/icons/hicolor/scalable/apps/occucad-diagnostics.svg"
install -Dm644 "$here/../LICENSE" "$root/usr/share/doc/occucad-diagnostics/copyright"
mkdir "$root/DEBIAN"
cat > "$root/DEBIAN/control" <<END
Package: occucad-diagnostics
Version: $version
Architecture: all
Maintainer: OccuCAD <https://github.com/yavolfoxxen/OccuCAD>
Depends: python3 (>= 3.8), python3-tk, adb
Recommends: android-sdk-platform-tools-common, xdg-utils
Section: devel
Priority: optional
Homepage: https://github.com/yavolfoxxen/OccuCAD
Description: Logs and diagnostic data of OccuCAD
 Gets the log, the errors, the frame rate and the reason of a stop from the
 headset through the USB cable, and writes them to a report on the PC.
END
dpkg-deb --root-owner-group --build "$root" "$out/occucad-diagnostics_${version}_all.deb"
