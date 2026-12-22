/* SPDX-License-Identifier: GPL-3.0-only */
/* Between the app (C, in fm1-base's unity build) and ESPHome (C++, compiled apart by port/build_port.py). Everything
 * here runs in the main loop; nothing in an interrupt. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* ESPHome, called by the app */
void esph_start(void);                                       /* once, before the first esph_loop */
void esph_loop(void);                                        /* once a main-loop pass */
void esph_address(uint32_t ip, uint32_t mask, uint32_t gw);  /* the station's address, host order; 0: no network */
void esph_ip_in(const uint8_t *ip, uint32_t n);              /* an IPv4 packet for lwIP */
void esph_key(int key, int down);                            /* 0 (F3) .. 26 (G5) */
void esph_button(int b);                                     /* B_*: pressed */
void esph_knob(int k, int value);                            /* knob 0..3 turned: 0..100 */
void esph_chord(const char *name);                           /* "" when let go */
int esph_clients(void);                                      /* Home Assistant connections */
/* the memory ESPHome and lwIP allocate from (port/device/libc.c): the app's, in the pool */
extern uint32_t esph_heap[];
#define ESPH_HEAP 40960u
uint32_t esph_heap_low(void);                                /* the least it ever had free, bytes */
/* the FM-1, called by ESPHome */
uint64_t fm1p_us(void);
void fm1p_rand(uint8_t *p, uint32_t n);
void fm1p_mac(uint8_t mac[6]);
void fm1p_ip_out(const uint8_t *ip, uint32_t n);             /* an IPv4 packet to the network, at most ESPH_MTU */
void fm1p_text(const char *s);                               /* the text on the screen */
void fm1p_knob(int k, int value);                            /* Home Assistant set a knob */
void fm1p_tune(int n);
void fm1p_die(const char *why);                              /* no way on (out of memory): the crash screen */
#define ESPH_MTU 544u                                        /* wifi_own.c's transmit buffer: 576 B, 32 of headers */
#ifdef __cplusplus
}
#endif
