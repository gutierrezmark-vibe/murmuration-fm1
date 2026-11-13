#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Murmur C port vs the JS reference: builds tests/host/murmur_test.c, runs it and tests/host/murmur_js_dump.js on the
# same seeds and control scripts, and diffs the outputs byte for byte. Prints PASS/FAIL and the first differing line.
#   tests/host/murmur_compare.sh            (from firmware/, or anywhere)
set -u
cd "$(dirname "$0")/../.."
CC="${CC:-/usr/bin/cc}"
if [ -x /opt/homebrew/opt/node@24/bin/node ]; then NODE="${NODE:-/opt/homebrew/opt/node@24/bin/node}"; else NODE="${NODE:-node}"; fi
OUT=app/build/murmur_compare
mkdir -p "$OUT"
BIN=$OUT/murmur_test
$CC -O2 -std=c99 -Wall -Wextra -Wdouble-promotion -Werror -o $BIN tests/host/murmur_test.c app/murmur/murmur.c || { echo "FAIL (build)"; exit 1; }

# Param ids: 0 Settle 1 Slip 2 Grow 3 Birds 4 Wind 5 Altitude 6 Harmony 7 Spin 8 Scale 9 Root 10 Steps 11 Mask 12 Hold 13 Clock; -1 = Scatter!, -2 = a clock pulse
# Sweep A (30 min): slow ramps of every parameter, out-of-range values, and Scatter! presses.
awk 'function tri(t, per, lo, hi,   x) { x = (t % per) / per; x = x < 0.5 ? 2 * x : 2 - 2 * x; return int(lo + (hi - lo) * x) }
BEGIN {
  # Settle 0 -> max -> 0 -> max, plus clamps
  for (t = 0; t <= 300000; t += 2000) print t, 0, int(32767 * t / 300000)
  for (t = 600000; t <= 900000; t += 2000) print t, 0, int(32767 * (900000 - t) / 300000)
  for (t = 900000; t <= 1100000; t += 2000) print t, 0, int(32767 * (t - 900000) / 200000)
  print 1100000, 0, 40000; print 1700000, 0, -100; print 1700500, 0, 30000
  # Slip: 0 to let motifs form, max to force scatters, then medium
  print 0, 1, 0; print 1100000, 1, 32767; print 1400000, 1, 13107; print 1650000, 1, 99999
  # Grow: max from 400000, a short off window
  print 400000, 2, 32767; print 1500000, 2, 0; print 1550000, 2, 32767
  # Birds 1..8 every 50000 ticks, plus 0 and 9
  b = 1; for (t = 50000; t < 1800000; t += 50000) { print t, 3, b; b = b % 8 + 1 }
  print 333333, 3, 0; print 666666, 3, 9
  # Wind, Altitude, Harmony: triangles
  for (t = 0; t < 1800000; t += 3000) { print t, 4, tri(t, 400000, 0, 32767); print t + 1, 5, tri(t, 333000, 0, 32767) }
  for (t = 0; t < 1800000; t += 2500) print t, 6, tri(t, 250000, 0, 32767)
  # Spin 20..160..20, plus clamps
  for (s = 20; s <= 160; s++) print (s - 20) * 5000, 7, s
  for (s = 160; s >= 20; s--) print 705000 + (160 - s) * 5000, 7, s
  print 1500000, 7, 10; print 1520000, 7, 200; print 1560000, 7, 96
  # Scale 0..9 (plus 10, a clamp), Root 0..11, Steps 8/12/16 (plus 10)
  k = 0; for (t = 60000; t < 1800000; t += 60000) { print t, 8, k; k = (k + 1) % 11 }
  r = 0; for (t = 37000; t < 1800000; t += 37000) { print t, 9, r; r = (r + 1) % 12 }
  split("8 12 16 10", st, " "); i = 0; for (t = 90000; t < 1800000; t += 90000) { print t, 10, st[i % 4 + 1]; i++ }
  # Scatter! presses (two at once at 451000)
  print 150000, -1, 0; print 451000, -1, 0; print 451000, -1, 0; print 800000, -1, 0
  print 1250000, -1, 0; print 1600000, -1, 0; print 1600001, -1, 0
}' | sort -s -n -k1,1 > $OUT/sweep_a.txt

