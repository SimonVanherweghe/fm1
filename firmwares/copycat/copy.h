/* SPDX-License-Identifier: MPL-2.0 */
/* Copycat's ear: a few seconds of music -> the notes of its lead -> a sound (voice.h) like one of them.
 *
 * The render keeps the last four seconds in a ring (cc_push: 22 kHz, mono). Stopped, the main loop works on them a small
 * step at a time (cc_step):
 *   1. the pitch every 20 ms: the note whose harmonics stand out most from the gaps between them;
 *   2. the notes: stretches of one pitch, each with a mark for how long, loud and alone it is;
 *   3. one note close up: where it starts, its vibrato, and each harmonic's level at up to eight moments. What sounds
 *      between the harmonics is not the lead's, and is taken off;
 *   4. the copy: a sound with those harmonics is played on Copycat's own voice, heard with this same ear and compared
 *      (each band's level at each moment, and how much it flutters). Then something is changed: how far the voices are
 *      apart, the harmonics by what they differ, the noise. What comes closer stays; the best one is the copy.
 * No platform calls: plain C. */
#pragma once
#include "voice.h"

#define CC_FS 22050.0f
#define CC_RING 88200u                   /* 4 s */
#define CC_N 2048u                       /* the FFT */
#define CC_HOP 441u                      /* 20 ms */
#define CC_FRAMES ((CC_RING - CC_N) / CC_HOP + 1u)
#define CC_PITCHES 193u                  /* A2 .. A6, a quarter of a semitone apart */
#define CC_NOTES 12u
#define CC_BANDS 28u
#define CC_MAXT 1.45f                    /* s of a note that are looked at */
#define CC_CONT 146u                     /* its pitch every 10 ms */
#define CC_TAPS 32u

enum { CC_LISTEN, CC_PITCH, CC_FIND, CC_START, CC_CURVE, CC_LEVELS, CC_BANDS_, CC_MAKE, CC_CHECK, CC_JUDGE, CC_DONE, CC_NONE };

typedef struct { uint16_t from, to; float hz, mark; } cc_note_t;   /* frames */

static CC_POOL int16_t cc_ring[CC_RING];
static struct {
    /* the render's */
    float taps[CC_TAPS], hist[CC_TAPS];
    uint32_t hpos, phase;
    volatile uint32_t w, got;            /* where it writes; samples there are, CC_RING at most */
    volatile uint8_t run;
    /* the main loop's */
    uint8_t state;
    uint32_t zero, len;                  /* the clip: where in the ring it begins, its samples */
    uint32_t i, k;                       /* where a state is */
    float hz[CC_FRAMES], sure[CC_FRAMES], loud[CC_FRAMES];
    cc_note_t note[CC_NOTES];
    uint32_t notes, pick;
    int8_t octave;                       /* the player's correction of the pitch */
    /* the note close up */
    float f0, begin, dur;                /* Hz; s in the clip */
    int16_t cents[CC_CONT];              /* its pitch against f0 */
    uint32_t nc;
    float vib_hz, vib_ct, vib_ph;
    uint32_t nk;
    float at[NK];
    float want[NK][NH], has[NK][NH], wt[NK];           /* power */
    float wantb[NK][CC_BANDS], hasb[NK][CC_BANDS], wtb[NK];
    float wantf[CC_BANDS], hasf[CC_BANDS], lastb[CC_BANDS], nf;
    float tone, gap;                     /* the note's power, and everything's */
    float trust[NK][CC_BANDS];           /* how much of a band is the note's, 0..1 */
    float full, best_full, flat, beat, still;
    /* the copy */
    uint32_t pass;
    float amp[NK][NH], best_amp[NK][NH];
    float cost, best;
    uint8_t thick, best_thick, noise, best_noise;
    sound_t s, out;
    float progress;
} cc;
static CC_POOL float cc_re[CC_N / 2u], cc_im[CC_N / 2u], cc_mag[CC_N / 2u + 1u];
static float cc_cos[CC_N / 4u + 1u];
static bank_t *cc_bank;                  /* the one the copies are made in (app.c: not the one that is played) */

/* ------------------------------------------------------------ capture --- */
static float cc_tcos(uint32_t k)         /* cos(2 pi k / N), k < N */
{
    const uint32_t q = CC_N / 4u;
    return k <= q ? cc_cos[k] : k <= 2u * q ? -cc_cos[2u * q - k] : k <= 3u * q ? -cc_cos[k - 2u * q] : cc_cos[4u * q - k];
}

static void cc_init(void)
{
    uint32_t i;
    float sum = 0.0f;
    for (i = 0; i <= CC_N / 4u; i++)
        cc_cos[i] = fm_cosf(FM_TWO_PI * (float)i / (float)CC_N);
    for (i = 0; i < CC_TAPS; i++) {      /* a low-pass at 10 kHz, Hann */
        float x = (float)i - 0.5f * (float)(CC_TAPS - 1u), c = 9900.0f / VFS;
        float s = fm_sinf(FM_TWO_PI * c * x) / (FM_PI * x);
        s *= 0.5f - 0.5f * fm_cosf(FM_TWO_PI * ((float)i + 0.5f) / (float)CC_TAPS);
        cc.taps[i] = s;
        sum += s;
    }
    for (i = 0; i < CC_TAPS; i++)
        cc.taps[i] /= sum;
    cc.state = CC_LISTEN;
    cc.run = 1;
}

typedef struct { float hist[CC_TAPS]; uint32_t pos, phase; } cc_half_t;

/* the render: n stereo frames, 24-bit */
static void cc_push(const int32_t *lr, uint32_t n)
{
    uint32_t i, k, w = cc.w;
    if (!cc.run)
        return;
    for (i = 0; i < n; i++) {
        cc.hist[cc.hpos] = (float)(lr[2u * i] >> 1) + (float)(lr[2u * i + 1u] >> 1);
        cc.hpos = (cc.hpos + 1u) % CC_TAPS;
        if ((cc.phase ^= 1u) == 0u) {
            float a = 0.0f;
            const uint32_t m = CC_TAPS - cc.hpos;
            for (k = 0; k < m; k++)
                a += cc.taps[k] * cc.hist[cc.hpos + k];
            for (; k < CC_TAPS; k++)
                a += cc.taps[k] * cc.hist[k - m];
            cc_ring[w] = (int16_t)fm_clampf(a * (1.0f / 256.0f), -32767.0f, 32767.0f);
            if (++w == CC_RING)
                w = 0;
            if (cc.got < CC_RING)
                cc.got = cc.got + 1u;
        }
    }
    cc.w = w;
}

