/* SPDX-License-Identifier: MPL-2.0 */
/* CHorder's ear: the chord a mix is playing, about eleven times a second.
 *
 * The render hands every block to dt_push, which only filters it down to 5.5 kHz mono (8 multiplies an input frame) and
 * writes a ring. All the rest runs in the main loop, in dt_poll: a 4096-point FFT over the last 0.74 s, its peaks as
 * notes (the song's tuning followed), the overtones of lower notes taken out, folded to two chromas (the bass and the
 * rest), compared with each chord's notes, and a Viterbi path over the chords, so that a passing note or a drum fill
 * does not change the chord. No platform calls: plain C with fastmath.h. */
#pragma once
#include <stdint.h>
#include "fastmath.h"

#define DT_DEC 8u                        /* 44100 / 8 = 5512.5 Hz */
#define DT_FS 5512.5f
#define DT_TAPS 64u
#define DT_N 4096u                       /* the FFT's window: 743 ms */
#define DT_HOP 512u                      /* 93 ms */
#define DT_RING 8192u
#define DT_LAG 2u                        /* the frames the path looks past the one it settles */
#define DT_LO 28                         /* E1 */
#define DT_NOTES 64                      /* .. G6 */
#ifndef DT_POOL
#define DT_POOL
#endif

/* the chords: a state is quality * 12 + root, DT_NC no chord */
enum { Q_MAJ, Q_MIN, Q_7, Q_MAJ7, Q_M7, Q_SUS4, Q_DIM, NQ };
#define DT_NC (NQ * 12)
#define DT_STATES (DT_NC + 1)
static const int8_t QIV[NQ][4] = {{0, 4, 7, -1}, {0, 3, 7, -1}, {0, 4, 7, 10}, {0, 4, 7, 11}, {0, 3, 7, 10},
                                  {0, 5, 7, -1}, {0, 3, 6, -1}};
static const uint8_t QLEN[NQ] = {3, 3, 4, 4, 4, 3, 3};
/* a chord must beat a plainer or a more common one by this much */
static const float QBIAS[NQ] = {0.0f, 0.0f, -0.02f, -0.08f, -0.10f, -0.09f, -0.03f};

static struct {
    /* the render's side */
    float taps[DT_TAPS], hist[DT_TAPS];
    uint32_t hpos, phase;
    volatile uint32_t w;                 /* samples written, ever */
    /* the main loop's */
    uint32_t next;                       /* the next frame's end, in samples */
    float tune;                          /* the song's tuning against A = 440, in semitones */
    float tx, ty;
    float level;                         /* the frame's RMS, 1 full scale */
    float chroma[12], bass[12];          /* the last frame's, the largest 1 */
    float score[DT_STATES];              /* the path's */
    uint8_t back[DT_LAG + 1u][DT_STATES];
    uint32_t frames;
    float key[24];                       /* how well each key fits lately: 0..11 major, 12..23 minor */
    float keych[12];
    int key_now;                         /* -1: not known yet */
    float tonal;                         /* how much of the frame is tones and not noise, 0..1 */
    float margin;                        /* how clearly the frame's best chord won, 0..1 */
    uint8_t simple;                      /* major and minor only */
} dt;
static int32_t dt_ring[DT_RING];
static DT_POOL float dt_re[DT_N / 2u], dt_im[DT_N / 2u], dt_mag[DT_N / 2u];
static DT_POOL float dt_cos[DT_N / 4u + 1u];

static float dt_tcos(uint32_t k)         /* cos(2 pi k / N), k < N */
{
    const uint32_t q = DT_N / 4u;
    if (k <= q)
        return dt_cos[k];
    if (k <= 2u * q)
        return -dt_cos[2u * q - k];
    if (k <= 3u * q)
        return -dt_cos[k - 2u * q];
    return dt_cos[4u * q - k];
}
static float dt_tsin(uint32_t k) { return dt_tcos((k + 3u * DT_N / 4u) & (DT_N - 1u)); }

