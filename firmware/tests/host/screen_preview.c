/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Mark Gutierrez */
/* Murmuration 3's screen preview: app/orrery_screen.c compiled on the Mac (screen_shim.h stands in for the
 * firmware's canvas), driven by a view, writing PNG frames to /tmp/orrery-frames/ (or argv[1]).
 * The view: the REAL composer (app/orrery/orrery.c) when built with -DSCREEN_REAL_COMPOSER (screen_preview.sh does
 * when it is there), else a scripted view. Prints each frame's cost (pixels blended, host time). */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#include "screen_shim.h"
#define ORR_SCREEN_STATS
#include "../../app/orrery_screen.c"

/* ---- PNG: stored (uncompressed) deflate blocks: no zlib needed */
static uint32_t crc_t[256];
static void crc_init(void)
{
    uint32_t n, k, c;
    for (n = 0; n < 256; n++) {
        for (c = n, k = 0; k < 8; k++)
            c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_t[n] = c;
    }
}
static uint32_t crc(uint32_t c, const uint8_t *b, size_t n)
{
    while (n--)
        c = crc_t[(c ^ *b++) & 255] ^ (c >> 8);
    return c;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const uint8_t *d, uint32_t n)
{
    uint8_t h[8];
    uint32_t c;
    be32(h, n);
    memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n)
        fwrite(d, 1, n, f);
    c = crc(0xFFFFFFFFu, (const uint8_t *)type, 4);
    c = crc(c, d, n) ^ 0xFFFFFFFFu;
    be32(h, c);
    fwrite(h, 1, 4, f);
}
static void write_png(const char *path, const uint16_t *fb, int scale)
{
    int W = 240 * scale, H = 240 * scale, x, y;
    size_t raw_n = (size_t)H * (1 + W * 3), z_n = raw_n + raw_n / 65535 * 5 + 5 + 6, i, o = 0;
    uint8_t *raw = malloc(raw_n), *z = malloc(z_n), ihdr[13];
    uint32_t a = 1, b = 0;
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    for (y = 0; y < H; y++) {
        uint8_t *r = raw + (size_t)y * (1 + W * 3);
        r[0] = 0;
        for (x = 0; x < W; x++) {
            uint16_t c = fb[(y / scale) * 240 + x / scale];
            uint32_t R = c >> 11, G = (c >> 5) & 63, B = c & 31;
            r[1 + x * 3] = (uint8_t)(R << 3 | R >> 2);
            r[2 + x * 3] = (uint8_t)(G << 2 | G >> 4);
            r[3 + x * 3] = (uint8_t)(B << 3 | B >> 2);
        }
    }
    z[o++] = 0x78;
    z[o++] = 0x01;
    for (i = 0; i < raw_n;) {
        size_t n = raw_n - i > 65535 ? 65535 : raw_n - i;
        z[o++] = i + n == raw_n;
        z[o++] = n & 255;
        z[o++] = n >> 8;
        z[o++] = ~n & 255;
        z[o++] = (~n >> 8) & 255;
        memcpy(z + o, raw + i, n);
        o += n;
        i += n;
    }
    for (i = 0; i < raw_n; i++) {
        a = (a + raw[i]) % 65521;
        b = (b + a) % 65521;
    }
    be32(z + o, b << 16 | a);
    o += 4;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    be32(ihdr, W);
    be32(ihdr + 4, H);
    ihdr[8] = 8, ihdr[9] = 2, ihdr[10] = 0, ihdr[11] = 0, ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)o);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw);
    free(z);
}

/* ---- the scripted view (until the composer's lands) */
typedef struct {
    const char *name;
    uint8_t world, nplanets, comet;
    float tension, flare, at_s;          /* at_s: the moment */
    const char *chord, *section;
    uint8_t knobs, part, card;           /* card: 0 none, 1 part, 2 world, 3 align */
    uint32_t card_ms;
} scene_t;

static const float PERIOD[5] = {7.0f, 11.0f, 16.5f, 24.0f, 33.0f};   /* seconds a turn */
static const uint8_t NBEADS[5] = {3, 4, 5, 7, 2};

