/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Nick Culbertson */
/* Mighty Arp's sound: 4-operator FM voices, an LFO, a chorus, a ping-pong delay and a reverb with shimmer. A unit of
 * its own, compiled at -O2 (fm1.toml o2); app.c drives it from the render, all of it in the audio interrupt.
 *
 * No 64-bit multiplies in here: beside 16-bit loads they corrupt a register now and then (felucca-bsp docs/CPU.md). */
#pragma once
#include <stdint.h>

#define ENG_SR 44100.0f
#define ENG_NVOICE 10
#define ENG_BLOCK 256u
#define ENG_DLY_MAX 65528.0f             /* the delay's longest, in samples (1.49 s) */

/* an operator of a sound. ratio: its frequency, times the note's; det: cents; lvl: a carrier's amplitude, or a
 * modulator's depth (1 = a whole turn of phase); wave 0..7 (W1..W8). A modulator, or a carrier marked strike, runs
 * its own envelope (att, dec seconds; sus of 1); the other carriers follow the ENVELOPE page */
typedef struct {
    float ratio, det, lvl;
    uint8_t wave, strike;
    float att, dec, sus;
} eng_op_t;

typedef struct {
    eng_op_t op[4];                      /* op[3] is operator 4: the one with feedback */
    uint8_t mono;                        /* 0 poly; 1 mono (each note afresh); 2 legato (the envelopes go on) */
    float glide;                         /* mono: seconds to a new note */
} eng_sound_t;

enum { LFO_SINE, LFO_TRI, LFO_SQUARE, LFO_SH, LFO_DRIFT, LFO_NSHAPE };

/* the knobs, as the engine takes them: set once a block (eng_set) */
typedef struct {
    float tone;                          /* the modulators' depth, x0.25 .. x4 */
    float strike;                        /* 0 .. 2: the strike operators' level and the modulators' attack burst */
    float detune;                        /* 0 .. 1 */
    float velo;                          /* 0 .. 1: how much velocity changes level and brightness */
    float att, dec, sus, rel;            /* the carriers' envelope: seconds, and a level */
    uint8_t alg, fb;                     /* 0..7, 0..7 */
    uint8_t wave;                        /* the modulators' wave, 0..7; 0xFF: each its own (the sound's) */
    float ratio;                         /* the modulators' ratios times this */
    float lfo_hz;
    uint8_t lfo_shape;
    float vib;                           /* semitones */
    float trem;                          /* 0 .. 1 */
    float bend;                          /* semitones */
    float chorus;                        /* 0 .. 1 */
    float chorus_hz, chorus_depth;       /* its sweep: how fast, and how far (samples) */
    float dly_samples, dly_fb, dly_mix, dly_width;   /* width: 0 the echoes in the middle .. 1 full ping-pong */
    float rev_mix, rev_secs, rev_dark, shimmer;
    /* the filter: a low-pass a voice, after its carriers. cut: log2 Hz; res 0 .. 1; env: octaves a note opens it
     * (its own ADSR, fatt..frel); lfo_cut: octaves the LFO moves it. Off (no cost) when open */
    uint8_t filter;
    float cut, res, env, lfo_cut;
    float fatt, fdec, fsus, frel;        /* its envelope: seconds, a level, seconds */
    float keytrack;                      /* octaves of cutoff an octave of the key */
    float pwm;                           /* how far the LFO moves the square's and pulses' width (0 .. 1) */
    float gain;                          /* the sound's level, its new notes' (1; the basses louder) */
} eng_params_t;

/* the 8 algorithms (DX21 / TX81Z): ENG_MOD[alg][k], the operators (bit j = operator j + 1) that modulate operator
 * k + 1; ENG_CAR[alg], the carriers. The screen draws them from these too */
extern const uint8_t ENG_MOD[8][4], ENG_CAR[8];

void eng_init(void);
void eng_set(const eng_sound_t *s, const eng_params_t *p, uint32_t n);   /* the sound and the knobs, at the start of
                                                                           * a block of n */
