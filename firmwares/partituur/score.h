/* SPDX-License-Identifier: MPL-2.0 */
/* PARTITUUR: from what was played to notes on paper.
 *   the recorder   notes on and off, timed in 1/960 beat -> each beat's segments (rec_beat), a voice a staff
 *   the engraver   segments -> ops: small drawing commands in plotter units (0.025 mm), in an array that the plotter
 *                  (plotter.h) and the screen (app.c) both draw from
 *   op_draw        an op -> pen strokes (sink_t), the one place that knows what a clef or a note head looks like
 * A beat goes out as soon as it is over, except what has to wait for its length: a note that sounds on into the next
 * beat (a half note), and rests. Main loop only. Times: a tick is 1/12 beat. */

/* ============================================================== strokes === */
typedef struct {
    int16_t x, y, b, c;
    uint8_t k;
    int8_t a;
} op_t;
enum { OP_STAFF, OP_LINE, OP_GLYPH, OP_HEAD, OP_TIE, OP_PAGE };
enum { GL_TREBLE, GL_BASS, GL_SHARP, GL_FLAT, GL_NATURAL, GL_REST4, GL_REST8, GL_REST16, GL_BLOCK, GL_DOT, GL_FLAG8,
       GL_FLAG16, GL_BRACE, GL_NUM0 };       /* GL_NUM0 + digit */
typedef struct {
    void (*mv)(int32_t x, int32_t y);        /* pen up, to there */
    void (*ln)(int32_t x, int32_t y);        /* pen down, to there */
} sink_t;

#define SP 64                                /* the staff's space: 1.6 mm */
#define OPN 8000u
static op_t ops[OPN] PLAT_POOL;
static uint32_t op_n;

#define UP 127                               /* the next point is a pen-up move */
#define END 126
#define SMOOTH 125                           /* the points from here on are a curve's (Catmull-Rom), until UP */
/* x, y in 1/16 staff space, y up. Clefs: 0, 0 on the line they name; accidentals, rests: on their note's or the
 * staff's middle line; digits: their foot's left corner */
static const int8_t G_TREBLE[] = {SMOOTH, 3, -7, -8, 1, 0, 10, 13, 6, 15, -7, 2, -16, -15, -11, -20, 5, -10, 25, 4, 43,
                                  9, 60, 4, 73, -3, 62, -1, 44, 4, 8, 8, -28, 2, -43, -9, -42, -9, -34, -3, -34, END};
static const int8_t G_BASS[] = {SMOOTH, -10, 0, -8, 4, -13, 3, -12, -3, -6, -2, -10, 8, 0, 15, 12, 8, 14, -8, 4, -26, -14, -40,
                                UP, 21, 9, 23, 7, 21, 7, 21, 9, UP, 21, -7, 23, -9, 21, -9, 21, -7, END};
static const int8_t G_SHARP[] = {-3, -22, -3, 20, UP, 4, 22, 4, -20, UP, -8, -9, 9, -4, UP, 9, -3, -8, -8, UP, -8, 5, 9, 10,
                                 UP, 9, 11, -8, 6, END};
static const int8_t G_FLAT[] = {-5, 28, -5, -9, SMOOTH, -5, -9, 5, -1, 6, 6, 1, 8, -5, 2, END};
static const int8_t G_NATURAL[] = {-5, 22, -5, -9, 5, -5, UP, 5, -22, 5, 9, -5, 5, END};
static const int8_t G_REST4[] = {-4, 24, 6, 8, 5, 8, -4, 2, -3, 2, 7, -12, SMOOTH, 7, -12, -4, -8, -6, -16, 2, -23, END};
static const int8_t G_REST8[] = {-7, 9, -4, 11, -4, 7, -8, 7, -8, 11, SMOOTH, -4, 7, 2, 5, 8, 11, UP, 8, 11, 0, -16, END};
static const int8_t G_REST16[] = {-5, 9, -2, 11, -2, 7, -6, 7, -6, 11, SMOOTH, -2, 7, 4, 5, 10, 11, UP, 10, 11, -2, -32, UP,
                                  -10, -7, -7, -5, -7, -9, -11, -9, -11, -5, SMOOTH, -7, -9, -1, -11, 4, -5, END};
