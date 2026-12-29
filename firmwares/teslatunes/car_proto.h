/* SPDX-License-Identifier: MPL-2.0 */
/* Tesla's vehicle command protocol over Bluetooth, the part this firmware uses (written from Tesla's protocol.md and
 * .proto files, github.com/teslamotors/vehicle-command, Apache-2.0): adding our key to the car (the owner's card
 * confirms it), a session with its infotainment computer, the drive state again and again (gear, speed, power), and two
 * commands, the lights and the horn. NOTHING ELSE IS HERE ON PURPOSE: no unlocking, no driving, no doors.
 * The carrier gives bytes to cp_bytes and offers cp_send (a whole message, its two octets of length in front); cp_poll
 * does the rest. Plain C, main loop only. Against Tesla's own code: tests/proto_test.sh */
#ifndef CAR_PROTO_H
#define CAR_PROTO_H
#include "crypto.h"
#include "ecc_p256.h"

/* the carrier's, the platform's */
static int cp_send(const uint8_t *p, uint32_t n);        /* 0: not now */
static uint32_t cp_ms(void);
static void cp_random(uint8_t *p, uint32_t n);

enum { G_NONE, G_P, G_R, G_N, G_D };
enum { CP_OFF, CP_HELLO, CP_READY };
enum { RQ_NONE, RQ_HELLO, RQ_DRIVE, RQ_FLASH, RQ_HORN, RQ_PAIR };
enum { ROLE_PLAY = 3, ROLE_LISTEN = 5 };                 /* keys.proto: ROLE_DRIVER, ROLE_VEHICLE_MONITOR */
enum { KEY_UNKNOWN, KEY_NO, KEY_YES };                   /* does the car know our key */
enum { PAIR_NONE, PAIR_SENT, PAIR_CARD, PAIR_REFUSED };
enum { DOM_SECURITY = 2, DOM_INFO = 3 };
enum { FAULT_UNKNOWN_KEY = 3, FAULT_INACTIVE_KEY = 4, FAULT_PRIVILEGES = 7, FAULT_REMOTE_OFF = 21 };
#define CP_MSG 1024u                                     /* the longest message there is (Tesla's client: the same) */
#define CP_FRESH 3000u                                   /* a drive state older than this says nothing about now */

static struct {
    /* the app's: */
    uint8_t priv[32], pub[65];
    char vin[18];
    uint32_t period;                     /* a drive state asked for this often, ms (never two at once) */
    uint8_t hold;                        /* a command is about to come: ask nothing now (while the last state is fresh) */
    /* what the car said: */
    uint8_t st, key, gear, pair, pair_info;
    uint8_t refused;                     /* the last command: 1 the car said no, 2 our key may not */
    float kmh, kw;
    uint32_t drive_n, drive_t;           /* drive states so far; when the last came */
    uint32_t done_n;                     /* commands carried out */
    uint32_t rtt, cmd_rtt;               /* a request's round trip, ms, smoothed */
    uint32_t fault, faults, silent;      /* the last fault; how many; requests in a row without an answer */
    /* the session: */
    uint8_t car_pub[65], have_k, epoch[16], k[16];
    gcm_t gcm;
    uint32_t counter, clock, clock_t;
    /* the request outstanding: */
    uint8_t rq, want, uuid[16], me[16], tag[16];
    uint32_t rq_t, next_t, want_t;
    /* the message coming in: */
    uint8_t in[CP_MSG + 2u];
    uint32_t in_n, in_t;
} cp;

