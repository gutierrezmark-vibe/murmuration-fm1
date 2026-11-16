/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Host tests for the bounce engine (firmware/app/bounce). Build and run: sh tests/host/bounce_test.sh
 *   bounce_test              all checks + musical summary + timing; exit 1 on any FAIL
 *   bounce_test dump S MS [N]   print every note for seeds S..S+N-1 (default N = 1), defaults, MS ms each,
 *                               each seed after a "seed S" line (for the C-vs-JS comparison)
 */
#include "bounce.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails = 0;
#define CHECK(cond, ...) do { if (cond) { printf("  PASS "); } else { printf("  FAIL "); fails++; } \
                              printf(__VA_ARGS__); printf("\n"); } while (0)

static uint32_t trng = 12345u;
static uint32_t tr(void) { trng ^= trng << 13; trng ^= trng >> 17; trng ^= trng << 5; return trng; }
static float tf(void) { return (float)(tr() >> 8) * (1.0f / 16777216.0f); }

/* every active ball inside the drawn shape (independent of the engine's own tables), nothing NaN */
static int world_ok(const bn_view_t *v, float tol, int *n_active) {
    int i, k, n = 0;
    for (i = 0; i < BN_MAX_BALLS; i++) {
        const bn_ball_view *b = &v->ball[i];
        if (!b->active) continue;
        n++;
        if (b->x != b->x || b->y != b->y || fabsf(b->x) > 2.0f || fabsf(b->y) > 2.0f) return 0;
        for (k = 0; k < v->sides; k++) {
            float ex = v->vx[k + 1] - v->vx[k], ey = v->vy[k + 1] - v->vy[k];
            float len = sqrtf(ex * ex + ey * ey);
            float nx = ey / len, ny = -ex / len;            /* outward for clockwise-on-screen corners (y down) */
            float d = v->vx[k] * nx + v->vy[k] * ny;
            if (b->x * nx + b->y * ny + b->r > d + tol) return 0;
        }
    }
    if (n_active) *n_active = n;
    return 1;
}

typedef struct { int n, vmin, vmax, walls[BN_MAX_SIDES], keys; double vsum, vsq, ioi_sum, ioi_sq; uint32_t last; int nioi;
                 int notes[128]; } stats_t;

static void stat_add(stats_t *s, const bn_event *e) {
    if (s->n == 0) { s->vmin = 127; s->vmax = 0; }
    s->n++;
    if (e->velocity < s->vmin) s->vmin = e->velocity;
    if (e->velocity > s->vmax) s->vmax = e->velocity;
    s->vsum += e->velocity; s->vsq += (double)e->velocity * e->velocity;
    s->walls[e->wall]++;
    s->keys += e->is_key;
    s->notes[e->note]++;
    if (s->n > 1 && e->t_ms > s->last) {
        double d = (double)(e->t_ms - s->last);
        s->ioi_sum += d; s->ioi_sq += d * d; s->nioi++;
    }
    s->last = e->t_ms;
}

static void summary(const char *name, bn_params *p, int seconds) {
    stats_t s;
    bn_event e;
    int k, distinct = 0, sec, maxsec = 0, minsec = 1 << 30, cnt;
    double vm, vsd, im, isd;
    memset(&s, 0, sizeof s);
    bn_init(1, p);
    for (sec = 0; sec < seconds; sec++) {
        cnt = 0;
        bn_advance(1000);
        while (bn_pop(&e)) { stat_add(&s, &e); cnt++; }
        if (sec >= 2) { if (cnt > maxsec) maxsec = cnt; if (cnt < minsec) minsec = cnt; }
    }
    for (k = 0; k < 128; k++) distinct += s.notes[k] > 0;
    vm = s.n ? s.vsum / s.n : 0; vsd = s.n ? sqrt(s.vsq / s.n - vm * vm) : 0;
    im = s.nioi ? s.ioi_sum / s.nioi : 0; isd = s.nioi ? sqrt(s.ioi_sq / s.nioi - im * im) : 0;
    printf("  %-26s %5.2f notes/s (per second %d..%d), velocity %d..%d mean %.0f sd %.0f, gap mean %.0f ms sd %.0f "
           "(cv %.2f), %d notes used, walls:", name, (double)s.n / seconds, minsec, maxsec, s.vmin, s.vmax, vm, vsd,
           im, isd, im > 0 ? isd / im : 0.0, distinct);
    for (k = 0; k < p->sides; k++) printf(" %d", s.walls[k]);
    printf("\n");
}

