/* SPDX-License-Identifier: MPL-2.0 */
/* TESLATUNES. On the road the car plays: its speed is the tempo and the layers, its power the light in the sound, its
 * brakes the drop (ride.h, music.h). In P the FM-1 plays the car: its lights on the keys or on the beat, its horn on the
 * last key. The car is reached over Bluetooth, with a key of our own that its owner lets in (car.h, car_proto.h).
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c and announce.c are
 * in scope. */
#include "car.h"
#include "music.h"
#include "ride.h"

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
#define SET_MAGIC 0x54534C41u            /* "TSLA" */
enum { LT_OFF, LT_KEYS, LT_BEAT, NLIGHTS };
static const char *const LIGHTS_NAME[NLIGHTS] = {"OFF", "ON THE KEYS", "ON THE BEAT"};
static const char *const TONIC[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
static struct {
    uint32_t magic;
    uint8_t style, tonic, speed, keys, motor, lights;
    int8_t extra, octave;                /* layers more or fewer than the speed asks */
    uint16_t lead;                       /* the lights go off this long before the beat, ms */
    carmem_t car;
} set;
static uint8_t set_dirty;

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC && set.style < NSTYLE
        && set.tonic < 12u && set.speed <= 130u && set.keys <= 10u && set.motor <= 10u && set.lights < NLIGHTS
        && set.extra >= -3 && set.extra <= 3 && set.octave >= -1 && set.octave <= 2 && set.lead <= 900u)
        return;
    {
        static const carmem_t none;
        set.car = none;
    }
    cr_copy((uint8_t *)set.car.vin, (const uint8_t *)"XP7Y_____________", 18);   /* (a Model Y built in Berlin begins so) */
    set.magic = SET_MAGIC;
    set.style = 0;
    set.tonic = 9;
    set.speed = 70;
    set.keys = 7;
    set.motor = 5;
    set.lights = LT_KEYS;
    set.extra = 0;
    set.octave = 0;
    set.lead = 250;
}

static int settings_save(void)
{
    if (plat_store_save(OBJ_SETTINGS, &set, sizeof set))
        return 0;
    set_dirty = car.changed = 0;
    return 1;
}

/* ------------------------------------------------------- the interface --- */
enum { PG_LIVE, PG_CAR, PG_VIN, PG_HELP };
static struct {
    char msg[2][24];
    uint32_t msg_until, keys, btn, t_draw, t_beat, beat;
    uint32_t step, t_step, t_flash, t_horn, flashed;     /* the last sixteenth and when; the car's lights and horn */
    uint8_t key_note[NKEYS];
    uint8_t page, all, at;                               /* at: the character of the VIN */
    uint8_t horn, only, refused;                         /* the horn is armed; the role to ask: listen only */
    float road;                                          /* metres, for the picture */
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
    static const char *const W[] = {"no car", "Bluetooth is not working", "looking for your car", "connecting ...",
                                    "hello, car ...", "needs your key card", "tap your key card", "connected",
                                    "the car is silent", "resting"};
    return me.demo ? "demo" : W[car_state()];
}

/* a screen reader that starts listening (or asks) hears where it is */
static void speak(void)
{
    char t[96], w[12];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, link_text());
        text_cat(t, ". SPEED ");
        int_text((int32_t)(me.kmh + 0.5f), w);
        text_cat(t, w);
        text_cat(t, ". TEMPO ");
        int_text((int32_t)(gv.bpm + 0.5f), w);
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

/* the keys: the white ones run up the pentatonic (every one fits), the black ones a chord's low notes */
static const uint8_t WHITE_AT[NKEYS] = {0, 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 7, 7, 8, 8, 9, 9, 10, 11, 11, 12, 12, 13, 14, 14, 15};
static const uint8_t BLACK_AT[NKEYS] = {0, 1, 0, 2, 0, 3, 0, 0, 4, 0, 5, 0, 0, 6, 0, 7, 0, 8, 0, 0, 9, 0, 10, 0, 0, 11, 0};
static int32_t key_note(uint32_t k)
{
    static const uint8_t ROOTS[2] = {0, 7};
    const int32_t t = set.tonic > 6u ? set.tonic - 12 : set.tonic;
    int32_t i, n;
    if (BLACK_AT[k]) {
        i = BLACK_AT[k] - 1;
        n = 36 + t + 12 * (i / 2) + ROOTS[i % 2];
    } else {
        i = WHITE_AT[k];
        n = 48 + t + scale_note(STYLE[set.style].major, i);
    }
    return clamp(n + 12 * set.octave, 24, 108);
}

