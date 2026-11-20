/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Mark Gutierrez */
/* Murmuration 3 (ORRERY): the screen. A tilted 3-D orrery under a drifting nebula, drawn from the composer's view
 * (orrery/orrery.h, orr_view_t). Part of app.c's unity build: app.c #includes this file AFTER knob_draw / kn_small /
 * mix565 (e.g. just before draw()), so it uses the platform's canvas (cv_px, cv_text, text_w, swap16, lcd_sync,
 * lcd_blit), the fonts (FONT_T/XS/B/M/L) and app.c's knob arcs. Nothing here touches the audio.
 *
 * ENTRY POINTS (all from the control task, app_frame):
 *   orr_screen_init()                   once, in app_ui_init (after knobs_init): the LUTs, the nebula, the stars.
 *   orr_screen_draw(view, in)           the whole 240 x 240 screen, in two bands of 120 rows (the canvas holds 144);
 *                                       call it about every 33 ms while ORRERY's HOME shows (30 fps; 40 ms is fine).
 *       view: the composer's latest snapshot (read only).
 *       in:   orr_screen_in_t: now (plat_ms), the knob row (shown while a knob moves, or on HOME 2), and the times of
 *             the three ORRERY events the screen reacts to: the PART chosen with ARP, the WORLD turned with ALGO,
 *             ALIGN pressed (REC). ORR_NEVER: not lately. The cards fade by themselves.
 *   orr_screen_part_name(part)          "SUN", "PLANETS", ... (for app_say / the screen reader).
 *
 * WHAT IT DRAWS, back to front: a nebula (a per-world colour ramp over a soft value-noise map, drifting slowly) with
 * three layers of stars at different drift speeds (parallax), a few twinkling; the orbits as perspective ellipses
 * (anti-aliased, additive; the far half dim, the near half bright) with their beads (flaring when struck); depth-sorted
 * bodies: planets as lit spheres (their sunlit side toward the sun, so they show phases), glow halos, short trails, a
 * ring round the biggest; the moon; the comet with a long fading tail; the sun with a breathing halo, a corona of
 * flickering rays and a ring that pulses out on every beat; conjunction lines that brighten as the planets align; the
 * FLARE (bloom, a lens streak, rays, a shock ring, a white-gold wash over the sky); the chord name large at the top
 * (the root in FONT_L, the quality in FONT_B: FONT_L has no lower case), the world and the section small at the
 * bottom with the bar's beats; the knob row over a dark glass band when asked.
 *
 * COST (measured on the host with the real composer, screen_preview's counters; plan/v3-log-screen.md): the sky pass
 * writes every pixel once (57,600 px: two table lookups, a multiply, a dither; integer only), then the scene blends
 * about 12,000-23,000 pixels on a calm frame, 24,000-37,000 busy or building, and 74,000-93,000 at a flare's peak
 * (the bloom; it fades over ~2 bars). No per-pixel float: floats only per vertex (~500 orbit points a frame) and per
 * body. The screen goes out in four 72-row bands, double-buffered in the canvas's two halves, so each band is drawn
 * while the last one's SPI transfer runs (~21 ms a full screen at the panel's ~44 MHz). ORR_SCREEN_PLAIN_SKY drops
 * the nebula if it is ever needed. */
#include "orrery/orrery.h"

#define ORR_NEVER 0xFFFFFFFFu
enum { ORR_PART_SUN, ORR_PART_PLANETS, ORR_PART_MOON, ORR_PART_COMET, ORR_PART_DRUMS, ORR_NPART };
typedef struct {
    const char *name;                    /* par_name(p) */
    char value[24];                      /* param_text(p, value) */
    int16_t frac;                        /* par_frac(p, 240) */
    uint8_t lit;                         /* turned in the last 400 ms */
} orr_knob_t;
typedef struct {
    uint32_t now;                        /* plat_ms() */
    uint8_t show_knobs;                  /* the knob row: a knob moved lately, or HOME 2 */
    uint8_t knob_page;                   /* 0 HOME, 1 HOME 2 (the page mark) */
    orr_knob_t knob[4];
    uint8_t part;                        /* the PART ARP chose (ORR_PART_*) */
    uint32_t part_ms, world_ms, align_ms;   /* ms since ARP chose it / ALGO turned the world / REC: ORR_NEVER none */
} orr_screen_in_t;

static const char *const OS_PART[ORR_NPART] = {"SUN", "PLANETS", "MOON", "COMET", "DRUMS"};
static inline const char *orr_screen_part_name(uint32_t part) { return OS_PART[part % ORR_NPART]; }

/* ------------------------------------------------------------------------------------------------- tables --- */
/* the bands: the canvas (240 x 144) as two halves of 72 rows, drawn in turn: one is drawn while the other's transfer
 * runs (the panel's SPI takes ~21 ms a full screen; lcd_blit waits for the transfer before it, so a half is free
 * again by the time it is drawn into). Bands: rows 0-71, 72-143, 144-215, 216-239 */
#if CV_MAX >= 2u * 240u * 72u
#define OS_HALF 72
#define OS_HALVES 2
#elif CV_MAX >= 2u * 240u * 60u          /* (v3-fw: the canvas is 240 x 120, app.h: two halves of 60 rows, 4 bands) */
#define OS_HALF 60
#define OS_HALVES 2
#else
#define OS_HALF 72
#define OS_HALVES 1                      /* (a smaller canvas: one half, the transfers waited for) */
#endif
#define OS_OX 120                        /* the sun on the screen */
#define OS_OY 130
#define OS_RMAX 104.0f                   /* the outermost orbit, px */
#define OS_CAM_D 420.0f                  /* the eye's distance (perspective) */
#define OS_NEB 64                        /* the nebula map: 64 x 64 cells of 4 px (4 KB), wrapping */
typedef struct { uint8_t r, g, b; } os_rgb_t;

static float os_sin_t[256];              /* sin of k/256 turns */
static uint8_t os_glut[256];             /* glow falloff by distance^2 (0 centre .. 255 the edge) */
static uint8_t os_sqrt_t[257];           /* sqrt(1 - i/256) x 255: a sphere's depth */
static uint8_t os_neb[OS_NEB * OS_NEB];
static int8_t os_hv[240], os_vg[240];    /* the sky's vignette across, and its gradient down */
#define OS_RAMP_PAD 12                   /* the ramp's 64 colours, padded so the sky's sums never index past it */
static uint16_t os_ramp[64 + 2 * OS_RAMP_PAD];   /* the sky's colours, swapped for the canvas */
static int32_t os_by, os_bh;             /* the band being drawn: its first screen row, its rows */
static uint16_t *os_fb;                  /* and its pixels (a half of the canvas) */
static const uint8_t OS_BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

#define OS_NSTAR 120
static uint8_t os_sx[OS_NSTAR], os_sy[OS_NSTAR], os_sp[OS_NSTAR];   /* x (of 256), y, phase/brightness */

static uint32_t os_hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static float os_sinf(float turns)        /* a table sine, linear between entries */
{
    float f = (turns - fm_floorf(turns)) * 256.0f;
    int32_t i = (int32_t)f;
    float a = os_sin_t[i & 255], b = os_sin_t[(i + 1) & 255];
    return a + (b - a) * (f - (float)i);
}
static float os_cosf(float turns) { return os_sinf(turns + 0.25f); }

/* the per-world look: the sky's ramp (ground, low, mid, high), the sun (its hot centre, its edge, its halo) and its
 * signature: each world's sun does something of its own */
enum { SUN_NEBULA, SUN_PULSAR, SUN_AURORA, SUN_ECLIPSE, SUN_TIDES, SUN_SOLSTICE, SUN_QUASAR, SUN_VOID };
typedef struct {
    os_rgb_t k[4];
    os_rgb_t core, edge, halo, accent;   /* accent: the signature's colour (beams, jets, curtains, ripples) */
    float size;                          /* the sun's size */
    const char *feel;
} os_world_t;
static const os_world_t OS_WORLD[8] = {
    {{{5, 8, 26}, {30, 20, 76}, {96, 62, 164}, {186, 160, 240}}, {255, 248, 226}, {255, 186, 92}, {255, 140, 70},
     {200, 150, 255}, 1.0f, "WEIGHTLESS AND SHIMMERING"},
    {{{7, 4, 20}, {44, 10, 52}, {130, 26, 96}, {250, 110, 160}}, {255, 236, 250}, {255, 96, 170}, {236, 60, 140},
     {255, 170, 230}, 0.85f, "BERLIN-SCHOOL DRIVE"},
    {{{3, 10, 24}, {8, 38, 58}, {24, 122, 112}, {150, 242, 204}}, {244, 255, 244}, {160, 240, 196}, {60, 200, 150},
     {90, 255, 170}, 0.95f, "BRIGHT, JOYFUL SHIMMER"},
    {{{8, 3, 12}, {40, 8, 28}, {112, 22, 40}, {236, 124, 92}}, {10, 6, 14}, {255, 236, 214}, {200, 50, 60},
     {236, 226, 255}, 1.1f, "CINEMATIC AND TENSE"},
    {{{3, 10, 30}, {8, 34, 72}, {26, 96, 154}, {134, 214, 246}}, {255, 250, 232}, {255, 204, 124}, {90, 170, 230},
     {120, 220, 255}, 1.0f, "A WARM GROOVE"},
    {{{12, 8, 22}, {56, 28, 40}, {152, 86, 58}, {255, 206, 138}}, {255, 250, 222}, {255, 170, 60}, {255, 130, 40},
     {255, 200, 110}, 1.35f, "SLOW GOLDEN CHORDS"},
    {{{3, 5, 24}, {14, 22, 84}, {36, 88, 208}, {166, 226, 255}}, {244, 250, 255}, {136, 194, 255}, {60, 110, 255},
     {170, 226, 255}, 0.8f, "FAST AND SPARKLING"},
    {{{1, 2, 8}, {8, 10, 24}, {28, 32, 62}, {92, 104, 150}}, {226, 234, 255}, {136, 154, 206}, {60, 70, 126},
     {150, 170, 230}, 0.65f, "SPARSE, DEEP SPACE"},
};
static const char *const OS_WORLD_NAME[8] = {"NEBULA", "PULSAR", "AURORA", "ECLIPSE", "TIDES", "SOLSTICE", "QUASAR",
                                             "VOID"};
/* the planets' hues (the view's colour index), the moon's, the comet's, the sun's */
static const os_rgb_t OS_HUE[8] = {{255, 124, 108}, {255, 192, 92}, {92, 222, 200}, {124, 172, 255},
                                   {204, 134, 255}, {255, 150, 196}, {160, 236, 120}, {120, 226, 255}};
static const os_rgb_t OS_GOLD = {255, 196, 100}, OS_WARM = {255, 150, 60}, OS_PALE = {255, 238, 200};
static const os_rgb_t OS_SKYB = {150, 205, 255}, OS_COMET = {170, 238, 255}, OS_MOON = {206, 218, 244};

