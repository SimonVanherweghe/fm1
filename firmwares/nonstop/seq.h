/* SPDX-License-Identifier: MPL-2.0 */
/* The clock, the two arrangements, the mix between them, and the DJ that does it by itself (AUTO). It runs in the
 * render, a sixteenth at a time; the main loop sends it commands (cq) and the knobs' values (S), and makes the tracks
 * it asks for (rq_new, rq_roll -> nx).
 *   TRACKS  each deck plays its own arrangement; the mix fades between the decks, band by band, and swaps the bass
 *           in the middle, on the line of a phrase
 *   LAYERS  no arrangement: the sixteen layers of the two decks, on and off by hand, all in one key */

enum { MO_TRACKS, MO_LAYERS };
enum { PD_ROLL4, PD_ROLL2, PD_ROLL1, PD_ECHO, PD_HALL, PD_NOLOW, PD_DRUMS, PD_SWEEP, PD_BUILD, PD_BRAKE, PD_CRASH, NPD };

static struct {                          /* the main loop's: where the knobs are */
    volatile uint8_t bpm, energy;        /* 0: by itself */
    volatile uint8_t own_bpm;            /* one style chosen: that style's own tempo */
    volatile uint8_t mixlen;             /* phrases a mix takes: 1, 2 or 4 */
    volatile uint16_t minutes;           /* the wave of energy: how long the set is */
    volatile uint8_t lev[2][NL], tone[2][NL], send[2][NL];   /* 0..20: 10 as made */
    volatile uint8_t eq[2][3];           /* 0..12: 10 as made */
    volatile int8_t filt;                /* -50 .. 50 */
    volatile uint8_t echo, hall, flang, drive, crush, pump;   /* 0..50 */
    volatile uint32_t pads;
} S;

enum { C_PLAY = 1, C_MODE, C_AUTO, C_HOLD, C_KEY, C_MIX, C_XF, C_JUMP, C_MOM };
static volatile uint32_t cq[32], cq_w, cq_r;
static void cmd(uint32_t op, uint32_t a, uint32_t b)
{
    if (cq_w - cq_r < 32u) {
        cq[cq_w % 32u] = op << 24 | a << 16 | b;
        cq_w = cq_w + 1u;
    }
}

/* a moment: the hand's break, drop or climax, over the arrangement or the layers. It is asked for (ask), begins at a bar
 * line, and ends on the line of a phrase; meanwhile the track stands still where it was */
enum { MK_NONE, MK_BREAK, MK_DROP, MK_CLIMAX, NMK };
enum { MP_NONE, MP_LEAD, MP_BREAK, MP_BUILD, MP_PEAK };   /* into the break; the break; up to the drop; everything at once */
static struct {
    volatile uint8_t ask, kind, part, on, skip;   /* on: the deck it is on; skip: to the next part, at the next bar */
    volatile uint32_t b0, len;           /* this part: its first bar, how many */
    uint32_t ask_t;
} mo;

static track_t nx[2];                    /* the tracks the main loop made, taken at a line */
static volatile uint8_t nx_ready[2], nx_layer[2];   /* nx_layer: only a layer of the same track changed */
static volatile uint8_t rq_new[2], rq_roll[2];

static struct {
    volatile uint8_t run, mode, autop, hold, live;   /* live: the deck that leads */
    volatile uint32_t step, bar;         /* since the start */
    volatile uint8_t mask[2], pend[2];   /* the layers sounding; those that change at the next bar */
    volatile uint8_t on[2], fon[2], foff[2];   /* LAYERS: on; TRACKS: the hand's word over the arrangement's */
    volatile uint8_t mix, mix_ask;       /* 1: a mix runs; asked: 1 at the next phrase, 2 at the next bar, at once */
    volatile uint8_t brk, built;         /* LAYERS by itself: phrases of the break left; a build runs */
    volatile uint8_t jump[2];            /* the phrase to go to at the next line, + 1 */
    volatile uint8_t energy, root;       /* root: LAYERS' key */
    volatile float xf, bpm;
    volatile uint32_t secs;
    volatile uint32_t mixes;             /* counted */
    float togo, mix_from, mix_to, sub;
    uint32_t mix_b0, mix_n, played[2], phr, next_brk, dom, saved[2], sec_n;
    uint32_t bp_t;                       /* the BUILD key: steps held; it ends on the bar */
    uint8_t bp, bp_end, was_run, roll_now;
    uint32_t pads_was, shed;
    float open[2][3], eo, ho, es, hs, sweep;   /* es, hs: what still goes into the echo and the hall at a key's start */
    rng_t r;
} sq;

/* ------------------------------------------------------------- energy --- */
static uint32_t energy_at(uint32_t secs, uint32_t minutes)   /* a set's wave: warm up, a first high, the peak at two thirds, let go */
{
    static const uint8_t X[9] = {0, 15, 33, 42, 58, 68, 80, 90, 100}, Y[9] = {15, 35, 65, 50, 80, 100, 92, 60, 30};
    const uint32_t len = minutes * 60u, at = secs % len * 100u / len;
    uint32_t i = 0, e;
    while (i < 7u && at >= X[i + 1u])
        i++;
    e = (uint32_t)((int32_t)Y[i] + ((int32_t)Y[i + 1u] - Y[i]) * (int32_t)(at - X[i]) / (int32_t)(X[i + 1u] - X[i]));
    return secs >= len && e < 35u ? 35u : e;   /* (the next wave does not start from nothing) */
}

/* ------------------------------------------------------------ the mix --- */
static float share(uint32_t d) { return d ? sq.xf : 1.0f - sq.xf; }
static float band(uint32_t d, uint32_t g)   /* a deck's level in a band, by the cross-fader */
{
    const float x = share(d);
    if (sq.mode == MO_LAYERS)
        return 1.0f;
    if (g == G_LOW)                      /* never two basses: they change places in the middle */
        return fm_clampf((x - 0.47f) * 16.7f, 0.0f, 1.0f);
    return fm_clampf(x * (g == G_MID ? 1.6f : 1.8f), 0.0f, 1.0f);
}
static int heard(uint32_t d)
{
    return sq.mode == MO_LAYERS || sq.mix || share(d) > 0.004f;
}
static uint32_t phrase(uint32_t d)
{
    const uint32_t p = (uint32_t)(dk[d].bar < 0 ? 0 : dk[d].bar) / 8u;
    return p < dk[d].t.nph ? p : dk[d].t.nph - 1u;
}
/* (a set is of one kind from beginning to end, and so are both decks: techno, or one of the kinds with a broken beat) */
static uint32_t broken(uint32_t d) { return kind_of(dk[d].t.id.style); }
static float hand_bpm(uint32_t style)    /* the hand's tempo, 110 .. 155, as this kind counts */
{
    return style == S_DNB ? fm_clampf((float)S.bpm * 4.0f / 3.0f, 160.0f, 182.0f)
           : style == S_HIPHOP ? fm_clampf((float)S.bpm * 0.7f, 77.0f, 108.0f) : (float)S.bpm;
}
static uint32_t root_of(uint32_t d) { return sq.mode == MO_LAYERS ? sq.root : dk[d].t.id.root; }

