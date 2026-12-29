/* SPDX-License-Identifier: MPL-2.0 */
/* The band (its sounds after BEATIT's groove.h) and what it plays. The main loop sets gv: tempo, layers, light, the drop,
 * the motor; the render plays and composes as it goes: every 16 bars other chords, bass, arpeggio and melody, so that a
 * long road is not one loop. Layers come and go on the bar line.
 *   level 0  pad, a soft pulse                 3  + snare, the whole bass line
 *         1  + the bass's roots, half a kick   4  + arpeggio
 *         2  + kick and hats                   5  + melody, open hats */
#include "fastmath.h"

#define RATE 44100.0f
#define NLEVEL 6u
#define REST (-99)
#define __ REST

typedef struct {
    const char *name;
    float slow, fast;                    /* the tempo standing still, and at full speed */
    uint8_t major;                       /* the scale */
    uint8_t prog[4];                     /* the chord rounds it may take */
    uint16_t kick, soft, snare, hat, open;       /* steps (bit 0: the first); soft: level 1's kick */
    int8_t bass[3][16];                  /* semitones from the chord's root */
    uint16_t arp_on[3];                  /* the arpeggio's steps */
    float bright, pump, ring, bite, swing;       /* the filters; the ducking; the arp's decay and edge; late sixteenths */
} style_t;
static const style_t STYLE[] = {
    {"NIGHT DRIVE", 84, 112, 0, {0, 1, 2, 4}, 0x0101, 0x0001, 0x1010, 0x5555, 0x4040,
     {{0, __, 0, __, 0, __, 0, __, 0, __, 0, __, 0, __, 12, __},
      {0, __, 0, 0, __, 0, 0, __, 0, __, 0, 0, __, 0, 12, 7},
      {0, __, 12, __, 0, __, 12, __, 0, __, 12, __, 0, __, 7, 10}},
     {0xFFFF, 0x7777, 0xDB6D}, 0.7f, 0.45f, 0.99988f, 0.7f, 0.0f},
    {"AUTOBAHN", 96, 138, 1, {6, 7, 8, 9}, 0x0505, 0x0101, 0x1010, 0x5555, 0x0000,
     {{0, __, 0, __, 0, __, 0, __, 0, __, 0, __, 0, __, 0, __},
      {0, __, 12, __, 0, __, 12, __, 0, __, 12, __, 0, __, 12, __},
      {0, __, 0, __, 7, __, 0, __, 0, __, 0, __, 7, __, 10, __}},
     {0x5555, 0x5D5D, 0xFFFF}, 0.9f, 0.2f, 0.99984f, 0.5f, 0.0f},
    {"ELECTRIC", 108, 134, 0, {2, 3, 5, 0}, 0x1111, 0x0101, 0x1010, 0xDDDD, 0x4444,
     {{__, 0, 0, __, __, 0, 0, __, __, 0, 0, __, __, 0, 12, __},
      {__, __, 0, __, __, __, 0, __, __, __, 0, __, __, 0, 0, 3},
      {__, 0, __, 0, __, 0, __, 0, __, 0, __, 0, __, 0, 7, 10}},
     {0x9249, 0xB6DB, 0x5252}, 1.0f, 0.75f, 0.99975f, 1.1f, 0.0f},
    {"COAST", 72, 102, 1, {10, 11, 7, 10}, 0x0421, 0x0001, 0x1010, 0x5555, 0x4000,
     {{0, __, __, __, __, 0, __, 0, __, __, 0, __, __, __, 7, __},
      {0, __, __, 0, __, __, 12, __, __, __, 0, __, __, 7, __, __},
      {0, __, __, __, 7, __, __, 0, __, __, 12, __, __, __, 7, __}},
     {0x4925, 0x2491, 0x9494}, 0.5f, 0.3f, 0.99993f, 0.4f, 0.18f},
};
#define NSTYLE (sizeof STYLE / sizeof STYLE[0])
/* chord rounds, two bars a chord: semitones from the tonic; minor or major */
static const struct { int8_t at[4]; uint8_t minor[4]; } PROG[] = {
    {{0, -4, 3, -2}, {1, 0, 0, 0}}, {{0, 5, -4, -5}, {1, 1, 0, 1}}, {{0, -2, -4, -2}, {1, 0, 0, 0}},
    {{0, 3, -2, 5}, {1, 0, 0, 0}}, {{-4, -2, 0, 0}, {0, 0, 1, 1}}, {{0, -5, -4, 5}, {1, 1, 0, 1}},
    {{0, 0, -2, 5}, {0, 0, 0, 0}}, {{0, 5, -3, 7}, {0, 0, 1, 0}}, {{0, 5, 0, -2}, {0, 0, 0, 0}},
    {{0, -3, 5, 7}, {0, 1, 0, 0}}, {{0, 4, 5, 7}, {0, 1, 0, 0}}, {{5, 7, -3, 0}, {0, 0, 1, 0}},
};

