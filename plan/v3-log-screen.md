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