/* ---------------------------------------------------- protocol buffers --- */
typedef struct { uint8_t *b; uint32_t n, cap; } pbw_t;
static void pw_raw(pbw_t *w, const uint8_t *p, uint32_t n)
{
    if (w->n + n > w->cap) {
        w->n = w->cap + 1u;              /* (too long: nothing more fits, and the sender sees it) */
        return;
    }
    cr_copy(w->b + w->n, p, n);
    w->n += n;
}
static void pw_var(pbw_t *w, uint32_t v)
{
    uint8_t c;
    do {
        c = (uint8_t)(v & 127u);
        v >>= 7;
        c |= v ? 128u : 0u;
        pw_raw(w, &c, 1);
    } while (v);
}
static void pw_bytes(pbw_t *w, uint32_t f, const uint8_t *p, uint32_t n)
{
    pw_var(w, f << 3 | 2u);
    pw_var(w, n);
    pw_raw(w, p, n);
}
static void pw_uint(pbw_t *w, uint32_t f, uint32_t v)
{
    pw_var(w, f << 3);
    pw_var(w, v);
}
static void pw_fix32(pbw_t *w, uint32_t f, uint32_t v)
{
    const uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    pw_var(w, f << 3 | 5u);
    pw_raw(w, b, 4);
}

typedef struct { const uint8_t *p, *e; } pbr_t;          /* what is left to read */
typedef struct { uint32_t f, v; pbr_t sub; } pbf_t;      /* a field: its number; its value (the low 32 bits); its octets */
static int pr_var(pbr_t *r, uint32_t *v)
{
    uint32_t s = 0;
    *v = 0;
    while (r->p < r->e && s < 70u) {
        const uint8_t c = *r->p++;
        if (s < 32u)
            *v |= (uint32_t)(c & 127u) << s;
        s += 7u;
        if (!(c & 128u))
            return 1;
    }
    return 0;
}
static int pr_next(pbr_t *r, pbf_t *f)   /* 0: the end, or not well formed */
{
    uint32_t t, n;
    if (r->p >= r->e || !pr_var(r, &t))
        return 0;
    f->f = t >> 3;
    f->v = 0;
    f->sub.p = f->sub.e = r->p;
    switch (t & 7u) {
    case 0:
        return pr_var(r, &f->v);
    case 1:
        n = 8;
        break;
    case 2:
        if (!pr_var(r, &n))
            return 0;
        break;
    case 5:
        n = 4;
        break;
    default:
        return 0;
    }
    if (n > (uint32_t)(r->e - r->p))
        return 0;
    f->sub.p = r->p;
    r->p += n;
    f->sub.e = r->p;
    if (n == 4u)
        f->v = f->sub.p[0] | (uint32_t)f->sub.p[1] << 8 | (uint32_t)f->sub.p[2] << 16 | (uint32_t)f->sub.p[3] << 24;
    return 1;
}
static uint32_t pr_len(const pbr_t *r) { return (uint32_t)(r->e - r->p); }
static int pr_find(pbr_t r, uint32_t f, pbf_t *out)      /* the field's last occurrence, as protocol buffers have it */
{
    static const pbf_t none;
    pbf_t x;
    int got = 0;
    *out = none;
    while (pr_next(&r, &x))
        if (x.f == f) {
            *out = x;
            got = 1;
        }
    return got;
}
static uint32_t pr_uint(pbr_t r, uint32_t f)
{
    pbf_t x;
    return pr_find(r, f, &x) ? x.v : 0u;
}

/* -------------------------------------------------------------- sending --- */
static uint8_t cp_out[2u + 320u];
static int cp_ship(pbw_t *w)             /* w writes into cp_out + 2 */
{
    if (w->n > w->cap)
        return 0;
    cp_out[0] = (uint8_t)(w->n >> 8);
    cp_out[1] = (uint8_t)w->n;
    return cp_send(cp_out, w->n + 2u);
}
static uint32_t vin_len(const char *v)
{
    uint32_t n = 0;
    while (v[n])
        n++;
    return n;
}
static void meta(sha_t *s, uint32_t tag, const void *p, uint32_t n)
{
    const uint8_t h[2] = {(uint8_t)tag, (uint8_t)n};
    sha_add(s, h, 2);
    sha_add(s, p, n);
}
static void meta32(sha_t *s, uint32_t tag, uint32_t v)
{
    uint8_t b[4];
    cr_wr32(b, v);
    meta(s, tag, b, 4);
}
static void meta8(sha_t *s, uint32_t tag, uint8_t v) { meta(s, tag, &v, 1); }
static void meta_end(sha_t *s)
{
    static const uint8_t end = 0xFF;
    sha_add(s, &end, 1);
}

