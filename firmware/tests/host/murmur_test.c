/* SPDX-License-Identifier: MPL-2.0 */
/* Host harness for the Murmur engine (app/murmur/murmur.c).
 *   murmur_test run <seed> <ticks> [script]   print every event, state changes and a checksum every 1000 ticks
 *   murmur_test self                          fixed self-test (prints PASS/FAIL, exit status 0/1)
 *   murmur_test bench [ticks]                 time murmur_tick with all 12 birds flying
 * Output format (identical to tests/host/murmur_js_dump.js):
 *   "tick kind bird note vel dur gen mass state focus"   one line per event
 *   "S tick STATE state_changes bar"                     after a tick that changed the state
 *   "C tick hash"                                        after every 1000th tick (FNV over the whole flock)
 * Script file: lines "tick id value" applied just before that tick; id -1 = murmur_scatter_now, -2 = murmur_clock_pulse;
 * '#' comments.
 * The host test may use 64-bit maths; the engine may not.
 */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../app/murmur/murmur.h"

typedef struct { long tick; int id; long v; } action_t;

static action_t *load_script(const char *path, int *n_out)
{
    FILE *f;
    char line[256];
    action_t *a = NULL;
    int n = 0, cap = 0;
    *n_out = 0;
    if (!path) return NULL;
    f = fopen(path, "r");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    while (fgets(line, sizeof line, f)) {
        long t, v; int id;
        if (line[0] == '#' || sscanf(line, "%ld %d %ld", &t, &id, &v) != 3) continue;
        if (n == cap) { cap = cap ? cap * 2 : 256; a = realloc(a, (size_t)cap * sizeof *a); if (!a) exit(2); }
        a[n].tick = t; a[n].id = id; a[n].v = v; n++;
    }
    fclose(f);
    *n_out = n;
    return a;
}

static uint32_t fnv(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

static uint32_t flock_hash(const murmur_t *e)
{
    uint32_t h = 0x811C9DC5u;
    int i;
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) {
        const murmur_bird_t *b = &e->birds[i];
        h = fnv(h, b->alive); h = fnv(h, b->core); h = fnv(h, b->gen); h = fnv(h, b->mass);
        h = fnv(h, (uint32_t)b->home); h = fnv(h, (uint32_t)b->last); h = fnv(h, (uint32_t)b->life);
        h = fnv(h, (uint32_t)b->refr); h = fnv(h, (uint32_t)b->wtimer);
        h = fnv(h, (uint32_t)b->th); h = fnv(h, (uint32_t)b->y); h = fnv(h, (uint32_t)b->vth); h = fnv(h, (uint32_t)b->vy);
        h = fnv(h, (uint32_t)b->wth); h = fnv(h, (uint32_t)b->wy); h = fnv(h, (uint32_t)b->tth); h = fnv(h, (uint32_t)b->ty);
    }
    for (i = 0; i < MURMUR_MAX_SLOTS; i++) {
        const murmur_slot_t *s = &e->mem[i];
        h = fnv(h, s->on); h = fnv(h, (uint32_t)s->note); h = fnv(h, s->vel); h = fnv(h, (uint32_t)s->owner); h = fnv(h, s->gen);
    }
    h = fnv(h, (uint32_t)e->phase); h = fnv(h, (uint32_t)e->focus_acc); h = fnv(h, e->bar); h = fnv(h, e->lock_bars);
    h = fnv(h, (uint32_t)e->scatter_bars); h = fnv(h, (uint32_t)e->chirp_cool);
    h = fnv(h, e->rng_wind.s); h = fnv(h, e->rng_ev.s); h = fnv(h, e->rng_grow.s); h = fnv(h, e->rng_flock.s);
    return h;
}