void eng_note_on(int32_t note, uint32_t vel, int32_t gate);   /* gate: samples before it releases; -1, a key holds */
void eng_note_off(int32_t note);         /* a key let go: the voices it holds release */
void eng_release_all(void);
void eng_note_release(int32_t note);     /* its voices release, the arp's gated ones too (All Notes Off) */
void eng_note_kill(int32_t note);        /* its voices out in a few ms (All Sound Off) */
void eng_voices(float *l, float *r, uint32_t a, uint32_t b);  /* the voices, added into l, r [a, b) */
/* the second core: plat_cpu2_run and plat_cpu2_wait, once it runs (app_init); without, one core does it all */
void eng_cpu2(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void));
/* the effects over a block of voices, then out: lr 24-bit stereo at gain. 1 = a number went bad (and everything
 * that feeds back was cleared) */
int eng_out(float *l, float *r, int32_t *lr, uint32_t n, float gain);
uint32_t eng_active(void);               /* voices sounding */
int32_t eng_sounding(int32_t note);      /* a voice plays it (not releasing) */
int32_t eng_room(void);                  /* a new note takes a free voice or a releasing one (none steals a held one) */
void eng_shed(void);                     /* the render ran late: a voice out, and one fewer for new notes */
uint32_t eng_cap(int up);                /* the voices new notes may take; up: one more back */
int32_t eng_shed_note(void);             /* the note the last shed let go (-1 none) */
void eng_reset(void);                    /* silence, and every buffer clean */
void eng_silence(void);                  /* the voices off at once (the buffers as they are) */
void eng_poison(void);                   /* (the host's test) a NaN into the reverb */

/* ===================================================================================================================
 * Murmuration 3 (ORRERY): the engine made multi-timbral. Added by Mark Gutierrez's v3 work (2026), on Nick
 * Culbertson's engine above (MPL-2.0). Everything below is additive: the single-sound API above still works as it did
 * (eng_set + eng_note_on: one sound on all 10 voices, the effects from that same eng_params_t).
 *
 * Use, once a block (before eng_voices):
 *   eng_set_part(ENG_PART_SUN, &sound, &params, n);   ... for each of the 4 voiced parts (SUN, PLANETS, MOON, COMET)
 *   eng_set_fx(&fx_params, n);                        the shared effects: only the chorus / delay / reverb fields of
 *                                                      fx_params are read (chorus, chorus_hz, chorus_depth, dly_*,
 *                                                      rev_*, shimmer); the per-part ones (tone, envelopes, filter...)
 *                                                      come from each part's own eng_params_t
 *   eng_part_mix(part, &mix);                         level, pan offset and effect sends (any time; smoothed)
 *   eng_macros(flare, tension);                       (any time; smoothed)
 * then notes at their sample in the block, as now: eng_note_on_part(...), eng_drum(...); eng_voices(); eng_out().
 * Calling eng_set_part (any part) puts the engine in multi-part mode for that block; calling eng_set instead goes back
 * to the single sound (the old path, bit for bit: part 0 = ENG_PART_SUN carries it, no budgets, no sends).
 * The DRUMS part has no voices of its own (a small drum synth beside the 10): eng_set_part ignores it; its kit comes
 * from eng_drum_kit, its level and sends from eng_part_mix(ENG_PART_DRUMS, ...).
 * ================================================================================================================ */
enum { ENG_PART_SUN, ENG_PART_PLANETS, ENG_PART_MOON, ENG_PART_COMET, ENG_PART_DRUMS, ENG_NPART };
#define ENG_NVPART 4                     /* the parts with voices: SUN, PLANETS, MOON, COMET */

/* a part's place in the mix. level: 0..2 (1 = as the sound is); pan: -1..1 added to each note's own pan (clamped);
 * chorus, delay, reverb: the sends into the shared effects, 0..1 (1 = as much as the single-sound path sends);
 * width: 0..1, how far the notes' own pans are kept (0 every note in the middle, 1 as given) */
