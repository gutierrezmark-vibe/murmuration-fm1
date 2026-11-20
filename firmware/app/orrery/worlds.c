/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * ORRERY's eight worlds: each its own harmonic language, bass rhythm, drum feel, planets and melody (all const).
 *
 * Chords: {root above the key, family | flags, bass (NOB or a pedal above the key), bars}.
 * Bass rhythms (16 steps): R root, 5 fifth, 8 octave, 3 third, b flat seventh, A approach (a step into the next
 * chord's root when it changes next bar, else the fifth), r a soft root, - holds the note before, . rest.
 * Drum grids (16 steps): '1'..'9' velocity, '.' none; "" = the lane is silent at that energy.
 */
#include "orr_int.h"

#define C(r, f, b, n) {(int8_t)(r), (uint8_t)(f), (int8_t)(b), (uint8_t)(n)}
#define CE {0, 0, NOB, 0}

const orr_world_t ORR_WORLDS[ORR_NWORLD] = {
    /* 1 NEBULA: weightless, Eno; F Lydian; Imaj7 - II/I - vi9, slow pedals; lifts by a major third at flares */
    {"NEBULA", 72, 5, 0, 60, 7, {0, 2, 4, 6, 7, 9, 11}, WC_ADD9 | WC_S11, 0,
     {{C(0, FAM_MAJ, NOB, 2), C(2, FAM_MAJ, 0, 2), C(0, FAM_MAJ, NOB, 2), C(9, FAM_MIN, NOB, 2), CE, CE},
      {C(9, FAM_MIN, NOB, 2), C(7, FAM_MAJ, NOB, 2), C(0, FAM_MAJ, NOB, 2), C(2, FAM_MAJ, 0, 2), CE, CE},
      {C(0, FAM_MAJ, NOB, 4), C(2, FAM_MAJ, 0, 4), CE, CE, CE, CE},
      {C(4, FAM_MIN, NOB, 2), C(9, FAM_MIN, NOB, 2), C(7, FAM_SUS2, NOB, 2), C(2, FAM_MAJ, NOB, 2), CE, CE}},
     {4, 4, 2, 4},
     {C(2, FAM_MAJ, 0, 2), C(7, FAM_SUS4 | CF_MIN1, NOB, 2)},
     {{C(4, FAM_MAJ | CF_MIN1, NOB, 2), 4}, {C(8, FAM_MAJ | CF_MIN1, NOB, 2), 8}, {C(9, FAM_MIN | CF_MIN1, NOB, 2), 0}},
     {C(10, FAM_MAJ, NOB, 2), C(8, FAM_MAJ, NOB, 2), C(3, FAM_MAJ, NOB, 2)},
     {"R---------------", "R-------5-------", "R-----5-----8-A-"}, 33,
     {ORR_DRUM_KICK, ORR_DRUM_RIM, ORR_DRUM_HATC, ORR_DRUM_SHAKER, ORR_DRUM_BRUSH, ORR_DRUM_TOM},
     {{"5...............", "", "", "..3...3...3...3.", "", ""},
      {"6.......4.......", "........4.......", "", "..4.2.4...4.2.4.", "", "..............3."},
      {"7.....4...6.....", "....5.......5...", "3.2.3.2.3.2.3.2.", "..5...5...5...5.", "", "..........3...3."}},
     {R_PEND, R_UP, R_WALK, R_OCT, R_BROKEN}, {72, 67, 60, 55, 52}, {180, 140, 120, 200, 160},
     69, 0, 95, 72, 4, 40, 70},

    /* 2 PULSAR: Berlin-school drive; A Aeolian; i - VI - III - VII ostinati; chromatic mediants at flares */
    {"PULSAR", 112, 9, 0, 15, 7, {0, 2, 3, 5, 7, 8, 10}, 0, 0,
     {{C(0, FAM_MIN, NOB, 2), C(8, FAM_MAJ, NOB, 2), C(3, FAM_MAJ, NOB, 2), C(10, FAM_MAJ, NOB, 2), CE, CE},
      {C(0, FAM_MIN, NOB, 1), C(10, FAM_MAJ, NOB, 1), C(8, FAM_MAJ, NOB, 1), C(10, FAM_MAJ, NOB, 1), CE, CE},
      {C(0, FAM_MIN, NOB, 2), C(5, FAM_MIN, NOB, 2), C(8, FAM_MAJ, NOB, 2), C(7, FAM_MIN, NOB, 2), CE, CE},
      {C(0, FAM_MIN, NOB, 2), C(8, FAM_MAJ, 0, 2), C(10, FAM_MAJ, 0, 2), C(0, FAM_MIN, NOB, 2), CE, CE}},
     {4, 4, 4, 4},
     {C(5, FAM_MIN, NOB, 2), C(7, FAM_DOM | CF_MIN1, NOB, 2)},
     {{C(8, FAM_MIN | CF_MIN1, NOB, 2), 8}, {C(4, FAM_MIN | CF_MIN1, NOB, 2), 4}, {C(8, FAM_MAJ | CF_MIN1, NOB, 2), 0}},
     {C(1, FAM_MAJ, NOB, 2), C(7, FAM_DOM, NOB, 2), C(5, FAM_MAJ, NOB, 2)},
     {"R.R.R.R.R.R.R.R.", "R.8.R.8.R.8.R.8A", "RR8RR8RRR8RR8R8A"}, 33,
     {ORR_DRUM_KICK, ORR_DRUM_CLAP, ORR_DRUM_HATC, ORR_DRUM_HATO, ORR_DRUM_SHAKER, ORR_DRUM_TOM},
     {{"7...7...7...7...", "", "..4...4...4...4.", "", "", ""},
      {"9...8...9...8...", "....7.......7...", "4.5.4.5.4.5.4...", "..............5.", "", ""},
      {"9...8...9...8.6.", "....8.......8..4", "53.353.353.353.3", "..6...6...6...6.", "3.3.3.3.3.3.3.3.", ""}},
     {R_UP, R_PEND, R_OCT, R_WALK, R_DOWN}, {69, 64, 57, 52, 45}, {55, 60, 50, 70, 90},
     69, 1, 80, 64, 4, 50, 115},

    /* 3 AURORA: bright, joyful, Reich shimmer; D major / Mixolydian; I - V/7 - IV - ii7, suspensions */
    {"AURORA", 96, 2, 8, 35, 7, {0, 2, 4, 5, 7, 9, 11}, WC_ADD9 | WC_69 | WC_SUS, 0,
     {{C(0, FAM_MAJ | CF_SUSRES, NOB, 2), C(7, FAM_MAJ, 11, 2), C(5, FAM_MAJ | CF_SUSRES, NOB, 2), C(2, FAM_MIN, NOB, 2), CE, CE},
      {C(0, FAM_MAJ, NOB, 1), C(10, FAM_MAJ, NOB, 1), C(5, FAM_MAJ, NOB, 2), CE, CE, CE},
      {C(9, FAM_MIN, NOB, 2), C(5, FAM_MAJ, NOB, 2), C(0, FAM_MAJ, NOB, 2), C(7, FAM_MAJ | CF_SUSRES, NOB, 2), CE, CE},
      {C(5, FAM_MAJ, NOB, 1), C(7, FAM_MAJ, NOB, 1), C(4, FAM_MIN, NOB, 1), C(9, FAM_MIN, NOB, 1), C(2, FAM_MIN, NOB, 2), C(7, FAM_SUS4, NOB, 2)}},
     {4, 3, 4, 6},
     {C(5, FAM_MAJ, 7, 2), C(7, FAM_SUS4 | CF_MIN1, NOB, 2)},
     {{C(9, FAM_MIN | CF_MIN1, NOB, 2), 0}, {C(2, FAM_MAJ | CF_MIN1, NOB, 2), 2}, {C(8, FAM_MAJ | CF_MIN1, NOB, 2), 0}},
     {C(5, FAM_MIN, NOB, 2), C(10, FAM_MAJ, NOB, 2), C(8, FAM_MAJ, NOB, 2)},
     {"R-------5-------", "R..R..5.R...5.A.", "R.RR..5.R.R...5A"}, 33,
     {ORR_DRUM_KICK, ORR_DRUM_CLAP, ORR_DRUM_HATC, ORR_DRUM_HATO, ORR_DRUM_SHAKER, ORR_DRUM_RIM},
     {{"6.......5.......", "", "", "", "4.2.4.2.4.2.4.2.", ""},
      {"7.....5.7.......", "....6.......6...", "", "", "5.3.5.3.5.3.5.3.", "..........4....."},
      {"8.....6.8...5...", "....7.......7...", "..5...5...5.....", "..............4.", "6464646464646464", "...4......4..4.."}},
     {R_BROKEN, R_UP, R_PEND, R_OCT, R_WALK}, {74, 67, 62, 57, 50}, {70, 80, 70, 90, 100},
     72, 1, 85, 66, 4, 60, 105},

    /* 4 ECLIPSE: cinematic, tense, beautiful; E Phrygian / harmonic minor; i - bII/i - v - bVI; pedals; Picardy */
    {"ECLIPSE", 84, 4, 0, 50, 7, {0, 1, 3, 5, 7, 8, 10}, WC_B9, 0,
     {{C(0, FAM_MIN, NOB, 2), C(1, FAM_MAJ, 0, 2), C(7, FAM_MIN, NOB, 2), C(8, FAM_MAJ, NOB, 2), CE, CE},
      {C(0, FAM_MIN, NOB, 2), C(8, FAM_MAJ, NOB, 2), C(1, FAM_MAJ, NOB, 2), C(7, FAM_DOM | CF_MIN1, NOB, 2), CE, CE},
      {C(0, FAM_MIN, NOB, 2), C(5, FAM_MIN, NOB, 2), C(8, FAM_MAJ, NOB, 2), C(7, FAM_DOM, NOB, 2), CE, CE},
      {C(0, FAM_MMAJ, NOB, 4), C(1, FAM_MAJ, 0, 4), CE, CE, CE, CE}},
     {4, 4, 4, 2},
     {C(8, FAM_MAJ, NOB, 2), C(7, FAM_DOM | CF_MIN1 | CF_ALT, NOB, 2)},
     {{C(0, FAM_MAJ | CF_MIN1, NOB, 2), 0}, {C(8, FAM_MAJ | CF_MIN1, NOB, 2), 0}, {C(11, FAM_MIN | CF_MIN1, NOB, 2), 11}},
     {C(6, FAM_HDIM, NOB, 2), C(3, FAM_AUG, NOB, 2), C(10, FAM_MAJ, NOB, 2)},
     {"R---------------", "R-------------R-", "R..R..R.R..R..RA"}, 33,
     {ORR_DRUM_KICK, ORR_DRUM_SNARE, ORR_DRUM_HATC, ORR_DRUM_RIM, ORR_DRUM_TOM, ORR_DRUM_TOMHI},
     {{"", "", "", "", "6.......3.......", ""},
      {"7.........5.....", "", "", "............4...", "....5.......4.3.", "......3.......3."},
      {"8.....6...8.....", "....7.......7...", "3.2.3.2.3.2.3.2.", "", "......5.....5.4.", "..3.......3....."}},
     {R_PEND, R_DOWN, R_WALK, R_OCT, R_UP}, {71, 64, 59, 52, 47}, {90, 110, 80, 140, 120},
     67, 0, 98, 70, 4, 35, 80},

    /* 5 TIDES: warm groove; G Dorian; i7 - IV7 */
    {"TIDES", 100, 7, 28, 45, 7, {0, 2, 3, 5, 7, 9, 10}, WC_ADD9, 0,
     {{C(0, FAM_MIN | CF_MIN1, NOB, 2), C(5, FAM_DOM, NOB, 2), CE, CE, CE, CE},
      {C(0, FAM_MIN | CF_MIN1, NOB, 1), C(5, FAM_DOM, NOB, 1), C(0, FAM_MIN, NOB, 1), C(10, FAM_MAJ, NOB, 1), CE, CE},
      {C(0, FAM_MIN | CF_MIN1, NOB, 2), C(5, FAM_DOM, NOB, 2), C(3, FAM_MAJ | CF_MIN1, NOB, 2), C(2, FAM_MIN | CF_MIN1, NOB, 2), CE, CE},
      {C(10, FAM_MAJ, NOB, 2), C(5, FAM_DOM, NOB, 2), C(0, FAM_MIN, NOB, 4), CE, CE, CE}},
     {2, 4, 4, 3},
     {C(3, FAM_MAJ, NOB, 2), C(5, FAM_DOM | CF_MIN1, NOB, 2)},
     {{C(3, FAM_MAJ | CF_MIN1, NOB, 2), 0}, {C(5, FAM_MIN | CF_MIN1, NOB, 2), 5}, {C(8, FAM_MAJ | CF_MIN1, NOB, 2), 0}},
     {C(1, FAM_DOM, NOB, 2), C(8, FAM_MAJ, NOB, 2), C(7, FAM_DOM, NOB, 2)},
     {"R-----5-R-------", "R..R.5..R.b.5.A.", "R.rR.5.rR.b.5rA."}, 33,
     {ORR_DRUM_KICK, ORR_DRUM_BRUSH, ORR_DRUM_HATC, ORR_DRUM_RIM, ORR_DRUM_SHAKER, ORR_DRUM_TOM},
     {{"5.......", "..3...3...3...3.", "", "", "", ""},
      {"7.....5...6.....", "3.3.4.3.3.3.4.3.", "", "....5.......5...", "..3...3...3...3.", ""},
      {"7.....5.6.....4.", "3.3.5.3.3.3.5.3.", "4.4.4.4.4.4.4.4.", "....6.......6..3", "3333333333333333", "..............4."}},
     {R_WALK, R_PEND, R_BROKEN, R_UP, R_OCT}, {69, 64, 59, 55, 50}, {60, 80, 70, 90, 100},
     70, 1, 85, 62, 4, 70, 90},

    /* 6 SOLSTICE: slow golden chords; Eb major, plagal, IV - I add9 */
    {"SOLSTICE", 64, 3, 0, 70, 7, {0, 2, 4, 5, 7, 9, 11}, WC_ADD9 | WC_69, 0,
     {{C(5, FAM_MAJ, NOB, 2), C(0, FAM_MAJ, NOB, 2), CE, CE, CE, CE},
      {C(9, FAM_MIN, NOB, 2), C(5, FAM_MAJ, NOB, 2), C(0, FAM_MAJ, NOB, 2), C(0, FAM_MAJ, 4, 2), CE, CE},
      {C(2, FAM_MIN, NOB, 2), C(5, FAM_MAJ, 7, 2), C(0, FAM_MAJ, NOB, 4), CE, CE, CE},
      {C(5, FAM_MAJ, NOB, 1), C(4, FAM_MIN, NOB, 1), C(2, FAM_MIN, NOB, 1), C(0, FAM_MAJ, NOB, 1), CE, CE}},
     {2, 4, 3, 4},
     {C(5, FAM_MIN, NOB, 2), C(5, FAM_MAJ, 7, 2)},
     {{C(8, FAM_MAJ | CF_MIN1, NOB, 2), 0}, {C(0, FAM_MAJ | CF_MIN1, NOB, 2), 0}, {C(10, FAM_MAJ | CF_MIN1, NOB, 2), 0}},
     {C(5, FAM_MIN, NOB, 2), C(8, FAM_MAJ, NOB, 2), C(10, FAM_MAJ, NOB, 2)},
     {"R-------5-------", "R-------5---3---", "R-----5-R-----5A"}, 33,
     {ORR_DRUM_KICK, ORR_DRUM_BRUSH, ORR_DRUM_SHAKER, ORR_DRUM_TOM, ORR_DRUM_HATC, ORR_DRUM_RIM},
     {{"", "", "........3.......", "", "", ""},
      {"5.......4.......", "....3.......3...", "..3...3...3...3.", "", "", ""},
      {"6.....4.5.......", "....5.......5...", "..4...4...4...4.", "..............3.", "", "..........3....."}},
     {R_UP, R_PEND, R_BROKEN, R_OCT, R_DOWN}, {72, 65, 60, 55, 48}, {150, 130, 120, 180, 160},
     69, 0, 98, 74, 4, 40, 70},

    /* 7 QUASAR: fast, sparkling; C whole-tone; dominant and augmented chords; flares by major thirds */
    {"QUASAR", 128, 0, 0, 10, 6, {0, 2, 4, 6, 8, 10, 0}, 0, 0,
     {{C(0, FAM_DOM, NOB, 2), C(2, FAM_DOM, NOB, 2), CE, CE, CE, CE},
      {C(0, FAM_AUG, NOB, 1), C(4, FAM_AUG, NOB, 1), C(8, FAM_AUG, NOB, 1), C(0, FAM_AUG, NOB, 1), CE, CE},
      {C(0, FAM_DOM, NOB, 2), C(10, FAM_DOM, NOB, 2), C(8, FAM_AUG, NOB, 2), C(6, FAM_DOM, NOB, 2), CE, CE},
      {C(0, FAM_DOM | CF_MIN1, NOB, 4), C(2, FAM_DOM | CF_MIN1, 0, 4), CE, CE, CE, CE}},
     {2, 4, 4, 2},
     {C(8, FAM_AUG, NOB, 2), C(6, FAM_DOM | CF_MIN1, NOB, 2)},
     {{C(4, FAM_AUG, NOB, 2), 4}, {C(6, FAM_DOM | CF_MIN1, NOB, 2), 6}, {C(10, FAM_DOM, NOB, 2), 0}},
     {C(1, FAM_DOM, NOB, 2), C(3, FAM_MIN, NOB, 2), C(9, FAM_MIN, NOB, 2)},
     {"R.R.R.R.R.R.R.R.", "R8R8R8R8R8R8R8R8", "RR8RR8RRR8RR8RRA"}, 33,
     {ORR_DRUM_KICK, ORR_DRUM_CLAP, ORR_DRUM_HATC, ORR_DRUM_HATO, ORR_DRUM_SHAKER, ORR_DRUM_TOMHI},
     {{"8...8...8...8...", "", "..4...4...4...4.", "", "", ""},
      {"9...9...9...9...", "....7.......7...", "4..34..34..34..3", "..5...5...5...5.", "", ""},
      {"9...9...9...9...", "....8.......8...", "54.454.454.454.4", "..6...6...6...6.", "3.3.3.3.3.3.3.3.", "...........3..3."}},
     {R_UP, R_OCT, R_PEND, R_DOWN, R_WALK}, {72, 67, 60, 55, 48}, {45, 50, 60, 70, 80},
     72, 2, 70, 60, 2, 50, 125},

    /* 8 VOID: sparse, deep space; C# Aeolian, quartal chords */
    {"VOID", 56, 1, 0, 90, 7, {0, 2, 3, 5, 7, 8, 10}, 0, 0,
     {{C(0, FAM_QRT, NOB, 4), C(10, FAM_QRT, NOB, 4), CE, CE, CE, CE},
      {C(0, FAM_QRT, NOB, 4), C(5, FAM_QRT, NOB, 4), C(3, FAM_QRT, NOB, 4), C(10, FAM_QRT, NOB, 4), CE, CE},
      {C(0, FAM_QRT, NOB, 4), C(8, FAM_QRT, 0, 4), CE, CE, CE, CE},
      {C(0, FAM_MIN, NOB, 4), C(7, FAM_QRT, NOB, 4), CE, CE, CE, CE}},
     {2, 4, 2, 2},
     {C(5, FAM_QRT, NOB, 2), C(7, FAM_SUS4 | CF_MIN1, NOB, 2)},
     {{C(6, FAM_QRT, NOB, 2), 6}, {C(8, FAM_MAJ | CF_MIN1, NOB, 2), 0}, {C(3, FAM_QRT, NOB, 2), 3}},
     {C(1, FAM_QRT, NOB, 2), C(6, FAM_QRT, NOB, 2), C(9, FAM_QRT, NOB, 2)},
     {"R---------------", "R---------------", "R-------5-------"}, 33,
     {ORR_DRUM_KICK, ORR_DRUM_RIM, ORR_DRUM_TOM, ORR_DRUM_TOMHI, ORR_DRUM_SHAKER, ORR_DRUM_BRUSH},
     {{"", "", "", "", "", ""},
      {"4...............", "", "........3.......", "", "", ""},
      {"5.......4.......", "....3.......3...", "..........3.....", "", "..2...2...2...2.", ""}},
     {R_WALK, R_PEND, R_OCT, R_UP, R_DOWN}, {76, 67, 60, 53, 48}, {200, 180, 160, 220, 200},
     67, 0, 100, 66, 4, 20, 45},
};
