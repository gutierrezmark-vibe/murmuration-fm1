/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* AMB-1 UI: the panel and the screen. Part of the unity build (after gfx.c and project.c); the host
 * simulator includes it too. Murmuration's panel (plan/game-plan.md, decision 4):
 *
 *   keys           the scale: each key adds or removes its note from the pool (the root stays); the flock sings
 *                  exactly the pool's notes
 *   PLAY           the flock sings / rests          EDIT  the next chord (the pad's), on the bar
 *   REC            hold the motif: the flock keeps its tune (again: let go)   HOME + REC  FREEZE (AMB-1's)
 *   SCL            the next scale (AMB-1's modes)   OCT- / OCT+   the bells' octave
 *   SELECT         Harmony; with HOME held, the tempo
 *   ALGORITHM      Birds (how many)                 PRESETS  the preset (Root is on the Setup page)
 *   GLO + KNOB 1   Altitude
 *   HOME ENV ARP LFO SEQ FX GLO   the pages: Sky, Pad, Birds, Bass, Pulse, Space, Setup; HOME again: Tide
 *   FX held        Scatter! (a tap: the Space page)
 *   KNOB 1-4       the page's four values
 *   SAVE           saves (it also saves by itself a few seconds after a change, while resting);
 *                  held 1.5 s: the preset back to its recipe */
#include "fastmath.h"

/* the pages, one a layer (a button each) */
/* Murmuration: the Garden's knobs steer the flock (Sky); Bells is the Birds page; Tide (HOME on the Sky page)
 * keeps AMB-1's Evolve, Motion, Drift and the bells' tone */
enum { V_GARDEN, V_PAD, V_BELLS, V_BASS, V_PULSE, V_TIDE, V_SPACE, V_SETUP, NVIEWS };
static const char *const VIEW_NAME[NVIEWS] = {"Sky", "Pad", "Birds", "Bass", "Pulse", "Tide", "Space", "Setup"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_ARP, B_LFO, B_SEQ, NB, B_FX, B_GLO};   /* NB: HOME again */
/* the four knobs of each page: a parameter, or one of these; and what the knob is called there */
enum { K_LEDS = 100, K_CPU, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_SETTLE, P_SLIP, P_GROW, P_WIND},
    {P_PAD, P_SWELL, P_BRIGHT, P_PADTONE},
    {P_BELLS, P_BIRDS, P_ALT, P_MOOD},
    {P_BASS, P_BASSOCT, P_GLIDE, P_FIFTH},
    {P_PULSE, P_HITS, P_SWING, P_HATS},
    {P_EVOLVE, P_MOTION, P_DRIFT, P_BTONE},
    {P_ECHO, P_ETIME, P_REVERB, P_SIZE},
    {P_ROOT, P_TUNE, P_MIDI, K_LEDS},
};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Settle", "Slip", "Grow", "Wind"},
    {"Level", "Swell", "Bright", "Colour"},
    {"Level", "Birds", "Altitude", "Mood"},
    {"Level", "Octave", "Glide", "Fifth"},
    {"Level", "Hits", "Swing", "Hats"},
    {"Evolve", "Motion", "Drift", "Bell tone"},
    {"Echo", "Echo time", "Reverb", "Size"},
    {"Root", "Tune", "MIDI out", "Lights"},
};

/* the screen's colours: Murmuration's night (ui/design-concept.md Part 2), as 0xRRGGBB so they can cross-fade;
 * c565() makes them the panel's. The night's neutrals, then each flock state's mood: primary, secondary,
 * highlight and the sky's glow; and the note spectrum (a pitch class, a colour) */
#define N0 (0x04u << 16 | 0x050Du)     /* night-0: the deepest, the header, the top of the sky (written so the
                                        * build's register-address check does not take it for one) */
#define N1 0x070A1Au                   /* night-1: the knob strip */
#define N2 0x0E1330u                   /* night-2: raised panels (the knob being turned, cards) */
#define HAIR 0x252C4Cu                 /* hairlines: rules, tracks, empty steps */
#define HAIR2 0x3A4370u                /* a brighter hairline: a card's edge */
#define TX1 0xEEF2FFu                  /* text */
#define TX2 0xA3AED3u                  /* secondary text: labels */
#define TX3 0x6B769Cu                  /* hints only */
#define DAWN 0xFAC478u                 /* the dawn line */
enum { M_P, M_S, M_H, M_G };
static const uint32_t MOOD[4][4] = {
    {0x4FA3FFu, 0x2B4BD8u, 0x9BE7FFu, 0x0B1A4Au},   /* Wander: drift blue, deep tide, mist */
    {0x2EF2B5u, 0x9B5CFFu, 0xFF5FD2u, 0x16123Fu},   /* Flock: aurora teal, violet, pink */
    {0xFFD66Bu, 0xFFB13Bu, 0xFFF6DCu, 0x1E1630u},   /* Motif: star gold, halo amber, star white */
    {0xFF6A3Du, 0xFF2E63u, 0xFFE45Cu, 0x2A0E1Eu},   /* Scatter: ember, spark red, flash yellow */
};
static const uint32_t NOTE_RGB[12] = {0xFF5A6Eu, 0xFF7A45u, 0xFFA234u, 0xFFC93Cu, 0xE4EA4Au, 0x9BE15Du,
                                      0x3FD98Au, 0x2EDCC8u, 0x3BB8FFu, 0x5B8CFFu, 0x8E6BFFu, 0xD45CFFu};
#define C565(c) ((uint16_t)(((c) >> 8 & 0xF800u) | ((c) >> 5 & 0x07E0u) | ((c) >> 3 & 0x1Fu)))   /* (a constant) */
static uint16_t c565(uint32_t c) { return C565(c); }
static uint32_t mix24(uint32_t a, uint32_t b, uint32_t t)   /* t 0..256: a -> b */
{
    uint32_t r = ((a >> 16 & 255u) * (256u - t) + (b >> 16 & 255u) * t) >> 8;
    uint32_t g = ((a >> 8 & 255u) * (256u - t) + (b >> 8 & 255u) * t) >> 8;
    uint32_t bl = ((a & 255u) * (256u - t) + (b & 255u) * t) >> 8;
    return r << 16 | g << 8 | bl;
}
/* AMB-1's names for the colours, on the night */
#define K_BG C565(N0)
#define K_PANEL C565(N2)
#define K_LINE C565(HAIR)
#define K_DIM C565(TX3)
#define K_TEXT C565(TX1)
#define K_ACC C565(0x9BE7FFu)
#define K_BELL C565(0x4FA3FFu)
#define K_BELL_T C565(0x2B4BD8u)
#define K_PAD C565(0x2EF2B5u)
#define K_PAD_T C565(HAIR2)
#define K_PULSE C565(TX2)
#define K_PULSE_T C565(HAIR2)
#define K_BASS C565(0xFFD66Bu)
#define K_BASS_T C565(HAIR2)
#define K_FROST C565(0x9BE7FFu)
#define K_FROST_T C565(HAIR2)

static struct {
    uint8_t view;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];               /* detents in the current quick run, per knob (accel) */
    uint32_t down_t[NB];               /* when each button went down */
    uint32_t turn_t;                   /* the last knob turn */
    uint8_t help;                      /* a button's card is up: the button + 1 */
    uint8_t reset_done;                /* SAVE held: the piece went back to its recipe this hold */
    uint8_t dirty;                     /* the project changed since the last save */
    uint32_t act_t, saved_t;
    char msg[2][24];
    uint32_t msg_until;
    int8_t touched;                    /* the knob turned last (0..3), shown bright for a moment */
    uint32_t touch_until;
    uint32_t frame;
    uint32_t sig[3];                   /* what each band shows: redrawn when it changes */
} ui;

/* the screen reader (announce.c; speak() below): a message went to it this frame, so speak() leaves what it
 * changed be; and the transport as last said (PLAY says its own: the engine takes it a block later) */
static uint8_t sp_said;
static struct {
    uint8_t playing;
    uint32_t play_t;                   /* when PLAY (or the start) set it: the engine catches up within ms */
} sp_tp;
static void sp_piece(void);
static void msg_text(const char *a, const char *b, char *t)   /* the message as a reader gets it: "a b" */
{
    uint32_t i, k = 0;
    for (i = 0; i < 23u && a && a[i]; i++)
        t[k++] = a[i];
    if (b && b[0])
        t[k++] = ' ';
    for (i = 0; i < 23u && b && b[i]; i++)
        t[k++] = b[i];
    while (k && t[k - 1] == '.')               /* "UPDATE MODE IN 3..": the dots are for the eye */
        k--;
    t[k] = 0;
}
/* a message for a moment in the header; flags: how a screen reader gets it (0: the caller tells it) */
static void say_as(const char *a, const char *b, uint32_t flags)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    if (flags && ann_on()) {
        msg_text(a, b, t);
        ann_say(t, 0, flags);
        sp_said = 1;
    }
}
static void say(const char *a, const char *b) { say_as(a, b, ANN_NOW); }
/* something did not happen: a screen reader says it whole (what follows does not cut it off) */
static void warn(const char *a, const char *b) { say_as(a, b, ANN_NOW | ANN_KEEP); }
void ui_say(const char *a, const char *b) { say(a, b); }

static void itoa_u(uint32_t v, char *b)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void mark_dirty(void) { ui.dirty = 1; }
int ui_dirty(void) { return ui.dirty != 0; }

static int pool_count(uint32_t p)
{
    int n = 0, i;
    for (i = 0; i < 12; i++)
        n += (int)(p >> i & 1u);
    return n;
}
static uint32_t pool_abs(void)                 /* the pool as absolute pitch classes */
{
    uint32_t p = proj.pool, r = (uint32_t)proj.par[P_ROOT];
    return ((p << r) | (p >> (12u - r))) & 0xFFFu;
}
static const char *mode_name(void)
{
    return proj.pool == EN_MODE_POOL[proj.par[P_MODE]] ? EN_MODE_NAME[proj.par[P_MODE]] : "Custom";
}

/* ------------------------------------------------------------ values --- */
static int knob_get(int k)
{
    if (k < P_NPARAMS)
        return proj.par[k];
    if (k == K_LEDS)
        return proj.leds;
    if (k == K_CPU)
        return (int)plat_cpu_pct();
    return 0;
}
static void knob_range(int k, int *lo, int *hi)
{
    if (k < P_NPARAMS) {
        *lo = en_param_info(k)->lo;
        *hi = en_param_info(k)->hi;
    } else {
        *lo = 0;
        *hi = k == K_LEDS ? 2 : k == K_CPU ? 100 : 0;
    }
}
static const char *knob_name(int k)
{
    if (k < P_NPARAMS)
        return en_param_info(k)->name;
    return k == K_LEDS ? "Lights" : k == K_CPU ? "CPU" : "";
}
static void knob_text(int k, char *b)
{
    int v = knob_get(k);
    if (k < P_NPARAMS) {
        en_param_text(k, v, b);
    } else if (k == K_LEDS) {                    /* On: the keys, and the unlit buttons glow; Keys: no glow */
        const char *n = v == 2 ? "Keys" : v ? "On" : "Off";
        while ((*b++ = *n++))
            ;
    } else if (k == K_CPU) {
        itoa_u((uint32_t)v, b);
        while (*b)
            b++;
        *b++ = '%';
        *b = 0;
    } else {
        b[0] = 0;
    }
}

