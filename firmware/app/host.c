/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* AMB-1 in fm1-base's host simulator (host/plat_host.c, which includes app.c and so this): AMB-1's checks for
 * "expect", its command, a reboot and the screen reader's dump.
 *
 * AMB-1's checks: playing frozen view piece pool dirty sixteenths ext pad_level bass_level chordroot chordN loopnotes
 * parN battery leds (fm1-base's own: store_writes clocks_out midi_out peak_db_max peak_db_min). Its commands: storev5 T, storev6 T
 * (a project as Murmuration's format 5 wrote it, before the presets: AMB-1's pieces, Tune at T, lights Keys); battery N (the
 * battery read as N, plat.h's plat_battery: -1..4; "battery off" the simulator's own, full). */

int app_expect(const char *what, int *got)
{
    int g;
    if (!strcmp(what, "playing"))
        g = en_playing;
    else if (!strcmp(what, "frozen"))
        g = en_frozen;
    else if (!strcmp(what, "view"))
        g = ui.view;
    else if (!strcmp(what, "piece"))
        g = proj.piece;
    else if (!strcmp(what, "pool"))               /* the scale, relative to the root (hex ok) */
        g = proj.pool;
    else if (!strcmp(what, "battery"))
        g = batt();
    else if (!strcmp(what, "leds"))               /* the Lights setting: 0 off, 1 on, 2 keys */
        g = proj.leds;
    else if (!strcmp(what, "dirty"))
        g = ui.dirty;
    else if (!strcmp(what, "sixteenths"))
        g = (int)en_bars;
    else if (!strcmp(what, "ext"))
        g = en_ext;
    else if (!strcmp(what, "pad_level"))
        g = (int)(en_pad_level * 100.0f);
    else if (!strcmp(what, "bass_level"))
        g = (int)(en_bass_level * 100.0f);
    else if (!strcmp(what, "chordroot"))
        g = en_chord_root;
    else if (!strncmp(what, "chord", 5))          /* chordN: pad voice N's note */
        g = en_chord[atoi(what + 5) & 3];
    else if (!strcmp(what, "loopnotes")) {        /* the notes in all the loops */
        int l, i;
        g = 0;
        for (l = 0; l < EN_NLOOP; l++)
            for (i = 0; i < EN_LOOP_MAX; i++)
                g += en_loop_note[l][i] >= 0;
    } else if (!strcmp(what, "flocknotes"))     /* Murmuration: notes the flock has sung */
        g = (int)en_flock_notes;
    else if (!strcmp(what, "flockpcs"))           /* since the pool changed: the notes the flock sang (bit i: root + i) */
        g = (int)en_flock_pcs;
    else if (!strcmp(what, "flockoff"))           /* since the pool changed: notes sung outside the pool */
        g = (int)en_flock_off;
    else if (!strcmp(what, "flockclock"))         /* on a MIDI clock: the pulse in the flock's bar + 1; 0 own tempo */
        g = en_flock_clock;
    else if (!strcmp(what, "flocktpb"))           /* the flock's bar, ms */
        g = en_flock_tpb;
    else if (!strcmp(what, "moodidx"))            /* the Mood link: the bells' brightness, % of as set */
        g = (int)(en_mood_idx * 100.0f + 0.5f);
    else if (!strcmp(what, "pulserest"))          /* the pulse sitting a few bars out */
        g = en_pulse_rest;
    else if (!strcmp(what, "wingbeats"))          /* the flock's soft percussion, hits since start */
        g = (int)en_wingbeats;
    else if (!strcmp(what, "groundbass"))         /* 1: Ground on and the bass on the motif's note */
        g = en_ground && en_bass_pc == en_ground - 1;
    else if (!strcmp(what, "ground"))             /* Ground: the bass on the motif's note (pitch class + 1), 0 the chord's */
        g = en_ground;
    else if (!strcmp(what, "bassnote"))           /* the bass's pitch class */
        g = en_bass_pc;
    else if (!strcmp(what, "scatters"))           /* scatters since start */
        g = (int)en_flock_scatters;
    else if (!strcmp(what, "held"))               /* the motif held (REC) */
        g = en_held;
    else if (!strcmp(what, "flockseed"))          /* the seed the flock grew from (the preset's) */
        g = (int)en_flock_seed;
    else if (!strcmp(what, "flockstate"))         /* 0 Wander, 1 Flock, 2 Motif, 3 Scatter */
        g = en_flock_state;
    else if (!strcmp(what, "birds")) {            /* birds in the sky */
        int i;
        g = 0;
        for (i = 0; i < EN_NBIRD; i++)
            g += (en_bird_kind[i] & 0x7F) != EN_BIRD_NONE;
    } else if (!strncmp(what, "par", 3))          /* parN: parameter N (amb.h P_*) */
        g = proj.par[atoi(what + 3)];
    else
        return 0;
    *got = g;
    return 1;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)b, (void)c, (void)d;
    if (!strcmp(cmd, "battery")) {               /* battery N: plat_battery as N (-1..4), "battery off" its own */
        batt_host = (int8_t)(strcmp(a, "off") ? atoi(a) : -2);
        return 1;
    }
    if (!strcmp(cmd, "storev5") || !strcmp(cmd, "storev6")) {   /* storev5 T / storev6 T: a format-5 project (AMB-1's
                                                 * pieces) or 6 (the presets before Mood), Tune T, lights Keys */
        static uint8_t o[sizeof(project_t)];
        const uint32_t fmt = cmd[6] == '6' ? 6u : 5u, n = fmt == 6u ? P_MOOD : P_SEED, magic = PROJ_MAGIC;
        uint32_t at;
        int i, k;
        int16_t v;
        memset(o, 0, sizeof o);
        memcpy(o, &magic, 4);
        memcpy(o + 4, &fmt, 4);
        for (k = 0; k < (int)n; k++) {
            v = k == P_TUNE ? (int16_t)atoi(a) : proj.par[k];
            memcpy(o + 8 + 2 * k, &v, 2);
        }
        memcpy(o + 8 + 2 * n, &proj.pool, 2);
        o[10 + 2 * n] = 2;
        o[11 + 2 * n] = proj.piece;
        for (i = 0; i < NPIECES; i++) {
            at = 14 + 2 * n + (uint32_t)i * (2 * n + 2);
            for (k = 0; k < (int)n; k++)
                memcpy(o + at + 2 * k, &proj.slot[i].par[k], 2);
            memcpy(o + at + 2 * n, &proj.slot[i].pool, 2);
        }
        plat_store_save(OBJ_PROJ, o, 14 + 2 * n + NPIECES * (2 * n + 2) + 16);
        return 1;
    }
    return 0;
}

void app_host_reboot(void) { memset(&proj, 0, sizeof proj); }

void app_speak_dump(void) { speak_dump(); }
