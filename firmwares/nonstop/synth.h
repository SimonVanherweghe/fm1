/* SPDX-License-Identifier: MPL-2.0 */
/* The sounds, two decks of eight layers, and the effects over the whole mix. Everything is made here, no samples.
 * A layer renders a segment (at most a block, with nothing beginning inside it) into the buses:
 *   bus_l / bus_r   dry        bus_e  to the echo        bus_v  to the hall
 * and skips itself while it is silent, so a thin arrangement costs little. */

/* -------------------------------------------------------------- basics --- */
static float SINT[1025];
static inline float osin(uint32_t ph)
{
    const uint32_t i = ph >> 22;
    return SINT[i] + (SINT[i + 1u] - SINT[i]) * ((float)(int32_t)(ph & 0x3FFFFFu) * (1.0f / 4194304.0f));
}
static inline float saw_raw(uint32_t ph) { return (float)(int32_t)ph * (1.0f / 2147483648.0f); }
static inline float saw_soft(uint32_t ph, uint32_t inc, float rinc)   /* polyBLEP; rinc = 1 / inc */
{
    float s = (float)(int32_t)(ph ^ 0x80000000u) * (1.0f / 2147483648.0f), t;
    if (ph < inc) {
        t = (float)(int32_t)ph * rinc;
        s -= t + t - t * t - 1.0f;
    } else if (0u - ph < inc) {
        t = -(float)(int32_t)(0u - ph) * rinc;
        s -= t * t + t + t + 1.0f;
    }
    return s;
}
static uint32_t inc_of(float hz) { return (uint32_t)(hz * (4294967296.0f / RATE)); }
static uint32_t nz = 0x1234567u;
static inline float noise(void)
{
    nz = nz * 1664525u + 1013904223u;
    return (float)(int32_t)nz * (1.0f / 2147483648.0f);
}
static inline float bend(float x) { return x / (1.0f + fm_fabsf(x)); }   /* a soft clip */

typedef struct { float a, b; } svf_t;    /* a state-variable filter (trapezoidal), its state and its coefficients */
typedef struct { float k, a1, a2, a3; } svc_t;
static svc_t svc(float hz, float k)
{
    svc_t c;
    const float g = fm_tanf(3.14159265f * fm_clampf(hz, 20.0f, 13000.0f) / RATE);
    c.k = k;
    c.a1 = 1.0f / (1.0f + g * (g + k));
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
    return c;
}
static inline float svf(svf_t *s, const svc_t *c, float x, float *band)   /* -> low; high = x - k band - low */
{
    const float v3 = x - s->b, v1 = c->a1 * s->a + c->a2 * v3, v2 = s->b + c->a2 * s->a + c->a3 * v3;
    s->a = 2.0f * v1 - s->a;
    s->b = 2.0f * v2 - s->b;
    *band = v1;
    return v2;
}

/* --------------------------------------------------------------- decks --- */
typedef struct {                         /* a deck: its track, and what sounds of it */
    track_t t;
    int32_t bar;                         /* in the arrangement; -1: parked, silent */
    float gain[NL], to[NL];              /* each layer's level, and where it glides to */
    struct { uint32_t ph; float env, pit, vel; uint32_t clk; } k;
    struct { uint32_t ph, ph2, inc, lfo; float env, fenv, vel, rinc, hz, to, gl; svf_t f; uint8_t up; } b;
    struct { uint32_t m[4], hits; float cenv, oenv, renv, lp, wait, gap, vel; svf_t f; } h;   /* (hits, wait, gap: a roll) */
    struct { float env, wait, dec, vel, body; uint32_t hits, ph; svf_t f; } c;
    struct { uint32_t ph, mph; float env, vel, pit; } p[2];
    struct { uint32_t ph, mph; float inc, to, env, fenv, acc; svf_t f, f2; uint8_t slide, up; int32_t left; } l;
    struct { uint32_t ph[4], inc[4]; uint32_t lfo; float env, fenv, vel, pop, dec; svf_t f; uint8_t up; } s;
    struct { uint32_t ph[6], inc[6]; float env, l1, l2, r1, r2; svf_t f; } a;
    uint8_t pad_on;
} deck_t;
static deck_t dk[2];

static float bus_l[APP_BLOCK], bus_r[APP_BLOCK], bus_e[APP_BLOCK], bus_v[APP_BLOCK], duck[APP_BLOCK];
#define CTL 16u                          /* samples between two looks at the slow things */
#define QUIET 0.0003f

static inline float env_step(float e, uint8_t *up, float dec)   /* a rise of 2 ms (a jump would click), then the fall */
{
    if (!*up)
        return e * dec;
    e += 0.012f;
    if (e >= 1.0f) {
        e = 1.0f;
        *up = 0;
    }
    return e;
}

