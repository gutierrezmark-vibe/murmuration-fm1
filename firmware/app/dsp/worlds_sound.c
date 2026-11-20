/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Mark Gutierrez */
/* Murmuration 3 (ORRERY): each world's sound (worlds_sound.h). The worlds are written below as a builder (a default,
 * then each world's own numbers: plainer than eight tables of 40 fields); on the host, tests/host/sound_gen.c runs it
 * and writes worlds_data.h, the same worlds as a const table, which is what the firmware compiles (flash: no RAM).
 * After changing a world: sh tests/host/sound_test.sh gen (sound_test.sh fails while the two differ).
 *
 * Voicing notes (Mighty Arp's engine, engine.h): waves 0 sine, 8 saw, 9 square, 10 pulse 25 %, 12 triangle, 13 noise;
 * alg 0..7 is ALGO 1..8 (7: four carriers, the pads' supersaw; 6: operator 4 into 1-3, two saws and a sine; 4: two
 * stacks). Filter cut is log2 Hz (8 = 256 Hz, 9 = 512, 10 = 1 kHz, 11 = 2 kHz, 12 = 4 kHz); env in octaves. The aim:
 * warm and expensive. Pads of detuned saws with slow filter movement, plucks from a filter envelope (wood, glass,
 * nylon) rather than FM bells, round basses, leads with vibrato and a breath. */
#include "worlds_sound.h"
#include "plat.h"
#include "fastmath.h"

#ifdef WS_BUILDER
/* the builder: run on the host only (tests/host/sound_gen.c writes worlds_data.h from it). Edit the worlds here */
static ws_world_t W[WS_NWORLD];
static uint8_t built;

/* ------------------------------------------------------------ helpers --- */
static eng_op_t op(float ratio, float det, float lvl, uint8_t wave)   /* a carrier on the amp envelope */
{
    eng_op_t o = {ratio, det, lvl, wave, 0, 0.0f, 0.0f, 0.0f};
    return o;
}
static eng_op_t own(float ratio, float det, float lvl, uint8_t wave, uint8_t strike, float att, float dec, float sus)
{                                        /* a modulator (or a strike carrier): its own envelope */
    eng_op_t o = {ratio, det, lvl, wave, strike, att, dec, sus};
    return o;
}
static const eng_op_t OFF = {1.0f, 0.0f, 0.0f, 0, 0, 0.0f, 0.0f, 0.0f};

static eng_params_t base(void)
{
    eng_params_t p;
    p.tone = 1.0f, p.strike = 1.0f, p.detune = 0.2f, p.velo = 0.6f;
    p.att = 0.003f, p.dec = 0.6f, p.sus = 0.7f, p.rel = 0.4f;
    p.alg = 7, p.fb = 0, p.wave = 0xFFu, p.ratio = 1.0f;
    p.lfo_hz = 0.3f, p.lfo_shape = LFO_SINE, p.vib = 0.0f, p.trem = 0.0f, p.bend = 0.0f;
    p.chorus = 0.0f, p.chorus_hz = 0.3f, p.chorus_depth = 100.0f;
    p.dly_samples = 11025.0f, p.dly_fb = 0.4f, p.dly_mix = 0.25f, p.dly_width = 1.0f;
    p.rev_mix = 0.35f, p.rev_secs = 4.0f, p.rev_dark = 0.4f, p.shimmer = 0.0f;
    p.filter = 0, p.cut = 14.0f, p.res = 0.0f, p.env = 0.0f, p.lfo_cut = 0.0f;
    p.fatt = 0.0f, p.fdec = 0.3f, p.fsus = 0.0f, p.frel = 0.4f;
    p.keytrack = 0.5f, p.pwm = 0.0f, p.gain = 1.0f;
    return p;
}
static void filt(eng_params_t *p, float cut, float res, float env, float fatt, float fdec, float fsus, float frel,
                 float keytrack)
{
    p->filter = 1, p->cut = cut, p->res = res, p->env = env;
    p->fatt = fatt, p->fdec = fdec, p->fsus = fsus, p->frel = frel, p->keytrack = keytrack;
}
static void adsr(eng_params_t *p, float a, float d, float s, float r) { p->att = a, p->dec = d, p->sus = s, p->rel = r; }
static void lfo(eng_params_t *p, float hz, uint8_t shape, float vib, float lfo_cut)
{
    p->lfo_hz = hz, p->lfo_shape = shape, p->vib = vib, p->lfo_cut = lfo_cut;
}
static void snd4(eng_sound_t *s, eng_op_t a, eng_op_t b, eng_op_t c, eng_op_t d, uint8_t mono, float glide)
{
    s->op[0] = a, s->op[1] = b, s->op[2] = c, s->op[3] = d, s->mono = mono, s->glide = glide;
}
static eng_mix_t mix(float level, float chorus, float delay, float reverb, float width)
{
    eng_mix_t m = {level, 0.0f, chorus, delay, reverb, width};
    return m;
}
static void fx(ws_world_t *w, float chorus, float chz, float cdepth, float dbeats, float dfb, float dmix, float rmix,
               float rsecs, float rdark, float shimmer)
{
    eng_params_t *p = &w->fx;
    *p = base();
    p->chorus = chorus, p->chorus_hz = chz, p->chorus_depth = cdepth;
    w->dly_beats = dbeats, p->dly_fb = dfb, p->dly_mix = dmix, p->dly_width = 1.0f;
    p->rev_mix = rmix, p->rev_secs = rsecs, p->rev_dark = rdark, p->shimmer = shimmer;
}
static void kit(ws_world_t *w, float tune, float decay, float tone, float drive, float riser)
{
    uint32_t i;
    w->kit.tune = tune, w->kit.decay = decay, w->kit.tone = tone, w->kit.drive = drive, w->kit.riser = riser;
    for (i = 0; i < ENG_NDRUM; i++)
        w->kit.lvl[i] = 1.0f;
}
static void names(ws_world_t *w, const char *name, const char *sun, const char *pl, const char *moon, const char *comet,
                  const char *drums)
{
    w->name = name;
    w->part_name[0] = sun, w->part_name[1] = pl, w->part_name[2] = moon, w->part_name[3] = comet;
    w->part_name[4] = drums;
}
static void budget(ws_world_t *w, uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    w->budget[0] = a, w->budget[1] = b, w->budget[2] = c, w->budget[3] = d;
}