static void mix_start(uint32_t to, uint32_t phrases)
{
    sq.mix_ask = 0;
    sq.mix = 1;
    sq.mix_b0 = sq.bar;
    sq.mix_n = phrases * 8u;
    sq.mix_from = sq.xf;
    sq.mix_to = (float)to;
}

static uint32_t bits(uint32_t m)
{
    uint32_t n = 0;
    for (; m; m &= m - 1u)
        n++;
    return n;
}

static void hit(float crash, float boom)
{
    dj.crash = crash;
    dj.boom = boom;
}

/* ------------------------------------------------------- the moments --- */
static float mo_at(void)                 /* how far this part is, 0 .. 1 */
{
    return ((float)((sq.bar - mo.b0) * 16u + sq.step % 16u) + 1.0f) / (float)(mo.len * 16u);
}
static uint32_t mo_low(uint32_t l)       /* the deck that has the kick, or the bass, when it comes back */
{
    return sq.mode == MO_LAYERS && (sq.on[mo.on ^ 1u] >> l & 1u) ? mo.on ^ 1u : mo.on;
}
static uint32_t wanted(uint32_t d)       /* the layers of a deck, before the hand's word: the arrangement's, or a moment's */
{
    const uint32_t tunes = M(L_LEAD) | M(L_STAB) | M(L_PAD), low = M(L_KICK) | M(L_BASS);
    uint32_t w = sq.mode == MO_LAYERS ? sq.on[d] : dk[d].t.ph_mask[phrase(d)], calm;
    calm = d != mo.on ? w & tunes : (sq.mode == MO_LAYERS ? w & tunes : 0u) | M(dk[d].t.hero) | M(L_PAD);
    switch (mo.part) {
    case MP_LEAD:                        /* the last bar has no ground any more */
        return sq.bar - mo.b0 + 1u >= mo.len ? w & ~low : w;
    case MP_BREAK:
        return calm | (d == mo.on && mo_at() > 0.5f ? M(L_PERC) : 0u);
    case MP_BUILD:
        return calm | (d == mo.on ? M(L_HATS) | M(L_CLAP) | (mo.kind == MK_CLIMAX ? tunes : 0u) : 0u);
    case MP_PEAK:
        w = (d == mo.on ? 0xFFu : w) & ~low;
        return w | (mo_low(L_KICK) == d ? M(L_KICK) : 0u) | (mo_low(L_BASS) == d ? M(L_BASS) : 0u);
    default:
        return w;
    }
}

/* ---------------------------------------------- LAYERS, by itself --- */
static void lay_set(uint32_t d, uint32_t l, int on)
{
    if (on) {
        sq.on[d] |= (uint8_t)M(l);
        if (LGROUP[l] == G_LOW)          /* one kick, one bass */
            sq.on[d ^ 1u] &= (uint8_t)~M(l);
    } else {
        sq.on[d] &= (uint8_t)~M(l);
    }
}
static uint32_t some_layer(uint32_t of)  /* one of these layers */
{
    uint32_t l = rnd(&sq.r, NL);
    while (!(of >> l & 1u))
        l = (l + 1u) % NL;
    return l;
}
static void lay_auto(void)               /* a phrase begins: one thing changes */
{
    const uint32_t d = sq.dom, o = d ^ 1u, ground = M(L_KICK) | M(L_BASS);
    const uint32_t all = sq.on[0] | sq.on[1], n = bits(sq.on[0]) + bits(sq.on[1]);
    const uint32_t want = 4u + (sq.energy * 4u + 50u) / 100u;
    sq.phr++;
    if (sq.brk) {
        sq.brk--;
        sq.built = sq.brk == 1u;
        if (!sq.brk) {                   /* back: everything, and the key of the leading deck */
            sq.root = dk[d].t.id.root;
            sq.on[0] = (uint8_t)sq.saved[0];
            sq.on[1] = (uint8_t)sq.saved[1];
            lay_set(d, L_KICK, 1);
            lay_set(d, L_BASS, 1);
            lay_set(d, L_HATS, 1);
            hit(0.9f, 0.9f);
        }
        return;
    }
    if (sq.phr >= sq.next_brk && (all & ground)) {
        sq.saved[0] = sq.on[0];
        sq.saved[1] = sq.on[1];
        sq.on[0] &= (uint8_t)~(ground | M(L_CLAP));
        sq.on[1] &= (uint8_t)~(ground | M(L_CLAP));
        lay_set(d, L_PAD, 1);
        if (!((sq.on[0] | sq.on[1]) & (M(L_LEAD) | M(L_STAB))))
            lay_set(d, odds(&sq.r, 50) ? L_LEAD : L_STAB, 1);
        sq.brk = (uint8_t)(sq.energy > 60u ? 3u : 2u);
        sq.built = sq.brk == 1u;
        sq.next_brk = sq.phr + 10u + rnd(&sq.r, 8);
        return;
    }
    if (!(all & M(L_KICK))) {
        lay_set(d, L_KICK, 1);
        return;
    }
    if (sq.on[o] && (n >= want || rnd(&sq.r, 2))) {   /* over to the leading deck, a layer at a time */
        const uint32_t l = some_layer(sq.on[o]);
        lay_set(o, l, 0);
        rq_roll[o] |= (uint8_t)M(l);
        if (n <= want)
            lay_set(d, l, 1);
        if (!sq.on[o]) {                 /* it is empty: a new track there */
            rq_new[o] = 1;
            sq.next_brk = sq.next_brk > sq.phr + 4u ? sq.phr + 4u : sq.next_brk;
        }
        return;
    }
    if (n < want && (0xFFu & ~all)) {
        lay_set(d, some_layer(0xFFu & ~all), 1);
        return;
    }
    if (n > want + 1u) {
        lay_set(d, some_layer(sq.on[d]), 0);
        return;
    }
    if (rnd(&sq.r, 3) || sq.on[o]) {     /* one layer in another version */
        rq_roll[d] |= (uint8_t)M(some_layer(sq.on[d] & ~ground ? sq.on[d] & ~ground : 0xFFu));
    } else {                             /* the other deck takes the lead */
        sq.dom = o;
        lay_set(o, some_layer(M(L_HATS) | M(L_PERC) | M(L_CLAP)), 1);
    }
}

