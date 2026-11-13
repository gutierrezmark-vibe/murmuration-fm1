# Group 3: ambient / drone generators

### AMB-1 (charlesvestal/fm1-amb) - MPL-2.0, v1.3.2, on fm1-base; 127 stars, 2,272 installs; also an fm1-dock module; parent of HYP-1 and NACHTFAHRT
**Overlap with Murmuration: MEDIUM (Bloom-like growing loops; the keys edit the scale pool).** A strong fork candidate (small, clean, permissive).

**Plain words:** after Eno's Music for Airports: it plays itself from power-on. Breathing pad voices, FM bells on **four tape loops of unequal length (13, 17, 23, 29 steps)** that never line up, a gliding bass, a soft pulse, plate reverb and tape echo. "You do not perform it, you tend it." Each key **adds its note to the scale pool or takes it out**; PLAY = grow/rest, REC = freeze, EDIT = next chord; eight pieces; knobs Density/Evolve/Drift/Hits etc. Talks to the FM-1 Screen Reader over USB (accessibility).

**How it works (`app/dsp/amb.c`, 1,784 lines, one -O2 unit; UI `app/ui.c` 1,474; app glue tiny):**
- Loops: `loop_note[l][slot]` arrays of scale offsets (-1 = empty). `loop_pass()` (amb.c:711) at the end of each pass: **grow** toward the Density target (`loop_add()` 672 fills a random empty slot), **prune** extras (`loop_pick`), with chance Evolve either change one note or **move the same note elsewhere** in the loop; whole loop may rest a pass. `loop_target()` (665): Density swelled/thinned by a long **arc** (`arcm`). `loop_regrow()` (701) / `regrow()` (1244): fresh loops, home chord.
- Harmony: `chord_change()` (621) "near, strong moves first", `en_voice_lead()` (220) nearest-note voice leading, `en_chord_tones()` (192), `en_chord_name()` (248), modes as 12-bit pools `EN_MODE_POOL` (l.~18), `en_euclid()` (138) for the pulse, `drums_evolve()` (806: a pattern turns or gains/loses a hit, drifting from its "home").
- Commands from UI to audio through a lock-free queue `post()` (281): `en_set/en_pool/en_play/en_freeze/en_seed/en_regrow`.
- RNG: Marsaglia xorshift 13/17/5 `rnd()` (324). Drift timer 20 s - 5 min (`drift_secs`).

**What's clever:** unequal coprime loop lengths; grow/prune toward a density each pass (Bloom-ish); "same note, elsewhere" mutation keeps the material while shifting rhythm; the keys as a *scale pool editor* rather than note triggers (you can't play a wrong note, you shape the field); UI-to-DSP command queue; screen-reader support.

**Code quality:** excellent: small, readable, every function commented in plain words; host tests `tests/host/amb_test.c`; web/wasm emulator `web/app/amb_api.c`; GitHub Actions release via zvenson/fm1-build (attested).

**Reusable (MPL-2.0, file-level):** `loop_pass`/`loop_add`/`loop_pick` growth logic, `en_voice_lead`, `en_chord_tones`/`chord_change`, `en_euclid`, the command queue pattern, plate reverb (`reverb()` 970) and tape echo (`echoes()` 1110), pad "breath" envelope `breath()` (404).

**UI:** pages Garden/Pad/Bells/Bass/Pulse/Space/Setup on the HOME/ENV/ARP/LFO/SEQ/FX/GLO buttons, KNOB 1-4 per page; **hold any button 1 s and a card explains it**; Garden page shows the loops (see fm1-dock screenshot "the Garden, D Dorian on Dm7").

**Build:** fm1-base `base/` + `build.sh`; BUILDING.md macOS route; `.github/workflows/release.yml` uses `zvenson/fm1-build/.github/workflows/build.yml@v1`.

### HYP-1 and its pack (RustyPawz/fm1-HYP1) - GPL-3.0, v1.5.62, forked from AMB-1 (fm1-base); 815 installs
**Overlap: MEDIUM via GRAV-1 (planets orbiting a star, each a voice).** One repo, several firmwares built by the same workflow (`.github/workflows/firmware.yml`): HYP-1 (main), LOF-1 (lofi groovebox), **ECO-1** (a plant: three leaves hold a charge and play; day, rain, wind change it), **GRAV-1** (star + up to six planets, each a voice playing a phrase round its orbit; warm near the star, cold far out; a drum sequencer sets their "years" i.e. orbits; bigger planets swell smaller ones as they pass; dormant worlds wake in tides; comets drift through), **BIT-1** (generative 8-bit tracker: Follow writes the other tracks from your melody, Grow writes a pattern in 8 chip styles, Evolve drifts each pass), CTY-1, OPEN-1.
- HYP-1 itself: AMB-1's engine (`firmware/src/dsp/amb.c`, 3,315 lines) turned to hypnotic techno: breathing pad, drone, a **generative 303 line** ("1-16 steps of chord tones with accents and slides"), grain bed, drums you sequence; flip patterns on the bar.
- **Overlap detail:** GRAV-1 (`grav1/firmware/src/dsp/amb.c`, 2,516 lines) is the closest thing to "celestial-mechanics note generation": orbits as loops and gravitational interaction between voices. It is experimental (0.x). Murmuration should not lean on "planets/orbits" visuals.
- Code is AMB-1 style (clean); reusable bits are AMB-1's (MPL-2.0 origin, but the fork is GPL-3.0).

