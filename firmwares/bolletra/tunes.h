/* SPDX-License-Identifier: MPL-2.0 */
/* The music, written out. A piece is a few tracks; a track is an instrument and a line of text:
 *   NOTE.LEN      c4.2  eb5.1  f#3.8   a note, LEN units long (a piece says how many units a beat has)
 *   A+B+C.LEN     a chord        -.LEN   a rest        ! or , after the note: loud, soft (c5!.2)
 * On the drum track a note is one letter: see drum() in band.h.
 * Everything is written in C (major or minor); the player's key moves it. A looping piece's tracks each go round on their
 * own, so they need not be equally long. "from": the track joins when the tension (0..100) is there. */

enum { I_L, I_H, I_B,                    /* the style's own lead, harmony and bass (STYLES in band.h) */
       I_DRUM, I_ACC, I_ACCH, I_TUBA, I_BRASS, I_BONE, I_TREM, I_PAD, I_PIZ, I_GLOCK, I_WHIS, I_GTR, I_CHOIR, I_CHIME, I_LOW,
       I_SLIDE, I_BUB, I_REF, I_BOING, I_HORN, I_WOOD, I_TICK, I_KNOCK, I_GLASS, I_TIMP, I_OOH, NINST };

typedef struct { uint8_t inst, from; const char *s; } track_t;
#define NTRACK 7u
typedef struct {
    uint8_t bpm, unit, times;            /* units a beat; how often it plays, 0: until something else begins */
    track_t t[NTRACK];
} piece_t;

/* ------------------------------------------------- between the throws --- */
/* the fairground: a waltz, eighths, six to a bar */
#define WZ(a) "-.2 " a ".2 " a ".2 "
#define WC WZ("e4+g4")
#define WG WZ("f4+g4")
#define WF WZ("f4+a4")
static const piece_t IDLE_FAIR = {168, 2, 0, {
    {I_ACC, 0, "e5.2 g5.1 f5.1 e5.2 c5.4 g4.2 d5.2 f5.1 e5.1 d5.2 b4.4 g4.2 "
               "f5.2 a5.1 g5.1 f5.2 d5.2 b4.2 g4.2 e5.2 d5.1 e5.1 f5.1 f#5.1 g5.4 g4.2 "
               "c5.2 e5.2 g5.2 bb5.4 g5.2 a5.2 g5.1 a5.1 f5.2 c5.4 d5.1 e5.1 "
               "f5.2 ab5.1 g5.1 f5.2 e5.2 g5.2 c5.2 d5.2 e5.1 d5.1 b4.2 c5.4 g4.2"},
    {I_ACCH, 0, WC WC WG WG WG WG WC WC WC WZ("e4+bb4") WF WF WZ("f4+ab4") WC WG WC},
    {I_TUBA, 0, "c3.2 -.4 g2.2 -.4 g2.2 -.4 d3.2 -.4 g2.2 -.4 b2.2 -.4 c3.2 -.4 g2.2 -.4 "
                "c3.2 -.4 bb2.2 -.4 a2.2 -.4 f2.2 -.4 f2.2 -.4 g2.2 -.4 g2.2 -.4 c3.2 -.4"},
    {I_DRUM, 0, "k,.2 h,.2 h,.2"}}};
/* the western: a horse at a trot, somebody whistling; sixteenths */
#define ST4(a) "-.4 " a ".3 -.1 -.4 " a ".2 " a ",.2 "
static const piece_t IDLE_WEST = {104, 4, 0, {
    {I_WHIS, 0, "c5.6 eb5.2 g5.8 f5.3 eb5.1 d5.4 c5.8 d5.6 f5.2 bb5.8 g5.12 -.4 "
                "ab5.6 g5.2 eb5.8 g5.3 f5.1 eb5.4 bb4.8 d5.4 eb5.4 f5.4 d5.4 c5.12 -.4"},
    {I_GTR, 0, ST4("eb4+g4") ST4("eb4+g4") ST4("d4+f4") ST4("eb4+g4") ST4("eb4+ab4") ST4("eb4+g4") ST4("d4+f4") ST4("eb4+g4")},
    {I_GTR, 0, "c3.4 -.4 g2.4 -.4 c3.4 -.4 g2.4 -.4 bb2.4 -.4 f2.4 -.4 c3.4 -.4 g2.4 -.4 "
               "ab2.4 -.4 eb3.4 -.4 eb3.4 -.4 bb2.4 -.4 bb2.4 -.4 g2.4 -.4 c3.4 -.4 g2.4 -.4"},
    {I_DRUM, 0, "w,.2 t,.1 t,.1"}}};