typedef struct { float g, dg; } ramp_t;
static ramp_t ramp(deck_t *d, uint32_t l, uint32_t n)   /* the layer's level over the segment, without steps */
{
    ramp_t r;
    float k = (float)n * (1.0f / 900.0f);
    float to = d->gain[l] + (d->to[l] - d->gain[l]) * (k > 1.0f ? 1.0f : k);
    if (to < 1e-4f && d->to[l] <= 0.0f)
        to = 0.0f;
    r.g = d->gain[l];
    r.dg = (to - r.g) / (float)n;
    d->gain[l] = to;
    return r;
}

static void v_kick(deck_t *d, uint32_t at, uint32_t n)
{
    const track_t *t = &d->t;
    ramp_t r = ramp(d, L_KICK, n);
    const float drv = t->kick.drive, norm = (1.0f + drv) / drv * 0.52f;
    const float f0 = t->kick.f0 * (4294967296.0f / RATE), fs = t->kick.sweep * (4294967296.0f / RATE);
    uint32_t i;
    if (d->k.env < QUIET || (r.g <= 0.0f && r.dg <= 0.0f))
        return;
    for (i = at; i < at + n; i++) {
        float x;
        d->k.pit *= t->kick.pdec;
        d->k.ph += (uint32_t)(f0 + fs * d->k.pit * (0.35f + 0.65f * d->k.pit));
        x = osin(d->k.ph) * d->k.env * drv;
        x = x / (1.0f + fm_fabsf(x)) * norm;
        if (d->k.clk) {
            x += noise() * t->kick.click * (float)d->k.clk * (1.0f / 90.0f);
            d->k.clk--;
        }
        d->k.env *= d->k.pit > 0.004f ? 0.99998f : t->kick.dec;   /* it holds while the pitch falls, then fades */
        x *= r.g * d->k.vel;
        r.g += r.dg;
        bus_l[i] += x;
        bus_r[i] += x;
    }
}

static void v_bass(deck_t *d, uint32_t at, uint32_t n, float open)
{
    const track_t *t = &d->t;
    ramp_t r = ramp(d, L_BASS, n);
    uint32_t i, e;
    const float drv = t->bass.drive * 1.6f, lv = t->bass.type == BA_RUMBLE || t->bass.type == BA_SUB ? 0.46f : t->bass.type == BA_FUNK ? 0.66f : 0.48f;
    if ((d->b.env < QUIET && !d->b.up) || (r.g <= 0.0f && r.dg <= 0.0f))
        return;
    for (i = at; i < at + n; i = e) {
        const int reese = t->bass.type == BA_REESE;
        const float turned = t->bass.type >= BA_ROUND ? -1.0f : 1.0f;   /* the saw's first partial with the sine, not against it */
        const float sway = reese ? 0.9f * osin(d->b.lfo) : 0.0f;
        const svc_t c = svc(t->bass.cut * (0.75f + 0.5f * open) * fm_exp2f(t->bass.env * d->b.fenv + sway), t->bass.k);
        if (d->b.hz != d->b.to) {        /* a slide, or the 808's fall into its note */
            d->b.hz += (d->b.to - d->b.hz) * d->b.gl;
            if (fm_fabsf(d->b.to - d->b.hz) < 0.05f)
                d->b.hz = d->b.to;
            d->b.inc = inc_of(d->b.hz);
            d->b.rinc = 1.0f / (float)d->b.inc;
        }
        const uint32_t inc2 = d->b.inc + d->b.inc / 90u;   /* a fifth of a semitone up: the two saws beat */
        e = i + CTL < at + n ? i + CTL : at + n;
        d->b.lfo += CTL * 38000u;        /* a turn in 2.6 seconds */
        for (; i < e; i++) {
            float x, bp;
            d->b.ph += d->b.inc;
            x = saw_soft(d->b.ph, d->b.inc, d->b.rinc);
            if (t->bass.square)
                x = 0.7f * (x - saw_soft(d->b.ph + 0x80000000u, d->b.inc, d->b.rinc));
            if (reese) {
                d->b.ph2 += inc2;
                x = 0.75f * (x + saw_soft(d->b.ph2, inc2, d->b.rinc));
            }
            x = svf(&d->b.f, &c, x * turned, &bp) + osin(d->b.ph) * t->bass.sub;
            x = bend(x * drv) * d->b.env * d->b.vel * r.g * lv * duck[i];
            r.g += r.dg;
            d->b.env = env_step(d->b.env, &d->b.up, t->bass.dec);
            bus_l[i] += x;
            bus_r[i] += x;
        }
        d->b.fenv *= 0.985f;
    }
}

