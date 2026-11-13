# Group 1: closest concepts to Murmuration

Reviewed (read-only, untrusted source): Manifold, fm1-nachtfahrt, fm1-berlinan, zen-1, tessera, FM1-Mighty-Arp, kitten-rack (Turing, Marbles, 960), maku.
Paths below are relative to `vendor/community/<repo>/`. Line numbers are from the shallow clones as of 2026-11-13.


### MANIFOLD (stets43/Manifold) - MPL-2.0, v1.0.3, built on charlesvestal/fm1-base
**Overlap with Murmuration: HIGH (the closest existing firmware).**

**Plain words:** nothing is sequenced. 1-8 "points" per layer (two layers) move continuously over a Tonnetz map of a just-intonation scale (neighbours = fifths/thirds/sevenths). Any note a point passes near sounds, as loud as the point's envelope at that moment. The keys "pull" the nearest point toward the note you press.

**How it works (`dsp/gen.c`, 635 lines, very well commented):**
- `motion()` (gen.c:206) is a switch of 12 motion laws, each giving point *j* an (x, y) and a third value h: **Orbit** (Lissajous), **Ladder** (scale run), **Swarm** (Kuramoto coupled oscillators: points gather into a chord and scatter; `A`=coupling, `B`=spread of speeds, gen.c:229), **Lorenz** (chaos, two lobes), **Motif** (an A-A-B-A figure answered at the fifth/third, gen.c:240), **Drift** (two-octave smooth value noise random walk, gen.c:271), **Billiard** (Sinai billiard: straight runs, wall reflections, a round bumper makes it chaotic, gen.c:284; `walls()` gen.c:146), **Gravity** (point orbits wells at the tonic/fifth/third with energy control so it neither falls in nor flies off, gen.c:308), **Stride** (moves only while the rhythm stream peaks), **Loops** (Eno tape loops 5/7/8/11/13/17/19/23 quarter-cycles, gen.c:359), **Erode** (a 6-note figure wears away note by note over 4-64 passes, then renews, gen.c:376), **Chords** (progressions).
- `gen_tick()` (gen.c:419): per tick, computes each point's position, glides smoothly when a parameter changes the formula (no jumps, gen.c:500-507), adds the key "pull" (gen.c:510-527), computes an envelope (Pulse/Swell/Speed/Pass/Height/Hold/Stream/Drums), then adds a smooth radial bump `w=(1-(d/R)^2)^2` of drive to every node within Reach (gen.c:588-592). Pitch = where a point is; loudness = its envelope there.
- **Evolve** (gen.c:424-429): a slow bounded random walk on the A/B controls, so any motion drifts over minutes.
- One layer can **modulate** the other instead of playing (Moves / Adds / Multiplies routes).
- PRNG: xorshift32 `xs32`/`frand` (dsp/synth.h:520), plus an integer hash `noise_hash` (gen.c:109) for seeded value noise. Each patch has a seed (`S.seed`, shown as `#1234` on the home screen).
- Rhythm without a grid (`dsp/rhythm.c`), scales in `dsp/scales.c` (41 JI scales, "Temper" morphs to 12-TET).

**What's clever:** continuous-field idea (no note events; notes "light up" as points pass), the Kuramoto Swarm (literally "flocking into a chord and scattering"), Gravity wells at scale degrees, Billiard physics, smooth glide on any parameter change, key pull instead of key = note, Evolve walk on the controls.

**Code quality:** excellent. C, ~7,000 lines own code (app.c 2,787 UI; dsp/ ~3,900). Every function has a plain-English comment of its maths, plus a manual section with "the mathematics of each generator" (docs/MANUAL.md ~l.878). Host simulator and wasm emulator build; text-based UI tests in `tests/*.txt`. Uses `DSP_CTL`/`DSP_FAR` macros to place hot code in RAM.

**Reusable pieces (MPL-2.0, file-level copyleft: we can borrow whole files and keep them MPL):**
- `dsp/gen.c` `motion()` cases GEN_SWARM, GEN_BILLIARD + `walls()`, GEN_GRAVITY, GEN_DRIFT (value noise), GEN_LOOPS: drop-in physics/flocking laws.
- `noise_hash()` gen.c:109, `xs32/frand` synth.h:520 (tiny PRNG), `smooth01()`.
- The "glide onto the new path" trick, gen.c:500-507.
- `dsp/scales.c` (JI scales + temper) and `dsp/rhythm.c` (gridless rhythm stream).
- Home-screen point map `draw_home()` app.c:2191 (240x240 colour LCD; nodes lit by level, points as crosses/dots, knob bars with a modulation tick).

