# Firmware progress log (Murmur, forked from AMB-1)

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
