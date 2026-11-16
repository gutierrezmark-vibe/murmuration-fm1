#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Mark Gutierrez
# Bounce engine host tests: builds tests/host/bounce_test.c with app/bounce/bounce.c and runs it. Prints PASS/FAIL.
#   sh tests/host/bounce_test.sh            (from firmware/, or anywhere)
#   sh tests/host/bounce_test.sh dump 1 60000   (every note, seed 1, 60 s: used by ui/v2/tests/bounce_node.mjs)
set -u
cd "$(dirname "$0")/../.."
if [ -x /usr/bin/cc ]; then CC="${CC:-/usr/bin/cc}"; else CC="${CC:-cc}"; fi
OUT=app/build/bounce_test
mkdir -p "$OUT"
$CC -O2 -ffp-contract=off -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -Iapp/bounce \
    -o $OUT/bounce_test tests/host/bounce_test.c app/bounce/bounce.c -lm || { echo "FAIL (build)"; exit 1; }
exec $OUT/bounce_test "$@"
