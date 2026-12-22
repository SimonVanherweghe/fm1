/* SPDX-License-Identifier: GPL-3.0-only */
/* ESPHOME: the FM-1 as an ESPHome device. ESPHome itself (esphome.yaml, components/fm1) is compiled apart by
 * port/build_port.py and runs in this main loop (esph.h); its TCP is lwIP's, over fm1-base's own Wi-Fi (wifi_ip.c). Here:
 * the screens, the Wi-Fi's password typed on the keys, the chord held, the sound of the keys and the tunes.
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c, announce.c and
 * wifi_own.c are in scope. */
#include "esph.h"

/* ------------------------------------------------------------- helpers --- */
static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}
static void int_cat(char *b, uint32_t u)
{
    char t[12];
    int n = 0;
    while (*b)
        b++;
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    while (n)
        *b++ = t[--n];
    *b = 0;
}
static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
static uint32_t text_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
static void text_mid(int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text((240 - text_w(f, s)) / 2, y, f, s, c);
}

/* --------------------------------------------------------------- sound --- */
/* a soft bell: a sine and its octave, dying away; the main loop starts a voice, the render plays it */
#define NV 6u
static struct {
    volatile uint32_t go, inc;           /* go: counted up by the main loop for a new note */
    uint32_t seen, ph;
    int32_t env, amp;                    /* 0 .. 1 << 20 */
} vo[NV];
static uint32_t vo_next;

static void note_on(int32_t n)
{
    /* 2^32 / 44100 times the frequency of C8 .. B8, halved an octave */
    static const uint32_t INC[12] = {407681904u, 431923931u, 457607457u, 484818191u, 513646944u, 544189929u,
                                     576549083u, 610832399u, 647154295u, 685635986u, 726405901u, 769600120u};
    const uint32_t v = vo_next++ % NV;
    n = clamp(n, 24, 108);
    vo[v].inc = INC[n % 12] >> (9 - n / 12);
    vo[v].go++;
}
static inline int32_t sine(uint32_t ph)  /* a parabola: near enough, +-32768 */
{
    const int32_t x = (int32_t)ph >> 16;
    return (x * (32768 - (x < 0 ? -x : x))) >> 13;
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, v;
    for (i = 0; i < n; i++)
        lr[2u * i] = 0;
    for (v = 0; v < NV; v++) {
        const uint32_t inc = vo[v].inc;
        if (vo[v].seen != vo[v].go) {
            vo[v].seen = vo[v].go;
            vo[v].env = 1 << 20;
        }
        if (vo[v].env < 64 && vo[v].amp < 64)
            continue;
        for (i = 0; i < n; i++) {
            vo[v].env -= vo[v].env >> 14;
            if (vo[v].env < 16384)       /* (a shift alone would stop short of silence) */
                vo[v].env -= vo[v].env > 0;
            vo[v].amp += (vo[v].env - vo[v].amp) >> 6;
            vo[v].ph += inc;
            lr[2u * i] += ((sine(vo[v].ph) + (sine(vo[v].ph * 2u) >> 2)) * (vo[v].amp >> 9)) >> 5;
        }
    }
    for (i = 0; i < n; i++) {
        const int32_t s = clamp(lr[2u * i], -8000000, 8000000);
        lr[2u * i] = lr[2u * i + 1u] = (s >> 12) * (int32_t)master_q12;
    }
}
void app_panic(void)
{
    uint32_t v;
    for (v = 0; v < NV; v++)
        vo[v].env = vo[v].amp = 0;
}

/* the tunes of esphome.yaml's buttons: a note and its length in 10 ms, 0 a rest; ended by a length of 0 */
static const uint8_t TUNES[2][16] = {{76, 45, 72, 90, 0, 0}, {67, 12, 72, 12, 76, 12, 79, 24, 76, 12, 84, 60, 0, 0}};
static struct { const uint8_t *p; uint32_t t; } tune;
static void tune_poll(void)
{
    if (!tune.p || (int32_t)(plat_ms() - tune.t) < 0)
        return;
    if (!tune.p[1]) {
        tune.p = 0;
        return;
    }
    if (tune.p[0])
        note_on(tune.p[0]);
    tune.t = plat_ms() + tune.p[1] * 10u;
    tune.p += 2;
}

