# Murmuration 2: bouncing notes (the MVP spec)

Written 16 Nov 2026 after Mark's feedback on v1: the bells and chimes sound cheap, there's no page to edit the
synth (ADSR, filter, LFO), and the notes feel stiff, with little movement. He wants the feel of **Bouncy Notes**
(Dillon Bastan) and the **OP-1's Tombola** sequencer. This is a second try, built as a **minimum viable product**
so Mark can hear whether he likes the direction. v1 is kept: git tag `v1-flock`, backup
`backups/v1-flock-before-v2.backup-20261116-085731.tgz`. All v2 work is on branch `v2-bounce` (and helper branches
merged into it). `main` is not touched until Mark approves.

## The idea in one paragraph
Balls bounce inside a slowly spinning shape in a night sky. Every wall of the shape is a note of the scale; a ball
hitting a wall plays that wall's note, louder and brighter the harder it hits. Gravity pulls the balls down,
Spin turns the shape (the moving walls throw the balls about, so it never settles), Bounce sets how lively they are,
and Wind blows them gently and kicks a ball that has come to rest, so the rhythm keeps speeding up, slowing down
and tumbling. Press a key and a new ball drops in that sings **its own note** on every bounce (Bouncy Notes style).
The sound is a real synth with pages for its envelopes, filter, LFO and effects.

## What we build on
- **Sound and synth pages: Mighty Arp** by Nick Culbertson (`vendor/community/FM1-Mighty-Arp`, MPL-2.0,
  github.com/NickCulbertson/FM1-Mighty-Arp, fm1-base submodule at b0976f2). Its engine (`app/dsp/engine.c`): 10
  voices on both cores, 4-op FM with 8 algorithms, a band-limited saw (so plain subtractive sounds too), amp ADSR,
  low-pass filter with its own ADSR, key track, LFO (sine/tri/square/S&H/drift; vibrato, tremolo, filter, PWM),
  mono/legato/glide, chorus, ping-pong delay, reverb with shimmer, CPU voice shedding. Its pages (SPEC.md) already
  use the panel's ENV, LFO, EDIT and FX buttons. **We fork Mighty Arp as the new firmware/**, keep its sound and its
  sound-editing pages, and replace the arp as the main note source with the bounce engine.
- Keep Mighty Arp's ARP, SEQ and KEYS modes (they cost nothing); BOUNCE is added as the first mode and the boot mode.
- Credits (README, fm1.toml `credits`, manual, About): "Sound engine and synth pages from Mighty Arp by Nick
  Culbertson (Moby Pixel), MPL-2.0. Built on fm1-base by Charles Vestal and felucca-bsp, from Felucca by Leo
  Kuroshita (Hügelton Instruments). Murmuration v1 was a fork of AMB-1 by Charles Vestal." Keep every MPL-2.0
  header in files we take; our new files get an MPL-2.0 header, Copyright (C) 2026 Mark Gutierrez.
- Identity stays Murmur: title Murmuration, name Murmur (murmur.fwsc), id_prefix FM-1_6876, splash says MURMUR.
  **Own save tag "MUR2"** (never misreads a v1 or Mighty Arp save).

## The bounce engine (firmware/app/bounce/bounce.{c,h}, twin ui/v2/bounce.js)
Plain C, no hardware calls, float, no 64-bit multiplies, no malloc. A JS twin with the same constants and the same
xorshift32 random numbers, so the browser and the device behave alike (not bit-exact: C float vs JS double; good
enough for the MVP).

