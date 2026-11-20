/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Mark Gutierrez */
/* Murmuration 3's sound, measured on the host (no ears needed): each world's 5 parts play a test progression (8 bars:
 * 4 chords, a pad, two planets in 3-against-5, the moon's bass, a comet's motif, the world's drums; tension builds
 * over bars 5-7, a FLARE on bar 8). Writes WAVs to /tmp/orrery-sound/ (the mix, and each part alone) and prints per
 * world: each part's loudness alone, the mix's loudness, peak, how often it reaches the limiter, stereo width, the
 * spectral centroid and the share above 6 kHz (harshness), NaNs; then the render's cost a block against v2's busiest.
 *   sh tests/host/sound_test.sh            (from firmware/, or anywhere; exits 1 on NaN, silence or clipping)
 *   sh tests/host/sound_test.sh quick      (no WAVs, no timing) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "engine.h"
#include "worlds_sound.h"

#define SR 44100
#define NB ENG_BLOCK
#define MAXS (SR * 40)
#define MAXEV 4096

static const float BPM[WS_NWORLD] = {72, 112, 96, 84, 100, 64, 128, 56};
static const char *const PART_NAME[ENG_NPART] = {"sun", "planets", "moon", "comet", "drums"};

/* a world's 4 chords: the bass's pitch class, and four chord tones (pitch classes) */
typedef struct {
    int bass, pc[4];
} chord_t;
static const chord_t PROG[WS_NWORLD][4] = {
    {{2, {2, 6, 9, 1}}, {2, {4, 8, 11, 2}}, {11, {2, 6, 9, 1}}, {2, {6, 9, 1, 8}}},     /* NEBULA: D Lydian */
    {{9, {9, 0, 4, 7}}, {5, {5, 9, 0, 4}}, {0, {0, 4, 7, 11}}, {7, {7, 11, 2, 5}}},     /* PULSAR: A Aeolian */
    {{0, {0, 4, 7, 2}}, {11, {7, 11, 2, 5}}, {5, {5, 9, 0, 4}}, {2, {2, 5, 9, 0}}},     /* AURORA: C */
    {{4, {4, 7, 11, 2}}, {5, {5, 9, 0, 4}}, {11, {11, 2, 6, 9}}, {0, {0, 4, 7, 11}}},   /* ECLIPSE: E Phrygian */
    {{2, {2, 5, 9, 0}}, {7, {7, 11, 2, 5}}, {2, {2, 5, 9, 4}}, {7, {7, 11, 2, 9}}},     /* TIDES: D Dorian */
    {{10, {10, 2, 5, 0}}, {5, {5, 9, 0, 7}}, {10, {10, 2, 5, 9}}, {5, {5, 9, 0, 7}}},   /* SOLSTICE: F, IV - I */
    {{0, {0, 4, 7, 11}}, {2, {2, 6, 9, 0}}, {0, {0, 4, 8, 11}}, {6, {6, 10, 2, 4}}},    /* QUASAR */
    {{2, {2, 7, 0, 5}}, {4, {4, 9, 2, 7}}, {0, {0, 5, 10, 3}}, {2, {2, 7, 0, 9}}},      /* VOID: quartal */
};

typedef struct {
    int t, part, note, vel, gate;        /* part 4: a drum, note its id */
    float pan;
} ev_t;
static ev_t ev[MAXEV];
static int nev;

static void add(int t, int part, int note, int vel, int gate, float pan)
{
    if (nev < MAXEV) {
        ev_t e = {t, part, note, vel, gate, pan};
        ev[nev++] = e;
    }
}
static int cmp_ev(const void *a, const void *b) { return ((const ev_t *)a)->t - ((const ev_t *)b)->t; }

static int place(int pc, int lo)         /* the pitch class at or above lo */
{
    int n = lo + ((pc - lo) % 12 + 12) % 12;
    return n;
}
static unsigned rng = 12345u;
static int rnd(int n) { rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5; return (int)(rng % (unsigned)n); }