static inline int16_t cc_at(int32_t i)   /* sample i of the clip */
{
    uint32_t p;
    if (i < 0 || i >= (int32_t)cc.len)
        return 0;
    p = cc.zero + (uint32_t)i;
    return cc_ring[p >= CC_RING ? p - CC_RING : p];
}

/* the music goes on being heard, but not kept, from here (cc.run is off: the render is done with the ring) */
static void cc_catch(void)
{
    cc.len = cc.got;
    cc.zero = cc.got < CC_RING ? (cc.w + CC_RING - cc.got) % CC_RING : cc.w;
    cc.i = 0;
    cc.notes = 0;
    cc.octave = 0;
    cc.progress = 0.0f;
    cc.state = CC_PITCH;
}

static void cc_listen(void)              /* the ring from the start again */
{
    cc.run = 0;
    cc.state = CC_LISTEN;
    cc.notes = 0;
    cc.w = cc.got = 0;
    cc.run = 1;
}

/* ----------------------------------------------------- where samples are --- */
/* the copy is made as it is listened to: the last 8192 samples of it, played on the voice */
#define CC_CP 8192u
static CC_POOL int16_t cc_cp[CC_CP];
static uint32_t cc_cpn;                  /* samples made */
static voice_t cc_voice;
static cc_half_t cc_half;

static void cc_copy_begin(void)
{
    uint32_t i;
    cc_cpn = 0;
    voice_start(&cc_voice, cc_bank, fm_log2f(cc.f0), 0.12f);
    for (i = 0; i < CC_TAPS; i++)
        cc_half.hist[i] = 0.0f;
    cc_half.pos = cc_half.phase = 0;
}
static void cc_copy_to(uint32_t end)
{
    float l[64], r[64];
    uint32_t i, k;
    while (cc_cpn < end) {
        for (i = 0; i < 64u; i++)
            l[i] = r[i] = 0.0f;
        if (cc_voice.on)
            voice_run(&cc_voice, cc_bank, l, r, 64, 1.0f);
        for (i = 0; i < 64u; i++) {
            cc_half.hist[cc_half.pos] = (l[i] + r[i]) * 0.5f;
            cc_half.pos = (cc_half.pos + 1u) % CC_TAPS;
            if (cc_half.phase ^= 1u)
                continue;
            {
                float a = 0.0f;
                const uint32_t m = CC_TAPS - cc_half.pos;
                for (k = 0; k < m; k++)
                    a += cc.taps[k] * cc_half.hist[cc_half.pos + k];
                for (; k < CC_TAPS; k++)
                    a += cc.taps[k] * cc_half.hist[k - m];
                cc_cp[cc_cpn++ % CC_CP] = (int16_t)fm_clampf(a * 32767.0f, -32767.0f, 32767.0f);
            }
        }
    }
}

/* n samples around time t (s from the note's start) of the original, or of the copy, Hann -> d, 1 full scale */
static float cc_win[1024];
static void cc_take(float *d, float t, uint32_t n, int copy)
{
    uint32_t i;
    if (copy) {
        int32_t from = (int32_t)(t * CC_FS) - (int32_t)n / 2;
        cc_copy_to((uint32_t)(from + (int32_t)n + 1));
        for (i = 0; i < n; i++, from++)
            d[i] = from < 0 ? 0.0f : (float)cc_cp[(uint32_t)from % CC_CP] * (1.0f / 32768.0f);
    } else {
        int32_t from = (int32_t)((cc.begin + t) * CC_FS) - (int32_t)n / 2;
        for (i = 0; i < n; i++)
            d[i] = (float)cc_at(from + (int32_t)i) * (1.0f / 32768.0f);
    }
    for (i = 0; i < n; i++)
        d[i] *= 0.5f - 0.5f * cc_tcos((uint32_t)(((float)i + 0.5f) * (float)CC_N / (float)n) & (CC_N - 1u));
}

/* the phasor of frequency hz in d, about its middle: amplitude 1 for a sine of 1 */
static void cc_probe(const float *d, uint32_t n, float hz, float *re, float *im)
{
    const float w = FM_TWO_PI * hz / CC_FS, c = fm_cosf(w), s = fm_sinf(w);
    float x, y, a = 0.0f, b = 0.0f;
    uint32_t i;
    x = fm_cosf(-w * ((float)(n / 2u)));
    y = fm_sinf(-w * ((float)(n / 2u)));
    for (i = 0; i < n; i++) {
        const float q = x * c - y * s;
        a += d[i] * x;
        b -= d[i] * y;
        y = x * s + y * c;
        x = q;
    }
    *re = a * 4.0f / (float)n;
    *im = b * 4.0f / (float)n;
}

static uint32_t cc_periods(float hz, float p, uint32_t least)
{
    uint32_t n = (uint32_t)(p * CC_FS / hz + 0.5f);
    n = n < least ? least : n > 1024u ? 1024u : n;
    return n & ~1u;
}

/* ---------------------------------------------------------------- FFT --- */
/* d's n samples (n <= CC_N, the rest 0) -> cc_mag, amplitude 1 a full-scale sine under a Hann window of n */
static void cc_fft(float (*get)(uint32_t), uint32_t n)
{
    const uint32_t h = CC_N / 2u;
    uint32_t i, j, len;
    for (i = 0; i < h; i++) {
        cc_re[i] = 2u * i < n ? get(2u * i) : 0.0f;
        cc_im[i] = 2u * i + 1u < n ? get(2u * i + 1u) : 0.0f;
    }
    for (i = 1, j = 0; i < h; i++) {
        uint32_t bit = h >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            float t = cc_re[i];
            cc_re[i] = cc_re[j], cc_re[j] = t;
            t = cc_im[i];
            cc_im[i] = cc_im[j], cc_im[j] = t;
        }
    }
    for (len = 2; len <= h; len <<= 1) {
        const uint32_t half = len >> 1, step = CC_N / len;
        for (j = 0; j < half; j++) {
            const float c = cc_tcos(j * step), s = -cc_tcos((j * step + 3u * CC_N / 4u) & (CC_N - 1u));
            for (i = j; i < h; i += len) {
                const uint32_t k = i + half;
                const float xr = cc_re[k] * c - cc_im[k] * s, xi = cc_re[k] * s + cc_im[k] * c;
                cc_re[k] = cc_re[i] - xr, cc_im[k] = cc_im[i] - xi;
                cc_re[i] += xr, cc_im[i] += xi;
            }
        }
    }
    cc_mag[0] = cc_mag[h] = 0.0f;
    for (i = 1; i < h; i++) {
        const float ar = 0.5f * (cc_re[i] + cc_re[h - i]), ai = 0.5f * (cc_im[i] - cc_im[h - i]);
        const float br = 0.5f * (cc_im[i] + cc_im[h - i]), bi = -0.5f * (cc_re[i] - cc_re[h - i]);
        const float c = cc_tcos(i), s = -cc_tcos((i + 3u * CC_N / 4u) & (CC_N - 1u));
        const float xr = ar + br * c - bi * s, xi = ai + br * s + bi * c;
        cc_mag[i] = fm_sqrtf(xr * xr + xi * xi + 1e-14f) * 4.0f / (float)n;
    }
}
static uint32_t cc_from;
static float cc_get_clip(uint32_t i)
{
    return (float)cc_at((int32_t)(cc_from + i)) * (1.0f / 32768.0f) * (0.5f - 0.5f * cc_tcos(i));
}
static float cc_get_win(uint32_t i) { return cc_win[i]; }

