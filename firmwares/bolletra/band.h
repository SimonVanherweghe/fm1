/* SPDX-License-Identifier: MPL-2.0 */
/* The band: plays the pieces of tunes.h (one at a time, and an effect over it), on twenty voices, a drum kit, a crowd and
 * a rolling ball, in a small room. The main loop asks for things through a queue (band_ask); the render plays. */
#include "fastmath.h"

#define RATE 44100.0f
#define NSTYLE 3u
enum { M_OFF, M_IDLE, M_AIM, M_ROLL, M_WOW, M_OOH, M_HIT, M_PIT, M_TAPE, M_WIN, NMOMENT };
#include "tunes.h"

static const struct {
    const char *name;
    uint8_t lead, harm, bass;
    const piece_t *idle, *aim, *roll;
} STYLES[NSTYLE] = {
    {"FAIRGROUND", I_ACC, I_ACCH, I_TUBA, &IDLE_FAIR, &AIM_FAIR, &ROLL_FAIR},
    {"WESTERN", I_BRASS, I_GTR, I_GTR, &IDLE_WEST, &AIM_WEST, &ROLL_WEST},
    {"CINEMA", I_BRASS, I_PAD, I_LOW, &IDLE_FILM, &AIM_FILM, &ROLL_FILM}};
#define NVAR 3u
static const piece_t *const RESULT[4][NVAR] = {{&WOW1, &WOW2, &WOW3}, {&OOH1, &OOH2, &OOH3}, {&HIT1, &HIT2, &HIT3},
                                              {&PIT1, &PIT2, &PIT3}};

