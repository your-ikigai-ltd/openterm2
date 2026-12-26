#!/bin/bash
# Runs the tests of the core. The steps before them don't need each other, so they run at the same time.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/images
FONTS=$HOME/.local/share/fonts
PATH=$HOME/.cargo/bin:$PATH
python3 tests/images.py build/images & images=$!
gcc -O2 -fPIC -c shim/pty.c -o build/pty-test.o
built=
for it in core shape; do
  rustc ${TOOLCHAIN-+nightly-2026-08-15-x86_64-unknown-linux-gnu} --edition 2024 -O -C debug-assertions=on --test tests/$it.rs \
    -C link-arg=build/pty-test.o -o build/$it-tests & built+=" $!"
done
wait $images; for it in $built; do wait $it; done
# Those that write settings each do it in a folder of their own, which goes again. None may see the user's: a new window looks
# there for terminals that a crash has left behind.
own=$(mktemp -d); trap 'rm -rf "$own"' EXIT; jobs=
export HOME=$own/home XDG_RUNTIME_DIR=$own/run XDG_STATE_HOME=$own/state XDG_CACHE_HOME=$own/cache
mkdir -m 700 "$HOME" "$XDG_RUNTIME_DIR"; [ ! -d "$FONTS" ] || { mkdir -p "$HOME/.local/share"; ln -s "$FONTS" "$HOME/.local/share/fonts"; }
unset DBUS_SESSION_BUS_ADDRESS WAYLAND_DISPLAY DISPLAY
for it in changes_settings settings_for_programs settings_for_windows what_is_behind_a_window; do
  mkdir -p "$own/$it/run"; XDG_CONFIG_HOME=$own/$it XDG_RUNTIME_DIR=$own/$it/run XDG_STATE_HOME=$own/$it/state SHELL=/bin/sh timeout ${LIMIT:-60} build/core-tests --ignored --exact $it & jobs+=" $!"
done
# With UCD, Unicode's own tests are run too: tests/shape.rs says which.
XDG_CONFIG_HOME=/nonexistent timeout ${LIMIT:-60} build/shape-tests & jobs+=" $!"
IMAGES=build/images XDG_CONFIG_HOME=/nonexistent timeout ${LIMIT:-60} build/core-tests "$@"
for it in $jobs; do wait $it; done
