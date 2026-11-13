/* SPDX-License-Identifier: MPL-2.0 */
/* Murmur engine: C port of research/generative-lab/murmur-core.js + murmur-engine.js (the reference).
 * Same names and the same order of operations as the JS, so outputs match bit for bit.
 *
 * FM-1 CPU rule (base/bsp/docs/CPU.md): a 32x32->64 multiply inlined beside memory loads can corrupt a
 * register on the JieLi pi32v2. So the ONLY 64-bit arithmetic in this file is inside mul_shr(), which is
 * kept out of line. Divisions by a constant are also avoided in code (compilers turn x / 37 or x % 12 into
 * a hidden widening multiply): constant ones are folded at compile time, tabled, or done by a single
 * compare-and-subtract, and the rest go through the out-of-line idiv(). No libm, no malloc, no library calls.
 * Check after compiler changes: the disassembly should show a widening multiply (smull/umull) only in mul_shr.
 */
#include "murmur.h"

/* ---- fixed point ---- */
#define POS_ONE   MURMUR_POS_ONE
#define POS_MASK  MURMUR_POS_MASK
#define POS_HALF  (1 << 23)
#define Q15       32767
#define NOTE_SPAN MURMUR_NOTE_SPAN
#define BASE_NOTE MURMUR_BASE_NOTE
#define Q_HYST    40

/* (int32_t)(((int64_t)a * b) >> s): the one and only 64-bit multiply. JS: Math.floor(a*b / 2**s) | 0. */
static __attribute__((noinline)) int32_t mul_shr(int32_t a, int32_t b, int s)
{
    return (int32_t)(((int64_t)a * b) >> s);
}
static int32_t mul_q15(int32_t a, int32_t b) { return mul_shr(a, b, 15); }
/* C truncating division; JS: (a / b) | 0. Out of line so the compiler never turns it into a multiply. */
static __attribute__((noinline)) int32_t idiv(int32_t a, int32_t b) { return a / b; }
static inline int32_t iabs(int32_t a) { return a < 0 ? -a : a; }
static inline int32_t clamp(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline int32_t imin(int32_t a, int32_t b) { return a < b ? a : b; }
static inline int32_t imax(int32_t a, int32_t b) { return a > b ? a : b; }
/* signed shortest distance from a to b on the circle, in Q24 */
static inline int32_t wrap_diff(int32_t b, int32_t a) { return ((b - a + POS_HALF) & POS_MASK) - POS_HALF; }

/* ---- RNG: xorshift32 streams seeded with the murmur3 finaliser ---- */
static uint32_t rng_hash(uint32_t seed)
{
    uint32_t z = seed + 0x9E3779B9u;
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    z = z ^ (z >> 16);
    return z == 0 ? 0x6D2B79F5u : z;
}
static void rng_make(murmur_rng_t *r, uint32_t seed, uint32_t stream) { r->s = rng_hash(seed + stream * 0x632BE5ABu); }
static uint32_t rng_next(murmur_rng_t *r)
{
    uint32_t x = r->s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    r->s = x;
    return x;
}
static int32_t rng_q15(murmur_rng_t *r) { return (int32_t)(rng_next(r) >> 17); }                   /* 0..32767 */
static int32_t rng_below(murmur_rng_t *r, uint32_t n) { return (int32_t)(((rng_next(r) >> 16) * n) >> 16); } /* 0..n-1 */
static int rng_chance(murmur_rng_t *r, int32_t p_q15) { return rng_q15(r) < p_q15; }
static int32_t rng_bipolar(murmur_rng_t *r, int32_t amp)                                          /* -amp..amp */
{
    return mul_shr((int32_t)(rng_next(r) >> 16) - 32768, amp, 15);
}

/* ---- scales ---- */
const char *const murmur_scale_names[MURMUR_SCALE_COUNT] = {
    "Major", "Natural minor", "Dorian", "Lydian", "Major pentatonic", "Minor pentatonic", "In (Japanese)", "Whole tone",
    "Phrygian", "Mixolydian"                          /* appended 13 Nov 2026 for AMB-1's modes */
};
const uint8_t murmur_scale_weights[MURMUR_SCALE_COUNT][12] = {
    { 255, 16, 128, 16, 192, 64, 8, 224, 16, 96, 32, 160 },
    { 255, 8, 128, 192, 16, 96, 8, 224, 64, 16, 160, 32 },
    { 255, 8, 128, 192, 16, 96, 8, 224, 16, 160, 110, 16 },
    { 255, 8, 128, 16, 192, 24, 150, 224, 8, 96, 16, 120 },
    { 255, 8, 150, 16, 192, 16, 8, 224, 16, 128, 16, 16 },
    { 255, 8, 16, 192, 16, 128, 8, 224, 16, 16, 150, 16 },
    { 255, 110, 16, 16, 16, 160, 8, 224, 150, 16, 16, 16 },
    { 255, 8, 150, 16, 192, 16, 150, 8, 180, 16, 128, 16 },
    { 255, 110, 8, 192, 16, 96, 8, 224, 128, 16, 160, 16 },
    { 255, 16, 128, 16, 192, 64, 8, 224, 16, 96, 160, 16 }
};
const char *const murmur_state_names[MST_COUNT] = { "WANDER", "FLOCK", "MOTIF", "SCATTER" };

static int32_t harmony_threshold(int32_t harmony) { return 255 - mul_shr(harmony, 222, 15); }
/* the pool mask (JS mask_weights): the scale's weights for the notes in the mask, 0 for the rest, and a note the scale
 * lacks (<= 32) but the player put in: MURMUR_MASK_W. A note is allowed when in the mask AND past the Harmony threshold.
 * All 12: the scale's own weights. */
static void mask_weights(uint8_t *out, const uint8_t *w, int32_t mask)
{
    int pc;
    for (pc = 0; pc < 12; pc++) {
        if (mask == MURMUR_MASK_ALL) out[pc] = w[pc];
        else if (!((mask >> pc) & 1)) out[pc] = 0;
        else out[pc] = w[pc] > 32 ? w[pc] : MURMUR_MASK_W;
    }
}
/* s % 12 for s in 0..36 by table: the compiler turns s % 12 (and even a subtract loop) into a widening multiply */
static const uint8_t PCLASS[MURMUR_NOTE_SPAN] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 0
};
static int note_allowed(const uint8_t *w, int32_t s, int32_t thresh) { return w[PCLASS[s]] >= thresh; }
static int32_t y_to_x(int32_t y) { return mul_shr(y, NOTE_SPAN * 256, 24) - 128; }

