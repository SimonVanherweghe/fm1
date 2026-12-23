/* SPDX-License-Identifier: MPL-2.0 */
/* Copycat: a phone plays music through the FM-1 (USB audio); REC, and the FM-1 looks for the lead in the last four
 * seconds and makes a sound like it, to play on the keys. The ear that finds and copies is copy.h, the synthesizer
 * voice.h; here are the voices, comparing by ear (the original and the copy, one after the other), the sounds kept, the
 * demo and the screens.
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c and announce.c are in
 * scope. */
#include "fastmath.h"
#define CC_POOL PLAT_POOL
#include "copy.h"

#define FS 44100u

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

static void note_text(float hz, char *t) /* A4 */
{
    static const char *const N[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
    const int32_t n = (int32_t)(69.5f + 12.0f * fm_log2f(hz / 440.0f));
    char o[4];
    t[0] = 0;
    text_cat(t, N[n % 12]);
    int_text(n / 12 - 1, o);
    text_cat(t, o);
}

/* =============================================================== settings === */
#define SET_MAGIC 0x31544343u            /* "CCT1" */
enum { PLAY_POLY, PLAY_MONO, PLAY_GLIDE, NPLAY };
typedef struct {
    uint32_t magic;
    uint8_t song, keys;                  /* the levels of the music and of the FM-1's own sound, 0..10 */
    uint8_t play;                        /* PLAY_* */
    int8_t octave;                       /* -2 .. +2 */
    uint8_t slot;                        /* the sound played last, 0 none */
    uint8_t rsv[3];
} settings_t;
static settings_t set;
static const char *const PLAY_NAME[NPLAY] = {"POLY", "MONO", "GLIDE"};

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC && set.song <= 10u
        && set.keys <= 10u && set.play < NPLAY && set.octave >= -2 && set.octave <= 2 && set.slot <= 12u)
        return;
    set = (settings_t){SET_MAGIC, 8, 7, PLAY_POLY, 0, 0, {0, 0, 0}};
}

/* ================================================================= sounds === */
#define SLOTS 12u
#define PER_BANK 6u
#define BANK_MAGIC 0x31424343u           /* "CCB1" */
static struct {
    uint32_t magic;
    sound_t s[PER_BANK];
} keep[2];
_Static_assert(sizeof keep[0] <= PLAT_STORE_MAX, "a bank of sounds is one store object");
static sound_t cur;                      /* the sound on the keys */
static PLAT_POOL bank_t bank[2];         /* its waves, and room to make the next ones in */
static volatile uint8_t live;            /* the bank played */
static uint8_t make_at;                  /* waves being made: the next one + 1, 0 none */
static uint8_t dirty;                    /* cur is not in a slot as it is */
static uint8_t from_clip;                /* cur is the copy of the clip in the ring */

static sound_t *slot(uint32_t n) { return &keep[n / PER_BANK].s[n % PER_BANK]; }   /* 0 .. SLOTS - 1 */

static int sound_ok(const sound_t *s)    /* what came out of the flash can be played */
{
    uint32_t k;
    if (s->used != 1u || !s->nk || s->nk > NK || !(s->f0 > 20.0f && s->f0 < 8000.0f) || s->name[sizeof s->name - 1u])
        return 0;
    for (k = 1; k < s->nk; k++)
        if (s->at[k] <= s->at[k - 1u])
            return 0;
    return 1;
}

static void sounds_load(void)
{
    uint32_t b, i;
    for (b = 0; b < 2u; b++) {
        const int ok = plat_store_load(OBJ_BANK0 + b, &keep[b], sizeof keep[b]) == (int)sizeof keep[b] && keep[b].magic == BANK_MAGIC;
        keep[b].magic = BANK_MAGIC;
        for (i = 0; i < PER_BANK; i++)
            if (!ok || !sound_ok(&keep[b].s[i]))
                keep[b].s[i].used = 0;
    }
}

static void first_sound(void)            /* what there is before anything was copied: a plain saw, a little soft */
{
    uint32_t k, h;
    static const char N[] = "SAW LEAD";
    cur = (sound_t){.used = 1, .nk = 3, .f0 = 440.0f, .at = {0, 60, 400}, .thick = 8, .vib_hz10 = 55, .rel = 180};
    for (k = 0; k < 3u; k++)
        for (h = 0; h < NH; h++)
            cur.amp[k][h] = amp_code(fm_powf((float)(h + 1u), k == 0u ? -1.0f : k == 1u ? -1.15f : -1.4f));
    for (h = 0; h < sizeof N; h++)
        cur.name[h] = N[h];
}

/* the sound changed: all of it (its waves are made again in the other bank, a few a frame), or not its waves */
static void sound_new(void) { make_at = 1; }
static void sound_tweak(void)
{
    if (!make_at)
        bank_end(&bank[live], &cur);
}
static int busy(void) { return cc.state > CC_LISTEN && cc.state < CC_DONE; }

static void sound_make(uint32_t n)       /* n waves of it; not while the ear uses the other bank */
{
    if (!make_at || busy())
        return;
    for (; n && make_at <= cur.nk; n--)
        bank_wave(&bank[live ^ 1u], &cur, make_at++ - 1u);
    if (make_at > cur.nk) {
        bank_end(&bank[live ^ 1u], &cur);
        live ^= 1u;
        make_at = 0;
    }
}

/* ================================================================= voices === */
#define NV 8u
enum { SRC_KEYS, SRC_MIDI };
static voice_t vo[NV];
static uint32_t vo_age;
static volatile float v_press;           /* the keys' pressure: more vibrato, octaves */
static float v_wheel, v_pb;              /* the MIDI keyboard's wheel, and its pitch bend (octaves) */

/* main loop -> render: one producer, one consumer. kind << 24 | src << 16 | velocity << 8 | note */
enum { Q_OFF, Q_ON, Q_SLIDE, Q_ALL_OFF };
#define QUEUE 64u
static volatile uint32_t q_cmd[QUEUE], q_w, q_r;
static void play(uint32_t kind, uint32_t src, int32_t note, uint32_t vel)
{
    const uint32_t w = q_w;
    if (w - q_r >= QUEUE || note < 0 || note > 127)
        return;
    q_cmd[w % QUEUE] = kind << 24 | src << 16 | vel << 8 | (uint32_t)note;
    q_w = w + 1u;
}

static float note_oct(uint32_t note) { return 8.78135971f + ((float)note - 69.0f) / 12.0f + bank[live].tune; }

