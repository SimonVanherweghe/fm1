/* SPDX-License-Identifier: MPL-2.0 */
/* KLINKTALS: the course. Every pitch is a scale degree in semitones above "do" (the key's home note), so a lesson works
 * in any key. Built on:
 *  - functional ear training (Alain Benbassat): hear each tone against a key's cadence, then hear it resolve home;
 *  - Kodaly's order of tones: sol and mi first, then la, do, re (the pentatonic), fa and si (ti) last;
 *  - Gordon's Music Learning Theory: sound before sight, call and response with short tonal patterns;
 *  - the way pop and jazz players learn (Lucy Green, the jazz tradition): copy hooks, bass lines and licks by ear.
 * Part of the unity build: included from app.c. */
#pragma once

#define END 127                          /* ends a phrase or a progression */

enum { L_NOTE, L_PHRASE, L_ROOTS, L_CHORD, L_FREE };
enum { CX_MAJ, CX_MIN, CX_BLUES, CX_JAZZ };
enum { Q_MAJ, Q_MIN, Q_DIM, Q_7, Q_MAJ7, Q_M7, Q_AUG, Q_SUS4, Q_SUS2, Q_M7B5, Q_DIM7, Q_6, Q_M6, NQUAL };

#define F_STEP 1u                        /* L_NOTE: neighbours at most a whole tone + apart (a melody, not leaps) */
#define F_KEYS 2u                        /* a new key each question, whatever the setting */
#define F_ANYROOT 4u                     /* L_CHORD: a major or minor chord on any of the 12 notes */
#define F_FIXED 8u                       /* L_ROOTS: one of the lesson's progressions, not a random one */

typedef struct {
    const char *code, *name, *goal;      /* "1.1", the menu's line, the intro (lines split by \n) */
    uint8_t type, ctx, len, flags;
    const int8_t *pool;                  /* L_NOTE: degrees; L_ROOTS / L_CHORD: chords as (degree, Q_*) pairs */
    uint8_t npool;                       /* entries (pairs count as one) */
    const int8_t *const *set;            /* L_PHRASE: phrases (degree, eighths)...END; L_ROOTS F_FIXED: progressions */
    uint8_t nset;
    const int8_t *acc;                   /* L_PHRASE: chords played under it, one per 4 eighths ((degree, Q) ... END) */
} lesson_t;

typedef struct {
    const char *title, *text;            /* the page: a title and up to 8 lines */
    const int8_t *demo;                  /* notes above middle C (60), END: lit on the keys, PLAY plays them */
    uint8_t chord;                       /* 1: the demo sounds together */
} page_t;

typedef struct {
    const char *title;
    uint8_t first, n;                    /* its lessons */
    const page_t *pages;
    uint8_t npages;
} unit_t;

#define N(a) ((uint8_t)(sizeof(a) / sizeof((a)[0])))
#define NP(a) ((uint8_t)(sizeof(a) / sizeof((a)[0]) / 2u))

/* ----------------------------------------------------------------- pools --- */
static const int8_t P_DO_SOL[] = {0, 7, 12};
static const int8_t P_TRIAD[] = {0, 4, 7, 12};
static const int8_t P_SML[] = {0, 4, 7, 9, 12};
static const int8_t P_PENTA[] = {0, 2, 4, 7, 9, 12};
static const int8_t P_PENTA_LOW[] = {-5, -3, 0, 2, 4, 7, 9};
static const int8_t P_MAJOR[] = {0, 2, 4, 5, 7, 9, 11, 12};
static const int8_t P_MAJOR_WIDE[] = {-5, -3, -1, 0, 2, 4, 5, 7, 9, 11, 12};
static const int8_t P_DRM[] = {0, 2, 4};
static const int8_t P_MINPENTA[] = {0, 3, 5, 7, 10, 12};
static const int8_t P_BLUES[] = {0, 3, 5, 6, 7, 10, 12};
static const int8_t P_CHORDTONES[] = {0, 4, 7, 11, 12};
static const int8_t P_CHROMA[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};

