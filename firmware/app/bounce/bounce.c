/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Bounce engine (see bounce.h). JS twin: ui/v2/bounce.js -- keep the constants, the RNG and the order of operations
 * the same in both files. Not bit-exact (C float vs JS double), but the same behaviour.
 */
#include "bounce.h"
#include <math.h>

/* ---- constants (same names in bounce.js) ---- */
#define DT            0.001f     /* 1 ms step, seconds */
#define PI_F          3.14159265358979f
#define TWO_PI_F      6.28318530717959f
#define G_MAX         4.0f       /* gravity at full knob, R/s^2 */
#define WIND_MAX      1.5f       /* wind at full knob, R/s^2 */
#define WIND_TAU      1.5f       /* wind smoothing time, s */
#define WIND_HOLD_MIN 2000       /* ms between new wind targets: 2..5 s */
#define WIND_HOLD_RNG 3000
#define DRAG          0.05f      /* v *= 1 - DRAG dt */
#define VMAX          6.0f       /* speed clamp, R/s */
#define SPIN_DEAD     0.04f
#define SPIN_MAX      2.5f       /* rad/s at full knob (much faster pins the balls in the corners: a centrifuge) */
#define E_MIN         0.35f      /* restitution range */
#define E_RANGE       0.70f
#define FRICTION      0.9f       /* tangential relative velocity kept per impact */
#define NOTE_MIN_S    0.12f      /* impact speed for a note, R/s */
#define COOLDOWN_MS   35
#define VEL_FULL_S    2.5f       /* impact speed for velocity 127 */
#define REST_SPEED    0.08f
#define REST_MS       1500
#define KICK_MIN      1.0f
#define KICK_RNG      1.5f
#define SHAKE_MIN     2.0f
#define SHAKE_RNG     2.0f
#define SHAKE_SPIN    2.5f       /* spin burst, rad/s */
#define SHAKE_TAU     0.8f       /* spin burst decay, s */
#define FLASH_MS      250.0f
#define SHAKE_FLASH_MS 300.0f
#define R_MID         0.0525f    /* ball radius at octave offset 0; +-0.0175 per octave (0.035..0.07) */
#define R_STEP        0.0175f
#define SLIP          0.001f     /* safety: this far outside after the push passes = re-centre */
#define PUSH_PASSES   4          /* push-back passes (sharp corners need a few) */

static const int8_t WALL_OCT[BN_MAX_BALLS] = {0, -1, 1, 0, -1, 1, 0, 1};   /* wall balls' octave by slot */

typedef struct {
    float    x, y, vx, vy, r, glow;
    int16_t  cool;       /* ms left */
    uint16_t rest;       /* ms spent slow */
    uint8_t  active, is_key, note, colour;
    int8_t   oct;
    uint32_t seq;        /* birth order */
    uint8_t  th, tn;     /* trail ring head, count */
    float    tx[BN_TRAIL], ty[BN_TRAIL];
} ball_t;

static struct {
    bn_params p;
    uint32_t  rng, t, seq;
    /* mapped settings */
    float g, wind_s, omega_knob, e, scale, step_ms;
    int   base;
    /* shape */
    int   n;
    float c0[BN_MAX_SIDES], s0[BN_MAX_SIDES];   /* base outward normals (angle 0) */
    float theta, theta_c, burst, omega;   /* theta_c: Kahan compensation, so float doesn't drift the spin */
    float nx[BN_MAX_SIDES], ny[BN_MAX_SIDES], d;
    float flash[BN_MAX_SIDES], shake;
    /* wind */
    float wx, wy, wtx, wty;
    int   wind_timer;
    /* grid */
    float phase;
    ball_t b[BN_MAX_BALLS];
    /* queue */
    bn_event q[BN_QUEUE];
    uint8_t qh, qn, qr;
} W;

