/* SPDX-License-Identifier: MPL-2.0 */
/* KLINKTALS: learn to play by ear on the M-VAVE FM-1. The FM-1 plays a key, then a tone, a motif, a bass line or a chord;
 * you play it back on the keys. Lesson series from one tone to pop hooks, bass lines, blues and jazz (lessons.h).
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c and announce.c are
 * in scope. */
#include "fastmath.h"
#include "lessons.h"
#include "lessons_nl.h"

/* ================================================================ helpers === */
static uint32_t rng_s = 0x9E3779B9u;
static uint32_t rnd(uint32_t n)
{
    rng_s ^= rng_s << 13;
    rng_s ^= rng_s >> 17;
    rng_s ^= rng_s << 5;
    return n ? rng_s % n : 0u;
}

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

/* ================================================================== names === */
static const char *const NOTE_SH[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const NOTE_FL[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
static const char *const NOTE_POP[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static const char *const DEG_NAME[12] = {"1", "b2", "2", "b3", "3", "4", "b5", "5", "b6", "6", "b7", "7"};
static const char *const SOLFA[12] = {"do", "do#", "re", "mib", "mi", "fa", "fa#", "sol", "lab", "la", "sib", "si"};
static const char *const INTERVAL_NL[13] = {"prime", "kleine secunde", "grote secunde", "kleine terts", "grote terts",
                                            "kwart", "tritonus", "kwint", "kleine sext", "grote sext",
                                            "kleine septiem", "grote septiem", "octaaf"};
static const char *const INTERVAL[13] = {"unison", "minor second", "major second", "minor third", "major third",
                                         "fourth", "tritone", "fifth", "minor sixth", "major sixth",
                                         "minor seventh", "major seventh", "octave"};
static const char *const QUAL_SUFFIX[NQUAL] = {"", "m", "dim", "7", "maj7", "m7", "aug", "sus4", "sus2", "m7b5",
                                               "dim7", "6", "m6"};
static const uint8_t QUAL_N[NQUAL] = {3, 3, 3, 4, 4, 4, 3, 3, 3, 4, 4, 4, 4};
static const int8_t QUAL_IV[NQUAL][4] = {{0, 4, 7}, {0, 3, 7}, {0, 3, 6}, {0, 4, 7, 10}, {0, 4, 7, 11},
                                          {0, 3, 7, 10}, {0, 4, 8}, {0, 5, 7}, {0, 2, 7}, {0, 3, 6, 10},
                                          {0, 3, 6, 9}, {0, 4, 7, 9}, {0, 3, 7, 9}};
static const char *const ROMAN[12] = {"I", "bII", "ii", "bIII", "iii", "IV", "bV", "V", "bVI", "vi", "bVII", "vii"};

static int key_flats(int32_t tonic) /* the keys written with flats: F Bb Eb Ab Db (and Gb) */
{
    int32_t p = pc(tonic);
    return p == 5 || p == 10 || p == 3 || p == 8 || p == 1 || p == 6;
}
static const char *pc_name(int32_t p, int flats) { return (flats ? NOTE_FL : NOTE_SH)[pc(p)]; }

/* a degree's note: flat names for the flat degrees (b3, b7: Eb, Bb in C) and in the flat keys */
static const char *deg_note(int32_t tonic, int32_t deg)
{
    return pc_name(tonic + deg, key_flats(tonic) || DEG_NAME[pc(deg)][0] == 'b');
}

static void note_name(int32_t note, int flats, char *b)
{
    char o[12];
    b[0] = 0;
    text_cat(b, pc_name(note, flats));
    int_text(note / 12 - 1, o);
    text_cat(b, o);
}

/* the chord a set of pitch classes makes: its root and quality (the lowest note's reading first), -1 none */
static int chord_find(uint32_t mask, int32_t lowest, int32_t *root)
{
    int32_t r, q, i;
    for (i = 0; i < 12; i++) {
        r = pc(lowest + i);
        for (q = 0; q < NQUAL; q++) {
            uint32_t m = 0;
            int k;
            for (k = 0; k < QUAL_N[q]; k++)
                m |= 1u << pc(r + QUAL_IV[q][k]);
            if (m == mask) {
                *root = r;
                return (int)q;
            }
        }
    }
    return -1;
}

/* ================================================================== synth === */
/* An electric piano: two-operator FM (ratio 1:1, a bright attack that mellows), eight voices plus a low "bass" layer
 * for chords. The main loop and the sequencer send note commands; the render plays them. */
#define NV 12
#define SRC_USER 0u
#define SRC_SEQ 1u
#define SRC_MIDI 2u
typedef struct {
    float ph, inc, env, menv, vel, edec;
    int16_t note;
    uint8_t src, held, on;
    uint32_t age;
} voice_t;
static voice_t vo[NV];
static uint32_t vo_age;
static float SINT[1025];
static float gain_now;

static inline float tsin(float p)            /* p in [0, 1) */
{
    float x = p * 1024.0f;
    int i = (int)x;
    float f = x - (float)i;
    return SINT[i] + (SINT[i + 1] - SINT[i]) * f;
}

static void voice_on(int32_t note, uint32_t vel, uint32_t src)
{
    uint32_t i, best = 0, oldest = 0xFFFFFFFFu;
    if (note < 12 || note > 115)
        return;
    for (i = 0; i < NV; i++) {               /* the same note again: that voice; else a free one; else the oldest */
        if (vo[i].on && vo[i].note == note && vo[i].src == src) {
            best = i;
            oldest = 0;
            break;
        }
        if (!vo[i].on) {
            best = i;
            oldest = 0;
        } else if (oldest && vo[i].age < oldest) {
            oldest = vo[i].age;
            best = i;
        }
    }
    {
        voice_t *v = &vo[best];
        float f = 440.0f * fm_exp2f((float)(note - 69) / 12.0f);
        v->note = (int16_t)note;
        v->inc = f / 44100.0f;
        v->vel = 0.25f + 0.75f * (float)vel / 127.0f;
        v->env = v->env * 0.3f;              /* (a retrigger does not click to zero) */
        v->menv = 1.0f;
        v->src = (uint8_t)src;
        v->held = 1;
        v->on = 1;
        v->age = ++vo_age;
        /* higher notes die away faster, as on a real electric piano */
        v->edec = 1.0f - (0.000006f + f * 0.000000015f);
    }
}

static void voice_off(int32_t note, uint32_t src)
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (vo[i].on && vo[i].note == note && vo[i].src == src)
            vo[i].held = 0;
}

static void voices_off(uint32_t src)
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (vo[i].on && vo[i].src == src)
            vo[i].held = 0;
}

/* main loop -> render: note commands (a single producer, a single consumer) */
#define QN 64u
static volatile uint32_t gh_qbuf[QN];
static volatile uint32_t gh_qw, gh_qr;
#define CMD(src, on, note, vel) ((uint32_t)(src) << 24 | (uint32_t)(on) << 16 | (uint32_t)(vel) << 8 | (uint32_t)(note))
#define CMD_ALLOFF 0xFF000000u
static void q_push(uint32_t c)
{
    uint32_t w = gh_qw;
    if (w - gh_qr >= QN)
        return;
    gh_qbuf[w % QN] = c;
    gh_qw = w + 1u;
}

/* render -> main loop: notes that came in over MIDI (a keyboard on USB or the TRS jack answers too) */
static volatile uint32_t gh_mibuf[32];
static volatile uint32_t gh_miw, gh_mir;

/* ============================================================== sequencer === */
/* events at sample times, played from the render (block-exact: 5.8 ms) */
typedef struct {
    uint32_t t;
    uint8_t note, vel, on, tag;              /* tag: 0 accompaniment, i+1 the melody's note i */
} sev_t;
#define SEQ_MAX 160u
static sev_t seq[SEQ_MAX];
static uint32_t seq_n;
static volatile uint32_t seq_pos, seq_clock;
static volatile uint8_t seq_run;
static volatile int32_t seq_tag;             /* the melody note sounding now, 0 none */

static void seq_clear(void)
{
    seq_run = 0;
    seq_n = 0;
    seq_tag = 0;
    q_push(CMD_ALLOFF);
}
static void seq_note(uint32_t t_ms, uint32_t dur_ms, int32_t note, uint32_t vel, uint32_t tag)
{
    uint32_t t = t_ms * 441u / 10u, d = dur_ms * 441u / 10u;
    if (seq_n + 2u > SEQ_MAX || note < 12 || note > 115)
        return;
    seq[seq_n++] = (sev_t){t, (uint8_t)note, (uint8_t)vel, 1, (uint8_t)tag};
    seq[seq_n++] = (sev_t){t + d, (uint8_t)note, 0, 0, (uint8_t)tag};
}
static void seq_start(void)
{
    uint32_t i, j;
    for (i = 1; i < seq_n; i++) {            /* in time order (note-offs before note-ons at the same time) */
        sev_t e = seq[i];
        for (j = i; j > 0 && (seq[j - 1].t > e.t || (seq[j - 1].t == e.t && seq[j - 1].on && !e.on)); j--)
            seq[j] = seq[j - 1];
        seq[j] = e;
    }
    seq_pos = 0;
    seq_clock = 0;
    seq_tag = 0;
    seq_run = seq_n ? 1u : 0u;
}

static void seq_block(uint32_t n)
{
    while (seq_pos < seq_n && seq[seq_pos].t < seq_clock + n) {
        const sev_t *e = &seq[seq_pos++];
        if (e->on) {
            voice_on(e->note, e->vel, SRC_SEQ);
            if (e->tag)
                seq_tag = e->tag;
        } else {
            voice_off(e->note, SRC_SEQ);
            if (e->tag && seq_tag == e->tag)
                seq_tag = 0;
        }
    }
    seq_clock += n;
    if (seq_pos >= seq_n)
        seq_run = 0;
}

static void midi_in(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
        int on = (st & 0xF0u) == 0x90u && d2, off = (st & 0xF0u) == 0x80u || ((st & 0xF0u) == 0x90u && !d2);
        if (!on && !off)
            continue;
        if (on)
            voice_on((int32_t)d1, d2, SRC_MIDI);
        else
            voice_off((int32_t)d1, SRC_MIDI);
        if (gh_miw - gh_mir < 32u) {
            gh_mibuf[gh_miw % 32u] = (uint32_t)on << 16 | d2 << 8 | d1;
            gh_miw = gh_miw + 1u;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, k;
    float gain = (float)master_q12 / 4096.0f * 7000000.0f;
    while (gh_qr != gh_qw) {
        uint32_t c = gh_qbuf[gh_qr % QN];
        gh_qr = gh_qr + 1u;
        if (c == CMD_ALLOFF)
            voices_off(SRC_SEQ);
        else if ((c >> 16) & 1u)
            voice_on((int32_t)(c & 0xFFu), (c >> 8) & 0x7Fu, c >> 24);
        else
            voice_off((int32_t)(c & 0xFFu), c >> 24);
    }
    midi_in();
    if (seq_run)
        seq_block(n);
    for (i = 0; i < n; i++) {
        lr[2 * i] = 0;
    }
    for (k = 0; k < NV; k++) {
        voice_t *v = &vo[k];
        float ph, env, menv, inc, dec, mdec, amp;
        if (!v->on)
            continue;
        ph = v->ph;
        env = v->env;
        menv = v->menv;
        inc = v->inc;
        dec = v->held ? v->edec : 0.99965f;  /* held: the piano's long decay; released: ~65 ms */
        mdec = 0.99984f;                     /* the brightness fades in ~140 ms */
        amp = v->vel * 0.28f;
        for (i = 0; i < n; i++) {
            float m, p2, s;
            float target = v->held ? 1.0f : 0.0f;
            if (env < 0.995f * target && menv > 0.97f)
                env += 0.02f;                /* ~1 ms attack */
            env *= dec;
            menv *= mdec;
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            m = tsin(ph) * (0.15f + 1.1f * menv * v->vel);
            p2 = ph + m * 0.5f + 4.0f;
            p2 -= (float)(int)p2;
            s = tsin(p2) * env * amp;
            lr[2 * i] += (int32_t)(s * 65536.0f);
        }
        v->ph = ph;
        v->env = env;
        v->menv = menv;
        if (!v->held && env < 0.0005f)
            v->on = 0;
        else if (env < 0.00005f)
            v->on = 0;
    }
    for (i = 0; i < n; i++) {
        float s = (float)lr[2 * i] / 65536.0f;
        gain_now += (gain - gain_now) * 0.004f;
        {                                    /* a soft limit above 0.8: a big chord does not crack */
            float a = s < 0.0f ? -s : s;
            if (a > 0.8f) {
                a = 0.8f + (a - 0.8f) / (1.0f + (a - 0.8f) * 4.0f);
                s = s < 0.0f ? -a : a;
            }
        }
        s *= gain_now;
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = (int32_t)s;
    }
}

void app_panic(void)
{
    uint32_t i;
    seq_run = 0;
    for (i = 0; i < NV; i++)
        vo[i].on = 0;
}

/* ================================================================== saved === */
#define SAVE_MAGIC 0x47484F32u               /* "GHO2" */
#define MAXL 64
typedef struct {
    uint32_t magic;
    uint8_t stars[MAXL];                     /* per lesson: 0 not passed, 1..3 */
    uint8_t keymode;                         /* 0 always C, 1 a new key each round, 2 a new key each question */
    uint8_t strict;                          /* 1: the octave counts too */
    uint8_t cadence;                         /* 0 the key's chord before each question, 1 the whole cadence */
    uint8_t tempo;                           /* 0 slow, 1 normal, 2 fast */
    uint8_t last;                            /* the lesson last opened */
    uint8_t lang;                            /* 0 English, 1 Dutch (0 in what older versions saved) */
    uint8_t rsv[2];
} save_t;
static save_t sv;

/* the texts, in the language of the options */
#define TR(en, nl) (sv.lang ? (nl) : (en))
static const char *lesson_name(uint32_t i) { return TR(LESSONS[i].name, LESSONS_NL[i].head); }
static const char *lesson_goal(uint32_t i) { return TR(LESSONS[i].goal, LESSONS_NL[i].body); }
static const char *unit_title(uint32_t u) { return TR(UNITS[u].title, UNITS_NL[u]); }
static const char *page_title(uint32_t u, uint32_t p) { return TR(UNITS[u].pages[p].title, PAGES_NL[u][p].head); }
static const char *page_text(uint32_t u, uint32_t p) { return TR(UNITS[u].pages[p].text, PAGES_NL[u][p].body); }

static void save_defaults(void)
{
    uint32_t i;
    sv.magic = SAVE_MAGIC;
    for (i = 0; i < MAXL; i++)
        sv.stars[i] = 0;
    sv.keymode = 0;
    sv.strict = 0;
    sv.cadence = 0;
    sv.tempo = 1;
    sv.last = 0;
    sv.lang = 0;
}
static void save_load(void)
{
    if (plat_store_load(OBJ_SAVE, &sv, sizeof sv) != (int)sizeof sv || sv.magic != SAVE_MAGIC || sv.keymode > 2u
        || sv.strict > 1u || sv.cadence > 1u || sv.tempo > 2u || sv.last >= NLESSONS)
        save_defaults();
    if (sv.lang > 1u)
        sv.lang = 0;
}
static int save_store(void) { return plat_store_save(OBJ_SAVE, &sv, sizeof sv); }

void app_init(void)
{
    uint32_t i;
    for (i = 0; i <= 1024u; i++)
        SINT[i] = fm_sinf((float)i / 1024.0f * 6.2831853f);
    save_load();
}

/* ================================================================= lesson === */
enum { ST_MENU, ST_THEORY, ST_SETTINGS, ST_INTRO, ST_PLAY, ST_ANSWER, ST_REVEAL, ST_RIGHT, ST_RESULT, ST_FREE };
#define NQ 10u                               /* questions a round */
#define EXP_MAX 12

static struct {
    uint8_t state;
    uint8_t lesson;                          /* LESSONS[] */
    uint8_t unit, page, set_row;
    int32_t tonic;                           /* MIDI note of do */
    int32_t exp[EXP_MAX];                    /* the notes to play back */
    int8_t deg[EXP_MAX];                     /* their degrees */
    uint8_t dur[EXP_MAX];                    /* phrase: eighths */
    int8_t chq[EXP_MAX];                     /* roots: each chord's quality */
    uint32_t exp_n, pos;
    int32_t ch_root;                         /* L_CHORD: the chord asked (MIDI root), its quality */
    int ch_q;
    uint32_t ch_mask, ch_got;                /* pitch classes asked, and played since the keys were last all up */
    int32_t ch_low;
    uint32_t qn, score, failed;              /* question number (0-based), first-try right, this one failed */
    uint32_t streak;
    uint32_t t_state;                        /* when the state began */
    uint8_t ctx_done;                        /* the full cadence played in this key */
    uint32_t last_pick;
    int32_t played[EXP_MAX];                 /* what was played for each box (the wrong note shown) */
    uint32_t wrong_at;
    /* free play */
    int32_t free_oct;
    int32_t last_note;
} L;

static const lesson_t *cur(void) { return &LESSONS[L.lesson]; }
static uint32_t eighth_ms(void) { static const uint16_t E[3] = {400, 300, 230}; return E[sv.tempo]; }
static uint32_t note_ms(void) { static const uint16_t E[3] = {900, 650, 480}; return E[sv.tempo]; }

/* the chord's notes for an accompaniment: the bass an octave and more below, the rest close above */
static uint32_t chord_voicing(int32_t root, int q, int32_t *out)
{
    uint32_t n = 0, k;
    int32_t r = root;
    while (r > 60)
        r -= 12;
    while (r < 49)
        r += 12;
    out[n++] = r - 12;                       /* the bass */
    for (k = 0; k < QUAL_N[q]; k++) {
        int32_t x = r + QUAL_IV[q][k];
        while (x < 57)
            x += 12;
        while (x > 70)
            x -= 12;
        out[n++] = x;
    }
    return n;
}

static void seq_chord(uint32_t t, uint32_t dur, int32_t root, int q, uint32_t vel)
{
    int32_t nt[6];
    uint32_t i, n = chord_voicing(root, q, nt);
    for (i = 0; i < n; i++)
        seq_note(t, dur, nt[i], i ? vel : vel + 10u, 0);
}

/* the key's context: the whole cadence, or its chord alone; returns when it ends */
static uint32_t seq_context(uint32_t t, int full)
{
    uint32_t b = eighth_ms() * 2u;           /* a beat */
    int32_t d = L.tonic;
    switch (cur()->ctx) {
    case CX_MIN:                             /* i iv V i */
        if (full) {
            seq_chord(t, b - 40u, d, Q_MIN, 70);
            seq_chord(t + b, b - 40u, d + 5, Q_MIN, 66);
            seq_chord(t + 2u * b, b - 40u, d + 7, Q_7, 70);
            seq_chord(t + 3u * b, b * 2u, d, Q_MIN, 72);
            return t + 5u * b;
        }
        seq_chord(t, b * 2u - 60u, d, Q_MIN, 70);
        return t + 2u * b;
    case CX_BLUES:                           /* I7 IV7 I7 V7, a shuffle's feel in the timing */
        if (full) {
            seq_chord(t, b - 40u, d, Q_7, 70);
            seq_chord(t + b, b - 40u, d + 5, Q_7, 66);
            seq_chord(t + 2u * b, b - 40u, d, Q_7, 66);
            seq_chord(t + 3u * b, b - 40u, d + 7, Q_7, 70);
            seq_chord(t + 4u * b, b * 2u, d, Q_7, 72);
            return t + 6u * b;
        }
        seq_chord(t, b - 60u, d, Q_7, 70);
        seq_chord(t + b + b / 3u, b - 60u, d, Q_7, 60);
        return t + 2u * b + b / 2u;
    case CX_JAZZ:                            /* ii7 V7 Imaj7 */
        if (full) {
            seq_chord(t, b * 2u - 40u, d + 2, Q_M7, 66);
            seq_chord(t + 2u * b, b * 2u - 40u, d + 7, Q_7, 68);
            seq_chord(t + 4u * b, b * 3u, d, Q_MAJ7, 70);
            return t + 7u * b;
        }
        seq_chord(t, b * 2u - 60u, d, Q_MAJ7, 68);
        return t + 2u * b + b / 2u;
    default:                                 /* I IV V7 I */
        if (full) {
            seq_chord(t, b - 40u, d, Q_MAJ, 70);
            seq_chord(t + b, b - 40u, d + 5, Q_MAJ, 66);
            seq_chord(t + 2u * b, b - 40u, d + 7, Q_7, 70);
            seq_chord(t + 3u * b, b * 2u, d, Q_MAJ, 72);
            return t + 5u * b;
        }
        seq_chord(t, b * 2u - 60u, d, Q_MAJ, 70);
        return t + 2u * b;
    }
}

/* a key: C, or one of the pop and jazz keys whose do lies between Bb3 and G4, so every degree from -5 to +12 is on
 * the FM-1's 27 keys (F3 .. G5) */
static void pick_key(void)
{
    static const int8_t KEYS[] = {60, 65, 67, 62, 58, 63, 64, 61, 66};
    int32_t t = L.tonic;
    if (sv.keymode == 0 && !(cur()->flags & F_KEYS)) {
        L.tonic = cur()->ctx == CX_MIN ? 57 : 60;   /* (A minor: the white keys, as the theory page says) */
    } else {
        do
            L.tonic = KEYS[rnd(sizeof KEYS)];
        while (L.tonic == t && rnd(4));
    }
    if (L.tonic != t)
        L.ctx_done = 0;
}

static void say_state(const char *a, const char *b);

/* the question: what to play back, and the sequence that asks it */
static void make_question(void)
{
    const lesson_t *l = cur();
    uint32_t i, pick, tries;
    L.exp_n = 0;
    L.pos = 0;
    L.failed = 0;
    L.ch_got = 0;
    if (l->flags & F_KEYS || sv.keymode == 2u || L.qn == 0)
        pick_key();
    for (i = 0; i < EXP_MAX; i++)
        L.played[i] = -1;
    switch (l->type) {
    case L_NOTE: {
        int32_t prev = 99;
        for (tries = 0; tries < 20u; tries++) {
            L.exp_n = 0;
            prev = 99;
            for (i = 0; i < l->len; i++) {
                int32_t d;
                uint32_t g = 0;
                do {
                    d = l->pool[rnd(l->npool)];
                    g++;
                } while (g < 30u && ((l->flags & F_STEP && prev != 99 && (d - prev > 4 || prev - d > 4 || d == prev))
                                     || (l->len > 1u && d == prev)));
                L.deg[L.exp_n] = (int8_t)d;
                L.exp[L.exp_n++] = L.tonic + d;
                prev = d;
            }
            pick = (uint32_t)(L.deg[0] + 20) * 64u + (L.exp_n > 1 ? (uint32_t)(L.deg[1] + 20) : 0u);
            if (pick != L.last_pick || l->npool < 2u)
                break;
        }
        L.last_pick = pick;
        break;
    }
    case L_PHRASE: {
        const int8_t *p;
        do
            pick = rnd(l->nset);
        while (pick == L.last_pick && l->nset > 1u);
        L.last_pick = pick;
        p = l->set[pick];
        for (i = 0; p[2 * i] != END && i < EXP_MAX; i++) {
            L.deg[i] = p[2 * i];
            L.dur[i] = (uint8_t)p[2 * i + 1];
            L.exp[i] = L.tonic + p[2 * i];
        }
        L.exp_n = i;
        break;
    }
    case L_ROOTS:
        if (l->flags & F_FIXED) {
            const int8_t *p;
            do
                pick = rnd(l->nset);
            while (pick == L.last_pick && l->nset > 1u);
            L.last_pick = pick;
            p = l->set[pick];
            for (i = 0; p[2 * i] != END && i < EXP_MAX; i++) {
                L.deg[i] = p[2 * i];
                L.chq[i] = p[2 * i + 1];
            }
            L.exp_n = i;
        } else {
            for (tries = 0; tries < 20u; tries++) {   /* starts on I, no chord twice in a row, not all the same */
                uint32_t prev = 0, distinct = 0;
                L.deg[0] = l->pool[0];
                L.chq[0] = l->pool[1];
                for (i = 1; i < l->len; i++) {
                    uint32_t c;
                    do
                        c = rnd(l->npool);
                    while (c == prev && l->npool > 2u);
                    if (c)
                        distinct = 1;
                    prev = c;
                    L.deg[i] = l->pool[2u * c];
                    L.chq[i] = l->pool[2u * c + 1u];
                }
                L.exp_n = l->len;
                pick = 0;
                for (i = 0; i < L.exp_n; i++)
                    pick = pick * 13u + (uint32_t)L.deg[i];
                if (distinct && pick != L.last_pick)
                    break;
            }
            L.last_pick = pick;
        }
        for (i = 0; i < L.exp_n; i++)
            L.exp[i] = L.tonic + L.deg[i];
        break;
    case L_CHORD: {
        uint32_t k;
        do
            pick = rnd(l->npool) + (l->flags & F_ANYROOT ? rnd(12u) * 16u : 0u);
        while (pick == L.last_pick);
        L.last_pick = pick;
        if (l->flags & F_ANYROOT) {
            L.ch_root = 55 + (int32_t)(pick / 16u);
            L.ch_q = l->pool[2u * (pick % 16u) + 1u];
        } else {
            L.ch_root = L.tonic + l->pool[2u * pick];
            L.ch_q = l->pool[2u * pick + 1u];
        }
        L.ch_mask = 0;
        for (k = 0; k < QUAL_N[L.ch_q]; k++)
            L.ch_mask |= 1u << pc(L.ch_root + QUAL_IV[L.ch_q][k]);
        L.exp_n = QUAL_N[L.ch_q];
        for (k = 0; k < L.exp_n; k++) {
            L.exp[k] = L.ch_root + QUAL_IV[L.ch_q][k];
            L.deg[k] = (int8_t)(L.exp[k] - L.tonic);
        }
        break;
    }
    }
}

/* the sequence that asks the question (context, then the question); reveal: the answer alone, a little slower */
static void play_question(int reveal)
{
    const lesson_t *l = cur();
    uint32_t t = 0, i, e = eighth_ms(), nm = note_ms();
    int full = !L.ctx_done || sv.cadence;
    seq_clear();
    if (!reveal) {
        t = seq_context(0, full) + 250u;
        L.ctx_done = 1;
    }
    switch (l->type) {
    case L_NOTE:
        for (i = 0; i < L.exp_n; i++) {
            seq_note(t, nm - 80u, L.exp[i], 96, i + 1u);
            t += nm;
        }
        break;
    case L_PHRASE: {
        uint32_t t0 = t, acc_t = t;
        for (i = 0; i < L.exp_n; i++) {
            uint32_t d = L.dur[i] * e;
            seq_note(t, d > 120u ? d - 50u : d - 20u, L.exp[i], 98, i + 1u);
            t += d;
        }
        if (l->acc) {                        /* the chords under it: one per 4 eighths */
            const int8_t *a = l->acc;
            for (i = 0; a[2 * i] != END && acc_t < t; i++) {
                seq_chord(acc_t, e * 4u - 40u, L.tonic + a[2 * i], a[2 * i + 1], 52);
                acc_t += e * 4u;
            }
        }
        (void)t0;
        break;
    }
    case L_ROOTS:
        for (i = 0; i < L.exp_n; i++) {
            int32_t nt[6];
            uint32_t k, n = chord_voicing(L.exp[i], L.chq[i], nt);
            for (k = 0; k < n; k++)          /* the bass louder: it is what is asked */
                seq_note(t, e * 4u - 60u, nt[k], k ? 58u : 112u, k ? 0u : i + 1u);
            t += e * 4u;
        }
        break;
    case L_CHORD: {
        int32_t nt[6];
        uint32_t k, n = chord_voicing(L.ch_root, L.ch_q, nt);
        for (k = 1; k < n; k++)              /* (without the low bass: the chord as it is played) */
            seq_note(t, 1500u, nt[k], 84, 1);
        t += 1700u;
        for (k = 1; k < n; k++)              /* and broken, low to high */
            seq_note(t + (k - 1u) * 260u, 900u, nt[k], 80, k);
        break;
    }
    }
    seq_start();
}

/* a tone found: it walks home along the scale (functional ear training: the tone's pull toward do) */
static void play_resolution(int32_t deg)
{
    static const int8_t MAJ[] = {-5, -3, -1, 0, 2, 4, 5, 7, 9, 11, 12};
    int32_t steps[10], n = 0, i, d = deg, home;
    uint32_t t = 0, s = eighth_ms() + 40u;
    int minor = cur()->ctx == CX_MIN || cur()->ctx == CX_BLUES;
    if (minor || pc(deg) == 0)
        return;                              /* (do itself, or a minor or blues tone: no walk) */
    home = (deg >= 7 || (deg < 0 && deg > -6)) ? (deg < 0 ? 0 : 12) : 0;
    if (deg < 0)
        home = 0;
    steps[n++] = d;
    for (i = 0; i < 10 && d != home && n < 10; i++) {
        int k, nd = d;
        if (home > d) {
            for (k = 0; k < (int)sizeof MAJ; k++)
                if (MAJ[k] > d) {
                    nd = MAJ[k];
                    break;
                }
        } else {
            for (k = (int)sizeof MAJ - 1; k >= 0; k--)
                if (MAJ[k] < d) {
                    nd = MAJ[k];
                    break;
                }
        }
        d = nd;
        steps[n++] = d;
    }
    seq_clear();
    for (i = 0; i < n; i++) {
        seq_note(t, i == n - 1 ? 700u : s - 30u, L.tonic + steps[i], 80, 0);
        t += s;
    }
    seq_start();
}

/* ================================================================ the UI === */
static struct {
    char msg[2][32];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint32_t held_notes[4];                  /* the notes held, as a 128-bit set (keys and MIDI) */
    uint8_t redraw;
    uint32_t lit_keys;                       /* lit for the reveal or a theory page */
} ui;

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[72];
    for (i = 0; i < 31u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 31u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1500u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}
static void say_state(const char *a, const char *b)
{
    if (ann_on()) {
        char t[72] = "";
        text_cat(t, a);
        text_cat(t, ". ");
        text_cat(t, b);
        ann_say(t, 0, ANN_NOW);
    }
}

static void go(uint32_t st)
{
    L.state = (uint8_t)st;
    L.t_state = plat_ms();
    ui.redraw = 1;
}

static void lesson_open(uint32_t i)
{
    L.lesson = (uint8_t)i;
    sv.last = (uint8_t)i;
    L.qn = 0;
    L.score = 0;
    L.streak = 0;
    L.ctx_done = 0;
    L.tonic = 60;
    L.last_pick = 0xFFFFFFFFu;
    seq_clear();
    if (cur()->type == L_FREE) {
        L.free_oct = 0;
        L.last_note = -1;
        go(ST_FREE);
        say_state(TR("FREE PLAY", "VRIJ SPELEN"), TR("play", "speel"));
    } else {
        go(ST_INTRO);
        say_state(lesson_name(L.lesson), TR("PLAY to start", "PLAY om te starten"));
    }
}

static void question_start(void)
{
    make_question();
    play_question(0);
    go(ST_PLAY);
}

static void answer_done(int right)
{
    if (right) {
        if (!L.failed) {
            L.score++;
            L.streak++;
        }
        go(ST_RIGHT);
        if (cur()->type == L_NOTE && L.exp_n == 1u)
            play_resolution(L.deg[0]);
        say_state(TR("RIGHT", "JUIST"), "");
    }
}

static int note_matches(int32_t played, int32_t want)
{
    if (cur()->type == L_ROOTS || cur()->type == L_CHORD || !sv.strict)
        return pc(played) == pc(want);
    return played == want;
}

/* a note played (keys or MIDI) while a question waits for its answer */
static void answer_note(int32_t note, int on)
{
    const lesson_t *l = cur();
    uint32_t i, any = 0;
    if (L.state != ST_ANSWER)
        return;
    if (l->type == L_CHORD) {
        if (on) {
            if (!L.ch_got)
                L.ch_low = note;
            if (note < L.ch_low)
                L.ch_low = note;
            L.ch_got |= 1u << pc(note);
            ui.redraw = 1;
            return;
        }
        for (i = 0; i < 4u; i++)
            any |= ui.held_notes[i];
        if (any || !L.ch_got)
            return;
        if (L.ch_got == L.ch_mask) {         /* every tone of the chord, and no other */
            answer_done(1);
        } else {
            L.failed = 1;
            L.wrong_at = L.ch_got;
            L.ch_got = 0;
            play_question(1);
            go(ST_REVEAL);
            say_state(TR("NOT RIGHT", "NIET JUIST"), TR("listen", "luister"));
        }
        return;
    }
    if (!on)
        return;
    if (note_matches(note, L.exp[L.pos])) {
        L.played[L.pos] = note;
        L.pos++;
        ui.redraw = 1;
        if (L.pos >= L.exp_n)
            answer_done(1);
    } else {
        L.played[L.pos] = note;
        L.failed = 1;
        L.wrong_at = L.pos;
        play_question(1);
        go(ST_REVEAL);
        say_state(TR("NOT RIGHT", "NIET JUIST"), TR("listen", "luister"));
    }
}

static void held_set(int32_t note, int on)
{
    if (note < 0 || note > 127)
        return;
    if (on)
        ui.held_notes[note >> 5] |= 1u << (note & 31);
    else
        ui.held_notes[note >> 5] &= ~(1u << (note & 31));
    ui.redraw = 1;
}

static void note_event(int32_t note, uint32_t vel, int on, int from_keys)
{
    if (from_keys)
        q_push(CMD(SRC_USER, on, note, vel));
    held_set(note, on);
    if (on)
        L.last_note = note;
    if (from_keys)
        plat_midi_send(on ? (0x09u | 0x90u << 8 | (uint32_t)note << 16 | vel << 24)
                          : (0x08u | 0x80u << 8 | (uint32_t)note << 16), TO_USB);
    answer_note(note, on);
}

/* the theory pages of the unit the menu is in */
static void theory_play(void)
{
    const page_t *p = &UNITS[L.unit].pages[L.page];
    uint32_t i, t = 0;
    seq_clear();
    if (!p->demo)
        return;
    for (i = 0; p->demo[i] != END; i++) {
        seq_note(p->chord ? 0u : t, p->chord ? 1800u : 420u, 60 + p->demo[i], 90, 0);
        t += 450u;
    }
    seq_start();
}
static uint32_t theory_keys(void)
{
    const page_t *p = &UNITS[L.unit].pages[L.page];
    uint32_t i, m = 0;
    if (p->demo)
        for (i = 0; p->demo[i] != END; i++) {
            int32_t k = 60 + p->demo[i] - 53;
            if (k >= 0 && k < NKEYS)
                m |= 1u << k;
        }
    return m;
}

static uint32_t unit_of(uint32_t lesson)
{
    uint32_t u;
    for (u = 0; u + 1u < NUNITS; u++)
        if (lesson < (uint32_t)UNITS[u].first + UNITS[u].n)
            return u;
    return NUNITS - 1u;
}

/* ------------------------------------------------------------------ input --- */
static int pressed(uint32_t btn, uint32_t b) { return (btn >> b & 1u) && !(ui.btn >> b & 1u); }

/* the options' rows */
enum { SET_KEY, SET_OCTAVE, SET_CONTEXT, SET_TEMPO, SET_LANG, SET_ERASE, NSET };

static void settings_turn(int32_t e)
{
    if (L.set_row == SET_KEY)
        sv.keymode = (uint8_t)((sv.keymode + 3 + (e > 0 ? 1 : -1)) % 3);
    else if (L.set_row == SET_OCTAVE)
        sv.strict ^= 1u;
    else if (L.set_row == SET_CONTEXT)
        sv.cadence ^= 1u;
    else if (L.set_row == SET_TEMPO)
        sv.tempo = (uint8_t)clamp(sv.tempo + (e > 0 ? 1 : -1), 0, 2);
    else if (L.set_row == SET_LANG)
        sv.lang ^= 1u;
    ui.redraw = 1;
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, now = plat_ms();
    int32_t e_sel = plat_enc(EN_SELECT), e_alg = plat_enc(EN_ALGO), e_pre = plat_enc(EN_PRESET);
    int32_t e_k1 = plat_enc(EN_K1);
    int32_t base = 53 + (L.state == ST_FREE ? 12 * L.free_oct : 0);
    (void)plat_enc(EN_K2);
    (void)plat_enc(EN_K3);
    (void)plat_enc(EN_K4);
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit))
            note_event(base + (int32_t)k, touch_vel(k), 1, 1);
        else if (!(keys & bit) && (ui.keys & bit))
            note_event(base + (int32_t)k, 0, 0, 1);
    }
    while (gh_mir != gh_miw) {                   /* a MIDI keyboard answers too */
        uint32_t m = gh_mibuf[gh_mir % 32u];
        gh_mir = gh_mir + 1u;
        note_event((int32_t)(m & 0x7Fu), (m >> 8) & 0x7Fu, (int)((m >> 16) & 1u), 0);
    }
    ui.keys = keys;

    switch (L.state) {
    case ST_MENU: {
        int32_t d = e_sel + e_alg + e_pre;
        if (d) {
            L.lesson = (uint8_t)clamp((int32_t)L.lesson + d, 0, NLESSONS - 1);
            L.unit = (uint8_t)unit_of(L.lesson);
            ui.redraw = 1;
            if (ann_on())
                ann_say(lesson_name(L.lesson), 0, ANN_NOW);
        }
        if (pressed(btn, B_PLAY) || pressed(btn, B_SEL))
            lesson_open(L.lesson);
        else if (pressed(btn, B_FX) || pressed(btn, B_EDIT)) {
            L.unit = (uint8_t)unit_of(L.lesson);
            L.page = 0;
            go(ST_THEORY);
        } else if (pressed(btn, B_GLO)) {
            L.set_row = 0;
            go(ST_SETTINGS);
        } else if (pressed(btn, B_OCTUP) || pressed(btn, B_OCTDN)) {   /* a whole unit at a time */
            int32_t u = (int32_t)unit_of(L.lesson) + (pressed(btn, B_OCTUP) ? 1 : -1);
            u = clamp(u, 0, NUNITS - 1);
            L.lesson = UNITS[u].first;
            L.unit = (uint8_t)u;
            ui.redraw = 1;
        }
        break;
    }
    case ST_THEORY: {
        int32_t d = e_sel + e_alg + e_pre;
        if (d) {
            L.page = (uint8_t)clamp((int32_t)L.page + d, 0, UNITS[L.unit].npages - 1);
            seq_clear();
            ui.redraw = 1;
        }
        if (pressed(btn, B_OCTUP) && L.page + 1u < UNITS[L.unit].npages) {
            L.page++;
            seq_clear();
            ui.redraw = 1;
        }
        if (pressed(btn, B_OCTDN) && L.page) {
            L.page--;
            seq_clear();
            ui.redraw = 1;
        }
        if (pressed(btn, B_PLAY))
            theory_play();
        if (pressed(btn, B_HOME) || pressed(btn, B_FX) || pressed(btn, B_EDIT)) {
            seq_clear();
            go(ST_MENU);
        }
        break;
    }
    case ST_SETTINGS:
        if (e_sel) {
            L.set_row = (uint8_t)clamp((int32_t)L.set_row + e_sel, 0, NSET - 1);
            ui.redraw = 1;
        }
        if (e_alg + e_pre + e_k1)
            settings_turn(e_alg + e_pre + e_k1);
        if (pressed(btn, B_PLAY) || pressed(btn, B_SEL)) {
            if (L.set_row == SET_ERASE) {
                uint32_t i;
                for (i = 0; i < MAXL; i++)
                    sv.stars[i] = 0;
                app_say(TR("PROGRESS", "VOORTGANG"), TR("erased", "gewist"));
            } else {
                settings_turn(1);
            }
        }
        if (pressed(btn, B_HOME) || pressed(btn, B_GLO) || pressed(btn, B_SAVE)) {
            if (save_store() == 0)
                app_say(TR("SAVED", "OPGESLAGEN"), "");
            go(ST_MENU);
        }
        break;
    case ST_INTRO:
        if (pressed(btn, B_PLAY) || pressed(btn, B_SEL))
            question_start();
        else if (pressed(btn, B_FX) || pressed(btn, B_EDIT)) {
            L.unit = (uint8_t)unit_of(L.lesson);
            L.page = 0;
            go(ST_THEORY);
        } else if (pressed(btn, B_HOME))
            go(ST_MENU);
        break;
    case ST_PLAY:
    case ST_ANSWER:
    case ST_REVEAL:
    case ST_RIGHT:
        if (pressed(btn, B_PLAY)) {          /* again: the question (the context too after ENV) */
            if (L.state == ST_RIGHT)
                break;
            L.pos = 0;
            L.ch_got = 0;
            play_question(0);
            go(ST_PLAY);
        } else if (pressed(btn, B_ENV)) {    /* the whole cadence, then the question */
            L.ctx_done = 0;
            L.pos = 0;
            L.ch_got = 0;
            play_question(0);
            go(ST_PLAY);
        } else if (pressed(btn, B_EDIT) && L.state == ST_ANSWER) {   /* a hint: the answer, slowly, shown on the keys */
            L.failed = 1;
            L.pos = 0;
            L.ch_got = 0;
            play_question(1);
            go(ST_REVEAL);
            say_state("HINT", "");
        } else if (pressed(btn, B_HOME)) {
            seq_clear();
            go(ST_MENU);
        }
        break;
    case ST_RESULT:
        if (pressed(btn, B_PLAY) || pressed(btn, B_SEL)) {   /* the next lesson when passed, else again */
            uint32_t next = L.lesson;
            if (L.score >= 8u && L.lesson + 1u < NLESSONS)
                next = L.lesson + 1u;
            lesson_open(next);
            if (cur()->type != L_FREE) {
                question_start();
            }
        } else if (pressed(btn, B_REC)) {    /* the same lesson again */
            lesson_open(L.lesson);
            question_start();
        } else if (pressed(btn, B_HOME))
            go(ST_MENU);
        break;
    case ST_FREE:
        if (pressed(btn, B_OCTUP) && L.free_oct < 2)
            L.free_oct++, ui.redraw = 1;
        if (pressed(btn, B_OCTDN) && L.free_oct > -2)
            L.free_oct--, ui.redraw = 1;
        if (pressed(btn, B_HOME))
            go(ST_MENU);
        break;
    }
    (void)now;
    ui.btn = btn;
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ flow --- */
static void flow(void)
{
    uint32_t now = plat_ms(), since = now - L.t_state;
    switch (L.state) {
    case ST_PLAY:
        if (!seq_run) {
            go(ST_ANSWER);
            say_state(TR("YOUR TURN", "JOUW BEURT"), "");
        }
        break;
    case ST_REVEAL:
        if (!seq_run && since > 300u) {      /* again, from the first note */
            L.pos = 0;
            L.ch_got = 0;
            go(ST_ANSWER);
        }
        break;
    case ST_RIGHT:
        if (!seq_run && since > 700u) {
            L.qn++;
            if (L.qn >= NQ) {
                uint32_t stars = L.score >= 10u ? 3u : L.score >= 9u ? 2u : L.score >= 8u ? 1u : 0u;
                if (stars > sv.stars[L.lesson]) {
                    sv.stars[L.lesson] = (uint8_t)stars;
                    save_store();
                } else if (sv.last != L.lesson) {
                    save_store();
                }
                go(ST_RESULT);
                say_state(stars ? TR("PASSED", "GESLAAGD") : TR("TRY AGAIN", "NOG EENS"), "");
            } else {
                question_start();
            }
        }
        break;
    }
}