static void command(uint32_t c)
{
    const uint32_t kind = c >> 24, src = c >> 16 & 255u, vel = c >> 8 & 127u, note = c & 127u;
    uint32_t i, best = 0, least = 0xFFFFFFFFu;
    voice_t *v;
    if (kind == Q_OFF || kind == Q_ALL_OFF) {
        for (i = 0; i < NV; i++)
            if (vo[i].src == src && (kind == Q_ALL_OFF || vo[i].note == note))
                vo[i].held = 0;
        return;
    }
    if (kind == Q_SLIDE)                 /* the voice that is held goes on at another note */
        for (i = 0; i < NV; i++)
            if (vo[i].on && vo[i].held && vo[i].src == src) {
                vo[i].note = (uint8_t)note;
                vo[i].oct_to = note_oct(note);
                return;
            }
    for (i = 0; i < NV; i++) {           /* a free voice, else one let go, else the oldest */
        const uint32_t w = !vo[i].on ? 0u : !vo[i].held ? 1u + vo[i].age / 2u : 0x80000000u + vo[i].age / 2u;
        if (w < least)
            least = w, best = i;
    }
    v = &vo[best];
    voice_start(v, &bank[live], note_oct(note), 0.13f * (0.3f + 0.7f * (float)vel / 127.0f));
    v->note = (uint8_t)note;
    v->src = (uint8_t)src;
    v->age = ++vo_age;
}

/* =================================================================== demo === */
/* a lead of the FM-1's own, for when no phone is there: two detuned saws through a filter that closes on every note. It
 * goes in where the phone's music would, so it can be copied */
static const struct { uint8_t note, len; } DEMO[] = {{69, 2}, {72, 2}, {76, 5}, {74, 2}, {72, 1}, {67, 6}, {0, 2}, {64, 2}, {67, 2}, {69, 6}, {0, 2}};
#define DEMO_N (sizeof DEMO / sizeof DEMO[0])
static volatile uint8_t demo_on;
static uint8_t demo_runs, demo_i;
static uint32_t demo_t;
static float demo_p[2], demo_f, demo_e, demo_z[2];

static float demo_saw(uint32_t i, float inc)     /* polyBLEP */
{
    float p = demo_p[i] + inc, o;
    if (p >= 1.0f)
        p -= 1.0f;
    demo_p[i] = p;
    o = 2.0f * p - 1.0f;
    if (p < inc) {
        p /= inc;
        o -= p + p - p * p - 1.0f;
    } else if (p > 1.0f - inc) {
        p = (p - 1.0f) / inc;
        o -= p * p + p + p + 1.0f;
    }
    return o;
}

static void demo_block(int32_t *in, uint32_t n)
{
    uint32_t i;
    if (demo_on != demo_runs) {
        demo_runs = demo_on;
        demo_i = 0;
        demo_t = 0;
        demo_f = 0.0f;
    }
    if (!demo_runs)
        return;
    for (i = 0; i < n; i++) {
        const uint32_t len = DEMO[demo_i].len * (FS / 8u);
        const float inc = demo_f, gate = DEMO[demo_i].note && demo_t < len - 1500u ? 1.0f : 0.0f;
        float x, c;
        int32_t o;
        if (demo_t == 0u && DEMO[demo_i].note)
            demo_f = 440.0f * fm_exp2f(((float)DEMO[demo_i].note - 69.0f) / 12.0f) / (float)FS;
        demo_e += (gate - demo_e) * (gate > 0.0f ? 0.006f : 0.0025f);
        c = 0.07f + 0.5f * fm_expf(-(float)demo_t * (1.0f / 6000.0f));
        x = demo_saw(0, inc) + 0.8f * demo_saw(1, inc * 1.0065f);
        demo_z[0] += (x - demo_z[0]) * c;
        demo_z[1] += (demo_z[0] - demo_z[1]) * c;
        o = (int32_t)(demo_z[1] * demo_e * 1600000.0f);
        in[2u * i] += o;
        in[2u * i + 1u] += o;
        if (++demo_t >= len) {
            demo_t = 0;
            demo_i = (uint8_t)((demo_i + 1u) % DEMO_N);
        }
    }
}

/* ================================================================= render === */
static volatile uint32_t clk;            /* frames since the start */
static volatile uint32_t usb_heard;      /* clk when the phone last made a sound */
static volatile uint8_t usb_any;
static volatile uint32_t midi_buf[32], midi_w, midi_r;   /* render -> main loop: notes that came in over MIDI */
static volatile uint8_t hush;            /* app_panic: nothing at all is heard */

/* the original and the copy, one after the other. The main loop fills it in and sets on; the render counts at */
static struct {
    volatile uint8_t on;
    volatile uint32_t at;                /* frames; the original, a gap, the copy, a gap */
    uint32_t len, all;
    float gain;
    int32_t from;                        /* in the clip */
    uint8_t started;
} ab;
#define AB_GAP (FS / 4u)

static void midi_in(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        const uint32_t st = pkt >> 8 & 0xF0u, d1 = pkt >> 16 & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
        if ((st == 0x90u || st == 0x80u) && midi_w - midi_r < 32u) {
            midi_buf[midi_w % 32u] = d1 | (st == 0x90u ? d2 : 0u) << 8;
            midi_w = midi_w + 1u;
        } else if (st == 0xE0u) {
            v_pb = ((float)(d1 | d2 << 7) - 8192.0f) / 8192.0f / 6.0f;
        } else if (st == 0xB0u && d1 == 1u) {
            v_wheel = (float)d2 * (0.5f / 12.0f / 127.0f);
        }
    }
}

