/* SPDX-License-Identifier: MPL-2.0 */
/* Nonstop: a techno set for hours. The FM-1 composes (gen.h) and plays (synth.h) two decks; the player mixes, or the
 * sequencer does (seq.h). This file is the hands and the eyes: keys, knobs, screens, and the main loop's half of the
 * composing (a track is made here, the render takes it at a bar line).
 * Part of the unity build (base/device/unity.c, base/host/plat_host.c), after the platform: gfx.c and announce.c are
 * in scope. */
#include "gen.h"
#include "synth.h"
#include "seq.h"

/* ------------------------------------------------------------- helpers --- */
static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}
static void int_cat(char *d, int32_t v)
{
    char t[14];
    int_text(v, t);
    text_cat(d, t);
}

/* -------------------------------------------- settings and the crate --- */
#define SET_MAGIC 0x31534E4Eu            /* "NNS1" */
#define CRATE 12u
#define FXN 7u
enum { F_FILT, F_ECHO, F_HALL, F_DRIVE, F_FLANG, F_CRUSH, F_PUMP };
static const uint16_t MINUTES[] = {30, 60, 90, 120, 180, 240, 360, 480};
#define NMIN (sizeof MINUTES / sizeof MINUTES[0])
static struct {
    uint32_t magic, seed;                /* seed: the number of the next track (fresh_seed) */
    uint8_t style, bpm, energy, minutes, len, mixlen, mode, autop, pump, drive, ver, rsv;
    track_id crate[CRATE];
} set;
static uint8_t set_dirty, want_save;

static int id_ok(const track_id *id)
{
    return id->used == 1u && id->style < NSTYLE && id->root < 12u && id->len < NLEN;
}
static void settings_load(void)
{
    uint32_t i;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC
        && (set.ver >= 3u || (set.style = (uint8_t)(set.style == (set.ver == 2u ? 10u : set.ver ? 8u : 6u) ? NSTYLE : set.style), 1))   /* (0.2: six styles, 0.3: eight, 0.4: ten) */
        && set.style <= NSTYLE
        && (!set.bpm || (set.bpm >= 110u && set.bpm <= 155u)) && set.energy <= 100u && set.minutes < NMIN && set.len < NLEN
        && set.mixlen < 3u && set.mode < 2u && set.autop < 2u && set.pump <= 50u && set.drive <= 50u) {
        for (i = 0; i < CRATE; i++)
            if (!id_ok(&set.crate[i]))
                set.crate[i].used = 0;
        set.ver = 3;
        return;
    }
    set.magic = SET_MAGIC;
    set.ver = 3;
    set.seed = 1;
    set.style = NSTYLE;                  /* any */
    set.bpm = set.energy = 0;            /* by itself */
    set.minutes = 3;                     /* two hours */
    set.len = LEN_NORMAL;
    set.mixlen = 1;
    set.mode = MO_TRACKS;
    set.autop = 1;
    set.pump = 32;
    set.drive = 0;
    for (i = 0; i < CRATE; i++)
        set.crate[i].used = 0;
}
static int settings_save(void)
{
    if (plat_store_save(OBJ_SETTINGS, &set, sizeof set))
        return 0;
    set_dirty = want_save = 0;
    return 1;
}
static void settings_apply(void)
{
    S.bpm = set.bpm;
    S.energy = set.energy;
    S.minutes = MINUTES[set.minutes];
    S.mixlen = (uint8_t)(1u << set.mixlen);
    S.pump = set.pump;
    S.drive = set.drive;
    S.own_bpm = set.style < NSTYLE;
}

/* ----------------------------------------------------- making tracks --- */
#define PAST 12u
static track_id want_id[2], past[2][PAST];   /* what each deck has (or gets at the next line); what it had */
static uint8_t past_n[2];
static uint32_t made, serial;            /* since the start; the next track's number */
/* No track comes back by itself. Each has a number of its own, mix32 gives every number another seed, and the numbers go on
 * after a power-off: when a set begins, the flash is told that this many more are used. No name comes twice until most of
 * the thousand were there */
#define AHEAD 1000u
static uint32_t names[NAMES / 32u], names_n;
#ifdef PLAT_HOST
static struct { uint32_t seed; } seen[4096];   /* for the tests: does one come back? */
static uint32_t seen_n, seen_again, name_again;
#endif
static uint32_t fresh_seed(void)
{
    uint32_t s, n, i = 0;
    if (names_n >= NAMES * 3u / 4u) {
        for (names_n = 0; names_n < NAMES / 32u; names_n++)
            names[names_n] = 0;
        names_n = 0;
    }
    do {
        s = mix32(serial++);
        n = name_of(s);
    } while ((names[n / 32u] >> n % 32u & 1u) && ++i < 200u);
    names[n / 32u] |= 1u << n % 32u;
    names_n++;
#ifdef PLAT_HOST
    name_again += i >= 200u;
    for (i = 0; i < seen_n; i++)
        seen_again += seen[i].seed == s;
    if (seen_n < 4096u)
        seen[seen_n++].seed = s;
#endif
    return s;
}
static void set_begins(void)             /* before the sound starts: writing the flash would hold it */
{
    if (serial + AHEAD / 2u > set.seed || set_dirty) {
        if (serial + AHEAD / 2u > set.seed)
            set.seed = serial + AHEAD;
        (void)settings_save();
    }
}
static track_t scratch;                  /* for a name from the crate */

static void make(uint32_t d, int layer)
{
    if (layer && nx_ready[d] && !nx_layer[d])
        layer = 0;                       /* the track itself was still waiting */
    nx_ready[d] = 0;
    __asm__ volatile("" ::: "memory");   /* (the render interrupts this) */
    gen_track(&nx[d], &want_id[d]);
    nx_layer[d] = (uint8_t)layer;
    __asm__ volatile("" ::: "memory");   /* (the render interrupts this) */
    nx_ready[d] = 1;
}
static void new_track(uint32_t d)
{
    uint32_t i;
    const uint32_t e = sq.run ? sq.energy : S.energy ? S.energy : energy_at(sq.secs, S.minutes);
    if (past_n[d] == PAST) {
        for (i = 1; i < PAST; i++)
            past[d][i - 1u] = past[d][i];
        past_n[d]--;
    }
    past[d][past_n[d]++] = want_id[d];
    made++;
    pick_track(&want_id[d], fresh_seed(), e, set.style, want_id[d ^ 1u].style, want_id[d ^ 1u].root, set.len);
    make(d, 0);
}
static void track_from(uint32_t d, const track_id *id)
{
    want_id[d] = *id;
    make(d, 0);
}
static const char *set_name(void) { return set.style < NSTYLE ? STYLE[set.style].name : "TECHNO MIX"; }
static void set_type(uint32_t style)     /* the kind of set, chosen while nothing plays: both decks are of it */
{
    uint32_t d;
    set.style = (uint8_t)style;
    set_dirty = 1;                       /* (what you see is what PLAY starts) */
    settings_apply();
    for (d = 0; d < 2u; d++) {
        new_track(d);
        past_n[d] = 0;                   /* (what it had was of another kind) */
        dk[d].t = nx[d];
        nx_ready[d] = 0;
    }
    sq.root = dk[0].t.id.root;
    sq.bpm = S.bpm ? hand_bpm(dk[0].t.id.style) : (float)dk[0].t.bpm;
}
static void tracks_serve(void)           /* what the sequencer asks for */
{
    uint32_t d, l;
    for (d = 0; d < 2u; d++) {
        if (rq_new[d]) {
            rq_new[d] = rq_roll[d] = 0;
            new_track(d);
        } else if (rq_roll[d]) {
            const uint32_t m = rq_roll[d];
            rq_roll[d] = 0;
            for (l = 0; l < NL; l++)
                if (m >> l & 1u)
                    want_id[d].ver[l]++;
            make(d, 1);
        }
        if (!sq.run && nx_ready[d]) {    /* nothing plays: at once */
            dk[d].t = nx[d];
            nx_ready[d] = 0;
        }
    }
}