static uint16_t os_565(os_rgb_t c) { return RGB(c.r, c.g, c.b); }
static os_rgb_t os_mix(os_rgb_t a, os_rgb_t b, float t)
{
    os_rgb_t o;
    t = fm_clampf(t, 0.0f, 1.0f);
    o.r = (uint8_t)((float)a.r + ((float)b.r - (float)a.r) * t);
    o.g = (uint8_t)((float)a.g + ((float)b.g - (float)a.g) * t);
    o.b = (uint8_t)((float)a.b + ((float)b.b - (float)a.b) * t);
    return o;
}

static os_rgb_t os_mixi(os_rgb_t a, os_rgb_t b, int32_t t)   /* integer: t of 256 (clamped) */
{
    os_rgb_t o;
    t = t < 0 ? 0 : t > 256 ? 256 : t;
    o.r = (uint8_t)(a.r + (((b.r - a.r) * t) >> 8));
    o.g = (uint8_t)(a.g + (((b.g - a.g) * t) >> 8));
    o.b = (uint8_t)(a.b + (((b.b - a.b) * t) >> 8));
    return o;
}

/* --------------------------------------------------------------------------------------------- init --- */
static uint8_t os_vnoise(int32_t x, int32_t y, int32_t period, uint32_t seed)   /* value noise, wrapping */
{
    int32_t cell = OS_NEB / period, x0 = x / cell, y0 = y / cell, fx = x % cell, fy = y % cell;
    uint32_t a = os_hash((uint32_t)((x0 % period) + (y0 % period) * 97) * 31u + seed) & 255u;
    uint32_t b = os_hash((uint32_t)(((x0 + 1) % period) + (y0 % period) * 97) * 31u + seed) & 255u;
    uint32_t c = os_hash((uint32_t)((x0 % period) + ((y0 + 1) % period) * 97) * 31u + seed) & 255u;
    uint32_t d = os_hash((uint32_t)(((x0 + 1) % period) + ((y0 + 1) % period) * 97) * 31u + seed) & 255u;
    float tx = (float)fx / (float)cell, ty = (float)fy / (float)cell;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    return (uint8_t)(((float)a * (1 - tx) + (float)b * tx) * (1 - ty) + ((float)c * (1 - tx) + (float)d * tx) * ty);
}

static void orr_screen_init(void)
{
    int32_t i, x, y;
    for (i = 0; i < 256; i++) {
        float q = (float)i / 255.0f, g = (1.0f - q);
        os_sin_t[i] = fm_sinf((float)i * (FM_TWO_PI / 256.0f));
        os_glut[i] = (uint8_t)(255.0f * g * g * g * (0.35f + 0.65f * g));   /* soft: a bright core, a long skirt */
    }
    for (i = 0; i <= 256; i++)
        os_sqrt_t[i] = (uint8_t)(255.0f * fm_sqrtf(1.0f - (float)i / 256.0f));
    for (y = 0; y < OS_NEB; y++)         /* the nebula: clouds (four octaves) and filaments, in a wavy band */
        for (x = 0; x < OS_NEB; x++) {
            float n = 0.50f * (float)os_vnoise(x, y, 4, 11u) + 0.27f * (float)os_vnoise(x, y, 8, 23u) +
                      0.15f * (float)os_vnoise(x, y, 16, 37u) + 0.08f * (float)os_vnoise(x, y, 32, 41u);
            float m = 0.6f * (float)os_vnoise(x, y, 8, 57u) + 0.4f * (float)os_vnoise(x, y, 16, 71u);
            float fil = 1.0f - fm_fabsf(m / 127.5f - 1.0f);   /* ridges: thin bright veins */
            float yc = 30.0f + 9.0f * os_sin_t[(x * 4) & 255] + 4.0f * os_sin_t[(x * 8 + 40) & 255];
            float dy = ((float)y - yc) / 13.0f, band = 1.0f / (1.0f + dy * dy * dy * dy);
            float v = fm_clampf((n / 255.0f - 0.28f) * 1.7f, 0.0f, 1.0f);
            v = v * v * (0.18f + 0.82f * band) + fil * fil * fil * fil * 0.30f * band * v * 2.0f;
            os_neb[y * OS_NEB + x] = (uint8_t)(fm_clampf((v + 0.05f * band) * 1.25f, 0.0f, 1.0f) * 240.0f);
        }
    for (i = 0; i < 240; i++) {
        float d = ((float)i - 120.0f) / 120.0f;
        os_hv[i] = (int8_t)(-26.0f * d * d * d * d);
        os_vg[i] = (int8_t)(-14.0f + 26.0f * ((float)i / 240.0f) * ((float)i / 240.0f));
    }
    for (i = 0; i < OS_NSTAR; i++) {
        uint32_t h = os_hash((uint32_t)i * 7919u + 3u);
        os_sx[i] = (uint8_t)h;
        os_sy[i] = (uint8_t)((h >> 8) % 240u);
        os_sp[i] = (uint8_t)(h >> 16);
    }
}

/* -------------------------------------------------------------------------------------------- pixels --- */
/* add colour c x a/256 to a pixel (screen x, y), clipped to the band; dithered, so faint glows don't band */
#ifdef ORR_SCREEN_STATS
static uint32_t os_stat_px;              /* the host's count: blended / added pixels a frame */
#define OS_STAT() (os_stat_px++)
#else
#define OS_STAT() ((void)0)
#endif
static inline void os_add(int32_t x, int32_t y, os_rgb_t c, uint32_t a)
{
    int32_t row = y - os_by;
    uint32_t px, d, r, g, b;
    uint16_t *p;
    if ((uint32_t)x >= 240u || (uint32_t)row >= (uint32_t)os_bh || !a)
        return;
    OS_STAT();
    p = &os_fb[(uint32_t)row * 240u + (uint32_t)x];
    d = (uint32_t)OS_BAYER[(x & 3) | ((y & 3) << 2)] << 7;
    px = swap16(*p);
    r = (px >> 11) + ((c.r * a + d) >> 11);
    g = ((px >> 5) & 63u) + ((c.g * a + (d >> 1)) >> 10);
    b = (px & 31u) + ((c.b * a + d) >> 11);
    *p = swap16((r > 31u ? 31u : r) << 11 | (g > 63u ? 63u : g) << 5 | (b > 31u ? 31u : b));
}

static inline void os_blend(int32_t x, int32_t y, uint16_t c, uint32_t a)   /* over, a of 256 */
{
    int32_t row = y - os_by;
    uint16_t *p;
    if ((uint32_t)x >= 240u || (uint32_t)row >= (uint32_t)os_bh || !a)
        return;
    OS_STAT();
    p = &os_fb[(uint32_t)row * 240u + (uint32_t)x];
    *p = swap16(a >= 256u ? c : mix565(swap16(*p), c, a));
}

/* a soft round glow: radius R px, intensity a (256 = full at the centre; more saturates) */
static void os_glow(float cx, float cy, float R, os_rgb_t c, uint32_t a)
{
    int32_t x0, x1, y0, y1, x, y, cxq, cyq;
    uint32_t r2, inv;
    if (R < 1.0f || !a)
        return;
    y0 = (int32_t)(cy - R);
    y1 = (int32_t)(cy + R) + 1;
    if (y1 < os_by || y0 >= os_by + os_bh)
        return;
    if (y0 < os_by)
        y0 = os_by;
    if (y1 > os_by + os_bh)
        y1 = os_by + os_bh;
    x0 = (int32_t)(cx - R);
    x1 = (int32_t)(cx + R) + 1;
    if (x0 < 0)
        x0 = 0;
    if (x1 > 240)
        x1 = 240;
    cxq = (int32_t)(cx * 4.0f);          /* quarter pixels */
    cyq = (int32_t)(cy * 4.0f);
    r2 = (uint32_t)(R * R * 16.0f);
    inv = (255u << 20) / r2;
    for (y = y0; y < y1; y++) {
        int32_t dy = y * 4 - cyq;
        uint32_t dy2 = (uint32_t)(dy * dy);
        if (dy2 >= r2)
            continue;
        for (x = x0; x < x1; x++) {
            int32_t dx = x * 4 - cxq;
            uint32_t d2 = dy2 + (uint32_t)(dx * dx);
            if (d2 < r2)
                os_add(x, y, c, (os_glut[(d2 * inv) >> 20] * a) >> 8);
        }
    }
}

/* an anti-aliased additive line (Wu), its intensity a0 at the start to a1 at the end (of 256) */
static void os_line(float x0, float y0, float x1, float y1, os_rgb_t c, int32_t a0, int32_t a1)
{
    float dx = x1 - x0, dy = y1 - y0;
    int32_t i0, i1, i, n, q, gq, aq, as;
    if (fm_maxf(y0, y1) < (float)(os_by - 2) || fm_minf(y0, y1) > (float)(os_by + os_bh + 1))
        return;
    if (fm_fabsf(dx) >= fm_fabsf(dy)) {
        if (dx < 0.0f) {
            float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t;
            i = a0; a0 = a1; a1 = i;
            dx = -dx; dy = -dy;
        }
        if (fm_maxf(x0, x1) < -1.0f || fm_minf(x0, x1) > 241.0f)
            return;
        i0 = (int32_t)(x0 + 0.5f);
        i1 = (int32_t)(x1 + 0.5f);
        n = i1 - i0;
        gq = dx > 0.0f ? (int32_t)(dy / dx * 256.0f) : 0;
        q = (int32_t)((y0 + (dx > 0.0f ? dy / dx : 0.0f) * ((float)i0 - x0)) * 256.0f);
        aq = a0 << 8;
        as = n ? ((a1 - a0) << 8) / n : 0;
        if (i0 < 0) {
            q += gq * -i0; aq += as * -i0; i0 = 0;
        }
        if (i1 > 239)
            i1 = 239;
        for (i = i0; i <= i1; i++, q += gq, aq += as) {
            int32_t yi = q >> 8, f = q & 255, a = aq >> 8;
            if (a <= 0)
                continue;
            os_add(i, yi, c, (uint32_t)(a * (256 - f)) >> 8);
            os_add(i, yi + 1, c, (uint32_t)(a * f) >> 8);
        }
    } else {
        int32_t lo, hi;
        if (dy < 0.0f) {
            float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t;
            i = a0; a0 = a1; a1 = i;
            dx = -dx; dy = -dy;
        }
        i0 = (int32_t)(y0 + 0.5f);
        i1 = (int32_t)(y1 + 0.5f);
        n = i1 - i0;
        gq = (int32_t)(dx / dy * 256.0f);
        q = (int32_t)((x0 + dx / dy * ((float)i0 - y0)) * 256.0f);
        aq = a0 << 8;
        as = n ? ((a1 - a0) << 8) / n : 0;
        lo = os_by - 1;
        hi = os_by + os_bh;
        if (i0 < lo) {
            q += gq * (lo - i0); aq += as * (lo - i0); i0 = lo;
        }
        if (i1 > hi)
            i1 = hi;
        for (i = i0; i <= i1; i++, q += gq, aq += as) {
            int32_t xi = q >> 8, f = q & 255, a = aq >> 8;
            if (a <= 0)
                continue;
            os_add(xi, i, c, (uint32_t)(a * (256 - f)) >> 8);
            os_add(xi + 1, i, c, (uint32_t)(a * f) >> 8);
        }
    }
}

