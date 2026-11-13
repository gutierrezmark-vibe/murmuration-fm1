/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* AMB-1 project: one flash object (OBJ_PROJ). A project of another format, or none, gives the
 * defaults. Part of the unity build, after app.h.
 *
 * The pieces (their recipes are the engine's, en_piece): each keeps its own settings as you leave it;
 * Tune and MIDI out are global. */
project_t proj;

const char *piece_name(int i) { return en_piece_name(i); }

static int global_par(int p) { return p == P_TUNE || p == P_MIDI; }

static void recipe(int i, slot_t *s) { en_piece(i, s->par, &s->pool); }

static void take(const slot_t *s)                /* a piece's settings into play, the globals kept */
{
    int p;
    for (p = 0; p < P_NPARAMS; p++)
        if (!global_par(p))
            proj.par[p] = s->par[p];
    proj.pool = s->pool;
}

static void keep(void)                           /* the piece playing, into its slot */
{
    int p;
    for (p = 0; p < P_NPARAMS; p++)
        proj.slot[proj.piece].par[p] = proj.par[p];
    proj.slot[proj.piece].pool = proj.pool;
}

void project_defaults(void)
{
    int i;
    memset(&proj, 0, sizeof proj);
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    for (i = 0; i < NPIECES; i++)
        recipe(i, &proj.slot[i]);
    for (i = 0; i < P_NPARAMS; i++)
        proj.par[i] = en_param_info(i)->def;
    take(&proj.slot[0]);
    proj.leds = 1;
}

static int pool_ok(uint32_t p)                   /* the root and at least two more notes */
{
    int n = 0, i;
    for (i = 0; i < 12; i++)
        n += (int)(p >> i & 1u);
    return (p & 1u) && !(p >> 12) && n >= 3;
}

static int pars_ok(const int16_t *par)
{
    int i;
    for (i = 0; i < P_NPARAMS; i++) {
        const en_param_t *p = en_param_info(i);
        if (par[i] < p->lo || par[i] > p->hi)
            return 0;
    }
    return 1;
}

static int project_valid(void)                  /* an older format: the recipes again */
{
    int i;
    if (proj.magic != PROJ_MAGIC || !pool_ok(proj.pool) || !pars_ok(proj.par))
        return 0;
    if (proj.format != PROJ_FORMAT || proj.piece >= NPIECES)
        return 0;
    for (i = 0; i < NPIECES; i++)
        if (!pool_ok(proj.slot[i].pool) || !pars_ok(proj.slot[i].par))
            return 0;
    return 1;
}

/* An older Murmuration project: the same shape with fewer settings a piece (npar), read from its bytes. Format 5
 * (before the presets) held AMB-1's eight pieces, so only the player's own settings come over (Tune, MIDI out, the
 * lights) and the presets start from their recipes. A later layout with more settings would carry the presets over
 * whole (pieces = 1), each new setting from its recipe. (Format 3, AMB-1 0.9's, was never saved as "MUR1".) */
static const struct {
    uint8_t format, npar, pieces;
} OLD[] = {{5u, P_SEED, 0u}, {6u, P_MOOD, 1u}};
#define OLD_PAR(b, n, slot, p) old16(b, (slot) < 0 ? 8u + 2u * (uint32_t)(p) : 14u + 2u * (uint32_t)(n) + \
                                     (uint32_t)(slot) * (2u * (uint32_t)(n) + 2u) + 2u * (uint32_t)(p))
static int16_t old16(const uint8_t *b, uint32_t o)
{
    int16_t v;
    memcpy(&v, b + o, sizeof v);
    return v;
}

static int from_old(const uint8_t *b, uint32_t got)
{
    uint32_t format, k, n;
    slot_t r;
    int i, p;
    memcpy(&format, b + 4, sizeof format);
    for (k = 0; k < sizeof OLD / sizeof OLD[0]; k++)
        if (OLD[k].format == format)
            break;
    if (k == sizeof OLD / sizeof OLD[0])
        return 0;
    n = OLD[k].npar;
    if (got < 14u + 2u * n + NPIECES * (2u * n + 2u))
        return 0;
    project_defaults();
    proj.leds = b[10u + 2u * n];
    if (!OLD[k].pieces) {                        /* the player's own: the rest are the presets' recipes */
        proj.par[P_TUNE] = OLD_PAR(b, n, -1, P_TUNE);
        proj.par[P_MIDI] = OLD_PAR(b, n, -1, P_MIDI);
        return 1;
    }
    proj.piece = b[11u + 2u * n] < NPIECES ? b[11u + 2u * n] : 0;
    proj.pool = (uint16_t)old16(b, 8u + 2u * n);
    for (i = 0; i < NPIECES; i++) {
        recipe(i, &r);
        for (p = 0; p < P_NPARAMS; p++)
            proj.slot[i].par[p] = (uint32_t)p < n ? OLD_PAR(b, n, i, p) : r.par[p];
        proj.slot[i].pool = (uint16_t)old16(b, 14u + 2u * n + (uint32_t)i * (2u * n + 2u) + 2u * n);
    }
    recipe(proj.piece, &r);
    for (p = 0; p < P_NPARAMS; p++)
        proj.par[p] = (uint32_t)p < n ? OLD_PAR(b, n, -1, p) : r.par[p];
    return 1;
}

int project_load(void)
{
    static union {
        project_t now;
        uint8_t raw[sizeof(project_t)];
    } buf;
    int n;
    memset(&buf, 0, sizeof buf);
    n = plat_store_load(OBJ_PROJ, &buf, sizeof buf);
    if (!(n >= 8 && buf.now.magic == PROJ_MAGIC && buf.now.format != PROJ_FORMAT && from_old(buf.raw, (uint32_t)n)))
        proj = buf.now;
    if (n >= 8 && project_valid())
        return 0;
    project_defaults();
    return -1;
}

int project_save(void)
{
    keep();
    return plat_store_save(OBJ_PROJ, &proj, sizeof proj);
}

void project_piece(int i)
{
    keep();
    proj.piece = (uint8_t)((i % NPIECES + NPIECES) % NPIECES);
    take(&proj.slot[proj.piece]);
}

void project_piece_reset(void)
{
    slot_t s;
    recipe(proj.piece, &s);
    take(&s);
}

void project_apply(void)
{
    int i;
    for (i = 0; i < P_NPARAMS; i++)
        en_set(i, proj.par[i]);
    en_pool(proj.pool);
}
