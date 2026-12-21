/* SPDX-License-Identifier: MPL-2.0 */
/* PARTITUUR: the ops to an HP 7475A as HP-GL, over one of two cables:
 *   direct     a USB-to-serial adapter on the FM-1's port (usbser.h; the adapter needs power from a hub)
 *   computer   the page site/plotter on a computer: SysEx F0 7D 50 01 <HP-GL, 7 bit> F7 out, 7D 50 02 <the plotter's
 *              answers> and 7D 50 03 <1: its serial port is open> (once a second) in; 7D 50 04 answers it
 * The plotter's buffer (1024 bytes) is watched by asking for its room (ESC.B, answered at once: "n CR"), so three wires do:
 * no hardware handshake is counted on. An op goes out whole; after a lost cable the op under way is drawn again. */
enum { LK_USB, LK_HOST };                    /* set.link: through a computer, direct */
enum { PS_NONE, PS_ASK, PS_OK, PS_MUTE };
#define TXN 2048u
static struct {
    uint8_t st, asked, tries, pen, wait_page, used, init, quit, is_op;
    uint8_t in_n;
    int32_t in_v, credit, room;
    uint32_t t_ask, t_tok, t_idle, tok;
    uint32_t op;                             /* the op in tx, or the next one */
    uint32_t n, pos;
    char tx[TXN];
    int32_t cx, cy;
    uint8_t cdown;                           /* 0 up, 1 down (a relative run of points open), 2 not known */
    uint32_t sent;
} P;
static struct {
    uint32_t t_open, t_beat;                 /* the page's last sign of life */
    uint8_t open, seen;
    uint8_t q[64];
    volatile uint32_t w, r;
} BR;

/* ------------------------------------------------------------------ links --- */
#ifdef PLAT_HOST
/* the simulator's plotter ("expect plotter 1"): a 1024-byte buffer drawn empty at 500 bytes a second, ESC.B answered;
 * everything it gets into the file $PARTITUUR_OUT */
static struct {
    uint8_t on, esc;
    float fill;
    uint32_t t, max;
    char out[8];
    uint32_t on_n, oi;
    void *f;
} VP;
static void vp_put(char c, uint32_t now)
{
    VP.fill -= (float)(now - VP.t) * 0.5f;
    VP.t = now;
    if (VP.fill < 0)
        VP.fill = 0;
    if (VP.esc == 1u && c == '.')
        VP.esc = 2;
    else if (VP.esc == 2u) {
        VP.esc = 0;
        if (c == 'B') {
            int_text(1024 - (int32_t)VP.fill, VP.out);
            text_cat(VP.out, "\r");
            VP.on_n = (uint32_t)strlen(VP.out);
            VP.oi = 0;
        }
    } else if (c == 27)
        VP.esc = 1;
    else {
        VP.fill += 1.0f;
        if ((uint32_t)VP.fill > VP.max)
            VP.max = (uint32_t)VP.fill;
#ifndef PLAT_WEB
        if (!VP.f && getenv("PARTITUUR_OUT"))
            VP.f = fopen(getenv("PARTITUUR_OUT"), "w");
        if (VP.f)
            fputc(c, (FILE *)VP.f), fflush((FILE *)VP.f);
#endif
    }
}
#endif

