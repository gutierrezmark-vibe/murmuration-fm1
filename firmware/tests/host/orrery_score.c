/* SPDX-License-Identifier: MPL-2.0 */
/* Copyright (C) 2026 Mark Gutierrez
 *
 * ORRERY's score: runs the composer (app/orrery) on the host and prints a readable score of the first bars of each
 * world (bar, section, chord, what each part plays, the drum grid, flares), and writes a Standard MIDI File per
 * world (format 1: a tempo track, then SUN, PLANETS, MOON, COMET, DRUMS on channel 10) to /tmp/orrery-midi/.
 *
 *   sh tests/host/orrery_score.sh [bars=48] [world=all|1..8] [seed=1] [energy=..] [tension=..] [motion=..]
 *                                 [comets=..] [form=..] [align=BAR] [tune=BAR] [chord=BAR] [quiet] [stats]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "orrery.h"

#define MAXEV 400000
typedef struct { uint32_t t; uint8_t trk, st, d1, d2; uint32_t seq; } mev_t;
static mev_t mev[MAXEV];
static uint32_t nmev;

static const char *NN[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static void nname(char *b, int n) { sprintf(b, "%s%d", NN[n % 12], n / 12 - 1); }
static const uint8_t GM[ORR_NDRUMS] = {36, 38, 37, 42, 46, 70, 45, 50, 40, 39, 35};
static const char DCH[ORR_NDRUMS] = {'K', 'S', 'r', 'h', 'o', 's', 't', 'T', 'b', 'C', 'B'};

static void add(uint32_t t, int trk, int st, int d1, int d2)
{
    if (nmev < MAXEV) {
        mev[nmev].t = t, mev[nmev].trk = (uint8_t)trk, mev[nmev].st = (uint8_t)st, mev[nmev].d1 = (uint8_t)d1;
        mev[nmev].d2 = (uint8_t)d2, mev[nmev].seq = nmev;
        nmev++;
    }
}
static int cmpev(const void *a, const void *b)
{
    const mev_t *x = a, *y = b;
    if (x->t != y->t) return x->t < y->t ? -1 : 1;
    if ((x->st & 0xF0) != (y->st & 0xF0)) return (x->st & 0xF0) == 0x80 ? -1 : 1;   /* offs first */
    return x->seq < y->seq ? -1 : 1;
}
static void vlq(FILE *f, uint32_t v)
{
    uint8_t b[5];
    int n = 0;
    b[n++] = v & 0x7F;
    while (v >>= 7) b[n++] = (uint8_t)(0x80 | (v & 0x7F));
    while (n--) fputc(b[n], f);
}
static void be32(FILE *f, uint32_t v) { fputc(v >> 24, f); fputc(v >> 16 & 255, f); fputc(v >> 8 & 255, f); fputc(v & 255, f); }
static void write_midi(const char *path, float bpm)
{
    static const char *TN[6] = {"tempo", "SUN pad", "PLANETS", "MOON bass", "COMET lead", "DRUMS"};
    FILE *f = fopen(path, "wb");
    int trk;
    if (!f) return;
    qsort(mev, nmev, sizeof mev[0], cmpev);
    fwrite("MThd", 1, 4, f); be32(f, 6); fputc(0, f); fputc(1, f); fputc(0, f); fputc(6, f); fputc(0, f); fputc(96, f);
    for (trk = 0; trk < 6; trk++) {
        long lp, end;
        uint32_t i, last = 0, us = (uint32_t)(60000000.0f / bpm);
        fwrite("MTrk", 1, 4, f);
        lp = ftell(f);
        be32(f, 0);
        vlq(f, 0); fputc(0xFF, f); fputc(0x03, f); vlq(f, (uint32_t)strlen(TN[trk])); fwrite(TN[trk], 1, strlen(TN[trk]), f);
        if (trk == 0) { vlq(f, 0); fputc(0xFF, f); fputc(0x51, f); fputc(3, f); fputc(us >> 16, f); fputc(us >> 8 & 255, f); fputc(us & 255, f); }
        else { vlq(f, 0); fputc(0xC0 | (trk == 5 ? 9 : trk - 1), f); fputc(trk == 1 ? 89 : trk == 2 ? 46 : trk == 3 ? 38 : trk == 4 ? 73 : 0, f); }
        for (i = 0; i < nmev; i++)
            if (mev[i].trk == trk) {
                vlq(f, mev[i].t - last); last = mev[i].t;
                fputc(mev[i].st, f); fputc(mev[i].d1, f); fputc(mev[i].d2, f);
            }
        vlq(f, 0); fputc(0xFF, f); fputc(0x2F, f); fputc(0, f);
        end = ftell(f);
        fseek(f, lp, SEEK_SET); be32(f, (uint32_t)(end - lp - 4)); fseek(f, end, SEEK_SET);
    }
    fclose(f);
}

