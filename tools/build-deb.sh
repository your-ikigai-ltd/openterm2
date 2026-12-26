#!/bin/bash
# Makes Debian packages in build/deb from what is built: openterm2, and openterm2-cascabel, -gtk4, -gtk3 and -qt6.
set -euo pipefail
cd "$(dirname "$0")/.."
version=${VERSION:-0.1.0} out=$PWD/build/deb all=$(mktemp -d)
trap 'rm -rf "$all"' EXIT
mkdir -p "$out"; rm -f "$out"/openterm2*.deb
DESTDIR=$all/openterm2 PREFIX=/usr BUILD=no tools/install.sh > /dev/null
# NAME DEPENDS DESCRIPTION [FIELD]
make() {
  mkdir -p "$all/$1/DEBIAN"
  printf '%s\n' "Package: $1" "Version: $version" "Architecture: amd64" "Section: x11" "Priority: optional" \
    "Maintainer: openTerm2 <openterm2@localhost>" "Depends: $2" ${4:+"$4"} "Description: $3" > "$all/$1/DEBIAN/control"
  dpkg-deb --root-owner-group --build "$all/$1" "$out" > /dev/null
}
ui() {
  [ -x "build/openterm2-$1" ] || return 0
  mkdir -p "$all/openterm2-$1/usr/lib/openterm2"
  mv "$all/openterm2/usr/lib/openterm2/openterm2-$1" "$all/openterm2-$1/usr/lib/openterm2/"
  make "openterm2-$1" "openterm2 (= $version), $2" "openTerm2 for $3" "Provides: openterm2-ui${4:+
$4}"
}
ui cascabel "libwayland-client0, libxkbcommon0" "Cascabel, straight on Wayland"
ui gtk4 "libgtk-4-1 (>= 4.16)" "GNOME and other GTK 4 desktops" "Recommends: libadwaita-1-0 (>= 1.5)"
ui gtk3 "libgtk-3-0t64 | libgtk-3-0, libwayland-client0" "Xfce, MATE, Cinnamon and other GTK 3 desktops"
ui qt6 "libqt6widgets6, libwayland-client0" "KDE Plasma and LXQt"
make openterm2 "libc6 (>= 2.34), fontconfig" "a terminal with panes, instant replay and shell integration" \
  "Recommends: openterm2-gtk4 | openterm2-ui"
ls -1 "$out"