/* ------------------------------------------------------- 1. the pitch --- */
#define CC_HZ(p) (110.0f * fm_exp2f((float)(p) / 48.0f))
static CC_POOL float cc_sq[CC_N / 2u + 1u];

static float cc_peak(float hz)           /* the square root of the spectrum there: a bin's width of leeway */
{
    const float b = hz * (float)CC_N / CC_FS;
    const uint32_t k = (uint32_t)b;
    if (k + 1u >= CC_N / 2u)
        return 0.0f;
    return cc_sq[k] + (cc_sq[k + 1u] - cc_sq[k]) * (b - (float)k);
}

static void cc_pitch_frame(uint32_t fr)
{
    uint32_t i, p, h, bp = 0;
    float all = 1e-9f, best = 0.0f, e = 0.0f, s[3], x;
    static float sal[CC_PITCHES];
    cc_from = fr * CC_HOP;
    cc_fft(cc_get_clip, CC_N);
    for (i = 0; i <= CC_N / 2u; i++) {
        float m = cc_mag[i];
        if (i < 9u)                      /* (under 100 Hz: the bass and the kick) */
            m = 0.0f;
        e += m * m;
        cc_sq[i] = fm_sqrtf(m);
        if (i < 512u)
            all += m;
    }
    all = fm_sqrtf(all);
    for (p = 0; p < CC_PITCHES; p++) {
        const float hz = CC_HZ(p);
        float a = 0.0f, ww = 0.0f, below = cc_peak(hz * 0.5f);
        for (h = 1; h <= 12u && hz * ((float)h + 0.5f) < 6000.0f; h++) {
            const float w = fm_rsqrtf((float)h), up = cc_peak(hz * ((float)h + 0.5f));
            a += w * (cc_peak(hz * (float)h) - 0.5f * (below + up));
            ww += w * w;
            below = up;
        }
        sal[p] = a / (fm_sqrtf(ww) * all) * fm_minf(0.6f + 0.4f * (float)p / 80.0f, 1.0f);   /* (low: more likely the bass) */
        if (sal[p] > best)
            best = sal[p], bp = p;
    }
    x = 0.0f;
    if (bp > 0u && bp + 1u < CC_PITCHES) {
        s[0] = sal[bp - 1u], s[1] = sal[bp], s[2] = sal[bp + 1u];
        x = 0.5f * (s[0] - s[2]) / (s[0] - 2.0f * s[1] + s[2] - 1e-9f);
    }
    cc.hz[fr] = 110.0f * fm_exp2f(((float)bp + fm_clampf(x, -0.5f, 0.5f)) / 48.0f);
    cc.sure[fr] = best;
    cc.loud[fr] = e;
}

/* ------------------------------------------------------- 2. the notes --- */
static uint32_t cc_nframes(void) { return cc.len < CC_N ? 0u : (cc.len - CC_N) / CC_HOP + 1u; }

static void cc_note_add(uint32_t a, uint32_t b, float oct)   /* frames a .. b - 1 */
{
    float sure = 0.0f, loud = 0.0f, mark;
    uint32_t i, k;
    for (i = a; i < b; i++)
        sure += cc.sure[i], loud += cc.loud[i];
    sure /= (float)(b - a);
    loud /= (float)(b - a);
    if (b - a < 4u || sure < 0.16f || loud < 1e-7f)
        return;
    mark = sure * fm_sqrtf(fm_minf((float)(b - a) * 0.02f, 0.8f)) * fm_powf(loud, 0.15f);
    if (a < 3u)                          /* its start is not in the clip */
        mark *= 0.6f;
    k = cc.notes;
    if (k == CC_NOTES) {                 /* full: the weakest gives way */
        uint32_t w = 0;
        for (i = 1; i < CC_NOTES; i++)
            if (cc.note[i].mark < cc.note[w].mark)
                w = i;
        if (cc.note[w].mark >= mark)
            return;
        for (; w + 1u < CC_NOTES; w++)
            cc.note[w] = cc.note[w + 1u];
        k = CC_NOTES - 1u;
    } else {
        cc.notes++;
    }
    cc.note[k].from = (uint16_t)a;
    cc.note[k].to = (uint16_t)b;
    cc.note[k].hz = fm_exp2f(oct);
    cc.note[k].mark = mark;
}

static void cc_find(void)
{
    const uint32_t n = cc_nframes();
    uint32_t i, a = 0, open = 0, miss = 0, last = 0;
    float oct = 0.0f, top = 0.0f;
    cc.notes = 0;
    for (i = 0; i <= n; i++) {
        const float o = i < n ? fm_log2f(cc.hz[i]) : 0.0f;
        const int voiced = i < n && cc.sure[i] > 0.12f && cc.loud[i] > 1e-7f;
        const int same = open && voiced && fm_fabsf(o - oct) < 0.75f / 12.0f;
        /* the same pitch again, struck anew: the level climbs well over what it was */
        const int again = same && i > a + 5u && cc.loud[i] > 4.0f * cc.loud[i - 2u] && cc.loud[i - 2u] < 0.4f * top;
        if (same && !again) {
            oct += (o - oct) * 0.15f;
            top = fm_maxf(top, cc.loud[i]);
            last = i;
            miss = 0;
            continue;
        }
        if (open && !again && i < n && ++miss <= 2u)     /* (a drum over it) */
            continue;
        if (open)
            cc_note_add(a, last + 1u, oct);
        if (open && !again && miss)
            i = i < n ? last + 1u : i;   /* what was skipped may begin the next one */
        open = 0;
        miss = 0;
        if (i < n && cc.sure[i] > 0.12f && cc.loud[i] > 1e-7f) {
            open = 1;
            a = last = i;
            oct = fm_log2f(cc.hz[i]);
            top = cc.loud[i];
        }
    }
    cc.pick = 0;
    for (i = 1; i < cc.notes; i++)
        if (cc.note[i].mark > cc.note[cc.pick].mark)
            cc.pick = i;
}

