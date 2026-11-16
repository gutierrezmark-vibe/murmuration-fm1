#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Mark Gutierrez
# Murmuration 3's sound on the host: builds tests/host/sound_test.c with app/dsp/engine.c and worlds_sound.c and runs
# it (WAVs in /tmp/orrery-sound/, the numbers printed, PASS/FAIL).
#   sh tests/host/sound_test.sh          (from firmware/, or anywhere)
#   sh tests/host/sound_test.sh quick    (no WAVs, no timing: for CI)
set -u
cd "$(dirname "$0")/../.."
if [ -x /usr/bin/cc ]; then CC="${CC:-/usr/bin/cc}"; else CC="${CC:-cc}"; fi
OUT=app/build/sound_test
mkdir -p "$OUT"
$CC -O2 -ffp-contract=off -std=gnu99 -Wall -Wextra -Wdouble-promotion -Werror -DPLAT_HOST -Ibase/include -Iapp/dsp \
    -Wno-double-promotion -o $OUT/sound_test tests/host/sound_test.c app/dsp/engine.c app/dsp/worlds_sound.c -lm \
    || { echo "FAIL (build)"; exit 1; }
exec $OUT/sound_test "$@"