static void knob_set(int k, int v)
{
    int lo, hi;
    if (k == K_CPU || k == K_NONE)
        return;
    knob_range(k, &lo, &hi);
    v = v < lo ? lo : v > hi ? hi : v;
    if (v == knob_get(k))
        return;
    if (k < P_NPARAMS) {
        proj.par[k] = (int16_t)v;
        en_set(k, v);
    } else if (k == K_LEDS) {
        proj.leds = (uint8_t)v;
    }
    mark_dirty();
}

/* knob acceleration by speed (X0X's): a few clicks are one step each however quick, so small
 * corrections stay exact; a longer quick turn speeds up to 8 a detent, so half a turn sweeps 0-100.
 * Small ranges never accelerate. */
static uint8_t accel_off;              /* the host simulator's "spin": exact steps */
static int32_t accel(int role, int32_t s, int range)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a)
        return s;
    if (a > 1)
        dt /= a;                                      /* per detent */
    ui.enc_run[role] = (uint8_t)(dt < 60u ? (ui.enc_run[role] + a > 255u ? 255u : ui.enc_run[role] + a) : a);
    if (range <= 24 || accel_off || ui.enc_run[role] < 4u)
        return s;
    m = dt < 12u ? 8u : dt < 25u ? 5u : dt < 45u ? 3u : 1u;
    if (range < 100 && m > 3u)
        m = 3u;
    return s * (int32_t)m;
}

static void turn(int role, int k, int32_t e)
{
    int lo, hi;
    if (!e || k == K_NONE || k == K_CPU)
        return;
    knob_range(k, &lo, &hi);
    knob_set(k, knob_get(k) + accel(role, e, hi - lo));
}

/* ------------------------------------------------------------- the pool --- */
static void toggle_note(int pc)                 /* a key: its note in or out of the scale */
{
    int rel = (pc - proj.par[P_ROOT] + 12) % 12;
    uint32_t p = proj.pool ^ (1u << rel);
    if (rel == 0) {
        warn("THE ROOT STAYS", "(SETUP)");
        return;
    }
    if (pool_count(p) < 3) {
        warn("3 NOTES", "AT LEAST");
        return;
    }
    proj.pool = (uint16_t)p;
    en_pool(p);
    say(p >> rel & 1u ? "ADDED" : "REMOVED", EN_NOTE_NAME[pc]);
    mark_dirty();
}

static void set_mode(int m)
{
    m = (m % EN_NMODES + EN_NMODES) % EN_NMODES;
    proj.par[P_MODE] = (int16_t)m;
    proj.pool = EN_MODE_POOL[m];
    en_set(P_MODE, m);
    en_pool(proj.pool);
    say("SCALE", EN_MODE_NAME[m]);
    mark_dirty();
}

static void set_piece(int i)                    /* the piece playing kept as it is; piece i as it was left */
{
    project_piece(i);
    project_apply();
    en_seed(plat_ms());
    en_regrow();
    say_as("PRESET", piece_name(proj.piece), 0);
    sp_piece();                                  /* a screen reader: the piece with its key and tempo */
    mark_dirty();
}

/* ------------------------------------------------------------ buttons --- */
static void set_view(int v)
{
    ui.view = (uint8_t)v;
    ui.touched = -1;
}

static void button(int b)
{
    int v;
    if (b == B_HOME && (ui.view == V_GARDEN || ui.view == V_TIDE)) {   /* HOME on the Sky page: the Tide page */
        set_view(ui.view == V_GARDEN ? V_TIDE : V_GARDEN);
        return;
    }
    for (v = 0; v < NVIEWS; v++)                 /* a page's button: its page */
        if (VIEW_BTN[v] == b) {
            set_view(v);
            return;
        }
    switch (b) {
    case B_EDIT:
        en_next();
        say("NEXT CHORD", en_playing ? "ON THE BAR" : 0);
        break;
    case B_SEL:                                  /* SCL: the next scale */
        set_mode(proj.par[P_MODE] + 1);
        break;
    case B_PLAY:
        sp_tp.playing = !en_playing;
        sp_tp.play_t = plat_ms();
        if (en_playing) {
            en_play(0);
            say("RESTING", 0);
        } else {
            en_seed(plat_ms());
            en_play(1);
            say("GROWING", 0);
        }
        break;
    case B_REC:
        if (ui.btn >> B_HOME & 1u) {             /* HOME + REC: AMB-1's freeze (the chord holds, the reverb rings on) */
            ui.btn_used |= 1u << B_HOME;
            say("FREEZE", en_frozen ? "OFF" : "ON");
            en_freeze(!en_frozen);               /* the engine takes it at its next block */
        } else {                                 /* hold the motif: the flock keeps its tune */
            say("MOTIF", en_held ? "LET GO" : "HELD");
            en_hold(!en_held);
        }
        break;
    case B_OCTDN: case B_OCTUP:
        knob_set(P_BOCT, proj.par[P_BOCT] + (b == B_OCTUP ? 1 : -1));
        {
            char t[8];
            en_param_text(P_BOCT, proj.par[P_BOCT], t);
            say("BELL OCTAVE", t);
        }
        break;
    case B_SAVE:
        if (project_save() == 0) {
            ui.dirty = 0;
            say("SAVED", 0);
        } else {
            warn("NOT SAVED", "FLASH ERROR");
        }
        break;
    default: break;
    }
}

/* MIDI in (USB and the TRS jack): channel 1 notes add or remove their note from the scale; clock and
 * start / stop drive the grid */
static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t st = (pkt >> 8) & 0xFFu, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == 0xF8u || st == 0xFAu || st == 0xFBu || st == 0xFCu)
            en_clock(st == 0xF8u ? EN_CLK_TICK : st == 0xFAu ? EN_CLK_START : st == 0xFBu ? EN_CLK_CONTINUE : EN_CLK_STOP);
        else if (st == 0x90u && v)
            toggle_note((int)(n % 12u));
    }
}

/* HELP CARDS (X0X's): hold one button alone for HELP_HOLD and a card says what it does. A key, a
 * turn or another button puts it away; letting go after its card does nothing else. PLAY acts on
 * its press: it has no card. */
#define HELP_HOLD 900u
#define RESET_HOLD 1500u
#define SCATTER_HOLD 450u                      /* FX held this long: Scatter (before its help card) */
static void help_tick(uint32_t btn, uint32_t keys)
{
    uint32_t now = plat_ms();
    int i;
    if (ui.help) {
        uint32_t m = 1u << (ui.help - 1);
        if (btn != m || keys || (int32_t)(ui.turn_t - ui.down_t[ui.help - 1]) > 0)
            ui.help = 0;
        return;
    }
    if (!btn || (btn & (btn - 1u)) || keys)
        return;
    for (i = 0; i < NB; i++)
        if (btn == 1u << i && i != B_PLAY && !(ui.btn_used & btn) && now - ui.down_t[i] >= HELP_HOLD &&
            (int32_t)(ui.turn_t - ui.down_t[i]) <= 0) {
            ui.help = (uint8_t)(i + 1);
            ui.btn_used |= btn;                  /* its release now does nothing */
        }
}

static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), ch, i;
    int32_t e;
    ch = btn ^ ui.btn;
    ui.btn = btn;
    for (i = 0; i < NB; i++) {
        uint32_t m = 1u << i;
        if (!(ch & m))
            continue;
        if (btn & m) {
            ui.btn_used &= ~m;
            ui.down_t[i] = plat_ms();
            if (i == B_SAVE)
                ui.reset_done = 0;
            if (i == B_PLAY)                   /* transport on the press */
                button((int)i);
        } else if (!(ui.btn_used & m) && i != B_PLAY) {
            button((int)i);
        }
    }
    ch = keys ^ ui.keys;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if ((ch & keys) >> i & 1u)
            toggle_note((int)((5u + i) % 12u));  /* key 0 is F3 */
    if (btn || keys || ch)
        ui.act_t = plat_ms();
    midi_in();
    if ((e = plat_enc(EN_SELECT)) != 0) {        /* SELECT: Harmony; with HOME held, the tempo */
        char t[8];
        if (btn >> B_HOME & 1u) {
            turn(EN_SELECT, P_TEMPO, e);
            ui.btn_used |= 1u << B_HOME;
            itoa_u((uint32_t)proj.par[P_TEMPO], t);
            say("TEMPO", t);
        } else {
            turn(EN_SELECT, P_HARMONY, e);
            itoa_u((uint32_t)proj.par[P_HARMONY], t);
            say("HARMONY", t);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {          /* ALGORITHM: the Birds */
        char t[8];
        knob_set(P_BIRDS, proj.par[P_BIRDS] + (e > 0 ? 1 : -1));
        itoa_u((uint32_t)proj.par[P_BIRDS], t);
        say("BIRDS", t);
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_piece(proj.piece + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_FX & 1u) && !(ui.btn_used >> B_FX & 1u) && plat_ms() - ui.down_t[B_FX] > SCATTER_HOLD) {
        ui.btn_used |= 1u << B_FX;             /* held: a gust scatters the flock (its release opens no page) */
        if (en_held) {
            warn("MOTIF HELD", "REC LETS GO");  /* a held motif does not scatter */
        } else {
            en_scatter();
            say("SCATTER", 0);
        }
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done && plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                     /* held: the preset back to its recipe (not saved) */
        ui.btn_used |= 1u << B_SAVE;
        ui.help = 0;
        project_piece_reset();
        project_apply();
        en_regrow();
        say("RESET", piece_name(proj.piece));
        mark_dirty();
    }
    for (i = 0; i < 4; i++)
        if ((e = plat_enc(EN_K1 + (int)i)) != 0) {
            if (i == 0 && (btn >> B_GLO & 1u)) {  /* GLO held + KNOB 1: Altitude (GLO's release opens no page) */
                char t[8];
                ui.btn_used |= 1u << B_GLO;
                turn(EN_K1, P_ALT, e);
                itoa_u((uint32_t)proj.par[P_ALT], t);
                say("ALTITUDE", t);
                ui.act_t = ui.turn_t = plat_ms();
                continue;
            }
            turn(EN_K1 + (int)i, VIEW_KNOB[ui.view][i], e);
            ui.touched = (int8_t)i;
            ui.touch_until = plat_ms() + 1200u;
            ui.act_t = ui.turn_t = plat_ms();
        }
    help_tick(btn, keys);
}

/* ------------------------------------------------------------- screen --- */
/* Murmuration's night (ui/design-concept.md Parts 2 and 5), in three bands, each redrawn only when what it shows
 * changes: the header (24 px: MURMUR in the mood's colour, the tempo, the state's badge, the battery), the sky
 * (144: the birds on the mood's night, the scale's lines, the dawn line, the constellation; under it the motif's
 * steps and how locked it is; a knob's pop-up over it) and the knob strip (72) */
#define HDR_H 24
#define MAIN_Y 24
#define MAIN_H 144
#define KNB_Y 168
#define KNB_H 72

static uint32_t hash(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

/* a rectangle with rounded corners (radius r, up to 6) */
static void cv_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    static const uint8_t IN[7][6] = {{0}, {1}, {1, 0}, {2, 1, 0}, {2, 1, 0, 0}, {3, 2, 1, 0, 0}, {4, 2, 1, 1, 0, 0}};
    int32_t j;
    if (r > 6)
        r = 6;
    if (r > h / 2)
        r = h / 2;
    cv_rect(x, y + r, w, h - 2 * r, c);
    for (j = 0; j < r; j++) {
        int32_t d = IN[r][j];
        cv_rect(x + d, y + j, w - 2 * d, 1, c);
        cv_rect(x + d, y + h - 1 - j, w - 2 * d, 1, c);
    }
}

static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(cx - text_w(f, s) / 2, y, f, s, c);
}

