// SPDX-License-Identifier: GPL-3.0-only
// lwIP on fm1-base's own Wi-Fi stack: IPv4 packets in and out. The radio, WPA2, DHCP and ARP stay fm1-base's; lwIP
// brings TCP, for ESPHome's API, and mDNS, so that Home Assistant finds the FM-1 by itself.
#include <cstring>
#include "esph.h"
#include "esphome/components/mdns/mdns_component.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "lwip/apps/mdns.h"
#include "lwip/igmp.h"
#include "lwip/init.h"
#include "lwip/ip.h"
#include "lwip/netif.h"
#include "lwip/timeouts.h"

static struct netif s_if;
static bool s_mdns;

extern "C" uint32_t sys_now(void) { return esphome::millis(); }
extern "C" uint32_t esph_rand32(void) {
  uint32_t r;
  fm1p_rand(reinterpret_cast<uint8_t *>(&r), sizeof r);
  return r;
}

static err_t if_output(struct netif *, struct pbuf *p, const ip4_addr_t *) {
  static uint8_t buf[ESPH_MTU];
  if (p->tot_len > sizeof buf)
    return ERR_BUF;
  pbuf_copy_partial(p, buf, p->tot_len, 0);
  fm1p_ip_out(buf, p->tot_len);
  return ERR_OK;
}
static err_t if_init(struct netif *n) {
  n->name[0] = 'f';
  n->name[1] = 'm';
  n->mtu = ESPH_MTU;
  n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_IGMP;
  n->output = if_output;
  return ERR_OK;
}
static err_t no_group_filter(struct netif *, const ip4_addr_t *, enum netif_mac_filter_action) { return ERR_OK; }

extern "C" void esph_net_start(void) {
  lwip_init();
  netif_add_noaddr(&s_if, nullptr, if_init, ip_input);
  netif_set_igmp_mac_filter(&s_if, no_group_filter);
  netif_set_default(&s_if);
  mdns_resp_init();
}
extern "C" void esph_net_loop(void) { sys_check_timeouts(); }

extern "C" void esph_address(uint32_t ip, uint32_t mask, uint32_t gw) {
  ip4_addr_t a, m, g;
  a.addr = lwip_htonl(ip);
  m.addr = lwip_htonl(mask);
  g.addr = lwip_htonl(gw);
  if (ip == 0) {
    netif_set_link_down(&s_if);
    netif_set_down(&s_if);
    netif_set_addr(&s_if, &a, &m, &g);
    return;
  }
  netif_set_addr(&s_if, &a, &m, &g);
  netif_set_up(&s_if);
  netif_set_link_up(&s_if);
  if (s_mdns)
    mdns_resp_restart(&s_if);
}
extern "C" void esph_ip_in(const uint8_t *ip, uint32_t n) {
  struct pbuf *p = pbuf_alloc(PBUF_RAW, n, PBUF_POOL);
  if (p == nullptr)
    return;  // full: TCP sends it again
  pbuf_take(p, ip, n);
  if (s_if.input(p, &s_if) != ERR_OK)
    pbuf_free(p);
}

namespace esphome::mdns {

// lwIP asks for the TXT records at every answer, ESPHome's list is gone after setup: "key=value", kept here
static char s_txt[10][64];
static int s_txt_n;

static void txt(struct mdns_service *service, void *) {
  for (int i = 0; i < s_txt_n; i++)
    mdns_resp_add_service_txtitem(service, s_txt[i], strlen(s_txt[i]));
}
void MDNSComponent::setup() {
  this->setup_buffers_and_register_([](MDNSComponent *, StaticVector<MDNSService, MDNS_SERVICE_COUNT> &services) {
    static_assert(MDNS_SERVICE_COUNT == 1, "one service: the api's (lwipopts.h MDNS_MAX_SERVICES)");
    const char *name = App.get_name().c_str();
    auto &s = services[0];
    for (const auto &t : s.txt_records) {
      if (s_txt_n < 10)
        snprintf(s_txt[s_txt_n++], sizeof s_txt[0], "%s=%s", MDNS_STR_ARG(t.key), MDNS_STR_ARG(t.value));
    }
    mdns_resp_add_netif(&s_if, name);
    mdns_resp_add_service(&s_if, name, MDNS_STR_ARG(s.service_type), DNSSD_PROTO_TCP, s.port.value(), txt, nullptr);
    s_mdns = true;
  });
}
void MDNSComponent::on_shutdown() {}

}  // namespace esphome::mdns