/* note_to_y(s) = idiv((2*s+1)*POS_HALF, NOTE_SPAN), folded at compile time ((2*36+1)*2^23 fits int32) */
#define NY(s) ((int32_t)(((2 * (s) + 1) * POS_HALF) / NOTE_SPAN))
static const int32_t ROOST_Y[NOTE_SPAN] = {
    NY(0), NY(1), NY(2), NY(3), NY(4), NY(5), NY(6), NY(7), NY(8), NY(9), NY(10), NY(11), NY(12),
    NY(13), NY(14), NY(15), NY(16), NY(17), NY(18), NY(19), NY(20), NY(21), NY(22), NY(23), NY(24),
    NY(25), NY(26), NY(27), NY(28), NY(29), NY(30), NY(31), NY(32), NY(33), NY(34), NY(35), NY(36)
};
static int32_t note_to_y(int32_t s) { return ROOST_Y[s]; }
int32_t murmur_note_to_y(int s) { return (s >= 0 && s < NOTE_SPAN) ? ROOST_Y[s] : idiv((2 * s + 1) * POS_HALF, NOTE_SPAN); }

static int32_t quantize_x(int32_t x, const uint8_t *w, int32_t thresh, int32_t last)
{
    int32_t c, d;
    if (last >= 0 && note_allowed(w, last, thresh) && iabs(x - last * 256) < 128 + Q_HYST) return last;
    c = clamp((x + 128) >> 8, 0, NOTE_SPAN - 1);
    for (d = 0; d < 13; d++) {
        int32_t lo = c - d, hi = c + d;
        int okLo = lo >= 0 && note_allowed(w, lo, thresh);
        int okHi = hi <= NOTE_SPAN - 1 && note_allowed(w, hi, thresh);
        if (okLo && okHi) return (x - lo * 256 <= hi * 256 - x) ? lo : hi;
        if (okLo) return lo;
        if (okHi) return hi;
    }
    return 0;
}
static int32_t scale_step(int32_t s, int32_t n, const uint8_t *w, int32_t thresh)
{
    int32_t dir = n > 0 ? 1 : -1, left = iabs(n), t = s;
    while (left > 0) {
        int32_t u = t + dir;
        while (u >= 0 && u <= NOTE_SPAN - 1 && !note_allowed(w, u, thresh)) u += dir;
        if (u < 0 || u > NOTE_SPAN - 1) break;
        t = u; left--;
    }
    return t;
}