/* ------------------------------------------- the main loop's side (gv) --- */
static struct {
    volatile float bpm;
    volatile float heat;                 /* 0..1: the filters open with the power */
    volatile float mnote, mload;         /* the motor: its note (MIDI, any fraction), -1 giving back .. 1 full power */
    volatile uint8_t run, style, level;
    volatile uint8_t drop;               /* the car slows down: no drums, no bass, until it pulls again */
    volatile uint8_t back;               /* reverse gear */
    volatile int8_t tonic;               /* semitones from C, -5..6 */
    volatile uint8_t mix, motor;         /* the keys' level, the motor's, 0..10 */
    /* the render's: */
    volatile uint8_t at_level, at_drop;  /* what sounds now */
    volatile uint32_t steps;             /* sixteenths since the start */
    volatile uint32_t sect;              /* the section of 16 bars */
} gv;

/* ------------------------------------------------------------ the sounds --- */
static float SINT[1025];
static inline float tsin(float p)        /* p in [0, 1) */
{
    const float x = p * 1024.0f;
    const int i = (int)x;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * (x - (float)i);
}
static float pitch_inc(float n) { return 440.0f / RATE * fm_exp2f((n - 69.0f) / 12.0f); }
static float note_inc(int32_t n) { return pitch_inc((float)n); }

/* a saw without its worst aliasing (polyBLEP) */
static inline float saw(float ph, float inc)
{
    float s = 2.0f * ph - 1.0f, t;
    if (ph < inc) {
        t = ph / inc;
        s -= t + t - t * t - 1.0f;
    } else if (ph > 1.0f - inc) {
        t = (ph - 1.0f) / inc;
        s -= t * t + t + t + 1.0f;
    }
    return s;
}

static uint32_t gr_rng = 0x1234567u;
static inline uint32_t dice(void)
{
    gr_rng = gr_rng * 1664525u + 1013904223u;
    return gr_rng;
}
static inline float noise(void) { return (float)(int32_t)dice() * (1.0f / 2147483648.0f); }
static uint32_t pick(uint32_t n) { return (dice() >> 16) % n; }

/* plucks: two-operator FM; the arpeggio, the melody and the keys */
enum { SRC_BAND, SRC_KEYS };
#define NV 9u
typedef struct {
    float ph, inc, env, menv, vel, dec, mdec, mod;
    uint32_t age;
    uint8_t on, held, src, note;
} voice_t;
static voice_t vo[NV];
static uint32_t vo_age;

static void pluck(uint32_t src, int32_t note, float vel, float dec, float mod)
{
    /* the band has the first four voices, the keys the rest */
    const uint32_t lo = src == SRC_BAND ? 0u : 4u, hi = src == SRC_BAND ? 4u : NV;
    uint32_t i, best = lo;
    voice_t *v;
    for (i = lo; i < hi; i++) {
        if (!vo[i].on || (vo[i].note == note && src == SRC_KEYS)) {
            best = i;
            break;
        }
        if (vo[i].age < vo[best].age)
            best = i;
    }
    v = &vo[best];
    v->inc = note_inc(note);
    if (!v->on)
        v->env = 0.0f;                   /* (a stolen voice rises from where it is: no click) */
    v->menv = 1.0f;
    v->vel = vel;
    v->dec = dec;
    v->mdec = 0.9997f;
    v->mod = mod;
    v->src = (uint8_t)src;
    v->note = (uint8_t)note;
    v->held = 1;
    v->age = ++vo_age;
    v->on = 2;                           /* rising */
}

