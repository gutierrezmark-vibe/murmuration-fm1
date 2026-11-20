/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal, Nick Culbertson
 * Copyright (C) 2026 Mark Gutierrez (Murmuration 2's changes) */
/* Murmuration 2 (Murmur): bouncing notes in a night sky, on Mighty Arp's FM synth (its arp, sequencer and keys modes
 * kept). Forked from Mighty Arp by Nick Culbertson, itself from fm1-base's template. This header is the app's half of the contract with the platform (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "MURMUR"
#define APP_SPLASH_RGB RGB(150, 205, 255)   /* pale sky blue */
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity and pressure from the keys (lib/touch.h) */
#define APP_OVERLOAD                     /* the render ran late: app_overload sheds voices */
#define APP_SPLASH                       /* the boot screen is app_splash's */
#define APP_CANVAS_PX (240u * 120u)      /* Murmuration 3: the canvas 240 x 120 (fm1-base's is 240 x 144): 11.5 KB of the
                                          * pool back for the multi-part engine; every screen draws in bands of 120 */

/* the store: the app's settings and the panel calibration (the platform's), and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_USER, OBJ_NOBJ };   /* OBJ_USER: the 16 user sounds */
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDA000u}

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message on the screen and to a screen reader */
void app_overload(void);
void app_splash(void);

/* the host simulator's checks (host/plat_host.c "expect") */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
