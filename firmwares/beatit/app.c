/* SPDX-License-Identifier: MPL-2.0 */
/* BEATit: music on your steps and your heartbeat. A watch in Virtual Run or a heart rate strap connects over Bluetooth
 * (sensor_gattc.c, sensors.h); the steps set the tempo and the heart rate the layers of the band (groove.h). With a heart
 * rate alone the tempo is the heart's; with nothing, the knobs set both.
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c and announce.c are
 * in scope. */
#include "groove.h"
#include "sensors.h"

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
#define SET_MAGIC 0x42454154u            /* "BEAT" */
enum { ST_AUTO, ST_ONE, ST_TWO, NSTEPS };
static const char *const STEPS_NAME[NSTEPS] = {"AUTO", "ZOALS VERZONDEN", "DUBBEL"};
static const char *const TONIC[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
static struct {
    uint32_t magic;
    uint8_t style, tonic, max_hr, steps, keys, bpm, level, hand;
    int8_t extra, octave;                /* layers more or fewer than the heart asks */
    remembered_t mem;                    /* the sensor of last time */
} set;
static uint8_t set_dirty;

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC && set.style < NSTYLE
        && set.tonic < 12u && set.max_hr >= 120u && set.max_hr <= 220u && set.steps < NSTEPS && set.keys <= 10u
        && set.bpm >= 50u && set.bpm <= 200u && set.level < NLEVEL && set.hand < 2u && set.extra >= -3 && set.extra <= 3
        && set.octave >= -1 && set.octave <= 2)
        return;
    {
        const remembered_t none = {{{0}, 0, 0, 0, {0}, {0}, 0}, 0, 0, {0}};
        set.mem = none;
    }
    set.magic = SET_MAGIC;
    set.style = 0;
    set.tonic = 9;
    set.max_hr = 185;
    set.steps = ST_AUTO;
    set.keys = 7;
    set.bpm = 120;
    set.level = 2;
    set.hand = 0;
    set.extra = 0;
    set.octave = 0;
}

static int settings_save(void)
{
    if (plat_store_save(OBJ_SETTINGS, &set, sizeof set))
        return 0;
    set_dirty = sn.changed = 0;
    return 1;
}

/* ---------------------------------------------------------- the runner --- */
/* the demo: a runner of 100 seconds, sent through the same readers as a real sensor's */
static uint8_t demo_on;
static uint32_t demo_t, demo_sent;
static const struct { uint8_t t, hr, cad; } DEMO[] = {{0, 84, 0}, {5, 88, 52}, {20, 112, 56}, {28, 126, 78}, {45, 150, 82}, {60, 168, 86},
                               {76, 179, 90}, {82, 176, 58}, {92, 150, 54}, {93, 146, 0}, {100, 112, 0}};

static void demo_run(uint32_t now)
{
    const uint32_t t = (now - demo_t) % 100000u;
    uint32_t i = 0, a, b;
    uint8_t hr[2] = {0x06, 0}, rsc[4] = {0, 0, 0, 0};
    if (!demo_on || now - demo_sent < 1000u)
        return;
    demo_sent = now;
    while (DEMO[i + 1u].t * 1000u <= t)
        i++;
    a = DEMO[i].t * 1000u;
    b = DEMO[i + 1u].t * 1000u;
    hr[1] = (uint8_t)(DEMO[i].hr + ((int32_t)DEMO[i + 1u].hr - DEMO[i].hr) * (int32_t)(t - a) / (int32_t)(b - a));
    if (DEMO[i].cad) {
        const uint32_t v = DEMO[i].cad < 70u ? 380u : 750u;   /* 1.5 m/s walking, 2.9 running */
        rsc[1] = (uint8_t)v;
        rsc[2] = (uint8_t)(v >> 8);
        rsc[3] = DEMO[i].cad;
    }
    sn_rx_hr(hr, 2);
    sn_rx_rsc(rsc, 4);
}

enum { BY_HAND, BY_STEPS, BY_HEART, BY_LAST };   /* what the tempo follows; BY_LAST: the signal is gone, held */
static struct {
    float bpm;
    uint8_t by, seen;                    /* the best signal since the hand let go: 0 none, 1 the heart's, 2 the steps' */
    uint32_t hr, t, stand;               /* the heart rate now (0 none); the last pass; standing since (0: moving) */
    int32_t steps;
    uint8_t had_hr;                      /* ... and whether the heart was in it */
    uint8_t level, autoplay;             /* autoplay: the first signal starts the music */
#define HIST 118u
    uint8_t hist[HIST], hist_n;          /* the heart rate, a point every 5 s */
    uint32_t t_hist;
} me;

