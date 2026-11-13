# Murmuration: UI and Visual Design Concept

*Firmware working name: **Murmuration** (short form **Murmur**). Target: m-vave FM1 custom firmware plus a browser emulator.*
*Status: draft v2, 2026-11-13. Hardware layout now confirmed from the fm1-emu emulator and the official kit (Part 5); a few details still to check on a real unit are listed there.*

---

## Part 1: The idea in plain language

### The picture in your head
Imagine a night sky. Each note the synth can play is a small glowing bird. At first the birds **wander**: they drift around, and whichever bird the music "looks at" gets sung, so the melody is random but always in key. Slowly they start to **flock**: they find each other and fly toward a shape. When they all land, they form a **constellation**, and that constellation *is* the melody: a short loop you can hum (**Motif locked**). After a while a gust hits, the birds **scatter** in a shower of sparks, a few notes change, and the whole cycle starts again.

So the screen is never decoration. **Where a bird is tells you what note it is.** Higher on screen means higher pitch. The faint horizontal lines across the sky are the notes of the current scale, like lines of latitude. When the flock settles onto the constellation, you are literally watching the melody form.

### The four moods
| State | What you see | What you hear |
|---|---|---|
| **Wander** | Cool, deep blues. Birds drift slowly with long soft trails. Faint stars. | Soft, round FM tones. Notes are random but stay in the scale. Gentle, a bit sparse. |
| **Flock** | Northern-lights aurora (teal, violet, pink) rises behind the birds. They group up and start to follow each other. | Tones get a little brighter. The same few notes start repeating more and more. You can feel a tune forming. |
| **Motif locked** | Birds snap onto bright gold stars joined by lines: a constellation with its own name (e.g. "The Silver Heron"). Each star flashes as its note plays. | A clear, bell-like loop, plus a quiet pad on the home note underneath. This is the "hook". |
| **Scatter** | A burst of ember-red and yellow sparks. The constellation breaks; birds fly outward. | A short, shimmery, metallic flourish, then a couple of notes in the loop have changed. |

### What makes it feel "premium"
- One dark, deep stage that fills the whole window. Controls float over it on frosted glass, so the sky is always the hero.
- Big, chunky knobs with musical names and friendly value words ("Restless", "Heavy", "Blossom") instead of numbers.
- Everything that moves is tied to the sound: a bird flashes and sends out a ripple at the exact moment its note plays.
- Colour always means something: mood colours say *which state* you are in; note colours say *which note* it is.

---

## Part 2: Visual identity

### Name lockup
- **Wordmark:** `MURMURATION` in the system font, light weight (300), wide letter spacing (0.32em), all caps. The two **U**s are tinted with the current state colour so the logo quietly changes with the music.
- **Glyph:** a small swirl of 9 dots of decreasing size along a spiral (a murmuration seen from below). The dots take the current state palette.
- **Sub-line:** `for m-vave FM1 · emulator preview` in small caps, secondary text colour.
- **Short form** for tiny spaces (the device screen, the browser tab): `MURMUR`.

### Colour system

**Base "night" neutrals (always on)**

| Token | Hex | Use |
|---|---|---|
| `night-0` | `#04050D` | Deepest background, edges of the sky |
| `night-1` | `#070A1A` | Main background |
| `night-2` | `#0E1330` | Raised panels (under the glass) |
| `glass` | `rgba(16, 22, 52, 0.55)` + 18px blur | Floating panels |
| `hairline` | `rgba(170, 190, 255, 0.14)` | Panel borders, dividers |
| `text-1` | `#EEF2FF` | Main text (contrast 17.9:1 on `night-1`) |
| `text-2` | `#A3AED3` | Secondary text (8.6:1 on `night-1`) |
| `text-3` | `#6B769C` | Hints only, never essential info (4.6:1 on `night-1`) |

**State palettes (mood colours).** Each state has a primary, a secondary, a highlight and a glow. The whole page cross-fades between them over about 1.5 seconds when the state changes.

