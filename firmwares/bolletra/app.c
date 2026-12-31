/* SPDX-License-Identifier: MPL-2.0 */
/* BOLLETRA: live music for a game of bolletra, the West Flemish game of rolling a flat ball down a hollow lane. Every
 * moment of a throw has two white keys side by side: taking aim, the ball rolling, and how it ended. The music is in
 * tunes.h, the band in band.h. Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform:
 * gfx.c and announce.c are in scope. */
#include "band.h"

/* ------------------------------------------------------------- helpers --- */
static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

/* ------------------------------------------------------------ settings --- */
#define SET_MAGIC 0x424F4C4Cu            /* "BOLL" */
#define ROLL_LO 20u
#define ROLL_HI 200u
static const char *const TONIC[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
static struct {
    uint32_t magic;
    uint8_t style, tonic, tempo, roll;   /* tempo: percent; roll: tenths of a second */
    uint8_t crowd, fx, rsv[2];
} set;
static uint8_t set_dirty;

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC && set.style < NSTYLE
        && set.tonic < 12u && set.tempo >= 70u && set.tempo <= 140u && set.roll >= ROLL_LO && set.roll <= ROLL_HI
        && set.crowd <= 10u && set.fx <= 10u)
        return;
    set.magic = SET_MAGIC;
    set.style = 0;
    set.tonic = 0;
    set.tempo = 100;
    set.roll = 70;
    set.crowd = 7;
    set.fx = 7;
    set.rsv[0] = set.rsv[1] = 0;
}

static void settings_use(void)
{
    bd.style = set.style;
    bd.tonic = (int8_t)(set.tonic > 6u ? set.tonic - 12 : set.tonic);
    bd.tempo = (float)set.tempo * 0.01f;
    bd.roll_s = (float)set.roll * 0.1f;
    bd.crowd = set.crowd;
    bd.fx = set.fx;
}

/* ------------------------------------------------------- the interface --- */
static const struct { const char *tile, *title, *hint; uint16_t rgb; } MOMENT[NMOMENT] = {
    [M_OFF]  = {"", "", "AIM starts a throw", RGB(150, 150, 150)},
    [M_IDLE] = {"", "", "AIM starts a throw", RGB(150, 150, 150)},
    [M_AIM]  = {"AIM", "TAKING AIM", "press ROLL when the ball goes", RGB(150, 130, 255)},
    [M_ROLL] = {"ROLL", "IT ROLLS ...", "how does it end?", RGB(70, 190, 255)},
    [M_WOW]  = {"WOW", "BEAUTIFUL!", "", RGB(255, 210, 60)},
    [M_OOH]  = {"OOH", "SO CLOSE!", "", RGB(120, 220, 110)},
    [M_HIT]  = {"HIT", "KNOCKED OUT!", "", RGB(255, 130, 40)},
    [M_PIT]  = {"PIT", "IN THE PIT", "", RGB(90, 150, 230)},
    [M_TAPE] = {"TAPE", "WHO IS CLOSER?", "measure, then WOW or OOH", RGB(60, 210, 190)},
    [M_WIN]  = {"WIN", "GAME WON!", "", RGB(255, 80, 110)}};
/* the white key k, 0..15, and the black one, 0..10 (0xFF: not that colour) */
static uint8_t white_of[NKEYS], black_of[NKEYS];
static uint32_t moment_keys[NMOMENT];

static struct {
    char msg[2][24];
    uint32_t msg_until, keys, btn, t_draw, t_moment, t_ask;
    uint8_t help, all, was, demo, demo_at;
    uint32_t t_demo;
} ui;

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = (plat_ms() + 1400u) | 1u;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        text_cat(t, " ");
        text_cat(t, ui.msg[1]);
        ann_say(t, 0, ANN_NOW);
    }
}

