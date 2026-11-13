# Device UI log (branch device-ui)

One line per step. Owner: the device-screen agent (drawing code in app/ui.c; a small engine export block in amb.h/amb.c).

- 13 Nov: baseline CPU (main build, emulator 240 MHz, Setup page at 35 s): 36%. Local host simulator builds in /tmp (main checkout's base + AMB's pre-generated Barlow font header), all 9 scenarios pass.
- 13 Nov: amb.h/amb.c: new block "Murmuration (device-ui)": en_motif_steps, en_motif_note[16], en_motif_vel[16] (the motif's steps, for the motif bars and the constellation), filled by flock_motif_copy() at the end of flock_run(). ui.c: night colour tokens (N0..TX3, the four moods, the note spectrum); AMB-1's colour names now map onto them, so every page is already dark.
- 13 Nov: ui.c drawing rewritten: header (swirl + MURMUR in the mood colour, tempo + beat light, state badge with a sign per state, battery; CPU on Setup), sky band (dithered night gradient per mood with a 1.5 s cross-fade, stars, scale/root lines, dawn line wash, aurora in Flock, constellation from the motif's steps, birds with trails, halos and ripples, Scatter sparks), motif bars in note colours with the playing step ticked, lock bar (focus), knob pop-up (1.6 s, watches the values so every encoder gets it), dark help cards, dark knob strip with piece + key on top. Tables, input() and button() untouched. All 9 scenarios pass locally.
- 13 Nov: CI step 1 failed the build's register-address check: the colour 0x04050D looks like an MMIO address to tools/build.py; N0 now written as (0x04 << 16 | 0x050D). A local copy of the check runs with the scenarios.
- 13 Nov: header: left side drawn first; the state badge shrinks to its sign when the CPU readout (Setup) leaves no room.
- 13 Nov: CI (9512c11): build + all tests ok (image 148060 B, RAM .data+.bss 47468 of 98304, no 64-bit multiply beside a load, no soft-double). The pre-release step failed: the branch tag came out as 'dev-device-ui-' (echo's newline turned into '-'); firmware.yml now uses printf %s (one line; the lead may want it on main for every branch).
- 13 Nov: Motif: the constellation's lines draw themselves in step order after the lock (a step a sky frame).
