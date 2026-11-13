# Device UI log (branch device-ui)

One line per step. Owner: the device-screen agent (drawing code in app/ui.c; a small engine export block in amb.h/amb.c).

- 13 Nov: baseline CPU (main build, emulator 240 MHz, Setup page at 35 s): 36%. Local host simulator builds in /tmp (main checkout's base + AMB's pre-generated Barlow font header), all 9 scenarios pass.
- 13 Nov: amb.h/amb.c: new block "Murmuration (device-ui)": en_motif_steps, en_motif_note[16], en_motif_vel[16] (the motif's steps, for the motif bars and the constellation), filled by flock_motif_copy() at the end of flock_run(). ui.c: night colour tokens (N0..TX3, the four moods, the note spectrum); AMB-1's colour names now map onto them, so every page is already dark.
