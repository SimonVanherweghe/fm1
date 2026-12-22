/* SPDX-License-Identifier: GPL-3.0-only */
/* fm1-base's IP layer with TCP beside it: this file comes before base/wifi's on the include path (wifi_own.c includes
 * "wifi_ip.c"), takes base's as it is and puts lwIP next to it. ARP, DHCP and the membership of the mDNS group stay base's;
 * TCP and ping to our address, and mDNS (UDP 5353), go to lwIP (port/net.cpp). lwIP's own packets leave by esph_out. */
#define wifi_ip_early_filter base_early_filter
#define wifi_ip_rx_frame base_rx_frame
#include "../../base/wifi/wifi_ip.c"
#undef wifi_ip_early_filter
#undef wifi_ip_rx_frame
#include "esph.h"

/* the frame's IPv4 packet when it is lwIP's, its length in *n; else 0 */
static const uint8_t *esph_packet(const struct wifi_ip *wip, const uint8_t *f, uint32_t len, uint32_t *n)
{
    uint32_t h, ihl, dst;
    const uint8_t *ip;
    if (!f || !wip->ip || wip->ap || len < 26u || (f[0] & 0x0Cu) != 0x08u)
        return 0;
    h = ((f[0] & 0x80u) ? 26u : 24u) + 8u;
    if (len < h + 20u || wip_read_u32_be(f + h - 8u) != 0xAAAA0300u || wip_read_u32_be(f + h - 4u) != 0x00000800u)
        return 0;
    ip = f + h;
    ihl = (ip[0] & 15u) * 4u;
    *n = wip_read_u16_be(ip + 2);
    if ((ip[0] >> 4) != 4u || ihl < 20u || *n < ihl + 8u || *n > len - h)
        return 0;
    dst = wip_read_u32_be(ip + 16);
    if (dst == wip->ip)
        return ip[9] == 6u || ip[9] == 1u || (ip[9] == 17u && wip_read_u16_be(ip + ihl + 2u) == 5353u) ? ip : 0;
    return dst == 0xE00000FBu && ip[9] == 17u && wip_read_u16_be(ip + ihl + 2u) == 5353u ? ip : 0;
}

int wifi_ip_early_filter(const struct wifi_ip *wip, const uint8_t *frame, uint32_t len)
{
    uint32_t n;
    return esph_packet(wip, frame, len, &n) ? 1 : base_early_filter(wip, frame, len);
}

int wifi_ip_rx_frame(struct wifi_ip *wip, const uint8_t *frame, uint32_t len, int64_t now_us, uint8_t *tx_buf, uint32_t *tx_len)
{
    uint32_t n;
    const uint8_t *ip = wip ? esph_packet(wip, frame, len, &n) : 0;
    if (!ip)
        return base_rx_frame(wip, frame, len, now_us, tx_buf, tx_len);
    if (ip[9] == 6u)                     /* whoever talks TCP to us (or the router it came through) gets our answers */
        arp_cache_insert(wip, wip_read_u32_be(ip + 12), frame + 16);     /* (FromDS: the third address is the sender's) */
    esph_ip_in(ip, n);
    return 0;
}

/* an IPv4 packet of lwIP's as a frame at tx (wifi_own.c's buffer: 576 bytes): its length, 0 when it cannot go */
static uint32_t esph_out(struct wifi_ip *wip, const uint8_t *ip, uint32_t n, uint8_t *tx)
{
    uint8_t mac[6];
    uint32_t h;
    if (!wip->ip || n < 20u || n > ESPH_MTU || !get_dst_mac(wip, wip_read_u32_be(ip + 16), mac))
        return 0;
    h = build_80211_data_hdr(wip, mac, 0x0800u, tx);
    memcpy(tx + h, ip, n);
    return h + n;
}
