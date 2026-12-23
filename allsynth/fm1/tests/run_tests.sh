#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Every check that needs no FM-1. Run from anywhere:  sh tests/run_tests.sh
# The sound lab and the screens need only a C compiler, python3 and Pillow; the updater's tests also need a built
# package (./build.sh) and are skipped without one.
set -e
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
cd "$(dirname "$0")/.."
OUT=build/host
mkdir -p "$OUT"
CC="${CC:-cc} -O1 -Wall -Wno-unused-function"
F="-DDINGHY_HOST -DAPP_VER=\"dev\" -Ifirmware/hal -Ifirmware/src -Ifirmware/gen"
fail=0
run() { echo "== $1"; shift; "$@" || fail=1; }

cc -O2 -Wall -Wno-unused-function $F -o "$OUT/lab" tests/lab.c -lm
for w in sounds songs play; do "$OUT/lab" $w > "$OUT/lab_$w.txt" 2>&1 & done
wait
run "the sound lab: tuning, loudness, the guard, random sounds, songs, arpeggio, sequence, effects" cat "$OUT/lab_sounds.txt" "$OUT/lab_songs.txt" "$OUT/lab_play.txt"
[ "$(cat "$OUT"/lab_sounds.txt "$OUT"/lab_songs.txt "$OUT"/lab_play.txt | grep -c "^all passed")" = 3 ] || fail=1
run "the app on the host: screens and sound" sh tests/run_host.sh tests/scripts/tour.txt
$CC -o "$OUT/test_fm1_live" tests/test_fm1_live.c
run "FM-1 Live framing" "$OUT/test_fm1_live"

if [ -f build/allsynth-fm1.fwsc ]; then
    $CC -o "$OUT/ota_test" tests/ota_test.c
    run "M-UPGRADE entry" "$OUT/ota_test" build/allsynth-fm1.fwsc
    head -c 60000 build/allsynth-fm1.bin > "$OUT/old_app.bin"
    python3 tools/fm1pkg_make.py "$OUT/old_app.bin" build/loader/ota.bin "$OUT/old.fwsc" >/dev/null
    $CC -o "$OUT/ldr_screen_test" tests/ldr_screen_test.c
    run "the update loader's screen" "$OUT/ldr_screen_test" "$OUT"
    $CC -o "$OUT/ldr_test" tests/ldr_test.c
    run "the update loader: another app -> this build" "$OUT/ldr_test" "$OUT/old.fwsc" build/allsynth-fm1.fwsc
    run "the installer (tools/fm1_install.py)" python3 tests/install_test.py
else
    echo "(no package in build/: the updater's tests are skipped; run ./build.sh first)"
fi

[ "$fail" = 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED"
exit "$fail"