static int lk_up(uint32_t now)
{
#ifdef PLAT_HOST
    if (VP.on)
        return 1;
#endif
    if (set.link == LK_HOST) {
#ifndef PLAT_HOST
        return us_up();
#else
        return 0;
#endif
    }
    return BR.open && now - BR.t_open < 3500u;
}
static int lk_read(void)
{
    int c = -1;
#ifdef PLAT_HOST
    if (VP.on)
        return VP.oi < VP.on_n ? VP.out[VP.oi++] : -1;
#endif
    if (set.link == LK_HOST) {
#ifndef PLAT_HOST
        c = us_read();
        return c < 0 ? c : c & 0x7F;
#endif
    } else if (BR.r != BR.w)
        c = BR.q[BR.r++ % sizeof BR.q];
    return c;
}
static int lk_write(const char *p, uint32_t n)   /* n <= 48; -1: not now */
{
    uint8_t f[56];
#ifdef PLAT_HOST
    if (VP.on) {
        uint32_t i;
        for (i = 0; i < n; i++)
            vp_put(p[i], plat_ms());
        return 0;
    }
#else
    if (set.link == LK_HOST)
        return us_write((const uint8_t *)p, n);
#endif
    if (plat_sysex_room() < n + 6u)
        return -1;
    f[0] = 0xF0, f[1] = 0x7D, f[2] = 0x50, f[3] = 1;
    memcpy(f + 4, p, n);
    f[4 + n] = 0xF7;
    return plat_sysex_send(f, n + 5u);
}

int app_sysex(const uint8_t *p, uint32_t n)  /* the page on the computer */
{
    static const uint8_t HERE[] = {0xF0, 0x7D, 0x50, 0x04, 0xF7};
    uint32_t i;
    if (n < 3u || p[0] != 0x7Du || p[1] != 0x50u)
        return 0;
    if (p[2] == 2u)
        for (i = 3; i < n; i++)
            BR.q[BR.w++ % sizeof BR.q] = p[i];
    else if (p[2] == 3u) {
        BR.open = n > 3u && p[3];
        BR.t_open = plat_ms();
        if (plat_sysex_room() >= sizeof HERE)
            (void)plat_sysex_send(HERE, sizeof HERE);
    }
    return 1;
}

/* ----------------------------------------------------------------- HP-GL --- */
static void tx_s(const char *s)
{
    while (*s && P.n < TXN - 1u)
        P.tx[P.n++] = *s++;
}
static void tx_i(int32_t v)
{
    char b[12];
    int_text(v, b);
    tx_s(b);
}
static void hp_up(void)
{
    if (P.cdown == 1u)
        tx_s(";");
    if (P.cdown)
        tx_s("PU;");
    P.cdown = 0;
}
static void hp_mv(int32_t x, int32_t y)
{
    if (x == P.cx && y == P.cy)              /* there already: the pen stays as it is */
        return;
    hp_up();
    tx_s("PA");
    tx_i(x);
    tx_s(",");
    tx_i(y);
    tx_s(";");
    P.cx = x, P.cy = y;
}
static void hp_ln(int32_t x, int32_t y)      /* relative while down: shorter, 9600 baud is slow */
{
    if (x == P.cx && y == P.cy)
        return;
    tx_s(P.cdown == 1u ? "," : "PD;PR");
    P.cdown = 1;
    tx_i(x - P.cx);
    tx_s(",");
    tx_i(y - P.cy);
    P.cx = x, P.cy = y;
}
static const sink_t HPGL = {hp_mv, hp_ln};

static void pl_start(void)                   /* the plotter as it is after its cable came up: nothing known */
{
    static const char *const VS[3] = {"", "VS20;", "VS10;"};
    tx_s(";IN;");
    tx_s(VS[set.speed]);
    P.pen = 0;
    P.cdown = 2;
    P.cx = P.cy = -1;
    P.init = 0;
}
static void pl_pen(uint32_t pen)
{
    if (P.pen == pen)
        return;
    hp_up();
    tx_s("SP");
    tx_i((int32_t)pen);
    tx_s(";");
    P.pen = (uint8_t)pen;
}

/* the next op into tx; 0: nothing to do now */
static int pl_next(uint32_t now)
{
    if (P.wait_page)
        return 0;
    if (P.op >= op_n) {                      /* all drawn: the pen up, and into the carousel after a while (it dries) */
        if (!P.t_idle)
            P.t_idle = now | 1u;
        if (P.cdown) {
            hp_up();
            return 1;
        }
        if (P.pen && now - P.t_idle > 15000u) {
            pl_pen(0);
            return 1;
        }
        return 0;
    }
    P.t_idle = 0;
    if (ops[P.op].k == OP_PAGE) {
        if (P.used) {                        /* the sheet is full: the pen away, wait for the player */
            pl_pen(0);
            P.cx = P.cy = -1;
            tx_s("PA0,");
            tx_i(E.H);
            tx_s(";");
            P.wait_page = 1;
        }
    } else {
        P.used = 1;
        pl_pen(ops[P.op].k == OP_STAFF || set.pens == 0 ? 1u : 2u);
        op_draw(&ops[P.op], &HPGL);
    }
    return 1;
}