static uint32_t level_of(uint32_t hr)    /* 0 under half the maximum, then one a tenth; 2 % of slack on the way down */
{
    const uint32_t pct10 = hr * 1000u / set.max_hr;
    uint32_t l = me.level;
    while (l < NLEVEL - 1u && pct10 >= 500u + 100u * l)
        l++;
    while (l && pct10 < 480u + 100u * (l - 1u))
        l--;
    return l;
}

static void follow(void)
{
    const uint32_t now = plat_ms();
    const float dt = (float)(now - me.t) * 0.001f;
    float goal = set.bpm, k;
    int32_t steps = sn_steps(demo_on ? ST_AUTO : set.steps);
    uint8_t by = BY_HAND, still = 0;
    if (now == me.t)
        return;
    me.t = now;
    me.hr = sn_hr();
    me.steps = steps;
    if (!me.seen)
        me.had_hr = 0;
    if (me.hr) {
        me.level = (uint8_t)level_of(me.hr);
        me.had_hr = 1;
    }
    if (!set.hand) {
        if (steps >= 50 && steps <= 230) {
            by = BY_STEPS;
            goal = (float)(steps > 200 ? 200 : steps);
            me.stand = 0;
        } else if (steps >= 0) {         /* a foot pod, and no steps: the tempo stays, after 3 s the band falls away */
            by = BY_STEPS;
            goal = me.bpm;
            if (!me.stand)
                me.stand = now | 1u;
            still = (int32_t)(now - me.stand) > 3000;
        } else if (me.hr) {
            by = BY_HEART;
            goal = (float)clamp((int32_t)me.hr, 50, 200);
        } else if (me.seen) {
            by = BY_LAST;
            goal = me.bpm;
        }
    }
    if (by == BY_STEPS || by == BY_HEART) {
        const uint8_t rank = by == BY_STEPS ? 2 : 1;
        if (rank > me.seen && !still) {  /* the first signal: there at once */
            me.bpm = goal;
            me.seen = rank;
            if (me.autoplay && !gv.run)
                gv.run = 1;
        }
        k = dt / 2.5f;                   /* then along with you, not after every step */
    } else {
        k = dt / 0.15f;
    }
    me.by = by;
    me.bpm += (goal - me.bpm) * (k > 1.0f ? 1.0f : k);
    gv.bpm = me.bpm;
    gv.still = still;
    if (by == BY_HAND) {
        gv.level = set.level;
        gv.heat = (float)set.level * 0.2f;
    } else if (me.hr) {
        const float h = ((float)me.hr / (float)set.max_hr - 0.45f) * 2.0f;
        gv.level = (uint8_t)clamp(me.level + set.extra, 0, (int32_t)NLEVEL - 1);
        gv.heat = h < 0.0f ? 0.0f : h > 1.0f ? 1.0f : h;
    } else if (by == BY_STEPS && !me.had_hr) {   /* a foot pod alone: the knob's layers */
        gv.level = set.level;
        gv.heat = (float)set.level * 0.2f;
    }                                    /* (the heart's signal gone: as it was) */
    gv.style = set.style;
    gv.tonic = (int8_t)(set.tonic > 6u ? set.tonic - 12 : set.tonic);
    gv.mix = set.keys;
    if (!me.hr) {
        me.t_hist = now - 5000u;
    } else if (now - me.t_hist >= 5000u) {
        uint32_t i;
        me.t_hist = now;
        if (me.hist_n == HIST) {
            for (i = 1; i < HIST; i++)
                me.hist[i - 1u] = me.hist[i];
            me.hist_n--;
        }
        me.hist[me.hist_n++] = (uint8_t)me.hr;
    }
}

