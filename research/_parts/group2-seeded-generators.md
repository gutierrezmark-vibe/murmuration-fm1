# Group 2: seeded pattern generators, acid, Grids, Euclid, chance drums

### X0X (charlesvestal/fm1-x0x) - GPL-3.0-only, v1.2.2, Felucca-derived platform; 231 stars, 1,825 installs
**Overlap: LOW** (a classic groovebox; its generator is the community's reference "seeded acid line").

**Plain words:** 909/808 drums, two 303s with the **TB-3PO** generator, a breakbeat generator (built-in loop bank `x0x_break_bank.h` made by `tools/gen_break_bank.py`), song mode.

**How TB-3PO works (`firmware/src/seq/tb3po.c`, 146 lines; a port of "schwung-tb3po", itself after Phazerville/O_C's TB-3PO applet):**
- `tb3po_generate()` (l.78): from the part's **seed** (xorshift32 `rng_u32`, l.17), for each step: rest with prob 1-DENSITY; on beats (i%4==0) the root 35% of the time, else a random scale degree (`roll_degree`) and octave (`roll_oct`); ACCENT / SLIDE flags by percentage (`roll_kind`); a slide into a rest is removed; never all-rest. Same seed = same pattern.
- `tb3po_mutate()` (l.113): each step with 25% chance either re-rolls its gate/kind or its note; the rng state moves on, so repeated mutations walk away from the original while the seed still restores it.
- `tb3po_new_seed()` (l.140): hash of entropy. Six scales (minor, phrygian, harmonic minor, minor pent, dorian, major).
- `seq/motion.c` (201 lines): knob motion recording.

**What's clever:** seed + density + mutate + "back to seed" = the simplest possible lock/drift pair; the beat-root bias makes random lines sound intentional.

**Code quality:** very clean, tiny, no libm; host tests `tests/host/seq_test.c`.

**Reusable:** the whole `tb3po.c`/`tb3po.h` (GPL-3.0-only) as a reference for seeded, scale-aware step generation.

**Build:** BUILDING.md (macOS/Docker), `build.sh`, GitHub Actions `release.yml` (uses zvenson/fm1-build-style attestation).

### ATEK303 (animatek/FM1-Animatek) and ASS-ID (altessproduction/ASS-ID_FM1) - GPL-3.0-or-later (generator) / GPL-3.0, on fm1-base
Both repos carry the same `atek303/` app (ASS-ID = ATEK303 + an 8-voice 808/909/707 drum track on the same clock with its own seeded generator and mutate/LOCK). Spanish-language docs/tools (`herramientas`, `emulador`).
**Overlap: LOW-MEDIUM** (best "seeded generate / mutate / LOCK / undo" implementation, for acid lines).

**How it works (`atek303/app/dsp/acid_pattern.c`, 683 lines, a C port of the VCV Rack ATEK303 module's `AcidPattern.hpp`/`AcidGen.hpp`, every random draw in the same order so a seed gives the identical pattern as in VCV):**
- `acid_generate()` (l.289): **separate RNG streams per aspect** from one seed (`rng_mix(seed, S_STYLE/S_TIME/S_PITCH/S_OCTAVE/S_ACCENT/S_SLIDE)`), so changing density re-times the line without changing its pitches. Picks a cell length (3 or 4), a **contour** (`pick_contour`: PEDAL, RISE, FALL, ZIGZAG, SCATTER), a **vocabulary** of a few scale notes (`build_vocab`, `choose_vocab_size`); per-step **activation thresholds** (`activation_threshold`, downbeats favoured): a step plays if its threshold <= DENSITY, so turning density up adds notes *in a fixed order* (the pattern grows, it does not reshuffle); a forced step guarantees one note; tie plans; `fold_pitch_range()`; pitch-class weights `semi_weight()`.
- Mutation: `mutate_time()` (l.519), `mutate_pitch()` (557), `mutate_articulation()` (575), `acid_mutate_burst_range()` (635) on a 16-step page; UI GENERATE / MUTATE / UNDO (app.c:2314); **LOCK** (OCT- + SEQ): GENERATE mutates the current pattern instead of drawing a new seed (app.c header l.10-45). `seq_mutate()`/`drum_mutate_layer()` app.c:587/713.

**What's clever:** activation thresholds = density as a "growth" control (Bloom-like: more density = the same pattern with more notes filled in, in a fixed order); per-aspect RNG streams; contour + small vocabulary make motifs memorable. Directly reusable thinking for Murmuration's "motif".

**Code quality:** clean, carefully commented port; `tests/`; CLAUDE.md; backups and firmware binaries committed (noisy repo).

**Reusable (GPL-3.0-or-later):** `acid_generate` activation-threshold method, `rng_mix` stream derivation, contour/vocab selection, mutate ops + undo.

**Build:** fm1-base (`base/`), `build.sh`; ASS-ID has GitHub Actions `release.yml` + `web.yml`.

### Hortator (deadactive/hortator) - GPL-3.0-only (Grids port GPL-3.0-or-later), v1.0.1, Felucca-derived; 705 installs
**Overlap: NONE** (drum machine). Eight drum tracks, step sequencer, **Grids**, compressor, LFOs, resonators.
- `firmware/src/grids.c` (122 lines) + `grids_tables.h`: a **bit-exact C port of Mutable Instruments Grids** (`pattern_generator.cc`, `avrlib/random.h`): map mode (5x5 node map, X/Y interpolation, density thresholds, perturbation/chaos) and Euclidean mode; output bits = kick/snare/hat triggers + accents.
- **Fidelity test**: `tests/grids_fidelity.c` compares every step of every case against the original C++ (`tests/grids_ref.cc`) bitstreams. The community's reference Grids (X0X-RMX and Nauclerus cross-check against it).
- Reusable: `grids.c` if Murmuration wants a drum layer that follows the flock's density.
- Forks: MNM-1, Nauclerus, Hortator BT. Build: BUILDING.md (macOS), `build.sh`.

### X0X-RMX (Mr-Roboto/fm1-x0x-rmx) - GPL-3.0(-or-later), v1.1.0, fork of X0X
**Overlap: LOW.** X0X remixed "after The Orb": `seq/remix.c` + `x0x_remix_table.h` = per-voice live reordering of a pattern's 16 slots from packed 4-bit tables (256 mappings); `seq/drum_gen.c` (275 lines): Grids MAP (interpolation/threshold/perturbation after Grids, cross-checked against Hortator) **and** `dg_euclid()` (l.69), with `drum_gen_new()` / `drum_gen_mutate()` (`dg_euclid_mutate`, `dg_map_mutate`) writing results *into editable steps* (with an edit/undo record `drum_gen_edit_t`); 16-bit Galois LFSR `dg_random()`. Extended TB-3PO (22 scales, morphing 303 waveform). Host tests `drum_gen_test.c` etc.

### Nauclerus (Mr-Roboto/nauclerus) - GPL-3.0-only, v1.0.0, fork of Hortator
**Overlap: LOW.** Hortator's 8-track groovebox + ORB Remix (`remix.c`, 256 mappings), **TB-3PO acid melody generator with 22 scales** (`tb3po.c` 267 lines, `tb3po_adapter.c`, incl. Hirajoshi, Egyptian, Lydian), acid waveshaping (`acid_wave.c`, `dm_acid.c`), four bipolar LFOs, Grids rhythms copied into editable steps. Many host sims/tests (`sim_lab.c`, `grids_fidelity.c`, `acid_test.c`). Biggest UI file `ui_draw.c` 2,959 lines.

### CLATTER Pocket (clickysteve/clatter-pocket) - GPL-3.0-only, v1.0.0, **built by replacing the app inside the official fm1_open** (see build-methods.md)
**Overlap: LOW** (generative drums; the best-documented *stochastic step* generator).

**Plain words:** a generative drum machine on the Sonic Potions LXR engine (`lxr/upstream`, the real LXR DSP). Seven voices, kits grown from a seed (16 characters), 64-step sequencer with conditions and per-step pitch, patterns generated and mutated in 11 styles, MIDI notes/clock in, nine projects. Ported from the CLATTER web app (TypeScript `generate.ts`/`mutate.ts`); mutation adapted from DOWNBEAT's EXTENDED mutate (MIT).

**How it works (`seq/pocket_gen.c`):**
- Each **style** (`pocket_styles.h`, generated by `tools/gen-seq-styles.py`) gives each drum role a **lane of chances per step** as hex digits 0-9 packed in a uint64 (e.g. kick `0x9000900090009001`), plus ghost %; or a Euclidean lane (`euclid()` l.124).
- **DENSITY** is an *exponent on every chance* (`apply_density` l.105): certain steps stay, weak ones come and go (growth/thinning without reshuffling). **COMPLEXITY** moves weight off the beat (pickups, ghosts) and raises fill chance; above 60% supporting tracks rotate by a seeded amount, above 80% closed hats become a Euclidean cross-rhythm.
- Cross-track rules after drawing (`arrange()` l.257): kick anchors step 0, hats choke, kick clears a strong backbeat, toms avoid the kick.
- Deterministic hashing: `fmix()` (murmur3 finaliser, l.55), `pocket_gen_mix(h,k)`, `chance(seed, salt, track, step)` (l.71): every decision is a pure function of seed + salt + position, so "take" numbers give variations of the same seed.
- `pocket_gen_mutate(p, seed, strength, locks)` (l.482) with per-track **locks**; `pocket_kit_generate()` (pocket_kit.c:274) grows kits from a seed with a CHARACTER and a seed-drawn FAMILY.

**What's clever:** chance lanes + density-as-exponent, stateless hash-per-decision (perfect for reproducible "slip free" events), per-track locks on mutation.

**Code quality:** excellent and paranoid: ARCHITECTURE.md, HARDWARE.md, PRE-FLASH-AUDIT.md, FIRST-HARDWARE-TEST.md, COMPATIBILITY.md; Makefile host tests (`host/tests/test_seq.c` 1,183, `test_panel.c` 2,930), timing bench, emulator tests. UI `ui/pocket_panel.c` (1,947).

**Reusable (GPL-3.0-only):** `fmix`/`pocket_gen_mix`/`chance` hashing pattern; density-as-exponent; `pocket_gen_mutate` with locks.

**Build:** Makefile (host) + `firmware/fm1/build.sh --replace` (fm1_open-based firmware); GitHub Pages workflow only.

### Tack (oikoaudio/tack) - GPL-3.0 (+ Sonic Potions LXR licence), v0.14.1
**Overlap: NONE.** A port of Julian Schmidt's LXR drum firmware (`Core/Src/...`: sequencer.c 3,110 lines, menu.c, presetManager.c) to the FM-1 *and* as CLAP/VST3/AU plugins (Linux, Windows, Apple-silicon Mac). Per-lane length/direction, parameter locks, **per-step probability** (LXR's "check probability" in `sequencer.c` ~l.1185-1349) and pass conditions so a pattern changes pass to pass; loads LXR-02 .SND kits, 10-channel USB audio. Interesting only as an example of one codebase building for device + desktop plugins. Note the LXR samples/code carry a non-commercial Sonic Potions licence: avoid.

### CTL-1 (charlesvestal/fm1-ctl) - MPL-2.0, v1.0.3, on fm1-base (its first proof-point app)
**Overlap: NONE.** A MIDI controller: notes in any scale (scale notes on white keys, its chords on black keys), four banks of CC knobs, an arpeggiator, a four-track Euclidean drum part, and General MIDI sounds of its own (Sonivox EAS, `app/dsp/eas/`) when nothing is connected; BLE MIDI.
- `euclid(steps, hits, rot)` (`app/project.c:14`): the classic 12-line Bresenham-style Euclid returning a 16-bit mask. MPL-2.0, trivially reusable.
- **UI pattern worth copying:** "scale on the white keys, chords of that scale on the black keys" (`README.md`), so the FM-1's 2-octave keyboard can never play a wrong note.
- Build: fm1-base, BUILDING.md (macOS), GitHub Actions `release.yml`.