/* ------------------------------------------------- the car as an instrument --- */
#define HORN_KEY (NKEYS - 1u)
static int car_plays(void) { return !me.demo && cp_parked(); }
static void flash(void)                  /* no faster than a car's relays and its neighbours like */
{
    const uint32_t now = plat_ms();
    if (now - ui.t_flash >= 700u && cp_command(RQ_FLASH)) {
        ui.t_flash = now;
        ui.flashed++;
    }
}
static void horn(void)
{
    const uint32_t now = plat_ms();
    if (now - ui.t_horn >= 2000u && cp_command(RQ_HORN)) {
        ui.t_horn = now;
        app_say("HORN", "");
    }
}
static void lights_on_beat(uint32_t now)
{
    const float ms16 = 15000.0f / gv.bpm;
    const uint32_t every = ms16 * 8.0f >= 900.0f ? 8u : 16u;
    static uint32_t done;
    uint32_t next;
    int32_t togo;
    cp.hold = 0;
    if (set.lights != LT_BEAT || !gv.run || !gv.steps || !car_plays())
        return;
    next = ((gv.steps - 1u) / every + 1u) * every;
    togo = (int32_t)((float)(next + 1u - gv.steps) * ms16) - (int32_t)(now - ui.t_step) - (int32_t)set.lead;
    if (next == done)
        return;
    cp.hold = togo < 350;                /* (one request at a time: keep the line free for it) */
    if (togo <= 0) {
        done = next;
        if (togo > -120)
            flash();
    }
}

static void press(uint32_t b)
{
    char t[24];
    const int st = car_state();
    switch (b) {
    case B_HOME:
        page_to(PG_LIVE);
        break;
    case B_GLO:
        page_to(ui.page == PG_CAR || ui.page == PG_VIN ? PG_LIVE : PG_CAR);
        break;
    case B_FX:
        page_to(ui.page == PG_HELP ? PG_LIVE : PG_HELP);
        break;
    case B_EDIT:
        ui.at = 0;
        page_to(ui.page == PG_VIN ? PG_CAR : PG_VIN);
        break;
    case B_SEL:
        if (ui.page == PG_VIN) {
            if (ui.at < 16u) {
                ui.at += set.car.vin[ui.at] != '_';
            } else if (vin_ok(set.car.vin)) {
                car_vin_changed();
                page_to(PG_CAR);
            } else {
                app_say("VIN", "17 CHARACTERS");
            }
            ui.all = 1;
        } else if (ui.page != PG_CAR) {
            page_to(PG_CAR);
        } else if (st == CAR_NONE) {
            if (vin_ok(set.car.vin)) {
                car_vin_changed();
            } else {
                ui.at = 0;
                page_to(PG_VIN);
            }
        } else if (st == CAR_KEY) {
            car_pair(ui.only ? ROLE_LISTEN : ROLE_PLAY);
            settings_save();             /* (the key must not get lost once the car has it) */
        } else if (st == CAR_REST) {
            car_awake();
        } else {
            car_let_go();
            app_say("CAR", "LET GO");
        }
        break;
    case B_PLAY:
        gv.run = !gv.run;
        me.autoplay = gv.run || me.gear == G_P;          /* (stopped on the road: silent until the next ride) */
        break;
    case B_REC:
        if (car_live() && cp.gear != G_P) {
            app_say("YOU ARE DRIVING", "NO DEMO");
            break;
        }
        me.demo ^= 1u;
        me.demo_t = plat_ms();
        me.moved = me.hist_n = 0;
        me.t_park = 0;
        me.gear = G_P;
        gv.run = me.demo;
        page_to(PG_LIVE);
        app_say("DEMO", me.demo ? "ON" : "OFF");
        break;
    case B_ENV:
        set.lights = (uint8_t)((set.lights + 1u) % NLIGHTS);
        set_dirty = 1;
        app_say("LIGHTS", LIGHTS_NAME[set.lights]);
        break;
    case B_SEQ:
        if (!ui.horn && !car_plays()) {
            app_say("HORN", "ONLY WHEN PARKED");
            break;
        }
        ui.horn ^= 1u;
        app_say("HORN", ui.horn ? "ON THE LAST KEY" : "OFF");
        break;
    case B_SAVE:
        app_say(settings_save() ? "SAVED" : "SAVING FAILED", "");
        break;
    case B_OCTDN:
    case B_OCTUP:
        if (ui.page == PG_VIN) {
            ui.at = (uint8_t)clamp(ui.at + (b == B_OCTUP ? 1 : -1), 0, 16);
            ui.all = 1;
            break;
        }
        set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -1, 2);
        set_dirty = 1;
        int_text(set.octave, t);
        app_say("OCTAVE", t);
        break;
    default:
        app_say("FX", "SHOWS THE BUTTONS");
    }
}

