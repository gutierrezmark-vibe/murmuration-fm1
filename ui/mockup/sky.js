/* Murmuration sky: the big night sky behind the panels.
 * Draws the REAL engine's flock (from M.view): time runs left to right (one bar across, wrapping round),
 * height is pitch. The dawn line is the engine's beam (e.phase); a bird sings as the dawn passes it.
 * Layers: aurora (low-res canvas, free blur), static stars, and the main canvas (birds, trails, lines, sparks).
 */
(function () {
  'use strict';
  var S = window.MS = {};
  var $ = function (id) { return document.getElementById(id); };
  var cvA = $('aurora'), cvS = $('stars'), cv = $('sky');
  var ax = cvA.getContext('2d'), sx = cvS.getContext('2d'), cx = cv.getContext('2d');
  var hex = function (h) { return [parseInt(h.slice(1, 3), 16), parseInt(h.slice(3, 5), 16), parseInt(h.slice(5, 7), 16)]; };
  var mix = function (a, b, t) { return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]; };
  var rgba = function (c, a) { return 'rgba(' + (c[0] | 0) + ',' + (c[1] | 0) + ',' + (c[2] | 0) + ',' + a + ')'; };
  S.hex = hex; S.mix = mix; S.rgba = rgba;
  var DAWN = [255, 200, 130];

  /* current mood colours (cross-fade over about 1.2 s when the state changes) */
  S.cur = {}; ['p', 's', 'h', 'g'].forEach(function (k) { S.cur[k] = hex(M.PAL.wander[k]); });
  var W = 0, H = 0, dpr = 1, reg = { x: 0, y: 0, w: 1, h: 1 }, ripples = [], sparks = [], twinkles = [], shake = 0, aur = { I: 0.35 };
  var trails = [], flash = new Float32Array(M.E.MAX_BIRDS), slotGlow = new Float32Array(M.E.MAX_SLOTS), lastGen = [];
  for (var i = 0; i < M.E.MAX_BIRDS; i++) { trails.push([]); lastGen.push(-1); }
  S.reg = function () { return reg; };
  S.reduced = false;

  /* where things go: x from time (0..1, wraps), y from height (0 = low pitch at the bottom) */
  S.X = function (x) { return reg.x + x * reg.w; };
  S.Y = function (y) { return reg.y + (1 - y) * reg.h; };

  function rngFor(s) { var a = s | 0; return function () { a = (a + 0x6D2B79F5) | 0; var t = Math.imul(a ^ (a >>> 15), 1 | a); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; }; }
  S.rngFor = rngFor;

  S.resize = function () {
    /* the page can be taller than the window (short windows scroll), so measure the page, not the window */
    var page = document.body, P = page.getBoundingClientRect();
    dpr = Math.min(2, window.devicePixelRatio || 1); W = page.clientWidth || innerWidth; H = page.clientHeight || innerHeight;
    cv.width = W * dpr; cv.height = H * dpr; cvS.width = W * dpr; cvS.height = H * dpr;
    cvA.width = Math.ceil(W / 6); cvA.height = Math.ceil(H / 6);
    var rel = function (sel) { var r = document.querySelector(sel).getBoundingClientRect(); return { left: r.left - P.left, right: r.right - P.left, top: r.top - P.top, bottom: r.bottom - P.top }; };
    var L = rel('.left'), R = rel('.right'), T = rel('.top'), D = rel('.dock');
    reg = { x: L.right + 34, y: T.bottom + 84, w: Math.max(200, R.left - L.right - 92), h: Math.max(160, D.top - T.bottom - 112) };
    sx.setTransform(dpr, 0, 0, dpr, 0, 0); sx.clearRect(0, 0, W, H);
    var r = rngFor(9);
    for (var i = 0; i < 420; i++) {
      var x = r() * W, y = r() * H, s = r() * r() * 1.6 + 0.2, a = 0.15 + r() * 0.55;
      sx.fillStyle = 'rgba(' + (200 + r() * 55 | 0) + ',' + (210 + r() * 45 | 0) + ',255,' + a + ')'; sx.beginPath(); sx.arc(x, y, s, 0, 7); sx.fill();
    }
    for (i = 0; i < 14; i++) {
      var X = r() * W, Y = r() * H, l = 4 + r() * 7, g = sx.createRadialGradient(X, Y, 0, X, Y, l);
      g.addColorStop(0, 'rgba(220,230,255,.7)'); g.addColorStop(1, 'rgba(220,230,255,0)');
      sx.fillStyle = g; sx.fillRect(X - l, Y - l, l * 2, l * 2);
      sx.strokeStyle = 'rgba(220,230,255,.35)'; sx.lineWidth = 0.6; sx.beginPath(); sx.moveTo(X - l, Y); sx.lineTo(X + l, Y); sx.moveTo(X, Y - l); sx.lineTo(X, Y + l); sx.stroke();
    }
    twinkles = []; for (i = 0; i < 46; i++) twinkles.push({ x: r() * W, y: r() * H, s: 0.6 + r() * 1.2, ph: r() * 6.3, f: 0.5 + r() * 1.5 });
    trails.forEach(function (t) { t.length = 0; });
  };

  /* ---------------- moments: called when a note is heard ---------------- */
  S.onEvent = function (ev, view) {
    if (ev.type === 'sing') {
      flash[ev.bird] = 1;
      var vb = view.birds[ev.bird];
      var x = S.X(vb.alive ? vb.x : ev.x), y = S.Y(vb.alive ? vb.y : ev.y);
      var c = ev.state === 2 ? S.cur.h : hex(M.NOTE_COLORS[ev.midi % 12]);
      if (ripples.length < 40) ripples.push({ x: x, y: y, r: 4, life: 1, c: c, w: ev.gen > 0 ? 0.7 : 1.4 });
      if (ev.home >= 0) slotGlow[ev.home] = 1;
    } else if (ev.type === 'chirp') {
      var cx0 = S.X(ev.x), cy0 = ev.y > 0.5 ? reg.y : reg.y + reg.h;     // the bird brushed the top or bottom of the sky
      if (ripples.length < 40) ripples.push({ x: cx0, y: cy0, r: 2, life: 1, c: hex(M.NOTE_COLORS[ev.midi % 12]), w: 0.8 });
      if (!S.reduced) burst(cx0, cy0, 8, 0.6);
    } else if (ev.type === 'state' && ev.state === 3) {
      if (!S.reduced) { view.birds.forEach(function (b) { if (b.alive) burst(S.X(b.x), S.Y(b.y), 26, 1.5); }); shake = 1; }
    }
  };
  function burst(x, y, n, f) {
    var P = [S.cur.p, S.cur.s, S.cur.h];
    for (var i = 0; i < n && sparks.length < 500; i++) {
      var a = Math.random() * 6.283, v = (40 + Math.random() * 260) * f;
      sparks.push({ x: x, y: y, vx: Math.cos(a) * v, vy: Math.sin(a) * v - 60, life: 1, d: 0.5 + Math.random() * 0.9, c: P[(Math.random() * 3) | 0] });
    }
  }

  function drawAurora(t, dt, st) {
    var tgt = [0.4, 1, 0.6, 0.85][st];
    aur.I += (tgt - aur.I) * Math.min(1, dt * 0.8);
    var w = cvA.width, h = cvA.height, I = aur.I * (st === 3 && !S.reduced ? (0.8 + 0.2 * Math.sin(t * 23)) : 1), tt = S.reduced ? 0 : t;
    var g = ax.createLinearGradient(0, 0, 0, h);
    g.addColorStop(0, '#04050D'); g.addColorStop(0.55, rgba(mix([4, 5, 13], S.cur.g, 0.7), 1)); g.addColorStop(1, rgba(S.cur.g, 1));
    ax.globalCompositeOperation = 'source-over'; ax.fillStyle = g; ax.fillRect(0, 0, w, h);
    ax.globalCompositeOperation = 'lighter';
    var cols = [S.cur.p, S.cur.s, S.cur.h, S.cur.p, S.cur.s];
    for (var i = 0; i < 5; i++) {
      var bx = w * (0.18 + 0.16 * i + 0.06 * Math.sin(tt * 0.07 + i * 1.7)), by = h * (0.36 + 0.12 * Math.sin(tt * 0.05 + i * 2.3)),
        rx = w * (0.14 + 0.05 * Math.sin(tt * 0.09 + i)), ry = h * (0.5 + 0.1 * Math.cos(tt * 0.06 + i));
      ax.save(); ax.translate(bx, by); ax.rotate(0.25 * Math.sin(tt * 0.04 + i)); ax.scale(rx / 100, ry / 100);
      var rg = ax.createRadialGradient(0, 0, 0, 0, 0, 100);
      rg.addColorStop(0, rgba(cols[i], 0.32 * I)); rg.addColorStop(0.5, rgba(cols[i], 0.12 * I)); rg.addColorStop(1, rgba(cols[i], 0));
      ax.fillStyle = rg; ax.fillRect(-100, -100, 200, 200); ax.restore();
    }
    if (I > 0.5) {   // aurora curtains
      for (var x = 0; x < w; x += 2) {
        var k = Math.sin(x * 0.05 + tt * 0.4) * 0.5 + Math.sin(x * 0.013 - tt * 0.2) * 0.5; if (k < 0.1) continue;
        var top = h * (0.14 + 0.08 * Math.sin(x * 0.02 + tt * 0.3)), len = h * (0.25 + 0.2 * k), cc = mix(S.cur.p, S.cur.h, (Math.sin(x * 0.03 + tt * 0.2) + 1) / 2);
        var lg = ax.createLinearGradient(0, top, 0, top + len);
        lg.addColorStop(0, rgba(cc, 0)); lg.addColorStop(0.3, rgba(cc, 0.16 * k * (I - 0.4))); lg.addColorStop(1, rgba(cc, 0));
        ax.fillStyle = lg; ax.fillRect(x, top, 2, len);
      }
    }
  }

  /* a glowing bird; near the left/right edge a second copy shows on the other side, so a bird flying
   * through the seam (end of the bar) fades out on one side and in on the other */
  function glow(x, y, r, col, core, alpha) {
    var g = cx.createRadialGradient(x, y, 0, x, y, r * 2.4);
    g.addColorStop(0, rgba(core, alpha)); g.addColorStop(0.18, rgba(col, 0.75 * alpha)); g.addColorStop(0.5, rgba(col, 0.16 * alpha)); g.addColorStop(1, rgba(col, 0));
    cx.fillStyle = g; cx.fillRect(x - r * 2.4, y - r * 2.4, r * 4.8, r * 4.8);
  }
  function wrapCopies(x, r, fn) {
    var left = reg.x, right = reg.x + reg.w, R = r * 2.4;
    fn(x, 1);
    if (x - left < R) fn(x + reg.w, Math.max(0, 1 - (x + reg.w - right) / R));
    if (right - x < R) fn(x - reg.w, Math.max(0, 1 - (left - (x - reg.w)) / R));
  }

  S.draw = function (view, dt, t) {
    var st = view.state, T = M.PAL[view.name], k = Math.min(1, dt / 1.1);
    ['p', 's', 'h', 'g'].forEach(function (key) { S.cur[key] = mix(S.cur[key], hex(T[key]), k); });
    drawAurora(t, dt, st);
    cx.setTransform(dpr, 0, 0, dpr, 0, 0); cx.clearRect(0, 0, W, H);
    if (shake > 0) { cx.translate((Math.random() - 0.5) * 4 * shake, (Math.random() - 0.5) * 4 * shake); shake *= Math.exp(-dt * 6); if (shake < 0.02) shake = 0; }
    cx.globalCompositeOperation = 'lighter';
    for (var n = 0; n < twinkles.length; n++) {
      var s = twinkles[n], a = S.reduced ? 0.35 : 0.25 + 0.25 * Math.sin(t * s.f + s.ph);
      cx.fillStyle = 'rgba(230,236,255,' + a + ')'; cx.fillRect(s.x, s.y, s.s, s.s);
    }

    /* latitude lines: every note the flock may sing right now (Harmony decides), roots brighter */
    var base = M.baseMidi(), spanH = reg.h / M.C.NOTE_SPAN;
    cx.font = '600 10px -apple-system,BlinkMacSystemFont,sans-serif'; cx.textAlign = 'left'; cx.textBaseline = 'middle';
    for (var sm = 0; sm < M.C.NOTE_SPAN; sm++) {
      if (!M.allowed(sm)) continue;
      var y = S.Y(M.yOfNote(sm)), isRoot = sm % 12 === 0;
      cx.strokeStyle = isRoot ? rgba(S.cur.p, 0.24) : 'rgba(160,180,255,.06)';
      cx.lineWidth = 1; cx.setLineDash(isRoot ? [] : [2, 6]);
      cx.beginPath(); cx.moveTo(reg.x - 10, y); cx.lineTo(reg.x + reg.w + 10, y); cx.stroke();
      if (isRoot || spanH > 9) { cx.fillStyle = isRoot ? rgba(S.cur.h, 0.8) : 'rgba(163,174,211,.4)'; cx.fillText(M.midiName(base + sm), reg.x + reg.w + 16, y); }
    }
    cx.setLineDash([]);
    /* beat ticks along the bottom: 16 steps, a longer mark on each beat */
    for (var b = 0; b < view.steps; b++) {
      var bx = S.X(b / view.steps), big = b % 4 === 0;
      cx.fillStyle = big ? 'rgba(200,210,255,.22)' : 'rgba(200,210,255,.09)';
      cx.fillRect(bx, reg.y + reg.h + 8, 1, big ? 8 : 4);
    }

    /* the dawn line with its afterglow trailing to the left (wrapping round) */
    var dx = S.X(view.phase), glowW = Math.min(140, reg.w * 0.16);
    var dcol = mix(DAWN, S.cur.h, 0.35);
    function afterglow(right) {           // a soft band that fades out to the left of x = right
      var N = 14, sw = glowW / N;           // drawn as thin strips of plain colour (no gradient box edges)
      for (var g = 0; g < N; g++) {
        var x1 = right - glowW + g * sw, L0 = Math.max(reg.x, x1), R0 = Math.min(reg.x + reg.w, x1 + sw + 0.5);
        if (R0 <= L0) continue;
        cx.fillStyle = rgba(dcol, 0.075 * Math.pow((g + 1) / N, 2));
        cx.fillRect(L0, reg.y - 20, R0 - L0, reg.h + 40);
      }
    }
    afterglow(dx);
    if (dx - glowW < reg.x) afterglow(dx + reg.w);   // the part that wrapped round to the right side
    var lg = cx.createLinearGradient(0, reg.y - 30, 0, reg.y + reg.h + 20);
    lg.addColorStop(0, rgba(dcol, 0)); lg.addColorStop(0.2, rgba(dcol, 0.55)); lg.addColorStop(0.85, rgba(dcol, 0.3)); lg.addColorStop(1, rgba(dcol, 0));
    cx.fillStyle = lg; cx.fillRect(dx - 0.75, reg.y - 30, 1.5, reg.h + 50);

    /* memory slots and the constellation: birds with homes, joined left to right */
    var cA = st === 2 ? 1 : st === 1 ? 0.3 + 0.4 * view.lock : 0;
    var stars = [];
    for (var kk = 0; kk < view.steps; kk++) {
      var m = view.mem[kk];
      slotGlow[kk] *= Math.exp(-dt * 4);
      if (!m.on) continue;
      var owned = m.owner >= 0 && view.birds[m.owner].alive && view.birds[m.owner].home === kk;
      var px = S.X(kk / view.steps), py = S.Y(m.y);
      if (owned) stars.push([px, py, kk, m]);
      else { cx.strokeStyle = rgba(S.cur.h, 0.1); cx.lineWidth = 1; cx.beginPath(); cx.arc(px, py, 4, 0, 7); cx.stroke(); }
    }
    if (cA > 0 && stars.length) {
      cx.lineWidth = 1.2; cx.strokeStyle = rgba(S.cur.h, 0.5 * cA);
      cx.beginPath();
      stars.forEach(function (s, i) { if (i) cx.lineTo(s[0], s[1]); else cx.moveTo(s[0], s[1]); });
      cx.stroke();
      stars.forEach(function (s) {
        var gl = slotGlow[s[2]], r = 9 + 16 * gl, al = cA * (s[3].gen > 0 ? 0.65 : 1);
        var g = cx.createRadialGradient(s[0], s[1], 0, s[0], s[1], r * 2.2);
        g.addColorStop(0, rgba(S.cur.h, 0.85 * al)); g.addColorStop(0.25, rgba(S.cur.p, 0.35 * al)); g.addColorStop(1, rgba(S.cur.p, 0));
        cx.fillStyle = g; cx.fillRect(s[0] - r * 2.2, s[1] - r * 2.2, r * 4.4, r * 4.4);
        cx.strokeStyle = rgba(S.cur.h, 0.7 * al); cx.lineWidth = 1; var l = 5 + 13 * gl;
        cx.beginPath(); cx.moveTo(s[0] - l, s[1]); cx.lineTo(s[0] + l, s[1]); cx.moveTo(s[0], s[1] - l); cx.lineTo(s[0], s[1] + l); cx.stroke();
      });
    } else if (stars.length) {
      stars.forEach(function (s) { cx.strokeStyle = rgba(S.cur.h, 0.16); cx.lineWidth = 1; cx.beginPath(); cx.arc(s[0], s[1], 5, 0, 7); cx.stroke(); });
    }

    /* birds and their trails */
    var TL = S.reduced ? 6 : [28, 22, 10, 16][st];
    for (var i = 0; i < view.birds.length; i++) {
      var vb = view.birds[i], tr = trails[i];
      flash[i] *= Math.exp(-dt * 5);
      if (!vb.alive) { tr.length = 0; lastGen[i] = -1; continue; }
      if (lastGen[i] !== vb.gen) { tr.length = 0; lastGen[i] = vb.gen; }   // a new bird in this seat
      var x = S.X(vb.x), y2 = S.Y(vb.y);
      tr.push(x, y2); while (tr.length > TL * 2) tr.splice(0, 2);
      var baseC = st === 2 ? mix(S.cur.p, S.cur.h, (i % 3) / 3) : mix(S.cur.p, S.cur.s, (i / 11) * 0.8);
      if (vb.gen > 0) baseC = mix(baseC, S.cur.h, 0.45);
      var col = mix(baseC, S.cur.h, flash[i] * 0.7), cnt = tr.length / 2;
      cx.lineCap = 'round';
      for (var j = 1; j < cnt; j++) {
        if (Math.abs(tr[j * 2] - tr[j * 2 - 2]) > reg.w / 2) continue;   // the trail crossed the seam: no line across the sky
        var aa = j / cnt; cx.strokeStyle = rgba(col, aa * aa * 0.55); cx.lineWidth = 0.5 + aa * 2.2 * (0.6 + vb.mass * 0.12);
        cx.beginPath(); cx.moveTo(tr[j * 2 - 2], tr[j * 2 - 1]); cx.lineTo(tr[j * 2], tr[j * 2 + 1]); cx.stroke();
      }
      if (vb.home >= 0 && view.mem[vb.home] && view.mem[vb.home].on && st === 1) {   // a faint tether to its home while flocking
        var hx = S.X(vb.home / view.steps), hy = S.Y(view.mem[vb.home].y);
        if (Math.abs(hx - x) < reg.w / 2) { cx.strokeStyle = rgba(S.cur.h, 0.1); cx.lineWidth = 1; cx.beginPath(); cx.moveTo(x, y2); cx.lineTo(hx, hy); cx.stroke(); }
      }
      var r = (vb.gen > 0 ? 3.5 : 5 + vb.mass * 0.9) * (1 + flash[i] * 1.4);
      var core = mix(col, [255, 255, 255], 0.6 + flash[i] * 0.4);
      wrapCopies(x, r, function (X, al) { if (al > 0.01) glow(X, y2, r, col, core, al); });
    }

    ripples = ripples.filter(function (p) {
      p.life -= dt * (S.reduced ? 3 : 2.2); if (p.life <= 0) return false; if (!S.reduced) p.r += dt * 90;
      cx.strokeStyle = rgba(p.c, p.life * 0.7); cx.lineWidth = p.w; cx.beginPath(); cx.arc(p.x, p.y, S.reduced ? 10 : p.r, 0, 7); cx.stroke(); return true;
    });
    sparks = sparks.filter(function (s) {
      s.life -= dt / s.d; if (s.life <= 0) return false; s.vy += 180 * dt; s.vx *= Math.exp(-dt * 1.6); s.vy *= Math.exp(-dt * 1.6);
      var ox = s.x, oy = s.y; s.x += s.vx * dt; s.y += s.vy * dt;
      cx.strokeStyle = rgba(s.c, s.life); cx.lineWidth = 1.6 * s.life + 0.4; cx.beginPath(); cx.moveTo(ox, oy); cx.lineTo(s.x, s.y); cx.stroke(); return true;
    });
    if (M.hold) {   // REC held: a quiet gold frame round the sky
      cx.strokeStyle = 'rgba(255,214,107,.22)'; cx.lineWidth = 1; cx.setLineDash([3, 5]);
      cx.strokeRect(reg.x - 14, reg.y - 26, reg.w + 28, reg.h + 46); cx.setLineDash([]);
    }
    cx.globalCompositeOperation = 'source-over';
  };
  addEventListener('resize', S.resize);
})();