/* the balance, measured (tests/host/sound_test.sh: each part alone through the test piece): dB on each part's level,
 * the voiced parts' in their sound's gain (so the part pages keep it), the drums' on their bus. Targets: pad about
 * -23 dBFS RMS, plucks' peaks over the pad's, bass -21.5, lead -25 (it plays half the time), drums -21 (a groove)
 * to -27 (ambient) */
#define HEADROOM (-1.0f)                 /* dB on every part: the busiest bars' peaks clear of the limiter */
static void trim(ws_world_t *w, float sun, float planets, float moon, float comet, float drums)
{
    sun += HEADROOM, planets += HEADROOM, moon += HEADROOM, comet += HEADROOM, drums += HEADROOM;
    w->prm[0].gain *= fm_db2lin(sun);
    w->prm[1].gain *= fm_db2lin(planets);
    w->prm[2].gain *= fm_db2lin(moon);
    w->prm[3].gain *= fm_db2lin(comet);
    w->mix[ENG_PART_DRUMS].level *= fm_db2lin(drums);
}

/* ------------------------------------------------------------- worlds --- */
enum { S, P, M, C };                     /* the parts, short */

static void nebula(ws_world_t *w)        /* weightless, Eno, shimmering. Lydian, 72 */
{
    eng_params_t *p;
    names(w, "NEBULA", "AIRY PAD", "GLASS PLUCK", "SUB BASS", "FLUTE", "SOFT KIT");
    /* SUN: four saws, slow to bloom, the filter breathing (0.07 Hz) under a long release */
    snd4(&w->snd[S], op(1, -11, 0.30f, 8), op(1, 9, 0.30f, 8), op(2, -4, 0.12f, 8), op(1, 19, 0.24f, 8), 0, 0);
    p = &w->prm[S], *p = base();
    adsr(p, 1.8f, 3.0f, 0.85f, 4.5f);
    filt(p, 9.5f, 0.15f, 1.3f, 2.5f, 4.0f, 0.45f, 4.0f, 0.4f);
    lfo(p, 0.07f, LFO_SINE, 0.0f, 0.7f);
    p->detune = 0.3f, p->velo = 0.3f, p->gain = 1.0f;
    /* PLANETS: a glass pluck: a triangle and a saw under a snapping filter, a fading octave shine (strike carrier) */
    snd4(&w->snd[P], op(1, 0, 0.50f, 12), op(1, 6, 0.22f, 8), own(2, 0, 0.14f, 0, 1, 0.0f, 0.6f, 0.0f),
         own(3, 3, 0.05f, 0, 1, 0.0f, 0.25f, 0.0f), 0, 0);
    p = &w->prm[P], *p = base();
    adsr(p, 0.002f, 1.6f, 0.0f, 1.4f);
    filt(p, 9.3f, 0.2f, 3.0f, 0.0f, 0.35f, 0.0f, 0.8f, 0.6f);
    p->velo = 0.7f;
    /* MOON: a sub: a sine with a little of itself on top as it starts */
    snd4(&w->snd[M], op(1, 0, 0.9f, 0), own(1, 0, 0.10f, 0, 0, 0.0f, 0.5f, 0.25f), OFF, OFF, 2, 0.06f);
    p = &w->prm[M], *p = base();
    p->alg = 0;
    adsr(p, 0.012f, 1.2f, 0.8f, 0.45f);
    p->velo = 0.4f, p->gain = 1.7f;
    /* COMET: a flute: a sine, a breath at the start (a noise strike), a soft triangle under, vibrato */
    snd4(&w->snd[C], op(1, 0, 0.62f, 0), own(1, 0, 0.07f, 13, 1, 0.01f, 0.16f, 0.0f), op(2, 0, 0.07f, 0),
         op(1, 0, 0.22f, 12), 2, 0.05f);
    p = &w->prm[C], *p = base();
    adsr(p, 0.09f, 1.0f, 0.85f, 0.7f);
    filt(p, 11.6f, 0.0f, 0.6f, 0.08f, 0.6f, 0.6f, 0.6f, 0.5f);
    lfo(p, 4.8f, LFO_SINE, 0.14f, 0.0f);
    p->velo = 0.5f;
    w->mix[S] = mix(0.80f, 0.7f, 0.08f, 0.85f, 1.0f);
    w->mix[P] = mix(1.00f, 0.1f, 0.6f, 0.6f, 1.0f);
    w->mix[M] = mix(1.00f, 0.0f, 0.0f, 0.12f, 0.0f);
    w->mix[C] = mix(0.85f, 0.25f, 0.5f, 0.6f, 0.5f);
    w->mix[ENG_PART_DRUMS] = mix(0.55f, 0.0f, 0.15f, 0.35f, 0.8f);
    budget(w, 4, 4, 1, 1);
    fx(w, 0.5f, 0.22f, 130.0f, 0.75f, 0.45f, 0.3f, 0.5f, 9.0f, 0.35f, 0.45f);
    kit(w, -2.0f, 1.2f, 0.3f, 0.2f, 0.6f);
    trim(w, 0.0f, 6.0f, -5.6f, 2.8f, 0.0f);
}

