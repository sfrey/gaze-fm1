#!/bin/sh
# Build GAZE-1 C firmware directly to WebAssembly (same DSP, Song Engine & 240x240 TFT UI!)
set -e
cd "$(dirname "$0")/.."
mkdir -p web
clang --target=wasm32 -O2 -nostdlib \
  -DDINGHY_WASM -DAPP_VER=\"1.0\" \
  -Ifirmware/hal -Ifirmware/src -Ifirmware/gen \
  -Wl,--no-entry -Wl,--export-dynamic \
  -Wl,--initial-memory=2097152 -Wl,--max-memory=4194304 \
  -o web/gaze-fm1.wasm firmware/src/gaze.c
ls -lh web/gaze-fm1.wasm