static void ab_block(float *l, float *r, uint32_t n)
{
    static voice_t v;
    uint32_t i;
    if (!ab.started) {
        ab.started = 1;
        ab.at = 0;
        v.on = 0;
    }
    if (ab.at < ab.len) {                /* the clip, 22 kHz: the frames between by its neighbours (Hermite) */
        for (i = 0; i < n && ab.at + i < ab.len; i++) {
            const uint32_t t = ab.at + i;
            const int32_t p = ab.from + (int32_t)(t / 2u);
            const float b = (float)cc_at(p), c = (float)cc_at(p + 1);
            float o = t & 1u ? 0.5625f * (b + c) - 0.0625f * ((float)cc_at(p - 1) + (float)cc_at(p + 2)) : b;
            const uint32_t e = t < ab.len - t ? t : ab.len - t;
            o *= ab.gain * (e < 256u ? (float)e / 256.0f : 1.0f);
            l[i] += o;
            r[i] += o;
        }
    } else if (ab.at >= ab.len + AB_GAP) {
        if (ab.at - ab.len - AB_GAP < n)
            voice_start(&v, &bank[live], fm_log2f(cur.f0), 0.12f);
        if (ab.at >= 2u * ab.len + AB_GAP)
            v.held = 0;
        if (v.on)
            voice_run(&v, &bank[live], l, r, n, 1.0f);
    }
    ab.at = ab.at + n;
    if (ab.at > ab.all)
        ab.on = 0;
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static int32_t in[2u * APP_BLOCK];
    static float l[APP_BLOCK], r[APP_BLOCK], gain, song, own;
    const int32_t *usb = plat_usb_audio_in();
    const float gain_to = hush ? 0.0f : (float)master_q12 / 4096.0f * 8388607.0f,
                song_to = ab.on ? 0.0f : (float)(set.song * set.song) / 100.0f / 8388608.0f,
                own_to = (float)(set.keys * set.keys) / 49.0f;
    const float glide = set.play == PLAY_GLIDE ? 0.016f : 1.0f;
    uint32_t i, peak = 0;
    if (n != APP_BLOCK)                  /* (the platform's block is ours: app.h) */
        return;
    midi_in();
    while (q_r != q_w) {
        const uint32_t c = q_cmd[q_r % QUEUE];
        q_r = q_r + 1u;
        command(c);
    }
    for (i = 0; i < 2u * n; i++) {
        in[i] = usb ? usb[i] : 0;
        peak |= (uint32_t)(in[i] < 0 ? ~in[i] : in[i]);
    }
    if (peak > 8191u) {                  /* (-60 dB) */
        usb_heard = clk;
        usb_any = 1;
    }
    demo_block(in, n);
    cc_push(in, n);
    for (i = 0; i < n; i++)
        l[i] = r[i] = 0.0f;
    for (i = 0; i < NV; i++)
        if (vo[i].on) {
            const float press = vo[i].src == SRC_KEYS ? v_press : v_wheel;
            vo[i].bend += (press - vo[i].bend) * 0.1f;
            if (vo[i].src == SRC_MIDI)
                vo[i].oct_to = note_oct(vo[i].note) + v_pb;
            voice_run(&vo[i], &bank[live], l, r, n, glide);
        }
    if (ab.on)
        ab_block(l, r, n);
    for (i = 0; i < n; i++) {
        float a, b;
        gain += (gain_to - gain) * 0.004f;
        song += (song_to - song) * 0.004f;
        own += (own_to - own) * 0.004f;
        a = fm_tanhf(l[i] * own) + (float)in[2u * i] * song;
        b = fm_tanhf(r[i] * own) + (float)in[2u * i + 1u] * song;
        lr[2u * i] = (int32_t)(fm_clampf(a, -1.0f, 1.0f) * gain);
        lr[2u * i + 1u] = (int32_t)(fm_clampf(b, -1.0f, 1.0f) * gain);
    }
    clk = clk + n;
}

void app_panic(void)
{
    uint32_t i;
    demo_on = demo_runs = 0;
    ab.on = 0;
    hush = 1;                            /* (the music too: an update or a restart follows; else app_frame ends it) */
    for (i = 0; i < NV; i++)
        vo[i].on = 0;
}

/* ===================================================================== UI === */
enum { PG_HOME, PG_SOUND, PG_MOVE, PG_SETUP, PG_SAVE, PG_HELP };
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint32_t midi[4];                    /* the MIDI notes held */
    uint8_t key_note[NKEYS];             /* what each held key plays, 0 nothing */
    uint8_t stack[NKEYS], nstack;        /* the held keys, the last one last (MONO, GLIDE) */
    uint8_t page, help, quiet, all;      /* quiet: no music; all: every strip is drawn again */
    uint8_t choice;                      /* the slot on the SAVE page */
    uint8_t shown_slot;                  /* where cur came from, 0 no slot */
    uint8_t was_done;
    uint8_t moment;                      /* the bars show this moment of the sound */
    uint32_t t_draw;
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
    ui.msg_until = plat_ms() + 1400u;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        text_cat(t, " ");
        text_cat(t, ui.msg[1]);
        ann_say(t, 0, ANN_NOW);
    }
}

