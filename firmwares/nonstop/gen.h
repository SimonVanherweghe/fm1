/* SPDX-License-Identifier: MPL-2.0 */
/* The composer: a track is a seed, a style, a key and a version number for each of its eight layers; everything else
 * (patterns, sounds, the arrangement, the name) is made from those, so the same numbers always give the same track.
 *
 * What it knows about techno:
 *  - four on the floor; the off-beat belongs to the open hat, 2 and 4 to the clap
 *  - the bass leaves the first sixteenth of a beat to the kick: a rumble, an off-beat bass, or rolling sixteenths
 *  - one chord or none: minor sevenths and ninths moved about in parallel, the root as a pedal under them
 *  - loops of other lengths (7, 10, 12 steps) against the sixteen of the drums: the pattern repeats, the whole doesn't
 *  - something changes every 8 bars, with a small fill before it; a section is 16 to 64 bars
 *  - a break takes the kick and the bass away, a build (roll, noise, a beat of silence) brings them back
 *  - intro and outro are drums mostly, 32 bars each, so that two tracks can lie over one another
 * Minimal: a few dry, short sounds with swing; a bass of two or three notes; the percussion carries it and is never quite
 * the same; layers come and go one by one for minutes, without breakdowns or drops.
 * Drum and bass: about 174; no four on the floor but the two-step (kick on 1 and just after 3, a hard snare on 2 and 4),
 * its variants (the kick pushed, the snare displaced, half time, a chopped break) with ghost notes and running hats; the
 * bass, a clean sub or a reese (saws out of tune), goes at half the drums' speed; intro, break, build, a drop of 64 bars,
 * and all of that once more.
 * Hip hop: 84 to 95, the off sixteenths late (swing), kick patterns of two bars around a snare on 2 and 4 that drags a
 * little, ghost notes, dusty electric piano chords (sevenths and ninths) that move every bar, a round bass with the kick that
 * leaves the snare alone. Trap: 134 to 148, the snare on the third beat, a long 808 that is the bass and half the kick and
 * slides between notes, hats in eighths with rolls (triplets, 32nds), a bell or keys over it. Both: verses of 16 bars that
 * leave room, hooks of 8 where everything plays, a bridge; what changes is mostly something left out.
 * House and disco: four on the floor, and funky: that is in the sixteenths beside the beat. House: 121 to 127 with swing, a
 * bass riff of two bars that jumps octaves, piano chords off the beat, or saws behind a filter that opens for minutes. Disco:
 * 112 to 119, played rather than programmed: a bass in octaves, a guitar that chops sixteenths, half of them muted, congas,
 * strings. The chords are those of the key, so major sevenths too, not one shape moved about. */
#include "fastmath.h"

#define RATE 44100.0f

enum { L_KICK, L_BASS, L_HATS, L_CLAP, L_PERC, L_LEAD, L_STAB, L_PAD, NL };
static const char *const LNAME[NL] = {"KICK", "BASS", "HATS", "CLAP", "PERC", "LEAD", "STAB", "PAD"};
#define M(l) (1u << (l))
enum { G_LOW, G_MID, G_HIGH };           /* the DJ's three bands are groups of layers */
static const uint8_t LGROUP[NL] = {G_LOW, G_LOW, G_HIGH, G_HIGH, G_HIGH, G_MID, G_MID, G_MID};

/* ------------------------------------------------------------- chance --- */
static uint32_t mix32(uint32_t h)
{
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    return h ^ h >> 16;
}
static uint32_t hash3(uint32_t a, uint32_t b, uint32_t c)
{
    return mix32(mix32(mix32(a + 0x9E3779B9u) ^ (b + 0x7F4A7C15u)) + c * 0x9E3779B1u);
}
typedef struct { uint32_t s; } rng_t;
static uint32_t rnd(rng_t *r, uint32_t n)       /* 0 .. n - 1 */
{
    r->s = r->s * 1664525u + 1013904223u;
    return (mix32(r->s) >> 8) % n;
}
static int odds(rng_t *r, uint32_t pct) { return rnd(r, 100) < pct; }
static float span(rng_t *r, float lo, float hi) { return lo + (hi - lo) * (float)rnd(r, 1000) * 0.001f; }
static uint32_t weigh(rng_t *r, const uint8_t *w, uint32_t n)   /* an index, by its weight */
{
    uint32_t i, sum = 0, at;
    for (i = 0; i < n; i++)
        sum += w[i];
    at = rnd(r, sum);
    for (i = 0; i < n - 1u && at >= w[i]; i++)
        at -= w[i];
    return i;
}
static uint32_t euclid(uint32_t hits, uint32_t len, uint32_t turn)   /* hits spread evenly over len steps */
{
    uint32_t i, m = 0;
    for (i = 0; i < len; i++)
        if (i * hits % len < hits)
            m |= 1u << (i + turn) % len;
    return m;
}

/* ------------------------------------------------------------- styles --- */
enum { BA_RUMBLE, BA_OFF, BA_ROLL, BA_SEQ, BA_SUB, NBA, BA_REESE, BA_DEEP, BA_ROUND, BA_808, BA_FUNK };   /* (from REESE on: drum and bass, hip hop, trap, house and disco) */
enum { SC_MINOR, SC_PHRYG, SC_DORIAN, NSC };
typedef struct {
    const char *name;
    uint8_t elo, ehi, bpm;               /* the energies it fits (0..100), its tempo */
    uint8_t swing;                       /* at most, in % of a sixteenth */
    uint8_t bass[NBA], scale[NSC];       /* weights */
    uint8_t acid;                        /* % of the leads that are a squelching line; the others are bleeps */
    uint8_t ride, wet, drive;            /* %: a ride; echo and hall; how hard the kick is driven */
    uint8_t hero[3];                     /* weights: what carries the track, LEAD, STAB or PAD */
    uint8_t brk;                         /* 0 small breaks, 1 normal, 2 big ones */
} style_t;
enum { S_DUB, S_DETROIT, S_HYPNO, S_ACID, S_PEAK, S_HARD, S_MINIMAL, S_DNB, S_HIPHOP, S_TRAP, S_HOUSE, S_DISCO, NSTYLE };   /* (kept in the crate: new ones at the end) */
static const style_t STYLE[NSTYLE] = {
    {"DUB", 0, 40, 122, 14, {3, 3, 0, 1, 4}, {5, 0, 3}, 0, 10, 95, 5, {1, 8, 2}, 0},
    {"DETROIT", 15, 65, 126, 20, {1, 3, 2, 5, 0}, {4, 0, 5}, 25, 45, 60, 15, {3, 5, 4}, 1},
    {"HYPNOTIC", 15, 85, 130, 8, {6, 1, 3, 1, 1}, {4, 5, 0}, 25, 30, 75, 30, {8, 2, 1}, 0},
    {"ACID", 40, 90, 132, 10, {2, 4, 2, 0, 1}, {5, 4, 0}, 100, 35, 45, 35, {9, 1, 0}, 1},
    {"PEAK TIME", 50, 100, 135, 5, {4, 3, 5, 1, 0}, {4, 5, 0}, 40, 60, 50, 50, {4, 4, 3}, 2},
    {"HARD", 80, 100, 142, 0, {6, 2, 3, 0, 0}, {2, 6, 0}, 55, 60, 40, 95, {5, 4, 0}, 2},
    {"MINIMAL", 0, 60, 127, 24, {0, 2, 0, 6, 1}, {5, 1, 3}, 12, 8, 30, 8, {6, 3, 0}, 0},
    {"DRUM & BASS", 101, 100, 173, 6, {0, 0, 0, 0, 1}, {5, 2, 3}, 0, 45, 60, 20, {3, 3, 4}, 2},   /* only when it is chosen ... */
    {"HIP HOP", 101, 100, 84, 26, {0, 0, 0, 0, 1}, {4, 0, 5}, 0, 0, 25, 8, {2, 6, 2}, 0},          /* ... and these */
    {"TRAP", 101, 100, 134, 0, {0, 0, 0, 0, 1}, {5, 4, 0}, 0, 0, 55, 30, {6, 3, 2}, 0},
    {"HOUSE", 101, 100, 121, 22, {0, 0, 0, 0, 1}, {3, 0, 5}, 0, 35, 35, 12, {2, 7, 1}, 1},
    {"DISCO", 101, 100, 112, 8, {0, 0, 0, 0, 1}, {4, 0, 4}, 0, 20, 25, 5, {2, 5, 3}, 0},
};
/* the styles that do not go together with the others: a set is of one kind. 0: techno, all of it */
static uint32_t kind_of(uint32_t style) { return style >= S_DNB && style < NSTYLE ? style : 0u; }
static int funky(uint32_t style) { return style == S_HOUSE || style == S_DISCO; }
static int rap(uint32_t style) { return style == S_HIPHOP || style == S_TRAP; }
static const uint8_t STYLE_AT[NSTYLE] = {S_MINIMAL, S_DUB, S_DETROIT, S_HYPNO, S_ACID, S_PEAK, S_HARD, S_HOUSE, S_DISCO, S_DNB, S_HIPHOP, S_TRAP};   /* as ALGO shows them */
static const char *const TONIC[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};

/* -------------------------------------------------------------- a track --- */
typedef struct {                         /* what is kept of it: all the rest follows */
    uint32_t seed;
    uint8_t style, root, len, used;      /* root: 0 C .. 11 B; len: LEN_* */
    uint8_t ver[NL];                     /* each layer's version */
} track_id;
enum { LEN_SHORT, LEN_NORMAL, LEN_LONG, NLEN };

enum { SE_INTRO, SE_GROOVE, SE_BREAK, SE_BUILD, SE_MAIN, SE_OUTRO, NSE };
static const char *const SECTION[NSE] = {"INTRO", "GROOVE", "BREAK", "BUILD", "MAIN", "OUTRO"};
static const char *const RAPSEC[NSE] = {"INTRO", "VERSE", "BRIDGE", "BUILD", "HOOK", "OUTRO"};
#define PHMAX 44u
#define NOTE_NONE (-99)