static void dt_reset(void)               /* a new song: nothing heard yet (the tuning too) */
{
    uint32_t i;
    for (i = 0; i < DT_STATES; i++)
        dt.score[i] = i == DT_NC ? 0.0f : -1.0f;
    for (i = 0; i < 12u; i++)
        dt.chroma[i] = dt.bass[i] = dt.keych[i] = 0.0f;
    for (i = 0; i < 24u; i++)
        dt.key[i] = 0.0f;
    dt.key_now = -1;
    dt.frames = 0;
    dt.tune = dt.tx = dt.ty = dt.margin = 0.0f;
}

static void dt_init(void)
{
    uint32_t i;
    float sum = 0.0f;
    for (i = 0; i <= DT_N / 4u; i++)
        dt_cos[i] = fm_cosf(FM_TWO_PI * (float)i / (float)DT_N);
    for (i = 0; i < DT_TAPS; i++) {      /* a low-pass at 2.3 kHz, Blackman */
        float x = (float)i - 0.5f * (float)(DT_TAPS - 1u), t = (float)i / (float)(DT_TAPS - 1u), c = 2300.0f / 44100.0f;
        float s = fm_sinf(FM_TWO_PI * c * x) / (FM_PI * x);   /* (x is never 0: an even count) */
        s *= 0.42f - 0.5f * fm_cosf(FM_TWO_PI * t) + 0.08f * fm_cosf(2.0f * FM_TWO_PI * t);
        dt.taps[i] = s;
        sum += s;
    }
    for (i = 0; i < DT_TAPS; i++)
        dt.taps[i] /= sum;
    dt_reset();
}

/* the render: n stereo frames, 24-bit */
static void dt_push(const int32_t *lr, uint32_t n)
{
    uint32_t i, k, w = dt.w;
    for (i = 0; i < n; i++) {
        dt.hist[dt.hpos] = (float)(lr[2u * i] >> 1) + (float)(lr[2u * i + 1u] >> 1);
        dt.hpos = (dt.hpos + 1u) % DT_TAPS;
        if (++dt.phase == DT_DEC) {
            float a = 0.0f;
            uint32_t m = DT_TAPS - dt.hpos;
            dt.phase = 0;
            for (k = 0; k < m; k++)
                a += dt.taps[k] * dt.hist[dt.hpos + k];
            for (; k < DT_TAPS; k++)
                a += dt.taps[k] * dt.hist[k - m];
            dt_ring[w % DT_RING] = (int32_t)a;
            w++;
        }
    }
    dt.w = w;                            /* (after the samples: the main loop reads up to it) */
}

/* the window ending at sample `end` -> dt_mag */
static void dt_spectrum(uint32_t end)
{
    const uint32_t h = DT_N / 2u;
    uint32_t i, j, len, from = end - DT_N;
    float e = 0.0f;
    for (i = 0; i < h; i++) {            /* even samples real, odd ones imaginary; Hann */
        float a = (float)dt_ring[(from + 2u * i) % DT_RING] * (1.0f / 8388608.0f);
        float b = (float)dt_ring[(from + 2u * i + 1u) % DT_RING] * (1.0f / 8388608.0f);
        e += a * a + b * b;
        dt_re[i] = a * (0.5f - 0.5f * dt_tcos(2u * i));
        dt_im[i] = b * (0.5f - 0.5f * dt_tcos(2u * i + 1u));
    }
    dt.level = fm_sqrtf(e / (float)DT_N);
    for (i = 1, j = 0; i < h; i++) {     /* bit reversal */
        uint32_t bit = h >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            float t = dt_re[i];
            dt_re[i] = dt_re[j], dt_re[j] = t;
            t = dt_im[i];
            dt_im[i] = dt_im[j], dt_im[j] = t;
        }
    }
    for (len = 2; len <= h; len <<= 1) {
        uint32_t half = len >> 1, step = DT_N / len;
        for (j = 0; j < half; j++) {
            float c = dt_tcos(j * step), s = -dt_tsin(j * step);
            for (i = j; i < h; i += len) {
                uint32_t k = i + half;
                float xr = dt_re[k] * c - dt_im[k] * s, xi = dt_re[k] * s + dt_im[k] * c;
                dt_re[k] = dt_re[i] - xr, dt_im[k] = dt_im[i] - xi;
                dt_re[i] += xr, dt_im[i] += xi;
            }
        }
    }
    dt_mag[0] = 0.0f;
    for (i = 1; i < h; i++) {            /* the real signal's bins out of the half-size transform's */
        float ar = 0.5f * (dt_re[i] + dt_re[h - i]), ai = 0.5f * (dt_im[i] - dt_im[h - i]);
        float br = 0.5f * (dt_im[i] + dt_im[h - i]), bi = -0.5f * (dt_re[i] - dt_re[h - i]);
        float c = dt_tcos(i), s = -dt_tsin(i);
        float xr = ar + br * c - bi * s, xi = ai + br * s + bi * c;
        dt_mag[i] = fm_sqrtf(xr * xr + xi * xi + 1e-12f);
    }
}

