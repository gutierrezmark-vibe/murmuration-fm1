/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * ORRERY: Murmuration 3's composer (spec: plan/v3-orrery.md, "Composer"). A tiny solar system that plays a whole
 * piece: the SUN holds the harmony (a voice-led pad), PLANETS arpeggiate chord tones in interlocking polymeters,
 * the MOON plays the bass, COMETS carry a developing melody, DRUMS groove, and the form drifts through sections
 * around ENERGY, with CONJUNCTIONS (a build, then a FLARE) every few minutes or on ALIGN.
 *
 * Plain C99, float only, no 64-bit multiplies, no malloc, no hardware calls; libm only for sinf/cosf/sqrtf/powf/
 * fabsf/floorf (the device's math shim). One static composer (not re-entrant). Deterministic for a seed and the
 * same calls. Drive it from one task (the audio render); orr_view may be called from another (copy-out snapshot;
 * a torn frame is harmless).
 *
 * How to drive it:
 *   orr_params_t p; orr_defaults(&p);  ... edit p ...
 *   orr_init(seed, &p);                  once (and again to restart)
 *   orr_set(&p);                         whenever a knob moves (cheap; safe every block)
 *   per audio block of n samples:
 *       orr_advance(n);                  runs the 96 PPQN clock over the block (unless p.ext_clock)
 *       orr_macros(&m);                  flare / tension / energy for the sound (eng_macros)
 *       while (orr_pop(&ev)) {           due events, in time order; ev.offset = the sample in this block
 *           NOTE: eng_note_on_part(ev.part, ev.note, ev.vel, ev.gate, ev.pan)   (gate ORR_HELD = -1: held)
 *           OFF:  eng_note_off_part(ev.part, ev.note == ORR_ALL_NOTES ? -1 : ev.note)
 *           DRUM: eng_drum(ev.drum, ev.vel, ev.pan)
 *           CHORD / FLARE / SECTION / WORLD: information only (screen reader, logs); nothing to play
 *       }
 *   external clock (p.ext_clock = 1): orr_clock_pulse() at each MIDI clock (24 PPQN) or orr_tick() at 96 PPQN;
 *       orr_advance(n) then only releases the events due in the block (its ticks come from the pulses).
 *   keys: orr_key_down(note, vel) / orr_key_up(note), as they happen (time = the composer's clock). The composer
 *       echoes single keys itself (COMET part, held until the key is up), so the app should not play them too.
 *   REC: orr_align().   Leaving ORRERY and coming back (the voices were cut): orr_restrike().
 *   screen: orr_view(&v).
 *
 * Parts and drums use the sound engine's numbering (ENG_PART_*, ENG_DRUM_* in dsp/engine.h), so they pass
 * straight through.
 */
#ifndef ORRERY_H
#define ORRERY_H

#include <stdint.h>

#define ORR_SR          44100.0f    /* samples per second (the engine's ENG_SR) */
#define ORR_PPQN        96          /* clock ticks per quarter note */
#define ORR_NWORLD      8
#define ORR_MAX_PLANETS 5
#define ORR_MAX_BEADS   9
#define ORR_TAIL_N      24          /* comet tail points in the view */
#define ORR_QUEUE       128         /* events waiting (due now or a little later: humanised timing) */
#define ORR_HELD        (-1)        /* gate: held until an ORR_EV_OFF for that part and note */
#define ORR_ALL_NOTES   255         /* OFF: every held note of the part */

/* parts (= ENG_PART_SUN .. ENG_PART_DRUMS) */
enum { ORR_SUN, ORR_PLANETS, ORR_MOON, ORR_COMET, ORR_DRUMS, ORR_NPARTS };

/* drums (= ENG_DRUM_*) */
enum {
    ORR_DRUM_KICK, ORR_DRUM_SNARE, ORR_DRUM_RIM, ORR_DRUM_HATC, ORR_DRUM_HATO, ORR_DRUM_SHAKER, ORR_DRUM_TOM,
    ORR_DRUM_TOMHI, ORR_DRUM_BRUSH, ORR_DRUM_CLAP, ORR_DRUM_BOOM, ORR_NDRUMS
};

/* event kinds */
enum {
    ORR_EV_NOTE,      /* play note at vel for gate samples (ORR_HELD: until its OFF), panned */
    ORR_EV_OFF,       /* release a held note of the part (note ORR_ALL_NOTES: all of the part's held notes) */
    ORR_EV_DRUM,      /* hit drum at vel, panned */
    ORR_EV_CHORD,     /* info: a new chord (value = its root pitch class 0..11; the name is in the view) */
    ORR_EV_FLARE,     /* info: a conjunction's flare starts now */
    ORR_EV_SECTION,   /* info: a new section (value = ORR_SEC_*) */
    ORR_EV_WORLD      /* info: the new world has taken over (value = world 0..7) */
};

/* event flags */
#define ORR_F_ACCENT 0x01   /* an accented note / hit */
#define ORR_F_KEY    0x02   /* an echo of a key the player pressed */
#define ORR_F_FLARE  0x04   /* part of a flare's burst */
#define ORR_F_GHOST  0x08   /* a ghost note (soft) */

/* sections of the form */
enum { ORR_SEC_DAWN, ORR_SEC_DRIFT, ORR_SEC_ORBIT, ORR_SEC_ASCENT, ORR_SEC_ZENITH, ORR_SEC_AFTERGLOW, ORR_NSEC };

/* Settings. Knobs are 0..1 as the knobs give them; the composer maps them. */
typedef struct {
    float   energy;     /* sparse ambient .. full pulsing groove (planets, density, drums, brightness)  default 0.55 */
    float   tension;    /* harmony colour: triads .. 7/9/sus .. borrowed / chromatic; conjunctions more often  0.45 */
    float   motion;     /* orbit ratios and polyrhythm: simple .. wild; arp rates                     default 0.40 */
    float   space;      /* passed to the macros (reverb / delay / shimmer amount for the sound side)  default 0.50 */
    float   planets;    /* ceiling on the planets the form may use: 0 = 1 .. 1 = 5                     default 0.75 (4) */
    float   drums;      /* drum level 0 (none) .. 1                                                   default 0.70 */
    float   comets;     /* melody amount: 0 none .. 1 chatty                                          default 0.50 */
    float   form;       /* how far the sections swing around ENERGY: 0 steady .. 1 dramatic          default 0.60 */
    float   tempo_bpm;  /* 20..300; 0 = the world's own tempo                                         default 0 */
    uint8_t world;      /* 0..7 (NEBULA, PULSAR, AURORA, ECLIPSE, TIDES, SOLSTICE, QUASAR, VOID); a change takes
                           over at the next bar                                                       default 0 */
    int8_t  octave;     /* -3..3: the whole system's register, octaves                                default 0 */
    uint8_t ext_clock;  /* 0: the clock runs from tempo; 1: orr_clock_pulse / orr_tick drive it         default 0 */
    uint8_t _pad;
} orr_params_t;

/* One event. */
typedef struct {
    uint32_t offset;    /* sample within the block of the last orr_advance (0 .. n-1) */
    int32_t  gate;      /* NOTE: samples until release (> 0), or ORR_HELD */
    float    pan;       /* -1 (left) .. 1 (right) */
    uint8_t  kind;      /* ORR_EV_* */
    uint8_t  part;      /* ORR_SUN .. ORR_DRUMS */
    uint8_t  note;      /* MIDI note 0..127 (OFF: or ORR_ALL_NOTES) */
    uint8_t  vel;       /* 1..127 */
    uint8_t  drum;      /* DRUM: ORR_DRUM_* */
    uint8_t  flags;     /* ORR_F_* */
    uint8_t  value;     /* CHORD: root pitch class; SECTION: ORR_SEC_*; WORLD: world */
    uint8_t  _pad;
} orr_event_t;

/* Global "macros" for the sound side, per block (smooth enough to use directly; eng_macros smooths again). */
typedef struct {
    float flare;        /* 1 at a flare, falling to 0 over ~2 bars */
    float tension;      /* 0..1: a conjunction coming (rises over its last 2-4 bars); filters open, risers */
    float energy;       /* 0..1: the section's energy (ENERGY swung by the form) */
    float bright;       /* 0..1: suggested filter opening (energy, tension and flare together) */
    float space;        /* 0..1: the SPACE knob, swelling a little at flares and in sparse sections */
    float drums;        /* 0..1: how much of the kit the form uses now (0 = drums out) */
    float beat;         /* 0..1: phase within the beat (for tempo-synced wobble) */
    float bar;          /* 0..1: phase within the bar */
} orr_macros_t;

/* The screen's view. Angles in radians (0 = to the right, increasing anticlockwise in the orbital plane), radii
 * 0..1 of the system's size. Positions of the comet: the orbital plane, -1..1. */
typedef struct {
    uint8_t active;     /* 0: not in the music now (fades: glow), skip or draw dim */
    float   radius;     /* orbit radius 0..1 (inner = faster, higher) */
    float   ecc;        /* eccentricity 0..0.4 */
    float   tilt;       /* orbit plane tilt, radians (small) */
    float   phase;      /* the planet's angle on its orbit, radians */
    float   size;       /* 0..1 (lower register = bigger) */
    float   glow;       /* 0..1: 1 as it sings a note, fading */
    uint8_t colour;     /* palette index 0..7 */
    uint8_t nbeads;     /* 0..ORR_MAX_BEADS */
    float   bead[ORR_MAX_BEADS];        /* bead angles on the orbit, radians */
    float   bead_glow[ORR_MAX_BEADS];   /* 1 when struck, fading */
    float   presence;   /* 0..1: fades in / out as the planet joins or leaves the music */
    uint8_t note;       /* the last note it sang */
} orr_planet_view_t;

typedef struct {
    orr_planet_view_t planet[ORR_MAX_PLANETS];
    float   sun_glow;       /* 0..1: the pad's level (bloom at chord changes and flares) */
    float   sun_corona;     /* 0..1: breathing corona */
    float   moon_phase;     /* the moon's angle around the sun, radians */
    float   moon_radius;    /* 0..1 (> 0: the moon is shown) */
    float   moon_glow;      /* 0..1: as the bass plays */
    uint8_t comet_active;   /* a melody is in flight */
    float   comet_x, comet_y, comet_glow;
    float   tail_x[ORR_TAIL_N], tail_y[ORR_TAIL_N];   /* newest first */
    uint8_t tail_n;
    float   tension;        /* 0..1: conjunction tension (planets converging) */
    float   flare;          /* 0..1: the flare (1 at the moment, fading) */
    float   beat_phase;     /* beats since the bar began, 0..4 (fraction = within the beat) */
    uint8_t beat;           /* beat within the bar 0..3 */
    uint8_t world;          /* 0..7 */
    char    chord[12];      /* "Dm9", "Fmaj7#11", "Bb/C" */
    const char *section;    /* "DAWN", "DRIFT", "ORBIT", "ASCENT", "ZENITH", "AFTERGLOW" */
    const char *world_name; /* "NEBULA" ... */
    /* (beyond the screen's stand-in) */
    float   bar_phase;      /* 0..1 within the bar */
    uint32_t bar;           /* bars since orr_init */
    float   energy;         /* the section's energy 0..1 */
    float   align;          /* 0..1: how closely the active planets line up right now */
    uint8_t section_id;     /* ORR_SEC_* */
    uint8_t key;            /* the key centre's pitch class 0..11 */
    uint8_t held_chord;     /* 1: the player is holding a chord (the harmony follows it) */
    uint8_t tune_len;       /* notes of a tune being played (0 none) */
    uint8_t canon;          /* 1: the planets are singing the player's tune */
    uint8_t conj_bars;      /* bars to the next flare (0 = none planned soon / now) */
    uint8_t _pad[2];
    char    key_name[4];    /* "D", "Bb" */
} orr_view_t;

/* Fill p with the defaults above. */
void        orr_defaults(orr_params_t *p);
/* Restart: bar 0, the world's key, an intro section, empty queue (same seed and calls = the same music). */
void        orr_init(uint32_t seed, const orr_params_t *p);
/* Apply settings (clamped). A new world takes over at the next bar. */
void        orr_set(const orr_params_t *p);
/* The next n samples (one render block): the clock's ticks within it (unless ext_clock), then the events due in
 * it are ready for orr_pop. */
void        orr_advance(uint32_t n);
/* One 96 PPQN tick now (external clock); its events come out at offset 0 of the next block. */
void        orr_tick(void);
/* One MIDI clock pulse (24 PPQN) = 4 ticks. */
void        orr_clock_pulse(void);
/* Next due event of the block: 1 and fills ev, or 0 when none is due. */
int         orr_pop(orr_event_t *ev);
/* The macros now. */
void        orr_macros(orr_macros_t *m);
/* Keys (MIDI note, velocity 1..127). A chord (2+ keys within ~80 ms, or held together) re-harmonizes at once and
 * holds while held; a tune (single notes each within ~1.5 s of the last, up to 16) becomes the comet's motif and
 * the planets' canon; one isolated tap sets the key centre for the next chord change. */
void        orr_key_down(uint8_t note, uint8_t vel);
void        orr_key_up(uint8_t note);
void        orr_keys_clear(void);       /* forget every key (e.g. leaving the mode) */
/* REC: the planets rush into conjunction over 2 bars, then FLARE. */
void        orr_align(void);
/* The voices were cut: play the pad's chord again (and forget held echoes). */
void        orr_restrike(void);
/* Snapshot for the screen. */
void        orr_view(orr_view_t *v);
/* World names and tempos (0..7). */
const char *orr_world_name(uint32_t w);
float       orr_world_bpm(uint32_t w);
/* Samples since orr_init (wraps after ~27 h). */
uint32_t    orr_time_samples(void);

#endif