static void fake_view(orr_view_t *v, const scene_t *sc, float t)
{
    uint32_t k, j;
    memset(v, 0, sizeof *v);
    for (k = 0; k < sc->nplanets && k < 5u; k++) {
        orr_planet_view_t *p = &v->planet[k];
        float align = sc->tension;      /* the planets drawn toward one angle as the tension rises */
        float ph = FM_TWO_PI * (t / PERIOD[k] + 0.37f * (float)k * (float)k);
        float target = 0.6f + 0.02f * t;
        ph = ph + (target - ph) * 0.0f;
        if (align > 0.0f) {
            float d = fmodf(ph - target, FM_TWO_PI);
            if (d > FM_PI) d -= FM_TWO_PI;
            if (d < -FM_PI) d += FM_TWO_PI;
            ph = target + d * (1.0f - align);
        }
        p->active = 1;
        p->presence = 1.0f;
        p->radius = (float)k / 4.0f * 0.95f + 0.05f;
        p->ecc = 0.04f + 0.03f * (float)k;
        p->tilt = 0.03f * (float)(k % 3);
        p->phase = ph;
        p->size = k == 3 ? 1.0f : k == 1 ? 0.6f : 0.3f + 0.1f * (float)k;
        p->colour = (uint8_t)k;
        p->nbeads = NBEADS[k];
        for (j = 0; j < p->nbeads; j++) {
            float b = FM_TWO_PI * (float)j / (float)p->nbeads + 0.3f;
            float since = fmodf(ph - b + 4.0f * FM_TWO_PI, FM_TWO_PI);   /* radians since it passed */
            p->bead[j] = b;
            p->bead_glow[j] = since < 0.9f ? expf(-since * 4.0f) : 0.0f;
            if (since < 0.25f)
                p->glow = fmaxf(p->glow, 1.0f - since * 4.0f);
        }
    }
    v->sun_glow = 0.5f + 0.5f * sinf(t * 0.7f);
    v->sun_corona = 0.4f + 0.3f * sinf(t * 0.31f) + 0.3f * sc->tension;
    v->moon_phase = FM_TWO_PI * t / 3.0f;
    v->moon_radius = 0.5f;
    v->moon_glow = 0.3f;
    if (sc->comet) {
        float ct = t * 0.09f;
        v->comet_active = 1;
        v->tail_n = ORR_TAIL_N;
        for (j = 0; j <= ORR_TAIL_N; j++) {
            float u = ct - 0.012f * (float)j;
            float x = 1.15f * cosf(u * FM_TWO_PI) - 0.25f, y = 0.55f * sinf(u * FM_TWO_PI) + 0.2f;
            if (j == 0) {
                v->comet_x = x;
                v->comet_y = y;
            } else {
                v->tail_x[j - 1] = x;
                v->tail_y[j - 1] = y;
            }
        }
        v->comet_glow = 0.8f;
    }
    v->tension = sc->tension;
    v->flare = sc->flare;
    v->beat_phase = fmodf(t * 1.6f, 4.0f);
    v->beat = (uint8_t)((int)(t * 1.6f) & 3);
    v->world = sc->world;
    snprintf(v->chord, sizeof v->chord, "%s", sc->chord);
    v->section = sc->section;
    v->world_name = OS_WORLD_NAME[sc->world & 7];
}

static void fill_in(orr_screen_in_t *in, const scene_t *sc, uint32_t now)
{
    static const char *const KN[4] = {"ENERGY", "TENSION", "MOTION", "SPACE"};
    static const char *const KV[4] = {"72%", "40%", "55%", "64%"};
    static const int16_t KF[4] = {173, 96, 132, 154};
    uint32_t i;
    memset(in, 0, sizeof *in);
    in->now = now;
    in->show_knobs = sc->knobs;
    for (i = 0; i < 4; i++) {
        in->knob[i].name = KN[i];
        snprintf(in->knob[i].value, sizeof in->knob[i].value, "%s", KV[i]);
        in->knob[i].frac = KF[i];
        in->knob[i].lit = i == 1;
    }
    in->part = sc->part;
    in->part_ms = sc->card == 1 ? sc->card_ms : ORR_NEVER;
    in->world_ms = sc->card == 2 ? sc->card_ms : ORR_NEVER;
    in->align_ms = sc->card == 3 ? sc->card_ms : ORR_NEVER;
}