/* the test piece for world w: events, and its length in samples */
static int compose(int w, int stress)
{
    float beat = 60.0f / BPM[w] * SR, six = beat / 4.0f;
    int bar, i, slow = w == WS_NEBULA || w == WS_SOLSTICE || w == WS_VOID || w == WS_ECLIPSE;
    int step = slow ? 2 : 1;             /* the planets' grid: eighths in the slow worlds, else sixteenths */
    nev = 0;
    rng = 12345u + (unsigned)w;
    for (bar = 0; bar < 8; bar++) {
        const chord_t *c = &PROG[w][(bar / 2) & 3];
        int t0 = (int)(bar * 4 * beat);
        if (!(bar & 1))                  /* SUN: the chord, two bars, voiced 55..66 */
            for (i = 0; i < 4; i++)
                add(t0, ENG_PART_SUN, place(c->pc[i], 55 + i * 3), 70, (int)(8 * beat - 0.1f * beat), 0);
        for (i = 0; i < 16; i += step) { /* PLANETS: two orbits, 3 and 5 beads */
            int g = bar * 16 + i;
            if (stress || g % (3 * step) == 0)
                add(t0 + (int)(i * six), ENG_PART_PLANETS, place(c->pc[(g / 3) & 3], 67) + ((g / 12) & 1) * 12,
                    (i % 4 == 0 ? 100 : 75) + rnd(12), (int)(six * step * 0.7f), -0.65f);
            if (!stress && g % (5 * step) == 0)
                add(t0 + (int)(i * six), ENG_PART_PLANETS, place(c->pc[(g / 5 + 2) & 3], 72), 80 + rnd(15),
                    (int)(six * step * 0.7f), 0.65f);
        }
        if (w == WS_PULSAR || w == WS_QUASAR)   /* MOON: an eighth-note ostinato, else root and fifth */
            for (i = 0; i < 8; i++)
                add(t0 + (int)(i * 2 * six), ENG_PART_MOON, place(c->bass, 33) + (i == 3 || i == 6 ? 12 : 0),
                    i & 1 ? 80 : 105, (int)(six * 1.4f), 0);
        else {
            add(t0, ENG_PART_MOON, place(c->bass, 33), 100, (int)(beat * 1.8f), 0);
            add(t0 + (int)(2 * beat), ENG_PART_MOON, place(c->bass + 7, 33), 85, (int)(beat * 1.6f), 0);
        }
        if (stress || (bar & 3) >= 2) {  /* COMET: a motif in bars 3-4 and 7-8 */
            static const float RH[5] = {0, 1, 1.5f, 2, 3};
            for (i = 0; i < 5; i++)
                add(t0 + (int)(RH[i] * beat), ENG_PART_COMET, place(c->pc[(i * 3 + bar) & 3], 74),
                    85 + rnd(15), (int)(beat * (i == 4 ? 0.9f : 0.45f)), 0.2f);
        }
        for (i = 0; i < 16; i++) {       /* DRUMS */
            int t = t0 + (int)(i * six);
            switch (w) {
            case WS_PULSAR:
            case WS_QUASAR:
                if (i % 4 == 0)
                    add(t, 4, ENG_DRUM_KICK, 110, 0, 0);
                add(t, 4, ENG_DRUM_HATC, (i & 1) ? 90 : 55, 0, 0.3f);
                if (i % 4 == 2)
                    add(t, 4, ENG_DRUM_HATO, 70, 0, 0.35f);
                if ((i == 4 || i == 12) && bar >= 2)
                    add(t, 4, w == WS_QUASAR ? ENG_DRUM_CLAP : ENG_DRUM_SNARE, 95, 0, -0.1f);
                break;
            case WS_AURORA:
                add(t, 4, ENG_DRUM_SHAKER, (i & 1) ? 70 : 45, 0, 0.4f);
                if (i == 0 || i == 8)
                    add(t, 4, ENG_DRUM_KICK, 85, 0, 0);
                if (i == 6 || i == 14)
                    add(t, 4, ENG_DRUM_RIM, 70, 0, -0.3f);
                break;
            case WS_ECLIPSE:
                if (i == 0 || i == 10)
                    add(t, 4, ENG_DRUM_TOM, 100, 0, -0.3f);
                if (i == 6)
                    add(t, 4, ENG_DRUM_TOMHI, 80, 0, 0.3f);
                if (i == 12)
                    add(t, 4, ENG_DRUM_RIM, 60, 0, 0.2f);
                break;
            case WS_TIDES:
                if (!(i & 1))
                    add(t, 4, ENG_DRUM_BRUSH, (i & 2) ? 70 : 50, 0, 0.3f);
                if (i == 0 || i == 10)
                    add(t, 4, ENG_DRUM_KICK, 90, 0, 0);
                if (i == 4 || i == 12)
                    add(t, 4, ENG_DRUM_RIM, 75, 0, -0.2f);
                break;
            case WS_SOLSTICE:
                if (i == 0 && (bar & 1) == 0)
                    add(t, 4, ENG_DRUM_TOM, 80, 0, 0);
                break;
            case WS_VOID:
                if (i == 0 && (bar & 3) == 0)
                    add(t, 4, ENG_DRUM_BOOM, 70, 0, 0);
                if (i == 12 && (bar & 1))
                    add(t, 4, ENG_DRUM_RIM, 45, 0, 0.5f);
                break;
            default:                     /* NEBULA */
                if (!(i & 1))
                    add(t, 4, ENG_DRUM_SHAKER, (i & 2) ? 50 : 35, 0, 0.5f);
                if (i == 12 && (bar & 1))
                    add(t, 4, ENG_DRUM_RIM, 50, 0, -0.4f);
                break;
            }
            if (stress && w != WS_PULSAR && w != WS_QUASAR) {   /* the busiest: a groove on top of any world */
                if (i % 4 == 0)
                    add(t, 4, ENG_DRUM_KICK, 100, 0, 0);
                add(t, 4, ENG_DRUM_HATC, 70, 0, 0.3f);
            }
        }
        if (bar == 7)                    /* the flare's drop */
            add(t0, 4, ENG_DRUM_BOOM, 100, 0, 0);
    }
    qsort(ev, (size_t)nev, sizeof ev[0], cmp_ev);
    return (int)(8 * 4 * beat) + 4 * SR;   /* and 4 s of tail */
}

