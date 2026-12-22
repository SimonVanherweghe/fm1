/* SPDX-License-Identifier: GPL-3.0-only */
/* The house's symphonies (house.h has the house). Five of them, and in each every lamp is a player of its own: an
 * instrument with a part to play. The players hear each other:
 *   the theme    sixteen genes, each owned by one of the lamps that are on: another lamp, another turn in the melody.
 *                Every few phrases a gene changes by itself, so the theme grows while the house stands still
 *   lead         plays the theme. More than one: they take turns, answer, follow in thirds, or in canon
 *   answer       waits for the theme's rests and echoes its last notes higher up
 *   arpeggio     broken chords; several of them share the beats out between them
 *   chords, bass, comping, drums   as the symphony has them, by the movement
 * The chords go round in a form (A A B A C B A B) that changes key now and then. More lamps than a movement bears take
 * turns, phrase by phrase; one just switched on enters at once with a run of its own, and stays.
 * The power used is the tempo, how bright the sound is, how many play, and the movement.
 *
 * The render plays it all, in 32-sample pieces: NVOICE voices (two wavetable oscillators through a filter, FM, noise),
 * an echo at half the rate and one hall. When the render runs short of time (app_overload) it plays with fewer. */

#define HRATE 44100.0f
#define SUB 32u                          /* the envelopes' step */
#define NVOICE 18u

/* ---------------------------------------------------------- the sounds --- */
enum { W_SAW, W_ODD, W_CHOIR, W_SOFT, W_FELT, NWAVE };
#define NBAND 4u                         /* a wave for each register: 64, 32, 16, 8 harmonics */
#define TLEN 512u
static int16_t wave_tab[NWAVE][NBAND][TLEN + 1u] PLAT_POOL;
enum { E_WAVE, E_FM, E_NOISE, E_DRUM };
enum { I_PIANO, I_HARP, I_PIZZ, I_MARIMBA, I_VIBES, I_CELESTA, I_BELL, I_EPIANO, I_STRINGS, I_CELLO, I_FLUTE, I_CLARINET,
       I_HORN, I_CHOIR, I_CBASS, I_SBASS, I_SLEAD, I_PLUCK, I_GUITAR, I_KICK, I_SNARE, I_BRUSH, I_HAT, I_SHAKER, I_WOOD,
       I_TIMP, I_TRI, NINS };
typedef struct {
    char name[11];
    uint8_t eng, wave;                   /* E_FM: wave is the modulator's ratio in halves */
    float gain, att, dec, sus, rel;      /* seconds; dec and rel to 1/e; sus 0..1 */
    float cut, cenv, cdec;               /* the filter: Hz above the note's, more at the start, how long. FM: the index, too */
    float det, vib, res;                 /* the second oscillator's detune; vibrato's depth; the filter's damping (less: rings) */
    uint8_t hall, echo;                  /* 0..100 */
} ins_t;
static const ins_t INS[NINS] = {
    {"Piano", E_WAVE, W_FELT, 0.52f, 0.003f, 1.1f, 0.0f, 0.25f, 900, 2600, 0.12f, 0.0006f, 0, 1.3f, 40, 10},
    {"Harp", E_WAVE, W_SOFT, 0.50f, 0.002f, 0.75f, 0.0f, 0.5f, 700, 5000, 0.10f, 0.0008f, 0, 1.2f, 45, 15},
    {"Pizzicato", E_WAVE, W_SAW, 0.42f, 0.002f, 0.16f, 0.0f, 0.12f, 400, 2400, 0.05f, 0.002f, 0, 1.1f, 40, 5},
    {"Marimba", E_FM, 8, 0.50f, 0.001f, 0.28f, 0.0f, 0.2f, 0.02f, 0.55f, 0.03f, 0, 0, 0, 30, 8},
    {"Vibrafoon", E_FM, 8, 0.36f, 0.002f, 1.5f, 0.0f, 0.4f, 0.04f, 0.35f, 0.25f, 0, 0.0f, 0, 45, 20},
    {"Celesta", E_FM, 6, 0.30f, 0.001f, 0.8f, 0.0f, 0.4f, 0.03f, 0.55f, 0.20f, 0, 0, 0, 50, 20},
    {"Klok", E_FM, 7, 0.26f, 0.002f, 2.2f, 0.0f, 1.2f, 0.10f, 0.70f, 0.90f, 0, 0, 0, 65, 25},
    {"E-piano", E_FM, 2, 0.40f, 0.003f, 1.3f, 0.0f, 0.15f, 0.06f, 0.50f, 0.35f, 0, 0.0f, 0, 28, 14},
    {"Strijkers", E_WAVE, W_SAW, 0.25f, 0.55f, 1.0f, 0.9f, 0.55f, 900, 600, 0.9f, 0.0045f, 0.0022f, 1.3f, 50, 0},
    {"Cello", E_WAVE, W_SAW, 0.40f, 0.09f, 1.2f, 0.75f, 0.22f, 700, 700, 0.3f, 0.0015f, 0.0045f, 1.1f, 40, 5},
    {"Fluit", E_WAVE, W_SOFT, 0.40f, 0.055f, 0.5f, 0.8f, 0.14f, 1800, 600, 0.1f, 0.0005f, 0.0060f, 1.4f, 50, 12},
    {"Klarinet", E_WAVE, W_ODD, 0.33f, 0.035f, 0.6f, 0.8f, 0.10f, 1300, 800, 0.15f, 0.0004f, 0.0025f, 1.3f, 40, 10},
    {"Hoorn", E_WAVE, W_SAW, 0.36f, 0.09f, 0.7f, 0.75f, 0.25f, 260, 900, 0.25f, 0.0010f, 0.0015f, 1.3f, 55, 5},
    {"Koor", E_WAVE, W_CHOIR, 0.30f, 0.45f, 1.0f, 0.9f, 0.7f, 2500, 0, 0.5f, 0.0060f, 0.0040f, 1.4f, 65, 0},
    {"Contrabas", E_WAVE, W_FELT, 0.85f, 0.006f, 0.6f, 0.15f, 0.10f, 350, 900, 0.07f, 0.0004f, 0, 1.2f, 12, 0},
    {"Synthbas", E_WAVE, W_SAW, 0.58f, 0.003f, 0.25f, 0.45f, 0.06f, 160, 1500, 0.10f, 0.0030f, 0, 0.6f, 6, 0},
    {"Synthlead", E_WAVE, W_SAW, 0.27f, 0.012f, 0.5f, 0.75f, 0.16f, 1400, 2200, 0.25f, 0.0060f, 0.0040f, 0.8f, 35, 35},
    {"Sequencer", E_WAVE, W_SAW, 0.30f, 0.002f, 0.18f, 0.0f, 0.10f, 350, 3000, 0.09f, 0.0050f, 0, 0.55f, 22, 30},
    {"Gitaar", E_WAVE, W_FELT, 0.50f, 0.002f, 0.40f, 0.0f, 0.10f, 700, 1800, 0.10f, 0.0007f, 0, 1.0f, 25, 10},
    {"Kick", E_DRUM, 0, 0.95f, 0.001f, 0.16f, 0.0f, 0.1f, 48, 130, 0.025f, 0, 0, 0, 4, 0},
    {"Snare", E_NOISE, 1, 0.75f, 0.001f, 0.09f, 0.0f, 0.05f, 2200, 0, 0.1f, 0, 0, 0.8f, 30, 6},
    {"Borstels", E_NOISE, 0, 0.55f, 0.012f, 0.11f, 0.0f, 0.08f, 4200, 0, 0.1f, 0, 0, 1.0f, 18, 0},
    {"Hihat", E_NOISE, 0, 0.50f, 0.001f, 0.035f, 0.0f, 0.03f, 6200, 0, 0.1f, 0, 0, 0.7f, 10, 5},
    {"Shaker", E_NOISE, 0, 0.42f, 0.010f, 0.035f, 0.0f, 0.03f, 5200, 0, 0.1f, 0, 0, 0.6f, 14, 5},
    {"Houtblok", E_FM, 5, 0.26f, 0.001f, 0.045f, 0.0f, 0.04f, 0.1f, 0.4f, 0.01f, 0, 0, 0, 35, 15},
    {"Pauk", E_DRUM, 0, 0.75f, 0.002f, 0.45f, 0.0f, 0.3f, 70, 25, 0.05f, 0, 0, 0, 45, 0},
    {"Triangel", E_FM, 11, 0.11f, 0.001f, 0.6f, 0.0f, 0.4f, 0.35f, 0.3f, 0.4f, 0, 0, 0, 50, 10}};

