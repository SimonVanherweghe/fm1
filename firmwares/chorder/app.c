/* SPDX-License-Identifier: MPL-2.0 */
/* CHorder: a phone plays music through the FM-1 (USB audio), and the FM-1 shows its chords, a moment before they sound.
 * The music comes in with app_render, goes to the ear (detect.h) at once and to the speaker through a delay line: by the
 * time a chord is heard, it has been known for most of a second. The keys play along, on the notes as they are or
 * (MAGIC) on the chord's notes only; BAND plays the chords itself; the chords are kept as a sheet that can be replayed.
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c and announce.c are in
 * scope. */
#include "fastmath.h"
#define DT_POOL PLAT_POOL
#include "detect.h"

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

static int32_t pc(int32_t n) { return ((n % 12) + 12) % 12; }

/* =============================================================== settings === */
#define SET_MAGIC 0x31444843u            /* "CHD1" */
enum { AHEAD_OFF, AHEAD_SYNC, AHEAD_ON };
enum { SND_EPIANO, SND_ORGAN, SND_PAD, SND_PLUCK, NSND };
typedef struct {
    uint32_t magic;
    uint8_t ahead;                       /* AHEAD_*: how long the music waits before it is heard */
    uint8_t song, keys;                  /* the levels of the music and of the FM-1's own sound, 0..10 */
    uint8_t simple;                      /* major and minor chords only */
    uint8_t magic_keys, band, sound;
    int8_t octave;                       /* -1 .. +2 */
} settings_t;
static settings_t set;
static uint8_t set_dirty;

static const char *const AHEAD_NAME[] = {"OFF", "IN SYNC", "ON"};
static const char *const SND_NAME[NSND] = {"E-PIANO", "ORGAN", "PAD", "PLUCK"};

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC
        && set.ahead <= AHEAD_ON && set.song <= 10u && set.keys <= 10u && set.simple <= 1u && set.magic_keys <= 1u
        && set.band <= 1u && set.sound < NSND && set.octave >= -1 && set.octave <= 2)
        return;
    set = (settings_t){SET_MAGIC, AHEAD_ON, 8, 7, 0, 0, 0, SND_EPIANO, 0};
}

