/* SPDX-License-Identifier: MPL-2.0 */
/* PARTITUUR: what you play on the M-VAVE FM-1, drawn as sheet music by an HP 7475A pen plotter while you play. You play
 * to a metronome; each beat is written down as it ends (score.h) and goes to the plotter (plotter.h) through a
 * USB-to-serial adapter on the FM-1 (usbser.h) or a page on a computer.
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c, announce.c and
 * usb_host.c are in scope. */
#include "fastmath.h"
#ifdef PLAT_HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

/* ================================================================ helpers === */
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

/* ================================================================== saved === */
#define SAVE_MAGIC 0x50415231u               /* "PAR1" */
typedef struct {
    uint32_t magic;
    int16_t bpm;
    int8_t sf;                               /* the key: sharps, < 0 flats */
    uint8_t beats, staves, grid, a3, link, pens, speed, click;
    uint8_t rsv[5];
} set_t;
static set_t set;

#include "score.h"
#ifndef PLAT_HOST
#include "usbser.h"
#endif
#include "plotter.h"

static void set_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SAVE_MAGIC || set.bpm < 40
        || set.bpm > 200 || set.sf < -5 || set.sf > 5 || set.beats < 2u || set.beats > 4u || set.staves > ST_PIANO
        || set.grid >= NGR || set.a3 > 1u || set.link > LK_HOST || set.pens > 1u || set.speed > 2u || set.click > 1u)
        set = (set_t){.magic = SAVE_MAGIC, .bpm = 80, .beats = 4, .grid = GR_8, .link = LK_USB, .click = 1};
}

/* ================================================================== synth === */
/* An electric piano: two-operator FM (ratio 1:1, a bright attack that mellows), twelve voices (as
 * KLINKTALS). The main loop sends note commands; the render plays them. */
#define NV 12
#define SRC_USER 0u
#define SRC_MIDI 1u
typedef struct {
    float ph, inc, env, menv, vel, edec;
    int16_t note;
    uint8_t src, held, on;
    uint32_t age;
} voice_t;
static voice_t vo[NV];
static uint32_t vo_age;
static float SINT[1025];
static float gain_now;

static inline float tsin(float p)            /* p in [0, 1) */
{
    float x = p * 1024.0f;
    int i = (int)x;
    float f = x - (float)i;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * f;
}

static void voice_on(int32_t note, uint32_t vel, uint32_t src)
{
    uint32_t i, best = 0, oldest = 0xFFFFFFFFu;
    if (note < 12 || note > 115)
        return;
    for (i = 0; i < NV; i++) {               /* the same note again: that voice; else a free one; else the oldest */
        if (vo[i].on && vo[i].note == note && vo[i].src == src) {
            best = i;
            oldest = 0;
            break;
        }
        if (!vo[i].on) {
            best = i;
            oldest = 0;
        } else if (oldest && vo[i].age < oldest) {
            oldest = vo[i].age;
            best = i;
        }
    }
    {
        voice_t *v = &vo[best];
        float f = 440.0f * fm_exp2f((float)(note - 69) / 12.0f);
        v->note = (int16_t)note;
        v->inc = f / 44100.0f;
        v->vel = 0.25f + 0.75f * (float)vel / 127.0f;
        v->env = v->env * 0.3f;              /* (a retrigger does not click to zero) */
        v->menv = 1.0f;
        v->src = (uint8_t)src;
        v->held = 1;
        v->on = 1;
        v->age = ++vo_age;
        /* higher notes die away faster, as on a real electric piano */
        v->edec = 1.0f - (0.000006f + f * 0.000000015f);
    }
}

static void voice_off(int32_t note, uint32_t src)
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (vo[i].on && vo[i].note == note && vo[i].src == src)
            vo[i].held = 0;
}

/* the metronome's click */
static float ck_ph, ck_inc, ck_env;
static void click(int accent)
{
    ck_ph = 0.0f;
    ck_inc = (accent ? 1760.0f : 1175.0f) / 44100.0f;
    ck_env = accent ? 0.30f : 0.20f;
}
static inline float click_next(void)
{
    float s;
    if (ck_env < 0.0005f)
        return 0.0f;
    s = tsin(ck_ph) * ck_env;
    ck_ph += ck_inc;
    if (ck_ph >= 1.0f)
        ck_ph -= 1.0f;
    ck_env *= 0.9985f;
    return s;
}