static void mo_part(uint32_t part, uint32_t len)
{
    mo.part = (uint8_t)part;
    mo.b0 = sq.bar;
    mo.len = len;
}
static void mo_end(void) { mo.ask = mo.kind = mo.part = mo.skip = 0; }
static void mo_land(void)                /* the drop: the ground is back, and the track goes on in a main part */
{
    deck_t *k = &dk[mo.on];
    hit(1.0f, 1.0f);
    if (sq.mode == MO_LAYERS) {
        lay_set(mo_low(L_KICK), L_KICK, 1);
        lay_set(mo_low(L_BASS), L_BASS, 1);
        lay_set(mo.on, L_HATS, 1);
        sq.next_brk = sq.phr + 10u;
    } else {
        uint32_t p = phrase(mo.on);
        while (p < k->t.outro && k->t.ph_sec[p] != SE_MAIN)
            p++;
        k->bar = (int32_t)((p < k->t.outro ? p : k->t.main1) * 8u + sq.bar % 8u);
        sq.foff[mo.on] &= (uint8_t)~(M(L_KICK) | M(L_BASS));
    }
}
static uint32_t to_line(uint32_t least)  /* bars to the line of a phrase, so many at the least */
{
    const uint32_t n = 8u - sq.bar % 8u;
    return n < least ? n + 8u : n;
}
static void mix_done(void)
{
    const uint32_t to = sq.mix_to > 0.5f;
    sq.xf = sq.mix_to;
    sq.live = (uint8_t)to;
    sq.mix = 0;
    sq.mixes++;
}
static void moments(void)                /* at each bar: does one begin, or go on to its next part? */
{
    if (mo.kind && (mo.skip || sq.bar - mo.b0 >= mo.len)) {
        mo.skip = 0;
        if (mo.part == MP_LEAD) {
            mo_part(MP_BREAK, to_line(4));
            hit(0.7f, 0.8f);
        } else if (mo.part == MP_BREAK) {
            mo_part(MP_BUILD, to_line(4) + (mo.kind == MK_CLIMAX ? 8u : 0u));
        } else if (mo.part == MP_BUILD) {
            mo_land();
            if (mo.kind == MK_CLIMAX)
                mo_part(MP_PEAK, to_line(4) + 8u);
            else
                mo_end();
        } else {
            mo_end();
            hit(0.6f, 0.0f);
        }
    }
    if (mo.ask && !mo.kind && !sq.mix && !sq.mix_ask && sq.step - mo.ask_t >= 12u) {   /* (12: time to press again) */
        mo.kind = mo.ask;
        mo.ask = 0;
        if (sq.mode == MO_LAYERS) {
            if (sq.brk) {                /* it was in a break of its own: this one instead */
                sq.on[0] = (uint8_t)sq.saved[0];
                sq.on[1] = (uint8_t)sq.saved[1];
            }
            sq.brk = sq.built = 0;
            mo.on = (uint8_t)(bits(sq.on[sq.dom ^ 1u]) > bits(sq.on[sq.dom]) ? sq.dom ^ 1u : sq.dom);
        } else {
            mo.on = sq.live;
        }
        if (mo.kind == MK_BREAK) {
            mo_part(MP_LEAD, to_line(2));
        } else if (mo.kind == MK_DROP) {
            mo_part(MP_BUILD, to_line(4));
        } else {
            mo_part(MP_BREAK, to_line(4));
            hit(0.7f, 0.8f);
        }
    }
}

static int32_t chord_at(uint32_t d)      /* where the chords are: two bars each, in hip hop one */
{
    return dk[d].bar < 0 ? 0 : dk[d].t.stab.move[(uint32_t)dk[d].bar / (dk[d].t.id.style == S_HIPHOP || dk[d].t.id.style == S_DISCO ? 1u : 2u) & 3u];
}
static uint32_t qual_at(uint32_t d)      /* ... and which chord is there */
{
    return dk[d].bar < 0 ? 0u : dk[d].t.stab.qual[(uint32_t)dk[d].bar / (dk[d].t.id.style == S_DISCO ? 1u : 2u) & 3u];
}
static int32_t moved(uint32_t d) { return broken(d) ? chord_at(d) : 0; }   /* not in techno: the bass and the pad go with them */

/* ------------------------------------------------------------ the bar --- */
static void set_mode(uint32_t m)
{
    uint32_t d;
    if (m == sq.mode)
        return;
    mo_end();
    if (m == MO_LAYERS) {                /* what sounds now stays */
        const uint32_t live = sq.xf > 0.5f;
        for (d = 0; d < 2u; d++) {
            const uint32_t big = share(d) > 0.5f;
            sq.on[d] = (uint8_t)(share(d) < 0.05f ? 0u : sq.mask[d] & (big ? 0xFFu : ~(M(L_KICK) | M(L_BASS))));
            if (dk[d].bar < 0)
                dk[d].bar = (int32_t)(sq.bar % 8u);
        }
        if (!sq.run) {                   /* something to begin with */
            sq.on[live] = M(L_KICK) | M(L_HATS) | M(L_PERC);
            sq.on[live ^ 1u] = 0;
        }
        sq.root = dk[live].t.id.root;
        sq.dom = live;
        sq.brk = sq.built = 0;
        sq.phr = 0;
        sq.next_brk = 8u + rnd(&sq.r, 6);
        sq.mix = sq.mix_ask = 0;
    } else {                             /* the deck with the most layers takes over, in its main part */
        const uint32_t live = bits(sq.on[1]) > bits(sq.on[0]);
        sq.xf = (float)live;
        sq.live = (uint8_t)live;
        dk[live].bar = (int32_t)(dk[live].t.main1 * 8u + sq.bar % 8u);
        sq.fon[0] = sq.fon[1] = sq.foff[0] = sq.foff[1] = 0;
        sq.brk = sq.built = 0;
    }
    sq.mode = (uint8_t)m;
}