static void pulsar(ws_world_t *w)        /* Berlin-school drive. Aeolian, 112 */
{
    eng_params_t *p;
    names(w, "PULSAR", "DARK POLY", "SEQ SAW", "RUBBER BASS", "SQUARE LEAD", "MACHINE KIT");
    /* SUN: two saws, a sub saw and a moving pulse, dark, a slow filter swell */
    snd4(&w->snd[S], op(1, -7, 0.30f, 8), op(1, 7, 0.30f, 8), op(0.5f, 3, 0.18f, 8), op(1, 0, 0.18f, 10), 0, 0);
    p = &w->prm[S], *p = base();
    adsr(p, 0.5f, 2.0f, 0.8f, 1.6f);
    filt(p, 9.0f, 0.3f, 1.5f, 0.6f, 1.6f, 0.4f, 1.5f, 0.3f);
    lfo(p, 0.12f, LFO_SINE, 0.0f, 0.5f);
    p->pwm = 0.45f, p->detune = 0.25f, p->velo = 0.3f;
    /* PLANETS: the sequencer pluck: two saws and a sub sine, a resonant filter snapping shut (accents open more) */
    snd4(&w->snd[P], op(1, -5, 0.42f, 8), op(1, 5, 0.42f, 8), op(0.5f, 0, 0.22f, 0), OFF, 0, 0);
    p = &w->prm[P], *p = base();
    p->alg = 6;
    adsr(p, 0.001f, 0.4f, 0.0f, 0.25f);
    filt(p, 8.6f, 0.45f, 4.5f, 0.0f, 0.18f, 0.0f, 0.2f, 0.5f);
    p->velo = 0.8f;
    /* MOON: a rubbery bass: a saw and a square, a resonant filter blip, mono */
    snd4(&w->snd[M], op(1, 0, 0.45f, 8), op(1, 4, 0.30f, 9), op(0.5f, 0, 0.30f, 0), OFF, 1, 0.03f);
    p = &w->prm[M], *p = base();
    p->alg = 6;
    adsr(p, 0.002f, 0.45f, 0.6f, 0.12f);
    filt(p, 8.0f, 0.55f, 3.0f, 0.0f, 0.22f, 0.15f, 0.15f, 0.3f);
    p->velo = 0.6f, p->gain = 1.4f;
    /* COMET: a square lead, two a little apart, vibrato, legato */
    snd4(&w->snd[C], op(1, -4, 0.42f, 9), op(1, 4, 0.36f, 9), OFF, OFF, 2, 0.05f);
    p = &w->prm[C], *p = base();
    adsr(p, 0.01f, 1.0f, 0.8f, 0.35f);
    filt(p, 10.4f, 0.2f, 1.5f, 0.0f, 0.4f, 0.5f, 0.4f, 0.5f);
    lfo(p, 5.2f, LFO_SINE, 0.12f, 0.0f);
    p->velo = 0.5f;
    w->mix[S] = mix(0.70f, 0.5f, 0.1f, 0.6f, 1.0f);
    w->mix[P] = mix(1.00f, 0.0f, 0.55f, 0.35f, 1.0f);
    w->mix[M] = mix(1.00f, 0.0f, 0.0f, 0.06f, 0.0f);
    w->mix[C] = mix(0.85f, 0.15f, 0.45f, 0.4f, 0.4f);
    w->mix[ENG_PART_DRUMS] = mix(0.9f, 0.0f, 0.05f, 0.18f, 0.7f);
    budget(w, 3, 5, 1, 1);
    fx(w, 0.25f, 0.4f, 90.0f, 0.75f, 0.5f, 0.3f, 0.35f, 4.5f, 0.5f, 0.15f);
    kit(w, 0.0f, 1.0f, 0.45f, 0.4f, 0.5f);
    trim(w, 3.4f, 8.0f, 3.6f, 8.0f, -3.6f);
}