static void cp_envelope(pbw_t *w)        /* to the infotainment computer, from this connection */
{
    uint8_t b[20];
    pbw_t d = {b, 0, sizeof b};
    pw_uint(&d, 1, DOM_INFO);
    pw_bytes(w, 6, b, d.n);
    d.n = 0;
    pw_bytes(&d, 2, cp.me, 16);
    pw_bytes(w, 7, b, d.n);
}
static void cp_asked(uint32_t rq)
{
    cp.rq = (uint8_t)rq;
    cp.rq_t = cp_ms();
}
static void cp_hello(void)               /* a session, please */
{
    uint8_t b[70];
    pbw_t w = {cp_out + 2, 0, sizeof cp_out - 2u}, q = {b, 0, sizeof b};
    cp_random(cp.uuid, 16);
    cp_envelope(&w);
    pw_bytes(&q, 1, cp.pub, 65);
    pw_bytes(&w, 14, b, q.n);
    pw_bytes(&w, 51, cp.uuid, 16);
    cp.st = CP_HELLO;
    if (cp_ship(&w))
        cp_asked(RQ_HELLO);
}

/* an action for the infotainment computer, encrypted for it */
static void cp_action(uint32_t rq, const uint8_t *act, uint32_t n)
{
    uint8_t body[32], iv[12], aad[32], a[80], b[160];
    pbw_t w = {cp_out + 2, 0, sizeof cp_out - 2u}, x = {a, 0, sizeof a}, sig = {b, 0, sizeof b};
    const uint32_t until = cp.clock + (cp_ms() - cp.clock_t) / 1000u + 5u;
    sha_t s;
    if (n > sizeof body)
        return;
    cr_copy(body, act, n);
    cp.counter++;
    sha_init(&s, 0);                     /* what is signed beside the action */
    meta8(&s, 0, 5);                     /* SIGNATURE_TYPE_AES_GCM_PERSONALIZED */
    meta8(&s, 1, DOM_INFO);
    meta(&s, 2, cp.vin, vin_len(cp.vin));
    meta(&s, 3, cp.epoch, 16);
    meta32(&s, 4, until);
    meta32(&s, 5, cp.counter);
    meta32(&s, 7, 2);                    /* FLAG_ENCRYPT_RESPONSE */
    meta_end(&s);
    sha_end(&s, aad);
    cp_random(iv, 12);
    gcm_ctr(&cp.gcm, iv, body, n);
    gcm_tag(&cp.gcm, iv, aad, 32, body, n, cp.tag);
    cp_envelope(&w);
    pw_bytes(&w, 10, body, n);
    pw_bytes(&x, 1, cp.pub, 65);
    pw_bytes(&sig, 1, a, x.n);           /* signer_identity */
    x.n = 0;
    pw_bytes(&x, 1, cp.epoch, 16);
    pw_bytes(&x, 2, iv, 12);
    pw_uint(&x, 3, cp.counter);
    pw_fix32(&x, 4, until);
    pw_bytes(&x, 5, cp.tag, 16);
    pw_bytes(&sig, 5, a, x.n);           /* AES_GCM_Personalized_data */
    pw_bytes(&w, 13, b, sig.n);
    cp_random(cp.uuid, 16);
    pw_bytes(&w, 51, cp.uuid, 16);
    pw_uint(&w, 52, 2);
    if (cp_ship(&w))
        cp_asked(rq);
}