/* ================================================================== chords === */
static const char *const NOTE_SH[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const NOTE_FL[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
static const char *const NOTE_POP[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static const char *const SUFFIX[NQ] = {"", "m", "7", "maj7", "m7", "sus4", "dim"};
static const char *const ROMAN[2][12] = {
    {"I", "bII", "II", "bIII", "III", "IV", "bV", "V", "bVI", "VI", "bVII", "VII"},
    {"i", "bii", "ii", "biii", "iii", "iv", "bv", "v", "bvi", "vi", "bvii", "vii"}};

static const char *root_name(int32_t p)  /* spelled as the key is written */
{
    int k = dt.key_now, t;
    if (k < 0)
        return NOTE_POP[pc(p)];
    t = k < 12 ? k : (k + 3) % 12;       /* (a minor key: its relative major's signature) */
    return (t == 5 || t == 10 || t == 3 || t == 8 || t == 1 ? NOTE_FL : NOTE_SH)[pc(p)];
}

static void chord_name(int s, char *t)
{
    t[0] = 0;
    if (s >= DT_NC)
        return;
    text_cat(t, root_name(s % 12));
    text_cat(t, SUFFIX[s / 12]);
}

static void chord_roman(int s, char *t)  /* its degree in the key; nothing while the key is not known */
{
    int q = s / 12;
    t[0] = 0;
    if (s >= DT_NC || dt.key_now < 0)
        return;
    text_cat(t, ROMAN[q == Q_MIN || q == Q_M7 || q == Q_DIM][pc(s % 12 - dt.key_now % 12)]);
    if (q != Q_MIN && q != Q_M7)
        text_cat(t, SUFFIX[q]);
    else if (q == Q_M7)
        text_cat(t, "7");
}

static uint32_t chord_mask(int s)        /* its notes, bit = pitch class */
{
    uint32_t m = 0;
    int i;
    for (i = 0; s < DT_NC && i < QLEN[s / 12]; i++)
        m |= 1u << (s % 12 + QIV[s / 12][i]) % 12;
    return m;
}

/* a colour a root, by the circle of fifths: chords that belong together look alike */
static uint16_t root_rgb(int s)
{
    static const uint16_t C[12] = {RGB(255, 92, 80),  RGB(255, 138, 50), RGB(250, 184, 44), RGB(214, 214, 60),
                                   RGB(140, 220, 80), RGB(70, 214, 130), RGB(50, 206, 190), RGB(70, 184, 245),
                                   RGB(110, 150, 255), RGB(160, 126, 255), RGB(212, 112, 245), RGB(250, 100, 170)};
    return s >= DT_NC ? RGB(74, 74, 82) : C[s % 12 * 7 % 12];
}

/* ================================================================== synth === */
/* Two-operator FM voices. The main loop sends note commands, the render plays them. The demo's voices play into the
 * input (the FM-1 hears itself, as it would the phone), the others over the music. */
#define NV 14u
enum { SRC_KEYS, SRC_MIDI, SRC_BAND, SRC_DEMO };
typedef struct {
    float ph, inc, env, menv, vel, dec;
    uint8_t note, src, snd, held, on, rise;
    uint32_t age;
} voice_t;
static voice_t vo[NV];
static uint32_t vo_age;
static float SINT[1025];
static const struct { float ratio, base, peak, mdec, atk, dec, rel, amp; } SND[NSND] = {
    {1.0f, 0.10f, 0.55f, 0.99984f, 0.02f, 0.999990f, 0.99955f, 0.26f},     /* e-piano */
    {2.0f, 0.16f, 0.00f, 0.99900f, 0.01f, 1.0f, 0.99900f, 0.17f},          /* organ */
    {1.0f, 0.12f, 0.06f, 0.99998f, 0.00012f, 1.0f, 0.99992f, 0.20f},       /* pad */
    {3.0f, 0.02f, 0.40f, 0.99920f, 0.05f, 0.99996f, 0.99940f, 0.26f}};     /* pluck */

static inline float tsin(float p)        /* p in [0, 1) */
{
    float x = p * 1024.0f;
    int i = (int)x;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * (x - (float)i);
}

static void voice_on(int32_t note, uint32_t vel, uint32_t src, uint32_t snd)
{
    uint32_t i, best = 0, least = 0xFFFFFFFFu;
    voice_t *v;
    if (note < 20 || note > 112)
        return;
    for (i = 0; i < NV; i++) {           /* the same note again: its voice; else a free one, else the oldest */
        uint32_t w = vo[i].on && vo[i].note == note && vo[i].src == src ? 0u : !vo[i].on ? 1u : 2u + vo[i].age;
        if (w < least)
            least = w, best = i;
    }
    v = &vo[best];
    v->note = (uint8_t)note;
    v->src = (uint8_t)src;
    v->snd = (uint8_t)snd;
    v->inc = 440.0f * fm_exp2f((float)(note - 69) / 12.0f) / (float)FS;
    v->vel = 0.25f + 0.75f * (float)vel / 127.0f;
    v->dec = SND[snd].dec - (snd == SND_EPIANO || snd == SND_PLUCK ? v->inc * 0.0007f : 0.0f);   /* high notes die faster */
    v->menv = 1.0f;
    v->held = v->on = v->rise = 1;
    v->age = ++vo_age;
}

static void voice_off(int32_t note, uint32_t src)   /* note < 0: all of src */
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (vo[i].src == src && (note < 0 || vo[i].note == note))
            vo[i].held = 0;
}

static void voices_render(float *bus, uint32_t n, int demo)      /* added into bus, 1 full scale */
{
    uint32_t k, i;
    for (k = 0; k < NV; k++) {
        voice_t *v = &vo[k];
        const float ratio = SND[v->snd].ratio, base = SND[v->snd].base, peak = SND[v->snd].peak * v->vel,
                    mdec = SND[v->snd].mdec, atk = SND[v->snd].atk, amp = SND[v->snd].amp * v->vel, inc = v->inc,
                    dec = v->held ? v->dec : SND[v->snd].rel;
        float ph = v->ph, env = v->env, menv = v->menv;
        if (!v->on || (v->src == SRC_DEMO) != demo)
            continue;
        for (i = 0; i < n; i++) {
            float m = ph * ratio, p;
            if (v->rise && v->held) {
                env += (1.05f - env) * atk;
                if (env >= 1.0f)
                    v->rise = 0;
            } else {
                env *= dec;
            }
            menv *= mdec;
            m -= (float)(int)m;
            p = ph + tsin(m) * (base + peak * menv) + 4.0f;
            p -= (float)(int)p;
            bus[i] += tsin(p) * env * amp;
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
        }
        v->ph = ph;
        v->env = env;
        v->menv = menv;
        if (env < 0.0003f && !(v->rise && v->held)) {
            v->on = 0;
            v->env = 0.0f;
        }
    }
}

/* main loop -> render: note commands (one producer, one consumer) */
#define QUEUE 64u
static volatile uint32_t q_cmd[QUEUE], q_w, q_r;
static void play(uint32_t src, int on, int32_t note, uint32_t vel)   /* note 127, off: all of src */
{
    uint32_t w = q_w;
    if (w - q_r >= QUEUE || note < 0 || note > 127)
        return;
    q_cmd[w % QUEUE] = src << 24 | (uint32_t)(on != 0) << 16 | vel << 8 | (uint32_t)note;
    q_w = w + 1u;
}

/* =================================================================== demo === */
/* a song of the FM-1's own, for when no phone is there: G D Em C G D Am7 D7, two seconds each */
static const struct { uint8_t root, q; } DEMO[8] = {{7, Q_MAJ}, {2, Q_MAJ}, {4, Q_MIN}, {0, Q_MAJ},
                                                    {7, Q_MAJ}, {2, Q_MAJ}, {9, Q_M7}, {2, Q_7}};
static volatile uint8_t demo_on;         /* the main loop asks */
static uint8_t demo_runs;                /* the render's */
static uint32_t demo_t, demo_step;

static void demo_block(uint32_t n)       /* the render: an eighth every quarter second */
{
    static const uint8_t TUNE[8] = {2, 0, 1, 2, 3, 2, 1, 0};
    if (demo_on != demo_runs) {
        demo_runs = demo_on;
        demo_t = demo_step = 0;
        voice_off(-1, SRC_DEMO);
    }
    if (!demo_runs)
        return;
    if (demo_t == 0u) {
        uint32_t e = demo_step % 8u, i;
        int r = DEMO[demo_step / 8u % 8u].root, q = DEMO[demo_step / 8u % 8u].q, len = QLEN[q];
        if (e == 0u || e == 3u || e == 6u) {
            for (i = 0; i < NV; i++)     /* (the last strum, not the tune) */
                if (vo[i].src == SRC_DEMO && vo[i].note < 72)
                    vo[i].held = 0;
            for (i = 0; i < (uint32_t)len; i++)
                voice_on(55 + pc(r + QIV[q][i] - 55), e ? 62 : 84, SRC_DEMO, SND_EPIANO);
        }
        if (e == 0u || e == 5u)
            voice_on(36 + pc(r - 36), 100, SRC_DEMO, SND_ORGAN);
        if ((0xB5u >> e) & 1u) {
            uint32_t k = TUNE[(e + demo_step / 8u) % 8u] % (uint32_t)len;
            for (i = 0; i < NV; i++)
                if (vo[i].src == SRC_DEMO && vo[i].note >= 72)
                    vo[i].held = 0;
            voice_on(72 + pc(r + QIV[q][k]), 78, SRC_DEMO, SND_PLUCK);
        }
        demo_step++;
    }
    demo_t += n;
    if (demo_t >= FS / 4u)
        demo_t = 0;
}

/* ============================================================= delay line === */
/* The music waits here while the ear listens ahead. Blocks of APP_BLOCK stereo frames, 12 bits a sample with a shift
 * common to 32 frames (as NICAM did it): three quarters of 16 bits' room, its noise 66 dB under the music */
#define DL_SUB 32u
#define DL_BLOCKS 250u                   /* 1.45 s */
typedef struct {
    uint8_t shift[2u * APP_BLOCK / DL_SUB], d[3u * APP_BLOCK];
} dl_block_t;
static PLAT_POOL dl_block_t dl[DL_BLOCKS];
static uint32_t dl_w;
/* blocks: the ear needs 0.56 s and a frame of 0.09 s (detect.h); IN SYNC waits just that long, ON as long as it can */
static const uint8_t DL_WAIT[3] = {0, 116, DL_BLOCKS - 1u};
static volatile uint8_t dl_now;          /* the wait being played */

static inline int32_t dl_q(int32_t v, uint32_t sh)
{
    v = (v + (sh ? 1 << (sh - 1u) : 0)) >> sh;
    return v > 2047 ? 2047 : v < -2048 ? -2048 : v;
}
static void dl_put(dl_block_t *b, const int32_t *lr)
{
    uint32_t s, i, c;
    uint8_t *d = b->d;
    for (s = 0; s < APP_BLOCK / DL_SUB; s++, lr += 2u * DL_SUB) {
        uint32_t sh[2];
        for (c = 0; c < 2u; c++) {
            uint32_t mx = 0;
            for (i = 0; i < DL_SUB; i++) {
                int32_t v = lr[2u * i + c];
                mx |= (uint32_t)(v < 0 ? ~v : v);
            }
            for (sh[c] = 0; mx >> sh[c] > 2047u; sh[c]++)
                ;
            b->shift[2u * s + c] = (uint8_t)sh[c];
        }
        for (i = 0; i < DL_SUB; i++, d += 3) {
            uint32_t l = (uint32_t)dl_q(lr[2u * i], sh[0]), r = (uint32_t)dl_q(lr[2u * i + 1u], sh[1]);
            d[0] = (uint8_t)l;
            d[1] = (uint8_t)((l >> 8 & 15u) | r << 4);
            d[2] = (uint8_t)(r >> 4);
        }
    }
}
static void dl_get(const dl_block_t *b, int32_t *lr)
{
    uint32_t i;
    const uint8_t *d = b->d;
    for (i = 0; i < APP_BLOCK; i++, d += 3) {
        const uint8_t *sh = &b->shift[i / DL_SUB * 2u];
        int32_t l = (int32_t)((uint32_t)d[0] << 20 | (uint32_t)d[1] << 28) >> 20;
        int32_t r = (int32_t)((uint32_t)d[1] << 16 | (uint32_t)d[2] << 24) >> 20;
        lr[2u * i] = l * (1 << sh[0]);
        lr[2u * i + 1u] = r * (1 << sh[1]);
    }
}

/* ================================================================= render === */
static volatile uint32_t clk;            /* input frames since the start: the time everything is told in */
static volatile uint32_t usb_heard;      /* clk when the phone last made a sound */
static volatile uint8_t usb_any;
static volatile uint32_t midi_buf[32], midi_w, midi_r;   /* render -> main loop: notes that came in over MIDI */

static volatile uint8_t hush;            /* app_panic: nothing at all is heard */

static void midi_in(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = pkt >> 8 & 0xF0u, d1 = pkt >> 16 & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
        if ((st == 0x90u || st == 0x80u) && midi_w - midi_r < 32u) {
            midi_buf[midi_w % 32u] = d1 | (st == 0x90u ? d2 : 0u) << 8;
            midi_w = midi_w + 1u;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static int32_t in[2u * APP_BLOCK];
    static float bus[APP_BLOCK], gain, song, own, duck = 1.0f;
    const int32_t *usb = plat_usb_audio_in();
    const float gain_to = hush ? 0.0f : (float)master_q12 / 4096.0f, song_to = (float)(set.song * set.song) / 100.0f,
                own_to = (float)(set.keys * set.keys) / 100.0f * 8388607.0f;
    uint32_t i, peak = 0, want = DL_WAIT[set.ahead];
    float duck_to;
    if (n != APP_BLOCK)                  /* (the platform's block is ours: app.h) */
        return;
    while (q_r != q_w) {
        uint32_t c = q_cmd[q_r % QUEUE], note = c & 0x7Fu;
        q_r = q_r + 1u;
        if (c >> 16 & 1u)
            voice_on((int32_t)note, c >> 8 & 0x7Fu, c >> 24, set.sound);
        else
            voice_off(note == 127u ? -1 : (int32_t)note, c >> 24);
    }
    midi_in();
    demo_block(n);

    for (i = 0; i < 2u * n; i++) {       /* what is listened to: the phone, or the demo */
        in[i] = usb ? usb[i] : 0;
        peak |= (uint32_t)(in[i] < 0 ? ~in[i] : in[i]);
    }
    if (peak > 8191u) {                  /* (-60 dB) */
        usb_heard = clk;
        usb_any = 1;
    }
    for (i = 0; i < n; i++)
        bus[i] = 0.0f;
    if (demo_runs) {
        voices_render(bus, n, 1);
        for (i = 0; i < n; i++) {
            int32_t v = (int32_t)(fm_clampf(bus[i], -1.0f, 1.0f) * 6000000.0f);
            in[2u * i] += v;
            in[2u * i + 1u] += v;
            bus[i] = 0.0f;
        }
    }
    dt_push(in, n);
    dl_put(&dl[dl_w], in);
    duck_to = want == dl_now ? 1.0f : 0.0f;   /* another wait: the music dips while the line jumps */
    if (dl_now)
        dl_get(&dl[(dl_w + DL_BLOCKS - dl_now) % DL_BLOCKS], in);
    dl_w = (dl_w + 1u) % DL_BLOCKS;
    voices_render(bus, n, 0);
    for (i = 0; i < n; i++) {
        float o, l, r;
        gain += (gain_to - gain) * 0.004f;
        song += (song_to - song) * 0.004f;
        own += (own_to - own) * 0.004f;
        duck += (duck_to - duck) * 0.02f;
        o = bus[i] * own;
        l = ((float)in[2u * i] * song * duck + o) * gain;
        r = ((float)in[2u * i + 1u] * song * duck + o) * gain;
        lr[2u * i] = (int32_t)fm_clampf(l, -8388600.0f, 8388600.0f);
        lr[2u * i + 1u] = (int32_t)fm_clampf(r, -8388600.0f, 8388600.0f);
    }
    if (want != dl_now && duck < 0.01f)
        dl_now = (uint8_t)want;
    clk = clk + n;
}

void app_panic(void)
{
    uint32_t i;
    demo_on = demo_runs = 0;
    hush = 1;                            /* (the music too: an update or a restart follows; else app_frame ends it) */
    for (i = 0; i < NV; i++)
        vo[i].on = 0;
}

/* ================================================================ hearing === */
/* the chords as they were heard, by input time; the sheet, the same as a list to read and replay */
#define NSEG 64u
static struct { uint32_t at; uint8_t s; } seg[NSEG];
static uint32_t seg_n;                   /* segments ever; the last NSEG kept */
static uint32_t front;                   /* the chords are known up to here (input time) */

#define SHEET_MAGIC 0x31485343u          /* "CSH1" */
#define SHEET_MAX 200u
static struct {
    uint32_t magic;
    uint16_t n;
    int8_t key;
    uint8_t rsv;
    struct { uint8_t s, rsv; uint16_t len; } e[SHEET_MAX];   /* the chord, and its length in 1/100 s */
} sheet;
static uint8_t sheet_demo;               /* the demo's chords: a phone's music starts a new sheet */
static uint8_t sheet_open;               /* its last chord still sounds */
static uint32_t sheet_t0;                /* when that one began (input time) */
static int32_t rp = -1;                  /* replaying this chord of the sheet, -1 not */
static uint32_t rp_until;

static void sheet_new(void)
{
    sheet.magic = SHEET_MAGIC;
    sheet.n = 0;
    sheet.key = -1;
    sheet_open = 0;
    sheet_demo = demo_on;
}

static void sheet_hear(int s, uint32_t at)   /* chord s from input time at on */
{
    sheet_open = 0;
    if (s >= DT_NC)
        return;
    if (sheet_demo && !demo_on)
        sheet_new();
    if (sheet.n == SHEET_MAX) {          /* full: the oldest quarter goes */
        uint32_t i;
        for (i = SHEET_MAX / 4u; i < SHEET_MAX; i++)
            sheet.e[i - SHEET_MAX / 4u] = sheet.e[i];
        sheet.n -= SHEET_MAX / 4u;
    }
    sheet.e[sheet.n].s = (uint8_t)s;
    sheet.e[sheet.n].len = 0;
    sheet.n++;
    sheet_t0 = at;
    sheet_open = 1;
}

static void hear(void)                   /* the main loop, often */
{
    int s;
    uint32_t at;
    while (dt_poll(&s, &at)) {
        const uint32_t heard_to = at;
        int last = seg_n ? seg[(seg_n - 1u) % NSEG].s : DT_NC;
        if (s != last) {
            if (seg_n > 1u && at - seg[(seg_n - 1u) % NSEG].at < FS * 3u / 10u) {
                seg_n--;                 /* the last one was too short to be a chord: a passing note, a slide */
                at = seg[seg_n % NSEG].at;
                if (sheet_open && sheet.n)
                    sheet.n--;
                sheet_open = 0;
            }
            if (seg_n && seg[(seg_n - 1u) % NSEG].s == s) {   /* back to the one before it: that goes on */
                if (s < DT_NC && sheet.n && sheet.e[sheet.n - 1u].s == s) {
                    sheet_open = 1;
                    sheet_t0 = seg[(seg_n - 1u) % NSEG].at;
                }
            } else {
                seg[seg_n % NSEG].at = at;
                seg[seg_n % NSEG].s = (uint8_t)s;
                seg_n++;
                sheet_hear(s, at);
            }
        }
        front = heard_to + DT_HOP * DT_DEC;
        if (sheet_open && sheet.n) {
            uint32_t len = (front - sheet_t0) / (FS / 100u);
            sheet.e[sheet.n - 1u].len = (uint16_t)(len > 6000u ? 6000u : len);
        }
        if (sheet.n && dt.key_now >= 0)
            sheet.key = (int8_t)dt.key_now;
    }
}

static uint32_t heard(void)              /* the input time of what the speaker plays now */
{
    uint32_t t = clk - (uint32_t)dl_now * APP_BLOCK;
    return dl_now ? t : front;           /* (no wait: the chords come late, the newest is as good as now) */
}

/* the segment sounding at t: its number, -1 none */
static int32_t seg_at(uint32_t t)
{
    uint32_t i;
    for (i = 0; i < NSEG && i < seg_n; i++)
        if ((int32_t)(t - seg[(seg_n - 1u - i) % NSEG].at) >= 0)
            return (int32_t)(seg_n - 1u - i);
    return -1;
}

static int now_chord(void)               /* the chord to show, light and play along with */
{
    int32_t i;
    if (rp >= 0)
        return sheet.e[rp].s;
    i = seg_at(heard());
    return i < 0 ? DT_NC : seg[(uint32_t)i % NSEG].s;
}

static int next_chord(uint32_t *in_ms)   /* the one after it, DT_NC when not known yet */
{
    int32_t i;
    uint32_t t = heard();
    if (rp >= 0) {
        *in_ms = rp_until - plat_ms();
        return rp + 1 < (int32_t)sheet.n ? sheet.e[rp + 1].s : DT_NC;
    }
    i = seg_at(t);
    if ((uint32_t)(i + 1) >= seg_n || seg_n == 0u)
        return DT_NC;
    *in_ms = (seg[(uint32_t)(i + 1) % NSEG].at - t) / (FS / 1000u);
    return seg[(uint32_t)(i + 1) % NSEG].s;
}

/* ===================================================================== UI === */
enum { PG_LIVE, PG_SHEET, PG_EAR, PG_HELP };
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint32_t midi[4];                    /* the MIDI notes held */
    uint8_t key_note[NKEYS];             /* what each held key plays, 0 nothing */
    uint8_t key_vel[NKEYS];
    int now;                             /* the chord the keys, the lights and the band are at */
    uint8_t page, help, quiet, all;      /* quiet: no music; all: every strip is drawn again */
    uint32_t sheet_top;                  /* the sheet's first row shown */
    uint8_t sheet_follow;
    uint32_t t_line;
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

static void key_text(int k, char *t)
{
    t[0] = 0;
    if (k < 0)
        return;
    text_cat(t, root_name(k % 12));
    text_cat(t, k < 12 ? " major" : " minor");
}

/* a screen reader that starts listening (or asks) hears where it is and the chord */
static void speak(void)
{
    char t[96], w[16];
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        if (ui.now < DT_NC) {
            text_cat(t, "CHORD ");
            chord_name(ui.now, w);
            text_cat(t, w);
        } else {
            text_cat(t, "NO MUSIC");
        }
        if (dt.key_now >= 0) {
            text_cat(t, ". KEY ");
            key_text(dt.key_now, w);
            text_cat(t, w);
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* ------------------------------------------------------- playing along --- */
static const uint8_t WHITE_AT[NKEYS] = {0, 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 7, 7, 8, 8, 9, 9, 10, 11, 11, 12, 12, 13, 14, 14, 15};
static const uint32_t BLACKS = 1u << 1 | 1u << 3 | 1u << 5 | 1u << 8 | 1u << 10 | 1u << 13 | 1u << 15 | 1u << 17 | 1u << 20
                               | 1u << 22 | 1u << 25;

/* the note of key k. MAGIC: the white keys are the chord's notes and one that colours it, upwards from C3; the black
 * keys its plain notes from C2. With no chord yet, the key's (or C's) pentatonic */
static int32_t key_note(uint32_t k)
{
    int32_t i, n, left;
    uint32_t m = chord_mask(ui.now), b;
    if (!set.magic_keys)
        return 53 + (int32_t)k + 12 * set.octave;
    if (!m) {
        int32_t t = dt.key_now < 0 ? 0 : dt.key_now < 12 ? dt.key_now : dt.key_now + 3;
        m = 1u << pc(t) | 1u << pc(t + 2) | 1u << pc(t + 4) | 1u << pc(t + 7) | 1u << pc(t + 9);
    } else if (!(BLACKS >> k & 1u) && QLEN[ui.now / 12] == 3u) {   /* the ninth when the key has it, else the fourth */
        int32_t t = dt.key_now < 0 ? ui.now % 12 : dt.key_now < 12 ? dt.key_now : dt.key_now + 3;
        m |= 1u << pc(ui.now + (0xAB5u >> pc(ui.now + 2 - t) & 1u ? 2 : 5));
    }
    if (BLACKS >> k & 1u) {
        for (left = 0, b = 0; b < k; b++)
            left += (int32_t)(BLACKS >> b & 1u);
        n = 36;
    } else {
        left = WHITE_AT[k];
        n = 48;
    }
    for (i = n + 12 * set.octave;; i++)
        if (m >> pc(i) & 1u && left-- == 0)
            return i > 108 ? 108 : i;
}

static void band_play(void)              /* BAND (and the replay): the chord in close position, its root below */
{
    static uint8_t on;
    int s = ui.now, i;
    if (on)
        play(SRC_BAND, 0, 127, 0);
    on = 0;
    if (s >= DT_NC || (!set.band && rp < 0))
        return;
    play(SRC_BAND, 1, 36 + s % 12, 88);
    for (i = 0; i < QLEN[s / 12]; i++)
        play(SRC_BAND, 1, 55 + pc(s % 12 + QIV[s / 12][i] - 55), 66);
    on = 1;
}

static void follow(void)                 /* the chord changed: the band, and MAGIC keys that are held, go along */
{
    int s = now_chord();
    uint32_t k;
    if (s == ui.now)
        return;
    ui.now = s;
    band_play();
    if (!set.magic_keys)
        return;
    for (k = 0; k < NKEYS; k++) {
        int32_t n;
        if (!ui.key_note[k] || (n = key_note(k)) == ui.key_note[k])
            continue;
        play(SRC_KEYS, 0, ui.key_note[k], 0);
        play(SRC_KEYS, 1, n, ui.key_vel[k] * 3u / 4u);
        ui.key_note[k] = (uint8_t)n;
    }
}

static void keys_off(void)
{
    uint32_t k;
    play(SRC_KEYS, 0, 127, 0);
    for (k = 0; k < NKEYS; k++)
        ui.key_note[k] = 0;
}

static void replay_stop(void)
{
    if (rp < 0)
        return;
    rp = -1;
    follow();
    band_play();
}

static void replay(void)                 /* the next chord of the sheet, when it is time */
{
    if (rp < 0)
        return;
    if (!ui.quiet) {                     /* the phone plays again */
        replay_stop();
        return;
    }
    if ((int32_t)(plat_ms() - rp_until) < 0)
        return;
    if (rp + 1 >= (int32_t)sheet.n) {
        replay_stop();
        return;
    }
    rp++;
    rp_until += sheet.e[rp].len * 10u;
    if (sheet.e[rp].s == ui.now)         /* (the same chord after a silence: struck again) */
        band_play();
}

/* ------------------------------------------------------------- controls --- */
static void level_set(uint8_t *v, int32_t d, const char *name)
{
    char t[8];
    *v = (uint8_t)clamp(*v + d, 0, 10);
    int_text(*v, t);
    set_dirty = 1;
    app_say(name, t);
}

static void page_to(uint32_t p)
{
    ui.page = (uint8_t)p;
    ui.all = 1;
    ui.sheet_follow = 1;
}

static void press(uint32_t b)
{
    switch (b) {
    case B_HOME:
        page_to(PG_LIVE);
        break;
    case B_EDIT:
        page_to(ui.page == PG_SHEET ? PG_LIVE : PG_SHEET);
        break;
    case B_LFO:
        page_to(ui.page == PG_EAR ? PG_LIVE : PG_EAR);
        break;
    case B_FX:
        if (ui.page == PG_HELP && ui.help == 0u) {
            ui.help = 1;
            ui.all = 1;
        } else {
            ui.help = 0;
            page_to(ui.page == PG_HELP ? PG_LIVE : PG_HELP);
        }
        break;
    case B_SEQ:
        keys_off();
        set.magic_keys ^= 1u;
        set_dirty = 1;
        app_say("KEYS", set.magic_keys ? "MAGIC" : "PIANO");
        break;
    case B_ARP:
        set.band ^= 1u;
        set_dirty = 1;
        band_play();
        app_say("BAND", set.band ? "ON" : "OFF");
        break;
    case B_PLAY:
        if (rp >= 0) {
            replay_stop();
        } else if (demo_on) {
            demo_on = 0;
            app_say("DEMO", "OFF");
        } else if (!ui.quiet) {
            app_say("MUSIC IS PLAYING", "");
        } else if (ui.page == PG_SHEET && sheet.n) {
            rp = 0;
            rp_until = plat_ms() + sheet.e[0].len * 10u;
            app_say("REPLAY", "");
        } else {
            demo_on = 1;
            dt_reset();
            if (!sheet.n || sheet_demo)
                sheet_new();
            app_say("DEMO", "ON");
        }
        break;
    case B_REC:
        replay_stop();
        sheet_new();
        ui.all = 1;
        app_say("NEW SHEET", "");
        break;
    case B_SAVE:
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0
            && (!sheet.n || sheet_demo || plat_store_save(OBJ_SHEET, &sheet, sizeof sheet) == 0)) {
            set_dirty = 0;
            app_say("SAVED", sheet.n && !sheet_demo ? "WITH SHEET" : "");
        } else {
            app_say("SAVE", "FAILED");
        }
        break;
    case B_OCTDN:
    case B_OCTUP: {
        char t[8];
        keys_off();
        set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -1, 2);
        set_dirty = 1;
        int_text(set.octave, t);
        app_say("OCTAVE", t);
        break;
    }
    default:
        app_say("FX", "SHOWS THE BUTTONS");
    }
}

static void turn(uint32_t e, int32_t d)
{
    switch (e) {
    case EN_SELECT:
        if (ui.page == PG_SHEET) {
            int32_t rows = (int32_t)(sheet.n + 3u) / 4, top = clamp((int32_t)ui.sheet_top + d, 0, rows > 6 ? rows - 6 : 0);
            ui.sheet_top = (uint32_t)top;
            ui.sheet_follow = top + 6 >= rows;
            ui.all = 1;
        } else if (ui.page == PG_HELP) {
            ui.help = d > 0;
            ui.all = 1;
        }
        break;
    case EN_ALGO:
        if ((d > 0) != set.magic_keys)
            press(B_SEQ);
        break;
    case EN_PRESET:
        set.sound = (uint8_t)(((int32_t)set.sound + (d > 0 ? 1 : NSND - 1)) % NSND);
        set_dirty = 1;
        app_say("SOUND", SND_NAME[set.sound]);
        break;
    case EN_K1:
        set.ahead = (uint8_t)clamp(set.ahead + (d > 0 ? 1 : -1), 0, AHEAD_ON);
        set_dirty = 1;
        app_say("LOOK AHEAD", AHEAD_NAME[set.ahead]);
        break;
    case EN_K2:
        level_set(&set.song, d, "MUSIC");
        break;
    case EN_K3:
        level_set(&set.keys, d, "KEYS");
        break;
    case EN_K4:
        set.simple = d < 0;
        dt.simple = set.simple;
        set_dirty = 1;
        app_say("CHORDS", set.simple ? "MAJOR + MINOR" : "ALL");
        break;
    default:
        break;
    }
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, white = 0, dim = 0, mid = 0, m = chord_mask(ui.now), b;
    int32_t e;
    hear();
    follow();
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            int32_t n = key_note(k);
            ui.key_vel[k] = (uint8_t)touch_vel(k);
            ui.key_note[k] = (uint8_t)n;
            play(SRC_KEYS, 1, n, ui.key_vel[k]);
        } else if (!(keys & bit) && (ui.keys & bit) && ui.key_note[k]) {
            play(SRC_KEYS, 0, ui.key_note[k], 0);
            ui.key_note[k] = 0;
        }
    }
    while (midi_r != midi_w) {           /* a keyboard on MIDI plays as it is */
        uint32_t c = midi_buf[midi_r % 32u], n = c & 0x7Fu;
        midi_r = midi_r + 1u;
        if (n == 127u)
            continue;
        play(SRC_MIDI, c >> 8 != 0u, (int32_t)n, c >> 8);
        ui.midi[n / 32u] = (ui.midi[n / 32u] & ~(1u << n % 32u)) | (uint32_t)(c >> 8 != 0u) << n % 32u;
    }
    for (k = 0; k < NB; k++)
        if ((btn >> k & 1u) && !(ui.btn >> k & 1u))
            press(k);
    for (k = 0; k < NE; k++)
        if ((e = plat_enc((int)k)) != 0)
            turn(k, e);
    ui.keys = keys;
    ui.btn = btn;
    /* the lights: the chord's notes on the keys, the root brighter; MAGIC: every key is right */
    for (k = 0; k < NKEYS; k++) {
        int32_t p = pc(53 + (int32_t)k);
        if (set.magic_keys)
            white |= !(BLACKS >> k & 1u) ? 1u << k : 0u;
        else if (m >> p & 1u)
            *(p == ui.now % 12 ? &mid : &dim) |= 1u << k;
    }
    b = btn | (set_dirty ? 1u << B_SAVE : 0u) | (set.band ? 1u << B_ARP : 0u) | (set.magic_keys ? 1u << B_SEQ : 0u)
        | (ui.page == PG_SHEET ? 1u << B_EDIT : ui.page == PG_EAR ? 1u << B_LFO : ui.page == PG_HELP ? 1u << B_FX : 0u);
    if (demo_on || rp >= 0)
        b |= LED_PLAY_GREEN;
    plat_lights(b, keys, (1u << NB) - 1u, dim | white, 2);
    plat_lights_mid(0, mid);
}

void app_input_only(void) { input(); }

/* -------------------------------------------------------------- drawing --- */
/* text in font f enlarged sc / 256 times, smooth: the glyph's coverage interpolated, then its edge made as steep as a
 * glyph's of that size; returns the end x */
static int32_t text_big(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c, int32_t sc)
{
    const int32_t r = c >> 11, g = c >> 5 & 63, b = c & 31;
    for (; *s; s++) {
        uint32_t gi = glyph(f, (uint8_t)*s);
        const uint8_t *gd = f->data + f->off[gi];
        const int32_t w = f->bw[gi], h = f->h, bpr = (w + 1) / 2, ow = w * sc >> 8, oh = h * sc >> 8;
        int32_t i, j;
        for (j = 0; j < oh; j++) {
            const int32_t v = ((2 * j + 1) << 15) / sc - 128, v0 = v >> 8, fy = v & 255;   /* the source row, 8 bits of it */
            const int32_t py = y + j;
            if (py < 0 || py >= (int32_t)cv_h)
                continue;
            for (i = 0; i < ow; i++) {
                const int32_t u = ((2 * i + 1) << 15) / sc - 128, u0 = u >> 8, fx = u & 255;
                const int32_t px = x - (f->pad * sc >> 8) + i;
                int32_t a = 0, k;
                if (px < 0 || px >= (int32_t)cv_w)
                    continue;
                for (k = 0; k < 4; k++) {
                    const int32_t cx = u0 + (k & 1), cy = v0 + (k >> 1);
                    if (cx >= 0 && cx < w && cy >= 0 && cy < h) {
                        const int32_t t = gd[cy * bpr + cx / 2];
                        a += (cx & 1 ? t & 15 : t >> 4) * (k & 1 ? fx : 256 - fx) * (k >> 1 ? fy : 256 - fy);
                    }
                }
                a = clamp((((a >> 8) - 1920) * sc >> 8) + 1920, 0, 3840) >> 4;     /* 0 .. 240 */
                if (a > 0) {
                    uint16_t *p = &cv_px[py * (int32_t)cv_w + px];
                    const int32_t o = swap16(*p), n = 240 - a;
                    *p = swap16((uint32_t)((r * a + (o >> 11) * n) / 240) << 11
                                | (uint32_t)((g * a + (o >> 5 & 63) * n) / 240) << 5
                                | (uint32_t)((b * a + (o & 31) * n) / 240));
                }
            }
        }
        x += f->adv[gi] * sc >> 8;
    }
    return x;
}

static void text_mid(int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text((240 - text_w(f, s)) / 2, y, f, s, c);
}

static uint16_t rgb_mix(uint16_t c, uint32_t q)      /* c darkened: q / 16 of it */
{
    return (uint16_t)(((c >> 11) * q >> 4) << 11 | ((c >> 5 & 63u) * q >> 4) << 5 | ((c & 31u) * q >> 4));
}

static void draw_header(void)            /* 240 x 26: the key, and what is on; or a message */
{
    char t[24];
    int32_t x;
    cv_begin(240, 26, C_BLACK);
    if (ui.msg_until) {
        x = cv_text(8, 4, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_HI);
    } else {
        if (dt.key_now >= 0 && !(ui.quiet && rp < 0)) {
            x = cv_text(8, 7, &FONT_XS, "KEY", C_GRAY);
            key_text(dt.key_now, t);
            cv_text(x + 6, 4, &FONT_B, t, C_WHITE);
        } else {
            cv_text(8, 4, &FONT_B, "CHorder", C_WHITE);
        }
        x = 232;
        if (rp >= 0 || demo_on) {
            const char *s = demo_on ? "DEMO" : "REPLAY";
            x -= text_w(&FONT_XS, s);
            cv_text(x, 7, &FONT_XS, s, C_HI);
            x -= 8;
        }
        if (set.band) {
            x -= text_w(&FONT_XS, "BAND");
            cv_text(x, 7, &FONT_XS, "BAND", C_GRAY);
            x -= 8;
        }
        if (set.magic_keys)
            cv_text(x - text_w(&FONT_XS, "MAGIC"), 7, &FONT_XS, "MAGIC", C_GRAY);
    }
    cv_blit(0, 0);
}

/* the chord the held keys make, when they are exactly one: DT_NC none */
static int played_chord(void)
{
    uint32_t m = 0, k;
    int s;
    for (k = 0; k < NKEYS; k++)
        if (ui.key_note[k])
            m |= 1u << ui.key_note[k] % 12u;
    for (k = 0; k < 128u; k++)
        if (ui.midi[k / 32u] >> k % 32u & 1u)
            m |= 1u << k % 12u;
    for (s = 0; s < DT_NC; s++)
        if (chord_mask(s) == m)
            return s;
    return DT_NC;
}

static void draw_chord(int s)            /* 240 x 82 at 26: the chord, and its degree in the key */
{
    char t[12];
    cv_begin(240, 82, C_BLACK);
    if (s < DT_NC) {
        const char *root = root_name(s % 12), *suf = SUFFIX[s / 12];
        const uint16_t c = root_rgb(s);
        const int32_t big = 700, small = 330;
        int32_t w = (text_w(&FONT_L, root) * big + text_w(&FONT_L, suf) * small) >> 8, x = (240 - w) / 2;
        x = text_big(x, -4, &FONT_L, root, c, big);
        text_big(x + 2, 30, &FONT_L, suf, C_WHITE, small);
        chord_roman(s, t);
        cv_text(232 - text_w(&FONT_S, t), 0, &FONT_S, t, C_GRAY);
    } else if (ui.quiet) {
        plat_usb_audio_stats_t st;
        plat_usb_audio_stats(&st);
        text_mid(4, &FONT_B, st.out_alt ? "Phone connected" : "Connect your phone with USB-C", C_WHITE);
        text_mid(26, &FONT_S, "and play some music", C_WHITE);
        text_mid(56, &FONT_XS, "PLAY  demo     FX  help", C_GRAY);
    } else {
        text_mid(28, &FONT_S, seg_n ? "no chord" : "listening ...", C_GRAY);
    }
    cv_blit(0, 26);
}

static void draw_next(int s, uint32_t ms)    /* 240 x 22 at 108: the next chord, and how soon */
{
    char t[12];
    cv_begin(240, 22, C_BLACK);
    if (s < DT_NC) {
        int32_t w = (int32_t)(ms > 900u ? 900u : ms) * 110 / 900, x;
        chord_name(s, t);
        x = cv_text(8, 5, &FONT_XS, "NEXT", C_GRAY);
        cv_text(x + 8, 2, &FONT_B, t, root_rgb(s));
        cv_rect(122, 9, 110, 4, C_LINE);
        cv_rect(122, 9, w, 4, root_rgb(s));
    }
    cv_blit(0, 108);
}

static void draw_keys(int s)             /* 240 x 50 at 132: the FM-1's keys, the chord's notes in its colour */
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    const uint32_t m = chord_mask(s);
    uint32_t i;
    cv_begin(240, 50, C_BLACK);
    for (i = 0; i < 27u; i++) {
        const int black = i >= 16u;
        const uint32_t k = black ? BK[i - 16u] : WK[i];
        const int32_t p = pc(53 + (int32_t)k), x = black ? WHITE_AT[k] * 15 + 10 : (int32_t)i * 15, w = black ? 10 : 14,
                      h = black ? 28 : 46;
        uint16_t c = black ? RGB(20, 20, 24) : RGB(104, 104, 112);
        if (m >> p & 1u)
            c = p == s % 12 ? root_rgb(s) : rgb_mix(root_rgb(s), 10);
        if (black)
            cv_rect(x - 1, 0, w + 2, h + 1, C_BLACK);
        cv_rect(x, 0, w, h, c);
        if (ui.keys >> k & 1u)
            cv_rect(x + 2, h - 10, w - 4, 8, C_WHITE);
        if (m >> p & 1u && !black) {
            const char *n = root_name(p);
            cv_text(x + (w - text_w(&FONT_XS, n)) / 2, 30, &FONT_XS, n, C_BLACK);
        }
    }
    cv_blit(0, 132);
}