/* darken the band's rows y0..y1-1 to k/256 (the knob row's glass, the title card) */
static void os_darken(int32_t y0, int32_t y1, uint32_t k)
{
    int32_t y, x;
    if (y0 < os_by)
        y0 = os_by;
    if (y1 > os_by + os_bh)
        y1 = os_by + os_bh;
    for (y = y0; y < y1; y++) {
        uint16_t *p = &os_fb[(uint32_t)(y - os_by) * 240u];
        for (x = 0; x < 240; x++) {
            uint32_t c = swap16(p[x]);
            uint32_t r = ((c >> 11) * k) >> 8, g = (((c >> 5) & 63u) * k) >> 8, b = ((c & 31u) * k) >> 8;
            p[x] = swap16(r << 11 | g << 5 | b);
        }
    }
}

static void os_glass(int32_t y0, uint32_t k)   /* rows y0.. to the bottom dimmed to k/256, its top edge soft */
{
    int32_t i;
    for (i = 0; i < 12; i++)
        os_darken(y0 + i, y0 + i + 1, 256u - (256u - k) * (uint32_t)(i + 1) / 13u);
    os_darken(y0 + 12, 240, k);
}

/* text with letter spacing sp, returns the end x; and its width */
static int32_t os_text_sp(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c, int32_t sp)
{
    char one[2] = {0, 0};
    for (; *s; s++) {
        one[0] = *s;
        x = cv_text(x, y, f, one, c) + sp;
    }
    return x - sp;
}
static int32_t os_text_sp_w(const felucca_font_t *f, const char *s, int32_t sp)
{
    int32_t n = 0, w = text_w(f, s);
    for (; *s; s++)
        n++;
    return n ? w + (n - 1) * sp : 0;
}

/* --------------------------------------------------------------------------------------- the scene --- */
#define OS_ORB_N 72                      /* points round an orbit */
#define OS_TRAIL_N 14
typedef struct {
    float x, y, z, s;                    /* screen x, y; depth (camera z, + far); perspective scale */
} os_pt_t;
typedef struct {
    uint8_t on;
    float a, e, tilt, node;              /* semi-major axis px, eccentricity, inclination, its node */
    os_pt_t orb[OS_ORB_N + 1];
    os_pt_t at, trail[OS_TRAIL_N + 1];
    float size, glow, pres;              /* pres: 0..1 joining / leaving the music */
    os_rgb_t hue;
    uint8_t nbeads, ring;
    os_pt_t bead[ORR_MAX_BEADS];
    float bead_glow[ORR_MAX_BEADS];
} os_planet_t;
enum { OB_PLANET, OB_MOON, OB_COMET };
typedef struct {
    uint8_t kind, i;
    float z;
} os_obj_t;

static struct {
    float elev, sin_e, cos_e;            /* the camera's elevation over the orbital plane */
    os_planet_t p[ORR_MAX_PLANETS];
    os_pt_t moon, comet, tail[ORR_TAIL_N];
    uint8_t moon_on, comet_on, ntail;
    float moon_r;
    os_obj_t obj[ORR_MAX_PLANETS + 2];
    uint32_t nobj;
    float t;                             /* seconds */
    float flare, tension, glow, corona, beat_phase;
    float sky[4][3];                     /* the sky's ramp keys now (crossfading to the world's) */
    uint8_t world, world_shown;
    char chord[16];
    uint32_t chord_at;                   /* when the chord changed (ms) */
    const char *section;
    uint32_t section_at;                 /* when the section changed */
    uint32_t frame, now;
} orsc;

/* the orbital plane (x right, z away, h up) to the screen */
static os_pt_t os_proj(float x, float z, float h)
{
    os_pt_t p;
    float yc = h * orsc.cos_e + z * orsc.sin_e, zc = z * orsc.cos_e - h * orsc.sin_e, s = OS_CAM_D / (OS_CAM_D + zc);
    p.x = (float)OS_OX + x * s;
    p.y = (float)OS_OY - yc * s;
    p.z = zc;
    p.s = s;
    return p;
}

/* a point on planet k's orbit at angle th (turns): the sun at a focus */
static os_pt_t os_orbit_pt(const os_planet_t *pl, float th)
{
    float c = os_cosf(th), s = os_sinf(th), r = pl->a * (1.0f - pl->e * pl->e) / (1.0f + pl->e * c);
    return os_proj(r * c, r * s, r * os_sinf(th - pl->node) * pl->tilt);   /* inclined: lifted off the node line */
}

/* the view -> the scene: everything projected once a frame (floats here: about 450 points) */
static void os_build(const orr_view_t *v, uint32_t now)
{
    uint32_t k, j, n = 0;
    float bigr = 0.0f;
    int32_t big = -1;
    orsc.t = (float)now * 0.001f;
    orsc.elev = 0.47f + 0.025f * os_sinf(orsc.t * 0.013f);   /* the camera breathes, very slowly */
    orsc.sin_e = os_sinf(orsc.elev / FM_TWO_PI);
    orsc.cos_e = os_cosf(orsc.elev / FM_TWO_PI);
    orsc.flare = fm_clampf(v->flare, 0.0f, 1.0f);
    orsc.tension = fm_clampf(v->tension, 0.0f, 1.0f);
    orsc.glow = fm_clampf(v->sun_glow, 0.0f, 1.0f);
    orsc.corona = fm_clampf(v->sun_corona, 0.0f, 1.0f);
    orsc.beat_phase = v->beat_phase - fm_floorf(v->beat_phase);
    for (k = 0; k < ORR_MAX_PLANETS; k++) {
        const orr_planet_view_t *pv = &v->planet[k];
        os_planet_t *pl = &orsc.p[k];
        float ph = pv->phase / FM_TWO_PI;
        pl->pres = pv->presence > 0.0f ? fm_clampf(pv->presence, 0.0f, 1.0f) : pv->active ? 1.0f : 0.0f;
        pl->on = pl->pres > 0.02f;
        if (!pl->on)
            continue;
        pl->a = 26.0f + fm_clampf(pv->radius, 0.0f, 1.0f) * (OS_RMAX - 26.0f);
        pl->e = fm_clampf(pv->ecc, 0.0f, 0.6f);
        pl->tilt = pv->tilt;
        pl->node = 0.13f * (float)k;
        for (j = 0; j <= OS_ORB_N; j++)
            pl->orb[j] = os_orbit_pt(pl, (float)j / (float)OS_ORB_N);
        pl->at = os_orbit_pt(pl, ph);
        for (j = 0; j <= OS_TRAIL_N; j++)      /* the trail: the last 0.12 turns, behind it */
            pl->trail[j] = os_orbit_pt(pl, ph - 0.12f * (float)(OS_TRAIL_N - j) / (float)OS_TRAIL_N);
        pl->size = 3.0f + 4.6f * fm_clampf(pv->size, 0.0f, 1.0f);
        pl->glow = fm_clampf(pv->glow, 0.0f, 1.0f);
        pl->hue = OS_HUE[pv->colour & 7u];
        pl->nbeads = pv->nbeads > ORR_MAX_BEADS ? ORR_MAX_BEADS : pv->nbeads;
        for (j = 0; j < pl->nbeads; j++) {
            pl->bead[j] = os_orbit_pt(pl, pv->bead[j] / FM_TWO_PI);
            pl->bead_glow[j] = fm_clampf(pv->bead_glow[j], 0.0f, 1.0f);
        }
        pl->ring = 0;
        if (pl->size > bigr) {
            bigr = pl->size;
            big = (int32_t)k;
        }
        orsc.obj[n].kind = OB_PLANET;
        orsc.obj[n].i = (uint8_t)k;
        orsc.obj[n++].z = pl->at.z;
    }
    if (big >= 0 && bigr > 5.0f)
        orsc.p[big].ring = 1;
    orsc.moon_on = v->moon_radius > 0.0f;
    if (orsc.moon_on) {
        float mr = 12.0f + v->moon_radius * 16.0f, ph = v->moon_phase / FM_TWO_PI;
        orsc.moon_r = mr;
        orsc.moon = os_proj(mr * os_cosf(ph), mr * os_sinf(ph), 0.0f);
        orsc.obj[n].kind = OB_MOON;
        orsc.obj[n].i = 0;
        orsc.obj[n++].z = orsc.moon.z;
    }
    orsc.comet_on = v->comet_active;
    if (orsc.comet_on) {
        orsc.comet = os_proj(v->comet_x * OS_RMAX, v->comet_y * OS_RMAX, 6.0f);
        orsc.ntail = v->tail_n > ORR_TAIL_N ? ORR_TAIL_N : v->tail_n;
        for (j = 0; j < orsc.ntail; j++)
            orsc.tail[j] = os_proj(v->tail_x[j] * OS_RMAX, v->tail_y[j] * OS_RMAX, 6.0f);
        orsc.obj[n].kind = OB_COMET;
        orsc.obj[n].i = 0;
        orsc.obj[n++].z = orsc.comet.z;
    }
    orsc.nobj = n;
    for (k = 1; k < n; k++)                  /* far first */
        for (j = k; j > 0 && orsc.obj[j].z > orsc.obj[j - 1].z; j--) {
            os_obj_t t = orsc.obj[j];
            orsc.obj[j] = orsc.obj[j - 1];
            orsc.obj[j - 1] = t;
        }
}

/* ------------------------------------------------------------------------------------------- the sky --- */
static void os_sky_ramp(void)            /* 64 colours: ground .. low .. mid .. high, washed toward gold by a flare */
{
    static const uint8_t AT[4] = {0, 22, 44, 63};
    uint32_t i, k;
    float wash = orsc.flare * orsc.flare * 0.42f;
    os_rgb_t tint = os_mix(OS_WORLD[orsc.world].edge, OS_PALE, 0.55f);
    for (i = 0; i < 64u; i++) {
        os_rgb_t c;
        for (k = 0; k < 2u && i > AT[k + 1]; k++) {
        }
        if (i > AT[2])
            k = 2;
        {
            float t = (float)(i - AT[k]) / (float)(AT[k + 1] - AT[k]);
            c.r = (uint8_t)(orsc.sky[k][0] + (orsc.sky[k + 1][0] - orsc.sky[k][0]) * t);
            c.g = (uint8_t)(orsc.sky[k][1] + (orsc.sky[k + 1][1] - orsc.sky[k][1]) * t);
            c.b = (uint8_t)(orsc.sky[k][2] + (orsc.sky[k + 1][2] - orsc.sky[k][2]) * t);
        }
        c = os_mix(c, tint, wash * (0.30f + 0.70f * (float)i / 63.0f));
        os_ramp[i + OS_RAMP_PAD] = swap16(os_565(c));
    }
    for (i = 0; i < OS_RAMP_PAD; i++) {
        os_ramp[i] = os_ramp[OS_RAMP_PAD];
        os_ramp[64 + OS_RAMP_PAD + i] = os_ramp[63 + OS_RAMP_PAD];
    }
}

