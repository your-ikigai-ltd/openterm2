#!/bin/bash
# Checks the core without building it, which takes a few seconds. Shows the errors in short.
cd "$(dirname "$0")/.."
PATH=$HOME/.cargo/bin:$PATH
toolchain=${TOOLCHAIN-+nightly-2026-08-15-x86_64-unknown-linux-gnu}
mkdir -p build
rustc $toolchain --edition 2024 --crate-type lib --crate-name openterm2 --emit=metadata -o build/check.rmeta --error-format=short tools/stand_in.rs 2> build/errors.txt
status=$?
sed -E 's/^[^:]*src\///' build/errors.txt | grep -E "${1:-error}"
exit $status
