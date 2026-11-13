/* Murmuration lab: canvas visualisation of the pond (birds, beam, roosts) and the motif memory. */
(function (root) {
  'use strict';
  var M = root.Murmur || (root.Murmur = {});
  var STATE_COLORS = ['#7fa7c9', '#c9b77f', '#8fd19e', '#e08a7a'];
  var GEN_COLORS = ['#e8f1ff', '#ffd27f', '#ffab73', '#ff8c9e', '#d58cff'];

  function Viz(pond, strip) {
    this.pond = pond; this.strip = strip;
    this.flashes = [];   // {bird, until, kind}
  }
  Viz.prototype.flash = function (ev, untilMs) { this.flashes.push({ bird: ev.bird, until: untilMs, kind: ev.kind, note: ev.note }); };

  Viz.prototype.draw = function (e, nowMs) {
    var C = M.core, E = M.engine;
    var g = this.pond.getContext('2d'), W = this.pond.width, H = this.pond.height;
    var cx = W / 2, cy = H / 2, R = Math.min(W, H) * 0.46, R0 = R * 0.16;
    function radius(y) { return R0 + (R - R0) * (y / C.POS_ONE); }
    function ang(th) { return (th / C.POS_ONE) * Math.PI * 2 - Math.PI / 2; }
    function pt(th, y) { var a = ang(th), r = radius(y); return [cx + Math.cos(a) * r, cy + Math.sin(a) * r]; }

    g.fillStyle = '#0d1420'; g.fillRect(0, 0, W, H);
    // octave rings
    g.strokeStyle = 'rgba(160,190,230,0.10)'; g.lineWidth = 1;
    for (var o = 0; o <= 3; o++) { g.beginPath(); g.arc(cx, cy, radius(C.note_to_y(o * 12)), 0, Math.PI * 2); g.stroke(); }
    // beat spokes
    var L = e.p[E.P_STEPS];
    for (var k = 0; k < L; k++) {
      var a = ang(E.slot_th(e, k));
      g.strokeStyle = k % 4 === 0 ? 'rgba(160,190,230,0.16)' : 'rgba(160,190,230,0.06)';
      g.beginPath(); g.moveTo(cx + Math.cos(a) * R0, cy + Math.sin(a) * R0); g.lineTo(cx + Math.cos(a) * R, cy + Math.sin(a) * R); g.stroke();
    }
    // beam
    var ba = ang(e.phase);
    var grad = g.createLinearGradient(cx, cy, cx + Math.cos(ba) * R, cy + Math.sin(ba) * R);
    grad.addColorStop(0, 'rgba(255,255,255,0.0)'); grad.addColorStop(1, 'rgba(255,255,255,0.55)');
    g.strokeStyle = grad; g.lineWidth = 2;
    g.beginPath(); g.moveTo(cx, cy); g.lineTo(cx + Math.cos(ba) * R, cy + Math.sin(ba) * R); g.stroke();
    // roosts (memory slots)
    for (k = 0; k < L; k++) {
      var s = e.mem[k];
      if (!s.on) continue;
      var p = pt(E.slot_th(e, k), C.note_to_y(s.note));
      g.strokeStyle = GEN_COLORS[Math.min(s.gen, 4)]; g.globalAlpha = 0.55; g.lineWidth = 1.5;
      g.beginPath(); g.arc(p[0], p[1], 7, 0, Math.PI * 2); g.stroke(); g.globalAlpha = 1;
    }
    // birds
    this.flashes = this.flashes.filter(function (f) { return f.until > nowMs; });
    var lit = {};
    this.flashes.forEach(function (f) { lit[f.bird] = f; });
    for (var i = 0; i < e.birds.length; i++) {
      var b = e.birds[i];
      if (!b.alive) continue;
      var q = pt(b.th, b.y);
      if (b.home >= 0 && e.mem[b.home].on) {     // tether to its roost
        var h = pt(E.slot_th(e, b.home), C.note_to_y(e.mem[b.home].note));
        g.strokeStyle = 'rgba(200,220,255,0.12)'; g.lineWidth = 1;
        g.beginPath(); g.moveTo(q[0], q[1]); g.lineTo(h[0], h[1]); g.stroke();
      }
      var size = 2.5 + b.mass * 0.7;
      if (lit[i]) {
        g.fillStyle = lit[i].kind === 1 ? 'rgba(150,220,255,0.35)' : 'rgba(255,255,255,0.30)';
        g.beginPath(); g.arc(q[0], q[1], size * 3, 0, Math.PI * 2); g.fill();
      }
      g.fillStyle = GEN_COLORS[Math.min(b.gen, 4)];
      g.beginPath(); g.arc(q[0], q[1], size, 0, Math.PI * 2); g.fill();
    }
    // state + focus
    g.fillStyle = STATE_COLORS[e.state]; g.font = '600 15px -apple-system, Helvetica, sans-serif';
    g.fillText(E.STATE_NAMES[e.state], 14, 24);
    g.fillStyle = 'rgba(255,255,255,0.15)'; g.fillRect(14, 32, 120, 6);
    g.fillStyle = STATE_COLORS[e.state]; g.fillRect(14, 32, 120 * e.focus / 32767, 6);
    g.fillStyle = 'rgba(255,255,255,0.5)'; g.font = '11px -apple-system, Helvetica, sans-serif';
    g.fillText('focus (togetherness)', 14, 52);
    g.fillText('bar ' + e.bar, W - 60, 24);

    // memory strip
    var sg = this.strip.getContext('2d'), SW = this.strip.width, SH = this.strip.height;
    sg.fillStyle = '#0d1420'; sg.fillRect(0, 0, SW, SH);
    var cw = SW / L, cur = Math.floor((e.phase / C.POS_ONE) * L + 0.5) % L;
    for (k = 0; k < L; k++) {
      var sl = e.mem[k], x = k * cw;
      sg.fillStyle = k === cur ? 'rgba(255,255,255,0.10)' : 'rgba(255,255,255,0.03)';
      sg.fillRect(x + 1, 1, cw - 2, SH - 2);
      if (sl.on) {
        var hgt = (sl.note / (C.NOTE_SPAN - 1)) * (SH - 26);
        sg.fillStyle = GEN_COLORS[Math.min(sl.gen, 4)]; sg.globalAlpha = 0.35 + 0.65 * sl.vel / 127;
        sg.fillRect(x + 4, SH - 18 - hgt - 4, cw - 8, 4); sg.globalAlpha = 1;
        sg.fillStyle = 'rgba(255,255,255,0.75)'; sg.font = '10px -apple-system, Helvetica, sans-serif';
        sg.fillText(C.note_name(C.BASE_NOTE + e.p[E.P_ROOT] + sl.note), x + 3, SH - 5);
      }
    }
  };

  M.Viz = Viz;
})(typeof window !== 'undefined' ? window : globalThis);
