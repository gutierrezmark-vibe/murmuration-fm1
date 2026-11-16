/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 * Copyright (C) 2026 Mark Gutierrez.
 *
 * Murmuration 2, browser version: the page. Wires the bounce engine (bounce.js, the firmware's twin), the synth
 * (synth.js), the screen (screen.js) and the drawn FM-1 (panel.js) to the on-page controls and the keyboard.
 *
 * Timing: the physics runs in 1 ms steps, ahead of the audio clock by LOOK seconds; every note is scheduled on the
 * audio clock at its exact physics time (or its grid point when QUANTIZE is on). The screen shows the physics as it
 * was when the sound you hear now was scheduled (snapshots every 8 ms), so eyes and ears agree.
 */
(function () {
  'use strict';
  var $ = function (id) { return document.getElementById(id); };
  var el = function (tag, cls, html) { var e = document.createElement(tag); if (cls) e.className = cls; if (html != null) e.innerHTML = html; return e; };
  var clamp = function (v, a, b) { return v < a ? a : v > b ? b : v; };
  var NOTE = Screen240.NOTE;
  var SCALES = [['MAJOR', [0, 2, 4, 5, 7, 9, 11]], ['MINOR', [0, 2, 3, 5, 7, 8, 10]], ['DORIAN', [0, 2, 3, 5, 7, 9, 10]],
    ['MIXOLYDIAN', [0, 2, 4, 5, 7, 9, 10]], ['HARM MINOR', [0, 2, 3, 5, 7, 8, 11]]];
  var QUANT = [['OFF', 0], ['1/32', 8], ['1/16', 4], ['1/8', 2]];
  var LOOK = 0.06, KEY_BASE = 53;   // FM-1 key 0 = F3 at OCT 4 (C4 = 60)
  /* computer keys -> the FM-1's 27 keys (0 = the lowest F): bottom rows like a piano, then the top rows */
  var KEYMAP = { z: 0, s: 1, x: 2, d: 3, c: 4, f: 5, v: 6, b: 7, h: 8, n: 9, j: 10, m: 11, ',': 12, l: 13, '.': 14, ';': 15,
    '/': 16, "'": 17, q: 18, w: 19, '3': 20, e: 21, '4': 22, r: 23, t: 24, '6': 25, y: 26 };
  var KEYLABEL = []; Object.keys(KEYMAP).forEach(function (k) { KEYLABEL[KEYMAP[k]] = k.toUpperCase(); });

  var syn = Synth.create();
  var st = { b: Bounce.defaults(), scale: 2, root: 2, octave: 4, bpm: 96, playing: true, page: 'HOME', vol: 0.8, seed: 1 };
  st.b.balls = 3;
  function bounceParams() {
    var b = st.b, sc = SCALES[st.scale][1];
    b.scale = sc.concat([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]).slice(0, 12); b.scale_len = sc.length;
    b.root = st.root; b.octave = st.octave; b.tempo_bpm = st.bpm;
    return b;
  }
  Bounce.init(st.seed, bounceParams());
  syn.loadPreset(0);

  /* ---------------- controls: one table for the page, the knobs and the FM-1 ---------------- */
  var CT = {}, dirty = true;
  function ctrl(o) { CT[o.key] = o; o.acc = 0; return o; }
  function bset(k) { return function (v) { st.b[k] = v; Bounce.set(bounceParams()); }; }
  var pct = function (v) { return Math.round(v * 100) + '%'; };
  ctrl({ key: 'gravity', label: 'GRAVITY', about: 'pulls the balls down', norm: function () { return st.b.gravity; }, set: function (x) { bset('gravity')(x); }, text: function () { return pct(st.b.gravity); }, def: 0.35 });
  ctrl({ key: 'spin', label: 'SPIN', bipolar: true, about: 'turns the shape: centre = still, left = anticlockwise, right = clockwise',
    norm: function () { return (st.b.spin + 1) / 2; }, set: function (x) { bset('spin')(x * 2 - 1); },
    text: function () { var s = st.b.spin; return Math.abs(s) < 0.04 ? 'STILL' : (s < 0 ? '↺ ' : '↻ ') + Math.round(Math.abs(s) * 100) + '%'; }, def: (Bounce.defaults().spin + 1) / 2 });
  ctrl({ key: 'bounce', label: 'BOUNCE', about: 'how lively the balls are (above 1.00 they gain energy)', norm: function () { return st.b.bounce; }, set: function (x) { bset('bounce')(x); }, text: function () { return (0.35 + 0.7 * st.b.bounce).toFixed(2); }, def: Bounce.defaults().bounce });
  ctrl({ key: 'balls', label: 'BALLS', steps: 9, about: 'how many wall balls', norm: function () { return st.b.balls / 8; }, set: function (x) { bset('balls')(Math.round(x * 8)); }, text: function () { return String(st.b.balls); }, def: 3 / 8 });
  ctrl({ key: 'size', label: 'SIZE', about: 'the shape’s size: smaller = faster rhythms', norm: function () { return st.b.size; }, set: function (x) { bset('size')(x); }, text: function () { return Math.round(50 + 50 * st.b.size) + '%'; }, def: Bounce.defaults().size });
  ctrl({ key: 'wind', label: 'WIND', about: 'a gentle wandering push; kicks resting balls', norm: function () { return st.b.wind; }, set: function (x) { bset('wind')(x); }, text: function () { return pct(st.b.wind); }, def: 0.25 });
  ctrl({ key: 'length', label: 'LENGTH', about: 'how long each note is held', norm: function () { return Math.log(st.b.length_ms / 20) / Math.log(100); },
    set: function (x) { bset('length_ms')(Math.round(20 * Math.pow(100, x))); }, text: function () { var v = st.b.length_ms; return v < 1000 ? v + ' ms' : (v / 1000).toFixed(2) + ' s'; }, def: Math.log(9) / Math.log(100) });
  ctrl({ key: 'quantize', label: 'QUANTIZE', steps: 4, about: 'OFF = free time; else notes wait for the next grid point at the tempo',
    norm: function () { var i = 0; QUANT.forEach(function (q, j) { if (q[1] === st.b.quantize) i = j; }); return i / 3; },
    set: function (x) { bset('quantize')(QUANT[Math.round(x * 3)][1]); }, text: function () { var t = 'OFF'; QUANT.forEach(function (q) { if (q[1] === st.b.quantize) t = q[0]; }); return t; }, def: 0 });
  ctrl({ key: 'sides', label: 'SIDES', steps: 6, about: 'walls of the shape (ALGORITHM on the FM-1)', norm: function () { return (st.b.sides - 3) / 5; }, set: function (x) { bset('sides')(3 + Math.round(x * 5)); }, text: function () { return String(st.b.sides); }, def: 0.4 });
  ctrl({ key: 'tempo', label: 'TEMPO', about: 'for QUANTIZE and the delay (SELECT on the FM-1)', norm: function () { return (st.bpm - 40) / 200; },
    set: function (x) { setTempo(Math.round(40 + 200 * x)); }, text: function () { return st.bpm + ' BPM'; }, def: 56 / 200, steps: 201 });
  ctrl({ key: 'sound', label: 'SOUND', steps: Synth.PRESETS.length, about: 'PRESETS on the FM-1', norm: function () { return syn.preset / (Synth.PRESETS.length - 1); },
    set: function (x) { loadSound(Math.round(x * (Synth.PRESETS.length - 1))); }, text: function () { return Synth.PRESETS[syn.preset].name; }, def: 0 });
  Synth.ORDER.forEach(function (k) {
    var o = Synth.PARAMS[k];
    ctrl({ key: 's:' + k, label: o.label, about: o.about, steps: o.curve === 'enum' ? o.opts.length : o.curve === 'int' ? o.max - o.min + 1 : 0,
      norm: function () { return Synth.toNorm(k, syn.p[k]); }, set: function (x) { syn.set(k, Synth.fromNorm(k, x)); },
      text: function () { return o.fmt(syn.p[k]); }, def: Synth.toNorm(k, Synth.PRESETS[0].p[k]), synth: k });
  });
  function setTempo(b) { st.bpm = clamp(b, 40, 240); syn.setTempo(st.bpm); Bounce.set(bounceParams()); dirty = true; }
  function loadSound(i) {
    syn.loadPreset(i);
    Synth.ORDER.forEach(function (k) { CT['s:' + k].def = Synth.toNorm(k, syn.p[k]); });
    $('sound').value = String(syn.preset); $('soundAbout').textContent = Synth.PRESETS[syn.preset].about; dirty = true;
  }
  /* turn a control by d (1 = the whole range); discrete ones step after a little travel */
  function turn(c, d) {
    if (c.steps) {
      c.acc += d * (c.steps > 30 ? c.steps / 2.5 : 6);
      var n = c.acc > 0 ? Math.floor(c.acc) : Math.ceil(c.acc);
      if (n) { c.acc -= n; c.set(clamp(c.norm() + n / (c.steps - 1), 0, 1)); }
    } else c.set(clamp(c.norm() + d, 0, 1));
    dirty = true;
  }

  /* the pages: HOME and HOME again (the bounce), then the synth pages with the firmware's names */
  var PAGES = [{ name: 'HOME', btn: 'HOME', knobs: ['gravity', 'spin', 'bounce', 'balls'] }, { name: 'HOME 2', btn: 'HOME', knobs: ['size', 'wind', 'length', 'quantize'] }];
  Synth.PAGES.forEach(function (p) { PAGES.push({ name: p.name, btn: p.btn, knobs: p.knobs.map(function (k) { return 's:' + k; }), extra: (p.extra || []).map(function (k) { return 's:' + k; }) }); });
  var pageOf = function (n) { for (var i = 0; i < PAGES.length; i++) if (PAGES[i].name === n) return PAGES[i]; return PAGES[0]; };
  var ABOUT = { 'HOME': 'the bounce', 'HOME 2': 'the bounce, again', SOUND: 'the tone', VOICE: 'poly, mono, legato', ENVELOPE: 'the level over a note',
    FILTER: 'low-pass, 24 dB', 'FILTER ENVELOPE': 'the filter over a note', LFO: 'the wobble', 'LFO 2': 'more wobble', DELAY: 'ping-pong echoes', REVERB: 'the room', CHORUS: 'width and shimmer' };

  /* ---------------- knob widget ---------------- */
  var knobs = [];
  function knob(parent, key, big) {
    var c = CT[key], d = el('div', 'knob' + (big ? ' big' : ''));
    d.tabIndex = 0; d.title = c.label + (c.about ? ': ' + c.about : '') + '. Drag up/down or scroll; double-click resets.';
    d.innerHTML = '<div class="kl">' + c.label + '</div><svg viewBox="-30 -30 60 60" aria-hidden="true"><circle class="cap" r="17"/>' +
      '<path class="trk" d="' + arc(0, 1) + '"/><path class="val"/><line class="ptr" x1="0" y1="-7" x2="0" y2="-15"/></svg><div class="kv"></div>';
    d.setAttribute('role', 'slider'); d.setAttribute('aria-label', c.label);
    parent.appendChild(d);
    var val = d.querySelector('.val'), ptr = d.querySelector('.ptr'), kv = d.querySelector('.kv'), last = '';
    var drag = null;
    d.addEventListener('pointerdown', function (e) { wake(); drag = { y: e.clientY }; d.setPointerCapture(e.pointerId); d.classList.add('drag'); focusPageOf(key); e.preventDefault(); d.focus(); });
    d.addEventListener('pointermove', function (e) { if (!drag) return; var dy = drag.y - e.clientY; drag.y = e.clientY; turn(c, dy / (e.shiftKey ? 900 : 220)); });
    var up = function () { drag = null; d.classList.remove('drag'); };
    d.addEventListener('pointerup', up); d.addEventListener('pointercancel', up);
    d.addEventListener('wheel', function (e) { e.preventDefault(); turn(c, -e.deltaY / 1200); focusPageOf(key); }, { passive: false });
    d.addEventListener('dblclick', function () { c.set(c.def); dirty = true; });
    d.addEventListener('keydown', function (e) {
      var s = c.steps ? 1 / (c.steps - 1) : 0.02;
      if (e.key === 'ArrowUp' || e.key === 'ArrowRight') { c.set(clamp(c.norm() + s, 0, 1)); dirty = true; e.preventDefault(); e.stopPropagation(); }
      if (e.key === 'ArrowDown' || e.key === 'ArrowLeft') { c.set(clamp(c.norm() - s, 0, 1)); dirty = true; e.preventDefault(); e.stopPropagation(); }
    });
    var k = { refresh: function () {
      var n = clamp(c.norm(), 0, 1), t = c.text(), sig = n.toFixed(4) + t;
      if (sig === last) return; last = sig;
      val.setAttribute('d', c.bipolar ? (n < 0.5 ? arc(n, 0.5) : arc(0.5, Math.max(0.5001, n))) : arc(0, Math.max(0.001, n)));
      var a = (-135 + 270 * n) * Math.PI / 180;
      ptr.setAttribute('x1', (Math.sin(a) * 7).toFixed(2)); ptr.setAttribute('y1', (-Math.cos(a) * 7).toFixed(2));
      ptr.setAttribute('x2', (Math.sin(a) * 15).toFixed(2)); ptr.setAttribute('y2', (-Math.cos(a) * 15).toFixed(2));
      kv.textContent = t; d.setAttribute('aria-valuetext', t);
    }, el: d, key: key };
    knobs.push(k); return k;
  }
  function arc(a, b) {
    var r = 23, A = (-135 + 270 * a) * Math.PI / 180, B = (-135 + 270 * b) * Math.PI / 180;
    var x0 = Math.sin(A) * r, y0 = -Math.cos(A) * r, x1 = Math.sin(B) * r, y1 = -Math.cos(B) * r;
    return 'M' + x0.toFixed(2) + ' ' + y0.toFixed(2) + 'A' + r + ' ' + r + ' 0 ' + ((b - a) * 270 > 180 ? 1 : 0) + ' 1 ' + x1.toFixed(2) + ' ' + y1.toFixed(2);
  }
  function focusPageOf(key) {
    for (var i = 0; i < PAGES.length; i++) if (PAGES[i].knobs.indexOf(key) >= 0) { if (st.page !== PAGES[i].name) setPage(PAGES[i].name); return; }
  }

  /* ---------------- build the page ---------------- */
  /* header */
  var sel = $('sound');
  Synth.PRESETS.forEach(function (p, i) { var o = el('option', null, p.name); o.value = String(i); o.title = p.about; sel.appendChild(o); });
  sel.addEventListener('change', function () { wake(); loadSound(+sel.value); sel.blur(); });
  $('soundPrev').onclick = function () { wake(); loadSound(syn.preset - 1); };
  $('soundNext').onclick = function () { wake(); loadSound(syn.preset + 1); };
  SCALES.forEach(function (s, i) { var o = el('option', null, s[0]); o.value = String(i); $('scale').appendChild(o); });
  NOTE.forEach(function (n, i) { var o = el('option', null, n); o.value = String(i); $('root').appendChild(o); });
  $('scale').value = String(st.scale); $('root').value = String(st.root);
  $('scale').onchange = function () { st.scale = +this.value; Bounce.set(bounceParams()); dirty = true; this.blur(); };
  $('root').onchange = function () { st.root = +this.value; Bounce.set(bounceParams()); dirty = true; this.blur(); };
  function setOct(o) { st.octave = clamp(o, 2, 6); Bounce.set(bounceParams()); dirty = true; }
  $('octDown').onclick = function () { wake(); setOct(st.octave - 1); };
  $('octUp').onclick = function () { wake(); setOct(st.octave + 1); };
  var bpmEl = $('bpm');
  (function () {
    var drag = null;
    bpmEl.addEventListener('pointerdown', function (e) { wake(); drag = { y: e.clientY, acc: 0 }; bpmEl.setPointerCapture(e.pointerId); e.preventDefault(); bpmEl.focus(); });
    bpmEl.addEventListener('pointermove', function (e) { if (!drag) return; drag.acc += (drag.y - e.clientY) / 3; drag.y = e.clientY; var n = Math.trunc(drag.acc); if (n) { drag.acc -= n; setTempo(st.bpm + n); } });
    bpmEl.addEventListener('pointerup', function () { drag = null; });
    bpmEl.addEventListener('wheel', function (e) { e.preventDefault(); setTempo(st.bpm + (e.deltaY < 0 ? 1 : -1)); }, { passive: false });
    bpmEl.addEventListener('keydown', function (e) {
      if (e.key === 'ArrowUp') { setTempo(st.bpm + 1); e.preventDefault(); e.stopPropagation(); }
      if (e.key === 'ArrowDown') { setTempo(st.bpm - 1); e.preventDefault(); e.stopPropagation(); }
    });
  })();
  $('shake').onclick = function () { wake(); shake(); };
  $('play').onclick = function () { wake(); setPlaying(!st.playing); };
  $('clearKeys').onclick = function () { wake(); Bounce.clearKeys(); toast('Key balls cleared'); };
  $('restart').onclick = function () { wake(); st.seed = (st.seed % 999) + 1; Bounce.init(st.seed, bounceParams()); rebase(); snapNow(); toast('New start (seed ' + st.seed + ')'); };
  $('vol').value = String(st.vol);
  $('vol').oninput = function () { st.vol = +this.value; syn.setVolume(st.vol); };

  /* dock: HOME and HOME again, SIDES */
  var dh = $('home1'), dh2 = $('home2');
  PAGES[0].knobs.forEach(function (k) { knob(dh, k, true); });
  PAGES[1].knobs.forEach(function (k) { knob(dh2, k, true); });
  var sides = $('sides');
  for (var s = 3; s <= 8; s++) (function (n) {
    var b = el('button', null, String(n)); b.onclick = function () { wake(); st.b.sides = n; Bounce.set(bounceParams()); dirty = true; };
    b.dataset.n = String(n); sides.appendChild(b);
  })(s);

  /* right: the synth pages as tabs, grouped by their FM-1 button */
  var tabs = $('tabs'), pageBox = $('pageBox');
  var GROUPS = [['SEL', ['SOUND', 'VOICE']], ['ENV', ['ENVELOPE', 'FILTER', 'FILTER ENVELOPE']], ['LFO', ['LFO', 'LFO 2']], ['FX', ['DELAY', 'REVERB', 'CHORUS']]];
  var tabBtns = {};
  GROUPS.forEach(function (g) {
    var row = el('div', 'tabrow'); row.appendChild(el('span', 'tabbtn', g[0]));
    g[1].forEach(function (n) {
      var b = el('button', null, n === 'FILTER ENVELOPE' ? 'FILTER ENV' : n); b.setAttribute('role', 'tab'); b.title = n + ': ' + ABOUT[n] + ' (' + g[0] + ' on the FM-1)';
      b.onclick = function () { setPage(n); }; row.appendChild(b); tabBtns[n] = b;
    });
    tabs.appendChild(row);
  });
  var pageEls = {};
  PAGES.slice(2).forEach(function (p) {
    var sec = el('section', 'page'); sec.hidden = true;
    sec.appendChild(el('div', 'ptitle', p.name + ' <span>' + ABOUT[p.name] + '</span>'));
    var row = el('div', 'knobs4'); p.knobs.forEach(function (k) { knob(row, k, true); }); sec.appendChild(row);
    if (p.extra && p.extra.length) {
      sec.appendChild(el('div', 'ptitle sub', 'More <span>browser only</span>'));
      var r2 = el('div', 'knobs4 small'); p.extra.forEach(function (k) { knob(r2, k, false); }); sec.appendChild(r2);
    }
    var tips = el('p', 'about'); tips.textContent = p.knobs.map(function (k) { return CT[k].about ? CT[k].label + ': ' + CT[k].about : ''; }).filter(Boolean).join(' · ');
    sec.appendChild(tips);
    pageBox.appendChild(sec); pageEls[p.name] = sec;
  });
  var lastSynthPage = 'SOUND';
  function setPage(n) {
    st.page = n;
    var synthPage = n !== 'HOME' && n !== 'HOME 2';
    if (synthPage) lastSynthPage = n;
    Object.keys(pageEls).forEach(function (k) { pageEls[k].hidden = k !== lastSynthPage; });
    Object.keys(tabBtns).forEach(function (k) { tabBtns[k].classList.toggle('on', k === lastSynthPage); tabBtns[k].classList.toggle('live', k === n); });
    dh.classList.toggle('live', n === 'HOME'); dh2.classList.toggle('live', n === 'HOME 2');
    dirty = true;
  }
  /* the FM-1 key map */
  var kmap = $('keymap'), kmapKeys = [];
  Panel.KEYS.forEach(function (k) {
    var d = el('div', k.b ? 'kb black' : 'kb white');
    var wi = Panel.KEYS.filter(function (q) { return !q.b; }).indexOf(k);
    if (!k.b) d.style.left = (wi / 16 * 100) + '%';
    else d.style.left = (((k.x + 31 - 61) / 73) / 16 * 100) + '%';
    d.innerHTML = '<b>' + (KEYLABEL[k.n] || '') + '</b>';
    d.addEventListener('pointerdown', function (e) { e.preventDefault(); pressKey(k.n); });
    kmap.appendChild(d); kmapKeys[k.n] = d;
  });

  /* ---------------- actions ---------------- */
  var keyHit = new Float32Array(27), toastT = null;
  function toast(msg) { var t = $('toast'); t.textContent = msg; t.classList.add('show'); clearTimeout(toastT); toastT = setTimeout(function () { t.classList.remove('show'); }, 1800); }
  function keyNote(n) { return clamp(KEY_BASE + n + 12 * (st.octave - 4), 0, 127); }
  function pressKey(n) {
    wake();
    if (!st.playing) setPlaying(true);
    Bounce.drop(keyNote(n)); keyHit[n] = 1;
  }
  function shake() { Bounce.shake(); Panel.flash.REC = 1; }
  function setPlaying(on) {
    st.playing = on; if (on) rebase(); else syn.allOff();
    $('play').textContent = on ? 'Stop' : 'Play'; $('play').classList.toggle('on', on); dirty = true;
  }
  var CYCLE = { SEL: ['SOUND', 'VOICE'], ENV: ['ENVELOPE', 'FILTER', 'FILTER ENVELOPE'], LFO: ['LFO', 'LFO 2'], FX: ['DELAY', 'REVERB', 'CHORUS'], HOME: ['HOME', 'HOME 2'] };
  var saveTimer = null;
  function button(n, phase) {
    wake();
    if (n === 'SAVE') {
      if (phase === 'down') saveTimer = setTimeout(function () { saveTimer = null; Bounce.clearKeys(); toast('Key balls cleared'); }, 600);
      else if (saveTimer) { clearTimeout(saveTimer); saveTimer = null; toast('Hold SAVE to clear the key balls'); }
      return;
    }
    if (phase !== 'down') return;
    if (CYCLE[n]) { var c = CYCLE[n], i = c.indexOf(st.page); setPage(c[i < 0 ? 0 : (i + 1) % c.length]); return; }
    if (n === 'REC') shake();
    else if (n === 'PLAY') setPlaying(!st.playing);
    else if (n === 'SCL') { st.scale = (st.scale + 1) % SCALES.length; $('scale').value = String(st.scale); Bounce.set(bounceParams()); toast(NOTE[st.root] + ' ' + SCALES[st.scale][0]); }
    else if (n === 'OCT-') setOct(st.octave - 1);
    else if (n === 'OCT+') setOct(st.octave + 1);
    else toast(n + ': on the device (Mighty Arp’s ' + { EDIT: 'FM pages', GLO: 'global page', ARP: 'arp', SEQ: 'sequencer' }[n] + '), not in this sketch');
    dirty = true;
  }
  Panel.init($('fm1'), {
    turn: function (i, d) {
      wake();
      if (i === 'pot') { st.vol = clamp(st.vol + d, 0, 1); $('vol').value = String(st.vol); syn.setVolume(st.vol); return; }
      var k = encKey(i); if (k) { turn(CT[k], d * 0.8); if (i >= 3) { var p = pageOf(st.page); if (p) setPage(p.name); } }
    },
    button: button,
    key: function (n, ph) { if (ph === 'down') pressKey(n); }
  });
  function encKey(i) { if (i === 0) return 'tempo'; if (i === 1) return 'sound'; if (i === 2) return 'sides'; return pageOf(st.page).knobs[i - 3] || null; }

  /* computer keyboard */
  addEventListener('keydown', function (e) {
    if (e.metaKey || e.ctrlKey || e.altKey) return;
    var tag = (e.target && e.target.tagName) || '';
    if (tag === 'SELECT' || tag === 'INPUT') { if (e.key !== 'Escape') return; e.target.blur(); }
    var k = e.key.length === 1 ? e.key.toLowerCase() : e.key;
    if (KEYMAP[k] != null) { e.preventDefault(); if (!e.repeat) pressKey(KEYMAP[k]); return; }
    if (e.repeat) return;
    if (k === ' ') { e.preventDefault(); wake(); setPlaying(!st.playing); }
    else if (k === 'Enter') { e.preventDefault(); wake(); shake(); }
    else if (k === '-') { wake(); setOct(st.octave - 1); }
    else if (k === '=') { wake(); setOct(st.octave + 1); }
    else if (k === '[') { wake(); loadSound(syn.preset - 1); }
    else if (k === ']') { wake(); loadSound(syn.preset + 1); }
    else if (k === 'Backspace') { e.preventDefault(); wake(); Bounce.clearKeys(); toast('Key balls cleared'); }
    else if (k === 'Escape') wake();
  });

  /* ---------------- audio wake-up ---------------- */
  function wake() {
    if (syn.ctx) { if (syn.ctx.state === 'suspended') syn.ctx.resume(); return; }
    var AC = window.AudioContext || window.webkitAudioContext; if (!AC) { toast('No WebAudio in this browser'); return; }
    var ctx; try { ctx = new AC({ latencyHint: 'interactive' }); } catch (e) { ctx = new AC(); }
    syn.start(ctx); syn.setTempo(st.bpm); syn.setVolume(st.vol);
    if (ctx.resume) ctx.resume();
    rebase();
    $('wake').classList.add('gone');
  }
  $('wake').addEventListener('click', function () { wake(); });
  document.addEventListener('pointerdown', function () { wake(); }, true);

  /* ---------------- the clock: physics ahead of the audio clock ---------------- */
  var base = 0;                                    // audio time of physics ms 0
  function clock() { return syn.ctx ? syn.ctx.currentTime : performance.now() / 1000; }
  function latency() { var c = syn.ctx; return c ? (c.outputLatency || 0) + (c.baseLatency || 0) : 0; }
  function rebase() { base = clock() - Bounce.timeMs() / 1000; }
  var SN = 40, ring = [], ri = 0;
  for (var i = 0; i < SN; i++) ring.push({ ms: -1, v: null });
  function snapNow() { var r = ring[ri]; r.ms = Bounce.timeMs(); r.v = Bounce.view(r.v || undefined); ri = (ri + 1) % SN; }
  snapNow();
  var shown = [];                                  // notes waiting to light their key on screen
  var stats = { notes: 0 };
  function pump() {
    if (!st.playing) return;
    var now = clock(), cur = Bounce.timeMs(), target = Math.floor((now - base + LOOK) * 1000);
    if (target - cur > 300) { base = now + LOOK - cur / 1000 - 0.001; target = cur + 1; }   // was asleep: skip, don't burst
    var ev;
    while (cur < target) {
      Bounce.step(); cur++;
      while ((ev = Bounce.pop())) {
        var t = base + ev.t_ms / 1000;
        if (syn.ctx) syn.note(t, ev.note, ev.velocity, ev.gate_ms / 1000, ev.pan * 0.5);
        stats.notes++;
        if (shown.length < 64) shown.push({ ms: ev.t_ms, note: ev.note });
      }
      if ((cur & 7) === 0) snapNow();
    }
  }
  setInterval(pump, 20);

  /* ---------------- drawing ---------------- */
  var lcd = document.createElement('canvas'); lcd.width = lcd.height = 240;
  var lx = lcd.getContext('2d');
  var lastT = performance.now(), info = { t: 0 };
  function snapAt(ms) {
    var best = null;
    for (var i = 0; i < SN; i++) { var r = ring[i]; if (r.v && r.ms <= ms && (!best || r.ms > best.ms)) best = r; }
    if (!best) for (i = 0; i < SN; i++) if (ring[i].v && (!best || ring[i].ms < best.ms)) best = ring[i];
    return best;
  }
  function keyIndex(note) { var k = note - KEY_BASE - 12 * (st.octave - 4); while (k < 0) k += 12; while (k > 26) k -= 12; return k; }
  var pst = { enc: [], vol: 0.8, leds: {}, keys: new Float32Array(27), keyLabels: KEYLABEL };
  function frame() {
    var tnow = performance.now(), dt = Math.min(0.1, (tnow - lastT) / 1000); lastT = tnow;
    pump(); syn.tick();
    var dispMs = st.playing ? (clock() - latency() - base) * 1000 : Bounce.timeMs();
    var sn = snapAt(dispMs);
    while (shown.length && shown[0].ms <= dispMs) { var s = shown.shift(); keyHit[keyIndex(s.note)] = Math.max(keyHit[keyIndex(s.note)], 0.8); }
    var pg = pageOf(st.page);
    info.t = tnow / 1000; info.playing = st.playing; info.sound = Synth.PRESETS[syn.preset].name; info.bpm = st.bpm;
    info.quant = st.b.quantize > 0; info.scale = NOTE[st.root] + ' ' + SCALES[st.scale][0]; info.page = pg.name;
    info.knobs = [0, 1, 2, 3].map(function (j) { var k = pg.knobs[j]; if (!k) return null; var c = CT[k]; return { label: c.label, norm: c.norm(), text: c.text(), bipolar: c.bipolar }; });
    info.hint = syn.ctx ? '' : 'CLICK TO WAKE THE SKY';
    Screen240.draw(lx, sn && sn.v, info);
    /* the FM-1 */
    pst.enc = [{ name: 'TEMPO', norm: CT.tempo.norm() }, { name: 'SOUND', norm: CT.sound.norm() }, { name: 'SIDES', norm: CT.sides.norm() }];
    for (var j = 0; j < 4; j++) { var kk = pg.knobs[j]; pst.enc.push(kk ? { name: CT[kk].label, norm: CT[kk].norm() } : { name: '', norm: 0 }); }
    pst.vol = st.vol;
    var L = pst.leds; for (var n in L) L[n] = 0;
    L.PLAY = st.playing ? 1 : 0; L['OCT-'] = st.octave < 4 ? 0.7 : 0; L['OCT+'] = st.octave > 4 ? 0.7 : 0; L.SCL = 0.2;
    L[pg.btn] = 0.85;
    var sc = SCALES[st.scale][1];
    for (j = 0; j < 27; j++) {
      var rel = ((KEY_BASE + j - st.root) % 12 + 12) % 12, base0 = rel === 0 ? 0.5 : sc.indexOf(rel) >= 0 ? 0.14 : 0;
      keyHit[j] *= Math.exp(-dt * 5);
      pst.keys[j] = Math.min(1, base0 + keyHit[j]);
      var on = keyHit[j] > 0.3; if (kmapKeys[j] && kmapKeys[j]._on !== on) { kmapKeys[j]._on = on; kmapKeys[j].classList.toggle('hit', on); }
    }
    Panel.draw(lcd, pst, dt);
    if (dirty) {
      dirty = false;
      knobs.forEach(function (k) { k.refresh(); });
      bpmEl.textContent = String(st.bpm); $('octVal').textContent = 'OCT ' + st.octave;
      $('scale').value = String(st.scale); $('root').value = String(st.root);
      Array.prototype.forEach.call(sides.children, function (b) { b.classList.toggle('on', +b.dataset.n === st.b.sides); });
    }
    $('voices').textContent = syn.ctx ? syn.active() + '/' + Synth.MAXV : '–';
    requestAnimationFrame(frame);
  }
  setPage('HOME'); setPlaying(true);
  requestAnimationFrame(frame);

  /* for the tests */
  window.Murm = { st: st, syn: syn, CT: CT, PAGES: PAGES, turn: turn, button: button, pressKey: pressKey, setPage: setPage, loadSound: loadSound,
    pump: pump, frame: frame, wake: wake, stats: stats, KEYMAP: KEYMAP };
})();
