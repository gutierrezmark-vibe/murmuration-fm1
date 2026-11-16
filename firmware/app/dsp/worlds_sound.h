/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Mark Gutierrez */
/* Murmuration 3 (ORRERY): each world's sound. For the 8 worlds of plan/v3-orrery.md: the 4 voiced parts' sounds
 * (eng_sound_t + eng_params_t), the parts' levels / pans / sends, their voice budgets, the shared effects and the drum
 * kit. Data plus a helper that hands a world to the engine (engine.h's multi-part API) for a block. */
#pragma once
#include <stdint.h>
#include "engine.h"

enum { WS_NEBULA, WS_PULSAR, WS_AURORA, WS_ECLIPSE, WS_TIDES, WS_SOLSTICE, WS_QUASAR, WS_VOID, WS_NWORLD };

typedef struct {
    const char *name;                    /* "NEBULA" */
    const char *part_name[ENG_NPART];    /* each part's sound, for the screen: "AIRY PAD", "GLASS PLUCK", ... */
    eng_sound_t snd[ENG_NVPART];         /* SUN, PLANETS, MOON, COMET */
    eng_params_t prm[ENG_NVPART];        /* their knobs (the effect fields in them unused: fx has those) */
    eng_mix_t mix[ENG_NPART];            /* levels, pans, sends (DRUMS too) */
    uint8_t budget[ENG_NVPART];          /* voices: sum 10 */
    eng_params_t fx;                     /* the shared effects (chorus, delay, reverb, shimmer fields); its
                                          * dly_samples unused: dly_beats sets the delay in time */
    float dly_beats;                     /* the delay's time in beats (0.75 = a dotted eighth) */
    eng_drumkit_t kit;
} ws_world_t;

const ws_world_t *ws_world(uint32_t w);  /* w 0..WS_NWORLD-1 (wraps) */

/* the shared effects for a block: the world's, at bpm, scaled by SPACE (0..1; 0.5 = as voiced: 0 drier and smaller,
 * 1 a huge wet space with more shimmer) */
void ws_fx(const ws_world_t *w, float bpm, float space, eng_params_t *out);
/* a part's knobs with ENERGY (0..1; 0.5 = as voiced) on them: lower, darker and softer; higher, brighter (the filters
 * open up to ~1 octave) and snappier */
void ws_part(const ws_world_t *w, uint32_t part, float energy, eng_params_t *out);
/* everything for a block (the helper the app may use as is): eng_set_part x4 with ws_part, eng_set_fx with ws_fx,
 * eng_part_mix x5, eng_part_budget, eng_drum_kit. drums: the DRUMS knob's level 0..1 (times the world's) */
void ws_play(const ws_world_t *w, float bpm, float space, float energy, float drums, uint32_t n);
