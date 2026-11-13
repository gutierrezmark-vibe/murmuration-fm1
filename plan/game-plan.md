# MURMURATION: game plan for a generative FM-1 firmware

*v1, 13 Nov 2026. Pulls together the five research agents' reports. Previous draft: `game-plan.backup-20261113-071049.md`.*

## The pitch (one breath)
A flock of glowing notes wanders across a night sky. Turn **Settle** and the birds come home to roost, one per beat, until they lock into a melody. The melody is drawn as a named **constellation** ("The Silver Heron") and it keeps breathing as new hatchling notes grow from it and fly off. Every so often a gust **scatters** the flock. When it settles again, the new tune shares notes with the old one: wander, flock, hold, slip free, repeat.

**Why it's unique** (from the community survey, 201 Hub firmwares checked):
- Every single ingredient exists somewhere: Manifold swarms, ZEN-1 has a koi pond, Tessera has a lockable Turing machine, AMB-1 grows patterns.
- **Nobody's flock remembers a tune and comes back to a related one.** The motif memory plus the full Wander → Flock → Motif → Scatter cycle is ours, and so are the sweeping beam and the short-lived hatchlings.
- **The name "Murmuration" is unused** on the Hub.

## What we found (five workstreams, all done)
| Workstream | Headline | Where |
|---|---|---|
| Official SDK | FM-1: 240 MHz dual-core JieLi chip, 512 KiB RAM, **240×240 colour screen**, 27 keys + 14 buttons (41 LEDs), 7 endless knobs, stereo 44.1 kHz. M-VAVE's sound engine **and** sequencer are a sealed binary; we could only drive them from outside. | `research/official-sdk.md` |
| Community firmwares | 201 on the Hub (175 GPL, 19 MPL); about 37 play themselves. Everyone builds with JieLi's **Linux** compiler (Docker on a Mac, or GitHub Actions via the shared `zvenson/fm1-build`). Almost nobody uses M-VAVE's sealed engine. | `research/community-firmwares.md` |
| Generative engines | Marbles and Turing Machine read from real source; the Murmur hybrid spec v0.1, with three backup ideas (Tidepool, Constellation, Lichen). Estimated cost: about 2% of one core, under 2 KB RAM. | `research/generative-engines.md` |
| Listening lab | Browser page that plays the real Murmur engine (JS that mirrors the C spec 1:1). 10-minute smoke test: all 4 states reached, always in scale, seeds repeat exactly. | `research/generative-lab/index.html` |
| Emulator | Joakim's full-chip emulator running locally. Felucca, AISLING, x0x and **M-VAVE's official V15 all boot and make sound** (headless test). Drop-in folder for our builds; `listen.mjs` records WAVs and screenshots from scripted key presses. | `emulator/` (double-click **Start Emulator.command**) |
| UI | Night-sky design: birds with light trails, a colour mood per state, a constellation when locked, a live FM-1 panel with all 41 LEDs, FM sound. | `ui/mockup/index.html`, `ui/design-concept.md` |

**Not yet seen in a real browser:** the lab, the mockup and the emulator page. The agents couldn't open browsers inside the sandbox, so Mark's first look is the real test.

## Decisions taken (by the lead; Mark can overrule)
1. **Base: fork AMB-1 / fm1-base** (Charles Vestal, MPL-2.0).
   - It already plays itself and has its own FM voices, reverb and echo.
   - The code is small and clean.
   - MPL only covers the borrowed files.
   - Fallbacks: Dinghy (GPL, bare template); an fm1-dock module for safe on-device trials.
   - The official M-VAVE app route is parked: its sealed engine and Windows-only build make it the hard road.
2. **Engine as a stand-alone C module** (`murmur.c`): no hardware calls, notes out only. The same file compiles for the device, for a computer test harness and (later) for the official app or fm1-dock. The JS in the lab stays its 1:1 twin, so we tune by ear in the browser first.
3. **Change the picture from "pond" to "sky".** A round pond with pitch from the centre clashes with ZEN-1's koi pond.
   - **Time** runs left to right: a sweeping **dawn line** crosses the sky once per bar, replacing the lighthouse beam.
   - **Height** is pitch.
   - **The motif lock is a constellation.**
   - The UI already does this. The engine maths changes only slightly: the angle becomes an x-position that wraps.
4. **One set of control names.** The engine spec and the UI mockup used different names; we use the engine's, since they're tied to tested code:

| FM-1 knob | Control | UI mockup name it replaces |
|---|---|---|
| KNOB1 | **Settle** | Settle |
| KNOB2 | **Slip** | (new) |
| KNOB3 | **Grow** | Bloom |
| KNOB4 | **Wind** | Drift |
| SELECT | **Harmony** (Scale with SCL) | Scale |
| PRESETS | **Seed** / patterns | Seed |
| ALGORITHM | **Birds** | Density |
| GLO + KNOB1 | **Altitude** | Spread |
| (gone) | | Gravity (folded into Settle) |
| tempo control | **Spin** (tempo) | |

