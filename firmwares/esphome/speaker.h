/* SPDX-License-Identifier: GPL-3.0-only */
/* The Bluetooth speaker: the FM-1's sound sent to a speaker or headphones (plat.h plat_bta_*: A2DP), beside the Wi-Fi on the
 * one radio. Its page lists the speakers known and the ones around. Bluetooth is on only while that page is up or a speaker
 * is connected: otherwise the radio is the Wi-Fi's alone. A speaker that drops out is called again a few times.
 * Included by app.c after `ui` and page_to. */
#define SPK_ROWS 12u                     /* 4 remembered and 8 found (the platform's) */
#define SPK_TRIES 5u
static struct {
    uint8_t row, seen;                   /* seen: the state last looked at */
    uint8_t tries;                       /* calls left to a speaker that dropped out */
    uint8_t wait;                        /* asked to connect, no sound yet */
    uint32_t t_state, t_try;
    const char *why;                     /* what became of the last connection, 0: nothing to say */
} sp;

static int spk_linked(int st) { return st == PLAT_BTA_LINKED || st == PLAT_BTA_SETUP || st == PLAT_BTA_STREAMING; }
static int spk_busy(int st) { return st == PLAT_BTA_PAGING || spk_linked(st); }

/* row r of the list: 1 + i remembered device i, -1 - i found device i, 0 none. A found one that is known is not repeated */
static int spk_row(uint32_t r, char *name)
{
    char k[17];
    int i, j;
    for (i = 0; plat_bta_known(i, name); i++)
        if (!r--)
            return 1 + i;
    for (i = 0; plat_bta_found(i, name); i++) {
        for (j = 0; plat_bta_known(j, k) && !same(k, name); j++) {
        }
        if (!plat_bta_known(j, k) && !r--)
            return -1 - i;
    }
    return 0;
}
static void spk_open(void)               /* the page comes up: Bluetooth on, and look around */
{
    sp.row = 0;
    sp.why = 0;
    if (plat_bta_state() == PLAT_BTA_OFF) {
        plat_bta_on(1);
        plat_bta_scan(1);
    }
}
static void spk_choose(void)             /* SEL: connect the one at the cursor, or let it go */
{
    char s[17];
    const int st = plat_bta_state(), r = spk_row(sp.row, s);
    sp.tries = 0;
    sp.why = 0;
    if (r == 1 && (spk_busy(st) || sp.wait)) {
        sp.wait = 0;
        plat_bta_hangup();
        return;
    }
    if (!r)
        return;
    if (r > 0)
        (void)plat_bta_reconnect(r - 1);
    else
        plat_bta_pick(-1 - r);
    sp.wait = 1;
    sp.row = 0;                          /* (it is the first of the known ones now) */
}
static void spk_forget(void)             /* OCT-: a known one out of the list */
{
    char s[17];
    const int r = spk_row(sp.row, s);
    if (r <= 0)
        return;
    if (r == 1) {
        sp.tries = sp.wait = 0;
        if (spk_busy(plat_bta_state()))
            plat_bta_hangup();
    }
    plat_bta_forget(r - 1);
    if (sp.row && !spk_row(sp.row, s))
        sp.row--;
}
static void spk_poll(uint32_t now)       /* every frame */
{
    const int st = plat_bta_state(), lost = plat_bta_lost();
    char s[17];
    if (st != sp.seen) {
        sp.seen = (uint8_t)st;
        sp.t_state = now;
        if (st == PLAT_BTA_STREAMING) {
            sp.tries = sp.wait = 0;
            sp.why = 0;
            if (plat_bta_known(0, s))
                app_say("SPEAKER", s);
        }
    }
    if (st == PLAT_BTA_OFF)
        return;
    if (lost == PLAT_BTA_LOST_STREAMING) {
        app_say("SPEAKER", "LOST");
        sp.why = "Connection lost";
        sp.tries = SPK_TRIES;
        sp.t_try = now;
    } else if (lost != PLAT_BTA_LOST_NONE) {
        sp.why = "Connecting failed";
    }
    if (spk_busy(st))
        return;
    if (st == PLAT_BTA_REFUSED) {        /* (the link is still up: let it go) */
        if (now - sp.t_state >= 3000u) {
            sp.why = "The speaker refuses";
            sp.wait = 0;
            plat_bta_hangup();
        }
        return;
    }
    if (sp.tries && now - sp.t_try >= 25000u) {
        sp.tries--;
        sp.t_try = now;
        (void)plat_bta_reconnect(0);
        return;
    }
    /* at rest. After a first pairing the platform calls the speaker again by itself, some seconds later: wait for that */
    if (st == PLAT_BTA_SCANNING || now - sp.t_state < 7000u)
        return;
    if (sp.wait) {
        sp.wait = 0;
        if (!sp.why)
            sp.why = "No answer";
    }
    if (ui.page == PG_SPK) {
        plat_bta_scan(2);                /* look again, the list kept */
    } else if (!sp.tries) {
        plat_bta_on(0);                  /* the radio is the Wi-Fi's again */
    }
}
static const char *spk_status(int st)
{
    if (st == PLAT_BTA_STREAMING)
        return "Playing on the speaker";
    if (spk_busy(st) || (sp.wait && !sp.why))
        return "Connecting ...";
    if (sp.tries)
        return "Speaker lost, trying again";
    if (sp.why)
        return sp.why;
    return "Put the speaker in pairing mode";
}
static void draw_speakers(void)
{
    char s[17];
    uint32_t i;
    const int st = plat_bta_state();
    int at = 0;
    while (sp.row && !spk_row(sp.row, s))
        sp.row--;
    cv_begin(240, 112, C_BLACK);
    for (i = 0; i < 4u; i++) {           /* four rows round the one chosen */
        const uint32_t r = (sp.row > 3u ? sp.row - 3u : 0u) + i;
        const int32_t y = 4 + (int32_t)i * 26;
        const int d = spk_row(r, s);
        const char *tag = d == 1 && st == PLAT_BTA_STREAMING ? "PLAYING" : d > 0 ? "KNOWN" : "NEW";
        if (!d)
            break;
        if (r == sp.row) {
            at = d;
            cv_rect(4, y, 232, 24, C_LINE);
        }
        cv_text(12, y + 3, &FONT_S, s, r == sp.row ? C_WHITE : C_GRAY);
        cv_text(228 - text_w(&FONT_XS, tag), y + 7, &FONT_XS, tag, d > 0 ? C_HI : C_GRAY);
    }
    if (!i)
        text_mid(40, &FONT_B, "finding speakers ...", C_WHITE);
    cv_blit(0, 28);
    cv_begin(240, 100, C_BLACK);
    cv_rect(0, 0, 240, 1, C_LINE);
    text_mid(10, &FONT_S, spk_status(st), st == PLAT_BTA_STREAMING ? RGB(80, 220, 120) : C_HI);
    text_mid(36, &FONT_S, at == 1 && (spk_busy(st) || sp.wait) ? "SELECT pick   SEL stop" : "SELECT pick   SEL connect", C_WHITE);
    text_mid(58, &FONT_S, at > 0 ? "OCT- forget   HOME back" : "HOME back", C_WHITE);
    text_mid(84, &FONT_XS, "TRIAL: WI-FI AND BLUETOOTH TOGETHER", C_GRAY);
    cv_blit(0, 140);
}