typedef struct {
    volatile uint8_t on;
    uint8_t eng, held, lamp;             /* lamp: whose, 255 the house's */
    const int16_t *tab;
    uint32_t ph, ph2, inc, inc2, lfo;
    int32_t wait, hold;                  /* samples until it starts; until it is let go */
    float env, amp, peak, att, dec, sus, rel, f, fenv, fdec, q, lp, bp, idx, vib, vnow, gl, gr, hall, echo;
} voice_t;
static voice_t vc[NVOICE] PLAT_POOL;

/* ------------------------------------------------------- the symphonies --- */
/* a chord: its root above the key, its kind. The kinds: the notes to rest on, and the scale to pass through when the
 * chord is not of the key */
enum { C_MAJ, C_MIN, C_MAJ9, C_MIN9, C_DOM9, C_SUS, C_ADD9, C_HDIM, C_7B9, C_MIN6 };
#define PC(a, b, c, d, e) (uint16_t)(1u << (a) | 1u << (b) | 1u << (c) | 1u << (d) | 1u << (e))
static const uint16_t TONES[] = {PC(0, 4, 7, 0, 0), PC(0, 3, 7, 0, 0), PC(0, 4, 7, 11, 2), PC(0, 3, 7, 10, 2), PC(0, 4, 7, 10, 2),
                                 PC(0, 5, 7, 2, 0), PC(0, 2, 4, 7, 0), PC(0, 3, 6, 10, 0), PC(0, 4, 7, 10, 1), PC(0, 3, 7, 9, 0)};
#define S_MAJOR 0xAB5u
#define S_MINOR 0x5ADu                   /* natural */
#define S_DORIAN 0x6ADu
static const uint16_t OWN[] = {0xAD5, 0x6AD, 0xAD5, 0x6AD, 0x6B5, 0x6B5, 0xAD5, 0x56B, 0x5B3, 0x6AD};
/* a player's part */
enum { R_LEAD, R_HARM, R_BASS, R_ARP, R_COMP, R_ANSWER, R_PERC };
typedef struct { uint8_t ins, role, reg, par; } seat_t;   /* reg: the middle of its range; par: the arpeggio's length and way,
                                                           * the drum's pattern */
enum { BS_LONG, BS_PULSE, BS_DRIVE, BS_WALK, BS_WALTZ };
typedef struct {
    char name[16], what[36];
    uint8_t steps, hold;                 /* sixteenths a bar; phrases a section lasts */
    uint8_t key, bass, slow, fast;       /* the tonic; the bass's way; beats a minute, at rest and in the storm */
    uint8_t swing, echo, level;          /* 0..100; the echo in sixteenths; the loudness, 100 */
    uint8_t pad, solo;                   /* the house's own: the chords under it all, and who plays when nobody can lead */
    uint16_t scale;
    int8_t mod[4];                       /* the key's walk, a turn of the form each */
    struct { uint8_t root, kind; } prog[3][4];
    uint16_t rhythm[6];                  /* a bar of theme, sparse to busy; bit n: a note at sixteenth n */
    uint16_t comp[4];
    uint16_t drum[8][4];                 /* a drum's pattern in each movement */
    seat_t seat[NLAMP];
} song_t;
#define B4(a, b, c, d) (uint16_t)((a) | (b) << 4 | (c) << 8 | (d) << 12)      /* four beats of four, first sixteenth lowest */
#define UPW 0u
#define DOWNW 64u
#define TURN 128u
#define HOP 192u
static const song_t SONG[] = {
    {"Nachtlicht", "traag en wijd, piano en harp", 16, 1, 50, BS_LONG, 50, 84, 0, 6, 100, I_STRINGS, I_PIANO, S_MAJOR, {0, 3, -2, 5},
     {{{0, C_ADD9}, {9, C_MIN9}, {5, C_MAJ9}, {7, C_SUS}},
      {{5, C_MAJ9}, {4, C_MIN9}, {2, C_MIN9}, {7, C_SUS}},
      {{8, C_MAJ9}, {3, C_ADD9}, {10, C_ADD9}, {7, C_SUS}}},
     {B4(1, 0, 1, 0), B4(1, 4, 0, 1), B4(1, 1, 4, 0), B4(1, 5, 1, 4), B4(5, 1, 5, 1), B4(5, 5, 1, 5)},
     {B4(1, 0, 0, 0), B4(1, 0, 1, 0), B4(1, 4, 0, 1), B4(1, 4, 1, 4)},
     {{B4(1, 0, 0, 0), B4(1, 0, 0, 0), B4(1, 0, 1, 0), B4(1, 0, 1, 12)}},
     {{I_PIANO, R_LEAD, 72, 0}, {I_STRINGS, R_HARM, 62, 0}, {I_HARP, R_ARP, 67, 8 | TURN}, {I_CELLO, R_BASS, 40, 0},
      {I_CELESTA, R_ANSWER, 84, 0}, {I_FLUTE, R_LEAD, 77, 0}, {I_CHOIR, R_HARM, 67, 0}, {I_VIBES, R_ARP, 74, 6 | HOP},
      {I_HORN, R_HARM, 57, 0}, {I_CELLO, R_LEAD, 57, 0}, {I_PIANO, R_ARP, 60, 12 | UPW}, {I_BELL, R_ANSWER, 79, 0},
      {I_CLARINET, R_LEAD, 67, 0}, {I_TIMP, R_PERC, 45, 0}, {I_HARP, R_ANSWER, 79, 0}, {I_STRINGS, R_HARM, 74, 0}}},
    {"Uurwerk", "patronen die verschuiven", 16, 2, 57, BS_PULSE, 84, 132, 0, 3, 100, I_CHOIR, I_VIBES, S_DORIAN, {0, -2, 3, -4},
     {{{0, C_MIN9}, {0, C_MIN9}, {8, C_MAJ9}, {8, C_MAJ9}},
      {{5, C_MIN9}, {10, C_ADD9}, {3, C_MAJ9}, {7, C_MIN}},
      {{1, C_MAJ9}, {8, C_MAJ9}, {3, C_ADD9}, {10, C_ADD9}}},
     {B4(1, 0, 4, 0), B4(1, 8, 0, 2), B4(9, 0, 9, 0), B4(9, 4, 2, 1), B4(9, 4, 10, 4), B4(5, 10, 4, 9)},
     {B4(5, 5, 5, 5), B4(5, 5, 5, 5), B4(9, 2, 9, 2), B4(13, 6, 11, 6)},
     {{B4(0, 0, 1, 0), B4(1, 8, 0, 2), B4(9, 4, 2, 5), B4(9, 6, 9, 6)},      /* wood */
      {B4(4, 4, 4, 4), B4(5, 4, 5, 4), B4(5, 5, 5, 5), B4(15, 5, 15, 5)},    /* shaker */
      {B4(1, 0, 0, 0), B4(1, 0, 1, 0), B4(1, 1, 1, 1), B4(1, 1, 1, 9)}},     /* kick */
     {{I_MARIMBA, R_ARP, 67, 12 | TURN}, {I_PIANO, R_ARP, 60, 10 | UPW}, {I_VIBES, R_LEAD, 74, 0}, {I_CLARINET, R_BASS, 45, 0},
      {I_MARIMBA, R_ARP, 79, 7 | HOP}, {I_STRINGS, R_HARM, 64, 0}, {I_WOOD, R_PERC, 84, 0}, {I_FLUTE, R_ARP, 79, 6 | DOWNW},
      {I_PIANO, R_COMP, 64, 0}, {I_CELESTA, R_ANSWER, 86, 0}, {I_CLARINET, R_LEAD, 69, 0}, {I_CHOIR, R_HARM, 69, 0},
      {I_SHAKER, R_PERC, 60, 1}, {I_PIZZ, R_ARP, 55, 5 | HOP}, {I_CELLO, R_LEAD, 60, 0}, {I_KICK, R_PERC, 40, 2}}},
    {"Neonstad", "synths en een drumcomputer", 16, 2, 54, BS_DRIVE, 80, 118, 0, 3, 92, I_STRINGS, I_SLEAD, S_MINOR, {0, 0, 3, -2},
     {{{0, C_MIN9}, {8, C_MAJ9}, {3, C_ADD9}, {10, C_ADD9}},
      {{5, C_MIN9}, {8, C_MAJ9}, {0, C_MIN}, {10, C_SUS}},
      {{8, C_MAJ9}, {10, C_MAJ}, {7, C_MIN9}, {0, C_MIN9}}},
     {B4(1, 0, 0, 1), B4(1, 8, 0, 0), B4(1, 8, 4, 0), B4(1, 8, 4, 1), B4(9, 4, 1, 5), B4(9, 4, 9, 5)},
     {B4(1, 0, 0, 0), B4(1, 8, 0, 0), B4(1, 8, 4, 0), B4(9, 4, 2, 4)},
     {{B4(1, 0, 0, 0), B4(1, 0, 1, 0), B4(1, 1, 1, 1), B4(1, 1, 1, 9)},      /* kick */
      {B4(0, 0, 0, 1), B4(0, 1, 0, 1), B4(0, 1, 0, 1), B4(0, 1, 0, 13)},     /* snare */
      {B4(0, 4, 0, 4), B4(4, 4, 4, 4), B4(5, 5, 5, 5), B4(15, 5, 15, 7)},    /* hat */
      {B4(0, 0, 0, 0xA), B4(10, 10, 10, 10), B4(15, 10, 15, 10), B4(15, 15, 15, 15)}},
     {{I_SLEAD, R_LEAD, 72, 0}, {I_SBASS, R_BASS, 36, 0}, {I_PLUCK, R_ARP, 66, 8 | UPW}, {I_KICK, R_PERC, 36, 0},
      {I_STRINGS, R_HARM, 64, 0}, {I_SNARE, R_PERC, 60, 1}, {I_BELL, R_ANSWER, 81, 0}, {I_HAT, R_PERC, 80, 2},
      {I_PLUCK, R_ARP, 78, 6 | HOP}, {I_CHOIR, R_HARM, 69, 0}, {I_EPIANO, R_COMP, 64, 0}, {I_CLARINET, R_LEAD, 69, 0},
      {I_SHAKER, R_PERC, 80, 3}, {I_VIBES, R_ANSWER, 78, 0}, {I_FLUTE, R_LEAD, 78, 0}, {I_CELESTA, R_ARP, 84, 12 | TURN}}},
    {"Blauwe kamer", "jazz voor laat op de avond", 16, 2, 53, BS_WALK, 66, 124, 62, 6, 100, I_EPIANO, I_VIBES, S_MAJOR, {0, 3, -2, 1},
     {{{2, C_MIN9}, {7, C_DOM9}, {0, C_MAJ9}, {9, C_7B9}},
      {{5, C_MAJ9}, {10, C_DOM9}, {4, C_MIN9}, {9, C_7B9}},
      {{11, C_HDIM}, {4, C_7B9}, {9, C_MIN9}, {2, C_DOM9}}},
     {B4(0, 4, 1, 0), B4(1, 4, 0, 4), B4(4, 5, 0, 4), B4(5, 4, 5, 0), B4(4, 5, 5, 4), B4(5, 5, 4, 5)},
     {B4(1, 0, 0, 0), B4(1, 4, 0, 0), B4(4, 0, 4, 0), B4(1, 4, 0, 5)},
     {{B4(1, 1, 1, 1), B4(1, 5, 1, 5), B4(1, 5, 1, 5), B4(5, 5, 5, 5)},      /* brushes: the ride's rhythm */
      {B4(1, 0, 0, 0), B4(1, 0, 1, 0), B4(1, 0, 4, 0), B4(1, 4, 1, 4)},      /* kick */
      {B4(0, 0, 0, 1), B4(0, 1, 0, 1), B4(0, 1, 4, 1), B4(0, 1, 4, 5)}},     /* wood: the rim */
     {{I_EPIANO, R_COMP, 62, 0}, {I_CBASS, R_BASS, 38, 0}, {I_VIBES, R_LEAD, 74, 0}, {I_BRUSH, R_PERC, 80, 0},
      {I_CLARINET, R_LEAD, 69, 0}, {I_PIANO, R_ANSWER, 79, 0}, {I_STRINGS, R_HARM, 67, 0}, {I_KICK, R_PERC, 36, 1},
      {I_CELLO, R_LEAD, 60, 0}, {I_GUITAR, R_COMP, 60, 1}, {I_WOOD, R_PERC, 76, 2}, {I_FLUTE, R_LEAD, 77, 0},
      {I_CHOIR, R_HARM, 64, 0}, {I_CELESTA, R_ARP, 81, 12 | DOWNW}, {I_HORN, R_HARM, 57, 0}, {I_BELL, R_ANSWER, 81, 0}}},
    {"Winterwals", "drie tellen, speeldoos en orkest", 12, 2, 55, BS_WALTZ, 84, 156, 0, 4, 100, I_STRINGS, I_CELESTA, S_MINOR, {0, 5, 3, -2},
     {{{0, C_MIN}, {5, C_MIN6}, {7, C_7B9}, {0, C_MIN}},
      {{3, C_MAJ}, {10, C_MAJ}, {8, C_MAJ9}, {7, C_7B9}},
      {{5, C_MIN9}, {0, C_MIN}, {2, C_HDIM}, {7, C_7B9}}},
     {B4(1, 0, 1, 0), B4(1, 1, 1, 0), B4(1, 4, 1, 0), B4(5, 1, 1, 0), B4(1, 5, 5, 0), B4(5, 5, 5, 0)},
     {B4(0, 1, 1, 0), B4(0, 1, 1, 0), B4(0, 1, 1, 0), B4(0, 5, 1, 0)},
     {{B4(1, 0, 0, 0), B4(1, 0, 0, 0), B4(1, 0, 1, 0), B4(1, 1, 1, 0)},      /* triangle */
      {B4(1, 0, 0, 0), B4(1, 0, 0, 0), B4(1, 0, 0, 0), B4(1, 0, 13, 0)},     /* timpani */
      {B4(0, 1, 1, 0), B4(1, 1, 1, 0), B4(5, 5, 5, 0), B4(5, 5, 5, 0)}},     /* sleigh bells */
     {{I_CELESTA, R_LEAD, 79, 0}, {I_PIZZ, R_COMP, 62, 0}, {I_CBASS, R_BASS, 38, 0}, {I_STRINGS, R_HARM, 67, 0},
      {I_VIBES, R_ARP, 79, 6 | UPW}, {I_CLARINET, R_LEAD, 70, 0}, {I_HARP, R_ARP, 67, 12 | TURN}, {I_HORN, R_HARM, 58, 0},
      {I_FLUTE, R_LEAD, 79, 0}, {I_TRI, R_PERC, 96, 0}, {I_CELLO, R_LEAD, 58, 0}, {I_CHOIR, R_HARM, 70, 0},
      {I_TIMP, R_PERC, 43, 1}, {I_PIANO, R_COMP, 60, 0}, {I_BELL, R_ANSWER, 84, 0}, {I_SHAKER, R_PERC, 80, 2}}}};