static void vin_turn(int32_t d)          /* the character at the cursor: 0-9, A-Z without I, O and Q */
{
    char *c = &set.car.vin[ui.at];
    if (*c == '_') {
        *c = d > 0 ? '0' : 'Z';
        d += d > 0 ? -1 : 1;
    }
    for (; d; d += d > 0 ? -1 : 1)
        do
            *c = (char)(d > 0 ? (*c == '9' ? 'A' : *c == 'Z' ? '0' : *c + 1) : (*c == 'A' ? '9' : *c == '0' ? 'Z' : *c - 1));
        while (!vin_char(*c));
    set.car.use = 0;                     /* (until it is whole again: SEL on the last one) */
    car_drop();
    ui.all = 1;
}

static void turn(uint32_t e, int32_t d)
{
    char t[24];
    if (e == EN_SELECT && ui.page == PG_VIN) {
        vin_turn(d);
        return;
    }
    if (e == EN_SELECT && ui.page == PG_CAR) {
        ui.only = d > 0;
        ui.all = 1;
        return;
    }
    set_dirty = 1;
    switch (e) {
    case EN_SELECT:
    case EN_ALGO:
        set.style = (uint8_t)((set.style + (d > 0 ? 1u : NSTYLE - 1u)) % NSTYLE);
        app_say("STYLE", STYLE[set.style].name);
        break;
    case EN_PRESET:
        set.tonic = (uint8_t)((set.tonic + (d > 0 ? 1u : 11u)) % 12u);
        t[0] = 0;
        text_cat(t, TONIC[set.tonic]);
        text_cat(t, STYLE[set.style].major ? " MAJOR" : " MINOR");
        app_say("KEY", t);
        break;
    case EN_K1:
        if (me.by != BY_KNOB && (me.gear != G_P || me.moved)) {
            app_say("SPEED", "FOLLOWS THE CAR");
            break;
        }
        set.speed = (uint8_t)clamp(set.speed + d, 0, 130);
        int_text(set.speed, t);
        app_say("SPEED", t);
        break;
    case EN_K2:
        set.extra = (int8_t)clamp(set.extra + d, -3, 3);
        t[0] = 0;
        if (set.extra >= 0)
            text_cat(t, "+");
        int_text(set.extra, t + (set.extra >= 0));
        app_say("EXTRA LAYERS", t);
        break;
    case EN_K3:
        set.motor = (uint8_t)clamp(set.motor + d, 0, 10);
        int_text(set.motor, t);
        app_say("MOTOR", t);
        break;
    default:
        if (ui.page == PG_CAR) {
            set.lead = (uint16_t)clamp(set.lead + 10 * d, 0, 900);
            int_text(set.lead, t);
            app_say("LIGHTS EARLY, MS", t);
        } else {
            set.keys = (uint8_t)clamp(set.keys + d, 0, 10);
            int_text(set.keys, t);
            app_say("KEYS", t);
        }
        break;
    }
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, b, show = 0;
    const uint32_t now = plat_ms();
    int32_t e;
    car_poll();
    cp.period = cp.gear == G_P ? 500u : 200u;
    if (me.demo && car_live() && cp.gear != G_P)
        me.demo = 0;                     /* a real ride: the demo gives way */
    ride((float)set.speed, set.extra, set.style, set.tonic > 6u ? set.tonic - 12 : set.tonic);
    gv.mix = set.keys;
    gv.motor = set.motor;
    if (!car_plays())
        ui.horn = 0;                     /* armed for this stop only */
    if (cp.refused != ui.refused) {
        ui.refused = cp.refused;
        if (cp.refused)
            app_say(cp.refused == 2u ? "THIS KEY MAY" : "THE CAR", cp.refused == 2u ? "ONLY LISTEN" : "SAYS NO");
    }
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        const uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            ui.key_note[k] = 0;
            if (ui.page == PG_VIN) {     /* the first ten white ones: figures */
                if (!BLACK_AT[k] && WHITE_AT[k] < 10u) {
                    set.car.vin[ui.at] = (char)('0' + WHITE_AT[k]);
                    set.car.use = 0;
                    car_drop();
                    ui.at += ui.at < 16u;
                    ui.all = 1;
                }
                continue;
            }
            if (k == HORN_KEY && ui.horn) {
                horn();
                continue;
            }
            ui.key_note[k] = (uint8_t)key_note(k);
            key_play(1, ui.key_note[k], touch_vel(k));
            if (set.lights == LT_KEYS && car_plays())
                flash();
        } else if (!(keys & bit) && (ui.keys & bit) && ui.key_note[k]) {
            key_play(0, ui.key_note[k], 0);
        }
    }
    for (k = 0; k < NB; k++)
        if ((btn >> k & 1u) && !(ui.btn >> k & 1u))
            press(k);
    for (k = 0; k < NE; k++)
        if ((e = plat_enc((int)k)) != 0)
            turn(k, e);
    if (keys != ui.keys || btn != ui.btn || gv.run)
        car_awake();
    ui.keys = keys;
    ui.btn = btn;
    if (gv.steps != ui.step) {
        ui.step = gv.steps;
        ui.t_step = now;
    }
    lights_on_beat(now);
    if (gv.steps / 4u != ui.beat) {
        ui.beat = gv.steps / 4u;
        ui.t_beat = now;
    }
    /* the lights: on every beat as many keys as there are layers, from the left; the horn's key when it is armed */
    if (gv.run && now - ui.t_beat < 110u && !gv.at_drop)
        show = (1u << (gv.at_level * 5u + 1u)) - 1u;
    if (ui.horn)
        show |= 1u << HORN_KEY;
    b = btn | (set_dirty || car.changed ? 1u << B_SAVE : 0u) | (ui.horn ? 1u << B_SEQ : 0u) | (me.demo ? 1u << B_REC : 0u)
        | (set.lights != LT_OFF && car_plays() ? 1u << B_ENV : 0u)
        | (ui.page == PG_CAR || ui.page == PG_VIN ? 1u << B_GLO : ui.page == PG_HELP ? 1u << B_FX : 0u)
        | (gv.run ? LED_PLAY_GREEN : 0u);
    plat_lights(b, keys, (1u << NB) - 1u, show, 2);
}