static int dump(uint32_t seed, uint32_t ms, uint32_t n) {
    bn_event e;
    uint32_t t, s;
    for (s = seed; s < seed + n; s++) {
        printf("seed %u\n", s);
        bn_init(s, NULL);
        for (t = 0; t < ms; t++) {
            bn_step();
            while (bn_pop(&e)) printf("%u %u %u %u %u %u\n", e.t_ms, e.note, e.velocity, e.wall, e.ball, e.is_key);
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    bn_params p;
    bn_view_t v;
    bn_event e;
    int i, n;
    if (argc >= 4 && !strcmp(argv[1], "dump")) return dump((uint32_t)strtoul(argv[2], 0, 10), (uint32_t)strtoul(argv[3], 0, 10),
                                                         argc >= 5 ? (uint32_t)strtoul(argv[4], 0, 10) : 1u);

    printf("bounce engine host tests\n");

    /* 1. plays on its own */
    {
        uint32_t first = 0;
        int count = 0;
        bn_init(1, NULL);
        for (i = 0; i < 5000; i++) { bn_step(); while (bn_pop(&e)) { if (!count) first = e.t_ms; count++; } }
        CHECK(count > 0, "defaults: %d notes in the first 5 s with no input (first at %u ms)", count, first);
        for (n = 0, i = 2; i <= 20; i++) {   /* other seeds too */
            int c = 0, t;
            bn_init((uint32_t)i, NULL);
            for (t = 0; t < 5000; t++) { bn_step(); while (bn_pop(&e)) c++; }
            n += c > 0;
        }
        CHECK(n == 19, "defaults: seeds 2..20 all play within 5 s (%d/19)", n);
    }

    /* 2. 30 minutes of random knob turns every 200 ms */
    {
        uint32_t t, total = 0;
        int ok = 1, bad_ev = 0, sec_count = 0, max_sec = 0, n_act;
        uint32_t first_bad = 0;
        bn_defaults(&p);
        bn_init(7, &p);
        trng = 99u;
        for (t = 1; t <= 30u * 60u * 1000u; t++) {
            if (t % 200 == 0) {
                switch (tr() % 12) {
                case 0: p.gravity = tf(); break;
                case 1: p.spin = tf() * 2.0f - 1.0f; break;
                case 2: p.bounce = tf(); break;
                case 3: p.balls = (uint8_t)(tr() % 9); break;
                case 4: p.size = tf(); break;
                case 5: p.wind = tf(); break;
                case 6: p.sides = (uint8_t)(3 + tr() % 6); break;
                case 7: p.quantize = (uint8_t)((const int[]){0, 2, 4, 8})[tr() % 4]; p.tempo_bpm = 40.0f + tf() * 200.0f; break;
                case 8: p.length_ms = (uint16_t)(20 + tr() % 1981); break;
                case 9: bn_drop((uint8_t)(36 + tr() % 48)); break;
                case 10: if (tr() % 4 == 0) bn_shake(); else bn_clear_keys(); break;
                default: p.gravity = tf(); p.bounce = tf(); p.spin = tf() * 2.0f - 1.0f; p.wind = tf(); break;
                }
                if (tr() % 50 == 0) { p.gravity = 1; p.bounce = 1; p.spin = (tr() & 1) ? 1.0f : -1.0f; p.wind = 1; }
                bn_set(&p);
            }
            bn_step();
            while (bn_pop(&e)) {
                total++; sec_count++;
                if (e.velocity < 1 || e.velocity > 127 || e.note > 127 || e.wall >= BN_MAX_SIDES || e.ball >= BN_MAX_BALLS ||
                    e.gate_ms < 20 || e.gate_ms > 2000 || !(e.pan >= -1.0f && e.pan <= 1.0f)) bad_ev++;
            }
            if (t % 1000 == 0) { if (sec_count > max_sec) max_sec = sec_count; sec_count = 0; }
            if (t % 5 == 0) {
                bn_view(&v);
                if (ok && !world_ok(&v, 2e-3f, &n_act)) { ok = 0; first_bad = t; }
            }
        }
        CHECK(ok, "30 min random knobs: no NaN, no ball outside the shape%s", ok ? "" : " (broke)");
        if (!ok) printf("       first problem at %u ms\n", first_bad);
        CHECK(bad_ev == 0, "30 min random knobs: every note's fields in range (%d bad)", bad_ev);
        CHECK(total > 1800 && max_sec <= 240, "30 min random knobs: event rate sane (%.1f notes/s average, busiest second %d)",
              total / 1800.0, max_sec);
    }

    /* 3. a key ball sings its own note */
    {
        int keyn = 0, wrong = 0, wall = 0;
        bn_defaults(&p); p.balls = 0;
        bn_init(3, &p);
        bn_drop(64);
        bn_advance(1);
        for (i = 0; i < 8000; i++) { bn_step(); while (bn_pop(&e)) { if (e.is_key) { keyn++; wrong += e.note != 64; } else wall++; } }
        CHECK(keyn > 0 && wrong == 0 && wall == 0, "key ball alone: %d notes, all MIDI 64 (%d wrong)", keyn, wrong);
        bn_defaults(&p);
        bn_init(3, &p);
        bn_drop(50); bn_drop(71);
        keyn = wrong = wall = 0;
        for (i = 0; i < 20000; i++) { bn_step(); while (bn_pop(&e)) { if (e.is_key) { keyn++; wrong += e.note != 50 && e.note != 71; } else wall++; } }
        CHECK(keyn > 0 && wrong == 0 && wall > 0, "two key balls among 3 wall balls: %d key notes, all 50 or 71 (%d wrong), %d wall notes", keyn, wrong, wall);
    }

    /* 4. cap of 8 and the replacement rule */
    {
        int first, s9, ok = 1, nk = 0, nw = 0;
        bn_defaults(&p); p.balls = 3;
        bn_init(4, &p);
        first = bn_drop(60);                       /* 3 wall balls + 5 key balls = the cap of 8 */
        for (i = 1; i < 5; i++) bn_drop((uint8_t)(60 + i));
        bn_view(&v);
        for (i = 0; i < 8; i++) if (v.ball[i].active) { if (v.ball[i].is_key) nk++; else nw++; }
        ok = nk == 5 && nw == 3;
        s9 = bn_drop(70);
        bn_view(&v);
        CHECK(ok && s9 == first && v.ball[s9].note == 70 && v.n_balls == 8,
              "cap of 8: 3 wall + 5 key balls; the next key replaces the oldest key ball (slot %d)", s9);
        bn_clear_keys();
        bn_view(&v);
        CHECK(v.n_balls == 3, "clear keys: back to the 3 wall balls (%d)", v.n_balls);
        p.balls = 8; bn_set(&p);
        bn_view(&v);
        {
            int s = bn_drop(66);   /* wall balls refilled slots 0..2, then 3..7: slot 7 is the newest */
            bn_view(&v);
            CHECK(v.n_balls == 8 && v.ball[s].is_key && s == 7, "8 wall balls: a key replaces the newest wall ball (slot %d)", s);
        }
    }

    /* 5. quantize lands on the grid */
    {
        static const int qs[3] = {8, 4, 2};
        int qi;
        for (qi = 0; qi < 3; qi++) {
            int count = 0, off = 0;
            float step;
            bn_defaults(&p); p.quantize = (uint8_t)qs[qi]; p.tempo_bpm = 96.0f;
            step = 60000.0f / (96.0f * (float)qs[qi]);
            bn_init(5, &p);
            for (i = 0; i < 60000; i++) {
                bn_step();
                while (bn_pop(&e)) {
                    float k = floorf((float)e.t_ms / step + 0.5f);
                    count++;
                    if (fabsf((float)e.t_ms - k * step) > 1.0f) off++;
                }
            }
            CHECK(count > 20 && off == 0, "quantize 1/%d at 96 BPM: %d notes, %d off the %.2f ms grid", qs[qi] * 4, count, off, (double)step);
        }
        {
            int before = 0, after = 0;
            bn_defaults(&p); p.quantize = 4; p.ext_clock = 1;
            bn_init(5, &p);
            for (i = 0; i < 3000; i++) { bn_step(); while (bn_pop(&e)) before++; }
            bn_grid_tick();
            while (bn_pop(&e)) after++;
            CHECK(before == 0 && after > 0, "external clock: notes wait for bn_grid_tick (%d before, %d at the tick)", before, after);
        }
    }

    /* 6. SIDES and SIZE changes never lose balls */
    {
        int ok = 1, lost = 0, n_act;
        bn_defaults(&p); p.balls = 5;
        bn_init(6, &p);
        bn_drop(60); bn_drop(67);
        trng = 4242u;
        for (i = 0; i < 120000; i++) {
            if (i % 50 == 0) {
                if (tr() & 1) p.sides = (uint8_t)(3 + tr() % 6); else p.size = tf();
                bn_set(&p);
                bn_view(&v);
                if (!world_ok(&v, 2e-3f, &n_act)) ok = 0;
                if (n_act != 7) lost++;
            }
            bn_step();
            while (bn_pop(&e)) {}
        }
        CHECK(ok && lost == 0, "SIDES/SIZE jumps every 50 ms for 2 min: all 7 balls kept, all inside (lost %d)", lost);
    }

    /* 7. view sanity */
    {
        bn_init(1, NULL);
        bn_advance(3000);
        bn_view(&v);
        CHECK(v.sides == 5 && fabsf(v.size - 0.85f) < 1e-4f && v.n_balls == 3 && v.ball[0].trail_n == BN_TRAIL &&
              fabsf(v.vx[5] - v.vx[0]) < 1e-4f && v.wall_note[0] == 62 && v.wall_note[1] == 64,
              "view: 5 sides, size 0.85, 3 balls with trails, wall notes D4 E4 ...");
    }

    /* 8. musical summary */
    printf("musical summary (60 s each, seed 1)\n");
    bn_defaults(&p); summary("defaults", &p, 60);
    bn_defaults(&p); p.balls = 1; summary("1 ball", &p, 60);
    bn_defaults(&p); p.balls = 8; summary("8 balls", &p, 60);
    bn_defaults(&p); p.gravity = 0.0f; summary("no gravity", &p, 60);
    bn_defaults(&p); p.gravity = 1.0f; summary("gravity full", &p, 60);
    bn_defaults(&p); p.spin = 0.0f; summary("no spin", &p, 60);
    bn_defaults(&p); p.spin = -0.8f; summary("spin fast anticlockwise", &p, 60);
    bn_defaults(&p); p.bounce = 0.0f; summary("bounce low", &p, 60);
    bn_defaults(&p); p.bounce = 1.0f; summary("bounce full", &p, 60);
    bn_defaults(&p); p.size = 0.0f; summary("size small", &p, 60);
    bn_defaults(&p); p.wind = 0.0f; summary("no wind", &p, 60);
    bn_defaults(&p); p.wind = 1.0f; summary("wind full", &p, 60);
    bn_defaults(&p); p.sides = 3; summary("3 sides", &p, 60);
    bn_defaults(&p); p.sides = 8; summary("8 sides", &p, 60);

    /* 9. timing: the busiest setting */
    {
        clock_t c0, c1;
        double us;
        bn_defaults(&p); p.balls = 8; p.sides = 8; p.bounce = 1.0f; p.spin = 1.0f; p.wind = 1.0f; p.gravity = 1.0f;
        bn_init(9, &p);
        c0 = clock();
        for (i = 0; i < 2000000; i++) { bn_step(); while (bn_pop(&e)) {} }
        c1 = clock();
        us = (double)(c1 - c0) / CLOCKS_PER_SEC * 1e6 / 2000000.0;
        printf("timing: %.3f us per step on this Mac (8 balls, 8 walls, everything high)\n", us);
    }

    printf(fails ? "FAIL (%d)\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