#define NSONG (sizeof SONG / sizeof SONG[0])
static const uint8_t FORM[8] = {0, 0, 1, 0, 2, 1, 0, 1};
static const uint8_t FULL[8] = {60, 80, 100, 90, 45, 80, 100, 100};     /* how many of the players a section has, % */

/* ------------------------------------------------------- how it stands --- */
#define NLINE 4u
static const uint16_t LINE[NLINE] = {2833, 3343, 3907, 4451};
static int16_t hall_buf[2833 + 3343 + 3907 + 4451] PLAT_POOL;
#define ECHO_LEN 16384u                  /* at half the rate: 0.74 s */
static int16_t echo_buf[ECHO_LEN] PLAT_POOL;
static float mix_l[APP_BLOCK], mix_r[APP_BLOCK], mix_h[APP_BLOCK], mix_e[APP_BLOCK];
#define NONE (-128)
static struct {
    const song_t *s;
    uint8_t song, playing, move, cap;    /* cap: voices it may use now */
    uint32_t rng, step, phrase, bar, turn;
    float vol, heat, togo, spb, off;     /* samples until the next sixteenth; a sixteenth's; where in the block it falls */
    int32_t key;
    uint32_t seen_on, seen_off;
    uint16_t lit, active, fresh;         /* the lamps: on; playing this phrase; just switched on */
    uint8_t stay[NLAMP], gene[16], mutant[16];
    int8_t theme[5][16];                 /* a note's place in the scale at [bar][step], NONE; [4]: the last bar of before */
    uint8_t len[5][16];
    uint8_t lead_a, lead_b, way;         /* who has the theme (NLAMP: the house), and how the second joins in */
    uint8_t rest, last_n, last[4];       /* sixteenths since the theme sounded; its last notes */
    uint16_t tones, scale;               /* the chord now: pitch classes */
    uint8_t root;
    uint8_t pad[3], harm[NLAMP], prev[NLAMP + 1u];
    uint32_t at[NLINE], quiet, lfo, echo_at;
    float damp[NLINE], echo_l, echo_r, echo_in, echo_damp;
} hm;