typedef struct {
    track_id id;
    char name[24];
    uint8_t scale, hero, swing, bpm;
    /* the arrangement: phrases of 8 bars */
    uint8_t nph, outro, main1;           /* how many; where the outro and the first main part begin */
    uint8_t ph_mask[PHMAX], ph_sec[PHMAX];
    struct { uint16_t steps, odd, extra; float f0, sweep, pdec, dec, drive, click; } kick;
    struct { uint8_t type, len; int8_t note[16]; uint8_t vel[16]; uint16_t on[2], slide; uint8_t square; float cut, k, env, dec, sub, drive; } bass;
    struct { uint8_t closed[16]; uint16_t open, ride; struct { uint8_t bar, at, len, hits; } roll[3]; float cdec, odec, metal, bright; } hats;
    struct { uint16_t steps, ghost, turn, late; uint8_t rim; float crack; float dec, tone, wet; } clap;
    struct { uint32_t steps; uint8_t len, vel; float f, ratio, index, dec, drop, noise, pan; } perc[2];
    struct { uint8_t len, fm, square, wet, bars; int8_t note[16]; uint16_t accent, slide; float cut, k, env, dec, lfo; } lead;
    struct { uint32_t steps, mute; int8_t chord[4], move[4]; uint8_t qual[4], wet, keys, dust; float cut, k, env, dec, wide; } stab;
    struct { int8_t note[3]; uint8_t air; float cut, lfo; } pad;
} track_t;
/* kick.odd: its steps in every second bar. bass.on: which steps sound in the even and the odd bars; slide: glides there.
 * hats.roll: in bar (of 4), from step at, so many hits over len steps. clap.late: samples behind the beat. lead.bars: the bars
 * of four it plays in. stab.keys: KEYS_*; mute: steps where the strings are only touched;
 * qual: each chord's third and seventh, Q_*. stab.dust: the crackle of the record it is from */

enum { KEYS_SAW, KEYS_PIANO, KEYS_GUITAR };
enum { Q_MINOR, Q_MAJ7, Q_DOM };
static int32_t tone(int32_t n, uint32_t q)       /* a note over a minor seventh chord, as this chord has it */
{
    const int32_t k = (n + 24) % 12;
    return n + ((q && k == 3) || (q == Q_MAJ7 && k == 10));
}
static const char *sec_name(const track_t *t, uint32_t sec) { return (rap(t->id.style) ? RAPSEC : SECTION)[sec]; }

static float decay_of(float seconds) { return fm_expf(-1.0f / (seconds * RATE)); }
static float hz_of(float note) { return 440.0f * fm_exp2f((note - 69.0f) / 12.0f); }
static int32_t low_root(uint32_t root) { return 30 + (int32_t)((root + 6u) % 12u); }     /* F#1 .. F2 */
static int32_t mid_root(uint32_t root) { return 52 + (int32_t)((root + 8u) % 12u); }     /* E3 .. Eb4 */

static const int8_t SCALE[NSC][7] = {{0, 2, 3, 5, 7, 8, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}};

static void gen_kick(track_t *t, rng_t r)
{
    const style_t *s = &STYLE[t->id.style];
    int32_t n = low_root(t->id.root);
    if (n > 35)
        n -= 5;                          /* a high root: tuned to the fifth under it, the kick stays deep */
    t->kick.steps = 0x1111u;
    if (t->id.style <= S_HYPNO && odds(&r, 8))
        t->kick.steps = (uint16_t)(odds(&r, 50) ? 0x4911u : 0x1411u);   /* a broken beat, now and then */
    t->kick.extra = (uint16_t)(odds(&r, 30) ? 0x4000u : odds(&r, 30) ? 0x8000u : odds(&r, 20) ? 0x0080u : 0u);
    t->kick.f0 = hz_of((float)n);
    t->kick.sweep = span(&r, 130.0f, 260.0f) + 1.2f * (float)s->drive;
    t->kick.pdec = decay_of(span(&r, 0.014f, 0.028f));
    t->kick.dec = decay_of(span(&r, 0.13f, 0.22f) - 0.0004f * (float)s->drive);
    t->kick.drive = 1.4f + (float)s->drive * 0.045f * span(&r, 0.7f, 1.3f);
    t->kick.click = span(&r, 0.05f, 0.25f) + 0.002f * (float)s->drive;
    if (t->id.style == S_MINIMAL) {      /* short and dry */
        t->kick.pdec = decay_of(span(&r, 0.010f, 0.017f));
        t->kick.dec = decay_of(span(&r, 0.08f, 0.13f));
        t->kick.extra = 0;
    } else if (t->id.style == S_DNB) {   /* short, punchy, higher; its place is in breaks_of */
        t->kick.f0 = hz_of(span(&r, 31.0f, 34.0f));
        t->kick.sweep = span(&r, 190.0f, 300.0f);
        t->kick.pdec = decay_of(span(&r, 0.007f, 0.012f));
        t->kick.dec = decay_of(span(&r, 0.035f, 0.06f));
        t->kick.click = span(&r, 0.2f, 0.4f);
    } else if (t->id.style == S_HIPHOP) {   /* round, a thump more than a click; its steps are in beat_of */
        t->kick.f0 = hz_of(span(&r, 31.5f, 34.5f));
        t->kick.sweep = span(&r, 110.0f, 190.0f);
        t->kick.pdec = decay_of(span(&r, 0.009f, 0.015f));
        t->kick.dec = decay_of(span(&r, 0.05f, 0.09f));
        t->kick.click = span(&r, 0.08f, 0.22f);
        t->kick.drive = span(&r, 1.6f, 2.6f);
    } else if (t->id.style == S_TRAP) {  /* the knock: the 808 is what rings */
        t->kick.f0 = hz_of(span(&r, 32.0f, 35.0f));
        t->kick.sweep = span(&r, 220.0f, 340.0f);
        t->kick.pdec = decay_of(span(&r, 0.006f, 0.010f));
        t->kick.dec = decay_of(span(&r, 0.03f, 0.05f));
        t->kick.click = span(&r, 0.2f, 0.4f);
    } else if (t->id.style == S_HOUSE) {   /* short enough to leave the bass its room */
        t->kick.pdec = decay_of(span(&r, 0.011f, 0.018f));
        t->kick.dec = decay_of(span(&r, 0.07f, 0.11f));
    } else if (t->id.style == S_DISCO) {   /* a real drum, damped with a blanket */
        t->kick.f0 = hz_of(span(&r, 32.0f, 35.0f));
        t->kick.sweep = span(&r, 90.0f, 150.0f);
        t->kick.pdec = decay_of(span(&r, 0.008f, 0.013f));
        t->kick.dec = decay_of(span(&r, 0.05f, 0.08f));
        t->kick.click = span(&r, 0.10f, 0.25f);
        t->kick.extra = (uint16_t)(odds(&r, 30) ? 0x4000u : 0u);
    }
}

/* drum and bass: the kick's and the snare's steps, together; turn: the snare in every fourth bar */
static void breaks_of(track_t *t, rng_t r)
{
    static const struct { uint16_t kick, extra, snare, ghost, turn; } B[7] = {
        {0x0401u, 0x0000u, 0x1010u, 0x0200u, 0x1010u},   /* the two-step */
        {0x0401u, 0x8000u, 0x1010u, 0x8080u, 0x1010u},   /* ... with a push into the next bar */
        {0x0405u, 0x0000u, 0x1010u, 0x0280u, 0x1010u},   /* ... a double kick */
        {0x0081u, 0x0400u, 0x1010u, 0x0200u, 0x1010u},   /* the second kick just before the third beat */
        {0x0401u, 0x0100u, 0x1010u, 0x0200u, 0x4010u},   /* the snare displaced */
        {0x0C05u, 0x0000u, 0x1010u, 0x8280u, 0x4010u},   /* a break, chopped */
        {0x0441u, 0x2000u, 0x0100u, 0x9000u, 0x0100u},   /* half time */
    };
    static const uint8_t W[7] = {5, 4, 4, 3, 3, 5, 2};
    const uint32_t i = weigh(&r, W, 7);
    t->kick.steps = B[i].kick;
    t->kick.extra = B[i].extra;
    t->clap.steps = B[i].snare;
    t->clap.ghost = B[i].ghost;
    t->clap.turn = B[i].turn;
}

/* hip hop and trap: a beat of two bars, the kick, the snare around it, and the steps the bass takes from the kick */
static void beat_of(track_t *t, rng_t r)
{
    static const struct { uint16_t kick, odd, extra; } H[9] = {   /* 1, the and of 2, 3, the a of 3 ... and what the next bar leaves out */
        {0x0941u, 0x0841u, 0x0400u}, {0x0481u, 0x0405u, 0x0000u}, {0x0401u, 0x0481u, 0x8000u},
        {0x0409u, 0x0509u, 0x0000u}, {0x0181u, 0x0481u, 0x8000u}, {0x0501u, 0x0281u, 0x0000u},
        {0x0421u, 0x2401u, 0x0000u}, {0x0405u, 0x0C01u, 0x0080u}, {0x0141u, 0x0C41u, 0x0000u},
    }, T[8] = {                          /* the snare is on step 8 */
        {0x4001u, 0x0004u, 0x0400u}, {0x0041u, 0x0401u, 0x4000u}, {0x0401u, 0x0441u, 0x0000u},
        {0x0009u, 0x4401u, 0x0000u}, {0x4041u, 0x0009u, 0x1000u}, {0x0081u, 0x2001u, 0x0400u},
        {0x0449u, 0x0001u, 0x5000u}, {0x4401u, 0x0044u, 0x0000u},
    };
    static const uint16_t G[6] = {0x0000u, 0x0200u, 0x8000u, 0x0280u, 0x8200u, 0x0080u};
    if (t->id.style == S_HIPHOP) {
        const uint32_t i = rnd(&r, 9);
        t->kick.steps = H[i].kick;
        t->kick.odd = H[i].odd;
        t->kick.extra = H[i].extra;
        t->clap.steps = 0x1010u;
        t->clap.ghost = G[rnd(&r, 6)];
        t->clap.turn = (uint16_t)(odds(&r, 25) ? 0x5010u : 0x1010u);
    } else {
        const uint32_t i = rnd(&r, 8);
        t->kick.steps = T[i].kick;
        t->kick.odd = T[i].odd;
        t->kick.extra = T[i].extra;
        t->clap.steps = 0x0100u;
        t->clap.ghost = 0;
        t->clap.turn = (uint16_t)(odds(&r, 20) ? 0x4100u : 0x0100u);
    }
}

