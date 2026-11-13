/* Murmuration lab: 2-operator FM voice + simple space (reverb/delay) in Web Audio.
 * Maps engine events to FM parameters the same way as spec section 7.11.
 * No samples, no external files: the reverb impulse is generated noise.
 */
(function (root) {
  'use strict';
  var M = root.Murmur || (root.Murmur = {});

  function mtof(n) { return 440 * Math.pow(2, (n - 69) / 12); }

  function makeImpulse(ctx, seconds) {
    var len = Math.floor(ctx.sampleRate * seconds), buf = ctx.createBuffer(2, len, ctx.sampleRate);
    var seed = 22222;
    for (var ch = 0; ch < 2; ch++) {
      var d = buf.getChannelData(ch);
      for (var i = 0; i < len; i++) {
        seed = (Math.imul(seed, 1103515245) + 12345) | 0;          // fixed noise so the room never changes
        d[i] = ((seed >>> 8) / 8388608 - 1) * Math.pow(1 - i / len, 2.5);
      }
    }
    return buf;
  }

  function Voice(ctx) {
    this.ctx = ctx;
    this.master = ctx.createGain(); this.master.gain.value = 0.6;
    this.comp = ctx.createDynamicsCompressor();
    this.comp.threshold.value = -18; this.comp.ratio.value = 3;
    this.dry = ctx.createGain(); this.dry.gain.value = 0.75;
    this.wet = ctx.createGain(); this.wet.gain.value = 0.55;
    this.verb = ctx.createConvolver(); this.verb.buffer = makeImpulse(ctx, 4.5);
    this.delay = ctx.createDelay(2.0); this.delay.delayTime.value = 0.43;
    this.fb = ctx.createGain(); this.fb.gain.value = 0.35;
    this.bus = ctx.createGain();
    this.bus.connect(this.dry); this.dry.connect(this.comp);
    this.bus.connect(this.delay); this.delay.connect(this.fb); this.fb.connect(this.delay);
    this.delay.connect(this.verb); this.bus.connect(this.verb); this.verb.connect(this.wet); this.wet.connect(this.comp);
    this.comp.connect(this.master); this.master.connect(ctx.destination);
    this.brightness = 1.0;
    this.active = [];         // {stopAt, nodes} for voice capping
    this.maxVoices = 14;
  }

  Voice.prototype.setVolume = function (v) { this.master.gain.setTargetAtTime(v, this.ctx.currentTime, 0.05); };
  Voice.prototype.setSpace = function (v) {
    this.wet.gain.setTargetAtTime(v, this.ctx.currentTime, 0.1);
    this.fb.gain.setTargetAtTime(0.15 + v * 0.35, this.ctx.currentTime, 0.1);
  };

  /* ev: engine event; when: AudioContext time; tickSec: seconds per engine tick */
  Voice.prototype.play = function (ev, when, tickSec) {
    var ctx = this.ctx, now = ctx.currentTime;
    this.active = this.active.filter(function (a) { return a.stopAt > now; });
    if (this.active.length >= this.maxVoices) {             // steal the oldest
      var old = this.active.shift();
      try { old.amp.gain.cancelScheduledValues(when); old.amp.gain.setTargetAtTime(0, when, 0.02); } catch (e) {}
    }
    var focus = ev.focus / 32767, vel = ev.vel / 127;
    var chirp = ev.kind === 1;
    var ratio = chirp ? 3.5 : (ev.gen > 0 ? 1 + ev.gen : 1 + (1 - focus) * 0.414);
    var f = mtof(ev.note);
    var peakIndex = (0.6 + 3.4 * vel) * this.brightness * (chirp ? 0.6 : 1);
    var attack = chirp ? 0.004 : 0.01 + (ev.mass - 1) / 7 * 0.39;
    var gate = Math.max(0.05, ev.dur * tickSec);
    var release = chirp ? 0.35 : 1.6;
    var level = (chirp ? 0.10 : 0.16) * (0.35 + 0.65 * vel) * (ev.gen > 0 ? 0.8 : 1);

    var car = ctx.createOscillator(), mod = ctx.createOscillator();
    var modGain = ctx.createGain(), amp = ctx.createGain(), pan = ctx.createStereoPanner ? ctx.createStereoPanner() : null;
    car.frequency.value = f; mod.frequency.value = f * ratio;
    var idxHz = f * ratio;                                   // index * modulator frequency = deviation in Hz
    modGain.gain.setValueAtTime(0, when);
    modGain.gain.linearRampToValueAtTime(peakIndex * idxHz, when + attack);
    modGain.gain.setTargetAtTime(peakIndex * idxHz * (ev.gen > 0 ? 0.15 : 0.35), when + attack, ev.gen > 0 ? 0.12 : 0.6);
    amp.gain.setValueAtTime(0, when);
    amp.gain.linearRampToValueAtTime(level, when + attack);
    amp.gain.setTargetAtTime(level * 0.7, when + attack, 0.4);
    amp.gain.setTargetAtTime(0, when + attack + gate, release / 4);
    mod.connect(modGain); modGain.connect(car.frequency);
    car.connect(amp);
    if (pan) { pan.pan.value = ((ev.bird * 37) % 13) / 6 - 1; amp.connect(pan); pan.connect(this.bus); }
    else amp.connect(this.bus);
    var stopAt = when + attack + gate + release * 1.5;
    car.start(when); mod.start(when); car.stop(stopAt); mod.stop(stopAt);
    this.active.push({ stopAt: stopAt, amp: amp });
  };

  M.Voice = Voice;
  M.mtof = mtof;
})(typeof window !== 'undefined' ? window : globalThis);