/* our key for the car's list, with this role: it asks the owner for a card first. Not signed: the card is what counts */
static void cp_pair(uint32_t role)
{
    uint8_t a[80], b[90], c[100];
    pbw_t w = {cp_out + 2, 0, sizeof cp_out - 2u}, x = {a, 0, sizeof a}, y = {b, 0, sizeof b}, z = {c, 0, sizeof c};
    pw_bytes(&x, 1, cp.pub, 65);         /* PublicKey */
    pw_bytes(&y, 1, a, x.n);             /* PermissionChange: the key and its role */
    pw_uint(&y, 4, role);
    pw_bytes(&z, 5, b, y.n);             /* WhitelistOperation: addKeyToWhitelistAndAddPermissions */
    x.n = 0;
    pw_uint(&x, 1, 1);                   /* KEY_FORM_FACTOR_NFC_CARD (as other small clients name themselves) */
    pw_bytes(&z, 6, a, x.n);
    y.n = 0;
    pw_bytes(&y, 16, c, z.n);
    z.n = 0;                             /* SignedMessage: UnsignedMessage, SIGNATURE_TYPE_PRESENT_KEY */
    pw_bytes(&z, 2, b, y.n);
    pw_uint(&z, 3, 2);
    pw_bytes(&w, 1, c, z.n);
    if (y.n <= y.cap && z.n <= z.cap && cp_ship(&w)) {
        cp.pair = PAIR_SENT;
        cp.pair_info = 0;
        cp.key = KEY_UNKNOWN;
        cp_asked(RQ_PAIR);
    }
}

static int cp_parked(void) { return cp.st == CP_READY && cp.drive_n && cp.gear == G_P && cp_ms() - cp.drive_t < CP_FRESH; }
/* the lights or the horn, now or not at all: only when the car itself just said that it is parked */
static int cp_command(uint32_t rq)
{
    if ((rq != RQ_FLASH && rq != RQ_HORN) || !cp_parked() || cp.want)
        return 0;
    cp.want = (uint8_t)rq;
    cp.want_t = cp_ms();
    return 1;
}

/* ------------------------------------------------------------ receiving --- */
static void cp_session(pbr_t info, pbr_t sig)            /* a SessionInfo and its tag, for our cp.uuid */
{
    pbf_t pub, ep, f, tag;
    uint8_t key[32], t[32], x[32];
    sha_t s;
    if (pr_uint(info, 5) == 1u) {        /* SESSION_INFO_STATUS_KEY_NOT_ON_WHITELIST */
        cp.key = KEY_NO;
        return;
    }
    if (!pr_find(info, 2, &pub) || pr_len(&pub.sub) != 65u || !pr_find(info, 3, &ep) || pr_len(&ep.sub) != 16u
        || !pr_find(sig, 6, &f) || !pr_find(f.sub, 1, &tag) || pr_len(&tag.sub) != 32u) {
        cp.faults++;
        return;
    }
    if (!cp.have_k || !cr_same(cp.car_pub, pub.sub.p, 65)) {
        cp.have_k = 0;
        if (!p256_shared(cp.priv, pub.sub.p, x)) {
            cp.faults++;
            return;
        }
        sha_init(&s, 1);
        sha_add(&s, x, 32);
        sha_end(&s, t);
        cr_copy(cp.k, t, 16);
        cr_copy(cp.car_pub, pub.sub.p, 65);
        cr_wipe(x, sizeof x);
        cp.have_k = 1;
    }
    hmac_init(&s, cp.k, 16);
    sha_add(&s, "session info", 12);
    hmac_end(&s, cp.k, 16, key);
    hmac_init(&s, key, 32);
    meta8(&s, 0, 6);                     /* SIGNATURE_TYPE_HMAC */
    meta(&s, 2, cp.vin, vin_len(cp.vin));
    meta(&s, 6, cp.uuid, 16);
    meta_end(&s);
    sha_add(&s, info.p, pr_len(&info));
    hmac_end(&s, key, 32, t);
    if (!cr_same(t, tag.sub.p, 32)) {    /* (another car, or a VIN mistyped: ours is in the tag) */
        cp.have_k = 0;
        cp.faults++;
        return;
    }
    if (!cr_same(cp.epoch, ep.sub.p, 16) || pr_uint(info, 1) > cp.counter)
        cp.counter = pr_uint(info, 1);
    cr_copy(cp.epoch, ep.sub.p, 16);
    cp.clock = pr_uint(info, 4);
    cp.clock_t = cp_ms();
    gcm_key(&cp.gcm, cp.k);
    cp.st = CP_READY;
    cp.key = KEY_YES;
    cp.pair = PAIR_NONE;
    cp.next_t = cp_ms();
}

