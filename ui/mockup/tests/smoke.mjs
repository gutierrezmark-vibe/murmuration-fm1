// Murmuration browser version: smoke test (no browser needed).
// Run:  /opt/homebrew/opt/node@24/bin/node "ui/mockup/tests/smoke.mjs" [minutes]
//
// Loads the REAL engine (research/generative-lab), the page's bridge (ui/mockup/engine.js) and the sound
// code (ui/mockup/audio.js) with a tiny fake AudioContext and a fake clock, then plays each preset for
// 10 simulated minutes the way the page does (pump every 25 ms, draw at 30 fps) and checks:
//   no exceptions, notes always in the scale, birds spread over the whole width (no right-edge bunching),
//   Scatter works (and fires the Gust), Hold stops scatters, notes are booked on time, voices stay capped,
//   the music does not depend on how often the scheduler runs, which presets reach which states.
// Also runs `node --check` on every JS file of the page.
import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const MOCK = path.resolve(HERE, '..');
const ROOT = path.resolve(MOCK, '../..');
const LAB = path.join(ROOT, 'research/generative-lab');
const MINUTES = +(process.argv[2] || 10);

let failures = 0, warnings = 0;
const ok = (cond, label, detail = '') => {
  console.log(`${cond ? 'PASS' : 'FAIL'}  ${label}${detail ? '  (' + detail + ')' : ''}`);
  if (!cond) failures++;
};
const warn = (label) => { console.log(`NOTE  ${label}`); warnings++; };

/* ---------- 1. syntax of every page file ---------- */
const files = ['engine.js', 'audio.js', 'sky.js', 'panel.js', 'ui.js'].map((f) => path.join(MOCK, f))
  .concat([path.join(LAB, 'murmur-core.js'), path.join(LAB, 'murmur-engine.js'), path.join(HERE, 'smoke.mjs')]);
for (const f of files) {
  const r = spawnSync(process.execPath, ['--check', f], { encoding: 'utf8' });
  ok(r.status === 0, `node --check ${path.relative(ROOT, f)}`, r.status ? r.stderr.trim().split('\n')[0] : '');
}

/* ---------- 2. a tiny fake Web Audio, enough for audio.js ---------- */
let now = 0;                                  // the fake audio clock, in seconds
const bad = [];
const finite = (x, what) => { if (!Number.isFinite(x)) bad.push(`${what} is ${x}`); };
class Param {
  constructor(v = 0) { this.value = v; }
  setValueAtTime(v, t) { finite(v, 'value'); finite(t, 'time'); return this; }
  linearRampToValueAtTime(v, t) { finite(v, 'value'); finite(t, 'time'); return this; }
  exponentialRampToValueAtTime(v, t) { finite(v, 'value'); finite(t, 'time'); if (v <= 0) bad.push('exponential ramp to ' + v); return this; }
  setTargetAtTime(v, t, tau) { finite(v, 'value'); finite(t, 'time'); if (!(tau > 0)) bad.push('setTargetAtTime tau ' + tau); return this; }
  cancelScheduledValues(t) { finite(t, 'time'); return this; }
}
class Node {
  constructor() { this.gain = new Param(1); this.frequency = new Param(440); this.detune = new Param(0); this.Q = new Param(1);
    this.delayTime = new Param(0); this.pan = new Param(0); this.threshold = new Param(); this.ratio = new Param(); this.attack = new Param(); this.release = new Param(); }
  connect(n) { if (!n) bad.push('connect to nothing'); return n; }
  disconnect() {}
}
let sources = 0;
class Src extends Node {
  start(t = 0) { finite(t, 'start'); if (this.started) bad.push('started twice'); this.started = true; sources++; }
  stop(t = 0) { finite(t, 'stop'); if (!this.started) bad.push('stop before start'); }
  setPeriodicWave() {}
}
class FakeAudioContext {
  constructor() { this.sampleRate = 8000; this.destination = new Node(); this.outputLatency = 0.012; this.state = 'running'; }
  get currentTime() { return now; }
  createGain() { return new Node(); } createBiquadFilter() { return new Node(); } createDelay() { return new Node(); }
  createConvolver() { return new Node(); } createDynamicsCompressor() { return new Node(); } createStereoPanner() { return new Node(); }
  createOscillator() { return new Src(); } createBufferSource() { return new Src(); }
  createPeriodicWave() { return {}; }
  createBuffer(ch, len) { const d = Array.from({ length: ch }, () => new Float32Array(len)); return { length: len, getChannelData: (c) => d[c] }; }
  resume() { return Promise.resolve(); }
}
globalThis.window = globalThis;
globalThis.AudioContext = FakeAudioContext;