/* main loop -> render: note commands (a single producer, a single consumer) */
#define QN 64u
static volatile uint32_t q_buf[QN];
static volatile uint32_t q_w, q_r;
static void q_push(uint32_t on, int32_t note, uint32_t vel)
{
    uint32_t w = q_w;
    if (w - q_r >= QN)
        return;
    q_buf[w % QN] = on << 16 | vel << 8 | (uint32_t)note;
    q_w = w + 1u;
}

/* the clock: beats and samples in the beat, counted by the render; beat -beats .. -1 is the count-in */
static volatile uint8_t ck_run;
static volatile int32_t ck_beat;
static volatile uint32_t ck_smp, ck_len = 33075u;
static uint8_t ck_beats = 4;
static int32_t clock_now(void)               /* 1/960 beat; any context */
{
    int32_t b;
    uint32_t s;
    do {
        b = ck_beat;
        s = ck_smp;
    } while (b != ck_beat);
    return b * 960 + (int32_t)(s * 960u / ck_len);
}

/* render -> main loop: notes that came in over MIDI, with their time */
static volatile uint32_t mi_buf[32];
static volatile int32_t mi_t[32];
static volatile uint32_t mi_wr, mi_rd;
static void midi_in(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        int on = st == 0x90u && d2, off = st == 0x80u || (st == 0x90u && !d2);
        if (!on && !off)
            continue;
        if (on)
            voice_on((int32_t)d1, d2, SRC_MIDI);
        else
            voice_off((int32_t)d1, SRC_MIDI);
        if (mi_wr - mi_rd < 32u) {
            mi_buf[mi_wr % 32u] = (uint32_t)on << 16 | d1;
            mi_t[mi_wr % 32u] = clock_now();
            mi_wr = mi_wr + 1u;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, k;
    float gain = (float)master_q12 / 4096.0f * 7000000.0f;
    while (q_r != q_w) {
        uint32_t c = q_buf[q_r % QN];
        q_r = q_r + 1u;
        if (c >> 16)
            voice_on((int32_t)(c & 0xFFu), (c >> 8) & 0x7Fu, SRC_USER);
        else
            voice_off((int32_t)(c & 0xFFu), SRC_USER);
    }
    midi_in();
    if (ck_run) {
        uint32_t s = ck_smp + n;
        if (ck_run == 1u) {                  /* the first block: the count-in's first click */
            ck_run = 2;
            click(1);
        }
        if (s >= ck_len) {                   /* (the click up to a block early or late: 5.8 ms at most) */
            int32_t b = ck_beat + 1;
            ck_smp = 0;
            ck_beat = b;
            s -= ck_len;
            if (set.click || b < 0)
                click((b + 4 * ck_beats) % ck_beats == 0);
        }
        ck_smp = s;
    }
    for (i = 0; i < n; i++) {
        lr[2 * i] = 0;
    }
    for (k = 0; k < NV; k++) {
        voice_t *v = &vo[k];
        float ph, env, menv, inc, dec, mdec, amp;
        if (!v->on)
            continue;
        ph = v->ph;
        env = v->env;
        menv = v->menv;
        inc = v->inc;
        dec = v->held ? v->edec : 0.99965f;  /* held: the piano's long decay; released: ~65 ms */
        mdec = 0.99984f;                     /* the brightness fades in ~140 ms */
        amp = v->vel * 0.28f;
        for (i = 0; i < n; i++) {
            float m, p2, s;
            float target = v->held ? 1.0f : 0.0f;
            if (env < 0.995f * target && menv > 0.97f)
                env += 0.02f;                /* ~1 ms attack */
            env *= dec;
            menv *= mdec;
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            m = tsin(ph) * (0.15f + 1.1f * menv * v->vel);
            p2 = ph + m * 0.5f + 4.0f;
            p2 -= (float)(int)p2;
            s = tsin(p2) * env * amp;
            lr[2 * i] += (int32_t)(s * 65536.0f);
        }
        v->ph = ph;
        v->env = env;
        v->menv = menv;
        if (!v->held && env < 0.0005f)
            v->on = 0;
        else if (env < 0.00005f)
            v->on = 0;
    }
    for (i = 0; i < n; i++) {
        float s = (float)lr[2 * i] / 65536.0f + click_next();
        gain_now += (gain - gain_now) * 0.004f;
        {                                    /* a soft limit above 0.8: a big chord does not crack */
            float a = s < 0.0f ? -s : s;
            if (a > 0.8f) {
                a = 0.8f + (a - 0.8f) / (1.0f + (a - 0.8f) * 4.0f);
                s = s < 0.0f ? -a : a;
            }
        }
        s *= gain_now;
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = (int32_t)s;
    }
}

void app_panic(void)
{
    uint32_t i;
    ck_run = 0;
    ck_env = 0.0f;
    for (i = 0; i < NV; i++)
        vo[i].on = 0;
}

void app_init(void)
{
    uint32_t i;
    for (i = 0; i <= 1024u; i++)
        SINT[i] = fm_sinf((float)i / 1024.0f * 6.2831853f);
    set_load();
}

/* ===================================================================== UI === */
enum { UI_MAIN, UI_SET };
enum { SR_BPM, SR_BEATS, SR_KEY, SR_STAFF, SR_GRID, SR_CLICK, SR_PAPER, SR_LINK, SR_PENS, SR_SPEED, NSR };
#define LATENCY_MS 12                        /* the click is heard this much after the clock counts it */
#define SILENT_BARS 8                        /* this many bars of nothing end the piece */
static struct {
    uint8_t page, row, playing, redraw, dirty, hostmode, booted;
    uint32_t btn, keys;
    int32_t oct;                             /* the keys' octave */
    int32_t base[NKEYS];                     /* the note each held key plays */
    uint32_t msg_until, t_boot;
    char msg[2][24];
    int32_t view;                            /* the preview's left edge */
} ui;

void app_say(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; a[i] && i < 23u; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; b && b[i] && i < 23u; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1800u;
    ui.redraw = 1;
    if (ann_on())
        ann_say(a, b, ANN_NOW);
}

static const char *const KEYS_T[11] = {"Des / bes", "As / f", "Es / c", "Bes / g", "F / d", "C / a", "G / e", "D / b",
                                       "A / fis", "E / cis", "B / gis"};
static const char *const STAVES_T[3] = {"solsleutel", "fasleutel", "piano"};
static const char *const GRID_T[NGR] = {"achtsten", "achtsten + triolen", "zestienden", "zestienden + triolen"};

/* ------------------------------------------------------------------ piece --- */
static uint32_t plot_left(void) { return op_n - P.op; }

static void score_set(void)
{
    E.beats = set.beats;
    E.staves = set.staves;
    E.a3 = set.a3;
    E.sf = set.sf;
    E.bpm = set.bpm;
}
static int piece_room(void)                  /* a new piece's place: the last one's, once it is drawn */
{
    if (!plot_left() || P.st == PS_NONE) {   /* (no plotter: nothing waits for it) */
        op_n = 0;
        P.op = 0;
        P.is_op = 0;
        P.n = P.pos = 0;
        P.wait_page = 0;
        P.init = 1;
        return 1;
    }
    return op_n < OPN / 2u;
}
static void piece_start(void)
{
    if (!piece_room()) {
        app_say("EERST KLAAR", "plotten");
        return;
    }
    score_set();
    R.grid = set.grid;
    score_begin(1);
    rec_begin();
    ck_beats = set.beats;
    ck_len = 44100u * 60u / (uint32_t)set.bpm;
    ck_beat = -(int32_t)set.beats;
    ck_smp = 0;
    ck_run = 1;
    ui.playing = 1;
    ui.redraw = 1;
    if (ann_on())
        ann_say("opname", 0, ANN_NOW);
}
static int32_t rec_now(void) { return clock_now() - LATENCY_MS * set.bpm * 960 / 60000; }
static void piece_stop(void)
{
    if (!ui.playing)
        return;
    ck_run = 0;
    ui.playing = 0;
    rec_end(rec_now());
    app_say("KLAAR", E.full ? "geheugen vol" : 0);
}

/* the test sheet: everything the engraver can draw, to check the plotter and the pen */
static void test_note(int32_t beat960, int32_t len, int32_t note)
{
    rec_on(note, beat960);
    rec_off(note, beat960 + len);
}
static void piece_test(void)
{
    static const int8_t UP8[8] = {60, 62, 64, 65, 67, 69, 71, 72};
    int32_t i, t = 0;
    if (!piece_room()) {
        app_say("EERST KLAAR", "plotten");
        return;
    }
    score_set();
    E.beats = 4;
    E.staves = ST_SOL;
    E.sf = 0;
    R.grid = GR_16T;
    score_begin(1);
    rec_begin();
    for (i = 0; i < 8; i++, t += 480)        /* a scale in eighths */
        test_note(t, 450, UP8[i]);
    test_note(t, 1900, 72), t += 1920;       /* half, quarter, a rest */
    test_note(t, 900, 66), t += 1920;
    for (i = 0; i < 4; i++, t += 240)        /* sixteenths, a triplet, a dotted quarter and an eighth */
        test_note(t, 200, 76 - i);
    for (i = 0; i < 3; i++, t += 320)
        test_note(t, 280, 67 + 2 * i);
    test_note(t, 1430, 70), t += 1440;
    test_note(t, 460, 69), t += 480;
    test_note(t, 3800, 60);                  /* a whole chord */
    test_note(t, 3800, 64);
    test_note(t, 3800, 67), t += 3840;
    rec_end(t);
    app_say("TESTBLAD", 0);
}

/* ------------------------------------------------------------------ input --- */
static int pressed(uint32_t btn, uint32_t b) { return (btn >> b & 1u) && !(ui.btn >> b & 1u); }

static void note_event(int32_t note, int on, int32_t t)
{
    if (!ui.playing)
        return;
    t -= LATENCY_MS * set.bpm * 960 / 60000;
    if (on)
        rec_on(note, t);
    else
        rec_off(note, t);
}

static void set_turn(uint32_t row, int32_t e)
{
    int32_t d = e > 0 ? 1 : -1;
    if (ui.playing && row != SR_CLICK && row != SR_SPEED && row != SR_PENS)
        return;                              /* (the piece is under way) */
    switch (row) {
    case SR_BPM: set.bpm = (int16_t)clamp(set.bpm + e, 40, 200); break;
    case SR_BEATS: set.beats = (uint8_t)clamp(set.beats + d, 2, 4); break;
    case SR_KEY: set.sf = (int8_t)clamp(set.sf + d, -5, 5); break;
    case SR_STAFF: set.staves = (uint8_t)clamp(set.staves + d, 0, 2); break;
    case SR_GRID: set.grid = (uint8_t)clamp(set.grid + d, 0, NGR - 1); break;
    case SR_CLICK: set.click ^= 1u; break;
    case SR_PAPER: set.a3 ^= 1u; break;
    case SR_LINK: set.link ^= 1u; break;
    case SR_PENS: set.pens ^= 1u; break;
    case SR_SPEED: set.speed = (uint8_t)clamp(set.speed + d, 0, 2); break;
    }
    ui.dirty = 1;
    ui.redraw = 1;
}
static void set_keep(void)
{
    if (ui.dirty && !ui.playing) {
        ui.dirty = 0;
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set))
            app_say("NIET BEWAARD", 0);
    }
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t sel = plat_enc(EN_SELECT), alg = plat_enc(EN_ALGO), pre = plat_enc(EN_PRESET), k1 = plat_enc(EN_K1),
            k2 = plat_enc(EN_K2), k3 = plat_enc(EN_K3), k4 = plat_enc(EN_K4);
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            int32_t note = ui.base[k] = 53 + (int32_t)k + 12 * ui.oct;
            uint32_t vel = touch_vel(k);
            q_push(1, note, vel);
            note_event(note, 1, clock_now());
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | vel << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            q_push(0, ui.base[k], 0);
            note_event(ui.base[k], 0, clock_now());
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)ui.base[k] << 16, TO_USB);
        }
    }
    if (keys != ui.keys)
        ui.redraw = 1;
    ui.keys = keys;
    while (mi_rd != mi_wr) {                 /* a MIDI keyboard plays too */
        uint32_t m = mi_buf[mi_rd % 32u];
        int32_t t = mi_t[mi_rd % 32u];
        mi_rd = mi_rd + 1u;
        note_event((int32_t)(m & 0x7Fu), (int)(m >> 16 & 1u), t);
    }
    if (pressed(btn, B_OCTUP) && ui.oct < 3)
        ui.oct++, ui.redraw = 1;
    if (pressed(btn, B_OCTDN) && ui.oct > -3)
        ui.oct--, ui.redraw = 1;
    if (pressed(btn, B_PLAY)) {
        ui.page = UI_MAIN;
        if (ui.playing)
            piece_stop();
        else
            piece_start();
    }
    if (pressed(btn, B_SAVE) && P.wait_page) {
        pl_page();
        app_say("NIEUW BLAD", 0);
    }
    if (ui.page == UI_SET) {
        if (sel) {
            ui.row = (uint8_t)clamp(ui.row + sel, 0, NSR - 1);
            ui.redraw = 1;
        }
        if (alg + pre + k1)
            set_turn(ui.row, alg + pre + k1);
        if (pressed(btn, B_HOME) || pressed(btn, B_GLO)) {
            ui.page = UI_MAIN;
            ui.redraw = 1;
            set_keep();
        }
    } else {
        if (sel + alg + k1)
            set_turn(SR_BPM, sel + alg + k1);
        if (pre + k2)
            set_turn(SR_BEATS, pre + k2);
        if (k3)
            set_turn(SR_KEY, k3);
        if (k4)
            set_turn(SR_STAFF, k4);
        if (pressed(btn, B_GLO)) {
            ui.page = UI_SET;
            ui.redraw = 1;
        }
        if (!ui.playing && pressed(btn, B_FX))
            piece_test();
        if (!ui.playing && pressed(btn, B_REC) && op_n) {   /* the last piece once more */
            if (plot_left() && P.st != PS_NONE)
                app_say("EERST KLAAR", "plotten");
            else {
                P.op = E.op_piece;
                app_say("NOG EENS", 0);
            }
        }
        if (!ui.playing && pressed(btn, B_HOME) && plot_left()) {
            pl_cancel();
            app_say("PLOTTEN GESTOPT", 0);
        }
    }
    ui.btn = btn;
}
void app_input_only(void) { input(); }

