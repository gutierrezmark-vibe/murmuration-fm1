/* stand-in for the composer's orrery.h until it lands (screen preview only) */
#pragma once
#include <stdint.h>
#define ORR_MAX_PLANETS 5
#define ORR_MAX_BEADS 9
#define ORR_TAIL_N 24
typedef struct {
    uint8_t active;
    float radius, ecc, tilt, phase, size, glow;   /* radius 0..1, phase radians, size 0..1 */
    uint8_t colour;                               /* palette index */
    uint8_t nbeads;
    float bead[ORR_MAX_BEADS], bead_glow[ORR_MAX_BEADS];
} orr_planet_view_t;
typedef struct {
    orr_planet_view_t planet[ORR_MAX_PLANETS];
    float sun_glow, sun_corona;
    float moon_phase, moon_radius, moon_glow;
    uint8_t comet_active;
    float comet_x, comet_y, comet_glow;           /* orbital plane, -1..1 */
    float tail_x[ORR_TAIL_N], tail_y[ORR_TAIL_N];
    uint8_t tail_n;
    float tension, flare, beat_phase;
    uint8_t beat, world;
    char chord[12];
    const char *section, *world_name;
} orr_view_t;
