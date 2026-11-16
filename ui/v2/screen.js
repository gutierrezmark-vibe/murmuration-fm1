/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 * Copyright (C) 2026 Mark Gutierrez.
 *
 * Murmuration 2, browser version: the FM-1's 240 x 240 bounce screen (spec plan/v2-bounce.md, "The screen").
 * Night sky: faint stars, the spinning shape as thin pale lines, a struck wall flashes gold with its note name,
 * glowing balls with short trails (key balls warm, wall balls cool; size = octave), a knob row along the bottom,
 * a state line at the top. Draws a Bounce.view() snapshot. Classic script: window.Screen240.
 */
(function (root) {
  'use strict';
  var W = 240, CX = 120, CY = 106, PR = 86;           // play area: centre and radius in pixels
  var C = {
    ground: '#060a1c', label: '#9ccfff', gold: '#ffd27a', violet: '#7d73b8', dim: '#3b3770',
    line: 'rgba(196,218,255,0.55)'
  };
  var WALL_COLS = ['#7fdcff', '#8fb8ff', '#a99cff', '#8ff0d0', '#cfe8ff', '#c7a6ff', '#6fe0e0', '#6aa8ff'];
  var KEY_COLS = ['#ffd27a', '#ff9a7a', '#ff8fb8', '#ffb35c', '#ffc89a', '#ff7fa0', '#ffe08a', '#ff9f5a'];
  var NOTE = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  var hexA = function (h, a) {
    return 'rgba(' + parseInt(h.slice(1, 3), 16) + ',' + parseInt(h.slice(3, 5), 16) + ',' + parseInt(h.slice(5, 7), 16) + ',' + a + ')';
  };
  /* the stars: fixed, from a seed */
  var STARS = [];
  (function () {
    var s = 20261116;
    var r = function () { s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; };
    for (var i = 0; i < 80; i++) STARS.push({ x: r() * W, y: r() * 196, a: 0.12 + r() * 0.4, f: 0.3 + r() * 1.4, ph: r() * 6.3, big: r() < 0.08 });
  })();
  var FONT = '-apple-system,BlinkMacSystemFont,"Helvetica Neue",Arial,sans-serif';

  function draw(x, v, info) {
    var t = info.t || 0, i, k;
    x.globalCompositeOperation = 'source-over';
    x.globalAlpha = 1;
    x.fillStyle = C.ground; x.fillRect(0, 0, W, W);
    /* a soft glow behind the shape */
    var g = x.createRadialGradient(CX, CY + 20, 10, CX, CY, PR + 30);
    g.addColorStop(0, 'rgba(40,52,120,0.55)'); g.addColorStop(1, 'rgba(6,10,28,0)');
    x.fillStyle = g; x.fillRect(0, 0, W, 200);
    /* stars */
    for (i = 0; i < STARS.length; i++) {
      var st = STARS[i], a = st.a * (0.7 + 0.3 * Math.sin(t * st.f + st.ph));
      x.fillStyle = 'rgba(210,225,255,' + a.toFixed(3) + ')';
      x.fillRect(st.x | 0, st.y | 0, st.big ? 2 : 1, st.big ? 2 : 1);
    }
    if (v && v.sides) {
      var n = v.sides;
      /* the shape */
      x.lineCap = 'round'; x.lineJoin = 'round';
      x.strokeStyle = C.line; x.lineWidth = 1;
      x.beginPath();
      for (k = 0; k <= n; k++) { var px = CX + v.vx[k] * PR, py = CY + v.vy[k] * PR; if (k) x.lineTo(px, py); else x.moveTo(px, py); }
      x.stroke();
      /* struck walls: gold, fading, with their note name */
      x.font = '700 8px ' + FONT; x.textAlign = 'center'; x.textBaseline = 'middle';
      for (k = 0; k < n; k++) {
        var fl = v.wall_flash[k] || 0; if (fl < 0.02) continue;
        var ax = CX + v.vx[k] * PR, ay = CY + v.vy[k] * PR, bx = CX + v.vx[k + 1] * PR, by = CY + v.vy[k + 1] * PR;
        x.globalCompositeOperation = 'lighter';
        x.strokeStyle = hexA(C.gold, 0.25 * fl); x.lineWidth = 5; x.beginPath(); x.moveTo(ax, ay); x.lineTo(bx, by); x.stroke();
        x.strokeStyle = hexA(C.gold, 0.9 * fl); x.lineWidth = 1.6; x.beginPath(); x.moveTo(ax, ay); x.lineTo(bx, by); x.stroke();
        x.globalCompositeOperation = 'source-over';
        var mx = (ax + bx) / 2, my = (ay + by) / 2, dx = CX - mx, dy = CY - my, dl = Math.sqrt(dx * dx + dy * dy) || 1;
        x.fillStyle = hexA(C.gold, Math.min(1, fl * 1.6));
        x.fillText(NOTE[(v.wall_note[k] || 0) % 12], mx + dx / dl * 9, my + dy / dl * 9);
      }
      /* balls: trails, glow, core */
      x.globalCompositeOperation = 'lighter';
      for (i = 0; i < v.ball.length; i++) {
        var b = v.ball[i]; if (!b || !b.active) continue;
        var col = b.is_key ? KEY_COLS[b.colour & 7] : WALL_COLS[b.colour & 7];
        var rp = Math.max(2, b.r * PR), bxp = CX + b.x * PR, byp = CY + b.y * PR, gl = b.glow || 0;
        for (k = 1; k < b.trail_n; k++) {
          var f = 1 - k / (b.trail_n + 1);
          x.fillStyle = hexA(col, 0.22 * f);
          x.beginPath(); x.arc(CX + b.tx[k] * PR, CY + b.ty[k] * PR, rp * (0.4 + 0.5 * f), 0, 6.283); x.fill();
        }
        var gg = x.createRadialGradient(bxp, byp, 0, bxp, byp, rp * (2.6 + 1.4 * gl));
        gg.addColorStop(0, hexA(col, 0.35 + 0.45 * gl)); gg.addColorStop(1, hexA(col, 0));
        x.fillStyle = gg; x.beginPath(); x.arc(bxp, byp, rp * (2.6 + 1.4 * gl), 0, 6.283); x.fill();
        x.fillStyle = hexA(col, 0.95); x.beginPath(); x.arc(bxp, byp, rp, 0, 6.283); x.fill();
        x.fillStyle = 'rgba(255,255,255,' + (0.35 + 0.5 * gl).toFixed(3) + ')';
        x.beginPath(); x.arc(bxp - rp * 0.25, byp - rp * 0.25, rp * 0.45, 0, 6.283); x.fill();
      }
      x.globalCompositeOperation = 'source-over';
    }
    /* state line */
    x.textBaseline = 'middle'; x.textAlign = 'left'; x.font = '700 9px ' + FONT;
    x.fillStyle = info.playing ? C.gold : C.violet; x.fillText(info.playing ? 'BOUNCE' : 'STOPPED', 5, 9);
    var xx = 5 + x.measureText(info.playing ? 'BOUNCE' : 'STOPPED').width + 6;
    x.font = '600 9px ' + FONT; x.fillStyle = C.label;
    x.fillText(info.sound || '', xx, 9);
    x.textAlign = 'right';
    var right = (info.quant ? Math.round(info.bpm) + ' BPM  ' : '') + (info.scale || '');
    x.fillStyle = C.label; x.fillText(right, 235, 9);
    if (info.page && info.page !== 'HOME') {
      x.textAlign = 'center'; x.font = '700 8px ' + FONT; x.fillStyle = C.gold; x.fillText(info.page, CX, 192);
    }
    /* knob row */
    var ks = info.knobs || [];
    for (i = 0; i < 4; i++) {
      var kn = ks[i], kx = 30 + i * 60, ky = 219;
      if (!kn) continue;
      x.textAlign = 'center';
      x.font = '700 7px ' + FONT; x.fillStyle = kn.hot ? C.gold : C.label; x.fillText(kn.label, kx, 203);
      x.lineCap = 'round'; x.lineWidth = 2.2;
      var a0 = Math.PI * 0.75, a1 = Math.PI * 2.25;
      x.strokeStyle = C.dim; x.beginPath(); x.arc(kx, ky, 8, a0, a1); x.stroke();
      var nv = Math.max(0, Math.min(1, kn.norm));
      x.strokeStyle = C.gold; x.beginPath();
      if (kn.bipolar) { var am = Math.PI * 1.5, av = a0 + (a1 - a0) * nv; x.arc(kx, ky, 8, Math.min(am, av), Math.max(am, av)); }
      else x.arc(kx, ky, 8, a0, a0 + (a1 - a0) * Math.max(0.001, nv));
      x.stroke();
      x.font = '600 8px ' + FONT; x.fillStyle = C.gold; x.fillText(kn.text, kx, 235);
    }
    /* SHAKE flash */
    if (v && v.shake > 0.01) { x.fillStyle = 'rgba(255,236,190,' + (v.shake * 0.28).toFixed(3) + ')'; x.fillRect(0, 0, W, W); }
    if (info.hint) {
      x.fillStyle = 'rgba(6,10,28,0.72)'; x.fillRect(30, 92, 180, 30);
      x.strokeStyle = hexA(C.gold, 0.6); x.lineWidth = 1; x.strokeRect(30.5, 92.5, 179, 29);
      x.textAlign = 'center'; x.font = '700 10px ' + FONT; x.fillStyle = C.gold; x.fillText(info.hint, CX, 107.5);
    }
  }
  root.Screen240 = { draw: draw, NOTE: NOTE, WALL_COLS: WALL_COLS, KEY_COLS: KEY_COLS, C: C };
})(typeof window !== 'undefined' ? window : globalThis);
