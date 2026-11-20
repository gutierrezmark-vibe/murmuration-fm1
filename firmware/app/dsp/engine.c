/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Nick Culbertson */
/* Mighty Arp's sound (engine.h). Voices -> tremolo -> chorus -> ping-pong delay -> reverb (with shimmer) -> out.
 *
 * Murmuration 3 (ORRERY, 2026, Mark Gutierrez's v3 work) made it multi-timbral, keeping the above as the single-sound
 * path: each voice belongs to a part (SUN, PLANETS, MOON, COMET) with its own sound, knobs, LFO, PWM and tremolo;
 * the parts' voices render into a buffer pair a part (a pair a core), mixed then into the dry stereo and three mono
 * sends (chorus, delay, reverb) at the part's level; a small drum synth beside the voices; the macros (flare,
 * tension). The single path renders straight into the dry mix as before. */
#include "engine.h"
#include "plat.h"
#include "fastmath.h"

#define SR ENG_SR

/* ------------------------------------------------------------------ tables --- */
#define SIN_N 2048u
static float sin_tab[SIN_N + 1];
/* ph in turns, -64 .. 64 (a phase plus its modulation: far inside that): the table, read between its points. The
 * offset makes it positive, so a truncation is its floor (no floorf: this runs four times a voice a sample) */
#define PH_OFS 64.0f
static inline float sin_t(float ph)
{
    float x = (ph + PH_OFS) * (float)SIN_N, f;
    uint32_t i = (uint32_t)x;
    f = x - (float)i;
    i &= SIN_N - 1u;
    return sin_tab[i] + (sin_tab[i + 1] - sin_tab[i]) * f;
}

/* W9, the saw: band-limited, so a high note carries only the harmonics it can (below 18 kHz) and never folds back as
 * noise. A table every third of an octave: a note's next table is only a little duller, so neighbouring notes match
 * and a glide or a vibrato across a table's edge is not heard (a table an octave, the top harmonic halved at the
 * edge). 512 points (and the first again at the end, for the interpolation), int16, made at the start by adding up
 * the harmonics (1/h each), at most a quarter of the table's points (more, and reading between them would add grit
 * to low notes). Band b holds what a note up to SAW_TOP0 x 2^(b/3) may carry */
#define SAW_N 512u
#define SAW_BANDS 30u
#define SAW_TOP0 40.0f                   /* Hz: band 0's top; band 29's is 32 kHz */
static PLAT_POOL int16_t saw_tab[SAW_BANDS][SAW_N + 1];

static float saw_top[SAW_BANDS];         /* each band's top, Hz */

static void saw_init(void)
{
    static float acc[SAW_N];
    uint32_t b, i, h;
    for (b = 0; b < SAW_BANDS; b++) {
        float top = SAW_TOP0 * fm_exp2f((float)b / 3.0f), peak = 0.0f;
        uint32_t nh = (uint32_t)(18000.0f / top);
        if (nh > SAW_N / 4u)
            nh = SAW_N / 4u;
        if (nh < 1u)
            nh = 1u;
        for (i = 0; i < SAW_N; i++)
            acc[i] = 0.0f;
        for (h = 1; h <= nh; h++) {      /* sin(2 pi h i / SAW_N) / h, from the sine table (2048 = 4 x 512) */
            float g = 1.0f / (float)h;
            for (i = 0; i < SAW_N; i++)
                acc[i] += sin_tab[(h * i * (SIN_N / SAW_N)) & (SIN_N - 1u)] * g;
        }
        for (i = 0; i < SAW_N; i++)
            peak = fm_maxf(peak, fm_fabsf(acc[i]));
        for (i = 0; i < SAW_N; i++)
            saw_tab[b][i] = (int16_t)(acc[i] / peak * 32000.0f);
        saw_tab[b][SAW_N] = saw_tab[b][0];
        saw_top[b] = top;
    }
}

static const int16_t *saw_band(float hz)  /* the table for an operator at hz: the first whose top it is under */
{
    uint32_t b = 0;
    while (b + 1u < SAW_BANDS && hz > saw_top[b])
        b++;
    return saw_tab[b];
}

static inline float saw_t(float ph, const int16_t *t)   /* ph as sin_t's */
{
    float x = (ph + PH_OFS) * (float)SAW_N, f;
    uint32_t i = (uint32_t)x;
    f = x - (float)i;
    i &= SAW_N - 1u;
    return ((float)t[i] + ((float)t[i + 1] - (float)t[i]) * f) * (1.0f / 32000.0f);
}

/* W13, the triangle: odd harmonics at 1/h^2, so few that a table an octave is enough (its top harmonic at a table's
 * edge is 40 dB down); the saw's 512 points, its format */
#define TRI_BANDS 10u
static PLAT_POOL int16_t tri_tab[TRI_BANDS][SAW_N + 1];

static void tri_init(void)
{
    static float acc[SAW_N];
    uint32_t b, i, h;
    for (b = 0; b < TRI_BANDS; b++) {
        float top = SAW_TOP0 * (float)(1u << b), peak = 0.0f;
        uint32_t nh = (uint32_t)(18000.0f / top);
        if (nh > SAW_N / 4u)
            nh = SAW_N / 4u;
        for (i = 0; i < SAW_N; i++)
            acc[i] = 0.0f;
        for (h = 1; h <= (nh ? nh : 1u); h += 2u) {   /* odd ones, alternating */
            float g = (h & 2u ? -1.0f : 1.0f) / (float)(h * h);
            for (i = 0; i < SAW_N; i++)
                acc[i] += sin_tab[(h * i * (SIN_N / SAW_N)) & (SIN_N - 1u)] * g;
        }
        for (i = 0; i < SAW_N; i++)
            peak = fm_maxf(peak, fm_fabsf(acc[i]));
        for (i = 0; i < SAW_N; i++)
            tri_tab[b][i] = (int16_t)(acc[i] / peak * 32000.0f);
        tri_tab[b][SAW_N] = tri_tab[b][0];
    }
}

static const int16_t *tri_band(float hz)
{
    uint32_t b = 0;
    while (b + 1u < TRI_BANDS && hz > SAW_TOP0 * (float)(1u << b))
        b++;
    return tri_tab[b];
}

/* the table waves, W9..W13: the saw; the square and the pulses, each a saw less the same saw moved on by the pulse's
 * width (so they are band-limited too, and need no tables of their own); the triangle (t is then its table). The
 * widths (0.5, 0.25, 0.125) move with the LFO (PWM: pw_d, set a block in eng_set), each scaled to the square's
 * loudness, sqrt(0.25 / (d (1 - d))) */
static inline float tab_wave(float x, uint32_t w, const int16_t *t, const float *pw_d, const float *pw_s)
{                                        /* (pw_d, pw_s: the voice's part's widths and scales) */
    if (w >= 9u && w <= 11u)             /* W10 SQUARE, W11 PULSE 25%, W12 PULSE 12.5% */
        return (saw_t(x, t) - saw_t(x + pw_d[w - 9u], t)) * pw_s[w - 9u];
    return saw_t(x, t);                  /* W9 SAW, W13 TRIANGLE */
}

/* the eight waves, as the TX81Z's: W1 the sine, W2 its halves squared, W3 W4 their positive halves, W5..W8 the same
 * at twice the speed in the first half of the turn and silent in the second */
static inline float wave(float ph, uint32_t w)
{
    float s, f;
    switch (w) {
    case 0:
        return sin_t(ph);
    case 1:
        s = sin_t(ph);
        return s * fm_fabsf(s);
    case 2:
        s = sin_t(ph);
        return s > 0.0f ? s : 0.0f;
    case 3:
        s = sin_t(ph);
        return s > 0.0f ? s * s : 0.0f;
    default:
        f = ph + PH_OFS;
        f -= (float)(uint32_t)f;
        if (f >= 0.5f)
            return 0.0f;
        s = sin_t(2.0f * f);
        switch (w) {
        case 4:
            return s;
        case 5:
            return s * fm_fabsf(s);
        case 6:
            return fm_fabsf(s);
        default:
            return s * s;
        }
    }
}

static uint32_t erng = 0x2545F491u;
static inline uint32_t rnd(void)         /* xorshift32 */
{
    erng ^= erng << 13;
    erng ^= erng >> 17;
    erng ^= erng << 5;
    return erng;
}
static inline float rnd_f(void) { return (float)(rnd() >> 8) * (1.0f / 8388608.0f) - 1.0f; }   /* -1 .. 1 */

/* the per-sample factor of a fall to 1/1000 in s seconds */
static float fall_coef(float s) { return fm_exp2f(-9.965784f / (fm_maxf(s, 0.0005f) * SR)); }

/* ------------------------------------------------------------- algorithms --- */
/* MOD[alg][k]: the operators (bit j = operator j + 1) that modulate operator k + 1. They are computed 4, 3, 2, 1, so
 * a modulator always comes first. CAR[alg]: the carriers */
const uint8_t ENG_MOD[8][4] = {
    {0x2, 0x4, 0x8, 0},                  /* 1: 4 > 3 > 2 > 1 */
    {0x2, 0xC, 0, 0},                    /* 2: (3 + 4) > 2 > 1 */
    {0xA, 0x4, 0, 0},                    /* 3: 3 > 2 > 1, 4 > 1 */
    {0x6, 0, 0x8, 0},                    /* 4: 4 > 3 > 1, 2 > 1 */
    {0x2, 0, 0x8, 0},                    /* 5: 2 > 1, 4 > 3 */
    {0x8, 0x8, 0x8, 0},                  /* 6: 4 > 1, 2, 3 */
    {0, 0, 0x8, 0},                      /* 7: 4 > 3, 2, 1 */
    {0, 0, 0, 0},                        /* 8: four carriers */
};
const uint8_t ENG_CAR[8] = {0x1, 0x1, 0x1, 0x1, 0x5, 0x7, 0x7, 0xF};
#define MOD ENG_MOD
#define CAR ENG_CAR
static const float DSIGN[4] = {-1.0f, 0.5f, 1.0f, -0.5f};   /* DETUNE: each operator's way */

/* ------------------------------------------------------------------ voices --- */
typedef struct {
    int32_t note, gate;                  /* gate: samples before the arp releases it; -1 a key holds it */
    uint32_t nz;                         /* W14 NOISE's generator, the voice's own (two cores render voices) */
    uint32_t age;
    uint8_t on, rel, shed, wv[4], att[4];   /* att[k]: operator k still rising; shed: fading out for the CPU */
    uint8_t part;                        /* its part (ENG_PART_SUN..COMET; the single path: 0) */
    const int16_t *tab[4];               /* a table wave's table, for its pitch now (voice_pitch; 0 a sine's) */
    const int16_t *tab_was[4];           /* the one before, faded out over XF_N samples (xf: how much of it is left) */
    float xf[4];
    float env[4], pk[4], ai[4], tgt[4], kk[4], sus[4], dk[4], rk[4];
    float lvl[4], lvl0[4], cl[4], cr[4], ic[4];   /* lvl0: before the high-note taper (voice_pitch); ic: 1 a
                                                   * carrier (its envelope ends the voice) */
    uint8_t alg;                         /* its algorithm, from the note on */
    float ph[4], inc[4], rat[4];
    float fb1, fb2, fbk;
    float f, f_to;                       /* the note, turns a sample, gliding to f_to */
    float drift, drift_to;
    /* the filter: its envelope (fe, rising while fatt), where it starts (fbase: log2 Hz with the key) and how far it
     * opens (famt: octaves, with the velocity); its coefficients now and their step a sample to the block's end, and
     * its state, left and right (Simper's state-variable low-pass, the trapezoidal one: stable at any cutoff) */
    uint8_t flt, fatt;
    float fe, fbase, famt, fvel;         /* fvel: the note's velocity's share of ENV AMOUNT */
    float fwet, fwet_to;                 /* how much of the filtered sound, fading to fwet_to (the filter on, off) */
    float fa1, fa2, fa3, fd1, fd2, fd3;
    float fl1, fl2, fr1, fr2;
    uint32_t drift_n;
} voice_t;
static voice_t vc[ENG_NVOICE];
static uint32_t vc_age, vc_cap = ENG_NVOICE;   /* the voices a new note may take: fewer after an overload */
static int32_t shed_note = -1;           /* the note eng_shed last let go (the host's tests) */

/* the second core (eng_cpu2): it renders voices C2_FIRST.. into its own buffers while this one renders the rest
 * and then the effects; new notes go to whichever side has fewer (eng_note_on) */
#define C2_FIRST 4u
static int (*c2_run)(void (*)(uint32_t), uint32_t);
static int (*c2_wait)(void);