/* ---- engine constants ---- */
#define FOCUS_SHIFT  14
#define F_FLOCK_ON   11469
#define F_FLOCK_OFF  8192
#define F_LOCK       19661
#define F_UNLOCK     16384
#define K_SPRING_MAX 2600
#define DAMP_MIN     200
#define DAMP_MAX     1800
#define VEL_SHIFT    8
#define WIND_MAX     (64 << 8)
#define WIND_HOLD    150
#define K_ALT        16
#define K_COH        8
#define SEP_TH       (POS_ONE >> 5)
#define SEP_SHIFT    4
#define RESTITUTION  52429
#define CHIRP_V      (3000 << 8)
#define CHIRP_COOL   80
#define V_MAX        ((POS_ONE >> 6) << 8)
#define Q1           (POS_ONE >> 2)
#define Q3           (3 * (POS_ONE >> 2))
/* beam increment (bpm << 24) / 240000 without 64-bit division: 160 << 24 overflows int32, so use
 * mul_shr(bpm, ceil(2^48 / 240000), 24). The error is under bpm * 2^-24 < 1/15000 (the step between
 * possible fractions), so the floor is exact for bpm 0..1000; the host test checks 20..160 exhaustively. */
#define BEAM_MAGIC   1172812403
/* external clock: MIDI's 24 pulses a quarter note, 96 a bar; CLK_STEP = floor(POS_ONE / 96); ticks per pulse (Q4)
 * kept within 1 .. 125 (20 BPM) */
#define CLK_PPB      96
#define CLK_STEP     174762
#define CLK_TPP4_MIN 16
#define CLK_TPP4_MAX 2000

/* ---- small helpers ---- */
static int32_t steps(const murmur_t *e) { return e->p[MP_STEPS]; }
static int32_t ticks_per_bar(const murmur_t *e)                  /* external clock: 96 pulses (Q4 x 6) */
{
    return e->p[MP_CLOCK] ? e->clk_tpp4 * 6 : idiv(240000, e->p[MP_SPIN]);
}
static int32_t slot_th(const murmur_t *e, int32_t k) { return idiv(k * POS_ONE, steps(e)); }   /* k <= 15: fits */
static int32_t slot_of(const murmur_t *e, int32_t th)
{
    return mul_shr((th + idiv(POS_ONE, 2 * steps(e))) & POS_MASK, steps(e), 24);
}
static const uint8_t *weights(const murmur_t *e) { return e->wt; }
static int32_t thresh(const murmur_t *e) { return harmony_threshold(e->p[MP_HARMONY]); }
static int32_t snap_note(const murmur_t *e, int32_t s) { return quantize_x(s * 256, weights(e), thresh(e), -1); }

int32_t murmur_ticks_per_bar(const murmur_t *e) { return ticks_per_bar(e); }
int32_t murmur_slot_th(const murmur_t *e, int k) { return slot_th(e, k); }

static int free_bird(const murmur_t *e)
{
    int i;
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) if (!e->birds[i].alive) return i;
    return -1;
}
static void forget_slot(murmur_t *e, int k)
{
    murmur_slot_t *s = &e->mem[k];
    if (s->owner >= 0 && e->birds[s->owner].home == k) e->birds[s->owner].home = -1;
    if (e->p[MP_HOLD] && ((e->hold_mask >> k) & 1)) { s->owner = -1; return; }   /* a held note stays (its bird may go) */
    s->on = 0; s->owner = -1; s->gen = 0;
}
static void kill_bird(murmur_t *e, int i)
{
    murmur_bird_t *b = &e->birds[i];
    if (b->home >= 0 && e->mem[b->home].owner == i) forget_slot(e, b->home);
    b->alive = 0; b->home = -1;
}
static void spawn_core(murmur_t *e)
{
    int i = free_bird(e);
    murmur_bird_t *b;
    murmur_rng_t *r = &e->rng_flock;
    if (i < 0) return;
    b = &e->birds[i];
    b->alive = 1; b->core = 1; b->gen = 0; b->home = -1; b->last = -1; b->life = 0; b->refr = 0;
    b->mass = (uint8_t)(1 + rng_below(r, 8));
    b->th = (int32_t)(rng_next(r) & POS_MASK);
    b->y = (e->p[MP_ALTITUDE] << 9) + rng_bipolar(r, POS_ONE >> 3);
    b->y = clamp(b->y, 0, POS_ONE - 1);
    b->vth = 0; b->vy = 0; b->wth = 0; b->wy = 0; b->tth = 0; b->ty = 0;
    b->wtimer = (int16_t)rng_below(r, WIND_HOLD);
}