static uint32_t house_inc(int32_t n)     /* a note's phase step: 2^32 / 44100 times its frequency */
{
    static const uint32_t C8[12] = {407681904u, 431923931u, 457607457u, 484818191u, 513646944u, 544189929u,
                                    576549083u, 610832399u, 647154295u, 685635986u, 726405901u, 769600120u};
    n = n < 12 ? 12 : n > 119 ? 119 : n;
    return C8[n % 12] >> (9 - n / 12);
}
static uint32_t house_rand(void) { return (hm.rng = hm.rng * 1664525u + 1013904223u) >> 16; }
static int chance(uint32_t pct) { return house_rand() % 100u < pct; }
static uint32_t mixed(uint32_t x)        /* a hash */
{
    x = (x ^ x >> 15) * 0x2C1B3C6Du;
    x = (x ^ x >> 12) * 0x297A2D39u;
    return x ^ x >> 15;
}
static inline float house_sine(uint32_t ph)      /* two parabolas: a sine within 0.1 % */
{
    const float x = (float)(int32_t)ph * (1.0f / 2147483648.0f);
    const float y = 4.0f * x * (1.0f - (x < 0.0f ? -x : x));
    return y * (0.775f + 0.225f * (y < 0.0f ? -y : y));
}
static float fade(float t)               /* what is left after SUB samples of a fall to 1/e in t seconds */
{
    const float x = (float)SUB / (HRATE * (t < 0.002f ? 0.002f : t));
    return 1.0f / (1.0f + x + 0.5f * x * x);
}
static void music_init(void)             /* the wavetables */
{
    static const uint8_t H[NBAND] = {64, 32, 16, 8};
    uint32_t w, b, h, i;
    for (w = 0; w < NWAVE; w++)
        for (b = 0; b < NBAND; b++) {
            float top = 0.001f;
            int16_t *t = wave_tab[w][b];
            for (i = 0; i < TLEN; i++) {
                float v = 0.0f;
                for (h = 1; h <= H[b]; h++) {
                    const float n = (float)h;
                    float a = 1.0f / n;
                    if (w == W_ODD)
                        a = h & 1u ? a : 0.12f * a;
                    else if (w == W_SOFT)
                        a = h > 6u ? 0.0f : a * a;
                    else if (w == W_FELT)
                        a = h % 7u == 0u ? 0.0f : a / (1.0f + 0.06f * n * n * 0.25f);
                    else if (w == W_CHOIR)      /* an "ah": the third to the fifth stand out */
                        a = h == 1u ? 0.8f : h < 6u ? 0.55f : h < 12u ? 0.12f : 0.03f / n;
                    if (a != 0.0f)
                        v += a * house_sine(h * i * (0xFFFFFFFFu / TLEN + 1u) + (w == W_CHOIR ? mixed(h) : 0u));
                }
                t[i] = (int16_t)(v * 6500.0f);
                top = v > top ? v : -v > top ? -v : top;
            }
            for (i = 0; i < TLEN; i++)
                t[i] = (int16_t)((float)t[i] * (4.8f / top));
            t[TLEN] = t[0];
        }
    hm.s = &SONG[hm.song];
    hm.cap = NVOICE;
    hm.rng ^= 0x5EED1234u;
}

/* ---------------------------------------------------------- the voices --- */
/* one note: vel 0..1, for `hold` samples, `wait` samples from now */
static void play(uint32_t ins, int32_t note, float vel, uint32_t lamp, float hold, float wait)
{
    const ins_t *p = &INS[ins];
    uint32_t i, v = 0;
    float least = 1e9f, pan, w;
    voice_t *c;
    for (i = 0; i < hm.cap; i++) {       /* a free voice, or the faintest */
        const float a = !vc[i].on ? -1.0f : vc[i].wait > 0 ? 1e6f : vc[i].amp + (vc[i].held ? 0.02f : 0.0f);
        if (a < least)
            least = a, v = i;
    }
    if (least > 0.12f && vel < 0.25f)     /* (a faint note takes no strong one's) */
        return;
    c = &vc[v];
    if (!c->on)
        c->amp = c->lp = c->bp = 0.0f;
    while (note > 103)
        note -= 12;
    c->eng = p->eng;
    c->lamp = (uint8_t)lamp;
    c->inc = house_inc(note);
    c->inc2 = p->eng == E_FM ? (c->inc >> 1) * p->wave : c->inc + (uint32_t)((float)c->inc * p->det);
    if (p->eng == E_WAVE)
        c->tab = wave_tab[p->wave][note < 55 ? 0 : note < 67 ? 1 : note < 79 ? 2 : 3];
    c->ph = c->ph2 = p->eng == E_FM || p->eng == E_DRUM ? 0u : c->ph;
    if (p->eng == E_WAVE)
        c->ph2 += 0x30000000u;
    c->wait = (int32_t)(wait + hm.off);
    c->hold = (int32_t)hold;
    c->held = 1;
    c->env = 0.0f;
    c->peak = p->gain * vel;
    c->att = (float)SUB / (HRATE * p->att);
    c->att = c->att > 1.0f ? 1.0f : c->att;
    c->sus = p->sus;
    /* low notes ring longer, high ones shorter */
    w = p->sus > 0.0f || p->eng >= E_NOISE ? 1.0f : note < 48 ? 1.5f : note > 84 ? 0.55f : 1.5f - (float)(note - 48) * 0.0264f;
    c->dec = fade(p->dec * w);
    c->rel = fade(p->rel);
    c->q = p->res;
    c->vib = p->vib;
    c->lfo = mixed(note * 77u + lamp) ;
    c->vnow = 0.0f;
    c->fdec = fade(p->cdec);
    w = 0.45f + 0.75f * vel + 0.55f * hm.heat;   /* louder and hotter is brighter */
    if (p->eng == E_WAVE) {
        const float k = 6.2832f / HRATE, hz = (float)c->inc * (HRATE / 4294967296.0f);
        c->f = (hz * 1.6f + p->cut * w * 1.5f) * k;
        c->fenv = p->cenv * w * 1.3f * k;
    } else if (p->eng == E_NOISE) {
        c->f = p->cut * 6.2832f / HRATE;
        c->fenv = 0.0f;
        c->idx = p->wave ? 1.0f : 0.0f;
    } else {                             /* FM: the index, here a share of a turn; a drum: Hz, and the drop's */
        c->f = p->eng == E_FM ? p->cut * w : 0.0f;
        c->fenv = p->cenv * (p->eng == E_FM ? w * (note > 84 ? 0.5f : 1.0f) : 1.0f);
        if (p->eng == E_DRUM)
            c->f = p->cut * (ins == I_TIMP ? (float)house_inc(note) / (float)house_inc(43) * 1.4f : 1.0f);
    }
    pan = lamp < NLAMP ? 0.18f + 0.64f * (float)((lamp * 5u + 3u) % 16u) / 15.0f : 0.5f;
    if (p->eng == E_DRUM || ins == I_CBASS || ins == I_SBASS)
        pan = 0.5f;
    c->gl = 1.25f - pan * 1.25f + 0.1f;
    c->gr = pan * 1.25f + 0.1f;
    c->hall = (float)p->hall * 0.01f;
    c->echo = (float)p->echo * 0.01f;
    c->on = 1;
}
static void voice_run(voice_t *c, uint32_t n)
{
    uint32_t at = 0, i;
    if (c->wait >= (int32_t)n) {
        c->wait -= (int32_t)n;
        return;
    }
    if (c->wait > 0) {
        at = (uint32_t)c->wait / SUB * SUB;
        c->wait = 0;
    }
    for (; at < n; at += SUB) {
        float *const l = mix_l + at, *const r = mix_r + at, *const h = mix_h + at, *const e = mix_e + at;
        float out[SUB], a = c->amp, da, want;
        uint32_t ph = c->ph, ph2 = c->ph2, inc = c->inc, inc2 = c->inc2;
        c->hold -= (int32_t)SUB;
        if (c->hold <= 0 && c->held)
            c->held = 0;
        if (!c->held)
            c->env *= c->rel;
        else if (c->att > 0.0f) {
            c->env += c->att;
            if (c->env >= 1.0f)
                c->env = 1.0f, c->att = 0.0f;
        } else
            c->env = c->sus + (c->env - c->sus) * c->dec;
        want = c->env * c->peak;
        da = (want - a) * (1.0f / (float)SUB);
        if (c->vib > 0.0f) {             /* it comes in after a moment */
            float d;
            c->lfo += (uint32_t)(5.1f * (4294967296.0f * SUB / HRATE));
            c->vnow += (c->vib - c->vnow) * 0.002f;
            d = 1.0f + c->vnow * house_sine(c->lfo);
            inc = (uint32_t)((float)inc * d);
            inc2 = (uint32_t)((float)inc2 * d);
        }
        if (c->eng == E_WAVE) {
            const int16_t *const t = c->tab;
            const float q = c->q;
            float f = c->f + c->fenv, lp = c->lp, bp = c->bp;
            f = f > 0.9f ? 0.9f : f;
            for (i = 0; i < SUB; i++) {
                const uint32_t j = ph >> 23, k = ph2 >> 23;
                const int32_t x = t[j] * 512 + (t[j + 1u] - t[j]) * (int32_t)(ph >> 14 & 511u)
                                + t[k] * 512 + (t[k + 1u] - t[k]) * (int32_t)(ph2 >> 14 & 511u);
                lp += f * bp;
                bp += f * ((float)x * (1.0f / 33554432.0f) - lp - q * bp);
                a += da;
                out[i] = lp * a;
                ph += inc;
                ph2 += inc2;
            }
            c->lp = lp;
            c->bp = bp;
        } else if (c->eng == E_FM) {
            const float x = (c->f + c->fenv) * 683565275.0f;    /* 2^32 / 2 pi */
            for (i = 0; i < SUB; i++) {
                const float y = (float)(int32_t)ph2 * (1.0f / 2147483648.0f);
                a += da;
                out[i] = house_sine(ph + (uint32_t)(int32_t)(4.0f * y * (1.0f - (y < 0.0f ? -y : y)) * x)) * a;
                ph += inc;
                ph2 += inc2;
            }
        } else if (c->eng == E_NOISE) {  /* a band of noise; the snare's has a drum in it */
            const float f = c->f, q = c->q;
            float lp = c->lp, bp = c->bp;
            uint32_t z = hm.rng;
            for (i = 0; i < SUB; i++) {
                z = z * 1664525u + 1013904223u;
                lp += f * bp;
                bp += f * ((float)(int32_t)z * (1.0f / 2147483648.0f) - lp - q * bp);
                a += da;
                out[i] = bp * a;
            }
            if (c->idx > 0.0f)
                for (i = 0; i < SUB; i++) {
                    ph += 18000000u;
                    out[i] += house_sine(ph) * a * c->env * 0.8f;
                }
            hm.rng = z;
            c->lp = lp;
            c->bp = bp;
        } else {
            inc = (uint32_t)((c->f + c->fenv) * (4294967296.0f / HRATE));
            for (i = 0; i < SUB; i++) {
                a += da;
                out[i] = house_sine(ph) * a;
                ph += inc;
            }
        }
        c->fenv *= c->fdec;
        c->ph = ph;
        c->ph2 = ph2;
        c->amp = want;
        {
            const float gl = c->gl, gr = c->gr, gh = c->hall, ge = c->echo;
            for (i = 0; i < SUB; i++) {
                const float x = out[i];
                l[i] += x * gl;
                r[i] += x * gr;
                h[i] += x * gh;
                e[i] += x * ge;
            }
        }
        if (want < 0.0012f && (!c->held || (c->att == 0.0f && c->sus == 0.0f))) {
            c->on = 0;
            return;
        }
    }
}