# Sweep B (20 min): a fast random walk over every control (fixed LCG, so the file is always the same).
awk 'BEGIN {
  x = 12345
  for (t = 0; t < 1200000; t += 1 + int(r() * 1400)) {
    id = int(r() * 12) - 1
    if (id == -1) { if (r() < 0.3) print t, -1, 0; continue }
    if (id == 3) v = int(r() * 10); else if (id == 7) v = 10 + int(r() * 160)
    else if (id == 8) v = int(r() * 9); else if (id == 9) v = int(r() * 13) - 1
    else if (id == 10) { u = int(r() * 4); v = u == 0 ? 8 : (u == 1 ? 12 : (u == 2 ? 16 : 9)) }
    else if (id == 0) v = r() < 0.7 ? 20000 + int(r() * 12767) : int(r() * 40000) - 2000
    else v = int(r() * 36000) - 1000
    print t, id, v
  }
}
function r() { x = (x * 1103515245 + 12345) % 2147483648; return x / 2147483648 }' > $OUT/sweep_b.txt

# Busy: 8 birds at 160 BPM, Grow max, Settle high, lots of wind (worst case for events and hatchlings).
printf "0 3 8\n0 7 160\n0 2 32767\n0 0 30000\n0 4 32767\n0 6 32767\n600000 1 32767\n700000 1 9830\n" > $OUT/busy.txt

# Mask (20 min, added 13 Nov 2026): the pool mask (id 11) the FM-1's keys set. Dorian + F# first (a note the scale
# lacks), then random 12-bit masks (some negative, some without the root: it stays in), scale changes, Harmony
# sweeping, Settle high enough to lock, Scatter! presses.
awk 'function tri(t, per, lo, hi,   x) { x = (t % per) / per; x = x < 0.5 ? 2 * x : 2 - 2 * x; return int(lo + (hi - lo) * x) }
BEGIN {
  x = 777
  print 0, 0, 27000; print 0, 6, 32767; print 0, 11, 1725; print 0, 2, 26000
  for (t = 90000; t < 1200000; t += 25000 + int(r() * 40000)) print t, 11, int(r() * 4096) - (r() < 0.15 ? 9000 : 0)
  for (t = 300000; t < 1200000; t += 2500) print t, 6, tri(t, 200000, 0, 32767)
  for (t = 150000; t < 1200000; t += 110000) print t, 8, int(r() * 10)
  print 500000, 11, 145; print 700000, 11, 4095; print 760000, 11, 164
  for (t = 200000; t < 1200000; t += 170000) print t, -1, 0
}
function r() { x = (x * 1103515245 + 12345) % 2147483648; return x / 2147483648 }' | sort -s -n -k1,1 > $OUT/mask.txt

# Hold (20 min, added 13 Nov 2026): hold the motif (id 12) with Settle high, Slip high (scatters often) and Grow max;
# Scatter! presses, Birds changes (birds leave their held notes), a Steps change and a second "hold" while held.
cat > $OUT/hold.txt <<'EOF'
0 0 30000
0 1 26000
0 2 32767
240000 12 1
300000 -1 0
350000 3 2
450000 -1 0
500000 3 8
600000 12 0
650000 -1 0
700000 12 1
720000 12 1
800000 -1 0
850000 3 3
900000 10 12
1000000 12 0
1100000 -1 0
EOF

# Sweep C (20 min): a random walk over every control, the mask and the hold included.
awk 'BEGIN {
  x = 4242
  for (t = 0; t < 1200000; t += 1 + int(r() * 1500)) {
    id = int(r() * 14) - 1
    if (id == -1) { if (r() < 0.3) print t, -1, 0; continue }
    if (id == 3) v = int(r() * 10); else if (id == 7) v = 10 + int(r() * 160)
    else if (id == 8) v = int(r() * 11); else if (id == 9) v = int(r() * 13) - 1
    else if (id == 10) { u = int(r() * 4); v = u == 0 ? 8 : (u == 1 ? 12 : (u == 2 ? 16 : 9)) }
    else if (id == 11) v = int(r() * 8192) - 2048
    else if (id == 12) v = r() < 0.5 ? 0 : int(r() * 3)
    else if (id == 0) v = r() < 0.7 ? 20000 + int(r() * 12767) : int(r() * 40000) - 2000
    else v = int(r() * 36000) - 1000
    print t, id, v
  }
}
function r() { x = (x * 1103515245 + 12345) % 2147483648; return x / 2147483648 }' > $OUT/sweep_c.txt