static void cp_drive(pbr_t d)            /* a DriveState */
{
    pbf_t f, g;
    float v = 0.0f, p = 0.0f;
    int fine = 0;
    uint8_t gear = G_NONE;
    while (pr_next(&d, &f)) {
        if (f.f == 1u && pr_next(&f.sub, &g)) {
            gear = (uint8_t)(g.f == 2u ? G_P : g.f == 3u ? G_R : g.f == 4u ? G_N : g.f == 5u ? G_D : G_NONE);
        } else if (f.f == 102u && !fine) {
            v = (float)(f.v > 400u ? 400u : f.v);
        } else if (f.f == 103u) {
            p = (float)(int32_t)f.v;
        } else if (f.f == 106u) {        /* the finer speed */
            union { uint32_t u; float f; } c;
            c.u = f.v;
            if (c.f >= 0.0f && c.f < 400.0f) {   /* (not for a NaN) */
                v = c.f;
                fine = 1;
            }
        }
    }
    cp.gear = gear;
    cp.kmh = v * 1.609344f;
    cp.kw = p < -500.0f ? -500.0f : p > 1000.0f ? 1000.0f : p;
    cp.drive_t = cp_ms();
    cp.drive_n++;
}

static void cp_pair_reply(pbr_t status)  /* a CommandStatus of the security computer */
{
    pbf_t f;
    if (cp.pair == PAIR_NONE || cp.pair == PAIR_REFUSED)
        return;
    if (pr_find(status, 3, &f) && pr_uint(f.sub, 1)) {
        cp.pair = PAIR_REFUSED;
        cp.pair_info = (uint8_t)pr_uint(f.sub, 1);
    } else if (pr_uint(status, 1) == 1u) {
        cp.pair = PAIR_CARD;             /* OPERATIONSTATUS_WAIT: for the card */
    }
}

static void cp_answer(pbr_t body)        /* a CarServer.Response to the request outstanding */
{
    pbf_t st, f;
    const uint32_t rq = cp.rq;
    int ok = !pr_find(body, 1, &st) || pr_uint(st.sub, 1) == 0u;
    if (rq == RQ_DRIVE) {
        if (ok && pr_find(body, 2, &f) && pr_find(f.sub, 5, &st))
            cp_drive(st.sub);
        else
            cp.faults++;
    } else if (ok) {
        cp.done_n++;
        cp.refused = 0;
    } else {
        cp.refused = 1;
    }
}