/* ------------------------------------------------------------ harmony --- */
static uint16_t turned(uint32_t m, uint32_t by)          /* pitch classes moved up */
{
    by %= 12u;
    return (uint16_t)((m << by | m >> (12u - by)) & 0xFFFu);
}
static void chord_now(uint32_t bar)
{
    const song_t *s = hm.s;
    const uint32_t sec = FORM[hm.phrase / s->hold % 8u];
    const uint32_t root = (uint32_t)(hm.key + s->prog[sec][bar & 3u].root) % 12u, kind = s->prog[sec][bar & 3u].kind;
    hm.root = (uint8_t)root;
    hm.tones = turned(TONES[kind], root);
    hm.scale = turned(s->scale, (uint32_t)hm.key % 12u);
    if (hm.tones & ~hm.scale)            /* a chord from elsewhere brings its own scale */
        hm.scale = turned(OWN[kind], root);
}
static uint32_t next_root(void)
{
    if (hm.bar >= 3u)                    /* (across the phrase: the tonic is as good a guess) */
        return (uint32_t)hm.key % 12u;
    return (uint32_t)(hm.key + hm.s->prog[FORM[hm.phrase / hm.s->hold % 8u]][hm.bar + 1u].root) % 12u;
}
static int32_t nearest(int32_t note, uint32_t set)       /* the nearest note of a set of pitch classes */
{
    int32_t d;
    for (d = 0; d < 7; d++) {
        if (set >> (uint32_t)(note - d) % 12u & 1u)
            return note - d;
        if (set >> (uint32_t)(note + d) % 12u & 1u)
            return note + d;
    }
    return note;
}
static int32_t climb(int32_t note, int32_t by, uint32_t set)     /* `by` places up (down) the set from a note of it */
{
    while (by) {
        const int32_t d = by > 0 ? 1 : -1;
        do
            note += d;
        while (!(set >> (uint32_t)note % 12u & 1u));
        by -= d;
    }
    return note;
}
static float loud(uint32_t lamp)         /* how bright a lamp is, as loudness */
{
    const int32_t v = lamp < NLAMP ? house.level[lamp] : 60;
    return 0.45f + 0.0055f * (float)(v < 0 ? 60 : v);
}
static void flash(uint32_t lamp)         /* the screen: this lamp plays */
{
    if (lamp < NLAMP)
        house.beat[lamp]++;
}

/* -------------------------------------------------------------- theme --- */
static uint32_t gene_of(uint32_t g)      /* a gene is the lamp's that is on and wants it most: a lamp more or less moves few */
{
    uint32_t i, best = 0, who = 99;
    for (i = 0; i < NLAMP; i++)
        if (hm.lit >> i & 1u) {
            const uint32_t h = mixed(i * 131u + g * 7919u + 17u);
            if (who == 99u || h > best)
                best = h, who = i;
        }
    return mixed(who * 257u + g * 31u + hm.song * 1009u + hm.mutant[g] * 65537u);
}
static void bar_make(uint32_t bar, uint32_t part, int32_t shift, int32_t turn, uint32_t busy)
{
    /* a bar of theme from eight genes: its rhythm, its first note, the steps after it */
    static const int8_t STEP[16] = {1, -1, 1, -1, 2, -2, 1, -1, 2, -3, 3, -1, 4, -2, 1, -4};
    const song_t *s = hm.s;
    const uint32_t g0 = hm.gene[part * 8u];
    const uint32_t r = (busy + g0 % 3u > 5u ? 5u : busy + g0 % 3u);
    uint32_t mask = s->rhythm[r], i, k = 1, prev = 99;
    int32_t at = (int32_t)(g0 >> 3 & 3u) - 1;
    for (i = 0; i < 16u; i++) {
        hm.theme[bar][i] = NONE;
        if (i >= s->steps || !(mask >> i & 1u))
            continue;
        if (prev != 99u) {
            int32_t d = STEP[hm.gene[part * 8u + k % 8u] >> 2 & 15u];
            if (at + d > 5 || at + d < -4)
                d = -d;
            at += d;
            k++;
            hm.len[bar][prev] = (uint8_t)(i - prev);
        }
        hm.theme[bar][i] = (int8_t)(at * turn + shift);
        prev = i;
    }
    if (prev != 99u)
        hm.len[bar][prev] = (uint8_t)(s->steps - prev);
}
static void theme_make(void)
{
    const uint32_t sec = FORM[hm.phrase / hm.s->hold % 8u], ph = hm.phrase;
    const uint32_t busy = hm.move + (sec == 1u);
    const int32_t t = sec == 2u ? -1 : 1;                /* the C part: upside down */
    static const int8_t LIFT[4] = {0, 1, 0, 2};
    const int32_t up = LIFT[ph & 3u] + (sec == 1u ? 2 : 0);
    const uint32_t a = sec == 1u ? 1u : 0u;
    uint32_t i;
    for (i = 0; i < 16u; i++) {
        hm.theme[4][i] = hm.theme[3][i];
        hm.len[4][i] = hm.len[3][i];
        hm.gene[i] = (uint8_t)(gene_of(i) >> 9);
    }
    bar_make(0, a, up, t, busy > 4u ? 4u : busy);
    bar_make(1, a ^ 1u, up, t, busy > 3u ? 3u : busy);
    bar_make(2, a, up + (ph & 1u ? 2 : -1), ph & 2u ? -t : t, busy > 4u ? 4u : busy);
    if (ph & 1u) {                       /* the close: one long note, now and then with a run to it */
        for (i = 0; i < 16u; i++)
            hm.theme[3][i] = NONE;
        hm.theme[3][0] = (int8_t)(sec == 2u ? 2 : 0);
        hm.len[3][0] = (uint8_t)(hm.s->steps - 2u);
    } else {
        bar_make(3, a ^ 1u, up + 1, t, busy > 2u ? 2u : busy);
    }
}
/* the theme's note for a player whose range lies round reg; places: moved in the scale (a third below: -2) */
static int32_t theme_note(uint32_t bar, uint32_t step, int32_t reg, int32_t places)
{
    int32_t n = climb(nearest(reg, hm.scale), hm.theme[bar][step] + places, hm.scale);
    if (step % 4u == 0u || hm.len[bar][step] >= 4u)      /* what is heard long is of the chord */
        n = nearest(n, hm.tones);
    return n;
}
static void theme_play(uint32_t lamp, uint32_t bar, uint32_t step, int32_t places, float vel)
{
    const seat_t st = lamp < NLAMP ? hm.s->seat[lamp] : (seat_t){hm.s->solo, R_LEAD, 74, 0};
    const uint8_t len = hm.len[bar][step];
    int32_t n, reg = st.reg;
    if (hm.theme[bar][step] == NONE)
        return;
    if (st.role != R_LEAD)               /* (a player that stands in) */
        reg = reg < 60 ? 67 : reg > 79 ? 79 : reg;
    n = theme_note(bar, step, reg, places);
    if (n == hm.prev[lamp] && !places && step % 4u)
        n = climb(nearest(n, hm.scale), 1, hm.scale);
    hm.prev[lamp] = (uint8_t)n;
    vel *= loud(lamp) * (step == 0u ? 1.0f : step % 4u == 0u ? 0.9f : 0.75f);
    if (len >= 6u && !places && chance(22))      /* a grace note */
        play(st.ins, climb(nearest(n, hm.scale), 1, hm.scale), vel * 0.55f, lamp, hm.spb * 0.4f, 0.0f),
        play(st.ins, n, vel, lamp, hm.spb * (float)len * 0.92f, hm.spb * 0.45f);
    else
        play(st.ins, n, vel, lamp, hm.spb * (float)len * 0.92f, (float)(house_rand() % 300u));
    flash(lamp);
    if (!places) {
        hm.rest = 0;
        hm.last[hm.last_n++ & 3u] = (uint8_t)n;
    }
}