| State | Primary | Secondary | Highlight | Glow / sky tint |
|---|---|---|---|---|
| **Wander** | Drift Blue `#4FA3FF` | Deep Tide `#2B4BD8` | Mist `#9BE7FF` | `#0B1A4A` |
| **Flock** | Aurora Teal `#2EF2B5` | Aurora Violet `#9B5CFF` | Aurora Pink `#FF5FD2` | `#16123F` |
| **Motif locked** | Star Gold `#FFD66B` | Halo Amber `#FFB13B` | Star White `#FFF6DC` | `#1E1630` |
| **Scatter** | Ember `#FF6A3D` | Spark Red `#FF2E63` | Flash Yellow `#FFE45C` | `#2A0E1E` |

**Note spectrum (information colours).** Each of the 12 pitch classes has a fixed hue so a note always looks the same in the motif ribbon, the scale wheel and the device LEDs. It runs round the colour wheel in semitone order.

| C | C# | D | D# | E | F | F# | G | G# | A | A# | B |
|---|---|---|---|---|---|---|---|---|---|---|---|
| `#FF5A6E` | `#FF7A45` | `#FFA234` | `#FFC93C` | `#E4EA4A` | `#9BE15D` | `#3FD98A` | `#2EDCC8` | `#3BB8FF` | `#5B8CFF` | `#8E6BFF` | `#D45CFF` |

Rule: mood colours go on the sky, the birds, the glass edges and the logo. Note colours go on anything that shows a specific note (pills, wheel segments, device LEDs). Note names are always printed as text too, so colour is never the only clue.

### Typography (system fonts only, nothing downloaded)
- **Display / UI:** `-apple-system, BlinkMacSystemFont, "SF Pro Display", "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif`
- **Numbers on knobs and tempo:** `ui-rounded, "SF Pro Rounded", -apple-system, sans-serif` (soft, friendly digits on a Mac; falls back cleanly elsewhere)
- **Technical bits (seed code, device screen labels):** `ui-monospace, "SF Mono", Menlo, Consolas, monospace`
- Scale: 11 / 13 / 15 / 20 / 28 px. Labels in small caps with 0.14em spacing. Tabular figures for anything that counts.

### Motion language
- **Wander:** slow, curvy, floaty. Movement follows an invisible wind field. Long, soft trails (about 26 frames).
- **Flock:** movement becomes aligned; birds bank and turn together. Trails shorten a little and warm up.
- **Motif:** decisive. Birds ease onto their stars with a slight overshoot (spring), then hold, breathing gently. Constellation lines draw themselves in step order.
- **Scatter:** fast and short. One outward burst, sparks with gravity that fall and fade within about 1 second. A tiny camera shake (2px).
- **Note hits:** the bird brightens, and a thin ring ripples out (about 400 ms). On the beat, never between.
- **Interface:** knobs and panels respond within one frame; state cross-fades take 1.2 to 1.5 s; nothing bounces for no reason.

---

## Part 3: The emulator web app

One screen, no page changes. The sky fills the whole window and the panels float on it.

```
+---------------------------------------------------------------------------------+
| (swirl) MURMURATION        [ Wander > Flock > Motif > Scatter ]   Tempo  [Start] |
+-------------+-------------------------------------------------+-----------------+
|  FM1 device |                                                 |  Scale wheel    |
|  (screen,   |              THE SKY (birds, trails,            |                 |
|   LEDs,     |              scale lines, constellation)        |  Seed           |
|   keys)     |                                                 |  fingerprint    |
|             |                                                 |  + constellation|
|             |                                                 |    name         |
+-------------+-------------------------------------------------+-----------------+
|  Motif ribbon:  [D4] [F4] [A4] [ . ] [G4] [E4] [C5] [A4]    lock meter          |
|  ( Drift ) ( Settle ) ( Gravity ) ( Spread ) ( Scale ) ( Bloom ) ( Density ) ( Seed ) |
+---------------------------------------------------------------------------------+
```

