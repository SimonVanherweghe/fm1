/* SPDX-License-Identifier: MPL-2.0 */
/* What a heart rate sensor or a foot pod sends (Bluetooth SIG: Heart Rate Service 0x180D, Running Speed and Cadence
 * Service 0x1814), read from its notifications. The Bluetooth interrupts write (sensor_gattc.c), the main loop reads
 * (sensors.h): each value is one word, its counter after it. */
#ifndef SENSOR_RX_H
#define SENSOR_RX_H
#include <stdint.h>

#define SN_HR 1u                         /* the link has a heart rate, running speed and cadence */
#define SN_RSC 2u
#define SN_UUID_HR_SVC 0x180Du
#define SN_UUID_HR 0x2A37u
#define SN_UUID_RSC_SVC 0x1814u
#define SN_UUID_RSC 0x2A53u

static volatile uint32_t sn_hr_w, sn_hr_n;       /* beats a minute (0: no skin contact); notifications so far */
static volatile uint32_t sn_rsc_w, sn_rsc_n;     /* speed (1/256 m/s) << 16 | cadence as sent; notifications so far */
static volatile uint8_t sn_have;                 /* SN_*: what the link's sensor was subscribed to */

/* Heart Rate Measurement: flags (bit 0: the rate in 16 bits; bits 1-2: 2 no contact, 3 contact), the rate, ... */
static void sn_rx_hr(const uint8_t *p, uint32_t n)
{
    uint32_t v;
    if (n < 2u || ((p[0] & 1u) && n < 3u))
        return;
    v = p[1];
    if (p[0] & 1u)
        v |= (uint32_t)p[2] << 8;
    if ((p[0] & 6u) == 4u || v > 250u)
        v = 0;
    sn_hr_w = v;
    sn_hr_n = sn_hr_n + 1u;
}

/* RSC Measurement: flags, instantaneous speed (16 bits, 1/256 m/s), instantaneous cadence (8 bits, 1/min), ... */
static void sn_rx_rsc(const uint8_t *p, uint32_t n)
{
    if (n < 4u)
        return;
    sn_rsc_w = ((uint32_t)p[1] | (uint32_t)p[2] << 8) << 16 | p[3];
    sn_rsc_n = sn_rsc_n + 1u;
}
#endif
