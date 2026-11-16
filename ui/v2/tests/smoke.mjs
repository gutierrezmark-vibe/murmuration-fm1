// Murmuration 2 browser sketch: smoke test. Run: /opt/homebrew/opt/node@24/bin/node ui/v2/tests/smoke.mjs
// Loads the page's classic scripts in a vm with a fake DOM and a fake WebAudio context (every AudioParam value and
// automation time is checked to be a finite number), then checks: the scripts parse; the physics produces notes; every
// sound's settings are in range; every knob, page, button and key works; and a simulated minute (per sound, plus a
// minute of random knob turns) runs with no exceptions, no NaN, voices capped at 8, and notes on the grid when quantized.
import fs from 'node:fs';
import vm from 'node:vm';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const DIR = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
let fails = 0, passes = 0;
const ok = (c, msg) => { if (c) { passes++; console.log('  ok   ' + msg); } else { fails++; console.log('  FAIL ' + msg); } };

/* ---------- fake WebAudio ---------- */
const bad = [];
let ctxRef = null;
class Param {
  constructor(v = 0) { this._v = v; this.events = 0; }
  get value() { return this._v; }
  set value(v) { if (!Number.isFinite(v)) bad.push('value=' + v); this._v = v; }
  chk(name, v, t) { if (!Number.isFinite(v)) bad.push(name + ' v=' + v); if (t !== undefined && !Number.isFinite(t)) bad.push(name + ' t=' + t);
    if (t !== undefined && ctxRef && t < ctxRef.currentTime - 1e-6 && name !== 'cancel') bad.push(name + ' in the past ' + (ctxRef.currentTime - t)); this.events++; }
  setValueAtTime(v, t) { this.chk('setValueAtTime', v, t); this._v = v; return this; }
  linearRampToValueAtTime(v, t) { this.chk('linearRamp', v, t); this._v = v; return this; }
  exponentialRampToValueAtTime(v, t) { this.chk('expRamp', v, t); if (v <= 0) bad.push('expRamp to ' + v); this._v = v; return this; }
  setTargetAtTime(v, t, tc) { this.chk('setTarget', v, t); if (!(tc > 0)) bad.push('setTarget tc=' + tc); return this; }
  cancelScheduledValues(t) { this.chk('cancel', 0, t); return this; }
  cancelAndHoldAtTime(t) { return this; }
}
let nodeCount = 0, liveSources = 0;
class Node {
  constructor(params = {}) { nodeCount++; this.out = new Set(); for (const k in params) this[k] = new Param(params[k]); this.channelCount = 2; }
  connect(d) { if (!d) throw new Error('connect to nothing'); this.out.add(d); return d; }
  disconnect(d) { if (d === undefined) this.out.clear(); else this.out.delete(d); }
}
class Src extends Node {
  constructor(p) { super(p); this.started = false; this.stopAt = Infinity; liveSources++; }
  start(t = 0) { if (this.started) throw new Error('started twice'); if (!Number.isFinite(t)) bad.push('start t=' + t); this.started = true; }
  stop(t = 0) { if (!this.started) throw new Error('stop before start'); if (!Number.isFinite(t)) bad.push('stop t=' + t); this.stopAt = t; }
  setPeriodicWave() { }
}
class FakeCtx {
  constructor() { this.currentTime = 0; this.sampleRate = 48000; this.state = 'running'; this.destination = new Node(); this.baseLatency = 0.005; this.outputLatency = 0.01; ctxRef = this; this.srcs = []; }
  resume() { return Promise.resolve(); }
  createGain() { return new Node({ gain: 1 }); }
  createOscillator() { const s = new Src({ frequency: 440, detune: 0 }); s.type = 'sine'; this.srcs.push(s); return s; }
  createConstantSource() { const s = new Src({ offset: 1 }); this.srcs.push(s); return s; }
  createBiquadFilter() { const n = new Node({ frequency: 350, Q: 1, detune: 0, gain: 0 }); n.type = 'lowpass'; return n; }
  createDelay(max) { const n = new Node({ delayTime: 0 }); n.max = max; return n; }
  createStereoPanner() { return new Node({ pan: 0 }); }
  createChannelSplitter() { return new Node(); }
  createChannelMerger() { return new Node(); }
  createConvolver() { return new Node(); }
  createWaveShaper() { return new Node(); }
  createDynamicsCompressor() { return new Node({ threshold: -24, knee: 30, ratio: 12, attack: 0.003, release: 0.25 }); }
  createPeriodicWave() { return {}; }
  createBuffer(ch, n, sr) { const d = []; for (let i = 0; i < ch; i++) d.push(new Float32Array(n)); return { length: n, sampleRate: sr, numberOfChannels: ch, getChannelData: (i) => d[i] }; }
}