/* ------------------------------------------------------------------ draw --- */
static void cell(int32_t x, int32_t y, int32_t w, int32_t h, const char *s, uint16_t box, uint16_t txt,
                 const felucca_font_t *f)
{
    cv_rect(x, y, w, h, box);
    cv_text(x + (w - text_w(f, s)) / 2, y + (h - f->h) / 2, f, s, txt);
}

static void text_lines(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c, int32_t lh)
{
    char line[48];
    uint32_t n;
    while (*s) {
        for (n = 0; *s && *s != '\n' && n < 47u; n++)
            line[n] = *s++;
        line[n] = 0;
        cv_text(x, y, f, line, c);
        y += lh;
        if (*s == '\n')
            s++;
    }
}

/* a five-pointed star, filled, centred on (cx, cy), radius r */
static void star(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    static const int8_t PX[10] = {0, 22, 95, 36, 59, 0, -59, -36, -95, -22};   /* the outline, x100 of r */
    static const int8_t PY[10] = {-100, -31, -31, 12, 81, 38, 81, 12, -31, -31};
    int32_t y;
    for (y = -r; y <= r; y++) {              /* a scanline fill: the crossings of each row with the outline */
        int32_t xs[10], n = 0, i, j;
        for (i = 0; i < 10; i++) {
            int32_t x0 = PX[i] * r, y0 = PY[i] * r, x1 = PX[(i + 1) % 10] * r, y1 = PY[(i + 1) % 10] * r;
            int32_t yy = y * 100;
            if ((y0 <= yy && y1 > yy) || (y1 <= yy && y0 > yy))
                xs[n++] = (x0 + (yy - y0) * (x1 - x0) / (y1 - y0)) / 100;
        }
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && xs[j - 1] > xs[j]; j--) {
                int32_t t = xs[j];
                xs[j] = xs[j - 1];
                xs[j - 1] = t;
            }
        for (i = 0; i + 1 < n; i += 2)
            cv_rect(cx + xs[i], cy + y, xs[i + 1] - xs[i] + 1, 1, c);
    }
}
static void stars_draw(int32_t x, int32_t cy, int32_t r, uint32_t n, uint16_t on, uint16_t off)
{
    uint32_t i;
    for (i = 0; i < 3u; i++)
        star(x + r + (int32_t)i * (2 * r + r / 2), cy, r, i < n ? on : off);
}