static void os_sky(void)                 /* the band's every pixel: the nebula over the ground (integer only) */
{
    int32_t y, x, cx, ox = (int32_t)(orsc.t * 0.10f) & 255;   /* drifting left, 1 px in 10 s */
    int32_t row[OS_NEB + 1], dr[OS_NEB];
    for (y = os_by; y < os_by + os_bh; y++) {
        int32_t cy = y >> 2, ty = (y & 3) << 6, vg = os_vg[y] + 4 * OS_RAMP_PAD;
        const uint8_t *m0 = &os_neb[(cy & (OS_NEB - 1)) * OS_NEB], *m1 = &os_neb[((cy + 1) & (OS_NEB - 1)) * OS_NEB];
        const uint8_t *by = &OS_BAYER[(y & 3) << 2];
        uint16_t *p = &os_fb[(uint32_t)(y - os_by) * 240u];
        for (cx = 0; cx < OS_NEB; cx++)
            row[cx] = (m0[cx] * (256 - ty) + m1[cx] * ty) >> 8;
        row[OS_NEB] = row[0];
        for (cx = 0; cx < OS_NEB; cx++)
            dr[cx] = row[cx + 1] - row[cx];
#ifdef ORR_SCREEN_PLAIN_SKY              /* (a cheaper sky, if ever needed: the gradient alone, no nebula) */
        (void)dr;
        (void)ox;
        for (x = 0; x < 240; x++)
            p[x] = os_ramp[(24 + os_hv[x] + vg + (by[x & 3] >> 2)) >> 2];
#else
        for (x = 0; x < 240; x++) {      /* (the ramp padded both ends: no clamp) */
            int32_t X = x + ox, c = (X >> 2) & (OS_NEB - 1);
            p[x] = os_ramp[(row[c] + ((dr[c] * (X & 3)) >> 2) + os_hv[x] + vg + (by[x & 3] >> 2)) >> 2];
        }
#endif
    }
}

static void os_stars(void)               /* three layers drifting at three speeds; a few twinkle */
{
    uint32_t i;
    for (i = 0; i < OS_NSTAR; i++) {
        uint32_t layer = i < 70u ? 0u : i < 106u ? 1u : 2u, ph = os_sp[i];
        static const float SPEED[3] = {0.12f, 0.33f, 0.8f};   /* px a second */
        static const uint16_t BRIGHT[3] = {70, 130, 230};
        float fx = (float)os_sx[i] - orsc.t * SPEED[layer], x;
        int32_t ix, y = os_sy[i];
        uint32_t a, f;
        os_rgb_t c = (ph & 7u) == 0u ? OS_PALE : (ph & 7u) == 1u ? (os_rgb_t){255, 200, 170} : (os_rgb_t){200, 220, 255};
        if (y < os_by - 2 || y > os_by + os_bh + 1)
            continue;
        fx -= 256.0f * fm_floorf(fx / 256.0f);
        x = fx;
        ix = (int32_t)x;
        f = (uint32_t)((x - (float)ix) * 256.0f);
        a = BRIGHT[layer] * (uint32_t)(64u + (ph >> 2)) >> 7;
        {                                    /* the twinkle: a slow swell for most, a sharp glint for a few */
            float tw = os_sinf(orsc.t * (0.15f + (float)(ph & 15u) * 0.03f) + (float)ph / 256.0f);
            a = (uint32_t)((float)a * (0.65f + 0.35f * tw));
            if ((ph & 31u) == 7u && tw > 0.93f)
                a += (uint32_t)((tw - 0.93f) * 6000.0f);
        }
        a = a + (uint32_t)((float)a * orsc.flare * 1.2f);
        os_add(ix, y, c, a * (256u - f) >> 8);
        os_add(ix + 1, y, c, a * f >> 8);
        if (layer == 2u && (ph & 3u) == 0u) {   /* the nearest few: a small soft cross */
            os_add(ix, y - 1, c, a >> 3);
            os_add(ix, y + 1, c, a >> 3);
            os_add(ix - 1, y, c, a >> 3);
            os_add(ix + 2, y, c, a >> 3);
        }
    }
}

/* -------------------------------------------------------------------------------------- the bodies --- */
/* a lit sphere: radius R px at p, light from the sun (lx, ly, lz: screen x right, y down, z to the eye) */
static void os_sphere(float cx, float cy, float R, os_rgb_t hue, float lx, float ly, float lz, float glow,
                      uint32_t alpha)
{
    int32_t x0, x1, y0, y1, x, y, ilx, ily, ilz;
    int32_t cxq = (int32_t)(cx * 256.0f), cyq = (int32_t)(cy * 256.0f), inv = (int32_t)(65536.0f / R);
    uint32_t rq = (uint32_t)(R * 256.0f);
    float ll = fm_sqrtf(lx * lx + ly * ly + lz * lz);
    os_rgb_t day = os_mix(hue, OS_PALE, 0.12f + 0.5f * glow), dark = os_mix((os_rgb_t){6, 8, 24}, hue, 0.30f + 0.3f * glow);
    os_rgb_t rim_lit = os_mix(hue, OS_PALE, 0.3f);
    if (ll < 1e-3f)
        ll = 1.0f;
    ilx = (int32_t)(lx / ll * 256.0f);
    ily = (int32_t)(ly / ll * 256.0f);
    ilz = (int32_t)(lz / ll * 256.0f);
    y0 = (int32_t)(cy - R - 1.0f);
    y1 = (int32_t)(cy + R + 2.0f);
    if (y1 < os_by || y0 >= os_by + os_bh)
        return;
    x0 = (int32_t)(cx - R - 1.0f);
    x1 = (int32_t)(cx + R + 2.0f);
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            int32_t nx = (((x << 8) - cxq) * inv) >> 16, ny = (((y << 8) - cyq) * inv) >> 16;   /* Q8, -256..256 */
            int32_t rr = nx * nx + ny * ny, nz, dot, cov, sh;
            os_rgb_t c;
            if (rr >= 65536 + 2 * 256 * 256 / (int32_t)(R + 1.0f))
                continue;
            cov = rr < 65536 ? (int32_t)((((uint32_t)(65536 - rr) >> 8) * rq) >> 9) + 128 : 128 - (int32_t)((((uint32_t)(rr - 65536) >> 8) * rq) >> 9);
            if (cov <= 0)
                continue;
            if (cov > 256)
                cov = 256;
            nz = os_sqrt_t[rr >= 65536 ? 256 : rr >> 8];
            dot = (nx * ilx + ny * ily + nz * ilz) >> 8;   /* -256..256 */
            sh = (dot + 70) * 256 / 326;                  /* wrapped: a soft terminator */
            if (sh < 0)
                sh = 0;
            c = os_mixi(dark, day, sh);
            if (dot > 200)                               /* a highlight where the sun hits square on */
                c = os_mixi(c, OS_PALE, (dot - 200) * 3);
            if (rr > 42000)                              /* the atmosphere's rim, brighter on the lit side */
                c = os_mixi(c, dot > 0 ? rim_lit : hue, (rr - 42000) >> (dot > -80 ? 7 : 8));
            os_blend(x, y, os_565(c), (uint32_t)cov * alpha >> 8);
        }
}

static void os_planet_halo(const os_planet_t *pl)
{
    float s = pl->at.s, R = pl->size * s;
    os_glow(pl->at.x, pl->at.y, R * 3.2f + 10.0f * pl->glow, pl->hue, (uint32_t)((70.0f + 150.0f * pl->glow) * pl->pres));
}

static void os_ring_half(const os_planet_t *pl, int front)   /* the big planet's ring: an ellipse round it */
{
    float R = pl->size * pl->at.s, rx = R * 2.1f, ry = rx * orsc.sin_e * 0.9f;
    uint32_t k;
    os_rgb_t c = os_mix(pl->hue, OS_PALE, 0.4f);
    for (k = 0; k < 24u; k++) {
        float a0 = (float)k / 48.0f + (front ? 0.0f : 0.5f), a1 = a0 + 1.0f / 48.0f;
        os_line(pl->at.x + rx * os_cosf(a0), pl->at.y + ry * os_sinf(a0), pl->at.x + rx * os_cosf(a1),
                pl->at.y + ry * os_sinf(a1), c, front ? 190 : 90, front ? 190 : 90);
        os_line(pl->at.x + rx * 1.25f * os_cosf(a0), pl->at.y + ry * 1.25f * os_sinf(a0),
                pl->at.x + rx * 1.25f * os_cosf(a1), pl->at.y + ry * 1.25f * os_sinf(a1), c, front ? 90 : 45,
                front ? 90 : 45);
    }
}

static void os_planet(const os_planet_t *pl)
{
    float R = pl->size * pl->at.s * (0.5f + 0.5f * pl->pres);
    float lx = -(pl->at.x - (float)OS_OX), ly = -(pl->at.y - (float)OS_OY), lz = pl->at.z;
    lx = -(pl->at.x - (float)OS_OX);
    ly = (pl->at.y - (float)OS_OY) * -1.0f;
    lz = pl->at.z;                       /* behind the sun: lit face toward us (full); in front: its night side */
    if (pl->ring)
        os_ring_half(pl, 0);
    os_sphere(pl->at.x, pl->at.y, R, pl->hue, lx, ly, lz, pl->glow, (uint32_t)(pl->pres * 256.0f));
    if (pl->ring)
        os_ring_half(pl, 1);
    if (pl->glow > 0.5f)                 /* struck: a glint */
        os_glow(pl->at.x, pl->at.y, R * 1.2f, OS_PALE, (uint32_t)((pl->glow - 0.5f) * 300.0f));
}

static void os_trail(const os_planet_t *pl)
{
    uint32_t j;
    for (j = 0; j < OS_TRAIL_N; j++) {
        int32_t a0 = (int32_t)((float)(j * 150u / OS_TRAIL_N) * pl->pres), a1 = (int32_t)((float)((j + 1u) * 150u / OS_TRAIL_N) * pl->pres);
        const os_pt_t *p = &pl->trail[j], *q = &pl->trail[j + 1];
        os_line(p->x, p->y, q->x, q->y, pl->hue, a0, a1);
        os_line(p->x, p->y + 0.7f, q->x, q->y + 0.7f, pl->hue, a0 / 2, a1 / 2);
    }
}