#define LINE_X 188                       /* the timeline: now */
#define LINE_PX 48                       /* pixels a second */
static void draw_line(void)              /* 240 x 54 at 186: the chords going by, now at the white line */
{
    char t[12];
    const uint32_t now = heard();
    uint32_t i;
    cv_begin(240, 54, C_BLACK);
    if (rp >= 0) {                       /* the sheet's, around the chord it is at */
        int32_t x = LINE_X + (int32_t)(rp_until - plat_ms()) * LINE_PX / 1000, k;
        for (k = rp; k >= 0 && x > 0; k--) {
            const int32_t w = sheet.e[k].len * LINE_PX / 100;
            cv_rect(x - w, 10, w - 1, 34, rgb_mix(root_rgb(sheet.e[k].s), k == rp ? 16 : 9));
            chord_name(sheet.e[k].s, t);
            if (w > text_w(&FONT_B, t) + 4)
                cv_text(x - w + 4, 17, &FONT_B, t, C_BLACK);
            x -= w;
        }
        x = LINE_X + (int32_t)(rp_until - plat_ms()) * LINE_PX / 1000;
        for (k = rp + 1; k < (int32_t)sheet.n && x < 240; k++) {
            const int32_t w = sheet.e[k].len * LINE_PX / 100;
            cv_rect(x, 10, w - 1, 34, root_rgb(sheet.e[k].s));
            chord_name(sheet.e[k].s, t);
            cv_text(x + 4, 17, &FONT_B, t, C_BLACK);
            x += w;
        }
    } else {
        int32_t end = LINE_X + (int32_t)(front - now) / (int32_t)(FS / LINE_PX);
        for (i = 0; i < NSEG && i < seg_n && end > 0; i++) {
            const uint32_t k = (seg_n - 1u - i) % NSEG;
            int32_t x = LINE_X + (int32_t)(seg[k].at - now) / (int32_t)(FS / LINE_PX);
            if (end - x > 1 && seg[k].s < DT_NC) {
                cv_rect(x, 10, end - x - 1, 34, rgb_mix(root_rgb(seg[k].s), end <= LINE_X ? 9 : 16));
                chord_name(seg[k].s, t);
                if (end - x > text_w(&FONT_B, t) + 4)
                    cv_text(x + 4, 17, &FONT_B, t, C_BLACK);
            }
            end = x;
        }
    }
    cv_rect(LINE_X - 1, 4, 2, 46, C_WHITE);
    cv_blit(0, 186);
}