/* the keys at the foot: held white, lit (reveal, theory) amber, the scale dim */
static void draw_keys(int32_t y0, uint32_t lit, uint32_t dim)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    static const uint8_t AT[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};
    uint32_t i;
    for (i = 0; i < 16u; i++) {
        uint32_t k = WK[i];
        uint16_t c = ui.keys >> k & 1u ? C_WHITE : lit >> k & 1u ? C_HI : dim >> k & 1u ? C_GRAY : C_DIM;
        cv_rect(4 + (int32_t)i * 14, y0 + 14, 13, 16, c);
    }
    for (i = 0; i < 11u; i++) {
        uint32_t k = BK[i];
        uint16_t c = ui.keys >> k & 1u ? C_WHITE : lit >> k & 1u ? C_HI : dim >> k & 1u ? C_GRAY : C_LINE;
        cv_rect(4 + (int32_t)AT[i] * 14 + 8, y0, 11, 13, c);
    }
}

static void draw_header(const char *left, const char *right)
{
    uint32_t now = plat_ms();
    cv_begin(240, 32, C_BLACK);
    if (now < ui.msg_until) {
        int32_t x = cv_text(8, 8, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 8, &FONT_B, ui.msg[1], C_HI);
    } else {
        cv_text(8, 8, &FONT_B, left, C_WHITE);
        if (right)
            cv_text(232 - text_w(&FONT_S, right), 8, &FONT_S, right, C_HI);
    }
    cv_line(0, 31, 239, 31, C_LINE);
    cv_blit(0, 0);
}