/* the parts: each its sound and knobs (copied a block), its LFO, PWM widths and tremolo; its mix (level, pan, sends)
 * and the gains its bus runs at, stepped across a block. The single path uses part 0 */
typedef struct {
    eng_sound_t s;
    eng_params_t p;                      /* as set, the macros on it (multi-part mode) */
    uint8_t has_s;
    float lfo_ph, lfo_val, lfo_sh, lfo_dg, lfo_dg_to, drift_k;
    float pw_d[3], pw_s[3];
    float trem_l, trem_r, trem_l_to, trem_r_to;
} part_t;
static part_t pt[ENG_NVPART] = {
    {.pw_d = {0.5f, 0.25f, 0.125f}, .pw_s = {0.5f, 0.577f, 0.756f}, .trem_l = 1, .trem_r = 1, .trem_l_to = 1, .trem_r_to = 1},
    {.pw_d = {0.5f, 0.25f, 0.125f}, .pw_s = {0.5f, 0.577f, 0.756f}, .trem_l = 1, .trem_r = 1, .trem_l_to = 1, .trem_r_to = 1},
    {.pw_d = {0.5f, 0.25f, 0.125f}, .pw_s = {0.5f, 0.577f, 0.756f}, .trem_l = 1, .trem_r = 1, .trem_l_to = 1, .trem_r_to = 1},
    {.pw_d = {0.5f, 0.25f, 0.125f}, .pw_s = {0.5f, 0.577f, 0.756f}, .trem_l = 1, .trem_r = 1, .trem_l_to = 1, .trem_r_to = 1},
};
static eng_params_t fxp;                 /* the effects' knobs: the single path's eng_params_t, or eng_set_fx's */
static uint8_t multi;                    /* multi-part mode (eng_set_part), else the single path (eng_set) */
/* a part's bus (DRUMS the fifth): its mix, its gains (left, right, chorus, delay, reverb) at the block's start and
 * their step a sample, and its loudness this block (the meter) */
typedef struct {
    eng_mix_t mix;
    float g[5], d[5], to[5], acc, meter;
} bus_t;
static bus_t bus[ENG_NPART] = {
    {{1, 0, 0.5f, 0.2f, 0.6f, 1}, {0}, {0}, {0}, 0, 0}, {{1, 0, 0, 0.4f, 0.4f, 1}, {0}, {0}, {0}, 0, 0},
    {{1, 0, 0, 0, 0.1f, 1}, {0}, {0}, {0}, 0, 0},      {{1, 0, 0.2f, 0.4f, 0.4f, 1}, {0}, {0}, {0}, 0, 0},
    {{1, 0, 0, 0, 0.15f, 1}, {0}, {0}, {0}, 0, 0},
};
static uint8_t budget[ENG_NVPART] = {4, 4, 1, 1};
static float flare_to, tension_to, flare_now, tension_now;   /* the macros: asked, and smoothed (a block) */
static uint32_t blk_n = ENG_BLOCK;       /* the block's length (eng_set_part, eng_set_fx) */
static uint8_t blk_new;                  /* the buses' gains still to be worked out for this block */

/* the operators' speeds from the note, the glide and the LFO; and their levels, tapered high up: there a modulator's
 * sidebands fold back past half the sample rate as noise. A modulator fades from 8 kHz to nothing at 20, a carrier from
 * 16 to 20, smoothly (no cliff between neighbouring notes), and as the pitch moves (glides, bends, legato) */
static void voice_pitch(voice_t *v)
{
    const part_t *P = &pt[v->part];
    float x = P->p.lfo_shape == LFO_DRIFT ? v->drift : P->lfo_val;
    float m = v->f * fm_exp2f((x * P->p.vib + P->p.bend) * (1.0f / 12.0f));
    uint32_t k;
    for (k = 0; k < 4u; k++) {
        float hz = m * v->rat[k] * SR, lo = v->ic[k] > 0.0f ? 16000.0f : 8000.0f;
        v->inc[k] = m * v->rat[k];
        if (v->wv[k] >= 8u && v->wv[k] != 13u) {   /* a table wave: its band for this pitch; a change mid-note fades
                                                     * across (W14 NOISE has none) */
            const int16_t *t = v->wv[k] == 12u ? tri_band(hz) : saw_band(hz);
            if (v->tab[k] && t != v->tab[k]) {
                v->tab_was[k] = v->tab[k];
                v->xf[k] = 1.0f;
            }
            v->tab[k] = t;
        }
        v->lvl[k] = hz <= lo ? v->lvl0[k] : hz >= 20000.0f ? 0.0f : v->lvl0[k] * (20000.0f - hz) / (20000.0f - lo);
    }
}

static void voice_release(voice_t *v)
{
    uint32_t k;
    if (!v->on || v->rel)
        return;
    v->rel = 1;
    for (k = 0; k < 4u; k++) {
        v->att[k] = 0;
        v->tgt[k] = 0.0f;
        v->kk[k] = v->rk[k];
    }
}

/* where the filter sits for this voice now: from the knobs as they are (so turning CUTOFF sweeps a held note), and
 * the key it plays now (a legato note moved on) */
static void filter_follow(voice_t *v)
{
    const eng_params_t *p = &pt[v->part].p;
    v->fbase = p->cut + fm_log2f(fm_maxf(v->f, 1e-6f) * (SR / 261.6256f)) * p->keytrack;   /* KEY TRACK: the pitch's
                                                                                        * way (a glide's, as it goes) */
    v->famt = p->env * v->fvel;
}

/* the filter's coefficients for where its envelope is now (and the LFO), to step to over the next n samples (0:
 * there at once) */
static void filter_coefs(voice_t *v, uint32_t n)
{
    const part_t *P = &pt[v->part];
    float hz = fm_exp2f(fm_clampf(v->fbase + v->famt * v->fe + P->p.lfo_cut * P->lfo_val, 4.32f, 14.1f));   /* 20 Hz
                                                                                                    * .. 17.6 kHz */
    float g = fm_tanf(FM_PI * hz / SR), k = 2.0f - 1.9f * P->p.res, a1 = 1.0f / (1.0f + g * (g + k));
    float a2 = g * a1, a3 = g * a2;
    if (n) {
        v->fd1 = (a1 - v->fa1) / (float)n;
        v->fd2 = (a2 - v->fa2) / (float)n;
        v->fd3 = (a3 - v->fa3) / (float)n;
    } else {
        v->fa1 = a1, v->fa2 = a2, v->fa3 = a3;
        v->fd1 = v->fd2 = v->fd3 = 0.0f;
    }
}

/* a voice for a new note of the part (multi-part mode): a free one if the part is under its budget (or the idle
 * voices outnumber the others' unused budgets: borrowed); else, under its budget, one taken back from a part over
 * its own; else the part's own oldest (releasing first); else anyone's oldest (releasing first) */
static voice_t *voice_for(uint32_t part)
{
    uint32_t i, act = 0, nfree, owed = 0, oldest, cnt[ENG_NVPART] = {0, 0, 0, 0}, pass;
    voice_t *v = 0;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on) {
            act++;
            cnt[vc[i].part & 3u]++;
        }
    nfree = act < vc_cap ? vc_cap - act : 0u;
    for (i = 0; i < ENG_NVPART; i++)
        if (i != part && cnt[i] < budget[i])
            owed += budget[i] - cnt[i];
    if (cnt[part] < budget[part] ? nfree > 0u : nfree > owed) {   /* a free one, on the side with fewer sounding */
        uint32_t lo = 0, hi = 0, first;
        for (i = 0; i < ENG_NVOICE; i++)
            if (vc[i].on)
                *(i < C2_FIRST ? &lo : &hi) += 1u;
        first = c2_run && hi <= lo ? C2_FIRST : 0u;
        for (i = 0; i < ENG_NVOICE && !v; i++) {
            uint32_t j = (first + i) % ENG_NVOICE;
            if (!vc[j].on)
                v = &vc[j];
        }
        if (v)
            return v;
    }
    for (pass = 0; pass < 6u && !v; pass++) {   /* 0, 1: from a part over its budget (if this one is under its own);
                                                 * 2, 3: the part's own; 4, 5: anyone's. Even passes releasing only */
        if (pass < 2u && cnt[part] >= budget[part])
            continue;
        for (i = 0, oldest = 0xFFFFFFFFu; i < ENG_NVOICE; i++) {
            voice_t *u = &vc[i];
            uint32_t q = u->part & 3u;
            if (!u->on || (!(pass & 1u) && !u->rel) || u->age >= oldest)
                continue;
            if (pass < 2u ? (q == part || cnt[q] <= budget[q]) : pass < 4u ? q != part : 0)
                continue;
            oldest = u->age, v = u;
        }
    }
    return v;
}

/* the gains of a place in the stereo, -1 .. 1, at constant power (1 each in the middle, as the single path's) */
static void pan_gains(float pan, float *gl, float *gr)
{
    float t = (fm_clampf(pan, -1.0f, 1.0f) + 1.0f) * 0.125f;   /* turns: 0 .. a quarter */
    *gl = 1.41421356f * sin_t(t + 0.25f);
    *gr = 1.41421356f * sin_t(t);
}

static void note_on(uint32_t part, int32_t note, uint32_t vel, int32_t gate, float pan, int panned);

void eng_note_on(int32_t note, uint32_t vel, int32_t gate) { note_on(0u, note, vel, gate, 0.0f, 0); }

void eng_note_on_part(uint32_t part, int32_t note, uint32_t vel, int32_t gate, float pan)
{
    if (part < ENG_NVPART)
        note_on(part, note, vel, gate, pan, 1);
}