static void aurora(ws_world_t *w)        /* bright, joyful, Reich-like shimmer. Major / Mixolydian, 96 */
{
    eng_params_t *p;
    names(w, "AURORA", "WARM EP PAD", "MARIMBA", "ROUND BASS", "SOFT LEAD", "SHAKER KIT");
    /* SUN: an electric-piano pad: two sines a little apart and a soft triangle octave, a gentle tine (operator 4
     * into all three, falling to a glow), the stereo tremolo of a Rhodes */
    snd4(&w->snd[S], op(1, 0, 0.55f, 0), op(1, 7, 0.42f, 0), op(2, 0, 0.10f, 12),
         own(1, 0, 0.16f, 0, 0, 0.0f, 1.6f, 0.35f), 0, 0);
    p = &w->prm[S], *p = base();
    p->alg = 5;
    adsr(p, 0.12f, 3.0f, 0.7f, 1.6f);
    lfo(p, 3.6f, LFO_SINE, 0.0f, 0.0f);
    p->trem = 0.25f, p->velo = 0.5f, p->gain = 1.2f;
    /* PLANETS: wood, not bell: a sine knocked by a quick 4x modulator (gone in 20 ms), its body a struck sine, under a
     * soft low-pass */
    snd4(&w->snd[P], op(1, 0, 0.9f, 0), own(4, 0, 0.22f, 0, 0, 0.0f, 0.02f, 0.0f),
         own(1, 0, 0.45f, 0, 1, 0.0f, 0.45f, 0.0f), own(1, 0, 0.05f, 0, 0, 0.0f, 0.12f, 0.0f), 0, 0);
    p = &w->prm[P], *p = base();
    p->alg = 4;
    adsr(p, 0.001f, 0.8f, 0.0f, 0.5f);
    filt(p, 10.6f, 0.0f, 1.5f, 0.0f, 0.15f, 0.0f, 0.3f, 0.8f);
    p->velo = 0.75f, p->gain = 1.1f;
    /* MOON: round: a sine with a soft pluck edge, a triangle beside it */
    snd4(&w->snd[M], op(1, 0, 0.8f, 0), own(1, 0, 0.18f, 0, 0, 0.0f, 0.25f, 0.08f), op(1, 0, 0.30f, 12), OFF, 1, 0.0f);
    p = &w->prm[M], *p = base();
    p->alg = 4;
    adsr(p, 0.003f, 0.8f, 0.5f, 0.15f);
    p->velo = 0.5f, p->gain = 1.5f;
    /* COMET: a soft lead: a triangle and a little saw, a gentle filter, vibrato */
    snd4(&w->snd[C], op(1, 0, 0.50f, 12), op(1, 5, 0.17f, 8), op(2, 0, 0.06f, 0), OFF, 2, 0.035f);
    p = &w->prm[C], *p = base();
    adsr(p, 0.03f, 1.0f, 0.85f, 0.4f);
    filt(p, 10.8f, 0.1f, 1.0f, 0.02f, 0.6f, 0.6f, 0.5f, 0.5f);
    lfo(p, 5.0f, LFO_SINE, 0.13f, 0.0f);
    p->velo = 0.5f;
    w->mix[S] = mix(0.75f, 0.7f, 0.1f, 0.5f, 1.0f);
    w->mix[P] = mix(1.00f, 0.1f, 0.45f, 0.4f, 1.0f);
    w->mix[M] = mix(1.00f, 0.0f, 0.0f, 0.08f, 0.0f);
    w->mix[C] = mix(0.85f, 0.25f, 0.4f, 0.45f, 0.5f);
    w->mix[ENG_PART_DRUMS] = mix(0.7f, 0.0f, 0.1f, 0.25f, 0.9f);
    budget(w, 4, 4, 1, 1);
    fx(w, 0.45f, 0.35f, 110.0f, 0.5f, 0.35f, 0.25f, 0.4f, 5.0f, 0.3f, 0.25f);
    kit(w, 2.0f, 0.9f, 0.55f, 0.2f, 0.4f);
    trim(w, -3.5f, -1.0f, -0.7f, 5.8f, 1.0f);
}

