/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 * Copyright (C) 2026 Mark Gutierrez.
 *
 * Murmuration 2, browser version: the night sky behind the page (stars drawn once per resize; costs nothing per frame).
 */
(function () {
  'use strict';
  var cv = document.getElementById('stars'); if (!cv) return;
  var x = cv.getContext('2d');
  function draw() {
    var dpr = Math.min(2, window.devicePixelRatio || 1), W = document.documentElement.scrollWidth, H = Math.max(innerHeight, document.documentElement.scrollHeight);
    cv.width = W * dpr; cv.height = H * dpr; cv.style.width = W + 'px'; cv.style.height = H + 'px';
    x.setTransform(dpr, 0, 0, dpr, 0, 0); x.clearRect(0, 0, W, H);
    var s = 9; var r = function () { s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; };
    for (var i = 0; i < W * H / 3000; i++) {
      var px = r() * W, py = r() * H, sz = r() * r() * 1.6 + 0.2, a = 0.12 + r() * 0.5;
      x.fillStyle = 'rgba(' + (200 + r() * 55 | 0) + ',' + (210 + r() * 45 | 0) + ',255,' + a.toFixed(2) + ')';
      x.beginPath(); x.arc(px, py, sz, 0, 7); x.fill();
    }
    for (i = 0; i < 12; i++) {
      var X = r() * W, Y = r() * H, l = 4 + r() * 7, g = x.createRadialGradient(X, Y, 0, X, Y, l);
      g.addColorStop(0, 'rgba(220,230,255,.7)'); g.addColorStop(1, 'rgba(220,230,255,0)');
      x.fillStyle = g; x.fillRect(X - l, Y - l, l * 2, l * 2);
      x.strokeStyle = 'rgba(220,230,255,.3)'; x.lineWidth = 0.6; x.beginPath(); x.moveTo(X - l, Y); x.lineTo(X + l, Y); x.moveTo(X, Y - l); x.lineTo(X, Y + l); x.stroke();
    }
  }
  var t = null; addEventListener('resize', function () { clearTimeout(t); t = setTimeout(draw, 150); });
  draw();
})();
