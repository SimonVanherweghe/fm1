/* SPDX-License-Identifier: MPL-2.0 */
/* From the ride to the music: the car's gear, speed and power (or the demo's, or the knob's) become the tempo, the
 * layers, the light, the drop and the motor's note. Main loop only. */

/* the demo: a ride of 110 seconds. gear, km/h, kW */
static const struct { uint8_t t, gear, kmh; int8_t kw; } DEMO[] = {
    {0, G_P, 0, 0}, {5, G_D, 0, 2}, {6, G_D, 2, 25}, {12, G_D, 48, 40}, {16, G_D, 50, 9}, {24, G_D, 51, 8}, {26, G_D, 40, -30},
    {30, G_D, 8, -22}, {33, G_D, 0, 0}, {37, G_D, 0, 1}, {39, G_D, 12, 70}, {46, G_D, 82, 90}, {50, G_D, 90, 16}, {58, G_D, 91, 15},
    {60, G_D, 95, 95}, {66, G_D, 121, 100}, {70, G_D, 120, 24}, {84, G_D, 119, 22}, {87, G_D, 90, -60}, {92, G_D, 48, -45},
    {96, G_D, 20, -20}, {98, G_D, 0, 0}, {99, G_R, 0, 1}, {101, G_R, 4, 3}, {106, G_R, 3, 1}, {107, G_P, 0, 0}, {116, G_P, 0, 0}};
#define DEMO_N (sizeof DEMO / sizeof DEMO[0])

enum { BY_KNOB, BY_CAR, BY_DEMO, BY_LOST };              /* what moves the music; BY_LOST: no news from the car, held */
static struct {
    uint32_t t, t_lost, t_drop, t_free, t_park;
    float kmh, kw;                       /* now, smoothed for the eye and the motor */
    float slow;                          /* the speed the tempo and the layers follow */
    uint8_t by, gear, level, drop;
    uint8_t autoplay;                    /* the first metres start the music */
    uint8_t moved;                       /* driven since the last P */
    uint8_t demo;
    uint8_t knob;                        /* the speed was the knob's */
    uint32_t demo_t;
#define HIST 110u
    uint8_t hist[HIST], hist_n;          /* the speed, a point every 6 s: the last 11 minutes */
    uint32_t t_hist;
} me;

static uint32_t level_of(float v, uint32_t was)          /* the layers at v km/h; 5 km/h of slack on the way down */
{
    static const float UP[NLEVEL] = {0.0f, 3.0f, 22.0f, 42.0f, 63.0f, 86.0f};
    uint32_t l = was;
    while (l < NLEVEL - 1u && v >= UP[l + 1u])
        l++;
    while (l && v < UP[l] - (l == 1u ? 2.0f : 5.0f))
        l--;
    return l;
}

static void demo_now(uint32_t now, uint8_t *gear, float *kmh, float *kw)
{
    const uint32_t t = now - me.demo_t;
    uint32_t i = 0;
    float f;
    while (i + 2u < DEMO_N && DEMO[i + 1u].t * 1000u <= t)
        i++;
    f = (float)(t - DEMO[i].t * 1000u) / (float)((DEMO[i + 1u].t - DEMO[i].t) * 1000u);
    f = f > 1.0f ? 1.0f : f;
    *gear = DEMO[i].gear;
    *kmh = (float)DEMO[i].kmh + ((float)DEMO[i + 1u].kmh - (float)DEMO[i].kmh) * f;
    *kw = (float)DEMO[i].kw + ((float)DEMO[i + 1u].kw - (float)DEMO[i].kw) * f;
    if (t >= DEMO[DEMO_N - 1u].t * 1000u)
        me.demo_t = now;                 /* round again */
}