/* ---- xorshift32 ---- */
static uint32_t rnd_u32(void) {
    uint32_t x = W.rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return W.rng = x;
}
static float rnd(void) { return (float)(rnd_u32() >> 8) * (1.0f / 16777216.0f); }   /* [0, 1) */

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* ---- shape ---- */
static void shape_tables(void) {
    int k;
    for (k = 0; k < W.n; k++) {
        float a = -PI_F * 0.5f + TWO_PI_F * ((float)k + 0.5f) / (float)W.n;
        W.c0[k] = cosf(a); W.s0[k] = sinf(a);
    }
}
static void shape_now(void) {
    float c = cosf(W.theta), s = sinf(W.theta);
    int k;
    for (k = 0; k < W.n; k++) {
        W.nx[k] = W.c0[k] * c - W.s0[k] * s;
        W.ny[k] = W.s0[k] * c + W.c0[k] * s;
    }
    W.d = cosf(PI_F / (float)W.n) * W.scale;
}

static int wall_note(int k, int oct) {
    int len = W.p.scale_len;
    int note = W.base + 12 * oct + W.p.scale[k % len] + 12 * (k / len);
    return clampi(note, 0, 127);
}

/* ---- balls ---- */
static void place_random(ball_t *b) {   /* near the centre, random direction: 4 random numbers */
    float a = rnd() * TWO_PI_F, rad = rnd() * 0.4f * W.d;
    float va = rnd() * TWO_PI_F, sp = 0.5f + rnd() * 1.0f;
    b->x = cosf(a) * rad; b->y = sinf(a) * rad;
    b->vx = cosf(va) * sp; b->vy = sinf(va) * sp;
    b->rest = 0; b->tn = 0; b->th = 0;
}

static int count_keys(void) {
    int i, n = 0;
    for (i = 0; i < BN_MAX_BALLS; i++) n += W.b[i].active && W.b[i].is_key;
    return n;
}
static int count_walls(void) {
    int i, n = 0;
    for (i = 0; i < BN_MAX_BALLS; i++) n += W.b[i].active && !W.b[i].is_key;
    return n;
}
static int newest_wall(void) {
    int i, best = -1;
    for (i = 0; i < BN_MAX_BALLS; i++)
        if (W.b[i].active && !W.b[i].is_key && (best < 0 || W.b[i].seq > W.b[best].seq)) best = i;
    return best;
}
static int free_slot(void) {
    int i;
    for (i = 0; i < BN_MAX_BALLS; i++) if (!W.b[i].active) return i;
    return -1;
}

/* wall balls = min(BALLS, 8 - key balls): drop the newest, or add new ones in the lowest free slots */
static void rebalance(void) {
    int want = W.p.balls, room = BN_MAX_BALLS - count_keys();
    if (want > room) want = room;
    while (count_walls() > want) W.b[newest_wall()].active = 0;
    while (count_walls() < want) {
        int i = free_slot();
        ball_t *b = &W.b[i];
        b->active = 1; b->is_key = 0; b->note = 0; b->colour = (uint8_t)i;
        b->oct = WALL_OCT[i];
        b->r = R_MID - R_STEP * (float)b->oct;
        b->cool = 0; b->glow = 0.0f; b->seq = ++W.seq;
        place_random(b);
    }
}

/* push every ball back inside; re-centre any that still slip out (or went NaN) */
static void contain(void) {
    int i, k, pass;
    for (i = 0; i < BN_MAX_BALLS; i++) {
        ball_t *b = &W.b[i];
        int bad, moved = 1;
        if (!b->active) continue;
        for (pass = 0; pass < PUSH_PASSES && moved; pass++)
            for (moved = 0, k = 0; k < W.n; k++) {
                float pen = b->x * W.nx[k] + b->y * W.ny[k] + b->r - W.d;
                if (pen > 0.0f) { b->x -= W.nx[k] * pen; b->y -= W.ny[k] * pen; moved = 1; }
            }
        bad = !(b->x == b->x) || !(b->y == b->y) || !(b->vx == b->vx) || !(b->vy == b->vy);
        for (k = 0; k < W.n && !bad; k++)
            if (b->x * W.nx[k] + b->y * W.ny[k] + b->r - W.d > SLIP) bad = 1;
        if (bad) place_random(b);
    }
}