/* a screen reader that starts listening (or asks) hears the sound's name and how alike it is */
static void speak(void)
{
    char t[96], w[16];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        if (busy()) {
            text_cat(t, "COPYING");
        } else {
            text_cat(t, cur.name);
            if (cur.score) {
                text_cat(t, ". MATCH ");
                int_text(cur.score, w);
                text_cat(t, w);
            }
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void page_to(uint32_t p)
{
    ui.page = (uint8_t)p;
    ui.all = 1;
}

/* ---------------------------------------------------------------- keys --- */
static int32_t key_note(uint32_t k) { return 53 + (int32_t)k + 12 * set.octave; }

static void key_down(uint32_t k, uint32_t vel)
{
    const int32_t n = key_note(k);
    const uint32_t held = ui.nstack;
    if (held < NKEYS)
        ui.stack[ui.nstack++] = (uint8_t)k;
    ui.key_note[k] = (uint8_t)n;
    if (set.play != PLAY_POLY && held) {
        if (set.play == PLAY_GLIDE) {
            play(Q_SLIDE, SRC_KEYS, n, vel);
            return;
        }
        play(Q_ALL_OFF, SRC_KEYS, 0, 0);
    }
    play(Q_ON, SRC_KEYS, n, vel);
}

static void key_up(uint32_t k)
{
    uint32_t i, j;
    const int last = ui.nstack && ui.stack[ui.nstack - 1u] == k;
    for (i = j = 0; i < ui.nstack; i++)
        if (ui.stack[i] != k)
            ui.stack[j++] = ui.stack[i];
    ui.nstack = (uint8_t)j;
    if (set.play == PLAY_POLY || !j)
        play(Q_OFF, SRC_KEYS, ui.key_note[k], 0);
    else if (last)                       /* back to the key still held */
        play(Q_SLIDE, SRC_KEYS, ui.key_note[ui.stack[j - 1u]], 80);
    ui.key_note[k] = 0;
}

static void keys_off(void)
{
    uint32_t k;
    play(Q_ALL_OFF, SRC_KEYS, 0, 0);
    for (k = 0; k < NKEYS; k++)
        ui.key_note[k] = 0;
    ui.nstack = 0;
}

/* ------------------------------------------------------------- the copy --- */
static void copy_begin(void)             /* the other bank is the ear's until it is done */
{
    ab.on = 0;
    make_at = 0;
    cc_bank = &bank[live ^ 1u];
    ui.was_done = 0;
}

static void listen_again(void)
{
    ab.on = 0;
    from_clip = 0;
    cc_listen();
    ui.was_done = 0;
    ui.all = 1;
}

static void catch_it(void)
{
    if (cc.got < CC_N + 10u * CC_HOP) {
        app_say("PLAY SOME", "MUSIC FIRST");
        return;
    }
    cc.run = 0;                          /* (the render, an interrupt, is not in the middle of it) */
    demo_on = 0;
    copy_begin();
    cc_catch();
    page_to(PG_HOME);
}

static void copy_note(uint32_t n)        /* another note of the clip, or this one again */
{
    copy_begin();
    cc_choose(n);
    page_to(PG_HOME);
}

static void work(void)                   /* the ear's work, as much as fits in a frame */
{
#ifdef PLAT_HOST
    uint32_t n = 16;                     /* (the simulator's clock stands still in here) */
    while (n-- && cc_step())
        ;
#else
    const uint32_t t0 = plat_ticks24();
    while (cc_step() && plat_ticks24() - t0 < 10u * 24000u)
        ;
#endif
    if (ui.was_done || (cc.state != CC_DONE && cc.state != CC_NONE))
        return;
    ui.was_done = 1;
    ui.all = 1;
    if (cc.state == CC_NONE) {
        app_say("NO LEAD FOUND", "");
        listen_again();
        return;
    }
    cur = cc.out;
    from_clip = 1;
    dirty = 1;
    ui.shown_slot = 0;
    sound_new();
    if (ann_on())
        ann_where();
}

static void compare(void)                /* the original, then the copy */
{
    uint32_t k, h;
    float e, top = 1e-9f;
    if (make_at || !from_clip || cc.state != CC_DONE)
        return;
    for (k = 0; k < cc.nk; k++) {        /* as loud as each other: by the note, not by all that sounds with it */
        for (e = 0.0f, h = 0; h < NH; h++)
            e += cc.want[k][h] / (cc.wt[k] + 1e-6f);
        top = fm_maxf(top, e);
    }
    ab.gain = 0.12f / fm_sqrtf(0.5f * top) / 32768.0f;
    ab.len = (uint32_t)((cc.dur + 0.03f) * (float)FS);
    ab.from = (int32_t)(cc.begin * CC_FS);
    ab.all = 2u * ab.len + AB_GAP + AB_GAP;
    ab.started = 0;
    ab.at = 0;
    ab.on = 1;
}

/* -------------------------------------------------------------- knobs --- */
enum { P_BRIGHT, P_ATTACK, P_RELEASE, P_WIDE, P_VIB, P_RATE, P_BREATH, P_FALL, P_MUSIC, P_KEYS, P_TUNE, P_HEARD, NP };
static const char *const P_NAME[NP] = {"BRIGHT", "ATTACK", "RELEASE", "WIDE", "VIBRATO", "SPEED", "BREATH", "FADE",
                                       "MUSIC", "KEYS", "TUNE", "HEARD AT"};

static uint32_t rel_step(void)           /* RELEASE in steps of a quarter more, 0 .. 20 from 30 ms */
{
    uint32_t i = 0, ms = 30;
    while (i < 20u && ms < cur.rel)
        ms += ms / 4u + 1u, i++;
    return i;
}

static int32_t param(uint32_t p, char *t, int32_t *q)    /* its value as text; q: 0..100 of its bar */
{
    int32_t v = 0;
    const char *unit = "";
    switch (p) {
    case P_BRIGHT:  v = cur.bright; *q = (v + 10) * 5; break;
    case P_ATTACK:  v = cur.attack; *q = v * 10; break;
    case P_RELEASE: v = cur.rel; *q = (int32_t)rel_step() * 5; unit = " ms"; break;
    case P_WIDE:    v = cur.thick; *q = v * 2; unit = " cents"; break;
    case P_VIB:     v = cur.vib_ct; *q = v; unit = " cents"; break;
    case P_RATE:    v = cur.vib_hz10; *q = (v - 30) * 100 / 60; break;
    case P_BREATH:  v = cur.noise; *q = v; break;
    case P_FALL:    v = cur.fall; *q = v * 100 / 120; unit = " dB/s"; break;
    case P_MUSIC:   v = set.song; *q = v * 10; break;
    case P_KEYS:    v = set.keys; *q = v * 10; break;
    case P_TUNE:    v = cur.tune; *q = v + 50; unit = " cents"; break;
    default:        v = cc.octave; *q = (v + 2) * 25; unit = " oct"; break;
    }
    *q = clamp(*q, 0, 100);
    t[0] = 0;
    if (p == P_RATE) {                   /* 5.5 Hz */
        int_text(v / 10, t);
        text_cat(t, ".");
        int_text(v % 10, t + (v >= 100 ? 3 : 2));
        text_cat(t, " Hz");
        return v;
    }
    if ((p == P_BRIGHT || p == P_TUNE || p == P_HEARD) && v > 0)
        text_cat(t, "+");
    int_text(v, t + (t[0] != 0));
    text_cat(t, unit);
    return v;
}

static void param_turn(uint32_t p, int32_t d)
{
    char t[20];
    int32_t q, i;
    if (busy() && p < P_MUSIC)
        return;                          /* (the sound is about to change anyway) */
    switch (p) {
    case P_BRIGHT:  cur.bright = (int8_t)clamp(cur.bright + d, -10, 10); break;
    case P_ATTACK:  cur.attack = (uint8_t)clamp(cur.attack + d, 0, 10); break;
    case P_RELEASE: {
        int32_t s = clamp((int32_t)rel_step() + d, 0, 20), ms = 30;
        for (i = 0; i < s; i++)
            ms += ms / 4 + 1;
        cur.rel = (uint16_t)ms;
        break;
    }
    case P_WIDE:    cur.thick = (uint8_t)clamp(cur.thick + d, 0, 50); break;
    case P_VIB:     cur.vib_ct = (uint8_t)clamp(cur.vib_ct + 2 * d, 0, 100); break;
    case P_RATE:    cur.vib_hz10 = (uint8_t)clamp(cur.vib_hz10 + d, 30, 90); break;
    case P_BREATH:                       /* (under 24 nothing is heard: off) */
        q = cur.noise + 4 * d;
        cur.noise = (uint8_t)(q < 24 ? (d > 0 ? 24 : 0) : clamp(q, 0, 88));
        break;
    case P_FALL:    cur.fall = (uint8_t)clamp(cur.fall + 4 * d, 0, 120); break;
    case P_MUSIC:   set.song = (uint8_t)clamp(set.song + d, 0, 10); break;
    case P_KEYS:    set.keys = (uint8_t)clamp(set.keys + d, 0, 10); break;
    case P_TUNE:    cur.tune = (int8_t)clamp(cur.tune + d, -50, 50); break;
    default:
        if (cc.state != CC_DONE) {
            app_say("COPY A SOUND", "FIRST");
            return;
        }
        q = clamp(cc.octave + (d > 0 ? 1 : -1), -2, 2);
        if (q != cc.octave && cc.note[cc.pick].hz * fm_exp2f((float)q) > 60.0f && cc.note[cc.pick].hz * fm_exp2f((float)q) < 3000.0f) {
            cc.octave = (int8_t)q;
            copy_note(cc.pick);
        }
        break;
    }
    if (p < P_MUSIC || p == P_TUNE) {
        dirty = 1;
        if (p == P_BRIGHT)
            sound_new();
        else
            sound_tweak();
    }
    param(p, t, &q);
    app_say(P_NAME[p], t);
    if (ui.page >= PG_SOUND && ui.page <= PG_SETUP)
        ui.all = 1;
}

static void slot_load(uint32_t n)        /* 0 .. SLOTS - 1, used */
{
    char t[4];
    if (busy())
        return;
    ab.on = 0;
    cur = *slot(n);
    from_clip = 0;
    dirty = 0;
    ui.shown_slot = (uint8_t)(n + 1u);
    set.slot = ui.shown_slot;
    sound_new();
    int_text((int32_t)n + 1, t);
    app_say(t, cur.name);
    ui.all = 1;
}

static void preset(int32_t d)            /* the next sound that is kept */
{
    int32_t i, n = ui.shown_slot ? ui.shown_slot - 1 : d > 0 ? -1 : (int32_t)SLOTS;
    for (i = 0; i < (int32_t)SLOTS; i++) {
        n = (n + (d > 0 ? 1 : -1) + (int32_t)SLOTS) % (int32_t)SLOTS;
        if (slot((uint32_t)n)->used) {
            slot_load((uint32_t)n);
            return;
        }
    }
    app_say("NO SOUNDS", "KEPT YET");
}

static void save(void)
{
    uint32_t i;
    char t[4];
    if (busy())
        return;
    if (ui.page != PG_SAVE) {            /* the slot it came from, else the first free one */
        ui.choice = (uint8_t)(ui.shown_slot ? ui.shown_slot - 1u : 0u);
        for (i = 0; i < SLOTS && !ui.shown_slot; i++)
            if (!slot(i)->used) {
                ui.choice = (uint8_t)i;
                break;
            }
        page_to(PG_SAVE);
        return;
    }
    *slot(ui.choice) = cur;
    ui.shown_slot = (uint8_t)(ui.choice + 1u);
    set.slot = ui.shown_slot;
    int_text(ui.shown_slot, t);
    if (plat_store_save(OBJ_BANK0 + ui.choice / PER_BANK, &keep[ui.choice / PER_BANK], sizeof keep[0]) == 0
        && plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
        dirty = 0;
        app_say("SAVED AS", t);
    } else {
        app_say("SAVE", "FAILED");
    }
    page_to(PG_HOME);
}

/* ------------------------------------------------------------- controls --- */
static void press(uint32_t b)
{
    char t[8];
    switch (b) {
    case B_HOME:
        page_to(PG_HOME);
        break;
    case B_REC:
        if (busy())
            break;
        if (cc.state == CC_LISTEN) {
            catch_it();
        } else {
            listen_again();
            page_to(PG_HOME);
        }
        break;
    case B_PLAY:
        if (ab.on) {
            ab.on = 0;
        } else if (busy()) {
            break;
        } else if (from_clip) {
            compare();
        } else if (demo_on) {
            demo_on = 0;
            app_say("DEMO", "OFF");
        } else if (!ui.quiet) {
            app_say("MUSIC IS PLAYING", "");
        } else {
            if (cc.state != CC_LISTEN)
                listen_again();
            demo_on = 1;
            page_to(PG_HOME);
            app_say("DEMO", "ON");
        }
        break;
    case B_ENV:
    case B_EDIT:
        page_to(ui.page == PG_SOUND ? PG_HOME : PG_SOUND);
        break;
    case B_LFO:
        page_to(ui.page == PG_MOVE ? PG_HOME : PG_MOVE);
        break;
    case B_GLO:
        page_to(ui.page == PG_SETUP ? PG_HOME : PG_SETUP);
        break;
    case B_FX:
        if (ui.page == PG_HELP && !ui.help) {
            ui.help = 1;
            ui.all = 1;
        } else {
            ui.help = 0;
            page_to(ui.page == PG_HELP ? PG_HOME : PG_HELP);
        }
        break;
    case B_SAVE:
        save();
        break;
    case B_OCTDN:
    case B_OCTUP:
        keys_off();
        set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -2, 2);
        int_text(set.octave, t);
        app_say("OCTAVE", t);
        break;
    default:
        app_say("FX", "SHOWS THE BUTTONS");
    }
}

static void turn(uint32_t e, int32_t d)
{
    if (ui.page == PG_SAVE && (e == EN_SELECT || e == EN_PRESET)) {
        ui.choice = (uint8_t)clamp(ui.choice + (d > 0 ? 1 : -1), 0, (int32_t)SLOTS - 1);
        ui.all = 1;
        return;
    }
    switch (e) {
    case EN_SELECT:
        if (ui.page == PG_HELP) {
            ui.help = d > 0;
            ui.all = 1;
        } else if (cc.state == CC_DONE) {
            const uint32_t n = (uint32_t)clamp((int32_t)cc.pick + (d > 0 ? 1 : -1), 0, (int32_t)cc.notes - 1);
            if (n != cc.pick || !from_clip) {
                cc.octave = 0;
                copy_note(n);
            }
        } else if (busy() && cc.state >= CC_START) {     /* turned on: the next note, not this one */
            const uint32_t n = (uint32_t)clamp((int32_t)cc.pick + (d > 0 ? 1 : -1), 0, (int32_t)cc.notes - 1);
            if (n != cc.pick)
                copy_note(n);
        }
        break;
    case EN_ALGO:
        keys_off();
        set.play = (uint8_t)clamp(set.play + (d > 0 ? 1 : -1), 0, NPLAY - 1);
        app_say("KEYS", PLAY_NAME[set.play]);
        break;
    case EN_PRESET:
        preset(d);
        break;
    case EN_K1:
    case EN_K2:
    case EN_K3:
    case EN_K4:
        param_turn((ui.page == PG_MOVE ? P_VIB : ui.page == PG_SETUP ? P_MUSIC : P_BRIGHT) + (e - EN_K1), d);
        break;
    default:
        break;
    }
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, b, press_top = 0;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        const uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit))
            key_down(k, touch_vel(k));
        else if (!(keys & bit) && (ui.keys & bit) && ui.key_note[k])
            key_up(k);
        if (keys & bit && touch_pressure(k) > press_top)
            press_top = touch_pressure(k);
    }
    v_press = press_top > 24u ? (float)(press_top - 24u) * (0.5f / 12.0f / 103.0f) : 0.0f;   /* half a semitone */
    while (midi_r != midi_w) {           /* a keyboard on MIDI: poly */
        const uint32_t c = midi_buf[midi_r % 32u], n = c & 0x7Fu;
        midi_r = midi_r + 1u;
        play(c >> 8 ? Q_ON : Q_OFF, SRC_MIDI, (int32_t)n, c >> 8);
    }
    for (k = 0; k < NB; k++)
        if ((btn >> k & 1u) && !(ui.btn >> k & 1u))
            press(k);
    for (k = 0; k < NE; k++)
        if ((e = plat_enc((int)k)) != 0)
            turn(k, e);
    ui.keys = keys;
    ui.btn = btn;
    b = btn | (dirty && cur.score ? 1u << B_SAVE : 0u)
        | (ui.page == PG_SOUND ? 1u << B_ENV : ui.page == PG_MOVE ? 1u << B_LFO : ui.page == PG_SETUP ? 1u << B_GLO
           : ui.page == PG_HELP ? 1u << B_FX : 0u);
    if (cc.state == CC_LISTEN && (!ui.quiet || demo_on) && cc.got > CC_RING / 4u)
        b |= 1u << B_REC;                /* there is something to catch */
    if (demo_on || ab.on)
        b |= LED_PLAY_GREEN;
    plat_lights(b, keys, (1u << NB) - 1u, 0, 2);
}

