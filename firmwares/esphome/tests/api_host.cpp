// SPDX-License-Identifier: GPL-3.0-only
// The real ESPHome half (libesph.a: ESPHome, lwIP, port/) and wifi_ip.c on this computer, behind a TUN interface instead
// of the radio (frames.c): tests/api_test.py talks to it with Home Assistant's own client. Root only (it makes the interface).
//   api_host   the computer is 10.77.0.1, the FM-1 10.77.0.2; commands on stdin (key N, button N, knob I V, chord X,
//              house WHAT N V, net 0|1), what Home Assistant did on stdout
#include <arpa/inet.h>
#include <fcntl.h>
#include <linux/if_tun.h>
#include <net/if.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>
extern "C" size_t __sanitizer_get_current_allocated_bytes();  // (AddressSanitizer)
#include "esph.h"

extern "C" void air_up(uint32_t ip);
extern "C" void air_in(const uint8_t *ip, uint32_t n);
extern "C" const uint8_t *air_out(const uint8_t *ip, uint32_t *n);
extern "C" void (*const esph_ctors[])(void) = {nullptr};  // (the computer's C library runs them)

static int s_tun;
static unsigned s_out_max;

uint64_t fm1p_us(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000ull + t.tv_nsec / 1000;
}
void fm1p_rand(uint8_t *p, uint32_t n) { (void) !getrandom(p, n, 0); }
void fm1p_mac(uint8_t mac[6]) {
  static const uint8_t m[6] = {2, 0, 0, 0xAB, 0xCD, 0xEF};
  memcpy(mac, m, 6);
}
void fm1p_ip_out(const uint8_t *ip, uint32_t n) {
  if (n > ESPH_MTU)
    abort();
  if (n > s_out_max)
    s_out_max = n;
  const uint8_t *out = air_out(ip, &n);
  if (n)
    (void) !write(s_tun, out, n);
}
void fm1p_text(const char *s) { printf("text %s\n", s); }
void fm1p_knob(int k, int v) { printf("knob %d %d\n", k, v); }
void fm1p_tune(int n) { printf("tune %d\n", n); }
void fm1p_house(int list, int i, const char *name, int level, const char *value) {
  printf("house %d %d %s %d %s\n", list, i, name, level, value);
}
void fm1p_house_n(int list, int n) { printf("house_n %d %d\n", list, n); }
void fm1p_power(int watt, int intensity) { printf("power %d %d\n", watt, intensity); }
void fm1p_symphony(int on) {
  printf("symphony %d\n", on);
  esph_symphony(on);
}
void fm1p_die(const char *why) {
  printf("die %s\n", why);
  abort();
}

static void die(const char *s) {
  perror(s);
  exit(2);
}
static void tun(void) {
  struct ifreq r = {};
  if ((s_tun = open("/dev/net/tun", O_RDWR | O_NONBLOCK)) < 0)
    die("/dev/net/tun");
  strcpy(r.ifr_name, "fm1t");
  r.ifr_flags = IFF_TUN | IFF_NO_PI;
  if (ioctl(s_tun, TUNSETIFF, &r) < 0)
    die("TUNSETIFF");
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  auto *a = (struct sockaddr_in *) &r.ifr_addr;
  a->sin_family = AF_INET;
  inet_aton("10.77.0.1", &a->sin_addr);
  if (ioctl(s, SIOCSIFADDR, &r) < 0)
    die("SIOCSIFADDR");
  inet_aton("255.255.255.0", &a->sin_addr);
  if (ioctl(s, SIOCSIFNETMASK, &r) < 0)
    die("SIOCSIFNETMASK");
  r.ifr_flags = IFF_UP | IFF_RUNNING | IFF_MULTICAST;
  if (ioctl(s, SIOCSIFFLAGS, &r) < 0)
    die("SIOCSIFFLAGS");
  close(s);
}

static void net(int on) {
  air_up(on ? 0x0A4D0002 : 0);
  esph_address(on ? 0x0A4D0002 : 0, 0xFFFFFF00, 0x0A4D0001);
}

int main(void) {
  static uint8_t b[2048];
  static char line[256];
  size_t ln = 0;
  setvbuf(stdout, nullptr, _IOLBF, 0);
  tun();
  const size_t none = __sanitizer_get_current_allocated_bytes();
  size_t most = 0;  // what ESPHome has allocated, at its most (with the computer's longer pointers)
  esph_start();
  net(1);
  printf("ready\n");
  int was = 0;
  for (;;) {
    struct pollfd p[2] = {{s_tun, POLLIN, 0}, {0, POLLIN, 0}};
    poll(p, 2, 2);
    for (int i = 0; i < 6; i++) {  // (as wl_poll: at most 6 frames a pass)
      const ssize_t n = read(s_tun, b, sizeof b);
      if (n <= 0)
        break;
      if (b[0] >> 4 == 4 && n <= 992)  // (wifi_own.c's receive buffer)
        air_in(b, n);
    }
    if (p[1].revents) {
      char c;
      if (read(0, &c, 1) != 1) {
        printf("out_max %u\nheap_max %zu\n", s_out_max, most);
        return 0;
      }
      if (c != '\n') {
        if (ln < sizeof line - 1)
          line[ln++] = c;
      } else {
        int x = 0, y = 0, z = 0;
        line[ln] = 0;
        ln = 0;
        if (sscanf(line, "key %d", &x) == 1)
          esph_key(x, 1);
        else if (sscanf(line, "button %d", &x) == 1)
          esph_button(x);
        else if (sscanf(line, "knob %d %d", &x, &y) == 2)
          esph_knob(x, y);
        else if (!strncmp(line, "chord ", 6))
          esph_chord(line + 6);
        else if (sscanf(line, "house %d %d %d", &x, &y, &z) == 3)
          esph_house(x, y, z);
        else if (sscanf(line, "net %d", &x) == 1)
          net(x);
      }
    }
    esph_loop();
    const size_t now = __sanitizer_get_current_allocated_bytes() - none;
    if (now > most)
      most = now;
    if (esph_clients() != was)
      printf("clients %d\n", was = esph_clients());
  }
}