static void speak(void)                  /* a screen reader that starts listening (or asks) hears where it is */
{
    char t[64];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, STYLES[set.style].name);
        text_cat(t, ". ");
        text_cat(t, MOMENT[bd.moment].title);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void moment_ask(uint32_t m)
{
    const uint32_t now = plat_ms(), was = bd.moment;
    /* the ball has arrived: the next roll's rise is as long as the balls here take */
    if (was == M_ROLL && m >= M_WOW && m <= M_PIT && !ui.demo) {
        const int32_t took = (int32_t)((now - ui.t_ask) / 100u);
        if (took >= (int32_t)ROLL_LO && took <= (int32_t)ROLL_HI) {
            set.roll = (uint8_t)(((int32_t)set.roll * 2 + took + 1) / 3);
            settings_use();
        }
    }
    ui.t_ask = now;
    band_ask(ASK_MOMENT | m);
}

/* the demo: four throws, the tape and the end of a game */
static const struct { uint8_t tenths, moment; } DEMO[] = {
    {90, M_IDLE}, {130, M_AIM}, {55, M_ROLL}, {80, M_WOW}, {70, M_AIM}, {55, M_ROLL}, {80, M_PIT}, {70, M_AIM}, {55, M_ROLL},
    {60, M_OOH}, {60, M_AIM}, {50, M_ROLL}, {60, M_HIT}, {90, M_TAPE}, {250, M_WIN}};
#define NDEMO (sizeof DEMO / sizeof DEMO[0])

static void demo_off(void)
{
    ui.demo = 0;
}

static void demo_run(uint32_t now)
{
    if (!ui.demo || (int32_t)(now - ui.t_demo) < 0)
        return;
    if (ui.demo_at == NDEMO) {
        ui.demo = 0;
        bd.resume = 0;
        moment_ask(M_OFF);
        return;
    }
    ui.t_demo = now + DEMO[ui.demo_at].tenths * 100u;
    moment_ask(DEMO[ui.demo_at].moment);
    ui.demo_at++;
}

static void style_by(int32_t d)
{
    set.style = (uint8_t)((set.style + (d > 0 ? 1u : NSTYLE - 1u)) % NSTYLE);
    set_dirty = 1;
    settings_use();
    if (bd.moment == M_IDLE)
        band_ask(ASK_MOMENT | M_IDLE);
    app_say("STYLE", STYLES[set.style].name);
}

static void press(uint32_t b)
{
    switch (b) {
    case B_PLAY:                         /* music between the throws; or, while anything sounds, silence */
        demo_off();
        if (bd.moment == M_OFF) {
            bd.resume = 1;
            moment_ask(M_IDLE);
        } else {
            bd.resume = 0;
            moment_ask(M_OFF);
        }
        break;
    case B_REC:
        if (ui.demo) {
            demo_off();
            bd.resume = 0;
            moment_ask(M_OFF);
        } else {
            ui.demo = 1;
            ui.demo_at = 0;
            ui.t_demo = plat_ms();
            bd.resume = 1;
            ui.help = 0;
            ui.all = 1;
        }
        app_say("DEMO", ui.demo ? "ON" : "OFF");
        break;
    case B_SAVE:
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set)) {
            app_say("SAVING FAILED", "");
        } else {
            set_dirty = 0;
            app_say("SAVED", "");
        }
        break;
    case B_FX:
        ui.help ^= 1u;
        ui.all = 1;
        break;
    case B_HOME:
        ui.help = 0;
        ui.all = 1;
        break;
    case B_OCTDN:
    case B_OCTUP:
        style_by(b == B_OCTUP ? 1 : -1);
        break;
    default:
        app_say("FX", "SHOWS THE KEYS");
    }
}

