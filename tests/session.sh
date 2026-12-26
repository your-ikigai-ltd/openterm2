#!/bin/bash
# Runs a script in a hidden Cascabel: tests/session.sh SCRIPT. It has its own bus, runtime folder, settings and copy of the
# installed desktop, so your own session doesn't notice. Pictures go to OUT, or build/shots.
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
deps=$HOME/Projects/rattle-desktop-deps/root/usr/bin
if [ -z "${OT_INNER:-}" ]; then
  export PATH=$PATH:$deps OT_TEMP=$(mktemp -d)
  export XDG_RUNTIME_DIR=$OT_TEMP/run XDG_CONFIG_HOME=$OT_TEMP/config
  mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/openterm2"; chmod 700 "$XDG_RUNTIME_DIR"
  unset WAYLAND_DISPLAY DISPLAY
  OT_INNER=1 GSETTINGS_BACKEND=memory timeout -k 3 ${LIMIT:-50} dbus-run-session --config-file=/usr/share/dbus-1/session.conf -- "$0" "$@"
  code=$?; rm -rf "$OT_TEMP"; exit $code
fi
OUT=${OUT:-$root/build/shots}; mkdir -p "$OUT" "$OT_TEMP/versions/1"
installed=${CASCABEL_HOME:-$HOME/.local/share/cascabel}
cp "${SHELL_SO:-$installed/versions/current/shell.so}" "$OT_TEMP/versions/1/shell.so"; ln -s 1 "$OT_TEMP/versions/current"
export CASCABEL_TEST=$OT_TEMP/input CASCABEL_APPEARANCE=${LOOK:-dark} CASCABEL_SIZE=${SIZE:-1600x1000}
export WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 XDG_CURRENT_DESKTOP=Cascabel SHELL=${SHELL_TO_TEST:-/bin/bash}
mkfifo "$CASCABEL_TEST"
# Bash would wait for Return after a paste, and the tests type by pasting. The desktop starts apps too, so it is set here.
printf 'set enable-bracketed-paste off\n' > "$OT_TEMP/inputrc"; export INPUTRC=$OT_TEMP/inputrc
# What the tests type is not for your own history.
# As in Cascabel's own session, whatever the desktop is that the tests run in.
export QT_QPA_PLATFORMTHEME=generic
export HISTFILE=$OT_TEMP/bash_history
"${HOST:-$installed/bin/cascabel-host}" "$OT_TEMP/versions" 2> "$OT_TEMP/host.log" & host=$!
# Jobs that a test left behind have this session's own folder in their environment, and nobody else's do.
clean() {
  local it; kill $(jobs -p) 2>/dev/null; wait 2>/dev/null
  for it in $(pgrep -u "$(id -u)"); do
    [ "$it" != $$ ] && [ "$it" != $BASHPID ] && grep -qzxF "OT_TEMP=$OT_TEMP" "/proc/$it/environ" 2>/dev/null && [ "$(command cat "/proc/$it/comm")" = sleep ] && kill "$it"
  done
}
trap clean EXIT
for _ in $(seq 200); do grep -q 'ready on' "$OT_TEMP/host.log" && break; kill -0 $host 2>/dev/null || break; sleep 0.05; done
WAYLAND_DISPLAY=$(sed -n 's/.*ready on //p' "$OT_TEMP/host.log" | tail -1); export WAYLAND_DISPLAY
[ -n "$WAYLAND_DISPLAY" ] || { cat "$OT_TEMP/host.log"; exit 1; }
say() { printf '%s\n' "$@" > "$CASCABEL_TEST"; sleep 0.12; }
click() { say "move $1 $2" "button 272 1" "button 272 0"; }
shot() { grim "$OUT/$1.png" && echo "shot $1"; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: wanted '$3', got '$2'"; failed=1; fi; }
failed=0
source "$1"
exit $failed