#define ROWS 6u
static void draw_sheet(void)             /* the page under the header: four chords a row */
{
    char t[16];
    const uint32_t rows = (sheet.n + 3u) / 4u, at = rp >= 0 ? (uint32_t)rp : sheet_open ? sheet.n - 1u : SHEET_MAX;
    uint32_t r, i;
    if (ui.sheet_follow)
        ui.sheet_top = rp >= 0 ? ((uint32_t)rp / 4u >= ROWS / 2u ? (uint32_t)rp / 4u - ROWS / 2u : 0u)
                               : rows > ROWS ? rows - ROWS : 0u;
    for (r = 0; r < ROWS; r++) {
        cv_begin(240, 32, C_BLACK);
        for (i = 0; i < 4u; i++) {
            const uint32_t k = (ui.sheet_top + r) * 4u + i;
            const int32_t x = (int32_t)i * 60 + 2;
            if (k >= sheet.n)
                continue;
            cv_rect(x, 2, 56, 28, k == at ? root_rgb(sheet.e[k].s) : rgb_mix(root_rgb(sheet.e[k].s), 4));
            chord_name(sheet.e[k].s, t);
            cv_text(x + (56 - text_w(&FONT_B, t)) / 2, 5, &FONT_B, t, k == at ? C_BLACK : root_rgb(sheet.e[k].s));
            cv_rect(x, 28, clamp(sheet.e[k].len * 14 / 100, 2, 56), 2, root_rgb(sheet.e[k].s));   /* 4 s: the whole width */
        }
        if (!sheet.n && r == 2u)
            text_mid(6, &FONT_S, "The chords you hear", C_GRAY);
        if (!sheet.n && r == 3u)
            text_mid(4, &FONT_S, "are written down here", C_GRAY);
        cv_blit(0, 26u + r * 32u);
    }
    cv_begin(240, 22, C_BLACK);
    cv_text(8, 4, &FONT_XS, "PLAY replay    REC new    SAVE keep", C_GRAY);
    int_text(sheet.n, t);
    cv_text(232 - text_w(&FONT_XS, t), 4, &FONT_XS, t, C_GRAY);
    cv_blit(0, 218);
}

