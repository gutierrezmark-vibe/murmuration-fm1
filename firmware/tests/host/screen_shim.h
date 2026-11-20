/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal (device/gfx.c, copied), Nick Culbertson (knob_draw, copied from app.c)
 * Copyright (C) 2026 Mark Gutierrez */
/* Murmuration 3's screen preview: just enough of the firmware's unity build for app/orrery_screen.c to compile on a
 * Mac. The canvas (cv_*), the text, the palette and the knob arcs are copies of fm1-base's device/gfx.c and app.c's
 * (the same pixels); lcd_blit writes into a 240 x 240 frame (shim_fb) that screen_preview.c saves as a PNG. The font
 * is the Barlow set the app build generates (screen_font.h, from base/tools/gen_font.py, font set barlow). */
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>

/* ---- fastmath (base/include/fastmath.h), on libm here */
#define FM_PI 3.14159265358979f
#define FM_TWO_PI 6.28318530717959f
static inline float fm_fabsf(float x) { return fabsf(x); }
static inline float fm_minf(float a, float b) { return a < b ? a : b; }
static inline float fm_maxf(float a, float b) { return a > b ? a : b; }
static inline float fm_clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float fm_floorf(float x) { return floorf(x); }
static inline float fm_sinf(float x) { return sinf(x); }
static inline float fm_cosf(float x) { return cosf(x); }
static inline float fm_sqrtf(float x) { return sqrtf(x); }
static inline float fm_exp2f(float x) { return exp2f(x); }

/* ---- the panel: a 240 x 240 frame */
static uint16_t shim_fb[240 * 240];          /* RGB565, not swapped */
static uint32_t shim_blits, shim_blit_px;    /* per frame: the transfers, the pixels sent */
static void lcd_sync(void) {}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t i, j;
    shim_blits++;
    shim_blit_px += w * h;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            if (x + i < 240u && y + j < 240u) {
                uint16_t c = px[j * w + i];
                shim_fb[(y + j) * 240u + x + i] = (uint16_t)((c >> 8) | (c << 8));
            }
}

/* ---- device/gfx.c (copied: the canvas and the text) */
typedef struct {
    uint8_t h;
    uint8_t pad;
    uint8_t first, last;
    const uint8_t *adv;
    const uint8_t *bw;
    const uint16_t *off;
    const uint8_t *data;
} felucca_font_t;
#include "screen_font.h"

#define APP_CANVAS_PX (240u * 144u)
#define CV_MAX APP_CANVAS_PX
static uint16_t cv_px[CV_MAX];
static uint32_t cv_w, cv_h;
static int32_t cv_oy;
static int32_t cv_y0, cv_y1;

#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define C_BLACK 0x0000u
#define C_WHITE 0xFFFFu
static uint16_t pal[5];
#define C_LINE pal[0]
#define C_DIM pal[1]
#define C_GRAY pal[2]
#define C_AMB pal[3]
#define C_HI pal[4]

static inline uint16_t swap16(uint32_t c) { return (uint16_t)(((c >> 8) & 0xFFu) | ((c & 0xFFu) << 8)); }

static void cv_begin(uint32_t w, uint32_t h, uint16_t bg)
{
    uint32_t i, n;
    if (w * h > CV_MAX)
        h = CV_MAX / w;
    lcd_sync();
    cv_w = w;
    cv_h = h;
    cv_oy = cv_y0 = 0;
    cv_y1 = (int32_t)h;
    n = w * h;
    for (i = 0; i < n; i++)
        cv_px[i] = swap16(bg);
}

static void cv_blit(uint32_t x, uint32_t y) { lcd_blit(x, y, cv_w, cv_h, cv_px); }

static inline void cv_pset(int32_t x, int32_t y, uint16_t c)
{
    y += cv_oy;
    if ((uint32_t)x < cv_w && y >= cv_y0 && y < cv_y1)
        cv_px[(uint32_t)y * cv_w + (uint32_t)x] = swap16(c);
}

static void cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t x1 = x + w, y1 = y + h + cv_oy, i;
    uint16_t sc = swap16(c);
    y += cv_oy;
    if (x < 0)
        x = 0;
    if (y < cv_y0)
        y = cv_y0;
    if (x1 > (int32_t)cv_w)
        x1 = (int32_t)cv_w;
    if (y1 > cv_y1)
        y1 = cv_y1;
    for (; y < y1; y++)
        for (i = x; i < x1; i++)
            cv_px[(uint32_t)y * cv_w + (uint32_t)i] = sc;
}