static void draw_footer(const char *hint, uint32_t lit, uint32_t dim)
{
    cv_begin(240, 58, C_BLACK);
    draw_keys(0, lit, dim);
    cv_text(6, 38, &FONT_XS, hint, C_GRAY);
    cv_blit(0, 182);
}

static uint32_t keys_of(const int32_t *notes, uint32_t n)
{
    uint32_t i, m = 0;
    for (i = 0; i < n; i++) {
        int32_t k = notes[i] - 53;
        if (k >= 0 && k < NKEYS)
            m |= 1u << k;
    }
    return m;
}

static uint32_t pool_keys(void)              /* the lesson's tones on the keys (the hint's dim layer) */
{
    const lesson_t *l = cur();
    uint32_t i, m = 0;
    int32_t o;
    if (l->type != L_NOTE)
        return 0;
    for (i = 0; i < l->npool; i++)
        for (o = -24; o <= 24; o += 12) {
            int32_t k = L.tonic + l->pool[i] + o - 53;
            if (k >= 0 && k < NKEYS && o == 0)
                m |= 1u << k;
        }
    return m;
}

static void degree_label(int32_t deg, char *t)   /* "mi 3" */
{
    t[0] = 0;
    text_cat(t, SOLFA[pc(deg)]);
    text_cat(t, " ");
    text_cat(t, DEG_NAME[pc(deg)]);
}