void app_input_only(void) { input(); }

/* -------------------------------------------------------------- drawing --- */
static const char *const LAYER[NLEVEL] = {"PAD", "BASS", "KICK", "SNARE", "ARP", "LEAD"};
#define C_ROAD RGB(28, 30, 38)
#define C_OK RGB(80, 220, 120)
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
        cv_text(8, 4, &FONT_B, "TeslaTunes", C_WHITE);
        x = 232 - text_w(&FONT_XS, s);
        cv_text(x, 8, &FONT_XS, s, C_GRAY);
        cv_rect(x - 12, 11, 6, 6, me.demo || car_live() ? C_OK : C_DIM);
    }
    cv_blit(0, 0);
}

static void draw_live(void)              /* 240 x 104 at 26: the road, the speed, the tempo, the power */
{
    static const char *const GEAR[5] = {"P", "P", "R", "N", "D"};
    const int32_t top = 46;              /* the horizon */
    const uint16_t c = gv.run ? zone_rgb(gv.at_level) : C_DIM;
    const int parked = me.gear == G_P && !me.moved;
    char t[24];
    int32_t y, w;
    cv_begin(240, 104, C_BLACK);
    for (y = top; y < 94; y++) {         /* a row of road: as far away as 1 / its distance from the horizon */
        const float d = 260.0f / (float)(y - top + 3);
        const int32_t half = 4 + (y - top) * 2;
        const float at = (d + ui.road) / 12.0f;
        const float f = at - (float)(int32_t)at;
        cv_rect(120 - half, y, 2 * half, 1, C_ROAD);
        w = 1 + (y - top) / 16;
        cv_rect(120 - half - w, y, w + 1, 1, c);
        cv_rect(120 + half, y, w + 1, 1, c);
        if (f < 0.45f)
            cv_rect(120 - w, y, 2 * w, 1, gv.at_drop && gv.run ? C_DIM : C_WHITE);
    }
    int_text((int32_t)(me.kmh + 0.5f), t);
    y = cv_text(8, 0, &FONT_L, t, C_WHITE);
    cv_text(y + 5, 17, &FONT_XS, "km/h", C_GRAY);
    int_text((int32_t)(gv.bpm + 0.5f), t);
    cv_text(232 - text_w(&FONT_L, t), 0, &FONT_L, t, gv.run ? C_WHITE : C_GRAY);
    cv_text(232 - text_w(&FONT_XS, "bpm"), 36, &FONT_XS, "bpm", C_GRAY);
    text_mid(120, 6, &FONT_B, parked && me.by == BY_KNOB ? "-" : GEAR[me.gear], me.gear == G_R ? RGB(255, 90, 80) : C_HI);
    if (me.by == BY_LOST)
        text_mid(120, 26, &FONT_XS, "signal lost", RGB(255, 120, 90));
    else if (gv.run && gv.at_drop)
        text_mid(120, 26, &FONT_XS, "drop", C_OK);
    w = clamp((int32_t)(me.kw * (me.kw < 0.0f ? 1.6f : 1.0f)), -116, 116);
    cv_rect(4, 97, 232, 5, C_LINE);      /* the power: given back to the left, used to the right */
    if (w < 0)
        cv_rect(120 + w, 97, -w, 5, C_OK);
    else
        cv_rect(120, 97, w, 5, RGB(255, 140, 40));
    cv_rect(119, 95, 2, 9, C_WHITE);
    cv_blit(0, 26);
}

