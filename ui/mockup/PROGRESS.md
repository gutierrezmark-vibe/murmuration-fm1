# Murmuration browser version: progress log

One line per step (newest last). Backups of the old mockup: *.backup-20261113-082846.*

- 08:28 backed up the old mockup files and emulator/serve.py
- found the old right-edge bunching: the old wind field pointed right on average (cos of an angle centred on 0, mean about +0.2) and the edge was a hard clamp at x=1 that kept the speed, so birds piled up there. The real engine wraps time instead.
- found: with the exact preset values only Heron ever locks (Settle must be above about 60, F_LOCK=0.60); Starling/Fireflies stay in Wander/Flock. Wall chirps (EV_CHIRP) are rare: 0 to 30 per 10 minutes.
- 08:32 engine.js rewritten as a thin bridge to the real engine (look-ahead scheduler at 1 kHz, flock snapshots for drawing, presets, Hold emulation, Ground and Wingbeats logic)
- 08:35 audio.js rewritten: FM Voice (Glass/Choir/Bell, algorithm, ratio, brightness, attack, release, detune, Mood link), Layers (Flock, Ground drone/bass, Wingbeats), Effects (Sky plate, Echo synced, Shimmer octave-up, Gust); voice cap about 12
- 08:48 sky.js rewritten: draws the engine's real birds (x = time, wraps round with fading copies at the seam, y = pitch), dawn line at e.phase, latitude lines from Harmony, constellation from birds with homes, state colours
- 08:50 panel.js rewritten: agreed knob names on the FM-1 drawing, button roles (tap FX = Effects, hold FX = Scatter, HOME = Sky, ARP = Birds, ENV/LFO = Voice, EDIT = Layers, REC = Hold, SEQ = next preset, GLO = shift), LCD per design Part 5 (header + badge, mini sky, 16 motif bars, lock bar, knob pop-up)
- 08:53 index.html + ui.js rewritten: agreed names everywhere, presets row (Starling/Heron/Fireflies), 4 hero knobs + Harmony/Birds/Altitude/Spin/Seed, pages Sky/Birds/Voice/Layers/Effects, Hold, Scatter!, Play/Stop, keyboard (Q..P notes in scale, Space, S, H, N, M, Z, 1-3), Real firmware toggle when served over http
- 08:54 style.css rewritten: frosted-glass tabs, sliders, segmented buttons, preset cards, 16-step ribbon, two knob groups
- 08:55 wrote ui/mockup/tests/smoke.mjs (real engine + bridge + sound with a fake AudioContext, 10 simulated minutes per preset)
- 08:56 smoke test passes (all checks); note: only Heron reaches all 4 states with the presets as written
- 08:57 smoke test now also runs sky.js/panel.js/ui.js in a fake DOM (every button, knob, page, preset, 9000+ frames): passes. Headless Chrome is blocked by the sandbox, so no real render here.
- 08:57 removed the last old-name wording (caption 'drift')
- 09:10 emulator/serve.py: also serves ui/ at /ui/ and research/generative-lab/ at /research/generative-lab/ (folder-safe), prints the Murmuration URL; parses on /usr/bin/python3; path mapping tested
- 09:10 final pass: smoke test all PASS (1 note: only Heron reaches Motif with the presets as written); no old control names left in the page; live server and headless Chrome can't run in this sandbox (sockets blocked). Done.
- 09:13 lead's Safari screenshot (1579 wide, about 720 tall page): motif caption hits PRESETS, FM-1 note drawn over the panel, Fireflies card clipped, a hard-edged box behind the dawn line. Backed up style.css, sky.js, index.html, ui.js as *.backup-20261113-091309.*
- 09:13 index.html/ui.js: FM-1 note removed from under the drawn panel (now a tooltip; shown only in Real firmware mode), shorter Motif caption
- 09:14 style.css: page is at least 760 px tall and scrolls below that (panels now inside the page, not pinned to the window); bottom band 232 px (204 px under 880 px tall) with separate rows for the motif ribbon and presets/knobs; LCD sized from the page height so LCD + panel drawing fit; sky.js measures the page and draws the dawn afterglow as soft strips. Smoke test passes.