static void eclipse(ws_world_t *w)       /* cinematic, tense, beautiful. Phrygian / harmonic minor, 84 */
{
    eng_params_t *p;
    names(w, "ECLIPSE", "WIDE STRINGS", "DARK PLUCK", "DEEP BASS", "LAMENT", "TAIKO KIT");
    /* SUN: string section: four saws spread wide, slow bow, the filter swelling and breathing */
    snd4(&w->snd[S], op(1, -14, 0.30f, 8), op(1, 10, 0.30f, 8), op(1, -3, 0.28f, 8), op(2, 6, 0.10f, 8), 0, 0);
    p = &w->prm[S], *p = base();
    adsr(p, 1.2f, 2.0f, 0.9f, 3.0f);
    filt(p, 9.8f, 0.1f, 1.0f, 1.5f, 3.0f, 0.6f, 3.0f, 0.4f);
    lfo(p, 0.25f, LFO_DRIFT, 0.06f, 0.35f);   /* each voice its own slow wander (6 cents): a section, not a machine */
    p->detune = 0.4f, p->velo = 0.4f;
    /* PLANETS: a dark pluck: two saws and a sine, a low filter that opens with the touch */
    snd4(&w->snd[P], op(1, -4, 0.40f, 8), op(1, 4, 0.40f, 8), op(1, 0, 0.22f, 0), OFF, 0, 0);
    p = &w->prm[P], *p = base();
    p->alg = 6;
    adsr(p, 0.002f, 1.0f, 0.0f, 0.7f);
    filt(p, 8.0f, 0.3f, 2.6f, 0.0f, 0.3f, 0.0f, 0.5f, 0.4f);
    p->velo = 0.75f;
    /* MOON: deep: a sine and a filtered saw, legato, slow glide */
    snd4(&w->snd[M], op(1, 0, 0.75f, 0), op(1, 0, 0.25f, 8), OFF, OFF, 2, 0.08f);
    p = &w->prm[M], *p = base();
    adsr(p, 0.01f, 1.0f, 0.8f, 0.4f);
    filt(p, 8.0f, 0.2f, 1.0f, 0.0f, 0.6f, 0.3f, 0.4f, 0.3f);
    p->velo = 0.4f, p->gain = 1.6f;
    /* COMET: a lament (cello / duduk): a saw and a pulse, bowed in, a filter that leans in, wide slow vibrato */
    snd4(&w->snd[C], op(1, -3, 0.33f, 8), op(1, 3, 0.25f, 10), op(1, 0, 0.20f, 0), OFF, 2, 0.09f);
    p = &w->prm[C], *p = base();
    adsr(p, 0.12f, 1.0f, 0.85f, 0.8f);
    filt(p, 10.0f, 0.25f, 1.2f, 0.15f, 0.8f, 0.5f, 0.6f, 0.5f);
    lfo(p, 4.6f, LFO_SINE, 0.2f, 0.0f);
    p->velo = 0.5f;
    w->mix[S] = mix(0.80f, 0.6f, 0.1f, 0.7f, 1.0f);
    w->mix[P] = mix(0.95f, 0.0f, 0.5f, 0.5f, 1.0f);
    w->mix[M] = mix(1.00f, 0.0f, 0.0f, 0.1f, 0.0f);
    w->mix[C] = mix(0.85f, 0.2f, 0.35f, 0.6f, 0.4f);
    w->mix[ENG_PART_DRUMS] = mix(0.85f, 0.0f, 0.05f, 0.45f, 0.8f);
    budget(w, 4, 4, 1, 1);
    fx(w, 0.35f, 0.25f, 120.0f, 1.0f, 0.4f, 0.22f, 0.5f, 7.0f, 0.45f, 0.2f);
    kit(w, -3.0f, 1.4f, 0.35f, 0.5f, 0.7f);
    trim(w, 0.0f, 8.3f, -3.6f, 7.8f, -1.5f);
}

static void tides(ws_world_t *w)         /* warm groove. Dorian, 100 */
{
    eng_params_t *p;
    names(w, "TIDES", "RHODES", "NYLON", "WARM BASS", "WHISTLE", "BRUSH KIT");
    /* SUN: a Rhodes: two stacks, the body and a struck second, tremolo across the stereo */
    snd4(&w->snd[S], op(1, 0, 0.9f, 0), own(1, 0, 0.22f, 0, 0, 0.0f, 1.2f, 0.15f),
         own(1, 3, 0.35f, 0, 1, 0.0f, 2.0f, 0.1f), own(1, 0, 0.12f, 0, 0, 0.0f, 0.3f, 0.05f), 0, 0);
    p = &w->prm[S], *p = base();
    p->alg = 4;
    adsr(p, 0.004f, 3.0f, 0.5f, 1.0f);
    lfo(p, 4.0f, LFO_SINE, 0.0f, 0.0f);
    p->trem = 0.35f, p->velo = 0.6f, p->gain = 1.1f;
    /* PLANETS: nylon: a sine plucked by a quick modulator, a struck third harmonic, softened */
    snd4(&w->snd[P], op(1, 0, 1.0f, 0), own(1, 0, 0.25f, 0, 0, 0.0f, 0.3f, 0.05f),
         own(3, 0, 0.12f, 0, 1, 0.0f, 0.15f, 0.0f), own(1, 0, 0.10f, 0, 0, 0.0f, 0.1f, 0.0f), 0, 0);
    p = &w->prm[P], *p = base();
    p->alg = 4;
    adsr(p, 0.001f, 1.3f, 0.0f, 0.5f);
    filt(p, 10.8f, 0.0f, 1.5f, 0.0f, 0.25f, 0.0f, 0.3f, 0.7f);
    p->velo = 0.7f;
    /* MOON: a warm bass: saw and square under a low resonant filter */
    snd4(&w->snd[M], op(1, 0, 0.45f, 8), op(1, 3, 0.28f, 9), op(1, 0, 0.30f, 0), OFF, 1, 0.02f);
    p = &w->prm[M], *p = base();
    p->alg = 6;
    adsr(p, 0.003f, 0.6f, 0.6f, 0.12f);
    filt(p, 8.4f, 0.35f, 2.2f, 0.0f, 0.25f, 0.2f, 0.15f, 0.3f);
    p->velo = 0.6f, p->gain = 1.4f;
    /* COMET: a whistle: a sine, a breath, vibrato */
    snd4(&w->snd[C], op(1, 0, 0.7f, 0), own(1, 0, 0.05f, 13, 1, 0.005f, 0.08f, 0.0f), op(2, 0, 0.04f, 0), OFF, 2,
         0.06f);
    p = &w->prm[C], *p = base();
    adsr(p, 0.04f, 1.0f, 0.85f, 0.35f);
    lfo(p, 5.5f, LFO_SINE, 0.22f, 0.0f);
    p->velo = 0.5f;
    w->mix[S] = mix(0.75f, 0.5f, 0.15f, 0.4f, 1.0f);
    w->mix[P] = mix(1.00f, 0.1f, 0.4f, 0.35f, 1.0f);
    w->mix[M] = mix(1.00f, 0.0f, 0.0f, 0.06f, 0.0f);
    w->mix[C] = mix(0.8f, 0.2f, 0.45f, 0.4f, 0.5f);
    w->mix[ENG_PART_DRUMS] = mix(0.8f, 0.0f, 0.05f, 0.2f, 0.8f);
    budget(w, 4, 4, 1, 1);
    fx(w, 0.4f, 0.4f, 100.0f, 0.75f, 0.35f, 0.2f, 0.35f, 3.5f, 0.45f, 0.0f);
    kit(w, 0.0f, 1.0f, 0.4f, 0.3f, 0.4f);
    trim(w, -2.0f, -1.0f, 4.4f, 3.1f, 0.0f);
}