static void os_orbit(const os_planet_t *pl, int front)   /* the near (front) or the far half */
{
    uint32_t j;
    os_rgb_t c = os_mix(os_mix(OS_SKYB, OS_WORLD[orsc.world].k[3], 0.5f), pl->hue, 0.35f);
    float boost = 1.0f + orsc.flare * 1.5f + orsc.tension * orsc.tension * 0.6f;
    for (j = 0; j < OS_ORB_N; j++) {
        const os_pt_t *p = &pl->orb[j], *q = &pl->orb[j + 1];
        float z = (p->z + q->z) * 0.5f, depth;
        int32_t a;
        if ((z < 0.0f) != (front != 0))
            continue;
        depth = fm_clampf(0.5f - z / (2.0f * OS_RMAX), 0.0f, 1.0f);   /* 0 far .. 1 near */
        a = (int32_t)((26.0f + 74.0f * depth * depth) * boost * (0.25f + 0.75f * pl->pres));
        os_line(p->x, p->y, q->x, q->y, c, a, a);
    }
}

static void os_beads(const os_planet_t *pl, int front)
{
    uint32_t j;
    for (j = 0; j < pl->nbeads; j++) {
        const os_pt_t *b = &pl->bead[j];
        float g = pl->bead_glow[j];
        int32_t x = (int32_t)(b->x + 0.5f), y = (int32_t)(b->y + 0.5f);
        uint32_t a = (uint32_t)((front ? 150.0f : 80.0f) * pl->pres);
        if ((b->z < 0.0f) != (front != 0))
            continue;
        os_add(x, y, pl->hue, a);           /* a small diamond */
        os_add(x - 1, y, pl->hue, a / 3);
        os_add(x + 1, y, pl->hue, a / 3);
        os_add(x, y - 1, pl->hue, a / 3);
        os_add(x, y + 1, pl->hue, a / 3);
        if (g > 0.02f) {                   /* struck: a flash and a four-point sparkle */
            float L = 3.0f + 9.0f * g;
            os_rgb_t c = os_mix(pl->hue, OS_PALE, g);
            os_glow(b->x, b->y, 3.0f + 7.0f * g, c, (uint32_t)(260.0f * g));
            os_line(b->x - L, b->y, b->x, b->y, c, 0, (int32_t)(220.0f * g));
            os_line(b->x, b->y, b->x + L, b->y, c, (int32_t)(220.0f * g), 0);
            os_line(b->x, b->y - L * 0.7f, b->x, b->y, c, 0, (int32_t)(220.0f * g));
            os_line(b->x, b->y, b->x, b->y + L * 0.7f, c, (int32_t)(220.0f * g), 0);
        }
    }
}

static void os_moon_orbit(int front)     /* the moon's own small orbit: faint */
{
    uint32_t k;
    os_pt_t p0 = os_proj(orsc.moon_r, 0.0f, 0.0f), p1;
    for (k = 1; k <= 32u; k++) {
        float th = (float)k / 32.0f;
        p1 = os_proj(orsc.moon_r * os_cosf(th), orsc.moon_r * os_sinf(th), 0.0f);
        if (((p0.z + p1.z) < 0.0f) == (front != 0) && (k & 1u))
            os_line(p0.x, p0.y, p1.x, p1.y, OS_MOON, front ? 60 : 30, front ? 60 : 30);
        p0 = p1;
    }
}

static void os_moon(void)
{
    float R = 2.6f * orsc.moon.s;
    os_glow(orsc.moon.x, orsc.moon.y, R * 3.0f, OS_MOON, 60u);
    os_sphere(orsc.moon.x, orsc.moon.y, R, OS_MOON, -(orsc.moon.x - (float)OS_OX), (orsc.moon.y - (float)OS_OY) * -1.0f,
              orsc.moon.z, 0.6f, 256u);         /* (a pale moon: its night side still catches some light) */
}

static void os_comet(void)
{
    uint32_t j;
    float px = orsc.comet.x, py = orsc.comet.y;
    float ax = orsc.comet.x - (float)OS_OX, ay = orsc.comet.y - (float)OS_OY, al = fm_sqrtf(ax * ax + ay * ay);
    if (al > 1.0f) {                     /* the ion tail: straight away from the sun, faint blue */
        float ux = ax / al, uy = ay / al;
        os_line(px, py, px + ux * 46.0f, py + uy * 46.0f, (os_rgb_t){120, 170, 255}, 120, 0);
        os_line(px + 0.6f, py + 0.6f, px + ux * 30.0f, py + uy * 30.0f, (os_rgb_t){120, 170, 255}, 70, 0);
    }
    for (j = 0; j < orsc.ntail; j++) {     /* the dust tail: through its path, widening, fading */
        const os_pt_t *q = &orsc.tail[j];
        float k = 1.0f - (float)j / (float)(orsc.ntail ? orsc.ntail : 1);
        int32_t a0 = (int32_t)(210.0f * (k + 1.0f / (float)orsc.ntail)), a1 = (int32_t)(210.0f * k);
        os_rgb_t c = os_mix(OS_PALE, OS_COMET, 1.0f - k);
        os_line(px, py, q->x, q->y, c, a0, a1);
        os_glow(q->x, q->y, 2.5f + 6.0f * (1.0f - k), os_mix(OS_COMET, (os_rgb_t){150, 140, 255}, 1.0f - k),
                (uint32_t)(110.0f * k * k + 12.0f));
        px = q->x;
        py = q->y;
    }
    os_glow(orsc.comet.x, orsc.comet.y, 9.0f, OS_COMET, 210u);
    os_glow(orsc.comet.x, orsc.comet.y, 3.0f, OS_PALE, 400u);
}

static void os_body(const os_obj_t *o)
{
    if (o->kind == OB_PLANET) {
        os_planet_halo(&orsc.p[o->i]);
        os_trail(&orsc.p[o->i]);
        os_planet(&orsc.p[o->i]);
    } else if (o->kind == OB_MOON) {
        os_moon();
    } else {
        os_comet();
    }
}

static void os_plane_ring(float r, os_rgb_t c, float a, int front)   /* a circle in the orbital plane round the sun */
{
    uint32_t k, n = r > 60.0f ? 64u : 40u;
    os_pt_t p0, p1;
    if (a < 3.0f)
        return;
    p0 = os_proj(r, 0.0f, 0.0f);
    for (k = 1; k <= n; k++) {
        float th = (float)k / (float)n;
        p1 = os_proj(r * os_cosf(th), r * os_sinf(th), 0.0f);
        if (((p0.z + p1.z) < 0.0f) == (front != 0))
            os_line(p0.x, p0.y, p1.x, p1.y, c, (int32_t)a, (int32_t)a);
        p0 = p1;
    }
}

static void os_chord_ring(int front)     /* a new chord: a golden ring rolls out from the sun across the orbits */
{
    int32_t age = (int32_t)(orsc.now - orsc.chord_at);
    float p;
    if (age < 0 || age >= 1800)
        return;
    p = (float)age / 1800.0f;
    p = 1.0f - (1.0f - p) * (1.0f - p) * 0.6f - (1.0f - p) * 0.4f;   /* fast out, easing */
    os_plane_ring(14.0f + 125.0f * p, OS_GOLD, 300.0f * (1.0f - p) * (1.0f - p), front);
    os_plane_ring(15.5f + 125.0f * p, OS_GOLD, 140.0f * (1.0f - p) * (1.0f - p), front);
    os_plane_ring(11.0f + 122.0f * p, OS_PALE, 120.0f * (1.0f - p) * (1.0f - p), front);
}

static void os_meteor(void)              /* now and then a shooting star, high in the sky */
{
    uint32_t slot = orsc.now / 7000u, h = os_hash(slot * 2654435761u + 99u), age = orsc.now % 7000u;
    float x0, y0, dx, dy, p, hx, hy;
    if ((h & 3u) == 0u || age > 650u)    /* three slots in four; 0.65 s each */
        return;
    p = (float)age / 650.0f;
    x0 = 20.0f + (float)(h >> 8 & 127u) * 1.4f;
    y0 = 30.0f + (float)(h >> 16 & 63u);
    dx = (h & 4u) ? 1.0f : -1.0f;
    dy = 0.45f;
    hx = x0 + dx * 120.0f * p;
    hy = y0 + dy * 120.0f * p;
    os_line(hx - dx * 26.0f, hy - dy * 26.0f, hx, hy, OS_PALE, 0, (int32_t)(220.0f * (1.0f - p * p)));
    os_glow(hx, hy, 2.5f, OS_PALE, (uint32_t)(260.0f * (1.0f - p)));
}

/* the beat's ring: out from the sun in the orbital plane, fading over the beat */
static void os_beat_ring(int front, float boost)
{
    float ph = orsc.beat_phase, r = 13.0f + 62.0f * ph, a = (1.0f - ph) * (1.0f - ph) * (90.0f + 120.0f * orsc.glow);
    uint32_t k;
    os_pt_t p0, p1;
    a *= boost;
    if (a < 4.0f)
        return;
    p0 = os_proj(r, 0.0f, 0.0f);
    for (k = 1; k <= 48u; k++) {
        float th = (float)k / 48.0f;
        p1 = os_proj(r * os_cosf(th), r * os_sinf(th), 0.0f);
        if (((p0.z + p1.z) < 0.0f) == (front != 0))
            os_line(p0.x, p0.y, p1.x, p1.y, OS_GOLD, (int32_t)a, (int32_t)a);
        p0 = p1;
    }
}

static void os_disc(float cx, float cy, float R, os_rgb_t core, os_rgb_t edge)   /* a soft hot disc */
{
    int32_t x, y, r2 = (int32_t)(R * R * 16.0f), cxq = (int32_t)(cx * 4.0f), cyq = (int32_t)(cy * 4.0f);
    int32_t edge_w = (int32_t)(R * 8.0f) + 8;        /* the soft rim, in quarter-pixel units squared / 4R */
    for (y = (int32_t)(cy - R - 1.0f); y <= (int32_t)(cy + R + 1.0f); y++)
        for (x = (int32_t)(cx - R - 1.0f); x <= (int32_t)(cx + R + 1.0f); x++) {
            int32_t dx = x * 4 - cxq, dy = y * 4 - cyq, d2 = dx * dx + dy * dy, cov;
            if (d2 >= r2 + edge_w * 2)
                continue;
            cov = d2 <= r2 - edge_w * 2 ? 256 : (r2 + edge_w * 2 - d2) * 64 / edge_w;
            {
                uint32_t t = d2 >= r2 ? 255u : (uint32_t)(d2 * 255 / r2);
                os_blend(x, y, os_565(os_mixi(core, edge, (int32_t)(t * t >> 8))), (uint32_t)(cov > 256 ? 256 : cov));
            }
        }
}