/* the keys, from the main loop */
#define QN 32u
static volatile uint32_t gq[QN], gq_w, gq_r;
static void key_play(int on, int32_t note, uint32_t vel)
{
    if (gq_w - gq_r >= QN)
        return;
    gq[gq_w % QN] = (uint32_t)on << 16 | vel << 8 | (uint32_t)note;
    gq_w = gq_w + 1u;
}

static struct {
    float togo;                          /* samples to the next sixteenth */
    float bpm;                           /* the tempo now, gliding to gv.bpm */
    uint32_t step;                       /* in the section: 0..255, two rounds of four chords */
    uint8_t level, style, was_run, drop;
    uint8_t prog, bassv, arpv, arpdir;   /* the section's choices */
    int8_t mel[2][16];                   /* its melody: a phrase and its answer, scale steps */
    float kph, kenv, kpit, kvel;         /* the kick */
    float senv, sph, slp;                /* the snare: noise and a tone */
    float henv, hdec, hlp;               /* the hats */
    float cenv, rise;                    /* a cymbal where something comes in; the wind in a drop */
    float bph, binc, bto, benv, blp, bbp, bgate;   /* the bass: a saw through a resonant filter, gliding */
    float pph[6], pinc[6], plp[2], plp2[2], pgain;    /* the pad: three notes, two saws each, left and right */
    float mph[2], minc, mgain, mlp, mlp2, msin;       /* the motor: two saws, or a sine when it gives back */
    float beep, beph;                    /* reversing */
    float duck, gain;
    uint32_t dw;                         /* the echo */
    float dlen, dfb;                     /* its length: what the tempo asks, and now */
    int32_t root;                        /* the chord now: its root's MIDI note (48..) */
    uint8_t minor;
} gr;
#define DLN 32768u
static int16_t dl[DLN] PLAT_POOL;

/* ------------------------------------------------------------ the music --- */
static const int8_t PENTA[2][5] = {{0, 3, 5, 7, 10}, {0, 2, 4, 7, 9}};
static int32_t scale_note(uint32_t major, int32_t i)     /* the i-th note of the pentatonic from the tonic, any i */
{
    int32_t o = 0;
    while (i < 0)
        i += 5, o -= 12;
    return o + 12 * (i / 5) + PENTA[major][i % 5];
}
static int32_t chord_note(int32_t i)     /* the chord's notes counted upwards */
{
    static const int8_t MIN[3] = {0, 3, 7}, MAJ[3] = {0, 4, 7};
    return gr.root + 12 * (i / 3) + (gr.minor ? MIN : MAJ)[i % 3];
}

static void kick(float v)
{
    gr.kph = 0.0f;
    gr.kenv = 1.0f;
    gr.kpit = 1.0f;
    gr.kvel = v;
    gr.duck = 1.0f - STYLE[gr.style].pump * v;
}

static void section(void)                /* sixteen new bars */
{
    static const uint16_t RHY[6] = {0x1249, 0x0491, 0x4911, 0x0109, 0x1129, 0x2225};
    const style_t *s = &STYLE[gr.style];
    uint32_t p, i;
    int32_t at = 5;
    gr.prog = s->prog[pick(4)];
    gr.bassv = (uint8_t)pick(3);
    gr.arpv = (uint8_t)pick(3);
    gr.arpdir = (uint8_t)pick(3);
    for (p = 0; p < 2u; p++) {
        const uint16_t r = RHY[pick(6)];
        if (p && pick(2))
            at = gr.mel[0][0];           /* an answer that begins as the phrase did */
        for (i = 0; i < 16u; i++) {
            gr.mel[p][i] = REST;
            if (!(r >> i & 1u))
                continue;
            at += (int32_t)pick(5) - 2;
            at = at < 3 ? 4 : at > 9 ? 8 : at;
            gr.mel[p][i] = (int8_t)at;
        }
    }
    gv.sect = gv.sect + 1u;
}