/* dt_mag's peaks -> the chromas */
static void dt_chroma(void)
{
    static const int8_t HOFF[5] = {12, 19, 24, 28, 31};
    static const float HG[5] = {0.27f, 0.24f, 0.15f, 0.13f, 0.09f};
    float note[DT_NOTES], mx, bmx, tx = 0.0f, ty = 0.0f, all = 1e-9f, tones = 0.0f;
    const uint32_t lo = 28u, hi = 1250u; /* 38 Hz .. 1680 Hz */
    uint32_t k;
    int i, h;
    for (i = 0; i < DT_NOTES; i++)
        note[i] = 0.0f;
    for (k = lo; k < hi; k++) {
        float a = dt_mag[k - 1u], b = dt_mag[k], c = dt_mag[k + 1u], d, p, dev, wt, floor_;
        uint32_t r = 6u + k / 16u, r0 = k > r ? k - r : 1u;
        all += b * b;
        if (b <= a || b < c)
            continue;
        floor_ = 0.25f * (dt_mag[r0] + dt_mag[k + r] + dt_mag[(r0 + k) / 2u] + dt_mag[k + r / 2u]);
        if (b < 1.8f * floor_)           /* a drum's noise, not a tone */
            continue;
        tones += a * a + b * b + c * c;
        d = 0.5f * (a - c) / (a - 2.0f * b + c - 1e-9f);
        p = 69.0f + 12.0f * fm_log2f(((float)k + d) * (DT_FS / (float)DT_N) / 440.0f);
        if (k > 110u) {                  /* the tuning: how far the peaks lie from the semitones */
            float q = p - fm_floorf(p);
            tx += b * fm_cosf(FM_TWO_PI * q);
            ty += b * fm_sinf(FM_TWO_PI * q);
        }
        p -= dt.tune;
        i = (int)fm_floorf(p + 0.5f);
        dev = p - (float)i;
        wt = 1.0f - 3.2f * dev * dev;
        i -= DT_LO;
        if (i >= 0 && i < DT_NOTES && wt > 0.0f)
            note[i] = fm_maxf(note[i], b * wt);
    }
    dt.tonal = fm_minf(tones / all, 1.0f);
    dt.tx = 0.98f * dt.tx + tx / (1e-6f + fm_fabsf(tx) + fm_fabsf(ty));
    dt.ty = 0.98f * dt.ty + ty / (1e-6f + fm_fabsf(tx) + fm_fabsf(ty));
    if (dt.frames > 8u) {                /* the angle of (tx, ty), in turns */
        float x = dt.tx, y = dt.ty, ax = fm_fabsf(x), ay = fm_fabsf(y), t = fm_minf(ax, ay) / (fm_maxf(ax, ay) + 1e-6f);
        float a = t * (0.125f + 0.0434f * (1.0f - t));
        if (ay > ax)
            a = 0.25f - a;
        if (x < 0.0f)
            a = 0.5f - a;
        dt.tune += 0.1f * ((y < 0.0f ? -a : a) - dt.tune);
    }
    for (i = 0; i < DT_NOTES; i++)       /* from the bass up: what a note's own overtones explain */
        for (h = 0; h < 5; h++)
            if (i + HOFF[h] < DT_NOTES)
                note[i + HOFF[h]] = fm_maxf(0.0f, note[i + HOFF[h]] - HG[h] * note[i]);
    for (i = 0; i < 12; i++)
        dt.chroma[i] = dt.bass[i] = 0.0f;
    for (i = 0; i < DT_NOTES; i++) {
        int m = i + DT_LO;
        float v = note[i] > 1e-9f ? fm_powf(note[i], 0.3f) : 0.0f, up = m < 48 ? 0.37f : m < 76 ? 1.0f : 1.0f - 0.06f * (float)(m - 76);
        float dn = m <= 48 ? 1.0f : m < 56 ? 1.0f - 0.125f * (float)(m - 48) : 0.0f;
        dt.chroma[m % 12] += v * fm_maxf(up, 0.0f);
        dt.bass[m % 12] += v * dn;
    }
    mx = bmx = 1e-6f;
    for (i = 0; i < 12; i++) {
        mx = fm_maxf(mx, dt.chroma[i]);
        bmx = fm_maxf(bmx, dt.bass[i]);
    }
    for (i = 0; i < 12; i++) {
        dt.chroma[i] /= mx;
        dt.bass[i] /= bmx;
    }
}

