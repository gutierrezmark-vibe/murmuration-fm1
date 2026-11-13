# Murmuration presets, first draft (13 Nov 2026)

One source for the browser version (ui/mockup) and the firmware (firmware/app). Values are 0..100 unless noted.
These are starting points to tune by ear with Mark (roadmap phase 1); change them here first, then in both places.

| Preset | Feel | Settle | Slip | Grow | Wind | Birds (1-8) | Altitude | Harmony | Tempo (BPM) | Scale | Root | Seed |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **Starling** | busy, restless, swirling; locks briefly, scatters often | 55 | 45 | 60 | 70 | 8 | 60 | 85 | 96 | Dorian | D | 1 |
| **Heron** | slow, stately; settles into a long, calm motif | 85 | 15 | 30 | 25 | 4 | 40 | 60 | 60 | Lydian | F | 2 |
| **Fireflies** | sparse, high, twinkling; many short-lived hatchlings | 40 | 60 | 80 | 50 | 5 | 80 | 70 | 84 | Minor pentatonic | A | 3 |

Scale names are the engine's (research/generative-lab/murmur-core.js SCALES, firmware/app/murmur/murmur.c):
0 Major, 1 Natural minor, 2 Dorian, 3 Lydian, 4 Major pentatonic, 5 Minor pentatonic, 6 In, 7 Whole tone, 8 Phrygian, 9 Mixolydian.
Engine units: Q15 = value x 32767 / 100 (Settle, Slip, Grow, Wind, Altitude, Harmony); Birds, Spin (= tempo), Scale, Root as they are.

## In the firmware (branch flock-features)
The FM-1's PRESETS encoder steps through 8 presets (firmware/app/dsp/amb.c, the PIECES table). The three above keep
their exact values; the scale becomes the AMB-1 mode with the same notes (Dorian, Lydian, Pent min), which the flock
plays as the same Murmur scale. Each preset also sets AMB-1's layers for its mood (pad, bass, pulse, echo, reverb,
bell tone) and its own flock seed: switching to a preset (or holding SAVE to reset it) grows the same flock again.

## Firmware extras
Five more in the same spirit (birds and sky), seeds 4 to 8:

| Preset | Feel | Settle | Slip | Grow | Wind | Birds | Altitude | Harmony | Tempo | Scale (AMB-1 mode) | Root | Seed | Layers |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **Nightjar** | dark, low, a night-time hum | 65 | 25 | 35 | 40 | 5 | 30 | 65 | 66 | Natural minor (Aeolian) | C | 4 | Voices pad, deep bass, soft dark hats, round bells |
| **Skylark** | bright, high, joyful | 60 | 35 | 70 | 60 | 6 | 75 | 90 | 108 | Major (Ionian) | G | 5 | Rhodes pad, lively pulse, a little swing |
| **Swift** | fast and darting: the busiest preset | 50 | 55 | 60 | 85 | 8 | 55 | 80 | 120 | Mixolydian | E | 6 | strong pulse, bright hats, short echo |
| **Owl** | very slow and still, a long calm motif | 90 | 10 | 20 | 20 | 3 | 35 | 55 | 52 | Phrygian | B | 7 | big Voices pad, no pulse, long echo and plate |
| **Aurora** | slow shimmering curtains of light | 75 | 30 | 55 | 45 | 6 | 65 | 75 | 72 | Major pentatonic | Eb | 8 | swelling Voices pad, lots of motion and space |

Mood link (Birds page, 0..100: how far the bells' tone follows the flock's state), per preset: Starling 60, Heron 40,
Fireflies 70, Nightjar 40, Skylark 60, Swift 70, Owl 30, Aurora 55.

Tuning note: the flock only locks into a Motif when Settle is above 60, so with these values Starling (55) and
Fireflies (40) stay in Wander/Flock and never lock; Heron (85) locks.