void app_input_only(void) { input(); }

/* -------------------------------------------------------------- drawing --- */
#define C_COPY RGB(120, 220, 140)
#define C_ORIG RGB(250, 184, 60)

static void text_mid(int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text((240 - text_w(f, s)) / 2, y, f, s, c);
}

static void draw_header(void)            /* 240 x 26: the sound, and how the keys play; or a message */
{
    char t[8];
    int32_t x;
    cv_begin(240, 26, C_BLACK);
    if (ui.msg_until) {
        x = cv_text(8, 4, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_HI);
    } else {
        x = 8;
        if (ui.shown_slot) {
            int_text(ui.shown_slot, t);
            x = cv_text(x, 4, &FONT_B, t, C_COPY) + 6;
        }
        cv_text(x, 4, &FONT_B, cur.name, C_WHITE);
        x = 232 - text_w(&FONT_XS, PLAY_NAME[set.play]);
        cv_text(x, 7, &FONT_XS, PLAY_NAME[set.play], C_GRAY);
        if (demo_on)
            cv_text(x - 8 - text_w(&FONT_XS, "DEMO"), 7, &FONT_XS, "DEMO", C_HI);
    }
    cv_blit(0, 0);
}

static void draw_top(void)               /* 240 x 64 at 26: what goes on; the match */
{
    char t[24], n[8];
    int32_t q;
    cv_begin(240, 64, C_BLACK);
    if (busy()) {
        t[0] = 0;
        text_cat(t, cc.state <= CC_FIND ? "Looking for the lead" : "Copying ");
        if (cc.state > CC_FIND) {
            note_text(cc.note[cc.pick].hz * fm_exp2f((float)cc.octave), n);
            text_cat(t, n);
        }
        text_mid(8, &FONT_B, t, C_WHITE);
        cv_rect(30, 36, 180, 6, C_LINE);
        cv_rect(30, 36, (int32_t)(cc.progress * 180.0f), 6, C_COPY);
        if (cc.state > CC_LEVELS && cc.pass > 5u) {
            t[0] = 0;
            text_cat(t, "match so far ");
            int_text(cc_score(cc.best), n);
            text_cat(t, n);
            text_mid(46, &FONT_XS, t, C_GRAY);
        }
    } else if (cc.state == CC_LISTEN && !from_clip && (!ui.quiet || demo_on)) {
        text_mid(8, &FONT_B, "Heard the sound? Press REC", C_WHITE);
        text_mid(36, &FONT_S, "It looks back four seconds", C_GRAY);
    } else if (from_clip) {
        cv_text(8, 4, &FONT_XS, "MATCH", C_GRAY);
        int_text(cur.score, t);
        cv_text(8, 18, &FONT_L, t, C_COPY);
        cv_text(92, 4, &FONT_XS, "ALONE", C_GRAY);
        int_text(cur.alone, t);
        text_cat(t, "%");
        cv_text(92, 18, &FONT_B, t, cur.alone >= 75u ? C_COPY : cur.alone >= 40u ? C_ORIG : RGB(255, 92, 80));
        q = cur.alone;
        cv_text(92, 44, &FONT_XS, q >= 75 ? "clear" : q >= 40 ? "others play along" : "buried in the mix", C_GRAY);
        cv_text(200, 4, &FONT_XS, "NOTE", C_GRAY);
        note_text(cur.f0, t);
        cv_text(200, 18, &FONT_B, t, C_WHITE);
    } else {
        plat_usb_audio_stats_t st;
        plat_usb_audio_stats(&st);
        text_mid(8, &FONT_B, st.out_alt ? "Phone connected" : "Connect your phone (USB-C)", C_WHITE);
        text_mid(34, &FONT_S, cc.state == CC_LISTEN ? "and play a song with a lead" : "REC  listen for a new sound", C_GRAY);
    }
    cv_blit(0, 26);
}