/* the worst case: all 10 voices held the whole time (SUN 4, PLANETS 4, MOON, COMET), hats and kicks in sixteenths,
 * the tension's riser and the flare (render's macros), 8 bars */
static int compose_worst(int w)
{
    float beat = 60.0f / BPM[w] * SR, six = beat / 4.0f;
    int i, len = (int)(8 * 4 * beat);
    const chord_t *c = &PROG[w][0];
    nev = 0;
    for (i = 0; i < 4; i++) {
        add(0, ENG_PART_SUN, place(c->pc[i], 55 + i * 3), 90, -1, 0);
        add(0, ENG_PART_PLANETS, place(c->pc[i], 70 + i * 3), 90, -1, -0.6f + 0.4f * (float)i);
    }
    add(0, ENG_PART_MOON, place(c->bass, 33), 100, -1, 0);
    add(0, ENG_PART_COMET, place(c->pc[1], 76), 100, -1, 0);
    for (i = 0; i * six < len; i++) {
        add((int)(i * six), 4, ENG_DRUM_HATC, 80, 0, 0.3f);
        if (i % 4 == 0)
            add((int)(i * six), 4, ENG_DRUM_KICK, 100, 0, 0);
        if (i % 8 == 4)
            add((int)(i * six), 4, ENG_DRUM_SNARE, 90, 0, 0);
    }
    add((int)(7 * 4 * beat), 4, ENG_DRUM_BOOM, 100, 0, 0);
    qsort(ev, (size_t)nev, sizeof ev[0], cmp_ev);
    return len;
}

static float outl[MAXS], outr[MAXS];
static int32_t lr[2 * NB];
static float bl[NB], br[NB];