static void draw_menu(void)
{
    const unit_t *u = &UNITS[L.unit];
    uint32_t i, done = 0;
    char t[32], s[8];
    for (i = 0; i < NLESSONS; i++)
        done += sv.stars[i] ? 1u : 0u;
    int_text((int32_t)done, t);
    text_cat(t, "/");
    int_text((int32_t)NLESSONS, s);
    text_cat(t, s);
    draw_header("KLINKTALS", t);
    cv_begin(240, 144, C_BLACK);
    int_text((int32_t)L.unit + 1, t);
    text_cat(t, "  ");
    text_cat(t, unit_title(L.unit));
    cv_text(8, 2, &FONT_B, t, C_HI);
    for (i = 0; i < u->n; i++) {
        uint32_t li = u->first + i;
        int32_t y = 22 + (int32_t)i * 18;
        int sel = li == L.lesson;
        if (sel)
            cv_rect(2, y - 1, 236, 17, C_LINE);
        cv_text(8, y, &FONT_S, LESSONS[li].code, sel ? C_WHITE : C_GRAY);
        cv_text(38, y, &FONT_S, lesson_name(li), sel ? C_WHITE : C_AMB);
        if (LESSONS[li].type != L_FREE)
            stars_draw(196, y + 8, 6, sv.stars[li], C_HI, sel ? C_DIM : C_LINE);
    }
    cv_blit(0, 34);
    draw_footer(TR("SELECT pick  PLAY start  FX theory  GLO options",
                   "SELECT kies  PLAY start  FX uitleg  GLO opties"), 0, 0);
}