static void draw_ear(void)               /* what the ear hears: each note's strength, the bass, the tuning */
{
    char t[16];
    const uint32_t m = chord_mask(seg_n ? seg[(seg_n - 1u) % NSEG].s : DT_NC);
    int32_t i, cents = (int32_t)(dt.tune * 100.0f + (dt.tune < 0.0f ? -0.5f : 0.5f));
    cv_begin(240, 104, C_BLACK);
    for (i = 0; i < 12; i++) {
        int32_t h = (int32_t)(dt.chroma[i] * 96.0f);
        cv_rect(4 + i * 20, 104 - h, 14, h, m >> i & 1u ? root_rgb((int)i) : C_DIM);
    }
    cv_blit(0, 26);
    cv_begin(240, 60, C_BLACK);
    for (i = 0; i < 12; i++) {
        const char *n = root_name(i);
        int32_t h = (int32_t)(dt.bass[i] * 30.0f);
        cv_text(11 + i * 20 - text_w(&FONT_XS, n) / 2, 4, &FONT_XS, n, m >> i & 1u ? C_WHITE : C_GRAY);
        cv_rect(4 + i * 20, 24, 14, h, m >> i & 1u ? rgb_mix(root_rgb((int)i), 10) : C_LINE);
    }
    cv_blit(0, 130);
    cv_begin(240, 50, C_BLACK);
    i = cv_text(8, 6, &FONT_XS, "TUNING", C_GRAY);
    t[0] = 0;
    if (cents >= 0)
        text_cat(t, "+");
    int_text(cents, t + (cents >= 0));
    text_cat(t, " cents");
    cv_text(i + 8, 3, &FONT_S, t, C_WHITE);
    i = cv_text(8, 28, &FONT_XS, "SURE", C_GRAY);
    cv_rect(i + 8, 33, 80, 4, C_LINE);
    cv_rect(i + 8, 33, (int32_t)(dt.margin * 80.0f), 4, C_HI);
    i = cv_text(140, 28, &FONT_XS, "TONE", C_GRAY);
    cv_rect(i + 8, 33, 60, 4, C_LINE);
    cv_rect(i + 8, 33, (int32_t)(dt.tonal * 60.0f), 4, C_HI);
    cv_blit(0, 190);
}

