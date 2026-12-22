/* SPDX-License-Identifier: MPL-2.0 */
/* The sensors as the app sees them: the scan's list of heart rate straps and watches, the connection to one of them (and
 * back to it by itself when it is lost), and the values with their age. Main loop only. */
#include "sensor_rx.h"

/* ------------------------------------------------------------ the list --- */
#define SN_MAX 6u
typedef struct {
    uint8_t addr[6], rnd, used, svc;     /* svc: SN_* advertised (0: not a sensor, or not yet known to be one) */
    char name[21];
    uint32_t seen;
} sensor_t;
static sensor_t sn_list[SN_MAX];

static void sn_ad(sensor_t *s, const uint8_t *d, uint32_t n)   /* the advertisement's services and name */
{
    uint32_t i, k, j;
    for (i = 0; i + 1u < n && d[i] && i + 1u + d[i] <= n; i += 1u + d[i]) {
        const uint8_t type = d[i + 1u], *v = d + i + 2u;
        const uint32_t len = d[i] - 1u;
        if (type == 2u || type == 3u) {  /* 16-bit services */
            for (k = 0; k + 2u <= len; k += 2u) {
                const uint32_t u = v[k] | (uint32_t)v[k + 1u] << 8;
                s->svc |= u == SN_UUID_HR_SVC ? SN_HR : u == SN_UUID_RSC_SVC ? SN_RSC : 0u;
            }
        } else if (type == 9u || (type == 8u && !s->name[0])) {
            for (k = j = 0; k < len && j < sizeof s->name - 1u; k++)
                if (v[k] >= 32u && v[k] < 127u)
                    s->name[j++] = (char)v[k];
            s->name[j] = 0;
        }
    }
}

/* an advertising PDU (header 2, AdvA 6, data): the platform hands over ADV_IND and SCAN_RSP */
void app_ble_scan_report(const uint8_t *pdu, uint32_t n, uint32_t rssi)
{
    const uint32_t now = plat_ms();
    uint32_t i, k, best = SN_MAX;
    sensor_t *s;
    (void)rssi;
    if (n < 8u)
        return;
    for (i = 0; i < SN_MAX; i++) {
        for (k = 0; k < 6u && sn_list[i].addr[k] == pdu[2u + k]; k++)
            ;
        if (sn_list[i].used && k == 6u && sn_list[i].rnd == (pdu[0] >> 6 & 1u)) {
            best = i;
            break;
        }
    }
    if (best == SN_MAX) {                /* a new one: only when it is a sensor (the air is full of others) */
        sensor_t t = {{0}, 0, 1, 0, {0}, 0};
        sn_ad(&t, pdu + 8, n - 8u);
        if (!t.svc)
            return;
        for (i = 0; i < SN_MAX; i++)
            if (!sn_list[i].used)
                break;
        if (i == SN_MAX)
            return;
        best = i;
        for (k = 0; k < 6u; k++)
            t.addr[k] = pdu[2u + k];
        t.rnd = pdu[0] >> 6 & 1u;
        sn_list[best] = t;
    }
    s = &sn_list[best];
    sn_ad(s, pdu + 8, n - 8u);
    s->seen = now;
}

static void sn_age(uint32_t now)
{
    uint32_t i;
    for (i = 0; i < SN_MAX; i++)
        if (sn_list[i].used && now - sn_list[i].seen > 10000u)
            sn_list[i].used = 0;
}

static int sn_at(uint32_t row)           /* the list's row -> its slot, -1 none */
{
    uint32_t i;
    for (i = 0; i < SN_MAX; i++)
        if (sn_list[i].used && row-- == 0u)
            return (int)i;
    return -1;
}

/* ------------------------------------------------------ the connection --- */
/* the sensor remembered (in the settings): found by its address, or by its name behind a private one */
typedef struct {
    struct plat_ble_peer peer;
    uint8_t known, off;                  /* off: let go by hand, not connected again by itself */
    char name[21];
} remembered_t;

