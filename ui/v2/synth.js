/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 * Copyright (C) 2026 Mark Gutierrez.
 *
 * Murmuration 2, browser version: the synth (plain WebAudio nodes, a classic script; attaches window.Synth).
 * The page names and knobs follow the firmware (Mighty Arp's pages): SOUND, VOICE, ENVELOPE, FILTER,
 * FILTER ENVELOPE, LFO, LFO 2, DELAY, REVERB, CHORUS.
 *
 * A voice: two oscillators (the second detuned), a sub an octave down, a simple 2-op FM tone (a sine modulator on the
 * oscillators' frequency: TONE = how much, STRIKE = a burst at the start, the "bite"), a 24 dB low-pass (two biquads)
 * with its own ADSR and key track, an amp ADSR, velocity to level and brightness, and a pan.
 * SQUARE is made as a saw minus a delayed saw, so the LFO can move its width (real PWM).
 * Then: tremolo (stereo) -> chorus -> ping-pong delay -> reverb (generated impulse; shimmer = octave-up in its
 * feedback) -> soft saturation -> limiter -> volume.
 * Notes are scheduled ahead on the audio clock: note(time, midi, velocity 1..127, length s, pan -1..1).
 */
(function (root) {
  'use strict';
  var MAXV = 8;
  var clamp = function (v, a, b) { return v < a ? a : v > b ? b : v; };
  var mtof = function (m) { return 440 * Math.pow(2, (m - 69) / 12); };

  /* ---- formatting ---- */
  var pct = function (v) { return Math.round(v * 100) + '%'; };
  var secs = function (v) { return v < 1 ? Math.round(v * 1000) + ' ms' : v.toFixed(v < 10 ? 2 : 1) + ' s'; };
  var hz = function (v) { return v < 1000 ? Math.round(v) + ' Hz' : (v / 1000).toFixed(v < 10000 ? 2 : 1) + ' kHz'; };
  var lhz = function (v) { return v.toFixed(v < 1 ? 2 : 1) + ' Hz'; };

  var DIVS = [['1/16', 0.25], ['1/16D', 0.375], ['1/8T', 1 / 3], ['1/8', 0.5], ['1/8D', 0.75], ['1/4T', 2 / 3],
    ['1/4', 1], ['1/4D', 1.5], ['1/2', 2]];

  /* ---- the parameters: key, label, curve, min, max, format, about ----
   * curve: lin | exp (min > 0) | sq (fine control near min) | int | enum (opts) */
  var P = [
    ['tone', 'TONE', 'lin', 0, 1, pct, 'the FM tone: dark .. bright'],
    ['strike', 'STRIKE', 'lin', 0, 1, pct, 'the attack’s bite (an FM burst at the start)'],
    ['detune', 'DETUNE', 'lin', 0, 1, function (v) { return Math.round(v * 30) + ' ct'; }, 'a second oscillator, detuned'],
    ['velocity', 'VELOCITY', 'lin', 0, 1, pct, 'how much a hard hit is louder and brighter'],
    ['wave', 'WAVE', 'enum', ['SAW', 'SQUARE', 'TRI', 'SINE'], null, null, 'the oscillators’ shape'],
    ['ratio', 'FM RATIO', 'enum', [0.5, 1, 2, 3, 4, 5, 7], null, function (v) { return 'x' + v; }, 'the FM modulator’s pitch'],
    ['sub', 'SUB', 'lin', 0, 1, pct, 'a sine an octave down'],
    ['pitch', 'OCTAVE', 'int', -2, 1, function (v) { return (v > 0 ? '+' : '') + v; }, 'the sound’s own octave'],
    ['voices', 'VOICES', 'enum', ['POLY', 'MONO', 'LEGATO'], null, null, 'poly (8 voices), mono, or legato (overlapping notes glide)'],
    ['glide', 'GLIDE', 'sq', 0, 1, function (v) { return v < 0.002 ? 'OFF' : secs(v); }, 'slide between notes (mono and legato)'],
    ['attack', 'ATTACK', 'exp', 0.001, 5, secs, ''],
    ['decay', 'DECAY', 'exp', 0.01, 10, secs, ''],
    ['sustain', 'SUSTAIN', 'lin', 0, 1, pct, ''],
    ['release', 'RELEASE', 'exp', 0.01, 10, secs, ''],
    ['cutoff', 'CUTOFF', 'exp', 30, 18000, hz, 'the low-pass filter (24 dB)'],
    ['reso', 'RESONANCE', 'lin', 0, 1, pct, ''],
    ['envAmt', 'ENV AMOUNT', 'lin', 0, 8, function (v) { return v.toFixed(1) + ' oct'; }, 'how far the filter envelope opens it'],
    ['keyTrack', 'KEY TRACK', 'lin', 0, 1, pct, 'higher notes open the filter more'],
    ['fattack', 'ATTACK', 'exp', 0.001, 5, secs, ''],
    ['fdecay', 'DECAY', 'exp', 0.01, 10, secs, ''],
    ['fsustain', 'SUSTAIN', 'lin', 0, 1, pct, ''],
    ['frelease', 'RELEASE', 'exp', 0.01, 10, secs, ''],
    ['lfoRate', 'RATE', 'exp', 0.05, 20, lhz, ''],
    ['lfoShape', 'SHAPE', 'enum', ['SINE', 'TRI', 'SQUARE', 'S&H', 'DRIFT'], null, null, ''],
    ['vibrato', 'VIBRATO', 'lin', 0, 1, pct, 'pitch wobble'],
    ['tremolo', 'TREMOLO', 'lin', 0, 1, pct, 'stereo level wobble, Rhodes style'],
    ['pwm', 'PWM', 'lin', 0, 1, pct, 'moves the square’s width (SQUARE sounds)'],
    ['lfoFilter', 'FILTER', 'lin', 0, 1, function (v) { return (v * 3).toFixed(1) + ' oct'; }, 'moves the filter (up to 3 octaves)'],
    ['dMix', 'MIX', 'lin', 0, 1, pct, 'ping-pong delay'],
    ['dTime', 'TIME', 'enum', DIVS.map(function (d) { return d[0]; }), null, null, 'in time with the tempo'],
    ['dFb', 'FEEDBACK', 'lin', 0, 0.95, pct, ''],
    ['dWidth', 'WIDTH', 'lin', 0, 1, pct, 'how far left and right the echoes go'],
    ['rMix', 'MIX', 'lin', 0, 1, pct, ''],
    ['rLen', 'LENGTH', 'exp', 0.5, 15, secs, ''],
    ['rDark', 'DARK', 'lin', 0, 1, pct, 'a darker, softer tail'],
    ['rShim', 'SHIMMER', 'lin', 0, 1, pct, 'an octave up in the reverb’s tail'],
    ['cMix', 'MIX', 'lin', 0, 1, pct, ''],
    ['cRate', 'RATE', 'exp', 0.05, 5, lhz, ''],
    ['cDepth', 'DEPTH', 'lin', 0, 1, pct, ''],
    /* not on a page: per-sound settings */
    ['bite', 'BITE TIME', 'exp', 0.01, 0.4, secs, 'how fast the STRIKE burst fades'],
    ['level', 'LEVEL', 'lin', 0.2, 2, pct, 'the sound’s loudness']
  ];
  var PARAMS = {}, ORDER = [];
  P.forEach(function (a) {
    var o = { key: a[0], label: a[1], curve: a[2], about: a[6] || '' };
    if (a[2] === 'enum') { o.opts = a[3]; o.fmt = a[5] || function (v) { return String(v); }; }
    else { o.min = a[3]; o.max = a[4]; o.fmt = a[5]; }
    PARAMS[o.key] = o; ORDER.push(o.key);
  });
  function toNorm(k, v) {
    var o = PARAMS[k];
    if (o.curve === 'enum') { var i = o.opts.indexOf(v); return (i < 0 ? 0 : i) / (o.opts.length - 1); }
    if (o.curve === 'exp') return Math.log(v / o.min) / Math.log(o.max / o.min);
    if (o.curve === 'sq') return Math.sqrt((v - o.min) / (o.max - o.min));
    return (v - o.min) / (o.max - o.min);
  }
  function fromNorm(k, x) {
    var o = PARAMS[k]; x = clamp(x, 0, 1);
    if (o.curve === 'enum') return o.opts[Math.round(x * (o.opts.length - 1))];
    if (o.curve === 'exp') return o.min * Math.pow(o.max / o.min, x);
    if (o.curve === 'sq') return o.min + (o.max - o.min) * x * x;
    if (o.curve === 'int') return Math.round(o.min + (o.max - o.min) * x);
    return o.min + (o.max - o.min) * x;
  }
  function inRange(k, v) {
    var o = PARAMS[k]; if (!o) return false;
    if (o.curve === 'enum') return o.opts.indexOf(v) >= 0;
    if (typeof v !== 'number' || !isFinite(v)) return false;
    if (o.curve === 'int' && v !== Math.round(v)) return false;
    return v >= o.min - 1e-9 && v <= o.max + 1e-9;
  }

  /* the pages, as on the firmware: four knobs each (extras: browser only) */
  var PAGES = [
    { name: 'SOUND', btn: 'SEL', knobs: ['tone', 'strike', 'detune', 'velocity'], extra: ['wave', 'ratio', 'sub', 'pitch'] },
    { name: 'VOICE', btn: 'SEL', knobs: ['voices', 'glide'] },
    { name: 'ENVELOPE', btn: 'ENV', knobs: ['attack', 'decay', 'sustain', 'release'] },
    { name: 'FILTER', btn: 'ENV', knobs: ['cutoff', 'reso', 'envAmt', 'keyTrack'] },
    { name: 'FILTER ENVELOPE', btn: 'ENV', knobs: ['fattack', 'fdecay', 'fsustain', 'frelease'] },
    { name: 'LFO', btn: 'LFO', knobs: ['lfoRate', 'lfoShape', 'vibrato', 'tremolo'] },
    { name: 'LFO 2', btn: 'LFO', knobs: ['pwm', 'lfoFilter'] },
    { name: 'DELAY', btn: 'FX', knobs: ['dMix', 'dTime', 'dFb', 'dWidth'] },
    { name: 'REVERB', btn: 'FX', knobs: ['rMix', 'rLen', 'rDark', 'rShim'] },
    { name: 'CHORUS', btn: 'FX', knobs: ['cMix', 'cRate', 'cDepth'] }
  ];

  /* ---- the sounds ---- */
  var BASE = {
    tone: 0, strike: 0, detune: 0.2, velocity: 0.7, wave: 'SAW', ratio: 1, sub: 0, pitch: 0, voices: 'POLY', glide: 0,
    attack: 0.003, decay: 0.6, sustain: 0.3, release: 0.4, cutoff: 900, reso: 0.15, envAmt: 3, keyTrack: 0.5,
    fattack: 0.001, fdecay: 0.35, fsustain: 0.15, frelease: 0.4, lfoRate: 4.5, lfoShape: 'SINE', vibrato: 0, tremolo: 0,
    pwm: 0, lfoFilter: 0, dMix: 0.22, dTime: '1/8D', dFb: 0.35, dWidth: 0.8, rMix: 0.28, rLen: 3.5, rDark: 0.5, rShim: 0,
    cMix: 0.25, cRate: 0.6, cDepth: 0.4, bite: 0.08, level: 1
  };
  function sound(name, about, o) { var p = {}, k; for (k in BASE) p[k] = BASE[k]; for (k in o) p[k] = o[k]; return { name: name, about: about, p: p }; }
  var PRESETS = [
    sound('WARM PLUCK', 'soft saw pluck, round and woody', {
      detune: 0.25, sub: 0.22, cutoff: 470, reso: 0.18, envAmt: 4.2, keyTrack: 0.55, fdecay: 0.26, fsustain: 0.08, frelease: 0.35,
      attack: 0.002, decay: 0.8, sustain: 0.18, release: 0.5, cMix: 0.3, dMix: 0.2, rMix: 0.3, rLen: 3.2, rDark: 0.55, level: 1.75 }),
    sound('SOFT SAW', 'gentle saw keys, a little vibrato', {
      detune: 0.45, attack: 0.02, decay: 1.2, sustain: 0.55, release: 0.8, cutoff: 1000, reso: 0.1, envAmt: 1.6,
      fattack: 0.02, fdecay: 0.8, fsustain: 0.35, frelease: 0.8, lfoRate: 5, vibrato: 0.18, cMix: 0.45, rMix: 0.32, level: 1.75 }),
    sound('E.PIANO', 'warm electric piano with a soft bark', {
      wave: 'SINE', ratio: 1, tone: 0.3, strike: 0.6, bite: 0.07, detune: 0.1, velocity: 0.85, attack: 0.001, decay: 2.2,
      sustain: 0.22, release: 0.6, cutoff: 3200, reso: 0.05, envAmt: 1.2, keyTrack: 0.3, fdecay: 1.2, fsustain: 0.3,
      lfoRate: 4.2, tremolo: 0.3, cMix: 0.22, dMix: 0.16, rMix: 0.26, rLen: 2.6, level: 0.67 }),
    sound('KALIMBA', 'thumb-piano plink, woody, short', {
      wave: 'SINE', ratio: 4, tone: 0.04, strike: 0.42, bite: 0.025, detune: 0.05, velocity: 0.8, attack: 0.001, decay: 0.9,
      sustain: 0, release: 0.55, cutoff: 2600, reso: 0.08, envAmt: 1.5, keyTrack: 0.6, fdecay: 0.15, fsustain: 0.2,
      cMix: 0.12, dMix: 0.18, rMix: 0.3, rLen: 2.8, rDark: 0.6, level: 0.71 }),
    sound('ROUND BASS', 'deep, round mono bass', {
      voices: 'MONO', pitch: -1, detune: 0.1, sub: 0.6, cutoff: 220, reso: 0.25, envAmt: 2.2, keyTrack: 0.4,
      fdecay: 0.25, fsustain: 0.1, frelease: 0.2, attack: 0.002, decay: 0.5, sustain: 0.55, release: 0.16,
      cMix: 0, dMix: 0.05, rMix: 0.1, rLen: 1.6, level: 1.1 }),
    sound('SLOW PAD', 'slow, wide pad with a shimmer', {
      detune: 0.6, sub: 0.15, attack: 0.35, decay: 2, sustain: 0.75, release: 2.8, cutoff: 650, reso: 0.12, envAmt: 1.6,
      fattack: 0.6, fdecay: 2.5, fsustain: 0.5, frelease: 2.5, lfoRate: 0.25, lfoShape: 'TRI', lfoFilter: 0.22,
      cMix: 0.55, cRate: 0.3, cDepth: 0.55, dMix: 0.14, rMix: 0.5, rLen: 7, rShim: 0.25, level: 2.0 }),
    sound('SQUARE LEAD', 'hollow square lead, legato glide', {
      wave: 'SQUARE', pwm: 0.25, voices: 'LEGATO', glide: 0.06, lfoRate: 5.2, vibrato: 0.2, detune: 0.12, cutoff: 1700,
      reso: 0.3, envAmt: 1.5, fdecay: 0.4, fsustain: 0.5, attack: 0.005, decay: 0.4, sustain: 0.7, release: 0.25,
      dMix: 0.3, dTime: '1/8D', rMix: 0.25, level: 1.52 }),
    sound('GLASSY PLUCK', 'clear, glassy pluck (short, not a bell)', {
      wave: 'TRI', ratio: 2, tone: 0.32, velocity: 0.9, strike: 0.35, bite: 0.05, detune: 0.15, attack: 0.001, decay: 0.55, sustain: 0.05,
      release: 0.6, cutoff: 4200, reso: 0.1, envAmt: 1.2, keyTrack: 0.4, fdecay: 0.3, cMix: 0.3, dMix: 0.25,
      dTime: '1/4', rMix: 0.38, rLen: 4.5, rShim: 0.18, level: 1.0 })
  ];

  /* ---- envelope: linear attack, exponential decay and release; scheduled ahead, its value known at any time ---- */
  function Env(t0, A, D, S, R, peak, base, tg) {
    this.t0 = t0; this.A = Math.max(0.001, A); this.D = Math.max(0.005, D); this.R = Math.max(0.005, R);
    this.peak = peak; this.base = base; this.sus = base + (peak - base) * S; this.tg = tg;
  }
  Env.prototype.pre = function (t) {
    var tA = this.t0 + this.A;
    if (t <= this.t0) return this.base;
    if (t < tA) return this.base + (this.peak - this.base) * (t - this.t0) / this.A;
    return this.sus + (this.peak - this.sus) * Math.exp(-(t - tA) / (this.D / 4));
  };
  Env.prototype.value = function (t) {
    if (t <= this.tg) return this.pre(t);
    return this.base + (this.pre(this.tg) - this.base) * Math.exp(-(t - this.tg) / (this.R / 5));
  };
  Env.prototype.end = function () { return this.tg + this.R * 1.4 + 0.03; };
  Env.prototype.schedule = function (P, from) {
    var tA = this.t0 + this.A;
    P.cancelScheduledValues(from);
    P.setValueAtTime(this.value(from), from);
    if (from < tA) P.linearRampToValueAtTime(this.tg <= tA ? this.value(this.tg) : this.peak, Math.min(tA, this.tg));
    if (this.tg > tA) P.setTargetAtTime(this.sus, Math.max(from, tA), this.D / 4);
    if (this.tg > from) P.setValueAtTime(this.value(this.tg), this.tg);
    P.setTargetAtTime(this.base, Math.max(from, this.tg), this.R / 5);
  };

  /* small seeded random numbers (for the impulse and the voices' drift) */
  function rng(seed) { var s = seed >>> 0 || 1; return function () { s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; }; }

  function Synth() {
    this.p = {}; for (var k in PRESETS[0].p) this.p[k] = PRESETS[0].p[k];
    this.preset = 0; this.ctx = null; this.voices = []; this.mono = null; this.lastMidi = -1;
    this.bpm = 96; this.vol = 0.8; this.rand = rng(12345); this.lfoNext = 0; this.irTimer = null; this.notes = 0;
  }
  var S = Synth.prototype;

  S.start = function (ctx) {
    if (this.ctx) return;
    var c = this.ctx = ctx, me = this;
    var gain = function (v) { var g = c.createGain(); g.gain.value = v; return g; };
    this.bus = gain(1);
    var dcb = c.createBiquadFilter(); dcb.type = 'highpass'; dcb.frequency.value = 22; dcb.Q.value = 0.6;
    /* tremolo, stereo (left and right in opposite phase) */
    var trS = c.createChannelSplitter(2), trM = c.createChannelMerger(2);
    this.trL = gain(1); this.trR = gain(1);
    this.bus.connect(dcb); dcb.connect(trS); trS.connect(this.trL, 0); trS.connect(this.trR, 1);
    this.trL.connect(trM, 0, 0); this.trR.connect(trM, 0, 1);
    /* the LFO */
    this.lfoOut = gain(1);
    this.vibAmt = gain(0); this.filtAmt = gain(0); this.pwmAmt = gain(0); this.trAmtL = gain(0); this.trAmtR = gain(0);
    [this.vibAmt, this.filtAmt, this.pwmAmt, this.trAmtL, this.trAmtR].forEach(function (g) { me.lfoOut.connect(g); });
    this.trAmtL.connect(this.trL.gain); this.trAmtR.connect(this.trR.gain);
    this.lfoSrc = null;
    /* chorus: two moving taps, opposite directions */
    var chS = c.createChannelSplitter(2), chM = c.createChannelMerger(2);
    this.chDry = gain(1); this.chWet = gain(0); this.chOut = gain(1);
    this.chDL = c.createDelay(0.1); this.chDR = c.createDelay(0.1); this.chDL.delayTime.value = 0.012; this.chDR.delayTime.value = 0.017;
    this.chLfo = c.createOscillator(); this.chLfo.frequency.value = 0.6; this.chModL = gain(0); this.chModR = gain(0);
    this.chLfo.connect(this.chModL); this.chLfo.connect(this.chModR); this.chModL.connect(this.chDL.delayTime); this.chModR.connect(this.chDR.delayTime);
    trM.connect(this.chDry); trM.connect(chS); chS.connect(this.chDL, 0); chS.connect(this.chDR, 1);
    this.chDL.connect(chM, 0, 0); this.chDR.connect(chM, 0, 1); chM.connect(this.chWet);
    this.chDry.connect(this.chOut); this.chWet.connect(this.chOut); this.chLfo.start();
    /* ping-pong delay: in on the left, then back and forth; darker each time round */
    this.dlOut = gain(1); var mono = c.createGain(); mono.channelCount = 1; mono.channelCountMode = 'explicit'; mono.channelInterpretation = 'speakers';
    this.dlSend = gain(0); var hp = c.createBiquadFilter(); hp.type = 'highpass'; hp.frequency.value = 160;
    this.delL = c.createDelay(2); this.delR = c.createDelay(2);
    var lpL = c.createBiquadFilter(), lpR = c.createBiquadFilter(); lpL.frequency.value = lpR.frequency.value = 3800;
    this.fbL = gain(0.35); this.fbR = gain(0.35);
    this.panL = c.createStereoPanner(); this.panR = c.createStereoPanner();
    this.chOut.connect(this.dlOut); this.chOut.connect(mono); mono.connect(this.dlSend); this.dlSend.connect(hp); hp.connect(this.delL);
    this.delL.connect(lpL); lpL.connect(this.fbL); this.fbL.connect(this.delR);
    this.delR.connect(lpR); lpR.connect(this.fbR); this.fbR.connect(this.delL);
    this.delL.connect(this.panL); this.delR.connect(this.panR); this.panL.connect(this.dlOut); this.panR.connect(this.dlOut);
    /* reverb, with shimmer (an octave up fed back into it) */
    this.rvOut = gain(1); this.rvSend = gain(0); this.rvWet = gain(1);
    var pre = c.createBiquadFilter(); pre.type = 'highpass'; pre.frequency.value = 110;
    this.conv = c.createConvolver();
    this.dlOut.connect(this.rvOut); this.dlOut.connect(this.rvSend); this.rvSend.connect(pre); pre.connect(this.conv);
    this.conv.connect(this.rvWet); this.rvWet.connect(this.rvOut);
    this.shimIn = gain(1); this.shimG = gain(0); var shimLP = c.createBiquadFilter(); shimLP.frequency.value = 6000;
    var shimHP = c.createBiquadFilter(); shimHP.type = 'highpass'; shimHP.frequency.value = 300;
    this.conv.connect(this.shimIn); this.octaveUp(this.shimIn, shimHP); shimHP.connect(shimLP); shimLP.connect(this.shimG); this.shimG.connect(this.conv);
    /* out: soft saturation (warmth), a limiter, the volume */
    var drive = gain(0.75), shp = c.createWaveShaper(), curve = new Float32Array(1025);
    for (var i = 0; i < 1025; i++) { var x = i / 512 - 1; curve[i] = Math.tanh(1.6 * x) / Math.tanh(1.6); }
    shp.curve = curve; shp.oversample = '2x';
    var comp = c.createDynamicsCompressor();
    comp.threshold.value = -9; comp.knee.value = 8; comp.ratio.value = 6; comp.attack.value = 0.003; comp.release.value = 0.25;
    this.out = gain(this.vol);
    this.rvOut.connect(drive); drive.connect(shp); shp.connect(comp); comp.connect(this.out); this.out.connect(c.destination);
    this.lfoNext = c.currentTime;
    this.applyAll();
  };

  /* octave-up pitch shifter: two delay taps sweeping down (rate 1 = pitch x2), each faded by a raised cosine,
   * half a period apart, so their windows add up to one */
  S.octaveUp = function (inp, out) {
    var c = this.ctx, T = 0.08, t0 = c.currentTime + 0.05;
    var cos = c.createPeriodicWave(new Float32Array([0, 1]), new Float32Array([0, 0]), { disableNormalization: true });
    for (var k = 0; k < 2; k++) {
      var d = c.createDelay(0.2), win = c.createGain(), saw = c.createOscillator(), w = c.createOscillator();
      var sg = c.createGain(), wg = c.createGain();
      d.delayTime.value = T / 2 + 0.004; saw.type = 'sawtooth'; saw.frequency.value = 1 / T; sg.gain.value = -T / 2;
      w.setPeriodicWave(cos); w.frequency.value = 1 / T; wg.gain.value = 0.5; win.gain.value = 0.5;
      saw.connect(sg); sg.connect(d.delayTime); w.connect(wg); wg.connect(win.gain);
      inp.connect(d); d.connect(win); win.connect(out);
      saw.start(t0 + k * T / 2); w.start(t0 + k * T / 2);
    }
  };

  /* reverb impulse: decaying stereo noise, low-passed more and more as it fades (DARK) */
  S.makeIR = function () {
    var c = this.ctx, p = this.p, sr = c.sampleRate, len = clamp(p.rLen, 0.5, 15), n = Math.floor(sr * Math.min(len * 1.1, 16));
    var buf = c.createBuffer(2, n, sr), r = rng(777);
    var fc0 = 14000 - p.rDark * 9000, fall = 0.4 + p.rDark * 2.6;
    for (var ch = 0; ch < 2; ch++) {
      var d = buf.getChannelData(ch), lp = 0, lp2 = 0, env = 1, k = Math.exp(-6.9 / (len * sr)), a = 1;
      for (var i = 0; i < n; i++) {
        if ((i & 63) === 0) { var t = i / sr, fc = Math.max(400, fc0 * Math.exp(-t * fall / Math.max(1, len / 3))); a = 1 - Math.exp(-2 * Math.PI * fc / sr); }
        lp += a * ((r() * 2 - 1) - lp); lp2 += a * (lp - lp2);
        var fade = i < sr * 0.006 ? i / (sr * 0.006) : 1;
        d[i] = lp2 * env * fade; env *= k;
      }
      for (var e = 0; e < 6; e++) { var at = Math.floor(sr * (0.008 + r() * 0.05)); if (at < n) d[at] += (r() - 0.5) * 0.6 * (1 - e / 8); }
    }
    this.conv.buffer = buf;
  };

  S.delaySecs = function () {
    var b = 1, p = this.p; DIVS.forEach(function (d) { if (d[0] === p.dTime) b = d[1]; });
    var s = 60 / this.bpm * b; while (s > 1.49) s /= 2; return s;
  };

  /* the LFO source: an oscillator, or for S&H and DRIFT a constant moved from tick() */
  S.setLfoSource = function () {
    var c = this.ctx, p = this.p;
    if (this.lfoSrc) { try { this.lfoSrc.stop(); } catch (e) { } this.lfoSrc.disconnect(); }
    var sh = p.lfoShape === 'S&H' || p.lfoShape === 'DRIFT', s;
    if (sh) { s = c.createConstantSource(); s.offset.value = 0; this.lfoNext = c.currentTime; }
    else { s = c.createOscillator(); s.type = { SINE: 'sine', TRI: 'triangle', SQUARE: 'square' }[p.lfoShape]; s.frequency.value = p.lfoRate; }
    s.connect(this.lfoOut); s.start(); this.lfoSrc = s; this.lfoKind = p.lfoShape;
  };
  S.tick = function () {
    var c = this.ctx; if (!c) return;
    var p = this.p, now = c.currentTime;
    if ((p.lfoShape === 'S&H' || p.lfoShape === 'DRIFT') && this.lfoSrc && this.lfoSrc.offset) {
      if (this.lfoNext < now) this.lfoNext = now;
      var per = 1 / p.lfoRate;
      while (this.lfoNext < now + 0.25) {
        var v = this.rand() * 2 - 1;
        if (p.lfoShape === 'S&H') this.lfoSrc.offset.setValueAtTime(v, this.lfoNext);
        else this.lfoSrc.offset.setTargetAtTime(v, this.lfoNext, per / 2);
        this.lfoNext += per * (p.lfoShape === 'DRIFT' ? 0.6 + this.rand() * 0.8 : 1);
      }
    }
    this.reap(now);
  };

  /* apply a page setting to what's playing (the rest applies from the next note) */
  S.apply = function (k) {
    var c = this.ctx; if (!c) return;
    var p = this.p, now = c.currentTime, tc = 0.03, me = this;
    var smooth = function (P, v) { P.cancelScheduledValues(now); P.setTargetAtTime(v, now, tc); };
    switch (k) {
      case 'lfoShape': this.setLfoSource(); break;
      case 'lfoRate': if (this.lfoSrc && this.lfoSrc.frequency) smooth(this.lfoSrc.frequency, p.lfoRate); break;
      case 'vibrato': smooth(this.vibAmt.gain, p.vibrato * p.vibrato * 60); break;
      case 'lfoFilter': smooth(this.filtAmt.gain, p.lfoFilter * 3600); break;
      case 'pwm': smooth(this.pwmAmt.gain, p.pwm * 0.42); break;
      case 'tremolo':
        smooth(this.trL.gain, 1 - p.tremolo / 2); smooth(this.trR.gain, 1 - p.tremolo / 2);
        smooth(this.trAmtL.gain, p.tremolo / 2); smooth(this.trAmtR.gain, -p.tremolo / 2); break;
      case 'cMix': smooth(this.chWet.gain, p.cMix * 0.9); smooth(this.chDry.gain, 1 - p.cMix * 0.45); break;
      case 'cRate': smooth(this.chLfo.frequency, p.cRate); break;
      case 'cDepth': smooth(this.chModL.gain, p.cDepth * 0.006); smooth(this.chModR.gain, -p.cDepth * 0.006); break;
      case 'dMix': smooth(this.dlSend.gain, p.dMix * 0.9); break;
      case 'dTime': var ds = this.delaySecs(); this.delL.delayTime.setTargetAtTime(ds, now, 0.05); this.delR.delayTime.setTargetAtTime(ds, now, 0.05); break;
      case 'dFb': smooth(this.fbL.gain, p.dFb); smooth(this.fbR.gain, p.dFb); break;
      case 'dWidth': smooth(this.panL.pan, -p.dWidth); smooth(this.panR.pan, p.dWidth); break;
      case 'rMix': smooth(this.rvSend.gain, p.rMix * 0.8); break;
      case 'rLen': case 'rDark':
        if (this.irTimer) clearTimeout(this.irTimer);
        this.irTimer = setTimeout(function () { me.irTimer = null; me.makeIR(); }, 120); break;
      case 'rShim': smooth(this.shimG.gain, p.rShim * 0.42); break;
      case 'cutoff': case 'reso': case 'keyTrack':
        this.voices.forEach(function (v) { if (v.end > now) me.voiceFilter(v, now); }); break;
    }
  };
  S.applyAll = function () {
    var me = this;
    ['lfoShape', 'vibrato', 'lfoFilter', 'pwm', 'tremolo', 'cMix', 'cRate', 'cDepth', 'dMix', 'dTime', 'dFb', 'dWidth', 'rMix', 'rShim'].forEach(function (k) { me.apply(k); });
    if (this.irTimer) { clearTimeout(this.irTimer); this.irTimer = null; }
    this.makeIR();
  };
  S.set = function (k, v) {
    if (!PARAMS[k]) return;
    var o = PARAMS[k];
    if (o.curve !== 'enum') { v = clamp(+v, o.min, o.max); if (o.curve === 'int') v = Math.round(v); }
    else if (o.opts.indexOf(v) < 0) return;
    if (this.p[k] === v) return;
    this.p[k] = v; this.apply(k);
  };
  S.loadPreset = function (i) {
    i = ((i % PRESETS.length) + PRESETS.length) % PRESETS.length;
    var src = PRESETS[i].p, old = this.p; this.p = {}; for (var k in src) this.p[k] = src[k];
    this.preset = i;
    if (this.ctx) { this.mono = null; this.applyAll(); }
    return old;
  };
  S.setTempo = function (bpm) { this.bpm = clamp(bpm, 30, 300); this.apply('dTime'); };
  S.setVolume = function (v) { this.vol = clamp(v, 0, 1); if (this.ctx) this.out.gain.setTargetAtTime(this.vol, this.ctx.currentTime, 0.03); };

  S.qOf = function () { return 0.6 * Math.pow(30, this.p.reso); };
  S.cutFor = function (v) { var p = this.p; return clamp(p.cutoff * Math.pow(2, p.keyTrack * (v.midi - 60) / 12 + v.bright), 20, 20000); };
  S.voiceFilter = function (v, t) {
    var cut = this.cutFor(v), q = this.qOf();
    [v.f1, v.f2].forEach(function (f) { f.frequency.cancelScheduledValues(t); f.frequency.setTargetAtTime(cut, t, 0.03); });
    v.f2.Q.cancelScheduledValues(t); v.f2.Q.setTargetAtTime(q, t, 0.03);
  };

  /* ---- notes ---- */
  S.reap = function (now) {
    var keep = [];
    for (var i = 0; i < this.voices.length; i++) { var v = this.voices[i]; if (v.end > now - 0.05) keep.push(v); else this.free(v); }
    this.voices = keep;
    if (this.mono && this.mono.end < now) this.mono = null;
  };
  S.free = function (v) {
    if (v.freed) return; v.freed = true;
    v.links.forEach(function (l) { try { l[0].disconnect(l[1]); } catch (e) { } });
    v.nodes.forEach(function (n) { try { n.disconnect(); } catch (e) { } });
  };
  S.kill = function (v, t) {
    if (v.end <= t) return;
    var g = v.amp.gain; g.cancelScheduledValues(t); g.setValueAtTime(v.env.value(t), t); g.linearRampToValueAtTime(0, t + 0.006);
    var e = t + 0.012; v.srcs.forEach(function (s) { s.stop(e); }); v.end = e;
  };
  S.pitchAt = function (v, t) {
    var g = v.glide; if (!g || t <= g.t0) return g ? g.from : 0;
    return g.to + (g.from - g.to) * Math.exp(-(t - g.t0) / g.tau);
  };
  S.note = function (t, midi, vel, len, pan) {
    var c = this.ctx; if (!c) return null;
    var p = this.p; t = Math.max(t, c.currentTime);
    if (!isFinite(t) || !isFinite(midi)) return null;
    midi = clamp(Math.round(midi + 12 * p.pitch), 12, 120);
    var vn = clamp((vel || 100) / 127, 0.01, 1), tg = t + clamp(len || 0.18, 0.01, 10);
    pan = clamp(pan || 0, -1, 1);
    this.reap(c.currentTime);
    this.notes++;
    var mono = p.voices !== 'POLY', fromMidi = midi;
    if (mono) {
      var mv = this.mono;
      if (mv && mv.end > t) {
        if (p.voices === 'LEGATO' && mv.env.tg >= t) { this.legato(mv, t, midi, tg); return mv; }
        if (p.glide > 0.002) fromMidi = mv.midi + this.pitchAt(mv, t) / 100;
        this.kill(mv, t);
      } else if (p.glide > 0.002 && this.lastMidi > 0) fromMidi = this.lastMidi;
    }
    var act = this.voices.filter(function (v) { return v.end > t; });
    while (act.length >= MAXV) {
      var old = act[0]; for (var i = 1; i < act.length; i++) if (act[i].t0 < old.t0) old = act[i];
      this.kill(old, t); act.splice(act.indexOf(old), 1);
    }
    var v = this.voice(t, midi, vn, tg, pan, fromMidi);
    this.voices.push(v); if (mono) this.mono = v;
    this.lastMidi = midi;
    return v;
  };
  S.legato = function (v, t, midi, tg) {
    var p = this.p, from = this.pitchAt(v, t), to = (midi - v.midi) * 100, tau = Math.max(0.004, p.glide / 3);
    v.glide = { from: from, to: to, t0: t, tau: tau };
    v.pc.offset.cancelScheduledValues(t); v.pc.offset.setValueAtTime(from, t); v.pc.offset.setTargetAtTime(to, t, tau);
    v.env.tg = tg; v.env.schedule(v.amp.gain, t);
    v.fenv.tg = tg; v.fenv.schedule(v.fe.offset, t);
    if (v.dly) { var f = mtof(midi); v.dly.delayTime.setValueAtTime(0.5 / f, t); v.pwmG.gain.setValueAtTime(1 / f, t); }
    v.end = Math.max(v.end, v.env.end()); var e = v.end; v.srcs.forEach(function (s) { s.stop(e); });
    this.lastMidi = midi;
  };
  S.voice = function (t, midi, vn, tg, pan, fromMidi) {
    var c = this.ctx, p = this.p, f = mtof(midi), vk = p.velocity, me = this;
    var v = { t0: t, midi: midi, nodes: [], srcs: [], links: [], freed: false };
    var node = function (n) { v.nodes.push(n); return n; };
    var src = function (n) { v.nodes.push(n); v.srcs.push(n); return n; };
    var link = function (a, b) { a.connect(b); v.links.push([a, b]); };
    var lvl = (1 - vk) + vk * (0.1 + 0.9 * Math.pow(vn, 1.6));
    v.bright = vk * (vn - 0.7) * 2.6;
    var wg = { SAW: 0.5, SQUARE: 0.42, TRI: 0.95, SINE: 1 }[p.wave];
    /* pitch in cents (glide, vibrato) shared by every oscillator */
    var pc = v.pc = src(c.createConstantSource());
    var g0 = (fromMidi - midi) * 100;
    pc.offset.value = g0;
    if (g0 !== 0) { var tau = Math.max(0.004, p.glide / 3); pc.offset.setValueAtTime(g0, t); pc.offset.setTargetAtTime(0, t, tau); v.glide = { from: g0, to: 0, t0: t, tau: tau }; }
    else v.glide = { from: 0, to: 0, t0: t, tau: 1 };
    var drift = (this.rand() - 0.5) * 6;
    var mix = node(c.createGain());
    var d2 = p.detune * 30, g2 = Math.min(1, p.detune * 5);
    mix.gain.value = wg / (1 + 0.75 * g2);
    var oscs = [];
    var makeOsc = function (cents, level) {
      var o = src(c.createOscillator()); o.frequency.value = f; o.detune.value = cents + drift;
      link(pc, o.detune); link(me.vibAmt, o.detune);
      var out = o;
      if (p.wave === 'SQUARE') {
        o.type = 'sawtooth';
        var dl = node(c.createDelay(0.1)), inv = node(c.createGain()), sum = node(c.createGain());
        dl.delayTime.value = 0.5 / f; inv.gain.value = -1;
        o.connect(sum); o.connect(dl); dl.connect(inv); inv.connect(sum);
        if (!v.dly) { v.dly = dl; v.pwmG = node(c.createGain()); v.pwmG.gain.value = 1 / f; link(me.pwmAmt, v.pwmG); }
        v.pwmG.connect(dl.delayTime);
        out = sum;
      } else o.type = { SAW: 'sawtooth', TRI: 'triangle', SINE: 'sine' }[p.wave];
      var g = node(c.createGain()); g.gain.value = level; out.connect(g); g.connect(mix);
      oscs.push(o);
    };
    makeOsc(-d2 / 2, 1);
    if (g2 > 0.01) makeOsc(d2 / 2, g2 * 0.9);
    if (p.sub > 0.005) {
      var so = src(c.createOscillator()); so.type = 'sine'; so.frequency.value = f / 2; so.detune.value = drift;
      link(pc, so.detune); link(me.vibAmt, so.detune);
      var sg = node(c.createGain()); sg.gain.value = p.sub * 0.9 / wg; so.connect(sg); sg.connect(mix);
    }
    /* 2-op FM: TONE (steady) + STRIKE (a burst that fades in BITE TIME) */
    var velFM = (1 - vk) + vk * 1.15 * Math.pow(vn, 1.2), Ib = 2.2 * Math.pow(p.tone, 1.4) * velFM, Is = 7 * Math.pow(p.strike, 1.2) * velFM;
    if (Ib + Is > 0.002) {
      var mo = src(c.createOscillator()), mg = node(c.createGain()), fd = f * p.ratio;
      mo.type = 'sine'; mo.frequency.value = fd; link(pc, mo.detune);
      var keyS = clamp(Math.pow(2, -(midi - 60) / 24), 0.5, 1.6);
      mg.gain.value = 0; mg.gain.setValueAtTime(0, t); mg.gain.linearRampToValueAtTime((Ib + Is) * fd, t + 0.0015);
      mg.gain.setTargetAtTime(Ib * fd, t + 0.0015, p.bite * keyS);
      mo.connect(mg); oscs.forEach(function (o) { mg.connect(o.frequency); });
    }
    /* filter: two biquads (24 dB), the envelope and the LFO on their detune (cents) */
    var f1 = v.f1 = node(c.createBiquadFilter()), f2 = v.f2 = node(c.createBiquadFilter());
    f1.type = f2.type = 'lowpass'; f1.Q.value = 0.707; f2.Q.value = this.qOf();
    var cut = this.cutFor(v); f1.frequency.value = cut; f2.frequency.value = cut;
    var fe = v.fe = src(c.createConstantSource()); fe.offset.value = 0;
    fe.connect(f1.detune); fe.connect(f2.detune); link(this.filtAmt, f1.detune); link(this.filtAmt, f2.detune);
    var famt = p.envAmt * 1200 * (1 - vk * 0.4 * (1 - vn));
    v.fenv = new Env(t, p.fattack, p.fdecay, p.fsustain, p.frelease, famt, 0, tg); v.fenv.schedule(fe.offset, t);
    /* amp */
    var amp = v.amp = node(c.createGain()); amp.gain.value = 0;
    v.env = new Env(t, p.attack, p.decay, p.sustain, p.release, lvl * 0.5 * p.level, 0, tg); v.env.schedule(amp.gain, t);
    var pn = node(c.createStereoPanner()); pn.pan.value = pan * 0.6;
    mix.connect(f1); f1.connect(f2); f2.connect(amp); amp.connect(pn); pn.connect(this.bus);
    v.end = v.env.end();
    v.srcs.forEach(function (s) { s.start(t); s.stop(v.end); });
    var last = v.srcs[0]; last.onended = function () { me.free(v); };
    return v;
  };
  S.active = function () { var now = this.ctx ? this.ctx.currentTime : 0; return this.voices.filter(function (v) { return v.t0 <= now && v.end > now + 0.013; }).length; };
  S.allOff = function () { if (!this.ctx) return; var now = this.ctx.currentTime, me = this; this.voices.forEach(function (v) { me.kill(v, now); }); this.mono = null; };

  root.Synth = {
    MAXV: MAXV, PARAMS: PARAMS, ORDER: ORDER, PAGES: PAGES, PRESETS: PRESETS, DIVS: DIVS,
    toNorm: toNorm, fromNorm: fromNorm, inRange: inRange, Env: Env, mtof: mtof,
    create: function () { return new Synth(); }
  };
})(typeof window !== 'undefined' ? window : globalThis);