static void cv_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy, guard = 2000;
    while (guard--) {
        int32_t e2 = 2 * err;
        cv_pset(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static uint32_t glyph(const felucca_font_t *f, uint32_t ch)
{
    if (ch >= 'a' && ch <= 'z' && f->last < 'a')
        ch -= 32u;
    if (ch < f->first || ch > f->last || (ch >= 127u && ch < 160u))
        ch = '?';
    return ch - f->first;
}

static int32_t cv_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;
    for (; *s; s++) {
        uint32_t gi = glyph(f, (uint8_t)*s), gx, gy, w, bpr;
        const uint8_t *gd;
        w = f->bw[gi];
        bpr = (w + 1u) / 2u;
        gd = f->data + f->off[gi];
        for (gy = 0; gy < f->h; gy++)
            for (gx = 0; gx < w; gx++) {
                uint32_t a = gd[gy * bpr + gx / 2u];
                int32_t px = x - f->pad + (int32_t)gx, py = y + (int32_t)gy + cv_oy;
                a = (gx & 1u) ? (a & 15u) : (a >> 4);
                if (!a || (uint32_t)px >= cv_w || py < cv_y0 || py >= cv_y1)
                    continue;
                if (a == 15u) {
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16(c);
                } else {
                    uint32_t bg = swap16(cv_px[(uint32_t)py * cv_w + (uint32_t)px]);
                    uint32_t br = bg >> 11, bgg = (bg >> 5) & 63u, bb = bg & 31u;
                    uint32_t nr = (r * a + br * (15u - a)) / 15u, ng = (g * a + bgg * (15u - a)) / 15u,
                             nb = (b * a + bb * (15u - a)) / 15u;
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16((nr << 11) | (ng << 5) | nb);
                }
            }
        x += f->adv[gi];
    }
    return x;
}

static int32_t text_w(const felucca_font_t *f, const char *s)
{
    int32_t w = 0;
    for (; *s; s++)
        w += f->adv[glyph(f, (uint8_t)*s)];
    return w;
}

/* ---- app.c (copied: its colours, mix565 and the knob arcs) */
#define C_BG RGB(6, 10, 28)
#define C_GHOST RGB(64, 58, 112)
#define C_NOW RGB(255, 232, 150)
static void theme(void)
{
    pal[0] = RGB(32, 42, 82);
    pal[1] = RGB(116, 102, 168);
    pal[2] = RGB(150, 205, 255);
    pal[3] = RGB(176, 158, 232);
    pal[4] = RGB(255, 190, 84);
}

static uint16_t mix565(uint16_t a, uint16_t b, uint32_t t)
{
    uint32_t r = ((a >> 11) * (256u - t) + (b >> 11) * t) >> 8;
    uint32_t g = ((a >> 5 & 63u) * (256u - t) + (b >> 5 & 63u) * t) >> 8;
    uint32_t bl = ((a & 31u) * (256u - t) + (b & 31u) * t) >> 8;
    return (uint16_t)(r << 11 | g << 5 | bl);
}

#define KN_GLOW 1
#define KN_MAX (2 * (15 + KN_GLOW + 1) + 1)
typedef struct {
    int32_t r, n;
    uint8_t pos[KN_MAX * KN_MAX], dist[KN_MAX * KN_MAX], cen[KN_MAX * KN_MAX];
} knob_map_t;
static knob_map_t kn_big, kn_small;

static float atan2_approx(float y, float x)
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), z, a;
    if (ax < 1e-6f && ay < 1e-6f)
        return 0.0f;
    z = ax > ay ? ay / ax : ax / ay;
    a = z * (0.785398f + 0.273f * (1.0f - z));
    if (ay > ax)
        a = 1.570796f - a;
    if (x < 0.0f)
        a = FM_PI - a;
    return y < 0.0f ? -a : a;
}

static void knob_map_init(knob_map_t *m, int32_t r)
{
    int32_t x, y, c;
    m->r = r;
    m->n = 2 * (r + KN_GLOW + 1) + 1;
    c = m->n / 2;
    for (y = 0; y < m->n; y++)
        for (x = 0; x < m->n; x++) {
            float dx = (float)(x - c), dy = (float)(y - c), d = fm_sqrtf(dx * dx + dy * dy) - (float)r + 1.0f;
            float deg = atan2_approx(dy, dx) * (180.0f / FM_PI) - 135.0f;
            uint32_t i = (uint32_t)(y * m->n + x);
            while (deg < 0.0f)
                deg += 360.0f;
            if (deg <= 270.0f)
                m->pos[i] = (uint8_t)(deg * (240.0f / 270.0f));
            else
                m->pos[i] = (uint8_t)(241.0f + fm_minf(deg - 270.0f, 360.0f - deg) * (14.0f / 45.0f));
            m->dist[i] = (uint8_t)fm_minf(fm_fabsf(d) * 16.0f, 255.0f);
            m->cen[i] = (uint8_t)fm_minf(fm_sqrtf(dx * dx + dy * dy) * 8.0f, 255.0f);
        }
}

static void knobs_init(void)
{
    knob_map_init(&kn_big, 15);
    knob_map_init(&kn_small, 12);
}

#define KN_CAP RGB(18, 26, 56)
#define KN_RIM RGB(52, 66, 114)
static void knob_draw(const knob_map_t *m, int32_t cx, int32_t cy, int32_t frac, uint16_t c, int with_cap)
{
    int32_t x, y, h = m->n / 2;
    uint32_t cap = (uint32_t)(m->r - 6) * 8u;
    float a = FM_PI * (0.75f + 1.5f * (float)frac / 240.0f), ux = fm_cosf(a), uy = fm_sinf(a);
    float len = (float)(m->r - 6);
    for (y = 0; y < m->n; y++)
        for (x = 0; x < m->n; x++) {
            uint32_t i = (uint32_t)(y * m->n + x), d = m->dist[i], pos = m->pos[i], ce = m->cen[i];
            uint16_t col = C_BG;
            if (d < 40u && pos <= 240u) {
                uint16_t ring = (int32_t)pos <= frac && frac > 0 ? c : C_LINE;
                uint32_t cov = d <= 24u ? 256u : (40u - d) * 16u;
                col = mix565(col, ring, cov);
            } else if (with_cap && ce < cap + 8u) {
                float dx = (float)(x - h), dy = (float)(y - h), t = dx * ux + dy * uy;
                float perp = fm_fabsf(dx * uy - dy * ux);
                col = ce + 12u >= cap ? KN_RIM : KN_CAP;
                if (ce > cap)
                    col = mix565(C_BG, col, (cap + 8u - ce) * 32u);
                if (t > -0.5f && t < len && perp < 1.9f)
                    col = mix565(col, c, perp < 0.9f ? 256u : (uint32_t)((1.9f - perp) * 256.0f));
            }
            if (col != C_BG)
                cv_pset(cx - h + x, cy - h + y, col);
        }
}
