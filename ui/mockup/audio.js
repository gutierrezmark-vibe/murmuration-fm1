/* Murmuration sound: everything is Web Audio, made in code (no samples, no libraries, no network).
 *
 *   Voice   : the FM tone of the birds. Brightness (= modulation index), algorithm, ratio, attack, release,
 *             detune, presets Glass / Choir / Bell, and Mood link (ties brightness and envelope to the flock state).
 *   Layers  : Flock (the birds' notes), Ground (bass or drone on the motif's home note), Wingbeats (soft
 *             percussion from wall chirps that firms into a pattern in Motif). Mute + level each.
 *   Effects : Sky (plate-like reverb), Echo (tempo-synced), Shimmer (octave-up reverb tail), Gust (feedback
 *             burst when the flock scatters).
 * Voices are capped: 9 flock + 1 drone (or 2 bass) + a few very short wingbeats, about 12 at once.
 * Needs engine.js (window.M). Nothing makes sound until MA.start() runs from a click (browser rule).
 */
(function (root) {
  'use strict';
  var M = root.M;
  var A = root.MA = { ctx: null, on: false, muted: false };
  function mtof(n) { return 440 * Math.pow(2, (n - 69) / 12); }
  function clamp(x, a, b) { return x < a ? a : x > b ? b : x; }

  /* ---------------- settings (0..100 like the FM-1 pages unless noted) ---------------- */
  A.VOICE_PRESETS = {
    glass: { name: 'Glass', algo: 'classic', ratio: 3, bright: 42, attack: 6, release: 52, detune: 8, about: 'clear, glassy bell-pad' },
    choir: { name: 'Choir', algo: 'twin', ratio: 1, bright: 26, attack: 46, release: 68, detune: 30, about: 'soft, breathy and wide' },
    bell: { name: 'Bell', algo: 'stack', ratio: 3.5, bright: 70, attack: 0, release: 64, detune: 3, about: 'bright, ringing metal' }
  };
  A.ALGOS = [
    { key: 'classic', name: 'Classic', about: 'one modulator into one carrier' },
    { key: 'stack', name: 'Stack', about: 'two modulators in a chain: richer, more metallic' },
    { key: 'twin', name: 'Twin', about: 'a second carrier an octave up: wider, choir-like' }
  ];
  A.RATIOS = [0.5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 5, 6, 7];
  A.voice = { preset: 'glass', algo: 'classic', ratio: 3, bright: 42, attack: 6, release: 52, detune: 8, mood: 60 };
  A.layers = { flock: { on: true, level: 80 }, ground: { on: true, level: 50, style: 'drone' }, wing: { on: true, level: 55 } };
  A.DIVS = [{ key: 'q', name: '1/4', beats: 1 }, { key: 'd8', name: '1/8 dotted', beats: 0.75 }, { key: 'e', name: '1/8', beats: 0.5 }, { key: 'qt', name: '1/4 triplet', beats: 2 / 3 }];
  A.fx = { sky: { mix: 42, size: 55 }, echo: { mix: 24, fb: 35, div: 'd8' }, shimmer: { mix: 20, fb: 42 }, gust: { amt: 60 } };
  A.volume = 0.7;
  A.MAX_FLOCK = 9; A.MAX_GROUND = 2; A.MAX_WING = 3;

  /* friendly value words for the pages */
  A.attackSec = function (v) { return 0.002 + Math.pow(v / 100, 2) * 1.2; };
  A.releaseSec = function (v) { return 0.08 + Math.pow(v / 100, 2) * 4; };
  A.indexOf = function (v) { return 0.15 + 7 * Math.pow(v / 100, 1.6); };
  A.detuneCents = function (v) { return v * 0.3; };

  /* Mood link: per flock state (Wander, Flock, Motif, Scatter) how the tone leans */
  var MOOD_IDX = [0.55, 0.85, 1.2, 1.8], MOOD_ATK = [1.8, 1.2, 0.6, 0.35], MOOD_REL = [1.5, 1.1, 1.0, 0.5];
  function moodF(arr, st) { return 1 + (arr[st] - 1) * (A.voice.mood / 100); }

  /* ---------------- noise and impulse responses, made once in code ---------------- */
  function seeded(seed) { var s = seed | 0; return function () { s = (Math.imul(s, 1103515245) + 12345) | 0; return ((s >>> 8) / 8388608) - 1; }; }
  function makeNoise(ctx) {
    var len = ctx.sampleRate | 0, buf = ctx.createBuffer(1, len, ctx.sampleRate), d = buf.getChannelData(0), r = seeded(777);
    for (var i = 0; i < len; i++) d[i] = r();
    return buf;
  }
  /* plate-like: dense from the first millisecond, smooth exponential decay, highs die faster than lows */
  function makePlate(ctx, seconds, bright, seed) {
    var sr = ctx.sampleRate, len = Math.floor(sr * seconds), buf = ctx.createBuffer(2, len, sr);
    for (var ch = 0; ch < 2; ch++) {
      var d = buf.getChannelData(ch), r = seeded(seed + ch * 101), y = 0;
      for (var i = 0; i < len; i++) {
        var t = i / sr, env = Math.exp(-6.9 * t / seconds);
        var a = bright * (1 - 0.75 * t / seconds) + 0.05;          // one-pole low-pass that closes over time
        y += a * (r() - y);
        d[i] = y * env * (i < 64 ? i / 64 : 1);
      }
    }
    return buf;
  }

  /* ---------------- the graph ---------------- */
  var G = A.g = {};
  var noise = null;
  A.init = function (ctx) {
    A.ctx = ctx;
    noise = makeNoise(ctx);
    G.master = gain(A.volume);
    G.comp = ctx.createDynamicsCompressor();
    G.comp.threshold.value = -16; G.comp.ratio.value = 3; G.comp.attack.value = 0.01; G.comp.release.value = 0.25;
    G.master.connect(G.comp); G.comp.connect(ctx.destination);
    G.mix = gain(1); G.mix.connect(G.master);                     // the dry sound
    G.flock = gain(0); G.ground = gain(0); G.wing = gain(0);
    G.flock.connect(G.mix); G.ground.connect(G.mix); G.wing.connect(G.mix);

    /* Sky: plate reverb on everything */
    G.skySend = gain(0); G.skyPre = ctx.createDelay(0.1); G.skyPre.delayTime.value = 0.012;
    G.sky = ctx.createConvolver(); G.skyRet = gain(0.9);
    G.mix.connect(G.skySend); G.skySend.connect(G.skyPre); G.skyPre.connect(G.sky); G.sky.connect(G.skyRet); G.skyRet.connect(G.master);

    /* Echo: tempo-synced, darker with every repeat, a touch of tape wobble */
    G.echoSend = gain(0); G.echo = ctx.createDelay(4.0); G.echoFb = gain(0);
    G.echoLP = filter('lowpass', 3200, 0.5); G.echoHP = filter('highpass', 140, 0.5); G.echoRet = gain(0.8);
    G.flock.connect(G.echoSend); G.wing.connect(G.echoSend);
    G.echoSend.connect(G.echo); G.echo.connect(G.echoLP); G.echoLP.connect(G.echoHP);
    G.echoHP.connect(G.echoFb); G.echoFb.connect(G.echo);
    G.echoHP.connect(G.echoRet); G.echoRet.connect(G.master); G.echoRet.connect(G.skySend);
    var wob = ctx.createOscillator(), wobG = gain(0.0012); wob.frequency.value = 0.33;
    wob.connect(wobG); wobG.connect(G.echo.delayTime); wob.start();

    /* Shimmer: the flock goes through an octave-up pitch shifter into a long bright reverb, and the reverb
     * feeds back into the shifter, so the tail keeps climbing in octaves. */
    G.shimSend = gain(0); G.shimIn = gain(1); G.shimOut = gain(1);
    G.shimVerb = ctx.createConvolver(); G.shimRet = gain(0.7); G.shimFb = gain(0);
    G.shimHP = filter('highpass', 380, 0.6); G.shimLP = filter('lowpass', 7000, 0.6);
    G.flock.connect(G.shimSend); G.shimSend.connect(G.shimIn);
    octaveUp(G.shimIn, G.shimOut);
    G.shimOut.connect(G.shimVerb); G.shimVerb.connect(G.shimRet); G.shimRet.connect(G.master);
    G.shimVerb.connect(G.shimFb); G.shimFb.connect(G.shimHP); G.shimHP.connect(G.shimLP); G.shimLP.connect(G.shimIn);

    /* Ground drone: always running, its level follows the flock state */
    G.drone = gain(0); G.droneLP = filter('lowpass', 700, 0.7);
    G.d1 = ctx.createOscillator(); G.d2 = ctx.createOscillator(); G.dm = ctx.createOscillator(); G.dmG = gain(0);
    G.d2.type = 'triangle'; G.d2G = gain(0.22);
    var f = mtof(M.ground.midi);
    G.d1.frequency.value = f; G.d2.frequency.value = f * 2; G.d2.detune.value = 5; G.dm.frequency.value = f;
    G.dmG.gain.value = f * 0.6;
    G.dm.connect(G.dmG); G.dmG.connect(G.d1.frequency);
    G.d1.connect(G.droneLP); G.d2.connect(G.d2G); G.d2G.connect(G.droneLP);
    G.droneLP.connect(G.drone); G.drone.connect(G.ground);
    var lfo = ctx.createOscillator(), lfoG = gain(260); lfo.frequency.value = 0.07;
    lfo.connect(lfoG); lfoG.connect(G.droneLP.frequency);
    G.d1.start(); G.d2.start(); G.dm.start(); lfo.start();

    makeSky(); makeShimmerVerb();
    applyAll();
  };
  function gain(v) { var g = A.ctx.createGain(); g.gain.value = v; return g; }
  function filter(type, f, q) { var b = A.ctx.createBiquadFilter(); b.type = type; b.frequency.value = f; b.Q.value = q; return b; }
  function ramp(param, v, tau, at) { var t = at === undefined ? A.ctx.currentTime : Math.max(at, A.ctx.currentTime); param.setTargetAtTime(v, t, tau || 0.05); }

  /* octave-up pitch shifter from two delay lines whose delay shrinks at 1 s per second (that doubles the
   * pitch), each faded in and out by a cosine window so the jumps back are silent. */
  function octaveUp(input, output) {
    var ctx = A.ctx, T = 0.06, start = ctx.currentTime + 0.05;
    var cos = ctx.createPeriodicWave(new Float32Array([0, 1]), new Float32Array([0, 0]));
    for (var k = 0; k < 2; k++) {
      var d = ctx.createDelay(0.2); d.delayTime.value = T / 2 * 1.12 + 0.002;
      var saw = ctx.createOscillator(); saw.type = 'sawtooth'; saw.frequency.value = 1 / T;
      var sg = gain(-T / 2); saw.connect(sg); sg.connect(d.delayTime);
      var win = gain(0.5), w = ctx.createOscillator(); w.setPeriodicWave(cos); w.frequency.value = 1 / T;
      var wg = gain(0.5); w.connect(wg); wg.connect(win.gain);
      input.connect(d); d.connect(win); win.connect(output);
      saw.start(start + k * T / 2); w.start(start + k * T / 2);
    }
  }
  var skyTimer = null;
  function makeSky() { if (G.sky) G.sky.buffer = makePlate(A.ctx, 1.2 + A.fx.sky.size / 100 * 4.3, 0.55 + A.fx.sky.size / 400, 4242); }
  function makeShimmerVerb() { G.shimVerb.buffer = makePlate(A.ctx, 4.5, 0.8, 9191); }

  /* push every setting into the graph */
  function applyAll() {
    A.setLayer(); A.setFx(); A.setVolume(A.volume); A.setTempo(); droneLevel(M.e ? M.e.state : 0);
  }
  A.setLayer = function () {
    if (!A.ctx) return;
    var L = A.layers;
    ramp(G.flock.gain, L.flock.on ? Math.pow(L.flock.level / 100, 1.5) * 1.3 : 0, 0.04);
    ramp(G.ground.gain, L.ground.on ? Math.pow(L.ground.level / 100, 1.5) * 1.3 : 0, 0.04);
    ramp(G.wing.gain, L.wing.on ? Math.pow(L.wing.level / 100, 1.5) * 1.4 : 0, 0.04);
    droneLevel(M.e ? M.e.state : 0);
  };
  A.setFx = function (sec, key) {
    if (!A.ctx) return;
    var F = A.fx;
    ramp(G.skySend.gain, Math.pow(F.sky.mix / 100, 1.3) * 0.9, 0.08);
    ramp(G.mix.gain, 1 - 0.3 * F.sky.mix / 100, 0.08);
    ramp(G.echoSend.gain, Math.pow(F.echo.mix / 100, 1.2) * 0.85, 0.08);
    ramp(G.echoFb.gain, echoFb(), 0.08);
    ramp(G.shimSend.gain, Math.pow(F.shimmer.mix / 100, 1.2) * 0.8, 0.08);
    ramp(G.shimFb.gain, shimFb(), 0.08);
    if (sec === 'sky' && key === 'size') { clearTimeout(skyTimer); skyTimer = setTimeout(makeSky, 250); }
    if (sec === 'echo') A.setTempo();
  };
  function echoFb() { return A.fx.echo.fb / 100 * 0.78; }
  function shimFb() { return A.fx.shimmer.fb / 100 * 0.55; }
  A.echoSeconds = function () {
    var d = A.DIVS.filter(function (x) { return x.key === A.fx.echo.div; })[0] || A.DIVS[1];
    return Math.min(3.9, d.beats * 60 / M.v.spin);
  };
  A.setTempo = function () { if (A.ctx) ramp(G.echo.delayTime, A.echoSeconds(), 0.15); };
  A.setVolume = function (v) { A.volume = v; if (A.ctx) ramp(G.master.gain, A.muted ? 0 : v, 0.05); };
  A.setMuted = function (m) { A.muted = !!m; A.setVolume(A.volume); };

  /* ---------------- voices ---------------- */
  var active = { flock: [], ground: [], wing: [] };
  function prune(list, now) { var k = 0; for (var i = 0; i < list.length; i++) if (list[i].end > now) list[k++] = list[i]; list.length = k; }
  A.activeCount = function (now) {
    now = now === undefined ? A.ctx.currentTime : now;
    var n = 0;
    for (var key in active) for (var i = 0; i < active[key].length; i++) { var v = active[key][i]; if (v.start <= now && v.end > now) n++; }
    return n + (A.layers.ground.style === 'drone' && A.layers.ground.on ? 1 : 0);
  };
  function steal(list, t) {
    var old = list.shift();
    try { old.amp.gain.cancelScheduledValues(t); old.amp.gain.setTargetAtTime(0, t, 0.012); } catch (err) { /* already gone */ }
    old.end = Math.min(old.end, t + 0.08);
    old.oscs.forEach(function (o) { try { o.stop(t + 0.08); } catch (err) { /* older Safari: stop only once */ } });
  }

  /* one FM note. o: {f, t, gate, atk, rel, index, level, pan, algo, ratio, detune, bus, list, max} */
  function fmNote(o) {
    var ctx = A.ctx, now = ctx.currentTime, t = Math.max(o.t, now);
    prune(o.list, now);
    while (o.list.length >= o.max) steal(o.list, t);
    var amp = gain(0), out = amp, oscs = [];
    if (ctx.createStereoPanner) { var p = ctx.createStereoPanner(); p.pan.value = clamp(o.pan || 0, -1, 1); amp.connect(p); out = p; }
    out.connect(o.bus);
    var f = o.f, mf = f * o.ratio;
    var mod = osc(mf), modG = gain(0); mod.connect(modG); oscs.push(mod);
    var peak = o.index * mf, end = t + o.atk + o.gate + o.rel * 1.3 + 0.05;
    modG.gain.setValueAtTime(0, t);
    modG.gain.linearRampToValueAtTime(peak, t + o.atk + 0.001);
    modG.gain.setTargetAtTime(peak * 0.35, t + o.atk + 0.001, 0.18 + o.rel * 0.15);
    var cars = [], c1 = osc(f); cars.push(c1);
    if (o.algo === 'twin') { var c2 = osc(f * 2); c2.detune.value = o.detune; cars.push(c2); }
    else if (o.detune > 0.5) { var c3 = osc(f); c1.detune.value = o.detune / 2; c3.detune.value = -o.detune / 2; cars.push(c3); }
    if (o.algo === 'stack') {
      var m2 = osc(f), m2G = gain(0); oscs.push(m2);
      m2G.gain.setValueAtTime(o.index * 0.5 * f, t);
      m2G.gain.setTargetAtTime(o.index * 0.1 * f, t + 0.002, 0.25);
      m2.connect(m2G); m2G.connect(mod.frequency);
    }
    var share = cars.length > 1 ? (o.algo === 'twin' ? [0.8, 0.35] : [0.6, 0.6]) : [1];
    cars.forEach(function (c, i) { modG.connect(c.frequency); var g = gain(share[i]); c.connect(g); g.connect(amp); oscs.push(c); });
    amp.gain.setValueAtTime(0, t);
    amp.gain.linearRampToValueAtTime(o.level, t + o.atk + 0.001);
    amp.gain.setTargetAtTime(o.level * 0.6, t + o.atk + 0.001, Math.max(0.05, o.gate * 0.6));
    amp.gain.setTargetAtTime(0, t + o.atk + o.gate, Math.max(0.01, o.rel / 4));
    oscs.forEach(function (x) { x.start(t); x.stop(end); });
    oscs[oscs.length - 1].onended = function () { try { out.disconnect(); } catch (err) { /* fine */ } };
    var v = { start: t, end: end, amp: amp, oscs: oscs };
    o.list.push(v);
    return v;
  }
  function osc(f) { var o = A.ctx.createOscillator(); o.frequency.value = f; return o; }

  /* a bird sings */
  A.flockNote = function (ev) {
    if (!A.on) return;
    var V = A.voice, st = ev.state, vel = ev.vel / 127;
    var bright = A.indexOf(V.bright) * moodF(MOOD_IDX, st) * (0.55 + 0.45 * vel) * (ev.gen > 0 ? 0.7 : 1);
    bright *= 1 + (ev.focus - 0.5) * 0.3 * (V.mood / 100);
    fmNote({ f: mtof(ev.midi), t: ev.when, gate: clamp(ev.dur, 0.05, 2.5),
      atk: A.attackSec(V.attack) * moodF(MOOD_ATK, st) + (ev.mass - 1) * 0.006,
      rel: A.releaseSec(V.release) * moodF(MOOD_REL, st), index: bright,
      level: 0.16 * (0.3 + 0.7 * vel) * (ev.gen > 0 ? 0.75 : 1), pan: (ev.x * 2 - 1) * 0.75,
      algo: V.algo, ratio: V.ratio, detune: A.detuneCents(V.detune), bus: G.flock, list: active.flock, max: A.MAX_FLOCK });
  };
  /* a key on the panel or the computer keyboard */
  A.playKey = function (midi) {
    if (!A.on) return;
    A.flockNote({ midi: midi, when: A.ctx.currentTime + 0.005, vel: 100, dur: 0.45, state: M.e ? M.e.state : 0, gen: 0, mass: 3, focus: 0.5, x: 0.5 });
  };

  /* Ground */
  var STATE_DRONE = [0.4, 0.6, 1.0, 0.18];
  function droneLevel(st, at) {
    if (!A.ctx) return;
    var on = A.layers.ground.style === 'drone' && M.running;
    ramp(G.drone.gain, on ? 0.13 * STATE_DRONE[st] : 0, st === 2 ? 1.2 : 0.6, at);
  }
  function groundNote(ev) {
    if (!A.on || !A.ctx) return;
    var f = mtof(ev.midi), t = ev.when;
    ramp(G.d1.frequency, f, 0.35, t); ramp(G.d2.frequency, f * 2, 0.35, t); ramp(G.dm.frequency, f, 0.35, t); ramp(G.dmG.gain, f * 0.6, 0.35, t);
  }
  function bassHit(when, accent) {
    var st = M.e.state, lv = [0.55, 0.75, 1, 0.3][st];
    fmNote({ f: mtof(M.ground.midi), t: when, gate: 60 / M.v.spin * 0.8, atk: 0.006, rel: 0.45, index: 1.4 + (accent ? 0.6 : 0),
      level: 0.2 * lv * (accent ? 1 : 0.7), pan: 0, algo: 'classic', ratio: 1, detune: 0, bus: G.ground, list: active.ground, max: A.MAX_GROUND });
  }

  /* Wingbeats: a soft brush of filtered noise, with a gentle low thump on the strong beats in Motif */
  function wingHit(when, vel, accent, tone, pan) {
    var ctx = A.ctx, now = ctx.currentTime, t = Math.max(when, now);
    prune(active.wing, now);
    if (active.wing.length >= A.MAX_WING) return;
    var src = ctx.createBufferSource(); src.buffer = noise;
    var bp = filter('bandpass', tone, 1.3), g = gain(0), out = g;
    if (ctx.createStereoPanner) { var p = ctx.createStereoPanner(); p.pan.value = clamp(pan, -1, 1); g.connect(p); out = p; }
    src.connect(bp); bp.connect(g); out.connect(G.wing);
    var lvl = 0.22 * vel, dec = accent ? 0.05 : 0.03;
    g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(lvl, t + 0.003); g.gain.setTargetAtTime(0, t + 0.004, dec);
    src.start(t, (tone * 7.31) % 0.7); src.stop(t + 0.3);
    var end = t + 0.3;
    if (accent && M.wing.firm > 0.5) {
      var th = osc(110), tg = gain(0);
      th.frequency.setValueAtTime(110, t); th.frequency.exponentialRampToValueAtTime(48, t + 0.1);
      tg.gain.setValueAtTime(0, t); tg.gain.linearRampToValueAtTime(0.14 * vel, t + 0.004); tg.gain.setTargetAtTime(0, t + 0.01, 0.04);
      th.connect(tg); tg.connect(G.wing); th.start(t); th.stop(t + 0.3);
    }
    src.onended = function () { try { out.disconnect(); } catch (err) { /* fine */ } };
    active.wing.push({ start: t, end: end, amp: g, oscs: [src] });
  }

  /* Gust: when the flock scatters, the echo feeds back hard for about a bar and a whoosh sweeps across */
  A.gust = function (when) {
    var amt = A.fx.gust.amt / 100;
    if (!A.on || amt <= 0) return;
    var ctx = A.ctx, t = Math.max(when, ctx.currentTime), bar = 240 / M.v.spin, base = echoFb(), sb = shimFb();
    var fb = G.echoFb.gain, sf = G.shimFb.gain, es = G.echoSend.gain;
    var esBase = Math.pow(A.fx.echo.mix / 100, 1.2) * 0.85;
    [[fb, base, base + (0.92 - base) * amt], [sf, sb, Math.min(0.72, sb + 0.3 * amt)], [es, esBase, esBase + 0.5 * amt]].forEach(function (x) {
      x[0].cancelScheduledValues(t); x[0].setValueAtTime(x[1], t);
      x[0].linearRampToValueAtTime(x[2], t + 0.12); x[0].setTargetAtTime(x[1], t + Math.min(2.5, bar * 0.8), 0.5);
    });
    var src = ctx.createBufferSource(); src.buffer = noise; src.loop = true;
    var bp = filter('bandpass', 300, 0.9), g = gain(0), out = g;
    bp.frequency.setValueAtTime(300, t); bp.frequency.exponentialRampToValueAtTime(2600, t + 0.45); bp.frequency.exponentialRampToValueAtTime(500, t + 1.5);
    if (ctx.createStereoPanner) { var p = ctx.createStereoPanner(); p.pan.setValueAtTime(-0.8, t); p.pan.linearRampToValueAtTime(0.8, t + 1.5); g.connect(p); out = p; }
    g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(0.16 * amt, t + 0.25); g.gain.setTargetAtTime(0, t + 0.5, 0.3);
    src.connect(bp); bp.connect(g); out.connect(G.master); out.connect(G.skySend);
    src.start(t); src.stop(t + 2);
    src.onended = function () { try { out.disconnect(); } catch (err) { /* fine */ } };
  };

  /* ---------------- engine events -> sound ---------------- */
  M.on('note', function (ev) {
    if (!A.on) return;
    if (ev.type === 'sing') A.flockNote(ev);
    else wingHit(ev.when, Math.min(1, ev.vel / 60), false, 1600 + (ev.midi % 24) * 140, ev.x * 1.6 - 0.8);
  });
  M.on('step', function (ev) {
    if (!A.on) return;
    if (ev.beat) wingHit(ev.when + ev.beat.jitter, ev.beat.vel, ev.beat.accent, ev.beat.accent ? 1300 : 2400 + (ev.step % 4) * 500, (ev.step / 16) * 1.4 - 0.7);
    if (A.layers.ground.style === 'bass' && A.layers.ground.on) {
      var st = M.e.state;
      if (ev.step === 0 && st !== 3) bassHit(ev.when, true);
      else if (st === 2 && (ev.step === 8 || ev.step === 14)) bassHit(ev.when, false);
    }
  });
  M.on('ground', groundNote);
  M.on('state', function (ev) {
    if (!A.on) return;
    droneLevel(ev.state, ev.when);
    if (ev.state === 3) A.gust(ev.when);
  });
  M.on('running', function () { if (A.on) droneLevel(M.e.state); });
  M.on('param', function (k) { if (k === 'spin') A.setTempo(); });
  M.on('reinit', function () { if (A.on) { groundNote({ midi: M.ground.midi, when: A.ctx.currentTime }); droneLevel(M.e.state); } });

  /* ---------------- start (from a click) ---------------- */
  A.start = function () {
    if (A.ctx) { A.on = true; return Promise.resolve(A.ctx.resume ? A.ctx.resume() : null); }
    var AC = root.AudioContext || root.webkitAudioContext;
    if (!AC) return Promise.reject(new Error('This browser has no Web Audio'));
    var ctx;
    try { ctx = new AC({ latencyHint: 'interactive' }); } catch (err) { ctx = new AC(); }
    A.init(ctx);
    A.on = true;
    M.useClock(function () { return ctx.currentTime; }, function () {
      var l = (ctx.outputLatency || 0) || (ctx.baseLatency || 0);
      return Math.min(0.1, l);
    });
    groundNote({ midi: M.ground.midi, when: ctx.currentTime });
    return Promise.resolve(ctx.resume ? ctx.resume() : null);
  };

  A.setVoice = function (key, v) {
    A.voice[key] = v;
    if (key === 'preset') { var p = A.VOICE_PRESETS[v]; if (p) for (var k in p) if (k !== 'name' && k !== 'about') A.voice[k] = p[k]; }
    else if (key !== 'mood') A.voice.preset = null;
  };
  A.mtof = mtof;
})(typeof window !== 'undefined' ? window : globalThis);
