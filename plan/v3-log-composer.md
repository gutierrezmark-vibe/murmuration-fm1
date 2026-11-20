# v3 composer log (orrery.{h,c}, worlds.c, host tests, score tool)

- 2026-11-16 — worktree v3-composer from origin/v3-orrery. Read the spec, v3-screen's stand-in orrery.h, v3-sound's engine.h (parts/drums enums), v3-fw's app.c.
- 2026-11-16 — pushed firmware/app/orrery/orrery.h (final public API). The view keeps every field of v3-screen's stand-in (same names/types) plus extras. Parts/drums numbered as ENG_PART_*/ENG_DRUM_*. Part enum is ORR_SUN..ORR_DRUMS (NOT ORR_PART_*: orrery_screen.c defines its own ORR_PART_* and ORR_NEVER; no clash). SUN notes are HELD (gate ORR_HELD=-1) and released by ORR_EV_OFF so common tones keep sounding across chord changes -> map OFF to eng_note_off_part. Single keys are echoed by the composer on the COMET part.
- 2026-11-20 11:23 — worlds.c (all 8 worlds' data: progressions, approach/flare/borrowed chords, bass rhythms, drum grids, planet rules/registers, melody pace) + orr_int.h (internal types). orrery.c next.
