/* SPDX-License-Identifier: GPL-3.0-only */
/* ESPHOME: the FM-1 as an ESPHome device in Home Assistant, on fm1-base. The app's half of the contract with the platform
 * (base/device/unity.c, base/host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "ESPHOME"
#define APP_SPLASH_RGB RGB(24, 188, 242)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_CANVAS_PX (240u * 114u)      /* the tallest strip drawn */
#define APP_RESTART
#ifdef PLAT_HOST
#define APP_SYSEX                        /* the simulator's Home Assistant (ha_fake.h) */
#endif

/* the store: the panel calibration (the platform's), Bluetooth's address (the radio is Bluetooth's), the Wi-Fi networks,
 * the symphony chosen */
enum { OBJ_PANEL, OBJ_BLE, OBJ_WIFI, OBJ_SONG, OBJ_NOBJ };
#define APP_STORE_MAP {0xDC000u, 0xDE000u, 0xDA000u, 0xD8000u}
#define APP_OVERLOAD                     /* the symphony plays with fewer voices when the render runs short of time */

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
void app_overload(void);
int app_sysex(const uint8_t *p, uint32_t n);

/* the host simulator's checks (host/plat_host.c "expect") */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