/* anti-aliased drawing (X0X's): a pixel blended over the canvas, a disc, and a knob's ring */
static void px_blend(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint16_t *q;
    uint32_t bg;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    q = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    if (a >= 16u) {
        *q = swap16(c);
        return;
    }
    bg = swap16(*q);
    *q = swap16((uint32_t)(((((c >> 11) * a + (bg >> 11) * (16u - a)) >> 4) << 11) |
                           (((((c >> 5) & 63u) * a + ((bg >> 5) & 63u) * (16u - a)) >> 4) << 5) |
                           (((c & 31u) * a + (bg & 31u) * (16u - a)) >> 4)));
}

/* light: c times a (0..255) added to the pixel (glows, trails, lines on the night) */
static void px_add(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint16_t *q;
    uint32_t bg, r, g, b;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    q = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    bg = swap16(*q);
    r = (bg >> 11) + (((uint32_t)(c >> 11) * a + 128u) >> 8);
    g = ((bg >> 5) & 63u) + (((uint32_t)((c >> 5) & 63u) * a + 128u) >> 8);
    b = (bg & 31u) + (((uint32_t)(c & 31u) * a + 128u) >> 8);
    *q = swap16((r > 31u ? 31u : r) << 11 | (g > 63u ? 63u : g) << 5 | (b > 31u ? 31u : b));
}

static void rect_add(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c, uint32_t a)
{
    int32_t i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            px_add(x + i, y + j, c, a);
}

/* a box of the canvas darkened to k/16 (under a card or the pop-up: the sky still shows through) */
static void rect_dim(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t k)
{
    int32_t i, j;
    for (j = y; j < y + h; j++) {
        int32_t yy = j + cv_oy;
        if (yy < cv_y0 || yy >= cv_y1)
            continue;
        for (i = x < 0 ? 0 : x; i < x + w && i < (int32_t)cv_w; i++) {
            uint16_t *q = &cv_px[(uint32_t)yy * cv_w + (uint32_t)i];
            uint32_t c = swap16(*q);
            *q = swap16(((c >> 11) * k >> 4) << 11 | ((((c >> 5) & 63u) * k) >> 4) << 5 | ((c & 31u) * k >> 4));
        }
    }
}

/* a soft glow of radius r: c times a, falling off as (1 - d^2/r^2)^2 */
static const uint8_t FALL[33] = {255, 239, 224, 209, 195, 182, 168, 156, 143, 132, 121, 110, 100, 90, 81, 72, 64,
                                 56, 49, 42, 36, 30, 25, 20, 16, 12, 9, 6, 4, 2, 1, 0, 0};
static void glow(int32_t cx, int32_t cy, int32_t r, uint16_t c, uint32_t a)
{
    int32_t dx, dy, inv;
    if (r < 1 || !a)
        return;
    inv = (32 << 10) / (r * r);
    for (dy = -r; dy <= r; dy++)
        for (dx = -r; dx <= r; dx++) {
            int32_t u = ((dx * dx + dy * dy) * inv) >> 10;
            if (u < 32)
                px_add(cx + dx, cy + dy, c, a * FALL[u] >> 8);
        }
}

/* a line of light, anti-aliased (Wu's: each step lights the two pixels it passes between) */
static void line_add(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, uint32_t a)
{
    int32_t dx = x1 - x0, dy = y1 - y0, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy, n, i;
    if (adx >= ady) {
        n = adx;
        if (!n) {
            px_add(x0, y0, c, a);
            return;
        }
        for (i = 0; i <= n; i++) {
            int32_t x = x0 + (dx < 0 ? -i : i), yf = (y0 << 8) + dy * i * 256 / n, f = yf & 255;
            px_add(x, yf >> 8, c, a * (uint32_t)(256 - f) >> 8);
            px_add(x, (yf >> 8) + 1, c, a * (uint32_t)f >> 8);
        }
    } else {
        n = ady;
        for (i = 0; i <= n; i++) {
            int32_t y = y0 + (dy < 0 ? -i : i), xf = (x0 << 8) + dx * i * 256 / n, f = xf & 255;
            px_add(xf >> 8, y, c, a * (uint32_t)(256 - f) >> 8);
            px_add((xf >> 8) + 1, y, c, a * (uint32_t)f >> 8);
        }
    }
}

/* a ring of light of radius r (a note's ripple): the midpoint circle */
static void ring_add(int32_t cx, int32_t cy, int32_t r, uint16_t c, uint32_t a)
{
    int32_t x = r, y = 0, e = 1 - r;
    while (x >= y) {
        px_add(cx + x, cy + y, c, a); px_add(cx - x, cy + y, c, a);
        px_add(cx + x, cy - y, c, a); px_add(cx - x, cy - y, c, a);
        if (x != y) {
            px_add(cx + y, cy + x, c, a); px_add(cx - y, cy + x, c, a);
            px_add(cx + y, cy - x, c, a); px_add(cx - y, cy - x, c, a);
        }
        y++;
        if (e < 0) {
            e += 2 * y + 1;
        } else {
            x--;
            e += 2 * (y - x) + 1;
        }
    }
}

static void disc(float cx, float cy, float r, uint16_t c)
{
    int32_t x0 = (int32_t)fm_floorf(cx - r - 1.0f), x1 = (int32_t)(cx + r + 1.0f);
    int32_t y0 = (int32_t)fm_floorf(cy - r - 1.0f), y1 = (int32_t)(cy + r + 1.0f), x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = fm_sqrtf(dx * dx + dy * dy);
            px_blend(x, y, c, (uint32_t)(fm_clampf(r - d + 0.5f, 0.0f, 1.0f) * 16.0f + 0.5f));
        }
}

/* atan2 in turns, 0..1 from +x going clockwise on screen (y down) */
static float turns(float y, float x)
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), a = ax < ay ? ax / (ay + 1e-9f) : ay / (ax + 1e-9f), s = a * a, r;
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;   /* atan on [0, 1] */
    if (ay > ax)
        r = 1.57079637f - r;
    if (x < 0.0f)
        r = FM_PI - r;
    if (y < 0.0f)
        r = FM_TWO_PI - r;
    return r * (1.0f / FM_TWO_PI);
}

/* a knob: a 270-degree track from 7:30 to 4:30, anti-aliased, round ends; the value filled from
 * the start (or from the top, for a centred value) and a round handle */
static void arc(int32_t cx, int32_t cy, int32_t r, float v, uint16_t track, uint16_t fill, uint16_t bg, int bipolar)
{
    const float th = 3.4f, a0 = 0.375f, sweep = 0.75f;
    float ro = (float)r, ri = ro - th, rm = ro - th * 0.5f, fx = (float)cx + 0.5f, fy = (float)cy + 0.5f, lo, hi;
    int32_t x, y;
    v = fm_clampf(v, 0.0f, 1.0f);
    lo = bipolar ? (v < 0.5f ? v : 0.5f) : 0.0f;
    hi = bipolar ? (v < 0.5f ? 0.5f : v) : v;
    for (y = -r - 1; y <= r + 1; y++)
        for (x = -r - 1; x <= r + 1; x++) {
            float dx = (float)x, dy = (float)y, d = fm_sqrtf(dx * dx + dy * dy), t, a;
            a = fm_clampf(ro + 0.5f - d, 0.0f, 1.0f) * fm_clampf(d - ri + 0.5f, 0.0f, 1.0f);
            if (a <= 0.0f)
                continue;
            t = turns(dy, dx) - a0;
            if (t < 0.0f)
                t += 1.0f;
            t /= sweep;
            if (t > 1.0f)
                continue;
            px_blend(cx + x, cy + y, (t >= lo && t <= hi) ? fill : track, (uint32_t)(a * 16.0f + 0.5f));
        }
    {
        float e0 = a0 * FM_TWO_PI, e1 = (a0 + sweep) * FM_TWO_PI, ev = (a0 + sweep * v) * FM_TWO_PI;
        float el = (a0 + sweep * lo) * FM_TWO_PI;
        disc(fx + fm_cosf(e0) * rm - 0.5f, fy + fm_sinf(e0) * rm - 0.5f, th * 0.5f, lo <= 0.0f && hi > 0.0f ? fill : track);
        disc(fx + fm_cosf(e1) * rm - 0.5f, fy + fm_sinf(e1) * rm - 0.5f, th * 0.5f, hi >= 1.0f ? fill : track);
        if (hi > lo)
            disc(fx + fm_cosf(el) * rm - 0.5f, fy + fm_sinf(el) * rm - 0.5f, th * 0.5f, fill);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 1.3f, bg);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 0.6f, fill);
    }
}