static void chord_now(void)
{
    const uint32_t c = gr.step / 32u % 4u;
    uint32_t i;
    gr.root = 48 + (int32_t)gv.tonic + PROG[gr.prog].at[c];
    gr.minor = PROG[gr.prog].minor[c];
    for (i = 0; i < 3u; i++) {           /* close together, round the C in the middle */
        int32_t n = chord_note((int32_t)i);
        while (n < 55)
            n += 12;
        while (n > 66)
            n -= 12;
        gr.pinc[2u * i] = note_inc(n) * 0.9975f;
        gr.pinc[2u * i + 1u] = note_inc(n) * 1.0025f;
    }
}

static void seq_step(void)               /* a sixteenth begins */
{
    const style_t *s;
    const uint32_t st = gr.step % 16u, bit = 1u << st, bar = gr.step / 16u;
    uint32_t lv, drums = 1, arps = 1;
    if (!st) {                           /* the bar line: layers and style change here */
        const uint32_t up = gv.level > gr.level, other = gv.style != gr.style;
        if (up && gr.level && gv.steps)
            gr.cenv = 0.5f;
        if (gr.level != gv.level && gv.steps)   /* a layer a bar, up or down: it builds, it does not jump */
            gr.level = (uint8_t)(up ? gr.level + 1u : gr.level - 1u);
        gr.style = gv.style;
        if (gr.step == 0u || other)
            section();
    }
    if (st % 4u == 0u && gr.drop != gv.drop) {   /* the drop: from the next beat on; back with a crash */
        gr.drop = gv.drop;
        if (!gr.drop) {
            gr.cenv = 1.0f;
            kick(1.0f);
        }
    }
    s = &STYLE[gr.style];
    lv = gr.level;
    gv.at_level = (uint8_t)lv;
    gv.at_drop = gr.drop;
    if (!st)
        chord_now();
    /* a road has its own bends: every fourth section breathes for four bars, every second one begins without arpeggio */
    if (gv.sect % 4u == 0u && bar < 4u && lv >= 3u) {
        drums = 0;
        if (bar == 3u && st >= 8u)
            gr.senv = 0.2f + 0.05f * (float)st;
    }
    if (gv.sect % 2u == 0u && bar < 8u)
        arps = lv >= 5u && bar >= 4u;
    if (gr.drop) {
        /* nothing below: the pad, the echo and the wind */
    } else if (lv == 0u) {
        if (st == 0u || st == 8u)
            kick(st ? 0.3f : 0.45f);
    } else {
        const uint16_t k = lv == 1u ? s->soft : s->kick;
        const int8_t b = lv >= 3u ? s->bass[gr.bassv][st] : (int8_t)(st == 0u || st == 6u || st == 10u ? 0 : REST);
        if (drums && (k & bit))
            kick(lv == 1u ? 0.7f : 1.0f);
        if (b != REST) {
            int32_t n = gr.root - 12 + b;
            while (n > 52)
                n -= 12;
            while (n < 33)
                n += 12;
            gr.bto = note_inc(n);
            gr.benv = 1.0f;
            gr.bgate = 1.0f;
        }
    }
    if (lv >= 2u && drums && !gr.drop && ((lv >= 5u ? s->hat | s->open : s->hat) & bit)) {
        const int open = lv >= 4u && (s->open & bit);
        gr.henv = (st % 4u == 2u ? 0.40f : 0.24f) + 0.04f * noise();
        gr.hdec = open ? 0.9996f : 0.9982f;
    }
    if (lv >= 3u && !gr.drop) {
        if (drums && (s->snare & bit))
            gr.senv = 1.0f;
        else if (gv.level > gr.level && st >= 12u)
            gr.senv = 0.3f + 0.12f * (float)(st - 12u);   /* a roll into the bar where a layer comes in */
    }
    if (((lv >= 4u && arps) || (gr.drop && lv >= 2u)) && (s->arp_on[gr.arpv] & bit)) {
        const uint32_t d = gv.back ? 1u : gr.arpdir, w = gr.step % 12u;
        const int32_t i = (int32_t)(d == 0u ? gr.step % 6u : d == 1u ? 5u - gr.step % 6u : w < 6u ? w : 11u - w);
        pluck(SRC_BAND, chord_note(i) + 12, st % 4u ? 0.25f : 0.34f, s->ring, s->bite);
    }
    if (lv >= 5u && !gr.drop && (bar % 8u < 2u || (bar % 8u >= 4u && bar % 8u < 6u))) {
        const int8_t n = gr.mel[bar % 2u][st];
        if (n != REST)
            pluck(SRC_BAND, 48 + (int32_t)gv.tonic + scale_note(s->major, n), 0.5f, 0.99994f, 1.2f);
    }
    if (gv.back && st % 8u == 0u)
        gr.beep = 1.0f;
    gr.step = (gr.step + 1u) % 256u;
    gv.steps = gv.steps + 1u;
}

