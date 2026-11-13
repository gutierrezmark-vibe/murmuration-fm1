/* SPDX-License-Identifier: MPL-2.0 */
/* Murmur: the Murmuration generative note engine (C port of research/generative-lab/murmur-core.js and
 * murmur-engine.js, spec in research/generative-engines.md section 7).
 *
 * Stand-alone: no hardware calls, no libm, no malloc, C99. Notes out only.
 * Call murmur_tick() 1000 times a second, then drain events with murmur_pop().
 * Same seed + same control moves at the same ticks = the same events as the JS engine, bit for bit.
 *
 * All state is plain data inside murmur_t (no pointers), so the struct can be copied to flash as is.
 */
#ifndef MURMUR_H
#define MURMUR_H

#include <stdint.h>

#define MURMUR_TICK_HZ     1000
#define MURMUR_MAX_BIRDS   12
#define MURMUR_MAX_CORE    8
#define MURMUR_MAX_SLOTS   16
#define MURMUR_MAX_EVENTS  32
#define MURMUR_SCALE_COUNT 10
#define MURMUR_NOTE_SPAN   37      /* semitones 0..36 above the base note */
#define MURMUR_BASE_NOTE   36      /* MIDI C2; the real base is BASE_NOTE + root */
#define MURMUR_POS_ONE     (1 << 24)
#define MURMUR_POS_MASK    (MURMUR_POS_ONE - 1)

enum { MST_WANDER, MST_FLOCK, MST_MOTIF, MST_SCATTER, MST_COUNT };
enum { MEV_SING, MEV_CHIRP };
enum { MP_SETTLE, MP_SLIP, MP_GROW, MP_BIRDS, MP_WIND, MP_ALTITUDE, MP_HARMONY, MP_SPIN, MP_SCALE, MP_ROOT, MP_STEPS,
       MP_MASK,          /* the pool mask: bit i = root + i semitones (the root always in); default all 12 (0xFFF) */
       MP_HOLD,          /* hold the motif (0/1, default 0): no scatter; the slots sounding when it was held are never
                          * forgotten or overwritten, no new notes are written (hatchlings still come and go) */
       MP_CLOCK,         /* 1: the beam follows an external clock (murmur_clock_pulse, 96 a bar), not Spin; setting it
                          * to 1 (again) waits for the bar's first pulse (a MIDI start); default 0 */
       MP_COUNT };
#define MURMUR_MASK_ALL 0xFFF
#define MURMUR_MASK_W   96   /* a note the player put in that the scale lacks (weight <= 32) counts as this weight */

typedef struct { uint32_t s; } murmur_rng_t;

typedef struct {
    uint8_t alive, core, gen, mass;    /* core = part of the Birds count; gen = Bloom depth (0..4); mass 1..8 */
    int8_t  home, last;                /* memory slot it roosts at (-1 none); last note (quantizer hysteresis) */
    int8_t  life;                      /* bars left (hatchlings only) */
    uint8_t pad_;
    int16_t refr;                      /* ticks before it may sing again */
    int16_t wtimer;                    /* ticks until next wind target */
    int32_t th, y, vth, vy;            /* position (Q24) and velocity (Q24 << 8) */
    int32_t wth, wy, tth, ty;          /* smoothed wind and its current target */
} murmur_bird_t;

typedef struct { uint8_t on; int8_t note; uint8_t vel; int8_t owner; uint8_t gen; } murmur_slot_t;

typedef struct {
    uint32_t tick;                     /* engine tick the event was made on */
    uint8_t  kind, bird, note, vel;    /* kind MEV_SING/MEV_CHIRP; note = final MIDI note (BASE_NOTE + root + s) */
    uint16_t dur;                      /* gate in ticks (ms) */
    uint8_t  gen, mass, state;
    int16_t  focus;                    /* Q15 */
} murmur_ev_t;

typedef struct murmur_t {
    uint32_t seed, tick, bar;
    int32_t  phase, focus, focus_acc;  /* beam phase Q24; focus Q15; focus accumulator Q27 */
    uint8_t  state;
    int8_t   scatter_bars;
    int16_t  chirp_cool;
    uint32_t lock_bars;                /* JS lets this count up without limit while cohesive, so keep 32 bits */
    uint32_t state_changes;
    int32_t  p[MP_COUNT];
    murmur_bird_t birds[MURMUR_MAX_BIRDS];
    murmur_slot_t mem[MURMUR_MAX_SLOTS];
    murmur_rng_t  rng_wind, rng_ev, rng_grow, rng_flock;   /* 4 independent streams */
    murmur_ev_t   ev[MURMUR_MAX_EVENTS];                   /* ring, oldest first */
    uint8_t  ev_head, ev_count;
    uint8_t  wt[12];                   /* the weights in use: the scale's, through the pool mask */
    uint16_t hold_mask;                /* the slots sounding when the motif was held (bit k: slot k) */
    uint8_t  clk_wrap;                 /* external clock: a bar ended since the last tick */
    int8_t   clk_k;                    /* external clock: the pulse in the bar, 0..95 (-1: waiting for the first) */
    int32_t  clk_dt, clk_tpp4;         /* ticks since that pulse; ticks per pulse measured (Q4, 16..2000) */
    int32_t  clk_n, clk_acc;           /* the pace: pulses and ticks in this quarter note */
} murmur_t;

void murmur_init(murmur_t *e, uint32_t seed);
void murmur_set_param(murmur_t *e, int id, int32_t v);   /* same ids, clamps and defaults as the JS */
void murmur_tick(murmur_t *e);                            /* one 1 kHz tick */
void murmur_scatter_now(murmur_t *e);                     /* the Scatter! button */
void murmur_clock_pulse(murmur_t *e);                     /* one external clock pulse (MIDI: 24 a quarter), MP_CLOCK on */
int  murmur_pop(murmur_t *e, murmur_ev_t *out);           /* 1 and fills *out while events are queued */

/* helpers a screen may want (same as the JS exports) */
int32_t murmur_ticks_per_bar(const murmur_t *e);
int32_t murmur_slot_th(const murmur_t *e, int k);         /* angle (Q24) of memory slot k */
int32_t murmur_note_to_y(int s);                          /* roost height (Q24) of semitone s (0..36) */

extern const char *const murmur_scale_names[MURMUR_SCALE_COUNT];
extern const uint8_t murmur_scale_weights[MURMUR_SCALE_COUNT][12];
extern const char *const murmur_state_names[MST_COUNT];

/* read-only getters for a screen */
static inline int     murmur_state(const murmur_t *e) { return e->state; }
static inline int32_t murmur_focus(const murmur_t *e) { return e->focus; }
static inline uint32_t murmur_bar(const murmur_t *e) { return e->bar; }
static inline int32_t murmur_phase(const murmur_t *e) { return e->phase; }
static inline int32_t murmur_param(const murmur_t *e, int id) { return (id >= 0 && id < MP_COUNT) ? e->p[id] : 0; }
static inline const murmur_bird_t *murmur_bird(const murmur_t *e, int i) { return &e->birds[i]; }
static inline const murmur_slot_t *murmur_slot(const murmur_t *e, int k) { return &e->mem[k]; }

#endif