static int cmd_run(uint32_t seed, long ticks, const char *script)
{
    static murmur_t e;
    murmur_ev_t ev;
    int n_act, ai = 0, last_state;
    long t;
    action_t *act = load_script(script, &n_act);
    murmur_init(&e, seed);
    last_state = e.state;
    printf("S 0 %s %u %u\n", murmur_state_names[e.state], e.state_changes, e.bar);
    for (t = 0; t < ticks; t++) {
        while (ai < n_act && act[ai].tick <= t) {
            if (act[ai].id == -2) murmur_clock_pulse(&e);
            else if (act[ai].id < 0) murmur_scatter_now(&e);
            else murmur_set_param(&e, act[ai].id, (int32_t)act[ai].v);
            ai++;
        }
        murmur_tick(&e);
        while (murmur_pop(&e, &ev))
            printf("%u %u %u %u %u %u %u %u %u %d\n", ev.tick, ev.kind, ev.bird, ev.note, ev.vel, ev.dur,
                   ev.gen, ev.mass, ev.state, ev.focus);
        if (e.state != last_state) {
            printf("S %ld %s %u %u\n", t, murmur_state_names[e.state], e.state_changes, e.bar);
            last_state = e.state;
        }
        if ((t + 1) % 1000 == 0) printf("C %ld %08x\n", t, flock_hash(&e));
    }
    free(act);
    return 0;
}

/* ---- self-test ---- */
static int fails;
static void check(int ok, const char *what)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static uint32_t run_hash(uint32_t seed, long ticks, int *states_seen, int *in_scale, long *events)
{
    static murmur_t e;
    murmur_ev_t ev;
    uint32_t h = 0x811C9DC5u;
    long t;
    murmur_init(&e, seed);
    if (states_seen) states_seen[e.state] = 1;
    for (t = 0; t < ticks; t++) {
        murmur_tick(&e);
        if (states_seen) states_seen[e.state] = 1;
        while (murmur_pop(&e, &ev)) {
            int s = ev.note - MURMUR_BASE_NOTE - e.p[MP_ROOT];
            int th = 255 - (int)(((int64_t)e.p[MP_HARMONY] * 222) >> 15);
            const uint8_t *w = murmur_scale_weights[e.p[MP_SCALE]];
            if (in_scale && (s < 0 || s >= MURMUR_NOTE_SPAN || w[s % 12] < th || w[s % 12] <= 32)) *in_scale = 0;
            if (events) (*events)++;
            h = fnv(h, ev.tick); h = fnv(h, ev.kind); h = fnv(h, ev.bird); h = fnv(h, ev.note);
            h = fnv(h, ev.vel); h = fnv(h, ev.dur);
        }
        h = fnv(h, flock_hash(&e));
    }
    return h;
}

