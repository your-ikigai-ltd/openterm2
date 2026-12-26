#!/bin/bash
# Builds build/libopenterm2.so, the core. Rattle has no binary release yet, so this uses rustc: the sources are in
# Rattle's Rust dialect.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
PATH=$HOME/.cargo/bin:$PATH
toolchain=${TOOLCHAIN-+nightly-2026-08-15-x86_64-unknown-linux-gnu}
gcc -O2 -fPIC -Wall -Wextra -c shim/pty.c -o build/pty.o
rustc $toolchain --edition 2024 -O -C panic=abort --crate-type cdylib --crate-name openterm2 tools/stand_in.rs \
  -C link-arg=build/pty.o -C link-arg=-Wl,-soname,libopenterm2.so -o build/libopenterm2.so
gcc -O2 -Wall -Wextra shim/keeper.c -o build/openterm2-keeper
