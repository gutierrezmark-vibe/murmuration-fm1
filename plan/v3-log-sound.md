# v3 sound log (branch v3-sound)
- 2026-11-16 11:23 worktree made from origin/v3-orrery; engine.h: the multi-part API (parts, eng_set_part, eng_set_fx, eng_part_mix, budgets, eng_note_on_part with pan, meters, macros, drum synth API). Implementation follows.
- 2026-11-16 12:23 engine.c: multi-part implementation (parts with own sound/LFO/PWM/trem, budgets + stealing, constant-power pan, part buses + 3 mono sends, drum synth (11 drums), tension riser, macros, meters). Host compiles -Wall -Werror. Not yet listened/measured.
- 2026-11-16 12:27 worlds_sound.c: all 8 worlds voiced (first draft, before measuring).
- 2026-11-16 12:30 tests/host/sound_test.{c,sh}: host harness renders all 8 worlds (parts alone + mix) to /tmp/orrery-sound, PASS (no NaN, no limiter). First numbers: basses ~5 dB hot, plucks/leads 6-10 dB quiet -> trimming. Cost: busiest world 0.97x v2's busiest (8-voice) critical path -> ~58% device estimate.
