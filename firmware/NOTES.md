# Firmware progress log (Murmur)

## v3: Murmuration 3, ORRERY (20 Nov 2026, branch v3-fw)
Spec: `plan/v3-orrery.md`. Logs: `plan/v3-log-fw.md` (this), `v3-log-composer.md`, `v3-log-sound.md`, `v3-log-screen.md`.
v2 (BOUNCE) is below; it is still in the firmware (PLAY).

**What it is**: a tiny solar system on the screen that plays a whole piece by itself. The SUN holds a voice-led chord
that moves, up to 5 PLANETS sing chord tones in polyrhythms, the MOON plays bass, COMETS carry melodies that develop,
drums come and go as the form builds (DAWN, DRIFT, ORBIT, ASCENT, ZENITH, AFTERGLOW); when the planets line up (or on
REC) it FLARES. Eight worlds (NEBULA, PULSAR, AURORA, ECLIPSE, TIDES, SOLSTICE, QUASAR, VOID), each its own harmony,
tempo, sounds and sky.

**Who made what**: composer `app/orrery/` (orrery.c, worlds.c), multi-part sound `app/dsp/engine.c` +
`worlds_sound.c` (+ worlds_data.h, a const table in flash), screen `app/orrery_screen.c` (included into app.c), and
the integration in `app/app.c` (this branch): the ORRERY mode, controls, saves, MIDI, tests, CI.