/* ---- notes ---- */
static void emit(int bi, int k, float s) {
    ball_t *b = &W.b[bi];
    bn_event *ev;
    float f = s / VEL_FULL_S;
    int vel;
    if (W.qn >= BN_QUEUE) return;
    if (f > 1.0f) f = 1.0f;
    vel = (int)(24.0f + 103.0f * powf(f, 0.7f) + 0.5f);
    ev = &W.q[(W.qh + W.qn) & (BN_QUEUE - 1)];
    ev->note = (uint8_t)(b->is_key ? b->note : wall_note(k, b->oct));
    ev->velocity = (uint8_t)clampi(vel, 1, 127);
    ev->gate_ms = W.p.length_ms;
    ev->wall = (uint8_t)k;
    ev->ball = (uint8_t)bi;
    ev->is_key = b->is_key;
    ev->_pad = 0;
    ev->pan = clampf(b->x / W.scale, -1.0f, 1.0f);
    ev->t_ms = W.t;
    W.qn++;
    if (!W.p.quantize) W.qr = W.qn;
}
static void release(void) {
    int i;
    for (i = W.qr; i < W.qn; i++) W.q[(W.qh + i) & (BN_QUEUE - 1)].t_ms = W.t;
    W.qr = W.qn;
}

/* ---- public ---- */
void bn_defaults(bn_params *p) {
    static const int8_t dorian[7] = {0, 2, 3, 5, 7, 9, 10};
    int i;
    p->gravity = 0.35f; p->spin = 0.42f; p->bounce = 0.714f; p->size = 0.70f; p->wind = 0.25f;
    p->sides = 5; p->balls = 3; p->quantize = 0; p->ext_clock = 0;
    p->tempo_bpm = 96.0f; p->length_ms = 180;
    for (i = 0; i < 12; i++) p->scale[i] = i < 7 ? dorian[i] : 0;
    p->scale_len = 7; p->root = 2; p->octave = 4;
}

void bn_set(const bn_params *in) {
    bn_params p = *in;
    int i, old_n = W.n;
    float old_scale = W.scale, a;
    p.gravity = clampf(p.gravity, 0.0f, 1.0f);
    p.spin = clampf(p.spin, -1.0f, 1.0f);
    p.bounce = clampf(p.bounce, 0.0f, 1.0f);
    p.size = clampf(p.size, 0.0f, 1.0f);
    p.wind = clampf(p.wind, 0.0f, 1.0f);
    p.sides = (uint8_t)clampi(p.sides, BN_MIN_SIDES, BN_MAX_SIDES);
    p.balls = (uint8_t)clampi(p.balls, 0, BN_MAX_BALLS);
    p.quantize = (uint8_t)clampi(p.quantize, 0, 16);
    p.ext_clock = p.ext_clock ? 1 : 0;
    p.tempo_bpm = clampf(p.tempo_bpm, 20.0f, 300.0f);
    p.length_ms = (uint16_t)clampi(p.length_ms, 20, 2000);
    p.scale_len = (uint8_t)clampi(p.scale_len, 1, 12);
    for (i = 0; i < 12; i++) p.scale[i] = (int8_t)clampi(p.scale[i], 0, 11);
    p.root = (uint8_t)clampi(p.root, 0, 11);
    p.octave = (int8_t)clampi(p.octave, -1, 8);
    if (W.p.quantize && !p.quantize) { W.p.quantize = 0; release(); }
    W.p = p;

    W.g = G_MAX * p.gravity;
    W.wind_s = WIND_MAX * p.wind;
    a = p.spin < 0.0f ? -p.spin : p.spin;
    if (a < SPIN_DEAD) W.omega_knob = 0.0f;
    else {
        float x = (a - SPIN_DEAD) / (1.0f - SPIN_DEAD);
        W.omega_knob = x * x * SPIN_MAX * (p.spin < 0.0f ? -1.0f : 1.0f);
    }
    W.e = E_MIN + E_RANGE * p.bounce;
    W.scale = 0.5f + 0.5f * p.size;
    W.base = 12 * (p.octave + 1) + p.root;
    W.step_ms = p.quantize ? 60000.0f / (p.tempo_bpm * (float)p.quantize) : 0.0f;

    if (W.n != p.sides) { W.n = p.sides; shape_tables(); }
    if (old_scale > 0.0f && old_scale != W.scale) {     /* the balls' world scales with the shape */
        float f = W.scale / old_scale;
        for (i = 0; i < BN_MAX_BALLS; i++) { W.b[i].x *= f; W.b[i].y *= f; }
    }
    shape_now();
    rebalance();
    if (old_n != W.n || old_scale != W.scale) contain();
}