static void os_sun(const os_world_t *w, uint32_t style)
{
    float g = orsc.glow, R = (7.5f + 1.6f * g) * w->size, cx = (float)OS_OX, cy = (float)OS_OY;
    float beat = (1.0f - orsc.beat_phase) * (1.0f - orsc.beat_phase);
    uint32_t k, nray = style == SUN_ECLIPSE ? 40u : style == SUN_VOID ? 10u : 28u;
    os_glow(cx, cy, (40.0f + 22.0f * g) * (style == SUN_SOLSTICE ? 1.1f : w->size), w->halo,
            (style == SUN_VOID ? 60u : 110u) + (uint32_t)(100.0f * g));
    if (style != SUN_ECLIPSE)
        os_glow(cx, cy, R * 2.4f, os_mix(w->edge, w->core, 0.4f), 170u + (uint32_t)(80.0f * g));
    if (style == SUN_SOLSTICE)           /* SOLSTICE: wide, soft god-rays */
        for (k = 0; k < 10u; k++) {
            float ang = (float)k / 10.0f + orsc.t * 0.004f, L = 70.0f + 30.0f * os_sinf(orsc.t * 0.07f + (float)k * 0.31f);
            float ux = os_cosf(ang), uy = os_sinf(ang), px = -uy, py = ux;
            int32_t j;
            for (j = -2; j <= 2; j++)
                os_line(cx + px * (float)j, cy + py * (float)j, cx + ux * L + px * (float)j * 3.5f,
                        cy + uy * L + py * (float)j * 3.5f, w->accent, 34 - 8 * (j < 0 ? -j : j), 0);
        }
    for (k = 0; k < nray; k++) {         /* the corona: rays of breathing length, slowly turning */
        uint32_t h = os_hash(k * 131u + 7u);
        float ang = (float)k / (float)nray + orsc.t * 0.006f + (float)(h & 255u) / 256.0f * 0.015f;
        float wob = 0.5f + 0.5f * os_sinf(orsc.t * (0.11f + (float)((h >> 8) & 63u) * 0.004f) + (float)(h >> 16) / 65536.0f);
        float L = R + 3.0f + (4.0f + 20.0f * orsc.corona + 8.0f * g) * wob * (0.45f + 0.55f * (float)((h >> 4) & 15u) / 15.0f);
        float ux = os_cosf(ang), uy = os_sinf(ang);
        int32_t a = (int32_t)((style == SUN_ECLIPSE ? 150.0f : 70.0f) + 90.0f * g);
        if (style == SUN_ECLIPSE)
            L = R + 4.0f + (8.0f + 26.0f * orsc.corona) * wob * (0.4f + 0.6f * (float)((h >> 4) & 15u) / 15.0f);
        os_line(cx + ux * (R - 0.5f), cy + uy * (R - 0.5f), cx + ux * L, cy + uy * L,
                style == SUN_ECLIPSE ? w->accent : os_mix(w->edge, w->core, 0.5f), a, 0);
    }
    if (style == SUN_ECLIPSE) {          /* ECLIPSE: a black disc, a thin white rim, red prominences, a diamond */
        float dang = orsc.t * 0.01f;
        os_glow(cx, cy, R * 1.6f, w->accent, 200u);
        os_disc(cx, cy, R, w->core, (os_rgb_t){24, 12, 22});
        for (k = 0; k < 64u; k++) {
            float a0 = (float)k / 64.0f, a1 = a0 + 1.0f / 64.0f;
            os_line(cx + os_cosf(a0) * R, cy + os_sinf(a0) * R, cx + os_cosf(a1) * R, cy + os_sinf(a1) * R, w->edge,
                    200, 200);
        }
        for (k = 0; k < 3u; k++) {
            float a0 = 0.13f + 0.31f * (float)k + dang;
            os_glow(cx + os_cosf(a0) * R, cy + os_sinf(a0) * R, 3.0f, (os_rgb_t){255, 70, 80}, 260u);
        }
        os_glow(cx + os_cosf(0.62f + dang) * R, cy + os_sinf(0.62f + dang) * R, 4.0f + 6.0f * beat, (os_rgb_t){255, 255, 255},
                200u + (uint32_t)(300.0f * beat));
        return;
    }
    os_disc(cx, cy, R, w->core, w->edge);
    if (style == SUN_PULSAR) {           /* PULSAR: two lighthouse beams sweeping round once a bar */
        float ang = orsc.t * 0.4f;
        for (k = 0; k < 2u; k++) {
            float a0 = ang + 0.5f * (float)k, ux = os_cosf(a0), uy = os_sinf(a0) * 0.55f, L = 150.0f;
            int32_t j;
            for (j = -2; j <= 2; j++) {
                float px = -uy * (float)j * 0.9f, py = ux * (float)j * 0.9f;
                os_line(cx + ux * R + px, cy + uy * R + py, cx + ux * L + px * 3.0f, cy + uy * L + py * 3.0f, w->accent,
                        (j == 0 ? 230 : j == 1 || j == -1 ? 110 : 40), 0);
            }
        }
        os_glow(cx, cy, R * 1.5f, w->accent, (uint32_t)(260.0f * beat));
    } else if (style == SUN_QUASAR) {    /* QUASAR: jets up and down the axis, knots streaming out */
        for (k = 0; k < 2u; k++) {
            float dir = k ? 1.0f : -1.0f, j;
            int32_t i;
            for (i = -1; i <= 1; i++)
                os_line(cx + (float)i * 0.8f, cy + dir * R, cx + (float)i * 2.5f, cy + dir * 112.0f, w->accent,
                        i ? 70 : 220, 0);
            for (j = 0.0f; j < 4.0f; j += 1.0f) {
                float u = orsc.t * 0.35f + j * 0.25f, d = (u - fm_floorf(u)) * 100.0f + R;
                os_glow(cx, cy + dir * d, 3.0f + d * 0.03f, w->accent, (uint32_t)(220.0f * (1.0f - (d - R) / 100.0f)));
            }
        }
    }
}

static void os_signature_sky(const os_world_t *w, uint32_t style)   /* behind the orrery: aurora curtains, ripples */
{
    int32_t x, y;
    if (style == SUN_AURORA) {           /* AURORA: curtains of light hanging from the top, folding slowly */
        for (x = 0; x < 240; x++) {
            float fx = (float)x / 240.0f;
            float base = 74.0f + 12.0f * os_sinf(fx * 1.3f + orsc.t * 0.03f) + 6.0f * os_sinf(fx * 3.7f - orsc.t * 0.05f);
            float fold = 0.5f + 0.5f * os_sinf(fx * 5.0f + orsc.t * 0.08f + 0.6f * os_sinf(fx * 2.0f - orsc.t * 0.04f));
            float ray = 0.5f + 0.5f * os_sinf(fx * 31.0f + orsc.t * 0.25f + 2.0f * os_sinf(fx * 4.0f));
            float inten = fold * fold * (0.35f + 0.65f * ray * ray);
            int32_t yb = (int32_t)base, y0 = yb - 70, y1 = yb + 8;
            if (inten < 0.03f || y1 < os_by || y0 >= os_by + os_bh)
                continue;
            {                                    /* (per pixel: integer) */
                int32_t ia = (int32_t)(inten * 170.0f);
                os_rgb_t hem = os_mix(w->accent, (os_rgb_t){220, 255, 236}, 0.5f), top = {150, 70, 220};
                for (y = y0 < os_by ? os_by : y0; y <= y1 && y < os_by + os_bh; y++) {
                    int32_t u = y <= yb ? (y - y0) * 256 / 70 : 256 - (y - yb) * 32;   /* of 256 */
                    os_add(x, y, y > yb - 6 ? hem : os_mixi(top, w->accent, u * 333 >> 8),
                           (uint32_t)((ia * ((u * u) >> 8)) >> 8));
                }
            }
        }
    } else if (style == SUN_TIDES) {     /* TIDES: slow ripples out across the orbital plane */
        uint32_t k, j;
        for (j = 0; j < 3u; j++) {
            float u = orsc.t * 0.06f + (float)j / 3.0f, r = (u - fm_floorf(u)) * 125.0f + 10.0f;
            float a = 70.0f * os_sinf((r - 10.0f) / 125.0f * 0.5f);
            os_pt_t p0 = os_proj(r, 0.0f, 0.0f), p1;
            for (k = 1; k <= 56u; k++) {
                float th = (float)k / 56.0f;
                p1 = os_proj(r * os_cosf(th), r * os_sinf(th), 0.0f);
                os_line(p0.x, p0.y, p1.x, p1.y, w->accent, (int32_t)a, (int32_t)a);
                p0 = p1;
            }
        }
    }
}

static void os_conjunction(void)         /* the alignment: an axis through the planets, beams, a chain */
{
    float t = orsc.tension, a, pulse, sx = 0.0f, sy = 0.0f, l;
    uint32_t k, last = 0xFFu;
    if (t < 0.05f)
        return;
    pulse = 0.8f + 0.2f * os_sinf(orsc.t * (0.5f + 2.5f * t));
    a = t * t * 210.0f * pulse;
    for (k = 0; k < ORR_MAX_PLANETS; k++) {   /* the planets' mean direction from the sun (on the screen) */
        const os_planet_t *pl = &orsc.p[k];
        float dx, dy, d;
        if (!pl->on || pl->pres < 0.5f)
            continue;
        dx = pl->at.x - (float)OS_OX;
        dy = (pl->at.y - (float)OS_OY) / orsc.sin_e;   /* undo the tilt: angles as on the plane */
        d = fm_sqrtf(dx * dx + dy * dy);
        if (d > 1.0f) {
            sx += dx / d;
            sy += dy / d;
        }
    }
    l = fm_sqrtf(sx * sx + sy * sy);
    if (l > 0.5f) {                      /* the axis: from the sun out past the edge, a soft triple line */
        float ux = sx / l, uy = sy / l * orsc.sin_e, ul = fm_sqrtf(ux * ux + uy * uy), px, py;
        int32_t j;
        ux /= ul;
        uy /= ul;
        px = -uy;
        py = ux;
        for (j = -2; j <= 2; j++)
            os_line((float)OS_OX + px * (float)j, (float)OS_OY + py * (float)j, (float)OS_OX + ux * 200.0f + px * (float)j,
                    (float)OS_OY + uy * 200.0f + py * (float)j, j ? OS_GOLD : OS_PALE,
                    (int32_t)(a * (j == 0 ? 1.0f : j == 1 || j == -1 ? 0.45f : 0.15f)), (int32_t)(a * 0.1f));
        os_line((float)OS_OX, (float)OS_OY, (float)OS_OX - ux * 60.0f, (float)OS_OY - uy * 60.0f, OS_GOLD,
                (int32_t)(a * 0.5f), 0);
    }
    for (k = 0; k < ORR_MAX_PLANETS; k++) {
        const os_planet_t *pl = &orsc.p[k];
        if (!pl->on || pl->pres < 0.5f)
            continue;
        os_line((float)OS_OX, (float)OS_OY, pl->at.x, pl->at.y, OS_PALE, (int32_t)(a * 0.5f), (int32_t)(a * 0.3f));
        if (last != 0xFFu)
            os_line(orsc.p[last].at.x, orsc.p[last].at.y, pl->at.x, pl->at.y, OS_GOLD, (int32_t)(a * t * 0.8f),
                    (int32_t)(a * t * 0.8f));
        if (t > 0.4f)                    /* each planet kindles */
            os_glow(pl->at.x, pl->at.y, 7.0f + 12.0f * t, OS_GOLD, (uint32_t)((t - 0.4f) * 280.0f * pulse));
        last = k;
    }
}