static void caps(char *d, const char *s, int n)  /* s in capitals, at most n - 1 characters */
{
    int i;
    for (i = 0; i < n - 1 && s[i]; i++)
        d[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    d[i] = 0;
}

/* ---------------------------------------------------------------- the mood --- */
/* the four moods cross-fade over about 1.5 s when the flock's state changes: each mood's share of the screen
 * eases toward the state (a sky frame at a time, 20 a second), and the colours are the shares' blend */
static struct {
    uint16_t w[4];                     /* each mood's share, 0..256 */
    uint32_t c[4];                     /* M_P, M_S, M_H, M_G now */
    uint8_t st;                        /* the state it eases toward */
} mood;

static void mood_tick(void)
{
    uint32_t sum = 0, i, k;
    mood.st = en_flock_state & 3u;
    for (i = 0; i < 4u; i++) {
        int32_t t = i == mood.st ? 256 : 0, d = t - (int32_t)mood.w[i];
        mood.w[i] = (uint16_t)(d > -10 && d < 10 ? t : (int32_t)mood.w[i] + d / 7);
        sum += mood.w[i];
    }
    for (k = 0; k < 4u; k++) {
        uint32_t r = 0, g = 0, b = 0;
        for (i = 0; i < 4u; i++) {
            uint32_t c = MOOD[i][k];
            r += (c >> 16 & 255u) * mood.w[i];
            g += (c >> 8 & 255u) * mood.w[i];
            b += (c & 255u) * mood.w[i];
        }
        mood.c[k] = (r / sum) << 16 | (g / sum) << 8 | (b / sum);
    }
}
static uint32_t mood_sig(void) { return (uint32_t)mood.w[0] | (uint32_t)mood.w[1] << 9 | (uint32_t)mood.w[2] << 18 | (uint32_t)mood.st << 30; }

/* -------------------------------------------------------------- the header --- */
/* the battery (plat_battery): 0 (low) .. 3 bars, 4 a USB host powers the FM-1, -1 not read yet. The
 * simulator's "battery N" (host.c) stands in for it */
#ifdef PLAT_HOST
static int8_t batt_host = -2;                  /* -2: plat_battery's */
static int batt(void) { return batt_host > -2 ? batt_host : plat_battery(); }
#else
#define batt() plat_battery()
#endif
#define BATT_W 20                              /* the body 18 wide and its nub */
/* lying down at the header's right: three bars, ember at one or none; a bolt instead on USB power; nothing until
 * it is read */
static void draw_batt(int32_t x, int b)
{
    static const int8_t BOLT[7][2] = {{10, 2}, {9, 2}, {8, 2}, {7, 5}, {9, 2}, {8, 2}, {7, 2}};
    uint16_t c = b <= 1 ? c565(MOOD[3][M_P]) : c565(TX3);
    int i;
    cv_round(x, 7, 18, 10, 2, c);
    cv_rect(x + 1, 8, 16, 8, c565(N0));
    cv_rect(x + 18, 10, 2, 4, c);
    if (b == 4) {
        for (i = 0; i < 7; i++)
            cv_rect(x + BOLT[i][0], 8 + i, BOLT[i][1], 1, c565(TX1));
        return;
    }
    for (i = 0; i < b && i < 3; i++)
        cv_rect(x + 2 + i * 5, 9, 4, 6, b <= 1 ? c565(MOOD[3][M_P]) : c565(TX2));
}
static const char *batt_words(int b)
{
    static const char *const W[5] = {"Battery low", "Battery one third", "Battery two thirds", "Battery full",
                                     "On USB power"};
    return b >= 0 && b <= 4 ? W[b] : 0;
}

/* each state's sign, 7 x 7 (so colour is never the only clue): Wander an open circle, Flock three dots, Motif a
 * star, Scatter a burst */
static const uint8_t SIGN[4][7] = {
    {0x1C, 0x22, 0x41, 0x41, 0x41, 0x22, 0x1C},
    {0x18, 0x18, 0x00, 0x00, 0x66, 0x66, 0x00},
    {0x08, 0x08, 0x1C, 0x7F, 0x1C, 0x08, 0x08},
    {0x49, 0x22, 0x00, 0x63, 0x00, 0x22, 0x49},
};
static void sign(int32_t x, int32_t y, int st, uint16_t c)
{
    int i, j;
    for (j = 0; j < 7; j++)
        for (i = 0; i < 7; i++)
            if (SIGN[st][j] >> (6 - i) & 1u)
                cv_rect(x + i, y + j, 1, 1, c);
}

/* the header: the swirl and MURMUR in the mood's colour, the tempo with a beat light (a play triangle while
 * resting), on Setup the audio load; on the right the state's badge, a dot while something is unsaved, the
 * battery. Messages take its place for a moment. */
static void draw_header(void)
{
    char t[24];
    int msg = plat_ms() < ui.msg_until, st = mood.st;
    uint32_t h = hash(hash(hash(2166136261u, proj.piece | (uint32_t)proj.par[P_ROOT] << 8 | (uint32_t)proj.pool << 12),
                           en_playing | ui.dirty << 4 | (uint32_t)msg << 5 | (uint32_t)en_ext << 6 | (uint32_t)proj.par[P_MODE] << 8 |
                               (uint32_t)(ui.view == V_SETUP) << 12),
                      (uint32_t)proj.par[P_TEMPO] | (ui.view == V_SETUP ? plat_cpu_pct() << 8 : 0u) |
                          (uint32_t)(batt() + 1) << 24);
    h = hash(h, mood.c[M_P] ^ (uint32_t)st << 24);
    if (msg)
        h = hash(hash(h, (uint32_t)ui.msg[0][0] << 8 | ui.msg[0][1]), ui.msg_until);
    if (en_playing)
        h = hash(h, (en_bars / 4u) & 1u);
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    cv_begin(240, HDR_H, c565(N0));
    if (msg) {
        int32_t x = cv_text(8, 4, &FONT_B, ui.msg[0], c565(TX1));
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], c565(mood.c[M_H]));
    } else {
        static const char *const SNAME[4] = {"WANDER", "FLOCK", "MOTIF", "SCATTER"};
        uint16_t p = c565(mood.c[M_P]);
        int32_t x, xl, w, i;
        {   /* the swirl: seven dots along a spiral, the largest first */
            static const int8_t SW[7][2] = {{0, 0}, {4, -3}, {7, 1}, {5, 6}, {0, 7}, {-4, 4}, {-5, -1}};
            static const uint8_t SR[7] = {22, 18, 15, 13, 11, 9, 8};   /* radius, tenths */
            for (i = 0; i < 7; i++) {
                uint32_t c = i % 3 == 0 ? mood.c[M_P] : i % 3 == 1 ? mood.c[M_H] : mood.c[M_S];
                disc(13.0f + (float)SW[i][0] * 0.9f, 11.0f + (float)SW[i][1] * 0.9f, (float)SR[i] * 0.1f, c565(c));
            }
        }
        {   /* MURMUR, letter-spaced */
            static const char MW[] = "MURMUR";
            x = 24;
            for (i = 0; MW[i]; i++) {
                char ch[2] = {MW[i], 0};
                x = cv_text(x, 4, &FONT_B, ch, p) + 1;
            }
        }
        if (en_ext) {
            t[0] = 'E';
            t[1] = 'X';
            t[2] = 'T';
            t[3] = 0;
        } else {
            itoa_u((uint32_t)proj.par[P_TEMPO], t);
        }
        x += 9;
        if (en_playing) {                          /* a beat light */
            int on = ((en_bars / 4u) & 1u) == 0u;
            cv_round(x, 10, 4, 4, 2, on ? p : c565(mix24(N0, mood.c[M_P], 90)));
        } else {
            int32_t j;                             /* resting: a play triangle */
            for (j = 0; j < 4; j++)
                cv_rect(x + j, 8 + j, 1, 8 - 2 * j, c565(TX3));
        }
        x = cv_text(x + 8, 4, &FONT_S, t, en_playing ? c565(TX1) : c565(TX3));
        if (ui.view == V_SETUP) {                  /* Setup: the audio load too */
            char c[12] = "CPU ";
            itoa_u(plat_cpu_pct(), c + 4);
            x = cv_text(x + 6, 7, &FONT_T, c, c565(TX2));
        } else if (!en_ext) {
            x = cv_text(x + 3, 7, &FONT_T, "BPM", c565(TX3));
        }
        xl = x + 3;                                /* the left side ends here */
        x = 232;
        if (batt() >= 0) {
            x -= BATT_W;
            draw_batt(x, batt());
            x -= 3;
        }
        if (ui.dirty) {                            /* unsaved */
            cv_round(x - 4, 10, 4, 4, 2, c565(TX2));
            x -= 6;
        }
        w = 6 + 7 + 4 + text_w(&FONT_XS, SNAME[st]) + 6;   /* the state's badge; only its sign where it is tight */
        if (x - w < xl)
            w = 6 + 7 + 6;
        x -= w;
        cv_round(x, 4, w, 16, 6, c565(mix24(N0, mood.c[M_P], 64)));
        sign(x + 6, 8, st, c565(mood.c[M_H]));
        if (w > 19)
            cv_text(x + 17, 5, &FONT_XS, SNAME[st], c565(mood.c[M_H]));
    }
    cv_blit(0, 0);
}

/* ---------------------------------------------------------------- the sky --- */
/* Time runs left to right (one bar across, the dawn line sweeps it), height is pitch. The scale's notes are faint
 * lines of latitude, the root's brighter with its name. In Flock an aurora rises; in Motif the motif's stars are
 * joined into its constellation; on Scatter, sparks. Under the sky the motif's steps (height pitch, colour the
 * note, brightness how sure), the playing one ticked; at the bottom how locked the flock is. */
#define SKY_L 6
#define SKY_W 228
#define SKY_T 10
#define SKY_B 104                              /* the lowest note's row */
#define BAR_Y 114                              /* the motif's steps */
#define BAR_H 21
#define LOCK_Y 140
#define TRAIL 10

static int32_t sky_x(uint32_t x8) { return SKY_L + (int32_t)(x8 * SKY_W >> 8); }
static int32_t sky_y(uint32_t y8) { return SKY_B - (int32_t)(y8 * (SKY_B - SKY_T) / 255u); }
static uint32_t note_y8(int s) { return (uint32_t)((2 * s + 1) * 128 / 37); }

static const int8_t SIN64[64] = {0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126,
                                 127, 126, 125, 122, 117, 112, 106, 98, 90, 81, 71, 60, 49, 37, 25, 12,
                                 0, -12, -25, -37, -49, -60, -71, -81, -90, -98, -106, -112, -117, -122, -125, -126,
                                 -127, -126, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60, -49, -37, -25, -12};

static struct {
    uint32_t t;                                /* sky frames while the flock flies (the animations' clock) */
    uint32_t rng;
    uint8_t n[EN_NBIRD], tx[EN_NBIRD][TRAIL], ty[EN_NBIRD][TRAIL];   /* each bird's trail, newest first */
    uint8_t g0[EN_NBIRD];                      /* its glow last frame: a jump is a note (a ripple) */
    uint8_t rip[EN_NBIRD], rx[EN_NBIRD], ry[EN_NBIRD];   /* the ripple's age (0: none), where */
    uint8_t st0;                               /* the state last frame (Scatter's sparks start on the change) */
    uint8_t mt;                                /* sky frames since the motif locked: its lines draw in step order */
    uint8_t star_x[40], star_y[40], star_b[40];
#define NSPARK 48
    int16_t spx[NSPARK], spy[NSPARK], svx[NSPARK], svy[NSPARK];   /* 1/16 px */
    uint8_t slife[NSPARK];
} sky;

static uint32_t sky_rand(void)
{
    sky.rng ^= sky.rng << 13;
    sky.rng ^= sky.rng >> 17;
    sky.rng ^= sky.rng << 5;
    return sky.rng;
}