/* timing: the second core emulated (its job run at once and timed) */
static double t_c2;
static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
static int c2_run(void (*job)(uint32_t), uint32_t arg)
{
    double t = now();
    job(arg);
    t_c2 += now() - t;
    return 1;
}
static int c2_wait(void) { return 0; }

typedef struct {
    double voices, c2, out, set;         /* seconds in each, over the render */
    double nact;                         /* voices sounding, summed a block */
    int blocks, bad;
} cost_t;

static void settle(void)                 /* a reset, and the buffers cleared (eng_out does it a block at a time) */
{
    int i;
    eng_reset();
    eng_macros(0, 0);
    for (i = 0; i < 40; i++) {
        memset(bl, 0, sizeof bl), memset(br, 0, sizeof br);
        eng_out(bl, br, lr, NB, 8388607.0f);
    }
}

/* the piece through the engine: only `only`'s events (-1 all); the macros by bar */
static int render(int w, int len, int only, float space, float energy, cost_t *cost)
{
    const ws_world_t *W = ws_world((uint32_t)w);
    float beat = 60.0f / BPM[w] * SR;
    int s, e = 0, i;
    settle();
    memset(cost, 0, sizeof *cost);
    for (s = 0; s < len; s += NB) {
        int n = len - s < (int)NB ? len - s : (int)NB, seg = 0;
        float bar = (float)s / (4.0f * beat), tension = 0, flare = 0;
        double t0 = now(), t1, t2;
        if (bar >= 4.0f && bar < 7.0f)
            tension = (bar - 4.0f) / 3.0f;
        if (bar >= 7.0f)
            flare = expf(-((float)s / SR - 7.0f * 4.0f * beat / SR) / 2.5f);
        eng_macros(flare, tension);
        ws_play(W, BPM[w], space, energy, 1.0f, (uint32_t)n);
        memset(bl, 0, sizeof bl), memset(br, 0, sizeof br);
        t1 = now();
        t_c2 = 0;
        for (; e < nev && ev[e].t < s + n; e++) {
            int at = ev[e].t - s;
            if (only >= 0 && ev[e].part != only)
                continue;
            if (at > seg) {
                eng_voices(bl, br, (uint32_t)seg, (uint32_t)at);
                seg = at;
            }
            if (ev[e].part == 4)
                eng_drum((uint32_t)ev[e].note, (uint32_t)ev[e].vel, ev[e].pan);
            else
                eng_note_on_part((uint32_t)ev[e].part, ev[e].note, (uint32_t)ev[e].vel, ev[e].gate, ev[e].pan);
        }
        eng_voices(bl, br, (uint32_t)seg, (uint32_t)n);
        t2 = now();
        cost->bad += eng_out(bl, br, lr, (uint32_t)n, 8388607.0f);
        cost->out += now() - t2;
        cost->voices += t2 - t1;
        cost->c2 += t_c2;
        cost->set += t1 - t0;
        cost->nact += eng_active();
        cost->blocks++;
        for (i = 0; i < n && s + i < MAXS; i++) {
            outl[s + i] = (float)lr[2 * i] / 8388607.0f;
            outr[s + i] = (float)lr[2 * i + 1] / 8388607.0f;
        }
    }
    return len < MAXS ? len : MAXS;
}

/* ------------------------------------------------------------- measures --- */
typedef struct {
    double rms_db, peak, hot, width, centroid, hi6k, click;   /* click: the largest second difference over the RMS
                                                                * (a step or a kink: a click; noise is high too) */
    int nan;
} meas_t;

static void fft(double *re, double *im, int n)
{
    int i, j, k, m;
    for (i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i];
            re[i] = re[j], re[j] = t;
            t = im[i], im[i] = im[j], im[j] = t;
        }
    }
    for (m = 2; m <= n; m <<= 1) {
        double a = -2.0 * M_PI / m;
        for (k = 0; k < n; k += m)
            for (j = 0; j < m / 2; j++) {
                double wr = cos(a * j), wi = sin(a * j);
                double xr = re[k + j + m / 2] * wr - im[k + j + m / 2] * wi;
                double xi = re[k + j + m / 2] * wi + im[k + j + m / 2] * wr;
                re[k + j + m / 2] = re[k + j] - xr, im[k + j + m / 2] = im[k + j] - xi;
                re[k + j] += xr, im[k + j] += xi;
            }
    }
}