static void draw_bars(void)              /* 240 x 64 at 90: the harmonics, the original's beside the copy's */
{
    const uint32_t k = ui.moment < cur.nk ? ui.moment : cur.nk - 1u;
    const int two = from_clip && cc.state == CC_DONE && k < cc.nk;
    float top = 1e-12f, mx = 1e-9f;
    uint32_t h;
    int32_t x;
    cv_begin(240, 64, C_BLACK);
    x = cv_text(8, 0, &FONT_XS, ab.on && ab.at < ab.len ? "> original" : "original", two ? C_ORIG : C_BLACK);
    cv_text(two ? x + 10 : 8, 0, &FONT_XS, ab.on && ab.at > ab.len ? "> copy" : two ? "copy" : "harmonics", C_COPY);
    for (h = 0; h < 32u; h++) {
        mx = fm_maxf(mx, amp_of(cur.amp[k][h]));
        if (two)
            top = fm_maxf(top, cc.want[k][h]);
    }
    for (h = 0; h < 32u; h++) {          /* 48 dB high */
        const float a = amp_of(cur.amp[k][h]) / mx;
        const int32_t c = (int32_t)fm_clampf((6.0206f * fm_log2f(a + 1e-6f) + 48.0f) * (46.0f / 48.0f), 1.0f, 46.0f);
        const int32_t px = 8 + (int32_t)h * 7;
        if (two) {
            const int32_t o = (int32_t)fm_clampf((3.0103f * fm_log2f(cc.want[k][h] / top + 1e-9f) + 48.0f) * (46.0f / 48.0f), 1.0f, 46.0f);
            cv_rect(px, 62 - o, 3, o, C_ORIG);
            cv_rect(px + 3, 62 - c, 3, c, C_COPY);
        } else {
            cv_rect(px, 62 - c, 5, c, C_COPY);
        }
    }
    cv_blit(0, 90);
}