static void pl_page(void)                    /* the player: a new sheet is in */
{
    P.wait_page = 0;
    P.used = 0;
    P.init = 1;
}
static void pl_cancel(void)                  /* nothing more to draw; what the plotter holds, it draws */
{
    P.op = op_n;
    P.wait_page = 0;
    P.quit = 1;
}

static void pl_task(uint32_t now)
{
    int c;
    if (!lk_up(now)) {
        P.st = PS_NONE;
        if (P.is_op && P.pos < P.n && P.op)  /* the op under way again, from its start */
            P.op--;
        P.pos = P.n = 0;
        P.asked = P.is_op = 0;
        return;
    }
    if (P.st == PS_NONE) {
        if (lk_write("\33.(\33.R", 6) < 0)
            return;
        P.st = PS_ASK;
        P.tries = P.asked = P.in_n = 0;
        P.in_v = P.credit = 0;
        P.t_ask = now - 1000u;
        P.t_tok = now;
        P.tok = 0;
        P.n = P.pos = 0;
        P.init = 1;
    }
    while ((c = lk_read()) >= 0) {
        if (c >= '0' && c <= '9' && P.in_n < 5u) {
            P.in_v = P.in_v * 10 + c - '0';
            P.in_n++;
        } else if (c == '\r') {
            if (P.in_n && P.asked) {
                P.room = P.in_v;
                P.credit = P.in_v - 96;      /* (never its last bytes: DTR would drop, and a wrong count costs nothing) */
                P.asked = P.tries = 0;
                P.st = PS_OK;
            }
            P.in_n = 0;
            P.in_v = 0;
        }
    }
    P.tok += (now - P.t_tok) * 9u;           /* 9600 baud: 960 bytes a second; ours 900, the adapter's own buffer empty */
    P.t_tok = now;
    if (P.tok > 1280u)
        P.tok = 1280u;
    if (P.asked && now - P.t_ask > 1500u) {
        P.asked = 0;
        P.in_n = 0;
        P.in_v = 0;
        if (P.tries < 100u && ++P.tries >= 3u)
            P.st = PS_MUTE;
    }
    if (P.pos >= P.n) {                      /* sent: the next */
        P.n = P.pos = 0;
        P.is_op = 0;
        if (P.init)
            pl_start();
        else if (P.op < op_n && !P.wait_page && !P.quit) {
            if (pl_next(now)) {
                P.op++;
                P.is_op = !P.wait_page;
            }
        } else {
            P.quit = 0;
            (void)pl_next(now);
        }
    }
    if (!P.asked && now - P.t_ask >= 250u && (P.st != PS_OK || (P.credit < 200 && P.pos < P.n) || now - P.t_ask > 5000u)) {
        if (lk_write("\33.B", 3) == 0) {
            P.asked = 1;
            P.in_n = 0;
            P.in_v = 0;
            P.t_ask = now;
            P.credit = 0;                    /* (its answer counts what came before the question: nothing more until then) */
        }
        return;
    }
    if (P.st == PS_OK && P.pos < P.n && P.credit > 0) {
        uint32_t k = P.n - P.pos;
        if (k > 48u)
            k = 48u;
        if (k > (uint32_t)P.credit)
            k = (uint32_t)P.credit;
        if (k * 10u > P.tok)
            return;
        if (lk_write(P.tx + P.pos, k) == 0) {
            P.pos += k;
            P.credit -= (int32_t)k;
            P.tok -= k * 10u;
            P.sent += k;
        }
    }
}