static void sky_init(void)
{
    int i;
    sky.rng = 0x9E3779B9u;
    for (i = 0; i < 40; i++) {                 /* the same faint stars every time */
        sky.star_x[i] = (uint8_t)(sky_rand() % 240u);
        sky.star_y[i] = (uint8_t)(2u + sky_rand() % (uint32_t)(SKY_B + 4));
        sky.star_b[i] = (uint8_t)(30u + sky_rand() % 70u);
    }
}

/* once a sky frame, before drawing: the trails, the ripples, the sparks */
static void sky_tick(void)
{
    int i, st = en_flock_state & 3u;
    if (en_playing)
        sky.t++;
    for (i = 0; i < EN_NBIRD; i++) {
        int kd = en_bird_kind[i] & 0x7F, g = en_bird_glow[i], j;
        int32_t x = sky_x(en_bird_x[i]), y = sky_y(en_bird_y[i]);
        if (kd == EN_BIRD_NONE) {
            sky.n[i] = 0;
            sky.rip[i] = 0;
            continue;
        }
        if (sky.n[i] && (x - sky.tx[i][0] > 60 || sky.tx[i][0] - x > 60))   /* wrapped round: a new trail */
            sky.n[i] = 0;
        if (en_playing || !sky.n[i]) {
            for (j = TRAIL - 1; j > 0; j--) {
                sky.tx[i][j] = sky.tx[i][j - 1];
                sky.ty[i][j] = sky.ty[i][j - 1];
            }
            sky.tx[i][0] = (uint8_t)x;
            sky.ty[i][0] = (uint8_t)y;
            if (sky.n[i] < TRAIL)
                sky.n[i]++;
        }
        if (g > sky.g0[i] + 40 && g > 180) {   /* it just sang: a ripple */
            sky.rip[i] = 1;
            sky.rx[i] = (uint8_t)x;
            sky.ry[i] = (uint8_t)y;
        } else if (sky.rip[i]) {
            sky.rip[i] = sky.rip[i] >= 8 ? 0 : (uint8_t)(sky.rip[i] + 1);
        }
        sky.g0[i] = (uint8_t)g;
    }
    if (st == 3 && sky.st0 != 3) {             /* a gust: sparks from every bird */
        int k = 0;
        for (i = 0; i < EN_NBIRD && k < NSPARK; i++) {
            int j;
            if ((en_bird_kind[i] & 0x7F) == EN_BIRD_NONE)
                continue;
            for (j = 0; j < 5 && k < NSPARK; j++, k++) {
                uint32_t r = sky_rand();
                sky.spx[k] = (int16_t)(sky_x(en_bird_x[i]) * 16);
                sky.spy[k] = (int16_t)(sky_y(en_bird_y[i]) * 16);
                sky.svx[k] = (int16_t)((int32_t)(r & 63u) - 32);
                sky.svy[k] = (int16_t)((int32_t)(r >> 6 & 63u) - 44);
                sky.slife[k] = (uint8_t)(14u + (r >> 12) % 10u);
            }
        }
    }
    sky.st0 = (uint8_t)st;
    sky.mt = st != 2 ? 0 : sky.mt < 255 ? (uint8_t)(sky.mt + 1) : 255;
    for (i = 0; i < NSPARK; i++)
        if (sky.slife[i]) {
            sky.spx[i] = (int16_t)(sky.spx[i] + sky.svx[i]);
            sky.spy[i] = (int16_t)(sky.spy[i] + sky.svy[i]);
            sky.svy[i] = (int16_t)(sky.svy[i] + 4);   /* gravity */
            sky.slife[i]--;
        }
}

/* the night: a vertical gradient, dark overhead, the mood's glow low, dithered (4 x 4 Bayer) so it has no bands */
static void sky_fill(uint32_t top, uint32_t bot)
{
    static const uint8_t B4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    uint32_t y, x, j;
    for (y = 0; y < cv_h; y++) {
        uint32_t t = y >= BAR_Y ? 256u : y * 256u / BAR_Y, c, r, g, b;
        uint16_t pat[4], *row = &cv_px[y * cv_w];
        t = (t * t >> 8) * 3u / 4u + t / 4u;
        c = mix24(top, bot, t);
        r = c >> 16 & 255u;
        g = c >> 8 & 255u;
        b = c & 255u;
        for (j = 0; j < 4u; j++) {
            uint32_t th = B4[y & 3u][j], rr = (r >> 3) + ((r & 7u) * 2u > th), gg = (g >> 2) + ((g & 3u) * 4u > th),
                     bb = (b >> 3) + ((b & 7u) * 2u > th);
            pat[j] = swap16((rr > 31u ? 31u : rr) << 11 | (gg > 63u ? 63u : gg) << 5 | (bb > 31u ? 31u : bb));
        }
        for (x = 0; x < cv_w; x++)
            row[x] = pat[x & 3u];
    }
}

/* the aurora (Flock): curtains of teal, violet and pink hanging from the top, swaying; a its strength (0..256) */
static void sky_aurora(uint32_t a)
{
    int32_t x, y, t = (int32_t)sky.t;
    for (x = 0; x < 240; x++) {
        int32_t top = 14 + (SIN64[(x + t) & 63] * 8 + SIN64[(x * 3 / 4 - t * 2 + 17) & 63] * 5) / 127;
        int32_t len = 44 + SIN64[(x * 3 / 4 + t + 40) & 63] * 16 / 127;
        int32_t in = 130 + SIN64[(x / 2 + t * 3 / 2) & 63] + SIN64[(x * 3 + t) & 63] / 5;   /* 0..280 */
        uint32_t u = (uint32_t)(x * 2 + t * 2) & 255u, c;
        uint16_t c5;
        if (in <= 0 || top < 0)
            continue;
        c = u < 85u ? mix24(MOOD[1][M_P], MOOD[1][M_S], u * 3u) : u < 170u ? mix24(MOOD[1][M_S], MOOD[1][M_H], (u - 85u) * 3u)
                                                                       : mix24(MOOD[1][M_H], MOOD[1][M_P], (u - 170u) * 3u);
        c5 = c565(c);
        in = in * (int32_t)a >> 8;
        for (y = 0; y < len; y++) {            /* bright near its top edge, fading down */
            int32_t f = y < 6 ? (y + 1) * 42 : (len - y) * 256 / (len - 5);
            px_add(x, top + y, c5, (uint32_t)(in * f >> 10));
        }
    }
}

static void draw_sky(void)
{
    int i, st = mood.st, n = en_motif_steps ? en_motif_steps : 16, k, play = -1, root = proj.par[P_ROOT];
    uint16_t p = c565(mood.c[M_P]), hl = c565(mood.c[M_H]), tx2 = c565(TX2);
    uint32_t pool = proj.pool, focus = en_flock_focus > 100u ? 100u : en_flock_focus;
    sky_fill(N0, mix24(mood.c[M_G], mood.c[M_P], 38));
    for (i = 0; i < 40; i++) {                 /* faint stars, twinkling while the flock flies */
        uint32_t tw = (uint32_t)(SIN64[(sky.t + (uint32_t)i * 11u) & 63u] + 128);
        px_add(sky.star_x[i], sky.star_y[i], tx2, sky.star_b[i] * (128u + tw) >> 8);
    }
    if (mood.w[1] > 8)
        sky_aurora(mood.w[1]);
    for (k = 0; k <= 36; k++) {                /* the scale: lines of latitude; the root's brighter, named */
        int32_t y = sky_y(note_y8(k)), x;
        if (!(pool >> (k % 12) & 1u))
            continue;
        if (k % 12 == 0) {
            const char *nm = EN_NOTE_NAME[root % 12];
            int32_t w = text_w(&FONT_T, nm);
            for (x = SKY_L; x < SKY_L + SKY_W - w - 4; x++)
                px_add(x, y, p, 46);
            cv_text(SKY_L + SKY_W - w, y - 6, &FONT_T, nm, c565(TX3));
        } else {
            for (x = SKY_L + (k * 3) % 6; x < SKY_L + SKY_W - 12; x += 6)
                px_add(x, y, p, 40);
        }
    }
    if (en_playing) {                          /* the dawn line, a warm wash behind it */
        int32_t dx = sky_x(en_flock_phase), y, d;
        uint16_t dc = c565(DAWN);
        play = (int)((((uint32_t)en_flock_phase + 128u / (uint32_t)n) * (uint32_t)n >> 8) % (uint32_t)n);
        for (y = SKY_T - 6; y <= SKY_B + 4; y++) {
            px_add(dx, y, dc, 150);
            px_add(dx + 1, y, dc, 40);
            for (d = 1; d < 16; d++)
                px_add(dx - d, y, dc, (uint32_t)(16 - d) * 3u);
        }
    }
    {   /* the constellation: the motif's stars, joined in step order (faint as the flock gathers, gold locked) */
        uint32_t la = (uint32_t)mood.w[2] * 170u >> 8, sa;
        if (mood.w[1] && focus > 40u)
            la += (uint32_t)mood.w[1] * (focus - 40u) * 90u / 60u >> 8;
        sa = la + 40u > 255u ? 255u : la + 40u;
        if (mood.w[3] > 128)
            la = sa = 0;
        if (la) {
            int32_t px0 = -1, py0 = 0;
            for (k = 0; k < n; k++) {
                int s = en_motif_note[k];
                int32_t x, y;
                if (s < 0)
                    continue;
                x = sky_x((uint32_t)(k * 256 / n));
                y = sky_y(note_y8(s));
                if (px0 >= 0 && (st != 2 || k <= (int)sky.mt))   /* locked: drawn a step a frame */
                    line_add(px0, py0, x, y, p, la);
                px0 = x;
                py0 = y;
            }
            for (k = 0; k < n; k++) {          /* each star: a small cross, flaring as the dawn line passes */
                int s = en_motif_note[k];
                int32_t x, y;
                uint32_t a = k == play ? 255u : sa;
                if (s < 0)
                    continue;
                x = sky_x((uint32_t)(k * 256 / n));
                y = sky_y(note_y8(s));
                glow(x, y, k == play ? 6 : 3, p, a >> 1);
                px_add(x, y, hl, a);
                px_add(x - 1, y, hl, a >> 1); px_add(x + 1, y, hl, a >> 1);
                px_add(x, y - 1, hl, a >> 1); px_add(x, y + 1, hl, a >> 1);
                if (k == play) {
                    px_add(x - 2, y, hl, a >> 2); px_add(x + 2, y, hl, a >> 2);
                    px_add(x, y - 2, hl, a >> 2); px_add(x, y + 2, hl, a >> 2);
                }
            }
        }
    }
    for (i = 0; i < EN_NBIRD; i++) {           /* the birds: a short trail of light, a halo, a bright core */
        int kd = en_bird_kind[i] & 0x7F, g = en_bird_glow[i], j, core = kd == EN_BIRD_CORE;
        int32_t x, y;
        uint16_t bc;
        if (kd == EN_BIRD_NONE || !sky.n[i])
            continue;
        x = sky.tx[i][0];
        y = sky.ty[i][0];
        bc = core ? p : hl;
        {   /* long and soft wandering, shorter as they gather, a stub when locked */
            int len = st == 0 ? TRAIL : st == 1 ? 7 : st == 2 ? 3 : 5;
            for (j = 1; j < sky.n[i] && j < len; j++)
                line_add(sky.tx[i][j - 1], sky.ty[i][j - 1], sky.tx[i][j], sky.ty[i][j], bc, (uint32_t)(len - j) * 170u / (uint32_t)len);
        }
        glow(x, y, core ? 5 + g * 4 / 255 : 4, bc, (uint32_t)(130 + g * 125 / 255));
        if (core) {
            uint16_t cc = c565(mix24(mix24(mood.c[M_P], TX1, 150), TX1, (uint32_t)g));
            cv_rect(x - 1, y, 4, 2, cc);
            cv_rect(x, y - 1, 2, 4, cc);
        } else {
            uint16_t cc = c565(mix24(mood.c[M_H], TX1, 128));
            cv_rect(x, y, 2, 2, cc);
        }
    }
    for (i = 0; i < EN_NBIRD; i++)             /* a note's ripple */
        if (sky.rip[i])
            ring_add(sky.rx[i], sky.ry[i], 2 + sky.rip[i] * 3 / 2, hl, (uint32_t)(9 - sky.rip[i]) * 18u);
    for (i = 0; i < NSPARK; i++)               /* Scatter's sparks: flash yellow to ember to red, falling */
        if (sky.slife[i]) {
            uint32_t l = sky.slife[i], c = l > 14u ? MOOD[3][M_H] : l > 7u ? MOOD[3][M_P] : MOOD[3][M_S];
            int32_t x = sky.spx[i] >> 4, y = sky.spy[i] >> 4;
            uint16_t c5 = c565(c);
            px_add(x, y, c5, 255);
            px_add(x + 1, y, c5, l * 9u);
            px_add(x, y + 1, c5, l * 9u);
            px_add(x, y - 1, c5, l * 5u);
        }
    {   /* the motif's steps */
        int32_t gap = n > 12 ? 2 : 3, cw = (SKY_W + gap) / n - gap, x0 = SKY_L + (SKY_W - (n * (cw + gap) - gap)) / 2;
        for (k = 0; k < n; k++) {
            int s = en_motif_note[k];
            int32_t x = x0 + k * (cw + gap);
            rect_add(x, BAR_Y, cw, BAR_H, c565(TX1), 12);
            if (s >= 0) {
                int32_t hh = 3 + s * (BAR_H - 3) / 36, j;
                uint32_t nc = NOTE_RGB[(root + s) % 12], a = 110u + (uint32_t)en_motif_vel[k] * 146u / 127u;
                uint16_t c5 = c565(mix24(mix24(N0, mood.c[M_G], 200), nc, a > 256u ? 256u : a));
                cv_rect(x, BAR_Y + BAR_H - hh, cw, hh, c5);
                cv_rect(x, BAR_Y + BAR_H - hh, cw, 1, c565(mix24(nc, TX1, 110)));
                if (k == play)
                    for (j = 0; j < hh; j++)
                        rect_add(x, BAR_Y + BAR_H - hh + j, cw, 1, c565(TX1), 60);
            }
            if (k == play)
                cv_rect(x, BAR_Y - 3, cw, 2, c565(TX1));
        }
    }
    {   /* how locked: the flock's focus */
        int32_t w = (int32_t)focus * SKY_W / 100;
        rect_add(SKY_L, LOCK_Y, SKY_W, 2, c565(TX1), 22);
        if (w > 0) {
            cv_rect(SKY_L, LOCK_Y, w, 2, p);
            glow(SKY_L + w - 1, LOCK_Y + 1, 3, hl, 160);
        }
    }
}