static const int8_t G_BLOCK[] = {-10, 0, 10, 0, 10, 3, -10, 3, -10, 6, 10, 6, 10, 8, -10, 8, END};   /* half, whole rest */
static const int8_t G_DOT[] = {-2, 0, 0, 2, 2, 0, 0, -2, -2, 0, 2, 0, END};
/* flags: on the stem's end, for a stem up (b: -1 turns them over) */
static const int8_t G_FLAG8[] = {SMOOTH, 0, 0, 3, -10, 13, -22, 10, -38, UP, SMOOTH, 0, -4, 5, -14, 13, -24, END};
static const int8_t G_FLAG16[] = {SMOOTH, 0, 0, 3, -9, 13, -18, 11, -30, UP, SMOOTH, 0, -13, 3, -22, 13, -31, 10, -44, END};
static const int8_t G_BRACE[] = {SMOOTH, 0, 120, -9, 101, -3, 41, -6, 11, -14, 0, -6, -11, -3, -41, -9, -101, 0, -120, END};
/* the digits, two spaces (32) high */
static const int8_t G_D0[] = {SMOOTH, 10, 32, 2, 25, 2, 7, 10, 0, 18, 7, 18, 25, 10, 32, END};
static const int8_t G_D1[] = {4, 25, 11, 32, 11, 0, UP, 5, 0, 17, 0, END};
static const int8_t G_D2[] = {SMOOTH, 3, 24, 9, 32, 17, 25, 13, 13, 2, 0, UP, 2, 0, 18, 0, END};
static const int8_t G_D3[] = {SMOOTH, 3, 27, 10, 32, 17, 25, 8, 17, UP, SMOOTH, 8, 17, 18, 9, 10, 0, 2, 5, END};
static const int8_t G_D4[] = {14, 0, 14, 32, 1, 9, 19, 9, END};
static const int8_t G_D5[] = {17, 32, 5, 32, 3, 18, SMOOTH, 3, 18, 12, 20, 18, 10, 11, 0, 2, 4, END};
static const int8_t G_D6[] = {SMOOTH, 16, 31, 6, 24, 2, 9, 10, 0, 18, 9, 10, 18, 3, 11, END};
static const int8_t G_D7[] = {2, 32, 18, 32, 7, 0, END};
static const int8_t G_D8[] = {SMOOTH, 10, 17, 3, 24, 10, 32, 17, 24, 10, 17, 2, 8, 10, 0, 18, 8, 10, 17, END};
static const int8_t G_D9[] = {SMOOTH, 17, 21, 10, 14, 2, 23, 10, 32, 18, 23, 14, 8, 4, 1, END};
static const int8_t *const GLYPHS[] = {G_TREBLE, G_BASS, G_SHARP, G_FLAT, G_NATURAL, G_REST4, G_REST8, G_REST16, G_BLOCK,
                                       G_DOT, G_FLAG8, G_FLAG16, G_BRACE, G_D0, G_D1, G_D2, G_D3, G_D4, G_D5, G_D6, G_D7,
                                       G_D8, G_D9};

static int32_t rnd16(int32_t v) { return v >= 0 ? (v + 8) / 16 : -((8 - v) / 16); }

/* glyph g with its origin at x, y; size sz units a space; flip: upside down */
static void glyph_draw(const sink_t *s, uint32_t g, int32_t x, int32_t y, int32_t sz, int flip)
{
    const int8_t *p = GLYPHS[g];
    int down = 0, smooth = 0;
    int32_t px[4], py[4], n = 0, i;          /* a curve's last points */
    for (;;) {
        int c = p[0], brk = c == UP || c == END || c == SMOOTH;
        if (!brk) {
            px[3] = p[0] * sz, py[3] = (flip ? -p[1] : p[1]) * sz;
            p += 2;
        }
        if (smooth && n >= 2 && (brk || n >= 3)) {   /* the stretch px[1] .. px[2], its neighbours px[0] and px[3] */
            int32_t j, ex = brk ? px[2] : px[3], ey = brk ? py[2] : py[3];
            for (j = 1; j <= 4; j++) {
                float t = (float)j * 0.25f, t2 = t * t, t3 = t2 * t;
                float a = -0.5f * t3 + t2 - 0.5f * t, b = 1.5f * t3 - 2.5f * t2 + 1.0f;
                float d = -1.5f * t3 + 2.0f * t2 + 0.5f * t, e = 0.5f * t3 - 0.5f * t2;
                s->ln(x + rnd16((int32_t)(a * (float)px[0] + b * (float)px[1] + d * (float)px[2] + e * (float)ex)),
                      y + rnd16((int32_t)(a * (float)py[0] + b * (float)py[1] + d * (float)py[2] + e * (float)ey)));
            }
        }
        if (brk) {
            if (c == END)
                return;
            smooth = c == SMOOTH;
            if (c == UP)
                down = 0;
            n = 0;
            p++;
            continue;
        }
        if (!down)
            s->mv(x + rnd16(px[3]), y + rnd16(py[3]));
        else if (!smooth)
            s->ln(x + rnd16(px[3]), y + rnd16(py[3]));
        down = 1;
        if (!n) {                            /* a curve's first point: its own neighbour */
            for (i = 0; i < 3; i++)
                px[i] = px[3], py[i] = py[3];
            n = 1;
        } else {
            px[0] = px[1], py[0] = py[1];
            px[1] = px[2], py[1] = py[2];
            px[2] = px[3], py[2] = py[3];
            n++;
        }
        if (n > 3)
            n = 3;
    }
}

/* a note head's outline at a sixteenth of a turn a (0 right, 4 up), r of 256 */
static const int16_t COS16[16] = {256, 237, 181, 98, 0, -98, -181, -237, -256, -237, -181, -98, 0, 98, 181, 237};
static void head_pt(int32_t a, int32_t r, int wide, int32_t *x, int32_t *y)
{
    int32_t c = COS16[a & 15], s = COS16[(a + 12) & 15];
    int32_t rx = wide ? 48 : 40, ry = wide ? 25 : 24;
    c = c * r / 256, s = s * r / 256;
    *x = (rx * c - (wide ? 0 : 6 * s)) / 256;   /* (leaning to the right) */
    *y = (ry * s + (wide ? 0 : 9 * c)) / 256;
}
enum { HD_FULL, HD_HALF, HD_WHOLE };
/* the pen ends on the right (side 1) or the left (side -1), where the stem starts */
static void head_draw(const sink_t *s, int type, int32_t x, int32_t y, int side)
{
    int32_t a0 = side < 0 ? 8 : 0, i, n, dx, dy;
    n = type == HD_FULL ? 44 : 32;
    for (i = 0; i <= n; i += 2) {
        int32_t left = n - i, r = type == HD_FULL ? (left > 16 ? 256 - (left - 16) * 15 / 2 : 256) : left > 16 ? 205 : 256;
        head_pt(a0 + i - n, r, type == HD_WHOLE, &dx, &dy);
        if (i)
            s->ln(x + dx, y + dy);
        else
            s->mv(x + dx, y + dy);
    }
}