static void bass_of(track_t *t, rng_t r) /* ... the bass: with the kick, away from the snare */
{
    const int8_t *sc = SCALE[t->scale];
    const int trap = t->id.style == S_TRAP;
    uint32_t i, b;
    t->bass.type = trap ? BA_808 : BA_ROUND;
    t->bass.square = 0;
    for (b = 0; b < 2u; b++) {
        uint32_t m = (b ? t->kick.odd : t->kick.steps) & ~(uint32_t)t->clap.steps;
        if (!trap && odds(&r, 45))
            m &= ~(1u << (2u + rnd(&r, 9)));
        if (!trap && odds(&r, 60))
            m |= 1u << (odds(&r, 50) ? 14 : 6);
        if (trap && b && odds(&r, 50))
            m |= 1u << (odds(&r, 50) ? 12 : 14);
        t->bass.on[b] = (uint16_t)m;
    }
    t->bass.on[0] |= 1u;                 /* the root under the chord */
    if (!trap)
        t->bass.on[1] |= 1u;
    for (i = 0; i < 16u; i++) {
        int32_t n = 0;
        t->bass.note[i] = NOTE_NONE;
        if (!((t->bass.on[0] | t->bass.on[1]) >> i & 1u))
            continue;
        if (trap)
            n = i < 3u || odds(&r, 50) ? 0 : odds(&r, 35) ? 12 : odds(&r, 50) ? 7 : sc[1 + rnd(&r, 2)];
        else if (i >= 14u)               /* on the way to the next chord */
            n = odds(&r, 40) ? 7 : odds(&r, 50) ? -2 : -1;
        else if (i)
            n = odds(&r, 50) ? 0 : odds(&r, 35) ? 12 : odds(&r, 50) ? 7 : sc[odds(&r, 50) ? 2 : 6];
        t->bass.note[i] = (int8_t)n;
        t->bass.vel[i] = (uint8_t)(i ? 78u + rnd(&r, 18) : 100u);
        if (trap && i > 2u && n && odds(&r, 65))
            t->bass.slide |= (uint16_t)(1u << i);
    }
    if (trap) {
        t->bass.cut = span(&r, 110.0f, 260.0f);      /* a little saw, so that a small speaker has something of it */
        t->bass.k = 1.0f;
        t->bass.env = span(&r, 0.3f, 1.2f);
        t->bass.dec = decay_of(span(&r, 0.45f, 1.0f));
        t->bass.sub = span(&r, 1.2f, 1.7f);
        t->bass.drive = span(&r, 1.0f, 1.9f);
    } else {
        t->bass.cut = span(&r, 130.0f, 300.0f);
        t->bass.k = span(&r, 0.8f, 1.3f);
        t->bass.env = span(&r, 0.4f, 1.4f);
        t->bass.dec = decay_of(span(&r, 0.16f, 0.36f));
        t->bass.sub = span(&r, 0.7f, 1.0f);
        t->bass.drive = span(&r, 0.8f, 1.2f);
    }
}

static void funk_of(track_t *t, rng_t r) /* house and disco: the bass that makes it move */
{
    static const uint16_t H[6][2] = {{0x4449u, 0x2849u}, {0x4C4Cu, 0x864Cu}, {0x048Du, 0x488Du}, {0xC4C4u, 0x24C4u},
                                     {0x24C1u, 0x5241u}, {0x0C49u, 0x4C49u}};
    static const uint16_t D[6][2] = {{0x5555u, 0x5555u}, {0xDDDDu, 0x5DDDu}, {0x5D5Du, 0xD55Du}, {0x4D49u, 0x5549u},
                                     {0x5145u, 0xDC45u}, {0xC44Du, 0x5D4Du}};
    const int disco = t->id.style == S_DISCO;
    const uint32_t p = rnd(&r, 6);
    const int8_t third = (int8_t)(odds(&r, 60) ? 7 : 5);
    uint32_t i;
    t->bass.type = BA_FUNK;
    t->bass.on[0] = disco ? D[p][0] : H[p][0];
    t->bass.on[1] = disco ? D[p][1] : H[p][1];
    for (i = 0; i < 16u; i++) {
        int32_t n;
        t->bass.note[i] = NOTE_NONE;
        if (!((t->bass.on[0] | t->bass.on[1]) >> i & 1u))
            continue;
        if (disco)                       /* the root on the beat, its octave after it */
            n = i >= 13u ? odds(&r, 40) ? 12 : odds(&r, 50) ? 10 : -2 : i % 4u >= 2u ? 12 : i == 8u && odds(&r, 45) ? third : 0;
        else
            n = !i ? 0 : i >= 13u ? odds(&r, 50) ? 10 : -2 : i % 4u == 2u ? odds(&r, 55) ? 12 : 0
                  : odds(&r, 45) ? 0 : odds(&r, 50) ? 10 : odds(&r, 50) ? third : 12;
        t->bass.note[i] = (int8_t)n;
        t->bass.vel[i] = (uint8_t)(i % 4u == 0u ? 100u : i & 1u ? 60u + rnd(&r, 20) : 82u + rnd(&r, 16));
    }
    t->bass.square = (uint8_t)(!disco && odds(&r, 35));
    t->bass.cut = disco ? span(&r, 260.0f, 480.0f) : span(&r, 220.0f, 520.0f);
    t->bass.k = span(&r, 0.55f, 1.0f);
    t->bass.env = span(&r, 1.2f, 2.4f);  /* the finger on the string */
    t->bass.dec = decay_of(disco ? span(&r, 0.09f, 0.16f) : span(&r, 0.08f, 0.18f));
    t->bass.sub = span(&r, 0.6f, 0.9f);
    t->bass.drive = span(&r, 0.9f, 1.4f);
}

static void gen_bass(track_t *t, rng_t r)
{
    const style_t *s = &STYLE[t->id.style];
    const int8_t *sc = SCALE[t->scale];
    uint32_t i;
    t->bass.type = (uint8_t)weigh(&r, s->bass, NBA);
    t->bass.len = 16;
    t->bass.square = (uint8_t)odds(&r, 35);
    t->bass.k = span(&r, 0.5f, 1.3f);
    t->bass.sub = 0.5f;
    t->bass.drive = 1.0f + 0.015f * (float)s->drive;
    t->bass.env = span(&r, 1.0f, 3.0f);  /* octaves the filter opens with each note */
    for (i = 0; i < 16u; i++) {
        t->bass.note[i] = NOTE_NONE;
        t->bass.vel[i] = 90;
    }
    if (t->id.style == S_DNB) {          /* long notes, slower than the drums; a clean sub, or a reese over it */
        static const uint16_t P[7] = {0x0001u, 0x0401u, 0x0049u, 0x0409u, 0x4401u, 0x0441u, 0x0101u};
        const uint32_t m = P[rnd(&r, 7)];
        t->bass.type = (uint8_t)(odds(&r, t->hero == L_PAD ? 30 : 65) ? BA_REESE : BA_DEEP);
        for (i = 0; i < 16u; i++)
            if (m >> i & 1u) {
                t->bass.note[i] = (int8_t)(!i || odds(&r, 55) ? 0 : odds(&r, 25) ? 12 : odds(&r, 50) ? sc[6] - 12 : sc[1 + rnd(&r, 4)]);
                t->bass.vel[i] = (uint8_t)(i ? 85 : 100);
            }
        t->bass.square = 0;
        t->bass.k = span(&r, 0.5f, 1.0f);
        t->bass.env = span(&r, 0.0f, 0.8f);
        t->bass.cut = t->bass.type == BA_REESE ? span(&r, 260.0f, 620.0f) : 90.0f;
        t->bass.dec = decay_of(span(&r, 0.35f, 0.8f));
        t->bass.sub = t->bass.type == BA_REESE ? 0.8f : 1.1f;
        return;
    }
    if (t->id.style == S_MINIMAL && t->bass.type == BA_SEQ) {   /* two or three notes, and holes */
        static const uint16_t P[8] = {0x0408u, 0x4040u, 0x0448u, 0x2440u, 0x0808u, 0x4408u, 0x00C8u, 0x8440u};
        const uint32_t m = P[rnd(&r, 8)];
        const int8_t other = (int8_t)(odds(&r, 30) ? 12 : odds(&r, 50) ? sc[6] - 12 : sc[2 + rnd(&r, 3)]);
        uint32_t n = 0;
        for (i = 0; i < 16u; i++)
            if (m >> i & 1u) {
                t->bass.note[i] = (int8_t)(n++ % 2u ? other : 0);
                t->bass.vel[i] = (uint8_t)(80u + rnd(&r, 35));
            }
        t->bass.cut = span(&r, 180.0f, 420.0f);
        t->bass.dec = decay_of(span(&r, 0.06f, 0.14f));
        return;
    }
    switch (t->bass.type) {
    case BA_RUMBLE: {                    /* the kick's own thunder: low sixteenths between the kicks */
        static const uint8_t V[4][4] = {{0, 70, 100, 80}, {0, 50, 85, 110}, {0, 95, 75, 60}, {0, 0, 110, 75}};
        const uint8_t *v = V[rnd(&r, 4)];
        const int lift = odds(&r, 35);
        for (i = 0; i < 16u; i++)
            if (v[i & 3u]) {
                t->bass.note[i] = 0;
                t->bass.vel[i] = v[i & 3u];
            }
        if (lift)
            t->bass.note[14] = t->bass.note[15] = sc[1 + rnd(&r, 2)];
        t->bass.cut = span(&r, 75.0f, 130.0f);
        t->bass.env = 0.4f;
        t->bass.k = 0.9f;
        t->bass.dec = decay_of(0.16f);
        t->bass.sub = 0.9f;
        break;
    }
    case BA_OFF:
        for (i = 2; i < 16u; i += 4u)
            t->bass.note[i] = 0;
        if (odds(&r, 50))
            t->bass.note[14] = sc[odds(&r, 50) ? 6 : 2];
        if (odds(&r, 40))
            t->bass.note[15] = 0;
        if (odds(&r, 30))
            t->bass.note[7] = 12;
        t->bass.cut = span(&r, 160.0f, 420.0f);
        t->bass.dec = decay_of(span(&r, 0.10f, 0.20f));
        break;
    case BA_ROLL:
        for (i = 0; i < 16u; i++)
            if (i & 3u) {                /* never on the kick */
                t->bass.note[i] = 0;
                t->bass.vel[i] = (uint8_t)((i & 3u) == 2u ? 115u : 80u);
            }
        for (i = rnd(&r, 3); i; i--) {
            const uint32_t at = 4u * rnd(&r, 4) + 1u + rnd(&r, 3);
            t->bass.note[at] = (int8_t)(odds(&r, 40) ? 12 : sc[rnd(&r, 7)]);
        }
        if (odds(&r, 30))
            t->bass.note[9] = NOTE_NONE;
        t->bass.cut = span(&r, 130.0f, 320.0f);
        t->bass.dec = decay_of(span(&r, 0.06f, 0.11f));
        break;
    case BA_SEQ: {                       /* a figure of its own: threes against the four */
        static const uint8_t P[4] = {3, 5, 7, 6};
        const uint32_t m = euclid(P[rnd(&r, 4)], 16, 2u + rnd(&r, 3));
        for (i = 0; i < 16u; i++)
            if (m >> i & 1u) {
                t->bass.note[i] = (int8_t)(odds(&r, 55) ? 0 : odds(&r, 35) ? 12 : sc[rnd(&r, 7)]);
                t->bass.vel[i] = (uint8_t)(75u + rnd(&r, 45));
            }
        t->bass.cut = span(&r, 200.0f, 500.0f);
        t->bass.dec = decay_of(span(&r, 0.12f, 0.26f));
        break;
    }
    default:                             /* a long sub every bar or two notes a bar */
        t->bass.note[odds(&r, 50) ? 2 : 3] = 0;
        t->bass.note[10] = odds(&r, 50) ? 0 : sc[6] - 12;
        t->bass.cut = span(&r, 80.0f, 160.0f);
        t->bass.env = 0.3f;
        t->bass.dec = decay_of(0.35f);
        t->bass.sub = 0.9f;
        break;
    }
}