static void turn(uint32_t e, int32_t d)
{
    char t[24];
    if (e == EN_SELECT || e == EN_ALGO) {
        style_by(d);
        return;
    }
    set_dirty = 1;
    switch (e) {
    case EN_PRESET:
        set.tonic = (uint8_t)((set.tonic + (d > 0 ? 1u : 11u)) % 12u);
        app_say("KEY", TONIC[set.tonic]);
        break;
    case EN_K1:
        set.tempo = (uint8_t)clamp(set.tempo + d, 70, 140);
        int_text(set.tempo, t);
        text_cat(t, " %");
        app_say("TEMPO", t);
        break;
    case EN_K2: {
        const int32_t v = clamp((set.roll + 2) / 5 * 5 + 5 * d, (int32_t)ROLL_LO, (int32_t)ROLL_HI);
        set.roll = (uint8_t)v;
        int_text(v / 10, t);
        text_cat(t, v % 10 ? ".5 S" : " S");
        app_say("A BALL ROLLS", t);
        break;
    }
    case EN_K3:
        set.crowd = (uint8_t)clamp(set.crowd + d, 0, 10);
        int_text(set.crowd, t);
        app_say("CROWD", t);
        break;
    default:
        set.fx = (uint8_t)clamp(set.fx + d, 0, 10);
        int_text(set.fx, t);
        app_say("EFFECTS", t);
        break;
    }
    settings_use();
}

static void input(void)
{
    const uint32_t keys = plat_keys(), btn = plat_buttons(), now = plat_ms();
    uint32_t k, lit = 0, dim = 0, b;
    int32_t e;
    demo_run(now);
    for (k = 0; k < NKEYS; k++) {
        if (!(keys >> k & 1u) || (ui.keys >> k & 1u))
            continue;
        if (black_of[k] != 0xFFu) {
            band_ask(ASK_FX + black_of[k]);
            app_say(FX_NAME[black_of[k]], "");
        } else {
            const uint32_t m = M_AIM + white_of[k] / 2u;
            /* both keys of a pair under one finger are one press */
            if ((ui.keys & moment_keys[m]) || (m == bd.moment && now - ui.t_ask < 120u))
                continue;
            demo_off();
            moment_ask(m);
        }
    }
    for (k = 0; k < NB; k++)
        if ((btn >> k & 1u) && !(ui.btn >> k & 1u))
            press(k);
    for (k = 0; k < NE; k++)
        if ((e = plat_enc((int)k)) != 0)
            turn(k, e);
    ui.keys = keys;
    ui.btn = btn;
    /* the lights: this moment's keys lit, what may come next glows */
    lit = keys | moment_keys[bd.moment];
    if (bd.moment == M_AIM)
        dim = moment_keys[M_ROLL];
    else if (bd.moment == M_ROLL)
        dim = moment_keys[M_WOW] | moment_keys[M_OOH] | moment_keys[M_HIT] | moment_keys[M_PIT];
    else if (bd.moment == M_TAPE)
        dim = moment_keys[M_WOW] | moment_keys[M_OOH] | moment_keys[M_WIN];
    else
        dim = moment_keys[M_AIM] | moment_keys[M_TAPE] | moment_keys[M_WIN];
    b = btn | (set_dirty ? 1u << B_SAVE : 0u) | (ui.demo ? 1u << B_REC : 0u) | (ui.help ? 1u << B_FX : 0u)
        | (bd.moment != M_OFF ? LED_PLAY_GREEN : 0u);
    plat_lights(b, lit, (1u << NB) - 1u, dim, 2);
}

void app_input_only(void) { input(); }

/* -------------------------------------------------------------- drawing --- */
#define C_WOOD RGB(200, 130, 60)
#define C_RING RGB(110, 60, 20)
#define C_WATER RGB(50, 110, 200)

static void text_mid(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(x - text_w(f, s) / 2, y, f, s, c);
}

static void disc(int32_t x, int32_t y, int32_t r, uint16_t c)
{
    int32_t j, w = 0;
    for (j = -r; j <= r; j++) {
        for (w = 0; (w + 1) * (w + 1) + j * j <= r * r + r / 2; w++)
            ;
        cv_rect(x - w, y + j, 2 * w + 1, 1, c);
    }
}

static void ball(int32_t x, int32_t y, uint16_t c)
{
    disc(x, y, 10, c);
    disc(x, y, 7, C_RING);
    disc(x, y, 5, c);
    disc(x, y, 1, C_RING);
}