static void op_draw(const op_t *o, const sink_t *s)
{
    int32_t i;
    switch (o->k) {
    case OP_STAFF:                           /* five lines, there and back; b: the right end */
        for (i = 0; i < 5; i++) {
            s->mv(i & 1 ? o->b : o->x, o->y - i * SP);
            s->ln(i & 1 ? o->x : o->b, o->y - i * SP);
        }
        break;
    case OP_LINE: {                          /* to b, c; |a| more beside it, 10 apart: a > 0 up, a < 0 to the right; a
                                              * multiple of 16 added: down */
        int32_t n = o->a < 0 ? -o->a : o->a & 15, st = o->a >= 16 ? -10 : 10;
        for (i = 0; i <= n; i++) {
            int32_t dx = o->a < 0 ? i * 10 : 0, dy = o->a > 0 ? i * st : 0;
            if (i & 1) {
                s->ln(o->b + dx, o->c + dy);
                s->ln(o->x + dx, o->y + dy);
            } else {
                if (i)
                    s->ln(o->x + dx, o->y + dy);
                else
                    s->mv(o->x + dx, o->y + dy);
                s->ln(o->b + dx, o->c + dy);
            }
        }
        break;
    }
    case OP_GLYPH:
        glyph_draw(s, (uint32_t)o->a, o->x, o->y, o->b, o->c);
        break;
    case OP_HEAD:
        head_draw(s, o->a, o->x, o->y, o->b);
        break;
    case OP_TIE: {                           /* from x to b, c: over (1) or under (-1) */
        int32_t w = o->b - o->x, h = 14 + (w > 400 ? 22 : w / 18);
        s->mv(o->x, o->y);
        for (i = 1; i <= 8; i++)
            s->ln(o->x + w * i / 8, o->y + o->c * h * i * (8 - i) / 16);
        break;
    }
    }
}

/* ============================================================= engraver === */
#define CHN 8                                /* notes in a chord, at most */
typedef struct {
    uint8_t t0, t1, n, tie;                  /* ticks in the beat; n 0: a rest; tie: sounds on from before */
    uint8_t note[CHN];
} seg_t;
typedef struct {
    seg_t s[6];
    uint8_t n, trip;
} beat_t;
enum { ST_SOL, ST_FA, ST_PIANO };
#define SYS_MAX 8
#define BARS_MAX 512u
static struct {
    /* the piece: set before score_begin */
    uint8_t beats, staves, a3;
    int8_t sf;                               /* sharps (> 0) or flats of the key */
    int16_t bpm;
    /* the page */
    int32_t W, H, pitch, nsys, perline, bw, pad;
    int32_t sys, bis, ytop[2];               /* the system on the page, bars done in it, each staff's top line */
    int32_t xmus, xbar;
    uint32_t page, bar, op_sys, op_piece;
    uint16_t barop[BARS_MAX];                /* ops when each bar was done: what is still to plot, in bars */
    uint8_t in_bar, full;
    int8_t acc[2][80];                       /* the bar's accidentals by staff and step (99: the key's) */
    struct {
        uint8_t on, rest, beat, len;
        seg_t s;
    } pend[2];
    struct {                                 /* the last chord drawn: ties start there */
        uint8_t n, up, note[CHN];
        int16_t x[CHN], y[CHN];
    } last[2];
} E;

static void op_add(uint32_t k, int32_t a, int32_t x, int32_t y, int32_t b, int32_t c)
{
    if (op_n >= OPN) {
        E.full = 1;
        return;
    }
    ops[op_n++] = (op_t){(int16_t)x, (int16_t)y, (int16_t)b, (int16_t)c, (uint8_t)k, (int8_t)a};
}
static void op_glyph(uint32_t g, int32_t x, int32_t y) { op_add(OP_GLYPH, (int32_t)g, x, y, SP, 0); }
static int32_t op_number(int32_t v, int32_t x, int32_t y, int32_t sz)   /* its digits; the x after it */
{
    int32_t d = v >= 100 ? 100 : v >= 10 ? 10 : 1;
    for (; d; d /= 10, x += sz * 21 / 16)
        op_add(OP_GLYPH, GL_NUM0 + v / d % 10, x, y, sz, 0);
    return x;
}

static int clef_of(int st) { return E.staves == ST_FA || (E.staves == ST_PIANO && st) ? 1 : 0; }   /* 1: bass */
static int nstaves(void) { return E.staves == ST_PIANO ? 2 : 1; }

/* the staff step of a note (C4 = 28: seven an octave) and its accidental, as the key spells it: the twelve tones as a
 * stretch of the circle of fifths around the key (in C: Eb Bb F C G D A E B F# C# G#) */