static void gen_hats(track_t *t, rng_t r)
{
    const style_t *s = &STYLE[t->id.style];
    static const uint8_t FEEL[5][4] = {{0, 0, 0, 0}, {70, 35, 90, 45}, {40, 60, 0, 75}, {85, 30, 50, 30}, {0, 55, 0, 70}};
    const uint8_t *f = FEEL[t->id.style == S_DUB ? 4u * rnd(&r, 2) : rnd(&r, 5)];
    uint32_t i;
    for (i = 0; i < 16u; i++) {
        uint32_t v = f[i & 3u];
        if (v && odds(&r, 15))
            v = v * 3u / 5u;
        t->hats.closed[i] = (uint8_t)v;
    }
    t->hats.open = (uint16_t)(odds(&r, 88) ? 0x4444u : 0x4040u);
    if (odds(&r, 20))
        t->hats.open |= (uint16_t)(1u << (odds(&r, 50) ? 15 : 7));
    t->hats.ride = 0;
    if (odds(&r, s->ride))
        t->hats.ride = (uint16_t)(odds(&r, 60) ? 0x5555u : odds(&r, 50) ? 0x1111u : 0xDDDDu);
    t->hats.cdec = decay_of(span(&r, 0.012f, 0.035f));
    t->hats.odec = decay_of(span(&r, 0.05f, 0.12f));
    t->hats.metal = span(&r, 0.15f, 0.7f);
    t->hats.bright = span(&r, 6000.0f, 9000.0f);
    if (t->id.style == S_MINIMAL) {      /* a shaker that hardly shows, and a tight off-beat */
        static const uint8_t SH[4][4] = {{0, 25, 0, 40}, {30, 15, 45, 20}, {0, 0, 0, 45}, {20, 40, 0, 25}};
        f = SH[rnd(&r, 4)];
        for (i = 0; i < 16u; i++)
            t->hats.closed[i] = f[i & 3u] ? (uint8_t)(f[i & 3u] + rnd(&r, 20)) : 0u;
        t->hats.odec = decay_of(span(&r, 0.02f, 0.05f));
    } else if (t->id.style == S_DNB) {   /* eighths that lean, and the shuffle between them */
        static const uint8_t SH[4][4] = {{85, 0, 60, 0}, {80, 30, 65, 40}, {90, 0, 70, 45}, {70, 45, 80, 30}};
        f = SH[rnd(&r, 4)];
        for (i = 0; i < 16u; i++)
            t->hats.closed[i] = (uint8_t)(f[i & 3u] && (i & 1u ? odds(&r, 70) : 1) ? f[i & 3u] + rnd(&r, 15) : 0u);
        t->hats.open = (uint16_t)(odds(&r, 45) ? 0x4040u : odds(&r, 50) ? 0x0040u : 0u);
        if (t->hats.ride)
            t->hats.ride = (uint16_t)(odds(&r, 60) ? 0x5555u : 0x1111u);
    } else if (t->id.style == S_HIPHOP) {   /* eighths, some with a swung sixteenth between them */
        static const uint8_t SH[4][4] = {{75, 0, 50, 0}, {60, 0, 75, 0}, {75, 25, 50, 30}, {70, 0, 55, 35}};
        f = SH[rnd(&r, 4)];
        for (i = 0; i < 16u; i++)
            t->hats.closed[i] = (uint8_t)(f[i & 3u] && (i & 1u ? odds(&r, 55) : 1) ? f[i & 3u] + rnd(&r, 18) : 0u);
        t->hats.open = (uint16_t)(odds(&r, 40) ? 0x4000u : odds(&r, 40) ? 0x0040u : odds(&r, 30) ? 0x0400u : 0u);
        t->hats.bright = span(&r, 4800.0f, 7000.0f);
        t->hats.odec = decay_of(span(&r, 0.06f, 0.13f));
    } else if (t->id.style == S_TRAP) {  /* eighths, or all sixteenths; and the rolls */
        static const uint8_t R[6][2] = {{2, 3}, {2, 4}, {4, 6}, {4, 8}, {2, 6}, {4, 3}};   /* 3 over an eighth: triplets; 4: 32nds */
        const int all = odds(&r, 25);
        for (i = 0; i < 16u; i++)
            t->hats.closed[i] = (uint8_t)(i & 1u ? all ? 35u + rnd(&r, 15) : 0u : 65u + rnd(&r, 20));
        t->hats.open = (uint16_t)(odds(&r, 35) ? 0x0400u : odds(&r, 35) ? 0x4000u : 0u);
        for (i = 0; i < 3u; i++) {
            const uint8_t *q = R[rnd(&r, 6)];
            t->hats.roll[i].bar = (uint8_t)(i == 1u ? 3u : rnd(&r, 4));
            t->hats.roll[i].at = (uint8_t)(i == 1u ? 16u - q[0] : 2u * rnd(&r, 7));
            t->hats.roll[i].len = q[0];
            t->hats.roll[i].hits = q[1];
        }
        t->hats.cdec = decay_of(span(&r, 0.010f, 0.020f));
        t->hats.bright = span(&r, 7500.0f, 10000.0f);
    } else if (funky(t->id.style)) {     /* two hands on the closed one, open between the beats; the snare takes a hand away */
        static const uint8_t SH[3][4] = {{70, 40, 60, 45}, {55, 30, 0, 50}, {75, 0, 55, 40}};
        f = SH[t->id.style == S_DISCO ? 2u * rnd(&r, 2) : rnd(&r, 3)];
        for (i = 0; i < 16u; i++)
            t->hats.closed[i] = (uint8_t)(!f[i & 3u] || i == 4u || i == 12u ? 0u : f[i & 3u] + rnd(&r, 18));
        t->hats.open = (uint16_t)(odds(&r, t->id.style == S_DISCO ? 65 : 85) ? 0x4444u : 0x4040u);
        t->hats.odec = decay_of(span(&r, 0.05f, 0.10f));
        t->hats.metal = span(&r, 0.2f, 0.5f);
        t->hats.bright = span(&r, 5200.0f, 7400.0f);
    }
}