/* the cinema: the valley in the morning */
#define AR(a, b, c) a ".2 " b ".2 " c ".2 " b ".2 " a ".2 " b ".2 " c ".2 " b ".2 "
static const piece_t IDLE_FILM = {84, 4, 0, {
    {I_PAD, 0, "c4+e4+g4.16 b3+d4+g4.16 c4+e4+a4.16 c4+f4+a4.16 c4+e4+g4.16 b3+e4+g4.16 c4+f4+ab4.16 c4+e4+g4.16"},
    {I_LOW, 0, "c3.16 b2.16 a2.16 f2.16 c3.16 e2.16 f2.16 c3.16"},
    {I_GLOCK, 0, AR("c5", "e5", "g5") AR("b4", "d5", "g5") AR("c5", "e5", "a5") AR("c5", "f5", "a5")
                 AR("c5", "e5", "g5") AR("b4", "e5", "g5") AR("c5", "f5", "ab5") AR("c5", "e5", "g5")},
    {I_BRASS, 0, "-.128 e4,.12 g4,.4 d4,.16 e4,.6 d4,.2 c4,.8 a4,.16 g4,.12 c5,.4 b4,.8 g4,.8 ab4,.8 f4,.8 g4,.16"}}};

/* ------------------------------------------------------- 1: taking aim --- */
/* on tiptoe */
static const piece_t AIM_FAIR = {100, 4, 0, {
    {I_PIZ, 0, "c3.4 g3.4 f#3.4 g3.4 c3.4 g3.4 ab3.4 g3.4"},
    {I_DRUM, 0, "t,.4 -.4"},
    {I_ACC, 18, "-.16 eb5,.1 -.1 d5,.1 -.1 c5,.1 -.1 b4,.1 -.9"},
    {I_TREM, 38, "g4+ab4.32"},
    {I_DRUM, 55, "-.2 s,.1 s,.1 -.4"},
    {I_TUBA, 65, "g2.2 -.6"},
    {I_TREM, 80, "b4+d5+f5.16 b4+eb5+f#5.16"}}};
/* the duel */
static const piece_t AIM_WEST = {76, 4, 0, {
    {I_TREM, 0, "g4!.64"},
    {I_GTR, 0, "c3.6 g3.2 ab3.8 -.16 c3.6 g3.2 f#3.8 -.16"},
    {I_WHIS, 15, "-.18 g5.2 ab5.2 g5.10 -.18 g5.2 b5.2 c6.10"},
    {I_DRUM, 30, "t,.4"},
    {I_CHIME, 45, "c4.32"},
    {I_DRUM, 60, "k,.2 k,.6"},
    {I_TREM, 80, "ab4+b4+d5.32"}}};
/* the film: a heart, a drone, and it closes in */
static const piece_t AIM_FILM = {84, 4, 0, {
    {I_DRUM, 0, "k,.2 k,.6"},
    {I_LOW, 0, "c3+g3.64"},
    {I_PIZ, 18, "c4.1 c4,.1 eb4.1 c4,.1 c4.1 c4,.1 d4.1 c4,.1 c4.1 c4,.1 eb4.1 c4,.1 ab4.1 g4,.1 f#4.1 g4,.1"},
    {I_TREM, 35, "g4+ab4.32 g4+a4.32"},
    {I_TIMP, 50, "g2.6 g2,.1 g2,.1 g2.8"},
    {I_CHOIR, 65, "c4+g4.16 c4+ab4.16 b3+g4.16 d4+f4.16"},
    {I_TREM, 82, "b4+d5+ab5.16"}}};

/* --------------------------------------------- 2: the ball on its way --- */
/* (under the roll's own sound in band.h: the drum roll, the rise, the ball) */
static const piece_t ROLL_FAIR = {112, 4, 0, {
    {I_PIZ, 0, "g3.1 -.1 g3.1 ab3.1 g3.1 -.1 f#3.1 g3.1"},
    {I_TUBA, 0, "g2.2 -.2"},
    {I_ACC, 45, "g4.1 ab4.1 a4.1 bb4.1 b4.1 bb4.1 a4.1 ab4.1"},
    {I_DRUM, 70, "k.2 t.2"}}};
