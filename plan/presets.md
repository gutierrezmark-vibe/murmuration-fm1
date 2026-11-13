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