void bn_init(uint32_t seed, const bn_params *p) {
    bn_params d;
    int i;
    if (!p) { bn_defaults(&d); p = &d; }
    for (i = 0; i < BN_MAX_BALLS; i++) W.b[i].active = 0;
    for (i = 0; i < BN_MAX_SIDES; i++) W.flash[i] = 0.0f;
    W.rng = seed ? seed : 0x9E3779B9u;
    for (i = 0; i < 8; i++) rnd_u32();
    W.t = 0; W.seq = 0; W.theta = 0.0f; W.theta_c = 0.0f; W.burst = 0.0f; W.omega = 0.0f; W.shake = 0.0f;
    W.wx = W.wy = W.wtx = W.wty = 0.0f; W.wind_timer = 0; W.phase = 0.0f;
    W.qh = W.qn = W.qr = 0;
    W.n = 0; W.scale = 0.0f; W.p.quantize = 0;
    bn_set(p);
}

int bn_drop(uint8_t note) {
    int i = free_slot(), oct;
    ball_t *b;
    if (note > 127) note = 127;
    if (i < 0) {
        int j;
        for (j = 0; j < BN_MAX_BALLS; j++)    /* oldest key ball */
            if (W.b[j].active && W.b[j].is_key && (i < 0 || W.b[j].seq < W.b[i].seq)) i = j;
        if (i < 0) i = newest_wall();
    }
    b = &W.b[i];
    oct = ((int)note - W.base + 120) / 12 - 10;   /* floor((note - base) / 12) */
    oct = clampi(oct, -1, 1);
    b->active = 1; b->is_key = 1; b->note = note; b->colour = (uint8_t)(note % 8);
    b->oct = (int8_t)oct;
    b->r = R_MID - R_STEP * (float)oct;
    b->cool = 0; b->glow = 0.0f; b->seq = ++W.seq;
    b->x = (rnd() - 0.5f) * 0.16f * W.scale;
    b->y = -(W.d - b->r - 0.04f);
    b->vx = (rnd() - 0.5f) * 0.8f;
    b->vy = 0.0f;
    b->rest = 0; b->tn = 0; b->th = 0;
    rebalance();
    return i;
}

void bn_shake(void) {
    int i;
    for (i = 0; i < BN_MAX_BALLS; i++) {
        ball_t *b = &W.b[i];
        float a, sp;
        if (!b->active) continue;
        a = rnd() * TWO_PI_F; sp = SHAKE_MIN + rnd() * SHAKE_RNG;
        b->vx += cosf(a) * sp; b->vy += sinf(a) * sp;
        b->rest = 0;
    }
    W.burst = W.omega_knob < 0.0f ? -SHAKE_SPIN : SHAKE_SPIN;
    W.shake = 1.0f;
}

void bn_clear_keys(void) {
    int i;
    for (i = 0; i < BN_MAX_BALLS; i++) if (W.b[i].is_key) { W.b[i].active = 0; W.b[i].is_key = 0; }
    rebalance();
}