static void gen_clap(track_t *t, rng_t r)
{
    const style_t *s = &STYLE[t->id.style];
    t->clap.rim = (uint8_t)odds(&r, t->id.style == S_DUB ? 60 : t->id.style == S_HYPNO ? 50 : 12);
    if (t->clap.rim) {
        static const uint16_t P[5] = {0x0848u, 0x2008u, 0x0420u, 0x1088u, 0x9010u};
        t->clap.steps = P[rnd(&r, 5)];
    } else {
        t->clap.steps = (uint16_t)(odds(&r, 85) ? 0x1010u : 0x1000u);
    }
    t->clap.ghost = (uint16_t)(odds(&r, 35) ? 1u << (odds(&r, 50) ? 7 : 15) : odds(&r, 25) ? 0x0200u : 0u);
    t->clap.dec = decay_of(span(&r, 0.05f, 0.14f));
    t->clap.tone = t->clap.rim ? span(&r, 380.0f, 900.0f) : span(&r, 1000.0f, 2100.0f);
    t->clap.wet = 0.1f + 0.004f * (float)s->wet * span(&r, 0.5f, 1.0f);
    t->clap.turn = t->clap.steps;
    t->clap.crack = 3200.0f;
    if (t->id.style == S_MINIMAL) {      /* dry; a ghost just before the bar */
        t->clap.dec = decay_of(span(&r, 0.025f, 0.06f));
        t->clap.wet = span(&r, 0.03f, 0.12f);
        t->clap.ghost = (uint16_t)(odds(&r, 65) ? 0x8000u : 0u);
    } else if (t->id.style == S_DNB) {   /* a snare: a body and a crack; its steps are in breaks_of */
        t->clap.rim = 2;
        t->clap.tone = span(&r, 175.0f, 235.0f);
        t->clap.dec = decay_of(span(&r, 0.05f, 0.09f));
        t->clap.wet = span(&r, 0.08f, 0.22f);
    } else if (t->id.style == S_HIPHOP) {   /* a fat snare from an old record, a few thousandths late */
        t->clap.rim = 2;
        t->clap.tone = span(&r, 160.0f, 215.0f);
        t->clap.crack = span(&r, 1700.0f, 2900.0f);
        t->clap.dec = decay_of(span(&r, 0.06f, 0.11f));
        t->clap.wet = span(&r, 0.05f, 0.16f);
        t->clap.late = (uint16_t)rnd(&r, 620);
    } else if (t->id.style == S_TRAP) {  /* a clap, or a snare that cracks */
        t->clap.rim = (uint8_t)(odds(&r, 65) ? 0 : 2);
        t->clap.tone = t->clap.rim ? span(&r, 200.0f, 270.0f) : span(&r, 1300.0f, 2100.0f);
        t->clap.crack = span(&r, 3200.0f, 4600.0f);
        t->clap.dec = decay_of(span(&r, 0.07f, 0.12f));
        t->clap.wet = span(&r, 0.10f, 0.25f);
    } else if (funky(t->id.style)) {
        const int disco = t->id.style == S_DISCO;
        t->clap.rim = (uint8_t)(disco || odds(&r, 20) ? 2 : 0);
        t->clap.steps = 0x1010u;
        t->clap.turn = (uint16_t)(odds(&r, 40) ? 0x9010u : 0x1010u);
        t->clap.ghost = (uint16_t)(!t->clap.rim ? 0u : odds(&r, 50) ? 0x0280u : odds(&r, 50) ? 0x8000u : 0x0200u);
        t->clap.tone = t->clap.rim ? span(&r, 185.0f, 235.0f) : span(&r, 1100.0f, 1900.0f);
        t->clap.crack = span(&r, 2300.0f, 3400.0f);
        t->clap.dec = decay_of(span(&r, 0.05f, 0.09f));
        t->clap.wet = span(&r, 0.08f, 0.20f);
        t->clap.late = (uint16_t)rnd(&r, disco ? 300 : 120);
    }
}

static void gen_perc(track_t *t, rng_t r)
{
    static const uint8_t LEN[6] = {16, 16, 12, 10, 7, 14};   /* the odd ones run through the bar */
    static const float RATIO[5] = {1.0f, 1.41f, 2.76f, 0.5f, 3.17f};
    uint32_t i;
    for (i = 0; i < 2u; i++) {
        const uint32_t len = LEN[rnd(&r, t->id.style == S_HARD ? 3 : 6)];
        const uint32_t hits = i ? 1u + rnd(&r, 3) : 2u + rnd(&r, 4);
        t->perc[i].len = (uint8_t)len;
        t->perc[i].steps = euclid(hits, len, 1u + rnd(&r, len - 1u));
        t->perc[i].f = i ? span(&r, 380.0f, 1500.0f) : hz_of((float)(mid_root(t->id.root) - (odds(&r, 60) ? 12 : 0) + (odds(&r, 50) ? 7 : 0)));
        t->perc[i].ratio = RATIO[rnd(&r, 5)];
        t->perc[i].index = odds(&r, 60) ? span(&r, 0.05f, 0.55f) : 0.0f;
        t->perc[i].dec = decay_of(span(&r, 0.02f, i ? 0.07f : 0.13f));
        t->perc[i].drop = odds(&r, 60) ? span(&r, 0.2f, 1.4f) : 0.0f;
        t->perc[i].noise = odds(&r, 35) ? span(&r, 0.1f, 0.5f) : 0.0f;
        t->perc[i].pan = (i ? 1.0f : -1.0f) * span(&r, 0.1f, 0.6f);
        t->perc[i].vel = (uint8_t)(60u + rnd(&r, 50));
        if (t->id.style == S_MINIMAL) {  /* it carries the track: small, dry, odd */
            t->perc[i].steps = euclid(i ? 2u + rnd(&r, 2) : 3u + rnd(&r, 3), len, 1u + rnd(&r, len - 1u));
            t->perc[i].dec = decay_of(span(&r, 0.010f, 0.045f));
            t->perc[i].f = i ? span(&r, 700.0f, 2600.0f) : span(&r, 180.0f, 520.0f);
            t->perc[i].vel = (uint8_t)(85u + rnd(&r, 35));
        } else if (rap(t->id.style)) {   /* a rim, a conga, a click: little, and in the bar */
            t->perc[i].len = 16;
            t->perc[i].steps = euclid(1u + rnd(&r, 3), 16, 1u + rnd(&r, 15)) & ~(uint32_t)(t->id.style == S_TRAP ? 0x0101u : 0x1011u);
            t->perc[i].vel = (uint8_t)(45u + rnd(&r, 40));
        } else if (funky(t->id.style)) { /* two congas in the holes, and a cowbell or a tambourine */
            static const uint16_t C[5] = {0xC8C8u, 0x4848u, 0xC44Cu, 0x8C88u, 0x6448u}, B[4] = {0x1111u, 0x4444u, 0x0410u, 0x2492u};
            t->perc[i].len = 16;
            t->perc[i].steps = i ? B[rnd(&r, 4)] : C[rnd(&r, 5)];
            t->perc[i].f = i ? span(&r, 520.0f, 640.0f) : span(&r, 190.0f, 330.0f);
            t->perc[i].ratio = i ? 1.41f : 1.0f;
            t->perc[i].index = i ? 0.35f : 0.05f;
            t->perc[i].drop = i ? 0.0f : 0.25f;
            t->perc[i].noise = i ? odds(&r, 50) ? 0.8f : 0.0f : 0.06f;
            t->perc[i].dec = decay_of(i ? span(&r, 0.02f, 0.05f) : span(&r, 0.04f, 0.09f));
            t->perc[i].vel = (uint8_t)(i ? 30u + rnd(&r, 22) : 70u + rnd(&r, 30));
        }
    }
}

static int8_t line_note(track_t *t, rng_t *r)   /* mostly the root and its octave, then the notes that lean on it */
{
    static const uint8_t W[7] = {5, 2, 3, 1, 3, 1, 3};
    if (odds(r, 40))
        return (int8_t)(odds(r, 40) ? 12 : 0);
    return (int8_t)(SCALE[t->scale][weigh(r, W, 7)] + (odds(r, 25) ? 12 : 0));
}

static void tune_of(track_t *t, rng_t r) /* hip hop and trap: a phrase of five notes to choose from, and room after it */
{
    static const uint8_t PENTA[5] = {0, 2, 3, 4, 6}, AT[8] = {0, 3, 4, 6, 8, 10, 11, 14};
    const int trap = t->id.style == S_TRAP;
    uint32_t i, at = rnd(&r, 3), n = trap ? 4u + rnd(&r, 4) : 3u + rnd(&r, 3);
    int32_t k = (int32_t)rnd(&r, 5);
    t->lead.fm = 1;
    t->lead.len = 16;
    t->lead.accent = t->lead.slide = 0;
    for (i = 0; i < 16u; i++)
        t->lead.note[i] = NOTE_NONE;
    for (i = 0; i < 8u && n; i++) {
        const uint32_t s = AT[(i + at) % 8u];
        if (8u - i > n && odds(&r, 45))
            continue;
        t->lead.note[s] = (int8_t)(SCALE[t->scale][PENTA[(k % 5 + 5) % 5]] + (k >= 5 ? 12 : 0));
        if (odds(&r, 40))
            t->lead.accent |= (uint16_t)(1u << s);
        k += (int32_t)rnd(&r, 4) - 2 + (k < 1) - (k > 6);   /* it walks: neighbours mostly */
        k = k < 0 ? 0 : k > 7 ? 7 : k;
        n--;
    }
    t->lead.bars = (uint8_t)(trap ? odds(&r, 60) ? 0xFu : 0x7u : odds(&r, 50) ? 0x5u : odds(&r, 50) ? 0x3u : 0x7u);
    t->lead.wet = trap ? 60 : 40;
    t->lead.cut = trap ? span(&r, 0.3f, 1.0f) : span(&r, 0.12f, 0.5f);
    t->lead.k = trap ? odds(&r, 60) ? 3.5f : 4.0f : (float)(1u + rnd(&r, 2));   /* a bell, or a flute that is no flute */
    t->lead.dec = decay_of(trap ? span(&r, 0.16f, 0.40f) : span(&r, 0.12f, 0.28f));
    t->lead.env = 1.0f;
}

