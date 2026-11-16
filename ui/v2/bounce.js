/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Bounce, the JS twin of firmware/app/bounce/bounce.{c,h} (spec: plan/v2-bounce.md, "The bounce engine").
 * Same constants, same xorshift32 random numbers, same order of operations as bounce.c. Not bit-exact (JS double vs
 * C float), but the same behaviour; ui/v2/tests/bounce_node.mjs compares the two.
 *
 * Classic script (no modules, works from file://): window.Bounce in the browser, module.exports under node.
 *
 *   var p = Bounce.defaults();          // same fields as bn_params in bounce.h (scale = array of semitone offsets)
 *   Bounce.init(seed, p);               // restart (same seed = same start); p omitted = defaults
 *   Bounce.set(p);                      // whenever a knob moves
 *   Bounce.advance(ms) or Bounce.step() // 1 ms per step
 *   var ev; while ((ev = Bounce.pop())) play(ev.note, ev.velocity, ev.gate_ms, ev.pan);
 *        // ev = {note, velocity, gate_ms, wall, ball, is_key, pan, t_ms}
 *   Bounce.drop(note) -> slot;  Bounce.shake();  Bounce.clearKeys();  Bounce.gridTick();  Bounce.timeMs()
 *   var v = Bounce.view();              // {angle, sides, size, vx[], vy[], wall_flash[], wall_note[], shake, n_balls,
 *                                       //  ball[8]: {active, x, y, r, is_key, colour, note, glow, trail_n, tx[], ty[]}}
 * Coordinates: play-area units, centre origin, x right, y DOWN; the play area has radius 1, the shape's
 * circumradius is v.size. Screen: px = cx + x * P, py = cy + y * P (P = play-area radius in pixels).
 */
(function (root) {
  'use strict';

  var MAX_BALLS = 8, MIN_SIDES = 3, MAX_SIDES = 8, TRAIL = 8, TRAIL_MS = 16, QUEUE = 32;

  /* constants rounded to float like the C ones (the C engine runs in float) so the twins drift apart more slowly */
  var F = Math.fround;
  var DT = F(0.001), PI = F(3.14159265358979), TWO_PI = F(6.28318530717959);
  var G_MAX = 4.0, WIND_MAX = 1.5, WIND_TAU = 1.5, WIND_HOLD_MIN = 2000, WIND_HOLD_RNG = 3000;
  var DRAG = 0.05, VMAX = 6.0, SPIN_DEAD = 0.04, SPIN_MAX = 2.5, E_MIN = 0.35, E_RANGE = 0.70, FRICTION = 0.9;
  var NOTE_MIN_S = 0.12, COOLDOWN_MS = 35, VEL_FULL_S = 2.5, REST_SPEED = 0.08, REST_MS = 1500;
  var KICK_MIN = 1.0, KICK_RNG = 1.5, SHAKE_MIN = 2.0, SHAKE_RNG = 2.0, SHAKE_SPIN = 2.5, SHAKE_TAU = 0.8;
  var FLASH_MS = 250.0, SHAKE_FLASH_MS = 300.0, R_MID = 0.0525, R_STEP = 0.0175, SLIP = 0.001, PUSH_PASSES = 4;
  var WALL_OCT = [0, -1, 1, 0, -1, 1, 0, 1];

  function newBall() {
    return { x: 0, y: 0, vx: 0, vy: 0, r: 0, glow: 0, cool: 0, rest: 0, active: 0, is_key: 0, note: 0, colour: 0,
             oct: 0, seq: 0, th: 0, tn: 0, tx: new Array(TRAIL).fill(0), ty: new Array(TRAIL).fill(0) };
  }

  var W = {
    p: null, rng: 1, t: 0, seq: 0,
    g: 0, wind_s: 0, omega_knob: 0, e: 0, scale: 0, step_ms: 0, base: 0,
    n: 0, c0: new Array(MAX_SIDES).fill(0), s0: new Array(MAX_SIDES).fill(0),
    theta: 0, theta_c: 0, burst: 0, omega: 0, nx: new Array(MAX_SIDES).fill(0), ny: new Array(MAX_SIDES).fill(0), d: 0,
    flash: new Array(MAX_SIDES).fill(0), shake: 0,
    wx: 0, wy: 0, wtx: 0, wty: 0, wind_timer: 0, phase: 0,
    b: [], q: [], qr: 0
  };
  for (var bi = 0; bi < MAX_BALLS; bi++) W.b.push(newBall());

  /* ---- xorshift32 ---- */
  function rndU32() {
    var x = W.rng;
    x ^= x << 13; x >>>= 0;
    x ^= x >>> 17;
    x ^= x << 5; x >>>= 0;
    W.rng = x;
    return x;
  }
  function rnd() { return (rndU32() >>> 8) / 16777216; }   /* [0, 1) */

  function clampf(v, lo, hi) { return v < lo ? lo : (v > hi ? hi : v); }
  function clampi(v, lo, hi) { v = Math.trunc(+v || 0); return v < lo ? lo : (v > hi ? hi : v); }

  /* ---- shape ---- */
  function shapeTables() {
    for (var k = 0; k < W.n; k++) {
      var a = -PI * 0.5 + TWO_PI * (k + 0.5) / W.n;
      W.c0[k] = F(Math.cos(a)); W.s0[k] = F(Math.sin(a));
    }
  }
  function shapeNow() {
    var c = F(Math.cos(W.theta)), s = F(Math.sin(W.theta));
    for (var k = 0; k < W.n; k++) {
      W.nx[k] = F(W.c0[k] * c - W.s0[k] * s);
      W.ny[k] = F(W.s0[k] * c + W.c0[k] * s);
    }
    W.d = F(F(Math.cos(F(PI / W.n))) * W.scale);
  }
  function wallNote(k, oct) {
    var len = W.p.scale_len;
    var note = W.base + 12 * oct + W.p.scale[k % len] + 12 * Math.floor(k / len);
    return clampi(note, 0, 127);
  }

  /* ---- balls ---- */
  function placeRandom(b) {
    var a = rnd() * TWO_PI, rad = rnd() * 0.4 * W.d;
    var va = rnd() * TWO_PI, sp = 0.5 + rnd() * 1.0;
    b.x = Math.cos(a) * rad; b.y = Math.sin(a) * rad;
    b.vx = Math.cos(va) * sp; b.vy = Math.sin(va) * sp;
    b.rest = 0; b.tn = 0; b.th = 0;
  }
  function countKeys() { var n = 0; for (var i = 0; i < MAX_BALLS; i++) n += (W.b[i].active && W.b[i].is_key) ? 1 : 0; return n; }
  function countWalls() { var n = 0; for (var i = 0; i < MAX_BALLS; i++) n += (W.b[i].active && !W.b[i].is_key) ? 1 : 0; return n; }
  function newestWall() {
    var best = -1;
    for (var i = 0; i < MAX_BALLS; i++)
      if (W.b[i].active && !W.b[i].is_key && (best < 0 || W.b[i].seq > W.b[best].seq)) best = i;
    return best;
  }
  function freeSlot() { for (var i = 0; i < MAX_BALLS; i++) if (!W.b[i].active) return i; return -1; }

  function rebalance() {
    var want = W.p.balls, room = MAX_BALLS - countKeys();
    if (want > room) want = room;
    while (countWalls() > want) W.b[newestWall()].active = 0;
    while (countWalls() < want) {
      var i = freeSlot(), b = W.b[i];
      b.active = 1; b.is_key = 0; b.note = 0; b.colour = i;
      b.oct = WALL_OCT[i];
      b.r = R_MID - R_STEP * b.oct;
      b.cool = 0; b.glow = 0; b.seq = ++W.seq;
      placeRandom(b);
    }
  }

  function contain() {
    for (var i = 0; i < MAX_BALLS; i++) {
      var b = W.b[i], k, pass, moved = 1, bad;
      if (!b.active) continue;
      for (pass = 0; pass < PUSH_PASSES && moved; pass++)
        for (moved = 0, k = 0; k < W.n; k++) {
          var pen = b.x * W.nx[k] + b.y * W.ny[k] + b.r - W.d;
          if (pen > 0) { b.x -= W.nx[k] * pen; b.y -= W.ny[k] * pen; moved = 1; }
        }
      bad = !(b.x === b.x) || !(b.y === b.y) || !(b.vx === b.vx) || !(b.vy === b.vy);
      for (k = 0; k < W.n && !bad; k++)
        if (b.x * W.nx[k] + b.y * W.ny[k] + b.r - W.d > SLIP) bad = true;
      if (bad) placeRandom(b);
    }
  }

  /* ---- notes ---- */
  function emit(bi, k, s) {
    var b = W.b[bi];
    if (W.q.length >= QUEUE) return;
    var f = s / VEL_FULL_S;
    if (f > 1) f = 1;
    var vel = Math.trunc(24.0 + 103.0 * Math.pow(f, 0.7) + 0.5);
    W.q.push({
      note: b.is_key ? b.note : wallNote(k, b.oct),
      velocity: clampi(vel, 1, 127),
      gate_ms: W.p.length_ms,
      wall: k, ball: bi, is_key: b.is_key,
      pan: clampf(b.x / W.scale, -1, 1),
      t_ms: W.t
    });
    if (!W.p.quantize) W.qr = W.q.length;
  }
  function release() {
    for (var i = W.qr; i < W.q.length; i++) W.q[i].t_ms = W.t;
    W.qr = W.q.length;
  }

  /* ---- public ---- */
  function defaults() {
    return { gravity: 0.35, spin: 0.42, bounce: 0.714, size: 0.70, wind: 0.25, sides: 5, balls: 3, quantize: 0,
             ext_clock: 0, tempo_bpm: 96, length_ms: 180, scale: [0, 2, 3, 5, 7, 9, 10, 0, 0, 0, 0, 0], scale_len: 7,
             root: 2, octave: 4 };
  }

  function set(inp) {
    var d = defaults(), p = {}, key;
    for (key in d) p[key] = (inp && inp[key] !== undefined) ? inp[key] : d[key];
    var oldN = W.n, oldScale = W.scale, i, a;
    p.gravity = clampf(+p.gravity, 0, 1);
    p.spin = clampf(+p.spin, -1, 1);
    p.bounce = clampf(+p.bounce, 0, 1);
    p.size = clampf(+p.size, 0, 1);
    p.wind = clampf(+p.wind, 0, 1);
    p.sides = clampi(p.sides, MIN_SIDES, MAX_SIDES);
    p.balls = clampi(p.balls, 0, MAX_BALLS);
    p.quantize = clampi(p.quantize, 0, 16);
    p.ext_clock = p.ext_clock ? 1 : 0;
    p.tempo_bpm = clampf(+p.tempo_bpm, 20, 300);
    p.length_ms = clampi(p.length_ms, 20, 2000);
    p.scale_len = clampi(p.scale_len, 1, 12);
    var sc = [];
    for (i = 0; i < 12; i++) sc.push(clampi(p.scale[i] !== undefined ? p.scale[i] : 0, 0, 11));
    p.scale = sc;
    p.root = clampi(p.root, 0, 11);
    p.octave = clampi(p.octave, -1, 8);
    if (W.p && W.p.quantize && !p.quantize) { W.p.quantize = 0; release(); }
    W.p = p;

    W.g = F(G_MAX * F(p.gravity));
    W.wind_s = F(WIND_MAX * F(p.wind));
    a = p.spin < 0 ? -p.spin : p.spin;
    if (a < SPIN_DEAD) W.omega_knob = 0;
    else {
      var x = (a - SPIN_DEAD) / (1.0 - SPIN_DEAD);
      W.omega_knob = F(x * x * SPIN_MAX * (p.spin < 0 ? -1 : 1));
    }
    W.e = F(F(E_MIN) + F(E_RANGE) * F(p.bounce));
    W.scale = F(0.5 + 0.5 * F(p.size));
    W.base = 12 * (p.octave + 1) + p.root;
    W.step_ms = p.quantize ? 60000.0 / (p.tempo_bpm * p.quantize) : 0;

    if (W.n !== p.sides) { W.n = p.sides; shapeTables(); }
    if (oldScale > 0 && oldScale !== W.scale) {
      var f = W.scale / oldScale;
      for (i = 0; i < MAX_BALLS; i++) { W.b[i].x *= f; W.b[i].y *= f; }
    }
    shapeNow();
    rebalance();
    if (oldN !== W.n || oldScale !== W.scale) contain();
  }

  function init(seed, p) {
    var i;
    for (i = 0; i < MAX_BALLS; i++) W.b[i].active = 0;
    for (i = 0; i < MAX_SIDES; i++) W.flash[i] = 0;
    seed = (seed >>> 0);
    W.rng = seed ? seed : 0x9E3779B9;
    for (i = 0; i < 8; i++) rndU32();
    W.t = 0; W.seq = 0; W.theta = 0; W.theta_c = 0; W.burst = 0; W.omega = 0; W.shake = 0;
    W.wx = W.wy = W.wtx = W.wty = 0; W.wind_timer = 0; W.phase = 0;
    W.q = []; W.qr = 0;
    W.n = 0; W.scale = 0; if (W.p) W.p.quantize = 0;
    set(p || defaults());
  }

  function drop(note) {
    note = clampi(note, 0, 127);
    var i = freeSlot(), j, oct, b;
    if (i < 0) {
      for (j = 0; j < MAX_BALLS; j++)
        if (W.b[j].active && W.b[j].is_key && (i < 0 || W.b[j].seq < W.b[i].seq)) i = j;
      if (i < 0) i = newestWall();
    }
    b = W.b[i];
    oct = Math.trunc((note - W.base + 120) / 12) - 10;
    oct = clampi(oct, -1, 1);
    b.active = 1; b.is_key = 1; b.note = note; b.colour = note % 8;
    b.oct = oct;
    b.r = R_MID - R_STEP * oct;
    b.cool = 0; b.glow = 0; b.seq = ++W.seq;
    b.x = (rnd() - 0.5) * 0.16 * W.scale;
    b.y = -(W.d - b.r - 0.04);
    b.vx = (rnd() - 0.5) * 0.8;
    b.vy = 0;
    b.rest = 0; b.tn = 0; b.th = 0;
    rebalance();
    return i;
  }

  function shake() {
    for (var i = 0; i < MAX_BALLS; i++) {
      var b = W.b[i];
      if (!b.active) continue;
      var a = rnd() * TWO_PI, sp = SHAKE_MIN + rnd() * SHAKE_RNG;
      b.vx += Math.cos(a) * sp; b.vy += Math.sin(a) * sp;
      b.rest = 0;
    }
    W.burst = W.omega_knob < 0 ? -SHAKE_SPIN : SHAKE_SPIN;
    W.shake = 1;
  }

  function clearKeys() {
    for (var i = 0; i < MAX_BALLS; i++) if (W.b[i].is_key) { W.b[i].active = 0; W.b[i].is_key = 0; }
    rebalance();
  }

  function step() {
    var i, j, k, b, ax, ay, damp = F(1.0 - F(DRAG * DT));
    W.t++;

    /* 1. forces */
    if (--W.wind_timer <= 0) {
      W.wtx = rnd() * 2 - 1;
      W.wty = rnd() * 2 - 1;
      W.wind_timer = WIND_HOLD_MIN + Math.trunc(rnd() * WIND_HOLD_RNG);
    }
    W.wx += (W.wtx - W.wx) * (DT / WIND_TAU);
    W.wy += (W.wty - W.wy) * (DT / WIND_TAU);
    ax = W.wind_s * W.wx;
    ay = W.g + W.wind_s * W.wy;

    W.omega = W.omega_knob + W.burst;
    W.burst *= 1.0 - DT / SHAKE_TAU;
    var ky = W.omega * DT - W.theta_c, kt = W.theta + ky;   /* compensated, as in C */
    W.theta_c = (kt - W.theta) - ky;
    W.theta = kt;
    if (W.theta >= TWO_PI) W.theta -= TWO_PI;
    else if (W.theta < 0) W.theta += TWO_PI;
    shapeNow();

    /* 2. move */
    for (i = 0; i < MAX_BALLS; i++) {
      b = W.b[i];
      if (!b.active) continue;
      b.vx = (b.vx + ax * DT) * damp;
      b.vy = (b.vy + ay * DT) * damp;
      var v2 = b.vx * b.vx + b.vy * b.vy;
      if (v2 > VMAX * VMAX) { var f = VMAX / Math.sqrt(v2); b.vx *= f; b.vy *= f; }
      b.x += b.vx * DT;
      b.y += b.vy * DT;
      if (b.cool > 0) b.cool--;
      if (b.glow > 0) { b.glow -= 1.0 / FLASH_MS; if (b.glow < 0) b.glow = 0; }
    }

    /* 3. walls */
    for (i = 0; i < MAX_BALLS; i++) {
      b = W.b[i];
      if (!b.active) continue;
      for (k = 0; k < W.n; k++) {
        var nx = W.nx[k], ny = W.ny[k];
        var pd = b.x * nx + b.y * ny, pen = pd + b.r - W.d;
        if (pen <= 0) continue;
        var cx = b.x + nx * b.r, cy = b.y + ny * b.r;
        var ux = -W.omega * cy, uy = W.omega * cx;
        var rx = b.vx - ux, ry = b.vy - uy;
        var s = rx * nx + ry * ny;
        b.x -= nx * pen; b.y -= ny * pen;
        if (s > 0) {
          var tx = rx - s * nx, ty = ry - s * ny;
          b.vx = ux - W.e * s * nx + FRICTION * tx;
          b.vy = uy - W.e * s * ny + FRICTION * ty;
          if (s > NOTE_MIN_S && b.cool <= 0) {
            emit(i, k, s);
            b.cool = COOLDOWN_MS;
            b.glow = 1;
            W.flash[k] = 1;
          }
        }
      }
    }

    /* 4. ball-ball */
    for (i = 0; i < MAX_BALLS; i++) {
      var A = W.b[i];
      if (!A.active) continue;
      for (j = i + 1; j < MAX_BALLS; j++) {
        var B = W.b[j];
        if (!B.active) continue;
        var dx = B.x - A.x, dy = B.y - A.y;
        var d2 = dx * dx + dy * dy, rr = A.r + B.r;
        if (d2 >= rr * rr || d2 < 1e-12) continue;
        var dist = Math.sqrt(d2), mx = dx / dist, my = dy / dist;
        var rel = (A.vx - B.vx) * mx + (A.vy - B.vy) * my;
        if (rel > 0) {
          A.vx -= rel * mx; A.vy -= rel * my;
          B.vx += rel * mx; B.vy += rel * my;
        }
        var ov = (rr - dist) * 0.5;
        A.x -= mx * ov; A.y -= my * ov;
        B.x += mx * ov; B.y += my * ov;
      }
    }

    /* 5. safety */
    contain();

    /* 6. rest kick */
    for (i = 0; i < MAX_BALLS; i++) {
      b = W.b[i];
      if (!b.active) continue;
      var sx = b.vx + W.omega * b.y, sy = b.vy - W.omega * b.x;   /* speed relative to the turning shape */
      if (sx * sx + sy * sy < REST_SPEED * REST_SPEED) {
        if (++b.rest >= REST_MS) {
          b.rest = 0;
          if (W.p.wind > 0) {
            b.vy -= KICK_MIN + rnd() * KICK_RNG;
            b.vx += (rnd() - 0.5) * 0.6;
          }
        }
      } else b.rest = 0;
    }

    /* trails, fades */
    if (W.t % TRAIL_MS === 0)
      for (i = 0; i < MAX_BALLS; i++) {
        b = W.b[i];
        if (!b.active) continue;
        b.th = (b.th + 1) % TRAIL;
        b.tx[b.th] = b.x; b.ty[b.th] = b.y;
        if (b.tn < TRAIL) b.tn++;
      }
    for (k = 0; k < MAX_SIDES; k++)
      if (W.flash[k] > 0) { W.flash[k] -= 1.0 / FLASH_MS; if (W.flash[k] < 0) W.flash[k] = 0; }
    if (W.shake > 0) { W.shake -= 1.0 / SHAKE_FLASH_MS; if (W.shake < 0) W.shake = 0; }

    /* quantize grid */
    if (W.p.quantize && !W.p.ext_clock) {
      W.phase += 1;
      if (W.phase >= W.step_ms) {
        W.phase -= W.step_ms;
        if (W.phase >= W.step_ms) W.phase = 0;
        release();
      }
    }
  }

  function advance(ms) { for (var i = 0; i < ms; i++) step(); }
  function gridTick() { if (W.p.quantize && W.p.ext_clock) release(); }
  function pop() {
    if (!W.qr) return null;
    W.qr--;
    return W.q.shift();
  }

  function view(out) {
    var v = out || { vx: [], vy: [], wall_flash: [], wall_note: [], ball: [] }, i, k;
    v.angle = W.theta; v.sides = W.n; v.size = W.scale;
    if (!v.vx) { v.vx = []; v.vy = []; v.wall_flash = []; v.wall_note = []; v.ball = []; }
    for (k = 0; k <= W.n; k++) {
      var a = -PI * 0.5 + TWO_PI * k / W.n + W.theta;
      v.vx[k] = Math.cos(a) * W.scale; v.vy[k] = Math.sin(a) * W.scale;
    }
    v.vx.length = v.vy.length = W.n + 1;
    for (k = 0; k < MAX_SIDES; k++) {
      v.wall_flash[k] = k < W.n ? W.flash[k] : 0;
      v.wall_note[k] = k < W.n ? wallNote(k, 0) : 0;
    }
    v.shake = W.shake;
    v.n_balls = 0;
    for (i = 0; i < MAX_BALLS; i++) {
      var b = W.b[i], o = v.ball[i] || (v.ball[i] = { tx: [], ty: [] });
      o.active = b.active;
      if (!b.active) { o.trail_n = 0; continue; }
      v.n_balls++;
      o.x = b.x; o.y = b.y; o.r = b.r;
      o.is_key = b.is_key; o.colour = b.colour; o.note = b.is_key ? b.note : 0;
      o.glow = b.glow;
      o.trail_n = b.tn;
      for (k = 0; k < b.tn; k++) {
        var h = (b.th - k + TRAIL) % TRAIL;
        o.tx[k] = b.tx[h]; o.ty[k] = b.ty[h];
      }
    }
    return v;
  }

  var Bounce = {
    MAX_BALLS: MAX_BALLS, MIN_SIDES: MIN_SIDES, MAX_SIDES: MAX_SIDES, TRAIL: TRAIL, TRAIL_MS: TRAIL_MS, QUEUE: QUEUE,
    defaults: defaults, init: init, set: set, drop: drop, shake: shake, clearKeys: clearKeys,
    step: step, advance: advance, gridTick: gridTick, pop: pop, view: view,
    timeMs: function () { return W.t; }
  };
  init(1);
  root.Bounce = Bounce;
  if (typeof module !== 'undefined' && module.exports) module.exports = Bounce;
})(typeof window !== 'undefined' ? window : globalThis);