static int32_t spell(int32_t note, int32_t *alter)
{
    static const uint8_t LETTER[7] = {3, 0, 4, 1, 5, 2, 6};   /* F C G D A E B as steps above C */
    static const uint8_t SEMI[7] = {0, 2, 4, 5, 7, 9, 11};
    int32_t f = note * 7 % 12, l, al;
    while (f > E.sf + 8)
        f -= 12;
    while (f < E.sf - 3)
        f += 12;
    if (f > 12)                              /* (no double sharps) */
        f -= 12;
    if (f < -8)
        f += 12;
    l = LETTER[(f + 1 + 14) % 7];
    al = (f + 1 + 14) / 7 - 2;
    *alter = al;
    return (note - al - SEMI[l]) / 12 * 7 - 7 + l;
}
static int32_t key_alter(int32_t step)       /* what the key signature does to this step */
{
    static const uint8_t AT[7] = {1, 3, 5, 0, 2, 4, 6};   /* C D E F G A B in F C G D A E B */
    int32_t i = AT[step % 7];
    return E.sf > i ? 1 : E.sf < 0 && 6 - i < -E.sf ? -1 : 0;
}
static int32_t step_y(int st, int32_t step) { return E.ytop[st] - 4 * SP + (step - (clef_of(st) ? 18 : 30)) * SP / 2; }

static void system_begin(int first)
{
    static const int8_t KS[7] = {38, 35, 39, 36, 33, 37, 34}, KF[7] = {34, 37, 33, 36, 32, 35, 31};
    int32_t x0 = 420, x1 = E.W - 420, i, x, n = E.sf < 0 ? -E.sf : E.sf;
    int st;
    E.ytop[0] = E.H - 700 - E.sys * E.pitch;
    E.ytop[1] = E.ytop[0] - 11 * SP;
    E.op_sys = op_n;
    for (st = 0; st < nstaves(); st++)
        op_add(OP_STAFF, 0, x0, E.ytop[st], x1, 0);
    if (nstaves() == 2) {
        op_glyph(GL_BRACE, x0 - 14, (E.ytop[0] + E.ytop[1] - 4 * SP) / 2);
        op_add(OP_LINE, 0, x0, E.ytop[1] - 4 * SP, x0, E.ytop[0]);
    }
    for (st = 0; st < nstaves(); st++) {
        int bass = clef_of(st);
        op_glyph(bass ? GL_BASS : GL_TREBLE, x0 + 110, E.ytop[st] - (bass ? 1 : 3) * SP);
        for (i = 0, x = x0 + 235; i < n; i++, x += SP)
            op_glyph(E.sf > 0 ? GL_SHARP : GL_FLAT, x, step_y(st, (E.sf > 0 ? KS : KF)[i] - (bass ? 14 : 0)));
        if (first) {
            op_number(E.beats, x + 10, E.ytop[st] - 2 * SP, SP);
            op_number(4, x + 10, E.ytop[st] - 4 * SP, SP);
        }
    }
    x = x0 + 235 + n * SP + (first ? 130 : 0);
    if (first) {                             /* the tempo: a quarter note = bpm */
        int32_t y = E.ytop[0] + 5 * SP;
        op_add(OP_HEAD, HD_FULL, x0 + 60, y, 1, 0);
        op_add(OP_LINE, 0, x0 + 100, y + 9, x0 + 100, y + 9 + 3 * SP);
        op_add(OP_LINE, 0, x0 + 160, y + 24, x0 + 220, y + 24);
        op_add(OP_LINE, 0, x0 + 220, y + 44, x0 + 160, y + 44);
        op_number(E.bpm, x0 + 260, y, 40);
    }
    if (E.page > 1u && !E.sys)
        op_number((int32_t)E.page, x1 - 80, E.H - 300, 40);
    E.xmus = E.xbar = x;
    E.pad = 90;
    E.bw = ((x1 - x) / E.perline - E.pad) / E.beats;
    E.bis = 0;
}

static void bar_open(void)
{
    if (E.in_bar)
        return;
    if (E.bis >= E.perline) {                /* the next system, the next page */
        if (++E.sys >= E.nsys) {
            E.sys = 0;
            E.page++;
            op_add(OP_PAGE, 0, 0, 0, 0, 0);
        }
        system_begin(0);
    }
    memset(E.acc, 99, sizeof E.acc);
    E.in_bar = 1;
}

static int32_t beat_x(int32_t b, int32_t t) { return E.xbar + E.pad + (b * 12 + t) * E.bw / 12; }

static void bar_close(void)
{
    int32_t w = E.pad + E.beats * E.bw;
    E.xbar += w;
    if (++E.bis >= E.perline)
        E.xbar = E.W - 420;                  /* (the division's rest) */
    op_add(OP_LINE, 0, E.xbar, E.ytop[0], E.xbar, E.ytop[nstaves() - 1] - 4 * SP);
    E.in_bar = 0;
    if (E.bar < BARS_MAX)
        E.barop[E.bar] = (uint16_t)op_n;
    E.bar++;
}

