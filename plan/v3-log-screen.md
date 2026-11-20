# v3 ORRERY: screen agent log

Branch `v3-screen` (from origin/v3-orrery). Owns: firmware/app/orrery_screen*.c/.h, firmware/tests/host/screen_*,
firmware/docs/img/v3-preview-*, this log.

- 2026-11-16 11:22 started: worktree made, read spec + app.c drawing (canvas max 240x144 px: full screen = 2 bands of 120 rows; FONT_L/M are capitals+digits only, so chord quality like 'm9' goes in FONT_B).
- 2026-11-16 12:23 host shim (copies of gfx.c canvas/text + app.c knob arcs), Barlow font header (same set the app build makes), stand-in orrery.h until the composer's lands.
- 2026-11-16 12:29 first orrery_screen.c + preview harness (screen_preview.c/.sh, PNG writer, screen_sheet.py contact sheets). Builds clean with -Werror; frames render. Next: stronger per-world identity, nebula, flare tone, planet lighting.
- 2026-11-16 12:31 iteration 2: per-world sun signatures (NEBULA violet glow, PULSAR sweeping beams, AURORA curtains, ECLIPSE black disc + diamond ring, TIDES ripples, SOLSTICE big gold sun + god-rays, QUASAR jets, VOID cold small sun), 64x64 nebula with filaments, warm flare (no grey wash), alignment axis, lit planets with rims, comet fan tail.
- 2026-11-16 12:32 soft glass under the knob row and part card; state struct renamed orsc (no clash risk).
- 2026-11-16 13:40 bands now 72 rows, double-buffered in the two halves of the 240x144 canvas: each band is drawn while the previous one's SPI transfer runs (lcd_blit waits for the transfer before it). The panel's SPI is ~44 MHz effective, ~21 ms per full screen, so this hides most of the drawing behind the transfer instead of waiting ~10 ms idle.
- 2026-11-16 13:41 cost work: sky loop integer DDA with a padded ramp (no clamp), all per-pixel colour mixing integer (spheres, sun disc, aurora), flare bloom radius capped (peak 99k -> 81k blended px, fade 66k -> 52k). Calm ~17k, busy ~20k, alignment ~28k blended px a frame on top of the 57.6k-px sky pass.
- 2026-11-16 (screen) section name glows gold for 2.5 s when the section changes; orr_knob_t.value is 24 chars (param_text's room).

## How app.c should call the screen (for the firmware agent; I don't edit app.c)
```c
/* after knob_draw / kn_small / mix565 / par_name / param_text / par_frac, before draw(): */
#include "orrery_screen.c"
/* app_ui_init(), after knobs_init(): */      orr_screen_init();
/* draw(): */                                 if (IS_ORR_PAGE(ui.page)) { orr_draw(now); return; }
static void orr_draw(uint32_t now)
{
    static orr_screen_in_t in;                /* (static: no memset needed) */
    const page_t *pg = &PAGE[ui.page];
    uint32_t i;
    in.now = now;
    in.knob_page = ui.page == PG_ORR2;
    in.show_knobs = in.knob_page;             /* HOME 2 always shows its knobs; HOME while one moved lately */
    for (i = 0; i < 4u; i++) {
        uint32_t p = pg->p[i];
        if (ui.turned_at[i] && now - ui.turned_at[i] < 2500u)
            in.show_knobs = 1;
        in.knob[i].name = par_name(p);
        param_text(p, in.knob[i].value);
        in.knob[i].frac = (int16_t)par_frac(p, 240);
        in.knob[i].lit = ui.turned_at[i] && now - ui.turned_at[i] < 400u;
    }
    in.part = set.part;                       /* ORR_PART_SUN .. ORR_PART_DRUMS (0..4) */
    in.part_ms = ui.part_at ? now - ui.part_at : ORR_NEVER;     /* ARP pressed (ui.part_at: new, set to now there) */
    in.world_ms = ui.world_at ? now - ui.world_at : ORR_NEVER;  /* ALGO turned the world */
    in.align_ms = ui.align_at ? now - ui.align_at : ORR_NEVER;  /* REC (ALIGN) pressed */
    orr_screen_draw(&the_view_snapshot, &in);
}
/* app_frame(): on the ORRERY pages, redraw every 33 ms (as bounce_sky does: `now - last_frame >= 33u`), and at once
 * on ui.redraw. The screen leaves its last band's transfer running; the next cv_begin's lcd_sync waits for it. */
```
Words for the screen reader: orr_screen_part_name(part) gives "SUN", "PLANETS", "MOON", "COMET", "DRUMS".
- 2026-11-16 13:43 paler moon with its own faint orbit. First previews in firmware/docs/img/v3-preview-*.png (from the scripted stand-in view; to be redone from the real composer when it lands).
- 2026-11-16 13:44 a golden ring rolls out from the sun on every chord change (1.8 s); a shooting star now and then (0.65 s, about every 9 s). Preview scene chord-change.
- 2026-11-16 13:44 ORR_SCREEN_PLAIN_SKY (compile flag): the sky's gradient without the nebula, a fallback if the emulator shows the screen too costly.
- 2026-11-16 13:45 merged origin/v3-composer: orrery.h is real now (it matches the stand-in; stand-in deleted). Uses presence (planets fade in/out: size, orbit, halo, trail, beads), beat_phase 0..4, sections DAWN..AFTERGLOW; player tags under the chord: HELD CHORD / TUNE + a dot a note / CANON. Fixed: no chord flash/ring on the first frame. orrery.c not landed yet: harness still scripted.
- 2026-11-16 13:46 harness: real-composer path ready (SCREEN_REAL_COMPOSER, auto when app/orrery/orrery.c exists): per world 120 s from the start, ALIGN at 70 s, frames w<N>-calm/-busy/-buildup/-flare/-flarefade/-late.
- 2026-11-20 12:04 merged origin/v3-composer (orrery.c landed). Harness: (double)ORR_SR fix; real-composer run renders all 8 worlds (120 s each, ALIGN at 70 s; a flare caught in every world); "busy" capture no longer lands on a flare. SOLSTICE trimmed to cost like the others (halo radius, 5 god-ray lines; busy 52k -> 37k blended px). Real-data cost: calm 12-23k, busy 24-37k, build-up 26-37k, flare peak 74-93k blended px a frame (+ the 57.6k-px sky pass). Docs previews redone from the real composer: v3-preview-{calm,busy,buildup,flare,flare-fade,late,eclipse,quasar,worlds,moments}.png; UI cards from the scripted view: v3-preview-{knobs,world-card,part-planets,align,chord-change}.png.