/* ------------------------------------------------------------------- draw --- */
static void cell(int32_t x, int32_t y, int32_t w, int32_t h, const char *s, uint16_t box, uint16_t txt)
{
    cv_rect(x, y, w, h, box);
    cv_text(x + (w - text_w(&FONT_XS, s)) / 2, y + (h - FONT_XS.h) / 2, &FONT_XS, s, txt);
}

/* the keys at the foot: held white, lit (reveal, theory) amber, the scale dim */
static void draw_keys(int32_t y0, uint32_t lit, uint32_t dim)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    static const uint8_t AT[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};
    uint32_t i;
    for (i = 0; i < 16u; i++) {
        uint32_t k = WK[i];
        uint16_t c = ui.keys >> k & 1u ? C_WHITE : lit >> k & 1u ? C_HI : dim >> k & 1u ? C_GRAY : C_DIM;
        cv_rect(4 + (int32_t)i * 14, y0 + 14, 13, 16, c);
    }
    for (i = 0; i < 11u; i++) {
        uint32_t k = BK[i];
        uint16_t c = ui.keys >> k & 1u ? C_WHITE : lit >> k & 1u ? C_HI : dim >> k & 1u ? C_GRAY : C_LINE;
        cv_rect(4 + (int32_t)AT[i] * 14 + 8, y0, 11, 13, c);
    }
}