### DEEP FIELD (WisestWizard/deepfield) - MPL-2.0, v1.7, on fm1-base (`deepfield/fm1.toml`)
**Overlap: MEDIUM ("bodies" that orbit to neighbouring notes with a GRAVITY control; a phrase you play is learned and carried around the scale).**
- Plain words: each key strikes a drone voice that swells in and stays (velocity sets level/brightness/attack); eight voices shown as **beams over the keys** on the screen. When GEN runs they "move to neighbouring notes by themselves": through a chord progression (one voice at a time), under a Euclidean arpeggio, or ECHO: it **learns a phrase you played and carries it on**, each pass "carried to another degree of the scale... so it walks somewhere instead of wandering". 13 models, hall reverb with freeze/shimmer, 32 presets that morph.
- Code: `deepfield/engine/drone.c` (3,978 lines): `orbit_plan()` (l.2671) chooses moves on a countdown with ORB_CHANCE, **GRAVITY**, ORB_RANGE, ROAM; `orbit_apply()` (2939), `body_move()` (2917), `transpose_to()` (664: all latched bodies glide, "ORBIT's home moves too"); SHIFT avoids moving straight back (`shift_last`, `shift_debt`: moves since the chord was home). UI `ui.c` 2,965; `scenes.c`; site deepfield.fog.baby.
- Reusable (MPL-2.0): the "imitate and move" phrase-walk and the "debt since home" idea for deciding when a drifting line should return.
- Build: fm1-base; GitHub Actions `release.yml`.

### FRASIL (styvesgoupil/frasil) - MPL-2.0, v3.3, on fm1-base (`base/`)
**Overlap: LOW.** An ambient drone instrument: tap a key to **latch** a drone (note or chord in key); three layers per voice into a big shimmer/freeze reverb; GLINT = icy FM bells by hand, arpeggio or sequence (SPARKLE lets glints fall on the notes your drones hold); BASS below; three LFOs. 1,364 installs. Code: `app/app.c` 8,140 lines, `engine/core.c` 5,974 (large, single files). French + English docs, RELEASING.md. Useful UI idea: latch-a-drone on tap.

### AISLING (stephencummins/fm1-aisling) - GPL-3.0, v1.4, fork of NACHTFAHRT (so AMB-1 lineage)
**Overlap: MEDIUM (inherits NACHTFAHRT's lead that "answers you").** Generative Irish ambient: harps in a jig's threes (loops of 12 and 9 steps, every third accented), a flute over a drone, surf/wind/rain; eight pieces play forever; the lead answers what you play. `firmware/src/dsp/amb.c` 7,140 lines + `tests/host/amb_test.c` 6,669 lines. Visualiser paints an Irish landscape. Cites fm1_open only for hardware facts.

### Quick pass (README + generator code skim)
| Firmware | License / base | How it generates | Notable code | Overlap |
|---|---|---|---|---|
| **DRIFT** (FBNFRTG/drift-fm1) | GPL-3.0, Felucca fork | One track of a repeating **generative Euclidean sequencer**: bars, note count, duration, probability, direction, interval, chaos, timing variations; 0.9.6 adds deterministic short/long rhythm pairs. Warm pads/plucks, spring-to-shimmer reverbs. | Felucca UI (`ui_graph.c`, `ui_input.c`), `drift_ui.c` | LOW |
| **Bunker Evolved** (kidbee85-beep/bunker-evolved) | GPL-3.0, Felucca 1.6.1 fork | Four layers from 64 sound recipes, 24 worlds, 24 motifs, 32 scales. GROW varies phrases; **seven EVOLVE processes** in `bunker_mutate()` (`firmware/firmware/src/bunker_gen.c:35`): e.g. ORBIT (rotate the pattern keeping every note), MIRROR (swap two steps), BREATH (velocity/chance only, never pitch), single-note moves snapped to the scale (`scale_mask`). Euclid fills `tl_euclid()` (ui_tools.c:125). | big Felucca UI test suite (`tests/ui_test.c` 9,934 lines) | LOW-MED (motif + evolve processes) |
| **Unholy Union** (actuallysparky/...generative-drone-firmware) | GPL-3.0, Felucca fork | "Immaculate Permutation" rolls an arrangement in one key (pad, sequence, chord arp + a voice for your hands): `holy_generate()` (`firmware/src/holy.c:54`) from a recipe, `holy_evolve()` (holy.c:162) from a seed; "keep a sermon you like, evolve it, or reveal another". | same Felucca tool code as Bunker (`tl_euclid`) | LOW |
| **Niagara Drift** (evanyerburgh/niagara-drift) | GPL-3.0, Felucca platform (names fm1-base) | Lyra-8/Subharmonicon-style two VA drones that breathe and drift; **WANDER** picks scale notes over drone I at random gaps (`wander_run()`/`wander_gap()`, `firmware/src/dsp/drone.c:1154/182`). Scenes on white keys, key pressure glides into them. Also an fm1-dock module. | `app/look.c` (2,930 lines) animated visuals incl. `lk_life_drift()`; CI with tests + Claude Code review workflows | LOW |