static void os_flare(const os_world_t *w)   /* the FLARE: bloom, lens streak, rays, a shock ring */
{
    float f = orsc.flare, cx = (float)OS_OX, cy = (float)OS_OY, f2 = f * f;
    uint32_t k;
    os_rgb_t warm = os_mix(w->edge, OS_GOLD, 0.5f);
    if (f < 0.01f)
        return;
    os_glow(cx, cy, 45.0f + 85.0f * f, warm, (uint32_t)(190.0f * f));          /* the bloom, in the sun's colour */
    os_glow(cx, cy, 20.0f + 40.0f * f, (os_rgb_t){255, 236, 200}, (uint32_t)(330.0f * f2));
    os_glow(cx, cy, 8.0f + 10.0f * f, (os_rgb_t){255, 255, 255}, (uint32_t)(600.0f * f));
    for (k = 0; k < 3u; k++) {           /* the anamorphic streak: a thin horizontal line through the sun */
        int32_t a = (int32_t)((k == 0 ? 300.0f : 90.0f) * f);
        float dy = k == 0 ? 0.0f : k == 1 ? -1.0f : 1.0f, L = 70.0f + 170.0f * f;
        os_line(cx - L, cy + dy, cx, cy + dy, (os_rgb_t){190, 225, 255}, 0, a);
        os_line(cx, cy + dy, cx + L, cy + dy, (os_rgb_t){190, 225, 255}, a, 0);
    }
    for (k = 0; k < 16u; k++) {          /* rays, turning: long and short */
        uint32_t h = os_hash(k * 977u + 5u);
        float ang = (float)k / 16.0f + orsc.t * 0.015f + (float)(h & 63u) / 64.0f * 0.02f;
        float L = (k & 1u ? 50.0f : 100.0f) * (0.6f + 0.4f * (float)((h >> 8) & 15u) / 15.0f) + 120.0f * f;
        os_line(cx, cy, cx + os_cosf(ang) * L, cy + os_sinf(ang) * L, (k & 1u) ? warm : OS_PALE,
                (int32_t)(200.0f * f), 0);
    }
    {                                    /* the shock ring: out through the orbits as the flare fades */
        float r = 14.0f + 200.0f * (1.0f - f), a = 300.0f * f * (0.4f + 0.6f * (1.0f - f) * 2.0f);
        os_pt_t p0 = os_proj(r, 0.0f, 0.0f), p1;
        if (a > 300.0f)
            a = 300.0f;
        for (k = 1; k <= 64u; k++) {
            float th = (float)k / 64.0f;
            p1 = os_proj(r * os_cosf(th), r * os_sinf(th), 0.0f);
            os_line(p0.x, p0.y, p1.x, p1.y, OS_PALE, (int32_t)a, (int32_t)a);
            os_line(p0.x, p0.y + 1.0f, p1.x, p1.y + 1.0f, warm, (int32_t)(a * 0.6f), (int32_t)(a * 0.6f));
            os_line(p0.x, p0.y - 1.0f, p1.x, p1.y - 1.0f, warm, (int32_t)(a * 0.3f), (int32_t)(a * 0.3f));
            p0 = p1;
        }
    }
}

/* -------------------------------------------------------------------------------------------- words --- */
static void os_chord(uint32_t now)       /* the chord: its root large, its quality smaller, raised */
{
    char root[4] = {0}, acc[2] = {0};
    const char *q;
    int32_t w, x, age = (int32_t)(now - orsc.chord_at);
    uint16_t col, sh = RGB(2, 3, 12);
    float fl;
    if (!orsc.chord[0])
        return;
    root[0] = orsc.chord[0];
    q = orsc.chord + 1;
    if (*q == '#' || *q == 'b') {
        acc[0] = *q;
        q++;
    }
    w = text_w(&FONT_L, root) + (acc[0] ? text_w(acc[0] == '#' ? &FONT_M : &FONT_B, acc) + 1 : 0) +
        (*q ? text_w(&FONT_B, q) + 2 : 0);
    x = 120 - w / 2;
    fl = age < 0 ? 0.0f : age < 900 ? 1.0f - (float)age / 900.0f : 0.0f;   /* a new chord: white, settling to gold */
    col = mix565(RGB(255, 222, 150), C_WHITE, (uint32_t)(fl * fl * 256.0f));
    {                                    /* a faint warm glow under it, and hairlines out to the edges */
        float cx = 120.0f, cy = 22.0f;
        os_glow(cx, cy, 30.0f + 10.0f * fl, OS_WARM, 40u + (uint32_t)(90.0f * fl));
        os_line(14.0f, 23.0f, (float)(x - 10), 23.0f, OS_SKYB, 0, 70 + (int32_t)(120.0f * fl));
        os_line((float)(x + w + 10), 23.0f, 226.0f, 23.0f, OS_SKYB, 70 + (int32_t)(120.0f * fl), 0);
    }
    cv_text(x + 1, 8, &FONT_L, root, sh);
    x = cv_text(x, 7, &FONT_L, root, col) - 1;
    if (acc[0]) {
        cv_text(x + 1, 8, acc[0] == '#' ? &FONT_M : &FONT_B, acc, sh);
        x = cv_text(x, 7, acc[0] == '#' ? &FONT_M : &FONT_B, acc, col);
    }
    if (*q) {
        cv_text(x + 3, 9, &FONT_B, q, sh);
        cv_text(x + 2, 8, &FONT_B, q, col);
    }
}

static void os_player_tag(const orr_view_t *v)   /* the player's hands: a held chord, a tune, the canon */
{
    const char *t;
    int32_t w;
    uint32_t i, n = 0;
    float pulse = 0.75f + 0.25f * os_sinf(orsc.t * 0.8f);
    if (v->held_chord)
        t = "HELD CHORD";
    else if (v->tune_len) {
        t = "TUNE";
        n = v->tune_len > 16u ? 16u : v->tune_len;
    } else if (v->canon)
        t = "CANON";
    else
        return;
    w = os_text_sp_w(&FONT_T, t, 2) + (n ? 4 + (int32_t)n * 4 : 0);
    os_text_sp(120 - w / 2, 30, &FONT_T, t, mix565(RGB(150, 205, 255), RGB(255, 255, 255), (uint32_t)(pulse * 90.0f)), 2);
    for (i = 0; i < n; i++)              /* the tune's notes so far: a dot each */
        os_glow((float)(120 - w / 2 + os_text_sp_w(&FONT_T, t, 2) + 6 + (int32_t)i * 4), 36.0f, 2.0f, OS_COMET, 300u);
}

static void os_footer(const orr_view_t *v)   /* the world (left), the section (right), the bar's beats (centre) */
{
    const char *wn = v->world_name ? v->world_name : OS_WORLD_NAME[v->world & 7u];
    uint32_t k;
    os_text_sp(12, 220, &FONT_XS, wn, RGB(150, 205, 255), 2);
    if (v->section) {                    /* a new section: bright gold for a moment, back to lavender */
        int32_t age = (int32_t)(orsc.now - orsc.section_at), sw = os_text_sp_w(&FONT_XS, v->section, 2);
        uint32_t k2 = age >= 0 && age < 2500 ? (uint32_t)(256 - age * 256 / 2500) : 0u;
        if (k2)
            os_glow(228.0f - (float)sw * 0.5f, 227.0f, (float)sw * 0.6f + 6.0f, OS_GOLD, k2 / 3u);
        os_text_sp(228 - sw, 220, &FONT_XS, v->section, mix565(RGB(176, 158, 232), RGB(255, 226, 160), k2), 2);
    }
    for (k = 0; k < 4u; k++) {
        float x = 108.0f + 8.0f * (float)k, y = 228.0f;
        int on = k == (v->beat & 3u);
        float a = on ? 120.0f + 200.0f * (1.0f - orsc.beat_phase) : 40.0f;
        os_glow(x, y, on ? 5.0f : 2.5f, on ? OS_GOLD : OS_SKYB, (uint32_t)a);
    }
}

/* -------------------------------------------------------------------------------------- the overlays --- */
static void os_knob_row(const orr_screen_in_t *in)
{
    uint32_t i;
    int32_t y = 168;
    os_glass(y - 4, 80u);               /* the glass: the scene dimmed, its top edge soft */
    cv_rect(in->knob_page ? 228 : 222, y + 9, 4, 2, C_GRAY);   /* which of the two pages */
    cv_rect(in->knob_page ? 222 : 228, y + 9, 4, 2, C_LINE);
    for (i = 0; i < 4u; i++) {
        const orr_knob_t *k = &in->knob[i];
        int32_t cx = 37 + (int32_t)i * 55;
        uint16_t c = k->lit ? C_NOW : C_HI;
        knob_draw(&kn_small, cx, y + 23, k->frac, c, 0);
        cv_text(cx - text_w(&FONT_B, k->value) / 2, y + 38, &FONT_B, k->value, c);
        if (k->name)
            cv_text(cx - text_w(&FONT_XS, k->name) / 2, y + 55, &FONT_XS, k->name, C_GRAY);
    }
}

static float os_card_alpha(uint32_t ms, uint32_t in_ms, uint32_t hold, uint32_t out_ms)
{
    if (ms == ORR_NEVER || ms >= in_ms + hold + out_ms)
        return 0.0f;
    if (ms < in_ms)
        return (float)ms / (float)in_ms;
    if (ms < in_ms + hold)
        return 1.0f;
    return 1.0f - (float)(ms - in_ms - hold) / (float)out_ms;
}

static void os_reticle(float x, float y, float r, float a)   /* corner brackets round a body */
{
    os_rgb_t c = OS_PALE;
    int32_t ia = (int32_t)(230.0f * a);
    float L = r * 0.55f;
    os_line(x - r, y - r, x - r + L, y - r, c, ia, ia);
    os_line(x - r, y - r, x - r, y - r + L, c, ia, ia);
    os_line(x + r, y - r, x + r - L, y - r, c, ia, ia);
    os_line(x + r, y - r, x + r, y - r + L, c, ia, ia);
    os_line(x - r, y + r, x - r + L, y + r, c, ia, ia);
    os_line(x - r, y + r, x - r, y + r - L, c, ia, ia);
    os_line(x + r, y + r, x + r - L, y + r, c, ia, ia);
    os_line(x + r, y + r, x + r, y + r - L, c, ia, ia);
}