**Controls (ORRERY)**: HOME = ENERGY, TENSION, MOTION, SPACE; HOME again = PLANETS, DRUMS, COMETS, FORM (the knob row
shows while a knob moves). ALGORITHM = WORLD (a title card; the music takes over at the next bar). SELECT = tempo.
ARP = the next PART (SUN, PLANETS, MOON, COMET, DRUMS; a card shows it). ENV, LFO, EDIT, SEL then edit that part's
sound; PRESETS gives the part a factory sound. FX = the shared effects. REC = ALIGN (2 bars, then a flare). Keys:
hold 2+ = the system follows your chord; a short tune (notes within 1.5 s) = it becomes the theme and the planets
canon it; one tap = the key centre. OCT-/+ = register. SAVE (on HOME) = world, knobs, the parts' sounds.
PLAY = ORRERY -> BOUNCE -> KEYS (ARP and SEQ stay in the code for Mighty Arp's tests, not on PLAY). Boots in ORRERY.

**How it is wired (app.c)**: each render block the knobs go to the composer (`orr_set`), it runs its clock over the
block (`orr_advance`), its events are played at their exact sample (NOTE -> `eng_note_on_part` with pan, OFF ->
`eng_note_off_part`, DRUM -> `eng_drum`), its macros go to `eng_macros` (flare, tension) and its section energy and
SPACE swell drive the world's sounds (`ws_part`, `ws_fx`). Each part plays exactly its world's sound; a knob the player
turns takes over just that setting (the knobs show the world's sound as near as they can). The selected part's sound
lives where Mighty Arp's pages expect it, so every synth page works unchanged. MIDI clock in drives the composer.
USB MIDI out: SUN, PLANETS, MOON, COMET on channels 1-4, drums on 10 (General MIDI notes).

**Saves**: tag MUR3 / user bank MUU3 (a v1, v2 or Mighty Arp save is never misread: it loads as new). 9 new knobs
(75), the selected part, the 5 parts' sounds, the world.

**Room on the chip**: image 370728 B; RAM .data+.bss 96528 of 98304 B (tight: 1.8 KB left); pool 331220 of 344064 B.
To fit: the screen canvas is 240 x 120 (was 240 x 144; the bounce sky and the splash drawn to fit, the orrery screen in
two 60-row halves), the knob maps and the engine's buffers in the pool, one shared 3.8 KB scratch buffer.

**CI**: run 44791789575 (latest; the demo and emulator numbers are from run 44789936571 on df9348c, the same code but for notes and the description) green: device build plus all 27 tests (Mighty Arp's 19 with MURMUR_MA_TESTS=1,
v2's 2 with =2, the bounce engine, the sound harness, the composer's own test, and ORRERY's: `app/tests/orrery.txt`
(boots into ORRERY and plays within 2 s, HOME 2, a world change, REC -> a flare, SAVE + reboot keeps world and knobs,
PLAY round), `orrery_keys.txt` (a held chord, a tune -> canon), `orrery_parts.txt` (ARP + ENV attack change one part
only, LFO, PRESETS, a world change resets the parts)). Pre-release `dev-v3-fw` (murmur.fwsc, screens.zip, gen.zip).

**Emulator** (listen.mjs, 240 MHz; scripts in `tests/emu/`): `check.txt` 100 s PASS, sound 100/100 s from second 1;
REC at 20 s -> flare at 23 s (about 8 dB louder, the screen blazes); the held chord shows HELD CHORD, the tune TUNE
then CANON; NEBULA, PULSAR, AURORA, ECLIPSE each look and sound different; ARP + ENV edit the PLANETS.

**CPU** (GLOBAL page, ENERGY 100, SPACE 100, through a REC flare; now / peak): NEBULA 48/55, PULSAR 59/60, AURORA
46/51, ECLIPSE 54/56, TIDES 46/52, SOLSTICE 47/54, QUASAR 47/55, VOID 46/54. Two cores, no drops. Read straight after
the orrery screen drew through a flare: the same (the screen runs outside the audio's share). Under 70 %. The orrery
screen draws about 20 frames a second in the emulator. Real FM-1 to confirm.

**Listen / look**: `docs/audio/v3-demo.wav` (160 s: NEBULA with a held Dm7, PULSAR with a REC flare at 70 s, AURORA
with a played tune -> canon; also on the Desktop as "Murmuration 3 ORRERY demo.wav"). Screenshots `docs/img/v3-*.png`
(calm, busy, flare, chord, canon, each world, world-card, part, env, home2, cpu).

**Try it**: `gh release download dev-v3-fw -R gutierrezmark-vibe/murmuration-fm1 -p murmur.fwsc -D /tmp/v3fw --clobber`,
then `node emulator/tools/listen.mjs /tmp/v3fw/murmur.fwsc --mhz 240 --seconds 100 --script
firmware/tests/emu/check.txt --out /tmp/run` (or copy murmur.fwsc into emulator/my-firmware/ and open the emulator).

**Choices made (for Mark)**: PLAY skips ARP and SEQ (spec: ORRERY -> BOUNCE -> KEYS). The DRUMS part has no synth voices:
its SOUND page TONE, STRIKE (drive), DETUNE (tune) and ENV's DECAY move the world's kit; PRESETS on DRUMS does nothing.
A world change gives every part its new world's sound (your part edits are for the world you are in). BOUNCE and KEYS
play the part selected in ORRERY. App messages (SAVED etc.) are spoken but not drawn over the orrery (its own cards are).

**Known issues**: RAM is nearly full (1.8 KB): anything new needs room found first. TIDES, SOLSTICE, QUASAR, VOID are
playable but less tuned than the first four (composer's note). The emulator's timing is a model: CPU and frame rate to
be checked on a real FM-1. Not flashed to any device.


## v2: Murmuration 2, bouncing notes (16 Nov 2026, branch v2-fw)
Spec: `plan/v2-bounce.md`. Step-by-step log: `plan/v2-log-fw.md`. v1 (the flock, on AMB-1) is below and at tag `v1-flock`.

**What was done**
- `firmware/` is now **Mighty Arp** (Nick Culbertson, b8a89b7, MPL-2.0) on fm1-base **b0976f2** (felucca-bsp 5b0879b).
  Its release.yml is kept as `tools/upstream/release.yml`. v1's NOTES.md and docs/ kept as history.
- Identity: Murmur / Murmuration, id FM-1_6876, USB "Murmuration", APP_NAME MURMUR, credits per the spec, saves tagged
  **MUR2** (user bank MUU2): a v1 or Mighty Arp save is never misread. Splash: `tools/make_splash.py` (night sky,
  pentagon, balls, MURMUR); `build.sh` remakes `app/splash.h` each build (Pillow), CI posts splash.png.
- Night-sky palette in `theme()`: navy ground, sky-blue labels, warm gold values, pale gold "now", soft violet dim.
- Bounce engine (`app/bounce/`, from branch v2-engine 1f0c597) in the build (fm1.toml o2 + include). The JieLi
  toolchain has no math.h, so `app/device_inc/math.h` (device only) maps sinf/cosf/sqrtf/powf onto fastmath.
- **BOUNCE mode** (app.c): PLAY = BOUNCE -> ARP -> SEQ -> KEYS, boots in BOUNCE and plays at once. The engine steps
  at 1 kHz inside the render (each millisecond falls on its sample); its notes go through the arp's `play()` (the
  voices, USB MIDI out, the screen's notes). QUANTIZE's grid comes from Mighty Arp's clock (tempo or MIDI clock in).
  Keys and MIDI notes drop key balls; REC = SHAKE; SAVE tapped on the bounce screen saves, held 0.8 s clears the key
  balls; ALGO = SIDES; SELECT = tempo; PRESETS = sound; OCT-/+ = base octave; KEY/SCALE are Mighty Arp's (CHORDS
  page). HOME: BOUNCE (GRAVITY, SPIN, BOUNCE, BALLS) -> BOUNCE 2 (SIZE, WIND, LENGTH, QUANTIZE) -> SOUNDS. 9 new
  knobs, saved with the rest.
- Bounce screen: state line (BOUNCE, sound, BPM with QUANTIZE, scale); a 240x144 sky at ~30 fps (stars, the shape's
  walls flashing gold with their note name, glowing balls with trails, key balls in cool colours, a violet flash on
  SHAKE); Mighty Arp's knob row. Other pages: Mighty Arp's layout in the new colours; the state line shows SCALE and
  SIDES in BOUNCE.
- Default sound **SAW PLUCK** (level x1.4), 96 BPM, D Dorian, delay 22 % / reverb 35 %, bounce defaults per the spec.
  Compared in the emulator (6 s each, loudness / brightness): SAW PLUCK -33 dB / 354 Hz zero crossings (warmest),
  NYLON -28 / 401, HARP -26 / 363, PULSE PLUCK -34 / 692, WURLY -28 / 587, DYNO EP -27 / 610.
- Tests: Mighty Arp's 20 scripts run with `MURMUR_MA_TESTS=1` (its defaults, ARP first; host only), plus
  `tests/host/bounce_test.sh` (the engine), `app/tests/bounce.txt` (plays alone within 5 s, a key ball sings its
  note, REC shakes, the knobs, SAVE + reboot keeps the bounce settings, held SAVE, PLAY round) and
  `app/tests/bounce_env.txt` (ENV attack 0 -> 100: peak -24 -> -54 dBFS; LFO page reaches the engine).

**CI**: run 43901574143 on 75211c2 green (all tests); image 277380 B, RAM .data+.bss 81784 of 98304 B.
Pre-release `dev-v2-fw` (murmur.fwsc, screens.zip, splash.png).

**Emulator** (listen.mjs, 240 MHz): boots MURMUR -> bounce screen, sound 34/34 s with no input; a key ball, SHAKE and
an ENV attack change all show and are heard (attack max: -30 -> -45 dB). Screenshots: `docs/img/v2-splash.png`,
`v2-bounce.png`, `v2-bounce2.png` (host), `v2-keyball.png`, `v2-shake.png`, `v2-env.png`, `v2-cpu-*.png`.

**CPU** (GLOBAL page readout, emulator): defaults 18 % (peak 22 %); busiest (8 balls, BOUNCE 100, SAW STRINGS,
reverb 95 % / 15 s with shimmer 80 %) **60 % (peak 61 %)**, no drops. Under the 70 % rule; real FM-1 to confirm.

**Try it**: `gh release download dev-v2-fw -R gutierrezmark-vibe/murmuration-fm1 -D /tmp/v2fw --clobber`, then
`node emulator/tools/listen.mjs /tmp/v2fw/murmur.fwsc --mhz 240 --seconds 20 --out /tmp/run` (or copy murmur.fwsc
into emulator/my-firmware/ and open the emulator).

**Choices made (for Mark)**: SCL and SEL are the same button: on the bounce screen it is "next scale", on other pages
Mighty Arp's SOUND/VOICE page. HOME's third press is the SOUNDS list. "Hold SAVE" = clear key balls (Mighty Arp had
no hold). No pan per note (the engine has none). Only Mighty Arp's 5 scales.

## v1 (Murmur, forked from AMB-1)

## 13 Nov 2026
- Step A
  - AMB-1 (charlesvestal/fm1-amb da0047d) copied into firmware/; exact match checked with diff.
  - fm1-base submodule pinned to 3ae2a65 (AMB-1's pin; the earlier commit had c8e0599 by mistake). felucca-bsp at f878800, as fm1-base links.
  - Renamed: fm1.toml name "Murmur" -> murmur.fwsc, title "Murmuration", id_prefix FM-1_6876 (unused on the Hub), USB names, APP_NAME "MURMUR", firmware.json, test paths.
  - Backup before rename: backups/firmware-before-rename.backup-20261113-072900.tgz
  - CI: .github/workflows/firmware.yml builds on every push (artifact "murmur-fwsc"). Not the shared fm1-build workflow: its attestation step fails on private personal repos. Use fm1-build@v1 for public releases later.
  - Local builds blocked: PyPI (Pillow), pkgman.jieliapp.com, gitee.com. Host build needs Pillow too.
- Step A DONE. CI run 43434596725 green in 1m21s: image 120940 B, RAM 44900 of 98304 B, all AMB-1 tests pass (emu/app web tests skipped: no emcc).
  - Artifact downloads are blocked here (blob.core.windows.net 403), so CI also posts to a rolling private pre-release "dev": `gh release download dev -R gutierrezmark-vibe/murmuration-fm1 -D /tmp/murmur-dl`.
  - Emulator: listen.mjs @240 MHz, 20 s: PASS, sound 20/20 s, MURMUR splash, AMB-1 garden screen.
  - CPU baseline (AMB-1 sound, Garden piece, Setup page "CPU" readout, emulator): 25%.
- Step B DONE (13 Nov, commits f9e8972 .. latest).
  - app/murmur/murmur.{c,h}: the C engine, byte-for-byte the JS twin (tests/host/murmur_compare.sh: 8 runs, ~24.9k events,
    all 4 states, PASS; also a self-test and a scan that the only 64-bit multiply is in the noinline mul_shr).
    1220 B of state; host ~120 ns/tick. Spec-vs-JS differences: app/murmur/PORT-LOG.md (the JS wins).
  - Scales 8 Phrygian, 9 Mixolydian appended to both engines, so every AMB-1 mode has its own.
  - Wiring (app/dsp/amb.c, "the flock" section): ticked at 1 kHz from the render, each note rings an AMB-1 bell at its
    exact sample (bird % 4 = which bell colour/pan); AMB-1's loops no longer ring; pad, bass, pulse, echo, plate as AMB-1.
    NBELL 6 -> 8. Bell register = flock note + 12 (+12 x Bell oct). Chirps: an octave up, half as loud.
    Tempo = Spin, Root = root, pool -> the nearest mode -> scale. A new piece (regrow) = a new flock.
  - Pages: Sky (HOME) Settle/Slip/Grow/Wind; Birds (ARP) Level/Birds/Altitude/Harmony; Tide (SELECT only)
    Evolve/Motion/Drift/Bell tone; others as AMB-1. Hold FX = Scatter (tap FX = Space). HOME+SELECT = tempo.
  - Screen: a night-sky panel in the garden's place: dawn line, birds (glow when they sing), constellation lines
    between homed birds in Flock/Motif, state name.
  - Saves: own tag "MUR1", format 5 (an AMB-1 save on the same FM-1 is never misread).
  - Tests: new scenario tests/scenarios/flock.amb (sings, settles, hold-FX scatters); AMB-1's scenarios updated for
    the page changes; murmur-vs-js in run_tests.sh.
  - Emulator (listen.mjs @240 MHz): plays, Wander -> Flock -> Motif -> Scatter seen on screen.
  - CPU (Setup page readout, emulator): AMB-1 alone 25%; Murmur defaults 36%; stress (8 birds, Grow 100, tempo 120)
    38-40%. Under the 70% rule. Real hardware still to confirm (the emulator's timing is a model).
  - Not done yet: ALGORITHM = Birds, SELECT = Harmony, PRESETS = Seed, GLO+K1 = Altitude (the agreed panel map; AMB-1's
    SELECT/ALGO/PRESETS meanings kept for now); the flock ignores keys' custom pools (nearest mode instead);
    MIDI clock in drives AMB-1's grid but not the flock; Ground/Wingbeats layers; Mood link.

## Open items (flock-features)
- 1 Presets: PRESETS = 8 presets (Starling, Heron, Fireflies + Nightjar, Skylark, Swift, Owl, Aurora; plan/presets.md), each with flock values, AMB-1 layers and its own seed (new param P_SEED: a preset change or SAVE-held reset grows the same flock). Save format 6; a format-5 save keeps only Tune, MIDI out, Lights. Messages say PRESET. Tests: pieces.amb, migrate.amb rewritten; amb_test checks every recipe.
- 2 Panel map: ALGORITHM = Birds, SELECT = Harmony (HOME + SELECT = tempo kept; GLO + KNOB2 not used), GLO held + KNOB1 = Altitude, SCL = next scale (AMB-1's modes, round; it has a help card now), PRESETS = presets. Page stepping left SELECT: the page buttons stay; Tide = HOME pressed again on the Sky page (HOME lit there). REC = hold the motif (en_hold; engine part in item 4; REC lit while held; FX-held Scatter refused while held: "MOTIF HELD, REC LETS GO"); AMB-1's freeze moved to HOME + REC. Help cards, messages (SCALE, BIRDS, HARMONY, ALTITUDE, MOTIF HELD / LET GO), screen-reader words (SCL = scale) updated. New scenario panel.amb.
- 3 Custom key scales: engine param MP_MASK / P_MASK (id 11, JS + C, additive: default 0xFFF = the scale's own weights, so the old runs are byte-identical; checked against saved outputs). Allowed = in the mask AND past the Harmony threshold, the root always in; a note the scale lacks (weight <= 32) that the player put in counts as weight 96 (comes in at Harmony >= ~72%). amb.c passes the pool as the mask (scale = nearest mode as before). Compare: 2 new 20-min mask runs, PASS (10 runs, 29.8k events); self-test checks only the mask's notes sing. Scenario keyscale.amb: D Dorian + F# - B: the flock sang exactly those 7 notes. JS backups *.backup-20261113-085544.js.
- 4 Hold motif: engine param MP_HOLD / P_HOLD (id 12, JS + C, default off). Held: no scatter (random or Scatter!), the slots sounding when REC was pressed are never forgotten or overwritten (a bird leaving keeps its note in the tune), no new notes are written into memory; hatchlings still grow and fly off (their own slots come and go). REC wires to it (amb.c flock_hold); a new preset lets go. Compare: hold runs x2 + random sweep C over all controls incl. mask and hold, PASS (13 runs, 36.6k events; old runs byte-identical); self-test checks held notes survive Slip max + Scatter! + birds leaving. Scenario hold.amb (Heron: held 60 s at Slip 100, no scatter; let go, it scatters).
- 5 MIDI clock: engine param MP_CLOCK / P_CLOCK (id 13) + murmur_clock_pulse() (JS + C, additive). On a clock the beam goes pulse to pulse (96 a bar), moving smoothly between pulses at the measured pace and never past the next pulse; the 96th pulse ends the bar; the pace (for note lengths) is measured per quarter note, so bunched pulses (one render block) do not bias it. amb.c: each MIDI clock tick (while playing) pulses the flock, START restarts its bar, the clock timing out (en_ext off) puts it back on its own tempo. Compare: 2 clock runs (tempo 60-180-90 with jitter, doubled pulses, a stop, clock off/on), PASS (15 runs, 44.4k events); self-test (120 BPM: 19 bars in 1920 pulses, 1998 ms measured). Scenario clock.amb.
- 6 Ground: in Motif the bass goes to the motif's most common note class (core birds' slots only, so hatchlings don't move it; lowest note on a tie) and only moves when that changes; AMB-1's chord changes and the fifth lean leave the bass alone meanwhile; leaving Motif puts it back on the chord root. amb.c flock_ground (once per render chunk, 16 slots). Scenario ground.amb (Heron: bass on the motif's A, held through a chord change; Settle down: back to the chord).
- 7 Wingbeats (chirps are rare, 0-5 per 10 min, so not from chirps alone): chirps trigger the pulse's voices (a low bird a soft thump, a high one an open hat; the bell ping kept but fainter); and the flock's own sung beats tick a soft closed hat at the note's moment: every note in Motif (so the motif's occupied steps make a steady pattern), half of them in Flock, none in Wander. In Motif AMB-1's pulse patterns go home and stop evolving and resting; in Scatter they fall apart (the same number of hits, anywhere). Level = the Pulse level. Scenario wingbeats.amb (Heron: 41 wingbeats by its Motif).
- 8 Mood link: new param P_MOOD (0..100, Birds page KNOB4; the page is now Level, Birds, Altitude, Mood, Harmony being on SELECT). The bells' FM index and decay glide (~1 s; into a Scatter 0.15 s) toward the state's colour, Mood of the way: Wander x0.55 index / x0.85 ring (soft, round), Flock x1.35 (brighter), Motif x1.0 / x1.35 ring (bell-like), Scatter x2.6 / x0.6 plus a harsher ratio (metallic flourish). Each preset has its Mood (30-70). Save format 7; format 6 carried over whole (Mood from the recipe). Scenario mood.amb (Heron at Mood 100: 0.58 -> 1.00 -> 2.58); migrate.amb covers format 6.
- Merged main (device-ui, a2d8d8d) cleanly. CI run 43452240617 on c71f967 green: all 16 scenarios, amb, murmur-vs-js (15 runs, 44.4k events), device checks (no inlined 64-bit multiply; image 151308 B, RAM 47752 of 98304 B). Emulator (listen.mjs @240 MHz, 90 s, PASS, sound 90/90 s): CPU on the Setup page: Starling (default) 38-40%, Swift (busiest: 8 birds, 120 BPM, a Scatter) 40-41%. Under the 70% rule.