static void take(uint32_t d, int line)   /* a track made ready: at once on a silent deck, else on the line */
{
    deck_t *k = &dk[d];
    uint32_t l;
    if (!nx_ready[d])
        return;
    if (!nx_layer[d] && k->bar >= 0 && sq.mode == MO_TRACKS && !line)
        return;
    k->t = nx[d];
    if (!nx_layer[d]) {
        sq.fon[d] = sq.foff[d] = sq.jump[d] = 0;
        if (k->bar >= 0 && sq.mode == MO_TRACKS)   /* it is being heard: not from the intro */
            k->bar = (int32_t)(k->t.main1 * 8u);
        if (sq.run && sq.mode == MO_TRACKS && k->bar >= 0)
            hit(0.7f, 0.5f);
        for (l = 0; l < NL; l++)         /* the hands' settings belonged to the old one */
            S.lev[d][l] = S.tone[d][l] = S.send[d][l] = 10;
        for (l = 0; l < 3u; l++)
            S.eq[d][l] = 10;
    }
    nx_ready[d] = 0;
}

static void bar_line(void)
{
    const int line = sq.bar % 8u == 0u;
    const uint32_t auto_e = energy_at(sq.secs, S.minutes);
    uint32_t d;
    float goal;
    sq.energy = (uint8_t)(S.energy ? S.energy : auto_e);
    for (d = 0; d < 2u; d++) {
        deck_t *k = &dk[d];
        if (k->bar < 0 || !sq.step)
            continue;
        k->bar++;
        sq.played[d]++;
        if (k->bar % 8)
            continue;
        if (sq.jump[d]) {
            k->bar = (sq.jump[d] - 1) * 8;
            sq.jump[d] = 0;
        } else if (mo.kind || (sq.hold && !sq.mix)) {
            k->bar -= 8;
        }
        if (sq.mode == MO_TRACKS && d == sq.live && !sq.mix && !mo.kind && k->bar == k->t.outro * 8 && !sq.mix_ask) {
            if (sq.autop)
                sq.mix_ask = 1;          /* the outro: the next track comes in under it */
            else
                k->bar = k->t.main1 * 8; /* nobody mixes: the main part again */
        }
        if (k->bar >= k->t.nph * 8)
            k->bar = k->t.main1 * 8;
    }
    if (sq.mix && sq.bar - sq.mix_b0 >= sq.mix_n) {
        mix_done();
    }
    if (sq.mix_ask == 2u && sq.mode == MO_TRACKS) {   /* a cut: on the bar */
        const uint32_t to = sq.live ^ 1u;
        mo_end();
        sq.mix = sq.mix_ask = 0;
        dk[to].bar = (int32_t)(dk[to].t.main1 * 8u + sq.bar % 8u);
        sq.xf = (float)to;
        sq.live = (uint8_t)to;
        sq.mixes++;
        hit(0.8f, 0.8f);
    } else if (sq.mix_ask == 1u && line && sq.mode == MO_TRACKS && !sq.mix && !mo.kind) {
        const uint32_t to = sq.live ^ 1u;
        const int out = phrase(sq.live) >= dk[sq.live].t.outro;
        if (nx_ready[to] || dk[to].t.nph) {
            take(to, 1);
            mix_start(to, out ? (uint32_t)(dk[sq.live].t.nph - dk[sq.live].t.outro) : S.mixlen);
        }
    }
    for (d = 0; d < 2u; d++) {           /* decks that begin, or were faded away */
        deck_t *k = &dk[d];
        if (heard(d)) {
            take(d, line);
            if (k->bar < 0) {
                k->bar = (int32_t)(sq.bar % 8u);
                sq.played[d] = 0;
            }
        } else if (k->bar >= 0) {
            k->bar = -1;
            k->pad_on = 0;
            sq.fon[d] = sq.foff[d] = 0;
            if (sq.played[d] >= 8u)
                rq_new[d] = 1;           /* it was heard: another one for the next time */
        } else {
            take(d, 1);
        }
    }
    if (sq.mode == MO_TRACKS && !sq.mix)
        sq.live = sq.xf > 0.5f;
    moments();
    if (line && sq.step && sq.mode == MO_LAYERS && sq.autop && !sq.hold && !mo.kind)
        lay_auto();
    /* the tempo glides */
    d = sq.mode == MO_LAYERS ? sq.dom : sq.mix ? (uint32_t)(sq.mix_to > 0.5f) : sq.live;
    goal = hand_bpm(dk[d].t.id.style);
    if (broken(d)) {                     /* its own tempo, or the hand's */
        goal = S.bpm ? goal : (float)dk[d].t.bpm;
    } else if (!S.bpm) {                 /* the energy's tempo, and the track pulls it its way, a few beats at most */
        const float own = dk[d].t.bpm;
        const float e = 122.0f + 0.16f * (float)sq.energy;
        goal = S.own_bpm ? own : e + fm_clampf(own - e, -4.0f, 4.0f);
    }
    if (!sq.step)
        sq.bpm = goal;
    else
        sq.bpm += fm_clampf(goal - sq.bpm, S.bpm ? -3.0f : -0.25f, S.bpm ? 3.0f : 0.25f);
    for (d = 0; d < 2u; d++) {
        const track_t *t = &dk[d].t;
        uint32_t m = 0;
        if (dk[d].bar >= 0) {
            if (sq.mode == MO_LAYERS) {
                m = wanted(d);
            } else {
                const uint32_t p = phrase(d), w = wanted(d);
                sq.fon[d] &= (uint8_t)~w;      /* the arrangement came round to it: the hand lets go */
                sq.foff[d] &= (uint8_t)w;
                m = (w | sq.fon[d]) & ~(uint32_t)sq.foff[d];
                if (p && !mo.kind && !(dk[d].bar % 8) && t->ph_sec[p] == SE_BREAK && t->ph_sec[p - 1u] != SE_BREAK && share(d) > 0.4f)
                    hit(0.6f, 0.7f);
                if (p && !(dk[d].bar % 8) && t->ph_sec[p] == SE_MAIN && t->ph_sec[p - 1u] != SE_MAIN && share(d) > 0.4f)
                    hit(t->ph_sec[p - 1u] == SE_BUILD ? 1.0f : 0.5f, t->ph_sec[p - 1u] == SE_BUILD ? 1.0f : 0.0f);
            }
        }
        sq.mask[d] = (uint8_t)m;
        sq.pend[d] = 0;
        dk[d].pad_on = m >> L_PAD & 1u;
        if (dk[d].pad_on) {
            uint32_t i;
            for (i = 0; i < 3u; i++) {
                float n = (float)(mid_root(root_of(d)) + tone(t->pad.note[i], qual_at(d)) + moved(d));
                if (n > 72.0f)
                    n -= 12.0f;
                dk[d].a.inc[2u * i] = inc_of(hz_of(n) * 0.9970f);
                dk[d].a.inc[2u * i + 1u] = inc_of(hz_of(n) * 1.0030f);
            }
        }
    }
    if (sq.bp_end) {                     /* the BUILD key was let go: it lands here */
        sq.bp = sq.bp_end = 0;
        hit(1.0f, 1.0f);
    }
}

