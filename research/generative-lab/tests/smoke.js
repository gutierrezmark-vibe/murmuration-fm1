// Smoke test for the Murmuration engine (no audio). Run: node tests/smoke.js [seconds] [seed]
// Prints the state timeline, note stats, and checks determinism (same seed -> same notes).
const path = require('path');
require(path.join(__dirname, '..', 'murmur-core.js'));
require(path.join(__dirname, '..', 'murmur-engine.js'));
const E = globalThis.Murmur.engine, C = globalThis.Murmur.core;

function run(seed, seconds, setup, onEvent) {
  const e = E.murmur_init(seed);
  if (setup) setup(e);
  let hash = 0x811C9DC5 >>> 0, count = 0, lastState = -1;
  const timeline = [];
  for (let t = 0; t < seconds * E.TICK_HZ; t++) {
    if (setup && setup.atTick) setup.atTick(e, t);
    E.murmur_tick(e);
    if (e.state !== lastState) { timeline.push(`${(t / 1000).toFixed(1)}s ${E.STATE_NAMES[e.state]}`); lastState = e.state; }
    for (const ev of e.events) {
      count++;
      for (const v of [ev.tick, ev.kind, ev.bird, ev.note, ev.vel, ev.dur]) hash = Math.imul(hash ^ (v & 0xFFFF), 16777619) >>> 0;
      if (onEvent) onEvent(ev, e);
    }
    e.events.length = 0;
  }
  return { e, hash, count, timeline };
}

const seconds = +(process.argv[2] || 600), seed = +(process.argv[3] || 12345);
const pcs = new Array(12).fill(0); let sings = 0, chirps = 0, minN = 999, maxN = 0;
const byState = [0, 0, 0, 0];
const r = run(seed, seconds, null, (ev) => {
  pcs[ev.note % 12]++; ev.kind === 0 ? sings++ : chirps++; byState[ev.state]++;
  minN = Math.min(minN, ev.note); maxN = Math.max(maxN, ev.note);
});
console.log(`seed ${seed}, ${seconds}s: ${r.count} events (${sings} sings, ${chirps} chirps), notes ${C.note_name(minN)}..${C.note_name(maxN)}, state changes ${r.e.state_changes}`);
console.log('events by state', E.STATE_NAMES.map((n, i) => `${n}:${byState[i]}`).join(' '));
console.log('pitch classes C..B', pcs.join(' '));
console.log('timeline:', r.timeline.slice(0, 40).join(' | '));
const r2 = run(seed, seconds);
const r3 = run(seed + 1, seconds);
console.log('determinism same seed:', r.hash === r2.hash ? 'PASS' : 'FAIL', ' different seed differs:', r.hash !== r3.hash ? 'PASS' : 'FAIL');
console.log('hash', r.hash.toString(16));

// Record/replay check: a take with knob moves and a Scatter! press, replayed from its log, must match.
function take(seed, log, live) {
  const e = E.murmur_init(seed); let h = 0x811C9DC5 >>> 0, idx = 0;
  for (let t = 0; t < 180000; t++) {
    if (live) { // "performer" moves: logged as [tick, id, value]; id -1 = Scatter!
      if (t === 20000) { E.murmur_set_param(e, E.P_SETTLE, 32000); log.push([e.tick, E.P_SETTLE, 32000]); }
      if (t === 60000) { E.murmur_set_param(e, E.P_GROW, 30000); log.push([e.tick, E.P_GROW, 30000]); }
      if (t === 90000) { E.murmur_scatter_now(e); log.push([e.tick, -1, 0]); }
      if (t === 120000) { E.murmur_set_param(e, E.P_BIRDS, 8); log.push([e.tick, E.P_BIRDS, 8]); }
    } else {
      while (idx < log.length && log[idx][0] <= e.tick) { const L = log[idx++]; L[1] < 0 ? E.murmur_scatter_now(e) : E.murmur_set_param(e, L[1], L[2]); }
    }
    E.murmur_tick(e);
    for (const ev of e.events) for (const v of [ev.tick, ev.kind, ev.bird, ev.note, ev.vel, ev.dur]) h = Math.imul(h ^ (v & 0xFFFF), 16777619) >>> 0;
    e.events.length = 0;
  }
  return h;
}
const tlog = [];
const hRec = take(4242, tlog, true), hRep = take(4242, tlog, false);
console.log('record/replay identical:', hRec === hRep ? 'PASS' : 'FAIL', `(${tlog.length} logged moves)`);