/* ------------------------------------------------------- the interface --- */
enum { PG_HOME, PG_FX, PG_LAYER, PG_EQ, PG_SET, PG_CRATE, PG_HELP, PG_SPK };
static struct {                          /* the speaker's page (speaker.h) */
    uint8_t row, seen;                   /* seen: the state last looked at */
    uint8_t tries;                       /* calls left to a speaker that dropped out */
    uint8_t wait;                        /* asked to connect, no sound yet */
    uint32_t t_state, t_try;
    const char *why;                     /* what became of the last connection, 0: nothing to say */
} sp;
static struct {
    char msg[2][26];
    uint32_t msg_until, keys, btn, t_draw, was_foot;
    uint8_t page, all, focus, layer, slot, help, mode, autop, hold;
} ui;

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[56];
    for (i = 0; i < 25u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 25u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = (plat_ms() + 1500u) | 1u;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        text_cat(t, " ");
        text_cat(t, ui.msg[1]);
        ann_say(t, 0, ANN_NOW);
    }
}
static void say_int(const char *a, int32_t v)
{
    char t[14];
    int_text(v, t);
    app_say(a, t);
}

static void speak(void)                  /* a screen reader that starts listening (or asks) hears where it is */
{
    char t[120];
    if (ann_on() && ann_where()) {
        const uint32_t d = sq.live;
        t[0] = 0;
        text_cat(t, sq.run ? "Playing " : "Stopped. ");
        text_cat(t, dk[d].t.name);
        text_cat(t, ". ");
        if (sq.run && sq.mode == MO_TRACKS)
            text_cat(t, sec_name(&dk[d].t, dk[d].t.ph_sec[phrase(d)]));
        text_cat(t, ". TEMPO ");
        int_cat(t, (int32_t)(sq.bpm + 0.5f));
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

static void page_to(uint32_t p)
{
    ui.page = (uint8_t)p;
    ui.all = 1;
}

static void spk_open(void), spk_choose(void), spk_forget(void), spk_move(int32_t d), draw_speakers(void);   /* speaker.h */

static const uint8_t WHITE[16] = PLAT_WHITE_KEYS, BLACK[NPD] = PLAT_BLACK_KEYS;
static const char *const PADN[NPD] = {"ROLL 1/4", "ROLL 1/8", "ROLL 1/16", "ECHO OUT", "HALL OUT", "NO BASS", "ONLY DRUMS", "SWEEP UP",
                                      "BUILD", "BRAKE", "CRASH"};
static const char *const MIXN[3] = {"8 BARS", "16 BARS", "32 BARS"};
static const char *const LENN[NLEN] = {"SHORT", "NORMAL", "LONG"};

static const char *const MKN[NMK] = {"AS IT WAS", "BREAK", "DROP", "CLIMAX"};
static uint32_t mo_text(char *a, char *b)   /* the moment on its way: what it is, and what comes, in how many bars */
{
    const uint32_t k = mo.kind, part = mo.part, left = mo.b0 + mo.len - sq.bar;
    a[0] = b[0] = 0;
    if (!k) {
        if (mo.ask) {
            text_cat(a, MKN[mo.ask]);
            text_cat(b, sq.mix || sq.mix_ask ? "AFTER THE MIX" : "COMING");
        }
        return mo.ask;
    }
    text_cat(a, part == MP_PEAK ? "CLIMAX" : part == MP_BUILD ? "BUILD" : "BREAK");
    text_cat(b, part == MP_PEAK ? "FOR " : part == MP_BUILD ? (k == MK_CLIMAX ? "CLIMAX IN " : "DROP IN ")
                                         : part == MP_BREAK ? "BUILD IN " : "IN ");
    int_cat(b, (int32_t)left);
    return k | part << 2 | left << 5;
}
static void moment(void)                 /* SEL: a break; again, a drop; again, a climax; once it runs: on to its next part */
{
    if (!sq.run) {
        app_say("PLAY FIRST", "");
    } else if (mo.kind) {
        cmd(C_MOM, 0, 1);
        app_say(mo.part == MP_LEAD ? "BREAK" : mo.part == MP_BREAK ? "BUILD" : mo.part == MP_PEAK ? "GOING ON"
                : mo.kind == MK_CLIMAX ? "CLIMAX" : "DROP", "AT THE NEXT BAR");
    } else {
        const uint32_t k = (mo.ask + 1u) % NMK;
        cmd(C_MOM, k, 0);
        app_say(MKN[k], !k ? "" : sq.mix || sq.mix_ask ? "AFTER THE MIX" : "SEL: ANOTHER");
    }
}

static void layer_say(uint32_t d, uint32_t l, const char *what)
{
    char t[26];
    t[0] = d ? 'B' : 'A';
    t[1] = ' ';
    t[2] = 0;
    text_cat(t, LNAME[l]);
    app_say(t, what);
}
static void focus_to(uint32_t d)
{
    ui.focus = (uint8_t)d;
    if (ui.page != PG_HOME)
        ui.all = 1;
}

static void press(uint32_t b)
{
    char t[26];
    switch (b) {
    case B_HOME:
        if (ui.page == PG_HOME) {
            ui.help = 0;
            page_to(PG_HELP);
        } else {
            page_to(PG_HOME);
        }
        break;
    case B_FX:
        page_to(ui.page == PG_FX ? PG_HOME : PG_FX);
        break;
    case B_EDIT:
        page_to(ui.page == PG_LAYER ? PG_HOME : PG_LAYER);
        break;
    case B_ENV:
        page_to(ui.page == PG_EQ ? PG_HOME : PG_EQ);
        break;
    case B_GLO:
        if (ui.page == PG_SET)
            spk_open();
        page_to(ui.page == PG_SET ? PG_SPK : ui.page == PG_SPK ? PG_HOME : PG_SET);
        break;
    case B_PLAY:
        if (!sq.run) {
            set_begins();
            cmd(C_PLAY, 1, 0);
        } else {
            cmd(C_PLAY, 0, 0);
        }
        break;
    case B_REC:
        if (ui.mode != MO_TRACKS)
            app_say("MIX", "IS FOR TRACKS (SEQ)");
        else if (!sq.run)
            app_say("MIX", "PLAY FIRST");
        else {
            app_say(sq.mix ? "MIX" : sq.mix_ask ? "CUT" : "MIX", sq.mix ? "DONE NOW" : sq.mix_ask ? "AT THE NEXT BAR" : mo.kind ? "AFTER THIS" : "AT THE NEXT PHRASE");
            cmd(C_MIX, 0, 0);
        }
        break;
    case B_SEQ:
        ui.mode ^= 1u;
        set.mode = ui.mode;
        set_dirty = 1;
        cmd(C_MODE, ui.mode, 0);
        app_say(ui.mode == MO_LAYERS ? "LAYERS" : "TRACKS", ui.mode == MO_LAYERS ? "ONE BY ONE" : "TWO DECKS");
        page_to(PG_HOME);
        break;
    case B_ARP:
        ui.autop ^= 1u;
        set.autop = ui.autop;
        set_dirty = 1;
        cmd(C_AUTO, ui.autop, 0);
        app_say("AUTO", ui.autop ? "MIXES FOR YOU" : "OFF: YOU MIX");
        break;
    case B_LFO:
        ui.hold ^= 1u;
        cmd(C_HOLD, ui.hold, 0);
        app_say("HOLD", ui.hold ? "THIS PART STAYS" : "OFF");
        break;
    case B_OCTDN:
    case B_OCTUP:
        if (ui.page == PG_SPK) {
            if (b == B_OCTDN)
                spk_forget();
            break;
        }
        focus_to(b == B_OCTUP);
        app_say(ui.focus ? "DECK B" : "DECK A", dk[ui.focus].t.name);
        break;
    case B_SEL:
        if (ui.page == PG_CRATE) {
            if (set.crate[ui.slot].used && kind_of(set.crate[ui.slot].style) != kind_of(set.style) && sq.run) {
                app_say("ANOTHER KIND OF SET", "STOP");
            } else if (set.crate[ui.slot].used) {
                if (kind_of(set.crate[ui.slot].style) != kind_of(set.style))
                    set_type(kind_of(set.crate[ui.slot].style) ? set.crate[ui.slot].style : NSTYLE);
                track_from(ui.focus, &set.crate[ui.slot]);
                app_say(ui.focus ? "TO DECK B" : "TO DECK A", sq.run && dk[ui.focus].bar >= 0 ? "AT THE NEXT LINE" : "");
                page_to(PG_HOME);
            } else {
                app_say("EMPTY", "");
            }
        } else if (ui.page == PG_SET) {
            sq.secs = 0;
            app_say("SET CLOCK", "FROM 0:00");
        } else if (ui.page == PG_SPK) {
            spk_choose();
        } else {
            moment();
        }
        break;
    case B_SAVE:
        if (ui.page != PG_CRATE) {
            uint32_t i;
            for (i = 0; i < CRATE && set.crate[i].used; i++)
                ;
            if (i < CRATE)
                ui.slot = (uint8_t)i;    /* the first free place */
            if (sq.run)
                focus_to(sq.live);       /* what you hear */
            page_to(PG_CRATE);
        } else {
            set.crate[ui.slot] = want_id[ui.focus];
            t[0] = 0;
            if (sq.run) {                /* writing the flash would hold the sound for a moment: later */
                want_save = 1;
                text_cat(t, "WRITTEN AT STOP");
            } else if (!settings_save()) {
                text_cat(t, "NOT WRITTEN");
            }
            app_say(*t ? "KEPT:" : "KEPT", *t ? t : dk[ui.focus].t.name);
            ui.all = 1;
        }
        break;
    default:
        break;
    }
}

static void bump(volatile uint8_t *v, int32_t d, int32_t hi) { *v = (uint8_t)clamp(*v + d, 0, hi); }
static void version(int32_t d)           /* the chosen layer: another version, or back */
{
    char t[14];
    want_id[ui.focus].ver[ui.layer] = (uint8_t)(want_id[ui.focus].ver[ui.layer] + (d > 0 ? 1u : 255u));
    make(ui.focus, 1);
    t[0] = 0;
    text_cat(t, "VERSION ");
    int_cat(t, want_id[ui.focus].ver[ui.layer] + 1);
    layer_say(ui.focus, ui.layer, t);
}
static void turn_mix(int32_t d)
{
    const int32_t x = clamp((int32_t)(sq.xf * 100.0f + 0.5f) + 2 * d, 0, 100);
    if (ui.mode != MO_TRACKS) {
        app_say("MIX", "IS FOR TRACKS (SEQ)");
        return;
    }
    cmd(C_XF, 0, (uint32_t)x);
}

static void turn(uint32_t e, int32_t d)
{
    const uint32_t f = ui.focus, l = ui.layer;
    if (e == EN_SELECT) {
        if (ui.page == PG_SPK) {
            spk_move(d);
        } else if (ui.page == PG_CRATE) {
            ui.slot = (uint8_t)clamp(ui.slot + d, 0, (int32_t)CRATE - 1);
            ui.all = 1;
        } else if (ui.page == PG_HELP) {
            ui.help = (uint8_t)clamp(ui.help + (d > 0 ? 1 : -1), 0, 2);
            ui.all = 1;
        } else if (ui.page == PG_SET) {
            set.mixlen = (uint8_t)clamp(set.mixlen + (d > 0 ? 1 : -1), 0, 2);
            settings_apply();
            set_dirty = 1;
            app_say("A MIX TAKES", MIXN[set.mixlen]);
        } else if (ui.page == PG_LAYER || ui.mode == MO_LAYERS) {
            const int32_t at = clamp((int32_t)(f * NL + l) + d, 0, 15);
            ui.layer = (uint8_t)(at % (int32_t)NL);
            focus_to((uint32_t)at / NL);
            ui.all |= ui.page == PG_LAYER;
        } else if (dk[f].bar < 0) {
            app_say(f ? "DECK B" : "DECK A", "IS NOT PLAYING");
        } else {                         /* go to another part of the track, at the next line */
            const int32_t at = clamp((sq.jump[f] ? sq.jump[f] - 1 : (int32_t)phrase(f)) + d, 0, dk[f].t.nph - 1);
            sq.jump[f] = (uint8_t)(at == (int32_t)phrase(f) ? 0 : at + 1);
            app_say(sq.jump[f] ? "GO TO" : "STAY IN", sec_name(&dk[f].t, dk[f].t.ph_sec[at]));
        }
        return;
    }
    if (e == EN_ALGO) {
        uint32_t i;
        if (sq.run) {
            app_say(set_name(), "SET: STOP TO CHANGE");
            return;
        }
        for (i = 0; i < NSTYLE && STYLE_AT[i] != set.style; i++)
            ;                            /* (NSTYLE: the techno styles, as the energy asks) */
        i = (i + (d > 0 ? 1u : NSTYLE)) % (NSTYLE + 1u);
        set_type(i < NSTYLE ? STYLE_AT[i] : NSTYLE);
        app_say(set_name(), "SET");
        ui.all |= ui.page == PG_SET;
        return;
    }
    if (e == EN_PRESET) {
        if (ui.page == PG_LAYER || ui.mode == MO_LAYERS) {
            version(d);
        } else if (d > 0) {
            new_track(f);
            app_say(f ? "B NEW" : "A NEW", nx[f].name);
        } else if (past_n[f]) {
            track_id id = past[f][--past_n[f]];
            track_from(f, &id);
            app_say(f ? "B BACK" : "A BACK", nx[f].name);
        } else {
            app_say("NO EARLIER TRACK", "");
        }
        return;
    }
    e -= EN_K1;
    switch (ui.page) {
    case PG_FX:
        if (e == 0u) {
            bump(&S.drive, d, 50);
            set.drive = S.drive;
        } else if (e == 1u) {
            bump(&S.flang, d, 50);
        } else if (e == 2u) {
            bump(&S.crush, d, 50);
        } else {
            bump(&S.pump, d, 50);
            set.pump = S.pump;
        }
        set_dirty = 1;
        ui.all = 1;
        return;
    case PG_LAYER:
        if (e == 0u)
            bump(&S.lev[f][l], d, 16);
        else if (e == 1u)
            bump(&S.tone[f][l], d, 20);
        else if (e == 2u)
            bump(&S.send[f][l], d, 20);
        else
            version(d);
        ui.all = 1;
        return;
    case PG_EQ:
        if (e < 3u)
            bump(&S.eq[f][e], d, 12);
        else
            turn_mix(d);
        ui.all = 1;
        return;
    case PG_SET:
        if (e == 0u && !set.bpm && d < 0)
            return;                      /* AUTO is the lowest */
        if (e == 0u) {
            if (!set.bpm)
                set.bpm = (uint8_t)clamp((int32_t)(sq.bpm + 0.5f), 110, 155);
            else
                set.bpm = (uint8_t)(set.bpm == 110u && d < 0 ? 0 : clamp(set.bpm + d, 110, 155));   /* under 110: AUTO */
        } else if (e == 1u) {
            set.energy = (uint8_t)clamp((set.energy ? set.energy : 0) + 10 * d, 0, 100);
        } else if (e == 2u) {
            set.minutes = (uint8_t)clamp(set.minutes + (d > 0 ? 1 : -1), 0, (int32_t)NMIN - 1);
        } else {
            set.len = (uint8_t)clamp(set.len + (d > 0 ? 1 : -1), 0, NLEN - 1);
        }
        settings_apply();
        set_dirty = 1;
        ui.all = 1;
        return;
    default:
        break;
    }
    switch (e) {                         /* the home screen's four */
    case 0:
        if (ui.mode == MO_TRACKS) {
            turn_mix(d);
        } else {
            bump(&S.lev[f][l], d, 16);
            layer_say(f, l, "LEVEL");
        }
        break;
    case 1:
        S.filt = (int8_t)clamp(S.filt + (d > 0 && S.filt < 0 && S.filt + 2 * d > 0 ? -S.filt : d < 0 && S.filt > 0 && S.filt + 2 * d < 0 ? -S.filt : 2 * d), -50, 50);
        break;                           /* (it stops at the middle) */
    case 2:
        bump(&S.echo, 2 * d, 50);
        break;
    default:
        bump(&S.hall, 2 * d, 50);
        break;
    }
}

static void input(void)
{
    const uint32_t keys = plat_keys(), btn = plat_buttons(), blink = plat_ms() / 120u & 1u;
    uint32_t k, b, lit = 0, dim = 0, pads = 0;
    int32_t e;
    for (k = 0; k < 16u; k++) {
        const uint32_t bit = 1u << WHITE[k], d = k / 8u, l = k % 8u;
        if ((keys & bit) && !(ui.keys & bit)) {
            ui.layer = (uint8_t)l;
            focus_to(d);
            if (!sq.run)
                app_say("PLAY FIRST", "");
            else if (ui.mode == MO_TRACKS && dk[d].bar < 0)
                app_say(d ? "DECK B" : "DECK A", "TURN K1 OR PRESS REC");
            else
                cmd(C_KEY, d, l);
        }
        if (sq.run && (sq.pend[d] >> l & 1u ? blink : (uint32_t)(sq.mask[d] >> l & 1u)))
            lit |= bit;
        else
            dim |= bit;
    }
    for (k = 0; k < NPD; k++) {
        const uint32_t bit = 1u << BLACK[k];
        if (keys & bit) {
            pads |= 1u << k;
            if (!(ui.keys & bit))
                app_say(PADN[k], k == PD_BUILD ? "LET GO: DROP" : "");
        }
    }
    S.pads = pads;
    for (k = 0; k < NB; k++)
        if ((btn >> k & 1u) && !(ui.btn >> k & 1u))
            press(k);
    for (k = 0; k < NE; k++)
        if ((e = plat_enc((int)k)) != 0)
            turn(k, e);
    ui.keys = keys;
    ui.btn = btn;
    b = btn | (want_save || set_dirty ? 1u << B_SAVE : 0u) | (ui.mode == MO_LAYERS ? 1u << B_SEQ : 0u) | (ui.autop ? 1u << B_ARP : 0u)
        | (ui.hold ? 1u << B_LFO : 0u) | (sq.mix || (sq.mix_ask && blink) ? 1u << B_REC : 0u) | 1u << (ui.focus ? B_OCTUP : B_OCTDN)
        | (ui.page == PG_FX ? 1u << B_FX : ui.page == PG_LAYER ? 1u << B_EDIT : ui.page == PG_EQ ? 1u << B_ENV
           : ui.page == PG_SET || ui.page == PG_SPK ? 1u << B_GLO : 0u)
        | (mo.kind || (mo.ask && blink) ? 1u << B_SEL : 0u)
        | (sq.run ? LED_PLAY_GREEN : 0u);
    plat_lights(b, lit | (keys & ~dim), (1u << NB) - 1u, dim, 2);
}

static void saves(void)                  /* the crate is written when the music has stopped */
{
    if (!sq.run && serial + 100u > set.seed && made > 100u)   /* a very long set: tell the flash again */
        set_begins();
    if (want_save && !sq.run)
        app_say(settings_save() ? "CRATE WRITTEN" : "NOT WRITTEN", "");
}

void app_input_only(void) { input(); }
void app_overload(void) { sq.shed = 172; }

/* -------------------------------------------------------------- drawing --- */
#define C_HOT RGB(255, 90, 40)
static const uint16_t LRGB[NL] = {RGB(255, 70, 50), RGB(255, 140, 30), RGB(250, 215, 70), RGB(190, 225, 80),
                                  RGB(80, 215, 120), RGB(60, 200, 235), RGB(120, 140, 255), RGB(210, 110, 240)};
static uint16_t faded(uint16_t c) { return (uint16_t)((c >> 2) & 0x39E7u); }

static void text_mid(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(x - text_w(f, s) / 2, y, f, s, c);
}
static void text_right(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(x - text_w(f, s), y, f, s, c);
}

static void clock_text(uint32_t s, char *t)
{
    t[0] = 0;
    int_cat(t, (int32_t)(s / 3600u));
    text_cat(t, s / 60u % 60u < 10u ? ":0" : ":");
    int_cat(t, (int32_t)(s / 60u % 60u));
    text_cat(t, s % 60u < 10u ? ":0" : ":");
    int_cat(t, (int32_t)(s % 60u));
}

static void draw_header(void)            /* 240 x 26: the set's clock, the energy, the tempo; or a message */
{
    char t[24], a[16];
    int32_t x;
    uint32_t i;
    cv_begin(240, 26, C_BLACK);
    if (ui.msg_until) {
        x = cv_text(6, 4, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 4, &FONT_B, ui.msg[1], C_HOT);
    } else {
        if (mo_text(a, t)) {
            x = cv_text(6, 4, &FONT_B, a, C_HOT);
            cv_text(x + 8, 4, &FONT_B, t, C_WHITE);
        } else {
            clock_text(sq.secs, t);
            cv_text(6, 4, &FONT_B, t, sq.run ? C_WHITE : C_GRAY);
            for (i = 0; i < 10u; i++) {  /* the energy, ten steps */
                const int32_t h = 3 + (int32_t)i;
                cv_rect(80 + (int32_t)i * 6, 20 - h, 4, h, i * 10u + 5u <= sq.energy ? C_HOT : C_LINE);
            }
            if (plat_bta_state() == PLAT_BTA_STREAMING || sp.tries)   /* the sound is on a speaker, or it dropped out */
                cv_text(182, 8, &FONT_XS, "BT", sp.tries ? RGB(255, 60, 60) : C_HI);
            cv_text(146, 8, &FONT_XS, ui.hold ? "HOLD" : ui.autop ? "AUTO" : "HAND", ui.hold ? C_WHITE : ui.autop ? RGB(80, 220, 120) : C_GRAY);
        }
        t[0] = 0;
        int_cat(t, (int32_t)(sq.bpm + 0.5f));
        text_right(234, 4, &FONT_B, t, C_WHITE);
    }
    cv_blit(0, 0);
}

static uint32_t next_section(uint32_t d, uint32_t *bars)   /* what comes after this part, and in how many bars */
{
    const track_t *t = &dk[d].t;
    const uint32_t p = phrase(d), here = t->ph_sec[p];
    uint32_t q = p;
    while (q < t->nph && t->ph_sec[q] == here)
        q++;
    *bars = q * 8u - (uint32_t)dk[d].bar;
    return q < t->nph ? t->ph_sec[q] : NSE;
}

static void draw_deck(uint32_t d)        /* 240 x 76: a track, its arrangement and its layers */
{
    const deck_t *k = &dk[d];
    const track_t *t = &k->t;
    const uint32_t w = 232u / t->nph, on = k->bar >= 0 && sq.run, here = phrase(d);
    const int32_t x0 = (240 - (int32_t)(w * t->nph)) / 2;
    char s[40];
    int32_t x;
    uint32_t p, l, bars = 0;
    cv_begin(240, 76, C_BLACK);
    if (d == ui.focus)
        cv_rect(0, 1, 3, 32, C_HOT);
    cv_text(8, 1, &FONT_B, d ? "B" : "A", on ? C_HOT : C_GRAY);
    cv_text(24, 1, &FONT_B, t->name, on ? C_WHITE : C_GRAY);
    x = cv_text(24, 20, &FONT_XS, STYLE[t->id.style].name, C_GRAY);
    s[0] = 0;
    text_cat(s, TONIC[t->id.root]);
    text_cat(s, " minor");
    cv_text(x + 10, 20, &FONT_XS, s, C_GRAY);
    s[0] = 0;
    if (on) {
        const uint32_t nxt = next_section(d, &bars);
        text_cat(s, mo.kind && d == mo.on ? MKN[mo.kind] : sec_name(t, t->ph_sec[here]));
        if (mo.kind && d == mo.on) {     /* (the header counts down) */
        } else if (sq.hold) {
            text_cat(s, " HELD");
        } else if (nxt < NSE) {
            text_cat(s, " > ");
            text_cat(s, sec_name(t, nxt));
            text_cat(s, " ");
            int_cat(s, (int32_t)bars);
        }
    } else {
        text_cat(s, sq.run ? (sq.mix_ask ? "COMING" : "REC: MIX IT IN") : d == sq.live ? "PRESS PLAY" : "NEXT");
    }
    text_right(236, 20, &FONT_XS, s, on ? C_HOT : C_GRAY);
    for (p = 0; p < t->nph; p++) {       /* a column a phrase, a colour a layer */
        const int32_t x = x0 + (int32_t)(p * w);
        for (l = 0; l < NL; l++) {
            const uint16_t c = !(t->ph_mask[p] >> l & 1u) ? C_BLACK : on && p >= here ? LRGB[l] : faded(LRGB[l]);
            cv_rect(x, 35 + (int32_t)(NL - 1u - l) * 3, (int32_t)w - 1, 3, c);
        }
        if (on && p == here)
            cv_rect(x + (int32_t)((uint32_t)k->bar % 8u * (w - 1u) / 8u), 34, 2, 26, C_WHITE);
        if (sq.jump[d] == p + 1u)
            cv_rect(x, 60, (int32_t)w - 1, 2, C_WHITE);
    }
    for (l = 0; l < NL; l++) {           /* the eight layers now */
        const int32_t x = 4 + (int32_t)l * 29;
        const int now = on && (sq.mask[d] >> l & 1u), hand = (sq.fon[d] | sq.foff[d]) >> l & 1u;
        cv_rect(x, 64, 28, 12, now ? LRGB[l] : C_LINE);
        if (hand)
            cv_rect(x, 74, 28, 2, C_WHITE);
        text_mid(x + 14, 63, &FONT_XS, LNAME[l], now ? C_BLACK : C_GRAY);
    }
    cv_blit(0, 28u + d * 80u);
}

static void draw_fader(void)             /* 240 x 18 at 188: where the mix is */
{
    const int32_t x = 24 + (int32_t)(sq.xf * 184.0f);
    cv_begin(240, 18, C_BLACK);
    if (!sq.run) {                       /* before it starts: what kind of set */
        cv_text(cv_text(8, 1, &FONT_B, set_name(), C_HOT) + 6, 4, &FONT_XS, "SET", C_WHITE);
        text_right(234, 4, &FONT_XS, "ALGO: ANOTHER", C_GRAY);
        cv_blit(0, 188);
        return;
    }
    cv_text(6, 1, &FONT_B, "A", sq.xf < 0.999f ? C_HOT : C_GRAY);
    cv_text(226, 1, &FONT_B, "B", sq.xf > 0.001f ? C_HOT : C_GRAY);
    cv_rect(24, 8, 192, 2, C_DIM);
    cv_rect(119, 5, 2, 8, C_DIM);
    if (sq.mix)
        cv_rect(sq.mix_to > 0.5f ? x : 24, 8, sq.mix_to > 0.5f ? 216 - x : x - 24, 2, C_HOT);
    cv_rect(x, 2, 8, 14, C_WHITE);
    cv_blit(0, 188);
}

static uint32_t pattern(const track_t *t, uint32_t l)   /* a layer's sixteen steps, to look at */
{
    uint32_t i, m = 0;
    for (i = 0; i < 16u; i++) {
        int on = 0;
        switch (l) {
        case L_KICK: on = t->kick.steps >> i & 1u; break;
        case L_BASS: on = t->bass.note[i] != NOTE_NONE && (t->bass.on[0] >> i & 1u); break;
        case L_HATS: on = t->hats.closed[i] || (t->hats.open >> i & 1u); break;
        case L_CLAP: on = (t->clap.steps | t->clap.ghost) >> i & 1u; break;
        case L_PERC: on = (t->perc[0].steps >> i % t->perc[0].len | t->perc[1].steps >> i % t->perc[1].len) & 1u; break;
        case L_LEAD: on = t->lead.note[i % t->lead.len] != NOTE_NONE; break;
        case L_STAB: on = t->stab.steps >> i & 1u; break;
        default: on = 1; break;
        }
        m |= (uint32_t)on << i;
    }
    return m;
}

static void draw_layers(uint32_t half)   /* 240 x 80: four layers of both decks */
{
    const uint32_t st = (sq.step + 15u) % 16u;
    uint32_t d, i, r;
    cv_begin(240, 80, C_BLACK);
    for (r = 0; r < 4u; r++)
        for (d = 0; d < 2u; d++) {
            const uint32_t l = half * 4u + r, on = sq.run ? sq.mask[d] >> l & 1u : sq.on[d] >> l & 1u, pend = sq.pend[d] >> l & 1u;
            const int32_t x = (int32_t)d * 121, y = (int32_t)r * 20;
            const uint32_t m = pattern(&dk[d].t, l);
            const uint16_t c = LRGB[l];
            cv_rect(x, y + 1, 119, 18, on ? c : C_LINE);
            if (pend)
                cv_rect(x, y + 1, 119, 18, plat_ms() / 120u & 1u ? c : C_LINE);
            if (d == ui.focus && l == ui.layer) {
                cv_rect(x, y + 1, 119, 2, C_WHITE);
                cv_rect(x, y + 17, 119, 2, C_WHITE);
                cv_rect(x, y + 1, 2, 18, C_WHITE);
                cv_rect(x + 117, y + 1, 2, 18, C_WHITE);
            }
            cv_text(x + 5, y + 4, &FONT_XS, LNAME[l], on ? C_BLACK : C_GRAY);
            for (i = 0; i < 16u; i++) {
                const int hit_ = m >> i & 1u, now = sq.run && i == st;
                const uint16_t k = now ? C_WHITE : on ? C_BLACK : hit_ ? C_GRAY : C_DIM;
                const int32_t h = hit_ ? 8 : 2;
                cv_rect(x + 42 + (int32_t)i * 4 + (int32_t)(i / 4u) * 2, y + 14 - h, 3, h, k);
            }
        }
    cv_blit(0, 28u + half * 80u);
}

static void knob_text(uint32_t k, char *t)   /* the home screen's knobs, in words */
{
    t[0] = 0;
    if (k == 0u) {
        int_cat(t, ui.mode == MO_TRACKS ? (int32_t)(sq.xf * 100.0f + 0.5f) : S.lev[ui.focus][ui.layer] * 10);
    } else if (k == 1u) {
        text_cat(t, S.filt < 0 ? "LOW " : S.filt ? "HIGH " : "OFF");
        if (S.filt)
            int_cat(t, (S.filt < 0 ? -S.filt : S.filt) * 2);
    } else {
        int_cat(t, (k == 2u ? S.echo : S.hall) * 2);
    }
}
static void draw_foot(void)              /* 240 x 32 at 208: the beat, and the four knobs */
{
    static const char *const N[4] = {"MIX", "FILTER", "ECHO", "HALL"};
    const uint32_t beat = sq.step ? (sq.step - 1u) / 4u % 32u : 0u;
    uint32_t i;
    char t[16];
    cv_begin(240, 32, C_BLACK);
    for (i = 0; i < 32u; i++)            /* the phrase: 8 bars of 4 beats */
        cv_rect(4 + (int32_t)i * 7 + (int32_t)(i / 4u), 0, 6, 4, sq.run && i == beat ? C_WHITE : sq.run && i < beat ? C_HOT : C_LINE);
    for (i = 0; i < 4u; i++) {
        text_mid(30 + (int32_t)i * 60, 6, &FONT_XS, i || ui.mode == MO_TRACKS ? N[i] : "LEVEL", C_GRAY);
        knob_text(i, t);
        text_mid(30 + (int32_t)i * 60, 18, &FONT_XS, t, C_WHITE);
    }
    cv_blit(0, 208);
}

static void row(uint32_t i, const char *name, const char *val, int32_t at, int32_t of, int32_t mid)
{
    /* 240 x 44: K1..K4, its name, its value, and a bar (at of; mid: from the middle; of 0: none) */
    char k[3] = {'K', (char)('1' + i), 0};
    cv_begin(240, 42, C_BLACK);
    cv_text(8, 4, &FONT_XS, k, C_HOT);
    cv_text(32, 1, &FONT_B, name, C_WHITE);
    text_right(232, 1, &FONT_B, val, C_HI);
    if (of) {
        const int32_t w = at * 200 / of, m = mid * 200 / of;
        cv_rect(32, 24, 200, 6, C_LINE);
        if (mid) {
            cv_rect(32 + (w < m ? w : m), 24, w < m ? m - w : w - m, 6, C_HOT);
            cv_rect(32 + m, 22, 2, 10, C_GRAY);
        } else {
            cv_rect(32, 24, w, 6, C_HOT);
        }
    }
    cv_blit(0, 58u + i * 42u);
}
static void title(const char *a, const char *b)
{
    cv_begin(240, 30, C_BLACK);
    cv_text(8, 4, &FONT_B, a, C_HOT);
    text_right(232, 6, &FONT_S, b, C_GRAY);
    cv_blit(0, 28);
}
static void pct(char *t, int32_t v)
{
    t[0] = 0;
    int_cat(t, v);
}

static void draw_params(void)
{
    const uint32_t f = ui.focus, l = ui.layer;
    char t[24], n[32];
    uint32_t i;
    if (ui.page == PG_FX) {
        static const char *const N[4] = {"DRIVE", "FLANGER", "CRUSH", "PUMP"};
        const uint8_t v[4] = {S.drive, S.flang, S.crush, S.pump};
        title("EFFECTS", "over the whole mix");
        for (i = 0; i < 4u; i++) {
            pct(t, v[i] * 2);
            row(i, N[i], t, v[i], 50, 0);
        }
    } else if (ui.page == PG_LAYER) {
        const int tone = l == L_BASS || l == L_LEAD || l == L_STAB || l == L_PAD;
        n[0] = f ? 'B' : 'A';
        n[1] = ' ';
        n[2] = 0;
        text_cat(n, LNAME[l]);
        title(n, "SELECT  another");
        pct(t, S.lev[f][l] * 10);
        row(0, "LEVEL", t, S.lev[f][l], 16, 0);
        pct(t, (S.tone[f][l] - 10) * 10);
        row(1, "TONE", tone ? t : "-", S.tone[f][l], tone ? 20 : 0, 10);
        pct(t, (S.send[f][l] - 10) * 10);
        row(2, "ECHO", LGROUP[l] == G_LOW ? "-" : t, S.send[f][l], LGROUP[l] == G_LOW ? 0 : 20, 10);
        t[0] = 0;
        int_cat(t, want_id[f].ver[l] + 1);
        row(3, "VERSION", t, 0, 0, 0);
    } else if (ui.page == PG_EQ) {
        static const char *const N[3] = {"LOW", "MID", "HIGH"};
        title(f ? "DECK B" : "DECK A", dk[f].t.name);
        for (i = 0; i < 3u; i++) {
            pct(t, S.eq[f][i] * 10);
            row(i, N[i], S.eq[f][i] ? t : "OUT", S.eq[f][i], 12, 0);
        }
        pct(t, (int32_t)(sq.xf * 100.0f + 0.5f));
        row(3, "MIX", t, (int32_t)(sq.xf * 100.0f + 0.5f), 100, 0);
    } else {
        n[0] = 0;
        text_cat(n, "mix ");
        text_cat(n, set.mixlen == 0u ? "8" : set.mixlen == 1u ? "16" : "32");
        text_cat(n, " bars  ");
        text_cat(n, set_name());
        title("SET", n);
        pct(t, set.bpm);
        row(0, "TEMPO", set.bpm ? t : "AUTO", set.bpm ? set.bpm - 109 : 0, 46, 0);
        pct(t, set.energy);
        row(1, "ENERGY", set.energy ? t : "AUTO", set.energy, 100, 0);
        t[0] = 0;
        int_cat(t, MINUTES[set.minutes] / 60u ? MINUTES[set.minutes] / 60u : 30);
        text_cat(t, MINUTES[set.minutes] < 60u ? " MIN" : MINUTES[set.minutes] == 90u ? ":30 H" : " H");
        row(2, "ONE WAVE", t, set.minutes + 1, NMIN, 0);
        row(3, "TRACKS", LENN[set.len], set.len + 1, NLEN, 0);
    }
}

static void draw_crate(void)
{
    uint32_t i, k;
    char t[16];
    scratch.id = want_id[ui.focus];
    gen_name(&scratch);
    title(ui.focus ? "KEEP B?" : "KEEP A?", scratch.name);
    for (k = 0; k < 2u; k++) {
        cv_begin(240, 78, C_BLACK);
        for (i = 0; i < 3u; i++) {       /* six places round the chosen one */
            const uint32_t s = clamp((int32_t)ui.slot - 2, 0, (int32_t)CRATE - 6) + 3u * k + i;
            const int32_t y = (int32_t)i * 26;
            if (s == ui.slot)
                cv_rect(4, y, 232, 25, C_LINE);
            t[0] = 0;
            int_cat(t, (int32_t)s + 1);
            text_right(28, y + 6, &FONT_XS, t, C_GRAY);
            if (set.crate[s].used) {
                scratch.id = set.crate[s];
                gen_name(&scratch);
                cv_text(38, y + 4, &FONT_B, scratch.name, s == ui.slot ? C_WHITE : C_GRAY);
            } else {
                cv_text(38, y + 4, &FONT_B, "-", C_DIM);
            }
        }
        cv_blit(0, 58u + k * 78u);
    }
    cv_begin(240, 26, C_BLACK);
    text_mid(120, 6, &FONT_S, "SAVE  keep   SEL  play   HOME  back", C_GRAY);
    cv_blit(0, 214);
}

static void draw_help(void)
{
    static const char *const H[3][10][2] = {
        {{"PLAY", "start / stop"}, {"SEQ", "whole tracks / layers"}, {"ARP", "AUTO: it mixes for you"}, {"REC", "mix now; twice: cut"},
         {"K1", "fade from A to B"}, {"K2-K4", "filter, echo, hall"}, {"OCT", "choose deck A or B"}, {"PRESET", "new track / version"},
         {"SEL", "break; twice drop; 3x climax"}, {"LFO", "HOLD: this part stays"}},
        {{"WHITE", "8 layers of A, 8 of B"}, {"BLACK", "hold for an effect:"}, {"F# G# A#", "roll 1/4, 1/8, 1/16"}, {"C# D#", "echo out, hall out"},
         {"F# G# A#", "no bass, drums, sweep"}, {"C#", "BUILD, let go: drop"}, {"D#", "brake"}, {"F#", "crash"}, {"", ""},
         {"SELECT", "more help"}},
        {{"FX", "drive, flanger, crush, pump"}, {"EDIT", "one layer: level, tone"}, {"ENV", "low, mid, high of a deck"},
         {"GLO", "the set; again: speaker"}, {"ALGO", "kind of set (when stopped)"}, {"SAVE", "crate: keep a track"}, {"SELECT", "go to a part / a layer"},
         {"SEL", "in a break: on, to the drop"}, {"", ""}, {"HOME", "back"}}};
    uint32_t i, k;
    for (k = 0; k < 3u; k++) {
        cv_begin(240, 80, C_BLACK);
        for (i = 0; i < 4u && 4u * k + i < 10u; i++) {
            cv_text(8, 4 + (int32_t)i * 20, &FONT_XS, H[ui.help][4u * k + i][0], C_HOT);
            cv_text(68, 2 + (int32_t)i * 20, &FONT_S, H[ui.help][4u * k + i][1], C_WHITE);
        }
        if (k < 2u)
            cv_blit(0, 30u + k * 80u);
        else {
            cv_begin(240, 48, C_BLACK);
            for (i = 0; i < 2u; i++) {
                cv_text(8, 4 + (int32_t)i * 20, &FONT_XS, H[ui.help][8u + i][0], C_HOT);
                cv_text(68, 2 + (int32_t)i * 20, &FONT_S, H[ui.help][8u + i][1], C_WHITE);
            }
            cv_blit(0, 190);
        }
    }
}

#include "speaker.h"

/* ================================================================== start === */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    render_all(lr, n, (float)master_q12 / 4096.0f * 7400000.0f);
}

void app_panic(void)
{
    uint32_t d;
    cmd(C_PLAY, 0, 0);
    for (d = 0; d < 2u; d++) {
        dk[d].pad_on = 0;
        dk[d].k.env = dk[d].b.env = dk[d].l.env = dk[d].s.env = dk[d].a.env = 0.0f;
    }
    S.pads = 0;
}

void app_init(void)
{
    uint32_t d;
    settings_load();
    serial = set.seed;
    music_init(set.seed);
    settings_apply();
    ui.mode = set.mode;
    ui.autop = set.autop;
    ui.hold = 0;
    sq.mode = set.mode;
    sq.autop = set.autop;
    sq.secs = 0;
    sq.energy = (uint8_t)(S.energy ? S.energy : energy_at(0, S.minutes));
    made = 0;
    want_id[0].style = want_id[1].style = S_DETROIT;
    want_id[0].root = want_id[1].root = 9;
    for (d = 0; d < 2u; d++) {
        new_track(d);
        past_n[d] = 0;
        dk[d].t = nx[d];
        nx_ready[d] = 0;
    }
    sq.dom = 0;
    sq.root = dk[0].t.id.root;
    sq.on[0] = M(L_KICK) | M(L_HATS) | M(L_PERC);
    sq.on[1] = 0;
    sq.next_brk = 14;
    sq.phr = 0;
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    page_to(PG_HOME);
}

void app_frame(void)
{
    static uint32_t was_head, was_deck[2], was_fader, t_layers, t_spk;
    static uint8_t ble_off;
    const uint32_t now = plat_ms();
    char a[16], b[24];
    uint32_t h, d;
    if (!ble_off && plat_ble_radio() == BLE_READY) {
        ble_off = 1;                     /* no Bluetooth MIDI: only the speaker (speaker.h) */
        plat_ble_enable(0);
    }
    tracks_serve();
    input();
    saves();
    spk_poll(now);
    speak();
    ui.hold = sq.run ? ui.hold : 0u;
    if (ui.msg_until && (int32_t)(now - ui.msg_until) >= 0)
        ui.msg_until = 0;
    if (ui.all)
        lcd_fill(0, 26, 240, 214, C_BLACK);
    h = ui.msg_until ? ui.msg_until ^ (uint32_t)(uint8_t)ui.msg[1][0] : sq.secs ^ (uint32_t)(sq.bpm + 0.5f) << 14 ^ (uint32_t)sq.energy << 22
        ^ (uint32_t)ui.autop << 30 ^ (uint32_t)ui.hold << 29 ^ (uint32_t)sq.run << 31;
    h = hash3(h, mo_text(a, b) | (uint32_t)(sq.mix || sq.mix_ask) << 16, (uint32_t)plat_bta_state() | (uint32_t)sp.tries << 8);
    if (h != was_head || ui.all) {
        was_head = h;
        draw_header();
    }
    if (ui.page == PG_HOME) {
        if (ui.mode == MO_TRACKS) {
            for (d = 0; d < 2u; d++) {
                h = hash3((uint32_t)dk[d].bar ^ dk[d].t.id.seed, sq.mask[d] | (uint32_t)(sq.fon[d] | sq.foff[d]) << 8 | (uint32_t)sq.jump[d] << 16
                          | (uint32_t)sq.run << 24 | (uint32_t)(ui.focus == d) << 25 | (uint32_t)sq.hold << 26 | (uint32_t)mo.kind << 27, nx_ready[d] | (uint32_t)(sq.mix_ask != 0) << 1 | (uint32_t)sq.live << 2);
                if (h != was_deck[d] || ui.all) {
                    was_deck[d] = h;
                    draw_deck(d);
                }
            }
        } else {                         /* at each sixteenth, and while a layer blinks */
            static uint32_t was_layers;
            h = hash3(sq.step, (uint32_t)sq.mask[0] | (uint32_t)sq.mask[1] << 8 | (uint32_t)ui.layer << 16 | (uint32_t)ui.focus << 20
                      | (uint32_t)sq.run << 21 | (sq.pend[0] | sq.pend[1] ? now / 120u & 1u : 0u) << 22 | (uint32_t)sq.on[0] << 24, sq.on[1]);
            if (ui.all || (h != was_layers && now - t_layers >= 60u)) {
                was_layers = h;
                t_layers = now;
                draw_layers(0);
                draw_layers(1);
            }
        }
        h = (uint32_t)(sq.xf * 184.0f) | (uint32_t)sq.mix << 8 | (uint32_t)sq.run << 9 | (uint32_t)set.style << 10 | (uint32_t)ui.mode << 16;
        if ((h != was_fader || ui.all) && (ui.mode == MO_TRACKS || !sq.run)) {
            draw_fader();
            was_fader = h;
        } else if (h != was_fader) {     /* LAYERS, playing: nothing there */
            was_fader = h;
            cv_begin(240, 18, C_BLACK);
            cv_blit(0, 188);
        }
        h = hash3(sq.step ? (sq.step - 1u) / 4u % 32u : 0u, (uint32_t)(sq.xf * 100.0f + 0.5f) | (uint32_t)(uint8_t)S.filt << 8 | (uint32_t)S.echo << 16
                  | (uint32_t)S.hall << 24, S.lev[ui.focus][ui.layer] | (uint32_t)ui.mode << 8 | (uint32_t)sq.run << 9);
        if (h != ui.was_foot || ui.all) {
            ui.was_foot = h;
            draw_foot();
        }
    } else if (ui.page == PG_SPK) {
        if (ui.all || now - t_spk >= 250u) {
            t_spk = now;
            draw_speakers();
        }
    } else if (ui.all) {
        if (ui.page == PG_CRATE)
            draw_crate();
        else if (ui.page == PG_HELP)
            draw_help();
        else
            draw_params();
    }
    ui.all = 0;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    uint32_t i;
    if (!strcmp(what, "run"))
        *got = sq.run;
    else if (!strcmp(what, "mode"))      /* 0 TRACKS, 1 LAYERS */
        *got = sq.mode;
    else if (!strcmp(what, "auto"))
        *got = sq.autop;
    else if (!strcmp(what, "live"))      /* the deck that leads */
        *got = sq.live;
    else if (!strcmp(what, "mix"))       /* a mix runs */
        *got = sq.mix;
    else if (!strcmp(what, "mixes"))
        *got = (int)sq.mixes;
    else if (!strcmp(what, "xf"))
        *got = (int)(sq.xf * 100.0f + 0.5f);
    else if (!strcmp(what, "bpm"))
        *got = (int)(sq.bpm + 0.5f);
    else if (!strcmp(what, "energy"))
        *got = sq.energy;
    else if (!strcmp(what, "bar"))
        *got = (int)sq.bar;
    else if (!strcmp(what, "secs"))
        *got = (int)sq.secs;
    else if (!strcmp(what, "bar_a") || !strcmp(what, "bar_b"))   /* -1: parked */
        *got = dk[what[4] == 'b'].bar;
    else if (!strcmp(what, "layers_a") || !strcmp(what, "layers_b"))   /* how many sound */
        *got = (int)bits(sq.mask[what[7] == 'b']);
    else if (!strncmp(what, "on_", 3))   /* on_N: does layer N (0..7 A, 8..15 B) sound */
        i = (uint32_t)atoi(what + 3), *got = sq.mask[i / 8u & 1u] >> i % 8u & 1u;
    else if (!strcmp(what, "kicks"))     /* the two kicks at once: never */
        *got = (dk[0].to[L_KICK] > 0.5f && sq.mask[0] & 1u) + (dk[1].to[L_KICK] > 0.5f && sq.mask[1] & 1u);
    else if (!strcmp(what, "tracks"))    /* made since the start */
        *got = (int)made;
    else if (!strcmp(what, "style_a") || !strcmp(what, "style_b"))
        *got = dk[what[6] == 'b'].t.id.style;
    else if (!strcmp(what, "ver_a_lead"))
        *got = dk[0].t.id.ver[L_LEAD];
    else if (!strcmp(what, "seed_same"))   /* deck A plays the crate's first */
        *got = dk[0].t.id.seed == set.crate[0].seed;
    else if (!strcmp(what, "again"))     /* tracks, or names, that were there before */
        *got = (int)(seen_again + name_again);
    else if (!strcmp(what, "kept"))
        for (*got = 0, i = 0; i < CRATE; i++)
            *got += set.crate[i].used;
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "moment"))    /* 0 none, 1 BREAK, 2 DROP, 3 CLIMAX */
        *got = mo.kind;
    else if (!strcmp(what, "part"))      /* 0 none, 1 into the break, 2 the break, 3 the build, 4 the climax */
        *got = mo.part;
    else if (!strcmp(what, "spk_tries"))
        *got = sp.tries;
    else if (!strcmp(what, "tape"))
        *got = (int)tpx.mode;
    else
        return 0;
    return 1;
}
#endif
