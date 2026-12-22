/* SPDX-License-Identifier: GPL-3.0-only */
/* ESPHOME: the FM-1 as an ESPHome device. ESPHome itself (esphome.yaml, components/fm1) is compiled apart by
 * port/build_port.py and runs in this main loop (esph.h); its TCP is lwIP's, over fm1-base's own Wi-Fi (wifi_ip.c). Here:
 * the screens, the Wi-Fi's password typed on the keys, the chord held, the sound of the keys and the tunes. The house and
 * its symphonies are in house.h and music.h, the Bluetooth speaker in speaker.h.
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c, announce.c and
 * wifi_own.c are in scope. */
#include "esph.h"
#include "house.h"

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
    for (i = 0; i < n; i++)
        lr[2u * i] = lr[2u * i + 1u] = clamp(lr[2u * i], -8000000, 8000000);
    house_render(lr, n);
    for (i = 0; i < 2u * n; i++)
        lr[i] = (lr[i] >> 12) * (int32_t)master_q12;
}
void app_overload(void) { music_shed(); }
void app_panic(void)
{
    uint32_t v;
    for (v = 0; v < NV; v++)
        vo[v].env = vo[v].amp = 0;
    house_quiet();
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
enum { PG_LIVE, PG_NETS, PG_PASS, PG_HOUSE, PG_SPK };
#define NSET 4u
static const char *const SETS[NSET] = {"abcdefghijklmnopqrstuvwxyz-", "ABCDEFGHIJKLMNOPQRSTUVWXYZ_",
                                       "0123456789.,!?@#&+=*/:;()-_", "$%^~`'\"<>[]{}\\| "};
static struct {
    uint8_t page, all, row, set;
    uint32_t keys, btn, t_draw, t_keys, addr;
    char text[122];                      /* Home Assistant's text */
    char chord[12];
    int8_t last;                         /* the last key, -1 none */
    uint8_t knob[4], sent[4];
    uint32_t t_turn[4], t_sent[4];       /* the house's knobs: last turned, last told to Home Assistant */
    uint32_t t_song;                     /* a symphony just chosen: shown a while, then kept */
    uint8_t song_new, beat[NLAMP];
    uint32_t t_beat[NLAMP];              /* the lamps' players, as last seen: the keys drawn white */
    uint32_t t_press[NLAMP];             /* a lamp's key: its note has sounded already */
    uint32_t t_hello, t_list, t_did;
    uint8_t row_lamp, clients, hellos;
    char did[2][NAMELEN];                /* what was last touched, and what became of it */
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

#include "speaker.h"

static uint32_t home(void) { return house.known ? PG_HOUSE : PG_LIVE; }

/* what Home Assistant does (components/fm1) */
static char ascii(uint32_t c)            /* U+00C0 .. U+00FF without their accents (the fonts have none) */
{
    static const char T[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
    return c >= 0xC0u && c < 0x100u ? T[c - 0xC0u] : '?';
}
static void plain(char *d, const char *s, uint32_t max)      /* UTF-8 as the fonts have it, at most max - 1 characters */
{
    uint32_t n = 0;
    while (*s && n < max - 1u) {
        const uint8_t c = (uint8_t)*s++;
        if (c < 0x80u) {
            d[n++] = (char)(c < 32u ? ' ' : c);
        } else {
            uint32_t u = c & 0x1Fu;
            const int two = (c & 0xE0u) == 0xC0u;
            while (((uint8_t)*s & 0xC0u) == 0x80u)
                u = u << 6 | ((uint8_t)*s++ & 0x3Fu);
            if (two && u == 0xB0u)       /* a degree sign: the unit's letter alone */
                continue;
            d[n++] = two ? ascii(u) : '?';
        }
    }
    d[n] = 0;
}
void fm1p_text(const char *s)
{
    plain(ui.text, s, sizeof ui.text);
    ui.t_draw = plat_ms() - 1000u;
}
void fm1p_knob(int k, int v)
{
    if (k >= 0 && k < 4)
        ui.knob[k] = ui.sent[k] = (uint8_t)clamp(v, 0, 100);
}
void fm1p_tune(int n)
{
    if (n < 1 || n > 2)
        return;
    tune.p = TUNES[n - 1];
    tune.t = plat_ms();
}

/* the house (house.h) */
static void did(const char *what, int level)
{
    ui.did[0][0] = ui.did[1][0] = 0;
    text_cat(ui.did[0], what);
    if (level <= 0 || level >= 100) {
        text_cat(ui.did[1], level < 0 ? "?" : level ? "aan" : "uit");
    } else {
        int_cat(ui.did[1], (uint32_t)level);
        text_cat(ui.did[1], "%");
    }
    ui.t_did = plat_ms() | 1u;
}
void fm1p_house(int list, int i, const char *name, int level, const char *value)
{
    const uint32_t now = plat_ms(), u = (uint32_t)i;
    if (i < 0)
        return;
    level = clamp(level, -1, 100);
    if (list == HL_LAMP && u < NLAMP) {
        const int was = house.level[u];
        plain(house.lamp[u], name, NAMELEN);
        house.level[u] = (int8_t)level;
        if (house.known && u < house.n_lamp && was >= 0 && level >= 0 && (was > 0) != (level > 0)) {
            did(house.lamp[u], level);
            if (!ui.t_press[u] || now - ui.t_press[u] > 3000u) {     /* (not again for the key just pressed) */
                if (level)
                    house.ring_on ^= 1u << u;
                else
                    house.ring_off ^= 1u << u;
            }
            ui.t_press[u] = 0;
        }
    } else if (list == HL_KNOB && u < NKNOB) {
        plain(house.knob[u], name, NAMELEN);
        if (level >= 0 && name[0] && (!ui.t_turn[u] || now - ui.t_turn[u] > 4000u)) {    /* (a hand on it wins) */
            ui.t_turn[u] = 0;
            if (ui.knob[u] != level)
                esph_knob(i, level);
            ui.knob[u] = ui.sent[u] = (uint8_t)level;
        }
    } else if (list == HL_ROOM && u < NROOM) {
        plain(house.room[u], name, NAMELEN);
    } else if (list == HL_STATUS && u < NSTAT) {
        plain(house.label[u], name, NAMELEN);
        plain(house.value[u], value, NAMELEN);
    }
}
void fm1p_house_n(int list, int n)
{
    if (list == HL_LAMP) {
        house.n_lamp = (uint8_t)clamp(n, 0, (int)NLAMP);
        if (!house.known) {              /* the first word of the house: show it */
            house.known = 1;
            if (ui.page == PG_LIVE)
                page_to(PG_HOUSE);
        }
    } else if (list == HL_KNOB) {
        house.n_knob = (uint8_t)clamp(n, 0, (int)NKNOB);
    } else if (list == HL_ROOM) {
        house.n_room = (uint8_t)clamp(n, 0, (int)NROOM);
    } else if (list == HL_STATUS) {
        house.n_stat = (uint8_t)clamp(n, 0, (int)NSTAT);
    }
}
void fm1p_power(int watt, int intensity)
{
    house.watt = clamp(watt, -99999, 99999);
    house.intensity = (uint8_t)clamp(intensity, 0, 100);
}
void fm1p_symphony(int on)
{
    house.run = on != 0;
    esph_symphony(on != 0);
}

static void song_to(uint32_t k)          /* another symphony; kept once it stays chosen (app_frame) */
{
    house.song = (uint8_t)(k % NSONG);
    ui.t_song = plat_ms() | 1u;
    ui.song_new = 1;
    ui.t_list = 0;
    ui.t_draw = plat_ms() - 1000u;
}
#define SONG_MAGIC 0x474E4F53u
static void song_load(void)
{
    uint32_t r[2];
    if (plat_store_load(OBJ_SONG, r, sizeof r) == (int)sizeof r && r[0] == SONG_MAGIC && r[1] < NSONG)
        house.song = (uint8_t)r[1];
}
static void song_keep(void)
{
    const uint32_t r[2] = {SONG_MAGIC, house.song};
    uint32_t was[2];
    ui.song_new = 0;
    if (plat_store_load(OBJ_SONG, was, sizeof was) != (int)sizeof was || was[0] != r[0] || was[1] != r[1])
        (void)plat_store_save(OBJ_SONG, r, sizeof r);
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
    page_to(home());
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
        pass_clear();                    /* the Wi-Fi, the speaker, and back */
        page_to(ui.page == PG_LIVE || ui.page == PG_HOUSE ? PG_NETS : ui.page == PG_NETS ? PG_SPK : home());
        if (ui.page == PG_SPK)
            spk_open();
        return;
    }
    if (ui.page == PG_LIVE || ui.page == PG_HOUSE) {
        if (b == B_HOME && house.known)  /* the house, or the keys as they are */
            page_to(ui.page == PG_LIVE ? PG_HOUSE : PG_LIVE);
        if (b == B_PLAY && house.known)
            fm1p_symphony(!house.run);
        if (b == B_SEL && ui.page == PG_HOUSE)
            song_to(house.song + 1u);
        esph_button((int)b);
        return;
    }
    if (b == B_HOME) {
        pass_clear();
        page_to(home());
    } else if (ui.page == PG_NETS) {
        if (b == B_SEL)
            choose();
    } else if (ui.page == PG_SPK) {
        if (b == B_SEL)
            spk_choose();
        else if (b == B_OCTDN)
            spk_forget();
        ui.all = 1;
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
static void house_key(uint32_t k)        /* a white key is a lamp, a black one a room or a scene */
{
    static const uint8_t WHITE[16] = PLAT_WHITE_KEYS, BLACK[11] = PLAT_BLACK_KEYS;
    uint32_t i;
    for (i = 0; i < 16u; i++)
        if (WHITE[i] == k && i < house.n_lamp && house.lamp[i][0]) {
            const int on = house.level[i] > 0;
            ui.t_press[i] = plat_ms() | 1u;
            if (on)
                house.ring_off ^= 1u << i;
            else
                house.ring_on ^= 1u << i;
            did(house.lamp[i], on ? 0 : 100);
            esph_house(HE_WHITE, (int)i + 1, 0);
            return;
        }
    for (i = 0; i < 11u; i++)
        if (BLACK[i] == k && i < house.n_room && house.room[i][0]) {
            did(house.room[i], 100);
            ui.did[1][0] = 0;
            note_on(53 + (int32_t)k);
            esph_house(HE_BLACK, (int)i + 1, 0);
            return;
        }
}
static void house_knobs(uint32_t now)    /* a knob being turned: four times a second, and where it stops */
{
    uint32_t i;
    for (i = 0; i < NKNOB; i++)
        if (ui.sent[i] != ui.knob[i] && now - ui.t_sent[i] >= 250u) {
            ui.sent[i] = ui.knob[i];
            ui.t_sent[i] = now;
            if (ui.page == PG_HOUSE && i < house.n_knob && house.knob[i][0])
                esph_house(HE_KNOB, (int)i + 1, ui.knob[i]);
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
        } else if (ui.page == PG_HOUSE) {
            house_key(i);
        } else {
            note_on(53 + (int32_t)i);
            ui.last = (int8_t)i;
            esph_key((int)i, 1);
        }
    }
    if (ui.page != PG_PASS && ui.page != PG_HOUSE && now - ui.t_keys >= 60u) {      /* (a hand's fingers do not land together) */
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
                ui.t_turn[i] = now | 1u;
                esph_knob((int)i, v);
                if (ui.page == PG_HOUSE && i < house.n_knob && house.knob[i][0])
                    did(house.knob[i], v);
            }
        }
    house_knobs(now);
    d = plat_enc(EN_SELECT);
    if (d && ui.page == PG_HOUSE && house.n_lamp) {      /* the list of lamps: which key is which */
        if (ui.t_list)
            ui.row_lamp = (uint8_t)clamp(ui.row_lamp + d, 0, house.n_lamp - 1);
        ui.t_list = now | 1u;
        ui.t_draw = now - 1000u;
    }
    {
        const int32_t e = plat_enc(EN_PRESET);
        if (e && ui.page == PG_HOUSE)    /* the symphony */
            song_to((uint32_t)clamp(house.song + (e > 0 ? 1 : -1), 0, (int32_t)NSONG - 1));
    }
    if (d && ui.page == PG_NETS) {
        for (; d > 0 && plat_wifi_found(ui.row + 1, 0, 0, 0); d--)
            ui.row++;
        for (; d < 0 && ui.row; d++)
            ui.row--;
        ui.all = 1;
    }
    if (d && ui.page == PG_SPK) {
        char s[17];
        for (; d > 0 && sp.row + 1u < SPK_ROWS && spk_row(sp.row + 1u, s); d--)
            sp.row++;
        for (; d < 0 && sp.row; d++)
            sp.row--;
        ui.all = 1;
    }
    {
        static const uint8_t WHITE[16] = PLAT_WHITE_KEYS;
        uint32_t lit = keys;
        if (ui.page == PG_HOUSE)         /* the keys show the lamps */
            for (i = 0; i < house.n_lamp; i++)
                lit |= house.level[i] > 0 ? 1u << WHITE[i] : 0u;
        plat_leds(btn | ((house.known ? house.run : esph_clients()) ? 1u << B_PLAY : 0u)
                  | (ui.page == PG_NETS || ui.page == PG_PASS || ui.page == PG_SPK ? 1u << B_GLO : 0u), lit);
    }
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
        const char *t = ui.page == PG_HOUSE ? "Het huis" : ui.page == PG_SPK ? "Speaker" : "ESPHome";
        cv_text(8, 5, &FONT_S, t, RGB(24, 188, 242));
        if (plat_bta_state() == PLAT_BTA_STREAMING || sp.tries)      /* the sound is on a speaker, or it dropped out */
            cv_text(16 + text_w(&FONT_S, t), 9, &FONT_XS, "BT", sp.tries ? RGB(255, 120, 90) : C_HI);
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
#define C_LAMP RGB(255, 190, 70)
static void fit(char *d, const felucca_font_t *f, const char *s, int32_t w)  /* s, cut where it gets wider than w */
{
    uint32_t n = 0;
    while (s[n] && n < NAMELEN - 1u) {
        d[n] = s[n];
        d[++n] = 0;
        if (text_w(f, d) > w) {
            d[n - 1u] = 0;
            return;
        }
    }
    d[n] = 0;
}
static const char *player(uint32_t i) { return INS[SONG[house.song].seat[i].ins].name; }
static void draw_lamps(void)             /* the list: a lamp's key, its name, how bright */
{
    static const uint8_t WHITE[16] = PLAT_WHITE_KEYS;
    uint32_t i;
    char t[8], name[NAMELEN];
    cv_begin(240, 112, C_BLACK);
    for (i = 0; i < 4u; i++) {
        const uint32_t r = (ui.row_lamp > 3u ? ui.row_lamp - 3u : 0u) + i;
        const int32_t y = 4 + (int32_t)i * 26;
        if (r >= house.n_lamp)
            break;
        if (r == ui.row_lamp)
            cv_rect(4, y, 232, 24, C_LINE);
        t[0] = 0;
        text_cat(t, NOTE[(WHITE[r] + 5u) % 12u]);
        int_cat(t, (WHITE[r] + 53u) / 12u - 1u);
        cv_text(10, y + 3, &FONT_S, t, C_GRAY);
        fit(name, &FONT_S, house.lamp[r], 108);
        cv_text(42, y + 3, &FONT_S, name, r == ui.row_lamp ? C_WHITE : C_GRAY);
        cv_text(148, y + 4, &FONT_XS, player(r), r == ui.row_lamp ? C_HI : C_GRAY);       /* its instrument */
        t[0] = 0;
        if (house.level[r] > 0) {
            int_cat(t, (uint32_t)house.level[r]);
            text_cat(t, "%");
        } else {
            text_cat(t, house.level[r] ? "?" : "uit");
        }
        cv_text(230 - text_w(&FONT_S, t), y + 3, &FONT_S, t, house.level[r] > 0 ? C_LAMP : C_DIM);
    }
    cv_blit(0, 28);
}
static void draw_songs(void)             /* the symphony just chosen, among the others */
{
    uint32_t i;
    cv_begin(240, 112, C_BLACK);
    for (i = 0; i < NSONG; i++) {
        const int on = i == house.song;
        if (on)
            cv_rect(4, (int32_t)i * 18, 232, 19, C_LINE);
        cv_text(12, 1 + (int32_t)i * 18, &FONT_S, SONG[i].name, on ? C_WHITE : C_GRAY);
    }
    cv_text(12, 94, &FONT_S, SONG[house.song].what, C_HI);
    cv_blit(0, 28);
}
static void draw_house(void)
{
    char t[24] = "";
    uint32_t i, lit = 0, n = house.n_lamp;
    const uint32_t now = plat_ms();
    const int32_t w = house.watt < 0 ? -house.watt : house.watt;
    for (i = 0; i < n; i++)
        lit += house.level[i] > 0;
    if (ui.t_list && now - ui.t_list > 6000u)
        ui.t_list = 0;
    if (ui.t_did && now - ui.t_did > 4000u)
        ui.t_did = 0;
    if (ui.t_song) {
        draw_songs();
    } else if (ui.t_list) {
        draw_lamps();
    } else {
        cv_begin(240, 112, C_BLACK);
        if (ui.text[0]) {
            text_box();
        } else {
            if (house.watt < 0)
                text_cat(t, "-");
            int_cat(t, (uint32_t)w);
            text_cat(t, " W");
            cv_text(8, 4, &FONT_M, t, C_WHITE);
            cv_text(232 - text_w(&FONT_S, MOVEMENT[house.movement]), 2, &FONT_S, MOVEMENT[house.movement],
                    house.run ? C_HI : C_DIM);
            t[0] = 0;
            int_cat(t, lit);
            text_cat(t, lit == 1u ? " lamp aan" : " lampen aan");
            cv_text(232 - text_w(&FONT_S, t), 20, &FONT_S, t, lit ? C_LAMP : C_GRAY);
            cv_rect(8, 42, 224, 4, C_LINE);      /* how hard the house works */
            cv_rect(8, 42, 224 * house.intensity / 100, 4, RGB(80 + house.intensity * 175 / 100, 220 - house.intensity * 3 / 2, 110));
            for (i = 0; i < house.n_stat; i++) { /* two columns of three */
                const int32_t x = 8 + (int32_t)(i & 1u) * 116, y = 52 + (int32_t)(i / 2u) * 20;
                char v[NAMELEN], l[NAMELEN];
                fit(v, &FONT_S, house.value[i], 72);
                fit(l, &FONT_S, house.label[i], 104 - text_w(&FONT_S, v));
                cv_text(x, y, &FONT_S, l, C_GRAY);
                cv_text(x + 108 - text_w(&FONT_S, v), y, &FONT_S, v, C_WHITE);
            }
        }
        cv_blit(0, 28);
    }
    cv_begin(240, 100, C_BLACK);
    for (i = 0; i < NLAMP; i++) {        /* the lamps as the white keys: the light stands as high as it is bright */
        const int32_t x = (int32_t)i * 15, h = i < n && house.level[i] > 0 ? 6 + house.level[i] * 30 / 100 : 0;
        const uint8_t beat = house.beat[i];
        int now_on;
        if (beat != ui.beat[i]) {
            ui.beat[i] = beat;
            ui.t_beat[i] = now | 1u;
        }
        now_on = house.run && ui.t_beat[i] && now - ui.t_beat[i] < 150u;      /* its player plays */
        cv_rect(x, 0, 14, 38, i < n && house.lamp[i][0] ? RGB(38, 42, 50) : RGB(16, 18, 22));
        if (h)
            cv_rect(x + 1, 37 - h, 12, h, now_on ? C_WHITE : C_LAMP);
    }
    if (ui.t_did) {
        fit(t, &FONT_S, ui.did[0], 170);
        cv_text(8, 43, &FONT_S, t, C_WHITE);
        cv_text(232 - text_w(&FONT_S, ui.did[1]), 43, &FONT_S, ui.did[1], C_LAMP);
    } else {
        const char *s = !esph_clients() ? "HA is weg" : house.run ? "PLAY stopt" : "PLAY start";
        cv_text(8, 43, &FONT_S, SONG[house.song].name, house.run ? C_HI : C_GRAY);
        cv_text(232 - text_w(&FONT_S, s), 43, &FONT_S, s, C_DIM);
    }
    for (i = 0; i < NKNOB; i++) {
        const int32_t x = 8 + (int32_t)i * 58;
        const int used = i < house.n_knob && house.knob[i][0];
        fit(t, &FONT_XS, used ? house.knob[i] : "-", 52);
        cv_text(x, 66, &FONT_XS, t, used ? C_GRAY : C_DIM);
        cv_rect(x, 82, 50, 8, C_LINE);
        if (used)
            cv_rect(x, 82, ui.knob[i] / 2, 8, C_LAMP);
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
    text_mid(6, &FONT_S, "SELECT  kies", C_WHITE);
    text_mid(28, &FONT_S, "SEL  verbind     HOME  terug", C_WHITE);
    text_mid(50, &FONT_S, "GLO  bluetooth-speaker", C_WHITE);
    text_mid(80, &FONT_XS, "2,4 GHZ MET WPA2", C_GRAY);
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
    music_init();
    ui.last = -1;
    ui.text[0] = ui.chord[0] = 0;
    ui.addr = 0;
}
void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    song_load();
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
        ble_off = 1;                     /* no Bluetooth MIDI beside the Wi-Fi (the speaker is apart: speaker.h) */
        plat_ble_enable(0);
    }
    if (addr != ui.addr) {
        ui.addr = addr;
        address(addr);
        ui.t_draw = now - 1000u;
    }
    input();
    tune_poll();
    if (ui.t_song && (int32_t)(now - ui.t_song) > 3000)
        ui.t_song = 0;
    if (ui.song_new && !ui.t_song)
        song_keep();
    spk_poll(now);
    esph_loop();
    {                                    /* a new connection, or no word yet: ask Home Assistant for the house */
        const uint8_t c = (uint8_t)(esph_clients() != 0);
        if (c && !ui.clients) {          /* (it listens a moment after it connects: twice, 3 s apart) */
            ui.hellos = 2;
            ui.t_hello = now;
        }
        if (c && (ui.hellos || !house.known) && (int32_t)(now - ui.t_hello) >= 0) {
            ui.hellos -= ui.hellos > 0;
            ui.t_hello = now + (ui.hellos ? 3000u : 30000u);
            esph_house(HE_HELLO, 0, 0);
        }
        ui.clients = c;
    }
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
    } else if (ui.all || now - ui.t_draw >= (ui.page == PG_NETS || ui.page == PG_SPK ? 500u : 100u)) {
        ui.t_draw = now;
        if (ui.page == PG_LIVE)
            draw_live();
        else if (ui.page == PG_HOUSE)
            draw_house();
        else if (ui.page == PG_SPK)
            draw_speakers();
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
    if (!strcmp(what, "page"))           /* 0 live, 1 the networks, 2 the password, 3 the house, 4 the speaker */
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
    else if (!strcmp(what, "ha_house"))  /* the events of the house: how many, the last one's */
        *got = (int)ha.house;
    else if (!strcmp(what, "ha_what"))
        *got = ha.what;
    else if (!strcmp(what, "ha_number"))
        *got = ha.number;
    else if (!strcmp(what, "ha_hvalue"))
        *got = ha.hvalue;
    else if (!strcmp(what, "ha_hellos"))
        *got = (int)ha.hellos;
    else if (!strcmp(what, "ha_symphony"))
        *got = ha.symphony;
    else if (!strcmp(what, "playing"))
        *got = house.run;
    else if (!strcmp(what, "song"))
        *got = house.song;
    else if (!strcmp(what, "players"))   /* how many of the lamps' players have played a note */
        for (*got = 0, i = 0; i < NLAMP; i++)
            *got += house.beat[i] != 0;
    else if (!strcmp(what, "movement"))
        *got = house.movement;
    else if (!strcmp(what, "steps"))
        *got = (int)house.steps;
    else if (!strcmp(what, "lamps"))
        *got = house.n_lamp;
    else if (!strcmp(what, "knob2"))
        *got = ui.knob[1];
    else if (!strcmp(what, "spk_rows")) {      /* the speaker page's list, and its cursor */
        char s[17];
        for (i = 0; spk_row(i, s); i++) {
        }
        *got = (int)i;
    } else if (!strcmp(what, "spk_row"))
        *got = sp.row;
    else if (!strcmp(what, "spk_tries"))
        *got = sp.tries;
    else if (!strcmp(what, "tune"))
        *got = tune.p != 0;
    else
        return 0;
    return 1;
}
#endif