static void solstice(ws_world_t *w)      /* slow golden chords. Major, plagal, 64 */
{
    eng_params_t *p;
    names(w, "SOLSTICE", "CHOIR", "HARP", "SUB", "HORN", "TIMPANI");
    /* SUN: a choir: two saws and a triangle through a resonant low-pass (a vowel), each voice drifting its own way */
    snd4(&w->snd[S], op(1, -8, 0.30f, 8), op(1, 8, 0.30f, 8), op(1, 0, 0.25f, 12), OFF, 0, 0);
    p = &w->prm[S], *p = base();
    p->alg = 6;
    adsr(p, 1.5f, 3.0f, 0.9f, 3.5f);
    filt(p, 9.6f, 0.45f, 0.6f, 1.5f, 3.0f, 0.5f, 3.0f, 0.3f);
    lfo(p, 0.4f, LFO_DRIFT, 0.08f, 0.0f);
    p->detune = 0.35f, p->velo = 0.3f;
    /* PLANETS: a harp: a sine, a quick 2x modulator, a long struck body */
    snd4(&w->snd[P], op(1, 0, 1.0f, 0), own(2, 0, 0.20f, 0, 0, 0.0f, 0.15f, 0.1f),
         own(1, 0, 0.45f, 0, 1, 0.0f, 1.2f, 0.0f), own(1, 0, 0.04f, 0, 0, 0.0f, 0.5f, 0.0f), 0, 0);
    p = &w->prm[P], *p = base();
    p->alg = 4;
    adsr(p, 0.001f, 2.2f, 0.0f, 1.2f);
    filt(p, 11.0f, 0.0f, 1.2f, 0.0f, 0.3f, 0.0f, 0.5f, 0.7f);
    p->velo = 0.7f;
    snd4(&w->snd[M], op(1, 0, 0.9f, 0), own(1, 0, 0.10f, 0, 0, 0.0f, 0.5f, 0.25f), OFF, OFF, 2, 0.08f);
    p = &w->prm[M], *p = base();
    p->alg = 0;
    adsr(p, 0.02f, 1.2f, 0.8f, 0.6f);
    p->velo = 0.4f, p->gain = 1.7f;
    /* COMET: a horn: two saws and a sub sine, the filter swelling in with each note */
    snd4(&w->snd[C], op(1, -3, 0.40f, 8), op(1, 3, 0.35f, 8), op(0.5f, 0, 0.15f, 0), OFF, 2, 0.07f);
    p = &w->prm[C], *p = base();
    p->alg = 6;
    adsr(p, 0.06f, 1.0f, 0.85f, 0.5f);
    filt(p, 9.0f, 0.1f, 2.0f, 0.12f, 0.6f, 0.55f, 0.5f, 0.5f);
    lfo(p, 5.0f, LFO_SINE, 0.1f, 0.0f);
    p->velo = 0.6f;
    w->mix[S] = mix(0.80f, 0.6f, 0.1f, 0.75f, 1.0f);
    w->mix[P] = mix(0.95f, 0.1f, 0.4f, 0.6f, 1.0f);
    w->mix[M] = mix(1.00f, 0.0f, 0.0f, 0.1f, 0.0f);
    w->mix[C] = mix(0.8f, 0.15f, 0.3f, 0.6f, 0.3f);
    w->mix[ENG_PART_DRUMS] = mix(0.6f, 0.0f, 0.0f, 0.5f, 0.6f);
    budget(w, 4, 4, 1, 1);
    fx(w, 0.4f, 0.2f, 120.0f, 1.0f, 0.35f, 0.2f, 0.55f, 10.0f, 0.4f, 0.5f);
    kit(w, -5.0f, 1.6f, 0.3f, 0.3f, 0.6f);
    trim(w, -1.1f, -1.0f, -5.7f, 7.6f, -0.8f);
}

