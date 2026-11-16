// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Mark Gutierrez
//
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// Tests for ui/v2/bounce.js (the JS twin of firmware/app/bounce): the same checks as
// firmware/tests/host/bounce_test.c, a musical summary, and a loose C-vs-JS comparison (builds the C test with cc
// when it can; drift is reported, not failed). Prints PASS/FAIL.
//   /opt/homebrew/opt/node@24/bin/node ui/v2/tests/bounce_node.mjs
import { createRequire } from 'node:module';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const require = createRequire(import.meta.url);
const here = path.dirname(fileURLToPath(import.meta.url));
const repo = path.resolve(here, '../../..');
const B = require(path.join(repo, 'ui/v2/bounce.js'));

let fails = 0;
function check(ok, msg) { console.log(`  ${ok ? 'PASS' : 'FAIL'} ${msg}`); if (!ok) fails++; }

let trng = 12345;
function tr() { trng ^= trng << 13; trng >>>= 0; trng ^= trng >>> 17; trng ^= trng << 5; trng >>>= 0; return trng; }
function tf() { return (tr() >>> 8) / 16777216; }

function worldOk(v, tol) {
  let n = 0;
  for (const b of v.ball) {
    if (!b.active) continue;
    n++;
    if (!Number.isFinite(b.x) || !Number.isFinite(b.y) || Math.abs(b.x) > 2 || Math.abs(b.y) > 2) return [false, n];
    for (let k = 0; k < v.sides; k++) {
      const ex = v.vx[k + 1] - v.vx[k], ey = v.vy[k + 1] - v.vy[k], len = Math.hypot(ex, ey);
      const nx = ey / len, ny = -ex / len, d = v.vx[k] * nx + v.vy[k] * ny;
      if (b.x * nx + b.y * ny + b.r > d + tol) return [false, n];
    }
  }
  return [true, n];
}

function drain(f) { let e; while ((e = B.pop())) f(e); }

console.log('bounce.js tests');

// 1. plays on its own
{
  let count = 0, first = 0;
  B.init(1);
  for (let i = 0; i < 5000; i++) { B.step(); drain(e => { if (!count) first = e.t_ms; count++; }); }
  check(count > 0, `defaults: ${count} notes in the first 5 s with no input (first at ${first} ms)`);
  let n = 0;
  for (let s = 2; s <= 20; s++) { let c = 0; B.init(s); for (let t = 0; t < 5000; t++) { B.step(); drain(() => c++); } n += c > 0; }
  check(n === 19, `defaults: seeds 2..20 all play within 5 s (${n}/19)`);
}

// 2. 30 minutes of random knob turns every 200 ms
{
  const p = B.defaults();
  B.init(7, p);
  trng = 99;
  let ok = true, firstBad = 0, badEv = 0, total = 0, sec = 0, maxSec = 0;
  for (let t = 1; t <= 30 * 60 * 1000; t++) {
    if (t % 200 === 0) {
      switch (tr() % 12) {
        case 0: p.gravity = tf(); break;
        case 1: p.spin = tf() * 2 - 1; break;
        case 2: p.bounce = tf(); break;
        case 3: p.balls = tr() % 9; break;
        case 4: p.size = tf(); break;
        case 5: p.wind = tf(); break;
        case 6: p.sides = 3 + tr() % 6; break;
        case 7: p.quantize = [0, 2, 4, 8][tr() % 4]; p.tempo_bpm = 40 + tf() * 200; break;
        case 8: p.length_ms = 20 + tr() % 1981; break;
        case 9: B.drop(36 + tr() % 48); break;
        case 10: if (tr() % 4 === 0) B.shake(); else B.clearKeys(); break;
        default: p.gravity = tf(); p.bounce = tf(); p.spin = tf() * 2 - 1; p.wind = tf(); break;
      }
      if (tr() % 50 === 0) { p.gravity = 1; p.bounce = 1; p.spin = (tr() & 1) ? 1 : -1; p.wind = 1; }
      B.set(p);
    }
    B.step();
    drain(e => {
      total++; sec++;
      if (!(e.velocity >= 1 && e.velocity <= 127 && e.note >= 0 && e.note <= 127 && e.wall < 8 && e.ball < 8 &&
            e.gate_ms >= 20 && e.gate_ms <= 2000 && e.pan >= -1 && e.pan <= 1)) badEv++;
    });
    if (t % 1000 === 0) { if (sec > maxSec) maxSec = sec; sec = 0; }
    if (t % 5 === 0 && ok) { const [good] = worldOk(B.view(), 2e-3); if (!good) { ok = false; firstBad = t; } }
  }
  check(ok, `30 min random knobs: no NaN, no ball outside the shape${ok ? '' : ` (first problem at ${firstBad} ms)`}`);
  check(badEv === 0, `30 min random knobs: every note's fields in range (${badEv} bad)`);
  check(total > 1800 && maxSec <= 240, `30 min random knobs: event rate sane (${(total / 1800).toFixed(1)} notes/s average, busiest second ${maxSec})`);
}