static void draw_header(void)            /* 240 x 26: the name and the style; or a message */
{
    int32_t x;
    cv_begin(240, 26, C_BLACK);
    if (ui.msg_until) {
        x = cv_text(8, 4, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_HI);
    } else {
        cv_text(8, 4, &FONT_B, APP_NAME, C_WHITE);
        x = 232 - text_w(&FONT_XS, STYLES[set.style].name);
        cv_text(x, 8, &FONT_XS, STYLES[set.style].name, C_GRAY);
    }
    cv_blit(0, 0);
}

static void draw_title(uint32_t m, uint32_t t)   /* 240 x 40 at 28 */
{
    const char *s = m == M_OFF ? "READY" : m == M_IDLE ? "NEXT THROW?" : MOMENT[m].title;
    const int32_t shake = m == M_AIM ? (int32_t)(bd.heat * 3.4f) : 0;
    const felucca_font_t *f = text_w(&FONT_L, s) > 236 ? &FONT_B : &FONT_L;
    cv_begin(240, 40, C_BLACK);
    text_mid(120 + (shake ? (int32_t)(t / 33u * 7u % (uint32_t)(2 * shake + 1)) - shake : 0), f == &FONT_L ? 4 : 10, f, s,
             m > M_IDLE ? MOMENT[m].rgb : C_GRAY);
    cv_blit(0, 28);
}