#ifdef PLAT_HOST                         /* the simulator: tests/ play the sensor over SysEx (app_sysex below) */
static int host_dev = BLE_DEV_OFF, host_fail;
static uint32_t host_t;
static int sn_dev(void)
{
    if (host_dev == BLE_DEV_CONNECTING && plat_ms() - host_t > 300u)
        host_dev = BLE_DEV_READY, sn_have = SN_HR | SN_RSC;
    return host_dev;
}
static void sn_scan(void) { host_dev = plat_ble_state() == BLE_READY ? BLE_DEV_SCANNING : BLE_DEV_OFF; }
static int sn_connect_to(const struct plat_ble_peer *p) { (void)p; host_dev = BLE_DEV_CONNECTING; host_t = plat_ms(); return 0; }
static void sn_hangup(void) { host_dev = BLE_DEV_OFF; sn_have = 0; }
static int sn_fail(void) { return host_fail; }
#else
static int sn_dev(void) { return plat_ble_device(); }
static void sn_scan(void) { plat_ble_scan(1); }
static int sn_connect_to(const struct plat_ble_peer *p) { return plat_ble_connect_peer(p); }
static void sn_hangup(void) { plat_ble_disconnect(); }
static int sn_fail(void) { return plat_ble_device_fail(0); }
#endif

static struct {
    remembered_t *mem;                   /* the settings' */
    uint8_t busy, changed;               /* a connection under way or up; the remembered one changed (to be saved) */
    uint8_t link;                        /* the connection is up */
    const char *why;                     /* the last one's end, in words; 0 none */
    uint32_t t_try, t_poll, wait;        /* when it began; the next look; no new try before this long */
    uint32_t hr_n, rsc_n, hr_t, rsc_t;   /* the counters seen, and when they moved */
    uint8_t hr_any, rsc_any;
} sn;

static void sn_connect(int slot)         /* a sensor of the list, by hand or by itself */
{
    const sensor_t *s = &sn_list[slot];
    remembered_t *m = sn.mem;
    uint32_t k;
    int same = m->known;
    for (k = 0; k < sizeof s->name && same; k++) {
        same = s->name[k] == m->name[k];
        if (!s->name[k])
            break;
    }
    if (!same) {                         /* another one: nothing of the last one's bond */
        remembered_t z = {{{0}, 0, 0, 0, {0}, {0}, 0}, 1, 0, {0}};
        *m = z;
        for (k = 0; k < sizeof s->name; k++)
            m->name[k] = s->name[k];
        sn.changed = 1;
    }
    for (k = 0; k < 6u; k++) {
        if (m->peer.addr[k] != s->addr[k])
            sn.changed = 1;
        m->peer.addr[k] = s->addr[k];
    }
    m->peer.addr_rand = s->rnd;
    m->off = 0;
    if (sn_connect_to(&m->peer) == 0) {
        sn.busy = 1;
        sn.why = 0;
        sn.t_try = plat_ms();
    }
}

static void sn_let_go(void)
{
    sn.mem->off = 1;
    sn.why = 0;
    sn_hangup();
}

void app_ble_device_keys(const struct plat_ble_keys *k)      /* a pairing: the bond, kept with the sensor */
{
    struct plat_ble_peer *p = &sn.mem->peer;
    uint32_t i;
    if (!(k->has & PLAT_BLE_KEYS_LTK))
        return;
    for (i = 0; i < 16u; i++)
        p->ltk[i] = k->ltk[i];
    for (i = 0; i < 8u; i++)
        p->rand[i] = k->rand[i];
    p->ediv = k->ediv;
    p->bonded = 1;
    p->sec = k->has & PLAT_BLE_KEYS_AUTH ? PLAT_BLE_PEER_AUTH | PLAT_BLE_PEER_MITM : 0u;
    sn.changed = 1;
}

static void sn_ended(uint32_t now)       /* the connection is gone, or never came */
{
    struct plat_ble_peer *p = &sn.mem->peer;
    sn.busy = sn.link = 0;
    sn.wait = now + 1500u;
    if (sn.mem->off)
        return;
    switch (sn_fail()) {
    case PLAT_BLE_CF_NO_MIDI:            /* (sensor_gattc.c: neither service) */
        sn.why = "geen hartslag gevonden";
        sn.mem->off = 1;
        break;
    case PLAT_BLE_CF_NEED_MITM:
        p->bonded = 0;
        p->sec = PLAT_BLE_PEER_MITM;
        sn.why = "vraagt een code";
        break;
    case PLAT_BLE_CF_KEY:
    case PLAT_BLE_CF_PAIRING:
    case PLAT_BLE_CF_AUTH:
        p->bonded = 0;
        sn.why = "koppelen mislukt";
        break;
    default:
        sn.why = "verbinding weg";
    }
}

