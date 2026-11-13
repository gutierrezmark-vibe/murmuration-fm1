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