/* ---------- 3. load the real engine + the page's bridge + the sound ---------- */
let M, MA, E, C;
try {
  for (const f of [path.join(LAB, 'murmur-core.js'), path.join(LAB, 'murmur-engine.js'), path.join(MOCK, 'engine.js'), path.join(MOCK, 'audio.js')])
    vm.runInThisContext(fs.readFileSync(f, 'utf8'), { filename: f });
  M = globalThis.M; MA = globalThis.MA; E = M.E; C = M.C;
  await MA.start();
  ok(true, 'engine, bridge and sound load without errors');
} catch (err) { ok(false, 'engine, bridge and sound load', err.stack); process.exit(1); }

/* listen in like the page does */
const log = { notes: [], states: [], grounds: [], beats: [], gusts: 0, bars: [] };
M.on('note', (ev) => log.notes.push(ev));
M.on('state', (ev) => log.states.push(ev));
M.on('ground', (ev) => log.grounds.push({ ...ev, state: M.e.state }));
M.on('step', (ev) => { if (ev.beat) log.beats.push({ step: ev.step, bar: M.e.bar, state: M.e.state }); });
M.on('bar', (ev) => log.bars.push(ev));
const realGust = MA.gust; MA.gust = (w) => { log.gusts++; return realGust(w); };
const reset = () => { for (const k in log) if (Array.isArray(log[k])) log[k].length = 0; log.gusts = 0; };

/* play the page for `secs` seconds of fake time; pump every `pumpMs`, look at the sky at 30 fps */
function play(secs, { pumpMs = 25, hist = null, each = null } = {}) {
  const end = now + secs; let nextFrame = now, maxVoices = 0;
  while (now < end) {
    now += pumpMs / 1000;
    M.pump();
    if (each) each();
    if (now >= nextFrame) {
      nextFrame += 1 / 30;
      const v = M.view(M.visualNow());
      if (hist) for (const b of v.birds) if (b.alive) {
        if (!(b.x >= 0 && b.x < 1) || !(b.y >= 0 && b.y < 1)) bad.push(`bird off the sky x=${b.x} y=${b.y}`);
        hist[Math.min(hist.length - 1, Math.floor(b.x * hist.length))]++;
      }
      M.due(M.visualNow());
      maxVoices = Math.max(maxVoices, MA.activeCount(now));
    }
  }
  return maxVoices;
}
const inScale = (ev) => {
  const s = ev.midi - (C.BASE_NOTE + M.v.root);
  return s >= 0 && s < C.NOTE_SPAN && C.note_allowed(C.SCALES[M.v.scale].w, s, C.harmony_threshold(Math.round(M.v.harmony * 32767 / 100)));
};
const spread = (h) => { const mean = h.reduce((a, b) => a + b, 0) / h.length; return { mean, min: Math.min(...h) / mean, max: Math.max(...h) / mean, right: h[h.length - 1] / mean, left: h[0] / mean }; };