static void v_hats(deck_t *d, uint32_t at, uint32_t n, float more)
{
    static const uint32_t MI[4] = {0x1F6A2B3u * 10u, 0x2B8D0A1u * 10u, 0x3C1E5F7u * 9u, 0x4E93C2Du * 9u};   /* metal: four squares that do not agree */
    const track_t *t = &d->t;
    ramp_t r = ramp(d, L_HATS, n);
    const svc_t c = svc(t->hats.bright, 0.8f);
    const float me = t->hats.metal * 0.45f, no = 1.0f - 0.6f * t->hats.metal;
    uint32_t i;
    if ((d->h.cenv + d->h.oenv + d->h.renv < QUIET && !d->h.hits) || (r.g <= 0.0f && r.dg <= 0.0f))
        return;
    for (i = at; i < at + n; i++) {
        float x, bp, m;
        int32_t q = 0;
        uint32_t k;
        if (d->h.hits && (d->h.wait -= 1.0f) <= 0.0f) {
            d->h.hits--;
            d->h.wait += d->h.gap;
            d->h.cenv = d->h.vel;
            d->h.vel *= 1.07f;           /* it swells */
        }
        for (k = 0; k < 4u; k++) {
            d->h.m[k] += MI[k];
            q += (int32_t)(d->h.m[k] >> 31);
        }
        m = (float)(2 * q - 4) * 0.5f;
        x = noise() * no + m * me;
        x = x - svf(&d->h.f, &c, x, &bp) - 0.8f * bp;
        x *= d->h.cenv + d->h.oenv;
        m *= d->h.renv * 0.30f;          /* the ride: the metal by itself, its lows off */
        d->h.lp += (m - d->h.lp) * 0.45f;
        x = (x * 0.72f + 1.3f * (m - d->h.lp)) * r.g;
        r.g += r.dg;
        d->h.cenv *= t->hats.cdec;
        d->h.oenv *= t->hats.odec;
        d->h.renv *= 0.99982f;
        bus_l[i] += x * 0.92f;
        bus_r[i] += x * 1.08f;
        bus_e[i] += x * more;
        bus_v[i] += x * 0.06f;
    }
}

static void v_clap(deck_t *d, uint32_t at, uint32_t n, float send, float more)
{
    const track_t *t = &d->t;
    ramp_t r = ramp(d, L_CLAP, n);
    const int snare = t->clap.rim == 2u;
    const svc_t c = svc(snare ? t->clap.crack : t->clap.tone, snare ? 1.6f : t->clap.rim ? 0.25f : 0.9f);
    const float wet = t->clap.wet, we = wet * 0.3f * send + more;
    const uint32_t inc = inc_of(t->clap.tone * (snare ? 1.0f : 0.5f));
    uint32_t i;
    if ((d->c.env < QUIET && !d->c.hits) || (r.g <= 0.0f && r.dg <= 0.0f))
        return;
    for (i = at; i < at + n; i++) {
        float x, bp;
        if (d->c.hits && (d->c.wait -= 1.0f) <= 0.0f) {   /* three quick hands, then the room */
            d->c.hits--;
            d->c.env = d->c.hits ? 0.75f : 1.0f;
            d->c.dec = d->c.hits ? 0.9962f : t->clap.dec;
            d->c.wait = 430.0f;
            d->c.body = 1.0f;
        }
        if (snare) {
            d->c.ph += inc + (uint32_t)((float)inc * 0.8f * d->c.body * d->c.body);
            d->c.body *= 0.9991f;
            x = noise();
        } else if (t->clap.rim) {
            d->c.ph += inc;
            x = osin(d->c.ph) + 0.4f * noise();
        } else {
            x = noise();
        }
        (void)svf(&d->c.f, &c, x, &bp);
        if (snare)
            x = (0.62f * bp + 0.10f * x + 0.62f * osin(d->c.ph) * d->c.body) * d->c.env * d->c.vel * r.g;
        else
            x = (t->clap.rim ? 0.26f : 1.05f) * bp * d->c.env * d->c.vel * r.g;
        r.g += r.dg;
        d->c.env *= d->c.dec;
        bus_l[i] += x;
        bus_r[i] += x;
        bus_v[i] += x * wet;
        bus_e[i] += x * we;
    }
}

static void v_perc(deck_t *d, uint32_t at, uint32_t n, float wet)
{
    const track_t *t = &d->t;
    const ramp_t r0 = ramp(d, L_PERC, n);
    uint32_t i, k;
    if (r0.g <= 0.0f && r0.dg <= 0.0f)
        return;
    for (k = 0; k < 2u; k++) {
        ramp_t r = r0;
        const float f = t->perc[k].f * (4294967296.0f / RATE), idx = t->perc[k].index * 4294967296.0f * 0.5f;
        const float pl = 1.0f - t->perc[k].pan, pr = 1.0f + t->perc[k].pan, no = t->perc[k].noise;
        if (d->p[k].env < QUIET)
            continue;
        for (i = at; i < at + n; i++) {
            const float w = f * (1.0f + t->perc[k].drop * d->p[k].pit);
            float x;
            d->p[k].pit *= 0.9988f;
            d->p[k].ph += (uint32_t)w;
            d->p[k].mph += (uint32_t)(w * t->perc[k].ratio);
            x = osin(d->p[k].ph + (uint32_t)(int32_t)(osin(d->p[k].mph) * idx * d->p[k].env * 0.99f)) + noise() * no;
            x *= d->p[k].env * d->p[k].vel * r.g * 0.40f;
            r.g += r.dg;
            d->p[k].env *= t->perc[k].dec;
            bus_l[i] += x * pl;
            bus_r[i] += x * pr;
            bus_e[i] += x * wet;
            bus_v[i] += x * 0.2f;
        }
    }
}