static void riff_of(track_t *t, rng_t r) /* house and disco: a short riff in sixteenths, an answer to the bass; then it waits */
{
    static const uint8_t PENTA[5] = {0, 2, 3, 4, 6};
    static const uint16_t P[6] = {0x0C4Cu, 0x0498u, 0x6480u, 0x0D08u, 0x2448u, 0x004Du};
    const uint32_t m = P[rnd(&r, 6)];
    const int wah = odds(&r, t->id.style == S_DISCO ? 65 : 40);
    uint32_t i, k = 2u + rnd(&r, 4);
    t->lead.fm = (uint8_t)!wah;
    t->lead.len = 16;
    t->lead.slide = 0;
    t->lead.accent = (uint16_t)(m & 0x4949u);
    for (i = 0; i < 16u; i++) {
        t->lead.note[i] = NOTE_NONE;
        if (!(m >> i & 1u))
            continue;
        t->lead.note[i] = (int8_t)(SCALE[t->scale][PENTA[k % 5u]] + (k >= 5u ? 12 : 0));
        k += rnd(&r, 3);
        k = k > 1u ? k - 1u : 1u;
        k = k > 7u ? 7u : k;
    }
    t->lead.bars = (uint8_t)(odds(&r, 50) ? 0xAu : odds(&r, 50) ? 0x5u : 0xDu);
    t->lead.square = 1;
    if (wah) {                           /* a clavinet through a pedal */
        t->lead.wet = 15;
        t->lead.cut = span(&r, 480.0f, 820.0f);
        t->lead.k = span(&r, 0.30f, 0.50f);
        t->lead.env = span(&r, 1.2f, 2.0f);
        t->lead.dec = decay_of(span(&r, 0.05f, 0.09f));
    } else {                             /* an organ, or a vibraphone */
        t->lead.wet = 35;
        t->lead.cut = span(&r, 0.15f, 0.5f);
        t->lead.k = odds(&r, 60) ? 2.0f : 4.0f;
        t->lead.env = 1.0f;
        t->lead.dec = decay_of(span(&r, 0.08f, 0.20f));
    }
}

static void gen_lead(track_t *t, rng_t r)
{
    static const uint8_t LEN[8] = {16, 16, 16, 12, 12, 10, 7, 14};
    const style_t *s = &STYLE[t->id.style];
    uint32_t i, n = 0, dens;
    t->lead.fm = (uint8_t)!odds(&r, s->acid);
    t->lead.len = LEN[rnd(&r, t->lead.fm ? 8 : 5)];
    dens = t->lead.fm ? 25u + rnd(&r, 30) : 60u + rnd(&r, 30);
    t->lead.accent = t->lead.slide = 0;
    for (i = 0; i < 16u; i++) {
        t->lead.note[i] = NOTE_NONE;
        if (i < t->lead.len && odds(&r, dens)) {
            t->lead.note[i] = line_note(t, &r);
            n++;
        }
        if (odds(&r, 30))
            t->lead.accent |= (uint16_t)(1u << i);
        if (!t->lead.fm && odds(&r, 25))
            t->lead.slide |= (uint16_t)(1u << i);
    }
    if (n < 3u) {                        /* never nothing */
        t->lead.note[0] = 0;
        t->lead.note[3] = 12;
        t->lead.note[6] = line_note(t, &r);
    }
    if (t->id.style == S_MINIMAL || t->id.style == S_DNB) {   /* fewer: two to four notes; at 174 on the eighths */
        uint32_t left = 2u + rnd(&r, 3);
        for (i = 0; i < 16u; i++)
            if (t->lead.note[i] != NOTE_NONE && ((t->id.style == S_DNB && (i & 1u)) || !left))
                t->lead.note[i] = NOTE_NONE;
            else if (t->lead.note[i] != NOTE_NONE)
                left--;
        if (left > 3u || t->lead.note[0] == NOTE_NONE)
            t->lead.note[0] = 0;
    }
    t->lead.square = (uint8_t)odds(&r, 40);
    t->lead.wet = (uint8_t)(t->lead.fm ? s->wet : s->wet / 3u);
    if (t->lead.fm) {
        t->lead.cut = span(&r, 0.2f, 1.1f);          /* the index */
        t->lead.k = (float)(1u + rnd(&r, 4)) * (odds(&r, 25) ? 1.41f : 1.0f);
        t->lead.dec = decay_of(span(&r, 0.05f, 0.18f));
        t->lead.env = 1.0f;
    } else {
        t->lead.cut = span(&r, 220.0f, 520.0f);
        t->lead.k = span(&r, 0.13f, 0.35f);          /* (a small k is a high resonance) */
        t->lead.env = span(&r, 1.4f, 3.2f);
        t->lead.dec = decay_of(span(&r, 0.09f, 0.20f));
    }
    t->lead.lfo = 1.0f / (16.0f * (float)(16u << rnd(&r, 3)));   /* the filter's slow turn: 16, 32 or 64 bars */
    t->lead.bars = 0xF;
    if (rap(t->id.style))
        tune_of(t, r);
    if (funky(t->id.style))
        riff_of(t, r);
}

static void gen_stab(track_t *t, rng_t r)
{
    static const int8_t CH[6][4] = {{0, 3, 7, 10}, {0, 3, 10, 14}, {0, 7, 10, 15}, {0, 5, 7, 10}, {0, 3, 7, 14}, {0, 7, 12, 15}};
    static const int8_t MV[6][4] = {{0, 0, 0, 0}, {0, 0, 0, -2}, {0, 0, 3, 3}, {0, 3, 0, -2}, {0, 0, 5, 3}, {0, 0, -2, -4}};
    static const uint16_t P[10] = {0x0049u, 0x0808u, 0x0424u, 0x0480u, 0x0004u, 0x4444u, 0x2490u, 0x0408u, 0x0090u, 0x0248u};
    const style_t *s = &STYLE[t->id.style];
    const int8_t *c = CH[rnd(&r, t->id.style == S_DETROIT ? 5 : 6)], *m = MV[odds(&r, 55) ? 0 : 1u + rnd(&r, 5)];
    const uint32_t a = P[rnd(&r, 10)], b = odds(&r, 60) ? a : P[rnd(&r, 10)];
    uint32_t i;
    t->stab.steps = a | b << 16;
    for (i = 0; i < 4u; i++) {
        t->stab.chord[i] = c[i];
        t->stab.move[i] = m[i];
    }
    t->stab.wet = s->wet;
    t->stab.cut = span(&r, 300.0f, 800.0f);
    t->stab.k = span(&r, 0.4f, 1.1f);
    t->stab.env = span(&r, 0.8f, 2.4f);
    t->stab.dec = decay_of(t->id.style == S_DUB ? span(&r, 0.10f, 0.28f) : span(&r, 0.06f, 0.18f));
    t->stab.wide = span(&r, 0.001f, 0.006f);
    if (t->id.style == S_MINIMAL) {      /* one chord, once or twice in two bars, short */
        t->stab.steps = 1u << (3u + rnd(&r, 12)) | (odds(&r, 50) ? 1u << (17u + rnd(&r, 14)) : 0u);
        t->stab.dec = decay_of(span(&r, 0.03f, 0.08f));
        for (i = 0; i < 4u; i++)
            t->stab.move[i] = 0;
    } else if (t->id.style == S_DNB) {   /* chords that ring, over a bass that moves with them */
        static const int8_t PR[5][4] = {{0, 0, 0, 0}, {0, 0, -4, -2}, {0, -4, 3, -2}, {0, 0, 5, 3}, {0, -2, -4, -2}};
        static const uint32_t PS[5] = {0x00000001u, 0x04000001u, 0x00080041u, 0x04400001u, 0x10410410u};
        const int8_t *q = PR[t->scale == SC_PHRYG ? 0u : weigh(&r, (const uint8_t[]){3, 3, 3, 2, 2}, 5)];
        t->stab.steps = PS[rnd(&r, 5)];
        t->stab.dec = decay_of(span(&r, 0.15f, 0.40f));
        for (i = 0; i < 4u; i++)
            t->stab.move[i] = q[i];
    } else if (rap(t->id.style)) {       /* a loop of four chords; hip hop: a bar each, trap: two */
        static const int8_t HC[5][4] = {{0, 3, 7, 10}, {0, 3, 10, 14}, {0, 7, 10, 15}, {0, 3, 7, 14}, {0, 10, 15, 17}};
        static const int8_t TC[3][4] = {{0, 7, 12, 15}, {0, 3, 7, 12}, {0, 7, 12, 19}};
        static const int8_t HM[6][4] = {{0, 0, 5, 5}, {0, 5, 0, -2}, {0, 5, -2, 3}, {0, -2, 3, 5}, {0, 0, 5, 7}, {0, 1, 0, -2}};
        static const int8_t TM[4][4] = {{0, 0, -4, -2}, {0, 0, 0, 0}, {0, -4, 0, -2}, {0, 0, 1, 0}};
        static const uint32_t HS[6] = {1u | 1u << 16, 0x04010401u, 0x00410001u, 0x00490041u, 0x08010401u, 0x00810081u};
        static const uint32_t TS[4] = {0x00000001u, 1u | 1u << 16, 0x04410441u, 0x40010401u};
        const int trap = t->id.style == S_TRAP;
        const int8_t *q = trap ? TM[t->scale == SC_PHRYG ? 1u + 2u * rnd(&r, 2) : rnd(&r, 3)] : HM[rnd(&r, 6)];
        c = trap ? TC[rnd(&r, 3)] : HC[rnd(&r, 5)];
        t->stab.steps = trap ? TS[rnd(&r, 4)] : HS[rnd(&r, 6)];
        for (i = 0; i < 4u; i++) {
            t->stab.chord[i] = c[i];
            t->stab.move[i] = q[i];
        }
        t->stab.keys = (uint8_t)odds(&r, trap ? 60 : 75);
        t->stab.dec = decay_of(trap ? span(&r, 0.25f, 0.6f) : span(&r, 0.22f, 0.55f));
        t->stab.cut = t->stab.keys ? span(&r, 1200.0f, 2600.0f) : span(&r, 400.0f, 900.0f);
        t->stab.env = t->stab.keys ? 0.3f : span(&r, 0.3f, 1.0f);
        t->stab.k = 1.2f;
        t->stab.wide = span(&r, 0.0008f, 0.003f);
        if (!trap)
            t->stab.dust = (uint8_t)(20u + rnd(&r, 80));
    } else if (funky(t->id.style)) {
        static const int8_t FC[4][4] = {{0, 3, 7, 10}, {0, 7, 10, 15}, {0, 3, 10, 14}, {3, 7, 10, 14}};
        static const int8_t FM[7][4] = {{0, 0, -4, -2}, {0, 5, 0, 5}, {0, -2, -4, -2}, {5, -2, 3, 0}, {0, 0, 5, 5}, {0, -4, -2, 0}, {0, 0, 0, 0}};
        static const uint16_t HP[6] = {0x2449u, 0x0448u, 0x0489u, 0x4244u, 0x0C48u, 0x2492u};
        static const uint16_t GP[6] = {0x4849u, 0x2C49u, 0x4C4Cu, 0x0D8Du, 0x644Cu, 0xC489u};
        const int disco = t->id.style == S_DISCO;
        const int8_t *q = FM[rnd(&r, disco ? 6 : 7)];
        const uint32_t kind = rnd(&r, 100), hold = rnd(&r, 6);
        c = FC[rnd(&r, 4)];
        t->stab.keys = (uint8_t)(disco ? kind < 75u ? KEYS_GUITAR : KEYS_PIANO : kind < 45u ? KEYS_PIANO : kind < 80u ? KEYS_SAW : KEYS_GUITAR);
        t->stab.steps = t->stab.keys == KEYS_GUITAR ? GP[hold] | (uint32_t)GP[odds(&r, 55) ? hold : rnd(&r, 6)] << 16
                                                    : HP[hold] | (uint32_t)HP[odds(&r, 55) ? hold : rnd(&r, 6)] << 16;
        if (t->stab.keys == KEYS_GUITAR)
            for (i = 0; i < 32u; i++)
                if (!(t->stab.steps >> i & 1u) && odds(&r, 60))
                    t->stab.mute |= 1u << i;
        t->stab.steps |= t->stab.mute;
        for (i = 0; i < 4u; i++) {
            t->stab.chord[i] = c[i];
            t->stab.move[i] = q[i];
            t->stab.qual[i] = (uint8_t)(q[i] == -4 || q[i] == 3 ? Q_MAJ7 : q[i] == -2 || (q[i] == 5 && t->scale == SC_DORIAN) ? Q_DOM : Q_MINOR);
        }
        t->stab.k = 0.9f;
        t->stab.wide = span(&r, 0.001f, 0.004f);
        if (t->stab.keys == KEYS_GUITAR) {
            t->stab.wet = 15;
            t->stab.cut = span(&r, 1100.0f, 1900.0f);
            t->stab.env = span(&r, 0.4f, 1.1f);
            t->stab.dec = decay_of(span(&r, 0.045f, 0.085f));
        } else if (t->stab.keys == KEYS_PIANO) {
            t->stab.cut = span(&r, 1800.0f, 3400.0f);
            t->stab.env = 0.4f;
            t->stab.dec = decay_of(span(&r, 0.10f, 0.22f));
        } else {
            t->stab.cut = span(&r, 420.0f, 800.0f);
            t->stab.env = span(&r, 0.3f, 1.0f);
            t->stab.dec = decay_of(span(&r, 0.09f, 0.20f));
        }
    }
}