static void draw_layers(void)            /* 240 x 30 at 134 */
{
    uint32_t i;
    cv_begin(240, 30, C_BLACK);
    for (i = 0; i < NLEVEL; i++) {
        const int32_t x = 3 + (int32_t)i * 39;
        const int on = gv.run && i <= gv.at_level && !(gv.at_drop && i && i < 4u), soon = i <= gv.level;
        cv_rect(x, 2, 37, 24, on ? zone_rgb(i) : C_LINE);
        if (soon && !on)
            cv_rect(x, 24, 37, 2, zone_rgb(i));
        text_mid(x + 18, 7, &FONT_XS, LAYER[i], on ? C_BLACK : C_GRAY);
    }
    cv_blit(0, 134);
}

static void draw_foot(void)              /* 240 x 72 at 166: the ride so far; parked, what the keys do to the car */
{
    char t[32];
    uint32_t i;
    cv_begin(240, 72, C_BLACK);
    if (car_plays() && !me.moved) {
        int32_t x = cv_text(8, 4, &FONT_XS, "ENV  LIGHTS", C_GRAY);
        cv_text(x + 8, 4, &FONT_XS, LIGHTS_NAME[set.lights], set.lights ? C_HI : C_WHITE);
        x = cv_text(8, 24, &FONT_XS, "SEQ  HORN", C_GRAY);
        cv_text(x + 8, 24, &FONT_XS, ui.horn ? "ON THE LAST KEY" : "OFF", ui.horn ? RGB(255, 120, 90) : C_WHITE);
        if (plat_ms() - ui.t_flash < 500u)
            cv_rect(212, 6, 20, 20, RGB(255, 220, 120));
    } else if (me.hist_n > 1u) {
        for (i = 0; i < me.hist_n; i++) {
            const int32_t h = clamp(me.hist[i] * 50 / 130, 1, 50);
            cv_rect(10 + (int32_t)i * 2, 52 - h, 2, h, zone_rgb(level_of((float)me.hist[i], 0)));
        }
    } else {
        text_mid(120, 6, &FONT_S, car_state() == CAR_NONE ? "GLO  connect your car" : "drive, or play in P", C_WHITE);
        text_mid(120, 28, &FONT_S, "REC  demo      PLAY  start", C_GRAY);
    }
    cv_text(6, 57, &FONT_XS, STYLE[set.style].name, C_HI);
    t[0] = 0;
    text_cat(t, TONIC[set.tonic]);
    text_cat(t, STYLE[set.style].major ? " major" : " minor");
    cv_text(234 - text_w(&FONT_XS, t), 57, &FONT_XS, t, C_GRAY);
    cv_blit(0, 166);
}