/* ---------------------------------------------------- 3. one note close --- */
static float cc_comb(float t, float f0)  /* the power of its first harmonics at t */
{
    const uint32_t n = cc_periods(f0, 4.0f, 200);
    float e = 0.0f, a, b;
    uint32_t h;
    cc_take(cc_win, t, n, 0);
    for (h = 1; h <= 6u && f0 * (float)h < 9500.0f; h++) {
        cc_probe(cc_win, n, f0 * (float)h, &a, &b);
        e += a * a + b * b;
    }
    return e;
}

static float cc_turns(float y, float x)  /* the angle of (x, y), in turns, -0.5 .. 0.5 */
{
    const float ax = fm_fabsf(x), ay = fm_fabsf(y), t = fm_minf(ax, ay) / (fm_maxf(ax, ay) + 1e-20f);
    float a = t * (0.125f + (1.0f - t) * (0.0389f + 0.0106f * t));
    if (ay > ax)
        a = 0.25f - a;
    if (x < 0.0f)
        a = 0.5f - a;
    return y < 0.0f ? -a : a;
}

/* how much of the note is there at t, 0..1: each of its first harmonics against what it is later (ref). Most of them have
 * to be there: a note before it shares one or two */
static float cc_there(float t, const float ref[8])
{
    const uint32_t n = cc_periods(cc.f0, 4.0f, 200);
    float s = 0.0f, w = 0.0f, a, b, top = 1e-12f;
    uint32_t h;
    cc_take(cc_win, t, n, 0);
    for (h = 0; h < 8u; h++)
        top = fm_maxf(top, ref[h]);
    for (h = 0; h < 8u; h++) {
        if (ref[h] < 0.001f * top)
            continue;
        cc_probe(cc_win, n, cc.f0 * (float)(h + 1u), &a, &b);
        s += fm_minf(fm_sqrtf((a * a + b * b) / ref[h]), 1.0f);
        w += 1.0f;
    }
    return s / w;
}

/* where the note starts and ends */
static void cc_start(void)
{
    const cc_note_t *n = &cc.note[cc.pick];
    const float mid = (0.5f * (float)CC_N) / CC_FS, a = (float)(n->from * CC_HOP) / CC_FS + mid,
                b = (float)((n->to - 1u) * CC_HOP) / CC_FS + mid, len = fm_minf(b - a, 0.12f);
    float t, ref[8], x, y;
    uint32_t h, i, np;
    cc.f0 = n->hz * fm_exp2f((float)cc.octave);
    cc.begin = 0.0f;
    np = cc_periods(cc.f0, 4.0f, 200);
    for (h = 0; h < 8u; h++)
        ref[h] = 0.0f;
    for (i = 0; i < 4u; i++) {
        cc_take(cc_win, a + len * (0.4f + 0.2f * (float)i), np, 0);
        for (h = 0; h < 8u && cc.f0 * (float)(h + 1u) < 9500.0f; h++) {
            cc_probe(cc_win, np, cc.f0 * (float)(h + 1u), &x, &y);
            ref[h] += 0.25f * (x * x + y * y);
        }
    }
    for (t = a + 0.4f * len; t > a - 0.1f && t > 0.0f; t -= 0.004f)
        if (cc_there(t, ref) < 0.42f)
            break;
    cc.begin = fm_maxf(t + 0.004f, 0.0f);
    for (i = 0; i < 4u; i++) {           /* its end, against its last part */
        cc_take(cc_win, b - cc.begin - len * (0.2f + 0.2f * (float)i), np, 0);
        for (h = 0; h < 8u; h++) {
            if (!i)
                ref[h] = 0.0f;
            if (cc.f0 * (float)(h + 1u) >= 9500.0f)
                continue;
            cc_probe(cc_win, np, cc.f0 * (float)(h + 1u), &x, &y);
            ref[h] += 0.25f * (x * x + y * y);
        }
    }
    for (t = b - cc.begin - 0.4f * len; t < b - cc.begin + 0.06f; t += 0.005f)
        if (cc_there(t, ref) < 0.5f)
            break;
    cc.dur = fm_clampf(t - 0.012f, 0.06f, CC_MAXT);
    cc.i = 0;
    cc.nc = (uint32_t)(cc.dur * 100.0f);
    cc.nc = cc.nc < 4u ? 4u : cc.nc > CC_CONT ? CC_CONT : cc.nc;
}

static float cc_bend(float t)            /* the original's pitch at t, against f0 */
{
    float x = t * 100.0f, a;
    uint32_t i;
    if (x < 0.0f)
        x = 0.0f;
    i = (uint32_t)x;
    if (i + 1u >= cc.nc)
        return fm_exp2f((float)cc.cents[cc.nc - 1u] / 1200.0f);
    a = (float)cc.cents[i] + (float)(cc.cents[i + 1u] - cc.cents[i]) * (x - (float)i);
    return fm_exp2f(a / 1200.0f);
}

/* the pitch 10 ms by 10 ms: how the first harmonics' phases run away from f0's */
static void cc_curve(uint32_t i)
{
    const float t = 0.01f * (float)i, dt = 0.005f;
    const uint32_t n = cc_periods(cc.f0, 5.0f, 330);
    float a[4], b[4], num = 0.0f, den = 1e-12f, x, y;
    uint32_t h;
    cc_take(cc_win, t - 0.5f * dt, n, 0);
    for (h = 1; h <= 4u; h++)
        cc_probe(cc_win, n, cc.f0 * (float)h, &a[h - 1u], &b[h - 1u]);
    cc_take(cc_win, t + 0.5f * dt, n, 0);
    for (h = 1; h <= 4u; h++) {
        float d, w, base = cc.f0 * (float)h * (float)((int32_t)((cc.begin + t + 0.5f * dt) * CC_FS) - (int32_t)((cc.begin + t - 0.5f * dt) * CC_FS)) / CC_FS;
        if (cc.f0 * (float)h > 9000.0f)
            break;
        cc_probe(cc_win, n, cc.f0 * (float)h, &x, &y);
        d = cc_turns(y * a[h - 1u] - x * b[h - 1u], x * a[h - 1u] + y * b[h - 1u]) - base;
        d -= fm_floorf(d + 0.5f);
        w = fm_minf(x * x + y * y, a[h - 1u] * a[h - 1u] + b[h - 1u] * b[h - 1u]);
        num += w * (float)h * d / dt;
        den += w * (float)(h * h);
    }
    x = 1.0f + num / den / cc.f0;
    cc.cents[i] = (int16_t)(1200.0f * fm_log2f(fm_clampf(x, 0.93f, 1.075f)));
}