static meas_t measure(int a, int b)
{
    meas_t m = {0, 0, 0, 0, 0, 0, 0, 0};
    double d2max = 0;
    double sm = 0, ss = 0, sq = 0, cw = 0, ce = 0, ph = 0, pt = 0;
    static double re[2048], im[2048];
    int i, f;
    for (i = a; i < b; i++) {
        double l = outl[i], r = outr[i], mid = (l + r) * 0.5, side = (l - r) * 0.5;
        if (l != l || r != r) {
            m.nan++;
            continue;
        }
        sq += (l * l + r * r) * 0.5;
        sm += mid * mid;
        ss += side * side;
        if (fabs(l) > m.peak) m.peak = fabs(l);
        if (fabs(r) > m.peak) m.peak = fabs(r);
        if (fabs(l) > 0.97 || fabs(r) > 0.97)
            m.hot++;
        if (i >= a + 2) {
            double d2 = fabs(l - 2.0 * outl[i - 1] + outl[i - 2]);
            if (d2 > d2max)
                d2max = d2;
        }
    }
    m.rms_db = 10.0 * log10(sq / (b - a) + 1e-20);
    m.width = sqrt(ss / (sm + 1e-20));
    m.click = d2max / sqrt(sq / (b - a) + 1e-20);
    m.hot /= (b - a);
    for (f = a; f + 2048 <= b; f += 2048) {
        double e = 0, c = 0, tot = 0, hi = 0;
        for (i = 0; i < 2048; i++) {
            double wdw = 0.5 - 0.5 * cos(2.0 * M_PI * i / 2048.0);
            re[i] = (outl[f + i] + outr[f + i]) * 0.5 * wdw;
            im[i] = 0;
        }
        fft(re, im, 2048);
        for (i = 1; i < 1024; i++) {
            double p = re[i] * re[i] + im[i] * im[i], hz = (double)i * SR / 2048.0;
            c += sqrt(p) * hz;
            e += sqrt(p);
            tot += p;
            if (hz > 6000.0)
                hi += p;
        }
        if (e > 0) {
            cw += c / e * tot;
            ce += tot;
            ph += hi;
            pt += tot;
        }
    }
    m.centroid = ce > 0 ? cw / ce : 0;
    m.hi6k = pt > 0 ? ph / pt : 0;
    return m;
}

static void wav(const char *path, int n)
{
    FILE *f = fopen(path, "wb");
    int i;
    unsigned v;
    if (!f)
        return;
    fwrite("RIFF", 1, 4, f);
    v = 36u + (unsigned)n * 4u;
    fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    {
        unsigned fmt[4] = {16u, 1u | (2u << 16), (unsigned)SR, (unsigned)SR * 4u};
        unsigned short ba[2] = {4, 16};
        fwrite(fmt, 4, 4, f);
        fwrite(ba, 2, 2, f);
    }
    fwrite("data", 1, 4, f);
    v = (unsigned)n * 4u;
    fwrite(&v, 4, 1, f);
    for (i = 0; i < n; i++) {
        short s[2];
        s[0] = (short)lrintf(fmaxf(-1.0f, fminf(1.0f, outl[i])) * 32767.0f);
        s[1] = (short)lrintf(fmaxf(-1.0f, fminf(1.0f, outr[i])) * 32767.0f);
        fwrite(s, 2, 2, f);
    }
    fclose(f);
}

