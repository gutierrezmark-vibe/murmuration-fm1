# Murmuration 3: ORRERY (the MVP spec)

Written 16 Nov 2026. Mark found v1 (the flock) and v2 (bouncing notes, `plan/v2-bounce.md`, tag `v2-bounce-mvp`)
**boring**, and gave full creative control: "create a firmware that will wow me". This is the third try.

## Why v1 and v2 were boring (what this one must fix)
1. **No harmony moving underneath**: random notes in one scale is noodling, not music.
2. **No form**: nothing builds, peaks, breaks down or comes back. Ten seconds = ten minutes.
3. **One sound for everything**: no bass, no pad, no lead, no pulse, no stereo picture.
4. **Your hands don't change the music in a big way.**
5. **The screen is a diagram**, not a spectacle.

## The pitch
A tiny **solar system that plays a whole piece of music**, on the FM-1's screen as a tilted 3-D orrery.
- **The SUN** is the harmony: a lush, slowly breathing pad holding the current chord (voice-led). Its corona pulses
  with the pad's level.
- **PLANETS** (up to 5) orbit at different speeds. Each orbit carries **beads** (2..9 marks): a planet sings when it
  passes a bead. Different bead counts and orbital periods give **interlocking polyrhythms that phase in and out**
  (Reich, Tangerine Dream, Tombola's tumbling). Their notes are always **chord tones** (each planet its register and
  its arpeggio rule), so the whole thing is lush and in tune.
- **The MOON** orbits the sun and plays the **bass**: root, fifth, approach notes, locked to the progression.
- **COMETS** streak across carrying **melodies**: a motif that repeats and *develops* (transposed to the chord,
  inverted, rhythmically shifted, extended, answered: call and response), in 4- and 8-bar phrases, with rests.
- **The progression moves**: each world has its own harmonic language (functional, modal, borrowed chords,
  suspensions, pedal points), chords every 1-4 bars, smooth voice leading.
- **Form, automatically**: the piece drifts through sections (sparse -> building -> peak -> breakdown -> ...),
  16-32 bars each, around the ENERGY knob. Planets come and go, the drums enter and leave, the filter opens.
- **CONJUNCTIONS (the wow moment)**: as planets approach alignment, tension audibly builds (filter rises, a riser /
  rising arp density, drum roll); at alignment a **FLARE**: a big swell, shimmer burst, the drums drop in, a
  surprising chord (deceptive cadence / modal shift / key change), the screen blazes. Then it settles.
- **Your hands**:
  - **Hold a chord** (2+ keys): the whole system re-harmonizes to your chord at once (voice-led); hold it to stay
    there, let go and the progression continues from it.
  - **Play a short tune** (single notes, each within ~1.5 s of the last, up to 16): a comet carries your melody and
    the planets adopt its notes as their beads: **a canon** echoing your tune in polyrhythm. It develops it.
  - **REC = ALIGN**: the planets rush into conjunction over 2 bars, then FLARE. Drama on demand.
  - **One key alone, tapped** while nothing else: sets the key centre (the next chord change lands there).
- **8 worlds** (ALGORITHM): each its own scale/harmony style, tempo, sounds, effects, drum feel, orbit layout.

## Controls (ORRERY mode)
| Control | Does |
|---|---|
| HOME | the orrery; knobs **ENERGY** (sparse ambient .. full pulsing groove: planets, density, drums, brightness), **TENSION** (harmony colour: plain triads .. 7ths, 9ths, sus .. borrowed chords, chromatic moves; also how often conjunctions come), **MOTION** (orbit speeds and polyrhythm complexity: simple ratios .. wild ones; arp rates), **SPACE** (reverb size/mix, delay, shimmer together) |
| HOME again | **PLANETS** (how many, 1..5, as a ceiling for the form), **DRUMS** (level 0..100), **COMETS** (melody amount: none .. chatty), **FORM** (how far the sections swing: steady .. dramatic) |
| ALGORITHM | **WORLD** 1..8 (a new world crossfades in at the next bar) |
| SELECT | tempo |
| PRESETS | the sound of the selected PART |
| ARP (in ORRERY) | selects the PART to edit: SUN, PLANETS, MOON, COMET, DRUMS (the screen says which); the ENV/LFO/EDIT/SEL pages then edit that part's sound |
| ENV, LFO, EDIT, SEL, FX | Mighty Arp's synth pages, editing the selected part (FX is shared: delay, reverb + shimmer, chorus) |
| REC | **ALIGN** (force a conjunction + flare) |
| PLAY | ORRERY -> BOUNCE -> KEYS (ORRERY first; boots in it, playing at once). ARP/SEQ modes may stay reachable if cheap, else drop |
| keys | chord = re-harmonize; tune = comet + canon; single tap = key centre (as above) |
| OCT-/OCT+ | register of the whole system |
| SAVE | saves (incl. world, knobs, per-part sounds) |

