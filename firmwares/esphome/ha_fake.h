/* SPDX-License-Identifier: GPL-3.0-only */
/* The simulator's stand-in for ESPHome (the real one is tested apart, with Home Assistant's client: tests/api_test.sh).
 * What the app tells it is kept for "expect"; what Home Assistant would do comes as SysEx:
 *   F0 7D 45 05 LIST I LEVEL name F7  a list's entry (LEVEL 7F: not known; a status: name=value)
 *   F0 7D 45 06 LIST N F7  its length    F0 7D 45 07 INTENSITY HI LO F7  the power (HI x 128 + LO W)    F0 7D 45 08 ON F7
 *   F0 7D 45 01 N F7  N connections     F0 7D 45 02 text F7    F0 7D 45 03 K V F7  knob K to V     F0 7D 45 04 N F7  tune */
#pragma once
static struct {
    uint32_t addr, keys, buttons;
    int key, button, knob, value, clients, what, number, hvalue, symphony;
    uint32_t hellos, house;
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
void esph_house(int what, int number, int value)
{
    if (what == HE_HELLO) {
        ha.hellos++;
        return;
    }
    ha.what = what, ha.number = number, ha.hvalue = value, ha.house++;
}
void esph_symphony(int on) { ha.symphony = on; }
int esph_clients(void) { return ha.addr ? ha.clients : 0; }
int app_sysex(const uint8_t *p, uint32_t n)
{
    char t[128];
    uint32_t i;
    if (n < 3u || (n < 4u && p[2] != 2u) || p[0] != 0x7Du || p[1] != 0x45u)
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
    if (p[2] == 5u && n > 6u) {
        char *v = t;
        for (i = 0; i + 6u < n && i < sizeof t - 1u; i++)
            t[i] = (char)p[6u + i];
        t[i] = 0;
        while (*v && *v != '=')
            v++;
        if (*v)
            *v++ = 0;
        fm1p_house(p[3], p[4], t, p[5] == 0x7Fu ? -1 : p[5], v);
    }
    if (p[2] == 6u)
        fm1p_house_n(p[3], p[4]);
    if (p[2] == 7u)
        fm1p_power(p[4] * 128 + p[5], p[3]);
    if (p[2] == 8u)
        fm1p_symphony(p[3]);
    return 1;
}