static const piece_t ROLL_WEST = {116, 4, 0, {
    {I_GTR, 0, "g2.2 g2,.1 g2,.1"},
    {I_DRUM, 0, "w.2 t,.1 t,.1"},
    {I_GTR, 40, "g4.2 ab4.2 b4.2 ab4.2"},
    {I_BRASS, 70, "g4+b4.3 g4+b4.1 ab4+d5.4"}}};
static const piece_t ROLL_FILM = {120, 4, 0, {
    {I_PIZ, 0, "g3.1 g3,.1 ab3.1 g3,.1 b3.1 g3,.1 ab3.1 g3,.1"},
    {I_TIMP, 0, "g2.3 g2,.1 g2.2 g2,.2"},
    {I_CHOIR, 35, "g4+b4.8 ab4+d5.8"},
    {I_BRASS, 65, "g3+d4.2 -.2 g3+d4.1 g3+d4.1 ab3+f4.2"}}};

/* ----------------------------------------------- 3: a beautiful throw --- */
static const piece_t WOW1 = {132, 4, 1, {
    {I_L, 0, "g4.1 g4.1 g4.2 c5!.3 c5.1 e5.2 c5.2 g5.2 a5.1 b5.1 c6!.8"},
    {I_H, 0, "-.4 c4+e4.4 e4+g4.4 d4+f4+g4.4 e4+g4+c5!.8"},
    {I_B, 0, "-.4 c3.4 a2.4 g2.4 c3.2 g2.2 c3!.4"},
    {I_DRUM, 0, "r.4 k!.2 a.2 k.4 r.4 c!.2 y.2 k.2 -.2 -.24"}}};
static const piece_t WOW2 = {126, 4, 1, {
    {I_L, 0, "c5.2 c5.1 c5.1 eb5!.4 d5.2 f5.2 g5!.10"},
    {I_H, 0, "ab3+c4+eb4.8 bb3+d4+f4.4 c4+e4+g4!.10"},
    {I_B, 0, "ab2.8 bb2.4 c3!.10"},
    {I_GLOCK, 0, "-.12 c6.1 e6.1 g6.1 c7.1 g6.1 e6.1 c6.1 g6.3"},
    {I_DRUM, 0, "c!.2 a.2 s.1 s.1 k.2 k.2 r.2 c!.2 y.2 k.2 k.2 -.28"}}};
static const piece_t WOW3 = {138, 4, 1, {
    {I_L, 0, "e5.1 f5.1 e5.1 d5.1 c5.2 g4.2 a4.1 b4.1 c5.1 d5.1 e5.2 g5.2 c6!.2 -.2 c6!.4"},
    {I_H, 0, "-.2 e4+g4.2 -.2 e4+g4.2 -.2 f4+a4.2 -.2 f4+g4.2 e4+g4+c5!.2 -.2 e4+g4+c5!.4"},
    {I_B, 0, "c3.2 -.2 g2.2 -.2 f2.2 -.2 g2.2 -.2 c3.2 -.2 c3!.4"},
    {I_DRUM, 0, "k.2 a.2 k.2 s.2 k.2 s.2 s.1 s.1 s.1 s.1 c!.2 y.2 c!.4 -.24"}}};

/* ---------------------------------------------------- 4: just not --- */
static const piece_t OOH1 = {92, 4, 1, {
    {I_L, 0, "-.4 e5.3 d5.1 c5.2 b4.2 c5,.6"},
    {I_H, 0, "-.4 c4+g4.4 f4+ab4.4 e4+g4,.6"},
    {I_B, 0, "-.4 c3.4 f2.4 c3,.6"},
    {I_DRUM, 0, "o.8 b,.16"}}};
static const piece_t OOH2 = {92, 4, 1, {
    {I_L, 0, "-.4 g4.2 a4.2 c5.2 eb5.2 d5.2 c5,.6"},
    {I_H, 0, "-.4 c4+e4.4 c4+f4+ab4.4 b3+f4.2 c4+e4,.6"},
    {I_B, 0, "-.4 c3.4 f2.4 g2.2 c3,.6"},
    {I_DRUM, 0, "o.8 b,.18"}}};