## Worlds (first 4 must be great for the MVP; all 8 if time allows)
| # | World | Feel | Harmony | Tempo | Parts' sounds (warm, no cheap bells) |
|---|---|---|---|---|---|
| 1 | **NEBULA** | weightless, Eno, shimmering | Lydian, Imaj7 - IImaj/I - vi9, slow pedal | 72 | airy saw pad, soft glassy plucks, sub bass, flute-ish lead |
| 2 | **PULSAR** | Berlin-school drive | Aeolian, i - VI - III - VII, ostinato, chromatic mediants at flares | 112 | dark poly pad, sequenced saw plucks with filter env, rubbery bass, square lead, kick + hats |
| 3 | **AURORA** | bright, joyful, Reich-like shimmer | Major / Mixolydian, I - V/vii - IV - ii7, suspensions | 96 | warm EP pad, marimba-ish (wood, not bell) plucks, round bass, soft lead, shaker |
| 4 | **ECLIPSE** | cinematic, tense, beautiful | Phrygian / harmonic minor, i - bII - v - bVI, pedal tones | 84 | wide string pad, dark pluck, deep bass, mournful lead, slow toms |
| 5 | TIDES | warm groove | Dorian, i7 - IV7 | 100 | Rhodes pad, nylon pluck, bass, whistle lead, brushes |
| 6 | SOLSTICE | slow golden chords | Major, plagal, IV - I, add9 | 64 | choir-ish pad, harp-ish pluck, sub, horn-ish lead |
| 7 | QUASAR | fast, sparkling | Whole-tone / augmented flares | 128 | bright pad, fast plucks, acid bass, lead, kick |
| 8 | VOID | sparse, deep space | Minimal, quartal | 56 | drone pad, sparse pings (soft), sub, distant lead |

## Architecture (firmware = branch v3-orrery, a fork of v2's Mighty Arp-based tree)
- **Composer** `firmware/app/orrery/orrery.{c,h}` (+ `worlds.c` data): pure C, float, no 64-bit multiplies, no malloc,
  no libc beyond the math the v2 shim provides (`firmware/app/device_inc/math.h`: check what it supports), seeded
  xorshift32. Driven by a musical clock: `orr_tick()` at 96 PPQN from the render (or ms-based `orr_advance(ms)`
  that runs ticks), MIDI clock in optional. Produces an **event queue**: {part, note, velocity, gate (ticks or ms),
  pan -1..1, kind (note / drum hit / flare / chord change)} and a **view** struct for the screen: planets (orbit
  radius, tilt, phase angle, size, colour, glow 0..1, bead positions and their glow), sun (glow, corona), moon,
  comet (position, tail points, glow), conjunction tension 0..1, flare level 0..1, current chord name ("Dm9"),
  section name, world name, beat phase. Inputs: knobs (0..1), world, tempo, octave, keys down/up (with time), align,
  seed. It must be **musically excellent**: humanised velocities, accents on strong beats, ghost notes, gate
  variety, swing per world, phrase structure, dynamics arcs, rests. Deterministic for tests.
- **Sound** `firmware/app/dsp/engine.{c,h}` made **multi-timbral**: 5 parts (SUN pad, PLANETS, MOON bass, COMET lead,
  plus DRUMS as a small synth: kick, snare/rim, closed/open hat, shaker, tom; synthesized, cheap), each part with
  its own eng_sound_t + eng_params_t (envelopes, filter, LFO), voices tagged by part, a voice budget per part
  (e.g. SUN 4, PLANETS 4, MOON 1, COMET 1; drums outside the 10), **per-voice pan** (constant power) so the planets
  spread across the stereo field, shared effects (chorus, ping-pong delay, reverb + shimmer) with per-part sends.
  `worlds_sound.c`: each world's 5 part sounds + effects. CPU under 70% at the busiest world at ENERGY 100 (measured
  on the emulator's GLOBAL page CPU readout); the engine's shedding protects it.
- **Screen** `firmware/app/orrery_screen.c` (drawn from the view): a starfield with slow parallax, a tilted 3-D
  orrery (perspective ellipses as orbits, depth-sorted planets, back half of each orbit dimmer), beads glowing when
  struck, planets with glow halos and short trails, a sun with a pulsing corona, the moon, a comet with a long
  fading tail, conjunction lines that brighten as alignment nears and a full-screen flare (bloom / rays) at
  conjunction, the chord name large and elegant, world + section small, the knob row (Mighty Arp's arcs) only
  while a knob moves or on HOME 2. Night-sky palette (v2's). 240 x 240 RGB565, the screen's normal frame rate;
  cheap enough for the control task. **It must look stunning**: Mark cares about the look.
- **Integration** `firmware/app/app.c`: ORRERY mode, controls, part select, saves (own format bump; tag stays
  MUR2 or MUR3), screen-reader words, tests, CI.

## Done means (MVP)
1. CI builds murmur.fwsc from v3-orrery (pre-release `dev-v3-orrery`), all tests green.
2. In the emulator at 240 MHz: boots MURMUR -> the orrery, plays at once; within 60 s you hear the progression move,
   planets phasing, the moon's bass, a comet melody; a conjunction + flare within ~2 minutes (or REC at once); a held
   chord re-harmonizes; a played tune comes back as a canon; WORLD changes the whole character; the per-part ENV/LFO
   pages work.
3. CPU under 70% at the busiest setting.
4. A **listening file for Mark**: a 2-3 minute WAV from the emulator (`listen.mjs` audio.wav) going through 2-3 worlds
   with a flare, at `firmware/docs/audio/v3-demo.wav` (also copied to the Desktop at the end), plus screenshots
   `firmware/docs/img/v3-*.png`.

## Not in the MVP
The browser version (later, once Mark likes the direction), all 8 worlds polished, presets/scenes, a manual.