// 3. a key ball sings its own note
{
  let p = B.defaults(); p.balls = 0;
  B.init(3, p);
  B.drop(64);
  B.advance(1);
  let keyn = 0, wrong = 0, wall = 0;
  for (let i = 0; i < 8000; i++) { B.step(); drain(e => { if (e.is_key) { keyn++; wrong += e.note !== 64; } else wall++; }); }
  check(keyn > 0 && wrong === 0 && wall === 0, `key ball alone: ${keyn} notes, all MIDI 64 (${wrong} wrong)`);
  B.init(3, B.defaults());
  B.drop(50); B.drop(71);
  keyn = wrong = wall = 0;
  for (let i = 0; i < 20000; i++) { B.step(); drain(e => { if (e.is_key) { keyn++; wrong += e.note !== 50 && e.note !== 71; } else wall++; }); }
  check(keyn > 0 && wrong === 0 && wall > 0, `two key balls among 3 wall balls: ${keyn} key notes, all 50 or 71 (${wrong} wrong), ${wall} wall notes`);
}

// 4. cap of 8 and the replacement rule
{
  const p = B.defaults(); p.balls = 3;
  B.init(4, p);
  const first = B.drop(60);
  for (let i = 1; i < 5; i++) B.drop(60 + i);
  let v = B.view();
  const nk = v.ball.filter(b => b.active && b.is_key).length, nw = v.ball.filter(b => b.active && !b.is_key).length;
  const s9 = B.drop(70);
  v = B.view();
  check(nk === 5 && nw === 3 && s9 === first && v.ball[s9].note === 70 && v.n_balls === 8,
        `cap of 8: 3 wall + 5 key balls; the next key replaces the oldest key ball (slot ${s9})`);
  B.clearKeys();
  check(B.view().n_balls === 3, `clear keys: back to the 3 wall balls (${B.view().n_balls})`);
  p.balls = 8; B.set(p);
  const s = B.drop(66);
  v = B.view();
  check(v.n_balls === 8 && v.ball[s].is_key && s === 7, `8 wall balls: a key replaces the newest wall ball (slot ${s})`);
}

// 5. quantize lands on the grid
{
  for (const q of [8, 4, 2]) {
    const p = B.defaults(); p.quantize = q; p.tempo_bpm = 96;
    const step = 60000 / (96 * q);
    B.init(5, p);
    let count = 0, off = 0;
    for (let i = 0; i < 60000; i++) {
      B.step();
      drain(e => { count++; const k = Math.round(e.t_ms / step); if (Math.abs(e.t_ms - k * step) > 1) off++; });
    }
    check(count > 20 && off === 0, `quantize 1/${q * 4} at 96 BPM: ${count} notes, ${off} off the ${step.toFixed(2)} ms grid`);
  }
  const p = B.defaults(); p.quantize = 4; p.ext_clock = 1;
  B.init(5, p);
  let before = 0, after = 0;
  for (let i = 0; i < 3000; i++) { B.step(); drain(() => before++); }
  B.gridTick();
  drain(() => after++);
  check(before === 0 && after > 0, `external clock: notes wait for gridTick (${before} before, ${after} at the tick)`);
}

// 6. SIDES and SIZE changes never lose balls
{
  const p = B.defaults(); p.balls = 5;
  B.init(6, p);
  B.drop(60); B.drop(67);
  trng = 4242;
  let ok = true, lost = 0;
  for (let i = 0; i < 120000; i++) {
    if (i % 50 === 0) {
      if (tr() & 1) p.sides = 3 + tr() % 6; else p.size = tf();
      B.set(p);
      const [good, n] = worldOk(B.view(), 2e-3);
      if (!good) ok = false;
      if (n !== 7) lost++;
    }
    B.step();
    drain(() => {});
  }
  check(ok && lost === 0, `SIDES/SIZE jumps every 50 ms for 2 min: all 7 balls kept, all inside (lost ${lost})`);
}

// 7. view sanity
{
  B.init(1);
  B.advance(3000);
  const v = B.view();
  check(v.sides === 5 && Math.abs(v.size - 0.85) < 1e-4 && v.n_balls === 3 && v.ball[0].trail_n === B.TRAIL &&
        Math.abs(v.vx[5] - v.vx[0]) < 1e-4 && v.wall_note[0] === 62 && v.wall_note[1] === 64,
        'view: 5 sides, size 0.85, 3 balls with trails, wall notes D4 E4 ...');
}