**UI:** 240x240 colour screen. Home = square map of the notes with moving points drawn as crosses/dots, four macro knobs (Timbre/Groove/Space/Motion) shown as bipolar bars with a white tick where modulation has them, chips for LATCH/FREEZE/FILL and mutes. Holding PLAY shows a map of what each white key does (`draw_perf_map`, app.c:2308). Pages table `PAGES[]` app.c:998.

**Build:** an app on **fm1-base** (Charles Vestal's base; `fm1.toml` describes the app: id prefix, -O2 DSP units, second core, own BLE stack, Bluetooth audio). Needs two patches to fm1-base in `patches/`. `python3 tools/build.py ../Manifold --host` builds a host simulator "on any Linux or macOS"; the firmware build uses fm1-base's toolchain. A wasm emulator build uses `tools/emcc-zig`. No GitHub Actions workflow in the repo.

**Overlap detail:** wandering points over a scale map (yes), flocking/gathering (Swarm, yes), physics (Billiard, Gravity, yes), motif statement/answer (Motif, partly), slow drift (Drift + Evolve, yes). **Not** in Manifold: a Turing-style register that *locks* a melody and lets it slip; points that converge to a *remembered, recognizable motif* and then break free; discrete note events/MIDI-friendly melody; Bloom-style growth. Murmuration must position itself on *motif memory + lock/slip*, not on "points wandering a scale map".

### NACHTFAHRT (FartyPants/fm1-nachtfahrt) - GPL-3.0, v1.0.0, grown from Charles Vestal's AMB-1 (its BUILDING.md is still titled "Building AMB-1")
**Overlap with Murmuration: MEDIUM-HIGH (motif memory and "straying" from a theme).**

**Plain words:** generative 1970s Berlin School: a drone, two sequencers drifting against each other, and a gliding Lead that plays calls and answers. The Lead keeps a bank of motifs, remembers them (control: **Memory**) and returns to the piece's theme. Play 3+ notes on the white keys and pause: that becomes its theme, and its next ideas grow out of yours, "straying further until they are its own again". A top key makes the Lead forget its ideas. Eight endless pieces with an arc (opening, solo, bridge).

**How it works (`firmware/src/dsp/amb.c`, 6,365 lines):**
- `ld_motif_t ld_bank[4]` (amb.c:1921): slot 0 = theme, slots 1-3 = ideas. `ld_gen()` (amb.c:2167) writes a phrase from scale degrees given intensity and role (call/answer); `ld_motif_new()` (2297).
- `ld_offspring()` (amb.c:2349): makes a child of the keys' theme; `ld_kin` (1958) counts bars since the theme was taken so offspring stray further with age. `ld_idea_new()` (2432) = fresh idea as an offspring of the theme.
- Variation ops `ld_op()` (2598) and `ld_vary()`; voice-leading checks `ld_smooth()` (2302, fewer leaps), `ld_bad()` (2572, unresolved off-chord held notes), `ld_turn()` (2583, step back after a leap), `ld_ending()` (2519, phrase endings by role), `ld_frag()` (2556, half-phrase repeat).
- Player input: `en_lead_motif()` / `en_lead_theme()` (amb.c:1993/2013).
- Separate `dsp/seq.c` (235 lines) for the sequencers; host tests `tests/host/amb_test.c` (6,180 lines!) and `seq_test.c`.

**What's clever:** the "kinship clock": ideas derived from the theme drift further the longer ago it was set, which is very close to our "flock into a motif, then slip free". Strong music-theory guards (leap recovery, resolution) make random phrases sound composed.

**Code quality:** good but dense, very long files; huge host test suite. Comments are thorough (in the same style as AMB-1).

**Reusable:** `ld_offspring`/`ld_vary`/`ld_op` variation operators and the voice-leading guards (GPL-3.0). Its from-scratch HAL `firmware/hal/fm1_input.h`, `fm1_flash.h`, `fm1_sys.h`, plus `usb.c`, `ota.c` (update loader), `gfx.c` (202 lines).

**Build (important for us):** from scratch on its own HAL (no fm1_open app). `build.sh` produces `build/amb.bin`, `loader/ota.bin`, `amb.fwsc`. **macOS route documented:** Python 3 + Pillow, **Docker Desktop**, because the **JieLi toolchain (clang 4.0.1 for pi32v2) is Linux x86-64 only**; each tool runs in a `linux/amd64 debian:bookworm-slim` container (Rosetta on Apple silicon). `tools/get_toolchain.sh` fetches the toolchain into `~/.jieli/toolchain`; needs three files from the JieLi AC79 SDK (`git clone ... gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git`, branch AC79NN_SDK_V1.2.1_2023-12-13). No GitHub Actions.

**Overlap detail:** motif memory + offspring that drift from a player's theme = our "flock to a motif, slip free" in spirit, but done as phrase variation in a Berlin-School lead, with no particles/physics/visual flocking and no Turing-style lock.

### Berlinan (jiripisa/fm1-berlinan) - GPL-2.0-or-later, v0.5.1, own base (`base/`, Felucca-bsp style; fm1_open not used)
**Overlap with Murmuration: MEDIUM (the "earned mutation / lock" lifecycle).** MIDI-only: the FM-1 makes no sound, each voice goes out over USB on its own channel.

**Plain words:** a port of the author's macOS app Berlinan. A small ensemble of voices loop at unequal lengths and phase against each other. Each pattern must first **repeat a set number of times** before it becomes "established"; only then may it **mutate**, and the user can **lock** it. Same template + seed gives the same notes event for event as the Mac app (tests check this against the Swift engine).

**How it works (`app/engine/`, C, ~5,000 lines engine; total 18k with UI/tests):**
- Lifecycle in `legit.c`: `bl_advance_boundary()` (counts `remaining` repeats down at each loop boundary, then -1 = established), `bl_is_mutable()` = established && !locked (legit.c:~43).
- `bl_mutate()` (legit.c): seeded by a derived seed; (1) **degree shifts**: 30% per note (not the first) by -count..+count scale degrees, kept only if the whole pattern still spans <= 2 octaves (`probe_span`), the bass never moves; (2) **time nudge**: 30% that one non-anchored note moves 1-2 sixteenths onto a free tick; anchors (beat 1, beats 1+3) never move (`bl_anchor_ticks`, `anchored`); plus ratchets.
- Generators in `gen.c`: `seed_procedure()` (gen.c:61), `pulsing_bass()`, `staged_pluck()`, `chord_layer()`, `bl_make_bass_melody()`; arrangement/scenes/morphs in `arrange.c`, `live.c` (`start_morph`, `process_boundary`, `bl_live_render` renders note events for a tick window).
- RNG: **SplitMix64** `bl_rng_next()` (rng.c:30) with `bl_seed_derive(master, ...)` for independent seed streams per voice/purpose; uses a soft 64-bit float library (`softfloat/`, `f64.c`) so results match the Mac bit-for-bit (the chip wants 64-bit multiplies out of line).

**What's clever:** "earn your mutation": a pattern must prove itself by repeating before it may change = a natural way to let a motif settle and become recognizable before it drifts. Anchor positions that never move keep the groove. Span guard keeps mutations musical. Seed streams make everything reproducible.

**Code quality:** very clean, faithful port with Swift names in comments; host tests (`tests/host/engine_test.c` 2,046 lines, `project_test.c`, scripted UI tests). Screen code `app/screen.c` (~2,000 lines).

**Reusable:** `legit.c` lifecycle + `bl_mutate` (small, self-contained, GPL-2.0-or-later so compatible with GPL-3.0), `rng.c` SplitMix64 + seed derivation.

**Build:** `build.sh` + `flash-fw.sh`, BUILDING.md with macOS route; Swift reference tool in `tools/reference/` to compare against the Mac engine. No CI.

**Overlap detail:** repeat-then-mutate + lock is close to our Turing "lock/slip" idea, but no physics/flocking, no visual swarm, MIDI-out only.

### ZEN-1 (aceyprime/zen-1) - GPL-3.0-only, v1.2, Felucca-derived platform (own `firmware/src/` copy: usb.c, ota.c, lcd.c, gfx.c)
**Overlap with Murmuration: HIGH on the visual/"creatures make the notes" side and on sync-then-drift.** 1,044 installs.

**Plain words:** a "living window". Three animated scenes on the 240x240 screen where every movement is a note: Sakura (petals on a river, koto), Koi (fish eat food; each bite is a note, pitch = how far from the pond's centre), Hotaru (fireflies; each blink is a note, pitch = height). Keys add things to the scene (white key = food on that key's ring, i.e. you plant a melody for the koi to find); knobs = Activity / Time / Tone / Space.

**How it works:**
- `scene_koi.c` (2,536 lines): `kp_steer()` (scene_koi.c:1811) is a small behaviour tree: chase food, look at a frog's plop, come to a "call" at the edge, **follow another koi a body-length behind**, hover, or wander; plus a **"free school" boids** mode (cohesion 0.004 toward centre of others, alignment 0.25 of mean heading, separation inverse-square under 20 px, rim avoidance) at scene_koi.c:~1845-1875 (the "Swim" setting: lazy orbits vs free school). Uneaten food "sinks into the pond's memory and comes back later as soft swells" (`KP_NMEM 8`). Credits Dillbo's norns script KoiBoi2 for the idea (no code used). `kp_life_step()` 1905, `kp_step()` 2104, drawing `kp_draw()` 1463, `kp_draw_koi()` 1151 (segmented body, fins, shadows).
- `scene_hotaru.c` (2,002 lines): each firefly blinks on its own clock and **nudges the others toward its timing (Kuramoto): over minutes the field falls into one pulse, holds it, and drifts apart again as the coupling ebbs** (Sync knob). Blinks that coincide become a soft 2-3 note chord; a **token bucket** (Activity) keeps notes sparse.
- `conductor.c` (889 lines): moods, key/scale changes ("Change" drift), day/night cycle. Japanese scales (yo, min'yo).
- Graphics: an 8-bit palettised framebuffer renderer `app/render8.c` (`r8_fb`, palette tints, discs, dark curve), pixel art scaled from a 240-world.

**What's clever:** the token bucket to keep generative note density musical; Kuramoto sync for rhythm that converges and dissolves (exactly our "flock then slip free", but in time rather than pitch); planting notes for creatures to find; memory of uneaten notes returning later; "every loop has a fixed bound" (real-time safety).

**Code quality:** good, heavily commented, GPL-3.0-only; host build `host/zen_host.c` + `tests/host/zen_test.c`; bench folder. Large scene files mix simulation, sound and drawing.

**Reusable (GPL-3.0-only):** boids steering in `kp_steer`, Kuramoto firefly coupling in scene_hotaru.c, the token-bucket note limiter, `render8.c` palettised renderer for smooth animated scenes.

**Build:** `build.sh` (BUILDING.md with macOS/Docker route), host sim, GitHub Pages emulator (`tools/publish_pages.sh`). No CI.

**Overlap detail:** animated creatures whose motion makes the notes (yes), flocking (koi free school: yes, boids), sync/desync over minutes (fireflies: yes). Not in ZEN-1: a recognizable motif that the flock converges on, Turing-style lock. Murmuration should avoid looking like "a nature scene with creatures"; a starling murmuration on screen is close in spirit to Zen-1's koi/fireflies, so the musical motif-lock mechanic must be the headline.

### Tessera (Rastapopolix/tessera) - GPL-3.0-only, v3.5.1, Felucca-derived platform (retains Hügelton material; names fm1-base)
**Overlap with Murmuration: HIGH on the ingredients (it already has Turing lock/loosen + "gravity home", Bounce balls-in-a-box, Awake, Swarm LFOs).** The most complete generative toolkit on the FM-1; ~120k lines.

**Plain words:** four tracks; each plays written steps or one of **13 generators**: TURING, EUCLID, MARKOV, MORPH, ATLAS (Grids drum map), **BOUNCE** (balls in a box, a note where a ball hits a wall; past 4 balls, FALL after ambalek's norns script), AWAKE (norns), POLY, QUAD, CONSTELLATION (passing stars), SERIES, CHORD, ANSWER (from Zen-1). Shaping: EVOLVE (mutate a phrase every few bars), STEP EVOLVE, FORM (AABA with DEVELOP), **GRAVITY ("lets a drifting line come back home")**, TWEAK, ENTRIES/ENERGY/PIECE for long form, 16 modulation "cords". Tracks listen to each other (bass follows melody, a written line seeds a generator, CHORD track keeps everyone in key). Hold REC to "print" a generator's output into steps.

**How it works (`firmware/src/gen.c`, 1,165 lines):**
- `gen_turing_tick()` gen.c:168: 16-bit register, loops first LENGTH bits (2-16); the bit falling off the end is fed back, flipped with chance PROB (0 = locked, 100 = locked at double length inverted); the low byte picks a scale degree/octave; bit 0 = gate; the register is also a CV mod source. `gen_turing_mutate()` 701.
- **Home + pull**: `gen_turing_pull()` gen.c:1072 flips back 1..n of the bits that differ from a saved "home" register (`gen_any_bit((g->reg ^ h->reg) & m)`); matching `gen_euclid_pull`, `gen_markov_pull`, `gen_morph_pull` move each generator one step toward its home. This is literally "drift away, then return to the motif".
- Euclid `gen_euclid_tick()` ~gen.c:197 (+ `gen_euclid_hit`), Grids table `gen_grids.h`, `vary.c`, `step_evolve.c`, `organic.c`, `energy.c`, `entries.c`, `answer.c`.
- PRNG: integer hash `gen_turing_pick()` (gen.c:156) and `gen_rnd()`; seeds that replay.

**What's clever:** the explicit "new vs again" philosophy (GENERATIVE.md "Randomness you can lock": "a phrase that repeats long enough to be recognised, then changes a little, then settles"), a *home* snapshot with a pull-back operator for every generator, generators as mod sources, printing generated output to editable steps, parts following each other (FOLLOW, CANON2).

**Code quality:** big and mature: many CI workflows (`beta.yml`, `nightly.yml`, `release.yml`, `size-check.yml`, `sim-release.yml`, `daisy-build.yml`, docs images), large host test suites (`tests/gen_test.c` 1,385 lines, `ui_test.c` 7,721), `CLAUDE.md` and `CONTRIBUTING.md` (AI-assisted development), excellent docs (MANUAL, GENERATIVE, RECIPES, CHEATSHEET). UI split into ~40 `ui_*.c` files.

**Reusable (GPL-3.0-only):** `gen_turing_tick` + `gen_turing_pull` (the cleanest Turing-with-home on the FM-1), Euclid, the Grids map (`gen_grids.h`, from Mutable Instruments Grids, MIT/GPL per its notice), BOUNCE. GENERATIVE.md is a great design reference.

**Build:** `build.sh`, BUILDING.md (macOS route), and the most extensive GitHub Actions set of any FM-1 firmware.

**Overlap detail:** Turing drift/lock (yes), pull back home to a motif (yes, GRAVITY), Tombola-like bouncing balls (yes, BOUNCE), Awake/Marbles-ish scale-aware chance (partly). What Tessera does **not** do: combine them into *one* behaviour where many agents are physically attracted into a motif and break away, with that flock visible on screen. It is a toolbox of separate generators on a step-sequencer UI. Murmuration's uniqueness = the single integrated metaphor + visual flock + "slip free" events, not any one mechanism.

### Mighty Arp (NickCulbertson/FM1-Mighty-Arp) - MPL-2.0, v1.4, on fm1-base (`base/` = fm1-base checkout)
**Overlap with Murmuration: LOW.** Moby Pixel (maker of Mighty Synth Sampler apps).

**Plain words:** a 4-op FM/subtractive synth around a **chance arpeggiator**: hold a chord and a CHANCE knob (0-100%, default 33) decides which arp steps sound; skipped steps are drawn as "ghosts" on the screen. Modes KEYS/ARP/SEQ, chord types, octaves, groove/swing/humanise/strum, a 32-step sequencer, RANDOM sound generator, chorus/ping-pong delay/shimmer reverb.

**How it works (`app/app.c`, 3,829 lines; `app/dsp/engine.c` 1,224):** `arp_step()` (app.c:1081) builds a pool of chord tones from held notes (sorted, de-duplicated), advances the pattern every step whether played or not (`pattern_place`), then `if (rnd_n(100) >= set.p[P_CHANCE])` rests and logs a ghost into a `viz[]` ring buffer (app.c:1155, 538). Separate RNGs so a sound "roll" never disturbs the arp's chance (`rnd_rng` app.c:1916 vs `drift_rng`).

**What's clever:** the pattern keeps moving on rests (so chance thins a stable figure rather than scrambling it, which keeps it recognizable); ghosts of skipped notes visualised; separate RNG streams per purpose.

**Code quality:** clean single-file app in fm1-base style with SPEC.md and host tests in `tests/`. MPL-2.0.

**Reusable:** the chance-thinning arp idea + ghost visualisation (`viz[]` ring buffer pattern) for showing "notes that could have been".

**Build:** fm1-base (`build.sh` wraps `tools/build.py`), BUILDING.md with macOS route, GitHub Actions `release.yml`.

### Kitten Rack (BlackKittenDevices/kitten-rack) - GPL-3.0, v1.4.0, built on Matryoshka (glvno/matryoshka); Nix flake build
**Overlap with Murmuration: LOW-MEDIUM (it has small Turing and Marbles *modules*, not a concept).**

**Plain words:** a Eurorack-style modular on the FM-1: 56 modules patched with cables on the device (VCOs, ladder, LPG, a Moog 960-style sequencer, Turing, Marbles, Bernoulli gate, chaos, Euclid, effects), 64-step sequencer, 33 factory patches.

**How it works (`firmware/src/engine.c`, 7,678 lines, fixed-point Q16):** the C engine mirrors a TypeScript web engine (`modules.ts`) "bit for bit" so the browser editor and device take the same random paths.
- `m_turing()` engine.c:6983: shift register LENGTH 2-16, CHANGE probability, quantised to one of the scales over RANGE octaves from ROOT, gate from bit 0, CV out, decaying env.
- `m_marbles()` engine.c:7057: a simplified Marbles X section: on each clock, with probability DEJAVU (once the memory ring is full) **replay** the value stored at this ring position, else draw a new value as the average of two uniform randoms (a triangular, centre-weighted distribution), store it; scale by SPREAD, map to a scale degree; gate open with probability DENSITY. Memory ring `ring[MARBLES_MEMORY]` (engine.c:380), LCG random.
- `m_bern()` Bernoulli gate, chaos module next to it.

**What's clever:** Marbles' **déjà vu** as a ring-buffer replay probability is a tiny, clean way to get "random but recognizable"; the averaged-two-randoms trick for a centre-weighted spread; deterministic engine shared with the web editor.

**Code quality:** dense fixed-point C, big file; strong tooling (6 GitHub Actions workflows incl. firmware, dev, release, pages; `firmware/test/panel_test.c` 3,636 lines; `CLAUDE.md`; reproducible `flake.nix`).

**Reusable (GPL-3.0):** `m_marbles()` (~40 lines) and `m_turing()` (~30 lines) as compact references for our Marbles/Turing layers; `degree_pitch()` scale mapping.

**Build:** Nix flake (`flake.nix`/`flake.lock`) + GitHub Actions; Matryoshka-derived platform.

### MAKU (okumurari2/maku) - GPL-3.0, v1.0, a Felucca fork (keeps Felucca's engines/platform: `felucca.c`, eng_*.c)
**Overlap with Murmuration: LOW (generative world + taste-learning, not a note-flocking engine).**

**Plain words:** an ambience machine for DJ interludes. Each boot = a random in-key "world" of four parts (pulse, floor, haze, voice) over a background bed (surf, rain, campfire, vinyl...). Buttons are **verbs** that last a few seconds (sink, cascade, swell, wobble, lift, scramble, drift). REC = "like" the current world (up to 16 kept in flash); HOME held = a new world: random, or (more often the more likes you have, up to 90%) one of your likes **a little changed**, so it "grows to your taste". Clock follow.

**How it works:** `firmware/src/maku.c` (1,118 lines) builds a world from a seed; `maku_fav.c` (374 lines): `maku_fav_capture()` (l.85) stores 19 "genes" (3 voices, ROOT, SCALE, 12 macros, pitch levels, bed); `maku_fav_rate()` (l.58) = chance of breeding from likes (capped 90%, `MAKU_FAV_CAP`); `maku_fav_mutate()` (l.180) redraws each gene with probability MAKU_MUT_P; `maku_world_pref()` (l.242) picks a like and mutates it. Scenes drawn by `ui_maku_scene.c`.

**What's clever:** a simple genetic loop (like = select, mutate = vary) with almost no UI: one button. Verbs as timed gestures instead of parameters (great for a performance UI).

**Code quality:** good, heavily tested (`tests/maku_test.c`, `ui_test.c` 7,437 lines, `ui_render.c` checks text alignment), AI-assisted (AGENTS.md, CLAUDE.md, GEMINI.md), docs/UI_RULES.md.

**Reusable:** the like/mutate pattern (`maku_fav_*`), the "verbs" button model (docs/VERBS_PLAN.md), docs/UI_RULES.md as a UI checklist.

**Build:** BUILDING.md (macOS route), `build.sh`; GitHub Actions `emulator.yml`.