static void draw_theory(void)
{
    const unit_t *u = &UNITS[L.unit];
    const page_t *p = &u->pages[L.page];
    char t[16], s[8];
    int_text((int32_t)L.page + 1, t);
    text_cat(t, "/");
    int_text((int32_t)u->npages, s);
    text_cat(t, s);
    draw_header(page_title(L.unit, L.page), t);
    cv_begin(240, 144, C_BLACK);
    text_lines(8, 2, &FONT_XS, page_text(L.unit, L.page), C_WHITE, 16);
    cv_blit(0, 34);
    draw_footer(p->demo ? TR("PLAY listen  SELECT page  HOME back", "PLAY speel  SELECT blader  HOME terug")
                        : TR("SELECT page  HOME back", "SELECT blader  HOME terug"), theory_keys(), 0);
}

static void draw_settings(void)
{
    static const char *const ROW[2][NSET] = {{"Key", "Octave", "Context", "Tempo", "Language", "Progress"},
                                             {"Toonsoort", "Octaaf", "Context", "Tempo", "Taal", "Voortgang"}};
    static const char *const KM[2][3] = {{"always C", "each round", "each question"},
                                           {"altijd C", "per ronde", "per vraag"}};
    static const char *const TP[2][3] = {{"slow", "normal", "fast"}, {"traag", "normaal", "snel"}};
    uint32_t i;
    draw_header(TR("OPTIONS", "OPTIES"), 0);
    cv_begin(240, 144, C_BLACK);
    for (i = 0; i < NSET; i++) {
        int32_t y = 5 + (int32_t)i * 23;
        const char *v = i == SET_KEY ? KM[sv.lang][sv.keymode]
                        : i == SET_OCTAVE ? (sv.strict ? TR("counts", "telt mee") : TR("any", "vrij"))
                        : i == SET_CONTEXT ? (sv.cadence ? TR("full cadence", "hele cadens") : TR("short", "kort"))
                        : i == SET_TEMPO ? TP[sv.lang][sv.tempo]
                        : i == SET_LANG ? TR("English", "Nederlands") : TR("erase (PLAY)", "wis (PLAY)");
        if (i == L.set_row)
            cv_rect(2, y - 2, 236, 20, C_LINE);
        cv_text(8, y, &FONT_S, ROW[sv.lang][i], i == L.set_row ? C_WHITE : C_GRAY);
        cv_text(110, y, &FONT_S, v, C_HI);
    }
    cv_blit(0, 34);
    draw_footer(TR("SELECT row  ALGO value  HOME save", "SELECT rij  ALGO waarde  HOME bewaar"), 0, 0);
}

static void draw_intro(void)
{
    const lesson_t *l = cur();
    char t[32] = "";
    text_cat(t, l->code);
    text_cat(t, " ");
    text_cat(t, lesson_name(L.lesson));
    draw_header(t, 0);
    cv_begin(240, 144, C_BLACK);
    text_lines(10, 8, &FONT_S, lesson_goal(L.lesson), C_WHITE, 19);
    if (sv.stars[L.lesson]) {
        cv_text(10, 80, &FONT_S, TR("best:", "beste:"), C_GRAY);
        stars_draw(64, 89, 7, sv.stars[L.lesson], C_HI, C_LINE);
    }
    cv_text(10, 104, &FONT_S, TR("8 out of 10 right = passed", "8 van 10 juist = geslaagd"), C_GRAY);
    cv_text(10, 124, &FONT_B, TR("PLAY to start", "PLAY om te starten"), C_HI);
    cv_blit(0, 34);
    draw_footer(TR("FX theory  HOME menu", "FX uitleg  HOME menu"), 0, 0);
}