/* chords: (degree, quality) */
static const int8_t C_I_V[] = {0, Q_MAJ, 7, Q_MAJ};
static const int8_t C_I_IV_V[] = {0, Q_MAJ, 5, Q_MAJ, 7, Q_MAJ};
static const int8_t C_DIATONIC[] = {0, Q_MAJ, 2, Q_MIN, 4, Q_MIN, 5, Q_MAJ, 7, Q_MAJ, 9, Q_MIN};
static const int8_t C_MINORS[] = {2, Q_MIN, 4, Q_MIN, 9, Q_MIN};
static const int8_t C_BLUES7[] = {0, Q_7, 5, Q_7, 7, Q_7};
static const int8_t C_JAZZ7[] = {0, Q_MAJ7, 2, Q_M7, 4, Q_M7, 5, Q_MAJ7, 7, Q_7, 9, Q_M7};
static const int8_t C_MAJMIN[] = {0, Q_MAJ, 0, Q_MIN};   /* (F_ANYROOT: the root is any note) */

/* -------------------------------------------------------------- phrases --- */
/* (degree, length in eighths) ... END */
static const int8_t PA1[] = {0, 2, 2, 2, 4, 4, END};
static const int8_t PA2[] = {4, 2, 2, 2, 0, 4, END};
static const int8_t PA3[] = {7, 2, 4, 2, 2, 2, 0, 2, END};
static const int8_t PA4[] = {0, 1, 0, 1, 2, 2, 4, 4, END};
static const int8_t PA5[] = {4, 2, 4, 2, 2, 2, 0, 2, 2, 4, END};
static const int8_t PA6[] = {7, 2, 9, 2, 7, 2, 4, 4, END};
static const int8_t PA7[] = {0, 2, 4, 2, 7, 4, END};
static const int8_t PA8[] = {9, 2, 7, 2, 4, 2, 2, 2, END};
static const int8_t *const S_POP_A[] = {PA1, PA2, PA3, PA4, PA5, PA6, PA7, PA8};

static const int8_t PB1[] = {-3, 2, 0, 2, 2, 2, 4, 4, END};
static const int8_t PB2[] = {7, 2, 0, 2, 4, 4, END};
static const int8_t PB3[] = {0, 2, 9, 2, 7, 4, END};
static const int8_t PB4[] = {12, 2, 9, 2, 7, 2, 4, 2, END};
static const int8_t PB5[] = {-5, 2, 0, 2, 2, 2, 0, 4, END};
static const int8_t PB6[] = {4, 2, 7, 2, 9, 2, 12, 4, END};
static const int8_t PB7[] = {2, 2, 4, 2, 7, 2, 4, 2, 2, 4, END};
static const int8_t PB8[] = {9, 1, 9, 1, 7, 2, 4, 2, 7, 4, END};
static const int8_t *const S_POP_B[] = {PB1, PB2, PB3, PB4, PB5, PB6, PB7, PB8};

/* minor: "do" here is the minor key's home (la in its relative major): b3 = 3, 4 = 5, 5 = 7, b6 = 8, b7 = 10 */
static const int8_t PM1[] = {0, 2, 3, 2, 5, 4, END};
static const int8_t PM2[] = {7, 2, 5, 2, 3, 2, 0, 2, END};
static const int8_t PM3[] = {0, 2, 3, 2, 7, 2, 5, 2, 3, 4, END};
static const int8_t PM4[] = {10, 2, 7, 2, 5, 2, 3, 4, END};
static const int8_t PM5[] = {3, 2, 2, 2, 0, 2, -2, 2, 0, 4, END};
static const int8_t PM6[] = {7, 2, 8, 2, 7, 2, 3, 4, END};
static const int8_t PM7[] = {0, 1, 0, 1, 3, 2, 5, 2, 3, 4, END};
static const int8_t PM8[] = {12, 2, 10, 2, 7, 4, END};
static const int8_t *const S_MINOR[] = {PM1, PM2, PM3, PM4, PM5, PM6, PM7, PM8};