static void draw_header(const char *left, const char *right)
{
    cv_begin(240, 32, C_BLACK);
    if (plat_ms() < ui.msg_until) {
        int32_t x = cv_text(8, 8, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 8, &FONT_B, ui.msg[1], C_HI);
    } else {
        cv_text(8, 8, &FONT_B, left, C_WHITE);
        if (right)
            cv_text(232 - text_w(&FONT_S, right), 8, &FONT_S, right, C_HI);
    }
    cv_line(0, 31, 239, 31, C_LINE);
    cv_blit(0, 0);
}

/* the score so far, as the plotter will draw it: a window on the system being written */
#define PV_SCALE 14                          /* plotter units a pixel */
#define PV_H 116
static int32_t pv_x, pv_y, pv_top;
static int32_t pv_px(int32_t v) { return v >= 0 ? v / PV_SCALE : -((PV_SCALE - 1 - v) / PV_SCALE); }
static void pv_mv(int32_t x, int32_t y) { pv_x = pv_px(x - ui.view), pv_y = pv_px(pv_top - y); }
static void pv_ln(int32_t x, int32_t y)
{
    int32_t x0 = pv_x, y0 = pv_y;
    pv_mv(x, y);
    if (y0 == pv_y && x0 != pv_x) {          /* (a staff line: cut to the window) */
        int32_t a = clamp(x0 < pv_x ? x0 : pv_x, 0, 239), b = clamp(x0 < pv_x ? pv_x : x0, 0, 239);
        if (y0 >= 0 && y0 < PV_H)
            cv_rect(a, y0, b - a + 1, 1, C_BLACK);
        return;
    }
    if ((x0 < 0 && pv_x < 0) || (x0 > 239 && pv_x > 239))
        return;
    if (y0 < 0 || pv_y < 0 || y0 >= PV_H || pv_y >= PV_H)
        return;
    cv_line(x0, y0, pv_x, pv_y, C_BLACK);
}
static void draw_score(void)
{
    static const sink_t PV = {pv_mv, pv_ln};
    uint32_t i;
    int32_t h = E.staves == ST_PIANO ? 15 * SP : 4 * SP;
    cv_rect(0, 0, 240, PV_H, RGB(244, 240, 226));
    if (!op_n) {
        const char *s = "PLAY: speel op de metronoom";
        cv_text((240 - text_w(&FONT_S, s)) / 2, 48, &FONT_S, s, RGB(90, 86, 76));
        return;
    }
    pv_top = E.ytop[0] + (PV_H * PV_SCALE - h) / 2;
    for (i = E.op_sys; i < op_n; i++)
        op_draw(&ops[i], &PV);
}