static void v_lead(deck_t *d, uint32_t at, uint32_t n, float open, float send, float more)
{
    const track_t *t = &d->t;
    ramp_t r = ramp(d, L_LEAD, n);
    const float wet = 0.006f * (float)t->lead.wet, we = wet * send + more;
    uint32_t i, e;
    if ((d->l.env < QUIET && !d->l.up) || (r.g <= 0.0f && r.dg <= 0.0f))
        return;
    for (i = at; i < at + n; i = e) {
        e = i + CTL < at + n ? i + CTL : at + n;
        d->l.inc += (d->l.to - d->l.inc) * (d->l.slide ? 0.012f : 1.0f);
        d->l.left -= (int32_t)CTL;
        if (t->lead.fm) {                /* a bleep: a sine bent by another */
            const uint32_t inc = (uint32_t)d->l.inc, mi = (uint32_t)(d->l.inc * t->lead.k);
            const float ix = t->lead.cut * (0.4f + 1.2f * open) * 0.4f * 2147483648.0f;
            for (; i < e; i++) {
                float x;
                d->l.ph += inc;
                d->l.mph += mi;
                x = osin(d->l.ph + (uint32_t)(int32_t)fm_clampf(osin(d->l.mph) * ix * d->l.fenv, -2.1e9f, 2.1e9f));
                x *= d->l.env * d->l.acc * r.g * 0.34f;
                r.g += r.dg;
                d->l.env = env_step(d->l.env, &d->l.up, t->lead.dec);
                d->l.fenv *= t->lead.dec;
                bus_l[i] += x * duck[i];
                bus_r[i] += x * duck[i];
                bus_e[i] += x * we;
                bus_v[i] += x * wet * 0.6f;
            }
        } else {                         /* a squelch: saw or square, a resonant filter twice, and a soft clip */
            const uint32_t inc = (uint32_t)d->l.inc;
            const float ri = 1.0f / d->l.inc;
            const float hz = t->lead.cut * fm_exp2f(2.6f * open - 0.6f + t->lead.env * d->l.fenv * d->l.acc);
            const svc_t c = svc(fm_minf(hz, 5200.0f), t->lead.k), c2 = svc(fm_minf(hz * 1.1f, 6500.0f), 1.2f);
            for (; i < e; i++) {
                float x, bp;
                d->l.ph += inc;
                x = saw_soft(d->l.ph, inc, ri);
                if (t->lead.square)
                    x = 0.6f * (x - saw_soft(d->l.ph + 0x80000000u, inc, ri));
                x = svf(&d->l.f, &c, x * 0.6f, &bp);
                x = svf(&d->l.f2, &c2, bend(x * 1.8f), &bp);
                x *= d->l.env * (0.55f + 0.45f * d->l.acc) * r.g * 0.64f;
                r.g += r.dg;
                d->l.env = env_step(d->l.env, &d->l.up, d->l.left > 0 ? 0.99996f : 0.996f);
                d->l.fenv *= t->lead.dec;
                bus_l[i] += x * duck[i];
                bus_r[i] += x * duck[i];
                bus_e[i] += x * we;
                bus_v[i] += x * wet * 0.4f;
            }
        }
    }
}

