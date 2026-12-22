/* SPDX-License-Identifier: GPL-3.0-only */
/* The house, and its symphony. What Home Assistant tells (components/fm1: huis_lampen, huis_status) is kept in `house`:
 * names, how bright, how much power. Nothing of it is in the firmware or saved: it comes in over the network, and is
 * gone at power-off. The music is made of it as it plays:
 *   the power used (0..100 %)   the tempo, how open the sound is, and the movement: I night, II andante, III allegro, IV storm
 *   the lamps that are on       the melody: sixteen steps a phrase, each a lamp's; its brightness is how loud
 *   a lamp switched             its own note, at once
 * Slow chords (a pad, a bass) under it, and one hall round everything. The render plays; the main loop only sets `house`. */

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
    volatile uint8_t step, movement;     /* the render's: the lamp sounding now + 1; 0 .. 3 */
    volatile uint32_t steps;             /* phrases' steps since the start */
    /* the screen's and the keys' */
    uint8_t known, n_room, n_knob, n_stat;
    char lamp[NLAMP][NAMELEN], room[NROOM][NAMELEN], knob[NKNOB][NAMELEN];
    char label[NSTAT][NAMELEN], value[NSTAT][NAMELEN];
    int32_t watt;
} house;

/* ------------------------------------------------------------ the music --- */
#define NMOVE 4u
static const char *const MOVEMENT[NMOVE] = {"I  Nachtstuk", "II  Andante", "III  Allegro", "IV  Storm"};
/* the chords, a phrase each: the bass and four notes of the pad. All of them bear every note of the lamps' scale */
static const uint8_t CHORDS[NMOVE][4][5] = {
    {{41, 57, 60, 64, 67}, {36, 55, 60, 62, 64}, {45, 55, 60, 64, 71}, {43, 55, 59, 62, 69}},     /* Fmaj9 Cadd9 Am9 Gadd9 */
    {{45, 57, 60, 64, 67}, {41, 57, 60, 65, 67}, {36, 55, 60, 64, 67}, {43, 55, 59, 62, 67}},     /* Am7 Fadd9 C G */
    {{45, 57, 60, 64, 69}, {40, 55, 59, 64, 67}, {41, 57, 60, 65, 69}, {43, 59, 62, 67, 69}},     /* Am Em F Gadd9 */
    {{45, 57, 60, 64, 69}, {41, 53, 57, 60, 69}, {38, 57, 62, 65, 69}, {40, 57, 59, 64, 69}}};    /* Am F Dm Esus4 */
/* a lamp's note: A minor pentatonic, low to high along the white keys; and the order the phrase visits them */
static const uint8_t LAMP_NOTE[NLAMP] = {57, 60, 62, 64, 67, 69, 72, 74, 76, 79, 81, 84, 86, 88, 91, 93};
static const uint8_t ORDER[NLAMP] = {0, 7, 4, 9, 2, 11, 6, 13, 1, 8, 5, 12, 3, 10, 15, 14};

#define HRATE 44100.0f
#define NBELL 8u
#define NLINE 4u
static const uint16_t LINE[NLINE] = {2833, 3343, 3907, 4451};
static int16_t hall_buf[2833 + 3343 + 3907 + 4451] PLAT_POOL;
static struct {
    struct { uint32_t ph, inc; float env, amp, dec, gl, gr; } bell[NBELL];
    uint32_t bell_next, pad_ph[8], pad_inc[8], bass_ph, bass_inc, drum_ph, drum_inc;
    float pad_l, pad_l2, pad_r, pad_r2, bass_amp, drum, gain, heat, togo;
    uint32_t at[NLINE], step, phrase, seen_on, seen_off, rng, lfo;
    float damp[NLINE];
    uint8_t chord, move, playing;
    uint32_t quiet;
} hm;

static uint32_t house_inc(int32_t n)     /* a note's phase step: 2^32 / 44100 times its frequency */
{
    static const uint32_t C8[12] = {407681904u, 431923931u, 457607457u, 484818191u, 513646944u, 544189929u,
                                    576549083u, 610832399u, 647154295u, 685635986u, 726405901u, 769600120u};
    return C8[n % 12] >> (9 - n / 12);
}
static uint32_t house_rand(void) { return (hm.rng = hm.rng * 1664525u + 1013904223u) >> 16; }
static inline float house_sine(uint32_t ph)      /* a parabola, +-1 */
{
    const float x = (float)(int32_t)ph * (1.0f / 2147483648.0f);
    return 4.0f * x * (1.0f - (x < 0.0f ? -x : x));
}
/* dec: the share of its level a bell keeps each sample */
static void bell(int32_t note, float amp, float dec, float pan)
{
    const uint32_t v = hm.bell_next++ % NBELL;
    hm.bell[v].inc = house_inc(note);
    hm.bell[v].env = amp;
    hm.bell[v].dec = dec;
    hm.bell[v].gl = 1.0f - pan;
    hm.bell[v].gr = pan;
}
static float lamp_pan(uint32_t i) { return 0.2f + 0.6f * (float)i / (float)(NLAMP - 1u); }