/* --------------------------------------------------------------- chord --- */
static const char *const NOTE[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
static const struct { uint16_t notes; char name[7]; } CHORD[] = {        /* bit n: n half tones above the root */
    {0x091, ""}, {0x089, "m"}, {0x491, "7"}, {0x891, "maj7"}, {0x489, "m7"}, {0x049, "dim"}, {0x111, "aug"},
    {0x0A1, "sus4"}, {0x085, "sus2"}, {0x449, "m7b5"}, {0x249, "dim7"}, {0x889, "mmaj7"}, {0x095, "add9"}, {0x495, "9"},
    {0x895, "maj9"}, {0x48D, "m9"}};
static int chord_of(uint32_t keys, char *t)      /* the chord's name in t; 0: none. The lowest note is tried as the root first */
{
    uint32_t k, i, c, pcs = 0, bass = 12;
    for (k = 0; k < NKEYS; k++)
        if (keys >> k & 1u) {
            pcs |= 1u << (k + 5u) % 12u;
            if (bass == 12u)
                bass = (k + 5u) % 12u;
        }
    t[0] = 0;
    for (i = 0; i < 12u && bass < 12u; i++) {
        const uint32_t r = (bass + i) % 12u, up = (pcs >> r | pcs << (12u - r)) & 0xFFFu;
        for (c = 0; c < sizeof CHORD / sizeof CHORD[0]; c++)
            if (up == CHORD[c].notes) {
                text_cat(t, NOTE[r]);
                text_cat(t, CHORD[c].name);
                return 1;
            }
    }
    return 0;
}

/* ----------------------------------------------------------- interface --- */
enum { PG_LIVE, PG_NETS, PG_PASS };
#define NSET 4u
static const char *const SETS[NSET] = {"abcdefghijklmnopqrstuvwxyz-", "ABCDEFGHIJKLMNOPQRSTUVWXYZ_",
                                       "0123456789.,!?@#&+=*/:;()-_", "$%^~`'\"<>[]{}\\| "};
static struct {
    uint8_t page, all, row, set;
    uint32_t keys, btn, t_draw, t_keys, addr;
    char text[122];                      /* Home Assistant's text */
    char chord[12];
    int8_t last;                         /* the last key, -1 none */
    uint8_t knob[4];
    char ssid[33], pass[64];             /* the network being joined; the password only while it is typed */
    char msg[2][24];
    uint32_t msg_until;
} ui;

void app_say(const char *a, const char *b)
{
    uint32_t i, k;
    const char *s[2] = {a, b};
    for (k = 0; k < 2u; k++) {
        for (i = 0; i < 23u && s[k] && s[k][i]; i++)
            ui.msg[k][i] = s[k][i];
        ui.msg[k][i] = 0;
    }
    ui.msg_until = (plat_ms() + 1400u) | 1u;
}
static void page_to(uint32_t p)
{
    ui.page = (uint8_t)p;
    ui.all = 1;
    plat_wifi_scanning(p == PG_NETS);
}

/* what Home Assistant does (components/fm1) */
static char ascii(uint32_t c)            /* U+00C0 .. U+00FF without their accents (the fonts have none) */
{
    static const char T[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
    return c >= 0xC0u && c < 0x100u ? T[c - 0xC0u] : '?';
}
void fm1p_text(const char *s)
{
    uint32_t n = 0;
    while (*s && n < sizeof ui.text - 1u) {
        const uint8_t c = (uint8_t)*s++;
        if (c < 0x80u) {
            ui.text[n++] = (char)(c < 32u ? ' ' : c);
        } else {
            uint32_t u = c & 0x1Fu;
            const int two = (c & 0xE0u) == 0xC0u;
            while (((uint8_t)*s & 0xC0u) == 0x80u)
                u = u << 6 | ((uint8_t)*s++ & 0x3Fu);
            ui.text[n++] = two ? ascii(u) : '?';
        }
    }
    ui.text[n] = 0;
    ui.t_draw = plat_ms() - 1000u;
}
void fm1p_knob(int k, int v)
{
    if (k >= 0 && k < 4)
        ui.knob[k] = (uint8_t)clamp(v, 0, 100);
}
void fm1p_tune(int n)
{
    if (n < 1 || n > 2)
        return;
    tune.p = TUNES[n - 1];
    tune.t = plat_ms();
}

/* the rest of what ESPHome asks of the FM-1 */
#ifdef PLAT_HOST
#include "ha_fake.h"
static void address(uint32_t ip) { esph_address(ip, 0, 0); }
#else
static void address(uint32_t ip) { esph_address(ip, wl.ip.netmask, wl.ip.gw); }
uint32_t esph_heap[ESPH_HEAP / 4u] PLAT_POOL __attribute__((aligned(8)));
uint64_t fm1p_us(void) { return (uint64_t)own_us(); }
void fm1p_mac(uint8_t mac[6]) { own_mac(mac); }
void fm1p_rand(uint8_t *p, uint32_t n)
{
    while (n) {
        const uint8_t k = (uint8_t)(n > 128u ? 128u : n);
        own_rand(p, k);
        p += k;
        n -= k;
    }
}
void fm1p_ip_out(const uint8_t *ip, uint32_t n)
{
    const uint32_t len = plat_wifi_addr() ? esph_out(&wl.ip, ip, n, own_frame()) : 0;
    if (len)
        wl_send(len);
}
#endif
void fm1p_die(const char *why)
{
    app_panic();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    cv_begin(240, 60, C_BLACK);
    text_mid(4, &FONT_B, "ESPHome is gestopt", C_WHITE);
    text_mid(34, &FONT_S, why, C_GRAY);
    cv_blit(0, 90);
#ifndef PLAT_HOST
    {
        uint32_t i;
        for (i = 0; i < 300u; i++) {     /* 3 s to read it */
            fm1_wdt_feed();
            fm1_delay_ms(10);
        }
    }
#endif
    plat_restart();
}

/* ---- the Wi-Fi */
static void pass_clear(void)
{
    volatile char *p = ui.pass;
    uint32_t i;
    for (i = 0; i < sizeof ui.pass; i++)
        p[i] = 0;
}
static void join(const char *pass)
{
    if (plat_wifi_join(ui.ssid, pass) < 0)
        app_say("WIFI", "LUKT NIET");
    pass_clear();
    page_to(PG_LIVE);
}
static void choose(void)                 /* the network at the cursor */
{
    int sec = 0;
    if (!plat_wifi_found(ui.row, ui.ssid, 0, &sec))
        return;
    if (!sec || plat_wifi_kept(ui.ssid)) {
        join(0);
        return;
    }
    pass_clear();
    ui.set = 0;
    page_to(PG_PASS);
}
static void type_key(uint32_t k)
{
    const uint32_t n = text_len(ui.pass);
    if (k >= text_len(SETS[ui.set]))
        return;
    if (n < sizeof ui.pass - 1u)
        ui.pass[n] = SETS[ui.set][k];
    ui.all = 1;
}

/* ---- the hands */
static void press(uint32_t b)
{
    uint32_t n;
    if (b == B_GLO) {
        pass_clear();
        page_to(ui.page == PG_LIVE ? PG_NETS : PG_LIVE);
        return;
    }
    if (ui.page == PG_LIVE) {
        esph_button((int)b);
        return;
    }
    if (b == B_HOME) {
        pass_clear();
        page_to(PG_LIVE);
    } else if (ui.page == PG_NETS) {
        if (b == B_SEL)
            choose();
    } else if (b == B_SEL) {
        ui.set = (uint8_t)((ui.set + 1u) % NSET);
        ui.all = 1;
    } else if (b == B_OCTDN) {
        n = text_len(ui.pass);
        if (n)
            ui.pass[n - 1u] = 0;
        ui.all = 1;
    } else if (b == B_PLAY) {
        if (text_len(ui.pass) >= 8u)
            join(ui.pass);
        else
            app_say("WACHTWOORD", "MINSTENS 8 TEKENS");
    }
}
static void input(void)
{
    const uint32_t keys = plat_keys(), btn = plat_buttons(), now = plat_ms();
    uint32_t down = keys & ~ui.keys, i;
    int32_t d;
    char t[12];
    if (keys != ui.keys)
        ui.t_keys = now;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++) {
        if (!(down >> i & 1u))
            continue;
        if (ui.page == PG_PASS) {
            type_key(i);
        } else {
            note_on(53 + (int32_t)i);
            ui.last = (int8_t)i;
            esph_key((int)i, 1);
        }
    }
    if (ui.page != PG_PASS && now - ui.t_keys >= 60u) {      /* (a hand's fingers do not land together) */
        const int is = chord_of(keys, t);
        if ((is || !keys) && !same(t, ui.chord)) {
            ui.chord[0] = 0;
            text_cat(ui.chord, t);
            esph_chord(ui.chord);
        }
    }
    down = btn & ~ui.btn;
    ui.btn = btn;
    for (i = 0; i < NB; i++)
        if (down >> i & 1u)
            press(i);
    for (i = 0; i < 4u; i++)
        if ((d = plat_enc(EN_K1 + (int)i)) != 0) {
            const int32_t v = clamp(ui.knob[i] + 2 * d, 0, 100);
            if (v != ui.knob[i]) {
                ui.knob[i] = (uint8_t)v;
                esph_knob((int)i, v);
            }
        }
    if ((d = plat_enc(EN_SELECT)) != 0 && ui.page == PG_NETS) {
        for (; d > 0 && plat_wifi_found(ui.row + 1, 0, 0, 0); d--)
            ui.row++;
        for (; d < 0 && ui.row; d++)
            ui.row--;
        ui.all = 1;
    }
    plat_leds(btn | (esph_clients() ? 1u << B_PLAY : 0u) | (ui.page != PG_LIVE ? 1u << B_GLO : 0u), keys);
}
void app_input_only(void) { input(); }

/* ---- the screens */
static void header(void)                 /* 240 x 26: the name, and how it stands */
{
    static const char *const ST[] = {"wifi uit", "wifi start", "geen wifi", "verbinden", "adres vragen", "wifi", "geen wifi"};
    const uint32_t st = (uint32_t)plat_wifi_state() % 7u;
    const char *s = esph_clients() ? "Home Assistant" : ST[st];
    cv_begin(240, 26, C_BLACK);
    if (ui.msg_until) {
        cv_text(8, 5, &FONT_S, ui.msg[0], C_HI);
        cv_text(232 - text_w(&FONT_S, ui.msg[1]), 5, &FONT_S, ui.msg[1], C_WHITE);
    } else {
        cv_text(8, 5, &FONT_S, "ESPHome", RGB(24, 188, 242));
        cv_text(232 - text_w(&FONT_S, s), 5, &FONT_S, s, esph_clients() ? RGB(80, 220, 120) : C_GRAY);
    }
    cv_rect(0, 25, 240, 1, C_LINE);
    cv_blit(0, 0);
}
static uint32_t wrap(const felucca_font_t *f, char l[][44], uint32_t max)     /* ui.text in lines of whole words: how many */
{
    uint32_t n = 0, i = 0, k, cut;
    while (n <= max) {
        while (ui.text[i] == ' ')
            i++;
        if (!ui.text[i])
            break;
        if (n == max)
            return max + 1u;             /* (does not fit) */
        for (k = cut = 0; ui.text[i + k] && k < 43u; k++) {
            l[n][k] = ui.text[i + k];
            l[n][k + 1u] = 0;
            if (text_w(f, l[n]) > 228)
                break;
            if (ui.text[i + k] == ' ')
                cut = k;
        }
        if (!ui.text[i + k])
            cut = k;
        if (!cut)                        /* (one word longer than the line) */
            cut = k ? k : 1u;
        l[n][cut] = 0;
        i += cut;
        n++;
    }
    return n;
}
static void text_box(void)               /* Home Assistant's text in the middle of 240 x 112: large, or smaller when long */
{
    char l[6][44];
    const felucca_font_t *f = &FONT_M;
    int32_t h = 27;
    uint32_t n = wrap(f, l, 4), k;
    if (n > 4u) {
        f = &FONT_B;
        h = 18;
        n = wrap(f, l, 6);
        n = n > 6u ? 6u : n;
    }
    for (k = 0; k < n; k++)
        text_mid((112 - (int32_t)n * h) / 2 + (int32_t)k * h, f, l[k], C_WHITE);
}
static void draw_live(void)
{
    char t[24] = "";
    uint32_t i;
    cv_begin(240, 112, C_BLACK);
    if (ui.text[0]) {
        text_box();
    } else if (ui.addr) {
        text_mid(16, &FONT_M, esph_clients() ? "Klaar" : "Voeg mij toe", C_WHITE);
        text_mid(50, &FONT_S, esph_clients() ? "Home Assistant is verbonden" : "in Home Assistant: ESPHome", C_GRAY);
        for (i = 0; i < 4u; i++) {
            int_cat(t, ui.addr >> (24u - 8u * i) & 255u);
            if (i < 3u)
                text_cat(t, ".");
        }
        text_mid(74, &FONT_S, t, C_HI);
    } else {
        const int st = plat_wifi_state();
        text_mid(16, &FONT_M, st == WIFI_JOINING || st == WIFI_ADDRESS ? "Verbinden ..." : "Geen wifi", C_WHITE);
        text_mid(50, &FONT_S, st == WIFI_JOINING || st == WIFI_ADDRESS ? plat_wifi_ssid() : "Druk GLO en kies je netwerk", C_GRAY);
        if (st == WIFI_FAILED)
            text_mid(74, &FONT_S, plat_wifi_fail() == WIFI_FAIL_KEY || plat_wifi_fail() == WIFI_FAIL_HANDSHAKE
                     ? "Klopt het wachtwoord?" : "Het netwerk antwoordt niet", RGB(255, 120, 90));
    }
    cv_blit(0, 28);
    cv_begin(240, 100, C_BLACK);
    cv_rect(0, 0, 240, 1, C_LINE);
    cv_text(8, 8, &FONT_XS, "TOETS", C_GRAY);
    cv_text(128, 8, &FONT_XS, "AKKOORD", C_GRAY);
    if (ui.last >= 0) {
        t[0] = 0;
        text_cat(t, NOTE[(ui.last + 5) % 12]);
        int_cat(t, (uint32_t)(ui.last + 53) / 12u - 1u);
        cv_text(8, 20, &FONT_M, t, C_WHITE);
    }
    cv_text(128, 24, &FONT_B, ui.chord[0] ? ui.chord : "-", ui.chord[0] ? C_HI : C_DIM);
    for (i = 0; i < 4u; i++) {
        const int32_t x = 8 + (int32_t)i * 58;
        t[0] = 0;
        text_cat(t, "K");
        int_cat(t, i + 1u);
        cv_text(x, 52, &FONT_XS, t, C_GRAY);
        t[0] = 0;
        int_cat(t, ui.knob[i]);
        cv_text(x + 50 - text_w(&FONT_S, t), 48, &FONT_S, t, C_WHITE);
        cv_rect(x, 70, 50, 8, C_LINE);
        cv_rect(x, 70, ui.knob[i] / 2, 8, RGB(24, 188, 242));
    }
    cv_blit(0, 140);
}
static void draw_nets(void)
{
    char s[33];
    int rssi, sec;
    uint32_t i, n = 0;
    cv_begin(240, 112, C_BLACK);
    for (i = 0; i < 4u; i++) {           /* four rows round the one chosen */
        const uint32_t r = (ui.row > 3u ? ui.row - 3u : 0u) + i;
        const int32_t y = 4 + (int32_t)i * 26;
        if (!plat_wifi_found((int)r, s, &rssi, &sec))
            break;
        n++;
        s[24] = 0;
        if (r == ui.row)
            cv_rect(4, y, 232, 24, C_LINE);
        cv_text(12, y + 3, &FONT_S, s[0] ? s : "(zonder naam)", r == ui.row ? C_WHITE : C_GRAY);
        if (!sec || plat_wifi_kept(s))
            cv_text(228 - text_w(&FONT_XS, sec ? "BEKEND" : "OPEN"), y + 7, &FONT_XS, sec ? "BEKEND" : "OPEN", C_HI);
    }
    if (!n)
        text_mid(40, &FONT_B, "zoekt netwerken ...", C_WHITE);
    cv_blit(0, 28);
    cv_begin(240, 100, C_BLACK);
    text_mid(20, &FONT_S, "SELECT  kies", C_WHITE);
    text_mid(42, &FONT_S, "SEL  verbind     HOME  terug", C_WHITE);
    text_mid(72, &FONT_XS, "2,4 GHZ MET WPA2", C_GRAY);
    cv_blit(0, 140);
}
static void draw_pass(void)
{
    static const uint8_t WHITE[16] = PLAT_WHITE_KEYS, BLACK[11] = PLAT_BLACK_KEYS;
    const char *set = SETS[ui.set], *p = ui.pass;
    const uint32_t n = text_len(set);
    uint32_t i, w;
    char t[2] = {0, 0};
    cv_begin(240, 60, C_BLACK);
    cv_text(8, 4, &FONT_XS, "WACHTWOORD VAN", C_GRAY);
    {
        char s[33] = "";
        text_cat(s, ui.ssid);
        s[18] = 0;
        cv_text(104, 1, &FONT_S, s, C_WHITE);
    }
    while (text_w(&FONT_B, p) > 210)     /* (its end) */
        p++;
    cv_rect(4, 24, 232, 28, C_LINE);
    cv_text(10, 29, &FONT_B, p, C_WHITE);
    cv_rect(11 + text_w(&FONT_B, p), 28, 2, 20, C_HI);
    cv_blit(0, 28);
    cv_begin(240, 104, C_BLACK);         /* the FM-1's keys, each with what it types */
    for (i = 0; i < 16u; i++) {
        cv_rect((int32_t)i * 15, 0, 14, 90, C_WHITE);
        t[0] = WHITE[i] < n ? set[WHITE[i]] : ' ';
        cv_text((int32_t)i * 15 + (14 - text_w(&FONT_S, t)) / 2, 68, &FONT_S, t, C_BLACK);
    }
    for (i = 0; i < 11u; i++) {
        for (w = 0; w < 16u && WHITE[w] < BLACK[i]; w++) {
        }
        cv_rect((int32_t)w * 15 - 7, 0, 13, 52, C_BLACK);
        cv_rect((int32_t)w * 15 - 6, 0, 11, 51, RGB(40, 44, 52));
        t[0] = BLACK[i] < n ? set[BLACK[i]] : ' ';
        cv_text((int32_t)w * 15 - 6 + (11 - text_w(&FONT_S, t)) / 2, 30, &FONT_S, t, C_WHITE);
    }
    cv_blit(0, 92);
    cv_begin(240, 48, C_BLACK);
    text_mid(2, &FONT_S, "SEL  abc ABC 123 #$%", C_WHITE);
    text_mid(24, &FONT_S, "OCT-  wis     PLAY  verbind", C_WHITE);
    cv_blit(0, 192);
}

void app_init(void)
{
    ui.last = -1;
    ui.text[0] = ui.chord[0] = 0;
    ui.addr = 0;
}
void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    esph_start();
    plat_net_join(0xE00000FBu);          /* 224.0.0.251: mDNS */
    plat_wifi_on(1);                     /* the networks kept are joined by themselves */
    page_to(PG_LIVE);
}
void app_frame(void)
{
    static uint32_t t_head;
    const uint32_t now = plat_ms(), addr = plat_wifi_addr();
    static uint8_t ble_off;
    if (!ble_off && plat_ble_radio() == BLE_READY) {
        ble_off = 1;                     /* the radio is Wi-Fi's alone: no Bluetooth MIDI beside it */
        plat_ble_enable(0);
    }
    if (addr != ui.addr) {
        ui.addr = addr;
        address(addr);
        ui.t_draw = now - 1000u;
    }
    input();
    tune_poll();
    esph_loop();
    ann_tick(now);
    if (ui.msg_until && (int32_t)(now - ui.msg_until) >= 0)
        ui.msg_until = 0;
    if (ui.all)
        lcd_fill(0, 26, 240, 214, C_BLACK);
    if (ui.all || now - t_head >= 200u) {
        t_head = now;
        header();
    }
    if (ui.page == PG_PASS) {
        if (ui.all)
            draw_pass();
    } else if (ui.all || now - ui.t_draw >= (ui.page == PG_LIVE ? 100u : 500u)) {
        ui.t_draw = now;
        if (ui.page == PG_LIVE)
            draw_live();
        else
            draw_nets();
    }
    ui.all = 0;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    static const char *const CH[] = {"", "C", "Am", "Cmaj7", "G7", "Fsus4"};
    uint32_t i;
    if (!strcmp(what, "page"))           /* 0 live, 1 the networks, 2 the password */
        *got = ui.page;
    else if (!strcmp(what, "ha_key"))    /* what ESPHome was told: the last one, and how many */
        *got = ha.key;
    else if (!strcmp(what, "ha_keys"))
        *got = (int)ha.keys;
    else if (!strcmp(what, "ha_button"))
        *got = ha.button;
    else if (!strcmp(what, "ha_buttons"))
        *got = (int)ha.buttons;
    else if (!strcmp(what, "ha_knob"))
        *got = ha.knob;
    else if (!strcmp(what, "ha_value"))
        *got = ha.value;
    else if (!strcmp(what, "ha_addr"))   /* its last byte */
        *got = (int)(ha.addr & 255u);
    else if (!strcmp(what, "ha_chord"))  /* the place in CH */
        for (*got = -1, i = 0; i < 6u; i++)
            *got = strcmp(ha.chord, CH[i]) ? *got : (int)i;
    else if (!strcmp(what, "knob1"))
        *got = ui.knob[0];
    else if (!strcmp(what, "text_len"))
        *got = (int)text_len(ui.text);
    else if (!strcmp(what, "pass_len"))
        *got = (int)text_len(ui.pass);
    else if (!strcmp(what, "tune"))
        *got = tune.p != 0;
    else
        return 0;
    return 1;
}
#endif