/* ------------------------------------------------------ the instruments --- */
enum { W_SAW, W_PULSE, W_FM };           /* W_SAW and W_PULSE: two, detuned */
typedef struct {
    float level, att, dec, sus, rel;     /* seconds; dec: to a third of the way to sus */
    float det, cut, env, damp;           /* the filter: Hz open, Hz more at the note's start; damping (2: none, 0.5: sings) */
    float vib, vrate, trem, trate;       /* semitones, Hz; depth 0..1, Hz */
    float bend, btime, fall;             /* begins so many semitones off, gone in btime; semitones a second from then on */
    float ratio, index, idec;            /* W_FM: the modulator */
    float send;
    uint8_t wave;
} inst_t;
static const inst_t INST[NINST] = {
    /*          level  att    dec    sus   rel    det    cut    env    damp  vib   vr    trem  tr    bend  bt     fall ratio idx  idec  send */
    [I_ACC]   = {0.16f, 0.020f, 0.30f, 0.85f, 0.05f, 0.006f, 3200, 800, 1.4f, 0.00f, 0, 0.12f, 5.6f, 0, 0, 0, 0, 0, 0, 0.20f, W_PULSE},
    [I_ACCH]  = {0.075f, 0.010f, 0.20f, 0.60f, 0.04f, 0.005f, 2200, 400, 1.5f, 0.00f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.15f, W_PULSE},
    [I_TUBA]  = {0.34f, 0.015f, 0.25f, 0.60f, 0.06f, 0.002f, 420, 900, 1.1f, 0.04f, 5, 0, 0, -0.6f, 0.03f, 0, 0, 0, 0, 0.12f, W_SAW},
    [I_BRASS] = {0.22f, 0.018f, 0.22f, 0.70f, 0.09f, 0.003f, 1300, 3200, 1.0f, 0.12f, 5.4f, 0, 0, -0.8f, 0.03f, 0, 0, 0, 0, 0.35f, W_SAW},
    [I_BONE]  = {0.30f, 0.040f, 0.50f, 0.80f, 0.12f, 0.002f, 500, 900, 0.6f, 0.35f, 5.2f, 0.25f, 5.2f, -1.2f, 0.08f, -0.7f, 0, 0, 0, 0.30f, W_SAW},
    [I_TREM]  = {0.105f, 0.350f, 1.00f, 1.00f, 0.12f, 0.007f, 2600, 0, 1.4f, 0.10f, 6, 0.65f, 11.5f, 0, 0, 0, 0, 0, 0, 0.45f, W_SAW},
    [I_PAD]   = {0.110f, 0.250f, 1.00f, 1.00f, 0.40f, 0.007f, 1500, 0, 1.6f, 0.08f, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0.50f, W_SAW},
    [I_PIZ]   = {0.52f, 0.002f, 0.09f, 0.00f, 0.06f, 0.002f, 700, 3000, 1.0f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.35f, W_SAW},
    [I_GLOCK] = {0.13f, 0.001f, 0.35f, 0.00f, 0.50f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3.51f, 0.22f, 0.05f, 0.45f, W_FM},
    [I_WHIS]  = {0.22f, 0.045f, 0.30f, 0.85f, 0.08f, 0, 0, 0, 0, 0.22f, 5.6f, 0.10f, 5.6f, -1.6f, 0.05f, 0, 1.0f, 0.03f, 9, 0.60f, W_FM},
    [I_GTR]   = {0.30f, 0.002f, 0.30f, 0.00f, 0.10f, 0.003f, 900, 4200, 1.0f, 0.06f, 5, 0.25f, 6.5f, 0.25f, 0.02f, 0, 0, 0, 0, 0.45f, W_PULSE},
    [I_CHOIR] = {0.13f, 0.200f, 1.00f, 1.00f, 0.25f, 0.010f, 900, 0, 0.45f, 0.18f, 5.1f, 0, 0, 0, 0, 0, 0, 0, 0, 0.55f, W_SAW},
    [I_CHIME] = {0.22f, 0.002f, 1.30f, 0.00f, 1.20f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2.76f, 0.45f, 0.7f, 0.55f, W_FM},
    [I_LOW]   = {0.17f, 0.120f, 1.00f, 0.90f, 0.25f, 0.005f, 500, 200, 1.3f, 0.05f, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0.30f, W_SAW},
    [I_SLIDE] = {0.26f, 0.030f, 0.30f, 1.00f, 0.04f, 0, 0, 0, 0, 0.30f, 7, 0, 0, 0, 0, -30.0f, 1.0f, 0.04f, 9, 0.35f, W_FM},
    [I_BUB]   = {0.26f, 0.004f, 0.05f, 0.00f, 0.04f, 0, 0, 0, 0, 0, 0, 0, 0, -9.0f, 0.05f, 0, 1.0f, 0, 9, 0.35f, W_FM},
    [I_REF]   = {0.30f, 0.010f, 0.50f, 1.00f, 0.04f, 0, 0, 0, 0, 0.60f, 31, 0.55f, 31, -2.0f, 0.02f, 0, 1.0f, 0.03f, 9, 0.35f, W_FM},
    [I_BOING] = {0.40f, 0.002f, 0.28f, 0.00f, 0.20f, 0, 0, 0, 0, 3.0f, 11, 0, 0, -7.0f, 0.10f, 4.0f, 0.5f, 0.35f, 0.4f, 0.20f, W_FM},
    [I_HORN]  = {0.22f, 0.008f, 0.50f, 1.00f, 0.05f, 0.004f, 3500, 0, 1.0f, 0, 0, 0, 0, -1.0f, 0.03f, 0, 0, 0, 0, 0.25f, W_SAW},
    [I_WOOD]  = {0.42f, 0.001f, 0.030f, 0.00f, 0.03f, 0, 0, 0, 0, 0, 0, 0, 0, 3.0f, 0.01f, 0, 1.47f, 0.3f, 0.01f, 0.25f, W_FM},
    [I_TICK]  = {0.42f, 0.001f, 0.016f, 0.00f, 0.02f, 0, 0, 0, 0, 0, 0, 0, 0, 2.0f, 0.01f, 0, 1.83f, 0.3f, 0.01f, 0.30f, W_FM},
    [I_KNOCK] = {0.80f, 0.001f, 0.045f, 0.00f, 0.05f, 0, 0, 0, 0, 0, 0, 0, 0, 5.0f, 0.01f, 0, 1.41f, 0.6f, 0.015f, 0.45f, W_FM},
    [I_GLASS] = {0.30f, 0.001f, 0.50f, 0.00f, 0.60f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2.42f, 0.30f, 0.3f, 0.45f, W_FM},
    [I_TIMP]  = {0.60f, 0.002f, 0.28f, 0.00f, 0.30f, 0, 0, 0, 0, 0, 0, 0, 0, 2.5f, 0.02f, 0, 1.5f, 0.25f, 0.05f, 0.35f, W_FM},
    [I_OOH]   = {0.10f, 0.120f, 1.00f, 1.00f, 0.30f, 0.013f, 720, 0, 0.30f, 0.25f, 4.7f, 0, 0, -4.0f, 0.16f, -5.0f, 0, 0, 0, 0.45f, W_SAW},
};

static float SINT[1025];
static inline float tsin(float p)        /* p in [0, 1) */
{
    const float x = p * 1024.0f;
    const int i = (int)x;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * (x - (float)i);
}
static float note_inc(float n) { return 440.0f / RATE * fm_exp2f((n - 69.0f) / 12.0f); }
static inline float saw(float ph, float inc)   /* (polyBLEP: without its worst aliasing) */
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
static uint32_t bo_rng = 0x1234567u;
static inline float noise(void)
{
    bo_rng = bo_rng * 1664525u + 1013904223u;
    return (float)(int32_t)bo_rng * (1.0f / 2147483648.0f);
}
/* a one-pole's step a control tick (CT frames) that is two thirds there after t seconds */
#define CT 16u
static float step_of(float t) { return t < 0.0004f ? 1.0f : 1.0f - fm_exp2f(-1.4427f * (float)CT / RATE / t); }

