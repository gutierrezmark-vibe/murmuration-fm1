#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Mark Gutierrez
# ORRERY's score: builds tests/host/orrery_score.c with the composer and prints the first bars of each world, and
# writes /tmp/orrery-midi/<WORLD>.mid (one track per part, drums on channel 10).
#   sh tests/host/orrery_score.sh [bars=48] [world=all|1..8] [seed=1] [energy=..] [align=BAR] [tune=BAR] [chord=BAR] [quiet]
set -u
cd "$(dirname "$0")/../.."
if [ -x /usr/bin/cc ]; then CC="${CC:-/usr/bin/cc}"; else CC="${CC:-cc}"; fi
OUT=app/build/orrery
mkdir -p "$OUT"
$CC -O2 -std=c99 -Wall -Wextra -Wno-sign-compare -Iapp/orrery -o $OUT/orrery_score tests/host/orrery_score.c \
    app/orrery/orrery.c app/orrery/worlds.c -lm || { echo "FAIL (build)"; exit 1; }
exec $OUT/orrery_score "$@"
