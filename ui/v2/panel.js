/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 * Copyright (C) 2026 Mark Gutierrez.
 *
 * Murmuration 2, browser version: the drawn FM-1 front panel (layout as v1's, from fm1-emu's panel.rs:
 * 1280 x 820 units) with its 240 x 240 screen in the middle. Drawn at the window's real pixel density.
 * Classic script: window.Panel. The page (app.js) gives it handlers and a state to draw.
 *   Panel.init(canvas, { turn(enc, steps), button(name, 'down'|'up'), key(n, 'down'|'up') })
 *   Panel.draw(lcdCanvas, state)   state: { enc: [{name, sub, norm}] x 7, vol, leds: {NAME: 0..1}, keys: Float32Array(27) }
 */
(function (root) {
  'use strict';
  var UW = 1280, UH = 820;
  /* [label, x, y, radius] : SELECT, PRESETS, ALGORITHM, KNOB1..4 */
  var ENCS = [['SELECT', 250, 135, 44], ['PRESETS', 110, 295, 44], ['ALGORITHM', 250, 295, 44],
    ['KNOB1', 935, 120, 36], ['KNOB2', 1027, 120, 36], ['KNOB3', 1119, 120, 36], ['KNOB4', 1211, 120, 36]];
  var POT = [110, 135, 44];
  var BTNS = [['OCT-', 62, 398, 112, 44], ['OCT+', 186, 398, 112, 44]];
  [['FX', 'SCL', 'ENV', 'LFO', 'EDIT', 'GLO'], ['HOME', 'SAVE', 'ARP', 'SEQ', 'PLAY', 'REC']].forEach(function (row, r) {
    row.forEach(function (n, i) { BTNS.push([n, 906 + i * 58, 232 + r * 76, 50, 64]); });
  });
  var KEYS = [], WHITES = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26];
  WHITES.forEach(function (n, i) { KEYS.push({ n: n, x: 61 + i * 73, y: 680, w: 62, h: 106, b: false }); });
  [[1, 0], [3, 1], [5, 2], [8, 4], [10, 5], [13, 7], [15, 8], [17, 9], [20, 11], [22, 12], [25, 14]].forEach(function (p) {
    var c = 61 + (p[1] + 1) * 73 - 5; KEYS.push({ n: p[0], x: c - 31, y: 574, w: 62, h: 94, b: true });
  });
  var LCD = [370, 42, 480, 480];
  var AMBER = [242, 163, 58], GREEN = [98, 211, 110], GOLD = [255, 210, 122];
  var rgb = function (c, a) { return 'rgba(' + (c[0] | 0) + ',' + (c[1] | 0) + ',' + (c[2] | 0) + ',' + (a === undefined ? 1 : a) + ')'; };
  var mix = function (a, b, t) { return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]; };
  function rr(c, x, y, w, h, r) { c.beginPath(); if (c.roundRect) c.roundRect(x, y, w, h, r); else c.rect(x, y, w, h); }

  var P = { ENCS: ENCS, BTNS: BTNS, KEYS: KEYS, LCD: LCD, glow: new Float32Array(7), flash: {} };
  var cv = null, cx = null, base = null, bx = null, scale = 1, baseKey = '', H = null;

  function size() {
    var r = cv.getBoundingClientRect(), dpr = Math.min(2, root.devicePixelRatio || 1);
    var w = Math.max(320, Math.round((r.width || 900) * dpr));
    if (cv.width !== w) { cv.width = w; cv.height = Math.round(w * UH / UW); base.width = cv.width; base.height = cv.height; baseKey = ''; }
    scale = cv.width / UW;
  }
  function knobBody(c, x, y, r) {
    c.fillStyle = '#2a2b2e'; c.beginPath(); c.arc(x, y, r + 3, 0, 7); c.fill();
    for (var i = 0; i < 36; i++) {
      var a0 = i / 36 * 6.283; c.strokeStyle = i % 2 ? '#1c1d20' : '#3a3b40'; c.lineWidth = 3; c.beginPath();
      c.moveTo(x + Math.cos(a0) * (r - 2), y + Math.sin(a0) * (r - 2)); c.lineTo(x + Math.cos(a0) * (r + 2), y + Math.sin(a0) * (r + 2)); c.stroke();
    }
    var g = c.createRadialGradient(x - r * 0.3, y - r * 0.4, 2, x, y, r * 0.85); g.addColorStop(0, '#5a5c62'); g.addColorStop(1, '#2c2d31');
    c.fillStyle = g; c.beginPath(); c.arc(x, y, r * 0.8, 0, 7); c.fill();
  }
  function drawBase(st) {
    var c = bx; c.setTransform(scale, 0, 0, scale, 0, 0);
    c.clearRect(0, 0, UW, UH);
    var g = c.createLinearGradient(0, 0, 0, UH); g.addColorStop(0, '#5e6166'); g.addColorStop(1, '#4a4d52');
    c.fillStyle = g; rr(c, 8, 8, 1264, 804, 34); c.fill();
    c.fillStyle = '#2b2c2f'; rr(c, 30, 548, 1220, 256, 20); c.fill(); rr(c, 40, 382, 280, 76, 14); c.fill(); rr(c, 890, 214, 368, 170, 16); c.fill();
    c.fillStyle = '#0b0c0e'; rr(c, LCD[0] - 16, LCD[1] - 14, LCD[2] + 32, LCD[3] + 28, 22); c.fill();
    c.textAlign = 'center'; c.textBaseline = 'alphabetic';
    ENCS.forEach(function (e, i) {
      c.fillStyle = '#c9c6bd'; c.font = '600 15px -apple-system,sans-serif'; c.fillText(e[0], e[1], e[2] - e[3] - 30);
      c.fillStyle = '#f0d9a8'; c.font = '700 ' + (st.enc[i].name.length > 8 && i >= 3 ? 10.5 : 13) + 'px -apple-system,sans-serif'; c.fillText(st.enc[i].name, e[1], e[2] - e[3] - 12);
      knobBody(c, e[1], e[2], e[3]);
    });
    c.fillStyle = '#c9c6bd'; c.font = '600 15px -apple-system,sans-serif'; c.fillText('MASTER', POT[0], POT[1] - POT[2] - 14);
    knobBody(c, POT[0], POT[1], POT[2]);
    c.font = '600 10px ui-monospace,Menlo,monospace'; c.fillStyle = '#8d8b85'; c.fillText('FM-1   MURMURATION 2', 640, 540);
    var SUB = { FX: 'fx', SCL: 'scale', ENV: 'env', LFO: 'lfo', EDIT: '', GLO: '', HOME: 'bounce', SAVE: 'hold: clear', ARP: '', SEQ: '', PLAY: 'play', REC: 'shake' };
    c.font = '600 10px -apple-system,sans-serif'; c.fillStyle = '#d8cfbd';
    BTNS.forEach(function (b) { if (SUB[b[0]]) c.fillText(SUB[b[0]], b[1] + b[3] / 2, b[2] + b[4] + 9); });
  }
  function pointer(c, x, y, r, v, glowA) {
    if (glowA > 0.02) {
      var gg = c.createRadialGradient(x, y, r * 0.8, x, y, r + 16); gg.addColorStop(0, rgb(GOLD, 0.55 * glowA)); gg.addColorStop(1, rgb(GOLD, 0));
      c.fillStyle = gg; c.beginPath(); c.arc(x, y, r + 16, 0, 7); c.fill();
    }
    var a = (-135 + 270 * v - 90) * Math.PI / 180; c.strokeStyle = '#f4f2ec'; c.lineWidth = 4; c.lineCap = 'round';
    c.beginPath(); c.moveTo(x + Math.cos(a) * r * 0.3, y + Math.sin(a) * r * 0.3); c.lineTo(x + Math.cos(a) * r * 0.75, y + Math.sin(a) * r * 0.75); c.stroke();
  }

  P.draw = function (lcd, st, dt) {
    if (!cv) return;
    size();
    var key = st.enc.map(function (e) { return e.name; }).join('|') + cv.width;
    if (key !== baseKey) { baseKey = key; drawBase(st); }
    var c = cx; c.setTransform(1, 0, 0, 1, 0, 0);
    c.drawImage(base, 0, 0);
    c.setTransform(scale, 0, 0, scale, 0, 0);
    c.imageSmoothingEnabled = false; c.drawImage(lcd, LCD[0], LCD[1], LCD[2], LCD[3]); c.imageSmoothingEnabled = true;
    ENCS.forEach(function (e, i) { P.glow[i] *= Math.exp(-dt * 2.5); pointer(c, e[1], e[2], e[3], st.enc[i].norm, P.glow[i]); });
    pointer(c, POT[0], POT[1], POT[2], st.vol, 0);
    c.textAlign = 'center'; c.textBaseline = 'middle';
    BTNS.forEach(function (b) {
      var n = b[0], x = b[1], y = b[2], w = b[3], h = b[4];
      var fl = P.flash[n] || 0; P.flash[n] = fl * Math.exp(-dt * 5);
      var l = Math.min(1, (st.leds[n] || 0) + fl), tint = n === 'PLAY' ? GREEN : AMBER;
      if (l > 0.05) { c.fillStyle = rgb(tint, 0.25 * l); rr(c, x - 4, y - 4, w + 8, h + 8, 12); c.fill(); }
      var g = c.createLinearGradient(0, y, 0, y + h); g.addColorStop(0, rgb(mix([75, 78, 84], tint, l * 0.85))); g.addColorStop(1, rgb(mix([59, 61, 66], tint, l * 0.7)));
      c.fillStyle = g; rr(c, x, y, w, h, 9); c.fill();
      c.fillStyle = l > 0.5 ? '#2a1a03' : '#9c9a94'; c.font = '600 ' + (w > 60 ? 15 : 12) + 'px -apple-system,sans-serif'; c.fillText(n, x + w / 2, y + h / 2);
    });
    KEYS.forEach(function (k) {
      var l = Math.min(1, st.keys[k.n] || 0);
      if (l > 0.3) { c.fillStyle = rgb(AMBER, 0.22 * l); rr(c, k.x - 6, k.y - 6, k.w + 12, k.h + 12, k.w / 2 + 6); c.fill(); }
      var g = c.createLinearGradient(0, k.y, 0, k.y + k.h); g.addColorStop(0, rgb(mix([106, 85, 87], AMBER, l * 0.75))); g.addColorStop(1, rgb(mix([79, 63, 66], AMBER, l * 0.6)));
      c.fillStyle = g; rr(c, k.x, k.y, k.w, k.h, k.w / 2); c.fill();
      c.strokeStyle = rgb(mix([143, 124, 126], [255, 226, 176], l)); c.lineWidth = 4; c.lineCap = 'round';
      c.beginPath(); c.moveTo(k.x + k.w / 2, k.y + 18); c.lineTo(k.x + k.w / 2, k.y + k.h - 18); c.stroke();
      if (st.keyLabels && st.keyLabels[k.n]) {
        c.fillStyle = l > 0.5 ? '#2a1a03' : 'rgba(240,225,200,.75)'; c.font = '700 15px ui-monospace,Menlo,monospace';
        c.fillText(st.keyLabels[k.n], k.x + k.w / 2, k.y + k.h - (k.b ? 14 : 16) + (k.b ? 0 : 0) + 6);
      }
    });
  };

  function hit(mx, my) {
    for (var i = 0; i < ENCS.length; i++) { var e = ENCS[i]; if (Math.hypot(mx - e[1], my - e[2]) < e[3] + 10) return { enc: i }; }
    if (Math.hypot(mx - POT[0], my - POT[1]) < POT[2] + 10) return { pot: 1 };
    for (var b = 0; b < BTNS.length; b++) { var B = BTNS[b]; if (mx >= B[1] && mx < B[1] + B[3] && my >= B[2] && my < B[2] + B[4]) return { btn: B[0] }; }
    for (var pass = 0; pass < 2; pass++) for (var k = 0; k < KEYS.length; k++) {
      var K = KEYS[k]; if (K.b !== (pass === 0)) continue;
      if (mx >= K.x && mx < K.x + K.w && my >= K.y && my < K.y + K.h) return { key: K.n };
    }
    return null;
  }
  P.hit = hit;

  P.init = function (canvas, handlers) {
    cv = canvas; cx = cv.getContext('2d'); H = handlers;
    base = document.createElement('canvas'); bx = base.getContext('2d');
    size();
    var pos = function (ev) { var r = cv.getBoundingClientRect(); return [(ev.clientX - r.left) / r.width * UW, (ev.clientY - r.top) / r.height * UH]; };
    var drag = null, held = null;
    cv.addEventListener('pointerdown', function (ev) {
      var p = pos(ev), h = hit(p[0], p[1]); if (!h) return;
      ev.preventDefault();
      if (h.enc != null || h.pot) { drag = { enc: h.pot ? 'pot' : h.enc, y: ev.clientY, acc: 0 }; cv.setPointerCapture(ev.pointerId); return; }
      if (h.btn) { P.flash[h.btn] = 0.9; held = { btn: h.btn }; H.button(h.btn, 'down'); cv.setPointerCapture(ev.pointerId); }
      if (h.key != null) { held = { key: h.key }; H.key(h.key, 'down'); cv.setPointerCapture(ev.pointerId); }
    });
    cv.addEventListener('pointermove', function (ev) {
      if (!drag) return;
      var d = (drag.y - ev.clientY); drag.y = ev.clientY;
      H.turn(drag.enc, d / 120);
      if (drag.enc !== 'pot') P.glow[drag.enc] = 1;
    });
    var up = function () {
      drag = null;
      if (held && held.btn) H.button(held.btn, 'up');
      if (held && held.key != null) H.key(held.key, 'up');
      held = null;
    };
    cv.addEventListener('pointerup', up); cv.addEventListener('pointercancel', up);
    cv.addEventListener('wheel', function (ev) {
      var p = pos(ev), h = hit(p[0], p[1]);
      if (h && (h.enc != null || h.pot)) { ev.preventDefault(); H.turn(h.pot ? 'pot' : h.enc, -ev.deltaY / 500); if (!h.pot) P.glow[h.enc] = 1; }
    }, { passive: false });
    cv.addEventListener('mousemove', function (ev) {
      var p = pos(ev), h = hit(p[0], p[1]); cv.style.cursor = h ? (h.enc != null || h.pot ? 'ns-resize' : 'pointer') : 'default';
    });
  };
  root.Panel = P;
})(typeof window !== 'undefined' ? window : globalThis);
