/* SPDX-License-Identifier: GPL-3.0-only */
/* The house. What Home Assistant tells (components/fm1: huis_lampen, huis_status) is kept in `house`: names, how bright,
 * how much power. Nothing of it is in the firmware or saved: it comes in over the network, and is gone at power-off. The
 * symphonies made of it are in music.h; that render plays, the main loop only sets `house`. */

#define NLAMP 16u
#define NROOM 11u
#define NKNOB 4u
#define NSTAT 6u
#define NAMELEN 20u
static struct {
    volatile uint8_t n_lamp;
    volatile int8_t level[NLAMP];        /* 0 off .. 100, -1 not known */
    volatile uint8_t intensity, run;
    volatile uint32_t ring_on, ring_off; /* a bit a lamp, its note (flipped for each new one: the render compares) */
    volatile uint8_t song;               /* which symphony (music.h SONG) */
    volatile uint8_t movement;           /* the render's: 0 .. 3 */
    volatile uint8_t beat[NLAMP];        /* the render's: counts what a lamp's player plays */
    volatile uint32_t steps;             /* sixteenths since the start */
    /* the screen's and the keys' */
    uint8_t known, n_room, n_knob, n_stat;
    char lamp[NLAMP][NAMELEN], room[NROOM][NAMELEN], knob[NKNOB][NAMELEN];
    char label[NSTAT][NAMELEN], value[NSTAT][NAMELEN];
    int32_t watt;
} house;

#define NMOVE 4u
static const char *const MOVEMENT[NMOVE] = {"I  Nachtstuk", "II  Andante", "III  Allegro", "IV  Storm"};
#include "music.h"