static void v_stab(deck_t *d, uint32_t at, uint32_t n, float open, float send, float more)
{
    const track_t *t = &d->t;
    ramp_t r = ramp(d, L_STAB, n);
    const float wet = 0.008f * (float)t->stab.wet, we = wet * send + more;
    const int guitar = t->stab.keys == KEYS_GUITAR;
    uint32_t i, e;
    for (i = at; t->stab.dust && i < at + n; i++) {   /* the groove: ticks, and what is between them */
        const float x = noise();
        if ((nz >> 9 & 0xFFFu) == 7u && (nz >> 21 & 127u) < t->stab.dust)
            d->s.pop = 0.03f + 0.05f * fm_fabsf(x);
        d->s.pop *= 0.93f;
        bus_l[i] += (x * (d->s.pop + 0.0008f)) * d->gain[L_STAB];
        bus_r[i] += (x * (d->s.pop + 0.0008f)) * d->gain[L_STAB];
    }
    if ((d->s.env < QUIET && !d->s.up) || (r.g <= 0.0f && r.dg <= 0.0f))
        return;
    for (i = at; i < at + n; i = e) {
        const svc_t c = svc(t->stab.cut * fm_exp2f(1.8f * open - 0.4f + t->stab.env * d->s.fenv), t->stab.k);
        const float bite = (0.10f + 0.35f * d->s.env * d->s.env + 0.5f * d->s.fenv) * (0.5f + open) * 1.1e9f;
        const float sway = t->stab.keys == KEYS_PIANO ? 0.22f * osin(d->s.lfo) : 0.0f;   /* it leans left and right, as those pianos do */
        e = i + CTL < at + n ? i + CTL : at + n;
        for (; i < e; i++) {
            float x, bp;
            uint32_t k;
            x = 0.0f;
            if (t->stab.keys == KEYS_PIANO) {   /* sines bent by themselves: struck hard, then soft */
                for (k = 0; k < 4u; k++) {
                    d->s.ph[k] += d->s.inc[k];
                    x += osin(d->s.ph[k] + (uint32_t)(int32_t)(osin(d->s.ph[k]) * bite));
                }
            } else {
                for (k = 0; k < 4u; k++) {
                    d->s.ph[k] += d->s.inc[k];
                    x += saw_raw(d->s.ph[k]);
                }
            }
            x = svf(&d->s.f, &c, x * 0.42f, &bp) + 0.35f * bp;
            if (guitar)                  /* thin: the bass has the rest */
                x = 2.5f * bp;
            x *= d->s.env * d->s.vel * r.g * 0.52f;
            r.g += r.dg;
            d->s.env = env_step(d->s.env, &d->s.up, d->s.dec);
            bus_l[i] += x * duck[i] * (1.0f + sway);
            bus_r[i] += x * duck[i] * (1.0f - sway);
            bus_e[i] += x * we;
            bus_v[i] += x * wet * 0.7f;
        }
        d->s.lfo += CTL * 420000u;       /* 4.3 times a second */
        d->s.fenv *= 0.991f;
    }
}

static void v_pad(deck_t *d, uint32_t at, uint32_t n, float open, float more)
{
    const track_t *t = &d->t;
    ramp_t r = ramp(d, L_PAD, n);
    const float cut = fm_clampf(t->pad.cut * fm_exp2f(1.5f * open - 0.5f) * (6.2832f / RATE), 0.005f, 0.6f);
    const float air = (float)t->pad.air * 0.012f;
    const svc_t c = svc(700.0f + 2600.0f * open, 0.35f);
    uint32_t i;
    if ((d->a.env < QUIET && !d->pad_on) || (r.g <= 0.0f && r.dg <= 0.0f))
        return;
    for (i = at; i < at + n; i++) {
        float x, y, bp = 0.0f, g;
        d->a.env += ((d->pad_on ? 1.0f : 0.0f) - d->a.env) * (d->pad_on ? 0.000012f : 0.00003f);
        d->a.ph[0] += d->a.inc[0];
        d->a.ph[1] += d->a.inc[1];
        d->a.ph[2] += d->a.inc[2];
        d->a.ph[3] += d->a.inc[3];
        d->a.ph[4] += d->a.inc[4];
        d->a.ph[5] += d->a.inc[5];
        x = saw_raw(d->a.ph[0]) + saw_raw(d->a.ph[2]) + saw_raw(d->a.ph[4]);
        y = saw_raw(d->a.ph[1]) + saw_raw(d->a.ph[3]) + saw_raw(d->a.ph[5]);
        if (air > 0.0f)
            (void)svf(&d->a.f, &c, noise() * air, &bp);
        d->a.l1 += (x - d->a.l1) * cut;
        d->a.r1 += (y - d->a.r1) * cut;
        d->a.l2 += (d->a.l1 - d->a.l2) * cut;
        d->a.r2 += (d->a.r1 - d->a.r2) * cut;
        g = d->a.env * r.g * 0.21f * duck[i];
        r.g += r.dg;
        x = (d->a.l2 + bp) * g;
        y = (d->a.r2 + bp) * g;
        bus_l[i] += x;
        bus_r[i] += y;
        bus_e[i] += (x + y) * more;
        bus_v[i] += (x + y) * 0.35f;
    }
}

/* ------------------------------------------------- the DJ's own sounds --- */
static struct {
    float roll, rph, rise, rise_to, crash, boom;   /* the snare roll; the noise that rises; crash and boom at a drop */
    uint32_t bph;
    svf_t f, f2;
    float duck, depth;                   /* the pump: the kick pushes everything else down */
    float hlp;
} dj;