static void cc_vibrato(void)             /* the curve -> f0 itself, and a vibrato if there is one */
{
    int32_t med[CC_CONT];
    uint32_t i, j;
    float mean, best = 0.0f, hz, all = 1e-3f, sl = 0.0f, sx = 0.0f;
    const uint32_t from = cc.nc > 24u ? 8u : 0u, n = cc.nc - from;
    const float mid = 0.5f * (float)(n - 1u);
    for (i = 1; i + 1u < cc.nc; i++) {   /* a stray value: its neighbours' middle */
        int32_t a = cc.cents[i - 1u], b = cc.cents[i], c = cc.cents[i + 1u];
        cc.cents[i] = (int16_t)(a > b ? (b > c ? b : a > c ? c : a) : (a > c ? a : b > c ? c : b));
    }
    for (i = 0; i < n; i++) {
        int32_t v = cc.cents[from + i];
        for (j = i; j > 0u && med[j - 1u] > v; j--)
            med[j] = med[j - 1u];
        med[j] = v;
    }
    mean = 0.0f;                         /* the middle half's mean */
    for (i = n / 4u, j = 0; i < n - n / 4u; i++, j++)
        mean += (float)med[i];
    mean /= (float)j;
    cc.f0 *= fm_exp2f(mean / 1200.0f);
    for (i = 0; i < cc.nc; i++)
        cc.cents[i] = (int16_t)clamp((int32_t)((float)cc.cents[i] - mean), -120, 120);
    cc.vib_hz = 5.5f;
    cc.vib_ct = cc.vib_ph = 0.0f;
    if (n < 26u)
        return;
    for (i = 0; i < n; i++) {
        sl += (float)cc.cents[from + i] * ((float)i - mid);
        sx += ((float)i - mid) * ((float)i - mid);
    }
    sl /= sx;
    for (i = 0; i < n; i++) {
        const float v = (float)cc.cents[from + i] - sl * ((float)i - mid);
        all += v * v;
    }
    for (hz = 3.5f; hz < 8.6f; hz += 0.1f) {
        float a = 0.0f, b = 0.0f, e, ct;
        for (i = 0; i < n; i++) {
            const float v = (float)cc.cents[from + i] - sl * ((float)i - mid), p = FM_TWO_PI * hz * 0.01f * (float)(from + i);
            a += v * fm_sinf(p);
            b += v * fm_cosf(p);
        }
        a *= 2.0f / (float)n;
        b *= 2.0f / (float)n;
        e = 0.5f * (a * a + b * b) * (float)n / all;
        ct = fm_sqrtf(a * a + b * b);
        if (e > best && hz * (float)n * 0.01f > 1.3f) {
            best = e;
            cc.vib_hz = hz;
            cc.vib_ct = ct;
            cc.vib_ph = cc_turns(b, a);
        }
    }
    if (best < 0.5f || cc.vib_ct < 6.0f)
        cc.vib_ct = 0.0f;
}

static const uint16_t CC_AT[NK] = {0, 15, 40, 90, 180, 340, 620, 1100};
static void cc_moments(void)
{
    uint32_t k;
    for (k = 0; k < NK && (k < 2u || (float)CC_AT[k] * 0.001f < cc.dur * 0.86f); k++)
        cc.at[k] = (float)CC_AT[k] * 0.001f;
    if (k == NK)
        k--;
    cc.at[k++] = cc.dur;
    cc.nk = k;
}
/* how much time t belongs to moment k */
static float cc_share(uint32_t k, float t)
{
    if (k && t < cc.at[k])
        return t <= cc.at[k - 1u] ? 0.0f : (t - cc.at[k - 1u]) / (cc.at[k] - cc.at[k - 1u]);
    if (k + 1u < cc.nk && t > cc.at[k])
        return t >= cc.at[k + 1u] ? 0.0f : (cc.at[k + 1u] - t) / (cc.at[k + 1u] - cc.at[k]);
    return t == cc.at[k] || (k == 0u && t < cc.at[0]) || (k + 1u == cc.nk) ? 1.0f : 0.0f;
}
static uint32_t cc_nh(void)
{
    uint32_t n = (uint32_t)(9900.0f / cc.f0);
    return n > NH ? NH : n < 1u ? 1u : n;
}
/* the times looked at: close together at the start */
static float cc_time(uint32_t i) { return i < 12u ? 0.005f * (float)i : 0.06f + 0.0125f * (float)(i - 12u); }

/* the harmonics around time number i, into p (and what sounds between them taken off) */
static int cc_levels(uint32_t i, float p[NK][NH], int copy)
{
    const float t = cc_time(i);
    const uint32_t n = cc_periods(cc.f0, 4.0f, 264), nh = cc_nh();
    float f, a, b, gap, was, e;
    uint32_t h, k;
    if (i == 0u) {
        for (k = 0; k < NK; k++)
            for (cc.wt[k] = 0.0f, h = 0; h < NH; h++)
                p[k][h] = 0.0f;
        if (!copy)
            cc.tone = cc.gap = 0.0f;
    }
    if (t > cc.dur)
        return 0;
    f = cc.f0 * (copy ? fm_exp2f(cc.vib_ct / 1200.0f * fm_clampf(t * 5.0f, 0.0f, 1.0f)
                                 * fm_sinf(FM_TWO_PI * (cc.vib_ph + cc.vib_hz * t)))
                      : cc_bend(t));
    cc_take(cc_win, t, n, copy);
    if (!copy)
        for (e = 0.0f, h = 0; h < n; h++)
            cc.gap += cc_win[h] * cc_win[h] * 5.3333f / (float)n;
    cc_probe(cc_win, n, f * 0.5f, &a, &b);
    was = a * a + b * b;
    for (k = 0; k < cc.nk; k++)
        cc.wt[k] += cc_share(k, t);
    for (h = 1; h <= nh; h++) {
        cc_probe(cc_win, n, f * (float)h, &a, &b);
        e = a * a + b * b;
        cc_probe(cc_win, n, f * ((float)h + 0.5f), &a, &b);
        gap = a * a + b * b;
        e = fm_maxf(e - 0.5f * (was + gap), 0.0f);
        if (!copy)
            cc.tone += e;
        was = gap;
        for (k = 0; k < cc.nk; k++)
            p[k][h - 1u] += e * cc_share(k, t);
    }
    return 1;
}

