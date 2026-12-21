/* SPDX-License-Identifier: MPL-2.0 */
/* PARTITUUR: what you play on the M-VAVE FM-1, drawn as sheet music by an HP 7475A pen plotter, on fm1-base. The app's
 * half of the contract with the platform (base/device/unity.c, base/host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "PARTITUUR"
#define APP_SPLASH_RGB RGB(120, 170, 255)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity from the keys (lib/touch.h) */
#define APP_SYSEX                        /* the plotter's page on a computer (plotter.h) */
#define APP_CANVAS_PX (240u * 144u)
#ifndef PLAT_HOST
#define FELUCCA_USB_HOST_MSC 1           /* felucca-bsp's bulk transport, for a USB-to-serial adapter (usbser.h) */
#endif

/* the store: the settings, the panel calibration (the platform's), and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
int app_sysex(const uint8_t *p, uint32_t n);

/* the host simulator's checks (host/plat_host.c "expect") */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