static const piece_t OOH3 = {100, 4, 1, {
    {I_PIZ, 0, "-.4 g5.2 e5.2 c5.2 a4.2 ab4.2 -.2 g4.2 -.2 c4.4"},
    {I_H, 0, "-.12 c4+f4,.4 b3+f4,.4 c4+e4,.4"},
    {I_DRUM, 0, "o.8 -.12 t.4 b,.8"}}};

/* ------------------------------------------ 5: knocked another one away --- */
static const piece_t HIT1 = {126, 4, 1, {
    {I_L, 0, "-.4 c5.1 b4.1 bb4.1 a4.1 ab4.2 g4.2 -.2 c5!.1 -.1 c5!.4"},
    {I_H, 0, "-.4 e4+g4.4 f4+ab4.4 -.2 e4+g4!.1 -.1 e4+g4!.4"},
    {I_B, 0, "-.4 c3.4 f2.2 g2.2 -.2 c3!.1 -.1 c3!.4"},
    {I_DRUM, 0, "x!.1 c!.3 k.2 s.2 k.2 s.1 s.1 -.1 a.1 c.2 k!.4 -.16"}}};
static const piece_t HIT2 = {120, 4, 1, {
    {I_L, 0, "-.4 g5.1 -.1 eb5.1 -.1 f5.1 f#5.1 g5.2 -.2 c5!.2 c6!.4"},
    {I_H, 0, "-.4 eb4+g4.2 -.2 f4+a4.2 eb4+g4.2 -.2 f4+b4!.2 e4+g4+c5!.4"},
    {I_B, 0, "-.4 c3.2 -.2 f2.2 f#2.2 -.2 g2!.2 c3!.4"},
    {I_DRUM, 0, "x!.1 c!.3 k.2 t.2 k.2 s.2 r.2 a.2 c!.4 -.16"}}};
static const piece_t HIT3 = {120, 4, 1, {
    {I_BOING, 0, "-.1 c4.7"},
    {I_L, 0, "-.8 c5!.1 e5.1 g5.1 -.1 g5!.1 -.1 c6!.4"},
    {I_H, 0, "-.8 e4+g4.2 -.2 f4+b4!.2 e4+g4+c5!.4"},
    {I_B, 0, "-.8 c3.4 g2.2 c3!.4"},
    {I_DRUM, 0, "x!.1 c!.7 k.2 s.2 a.2 c!.4 -.16"}}};

/* ------------------------------------------------------- 6: in the pit --- */
/* the ball tumbles, the water, and somebody has a trombone */
#define FALL "x!.2 x.2 x.1 x,.1 "
static const piece_t PIT1 = {108, 4, 1, {
    {I_DRUM, 0, FALL "p!.10 -.26"},
    {I_BUB, 0, "-.8 g4.1 c5,.1 e4.1 -.1 a4,.1 -.12 d5,.1"},
    {I_BONE, 0, "-.12 bb3.3 -.1 a3.3 -.1 ab3.3 -.1 g3!.12"},
    {I_TUBA, 0, "-.24 g2!.10"}}};
static const piece_t PIT2 = {100, 4, 1, {
    {I_DRUM, 0, FALL "p!.12 -.4 t.8 -.4"},
    {I_BUB, 0, "-.7 e4.1 a4.1 d5,.1 g4.1"},
    {I_TUBA, 0, "-.12 eb3.2 d3.2 c3.2 b2.2 c3.1 -.1 g2.1 -.1 c2!.8"}}};
static const piece_t PIT3 = {108, 4, 1, {
    {I_SLIDE, 0, "c6.6"},
    {I_DRUM, 0, "x.6 p!.16 o,.10"},
    {I_BUB, 0, "-.9 c5.1 -.1 f4.1 -.2 a4.1 -.3 d5,.1"},
    {I_BONE, 0, "-.18 c4.2 -.1 g3!.8"}}};

