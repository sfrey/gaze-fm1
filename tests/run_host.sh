#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Run firmware/src/gaze.c on this computer (tests/host.c): build/host/gaze.wav and the screens as PNG.
#   tests/run_host.sh [script]               your own script (tests/host.c says what a line can do)
#   BOARD=smk37 tests/run_host.sh [script]   the SMK-37 build (velocity, pads, faders, wheels, outer keys)
# Fails if the app does not build, does not run to the script's end, or the sound is silent.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host
N=gaze; D=
if [ "${BOARD:-fm1}" = smk37 ]; then N=gaze-smk37; D=-DBOARD_SMK37=1; fi
${CC:-cc} -O2 -Wall -Wno-unused-function -DDINGHY_HOST $D -DAPP_VER="\"${APP_VER:-dev}\"" \
    -Ifirmware/hal -Ifirmware/src -Ifirmware/gen -o build/host/$N firmware/src/gaze.c
rm -f build/host/$N.wav
build/host/$N build/host/$N ${1:+"$1"}
python3 - "$N" <<'PY'
import array, sys, wave
from pathlib import Path
from PIL import Image
for p in sorted(Path("build/host").glob(sys.argv[1] + "-*.ppm")):
    Image.open(p).resize((480, 480), Image.NEAREST).save(p.with_suffix(".png"))
    p.unlink()
    print("screen ->", p.with_suffix(".png"))
with wave.open(f"build/host/{sys.argv[1]}.wav", "rb") as w:
    pcm = array.array("h", w.readframes(w.getnframes()))
peak = max((abs(v) for v in pcm), default=0)
print(f"sound  peak {peak}")
if peak < 256:
    sys.exit("run_host: the sound is silent")
PY