static const int8_t PL1[] = {0, 2, 2, 2, 4, 2, 7, 2, 4, 2, 2, 4, END};
static const int8_t PL2[] = {9, 2, 7, 2, 4, 2, 2, 2, 0, 4, END};
static const int8_t PL3[] = {4, 1, 4, 1, 4, 2, 2, 2, 0, 2, 2, 4, END};
static const int8_t PL4[] = {7, 2, 9, 2, 12, 2, 9, 2, 7, 4, END};
static const int8_t PL5[] = {0, 2, 4, 2, 7, 2, 9, 2, 7, 2, 4, 4, END};
static const int8_t PL6[] = {2, 2, 4, 2, 2, 2, 0, 2, -3, 4, END};
static const int8_t PL7[] = {-5, 2, -3, 2, 0, 2, 2, 2, 4, 2, 2, 4, END};
static const int8_t PL8[] = {12, 2, 9, 2, 7, 2, 4, 2, 2, 2, 0, 4, END};
static const int8_t *const S_LONG[] = {PL1, PL2, PL3, PL4, PL5, PL6, PL7, PL8};

/* blues: 1, b3 = 3, 3 = 4, 4 = 5, b5 = 6, 5 = 7, b7 = 10 */
static const int8_t PX1[] = {7, 2, 10, 2, 7, 2, 5, 2, 3, 2, 0, 4, END};
static const int8_t PX2[] = {3, 1, 4, 1, 0, 4, END};
static const int8_t PX3[] = {0, 2, 3, 2, 5, 2, 6, 2, 7, 4, END};
static const int8_t PX4[] = {10, 2, 7, 2, 6, 2, 5, 2, 3, 2, 0, 4, END};
static const int8_t PX5[] = {12, 2, 10, 2, 7, 2, 10, 4, END};
static const int8_t PX6[] = {5, 2, 6, 2, 7, 2, 3, 1, 4, 1, 0, 4, END};
static const int8_t PX7[] = {0, 2, 0, 2, 3, 2, 0, 2, -2, 4, END};
static const int8_t PX8[] = {7, 1, 6, 1, 5, 2, 3, 2, 0, 4, END};
static const int8_t *const S_BLUES[] = {PX1, PX2, PX3, PX4, PX5, PX6, PX7, PX8};

/* jazz: enclosures, arpeggios, a bebop run */
static const int8_t PJ1[] = {2, 2, -1, 2, 0, 4, END};
static const int8_t PJ2[] = {5, 2, 3, 2, 4, 4, END};
static const int8_t PJ3[] = {9, 2, 6, 2, 7, 4, END};
static const int8_t PJ4[] = {0, 2, 4, 2, 7, 2, 11, 2, 12, 4, END};
static const int8_t PJ5[] = {7, 2, 6, 2, 5, 2, 4, 2, 2, 2, 0, 4, END};
static const int8_t PJ6[] = {2, 2, 5, 2, 9, 2, 7, 2, 5, 2, 4, 4, END};
static const int8_t PJ7[] = {12, 2, 11, 2, 9, 2, 7, 2, 4, 4, END};
static const int8_t PJ8[] = {4, 2, 5, 2, 6, 2, 7, 4, END};
static const int8_t *const S_JAZZ[] = {PJ1, PJ2, PJ3, PJ4, PJ5, PJ6, PJ7, PJ8};