/* ------------------------------------------------------- 7: the tape --- */
static const piece_t TAPE = {100, 4, 0, {
    {I_DRUM, 0, "t.4 w.4"},
    {I_PIZ, 0, "c4.2 eb4.2 g4.2 eb4.2 ab4.2 g4.2 f#4.2 g4.2 c4.2 eb4.2 g4.2 c5.2 b4.2 ab4.2 g4.2 d4.2"},
    {I_PAD, 0, "-.64 c4+eb4,.32 b3+f4,.32"},
    {I_LOW, 0, "c3,.32 g2,.32"},
    {I_GLOCK, 0, "-.28 g6,.2 ab6,.2"}}};

/* --------------------------------------------------- 8: the game is won --- */
#define UM(a) "-.2 " a ".2 -.2 " a ".2 -.2 " a ".2 -.2 " a ".2 "
#define PA(a, b) a ".2 -.2 " b ".2 -.2 " a ".2 -.2 " b ".2 -.2 "
static const piece_t WIN = {120, 4, 2, {
    {I_L, 0, "g4.3 g4.1 c5.4 e5.3 d5.1 c5.4 a4.3 a4.1 c5.4 f5.3 e5.1 d5.4 b4.3 b4.1 d5.4 g5.3 f5.1 d5.4 e5.4 g5.4 e5.8 "
             "g4.3 g4.1 c5.4 e5.3 d5.1 c5.4 a4.3 c5.1 f5.4 a5!.4 g5.2 f5.2 e5.4 c5.4 d5.3 e5.1 d5.4 c5!.4 g4.4 c5!.8"},
    {I_H, 0, UM("e4+g4") UM("f4+a4") UM("f4+g4") UM("e4+g4") UM("e4+g4") UM("f4+a4")
             "-.2 e4+g4.2 -.2 e4+g4.2 -.2 f4+g4.2 -.2 f4+g4.2 e4+g4!.4 f4+b4.4 e4+g4+c5!.8"},
    {I_B, 0, PA("c3", "g2") PA("f2", "c3") PA("g2", "d3") PA("c3", "g2") PA("c3", "g2") PA("f2", "a2")
             "c3.2 -.2 g2.2 -.2 g2.2 -.2 b2.2 -.2 c3!.4 g2.4 c3!.8"},
    {I_GLOCK, 0, "-.60 g6.2 e6.2 c6.4 -.52 c7.8"},
    {I_DRUM, 0, "c!.2 a.2 k.2 s.2 k.2 s.2 k.2 s.1 s.1 k.2 s.2 k.2 s.2 k.2 s.2 k.2 s.1 s.1 "
                "k.2 s.2 k.2 s.2 k.2 s.2 k.2 s.1 s.1 k.2 s.2 k.2 y.2 r.8 "
                "c!.2 s.2 k.2 s.2 k.2 s.2 k.2 s.1 s.1 k.2 s.2 k.2 s.2 c.2 s.2 k.2 s.1 s.1 "
                "k.2 s.2 k.2 s.2 k.2 s.2 r.4 c!.2 a.2 k.2 s.2 c!.2 y.2 -.4"}}};

/* ------------------------------------------------------ the black keys --- */
#define NFX 11u
static const char *const FX_NAME[NFX] = {"DRUM", "BA-DUM-TSS", "CYMBAL", "APPLAUSE", "BOING", "WHISTLE", "HORN", "BELL",
                                         "CHEERS", "CUCKOO", "OOOH"};
static const piece_t FXP[NFX] = {
    {120, 4, 1, {{I_DRUM, 0, "k!.2"}}},
    {120, 4, 1, {{I_DRUM, 0, "s.2 k.2 -.2 c.4"}}},
    {120, 4, 1, {{I_DRUM, 0, "c!.4"}}},
    {120, 4, 1, {{I_DRUM, 0, "a.4"}}},
    {120, 4, 1, {{I_BOING, 0, "c4.6"}}},
    {120, 4, 1, {{I_REF, 0, "e7.1 -.1 e7!.6"}}},
    {120, 4, 1, {{I_HORN, 0, "bb4+d5+f5.1 -.1 bb4+d5+f5.1 -.1 bb4+d5+f5!.7"}}},
    {120, 4, 1, {{I_CHIME, 0, "c5!.8"}}},
    {120, 4, 1, {{I_GLASS, 0, "g6!.2 b6.8"}}},
    {120, 4, 1, {{I_WHIS, 0, "g5.2 -.1 eb5.4"}}},
    {120, 4, 1, {{I_DRUM, 0, "o!.8"}}}};
