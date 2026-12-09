#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# GAZE-1 audio audit (tests/gaze_audit.c check): every factory preset x drum kit, every preset song x drum kit and
# the live-play scenario per guitar model (230 renders at unity master, in parallel on all cores). Fails on any
# clipped sample, a peak over the -1.4 dBFS headroom ceiling or a silent render.
#   tests/run_audit.sh            90 s per render (about 2 min on 4 cores)
#   AUDIT_SECS=30 tests/run_audit.sh
#   AUDIT_ARGS="-v --ceil=-1.2" tests/run_audit.sh     every case's line, another ceiling
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host
${CC:-cc} -O2 -fno-builtin -DDINGHY_WASM -DAPP_VER='"audit"' -Ifirmware/hal -Ifirmware/src -Ifirmware/gen \
    -o build/host/gaze_audit tests/gaze_audit.c -lm
if build/host/gaze_audit check ${AUDIT_SECS:-90} ${AUDIT_ARGS:-}; then
    echo "AUDIT PASSED"
else
    echo "AUDIT FAILED"
    exit 1
fi
