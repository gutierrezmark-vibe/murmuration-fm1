/* Murmuration device twin: the real FM-1 front panel (layout from fm1-emu's panel.rs) with a live 240x240
 * screen and all 41 LEDs. The screen follows ui/design-concept.md Part 5:
 *   header (MURMUR + tempo + state badge) | mini sky | motif bars | lock bar | knob pop-up.
 * Controls use the agreed names: KNOB1 Settle, KNOB2 Slip, KNOB3 Grow, KNOB4 Wind, SELECT Harmony,
 * PRESETS Seed, ALGORITHM Birds, GLO + KNOB1 Altitude, GLO + KNOB2 Spin.
 * Buttons: tap FX = Effects page, hold FX = Scatter!, HOME = Sky, ARP = Birds page, ENV/LFO = Voice,
 * EDIT = Layers, PLAY = start/stop, REC = hold the motif, SCL = next scale, SEQ = next preset, GLO = shift.
 */
(function () {
  'use strict';
  var P = window.MP = {};
  var rgb = function (c, a) { return 'rgba(' + (c[0] | 0) + ',' + (c[1] | 0) + ',' + (c[2] | 0) + ',' + (a === undefined ? 1 : a) + ')'; };
  var hex = MS.hex, mix = MS.mix;

  /* ---- real panel geometry (1280 x 820 units) ---- [label, x, y, radius, control, control with GLO held] */
  var ENCS = [['SELECT', 250, 135, 44, 'harmony'], ['PRESETS', 110, 295, 44, 'seed'], ['ALGORITHM', 250, 295, 44, 'birds'],
    ['KNOB1', 935, 120, 36, 'settle', 'altitude'], ['KNOB2', 1027, 120, 36, 'slip', 'spin'], ['KNOB3', 1119, 120, 36, 'grow'], ['KNOB4', 1211, 120, 36, 'wind']];
  var POT = [110, 135, 44];
  var BTNS = [['OCT-', 0, 62, 398, 112, 44], ['OCT+', 1, 186, 398, 112, 44]];
  [['FX', 'SCL', 'ENV', 'LFO', 'EDIT', 'GLO'], ['HOME', 'SAVE', 'ARP', 'SEQ', 'PLAY', 'REC']].forEach(function (row, r) {
    row.forEach(function (n, i) { BTNS.push([n, 2 + r * 6 + i, 906 + i * 58, 232 + r * 76, 50, 64]); });
  });
  var KEYS = [], whites = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26];
  whites.forEach(function (n, i) { KEYS.push({ n: n, x: 61 + i * 73, y: 680, w: 62, h: 106, b: false }); });
  [[1, 0], [3, 1], [5, 2], [8, 4], [10, 5], [13, 7], [15, 8], [17, 9], [20, 11], [22, 12], [25, 14]].forEach(function (p) {
    var c = 61 + (p[1] + 1) * 73 - 5; KEYS.push({ n: p[0], x: c - 31, y: 574, w: 62, h: 94, b: true });
  });
  var LCD = [370, 42, 480, 480];
  P.ENCS = ENCS; P.BTN = { FX: 2, SCL: 3, ENV: 4, LFO: 5, EDIT: 6, GLO: 7, HOME: 8, SAVE: 9, ARP: 10, SEQ: 11, PLAY: 12, REC: 13 };
  P.glo = false;            // GLO latched: KNOB1 = Altitude, KNOB2 = Spin
  P.octave = 0;             // OCT-/OCT+ shift the 27 keys by octaves

  var keyLed = new Float32Array(27), keyHit = new Float32Array(27), btnLed = new Float32Array(14), flashBtn = new Float32Array(14);
  var lcd = document.createElement('canvas'); lcd.width = 240; lcd.height = 240; lcd.className = 'lcd'; lcd.setAttribute('aria-label', 'FM-1 screen, 240 by 240 pixels');
  var lx = lcd.getContext('2d');
  var panel = document.createElement('canvas'); panel.width = 1280; panel.height = 820; panel.className = 'panel'; panel.title = 'Click to open the full-size FM-1 panel';
  var px = panel.getContext('2d');
  var dev = document.getElementById('device');
  dev.innerHTML = '<div class="lcdwrap"></div><div class="panelwrap"></div>';
  dev.querySelector('.lcdwrap').appendChild(lcd); dev.querySelector('.panelwrap').appendChild(panel);
  var overlay = { t: 0, name: '', val: '', v: 0 };
  /* the knob pop-up: name, big value word and a bar, for 1.6 s */
  P.touch = function (name, val, v) { overlay = { t: 1.6, name: name, val: val, v: v }; };

  var STATE_BADGE = ['WANDER', 'FLOCK', 'MOTIF', 'SCATTER'];
  function drawLCD(view, dt) {
    var C = MS.cur, st = view.state, x = lx;
    x.globalCompositeOperation = 'source-over';
    x.fillStyle = '#04050D'; x.fillRect(0, 0, 240, 240);
    /* header, y 0..24 */
    x.textBaseline = 'middle'; x.textAlign = 'left';
    x.fillStyle = rgb(C.p); x.font = '700 11px -apple-system,BlinkMacSystemFont,sans-serif'; x.fillText('MURMUR', 8, 12);
    x.fillStyle = '#A3AED3'; x.font = '600 10px ui-rounded,-apple-system,sans-serif'; x.fillText(M.v.spin + ' BPM', 66, 12.5);
    if (P.glo) { x.fillStyle = '#FFD66B'; x.fillText('GLO', 118, 12.5); }
    if (M.hold) { x.fillStyle = '#FFD66B'; x.fillText('HOLD', P.glo ? 142 : 118, 12.5); }
    var sn = M.running ? STATE_BADGE[st] : 'PAUSED';
    x.font = '700 10px -apple-system,sans-serif'; var w = x.measureText(sn).width + 14;
    x.fillStyle = rgb(C.p, 0.22); x.fillRect(240 - 8 - w, 4, w, 16);
    x.fillStyle = rgb(C.h); x.textAlign = 'center'; x.fillText(sn, 240 - 8 - w / 2, 12.5);
    /* mini sky, y 26..176: same picture as the big sky (time left to right, height = pitch) */
    var sx = 4, sy = 26, sw = 232, sh = 150;
    var g = x.createLinearGradient(0, sy, 0, sy + sh); g.addColorStop(0, '#04050D'); g.addColorStop(1, rgb(C.g)); x.fillStyle = g; x.fillRect(sx, sy, sw, sh);
    var X = function (u) { return sx + u * sw; }, Y = function (v) { return sy + 3 + (1 - v) * (sh - 6); };
    for (var s = 0; s < M.C.NOTE_SPAN; s += 12) { x.fillStyle = rgb(C.p, 0.35); x.fillRect(sx, Y(M.yOfNote(s)) | 0, sw, 1); }
    x.fillStyle = 'rgba(255,205,140,.55)'; x.fillRect(X(view.phase) | 0, sy, 1, sh);            // the dawn line
    x.globalCompositeOperation = 'lighter';
    if (st === 2 || st === 1) {                                                                  // constellation
      var a = st === 2 ? 1 : 0.35, first = true;
      x.strokeStyle = rgb(C.h, 0.6 * a); x.lineWidth = 1; x.beginPath();
      for (var k = 0; k < view.steps; k++) {
        var m = view.mem[k];
        if (!m.on || m.owner < 0 || !view.birds[m.owner].alive || view.birds[m.owner].home !== k) continue;
        var cx0 = X(k / view.steps), cy0 = Y(m.y);
        if (first) x.moveTo(cx0, cy0); else x.lineTo(cx0, cy0); first = false;
      }
      x.stroke();
    }
    view.birds.forEach(function (b, i) {
      if (!b.alive) return;
      var bx = X(b.x), by = Y(b.y), f = P.flash[i], c = mix(C.p, C.h, f), sz = (b.gen > 0 ? 2 : 3) + f * 2;
      x.fillStyle = rgb(c, 0.25); x.fillRect(bx - sz, by - sz, sz * 2, sz * 2);
      x.fillStyle = rgb(mix(c, [255, 255, 255], 0.4)); x.fillRect(bx - sz / 2, by - sz / 2, sz, sz);
    });
    x.globalCompositeOperation = 'source-over';
    /* motif bars, y 182..226: 16 steps, height = pitch, brightness = how long the note has stayed */
    var n = view.steps, gap = 2, bw = (224 - (n - 1) * gap) / n, by0 = 184, bh = 36;
    var play = Math.floor(view.phase * n) % n;
    for (var j = 0; j < n; j++) {
      var mm = view.mem[j], X0 = 8 + j * (bw + gap);
      x.fillStyle = 'rgba(255,255,255,.06)'; x.fillRect(X0, by0, bw, bh);
      if (mm.on) {
        var col = hex(M.NOTE_COLORS[mm.midi % 12]), hh = 4 + (mm.note / (M.C.NOTE_SPAN - 1)) * (bh - 6), conf = Math.min(1, M.slotAge[j] / 4);
        x.fillStyle = rgb(col, 0.35 + 0.65 * conf); x.fillRect(X0, by0 + bh - hh, bw, hh);
      }
      if (j === play) { x.fillStyle = 'rgba(255,255,255,.85)'; x.fillRect(X0, by0 - 3, bw, 2); }
      if (M.hold && mm.on) { x.fillStyle = '#EEF2FF'; x.fillRect(X0 + bw / 2 - 2, by0 + bh + 2, 4, 2); }
    }
    /* lock bar, y 232..235 */
    x.fillStyle = 'rgba(255,255,255,.08)'; x.fillRect(8, 232, 224, 3);
    x.fillStyle = rgb(C.p); x.fillRect(8, 232, 224 * P.lockShown, 3);
    /* knob pop-up */
    if (overlay.t > 0) {
      overlay.t -= dt; var al = Math.min(1, overlay.t * 3);
      x.fillStyle = 'rgba(4,5,13,' + (0.84 * al) + ')'; x.fillRect(20, 50, 200, 110);
      x.strokeStyle = rgb(C.p, al); x.strokeRect(20.5, 50.5, 199, 109);
      x.textAlign = 'center'; x.fillStyle = rgb(C.p, al); x.font = '700 11px -apple-system,sans-serif'; x.fillText(overlay.name.toUpperCase(), 120, 68);
      x.fillStyle = 'rgba(238,242,255,' + al + ')'; x.font = '600 24px ui-rounded,-apple-system,sans-serif'; x.fillText(overlay.val, 120, 100);
      x.fillStyle = 'rgba(255,255,255,.1)'; x.fillRect(40, 132, 160, 6); x.fillStyle = rgb(C.h, al); x.fillRect(40, 132, 160 * overlay.v, 6);
    }
  }
  P.flash = new Float32Array(M.E.MAX_BIRDS);
  P.lockShown = 0;

  /* ---- panel drawing ---- */
  function rr(c, x, y, w, h, r) { c.beginPath(); if (c.roundRect) c.roundRect(x, y, w, h, r); else c.rect(x, y, w, h); }
  var base = document.createElement('canvas'); base.width = 1280; base.height = 820;
  function drawBase() {
    var c = base.getContext('2d');
    c.clearRect(0, 0, 1280, 820);
    c.fillStyle = '#18191b'; c.fillRect(0, 0, 1280, 820);
    var g = c.createLinearGradient(0, 0, 0, 820); g.addColorStop(0, '#5e6166'); g.addColorStop(1, '#4a4d52'); c.fillStyle = g; rr(c, 8, 8, 1264, 804, 34); c.fill();
    c.fillStyle = '#2b2c2f'; rr(c, 30, 548, 1220, 256, 20); c.fill(); rr(c, 40, 382, 280, 76, 14); c.fill(); rr(c, 890, 214, 368, 170, 16); c.fill();
    c.fillStyle = '#0b0c0e'; rr(c, LCD[0] - 16, LCD[1] - 14, LCD[2] + 32, LCD[3] + 28, 22); c.fill();
    c.textAlign = 'center';
    ENCS.forEach(function (e) {
      c.fillStyle = '#c9c6bd'; c.font = '600 15px -apple-system,sans-serif'; c.fillText(e[0], e[1], e[2] - e[3] - 30);
      c.fillStyle = '#f0d9a8'; c.font = '700 13px -apple-system,sans-serif';
      var name = M.CONTROLS[P.glo && e[5] ? e[5] : e[4]].name.toUpperCase();
      c.fillText(name, e[1], e[2] - e[3] - 12);
    });
    c.fillStyle = '#c9c6bd'; c.font = '600 15px -apple-system,sans-serif'; c.fillText('MASTER', POT[0], POT[1] - POT[2] - 14);
    c.font = '600 10px ui-monospace,Menlo,monospace'; c.fillStyle = '#8d8b85'; c.fillText('FM-1   MURMURATION', 640, 540);
    /* what the buttons do in Murmur, in small print under each */
    var SUB = { FX: 'FX · hold!', SCL: 'scale', ENV: 'voice', LFO: 'voice', EDIT: 'layers', GLO: 'shift', HOME: 'sky', SAVE: '', ARP: 'birds', SEQ: 'preset', PLAY: '', REC: 'hold' };
    c.font = '600 10px -apple-system,sans-serif'; c.fillStyle = '#d8cfbd';
    BTNS.forEach(function (b) { if (SUB[b[0]]) c.fillText(SUB[b[0]], b[2] + b[4] / 2, b[3] + b[5] + 9); });
  }
  P.redrawBase = drawBase;
  drawBase();
  function knob(c, x, y, r, v, glowA, col) {
    if (glowA > 0) { var gg = c.createRadialGradient(x, y, r * 0.8, x, y, r + 16); gg.addColorStop(0, rgb(col, 0.6 * glowA)); gg.addColorStop(1, rgb(col, 0)); c.fillStyle = gg; c.beginPath(); c.arc(x, y, r + 16, 0, 7); c.fill(); }
    c.fillStyle = '#2a2b2e'; c.beginPath(); c.arc(x, y, r + 3, 0, 7); c.fill();
    for (var i = 0; i < 36; i++) { var a0 = i / 36 * 6.283; c.strokeStyle = i % 2 ? '#1c1d20' : '#3a3b40'; c.lineWidth = 3; c.beginPath(); c.moveTo(x + Math.cos(a0) * (r - 2), y + Math.sin(a0) * (r - 2)); c.lineTo(x + Math.cos(a0) * (r + 2), y + Math.sin(a0) * (r + 2)); c.stroke(); }
    var g = c.createRadialGradient(x - r * 0.3, y - r * 0.4, 2, x, y, r * 0.85); g.addColorStop(0, '#5a5c62'); g.addColorStop(1, '#2c2d31'); c.fillStyle = g; c.beginPath(); c.arc(x, y, r * 0.8, 0, 7); c.fill();
    var a = (-135 + 270 * v - 90) * Math.PI / 180; c.strokeStyle = '#f4f2ec'; c.lineWidth = 4; c.lineCap = 'round';
    c.beginPath(); c.moveTo(x + Math.cos(a) * r * 0.3, y + Math.sin(a) * r * 0.3); c.lineTo(x + Math.cos(a) * r * 0.75, y + Math.sin(a) * r * 0.75); c.stroke();
  }
  var AMBER = [242, 163, 58], GREEN = [98, 211, 110];
  P.encGlow = new Float32Array(7);
  P.ctlOf = function (i) { var e = ENCS[i]; return P.glo && e[5] ? e[5] : e[4]; };
  P.val = function (k) { var c = M.CONTROLS[k]; return (M.v[k] - c.min) / (c.max - c.min); };
  function drawPanel(dt) {
    var c = px; c.drawImage(base, 0, 0);
    c.imageSmoothingEnabled = false; c.drawImage(lcd, LCD[0], LCD[1], LCD[2], LCD[3]); c.imageSmoothingEnabled = true;
    var col = MS.cur.p;
    ENCS.forEach(function (e, i) { P.encGlow[i] *= Math.exp(-dt * 2.5); knob(c, e[1], e[2], e[3], P.val(P.ctlOf(i)), P.encGlow[i], col); });
    knob(c, POT[0], POT[1], POT[2], +document.getElementById('vol').value, 0, col);
    BTNS.forEach(function (b) {
      var id = b[1], x = b[2], y = b[3], w = b[4], h = b[5], l = Math.min(1, btnLed[id] + flashBtn[id]); flashBtn[id] *= Math.exp(-dt * 4);
      var tint = id === 12 ? GREEN : AMBER;
      if (l > 0.05) { c.fillStyle = rgb(tint, 0.25 * l); rr(c, x - 4, y - 4, w + 8, h + 8, 12); c.fill(); }
      var g = c.createLinearGradient(0, y, 0, y + h); g.addColorStop(0, rgb(mix([75, 78, 84], tint, l * 0.85))); g.addColorStop(1, rgb(mix([59, 61, 66], tint, l * 0.7)));
      c.fillStyle = g; rr(c, x, y, w, h, 9); c.fill();
      c.fillStyle = l > 0.5 ? '#2a1a03' : '#9c9a94'; c.font = '600 ' + (w > 60 ? 15 : 12) + 'px -apple-system,sans-serif'; c.textAlign = 'center'; c.textBaseline = 'middle'; c.fillText(b[0], x + w / 2, y + h / 2);
    });
    KEYS.forEach(function (k) {
      var i = k.n, l = Math.min(1, keyLed[i] + keyHit[i]);
      if (l > 0.3) { c.fillStyle = rgb(AMBER, 0.22 * l); rr(c, k.x - 6, k.y - 6, k.w + 12, k.h + 12, k.w / 2 + 6); c.fill(); }
      var g = c.createLinearGradient(0, k.y, 0, k.y + k.h); g.addColorStop(0, rgb(mix([106, 85, 87], AMBER, l * 0.75))); g.addColorStop(1, rgb(mix([79, 63, 66], AMBER, l * 0.6)));
      c.fillStyle = g; rr(c, k.x, k.y, k.w, k.h, k.w / 2); c.fill();
      c.strokeStyle = rgb(mix([143, 124, 126], [255, 226, 176], l)); c.lineWidth = 4; c.lineCap = 'round'; c.beginPath(); c.moveTo(k.x + k.w / 2, k.y + 18); c.lineTo(k.x + k.w / 2, k.y + k.h - 18); c.stroke();
    });
  }
  /* ---- LEDs: what the firmware would light ---- */
  function updLeds(view, dt) {
    for (var i = 0; i < 27; i++) {
      var rel = (53 + i - M.v.root + 120) % 12, inS = M.inScale(rel);
      var tgt = rel === 0 ? 0.55 : inS ? 0.16 : 0;
      keyLed[i] += (tgt - keyLed[i]) * Math.min(1, dt * 4); keyHit[i] *= Math.exp(-dt * (MS.reduced ? 3 : 5));
    }
    var s = view.state, pulse = MS.reduced ? 0.6 : 0.5 + 0.5 * Math.sin(performance.now() / 1000 * 6), pg = window.MU ? MU.page : 'sky';
    btnLed.fill(0);
    btnLed[12] = M.running ? 1 : 0;
    btnLed[13] = M.hold ? 1 : s === 2 ? 0.5 : s === 1 ? view.lock * 0.5 : 0;
    btnLed[2] = s === 3 ? pulse : pg === 'effects' ? 0.8 : 0;
    btnLed[7] = P.glo ? 1 : 0; btnLed[3] = 0.25;
    btnLed[8] = pg === 'sky' ? 0.8 : 0.15; btnLed[10] = pg === 'birds' ? 0.8 : 0;
    btnLed[4] = btnLed[5] = pg === 'voice' ? 0.8 : 0; btnLed[6] = pg === 'layers' ? 0.8 : 0;
    btnLed[0] = P.octave < 0 ? 0.7 : 0; btnLed[1] = P.octave > 0 ? 0.7 : 0;
  }
  P.onEvent = function (ev) {
    if (ev.type !== 'sing' && ev.type !== 'key') return;
    if (ev.bird >= 0) P.flash[ev.bird] = 1;
    var k = ev.midi - 53; while (k < 0) k += 12; while (k > 26) k -= 12;
    keyHit[k] = Math.max(keyHit[k], ev.gen > 0 ? 0.5 : 1);
  };
  P.visible = true;
  P.draw = function (view, dt) {
    for (var i = 0; i < P.flash.length; i++) P.flash[i] *= Math.exp(-dt * 5);
    P.lockShown += (view.lock - P.lockShown) * Math.min(1, dt * 3);
    if (!P.visible) return;
    updLeds(view, dt); drawLCD(view, dt); drawPanel(dt);
    if (P.big && !modal.hidden) P.big.getContext('2d').drawImage(panel, 0, 0);
  };

  /* ---- clicking and turning on the panel ---- */
  function hit(mx, my) {
    for (var i = 0; i < ENCS.length; i++) { var e = ENCS[i]; if (Math.hypot(mx - e[1], my - e[2]) < e[3] + 8) return { enc: i }; }
    if (Math.hypot(mx - POT[0], my - POT[1]) < POT[2] + 8) return { pot: 1 };
    for (var b = 0; b < BTNS.length; b++) { var B = BTNS[b]; if (mx >= B[2] && mx < B[2] + B[4] && my >= B[3] && my < B[3] + B[5]) return { btn: B[1] }; }
    var ks = KEYS.slice().sort(function (a, c) { return c.b - a.b; });
    for (var k = 0; k < ks.length; k++) { var K = ks[k]; if (mx >= K.x && mx < K.x + K.w && my >= K.y && my < K.y + K.h) return { key: K.n }; }
    return null;
  }
  P.hitKey = function (n) { keyHit[n] = 1; };
  function bind(cv, big) {
    var pos = function (ev) { var r = cv.getBoundingClientRect(); return [(ev.clientX - r.left) / r.width * 1280, (ev.clientY - r.top) / r.height * 820]; };
    var drag = null, fxTimer = null, fxHeld = false;
    cv.addEventListener('pointerdown', function (ev) {
      var p = pos(ev), h = hit(p[0], p[1]);
      if (!big && !(h && (h.btn != null || h.key != null))) { P.open(); return; }
      if (h && h.enc != null) { drag = { i: h.enc, y: ev.clientY }; cv.setPointerCapture(ev.pointerId); return; }
      if (h && h.btn === P.BTN.FX) {          // FX: a tap opens Effects, holding it scatters the flock
        flashBtn[2] = 0.8; fxHeld = false; cv.setPointerCapture(ev.pointerId);
        fxTimer = setTimeout(function () { fxHeld = true; flashBtn[2] = 1; MU.button(P.BTN.FX, 'hold'); }, 450);
        return;
      }
      if (h && h.btn != null) { flashBtn[h.btn] = 0.8; MU.button(h.btn, 'tap'); }
      if (h && h.key != null) { keyHit[h.key] = 1; MU.key(h.key); }
    });
    cv.addEventListener('pointermove', function (ev) {
      if (!drag) return;
      var d = (drag.y - ev.clientY) / (big ? 160 : 60); drag.y = ev.clientY;
      MU.turn(P.ctlOf(drag.i), d); P.encGlow[drag.i] = 1;
    });
    cv.addEventListener('pointerup', function () {
      drag = null;
      if (fxTimer) { clearTimeout(fxTimer); fxTimer = null; if (!fxHeld) MU.button(P.BTN.FX, 'tap'); }
    });
    cv.addEventListener('wheel', function (ev) {
      var p = pos(ev), h = hit(p[0], p[1]);
      if (h && h.enc != null) { ev.preventDefault(); MU.turn(P.ctlOf(h.enc), -ev.deltaY / 600); P.encGlow[h.enc] = 1; }
    }, { passive: false });
  }
  bind(panel, false);
  /* full-size panel in a pop-over */
  var modal = document.createElement('div'); modal.className = 'modal'; modal.hidden = true;
  modal.innerHTML = '<div class="mbox glass"><div class="ptitle">FM-1 front panel <span>real layout · drag the knobs · click keys and buttons</span></div><div class="mslot"></div>' +
    '<p class="note">Murmur on the FM-1: KNOB1 Settle · KNOB2 Slip · KNOB3 Grow · KNOB4 Wind · SELECT Harmony · PRESETS Seed · ALGORITHM Birds · ' +
    'GLO then KNOB1 Altitude · GLO then KNOB2 Spin (tempo) · MASTER volume.<br>PLAY start/stop · REC hold the motif · tap FX = Effects page · <b>hold FX = Scatter!</b> · ' +
    'HOME = the sky · ARP = Birds page · ENV / LFO = Voice page · EDIT = Layers page · SCL next scale · SEQ next preset · OCT− / OCT+ move the keys · keys play and set the root.</p>' +
    '<button class="chip mclose">Close (Esc)</button></div>';
  document.body.appendChild(modal);
  P.big = document.createElement('canvas'); P.big.width = 1280; P.big.height = 820; modal.querySelector('.mslot').appendChild(P.big); bind(P.big, true);
  P.open = function () { modal.hidden = false; }; P.close = function () { modal.hidden = true; };
  modal.addEventListener('click', function (e) { if (e.target === modal || e.target.classList.contains('mclose')) P.close(); });
  addEventListener('keydown', function (e) { if (e.key === 'Escape') P.close(); });
})();