**World.** Units: the shape's circumradius R = 1. Fixed step dt = 1 ms (1 kHz), sub-stepped from the audio render
(as many steps as the block covers), so timing doesn't depend on the screen. Up to **8 balls**, each with
position, velocity, radius (0.035..0.07: a ball's octave, bigger = lower), its note mode (wall or own note), a
colour index, a cooldown and a short trail (for the screen).

**Shape.** A regular polygon, **SIDES 3..8** (default 5), centred, rotating at angle θ(t), angular speed ω from
SPIN. **SIZE** scales the shape (0.5..1.0 of the play area: smaller = faster rhythms); internally the balls'
world scales with it.

**Each 1 ms step:**
1. Forces: gravity (down, screen frame) g = GRAVITY x 0..4 R/s²; wind = a slowly wandering 2-D force (two smoothed
   random walks, a few seconds per change) of strength WIND x 0..1.5 R/s²; tiny air drag (v *= 1 - 0.05 dt).
2. Move: v += a dt; p += v dt. Speed clamp 6 R/s.
3. Walls: for each edge (inner normal n, distance d from the centre to the edge = R cos(π/N) x SIZE), penetration
   = (p·n_out) + r - d. If > 0 and the ball moves into the wall relative to the wall's own velocity at the contact
   point (u = ω × contact): relative normal speed s = (v - u)·n_out > 0. Then: v_n' = -BOUNCE_e x s (along n_out),
   tangential relative velocity x 0.9 (friction, so a spinning wall grips and throws the ball), push the ball back
   inside. BOUNCE maps to restitution e 0.35..1.05 (default 0.85; above 1 adds energy, the speed clamp keeps it
   sane).
4. Ball-ball: simple equal-mass elastic collisions (no note) so they knock each other about.
5. Safety: a ball outside the shape (numerical slip, a SIDES/SIZE change) goes back to near the centre.
6. Rest kick: a ball whose speed stays under 0.08 R/s for 1.5 s gets a random upward kick of 1..2.5 R/s if
   WIND > 0 (WIND = 0: balls may come to rest and go quiet, which is allowed).

**Notes.** A wall impact with relative normal speed s > 0.12 R/s and the ball's cooldown (35 ms) over plays a note:
- Wall balls: the note = the wall's scale degree + the ball's octave offset. Wall k (0..N-1, going round) = scale
  degree k, so travelling round the shape climbs the scale; as the shape spins, different walls get hit and melodies
  appear. Root and scale from Mighty Arp's KEY and SCALE (the CHORDS page; SCL button = next scale). Base octave
  from OCT-/OCT+ (default the octave of C4).
- Key balls (dropped with a key): the note = the key's own note on every bounce, whichever wall.
- Velocity = 24 + 103 x min(1, s / 2.5)^0.7 (1..127). The synth's VELOCITY knob decides how much that changes
  level and brightness, so hard hits are bright and soft hits dark: movement in the sound itself.
- Length (gate) = LENGTH 20 ms..2 s (default 180 ms); the envelope's release follows.
- QUANTIZE OFF (default) / 1/32 / 1/16 / 1/8 at the tempo (SELECT; MIDI clock in through Mighty Arp's clock):
  a note waits for the next grid point. OFF is free time, the Tombola feel.
- Notes also go out over USB MIDI on the MIDI channel, as the arp's do.
- Pan: the impact's x position spreads the note a little left/right if the engine takes pan (else skip).

**Keys (BOUNCE mode).** A key press drops a new key ball from just under the top of the shape with a small random
sideways push. It sings the key's note. Balls are capped at 8: a new key ball replaces the oldest key ball,
or, if there are none, the newest wall ball. **BALLS** sets how many wall balls there are (0..8; key balls count
toward the 8 too). **REC = SHAKE**: every ball gets a random kick (2..4 R/s) and the shape a short spin burst;
the screen flashes. Hold SAVE (or whatever Mighty Arp uses to reset) = clear the key balls.

**Seed.** The starting positions and velocities come from a seed, so a preset starts the same way each time.

## Controls (BOUNCE mode)
| Control | Does |
|---|---|
| HOME | the bounce screen; knobs: **GRAVITY**, **SPIN** (centre = still, left = anticlockwise, right = clockwise, with a small dead zone at centre), **BOUNCE**, **BALLS** |
| HOME again | the bounce screen; knobs: **SIZE**, **WIND**, **LENGTH**, **QUANTIZE** |
| ALGORITHM | **SIDES** 3..8 |
| SELECT | tempo (as Mighty Arp) |
| PRESETS | the sound (Mighty Arp's sound list) |
| REC | **SHAKE** |
| PLAY | BOUNCE -> ARP -> SEQ -> KEYS (BOUNCE first; boots in BOUNCE and plays at once) |
| ENV, LFO, EDIT, FX, SEL, GLO, SEQ, ARP, SAVE | Mighty Arp's pages, unchanged: ENV = amp ADSR, again FILTER (cutoff, resonance, env amount, key track), again FILTER ENV ADSR; LFO = rate, shape, vibrato, tremolo, again PWM, filter; EDIT = algorithm, ratio, feedback, mod wave, again each operator; FX = delay, reverb (with shimmer), chorus; SEL = SOUND (tone, strike, detune, velocity), again VOICE (poly/mono/legato, glide) |

Defaults: SIDES 5, GRAVITY 35%, SPIN slightly clockwise (~0.4 rad/s), BOUNCE 0.85, BALLS 3, SIZE 85%, WIND 25%,
LENGTH 180 ms, QUANTIZE OFF, tempo 96, D Dorian, a **warm pluck** (not a bell: e.g. SAW PLUCK or an E.Piano; the
firmware agent picks the nicest non-bell sound and says which), delay and reverb on moderately.

## The screen (240 x 240, RGB565)
- **Night-sky palette** replacing Mighty Arp's synthwave one (it's one palette table, `pal[]` and the C_ defines in
  app.c): deep navy ground, pale sky-blue labels, warm gold values and "now" highlights, soft violet for dim things.
  The other pages keep their layout and just take the new colours.
- **Bounce screen** (HOME): faint stars; the shape as thin pale lines that turn as it spins; a wall **flashes gold**
  when struck (fading over ~250 ms) and shows its note name small at its middle while lit; balls as glowing dots with
  short fading trails, key balls a different colour from wall balls, size = octave; the knob row along the bottom
  (Mighty Arp's knob arcs); a state line at the top: BOUNCE, the sound's name, BPM (when QUANTIZE is on), the scale.
  Aim for the screen's normal frame rate; drawing must stay cheap (the control task).

## The browser MVP (ui/v2/index.html; v1's ui/mockup stays as it is)
Opens from Finder (file://): classic `<script src>` files only, no ES modules, no fetch, no server. Uses
`ui/v2/bounce.js` (the twin). A drawn FM-1 with the 240 x 240 screen scaled up showing the same bounce screen, the
knobs as on-page controls, the pages as tabs. Sound: a WebAudio poly synth (8 voices) with the same page names and
knobs as the firmware: oscillator (saw, square, triangle, sine; a second detuned oscillator; simple 2-op FM tone),
amp ADSR, low-pass filter (cutoff, resonance, env amount, key track) with its own ADSR, LFO (rate, shape; vibrato,
tremolo, filter, PWM-ish), velocity to level and brightness, chorus, delay, reverb with a shimmer amount. 6-8 warm
starter sounds (plucks, keys, soft saw, pad, bass, mallet-ish but not a bell). Computer keys play the FM-1 keys
(drop key balls), a SHAKE button, PLAY/stop. It's a sketch of the same idea for quick listening; the emulator plays
the real firmware.

## Done means (the MVP)
1. CI builds `murmur.fwsc` from branch `v2-bounce`, posted to the `dev-v2-bounce` pre-release with screens.zip.
2. In the emulator (`emulator/tools/listen.mjs`, 240 MHz) it boots to MURMUR, then the bounce screen, and plays on
   its own; a key drops a ball that sings that note; REC shakes; ENV/LFO pages change the sound audibly.
3. Host tests pass (Mighty Arp's own plus new ones: bounce plays within 5 s with no input; no ball escapes and no
   NaN over 30 minutes of random knob turns; quantize lands on the grid).
4. CPU on the busiest setting (8 balls, BOUNCE high, a pad with long release, reverb + shimmer) measured on the GLO
   setup page or Mighty Arp's equivalent: under 70%.
5. The browser MVP opens from Finder and plays.

## Not in the MVP (later, if Mark likes the direction)
Per-wall note editing with the keys (Tombola lets you set each wall), more shapes (circle, star), ball-ball notes,
the flock as an optional "birds" mode, MIDI clock-locked physics, presets that store the bounce settings, a full
manual, the presets list, exact JS/C twin checks.
