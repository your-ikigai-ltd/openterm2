#!/bin/bash
# Runs openTerm2 in a hidden GNOME Shell and drives it: tests/gnome.sh [SCRIPT.py]. The shell has its own session bus, system
# bus, runtime folder and settings, so your own session doesn't notice. THEME=stock is GNOME's own look, and yours otherwise.
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
export PATH=$PATH:$HOME/Projects/rattle-desktop-deps/root/usr/bin
if [ -z "${OT_INNER:-}" ]; then
  OT_TEMP=$(mktemp -d); export OT_TEMP
  export XDG_RUNTIME_DIR=$OT_TEMP/run XDG_CONFIG_HOME=$OT_TEMP/config XDG_DATA_HOME=$OT_TEMP/data
  export XDG_CACHE_HOME=$OT_TEMP/cache XDG_STATE_HOME=$OT_TEMP/state GSETTINGS_BACKEND=keyfile
  mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/glib-2.0/settings" "$XDG_DATA_HOME" "$XDG_CACHE_HOME" "$XDG_STATE_HOME"
  chmod 700 "$XDG_RUNTIME_DIR"
  ln -s "$HOME/.local/share/fonts" "$XDG_DATA_HOME/fonts"
  keys=$XDG_CONFIG_HOME/glib-2.0/settings/keyfile
  # The icons on the desktop would start the file manager again and again, and take the keyboard while they do.
  printf '[org/gnome/shell]\nwelcome-dialog-last-shown-version=%s\nfavorite-apps=%s\ndisabled-extensions=%s\n' "'999'" "['openterm2.desktop', 'org.gnome.Nautilus.desktop']" "['ding@rastersoft.com']" > "$keys"
  if [ "${THEME:-mine}" = mine ]; then
    for it in icons themes; do [ -e "$HOME/.local/share/$it" ] && ln -s "$HOME/.local/share/$it" "$XDG_DATA_HOME/$it"; done
    [ -d "$HOME/.config/gtk-4.0" ] && cp -rL "$HOME/.config/gtk-4.0" "$XDG_CONFIG_HOME/"
    { printf '[org/gnome/desktop/interface]\n'
      for it in color-scheme accent-color gtk-theme icon-theme font-name monospace-font-name; do
        echo "$it=$(GSETTINGS_BACKEND=dconf XDG_CONFIG_HOME=$HOME/.config XDG_RUNTIME_DIR=/run/user/$(id -u) gsettings get org.gnome.desktop.interface $it)"; done; } >> "$keys"
  else
    printf "[org/gnome/desktop/interface]\ncolor-scheme='%s'\n%s\n" "${SCHEME:-prefer-dark}" "gtk-theme='Adwaita'
icon-theme='Adwaita'" >> "$keys"
  fi
  unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_SESSION_ID GNOME_SETUP_DISPLAY
  # A system bus with nothing on it: the hidden shell must not reach the real one's login, power or network.
  sed "s#ADDRESS#unix:path=$OT_TEMP/system#" > "$OT_TEMP/system.conf" <<'CONF'
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>custom</type><listen>ADDRESS</listen>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/><allow user="*"/></policy></busconfig>
CONF
  dbus-daemon --config-file="$OT_TEMP/system.conf" --nofork 2> /dev/null & system=$!
  export DBUS_SYSTEM_BUS_ADDRESS=unix:path=$OT_TEMP/system
  # Installed in a folder of its own, so that GNOME finds its name and its icon.
  # INSTALLED is a place where it is already, to try that one.
  OT_USR=${INSTALLED:-$OT_TEMP/usr}; export OT_USR
  [ -n "${INSTALLED:-}" ] || DESTDIR= PREFIX=$OT_USR BUILD=no "$root/tools/install.sh" > /dev/null
  export PATH=$OT_USR/bin:$PATH XDG_DATA_DIRS=$OT_USR/share:/usr/share/ubuntu:/usr/local/share:/usr/share
  # A home of its own, since the tests type in real shells and GNOME has icons on the desktop.
  mkdir -p "$OT_TEMP/home/Desktop"; cp "$HOME/.bashrc" "$OT_TEMP/home/" 2>/dev/null; 
  if [ "${THEME:-mine}" = mine ]; then for it in .icons .themes; do [ -e "$HOME/$it" ] && ln -s "$HOME/$it" "$OT_TEMP/home/$it"; done; fi
  export HOME=$OT_TEMP/home
  OT_INNER=1 timeout -k 3 "${LIMIT:-80}" dbus-run-session --config-file=/usr/share/dbus-1/session.conf -- "$0" "$@"
  code=$?; kill $system
  # Some services outlive their bus. They have this session's own folder in their environment, and nobody else's do.
  for it in $(pgrep -u "$(id -u)"); do
    [ "$it" != $$ ] && [ "$it" != $BASHPID ] && grep -qzxF "OT_TEMP=$OT_TEMP" "/proc/$it/environ" 2>/dev/null && [ "$(readlink "/proc/$it/exe")" != "$(readlink /proc/$$/exe)" ] && kill "$it" 2>/dev/null
  done
  # The services that the bus started go a moment after it.
  for _ in $(seq 40); do grep -q " $OT_TEMP/" /proc/mounts || rm -rf --one-file-system "$OT_TEMP" 2>/dev/null; [ -e "$OT_TEMP" ] || break; sleep 0.1; done
  exit $code
fi
export OUT=${OUT:-$root/build/shots} XDG_CURRENT_DESKTOP=ubuntu:GNOME XDG_SESSION_TYPE=wayland SHELL=${SHELL_TO_TEST:-/bin/bash}
mkdir -p "$OUT"
printf 'set enable-bracketed-paste off\n' > "$OT_TEMP/inputrc"; export INPUTRC=$OT_TEMP/inputrc
# Like in a real session, the shell itself doesn't look for programs where openTerm2 is.
PATH=${PATH#"$OT_USR/bin:"} gnome-shell --headless --no-x11 --wayland-display=wayland-9 --virtual-monitor "${SIZE:-1600x1000}" --mode="${MODE:-ubuntu}" > "$OT_TEMP/shell.log" 2>&1 & shell=$!
trap 'kill $shell 2>/dev/null; wait $shell 2>/dev/null' EXIT
for _ in $(seq 200); do [ -S "$XDG_RUNTIME_DIR/wayland-9" ] && break; kill -0 $shell 2>/dev/null || break; sleep 0.05; done
[ -S "$XDG_RUNTIME_DIR/wayland-9" ] || { tail -40 "$OT_TEMP/shell.log"; exit 1; }
export WAYLAND_DISPLAY=wayland-9
# There is no accessibility service on this bus, and GTK would wait for it again and again.
export GTK_A11Y=none NO_AT_BRIDGE=1
python3 "${1:-$root/tests/gnome.py}"; code=$?
[ -n "${LOG:-}" ] && cp "$OT_TEMP/shell.log" "$LOG"
exit $code