static float gr_out[2u * APP_BLOCK];
static void gr_part(float *o, uint32_t n)    /* n frames with nothing beginning in between */
{
    const style_t *s = &STYLE[gr.style];
    const float heat = gv.heat;
    const float pc = fm_clampf((0.05f + 0.16f * heat) * s->bright * (gr.drop ? 0.6f : 1.0f), 0.01f, 0.3f);
    const float bf = fm_clampf((0.035f + 0.08f * heat) * s->bright, 0.02f, 0.2f);
    const float keys = (float)gv.mix * 0.1f;
    const float run = gv.run ? 1.0f : 0.0f;
    const float load = gv.mload, al = load < 0.0f ? -load : load;
    const float mg = run * (float)gv.motor * 0.1f * (al < 0.03f ? 0.0f : 0.25f + 0.75f * al);
    const float ms = load < 0.0f ? 1.0f : 0.0f, mto = pitch_inc(gv.mnote);
    const float mf = 0.03f + 0.16f * (load > 0.0f ? load : 0.0f);
    const float wind = gr.drop && gv.run ? 0.16f : 0.0f;
    uint32_t i, k;
    for (i = 0; i < n; i++) {
        float l = 0.0f, r = 0.0f, dry = 0.0f, send = 0.0f, x, a, b;
        /* the pad: ducked by the kick */
        gr.pgain += (run - gr.pgain) * 0.00006f;
        gr.duck += (1.0f - gr.duck) * 0.00022f;
        if (gr.pgain > 0.0005f) {
            for (k = 0; k < 6u; k++) {
                float p = gr.pph[k] + gr.pinc[k];
                if (p >= 1.0f)
                    p -= 1.0f;
                gr.pph[k] = p;
                x = saw(p, gr.pinc[k]);
                if (k & 1u)
                    r += x;
                else
                    l += x;
            }
            gr.plp[0] += (l - gr.plp[0]) * pc;
            gr.plp[1] += (r - gr.plp[1]) * pc;
            gr.plp2[0] += (gr.plp[0] - gr.plp2[0]) * pc;
            gr.plp2[1] += (gr.plp[1] - gr.plp2[1]) * pc;
            x = gr.pgain * gr.duck * 0.12f;
            l = gr.plp2[0] * x;
            r = gr.plp2[1] * x;
        } else {
            l = r = 0.0f;
        }
        /* the motor */
        gr.mgain += (mg - gr.mgain) * 0.0002f;
        if (gr.mgain > 0.0005f) {
            gr.minc += (mto - gr.minc) * 0.00012f;       /* (a fifth of a second: from a word to the next one) */
            gr.msin += (ms - gr.msin) * 0.0003f;
            gr.mph[0] += gr.minc;
            if (gr.mph[0] >= 1.0f)
                gr.mph[0] -= 1.0f;
            gr.mph[1] += gr.minc * 1.006f;
            if (gr.mph[1] >= 1.0f)
                gr.mph[1] -= 1.0f;
            x = saw(gr.mph[0], gr.minc);
            a = saw(gr.mph[1], gr.minc * 1.006f);
            b = tsin(gr.mph[0]);
            gr.mlp += ((x + a) * 0.5f - gr.mlp) * mf;
            gr.mlp2 += (gr.mlp - gr.mlp2) * mf;
            x = (gr.mlp2 * (1.0f - gr.msin) + b * 0.45f * gr.msin) * gr.mgain * 0.26f;
            l += x * (0.8f + 0.2f * b);
            r += x * (0.8f - 0.2f * b);
            send += x * 0.25f;
        }
        /* the bass */
        if (gr.bgate > 0.0005f) {
            gr.binc += (gr.bto - gr.binc) * 0.01f;
            gr.bph += gr.binc;
            if (gr.bph >= 1.0f)
                gr.bph -= 1.0f;
            gr.benv *= 0.9997f;
            gr.bgate *= 0.99992f;
            a = bf * (0.35f + 1.6f * gr.benv);
            x = saw(gr.bph, gr.binc);
            b = x - gr.blp - 0.8f * gr.bbp;
            gr.bbp += a * b;
            gr.blp += a * gr.bbp;
            dry += (gr.blp * 0.34f + tsin(gr.bph) * 0.16f) * gr.bgate * (0.4f + 0.6f * gr.duck);
        }
        /* the drums */
        if (gr.kenv > 0.0005f) {
            gr.kph += (46.0f + 190.0f * gr.kpit * gr.kpit) / RATE;
            if (gr.kph >= 1.0f)
                gr.kph -= 1.0f;
            gr.kpit *= 0.9988f;
            gr.kenv *= 0.99984f;
            dry += tsin(gr.kph) * gr.kenv * gr.kvel * 0.62f;
        }
        gr.rise += (wind - gr.rise) * 0.00001f;
        if (gr.senv > 0.0005f || gr.henv > 0.0005f || gr.cenv > 0.0005f || gr.rise > 0.0005f) {
            x = noise();
            gr.slp += (x - gr.slp) * 0.55f;
            gr.hlp += (x - gr.hlp) * 0.75f;
            a = x - gr.hlp;              /* the hats: the noise's top */
            gr.sph += 188.0f / RATE;
            if (gr.sph >= 1.0f)
                gr.sph -= 1.0f;
            dry += (gr.slp * 0.34f + tsin(gr.sph) * 0.18f * gr.senv) * gr.senv + a * gr.henv * 1.3f;
            l += a * gr.cenv * 0.5f + gr.slp * gr.rise * 0.6f;
            r += (x - gr.slp) * gr.cenv * 0.3f + x * gr.rise * 0.4f;
            gr.senv *= 0.99955f;
            gr.henv *= gr.hdec;
            gr.cenv *= 0.99993f;
            if (!gr.drop)
                gr.rise *= 0.9995f;
        }
        if (gr.beep > 0.0005f) {
            gr.beph += 1174.7f / RATE;
            if (gr.beph >= 1.0f)
                gr.beph -= 1.0f;
            x = tsin(gr.beph) * (gr.beep > 0.35f ? 0.07f : gr.beep * 0.2f);
            gr.beep *= 0.99991f;
            dry += x;
            send += x;
        }
        /* the plucks */
        for (k = 0; k < NV; k++) {
            voice_t *v = &vo[k];
            if (!v->on)
                continue;
            if (v->on == 2u) {
                v->env += 0.006f;
                if (v->env >= 1.0f)
                    v->on = 1;
            } else {
                v->env *= v->held ? v->dec : 0.9994f;
                if (v->env < 0.0005f)
                    v->on = 0;
            }
            v->menv *= v->mdec;
            v->ph += v->inc;
            if (v->ph >= 1.0f)
                v->ph -= 1.0f;
            x = v->ph + tsin(v->ph) * (0.05f + 0.25f * v->menv) * v->mod + 1.0f;
            x -= (float)(int)x;
            x = tsin(x) * v->env * v->vel;
            if (v->src == SRC_KEYS)
                x *= keys;
            dry += x * 0.55f;
            send += x * 0.40f;
        }
        /* the echo: three sixteenths behind, its two sides a little apart */
        gr.dfb += (gr.dlen - gr.dfb) * 0.00002f;   /* (it glides along with the tempo) */
        x = gr.dfb;
        k = (uint32_t)x;
        x -= (float)k;
        a = (float)dl[(gr.dw - k) & (DLN - 1u)];
        b = (float)dl[(gr.dw - k - 1u) & (DLN - 1u)];
        a = (a + (b - a) * x) * (1.0f / 32768.0f);
        b = (float)dl[(gr.dw - k + 700u) & (DLN - 1u)] * (1.0f / 32768.0f);
        x = fm_clampf(send + a * (gr.drop ? 0.6f : 0.42f), -0.98f, 0.98f);
        gr.dw = (gr.dw + 1u) & (DLN - 1u);
        dl[gr.dw] = (int16_t)(x * 32767.0f);
        o[2u * i] = l + dry + a * 0.8f;
        o[2u * i + 1u] = r + dry + b * 0.8f;
    }
}
static inline float soft(float s)        /* a soft limit above 0.7 */
{
    float a = s < 0.0f ? -s : s;
    if (a > 0.7f) {
        a = 0.7f + (a - 0.7f) / (1.0f + (a - 0.7f) * 2.6f);
        s = s < 0.0f ? -a : a;
    }
    return s;
}

