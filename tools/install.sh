#!/bin/bash
# Builds and installs openTerm2 for your user: tools/install.sh. PREFIX is another place than ~/.local, and DESTDIR a
# folder to put before it, for packages. BUILD=no uses what is built already. `tools/install.sh remove` takes it away.
set -euo pipefail
cd "$(dirname "$0")/.."
prefix=${PREFIX:-$HOME/.local} to=${DESTDIR:-}${PREFIX:-$HOME/.local}
names="cascabel gtk4 gtk3 qt6"
if [ "${1:-}" = remove ]; then
  rm -f "$to/bin/openterm2" "$to/share/applications/openterm2.desktop" "$to/share/icons/hicolor/scalable/apps/openterm2.svg"
  for it in $names; do rm -f "$to/lib/openterm2/openterm2-$it"; done
  rm -f "$to/lib/openterm2/libopenterm2.so" "$to/lib/openterm2/openterm2-keeper"
  # Only what is ours goes, and folders only once they are empty.
  if [ -d "$to/share/openterm2" ]; then
    find shell utilities python docs data/blocked-sites data/icons -type f -not -name '*.pyc' | while read -r it; do rm -f "$to/share/openterm2/$it"; done
    find "$to/share/openterm2" -depth -type d -empty -delete
  fi
  rmdir "$to/lib/openterm2" 2>/dev/null || true
  echo "removed openTerm2 from $to"; exit
fi
[ "${BUILD:-yes}" = no ] || { tools/build-core.sh; tools/build-ui.sh || echo "going on with those that did build"; }
# A new file and a rename, since the old one may be running.
put() { mkdir -p "$(dirname "$3")"; install -m "$1" "$2" "$3.new"; mv "$3.new" "$3"; }
put 644 build/libopenterm2.so "$to/lib/openterm2/libopenterm2.so"
put 755 build/openterm2-keeper "$to/lib/openterm2/openterm2-keeper"
for it in $names; do [ -x "build/openterm2-$it" ] && put 755 "build/openterm2-$it" "$to/lib/openterm2/openterm2-$it"; done
put 755 bin/openterm2 "$to/bin/openterm2"
# What shells load, the utilities, what scripts import, and the documentation. Hidden files are among them.
find shell utilities python docs data/icons -type f -not -name '*.pyc' | while read -r it; do
  put "$([ -x "$it" ] && echo 755 || echo 644)" "$it" "$to/share/openterm2/$it"
done
put 644 data/blocked-sites "$to/share/openterm2/data/blocked-sites"
put 644 data/openterm2.svg "$to/share/icons/hicolor/scalable/apps/openterm2.svg"
# Desktops often don't look for programs in ~/.local/bin, and leave out an entry whose program they can't find.
entry=$(mktemp); trap 'rm -f "$entry"' EXIT
case $prefix in
  /usr|/usr/local) cp data/openterm2.desktop "$entry" ;;
  *) while IFS= read -r it; do
       [ "$it" = Exec=openterm2 ] && it="Exec=\"$prefix/bin/openterm2\""
       printf '%s\n' "$it"
     done < data/openterm2.desktop > "$entry" ;;
esac
put 644 "$entry" "$to/share/applications/openterm2.desktop"
echo "installed openTerm2 in $to"