#define LANE_H 92
#define FEATHER 186
static void draw_lane(uint32_t m, uint32_t t)    /* 240 x 92 at 70: the lane from above; t: ms into the moment */
{
    const int32_t mid = LANE_H / 2;
    const float s = (float)t * 0.001f;
    int32_t i, x, y;
    cv_begin(240, LANE_H, C_BLACK);
    for (i = 0; i < 68; i++) {           /* hollow: darkest at the sides */
        const int32_t d = i < 34 ? 33 - i : i - 34;
        cv_rect(6, 12 + i, 204, 1, RGB(120 - d, 88 - d, 54 - d));
    }
    cv_rect(210, 10, 26, 72, C_LINE);    /* the pit */
    cv_rect(212, 12, 22, 68, RGB(14, 26, 50));
    for (i = 0; i < 4; i++)
        cv_rect(214 + (int32_t)((t / 200u + (uint32_t)i * 5u) % 9u), 20 + i * 16, 9, 1, C_WATER);
    if (m == M_TAPE) {                   /* two balls and the tape, to one and the other */
        const int one = t / 900u & 1u;
        cv_line(FEATHER, mid, one ? 152 : 170, one ? 30 : 68, C_HI);
        ball(152, 30, one ? RGB(240, 180, 100) : C_WOOD);
        ball(168, 70, one ? RGB(170, 90, 70) : RGB(230, 130, 100));
    }
    cv_line(FEATHER, mid + 8, FEATHER + 4, mid - 12, C_WHITE);   /* the feather */
    for (i = 0; i < 12; i++)
        cv_line(FEATHER + 1 + i / 5, mid + 3 - i, FEATHER + 7 + i / 4, mid - 3 - i, i & 1 ? C_WHITE : C_GRAY);
    x = 24;
    y = mid;
    if (m == M_AIM) {                    /* it cannot wait */
        x += (int32_t)(2.0f + 4.0f * bd.heat * fm_sinf(s * (4.0f + 0.0f)));
        ball(x, y, C_WOOD);
    } else if (m == M_ROLL) {
        const float h = bd.heat < 1.0f ? bd.heat : 1.0f + 0.04f * (bd.heat - 1.0f);
        x += (int32_t)(146.0f * h * (1.55f - 0.55f * h));
        y += (int32_t)(26.0f * bd.sway);
        ball(x, y, C_WOOD);
    } else if (m == M_WOW) {
        const int32_t r = 14 + (int32_t)(t / 40u % 12u);
        for (i = 0; i < 12; i++) {
            const float a = (float)i * 0.5236f + s * 0.6f, c = fm_cosf(a), q = fm_sinf(a);
            cv_line(FEATHER - 13 + (int32_t)(c * (float)r), y + (int32_t)(q * (float)r), FEATHER - 13 + (int32_t)(c * (float)(r + 14)),
                    y + (int32_t)(q * (float)(r + 14)), MOMENT[M_WOW].rgb);
        }
        ball(FEATHER - 13, y, C_WOOD);
    } else if (m == M_OOH) {
        ball(FEATHER - 38, y + 14, C_WOOD);
    } else if (m == M_HIT) {
        const float f = s > 0.9f ? 0.9f : s;
        ball(FEATHER - 13 + (int32_t)(18.0f * f), y + 6 - (int32_t)(62.0f * f * (1.6f - f)), RGB(230, 110, 90));
        ball(FEATHER - 26 + (int32_t)(10.0f * (f < 0.2f ? 5.0f * f : 1.0f)), y + 6, C_WOOD);
        if (t < 260u)
            for (i = 0; i < 8; i++)
                cv_line(FEATHER - 15, y + 6, FEATHER - 15 + (int32_t)(24.0f * fm_cosf((float)i * 0.785f)),
                        y + 6 + (int32_t)(24.0f * fm_sinf((float)i * 0.785f)), C_WHITE);
    } else if (m == M_PIT) {
        if (s < 0.85f) {
            ball(170 + (int32_t)(62.0f * s), y + (int32_t)(12.0f * fm_sinf(s * 14.0f)), C_WOOD);
        } else {
            const int32_t r = 6 + (int32_t)(t / 45u % 24u);
            for (i = 0; i < 24; i++)
                cv_pset(223 + (int32_t)((float)(r / 2) * fm_cosf((float)i * 0.2618f)), y + (int32_t)((float)r * fm_sinf((float)i * 0.2618f)),
                        C_WHITE);
            if (s < 1.6f)
                ball(223, y, RGB(90, 80, 80));
        }
    } else if (m == M_WIN) {
        static const uint16_t C[4] = {RGB(255, 80, 110), RGB(255, 210, 60), RGB(70, 190, 255), RGB(120, 220, 110)};
        ball(FEATHER - 13, y, C_WOOD);
        for (i = 0; i < 40; i++) {
            const uint32_t h = (uint32_t)i * 2654435761u;
            cv_rect((int32_t)((h >> 8) % 238u) + (int32_t)((t / 60u + (uint32_t)i) & 3u), (int32_t)(((h >> 16) + t / (14u + h % 9u)) % LANE_H), 4, 3,
                    C[i & 3]);
        }
    } else if (m != M_TAPE) {
        ball(x, y, C_WOOD);
    }
    cv_blit(0, 70);
}

static void draw_foot(uint32_t m)        /* 240 x 74 at 164: the tension, the eight moments as their keys lie, a hint */
{
    const float h = bd.heat > 1.0f ? 1.0f : bd.heat;
    const char *s = ui.demo ? "demo: REC stops" : m == M_OFF ? "PLAY  music     REC  demo" : MOMENT[m].hint;
    uint32_t i;
    cv_begin(240, 74, C_BLACK);
    if (m == M_AIM || m == M_ROLL) {
        cv_rect(6, 4, 228, 6, C_LINE);
        cv_rect(6, 4, (int32_t)(228.0f * h), 6, MOMENT[m].rgb);
    }
    for (i = 0; i < 8u; i++) {
        const uint32_t k = M_AIM + i;
        const int32_t x = (int32_t)i * 30;
        cv_rect(x + 1, 16, 28, 30, k == m ? MOMENT[k].rgb : C_LINE);
        cv_rect(x + 1, 44, 28, 2, MOMENT[k].rgb);
        text_mid(x + 15, 24, &FONT_XS, MOMENT[k].tile, k == m ? C_BLACK : C_WHITE);
    }
    text_mid(120, 54, &FONT_S, *s ? s : "FX  all the keys", C_GRAY);
    cv_blit(0, 164);
}