static void score_begin(int page_first)
{
    int32_t h;
    E.W = E.a3 ? 16158 : 11040;
    E.H = E.a3 ? 11040 : 7721;
    E.pitch = E.staves == ST_PIANO ? 1700 : 1150;
    h = E.staves == ST_PIANO ? 15 * SP : 4 * SP;
    E.nsys = (E.H - 700 - h - 350) / E.pitch + 1;
    E.perline = (E.a3 ? 24 : 16) / E.beats;
    E.sys = 0;
    E.page = 1;
    E.bar = 0;
    E.in_bar = E.full = 0;
    memset(E.pend, 0, sizeof E.pend);
    memset(E.last, 0, sizeof E.last);
    E.op_piece = op_n;
    if (page_first)
        op_add(OP_PAGE, 0, 0, 0, 0, 0);
    system_begin(1);
}

static void draw_rest(int st, int32_t x, int32_t len)   /* len in ticks: 3, 6, 12, 24; 48 a whole bar's */
{
    int32_t mid = E.ytop[st] - 2 * SP;
    if (len == 48)
        op_glyph(GL_BLOCK, x, mid + SP / 2);
    else if (len == 24)
        op_glyph(GL_BLOCK, x, mid);
    else
        op_glyph(len == 12 ? GL_REST4 : len >= 4 ? GL_REST8 : GL_REST16, x, mid);
}

/* a chord ready to draw: its heads in place */
typedef struct {
    int32_t n, x, lo, hi;                    /* lo, hi: the outer heads' y */
    int32_t step[CHN], alter[CHN], y[CHN], hx[CHN];
    uint8_t note[CHN];
} chord_t;

static void chord_place(chord_t *c, int st, const seg_t *s, int32_t x)
{
    int32_t i, j;
    c->n = s->n;
    c->x = x;
    for (i = 0; i < s->n; i++) {             /* low to high */
        for (j = i; j > 0 && c->note[j - 1] > s->note[i]; j--)
            c->note[j] = c->note[j - 1];
        c->note[j] = s->note[i];
    }
    for (i = 0; i < c->n; i++) {
        c->step[i] = spell(c->note[i], &c->alter[i]);
        c->y[i] = step_y(st, c->step[i]);
    }
    c->lo = c->y[0];
    c->hi = c->y[c->n - 1];
}
static int chord_up(const chord_t *c, int st)
{
    return c->lo + c->hi < 2 * (E.ytop[st] - 2 * SP);
}

/* the heads, accidentals, dots, ledger lines and ties of a chord; the stem is the caller's */
static void chord_heads(chord_t *c, int st, int type, int dot, int up, int tie)
{
    int32_t i, j, col = 0, top = E.ytop[st], bot = top - 4 * SP, y, off = 0, under = 0, right = 0, dot_y = 0;
    for (i = 0; i < c->n; i++) {             /* a second: its other head across the stem */
        int32_t k = up ? i : c->n - 1 - i, p = up ? k - 1 : k + 1;
        off = i && !off && (c->step[k] - c->step[p] == 1 || c->step[p] - c->step[k] == 1 || c->step[k] == c->step[p]);
        c->hx[k] = c->x + (off ? (up ? 78 : -78) : 0);
        if (off && up)
            right = 78;
        if (off && !up)                      /* (the accidentals clear of a head on the left) */
            under = 78;
    }
    for (y = top + SP; y <= c->hi; y += SP)
        op_add(OP_LINE, 0, c->x - 62, y, c->x + 62, y);
    for (y = bot - SP; y >= c->lo; y -= SP)
        op_add(OP_LINE, 0, c->x - 62, y, c->x + 62, y);
    if (tie)
        for (i = 0; i < c->n; i++)
            for (j = 0; j < E.last[st].n; j++)
                if (E.last[st].note[j] == c->note[i]) {
                    int32_t dir = c->n > 1 ? (i * 2 >= c->n ? 1 : -1) : E.last[st].up ? -1 : 1, x0 = E.last[st].x[j] + 24,
                            x1 = c->hx[i] - 24;
                    if (E.last[st].x[j] > c->hx[i]) {   /* over a line's end: the new line's half */
                        x0 = E.xmus + 10;
                    }
                    op_add(OP_TIE, 0, x0, c->y[i] + dir * 40, x1, dir);
                }
    for (i = c->n - 1; i >= 0; i--) {
        int32_t s = c->step[i], was;
        if (s >= 0 && s < 80) {
            was = E.acc[st][s] == 99 ? key_alter(s) : E.acc[st][s];
            if (was != c->alter[i] && !tie) {
                op_add(OP_GLYPH, c->alter[i] > 0 ? GL_SHARP : c->alter[i] < 0 ? GL_FLAT : GL_NATURAL,
                       c->x - 78 - col * 44 - under, c->y[i], 52, 0);
                E.acc[st][s] = (int8_t)c->alter[i];
                col = (col + 1) % 3;
            }
        }
    }
    for (i = 0; i < c->n; i++) {             /* the head on the stem's near end last: the pen goes on into the stem */
        int32_t k = up ? c->n - 1 - i : i;
        op_add(OP_HEAD, type, c->hx[k], c->y[k], up ? 1 : -1, 0);
        if (dot) {                           /* (in a space: a line's note above it; two notes' own one, once) */
            y = c->y[k] + ((c->step[k] - (clef_of(st) ? 18 : 30)) & 1 ? 0 : SP / 2);
            if (!i || y != dot_y)
                op_glyph(GL_DOT, c->x + 74 + right, y);
            dot_y = y;
        }
    }
    E.last[st].n = (uint8_t)c->n;
    E.last[st].up = (uint8_t)up;
    for (i = 0; i < c->n; i++) {
        E.last[st].note[i] = c->note[i];
        E.last[st].x[i] = (int16_t)c->hx[i];
        E.last[st].y[i] = (int16_t)c->y[i];
    }
}
static int32_t stem_x(const chord_t *c, int up) { return c->x + (up ? 40 : -40); }
static void stem_to(const chord_t *c, int up, int32_t y)
{
    int32_t x = stem_x(c, up), y0 = up ? c->lo + 9 : c->hi - 9;
    op_add(OP_LINE, 0, x, y0, x, y);
}

