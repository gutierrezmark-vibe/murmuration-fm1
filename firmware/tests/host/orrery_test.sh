#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Mark Gutierrez
# ORRERY composer host tests: builds tests/host/orrery_test.c with app/orrery/*.c and runs it. Prints PASS/FAIL.
#   sh tests/host/orrery_test.sh            (from firmware/, or anywhere)
set -u
cd "$(dirname "$0")/../.."
if [ -x /usr/bin/cc ]; then CC="${CC:-/usr/bin/cc}"; else CC="${CC:-cc}"; fi
OUT=app/build/orrery
mkdir -p "$OUT"
# the composer itself at the firmware's strictness; the test with a little more room
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -Iapp/orrery -c app/orrery/orrery.c -o $OUT/orrery.o \
    && $CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -Iapp/orrery -c app/orrery/worlds.c -o $OUT/worlds.o \
    && $CC -O2 -std=c99 -Wall -Wextra -Wno-double-promotion -Iapp/orrery -o $OUT/orrery_test tests/host/orrery_test.c \
       $OUT/orrery.o $OUT/worlds.o -lm || { echo "FAIL (build)"; exit 1; }
exec $OUT/orrery_test "$@"