/* -------------------------------------------------------- the players --- */
static uint32_t role_of(uint32_t i) { return hm.s->seat[i].role; }
static void players(void)                /* a phrase begins: who plays in it, and who has the theme */
{
    const uint32_t full = FULL[hm.phrase / hm.s->hold % 8u];
    uint32_t i, k, n = 0, room, leads = 0, first = NLAMP, second = NLAMP;
    uint16_t a = 0;
    for (i = 0; i < NLAMP; i++)
        n += hm.lit >> i & 1u;
    room = 3u + 2u * hm.move;
    room = (room * full + 99u) / 100u;
    room = room < 3u ? 3u : room;
    if (n <= room) {
        a = hm.lit;
    } else {
        static const uint8_t NEED[4] = {R_LEAD, R_BASS, R_ARP, R_HARM};
        uint32_t left = room;
        for (i = 0; i < NLAMP && left; i++)      /* the newcomers */
            if (hm.lit >> i & 1u && hm.stay[i])
                a |= (uint16_t)(1u << i), left--;
        for (k = 0; k < 4u && left; k++)         /* one of each, another each time */
            for (i = 0; i < NLAMP; i++) {
                const uint32_t j = (i + hm.phrase * 5u) % NLAMP;
                if (hm.lit >> j & 1u && !(a >> j & 1u) && role_of(j) == NEED[k]) {
                    a |= (uint16_t)(1u << j), left--;
                    break;
                }
            }
        for (i = 0; i < NLAMP && left; i++) {    /* and who is next */
            const uint32_t j = (i * 7u + hm.phrase * 3u) % NLAMP;
            if (hm.lit >> j & 1u && !(a >> j & 1u))
                a |= (uint16_t)(1u << j), left--;
        }
    }
    for (i = 0; i < NLAMP; i++)
        hm.stay[i] -= hm.stay[i] > 0;
    hm.active = a;
    for (i = 0; i < NLAMP; i++)
        leads += (a >> i & 1u) && role_of(i) == R_LEAD;
    for (i = 0, k = 0; i < NLAMP && leads; i++)
        if (a >> i & 1u && role_of(i) == R_LEAD) {
            if (k == hm.phrase / 2u % leads)
                first = i;
            else if (second == NLAMP || k == (hm.phrase / 2u + 1u) % leads)
                second = i;
            k++;
        }
    if (!leads)                          /* nobody: one of the others that has a tune in it */
        for (i = 0; i < NLAMP; i++) {
            const uint32_t j = (i + hm.phrase / 2u) % NLAMP, r = role_of(j);
            if (a >> j & 1u && (r == R_ANSWER || r == R_ARP || r == R_COMP)) {
                first = j;
                break;
            }
        }
    hm.lead_a = (uint8_t)first;
    hm.lead_b = (uint8_t)second;
    hm.way = (uint8_t)(hm.phrase % 4u);
}
static void leads(uint32_t step)
{
    const uint32_t b = hm.bar, a = hm.lead_a, c = hm.lead_b;
    const float v = 0.72f;
    if (a == NLAMP && !hm.active && (hm.phrase & 1u))    /* all dark: the house hums a phrase, and is still for one */
        return;
    if (a == NLAMP && hm.active && hm.phrase % 4u == 3u)
        return;
    if (c == NLAMP) {
        if (hm.phrase % 8u != 4u || hm.move > 1u)        /* (a breath) */
            theme_play(a, b, step, 0, a == NLAMP ? 0.45f : v);
        return;
    }
    switch (hm.way) {
    case 0:                              /* question and answer */
        theme_play(b < 2u ? a : c, b, step, 0, v);
        break;
    case 1:                              /* in thirds */
        theme_play(a, b, step, 0, v);
        if (step % 2u == 0u)
            theme_play(c, b, step, -2, 0.5f);
        break;
    case 2:                              /* a canon, a bar behind */
        theme_play(a, b, step, 0, v);
        theme_play(c, b ? b - 1u : 4u, step, hm.s->seat[c].reg >= hm.s->seat[a].reg ? 2 : -2, 0.55f);
        break;
    default:                             /* bar about */
        theme_play(b & 1u ? c : a, b, step, 0, v);
    }
}
static void answer(uint32_t i, const seat_t *st, uint32_t step)
{
    if (hm.rest < 3u || step & 1u || hm.last_n < 2u || !chance(26u + 9u * hm.move))
        return;
    {
        const uint32_t n = 1u + house_rand() % 3u, from = hm.last_n;
        uint32_t k;
        for (k = 0; k < n; k++) {        /* the theme's last notes, as this chord has them, higher */
            int32_t t = hm.last[(from - n + k) & 3u];
            while (t < st->reg - 5)
                t += 12;
            play(st->ins, nearest(t, hm.tones), (0.5f - 0.08f * (float)k) * loud(i), i, hm.spb * 3.0f, hm.spb * 2.0f * (float)k);
        }
        hm.rest = 0;
        flash(i);
    }
}
static void arp(uint32_t i, const seat_t *st, uint32_t step, uint32_t nth, uint32_t of)
{
    /* its own length against the bar's: several of them drift through each other */
    const uint32_t len = st->par & 63u, way = st->par & 192u, all = hm.phrase * 4u * hm.s->steps + hm.bar * hm.s->steps + step;
    const uint32_t dense = hm.move + (house.level[i] > 70);
    uint32_t p = all % len;
    int32_t at, n;
    if (of > 1u && all % of != nth && hm.move < 3u)      /* the beats shared out */
        return;
    if (of <= 1u && dense < 2u && all & 1u)
        return;
    if (of <= 1u && dense == 0u && (mixed(p * 13u + i + hm.phrase / 4u) & 3u) == 0u)      /* holes, always the same ones */
        return;
    if (dense < 4u && (mixed(p * 29u + i * 7u + hm.gene[p % 16u]) % 100u) < 26u - 6u * dense)
        return;
    if (way == UPW)
        at = (int32_t)(p % 6u);
    else if (way == DOWNW)
        at = 5 - (int32_t)(p % 6u);
    else if (way == TURN)
        at = p < len / 2u ? (int32_t)p : (int32_t)(len - p);
    else
        at = (int32_t)((p * 3u + hm.gene[p % 16u] % 3u) % 7u);
    n = climb(nearest(st->reg - 5, hm.tones), at, hm.tones);
    play(st->ins, n, (step % 4u == 0u ? 0.52f : 0.38f) * loud(i), i, hm.spb * 1.8f, (float)(house_rand() % 200u));
    if (p == 0u || step % 4u == 0u)
        flash(i);
}
static void bass(uint32_t i, const seat_t *st, uint32_t step, float vel)
{
    int32_t r = nearest(st->reg, 1u << hm.root), n = r;
    float len = 2.0f;
    switch (hm.s->bass) {
    case BS_LONG:
        if (step == 0u)
            len = hm.move ? 7.5f : 15.0f;
        else if (step == 8u && hm.move)
            n = chance(50) ? r + 7 : r, len = 7.0f, vel *= 0.8f;
        else if (step == 14u && hm.move > 1u)
            n = nearest(r + (int32_t)next_root() - hm.root, hm.scale), len = 1.8f, vel *= 0.7f;
        else
            return;
        break;
    case BS_PULSE:
        if (step % (hm.move > 1u ? 2u : 4u))
            return;
        n = step == 12u && hm.bar & 1u ? r + 7 : step % 8u == 6u ? r + 12 : r;
        len = hm.move > 1u ? 1.5f : 3.0f;
        vel *= step ? 0.75f : 1.0f;
        break;
    case BS_DRIVE:
        if (hm.move == 0u ? step % 8u && step != 6u : step & 1u)
            return;
        n = step % 8u == 6u ? r + 12 : step == 12u ? nearest(r + 7, hm.tones) : r;
        len = hm.move == 0u ? 5.0f : 1.6f;
        vel *= step % 4u == 2u ? 1.0f : 0.85f;
        break;
    case BS_WALK:                        /* root, two of the chord, then a half tone from where it goes */
        if (hm.move == 0u ? step % 8u : step % 4u)
            return;
        if (step == 4u)
            n = climb(nearest(r, hm.tones), 1 + (int32_t)(house_rand() & 1u), hm.tones);
        else if (step == 8u)
            n = hm.move ? climb(nearest(r, hm.tones), 2 + (int32_t)(house_rand() % 3u), hm.tones) : nearest(r + 7, hm.tones);
        else if (step == 12u)
            n = nearest(hm.prev[i], 1u << next_root()) + (chance(50) ? 1 : -1);
        len = hm.move == 0u ? 7.0f : 3.4f;
        hm.prev[i] = (uint8_t)n;
        break;
    default:
        if (step == 0u)
            n = hm.bar & 1u ? nearest(r - 5, hm.tones) : r, len = 4.0f;
        else if (hm.move == 3u && step == 8u)
            n = r + 7, vel *= 0.6f, len = 3.0f;
        else
            return;
    }
    play(st->ins, n, vel, i, hm.spb * len, 0.0f);
    flash(i);
}
static void comp(uint32_t i, const seat_t *st, uint32_t step)
{
    const uint16_t *c = hm.s->comp;
    const uint32_t m = c[hm.s->bass == BS_WALK ? mixed(hm.phrase * 4u + hm.bar + st->par * 5u) % 4u : hm.move];
    uint32_t k;
    int32_t n;
    if (!(m >> step & 1u))
        return;
    n = nearest(st->reg - 5, hm.tones);
    for (k = 0; k < 3u; k++) {
        play(st->ins, n, (step ? 0.32f : 0.4f) * loud(i), i, hm.spb * (hm.s->bass == BS_LONG ? 7.0f : hm.s->bass == BS_WALK ? 3.0f : 1.3f),
             (float)(k * (150u + house_rand() % 200u)));
        n = climb(n, k ? 2 : 1, hm.tones);
    }
    flash(i);
}
static void perc(uint32_t i, const seat_t *st, uint32_t step, float vel)
{
    const uint32_t m = hm.s->drum[st->par][hm.move];
    const int fill = hm.bar == 3u && step >= hm.s->steps - 4u && hm.move && (hm.phrase & 1u);
    if (m >> step & 1u)
        play(st->ins, st->reg, vel * (step == 0u ? 1.0f : step % 4u == 0u ? 0.85f : 0.6f), i, 2000.0f, 0.0f);
    else if (st->ins != I_KICK && st->ins != I_TRI && chance(fill ? 45u : 3u * hm.move))         /* a ghost, a fill */
        play(st->ins, st->reg + (fill && st->ins == I_TIMP ? 5 : 0), vel * 0.4f, i, 2000.0f, 0.0f);
    else
        return;
    if (step % 4u == 0u)
        flash(i);
}
/* a held chord: each voice goes to the nearest note that nobody has */
static void harmony(void)
{
    const float len = hm.spb * (float)hm.s->steps * 1.02f;
    uint32_t i, k, taken = 0, nh = 0;
    for (i = 0; i < NLAMP; i++)
        nh += (hm.active >> i & 1u) && role_of(i) == R_HARM;
    for (k = 0; k < 3u; k++) {           /* the house's own, under everything: fainter as the lamps' take over */
        uint32_t left = hm.tones & ~taken;
        int32_t n = nearest(hm.pad[k] ? hm.pad[k] : 55 + 5 * (int32_t)k, left ? left : hm.tones);
        n = n < 50 ? n + 12 : n > 72 ? n - 12 : n;
        taken |= 1u << (uint32_t)n % 12u;
        hm.pad[k] = (uint8_t)n;
        play(hm.s->pad, n, (nh ? 0.32f : 0.55f) + 0.15f * hm.heat, 255, len, (float)(k * 400u));
    }
    for (i = 0; i < NLAMP; i++)
        if (hm.active >> i & 1u && role_of(i) == R_HARM) {
            const seat_t *st = &hm.s->seat[i];
            uint32_t left = hm.tones & ~taken;
            int32_t n = nearest(hm.harm[i] ? hm.harm[i] : st->reg, left ? left : hm.tones);
            n = n < st->reg - 9 ? n + 12 : n > st->reg + 9 ? n - 12 : n;
            taken |= 1u << (uint32_t)n % 12u;
            hm.harm[i] = (uint8_t)n;
            play(st->ins, n, 0.8f * loud(i), i, len, 0.0f);
            play(st->ins, climb(nearest(n, hm.tones), 2, hm.tones), 0.5f * loud(i), i, len, 900.0f);
            flash(i);
        }
}
/* a lamp switched on: a run up through the chord by its own player; off: a few notes down */
static void entrance(uint32_t i, int on)
{
    const seat_t *st = &hm.s->seat[i];
    const float gap = hm.playing ? hm.spb : 4400.0f, wait = hm.playing && hm.togo > 0.0f ? hm.togo : 0.0f;
    uint32_t k;
    int32_t n;
    if (st->role == R_PERC) {
        for (k = 0; k < (on ? 3u : 1u); k++)
            play(st->ins, st->reg, on ? 0.5f + 0.15f * (float)k : 0.35f, i, 2000.0f, wait + gap * (float)k);
        flash(i);
        return;
    }
    n = nearest(st->role == R_BASS ? st->reg : st->reg - (on ? 3 : -3), hm.tones);
    for (k = 0; k < (st->role == R_BASS || st->role == R_HARM ? 2u : on ? 4u : 3u); k++) {
        play(st->ins, n, (on ? 0.5f + 0.08f * (float)k : 0.42f - 0.1f * (float)k) * loud(on ? i : NLAMP), i,
             on && k == 3u ? gap * 5.0f : gap * 1.5f, wait + gap * (float)k);
        n = climb(n, on ? 1 : -1, hm.tones);
    }
    flash(i);
}
static void phrase_begin(void)
{
    static const uint8_t UP[NMOVE] = {25, 55, 80, 255}, DOWN[NMOVE] = {0, 19, 48, 73};
    const int32_t p = house.intensity;
    const uint32_t turn = hm.phrase / (8u * hm.s->hold);
    while (p >= UP[hm.move])
        hm.move++;
    while (p < DOWN[hm.move])
        hm.move--;
    house.movement = hm.move;
    hm.key = hm.s->key + hm.s->mod[turn & 3u];
    if (hm.phrase && hm.phrase % 4u == 0u) {     /* the theme grows: two of its genes */
        hm.mutant[house_rand() & 15u]++;
        hm.mutant[house_rand() & 15u]++;
    }
    players();
    theme_make();
}
static void house_step(void)             /* a sixteenth */
{
    const song_t *s = hm.s;
    uint32_t i, nth = 0, arps = 0, step = hm.step, basses = 0;
    uint16_t lit = 0;
    const uint32_t n = house.n_lamp > NLAMP ? NLAMP : house.n_lamp;
    for (i = 0; i < n; i++)
        lit |= (uint16_t)((house.level[i] > 0) << i);
    hm.active |= (uint16_t)(lit & ~hm.lit);      /* one switched on plays from now, not from the next phrase */
    for (i = 0; i < NLAMP; i++)
        if ((lit & ~hm.lit) >> i & 1u)
            hm.stay[i] = 3;
    hm.lit = lit;
    hm.active &= lit;
    house.steps = house.steps + 1u;
    if (!step) {
        if (!hm.bar)
            phrase_begin();
        chord_now(hm.bar);
        harmony();
    }
    if ((hm.lead_a < NLAMP && !(hm.active >> hm.lead_a & 1u)) || (hm.lead_a == NLAMP && hm.active && step == 0u) ||
        (hm.lead_b < NLAMP && !(hm.active >> hm.lead_b & 1u)))
        players();                       /* (the one with the theme is gone, or there is one now) */
    if (hm.rest < 200u)
        hm.rest++;
    leads(step);
    for (i = 0; i < NLAMP; i++) {
        arps += (hm.active >> i & 1u) && role_of(i) == R_ARP && i != hm.lead_a;
        basses += (hm.active >> i & 1u) && role_of(i) == R_BASS;
    }
    for (i = 0; i < NLAMP; i++) {
        const seat_t *st = &s->seat[i];
        if (!(hm.active >> i & 1u) || i == hm.lead_a)
            continue;
        switch (st->role) {
        case R_BASS: bass(i, st, step, 0.8f * loud(i)); break;
        case R_ARP: arp(i, st, step, nth++, arps); break;
        case R_COMP: comp(i, st, step); break;
        case R_ANSWER: answer(i, st, step); break;
        case R_PERC: perc(i, st, step, 0.75f * loud(i)); break;
        default: break;
        }
    }
    /* the house itself: a bass when no lamp has it, a drum when it storms */
    if (!basses && (hm.move || hm.phrase & 1u)) {
        static const uint8_t BI[] = {I_CELLO, I_CLARINET, I_SBASS, I_CBASS, I_CBASS};
        const seat_t st = {BI[hm.song], R_BASS, 38, 0};
        hm.prev[NLAMP] = 38;
        bass(NLAMP, &st, step, 0.32f + 0.25f * hm.heat);
    }
    if (hm.move == 3u && (step == 0u || (step == 8u && s->steps == 16u)))
        play(I_TIMP, nearest(43, 1u << hm.root), step ? 0.4f : 0.6f, 255, 8000.0f, 0.0f);
    if (++hm.step >= s->steps) {
        hm.step = 0;
        if (++hm.bar >= 4u) {
            hm.bar = 0;
            hm.phrase++;
        }
    }
}