#define NV 20u
enum { V_OFF, V_ATT, V_DEC, V_REL };
typedef struct {
    const inst_t *in;
    float note, vel, env, bend, idx, t, lfo, gain;   /* gain: the last sample's, the ramp's start */
    float ph, ph2, lp, bp, pan;
    float sdec, srel, sbend, sidx;       /* the steps, worked out once */
    int32_t gate;                        /* frames until the key goes up */
    uint32_t age;
    uint8_t st, who;
} voice_t;
static voice_t vo[NV];
static uint32_t vo_age;
enum { BY_BAND, BY_FX };

static void voice_on(uint32_t inst, float note, float vel, int32_t gate, uint32_t who)
{
    const inst_t *in = &INST[inst];
    voice_t *v = 0;
    uint32_t i;
    float worst = 9.0f;
    for (i = 0; i < NV; i++) {           /* a free one, else the quietest that is dying, else the oldest */
        voice_t *c = &vo[i];
        const float w = c->st == V_OFF ? 0.0f : c->st == V_REL ? 1.0f + c->env : 3.0f - (float)(vo_age - c->age) * 0.001f;
        if (w < worst) {
            worst = w;
            v = c;
        }
    }
    if (v->st == V_OFF)
        v->env = v->gain = v->lp = v->bp = 0.0f;
    if (v->in != in)
        v->lp = v->bp = 0.0f;
    v->in = in;
    v->note = note;
    v->vel = vel;
    v->bend = in->bend;
    v->idx = in->index;
    v->t = 0.0f;
    v->lfo = 0.0f;
    v->sdec = step_of(in->dec);
    v->srel = step_of(in->rel);
    v->sbend = step_of(in->btime);
    v->sidx = step_of(in->idec);
    v->pan = 0.5f + 0.17f * (float)((int32_t)(vo_age * 7u % 5u) - 2) * (note < 50.0f ? 0.2f : 1.0f);
    v->gate = gate;
    v->st = V_ATT;
    v->who = (uint8_t)who;
    v->age = ++vo_age;
}

/* ----------------------------------------------- the main loop's side --- */
static struct {
    volatile uint8_t style, crowd, fx;   /* the levels: 0..10 */
    volatile int8_t tonic;               /* semitones, -5..6 */
    volatile float tempo;                /* 1: as written */
    volatile float roll_s;               /* how long a ball rolls */
    /* the render's: */
    volatile uint8_t moment;             /* what sounds now (M_*) */
    volatile uint8_t resume;             /* the tune between the throws comes back after a result */
    volatile float heat;                 /* the tension, or how far the ball is: 0..1 (the roll: on to 2) */
    volatile float sway;                 /* the ball's place across the lane: -1..1 */
    volatile uint32_t count;             /* notes played since the start */
} bd;
#define QN 16u
static volatile uint16_t bq[QN];
static volatile uint32_t bq_w, bq_r;
enum { ASK_MOMENT = 0, ASK_FX = 0x100 };
static void band_ask(uint32_t what)
{
    if (bq_w - bq_r >= QN)
        return;
    bq[bq_w % QN] = (uint16_t)what;
    bq_w = bq_w + 1u;
}

/* ---------------------------------------------------------- the players --- */
typedef struct {
    const piece_t *p;
    float togo;                          /* frames to the next unit */
    struct { const char *at; uint16_t wait; uint8_t left; } t[NTRACK];
    uint8_t who;
} player_t;
static player_t pl[2];

static struct {
    float kph, kenv, kpit, kvel;         /* the bass drum */
    float senv, sph, slp, roll, rollto;  /* the snare; its roll */
    float cenv, hlp, henv;               /* the cymbal, the hat */
    float clap, clapto, cl[3], clp, clb;  /* the crowd's hands */
    float yenv, yto, yl[2], yb[2];       /* ... and voices */
    float penv, pl, pb;                  /* the water */
    float bl, bb, sw, rph[2], rlp[2], rgain, ramp;   /* the ball, and the rise */
    int32_t rolln, clapn, yn;            /* frames each still goes on */
    float gain, t;                       /* t: seconds into this moment */
    uint8_t var[4];
} dr;