/* one chord with its own stem. len in ticks (trip: 4 an eighth, 8 a quarter) */
static void draw_chord(int st, const seg_t *s, int32_t x, int32_t len, int trip)
{
    chord_t c;
    int up, half = len == 24 || len == 36, whole = len == 48;
    int dot = !trip && (len == 9 || len == 18 || len == 36);
    int32_t e;
    chord_place(&c, st, s, x);
    up = chord_up(&c, st);
    chord_heads(&c, st, whole ? HD_WHOLE : half ? HD_HALF : HD_FULL, dot, up, s->tie);
    if (whole)
        return;
    e = up ? c.hi + 7 * SP / 2 : c.lo - 7 * SP / 2;
    if (up && e < E.ytop[st] - 2 * SP)       /* (far ledger lines: the stem reaches the middle line) */
        e = E.ytop[st] - 2 * SP;
    if (!up && e > E.ytop[st] - 2 * SP)
        e = E.ytop[st] - 2 * SP;
    stem_to(&c, up, e);
    if (len == 3 || (len < 12 && !(trip && len == 8)))
        op_add(OP_GLYPH, len == 3 ? GL_FLAG16 : GL_FLAG8, stem_x(&c, up), e, SP, !up);
}

/* chords under one beam (their lengths in ticks) */
static void draw_beam(int st, const seg_t *const *s, const int32_t *x, uint32_t n, int trip)
{
    chord_t c[4] = {{0}};
    uint32_t i;
    int32_t sum = 0, up, y1, yn, x1, xn, dy, base = 0, d;
    for (i = 0; i < n; i++) {
        chord_place(&c[i], st, s[i], x[i]);
        sum += c[i].lo + c[i].hi - 2 * (E.ytop[st] - 2 * SP);
    }
    up = sum < 0;
    y1 = up ? c[0].hi : c[0].lo, yn = up ? c[n - 1].hi : c[n - 1].lo;
    x1 = stem_x(&c[0], up), xn = stem_x(&c[n - 1], up);
    dy = clamp(yn - y1, -SP, SP);
#define BEAM_AT(xx) (base + dy * ((xx) - x1) / (xn - x1))
    for (i = 0; i < n; i++) {
        d = (up ? c[i].hi + 3 * SP : c[i].lo - 3 * SP) - dy * (stem_x(&c[i], up) - x1) / (xn - x1);
        if (!i || (up ? d > base : d < base))
            base = d;
    }
    for (i = 0; i < n; i++) {
        chord_heads(&c[i], st, HD_FULL, !trip && s[i]->t1 - s[i]->t0 == 9, up, s[i]->tie);
        stem_to(&c[i], up, BEAM_AT(stem_x(&c[i], up)));
    }
    d = up ? 16 + 2 : 2;                     /* the beam's thickness: towards the heads */
    op_add(OP_LINE, d, xn, BEAM_AT(xn), x1, BEAM_AT(x1));
    for (i = 0; i < n && !trip; i++) {       /* the sixteenths' second beam, a stub for one alone */
        int32_t in = up ? -42 : 42, a = stem_x(&c[i], up), b;
        if (s[i]->t1 - s[i]->t0 != 3)
            continue;
        if (i + 1u < n && s[i + 1u]->t1 - s[i + 1u]->t0 == 3)
            b = stem_x(&c[i + 1u], up);
        else if (i && s[i - 1u]->t1 - s[i - 1u]->t0 == 3)
            continue;
        else
            b = i ? a - SP : a + SP;
        op_add(OP_LINE, d, a, BEAM_AT(a) + in, b, BEAM_AT(b) + in);
    }
    if (trip)
        op_add(OP_GLYPH, GL_NUM0 + 3, (x1 + xn) / 2 - 14, BEAM_AT((x1 + xn) / 2) + (up ? 22 : -22 - 48), 24, 0);
#undef BEAM_AT
}