static void draw_help(void)
{
    static const char *const H[2][10][2] = {
        {{"HOME", "the chords, live"}, {"EDIT", "the chord sheet"}, {"LFO", "what the FM-1 hears"},
         {"PLAY", "demo; on the sheet: replay"}, {"SEQ", "MAGIC keys: always right"}, {"ARP", "BAND: plays the chords"},
         {"REC", "start a new sheet"}, {"SAVE", "keep sheet and settings"}, {"OCT", "octave of the keys"},
         {"FX", "next page"}},
        {{"SELECT", "scroll the sheet"}, {"ALGO", "keys: PIANO or MAGIC"}, {"PRESET", "sound of the keys"},
         {"K1", "look ahead: OFF, IN SYNC, ON"}, {"K2", "level of the music"}, {"K3", "level of keys and band"},
         {"K4", "major + minor, or all chords"}, {"", ""}, {"", ""}, {"FX", "back"}}};
    uint32_t i, k;
    for (k = 0; k < 2u; k++) {
        cv_begin(240, 104, C_BLACK);
        for (i = 0; i < 5u; i++) {
            cv_text(8, 4 + (int32_t)i * 20, &FONT_XS, H[ui.help][5u * k + i][0], C_HI);
            cv_text(62, 2 + (int32_t)i * 20, &FONT_S, H[ui.help][5u * k + i][1], C_WHITE);
        }
        cv_blit(0, 28u + k * 104u);
    }
}