static void cp_message(pbr_t m)
{
    pbr_t none = {0, 0};
    pbf_t f, to, body = {0, 0, {0, 0}}, info = {0, 0, {0, 0}}, sig = {0, 0, {0, 0}}, req = {0, 0, {0, 0}}, x, y;
    uint32_t fault = 0, flags = 0, from = 0, now = cp_ms();
    static uint8_t plain[CP_MSG];
    int mine = 0, has_body = 0, has_info = 0;
    while (pr_next(&m, &f)) {
        switch (f.f) {
        case 4:                          /* (a FromVCSECMessage without an envelope: its CommandStatus) */
            cp_pair_reply(f.sub);
            return;
        case 6:
            mine = pr_find(f.sub, 2, &to) && pr_len(&to.sub) == 16u && cr_same(to.sub.p, cp.me, 16);
            break;
        case 7:
            from = pr_uint(f.sub, 1);
            break;
        case 10:
            body = f;
            has_body = 1;
            break;
        case 12:
            fault = pr_uint(f.sub, 2);
            break;
        case 13:
            sig = f;
            break;
        case 15:
            info = f;
            has_info = 1;
            break;
        case 50:
            req = f;
            break;
        case 52:
            flags = f.v;
            break;
        default:
            break;
        }
    }
    if (from == DOM_SECURITY) {
        if (has_body && pr_find(body.sub, 4, &x))
            cp_pair_reply(x.sub);
        return;
    }
    if (!mine || from != DOM_INFO || cp.rq == RQ_NONE || cp.rq == RQ_PAIR || pr_len(&req.sub) != 16u
        || !cr_same(req.sub.p, cp.uuid, 16))
        return;                          /* not an answer to what we asked last */
    cp.silent = 0;
    cp.fault = fault;
    if (cp.rq == RQ_HELLO) {
        cp.rq = RQ_NONE;
        cp.next_t = now + 1500u;         /* (when this is no session: again after a while) */
        if (has_info)
            cp_session(info.sub, sig.f ? sig.sub : none);
        else if (fault == FAULT_UNKNOWN_KEY || fault == FAULT_INACTIVE_KEY)
            cp.key = KEY_NO;
        return;
    }
    if (fault) {
        const uint32_t rq = cp.rq;
        cp.rq = RQ_NONE;
        cp.faults++;
        if (fault == FAULT_PRIVILEGES && rq != RQ_DRIVE) {
            cp.refused = 2;
            return;
        }
        if (fault == FAULT_UNKNOWN_KEY || fault == FAULT_INACTIVE_KEY)
            cp.key = KEY_NO;
        if (fault == 1u || fault == 2u || fault == 11u) {
            cp.next_t = now + 500u;      /* busy, timed out, starting: the session stands */
        } else {
            cp.st = CP_HELLO;            /* the counter, the epoch, the clock, the key: a new session */
            cp.next_t = now + 300u;
        }
        return;
    }
    if (!has_body || pr_len(&body.sub) > sizeof plain)
        return;
    cr_copy(plain, body.sub.p, pr_len(&body.sub));
    if (sig.f && pr_find(sig.sub, 9, &x)) {              /* AES_GCM_Response_data */
        uint8_t aad[32], t[16], hash[17];
        pbf_t iv;
        sha_t s;
        if (!pr_find(x.sub, 1, &iv) || pr_len(&iv.sub) != 12u || !pr_find(x.sub, 3, &y) || pr_len(&y.sub) != 16u) {
            cp.faults++;
            return;
        }
        hash[0] = 5;
        cr_copy(hash + 1, cp.tag, 16);
        sha_init(&s, 0);
        meta8(&s, 0, 9);                 /* SIGNATURE_TYPE_AES_GCM_RESPONSE */
        meta8(&s, 1, DOM_INFO);
        meta(&s, 2, cp.vin, vin_len(cp.vin));
        meta32(&s, 5, pr_uint(x.sub, 2));
        meta32(&s, 7, flags);
        meta(&s, 8, hash, 17);
        meta32(&s, 9, fault);
        meta_end(&s);
        sha_end(&s, aad);
        gcm_tag(&cp.gcm, iv.sub.p, aad, 32, plain, pr_len(&body.sub), t);
        if (!cr_same(t, y.sub.p, 16)) {
            cp.faults++;                 /* (the true answer may still come) */
            return;
        }
        gcm_ctr(&cp.gcm, iv.sub.p, plain, pr_len(&body.sub));
    }                                    /* (else a car from before 2024.38: it answers in the clear, as Tesla's
                                          * client takes it too) */
    {
        const pbr_t r = {plain, plain + pr_len(&body.sub)};
        const uint32_t took = now - cp.rq_t;
        uint32_t *avg = cp.rq == RQ_DRIVE ? &cp.rtt : &cp.cmd_rtt;
        *avg = *avg ? (*avg * 7u + took) / 8u : took;
        cp_answer(r);
        cp.rq = RQ_NONE;
    }
}