/* ------------------------------------------------------- a sixteenth --- */
static void kick_now(deck_t *k, float vel)
{
    static const float DUCKS[NSTYLE] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.7f, 0.55f, 0.35f, 0.4f, 0.9f, 0.35f};   /* how much the rest gives way */
    k->k.env = 1.0f;
    k->k.pit = 1.0f;
    k->k.ph = 0;
    k->k.vel = vel;
    k->k.clk = 90;
    if (k->to[L_KICK] > 0.1f)
        dj.duck = fm_minf(1.0f, k->to[L_KICK]) * DUCKS[k->t.id.style];
}

static float building(uint32_t d)        /* 0 no; how far a deck's build is, 0 .. 1 */
{
    const uint32_t b = (uint32_t)dk[d].bar % 8u;
    if (dk[d].bar < 0)
        return 0.0f;
    if (mo.kind)
        return mo.part == MP_BUILD && d == mo.on ? mo_at() : 0.0f;
    if (sq.mode == MO_LAYERS)
        return sq.built && d == sq.dom ? ((float)(sq.bar % 8u * 16u + sq.step % 16u) + 1.0f) / 128.0f : 0.0f;
    if (dk[d].t.ph_sec[phrase(d)] != SE_BUILD || share(d) < 0.4f)
        return 0.0f;
    return ((float)(b * 16u + sq.step % 16u) + 1.0f) / 128.0f;
}

static int hush(uint32_t d)              /* the beat of nothing before a drop; two before a climax */
{
    const uint32_t st = sq.step % 16u;
    if (building(d) <= 0.0f)
        return 0;
    if (mo.kind)
        return sq.bar - mo.b0 + 1u >= mo.len && st >= (mo.kind == MK_CLIMAX ? 8u : 12u);
    return (sq.mode == MO_LAYERS ? sq.bar : (uint32_t)dk[d].bar) % 8u == 7u && st >= 12u;
}
static float coming(uint32_t d)          /* a break comes: how far the last four bars before it are, 0 .. 1 */
{
    const track_t *t = &dk[d].t;
    const uint32_t p = phrase(d), b = (uint32_t)dk[d].bar % 8u;
    if (mo.kind)
        return mo.part == MP_LEAD && d == mo.on ? mo_at() : 0.0f;
    if (dk[d].bar < 0 || sq.mode == MO_LAYERS || sq.hold || share(d) < 0.4f || b < 4u || p + 1u >= t->nph
        || t->ph_sec[p] == SE_BREAK || t->ph_sec[p + 1u] != SE_BREAK)
        return 0.0f;
    return ((float)((b - 4u) * 16u + sq.step % 16u) + 1.0f) / 64.0f;
}

