#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# GAZE-1 audio audit (tests/gaze_audit.c): renders every preset song, a generative song per style and the live-play
# scenario per guitar model, and fails on any clipped sample or a silent render. WAVs in build/audit/.
#   tests/run_audit.sh            30 s songs, 20 s live
#   AUDIT_SECS=60 tests/run_audit.sh
set -e
cd "$(dirname "$0")/.."
OUT=build/audit
mkdir -p build/host "$OUT"
S="${AUDIT_SECS:-30}"
${CC:-cc} -O2 -fno-builtin -DDINGHY_WASM -DAPP_VER='"audit"' -Ifirmware/hal -Ifirmware/src -Ifirmware/gen \
    -o build/host/gaze_audit tests/gaze_audit.c -lm
NSONGS=$(sed -n 's/^#define GAZE_NSONGS \([0-9]*\)u.*/\1/p' firmware/src/gaze_presets.h)
NPRESETS=$(sed -n 's/^#define GAZE_NPRESETS \([0-9]*\)u.*/\1/p' firmware/src/gaze_presets.h)
NGTR=$(sed -n 's/^ *GTR_NMODELS *= *\([0-9]*\).*/\1/p' firmware/src/gaze_presets.h)
fail=0
check() {   # the audit's line: "<wav> clips=N peak=N maxjump=N rms_lin=X ..."
    line=$("$@") || { echo "FAIL $*: exit $?"; fail=1; return; }
    clips=$(echo "$line" | sed -n 's/.* clips=\([0-9]*\).*/\1/p')
    peak=$(echo "$line" | sed -n 's/.* peak=\([0-9]*\).*/\1/p')
    if [ "${clips:-x}" != 0 ] || [ "${peak:-0}" -lt 1000 ]; then echo "FAIL $line"; fail=1; else echo "ok   $line"; fi
}
i=0; while [ "$i" -lt "${NSONGS:-12}" ]; do check build/host/gaze_audit song "$i" "$S" "$OUT/song$i.wav"; i=$((i + 1)); done
i=0; while [ "$i" -lt "${NPRESETS:-16}" ]; do check build/host/gaze_audit gen "$i" $((i * 37 + 7)) "$S" "$OUT/gen$i.wav"; i=$((i + 1)); done
i=0; while [ "$i" -lt "${NGTR:-6}" ]; do check build/host/gaze_audit live "$i" 20 "$OUT/live$i.wav"; i=$((i + 1)); done
[ "$fail" = 0 ] && echo "AUDIT PASSED" || echo "AUDIT FAILED"
exit "$fail"