/* 240 x 60 at 156: the last four seconds, or the clip with the notes found in it */
static void draw_clip(void)
{
    const uint32_t len = cc.state == CC_LISTEN ? cc.got : cc.len, w = cc.w, n = cc.notes;
    uint32_t i, j;
    char t[8];
    cv_begin(240, 60, C_BLACK);
    cv_rect(0, 38, 240, 1, C_LINE);
    for (i = 0; i < 240u; i++) {         /* a column is 367 samples, every fourth of them looked at */
        const int32_t back = (int32_t)((239u - i) * (CC_RING / 240u));
        int32_t mx = 0;
        for (j = 0; j < CC_RING / 240u; j += 4u) {
            int32_t v = back + (int32_t)j;
            if (cc.state == CC_LISTEN) {
                if ((uint32_t)v >= len || (uint32_t)v + 1u > CC_RING)
                    break;
                v = cc_ring[(w + CC_RING - 1u - (uint32_t)v) % CC_RING];
            } else {
                v = cc_at((int32_t)len - 1 - v);
            }
            v = v < 0 ? -v : v;
            if (v > mx)
                mx = v;
        }
        mx = mx * 20 / 32768;
        cv_rect((int32_t)i, 38 - mx, 1, 2 * mx + 1, C_DIM);
    }
    if (cc.state >= CC_START && cc.state <= CC_DONE) {
        const int32_t off = (int32_t)CC_RING - (int32_t)len;
        for (i = 0; i < n; i++) {
            const int32_t a = (off + (int32_t)(cc.note[i].from * CC_HOP + CC_N / 2u)) / (int32_t)(CC_RING / 240u);
            const int32_t b = (off + (int32_t)(cc.note[i].to * CC_HOP + CC_N / 2u)) / (int32_t)(CC_RING / 240u);
            const int on = i == cc.pick;
            cv_rect(a, 16, b - a > 3 ? b - a - 1 : 2, 3, on ? C_ORIG : C_GRAY);
            if (on)
                cv_rect(a, 19, b - a - 1, 39, RGB(70, 52, 20));
            if (on || b - a > 24) {
                note_text(cc.note[i].hz, t);
                cv_text(clamp(a, 0, 214), 1, &FONT_XS, t, on ? C_ORIG : C_GRAY);
            }
        }
        for (i = 0; i < 240u && n; i++) {    /* (the wave again, over the mark) */
            const int32_t back = (int32_t)((239u - i) * (CC_RING / 240u));
            const int32_t a = (off + (int32_t)(cc.note[cc.pick].from * CC_HOP + CC_N / 2u)) / (int32_t)(CC_RING / 240u);
            const int32_t b = (off + (int32_t)(cc.note[cc.pick].to * CC_HOP + CC_N / 2u)) / (int32_t)(CC_RING / 240u);
            int32_t mx = 0;
            if ((int32_t)i < a || (int32_t)i >= b - 1)
                continue;
            for (j = 0; j < CC_RING / 240u; j += 4u) {
                int32_t v = cc_at((int32_t)len - 1 - back - (int32_t)j);
                v = v < 0 ? -v : v;
                if (v > mx)
                    mx = v;
            }
            mx = mx * 20 / 32768;
            cv_rect((int32_t)i, 38 - mx, 1, 2 * mx + 1, C_ORIG);
        }
    }
    cv_blit(0, 156);
}

static void draw_foot(void)              /* 240 x 22 at 218: what can be done now */
{
    const char *s = busy()                    ? "SELECT  another note"
                    : from_clip               ? "PLAY compare  SELECT note  SAVE  REC"
                    : cc.state != CC_LISTEN   ? "REC listen   SELECT the clip   FX help"
                    : ui.quiet && !demo_on    ? "PLAY  demo     FX  help"
                                              : "REC  copy it     FX  help";
    cv_begin(240, 22, C_BLACK);
    text_mid(4, &FONT_XS, s, C_GRAY);
    cv_blit(0, 218);
}

static void draw_params(void)
{
    static const char *const T[3] = {"SOUND", "MOVEMENT", "SETUP"};
    const uint32_t pg = ui.page - PG_SOUND;
    uint32_t i;
    char t[20];
    for (i = 0; i < 4u; i++) {
        const uint32_t p = pg * 4u + i;
        int32_t q = 0, x;
        cv_begin(240, 44, C_BLACK);
        param(p, t, &q);
        x = cv_text(8, 6, &FONT_XS, i == 0u ? "K1" : i == 1u ? "K2" : i == 2u ? "K3" : "K4", C_COPY);
        cv_text(x + 8, 3, &FONT_S, P_NAME[p], C_WHITE);
        cv_text(232 - text_w(&FONT_S, t), 3, &FONT_S, t, C_HI);
        cv_rect(8, 30, 224, 4, C_LINE);
        cv_rect(8, 30, 224 * q / 100, 4, C_COPY);
        cv_blit(0, 34u + i * 44u);
    }
    cv_begin(240, 22, C_BLACK);
    cv_text(8, 4, &FONT_XS, T[pg], C_COPY);
    cv_text(232 - text_w(&FONT_XS, "ENV  LFO  GLO   pages"), 4, &FONT_XS, "ENV  LFO  GLO   pages", C_GRAY);
    cv_blit(0, 218);
}

static void draw_save(void)
{
    uint32_t i, c;
    char t[24];
    for (i = 0; i < 6u; i++) {
        cv_begin(240, 30, C_BLACK);
        for (c = 0; c < 2u; c++) {
            const uint32_t n = i + c * 6u;
            const int32_t x = 4 + (int32_t)c * 118;
            const int on = n == ui.choice;
            uint32_t j;
            cv_rect(x, 1, 114, 27, on ? C_COPY : RGB(26, 26, 30));
            int_text((int32_t)n + 1, t);
            cv_text(x + 4, 7, &FONT_XS, t, on ? C_BLACK : C_GRAY);
            for (j = 0; j < 14u && slot(n)->used && slot(n)->name[j]; j++)     /* (what fits) */
                t[j] = slot(n)->name[j];
            t[j] = 0;
            cv_text(x + 22, 7, &FONT_XS, slot(n)->used ? t : "-", on ? C_BLACK : C_WHITE);
        }
        cv_blit(0, 32u + i * 30u);
    }
    cv_begin(240, 22, C_BLACK);
    text_mid(4, &FONT_XS, "SELECT where   SAVE here   HOME no", C_GRAY);
    cv_blit(0, 218);
}

