#!/bin/bash
# Runs the tests of the image formats, sixel and kitty's graphics. TIMES is how often each image is damaged.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/more
PATH=$HOME/.cargo/bin:$PATH
python3 tests/images_more.py build/more build/large.jpg & images=$!
rustc ${TOOLCHAIN-+nightly-2026-08-15-x86_64-unknown-linux-gnu} --edition 2024 -O -C debug-assertions=on --test tests/images_more.rs \
  -o build/images-more & tests=$!
rustc ${TOOLCHAIN-+nightly-2026-08-15-x86_64-unknown-linux-gnu} --edition 2024 -O --test tests/images_more.rs -o build/images-fast & fast=$!
wait $images; wait $tests; wait $fast
IMAGES=build/more timeout ${LIMIT:-110} build/images-more --nocapture "$@"
LARGE=build/large.jpg:build/large.jpg.progressive timeout ${LIMIT:-60} build/images-fast --ignored --nocapture is_fast