static void deck_step(uint32_t d)
{
    deck_t *k = &dk[d];
    const track_t *t = &k->t;
    const uint32_t st = sq.step % 16u, bit = 1u << st, bar = (uint32_t)k->bar, m = sq.mask[d];
    const uint32_t seed = t->id.seed, p = bar / 8u, luck = hash3(seed, bar, st);
    const uint32_t root = root_of(d);
    uint32_t fill = 0, i;
    int n;
    if (sq.mode == MO_LAYERS ? sq.bar % 8u == 7u : bar % 8u == 7u) {   /* the phrase's last bar: a fill, most of the time */
        fill = hash3(seed, sq.mode == MO_LAYERS ? sq.bar / 8u : p, 5) % 7u;
        if (building(d) > 0.0f)
            fill = 0;
    }
    if (hush(mo.kind ? mo.on : d))
        return;
    if (fill == 6u && rap(t->id.style) && st >= 8u && st < 14u)
        return;                          /* half a bar of next to nothing: what rings, rings on */
    if (m & M(L_KICK)) {
        uint32_t on = bar % 2u ? t->kick.odd : t->kick.steps;
        if (bar % 4u == 3u)
            on |= t->kick.extra;
        if (fill == 1u && st >= 12u)
            on = 0;
        if (fill == 2u && st >= 8u)
            on = 0;
        if (fill == 4u && !rap(t->id.style))
            on |= 0xA000u;
        if (on & bit)
            kick_now(k, (0x1111u & bit) || broken(d) == S_DNB ? 1.0f : st & 1u && broken(d) ? 0.7f : 0.8f);
    }
    if ((m & M(L_BASS)) && (n = t->bass.note[st]) != NOTE_NONE && (t->bass.on[bar & 1u] & bit)) {
        const int slid = (t->bass.slide & bit) && k->b.env > 0.15f;
        n = tone(n, qual_at(d)) + low_root(root) + moved(d);
        k->b.to = hz_of((float)(n < 29 ? n + 12 : n));   /* (under 43 Hz hardly anything sounds) */
        k->b.gl = slid ? 0.018f : 0.09f;
        if (!slid) {
            k->b.hz = t->bass.type == BA_808 ? k->b.to * 1.7f : k->b.to;
            k->b.inc = inc_of(k->b.hz);
            k->b.rinc = 1.0f / (float)k->b.inc;
            k->b.fenv = 1.0f;
            k->b.vel = (float)t->bass.vel[st] * 0.01f;
        }
        k->b.up = 1;
    }
    if (m & M(L_HATS)) {
        uint32_t v = t->hats.closed[st];
        if (!v && luck % 29u == 0u)
            v = 30;
        for (i = 0; i < 3u; i++) {       /* a roll: it takes the place of the steps under it. Not always all three */
            const uint32_t at = t->hats.roll[i].at, len = t->hats.roll[i].len;
            if (!t->hats.roll[i].hits || bar % 4u != t->hats.roll[i].bar || hash3(seed, bar, 90u + i) % 4u == 0u)
                continue;
            if (st == at) {
                k->h.hits = t->hats.roll[i].hits;
                k->h.gap = RATE * 60.0f / 4.0f / sq.bpm * (float)len / (float)k->h.hits;
                k->h.wait = 0.0f;
                k->h.vel = 0.42f;
            }
            if (st >= at && st < at + len)
                v = 0;
        }
        if (v) {
            k->h.cenv = (float)v * 0.0085f;
            k->h.oenv *= 0.3f;
        }
        if ((t->hats.open & bit) && (sq.mode == MO_LAYERS || t->ph_sec[p] != SE_INTRO || p))
            k->h.oenv = 0.85f;
        if (mo.part == MP_PEAK && d == mo.on && !(st % 4u))
            k->h.renv = 0.8f;
        else if ((t->hats.ride & bit) && (sq.mode == MO_LAYERS || t->ph_sec[p] == SE_MAIN))
            k->h.renv = st % 4u ? 0.55f : 0.85f;
    }
    if (m & M(L_CLAP)) {
        k->c.vel = !broken(d) || ((bar % 4u == 3u ? t->clap.turn : t->clap.steps) & bit) || !(t->clap.ghost & bit) ? 1.0f : 0.28f;
        if ((bar % 4u == 3u ? t->clap.turn : t->clap.steps) & bit)
            k->c.hits = t->clap.rim ? 1u : 3u;
        else if ((t->clap.ghost & bit) && (bar % 2u || broken(d)))
            k->c.hits = 1;
        else if (fill == 3u && st >= 12u)
            k->c.hits = 1;
        if (k->c.hits)
            k->c.wait = (float)t->clap.late;
    }
    if (m & M(L_PERC))
        for (i = 0; i < 2u; i++)
            if ((t->id.style == S_MINIMAL && (luck >> (8u + 4u * i) & 15u) == 0u) !=   /* minimal: now and then one more, or less */
                (t->perc[i].steps >> sq.step % t->perc[i].len & 1u) || (fill == 5u && st >= 10u && (luck >> i & 1u))) {
                k->p[i].env = 1.0f;
                k->p[i].pit = 1.0f;
                k->p[i].vel = (float)t->perc[i].vel * 0.01f * (luck % 5u ? 1.0f : 0.6f);
            }
    if (m & M(L_LEAD)) {
        const uint32_t at = sq.step % t->lead.len, ev = hash3(seed + t->id.ver[L_LEAD], bar / 16u, at) % 12u;
        n = t->lead.note[at];            /* every 16 bars another note or two: it grows, it does not repeat */
        if (bar >= 16u && ev == 0u)
            n = n == NOTE_NONE ? 12 : NOTE_NONE;
        else if (bar >= 16u && ev == 1u && n != NOTE_NONE)
            n = n >= 12 ? n - 12 : n + 12;
        if (n != NOTE_NONE && (t->lead.bars >> bar % 4u & 1u)) {
            const int slid = !t->lead.fm && (t->lead.slide >> (at ? at - 1u : t->lead.len - 1u) & 1u) && k->l.env > 0.2f;
            const int32_t note = mid_root(root) + n + (t->lead.fm ? 12 : -12);
            k->l.to = hz_of((float)note) * (4294967296.0f / RATE);
            k->l.slide = (uint8_t)slid;
            k->l.acc = t->lead.accent >> at & 1u ? 1.0f : 0.65f;
            k->l.left = (int32_t)(RATE * 60.0f / 4.0f / sq.bpm * (t->lead.slide >> at & 1u ? 1.1f : 0.6f));
            if (!slid) {
                k->l.fenv = 1.0f;
                k->l.up = 1;
                if (k->l.inc < 1.0f)
                    k->l.inc = k->l.to;
            }
        }
    }
    if ((m & M(L_STAB)) && (t->stab.steps >> sq.step % 32u & 1u)) {
        const int32_t base = mid_root(root) + chord_at(d);
        for (i = 0; i < 4u; i++)
            k->s.inc[i] = inc_of(hz_of((float)(base + tone(t->stab.chord[i], qual_at(d)))) * (1.0f + (i & 1u ? t->stab.wide : -t->stab.wide)));
        k->s.fenv = 1.0f;
        k->s.vel = luck % 4u ? 1.0f : 0.75f;
        k->s.dec = t->stab.dec;
        if (t->stab.mute >> sq.step % 32u & 1u) {   /* a scratch over the strings */
            k->s.vel *= 0.35f;
            k->s.dec = 0.9975f;
        }
        k->s.up = 1;
    }
}

static void do_cmds(void)
{
    while (cq_r != cq_w) {
        const uint32_t c = cq[cq_r % 32u], a = c >> 16 & 0xFFu, b = c & 0xFFFFu;
        cq_r = cq_r + 1u;
        switch (c >> 24) {
        case C_PLAY:
            sq.run = (uint8_t)a;
            break;
        case C_MODE:
            set_mode(a);
            break;
        case C_AUTO:
            sq.autop = (uint8_t)a;
            break;
        case C_HOLD:
            sq.hold = (uint8_t)a;
            break;
        case C_KEY:                      /* deck a, layer b: on or off, heard at the next bar */
            if (sq.mode == MO_LAYERS) {
                lay_set(a, b, !(sq.on[a] >> b & 1u));
                sq.brk = 0;
                sq.built = 0;
            } else {
                const uint32_t bt = M(b), w = dk[a].bar >= 0 ? wanted(a) : 0u;
                const uint32_t now = ((w | sq.fon[a]) & ~(uint32_t)sq.foff[a]) & bt;
                sq.fon[a] &= (uint8_t)~bt;
                sq.foff[a] &= (uint8_t)~bt;
                if (now && (w & bt))
                    sq.foff[a] |= (uint8_t)bt;
                else if (!now && !(w & bt))
                    sq.fon[a] |= (uint8_t)bt;
            }
            sq.pend[a] ^= (uint8_t)M(b);
            if (sq.mode == MO_LAYERS && LGROUP[b] == G_LOW)
                sq.pend[a ^ 1u] = (sq.mask[a ^ 1u] ^ sq.on[a ^ 1u]) & 0xFFu;
            break;
        case C_MIX:
            if (sq.mode != MO_TRACKS)
                break;
            if (sq.mix) {                /* during a mix: finish it now */
                mix_done();
            } else {
                sq.mix_ask = sq.mix_ask ? 2u : 1u;
            }
            break;
        case C_XF:                       /* the hand on the fader: the mix that ran is the hand's now */
            sq.mix = sq.mix_ask = 0;
            sq.xf = (float)b * 0.01f;
            sq.sub = 0.0f;
            break;
        case C_MOM:                      /* a: which one, 0 none after all; b: on to the next part */
            if (b) {
                mo.skip = mo.kind != 0;
            } else {
                mo.ask = (uint8_t)a;
                mo.ask_t = sq.step;
            }
            break;
        case C_JUMP:
            sq.jump[a] = (uint8_t)b;
            break;
        default:
            break;
        }
    }
}