static void note_on(uint32_t part, int32_t note, uint32_t vel, int32_t gate, float pan, int panned)
{
    const part_t *P = &pt[part];
    const eng_sound_t *s = P->has_s ? &P->s : 0;
    const eng_params_t *prm = &P->p;
    voice_t *v = 0;
    uint32_t i, k, oldest = 0xFFFFFFFFu, car, c, fresh, rph, was_flt;
    float f, velf, amp, bright, kscale, dscale, pos, rk, pgl = 1.0f, pgr = 1.0f;
    if (!s)
        return;
    f = 440.0f * fm_exp2f((float)(note - 69) * (1.0f / 12.0f)) / SR;
    if (s->mono) {                       /* one voice: MONO starts each note afresh (gliding to it), LEGATO goes
                                          * on from the last while it still sounds */
        if (multi) {                     /* the part's newest voice, else one of its budget */
            uint32_t newest = 0;
            for (i = 0; i < ENG_NVOICE; i++)
                if (vc[i].on && vc[i].part == part && !vc[i].shed && vc[i].age >= newest)
                    newest = vc[i].age, v = &vc[i];
            if (!v)
                v = voice_for(part);
            if (!v)
                return;
        } else
            v = &vc[0];
        if (s->mono == 2u && v->on && !v->rel && v->part == part) {   /* legato: the envelopes go on, the pitch glides */
            v->note = note;
            v->gate = gate;
            v->age = ++vc_age;
            v->f_to = f;
            if (s->glide <= 0.0f)
                v->f = f;
            voice_pitch(v);
            return;
        }
    } else if (multi) {
        for (i = 0; i < ENG_NVOICE; i++)   /* the same note again in the part: that voice, so it never stacks */
            if (vc[i].on && vc[i].note == note && vc[i].part == part)
                v = &vc[i];
        if (!v)
            v = voice_for(part);
        if (!v)
            return;
    } else {
        for (i = 0; i < ENG_NVOICE; i++)   /* the same note again: that voice, so it never stacks */
            if (vc[i].on && vc[i].note == note)
                v = &vc[i];
        if (!v && eng_active() < vc_cap) {   /* else a free one (under the cap) on the side with fewer sounding (the
                                              * two cores' work overlaps only so), else the oldest releasing, else
                                              * the oldest */
            uint32_t lo = 0, hi = 0, first;
            for (i = 0; i < ENG_NVOICE; i++)
                if (vc[i].on)
                    *(i < C2_FIRST ? &lo : &hi) += 1u;
            first = c2_run && hi <= lo ? C2_FIRST : 0u;
            for (i = 0; i < ENG_NVOICE && !v; i++) {
                uint32_t j = (first + i) % ENG_NVOICE;
                if (!vc[j].on)
                    v = &vc[j];
            }
        }
        if (!v)
            for (i = 0; i < ENG_NVOICE; i++)
                if (vc[i].on && vc[i].rel && vc[i].age < oldest)
                    oldest = vc[i].age, v = &vc[i];
        if (!v)
            for (i = 0, oldest = 0xFFFFFFFFu; i < ENG_NVOICE; i++)
                if (vc[i].on && vc[i].age < oldest)
                    oldest = vc[i].age, v = &vc[i];
        if (!v)
            v = &vc[0];
    }
    v->part = (uint8_t)part;
    car = CAR[prm->alg & 7u];
    velf = (float)vel / 127.0f;
    amp = 0.5f * (1.0f - prm->velo * (1.0f - velf) * 0.85f) * prm->gain;
    kscale = fm_clampf(fm_exp2f((float)(60 - note) / 48.0f), 0.6f, 1.6f);   /* low notes a little brighter */
    dscale = fm_clampf(fm_exp2f((float)(60 - note) / 36.0f), 0.35f, 2.0f);  /* and longer */
    bright = prm->tone * (1.0f - prm->velo * (1.0f - velf) * 0.7f) * kscale;
    pos = fm_clampf((float)(note - 60) / 36.0f, -0.5f, 0.5f) * 0.6f;         /* low notes left, high right */
    if (panned) {                        /* a part's note: its own place (the part's width and pan on it), at constant
                                          * power; its carriers spread around it */
        const eng_mix_t *mx = &bus[part].mix;
        pan_gains(pan * mx->width + mx->pan, &pgl, &pgr);
        pos = 0.0f;
    }
    rk = fall_coef(prm->rel);
    fresh = !v->on;                      /* a voice re-struck while it sounds runs on from where it is */
    if (fresh) {
        v->nz = (vc_age + 1u) * 2654435761u | 1u;   /* (its own seed: the engine's rnd() untouched) */
        for (k = 0; k < 4u; k++)
            v->env[k] = 0.0f;
        v->fb1 = v->fb2 = 0.0f;
    }
    if (!s->mono || s->glide <= 0.0f || v->f <= 0.0f)
        v->f = f;
    v->f_to = f;
    v->note = note;
    v->gate = gate;
    v->age = ++vc_age;
    for (k = 0, c = 0; k < 4u; k++) {
        const eng_op_t *o = &s->op[k];
        uint32_t is_car = car >> k & 1u, own = !is_car || o->strike;
        float a, d, su, pk;
        v->wv[k] = (uint8_t)(is_car || prm->wave == 0xFFu ? o->wave : prm->wave);   /* 0..12 (8..12: the tables') */
        rph = fresh && is_car && v->wv[k] >= 8u;   /* a carrier's saw, square, pulse or triangle from anywhere in
                                          * its cycle (two detuned saws never start together: not dull, as synced
                                          * ones are); sines and the modulators from 0, so FM's attack is the same */
        if (fresh)
            v->ph[k] = rph ? (float)(rnd() >> 8) * (1.0f / 16777216.0f) : 0.0f;
        v->rat[k] = o->ratio * (is_car ? 1.0f : prm->ratio)
                    * fm_exp2f((o->det + DSIGN[k] * prm->detune * 14.0f) * (1.0f / 1200.0f));

        if (own) {
            a = o->att;
            d = o->dec * dscale;
            su = o->sus;
            pk = is_car ? 1.0f : su + (1.0f - su) * prm->strike;   /* STRIKE: the modulators' burst */
        } else {
            a = prm->att;
            d = prm->dec * dscale;
            su = prm->sus;
            pk = 1.0f;
        }
        v->pk[k] = pk;
        if (rph && a < 0.001f)           /* a wave begun mid-cycle: 1 ms in, never a click */
            a = 0.001f;
        if (!fresh && a < 0.003f)        /* a voice struck again while it sounds (MONO, a note repeated): from
                                          * where its envelope is, 3 ms up, not a jump mid-wave (a click) */
            a = 0.003f;
        v->ai[k] = a < 0.0005f ? 1e9f : pk / (a * SR);
        v->sus[k] = su;
        v->dk[k] = fall_coef(d);
        v->rk[k] = rk;
        v->att[k] = 1;
        v->tgt[k] = su;
        v->kk[k] = v->dk[k];
        if (is_car) {
            float sp = 0.0f, pp;
            if (car != 0x1u && car != 0x0u)   /* two or more carriers: spread across the voice's place */
                sp = (c & 1u ? 0.25f : -0.25f) * (0.4f + prm->detune);
            pp = fm_clampf(pos + sp, -0.9f, 0.9f);
            a = o->lvl * amp * (o->strike ? prm->strike : 1.0f);
            v->lvl0[k] = a;
            v->cl[k] = (0.5f - 0.5f * pp) * pgl;
            v->cr[k] = (0.5f + 0.5f * pp) * pgr;
            v->ic[k] = 1.0f;
            c++;
        } else {
            v->lvl0[k] = o->lvl * bright;
            v->cl[k] = v->cr[k] = v->ic[k] = 0.0f;
        }
    }
    v->alg = (uint8_t)(prm->alg & 7u);
    if (fresh)                           /* a new voice's tables start fresh; one struck again while it sounds
                                          * keeps its own, and the new pitch's fades in from it (voice_pitch), not a
                                          * table swapped mid-wave (a click) */
        for (k = 0; k < 4u; k++) {
            v->tab[k] = 0;
            v->xf[k] = 0.0f;
        }
    v->fbk = prm->fb ? fm_exp2f((float)prm->fb - 9.0f) : 0.0f;   /* 7: a quarter turn from the last two */
    was_flt = v->flt;
    v->flt = prm->filter;
    v->fwet = v->fwet_to = prm->filter ? 1.0f : 0.0f;
    /* the filter: from closed again, the envelope from its start (at its peak
                                          * at once with no attack: a short note's first moment is bright too) */
    v->fvel = 0.4f + 0.6f * velf;        /* harder, brighter */
    filter_follow(v);
    v->fatt = prm->fatt > 0.0005f;
    v->fe = v->fatt ? 0.0f : 1.0f;
    if (fresh || !was_flt)               /* the filter's state: kept for a voice struck again while it sounds
                                          * (zeroed mid-wave, a click: MONO dragged across the keys) */
        v->fl1 = v->fl2 = v->fr1 = v->fr2 = 0.0f;
    if (v->flt)
        filter_coefs(v, 0u);
    v->on = 1;
    v->rel = 0;
    v->shed = 0;
    voice_pitch(v);
}

void eng_note_release(int32_t note)      /* its voices into their release, an arp's gated ones too */
{
    uint32_t i;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && vc[i].note == note)
            voice_release(&vc[i]);
}

void eng_note_off(int32_t note)
{
    uint32_t i;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && vc[i].note == note && vc[i].gate < 0)
            voice_release(&vc[i]);
}

void eng_note_kill(int32_t note)         /* the voices playing note, out in a few ms */
{
    uint32_t i, k;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && vc[i].note == note) {
            voice_release(&vc[i]);
            for (k = 0; k < 4u; k++)
                vc[i].kk[k] = vc[i].rk[k] = 0.995f;
        }
}

void eng_release_all(void)
{
    uint32_t i;
    for (i = 0; i < ENG_NVOICE; i++)
        voice_release(&vc[i]);
}

uint32_t eng_active(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < ENG_NVOICE; i++)
        n += vc[i].on;
    return n;
}

int32_t eng_room(void)
{
    uint32_t i;
    if (eng_active() < vc_cap)
        return 1;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && vc[i].rel)
            return 1;
    return 0;
}

int32_t eng_sounding(int32_t note)
{
    uint32_t i;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && !vc[i].rel && vc[i].note == note)
            return 1;
    return 0;
}

/* the render ran late: one voice out, quickly (the oldest releasing, else the oldest), and one voice fewer for new
 * notes until eng_cap gives it back. Never all at once */
void eng_shed(void)
{
    voice_t *v = 0;
    uint32_t i, k, oldest = 0xFFFFFFFFu, n = 0;
    for (i = 0; i < ENG_NVOICE; i++)     /* the voices sounding, but those already going */
        n += vc[i].on && !vc[i].shed;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && !vc[i].shed && vc[i].rel && vc[i].age < oldest)
            oldest = vc[i].age, v = &vc[i];
    if (!v)                              /* none releasing: the oldest held */
        for (i = 0; i < ENG_NVOICE; i++)
            if (vc[i].on && !vc[i].shed && vc[i].age < oldest)
                oldest = vc[i].age, v = &vc[i];
    if (n > 4u && n - 1u < vc_cap)
        vc_cap = n - 1u;
    if (!v || n <= 4u)                   /* four always sound */
        return;
    shed_note = v->note;
    voice_release(v);
    v->shed = 1;
    for (k = 0; k < 4u; k++)
        v->kk[k] = v->rk[k] = 0.9985f;   /* ~0.1 s */
}

int32_t eng_shed_note(void) { return shed_note; }

uint32_t eng_cap(int up)                 /* one more voice back (up), or just ask: the cap */
{
    if (up && vc_cap < ENG_NVOICE)
        vc_cap++;
    return vc_cap;
}

/* one operator's envelope, a sample: rising, then falling to its target (the sustain, or 0 once released) */
#define ENV_STEP(k)                                          \
    do {                                                     \
        if (at##k) {                                         \
            if ((e##k += ai##k) >= pk##k) {                  \
                e##k = pk##k;                                \
                at##k = 0;                                   \
            }                                                \
        } else                                               \
            e##k = tg##k + (e##k - tg##k) * kk##k;           \
    } while (0)

/* a voice over samples [a, b), one version for each algorithm (alg a constant: what does not modulate or sound is
 * not computed), with every operator a plain sine (sine 1: no wave to choose) or each its own wave */
#define AI __attribute__((always_inline)) static inline
#define XF_STEP (1.0f / 256.0f)                  /* a table change's fade, a sample */
#define FW_STEP (1.0f / 64.0f)                   /* the filter's on or off, a sample */
AI void voice_loop(voice_t *v, float *l, float *r, uint32_t a, uint32_t b, const uint32_t alg, const int sine,
                   const int steady_saws)   /* steady_saws 1: operators 1 and 2 saws, 3 and 4 sines, no table fading;
                                             * 2: all four saws (ALGO 8: the pads' supersaw), no fading */
{
    const float *pwd = pt[v->part].pw_d, *pws = pt[v->part].pw_s;
    float e0 = v->env[0], e1 = v->env[1], e2 = v->env[2], e3 = v->env[3];
    float ai0 = v->ai[0], ai1 = v->ai[1], ai2 = v->ai[2], ai3 = v->ai[3];
    float pk0 = v->pk[0], pk1 = v->pk[1], pk2 = v->pk[2], pk3 = v->pk[3];
    float tg0 = v->tgt[0], tg1 = v->tgt[1], tg2 = v->tgt[2], tg3 = v->tgt[3];
    float kk0 = v->kk[0], kk1 = v->kk[1], kk2 = v->kk[2], kk3 = v->kk[3];
    uint32_t at0 = v->att[0], at1 = v->att[1], at2 = v->att[2], at3 = v->att[3];
    float p0 = v->ph[0], p1 = v->ph[1], p2 = v->ph[2], p3 = v->ph[3];
    float n0 = v->inc[0], n1 = v->inc[1], n2 = v->inc[2], n3 = v->inc[3];
    float lv0 = v->lvl[0], lv1 = v->lvl[1], lv2 = v->lvl[2], lv3 = v->lvl[3];
    float cl0 = v->cl[0], cl1 = v->cl[1], cl2 = v->cl[2], cl3 = v->cl[3];
    float cr0 = v->cr[0], cr1 = v->cr[1], cr2 = v->cr[2], cr3 = v->cr[3];
    float fb1 = v->fb1, fb2 = v->fb2, fbk = v->fbk;
    uint32_t w0 = v->wv[0], w1 = v->wv[1], w2 = v->wv[2], w3 = v->wv[3], i, rel = v->rel;
    const int16_t *t0 = v->tab[0], *t1 = v->tab[1], *t2 = v->tab[2], *t3 = v->tab[3];
    const int16_t *u0 = v->tab_was[0], *u1 = v->tab_was[1], *u2 = v->tab_was[2], *u3 = v->tab_was[3];
    float xf0 = v->xf[0], xf1 = v->xf[1], xf2 = v->xf[2], xf3 = v->xf[3];
    if (steady_saws) {                   /* the waves known here: no wave chosen, no fade, a sample */
        w0 = w1 = 8u;
        w2 = w3 = steady_saws == 2 ? 8u : 0u;
        xf0 = xf1 = xf2 = xf3 = 0.0f;
    }
    float fa1 = v->fa1, fa2 = v->fa2, fa3 = v->fa3, fd1 = v->fd1, fd2 = v->fd2, fd3 = v->fd3;
    float fl1 = v->fl1, fl2 = v->fl2, fr1 = v->fr1, fr2 = v->fr2, fwet = v->fwet, fwet_to = v->fwet_to;
    uint32_t flt = v->flt;
    int32_t gate = v->gate;
    uint32_t nz = v->nz;
#define NZ() (nz ^= nz << 13, nz ^= nz >> 17, nz ^= nz << 5, (float)(int32_t)nz * (1.0f / 2147483648.0f))   /* -1..1 */
#define TW(x, w, t, u, xf) ((xf) > 0.0f ? tab_wave((x), (w), (t), pwd, pws) + (tab_wave((x), (w), (u), pwd, pws) \
                                - tab_wave((x), (w), (t), pwd, pws)) * (xf) : tab_wave((x), (w), (t), pwd, pws))   /* (fading
                                                                                                   * from u) */