1. **Header bar.** Lockup on the left. In the middle, the **lifecycle stepper**: four pills (Wander, Flock, Motif, Scatter). The current one glows in its mood colour and fills like a progress bar as the state runs its course. Click a pill to jump there. On the right: tempo (drag or arrow keys), volume, **Auto** cycle on/off, **Lock** and **Scatter** performance buttons, the **Reduce motion** switch, and the big **Start sound** button.
2. **The sky (centre).** Birds, trails, scale lines with note names at the right edge, the constellation, ripples, sparks. A faint label in the top-left corner of the sky gives the state and a one-line explanation ("Notes are drifting freely through D Dorian").
3. **FM-1 device (left).** The 240x240 screen shown at real pixel size, and under it a drawing of the real FM-1 front panel with all 41 LEDs live. Click the panel to open it full size: you can turn its knobs and press its buttons and keys. This is where the live emulator will plug in later.
4. **Scale wheel (right, top).** 12 segments in a circle. Notes in the scale glow in their note colour; the root has a gold ring. Click a segment to change the root. Arrows change the scale. The note that just played pulses.
5. **Seed fingerprint (right, bottom).** A unique rosette drawn from the seed number, like a fingerprint for the "personality" of the random engine. Same seed means same drawing and same musical behaviour. Under it, the current constellation's name and a dice button for a new seed.
6. **Motif ribbon (bottom).** The remembered loop as 8 rounded pills. Each pill shows the note name, sits higher or lower by pitch, and gets more solid the longer it has stayed the same (that's "confidence"). The playing pill lights up. Click a pill to **pin** it (it won't change when the flock scatters). The lock meter on the right shows how locked the loop is (0 to 100%).
7. **Hero knobs (bottom).** Eight big knobs, described next.

### Hero controls
Each knob is large (76 px), with a coloured arc that follows the mood palette, a glowing pointer dot, the name above and a friendly value word below. Drag up/down, scroll, or use arrow keys. Double-click resets. Hold Shift for fine control.

| Knob | What it does musically | Value words |
|---|---|---|
| **Drift** | How restless the birds are and how often the loop gets rewritten while wandering. | Still, Breezy, Restless, Gale |
| **Settle** | How quickly wandering turns into a locked motif, and how long the motif holds before it scatters. | Fleeting, Easy, Patient, Devoted |
| **Gravity** | How strongly birds are pulled to their stars (and how heavy they feel). | Feather, Pull, Heavy, Black hole |
| **Spread** | Pitch range (1 to 3 octaves) and how hard the scatter burst is. | shown in octaves, e.g. "2.0 oct" |
| **Scale** | Which scale the notes snap to (stepped knob). | Major, Dorian, Lydian, Mixolydian, Minor, Phrygian, Pentatonic, Hirajoshi |
| **Bloom** | How much new notes grow out of earlier ones (small steps from neighbours) instead of being fully random; also adds little grace notes. | Bud, Grow, Blossom, Overgrown |
| **Density** | How many birds there are and how few rests. | "18 birds" |
| **Seed** | Picks the random "personality". Same seed, same journey. | `#3A7F` style code |

On the FM-1 these sit on the 7 encoders (Spread is GLO + KNOB1; see Part 5). Each on-screen knob prints its encoder name underneath, so the page teaches the hardware.

Keyboard: **Space** start/pause, **L** lock now, **S** scatter now, **N** new seed, **1 to 4** jump to a state, **M** mute, **R** reduce motion.

---

## Part 4: Accessibility
- **Contrast:** all essential text is at least 7:1 on its background (see the neutral table). Hint text (4.6:1) never carries essential information.
- **Colour is never alone:** every state also has a written name and an icon shape (Wander = open circle, Flock = three dots, Motif = star, Scatter = burst). Every note pill and wheel segment shows the note name.
- **Reduced-motion mode:** switch in the header, and turned on automatically if the computer's "Reduce motion" setting is on. It: slows bird movement to about a third, shortens trails, removes camera shake and sparks (scatter becomes a soft fade), freezes the aurora into a still gradient, and replaces ripples with a gentle brightness change. Sound is unaffected.
- **Keyboard:** every control is reachable with Tab; knobs are proper sliders for screen readers (name, value and value word are announced). State changes are announced politely ("Motif locked: The Silver Heron").
- **Sound:** nothing plays until you press Start. Volume control and mute are always visible.
- **Flashing:** no full-screen flashes; scatter brightness peaks are small and well below 3 flashes per second.