static void play(player_t *q, const piece_t *p, uint32_t who)
{
    uint32_t i;
    q->p = p;
    q->togo = 0.0f;
    q->who = (uint8_t)who;
    for (i = 0; i < NTRACK; i++) {
        q->t[i].at = p ? p->t[i].s : 0;
        q->t[i].wait = 0;
        q->t[i].left = p ? p->times : 0;
    }
}

static void hush(uint32_t who)           /* its notes end */
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (vo[i].st != V_OFF && vo[i].who == who && vo[i].st != V_REL) {
            vo[i].gate = 0;
            vo[i].srel = step_of(vo[i].in->rel < 0.08f ? vo[i].in->rel : 0.08f);
        }
}

static void moment_to(uint32_t m)
{
    const uint32_t s = bd.style;
    const piece_t *p = 0;
    hush(BY_BAND);
    if (m != M_ROLL)
        dr.rolln = 0;
    if (m == M_AIM || m == M_OFF)        /* quiet, please */
        dr.clapn = dr.yn = 0;
    if (m == M_IDLE)
        p = STYLES[s].idle;
    else if (m == M_AIM)
        p = STYLES[s].aim;
    else if (m == M_ROLL)
        p = STYLES[s].roll;
    else if (m >= M_WOW && m <= M_PIT) {
        uint8_t *v = &dr.var[m - M_WOW];
        p = RESULT[m - M_WOW][*v];
        *v = (uint8_t)((*v + 1u) % NVAR);
    } else if (m == M_TAPE)
        p = &TAPE;
    else if (m == M_WIN)
        p = &WIN;
    dr.t = 0.0f;
    dr.sw = 0.0f;
    bd.heat = 0.0f;
    bd.moment = (uint8_t)m;
    play(&pl[0], p, BY_BAND);
}

static void drum(char c, float v, float frames, uint32_t who)
{
    static const float OOH[5] = {55, 59.2f, 62.1f, 66.8f, 50.3f};
    uint32_t i;
    const float mine = who == BY_FX ? (float)bd.fx * 0.14f : 1.0f;
    const float hall = who == BY_FX ? mine : (float)bd.crowd * 0.14f;
    const int32_t n = (int32_t)frames;
    switch (c) {
    case 'k':
        dr.kph = 0.0f;
        dr.kenv = dr.kpit = 1.0f;
        dr.kvel = v * mine;
        break;
    case 's': dr.senv = v * mine; break;
    case 'r':
        dr.rolln = n;
        dr.rollto = 0.55f * v;
        break;
    case 'c': dr.cenv = 0.85f * v * mine; break;
    case 'h': dr.henv = 0.35f * v; break;
    case 't': voice_on(I_TICK, 91, v, 900, who); break;
    case 'w': voice_on(I_WOOD, 74, v, 1500, who); break;
    case 'x': voice_on(I_KNOCK, 58.0f + 4.0f * v, v, 2500, who); break;
    case 'p': dr.penv = v; break;
    case 'a':                            /* the crowd: hands (a, b: politely) and voices */
        dr.clapn = (int32_t)(3.2f * RATE);
        dr.clapto = v * hall;
        break;
    case 'b':
        dr.clapn = (int32_t)(1.1f * RATE);
        dr.clapto = 0.6f * v * hall;
        break;
    case 'y':
        dr.yn = (int32_t)(1.6f * RATE);
        dr.yto = v * hall;
        break;
    case 'o':
        for (i = 0; i < 5u; i++)
            voice_on(I_OOH, OOH[i] + 0.3f * noise(), v * hall, (int32_t)((0.75f + 0.12f * noise()) * RATE), BY_FX);
        break;
    default:
        break;
    }
}

static int32_t digits(const char **s)
{
    int32_t n = 0;
    while (**s >= '0' && **s <= '9')
        n = n * 10 + *(*s)++ - '0';
    return n;
}