static void seq_start(void)
{
    uint32_t d;
    sq.step = sq.bar = 0;
    sq.togo = 0.0f;
    sq.mix = sq.mix_ask = sq.hold = 0;
    sq.brk = sq.built = sq.bp = sq.bp_end = 0;
    mo_end();
    if (sq.mode == MO_TRACKS) {
        sq.xf = sq.xf > 0.5f ? 1.0f : 0.0f;
        sq.live = sq.xf > 0.5f;
    }
    for (d = 0; d < 2u; d++) {
        dk[d].bar = sq.mode == MO_LAYERS || d == sq.live ? 8 : -1;   /* (the first phrase of a set may be skipped) */
        sq.fon[d] = sq.foff[d] = sq.jump[d] = 0;
        sq.played[d] = 0;
    }
}

static void seq_step(void)
{
    const uint32_t st = sq.step % 16u, pads = S.pads;
    float rise = 0.0f;
    uint32_t d;
    if (!st) {
        if (sq.step)
            sq.bar++;
        bar_line();
    }
    if (sq.mix)
        sq.xf = sq.mix_from + (sq.mix_to - sq.mix_from) * ((float)((sq.bar - sq.mix_b0) * 16u + st) / (float)(sq.mix_n * 16u));
    /* the BUILD key: a roll that gets denser, noise that rises, no ground; let go, it lands on the next bar */
    if ((pads >> PD_BUILD & 1u) && !sq.bp) {
        sq.bp = 1;
        sq.bp_t = 0;
    }
    if (sq.bp && !(pads >> PD_BUILD & 1u))
        sq.bp_end = 1;
    if (sq.bp && (pads >> PD_BUILD & 1u))
        sq.bp_end = 0;
    if (sq.bp) {
        rise = fm_minf(1.0f, (float)sq.bp_t / 96.0f);
        if (sq.bp_t % (sq.bp_t < 32u ? 4u : sq.bp_t < 64u ? 2u : 1u) == 0u)
            dj.roll = 0.35f + 0.4f * rise;
        sq.bp_t++;
    }
    for (d = 0; d < 2u; d++) {
        const track_t *t = &dk[d].t;
        const float b = building(d), e = (float)sq.energy * 0.01f;
        const uint32_t sec = dk[d].bar >= 0 ? t->ph_sec[phrase(d)] : 0u;
        const float base = 0.22f + 0.18f * e + (sq.mode == MO_TRACKS && sec == SE_MAIN ? 0.10f : 0.0f) + 0.40f * b
                           + (mo.part == MP_PEAK ? 0.12f : 0.0f);
        float turn = (float)(sq.step % 4096u) * t->lead.lfo;
        sq.open[d][0] = base + 0.20f * (1.0f - fm_cosf(6.2831853f * (turn - fm_floorf(turn))));
        turn = (float)(sq.step % 4096u) * t->pad.lfo;
        sq.open[d][1] = base + 0.18f * (1.0f - fm_cosf(6.2831853f * (turn - fm_floorf(turn))));
        sq.open[d][2] = base;
        if (t->id.style == S_HOUSE && t->stab.keys == KEYS_SAW)   /* the filter over the loop, for minutes */
            sq.open[d][2] = base + 0.22f * (1.0f - fm_cosf(6.2831853f * (turn - fm_floorf(turn))));
        if (b > 0.0f) {
            const uint32_t bb = (uint32_t)(b * 7.999f);
            rise = fm_maxf(rise, b);
            if (!hush(d) && st % (bb < 4u ? 4u : bb < 6u ? 2u : 1u) == 0u && bb >= 2u)
                dj.roll = fm_maxf(dj.roll, 0.22f + 0.40f * b);
            if (hush(d))
                rise = 0.0f;
        }
        rise = fm_maxf(rise, 0.55f * coming(d));
        if (dk[d].bar >= 0)
            deck_step(d);
    }
    dj.rise_to = rise;
    if ((pads >> PD_CRASH & 1u) && !(sq.pads_was >> PD_CRASH & 1u))
        hit(1.0f, 0.8f);
    sq.pads_was = pads;
    /* the tape's keys: from the next sixteenth on */
    {
        const float s16th = RATE * 60.0f / 4.0f / sq.bpm;
        if (pads >> PD_BRAKE & 1u)
            tape_mode(TP_BRAKE, 0);
        else if (pads >> PD_ROLL1 & 1u)
            tape_mode(TP_ROLL, (uint32_t)(s16th + 0.5f));
        else if (pads >> PD_ROLL2 & 1u)
            tape_mode(TP_ROLL, (uint32_t)(s16th * 2.0f + 0.5f));
        else if (pads >> PD_ROLL4 & 1u)
            tape_mode(TP_ROLL, (uint32_t)(s16th * 4.0f + 0.5f));
        else
            tape_mode(TP_PLAY, 0);
    }
    sq.step = sq.step + 1u;
}

/* ---------------------------------------------------------- the render --- */
static void levels(void)                 /* where each layer's level goes: the mix, the bands, the knob, the keys held */
{
    const uint32_t pads = S.pads;
    uint32_t d, l;
    for (d = 0; d < 2u; d++) {
        float g[3];
        for (l = 0; l < 3u; l++) {
            const float e = (float)S.eq[d][l] * 0.1f;
            g[l] = band(d, l) * e * e;
        }
        if ((pads >> PD_NOLOW & 1u) || sq.bp)
            g[G_LOW] = 0.0f;
        if (pads >> PD_DRUMS & 1u)
            g[G_MID] = 0.0f;
        for (l = 0; l < NL; l++) {
            const float v = (float)S.lev[d][l] * 0.1f;
            dk[d].to[l] = g[LGROUP[l]] * v * v;
        }
    }
}

static float send_of(uint32_t d, uint32_t l) { return fm_minf(1.0f, (float)S.send[d][l] * 0.1f); }   /* its own echo, less */
static float more_of(uint32_t d, uint32_t l) { return fm_maxf(0.0f, (float)S.send[d][l] - 10.0f) * 0.06f; }   /* ... or more */