/* ---------- 4. each preset, 10 simulated minutes ---------- */
const reached = {}, allHist = new Array(10).fill(0);
for (const p of M.PRESETS) {
  try {
    reset(); bad.length = 0;
    M.applyPreset(p.key);
    const hist = new Array(10).fill(0), seen = new Set([M.e.state]);
    const states = []; M.on('state', (ev) => states.push(ev.state));
    const lateBefore = M.stats.late;
    let scatterOk = null;
    const maxV = play(MINUTES * 60 / 2, { hist, each: () => seen.add(M.e.state) });
    /* Scatter! halfway */
    const g0 = log.gusts; M.scatter();
    scatterOk = M.e.state === E.ST_SCATTER && log.gusts === g0 + 1;
    const scatterPattern = M.wing.firm;
    const maxV2 = play(MINUTES * 60 / 2, { hist, each: () => seen.add(M.e.state) });
    hist.forEach((v, i) => { allHist[i] += v; });
    const sings = log.notes.filter((e) => e.type === 'sing'), chirps = log.notes.filter((e) => e.type === 'chirp');
    const outOfScale = log.notes.filter((e) => !inScale(e));
    const groundOut = log.grounds.filter((g) => !M.inScale(g.midi - M.v.root));
    const sp = spread(hist);
    reached[p.key] = [...seen].sort();
    console.log(`\n${p.name} (seed ${p.v.seed}, Settle ${p.v.settle}): ${sings.length} notes, ${chirps.length} chirps, ${log.beats.length} wingbeats, ` +
      `${log.grounds.length} Ground changes, states reached: ${reached[p.key].map((s) => M.STATE_LABEL[s]).join(', ')}`);
    console.log(`      x histogram (10 columns, left to right): ${hist.join(' ')}`);
    ok(bad.length === 0, `${p.name}: no errors in the engine or the audio calls`, bad.slice(0, 3).join('; '));
    ok(sings.length > 50, `${p.name}: the flock sings`, `${sings.length} notes`);
    ok(outOfScale.length === 0, `${p.name}: every note is in ${M.NOTE_NAMES[p.v.root]} ${M.SCALE_NAMES[p.v.scale]} (with Harmony ${p.v.harmony})`, outOfScale.length ? `${outOfScale.length} out, e.g. ${outOfScale[0].midi}` : '');
    ok(groundOut.length === 0, `${p.name}: Ground notes are in the scale`);
    // Per preset only the edges are checked: in Motif the birds sit on their roosts, so tall clumps in the
    // middle are expected (Heron: 4 birds on 4 stars). Even spread is checked below over many seeds.
    ok(sp.right < 1.8 && sp.left < 1.8, `${p.name}: no bunching at the right (or left) edge`, `right column ${sp.right.toFixed(2)}x the average, left ${sp.left.toFixed(2)}x`);
    ok(scatterOk, `${p.name}: Scatter! works (state goes to SCATTER, Gust fires)`);
    ok(M.stats.late === lateBefore, `${p.name}: every note was booked before its time`, `${M.stats.late - lateBefore} late`);
    ok(Math.max(maxV, maxV2) <= 12, `${p.name}: at most 12 voices at once`, `peak ${Math.max(maxV, maxV2)}`);
    ok(scatterPattern === 0, `${p.name}: Wingbeats pattern falls apart on Scatter`);
  } catch (err) { ok(false, `${p.name}: ran without exceptions`, err.stack); }
}

/* ---------- 5. the whole width, across presets and many seeds ---------- */
{
  const h = new Array(10).fill(0);
  M.applyPreset('heron');
  for (let s = 1; s <= 20; s++) { M.set('seed', 100 + s); play(120, { hist: h }); }
  const a = spread(allHist), b = spread(h);
  console.log(`\nall presets together: ${allHist.join(' ')}\n20 seeds x 2 min:     ${h.join(' ')}`);
  ok(a.min > 0.25, 'birds reach every column of the sky (all presets together)', `emptiest column ${a.min.toFixed(2)}x the average`);
  ok(b.min > 0.5 && b.max < 1.6, 'birds spread evenly over the width (20 seeds)', `columns between ${b.min.toFixed(2)}x and ${b.max.toFixed(2)}x the average`);
}

/* ---------- 6. Hold (REC): no scatter while the motif is held ---------- */
{
  M.applyPreset('heron');
  play(120);
  const before = M.e.state;
  M.setHold(true);
  const st = []; const off = (ev) => st.push(ev.state); M.on('state', off);
  const n0 = st.length; play(240);
  const scattered = st.slice(n0).includes(E.ST_SCATTER);
  ok(M.e.p[E.P_SLIP] === 0 && M.v.slip === 15, 'Hold sets the engine Slip to 0 and keeps the knob value');
  ok(!scattered, 'no Scatter while held (4 minutes)', `state before hold: ${M.STATE_LABEL[before]}`);
  M.setHold(false);
  ok(M.e.p[E.P_SLIP] === Math.round(15 * 32767 / 100), 'releasing Hold gives Slip back');
}

/* ---------- 7. Wingbeats firm into a steady pattern in Motif ---------- */
{
  M.applyPreset('heron'); reset();
  play(300);
  const byBar = new Map();
  for (const b of log.beats) if (b.state === E.ST_MOTIF) { if (!byBar.has(b.bar)) byBar.set(b.bar, []); byBar.get(b.bar).push(b.step); }
  const bars = [...byBar.keys()].sort((x, y) => x - y);
  let same = 0, pairs = 0;
  for (let i = 1; i < bars.length; i++) if (bars[i] === bars[i - 1] + 1) { pairs++; if (byBar.get(bars[i]).join() === byBar.get(bars[i - 1]).join()) same++; }
  ok(pairs > 5 && same / pairs > 0.7, 'Wingbeats repeat the same pattern bar after bar in Motif', `${same} of ${pairs} bar pairs identical`);
  const gm = log.grounds.filter((g) => g.state !== E.ST_MOTIF).length;
  ok(gm <= 1, 'Ground changes only when the motif changes (in Motif), plus the start', `${log.grounds.length} changes, ${gm} outside Motif`);
}