/* -------------------------------------------------------- the render --- */
static void music_restart(void)
{
    hm.step = hm.bar = hm.phrase = 0;
    hm.togo = 0.0f;
    hm.lead_a = hm.lead_b = NLAMP;
    hm.key = hm.s->key;
    memset(hm.theme, NONE, sizeof hm.theme);
    memset(hm.pad, 0, sizeof hm.pad);
    memset(hm.harm, 0, sizeof hm.harm);
    chord_now(0);
}
static void music_shed(void)             /* the render took too long: fewer voices from now on */
{
    if (hm.cap > 8u) {
        hm.cap--;
        vc[hm.cap].on = 0;
    }
}
/* n frames (at most APP_BLOCK) added to lr (24 bits), which holds the keys' own sound: that gets the hall too */
static void house_render(int32_t *lr, uint32_t n)
{
    const uint32_t on = house.ring_on ^ hm.seen_on, off = house.ring_off ^ hm.seen_off;
    const int swap = house.song != hm.song && house.song < NSONG;
    /* the level: a change of symphony goes by silence; stopped, a lamp's run is still heard */
    const float want = (swap ? 0.0f : house.run ? 1.0f : 0.75f) * 0.01f * (float)(hm.s ? hm.s->level : 0u);
    uint32_t i, k, busy = 0;
    float g, dg;
    if (!hm.s)
        return;
    if (swap && (hm.vol < 0.03f || !hm.playing)) {
        hm.song = house.song;
        hm.s = &SONG[hm.song];
        for (i = 0; i < NVOICE; i++)
            vc[i].held = 0;
        music_restart();
    }
    if (house.run && !hm.playing) {
        music_restart();
        hm.heat = (float)house.intensity * 0.01f;
    }
    if (!house.run && hm.playing)
        for (i = 0; i < NVOICE; i++)     /* all let go */
            vc[i].held = 0, vc[i].on = vc[i].on && vc[i].wait <= 0;
    hm.playing = house.run;
    hm.seen_on ^= on;
    hm.seen_off ^= off;
    if (!hm.tones)
        music_restart();
    for (i = 0; i < NLAMP; i++) {
        if (on >> i & 1u)
            entrance(i, 1);
        if (off >> i & 1u)
            entrance(i, 0);
    }
    g = hm.vol;                          /* (a block is 5.8 ms) */
    hm.vol += (want - hm.vol) * 0.02f;
    dg = (hm.vol - g) / (float)n;
    hm.heat += ((float)house.intensity * 0.01f - hm.heat) * 0.0012f;
    if (house.run) {
        const song_t *s = hm.s;
        hm.spb = HRATE * 15.0f / ((float)s->slow + (float)(s->fast - s->slow) * hm.heat);
        if (hm.togo < (float)n) {
            float d = hm.spb;
            if (s->swing)                /* the first half of each beat is the longer */
                d *= hm.step % 4u < 2u ? 1.0f + 0.005f * (float)s->swing : 1.0f - 0.005f * (float)s->swing;
            hm.off = hm.togo > 0.0f ? hm.togo : 0.0f;
            house_step();
            hm.off = 0.0f;
            hm.togo += d;
        }
        hm.togo -= (float)n;
    }
    for (i = 0; i < NVOICE; i++)
        busy |= vc[i].on;
    for (i = 0; i < n && !busy; i++)
        busy = lr[2u * i] != 0;
    if (busy || house.run)
        hm.quiet = 0;
    else if (hm.quiet > 1500u)           /* the hall has died away (9 s): nothing to do */
        return;
    else
        hm.quiet++;

    for (i = 0; i < n; i++)
        mix_l[i] = mix_r[i] = mix_h[i] = mix_e[i] = 0.0f;
    for (i = 0; i < NVOICE; i++)
        if (vc[i].on)
            voice_run(&vc[i], n);
    {
        uint32_t et = (uint32_t)(hm.spb * (float)hm.s->echo * 0.5f);
        et = et < 200u ? 5000u : et > ECHO_LEN - 2u ? ECHO_LEN - 2u : et;
        for (i = 0; i < n; i += 2u) {    /* the echo: left, then right, each a time later */
            const float a = (float)echo_buf[(hm.echo_at - et / 2u) & (ECHO_LEN - 1u)] * (1.0f / 16384.0f);
            const float b = (float)echo_buf[(hm.echo_at - et) & (ECHO_LEN - 1u)] * (1.0f / 16384.0f);
            float x;
            hm.echo_damp += (b - hm.echo_damp) * 0.5f;
            x = (mix_e[i] + mix_e[i + 1u]) * 0.5f + hm.echo_damp * 0.42f;
            x = x > 1.9f ? 1.9f : x < -1.9f ? -1.9f : x;
            echo_buf[hm.echo_at++ & (ECHO_LEN - 1u)] = (int16_t)(x * 16384.0f);
            mix_l[i] += (hm.echo_l + a) * 0.35f;
            mix_l[i + 1u] += a * 0.7f;
            mix_r[i] += (hm.echo_r + b) * 0.35f;
            mix_r[i + 1u] += b * 0.7f;
            mix_h[i] += b * 0.2f;
            mix_h[i + 1u] += b * 0.2f;
            hm.echo_l = a;
            hm.echo_r = b;
        }
    }
    for (i = 0; i < n; i++) {
        const float key = (float)lr[2u * i] * (1.0f / 8388608.0f);
        float l, r, in, sum, d[NLINE];
        int16_t *line = hall_buf;
        g += dg;
        in = mix_h[i] * g * 0.55f + key * 0.25f;         /* the hall: four delays, each fed back into all */
        for (k = 0, sum = 0.0f; k < NLINE; k++) {
            d[k] = (float)line[hm.at[k]] * (1.0f / 16384.0f);
            hm.damp[k] += (d[k] - hm.damp[k]) * 0.45f;
            sum += hm.damp[k];
            line += LINE[k];
        }
        line = hall_buf;
        for (k = 0; k < NLINE; k++) {
            float x = in + (hm.damp[k] - 0.5f * sum) * 0.92f;
            x = x > 1.9f ? 1.9f : x < -1.9f ? -1.9f : x;
            line[hm.at[k]] = (int16_t)(x * 16384.0f);
            if (++hm.at[k] == LINE[k])
                hm.at[k] = 0;
            line += LINE[k];
        }
        l = mix_l[i] * g * 0.62f + key + (d[0] + d[2]) * 0.5f;
        r = mix_r[i] * g * 0.62f + key + (d[1] + d[3]) * 0.5f;
        l = l > 1.2f ? 1.2f : l < -1.2f ? -1.2f : l;     /* a soft ceiling: x - x^3 / 5 */
        r = r > 1.2f ? 1.2f : r < -1.2f ? -1.2f : r;
        l -= l * l * l * 0.2f;
        r -= r * r * r * 0.2f;
        lr[2u * i] = (int32_t)(l * 8388608.0f);
        lr[2u * i + 1u] = (int32_t)(r * 8388608.0f);
    }
}
static void house_quiet(void)            /* everything silent at once (app_panic) */
{
    uint32_t i;
    house.run = 0;
    hm.vol = 0.0f;
    for (i = 0; i < NVOICE; i++)
        vc[i].on = 0;
    for (i = 0; i < NLINE; i++)
        hm.damp[i] = 0.0f;
    hm.echo_l = hm.echo_r = hm.echo_damp = 0.0f;
    memset(hall_buf, 0, sizeof hall_buf);
    memset(echo_buf, 0, sizeof echo_buf);
}