/* knob: the speed set by hand; extra: layers more or fewer; tonic: -5..6 */
static void ride(float knob, int32_t extra, uint32_t style, int32_t tonic)
{
    const uint32_t now = plat_ms();
    const float dt = (float)(now - me.t) * 0.001f;
    const style_t *s = &STYLE[style];
    float kmh, kw, k;
    uint8_t gear, by, was = me.gear, knobbed = 0;
    if (now == me.t)
        return;
    me.t = now;
    if (me.demo) {
        by = BY_DEMO;
        demo_now(now, &gear, &kmh, &kw);
    } else if (car_live()) {
        by = BY_CAR;
        gear = cp.gear;
        kmh = cp.kmh;
        kw = cp.kw;
        me.t_lost = now;
        if (gear == G_NONE)
            gear = G_P;
    } else if ((me.by == BY_CAR || me.by == BY_LOST) && me.gear != G_P && now - me.t_lost < 60000u) {
        by = BY_LOST;                    /* a gap in the news, on the road: on as it was */
        gear = me.gear;
        kmh = me.kmh;
        kw = 0.0f;
    } else {
        by = BY_KNOB;
        gear = G_P;
        kmh = kw = 0.0f;
    }
    if (by != BY_KNOB && gear != G_P) {
        me.t_park = 0;
        if (kmh > 1.0f)
            me.moved = 1;
        if (was == G_P && me.autoplay)
            gv.run = 1;
    } else if (me.moved && by != BY_KNOB) {
        if (!me.t_park)
            me.t_park = now | 1u;
        if (now - me.t_park > 9000u) {   /* arrived: a last pad, and silence */
            me.moved = 0;
            me.autoplay = 1;
            gv.run = 0;
        }
    } else if (by != BY_DEMO) {          /* parked, or no car: the knob drives */
        knobbed = 1;
        kmh = knob;
        kw = gv.run && knob > 0.0f ? 12.0f : 0.0f;
        me.moved = 0;
    }
    if (me.knob && !knobbed) {           /* from the knob to the road: there at once */
        me.kmh = me.slow = kmh;
        me.kw = kw;
        me.level = (uint8_t)level_of(kmh, 0);
        me.hist_n = 0;
    }
    me.knob = knobbed;
    me.by = by;
    me.gear = gear;
    k = dt / 0.35f;
    k = k > 1.0f ? 1.0f : k;
    me.kmh += (kmh - me.kmh) * k;
    me.kw += (kw - me.kw) * k;
    k = dt / (gear == G_P ? 0.8f : 4.0f);
    me.slow += (me.kmh - me.slow) * (k > 1.0f ? 1.0f : k);
    /* the drop: braking hard enough, from some speed; at most 12 s (a long hill down is a road too) */
    if (gear == G_P || me.level < 2u) {
        me.drop = 0;
    } else if (!me.drop) {
        if (me.kw < -14.0f && (int32_t)(now - me.t_free) >= 0) {
            me.drop = 1;
            me.t_drop = now;
        }
    } else if (me.kw > 6.0f || now - me.t_drop > 12000u) {
        me.drop = 0;
        me.t_free = now + (me.kw < -14.0f ? 16000u : 4000u);      /* (still down hill: not at once again) */
    }
    me.level = (uint8_t)level_of(me.slow, me.level);
    gv.level = (uint8_t)clamp((int32_t)me.level + (me.level ? extra : 0), 0, (int32_t)NLEVEL - 1);
    gv.drop = me.drop;
    gv.back = gear == G_R;
    gv.style = (uint8_t)style;
    gv.tonic = (int8_t)tonic;
    k = me.slow / 110.0f;                /* (nothing to be gained above that) */
    gv.bpm = s->slow + (s->fast - s->slow) * (k > 1.0f ? 1.0f : k);
    k = me.kw / 80.0f;
    gv.heat = 0.25f * (float)me.level / (float)(NLEVEL - 1u) + 0.75f * (k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k);
    /* the motor sings: two octaves and a half from standing to 130, on the notes of the key; as loud as it works */
    {
        const float v = me.kmh > 130.0f ? 130.0f : me.kmh;
        const int32_t i = (int32_t)(v / 10.0f + 0.5f);
        gv.mnote = 45.0f + (float)tonic + (float)scale_note(s->major, i);
        k = me.kw / 70.0f;
        gv.mload = gear == G_P || me.kmh < 1.0f ? 0.0f : k < -1.0f ? -1.0f : k > 1.0f ? 1.0f : k;
    }
    if (by == BY_KNOB || (gear == G_P && !me.moved)) {
        me.t_hist = now - 6000u;
    } else if (now - me.t_hist >= (me.demo ? 1000u : 6000u)) {
        uint32_t i;
        me.t_hist = now;
        if (me.hist_n == HIST) {
            for (i = 1; i < HIST; i++)
                me.hist[i - 1u] = me.hist[i];
            me.hist_n--;
        }
        me.hist[me.hist_n++] = (uint8_t)me.kmh;
    }
}