/* the segments of a beat from the first one on: rests, single chords, beams */
static void draw_group(int st, int32_t b, const beat_t *bt, uint32_t from)
{
    uint32_t i = from, j;
    int beamed3 = 0;
    while (i < bt->n) {
        const seg_t *s = &bt->s[i];
        int32_t len = s->t1 - s->t0;
        if (!s->n) {
            if (len == 9) {
                draw_rest(st, beat_x(b, s->t0), 6);
                draw_rest(st, beat_x(b, s->t0 + 6), 3);
            } else
                draw_rest(st, beat_x(b, s->t0), bt->trip && len == 8 ? 12 : len);
            i++;
            continue;
        }
        for (j = i; j < bt->n && bt->s[j].n && bt->s[j].t1 - bt->s[j].t0 < (bt->trip ? 8 : 12); j++)
            ;
        if (j - i >= 2u) {
            const seg_t *q[4];
            int32_t x[4];
            uint32_t k;
            if (j - i > 4u)
                j = i + 4u;
            for (k = 0; k < j - i; k++) {
                q[k] = &bt->s[i + k];
                x[k] = beat_x(b, q[k]->t0);
            }
            draw_beam(st, q, x, j - i, bt->trip);
            beamed3 = 1;
            i = j;
        } else {
            draw_chord(st, s, beat_x(b, s->t0), len, bt->trip);
            i++;
        }
    }
    if (bt->trip && !beamed3)                /* a triplet without a beam: its 3 above the staff */
        op_add(OP_GLYPH, GL_NUM0 + 3, beat_x(b, 5), E.ytop[st] + 2 * SP, 24, 0);
}

static void pend_flush(int st)               /* what waited for its length, drawn */
{
    int32_t b = E.pend[st].beat, n = E.pend[st].len;
    if (!E.pend[st].on)
        return;
    E.pend[st].on = 0;
    if (!E.pend[st].rest) {
        draw_chord(st, &E.pend[st].s, beat_x(b, 0), n * 12, 0);
        return;
    }
    if (n == E.beats) {
        draw_rest(st, E.xbar + (E.pad + E.beats * E.bw) / 2, 48);
        return;
    }
    while (n > 0) {
        int two = n >= 2 && !(b & 1) && E.beats == 4;
        draw_rest(st, beat_x(b, 0), two ? 24 : 12);
        b += two ? 2 : 1;
        n -= two ? 2 : 1;
    }
}

/* beat b of the open bar on staff st */
static void score_beat(int st, int32_t b, const beat_t *bt)
{
    uint32_t from = 0;
    const seg_t *s = &bt->s[0];
    int whole = bt->n == 1u && s->t0 == 0 && s->t1 == 12;
    if (E.pend[st].on) {
        if (E.pend[st].rest ? whole && !s->n : whole && s->n && s->tie) {
            E.pend[st].len++;
            goto end;
        }
        if (!E.pend[st].rest && s->n && s->tie && !bt->trip && s->t1 == 6 && E.pend[st].len == 1) {
            E.pend[st].on = 0;               /* a dotted quarter */
            draw_chord(st, &E.pend[st].s, beat_x(E.pend[st].beat, 0), 18, 0);
            from = 1;
        } else
            pend_flush(st);
    }
    if (whole) {
        E.pend[st].on = 1;
        E.pend[st].rest = !s->n;
        E.pend[st].beat = (uint8_t)b;
        E.pend[st].len = 1;
        E.pend[st].s = *s;
    } else
        draw_group(st, b, bt, from);
end:
    if (b == E.beats - 1)
        pend_flush(st);
}

/* ============================================================= recorder === */
#define RN 128u
static struct {
    struct {
        int32_t on, off;                     /* 1/960 beat; off NONE: it sounds */
        uint8_t note, used;
    } r[RN];
    uint32_t w;
    int32_t beat;                            /* the next beat to write down */
    int32_t silent, empties;                 /* silent beats of this bar so far, whole silent bars before it */
    uint8_t grid;                            /* GR_* */
    uint8_t any;                             /* something is on paper */
    struct {                                 /* a staff's chord that may sound on */
        uint8_t n, note[CHN], idx[CHN];
    } h[2];
} R;
enum { GR_8, GR_8T, GR_16, GR_16T, NGR };
#define NONE 0x7FFFFFFF

static int32_t rec_margin(void) { return R.grid <= GR_8T ? 240 : 120; }   /* half a step: when a beat's notes are in */
static void rec_begin(void)
{
    uint8_t g = R.grid;
    memset(&R, 0, sizeof R);
    R.grid = g;
}
static void rec_on(int32_t note, int32_t t)
{
    uint32_t i = R.w++ % RN;
    if (t < 0)                               /* (just before the first beat; in the count-in: not written) */
        t = t > -240 ? 0 : NONE;
    R.r[i].on = t;
    R.r[i].off = NONE;
    R.r[i].note = (uint8_t)note;
    R.r[i].used = t == NONE;
}
static void rec_off(int32_t note, int32_t t)
{
    uint32_t k;
    for (k = 1; k <= RN && k <= R.w; k++) {
        uint32_t i = (R.w - k) % RN;
        if (R.r[i].note == note && R.r[i].off == NONE) {
            R.r[i].off = t;
            return;
        }
    }
}
static int staff_of(int32_t note) { return E.staves == ST_PIANO && note < 60 ? 1 : 0; }

static int32_t slot(int32_t x, int32_t step)
{
    int32_t q = (x + step / 2 + 960) / step - 960 / step;
    return q < 0 ? 0 : q >= 960 / step ? 960 / step - 1 : q;
}