# Clock (20 min, added 13 Nov 2026): the beam on an external clock (id 13; id -2 = one pulse, MIDI's 24 a quarter):
# tempo 60 -> 180 -> 90 BPM with jitter and doubled pulses (two in one tick), a 3 s stop, the clock off for 50 s (the
# beam on Spin again) and on again (a MIDI start), Spin changes meanwhile, Settle high, Scatter! presses, the hold.
awk 'BEGIN {
  x = 999
  print 0, 0, 27000; print 0, 13, 1; print 0, 2, 26000
  t = 500
  while (t < 1200000) {
    if (t < 400000) bpm = 60 + 120 * t / 400000; else if (t < 800000) bpm = 180 - 90 * (t - 400000) / 400000; else bpm = 90
    if ((t < 500000 || t > 503000) && (t < 900000 || t > 950000)) {
      print int(t + (r() - 0.5) * 6), -2, 0
      if (r() < 0.05) print int(t), -2, 0
    }
    t += 2500 / bpm
  }
  print 900000, 13, 0; print 950000, 13, 1; print 300000, 7, 140; print 920000, 7, 50; print 1000000, 7, 20
  for (t = 150000; t < 1200000; t += 200000) print t, -1, 0
  print 600000, 12, 1; print 700000, 12, 0
}
function r() { x = (x * 1103515245 + 12345) % 2147483648; return x / 2147483648 }' | sort -s -n -k1,1 > $OUT/clock.txt

FAIL=0
TOTAL=0
compare() {   # name seed ticks [script]
    name=$1; seed=$2; ticks=$3; script=${4:-}
    $BIN run $seed $ticks $script > $OUT/$name.c.txt
    $NODE tests/host/murmur_js_dump.js $seed $ticks $script > $OUT/$name.js.txt
    ev=$(grep -cv '^[SC] ' $OUT/$name.c.txt)
    states=$(grep '^S ' $OUT/$name.c.txt | awk '{print $3}' | sort -u | tr '\n' ' ')
    if cmp -s $OUT/$name.c.txt $OUT/$name.js.txt; then
        echo "  PASS $name: $ev events, $(wc -l < $OUT/$name.c.txt | tr -d ' ') lines identical (states: $states)"
        TOTAL=$((TOTAL + ev))
    else
        echo "  FAIL $name: first difference (C, then JS):"
        diff $OUT/$name.c.txt $OUT/$name.js.txt | head -4 | sed 's/^/       /'
        FAIL=1
    fi
}

echo "murmur C vs JS"
compare seed1      1          1200000
compare seed2      2          1200000
compare seed12345  12345      1200000
compare seedbeef   0xDEADBEEF 1200000
compare sweepA_s1  1          1800000 $OUT/sweep_a.txt
compare sweepA_s7  0xDEADBEEF 1800000 $OUT/sweep_a.txt
compare sweepB_s3  3          1200000 $OUT/sweep_b.txt
compare busy_s99  99         1200000 $OUT/busy.txt
compare mask_s5    5          1200000 $OUT/mask.txt
compare mask_s11   11         1200000 $OUT/mask.txt
compare hold_s1    1          1200000 $OUT/hold.txt
compare hold_s21   21         1200000 $OUT/hold.txt
compare sweepC_s9  9          1200000 $OUT/sweep_c.txt
compare clock_s4   4          1200000 $OUT/clock.txt
compare clock_s77  77         1200000 $OUT/clock.txt
echo "self-test:"
if $BIN self > $OUT/self.txt; then :; else FAIL=1; fi
sed "s/^/  /" $OUT/self.txt

# CPU rule (base/bsp/docs/CPU.md): on a 32-bit build the only widening multiply must be the one in mul_shr.
# Uses a 32-bit ARM build as a stand-in for pi32v2 (compilers turn x / const and x % const into such multiplies).
OBJDUMP=$(xcrun -f llvm-objdump 2>/dev/null || command -v llvm-objdump || true)
if [ -n "$OBJDUMP" ] && $CC --target=armv7m-none-eabi -mthumb -O2 -std=c99 -ffreestanding -c app/murmur/murmur.c \
        -o $OUT/murmur_arm.o 2>/dev/null; then
    bad=$($OBJDUMP -d --no-show-raw-insn $OUT/murmur_arm.o | awk '/^[0-9a-f]+ <.*>:/{fn=$2}
        /smull|umull|smlal|umlal|smmul|umaal|__aeabi_l/{ if (fn != "<mul_shr>:") print fn, $0 }')
    if [ -z "$bad" ]; then echo "  ok   32-bit build: widening multiply only in mul_shr"
    else echo "  FAIL 32-bit build: widening multiply outside mul_shr:"; echo "$bad" | sed 's/^/       /'; FAIL=1; fi
else
    echo "  skip 32-bit multiply scan (no armv7m target or llvm-objdump)"
fi
if [ $FAIL = 0 ]; then echo "PASS ($TOTAL events compared)"; else echo "FAIL"; fi
exit $FAIL