/* ------------------------------------------------------- the interface --- */
enum { PG_LIVE, PG_LINK, PG_HELP };
static struct {
    char msg[2][24];
    uint32_t msg_until, keys, btn, t_draw, t_beat, beat;
    uint8_t key_note[NKEYS];
    uint8_t page, all, row;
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

static const char *link_text(void)       /* the connection in words */
{
    if (demo_on)
        return "demo";
    if (sn.link)
        return set.mem.name[0] ? set.mem.name : "sensor";
    if (plat_ble_state() == BLE_FAILED)
        return "Bluetooth werkt niet";
    if (sn.busy)
        return "verbinden ...";
    return set.mem.known && !set.mem.off ? "zoekt je sensor ..." : "geen sensor";
}

/* a screen reader that starts listening (or asks) hears where it is */
static void speak(void)
{
    char t[96], w[12];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, link_text());
        if (me.hr) {
            text_cat(t, ". HARTSLAG ");
            int_text((int32_t)me.hr, w);
            text_cat(t, w);
        }
        text_cat(t, ". TEMPO ");
        int_text((int32_t)(me.bpm + 0.5f), w);
        text_cat(t, w);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void page_to(uint32_t p)
{
    ui.page = (uint8_t)p;
    ui.all = 1;
}

/* the keys: the white ones run up the minor pentatonic (every one fits), the black ones a chord's low notes */
static const uint8_t WHITE_AT[NKEYS] = {0, 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 7, 7, 8, 8, 9, 9, 10, 11, 11, 12, 12, 13, 14, 14, 15};
static const uint8_t BLACK_AT[NKEYS] = {0, 1, 0, 2, 0, 3, 0, 0, 4, 0, 5, 0, 0, 6, 0, 7, 0, 8, 0, 0, 9, 0, 10, 0, 0, 11, 0};
static int32_t key_note(uint32_t k)
{
    static const uint8_t PENTA[5] = {0, 3, 5, 7, 10}, ROOTS[3] = {0, 7, 10};
    const int32_t t = set.tonic > 6u ? set.tonic - 12 : set.tonic;
    int32_t i, n;
    if (BLACK_AT[k]) {
        i = BLACK_AT[k] - 1;
        n = 36 + t + 12 * (i / 3) + ROOTS[i % 3];
    } else {
        i = WHITE_AT[k];
        n = 48 + t + 12 * (i / 5) + PENTA[i % 5];
    }
    return clamp(n + 12 * set.octave, 24, 108);
}

static void hand_to(uint8_t on)
{
    if (set.hand == on)
        return;
    set.hand = on;
    if (on) {                            /* takes over what is sounding now */
        set.bpm = (uint8_t)clamp((int32_t)(me.bpm + 0.5f), 50, 200);
        set.level = gv.level;
    }
    me.seen = 0;
    set_dirty = 1;
}

static void play_to(uint8_t on)
{
    gv.run = on;
    me.autoplay = 0;                     /* (from now on the player says when) */
}

static void press(uint32_t b)
{
    char t[24];
    int s;
    switch (b) {
    case B_HOME:
        page_to(PG_LIVE);
        break;
    case B_GLO:
        page_to(ui.page == PG_LINK ? PG_LIVE : PG_LINK);
        break;
    case B_FX:
        page_to(ui.page == PG_HELP ? PG_LIVE : PG_HELP);
        break;
    case B_SEL:
        if (ui.page != PG_LINK) {
            page_to(PG_LINK);
        } else if (sn.busy) {
            sn_let_go();
            sn.changed = 1;
            app_say("SENSOR", "LOSGELATEN");
        } else if ((s = sn_at(ui.row)) >= 0) {
            demo_on = 0;
            me.seen = 0;
            sn_connect(s);
        }
        break;
    case B_PLAY:
        play_to(!gv.run);
        break;
    case B_REC:
        if (sn.link) {
            app_say("SENSOR VERBONDEN", "");
            break;
        }
        demo_on ^= 1u;
        me.seen = 0;
        demo_t = plat_ms();
        demo_sent = demo_t - 1000u;
        if (demo_on) {
            hand_to(0);
            gv.run = 1;
            page_to(PG_LIVE);
        } else {
            sn.hr_any = sn.rsc_any = 0;
            gv.run = 0;
        }
        app_say("DEMO", demo_on ? "AAN" : "UIT");
        break;
    case B_SEQ:
        hand_to(!set.hand);
        app_say(set.hand ? "MET DE HAND" : "VOLGT JOU", "");
        break;
    case B_SAVE:
        app_say(settings_save() ? "BEWAARD" : "BEWAREN MISLUKT", "");
        break;
    case B_OCTDN:
    case B_OCTUP:
        set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -1, 2);
        set_dirty = 1;
        int_text(set.octave, t);
        app_say("OCTAAF", t);
        break;
    default:
        app_say("FX", "TOONT DE KNOPPEN");
    }
}