void bn_step(void) {
    int i, j, k;
    float ax, ay, damp = 1.0f - DRAG * DT;
    W.t++;

    /* 1. forces: wind wanders (new target every 2..5 s, smoothed), gravity down (+y) */
    if (--W.wind_timer <= 0) {
        W.wtx = rnd() * 2.0f - 1.0f;
        W.wty = rnd() * 2.0f - 1.0f;
        W.wind_timer = WIND_HOLD_MIN + (int)(rnd() * (float)WIND_HOLD_RNG);
    }
    W.wx += (W.wtx - W.wx) * (DT / WIND_TAU);
    W.wy += (W.wty - W.wy) * (DT / WIND_TAU);
    ax = W.wind_s * W.wx;
    ay = W.g + W.wind_s * W.wy;

    /* the shape turns */
    W.omega = W.omega_knob + W.burst;
    W.burst *= 1.0f - DT / SHAKE_TAU;
    {   /* theta += omega dt, compensated (a 0.0004 rad step on a float near 2 pi would lose ~0.1%) */
        float y = W.omega * DT - W.theta_c, t = W.theta + y;
        W.theta_c = (t - W.theta) - y;
        W.theta = t;
    }
    if (W.theta >= TWO_PI_F) W.theta -= TWO_PI_F;
    else if (W.theta < 0.0f) W.theta += TWO_PI_F;
    shape_now();

    /* 2. move */
    for (i = 0; i < BN_MAX_BALLS; i++) {
        ball_t *b = &W.b[i];
        float v2;
        if (!b->active) continue;
        b->vx = (b->vx + ax * DT) * damp;
        b->vy = (b->vy + ay * DT) * damp;
        v2 = b->vx * b->vx + b->vy * b->vy;
        if (v2 > VMAX * VMAX) { float f = VMAX / sqrtf(v2); b->vx *= f; b->vy *= f; }
        b->x += b->vx * DT;
        b->y += b->vy * DT;
        if (b->cool > 0) b->cool--;
        if (b->glow > 0.0f) { b->glow -= 1.0f / FLASH_MS; if (b->glow < 0.0f) b->glow = 0.0f; }
    }

    /* 3. walls: bounce off the moving wall, friction grips, notes */
    for (i = 0; i < BN_MAX_BALLS; i++) {
        ball_t *b = &W.b[i];
        if (!b->active) continue;
        for (k = 0; k < W.n; k++) {
            float nx = W.nx[k], ny = W.ny[k];
            float pd = b->x * nx + b->y * ny, pen = pd + b->r - W.d;
            float cx, cy, ux, uy, rx, ry, s;
            if (pen <= 0.0f) continue;
            cx = b->x + nx * b->r; cy = b->y + ny * b->r;     /* contact point */
            ux = -W.omega * cy; uy = W.omega * cx;             /* wall velocity there */
            rx = b->vx - ux; ry = b->vy - uy;
            s = rx * nx + ry * ny;                             /* relative speed into the wall */
            b->x -= nx * pen; b->y -= ny * pen;
            if (s > 0.0f) {
                float tx = rx - s * nx, ty = ry - s * ny;
                b->vx = ux - W.e * s * nx + FRICTION * tx;
                b->vy = uy - W.e * s * ny + FRICTION * ty;
                if (s > NOTE_MIN_S && b->cool <= 0) {
                    emit(i, k, s);
                    b->cool = COOLDOWN_MS;
                    b->glow = 1.0f;
                    W.flash[k] = 1.0f;
                }
            }
        }
    }

    /* 4. ball-ball: equal-mass elastic, no notes */
    for (i = 0; i < BN_MAX_BALLS; i++) {
        ball_t *a = &W.b[i];
        if (!a->active) continue;
        for (j = i + 1; j < BN_MAX_BALLS; j++) {
            ball_t *b = &W.b[j];
            float dx, dy, d2, rr, dist, nx, ny, rel, ov;
            if (!b->active) continue;
            dx = b->x - a->x; dy = b->y - a->y;
            d2 = dx * dx + dy * dy; rr = a->r + b->r;
            if (d2 >= rr * rr || d2 < 1e-12f) continue;
            dist = sqrtf(d2); nx = dx / dist; ny = dy / dist;
            rel = (a->vx - b->vx) * nx + (a->vy - b->vy) * ny;
            if (rel > 0.0f) {
                a->vx -= rel * nx; a->vy -= rel * ny;
                b->vx += rel * nx; b->vy += rel * ny;
            }
            ov = (rr - dist) * 0.5f;
            a->x -= nx * ov; a->y -= ny * ov;
            b->x += nx * ov; b->y += ny * ov;
        }
    }

    /* 5. safety */
    contain();

    /* 6. rest kick (only with wind) */
    for (i = 0; i < BN_MAX_BALLS; i++) {
        ball_t *b = &W.b[i];
        float sx, sy;
        if (!b->active) continue;
        sx = b->vx + W.omega * b->y; sy = b->vy - W.omega * b->x;   /* speed relative to the turning shape */
        if (sx * sx + sy * sy < REST_SPEED * REST_SPEED) {
            if (++b->rest >= REST_MS) {
                b->rest = 0;
                if (W.p.wind > 0.0f) {
                    b->vy -= KICK_MIN + rnd() * KICK_RNG;
                    b->vx += (rnd() - 0.5f) * 0.6f;
                }
            }
        } else b->rest = 0;
    }

    /* trails, fades */
    if (W.t % BN_TRAIL_MS == 0)
        for (i = 0; i < BN_MAX_BALLS; i++) {
            ball_t *b = &W.b[i];
            if (!b->active) continue;
            b->th = (uint8_t)((b->th + 1) % BN_TRAIL);
            b->tx[b->th] = b->x; b->ty[b->th] = b->y;
            if (b->tn < BN_TRAIL) b->tn++;
        }
    for (k = 0; k < BN_MAX_SIDES; k++)
        if (W.flash[k] > 0.0f) { W.flash[k] -= 1.0f / FLASH_MS; if (W.flash[k] < 0.0f) W.flash[k] = 0.0f; }
    if (W.shake > 0.0f) { W.shake -= 1.0f / SHAKE_FLASH_MS; if (W.shake < 0.0f) W.shake = 0.0f; }

    /* quantize grid */
    if (W.p.quantize && !W.p.ext_clock) {
        W.phase += 1.0f;
        if (W.phase >= W.step_ms) {
            W.phase -= W.step_ms;
            if (W.phase >= W.step_ms) W.phase = 0.0f;
            release();
        }
    }
}