static void quasar(ws_world_t *w)        /* fast, sparkling. Whole-tone / augmented flares, 128 */
{
    eng_params_t *p;
    names(w, "QUASAR", "BRIGHT PAD", "FAST PLUCK", "ACID BASS", "PULSE LEAD", "CLUB KIT");
    snd4(&w->snd[S], op(1, -12, 0.28f, 8), op(1, 9, 0.28f, 8), op(2, -5, 0.14f, 8), op(1, 17, 0.24f, 8), 0, 0);
    p = &w->prm[S], *p = base();
    adsr(p, 0.4f, 2.0f, 0.85f, 1.8f);
    filt(p, 10.6f, 0.1f, 1.0f, 0.5f, 2.0f, 0.5f, 1.5f, 0.4f);
    lfo(p, 0.25f, LFO_SINE, 0.0f, 0.4f);
    p->detune = 0.3f, p->velo = 0.3f;
    snd4(&w->snd[P], op(1, -6, 0.40f, 8), op(1, 6, 0.40f, 8), op(2, 0, 0.12f, 0), OFF, 0, 0);
    p = &w->prm[P], *p = base();
    p->alg = 6;
    adsr(p, 0.001f, 0.22f, 0.0f, 0.18f);
    filt(p, 9.0f, 0.35f, 3.4f, 0.0f, 0.12f, 0.0f, 0.15f, 0.4f);
    p->velo = 0.8f;
    /* MOON: acid: one saw, a squelching resonant filter, slides */
    snd4(&w->snd[M], op(1, 0, 0.55f, 8), op(1, 2, 0.15f, 8), op(0.5f, 0, 0.2f, 0), OFF, 2, 0.06f);
    p = &w->prm[M], *p = base();
    p->alg = 6;
    adsr(p, 0.002f, 0.4f, 0.7f, 0.1f);
    filt(p, 8.2f, 0.72f, 3.5f, 0.0f, 0.2f, 0.1f, 0.15f, 0.3f);
    p->velo = 0.8f, p->gain = 1.3f;
    snd4(&w->snd[C], op(1, -5, 0.40f, 10), op(1, 5, 0.34f, 9), OFF, OFF, 2, 0.04f);
    p = &w->prm[C], *p = base();
    adsr(p, 0.005f, 1.0f, 0.8f, 0.3f);
    filt(p, 11.0f, 0.2f, 1.2f, 0.0f, 0.3f, 0.6f, 0.3f, 0.5f);
    lfo(p, 5.5f, LFO_SINE, 0.1f, 0.0f);
    p->pwm = 0.35f, p->velo = 0.5f;
    w->mix[S] = mix(0.65f, 0.5f, 0.15f, 0.5f, 1.0f);
    w->mix[P] = mix(0.95f, 0.0f, 0.55f, 0.3f, 1.0f);
    w->mix[M] = mix(1.00f, 0.0f, 0.0f, 0.05f, 0.0f);
    w->mix[C] = mix(0.8f, 0.1f, 0.45f, 0.35f, 0.4f);
    w->mix[ENG_PART_DRUMS] = mix(0.95f, 0.0f, 0.05f, 0.15f, 0.7f);
    budget(w, 3, 5, 1, 1);
    fx(w, 0.3f, 0.5f, 90.0f, 0.75f, 0.45f, 0.25f, 0.3f, 3.0f, 0.35f, 0.3f);
    kit(w, 1.0f, 0.9f, 0.6f, 0.45f, 0.6f);
    trim(w, 2.9f, 9.7f, 4.1f, 8.8f, -4.1f);
}

