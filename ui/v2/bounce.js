/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 * Bounce, JS twin of firmware/app/bounce/bounce.{c,h}. STUB: API shape only; the real engine replaces this file.
 * Classic script (no modules): window.Bounce in the browser, module.exports under node.
 *
 *   var p = Bounce.defaults();  Bounce.init(seed, p);  Bounce.set(p);
 *   Bounce.advance(ms) / Bounce.step();  var ev; while ((ev = Bounce.pop())) play(ev);
 *   Bounce.drop(note); Bounce.shake(); Bounce.clearKeys(); Bounce.gridTick(); var v = Bounce.view(); Bounce.timeMs();
 * Field names match the C structs (bn_params, bn_event, bn_view_t): see bounce.h for units and ranges.
 */
(function (root) {
  'use strict';
  function defaults() {
    return { gravity: 0.35, spin: 0.34, bounce: 0.714, size: 0.70, wind: 0.25, sides: 5, balls: 3, quantize: 0,
             ext_clock: 0, tempo_bpm: 96, length_ms: 180, scale: [0, 2, 3, 5, 7, 9, 10], scale_len: 7, root: 2,
             octave: 4 };
  }
  var t = 0, P = defaults();
  var Bounce = {
    defaults: defaults,
    init: function (seed, p) { t = 0; P = p || defaults(); },
    set: function (p) { P = p; },
    drop: function (note) { return 0; },
    shake: function () {},
    clearKeys: function () {},
    step: function () { t++; },
    advance: function (ms) { t += ms; },
    gridTick: function () {},
    pop: function () { return null; },   /* null or {note, velocity, gate_ms, wall, ball, is_key, pan, t_ms} */
    view: function () {                  /* same fields as bn_view_t; ball[] has 8 entries with .active */
      return { angle: 0, sides: P.sides, size: 0.85, vx: [], vy: [], wall_flash: [], wall_note: [], shake: 0,
               n_balls: 0, ball: [] };
    },
    timeMs: function () { return t; }
  };
  root.Bounce = Bounce;
  if (typeof module !== 'undefined' && module.exports) module.exports = Bounce;
})(typeof window !== 'undefined' ? window : globalThis);
