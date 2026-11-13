# Murmuration: a generative firmware for the M-VAVE FM-1

A flock of glowing notes wanders across a night sky. Turn **Settle** and the birds come home to roost, one per beat, until they lock into a melody, drawn as a named constellation. While it holds, new notes hatch from it. A gust (**Slip**, or the **Scatter!** button) breaks it up, and the next tune shares notes with the last one: wander, flock, hold, slip free.

Inspired by OP-1 Tombola, the Music Thing Turing Machine, Mutable Instruments Marbles and Qu-Bit Bloom.

**Status:** early design and prototyping. No firmware build yet.

## What's here
| Folder | What it is |
|---|---|
| `plan/game-plan.md` | The plan: decisions, roadmap, open questions |
| `research/generative-lab/` | Browser page that plays the Murmur note engine (open `index.html`) |
| `ui/mockup/` | Interactive night-sky UI mockup (open `index.html`) |
| `research/` | Research notes: official SDK, community firmwares, generative engines |
| `emulator/` | Scripts to run Joakim Eriksson's FM-1 emulator locally (see `emulator/README.md`) |

## Credits
- FM-1 emulator: [joakimeriksson/fm1-emu](https://github.com/joakimeriksson/fm1-emu)
- Community firmwares: [The FM-1 Firmware Hub](https://thefirmwarehub.com)
- Official kit: [m-vave/fm1_open](https://github.com/m-vave/fm1_open)

Licence: to be decided when the firmware base is chosen (planned base: fm1-base / AMB-1, MPL-2.0).