static void void_(ws_world_t *w)         /* sparse, deep space. Minimal, quartal, 56 */
{
    eng_params_t *p;
    names(w, "VOID", "DRONE", "SOFT PING", "SUB", "DISTANT", "DEEP KIT");
    snd4(&w->snd[S], op(0.5f, -6, 0.30f, 8), op(0.5f, 6, 0.30f, 8), op(1, 2, 0.25f, 8), op(1.5f, 0, 0.08f, 8), 0, 0);
    p = &w->prm[S], *p = base();
    adsr(p, 3.0f, 4.0f, 0.9f, 6.0f);
    filt(p, 8.8f, 0.2f, 1.0f, 3.0f, 5.0f, 0.5f, 5.0f, 0.3f);
    lfo(p, 0.04f, LFO_SINE, 0.0f, 0.8f);
    p->detune = 0.35f, p->velo = 0.2f;
    snd4(&w->snd[P], op(1, 0, 0.55f, 12), own(2, 0, 0.10f, 0, 1, 0.0f, 0.3f, 0.0f), op(1, 5, 0.2f, 0), OFF, 0, 0);
    p = &w->prm[P], *p = base();
    adsr(p, 0.004f, 2.5f, 0.0f, 2.0f);
    filt(p, 10.0f, 0.0f, 1.2f, 0.0f, 0.4f, 0.0f, 0.8f, 0.6f);
    p->velo = 0.6f;
    snd4(&w->snd[M], op(1, 0, 0.9f, 0), own(1, 0, 0.08f, 0, 0, 0.0f, 0.6f, 0.2f), OFF, OFF, 2, 0.1f);
    p = &w->prm[M], *p = base();
    p->alg = 0;
    adsr(p, 0.05f, 1.5f, 0.85f, 1.0f);
    p->velo = 0.3f, p->gain = 1.7f;
    snd4(&w->snd[C], op(1, 0, 0.5f, 12), own(1, 0, 0.04f, 13, 1, 0.02f, 0.2f, 0.0f), op(1, 4, 0.2f, 0), OFF, 2, 0.1f);
    p = &w->prm[C], *p = base();
    adsr(p, 0.2f, 1.0f, 0.85f, 1.2f);
    filt(p, 10.6f, 0.0f, 0.5f, 0.2f, 0.8f, 0.6f, 0.8f, 0.5f);
    lfo(p, 4.4f, LFO_SINE, 0.15f, 0.0f);
    p->velo = 0.4f;
    w->mix[S] = mix(0.80f, 0.6f, 0.1f, 0.8f, 1.0f);
    w->mix[P] = mix(0.9f, 0.1f, 0.6f, 0.75f, 1.0f);
    w->mix[M] = mix(1.00f, 0.0f, 0.0f, 0.12f, 0.0f);
    w->mix[C] = mix(0.7f, 0.2f, 0.5f, 0.85f, 0.6f);
    w->mix[ENG_PART_DRUMS] = mix(0.55f, 0.0f, 0.1f, 0.6f, 0.8f);
    budget(w, 4, 4, 1, 1);
    fx(w, 0.5f, 0.15f, 140.0f, 1.5f, 0.55f, 0.3f, 0.6f, 14.0f, 0.4f, 0.6f);
    kit(w, -4.0f, 1.5f, 0.25f, 0.3f, 0.8f);
    trim(w, -0.5f, 4.0f, -6.9f, 4.7f, -2.0f);
}

static void build(void)
{
    nebula(&W[WS_NEBULA]);
    pulsar(&W[WS_PULSAR]);
    aurora(&W[WS_AURORA]);
    eclipse(&W[WS_ECLIPSE]);
    tides(&W[WS_TIDES]);
    solstice(&W[WS_SOLSTICE]);
    quasar(&W[WS_QUASAR]);
    void_(&W[WS_VOID]);
    built = 1;
}

const ws_world_t *ws_world(uint32_t w)
{
    if (!built)
        build();
    return &W[w % WS_NWORLD];
}
#else
#include "worlds_data.h"                 /* W[]: the builder's worlds, generated (const: in flash) */

const ws_world_t *ws_world(uint32_t w) { return &W[w % WS_NWORLD]; }
#endif

void ws_fx(const ws_world_t *w, float bpm, float space, eng_params_t *out)
{
    float s = fm_clampf(space, 0.0f, 1.0f);
    *out = w->fx;
    out->rev_mix = fm_minf(w->fx.rev_mix * (0.3f + 1.4f * s), 0.8f);
    out->rev_secs = fm_clampf(w->fx.rev_secs * fm_exp2f((s - 0.5f) * 1.6f), 0.5f, 16.0f);
    out->shimmer = fm_clampf(w->fx.shimmer * (0.4f + 1.2f * s), 0.0f, 1.0f);
    out->dly_mix = fm_minf(w->fx.dly_mix * (0.4f + 1.2f * s), 0.7f);
    out->dly_samples = w->dly_beats * 60.0f / fm_maxf(bpm, 20.0f) * ENG_SR;
    while (out->dly_samples > ENG_DLY_MAX)   /* longer than the line at a slow tempo: half, still in time */
        out->dly_samples *= 0.5f;
}

void ws_part(const ws_world_t *w, uint32_t part, float energy, eng_params_t *out)
{
    float e = fm_clampf(energy, 0.0f, 1.0f) - 0.5f;
    *out = w->prm[part % ENG_NVPART];
    if (out->filter) {
        out->cut += e * 1.8f;            /* +- 0.9 octave */
        out->env *= 1.0f + e * 0.5f;
    }
    out->tone *= fm_exp2f(e * 0.6f);
}

void ws_play(const ws_world_t *w, float bpm, float space, float energy, float drums, uint32_t n)
{
    eng_params_t p;
    eng_mix_t dm;
    uint32_t k;
    for (k = 0; k < ENG_NVPART; k++) {
        ws_part(w, k, energy, &p);
        eng_set_part(k, &w->snd[k], &p, n);
        eng_part_mix(k, &w->mix[k]);
    }
    ws_fx(w, bpm, space, &p);
    eng_set_fx(&p, n);
    dm = w->mix[ENG_PART_DRUMS];
    dm.level *= fm_clampf(drums, 0.0f, 1.0f);
    eng_part_mix(ENG_PART_DRUMS, &dm);
    eng_part_budget(w->budget);
    eng_drum_kit(&w->kit);
}