static void lines(int32_t y, const char *const *s, uint32_t n)       /* a strip of centred lines, the first one large */
{
    uint32_t i;
    cv_begin(240, 104, C_BLACK);
    for (i = 0; i < n && s[i]; i++)
        text_mid(120, i ? 14 + (int32_t)i * 20 : 6, i ? &FONT_S : &FONT_B, s[i], i ? C_GRAY : C_WHITE);
    cv_blit(0, y);
}

static void draw_car(void)
{
    static const char *const T[][4] = {
        {"Your Tesla", "Its VIN tells the FM-1", "which car to look for.", "EDIT  enter the VIN"},
        {"Bluetooth is not working", "Switch the FM-1 off and on.", 0, 0},
        {"Looking for your car ...", "Stand next to it, or sit in it.", 0, 0},
        {"Connecting ...", 0, 0, 0},
        {"Hello, car ...", 0, 0, 0},
        {"May I have a key?", "A driver key is a real one,", "as your phone's. Take it away", "in Controls > Locks."},
        {"Tap your key card", "on the console, where you", "always do. Then confirm on", "the car's screen."},
        {"Connected", 0, 0, 0},
        {"The car is silent", "Open a door to wake it up.", 0, 0},
        {"Resting", "The car may sleep now.", "Any key: connect again.", 0}};
    const int st = car_state();
    const char *foot = "SEL  let go     HOME  back";
    char t[32], w[12];
    lines(34, T[st], 4);
    cv_begin(240, 96, C_BLACK);
    if (cp.pair == PAIR_REFUSED && st == CAR_KEY) {
        t[0] = 0;
        text_cat(t, "refused (");
        int_text(cp.pair_info, w);
        text_cat(t, w);
        text_cat(t, ")");
        text_mid(120, 0, &FONT_XS, t, RGB(255, 120, 90));
    } else if (car.why && !car.link) {
        text_mid(120, 0, &FONT_S, car.why, RGB(255, 120, 90));
    } else if (st == CAR_LOOKING && car.others) {
        text_mid(120, 0, &FONT_XS, "another Tesla is here: is the VIN right?", RGB(255, 120, 90));
    }
    if (st == CAR_NONE) {
        foot = vin_ok(set.car.vin) ? "SEL  connect     EDIT  VIN" : "HOME  back";
    } else if (st == CAR_KEY) {
        cv_rect(4, ui.only ? 41 : 19, 232, 21, C_LINE);
        cv_text(12, 23, &FONT_XS, "LISTEN + PLAY   (driver key)", ui.only ? C_GRAY : C_WHITE);
        cv_text(12, 45, &FONT_XS, "LISTEN ONLY   (no lights, no horn)", ui.only ? C_WHITE : C_GRAY);
        foot = "SELECT  choose     SEL  ask";
    } else if (st == CAR_READY) {
        int32_t x = cv_text(12, 20, &FONT_XS, "ANSWERS IN", C_GRAY);
        int_text((int32_t)cp.rtt, t);
        text_cat(t, " ms");
        cv_text(x + 8, 20, &FONT_XS, t, C_HI);
        x = cv_text(12, 40, &FONT_XS, "K4  LIGHTS EARLY", C_GRAY);
        int_text(set.lead, t);
        text_cat(t, " ms");
        cv_text(x + 8, 40, &FONT_XS, t, C_HI);
    }
    text_mid(120, 74, &FONT_S, foot, C_WHITE);
    cv_blit(0, 140);
}

