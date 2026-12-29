/* SPDX-License-Identifier: MPL-2.0 */
/* The car as the app sees it: found by the Bluetooth name its VIN gives, connected (again and again, by itself), its
 * drive state, its lights and horn. Our key is made here, on this FM-1, and never leaves it. Main loop only. */
#include "car_rx.h"
#include "car_proto.h"

typedef struct {                         /* in the settings */
    uint8_t priv[32], has_key;
    char vin[18];
    uint8_t use;                         /* connect to it by itself */
    uint8_t role;                        /* ROLE_*: what our key was offered as */
} carmem_t;

enum { CAR_NONE, CAR_FAILED, CAR_LOOKING, CAR_CONNECTING, CAR_HELLO, CAR_KEY, CAR_CARD, CAR_READY, CAR_SILENT, CAR_REST };
static struct {
    carmem_t *mem;
    uint8_t changed;                     /* mem changed: to be saved */
    uint8_t busy, link;                  /* a connection under way or up; up */
    uint8_t rest;                        /* parked long and nobody plays: let go, so that the car can sleep */
    uint8_t want_pair;
    char name[19];                       /* the car's Bluetooth name */
    uint8_t others;                      /* Teslas around that are not this one */
    struct plat_ble_peer peer;
    uint8_t seen;
    uint32_t seen_t, others_t, t_try, t_poll, wait, pair_t, quiet_t;
    const char *why;
} car;

static uint32_t cp_ms(void) { return plat_ms(); }
#ifdef PLAT_HOST
#include "carsim.h"
#else
static void cp_random(uint8_t *p, uint32_t n)
{
    while (n) {
        const uint8_t k = (uint8_t)(n > 32u ? 32u : n);
        ble_hw_rand(p, k);
        p += k;
        n -= k;
    }
}
static int cp_send(const uint8_t *p, uint32_t n) { return car_tx_put(p, n); }
static int car_dev(void) { return plat_ble_device(); }
static void car_scan(void) { plat_ble_scan(1); }
static int car_dial(void) { return plat_ble_connect_peer(&car.peer); }
static void car_hangup(void) { plat_ble_disconnect(); }
static int car_fail(void) { return plat_ble_device_fail(0); }
#endif

