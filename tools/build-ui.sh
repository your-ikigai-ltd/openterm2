#!/bin/bash
# Builds the programs in ui/, at the same time: tools/build-ui.sh [NAME...]. Without names, all that this computer has
# the headers for. DEPS are folders that Debian packages were unpacked into, for a build without root.
set -uo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/protocols
lib=/usr/lib/x86_64-linux-gnu
DEPS=${DEPS-$PWD/deps/root $HOME/Projects/rattle-desktop-deps/root}
includes= scanner=wayland-scanner moc=
for it in $DEPS; do
  [ -d "$it" ] || continue
  includes+=" $it/usr/include $it/usr/include/x86_64-linux-gnu $it$lib"
  [ -x "$it/usr/bin/wayland-scanner" ] && scanner=$it/usr/bin/wayland-scanner
done
includes+=" /usr/include /usr/include/x86_64-linux-gnu $lib"
# Finds folders of headers wherever they are.
flags() { local name it; for name in "$@"; do for it in $includes; do [ -e "$it/$name" ] && echo "-I$it/$name" && break; done; done; }
common="-O2 -g -Wall -Wno-unused-parameter -Ishim -Ibuild/protocols"
core="-Lbuild -lopenterm2 -Wl,-rpath,\$ORIGIN"
glib="glib-2.0 glib-2.0/include"

# The protocol to blur what is behind a window. Several of these run at the same time, and each has files of its own.
blur_protocol() {
  local file=/usr/share/wayland-protocols/staging/ext-background-effect/ext-background-effect-v1.xml
  mkdir -p "build/protocols/$1"
  "$scanner" client-header "$file" "build/protocols/$1/background-effect-client.h" && "$scanner" private-code "$file" "build/protocols/$1/background-effect.c"
}
wayland() { local it; for it in $includes; do [ -e "$it/wayland-client.h" ] && echo "-I$it" && break; done; }

build_cascabel() {
  blur_protocol cascabel || return 1
  local base=/usr/share/wayland-protocols it name file
  local sources=
  for it in xdg-shell:$base/stable/xdg-shell/xdg-shell.xml viewporter:$base/stable/viewporter/viewporter.xml \
      tablet:$base/stable/tablet/tablet-v2.xml cursor-shape:$base/staging/cursor-shape/cursor-shape-v1.xml \
      fractional-scale:$base/staging/fractional-scale/fractional-scale-v1.xml \
      xdg-decoration:$base/unstable/xdg-decoration/xdg-decoration-unstable-v1.xml \
      primary-selection:$base/unstable/primary-selection/primary-selection-unstable-v1.xml appmenu:shim/protocols/appmenu.xml; do
    name=${it%%:*} file=${it#*:}
    "$scanner" client-header "$file" "build/protocols/$name-client.h" && "$scanner" private-code "$file" "build/protocols/$name.c" || return 1
    sources+=" build/protocols/$name.c"
  done
  gcc -std=gnu17 $common -Ibuild/protocols/cascabel $(wayland) ui/cascabel.c $sources build/protocols/cascabel/background-effect.c \
    -o build/openterm2-cascabel $core -l:libwayland-client.so.0 -l:libxkbcommon.so.0 -lm -lpthread
}

build_gtk4() {
  gcc -std=gnu17 $common $(wayland) $(flags gtk-4.0 $glib pango-1.0 cairo gdk-pixbuf-2.0 graphene-1.0 graphene-1.0/include harfbuzz) ui/gtk4.c \
    -o build/openterm2-gtk4 $core -l:libgtk-4.so.1 -l:libpango-1.0.so.0 -l:libpangocairo-1.0.so.0 -l:libcairo.so.2 -l:libgraphene-1.0.so.0 -l:libgio-2.0.so.0 \
    -l:libgobject-2.0.so.0 -l:libglib-2.0.so.0 -ldl -lm
}

build_gtk3() {
  blur_protocol gtk3 || return 1
  gcc -std=gnu17 $common -Ibuild/protocols/gtk3 $(wayland) $(flags gtk-3.0 $glib pango-1.0 cairo gdk-pixbuf-2.0 atk-1.0 harfbuzz) ui/gtk3.c build/protocols/gtk3/background-effect.c \
    -o build/openterm2-gtk3 $core -l:libgtk-3.so.0 -l:libgdk-3.so.0 -l:libatk-1.0.so.0 -l:libpango-1.0.so.0 -l:libcairo.so.2 -l:libgio-2.0.so.0 \
    -l:libgobject-2.0.so.0 -l:libglib-2.0.so.0 -l:libwayland-client.so.0 -lm
}

build_qt6() {
  blur_protocol qt6 || return 1
  gcc -O2 -fPIC $(wayland) -c build/protocols/qt6/background-effect.c -o build/protocols/qt6/background-effect.o || return 1
  g++ -std=c++20 -fPIC $common -Ibuild/protocols/qt6 $(wayland) $(flags qt6 qt6/QtCore qt6/QtGui qt6/QtWidgets) ui/qt6.cpp build/protocols/qt6/background-effect.o \
    -o build/openterm2-qt6 $core -l:libwayland-client.so.0 -l:libQt6Widgets.so.6 -l:libQt6Gui.so.6 -l:libQt6Core.so.6
}

[ $# -gt 0 ] || set -- cascabel gtk4 gtk3 qt6
declare -A jobs
for it in "$@"; do "build_$it" > "build/$it.log" 2>&1 & jobs[$it]=$!; done
failed=0
for it in "$@"; do
  if wait "${jobs[$it]}"; then echo "built openterm2-$it"; else echo "openterm2-$it doesn't build:"; failed=1; fi
  cat "build/$it.log"
done
exit $failed