/* a legacy block's worth: v2's busiest (SAW STRINGS-like on the single path, all voices, a 15 s shimmer reverb) */
static double legacy_cost(int nvoice, cost_t *c)
{
    eng_sound_t s = {{{1, -12, 0.35f, 8, 0, 0, 0, 0}, {1, 0, 0.35f, 8, 0, 0, 0, 0}, {1, 12, 0.35f, 8, 0, 0, 0, 0},
                      {2, 0, 0.15f, 10, 0, 0, 0, 0}}, 0, 0};
    eng_params_t p = ws_world(0)->fx;
    int b, k;
    p.alg = 7, p.att = 0.76f, p.dec = 3.3f, p.sus = 0.95f, p.rel = 5.7f, p.gain = 1.6f, p.velo = 0.6f;
    p.filter = 1, p.cut = 9.52f, p.res = 0.1f, p.env = 0.8f, p.fdec = 4.8f, p.fsus = 0.0f, p.frel = 1.0f;
    p.lfo_hz = 0.5f, p.lfo_cut = 0, p.vib = 0, p.trem = 0, p.pwm = 0, p.detune = 0.25f, p.keytrack = 0.5f;
    p.rev_mix = 0.57f, p.rev_secs = 15.0f, p.shimmer = 0.8f, p.chorus = 0.25f, p.dly_mix = 0.3f;
    p.dly_samples = 11025;
    settle();
    memset(c, 0, sizeof *c);
    eng_set(&s, &p, NB);
    for (k = 0; k < nvoice; k++)
        eng_note_on(48 + k * 3, 100, -1);
    for (b = 0; b < 1700; b++) {         /* ~10 s */
        double t0 = now(), t1;
        eng_set(&s, &p, NB);
        memset(bl, 0, sizeof bl), memset(br, 0, sizeof br);
        t1 = now();
        t_c2 = 0;
        eng_voices(bl, br, 0, NB);
        c->voices += now() - t1;
        c->c2 += t_c2;
        c->set += t1 - t0;
        t1 = now();
        c->bad += eng_out(bl, br, lr, NB, 8388607.0f);
        c->out += now() - t1;
        c->nact += eng_active();
        c->blocks++;
    }
    return 0;
}
/* the critical path a block on the device: the first core's own voices and the mixing (or the second core's voices,
 * if longer), the setting and the effects (us) */
static double crit(const cost_t *c) { return ((c->voices - c->c2 > c->c2 ? c->voices - c->c2 : c->c2) + c->out + c->set) / c->blocks * 1e6; }
static double total(const cost_t *c) { return (c->voices + c->out + c->set) / c->blocks * 1e6; }