/* ---------- fake DOM ---------- */
const ctx2d = new Proxy({}, { get(t, k) { if (k in t) return t[k]; if (k === 'measureText') return (s) => ({ width: String(s).length * 5 });
  if (k === 'createLinearGradient' || k === 'createRadialGradient') return () => ({ addColorStop() { } });
  return () => { }; }, set(t, k, v) { t[k] = v; return true; } });
class El {
  constructor(tag, id) { this.tagName = String(tag).toUpperCase(); this.id = id || ''; this.children = []; this.style = {}; this.dataset = {}; this.listeners = {}; this.attrs = {};
    this._cls = new Set(); const me = this; this.classList = { add: (...c) => c.forEach(x => me._cls.add(x)), remove: (...c) => c.forEach(x => me._cls.delete(x)),
      toggle: (c, on) => { if (on === undefined) on = !me._cls.has(c); if (on) me._cls.add(c); else me._cls.delete(c); return on; }, contains: (c) => me._cls.has(c) };
    this.width = 300; this.height = 150; this.value = ''; this.textContent = ''; this.hidden = false; this._html = ''; this.parent = null; }
  set className(v) { this._cls = new Set(String(v).split(/\s+/).filter(Boolean)); } get className() { return [...this._cls].join(' '); }
  set innerHTML(v) { this._html = v; this.children = []; this._q = {}; } get innerHTML() { return this._html; }
  appendChild(c) { this.children.push(c); c.parent = this; return c; }
  querySelector(sel) { this._q = this._q || {}; return this._q[sel] || (this._q[sel] = new El('x')); }
  querySelectorAll() { return []; }
  addEventListener(t, f) { (this.listeners[t] = this.listeners[t] || []).push(f); }
  dispatch(t, ev = {}) { const e = Object.assign({ preventDefault() { }, stopPropagation() { }, clientX: 0, clientY: 0, pointerId: 1, target: this, key: '', deltaY: 0 }, ev);
    (this.listeners[t] || []).forEach(f => f.call(this, e)); if (typeof this['on' + t] === 'function') this['on' + t].call(this, e); }
  setAttribute(k, v) { this.attrs[k] = String(v); } getAttribute(k) { return this.attrs[k]; }
  getContext() { return ctx2d; }
  getBoundingClientRect() { return { left: 0, top: 0, width: 1000, height: 640, right: 1000, bottom: 640 }; }
  setPointerCapture() { } focus() { } blur() { }
}
const els = {};
const doc = {
  getElementById: (id) => els[id] || (els[id] = new El('div', id)),
  createElement: (t) => new El(t),
  documentElement: { scrollWidth: 1440, scrollHeight: 900 },
  addEventListener: (t, f) => { (docL[t] = docL[t] || []).push(f); },
  body: new El('body')
};
const docL = {};
els.sound = new El('select', 'sound'); els.scale = new El('select', 'scale'); els.root = new El('select', 'root'); els.vol = new El('input', 'vol');
let rafCb = null, now = 0;
const timers = [];
const winL = {};
const win = {
  document: doc, devicePixelRatio: 2, innerHeight: 900, innerWidth: 1440,
  performance: { now: () => now },
  requestAnimationFrame: (f) => { rafCb = f; return 1; },
  setInterval: (f, ms) => { timers.push({ f, ms, every: true, at: now + ms }); return timers.length; },
  setTimeout: (f, ms) => { timers.push({ f, ms, at: now + ms }); return timers.length; },
  clearTimeout: (i) => { if (timers[i - 1]) timers[i - 1].dead = true; },
  addEventListener: (t, f) => { (winL[t] = winL[t] || []).push(f); },
  AudioContext: FakeCtx, console, Math, Float32Array, Promise
};
win.window = win; win.globalThis = win;
const context = vm.createContext(win);