static void os_part_card(const orr_screen_in_t *in)   /* ARP chose a part: its bodies marked, its name, the five */
{
    float a = os_card_alpha(in->part_ms, 120u, 1300u, 500u), pulse = 0.8f + 0.2f * os_sinf(orsc.t * 1.5f);
    uint32_t k, part = in->part % ORR_NPART;
    int32_t x, tw;
    if (a <= 0.0f)
        return;
    if (part == ORR_PART_SUN)
        os_reticle((float)OS_OX, (float)OS_OY, 20.0f, a * pulse);
    else if (part == ORR_PART_PLANETS) {
        for (k = 0; k < ORR_MAX_PLANETS; k++)
            if (orsc.p[k].on)
                os_reticle(orsc.p[k].at.x, orsc.p[k].at.y, orsc.p[k].size * orsc.p[k].at.s + 5.0f, a * pulse);
    } else if (part == ORR_PART_MOON && orsc.moon_on)
        os_reticle(orsc.moon.x, orsc.moon.y, 7.0f, a * pulse);
    else if (part == ORR_PART_COMET && orsc.comet_on)
        os_reticle(orsc.comet.x, orsc.comet.y, 10.0f, a * pulse);
    else if (part == ORR_PART_DRUMS) {
        os_beat_ring(0, 1.0f + 2.5f * a);
        os_beat_ring(1, 1.0f + 2.5f * a);
    }
    os_glass(186, (uint32_t)(256.0f - 176.0f * a));
    tw = text_w(&FONT_M, OS_PART[part]);
    cv_text(120 - tw / 2 + 1, 197, &FONT_M, OS_PART[part], RGB(2, 3, 12));
    cv_text(120 - tw / 2, 196, &FONT_M, OS_PART[part], mix565(RGB(8, 12, 30), C_NOW, (uint32_t)(a * 256.0f)));
    x = 120 - (text_w(&FONT_T, "SUN PLANETS MOON COMET DRUMS") + 4 * 8) / 2;
    for (k = 0; k < ORR_NPART; k++) {
        uint16_t c = mix565(RGB(8, 12, 30), k == part ? C_NOW : RGB(116, 102, 168), (uint32_t)(a * 256.0f));
        int32_t x1 = cv_text(x, 223, &FONT_T, OS_PART[k], c);
        if (k == part)
            os_line((float)x, 236.0f, (float)x1, 236.0f, OS_GOLD, (int32_t)(220.0f * a), (int32_t)(220.0f * a));
        x = x1 + 12;
    }
}

static void os_world_card(const orr_screen_in_t *in, const orr_view_t *v)   /* ALGO turned: a title card */
{
    uint32_t ms = in->world_ms;
    float a = os_card_alpha(ms, 250u, 1500u, 700u), grow;
    const char *wn = v->world_name ? v->world_name : OS_WORLD_NAME[v->world & 7u];
    char num[16] = "WORLD  ";
    int32_t w, sp = 5;
    uint16_t c;
    if (a <= 0.0f)
        return;
    os_darken(os_by, os_by + os_bh, (uint32_t)(256.0f - 150.0f * a));
    grow = fm_minf(1.0f, (float)ms / 700.0f);
    grow = 1.0f - (1.0f - grow) * (1.0f - grow);
    num[6] = (char)('1' + (v->world & 7u));
    w = os_text_sp_w(&FONT_XS, num, 3);
    os_text_sp(120 - w / 2, 84, &FONT_XS, num, mix565(RGB(6, 10, 28), RGB(150, 205, 255), (uint32_t)(a * 256.0f)), 3);
    while (sp > 1 && os_text_sp_w(&FONT_L, wn, sp) > 220)
        sp--;
    w = os_text_sp_w(&FONT_L, wn, sp);
    c = mix565(RGB(6, 10, 28), RGB(255, 226, 160), (uint32_t)(a * 256.0f));
    os_glow(120.0f, 118.0f, 70.0f, OS_WORLD[v->world & 7u].k[3], (uint32_t)(70.0f * a));
    os_text_sp(120 - w / 2 + 1, 103, &FONT_L, wn, RGB(2, 3, 12), sp);
    os_text_sp(120 - w / 2, 102, &FONT_L, wn, c, sp);
    os_line(120.0f - 100.0f * grow, 141.0f, 120.0f, 141.0f, OS_GOLD, 0, (int32_t)(230.0f * a));
    os_line(120.0f, 141.0f, 120.0f + 100.0f * grow, 141.0f, OS_GOLD, (int32_t)(230.0f * a), 0);
    {
        const char *feel = OS_WORLD[v->world & 7u].feel;
        w = os_text_sp_w(&FONT_XS, feel, 1);
        os_text_sp(120 - w / 2, 148, &FONT_XS, feel, mix565(RGB(6, 10, 28), RGB(176, 158, 232), (uint32_t)(a * 256.0f)), 1);
    }
}

static void os_align_card(const orr_screen_in_t *in)   /* REC: lines rush in to the sun, ALIGN */
{
    uint32_t ms = in->align_ms, k;
    float a = os_card_alpha(ms, 100u, 1100u, 600u), p, w;
    int32_t tw;
    if (a <= 0.0f)
        return;
    p = fm_minf(1.0f, (float)ms / 1400.0f);
    p = 1.0f - (1.0f - p) * (1.0f - p) * (1.0f - p);
    for (k = 0; k < 16u; k++) {
        float ang = (float)k / 16.0f + 0.03125f, ux = os_cosf(ang), uy = os_sinf(ang) * 0.75f;
        float r0 = 22.0f + 150.0f * (1.0f - p), r1 = r0 + 26.0f + 30.0f * (1.0f - p);
        os_line((float)OS_OX + ux * r1, (float)OS_OY + uy * r1, (float)OS_OX + ux * r0, (float)OS_OY + uy * r0,
                OS_PALE, 0, (int32_t)(240.0f * a));
    }
    w = 60.0f - 36.0f * p;               /* a reticle closing on the sun */
    os_reticle((float)OS_OX, (float)OS_OY, w, a);
    tw = os_text_sp_w(&FONT_M, "ALIGN", 8);
    os_text_sp(120 - tw / 2 + 1, 199, &FONT_M, "ALIGN", RGB(2, 3, 12), 8);
    os_text_sp(120 - tw / 2, 198, &FONT_M, "ALIGN", mix565(RGB(6, 10, 28), C_NOW, (uint32_t)(a * 256.0f)), 8);
}

/* ------------------------------------------------------------------------------------------ the frame --- */
static void os_band(const orr_view_t *v, const orr_screen_in_t *in)
{
    uint32_t k;
    const os_world_t *w = &OS_WORLD[orsc.world];
    static uint32_t half;
    half = (half + 1u) % OS_HALVES;
    if (OS_HALVES == 1)
        lcd_sync();                      /* one half: its last transfer may still read it */
    os_fb = cv_px + half * 240u * OS_HALF;
    cv_w = 240;
    cv_h = OS_HALVES * OS_HALF;
    cv_y0 = (int32_t)(half * OS_HALF);   /* cv_text: screen rows into this half */
    cv_y1 = cv_y0 + os_bh;
    cv_oy = cv_y0 - os_by;
    os_sky();
    os_stars();
    os_signature_sky(w, orsc.world);
    os_meteor();
    for (k = 0; k < ORR_MAX_PLANETS; k++)   /* far halves of the orbits, the far beads */
        if (orsc.p[k].on) {
            os_orbit(&orsc.p[k], 0);
            os_beads(&orsc.p[k], 0);
        }
    os_beat_ring(0, 1.0f);
    os_chord_ring(0);
    if (orsc.moon_on)
        os_moon_orbit(0);
    for (k = 0; k < orsc.nobj && orsc.obj[k].z > 0.0f; k++)
        os_body(&orsc.obj[k]);
    os_sun(w, orsc.world);
    for (k = 0; k < ORR_MAX_PLANETS; k++)
        if (orsc.p[k].on) {
            os_orbit(&orsc.p[k], 1);
            os_beads(&orsc.p[k], 1);
        }
    os_beat_ring(1, 1.0f);
    os_chord_ring(1);
    if (orsc.moon_on)
        os_moon_orbit(1);
    for (k = 0; k < orsc.nobj; k++)
        if (orsc.obj[k].z <= 0.0f)
            os_body(&orsc.obj[k]);
    os_conjunction();
    os_flare(w);
    os_world_card(in, v);
    if (in->world_ms == ORR_NEVER || in->world_ms > 2450u) {
        os_chord(in->now);
        os_player_tag(v);
        if (in->show_knobs)
            os_knob_row(in);
        else if (os_card_alpha(in->part_ms, 120u, 1300u, 500u) > 0.0f)
            os_part_card(in);
        else if (os_card_alpha(in->align_ms, 100u, 1100u, 600u) > 0.0f)
            os_align_card(in);
        else
            os_footer(v);
    }
    lcd_blit(0, (uint32_t)os_by, 240u, (uint32_t)os_bh, os_fb);   /* left running: the next band is drawn meanwhile */
}

static void orr_screen_draw(const orr_view_t *v, const orr_screen_in_t *in)
{
    uint32_t k, w = v->world & 7u;
    float step;
    os_build(v, in->now);
    orsc.world = (uint8_t)w;
    step = orsc.frame ? 0.06f : 1.0f;      /* the sky: straight to the first world's, then crossfading (~1 s) */
    for (k = 0; k < 4u; k++) {
        orsc.sky[k][0] += ((float)OS_WORLD[w].k[k].r - orsc.sky[k][0]) * step;
        orsc.sky[k][1] += ((float)OS_WORLD[w].k[k].g - orsc.sky[k][1]) * step;
        orsc.sky[k][2] += ((float)OS_WORLD[w].k[k].b - orsc.sky[k][2]) * step;
    }
    {                                    /* a new chord name: its time, for the flash */
        uint32_t i;
        int same = 1;
        for (i = 0; i < sizeof orsc.chord - 1u; i++) {
            if (orsc.chord[i] != v->chord[i])
                same = 0;
            if (!v->chord[i])
                break;
        }
        if (!same) {
            for (i = 0; i < sizeof orsc.chord - 1u && v->chord[i]; i++)
                orsc.chord[i] = v->chord[i];
            orsc.chord[i] = 0;
            orsc.chord_at = orsc.frame ? in->now : in->now - 100000u;   /* (the first: no flash, no ring) */
        }
    }
    orsc.now = in->now;
    if (v->section != orsc.section) {    /* (the composer's names are constant strings: a pointer change is a change) */
        if (orsc.frame)
            orsc.section_at = in->now;
        orsc.section = v->section;
    }
    os_sky_ramp();
    for (os_by = 0; os_by < 240; os_by += OS_HALF) {
        os_bh = 240 - os_by < OS_HALF ? 240 - os_by : OS_HALF;
        os_band(v, in);
    }
    orsc.frame++;
}
