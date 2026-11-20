/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * ORRERY's insides shared by orrery.c (the composer) and worlds.c (each world's musical data, all const = flash).
 * Not for the rest of the app: use orrery.h.
 */
#ifndef ORR_INT_H
#define ORR_INT_H

#include <stdint.h>
#include "orrery.h"

/* chord families (low 4 bits of orr_chord_t.fam) */
enum { FAM_MAJ, FAM_MIN, FAM_DOM, FAM_SUS2, FAM_SUS4, FAM_DIM, FAM_AUG, FAM_QRT, FAM_MMAJ, FAM_HDIM, NFAM };
/* chord flags (high bits of fam) */
#define CF_MIN1   0x10    /* at least colour level 1 (a 7th: e.g. the dominant before a flare) */
#define CF_SUSRES 0x20    /* starts as a sus4, the 4th falls to the 3rd at beat 3 (a suspension) */
#define CF_ALT    0x40    /* the family's other colour (add9 for maj7, 7b9 for 13 ...) */
#define CF_FAM(f) ((f) & 0x0F)
#define NOB (-1)          /* bass: none (the root) */

/* a chord of a progression: root and bass as semitones above the key centre */
typedef struct {
    int8_t  root;         /* 0..11 above the key */
    uint8_t fam;          /* FAM_* | CF_* */
    int8_t  bass;         /* NOB, or 0..11 above the key: a pedal / slash bass */
    uint8_t bars;         /* 1..4 */
} orr_chord_t;

/* a flare's surprise: the chord, and how far the key centre moves with it (0 = stays) */
typedef struct {
    orr_chord_t c;
    int8_t  key_shift;    /* semitones (0..11) */
} orr_flare_t;

#define ORR_NPROG  4
#define ORR_PLEN   6
#define ORR_NLANE  6

typedef struct {
    const char *name;
    uint8_t bpm;
    uint8_t key;          /* default key centre pitch class */
    uint8_t swing;        /* % of a 16th the off 16ths are late (0..40) */
    uint8_t human;        /* timing looseness, 0.1 ms units of random delay (0..120) */
    uint8_t nscale;       /* 6 or 7 */
    uint8_t scale[7];     /* the mode, semitones above the key */
    uint8_t colour;       /* WC_* */
    uint8_t flat;         /* spell with flats when the key's parent major is a flat key (computed) -- unused, 0 */
    orr_chord_t prog[ORR_NPROG][ORR_PLEN];
    uint8_t plen[ORR_NPROG];
    orr_chord_t approach[2];     /* the run-up to a flare: first half, second half */
    orr_flare_t flare[3];        /* the surprise at the flare */
    orr_chord_t borrow[3];       /* borrowed / chromatic chords at high TENSION */
    const char *moon[3];         /* bass rhythm by energy: 16 steps of R 5 8 3 b A r - . */
    uint8_t moon_reg;            /* the bass's lowest note (MIDI) */
    uint8_t lane[ORR_NLANE];     /* the drum on each lane (ORR_DRUM_*) */
    const char *drum[3][ORR_NLANE];   /* drum grids by energy: 16 steps, '1'..'9' velocity, '.' none */
    uint8_t rule[ORR_MAX_PLANETS];    /* each planet's arpeggio rule (R_*) */
    uint8_t preg[ORR_MAX_PLANETS];    /* each planet's register (MIDI, its lowest root) */
    uint8_t pgate[ORR_MAX_PLANETS];   /* each planet's gate, % of its step (legato > 100) */
    uint8_t comet_reg;           /* the melody's centre (MIDI) */
    uint8_t comet_pace;          /* 0 slow, 1 medium, 2 fast: which motif rhythms */
    uint8_t comet_legato;        /* % */
    uint8_t sun_vel;             /* the pad's velocity at energy 0.5 */
    uint8_t runup_bars;          /* the conjunction's build: 2..4 bars */
    uint8_t moon_approach;       /* % chance of an approach note before a chord change */
    uint8_t pdens;               /* the planets' bead density, % (VOID sparse, QUASAR busy) */
} orr_world_t;

/* world colours */
#define WC_ADD9  0x01     /* major level 1 = add9 (else maj7) */
#define WC_S11   0x02     /* major level 2-3 = maj7#11 (Lydian) */
#define WC_B9    0x04     /* dominant level 3 = 7b9 */
#define WC_69    0x08     /* major level 2 = 6/9 */
#define WC_SUS   0x10     /* likes suspensions: sus2 on plain triads now and then */

/* arpeggio rules */
enum { R_UP, R_DOWN, R_PEND, R_WALK, R_OCT, R_BROKEN, NRULE };

extern const orr_world_t ORR_WORLDS[ORR_NWORLD];

#endif