static void draw_help(void)
{
    static const char *const H[2][10][2] = {
        {{"REC", "copy what you just heard"}, {"REC", "again: listen for a new one"}, {"PLAY", "original, then the copy"},
         {"SELECT", "copy another note"}, {"SAVE", "keep the sound"}, {"PRESET", "the sounds you kept"},
         {"ALGO", "keys: POLY, MONO, GLIDE"}, {"OCT", "octave of the keys"}, {"PLAY", "with no music: a demo"},
         {"FX", "next page"}},
        {{"K1-K4", "bright, attack, release, wide"}, {"ENV", "SOUND: the same, on screen"}, {"LFO", "MOVEMENT: vibrato, breath"},
         {"GLO", "SETUP: levels, tuning"}, {"KEYS", "press harder: vibrato"}, {"MATCH", "how alike the copy is"},
         {"ALONE", "how clear the lead was"}, {"", ""}, {"", ""}, {"FX", "back"}}};
    uint32_t i, k;
    for (k = 0; k < 4u; k++) {
        cv_begin(240, 60, C_BLACK);
        for (i = 0; i < 3u && 3u * k + i < 10u; i++) {
            cv_text(8, 4 + (int32_t)i * 20, &FONT_XS, H[ui.help][3u * k + i][0], C_COPY);
            cv_text(62, 2 + (int32_t)i * 20, &FONT_S, H[ui.help][3u * k + i][1], C_WHITE);
        }
        cv_blit(0, 28u + k * 60u > 180u ? 208u : 28u + k * 60u);
    }
}

/* ================================================================== start === */
void app_init(void)
{
    uint32_t k;
    voice_tables();
    settings_load();
    sounds_load();
    if (set.slot && slot(set.slot - 1u)->used)
        cur = *slot(set.slot - 1u);
    else
        set.slot = 0, first_sound();
    ui.shown_slot = set.slot;
    for (k = 0; k < cur.nk; k++)
        bank_wave(&bank[0], &cur, k);
    bank_end(&bank[0], &cur);
    cc_bank = &bank[1];
    cc_init();
    plat_usb_audio_route(1);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    page_to(PG_HOME);
    ui.quiet = 1;
    ui.moment = 3;
}

static void quiet_check(void)            /* no phone's music for a while */
{
    const uint32_t gone = clk - usb_heard;
    if (demo_on && usb_any && gone < FS / 4u) {
        demo_on = 0;                     /* the phone plays: the demo gives way */
        if (cc.state == CC_LISTEN)
            cc_listen();
    }
    ui.quiet = !usb_any || gone > FS * 3u;
    if (usb_any && gone > FS * 60u)
        usb_any = 0;                     /* (long before clk wraps round to it) */
}

void app_frame(void)
{
    static uint32_t was_head, was_top, was_bars, was_foot;
    const uint32_t now = plat_ms();
    uint32_t st, busy_now;
    hush = 0;
    input();
    quiet_check();
    work();
    sound_make(2);
    speak();
    if (ui.msg_until && (int32_t)(now - ui.msg_until) >= 0)
        ui.msg_until = 0;
    if (ui.all)
        lcd_fill(0, 26, 240, 214, C_BLACK);
    st = (uint32_t)set.play | (uint32_t)demo_on << 2 | (uint32_t)ui.shown_slot << 3 | ui.msg_until << 8;
    if (st != was_head || ui.all) {
        was_head = st;
        draw_header();
    }
    busy_now = (uint32_t)busy();
    if (ui.page == PG_HOME) {
        plat_usb_audio_stats_t us;
        plat_usb_audio_stats(&us);
        st = (uint32_t)cc.state << 1 | (uint32_t)ui.quiet << 6 | (uint32_t)demo_on << 7 | (uint32_t)from_clip << 8
             | (uint32_t)(us.out_alt != 0) << 9 | (busy_now ? (uint32_t)(cc.progress * 90.0f) << 10 | cc.pass << 20 : 0u);
        if ((st != was_top && (!busy_now || now - ui.t_draw > 80u)) || ui.all) {
            was_top = st;
            ui.t_draw = now;
            draw_top();
        }
        st = busy_now | (uint32_t)from_clip << 1 | (ab.on ? ab.at < ab.len ? 1u : ab.at > ab.len + AB_GAP ? 2u : 0u : 0u) << 2
             | (uint32_t)(uint8_t)cur.bright << 4 | (uint32_t)ui.shown_slot << 12;
        if (st != was_bars || ui.all) {
            was_bars = st;
            draw_bars();
        }
        st = busy_now | (uint32_t)from_clip << 1 | (uint32_t)ui.quiet << 2 | (uint32_t)demo_on << 3 | (uint32_t)cc.state << 4
             | cc.pick << 9;
        if (st != was_foot || ui.all) {
            was_foot = st;
            draw_foot();
            draw_clip();
        } else if (cc.state == CC_LISTEN && (!ui.quiet || demo_on)) {
            static uint32_t t_clip;
            if (now - t_clip >= 80u) {
                t_clip = now;
                draw_clip();
            }
        }
    } else if (ui.all) {
        if (ui.page == PG_SAVE)
            draw_save();
        else if (ui.page == PG_HELP)
            draw_help();
        else
            draw_params();
    }
    ui.all = 0;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    uint32_t i;
    if (!strcmp(what, "state"))          /* CC_*: 0 listening, 10 done */
        *got = cc.state;
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "quiet"))
        *got = ui.quiet;
    else if (!strcmp(what, "demo"))
        *got = demo_on;
    else if (!strcmp(what, "note"))      /* the MIDI note the sound was heard at */
        *got = (int)(69.5f + 12.0f * fm_log2f(cur.f0 / 440.0f));
    else if (!strcmp(what, "notes"))
        *got = (int)cc.notes;
    else if (!strcmp(what, "pick"))
        *got = (int)cc.pick;
    else if (!strcmp(what, "good"))      /* a match of 85 or better */
        *got = cur.score >= 85u;
    else if (!strcmp(what, "clear"))     /* alone 75 % or more */
        *got = cur.alone >= 75u;
    else if (!strcmp(what, "wide"))
        *got = cur.thick;
    else if (!strcmp(what, "vibrato"))
        *got = cur.vib_ct >= 8u;
    else if (!strcmp(what, "bright"))
        *got = cur.bright;
    else if (!strcmp(what, "slot"))
        *got = ui.shown_slot;
    else if (!strcmp(what, "kept"))
        for (*got = 0, i = 0; i < SLOTS; i++)
            *got += slot(i)->used;
    else if (!strcmp(what, "clip"))
        *got = from_clip;
    else if (!strcmp(what, "compare"))   /* 1 the original sounds, 2 the copy, 0 neither */
        *got = !ab.on ? 0 : ab.at < ab.len ? 1 : ab.at >= ab.len + AB_GAP ? 2 : 0;
    else if (!strncmp(what, "key_", 4))  /* what key N plays, 0 nothing */
        *got = ui.key_note[(uint32_t)atoi(what + 4) % NKEYS];
    else if (!strcmp(what, "voices"))
        for (*got = 0, i = 0; i < NV; i++)
            *got += vo[i].on && vo[i].held;
    else if (!strcmp(what, "sounding"))
        for (*got = 0, i = 0; i < NV; i++)
            *got += vo[i].on;
    else
        return 0;
    return 1;
}
#endif