// 8. musical summary
function summary(name, p, seconds = 60) {
  B.init(1, p);
  let n = 0, vmin = 127, vmax = 0, vs = 0, vq = 0, last = -1, gs = 0, gq = 0, ng = 0, minS = 1e9, maxS = 0;
  const walls = new Array(p.sides || 5).fill(0), notes = new Set();
  for (let s = 0; s < seconds; s++) {
    let c = 0;
    B.advance(1000);
    drain(e => {
      n++; c++; vmin = Math.min(vmin, e.velocity); vmax = Math.max(vmax, e.velocity); vs += e.velocity; vq += e.velocity ** 2;
      walls[e.wall]++; notes.add(e.note);
      if (last >= 0 && e.t_ms > last) { const d = e.t_ms - last; gs += d; gq += d * d; ng++; }
      last = e.t_ms;
    });
    if (s >= 2) { minS = Math.min(minS, c); maxS = Math.max(maxS, c); }
  }
  const vm = vs / n, vsd = Math.sqrt(vq / n - vm * vm), gm = gs / ng, gsd = Math.sqrt(gq / ng - gm * gm);
  console.log(`  ${name.padEnd(26)} ${(n / seconds).toFixed(2).padStart(5)} notes/s (per second ${minS}..${maxS}), velocity ${vmin}..${vmax} mean ${vm.toFixed(0)} sd ${vsd.toFixed(0)}, gap mean ${gm.toFixed(0)} ms sd ${gsd.toFixed(0)} (cv ${(gsd / gm).toFixed(2)}), ${notes.size} notes used, walls: ${walls.join(' ')}`);
}
console.log('musical summary (60 s each, seed 1)');
const D = () => B.defaults();
summary('defaults', D());
summary('8 balls', Object.assign(D(), { balls: 8 }));
summary('gravity full', Object.assign(D(), { gravity: 1 }));
summary('no spin', Object.assign(D(), { spin: 0 }));
summary('size small', Object.assign(D(), { size: 0 }));

// 9. timing
{
  B.init(9, Object.assign(D(), { balls: 8, sides: 8, bounce: 1, spin: 1, wind: 1, gravity: 1 }));
  const t0 = process.hrtime.bigint();
  for (let i = 0; i < 1000000; i++) { B.step(); drain(() => {}); }
  const us = Number(process.hrtime.bigint() - t0) / 1e3 / 1e6;
  console.log(`timing: ${us.toFixed(3)} us per step in node (8 balls, 8 walls, everything high)`);
}

// 10. C vs JS (loose): same seeds, defaults, first 60 s each. Counts over 8 seeds (one run alone is chaotic).
{
  const SEEDS = 8;
  let cOut = null;
  try {
    cOut = execFileSync('sh', [path.join(repo, 'firmware/tests/host/bounce_test.sh'), 'dump', '1', '60000', String(SEEDS)],
                        { encoding: 'utf8' });
  } catch (err) { console.log(`  skip C vs JS (could not build/run the C test: ${String(err.message).split('\n')[0]})`); }
  if (cOut) {
    const cs = {};
    let cur = null;
    for (const line of cOut.trim().split('\n')) {
      if (line.startsWith('seed ')) { cur = cs[line.slice(5)] = []; continue; }
      cur.push(line);
    }
    let cTot = 0, jTot = 0;
    const rows = [];
    for (let seed = 1; seed <= SEEDS; seed++) {
      const cev = cs[String(seed)] || [], jev = [];
      B.init(seed);
      for (let t = 0; t < 60000; t++) { B.step(); drain(e => jev.push(`${e.t_ms} ${e.note} ${e.velocity} ${e.wall} ${e.ball} ${e.is_key}`)); }
      let same = 0;
      while (same < cev.length && same < jev.length && cev[same] === jev[same]) same++;
      let tune = 0;   // the same melody: note, wall and ball in order, timing allowed to drift
      while (tune < cev.length && tune < jev.length) {
        const a = cev[tune].split(' '), b = jev[tune].split(' ');
        if (a[1] !== b[1] || a[3] !== b[3] || a[4] !== b[4]) break;
        tune++;
      }
      cTot += cev.length; jTot += jev.length;
      rows.push(`seed ${seed}: C ${cev.length} / JS ${jev.length} notes, ${same} identical, ${tune} same melody`);
    }
    for (const r of rows) console.log(`  ${r}`);
    const diff = Math.abs(cTot - jTot) / Math.max(1, cTot);
    console.log(`C vs JS, ${SEEDS} seeds x 60 s at defaults: C ${cTot} notes, JS ${jTot} (${(diff * 100).toFixed(1)}% apart)`);
    check(diff <= 0.10, `C vs JS note counts within 10% over ${SEEDS} seeds (${(diff * 100).toFixed(1)}%)`);
    console.log('  (identical/same-melody runs are reported, not failed: C float vs JS double drift apart after a while)');
  }
}

console.log(fails ? `FAIL (${fails})` : 'PASS');
process.exit(fails ? 1 : 0);