static void v_dj(uint32_t at, uint32_t n)
{
    uint32_t i, e;
    if (dj.roll < QUIET && dj.rise < 0.001f && dj.rise_to <= 0.0f && dj.crash < QUIET && dj.boom < QUIET)
        return;
    for (i = at; i < at + n; i = e) {
        const svc_t c = svc(250.0f * fm_exp2f(5.0f * dj.rise), 0.5f);
        const float rg = dj.rise * dj.rise * 0.28f;
        e = i + CTL < at + n ? i + CTL : at + n;
        dj.rise += (dj.rise_to - dj.rise) * (dj.rise_to > dj.rise ? 0.002f : 0.03f);
        for (; i < e; i++) {
            float x = noise(), y, bp, s = 0.0f;
            y = x - dj.hlp;
            dj.hlp += y * 0.35f;
            if (dj.roll > QUIET) {
                dj.rph += 190.0f / RATE;
                dj.rph -= dj.rph >= 1.0f ? 1.0f : 0.0f;
                s = (dj.hlp * 0.5f + osin((uint32_t)(dj.rph * 4294967040.0f)) * 0.35f * dj.roll) * dj.roll;
                dj.roll *= 0.9992f;
            }
            (void)svf(&dj.f, &c, x, &bp);
            s += bp * rg + y * dj.crash * 0.20f;
            dj.crash *= 0.99994f;
            if (dj.boom > QUIET) {
                dj.bph += inc_of(38.0f + 34.0f * dj.boom);
                s += osin(dj.bph) * dj.boom * 0.30f;
                dj.boom *= 0.99993f;
            }
            bus_l[i] += s;
            bus_r[i] += s;
            bus_v[i] += s * 0.25f;
        }
    }
}

/* ------------------------------------------------------- the effects --- */
/* the echo: from side to side, three sixteenths apart */
#define ECN 20480u                       /* three sixteenths at 97 bpm */
static int16_t ec_l[ECN] PLAT_POOL, ec_r[ECN] PLAT_POOL;
static struct { uint32_t w; float len, now, fb, lp, lp2, hp; } ec;
static inline int16_t s16(float x) { return (int16_t)(fm_clampf(x, -1.9f, 1.9f) * 17000.0f); }
#define S16(x) ((float)(x) * (1.0f / 17000.0f))

/* the hall: four delays that feed each other (Hadamard), two all-passes before them */
#define H0 2473u
#define H1 3109u
#define H2 3727u
#define H3 4481u
#define HA 347u
#define HB 557u
static int16_t hl[H0 + H1 + H2 + H3 + HA + HB] PLAT_POOL;
static struct { uint32_t at[6]; float d[4], fb; } ha;

static void fx_space(uint32_t n)         /* bus_e, bus_v -> added to bus_l, bus_r */
{
    int16_t *const b0 = hl, *const b1 = b0 + H0, *const b2 = b1 + H1, *const b3 = b2 + H2, *const ba = b3 + H3, *const bb = ba + HA;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float x, y, l, r, p, q, a, b, c, d;
        uint32_t k;
        ec.now += (ec.len - ec.now) * 0.00005f;
        k = (uint32_t)ec.now;
        x = ec.now - (float)k;
        k = ec.w >= k ? ec.w - k : ec.w + ECN - k;
        {
            const uint32_t k1 = k ? k - 1u : ECN - 1u;
            l = S16(ec_l[k]) * (1.0f - x) + S16(ec_l[k1]) * x;
            r = S16(ec_r[k]) * (1.0f - x) + S16(ec_r[k1]) * x;
        }
        ec.lp += (r - ec.lp) * 0.35f;    /* each turn darker and thinner */
        ec.hp += (ec.lp - ec.hp) * 0.03f;
        ec.lp2 += (l - ec.lp2) * 0.5f;
        ec_l[ec.w] = s16(bus_e[i] + (ec.lp - ec.hp) * ec.fb);
        ec_r[ec.w] = s16(ec.lp2);
        ec.w = ec.w + 1u < ECN ? ec.w + 1u : 0u;
        /* the hall hears the echo a little */
        x = bus_v[i] + (l + r) * 0.12f;
        p = S16(ba[ha.at[4]]);
        y = p - 0.6f * x;
        ba[ha.at[4]] = s16(x + 0.6f * y);
        q = S16(bb[ha.at[5]]);
        x = q - 0.6f * y;
        bb[ha.at[5]] = s16(y + 0.6f * x);
        ha.d[0] += (S16(b0[ha.at[0]]) - ha.d[0]) * 0.42f;
        ha.d[1] += (S16(b1[ha.at[1]]) - ha.d[1]) * 0.42f;
        ha.d[2] += (S16(b2[ha.at[2]]) - ha.d[2]) * 0.42f;
        ha.d[3] += (S16(b3[ha.at[3]]) - ha.d[3]) * 0.42f;
        a = ha.d[0] + ha.d[1];
        b = ha.d[0] - ha.d[1];
        c = ha.d[2] + ha.d[3];
        d = ha.d[2] - ha.d[3];
        y = ha.fb * 0.5f;
        b0[ha.at[0]] = s16(x + (a + c) * y);
        b1[ha.at[1]] = s16(x + (b + d) * y);
        b2[ha.at[2]] = s16((a - c) * y);
        b3[ha.at[3]] = s16((b - d) * y);
        ha.at[0] = ha.at[0] + 1u < H0 ? ha.at[0] + 1u : 0u;
        ha.at[1] = ha.at[1] + 1u < H1 ? ha.at[1] + 1u : 0u;
        ha.at[2] = ha.at[2] + 1u < H2 ? ha.at[2] + 1u : 0u;
        ha.at[3] = ha.at[3] + 1u < H3 ? ha.at[3] + 1u : 0u;
        ha.at[4] = ha.at[4] + 1u < HA ? ha.at[4] + 1u : 0u;
        ha.at[5] = ha.at[5] + 1u < HB ? ha.at[5] + 1u : 0u;
        bus_l[i] += l + (ha.d[0] + ha.d[2]) * 0.8f;
        bus_r[i] += r + (ha.d[1] + ha.d[3]) * 0.8f;
    }
}

