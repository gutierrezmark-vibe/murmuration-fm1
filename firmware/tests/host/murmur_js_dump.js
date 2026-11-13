// SPDX-License-Identifier: MPL-2.0
// The JS reference engine (research/generative-lab/murmur-*.js) driven exactly like tests/host/murmur_test.c "run",
// printing the identical format, so the two can be diffed byte for byte.
//   node tests/host/murmur_js_dump.js <seed> <ticks> [script]
// Lines: "tick kind bird note vel dur gen mass state focus" per event; "S tick STATE state_changes bar" after a
// tick that changed the state; "C tick hash" after every 1000th tick. Script lines: "tick id value", id -1 = Scatter!, -2 = a clock pulse.
'use strict';
const fs = require('fs');
const path = require('path');
const lab = path.join(__dirname, '..', '..', '..', 'research', 'generative-lab');
require(path.join(lab, 'murmur-core.js'));
require(path.join(lab, 'murmur-engine.js'));
const E = globalThis.Murmur.engine;

const seed = Number(process.argv[2]) >>> 0;
const ticks = Number(process.argv[3]);
const script = process.argv[4];
const act = [];
if (script) {
  for (const line of fs.readFileSync(script, 'utf8').split('\n')) {
    if (line[0] === '#') continue;
    const m = line.trim().split(/\s+/);
    if (m.length < 3 || m.some((x) => x === '' || isNaN(Number(x)))) continue;
    act.push([Number(m[0]), Number(m[1]), Number(m[2])]);
  }
}

function fnv(h, v) { return Math.imul((h ^ v) >>> 0, 16777619) >>> 0; }
function flock_hash(e) {
  let h = 0x811C9DC5 >>> 0;
  for (const b of e.birds) {
    for (const v of [b.alive, b.core, b.gen, b.mass, b.home, b.last, b.life, b.refr, b.wtimer,
                     b.th, b.y, b.vth, b.vy, b.wth, b.wy, b.tth, b.ty]) h = fnv(h, v | 0);
  }
  for (const s of e.mem) for (const v of [s.on, s.note, s.vel, s.owner, s.gen]) h = fnv(h, v | 0);
  for (const v of [e.phase, e.focus_acc, e.bar, e.lock_bars, e.scatter_bars, e.chirp_cool,
                   e.rng_wind.s, e.rng_ev.s, e.rng_grow.s, e.rng_flock.s]) h = fnv(h, v | 0);
  return h;
}

const out = [];
let pending = '';
function put(s) { pending += s + '\n'; if (pending.length > 1 << 16) { out.push(pending); pending = ''; } }

const e = E.murmur_init(seed);
let lastState = e.state, ai = 0;
put(`S 0 ${E.STATE_NAMES[e.state]} ${e.state_changes} ${e.bar}`);
for (let t = 0; t < ticks; t++) {
  while (ai < act.length && act[ai][0] <= t) {
    const a = act[ai++];
    if (a[1] === -2) E.murmur_clock_pulse(e);
    else if (a[1] < 0) E.murmur_scatter_now(e); else E.murmur_set_param(e, a[1], a[2]);
  }
  E.murmur_tick(e);
  for (const ev of e.events) {
    put(`${ev.tick} ${ev.kind} ${ev.bird} ${ev.note} ${ev.vel} ${ev.dur} ${ev.gen} ${ev.mass} ${ev.state} ${ev.focus}`);
  }
  e.events.length = 0;
  if (e.state !== lastState) { put(`S ${t} ${E.STATE_NAMES[e.state]} ${e.state_changes} ${e.bar}`); lastState = e.state; }
  if ((t + 1) % 1000 === 0) put(`C ${t} ${flock_hash(e).toString(16).padStart(8, '0')}`);
}
out.push(pending);
process.stdout.write(out.join(''));