static void emit(murmur_t *e, int kind, int i, int32_t note, int32_t vel, int32_t dur)
{
    murmur_ev_t *ev;
    const murmur_bird_t *b = &e->birds[i];
    if (e->ev_count >= MURMUR_MAX_EVENTS) return;      /* ring full -> drop (JS: 32 pending) */
    ev = &e->ev[(e->ev_head + e->ev_count) & (MURMUR_MAX_EVENTS - 1)];
    e->ev_count++;
    ev->tick = e->tick;
    ev->kind = (uint8_t)kind;
    ev->bird = (uint8_t)i;
    ev->note = (uint8_t)(BASE_NOTE + e->p[MP_ROOT] + note);
    ev->vel = (uint8_t)vel;
    ev->dur = (uint16_t)dur;
    ev->gen = b->gen;
    ev->mass = b->mass;
    ev->state = e->state;
    ev->focus = (int16_t)e->focus;
}

int murmur_pop(murmur_t *e, murmur_ev_t *out)
{
    if (e->ev_count == 0) return 0;
    *out = e->ev[e->ev_head];
    e->ev_head = (uint8_t)((e->ev_head + 1) & (MURMUR_MAX_EVENTS - 1));
    e->ev_count--;
    return 1;
}

/* ---- singing: called when the beam sweeps over bird i ---- */
static void sing(murmur_t *e, int i)
{
    murmur_bird_t *b = &e->birds[i];
    int32_t tpb, tps, k, note, vel, speed;
    murmur_slot_t *slot;
    int at_home;
    if (b->refr > 0) return;
    tpb = ticks_per_bar(e);
    tps = idiv(tpb, steps(e));
    b->refr = (int16_t)(tpb >> 3);
    k = slot_of(e, b->th);
    slot = &e->mem[k];
    at_home = (b->home == k && slot->on == 1);
    speed = iabs(b->vth) + iabs(b->vy);
    if (at_home && e->state != MST_WANDER && e->state != MST_SCATTER) {
        note = snap_note(e, slot->note); vel = slot->vel;
        if (e->state == MST_MOTIF && rng_chance(&e->rng_ev, idiv(e->p[MP_SLIP], 10))) {
            int32_t j = rng_below(&e->rng_ev, (uint32_t)steps(e));   /* deja-vu stray: borrow another beat's note */
            if (e->mem[j].on) note = snap_note(e, e->mem[j].note);
        }
    } else {
        int32_t rest_p = (e->state == MST_MOTIF) ? 16384 : ((Q15 - e->focus) >> 1);
        if (rng_chance(&e->rng_ev, rest_p)) return;
        note = quantize_x(y_to_x(b->y), weights(e), thresh(e), b->last);
        vel = clamp(50 + b->mass * 5 + imin(20, speed >> 17) - b->gen * 10, 20, 120);
        if (e->state != MST_MOTIF && !e->p[MP_HOLD]) {           /* (held: the memory is not written) */
            int32_t keep = Q15 - e->focus;
            if (rng_chance(&e->rng_ev, mul_q15(keep, keep))) {     /* Turing-style write */
                if (slot->owner >= 0 && slot->owner != i) e->birds[slot->owner].home = -1;
                if (b->home >= 0 && b->home != k && e->mem[b->home].owner == i) e->mem[b->home].owner = -1;
                slot->on = 1; slot->note = (int8_t)note; slot->vel = (uint8_t)vel; slot->owner = (int8_t)i; slot->gen = b->gen;
                b->home = (int8_t)k;
            }
        }
    }
    b->last = (int8_t)note;
    emit(e, MEV_SING, i, note, vel, tps * (2 + (b->mass >> 2)));
}

static void chirp(murmur_t *e, int i, int32_t impact)
{
    const murmur_bird_t *b = &e->birds[i];
    int32_t note;
    if (e->chirp_cool > 0) return;
    e->chirp_cool = CHIRP_COOL;
    note = quantize_x(y_to_x(b->y), weights(e), thresh(e), -1);
    emit(e, MEV_CHIRP, i, note, imin(70, 20 + (impact >> 16)), idiv(ticks_per_bar(e), steps(e)) >> 1);
}