#define W(x, w, t, u, xf) (sine || !(w) ? sin_t(x) : (w) >= 8u ? ((w) == 13u ? NZ() : TW(x, w, t, u, xf)) \
                                                                   : wave((x), (w)))   /* a plain sine, a table wave,
                                                                         * W14 NOISE (no phase: white), a TX81Z wave */
#define MODS(k, j) (MOD[alg][k] >> (j) & 1u)
#define IS_CAR(k) (CAR[alg] >> (k) & 1u)
    for (i = a; i < b; i++) {
        float o0, o1 = 0.0f, o2, o3, raw, m;
        ENV_STEP(3);
        ENV_STEP(2);
        ENV_STEP(1);
        ENV_STEP(0);
        raw = e3 * W(p3 + fbk * (fb1 + fb2), w3, t3, u3, xf3);
        fb2 = fb1;
        fb1 = raw;
        o3 = raw * lv3;
        m = MODS(2, 3) ? o3 : 0.0f;
        o2 = e2 * lv2 * W(p2 + m, w2, t2, u2, xf2);
        m = (MODS(1, 2) ? o2 : 0.0f) + (MODS(1, 3) ? o3 : 0.0f);
        o1 = e1 * lv1 * W(p1 + m, w1, t1, u1, xf1);
        m = (MODS(0, 1) ? o1 : 0.0f) + (MODS(0, 2) ? o2 : 0.0f) + (MODS(0, 3) ? o3 : 0.0f);
        o0 = e0 * lv0 * W(p0 + m, w0, t0, u0, xf0);
        if (!sine && !steady_saws) {     /* the table fades, ~6 ms */
            xf0 = xf0 > 0.0f ? xf0 - XF_STEP : 0.0f;
            xf1 = xf1 > 0.0f ? xf1 - XF_STEP : 0.0f;
            xf2 = xf2 > 0.0f ? xf2 - XF_STEP : 0.0f;
            xf3 = xf3 > 0.0f ? xf3 - XF_STEP : 0.0f;
        }
        {
            float vl = cl0 * o0 + (IS_CAR(1) ? cl1 * o1 : 0.0f) + (IS_CAR(2) ? cl2 * o2 : 0.0f) + (IS_CAR(3) ? cl3 * o3 : 0.0f);
            float vr = cr0 * o0 + (IS_CAR(1) ? cr1 * o1 : 0.0f) + (IS_CAR(2) ? cr2 * o2 : 0.0f) + (IS_CAR(3) ? cr3 * o3 : 0.0f);
            if (flt) {                   /* the low-pass, left and right */
                float x3 = vl - fl2, x1 = fa1 * fl1 + fa2 * x3, x2 = fl2 + fa2 * fl1 + fa3 * x3;
                fl1 = 2.0f * x1 - fl1;
                fl2 = 2.0f * x2 - fl2;
                x3 = vr - fr2;
                if (fwet != fwet_to) {   /* switching on or off: dry and filtered blended, ~1.5 ms */
                    float y = x2;
                    x1 = fa1 * fr1 + fa2 * x3, x2 = fr2 + fa2 * fr1 + fa3 * x3;
                    fr1 = 2.0f * x1 - fr1;
                    fr2 = 2.0f * x2 - fr2;
                    vl += (y - vl) * fwet;
                    vr += (x2 - vr) * fwet;
                    fwet = fwet_to > fwet ? fm_minf(fwet + FW_STEP, fwet_to) : fm_maxf(fwet - FW_STEP, fwet_to);
                    if (fwet == 0.0f && fwet_to == 0.0f)   /* faded out: dry from the next sample, not filtered */
                        flt = 0;
                } else {
                    vl = x2;
                    x1 = fa1 * fr1 + fa2 * x3, x2 = fr2 + fa2 * fr1 + fa3 * x3;
                    fr1 = 2.0f * x1 - fr1;
                    fr2 = 2.0f * x2 - fr2;
                    vr = x2;
                }
                fa1 += fd1;
                fa2 += fd2;
                fa3 += fd3;
            }
            l[i] += vl;
            r[i] += vr;
        }
        p0 += n0;
        p1 += n1;
        p2 += n2;
        p3 += n3;
        if (p0 >= 1.0f) p0 -= (float)(int32_t)p0;
        if (p1 >= 1.0f) p1 -= (float)(int32_t)p1;
        if (p2 >= 1.0f) p2 -= (float)(int32_t)p2;
        if (p3 >= 1.0f) p3 -= (float)(int32_t)p3;
        if (gate > 0 && --gate == 0 && !rel) {   /* the arp's gate closed: the release, in place */
            rel = 1;
            at0 = at1 = at2 = at3 = 0;
            tg0 = tg1 = tg2 = tg3 = 0.0f;
            kk0 = v->rk[0];
            kk1 = v->rk[1];
            kk2 = v->rk[2];
            kk3 = v->rk[3];
        }
        if (rel && !(i & 15u)                    /* -60 dB: done (looked at every 16 samples) */
            && e0 + (IS_CAR(1) ? e1 : 0.0f) + (IS_CAR(2) ? e2 : 0.0f) + (IS_CAR(3) ? e3 : 0.0f) < 0.001f) {
            v->on = 0;
            v->note = -1;
            break;
        }
    }
#undef W
#undef MODS
#undef IS_CAR
    v->env[0] = e0, v->env[1] = e1, v->env[2] = e2, v->env[3] = e3;
    v->tgt[0] = tg0, v->tgt[1] = tg1, v->tgt[2] = tg2, v->tgt[3] = tg3;
    v->kk[0] = kk0, v->kk[1] = kk1, v->kk[2] = kk2, v->kk[3] = kk3;
    v->att[0] = (uint8_t)at0, v->att[1] = (uint8_t)at1, v->att[2] = (uint8_t)at2, v->att[3] = (uint8_t)at3;
    v->ph[0] = p0, v->ph[1] = p1, v->ph[2] = p2, v->ph[3] = p3;
    v->nz = nz;
    v->fb1 = fb1, v->fb2 = fb2;
    v->xf[0] = xf0, v->xf[1] = xf1, v->xf[2] = xf2, v->xf[3] = xf3;
    v->fa1 = fa1, v->fa2 = fa2, v->fa3 = fa3;
    v->fl1 = fl1, v->fl2 = fl2, v->fr1 = fr1, v->fr2 = fr2;
    v->fwet = fwet;
    if (!flt || (fwet == 0.0f && fwet_to == 0.0f))   /* faded out: the filter stops (no cost) */
        v->flt = 0;
    v->gate = gate;
    v->rel = (uint8_t)rel;
}

#define VL(alg) \
    case alg * 2u: voice_loop(v, l, r, a, b, alg, 0, 0); break; \
    case alg * 2u + 1u: voice_loop(v, l, r, a, b, alg, 1, 0); break;
static void voice_run(voice_t *v, float *l, float *r, uint32_t a, uint32_t b)
{
    /* ALGO 7 with two saws and two sines (POLY SYNTH, 80S BRASS): its own loop (Codex's). A segment that
     * starts while a saw's table fades takes the general one */
    if (v->alg == 6u && v->wv[0] == 8u && v->wv[1] == 8u && !(v->wv[2] | v->wv[3]) && v->xf[0] == 0.0f
        && v->xf[1] == 0.0f) {
        voice_loop(v, l, r, a, b, 6u, 0, 1);
        return;
    }
    if (v->alg == 7u && v->wv[0] == 8u && v->wv[1] == 8u && v->wv[2] == 8u && v->wv[3] == 8u && v->xf[0] == 0.0f
        && v->xf[1] == 0.0f && v->xf[2] == 0.0f && v->xf[3] == 0.0f) {   /* ALGO 8, four saws: the pads' own loop */
        voice_loop(v, l, r, a, b, 7u, 0, 2);
        return;
    }
    switch ((uint32_t)v->alg * 2u + !(v->wv[0] | v->wv[1] | v->wv[2] | v->wv[3])) {
    VL(0u) VL(1u) VL(2u) VL(3u) VL(4u) VL(5u) VL(6u) VL(7u)
    default: break;
    }
}
#undef VL

/* ------------------------------------------------------------------- drums --- */
/* the drum synth (Murmuration 3): a few voices of its own, each a body (a sine whose pitch falls from fs to f0) and
 * a noise (a state-variable filter's band-pass and high-pass, an attack, a fall), soft-saturated for warmth. Voiced
 * soft: hats band-limited well under the top, kicks round. A drum's numbers: */