/* ------------------------------------------------------------- the pop-up --- */
/* turning a knob (or any setting changing alone) puts its name, its value big and a bar over the sky for 1.6 s.
 * It watches the values, so every encoder gets it, whatever moved it; a piece or a reset (many at once) does not */
#define POP_MS 1600u
static struct {
    int16_t par[P_NPARAMS];
    uint8_t leds, piece, ok;
    int16_t k;                                 /* the setting shown */
    uint32_t until;
} pop;

static void pop_watch(void)
{
    int i, n = 0, k = -1;
    if (!pop.ok || pop.piece != proj.piece) {
        for (i = 0; i < P_NPARAMS; i++)
            pop.par[i] = proj.par[i];
        pop.leds = proj.leds;
        pop.piece = proj.piece;
        pop.ok = 1;
        pop.until = 0;
        return;
    }
    for (i = 0; i < P_NPARAMS; i++)
        if (proj.par[i] != pop.par[i]) {
            pop.par[i] = proj.par[i];
            n++;
            k = i;
        }
    if (proj.leds != pop.leds) {
        pop.leds = proj.leds;
        n++;
        k = K_LEDS;
    }
    if (n == 1) {
        pop.k = (int16_t)k;
        pop.until = plat_ms() + POP_MS;
    } else if (n > 1) {
        pop.until = 0;
    }
}

static void draw_pop(void)
{
    int k = pop.k, i, lo, hi, v;
    const char *label = knob_name(k);
    char nm[16], t[16];
    uint16_t p = c565(mood.c[M_P]);
    for (i = 0; i < 4; i++)                    /* the name the page gives it */
        if (VIEW_KNOB[ui.view][i] == k)
            label = KNOB_LABEL[ui.view][i];
    caps(nm, label, sizeof nm);
    knob_text(k, t);
    knob_range(k, &lo, &hi);
    v = knob_get(k);
    rect_dim(32, 22, 176, 70, 3);
    cv_round(32, 22, 176, 1, 0, p);
    cv_rect(33, 22, 174, 1, p);
    cv_rect(33, 91, 174, 1, c565(mix24(N0, mood.c[M_P], 120)));
    cv_rect(32, 23, 1, 68, c565(mix24(N0, mood.c[M_P], 120)));
    cv_rect(207, 23, 1, 68, c565(mix24(N0, mood.c[M_P], 120)));
    text_c(120, 27, &FONT_XS, nm, p);
    text_c(120, 44, &FONT_M, t, c565(TX1));
    if (hi - lo < 6) {                         /* a switch: its positions */
        int nn = hi - lo + 1, j, pw = 24, gap = 4, w0 = nn * (pw + gap) - gap;
        for (j = 0; j < nn; j++)
            cv_round(120 - w0 / 2 + j * (pw + gap), 77, pw, 5, 2, j == v - lo ? c565(mood.c[M_H]) : c565(HAIR2));
    } else {
        int32_t w = hi > lo ? (v - lo) * 136 / (hi - lo) : 0;
        cv_round(52, 77, 136, 5, 2, c565(HAIR2));
        if (lo < 0) {                          /* centred: from the middle */
            int32_t m = 52 + 68, e = 52 + w;
            cv_rect(m < e ? m : e, 77, m < e ? e - m : m - e + 1, 5, c565(mood.c[M_H]));
        } else if (w > 0) {
            cv_round(52, 77, w < 5 ? 5 : w, 5, 2, c565(mood.c[M_H]));
        }
    }
}

/* a button's card (help_tick): its name, then what it does, over the sky. A line starting with a space goes on
 * from the one before (a screen reader joins them: sp_line) */