/* ---- once per bar ---- */
static int cohesion_ok(const murmur_t *e)
{
    int32_t homed = 0, cores = 0, tol_th = idiv(POS_ONE, 8 * steps(e)), tol_y = POS_ONE / (2 * NOTE_SPAN);
    int i;
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) {
        const murmur_bird_t *b = &e->birds[i];
        if (!b->alive || !b->core) continue;
        cores++;
        if (b->home < 0 || !e->mem[b->home].on) continue;
        if (iabs(wrap_diff(slot_th(e, b->home), b->th)) > tol_th) return 0;
        if (iabs(note_to_y(e->mem[b->home].note) - b->y) > tol_y) return 0;
        homed++;
    }
    return homed > 0 && homed * 4 >= cores * 3;
}

static void set_state(murmur_t *e, int s)
{
    if (e->state != s) { e->state = (uint8_t)s; e->state_changes++; }
    e->lock_bars = 0;
}

static void scatter(murmur_t *e)
{
    int32_t slip = e->p[MP_SLIP], kick, p_forget;
    int i, k;
    if (e->p[MP_HOLD]) return;                                       /* a held motif does not scatter */
    set_state(e, MST_SCATTER);
    e->scatter_bars = 1;
    kick = (3000 + mul_q15(slip, 6000)) << 8;
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) {
        murmur_bird_t *b = &e->birds[i];
        if (!b->alive) continue;
        b->vth += rng_bipolar(&e->rng_flock, kick);
        b->vy += rng_bipolar(&e->rng_flock, kick);
    }
    p_forget = 8192 + (slip >> 1);
    for (k = 0; k < steps(e); k++) if (e->mem[k].on && rng_chance(&e->rng_flock, p_forget)) forget_slot(e, k);
    e->focus_acc = mul_shr(e->focus_acc, Q15 - (19661 + mul_q15(slip, 13106)), 15);
}

static void adopt_homes(murmur_t *e)
{
    int32_t L = steps(e);
    int i, k;
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) {
        murmur_bird_t *b = &e->birds[i];
        int best = -1, best_free = -1;
        int32_t bestd = POS_ONE, bestd_free = POS_ONE;
        if (!b->alive || b->home >= 0) continue;
        for (k = 0; k < L; k++) {
            const murmur_slot_t *s = &e->mem[k];
            int32_t d = iabs(wrap_diff(slot_th(e, k), b->th));
            if (s->on && s->owner < 0 && d < bestd) { best = k; bestd = d; }
            if (!s->on && d < bestd_free) { best_free = k; bestd_free = d; }
        }
        if (best >= 0) { e->mem[best].owner = (int8_t)i; b->home = (int8_t)best; }
        else if (best_free >= 0 && !e->p[MP_HOLD]) {                 /* (held: no new notes in the tune) */
            murmur_slot_t *s2 = &e->mem[best_free];
            s2->on = 1; s2->owner = (int8_t)i; s2->gen = b->gen;
            s2->note = (int8_t)quantize_x(y_to_x(b->y), weights(e), thresh(e), b->last);
            s2->vel = (uint8_t)clamp(50 + b->mass * 5, 20, 120);
            b->home = (int8_t)best_free;
        }
    }
}

static const int8_t MUT_STEPS[9] = { 0, 1, -1, 1, -1, 2, -2, 7, -7 };
static const int8_t SLOT_OFFS[6] = { 1, -1, 2, -2, 3, -3 };