typedef struct {
    float f0, fs, fdrop, odec, olvl;     /* body: Hz, start Hz, the fall's time constant (s), length to -60 dB (s),
                                          * level */
    float ncut, nk, nbp, nhp, ndec, natt, nlvl;   /* noise: Hz, damping (2 / Q), band-pass and high-pass shares,
                                                   * length, attack (s), level */
    float lvl, rev;                      /* the drum's level; its own extra reverb send (BOOM) */
} drum_def_t;
static const drum_def_t DRUM[ENG_NDRUM] = {
    /* KICK: a round sine falling from 150 to 48 Hz, a soft click on top */
    {48.0f, 150.0f, 0.035f, 0.55f, 1.0f, 2600.0f, 1.4f, 1.0f, 0.0f, 0.012f, 0.0f, 0.22f, 1.0f, 0.0f},
    /* SNARE: a short body and a warm noise (band-pass ~2.1 kHz and a little high-pass) */
    {185.0f, 260.0f, 0.02f, 0.14f, 0.65f, 2100.0f, 1.0f, 0.85f, 0.2f, 0.22f, 0.001f, 0.75f, 0.55f, 0.0f},
    /* RIM: a knock */
    {780.0f, 800.0f, 0.01f, 0.045f, 0.45f, 1900.0f, 0.6f, 1.0f, 0.0f, 0.03f, 0.0f, 0.35f, 0.45f, 0.0f},
    /* HATC, HATO: noise, band-pass around 6 kHz (little of the top octave's fizz), short and long */
    {0, 0, 0, 0, 0, 6200.0f, 1.3f, 1.0f, 0.18f, 0.05f, 0.0f, 0.8f, 0.32f, 0.0f},
    {0, 0, 0, 0, 0, 6000.0f, 1.3f, 1.0f, 0.18f, 0.5f, 0.0f, 0.8f, 0.26f, 0.0f},
    /* SHAKER: a soft swish, rising over 15 ms */
    {0, 0, 0, 0, 0, 4800.0f, 1.0f, 1.0f, 0.08f, 0.1f, 0.015f, 0.75f, 0.3f, 0.0f},
    /* TOM, TOMHI: round, a little pitch drop, a breath of noise */
    {92.0f, 135.0f, 0.09f, 0.7f, 0.9f, 900.0f, 1.5f, 1.0f, 0.0f, 0.05f, 0.0f, 0.12f, 0.75f, 0.0f},
    {138.0f, 200.0f, 0.07f, 0.55f, 0.9f, 1300.0f, 1.5f, 1.0f, 0.0f, 0.05f, 0.0f, 0.12f, 0.65f, 0.0f},
    /* BRUSH: a wide, slow swish */
    {0, 0, 0, 0, 0, 3000.0f, 1.8f, 1.0f, 0.06f, 0.22f, 0.035f, 0.7f, 0.32f, 0.0f},
    /* CLAP: three quick bursts of band-passed noise, then a tail */
    {0, 0, 0, 0, 0, 1350.0f, 0.9f, 1.0f, 0.1f, 0.17f, 0.0f, 0.8f, 0.45f, 0.0f},
    /* BOOM: a deep impact, 120 Hz falling to 40, long, a low noise wash, into the reverb */
    {40.0f, 120.0f, 0.35f, 4.5f, 1.0f, 260.0f, 1.6f, 1.0f, 0.0f, 2.2f, 0.06f, 0.4f, 1.0f, 0.7f},
};
#define NDV 8u
typedef struct {
    uint8_t on, id;
    float ph, f, fend, fk, oa, ok;       /* the body: phase (turns), pitch (turns a sample) falling to fend, level */
    float na, nk, nat, nai, npk;         /* the noise: level and its fall; attack 0..1 and its step; its peak */
    float a1, a2, a3, k, s1, s2, bp, hp; /* its filter (Simper's) and state; the band-pass and high-pass shares */
    float gl, gr, xr, drive, dg;         /* pan, extra reverb, saturation (and its gain back) */
    uint32_t nz, cnt;
} dvoice_t;
static dvoice_t dv[NDV];
static eng_drumkit_t kit = {0.0f, 1.0f, 0.5f, 0.3f, {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, 0.5f};
static uint32_t dv_seed = 0x9E3779B9u;

void eng_drum_kit(const eng_drumkit_t *k)
{
    if (k)
        kit = *k;
}

void eng_drum(uint32_t id, uint32_t vel, float pan)
{
    const drum_def_t *D;
    dvoice_t *v = 0;
    uint32_t i;
    float velf, amp, tune, dec, cut, g, quiet = 1e9f;
    if (id >= ENG_NDRUM || !vel)
        return;
    D = &DRUM[id];
    for (i = 0; i < NDV; i++) {          /* the same drum, or the open hat under a closed one: choked, ~15 ms */
        dvoice_t *u = &dv[i];
        if (u->on && (u->id == id || (id == ENG_DRUM_HATC && u->id == ENG_DRUM_HATO))) {
            u->ok = fm_minf(u->ok, fall_coef(0.015f));
            u->nk = fm_minf(u->nk, fall_coef(0.015f));
            u->nat = 1.0f;
        }
    }
    for (i = 0; i < NDV && !v; i++)
        if (!dv[i].on)
            v = &dv[i];
    for (i = 0; i < NDV && !v; i++)      /* none free: the quietest */
        if (dv[i].oa + dv[i].na < quiet)
            quiet = dv[i].oa + dv[i].na;
    for (i = 0; i < NDV && !v; i++)
        if (dv[i].oa + dv[i].na <= quiet)
            v = &dv[i];
    velf = (float)(vel > 127u ? 127u : vel) / 127.0f;
    amp = D->lvl * fm_clampf(kit.lvl[id], 0.0f, 2.0f) * (0.1f + 0.9f * velf * velf);
    tune = fm_exp2f(fm_clampf(kit.tune, -12.0f, 12.0f) * (1.0f / 12.0f));
    dec = fm_clampf(kit.decay, 0.25f, 4.0f);
    v->on = 1;
    v->id = (uint8_t)id;
    v->ph = 0.0f;                        /* the body from a zero crossing: no click */
    v->f = D->fs * tune / SR;
    v->fend = D->f0 * tune / SR;
    v->fk = D->fdrop > 0.0f ? fm_exp2f(-1.442695f / (D->fdrop * dec * SR)) : 0.0f;
    v->oa = D->olvl * amp;
    v->ok = D->odec > 0.0f ? fall_coef(D->odec * dec) : 0.0f;
    v->npk = D->nlvl * amp * (0.6f + 0.8f * fm_clampf(kit.tone, 0.0f, 1.0f));
    v->na = v->npk;
    v->nk = fall_coef(D->ndec * dec);
    v->nat = D->natt > 0.0f ? 0.0f : 1.0f;
    v->nai = D->natt > 0.0f ? 1.0f / (D->natt * SR) : 0.0f;
    cut = fm_clampf(D->ncut * fm_exp2f((kit.tone - 0.5f) * 1.2f + (velf - 0.8f) * 0.6f) * fm_sqrtf(tune), 40.0f, 12000.0f);
    g = fm_tanf(FM_PI * cut / SR);
    v->k = D->nk;
    v->a1 = 1.0f / (1.0f + g * (g + D->nk));
    v->a2 = g * v->a1;
    v->a3 = g * v->a2;
    v->s1 = v->s2 = 0.0f;
    v->bp = D->nbp;
    v->hp = D->nhp;
    pan_gains(pan * bus[ENG_PART_DRUMS].mix.width + bus[ENG_PART_DRUMS].mix.pan, &v->gl, &v->gr);
    v->xr = D->rev;
    v->drive = (id == ENG_DRUM_KICK || id == ENG_DRUM_TOM || id == ENG_DRUM_TOMHI || id == ENG_DRUM_BOOM)
               ? fm_clampf(kit.drive, 0.0f, 1.0f) : 0.0f;
    v->dg = 1.0f / (1.0f + v->drive);
    v->nz = (dv_seed += 0x6D2B79F5u) | 1u;
    v->cnt = 0;
}

/* the drums over [a, b), added into l, r (the drum bus) and rv (the reverb's send: BOOM's own) */
static uint32_t drums_run(float *l, float *r, float *rv, uint32_t a, uint32_t b)
{
    uint32_t j, i, any = 0;
    for (j = 0; j < NDV; j++) {
        dvoice_t *v = &dv[j];
        float ph = v->ph, f = v->f, fend = v->fend, fk = v->fk, oa = v->oa, ok = v->ok;
        float na = v->na, nk = v->nk, nat = v->nat, nai = v->nai, a1 = v->a1, a2 = v->a2, a3 = v->a3, k = v->k;
        float s1 = v->s1, s2 = v->s2, bp = v->bp, hp = v->hp, gl = v->gl, gr = v->gr, xr = v->xr;
        float drive = v->drive, din = 1.0f + 2.0f * v->drive, dg = v->dg;
        uint32_t nz = v->nz, cnt = v->cnt, clap = v->id == ENG_DRUM_CLAP;
        if (!v->on)
            continue;
        any = 1;
        for (i = a; i < b; i++) {
            float o = 0.0f;
            if (oa > 1e-5f) {
                o = oa * sin_t(ph);
                ph += f;
                if (ph >= 1.0f)
                    ph -= 1.0f;
                f = fend + (f - fend) * fk;
                oa *= ok;
            }
            if (na > 1e-5f) {
                float x, v1, v2, v3, e;
                nz ^= nz << 13, nz ^= nz >> 17, nz ^= nz << 5;
                x = (float)(int32_t)nz * (1.0f / 2147483648.0f);
                v3 = x - s2;
                v1 = a1 * s1 + a2 * v3;
                v2 = s2 + a2 * s1 + a3 * v3;
                s1 = 2.0f * v1 - s1;
                s2 = 2.0f * v2 - s2;
                e = na;
                if (nat < 1.0f) {
                    e *= nat;
                    nat += nai;
                }
                o += (v1 * bp + (x - k * v1 - v2) * hp) * e;
                na *= nk;
            }
            if (clap && cnt < 1400u && (++cnt == 441u || cnt == 882u || cnt == 1323u))   /* the clap's bursts */
                na = v->npk;
            if (drive > 0.0f) {          /* warmth: a soft cubic */
                float y = fm_clampf(o * din, -1.5f, 1.5f);
                o = (y - 0.148148f * y * y * y) * dg;
            }
            l[i] += o * gl;
            r[i] += o * gr;
            if (xr > 0.0f)
                rv[i] += o * xr;
            if (!(i & 15u) && oa < 1e-5f && na < 1e-5f && nat >= 1.0f && !(clap && cnt < 1400u)) {
                v->on = 0;
                break;
            }
        }
        v->ph = ph, v->f = f, v->oa = fm_flush(oa), v->na = fm_flush(na), v->nat = nat;
        v->s1 = fm_flush(s1), v->s2 = fm_flush(s2), v->nz = nz, v->cnt = cnt;
    }
    return any;
}

/* the tension riser: two noises (left, right) through band-passes that climb with the tension, under everything */
static float rs_s[4], rs_lvl, rs_cut;
static uint32_t rs_nz1 = 0x1234567u, rs_nz2 = 0x7654321u;
static void riser_run(float *l, float *r, float *rv, uint32_t a, uint32_t b)
{
    float lvl = fm_clampf(kit.riser, 0.0f, 1.0f) * tension_now * tension_now * (1.0f - flare_now) * 0.16f;
    float cut = 250.0f * fm_exp2f(4.8f * tension_now), g, a1, a2, a3, dl;
    uint32_t i;
    if (lvl < 1e-4f && rs_lvl < 1e-4f) {
        rs_lvl = 0.0f;
        return;
    }
    g = fm_tanf(FM_PI * fm_minf(cut, 9000.0f) / SR);
    a1 = 1.0f / (1.0f + g * (g + 0.5f));
    a2 = g * a1;
    a3 = g * a2;
    dl = (lvl - rs_lvl) / (float)(b > a ? b - a : 1u);
    for (i = a; i < b; i++) {
        float x, y, v1, v2, v3;
        rs_nz1 ^= rs_nz1 << 13, rs_nz1 ^= rs_nz1 >> 17, rs_nz1 ^= rs_nz1 << 5;
        rs_nz2 ^= rs_nz2 << 13, rs_nz2 ^= rs_nz2 >> 17, rs_nz2 ^= rs_nz2 << 5;
        x = (float)(int32_t)rs_nz1 * (1.0f / 2147483648.0f);
        v3 = x - rs_s[1], v1 = a1 * rs_s[0] + a2 * v3, v2 = rs_s[1] + a2 * rs_s[0] + a3 * v3;
        rs_s[0] = 2.0f * v1 - rs_s[0], rs_s[1] = 2.0f * v2 - rs_s[1];
        y = (float)(int32_t)rs_nz2 * (1.0f / 2147483648.0f);
        v3 = y - rs_s[3];
        x = v1;
        v1 = a1 * rs_s[2] + a2 * v3, v2 = rs_s[3] + a2 * rs_s[2] + a3 * v3;
        rs_s[2] = 2.0f * v1 - rs_s[2], rs_s[3] = 2.0f * v2 - rs_s[3];
        l[i] += x * rs_lvl;
        r[i] += v1 * rs_lvl;
        rv[i] += (x + v1) * rs_lvl;
        rs_lvl += dl;
    }
    rs_lvl = lvl;
    rs_cut = cut;
    for (i = 0; i < 4u; i++)
        rs_s[i] = fm_flush(rs_s[i]);
}

/* ------------------------------------------------------------------- buses --- */
/* multi-part mode, a core's share of the voices a chunk of CH samples at a time: each part's voices into a small
 * scratch pair, then that pair into the dry mix and the three mono sends at the part's gains. The first core mixes
 * into the dry mix it was given and snd_*; the second into its own (c2_l, c2_r, c2s_*), added in after. Small
 * buffers: the pool is short (the whole lot ~7 KB) */
#define CH 64u
static PLAT_POOL float sc1[2][CH], sc2[2][CH];
static PLAT_POOL float snd_ch[ENG_BLOCK], snd_dl[ENG_BLOCK], snd_rv[ENG_BLOCK];
static PLAT_POOL float c2s_ch[ENG_BLOCK], c2s_dl[ENG_BLOCK], c2s_rv[ENG_BLOCK];
static float c2_acc[ENG_NPART];          /* the second core's share of the meters */
static const float SWELL[ENG_NPART] = {0.6f, 0.3f, 0.12f, 0.2f, 0.0f};   /* a FLARE's swell of each part (x level) */

/* the buses' gains for this block: from where they were to the mix, the tremolo and the macros now, a step a sample */
static void bus_begin(void)
{
    uint32_t p, k;
    float inv = 1.0f / (float)blk_n;
    for (p = 0; p < ENG_NPART; p++) {
        bus_t *B = &bus[p];
        float lv = fm_clampf(B->mix.level, 0.0f, 2.0f) * (1.0f + SWELL[p] * flare_now);
        float tl = p < ENG_NVPART ? pt[p].trem_l_to : 1.0f, tr = p < ENG_NVPART ? pt[p].trem_r_to : 1.0f;
        B->to[0] = lv * tl;
        B->to[1] = lv * tr;
        B->to[2] = lv * fm_clampf(B->mix.chorus, 0.0f, 1.0f);
        B->to[3] = lv * fm_clampf(B->mix.delay, 0.0f, 1.0f) * (1.0f + 0.4f * flare_now);
        B->to[4] = lv * fm_clampf(B->mix.reverb, 0.0f, 1.0f) * (1.0f + 0.3f * tension_now + 1.2f * flare_now);
        for (k = 0; k < 5u; k++)
            B->d[k] = (B->to[k] - B->g[k]) * inv;
    }
    blk_new = 0;
}

/* a part's scratch pair (n samples, from the block's sample pos) into the dry mix l, r and the sends (all from pos) */
static void bus_mix(uint32_t p, const float *xl, const float *xr, uint32_t n, uint32_t pos, float *l, float *r,
                    float *sch, float *sdl, float *srv, float *acc_out)
{
    const bus_t *B = &bus[p];
    float fa = (float)pos, gl = B->g[0] + B->d[0] * fa, gr = B->g[1] + B->d[1] * fa, gc = B->g[2] + B->d[2] * fa;
    float gd = B->g[3] + B->d[3] * fa, gv = B->g[4] + B->d[4] * fa, acc = 0.0f;
    float dl = B->d[0], dr = B->d[1], dc = B->d[2], dd = B->d[3], dv_ = B->d[4];
    uint32_t i;
    for (i = 0; i < n; i++) {
        float x = xl[i], y = xr[i], m = x + y;
        l[i] += x * gl;
        r[i] += y * gr;
        sch[i] += m * gc;
        sdl[i] += m * gd;
        srv[i] += m * gv;
        acc += m * m;
        gl += dl, gr += dr, gc += dc, gd += dd, gv += dv_;
    }
    *acc_out += acc * B->to[0] * B->to[1];
}

/* a core's voices [first, last) over [a, b), part by part a chunk at a time, mixed into l, r and the sends; the
 * drums too (the first core). 1: something was mixed */
static int side_run(uint32_t first, uint32_t last, float (*sc)[CH], float *l, float *r, float *sch, float *sdl,
                    float *srv, float *acc, uint32_t a, uint32_t b, int drums)
{
    uint32_t c, e, k, p, i, mask, any = 0;
    for (c = a; c < b; c = e) {
        e = b - c > CH ? c + CH : b;
        for (k = first, mask = 0; k < last; k++)
            if (vc[k].on)
                mask |= 1u << (vc[k].part & 3u);
        for (p = 0; p < ENG_NVPART; p++) {
            if (!(mask >> p & 1u))
                continue;
            for (i = 0; i < e - c; i++)
                sc[0][i] = sc[1][i] = 0.0f;
            for (k = first; k < last; k++)
                if (vc[k].on && (vc[k].part & 3u) == p)
                    voice_run(&vc[k], sc[0], sc[1], 0, e - c);
            bus_mix(p, sc[0], sc[1], e - c, c, l + c, r + c, sch + c, sdl + c, srv + c, &acc[p]);
            any = 1;
        }
        if (drums) {
            for (k = 0; k < NDV && !dv[k].on; k++)
                ;
            if (k < NDV) {
                for (i = 0; i < e - c; i++)
                    sc[0][i] = sc[1][i] = 0.0f;
                drums_run(sc[0], sc[1], srv + c, 0, e - c);
                bus_mix(ENG_PART_DRUMS, sc[0], sc[1], e - c, c, l + c, r + c, sch + c, sdl + c, srv + c,
                        &acc[ENG_PART_DRUMS]);
            }
        }
    }
    return (int)any;
}

static float c2_l[ENG_BLOCK], c2_r[ENG_BLOCK];
static uint32_t c2_a, c2_b;
static volatile uint32_t c2_any;

static void c2_job(uint32_t arg)
{
    uint32_t i, k;
    for (i = c2_a; i < c2_b; i++)
        c2_l[i] = c2_r[i] = 0.0f;
    if (arg) {                           /* multi-part mode: its share mixed into its own dry and sends */
        float acc[ENG_NPART] = {0, 0, 0, 0, 0};
        for (i = c2_a; i < c2_b; i++)
            c2s_ch[i] = c2s_dl[i] = c2s_rv[i] = 0.0f;
        c2_any = (uint32_t)side_run(C2_FIRST, ENG_NVOICE, sc2, c2_l, c2_r, c2s_ch, c2s_dl, c2s_rv, acc, c2_a, c2_b, 0);
        for (k = 0; k < ENG_NPART; k++)
            c2_acc[k] += acc[k];
        return;
    }
    for (k = C2_FIRST; k < ENG_NVOICE; k++)
        if (vc[k].on)
            voice_run(&vc[k], c2_l, c2_r, c2_a, c2_b);
}

void eng_cpu2(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void))
{
    c2_run = run;
    c2_wait = wait;
}