void bn_advance(uint32_t ms) { while (ms--) bn_step(); }

void bn_grid_tick(void) { if (W.p.quantize && W.p.ext_clock) release(); }

int bn_pop(bn_event *ev) {
    if (!W.qr) return 0;
    *ev = W.q[W.qh];
    W.qh = (uint8_t)((W.qh + 1) & (BN_QUEUE - 1));
    W.qn--; W.qr--;
    return 1;
}

void bn_view(bn_view_t *v) {
    int i, k;
    v->angle = W.theta; v->sides = (uint8_t)W.n; v->size = W.scale;
    for (k = 0; k <= W.n; k++) {
        float a = -PI_F * 0.5f + TWO_PI_F * (float)k / (float)W.n + W.theta;
        v->vx[k] = cosf(a) * W.scale; v->vy[k] = sinf(a) * W.scale;
    }
    for (k = 0; k < BN_MAX_SIDES; k++) {
        v->wall_flash[k] = k < W.n ? W.flash[k] : 0.0f;
        v->wall_note[k] = (uint8_t)(k < W.n ? wall_note(k, 0) : 0);
    }
    v->shake = W.shake;
    v->n_balls = 0;
    for (i = 0; i < BN_MAX_BALLS; i++) {
        ball_t *b = &W.b[i];
        bn_ball_view *o = &v->ball[i];
        o->active = b->active;
        if (!b->active) { o->trail_n = 0; continue; }
        v->n_balls++;
        o->x = b->x; o->y = b->y; o->r = b->r;
        o->is_key = b->is_key; o->colour = b->colour; o->note = b->is_key ? b->note : 0;
        o->glow = b->glow;
        o->trail_n = b->tn;
        for (k = 0; k < b->tn; k++) {
            int h = (b->th - k + BN_TRAIL) % BN_TRAIL;
            o->tx[k] = b->tx[h]; o->ty[k] = b->ty[h];
        }
    }
}

uint32_t bn_time_ms(void) { return W.t; }