/* guide tones over ii-V-I: a half note each, the chord's third or seventh */
static const int8_t PG1[] = {5, 4, 5, 4, 4, 8, END};     /* F F E  : 3 of Dm7, 7 of G7, 3 of Cmaj7 */
static const int8_t PG2[] = {0, 4, -1, 4, -1, 8, END};   /* C B B  : 7, 3, 7 */
static const int8_t PG3[] = {0, 4, 5, 4, 4, 8, END};     /* C F E  : 7, 7, 3 */
static const int8_t PG4[] = {5, 4, -1, 4, 0, 8, END};    /* F B C  : 3, 3, 1 */
static const int8_t *const S_GUIDE[] = {PG1, PG2, PG3, PG4};
static const int8_t ACC_251[] = {2, Q_M7, 7, Q_7, 0, Q_MAJ7, 0, Q_MAJ7, END};

/* ---------------------------------------------------------- progressions --- */
static const int8_t PR_POP1[] = {0, Q_MAJ, 7, Q_MAJ, 9, Q_MIN, 5, Q_MAJ, END};   /* I V vi IV */
static const int8_t PR_POP2[] = {9, Q_MIN, 5, Q_MAJ, 0, Q_MAJ, 7, Q_MAJ, END};   /* vi IV I V */
static const int8_t PR_POP3[] = {0, Q_MAJ, 9, Q_MIN, 5, Q_MAJ, 7, Q_MAJ, END};   /* I vi IV V */
static const int8_t PR_POP4[] = {0, Q_MAJ, 5, Q_MAJ, 9, Q_MIN, 7, Q_MAJ, END};   /* I IV vi V */
static const int8_t PR_POP5[] = {5, Q_MAJ, 0, Q_MAJ, 7, Q_MAJ, 9, Q_MIN, END};   /* IV I V vi */
static const int8_t PR_POP6[] = {0, Q_MAJ, 7, Q_MAJ, 5, Q_MAJ, 7, Q_MAJ, END};   /* I V IV V */
static const int8_t *const S_POPPROG[] = {PR_POP1, PR_POP2, PR_POP3, PR_POP4, PR_POP5, PR_POP6};

static const int8_t PR_BL1[] = {0, Q_7, 5, Q_7, 0, Q_7, 0, Q_7, END};
static const int8_t PR_BL2[] = {5, Q_7, 5, Q_7, 0, Q_7, 0, Q_7, END};
static const int8_t PR_BL3[] = {7, Q_7, 5, Q_7, 0, Q_7, 7, Q_7, END};
static const int8_t PR_BL4[] = {0, Q_7, 5, Q_7, 7, Q_7, 0, Q_7, END};
static const int8_t *const S_BLUESPROG[] = {PR_BL1, PR_BL2, PR_BL3, PR_BL4};

static const int8_t PR_J1[] = {2, Q_M7, 7, Q_7, 0, Q_MAJ7, 0, Q_MAJ7, END};    /* ii V I */
static const int8_t PR_J2[] = {4, Q_M7, 9, Q_M7, 2, Q_M7, 7, Q_7, END};        /* iii vi ii V */
static const int8_t PR_J3[] = {0, Q_MAJ7, 9, Q_M7, 2, Q_M7, 7, Q_7, END};      /* I vi ii V */
static const int8_t PR_J4[] = {2, Q_M7, 7, Q_7, 4, Q_M7, 9, Q_M7, END};        /* ii V iii vi */
static const int8_t PR_J5[] = {0, Q_MAJ7, 5, Q_MAJ7, 2, Q_M7, 7, Q_7, END};    /* I IV ii V */
static const int8_t *const S_JAZZPROG[] = {PR_J1, PR_J2, PR_J3, PR_J4, PR_J5};

/* --------------------------------------------------------------- lessons --- */
#define NOTE_L(c, n, g, cx, ln, fl, p) {c, n, g, L_NOTE, cx, ln, fl, p, N(p), 0, 0, 0}
#define PHR_L(c, n, g, cx, fl, s, acc) {c, n, g, L_PHRASE, cx, 0, fl, 0, 0, s, N(s), acc}
#define ROOT_L(c, n, g, cx, fl, p) {c, n, g, L_ROOTS, cx, 4, fl, p, NP(p), 0, 0, 0}
#define FIX_L(c, n, g, cx, fl, s) {c, n, g, L_ROOTS, cx, 4, (fl) | F_FIXED, 0, 0, s, N(s), 0}
#define CHD_L(c, n, g, cx, fl, p) {c, n, g, L_CHORD, cx, 0, fl, p, NP(p), 0, 0, 0}

