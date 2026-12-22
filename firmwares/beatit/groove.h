/* SPDX-License-Identifier: MPL-2.0 */
/* The band: a sixteenth-note sequencer whose tempo may move at any moment, and its sounds. The main loop sets gv
 * (tempo, layers, style, key); the render plays. Layers come and go on the bar line.
 *   level 0  pad, and a heartbeat (two soft thuds)     3  + snare, the whole bass line
 *         1  + kick and the bass's roots                4  + arpeggio
 *         2  + hats                                     5  + the lead, open hats, sixteenths */
#include "fastmath.h"

#define RATE 44100.0f
#define NLEVEL 6u

/* ------------------------------------------------------------ the music --- */
#define __ (-99)                          /* a rest */
typedef struct {
    const char *name;
    uint16_t kick, snare, hat, hat2, open;   /* steps (bit 0: the first); hat2: level 5's; open: the open hat's */
    uint16_t root;                       /* the bass at levels 1 and 2: roots only */
    int8_t bass[16];                     /* semitones from the chord's root */
    int8_t arp[16];                      /* which chord note, counted upwards over the octaves */
    int8_t lead[32];                     /* two bars, semitones from the tonic (minor pentatonic) */
    int8_t chord[4], minor[4];           /* the chords, two bars each: semitones from the tonic; minor or major */
    float bright, pump, ring;            /* the filters' opening; how deep the kick ducks the rest; the arp's decay */
} style_t;
static const style_t STYLE[] = {
    {"RUN BEAT", 0x1111, 0x1010, 0x4444, 0xDDDD, 0x4444, 0x4444,
     {__, 0, __, 0, __, 0, __, 0, __, 0, __, 0, __, 0, 12, 7},
     {0, 2, 4, 1, 3, 5, 2, 4, 0, 2, 4, 1, 3, 5, 4, 2},
     {12, __, __, 10, __, __, 7, __, 5, __, 7, __, __, __, __, __,
      12, __, __, 15, __, __, 12, __, 10, __, 7, __, __, __, __, __},
     {0, -4, 3, -2}, {1, 0, 0, 0}, 1.0f, 0.75f, 0.99986f},
    {"DRUM+BASS", 0x0401, 0x1010, 0x5555, 0xFFFF, 0x0400, 0x0401,
     {0, __, __, 0, __, __, 0, __, __, __, 0, __, 3, __, -2, __},
     {0, __, 4, __, 3, __, 5, __, 0, __, 4, __, 3, __, 2, __},
     {__, __, __, __, 7, __, __, 10, __, __, 12, __, __, __, __, __,
      __, __, __, __, 15, __, __, 12, __, __, 10, __, 7, __, __, __},
     {0, -4, 5, 7}, {1, 0, 1, 1}, 0.8f, 0.4f, 0.99991f},
    {"SYNTHWAVE", 0x0101, 0x1010, 0x5555, 0x5555, 0x4040, 0x0101,
     {0, __, 0, __, 0, __, 0, __, 0, __, 0, __, 0, __, 12, __},
     {0, 1, 2, 3, 4, 5, 4, 3, 2, 3, 4, 5, 6, 5, 4, 3},
     {15, __, __, __, __, __, 14, __, 12, __, __, __, 10, __, __, __,
      12, __, __, __, __, __, 10, __, 7, __, __, __, __, __, __, __},
     {-4, -2, 0, 0}, {0, 0, 1, 1}, 0.9f, 0.55f, 0.99990f},
    {"DISCO", 0x1111, 0x1010, 0x4444, 0xBBBB, 0x4444, 0x0101,
     {0, __, 12, __, 0, __, 12, 12, 0, __, 12, __, 0, 0, 12, __},
     {2, __, __, 4, __, __, 3, __, 2, __, __, 4, __, 3, __, 1},
     {7, __, 10, __, 12, __, __, 12, __, __, 10, __, 7, __, __, __,
      7, __, 10, __, 12, __, __, 15, __, __, 12, __, 10, __, 7, __},
     {0, 5, -2, 3}, {1, 1, 0, 0}, 1.1f, 0.5f, 0.99982f},
};
#undef __
#define REST (-99)
#define NSTYLE (sizeof STYLE / sizeof STYLE[0])

/* ------------------------------------------- the main loop's side (gv) --- */
static struct {
    volatile float bpm;
    volatile float heat;                 /* 0..1: the filters open with the effort */
    volatile uint8_t run, style, level, still;   /* still: the runner stands: no drums, no bass */
    volatile int8_t tonic;               /* semitones from C, -5..6 */
    volatile uint8_t mix;                /* the keys' level, 0..10 */
    /* the render's: */
    volatile uint8_t at_level;           /* the layers sounding now */
    volatile uint32_t steps;             /* sixteenths since the start */
} gv;

/* ------------------------------------------------------------ the sounds --- */
static float SINT[1025];
static inline float tsin(float p)        /* p in [0, 1) */
{
    const float x = p * 1024.0f;
    const int i = (int)x;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * (x - (float)i);
}
static float note_inc(int32_t n) { return 440.0f / RATE * fm_exp2f((float)(n - 69) / 12.0f); }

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
static inline float noise(void)
{
    gr_rng = gr_rng * 1664525u + 1013904223u;
    return (float)(int32_t)gr_rng * (1.0f / 2147483648.0f);
}