/* the parts' bookkeeping: budgets, stealing within a part, borrowing, mono parts, meters, the single path */
static int blocks(int n)
{
    int i, bad = 0;
    for (i = 0; i < n; i++) {
        ws_play(ws_world(0), 72, 0.5f, 0.5f, 1.0f, NB);
        memset(bl, 0, sizeof bl), memset(br, 0, sizeof br);
        eng_voices(bl, br, 0, NB);
        bad += eng_out(bl, br, lr, NB, 8388607.0f);
    }
    return bad;
}
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL: " __VA_ARGS__); printf("\n"); fail = 1; } } while (0)
static int logic_tests(void)
{
    int fail = 0, i;
    settle();
    blocks(1);
    for (i = 0; i < 6; i++)
        eng_note_on_part(ENG_PART_SUN, 50 + i * 2, 90, -1, 0);
    blocks(2);
    CHECK(eng_part_active(ENG_PART_SUN) == 4, "SUN 6 held: %u voices, not its 4", eng_part_active(ENG_PART_SUN));
    for (i = 0; i < 6; i++)
        eng_note_on_part(ENG_PART_PLANETS, 70 + i * 2, 90, -1, 0.5f);
    eng_note_on_part(ENG_PART_MOON, 38, 90, -1, 0);
    eng_note_on_part(ENG_PART_COMET, 76, 90, -1, 0);
    eng_note_on_part(ENG_PART_COMET, 79, 90, -1, 0);   /* legato: the same voice */
    blocks(4);
    CHECK(eng_part_active(ENG_PART_PLANETS) == 4, "PLANETS: %u voices", eng_part_active(ENG_PART_PLANETS));
    CHECK(eng_part_active(ENG_PART_MOON) == 1 && eng_part_active(ENG_PART_COMET) == 1, "MOON %u COMET %u",
          eng_part_active(ENG_PART_MOON), eng_part_active(ENG_PART_COMET));
    CHECK(eng_active() == 10, "all: %u", eng_active());
    CHECK(eng_part_meter(ENG_PART_PLANETS) > 0.01f, "planets meter %.3f", eng_part_meter(ENG_PART_PLANETS));
    blocks(400);                         /* the pad's slow swell (1.8 s) */
    CHECK(eng_part_meter(ENG_PART_SUN) > 0.01f, "sun meter %.3f", eng_part_meter(ENG_PART_SUN));
    eng_kill_part(ENG_PART_PLANETS);   /* the planets gone: SUN may borrow none (MOON, COMET hold theirs) ... */
    blocks(40);
    CHECK(eng_part_active(ENG_PART_PLANETS) == 0, "PLANETS killed: %u", eng_part_active(ENG_PART_PLANETS));
    eng_note_on_part(ENG_PART_SUN, 80, 90, -1, 0);   /* ... 4 idle, 4 owed to PLANETS: no borrowing */
    blocks(1);
    CHECK(eng_part_active(ENG_PART_SUN) == 4, "SUN borrowed: %u", eng_part_active(ENG_PART_SUN));
    eng_part_budget((const uint8_t[]){6, 2, 1, 1});
    eng_note_on_part(ENG_PART_SUN, 82, 90, -1, 0);
    eng_note_on_part(ENG_PART_SUN, 84, 90, -1, 0);
    blocks(1);
    CHECK(eng_part_active(ENG_PART_SUN) == 6, "SUN budget 6: %u", eng_part_active(ENG_PART_SUN));
    eng_note_off_part(ENG_PART_SUN, -1);
    eng_drum(ENG_DRUM_KICK, 120, 0);
    blocks(3);
    CHECK(eng_part_meter(ENG_PART_DRUMS) > 0.01f, "drum meter %.3f", eng_part_meter(ENG_PART_DRUMS));
    eng_part_budget((const uint8_t[]){4, 4, 1, 1});
    {                                    /* the single path: one sound, 10 voices, as before */
        const ws_world_t *W = ws_world(0);
        eng_params_t p = W->prm[0];
        settle();
        eng_set(&W->snd[0], &p, NB);
        for (i = 0; i < 12; i++)
            eng_note_on(40 + i * 3, 90, -1);
        for (i = 0; i < 20; i++) {
            eng_set(&W->snd[0], &p, NB);
            memset(bl, 0, sizeof bl), memset(br, 0, sizeof br);
            eng_voices(bl, br, 0, NB);
            fail |= eng_out(bl, br, lr, NB, 8388607.0f);
        }
        CHECK(eng_active() == 10, "single path: %u voices", eng_active());
        CHECK(lr[100] != 0, "single path silent");
    }
    printf(fail ? "logic: FAIL\n" : "logic: budgets, stealing, legato, meters, drums, single path ok\n");
    return fail;
}