static void gen_pad(track_t *t, rng_t r)
{
    static const int8_t N[5][3] = {{0, 7, 15}, {0, 10, 15}, {0, 7, 14}, {0, 12, 19}, {0, 3, 10}};
    const int8_t *n = N[rnd(&r, t->scale == SC_PHRYG ? 2 : 5)];
    uint32_t i;
    for (i = 0; i < 3u; i++)
        t->pad.note[i] = n[i];
    t->pad.air = (uint8_t)(odds(&r, 40) ? 30u + rnd(&r, 60) : 0u);   /* wind in it */
    t->pad.cut = span(&r, 350.0f, 1100.0f);
    t->pad.lfo = 1.0f / (16.0f * (float)(8u << rnd(&r, 3)));
    if (funky(t->id.style)) {            /* strings */
        t->pad.cut = span(&r, 800.0f, 1700.0f);
        t->pad.air = 0;
    }
}

/* the arrangement, a phrase of 8 bars at a time; no two neighbours alike */
static void ph_add(track_t *t, uint32_t sec, uint32_t mask)
{
    if (t->nph < PHMAX) {
        t->ph_sec[t->nph] = (uint8_t)sec;
        t->ph_mask[t->nph++] = (uint8_t)mask;
    }
}
static void ph_run(track_t *t, rng_t *r, uint32_t sec, uint32_t n, uint32_t full, uint32_t keep)
{
    /* n phrases that go towards full; once there, one layer (not one of keep) rests for a phrase, and returns */
    uint32_t was = t->ph_mask[t->nph - 1u] & full, i, rest = 0;
    was |= keep;
    for (i = 0; i < n; i++) {
        const uint32_t todo = full & ~was;
        if (i && todo && !(rest && rnd(r, 3) == 0u)) {
            uint32_t l = rnd(r, NL);
            while (!(todo >> l & 1u))
                l = (l + 1u) % NL;
            was |= M(l);
            rest = 0;
        } else if (i) {
            uint32_t l = rnd(r, NL), c = 0;
            const uint32_t may = was & ~keep;
            was |= todo;
            if (may) {
                while ((!(may >> l & 1u) || l == rest - 1u) && c++ < 2u * NL)
                    l = (l + 1u) % NL;
                was &= ~M(l) | keep;
                rest = l + 1u;
            }
        }
        ph_add(t, sec, was);
    }
}
static void gen_form(track_t *t, rng_t r)
{
    static const uint8_t LEN[NLEN][5] = {{2, 1, 3, 0, 0}, {5, 2, 6, 3, 5}, {8, 2, 8, 4, 8}};   /* groove, break, main, break, main */
    static const uint8_t HERO[3] = {L_LEAD, L_STAB, L_PAD};
    const style_t *s = &STYLE[t->id.style];
    const uint8_t *n = LEN[t->id.len < NLEN ? t->id.len : LEN_NORMAL];
    const uint32_t drums = M(L_KICK) | M(L_HATS) | M(L_CLAP) | M(L_PERC), low = M(L_KICK) | M(L_BASS);
    uint32_t hero = M(HERO[weigh(&r, s->hero, 3)]), second, early, i;
    t->hero = 0;
    while (hero >> t->hero != 1u)
        t->hero++;
    second = t->hero == L_LEAD ? M(odds(&r, 50) ? L_STAB : L_PAD) : t->hero == L_STAB ? M(odds(&r, 60) ? L_LEAD : L_PAD)
                                                                                      : M(odds(&r, 50) ? L_LEAD : L_STAB);
    t->nph = 0;
    /* the intro: drums, one after the other; the bass from bar 17, where the mix swaps it in */
    early = t->id.style == S_DUB ? M(L_PAD) : M(odds(&r, 60) ? L_HATS : L_PERC);
    if (t->id.style == S_MINIMAL) {      /* no breakdown, no drop: a few layers, one in and one out, for minutes */
        const uint32_t core = low | M(L_PERC), all = drums | low | hero | (odds(&r, 60) ? second & ~M(L_PAD) : 0u);
        ph_add(t, SE_INTRO, M(L_KICK) | M(L_PERC));
        ph_add(t, SE_INTRO, M(L_KICK) | M(L_PERC) | M(L_HATS));
        ph_add(t, SE_INTRO, core | M(L_HATS));
        ph_run(t, &r, SE_GROOVE, n[0] + 2u, all, core);
        t->main1 = t->nph;
        ph_run(t, &r, SE_MAIN, n[2] + n[4], all, core);
        t->outro = t->nph;
        ph_add(t, SE_OUTRO, drums | low);
        ph_add(t, SE_OUTRO, core | M(L_HATS));
        ph_add(t, SE_OUTRO, core);
        ph_add(t, SE_OUTRO, M(L_KICK) | M(L_PERC));
        return;
    }
    if (t->id.style == S_DNB) {          /* a phrase takes 11 seconds: a drop is 64 bars, and there are two */
        const uint32_t calm = hero | M(L_PAD);
        ph_add(t, SE_INTRO, M(L_KICK) | M(L_HATS));
        ph_add(t, SE_INTRO, drums & ~M(L_PERC));
        ph_add(t, SE_INTRO, drums | M(L_BASS));
        ph_add(t, SE_INTRO, drums | low | (hero & M(L_PAD)));
        ph_add(t, SE_BREAK, calm);
        if (n[1] > 1u)
            ph_add(t, SE_BREAK, calm | M(L_HATS));
        ph_add(t, SE_BUILD, calm | second | M(L_HATS));
        t->main1 = t->nph;
        ph_run(t, &r, SE_MAIN, n[2] + 2u, drums | low | hero | second, low | M(L_CLAP) | M(L_HATS));
        if (n[4]) {
            for (i = 0; i < n[3]; i++)
                ph_add(t, SE_BREAK, i ? calm | (i > 1u ? second : 0u) | (i & 1u ? M(L_PERC) : 0u) : M(L_PAD));
            ph_add(t, SE_BUILD, calm | second | M(L_HATS));
            ph_run(t, &r, SE_MAIN, n[4] + 3u, 0xFFu, low | hero | M(L_CLAP) | M(L_HATS));
        }
        t->outro = t->nph;
        ph_add(t, SE_OUTRO, drums | low | hero);
        ph_add(t, SE_OUTRO, drums | low);
        ph_add(t, SE_OUTRO, drums | M(L_BASS));
        ph_add(t, SE_OUTRO, M(L_KICK) | M(L_HATS));
        return;
    }
    if (rap(t->id.style)) {              /* verses of 16 bars, hooks of 8, a bridge before the last one */
        const uint32_t verses = 2u + t->id.len + (t->id.style == S_TRAP), base = low | M(L_CLAP) | M(L_HATS), full = base | hero | M(L_PERC) | second;
        ph_add(t, SE_INTRO, M(L_KICK) | M(L_CLAP) | M(L_HATS));
        ph_add(t, SE_INTRO, base | hero);
        for (i = 0; i < verses; i++) {
            const uint32_t v = base | hero | (odds(&r, 40) ? M(L_PERC) : 0u);
            const uint32_t out = i ? odds(&r, 40) ? M(L_HATS) : odds(&r, 50) ? hero : M(L_KICK) : 0u;
            ph_add(t, SE_GROOVE, v & ~out);          /* what the verse before had is not all there */
            ph_add(t, SE_GROOVE, v ^ (odds(&r, 50) ? M(L_PERC) : 0u));
            if (i + 1u == verses)
                ph_add(t, SE_BREAK, hero | second | M(L_PAD) | (odds(&r, 50) ? M(L_HATS) : 0u));
            if (!i)
                t->main1 = t->nph;
            ph_add(t, SE_MAIN, full | (odds(&r, 50) ? M(L_PAD) : 0u));
            if (i + 1u == verses)
                ph_add(t, SE_MAIN, 0xFFu);
        }
        t->outro = t->nph;
        ph_add(t, SE_OUTRO, base | hero);
        ph_add(t, SE_OUTRO, M(L_KICK) | M(L_CLAP) | M(L_HATS) | M(L_PERC));
        return;
    }
    ph_add(t, SE_INTRO, M(L_KICK) | early);
    ph_add(t, SE_INTRO, M(L_KICK) | early | M(L_HATS) | (odds(&r, 50) ? M(L_PERC) : 0u));
    ph_add(t, SE_INTRO, low | early | M(L_HATS) | M(L_PERC));
    ph_add(t, SE_INTRO, drums | low);
    ph_run(t, &r, SE_GROOVE, n[0] + (uint32_t)odds(&r, 40), drums | low | hero | second, low | hero);
    /* a break: the ground goes; its last phrase builds */
    if (s->brk && n[1] > 1u)
        ph_add(t, SE_BREAK, hero | M(L_PAD) | (odds(&r, 40) ? M(L_PERC) : 0u));
    ph_add(t, s->brk ? SE_BUILD : SE_BREAK, hero | M(L_HATS) | (s->brk ? M(L_PAD) : M(L_PERC) | M(L_CLAP)));
    t->main1 = t->nph;
    ph_run(t, &r, SE_MAIN, n[2], 0xFFu & ~(odds(&r, 50) ? M(L_PAD) : second), low | hero | M(L_HATS));
    if (n[4]) {
        const uint32_t big = n[3] + s->brk - 1u;
        for (i = 0; i + 1u < big; i++)   /* the big one: pad, then the hero comes back */
            ph_add(t, SE_BREAK, M(L_PAD) | (i ? hero : 0u) | (i > 1u ? second | M(L_CLAP) : 0u) | (i & 1u ? M(L_PERC) : 0u));
        ph_add(t, SE_BUILD, hero | second | M(L_HATS) | M(L_PAD));
        ph_run(t, &r, SE_MAIN, n[4], 0xFFu, low | hero | M(L_HATS));
    }
    t->outro = t->nph;                   /* the outro: the tunes leave first */
    ph_add(t, SE_OUTRO, drums | low | hero);
    ph_add(t, SE_OUTRO, drums | low);
    ph_add(t, SE_OUTRO, low | M(L_HATS) | M(L_PERC));
    ph_add(t, SE_OUTRO, M(L_KICK) | M(L_PERC));
}