static void draw_help(void)
{
    static const char *const H[10][2] = {
        {"white", "a pair for each moment"}, {"black", "drum ba-dum-tss cymbal"}, {"", "applause boing whistle horn"},
        {"", "bell cheers cuckoo oooh"}, {"PLAY", "music / silence"}, {"REC", "demo: a game"}, {"SELECT", "style"},
        {"K1 K2", "tempo, length of a roll"}, {"K3 K4", "crowd, black keys"}, {"PRESET", "key     SAVE  keep"}};
    uint32_t i, k;
    for (k = 0; k < 2u; k++) {
        cv_begin(240, 104, C_BLACK);
        for (i = 0; i < 5u; i++) {
            cv_text(6, 4 + (int32_t)i * 20, &FONT_XS, H[5u * k + i][0], C_HI);
            cv_text(54, 2 + (int32_t)i * 20, &FONT_S, H[5u * k + i][1], C_WHITE);
        }
        cv_blit(0, 28u + k * 104u);
    }
}

void app_init(void)
{
    static const uint8_t W[16] = PLAT_WHITE_KEYS, B[11] = PLAT_BLACK_KEYS;
    uint32_t i;
    settings_load();
    settings_use();
    band_init();
    for (i = 0; i < NMOMENT; i++)
        moment_keys[i] = 0;
    for (i = 0; i < NKEYS; i++)
        white_of[i] = black_of[i] = 0xFF;
    for (i = 0; i < 16u; i++) {
        white_of[W[i]] = (uint8_t)i;
        moment_keys[M_AIM + i / 2u] |= 1u << W[i];
    }
    for (i = 0; i < 11u; i++)
        black_of[B[i]] = (uint8_t)i;
    ui.demo = ui.help = 0;               /* (the simulator boots again with the memory as it was) */
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.all = 1;
}

void app_frame(void)
{
    static uint32_t was_head, was_foot;
    const uint32_t now = plat_ms(), m = bd.moment;
    uint32_t h;
    input();
    speak();
    if (m != ui.was) {
        ui.was = (uint8_t)m;
        ui.t_moment = now;
        if (ann_on() && MOMENT[m].title[0])
            ann_say(MOMENT[m].title, 0, ANN_NOW);
    }
    if (ui.msg_until && (int32_t)(now - ui.msg_until) >= 0)
        ui.msg_until = 0;
    if (ui.all)
        lcd_fill(0, 26, 240, 214, C_BLACK);
    h = ui.msg_until ^ (uint32_t)set.style;
    if (h != was_head || ui.all) {
        was_head = h;
        draw_header();
    }
    if (ui.help) {
        if (ui.all)
            draw_help();
    } else if (ui.all || now - ui.t_draw >= 33u) {
        ui.t_draw = now;
        draw_lane(m, now - ui.t_moment);
        h = m | (uint32_t)ui.demo << 8 | (m == M_AIM || m == M_ROLL ? now / 66u << 9 : 0u);
        if (ui.all || h != was_foot) {
            was_foot = h;
            draw_title(m, now);
            draw_foot(m);
        }
    }
    ui.all = 0;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "moment"))         /* M_*: 0 silence, 1 between throws, 2 aim, 3 roll, 4 wow .. 9 win */
        *got = bd.moment;
    else if (!strcmp(what, "heat"))      /* percent */
        *got = (int)(bd.heat * 100.0f + 0.5f);
    else if (!strcmp(what, "roll"))      /* tenths of a second */
        *got = set.roll;
    else if (!strcmp(what, "style"))
        *got = set.style;
    else if (!strcmp(what, "tempo"))
        *got = set.tempo;
    else if (!strcmp(what, "notes"))
        *got = (int)bd.count;
    else if (!strcmp(what, "voices")) {
        uint32_t i;
        for (*got = 0, i = 0; i < NV; i++)
            *got += vo[i].st != V_OFF;
    } else if (!strcmp(what, "demo"))
        *got = ui.demo;
    else
        return 0;
    return 1;
}
#endif