/* the key: the chroma of the last half minute against Krumhansl's profiles */
static void dt_key(void)
{
    static const float KP[2][12] = {
        {6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f},
        {6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f}};
    float mean = 0.0f, var = 0.0f, best = -1.0f;
    int i, k, m, b = 0;
    for (i = 0; i < 12; i++) {
        dt.keych[i] = 0.997f * dt.keych[i] + dt.chroma[i] + 0.4f * dt.bass[i];
        mean += dt.keych[i] / 12.0f;
    }
    for (i = 0; i < 12; i++)
        var += (dt.keych[i] - mean) * (dt.keych[i] - mean);
    var = fm_sqrtf(var + 1e-9f);
    for (m = 0; m < 2; m++) {
        float pm = 0.0f, pv = 0.0f;
        for (i = 0; i < 12; i++)
            pm += KP[m][i] / 12.0f;
        for (i = 0; i < 12; i++)
            pv += (KP[m][i] - pm) * (KP[m][i] - pm);
        pv = fm_sqrtf(pv);
        for (k = 0; k < 12; k++) {
            float s = 0.0f;
            for (i = 0; i < 12; i++)
                s += (dt.keych[(k + i) % 12] - mean) * (KP[m][i] - pm);
            dt.key[m * 12 + k] = s / (var * pv);
            if (dt.key[m * 12 + k] > best)
                best = dt.key[m * 12 + k], b = m * 12 + k;
        }
    }
    if (dt.frames > 40u && (dt.key_now < 0 || best > dt.key[dt.key_now] + 0.04f))
        dt.key_now = b;                  /* (a new key only when it is clearly better) */
}

static int dt_in_key(int state)          /* 1: every note of the chord is in the key's scale */
{
    static const uint16_t SCALE = 0xAB5u;                   /* major: 0 2 4 5 7 9 11 */
    int t, q = state / 12, i;
    if (dt.key_now < 0 || state >= DT_NC)
        return 0;
    t = dt.key_now < 12 ? dt.key_now : (dt.key_now + 3) % 12;   /* a minor key: its relative major's notes */
    for (i = 0; i < QLEN[q]; i++)
        if (!(SCALE >> ((state % 12 + QIV[q][i] + 12 - t) % 12) & 1u))
            return 0;
    return 1;
}