/* one token of a track: plays it, and says how many units it lasts */
static uint32_t token(player_t *q, uint32_t inst, const char **s, float unit)
{
    static const uint8_t STEP[7] = {9, 11, 0, 2, 4, 5, 7};   /* a .. g */
    float note[4];
    char hit[4];
    uint32_t n = 0, i, len, own = inst;
    float vel = 0.8f;
    const char *c = *s;
    for (;;) {
        if (*c == '-') {
            c++;
        } else if (inst == I_DRUM) {
            hit[n++ & 3u] = *c++;
        } else {
            int32_t k = STEP[(uint32_t)(*c++ - 'a') % 7u];
            if (*c == '#')
                k++, c++;
            else if (*c == 'b')
                k--, c++;
            note[n++ & 3u] = (float)(k + 12 + 12 * digits(&c));
        }
        if (*c != '+')
            break;
        c++;
    }
    if (*c == '!')
        vel = 1.0f, c++;
    else if (*c == ',')
        vel = 0.5f, c++;
    if (*c == '.')
        c++;
    len = (uint32_t)digits(&c);
    while (*c == ' ')
        c++;
    *s = c;
    if (inst <= I_B)
        own = inst == I_L ? STYLES[bd.style].lead : inst == I_H ? STYLES[bd.style].harm : STYLES[bd.style].bass;
    if (q->who == BY_FX)
        vel *= (float)bd.fx * 0.14f;
    for (i = 0; i < n && i < 4u; i++) {
        if (inst == I_DRUM)
            drum(hit[i], q->who == BY_FX ? vel / ((float)bd.fx * 0.14f + 0.0001f) : vel, (float)len * unit, q->who);
        else
            voice_on(own, note[i] + (q->who == BY_BAND && inst != I_BUB && inst != I_SLIDE ? (float)bd.tonic : 0.0f), vel,
                     (int32_t)((float)len * unit * 0.92f), q->who);
        bd.count = bd.count + 1u;
    }
    return len ? len : 1u;
}

static void unit_begins(player_t *q, float unit)
{
    const float heat = bd.heat * 100.0f;
    uint32_t i, busy = 0;
    for (i = 0; i < NTRACK; i++) {
        const track_t *t = &q->p->t[i];
        if (!t->s)
            break;
        if (q->t[i].wait && --q->t[i].wait) {
            busy = 1;
            continue;
        }
        if (q->t[i].at && !*q->t[i].at) {   /* its end: round again, or done */
            if (!q->p->times || --q->t[i].left)
                q->t[i].at = t->s;
            else
                q->t[i].at = 0;
        }
        if (!q->t[i].at)
            continue;
        busy = 1;
        if (t->from && heat < (float)t->from && q->t[i].at == t->s) {
            q->t[i].wait = 1;            /* not yet: it joins on a beat */
            while (q->t[i].wait < q->p->unit)
                q->t[i].wait++;
            continue;
        }
        q->t[i].wait = (uint16_t)token(q, t->inst, &q->t[i].at, unit);
    }
    if (!busy) {
        q->p = 0;
        if (q->who == BY_BAND)
            moment_to(bd.resume ? M_IDLE : M_OFF);
    }
}

/* ------------------------------------------------------------ the sound --- */
static float mix[2u * APP_BLOCK], snd[APP_BLOCK];

static void voice_run(voice_t *v, float *o, float *w, uint32_t n)   /* n <= CT frames */
{
    const inst_t *in = v->in;
    const float dt = (float)n / RATE;
    float p, inc, inc2, g, dg, f, a, x, l, r;
    uint32_t i;
    v->gate -= (int32_t)n;
    if (v->gate <= 0 && v->st != V_REL)
        v->st = V_REL;
    if (v->st == V_ATT) {
        v->env += dt / in->att;
        if (v->env >= 1.0f) {
            v->env = 1.0f;
            v->st = V_DEC;
        }
    } else if (v->st == V_DEC) {
        v->env += (in->sus - v->env) * v->sdec;
    } else {
        v->env -= v->env * v->srel;
    }
    if (v->st != V_ATT && v->env < 0.0006f) {
        v->st = V_OFF;
        return;
    }
    v->t += dt;
    v->bend -= v->bend * v->sbend;
    v->idx -= v->idx * v->sidx * (in->idec > 5.0f ? 0.0f : 1.0f);
    p = v->note + v->bend + (v->t > in->btime * 2.0f ? in->fall * (v->t - in->btime * 2.0f) : 0.0f);
    if (in->vib > 0.0f || in->trem > 0.0f) {
        x = v->t * (in->vrate > 0.0f ? in->vrate : in->trate);
        x -= (float)(int)x;
        a = v->t < 0.3f && in->wave != W_FM ? v->t / 0.3f : 1.0f;
        p += in->vib * a * tsin(x);
    }
    g = v->env * v->vel * in->level;
    if (in->trem > 0.0f) {
        x = v->t * in->trate + v->pan;
        x -= (float)(int)x;
        g *= 1.0f - in->trem * (0.5f + 0.5f * tsin(x));
    }
    inc = note_inc(fm_clampf(p, 10.0f, 115.0f));
    dg = (g - v->gain) / (float)n;
    g = v->gain;
    l = 1.0f - v->pan * 0.6f;
    r = 0.4f + v->pan * 0.6f;
    if (in->wave == W_FM) {
        inc2 = inc * in->ratio;
        for (i = 0; i < n; i++) {
            v->ph += inc;
            if (v->ph >= 1.0f)
                v->ph -= 1.0f;
            v->ph2 += inc2;
            while (v->ph2 >= 1.0f)
                v->ph2 -= 1.0f;
            x = v->ph + v->idx * tsin(v->ph2) + 2.0f;
            x -= (float)(int)x;
            g += dg;
            x = tsin(x) * g;
            o[2u * i] += x * l;
            o[2u * i + 1u] += x * r;
            w[i] += x * in->send;
        }
    } else {
        inc2 = inc * (1.0f + in->det);
        inc *= 1.0f - in->det;
        x = in->cut + in->env * v->env * v->env * (v->st == V_REL ? 0.3f : 1.0f) + inc * RATE * 0.8f;
        f = fm_clampf(x * (6.2832f / RATE), 0.01f, 0.75f);
        for (i = 0; i < n; i++) {
            v->ph += inc;
            if (v->ph >= 1.0f)
                v->ph -= 1.0f;
            v->ph2 += inc2;
            if (v->ph2 >= 1.0f)
                v->ph2 -= 1.0f;
            x = saw(v->ph, inc) + saw(v->ph2, inc2);
            if (in->wave == W_PULSE) {   /* the same a third of a turn on, taken away: a reed */
                a = v->ph + 0.36f;
                x -= saw(a >= 1.0f ? a - 1.0f : a, inc);
                a = v->ph2 + 0.36f;
                x -= saw(a >= 1.0f ? a - 1.0f : a, inc2);
            }
            x *= 0.5f;
            v->lp += f * v->bp;
            v->bp += f * (x - v->lp - in->damp * v->bp);
            g += dg;
            x = v->lp * g;
            o[2u * i] += x * l;
            o[2u * i + 1u] += x * r;
            w[i] += x * in->send;
        }
    }
    v->gain = g;
}

