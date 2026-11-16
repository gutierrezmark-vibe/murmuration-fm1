# Murmuration 2 (Murmur) for the M-VAVE FM-1

Bouncing notes. Balls bounce inside a slowly spinning shape in a night sky; every wall of the shape is a note of the
scale, and a ball hitting a wall plays that note, louder and brighter the harder it hits. Gravity pulls the balls
down, SPIN turns the shape, BOUNCE sets how lively they are, and WIND keeps them from settling. Press a key and a new
ball drops in that sings its own note on every bounce. The sound is a real synth, with pages for its envelopes,
filter, LFO and effects.

The spec is `plan/v2-bounce.md` (at the top of this repository); the progress log is `NOTES.md`.

## Controls (BOUNCE mode, the one it starts in)

| Control | Does |
| --- | --- |
| HOME | the bounce screen; knobs GRAVITY, SPIN, BOUNCE, BALLS. HOME again: SIZE, WIND, LENGTH, QUANTIZE. Once more: the SOUNDS list |
| ALGORITHM | SIDES (3..8) |
| SELECT | tempo (for QUANTIZE) |
| PRESETS | the sound |
| REC | SHAKE |
| PLAY | BOUNCE -> ARP -> SEQ -> KEYS |
| keys | drop a ball that sings that key's note |
| SCL | the next scale; OCT- / OCT+ the base octave |
| ENV, LFO, EDIT, FX, SEL, GLO, ARP, SEQ, SAVE | Mighty Arp's pages, unchanged |

## Building and testing

As Mighty Arp: an app (`app/`, the sound in `app/dsp/`, the bounce engine in `app/bounce/`) on
[fm1-base](https://github.com/charlesvestal/fm1-base) (`base/`, a git submodule). Toolchain and prerequisites:
[BUILDING.md](BUILDING.md).

```
./build.sh --host && sh tests/run_tests.sh      # the app in the simulator: every check
./build.sh                                      # app/build/murmur.fwsc
```

On Mark's Mac the build runs on GitHub Actions (`.github/workflows/firmware.yml`): every branch posts a
pre-release `dev-<branch>` with `murmur.fwsc` and `screens.zip`.

## Credits

Sound engine and synth pages from [Mighty Arp](https://github.com/NickCulbertson/FM1-Mighty-Arp) by Nick Culbertson
(Moby Pixel), MPL-2.0: the FM / subtractive voices, the filter, LFO and effects, the 50 sounds, the arp, the
sequencer and the pages are his. Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from [Felucca](https://github.com/hugelton/Felucca) by Leo
Kuroshita (Hügelton Instruments). Murmuration v1 was a fork of AMB-1 by Charles Vestal. The idea of running FM-1
firmware in the browser comes from [Groove OS](https://www.groove-os.com/). The bounce idea follows Bouncy Notes
(Dillon Bastan) and the OP-1's Tombola. MPL-2.0; see [LICENSING.md](LICENSING.md).

M-VAVE and FM-1 are trademarks of their owners. Murmuration is not affiliated with M-VAVE, Hügelton Instruments,
Moby Pixel or Teenage Engineering.

This project was developed with assistance from Claude Code.