/* plucks: two-operator FM; the arpeggio, the lead and the keys */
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
    uint32_t step;                       /* 0..127: the four chords, two bars each */
    uint8_t level, style, was_run;
    float kph, kenv, kpit, kvel;         /* the kick */
    float senv, sph, slp;                /* the snare: noise and a tone */
    float henv, hdec, hlp;               /* the hats */
    float cenv, clp;                     /* a cymbal where a layer comes in */
    float bph, binc, bto, benv, blp, bbp, bgate;   /* the bass: a saw through a resonant filter, gliding */
    float pph[6], pinc[6], plp[2], plp2[2], pgain;    /* the pad: three notes, two saws each, left and right */
    float duck, gain;
    uint32_t dw;                         /* the echo */
    float dlen, dfb;                     /* its length: what the tempo asks, and now */
    int32_t root;                        /* the chord now: its root's MIDI note (48..) */
    uint8_t minor;
} gr;
#define DLN 32768u
static int16_t dl[DLN] PLAT_POOL;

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

static void chord_now(const style_t *s)
{
    const uint32_t c = gr.step / 32u;
    uint32_t i;
    gr.root = 48 + (int32_t)gv.tonic + s->chord[c];
    gr.minor = (uint8_t)s->minor[c];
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
    const uint32_t st = gr.step % 16u, bit = 1u << st;
    uint32_t lv;
    if (!st) {                           /* the bar line: layers and style change here */
        const uint32_t up = gv.level > gr.level;
        if (up && gr.level && gv.steps)
            gr.cenv = 0.5f;
        if (gr.level != gv.level && gv.steps)   /* a layer a bar, up or down: it builds, it does not jump */
            gr.level = (uint8_t)(up ? gr.level + 1u : gr.level - 1u);
        gr.style = gv.style;
    }
    s = &STYLE[gr.style];
    lv = gv.still ? 0u : gr.level;
    gv.at_level = (uint8_t)lv;
    if (gr.step % 32u == 0u || !st)
        chord_now(s);
    if (lv == 0u) {                      /* lub, dub: on the one and the three */
        if (st == 0u || st == 8u)
            kick(0.55f);
        if (st == 2u || st == 10u)
            kick(0.35f);
    } else {
        if (s->kick & bit)
            kick(1.0f);
        if (lv >= 3u ? s->bass[st] != REST : (s->root & bit) != 0u) {
            int32_t n = gr.root - 12 + (lv >= 3u ? s->bass[st] : 0);
            while (n > 52)
                n -= 12;
            while (n < 33)
                n += 12;
            gr.bto = note_inc(n);
            gr.benv = 1.0f;
            gr.bgate = 1.0f;
        }
    }
    if (lv >= 2u && ((lv >= 5u ? s->hat | s->hat2 : s->hat) & bit)) {
        const int open = lv >= 5u && (s->open & bit);
        gr.henv = s->hat & bit ? 0.34f : 0.18f;
        gr.hdec = open ? 0.9996f : 0.9982f;
    }
    if (lv >= 3u && (s->snare & bit))
        gr.senv = 1.0f;
    else if (lv >= 3u && gv.level > gr.level && st >= 12u)
        gr.senv = 0.3f + 0.12f * (float)(st - 12u);   /* a roll into the bar where a layer comes in */
    if (lv >= 4u && s->arp[st] != REST)
        pluck(SRC_BAND, chord_note(s->arp[st]) + 12, st % 4u ? 0.20f : 0.27f, s->ring, 0.7f);
    if (lv >= 5u) {
        const int8_t n = s->lead[gr.step % 32u];
        if (n != REST)
            pluck(SRC_BAND, 60 + (int32_t)gv.tonic + n, 0.42f, 0.99994f, 1.1f);
    }
    gr.step = (gr.step + 1u) % 128u;
    gv.steps = gv.steps + 1u;
}

static float gr_out[2u * APP_BLOCK];
static void gr_part(float *o, uint32_t n)    /* n frames with nothing beginning in between */
{
    const style_t *s = &STYLE[gr.style];
    const float heat = gv.heat;
    const float pc = fm_clampf((0.05f + 0.14f * heat) * s->bright, 0.01f, 0.3f);
    const float bf = fm_clampf((0.035f + 0.07f * heat) * s->bright, 0.02f, 0.2f);
    const float keys = (float)gv.mix * 0.1f;
    const float run = gv.run ? 1.0f : 0.0f;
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
        if (gr.senv > 0.0005f || gr.henv > 0.0005f || gr.cenv > 0.0005f) {
            x = noise();
            gr.slp += (x - gr.slp) * 0.55f;
            gr.hlp += (x - gr.hlp) * 0.75f;
            a = x - gr.hlp;              /* the hats: the noise's top */
            gr.sph += 188.0f / RATE;
            if (gr.sph >= 1.0f)
                gr.sph -= 1.0f;
            dry += (gr.slp * 0.34f + tsin(gr.sph) * 0.18f * gr.senv) * gr.senv + a * gr.henv * 1.3f;
            l += a * gr.cenv * 0.5f;
            r += (x - gr.slp) * gr.cenv * 0.3f;
            gr.senv *= 0.99955f;
            gr.henv *= gr.hdec;
            gr.cenv *= 0.99993f;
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
        x = fm_clampf(send + a * 0.42f, -0.98f, 0.98f);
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
                seq_step();
                gr.togo += RATE * 60.0f / 4.0f / gr.bpm;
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
    gr.kenv = gr.senv = gr.henv = gr.cenv = gr.bgate = gr.pgain = 0.0f;
}

static void gr_init(void)
{
    uint32_t i;
    for (i = 0; i <= 1024u; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / 1024.0f);
    gr.binc = gr.bto = note_inc(33);
    gr.duck = 1.0f;
}