static void draw_vin(void)
{
    char t[2] = {0, 0};
    uint32_t i;
    cv_begin(240, 104, C_BLACK);
    text_mid(120, 2, &FONT_B, "The car's VIN", C_WHITE);
    text_mid(120, 26, &FONT_XS, "in the app, or on screen: Controls > Software", C_GRAY);
    for (i = 0; i < 17u; i++) {          /* two rows: 9 and 8 */
        const int32_t x = 17 + (int32_t)(i % 9u) * 23, y = i < 9u ? 46 : 74;
        cv_rect(x, y, 21, 25, i == ui.at ? C_HI : C_LINE);
        t[0] = set.car.vin[i];
        text_mid(x + 10, y + 4, &FONT_B, t, i == ui.at ? C_BLACK : C_WHITE);
    }
    cv_blit(0, 34);
    cv_begin(240, 96, C_BLACK);
    text_mid(120, 8, &FONT_S, "SELECT  character", C_GRAY);
    text_mid(120, 28, &FONT_S, "white keys  0 to 9", C_GRAY);
    text_mid(120, 48, &FONT_S, "OCT- OCT+  back, on", C_GRAY);
    text_mid(120, 74, &FONT_S, ui.at < 16u ? "SEL  next" : "SEL  look for this car", C_WHITE);
    cv_blit(0, 140);
}

static void draw_help(void)
{
    static const char *const H[10][2] = {
        {"PLAY", "music on / off"}, {"GLO", "your car"}, {"REC", "demo: a ride"}, {"ENV", "lights: keys, beat"},
        {"SEQ", "horn on the last key"}, {"SELECT", "style  (PRESET: key)"}, {"K1", "speed, when parked"},
        {"K2", "more or fewer layers"}, {"K3", "the motor's voice"}, {"K4", "volume of the keys"}};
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
    car.mem = &set.car;
    car.busy = car.link = car.rest = car.want_pair = 0;  /* (the simulator boots again with the memory as it was) */
    cp_close();
    car_name();
    car.quiet_t = plat_ms();
    me.demo = me.moved = me.hist_n = me.gear = me.drop = 0;
    me.gear = G_P;
    me.by = BY_KNOB;
    me.autoplay = 1;
    me.kmh = me.slow = (float)set.speed;
    me.t = plat_ms();
    ui.t_flash = ui.t_horn = plat_ms() - 60000u;
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    page_to(PG_LIVE);
}