static const lesson_t LESSONS[] = {
    /* 1 HOME KEY: one tone in a key */
    NOTE_L("1.1", "Do and sol", "You hear the key,\nthen 1 note: do or sol.\nPlay it back.", CX_MAJ, 1, 0, P_DO_SOL),
    NOTE_L("1.2", "Do mi sol", "The major chord:\ndo, mi and sol (1 3 5).", CX_MAJ, 1, 0, P_TRIAD),
    NOTE_L("1.3", "Adding la", "La (6) joins in.\nsol-mi-la: the oldest\nlittle tune in the world.", CX_MAJ, 1, 0, P_SML),
    NOTE_L("1.4", "Pentatonic", "Re (2) too: the pentatonic\nscale 1 2 3 5 6.\nThe basis of pop.", CX_MAJ, 1, 0, P_PENTA),
    NOTE_L("1.5", "Low sol and la", "Now below do as well:\nlow sol (5) and la (6).", CX_MAJ, 1, 0, P_PENTA_LOW),
    NOTE_L("1.6", "Fa and si", "The full major scale:\nfa (4) and si (7) too.\nThe half steps!", CX_MAJ, 1, 0, P_MAJOR),
    NOTE_L("1.7", "Any key", "A new key for each\nquestion. Do moves,\nthe roles stay.", CX_MAJ, 1, F_KEYS, P_MAJOR_WIDE),
    /* 2 MOTIFS: two to four tones */
    NOTE_L("2.1", "Do re mi", "Two notes in a row,\nby step: do re mi.", CX_MAJ, 2, F_STEP, P_DRM),
    NOTE_L("2.2", "2 notes penta", "Two notes from the\npentatonic scale.", CX_MAJ, 2, 0, P_PENTA),
    NOTE_L("2.3", "3 notes by step", "Three notes moving\nby step, in major.", CX_MAJ, 3, F_STEP, P_MAJOR),
    NOTE_L("2.4", "3 notes penta", "Three pentatonic notes,\nwith leaps too.", CX_MAJ, 3, 0, P_PENTA),
    NOTE_L("2.5", "4 notes penta", "Four notes. Sing them\nback in your head first.", CX_MAJ, 4, 0, P_PENTA_LOW),
    NOTE_L("2.6", "4 notes major", "Four notes in major,\nin changing keys.", CX_MAJ, 4, F_STEP | F_KEYS, P_MAJOR_WIDE),
    /* 3 POP HOOKS */
    PHR_L("3.1", "Hooks around do", "Short hooks with rhythm.\nThe notes count, the\nrhythm just comes along.", CX_MAJ, 0, S_POP_A, 0),
    PHR_L("3.2", "Hooks with leaps", "Hooks that leap,\nalso below do.", CX_MAJ, 0, S_POP_B, 0),
    PHR_L("3.3", "Minor hooks", "Minor: the same scale,\nbut home is now la.\nDarker, typical pop.", CX_MIN, 0, S_MINOR, 0),
    PHR_L("3.4", "Long hooks", "Longer hooks in\nchanging keys.", CX_MAJ, F_KEYS, S_LONG, 0),
    /* 4 BASS: the roots of chords */
    ROOT_L("4.1", "Bass: I and V", "You hear 4 chords.\nPlay the bass: the root\nof each chord (I or V).", CX_MAJ, 0, C_I_V),
    ROOT_L("4.2", "Bass: I IV V", "The three main chords\nof pop, rock and blues.", CX_MAJ, 0, C_I_IV_V),
    FIX_L("4.3", "The pop four", "I V vi IV and its\nfamily: thousands of songs.", CX_MAJ, 0, S_POPPROG),
    ROOT_L("4.4", "All chords", "Also ii, iii and vi:\nall the chords\nof the key.", CX_MAJ, 0, C_DIATONIC),
    FIX_L("4.5", "Pop four, any key", "The pop four in\nchanging keys.", CX_MAJ, F_KEYS, S_POPPROG),
    /* 5 CHORDS */
    CHD_L("5.1", "Play I IV V", "Play the chord back,\nin any position. Let go\nto check it.", CX_MAJ, 0, C_I_IV_V),
    CHD_L("5.2", "Play ii iii vi", "The minor chords\nof the key.", CX_MAJ, 0, C_MINORS),
    CHD_L("5.3", "All triads", "Major and minor mixed,\nwithin the key.", CX_MAJ, 0, C_DIATONIC),
    CHD_L("5.4", "On any note", "Major or minor on\nany note at all.", CX_MAJ, F_ANYROOT, C_MAJMIN),
    /* 6 BLUES */
    NOTE_L("6.1", "Minor penta", "1 b3 4 5 b7 over a\nblues groove. Hear the\ntension of b3 and b7.", CX_BLUES, 1, 0, P_MINPENTA),
    NOTE_L("6.2", "Blue note b5", "The blues scale:\nb5 joins in.", CX_BLUES, 1, 0, P_BLUES),
    PHR_L("6.3", "Blues licks", "Classic blues phrases.\nPlay them back.", CX_BLUES, 0, S_BLUES, 0),
    FIX_L("6.4", "Blues bass", "Roots of the\n12-bar blues:\nI7 IV7 V7.", CX_BLUES, 0, S_BLUESPROG),
    CHD_L("6.5", "7th chords", "The dominant seventh\nchord: 1 3 5 b7.\nPlay it back.", CX_BLUES, 0, C_BLUES7),
    /* 7 JAZZ */
    NOTE_L("7.1", "Chord tones", "1 3 5 7 of maj7,\nover a ii-V-I.", CX_JAZZ, 1, 0, P_CHORDTONES),
    NOTE_L("7.2", "Chromatic", "All 12 notes.\nEven the 'wrong' ones\nsound good in jazz.", CX_JAZZ, 1, 0, P_CHROMA),
    FIX_L("7.3", "ii-V-I bass", "Roots of jazz\nprogressions, a new key\nfor each question.", CX_JAZZ, F_KEYS, S_JAZZPROG),
    PHR_L("7.4", "Guide tones", "Third and seventh of\nDm7 G7 Cmaj7: the line\nthat carries the chords.", CX_JAZZ, 0, S_GUIDE, ACC_251),
    CHD_L("7.5", "7th chords", "maj7, m7 and 7.\nPlay them back.", CX_JAZZ, 0, C_JAZZ7),
    PHR_L("7.6", "Bebop", "Enclosures and runs\nfrom bebop.", CX_JAZZ, 0, S_JAZZ, 0),
    /* 8 FREE */
    {"8.1", "Free play", "Play what you like. The\nscreen shows note,\ninterval and chord.", L_FREE, CX_MAJ, 0, 0, 0, 0, 0, 0, 0},
};
#define NLESSONS N(LESSONS)

