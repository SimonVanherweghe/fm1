/* SPDX-License-Identifier: MPL-2.0 */
/* The octets between the Bluetooth interrupts (car_gattc.c) and the main loop (car.h): what the car sends in a ring, what
 * goes to the car one message at a time. Each side writes its own counters, the data before them. */
#ifndef CAR_RX_H
#define CAR_RX_H
#include <stdint.h>

#define CAR_RX 2048u                     /* (a power of two) two of the longest messages */
#define CAR_TX 330u
static uint8_t car_rx[CAR_RX], car_tx[CAR_TX];
static volatile uint32_t car_rx_w, car_rx_r;     /* octets so far: written by the interrupts, read by the main loop */
static volatile uint32_t car_rx_lost;            /* pieces for which there was no room */
static volatile uint32_t car_tx_n;               /* the message waiting, 0 none: set by the main loop, cleared by the
                                                  * interrupts once the car has it all */

static void car_rx_put(const uint8_t *p, uint32_t n)
{
    uint32_t w = car_rx_w;
    if (n > CAR_RX - (w - car_rx_r)) {
        car_rx_lost = car_rx_lost + 1u;
        return;
    }
    while (n--)
        car_rx[w++ % CAR_RX] = *p++;
    car_rx_w = w;
}
static uint32_t car_rx_get(uint8_t *p, uint32_t max)
{
    uint32_t r = car_rx_r, n = car_rx_w - r, i;
    if (n > max)
        n = max;
    for (i = 0; i < n; i++)
        p[i] = car_rx[r++ % CAR_RX];
    car_rx_r = r;
    return n;
}
static int car_tx_put(const uint8_t *p, uint32_t n)      /* 0: the last one is not away yet */
{
    uint32_t i;
    if (car_tx_n || !n || n > CAR_TX)
        return 0;
    for (i = 0; i < n; i++)
        *(volatile uint8_t *)&car_tx[i] = p[i];
    car_tx_n = n;
    return 1;
}
#endif