static void house_chord(void)
{
    const uint8_t *c = CHORDS[hm.move][hm.chord];
    uint32_t i;
    for (i = 0; i < 4u; i++) {
        const uint32_t inc = house_inc(c[1u + i]);
        hm.pad_inc[2u * i] = inc + inc / 700u;   /* (two of each, a little apart: it breathes) */
        hm.pad_inc[2u * i + 1u] = inc - inc / 900u;
    }
    hm.bass_inc = house_inc(c[0]);
}
static void house_step(void)             /* an eighth note */
{
    const uint32_t s = hm.step++ % NLAMP;
    const uint32_t i = ORDER[s], n = house.n_lamp > NLAMP ? NLAMP : house.n_lamp;
    uint32_t k, lit = 0;
    float vel;
    house.step = 0;
    house.steps = house.steps + 1u;
    if (!s) {                            /* a phrase begins: the movement, the chord */
        const int32_t p = house.intensity;
        static const uint8_t UP[NMOVE] = {25, 55, 80, 255}, DOWN[NMOVE] = {0, 19, 48, 73};
        while (p >= UP[hm.move])
            hm.move++;
        while (p < DOWN[hm.move])
            hm.move--;
        house.movement = hm.move;
        hm.chord = (uint8_t)(hm.phrase++ % 4u);
        house_chord();
    }
    for (k = 0; k < n; k++)
        lit += house.level[k] > 0;
    if (i < n && house.level[i] > 0 && !(lit > 9u && house_rand() % 10u < 3u)) {   /* (many lamps: leave some air) */
        vel = 0.15f + 0.0022f * (float)house.level[i];
        bell(LAMP_NOTE[i], vel, 0.99996f, lamp_pan(i));
        house.step = (uint8_t)(i + 1u);
        if (hm.move && s % 4u == 0u)     /* the horns: an octave lower, on the beat */
            bell(LAMP_NOTE[i] - 12, vel * 0.6f, 0.99997f, 1.0f - lamp_pan(i));
    }
    if (!lit && s == 0u)                 /* all dark: one far note a phrase */
        bell(LAMP_NOTE[6u + house_rand() % 6u], 0.14f, 0.99997f, 0.5f);
    if (hm.move >= 2u)                   /* the strings: the chord, broken */
        bell(12 + CHORDS[hm.move][hm.chord][1u + (s * 3u) % 4u], hm.move == 3u ? 0.15f : 0.10f, 0.9998f, s & 1u ? 0.8f : 0.2f);
    if ((hm.move == 3u && s % 4u == 0u) || (hm.move == 2u && s == 0u)) {
        hm.drum = hm.move == 3u ? 0.5f : 0.3f;
        hm.drum_inc = house_inc(45);
    }
}