---

## Part 5: On-device UI plan (the real FM-1)

**Confirmed hardware** (from the fm1-emu emulator's panel code and notes, `vendor/fm1-emu/crates/fm1-live/src/panel.rs`, `docs/recon.md`, and the official kit header `vendor/fm1_open/sdk/include/fm1.h`). Reference picture: `ui/screenshots/ref/fm1-panel.png`.
- **Screen:** 240x240 full-colour LCD (ST7789, RGB565), in the middle of the panel.
- **Left:** MASTER volume pot plus three endless encoders: SELECT, PRESETS, ALGORITHM. OCT- and OCT+ buttons under them.
- **Right:** four endless encoders, KNOB1 to KNOB4, over two rows of six buttons: FX SCL ENV LFO EDIT GLO / HOME SAVE ARP SEQ PLAY REC.
- **Bottom:** 27 pill-shaped note keys, F3 to G5 (16 white, 11 black).
- **LEDs:** 41, one under every button and every key (`fm1_led_set(0..40, on)`: 0 to 13 buttons, 14 to 40 keys). They are **single-colour** (amber; PLAY is green) and can be dimmed by fast blinking. So all the *colour* lives on the screen; the LEDs carry *brightness and rhythm*.
- Still to confirm on a real unit: exact LED colour, how smooth the dimming looks, and the screen's refresh speed.

### The screen (240x240, full colour) — what the emulator's device panel shows today
| Area | Pixels | What it shows |
|---|---|---|
| Header | y 0 to 24 | `MURMUR` in the state colour, tempo, and a state badge (WANDER / FLOCK / MOTIF / SCATTER) |
| Mini sky | y 26 to 176 | The birds as small glowing squares on the state-coloured night gradient, root-note lines, and in Motif the constellation joined by lines. Same palette and same "height = pitch" rule as the big sky. |
| Motif bars | y 182 to 226 | The 8 steps as bars in their note colours (height = pitch, brightness = confidence), a white tick over the playing step, a small mark under pinned steps |
| Lock bar | y 232 to 235 | How locked the loop is, 0 to 100% |
| Knob pop-up | centre | Turning any encoder shows its name, a big value word and a bar for 1.6 s |

Firmware notes: only the mini sky and the motif bars change every frame; the header redraws on change. Use the SDK's 240x16 DMA strips (`FM1_SCREEN_DMA_PIXELS`) and aim for 30 fps. Colours are converted once to RGB565.

### Encoders (the hero controls)
| Encoder | Murmuration control |
|---|---|
| KNOB1 | **Drift** |
| KNOB2 | **Settle** |
| KNOB3 | **Gravity** |
| KNOB4 | **Bloom** |
| SELECT | **Scale** (steps through the 8 scales) |
| PRESETS | **Seed** (one click = next seed) |
| ALGORITHM | **Density** |
| GLO held + KNOB1 | **Spread** (GLO + KNOB2 = tempo) |
| MASTER pot | Volume (hardware) |

### Buttons
| Button | Action | LED |
|---|---|---|
| PLAY | Start / stop | green, on while running |
| REC | Lock the motif now | on in Motif, glows up during Flock |
| FX | Scatter now | blinks during Scatter |
| SEQ | Auto-cycle on/off | on when auto |
| SCL | Next scale | dim |
| EDIT | Edit mode: the first 8 white keys pin/unpin motif steps | on in edit mode |
| HOME | Back to the main screen | dim |
| OCT- / OCT+ | Shift the key range | (reserved) |
| ENV, LFO, ARP, SAVE | Voice pages and saving (later) | |

### Keys and key LEDs
- **Key LEDs show the scale:** in-scale keys glow softly, the root key brighter. When a note plays, its key flashes, so you see the melody run across the keyboard.
- **Pressing a key** sets the root note (and plays it). In EDIT mode, white keys 1 to 8 pin steps instead.

### Live emulator later
The left panel of the mockup draws its own copy of the panel. Once `emulator/DEV-LOOP.md` documents the embed, the `#device` block in `index.html` can be replaced by the live emulator in an iframe (`?fw=...&embed=1`) running the real Murmuration firmware; the rest of the page stays the same.

## Part 6: Technical section

### Files
- `ui/mockup/index.html` (page structure), `style.css`, `engine.js` (birds, scale, motif, lifecycle, scheduler), `audio.js` (FM voice), `sky.js` (big sky), `panel.js` (FM-1 panel, 240x240 screen, LEDs), `ui.js` (knobs, ribbon, wheel, fingerprint, main loop). Plain relative links, no network requests, no fonts, no libraries. Opens from Finder (`file://`) and works as a static site.

### Rendering
- Three stacked canvases: **aurora** (drawn at 1/6 resolution and scaled up, which gives free blur), **stars** (static, drawn once per resize), **main** (birds, trails, lines, sparks; cleared each frame, additive blending).
- Glows are pre-rendered radial sprites per colour (offscreen canvases) and stamped with `drawImage`; no `shadowBlur` in the hot loop.
- Trails are stored as short position histories and drawn as fading segments, so there is no ghosting from alpha-fade tricks.
- Device screen is a real 240x240 canvas (the FM-1's resolution), shown with `image-rendering: pixelated`.
- Budget on a MacBook: max 48 birds, 400 sparks, about 1,500 draw calls per frame. Device-pixel-ratio capped at 2.

### Simulation model (shared idea with the firmware)
- **Pitch is position.** A bird's vertical position, quantised to the current scale over the Spread range, is its note. Horizontal position sets stereo pan.
- **Birds** have position, velocity and mass. Forces: wind field (Drift), separation (always), alignment and cohesion (rise with lock), attraction to their assigned star (lock x Gravity), damping, soft walls.
- **Stars (anchors):** one per motif step, spread left to right in step order; their height is the motif note. So the constellation is the melody contour.
- **Each step:** with probability `lock` the stored motif note plays; otherwise a random bird from that step's group plays its current note (Marbles-style: random, but in scale). With probability `Drift x (1 - lock)` that note is written into the motif (Turing Machine-style drift). With probability `Bloom`, the written note is instead a small step (plus or minus 1 to 2 scale degrees) from a neighbouring motif note (Bloom-style growth).
- **Lifecycle:** Wander (lock 0 to 0.15) for 2 to 8 bars, Flock (lock ramps to 1) for 3 to 8 bars, Motif (lock 1) for 4 to 16 bars, Scatter (1 bar, burst impulse, `Spread x 60%` of unpinned steps mutate). Settle sets the bar counts.
- Deterministic PRNG (mulberry32) from the Seed, so a seed always replays the same journey.

### Audio (Web Audio)
- **Voice:** 2-operator FM (sine modulator into sine carrier frequency), 10-voice pool, per-voice amp and modulation-index envelopes, stereo pan from bird position.
- **Per-state timbre:** Wander ratio 1:1, low index, long release (soft); Flock ratio 2:1, medium index; Motif ratio 3.5:1 with a fast index decay (bell); Scatter ratio 1.414:1, high index, short (metallic sparkle).
- **Bed:** a quiet FM pad on the root and fifth that swells in Motif.
- **FX:** feedback delay (dotted 8th, low-passed) and a convolution reverb whose impulse is generated in code from decaying noise; master compressor.
- **Sync:** a look-ahead scheduler (25 ms tick, 120 ms horizon) schedules notes on the audio clock and puts a matching visual event in a queue. The render loop fires each flash when the audio clock reaches it, so light and sound land together. Without audio, the same scheduler runs on the page clock.

### Testing hooks
- URL parameters for checking looks: `?state=wander|flock|motif|scatter` starts in that state; `?reduced=1` forces reduced motion; `?seed=1234` sets the seed.

### Notes for the firmware port
- The model above needs no floats if needed: positions in 16.16 fixed point, 16 birds is plenty on-device.
- The emulator's device screen (`drawLCD` in `panel.js`) is the reference design for the firmware's own screen code.