/* the room: four combs and an all-pass a side */
#define RV 1700u
static int16_t rv[4][RV] PLAT_POOL, ap[2][600] PLAT_POOL;
static uint32_t rv_i[4], ap_i[2];
static float rv_lp[4];

static void hits_run(float *o, float *w, uint32_t n)
{
    static const uint16_t LEN[4] = {1687, 1601, 1423, 1277}, AL[2] = {556, 441};
    const uint32_t rolling = bd.moment == M_ROLL;
    const float h = bd.heat, h1 = h > 1.0f ? 1.0f : h;
    const float rf = rolling ? note_inc(55.0f + (float)bd.tonic + 24.0f * h1) : 0.0f, rc = 0.03f + 0.22f * h1;
    const float ball = rolling ? 1.0f : 0.0f;
    uint32_t i, k;
    if (rolling && dr.rollto < 0.10f + 0.55f * h1)
        dr.rollto = 0.10f + 0.55f * h1;
    for (i = 0; i < n; i++) {
        float x = noise(), d = 0.0f, e, l = 0.0f, r = 0.0f, a, send = 0.0f;
        if (dr.kenv > 0.0005f) {
            dr.kph += (52.0f + 170.0f * dr.kpit * dr.kpit) / RATE;
            if (dr.kph >= 1.0f)
                dr.kph -= 1.0f;
            dr.kpit *= 0.9987f;
            dr.kenv *= 0.99980f;
            d += tsin(dr.kph) * dr.kenv * dr.kvel * 0.75f;
        }
        /* the snare, and its roll: sticks 24 a second, uneven */
        if (rolling || dr.rolln > 0) {
            dr.roll += 24.0f / RATE;
            dr.rolln--;
            if (dr.roll >= 1.0f) {
                dr.roll -= 1.0f;
                e = dr.rollto * (0.65f + 0.35f * noise());
                if (e > dr.senv)
                    dr.senv = e;
            }
        } else {
            dr.rollto = 0.0f;
        }
        dr.slp += (x - dr.slp) * 0.5f;
        dr.hlp += (x - dr.hlp) * 0.72f;
        a = x - dr.hlp;
        if (dr.senv > 0.0005f) {
            dr.sph += 192.0f / RATE;
            if (dr.sph >= 1.0f)
                dr.sph -= 1.0f;
            e = (dr.slp * 0.34f + tsin(dr.sph) * 0.20f * dr.senv) * dr.senv;
            d += e;
            send += e * 0.25f;
            dr.senv *= 0.99945f;
        }
        if (dr.henv > 0.0005f) {
            d += a * dr.henv;
            dr.henv *= 0.9975f;
        }
        if (dr.cenv > 0.0005f) {
            l += a * dr.cenv * 0.9f;
            r += (x - dr.slp) * dr.cenv * 0.55f;
            send += a * dr.cenv * 0.2f;
            dr.cenv *= 0.99992f;
        }
        /* the hands: three sorts, each clap a short burst round 1.2 kHz, the more the merrier */
        dr.clap += ((dr.clapn > 0 ? dr.clapto : 0.0f) - dr.clap) * (dr.clapn > 0 ? 0.0002f : 0.00005f);
        if (dr.clapn > 0)
            dr.clapn--;
        if (dr.clap > 0.002f) {
            k = bo_rng >> 8 & 0x7FFu;       /* about sixty a second */
            if (k < 3u)
                dr.cl[k] = 0.5f + 0.5f * (float)(bo_rng >> 24) / 255.0f;
            e = dr.cl[0] + dr.cl[1] + dr.cl[2];
            dr.cl[0] *= 0.9965f;
            dr.cl[1] *= 0.9972f;
            dr.cl[2] *= 0.9958f;
            dr.clp += 0.17f * dr.clb;
            dr.clb += 0.17f * (x * e - dr.clp - 0.7f * dr.clb);
            e = dr.clb * dr.clap * 0.55f;
            l += e * (0.6f + 0.4f * dr.cl[0]);
            r += e * (0.6f + 0.4f * dr.cl[1]);
            send += e * 0.5f;
        }
        /* the voices: noise through an "ah" */
        dr.yenv += ((dr.yn > 0 ? dr.yto : 0.0f) - dr.yenv) * (dr.yn > 0 ? 0.0002f : 0.00005f);
        if (dr.yn > 0)
            dr.yn--;
        if (dr.yenv > 0.002f) {
            dr.yl[0] += 0.105f * dr.yb[0];
            dr.yb[0] += 0.105f * (x - dr.yl[0] - 0.22f * dr.yb[0]);
            dr.yl[1] += 0.17f * dr.yb[1];
            dr.yb[1] += 0.17f * (x - dr.yl[1] - 0.20f * dr.yb[1]);
            e = (dr.yb[0] + dr.yb[1] * 0.7f) * dr.yenv * 0.13f;
            l += e;
            r += e * 0.8f;
            send += e * 0.6f;
        }
        /* the water */
        if (dr.penv > 0.001f) {
            e = 0.05f + 0.35f * dr.penv * dr.penv;
            dr.pl += e * dr.pb;
            dr.pb += e * (x - dr.pl - 0.5f * dr.pb);
            e = dr.pb * dr.penv * 0.55f;
            l += e;
            r += e;
            send += e * 0.5f;
            dr.penv *= 0.99991f;
        }
        /* the ball over the lane, from side to side; and the rise */
        dr.rgain += (ball - dr.rgain) * (rolling ? 0.0002f : 0.004f);
        if (dr.rgain > 0.001f) {
            const float s = bd.sway * 0.45f;
            dr.bl += 0.045f * dr.bb;
            dr.bb += 0.045f * (x - dr.bl - 0.35f * dr.bb);
            e = dr.bb * dr.rgain * (0.35f - 0.15f * h1);
            l += e * (0.55f - s);
            r += e * (0.55f + s);
            if (rolling) {
                dr.rph[0] += rf * 0.996f;
                dr.rph[1] += rf * 1.004f;
                if (dr.rph[0] >= 1.0f)
                    dr.rph[0] -= 1.0f;
                if (dr.rph[1] >= 1.0f)
                    dr.rph[1] -= 1.0f;
            }
            a = saw(dr.rph[0], rf + 0.0001f) + saw(dr.rph[1], rf + 0.0001f);
            dr.rlp[0] += (a - dr.rlp[0]) * rc;
            dr.rlp[1] += (dr.rlp[0] - dr.rlp[1]) * rc;
            dr.ramp += 13.0f / RATE;
            if (dr.ramp >= 1.0f)
                dr.ramp -= 1.0f;
            e = dr.rlp[1] * dr.rgain * (0.05f + 0.13f * h1) * (0.7f + 0.3f * tsin(dr.ramp));
            l += e;
            r += e;
            send += e * 0.4f;
        }
        l += d;
        r += d;
        /* the room */
        send += w[i];
        a = 0.0f;
        e = 0.0f;
        for (k = 0; k < 4u; k++) {
            int16_t *c = &rv[k][rv_i[k]];
            x = (float)*c * (1.0f / 16384.0f);
            rv_lp[k] += (x - rv_lp[k]) * 0.55f;
            *c = (int16_t)(fm_clampf(send * 0.5f + rv_lp[k] * 0.80f, -1.9f, 1.9f) * 16384.0f);
            if (++rv_i[k] >= LEN[k])
                rv_i[k] = 0;
            if (k & 1u)
                a += x;
            else
                e += x;
        }
        for (k = 0; k < 2u; k++) {
            int16_t *c = &ap[k][ap_i[k]];
            const float in = k ? a : e, was = (float)*c * (1.0f / 8192.0f);
            x = in + was * 0.5f;
            *c = (int16_t)(fm_clampf(x, -3.9f, 3.9f) * 8192.0f);
            if (++ap_i[k] >= AL[k])
                ap_i[k] = 0;
            x = was - x * 0.5f;
            if (k)
                r += x * 0.55f;
            else
                l += x * 0.55f;
        }
        o[2u * i] += l;
        o[2u * i + 1u] += r;
    }
}