static void bars_left(char *t)               /* "nog 5 maten" */
{
    uint32_t i, n = 0;
    char s[12];
    for (i = 0; i < E.bar && i < BARS_MAX; i++)
        n += E.barop[i] > P.op;
    if (!n && plot_left())
        n = 1;
    int_text((int32_t)n, s);
    text_cat(t, s);
    text_cat(t, n == 1u ? " maat" : " maten");
}

static void draw_main(void)
{
    char t[40], s[12];
    uint16_t c = C_AMB;
    t[0] = 0;
    int_text(set.bpm, s);
    text_cat(t, s);
    text_cat(t, "  ");
    int_text(set.beats, s);
    text_cat(t, s);
    text_cat(t, "/4  ");
    text_cat(t, KEYS_T[set.sf + 5]);
    draw_header(ui.playing ? "OPNAME" : "PARTITUUR", t);
    cv_begin(240, 144, C_BLACK);
    draw_score();
    /* the beat */
    if (ui.playing) {
        int32_t b = ck_beat, i;
        for (i = 0; i < ck_beats; i++)
            cv_rect(6 + i * 12, 122, 9, 9, (b + 4 * ck_beats) % ck_beats == i ? (b < 0 ? C_AMB : C_HI) : C_DIM);
        t[0] = 0;
        if (b < 0)
            text_cat(t, "tel af");
        else {
            text_cat(t, "maat ");
            int_text(b / ck_beats + 1, s);
            text_cat(t, s);
        }
        cv_text(12 + ck_beats * 12, 120, &FONT_XS, t, C_WHITE);
    } else
        cv_text(6, 120, &FONT_XS, op_n ? "REC nog eens" : "FX testblad", C_GRAY);
    /* the plotter */
    t[0] = 0;
    if (P.st == PS_NONE) {
#ifndef PLAT_HOST
        text_cat(t, set.link == LK_USB ? "geen computer" : us.foreign ? "onbekende adapter" : "geen adapter");
#else
        text_cat(t, set.link == LK_USB ? "geen computer" : "geen adapter");
#endif
        c = C_GRAY;
    } else if (P.wait_page) {
        text_cat(t, "nieuw blad: SAVE");
        c = C_HI;
    } else if (P.st == PS_ASK)
        text_cat(t, "plotter zoeken");
    else if (P.st == PS_MUTE) {
        text_cat(t, "plotter zwijgt");
        c = C_HI;
    } else if (plot_left()) {
        text_cat(t, "plot: ");
        bars_left(t);
    } else {
        text_cat(t, "plotter klaar");
        c = C_WHITE;
    }
    cv_text(234 - text_w(&FONT_XS, t), 120, &FONT_XS, t, c);
    cv_blit(0, 34);
    cv_begin(240, 58, C_BLACK);
    draw_keys(0, 0, 0);
    cv_text(6, 38, &FONT_XS, ui.playing ? "PLAY stop" : plot_left() ? "PLAY start  HOME stop plot" : "PLAY start  GLO opties",
            C_GRAY);
    t[0] = 0;
    text_cat(t, "OCT ");
    int_text(ui.oct, s);
    text_cat(t, s);
    cv_text(234 - text_w(&FONT_XS, t), 38, &FONT_XS, t, C_GRAY);
    cv_blit(0, 182);
}