static uint8_t eng_clearing;             /* the buffers being cleared after a reset (eng_out): the voices wait,
                                          * so a note played meanwhile keeps its attack */

/* multi-part mode: the second core its share of the voices, this one the rest, the drums and the riser; then the
 * second core's mix added in */
static void voices_multi(float *l, float *r, uint32_t a, uint32_t b)
{
    uint32_t k, i, split = 0;
    float acc[ENG_NPART] = {0, 0, 0, 0, 0};
    if (blk_new)
        bus_begin();
    for (k = C2_FIRST; k < ENG_NVOICE && !split; k++)
        split = vc[k].on;
    if (split && c2_run) {
        c2_a = a;
        c2_b = b;
        c2_any = 0;
        split = (uint32_t)c2_run(c2_job, 1u);
    } else
        split = 0;
    side_run(0, split ? C2_FIRST : ENG_NVOICE, sc1, l, r, snd_ch, snd_dl, snd_rv, acc, a, b, 1);
    riser_run(l, r, snd_rv, a, b);
    for (k = 0; k < ENG_NPART; k++)
        bus[k].acc += acc[k];
    if (!split)
        return;
    if (c2_wait() != 0) {                /* given up mid-job: its voices end here (as eng_voices) */
        for (k = C2_FIRST; k < ENG_NVOICE; k++) {
            vc[k].on = 0;
            vc[k].note = -1;
        }
        return;
    }
    if (c2_any)
        for (i = a; i < b; i++) {
            l[i] += c2_l[i];
            r[i] += c2_r[i];
            snd_ch[i] += c2s_ch[i];
            snd_dl[i] += c2s_dl[i];
            snd_rv[i] += c2s_rv[i];
        }
}

void eng_voices(float *l, float *r, uint32_t a, uint32_t b)
{
    uint32_t i, k, split = 0;
    if (a >= b || eng_clearing)
        return;
    if (multi) {
        voices_multi(l, r, a, b);
        return;
    }
    for (k = C2_FIRST; k < ENG_NVOICE && !split; k++)
        split = vc[k].on;
    if (split && c2_run) {
        c2_a = a;
        c2_b = b;
        split = (uint32_t)c2_run(c2_job, 0);
    } else
        split = 0;
    for (k = 0; k < (split ? C2_FIRST : ENG_NVOICE); k++)
        if (vc[k].on)
            voice_run(&vc[k], l, r, a, b);
    if (!split)
        return;
    if (c2_wait() != 0) {                /* it was given up mid-job (and stopped): its voices' state may be half
                                          * written, so they end here, never run twice or resumed. One core from now */
        for (k = C2_FIRST; k < ENG_NVOICE; k++) {
            vc[k].on = 0;
            vc[k].note = -1;
        }
        return;
    }
    for (i = a; i < b; i++) {
        l[i] += c2_l[i];
        r[i] += c2_r[i];
    }
}

/* ------------------------------------------------------------------ the LFO --- */
static const float TCUT[ENG_NVPART] = {1.0f, 1.2f, 0.3f, 0.8f};   /* octaves TENSION opens each part's filter */
static const float FCUT[ENG_NVPART] = {1.6f, 1.2f, 0.4f, 0.9f};   /* and a FLARE */

/* a part's sound and knobs for a block of n: its LFO a block on, its PWM and tremolo, and its voices' glide, drift,
 * filter envelope and coefficients (eng_set's, a part's) */
static void part_update(uint32_t part, const eng_sound_t *s, const eng_params_t *src, uint32_t n)
{
    part_t *P = &pt[part];
    eng_params_t *p = &P->p;
    float d = src->lfo_hz * (float)n / SR, x, glide_k;
    uint32_t i, k, wrapped;
    float fdec_k = fm_exp2f(-9.965784f * (float)n / (fm_maxf(src->fdec, 0.001f) * SR));   /* the filter's decay and */
    float frel_k = fm_exp2f(-9.965784f * (float)n / (fm_maxf(src->frel, 0.001f) * SR));   /* release, a block */
    if (s) {
        P->s = *s;
        P->has_s = 1;
    } else
        P->has_s = 0;
    *p = *src;
    if (multi && p->filter)              /* the macros open the filters */
        p->cut += tension_now * TCUT[part] + flare_now * FCUT[part];
    P->lfo_ph += d;
    wrapped = P->lfo_ph >= 1.0f;
    if (wrapped)
        P->lfo_ph -= fm_floorf(P->lfo_ph);
    P->drift_k = 1.0f - fm_exp2f(-9.0f * d);   /* the drift's smoothing: a cycle's worth */
    if (wrapped) {
        P->lfo_sh = rnd_f();
        P->lfo_dg_to = rnd_f();
    }
    P->lfo_dg += (P->lfo_dg_to - P->lfo_dg) * P->drift_k;
    switch (p->lfo_shape) {
    case LFO_SINE:
        x = sin_t(P->lfo_ph);
        break;
    case LFO_TRI:
        x = 4.0f * fm_fabsf(P->lfo_ph - 0.5f) - 1.0f;
        break;
    case LFO_SQUARE:
        x = P->lfo_ph < 0.5f ? 1.0f : -1.0f;
        break;
    case LFO_SH:
        x = P->lfo_sh;
        break;
    default:
        x = P->lfo_dg;
        break;
    }
    P->lfo_val = x;
    k = p->pwm > 0.0f || P->pw_d[0] != 0.5f || P->pw_d[1] != 0.25f || P->pw_d[2] != 0.125f;   /* PWM on, or just off */
    for (i = 0; k && i < 3u; i++) {      /* PWM: the widths swung by the LFO (half way to the edges at most) */
        static const float base[3] = {0.5f, 0.25f, 0.125f};
        float dd = fm_clampf(base[i] + p->pwm * x * base[i] * 0.85f, 0.03f, 0.97f);
        P->pw_d[i] = dd;
        P->pw_s[i] = 0.5f * fm_sqrtf(0.25f / (dd * (1.0f - dd)));
    }
    P->trem_l_to = 1.0f - p->trem * (0.5f + 0.5f * x);   /* the tremolo across the stereo: a Rhodes' */
    P->trem_r_to = 1.0f - p->trem * (0.5f - 0.5f * x);
    glide_k = s && s->glide > 0.0f ? fm_exp2f(-1.442695f * (float)n / (s->glide * SR)) : 0.0f;
    for (i = 0; i < ENG_NVOICE; i++) {
        voice_t *v = &vc[i];
        if (!v->on || v->part != part)
            continue;
        v->f = v->f_to + (v->f - v->f_to) * glide_k;
        if (v->drift_n == 0u) {          /* each voice its own wander, a new place once a cycle */
            v->drift_to = rnd_f();
            v->drift_n = (uint32_t)(SR / (fm_maxf(p->lfo_hz, 0.05f) * (float)n)) + (rnd() & 7u);
        } else
            v->drift_n--;
        v->drift += (v->drift_to - v->drift) * P->drift_k;
        if (p->filter && !v->flt) {      /* the filter turned on under a held note: from rest, faded in (fwet) */
            v->fl1 = v->fl2 = v->fr1 = v->fr2 = 0.0f;
            v->fwet = 0.0f;
            filter_follow(v);
            filter_coefs(v, 0u);
            v->flt = 1;
        }
        v->fwet_to = p->filter ? 1.0f : 0.0f;   /* turned off: faded out, then stopped (voice_loop) */
        {                                /* the filter's ADSR a block on, even bypassed (turned on again later, it is
                                          * where it would be), its coefficients there by the end */
            if (v->rel) {                /* released: down to closed over its RELEASE */
                v->fatt = 0;
                v->fe *= frel_k;
            } else if (v->fatt) {
                v->fe += p->fatt > 0.0005f ? (float)n / (p->fatt * SR) : 1.0f;
                if (v->fe >= 1.0f) {
                    v->fe = 1.0f;
                    v->fatt = 0;
                }
            } else
                v->fe = p->fsus + (v->fe - p->fsus) * fdec_k;
        }
        if (v->flt) {
            filter_follow(v);
            v->fl1 = fm_flush(v->fl1), v->fl2 = fm_flush(v->fl2), v->fr1 = fm_flush(v->fr1), v->fr2 = fm_flush(v->fr2);
            filter_coefs(v, n);
        }
        for (k = 0; k < 4u; k++)         /* an envelope fallen to nothing stays nothing (no denormals) */
            if (!v->att[k] && v->env[k] < 1e-7f)
                v->env[k] = 0.0f;
        voice_pitch(v);
    }
}

