/* SPDX-License-Identifier: GPL-3.0-only */
/* The simulator's stand-in for ESPHome (the real one is tested apart, with Home Assistant's client: tests/api_test.sh).
 * What the app tells it is kept for "expect"; what Home Assistant would do comes as SysEx:
 *   F0 7D 45 01 N F7  N connections     F0 7D 45 02 text F7    F0 7D 45 03 K V F7  knob K to V     F0 7D 45 04 N F7  tune */
#pragma once
static struct {
    uint32_t addr, keys, buttons;
    int key, button, knob, value, clients;
    char chord[12];
} ha;
void esph_start(void) {}
void esph_loop(void) {}
void esph_address(uint32_t ip, uint32_t mask, uint32_t gw) { ha.addr = ip; (void)mask, (void)gw; }
void esph_ip_in(const uint8_t *ip, uint32_t n) { (void)ip, (void)n; }
void esph_key(int k, int down) { if (down) ha.key = k, ha.keys++; }
void esph_button(int b) { ha.button = b; ha.buttons++; }
void esph_knob(int k, int v) { ha.knob = k; ha.value = v; }
void esph_chord(const char *s)
{
    uint32_t i;
    for (i = 0; s[i] && i < sizeof ha.chord - 1u; i++)
        ha.chord[i] = s[i];
    ha.chord[i] = 0;
}
int esph_clients(void) { return ha.addr ? ha.clients : 0; }
int app_sysex(const uint8_t *p, uint32_t n)
{
    char t[128];
    uint32_t i;
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x45u)
        return 0;
    if (p[2] == 1u)
        ha.clients = p[3];
    if (p[2] == 2u) {
        for (i = 0; i + 3u < n && i < sizeof t - 1u; i++)
            t[i] = (char)p[3u + i];
        t[i] = 0;
        fm1p_text(t);
    }
    if (p[2] == 3u)
        fm1p_knob(p[3], p[4]);
    if (p[2] == 4u)
        fm1p_tune(p[3]);
    return 1;
}
