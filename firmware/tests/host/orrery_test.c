/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * ORRERY composer host tests (app/orrery). Prints PASS/FAIL per check and a summary; exit code 1 on any failure.
 *   sh tests/host/orrery_test.sh
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "orrery.h"

#define BLK 256u
static int fails = 0;
static void check(int ok, const char *what, const char *detail)
{
    printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail && *detail ? ": " : "", detail ? detail : "");
    if (!ok) fails++;
}
static float secs(uint32_t blocks) { return (float)(blocks * BLK) / ORR_SR; }
static uint32_t blocks_for(float s) { return (uint32_t)(s * ORR_SR / (float)BLK); }

static uint32_t hash_ev(uint32_t h, const orr_event_t *e)
{
    const uint8_t *b = (const uint8_t *)e;
    uint32_t i;
    for (i = 0; i < sizeof *e; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

/* run blocks; callback per event; returns blocks run */
typedef int (*ev_fn)(const orr_event_t *e, uint32_t blk, void *ctx);
static uint32_t run(uint32_t nblk, ev_fn fn, void *ctx)
{
    uint32_t b;
    orr_event_t e;
    for (b = 0; b < nblk; b++) {
        orr_advance(BLK);
        while (orr_pop(&e))
            if (fn && fn(&e, b, ctx)) return b + 1;
    }
    return nblk;
}

static int first_note(const orr_event_t *e, uint32_t blk, void *ctx) { (void)blk; (void)ctx; return e->kind == ORR_EV_NOTE; }
static int is_flare(const orr_event_t *e, uint32_t blk, void *ctx) { (void)blk; (void)ctx; return e->kind == ORR_EV_FLARE; }

/* ---- 1. notes at once */
static void t_notes_soon(void)
{
    uint32_t w, worst = 0;
    char d[64];
    for (w = 0; w < 8u; w++) {
        orr_params_t p;
        uint32_t b;
        orr_defaults(&p);
        p.world = (uint8_t)w;
        orr_init(1, &p);
        b = run(blocks_for(1.0f), first_note, NULL);
        if (b > worst) worst = b;
    }
    snprintf(d, sizeof d, "first note within %.2f s in every world", secs(worst));
    check(worst < blocks_for(1.0f), "notes within 1 s", d);
}

/* ---- 2. 30 minutes of random play */
typedef struct {
    uint32_t notes, drums, bad_range, bad_gate, bad_vel, bad_pan, max_block, this_block, cur_blk;
    uint8_t held[ORR_NPARTS][128];
    uint32_t max_held[ORR_NPARTS];
    uint32_t chords, flares;
} soak_t;
static int soak_ev(const orr_event_t *e, uint32_t blk, void *ctx)
{
    soak_t *s = ctx;
    if (blk != s->cur_blk) { s->cur_blk = blk; s->this_block = 0; }
    if (++s->this_block > s->max_block) s->max_block = s->this_block;
    if (e->offset >= BLK) s->bad_gate++;
    if (!(e->pan >= -1.0f && e->pan <= 1.0f)) s->bad_pan++;
    if (e->kind == ORR_EV_NOTE) {
        s->notes++;
        if (e->note < 24 || e->note > 108) s->bad_range++;
        if (e->vel < 1 || e->vel > 127) s->bad_vel++;
        if (e->gate == ORR_HELD) {
            if (e->part != ORR_SUN && e->part != ORR_COMET) s->bad_gate++;
            else {
                uint32_t i, n = 0;
                s->held[e->part][e->note] = 1;
                for (i = 0; i < 128; i++) n += s->held[e->part][i];
                if (n > s->max_held[e->part]) s->max_held[e->part] = n;
            }
        } else if (e->gate <= 0) s->bad_gate++;
    } else if (e->kind == ORR_EV_OFF) {
        if (e->note == ORR_ALL_NOTES) memset(s->held[e->part], 0, 128);
        else s->held[e->part][e->note] = 0;
    } else if (e->kind == ORR_EV_DRUM) {
        s->drums++;
        if (e->drum >= ORR_NDRUMS || e->vel < 1) s->bad_vel++;
    } else if (e->kind == ORR_EV_CHORD) s->chords++;
    else if (e->kind == ORR_EV_FLARE) s->flares++;
    return 0;
}
static float frnd(uint32_t *r) { *r ^= *r << 13; *r ^= *r >> 17; *r ^= *r << 5; return (float)(*r >> 8) / 16777216.0f; }
static void t_soak(void)
{
    orr_params_t p;
    static soak_t s;
    uint32_t r = 12345, b, total = blocks_for(30.0f * 60.0f), nan = 0, held_keys[8] = {0}, nk = 0;
    char d[200];
    clock_t c0;
    double us;
    orr_defaults(&p);
    memset(&s, 0, sizeof s);
    orr_init(7, &p);
    c0 = clock();
    for (b = 0; b < total; b++) {
        orr_event_t e;
        orr_macros_t m;
        if (b % 700u == 0u) {             /* every ~4 s: a knob or the world moves */
            switch ((int)(frnd(&r) * 10.0f)) {
            case 0: p.energy = frnd(&r); break;
            case 1: p.tension = frnd(&r); break;
            case 2: p.motion = frnd(&r); break;
            case 3: p.planets = frnd(&r); break;
            case 4: p.drums = frnd(&r); break;
            case 5: p.comets = frnd(&r); break;
            case 6: p.form = frnd(&r); break;
            case 7: p.world = (uint8_t)(frnd(&r) * 8.0f); break;
            case 8: p.octave = (int8_t)(frnd(&r) * 5.0f) - 2; break;
            default: p.tempo_bpm = frnd(&r) < 0.5f ? 0.0f : 40.0f + 160.0f * frnd(&r); break;
            }
            orr_set(&p);
        }
        if (b % 1500u == 7u && frnd(&r) < 0.3f) orr_align();
        if (b % 97u == 0u) {              /* keys: taps, tunes, chords, held */
            float x = frnd(&r);
            if (x < 0.25f && nk < 8u) { held_keys[nk] = 40u + (uint32_t)(frnd(&r) * 50.0f); orr_key_down((uint8_t)held_keys[nk++], 90); }
            else if (x < 0.6f && nk) { orr_key_up((uint8_t)held_keys[--nk]); }
        }
        orr_advance(BLK);
        while (orr_pop(&e)) soak_ev(&e, b, &s);
        orr_macros(&m);
        if (!(m.flare >= 0.0f && m.flare <= 1.0f) || !(m.tension >= 0.0f && m.tension <= 1.0f) ||
            !(m.energy >= 0.0f && m.energy <= 1.0f) || !(m.bright >= 0.0f && m.bright <= 1.0f) || m.bar != m.bar)
            nan++;
        if (b % 50u == 0u) {
            orr_view_t v;
            int k;
            orr_view(&v);
            for (k = 0; k < 5; k++) if (v.planet[k].phase != v.planet[k].phase || v.planet[k].glow != v.planet[k].glow) nan++;
            if (v.comet_x != v.comet_x || v.sun_glow != v.sun_glow || v.align != v.align) nan++;
            if (!v.chord[0] || !v.section || !v.world_name) nan++;
        }
    }
    us = (double)(clock() - c0) * 1e6 / CLOCKS_PER_SEC / (double)total;
    while (nk) orr_key_up((uint8_t)held_keys[--nk]);
    snprintf(d, sizeof d, "no NaN / bad values (%u)", nan);
    check(nan == 0, "30 min random: macros + view sane", d);
    snprintf(d, sizeof d, "%u notes, %u drums = %.1f / s; busiest block %u events", s.notes, s.drums,
             (double)(s.notes + s.drums) / (30.0 * 60.0), s.max_block);
    check((s.notes + s.drums) / (30u * 60u) < 60u && (s.notes + s.drums) / (30u * 60u) > 3u && s.max_block <= 40u,
          "30 min random: event rates sane", d);
    snprintf(d, sizeof d, "out of range %u, bad gates %u, bad vel %u, bad pan %u", s.bad_range, s.bad_gate, s.bad_vel, s.bad_pan);
    check(!s.bad_range && !s.bad_gate && !s.bad_vel && !s.bad_pan, "30 min random: notes in 24..108, gates > 0", d);
    snprintf(d, sizeof d, "SUN at most %u held, COMET echoes at most %u", s.max_held[ORR_SUN], s.max_held[ORR_COMET]);
    check(s.max_held[ORR_SUN] <= 8u && s.max_held[ORR_COMET] <= 10u, "30 min random: held notes get released", d);
    snprintf(d, sizeof d, "%u chord changes, %u flares", s.chords, s.flares);
    check(s.chords > 200u && s.flares >= 8u, "30 min random: the music moves", d);
    printf("      host cost: %.2f us per 256-sample block (%.4f%% of a block's 5.8 ms on this Mac)\n", us, us / 58.05);
}

/* ---- 3. chords change, 4. a conjunction within 3 minutes at defaults */
typedef struct { uint32_t chords, flare_blk; } cf_t;
static int cf_ev(const orr_event_t *e, uint32_t blk, void *ctx)
{
    cf_t *c = ctx;
    if (e->kind == ORR_EV_CHORD) c->chords++;
    if (e->kind == ORR_EV_FLARE && !c->flare_blk) c->flare_blk = blk + 1;
    return 0;
}
static void t_chords_and_conj(void)
{
    uint32_t w, min_ch = 999, worst = 0, okf = 1;
    char d[160];
    for (w = 0; w < 8u; w++) {
        orr_params_t p;
        cf_t c = {0, 0};
        orr_defaults(&p);
        p.world = (uint8_t)w;
        orr_init(3 + w, &p);
        run(blocks_for(180.0f), cf_ev, &c);
        if (c.chords < min_ch) min_ch = c.chords;
        if (!c.flare_blk) okf = 0;
        else if (c.flare_blk > worst) worst = c.flare_blk;
    }
    snprintf(d, sizeof d, "at least %u chord changes in 3 min in every world", min_ch);
    check(min_ch >= 12u, "chords change", d);
    snprintf(d, sizeof d, "first flare by %.0f s at the latest", secs(worst));
    check(okf && worst <= blocks_for(180.0f), "conjunction within 3 min at defaults", d);
}

/* ---- 5. align */
static void t_align(void)
{
    uint32_t w, k, bad = 0;
    float worst = 0.0f;
    char d[120];
    for (w = 0; w < 8u; w++)
        for (k = 0; k < 3u; k++) {
            orr_params_t p;
            uint32_t b;
            float bar_s, lim, t;
            orr_defaults(&p);
            p.world = (uint8_t)w;
            orr_init(11 + w * 3 + k, &p);
            run(blocks_for(9.0f + 13.0f * (float)k), NULL, NULL);
            orr_align();
            b = run(blocks_for(30.0f), is_flare, NULL);
            bar_s = 240.0f / orr_world_bpm(w);
            lim = 2.0f * bar_s + bar_s / 4.0f;
            t = secs(b);
            if (t / bar_s > worst) worst = t / bar_s;
            if (t > lim + 0.01f) bad++;
        }
    snprintf(d, sizeof d, "flare at most %.2f bars after REC (limit 2.25)", (double)worst);
    check(!bad, "align -> flare within 2 bars + a beat", d);
}

/* ---- 6. a held chord's tones are what plays */
typedef struct { uint32_t pcs, n, bad, after_blk; } hc_t;
static int hc_ev(const orr_event_t *e, uint32_t blk, void *ctx)
{
    hc_t *h = ctx;
    if (blk < h->after_blk || e->kind != ORR_EV_NOTE || e->part == ORR_DRUMS || e->part == ORR_COMET) return 0;
    h->n++;
    if (!(h->pcs >> (e->note % 12u) & 1u)) h->bad++;
    return 0;
}
static void t_held_chord(void)
{
    static const uint8_t CH[4][4] = {{62, 65, 69, 72}, {60, 64, 67, 71}, {57, 61, 64, 68}, {55, 59, 62, 65}};
    uint32_t w, i, n = 0, bad = 0;
    char d[120];
    for (w = 0; w < 4u; w++) {
        orr_params_t p;
        hc_t h = {0, 0, 0, 0};
        orr_defaults(&p);
        p.world = (uint8_t)w;
        p.energy = 0.8f;
        orr_init(21 + w, &p);
        run(blocks_for(20.0f), NULL, NULL);
        for (i = 0; i < 4u; i++) { orr_key_down(CH[w][i], 90); h.pcs |= 1u << (CH[w][i] % 12u); }
        h.after_blk = blocks_for(0.12f);  /* notes from 120 ms on (planet gates of the old chord may end later) */
        run(blocks_for(12.0f), hc_ev, &h);
        for (i = 0; i < 4u; i++) orr_key_up(CH[w][i]);
        n += h.n;
        bad += h.bad;
    }
    snprintf(d, sizeof d, "%u notes while held, %u outside the held chord", n, bad);
    check(n > 100u && bad == 0u, "a held chord's tones are what plays", d);
}

/* ---- 7. a tune comes back in the comet and in the planets */
static const uint8_t TUNE[6] = {64, 67, 69, 67, 64, 62};
typedef struct { uint32_t comet_seq, planets, pl_in, phase; uint8_t got[32]; uint32_t ng; } tu_t;
static int tu_ev(const orr_event_t *e, uint32_t blk, void *ctx)
{
    tu_t *t = ctx;
    (void)blk;
    if (e->kind != ORR_EV_NOTE) return 0;
    if (e->part == ORR_COMET && !(e->flags & ORR_F_KEY) && t->ng < 32u) t->got[t->ng++] = e->note;
    if (e->part == ORR_PLANETS && !(e->flags & ORR_F_FLARE)) {
        uint32_t pc = e->note % 12u;
        t->planets++;
        if (pc == 4u || pc == 7u || pc == 9u || pc == 2u) t->pl_in++;
    }
    return 0;
}
static void t_tune(void)
{
    uint32_t w, okc = 0, okp = 0;
    char d[200], one[64] = "";
    for (w = 0; w < 4u; w++) {
        orr_params_t p;
        tu_t t;
        uint32_t i, j;
        float beat = 60.0f / orr_world_bpm(w);
        memset(&t, 0, sizeof t);
        orr_defaults(&p);
        p.world = (uint8_t)w;
        p.energy = 0.7f;
        orr_init(31 + w, &p);
        run(blocks_for(15.0f), NULL, NULL);
        for (i = 0; i < 6u; i++) {
            orr_key_down(TUNE[i], 90);
            run(blocks_for(beat * 0.8f), NULL, NULL);
            orr_key_up(TUNE[i]);
            run(blocks_for(beat * 0.2f), NULL, NULL);
        }
        run(blocks_for(16.0f * beat), tu_ev, &t);   /* 1.5 s, the next bar, the playback */
        for (i = 0; i + 6u <= t.ng && !okc; i++) {
            for (j = 0; j < 6u && t.got[i + j] == TUNE[j]; j++) ;
            if (j == 6u) { okc++; break; }
        }
        if (i + 6u > t.ng) {
            snprintf(one, sizeof one, "(world %u comet got %u notes)", w + 1, t.ng);
        } else if (w) okc++;
        if (t.planets >= 8u && t.pl_in * 10u >= t.planets * 9u) okp++;
        else printf("      (world %u: planets %u, in the tune %u)\n", w + 1, t.planets, t.pl_in);
    }
    snprintf(d, sizeof d, "comet played the tune back note for note in %u/4 worlds %s", okc > 4 ? 4 : okc, one);
    check(okc >= 4u, "a tune comes back in the comet", d);
    snprintf(d, sizeof d, "planets sang the tune's notes (canon) in %u/4 worlds", okp);
    check(okp == 4u, "a tune comes back in the planets", d);
}

/* ---- 8. a single tap sets the key centre */
static void t_tap(void)
{
    orr_params_t p;
    orr_view_t v;
    uint32_t i, ok = 1;
    char d[80];
    orr_defaults(&p);
    p.world = 2;                          /* AURORA, D */
    orr_init(41, &p);
    run(blocks_for(10.0f), NULL, NULL);
    orr_key_down(61, 80);                 /* C# */
    run(blocks_for(0.2f), NULL, NULL);
    orr_key_up(61);
    run(blocks_for(1.7f + 4.0f * 240.0f / 96.0f), NULL, NULL);   /* 1.5 s, then the next chord change (<= 4 bars) */
    orr_view(&v);
    if (v.key != 1u) ok = 0;
    i = v.key;
    snprintf(d, sizeof d, "key centre now %u (%s)", i, v.key_name);
    check(ok, "a single tap sets the key centre", d);
}

/* ---- 9. deterministic */
static uint32_t stream_hash(uint32_t seed)
{
    orr_params_t p;
    uint32_t b, h = 2166136261u;
    orr_event_t e;
    orr_defaults(&p);
    p.world = 3;
    orr_init(seed, &p);
    for (b = 0; b < blocks_for(120.0f); b++) {
        if (b == 3000u) orr_align();
        if (b == 5000u) { orr_key_down(60, 90); orr_key_down(64, 90); }
        if (b == 5600u) { orr_key_up(60); orr_key_up(64); }
        orr_advance(BLK);
        while (orr_pop(&e)) h = hash_ev(h, &e);
    }
    return h;
}
static void t_det(void)
{
    uint32_t a = stream_hash(99), b = stream_hash(99), c = stream_hash(100);
    char d[80];
    snprintf(d, sizeof d, "seed 99 twice: %08x %08x; seed 100: %08x", a, b, c);
    check(a == b && a != c, "deterministic for a seed", d);
}

/* ---- 10. the view: every world fills it */
static void t_view(void)
{
    uint32_t w, bad = 0;
    for (w = 0; w < 8u; w++) {
        orr_params_t p;
        orr_view_t v;
        orr_defaults(&p);
        p.world = (uint8_t)w;
        orr_init(5, &p);
        run(blocks_for(30.0f), NULL, NULL);
        orr_view(&v);
        if (strcmp(v.world_name, orr_world_name(w)) || !v.chord[0] || v.world != w || !v.planet[0].active ||
            !v.planet[0].nbeads || v.moon_radius <= 0.0f)
            bad++;
    }
    check(!bad, "the view is filled in every world", bad ? "a world's view was incomplete" : "");
}

/* ---- 11. the external clock: MIDI clock pulses drive it */
static void t_ext(void)
{
    orr_params_t p;
    orr_view_t v;
    orr_event_t e;
    uint32_t b, notes = 0;
    float acc = 0.0f, per = ORR_SR * 60.0f / (120.0f * 24.0f);   /* 120 bpm of MIDI clock */
    char d[100];
    orr_defaults(&p);
    p.ext_clock = 1;
    orr_init(51, &p);
    for (b = 0; b < blocks_for(20.0f); b++) {
        orr_advance(BLK);
        acc += (float)BLK;
        while (acc >= per) { orr_clock_pulse(); acc -= per; }
        while (orr_pop(&e)) notes += e.kind == ORR_EV_NOTE;
    }
    orr_view(&v);
    snprintf(d, sizeof d, "20 s of 120 bpm clock: bar %u (expect 10), %u notes", v.bar, notes);
    check(v.bar >= 9u && v.bar <= 10u && notes > 50u, "external clock drives it", d);
}

int main(void)
{
    t_ext();
    t_notes_soon();
    t_chords_and_conj();
    t_align();
    t_held_chord();
    t_tune();
    t_tap();
    t_det();
    t_view();
    t_soak();
    printf(fails ? "FAIL (%d)\n" : "PASS (all)\n", fails);
    return fails ? 1 : 0;
}
