/* SPDX-License-Identifier: MPL-2.0 */
/* Copycat's synthesizer. A sound is its harmonics at up to eight moments of a note (sound_t); a bank is that sound as
 * single-cycle waves, one a moment, each at five sizes so that high notes do not alias. A voice reads through the
 * moments as the note goes on, morphing from one wave to the next, up to three times beside itself (detuned), with
 * vibrato and noise. The ear (copy.h) plays its copies on this same voice to check them. No platform calls. */
#pragma once
#include <stdint.h>
#include "fastmath.h"

#define VFS 44100.0f
#define NK 8u                            /* the moments */
#define NH 64u                           /* the harmonics */
#define WT_N (1024u + 512u + 256u + 128u + 64u + 5u)
#ifndef CC_POOL
#define CC_POOL
#endif

typedef struct {
    uint8_t used, nk;                    /* nk: the moments it has, 1 .. NK */
    uint8_t score, alone;                /* how alike the copy is, how alone the original was, percent */
    float f0;                            /* the note it was heard at, Hz */
    uint16_t at[NK];                     /* the moments, ms from the note's start */
    uint8_t amp[NK][NH];                 /* 0 none, else 2^((v - 255) / 16) */
    int8_t phase[NH];                    /* 1/256 of a turn */
    uint8_t thick;                       /* the detuning, cents */
    uint8_t vib_ct;                      /* vibrato: depth in cents, */
    uint8_t vib_hz10;                    /* rate in 0.1 Hz, */
    int8_t vib_ph;                       /* and where it begins, 1/256 of a turn */
    uint8_t noise;                       /* 0 .. 100: 2^((v - 100) / 10) */
    uint8_t fall;                        /* after the last moment: dB a second, 0 it holds */
    uint16_t rel;                        /* ms to fall 20 dB, the key let go */
    int8_t tune;                         /* the song's tuning, cents from A = 440 */
    int8_t bright;                       /* the player's: -10 .. +10, */
    uint8_t attack;                      /* 0 .. 10, a slower start */
    uint8_t rsv[3];
    char name[20];
} sound_t;

typedef struct {
    int16_t w[NK][WT_N];                 /* each wave's peak 32000 */
    float gain[NK];                      /* what a wave's 1 is worth: the loudest moment's RMS is 1 */
    float at[NK];                        /* seconds */
    float peak[NK], power[NK];           /* bank_wave's, for bank_end */
    uint32_t nk, top;                    /* top: the highest harmonic there is */
    float thick, vib, vib_inc, vib_ph, noise, fall, rel, rise, tune;
} bank_t;

static const uint16_t WT_AT[5] = {0, 1025, 1538, 1795, 1924}, WT_LEN[5] = {1024, 512, 256, 128, 64};
static float SINT[1025];