/* ----------------------------------------------------------- theory pages --- */
static const int8_t D_WHITE[] = {0, 2, 4, 5, 7, 9, 11, 12, END};
static const int8_t D_C[] = {0, 12, -12, END};
static const int8_t D_PENTA[] = {0, 2, 4, 7, 9, 12, END};
static const int8_t D_TRIAD[] = {0, 4, 7, END};
static const int8_t D_SML[] = {7, 4, 9, 7, 4, END};
static const int8_t D_HALF[] = {4, 5, 11, 12, END};
static const int8_t D_MINOR[] = {-3, -1, 0, 2, 4, 5, 7, 9, END};
static const int8_t D_AM[] = {-3, 0, 4, END};
static const int8_t D_G7[] = {-5, -1, 2, 5, END};
static const int8_t D_CHORDS[] = {0, 4, 7, 2, 5, 9, 4, 7, 11, 5, 9, 12, END};
static const int8_t D_POP4[] = {0, 7, 9, 5, END};
static const int8_t D_INV[] = {4, 7, 12, END};
static const int8_t D_MINPENTA[] = {0, 3, 5, 7, 10, 12, END};
static const int8_t D_BLUES[] = {0, 3, 5, 6, 7, 10, 12, END};
static const int8_t D_C7[] = {0, 4, 7, 10, END};
static const int8_t D_CMAJ7[] = {0, 4, 7, 11, END};
static const int8_t D_DM7[] = {2, 5, 9, 12, END};
static const int8_t D_GUIDE[] = {5, 12, 5, 11, 4, 11, END};
static const int8_t D_ENCL[] = {2, -1, 0, END};