static int cmd_self(void)
{
    static murmur_t e, f;
    int seen[MST_COUNT] = { 0 }, in_scale = 1, bpm, ok, i;
    long events = 0;
    uint32_t h1, h2, h3;
    murmur_ev_t ev, first[MURMUR_MAX_EVENTS];
    int nfirst = 0, n;

    printf("murmur self-test (sizeof(murmur_t) = %u bytes)\n", (unsigned)sizeof(murmur_t));

    /* beam increment == floor(bpm * 2^24 / 240000) for every allowed tempo */
    ok = 1;
    for (bpm = 20; bpm <= 160; bpm++) {
        int32_t want = (int32_t)(((int64_t)bpm << 24) / 240000), got;
        murmur_init(&e, 1);
        murmur_set_param(&e, MP_SPIN, bpm);
        e.phase = 0;
        murmur_tick(&e);
        got = e.phase;
        if (got != want) { ok = 0; printf("    bpm %d: inc %d, want %d\n", bpm, got, want); }
    }
    check(ok, "beam increment exact for Spin 20..160");

    h1 = run_hash(1, 600000, seen, &in_scale, &events);
    check(seen[MST_WANDER] && seen[MST_FLOCK] && seen[MST_MOTIF] && seen[MST_SCATTER],
          "seed 1, default params: WANDER, FLOCK, MOTIF and SCATTER all reached in 10 minutes");
    check(in_scale && events > 0, "every note is in the scale and allowed by Harmony");
    printf("    (%ld events)\n", events);
    h2 = run_hash(1, 600000, NULL, NULL, NULL);
    check(h1 == h2, "same seed => same output");
    h3 = run_hash(2, 600000, NULL, NULL, NULL);
    check(h1 != h3, "different seed => different output");

    /* ring: oldest first, and 32 pending events is the limit (later ones are dropped) */
    murmur_init(&e, 7);
    murmur_init(&f, 7);
    for (i = 0; i < 200000; i++) {
        murmur_tick(&e);
        murmur_tick(&f);
        while (nfirst < MURMUR_MAX_EVENTS && murmur_pop(&f, &ev)) first[nfirst++] = ev;
        while (murmur_pop(&f, &ev)) { }
    }
    ok = nfirst == MURMUR_MAX_EVENTS && e.ev_count == MURMUR_MAX_EVENTS;
    for (n = 0; murmur_pop(&e, &ev); n++)
        if (n >= nfirst || memcmp(&ev, &first[n], sizeof ev) != 0) ok = 0;
    check(ok && n == MURMUR_MAX_EVENTS, "event ring keeps the oldest 32 and pops them in order");

    /* clamps */
    murmur_init(&e, 1);
    murmur_set_param(&e, MP_BIRDS, 99);   ok = e.p[MP_BIRDS] == 8;
    murmur_set_param(&e, MP_BIRDS, 0);    ok = ok && e.p[MP_BIRDS] == 1;
    murmur_set_param(&e, MP_SPIN, 5);     ok = ok && e.p[MP_SPIN] == 20;
    murmur_set_param(&e, MP_SPIN, 500);   ok = ok && e.p[MP_SPIN] == 160;
    murmur_set_param(&e, MP_STEPS, 10);   ok = ok && e.p[MP_STEPS] == 16;
    murmur_set_param(&e, MP_STEPS, 12);   ok = ok && e.p[MP_STEPS] == 12;
    murmur_set_param(&e, MP_SETTLE, -3);  ok = ok && e.p[MP_SETTLE] == 0;
    murmur_set_param(&e, MP_SETTLE, 99999); ok = ok && e.p[MP_SETTLE] == 32767;
    murmur_set_param(&e, MP_SCALE, 12);   ok = ok && e.p[MP_SCALE] == MURMUR_SCALE_COUNT - 1;
    murmur_set_param(&e, MP_ROOT, -1);    ok = ok && e.p[MP_ROOT] == 0;
    check(ok, "parameter clamps match the JS");

    /* the pool mask: only the mask's notes; a note the scale lacks (E in C Dorian) sings at a high Harmony */
    {
        int pcs[12] = { 0 }, only = 1;
        murmur_init(&e, 3);
        murmur_set_param(&e, MP_MASK, 0x090);              /* E and G; the root comes in by itself */
        ok = e.p[MP_MASK] == 0x091;
        murmur_set_param(&e, MP_HARMONY, 32767);
        for (i = 0; i < 300000; i++) {
            murmur_tick(&e);
            while (murmur_pop(&e, &ev)) {
                int pc = (ev.note - MURMUR_BASE_NOTE - e.p[MP_ROOT]) % 12;
                pcs[pc]++;
                if (!(0x091 >> pc & 1)) only = 0;
            }
        }
        check(ok && only && pcs[0] && pcs[4] && pcs[7], "pool mask: only its notes (root, E, G), E (not in Dorian) too");
        murmur_init(&e, 3);
        murmur_init(&f, 3);
        murmur_set_param(&f, MP_MASK, MURMUR_MASK_ALL);
        ok = memcmp(e.wt, murmur_scale_weights[2], 12) == 0 && memcmp(f.wt, e.wt, 12) == 0;
        check(ok, "pool mask: all 12 = the scale's own weights");
    }

    /* hold: once a motif is held, no scatter (Slip max, Scatter! pressed, birds leaving) and its notes stay */
    {
        int8_t notes[MURMUR_MAX_SLOTS];
        uint16_t was = 0;
        int scattered = 0, kept = 1, k;
        murmur_init(&e, 1);
        murmur_set_param(&e, MP_SETTLE, 30000);
        for (i = 0; i < 600000 && e.state != MST_MOTIF; i++) { murmur_tick(&e); while (murmur_pop(&e, &ev)) { } }
        ok = e.state == MST_MOTIF;
        murmur_set_param(&e, MP_HOLD, 1);
        for (k = 0; k < MURMUR_MAX_SLOTS; k++) { notes[k] = e.mem[k].note; if (e.mem[k].on) was = (uint16_t)(was | 1u << k); }
        ok = ok && e.hold_mask == was && was != 0;
        murmur_set_param(&e, MP_SLIP, 32767);
        murmur_set_param(&e, MP_GROW, 32767);
        for (i = 0; i < 300000; i++) {
            if (i % 20000 == 0) murmur_scatter_now(&e);
            if (i == 100000) murmur_set_param(&e, MP_BIRDS, 1);
            murmur_tick(&e);
            while (murmur_pop(&e, &ev)) { }
            if (e.state == MST_SCATTER) scattered = 1;
        }
        for (k = 0; k < MURMUR_MAX_SLOTS; k++)
            if ((was >> k & 1) && (!e.mem[k].on || e.mem[k].note != notes[k])) kept = 0;
        check(ok && !scattered && kept, "hold: no scatter, the held notes kept (Slip max, Scatter!, birds leaving)");
        murmur_set_param(&e, MP_HOLD, 0);
        for (i = 0; i < 200000 && !scattered; i++) { murmur_tick(&e); while (murmur_pop(&e, &ev)) { } if (e.state == MST_SCATTER) scattered = 1; }
        check(scattered && e.hold_mask == 0, "hold let go: it scatters again");
    }

    /* external clock: 120 BPM pulses (20.8 ticks apart): a bar every 96, the pace measured, the beam never ahead */
    {
        int32_t pulses = 0, ahead = 0, tpb;
        uint32_t bar0;
        murmur_init(&e, 1);
        murmur_set_param(&e, MP_CLOCK, 1);
        bar0 = e.bar;
        for (i = 0; i < 40000; i++) {
            if (i * 6 / 125 != (i - 1) * 6 / 125 || i == 0) { murmur_clock_pulse(&e); pulses++; }   /* 125/6 ticks apart */
            murmur_tick(&e);
            while (murmur_pop(&e, &ev)) { }
            if (e.clk_k >= 0 && e.phase >= (e.clk_k + 1) * 174762) ahead = 1;
        }
        tpb = murmur_ticks_per_bar(&e);
        check(e.bar - bar0 == (uint32_t)((pulses - 1) / 96) && !ahead && tpb > 1960 && tpb < 2040,
              "external clock: a bar every 96 pulses, 120 BPM measured, the beam never past the next pulse");
        printf("    (%d pulses, %u bars, %d ticks a bar)\n", pulses, e.bar - bar0, tpb);
    }

    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}