/* the frame against every chord, and the path one frame on -> the chord DT_LAG frames ago */
static int dt_path(void)
{
    const float GAIN = 5.0f, CHANGE = 5.0f;
    float sim[DT_STATES], mean = 0.0f, var = 0.0f, best = -1e9f, sbest = -1.0f, ssecond = -1.0f, top;
    uint32_t f = dt.frames % (DT_LAG + 1u), l;
    int i, s, b = 0;
    for (i = 0; i < 12; i++)
        mean += dt.chroma[i] / 12.0f;
    for (i = 0; i < 12; i++)
        var += (dt.chroma[i] - mean) * (dt.chroma[i] - mean);
    var = fm_sqrtf(var + 1e-6f);
    for (s = 0; s < DT_NC; s++) {        /* the correlation with the chord's notes, and the bass on its root */
        int q = s / 12, r = s % 12, n = QLEN[q];
        float a = 0.0f;
        for (i = 0; i < n; i++)
            a += dt.chroma[(r + QIV[q][i]) % 12];
        a = (a - (float)n * mean) / (var * fm_sqrtf((float)n * (1.0f - (float)n / 12.0f)));
        a += 0.05f * dt.chroma[r] + 0.15f * dt.bass[r] + 0.055f * dt.bass[(r + QIV[q][2]) % 12] + QBIAS[q];
        if (dt_in_key(s))
            a += 0.03f;
        sim[s] = dt.simple && q > Q_MIN ? -9.0f : a;
        if (a > sbest)
            ssecond = s % 12 == b % 12 ? ssecond : sbest, sbest = a, b = s;
        else if (a > ssecond && s % 12 != b % 12)
            ssecond = a;
    }
    dt.margin = fm_clampf((sbest - ssecond) * 4.0f, 0.0f, 1.0f);
    sim[DT_NC] = dt.level < 0.0008f ? 3.0f     /* silence, or more noise than tones (drums, applause) */
                                          : 0.30f + 3.0f * fm_maxf(0.0f, 0.62f - dt.tonal);
    for (s = 0, i = 0; s < DT_STATES; s++)
        if (dt.score[s] > best)
            best = dt.score[s], i = s;
    top = -1e9f;
    for (s = 0; s < DT_STATES; s++) {
        float stay = dt.score[s], go = best - CHANGE;
        dt.back[f][s] = (uint8_t)(stay >= go ? s : i);
        dt.score[s] = fm_maxf(stay, go) + GAIN * sim[s];
        top = fm_maxf(top, dt.score[s]);
    }
    for (s = 0, b = 0; s < DT_STATES; s++) {
        dt.score[s] -= top;
        if (dt.score[s] >= 0.0f)
            b = s;
    }
    for (l = 0; l < DT_LAG && l < dt.frames; l++)
        b = dt.back[(dt.frames - l) % (DT_LAG + 1u)][b];
    return b;
}

/* the main loop, often: 1 when a frame was heard, its chord in *state and the time it is about in *at (input frames
 * at 44.1 kHz, on the render's count) */
static int dt_poll(int *state, uint32_t *at)
{
    uint32_t w = dt.w;
    if ((int32_t)(w - dt.next) < 0)
        return 0;
    if (w - dt.next > DT_RING - DT_N - DT_HOP)           /* the main loop was held up: from now on */
        dt.next = w;
    if (dt.next < DT_N) {                                /* (the first window fills) */
        dt.next += DT_HOP;
        return 0;
    }
    dt_spectrum(dt.next);
    if (dt.level >= 0.0008f) {
        dt_chroma();
        dt_key();
    } else {
        uint32_t i;
        for (i = 0; i < 12u; i++)
            dt.chroma[i] = dt.bass[i] = 0.0f;
    }
    *state = dt_path();
    *at = (dt.next - DT_N / 2u - DT_LAG * DT_HOP) * DT_DEC;
    dt.frames++;
    dt.next += DT_HOP;
    return 1;
}
