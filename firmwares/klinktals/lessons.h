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
    /* 1 THUIS: one tone in a key */
    NOTE_L("1.1", "Do en sol", "Je hoort de toonsoort,\ndan 1 toon: do of sol.\nSpeel hem na.", CX_MAJ, 1, 0, P_DO_SOL),
    NOTE_L("1.2", "Do mi sol", "Het majeurakkoord:\ndo, mi en sol (1 3 5).", CX_MAJ, 1, 0, P_TRIAD),
    NOTE_L("1.3", "Erbij: la", "La (6) komt erbij.\nsol-mi-la: het oudste\nmotiefje ter wereld.", CX_MAJ, 1, 0, P_SML),
    NOTE_L("1.4", "Pentatonisch", "Re (2) erbij: de pentatonische\ntoonladder 1 2 3 5 6.\nDe basis van pop.", CX_MAJ, 1, 0, P_PENTA),
    NOTE_L("1.5", "Lage sol en la", "Nu ook onder do:\nlage sol (5) en la (6).", CX_MAJ, 1, 0, P_PENTA_LOW),
    NOTE_L("1.6", "Fa en si", "De volledige majeurladder:\nfa (4) en si (7) erbij.\nDe halve tonen!", CX_MAJ, 1, 0, P_MAJOR),
    NOTE_L("1.7", "Elke toonsoort", "Elke vraag een nieuwe\ntoonsoort. Do verschuift,\nde rollen blijven.", CX_MAJ, 1, F_KEYS, P_MAJOR_WIDE),
    /* 2 MOTIEFJES: two to four tones */
    NOTE_L("2.1", "Do re mi", "Twee tonen na elkaar,\nmet stapjes: do re mi.", CX_MAJ, 2, F_STEP, P_DRM),
    NOTE_L("2.2", "2 tonen penta", "Twee tonen uit de\npentatonische ladder.", CX_MAJ, 2, 0, P_PENTA),
    NOTE_L("2.3", "3 tonen stappen", "Drie tonen die stapsgewijs\nbewegen in majeur.", CX_MAJ, 3, F_STEP, P_MAJOR),
    NOTE_L("2.4", "3 tonen penta", "Drie tonen pentatonisch,\nook met sprongen.", CX_MAJ, 3, 0, P_PENTA),
    NOTE_L("2.5", "4 tonen penta", "Vier tonen. Zing ze eerst\nin je hoofd terug.", CX_MAJ, 4, 0, P_PENTA_LOW),
    NOTE_L("2.6", "4 tonen majeur", "Vier tonen in majeur,\nin wisselende toonsoorten.", CX_MAJ, 4, F_STEP | F_KEYS, P_MAJOR_WIDE),
    /* 3 POP HOOKS */
    PHR_L("3.1", "Hooks rond do", "Korte hooks met ritme.\nDe tonen tellen, het\nritme speel je gewoon mee.", CX_MAJ, 0, S_POP_A, 0),
    PHR_L("3.2", "Hooks met sprongen", "Hooks die springen,\nook onder do.", CX_MAJ, 0, S_POP_B, 0),
    PHR_L("3.3", "Mineur hooks", "Mineur: dezelfde ladder,\nmaar thuis is nu la.\nDonkerder, typisch pop.", CX_MIN, 0, S_MINOR, 0),
    PHR_L("3.4", "Lange hooks", "Langere hooks in\nwisselende toonsoorten.", CX_MAJ, F_KEYS, S_LONG, 0),
    /* 4 BAS: the roots of chords */
    ROOT_L("4.1", "Bas: I en V", "Je hoort 4 akkoorden.\nSpeel de bas: de grondtoon\nvan elk akkoord (I of V).", CX_MAJ, 0, C_I_V),
    ROOT_L("4.2", "Bas: I IV V", "De drie hoofdakkoorden\nvan pop, rock en blues.", CX_MAJ, 0, C_I_IV_V),
    FIX_L("4.3", "De popvier", "I V vi IV en zijn\nfamilie: duizenden songs.", CX_MAJ, 0, S_POPPROG),
    ROOT_L("4.4", "Alle akkoorden", "Ook ii, iii en vi:\nalle akkoorden van\nde toonsoort.", CX_MAJ, 0, C_DIATONIC),
    FIX_L("4.5", "Popvier, elke key", "De popvier in\nwisselende toonsoorten.", CX_MAJ, F_KEYS, S_POPPROG),
    /* 5 AKKOORDEN SPELEN */
    CHD_L("5.1", "I IV V spelen", "Speel het akkoord na,\nin elke ligging. Laat los\nom te controleren.", CX_MAJ, 0, C_I_IV_V),
    CHD_L("5.2", "ii iii vi spelen", "De mineurakkoorden\nvan de toonsoort.", CX_MAJ, 0, C_MINORS),
    CHD_L("5.3", "Alle drieklanken", "Majeur en mineur door\nelkaar, in de toonsoort.", CX_MAJ, 0, C_DIATONIC),
    CHD_L("5.4", "Op elke toon", "Majeur of mineur op\neen willekeurige toon.", CX_MAJ, F_ANYROOT, C_MAJMIN),
    /* 6 BLUES */
    NOTE_L("6.1", "Mineur penta", "1 b3 4 5 b7 boven een\nbluesgroove. Hoor de\nspanning van b3 en b7.", CX_BLUES, 1, 0, P_MINPENTA),
    NOTE_L("6.2", "Blue note b5", "De bluestoonladder:\nb5 erbij.", CX_BLUES, 1, 0, P_BLUES),
    PHR_L("6.3", "Blues licks", "Klassieke bluesfrasen.\nSpeel ze na.", CX_BLUES, 0, S_BLUES, 0),
    FIX_L("6.4", "Bluesbas", "Grondtonen van de\n12-maten blues:\nI7 IV7 V7.", CX_BLUES, 0, S_BLUESPROG),
    CHD_L("6.5", "7-akkoorden", "Het dominant septiem-\nakkoord: 1 3 5 b7.\nSpeel het na.", CX_BLUES, 0, C_BLUES7),
    /* 7 JAZZ */
    NOTE_L("7.1", "Akkoordtonen", "1 3 5 7 van maj7,\nboven een ii-V-I.", CX_JAZZ, 1, 0, P_CHORDTONES),
    NOTE_L("7.2", "Chromatisch", "Alle 12 tonen.\nOok de 'verkeerde'\nklinken in jazz.", CX_JAZZ, 1, 0, P_CHROMA),
    FIX_L("7.3", "ii-V-I bas", "Grondtonen van jazz-\nreeksen, elke vraag\neen andere toonsoort.", CX_JAZZ, F_KEYS, S_JAZZPROG),
    PHR_L("7.4", "Gidstonen", "Terts en septiem van\nDm7 G7 Cmaj7: de lijn\ndie de akkoorden draagt.", CX_JAZZ, 0, S_GUIDE, ACC_251),
    CHD_L("7.5", "7-akkoorden", "maj7, m7 en 7.\nSpeel ze na.", CX_JAZZ, 0, C_JAZZ7),
    PHR_L("7.6", "Bebop", "Omspelingen en loopjes\nuit de bebop.", CX_JAZZ, 0, S_JAZZ, 0),
    /* 8 VRIJ */
    {"8.1", "Vrij spelen", "Speel wat je wil. Het\nscherm toont noot,\ninterval en akkoord.", L_FREE, CX_MAJ, 0, 0, 0, 0, 0, 0, 0},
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
    {"Relatief gehoor", "Je leert niet elke toon\nonthouden, maar zijn ROL:\nhoe hij klinkt tegenover\n'thuis' (do). Zo herken\nje melodieen in elke\ntoonsoort. Zo leren ook\nde meeste pop- en\njazzmuzikanten.", D_C, 0},
    {"Het klavier", "Witte toetsen:\nC D E F G A B, steeds\nopnieuw. C ligt net links\nvan de groep van twee\nzwarte toetsen.\nPLAY: de C's op de FM-1.", D_C, 0},
    {"Do re mi = 1 2 3", "do re mi fa sol la si do\ndo = 1   re = 2   mi = 3\nfa = 4   sol = 5   la = 6\nsi = 7   en weer do.\nIn C majeur: de witte\ntoetsen C D E F G A B C.", D_WHITE, 0},
    {"Halve en hele tonen", "Een halve toon is de\nvolgende toets, wit of\nzwart. Majeur: heel heel\nHALF heel heel heel HALF.\nDe halve tonen zitten\ntussen mi-fa en si-do.", D_HALF, 0},
    {"Pentatonisch", "Laat fa en si weg:\n1 2 3 5 6 (do re mi sol\nla). Geen halve tonen,\ndus klinkt alles samen.\nDe meeste pophooks en\nfolkliedjes passen erin.", D_PENTA, 0},
    {"Sol-mi-la", "Kinderen over de hele\nwereld zingen eerst\nsol-mi en sol-mi-la.\nDaarom begint de cursus\nmet do, sol, mi en la.", D_SML, 0},
    {"Zo oefen je", "1. Luister naar de\n   toonsoort (cadens).\n2. Zing de toon in je\n   hoofd, voel naar waar\n   hij 'thuis' wil.\n3. Zoek hem op de toetsen.\nNa een juist antwoord hoor\nje hem naar do lopen.", 0, 0},
};
static const page_t PG_U2[] = {
    {"Melodie", "Een melodie is een rij\ntonen met een richting:\nomhoog, omlaag of gelijk.\nStap = naastliggende toon\nin de ladder. Sprong =\ngroter. Let eerst op de\nrichting, dan op de rol.", 0, 0},
    {"Onthouden", "Zing het motief na in je\nhoofd voor je speelt.\nBegin bij de eerste toon:\nwelke rol heeft die?\nDe rest volgt per stap.\nPLAY speelt opnieuw,\nzo vaak je wil.", 0, 0},
};
static const page_t PG_U3[] = {
    {"Hooks", "Een hook is een kort\nmelodietje dat blijft\nhangen. Vaak pentatonisch,\nmet herhaling. Leer\nliedjes die je kent op\ndezelfde manier: kort\nstuk, luisteren, naspelen.", D_PENTA, 0},
    {"Mineur", "Zelfde witte toetsen,\nmaar 'thuis' is A (la):\nA B C D E F G = A mineur.\nIn de lessen noemen we\nmineur-thuis gewoon 1.\nMineur: kleine terts b3.", D_MINOR, 0},
    {"Ritme", "Het toestel controleert\nde tonen, niet het ritme.\nMaar speel toch mee in\nhet ritme: zo leer je de\nhele frase, zoals je ze\nzingt.", 0, 0},
};
static const page_t PG_U4[] = {
    {"Akkoorden", "Een akkoord = tonen om de\nandere uit de ladder\nopgestapeld (tertsen).\nOp do: C E G = C majeur.", D_TRIAD, 1},
    {"Akkoorden in C", "Elke toon heeft zijn\nakkoord: I ii iii IV V vi\nC  Dm Em  F  G  Am\nHoofdletter = majeur,\nklein = mineur.\nPLAY: C Dm Em F.", D_CHORDS, 0},
    {"De popvier", "I V vi IV: in C is dat\nC G Am F. Draai de volg-\norde en je hebt honderden\nhits. Leer de bas te horen\nen je kan de akkoorden\nvan bijna elk popnummer\nvinden.", D_POP4, 0},
    {"De bas", "De bas speelt meestal\nde grondtoon: de naam\nvan het akkoord.\nLuister naar de laagste\ntoon en zoek hem.", 0, 0},
};
static const page_t PG_U5[] = {
    {"Majeur akkoord", "Grondtoon + 4 halve tonen\n(grote terts) + 3 halve\ntonen (kleine terts).\nC E G. Klinkt open,\nvrolijk.", D_TRIAD, 1},
    {"Mineur akkoord", "Grondtoon + 3 + 4.\nA C E = Am.\nKlinkt donkerder.\nHet verschil zit enkel\nin de middelste toon.", D_AM, 1},
    {"Omkeringen", "Dezelfde tonen in een\nandere volgorde: E G C\nis ook C. Elke ligging\ntelt, ook gebroken\nspelen. Laat alle toetsen\nlos om te controleren.", D_INV, 1},
};
static const page_t PG_U6[] = {
    {"De blues", "12 maten:\nI  I  I  I\nIV IV I  I\nV  IV I  V\nIn C: C7 F7 G7.\nBasis van rock, soul,\nfunk en jazz.", 0, 0},
    {"Mineur pentatonisch", "1 b3 4 5 b7\nIn C: C Eb F G Bb.\nDe toonladder van bijna\nelke gitaarsolo, ook\nboven een majeurakkoord.", D_MINPENTA, 0},
    {"Blue note", "Voeg b5 toe (Gb in C):\nde bluestoonladder.\nb3 en b5 schuiven graag\nnaar 3 en 5.", D_BLUES, 0},
    {"Septiemakkoord", "Majeur + kleine septiem:\nC E G Bb = C7.\nIn de blues is elk\nakkoord een 7-akkoord.", D_C7, 1},
};
static const page_t PG_U7[] = {
    {"Septiemen", "Jazz stapelt verder:\nCmaj7 = C E G B\nDm7   = D F A C\nG7    = G B D F\nPLAY: Cmaj7.", D_CMAJ7, 1},
    {"ii - V - I", "Dm7 G7 Cmaj7: de\nbasisbeweging van jazz.\nDe bas springt telkens\neen kwart omhoog\n(of kwint omlaag).", D_DM7, 1},
    {"Gidstonen", "De terts en septiem\nbepalen het akkoord.\nDm7 G7 Cmaj7:\nF+C, F+B, E+B. Ze bewegen\nmet halve tonen: zo\nklinkt jazz soepel.", D_GUIDE, 0},
    {"Naderingstonen", "Een akkoordtoon kan je\n'omspelen': van boven en\nvan onder, chromatisch.\nD B C omcirkelt C.\nTypisch bebop.", D_ENCL, 0},
    {"Akkoorden zoeken", "Tip: in VRIJ spelen toont\nhet scherm welk akkoord\nje vasthoudt. Handig om\neen liedje uit te\nzoeken.", D_G7, 1},
};
static const page_t PG_U8[] = {
    {"Vrij spelen", "Het scherm toont de\nnoot, het interval\ntussen 2 tonen en de\nnaam van het akkoord.\nOCT- en OCT+ schuiven.\nZoek liedjes uit die je\nkent: eerst de melodie,\ndan de bas.", 0, 0},
};

static const unit_t UNITS[] = {
    {"THUIS", 0, 7, PG_U1, N(PG_U1)},
    {"MOTIEFJES", 7, 6, PG_U2, N(PG_U2)},
    {"POP HOOKS", 13, 4, PG_U3, N(PG_U3)},
    {"BAS", 17, 5, PG_U4, N(PG_U4)},
    {"AKKOORDEN", 22, 4, PG_U5, N(PG_U5)},
    {"BLUES", 26, 5, PG_U6, N(PG_U6)},
    {"JAZZ", 31, 6, PG_U7, N(PG_U7)},
    {"VRIJ", 37, 1, PG_U8, N(PG_U8)},
};
#define NUNITS N(UNITS)
