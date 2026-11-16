# v2 browser MVP: progress log (branch v2-browser, worktree /Users/mgworkm4/Documents/murm-wt/browser)

One line per step, newest last. Spec: plan/v2-bounce.md ("The browser MVP"). Files: ui/v2/.

- 2026-11-16 09:04 set up worktree from origin/v2-bounce; read the spec, v1 mockup and Mighty Arp's pages (SPEC.md). bounce.js not pushed yet on v2-engine. Next: synth.js (WebAudio, 8 voices, 8 presets), then the page.
- 2026-11-16 09:09 done: ui/v2/synth.js (8 voices, 24 dB filter + env, LFO incl. S&H/drift/PWM, 2-op FM tone + strike, chorus, ping-pong delay, reverb + shimmer, 8 sounds; WARM PLUCK default). Next: merge origin/v2-engine, then the page.
- 2026-11-16 09:19 done: merged real bounce.js (engine 1f0c597), ui/v2/screen.js. Next: panel.js (drawn FM-1), app.js, index.html, style.css.
- 2026-11-16 09:25 done: FIRST PLAYABLE PAGE pushed: ui/v2/index.html (drawn FM-1 + bounce screen, HOME/HOME again knobs, SIDES, synth tabs, sound/scale/octave/tempo, SHAKE, PLAY, keys). tests/smoke.mjs 31/31 pass (fake DOM + fake WebAudio). Next: look at it in a real browser if possible, polish.
- 2026-11-16 09:52 done: real WebKit render works (Playwright copy in /tmp patched for an older WebKit build; headless Chrome is blocked by the sandbox). Page renders with no errors, audio runs. Offline render per sound: levels evened (all -22 dB RMS +-1, no clipping, no DC). Next: brightness check, visual polish.
- 2026-11-16 09:53 done: brightness check per sound (soft vs hard hit, WebKit offline render): hard hits now clearly brighter on all 8; levels still within 2 dB. Next: visual polish (screenshots of pages, smaller window).
- 2026-11-16 09:54 done: labels fit at 1280x800 (screenshots in WebKit), VOL label. Engine 1f0c597 is merged. Smoke 31/31. Status: MVP done; left: no real-ear listening by me (levels/brightness measured only), FM-1 drawn black keys use v1's real layout.