static void draw_lesson(void)
{
    const lesson_t *l = cur();
    char t[40], s[16];
    uint32_t i, n = L.exp_n, lit = 0, dim = 0;
    int flats = key_flats(L.tonic);
    int reveal = L.state == ST_REVEAL || L.state == ST_RIGHT;
    int32_t w, x0, gap = 4;
    /* header: lesson and progress */
    t[0] = 0;
    text_cat(t, l->code);
    text_cat(t, " ");
    text_cat(t, lesson_name(L.lesson));
    int_text((int32_t)L.qn + 1, s);
    text_cat(s, "/10");
    draw_header(t, s);
    cv_begin(240, 144, C_BLACK);
    /* the key and the status */
    t[0] = 0;
    text_cat(t, TR("Key: ", "Toonsoort "));
    text_cat(t, pc_name(L.tonic, flats));
    if (l->ctx == CX_MIN)
        text_cat(t, TR(" minor", " mineur"));
    else if (l->ctx == CX_BLUES)
        text_cat(t, " blues");
    cv_text(8, 0, &FONT_XS, t, C_GRAY);
    int_text((int32_t)L.score, s);
    text_cat(s, TR(" right", " juist"));
    cv_text(232 - text_w(&FONT_XS, s), 0, &FONT_XS, s, C_GRAY);
    {
        const char *st = L.state == ST_PLAY ? TR("Listen...", "Luister...")
                         : L.state == ST_ANSWER ? TR("Your turn", "Jouw beurt")
                         : L.state == ST_REVEAL ? TR("Listen again", "Luister nog eens") : TR("Right!", "Juist!");
        uint16_t c = L.state == ST_RIGHT ? C_HI : L.state == ST_REVEAL ? C_AMB : C_WHITE;
        cv_text((240 - text_w(&FONT_M, st)) / 2, 22, &FONT_M, st, c);
    }
    /* the boxes: one per tone (a chord: one per chord tone) */
    if (n > EXP_MAX)
        n = EXP_MAX;
    w = n ? (232 - gap * ((int32_t)n - 1)) / (int32_t)n : 40;
    if (w > 46)
        w = 46;
    x0 = (240 - ((int32_t)n * w + gap * ((int32_t)n - 1))) / 2;
    for (i = 0; i < n; i++) {
        int32_t x = x0 + (int32_t)i * (w + gap), y = 62;
        int done, now_playing;
        uint16_t box;
        const char *lab = "?";
        char lb[16], nb[8];
        if (l->type == L_CHORD)
            done = L.state == ST_RIGHT || (L.state == ST_ANSWER && (L.ch_got >> pc(L.exp[i]) & 1u));
        else
            done = i < L.pos || L.state == ST_RIGHT;
        now_playing = (L.state == ST_PLAY || L.state == ST_REVEAL) && seq_tag == (int32_t)i + 1;
        box = now_playing ? C_AMB : done ? C_HI : C_LINE;
        if (l->type == L_ROOTS)
            lab = ROMAN[pc(L.deg[i])];
        if (done || reveal) {
            if (l->type == L_ROOTS) {
                lb[0] = 0;
                text_cat(lb, ROMAN[pc(L.deg[i])]);
                lab = lb;
            } else {
                degree_label(L.deg[i], lb);
                lab = lb;
            }
        } else if (l->type != L_ROOTS) {
            lab = "?";
        } else {
            lab = "?";
        }
        cv_rect(x, y, w, 34, box);
        if (w < 34 && (done || reveal) && l->type != L_ROOTS)
            lab = DEG_NAME[pc(L.deg[i])];
        cv_text(x + (w - text_w(&FONT_XS, lab)) / 2, y + 3, &FONT_XS, lab, done || now_playing ? C_BLACK : C_GRAY);
        if (done || reveal) {                /* the note's name under it */
            if (l->type == L_ROOTS) {
                nb[0] = 0;
                text_cat(nb, deg_note(L.tonic, L.deg[i]));
                text_cat(nb, QUAL_SUFFIX[(int)L.chq[i]]);
            } else {
                nb[0] = 0;
                text_cat(nb, l->type == L_CHORD ? pc_name(L.exp[i], key_flats(L.ch_root)) : deg_note(L.tonic, L.deg[i]));
            }
            cv_text(x + (w - text_w(&FONT_XS, nb)) / 2, y + 18, &FONT_XS, nb, done || now_playing ? C_BLACK : C_WHITE);
        }
    }
    /* below: what the lesson asks, or what went wrong */
    if (L.state == ST_REVEAL && l->type != L_CHORD && L.played[L.wrong_at] >= 0) {
        char wb[8];
        int32_t d = L.played[L.wrong_at] - L.exp[L.wrong_at], a;
        if (!sv.strict) {                    /* (octave-free: the nearest way round) */
            d = pc(d);
            if (d > 6)
                d -= 12;
        }
        a = d < 0 ? -d : d;
        t[0] = 0;
        text_cat(t, TR("You: ", "Jij: "));
        text_cat(t, pc_name(L.played[L.wrong_at], flats));
        text_cat(t, ", ");
        int_text(a, wb);
        text_cat(t, wb);
        text_cat(t, a == 1 ? TR(" semitone too ", " halve toon te ") : TR(" semitones too ", " halve tonen te "));
        text_cat(t, d > 0 ? TR("high", "hoog") : TR("low", "laag"));
        cv_text(8, 104, &FONT_XS, t, C_AMB);
    } else if (l->type == L_CHORD && (reveal || L.state == ST_ANSWER)) {
        t[0] = 0;
        if (reveal) {
            text_cat(t, TR("Chord: ", "Akkoord: "));
            text_cat(t, pc_name(L.ch_root, key_flats(L.ch_root)));
            text_cat(t, QUAL_SUFFIX[L.ch_q]);
            if (!(l->flags & F_ANYROOT)) {
                text_cat(t, "  (");
                text_cat(t, ROMAN[pc(L.ch_root - L.tonic)]);
                text_cat(t, ")");
            }
        } else {
            text_cat(t, TR("Play the chord, then let go", "Speel het akkoord, laat dan los"));
        }
        cv_text(8, 104, &FONT_XS, t, reveal ? C_HI : C_GRAY);
    } else if (l->type == L_ROOTS) {
        cv_text(8, 104, &FONT_XS, TR("Play the bass of each chord", "Speel de bas van elk akkoord"), C_GRAY);
    } else if (L.state == ST_RIGHT && L.exp_n == 1u && l->type == L_NOTE) {
        t[0] = 0;
        text_cat(t, TR("Hear how ", "Hoor hoe "));
        text_cat(t, SOLFA[pc(L.deg[0])]);
        text_cat(t, pc(L.deg[0]) ? TR(" moves to do", " naar do loopt") : TR(" is home", " thuis is"));
        cv_text(8, 104, &FONT_XS, t, C_GRAY);
    }
    /* the score as dots: one per question */
    for (i = 0; i < NQ; i++)
        cv_rect(60 + (int32_t)i * 12, 128, 8, 8, i < L.qn ? C_GRAY : i == L.qn ? C_WHITE : C_LINE);
    cv_blit(0, 34);
    if (L.state == ST_REVEAL || L.state == ST_RIGHT)
        lit = l->type == L_CHORD ? 0 : keys_of(L.exp, L.exp_n);
    if (L.state == ST_REVEAL && l->type == L_CHORD) {
        int32_t nt[6];
        uint32_t k, m = chord_voicing(L.ch_root, L.ch_q, nt);
        for (k = 1; k < m; k++)
            lit |= keys_of(&nt[k], 1);
    }
    dim = pool_keys();
    draw_footer(L.state == ST_ANSWER ? TR("PLAY again  ENV cadence  EDIT hint", "PLAY opnieuw  ENV cadens  EDIT hint")
                                     : TR("PLAY again  HOME menu", "PLAY opnieuw  HOME menu"),
                lit, L.state == ST_ANSWER || L.state == ST_PLAY ? dim : 0);
}

static void draw_result(void)
{
    const lesson_t *l = cur();
    char t[40];
    uint32_t stars = L.score >= 10u ? 3u : L.score >= 9u ? 2u : L.score >= 8u ? 1u : 0u;
    t[0] = 0;
    text_cat(t, l->code);
    text_cat(t, " ");
    text_cat(t, lesson_name(L.lesson));
    draw_header(t, 0);
    cv_begin(240, 144, C_BLACK);
    int_text((int32_t)L.score, t);
    text_cat(t, " / 10");
    cv_text((240 - text_w(&FONT_L, t)) / 2, 6, &FONT_L, t, stars ? C_HI : C_WHITE);
    stars_draw(120 - 49, 62, 14, stars, C_HI, C_LINE);
    cv_text(10, 90, &FONT_S, stars ? TR("Passed! Next lesson:", "Geslaagd! Volgende les:")
                                   : TR("A bit more practice.", "Nog even oefenen."), C_WHITE);
    cv_text(10, 110, &FONT_S, !stars ? TR("PLAY = again", "PLAY = opnieuw")
                                    : L.lesson + 1u < NLESSONS ? lesson_name(L.lesson + 1u) : TR("all done!", "klaar!"),
            C_HI);
    cv_blit(0, 34);
    draw_footer(stars ? TR("PLAY next  REC again  HOME menu", "PLAY volgende  REC opnieuw  HOME menu")
                      : TR("PLAY again  HOME menu", "PLAY opnieuw  HOME menu"), 0, 0);
}