static void sn_poll(void)                /* every pass of the main loop */
{
    const uint32_t now = plat_ms();
    uint32_t i, k;
    int d;
    if (sn_hr_n != sn.hr_n) {
        sn.hr_n = sn_hr_n;
        sn.hr_t = now;
        sn.hr_any = 1;
    } else if (now - sn.hr_t > 6000u) {
        sn.hr_any = 0;
    }
    if (sn_rsc_n != sn.rsc_n) {
        sn.rsc_n = sn_rsc_n;
        sn.rsc_t = now;
        sn.rsc_any = 1;
    } else if (now - sn.rsc_t > 6000u) {
        sn.rsc_any = 0;
    }
    if (now - sn.t_poll < 100u)
        return;
    sn.t_poll = now;
    if (plat_ble_state() != BLE_READY)
        return;
    d = sn_dev();
    if (sn.busy) {
        if (d == BLE_DEV_READY)
            sn.link = 1;
        else if (d == BLE_DEV_CONNECTING && now - sn.t_try > 8000u)
            sn_hangup();
        else if (d == BLE_DEV_OFF || d == BLE_DEV_SCANNING)
            sn_ended(now);
        return;
    }
    if (d != BLE_DEV_SCANNING) {
        sn_scan();
        return;
    }
    sn_age(now);
    if (!sn.mem->known || sn.mem->off || (int32_t)(now - sn.wait) < 0)
        return;
    for (i = 0; i < SN_MAX; i++) {       /* the one of last time is there: back to it */
        const sensor_t *s = &sn_list[i];
        if (!s->used || !s->svc)
            continue;
        for (k = 0; k < 6u && s->addr[k] == sn.mem->peer.addr[k]; k++)
            ;
        if (k < 6u) {
            for (k = 0; k < sizeof s->name && s->name[k] && s->name[k] == sn.mem->name[k]; k++)
                ;
            if (!k || s->name[k] || sn.mem->name[k])
                continue;
        }
        sn_connect((int)i);
        return;
    }
}

/* the heart rate, 0: none now */
static uint32_t sn_hr(void) { return sn.hr_any ? sn_hr_w : 0u; }

/* the steps a minute of both feet; 0 standing still, -1 no foot pod. Some send one foot's (so does a Garmin with some
 * straps): the length of a step says which. mode: 0 by itself, 1 as sent, 2 doubled */
static int32_t sn_steps(uint32_t mode)
{
    const uint32_t w = sn_rsc_w, cad = w & 0xFFu, v = w >> 16;
    int twice;
    if (!sn.rsc_any)
        return -1;
    if (!cad)
        return 0;
    if (mode)
        twice = mode == 2u;
    else if (cad > 110u)
        twice = 0;
    else if (v)                          /* a step longer than 0.9 m at so few steps: that was two (v / 256 * 60 / cad) */
        twice = v * 600u > 9u * 256u * cad;
    else
        twice = cad < 100u;
    return (int32_t)(twice ? cad * 2u : cad);
}

#ifdef PLAT_HOST
/* the tests' sensor: F0 7D 42 <what> <bytes as two nibbles each> F7. what: 1 an advertising PDU, 2 a heart rate
 * notification, 3 a running speed and cadence one, 4 the link drops, for a reason (PLAT_BLE_CF_*) */
int app_sysex(const uint8_t *p, uint32_t n)
{
    uint8_t b[64];
    uint32_t i;
    if (n < 3u || p[0] != 0x7Du || p[1] != 0x42u)
        return 0;
    for (i = 0; 4u + 2u * i < n && i < sizeof b; i++)
        b[i] = (uint8_t)(p[3u + 2u * i] << 4 | p[4u + 2u * i]);
    if (p[2] == 1u && host_dev == BLE_DEV_SCANNING)
        app_ble_scan_report(b, i, 60u);
    else if (p[2] == 2u)
        sn_rx_hr(b, i);
    else if (p[2] == 3u)
        sn_rx_rsc(b, i);
    else if (p[2] == 4u) {
        host_fail = i ? b[0] : PLAT_BLE_CF_LOST;
        sn_hangup();
    }
    return 1;
}
#endif