void eng_set(const eng_sound_t *s, const eng_params_t *p, uint32_t n)   /* the single path: one sound, part 0 */
{
    uint32_t i;
    if (multi) {                         /* multi-part mode just left: the drums stop (they play only there) and the
                                          * sends start clean when it comes back */
        for (i = 0; i < NDV; i++)
            dv[i].on = 0;
        for (i = 0; i < ENG_BLOCK; i++)
            snd_ch[i] = snd_dl[i] = snd_rv[i] = 0.0f;
    }
    multi = 0;
    for (i = 0; i < ENG_NVOICE; i++)     /* the parts' voices still sounding (multi-part mode just left) follow it */
        vc[i].part = 0;
    part_update(0u, s, p, n);
    fxp = *p;
}

void eng_set_part(uint32_t part, const eng_sound_t *s, const eng_params_t *p, uint32_t n)
{
    if (part >= ENG_NVPART || !p)
        return;
    multi = 1;
    blk_n = n ? n : 1u;
    blk_new = 1;
    part_update(part, s, p, n);
}

void eng_set_fx(const eng_params_t *fx, uint32_t n)   /* the shared effects, the macros on them */
{
    if (!fx)
        return;
    multi = 1;
    blk_n = n ? n : 1u;
    blk_new = 1;
    fxp = *fx;
    fxp.shimmer = fm_clampf(fx->shimmer + 0.35f * tension_now + 0.45f * flare_now, 0.0f, 1.0f);
    fxp.rev_secs = fm_minf(fx->rev_secs * (1.0f + 0.25f * tension_now + 0.6f * flare_now), 18.0f);
    fxp.dly_fb = fm_minf(fx->dly_fb + 0.12f * flare_now, 0.85f);
}

void eng_part_mix(uint32_t part, const eng_mix_t *m)
{
    if (part < ENG_NPART && m)
        bus[part].mix = *m;
}

void eng_part_budget(const uint8_t b[ENG_NVPART])
{
    uint32_t i, sum = 0;
    for (i = 0; i < ENG_NVPART; i++)
        sum += b[i];
    if (sum > ENG_NVOICE || sum == 0u)
        return;
    for (i = 0; i < ENG_NVPART; i++)
        budget[i] = b[i];
}

void eng_macros(float flare, float tension)
{
    flare_to = fm_clampf(flare, 0.0f, 1.0f);
    tension_to = fm_clampf(tension, 0.0f, 1.0f);
}

void eng_note_off_part(uint32_t part, int32_t note)
{
    uint32_t i;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && vc[i].part == part && vc[i].gate < 0 && (note < 0 || vc[i].note == note))
            voice_release(&vc[i]);
}

void eng_release_part(uint32_t part)
{
    uint32_t i;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && vc[i].part == part)
            voice_release(&vc[i]);
}

void eng_kill_part(uint32_t part)
{
    uint32_t i, k;
    for (i = 0; i < ENG_NVOICE; i++)
        if (vc[i].on && vc[i].part == part) {
            voice_release(&vc[i]);
            for (k = 0; k < 4u; k++)
                vc[i].kk[k] = vc[i].rk[k] = 0.995f;
        }
}

uint32_t eng_part_active(uint32_t part)
{
    uint32_t i, n = 0;
    for (i = 0; i < ENG_NVOICE; i++)
        n += vc[i].on && vc[i].part == part;
    return n;
}

float eng_part_meter(uint32_t part) { return part < ENG_NPART ? bus[part].meter : 0.0f; }

/* ------------------------------------------------------------------ effects --- */
/* the chorus: a mono line, two taps swinging in opposite directions */
#define CH_N 1024u
static PLAT_POOL float ch_buf[CH_N];
static uint32_t ch_w;
static float ch_ph, ch_now;

static inline float ch_read(float d)
{
    float p = (float)ch_w - d, f;
    int32_t i;
    if (p < 0.0f)
        p += (float)CH_N;
    i = (int32_t)p;
    f = p - (float)i;
    return ch_buf[i & (CH_N - 1)] + (ch_buf[(i + 1) & (CH_N - 1)] - ch_buf[i & (CH_N - 1)]) * f;
}

/* the ping-pong delay: two lines of int16 at half the rate (each slot two samples, averaged), so up to 1.49 s; the
 * read point slews to a new time like tape */
#define DLY_N 32768u
static PLAT_POOL int16_t dly_l[DLY_N], dly_r[DLY_N];
static uint32_t dly_w, dly_odd;          /* the slot being filled, and which of its two samples this is */
static float dly_t, dly_lp_l, dly_lp_r, dly_pre_l, dly_pre_r, dly_acc_l, dly_acc_r, dmix_now, rmix_now;

static inline float dly_read(const int16_t *b, float d)   /* d samples back */
{
    float p = (float)dly_w + (dly_odd ? 0.5f : 0.0f) - d * 0.5f, f;
    int32_t i;
    if (p < 0.0f)
        p += (float)DLY_N;
    i = (int32_t)p;
    f = p - (float)i;
    return ((float)b[i & (DLY_N - 1)] * (1.0f - f) + (float)b[(i + 1) & (DLY_N - 1)] * f) * (1.0f / 16384.0f);
}
static inline int16_t to16(float x) { return (int16_t)fm_clampf(x * 16384.0f, -32767.0f, 32767.0f); }

/* the reverb: four lines fed back through a Hadamard matrix, each with a low-pass, after four allpasses that smear
 * the input. The lines are int16 (x 8192: room to +-4), two of them slowly moving so a long tail never rings; their
 * gains set the decay time. SHIMMER: line 1 partly read through an octave-up pitch shifter, so the tail climbs */
#define RV_PAD 16u
static const uint16_t RV_LEN[4] = {5623, 6733, 8111, 9791};
static PLAT_POOL int16_t rv_b0[5623 + RV_PAD], rv_b1[6733 + RV_PAD], rv_b2[8111 + RV_PAD], rv_b3[9791 + RV_PAD];
static int16_t *const RV_BUF[4] = {rv_b0, rv_b1, rv_b2, rv_b3};
static uint16_t rv_w[4];
static float rv_lp[4], rv_g[4], rv_secs_now, rv_mph1, rv_mph2;
static const uint16_t AP_LEN[4] = {241, 167, 557, 431};
static PLAT_POOL float ap_b0[241], ap_b1[167], ap_b2[557], ap_b3[431];
static float *const AP_BUF[4] = {ap_b0, ap_b1, ap_b2, ap_b3};
static uint16_t ap_i[4];
#define SH_N 4096u
#define SH_D 2048.0f
static PLAT_POOL float sh_buf[SH_N];
static uint32_t sh_w, sh_n;              /* sh_n: the window's place, 0 .. SH_D - 1 */

/* a number that is not one (infinite or NaN): in a feedback loop it would sound forever, so the output checks */
static inline int finite_f(float x)
{
    union { float f; uint32_t u; } b;
    b.f = x;
    return (b.u & 0x7F800000u) != 0x7F800000u;
}

static inline float rv_read(uint32_t k, float d)   /* line k, d samples back (fractional) */
{
    uint32_t size = RV_LEN[k] + RV_PAD;
    float p = (float)rv_w[k] - d, f;
    int32_t i, j;
    if (p < 0.0f)
        p += (float)size;
    i = (int32_t)p;
    f = p - (float)i;
    j = i + 1 >= (int32_t)size ? 0 : i + 1;
    return ((float)RV_BUF[k][i] + ((float)RV_BUF[k][j] - (float)RV_BUF[k][i]) * f) * (1.0f / 8192.0f);
}

static inline float rv_at(uint32_t k, uint32_t d)   /* line k, d whole samples back */
{
    int32_t i = (int32_t)rv_w[k] - (int32_t)d;
    if (i < 0)
        i += (int32_t)(RV_LEN[k] + RV_PAD);
    return (float)RV_BUF[k][i] * (1.0f / 8192.0f);
}

static inline float sh_at(uint32_t d) { return sh_buf[(sh_w - d) & (SH_N - 1u)]; }   /* d whole samples back */

/* m1, m3: lines 2 and 4's movement now, in samples (eng_out steps them across the block) */
static inline int reverb(float in, float damp, float shim, float m1, float m3, float *ol, float *or_)   /* 0: its
                                                                                                         * input went
                                                                                                         * bad */
{
    float x = in, d[4], h[4];
    uint32_t k;
    int ok;
    for (k = 0; k < 4u; k++) {           /* the input's allpasses */
        float *b = AP_BUF[k], y = b[ap_i[k]];
        float w = fm_flush(x + y * 0.62f);
        b[ap_i[k]] = w;
        x = y - w * 0.62f;
        if (++ap_i[k] >= AP_LEN[k])
            ap_i[k] = 0;
    }
    d[0] = rv_at(0, RV_LEN[0]);
    d[1] = rv_read(1, (float)RV_LEN[1] - 7.0f + m1);
    d[2] = rv_at(2, RV_LEN[2]);
    d[3] = rv_read(3, (float)RV_LEN[3] - 7.0f + m3);
    for (k = 0; k < 4u; k++)
        rv_lp[k] = fm_flush(d[k] + (rv_lp[k] - d[k]) * damp);
    /* the shimmer: two taps sliding through a window of SH_D, half a window apart, crossfaded (sin^2 and cos^2):
     * an octave up. It always runs (so turned up again it holds the tail now, not one from before); every delay is
     * a whole number of samples */
    sh_buf[sh_w] = rv_lp[0];
    sh_w = (sh_w + 1u) & (SH_N - 1u);
    sh_n = (sh_n + 1u) & ((uint32_t)SH_D - 1u);
    if (shim > 0.0f) {
        uint32_t n2 = (sh_n + (uint32_t)SH_D / 2u) & ((uint32_t)SH_D - 1u);
        float s = sin_tab[sh_n >> 1], g = s * s;   /* sin(pi p), p = sh_n / SH_D: the table's 2 pi over SH_D / 2 */
        float y = g * sh_at(2u + (uint32_t)SH_D - sh_n) + (1.0f - g) * sh_at(2u + (uint32_t)SH_D - n2);
        rv_lp[0] = rv_lp[0] * (1.0f - shim) + y * shim;
    }
    for (k = 0; k < 4u; k++)
        h[k] = rv_lp[k] * rv_g[k];
    {
        float a = (h[0] + h[1] + h[2] + h[3]) * 0.5f, b = (h[0] - h[1] + h[2] - h[3]) * 0.5f;
        float c = (h[0] + h[1] - h[2] - h[3]) * 0.5f, e = (h[0] - h[1] - h[2] + h[3]) * 0.5f;
        h[0] = a, h[1] = b, h[2] = c, h[3] = e;
    }
    for (k = 0; k < 4u; k++)
        h[k] = (x + h[k]) * 8192.0f;
    ok = finite_f(h[0] + h[1] + h[2] + h[3]);
    if (!ok)                             /* a bad number: caught here, before int16 (a NaN there is undefined); the
                                          * lines get silence, and the output guard clears the rest */
        h[0] = h[1] = h[2] = h[3] = 0.0f;
    for (k = 0; k < 4u; k++) {
        uint32_t size = RV_LEN[k] + RV_PAD;
        float q = fm_clampf(h[k], -32767.0f, 32767.0f), r = q >= 0.0f ? 0.5f : -0.5f;
        if (q < 4.0f && q > -4.0f)       /* rounded (truncation would eat quiet tails), but the last few steps
                                          * truncated, so a tail never rests at +-1 for ever */
            r = 0.0f;
        RV_BUF[k][rv_w[k]] = (int16_t)(q + r);
        if (++rv_w[k] >= size)
            rv_w[k] = 0;
    }
    *ol = rv_lp[0] + rv_lp[2] * 0.7f - rv_lp[3] * 0.3f;
    *or_ = rv_lp[1] + rv_lp[3] * 0.7f - rv_lp[2] * 0.3f;
    return ok;
}

/* after a reset the buffers are cleared a part a block (16 KB: about 15 blocks, 90 ms of silence), never all at once
 * in the audio interrupt */