/* beat R.beat of staff st as segments; 1: something sounds */
static int rec_staff(int st, beat_t *bt)
{
    int32_t t0 = R.beat * 960, lo = t0 - rec_margin(), hi = lo + 960, step = R.grid <= GR_8T ? 480 : 240;
    int32_t on[24], nt[24], es = 0, et = 0, i, j, n = 0, at[24], first = 12, x = -NONE;
    uint32_t seen = 0;
    uint8_t ix[24];
    memset(bt, 0, sizeof *bt);
    for (i = 0; i < (int32_t)RN && i < (int32_t)R.w; i++)
        if (!R.r[i].used && R.r[i].on < hi && staff_of(R.r[i].note) == st && n < 24) {
            (void)lo;
            on[n] = R.r[i].on - t0;
            nt[n] = R.r[i].note;
            ix[n++] = (uint8_t)i;
            R.r[i].used = 1;
        }
    for (i = 0; i < n; i++) {
        int32_t s = on[i] - slot(on[i], step) * step, t = on[i] - slot(on[i], 320) * 320;
        es += s * s / 16, et += t * t / 16;
        seen |= 1u << slot(on[i], 320);
    }
    bt->trip = (R.grid & 1u) && (seen & 6u) && (seen & (seen - 1u) || !(seen & 1u)) && et * 2 < es;
    for (i = 0; i < n; i++) {
        at[i] = bt->trip ? slot(on[i], 320) * 4 : slot(on[i], step) * step / 80;
        if (at[i] < first)
            first = at[i];
    }
    /* the chord from before: how far it sounds into this beat (ticks) */
    for (i = 0; i < R.h[st].n; i++) {
        int32_t off = R.r[R.h[st].idx[i]].off;
        off = off == NONE ? 99 : (off - t0) / 80;
        if (off > x)
            x = off;
    }
    if (R.h[st].n && first && x > (first < 12 ? first / 2 : 4)) {
        seg_t *s = &bt->s[bt->n++];
        s->t1 = (uint8_t)(first < 12 || x > 8 ? first : 6);
        s->n = R.h[st].n;
        s->tie = 1;
        memcpy(s->note, R.h[st].note, CHN);
        if (s->t1 < first) {
            bt->s[bt->n++] = (seg_t){.t0 = 6, .t1 = 12};
            R.h[st].n = 0;
        }
    } else {
        R.h[st].n = 0;
        if (first)
            bt->s[bt->n++] = (seg_t){.t0 = 0, .t1 = (uint8_t)first};
    }
    while (first < 12) {                     /* the beat's own chords, each up to the next */
        int32_t next = 12;
        seg_t *s = &bt->s[bt->n++];
        s->t0 = (uint8_t)first;
        R.h[st].n = 0;
        for (i = 0; i < n; i++) {
            if (at[i] > first && at[i] < next)
                next = at[i];
            if (at[i] != first)
                continue;
            for (j = 0; j < s->n && s->note[j] != nt[i]; j++)
                ;
            if (j < s->n)
                R.h[st].idx[j] = ix[i];
            else if (s->n < CHN) {
                s->note[s->n] = R.h[st].note[s->n] = (uint8_t)nt[i];
                R.h[st].idx[s->n++] = ix[i];
            }
        }
        R.h[st].n = s->n;
        s->t1 = (uint8_t)next;
        first = next;
    }
    for (i = 0; i < bt->n; i++)
        if (bt->s[i].n)
            return 1;
    return 0;
}

static void rec_beat(void)                   /* the next beat onto paper */
{
    static const beat_t REST = {.s = {{.t1 = 12}}, .n = 1};
    beat_t bt[2];
    int32_t b = R.beat % E.beats, i;
    int st, any = 0;
    for (st = 0; st < nstaves(); st++)
        any |= rec_staff(st, &bt[st]);
    R.beat++;
    if (!any && !E.in_bar) {                 /* silence is written once something follows it */
        if (++R.silent == E.beats) {
            R.silent = 0;
            R.empties++;
        }
        return;
    }
    if (!E.in_bar) {
        for (; R.empties > 0; R.empties--)
            if (R.any) {                     /* (none before the first note) */
                bar_open();
                for (i = 0; i < E.beats; i++)
                    for (st = 0; st < nstaves(); st++)
                        score_beat(st, i, &REST);
                bar_close();
            }
        bar_open();
        for (i = 0; i < R.silent; i++)
            for (st = 0; st < nstaves(); st++)
                score_beat(st, i, &REST);
        R.silent = 0;
        R.any = 1;
    }
    for (st = 0; st < nstaves(); st++)
        score_beat(st, b, &bt[st]);
    if (b == E.beats - 1)
        bar_close();
}
static void rec_run(int32_t now)             /* every beat that is over */
{
    while (now >= (R.beat + 1) * 960 + rec_margin() && !E.full)
        rec_beat();
}
static void rec_end(int32_t now)             /* the last bar filled up, the final bar line */
{
    uint32_t i;
    int more = 1;
    for (i = 0; i < RN; i++)
        if (R.r[i].off == NONE)
            R.r[i].off = now;
    while (more && !E.full) {
        more = 0;
        for (i = 0; i < RN && i < R.w; i++)
            if (!R.r[i].used || (R.r[i].off > R.beat * 960 + 320 && R.r[i].off <= now && R.r[i].on != NONE))
                more = 1;
        if (more)
            rec_beat();
    }
    while (E.in_bar && !E.full)
        rec_beat();
    if (R.any)
        op_add(OP_LINE, -2, E.xbar + 26, E.ytop[0], E.xbar + 26, E.ytop[nstaves() - 1] - 4 * SP);
}