static void draw_set(void)
{
    static const char *const ROW[NSR] = {"Tempo", "Maat", "Toonsoort", "Balk", "Fijnste noot", "Metronoom", "Papier",
                                         "Plotter via", "Pennen", "Snelheid"};
    uint32_t i;
    draw_header("OPTIES", 0);
    cv_begin(240, 144, C_BLACK);
    for (i = 0; i < NSR; i++) {
        int32_t y = (int32_t)i * 14 + 2;
        char n[12] = "";
        const char *v = n;
        switch (i) {
        case SR_BPM: int_text(set.bpm, n); break;
        case SR_BEATS: int_text(set.beats, n), text_cat(n, "/4"); break;
        case SR_KEY: v = KEYS_T[set.sf + 5]; break;
        case SR_STAFF: v = STAVES_T[set.staves]; break;
        case SR_GRID: v = GRID_T[set.grid]; break;
        case SR_CLICK: v = set.click ? "aan" : "enkel aftellen"; break;
        case SR_PAPER: v = set.a3 ? "A3" : "A4"; break;
        case SR_LINK: v = set.link == LK_USB ? "computer" : "USB-adapter"; break;
        case SR_PENS: v = set.pens ? "1 balken, 2 noten" : "1 voor alles"; break;
        case SR_SPEED: v = set.speed == 0u ? "snel" : set.speed == 1u ? "half" : "traag"; break;
        }
        if (i == ui.row)
            cv_rect(2, y - 1, 236, 14, C_LINE);
        cv_text(8, y - 1, &FONT_XS, ROW[i], i == ui.row ? C_WHITE : C_GRAY);
        cv_text(110, y - 1, &FONT_XS, v, C_HI);
    }
    cv_blit(0, 34);
    cv_begin(240, 58, C_BLACK);
    draw_keys(0, 0, 0);
    cv_text(6, 38, &FONT_XS, "SELECT rij  ALGO waarde  HOME bewaar", C_GRAY);
    cv_blit(0, 182);
}

