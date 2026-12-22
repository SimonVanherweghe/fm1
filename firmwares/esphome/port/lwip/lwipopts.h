/* SPDX-License-Identifier: GPL-3.0-only */
/* lwIP for the FM-1: no threads (its raw API, from the main loop), IPv4, TCP and mDNS. DHCP and ARP are fm1-base's. */
#pragma once
/* (JieLi's library has an lwip_init too: base/tools/build.py takes that name as a sign of it. This is lwIP itself.) */
#define lwip_init esph_lwip_init
#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define LWIP_IPV6 0
#define LWIP_ARP 0
#define LWIP_ETHERNET 0
#define LWIP_DHCP 0
#define LWIP_ACD 0
#define LWIP_AUTOIP 0
#define LWIP_DNS 0
#define LWIP_IGMP 1
#define LWIP_RAW 0
#define IP_REASSEMBLY 0
#define IP_FRAG 0
#define LWIP_STATS 0
#define SO_REUSE 1
#define LWIP_TCP_KEEPALIVE 1
#define MEM_ALIGNMENT __SIZEOF_POINTER__
#define MEM_SIZE 8192
#define TCP_MSS 504
#define TCP_WND (4 * TCP_MSS)
#define TCP_SND_BUF (6 * TCP_MSS)
#define TCP_SND_QUEUELEN 16
#define MEMP_NUM_TCP_SEG 24
#define MEMP_NUM_TCP_PCB 6
#define MEMP_NUM_TCP_PCB_LISTEN 2
#define MEMP_NUM_UDP_PCB 3
#define MEMP_NUM_PBUF 12
#define PBUF_POOL_SIZE 10
#define PBUF_POOL_BUFSIZE 600
#define LWIP_MDNS_RESPONDER 1
#define LWIP_MDNS_SEARCH 0
#define MDNS_MAX_SERVICES 1
#define MDNS_MAX_STORED_PKTS 1
#define LWIP_NUM_NETIF_CLIENT_DATA 1
#define MEMP_NUM_SYS_TIMEOUT 16
#define LWIP_TIMEVAL_PRIVATE 0
#define LWIP_PROVIDE_ERRNO 0