console.log('Murmuration 2 browser sketch: smoke test');
/* 1. parse */
const html = fs.readFileSync(path.join(DIR, 'index.html'), 'utf8');
const scripts = [...html.matchAll(/<script src="([^"]+)"/g)].map(m => m[1]);
ok(scripts.length >= 5 && scripts.every(s => !/^https?:|^\/\//.test(s)), 'index.html loads ' + scripts.length + ' local classic scripts: ' + scripts.join(', '));
ok(!/type="module"|fetch\(|XMLHttpRequest|import\s/.test(html + scripts.map(s => fs.readFileSync(path.join(DIR, s), 'utf8')).join('\n')), 'no modules, fetch or XHR (opens from Finder)');
let parsed = true;
for (const s of scripts) { try { new vm.Script(fs.readFileSync(path.join(DIR, s), 'utf8'), { filename: s }); } catch (e) { parsed = false; console.log('    ' + s + ': ' + e.message); } }
ok(parsed, 'every script parses');
for (const s of scripts) vm.runInContext(fs.readFileSync(path.join(DIR, s), 'utf8'), context, { filename: s });
const M = win.Murm, S = win.Synth, B = win.Bounce;
ok(M && S && B && win.Screen240 && win.Panel, 'the page starts (Murm, Synth, Bounce, Screen240, Panel)');

/* the fake clocks */
function advance(sec) {
  const step = 1 / 60;
  for (let t = 0; t < sec; t += step) {
    now += step * 1000; if (ctxRef) ctxRef.currentTime += step;
    for (const tm of timers) if (!tm.dead && tm.at <= now) { tm.f(); if (tm.every) tm.at += tm.ms; else tm.dead = true; }
    if (rafCb) { const f = rafCb; rafCb = null; f(now); }
  }
}

/* 2. presets in range */
let allIn = true;
for (const p of S.PRESETS) for (const k of S.ORDER) if (!S.inRange(k, p.p[k])) { allIn = false; console.log('    ' + p.name + ' ' + k + '=' + p.p[k]); }
ok(allIn, 'every sound’s ' + S.ORDER.length + ' settings are in range (' + S.PRESETS.length + ' sounds)');
ok(S.PRESETS.length >= 6 && S.PRESETS.length <= 8, S.PRESETS.length + ' sounds: ' + S.PRESETS.map(p => p.name).join(', '));
let roundTrip = true;
for (const k of S.ORDER) for (let x = 0; x <= 1.0001; x += 0.125) { const v = S.fromNorm(k, x); if (!S.inRange(k, v)) roundTrip = false; }
ok(roundTrip, 'every knob position gives an in-range value');

/* 3. before waking: silent, but the physics runs */
advance(2);
ok(M.stats.notes > 0, 'the physics plays before the first click (' + M.stats.notes + ' notes in 2 s, silent until woken)');
ok(!ctxRef, 'no audio before a click (autoplay rules)');

/* 4. wake and play a minute on the default sound */
docL.pointerdown.forEach(f => f({}));
ok(!!ctxRef && M.syn.ctx === ctxRef, 'a click wakes the audio');
let n0 = M.stats.notes, s0 = M.syn.notes;
advance(60);
ok(M.syn.notes > 60, 'default (' + S.PRESETS[M.syn.preset].name + ', D DORIAN): ' + (M.syn.notes - s0) + ' notes in a simulated minute');
ok(bad.length === 0, 'no NaN or bad audio times' + (bad.length ? ': ' + bad.slice(0, 5).join('; ') : ''));
let maxV = 0;

/* 5. every sound for a simulated minute */
for (let i = 0; i < S.PRESETS.length; i++) {
  M.loadSound(i); const a = M.syn.notes; let mv = 0;
  for (let s = 0; s < 60; s++) { advance(1); mv = Math.max(mv, M.syn.active()); }
  maxV = Math.max(maxV, mv);
  ok(M.syn.notes - a > 30 && bad.length === 0, S.PRESETS[i].name + ': ' + (M.syn.notes - a) + ' notes a minute, up to ' + mv + ' voices, no NaN');
}
ok(maxV <= 8, 'voices never above 8 (max ' + maxV + ')');

/* 6. keys drop key balls that sing their note */
M.loadSound(0);
const kd = winL.keydown[0];
const before = M.syn.notes;
for (const k of ['z', 'c', 'b', 'q', '3', 'y']) kd({ key: k, preventDefault() { }, target: {} });
advance(5);
const v = B.view();
ok(v.ball.filter(b => b.active && b.is_key).length >= 1, 'computer keys drop key balls (' + v.ball.filter(b => b.active && b.is_key).length + ' in play)');
ok(Object.keys(M.KEYMAP).length === 27, 'all 27 FM-1 keys are on the computer keyboard');

/* 7. every page, every knob, every button */
let pageErr = null;
try {
  for (const p of M.PAGES) { M.setPage(p.name); for (const k of p.knobs.concat(p.extra || [])) { const c = M.CT[k]; for (const d of [-2, 0.37, 0.5, 2, -0.2]) M.turn(c, d); c.set(c.def); } advance(0.2); }
  for (const b of ['HOME', 'HOME', 'SEL', 'SEL', 'ENV', 'ENV', 'ENV', 'LFO', 'LFO', 'FX', 'FX', 'FX', 'REC', 'SCL', 'OCT-', 'OCT+', 'EDIT', 'GLO', 'ARP', 'SEQ', 'PLAY', 'PLAY']) { M.button(b, 'down'); M.button(b, 'up'); advance(0.05); }
  M.button('SAVE', 'down'); advance(1); M.button('SAVE', 'up');
} catch (e) { pageErr = e; }
ok(!pageErr, 'every page knob, FM-1 button and page works' + (pageErr ? ': ' + pageErr.stack : ''));
ok(B.view().ball.filter(b => b.active && b.is_key).length === 0, 'holding SAVE clears the key balls');

/* 8. quantize lands on the grid (1/16 at 120 BPM = 125 ms) */
M.CT.tempo.set((120 - 40) / 200); M.CT.quantize.set(2 / 3);
ok(M.st.b.quantize === 4 && M.st.bpm === 120, 'QUANTIZE 1/16 at 120 BPM');
const times = []; const orig = M.syn.note.bind(M.syn);
M.syn.note = (t, ...r) => { times.push(t); return orig(t, ...r); };
advance(20);
M.syn.note = orig;
const grid = 0.125, base0 = times.length ? times[0] : 0;
const offGrid = times.filter(t => { const r = ((t - base0) / grid) % 1; return Math.min(r, 1 - r) > 0.002; }).length;
ok(times.length > 10 && offGrid === 0, times.length + ' quantized notes, ' + offGrid + ' off the 1/16 grid');
M.CT.quantize.set(0);

/* 9. a minute of random knob turns, keys, shakes and sound changes */
let rs = 7; const rnd = () => { rs ^= rs << 13; rs >>>= 0; rs ^= rs >>> 17; rs ^= rs << 5; rs >>>= 0; return rs / 4294967296; };
const keys = Object.keys(M.CT);
let err = null;
try {
  for (let s = 0; s < 600; s++) {
    const c = M.CT[keys[Math.floor(rnd() * keys.length)]];
    if (c.key !== 'tempo' || rnd() < 0.3) c.set(rnd());
    if (rnd() < 0.05) kd({ key: Object.keys(M.KEYMAP)[Math.floor(rnd() * 27)], preventDefault() { }, target: {} });
    if (rnd() < 0.02) M.button('REC', 'down');
    advance(0.1);
    const vv = B.view();
    for (const b of vv.ball) if (b.active && !(Number.isFinite(b.x) && Number.isFinite(b.y))) throw new Error('ball NaN');
  }
} catch (e) { err = e; }
ok(!err && bad.length === 0, 'a minute of random knob turns: no exceptions, no NaN' + (err ? ': ' + err.stack : '') + (bad.length ? ' ' + bad.slice(0, 3).join('; ') : ''));
ok(M.syn.voices.length < 40, 'old voices are let go (' + M.syn.voices.length + ' kept)');

/* 10. stop is silent, play resumes */
M.button('PLAY', 'down'); const sn = M.syn.notes; advance(3);
ok(M.syn.notes === sn, 'stopped: no notes');
M.button('PLAY', 'down'); advance(3);
ok(M.syn.notes > sn, 'play again: notes come back');

console.log('\n' + passes + ' passed, ' + fails + ' failed' + (fails ? '' : ': all PASS'));
console.log('Note: this is a fake browser (no real sound or pixels). No headless browser is used here.');
process.exit(fails ? 1 : 0);