#define HELP_LINES 4
static const char *const BTN_LABEL[NB] = {"FX", "SCL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                          "PLAY", "REC", "OCT-", "OCT+"};
static int help_lines(int b, const char *l[HELP_LINES])
{
    int n = 0;
#define L(t) (l[n++] = (t))
    switch (b) {
    case B_HOME: L("THE SKY: SETTLE, SLIP,"); L(" GROW, WIND. AGAIN: TIDE"); L("+ SELECT: TEMPO"); L("+ REC: FREEZE"); break;
    case B_SEL: L("THE NEXT SCALE"); L("(THE KEYS: YOUR OWN)"); break;
    case B_ENV: L("THE PAD"); L("LEVEL, SWELL, BRIGHT,"); L("COLOUR"); break;
    case B_ARP: L("THE BIRDS"); L("LEVEL, BIRDS, ALTITUDE,"); L("MOOD (THE BELLS FOLLOW"); L(" THE FLOCK)"); break;
    case B_LFO: L("THE BASS"); L("LEVEL, OCTAVE, GLIDE, FIFTH"); break;
    case B_SEQ: L("THE PULSE"); L("LEVEL, HITS, SWING, HATS"); break;
    case B_FX: L("THE SPACE"); L("ECHO, ECHO TIME, REVERB,"); L("SIZE. HELD: SCATTER"); break;
    case B_GLO: L("SETUP"); L("ROOT, TUNE, MIDI OUT, LIGHTS"); L("HELD + KNOB 1: ALTITUDE"); break;
    case B_EDIT: L("THE NEXT CHORD,"); L("ON THE NEXT BAR"); break;
    case B_REC: L("HOLD THE MOTIF: THE FLOCK"); L(" KEEPS ITS TUNE"); L("AGAIN: LET GO"); break;
    case B_OCTDN: L("THE BELLS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE BELLS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES ALL EIGHT PRESETS"); L("KEEP HOLDING: THE PRESET"); L(" BACK TO ITS RECIPE"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    rect_dim(0, 0, 240, MAIN_H, 5);
    cv_round(14, 10, 212, 124, 6, c565(HAIR2));
    cv_round(15, 11, 210, 122, 6, c565(N2));
    cv_round(15, 11, 210, 26, 6, c565(mix24(N2, mood.c[M_P], 70)));
    cv_rect(15, 31, 210, 6, c565(mix24(N2, mood.c[M_P], 70)));
    cv_rect(15, 37, 210, 1, c565(HAIR2));
    text_c(120, 15, &FONT_B, BTN_LABEL[ui.help - 1], c565(mood.c[M_H]));
    for (k = 0; k < n; k++)
        text_c(120, 50 + k * 20, &FONT_S, l[k] + (l[k][0] == ' '), c565(TX1));
}

static const char *chord_now(char *nm)          /* the chord's name ("Em7"): the screen reader says it */
{
    int pcs[EN_NPAD + 1], k;
    pcs[0] = en_chord_root;
    for (k = 0; k < EN_NPAD; k++)
        pcs[k + 1] = en_chord[k] % 12;
    return en_chord_name(pcs, EN_NPAD + 1, nm);
}

static void draw_main(void)
{
    uint32_t h, i, now = plat_ms();
    int popup;
    if (ui.frame % 3u)                           /* the sky at 20 frames a second */
        return;
    mood_tick();
    sky_tick();
    pop_watch();
    popup = !ui.help && (int32_t)(pop.until - now) > 0;
    h = hash(2166136261u, pool_abs() | (uint32_t)proj.par[P_ROOT] << 12 | (uint32_t)en_playing << 17 | (uint32_t)ui.help << 18 |
                              (uint32_t)popup << 23);
    h = hash(h, mood_sig());
    h = hash(h, en_flock_state | (uint32_t)en_flock_phase << 8 | (uint32_t)en_flock_focus << 16 | en_motif_steps << 24);
    for (i = 0; i < EN_NBIRD; i++)
        h = hash(h, en_bird_kind[i] | (uint32_t)en_bird_x[i] << 8 | (uint32_t)en_bird_y[i] << 16 | (uint32_t)(en_bird_glow[i] >> 3) << 24 |
                        (uint32_t)sky.rip[i] << 29);
    for (i = 0; i < EN_NSTEP; i++)
        h = hash(h, (uint32_t)(uint8_t)en_motif_note[i] | (uint32_t)en_motif_vel[i] << 8);
    for (i = 0; i < NSPARK; i += 8)
        h = hash(h, sky.slife[i]);
    h = hash(h, sky.mt < 20 ? sky.mt : 20u);
    if (en_playing)
        h = hash(h, sky.t);
    if (popup)
        h = hash(hash(h, (uint32_t)pop.k), (uint32_t)knob_get(pop.k) | (uint32_t)ui.view << 16);
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    cv_begin(240, MAIN_H, 0);
    draw_sky();
    if (ui.help)
        draw_help();
    else if (popup)
        draw_pop();
    cv_blit(0, MAIN_Y);
}

/* the knob strip (X0X's): at the top the piece and its key on the left, the page's name and its dots on the
 * right; under it a cell a knob: its name, a ring (or pips, for a switch of a few positions), the value. The knob
 * being turned sits on a raised panel. Only redrawn when what it shows changes (the rings cost a square root and
 * an arctangent per pixel). */
static void draw_knobs(void)
{
    uint32_t h = hash(hash(2166136261u, ui.view | (uint32_t)mood.st << 8 | proj.piece << 12), (uint32_t)(uint8_t)ui.touched), i;
    int now_touch = plat_ms() < ui.touch_until;
    uint32_t pc = MOOD[mood.st][M_P], hc = MOOD[mood.st][M_H];
    for (i = 0; i < 4; i++)
        h = hash(h, (uint32_t)knob_get(VIEW_KNOB[ui.view][i]));
    h = hash(hash(h, (uint32_t)now_touch), (uint32_t)proj.par[P_ROOT] | (uint32_t)proj.pool << 4 | (uint32_t)proj.par[P_MODE] << 16);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    cv_begin(240, KNB_H, c565(N1));
    cv_rect(0, 0, 240, 1, c565(HAIR));
    {   /* the top row: the piece and its key; where you are: the page, then the dots */
        char t[24];
        int k;
        int32_t xd = 236 - NVIEWS * 6, xt, x;
        caps(t, piece_name(proj.piece), sizeof t);
        x = cv_text(6, 1, &FONT_XS, t, c565(TX2));
        x = cv_text(x + 6, 1, &FONT_XS, EN_NOTE_NAME[proj.par[P_ROOT]], c565(TX3));
        caps(t, mode_name(), sizeof t);
        cv_text(x + 3, 1, &FONT_XS, t, c565(TX3));
        caps(t, VIEW_NAME[ui.view], sizeof t);
        xt = xd - 6 - text_w(&FONT_XS, t);
        cv_text(xt, 1, &FONT_XS, t, c565(pc));
        for (k = 0; k < NVIEWS; k++)
            cv_round(xd + k * 6, 7, 4, 4, 2, k == ui.view ? c565(pc) : c565(HAIR2));
    }
    for (i = 0; i < 4; i++) {
        int k = VIEW_KNOB[ui.view][i], lo, hi, v, hot = now_touch && ui.touched == (int)i;
        int32_t x = (int32_t)i * 60, cx = x + 30;
        char t[16];
        uint16_t bg = hot ? c565(N2) : c565(N1), fill = hot ? c565(hc) : c565(pc);
        if (k == K_NONE)
            continue;
        if (i)
            cv_rect(x, 22, 1, 42, c565(HAIR));
        if (hot) {
            cv_round(x + 3, 16, 54, 55, 6, c565(HAIR2));
            cv_round(x + 4, 17, 52, 53, 6, c565(N2));
        }
        knob_range(k, &lo, &hi);
        v = knob_get(k);
        caps(t, KNOB_LABEL[ui.view][i], sizeof t);
        text_c(cx, 17, &FONT_XS, t, hot ? c565(TX1) : c565(TX2));
        if (k != K_CPU && hi - lo < 6) {         /* a switch: its positions as pips */
            int n = hi - lo + 1, j, pw = n > 4 ? 6 : 9, gap = 3, w0 = n * (pw + gap) - gap;
            for (j = 0; j < n; j++)
                cv_round(cx - w0 / 2 + j * (pw + gap), 38, pw, 8, 2, j == v - lo ? fill : c565(HAIR2));
        } else if (k != K_CPU) {
            arc(cx, 42, 12, hi > lo ? (float)(v - lo) / (float)(hi - lo) : 0.0f, c565(HAIR2), fill, bg, lo < 0);
        }
        knob_text(k, t);
        text_c(cx, 54, &FONT_B, t, hot ? c565(hc) : c565(TX1));
    }
    cv_blit(0, KNB_Y);
}

static void leds(void)
{
    uint32_t b = 0, k = 0, i, ap = pool_abs();
    if (VIEW_BTN[ui.view] < NB)
        b |= 1u << VIEW_BTN[ui.view];
    else if (ui.view == V_TIDE)                  /* the Tide page: HOME's second page */
        b |= 1u << B_HOME;
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_held)                                 /* REC: the motif held */
        b |= 1u << B_REC;
    if (proj.leds)
        for (i = 0; i < NKEYS; i++)
            if (ap >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k);
}

/* AUTOSAVE: a few seconds after a change, while resting and quiet, nothing touched (a flash erase
 * silences the audio for a moment: never while the garden grows; SAVE saves then) */
#define AUTOSAVE_QUIET 4000u
static void autosave(void)
{
    uint32_t now = plat_ms();
    if (!ui.dirty || en_playing || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_QUIET || en_pad_level > 0.01f)
        return;
    if (project_save() == 0) {
        ui.dirty = 0;
        ui.saved_t = now;
    }
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader on the computer (announce.c; fm1-reader): a page once it settles,
 * with its knobs; a knob's value as it turns; a help card as it comes up; the chord as it moves (queued: the
 * garden moves it by itself, every 20 s at the quickest); growing and resting from MIDI, and a MIDI clock
 * arriving or going; what a button did (say). WHERE (the reader asks, or it has just started listening) is
 * the whole screen in two: the page, its knobs and the header, then the garden (the chord, the scale).
 * Nothing is built while no reader listens. */
static struct {
    uint8_t view, help, ext, started;
    int16_t val[4];
    uint32_t chord;                            /* the chord's name, hashed */
} sp;
static char sp_buf[ANN_MAX + 1];
static uint32_t sp_n;
/* the chord names (en_chord_name's, after the root) in words: "m" and "M7" differ only in capitals, which
 * the words file ignores */
static const char *const CHORD_Q[][2] = {
    {"", "major"}, {"m", "minor"}, {"7", "7"}, {"M7", "major 7"}, {"m7", "minor 7"}, {"6", "6"},
    {"m6", "minor 6"}, {"add9", "add 9"}, {"madd9", "minor add 9"}, {"aug", "augmented"}, {"dim", "diminished"},
    {"dim7", "diminished 7"}, {"m7b5", "half diminished"}, {"mM7", "minor major 7"}, {"sus2", "suspended 2"},
    {"sus4", "suspended 4"}, {"7sus4", "7 suspended 4"}, {"5", "5"},
};
#define NCHORD_Q (sizeof CHORD_Q / sizeof CHORD_Q[0])

static void sp_cat(const char *s)
{
    while (*s && sp_n < ANN_MAX)
        sp_buf[sp_n++] = *s++;
    sp_buf[sp_n] = 0;
}
static void sp_int(uint32_t v)
{
    char t[12];
    itoa_u(v, t);
    sp_cat(t);
}
static int sp_same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* a value as it is said: Drift in minutes and seconds (the screen's "1:05", "45s"), the rest as shown */
static void sp_value(int k)
{
    char t[16];
    knob_text(k, t);
    if (k == P_DRIFT) {
        uint32_t m = 0, s = 0, i;
        for (i = 0; t[i] >= '0' && t[i] <= '9'; i++)
            s = s * 10u + (uint32_t)(t[i] - '0');
        if (t[i] == ':') {
            m = s;
            s = 0;
            for (i++; t[i] >= '0' && t[i] <= '9'; i++)
                s = s * 10u + (uint32_t)(t[i] - '0');
        }
        if (m) {
            sp_int(m);
            sp_cat(m == 1u ? " minute" : " minutes");
            if (!s)
                return;
            sp_cat(" ");
        }
        sp_int(s);
        sp_cat(s == 1u ? " second" : " seconds");
        return;
    }
    sp_cat(t);
}
static void sp_knob(int view, int i)           /* "Swell 60": the name the page gives it, then its value */
{
    sp_cat(KNOB_LABEL[view][i]);
    sp_cat(" ");
    sp_value(VIEW_KNOB[view][i]);
}

static void sp_chord_q(int root, const char *q)   /* "E minor 7" */
{
    uint32_t i;
    sp_cat(EN_NOTE_NAME[root % 12]);
    sp_cat(" ");
    for (i = 0; i < NCHORD_Q; i++)
        if (sp_same(q, CHORD_Q[i][0])) {
            sp_cat(CHORD_Q[i][1]);
            return;
        }
    sp_cat(q);
}
static void sp_chord(void)                     /* the chord in the middle of the garden */
{
    char nm[16];
    const char *q = chord_now(nm), *r = EN_NOTE_NAME[en_chord_root % 12u];
    while (*r && *q == *r)
        q++, r++;
    sp_chord_q(en_chord_root % 12u, q);
}

/* the page: its name and its knobs; all: the header too (the piece, its key, the tempo, growing or resting) */
static void sp_page(int all)
{
    int i;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(VIEW_NAME[ui.view]);
    sp_cat(" page");
    for (i = 0; i < 4; i++) {
        sp_cat(i ? ", " : ": ");
        sp_knob(ui.view, i);
    }
    if (!all)
        return;
    sp_cat(". Preset ");
    sp_cat(piece_name(proj.piece));
    sp_cat(", ");
    sp_cat(EN_NOTE_NAME[proj.par[P_ROOT]]);
    sp_cat(" ");
    sp_cat(mode_name());
    if (en_ext) {
        sp_cat(", tempo EXT");
    } else {
        sp_cat(", tempo ");
        sp_int((uint32_t)proj.par[P_TEMPO]);
    }
    sp_cat(sp_tp.playing ? ", growing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (ui.view == V_SETUP) {
        sp_cat(". CPU ");
        sp_int(plat_cpu_pct());
        sp_cat("%");
    }
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

/* the garden: the chord and how far to the next, the scale from the root up ("F and F sharp": one letter's
 * two notes joined, so they are heard as two), the pulse sitting out */
static void sp_garden(void)
{
    uint32_t ap = pool_abs();
    int i, last = -1;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Chord ");
    sp_chord();
    if (en_frozen) {
        sp_cat(", frozen");
    } else {
        sp_cat(", next chord ");
        sp_int((uint32_t)(fm_clampf(en_drift, 0.0f, 1.0f) * 100.0f + 0.5f));
        sp_cat("% of the way");
    }
    sp_cat(". Scale");
    for (i = 0; i < 12; i++) {
        int pc = (proj.par[P_ROOT] + i) % 12;
        if (ap >> pc & 1u) {
            sp_cat(last < 0 ? " " : EN_NOTE_NAME[last][0] == EN_NOTE_NAME[pc][0] ? " and " : ", ");
            sp_cat(EN_NOTE_NAME[pc]);
            last = pc;
        }
    }
    if (en_pulse_rest && proj.par[P_PULSE])
        sp_cat(". Pulse resting");
    if (en_held)
        sp_cat(". Motif held");
}

/* a help card: its button, then its lines ("ENV button. THE PAD. LEVEL, SWELL, BRIGHT, COLOUR") */
static void sp_line(const char *s)
{
    char p = sp_n ? sp_buf[sp_n - 1] : 0;
    if (*s == ' ')                             /* it goes on from the line before */
        s++;
    else if (p != ',' && p != ':')
        sp_cat(".");
    sp_cat(" ");
    sp_cat(s);
}
static void sp_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(BTN_LABEL[ui.help - 1]);
    sp_cat(" button");
    for (k = 0; k < n; k++)
        sp_line(l[k]);
}

static void sp_piece_text(void)                /* "PRESET Heron, F Lydian, tempo 60" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("PRESET ");
    sp_cat(piece_name(proj.piece));
    sp_cat(", ");
    sp_cat(EN_NOTE_NAME[proj.par[P_ROOT]]);
    sp_cat(" ");
    sp_cat(mode_name());
    sp_cat(", tempo ");
    sp_int((uint32_t)proj.par[P_TEMPO]);
}
static void sp_piece(void)
{
    if (!ann_on())
        return;
    sp_piece_text();
    ann_say(sp_buf, 0, ANN_NOW);
    sp_said = 1;
}

static uint32_t sp_chord_sig(void)
{
    char nm[16];
    const char *s = chord_now(nm);
    uint32_t h = 2166136261u;
    while (*s)
        h = hash(h, (uint8_t)*s++);
    return h;
}
static void sp_snap(void)
{
    int i;
    for (i = 0; i < 4; i++)
        sp.val[i] = (int16_t)knob_get(VIEW_KNOB[ui.view][i]);
    sp.view = ui.view;
    sp.help = ui.help;
    sp.ext = en_ext;
    sp.chord = sp_chord_sig();
}

static void speak(void)
{
    uint32_t now = plat_ms(), c;
    int where = ann_where(), i, changed = -1;
    if (!ann_on()) {
        sp.started = 0;
        sp_said = 0;
        return;
    }
    if (!sp.started || where) {                       /* everything on the screen, in two */
        sp.started = 1;
        sp_snap();
        if (ui.help) {
            sp_help();
            ann_say(sp_buf, 0, ANN_NOW);
            sp_page(1);
        } else {
            sp_page(1);
            ann_say(sp_buf, 0, ANN_NOW);
            sp_garden();
        }
        ann_say(sp_buf, 0, 0);
        sp_said = 0;
        return;
    }
    if (sp_said) {                                    /* a button said what it did (and what it changed) */
        sp_said = 0;
        sp_snap();
        return;
    }
    if (en_playing != sp_tp.playing && now - sp_tp.play_t > 150u) {   /* MIDI start / stop */
        sp_tp.playing = en_playing;
        ann_say(en_playing ? "GROWING" : "RESTING", 0, 0);
    }
    if (en_ext != sp.ext) {                           /* a MIDI clock arrived, or stopped */
        sp.ext = en_ext;
        sp_n = 0;
        sp_cat("Tempo ");
        if (en_ext)
            sp_cat("EXT");
        else
            sp_int((uint32_t)proj.par[P_TEMPO]);
        ann_say(sp_buf, 0, 0);
    }
    if (ui.help != sp.help) {                         /* a help card: at once */
        sp.help = ui.help;
        if (ui.help) {
            sp_help();
            ann_say(sp_buf, 0, ANN_NOW);
            return;
        }
    }
    if (ui.view != sp.view) {                         /* a new page: said when it settles */
        sp_snap();
        sp_page(0);
        ann_later(sp_buf, ANN_NOW, 200u, now);
        return;
    }
    for (i = 0; i < 4; i++) {                         /* a knob turning */
        int v = knob_get(VIEW_KNOB[ui.view][i]);
        if (v != sp.val[i]) {
            sp.val[i] = (int16_t)v;
            if (changed < 0)
                changed = i;
        }
    }
    if (changed >= 0) {
        sp_n = 0;
        sp_knob(ui.view, changed);
        ann_later(sp_buf, ANN_NOW, 120u, now);
    }
    c = sp_chord_sig();
    if (c != sp.chord) {                              /* the chord moved: queued, after what is being said */
        sp.chord = c;
        sp_n = 0;
        sp_cat("Chord ");
        sp_chord();
        ann_say(sp_buf, 0, 0);
    }
}

#ifdef PLAT_HOST
/* every page, knob value, help card, chord and message as a screen reader gets them (the "speakdump"
 * command): KIND <tab> the text sent (fm1-reader/tools/audit.mjs puts it in words with web/words/ and checks it) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"NEXT CHORD", "ON THE BAR"}, {"NEXT CHORD", 0}, {"RESTING", 0},
                                         {"GROWING", 0}, {"FREEZE", "ON"}, {"FREEZE", "OFF"}, {"SAVED", 0},
                                         {"MOTIF", "HELD"}, {"MOTIF", "LET GO"}, {"SCATTER", 0}};
    static const char *const WARN[][2] = {{"THE ROOT STAYS", "(SETUP)"}, {"3 NOTES", "AT LEAST"},
                                          {"NOT SAVED", "FLASH ERROR"}, {"MOTIF HELD", "REC LETS GO"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint8_t keep_ext = en_ext, keep_frozen = en_frozen, keep_rest = en_pulse_rest;
    int v, i, x, lo, hi;
    char t[48];
    for (v = 0; v < NVIEWS; v++) {
        ui.view = (uint8_t)v;
        sp_page(0);
        sp_print("SCREEN", sp_buf);
        for (i = 0; i < 4; i++) {
            int k = VIEW_KNOB[v][i];
            knob_range(k, &lo, &hi);
            for (x = lo; x <= hi; x++) {
                if (k < P_NPARAMS)
                    proj.par[k] = (int16_t)x;
                else
                    proj.leds = (uint8_t)x;
                sp_n = 0;
                sp_knob(v, i);
                sp_print("KNOB", sp_buf);
            }
            proj = keep;
        }
    }
    for (x = 0; x < 8; x++) {                         /* WHERE: growing, resting, unsaved, a clock, frozen, custom */
        ui.view = (uint8_t)(x * 3 % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_ext = (uint8_t)(x == 3);
        en_frozen = (uint8_t)(x == 5);
        en_pulse_rest = (uint8_t)(x == 2);
        proj.pool = x == 6 ? 0xFFFu : x == 7 ? 0x91u : keep.pool;
        proj.par[P_ROOT] = (int16_t)(x * 5 % 12);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_garden();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    ui.dirty = keep_dirty;
    sp_tp.playing = keep_play;
    en_ext = keep_ext;
    en_frozen = keep_frozen;
    en_pulse_rest = keep_rest;
    ui.view = keep_view;
    for (i = 0; i < NB; i++) {
        const char *l[HELP_LINES];
        if (!help_lines(i, l))
            continue;
        ui.help = (uint8_t)(i + 1);
        sp_help();
        sp_print("HELP", sp_buf);
    }
    ui.help = keep_help;
    for (x = 0; x < 12; x++)
        for (i = 0; i < (int)NCHORD_Q; i++) {
            sp_n = 0;
            sp_cat("Chord ");
            sp_chord_q(x, CHORD_Q[i][0]);
            sp_print("CHORD", sp_buf);
        }
    for (i = 0; i < (int)(sizeof MSG / sizeof MSG[0]); i++) {
        msg_text(MSG[i][0], MSG[i][1], t);
        sp_print("MSG", t);
    }
    for (i = 0; i < (int)(sizeof WARN / sizeof WARN[0]); i++) {
        msg_text(WARN[i][0], WARN[i][1], t);
        sp_print("WARN", t);
    }
    for (x = 0; x < 12; x++) {
        msg_text("ADDED", EN_NOTE_NAME[x], t);
        sp_print("MSG", t);
        msg_text("REMOVED", EN_NOTE_NAME[x], t);
        sp_print("MSG", t);
    }
    for (x = 0; x < EN_NMODES; x++) {
        msg_text("SCALE", EN_MODE_NAME[x], t);
        sp_print("MSG", t);
    }
    for (x = -2; x <= 2; x++) {
        char o[8];
        en_param_text(P_BOCT, x, o);
        msg_text("BELL OCTAVE", o, t);
        sp_print("MSG", t);
    }
    for (x = 30; x <= 120; x += 45) {
        char o[8];
        itoa_u((uint32_t)x, o);
        msg_text("TEMPO", o, t);
        sp_print("MSG", t);
        msg_text("HARMONY", o, t);                   /* SELECT, GLO + KNOB 1, ALGORITHM: the same way */
        sp_print("MSG", t);
        msg_text("ALTITUDE", o, t);
        sp_print("MSG", t);
    }
    for (x = 1; x <= 8; x++) {
        char o[8];
        itoa_u((uint32_t)x, o);
        msg_text("BIRDS", o, t);
        sp_print("MSG", t);
    }
    for (x = 0; x < NPIECES; x++) {
        project_piece(x);
        sp_piece_text();
        sp_print("MSG", sp_buf);
        msg_text("RESET", piece_name(x), t);
        sp_print("MSG", t);
    }
    proj = keep;
    sp_print("MSG", "Tempo EXT");
    sp_print("MSG", "Tempo 72");
    for (x = 0; x <= 4; x++)                          /* the battery, at the end of WHERE's first part */
        sp_print("WHERE", batt_words(x));
}
#endif

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    ui.touched = -1;
    mood.w[en_flock_state & 3u] = 256;           /* the night in the flock's mood from the start */
    mood_tick();
    sky_init();
    lcd_fill(0, 0, 240, 240, K_BG);
    if (!en_playing)
        en_play(1);                              /* it grows from the start */
    sp_tp.playing = 1;
    sp_tp.play_t = plat_ms();
}

void ui_frame(void)
{
    input();
    autosave();
    draw_header();
    draw_main();
    draw_knobs();
    leds();
    speak();
    ann_tick(plat_ms());
    ui.frame++;
}

void ui_input_only(void) { input(); }
