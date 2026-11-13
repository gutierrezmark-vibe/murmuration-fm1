/* Murmuration engine, part 1 of 2: core helpers.
 * Fixed-point maths, seeded RNG, scale weights and the weighted quantizer.
 *
 * This file mirrors the C spec in research/generative-engines.md section 7 one to one.
 * Every value is an integer, and every operation goes through a helper whose result
 * matches C exactly, so the C port gives bit-identical notes for the same seed:
 *   mul_shr(a,b,s)  == (int32_t)(((int64_t)a * b) >> s)   (arithmetic shift = floor)
 *   idiv(a,b)       == a / b                               (C truncates toward zero)
 *   uint32 RNG maths uses Math.imul and >>> 0.
 * Works in browsers (file://) and in node (for smoke tests). No external requests.
 */
(function (root) {
  'use strict';
  var M = root.Murmur || (root.Murmur = {});

  /* ---- fixed point ---- */
  var POS_ONE = 1 << 24;          // positions are Q24: angle wraps at POS_ONE, height is 0..POS_ONE-1
  var POS_MASK = POS_ONE - 1;
  var POS_HALF = 1 << 23;
  var Q15_ONE = 32767;

  function mul_shr(a, b, s) { return Math.floor((a * b) / Math.pow(2, s)) | 0; }
  function mul_q15(a, b) { return mul_shr(a, b, 15); }
  function idiv(a, b) { return (a / b) | 0; }
  function iabs(a) { return a < 0 ? -a : a; }
  function clamp(x, lo, hi) { return x < lo ? lo : (x > hi ? hi : x); }
  /* signed shortest distance from a to b on the circle, in Q24 */
  function wrap_diff(b, a) { return ((b - a + POS_HALF) & POS_MASK) - POS_HALF; }

  /* ---- RNG: xorshift32 streams seeded with the murmur3 finaliser ---- */
  function rng_hash(seed) {               // C: uint32_t z = seed + 0x9E3779B9u; ...
    var z = (seed + 0x9E3779B9) | 0;
    z = Math.imul(z ^ (z >>> 16), 0x85EBCA6B);
    z = Math.imul(z ^ (z >>> 13), 0xC2B2AE35);
    z = (z ^ (z >>> 16)) >>> 0;
    return z === 0 ? 0x6D2B79F5 : z;
  }
  function rng_make(seed, stream) { return { s: rng_hash((seed + Math.imul(stream, 0x632BE5AB)) | 0) }; }
  function rng_next(r) {                  // C: x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    var x = r.s;
    x ^= x << 13; x ^= x >>> 17; x ^= x << 5;
    r.s = x >>> 0;
    return r.s;
  }
  function rng_q15(r) { return rng_next(r) >>> 17; }                       // 0..32767
  function rng_below(r, n) { return (((rng_next(r) >>> 16) * n) >>> 16); } // 0..n-1, n <= 65535
  function rng_chance(r, p_q15) { return rng_q15(r) < p_q15; }
  function rng_bipolar(r, amp) { return mul_shr(((rng_next(r) >>> 16) | 0) - 32768, amp, 15); } // -amp..amp

  /* ---- scales: one weight (0..255) per pitch class above the root ----
   * Weights decide which notes Harmony lets in first (heaviest first), like Marbles.
   * Major is Marbles' own table (verified in vendor/eurorack/marbles/random/quantizer.h).
   * The others are ours, built the same way. Out-of-scale notes are <= 32 and never used. */
  var SCALES = [
    { name: 'Major',            w: [255, 16, 128, 16, 192, 64, 8, 224, 16, 96, 32, 160] },
    { name: 'Natural minor',    w: [255, 8, 128, 192, 16, 96, 8, 224, 64, 16, 160, 32] },
    { name: 'Dorian',           w: [255, 8, 128, 192, 16, 96, 8, 224, 16, 160, 110, 16] },
    { name: 'Lydian',           w: [255, 8, 128, 16, 192, 24, 150, 224, 8, 96, 16, 120] },
    { name: 'Major pentatonic', w: [255, 8, 150, 16, 192, 16, 8, 224, 16, 128, 16, 16] },
    { name: 'Minor pentatonic', w: [255, 8, 16, 192, 16, 128, 8, 224, 16, 16, 150, 16] },
    { name: 'In (Japanese)',    w: [255, 110, 16, 16, 16, 160, 8, 224, 150, 16, 16, 16] },
    { name: 'Whole tone',       w: [255, 8, 150, 16, 192, 16, 150, 8, 180, 16, 128, 16] },
    /* added 13 Nov 2026 so every AMB-1 mode has its own scale in the firmware (appended: earlier indices unchanged) */
    { name: 'Phrygian',         w: [255, 110, 8, 192, 16, 96, 8, 224, 128, 16, 160, 16] },
    { name: 'Mixolydian',       w: [255, 16, 128, 16, 192, 64, 8, 224, 16, 96, 160, 16] }
  ];

  var NOTE_SPAN = 37;      // semitones 0..36 above the base note (three octaves)
  var BASE_NOTE = 36;      // MIDI C2; the real base is BASE_NOTE + root
  var Q_HYST = 40;         // hysteresis in 1/256 semitone (keeps a bird from flickering between notes)

  /* Harmony (Q15) -> weight threshold. 0 => only weight 255 (root). 1 => every weight >= 33. */
  function harmony_threshold(harmony) { return 255 - mul_shr(harmony, 222, 15); }

  /* Pool mask (added 13 Nov 2026 for the FM-1's keys): bit i = root + i semitones, the root always in. A note is allowed
   * when it is in the mask AND its weight passes the Harmony threshold. The weights used: the scale's for the notes in the
   * mask, 0 for the rest; a note the scale lacks (weight <= 32) that the player put in counts as a middle weight
   * (MASK_W), so Harmony still decides when it comes in. All 12 (the default): the scale's own weights, unchanged. */
  var MASK_ALL = 0xFFF, MASK_W = 96;
  function mask_weights(w, mask) {
    var out = [];
    for (var pc = 0; pc < 12; pc++) {
      if (mask === MASK_ALL) out.push(w[pc]);
      else if (!((mask >> pc) & 1)) out.push(0);
      else out.push(w[pc] > 32 ? w[pc] : MASK_W);
    }
    return out;
  }
  function note_allowed(w, s, thresh) { return w[s % 12] >= thresh; }

  /* height (Q24) -> semitone position in Q8, with semitone s centred at s*256 */
  function y_to_x(y) { return mul_shr(y, NOTE_SPAN * 256, 24) - 128; }
  /* semitone -> the height at the centre of that note (the "roost" height) */
  function note_to_y(s) { return idiv((2 * s + 1) * POS_HALF, NOTE_SPAN); }

  /* nearest allowed semitone to x (Q8). last >= 0 enables hysteresis (keep last note if close). */
  function quantize_x(x, w, thresh, last) {
    if (last >= 0 && note_allowed(w, last, thresh) && iabs(x - last * 256) < 128 + Q_HYST) return last;
    var c = clamp((x + 128) >> 8, 0, NOTE_SPAN - 1);
    for (var d = 0; d < 13; d++) {
      var lo = c - d, hi = c + d;
      var okLo = lo >= 0 && note_allowed(w, lo, thresh);
      var okHi = hi <= NOTE_SPAN - 1 && note_allowed(w, hi, thresh);
      if (okLo && okHi) return (x - lo * 256 <= hi * 256 - x) ? lo : hi;
      if (okLo) return lo;
      if (okHi) return hi;
    }
    return 0; // root is always allowed, so this is never reached
  }
  /* move n scale steps (allowed notes) up or down from s; stays in range */
  function scale_step(s, n, w, thresh) {
    var dir = n > 0 ? 1 : -1, left = iabs(n), t = s;
    while (left > 0) {
      var u = t + dir;
      while (u >= 0 && u <= NOTE_SPAN - 1 && !note_allowed(w, u, thresh)) u += dir;
      if (u < 0 || u > NOTE_SPAN - 1) break;
      t = u; left--;
    }
    return t;
  }

  var NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  function note_name(midi) { return NOTE_NAMES[midi % 12] + (Math.floor(midi / 12) - 1); }

  M.core = {
    POS_ONE: POS_ONE, POS_MASK: POS_MASK, POS_HALF: POS_HALF, Q15_ONE: Q15_ONE,
    mul_shr: mul_shr, mul_q15: mul_q15, idiv: idiv, iabs: iabs, clamp: clamp, wrap_diff: wrap_diff,
    rng_hash: rng_hash, rng_make: rng_make, rng_next: rng_next, rng_q15: rng_q15,
    rng_below: rng_below, rng_chance: rng_chance, rng_bipolar: rng_bipolar,
    SCALES: SCALES, NOTE_SPAN: NOTE_SPAN, BASE_NOTE: BASE_NOTE,
    harmony_threshold: harmony_threshold, note_allowed: note_allowed,
    MASK_ALL: MASK_ALL, MASK_W: MASK_W, mask_weights: mask_weights,
    y_to_x: y_to_x, note_to_y: note_to_y, quantize_x: quantize_x, scale_step: scale_step,
    note_name: note_name
  };
})(typeof window !== 'undefined' ? window : globalThis);
