/* SPDX-License-Identifier: MPL-2.0 */
/* CHorder: the chords of whatever a phone plays through the M-VAVE FM-1, on fm1-base. The app's half of the contract with
 * the platform (base/device/unity.c, base/host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "CHORDER"
#define APP_SPLASH_RGB RGB(255, 170, 60)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity from the keys (lib/touch.h) */
#define APP_USB_ROUTE                    /* the phone's audio is the app's input (plat_usb_audio_in) */
#define APP_USB_STATS                    /* whether the phone has its stream open (plat_usb_audio_stats) */
#define APP_CANVAS_PX (240u * 104u)      /* the tallest strip drawn: the chord's (the pool holds the delay line too) */

/* the store: the settings, the chord sheet, the panel calibration (the platform's), and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_SHEET, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u}

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* the host simulator's checks (host/plat_host.c "expect") */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
