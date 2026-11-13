/* Murmuration engine, part 2 of 2: birds, memory, states, growth.
 * Mirrors the C spec (research/generative-engines.md section 7) one to one: same names, same order.
 * Call murmur_tick() TICK_HZ times per second. It returns nothing; note events land in e.events.
 * Needs murmur-core.js loaded first.
 */
(function (root) {
  'use strict';
  var M = root.Murmur;
  var C = M.core;
  var mul_shr = C.mul_shr, mul_q15 = C.mul_q15, idiv = C.idiv, iabs = C.iabs, clamp = C.clamp;
  var POS_ONE = C.POS_ONE, POS_MASK = C.POS_MASK, Q15 = C.Q15_ONE;

  /* ---- constants (same values as the C header) ---- */
  var TICK_HZ = 1000;
  var MAX_BIRDS = 12, MAX_CORE = 8, MAX_SLOTS = 16, MAX_EVENTS = 32;
  var ST_WANDER = 0, ST_FLOCK = 1, ST_MOTIF = 2, ST_SCATTER = 3;
  var STATE_NAMES = ['WANDER', 'FLOCK', 'MOTIF', 'SCATTER'];
  var EV_SING = 0, EV_CHIRP = 1;
  /* parameter ids */
  var P_SETTLE = 0, P_SLIP = 1, P_GROW = 2, P_BIRDS = 3, P_WIND = 4, P_ALTITUDE = 5,
      P_HARMONY = 6, P_SPIN = 7, P_SCALE = 8, P_ROOT = 9, P_STEPS = 10,
      P_MASK = 11,                            // added 13 Nov 2026: the pool mask (core mask_weights), default all 12
      P_HOLD = 12,                            // added 13 Nov 2026: hold the motif (REC), default off
      P_CLOCK = 13,                           // added 13 Nov 2026: the beam follows an external clock (murmur_clock_pulse)
      P_COUNT = 14;

  var FOCUS_SHIFT = 14;                       // focus glides to Settle with a ~16 s time constant
  var F_FLOCK_ON = 11469, F_FLOCK_OFF = 8192;  // 0.35 / 0.25
  var F_LOCK = 19661, F_UNLOCK = 16384;        // 0.60 / 0.50
  var K_SPRING_MAX = 2600;                     // roost spring at focus 1 (Q24 per tick^2)
  var DAMP_MIN = 200, DAMP_MAX = 1800;         // velocity damping per tick (Q16)
  var VEL_SHIFT = 8;                           // velocities/forces carry 8 extra fraction bits (Q24 << 8)
  var WIND_MAX = 64 << 8, WIND_HOLD = 150;     // wind force, ticks between new gust targets
  var K_ALT = 16, K_COH = 8;                   // altitude pull, flock cohesion (applied >> 16)
  var SEP_TH = POS_ONE >> 5, SEP_SHIFT = 4;    // birds closer than 1/32 bar push apart (timing)
  var RESTITUTION = 52429;                     // 0.8 bounce (Q16)
  var CHIRP_V = 3000 << 8, CHIRP_COOL = 80;         // wall-hit speed needed for a chirp, global cooldown
  var V_MAX = (POS_ONE >> 6) << 8;
  var Q1 = POS_ONE >> 2, Q3 = 3 * (POS_ONE >> 2);
  /* external clock: MIDI's 24 a quarter note, 96 a bar; ticks per pulse (Q4) kept within 1..125 (20 BPM) */
  var CLK_PPB = 96, CLK_STEP = 174762, CLK_TPP4_MIN = 16, CLK_TPP4_MAX = 2000;   // CLK_STEP = floor(POS_ONE / 96)

  function make_bird() {
    return { alive: 0, core: 0, gen: 0, mass: 1, home: -1, last: -1, life: 0, refr: 0,
             th: 0, y: 0, vth: 0, vy: 0, wth: 0, wy: 0, tth: 0, ty: 0, wtimer: 0 };
  }
  function make_slot() { return { on: 0, note: 0, vel: 0, owner: -1, gen: 0 }; }

  function murmur_init(seed) {
    var e = { seed: seed >>> 0, tick: 0, bar: 0, phase: 0, state: ST_WANDER, focus: 0, focus_acc: 0,
              lock_bars: 0, scatter_bars: 0, chirp_cool: 0, birds: [], mem: [], events: [], p: [],
              rng_wind: C.rng_make(seed | 0, 1), rng_ev: C.rng_make(seed | 0, 2),
              rng_grow: C.rng_make(seed | 0, 3), rng_flock: C.rng_make(seed | 0, 4),
              acc_th: [], state_changes: 0 };
    for (var i = 0; i < MAX_BIRDS; i++) { e.birds.push(make_bird()); e.acc_th.push(0); }
    for (var k = 0; k < MAX_SLOTS; k++) e.mem.push(make_slot());
    /* defaults: Settle .7, Slip .3, Grow .4, 5 birds, Wind .5, Altitude .55, Harmony .8, 72 BPM, Dorian, C, 16 steps,
     * all 12 notes, not held */
    e.p = [22937, 9830, 13107, 5, 16384, 18022, 26214, 72, 2, 0, 16, C.MASK_ALL, 0, 0];
    /* external clock (P_CLOCK): the pulse in the bar (-1: waiting for the first), ticks since it, ticks per pulse (Q4),
     * a bar ended between two ticks */
    e.clk_k = -1; e.clk_dt = 0; e.clk_tpp4 = 0; e.clk_wrap = 0;
    e.clk_n = 0; e.clk_acc = 0;     // the pace: pulses and ticks in this quarter note (bunched pulses do not bias it)
    e.hold_mask = 0;                // the slots that were sounding when the motif was held (bit k: slot k)
    e.wt = C.mask_weights(C.SCALES[e.p[P_SCALE]].w, e.p[P_MASK]);   // the weights in use (scale and mask)
    for (var b = 0; b < e.p[P_BIRDS]; b++) spawn_core(e);
    return e;
  }

  function murmur_set_param(e, id, v) {
    if (id === P_BIRDS) v = clamp(v, 1, MAX_CORE);
    else if (id === P_SPIN) v = clamp(v, 20, 160);
    else if (id === P_SCALE) v = clamp(v, 0, C.SCALES.length - 1);
    else if (id === P_ROOT) v = clamp(v, 0, 11);
    else if (id === P_STEPS) v = (v === 8 || v === 12) ? v : 16;
    else if (id === P_MASK) v = (v & 0xFFF) | 1;   // 12 bits, the root always in
    else if (id === P_HOLD) v = v ? 1 : 0;
    else if (id === P_CLOCK) v = v ? 1 : 0;
    else v = clamp(v, 0, Q15);
    if (id === P_CLOCK && v) {      // on (again: a MIDI start): the next pulse is the bar's first; the pace from Spin for now
      e.clk_k = -1; e.clk_dt = 0; e.clk_wrap = 0; e.clk_n = 0; e.clk_acc = 0;
      e.clk_tpp4 = clamp(idiv(idiv(240000, e.p[P_SPIN]) << 4, CLK_PPB), CLK_TPP4_MIN, CLK_TPP4_MAX);
    }
    if (id === P_HOLD) {            // held: the tune now (the sounding slots) is kept; let go: nothing is
      if (v && !e.p[P_HOLD]) {
        e.hold_mask = 0;
        for (var h = 0; h < steps(e); h++) if (e.mem[h].on) e.hold_mask |= 1 << h;
      } else if (!v) e.hold_mask = 0;
    }
    e.p[id] = v;
    if (id === P_SCALE || id === P_MASK) e.wt = C.mask_weights(C.SCALES[e.p[P_SCALE]].w, e.p[P_MASK]);
    if (id === P_STEPS) {           // slots beyond the new length are forgotten
      for (var k = v; k < MAX_SLOTS; k++) { e.hold_mask &= ~(1 << k); forget_slot(e, k); }
    }
  }

  /* ---- small helpers ---- */
  function steps(e) { return e.p[P_STEPS]; }
  function ticks_per_bar(e) { return e.p[P_CLOCK] ? e.clk_tpp4 * 6 : idiv(240000, e.p[P_SPIN]); }   // clock: 96 pulses (Q4)
  function slot_th(e, k) { return idiv(k * POS_ONE, steps(e)); }
  function slot_of(e, th) { return mul_shr((th + idiv(POS_ONE, 2 * steps(e))) & POS_MASK, steps(e), 24); }
  function weights(e) { return e.wt; }
  function thresh(e) { return C.harmony_threshold(e.p[P_HARMONY]); }
  function snap_note(e, s) { return C.quantize_x(s * 256, weights(e), thresh(e), -1); }

  function free_bird(e) { for (var i = 0; i < MAX_BIRDS; i++) if (!e.birds[i].alive) return i; return -1; }
  function forget_slot(e, k) {
    var s = e.mem[k];
    if (s.owner >= 0 && e.birds[s.owner].home === k) e.birds[s.owner].home = -1;
    if (e.p[P_HOLD] && ((e.hold_mask >> k) & 1)) { s.owner = -1; return; }   // a held note stays (its bird may go)
    s.on = 0; s.owner = -1; s.gen = 0;
  }
  function kill_bird(e, i) {
    var b = e.birds[i];
    if (b.home >= 0 && e.mem[b.home].owner === i) forget_slot(e, b.home);
    b.alive = 0; b.home = -1;
  }
  function spawn_core(e) {
    var i = free_bird(e); if (i < 0) return;
    var b = e.birds[i], r = e.rng_flock;
    b.alive = 1; b.core = 1; b.gen = 0; b.home = -1; b.last = -1; b.life = 0; b.refr = 0;
    b.mass = 1 + C.rng_below(r, 8);
    b.th = C.rng_next(r) & POS_MASK;
    b.y = (e.p[P_ALTITUDE] << 9) + C.rng_bipolar(r, POS_ONE >> 3);
    b.y = clamp(b.y, 0, POS_ONE - 1);
    b.vth = 0; b.vy = 0; b.wth = 0; b.wy = 0; b.tth = 0; b.ty = 0;
    b.wtimer = C.rng_below(r, WIND_HOLD);
  }

  function emit(e, kind, i, note, vel, dur) {
    if (e.events.length >= MAX_EVENTS) return;   // C: ring buffer full -> drop
    var b = e.birds[i];
    e.events.push({ tick: e.tick, kind: kind, bird: i, note: C.BASE_NOTE + e.p[P_ROOT] + note,
                    vel: vel, dur: dur, gen: b.gen, mass: b.mass, focus: e.focus, state: e.state });
  }

  /* ---- singing: called when the beam sweeps over bird i ---- */
  function sing(e, i) {
    var b = e.birds[i];
    if (b.refr > 0) return;
    var tpb = ticks_per_bar(e), tps = idiv(tpb, steps(e));
    b.refr = tpb >> 3;
    var k = slot_of(e, b.th), slot = e.mem[k];
    var at_home = (b.home === k && slot.on === 1);
    var note, vel;
    var speed = iabs(b.vth) + iabs(b.vy);
    if (at_home && e.state !== ST_WANDER && e.state !== ST_SCATTER) {
      note = snap_note(e, slot.note); vel = slot.vel;
      if (e.state === ST_MOTIF && C.rng_chance(e.rng_ev, idiv(e.p[P_SLIP], 10))) {
        var j = C.rng_below(e.rng_ev, steps(e));             // deja-vu style stray: borrow another beat's note
        if (e.mem[j].on) note = snap_note(e, e.mem[j].note);
      }
    } else {
      var rest_p = (e.state === ST_MOTIF) ? 16384 : ((Q15 - e.focus) >> 1);
      if (C.rng_chance(e.rng_ev, rest_p)) return;
      note = C.quantize_x(C.y_to_x(b.y), weights(e), thresh(e), b.last);
      vel = clamp(50 + b.mass * 5 + Math.min(20, speed >> 17) - b.gen * 10, 20, 120);
      if (e.state !== ST_MOTIF && !e.p[P_HOLD]) {       // (held: the memory is not written)
        var keep = Q15 - e.focus;
        if (C.rng_chance(e.rng_ev, mul_q15(keep, keep))) {     // Turing-style write: memory hardens as focus rises
          if (slot.owner >= 0 && slot.owner !== i) e.birds[slot.owner].home = -1;
          if (b.home >= 0 && b.home !== k && e.mem[b.home].owner === i) e.mem[b.home].owner = -1;
          slot.on = 1; slot.note = note; slot.vel = vel; slot.owner = i; slot.gen = b.gen;
          b.home = k;
        }
      }
    }
    b.last = note;
    emit(e, EV_SING, i, note, vel, tps * (2 + (b.mass >> 2)));
  }

  function chirp(e, i, impact) {
    if (e.chirp_cool > 0) return;
    e.chirp_cool = CHIRP_COOL;
    var b = e.birds[i];
    var note = C.quantize_x(C.y_to_x(b.y), weights(e), thresh(e), -1);
    emit(e, EV_CHIRP, i, note, Math.min(70, 20 + (impact >> 16)), idiv(ticks_per_bar(e), steps(e)) >> 1);
  }

  /* ---- once per bar ---- */
  function cohesion_ok(e) {
    var homed = 0, cores = 0, tol_th = idiv(POS_ONE, 8 * steps(e)), tol_y = idiv(POS_ONE, 2 * C.NOTE_SPAN);
    for (var i = 0; i < MAX_BIRDS; i++) {
      var b = e.birds[i];
      if (!b.alive || !b.core) continue;
      cores++;
      if (b.home < 0 || !e.mem[b.home].on) continue;
      if (iabs(C.wrap_diff(slot_th(e, b.home), b.th)) > tol_th) return false;
      if (iabs(C.note_to_y(e.mem[b.home].note) - b.y) > tol_y) return false;
      homed++;
    }
    return homed > 0 && homed * 4 >= cores * 3;
  }

  function set_state(e, s) { if (e.state !== s) { e.state = s; e.state_changes++; } e.lock_bars = 0; }

  function scatter(e) {
    if (e.p[P_HOLD]) return;                          // a held motif does not scatter
    var slip = e.p[P_SLIP];
    set_state(e, ST_SCATTER);
    e.scatter_bars = 1;
    var kick = (3000 + mul_q15(slip, 6000)) << 8;
    for (var i = 0; i < MAX_BIRDS; i++) {
      var b = e.birds[i];
      if (!b.alive) continue;
      b.vth += C.rng_bipolar(e.rng_flock, kick);
      b.vy += C.rng_bipolar(e.rng_flock, kick);
    }
    var p_forget = 8192 + (slip >> 1);
    for (var k = 0; k < steps(e); k++) if (e.mem[k].on && C.rng_chance(e.rng_flock, p_forget)) forget_slot(e, k);
    e.focus_acc = mul_shr(e.focus_acc, Q15 - (19661 + mul_q15(slip, 13106)), 15);
  }

  function adopt_homes(e) {
    var L = steps(e);
    for (var i = 0; i < MAX_BIRDS; i++) {
      var b = e.birds[i];
      if (!b.alive || b.home >= 0) continue;
      var best = -1, bestd = POS_ONE, best_free = -1, bestd_free = POS_ONE;
      for (var k = 0; k < L; k++) {
        var s = e.mem[k], d = iabs(C.wrap_diff(slot_th(e, k), b.th));
        if (s.on && s.owner < 0 && d < bestd) { best = k; bestd = d; }
        if (!s.on && d < bestd_free) { best_free = k; bestd_free = d; }
      }
      if (best >= 0) { e.mem[best].owner = i; b.home = best; }
      else if (best_free >= 0 && !e.p[P_HOLD]) {      // (held: no new notes in the tune)
        var s2 = e.mem[best_free];
        s2.on = 1; s2.owner = i; s2.gen = b.gen;
        s2.note = C.quantize_x(C.y_to_x(b.y), weights(e), thresh(e), b.last);
        s2.vel = clamp(50 + b.mass * 5, 20, 120);
        b.home = best_free;
      }
    }
  }

  var MUT_STEPS = [0, 1, -1, 1, -1, 2, -2, 7, -7];   // scale steps; 7 = octave in a 7-note scale (approx)
  var SLOT_OFFS = [1, -1, 2, -2, 3, -3];

  function grow(e) {
    var g = e.p[P_GROW];
    if (g === 0) return;
    var p = mul_q15(g, 19661);
    if (e.state === ST_FLOCK) p >>= 1; else if (e.state !== ST_MOTIF) return;
    var r = e.rng_grow;
    if (!C.rng_chance(r, p)) return;
    var ci = free_bird(e); if (ci < 0) return;
    var max_gen = 1 + ((g * 3 + 16383) >> 15), L = steps(e);
    var start = C.rng_below(r, MAX_BIRDS), pi = -1;
    for (var n = 0; n < MAX_BIRDS; n++) {
      var c = (start + n) % MAX_BIRDS, pb = e.birds[c];
      if (pb.alive && pb.home >= 0 && e.mem[pb.home].on && pb.gen < max_gen) { pi = c; break; }
    }
    if (pi < 0) return;
    var parent = e.birds[pi], ps = e.mem[parent.home];
    var o0 = C.rng_below(r, SLOT_OFFS.length), target = -1;
    for (var m = 0; m < SLOT_OFFS.length; m++) {
      var t = (parent.home + SLOT_OFFS[(o0 + m) % SLOT_OFFS.length] + L) % L;
      if (!e.mem[t].on) { target = t; break; }
    }
    if (target < 0) return;
    var mut = MUT_STEPS[C.rng_below(r, MUT_STEPS.length)], note;
    if (mut === 7 || mut === -7) note = clamp(ps.note + (mut > 0 ? 12 : -12), 0, C.NOTE_SPAN - 1);
    else note = C.scale_step(ps.note, mut, weights(e), thresh(e));
    var ch = e.birds[ci];
    ch.alive = 1; ch.core = 0; ch.gen = parent.gen + 1; ch.mass = Math.max(1, parent.mass - 2);
    ch.th = parent.th; ch.y = parent.y; ch.vth = parent.vth; ch.vy = parent.vy;
    ch.wth = 0; ch.wy = 0; ch.tth = 0; ch.ty = 0; ch.wtimer = 0; ch.last = -1; ch.refr = 0;
    ch.life = 2 + C.rng_below(r, 3 + mul_shr(g, 6, 15));
    ch.home = target;
    var s = e.mem[target];
    s.on = 1; s.note = note; s.vel = Math.max(20, ps.vel - 14); s.owner = ci; s.gen = ch.gen;
  }

  function on_bar(e) {
    e.bar++;
    switch (e.state) {
      case ST_WANDER:
        if (e.focus > F_FLOCK_ON) set_state(e, ST_FLOCK);
        break;
      case ST_FLOCK:
        if (e.focus < F_FLOCK_OFF) set_state(e, ST_WANDER);
        else if (cohesion_ok(e)) { if (++e.lock_bars >= 2 && e.focus > F_LOCK) set_state(e, ST_MOTIF); }
        else e.lock_bars = 0;
        break;
      case ST_MOTIF:
        if (e.focus < F_UNLOCK) set_state(e, ST_FLOCK);
        else if (!e.p[P_HOLD] && C.rng_chance(e.rng_flock, mul_q15(e.p[P_SLIP], e.p[P_SLIP]) >> 1)) scatter(e);
        break;
      case ST_SCATTER:
        if (--e.scatter_bars <= 0) set_state(e, ST_WANDER);
        break;
    }
    for (var i = 0; i < MAX_BIRDS; i++) {             // hatchlings fly away when their life runs out
      var b = e.birds[i];
      if (b.alive && !b.core && --b.life <= 0) kill_bird(e, i);
    }
    var cores = 0, top = -1;
    for (var j = 0; j < MAX_BIRDS; j++) if (e.birds[j].alive && e.birds[j].core) { cores++; top = j; }
    if (cores < e.p[P_BIRDS]) spawn_core(e);           // one bird joins or leaves per bar
    else if (cores > e.p[P_BIRDS]) kill_bird(e, top);
    if (e.state === ST_FLOCK || e.state === ST_MOTIF) adopt_homes(e);
    grow(e);
  }

  /* ---- the 1 kHz tick ---- */
  function murmur_tick(e) {
    var i, j, b;
    e.focus_acc += ((e.p[P_SETTLE] << 12) - e.focus_acc) >> FOCUS_SHIFT;
    e.focus = e.focus_acc >> 12;
    var f = e.focus, unf = Q15 - f;
    var k = mul_shr(K_SPRING_MAX, mul_q15(f, f), 15);
    var damp = DAMP_MIN + mul_shr(DAMP_MAX - DAMP_MIN, f, 15);
    var wamp = mul_q15(e.p[P_WIND], unf);
    if (e.state === ST_SCATTER) { wamp = Math.min(Q15, wamp * 3 + 8192); k = 0; }
    var alt_y = e.p[P_ALTITUDE] << 9;
    var sum_y = 0, n = 0;
    for (i = 0; i < MAX_BIRDS; i++) { e.acc_th[i] = 0; if (e.birds[i].alive) { sum_y += e.birds[i].y >> 4; n++; } }
    var mean_y = n ? idiv(sum_y, n) << 4 : alt_y;
    /* separation in time: birds bunched on the same moment push apart */
    for (i = 0; i < MAX_BIRDS; i++) {
      if (!e.birds[i].alive) continue;
      for (j = i + 1; j < MAX_BIRDS; j++) {
        if (!e.birds[j].alive) continue;
        var d = C.wrap_diff(e.birds[j].th, e.birds[i].th), ad = iabs(d);
        if (ad < SEP_TH) {
          var push = mul_q15((SEP_TH - ad) >> SEP_SHIFT, unf);
          if (d >= 0) { e.acc_th[i] -= push; e.acc_th[j] += push; } else { e.acc_th[i] += push; e.acc_th[j] -= push; }
        }
      }
    }
    var phase_prev = e.phase;
    if (e.chirp_cool > 0) e.chirp_cool--;
    var rel_prev = [];
    for (i = 0; i < MAX_BIRDS; i++) {
      b = e.birds[i];
      rel_prev.push((b.th - phase_prev) & POS_MASK);
      if (!b.alive) continue;
      if (b.refr > 0) b.refr--;
      if (--b.wtimer <= 0) {                           // Wogglebug-style smooth random wind
        b.wtimer = WIND_HOLD;
        b.tth = C.rng_bipolar(e.rng_wind, WIND_MAX);
        b.ty = C.rng_bipolar(e.rng_wind, WIND_MAX);
      }
      b.wth += (b.tth - b.wth) >> 5;
      b.wy += (b.ty - b.wy) >> 5;
      var ath = (mul_q15(b.wth, wamp) >> 1) + e.acc_th[i];
      var ay = mul_q15(b.wy, wamp) + mul_shr(alt_y - b.y, K_ALT, 16) + mul_shr(mean_y - b.y, K_COH, 16);
      if (b.home >= 0 && e.mem[b.home].on && k > 0) {
        ath += mul_shr(C.wrap_diff(slot_th(e, b.home), b.th), k, 16);
        ay += mul_shr(C.note_to_y(e.mem[b.home].note) - b.y, k, 16);
      }
      var msc = b.mass + 4;
      b.vth = clamp(b.vth + idiv(ath * 8, msc), -V_MAX, V_MAX);
      b.vy = clamp(b.vy + idiv(ay * 8, msc), -V_MAX, V_MAX);
      b.vth -= mul_shr(b.vth, damp, 16);
      b.vy -= mul_shr(b.vy, damp, 16);
      b.th = (b.th + ((b.vth + 128) >> VEL_SHIFT)) & POS_MASK;
      b.y += (b.vy + 128) >> VEL_SHIFT;
      if (b.y < 0 || b.y > POS_ONE - 1) {              // Tombola: wall bounce, harder hit = louder chirp
        var impact = iabs(b.vy);
        b.y = b.y < 0 ? -b.y : 2 * (POS_ONE - 1) - b.y;
        b.vy = -mul_shr(b.vy, RESTITUTION, 16);
        if (impact > CHIRP_V) chirp(e, i, impact);
      }
    }
    /* the beam: one revolution per bar; on an external clock, from pulse to pulse at the pace measured (never past
     * the next pulse) */
    var wrapped;
    if (e.p[P_CLOCK]) {
      if (e.clk_k >= 0) {
        var tpp = Math.max(1, (e.clk_tpp4 + 8) >> 4);
        var off = e.clk_dt >= tpp ? CLK_STEP - 1 : idiv(e.clk_dt * CLK_STEP, tpp);
        e.phase = e.clk_k * CLK_STEP + off;
        if (e.clk_dt < 30000) e.clk_dt++;
        if (e.clk_acc < 30000) e.clk_acc++;
      }
      wrapped = e.clk_wrap === 1;
      e.clk_wrap = 0;
    } else {
      var inc = Math.floor((e.p[P_SPIN] * POS_ONE) / 240000);   // C: (int32_t)(((int64_t)bpm << 24) / 240000)
      wrapped = (e.phase + inc) >= POS_ONE;
      e.phase = (e.phase + inc) & POS_MASK;
    }
    for (i = 0; i < MAX_BIRDS; i++) {
      b = e.birds[i];
      if (!b.alive) continue;
      var rel_now = (b.th - e.phase) & POS_MASK;
      if (rel_prev[i] < Q1 && rel_now > Q3) sing(e, i);
    }
    if (wrapped) on_bar(e);
    e.tick++;
  }

  function murmur_scatter_now(e) { scatter(e); }   // the Scatter! button

  /* one external clock pulse (MIDI clock: 24 a quarter note) while P_CLOCK is on: it measures the pace and moves the
   * beam to the pulse's place in the bar; the 96th ends the bar */
  function murmur_clock_pulse(e) {
    if (!e.p[P_CLOCK]) return;
    if (e.clk_k >= 0 && ++e.clk_n >= 24) {        // a quarter note: its ticks / 24, halfway to it
      e.clk_tpp4 = clamp(e.clk_tpp4 + ((idiv(e.clk_acc << 4, 24) - e.clk_tpp4) >> 1), CLK_TPP4_MIN, CLK_TPP4_MAX);
      e.clk_n = 0; e.clk_acc = 0;
    }
    if (e.clk_k < 0) e.clk_k = 0;
    else if (++e.clk_k >= CLK_PPB) { e.clk_k = 0; e.clk_wrap = 1; }
    e.clk_dt = 0;
  }

  M.engine = {
    TICK_HZ: TICK_HZ, MAX_BIRDS: MAX_BIRDS, MAX_SLOTS: MAX_SLOTS, STATE_NAMES: STATE_NAMES,
    ST_WANDER: ST_WANDER, ST_FLOCK: ST_FLOCK, ST_MOTIF: ST_MOTIF, ST_SCATTER: ST_SCATTER,
    EV_SING: EV_SING, EV_CHIRP: EV_CHIRP,
    P_SETTLE: P_SETTLE, P_SLIP: P_SLIP, P_GROW: P_GROW, P_BIRDS: P_BIRDS, P_WIND: P_WIND,
    P_ALTITUDE: P_ALTITUDE, P_HARMONY: P_HARMONY, P_SPIN: P_SPIN, P_SCALE: P_SCALE,
    P_ROOT: P_ROOT, P_STEPS: P_STEPS, P_MASK: P_MASK, P_HOLD: P_HOLD, P_COUNT: P_COUNT,
    murmur_init: murmur_init, murmur_set_param: murmur_set_param, murmur_tick: murmur_tick,
    murmur_scatter_now: murmur_scatter_now, murmur_clock_pulse: murmur_clock_pulse, P_CLOCK: P_CLOCK,
    slot_th: slot_th, ticks_per_bar: ticks_per_bar
  };
})(typeof window !== 'undefined' ? window : globalThis);