/* the tape: the last three quarters of a second of the mix, for the rolls and the brake */
#define TPN 34432u                       /* a beat at 77 bpm */
static int16_t tp[TPN][2] PLAT_POOL;
enum { TP_PLAY, TP_ROLL, TP_BRAKE };
static struct {
    uint32_t mode, w, len, at, start;    /* a roll: len samples from start, played round */
    float back, speed;                   /* the brake: how far behind, how fast */
    float xf;                            /* a short fade over a seam */
    float ll, lr;                        /* the last sample out, for the fade */
} tpx = {.speed = 1.0f};

static void tape_mode(uint32_t m, uint32_t len)
{
    if (tpx.mode == m && (m != TP_ROLL || tpx.len == len))
        return;
    tpx.xf = 1.0f;
    tpx.mode = m;
    tpx.len = len < TPN - 64u ? len : TPN - 64u;
    tpx.at = 0;
    tpx.start = tpx.w;
    tpx.back = 0.0f;
    tpx.speed = 1.0f;
}

static void fx_tape(uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float l = bus_l[i], r = bus_r[i];
        if (tpx.mode == TP_ROLL && tpx.at >= tpx.len) {
            const uint32_t p = tpx.at % tpx.len;
            uint32_t k = tpx.start + p;
            float g = 1.0f;
            if (k >= TPN)
                k -= TPN;
            if (p < 64u)
                g = (float)p * (1.0f / 64.0f);
            else if (tpx.len - p < 64u)
                g = (float)(tpx.len - p) * (1.0f / 64.0f);
            l = S16(tp[k][0]) * g;
            r = S16(tp[k][1]) * g;
        } else {                         /* recording */
            tp[tpx.w][0] = s16(l);
            tp[tpx.w][1] = s16(r);
            if (tpx.mode == TP_BRAKE) {
                uint32_t k = (uint32_t)tpx.back;
                const float f = tpx.back - (float)k;
                uint32_t k1;
                k = tpx.w >= k ? tpx.w - k : tpx.w + TPN - k;
                k1 = k ? k - 1u : TPN - 1u;
                l = (S16(tp[k][0]) * (1.0f - f) + S16(tp[k1][0]) * f) * fm_minf(1.0f, tpx.speed * 4.0f);
                r = (S16(tp[k][1]) * (1.0f - f) + S16(tp[k1][1]) * f) * fm_minf(1.0f, tpx.speed * 4.0f);
                tpx.speed = tpx.speed > 0.00003f ? tpx.speed - 0.0000245f : 0.0f;   /* it stands still after 0.9 s */
                if (tpx.back < (float)(TPN - 300u))
                    tpx.back += 1.0f - tpx.speed;
            }
            tpx.w = tpx.w + 1u < TPN ? tpx.w + 1u : 0u;
        }
        if (tpx.mode == TP_ROLL)
            tpx.at++;
        if (tpx.xf > 0.0f) {             /* a jump of the tape: from where the sound was */
            l += (tpx.ll - l) * tpx.xf;
            r += (tpx.lr - r) * tpx.xf;
            tpx.xf -= 1.0f / 96.0f;
        } else {
            tpx.ll = l;
            tpx.lr = r;
        }
        bus_l[i] = l;
        bus_r[i] = r;
    }
}

/* the filter over the mix, the flanger, the drive, the crusher */
#define FLN 512u
static float fl_l[FLN] PLAT_POOL, fl_r[FLN] PLAT_POOL;
static struct {
    float filt, hp, flang, drive, crush;   /* where they are now (they glide): filt -1 .. 0 .. 1, the rest 0 .. 1 */
    svf_t l, r, l2, r2;
    uint32_t fw, lfo;
    float hold_l, hold_r, cnt;
    float env, gain;                     /* the limiter */
} mfx;