void app_init(void)
{
    uint32_t i;
    for (i = 0; i <= 1024u; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / 1024.0f);
    settings_load();
    if (plat_store_load(OBJ_SHEET, &sheet, sizeof sheet) != (int)sizeof sheet || sheet.magic != SHEET_MAGIC
        || sheet.n > SHEET_MAX)
        sheet_new();
    for (i = 0; i < sheet.n; i++)
        if (sheet.e[i].s >= DT_NC)
            sheet_new();
    dt_init();
    dt.simple = set.simple;
    if (sheet.n && sheet.key >= 0 && sheet.key < 24)
        dt.key_now = sheet.key;          /* (its chords are spelled as they were) */
    dl_now = DL_WAIT[set.ahead];
    ui.now = DT_NC;
    plat_usb_audio_route(1);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    page_to(PG_LIVE);
    ui.quiet = 1;
}

/* no phone's music for a while (and the delay line played out), no demo */
static void quiet_check(void)
{
    const uint32_t gone = clk - usb_heard;
    const uint8_t was = ui.quiet;
    if (demo_on && usb_any && gone < FS / 4u)
        demo_on = 0;                     /* the phone plays: the demo gives way */
    ui.quiet = !demo_on && (!usb_any || gone > FS * 3u);
    if (usb_any && gone > FS * 60u)
        usb_any = 0;                     /* (long before clk wraps round to it) */
    if (was && !ui.quiet && rp < 0)
        dt_reset();                      /* another song, it may be: its own key and tuning */
}