static void lights(void)
{
    uint32_t on = 0, dim = 1u << B_GLO | 1u << B_OCTDN | 1u << B_OCTUP;
    if (ui.playing)
        on |= (ck_smp < ck_len / 4u ? 1u << B_PLAY : 0u);
    else
        dim |= 1u << B_PLAY | 1u << B_FX | (op_n ? 1u << B_REC : 0u);
    if (P.wait_page && (plat_ms() >> 8 & 1u))
        on |= 1u << B_SAVE;
    if (ui.page == UI_SET || (!ui.playing && plot_left()))
        dim |= 1u << B_HOME;
    plat_lights(on | (ui.btn & ((1u << NB) - 1u)), ui.keys, dim, 0, 1);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    score_set();
    ui.t_boot = plat_ms();
    ui.redraw = 1;
}

/* the port: the computer's device at every start (so an update always works); with the adapter chosen, a host once no
 * computer has shown up for 4 s */
static void port_task(uint32_t now)
{
    int want = ui.hostmode;
    if (set.link == LK_USB || ui.page == UI_SET)
        want = set.link == LK_USB ? 0 : want;
    else if (!want && now - ui.t_boot > 4000u && !plat_usb_alive())
        want = 1;
    if (want != ui.hostmode) {
        ui.hostmode = (uint8_t)want;
        plat_usb_host(want);
    }
    (void)plat_usb_host_msg();
    (void)plat_usb_lost();
#ifndef PLAT_HOST
    if (ui.hostmode)
        us_poll(now);
#endif
}