static inline float soft(float s)        /* a soft limit above 0.65 */
{
    float a = s < 0.0f ? -s : s;
    if (a > 0.65f) {
        a = 0.65f + (a - 0.65f) / (1.0f + (a - 0.65f) * 2.9f);
        s = s < 0.0f ? -a : a;
    }
    return s;
}

static float unit_len(const player_t *q)
{
    float t = q->who == BY_BAND ? bd.tempo : 1.0f;
    const float h = bd.heat > 1.0f ? 1.0f : bd.heat;
    if (q->who == BY_BAND && bd.moment == M_AIM)
        t *= 1.0f + 0.3f * h;            /* it presses on */
    if (q->who == BY_BAND && bd.moment == M_ROLL)
        t *= 1.0f + 0.5f * h;
    return RATE * 60.0f / ((float)q->p->bpm * t * (float)q->p->unit);
}

#define AIM_S 24.0f                      /* seconds to the full tension */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    const float gain = (float)master_q12 / 4096.0f * 7000000.0f;
    uint32_t i, k, at = 0;
    while (bq_r != bq_w) {
        const uint32_t c = bq[bq_r % QN];
        bq_r = bq_r + 1u;
        if (c >= ASK_FX) {
            hush(BY_FX);
            play(&pl[1], &FXP[(c - ASK_FX) % NFX], BY_FX);
        } else if (c == M_AIM && bd.moment == M_AIM) {
            dr.t += AIM_S / 4.0f;        /* again: a notch more */
        } else {
            moment_to(c);
        }
    }
    dr.t += (float)n / RATE;
    if (bd.moment == M_AIM) {
        const float h = dr.t / AIM_S;
        bd.heat = h > 1.0f ? 1.0f : h;
    } else if (bd.moment == M_ROLL) {
        const float h = dr.t / bd.roll_s;
        bd.heat = h > 2.0f ? 2.0f : h;
        dr.sw += (float)n / RATE * 0.55f;   /* across the hollow lane and back in 1.8 s, less and less */
        if (dr.sw >= 1.0f)
            dr.sw -= 1.0f;
        bd.sway = tsin(dr.sw) * (h < 1.0f ? 1.0f - 0.65f * h : 0.35f);
    }
    for (i = 0; i < 2u * n; i++)
        mix[i] = 0.0f;
    for (i = 0; i < n; i++)
        snd[i] = 0.0f;
    while (at < n) {
        uint32_t part = n - at > CT ? CT : n - at;
        for (k = 0; k < 2u; k++)
            if (pl[k].p) {
                if (pl[k].togo < 1.0f) {
                    const float u = unit_len(&pl[k]);
                    pl[k].togo += u;
                    unit_begins(&pl[k], u);
                }
                if (pl[k].p && (float)part > pl[k].togo)
                    part = pl[k].togo < 1.0f ? 1u : (uint32_t)pl[k].togo;
            }
        for (i = 0; i < NV; i++)
            if (vo[i].st != V_OFF)
                voice_run(&vo[i], mix + 2u * at, snd + at, part);
        for (k = 0; k < 2u; k++)
            if (pl[k].p)
                pl[k].togo -= (float)part;
        at += part;
    }
    hits_run(mix, snd, n);
    for (i = 0; i < n; i++) {
        dr.gain += (gain - dr.gain) * 0.004f;
        lr[2u * i] = (int32_t)(soft(mix[2u * i]) * dr.gain);
        lr[2u * i + 1u] = (int32_t)(soft(mix[2u * i + 1u]) * dr.gain);
    }
}

void app_panic(void)
{
    uint32_t i;
    bd.resume = 0;
    bd.moment = M_OFF;
    pl[0].p = pl[1].p = 0;
    for (i = 0; i < NV; i++)
        vo[i].st = V_OFF;
    dr.kenv = dr.senv = dr.cenv = dr.henv = dr.penv = dr.clap = dr.yenv = dr.rgain = 0.0f;
    dr.rolln = dr.clapn = dr.yn = 0;
}

static void band_init(void)
{
    uint32_t i;
    for (i = 0; i <= 1024u; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / 1024.0f);
    app_panic();
}