static void turn(uint32_t e, int32_t d)
{
    char t[24];
    if (e == EN_SELECT && ui.page == PG_LINK) {
        ui.row = (uint8_t)clamp(ui.row + d, 0, (int32_t)SN_MAX - 1);
        while (ui.row && sn_at(ui.row) < 0)
            ui.row--;
        ui.all = 1;
        return;
    }
    set_dirty = 1;
    switch (e) {
    case EN_SELECT:
    case EN_ALGO:
        set.style = (uint8_t)((set.style + (d > 0 ? 1u : NSTYLE - 1u)) % NSTYLE);
        app_say("STIJL", STYLE[set.style].name);
        break;
    case EN_PRESET:
        set.tonic = (uint8_t)((set.tonic + (d > 0 ? 1u : 11u)) % 12u);
        t[0] = 0;
        text_cat(t, TONIC[set.tonic]);
        text_cat(t, " KLEIN");
        app_say("TOONSOORT", t);
        break;
    case EN_K1:
        if (me.by != BY_HAND) {
            app_say("TEMPO VOLGT JOU", "SEQ: HAND");
            break;
        }
        set.bpm = (uint8_t)clamp(set.bpm + d, 50, 200);
        int_text(set.bpm, t);
        app_say("TEMPO", t);
        break;
    case EN_K2:
        if (me.by == BY_HAND || (me.by == BY_STEPS && !me.had_hr)) {
            set.level = (uint8_t)clamp(set.level + d, 0, (int32_t)NLEVEL - 1);
            int_text(set.level + 1, t);
            app_say("LAGEN", t);
        } else {
            set.extra = (int8_t)clamp(set.extra + d, -3, 3);
            t[0] = 0;
            if (set.extra >= 0)
                text_cat(t, "+");
            int_text(set.extra, t + (set.extra >= 0));
            app_say("EXTRA LAGEN", t);
        }
        break;
    case EN_K3:
        set.max_hr = (uint8_t)clamp(set.max_hr + d, 120, 220);
        int_text(set.max_hr, t);
        app_say("MAX HARTSLAG", t);
        break;
    default:
        if (ui.page == PG_LINK) {
            set.steps = (uint8_t)clamp(set.steps + (d > 0 ? 1 : -1), 0, NSTEPS - 1);
            app_say("STAPPEN", STEPS_NAME[set.steps]);
            ui.all = 1;
        } else {
            set.keys = (uint8_t)clamp(set.keys + d, 0, 10);
            int_text(set.keys, t);
            app_say("TOETSEN", t);
        }
        break;
    }
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, b, show = 0;
    int32_t e;
    sn_poll();
    if (sn.link && demo_on) {            /* a real one: the demo gives way */
        demo_on = 0;
        me.seen = 0;
    }
    demo_run(plat_ms());
    follow();
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        const uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            ui.key_note[k] = (uint8_t)key_note(k);
            key_play(1, ui.key_note[k], touch_vel(k));
        } else if (!(keys & bit) && (ui.keys & bit)) {
            key_play(0, ui.key_note[k], 0);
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
    if (gv.steps / 4u != ui.beat) {
        ui.beat = gv.steps / 4u;
        ui.t_beat = plat_ms();
    }
    /* the lights: on every beat as many keys as there are layers, from the left */
    if (gv.run && plat_ms() - ui.t_beat < 110u)
        show = (1u << (gv.at_level * 5u + 2u)) - 1u;
    b = btn | (set_dirty || sn.changed ? 1u << B_SAVE : 0u) | (set.hand ? 1u << B_SEQ : 0u) | (demo_on ? 1u << B_REC : 0u)
        | (ui.page == PG_LINK ? 1u << B_GLO : ui.page == PG_HELP ? 1u << B_FX : 0u) | (gv.run ? LED_PLAY_GREEN : 0u);
    plat_lights(b, keys, (1u << NB) - 1u, show, 2);
}

void app_input_only(void) { input(); }

/* -------------------------------------------------------------- drawing --- */
static const char *const LAYER[NLEVEL] = {"PAD", "KICK", "HATS", "SNARE", "ARP", "LEAD"};
static uint16_t zone_rgb(uint32_t l)     /* a layer's colour: calm blue to red */
{
    static const uint16_t C[NLEVEL] = {RGB(90, 150, 255), RGB(60, 210, 200), RGB(110, 220, 90), RGB(250, 210, 60),
                                       RGB(255, 140, 40), RGB(255, 60, 80)};
    return C[l < NLEVEL ? l : NLEVEL - 1u];
}