typedef struct {
    int16_t *w;                          /* 16-bit lines, or */
    float *f;                            /* float ones */
    uint32_t n;
} clr_t;
static const clr_t CLR[] = {
    {dly_l, 0, DLY_N}, {dly_r, 0, DLY_N}, {rv_b0, 0, 5623 + RV_PAD}, {rv_b1, 0, 6733 + RV_PAD},
    {rv_b2, 0, 8111 + RV_PAD}, {rv_b3, 0, 9791 + RV_PAD}, {0, ap_b0, 241}, {0, ap_b1, 167}, {0, ap_b2, 557},
    {0, ap_b3, 431}, {0, ch_buf, CH_N}, {0, sh_buf, SH_N},
};
#define NCLR (sizeof CLR / sizeof CLR[0])
#define CLR_BYTES 16384u
static uint32_t clr_i = NCLR, clr_at;    /* the buffer being cleared, and how far: done at NCLR */

static int clearing(void)                /* a part more cleared: 1 while there is more */
{
    uint32_t bytes = 0;
    while (clr_i < NCLR && bytes < CLR_BYTES) {
        const clr_t *c = &CLR[clr_i];
        uint32_t i, e = clr_at + (CLR_BYTES - bytes) / (c->w ? 2u : 4u);
        if (e == clr_at)                 /* less than an element of room left: the next block */
            break;
        if (e > c->n)
            e = c->n;
        if (c->w)
            for (i = clr_at; i < e; i++)
                c->w[i] = 0;
        else
            for (i = clr_at; i < e; i++)
                c->f[i] = 0.0f;
        bytes += (e - clr_at) * (c->w ? 2u : 4u);
        clr_at = e;
        if (clr_at >= c->n) {
            clr_i++;
            clr_at = 0;
        }
    }
    return clr_i < NCLR;
}

static float dc_xl, dc_yl, dc_xr, dc_yr, gain_now;

/* the output's soft limit: a cubic, flat from 1.5 (cheaper than tanh, which it follows to a few percent) */
static inline float soft_clip(float x)
{
    x = fm_clampf(x, -1.5f, 1.5f);
    return x - 0.148148f * x * x * x;
}

int eng_out(float *l, float *r, int32_t *lr, uint32_t n, float gain)
{
    const eng_params_t *p = &fxp;
    uint32_t i, k, mp = multi;
    int bad = 0;
    float dtarget = fm_clampf(p->dly_samples, 8.0f, ENG_DLY_MAX), fb = p->dly_fb;
    float damp = 0.05f + 0.85f * p->rev_dark, shim = p->shimmer * 0.7f;
    float tl = pt[0].trem_l, tr = pt[0].trem_r, dtl = (pt[0].trem_l_to - tl) / (float)n;
    float dtr = (pt[0].trem_r_to - tr) / (float)n;
    float ch_s, ch_ds, rm1, rm1_d, rm3, rm3_d;
    /* the slow movements (the chorus's sweep, the reverb lines'), at the block's two ends and stepped between */
    ch_s = sin_t(ch_ph) * p->chorus_depth;
    rm1 = 6.0f * sin_t(rv_mph1);
    rm3 = 6.0f * sin_t(rv_mph2);
    ch_ph += p->chorus_hz * (float)n / SR;
    rv_mph1 += 0.31f * (float)n / SR;
    rv_mph2 += 0.43f * (float)n / SR;
    if (ch_ph >= 1.0f) ch_ph -= 1.0f;
    if (rv_mph1 >= 1.0f) rv_mph1 -= 1.0f;
    if (rv_mph2 >= 1.0f) rv_mph2 -= 1.0f;
    ch_ds = (sin_t(ch_ph) * p->chorus_depth - ch_s) / (float)n;
    rm1_d = (6.0f * sin_t(rv_mph1) - rm1) / (float)n;
    rm3_d = (6.0f * sin_t(rv_mph2) - rm3) / (float)n;
    if (fm_fabsf(p->rev_secs - rv_secs_now) > 0.001f) {   /* the decay time: each line's gain for 60 dB in it */
        rv_secs_now = p->rev_secs;
        for (k = 0; k < 4u; k++)
            rv_g[k] = fm_exp2f(-9.965784f * (float)RV_LEN[k] / (rv_secs_now * SR));
    }
    if (dly_t <= 0.0f)
        dly_t = dtarget;
    dly_lp_l = fm_flush(dly_lp_l);       /* the delay's filters: no denormals once it has gone quiet */
    dly_lp_r = fm_flush(dly_lp_r);
    dly_pre_l = fm_flush(dly_pre_l);
    dly_pre_r = fm_flush(dly_pre_r);
    if (clr_i < NCLR) {                  /* still clearing after a reset: silence meanwhile */
        eng_clearing = (uint8_t)clearing();
        for (i = 0; i < 2u * n; i++)
            lr[i] = 0;
        return 0;
    }
    if (mp)                              /* multi-part mode: the tremolo is the parts' own (their buses) */
        tl = tr = 1.0f, dtl = dtr = 0.0f;
    for (i = 0; i < n; i++) {
        float xl = l[i] * tl, xr = r[i] * tr, dl, dr, rl, rr, outl, outr, din, rin = 0.0f;
        tl += dtl;
        tr += dtr;
        if (mp) {                        /* the sends: the chorus's and the delay's (x 0.5: a part in the middle, as
                                          * the single path's), the reverb's (x 0.25, the same) */
            float cin = snd_ch[i] * 0.5f;
            din = snd_dl[i] * 0.5f;
            rin = snd_rv[i] * 0.25f;
            snd_ch[i] = snd_dl[i] = snd_rv[i] = 0.0f;
            if (!finite_f(xl + xr + cin + din + rin)) {
                xl = xr = cin = din = rin = 0.0f;
                bad = 1;
            }
            ch_buf[ch_w] = cin;          /* the chorus: its wet beside the dry, spread */
            ch_w = (ch_w + 1u) & (CH_N - 1u);
            ch_now += (p->chorus - ch_now) * 0.001f;
            if (ch_now > 0.001f) {
                float c = ch_now, s = ch_s;
                xl += ch_read(530.0f + s) * 0.9f * c;
                xr += ch_read(530.0f - s) * 0.9f * c;
            }
        } else {
            if (!finite_f(xl + xr)) {    /* a voice gone bad: never into the delay and the reverb */
                xl = xr = 0.0f;
                bad = 1;
            }
            /* the chorus */
            ch_buf[ch_w] = (xl + xr) * 0.5f;
            ch_w = (ch_w + 1u) & (CH_N - 1u);
            ch_now += (p->chorus - ch_now) * 0.001f;
            if (ch_now > 0.001f) {
                float c = ch_now, s = ch_s;
                xl = xl * (1.0f - 0.4f * c) + ch_read(530.0f + s) * 0.8f * c;
                xr = xr * (1.0f - 0.4f * c) + ch_read(530.0f - s) * 0.8f * c;
            }
            din = (xl + xr) * 0.5f;
        }
        /* the delay: ping-pong, a low-pass in its feedback */
        dly_t += (dtarget - dly_t) * 0.00005f;
        dl = dly_read(dly_l, dly_t);
        dr = dly_read(dly_r, dly_t);
        dly_lp_l += (dl - dly_lp_l) * 0.45f;
        dly_lp_r += (dr - dly_lp_r) * 0.45f;
        /* into the half-rate line: a low-pass first (~7 kHz), so little folds back below its 11 kHz */
        dly_pre_l += (din + dly_lp_r * fb - dly_pre_l) * 0.63f;
        dly_pre_r += (dly_lp_l * fb - dly_pre_r) * 0.63f;
        dly_acc_l += dly_pre_l;
        dly_acc_r += dly_pre_r;
        if (dly_odd) {
            dly_l[dly_w] = to16(dly_acc_l * 0.5f);
            dly_r[dly_w] = to16(dly_acc_r * 0.5f);
            dly_acc_l = dly_acc_r = 0.0f;
            dly_w = (dly_w + 1u) & (DLY_N - 1u);
        }
        dly_odd ^= 1u;
        dmix_now += (p->dly_mix - dmix_now) * 0.001f;
        rmix_now += (p->rev_mix - rmix_now) * 0.001f;
        {                                /* WIDTH: the echoes from the middle out to either side */
            float m = (dl + dr) * 0.5f, sd = (dl - dr) * 0.5f * p->dly_width;
            outl = xl + (m + sd) * dmix_now;
            outr = xr + (m - sd) * dmix_now;
        }
        /* the reverb, fed the voices and the delay (multi-part mode: the send, and the echoes) */
        if (!reverb(mp ? rin + (outl - xl + outr - xr) * 0.25f : (outl + outr) * 0.25f, damp, shim, rm1, rm3, &rl, &rr))
            bad = 1;
        outl += rl * rmix_now;
        outr += rr * rmix_now;
        if (!finite_f(outl + outr)) {
            outl = outr = 0.0f;
            bad = 1;
        }
        dc_yl = fm_flush(outl - dc_xl + 0.9995f * dc_yl);   /* no DC (the half-wave waves make some) */
        dc_xl = outl;
        dc_yr = fm_flush(outr - dc_xr + 0.9995f * dc_yr);
        dc_xr = outr;
        gain_now += (gain - gain_now) * 0.004f;   /* ~5 ms: turning MASTER does not click */
        lr[2 * i] = (int32_t)(soft_clip(dc_yl * 0.9f) * gain_now);
        lr[2 * i + 1] = (int32_t)(soft_clip(dc_yr * 0.9f) * gain_now);
        ch_s += ch_ds;
        rm1 += rm1_d;
        rm3 += rm3_d;
    }
    pt[0].trem_l = pt[0].trem_l_to;
    pt[0].trem_r = pt[0].trem_r_to;
    for (i = 0; i < ENG_NVOICE; i++)     /* the filters' coefficients are where they were going: they rest there
                                          * until their part is set again (a part not set a block holds still) */
        vc[i].fd1 = vc[i].fd2 = vc[i].fd3 = 0.0f;
    for (k = 0; k < ENG_NPART; k++) {    /* the buses: their gains arrived; the meters */
        bus_t *B = &bus[k];
        float rms = fm_sqrtf((B->acc + c2_acc[k]) / (float)n) * 1.6f;
        for (i = 0; i < 5u; i++) {
            B->g[i] = B->to[i];
            B->d[i] = 0.0f;
        }
        B->meter += (fm_minf(rms, 1.5f) - B->meter) * (rms > B->meter ? 0.5f : 0.1f);
        B->meter = fm_flush(B->meter);
        B->acc = c2_acc[k] = 0.0f;
    }
    flare_now += (flare_to - flare_now) * 0.15f;   /* the macros, smoothed (~40 ms) */
    tension_now += (tension_to - tension_now) * 0.15f;
    flare_now = fm_flush(flare_now);
    tension_now = fm_flush(tension_now);
    if (bad)                             /* silence, then everything that feeds back starts clean */
        eng_reset();
    return bad;
}

/* ------------------------------------------------------------------- setup --- */
void eng_reset(void)
{
    uint32_t i, k;
    for (i = 0; i < ENG_NVOICE; i++) {
        vc[i].on = 0;
        vc[i].note = -1;
    }
    for (i = 0; i < NDV; i++)
        dv[i].on = 0;
    for (i = 0; i < 4u; i++)
        rs_s[i] = 0.0f;
    for (i = 0; i < ENG_BLOCK; i++)
        snd_ch[i] = snd_dl[i] = snd_rv[i] = 0.0f;
    for (k = 0; k < 4u; k++)
        rv_lp[k] = 0.0f;
    dly_lp_l = dly_lp_r = dly_pre_l = dly_pre_r = dly_acc_l = dly_acc_r = 0.0f;
    dc_xl = dc_yl = dc_xr = dc_yr = 0.0f;
    clr_i = 0;
    clr_at = 0;
    eng_clearing = 1;
}

void eng_init(void)
{
    uint32_t i;
    for (i = 0; i <= SIN_N; i++)
        sin_tab[i] = fm_sinf((float)i * FM_TWO_PI / (float)SIN_N);
    saw_init();
    tri_init();
    for (i = 0; i < ENG_NVOICE; i++)
        vc[i].note = -1;
#ifndef PLAT_HOST
    erng ^= plat_ticks24() | 1u;         /* a different wander every power-on (the host's tests repeat) */
#endif
}

void eng_silence(void)
{
    uint32_t i;
    for (i = 0; i < ENG_NVOICE; i++) {
        vc[i].on = 0;
        vc[i].note = -1;
    }
    for (i = 0; i < NDV; i++)
        dv[i].on = 0;
}

void eng_poison(void)
{
    union { uint32_t u; float f; } nan = {0x7FC00000u};
    rv_lp[0] = rv_lp[1] = nan.f;
}