static void voice_tables(void)
{
    uint32_t i;
    for (i = 0; i <= 1024u; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / 1024.0f);
}
static inline float amp_of(uint8_t v) { return v ? fm_exp2f((float)((int32_t)v - 255) / 16.0f) : 0.0f; }
static inline uint8_t amp_code(float a)  /* a <= 1 */
{
    int32_t v = a > 1e-6f ? (int32_t)(255.5f + 16.0f * fm_log2f(a)) : 0;
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* moment k of sound s -> bank b's wave k. Call for every k < nk, then bank_end */
static void bank_wave(bank_t *b, const sound_t *s, uint32_t k)
{
    static float t[1024];
    float peak = 1e-9f, e = 0.0f;
    uint32_t l, h, i;
    for (l = 0; l < 5u; l++) {
        const uint32_t n = WT_LEN[l], top = NH >> l, step = 1024u / n;
        int16_t *w = &b->w[k][WT_AT[l]];
        for (i = 0; i < n; i++)
            t[i] = 0.0f;
        for (h = 1; h <= top; h++) {
            float a = amp_of(s->amp[k][h - 1u]);
            uint32_t p = (uint32_t)(uint8_t)s->phase[h - 1u] * 4u;
            if (a <= 0.0f)
                continue;
            if (s->bright)               /* a tilt around the fourth harmonic, at most 9 dB an octave */
                a *= fm_exp2f((float)s->bright * 0.15f * fm_clampf(fm_log2f((float)h) - 2.0f, -2.0f, 3.0f));
            if (!l)
                e += a * a;
            for (i = 0; i < n; i++, p += h * step)
                t[i] += a * SINT[p & 1023u];
        }
        if (!l)
            for (i = 0; i < n; i++)
                peak = fm_maxf(peak, fm_fabsf(t[i]));
        for (i = 0; i < n; i++)          /* (fewer harmonics can peak higher: held) */
            w[i] = (int16_t)(fm_clampf(t[i] / peak, -1.35f, 1.35f) * 24000.0f);
        w[n] = w[0];
    }
    b->peak[k] = peak / 24000.0f;
    b->power[k] = e;
}

/* the rest of the sound: again whenever it changes in anything but amp, phase and bright */
static void bank_end(bank_t *b, const sound_t *s)
{
    float e = 1e-12f;
    uint32_t k, h;
    for (k = 0; k < s->nk; k++)
        e = fm_maxf(e, b->power[k]);
    e = 1.0f / fm_sqrtf(0.5f * e);
    b->top = 1;
    for (k = 0; k < s->nk; k++) {
        b->gain[k] = b->peak[k] * e;
        b->at[k] = (float)s->at[k] * 0.001f;
        for (h = 0; h < NH; h++)
            if (s->amp[k][h] > 100u && h + 1u > b->top)
                b->top = h + 1u;
    }
    b->nk = s->nk;
    b->thick = (float)s->thick / 1200.0f;
    b->vib = (float)s->vib_ct / 1200.0f;
    b->vib_inc = (float)s->vib_hz10 * 0.1f / VFS;
    b->vib_ph = (float)(uint8_t)s->vib_ph / 256.0f;
    b->noise = s->noise ? fm_exp2f((float)((int32_t)s->noise - 100) / 10.0f) : 0.0f;
    b->fall = s->fall ? fm_exp2f(-(float)s->fall / 6.0206f / VFS * 32.0f) : 1.0f;     /* a stretch of 32 frames */
    b->rel = fm_exp2f(-3.3219f / ((float)(s->rel < 5u ? 5u : s->rel) * 0.001f * VFS));
    b->rise = s->attack ? 1.0f / (0.004f * (float)(s->attack * s->attack) * VFS + 1.0f) : 1.0f;
    b->tune = (float)s->tune / 1200.0f;
}

typedef struct {
    float ph[3], oct, oct_to;            /* the pitch in octaves over 1 Hz: where it is, where it glides to */
    float t, level, vel, rel, rise, vph, nz, fall;
    float bend;                          /* more vibrato from the key's pressure, octaves */
    uint32_t seed, age;
    uint8_t note, on, held, src;
} voice_t;

static void voice_start(voice_t *v, const bank_t *b, float hz_log2, float vel)
{
    v->ph[0] = 0.0f;                     /* (the same every time: the check compares like with like) */
    v->ph[1] = 0.37f;
    v->ph[2] = 0.71f;
    v->oct = v->oct_to = hz_log2;
    v->t = 0.0f;
    v->vel = vel;
    v->rel = 1.0f;
    v->fall = 1.0f;
    v->rise = b->rise >= 1.0f ? 1.0f : 0.0f;
    v->vph = b->vib_ph;
    v->nz = 0.0f;
    v->bend = 0.0f;
    v->seed = 0x2545F491u;
    v->level = 0.0f;
    v->on = v->held = 1;
}

/* n frames (a multiple of 32) of voice v, added into l and r. glide: how much of the way to its pitch a voice goes in 32
 * frames, 1 all of it */
static void voice_run(voice_t *v, const bank_t *b, float *l, float *r, uint32_t n, float glide)
{
    uint32_t i, j;
    for (j = 0; j < n; j += 32u, l += 32, r += 32) {
        uint32_t k = 0, lv = 0, u, nu = b->thick > 0.0f ? 3u : 1u;
        float x, ga, gb, da, db, vib, inc, g, gd, lev, f, vd;
        const int16_t *wa, *wb;
        while (k + 1u < b->nk && v->t >= b->at[k + 1u])
            k++;
        x = 0.0f;
        if (k + 1u < b->nk)
            x = fm_clampf((v->t - b->at[k]) / (b->at[k + 1u] - b->at[k] + 1e-6f), 0.0f, 1.0f);
        else
            v->fall *= b->fall;
        v->t += 32.0f / VFS;
        v->oct += (v->oct_to - v->oct) * glide;
        v->vph += b->vib_inc * 32.0f;
        if (v->vph >= 1.0f)
            v->vph -= 1.0f;
        vd = (b->vib * fm_clampf(v->t * 5.0f, 0.0f, 1.0f) + v->bend);
        vib = vd > 0.0f ? vd * SINT[(uint32_t)(v->vph * 1024.0f) & 1023u] : 0.0f;
        f = fm_exp2f(v->oct + vib) / VFS;
        while (lv < 4u && f * (float)(b->top < NH >> lv ? b->top : NH >> lv) > 0.46f)
            lv++;
        wa = &b->w[k][WT_AT[lv]];
        wb = &b->w[k + 1u < b->nk ? k + 1u : k][WT_AT[lv]];
        /* the level is reached in 32 frames, so that nothing clicks */
        lev = v->vel * v->fall;
        ga = b->gain[k] * (1.0f - x);
        gb = (k + 1u < b->nk ? b->gain[k + 1u] : 0.0f) * x;
        g = v->level;
        gd = (lev - g) * (1.0f / 32.0f);
        v->level = lev;
        da = nu == 3u ? 0.62f : 1.0f;
        for (u = 0; u < nu; u++) {
            const float size = (float)WT_LEN[lv];
            const float pl = u == 0u ? da : u == 1u ? 0.75f : 0.33f, pr = u == 0u ? da : u == 1u ? 0.33f : 0.75f;
            float p = v->ph[u], q = g, rl = v->rel, ri = v->rise;
            const float rm = v->held ? 1.0f : b->rel, rs = b->rise;
            inc = u == 0u ? f : f * (u == 1u ? 1.0f - 0.6931f * b->thick : 1.0f + 0.6700f * b->thick);
            for (i = 0; i < 32u; i++) {
                const float s = p * size;
                const uint32_t a = (uint32_t)s;
                const float fr = s - (float)a;
                float o = ((float)wa[a] + (float)(wa[a + 1u] - wa[a]) * fr) * ga
                          + ((float)wb[a] + (float)(wb[a + 1u] - wb[a]) * fr) * gb;
                q += gd;
                rl *= rm;
                ri += rs;
                if (ri > 1.0f)
                    ri = 1.0f;
                o *= q * rl * ri;
                l[i] += o * pl;
                r[i] += o * pr;
                p += inc;
                if (p >= 1.0f)
                    p -= 1.0f;
            }
            v->ph[u] = p;
            if (u + 1u == nu) {
                db = rl;
                if (b->noise > 0.0f) {   /* breath: noise without its low end, as loud as the moment is */
                    float z = v->nz, m = b->noise * lev * rl * ri;
                    uint32_t sd = v->seed;
                    for (i = 0; i < 32u; i++) {
                        float w;
                        sd = sd * 1664525u + 1013904223u;
                        w = (float)(int32_t)sd * (1.0f / 2147483648.0f);
                        z += (w - z) * 0.15f;
                        w = (w - z) * m;
                        l[i] += w;
                        r[i] += w;
                    }
                    v->nz = z;
                    v->seed = sd;
                }
                v->rel = db;
                v->rise = ri;
            }
        }
        if (v->rel < 0.0005f || v->fall < 0.0005f) {
            v->on = 0;
            return;
        }
    }
}