static void text_mid(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(x - text_w(f, s) / 2, y, f, s, c);
}

static void draw_header(void)            /* 240 x 26: the name and the connection; or a message */
{
    int32_t x;
    cv_begin(240, 26, C_BLACK);
    if (ui.msg_until) {
        x = cv_text(8, 4, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_HI);
    } else {
        const char *s = link_text();
        cv_text(8, 4, &FONT_B, "BEATit", C_WHITE);
        x = 232 - text_w(&FONT_XS, s);
        cv_text(x, 8, &FONT_XS, s, C_GRAY);
        cv_rect(x - 12, 11, 6, 6, sn.link || demo_on ? RGB(80, 220, 120) : C_DIM);
    }
    cv_blit(0, 0);
}

/* a heart round (x, y), r its half width: (u^2 + v^2 - 1)^3 < u^2 v^3, a row at a time from the middle outwards */
static void heart(int32_t x, int32_t y, float r, uint16_t c)
{
    int32_t i, j;
    for (j = (int32_t)(-1.2f * r); j <= (int32_t)(1.05f * r); j++) {
        const float v = -(float)j / r * 1.05f;
        int32_t a = -1, b = -1;
        for (i = 0; i <= (int32_t)(1.2f * r); i++) {
            const float u = (float)i / r * 1.12f, q = u * u + v * v - 1.0f;
            if (q * q * q < u * u * v * v * v) {
                if (a < 0)
                    a = i;
                b = i;
            }
        }
        if (a < 0)
            continue;
        cv_rect(x + a, y + j, b - a + 1, 1, c);
        cv_rect(x - b, y + j, b - a + 1, 1, c);
    }
}

static void draw_live(void)              /* 240 x 100 at 28: the heart and its rate, the tempo and what sets it */
{
    static const char *const BY[4] = {"met de hand", "je stappen", "je hartslag", "signaal weg"};
    const uint32_t now = plat_ms();
    const uint16_t c = me.hr ? zone_rgb(me.level) : C_DIM;
    char t[16];
    float beat = 0.0f;
    if (me.hr) {                         /* it beats at the rate measured (the sensors send a rate, not each beat) */
        static uint32_t t0;
        uint32_t ms = 60000u / me.hr, d = now - t0;
        if (d >= ms) {
            t0 = d > 2u * ms ? now : t0 + ms;
            d = now - t0;
        }
        beat = d < 260u ? 1.0f - (float)d / 260.0f : 0.0f;
    }
    cv_begin(240, 100, C_BLACK);
    heart(60, 50, 40.0f + 6.0f * beat, c);
    if (me.hr)
        int_text((int32_t)me.hr, t);
    else
        t[0] = '-', t[1] = '-', t[2] = 0;
    text_mid(60, 26, &FONT_L, t, me.hr ? C_BLACK : C_GRAY);
    int_text((int32_t)(me.bpm + 0.5f), t);
    text_mid(180, 4, &FONT_XS, "TEMPO", C_GRAY);
    text_mid(180, 18, &FONT_L, t, gv.run ? C_WHITE : C_GRAY);
    text_mid(180, 56, &FONT_S, gv.still ? "je staat stil" : BY[me.by], C_GRAY);
    {
        const uint32_t s = gv.steps ? (gv.steps - 1u) / 4u % 4u : 0u;
        int32_t i;
        for (i = 0; i < 4; i++)          /* the four beats */
            cv_rect(142 + i * 20, 82, 16, 8, gv.run && (uint32_t)i == s ? C_HI : C_LINE);
    }
    cv_blit(0, 28);
}

static void draw_layers(void)            /* 240 x 30 at 132 */
{
    uint32_t i;
    cv_begin(240, 30, C_BLACK);
    for (i = 0; i < NLEVEL; i++) {
        const int32_t x = 3 + (int32_t)i * 39;
        const int on = gv.run && i <= gv.at_level, soon = i <= gv.level && !gv.still;
        cv_rect(x, 2, 37, 24, on ? zone_rgb(i) : C_LINE);
        if (soon && !on)
            cv_rect(x, 24, 37, 2, zone_rgb(i));
        text_mid(x + 18, 7, &FONT_XS, LAYER[i], on ? C_BLACK : C_GRAY);
    }
    cv_blit(0, 132);
}