void app_frame(void)
{
    static uint32_t last_op, last_st, last_left, msg_on;
    static int32_t last_beat;
    uint32_t now = plat_ms(), st;
    input();
    if (ui.playing) {
        rec_run(rec_now());
        if (E.full || R.empties >= SILENT_BARS)
            piece_stop();
    }
    port_task(now);
    pl_task(now);
    {   /* the preview follows the bar being written */
        int32_t to = E.in_bar ? beat_x(R.beat % E.beats, 0) - 1900 : E.xbar - 1700;
        if (op_n) {
            to = clamp(to, 300, E.W - 420 + 200 - 240 * PV_SCALE);
            if (to != ui.view) {
                int32_t d = to - ui.view;
                ui.view = d > 6 * PV_SCALE || d < -6 * PV_SCALE ? ui.view + d / 4 : to;
                ui.redraw |= ui.page == UI_MAIN;
            }
        }
    }
    st = (uint32_t)P.st | (uint32_t)P.wait_page << 4;
    if (op_n != last_op || st != last_st || ck_beat != last_beat || (P.op != last_left && !(now & 0x1F0u))) {
        last_op = op_n;
        last_st = st;
        last_beat = ck_beat;
        last_left = P.op;
        ui.redraw = 1;
    }
    if (msg_on && now >= ui.msg_until) {
        msg_on = 0;
        ui.redraw = 1;
    }
    if (now < ui.msg_until)
        msg_on = 1;
    lights();
    if (ann_on())
        ann_tick(now);
    if (ui.redraw) {
        ui.redraw = 0;
        if (ui.page == UI_SET)
            draw_set();
        else
            draw_main();
    }
}

/* ============================================================ host checks === */
#ifdef PLAT_HOST
static uint32_t ops_count(uint32_t k, int32_t a)
{
    uint32_t i, n = 0;
    for (i = E.op_piece; i < op_n; i++)
        n += ops[i].k == k && (a < 0 || ops[i].a == a);
    return n;
}
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "plotter1"))           /* the simulated plotter connected (1) */
        VP.on = 1, *got = 1;
    else if (!strcmp(what, "plotter0"))
        VP.on = 0, *got = 1;
    else if (!strcmp(what, "playing"))
        *got = ui.playing;
    else if (!strcmp(what, "bars"))
        *got = (int)E.bar;
    else if (!strcmp(what, "page"))
        *got = (int)E.page;
    else if (!strcmp(what, "heads"))
        *got = (int)ops_count(OP_HEAD, -1);
    else if (!strcmp(what, "half"))
        *got = (int)ops_count(OP_HEAD, HD_HALF);
    else if (!strcmp(what, "whole"))
        *got = (int)ops_count(OP_HEAD, HD_WHOLE);
    else if (!strcmp(what, "ties"))
        *got = (int)ops_count(OP_TIE, -1);
    else if (!strcmp(what, "sharps"))
        *got = (int)ops_count(OP_GLYPH, GL_SHARP);
    else if (!strcmp(what, "flats"))
        *got = (int)ops_count(OP_GLYPH, GL_FLAT);
    else if (!strcmp(what, "naturals"))
        *got = (int)ops_count(OP_GLYPH, GL_NATURAL);
    else if (!strcmp(what, "rests"))
        *got = (int)(ops_count(OP_GLYPH, GL_REST4) + ops_count(OP_GLYPH, GL_REST8) + ops_count(OP_GLYPH, GL_REST16) +
                     ops_count(OP_GLYPH, GL_BLOCK));
    else if (!strcmp(what, "dots"))
        *got = (int)ops_count(OP_GLYPH, GL_DOT);
    else if (!strcmp(what, "plot_left"))
        *got = (int)plot_left();
    else if (!strcmp(what, "plot_state"))
        *got = P.st;
    else if (!strcmp(what, "wait_page"))
        *got = P.wait_page;
    else if (!strcmp(what, "plot_fill"))     /* the most the plotter's buffer held */
        *got = (int)VP.max;
    else if (!strcmp(what, "sent"))
        *got = (int)P.sent;
    else if (!strcmp(what, "ops"))
        *got = (int)op_n;
    else if (!strcmp(what, "staves"))
        *got = set.staves;
    else if (!strcmp(what, "bpm"))
        *got = set.bpm;
    else
        return 0;
    return 1;
}
#endif