static const scene_t SCENES[] = {
    {"calm", 0, 2, 0, 0.0f, 0.0f, 20.0f, "Cmaj7", "DAWN", 0, 0, 0, 0},
    {"busy", 1, 5, 1, 0.15f, 0.0f, 41.3f, "Am9", "ZENITH", 0, 0, 0, 0},
    {"buildup", 0, 5, 1, 0.75f, 0.0f, 63.0f, "Fmaj7", "ASCENT", 0, 0, 0, 0},
    {"aligned", 0, 5, 0, 0.97f, 0.0f, 64.0f, "Gsus4", "ASCENT", 0, 0, 0, 0},
    {"flare", 0, 5, 1, 0.3f, 1.0f, 65.0f, "Ebmaj7", "ZENITH", 0, 0, 0, 0},
    {"flare-fade", 0, 5, 1, 0.1f, 0.45f, 66.0f, "Ebmaj7", "ZENITH", 0, 0, 0, 0},
    {"world1", 0, 4, 1, 0.1f, 0.0f, 30.0f, "D6/9", "DRIFT", 0, 0, 0, 0},
    {"world2", 1, 4, 1, 0.1f, 0.0f, 30.0f, "Em", "ORBIT", 0, 0, 0, 0},
    {"world3", 2, 4, 1, 0.1f, 0.0f, 30.0f, "G/B", "ASCENT", 0, 0, 0, 0},
    {"world4", 3, 4, 1, 0.1f, 0.0f, 30.0f, "Fm(add9)", "AFTERGLOW", 0, 0, 0, 0},
    {"world5", 4, 4, 1, 0.1f, 0.0f, 30.0f, "Dm7", "ORBIT", 0, 0, 0, 0},
    {"world6", 5, 4, 1, 0.1f, 0.0f, 30.0f, "Fadd9", "DAWN", 0, 0, 0, 0},
    {"world7", 6, 4, 1, 0.1f, 0.0f, 30.0f, "C+", "ZENITH", 0, 0, 0, 0},
    {"world8", 7, 4, 1, 0.1f, 0.0f, 30.0f, "A5", "DAWN", 0, 0, 0, 0},
    {"knobs", 0, 4, 1, 0.2f, 0.0f, 50.0f, "Bbmaj9", "ASCENT", 1, 0, 0, 0},
    {"part-planets", 0, 4, 1, 0.1f, 0.0f, 50.0f, "Bbmaj9", "ASCENT", 0, 1, 1, 600},
    {"part-sun", 2, 4, 1, 0.1f, 0.0f, 52.0f, "D", "ZENITH", 0, 0, 1, 600},
    {"world-card", 2, 4, 1, 0.1f, 0.0f, 52.0f, "D", "ZENITH", 0, 0, 2, 900},
    {"align", 0, 5, 1, 0.3f, 0.0f, 70.0f, "C#m7", "ASCENT", 0, 0, 3, 700},
    {"chord-change", 4, 4, 0, 0.0f, 0.0f, 77.3f, "Bbmaj7", "ORBIT", 0, 0, 0, 0},   /* (Dm7 until 0.5 s before) */
};