static void draw_foot(void)              /* 240 x 72 at 166: ten minutes of heart rate; before that, what to do */
{
    char t[32], w[12];
    uint32_t i;
    cv_begin(240, 72, C_BLACK);
    if (me.hist_n > 1u) {
        const int32_t lo = 50, hi = set.max_hr;
        for (i = 0; i < me.hist_n; i++) {
            const uint32_t p = me.hist[i] * 100u / set.max_hr;
            const int32_t h = clamp((me.hist[i] - lo) * 50 / (hi - lo), 1, 50);
            cv_rect(2 + (int32_t)i * 2, 52 - h, 2, h, zone_rgb(p < 50u ? 0u : p / 10u - 4u));
        }
    } else if (!sn.link && !demo_on) {
        text_mid(120, 6, &FONT_S, "GLO  sensor verbinden", C_WHITE);
        text_mid(120, 28, &FONT_S, "REC  demo      PLAY  start", C_GRAY);
    }
    cv_text(6, 57, &FONT_XS, STYLE[set.style].name, C_HI);
    t[0] = 0;
    if (me.steps > 0) {
        int_text(me.steps, w);
        text_cat(t, w);
        text_cat(t, " stappen/min");
    } else {
        text_cat(t, TONIC[set.tonic]);
        text_cat(t, " klein");
    }
    cv_text(234 - text_w(&FONT_XS, t), 57, &FONT_XS, t, C_GRAY);
    cv_blit(0, 166);
}

static void draw_link(void)
{
    uint32_t i, n = 0;
    cv_begin(240, 104, C_BLACK);
    if (sn.busy) {
        const int code = plat_ble_passkey();
        char t[24], w[12];
        text_mid(120, 8, &FONT_B, set.mem.name[0] ? set.mem.name : "sensor zonder naam", C_WHITE);
        text_mid(120, 34, &FONT_S, sn.link ? "verbonden" : "verbinden ...", sn.link ? RGB(80, 220, 120) : C_GRAY);
        if (code >= 0) {
            int_text(code, w);
            t[0] = 0;
            text_cat(t, "code: ");
            for (i = 0; w[i]; i++)
                ;
            for (; i < 6u; i++)
                text_cat(t, "0");
            text_cat(t, w);
            text_mid(120, 58, &FONT_B, t, C_HI);
        } else if (sn.link) {
            text_mid(120, 58, &FONT_S, sn_have == SN_HR ? "hartslag" : sn_have == SN_RSC ? "stappen" : "hartslag en stappen",
                     C_GRAY);
        }
    } else {
        for (i = 0; i < 4u; i++) {       /* four rows round the one chosen */
            const uint32_t r = (ui.row > 3u ? ui.row - 3u : 0u) + i;
            const int s = sn_at(r);
            const int32_t y = 2 + (int32_t)i * 25;
            if (s < 0)
                break;
            n++;
            if (r == ui.row)
                cv_rect(4, y, 232, 23, C_LINE);
            cv_text(12, y + 3, &FONT_B, sn_list[s].name[0] ? sn_list[s].name : "zonder naam", r == ui.row ? C_WHITE : C_GRAY);
        }
        if (!n) {
            text_mid(120, 10, &FONT_B, plat_ble_state() == BLE_READY ? "zoekt sensors ..." : "Bluetooth start ...", C_WHITE);
            text_mid(120, 38, &FONT_S, "Garmin: Virtual Run (stappen)", C_GRAY);
            text_mid(120, 58, &FONT_S, "of Deel hartslag", C_GRAY);
            text_mid(120, 78, &FONT_S, "Borstband: doe hem om", C_GRAY);
        }
    }
    cv_blit(0, 34);
    cv_begin(240, 96, C_BLACK);
    if (sn.why && !sn.busy)
        text_mid(120, 4, &FONT_S, sn.why, RGB(255, 120, 90));
    i = (uint32_t)cv_text(12, 34, &FONT_XS, "K4  STAPPEN", C_GRAY);
    cv_text((int32_t)i + 8, 34, &FONT_XS, STEPS_NAME[set.steps], C_HI);
    text_mid(120, 72, &FONT_S, sn.busy ? "SEL  loslaten     HOME  terug" : n ? "SELECT  kies     SEL  verbind" : "HOME  terug",
             C_WHITE);
    cv_blit(0, 140);
}

