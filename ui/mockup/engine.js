/* Murmuration bridge: connects the REAL Murmur engine to the page.
 *
 * The engine itself lives in research/generative-lab/murmur-core.js + murmur-engine.js (the exact twin of
 * firmware/app/murmur/murmur.c). This file does NOT change the engine; it only:
 *   1. keeps the page's control values (0..100 like the FM-1 pages) and turns them into engine units,
 *   2. runs the engine at 1000 ticks a second from a look-ahead scheduler on the audio clock, so every note
 *      is booked on the audio clock a little ahead of time and lands exactly on its tick,
 *   3. keeps short "snapshots" of the flock so the drawing shows the birds as they are at the moment you HEAR
 *      them (the engine runs about 0.12 s ahead of the speakers),
 *   4. works out the extra sound layers the engine doesn't make itself: Ground (the motif's home note, which
 *      changes only when the motif changes) and Wingbeats (a soft percussion pattern that firms up in Motif
 *      and falls apart on Scatter).
 * No DOM in here, so the node smoke test (tests/smoke.mjs) loads this very file.
 */
(function (root) {
  'use strict';
  var Mu = root.Murmur;
  if (!Mu || !Mu.engine) throw new Error('Load murmur-core.js and murmur-engine.js before engine.js');
  var E = Mu.engine, C = Mu.core;
  var POS_ONE = C.POS_ONE, POS_MASK = C.POS_MASK;

  var M = root.M = { E: E, C: C };
  var listeners = {};
  M.on = function (k, f) { (listeners[k] = listeners[k] || []).push(f); };
  M.emit = function (k, a) { var l = listeners[k]; if (l) for (var i = 0; i < l.length; i++) l[i](a); };

  /* ---------------- looks: colours from ui/design-concept.md ---------------- */
  M.PAL = {
    wander: { p: '#4FA3FF', s: '#2B4BD8', h: '#9BE7FF', g: '#0B1A4A' },
    flock: { p: '#2EF2B5', s: '#9B5CFF', h: '#FF5FD2', g: '#16123F' },
    motif: { p: '#FFD66B', s: '#FFB13B', h: '#FFF6DC', g: '#1E1630' },
    scatter: { p: '#FF6A3D', s: '#FF2E63', h: '#FFE45C', g: '#2A0E1E' }
  };
  M.NOTE_COLORS = ['#FF5A6E', '#FF7A45', '#FFA234', '#FFC93C', '#E4EA4A', '#9BE15D', '#3FD98A', '#2EDCC8', '#3BB8FF', '#5B8CFF', '#8E6BFF', '#D45CFF'];
  M.NOTE_NAMES = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
  M.STATES = ['wander', 'flock', 'motif', 'scatter'];
  M.STATE_LABEL = ['Wander', 'Flock', 'Motif', 'Scatter'];
  M.SCALE_NAMES = C.SCALES.map(function (s) { return s.name; });
  M.midiName = function (m) { return M.NOTE_NAMES[((m % 12) + 12) % 12] + (Math.floor(m / 12) - 1); };

  /* ---------------- controls: the agreed names (plan/game-plan.md decision 4) ----------------
   * q15: true = 0..100 on the page, value x 32767 / 100 in the engine (plan/presets.md). */
  function words(list) { return function (v) { return list[Math.min(list.length - 1, Math.floor(v / 100 * list.length))]; }; }
  M.CONTROLS = {
    settle: { id: E.P_SETTLE, name: 'Settle', hw: 'KNOB1', q15: true, min: 0, max: 100,
      word: function (v) { return v < 25 ? 'Free' : v < 45 ? 'Loose' : v < 61 ? 'Gathering' : v < 80 ? 'Roosting' : 'Devoted'; },
      hint: 'How strongly the birds come home. Above 60 they land and lock a motif.' },
    slip: { id: E.P_SLIP, name: 'Slip', hw: 'KNOB2', q15: true, min: 0, max: 100, word: words(['Steadfast', 'Wavering', 'Slippery', 'Wild']),
      hint: 'How often a locked motif breaks free, and how many notes change when it does.' },
    grow: { id: E.P_GROW, name: 'Grow', hw: 'KNOB3', q15: true, min: 0, max: 100, word: words(['Bare', 'Sprouting', 'Blossom', 'Overgrown']),
      hint: 'Hatchlings: new notes that grow out of the motif and fly off.' },
    wind: { id: E.P_WIND, name: 'Wind', hw: 'KNOB4', q15: true, min: 0, max: 100, word: words(['Still', 'Breezy', 'Gusty', 'Gale']),
      hint: 'Turbulence while the birds wander.' },
    harmony: { id: E.P_HARMONY, name: 'Harmony', hw: 'SELECT', q15: true, min: 0, max: 100,
      word: function (v) { return v < 8 ? 'Root only' : v < 35 ? 'Sparse' : v < 65 ? 'Open' : v < 92 ? 'Rich' : 'Every note'; },
      hint: 'Which notes of the scale are allowed: from just the root to every scale note.' },
    birds: { id: E.P_BIRDS, name: 'Birds', hw: 'ALGORITHM', min: 1, max: 8, step: 1,
      word: function (v) { return v + (v === 1 ? ' bird' : ' birds'); }, hint: 'Size of the core flock (hatchlings come on top, up to 12).' },
    altitude: { id: E.P_ALTITUDE, name: 'Altitude', hw: 'GLO+KNOB1', q15: true, min: 0, max: 100, word: words(['Low', 'Middle', 'High', 'Soaring']),
      hint: 'Where the flock likes to fly: low notes to high notes.' },
    spin: { id: E.P_SPIN, name: 'Spin', hw: 'GLO+KNOB2', min: 20, max: 160, step: 1, word: function (v) { return v + ' BPM'; },
      hint: 'Tempo. The dawn line crosses the sky once per bar.' },
    scale: { id: E.P_SCALE, name: 'Scale', hw: 'SCL', min: 0, max: C.SCALES.length - 1, step: 1, word: function (v) { return M.SCALE_NAMES[v]; } },
    root: { id: E.P_ROOT, name: 'Root', hw: 'keys', min: 0, max: 11, step: 1, word: function (v) { return M.NOTE_NAMES[v]; } },
    seed: { id: -1, name: 'Seed', hw: 'PRESETS', min: 1, max: 9999, step: 1, word: function (v) { return '#' + v; },
      hint: 'The flock’s personality. Same seed, same journey.' }
  };
  M.HERO = ['settle', 'slip', 'grow', 'wind'];
  M.MORE = ['harmony', 'birds', 'altitude', 'spin', 'seed'];

  /* ---------------- presets: copied exactly from plan/presets.md ---------------- */
  M.PRESETS = [
    { key: 'starling', name: 'Starling', feel: 'busy, restless, swirling',
      v: { settle: 55, slip: 45, grow: 60, wind: 70, birds: 8, altitude: 60, harmony: 85, spin: 96, scale: 2, root: 2, seed: 1 } },
    { key: 'heron', name: 'Heron', feel: 'slow, stately; settles into a long, calm motif',
      v: { settle: 85, slip: 15, grow: 30, wind: 25, birds: 4, altitude: 40, harmony: 60, spin: 60, scale: 3, root: 5, seed: 2 } },
    { key: 'fireflies', name: 'Fireflies', feel: 'sparse, high, twinkling; many short-lived hatchlings',
      v: { settle: 40, slip: 60, grow: 80, wind: 50, birds: 5, altitude: 80, harmony: 70, spin: 84, scale: 5, root: 9, seed: 3 } }
  ];

  /* ---------------- live values ---------------- */
  M.v = {};
  M.preset = null;          // key of the preset last loaded (null once a control moves away from it? no: kept as "based on")
  M.hold = false;           // REC: hold the motif (emulated: the engine has no hold, so Slip goes to 0 while held)
  M.running = true;         // PLAY: the flock moves (the page starts silent; sound comes with the Start button)
  M.e = null;               // the engine
  var STEPS = 16;
  var q15 = function (v) { return Math.round(v * 32767 / 100); };
  function toEngine(key, v) { var c = M.CONTROLS[key]; return c.q15 ? q15(v) : Math.round(v); }
  function clampCtl(key, v) {
    var c = M.CONTROLS[key];
    v = Math.max(c.min, Math.min(c.max, +v));
    return c.step ? Math.round(v) : Math.round(v * 10) / 10;
  }
  function push(key) {
    var c = M.CONTROLS[key];
    if (!M.e || c.id < 0) return;
    var v = M.v[key];
    if (key === 'slip' && M.hold) v = 0;
    E.murmur_set_param(M.e, c.id, toEngine(key, v));
  }
  /* set one control. Seed re-creates the engine (a seed is a whole new journey). */
  M.set = function (key, v) {
    v = clampCtl(key, v);
    if (M.v[key] === v) return;
    M.v[key] = v;
    if (key === 'seed') M.reinit();
    else push(key);
    if (key === 'scale' || key === 'root' || key === 'harmony') ground.recalc(true);
    M.emit('param', key);
  };
  M.word = function (key, v) { return M.CONTROLS[key].word(v === undefined ? M.v[key] : v); };

  M.applyPreset = function (key) {
    var p = M.PRESETS.filter(function (x) { return x.key === key; })[0] || M.PRESETS[1];
    M.preset = p.key;
    for (var k in p.v) M.v[k] = p.v[k];
    M.reinit();
    M.emit('preset', p.key);
    for (var k2 in p.v) M.emit('param', k2);
  };

  M.setHold = function (on) {
    M.hold = !!on;
    push('slip');
    M.emit('hold', M.hold);
  };

  /* ---------------- clock + look-ahead scheduler ----------------
   * Engine tick n happens at clock time t0 + n / 1000. Every 25 ms pump() runs the engine up to
   * "now + LOOKAHEAD", so notes are booked on the audio clock before they are due. */
  M.TICK_HZ = E.TICK_HZ;
  M.LOOKAHEAD = 0.12;
  M.SNAP = 8;               // a flock snapshot every 8 ticks
  var clockFn = function () { return (root.performance ? root.performance.now() : Date.now()) / 1000; };
  var latencyFn = function () { return 0; };
  var t0 = 0;
  M.now = function () { return clockFn(); };
  /* the moment the listener hears now (audio output has a little delay) */
  M.visualNow = function () { return clockFn() - latencyFn(); };
  M.timeOfTick = function (tick) { return t0 + tick / M.TICK_HZ; };
  M.tickAt = function (time) { return (time - t0) * M.TICK_HZ; };
  function rebase(lead) { t0 = clockFn() + (lead || 0.05) - (M.e ? M.e.tick : 0) / M.TICK_HZ; }
  /* switch to another clock (the AudioContext's) without a jump in the music */
  M.useClock = function (fn, latency) {
    clockFn = fn; latencyFn = latency || function () { return 0; };
    rebase(0.06);
    M.queue.length = 0;
  };
  M.setRunning = function (on) {
    if (on && !M.running) rebase(0.06);
    M.running = !!on;
    M.emit('running', M.running);
  };

  M.queue = [];             // note/state events waiting for their moment on screen
  M.stats = { ticks: 0, events: 0, late: 0, rebases: 0 };
  M.pump = function () {
    if (!M.running || !M.e) return;
    var now = clockFn(), e = M.e;
    var target = Math.floor((now - t0 + M.LOOKAHEAD) * M.TICK_HZ);
    if (target - e.tick > 1000) {            // fell behind by over a second (hidden tab, sleep): skip, don't burst
      rebase(0.05); M.stats.rebases++;
      target = Math.floor((now - t0 + M.LOOKAHEAD) * M.TICK_HZ);
    }
    while (e.tick < target) tickOnce(now);
  };

  /* ---------------- the flock's journey: trackers fed after every tick ---------------- */
  var lastState = 0, lastBar = 0, lastStep = -1;
  M.slotAge = new Int32Array(E.MAX_SLOTS);  // bars each memory slot has kept the same note ("confidence")
  var slotPrevNote = new Int32Array(E.MAX_SLOTS);
  M.cohesion = 0;           // 0..1: share of the core birds sitting at their home
  M.constName = '';
  M.stateSince = 0;         // tick when the current state began

  function tickOnce(now) {
    var e = M.e, tick = e.tick;
    E.murmur_tick(e);
    M.stats.ticks++;
    var when = t0 + tick / M.TICK_HZ;
    if (when < now) M.stats.late++;
    for (var i = 0; i < e.events.length; i++) handleEvent(e.events[i], when);
    e.events.length = 0;
    afterChange(tick, when);
    if (e.bar !== lastBar) { lastBar = e.bar; onBar(when); }
    var step = (e.phase * STEPS) >>> 24;
    if (step !== lastStep) { lastStep = step; onStep(step, when); }
    if (tick % 50 === 0) M.cohesion = cohesion(e);
    if (tick % M.SNAP === 0) snap(e);
  }
  function afterChange(tick, when) {
    var e = M.e;
    if (e.state === lastState) return;
    var prev = lastState;
    lastState = e.state; M.stateSince = tick;
    if (e.state === E.ST_MOTIF) { M.constName = constellationName(); ground.recalc(false, when); }
    if (e.state === E.ST_SCATTER) wing.fallApart();
    var ev = { type: 'state', state: e.state, prev: prev, name: M.STATES[e.state], when: when, tick: tick };
    M.emit('state', ev);
    pushQueue(ev);
  }
  function pushQueue(ev) { if (M.queue.length < 400) M.queue.push(ev); }

  function handleEvent(ev, when) {
    var e = M.e, b = e.birds[ev.bird];
    var out = {
      type: ev.kind === E.EV_CHIRP ? 'chirp' : 'sing', when: when, tick: ev.tick, midi: ev.note, vel: ev.vel,
      dur: ev.dur / M.TICK_HZ, bird: ev.bird, gen: ev.gen, mass: ev.mass, state: ev.state, focus: ev.focus / 32767,
      x: b.th / POS_ONE, y: b.y / POS_ONE, home: b.home
    };
    M.stats.events++;
    if (out.type === 'chirp') wing.learn((out.x * STEPS + 0.5) | 0, 0.9);
    else if (ev.state !== E.ST_MOTIF && ev.state !== E.ST_SCATTER && wing.chance(0.3)) wing.learn((out.x * STEPS + 0.5) | 0, 0.3);
    M.emit('note', out);
    pushQueue(out);
  }

  function onBar(when) {
    var e = M.e;
    for (var k = 0; k < STEPS; k++) {
      var s = e.mem[k];
      if (s.on && s.note === slotPrevNote[k]) M.slotAge[k]++; else M.slotAge[k] = 0;
      slotPrevNote[k] = s.on ? s.note : -1;
    }
    if (e.state === E.ST_MOTIF) ground.recalc(false, when);
    wing.onBar();
    M.emit('bar', { when: when, bar: e.bar, state: e.state });
  }
  function onStep(step, when) {
    var beat = wing.play(step, when);
    var ev = { type: 'step', step: step, when: when, beat: beat };
    M.emit('step', ev);
  }

  function cohesion(e) {
    var cores = 0, homed = 0, tolTh = (POS_ONE / (8 * STEPS)) | 0, tolY = (POS_ONE / (2 * C.NOTE_SPAN)) | 0;
    for (var i = 0; i < E.MAX_BIRDS; i++) {
      var b = e.birds[i];
      if (!b.alive || !b.core) continue;
      cores++;
      if (b.home < 0 || !e.mem[b.home].on) continue;
      if (Math.abs(C.wrap_diff(E.slot_th(e, b.home), b.th)) > tolTh * 3) continue;
      if (Math.abs(C.note_to_y(e.mem[b.home].note) - b.y) > tolY * 3) continue;
      homed++;
    }
    return cores ? homed / cores : 0;
  }

  /* how locked the loop is, 0..1, for the lock meters */
  M.lockAmount = function (state, focus) {
    if (state === E.ST_MOTIF) return 1;
    if (state === E.ST_SCATTER) return 0.05;
    var f = Math.min(1, focus / 0.6);
    return Math.min(0.95, 0.6 * f * f + 0.35 * M.cohesion * f);
  };

  /* ---------------- scale helpers ---------------- */
  M.weights = function () { return C.SCALES[M.v.scale].w; };
  M.threshold = function () { return C.harmony_threshold(q15(M.v.harmony)); };
  /* semitone s above the base note (0..36) is a note the flock can sing right now */
  M.allowed = function (s) { return C.note_allowed(M.weights(), s, M.threshold()); };
  /* pitch class relative to the root is part of the scale at all (for the scale wheel) */
  M.inScale = function (rel) { return M.weights()[((rel % 12) + 12) % 12] > 32; };
  M.baseMidi = function () { return C.BASE_NOTE + M.v.root; };
  M.yOfNote = function (s) { return C.note_to_y(s) / POS_ONE; };   // 0 = bottom (low), 1 = top (high)
  /* in-scale MIDI notes from the root upward (for the computer keyboard) */
  M.scaleNotes = function (fromMidi, count) {
    var out = [], m = fromMidi;
    while (out.length < count && m < 128) { if (M.inScale(m - M.v.root)) out.push(m); m++; }
    return out;
  };

  /* ---------------- Ground: the motif's home note ----------------
   * Recalculated when the flock locks into Motif and when the locked motif changes (a hatchling, a stray);
   * otherwise it holds, so the bass moves only with the motif. */
  var ground = M.ground = {
    midi: 36, sig: '', changedAt: 0,
    recalc: function (force, when) {
      var e = M.e; if (!e) return;
      var count = new Float64Array(12), sig = '';
      for (var k = 0; k < STEPS; k++) { var s = e.mem[k]; if (s.on) { count[s.note % 12] += 1 + s.vel / 127; sig += s.note + ','; } else sig += '-,'; }
      if (!force && sig === this.sig) return;
      this.sig = sig;
      count[0] += 0.75;                                       // the scale's root wins ties
      count[7] += 0.25;                                       // then the fifth
      var best = 0;
      for (var p = 1; p < 12; p++) if (count[p] > count[best]) best = p;
      var midi = 36 + ((M.v.root + best) % 12);
      if (midi > 43) midi -= 12;                               // keep it low: G1..G2
      if (midi !== this.midi || force) {
        this.midi = midi; this.changedAt = when || M.now();
        M.emit('ground', { midi: midi, when: this.changedAt });
      }
    }
  };

  /* ---------------- Wingbeats: soft percussion pattern ----------------
   * Wall chirps (EV_CHIRP) write strong hits into a 16-step pattern; while wandering, some of the flock's own
   * beats write faint ones (chirps alone are rare: the engine only chirps on hard wall bounces).
   * "firm" rises in Motif, so the pattern plays steadily; Scatter shakes it apart. */
  var wing = M.wing = {
    grid: new Float32Array(STEPS), firm: 0, rng: null,
    reset: function (seed) { this.grid.fill(0); this.firm = 0; this.rng = C.rng_make(seed | 0, 7); },
    chance: function (p) { return C.rng_q15(this.rng) < p * 32767; },
    learn: function (step, w) { step = ((step % STEPS) + STEPS) % STEPS; this.grid[step] = Math.min(1, this.grid[step] + w); },
    hits: function () { var n = 0; for (var i = 0; i < STEPS; i++) if (this.grid[i] > 0.35) n++; return n; },
    onBar: function () {
      var st = M.e.state, tgt = st === E.ST_MOTIF ? 1 : st === E.ST_FLOCK ? 0.4 : st === E.ST_SCATTER ? 0 : 0.12;
      this.firm += (tgt - this.firm) * (st === E.ST_MOTIF ? 0.3 : 0.5);
      if (st === E.ST_WANDER) for (var i = 0; i < STEPS; i++) this.grid[i] *= 0.92;   // old wingbeats fade while wandering
      if (st === E.ST_MOTIF && this.hits() < 3) this.euclid(3 + (this.rng.s & 1) * 2);
    },
    /* not enough wingbeats learned to make a groove: lay an even pattern (like AMB-1's Euclid helper) */
    euclid: function (n) {
      var best = 0; for (var i = 1; i < STEPS; i++) if (this.grid[i] > this.grid[best]) best = i;
      for (var k = 0; k < n; k++) this.learn(best + Math.floor(k * STEPS / n), 0.6);
    },
    fallApart: function () {
      var g = new Float32Array(STEPS);
      for (var i = 0; i < STEPS; i++) {
        if (this.grid[i] <= 0) continue;
        var j = (i + C.rng_below(this.rng, 5) - 2 + STEPS) % STEPS;     // hits slide up to 2 steps away
        g[j] = Math.max(g[j], this.grid[i] * 0.5);
      }
      this.grid = g; this.firm = 0;
    },
    /* called on every step: returns a beat {vel, accent, jitter} or null */
    play: function (step, when) {
      var w = this.grid[step]; if (w <= 0.05) return null;
      var st = M.e.state, steady = this.firm > 0.8 && st === E.ST_MOTIF;
      var go = steady ? w > 0.35 : (w > 0.5 - 0.3 * this.firm && this.chance(this.firm * w + 0.04));
      if (!go) return null;
      return { vel: Math.min(1, w) * (0.45 + 0.55 * this.firm), accent: step % 4 === 0, step: step,
        jitter: st === E.ST_SCATTER ? (C.rng_q15(this.rng) / 32767 - 0.5) * 0.06 : 0 };
    }
  };

  /* ---------------- constellation names ---------------- */
  var NAMES_A = ['Silver', 'Sleeping', 'Wandering', 'Hollow', 'Ember', 'Quiet', 'Northern', 'Glass', 'Lantern', 'Velvet', 'Paper', 'Distant', 'Copper', 'Winter', 'Low', 'Amber'];
  var NAMES_B = ['Heron', 'Starling', 'Swift', 'Lyre', 'Kestrel', 'Wren', 'Moth', 'Kite', 'Crane', 'Owl', 'Finch', 'Harp', 'Comet', 'Willow', 'Swan', 'Plover'];
  function constellationName() {
    var e = M.e, h = C.rng_hash(e.seed | 0);
    for (var k = 0; k < STEPS; k++) h = Math.imul(h ^ (e.mem[k].on ? e.mem[k].note + 1 : 0), 16777619) >>> 0;
    h = C.rng_hash(h | 0);
    return 'The ' + NAMES_A[h % NAMES_A.length] + ' ' + NAMES_B[(h >>> 8) % NAMES_B.length];
  }

  /* ---------------- snapshots: what the flock looked like at each moment ----------------
   * A ring of 64 snapshots, one every 8 ticks (512 ms of history: more than the 120 ms look-ahead). */
  var NB = E.MAX_BIRDS, NS = E.MAX_SLOTS, RING = 64;
  var ring = [], ringHead = -1, ringCount = 0;
  for (var r = 0; r < RING; r++) ring.push({ tick: 0, phase: 0, state: 0, focus: 0, bar: 0,
    b: new Float64Array(NB * 6), m: new Int32Array(NS * 4) });
  function snap(e) {
    ringHead = (ringHead + 1) % RING; ringCount = Math.min(RING, ringCount + 1);
    var s = ring[ringHead];
    s.tick = e.tick; s.phase = e.phase; s.state = e.state; s.focus = e.focus; s.bar = e.bar;
    for (var i = 0; i < NB; i++) {
      var b = e.birds[i], o = i * 6;
      s.b[o] = b.alive ? 1 : 0; s.b[o + 1] = b.th; s.b[o + 2] = b.y; s.b[o + 3] = b.home; s.b[o + 4] = b.gen; s.b[o + 5] = b.mass;
    }
    for (var k = 0; k < NS; k++) {
      var m = e.mem[k], q = k * 4;
      s.m[q] = m.on; s.m[q + 1] = m.note; s.m[q + 2] = m.owner; s.m[q + 3] = m.gen;
    }
  }
  /* the view used by every drawing: one reused object, no garbage per frame */
  var view = { tick: 0, phase: 0, state: 0, name: 'wander', focus: 0, bar: 0, lock: 0, steps: STEPS, birds: [], mem: [] };
  for (var i0 = 0; i0 < NB; i0++) view.birds.push({ i: i0, alive: false, x: 0, y: 0, home: -1, gen: 0, mass: 1, core: true });
  for (var k0 = 0; k0 < NS; k0++) view.mem.push({ k: k0, on: false, note: 0, midi: 0, owner: -1, gen: 0, x: k0 / STEPS, y: 0 });
  function lerpWrap(a, b, f) { var d = ((b - a + POS_ONE * 1.5) % POS_ONE) - POS_ONE / 2; return ((a + d * f) % POS_ONE + POS_ONE) % POS_ONE; }
  M.view = function (time) {
    if (!ringCount) { if (M.e) snap(M.e); else return view; }
    var T = M.tickAt(time === undefined ? M.visualNow() : time);
    var newest = ring[ringHead], a = newest, b = newest;
    if (T < newest.tick) {
      for (var n = 1; n < ringCount; n++) {
        var s = ring[(ringHead - n + RING) % RING];
        b = a; a = s;
        if (s.tick <= T) break;
      }
    }
    var f = (b === a || b.tick === a.tick) ? 0 : Math.max(0, Math.min(1, (T - a.tick) / (b.tick - a.tick)));
    view.tick = a.tick + (b.tick - a.tick) * f;
    view.phase = lerpWrap(a.phase, b.phase, f) / POS_ONE;
    view.state = a.state; view.name = M.STATES[a.state]; view.focus = a.focus / 32767; view.bar = a.bar;
    view.lock = M.lockAmount(a.state, view.focus);
    for (var i = 0; i < NB; i++) {
      var o = i * 6, vb = view.birds[i], alive = a.b[o] === 1, same = alive && b.b[o] === 1 && b.b[o + 4] === a.b[o + 4];
      vb.alive = alive;
      if (!alive) continue;
      vb.x = (same ? lerpWrap(a.b[o + 1], b.b[o + 1], f) : a.b[o + 1]) / POS_ONE;
      vb.y = (same ? a.b[o + 2] + (b.b[o + 2] - a.b[o + 2]) * f : a.b[o + 2]) / POS_ONE;
      vb.home = a.b[o + 3]; vb.gen = a.b[o + 4]; vb.mass = a.b[o + 5]; vb.core = vb.gen === 0;
    }
    var base = M.baseMidi();
    for (var k = 0; k < NS; k++) {
      var q = k * 4, vm = view.mem[k];
      vm.on = a.m[q] === 1 && k < STEPS; vm.note = a.m[q + 1]; vm.midi = base + vm.note; vm.owner = a.m[q + 2]; vm.gen = a.m[q + 3];
      vm.y = vm.on ? M.yOfNote(vm.note) : 0;
    }
    return view;
  };
  /* events whose moment has come (for flashes and ripples) */
  M.due = function (time, out) {
    out = out || [];
    var t = time === undefined ? M.visualNow() : time, keep = 0;
    for (var i = 0; i < M.queue.length; i++) {
      var ev = M.queue[i];
      if (ev.when <= t) out.push(ev); else M.queue[keep++] = ev;
    }
    M.queue.length = keep;
    return out;
  };

  /* ---------------- (re)start the engine ---------------- */
  M.reinit = function () {
    M.e = E.murmur_init(M.v.seed >>> 0);
    for (var key in M.CONTROLS) if (M.CONTROLS[key].id >= 0 && key in M.v) push(key);
    E.murmur_set_param(M.e, E.P_STEPS, STEPS);
    lastState = M.e.state; lastBar = 0; lastStep = -1; M.stateSince = 0;
    M.slotAge.fill(0); slotPrevNote.fill(-1); M.cohesion = 0; M.constName = '';
    ringHead = -1; ringCount = 0; M.queue.length = 0;
    ground.sig = ''; ground.recalc(true);
    wing.reset(M.v.seed);
    rebase(0.05);
    snap(M.e);
    M.emit('reinit', M.e);
  };

  /* Scatter! (hold FX on the FM-1). The engine scatters on its current tick. */
  M.scatter = function () {
    if (!M.e) return;
    E.murmur_scatter_now(M.e);
    afterChange(M.e.tick, M.timeOfTick(M.e.tick));
  };

  /* ---------------- first values ---------------- */
  M.applyPreset('heron');
})(typeof window !== 'undefined' ? window : globalThis);
