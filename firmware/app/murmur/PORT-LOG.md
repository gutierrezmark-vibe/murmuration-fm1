# Murmur C port log

Port of research/generative-lab/murmur-core.js + murmur-engine.js to firmware/app/murmur/murmur.{h,c}.
One line per step; newest last.

- 2026-11-13 Read JS engine, spec section 7, smoke.js, base/bsp/docs/CPU.md (64-bit multiply rule). Plan: one noinline mul_shr, no other int64; constant divisions/modulos avoided (compilers turn them into hidden widening multiplies).
- Wrote murmur.h (API, structs: bird 44 B, slot 5 B, event 16 B; lock_bars kept 32-bit since JS never wraps it).
- Lead asked for prefixed public names: params MP_*, states MST_*, events MEV_*; no unprefixed macros in murmur.h.
- Wrote murmur.c (full port).
- Wrote tests/host/murmur_test.c (run/self/bench).
- Wrote tests/host/murmur_js_dump.js.
- Wrote tests/host/murmur_compare.sh (4 seeds x 20 min, sweep A 30 min x 2 seeds, random sweep B 20 min).
- Found via 32-bit ARM disassembly: 's % 12' as a subtract loop still compiled to a divide-by-12 magic umull. Replaced with a PCLASS[37] table.
- Added the 32-bit multiply scan to murmur_compare.sh.
- Comparison PASS: 8 runs, 24864 events byte-identical (plus state lines and flock checksums every 1000 ticks).
- Bench (host, Apple M4 Max, -O2): ~120 ns per murmur_tick with all 12 birds alive (bench bypasses the Birds clamp to 12). sizeof(murmur_t) = 1220 B (12 birds x 44, 16 slots x 5, 32 events x 16, ~100 B misc).

## JS vs spec (section 7): the JS wins, the C follows the JS
- Focus time constant: 7.3 says ~8 s; FOCUS_SHIFT 14 at 1 kHz is ~16 s (7.4 constants and JS agree on 16 s).
- Scatter chance per bar in MOTIF: 7.2 and the 7.3 diagram say slip^2/4; 7.7 and JS use slip^2/2 (mul_q15(slip,slip) >> 1).
- Harmony threshold: 7.2 says 255 - 254*harmony; 7.9 and JS use 255 - 222*harmony.
- Rest chance in MOTIF: 7.6 says 1/2 "for en-route hatchlings"; JS rests 1/2 for ANY bird not singing from home in MOTIF.
- Sing velocity: 7.6 says min(20, speed); JS uses min(20, speed >> 17).
- Struct sizes: spec Bird "48 bytes" -> 44 here; spec event "12 B" -> 16 here; spec lock_bars uint8 -> uint32 here because the JS counter never wraps (uint8 would wrap after 256 cohesive bars below F_LOCK and change behaviour).
- Spec shows mul_shr as static inline; the port makes it noinline (CPU.md).
- Spec 7.5 beam step (bpm << 24) / 240000 overflows int32 for bpm >= 128 (see below).

## int32 overflow review (JS doubles never overflow; C int32 can)
- Beam increment: 160 << 24 = 2.68e9 > INT32_MAX. Now mul_shr(bpm, 1172812403 = ceil(2^48/240000), 24). Error < bpm/2^24 < 1/15000 (the fraction step), so floor is exact up to bpm ~1000; self-test checks 20..160 exhaustively against the int64 formula.
- Checked and safe in int32 (no change needed): note_to_y (2*36+1)*2^23 = 6.1e8; slot_th 15*2^24 = 2.5e8; idiv(ath*8, msc) with |ath| <= ~0.7e6 (wind 8192 + 11 sep pushes 360k + spring 333k) -> 5.6e6; ay*8 similar; sum_y <= 12*2^20; velocities, durations, focus_acc (<= 2^27).
- Products that do need 64 bits all go through mul_shr: vth*damp, vy*RESTITUTION, spring wrap_diff*k, rng_bipolar (x*kick), focus_acc*Q15 in scatter, y*9472 in y_to_x, slot_of.
- The JS never produces a value beyond int32 in any of these paths, so no JS-side out-of-range value had to be mimicked.
- Theoretical only: vth/vy can exceed V_MAX by one Scatter! kick (<= 2.3e6) until the next clamp; overflow would need ~900 presses between two ticks.
- tick and bar are uint32 (wrap after 49.7 days of ticks); JS numbers do not wrap.
- C relies on arithmetic >> of negative ints and wrap on int64->int32 cast (implementation-defined, true on clang/gcc).

## Hidden multiplies (CPU rule)
- Compilers turn x / const and x % const into a widening multiply. Avoided: s % 12 -> PCLASS table; note_to_y /37 -> compile-time table;
  % 12 and % 6 in grow -> one compare-and-subtract; % L -> subtract loop; slip / 10 and all variable divisions -> noinline idiv().
- murmur_compare.sh builds a 32-bit ARM object and fails if any smull/umull/smlal/... appears outside mul_shr. Clean at -O1/-O2/-O3/-Os.
  The real pi32v2 compiler should still be checked the same way (CPU.md: look for rN_rM = rA * rB outside mul_shr).
- murmur_set_param ignores ids outside 0..MP_COUNT-1 (JS would store them harmlessly).