int main(int argc, char **argv)
{
    int quick = argc > 1 && !strcmp(argv[1], "quick"), w, p, fail = 0, len;
    char path[256];
    cost_t cost;
    eng_init();
    fail |= logic_tests();
    if (!quick)
        mkdir("/tmp/orrery-sound", 0755);
    printf("world     part     rms dBFS  peak   width  centroid  >6kHz  click\n");
    for (w = 0; w < WS_NWORLD; w++) {
        meas_t m, mf;
        const char *name = ws_world((uint32_t)w)->name;
        len = compose(w, 0);
        for (p = 0; p < ENG_NPART; p++) {
            render(w, len, p, 0.5f, 0.6f, &cost);
            m = measure(0, len);
            printf("%-9s %-8s %7.1f  %5.2f  %5.2f  %7.0f  %5.1f%%  %5.2f\n", name, PART_NAME[p], m.rms_db, m.peak,
                   m.width, m.centroid, m.hi6k * 100.0, m.click);
            if (!quick) {
                snprintf(path, sizeof path, "/tmp/orrery-sound/%d-%s-%s.wav", w + 1, name, PART_NAME[p]);
                wav(path, len);
            }
            if (m.nan || cost.bad || m.rms_db < -60.0) {
                printf("  FAIL: %s %s: nan %d, resets %d, rms %.1f\n", name, PART_NAME[p], m.nan, cost.bad, m.rms_db);
                fail = 1;
            }
        }
        render(w, len, -1, 0.5f, 0.6f, &cost);
        m = measure(0, len);
        {                                /* the flare: bar 8 */
            float beat = 60.0f / BPM[w] * SR;
            int a = (int)(7 * 4 * beat), b = (int)(8 * 4 * beat);
            mf = measure(a, b);
        }
        printf("%-9s MIX      %7.1f  %5.2f  %5.2f  %7.0f  %5.1f%%   limiter %.0f samples; flare bar: rms %.1f peak %.2f\n",
               name, m.rms_db, m.peak, m.width, m.centroid, m.hi6k * 100.0, m.hot * (double)len, mf.rms_db, mf.peak);
        if (!quick) {
            snprintf(path, sizeof path, "/tmp/orrery-sound/%d-%s.wav", w + 1, name);
            wav(path, len);
        }
        if (m.nan || cost.bad || m.hot > 0.002) {
            printf("  FAIL: %s mix: nan %d, resets %d, limiter %.3f%%\n", name, m.nan, cost.bad, m.hot * 100.0);
            fail = 1;
        }
    }
    if (!quick) {                        /* the cost: v2's busiest on the single path against each world's busiest */
        cost_t lc8, lc10, mc;
        double worst = 0;
        int worst_w = 0;
        eng_cpu2(c2_run, c2_wait);
        legacy_cost(8, &lc8);
        legacy_cost(10, &lc10);
        printf("\ncost a block (us, host; critical path with the second core / one core):\n");
        printf("  v2 busiest, single path, 8 voices:  %6.1f / %6.1f\n", crit(&lc8), total(&lc8));
        printf("  v2 busiest, single path, 10 voices: %6.1f / %6.1f\n", crit(&lc10), total(&lc10));
        for (w = 0; w < WS_NWORLD; w++) {
            len = compose(w, 1);
            render(w, len, -1, 1.0f, 1.0f, &mc);
            printf("  %-9s busiest (drums, SPACE 100; %.1f voices on average): %6.1f / %6.1f  = %.2f x v2's (8)\n",
                   ws_world((uint32_t)w)->name, mc.nact / mc.blocks, crit(&mc), total(&mc), crit(&mc) / crit(&lc8));
            if (crit(&mc) > worst)
                worst = crit(&mc), worst_w = w;
        }
        {                                /* the worst case: every world with all 10 voices held */
            double wc = 0;
            int ww = 0;
            for (w = 0; w < WS_NWORLD; w++) {
                len = compose_worst(w);
                render(w, len, -1, 1.0f, 1.0f, &mc);
                printf("  %-9s worst (10 voices held, drums, riser, flare): %6.1f / %6.1f  = %.2f x v2's (10)\n",
                       ws_world((uint32_t)w)->name, crit(&mc), total(&mc), crit(&mc) / crit(&lc10));
                if (crit(&mc) > wc)
                    wc = crit(&mc), ww = w;
            }
            printf("  worst case on the device, if v2's 60%% was 10 voices: %s %.0f%%; if 8: %.0f%%\n",
                   ws_world((uint32_t)ww)->name, 60.0 * wc / crit(&lc10), 60.0 * wc / crit(&lc8));
        }
        printf("  estimate on the device (v2's busiest measured 60%%): %s %.0f%% (vs 8 voices), %.0f%% (vs 10)\n",
               ws_world((uint32_t)worst_w)->name, 60.0 * worst / crit(&lc8), 60.0 * worst / crit(&lc10));
        eng_cpu2(0, 0);
    }
    printf(fail ? "FAIL\n" : "PASS\n");
    return fail;
}