/* ------------------------------------------------------ 4. the compare --- */
static uint16_t cc_edge[CC_BANDS + 1u];
static void cc_bands(uint32_t i, float p[NK][CC_BANDS], float *flut, int copy)
{
    const float t = 0.012f * (float)i;
    uint32_t b, k, j;
    if (i == 0u) {
        for (b = 0; b <= CC_BANDS; b++) {    /* 120 Hz .. 10 kHz, a quarter octave or so each */
            uint32_t e = (uint32_t)(120.0f * fm_exp2f(6.38f * (float)b / (float)CC_BANDS) * (float)CC_N / CC_FS);
            cc_edge[b] = (uint16_t)(b && e <= cc_edge[b - 1u] ? cc_edge[b - 1u] + 1u : e);
        }
        for (k = 0; k < NK; k++)
            for (cc.wtb[k] = 0.0f, b = 0; b < CC_BANDS; b++)
                p[k][b] = 0.0f;
        for (b = 0; b < CC_BANDS; b++)
            flut[b] = 0.0f;
        cc.nf = 0.0f;
    }
    cc_take(cc_win, t, 1024, copy);
    cc_fft(cc_get_win, 1024);
    for (k = 0; k < cc.nk; k++)
        cc.wtb[k] += cc_share(k, t);
    for (b = 0; b < CC_BANDS; b++) {
        float e = 1e-12f, d;
        for (j = cc_edge[b]; j < cc_edge[b + 1u]; j++)
            e += cc_mag[j] * cc_mag[j];
        for (k = 0; k < cc.nk; k++)
            p[k][b] += e * cc_share(k, t);
        d = 3.0103f * fm_log2f(e);
        if (i > 3u)
            flut[b] += fm_minf(fm_fabsf(d - cc.lastb[b]), 12.0f);
        cc.lastb[b] = d;
    }
    if (i > 3u)
        cc.nf += 1.0f;
}

/* a loud band hides the ones beside it: 4 dB a band downwards, 3 upwards */
static void cc_hide(float p[NK][CC_BANDS])
{
    uint32_t k, b;
    for (k = 0; k < cc.nk; k++) {
        for (b = 1; b < CC_BANDS; b++)
            p[k][b] = fm_maxf(p[k][b], p[k][b - 1u] * 0.5f);
        for (b = CC_BANDS - 1u; b > 0u; b--)
            p[k][b - 1u] = fm_maxf(p[k][b - 1u], p[k][b] * 0.4f);
    }
}

/* how much of each band is the note's own: its harmonics' power there, against all there is */
static void cc_trust(void)
{
    const uint32_t nh = cc_nh();
    uint32_t k, b, h;
    for (k = 0; k < cc.nk; k++)
        for (b = 0; b < CC_BANDS; b++)
            cc.trust[k][b] = 0.0f;
    for (h = 1; h <= nh; h++) {
        const uint32_t j = (uint32_t)(cc.f0 * (float)h * (float)CC_N / CC_FS + 0.5f);
        for (b = 0; b + 1u < CC_BANDS && j >= cc_edge[b + 1u]; b++)
            ;
        for (k = 0; k < cc.nk; k++)
            cc.trust[k][b] += 3.0f * cc.want[k][h - 1u] / (cc.wt[k] + 1e-6f);
    }
    cc_hide(cc.trust);
    for (k = 0; k < cc.nk; k++)
        for (b = 0; b < CC_BANDS; b++)
            cc.trust[k][b] = fm_clampf(1.4f * cc.trust[k][b] / cc.wantb[k][b] - 0.2f, 0.02f, 1.0f);
}

/* how far the copy is from the original, in dB: each band at each moment, the loud ones counted most, and only as far as
 * they are the note's; or (full) whatever they are */
static float cc_compare(int full)
{
    float top = 1e-12f, topc = 1e-12f, sw = 1e-6f, sd = 0.0f, g = 0.0f, fw = 1e-6f, fd = 0.0f;
    uint32_t k, b, pass;
    for (k = 0; k < cc.nk; k++)
        for (b = 0; b < CC_BANDS; b++)
            top = fm_maxf(top, cc.wantb[k][b] * cc.trust[k][b]), topc = fm_maxf(topc, cc.hasb[k][b]);
    for (pass = 0; pass < 2u; pass++) {
        sw = 1e-6f;
        sd = 0.0f;
        for (k = 0; k < cc.nk; k++) {
            const float span = fm_sqrtf(k + 1u < cc.nk ? cc.at[k + 1u] - cc.at[k] + 0.02f : 0.1f);
            for (b = 0; b < CC_BANDS; b++) {
                const float x = 3.0103f * fm_log2f(cc.wantb[k][b] / top + 1e-5f), y = 3.0103f * fm_log2f(cc.hasb[k][b] / topc + 1e-5f);
                const float w = span * fm_clampf((fm_maxf(x, y) + 42.0f) / 42.0f, 0.0f, 1.0f) * (full ? 1.0f : cc.trust[k][b]);
                sw += w;
                sd += w * (pass ? fm_fabsf(x - y - g) : x - y);
            }
        }
        if (!pass)
            g = sd / sw;
    }
    for (b = 0; b < CC_BANDS; b++) {     /* the flutter */
        float e = 1e-12f, tr = 0.0f;
        for (k = 0; k < cc.nk; k++) {
            e = fm_maxf(e, cc.wantb[k][b]);
            tr += (full ? 1.0f : cc.trust[k][b]) / (float)cc.nk;
        }
        e = fm_clampf((3.0103f * fm_log2f(e / top) + 36.0f) / 36.0f, 0.0f, 1.0f) * tr;
        fw += e;
        fd += e * fm_fabsf(cc.wantf[b] - cc.hasf[b]);
    }
    cc.flat = sd / sw;
    cc.beat = fd / fw;
    return sd / sw + 0.7f * fd / fw;
}

/* the mean flutter of the note's bands */
static float cc_flutter(const float *f)
{
    float s = 0.0f, w = 1e-6f, t;
    uint32_t k, b;
    for (b = 0; b < CC_BANDS; b++) {
        for (t = 0.0f, k = 0; k < cc.nk; k++)
            t += cc.trust[k][b];
        s += t * f[b];
        w += t;
    }
    return s / w;
}

/* voices beside each other beat: what a harmonic is at one moment is chance, so its moments past the start share */
static void cc_blend(float p[NK][NH])
{
    float e[NK], q[NK];
    uint32_t k, h, j;
    for (k = 0; k < cc.nk; k++)
        for (e[k] = 1e-14f, h = 0; h < NH; h++)
            e[k] += p[k][h];
    for (h = 0; h < NH; h++) {
        for (k = 3; k < cc.nk; k++) {
            float s = 0.0f, w = 0.0f;
            for (j = 3; j < cc.nk; j++) {
                const float c = j == k ? 1.0f : j + 1u == k || k + 1u == j ? 0.8f : 0.4f;
                s += c * p[j][h] / e[j];
                w += c;
            }
            q[k] = s / w * e[k];
        }
        for (k = 3; k < cc.nk; k++)
            p[k][h] = q[k];
    }
}