#define NAMES 1024u
static uint32_t name_of(uint32_t seed)   /* 0 .. NAMES - 1 */
{
    const uint32_t h = hash3(seed, 77, 1);
    return (h & 31u) | (h >> 8 & 31u) << 5;
}
static void gen_name(track_t *t)
{
    static const char *const A[32] = {"Concrete", "Night", "Static", "Copper", "Hollow", "Silent", "Neon", "Iron", "Deep",
        "Lunar", "Broken", "Velvet", "Black", "Magnetic", "Distant", "Cold", "Liquid", "Inner", "Parallel", "Second", "Red",
        "Analog", "Empty", "Solar", "Heavy", "Phantom", "Endless", "Low", "Glass", "Electric", "Grey", "Lost"};
    static const char *const B[32] = {"Signal", "Tunnel", "Motor", "Theory", "District", "Pulse", "Machine", "Corridor",
        "Orbit", "Factory", "Shift", "Current", "Ritual", "Warehouse", "Circuit", "Horizon", "Pressure", "Dust", "Platform",
        "Echo", "Engine", "Matter", "Transit", "Cathedral", "Voltage", "Floor", "Mirror", "Harbour", "Phase", "Relay",
        "Basement", "Drift"};
    static const char *const FA[32] = {"Golden", "Sugar", "Midnight", "Sweet", "Velvet", "Funky", "Honey", "Cosmic", "Sunday",
        "Mirror", "Loose", "Smooth", "Saturday", "Silver", "Groovy", "Summer", "Purple", "Satin", "Lucky", "Hot", "Paradise",
        "Crystal", "Rolling", "Sunset", "Lazy", "Electric", "Double", "Magic", "Happy", "Uptown", "Shiny", "Secret"};
    static const char *const FB[32] = {"Boogie", "Hustle", "Strut", "Groove", "Ball", "Platform", "Bounce", "Shuffle", "Fever",
        "Affair", "Lover", "Roller", "Dancer", "Avenue", "Parade", "Party", "Motion", "Cocktail", "Skate", "Rhythm", "Moon",
        "Jam", "Sofa", "Kitchen", "Glitter", "Holiday", "Feeling", "Step", "Juice", "Cadillac", "Weekend", "Slide"};
    const uint32_t h = name_of(t->id.seed);
    const int f = funky(t->id.style);
    const char *a = (f ? FA : A)[h & 31u], *b = (f ? FB : B)[h >> 5];
    uint32_t i = 0;
    while (*a && i < 22u)
        t->name[i++] = *a++;
    t->name[i++] = ' ';
    while (*b && i < 23u)
        t->name[i++] = *b++;
    t->name[i] = 0;
}

static rng_t rng_for(const track_t *t, uint32_t l)
{
    const rng_t r = {hash3(t->id.seed, l, l < NL ? t->id.ver[l] : 0u)};
    return r;
}
static void gen_track(track_t *t, const track_id *id)
{
    rng_t r;
    uint32_t i;
    t->id = *id;
    r = rng_for(t, 100);
    t->scale = (uint8_t)weigh(&r, STYLE[id->style].scale, NSC);
    t->swing = (uint8_t)(STYLE[id->style].swing ? rnd(&r, STYLE[id->style].swing + 1u) : 0u);
    t->bpm = (uint8_t)(STYLE[id->style].bpm + rnd(&r, 4) - 1u);
    if (rap(id->style)) {                /* their tempo is their own from track to track */
        t->bpm = (uint8_t)(STYLE[id->style].bpm + rnd(&r, id->style == S_TRAP ? 15 : 12));
        if (id->style == S_HIPHOP)
            t->swing = (uint8_t)(10u + rnd(&r, 17));     /* 55 to 63 % */
    }
    if (funky(id->style)) {
        t->bpm = (uint8_t)(STYLE[id->style].bpm + rnd(&r, id->style == S_HOUSE ? 7 : 8));
        if (id->style == S_HOUSE)
            t->swing = (uint8_t)(8u + rnd(&r, 15));      /* 54 to 61 % */
    }
    t->bass.on[0] = t->bass.on[1] = 0xFFFFu;
    t->bass.slide = 0;
    t->clap.late = 0;
    t->stab.keys = t->stab.dust = 0;
    t->stab.mute = 0;
    for (i = 0; i < 4u; i++)
        t->stab.qual[i] = Q_MINOR;
    for (i = 0; i < 3u; i++)
        t->hats.roll[i].hits = 0;
    gen_name(t);
    gen_form(t, rng_for(t, 101));
    gen_kick(t, rng_for(t, L_KICK));
    gen_bass(t, rng_for(t, L_BASS));
    gen_hats(t, rng_for(t, L_HATS));
    gen_clap(t, rng_for(t, L_CLAP));
    gen_perc(t, rng_for(t, L_PERC));
    gen_lead(t, rng_for(t, L_LEAD));
    gen_stab(t, rng_for(t, L_STAB));
    gen_pad(t, rng_for(t, L_PAD));
    if (id->style == S_DNB)
        breaks_of(t, rng_for(t, id->ver[L_KICK] >= id->ver[L_CLAP] ? L_KICK : L_CLAP));   /* (another version of either: another break) */
    t->kick.odd = t->kick.steps;
    if (rap(id->style)) {
        beat_of(t, rng_for(t, id->ver[L_KICK] >= id->ver[L_CLAP] ? L_KICK : L_CLAP));
        bass_of(t, rng_for(t, L_BASS));
    }
    if (funky(id->style))
        funk_of(t, rng_for(t, L_BASS));
}

/* a new track for an energy (0..100): its style (want: NSTYLE = any), and a key that goes with the last one's */
static void pick_track(track_id *id, uint32_t seed, uint32_t energy, uint32_t want, uint32_t not_style, uint32_t root,
                       uint32_t len)
{
    static const uint8_t STEP[6] = {0, 0, 7, 5, 7, 5};   /* the same key, or its neighbours on the circle of fifths */
    rng_t r = {hash3(seed, 9, 9)};
    uint8_t w[NSTYLE];
    uint32_t i;
    for (i = 0; i < NSTYLE; i++)
        w[i] = (uint8_t)(energy < STYLE[i].elo || energy > STYLE[i].ehi ? 0u : i == not_style ? 1u : 4u);
    id->seed = seed;
    id->style = (uint8_t)(want < NSTYLE ? want : weigh(&r, w, NSTYLE));
    id->root = (uint8_t)((root + STEP[rnd(&r, 6)]) % 12u);
    id->len = (uint8_t)len;
    id->used = 1;
    for (i = 0; i < NL; i++)
        id->ver[i] = 0;
}