static void gr_start(void)
{
    gr.step = 0;
    gr.togo = 0.0f;
    gr.level = gv.level ? 1u : 0u;
    gr.bpm = gv.bpm;
    gr.drop = gv.drop;
    gr.style = gv.style;
    gv.steps = 0;
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    const float gain = (float)master_q12 / 4096.0f * 7000000.0f;
    uint32_t i, at = 0;
    while (gq_r != gq_w) {
        const uint32_t c = gq[gq_r % QN], note = c & 0xFFu;
        gq_r = gq_r + 1u;
        if (c >> 16)
            pluck(SRC_KEYS, (int32_t)note, 0.25f + 0.35f * (float)(c >> 8 & 0x7Fu) / 127.0f, 0.99997f, 0.9f);
        else
            for (i = 4; i < NV; i++)
                if (vo[i].note == note)
                    vo[i].held = 0;
    }
    if (gv.run && !gr.was_run)
        gr_start();
    gr.was_run = gv.run;
    gr.bpm += (gv.bpm - gr.bpm) * 0.02f; /* (a quarter of a second: the main loop's own smoothing is slower) */
    if (gr.bpm < 30.0f)
        gr.bpm = 30.0f;
    {
        float t = RATE * 60.0f / 4.0f / gr.bpm * 3.0f;
        while (t > (float)(DLN - 1024u))
            t *= 0.5f;
        gr.dlen = t;
        if (gr.dfb < 1000.0f)
            gr.dfb = t;
    }
    while (at < n) {
        uint32_t part = n - at;
        if (gv.run) {
            if (gr.togo < 1.0f) {
                const float sw = gr.step & 1u ? 1.0f - STYLE[gr.style].swing : 1.0f + STYLE[gr.style].swing;
                seq_step();
                gr.togo += RATE * 60.0f / 4.0f / gr.bpm * sw;
            }
            if ((float)part > gr.togo)
                part = (uint32_t)gr.togo;
        }
        gr_part(gr_out + 2u * at, part);
        gr.togo -= (float)part;
        at += part;
    }
    for (i = 0; i < n; i++) {
        gr.gain += (gain - gr.gain) * 0.004f;
        lr[2u * i] = (int32_t)(soft(gr_out[2u * i]) * gr.gain);
        lr[2u * i + 1u] = (int32_t)(soft(gr_out[2u * i + 1u]) * gr.gain);
    }
}

void app_panic(void)
{
    uint32_t i;
    gv.run = 0;
    for (i = 0; i < NV; i++)
        vo[i].on = 0;
    gr.kenv = gr.senv = gr.henv = gr.cenv = gr.bgate = gr.pgain = gr.mgain = gr.rise = gr.beep = 0.0f;
}

static void gr_init(void)
{
    uint32_t i;
    for (i = 0; i <= 1024u; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / 1024.0f);
    gr.binc = gr.bto = note_inc(33);
    gr.minc = note_inc(45);
    gr.duck = 1.0f;
}