typedef struct {
    char chord[64], sec[12];
    char drum[ORR_NDRUMS][17];
    char comet[160], moon[120], planets[200];
    int nplan, npl_notes, flare, ncomet;
} bar_t;

int main(int argc, char **argv)
{
    int bars = 48, w0 = 0, w1 = 7, quiet = 0, stats = 0, align_bar = -1, tune_bar = -1, chord_bar = -1, a;
    uint32_t seed = 1;
    orr_params_t base;
    orr_defaults(&base);
    for (a = 1; a < argc; a++) {
        char *eq = strchr(argv[a], '=');
        float v = eq ? (float)atof(eq + 1) : 0.0f;
        if (!strncmp(argv[a], "bars=", 5)) bars = (int)v;
        else if (!strncmp(argv[a], "world=", 6)) { if (strcmp(eq + 1, "all")) w0 = w1 = (int)v - 1; }
        else if (!strncmp(argv[a], "seed=", 5)) seed = (uint32_t)v;
        else if (!strncmp(argv[a], "energy=", 7)) base.energy = v;
        else if (!strncmp(argv[a], "tension=", 8)) base.tension = v;
        else if (!strncmp(argv[a], "motion=", 7)) base.motion = v;
        else if (!strncmp(argv[a], "comets=", 7)) base.comets = v;
        else if (!strncmp(argv[a], "form=", 5)) base.form = v;
        else if (!strncmp(argv[a], "drums=", 6)) base.drums = v;
        else if (!strncmp(argv[a], "align=", 6)) align_bar = (int)v;
        else if (!strncmp(argv[a], "tune=", 5)) tune_bar = (int)v;
        else if (!strncmp(argv[a], "chord=", 6)) chord_bar = (int)v;
        else if (!strcmp(argv[a], "quiet")) quiet = 1;
        else if (!strcmp(argv[a], "stats")) stats = 1;
    }
    mkdir("/tmp/orrery-midi", 0755);
    for (int w = w0; w <= w1; w++) {
        orr_params_t p = base;
        orr_view_t v;
        orr_event_t e;
        static bar_t B[1024];
        uint32_t blk = 0, cur_bar = 0, cnt[6] = {0};
        float bpm, spt;
        int lastbar = -1, flares = 0, chords = 0, distinct_comet = 0;
        uint8_t seen[128] = {0};
        p.world = (uint8_t)w;
        bpm = orr_world_bpm((uint32_t)w);
        spt = ORR_SR * 60.0f / (bpm * 96.0f);
        nmev = 0;
        memset(B, 0, sizeof B);
        for (int i = 0; i < 1024; i++)
            for (int d = 0; d < ORR_NDRUMS; d++) { memset(B[i].drum[d], '.', 16); B[i].drum[d][16] = 0; }
        orr_init(seed, &p);
        if (bars > 1024) bars = 1024;
        while (1) {
            uint32_t t0 = blk * 256u;
            orr_view(&v);
            cur_bar = v.bar;
            if ((int)cur_bar >= bars) break;
            if ((int)cur_bar != lastbar) {
                lastbar = (int)cur_bar;
                if ((int)cur_bar == align_bar) orr_align();
                if ((int)cur_bar == chord_bar) { orr_key_down(62, 90); orr_key_down(65, 90); orr_key_down(69, 90); orr_key_down(72, 90); }
                if ((int)cur_bar == chord_bar + 2) { orr_key_up(62); orr_key_up(65); orr_key_up(69); orr_key_up(72); }
            }
            if (tune_bar >= 0 && (int)cur_bar == tune_bar) {   /* a tune: E G A G E D, a quarter note apart */
                static const uint8_t TN[6] = {64, 67, 69, 67, 64, 62};
                static int ti = 0;
                static uint32_t next = 0;
                if (blk == 0) ti = 0, next = 0;
                if (ti < 6 && t0 >= next) {
                    if (ti) orr_key_up(TN[ti - 1]);
                    orr_key_down(TN[ti], 90);
                    next = t0 + (uint32_t)(spt * 96.0f * 0.98f);
                    ti++;
                } else if (ti == 6 && t0 >= next) { orr_key_up(TN[5]); ti = 7; }
            }
            orr_advance(256);
            while (orr_pop(&e)) {
                uint32_t at = t0 + e.offset;
                uint32_t tk = (uint32_t)((float)at / spt + 0.5f);
                int bi = (int)(tk / 384u), step = (int)((tk % 384u) / 24u);
                bar_t *b = &B[bi < 1024 ? bi : 1023];
                char nb[8];
                if (e.kind == ORR_EV_NOTE) {
                    int trk = e.part + 1;
                    cnt[e.part]++;
                    add(tk, trk, 0x90 | (e.part), e.note, e.vel);
                    if (e.gate != ORR_HELD) add(tk + (uint32_t)((float)e.gate / spt + 0.5f), trk, 0x80 | e.part, e.note, 0);
                    nname(nb, e.note);
                    if (e.part == ORR_COMET && !(e.flags & ORR_F_KEY)) {
                        char x[16];
                        snprintf(x, sizeof x, "%s%s ", step % 4 == 0 ? "" : "", nb);
                        if (strlen(b->comet) + strlen(x) < sizeof b->comet - 1) strcat(b->comet, x);
                        b->ncomet++;
                        if (!seen[e.note]) seen[e.note] = 1, distinct_comet++;
                    } else if (e.part == ORR_MOON) {
                        char x[16];
                        snprintf(x, sizeof x, "%d:%s ", step, nb);
                        if (strlen(b->moon) + strlen(x) < sizeof b->moon - 1) strcat(b->moon, x);
                    } else if (e.part == ORR_PLANETS) {
                        b->npl_notes++;
                        if (b->npl_notes <= 10) { strcat(b->planets, nb); strcat(b->planets, " "); }
                    }
                } else if (e.kind == ORR_EV_OFF) {
                    if (e.note == ORR_ALL_NOTES) continue;
                    add(tk, e.part + 1, 0x80 | e.part, e.note, 0);
                } else if (e.kind == ORR_EV_DRUM) {
                    cnt[5]++;
                    add(tk, 5, 0x99, GM[e.drum], e.vel);
                    if (e.drum == ORR_DRUM_BOOM) add(tk, 5, 0x99, 49, e.vel);
                    add(tk + 12, 5, 0x89, GM[e.drum], 0);
                    if (step < 16) b->drum[e.drum][step] = (char)('0' + (e.vel * 9 + 64) / 127);
                } else if (e.kind == ORR_EV_FLARE) {
                    b->flare = 1;
                    flares++;
                } else if (e.kind == ORR_EV_CHORD) {
                    orr_view(&v);
                    chords++;
                    if (strlen(b->chord) + strlen(v.chord) + 3 < sizeof b->chord && strcmp(v.chord, b->chord)) {
                        if (b->chord[0]) strcat(b->chord, " ");
                        strcat(b->chord, v.chord);
                    }
                }
            }
            orr_view(&v);
            if (v.bar < 1024 && !B[v.bar].sec[0]) {
                char tmp[64];
                snprintf(tmp, sizeof tmp, "%s%s%s", v.chord, B[v.bar].chord[0] ? " " : "", B[v.bar].chord);
                if (!strstr(B[v.bar].chord, v.chord)) snprintf(B[v.bar].chord, sizeof B[v.bar].chord, "%s", tmp);
                snprintf(B[v.bar].sec, sizeof B[v.bar].sec, "%s", v.section);
            }
            for (int k = 0; k < 5; k++) if (v.planet[k].active && B[cur_bar].nplan < k + 1) B[cur_bar].nplan = k + 1;
            blk++;
        }
        {
            char path[128];
            snprintf(path, sizeof path, "/tmp/orrery-midi/%s.mid", orr_world_name((uint32_t)w));
            write_midi(path, bpm);
        }
        printf("\n=== %d %s  %.0f bpm  (%d bars = %.0f s)  MIDI: /tmp/orrery-midi/%s.mid\n", w + 1, orr_world_name((uint32_t)w),
               bpm, bars, (float)bars * 240.0f / bpm, orr_world_name((uint32_t)w));
        if (!quiet)
            for (int i = 0; i < bars; i++) {
                bar_t *b = &B[i];
                printf("%s%3d %-9s %-22s pl%d(%2d) | moon %s\n", b->flare ? "*" : " ", i, b->sec, b->chord, b->nplan,
                       b->npl_notes, b->moon);
                if (b->comet[0]) printf("      comet: %s\n", b->comet);
                printf("      ");
                for (int d = 0; d < ORR_NDRUMS; d++)
                    if (strspn(b->drum[d], ".") != 16) printf("%c %s  ", DCH[d], b->drum[d]);
                printf("\n");
            }
        if (stats || quiet)
            printf("  notes: sun %u planets %u moon %u comet %u drums %u | flares %d, chord changes %d, comet pitches %d\n",
                   cnt[0], cnt[1], cnt[2], cnt[3], cnt[5], flares, chords, distinct_comet);
    }
    return 0;
}