static void fx_master(uint32_t n, float filt, float hp, float flang, float drive, float crush)
{
    uint32_t i, e;
    for (i = 0; i < n; i = e) {
        svc_t c = {0}, h = {0};
        int lo, hi, hi2;
        float up;
        e = i + CTL < n ? i + CTL : n;
        mfx.filt += (filt - mfx.filt) * 0.02f;
        mfx.hp += (hp - mfx.hp) * 0.03f;
        mfx.flang += (flang - mfx.flang) * 0.02f;
        mfx.drive += (drive - mfx.drive) * 0.02f;
        mfx.crush += (crush - mfx.crush) * 0.05f;
        lo = mfx.filt < -0.01f;
        up = mfx.filt > 0.01f ? mfx.filt : 0.0f;
        hi = up > 0.0f;
        hi2 = mfx.hp > 0.01f;
        if (lo)
            c = svc(13000.0f * fm_exp2f(6.6f * mfx.filt), 0.75f);
        else if (hi)
            c = svc(24.0f * fm_exp2f(7.6f * up), 0.75f);
        if (hi2)
            h = svc(30.0f * fm_exp2f(6.6f * mfx.hp), 0.8f);
        for (; i < e; i++) {
            float l = bus_l[i], r = bus_r[i], b, x;
            if (lo) {
                l = svf(&mfx.l, &c, l, &b);
                r = svf(&mfx.r, &c, r, &b);
            } else if (hi) {
                x = svf(&mfx.l, &c, l, &b);
                l = l - c.k * b - x;
                x = svf(&mfx.r, &c, r, &b);
                r = r - c.k * b - x;
            }
            if (hi2) {
                x = svf(&mfx.l2, &h, l, &b);
                l = l - h.k * b - x;
                x = svf(&mfx.r2, &h, r, &b);
                r = r - h.k * b - x;
            }
            if (mfx.flang > 0.005f) {
                float d, f, wl, wr;
                uint32_t k;
                mfx.lfo += 9000u;        /* a turn in eleven seconds */
                d = 24.0f + 190.0f * (1.0f + osin(mfx.lfo));
                k = (uint32_t)d;
                f = d - (float)k;
                wl = fl_l[(mfx.fw - k) & (FLN - 1u)] * (1.0f - f) + fl_l[(mfx.fw - k - 1u) & (FLN - 1u)] * f;
                d = 24.0f + 190.0f * (1.0f + osin(mfx.lfo + 0x40000000u));
                k = (uint32_t)d;
                f = d - (float)k;
                wr = fl_r[(mfx.fw - k) & (FLN - 1u)] * (1.0f - f) + fl_r[(mfx.fw - k - 1u) & (FLN - 1u)] * f;
                fl_l[mfx.fw & (FLN - 1u)] = l + wl * 0.6f * mfx.flang;
                fl_r[mfx.fw & (FLN - 1u)] = r + wr * 0.6f * mfx.flang;
                mfx.fw++;
                l = l * (1.0f - 0.25f * mfx.flang) - wl * 0.65f * mfx.flang;
                r = r * (1.0f - 0.25f * mfx.flang) - wr * 0.65f * mfx.flang;
            }
            if (mfx.drive > 0.005f) {
                const float g = 1.0f + 7.0f * mfx.drive, m = 1.0f + 1.6f * mfx.drive;
                l += (bend(l * g) * m * 0.62f - l) * fm_minf(1.0f, mfx.drive * 4.0f);
                r += (bend(r * g) * m * 0.62f - r) * fm_minf(1.0f, mfx.drive * 4.0f);
            }
            if (mfx.crush > 0.01f) {     /* fewer samples, coarser steps */
                const float q = 256.0f - 246.0f * fm_sqrtf(mfx.crush);
                mfx.cnt += 1.0f;
                if (mfx.cnt >= 1.0f + 13.0f * mfx.crush) {
                    mfx.cnt -= 1.0f + 13.0f * mfx.crush;
                    mfx.hold_l = (float)(int32_t)(l * q) / q;
                    mfx.hold_r = (float)(int32_t)(r * q) / q;
                }
                l += (mfx.hold_l - l) * fm_minf(1.0f, mfx.crush * 6.0f);
                r += (mfx.hold_r - r) * fm_minf(1.0f, mfx.crush * 6.0f);
            }
            bus_l[i] = l;
            bus_r[i] = r;
        }
    }
}

static void fx_out(int32_t *lr, uint32_t n, float level)   /* the limiter, and out */
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float l = bus_l[i] * 1.05f, r = bus_r[i] * 1.05f, p = fm_maxf(fm_fabsf(l), fm_fabsf(r));
        mfx.env = p > mfx.env ? mfx.env + (p - mfx.env) * 0.06f : mfx.env * 0.99994f;
        if (mfx.env > 0.80f) {
            const float g = 0.80f / mfx.env;
            l *= g;
            r *= g;
        }
        p = fm_fabsf(l);
        if (p > 0.75f)
            l *= (0.75f + (p - 0.75f) / (1.0f + (p - 0.75f) * 4.0f)) / p;
        p = fm_fabsf(r);
        if (p > 0.75f)
            r *= (0.75f + (p - 0.75f) / (1.0f + (p - 0.75f) * 4.0f)) / p;
        mfx.gain += (level - mfx.gain) * 0.004f;
        lr[2u * i] = (int32_t)(l * mfx.gain);
        lr[2u * i + 1u] = (int32_t)(r * mfx.gain);
    }
}