void app_frame(void)
{
    static uint32_t was_head, was_chord, was_next, was_keys, was_held, was_sheet;
    uint32_t now = plat_ms(), ms = 0, h, st;
    int nx, shown;
    hush = 0;
    input();
    quiet_check();
    replay();
    follow();
    speak();
    if (ui.msg_until && (int32_t)(now - ui.msg_until) >= 0)
        ui.msg_until = 0;
    if (ui.all)
        lcd_fill(0, 26, 240, 214, C_BLACK);
    h = (uint32_t)(dt.key_now + 1) | (uint32_t)set.band << 5 | (uint32_t)set.magic_keys << 6 | (uint32_t)demo_on << 7
        | (uint32_t)(rp >= 0) << 8 | (uint32_t)ui.quiet << 9 | ui.msg_until << 10;
    if (h != was_head || ui.all) {
        was_head = h;
        draw_header();
    }
    if (ui.page == PG_LIVE) {
        plat_usb_audio_stats_t us;
        plat_usb_audio_stats(&us);
        shown = ui.now;
        if (shown == DT_NC && ui.quiet)  /* nothing plays: the chord on the keys, named */
            shown = played_chord();
        st = (uint32_t)shown | (uint32_t)(dt.key_now + 1) << 8 | (uint32_t)ui.quiet << 16 | (uint32_t)(us.out_alt != 0) << 17
             | (uint32_t)(seg_n != 0u) << 18;
        if (st != was_chord || ui.all) {
            was_chord = st;
            draw_chord(shown);
        }
        nx = next_chord(&ms);
        st = nx == DT_NC ? (uint32_t)nx : (uint32_t)nx | (ms / 16u + 1u) << 8;
        if (st != was_next || ui.all) {
            was_next = st;
            draw_next(nx, ms);
        }
        st = (uint32_t)shown << 5 | (uint32_t)(dt.key_now + 1);
        if (st != was_keys || ui.all || ui.keys != was_held) {
            was_keys = st;
            was_held = ui.keys;
            draw_keys(shown);
        }
        if (ui.all || ((!ui.quiet || rp >= 0) && now - ui.t_line >= 40u)) {
            ui.t_line = now;
            draw_line();
        }
    } else if (ui.page == PG_SHEET) {
        st = sheet.n | (uint32_t)(rp + 1) << 8 | (uint32_t)sheet_open << 16 | (uint32_t)(dt.key_now + 1) << 17
             | (sheet_open ? sheet.e[sheet.n - 1u].len / 30u : 0u) << 22;
        if (st != was_sheet || ui.all) {
            was_sheet = st;
            draw_sheet();
        }
    } else if (ui.page == PG_EAR) {
        if (ui.all || now - ui.t_line >= 60u) {
            ui.t_line = now;
            draw_ear();
        }
    } else if (ui.all) {
        draw_help();
    }
    ui.all = 0;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    uint32_t ms = 0, i;
    if (!strcmp(what, "chord"))          /* quality * 12 + root (detect.h); 84 none */
        *got = ui.now;
    else if (!strcmp(what, "next"))
        *got = next_chord(&ms);
    else if (!strcmp(what, "key"))
        *got = dt.key_now;
    else if (!strcmp(what, "quiet"))
        *got = ui.quiet;
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "sheet"))
        *got = sheet.n;
    else if (!strcmp(what, "replay"))
        *got = rp;
    else if (!strcmp(what, "demo"))
        *got = demo_on;
    else if (!strcmp(what, "ahead"))
        *got = set.ahead;
    else if (!strcmp(what, "wait"))      /* the delay line's, in blocks */
        *got = dl_now;
    else if (!strncmp(what, "sheet_", 6))
        *got = sheet.e[(uint32_t)atoi(what + 6) % SHEET_MAX].s;
    else if (!strncmp(what, "note_", 5)) /* what key N plays, 0 nothing */
        *got = ui.key_note[(uint32_t)atoi(what + 5) % NKEYS];
    else if (!strcmp(what, "voices"))
        for (*got = 0, i = 0; i < NV; i++)
            *got += vo[i].on && vo[i].held && vo[i].src != SRC_DEMO;   /* (the demo is music, not playing) */
    else
        return 0;
    return 1;
}
#endif