Buttons: PLAY start/stop, **FX = Scatter!**, REC = hold the motif, SCL = next scale, EDIT = pin notes with the keys, SEQ = auto-cycle.

## Sound design (added 13 Nov after Mark's questions)
We own the whole synth (AMB-1 base), so all of this is in scope.

| Section | What it is | Where it lives on the FM-1 | Source to borrow from |
|---|---|---|---|
| **Voice** | FM tone: brightness (mod index), algorithm, ratio, attack, release, detune; presets (Glass, Choir, Bell...). A **Mood link** amount ties brightness and envelope to the flock state. | ENV, LFO, EDIT pages | AMB-1 FM bells and pads (MPL-2.0) |
| **Layers** | **Flock** = lead birds. **Ground** = bass or drone following the motif root, changing only when the motif changes. **Wingbeats** = soft percussion from birds brushing the sky's edge (Tombola idea); it firms into a steady pattern in Motif and falls apart on Scatter. Mute and level per layer. | A layer page; long-press keys to mute | AMB-1 bass; **Del Rio** percussion (fm1-base, MPL-2.0); AMB-1 Euclid helper |
| **Effects** | **Sky** (plate reverb), **Echo** (tempo-synced tape delay), **Shimmer** (octave-up reverb tail), **Gust** (feedback burst on Scatter) | **FX** button = effects page. Scatter moves to **hold FX** or **SEQ** (to decide) | AMB-1 plate reverb and tape echo |

**Processing budget** (to measure in the emulator before the FM-1 arrives):
- The flock brain is about 2% of one core.
- Sound is the real cost. Starting budget: 8 bird voices, 1 Ground voice, Wingbeats percussion, reverb and echo.
- Use fm1-base's **second core** for the effects.
- Add a **voice guard** that drops the oldest or quietest notes when the audio deadline gets tight (2.9 ms per 128-sample block, about 697k cycles per core).
- Release rule: never above about 70% of a core in the worst-case preset.

## Roadmap
| Phase | Goal | Done when | Needs from Mark |
|---|---|---|---|
| **0. Look & listen** (now) | Mark tries the lab, the mockup and the emulator | Mark says "yes, that's the vibe", or what to change | 15 minutes, headphones |
| **1. Tune by ear** | Retune the lab to the sky picture and the agreed names; add presets ("Starling", "Heron", "Fireflies") | 3 presets Mark likes | Listening notes |
| **2. Engine in C** | `murmur.c` plus a computer test harness that writes WAVs, checked note-for-note against the JS twin | Same seed gives the same notes in C and JS | none |
| **3. Build pipeline** | Fork fm1-base/AMB-1; build `.fwsc` files | A Murmur `.fwsc` builds from source | A choice: **GitHub Actions** (needs a GitHub account and a public repo; GPL/MPL want the source public anyway) or **Docker on the Mac** (install Docker Desktop and allow `pkgman.jieliapp.com` + `gitee.com`) |
| **4. Hear it in the emulator** | Murmur boots in `emulator/`; scripted listening tests pass | `listen.mjs` passes; Mark plays it in Safari | none |
| **5. Device UI + sound pages** | The sky on the 240×240 screen, key LEDs flock with the notes, knob pages, plus Voice, Layers and FX pages and a CPU check of the worst-case preset | Mark can play it with no manual | Feedback |
| **6. Real FM-1** | First flash, with a tested way back to stock | It plays on the hardware; restore confirmed | An FM-1. Back up projects, voices and samples first |
| **7. Share** | Publish on the Firmware Hub, "Built from source" badge | Listed on the Hub | Mark's OK to publish |

**Safety for phase 6:** test first as an **fm1-dock module** (it falls back safely if it crashes), then as a full firmware. The worst case, a crash before USB starts, is recoverable only with the chip's built-in rescue mode via a small RP2040 dongle, so we test hard in the emulator before touching hardware.

## Open questions for Mark
1. Does the sky picture and the name Murmuration work for you?
2. Do you have an FM-1 on hand?
3. Builds on GitHub (cloud) or Docker on your Mac?
4. Is it OK to make the project public on GitHub? The licences expect the source to be published with each release.

## Known gaps
- From memory, not source (marked "unverified" in the doc): OXI One, Tombola internals, Bloom v1 and Wogglebug details. These are inspiration only; nothing depends on them.
- Not proven: that an fm1_open (V14) build runs in the emulator. Irrelevant if we go with fm1-base.
- Blocked from this Mac: `pkgman.jieliapp.com`, `gitee.com`, other `*.github.io` sites (for example the AMB-1 web demo).