void app_frame(void)
{
    static uint32_t was_head, was_car, t_road;
    const uint32_t now = plat_ms();
    uint32_t h;
    input();
    speak();
    if (car.changed && !gv.run)
        settings_save();                 /* the car is kept by itself, while no music plays (a write holds the sound) */
    if (ui.msg_until && (int32_t)(now - ui.msg_until) >= 0)
        ui.msg_until = 0;
    if (ui.all)
        lcd_fill(0, 26, 240, 214, C_BLACK);
    h = ui.msg_until ^ (uint32_t)(uintptr_t)link_text() ^ (uint32_t)(me.demo || car_live());
    if (h != was_head || ui.all) {
        was_head = h;
        draw_header();
    }
    ui.road += me.kmh / 3.6f * (float)(now - t_road) * 0.001f * (gv.back ? -1.0f : 1.0f);
    t_road = now;
    if (ui.road > 1200.0f)
        ui.road -= 1200.0f;
    if (ui.road < 0.0f)
        ui.road += 1200.0f;
    if (ui.page == PG_LIVE) {
        if (ui.all || now - ui.t_draw >= 33u) {
            static uint32_t was_layers, t_foot;
            ui.t_draw = now;
            draw_live();
            h = gv.at_level | (uint32_t)gv.level << 4 | (uint32_t)gv.run << 8 | (uint32_t)gv.at_drop << 9;
            if (ui.all || h != was_layers) {
                was_layers = h;
                draw_layers();
            }
            if (ui.all || now - t_foot >= 250u) {
                t_foot = now;
                draw_foot();
            }
        }
    } else if (ui.page == PG_CAR) {
        h = now / 500u;
        if (ui.all || h != was_car) {
            was_car = h;
            draw_car();
        }
    } else if (ui.all) {
        if (ui.page == PG_VIN)
            draw_vin();
        else
            draw_help();
    }
    ui.all = 0;
}

#ifdef PLAT_HOST
static int sim_beat(void)                /* ms since the half bar began */
{
    return gv.steps ? (int)((float)((gv.steps - 1u) % 8u) * 15000.0f / gv.bpm) + (int)(plat_ms() - ui.t_step) : -1;
}
int app_expect(const char *what, int *got)
{
    static const struct { const char *name; volatile uint8_t *v; } B[] = {{"level", &gv.level}, {"at_level", &gv.at_level},
        {"run", &gv.run}, {"drop", &gv.drop}, {"at_drop", &gv.at_drop}, {"back", &gv.back}, {"style", &gv.style}, {"by", &me.by},
        {"gear", &me.gear}, {"demo", &me.demo}, {"horn", &ui.horn}, {"page", &ui.page}, {"refused", &cp.refused},
        {"has_key", &set.car.has_key}, {"rest", &car.rest}, {"at", &ui.at}};
    uint32_t i;
    for (i = 0; i < sizeof B / sizeof B[0]; i++)
        if (!strcmp(what, B[i].name)) {
            *got = *B[i].v;
            return 1;
        }
    if (!strcmp(what, "bpm"))
        *got = (int)(gv.bpm + 0.5f);
    else if (!strcmp(what, "kmh"))
        *got = (int)(me.kmh + 0.5f);
    else if (!strcmp(what, "heat"))
        *got = (int)(gv.heat * 100.0f);
    else if (!strcmp(what, "motor"))     /* its note */
        *got = (int)gv.mnote;
    else if (!strcmp(what, "load"))
        *got = (int)(gv.mload * 100.0f);
    else if (!strcmp(what, "car"))       /* CAR_* */
        *got = car_state();
    else if (!strcmp(what, "faults"))
        *got = (int)cp.faults;
    else if (!strcmp(what, "polls"))     /* the simulated car: drive states asked, its lights, its horn */
        *got = (int)sim.polls;
    else if (!strcmp(what, "flashes"))
        *got = (int)sim.flashes;
    else if (!strcmp(what, "horns"))
        *got = (int)sim.horns;
    else if (!strcmp(what, "role"))
        *got = (int)sim.role;
    else if (!strcmp(what, "sections"))
        *got = (int)gv.sect;
    else if (!strcmp(what, "vin4"))      /* the VIN's fifth character */
        *got = set.car.vin[4];
    else if (!strcmp(what, "sixteenths"))
        *got = (int)gv.steps;
    else if (!strcmp(what, "beat_err"))  /* the last flash: ms after a half bar began, at the car; -1 none */
        *got = sim.beat_err;
    else
        return 0;
    return 1;
}
#endif
