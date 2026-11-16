/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Bounce: Murmuration 2's note engine (spec: plan/v2-bounce.md, "The bounce engine"; JS twin: ui/v2/bounce.js).
 *
 * Balls bounce inside a slowly spinning regular polygon. Every wall is a scale degree; a ball hitting a wall plays
 * that wall's note (wall balls), or its own note (key balls, dropped with a key). Harder hit = higher velocity.
 *
 * Plain C99, float only, no 64-bit multiplies, no malloc, no hardware calls, libm only for sinf/cosf/sqrtf/powf.
 * One static world (not re-entrant). Call from one task only (the audio render).
 *
 * How to drive it:
 *   bn_params p; bn_defaults(&p);  ... edit p ...
 *   bn_init(seed, &p);                       once (and again to restart a preset the same way)
 *   bn_set(&p);                              whenever a knob moves (cheap; safe every block)
 *   per audio block: bn_advance(block_ms) or bn_step() once per ms, then
 *                    while (bn_pop(&ev)) play ev.note at ev.velocity for ev.gate_ms
 *   keys:  bn_drop(note)   REC: bn_shake()   clear: bn_clear_keys()
 *   screen (any task, ~30-60 fps): bn_view(&v)  -- copy-out snapshot; read it right after a step for no tearing.
 *
 * Coordinates (bn_view): play-area units, origin at the centre, x to the right, y DOWN (screen convention).
 * The play area has radius 1; the shape's circumradius is the SIZE scale (0.5..1.0). On a 240 x 240 screen with a
 * play-area radius of P pixels: px = cx + x * P, py = cy + y * P. Positive angle = clockwise on screen.
 */
#ifndef BOUNCE_H
#define BOUNCE_H

#include <stdint.h>

#define BN_MAX_BALLS   8     /* wall balls + key balls together */
#define BN_MIN_SIDES   3
#define BN_MAX_SIDES   8
#define BN_TRAIL       8     /* trail points per ball (newest first), one every BN_TRAIL_MS */
#define BN_TRAIL_MS    16
#define BN_QUEUE       32    /* note events waiting to be popped (more are dropped) */

/* Settings. Knob-style fields are 0..1 floats as the knobs give them (spin is -1..1); the engine maps them. */
typedef struct {
    float    gravity;    /* 0..1  -> pull down 0..4 R/s^2                                     default 0.35 */
    float    spin;       /* -1..1 -> shape turn speed; 0 = still, <0 anticlockwise, >0 clockwise.
                            small dead zone at 0; curve: ((|s|-0.04)/0.96)^2 x 4 rad/s          default 0.34 (~0.4 rad/s) */
    float    bounce;     /* 0..1  -> restitution 0.35..1.05 (above 1 adds energy)              default 0.714 (e = 0.85) */
    float    size;       /* 0..1  -> shape scale 0.5..1.0 of the play area (smaller = faster)  default 0.70 (scale 0.85) */
    float    wind;       /* 0..1  -> wandering push 0..1.5 R/s^2, and kicks resting balls      default 0.25 */
    uint8_t  sides;      /* 3..8 walls                                                         default 5 */
    uint8_t  balls;      /* 0..8 wall balls (key balls count toward the cap of 8 too)          default 3 */
    uint8_t  quantize;   /* 0 = off (free time); else grid steps per beat: 8 = 1/32, 4 = 1/16, 2 = 1/8   default 0 */
    uint8_t  ext_clock;  /* 0 = the grid runs from tempo_bpm; 1 = the host calls bn_grid_tick() at each grid point
                            (e.g. from MIDI clock), tempo_bpm is then ignored                   default 0 */
    float    tempo_bpm;  /* 20..300, for quantize                                              default 96 */
    uint16_t length_ms;  /* note gate 20..2000 ms                                              default 180 */
    int8_t   scale[12];  /* scale as semitone offsets from the root, ascending, 0..11, first = 0 */
    uint8_t  scale_len;  /* 1..12 entries used                                                 default 7 (Dorian) */
    uint8_t  root;       /* 0..11 pitch class (0 = C, 2 = D)                                   default 2 (D) */
    int8_t   octave;     /* base octave, MIDI style: 4 means C4 = 60; base note = 12*(octave+1) + root   default 4 */
} bn_params;