static const uint8_t CC_THICK[5] = {0, 6, 13, 22, 34};
#define CC_PASSES 12u                    /* 5 of thickness, 4 of the harmonics, 3 of noise */

static void cc_make(void)                /* cc.amp and the rest -> cc.s */
{
    float top = 1e-9f;
    uint32_t k, h;
    sound_t *s = &cc.s;
    for (k = 0; k < cc.nk; k++)
        for (h = 0; h < NH; h++)
            top = fm_maxf(top, cc.amp[k][h]);
    s->nk = (uint8_t)cc.nk;
    s->f0 = cc.f0;
    for (k = 0; k < NK; k++) {
        s->at[k] = k < cc.nk ? (uint16_t)(cc.at[k] * 1000.0f + 0.5f) : 0u;
        for (h = 0; h < NH; h++)
            s->amp[k][h] = k < cc.nk ? amp_code(cc.amp[k][h] / top) : 0u;
    }
    s->thick = cc.thick;
    s->noise = cc.noise;
    s->vib_ct = (uint8_t)(cc.vib_ct + 0.5f);
    s->vib_hz10 = (uint8_t)(cc.vib_hz * 10.0f + 0.5f);
    s->vib_ph = (int8_t)(int32_t)(cc.vib_ph * 255.0f);
}

static float cc_power(const float p[NK][NH], uint32_t k)
{
    float e = 1e-14f;
    uint32_t h;
    for (h = 0; h < NH; h++)
        e += p[k][h];
    return e;
}

static void cc_first(void)               /* the first copy: the harmonics as they were heard; their phases; the end */
{
    const uint32_t nh = cc_nh();
    float t, a, b, a1 = 0.0f, best = 0.0f, e, e0;
    uint32_t k, h, n = cc_periods(cc.f0, 4.0f, 264), loud = 0;
    for (k = 0; k < cc.nk; k++) {
        for (h = 0; h < NH; h++)
            cc.amp[k][h] = fm_sqrtf(cc.want[k][h] / (cc.wt[k] + 1e-6f));
        e = cc_power(cc.want, k) / (cc.wt[k] + 1e-6f);
        if (k && e > best)
            best = e, loud = k;
    }
    t = cc.at[loud];
    cc_take(cc_win, t, n, 0);
    for (h = 1; h <= NH; h++) {
        cc.s.phase[h - 1u] = 0;
        if (h > nh)
            continue;
        cc_probe(cc_win, n, cc.f0 * cc_bend(t) * (float)h, &a, &b);
        e = cc_turns(b, a) + 0.25f;      /* (a cosine's phase, for the sine table) */
        if (h == 1u)
            a1 = e;
        e -= a1 * (float)h;
        e -= fm_floorf(e);
        cc.s.phase[h - 1u] = (int8_t)(uint8_t)(uint32_t)(e * 255.9f);
    }
    /* held past the end of what was heard: does it go on falling? */
    cc.s.fall = 0;
    if (cc.dur > 0.12f) {
        const float d = cc.dur * 0.45f;
        e0 = cc_comb(cc.dur * 0.5f, cc.f0) + cc_comb(cc.dur * 0.42f, cc.f0);
        e = cc_comb(cc.dur * 0.95f, cc.f0) + cc_comb(cc.dur * 0.87f, cc.f0);
        e = 3.0103f * fm_log2f((e0 + 1e-14f) / (e + 1e-14f)) / d;
        if (e > 9.0f)
            cc.s.fall = (uint8_t)(e > 200.0f ? 200.0f : e);
    }
    /* and let go: the 20 dB it falls after its end, if that can be heard */
    e0 = cc_comb(cc.dur, cc.f0) + 1e-14f;
    for (t = 0.03f; t < 0.6f; t += 0.02f)
        if (cc_comb(cc.dur + t, cc.f0) < 0.03f * e0)
            break;
    cc.s.rel = (uint16_t)(t < 0.6f ? 40.0f + t * 1000.0f : 200.0f);
    cc.s.tune = 0;
    e = 12.0f * fm_log2f(cc.f0 / 440.0f);
    e -= fm_floorf(e + 0.5f);
    cc.s.tune = (int8_t)(int32_t)(e * 100.0f);
    cc.s.alone = (uint8_t)(100.0f * fm_clampf(cc.tone / (cc.gap + 1e-14f), 0.0f, 1.0f));
    cc.s.bright = 0;
    cc.s.attack = 0;
    cc.s.used = 1;
    cc.pass = 0;
    cc.best = 1e9f;
    cc.thick = CC_THICK[0];
    cc.noise = cc.best_noise = 0;
}