static void segment(uint32_t at, uint32_t n)
{
    const float depth = (float)S.pump * 0.0185f, back = 60.0f / 4.0f / sq.bpm * 1.5f;   /* the pump lets go within a beat */
    const float dd = 1.0f - 1.0f / (back * 0.55f * RATE);
    uint32_t i, d;
    for (i = at; i < at + n; i++) {
        dj.duck *= dd;
        dj.depth += (dj.duck - dj.depth) * 0.02f;
        duck[i] = 1.0f - fm_minf(depth, 0.96f) * dj.depth;
    }
    for (d = 0; d < 2u; d++) {
        deck_t *k = &dk[d];
        const float to[3] = {((float)S.tone[d][L_LEAD] - 10.0f) * 0.06f, ((float)S.tone[d][L_PAD] - 10.0f) * 0.06f,
                             ((float)S.tone[d][L_STAB] - 10.0f) * 0.06f};
        v_kick(k, at, n);
        v_bass(k, at, n, sq.open[d][2] + ((float)S.tone[d][L_BASS] - 10.0f) * 0.12f);
        v_hats(k, at, n, more_of(d, L_HATS));
        v_clap(k, at, n, send_of(d, L_CLAP), more_of(d, L_CLAP));
        v_perc(k, at, n, 0.15f * send_of(d, L_PERC) + more_of(d, L_PERC));
        v_lead(k, at, n, fm_clampf(sq.open[d][0] + to[0], -0.3f, 1.4f), send_of(d, L_LEAD), more_of(d, L_LEAD));
        v_stab(k, at, n, fm_clampf(sq.open[d][2] + 0.1f + to[2], -0.3f, 1.4f), send_of(d, L_STAB),
               more_of(d, L_STAB));
        if (!sq.shed || d == sq.live)
            v_pad(k, at, n, fm_clampf(sq.open[d][1] + to[1], -0.3f, 1.4f), more_of(d, L_PAD));
    }
    v_dj(at, n);
}

static struct { float l, r; } hpx;       /* the lows left out of what the ECHO and HALL knobs send */
static void render_all(int32_t *lr, uint32_t n, float level)
{
    const uint32_t pads = S.pads;
    const float ke = (float)S.echo * 0.02f, kh = (float)S.hall * 0.02f;
    float dark = 0.0f, thin = 0.0f;
    uint32_t i, at = 0;
    do_cmds();
    if (sq.run && !sq.was_run)
        seq_start();
    if (!sq.run && sq.was_run) {
        dj.rise_to = 0.0f;
        dk[0].pad_on = dk[1].pad_on = 0;
        tape_mode(TP_PLAY, 0);
    }
    sq.was_run = sq.run;
    if (sq.shed)
        sq.shed--;
    for (i = 0; i < n; i++)
        bus_l[i] = bus_r[i] = bus_e[i] = bus_v[i] = 0.0f;
    levels();
    if (sq.run) {
        sq.sec_n += n;
        if (sq.sec_n >= (uint32_t)RATE) {
            sq.sec_n -= (uint32_t)RATE;
            sq.secs = sq.secs + 1u;
        }
    }
    while (at < n) {
        uint32_t part = n - at;
        if (sq.run) {
            if (sq.togo < 1.0f) {
                const uint32_t odd = sq.step & 1u;
                const float sw = (float)dk[sq.mode == MO_LAYERS ? sq.dom : sq.live].t.swing * 0.01f;
                seq_step();
                sq.togo += RATE * 60.0f / 4.0f / sq.bpm * (odd ? 1.0f - sw : 1.0f + sw);
                levels();
            }
            if ((float)part > sq.togo)
                part = (uint32_t)sq.togo;
        }
        segment(at, part);
        sq.togo -= (float)part;
        at += part;
    }
    /* the ECHO and HALL knobs, and the keys that send the whole mix there */
    ec.len = RATE * 60.0f / 4.0f / (sq.bpm > 60.0f ? sq.bpm : 125.0f);
    ec.len *= 3.0f * ec.len > (float)(ECN - 4u) ? 2.0f : 3.0f;   /* three sixteenths; under 97 bpm two */
    ec.fb = pads >> PD_ECHO & 1u ? 0.82f : 0.48f + 0.36f * ke;
    ha.fb = pads >> PD_HALL & 1u ? 0.985f : 0.80f + 0.14f * kh;
    for (i = 0; i < n; i++) {
        float l, r, x, dry;
        sq.eo += ((pads >> PD_ECHO & 1u ? 1.0f : 0.0f) - sq.eo) * 0.004f;
        sq.ho += ((pads >> PD_HALL & 1u ? 1.0f : 0.0f) - sq.ho) * 0.004f;
        l = bus_l[i];
        r = bus_r[i];
        hpx.l += (l - hpx.l) * 0.05f;
        hpx.r += (r - hpx.r) * 0.05f;
        x = (l - hpx.l + r - hpx.r) * 0.5f;
        sq.es = pads >> PD_ECHO & 1u ? sq.es * 0.99990f : 1.0f;
        sq.hs = pads >> PD_HALL & 1u ? sq.hs * 0.99990f : 1.0f;
        bus_e[i] += x * (ke * 0.45f + sq.eo * sq.es * 0.8f);
        bus_v[i] += x * (kh * 0.60f + sq.ho * sq.hs * 0.8f);
        dry = 1.0f - fm_maxf(sq.eo, sq.ho);
        bus_l[i] = l * dry;
        bus_r[i] = r * dry;
    }
    fx_space(n);
    fx_tape(n);
    if (pads >> PD_SWEEP & 1u)
        sq.sweep = fm_minf(0.95f, sq.sweep + (float)n / (RATE * 7.0f));
    else
        sq.sweep = 0.0f;
    if (sq.run && mo.kind) {             /* a moment moves the filter: dark on the way into a break, thin on the way up */
        dark = mo.part == MP_LEAD ? 0.62f * mo_at() : 0.0f;
        thin = mo.part == MP_BUILD && !hush(mo.on) ? 0.42f * mo_at() * mo_at() : 0.0f;
    }
    if (sq.bp)
        thin = fm_maxf(thin, 0.45f * fm_minf(1.0f, (float)sq.bp_t / 96.0f));
    fx_master(n, fm_maxf(-1.0f, (float)S.filt * 0.02f - dark), fm_maxf(sq.sweep, thin),
              (float)S.flang * 0.02f, (float)S.drive * 0.02f, (float)S.crush * 0.02f);
    fx_out(lr, n, level);
}

static void music_init(uint32_t seed)
{
    uint32_t i, d, l;
    for (i = 0; i <= 1024u; i++)
        SINT[i] = fm_sinf(FM_TWO_PI * (float)i / 1024.0f);
    for (d = 0; d < 2u; d++) {
        dk[d].bar = -1;
        for (l = 0; l < NL; l++)
            S.lev[d][l] = S.tone[d][l] = S.send[d][l] = 10;
        for (l = 0; l < 3u; l++)
            S.eq[d][l] = 10;
    }
    sq.r.s = seed;
    sq.bpm = 126.0f;
    ec.len = ec.now = 15000.0f;
}