static const page_t PG_U1[] = {
    {"Relative pitch", "You do not learn to\nremember each note, but its\nROLE: how it sounds against\n'home' (do). So you know a\nmelody in any key. This is\nhow most pop and jazz\nplayers learn too.", D_C, 0},
    {"The keyboard", "White keys:\nC D E F G A B, over and\nover. C sits just left of\nthe group of two\nblack keys.\nPLAY: the C's on the FM-1.", D_C, 0},
    {"Do re mi = 1 2 3", "do re mi fa sol la si do\ndo = 1   re = 2   mi = 3\nfa = 4   sol = 5   la = 6\nsi = 7   and do again.\nIn C major: the white\nkeys C D E F G A B C.", D_WHITE, 0},
    {"Half and whole steps", "A half step is the very\nnext key, white or black.\nMajor: whole whole HALF\nwhole whole whole HALF.\nThe half steps are\nmi-fa and si-do.", D_HALF, 0},
    {"Pentatonic", "Leave out fa and si:\n1 2 3 5 6 (do re mi sol\nla). No half steps, so\nit all sounds good\ntogether. Most pop hooks\nand folk songs fit in it.", D_PENTA, 0},
    {"Sol-mi-la", "Children all over the\nworld first sing\nsol-mi and sol-mi-la.\nThat is why the course\nstarts with do, sol, mi\nand la.", D_SML, 0},
    {"How to practise", "1. Listen to the key\n   (the cadence).\n2. Sing the note in your\n   head, feel where it\n   wants to go: 'home'.\n3. Find it on the keys.\nAfter a right answer you\nhear it move to do.", 0, 0},
};
static const page_t PG_U2[] = {
    {"Melody", "A melody is a row of notes\nwith a direction: up, down\nor the same. Step = the\nnext note of the scale.\nLeap = further. Listen for\nthe direction first, then\nfor the role.", 0, 0},
    {"Remembering", "Sing the motif in your\nhead before you play.\nStart with the first note:\nwhat is its role?\nThe rest follows step by\nstep. PLAY repeats it, as\noften as you like.", 0, 0},
};
static const page_t PG_U3[] = {
    {"Hooks", "A hook is a short tune\nthat sticks. Often it is\npentatonic and repeats.\nLearn songs you know the\nsame way: a short piece,\nlisten, play it back.", D_PENTA, 0},
    {"Minor", "The same white keys, but\n'home' is A (la):\nA B C D E F G = A minor.\nIn the lessons, home in\nminor is simply 1.\nMinor: a minor third, b3.", D_MINOR, 0},
    {"Rhythm", "The FM-1 checks the notes,\nnot the rhythm. Do play\nalong in rhythm: that way\nyou learn the whole\nphrase, as you would\nsing it.", 0, 0},
};
static const page_t PG_U4[] = {
    {"Chords", "A chord = every other note\nof the scale, stacked up\n(in thirds).\nOn do: C E G = C major.", D_TRIAD, 1},
    {"Chords in C", "Every note has its chord:\nI  ii iii IV V  vi\nC  Dm Em  F  G  Am\nCapital = major,\nsmall = minor.\nPLAY: C Dm Em F.", D_CHORDS, 0},
    {"The pop four", "I V vi IV: in C that is\nC G Am F. Change the order\nand you have hundreds of\nhits. Learn to hear the\nbass, and you can find the\nchords of almost any\npop song.", D_POP4, 0},
    {"The bass", "The bass mostly plays the\nroot: the name of the\nchord. Listen for the\nlowest note and find it.", 0, 0},
};
static const page_t PG_U5[] = {
    {"Major chord", "Root + 4 half steps\n(a major third) + 3 half\nsteps (a minor third).\nC E G. Sounds open,\nhappy.", D_TRIAD, 1},
    {"Minor chord", "Root + 3 + 4.\nA C E = Am.\nSounds darker.\nThe only difference is\nthe middle note.", D_AM, 1},
    {"Inversions", "The same notes in another\norder: E G C is C too.\nAny position counts, and\nso does one note at a\ntime. Let go of all keys\nto check it.", D_INV, 1},
};
static const page_t PG_U6[] = {
    {"The blues", "12 bars:\nI  I  I  I\nIV IV I  I\nV  IV I  V\nIn C: C7 F7 G7.\nThe basis of rock, soul,\nfunk and jazz.", 0, 0},
    {"Minor pentatonic", "1 b3 4 5 b7\nIn C: C Eb F G Bb.\nThe scale of almost every\nguitar solo, over a major\nchord too.", D_MINPENTA, 0},
    {"Blue note", "Add b5 (Gb in C):\nthe blues scale.\nb3 and b5 like to slide\nto 3 and 5.", D_BLUES, 0},
    {"Seventh chord", "Major + a minor seventh:\nC E G Bb = C7.\nIn the blues every chord\nis a 7th chord.", D_C7, 1},
};
static const page_t PG_U7[] = {
    {"Sevenths", "Jazz stacks further:\nCmaj7 = C E G B\nDm7   = D F A C\nG7    = G B D F\nPLAY: Cmaj7.", D_CMAJ7, 1},
    {"ii - V - I", "Dm7 G7 Cmaj7: the basic\nmove of jazz.\nThe bass leaps up a\nfourth each time\n(or down a fifth).", D_DM7, 1},
    {"Guide tones", "The third and the seventh\nmake the chord.\nDm7 G7 Cmaj7:\nF+C, F+B, E+B. They move\nby half steps: that is\nwhy jazz sounds smooth.", D_GUIDE, 0},
    {"Approach notes", "You can 'enclose' a chord\ntone: from above and from\nbelow, chromatically.\nD B C circles C.\nTypical bebop.", D_ENCL, 0},
    {"Finding chords", "Tip: in FREE PLAY the\nscreen shows which chord\nyou are holding. Handy\nfor working out a song.", D_G7, 1},
};
static const page_t PG_U8[] = {
    {"Free play", "The screen shows the note,\nthe interval between 2\nnotes and the name of the\nchord. OCT- and OCT+\nshift. Work out songs you\nknow: the melody first,\nthen the bass.", 0, 0},
};

static const unit_t UNITS[] = {
    {"HOME KEY", 0, 7, PG_U1, N(PG_U1)},
    {"MOTIFS", 7, 6, PG_U2, N(PG_U2)},
    {"POP HOOKS", 13, 4, PG_U3, N(PG_U3)},
    {"BASS", 17, 5, PG_U4, N(PG_U4)},
    {"CHORDS", 22, 4, PG_U5, N(PG_U5)},
    {"BLUES", 26, 5, PG_U6, N(PG_U6)},
    {"JAZZ", 31, 6, PG_U7, N(PG_U7)},
    {"FREE", 37, 1, PG_U8, N(PG_U8)},
};
#define NUNITS N(UNITS)