static void cp_bytes(const uint8_t *p, uint32_t n)       /* what the car sends, in any pieces */
{
    const uint32_t now = cp_ms();
    if (cp.in_n && now - cp.in_t > 1000u)
        cp.in_n = 0;                     /* (the rest of that one never came) */
    cp.in_t = now;
    while (n--) {
        uint32_t len;
        cp.in[cp.in_n++] = *p++;
        if (cp.in_n < 2u)
            continue;
        len = (uint32_t)cp.in[0] << 8 | cp.in[1];
        if (len > CP_MSG) {
            cp.in_n = 0;
            cp.faults++;
            return;
        }
        if (cp.in_n == len + 2u) {
            const pbr_t m = {cp.in + 2, cp.in + 2 + len};
            cp.in_n = 0;
            cp_message(m);
        }
    }
}

/* ------------------------------------------------------------ the link --- */
static void cp_open(void)                /* connected: priv, pub and vin are set */
{
    cp_random(cp.me, 16);
    cp.st = CP_HELLO;
    cp.rq = cp.want = RQ_NONE;
    cp.gear = G_NONE;
    cp.in_n = 0;
    cp.drive_n = cp.silent = cp.fault = cp.refused = 0;
    cp.pair = PAIR_NONE;
    cp.key = KEY_UNKNOWN;
    cp.kmh = cp.kw = 0.0f;
    cp.next_t = cp_ms();
}
static void cp_close(void)
{
    cp.st = CP_OFF;
    cp.rq = cp.want = RQ_NONE;
    cp.gear = G_NONE;
    cp.pair = PAIR_NONE;
}
static void cp_poll(void)                /* every pass of the main loop */
{
    static const uint8_t DRIVE[] = {0x12, 4, 0x0A, 2, 0x22, 0};     /* Action.vehicleAction.getVehicleData.getDriveState */
    static const uint8_t FLASH[] = {0x12, 3, 0xD2, 1, 0};           /* .vehicleControlFlashLightsAction (26) */
    static const uint8_t HORN[] = {0x12, 3, 0xDA, 1, 0};            /* .vehicleControlHonkHornAction (27) */
    const uint32_t now = cp_ms();
    if (cp.st == CP_OFF)
        return;
    if (cp.want && now - cp.want_t > 400u)
        cp.want = RQ_NONE;               /* too late: a light behind the beat is worse than none */
    if (cp.rq) {
        const uint32_t limit = cp.rq == RQ_HELLO ? 3000u : cp.rq == RQ_PAIR ? 1500u : 2000u;
        if (now - cp.rq_t < limit)
            return;
        if (cp.rq != RQ_PAIR && cp.silent < 255u)
            cp.silent++;
        if (cp.silent >= 3u)
            cp.st = CP_HELLO;
        cp.rq = RQ_NONE;
        cp.next_t = now;
    }
    if (cp.st == CP_READY && cp.want) {
        const uint32_t w = cp.want;
        cp.want = RQ_NONE;
        if (cp_parked())
            cp_action(w, w == RQ_FLASH ? FLASH : HORN, sizeof FLASH);
        return;
    }
    if ((int32_t)(now - cp.next_t) < 0 || (cp.hold && cp_parked() && now - cp.drive_t < 1500u))
        return;
    cp.next_t = now + (cp.period < 100u ? 100u : cp.period);
    if (cp.st == CP_HELLO)
        cp_hello();
    else
        cp_action(RQ_DRIVE, DRIVE, sizeof DRIVE);
}
#endif