/* ---------- 8. same music no matter how often the scheduler runs ---------- */
{
  const hash = (step) => {
    M.applyPreset('starling'); reset(); play(90, { pumpMs: step });
    let h = 0x811C9DC5 >>> 0;
    for (const e of log.notes) for (const v of [e.tick, e.midi, e.vel]) h = Math.imul(h ^ (v & 0xFFFF), 16777619) >>> 0;
    return h.toString(16) + '/' + log.notes.length;
  };
  const a = hash(25), b = hash(17), c = hash(40);
  ok(a === b && b === c, 'the notes are identical whether the scheduler runs every 17, 25 or 40 ms', `${a} ${b} ${c}`);
}

/* ---------- 9. which presets reach which states (presets kept exactly as plan/presets.md) ---------- */
{
  const full = Object.keys(reached).filter((k) => reached[k].length === 4);
  console.log('');
  for (const k of Object.keys(reached)) console.log(`      ${k}: ${reached[k].map((s) => M.STATE_LABEL[s]).join(', ')}`);
  if (full.length >= 2) ok(true, 'at least 2 of 3 presets reach all 4 states', full.join(', '));
  else warn(`only ${full.length} of 3 presets reach all 4 states (${full.join(', ') || 'none'}). The engine locks only when Settle is above about 60 ` +
    '(F_LOCK = 0.60). The presets are kept exactly as plan/presets.md; this is a tuning question for Mark, not a code bug.');
  /* proof the page path can reach every state: the same presets with Settle 65 */
  for (const k of ['starling', 'fireflies']) {
    M.applyPreset(k); M.set('settle', 65);
    const seen = new Set(); play(MINUTES * 60, { each: () => seen.add(M.e.state) });
    ok(seen.size === 4, `with Settle 65, ${k} reaches all 4 states (shows the page itself is fine)`, [...seen].sort().map((s) => M.STATE_LABEL[s]).join(', '));
  }
}

