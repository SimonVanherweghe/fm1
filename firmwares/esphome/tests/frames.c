/* SPDX-License-Identifier: GPL-3.0-only */
/* api_host's radio: the computer's packets as the access point's 802.11 frames through wifi_ip.c, as wifi_own.c's wl_rx
 * hands them over, and ESPHome's back out of the frames it sends. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../wifi_ip.c"

static const uint8_t AP[6] = {2, 1, 1, 1, 1, 1}, US[6] = {2, 0, 0, 0xAB, 0xCD, 0xEF}, PC[6] = {2, 7, 7, 7, 7, 7};
static struct wifi_ip wip;
static uint8_t tx[576];

static void must(int ok, const char *what)
{
    if (!ok) {
        printf("frames: %s\n", what);
        abort();
    }
}
void air_up(uint32_t ip)
{
    wifi_ip_init(&wip, US, AP, 0);
    wip.ip = ip;
    wip.netmask = 0xFFFFFF00u;
    wip.dhcp_state = WIFI_IP_DHCP_BOUND;
    wifi_ip_join(&wip, 0xE00000FBu);
}
/* a packet from the computer: data to the station, from the access point, with a QoS header every other time */
void air_in(const uint8_t *ip, uint32_t n)
{
    static uint8_t f[2100];
    static uint32_t k;
    const uint32_t h = ++k & 1u ? 24u : 26u;
    uint32_t tl = 0;
    static const uint8_t LLC[8] = {0xAA, 0xAA, 3, 0, 0, 0, 8, 0};
    memset(f, 0, 32);
    f[0] = h == 26u ? 0x88 : 0x08;
    f[1] = 2;
    memcpy(f + 4, US, 6);
    memcpy(f + 10, AP, 6);
    memcpy(f + 16, PC, 6);
    memcpy(f + h, LLC, 8);
    memcpy(f + h + 8, ip, n);
    if (wifi_ip_early_filter(&wip, f, h + 8 + n))
        must(wifi_ip_rx_frame(&wip, f, h + 8 + n, 0, tx, &tl) != 1, "an answer of the IP layer's own");
}
/* a packet of ESPHome's: the IP packet in its frame, *n its length (0: it did not go) */
const uint8_t *air_out(const uint8_t *ip, uint32_t *n)
{
    static const uint8_t MDNS[6] = {1, 0, 0x5E, 0, 0, 0xFB};
    const uint32_t len = esph_out(&wip, ip, *n, tx);
    if (!len) {
        *n = 0;
        return tx;
    }
    must(len == *n + 32u && len <= sizeof tx, "the length");
    must(tx[0] == 8 && tx[1] == 1 && !memcmp(tx + 4, AP, 6) && !memcmp(tx + 10, US, 6), "the header");
    must(!memcmp(tx + 16, ip[16] == 224 ? MDNS : PC, 6), "to the wrong address");
    return tx + 32;
}
