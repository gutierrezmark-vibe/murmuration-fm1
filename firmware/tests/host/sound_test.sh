#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Mark Gutierrez
# Murmuration 3's sound on the host: builds tests/host/sound_test.c with app/dsp/engine.c and worlds_sound.c and runs
# it (WAVs in /tmp/orrery-sound/, the numbers printed, PASS/FAIL). First it checks app/dsp/worlds_data.h (the worlds
# as the firmware compiles them, const) against worlds_sound.c's builder.
#   sh tests/host/sound_test.sh          (from firmware/, or anywhere)
#   sh tests/host/sound_test.sh quick    (no WAVs, no timing: for CI)
#   sh tests/host/sound_test.sh gen      (after changing a world: worlds_data.h written again from the builder)
set -u
cd "$(dirname "$0")/../.."
if [ -x /usr/bin/cc ]; then CC="${CC:-/usr/bin/cc}"; else CC="${CC:-cc}"; fi
OUT=app/build/sound_test
mkdir -p "$OUT"
FLAGS="-O2 -ffp-contract=off -std=gnu99 -Wall -Wextra -Werror -DPLAT_HOST -Ibase/include -Iapp/dsp"
$CC $FLAGS -Wdouble-promotion -DWS_BUILDER -o $OUT/sound_gen tests/host/sound_gen.c app/dsp/engine.c \
    app/dsp/worlds_sound.c -lm || { echo "FAIL (build sound_gen)"; exit 1; }
if [ "${1:-}" = gen ]; then
    $OUT/sound_gen app/dsp/worlds_data.h && echo "wrote app/dsp/worlds_data.h"
    exit $?
fi
$OUT/sound_gen $OUT/worlds_data.h || exit 1
if ! cmp -s $OUT/worlds_data.h app/dsp/worlds_data.h; then
    echo "FAIL: app/dsp/worlds_data.h differs from worlds_sound.c's builder: sh tests/host/sound_test.sh gen"
    exit 1
fi
$CC $FLAGS -o $OUT/sound_test tests/host/sound_test.c app/dsp/engine.c app/dsp/worlds_sound.c -lm \
    || { echo "FAIL (build)"; exit 1; }
exec $OUT/sound_test "$@"