static void draw_help(void)
{
    static const char *const H[10][2] = {
        {"PLAY", "muziek aan / uit"}, {"GLO", "sensor verbinden"}, {"REC", "demo: een loper"},
        {"SEQ", "volgt jou / met de hand"}, {"SELECT", "stijl"}, {"PRESET", "toonsoort"}, {"K1", "tempo (met de hand)"},
        {"K2", "lagen meer of minder"}, {"K3", "je maximale hartslag"}, {"K4", "volume van de toetsen"}};
    uint32_t i, k;
    for (k = 0; k < 2u; k++) {
        cv_begin(240, 104, C_BLACK);
        for (i = 0; i < 5u; i++) {
            cv_text(8, 4 + (int32_t)i * 20, &FONT_XS, H[5u * k + i][0], C_HI);
            cv_text(62, 2 + (int32_t)i * 20, &FONT_S, H[5u * k + i][1], C_WHITE);
        }
        cv_blit(0, 28u + k * 104u);
    }
}

void app_init(void)
{
    settings_load();
    gr_init();
    sn.mem = &set.mem;
    demo_on = 0;                         /* (the simulator boots again with the memory as it was) */
    sn.busy = sn.link = sn.hr_any = sn.rsc_any = 0;
    me.seen = me.hist_n = 0;
    me.bpm = set.bpm;
    me.autoplay = 1;
    me.t = plat_ms();
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    page_to(PG_LIVE);
}

void app_frame(void)
{
    static uint32_t was_head, was_link;
    const uint32_t now = plat_ms();
    uint32_t h;
    input();
    speak();
    if (sn.changed && !gv.run && (sn.link || !sn.busy)) {
        settings_save();                 /* the sensor is kept by itself, while no music plays (a write holds the sound) */
        sn.changed = 0;
    }
    if (ui.msg_until && (int32_t)(now - ui.msg_until) >= 0)
        ui.msg_until = 0;
    if (ui.all)
        lcd_fill(0, 26, 240, 214, C_BLACK);
    h = ui.msg_until ^ (uint32_t)(uintptr_t)link_text();
    if (h != was_head || ui.all) {
        was_head = h;
        draw_header();
    }
    if (ui.page == PG_LIVE) {
        if (ui.all || now - ui.t_draw >= 33u) {
            static uint32_t was_layers, t_foot;
            ui.t_draw = now;
            draw_live();
            h = gv.at_level | (uint32_t)gv.level << 4 | (uint32_t)gv.run << 8 | (uint32_t)gv.still << 9;
            if (ui.all || h != was_layers) {
                was_layers = h;
                draw_layers();
            }
            if (ui.all || now - t_foot >= 500u) {
                t_foot = now;
                draw_foot();
            }
        }
    } else if (ui.page == PG_LINK) {
        h = now / 500u;
        if (ui.all || h != was_link) {
            was_link = h;
            while (ui.row && sn_at(ui.row) < 0)
                ui.row--;
            draw_link();
        }
    } else if (ui.all) {
        draw_help();
    }
    ui.all = 0;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "bpm"))
        *got = (int)(me.bpm + 0.5f);
    else if (!strcmp(what, "hr"))
        *got = (int)me.hr;
    else if (!strcmp(what, "steps"))     /* -1: no foot pod */
        *got = me.steps;
    else if (!strcmp(what, "by"))        /* BY_*: 0 the hand, 1 steps, 2 the heart, 3 the last signal */
        *got = me.by;
    else if (!strcmp(what, "level"))     /* asked, and sounding */
        *got = gv.level;
    else if (!strcmp(what, "at_level"))
        *got = gv.at_level;
    else if (!strcmp(what, "run"))
        *got = gv.run;
    else if (!strcmp(what, "still"))
        *got = gv.still;
    else if (!strcmp(what, "sixteenths"))
        *got = (int)gv.steps;
    else if (!strcmp(what, "link"))
        *got = sn.link;
    else if (!strcmp(what, "found"))
        for (*got = 0; sn_at((uint32_t)*got) >= 0;)
            ++*got;
    else if (!strcmp(what, "known"))
        *got = set.mem.known;
    else if (!strcmp(what, "style"))
        *got = set.style;
    else
        return 0;
    return 1;
}
#endif