/* ---- bench: worst case, all 12 birds flying ---- */
static int cmd_bench(long ticks)
{
    static murmur_t e;
    murmur_ev_t ev;
    struct timespec t0, t1;
    long t, alive_sum = 0, events = 0;
    double ns;
    int i;
    murmur_init(&e, 12345);
    e.p[MP_BIRDS] = MURMUR_MAX_BIRDS;          /* bench only: bypass the 1..8 clamp so 12 core birds fly */
    for (t = 0; t < 400000; t++) { murmur_tick(&e); while (murmur_pop(&e, &ev)) { } }
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (t = 0; t < ticks; t++) {
        murmur_tick(&e);
        while (murmur_pop(&e, &ev)) events++;
        if ((t & 1023) == 0) for (i = 0; i < MURMUR_MAX_BIRDS; i++) alive_sum += e.birds[i].alive;
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    ns = (double)(t1.tv_sec - t0.tv_sec) * 1e9 + (double)(t1.tv_nsec - t0.tv_nsec);
    printf("bench: %ld ticks, %.1f ns per tick, avg birds alive %.2f, %ld events\n", ticks, ns / (double)ticks,
           (double)alive_sum / (double)((ticks + 1023) / 1024), events);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "run") == 0)
        return cmd_run((uint32_t)strtoul(argv[2], NULL, 0), strtol(argv[3], NULL, 0), argc >= 5 ? argv[4] : NULL);
    if (argc >= 2 && strcmp(argv[1], "self") == 0) return cmd_self();
    if (argc >= 2 && strcmp(argv[1], "bench") == 0) return cmd_bench(argc >= 3 ? strtol(argv[2], NULL, 0) : 10000000L);
    fprintf(stderr, "usage: %s run <seed> <ticks> [script] | self | bench [ticks]\n", argv[0]);
    return 2;
}