static void grow(murmur_t *e)
{
    int32_t g = e->p[MP_GROW], p, max_gen, L, start, o0, mut, note, t;
    int ci, pi = -1, target = -1, n, m, c;
    murmur_rng_t *r = &e->rng_grow;
    murmur_bird_t *parent, *ch;
    murmur_slot_t *ps, *s;
    if (g == 0) return;
    p = mul_q15(g, 19661);
    if (e->state == MST_FLOCK) p >>= 1; else if (e->state != MST_MOTIF) return;
    if (!rng_chance(r, p)) return;
    ci = free_bird(e);
    if (ci < 0) return;
    max_gen = 1 + ((g * 3 + 16383) >> 15);
    L = steps(e);
    start = rng_below(r, MURMUR_MAX_BIRDS);
    for (n = 0; n < MURMUR_MAX_BIRDS; n++) {
        const murmur_bird_t *pb;
        c = start + n; if (c >= MURMUR_MAX_BIRDS) c -= MURMUR_MAX_BIRDS;      /* (start + n) % 12 */
        pb = &e->birds[c];
        if (pb->alive && pb->home >= 0 && e->mem[pb->home].on && pb->gen < max_gen) { pi = c; break; }
    }
    if (pi < 0) return;
    parent = &e->birds[pi];
    ps = &e->mem[parent->home];
    o0 = rng_below(r, 6);
    for (m = 0; m < 6; m++) {
        int oi = o0 + m; if (oi >= 6) oi -= 6;                               /* (o0 + m) % 6 */
        t = parent->home + SLOT_OFFS[oi] + L;
        while (t >= L) t -= L;                                               /* % L (t >= 0 here) */
        if (!e->mem[t].on) { target = t; break; }
    }
    if (target < 0) return;
    mut = MUT_STEPS[rng_below(r, 9)];
    if (mut == 7 || mut == -7) note = clamp(ps->note + (mut > 0 ? 12 : -12), 0, NOTE_SPAN - 1);
    else note = scale_step(ps->note, mut, weights(e), thresh(e));
    ch = &e->birds[ci];
    ch->alive = 1; ch->core = 0; ch->gen = (uint8_t)(parent->gen + 1); ch->mass = (uint8_t)imax(1, parent->mass - 2);
    ch->th = parent->th; ch->y = parent->y; ch->vth = parent->vth; ch->vy = parent->vy;
    ch->wth = 0; ch->wy = 0; ch->tth = 0; ch->ty = 0; ch->wtimer = 0; ch->last = -1; ch->refr = 0;
    ch->life = (int8_t)(2 + rng_below(r, (uint32_t)(3 + mul_shr(g, 6, 15))));
    ch->home = (int8_t)target;
    s = &e->mem[target];
    s->on = 1; s->note = (int8_t)note; s->vel = (uint8_t)imax(20, ps->vel - 14); s->owner = (int8_t)ci; s->gen = ch->gen;
}

static void on_bar(murmur_t *e)
{
    int i, cores = 0, top = -1;
    e->bar++;
    switch (e->state) {
    case MST_WANDER:
        if (e->focus > F_FLOCK_ON) set_state(e, MST_FLOCK);
        break;
    case MST_FLOCK:
        if (e->focus < F_FLOCK_OFF) set_state(e, MST_WANDER);
        else if (cohesion_ok(e)) { if (++e->lock_bars >= 2 && e->focus > F_LOCK) set_state(e, MST_MOTIF); }
        else e->lock_bars = 0;
        break;
    case MST_MOTIF:
        if (e->focus < F_UNLOCK) set_state(e, MST_FLOCK);
        else if (!e->p[MP_HOLD] && rng_chance(&e->rng_flock, mul_q15(e->p[MP_SLIP], e->p[MP_SLIP]) >> 1)) scatter(e);
        break;
    case MST_SCATTER:
        if (--e->scatter_bars <= 0) set_state(e, MST_WANDER);
        break;
    default:
        break;
    }
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) {             /* hatchlings fly away when their life runs out */
        murmur_bird_t *b = &e->birds[i];
        if (b->alive && !b->core && --b->life <= 0) kill_bird(e, i);
    }
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) if (e->birds[i].alive && e->birds[i].core) { cores++; top = i; }
    if (cores < e->p[MP_BIRDS]) spawn_core(e);             /* one bird joins or leaves per bar */
    else if (cores > e->p[MP_BIRDS]) kill_bird(e, top);
    if (e->state == MST_FLOCK || e->state == MST_MOTIF) adopt_homes(e);
    grow(e);
}

/* ---- API ---- */
void murmur_init(murmur_t *e, uint32_t seed)
{
    static const int32_t defaults[MP_COUNT] = { 22937, 9830, 13107, 5, 16384, 18022, 26214, 72, 2, 0, 16, MURMUR_MASK_ALL, 0,
                                                0 };
    unsigned char *z = (unsigned char *)e;
    unsigned n;
    int i;
    for (n = 0; n < sizeof *e; n++) z[n] = 0;
    e->seed = seed;
    e->state = MST_WANDER;
    rng_make(&e->rng_wind, seed, 1);
    rng_make(&e->rng_ev, seed, 2);
    rng_make(&e->rng_grow, seed, 3);
    rng_make(&e->rng_flock, seed, 4);
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) { e->birds[i].mass = 1; e->birds[i].home = -1; e->birds[i].last = -1; }
    for (i = 0; i < MURMUR_MAX_SLOTS; i++) e->mem[i].owner = -1;
    e->clk_k = -1;
    for (i = 0; i < MP_COUNT; i++) e->p[i] = defaults[i];
    mask_weights(e->wt, murmur_scale_weights[e->p[MP_SCALE]], e->p[MP_MASK]);
    for (i = 0; i < e->p[MP_BIRDS]; i++) spawn_core(e);
}