static int vin_char(char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z' && c != 'I' && c != 'O' && c != 'Q'); }
static int vin_ok(const char *v)
{
    uint32_t i;
    for (i = 0; i < 17u; i++)
        if (!vin_char(v[i]))
            return 0;
    return v[17] == 0;
}

static void car_name(void)               /* "S", the first 8 octets of SHA-1 of the VIN, "C" */
{
    static const char HEX[] = "0123456789abcdef";
    uint8_t h[32];
    uint32_t i;
    sha_t s;
    sha_init(&s, 1);
    sha_add(&s, car.mem->vin, 17);
    sha_end(&s, h);
    car.name[0] = 'S';
    for (i = 0; i < 8u; i++) {
        car.name[1u + 2u * i] = HEX[h[i] >> 4];
        car.name[2u + 2u * i] = HEX[h[i] & 15u];
    }
    car.name[17] = 'C';
    car.name[18] = 0;
    car.seen = 0;
}

static int car_key(void)                 /* our key: there, or made now. 0: no randomness (never seen) */
{
    carmem_t *m = car.mem;
    if (m->has_key && p256_public(m->priv, cp.pub)) {
        cr_copy(cp.priv, m->priv, 32);
        return 1;
    }
    for (uint32_t tries = 0; tries < 8u; tries++) {
        uint8_t b[32], was[32], same = 0;
        uint32_t i, t;
        sha_t s;
        sha_init(&s, 0);
        cp_random(was, 32);
        for (i = 0; i < 64u; i++) {
            cp_random(b, 32);
            same |= (uint8_t)cr_same(b, was, 32);
            cr_copy(was, b, 32);
            t = plat_ms();
            sha_add(&s, b, 32);
            sha_add(&s, &t, 4);
        }
        sha_end(&s, m->priv);
        cr_wipe(b, 32);
        cr_wipe(was, 32);
        if (!same && p256_public(m->priv, cp.pub)) {
            cr_copy(cp.priv, m->priv, 32);
            m->has_key = 1;
            car.changed = 1;
            return 1;
        }
    }
    cr_wipe(m->priv, 32);
    return 0;
}

/* an advertising PDU (header 2, AdvA 6, data): the platform hands over ADV_IND and SCAN_RSP */
void app_ble_scan_report(const uint8_t *pdu, uint32_t n, uint32_t rssi)
{
    const uint8_t *d = pdu + 8;
    uint32_t i, k;
    (void)rssi;
    if (n < 8u)
        return;
    for (i = 0, n -= 8u; i + 1u < n && d[i] && i + 1u + d[i] <= n; i += 1u + d[i]) {
        const uint8_t *v = d + i + 2u;
        if ((d[i + 1u] != 9u && d[i + 1u] != 8u) || d[i] != 19u || v[0] != 'S' || v[17] != 'C')
            continue;
        for (k = 0; k < 18u && v[k] == (uint8_t)car.name[k]; k++)
            ;
        if (k < 18u) {
            car.others = 1;
            car.others_t = plat_ms();
            continue;
        }
        for (k = 0; k < 6u; k++)
            car.peer.addr[k] = pdu[2u + k];
        car.peer.addr_rand = pdu[0] >> 6 & 1u;
        car.seen = 1;
        car.seen_t = plat_ms();
    }
}
void app_ble_device_keys(const struct plat_ble_keys *k) { (void)k; }   /* (a Tesla asks for no Bluetooth pairing) */

static void car_drop(void)               /* the connection ends, by us */
{
    if (car.busy)
        car_hangup();
    cp_close();
    car.busy = car.link = car.want_pair = 0;
    car.wait = plat_ms() + 1500u;
}
static void car_vin_changed(void)        /* and connect to it */
{
    car_drop();
    car_name();
    car.mem->use = 1;
    car.changed = 1;
    car.why = 0;
    car.rest = 0;
}
static void car_let_go(void)
{
    car_drop();
    car.mem->use = 0;
    car.changed = 1;
    car.why = 0;
}
static void car_awake(void)              /* somebody plays */
{
    car.quiet_t = plat_ms();
    car.rest = 0;
}

static int car_state(void)
{
    if (!car.mem->use || !vin_ok(car.mem->vin))
        return CAR_NONE;
    if (plat_ble_state() == BLE_FAILED)
        return CAR_FAILED;
    if (car.rest)
        return CAR_REST;
    if (!car.busy)
        return CAR_LOOKING;
    if (!car.link)
        return CAR_CONNECTING;
    if (cp.pair == PAIR_SENT || cp.pair == PAIR_CARD || car.want_pair)
        return CAR_CARD;
    if (cp.key == KEY_NO)
        return CAR_KEY;
    if (cp.st == CP_READY)
        return CAR_READY;
    return cp.silent >= 3u ? CAR_SILENT : CAR_HELLO;
}
/* the drive state is there and new enough to make music of */
static int car_live(void) { return car.link && cp.drive_n && plat_ms() - cp.drive_t < 5000u; }

static void car_pair(uint32_t role)
{
    car.mem->role = (uint8_t)role;
    car.changed = 1;
    car.want_pair = 1;
    car.pair_t = plat_ms();
}

static void car_poll(void)               /* every pass of the main loop */
{
    const uint32_t now = plat_ms();
    uint8_t b[256];
    uint32_t n;
    int d;
#ifdef PLAT_HOST
    sim_poll(now);
#endif
    while ((n = car_rx_get(b, sizeof b)) != 0)
        if (car.link)
            cp_bytes(b, n);
    if (car.link) {
        if (car.want_pair && !cp.rq) {
            car.want_pair = 0;
            cp_pair(car.mem->role);
        }
        if (cp.pair != PAIR_NONE && cp.pair != PAIR_REFUSED && now - car.pair_t > 90000u)
            cp.pair = PAIR_NONE;         /* nobody came with a card */
        cp_poll();
    }
    if (now - car.t_poll < 100u)
        return;
    car.t_poll = now;
    if (plat_ble_state() != BLE_READY || !car.mem->use || !vin_ok(car.mem->vin))
        return;
    if (car_live() && cp.gear != G_P)
        car.quiet_t = now;
    if (car.link && now - car.quiet_t > 300000u) {
        car_drop();                      /* five minutes of silence, parked or asleep: the car may sleep (on) */
        car.rest = 1;
    }
    if (car.rest)
        return;
    if (car.others && now - car.others_t > 10000u)
        car.others = 0;
    d = car_dev();
    if (car.busy) {
        if (d == BLE_DEV_READY && !car.link) {
            if (!car_key()) {
                car_let_go();
                car.why = "no key could be made";
                return;
            }
            cr_copy((uint8_t *)cp.vin, (const uint8_t *)car.mem->vin, 18);
            cp_open();
            car.link = 1;
            car.why = 0;
            car.quiet_t = plat_ms();
        } else if (d == BLE_DEV_CONNECTING && now - car.t_try > 8000u) {
            car_hangup();
        } else if (d == BLE_DEV_OFF || d == BLE_DEV_SCANNING) {
            car.why = car_fail() == PLAT_BLE_CF_NO_MIDI ? "it does not answer as a Tesla" : car.link ? "connection lost" : 0;
            cp_close();
            car.busy = car.link = car.want_pair = car.seen = 0;
            car.wait = now + 1500u;
        }
        return;
    }
    if (d != BLE_DEV_SCANNING) {
        car_scan();
        return;
    }
    if (!car.seen || now - car.seen_t > 5000u || (int32_t)(now - car.wait) < 0)
        return;
    if (car_dial() == 0) {
        car.busy = 1;
        car.t_try = now;
    } else {
        car.wait = now + 1500u;
    }
}