/* n frames added to lr (24 bits), which holds the keys' own sound: that gets the hall too */
static void house_render(int32_t *lr, uint32_t n)
{
    const uint32_t on = house.ring_on ^ hm.seen_on, off = house.ring_off ^ hm.seen_off;
    const float want = house.run ? 1.0f : 0.0f;
    float cut, bass, spb;
    uint32_t i, k, v, busy = 0;
    hm.seen_on ^= on;
    hm.seen_off ^= off;
    for (i = 0; i < NLAMP; i++) {
        if (on >> i & 1u)
            bell(LAMP_NOTE[i], 0.26f, 0.99996f, lamp_pan(i));
        if (off >> i & 1u)
            bell(LAMP_NOTE[i] - 12, 0.14f, 0.99992f, lamp_pan(i));
    }
    if (house.run && !hm.playing) {
        hm.step = hm.phrase = 0;
        hm.togo = 0.0f;
        hm.heat = (float)house.intensity * 0.01f;
    }
    hm.playing = house.run;
    hm.gain += (want - hm.gain) * (want > hm.gain ? 0.0025f : 0.004f);   /* (a block is 5.8 ms: in and out in seconds) */
    if (!house.run && hm.gain < 0.001f)
        hm.gain = 0.0f;
    hm.heat += ((float)house.intensity * 0.01f - hm.heat) * 0.0012f;
    if (house.run) {
        spb = HRATE * 30.0f / (44.0f + 52.0f * hm.heat);
        if (hm.togo <= 0.0f) {
            house_step();
            hm.togo += spb;
        }
        hm.togo -= (float)n;
    }
    for (v = 0; v < NBELL; v++)
        busy |= hm.bell[v].env > 0.0002f || hm.bell[v].amp > 0.0002f;
    for (i = 0; i < n && !busy; i++)
        busy = lr[2u * i] != 0;
    if (busy || hm.gain > 0.0f || hm.drum > 0.001f)
        hm.quiet = 0;
    else if (hm.quiet > 1500u)           /* the hall has died away (9 s): nothing to do */
        return;
    else
        hm.quiet++;

    hm.lfo += 1300000u * (n / 64u);      /* one slow swell in 15 to 20 s */
    cut = 0.040f + 0.16f * hm.heat * hm.heat + 0.03f * hm.heat + 0.012f * house_sine(hm.lfo);
    bass = hm.gain * (0.085f + 0.05f * hm.heat);
    for (i = 0; i < n; i++) {
        const float key = (float)lr[2u * i] * (1.0f / 8388608.0f);
        float l, r, in, sum, d[NLINE];
        int32_t a = 0, b = 0;
        for (k = 0; k < 8u; k += 2u) {   /* the pad: saws through two gentle filters */
            hm.pad_ph[k] += hm.pad_inc[k];
            hm.pad_ph[k + 1u] += hm.pad_inc[k + 1u];
            a += (int32_t)hm.pad_ph[k] >> 3;
            b += (int32_t)hm.pad_ph[k + 1u] >> 3;
        }
        hm.pad_l += ((float)a * (1.0f / 2147483648.0f) - hm.pad_l) * cut;
        hm.pad_r += ((float)b * (1.0f / 2147483648.0f) - hm.pad_r) * cut;
        hm.pad_l2 += (hm.pad_l - hm.pad_l2) * cut;
        hm.pad_r2 += (hm.pad_r - hm.pad_r2) * cut;
        l = hm.pad_l2 * 0.75f * hm.gain;
        r = hm.pad_r2 * 0.75f * hm.gain;
        hm.bass_ph += hm.bass_inc;
        in = (house_sine(hm.bass_ph) + 0.7f * house_sine(hm.bass_ph * 2u) + 0.25f * house_sine(hm.bass_ph * 4u)) * bass;
        if (hm.drum > 0.001f) {
            hm.drum *= 0.99988f;
            hm.drum_ph += (uint32_t)((float)hm.drum_inc * (0.5f + hm.drum));
            in += house_sine(hm.drum_ph) * hm.drum * 0.5f * hm.gain;
        }
        l += in;
        r += in;
        for (v = 0; v < NBELL; v++) {
            if (hm.bell[v].env < 0.0002f && hm.bell[v].amp < 0.0002f)
                continue;
            hm.bell[v].env *= hm.bell[v].dec;
            hm.bell[v].amp += (hm.bell[v].env - hm.bell[v].amp) * 0.006f;
            hm.bell[v].ph += hm.bell[v].inc;
            in = (house_sine(hm.bell[v].ph) + hm.bell[v].amp * house_sine(hm.bell[v].ph * 3u)) * hm.bell[v].amp;
            l += in * hm.bell[v].gl;
            r += in * hm.bell[v].gr;
        }
        /* the hall: four delays, each fed back into all */
        in = (l + r) * 0.22f + key * 0.25f;
        {
            int16_t *line = hall_buf;
            for (k = 0, sum = 0.0f; k < NLINE; k++) {
                d[k] = (float)line[hm.at[k]] * (1.0f / 16384.0f);
                hm.damp[k] += (d[k] - hm.damp[k]) * 0.45f;
                sum += hm.damp[k];
                line += LINE[k];
            }
            line = hall_buf;
            for (k = 0; k < NLINE; k++) {
                float x = in + (hm.damp[k] - 0.5f * sum) * 0.93f;
                x = x > 1.9f ? 1.9f : x < -1.9f ? -1.9f : x;
                line[hm.at[k]] = (int16_t)(x * 16384.0f);
                if (++hm.at[k] == LINE[k])
                    hm.at[k] = 0;
                line += LINE[k];
            }
        }
        l = l * 0.8f + key + (d[0] + d[2]) * 0.55f;
        r = r * 0.8f + key + (d[1] + d[3]) * 0.55f;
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
    hm.gain = hm.drum = 0.0f;
    for (i = 0; i < NBELL; i++)
        hm.bell[i].env = hm.bell[i].amp = 0.0f;
    for (i = 0; i < NLINE; i++)
        hm.damp[i] = 0.0f;
    for (i = 0; i < sizeof hall_buf / sizeof hall_buf[0]; i++)
        hall_buf[i] = 0;
}