typedef struct {
    float level, pan, chorus, delay, reverb, width;
} eng_mix_t;

void eng_set_part(uint32_t part, const eng_sound_t *s, const eng_params_t *p, uint32_t n);   /* the part's sound
                                                                         * and knobs, a block (the pointers are read
                                                                         * now and copied: they may change after) */
void eng_set_fx(const eng_params_t *fx, uint32_t n);   /* the shared effects (multi-part mode), a block */
void eng_part_mix(uint32_t part, const eng_mix_t *m);
/* the voices each part may hold (ENG_PART_SUN..COMET). Sum <= ENG_NVOICE (default 4, 4, 1, 1). A part over its own
 * takes its own oldest (releasing first); idle voices beyond the others' unused budgets may be borrowed and are
 * taken back when their part needs them */
void eng_part_budget(const uint8_t budget[ENG_NVPART]);
/* a note of a part. vel 1..127; gate: samples before it releases (-1: held until eng_note_off_part); pan -1..1 (the
 * voice's place, constant power; the part's pan and width on top). A mono part (its sound's mono 1 or 2) plays one
 * voice, gliding / legato as the single path does */
void eng_note_on_part(uint32_t part, int32_t note, uint32_t vel, int32_t gate, float pan);
void eng_note_off_part(uint32_t part, int32_t note);   /* a held note let go (-1: all the part's held notes) */
void eng_release_part(uint32_t part);    /* every voice of the part into its release (gated ones too) */
void eng_kill_part(uint32_t part);       /* every voice of the part out in a few ms */
uint32_t eng_part_active(uint32_t part); /* the part's voices sounding (releasing ones too) */
float eng_part_meter(uint32_t part);     /* the part's level now, 0..~1, smoothed (~50 ms): the screen's glow (the
                                          * sun's corona). ENG_PART_DRUMS too */

/* the macros, 0..1 each, smoothed in the engine (the composer may step them a bar at a time):
 *   tension: a conjunction coming. The filters of SUN, PLANETS, COMET open by up to ~1.2 octaves (MOON a little), the
 *            shimmer rises, the reverb grows a little, a soft filtered-noise riser climbs under it all (the kit's
 *            riser level)
 *   flare:   the conjunction itself: a swell of the SUN (+4 dB) and PLANETS, the filters wide open, a burst of reverb
 *            send and shimmer, the delay's feedback up. Drive it as an envelope (1 at the flare, falling over 2-8 s) */
void eng_macros(float flare, float tension);

/* the drum synth: synthesized, no samples; outside the 10 voices (its own few voices, cheap). vel 1..127; pan -1..1.
 * Closed hat chokes the open one. BOOM: a deep cinematic impact with a long tail (the flare's drop); RISER is not a
 * hit (eng_macros' tension drives it) */
enum {
    ENG_DRUM_KICK, ENG_DRUM_SNARE, ENG_DRUM_RIM, ENG_DRUM_HATC, ENG_DRUM_HATO, ENG_DRUM_SHAKER, ENG_DRUM_TOM,
    ENG_DRUM_TOMHI, ENG_DRUM_BRUSH, ENG_DRUM_CLAP, ENG_DRUM_BOOM, ENG_NDRUM
};
/* a world's kit. tune: semitones on every drum (-12..12); decay: x0.25..4 on every drum's length; tone: 0 dark / soft
 * .. 1 bright / snappy; drive: 0..1 warmth (soft saturation on kick and toms); lvl: each drum's level (0..2, 1 = as
 * voiced); riser: the tension riser's level (0..1) */
typedef struct {
    float tune, decay, tone, drive;
    float lvl[ENG_NDRUM];
    float riser;
} eng_drumkit_t;
void eng_drum_kit(const eng_drumkit_t *k);
void eng_drum(uint32_t id, uint32_t vel, float pan);