/* ---------- 10. the page code itself (sky.js, panel.js, ui.js) with a tiny fake DOM ----------
 * Not a real browser: it only proves the drawing and control code runs without errors through many frames,
 * every button, every knob, every page and every preset. Looks still need a human eye in Safari. */
{
  const stubFn = () => grad;
  const grad = { addColorStop() {}, width: 10 };
  const ctx2d = () => new Proxy({}, { get: (t, p) => (p in t ? t[p] : stubFn), set: (t, p, v) => { t[p] = v; return true; } });
  const rect = { left: 0, top: 0, right: 300, bottom: 100, width: 300, height: 100 };
  const listeners = [];
  function makeEl(tag = 'div', extra = {}) {
    const kids = [], q = {}, qa = {};
    const el = {
      tagName: tag.toUpperCase(), children: kids, dataset: {}, hidden: false, value: '0.7', textContent: '', innerHTML: '', title: '',
      width: 300, height: 150, tabIndex: 0, className: '',
      style: new Proxy({ setProperty() {}, removeProperty() {} }, { get: (t, p) => (p in t ? t[p] : ''), set: (t, p, v) => { t[p] = v; return true; } }),
      classList: { set: new Set(), add(c) { this.set.add(c); }, remove(c) { this.set.delete(c); }, toggle(c, on) { (on === undefined ? !this.set.has(c) : on) ? this.set.add(c) : this.set.delete(c); }, contains(c) { return this.set.has(c); } },
      appendChild(c) { kids.push(c); return c; }, removeChild() {}, remove() {},
      querySelector(sel) { return q[sel] || (q[sel] = makeEl(sel === 'input' ? 'input' : 'div')); },
      querySelectorAll(sel) { return qa[sel] || []; },
      addEventListener(type, fn) { listeners.push({ el, type, fn }); }, removeEventListener() {},
      setAttribute() {}, removeAttribute() {}, getAttribute() { return null; },
      getBoundingClientRect() { return rect; }, getContext: (() => { const c = ctx2d(); return () => c; })(),
      focus() {}, setPointerCapture() {}, closest() { return null; },
      ...extra
    };
    el._qa = qa;
    Object.defineProperty(el, 'parentElement', { get() { return this._p || (this._p = makeEl()); } });
    return el;
  }
  const ids = {};
  const pagesEls = ['sky', 'birds', 'voice', 'layers', 'effects'].map((k) => { const e = makeEl('section'); e.dataset.page = k; return e; });
  const tabEls = ['sky', 'birds', 'voice', 'layers', 'effects'].map((k) => { const e = makeEl('button'); e.dataset.page = k; return e; });
  const stepEls = [0, 1, 2, 3].map(() => makeEl('span'));
  const sel = { '.left': makeEl(), '.right': makeEl(), '.top': makeEl(), '.dock': makeEl() };
  const wheel = makeEl('svg'); wheel._qa['.seg'] = Array.from({ length: 12 }, (_, i) => { const e = makeEl('path'); e.dataset.i = String(i); return e; });
  ids.wheel = wheel;
  const document = {
    body: makeEl('body'), documentElement: makeEl('html'), activeElement: null,
    getElementById: (id) => ids[id] || (ids[id] = makeEl(id === 'vol' ? 'input' : 'div')),
    createElement: (t) => makeEl(t),
    querySelector: (s) => sel[s] || makeEl(),
    querySelectorAll: (s) => (s === '.page' ? pagesEls : s === '.tabs button' ? tabEls : s === '.stepper .step' ? stepEls : []),
    addEventListener() {}
  };
  let rafCb = null;
  Object.assign(globalThis, {
    document, innerWidth: 1512, innerHeight: 945, devicePixelRatio: 2,
    location: { search: '?preset=heron', protocol: 'file:', origin: 'null' },
    matchMedia: () => ({ matches: false }), requestAnimationFrame: (f) => { rafCb = f; },
    addEventListener: (type, fn) => listeners.push({ el: globalThis, type, fn }),
  });
  const realSetInterval = globalThis.setInterval; globalThis.setInterval = () => 0;
  const fire = (type, ev) => listeners.filter((l) => l.el === globalThis && l.type === type).forEach((l) => l.fn(ev));
  let errs = [];
  try {
    for (const f of ['sky.js', 'panel.js', 'ui.js']) vm.runInThisContext(fs.readFileSync(path.join(MOCK, f), 'utf8'), { filename: path.join(MOCK, f) });
    ok(true, 'sky.js, panel.js and ui.js load in a fake page');
  } catch (err) { errs.push(err.stack); ok(false, 'sky.js, panel.js and ui.js load in a fake page', err.stack); }
  const MU = globalThis.MU, MP = globalThis.MP;
  const frames = (n) => { for (let i = 0; i < n; i++) { now += 1 / 60; const cb = rafCb; rafCb = null; if (cb) cb(); } };
  const step = (what, fn) => { try { fn(); } catch (err) { errs.push(what + ': ' + err.stack.split('\n').slice(0, 3).join(' | ')); } };
  if (MU) {
    step('wake', () => ids.wake.onclick());
    step('frames', () => frames(600));
    for (const p of M.PRESETS) step('preset ' + p.key, () => { MU.loadPreset(p.key); frames(240); });
    for (const pg of ['sky', 'birds', 'voice', 'layers', 'effects']) step('page ' + pg, () => { MU.showPage(pg); frames(60); });
    for (const k of Object.keys(M.CONTROLS)) step('turn ' + k, () => { MU.turn(k, 0.2); MU.turn(k, -0.1); frames(5); });
    for (let id = 0; id < 14; id++) step('button ' + id, () => { MU.button(id, 'tap'); frames(10); });
    step('hold FX', () => { MU.button(MP.BTN.FX, 'hold'); frames(120); });
    for (let n = 0; n < 27; n += 5) step('key ' + n, () => { MU.key(n); frames(3); });
    for (const key of ['q', 'w', 'p', ' ', ' ', 's', 'h', 'h', 'n', 'm', 'm', 'z', 'z', '1', '2', '3', 'Escape'])
      step('keyboard ' + key, () => { fire('keydown', { key, target: { tagName: 'BODY' }, preventDefault() {}, stopPropagation() {} }); frames(4); });
    step('sliders', () => { MA.setVoice('preset', 'bell'); MA.setFx('sky', 'size'); MA.layers.ground.style = 'bass'; MA.setLayer(); frames(600); });
    step('long run', () => { MU.loadPreset('heron'); frames(60 * 90); });
  }
  globalThis.setInterval = realSetInterval;
  ok(errs.length === 0 && bad.length === 0, 'the page code runs every control, page and preset through 9,000+ frames', errs.concat(bad).slice(0, 3).join(' || '));
}

console.log(`\n${failures ? failures + ' check(s) FAILED' : 'All checks passed'}${warnings ? ', ' + warnings + ' note(s)' : ''}.`);
process.exit(failures ? 1 : 0);
