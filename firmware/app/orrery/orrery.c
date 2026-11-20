/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * ORRERY: the composer (see orrery.h; the worlds' data in worlds.c).
 *
 * The clock runs at 96 PPQN (a 16th = 24 ticks, a bar = 384, always 4/4). Each tick: at a bar, the form, the
 * harmony and the orchestration move; at each 16th, the drums, the moon (bass) and the comet (melody) play their
 * step; every tick the planets turn and sing as they pass their beads. Events are queued with their sample time
 * (humanised: swing and small delays) and popped per block.
 *
 * Statics are all prefixed o_ / O_ (app.c may build this file into its unity build).
 */
#include "orr_int.h"
#include <math.h>

#define O_TPS    24u            /* ticks per 16th */
#define O_TPB    96u            /* ticks per beat */
#define O_TPBAR  384u           /* ticks per bar */
#define O_NQ     64             /* event slots (ORR_QUEUE is the public ceiling) */
#define O_PI     3.14159265f
#define O_TWO_PI 6.28318531f
#define O_NOKEY  255u

/* ---- state ---- */
typedef struct {
    int32_t due, gate;          /* samples from the current block's start; gate samples */
    int8_t  pan;                /* x127 */
    uint8_t kind, part, note, vel, drum, flags, value;
} o_pend_t;

typedef struct {
    uint8_t root, bass;         /* pitch classes */
    uint8_t fam, lvl, alt, sus;
    uint8_t n;                  /* intervals */
    int8_t  iv[6];              /* stacked intervals above the root (0, 3rd, 5th, 7th, 9th ...) */
    uint16_t mask;              /* pitch classes */
    const char *suffix;
} o_chord_t;

typedef struct {
    uint8_t on;                 /* wanted in the music */
    uint8_t steps, stick;       /* orbit: steps of stick ticks */
    uint8_t nb;                 /* beads */
    uint32_t mask;              /* the steps with a bead */
    uint8_t rule, gatep, last, colour;
    int8_t  walk[ORR_MAX_BEADS];
    float   presence, glow, bglow[ORR_MAX_BEADS];
    float   off, warp;          /* ticks: ALIGN's pull toward the conjunction */
    int32_t prev;               /* position (ticks into the orbit) at the last tick */
    float   cfg_e;              /* the energy it was configured at */
} o_planet_t;

static struct {
    orr_params_t p;
    const orr_world_t *W;
    uint8_t  world, world_next;
    uint32_t r1, r2;            /* xorshift32: composition, humanisation */
    uint32_t samples, tick, last_n;
    float    spt, next_tick;    /* samples per tick; samples to the next tick from the block's start */
    int32_t  toff;              /* the current tick's sample in the block */
    o_pend_t q[O_NQ];
    uint8_t  nq;
    /* harmony */
    uint8_t  pcycles;
    uint8_t  key, key_pending, prog, pidx, bars_left, chord_bars, next_root, next_ok, force_i, last_flare;
    o_chord_t ch;
    uint8_t  sun[4], nsun, sun_out[4];  /* the pad's voicing, and the notes sounding (with the octave then) */
    int8_t   sun_oct;
    uint8_t  sun_tmp[4];
    char     name[2][12];
    uint8_t  name_i;
    float    sun_bloom;
    uint32_t chord_count;
    /* form */
    uint8_t  sec, sec_len, sec_bar, plan_n, plan_i;
    uint8_t  plan[4], plan_len[4];
    float    se;                /* the section's energy */
    uint32_t conj_bar, runup_tick, flare_tick;
    uint8_t  runup, runup_bars, align_req, nflare, ml, dl;
    float    flare, tension;
    uint32_t pulse_at;                  /* external clock: the block its last new pulse came in, pulses since */
    uint16_t pulse_n;
    uint8_t  pulse_seen;
    float    ext_spt;
    /* planets, moon */
    o_planet_t pl[ORR_MAX_PLANETS];
    float    moon_glow;
    uint8_t  moon_note;
    uint8_t  tick_notes[ORR_MAX_PLANETS], tick_nn;   /* the planets' notes this tick */
} S;

/* ---- small helpers ---- */
static uint32_t o_r1(void) { uint32_t x = S.r1; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return S.r1 = x; }
static uint32_t o_r2(void) { uint32_t x = S.r2; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return S.r2 = x; }
static float o_f1(void) { return (float)(o_r1() >> 8) * (1.0f / 16777216.0f); }
static float o_f2(void) { return (float)(o_r2() >> 8) * (1.0f / 16777216.0f); }
static uint32_t o_n1(uint32_t n) { return n ? o_r1() % n : 0u; }
static float o_clamp(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static int32_t o_iclamp(int32_t x, int32_t a, int32_t b) { return x < a ? a : x > b ? b : x; }
static uint32_t o_pc(int32_t x) { return (uint32_t)(((x % 12) + 12) % 12); }
static uint32_t o_popc(uint32_t m) { uint32_t n = 0; while (m) { m &= m - 1u; n++; } return n; }
static uint32_t o_bar(void) { return S.tick / O_TPBAR; }
static uint32_t o_tib(void) { return S.tick % O_TPBAR; }
static int32_t o_ticks(float t) { return (int32_t)(t * S.spt); }

/* ---- the event queue ---- */
static void o_push(uint8_t kind, uint8_t part, int32_t note, int32_t vel, int32_t gate, float pan, int32_t delay,
                   uint8_t flags, uint8_t drum, uint8_t value)
{
    o_pend_t *e;
    if (kind == ORR_EV_NOTE) {
        if (part != ORR_DRUMS) {
            while (note > 108)
                note -= 12;
            while (note < 24)
                note += 12;
        }
        if (gate != ORR_HELD && gate < 64)
            gate = 64;
    }
    if (S.nq >= O_NQ) {                  /* full: an OFF or the pad must not be lost: a later planet / drum goes */
        int i, worst = -1;
        if (kind != ORR_EV_OFF && part != ORR_SUN)
            return;
        for (i = 0; i < O_NQ; i++)
            if (S.q[i].kind != ORR_EV_OFF && S.q[i].part != ORR_SUN && (worst < 0 || S.q[i].due > S.q[worst].due))
                worst = i;
        if (worst < 0)
            return;
        e = &S.q[worst];
    } else
        e = &S.q[S.nq++];
    e->due = S.toff + (delay > 0 ? delay : 0);
    e->gate = gate;
    e->pan = (int8_t)(o_clamp(pan, -1.0f, 1.0f) * 127.0f);
    e->kind = kind;
    e->part = part;
    e->note = (uint8_t)o_iclamp(note, 0, 127);
    e->vel = (uint8_t)o_iclamp(vel, 1, 127);
    e->drum = drum;
    e->flags = flags;
    e->value = value;
}
static void o_note(uint8_t part, int32_t note, int32_t vel, int32_t gate, float pan, int32_t delay, uint8_t flags)
{
    o_push(ORR_EV_NOTE, part, note, vel, gate, pan, delay, flags, 0, 0);
}
static void o_off(uint8_t part, int32_t note, int32_t delay)
{
    int i;
    int32_t n = note;
    while (n > 108)
        n -= 12;
    while (n < 24)
        n += 12;
    for (i = 0; i < S.nq; i++)            /* its note-on not out yet: then neither goes out */
        if (S.q[i].kind == ORR_EV_NOTE && S.q[i].part == part && S.q[i].note == n && S.q[i].gate == ORR_HELD) {
            S.q[i] = S.q[--S.nq];
            return;
        }
    o_push(ORR_EV_OFF, part, note, 1, 0, 0.0f, delay, 0, 0, 0);
}
static void o_info(uint8_t kind, uint8_t value) { o_push(kind, ORR_SUN, 0, 1, 0, 0.0f, 0, 0, 0, value); }
static void o_drum(uint8_t id, int32_t vel, float pan, int32_t delay, uint8_t flags)
{
    o_push(ORR_EV_DRUM, ORR_DRUMS, 0, vel, 0, pan, delay, flags, id, 0);
}

/* ---- names ---- */
static const char *const O_SHARP[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const O_FLAT[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
static const char *const O_SEC[ORR_NSEC] = {"DAWN", "DRIFT", "ORBIT", "ASCENT", "ZENITH", "AFTERGLOW"};

/* a pitch class's name in the current key: the key's parent major scale spelt its way, anything else flat */
static const char *o_pcname(uint32_t pc)
{
    static const uint8_t MAJ[7] = {0, 2, 4, 5, 7, 9, 11};
    const orr_world_t *W = S.W;
    uint32_t r, k, parent = 99u;
    for (r = 0; r < W->nscale && parent == 99u; r++) {   /* the rotation of the mode that is a major scale */
        for (k = 0; k < 7u; k++)
            if (W->nscale != 7u || o_pc(W->scale[(r + k) % 7u] - W->scale[r]) != MAJ[k])
                break;
        if (k == 7u)
            parent = o_pc(S.key + W->scale[r]);
    }
    if (parent == 99u)
        parent = S.key;
    for (k = 0; k < 7u; k++)
        if (o_pc((int32_t)parent + MAJ[k]) == pc) {
            int flat = parent == 5u || parent == 10u || parent == 3u || parent == 8u || parent == 1u || parent == 6u;
            return flat ? O_FLAT[pc] : O_SHARP[pc];
        }
    return O_FLAT[pc];
}
static void o_name_chord(void)
{
    char *d = S.name[S.name_i ^ 1u];
    const char *s;
    uint32_t i = 0;
    for (s = o_pcname(S.ch.root); *s && i < 11u; s++)
        d[i++] = *s;
    {
        const char *sus = "sus4";
        uint32_t k;
        for (k = 0; k < S.ch.n; k++)
            if (S.ch.iv[k] == 10 || S.ch.iv[k] == 11)
                sus = S.ch.iv[k] == 10 ? "7sus4" : "maj7sus4";
        s = S.ch.sus ? sus : S.ch.suffix;
    }
    for (; *s && i < 11u; s++)
        d[i++] = *s;
    if (S.ch.bass != S.ch.root && i < 9u) {
        d[i++] = '/';
        for (s = o_pcname(S.ch.bass); *s && i < 11u; s++)
            d[i++] = *s;
    }
    d[i] = 0;
    S.name_i ^= 1u;
}

/* ---- harmony: colours ----
 * Each family has four colour levels (TENSION picks one, with a little chance either way), each in two flavours
 * (the world or the chord picks: add9 instead of maj7, 6/9 instead of maj9, 7b9 instead of 13 ...). */
typedef struct {
    int8_t iv[6];
    uint8_t n;
    const char *nm;
} o_col_t;
static const o_col_t O_COL[NFAM][4][2] = {
    {{{{0, 4, 7}, 3, ""}, {{0, 4, 7}, 3, ""}},                                   /* MAJ */
     {{{0, 4, 7, 11}, 4, "maj7"}, {{0, 4, 7, 14}, 4, "add9"}},
     {{{0, 4, 7, 11, 14}, 5, "maj9"}, {{0, 4, 7, 9, 14}, 5, "6/9"}},
     {{{0, 4, 7, 11, 14, 18}, 6, "maj9#11"}, {{0, 4, 7, 11, 18}, 5, "maj7#11"}}},
    {{{{0, 3, 7}, 3, "m"}, {{0, 3, 7}, 3, "m"}},                                 /* MIN */
     {{{0, 3, 7, 10}, 4, "m7"}, {{0, 3, 7, 14}, 4, "madd9"}},
     {{{0, 3, 7, 10, 14}, 5, "m9"}, {{0, 3, 7, 9, 14}, 5, "m6/9"}},
     {{{0, 3, 7, 10, 14, 17}, 6, "m11"}, {{0, 3, 10, 14, 17}, 5, "m11"}}},
    {{{{0, 4, 7}, 3, ""}, {{0, 4, 7}, 3, ""}},                                   /* DOM */
     {{{0, 4, 7, 10}, 4, "7"}, {{0, 5, 7, 10}, 4, "7sus4"}},
     {{{0, 4, 7, 10, 14}, 5, "9"}, {{0, 5, 7, 10, 14}, 5, "9sus4"}},
     {{{0, 4, 10, 14, 21}, 5, "13"}, {{0, 4, 7, 10, 13}, 5, "7b9"}}},
    {{{{0, 7, 14}, 3, "sus2"}, {{0, 7, 14}, 3, "sus2"}},                         /* SUS2 */
     {{{0, 7, 14}, 3, "sus2"}, {{0, 7, 11, 14}, 4, "maj9"}},
     {{{0, 5, 7, 10, 14}, 5, "9sus4"}, {{0, 7, 11, 14}, 4, "maj9"}},
     {{{0, 5, 7, 10, 14}, 5, "9sus4"}, {{0, 7, 11, 14, 18}, 5, "maj9#11"}}},
    {{{{0, 5, 7}, 3, "sus4"}, {{0, 5, 7}, 3, "sus4"}},                           /* SUS4 */
     {{{0, 5, 7, 10}, 4, "7sus4"}, {{0, 5, 7, 10}, 4, "7sus4"}},
     {{{0, 5, 7, 10, 14}, 5, "9sus4"}, {{0, 5, 7, 10, 14}, 5, "9sus4"}},
     {{{0, 5, 10, 14, 21}, 5, "13sus4"}, {{0, 5, 7, 10, 14}, 5, "9sus4"}}},
    {{{{0, 3, 6}, 3, "dim"}, {{0, 3, 6}, 3, "dim"}},                             /* DIM */
     {{{0, 3, 6, 10}, 4, "m7b5"}, {{0, 3, 6, 9}, 4, "dim7"}},
     {{{0, 3, 6, 10}, 4, "m7b5"}, {{0, 3, 6, 9}, 4, "dim7"}},
     {{{0, 3, 6, 9}, 4, "dim7"}, {{0, 3, 6, 10, 17}, 5, "m11b5"}}},
    {{{{0, 4, 8}, 3, "aug"}, {{0, 4, 8}, 3, "aug"}},                             /* AUG */
     {{{0, 4, 8, 10}, 4, "7#5"}, {{0, 4, 8, 11}, 4, "maj7#5"}},
     {{{0, 4, 8, 10, 14}, 5, "9#5"}, {{0, 4, 8, 11, 14}, 5, "maj9#5"}},
     {{{0, 4, 8, 10, 14, 18}, 6, "9#5"}, {{0, 4, 8, 11, 14, 18}, 6, "maj9#5"}}},
    {{{{0, 5, 10}, 3, "7sus4"}, {{0, 5, 10}, 3, "7sus4"}},                       /* QRT (stacked fourths) */
     {{{0, 5, 10, 15}, 4, "m11"}, {{0, 5, 10, 14}, 4, "9sus4"}},
     {{{0, 5, 10, 15, 19}, 5, "m11"}, {{0, 5, 10, 14, 19}, 5, "9sus4"}},
     {{{0, 5, 10, 15, 19, 26}, 6, "m11"}, {{0, 5, 10, 14, 19, 21}, 6, "13sus4"}}},
    {{{{0, 3, 7}, 3, "m"}, {{0, 3, 7}, 3, "m"}},                                 /* MMAJ (harmonic minor tonic) */
     {{{0, 3, 7, 11}, 4, "m(maj7)"}, {{0, 3, 7, 14}, 4, "madd9"}},
     {{{0, 3, 7, 11, 14}, 5, "m(maj9)"}, {{0, 3, 7, 11, 14}, 5, "m(maj9)"}},
     {{{0, 3, 7, 11, 14}, 5, "m(maj9)"}, {{0, 3, 7, 11, 14}, 5, "m(maj9)"}}},
    {{{{0, 3, 6}, 3, "dim"}, {{0, 3, 6}, 3, "dim"}},                             /* HDIM */
     {{{0, 3, 6, 10}, 4, "m7b5"}, {{0, 3, 6, 10}, 4, "m7b5"}},
     {{{0, 3, 6, 10, 17}, 5, "m11b5"}, {{0, 3, 6, 10}, 4, "m7b5"}},
     {{{0, 3, 6, 10, 17}, 5, "m11b5"}, {{0, 3, 6, 10, 17}, 5, "m11b5"}}},
};

/* every 4-voice ordering, for the pad's voice leading */
static const uint8_t O_PERM[24][4] = {
    {0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 1, 3}, {0, 2, 3, 1}, {0, 3, 1, 2}, {0, 3, 2, 1},
    {1, 0, 2, 3}, {1, 0, 3, 2}, {1, 2, 0, 3}, {1, 2, 3, 0}, {1, 3, 0, 2}, {1, 3, 2, 0},
    {2, 0, 1, 3}, {2, 0, 3, 1}, {2, 1, 0, 3}, {2, 1, 3, 0}, {2, 3, 0, 1}, {2, 3, 1, 0},
    {3, 0, 1, 2}, {3, 0, 2, 1}, {3, 1, 0, 2}, {3, 1, 2, 0}, {3, 2, 0, 1}, {3, 2, 1, 0}};

/* the pad's voicing priority of an interval: the 3rd (or the sus note) first, then the 7th, the colour, the 5th,
 * the root last (the moon has it) */
static uint32_t o_vpri(const o_chord_t *c, int32_t iv)
{
    uint32_t pc = o_pc(iv);
    if (pc == 0u)
        return 4u;
    if (iv < 12 && (pc == 3u || pc == 4u || ((c->fam == FAM_SUS4 || c->fam == FAM_QRT || c->sus) && pc == 5u) ||
                    (c->fam == FAM_SUS2 && pc == 2u)))
        return 0u;
    if (iv < 12 && (pc == 10u || pc == 11u || (pc == 9u && c->fam == FAM_DIM)))
        return 1u;
    if (iv < 12 && (pc == 7u || pc == 6u || pc == 8u))
        return 3u;
    return 2u;
}

/* the pad's next voicing: 4 notes, each moving as little as it can (common tones stay), in 50..77, no clusters */
static void o_voice(const o_chord_t *c, uint8_t out[4])
{
    int32_t pcs[4], prev[4], best = 0x7FFFFFFF, i, j, k, np = 0, pass;
    for (pass = 0; pass < 5 && np < 4; pass++)       /* by priority */
        for (i = 0; i < c->n && np < 4; i++)
            if (o_vpri(c, c->iv[i]) == (uint32_t)pass) {
                int32_t pc = (int32_t)o_pc(c->root + c->iv[i]), dup = 0;
                for (j = 0; j < np; j++)
                    dup |= pcs[j] == pc;
                if (!dup)
                    pcs[np++] = pc;
            }
    for (i = 0; np < 4; i++)                         /* a triad: double the root, then the 3rd */
        pcs[np++] = i == 0 ? (int32_t)c->root : pcs[0];
    for (i = 0; i < 4; i++)
        prev[i] = S.nsun == 4u ? S.sun[i] : 55 + 4 * i;
    for (k = 0; k < 24; k++) {
        int32_t n[4], cost = 0, sum = 0;
        for (i = 0; i < 4; i++) {
            int32_t up = prev[i] + (int32_t)o_pc(pcs[O_PERM[k][i]] - prev[i]), dn = up - 12;
            n[i] = (up - prev[i] < prev[i] - dn) ? up : dn;
            cost += 2 * (n[i] > prev[i] ? n[i] - prev[i] : prev[i] - n[i]);
            if (n[i] < 50)
                cost += 8 * (50 - n[i]);
            if (n[i] > 77)
                cost += 8 * (n[i] - 77);
            sum += n[i];
        }
        for (i = 0; i < 4; i++)
            for (j = i + 1; j < 4; j++) {
                int32_t d = n[i] > n[j] ? n[i] - n[j] : n[j] - n[i];
                if (d == 0)
                    cost += 60;
                else if (d == 1)
                    cost += 7;
                else if (d == 2 && (n[i] < 57 || n[j] < 57))
                    cost += 4;
            }
        cost += (sum > 252 ? sum - 252 : 252 - sum) / 2;   /* stay near the middle (mean ~63) */
        if (cost < best) {
            best = cost;
            for (i = 0; i < 4; i++)
                out[i] = (uint8_t)n[i];
        }
    }
    for (i = 0; i < 3; i++)                          /* low to high */
        for (j = 0; j < 3 - i; j++)
            if (out[j] > out[j + 1]) {
                uint8_t t = out[j];
                out[j] = out[j + 1];
                out[j + 1] = t;
            }
}

static int32_t o_oct(void) { return 12 * (int32_t)S.p.octave; }

/* the pad to the current chord: the voices that change release, the new ones start (held); restrike = all again */
static void o_sun_update(int restrike, int32_t vel_add, uint8_t flags)
{
    uint8_t nv[4];
    uint32_t i, j;
    int32_t vel = (int32_t)((float)S.W->sun_vel * (0.8f + 0.45f * S.se)) + vel_add;
    o_voice(&S.ch, nv);
    if (S.nsun && S.sun_oct != S.p.octave)
        restrike = 1;                    /* OCT moved: all of it again, where it is now */
    for (i = 0; i < S.nsun; i++) {
        int keep = !restrike;
        for (j = 0; j < 4u && keep; j++)
            if (nv[j] == S.sun[i])
                break;
        if (!keep || j == 4u)
            o_off(ORR_SUN, S.sun_out[i], 0);
    }
    for (j = 0; j < 4u; j++) {
        int had = 0;
        for (i = 0; i < S.nsun && !restrike; i++)
            had |= nv[j] == S.sun[i];
        if (!had)
            o_note(ORR_SUN, nv[j] + o_oct(), vel - 4 * (int32_t)j + (int32_t)(o_r2() % 7u), ORR_HELD,
                   -0.5f + 0.333f * (float)j, (int32_t)(o_r2() % 400u) + (int32_t)j * 90, flags);
    }
    for (j = 0; j < 4u; j++) {
        int32_t o = nv[j] + o_oct();
        uint32_t same = 4u;
        for (i = 0; i < S.nsun && !restrike; i++)
            if (nv[j] == S.sun[i])
                same = i;
        if (same < 4u)
            o = S.sun_out[same];
        else
            while (o > 108)
                o -= 12;
        S.sun_tmp[j] = (uint8_t)o;
    }
    for (j = 0; j < 4u; j++) {
        S.sun[j] = nv[j];
        S.sun_out[j] = S.sun_tmp[j];
    }
    S.nsun = 4;
    S.sun_oct = S.p.octave;
}

/* make the chord: c relative to the key; colour from TENSION (+bonus) */
static void o_set_chord(const orr_chord_t *c, int32_t bonus, int restrike, int32_t vel_add, uint8_t flags)
{
    const orr_world_t *W = S.W;
    uint32_t fam = CF_FAM(c->fam), alt, i;
    int32_t lvl = (int32_t)(S.p.tension * 3.3f + (o_f1() - 0.5f) * 0.9f) + bonus;
    const o_col_t *col;
    if ((c->fam & CF_MIN1) && lvl < 1)
        lvl = 1;
    lvl = o_iclamp(lvl, 0, 3);
    alt = (c->fam & CF_ALT) ? 1u : o_f1() < 0.25f;
    if (fam == FAM_MAJ) {
        if (lvl == 1 && (W->colour & WC_ADD9))
            alt = o_f1() < 0.6f;
        if (lvl == 2 && (W->colour & WC_69))
            alt = o_f1() < 0.5f;
        if (lvl >= 2 && (W->colour & WC_S11) && o_f1() < 0.5f)
            lvl = 3;
    } else if (fam == FAM_DOM && lvl == 3)
        alt = (W->colour & WC_B9) ? 1u : alt;
    if (fam == FAM_MAJ && lvl == 0 && (W->colour & WC_SUS) && o_f1() < 0.2f)
        fam = FAM_SUS2;
    col = &O_COL[fam][lvl][alt];
    S.ch.root = (uint8_t)o_pc(S.key + c->root);
    S.ch.bass = c->bass == NOB ? S.ch.root : (uint8_t)o_pc(S.key + c->bass);
    S.ch.fam = (uint8_t)fam;
    S.ch.lvl = (uint8_t)lvl;
    S.ch.alt = (uint8_t)alt;
    S.ch.n = col->n;
    S.ch.suffix = col->nm;
    S.ch.sus = (c->fam & CF_SUSRES) && (fam == FAM_MAJ || fam == FAM_DOM);
    S.ch.mask = 0;
    for (i = 0; i < col->n; i++) {
        S.ch.iv[i] = (int8_t)(S.ch.sus && o_pc(col->iv[i]) == 4u && col->iv[i] < 12 ? 5 : col->iv[i]);
        S.ch.mask |= (uint16_t)(1u << o_pc(S.ch.root + S.ch.iv[i]));
    }
    o_name_chord();
    o_sun_update(restrike, vel_add, flags);
    o_info(ORR_EV_CHORD, S.ch.root);
    S.sun_bloom = 1.0f;
    S.chord_count++;
}

/* the suspension falls: the 4th to the 3rd (beat 3 of the chord's first bar) */
static void o_sus_resolve(void)
{
    uint32_t i;
    S.ch.sus = 0;
    S.ch.mask = 0;
    for (i = 0; i < S.ch.n; i++) {
        if (S.ch.iv[i] == 5)
            S.ch.iv[i] = 4;
        S.ch.mask |= (uint16_t)(1u << o_pc(S.ch.root + S.ch.iv[i]));
    }
    o_name_chord();
    o_sun_update(0, -6, 0);
}

/* ---- the progression ---- */
static const orr_chord_t *o_prog_chord(uint32_t idx)
{
    return &S.W->prog[S.prog % ORR_NPROG][idx % S.W->plen[S.prog % ORR_NPROG]];
}
/* a slow progression (two long chords: a pedal) only where the music is quiet */
static int o_prog_ok(uint32_t p)
{
    uint32_t i, bars = 0;
    for (i = 0; i < S.W->plen[p]; i++)
        bars += S.W->prog[p][i].bars;
    return S.W->plen[p] > 2u || bars < 8u || S.sec == ORR_SEC_DAWN || S.sec == ORR_SEC_DRIFT || S.sec == ORR_SEC_AFTERGLOW;
}
static void o_pick_prog(void)
{
    uint32_t p = S.prog, tries;
    for (tries = 0; tries < 8u; tries++) {
        p = o_n1(ORR_NPROG);
        if (p != S.prog && o_prog_ok(p))
            break;
    }
    S.prog = (uint8_t)p;
    S.pidx = 0;
    S.pcycles = 0;
}
/* the next chord of the progression (TENSION may borrow, or put an applied dominant before it) */
static void o_next_chord(void)
{
    orr_chord_t c;
    float t = S.p.tension;
    if (S.key_pending != O_NOKEY) {      /* a tapped key centre: the next change lands on its tonic */
        S.key = S.key_pending;
        S.key_pending = O_NOKEY;
        S.pidx = 0;
    }
    if (S.runup && S.force_i < 2u) {     /* a conjunction coming: the world's approach chords */
        c = S.W->approach[S.force_i++];
        c.bars = (uint8_t)(S.runup_bars > 2u ? S.runup_bars / 2u : 1u);
    } else {
        c = *o_prog_chord(S.pidx);
        S.pidx = (uint8_t)((S.pidx + 1u) % S.W->plen[S.prog]);
        if (S.pidx == 0u && ++S.pcycles >= 2u + (S.W->plen[S.prog] <= 2u ? 0u : 1u))
            o_pick_prog();                /* two or three rounds of one progression, then another */
        if (t > 0.6f && c.root != 0 && o_f1() < (t - 0.6f) * 1.4f) {   /* a borrowed / chromatic chord */
            uint8_t bars = c.bars;
            c = S.W->borrow[o_n1(3)];
            c.bars = bars;
        }
    }
    S.bars_left = S.chord_bars = c.bars ? c.bars : 1u;
    S.next_ok = 0;
    o_set_chord(&c, 0, 0, 0, 0);
}
/* the last bar of a long chord: at higher TENSION it may turn into the next chord's own dominant (V7/x, or its
 * tritone substitute) */
static void o_applied_dominant(void)
{
    const orr_chord_t *nx;
    orr_chord_t c;
    float t = S.p.tension;
    if (S.runup || S.chord_bars < 2u || t < 0.35f || o_f1() > (t - 0.25f) * 0.5f)
        return;
    nx = o_prog_chord(S.pidx);
    if (nx->root == S.W->prog[S.prog][(S.pidx + S.W->plen[S.prog] - 1u) % S.W->plen[S.prog]].root)
        return;
    c.root = (int8_t)o_pc(nx->root + (t > 0.8f && o_f1() < 0.4f ? 1 : 7));
    c.fam = FAM_DOM | CF_MIN1;
    c.bass = NOB;
    c.bars = 1;
    o_set_chord(&c, 0, 0, -4, 0);
}

/* ---- planets ----
 * Orbits as (steps, ticks a step): 16 x 24 = a bar of 16ths; 12 x 24 = 3/4 against the bar; 16 x 16 = 2/3 bar of
 * triplet 16ths; 32 x 16 = 4/3 bars ... MOTION picks the table row; each planet one of two. */
static const uint8_t O_ORBIT[4][ORR_MAX_PLANETS][2][2] = {
    {{{16, 24}, {8, 24}}, {{16, 24}, {32, 24}}, {{32, 24}, {16, 24}}, {{16, 48}, {32, 24}}, {{16, 48}, {8, 48}}},
    {{{12, 24}, {16, 24}}, {{16, 24}, {24, 24}}, {{24, 24}, {12, 24}}, {{32, 24}, {16, 48}}, {{12, 48}, {16, 48}}},
    {{{12, 24}, {10, 24}}, {{20, 24}, {16, 24}}, {{16, 16}, {24, 16}}, {{20, 24}, {28, 24}}, {{10, 48}, {12, 48}}},
    {{{14, 24}, {11, 24}}, {{20, 24}, {13, 24}}, {{16, 16}, {32, 16}}, {{28, 24}, {18, 24}}, {{7, 48}, {9, 48}}}};

static int32_t o_conj_tick(void) { return (int32_t)(S.conj_bar * O_TPBAR); }
static int32_t o_ppos(const o_planet_t *pl)    /* ticks into the orbit (0 at the conjunction) */
{
    int32_t per = (int32_t)pl->steps * pl->stick;
    int32_t x = ((int32_t)S.tick - o_conj_tick() + (int32_t)floorf(pl->off)) % per;
    return x < 0 ? x + per : x;
}
static void o_planet_cfg(uint32_t k, int keep_orbit)
{
    o_planet_t *pl = &S.pl[k];
    uint32_t s, nb, rot, j;
    float d;
    if (!keep_orbit) {
        const uint8_t *o = O_ORBIT[S.ml][k][o_n1(2)];
        pl->steps = o[0];
        pl->stick = o[1];
        pl->off = pl->warp = 0.0f;
    }
    d = (0.2f + 0.42f * S.se + (k == 0 ? 0.1f : 0.0f) - 0.05f * (float)k) * (float)S.W->pdens * 0.01f;
    nb = (uint32_t)o_iclamp((int32_t)((float)pl->steps * d + 0.5f), 2, pl->steps < ORR_MAX_BEADS ? pl->steps : ORR_MAX_BEADS);
    pl->nb = (uint8_t)nb;
    pl->mask = 0;
    for (s = 0; s < pl->steps; s++)      /* evenly spread (Euclid), a bead on step 0 */
        if ((s * nb) % pl->steps < nb)
            pl->mask |= 1u << s;
    rot = o_n1(nb);                       /* turn it to start on another bead (still one on step 0) */
    for (s = 0, j = 0; s < pl->steps; s++)
        if ((pl->mask >> s & 1u) && j++ == rot)
            break;
    if (s && s < pl->steps)
        pl->mask = ((pl->mask >> s) | (pl->mask << (pl->steps - s))) & ((pl->steps >= 32u ? 0u : 1u << pl->steps) - 1u);
    pl->mask |= 1u;
    pl->nb = (uint8_t)o_popc(pl->mask);
    pl->rule = o_f1() < 0.25f ? (uint8_t)o_n1(NRULE) : S.W->rule[k];
    pl->gatep = S.W->pgate[k];
    pl->walk[0] = 0;
    for (j = 1; j < ORR_MAX_BEADS; j++) {
        static const int8_t STEP[6] = {1, 1, -1, 2, -1, -2};
        pl->walk[j] = (int8_t)o_iclamp(pl->walk[j - 1] + STEP[o_n1(6)], 0, 5);
    }
    pl->colour = (uint8_t)((k + S.world) & 7u);
    pl->cfg_e = S.se;
    pl->prev = o_ppos(pl);
}
/* the tone index the bead j (of nb) asks for, by the planet's rule */
static int32_t o_rule_idx(const o_planet_t *pl, uint32_t j, uint32_t n)
{
    uint32_t nb = pl->nb;
    switch (pl->rule) {
    case R_DOWN: return (int32_t)(nb - 1u - j);
    case R_PEND: { uint32_t m = nb > 2u ? 2u * (nb - 1u) : 2u, x = j % m; return (int32_t)(x < nb ? x : m - x); }
    case R_WALK: return pl->walk[j % ORR_MAX_BEADS];
    case R_OCT: return (int32_t)((j / 2u) % n + (j & 1u) * n);
    case R_BROKEN: return (int32_t)(j / 2u + (j & 1u) * 2u);
    default: return (int32_t)j;
    }
}
/* the chord tone idx (0 = the root, then up the stacked intervals, then an octave higher) in a register */
static int32_t o_tone(int32_t reg, int32_t idx)
{
    int32_t n = S.ch.n, root = reg + (int32_t)o_pc((int32_t)S.ch.root - reg);
    if (root > reg + 6)
        root -= 12;
    if (idx < 0)
        idx = 0;
    idx %= 2 * n;
    return root + S.ch.iv[idx % n] + 12 * (idx / n);
}
static float o_swing(void)                /* the off 16ths' lateness, samples */
{
    return (float)S.W->swing * 0.01f * (float)O_TPS * S.spt;
}
static int32_t o_human(void) { return (int32_t)(o_f2() * (float)S.W->human * 0.0001f * ORR_SR); }

static int32_t o_planet_note(uint32_t k, uint32_t j);   /* (the canon may override: below) */

static void o_planet_fire(uint32_t k, uint32_t s)
{
    o_planet_t *pl = &S.pl[k];
    uint32_t j = o_popc(pl->mask & ((1u << s) - 1u));
    int32_t note, vel, gate, delay;
    float ang = O_TWO_PI * (float)s / (float)pl->steps, rad = 0.3f + 0.17f * (float)k;
    if (pl->presence < 0.04f)
        return;
    note = o_planet_note(k, j);
    while (note > 88 + o_oct())           /* sparkle, not a whistle */
        note -= 12;
    delay = o_human();
    {                                     /* another planet sang this very note on this tick: just glow */
        uint32_t i;
        for (i = 0; i < S.tick_nn; i++)
            if (S.tick_notes[i] == (uint8_t)note) {
                pl->glow = 1.0f;
                if (j < ORR_MAX_BEADS)
                    pl->bglow[j] = 1.0f;
                return;
            }
        if (S.tick_nn < ORR_MAX_PLANETS)
            S.tick_notes[S.tick_nn++] = (uint8_t)note;
    }
    vel = 58 + (int32_t)(34.0f * S.se) + (j == 0 ? 16 : (s % 4u == 0u ? 7 : 0)) + (int32_t)(o_r2() % 13u) - 6;
    if (o_f2() < 0.12f)
        vel -= 22;                       /* a ghost */
    if (S.runup)
        vel += (int32_t)(18.0f * S.tension);
    vel = (int32_t)((float)vel * (0.35f + 0.65f * pl->presence));
    gate = o_ticks((float)pl->stick * (float)pl->gatep * 0.01f * (0.8f + 0.4f * o_f2()));
    if (pl->stick == O_TPS && (S.tick % (2u * O_TPS)) == O_TPS)
        delay += (int32_t)o_swing();
    o_note(ORR_PLANETS, note, vel, gate, cosf(ang) * (0.25f + 0.55f * rad), delay, j == 0 ? ORR_F_ACCENT : 0);
    if (S.runup && k < 2u && S.conj_bar - o_bar() <= 1u)   /* the last bar: ratchets an octave up */
        o_note(ORR_PLANETS, note + 12, vel - 18, gate / 2, -cosf(ang) * 0.5f, delay + o_ticks((float)pl->stick * 0.5f), 0);
    pl->glow = 1.0f;
    if (j < ORR_MAX_BEADS)
        pl->bglow[j] = 1.0f;
    pl->last = (uint8_t)o_iclamp(note, 0, 127);
}
static void o_planets_tick(void)
{
    uint32_t k;
    float fade = 1.0f / (2.0f * (float)O_TPBAR);   /* two bars in or out */
    for (k = 0; k < ORR_MAX_PLANETS; k++) {
        o_planet_t *pl = &S.pl[k];
        int32_t per = (int32_t)pl->steps * pl->stick, pos, d, x;
        pl->presence = o_clamp(pl->presence + (pl->on ? fade : -fade), 0.0f, 1.0f);
        if (pl->warp != 0.0f)
            pl->off += pl->warp;
        pos = o_ppos(pl);
        d = pos - pl->prev;
        if (d < 0)
            d += per;
        if (d > 0 && d < 4) {             /* the positions passed since the last tick (1; 0..3 under ALIGN's pull) */
            for (x = 1; x <= d; x++) {
                int32_t at = (pl->prev + x) % per;
                if (at % pl->stick == 0 && (pl->mask >> (at / pl->stick) & 1u))
                    o_planet_fire(k, (uint32_t)(at / pl->stick));
            }
        }
        pl->prev = pos;
    }
}

static int o_keys_hold(void);            /* 1: the player holds a chord: the harmony stays */

/* ---- the moon (bass) ---- */
static int32_t o_bass_note(uint32_t pc)
{
    int32_t lo = S.W->moon_reg, n = lo + (int32_t)o_pc((int32_t)pc - lo);
    return n + o_oct();
}
static uint32_t o_fifth(void)
{
    uint32_t i;
    for (i = 0; i < S.ch.n; i++) {
        uint32_t pc = o_pc(S.ch.iv[i]);
        if (S.ch.iv[i] < 12 && (pc == 6u || pc == 7u || pc == 8u))
            return pc;
    }
    return 7u;
}
static void o_moon_step(uint32_t step)
{
    const char *pat;
    uint32_t lvl = S.se < 0.38f ? 0u : S.se < 0.66f ? 1u : 2u, len = 0, hold = 1, i;
    int32_t note, vel, gate, delay = o_human();
    char c;
    if (S.sec == ORR_SEC_DAWN && S.se < 0.3f && step)
        return;
    pat = S.W->moon[lvl];
    while (pat[len])
        len++;
    if (step >= len)
        return;
    c = pat[step];
    if (c == '.' || c == '-')
        return;
    for (i = step + 1u; i < len && pat[i] == '-'; i++)
        hold++;
    if (o_keys_hold() && (c == 'A' || c == 'b' || c == '3'))
        c = 'R';                          /* the player's chord: its own notes only */
    switch (c) {
    case '5': note = o_bass_note(o_pc((int32_t)S.ch.bass + (int32_t)o_fifth())); break;
    case '8': note = o_bass_note(S.ch.bass) + 12; break;
    case '3': note = o_bass_note(o_pc((int32_t)S.ch.root + S.ch.iv[1])); break;
    case 'b': note = o_bass_note(o_pc((int32_t)S.ch.root + 10)); break;
    case 'A':
        if (S.bars_left == 1u && S.next_ok && o_n1(100) < S.W->moon_approach) {
            int32_t tgt = o_bass_note(S.next_root);
            note = tgt + ((o_r1() & 1u) ? -1 : 1);          /* a half step into it */
            if (o_f1() < 0.3f)
                note = tgt + (o_bass_note(S.ch.bass) < tgt ? -2 : 2);   /* or a whole step */
        } else
            note = o_bass_note(o_pc((int32_t)S.ch.bass + (int32_t)o_fifth()));
        break;
    default: note = o_bass_note(S.ch.bass); break;
    }
    vel = 82 + (int32_t)(22.0f * S.se) + (step == 0u ? 12 : 0) + (int32_t)(o_r2() % 9u) - 4;
    if (c == 'r')
        vel -= 28;
    gate = o_ticks((float)(hold * O_TPS) * (hold > 1u ? 0.94f : (step + 1u < len && pat[step + 1u] == '.' ? 0.55f : 0.85f)));
    if (step & 1u)
        delay += (int32_t)o_swing();
    o_note(ORR_MOON, note, vel, gate, 0.0f, delay, step == 0u ? ORR_F_ACCENT : 0);
    S.moon_glow = 1.0f;
    S.moon_note = (uint8_t)o_iclamp(note, 0, 127);
}

/* ---- drums ---- */
static const float O_LANE_PAN[ORR_NLANE] = {0.0f, 0.08f, 0.32f, 0.36f, -0.34f, -0.22f};
static void o_drums_step(uint32_t step)
{
    const orr_world_t *W = S.W;
    uint32_t lane;
    int last_bar = S.sec_bar + 1u >= S.sec_len && !S.runup;
    if (S.dl == 0u)
        return;
    for (lane = 0; lane < ORR_NLANE; lane++) {
        const char *pat = W->drum[S.dl - 1u][lane];
        uint32_t len = 0;
        int32_t vel;
        while (pat[len])
            len++;
        if (last_bar && step >= 12u && lane != 0u)   /* a fill into the next section: beat 4 on the toms */
            continue;
        if (step < len && pat[step] >= '1' && pat[step] <= '9') {
            vel = (int32_t)(pat[step] - '0') * 13 + 8;
            vel = (int32_t)((float)vel * (0.72f + 0.28f * S.p.drums) * (0.8f + 0.3f * S.se)) + (int32_t)(o_r2() % 11u) - 5;
            o_drum(W->lane[lane], vel, O_LANE_PAN[lane], o_human() + ((step & 1u) ? (int32_t)o_swing() : 0),
                   (step % 4u == 0u) ? ORR_F_ACCENT : 0);
        } else if (lane == 1u && S.dl >= 2u && (step & 1u) && o_f2() < 0.06f * (float)S.dl &&
                   (W->lane[1] == ORR_DRUM_SNARE || W->lane[1] == ORR_DRUM_RIM || W->lane[1] == ORR_DRUM_BRUSH)) {
            o_drum(W->lane[1], 18 + (int32_t)(o_r2() % 12u), O_LANE_PAN[1], o_human() + (int32_t)o_swing(), ORR_F_GHOST);
        }
    }
    if (!last_bar && !S.runup && S.sec_bar % 8u == 7u && step >= 14u && S.dl >= 2u) {   /* a phrase's end: a pickup */
        o_drum(step == 14u ? ORR_DRUM_TOMHI : ORR_DRUM_TOM, 52 + (int32_t)(o_r2() % 12u), step == 14u ? 0.3f : -0.2f,
               o_human(), 0);
        return;
    }
    if (last_bar && step >= 12u) {
        static const uint8_t FILL[4] = {ORR_DRUM_TOMHI, ORR_DRUM_TOMHI, ORR_DRUM_TOM, ORR_DRUM_TOM};
        o_drum(FILL[step - 12u], 60 + 10 * (int32_t)(step - 12u), 0.4f - 0.25f * (float)(step - 12u), o_human(), 0);
    }
}
/* the run-up's roll: quarters, then 8ths, then 16ths and 32nds, getting louder */
static void o_roll(uint32_t tib)
{
    uint32_t left = S.conj_bar - o_bar(), every;
    uint8_t id = (S.world == 3u || S.world == 7u) ? ORR_DRUM_TOM : ORR_DRUM_SNARE;
    if (S.p.drums < 0.03f || !left)
        return;
    every = left >= 3u ? O_TPB : left == 2u ? O_TPB / 2u : (tib >= 3u * O_TPB ? O_TPS / 2u : O_TPS);
    if (tib % every == 0u)
        o_drum(id, 40 + (int32_t)(80.0f * S.tension) + (int32_t)(o_r2() % 9u), 0.15f * (float)((tib / every) % 3u) - 0.15f,
               o_human() / 2, 0);
}

/* ---- comet + keys hooks (filled in below this part) ---- */
static void o_comet_bar(void);
static void o_comet_step(uint32_t step);
static void o_comet_flare(void);
static void o_keys_tick(void);
static int32_t o_canon_note(uint32_t k, uint32_t j, int32_t reg, int *ok);

static int32_t o_planet_note(uint32_t k, uint32_t j)
{
    const o_planet_t *pl = &S.pl[k];
    int32_t reg = S.W->preg[k] + o_oct(), idx, ok = 0;
    int32_t canon = o_canon_note(k, j, reg, &ok);
    if (ok)
        return canon;
    idx = o_rule_idx(pl, j, S.ch.n);
    if (S.runup)                          /* climbing as the conjunction nears */
        idx += (int32_t)(S.tension * 3.0f);
    return o_tone(reg, idx);
}

/* ---- form ---- */
static float o_bpm(void)
{
    float b = S.p.tempo_bpm > 0.0f ? S.p.tempo_bpm : (float)S.W->bpm;
    return o_clamp(b, 20.0f, 300.0f);
}
static void o_set_spt(void)
{
    S.spt = (S.p.ext_clock && S.ext_spt > 0.0f) ? S.ext_spt : ORR_SR * 60.0f / (o_bpm() * (float)ORR_PPQN);
}
static uint32_t o_r4(float x, uint32_t lo, uint32_t hi)   /* bars, to a multiple of 4 */
{
    int32_t b = ((int32_t)(x + 2.0f) / 4) * 4;
    return (uint32_t)o_iclamp(b, (int32_t)lo, (int32_t)hi);
}
static void o_start_section(uint32_t i)
{
    S.plan_i = (uint8_t)i;
    S.sec = S.plan[i];
    S.sec_len = S.plan_len[i];
    S.sec_bar = 0;
    o_info(ORR_EV_SECTION, S.sec);
    if (S.W && S.sec != ORR_SEC_ZENITH && !S.runup)
        o_pick_prog();                    /* each section its own progression (the flare picks ZENITH's) */
}
/* the sections up to the next conjunction: (DAWN, ASCENT) at the start; then ZENITH, a breath (AFTERGLOW, or
 * ORBIT when FORM is low), maybe a DRIFT / ORBIT, and an ASCENT whose end is the next flare. TENSION and FORM set
 * how long that is (~1.5..3 minutes) */
static void o_plan(int first)
{
    float secs = (190.0f - 95.0f * S.p.tension) * (1.12f - 0.25f * S.p.form), bars;
    uint32_t i, total = 0;
    secs = o_clamp(secs, 85.0f, 190.0f);
    if (first)
        secs *= 0.5f;
    bars = secs * o_bpm() / 240.0f;
    if (first) {
        S.plan[0] = ORR_SEC_DAWN;
        S.plan_len[0] = 8;                /* a short dawn: the first flare comes within about a minute */
        S.plan[1] = ORR_SEC_ASCENT;
        S.plan_len[1] = (uint8_t)o_r4(bars - 8.0f, 8, 16);
        S.plan_n = 2;
    } else {
        uint32_t z = o_r4(bars * 0.4f, 8, 32), b = o_r4(bars * 0.3f, 8, 24), a = o_r4(bars - (float)(z + b), 8, 16);
        S.plan_n = 0;
        S.plan[S.plan_n] = ORR_SEC_ZENITH, S.plan_len[S.plan_n++] = (uint8_t)z;
        S.plan[S.plan_n] = S.p.form >= 0.35f ? ORR_SEC_AFTERGLOW : ORR_SEC_ORBIT, S.plan_len[S.plan_n++] = (uint8_t)b;
        if (bars - (float)(z + b + a) >= 10.0f) {
            S.plan[S.plan_n] = S.p.energy < 0.45f ? ORR_SEC_DRIFT : ORR_SEC_ORBIT;
            S.plan_len[S.plan_n++] = (uint8_t)o_r4(bars - (float)(z + b + a), 8, 24);
        }
        S.plan[S.plan_n] = ORR_SEC_ASCENT, S.plan_len[S.plan_n++] = (uint8_t)a;
    }
    for (i = 0; i < S.plan_n; i++)
        total += S.plan_len[i];
    S.conj_bar = o_bar() + total;
    S.runup_bars = S.W->runup_bars;
    o_start_section(0);
}
/* the section's energy: ENERGY, swung by FORM along the section's own curve */
static void o_energy(void)
{
    float pr = S.sec_len ? ((float)S.sec_bar + (float)o_tib() / (float)O_TPBAR) / (float)S.sec_len : 0.0f, off;
    switch (S.sec) {
    case ORR_SEC_DAWN: off = -0.45f + 0.2f * pr; break;
    case ORR_SEC_DRIFT: off = -0.28f; break;
    case ORR_SEC_ASCENT: off = -0.18f + 0.4f * pr; break;
    case ORR_SEC_ZENITH: off = 0.32f - 0.12f * pr; break;
    case ORR_SEC_AFTERGLOW: off = -0.42f + 0.12f * pr; break;
    default: off = 0.0f; break;
    }
    S.se = o_clamp(S.p.energy + off * S.p.form * 1.1f, 0.0f, 1.0f);
}
/* who plays, from the section's energy: planets (up to the PLANETS ceiling), the drum grid */
static void o_orchestrate(void)
{
    uint32_t k, n, ceil = 1u + (uint32_t)(S.p.planets * 4.0f + 0.5f), ml = (uint32_t)(S.p.motion * 3.99f);
    n = (uint32_t)o_iclamp((int32_t)(1.0f + S.se * 4.3f), 1, (int32_t)ceil);
    if (ml != S.ml) {
        S.ml = (uint8_t)ml;
        for (k = 0; k < ORR_MAX_PLANETS; k++)
            o_planet_cfg(k, 0);
    }
    if (S.sec_bar && S.sec_bar % 8u == 0u && !S.runup) {   /* each 8-bar phrase: one or two planets change orbit */
        uint32_t a = o_n1(n), b2 = o_n1(n);
        if (S.pl[a].warp == 0.0f)
            o_planet_cfg(a, 0);
        if (b2 != a && o_f1() < 0.5f && S.pl[b2].warp == 0.0f)
            o_planet_cfg(b2, 0);
    }
    for (k = 0; k < ORR_MAX_PLANETS; k++) {
        S.pl[k].on = k < n;
        if (S.pl[k].on && (S.pl[k].presence < 0.01f || fabsf(S.pl[k].cfg_e - S.se) > 0.2f) && S.pl[k].warp == 0.0f)
            o_planet_cfg(k, 1);          /* joining, or the energy moved: new beads on the same orbit */
    }
    if (S.p.drums < 0.03f)
        S.dl = 0;
    else {
        int32_t d = S.se < 0.3f ? 0 : S.se < 0.5f ? 1 : S.se < 0.72f ? 2 : 3;
        if (S.sec == ORR_SEC_AFTERGLOW || S.sec == ORR_SEC_DAWN)
            d = S.se < 0.45f ? 0 : 1;
        if (S.sec == ORR_SEC_ZENITH && d < 2 && S.p.energy >= 0.25f)
            d = 2;                        /* (an ambient ENERGY keeps the peak drumless but for the flare's hit) */
        S.dl = (uint8_t)d;
    }
}

/* ---- conjunctions ---- */
static void o_runup_start(void)
{
    S.runup = 1;
    S.force_i = 0;
    S.runup_tick = S.tick;
    if (!o_keys_hold())
        o_next_chord();                   /* the approach chords begin now */
}
static void o_flare(void)
{
    const orr_flare_t *f;
    uint32_t k, i = o_n1(3);
    if (i == S.last_flare)
        i = (i + 1u) % 3u;
    S.last_flare = (uint8_t)i;
    f = &S.W->flare[i];
    S.flare_tick = S.tick;
    S.flare = 1.0f;
    S.tension = 0.0f;
    S.runup = 0;
    S.nflare++;
    o_info(ORR_EV_FLARE, (uint8_t)i);
    o_plan(0);                            /* ZENITH starts now; the next conjunction is planned */
    o_energy();
    for (k = 0; k < ORR_MAX_PLANETS; k++)
        o_planet_cfg(k, 0);               /* new orbits, all lined up for the next conjunction */
    o_orchestrate();
    if (!o_keys_hold()) {                 /* the surprise: deceptive / chromatic / a new key */
        orr_chord_t c = f->c;             /* (in the new key, so it is spelt that way) */
        S.key = (uint8_t)o_pc(S.key + f->key_shift);
        c.root = (int8_t)o_pc(c.root - f->key_shift);
        if (c.bass != NOB)
            c.bass = (int8_t)o_pc(c.bass - f->key_shift);
        o_set_chord(&c, 1, 1, 22, ORR_F_FLARE);
        S.bars_left = S.chord_bars = f->c.bars;
        o_pick_prog();
    } else
        o_sun_update(1, 22, ORR_F_FLARE);
    for (k = 0; k < 8u; k++)              /* a shimmer: the planets burst upward in 32nds */
        o_note(ORR_PLANETS, o_tone(S.W->preg[1] + o_oct() - 5, (int32_t)k), 104 - 5 * (int32_t)k,
               o_ticks(2.0f * O_TPB), -0.8f + 0.23f * (float)k, o_ticks((float)(k * O_TPS / 2u)), ORR_F_FLARE);
    o_note(ORR_MOON, o_bass_note(S.ch.bass), 120, o_ticks(2.0f * O_TPBAR - 24.0f), 0.0f, 0, ORR_F_FLARE | ORR_F_ACCENT);
    S.moon_glow = 1.0f;
    if (S.p.drums >= 0.03f) {
        o_drum(ORR_DRUM_BOOM, 127, 0.0f, 0, ORR_F_FLARE);
        o_drum(ORR_DRUM_KICK, 120, 0.0f, 0, ORR_F_FLARE);
        o_drum(ORR_DRUM_HATO, 100, 0.3f, 40, ORR_F_FLARE);
    }
    o_comet_flare();
}
/* REC: the conjunction 2 bars from the next bar line... from now: the planets are pulled into line */
static void o_align_now(void)
{
    uint32_t bar = o_bar(), target = bar + 2u, k;
    int32_t c1;
    if (S.conj_bar <= target && S.conj_bar > bar) {
        if (!S.runup)
            o_runup_start();
        return;
    }
    c1 = (int32_t)(target * O_TPBAR);
    for (k = 0; k < ORR_MAX_PLANETS; k++) {   /* keep each where it is; pull its offset to 0 by the target */
        o_planet_t *pl = &S.pl[k];
        int32_t per = (int32_t)pl->steps * pl->stick;
        int32_t off = ((int32_t)floorf(pl->off) + c1 - o_conj_tick()) % per;
        if (off < 0)
            off += per;
        if (off > per / 2)
            off -= per;
        pl->off = (float)off;
        pl->warp = -(float)off / (float)(c1 - (int32_t)S.tick);
    }
    S.conj_bar = target;
    S.runup_bars = 2;
    S.sec_len = (uint8_t)(S.sec_bar + (target - bar));
    S.plan_n = (uint8_t)(S.plan_i + 1u);
    o_runup_start();
}

/* ---- the clock ---- */
static void o_comet_world(void);
static void o_world_apply(void)
{
    uint32_t k;
    S.world = S.world_next;
    S.W = &ORR_WORLDS[S.world];
    S.key = S.W->key;
    S.key_pending = O_NOKEY;
    S.prog = 0;
    S.pidx = 0;
    S.bars_left = 1;
    o_set_spt();
    for (k = 0; k < ORR_MAX_PLANETS; k++)
        o_planet_cfg(k, 0);
    o_info(ORR_EV_WORLD, S.world);
    o_comet_world();
}
static void o_bar_start(void)
{
    uint32_t bar = o_bar();
    if (S.world_next != S.world) {
        o_world_apply();
        if (S.nsun)
            o_sun_update(1, 0, 0);
    }
    if (bar == S.conj_bar && bar) {
        o_flare();
    } else {
        if (bar && ++S.sec_bar >= S.sec_len && S.plan_i + 1u < S.plan_n)
            o_start_section(S.plan_i + 1u);
        else if (bar && S.sec_bar >= S.sec_len) {   /* (should not happen: the flare ends the plan) */
            S.sec_bar = 0;
            S.sec_len = 8;
        }
        o_energy();
        o_orchestrate();
        if (!S.runup && S.conj_bar > bar && S.conj_bar - bar == S.runup_bars)
            o_runup_start();
        else if (!o_keys_hold()) {
            if (S.bars_left <= 1u)
                o_next_chord();
            else {
                S.bars_left--;
                if (S.bars_left == 1u)
                    o_applied_dominant();
            }
        }
    }
    if (S.bars_left == 1u && !S.runup) {  /* what comes next (the bass's approach notes) */
        S.next_root = (uint8_t)o_pc(S.key + o_prog_chord(S.pidx)->root);
        S.next_ok = 1;
    }
    o_comet_bar();
}
static void o_tick_run(int32_t off)
{
    uint32_t tib = o_tib();
    float x;
    S.toff = off;
    if (S.align_req) {
        S.align_req = 0;
        o_align_now();
    }
    o_keys_tick();                        /* (first: a chord pressed now is what this tick plays) */
    if (tib == 0u)
        o_bar_start();
    if (tib == 2u * O_TPB && S.ch.sus && S.bars_left == S.chord_bars)
        o_sus_resolve();
    if (tib % O_TPS == 0u) {
        uint32_t step = tib / O_TPS;
        o_drums_step(step);
        o_moon_step(step);
        o_comet_step(step);
    }
    if (S.runup) {
        float tot = (float)((int32_t)(S.conj_bar * O_TPBAR) - (int32_t)S.runup_tick);
        x = tot > 0.0f ? (float)(S.tick - S.runup_tick) / tot : 1.0f;
        S.tension = o_clamp(x * sqrtf(x), 0.0f, 1.0f);
        o_roll(tib);
    } else
        S.tension *= 0.995f;
    x = (float)(S.tick - S.flare_tick) / (2.0f * (float)O_TPBAR);
    S.flare = S.nflare && x < 1.0f ? (1.0f - x) * (1.0f - x) : 0.0f;
    S.tick_nn = 0;
    o_planets_tick();
    {                                     /* glows fade (~0.25 s) */
        float g = 1.0f - S.spt / (0.25f * ORR_SR);
        uint32_t k, j;
        for (k = 0; k < ORR_MAX_PLANETS; k++) {
            S.pl[k].glow *= g;
            for (j = 0; j < ORR_MAX_BEADS; j++)
                S.pl[k].bglow[j] *= g;
        }
        S.moon_glow *= g;
        S.sun_bloom *= 1.0f - S.spt / (1.5f * ORR_SR);
    }
    S.tick++;
}

/* ==== COMET (melody) ====
 * A motif (3-6 notes from the world's rhythm and contour tables, or the player's tune) is stated and developed in
 * 4- or 8-bar phrases: statement, sequence, inversion, displacement, fragmentation, augmentation, extension,
 * answer (call and response), cadence; rests between. Degrees are steps of the chord's scale from an anchor (a
 * chord tone of the chord sounding), so every statement follows the harmony; strong beats land on chord tones. */
enum { OP_RS, OP_ST, OP_SQ, OP_SD, OP_IV, OP_DP, OP_EX, OP_FR, OP_AU, OP_CO, OP_CA, OP_AN, OP_LT };
#define CN_STRONG 0x01
#define CN_CAD    0x02
#define CN_LIT    0x04
#define CN_PEAK   0x08
#define O_MAXM    16

static const uint8_t O_T4[5][4] = {{OP_ST, OP_RS, OP_AN, OP_RS}, {OP_ST, OP_SQ, OP_ST, OP_CA}, {OP_ST, OP_RS, OP_SQ, OP_CA},
                                   {OP_FR, OP_FR, OP_EX, OP_RS}, {OP_AU, OP_CO, OP_AN, OP_CA}};
static const uint8_t O_T8[3][8] = {{OP_ST, OP_RS, OP_SQ, OP_RS, OP_ST, OP_IV, OP_EX, OP_CA},
                                   {OP_ST, OP_AN, OP_SQ, OP_AN, OP_DP, OP_RS, OP_EX, OP_CA},
                                   {OP_AU, OP_CO, OP_SQ, OP_RS, OP_ST, OP_DP, OP_FR, OP_CA}};
static const uint8_t O_TFLARE[4] = {OP_AU, OP_CO, OP_SQ, OP_CA};
static const uint8_t O_TTUNE[4] = {OP_LT, OP_RS, OP_ST, OP_CA};
/* motif rhythms (16th durations, 0 ends), by pace */
static const uint8_t O_RHY[3][6][7] = {
    {{4, 4, 8}, {6, 2, 8}, {4, 2, 2, 8}, {8, 4, 4}, {3, 3, 2, 8}, {2, 2, 4, 8}},
    {{3, 3, 2, 4, 4}, {2, 2, 4, 8}, {2, 1, 1, 4, 8}, {3, 1, 4, 8}, {2, 2, 2, 2, 8}, {4, 2, 2, 4, 4}},
    {{1, 1, 2, 2, 2, 8}, {2, 1, 1, 2, 2, 8}, {1, 1, 1, 1, 4, 8}, {3, 3, 2, 2, 6}, {2, 2, 1, 1, 2, 8}, {1, 2, 1, 4, 8}}};
/* melodic contours (scale steps from the anchor), by length 3..6: steps, one leap that turns back, singable */
static const int8_t O_CT3[5][3] = {{0, 4, 2}, {0, -1, 2}, {0, 2, 4}, {4, 2, 0}, {0, 3, 1}};
static const int8_t O_CT4[6][4] = {{0, 1, 2, -1}, {0, 4, 3, 1}, {0, -1, 0, 4}, {0, 2, 1, -2}, {2, 1, 0, 4}, {0, 3, 2, 0}};
static const int8_t O_CT5[6][5] = {{0, 3, 2, 4, 3}, {0, -2, -1, 1, 0}, {4, 3, 1, 2, 0}, {0, 1, 4, 2, 1}, {0, 2, 4, 3, 1}, {0, -1, 2, 1, 4}};
static const int8_t O_CT6[6][6] = {{0, 1, 2, 4, 2, 1}, {0, 2, 1, 3, 2, 4}, {4, 2, 3, 1, 2, 0}, {0, -1, 0, 2, 4, 3}, {0, 3, 2, 1, 2, -1}, {0, 1, 0, 4, 3, 2}};

typedef struct {
    uint8_t n, span, tune;
    int8_t  deg[O_MAXM], semi[O_MAXM];
    uint8_t on[O_MAXM], dur[O_MAXM];
} o_motif_t;
static o_motif_t O_B;                     /* the other theme (B: the quiet sections' melody) */
static struct {
    uint8_t n, span, tune, tune_first, tune_req, flare_req;   /* the motif */
    int8_t  deg[O_MAXM], semi[O_MAXM];
    uint8_t on[O_MAXM], dur[O_MAXM];
    uint8_t active, len, bar_i, dir, dev;                     /* the phrase */
    uint8_t ops[8];
    uint32_t start_tick, rest_until, stmt_bar;
    uint8_t bn;                                               /* the statement playing */
    uint8_t b_on[O_MAXM + 2], b_dur[O_MAXM + 2], b_fl[O_MAXM + 2];
    int8_t  b_deg[O_MAXM + 2], b_semi[O_MAXM + 2];
    int8_t  centre_off;
    float   glow;
    uint8_t last, theme;                  /* theme: 0 = A is in the arrays above, 1 = B is */
} C;
static void o_theme_swap(void)
{
    o_motif_t t;
    uint32_t i;
    t = O_B;
    O_B.n = C.n, O_B.span = C.span, O_B.tune = C.tune;
    for (i = 0; i < O_MAXM; i++)
        O_B.deg[i] = C.deg[i], O_B.semi[i] = C.semi[i], O_B.on[i] = C.on[i], O_B.dur[i] = C.dur[i];
    C.n = t.n, C.span = t.span, C.tune = t.tune;
    for (i = 0; i < O_MAXM; i++)
        C.deg[i] = t.deg[i], C.semi[i] = t.semi[i], C.on[i] = t.on[i], C.dur[i] = t.dur[i];
    C.theme ^= 1u;
}
static void o_theme(uint32_t want) { if (C.theme != want) o_theme_swap(); }

#define O_KR 16
static struct {
    volatile uint8_t rn[O_KR], rv[O_KR];
    volatile uint8_t rh, rt;
    uint8_t held[10], nheld, chord, necho;
    uint32_t t_down[10], group_t, last_t;
    uint8_t echo[10];
    uint8_t tune[O_MAXM], tune_n, ctn, canon_bars;
    uint32_t tune_t[O_MAXM];
    uint8_t ctune[O_MAXM];
    uint16_t ccount[ORR_MAX_PLANETS];
} K;

static void o_motif_new(void)
{
    uint32_t r = o_n1(6), i, at = 0;
    const uint8_t *rh = O_RHY[S.W->comet_pace % 3u][r];
    for (i = 0; i < 7u && rh[i]; i++) {
        C.on[i] = (uint8_t)at;
        C.dur[i] = rh[i];
        at += rh[i];
    }
    C.n = (uint8_t)i;
    C.span = (uint8_t)at;
    r = o_n1(6);                          /* one contour for the whole motif */
    for (i = 0; i < C.n; i++)
        C.deg[i] = C.n == 3u ? O_CT3[r % 5u][i] : C.n == 4u ? O_CT4[r][i] : C.n == 5u ? O_CT5[r][i] : O_CT6[r][i];
    C.tune = 0;
    C.dev = 0;
}
/* the chord's scale: the world's mode in the key, its notes a half step from a chord tone swapped for the tone */
static uint32_t o_chord_scale(void)
{
    uint32_t m = S.ch.mask, i;
    for (i = 0; i < S.W->nscale; i++) {
        uint32_t pc = o_pc(S.key + S.W->scale[i]);
        if (!(m & (1u << pc)) && !(S.ch.mask & (1u << ((pc + 1u) % 12u))) && !(S.ch.mask & (1u << ((pc + 11u) % 12u))))
            m |= 1u << pc;
    }
    return m;
}
static int32_t o_scale_walk(int32_t from, int32_t steps, uint32_t m)
{
    int32_t n = from;
    while (steps > 0) {
        do n++; while (!(m & (1u << o_pc(n))));
        steps--;
    }
    while (steps < 0) {
        do n--; while (!(m & (1u << o_pc(n))));
        steps++;
    }
    return n;
}
static int32_t o_snap(int32_t n, uint32_t m)    /* the nearest note of the mask (up first) */
{
    int32_t d;
    for (d = 0; d < 7; d++) {
        if (m & (1u << o_pc(n + d)))
            return n + d;
        if (m & (1u << o_pc(n - d)))
            return n - d;
    }
    return n;
}
/* a statement of the motif, changed by op, into the b_ arrays (onsets 0..31 from its bar) */
static void o_statement(uint32_t op)
{
    uint32_t i, n = C.n, k = 0;
    int32_t lo = 99, hi = -99;
    for (i = 0; i < n; i++) {
        lo = C.deg[i] < lo ? C.deg[i] : lo;
        hi = C.deg[i] > hi ? C.deg[i] : hi;
    }
    if (op == OP_FR) {                    /* the head, twice */
        uint32_t h = n > 3u ? (n + 1u) / 2u : 2u, rep;
        for (rep = 0; rep < 2u; rep++)
            for (i = 0; i < h && k < O_MAXM; i++) {
                C.b_on[k] = (uint8_t)(C.on[i] + rep * 8u);
                C.b_dur[k] = (uint8_t)(C.dur[i] > 4u ? 4u : C.dur[i]);
                C.b_deg[k] = (int8_t)(C.deg[i] + (int32_t)rep);
                C.b_fl[k] = 0;
                C.b_semi[k] = C.semi[i];
                k++;
            }
    } else {
        for (i = 0; i < n && k < O_MAXM; i++) {
            int32_t on = C.on[i], dur = C.dur[i], dg = C.deg[i];
            switch (op) {
            case OP_SQ: dg += 2; break;
            case OP_SD: dg -= 2; break;
            case OP_IV: dg = 2 * C.deg[0] - dg; break;
            case OP_DP: on += 2; break;
            case OP_AU: on *= 2; dur *= 2; break;
            case OP_AN: dg = C.deg[n - 1u] - (dg - C.deg[0]); break;
            default: break;
            }
            if (on >= 32)
                break;
            C.b_on[k] = (uint8_t)on;
            C.b_dur[k] = (uint8_t)dur;
            C.b_deg[k] = (int8_t)dg;
            C.b_semi[k] = C.semi[i];
            C.b_fl[k] = (uint8_t)((op == OP_LT ? CN_LIT : 0) | (C.deg[i] == hi && hi > lo ? CN_PEAK : 0));
            k++;
        }
        if (op == OP_EX && k && k + 2u <= O_MAXM) {   /* extended: two more notes, falling home */
            uint32_t at = C.b_on[k - 1u] + (C.b_dur[k - 1u] > 2u ? 2u : C.b_dur[k - 1u]);
            int32_t dg = C.b_deg[k - 1u];
            C.b_dur[k - 1u] = (uint8_t)(at - C.b_on[k - 1u]);
            if (at + 4u <= 31u) {
                C.b_on[k] = (uint8_t)at, C.b_dur[k] = 2, C.b_deg[k] = (int8_t)(dg + (dg > 0 ? -1 : 1)), C.b_fl[k] = 0, k++;
                C.b_on[k] = (uint8_t)(at + 2u), C.b_dur[k] = 6, C.b_deg[k] = 0, C.b_fl[k] = CN_CAD, k++;
            }
        }
    }
    if (k && (op == OP_CA || op == OP_AN)) {  /* landing: the last note on the root / 3rd, held to the bar's end */
        uint32_t end = C.b_on[k - 1u] < 16u ? 16u : 32u;
        C.b_fl[k - 1u] |= CN_CAD;
        C.b_dur[k - 1u] = (uint8_t)(end - C.b_on[k - 1u]);
    }
    for (i = 0; i < k; i++)
        if (C.b_on[i] % 8u == 0u || i == 0u || i + 1u == k)
            C.b_fl[i] |= CN_STRONG;
    C.bn = (uint8_t)k;
}
static void o_phrase_start(const uint8_t *ops, uint32_t len)
{
    uint32_t i;
    o_theme(ops == O_TTUNE || ops == O_TFLARE ? 0u
            : (S.sec == ORR_SEC_AFTERGLOW || S.sec == ORR_SEC_DRIFT) ? 1u : 0u);
    C.active = 1;
    C.len = (uint8_t)len;
    C.bar_i = 0;
    C.dir ^= 1u;
    C.start_tick = S.tick;
    for (i = 0; i < len; i++)
        C.ops[i] = ops[i];
    if (C.span > 16u)                     /* a long motif (a tune): its statements take two bars */
        for (i = 0; i + 1u < len; i++)
            if (C.ops[i] == OP_LT || C.ops[i] == OP_ST || C.ops[i] == OP_AU) {
                C.ops[i + 1u] = OP_CO;
                i++;
            }
    C.centre_off = (int8_t)(S.sec == ORR_SEC_ZENITH ? 3 : S.sec == ORR_SEC_AFTERGLOW || S.sec == ORR_SEC_DAWN ? -2 : 0);
}
static int o_keys_busy(void);
static void o_comet_bar(void)
{
    uint32_t bar = o_bar(), op;
    if (C.active && ++C.bar_i >= C.len) {
        C.active = 0;
        C.dev++;
        C.rest_until = bar + 1u + (uint32_t)((1.0f - S.p.comets) * 4.0f) + o_n1(2);
    }
    if (S.p.comets < 0.02f || o_keys_busy()) {
        C.flare_req = 0;
        if (!o_keys_busy())
            C.active = 0;
        return;
    }
    if (C.flare_req) {                    /* the flare: the motif, augmented, triumphant */
        C.flare_req = 0;
        o_theme(1);                       /* a new B every other flare, a new A every third */
        if (S.nflare % 2u == 0u)
            o_motif_new();
        o_theme(0);
        if (S.nflare % 3u == 0u && !C.tune)
            o_motif_new();
        o_phrase_start(O_TFLARE, 4);
    } else if (C.tune_req && !S.runup) {  /* the player's tune comes back, as it was played */
        C.tune_req = 0;
        o_phrase_start(O_TTUNE, 4);
    } else if (!C.active && !S.runup && bar >= C.rest_until && (S.sec_bar % 4u == 0u || S.sec_bar % 4u == 2u)) {
        float p = S.p.comets * (S.sec == ORR_SEC_ZENITH ? 1.1f : S.sec == ORR_SEC_AFTERGLOW ? 1.15f
                                : S.sec == ORR_SEC_DAWN ? 0.35f : S.sec == ORR_SEC_DRIFT ? 0.6f : 0.8f);
        if (C.dev == 0u && S.p.comets >= 0.15f && (S.sec == ORR_SEC_ASCENT || (S.sec == ORR_SEC_DAWN && S.sec_bar >= 4u)))
            p = 1.0f;                     /* the first melody comes early: within the first minute */
        if (o_f1() < p) {
            uint32_t st = C.dev < 1u ? 0u : C.dev < 3u ? 1u : 2u;
            if (S.p.comets > 0.45f && S.sec_bar % 4u == 0u && o_f1() < S.p.comets && S.sec_len - S.sec_bar >= 8u)
                o_phrase_start(O_T8[st == 0u ? 0u : o_n1(st == 1u ? 2u : 3u)], 8);
            else
                o_phrase_start(O_T4[st == 0u ? (o_r1() & 1u ? 0u : 2u) : o_n1(st == 1u ? 3u : 5u)], 4);
        }
    }
    if (S.runup && C.active && C.ops[C.bar_i] != OP_CO)   /* the build: the melody gives way */
        C.active = 0;
    if (!C.active)
        return;
    op = C.ops[C.bar_i];
    if (op == OP_CO)
        return;
    C.stmt_bar = bar;
    if (op == OP_RS) {
        C.bn = 0;
        return;
    }
    if (op == OP_LT && !C.tune)
        op = OP_ST;
    o_statement(op);
    if (op == OP_SQ && C.len == 8u && C.bar_i >= 4u)
        C.centre_off = (int8_t)(C.centre_off + 2);   /* the second half climbs */
}
static void o_comet_step(uint32_t step)
{
    uint32_t i, pos;
    if (!C.active || !C.bn || o_bar() < C.stmt_bar)
        return;
    pos = (o_bar() - C.stmt_bar) * 16u + step;
    for (i = 0; i < C.bn; i++)
        if (C.b_on[i] == pos) {
            uint32_t m = o_chord_scale();
            int32_t centre = S.W->comet_reg + C.centre_off + o_oct(), note, vel, gate, delay = o_human();
            int32_t anchor = o_snap(centre, S.ch.mask);
            if (C.b_fl[i] & CN_LIT)
                note = C.tune_first + C.b_semi[i];
            else {
                note = o_scale_walk(anchor, C.b_deg[i], m);
                if (C.b_fl[i] & CN_CAD) {   /* home: the root or the 3rd, whichever is nearer */
                    uint32_t home = (1u << S.ch.root) | (1u << o_pc((int32_t)S.ch.root + S.ch.iv[1]));
                    note = o_snap(note, home);
                } else if (C.b_fl[i] & CN_STRONG)
                    note = o_snap(note, S.ch.mask);
            }
            while (note > 86 + o_oct())
                note -= 12;
            vel = 70 + (int32_t)(26.0f * S.se) + (pos % 16u == 0u ? 10 : 0) + ((C.b_fl[i] & CN_PEAK) ? 9 : 0) +
                  (int32_t)(o_r2() % 9u) - 4;
            gate = o_ticks((float)(C.b_dur[i] * O_TPS) * (float)S.W->comet_legato * 0.01f);
            if (step & 1u)
                delay += (int32_t)o_swing();
            o_note(ORR_COMET, note, vel, gate, C.dir ? 0.2f : -0.2f, delay, (C.b_fl[i] & CN_STRONG) ? ORR_F_ACCENT : 0);
            C.glow = 1.0f;
            C.last = (uint8_t)o_iclamp(note, 0, 127);
        }
    C.glow *= 0.92f;
}
static void o_comet_world(void)         /* a new world: its own themes (a player's tune stays) */
{
    C.active = 0;
    if (C.tune)
        return;
    o_theme(1);
    o_motif_new();
    o_theme(0);
    o_motif_new();
}
static void o_comet_flare(void) { C.flare_req = S.p.comets >= 0.02f; }
static void o_comet_view(orr_view_t *v)
{
    float p, ys = C.dir ? 1.0f : -1.0f, xs = C.dir ? 1.0f : -1.0f, tot = (float)C.len * (float)O_TPBAR;
    uint32_t k;
    v->comet_active = C.active;
    v->tail_n = 0;
    v->held_chord = K.chord;
    v->tune_len = K.tune_n;
    v->canon = K.canon_bars > 0u;
    v->comet_glow = C.glow;
    if (!C.active) {
        v->comet_x = v->comet_y = 0.0f;
        return;
    }
    p = o_clamp((float)(S.tick - C.start_tick) / tot, 0.0f, 1.0f);
    v->comet_x = xs * (-1.15f + 2.3f * p);
    v->comet_y = ys * (0.85f - 2.6f * p * (1.0f - p));
    for (k = 0; k < ORR_TAIL_N; k++) {
        float q = p - 0.008f * (float)(k + 1u);
        if (q < 0.0f)
            break;
        v->tail_x[k] = xs * (-1.15f + 2.3f * q);
        v->tail_y[k] = ys * (0.85f - 2.6f * q * (1.0f - q));
        v->tail_n = (uint8_t)(k + 1u);
    }
}

/* ==== KEYS ====
 * Keys come in through a little ring (any task) and are read at the next tick. A chord (2+ keys within 80 ms, or
 * held together 200 ms) re-harmonizes at once and holds while held; single notes are echoed (COMET) and collected
 * as a tune (each within 1.5 s of the last, up to 16): when it ends, the comet plays it back and the planets sing
 * it as a canon; one note alone sets the key centre for the next chord change. */

static uint32_t o_now(void) { return S.samples - S.last_n + (uint32_t)(S.toff > 0 ? S.toff : 0); }
static int o_keys_hold(void) { return K.chord; }
static int o_keys_busy(void) { return K.nheld > 0u || K.tune_n > 0u; }
static void o_comet_reset(void)
{
    uint8_t *b = (uint8_t *)&C;
    uint32_t i;
    for (i = 0; i < sizeof C; i++)
        b[i] = 0;
    o_motif_new();                        /* B, then A */
    o_theme_swap();
    o_motif_new();
    o_theme_swap();
    C.theme = 0;
}
static void o_keys_reset(void)
{
    K.nheld = K.chord = K.necho = K.tune_n = 0;
    K.rh = K.rt;
}
static void o_echo_off(uint8_t note)
{
    uint32_t i;
    for (i = 0; i < K.necho; i++)
        if (K.echo[i] == note) {
            o_off(ORR_COMET, note, 0);
            K.echo[i] = K.echo[--K.necho];
            return;
        }
}
/* the held keys as the chord: root by the best-fitting shape (the lowest note breaks ties), the lowest note the
 * bass; every voice from the keys' own pitch classes */
typedef struct {
    uint16_t m;
    uint8_t fam;
    const char *nm;
} o_shape_t;
static const o_shape_t O_SHAPE[] = {
    {0x091, FAM_MAJ, ""}, {0x089, FAM_MIN, "m"}, {0x049, FAM_DIM, "dim"}, {0x111, FAM_AUG, "aug"}, {0x085, FAM_SUS2, "sus2"},
    {0x0A1, FAM_SUS4, "sus4"}, {0x491, FAM_DOM, "7"}, {0x891, FAM_MAJ, "maj7"}, {0x489, FAM_MIN, "m7"},
    {0x449, FAM_HDIM, "m7b5"}, {0x249, FAM_DIM, "dim7"}, {0x095, FAM_MAJ, "add9"}, {0x08D, FAM_MIN, "madd9"},
    {0x495, FAM_DOM, "9"}, {0x895, FAM_MAJ, "maj9"}, {0x48D, FAM_MIN, "m9"}, {0x291, FAM_MAJ, "6"}, {0x289, FAM_MIN, "m6"},
    {0x4A1, FAM_SUS4, "7sus4"}, {0x889, FAM_MMAJ, "m(maj7)"}, {0x081, FAM_SUS4, "5"}, {0x011, FAM_MAJ, ""},
    {0x009, FAM_MIN, "m"}, {0x4A5, FAM_SUS4, "9sus4"}, {0x8D1, FAM_MAJ, "maj7#11"}, {0x4A9, FAM_MIN, "m11"}};
static void o_reharm(void)
{
    uint32_t i, j, held = 0, lo = 127, best_r = 0, bi = 0;
    int32_t best = -999;
    for (i = 0; i < K.nheld; i++) {
        held |= 1u << (K.held[i] % 12u);
        if (K.held[i] < lo)
            lo = K.held[i];
    }
    for (i = 0; i < 12u; i++) {
        uint32_t rel;
        if (!(held >> i & 1u))
            continue;
        rel = ((held >> i) | (held << (12u - i))) & 0xFFFu;
        for (j = 0; j < sizeof O_SHAPE / sizeof O_SHAPE[0]; j++) {
            int32_t sc = 3 * (int32_t)o_popc(rel & O_SHAPE[j].m) - 4 * (int32_t)o_popc(O_SHAPE[j].m & ~rel) -
                         2 * (int32_t)o_popc(rel & ~(uint32_t)O_SHAPE[j].m) + (i == lo % 12u ? 1 : 0);
            if (sc > best) {
                best = sc;
                best_r = i;
                bi = j;
            }
        }
    }
    S.ch.root = (uint8_t)best_r;
    S.ch.bass = (uint8_t)(lo % 12u);
    S.ch.fam = O_SHAPE[bi].fam;
    S.ch.lvl = 1;
    S.ch.sus = 0;
    S.ch.suffix = O_SHAPE[bi].nm;
    S.ch.mask = (uint16_t)held;
    S.ch.n = 0;
    {                                     /* stacked: 2nds become 9ths, 4ths 11ths, 6ths 13ths over a 7th */
        uint32_t rel = ((held >> best_r) | (held << (12u - best_r))) & 0xFFFu, third = rel & 0x18u, sev = rel & 0xC00u;
        static const uint8_t ORDER[12] = {0, 3, 4, 7, 6, 8, 10, 11, 9, 2, 1, 5};
        for (j = 0; j < 12u && S.ch.n < 6u; j++) {
            uint32_t iv = ORDER[j];
            if (!(rel >> iv & 1u))
                continue;
            if (iv == 9u && (S.ch.fam == FAM_DIM))
                ;
            else if ((iv == 1u || iv == 2u) && third)
                iv += 12u;
            else if (iv == 5u && third)
                iv += 12u;
            else if (iv == 9u && sev)
                iv += 12u;
            S.ch.iv[S.ch.n++] = (int8_t)iv;
        }
    }
    o_name_chord();
    o_sun_update(0, 6, ORR_F_KEY);
    o_info(ORR_EV_CHORD, S.ch.root);
    S.sun_bloom = 1.0f;
    S.chord_count++;
    o_note(ORR_MOON, o_bass_note(S.ch.bass), 100, o_ticks((float)O_TPBAR), 0.0f, 0, ORR_F_KEY);
    S.moon_glow = 1.0f;
}
static void o_chord_start(void)
{
    uint32_t i;
    K.chord = 1;
    K.canon_bars = 0;
    while (K.necho)                       /* those notes were a chord, not a tune */
        o_echo_off(K.echo[0]);
    for (i = 0; i + 1u < K.nheld && K.tune_n; i++)
        K.tune_n--;
    if (K.tune_n)
        K.tune_n--;
    o_reharm();
}
static void o_chord_end(void)
{
    uint32_t i;
    K.chord = 0;
    for (i = 0; i < S.W->plen[S.prog]; i++)   /* carry on from the progression's chord nearest the held one */
        if (o_pc(S.key + S.W->prog[S.prog][i].root) == S.ch.root) {
            S.pidx = (uint8_t)((i + 1u) % S.W->plen[S.prog]);
            break;
        }
    S.bars_left = 1;
}
static void o_adopt_tune(void)
{
    uint32_t i, n = K.tune_n, at = 0;
    float st = (float)O_TPS * S.spt;
    o_theme(0);
    C.n = (uint8_t)n;
    C.tune = 1;
    C.tune_first = K.tune[0];
    for (i = 0; i < n; i++) {
        int32_t semi = (int32_t)K.tune[i] - (int32_t)K.tune[0], ioi = 4;
        C.semi[i] = (int8_t)o_iclamp(semi, -36, 36);
        C.deg[i] = (int8_t)((semi * 7 + (semi >= 0 ? 6 : -6)) / 12);
        if (i + 1u < n)
            ioi = o_iclamp((int32_t)((float)(K.tune_t[i + 1u] - K.tune_t[i]) / st + 0.5f), 1, 8);
        C.on[i] = (uint8_t)o_iclamp((int32_t)at, 0, 255);
        C.dur[i] = (uint8_t)ioi;
        at += (uint32_t)ioi;
    }
    while (at > 32u) {                    /* too long for two bars: tighter */
        at = 0;
        for (i = 0; i < n; i++) {
            C.dur[i] = (uint8_t)(C.dur[i] > 1u ? C.dur[i] / 2u : 1u);
            C.on[i] = (uint8_t)at;
            at += C.dur[i];
        }
        if (at > 32u && C.n > 8u)
            n = C.n = (uint8_t)(C.n - 1u);
    }
    C.span = (uint8_t)at;
    C.dev = 0;
    C.tune_req = 1;
    C.active = 0;
    K.ctn = (uint8_t)n;                   /* the planets' canon */
    for (i = 0; i < n; i++)
        K.ctune[i] = K.tune[i];
    for (i = 0; i < ORR_MAX_PLANETS; i++)
        K.ccount[i] = 0;
    K.canon_bars = 16;
}
static int32_t o_canon_note(uint32_t k, uint32_t j, int32_t reg, int *ok)
{
    int32_t note, shift;
    (void)j;
    *ok = 0;
    if (!K.canon_bars || K.chord || !K.ctn)
        return 0;
    note = K.ctune[K.ccount[k] % K.ctn];
    K.ccount[k]++;
    shift = 12 * ((reg + 6 - (int32_t)K.ctune[0] + 120) / 12 - 10);
    note += shift;
    *ok = 1;
    {                                     /* the player's notes as played, unless outside the key and the chord */
        uint32_t m = S.ch.mask, i;
        for (i = 0; i < S.W->nscale; i++)
            m |= 1u << o_pc(S.key + S.W->scale[i]);
        return o_snap(note, m);
    }
}
static void o_key_event(uint8_t note, uint8_t vel)
{
    uint32_t now = o_now(), i;
    if (vel) {
        if (K.nheld >= 10u)
            return;
        if (!K.nheld)
            K.group_t = now;
        K.held[K.nheld] = note;
        K.t_down[K.nheld++] = now;
        if (K.chord)
            o_reharm();
        else if (K.nheld >= 2u && now - K.group_t <= 3528u)   /* 80 ms */
            o_chord_start();
        else {
            if (K.tune_n && now - K.last_t > 66150u)        /* (a stale tune: begin again) */
                K.tune_n = 0;
            if (K.necho < 10u) {
                o_note(ORR_COMET, note, vel, ORR_HELD, 0.0f, 0, ORR_F_KEY);
                K.echo[K.necho++] = note;
            }
            if (K.tune_n < O_MAXM) {
                K.tune[K.tune_n] = note;
                K.tune_t[K.tune_n++] = now;
            }
            K.last_t = now;
        }
    } else {
        for (i = 0; i < K.nheld; i++)
            if (K.held[i] == note) {
                K.held[i] = K.held[K.nheld - 1u];
                K.t_down[i] = K.t_down[--K.nheld];
                break;
            }
        o_echo_off(note);
        if (K.chord && !K.nheld)          /* (letting go one by one keeps the chord until the last is up) */
            o_chord_end();
    }
}
static void o_keys_tick(void)
{
    uint32_t now = o_now();
    while (K.rt != K.rh) {
        uint8_t t = K.rt;
        o_key_event(K.rn[t], K.rv[t]);
        K.rt = (uint8_t)((t + 1u) % O_KR);
    }
    if (!K.chord && K.nheld >= 2u) {      /* held together a while: a chord after all */
        uint32_t i, newest = 0;
        for (i = 0; i < K.nheld; i++)
            if (now - K.t_down[i] < now - K.t_down[newest])
                newest = i;
        if (now - K.t_down[newest] > 8820u)   /* 200 ms */
            o_chord_start();
    }
    if (K.tune_n && !K.nheld && !K.chord && now - K.last_t > 66150u) {   /* 1.5 s: the tune is over */
        if (K.tune_n >= 2u)
            o_adopt_tune();
        else
            S.key_pending = (uint8_t)o_pc((int32_t)K.tune[0] - (int32_t)S.W->scale[0]);
        K.tune_n = 0;
    }
    if (o_tib() == 0u && K.canon_bars)
        K.canon_bars--;
}
void orr_key_down(uint8_t note, uint8_t vel)
{
    uint8_t h = K.rh, nx = (uint8_t)((h + 1u) % O_KR);
    if (nx == K.rt)
        return;
    K.rn[h] = (uint8_t)(note & 127u);
    K.rv[h] = vel ? (uint8_t)(vel & 127u) : 1u;
    K.rh = nx;
}
void orr_key_up(uint8_t note)
{
    uint8_t h = K.rh, nx = (uint8_t)((h + 1u) % O_KR);
    if (nx == K.rt)
        return;
    K.rn[h] = (uint8_t)(note & 127u);
    K.rv[h] = 0;
    K.rh = nx;
}

/* ---- the public calls ---- */
void orr_defaults(orr_params_t *p)
{
    p->energy = 0.55f;
    p->tension = 0.45f;
    p->motion = 0.4f;
    p->space = 0.5f;
    p->planets = 0.75f;
    p->drums = 0.7f;
    p->comets = 0.5f;
    p->form = 0.6f;
    p->tempo_bpm = 0.0f;
    p->world = 0;
    p->octave = 0;
    p->ext_clock = 0;
    p->_pad = 0;
}
static void o_take(const orr_params_t *p)
{
    orr_params_t d;
    if (!p) {
        orr_defaults(&d);
        p = &d;
    }
    S.p = *p;
    S.p.energy = o_clamp(S.p.energy, 0.0f, 1.0f);
    S.p.tension = o_clamp(S.p.tension, 0.0f, 1.0f);
    S.p.motion = o_clamp(S.p.motion, 0.0f, 1.0f);
    S.p.space = o_clamp(S.p.space, 0.0f, 1.0f);
    S.p.planets = o_clamp(S.p.planets, 0.0f, 1.0f);
    S.p.drums = o_clamp(S.p.drums, 0.0f, 1.0f);
    S.p.comets = o_clamp(S.p.comets, 0.0f, 1.0f);
    S.p.form = o_clamp(S.p.form, 0.0f, 1.0f);
    S.p.world &= 7u;
    S.p.octave = (int8_t)o_iclamp(S.p.octave, -3, 3);
}
void orr_init(uint32_t seed, const orr_params_t *p)
{
    uint8_t *b = (uint8_t *)&S;
    uint32_t i;
    for (i = 0; i < sizeof S; i++)
        b[i] = 0;
    o_take(p);
    S.r1 = seed * 2654435761u + 0x9E3779B9u;
    if (!S.r1)
        S.r1 = 1;
    S.r2 = S.r1 ^ 0x5BD1E995u;
    if (!S.r2)
        S.r2 = 7;
    o_r1();
    o_r2();
    S.world = S.world_next = S.p.world;
    S.W = &ORR_WORLDS[S.world];
    S.key = S.W->key;
    S.key_pending = O_NOKEY;
    S.last_flare = 9;
    o_set_spt();
    S.next_tick = 0.0f;
    S.ml = (uint8_t)(S.p.motion * 3.99f);
    S.prog = 0;                           /* (every world's first progression starts at home) */
    S.bars_left = 1;
    S.name[0][0] = S.name[1][0] = 0;
    S.ch.suffix = "";
    o_plan(1);
    o_energy();
    for (i = 0; i < ORR_MAX_PLANETS; i++)
        o_planet_cfg(i, 0);
    o_comet_reset();
    {
        uint8_t *k = (uint8_t *)&K;
        for (i = 0; i < sizeof K; i++)
            k[i] = 0;
    }
    o_keys_reset();
}
void orr_set(const orr_params_t *p)
{
    uint8_t w = S.world_next;
    o_take(p);
    S.world_next = p ? (uint8_t)(p->world & 7u) : w;
    if (S.world_next == S.world)
        o_set_spt();
}
void orr_advance(uint32_t n)
{
    uint32_t i;
    for (i = 0; i < S.nq; i++)            /* the last block is over */
        S.q[i].due -= (int32_t)S.last_n;
    S.last_n = n;
    S.samples += n;
    if (S.p.ext_clock)
        return;
    while (S.next_tick < (float)n) {
        o_tick_run((int32_t)S.next_tick);
        o_set_spt();
        S.next_tick += S.spt;
    }
    S.next_tick -= (float)n;
}
void orr_tick(void) { o_tick_run((int32_t)S.last_n); }
void orr_clock_pulse(void)
{
    uint32_t i, now = S.samples - S.last_n;
    if (S.pulse_seen && now != S.pulse_at) {  /* the tempo from the pulses (for the gates' lengths) */
        float spt = (float)(now - S.pulse_at) / (4.0f * (float)(S.pulse_n ? S.pulse_n : 1u));
        if (spt > 20.0f && spt < 2000.0f)
            S.ext_spt = S.ext_spt > 0.0f ? S.ext_spt + 0.25f * (spt - S.ext_spt) : spt;
        S.pulse_n = 0;
        S.pulse_at = now;
    } else if (!S.pulse_seen) {
        S.pulse_seen = 1;
        S.pulse_at = now;
    }
    S.pulse_n++;
    if (S.ext_spt > 0.0f)
        S.spt = S.ext_spt;
    for (i = 0; i < 4u; i++)
        orr_tick();
}
int orr_pop(orr_event_t *ev)
{
    int i, best = -1;
    for (i = 0; i < S.nq; i++) {
        const o_pend_t *e = &S.q[i];
        if (e->due >= (int32_t)S.last_n)
            continue;
        if (best < 0 || e->due < S.q[best].due ||
            (e->due == S.q[best].due && e->kind == ORR_EV_OFF && S.q[best].kind != ORR_EV_OFF))
            best = i;
    }
    if (best < 0)
        return 0;
    {
        const o_pend_t *e = &S.q[best];
        ev->offset = e->due > 0 ? (uint32_t)e->due : 0u;
        ev->gate = e->gate;
        ev->pan = (float)e->pan * (1.0f / 127.0f);
        ev->kind = e->kind;
        ev->part = e->part;
        ev->note = e->note;
        ev->vel = e->vel;
        ev->drum = e->drum;
        ev->flags = e->flags;
        ev->value = e->value;
        ev->_pad = 0;
    }
    S.q[best] = S.q[--S.nq];
    return 1;
}
void orr_macros(orr_macros_t *m)
{
    float bp = (float)o_tib() / (float)O_TPBAR;
    m->flare = S.flare;
    m->tension = S.tension;
    m->energy = S.se;
    m->bright = o_clamp(0.2f + 0.55f * S.se + 0.35f * S.tension + 0.4f * S.flare, 0.0f, 1.0f);
    m->space = o_clamp(S.p.space + 0.2f * S.flare + (S.se < 0.35f ? 0.1f : 0.0f), 0.0f, 1.0f);
    m->drums = (float)S.dl / 3.0f;
    m->beat = bp * 4.0f - floorf(bp * 4.0f);
    m->bar = bp;
}
void orr_align(void) { S.align_req = 1; }
void orr_restrike(void)
{
    S.nsun = 0;
    S.align_req = S.align_req;
    o_keys_reset();
    if (S.ch.n) {
        int32_t t = S.toff;
        S.toff = (int32_t)S.last_n;
        o_sun_update(1, 0, 0);
        S.toff = t;
    }
}
void orr_keys_clear(void) { o_keys_reset(); }
const char *orr_world_name(uint32_t w) { return ORR_WORLDS[w & 7u].name; }
float orr_world_bpm(uint32_t w) { return (float)ORR_WORLDS[w & 7u].bpm; }
uint32_t orr_time_samples(void) { return S.samples; }

void orr_view(orr_view_t *v)
{
    uint32_t k, j, tib = o_tib();
    float sx = 0.0f, sy = 0.0f, na = 0.0f, bp = (float)tib / (float)O_TPBAR;
    const char *nm = S.name[S.name_i];
    for (k = 0; k < ORR_MAX_PLANETS; k++) {
        const o_planet_t *pl = &S.pl[k];
        orr_planet_view_t *pv = &v->planet[k];
        int32_t per = (int32_t)pl->steps * pl->stick;
        float base = -0.5f * O_PI;        /* the conjunction lines them up at the front */
        pv->presence = pl->presence;
        pv->active = pl->presence > 0.02f;
        pv->radius = 0.3f + 0.17f * (float)k;
        pv->ecc = 0.04f + 0.05f * (float)(k % 3u);
        pv->tilt = 0.06f * ((float)k - 2.0f);
        pv->phase = per ? base + O_TWO_PI * (float)o_ppos(pl) / (float)per : 0.0f;
        pv->size = 0.3f + 0.15f * (float)k;
        pv->glow = pl->glow * (0.4f + 0.6f * pl->presence);
        pv->colour = pl->colour;
        pv->note = pl->last;
        pv->nbeads = 0;
        for (j = 0; j < pl->steps && pv->nbeads < ORR_MAX_BEADS; j++)
            if (pl->mask >> j & 1u) {
                pv->bead[pv->nbeads] = base + O_TWO_PI * (float)j / (float)pl->steps;
                pv->bead_glow[pv->nbeads] = pl->bglow[pv->nbeads];
                pv->nbeads++;
            }
        for (j = pv->nbeads; j < ORR_MAX_BEADS; j++)
            pv->bead[j] = pv->bead_glow[j] = 0.0f;
        if (pv->active) {
            sx += cosf(pv->phase);
            sy += sinf(pv->phase);
            na += 1.0f;
        }
    }
    v->align = na > 0.0f ? sqrtf(sx * sx + sy * sy) / na : 0.0f;
    v->sun_glow = o_clamp(0.35f + 0.4f * S.se + 0.25f * S.sun_bloom + 0.4f * S.flare, 0.0f, 1.0f);
    v->sun_corona = o_clamp(0.5f + 0.25f * sinf(O_TWO_PI * (bp * 0.5f + (float)(o_bar() & 1u) * 0.5f)) + 0.3f * S.tension +
                                0.5f * S.flare, 0.0f, 1.0f);
    v->moon_phase = O_TWO_PI * (float)(S.tick % (2u * O_TPBAR)) / (2.0f * (float)O_TPBAR);
    v->moon_radius = 0.6f;
    v->moon_glow = S.moon_glow;
    o_comet_view(v);
    v->tension = o_clamp(S.tension > v->align * 0.3f ? S.tension : v->align * 0.3f, 0.0f, 1.0f);
    v->flare = S.flare;
    v->beat_phase = bp * 4.0f;
    v->beat = (uint8_t)(tib / O_TPB);
    v->world = S.world;
    for (k = 0; k < 11u && nm[k]; k++)
        v->chord[k] = nm[k];
    v->chord[k] = 0;
    v->section = O_SEC[S.sec % ORR_NSEC];
    v->world_name = S.W ? S.W->name : "";
    v->bar_phase = bp;
    v->bar = o_bar();
    v->energy = S.se;
    v->section_id = S.sec;
    v->key = S.key;
    v->conj_bars = (uint8_t)(S.conj_bar > o_bar() && S.conj_bar - o_bar() < 255u ? S.conj_bar - o_bar() : 0u);
    v->_pad[0] = v->_pad[1] = 0;
    {
        const char *kn = S.W ? o_pcname(S.key) : "C";
        for (k = 0; k < 3u && kn[k]; k++)
            v->key_name[k] = kn[k];
        v->key_name[k] = 0;
    }
}
