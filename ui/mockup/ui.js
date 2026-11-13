/* Murmuration page: knobs, pages (Sky, Birds, Voice, Layers, Effects), presets, motif ribbon, scale wheel,
 * seed fingerprint, header, keyboard, the optional "Real firmware" view, and the main drawing loop.
 * Engine values live in M (engine.js), sound settings in MA (audio.js). */
(function () {
  'use strict';
  var U = window.MU = {}, $ = function (id) { return document.getElementById(id); }, body = document.body;
  var rgb = function (c, a) { return 'rgba(' + (c[0] | 0) + ',' + (c[1] | 0) + ',' + (c[2] | 0) + ',' + (a === undefined ? 1 : a) + ')'; };
  var css = function (c) { return 'rgb(' + (c[0] | 0) + ',' + (c[1] | 0) + ',' + (c[2] | 0) + ')'; };
  var el = function (tag, cls, html) { var e = document.createElement(tag); if (cls) e.className = cls; if (html !== undefined) e.innerHTML = html; return e; };
  var refreshers = [];      // every control registers a function that re-reads its value
  var refreshAll = function () { refreshers.forEach(function (f) { f(); }); };

  /* ---------------- URL options: ?preset=starling|heron|fireflies &seed=123 &reduced=1 ---------------- */
  var q = new URLSearchParams(location.search);
  if (q.get('preset')) M.applyPreset(q.get('preset'));
  if (q.get('seed')) M.set('seed', +q.get('seed'));
  MS.reduced = q.get('reduced') === '1' || (window.matchMedia && matchMedia('(prefers-reduced-motion: reduce)').matches);

  /* ---------------- turning a control (from a knob, the panel, a slider) ---------------- */
  var acc = {};
  U.turn = function (k, d) {
    var c = M.CONTROLS[k], range = c.max - c.min;
    if (c.step) {                                  // stepped controls collect small moves into whole clicks
      var per = k === 'seed' ? 30 : range;     // seed: one full drag = 30 seeds
      acc[k] = (acc[k] || 0) + d * per;
      var whole = acc[k] > 0 ? Math.floor(acc[k]) : Math.ceil(acc[k]);
      if (whole) { acc[k] -= whole; M.set(k, M.v[k] + whole); }
    } else M.set(k, M.v[k] + d * range);
    MP.touch(c.name, M.word(k), (M.v[k] - c.min) / range);
  };

  /* ---------------- knobs ---------------- */
  var ARC = function (r, a0, a1) {
    var p = function (a) { return [Math.cos((a - 90) * Math.PI / 180) * r, Math.sin((a - 90) * Math.PI / 180) * r]; };
    var s = p(a0), e = p(a1);
    return 'M' + s[0].toFixed(2) + ' ' + s[1].toFixed(2) + 'A' + r + ' ' + r + ' 0 ' + (a1 - a0 > 180 ? 1 : 0) + ' 1 ' + e[0].toFixed(2) + ' ' + e[1].toFixed(2);
  };
  var DEFAULTS = { settle: 70, slip: 30, grow: 40, wind: 50, harmony: 80, birds: 5, altitude: 55, spin: 72 };
  function makeKnob(parent, k, big) {
    var C = M.CONTROLS[k], d = el('div', 'knob' + (big ? ' big' : ''));
    d.tabIndex = 0; d.setAttribute('role', 'slider'); d.setAttribute('aria-label', C.name); d.title = C.hint || C.name;
    var ticks = '';
    for (var i = 0; i <= 10; i++) { var a = (-135 + 27 * i - 90) * Math.PI / 180; ticks += '<line x1="' + (Math.cos(a) * 38).toFixed(1) + '" y1="' + (Math.sin(a) * 38).toFixed(1) + '" x2="' + (Math.cos(a) * 41).toFixed(1) + '" y2="' + (Math.sin(a) * 41).toFixed(1) + '"/>'; }
    d.innerHTML = '<div class="kl">' + C.name + '</div><svg viewBox="-46 -46 92 92"><defs><radialGradient id="kg-' + k + '" cx="40%" cy="32%" r="75%"><stop offset="0" stop-color="#3b4470"/><stop offset=".6" stop-color="#161b38"/><stop offset="1" stop-color="#0a0d22"/></radialGradient></defs>' +
      '<g stroke="rgba(170,190,255,.25)" stroke-width="1.2">' + ticks + '</g>' +
      '<path d="' + ARC(33, -135, 135) + '" fill="none" stroke="rgba(255,255,255,.08)" stroke-width="5" stroke-linecap="round"/>' +
      '<path class="va" fill="none" stroke="var(--p)" stroke-width="5" stroke-linecap="round" style="filter:drop-shadow(0 0 5px var(--p))"/>' +
      '<circle r="25" fill="url(#kg-' + k + ')" stroke="rgba(255,255,255,.12)"/><circle r="19" fill="none" stroke="rgba(255,255,255,.05)"/>' +
      '<circle class="pt" r="3.2" fill="var(--h)" style="filter:drop-shadow(0 0 4px var(--h))"/></svg><div class="kv"></div><div class="hw">' + C.hw + '</div>';
    parent.appendChild(d);
    var va = d.querySelector('.va'), pt = d.querySelector('.pt'), kv = d.querySelector('.kv');
    var y0 = null;
    d.addEventListener('pointerdown', function (e) { y0 = e.clientY; d.setPointerCapture(e.pointerId); d.focus(); });
    d.addEventListener('pointermove', function (e) { if (y0 == null) return; var dd = (y0 - e.clientY) / (e.shiftKey ? 900 : 200); y0 = e.clientY; U.turn(k, dd); });
    d.addEventListener('pointerup', function () { y0 = null; });
    d.addEventListener('wheel', function (e) { e.preventDefault(); U.turn(k, -e.deltaY / (e.shiftKey ? 3000 : 700)); }, { passive: false });
    d.addEventListener('dblclick', function () { if (k in DEFAULTS) { M.set(k, DEFAULTS[k]); U.turn(k, 0); } });
    d.addEventListener('keydown', function (e) {
      var s = C.step ? 1 / (k === 'seed' ? 30 : (C.max - C.min)) + 1e-4 : (e.shiftKey ? 0.01 : 0.05);
      if (e.key === 'ArrowUp' || e.key === 'ArrowRight') { U.turn(k, s); e.preventDefault(); e.stopPropagation(); }
      if (e.key === 'ArrowDown' || e.key === 'ArrowLeft') { U.turn(k, -s); e.preventDefault(); e.stopPropagation(); }
    });
    refreshers.push(function () {
      var v = (M.v[k] - C.min) / (C.max - C.min), a = -135 + 270 * v;
      va.setAttribute('d', v > 0.003 ? ARC(33, -135, a) : '');
      var r = (a - 90) * Math.PI / 180; pt.setAttribute('cx', (Math.cos(r) * 16).toFixed(2)); pt.setAttribute('cy', (Math.sin(r) * 16).toFixed(2));
      var txt = M.word(k); kv.textContent = txt;
      d.setAttribute('aria-valuenow', M.v[k]); d.setAttribute('aria-valuetext', txt);
    });
  }
  M.HERO.forEach(function (k) { makeKnob($('knobs'), k, true); });
  M.MORE.forEach(function (k) { makeKnob($('knobs2'), k, false); });

  /* ---------------- presets ---------------- */
  var presetBtns = {};
  M.PRESETS.forEach(function (p, i) {
    var b = el('button', 'preset', '<b>' + p.name + '</b><small>' + p.feel.split(';')[0] + '</small>');
    b.title = p.name + ': ' + p.feel + ' (key ' + (i + 1) + ')';
    b.onclick = function () { U.loadPreset(p.key); };
    $('presets').appendChild(b); presetBtns[p.key] = b;
  });
  U.loadPreset = function (key) {
    M.applyPreset(key);
    var p = M.PRESETS.filter(function (x) { return x.key === key; })[0];
    MP.touch('Preset', p.name, (M.PRESETS.indexOf(p) + 1) / M.PRESETS.length);
    toast(p.name + ' · seed ' + p.v.seed + ' · ' + M.SCALE_NAMES[p.v.scale] + ' on ' + M.NOTE_NAMES[p.v.root]);
  };
  function presetChanged() {   // a preset button stays lit while every value still matches it
    M.PRESETS.forEach(function (p) {
      var same = M.preset === p.key && Object.keys(p.v).every(function (k) { return M.v[k] === p.v[k]; });
      presetBtns[p.key].classList.toggle('on', M.preset === p.key);
      presetBtns[p.key].classList.toggle('edited', M.preset === p.key && !same);
    });
  }
  refreshers.push(presetChanged);

  /* ---------------- little building blocks for the pages ---------------- */
  function slider(parent, o) {   // o: {label, min, max, step, get, set, fmt, hint}
    var row = el('label', 'srow');
    row.innerHTML = '<span class="sl">' + o.label + '</span><input type="range" min="' + o.min + '" max="' + o.max + '" step="' + (o.step || 1) + '"><output></output>' + (o.hint ? '<small>' + o.hint + '</small>' : '');
    var inp = row.querySelector('input'), out = row.querySelector('output');
    inp.addEventListener('input', function () { o.set(+inp.value); refreshAll(); });
    parent.appendChild(row);
    refreshers.push(function () { var v = o.get(); if (document.activeElement !== inp) inp.value = v; out.textContent = o.fmt ? o.fmt(v) : v; inp.style.setProperty('--f', ((v - o.min) / (o.max - o.min) * 100).toFixed(1) + '%'); });
    return row;
  }
  function seg(parent, label, opts, get, set, cls) {
    var row = el('div', 'segrow' + (cls ? ' ' + cls : ''));
    if (label) row.appendChild(el('span', 'sl', label));
    var box = el('div', 'seg'); row.appendChild(box);
    var btns = opts.map(function (o) {
      var b = el('button', '', o.name); b.title = o.about || o.name;
      b.onclick = function () { set(o.key); refreshAll(); };
      box.appendChild(b); return b;
    });
    parent.appendChild(row);
    refreshers.push(function () { var v = get(); opts.forEach(function (o, i) { btns[i].classList.toggle('on', o.key === v); btns[i].setAttribute('aria-pressed', o.key === v); }); });
    return row;
  }
  function group(parent, title, extra) { var g = el('div', 'group'); g.appendChild(el('div', 'gt', title + (extra ? '<span>' + extra + '</span>' : ''))); parent.appendChild(g); return g; }
  function ctlSlider(parent, k) {
    var C = M.CONTROLS[k];
    return slider(parent, { label: C.name, min: C.min, max: C.max, step: C.step || 1, get: function () { return M.v[k]; },
      set: function (v) { M.set(k, v); MP.touch(C.name, M.word(k), (v - C.min) / (C.max - C.min)); }, fmt: function () { return M.word(k); }, hint: C.hint });
  }
  var pages = {}; document.querySelectorAll('.page').forEach(function (p) { pages[p.dataset.page] = p; });

  /* Birds page (ARP) */
  (function () {
    var p = pages.birds;
    p.appendChild(el('div', 'live', '<span id="flockCount">5 birds</span><span id="hatchCount"></span>'));
    var g = group(p, 'The flock');
    ['birds', 'altitude', 'harmony'].forEach(function (k) { ctlSlider(g, k); });
    var g2 = group(p, 'Scale', 'SCL = next');
    var list = el('div', 'scales');
    M.SCALE_NAMES.forEach(function (n, i) {
      var b = el('button', '', n); b.onclick = function () { M.set('scale', i); MP.touch('Scale', n, i / 9); refreshAll(); };
      list.appendChild(b);
      refreshers.push(function () { b.classList.toggle('on', M.v.scale === i); });
    });
    g2.appendChild(list);
    var g3 = group(p, 'Root', 'or press a key');
    var roots = el('div', 'roots');
    M.NOTE_NAMES.forEach(function (n, i) {
      var b = el('button', '', n); b.style.setProperty('--c', M.NOTE_COLORS[i]);
      b.onclick = function () { U.setRoot(i); }; roots.appendChild(b);
      refreshers.push(function () { b.classList.toggle('on', M.v.root === i); b.classList.toggle('in', M.inScale(i - M.v.root)); });
    });
    g3.appendChild(roots);
  })();

  /* Voice page (ENV / LFO) */
  (function () {
    var p = pages.voice, V = MA.voice;
    var presets = Object.keys(MA.VOICE_PRESETS).map(function (k) { return { key: k, name: MA.VOICE_PRESETS[k].name, about: MA.VOICE_PRESETS[k].about }; });
    var g = group(p, 'Tone');
    seg(g, 'Preset', presets, function () { return V.preset; }, function (k) { MA.setVoice('preset', k); });
    seg(g, 'Algorithm', MA.ALGOS, function () { return V.algo; }, function (k) { MA.setVoice('algo', k); });
    slider(g, { label: 'Ratio', min: 0, max: MA.RATIOS.length - 1, get: function () { return Math.max(0, MA.RATIOS.indexOf(V.ratio)); },
      set: function (i) { MA.setVoice('ratio', MA.RATIOS[i]); }, fmt: function (i) { return MA.RATIOS[i] + ' : 1'; }, hint: 'modulator speed against the note' });
    slider(g, { label: 'Brightness', min: 0, max: 100, get: function () { return V.bright; }, set: function (v) { MA.setVoice('bright', v); },
      fmt: function (v) { return 'index ' + MA.indexOf(v).toFixed(1); }, hint: 'FM modulation index' });
    var g2 = group(p, 'Shape');
    var sec = function (s) { return s < 1 ? Math.round(s * 1000) + ' ms' : s.toFixed(1) + ' s'; };
    slider(g2, { label: 'Attack', min: 0, max: 100, get: function () { return V.attack; }, set: function (v) { MA.setVoice('attack', v); }, fmt: function (v) { return sec(MA.attackSec(v)); } });
    slider(g2, { label: 'Release', min: 0, max: 100, get: function () { return V.release; }, set: function (v) { MA.setVoice('release', v); }, fmt: function (v) { return sec(MA.releaseSec(v)); } });
    slider(g2, { label: 'Detune', min: 0, max: 100, get: function () { return V.detune; }, set: function (v) { MA.setVoice('detune', v); }, fmt: function (v) { return MA.detuneCents(v).toFixed(0) + ' cents'; } });
    var g3 = group(p, 'Mood link');
    slider(g3, { label: 'Amount', min: 0, max: 100, get: function () { return V.mood; }, set: function (v) { MA.setVoice('mood', v); }, fmt: function (v) { return v + '%'; },
      hint: 'ties brightness and envelope to the flock: soft in Wander, bell-like in Motif, metallic on Scatter' });
  })();

  /* Layers page (EDIT) */
  (function () {
    var p = pages.layers, L = MA.layers;
    function layer(key, title, about) {
      var g = group(p, title);
      g.appendChild(el('p', 'about', about));
      var mute = el('button', 'chip mute'); g.querySelector('.gt').appendChild(mute);
      mute.onclick = function () { L[key].on = !L[key].on; MA.setLayer(); refreshAll(); };
      refreshers.push(function () { mute.textContent = L[key].on ? 'On' : 'Muted'; mute.classList.toggle('off', !L[key].on); mute.setAttribute('aria-pressed', !L[key].on); });
      slider(g, { label: 'Level', min: 0, max: 100, get: function () { return L[key].level; }, set: function (v) { L[key].level = v; MA.setLayer(); }, fmt: function (v) { return v + '%'; } });
      return g;
    }
    layer('flock', 'Flock', 'The lead: every bird sings as the dawn line passes it.');
    var gg = layer('ground', 'Ground', 'Bass or drone on the motif’s home note. It moves only when the motif changes.');
    seg(gg, 'Style', [{ key: 'drone', name: 'Drone' }, { key: 'bass', name: 'Bass' }], function () { return L.ground.style; }, function (k) { L.ground.style = k; MA.setLayer(); });
    gg.appendChild(el('div', 'live', 'Home note <b id="groundNote">F2</b>'));
    var gw = layer('wing', 'Wingbeats', 'Soft percussion from birds brushing the sky’s edge. It firms into a steady pattern in Motif and falls apart on Scatter.');
    var pat = el('div', 'pattern'); for (var i = 0; i < 16; i++) pat.appendChild(el('i'));
    gw.appendChild(el('div', 'live', 'Pattern <span class="firm"><i id="firmBar"></i></span>'));
    gw.appendChild(pat);
    U.patternDots = pat.children;
  })();

  /* Effects page (tap FX) */
  (function () {
    var p = pages.effects, F = MA.fx;
    var pct = function (v) { return v + '%'; };
    function fx(sec, key, label, fmt) { return { label: label, min: 0, max: 100, get: function () { return F[sec][key]; }, set: function (v) { F[sec][key] = v; MA.setFx(sec, key); }, fmt: fmt || pct }; }
    var g = group(p, 'Sky', 'plate reverb');
    slider(g, fx('sky', 'mix', 'Mix')); slider(g, fx('sky', 'size', 'Size', function (v) { return (1.2 + v / 100 * 4.3).toFixed(1) + ' s'; }));
    var g2 = group(p, 'Echo', 'follows Spin');
    slider(g2, fx('echo', 'mix', 'Mix')); slider(g2, fx('echo', 'fb', 'Repeats'));
    seg(g2, 'Time', MA.DIVS.map(function (d) { return { key: d.key, name: d.name.replace(' dotted', '·').replace(' triplet', 'T') , about: d.name }; }),
      function () { return F.echo.div; }, function (k) { F.echo.div = k; MA.setFx('echo', 'div'); });
    var g3 = group(p, 'Shimmer', 'octave-up tail');
    slider(g3, fx('shimmer', 'mix', 'Mix')); slider(g3, fx('shimmer', 'fb', 'Climb'));
    var g4 = group(p, 'Gust', 'on every Scatter');
    slider(g4, fx('gust', 'amt', 'Amount'));
    var t = el('button', 'chip wide', 'Scatter now to hear it'); t.onclick = function () { U.scatter(); }; g4.appendChild(t);
  })();

  /* tabs */
  U.page = 'sky';
  U.showPage = function (name) {
    U.page = name;
    Object.keys(pages).forEach(function (k) { pages[k].hidden = k !== name; });
    document.querySelectorAll('.tabs button').forEach(function (b) { var on = b.dataset.page === name; b.classList.toggle('on', on); b.setAttribute('aria-selected', on); });
  };
  document.querySelectorAll('.tabs button').forEach(function (b) { b.onclick = function () { U.showPage(b.dataset.page); }; });
  U.showPage('sky');

  /* ---------------- motif ribbon: the 16 memory slots ---------------- */
  var pills = [];
  for (var i = 0; i < 16; i++) { var b = el('div', 'pill', '<i class="dot"></i><span class="nm"></span>'); $('ribbon').appendChild(b); pills.push(b); }
  var ribbonSig = '';
  function drawRibbon(view) {
    var play = Math.floor(view.phase * view.steps) % view.steps, sig = play + '|' + M.hold;
    for (var k = 0; k < view.steps; k++) { var m = view.mem[k]; sig += m.on ? m.midi + ':' + m.gen + ':' + Math.min(4, M.slotAge[k]) + ',' : '-,'; }
    if (sig === ribbonSig) return;
    ribbonSig = sig;
    for (var j = 0; j < pills.length; j++) {
      var p = pills[j], mm = view.mem[j], rest = !mm.on;
      p.classList.toggle('rest', rest); p.classList.toggle('play', j === play); p.classList.toggle('hatch', !rest && mm.gen > 0); p.classList.toggle('beat', j % 4 === 0);
      if (rest) { p.querySelector('.nm').textContent = '·'; p.style.background = ''; p.style.borderColor = ''; p.removeAttribute('title'); continue; }
      var c = M.NOTE_COLORS[mm.midi % 12], conf = Math.min(1, M.slotAge[j] / 4);
      p.style.setProperty('--c', c); p.style.setProperty('--y', (10 + 70 * mm.note / 36).toFixed(1) + '%');
      p.style.background = 'linear-gradient(180deg, ' + c + Math.round(24 + conf * 70).toString(16).padStart(2, '0') + ', rgba(255,255,255,.02))';
      p.style.borderColor = conf > 0.6 ? c : 'rgba(255,255,255,.1)';
      p.querySelector('.nm').textContent = M.midiName(mm.midi);
      p.title = 'Step ' + (j + 1) + ': ' + M.midiName(mm.midi) + (mm.gen > 0 ? ' (a hatchling)' : '');
    }
  }

  /* ---------------- scale wheel ---------------- */
  var Wh = $('wheel'), segs = [], wheelHit = new Float32Array(12), wheelHTML = '';
  for (var w = 0; w < 12; w++) {
    var a0 = w * 30 - 15 + 1.2, a1 = w * 30 + 15 - 1.2, Pp = function (r, a) { return [Math.cos((a - 90) * Math.PI / 180) * r, Math.sin((a - 90) * Math.PI / 180) * r]; };
    var p0 = Pp(98, a0), p1 = Pp(98, a1), p2 = Pp(64, a1), p3 = Pp(64, a0), tp = Pp(81, w * 30);
    wheelHTML += '<path class="seg" data-i="' + w + '" d="M' + p0[0] + ' ' + p0[1] + 'A98 98 0 0 1 ' + p1[0] + ' ' + p1[1] + 'L' + p2[0] + ' ' + p2[1] + 'A64 64 0 0 0 ' + p3[0] + ' ' + p3[1] + 'Z"><title>' + M.NOTE_NAMES[w] + '</title></path><text x="' + tp[0] + '" y="' + tp[1] + '">' + M.NOTE_NAMES[w] + '</text>';
  }
  Wh.innerHTML = wheelHTML + '<circle r="56" fill="rgba(4,5,13,.6)" stroke="rgba(170,190,255,.14)"/><text id="wRoot" y="-8" style="font-size:26px;font-weight:300">F</text><text id="wMode" y="18" style="font-size:9px;letter-spacing:.12em;fill:#A3AED3">LYDIAN</text>' +
    '<circle id="wNext" r="56" fill="transparent" style="cursor:pointer"><title>Next scale (SCL)</title></circle>';
  Wh.querySelectorAll('.seg').forEach(function (p) { segs.push(p); p.addEventListener('click', function () { U.setRoot(+p.dataset.i); }); });
  $('wNext').addEventListener('click', function () { U.nextScale(); });
  function drawWheel() {
    var thr = M.threshold(), wts = M.weights();
    segs.forEach(function (p, i) {
      var rel = (i - M.v.root + 12) % 12, inS = M.inScale(rel), on = wts[rel] >= thr, h = wheelHit[i];
      p.setAttribute('fill', inS ? M.NOTE_COLORS[i] : 'rgba(255,255,255,.04)');
      p.setAttribute('fill-opacity', inS ? ((on ? 0.5 : 0.14) + 0.5 * h).toFixed(2) : '1');
      p.setAttribute('stroke', rel === 0 ? '#FFD66B' : 'rgba(0,0,0,.3)'); p.setAttribute('stroke-width', rel === 0 ? 2.5 : 1);
      p.style.filter = h > 0.2 ? 'drop-shadow(0 0 ' + (6 * h) + 'px ' + M.NOTE_COLORS[i] + ')' : '';
    });
    $('wRoot').textContent = M.NOTE_NAMES[M.v.root];
    $('wMode').textContent = M.SCALE_NAMES[M.v.scale].toUpperCase();
    $('scaleName').textContent = M.NOTE_NAMES[M.v.root] + ' ' + M.SCALE_NAMES[M.v.scale];
  }
  U.setRoot = function (pc) { M.set('root', pc); MP.touch('Root', M.NOTE_NAMES[pc], pc / 11); refreshAll(); };
  U.nextScale = function () { var s = (M.v.scale + 1) % M.SCALE_NAMES.length; M.set('scale', s); MP.touch('Scale', M.SCALE_NAMES[s], s / 9); refreshAll(); };

  /* ---------------- seed fingerprint ---------------- */
  var Fc = $('finger'), fx = Fc.getContext('2d'), fpar = [], gcd = function (a, b) { return b ? gcd(b, a % b) : a || 1; };
  function seedFP() {
    var r = MS.rngFor(M.v.seed * 7919 + 3);
    fpar = [0, 1, 2].map(function (i) { return { R: 60 + r() * 40, r: 5 + ((r() * 30) | 0), d: 20 + r() * 55, ph: r() * 6.3, c: i }; });
    $('seedCode').textContent = '#' + M.v.seed;
  }
  function drawFP(t) {
    var C = MS.cur, cols = [C.p, C.s, C.h];
    fx.setTransform(1, 0, 0, 1, 0, 0); fx.clearRect(0, 0, 400, 400); fx.translate(200, 200); fx.globalCompositeOperation = 'lighter';
    var g = fx.createRadialGradient(0, 0, 0, 0, 0, 190); g.addColorStop(0, rgb(C.p, 0.18)); g.addColorStop(1, rgb(C.p, 0)); fx.fillStyle = g; fx.fillRect(-200, -200, 400, 400);
    fpar.forEach(function (qq, k) {
      fx.save(); fx.rotate(qq.ph + (MS.reduced ? 0 : t * 0.04 * (k % 2 ? -1 : 1))); fx.strokeStyle = rgb(cols[k], 0.55); fx.lineWidth = 1.1; fx.beginPath();
      var R = qq.R, r = qq.r, d = qq.d, s = (R + r) / r;
      for (var i = 0; i <= 720; i++) { var a = i / 720 * 6.2832 * r / gcd(R | 0, r); var x = (R + r) * Math.cos(a) - d * Math.cos(s * a), y = (R + r) * Math.sin(a) - d * Math.sin(s * a); if (i) fx.lineTo(x * 1.15, y * 1.15); else fx.moveTo(x * 1.15, y * 1.15); }
      fx.stroke(); fx.restore();
    });
    fx.globalCompositeOperation = 'source-over';
  }

  /* ---------------- glyph ---------------- */
  var gl = ''; for (var gi = 0; gi < 9; gi++) { var ga = gi * 0.9, gr = 4 + gi * 1.9; gl += '<circle cx="' + (20 + Math.cos(ga) * gr).toFixed(2) + '" cy="' + (20 + Math.sin(ga) * gr).toFixed(2) + '" r="' + (3.2 - gi * 0.28).toFixed(2) + '" fill="var(--p)" opacity="' + (1 - gi * 0.08).toFixed(2) + '"/>'; }
  $('glyph').innerHTML = gl;

  /* ---------------- header: state steps, transport ---------------- */
  var steps = [].slice.call(document.querySelectorAll('.stepper .step'));
  steps[3].title = 'Click to scatter the flock'; steps[3].classList.add('clickable');
  steps[3].addEventListener('click', function () { U.scatter(); });
  function drawSteps(view) {
    var st = view.state, pr;
    if (st === 0) pr = view.focus / 0.35;
    else if (st === 1) pr = view.lock / 0.95;
    else if (st === 2) pr = 1;
    else pr = (view.tick - M.stateSince) / M.E.ticks_per_bar(M.e);
    pr = Math.max(0, Math.min(1, pr));
    steps.forEach(function (b, j) { b.classList.toggle('on', j === st); b.querySelector('b').style.width = j === st ? (pr * 100).toFixed(1) + '%' : '0'; });
  }
  var start = $('start'), wake = $('wake');
  function playLabel() {
    if (!MA.on) { start.textContent = 'Start sound'; return; }
    start.textContent = M.running ? 'Stop' : 'Play'; start.classList.add('running');
  }
  function startSound() {
    return MA.start().then(function () {
      MA.setVolume(+$('vol').value);
      if (!M.running) M.setRunning(true);
      wake.classList.add('gone'); playLabel();
    }).catch(function (err) { toast('Sound could not start: ' + err.message); });
  }
  U.playStop = function () { if (!MA.on) { startSound(); return; } M.setRunning(!M.running); playLabel(); };
  start.onclick = U.playStop;
  wake.onclick = startSound;
  $('vol').oninput = function (e) { MA.setVolume(+e.target.value); };
  U.toggleHold = function () { M.setHold(!M.hold); toast(M.hold ? 'Motif held (Slip is 0 while held)' : 'Hold released'); };
  $('hold').onclick = U.toggleHold;
  U.scatter = function () { M.scatter(); MP.touch('Scatter!', 'Gust', 1); };
  $('scatterNow').onclick = U.scatter;
  function setReduced(on) { MS.reduced = on; $('rm').setAttribute('aria-pressed', on); body.classList.toggle('reduced', on); }
  $('rm').onclick = function () { setReduced(!MS.reduced); };
  $('newSeed').onclick = function () { M.set('seed', 1 + ((Math.random() * 9998) | 0)); toast('New seed #' + M.v.seed); };
  var bpm = $('bpm'), by = null;
  bpm.parentElement.addEventListener('pointerdown', function (e) { by = e.clientY; });
  addEventListener('pointermove', function (e) { if (by == null) return; var d = Math.round((by - e.clientY) / 3); if (d) { M.set('spin', M.v.spin + d); by = e.clientY; MP.touch('Spin', M.word('spin'), (M.v.spin - 20) / 140); } });
  addEventListener('pointerup', function () { by = null; });
  bpm.addEventListener('keydown', function (e) {
    if (e.key === 'ArrowUp') { M.set('spin', M.v.spin + 1); e.preventDefault(); e.stopPropagation(); }
    if (e.key === 'ArrowDown') { M.set('spin', M.v.spin - 1); e.preventDefault(); e.stopPropagation(); }
  });
  refreshers.push(function () {
    bpm.textContent = M.v.spin; bpm.setAttribute('aria-valuenow', M.v.spin);
    $('hold').setAttribute('aria-pressed', M.hold); $('hold').classList.toggle('on', M.hold);
  });

  /* ---------------- FM-1 buttons and keys ---------------- */
  var B = MP.BTN;
  U.button = function (id, kind) {
    if (id === B.PLAY) U.playStop();
    else if (id === B.REC) U.toggleHold();
    else if (id === B.FX) { if (kind === 'hold') U.scatter(); else U.showPage('effects'); }
    else if (id === B.HOME) U.showPage('sky');
    else if (id === B.ARP) U.showPage('birds');
    else if (id === B.ENV || id === B.LFO) U.showPage('voice');
    else if (id === B.EDIT) U.showPage('layers');
    else if (id === B.SCL) U.nextScale();
    else if (id === B.SEQ) { var i = M.PRESETS.map(function (p) { return p.key; }).indexOf(M.preset); U.loadPreset(M.PRESETS[(i + 1) % M.PRESETS.length].key); }
    else if (id === B.GLO) { MP.glo = !MP.glo; MP.redrawBase(); MP.touch('GLO', MP.glo ? 'KNOB1 Altitude · KNOB2 Spin' : 'off', MP.glo ? 1 : 0); }
    else if (id === 0 || id === 1) { MP.octave = Math.max(-2, Math.min(2, MP.octave + (id ? 1 : -1))); MP.touch('Octave', (MP.octave > 0 ? '+' : '') + MP.octave, (MP.octave + 2) / 4); }
    else if (id === B.SAVE) MP.touch('Save', 'not in the browser', 0);
    refreshAll();
  };
  /* a key on the FM-1 drawing: plays its note and sets the root */
  U.key = function (n) {
    var midi = 53 + n + 12 * MP.octave;
    U.setRoot(((midi % 12) + 12) % 12);
    playNote(midi);
  };
  function playNote(midi) {
    if (!MA.on) { toast('Press Start sound first'); return; }
    MA.playKey(midi);
    var ev = { type: 'key', midi: midi, bird: -1, gen: 0 }; MP.onEvent(ev); wheelHit[midi % 12] = 1;
  }

  /* ---------------- computer keyboard ---------------- */
  var ROW = 'qwertyuiop';
  addEventListener('keydown', function (e) {
    if (e.metaKey || e.ctrlKey || e.altKey || e.repeat) return;
    var tg = e.target.tagName;
    if (tg === 'INPUT' || tg === 'SELECT' || tg === 'TEXTAREA') return;
    var k = e.key.toLowerCase(), r = ROW.indexOf(k);
    if (r >= 0) { var notes = M.scaleNotes(60 + M.v.root + 12 * MP.octave, 10); if (notes[r] !== undefined) playNote(notes[r]); return; }
    if (k === ' ') { e.preventDefault(); U.playStop(); }
    else if (k === 's') U.scatter();
    else if (k === 'h') U.toggleHold();
    else if (k === 'n') $('newSeed').onclick();
    else if (k === 'z') setReduced(!MS.reduced);
    else if (k === 'm') { MA.setMuted(!MA.muted); toast(MA.muted ? 'Muted (M)' : 'Sound on'); }
    else if (k === '1' || k === '2' || k === '3') U.loadPreset(M.PRESETS[+k - 1].key);
    else return;
    refreshAll();
  });

  /* ---------------- toasts (small messages) ---------------- */
  var toastEl = el('div', 'toast'); body.appendChild(toastEl); var toastT = null;
  function toast(msg) { toastEl.textContent = msg; toastEl.classList.add('show'); clearTimeout(toastT); toastT = setTimeout(function () { toastEl.classList.remove('show'); }, 2400); }
  U.toast = toast;

  /* ---------------- captions ---------------- */
  function scaleText() { return M.NOTE_NAMES[M.v.root] + ' ' + M.SCALE_NAMES[M.v.scale]; }
  function caption(st) {
    var t, s;
    if (!M.running) { t = 'Paused'; s = 'Press Play (or Space) and the flock flies on.'; }
    else if (st === 0) { t = 'Wander'; s = 'Notes float freely through ' + scaleText() + '.'; }
    else if (st === 1) { t = 'Flock'; s = M.v.settle < 61 ? 'The birds gather, but Settle is below 61 so they won’t land. Turn Settle up to lock a motif.' : 'The birds find their homes. A tune is forming.'; }
    else if (st === 2) { t = 'Motif locked'; s = M.constName + '. The constellation is the melody.' + (M.hold ? ' Held.' : ''); }
    else { t = 'Scatter'; s = 'A gust! The flock breaks and a few notes change.'; }
    $('caption').innerHTML = '<strong>' + t + '</strong><span>' + s + '</span>';
    $('constName').textContent = st === 2 ? M.constName : (M.constName ? M.constName + ' (last)' : 'waiting for the flock to land');
  }
  var shownState = -1;
  M.on('param', function (k) {
    if (k === 'seed') seedFP();
    if (k === 'spin' && MA.on) MA.setTempo();
    refreshAll();
    caption(shownState < 0 ? 0 : shownState);
  });
  M.on('preset', function () { seedFP(); refreshAll(); });
  M.on('hold', function () { refreshAll(); caption(shownState); });
  M.on('running', function () { caption(shownState); playLabel(); });

  /* ---------------- Real firmware (only when served by emulator/serve.py) ---------------- */
  (function () {
    if (!/^https?:$/.test(location.protocol) || !window.fetch) return;   // opened from Finder: no emulator, no toggle
    fetch('/my-firmware/list.json', { cache: 'no-store' }).then(function (r) { return r.ok ? r.json() : null; }).then(function (list) {
      if (!list) return;
      $('fwBox').hidden = false;
      var has = list.some(function (x) { return x.id === 'my-murmur'; });
      $('fwInfo').textContent = has ? 'newest murmur.fwsc in emulator/my-firmware' : 'no murmur.fwsc in emulator/my-firmware yet';
      var on = false;
      $('fwToggle').onclick = function () {
        on = !on;
        $('fwToggle').setAttribute('aria-pressed', on);
        $('device').hidden = on; $('fwSlot').hidden = !on; MP.visible = !on;
        $('devTitle').textContent = on ? 'real firmware (emulator)' : 'drawn panel';
        $('devNote').textContent = on ? 'The live emulator runs the real Murmur firmware at 240 MHz. This page’s own sound is muted while it plays.' : 'The real FM-1 layout: 240×240 colour screen, 7 knobs, 14 lit buttons, 27 lit keys. Click it to open it big and play it.';
        if (on) {
          var f = document.createElement('iframe');
          f.src = location.origin + '/?fw=my-murmur&mhz=240&embed=1'; f.allow = 'autoplay; midi'; f.title = 'FM-1 emulator running Murmur';
          $('fwSlot').appendChild(f);
          MA.setMuted(true);
        } else { $('fwSlot').innerHTML = ''; MA.setMuted(false); }
      };
    }).catch(function () { /* not our server: keep the toggle hidden */ });
  })();

  /* ---------------- live bits on the pages ---------------- */
  function drawLive(view) {
    if (U.page === 'birds') {
      var cores = 0, hatch = 0; view.birds.forEach(function (b) { if (b.alive) { if (b.core) cores++; else hatch++; } });
      $('flockCount').textContent = cores + (cores === 1 ? ' bird' : ' birds') + ' flying';
      $('hatchCount').textContent = hatch ? '+ ' + hatch + (hatch === 1 ? ' hatchling' : ' hatchlings') : '';
    } else if (U.page === 'layers') {
      $('groundNote').textContent = M.midiName(M.ground.midi);
      $('firmBar').style.width = (M.wing.firm * 100).toFixed(0) + '%';
      var play = Math.floor(view.phase * 16) % 16;
      for (var i = 0; i < 16; i++) { var d = U.patternDots[i], w = M.wing.grid[i]; d.style.opacity = (0.12 + 0.88 * Math.min(1, w)).toFixed(2); d.classList.toggle('now', i === play); }
    }
  }

  /* ---------------- main loop ---------------- */
  setInterval(M.pump, 25);
  var last = performance.now() / 1000, frame = 0, lastCss = '', due = [];
  function loop() {
    var pt = performance.now() / 1000, dt = Math.min(0.05, pt - last); last = pt; frame++;
    M.pump();
    var now = M.visualNow(), view = M.view(now);
    due.length = 0; M.due(now, due);
    for (var i = 0; i < due.length; i++) {
      var ev = due[i];
      MS.onEvent(ev, view); MP.onEvent(ev);
      if (ev.type === 'sing') wheelHit[ev.midi % 12] = 1;
      if (ev.type === 'state') { shownState = ev.state; body.dataset.state = ev.name; caption(ev.state); }
    }
    if (shownState !== view.state && !due.length) { shownState = view.state; body.dataset.state = view.name; caption(view.state); }
    MS.draw(view, dt, pt); MP.draw(view, dt);
    drawRibbon(view);
    if (frame % 2 === 0) { drawFP(pt); for (var h = 0; h < 12; h++) wheelHit[h] *= 0.82; drawWheel(); drawLive(view); }
    drawSteps(view);
    $('lockBar').style.width = (MP.lockShown * 100).toFixed(1) + '%'; $('lockPct').textContent = Math.round(MP.lockShown * 100) + '%';
    if (frame % 4 === 0) {
      var C = MS.cur, s = css(C.p) + css(C.s) + css(C.h);
      if (s !== lastCss) { lastCss = s; var r = document.documentElement.style; r.setProperty('--p', css(C.p)); r.setProperty('--s', css(C.s)); r.setProperty('--h', css(C.h)); r.setProperty('--g', css(C.g)); }
    }
    requestAnimationFrame(loop);
  }
  MS.resize(); seedFP(); refreshAll(); drawWheel(); setReduced(MS.reduced); caption(0); playLabel();
  requestAnimationFrame(loop);
})();