void murmur_set_param(murmur_t *e, int id, int32_t v)
{
    int k;
    if (id < 0 || id >= MP_COUNT) return;
    if (id == MP_BIRDS) v = clamp(v, 1, MURMUR_MAX_CORE);
    else if (id == MP_SPIN) v = clamp(v, 20, 160);
    else if (id == MP_SCALE) v = clamp(v, 0, MURMUR_SCALE_COUNT - 1);
    else if (id == MP_ROOT) v = clamp(v, 0, 11);
    else if (id == MP_STEPS) v = (v == 8 || v == 12) ? v : 16;
    else if (id == MP_MASK) v = (v & MURMUR_MASK_ALL) | 1;                          /* 12 bits, the root always in */
    else if (id == MP_HOLD) v = v ? 1 : 0;
    else if (id == MP_CLOCK) v = v ? 1 : 0;
    else v = clamp(v, 0, Q15);
    if (id == MP_CLOCK && v) {               /* on (again: a MIDI start): the next pulse is the bar's first; pace from Spin */
        e->clk_k = -1; e->clk_dt = 0; e->clk_wrap = 0; e->clk_n = 0; e->clk_acc = 0;
        e->clk_tpp4 = clamp(idiv(idiv(240000, e->p[MP_SPIN]) << 4, CLK_PPB), CLK_TPP4_MIN, CLK_TPP4_MAX);
    }
    if (id == MP_HOLD) {                     /* held: the tune now (the sounding slots) is kept; let go: nothing is */
        if (v && !e->p[MP_HOLD]) {
            e->hold_mask = 0;
            for (k = 0; k < steps(e); k++) if (e->mem[k].on) e->hold_mask = (uint16_t)(e->hold_mask | (1u << k));
        } else if (!v) e->hold_mask = 0;
    }
    e->p[id] = v;
    if (id == MP_SCALE || id == MP_MASK) mask_weights(e->wt, murmur_scale_weights[e->p[MP_SCALE]], e->p[MP_MASK]);
    if (id == MP_STEPS)                                                  /* slots beyond the new length */
        for (k = v; k < MURMUR_MAX_SLOTS; k++) { e->hold_mask = (uint16_t)(e->hold_mask & ~(1u << k)); forget_slot(e, k); }
}

void murmur_scatter_now(murmur_t *e) { scatter(e); }

void murmur_clock_pulse(murmur_t *e)
{
    if (!e->p[MP_CLOCK]) return;
    if (e->clk_k >= 0 && ++e->clk_n >= 24) {       /* a quarter note: its ticks / 24 (bunched pulses do not bias it) */
        e->clk_tpp4 = clamp(e->clk_tpp4 + ((idiv(e->clk_acc << 4, 24) - e->clk_tpp4) >> 1), CLK_TPP4_MIN, CLK_TPP4_MAX);
        e->clk_n = 0; e->clk_acc = 0;
    }
    if (e->clk_k < 0) e->clk_k = 0;
    else if (++e->clk_k >= CLK_PPB) { e->clk_k = 0; e->clk_wrap = 1; }
    e->clk_dt = 0;
}