#ifdef SCREEN_REAL_COMPOSER
/* ---- the real composer: per world, the piece from its start; ALIGN at 70 s; frames saved at its moments */
static int real_run(const char *dir, const char *only)
{
    static const float SECS = 120.0f;
    uint32_t w;
    char path[512];
    for (w = 0; w < 8; w++) {
        orr_params_t p;
        orr_view_t v;
        orr_screen_in_t in;
        uint32_t samples = 0, frame = 0, ms, got = 0, aligned = 0, flared = 0;
        float peak_e = 0.0f;
        char name[64];
        if (only && (strlen(only) < 6 || only[5] - '1' != (int)w))
            continue;
        orr_defaults(&p);
        p.world = (uint8_t)w;
        p.energy = 0.7f;
        orr_init(1234u + w, &p);
        memset(&orsc, 0, sizeof orsc);
        memset(&in, 0, sizeof in);
        in.part_ms = in.world_ms = in.align_ms = ORR_NEVER;
        while ((float)samples < SECS * ORR_SR) {
            orr_event_t ev;
            orr_advance(256u);
            samples += 256u;
            while (orr_pop(&ev))
                ;
            ms = (uint32_t)((double)samples * 1000.0 / (double)ORR_SR);
            if (ms < frame * 33u)
                continue;
            frame++;
            if (!aligned && ms >= 70000u) {
                orr_align();
                aligned = ms;
            }
            in.now = ms;
            in.align_ms = aligned && ms - aligned < 2000u ? ms - aligned : ORR_NEVER;
            orr_view(&v);
            os_stat_px = 0;
            orr_screen_draw(&v, &in);
            name[0] = 0;
            if (!(got & 1) && ms >= 12000u) {
                got |= 1;
                snprintf(name, sizeof name, "w%u-calm", w + 1);
            } else if (!(got & 2) && ms >= 30000u && ms < 70000u && v.flare < 0.02f && v.energy >= peak_e && v.energy > 0.6f) {
                peak_e = v.energy;
                if (ms > 60000u || v.energy > 0.85f) {
                    got |= 2;
                    snprintf(name, sizeof name, "w%u-busy", w + 1);
                }
            } else if (!(got & 4) && aligned && v.tension > 0.7f) {
                got |= 4;
                snprintf(name, sizeof name, "w%u-buildup", w + 1);
            } else if (!(got & 8) && v.flare > 0.9f) {
                got |= 8;
                flared = ms;
                snprintf(name, sizeof name, "w%u-flare", w + 1);
            } else if (!(got & 16) && flared && v.flare < 0.55f) {
                got |= 16;
                snprintf(name, sizeof name, "w%u-flarefade", w + 1);
            } else if (!(got & 32) && ms >= 100000u) {
                got |= 32;
                snprintf(name, sizeof name, "w%u-late", w + 1);
            }
            if (name[0]) {
                snprintf(path, sizeof path, "%s/%s.png", dir, name);
                write_png(path, shim_fb, 1);
                snprintf(path, sizeof path, "%s/%s@2x.png", dir, name);
                write_png(path, shim_fb, 2);
                printf("%-16s t %6.1f s  chord %-9s %-9s tension %.2f flare %.2f energy %.2f  blended px %u\n", name,
                       (double)ms / 1000.0, v.chord, v.section ? v.section : "-", (double)v.tension,
                       (double)v.flare, (double)v.energy, os_stat_px);
            }
        }
        if ((got & 12) != 12)
            printf("world %u: no flare caught (got %u)\n", w + 1, got);
    }
    return 0;
}
#endif

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "/tmp/orrery-frames";
    const char *only = argc > 2 ? argv[2] : NULL;
    size_t s;
    char path[512];
    crc_init();
    mkdir(dir, 0755);
    theme();
    knobs_init();
    orr_screen_init();
#ifdef SCREEN_REAL_COMPOSER
    if (!only || !strncmp(only, "world", 5) || !strcmp(only, "real"))
        real_run(dir, only && strcmp(only, "real") ? only : NULL);
    if (only && (!strncmp(only, "world", 5) || !strcmp(only, "real")))
        return 0;
#endif
    for (s = 0; s < sizeof SCENES / sizeof SCENES[0]; s++) {
        const scene_t *sc = &SCENES[s];
        orr_view_t v;
        orr_screen_in_t in;
        uint32_t f, t0 = (uint32_t)(sc->at_s * 1000.0f);
        clock_t c0;
        double us;
        if (only && strcmp(only, sc->name))
            continue;
        memset(&orsc, 0, sizeof orsc);
        for (f = 0; f < 40; f++) {           /* settle: 40 frames before the moment (the sky's crossfade) */
            uint32_t now = t0 - (39 - f) * 33u;
            fake_view(&v, sc, (float)now * 0.001f);
            if (!strcmp(sc->name, "busy"))
                v.canon = 1;
            if (!strcmp(sc->name, "calm"))
                v.tune_len = 5;
            if (!strcmp(sc->name, "chord-change") && f < 25)
                snprintf(v.chord, sizeof v.chord, "Dm7");
            fill_in(&in, sc, now);
            if (f == 39) {
                shim_blits = shim_blit_px = 0;
                os_stat_px = 0;
            }
            c0 = clock();
            orr_screen_draw(&v, &in);
            us = (double)(clock() - c0) * 1e6 / CLOCKS_PER_SEC;
        }
        snprintf(path, sizeof path, "%s/%s.png", dir, sc->name);
        write_png(path, shim_fb, 1);
        snprintf(path, sizeof path, "%s/%s@2x.png", dir, sc->name);
        write_png(path, shim_fb, 2);
        printf("%-14s blended/added px %6u  sent %u px in %u blits  host %.0f us\n", sc->name, os_stat_px,
               shim_blit_px, shim_blits, us);
    }
    return 0;
}