/* One note to play. */
typedef struct {
    uint8_t  note;       /* MIDI note 0..127 */
    uint8_t  velocity;   /* 1..127 (24 + 103 x min(1, s/2.5)^0.7, s = impact speed) */
    uint16_t gate_ms;    /* how long to hold it (= length_ms) */
    uint8_t  wall;       /* wall that was hit, 0..sides-1 */
    uint8_t  ball;       /* ball slot 0..7 */
    uint8_t  is_key;     /* 1 = a key ball (sings its own note), 0 = a wall ball */
    uint8_t  _pad;
    float    pan;        /* -1 (left) .. 1 (right): impact x / shape size. Scale it down for a gentle spread. */
    uint32_t t_ms;       /* engine time (ms since bn_init) when the note became due (on the grid if quantized) */
} bn_event;

typedef struct {
    float    x, y;       /* centre, play-area units (see top) */
    float    r;          /* radius, play-area units (0.035..0.07: bigger = lower octave) */
    uint8_t  active;     /* 0 = empty slot, skip it */
    uint8_t  is_key;     /* draw key balls in a different colour */
    uint8_t  colour;     /* palette index 0..7, stable for the ball's life (wall balls: slot; key balls: note % 8) */
    uint8_t  note;       /* key balls: their note; wall balls: 0 */
    float    glow;       /* 1 just after the ball played a note, fades to 0 over ~250 ms */
    uint8_t  trail_n;    /* valid trail points */
    float    tx[BN_TRAIL], ty[BN_TRAIL];   /* trail, newest first */
} bn_ball_view;

typedef struct {
    float    angle;      /* shape rotation, radians (positive = clockwise on screen) */
    uint8_t  sides;      /* walls */
    float    size;       /* shape circumradius = scale 0.5..1.0 */
    float    vx[BN_MAX_SIDES + 1], vy[BN_MAX_SIDES + 1];  /* corners 0..sides-1 (corner[sides] = corner[0]);
                                                            wall k runs from corner k to corner k+1 */
    float    wall_flash[BN_MAX_SIDES];  /* 1 when struck, fades to 0 over 250 ms */
    uint8_t  wall_note[BN_MAX_SIDES];   /* the note a wall ball (middle octave) plays on wall k; for the label */
    float    shake;      /* 1 right after bn_shake(), fades to 0 over 300 ms (screen flash) */
    uint8_t  n_balls;    /* active balls */
    bn_ball_view ball[BN_MAX_BALLS];
} bn_view_t;

/* Fill p with the defaults above. */
void     bn_defaults(bn_params *p);
/* Reset the world: time 0, empty queue, wall balls placed from the seed (same seed = same start). p NULL = defaults. */
void     bn_init(uint32_t seed, const bn_params *p);
/* Apply settings (values are clamped). Changing balls adds/removes wall balls; sides/size keep every ball inside. */
void     bn_set(const bn_params *p);
/* Drop a key ball that sings this note. Returns its slot 0..7. Replaces the oldest key ball, else the newest wall
 * ball, when 8 balls are already in play. */
int      bn_drop(uint8_t note);
/* REC: every ball gets a random kick (2..4 R/s) and the shape a short spin burst. */
void     bn_shake(void);
/* Remove every key ball (wall balls refill up to the BALLS setting). */
void     bn_clear_keys(void);
/* One 1 ms physics step. */
void     bn_step(void);
/* ms steps (= ms calls of bn_step). */
void     bn_advance(uint32_t ms);
/* External clock grid point (only used when ext_clock = 1): releases quantized notes now. */
void     bn_grid_tick(void);
/* Next due note: returns 1 and fills ev, or 0 when none is due. */
int      bn_pop(bn_event *ev);
/* Snapshot for the screen. */
void     bn_view(bn_view_t *v);
/* ms since bn_init. */
uint32_t bn_time_ms(void);

#endif