void murmur_tick(murmur_t *e)
{
    int32_t acc_th[MURMUR_MAX_BIRDS];
    int32_t f, unf, k, damp, wamp, alt_y, sum_y = 0, mean_y, phase_prev, inc;
    int i, j, n = 0, wrapped;

    e->focus_acc += ((e->p[MP_SETTLE] << 12) - e->focus_acc) >> FOCUS_SHIFT;
    e->focus = e->focus_acc >> 12;
    f = e->focus; unf = Q15 - f;
    k = mul_shr(K_SPRING_MAX, mul_q15(f, f), 15);
    damp = DAMP_MIN + mul_shr(DAMP_MAX - DAMP_MIN, f, 15);
    wamp = mul_q15(e->p[MP_WIND], unf);
    if (e->state == MST_SCATTER) { wamp = imin(Q15, wamp * 3 + 8192); k = 0; }
    alt_y = e->p[MP_ALTITUDE] << 9;
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) { acc_th[i] = 0; if (e->birds[i].alive) { sum_y += e->birds[i].y >> 4; n++; } }
    mean_y = n ? idiv(sum_y, n) << 4 : alt_y;

    /* separation in time: birds bunched on the same moment push apart */
    for (i = 0; i < MURMUR_MAX_BIRDS; i++) {
        if (!e->birds[i].alive) continue;
        for (j = i + 1; j < MURMUR_MAX_BIRDS; j++) {
            int32_t d, ad;
            if (!e->birds[j].alive) continue;
            d = wrap_diff(e->birds[j].th, e->birds[i].th);
            ad = iabs(d);
            if (ad < SEP_TH) {
                int32_t push = mul_q15((SEP_TH - ad) >> SEP_SHIFT, unf);
                if (d >= 0) { acc_th[i] -= push; acc_th[j] += push; } else { acc_th[i] += push; acc_th[j] -= push; }
            }
        }
    }

    phase_prev = e->phase;
    if (e->chirp_cool > 0) e->chirp_cool--;
    {
        int32_t rel_prev[MURMUR_MAX_BIRDS];
        for (i = 0; i < MURMUR_MAX_BIRDS; i++) {
            murmur_bird_t *b = &e->birds[i];
            int32_t ath, ay, msc;
            rel_prev[i] = (b->th - phase_prev) & POS_MASK;
            if (!b->alive) continue;
            if (b->refr > 0) b->refr--;
            if (--b->wtimer <= 0) {                        /* Wogglebug-style smooth random wind */
                b->wtimer = WIND_HOLD;
                b->tth = rng_bipolar(&e->rng_wind, WIND_MAX);
                b->ty = rng_bipolar(&e->rng_wind, WIND_MAX);
            }
            b->wth += (b->tth - b->wth) >> 5;
            b->wy += (b->ty - b->wy) >> 5;
            ath = (mul_q15(b->wth, wamp) >> 1) + acc_th[i];
            ay = mul_q15(b->wy, wamp) + mul_shr(alt_y - b->y, K_ALT, 16) + mul_shr(mean_y - b->y, K_COH, 16);
            if (b->home >= 0 && e->mem[b->home].on && k > 0) {
                ath += mul_shr(wrap_diff(slot_th(e, b->home), b->th), k, 16);
                ay += mul_shr(note_to_y(e->mem[b->home].note) - b->y, k, 16);
            }
            msc = b->mass + 4;
            b->vth = clamp(b->vth + idiv(ath * 8, msc), -V_MAX, V_MAX);
            b->vy = clamp(b->vy + idiv(ay * 8, msc), -V_MAX, V_MAX);
            b->vth -= mul_shr(b->vth, damp, 16);
            b->vy -= mul_shr(b->vy, damp, 16);
            b->th = (b->th + ((b->vth + 128) >> VEL_SHIFT)) & POS_MASK;
            b->y += (b->vy + 128) >> VEL_SHIFT;
            if (b->y < 0 || b->y > POS_ONE - 1) {          /* Tombola: wall bounce, harder hit = louder chirp */
                int32_t impact = iabs(b->vy);
                b->y = b->y < 0 ? -b->y : 2 * (POS_ONE - 1) - b->y;
                b->vy = -mul_shr(b->vy, RESTITUTION, 16);
                if (impact > CHIRP_V) chirp(e, i, impact);
            }
        }

        /* the beam: one revolution per bar; on an external clock, from pulse to pulse at the pace measured */
        if (e->p[MP_CLOCK]) {
            if (e->clk_k >= 0) {
                int32_t tpp = imax(1, (e->clk_tpp4 + 8) >> 4);
                int32_t off = e->clk_dt >= tpp ? CLK_STEP - 1 : idiv(e->clk_dt * CLK_STEP, tpp);   /* <= 125 x 174762 */
                e->phase = e->clk_k * CLK_STEP + off;
                if (e->clk_dt < 30000) e->clk_dt++;
                if (e->clk_acc < 30000) e->clk_acc++;
            }
            wrapped = e->clk_wrap == 1;
            e->clk_wrap = 0;
        } else {
            inc = mul_shr(e->p[MP_SPIN], BEAM_MAGIC, 24);   /* == floor(bpm * 2^24 / 240000) */
            wrapped = (e->phase + inc) >= POS_ONE;
            e->phase = (e->phase + inc) & POS_MASK;
        }
        for (i = 0; i < MURMUR_MAX_BIRDS; i++) {
            const murmur_bird_t *b = &e->birds[i];
            int32_t rel_now;
            if (!b->alive) continue;
            rel_now = (b->th - e->phase) & POS_MASK;
            if (rel_prev[i] < Q1 && rel_now > Q3) sing(e, i);
        }
    }
    if (wrapped) on_bar(e);
    e->tick++;
}