static void draw_free(void)
{
    char t[40], s[16];
    uint32_t mask = 0, n = 0, i;
    int32_t low = -1, high = -1, root;
    int q;
    for (i = 0; i < 128u; i++)
        if (ui.held_notes[i >> 5] >> (i & 31) & 1u) {
            mask |= 1u << pc((int32_t)i);
            if (low < 0)
                low = (int32_t)i;
            high = (int32_t)i;
            n++;
        }
    t[0] = 0;
    text_cat(t, "OCT ");
    int_text(L.free_oct, s);
    text_cat(t, L.free_oct > 0 ? "+" : "");
    text_cat(t, s);
    draw_header(TR("FREE PLAY", "VRIJ SPELEN"), t);
    cv_begin(240, 144, C_BLACK);
    if (L.last_note >= 0) {
        int_text(L.last_note / 12 - 1, s);
        t[0] = 0;
        text_cat(t, NOTE_POP[pc(L.last_note)]);
        text_cat(t, s);
        cv_text((240 - text_w(&FONT_L, t)) / 2, 4, &FONT_L, t, n ? C_WHITE : C_GRAY);
    }
    if (n == 2u && high - low <= 24) {        /* two tones: the interval */
        int32_t d = high - low;
        t[0] = 0;
        text_cat(t, (sv.lang ? INTERVAL_NL : INTERVAL)[d > 12 ? d - 12 : d]);
        if (d > 12)
            text_cat(t, " +oct");
        cv_text((240 - text_w(&FONT_B, t)) / 2, 50, &FONT_B, t, C_HI);
    }
    if (n >= 3u && (q = chord_find(mask, low, &root)) >= 0) {   /* three or more: the chord, and its notes */
        int k;
        t[0] = 0;
        text_cat(t, NOTE_POP[root]);
        text_cat(t, QUAL_SUFFIX[q]);
        if (pc(low) != root) {
            text_cat(t, "/");
            text_cat(t, NOTE_POP[pc(low)]);
        }
        cv_text((240 - text_w(&FONT_L, t)) / 2, 44, &FONT_L, t, C_HI);
        t[0] = 0;
        for (k = 0; k < QUAL_N[q]; k++) {
            if (k)
                text_cat(t, " ");
            text_cat(t, NOTE_POP[pc(root + QUAL_IV[q][k])]);
        }
        cv_text((240 - text_w(&FONT_S, t)) / 2, 84, &FONT_S, t, C_GRAY);
    } else if (n >= 3u) {
        const char *no = TR("(no known chord)", "(geen bekend akkoord)");
        cv_text((240 - text_w(&FONT_S, no)) / 2, 56, &FONT_S, no, C_GRAY);
    }
    cv_text(8, 112, &FONT_XS, TR("Tip: find the melody first,", "Tip: zoek eerst de melodie,"), C_GRAY);
    cv_text(8, 127, &FONT_XS, TR("then the bass, then the chord.", "dan de bas, dan het akkoord."), C_GRAY);
    cv_blit(0, 34);
    draw_footer(TR("OCT- OCT+ shift  HOME menu", "OCT- OCT+ schuif  HOME menu"), 0, 0);
}

static void draw(void)
{
    switch (L.state) {
    case ST_MENU:
        draw_menu();
        break;
    case ST_THEORY:
        draw_theory();
        break;
    case ST_SETTINGS:
        draw_settings();
        break;
    case ST_INTRO:
        draw_intro();
        break;
    case ST_RESULT:
        draw_result();
        break;
    case ST_FREE:
        draw_free();
        break;
    default:
        draw_lesson();
        break;
    }
}

static void lights(void)
{
    uint32_t bright = 0, dim = 0, kbright = 0;
    switch (L.state) {
    case ST_MENU:
        bright = 1u << B_PLAY;
        dim = 1u << B_FX | 1u << B_GLO | 1u << B_OCTDN | 1u << B_OCTUP;
        break;
    case ST_THEORY:
        bright = UNITS[L.unit].pages[L.page].demo ? 1u << B_PLAY : 0u;
        dim = 1u << B_HOME | 1u << B_OCTDN | 1u << B_OCTUP;
        kbright = theory_keys();
        break;
    case ST_SETTINGS:
        dim = 1u << B_HOME;
        break;
    case ST_INTRO:
        bright = 1u << B_PLAY;
        dim = 1u << B_FX | 1u << B_HOME;
        break;
    case ST_ANSWER:
        dim = 1u << B_PLAY | 1u << B_ENV | 1u << B_EDIT | 1u << B_HOME;
        break;
    case ST_REVEAL:
    case ST_RIGHT:
        if (cur()->type != L_CHORD)
            kbright = keys_of(L.exp, L.exp_n);
        if (L.state == ST_REVEAL && cur()->type == L_CHORD) {
            int32_t nt[6];
            uint32_t k, m = chord_voicing(L.ch_root, L.ch_q, nt);
            for (k = 1; k < m; k++)
                kbright |= keys_of(&nt[k], 1);
        }
        dim = 1u << B_HOME;
        break;
    case ST_RESULT:
        bright = 1u << B_PLAY;
        dim = 1u << B_HOME | 1u << B_REC;
        break;
    case ST_FREE:
        dim = 1u << B_HOME | 1u << B_OCTDN | 1u << B_OCTUP;
        break;
    default:
        dim = 1u << B_HOME;
        break;
    }
    plat_lights(bright | (ui.btn & ((1u << NB) - 1u)), ui.keys | kbright, dim, 0, 1);
}

void app_ui_init(void)
{
    touch_on(1);
    rng_s ^= plat_ms() * 2654435761u + 1u;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    L.lesson = sv.last;
    L.unit = (uint8_t)unit_of(L.lesson);
    L.tonic = 60;
    go(ST_MENU);
}

void app_frame(void)
{
    static uint32_t last_tag, last_state_t, msg_on;
    uint32_t now = plat_ms();
    input();
    flow();
    if ((uint32_t)seq_tag != last_tag) {
        last_tag = (uint32_t)seq_tag;
        ui.redraw = 1;
    }
    if (L.t_state != last_state_t) {
        last_state_t = L.t_state;
        ui.redraw = 1;
    }
    if (msg_on && now >= ui.msg_until) {
        msg_on = 0;
        ui.redraw = 1;
    }
    if (now < ui.msg_until)
        msg_on = 1;
    lights();
    if (ann_on())
        ann_tick(now);
    if (ui.redraw) {
        ui.redraw = 0;
        draw();
    }
}

/* ============================================================ host checks === */
#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "state"))
        *got = L.state;
    else if (!strcmp(what, "lesson"))
        *got = L.lesson;
    else if (!strcmp(what, "lang"))
        *got = sv.lang;
    else if (!strcmp(what, "qn"))
        *got = (int)L.qn;
    else if (!strcmp(what, "score"))
        *got = (int)L.score;
    else if (!strcmp(what, "tonic"))
        *got = L.tonic;
    else if (!strcmp(what, "course")) {     /* the units cover every lesson once, in order */
        uint32_t u, next = 0;
        *got = 1;
        for (u = 0; u < NUNITS; u++) {
            if (UNITS[u].first != next)
                *got = 0;
            next += UNITS[u].n;
        }
        if (next != NLESSONS || NLESSONS > MAXL)
            *got = 0;
    } else if (!strcmp(what, "expn"))
        *got = (int)L.exp_n;
    else if (!strncmp(what, "stars", 5))
        *got = sv.stars[atoi(what + 5) % MAXL];
    else if (!strcmp(what, "voices")) {      /* voices sounding */
        int i, c = 0;
        for (i = 0; i < NV; i++)
            c += vo[i].on;
        *got = c;
    } else if (!strcmp(what, "answer")) {    /* answers the question right, as a player would: 1 done */
        uint32_t i;
        if (L.state != ST_ANSWER) {
            *got = 0;
            return 1;
        }
        if (cur()->type == L_CHORD) {
            for (i = 0; i < L.exp_n; i++)
                note_event(L.exp[i], 90, 1, 0);
            for (i = 0; i < L.exp_n; i++)
                note_event(L.exp[i], 0, 0, 0);
        } else {
            for (i = L.pos; i < L.exp_n; i++) {
                note_event(L.exp[i], 90, 1, 0);
                note_event(L.exp[i], 0, 0, 0);
            }
        }
        *got = 1;
    } else if (!strcmp(what, "wrong")) {     /* a wrong note */
        if (L.state != ST_ANSWER) {
            *got = 0;
            return 1;
        }
        if (cur()->type == L_CHORD) {
            note_event(L.exp[0] + 1, 90, 1, 0);
            note_event(L.exp[0] + 1, 0, 0, 0);
        } else {
            note_event(L.exp[L.pos] + 1, 90, 1, 0);
            note_event(L.exp[L.pos] + 1, 0, 0, 0);
        }
        *got = 1;
    } else
        return 0;
    return 1;
}
#endif
