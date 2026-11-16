#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Mark Gutierrez
# Murmuration 3's screen preview: builds tests/host/screen_preview.c (app/orrery_screen.c on the Mac) and writes PNG
# frames: a calm moment, a busy one, the conjunction building, the flare, each world, the knob row, the cards.
#   sh tests/host/screen_preview.sh [out dir, default /tmp/orrery-frames] [one scene's name]
# Uses the real composer (app/orrery/orrery.c) when it is there, else a scripted view (the real orrery.h).
set -u
cd "$(dirname "$0")/../.."
if [ -x /usr/bin/cc ]; then CC="${CC:-/usr/bin/cc}"; else CC="${CC:-cc}"; fi
OUT=app/build/screen_preview
mkdir -p "$OUT"
if [ -f app/orrery/orrery.c ]; then        # the real composer drives it
    SRC="$(ls app/orrery/*.c | tr '\n' ' ')"
    INC="-Iapp -DSCREEN_REAL_COMPOSER"
else                                      # its header only: a scripted view
    SRC=""
    INC="-Iapp"
fi
$CC -O2 -std=c99 -Wall -Wextra -Wno-unused-function -Wdouble-promotion -Werror -Itests/host $INC \
    -o $OUT/screen_preview tests/host/screen_preview.c $SRC -lm || { echo "FAIL (build)"; exit 1; }
exec $OUT/screen_preview "${1:-/tmp/orrery-frames}" ${2:+"$2"}