static void cc_judge(void)               /* a copy was heard: is it better, and what to try next */
{
    const uint32_t nh = cc_nh();
    uint32_t k, h, b;
    for (b = 0; b < CC_BANDS; b++)
        cc.hasf[b] /= cc.nf + 1e-6f;
    cc_hide(cc.hasb);
    cc.cost = cc_compare(0);
    cc.full = cc_compare(1);
    if (cc.pass < 5u) {                  /* how thick: is there more flutter than one voice makes, and whose is most alike */
        const float x = cc.pass ? 0.35f * cc.flat + cc.beat : 0.0f;
        if (!cc.pass)
            cc.still = cc_flutter(cc.wantf) - cc_flutter(cc.hasf);
        if (!cc.pass || (cc.still > 1.0f && (cc.best_thick == 0u || x < cc.best))) {
            cc.best = x;
            cc.best_thick = cc.thick;
        }
        cc.thick = ++cc.pass < 5u ? CC_THICK[cc.pass] : cc.best_thick;
        if (cc.pass < 5u && cc.still <= 1.0f)
            cc.pass = 5u, cc.thick = 0;
        if (cc.pass == 5u) {
            cc.best = cc.best_full = 1e9f;
            if (cc.thick) {
                cc_blend(cc.want);
                for (k = 0; k < cc.nk; k++)
                    for (h = 0; h < NH; h++)
                        cc.amp[k][h] = fm_sqrtf(cc.want[k][h] / (cc.wt[k] + 1e-6f));
            }
        }
        return;
    }
    /* (noise by all that is heard, when the note is alone) */
    if (cc.noise ? cc.full < cc.best_full - 0.25f : cc.cost < cc.best) {
        cc.best = cc.noise ? fm_minf(cc.best, cc.cost) : cc.cost;
        cc.best_full = cc.full;
        cc.best_noise = cc.noise;
        cc.out = cc.s;
        for (k = 0; k < NK; k++)
            for (h = 0; h < NH; h++)
                cc.best_amp[k][h] = cc.amp[k][h];
    }
    cc.pass++;
    if (cc.pass == 9u && cc.s.alone < 90u)
        cc.pass = CC_PASSES;
    if (cc.pass >= CC_PASSES)
        return;
    if (cc.pass <= 8u) {                 /* the harmonics: by what they differ */
        float ew = 0.0f, eh = 0.0f, g;
        if (cc.thick)
            cc_blend(cc.has);
        for (k = 0; k < cc.nk; k++)
            ew += cc_power(cc.want, k), eh += cc_power(cc.has, k);
        g = ew / eh;
        for (k = 0; k < cc.nk; k++)
            for (h = 0; h < nh; h++) {
                const float w = cc.want[k][h] + 1e-6f * ew, c = cc.has[k][h] * g + 1e-6f * ew;
                cc.amp[k][h] = fm_maxf(cc.amp[k][h], 1e-7f) * fm_clampf(fm_powf(w / c, 0.35f), 0.4f, 2.5f);
            }
        return;
    }
    cc.noise = (uint8_t)(cc.pass == 9u ? 38u : cc.pass == 10u ? 50u : 62u);   /* (a little breath, kept only if it brings it nearer) */
    for (k = 0; k < NK; k++)
        for (h = 0; h < NH; h++)
            cc.amp[k][h] = cc.best_amp[k][h];
    cc.thick = cc.best_thick;
}

static uint8_t cc_score(float cost) { return (uint8_t)fm_clampf(100.0f * fm_exp2f(-cost / 9.0f) + 0.5f, 0.0f, 100.0f); }

/* the sound's name, from what it is like */
static void cc_name(sound_t *s)
{
    float a[NH], even = 0.0f, odd = 1e-9f, low, cen = 0.0f, all = 1e-9f;
    uint32_t h, k = s->nk > 3u ? 2u : s->nk - 1u, i = 0, j;
    const char *w[3] = {"", "SAW", ""};
    for (h = 0; h < NH; h++) {
        a[h] = amp_of(s->amp[k][h]);
        all += a[h];
        cen += a[h] * (float)(h + 1u);
        if (h && h < 9u)
            *(h & 1u ? &even : &odd) += a[h];
    }
    cen /= all;
    low = a[0] / all;
    if (low > 0.72f)
        w[1] = "SINE";
    else if (even < 0.3f * odd && odd > 0.1f * a[0])
        w[1] = "SQUARE";
    else if (cen < 3.0f)
        w[1] = "SOFT";
    else if (cen > 11.0f)
        w[1] = "BRIGHT";
    if (s->thick >= 13u)
        w[0] = "WIDE ";
    w[2] = s->fall > 25u ? " PLUCK" : s->vib_ct > 9u ? " VIBRATO" : " LEAD";
    for (j = 0; j < 3u; j++)
        while (*w[j] && i < sizeof s->name - 1u)
            s->name[i++] = *w[j]++;
    s->name[i] = 0;
}

static void cc_choose(uint32_t n)        /* note n of the ones found: copy that one */
{
    cc.pick = n;
    cc.state = CC_START;
}

/* one small step of the work; 1 while there is more */
static int cc_step(void)
{
    uint32_t k, b;
    switch (cc.state) {
    case CC_PITCH:
        if (cc.i < cc_nframes()) {
            cc_pitch_frame(cc.i++);
            cc.progress = 0.25f * (float)cc.i / (float)cc_nframes();
        } else {
            cc.state = CC_FIND;
        }
        return 1;
    case CC_FIND:
        cc_find();
        cc.state = cc.notes ? CC_START : CC_NONE;
        return cc.notes != 0u;
    case CC_START:
        cc_start();
        cc.state = CC_CURVE;
        return 1;
    case CC_CURVE:
        if (cc.i < cc.nc) {
            cc_curve(cc.i++);
            return 1;
        }
        cc_vibrato();
        cc_moments();
        cc.i = 0;
        cc.progress = 0.3f;
        cc.state = CC_LEVELS;
        return 1;
    case CC_LEVELS:
        if (!cc_levels(cc.i++, cc.want, 0)) {
            cc.i = 0;
            cc_first();
            cc.state = CC_BANDS_;
        }
        return 1;
    case CC_BANDS_:
        if (0.012f * (float)cc.i <= cc.dur) {
            cc_bands(cc.i++, cc.wantb, cc.wantf, 0);
            return 1;
        }
        for (k = 0; k < cc.nk; k++)
            for (b = 0; b < CC_BANDS; b++)
                cc.wantb[k][b] /= cc.wtb[k] + 1e-6f;
        for (b = 0; b < CC_BANDS; b++)
            cc.wantf[b] /= cc.nf + 1e-6f;
        cc_hide(cc.wantb);
        cc_trust();
        cc.i = 0;
        cc_make();
        cc.state = CC_MAKE;
        return 1;
    case CC_MAKE:
        if (cc.i < cc.nk) {
            bank_wave(cc_bank, &cc.s, cc.i++);
            return 1;
        }
        bank_end(cc_bank, &cc.s);
        cc_copy_begin();
        cc.i = 0;
        cc.k = 0;
        cc.state = CC_CHECK;
        return 1;
    case CC_CHECK:                       /* the harmonics first, then the bands: the copy played twice */
        if (!cc.k) {
            if (cc.pass >= 5u && cc_levels(cc.i, cc.has, 1)) {
                cc.i++;
                return 1;
            }
            cc.k = 1;
            cc.i = 0;
            cc_copy_begin();
            return 1;
        }
        if (0.012f * (float)cc.i <= cc.dur) {
            cc_bands(cc.i++, cc.hasb, cc.hasf, 1);
            return 1;
        }
        for (k = 0; k < cc.nk; k++)
            for (b = 0; b < CC_BANDS; b++)
                cc.hasb[k][b] /= cc.wtb[k] + 1e-6f;
        cc_judge();
        cc.progress = 0.35f + 0.65f * (float)cc.pass / (float)CC_PASSES;
        cc.i = 0;
        if (cc.pass < CC_PASSES) {
            cc_make();
            cc.state = CC_MAKE;
            return 1;
        }
        cc.out.score = cc_score(cc.best);
        cc_name(&cc.out);
        cc.state = CC_DONE;
        return 0;
    default:
        return 0;
    }
}
