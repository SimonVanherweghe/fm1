/* SPDX-License-Identifier: MPL-2.0 */
/* car_gattc.c against a simulated car: an attribute table answers its requests as a GATT server does. The car's service
 * between others, at MTU 23 and 247, a device without it, without its CCCD, an encrypted link asked, messages both ways in
 * pieces, a link with no room to send, malformed answers. tests/gattc_test.sh */
#include <stdio.h>
#include <string.h>
#define BLE_CENTRAL 1
#define BLE_LL_ENC 1
#define BLE_SMP_LEGACY 1
#define BLE_DIAG 0
#include "car_gattc.c"

typedef struct { uint16_t h, type; uint8_t v[19]; uint8_t n; } attr_t;
#define T(x) 0x1E, 0xB9, 0xF8, 0xEB, 0x0C, 0x96, 0x88, 0x9B, 0xF0, 0x43, 0xD1, 0xB2, x, 0x02, 0, 0
#define SVC(h, u) {h, 0x2800, {(u) & 255, (u) >> 8}, 2}
#define CHR(h, props, u) {h, 0x2803, {props, (h) + 1, 0, (u) & 255, (u) >> 8}, 5}, {(h) + 1, u, {0}, 0}
#define SVCT(h) {h, 0x2800, {T(0x11)}, 16}
#define CHRT(h, props, x) {h, 0x2803, {props, (h) + 1, 0, T(x)}, 19}, {(h) + 1, 0xFFFF, {0}, 0}
#define CCC(h) {h, 0x2902, {0}, 2}
static const attr_t CAR[] = {SVC(1, 0x1800), CHR(2, 2, 0x2A00), CHR(4, 2, 0x2A01), SVC(6, 0x1801), SVCT(10),
    CHRT(11, 0x0A, 0x12), {13, 0x2901, {0}, 0}, CHRT(14, 0x22, 0x13), {16, 0x2901, {0}, 0}, CCC(17), CHRT(18, 2, 0x14),
    SVC(30, 0x180F), {0}};
static const attr_t LAST[] = {SVCT(3), CHRT(4, 0x22, 0x13), CCC(6), CHRT(7, 0x0A, 0x12), {0}};
static const attr_t LAMP[] = {SVC(1, 0x1800), CHR(2, 2, 0x2A00), SVC(5, 0x180F), CHR(6, 0x12, 0x2A19), CCC(8), {0}};
static const attr_t MUTE[] = {SVCT(3), CHRT(4, 0x0A, 0x12), CHRT(6, 0x22, 0x13), {0}};

static const attr_t *db;
static int fails, ready, failed, need_enc, enc, auth_asks, no_room, cccd[64], garble;
static uint8_t rq[256], got[1024];
static uint32_t rq_n, got_n, confirms;
static uint16_t mtu = 23, mtu_now = 23;
static uint32_t us = 5;

int ble_ll_send(uint16_t cid, const uint8_t *p, uint16_t n)
{
    if (cid != L2CAP_CID_ATT || no_room)
        return 0;
    if (p[0] == 0x1E)
        return ++confirms, 1;
    memcpy(rq, p, n);
    rq_n = n;
    return 1;
}
uint32_t ble_hw_time_us(void) { return us; }
int ble_ll_encrypted(void) { return enc; }
void ble_att_set_mtu(uint16_t m) { mtu_now = m; }
uint16_t ble_att_mtu(void) { return mtu_now; }
static void ble_central_gattc_ready(void) { ready++; }
static void ble_central_gattc_fail(uint8_t why, uint8_t code) { failed = why; (void)code; }
static int ble_central_gattc_auth(uint8_t code) { (void)code; auth_asks++; return !enc; }

static uint16_t group_end(const attr_t *a)
{
    for (a++; a->h; a++)
        if (a->type == 0x2800)
            return (uint16_t)(a->h - 1);
    return 0xFFFF;
}
static void answer(void)                 /* the server: one request, one response */
{
    uint8_t r[256], op = rq[0], err = 0x0A;
    uint32_t n = 0, len = rq_n;
    uint16_t s = ble_rd16(rq + 1), e = ble_rd16(rq + 3);
    const attr_t *a;
    rq_n = 0;
    r[0] = (uint8_t)(op + 1);
    if (op == 0x02) {
        r[1] = (uint8_t)mtu, r[2] = 0, n = 3;
    } else if (op == 0x12) {
        if (need_enc && !enc)
            err = 0x05;
        else if (s < 64 && len == 5)
            cccd[s] = rq[3], n = 1;
        else if (s == 12)
            memcpy(got + got_n, rq + 3, len - 3), got_n += len - 3, n = 1;
        else
            err = 0x03;
    } else {
        for (a = db; a->h; a++) {
            uint8_t el = op == 0x10 ? 4 + a->n : op == 0x08 ? 2 + a->n : 4;
            if (a->h < s || a->h > e || (op != 0x04 && a->type != (op == 0x10 ? 0x2800 : 0x2803)))
                continue;
            if (!n)
                r[1] = op == 0x04 ? 1 : el, n = 2;
            if (n + el > mtu_now || (op != 0x04 && r[1] != el))
                break;
            ble_wr16(r + n, a->h);
            if (op == 0x10)
                ble_wr16(r + n + 2, group_end(a)), memcpy(r + n + 4, a->v, a->n);
            else if (op == 0x08)
                memcpy(r + n + 2, a->v, a->n);
            else
                ble_wr16(r + n + 2, a->type);
            n += el;
        }
        if (garble && n)
            r[1] = (uint8_t)(garble - 1);
    }
    if (!n) {
        r[0] = 0x01, r[1] = op, ble_wr16(r + 2, s), r[4] = err, n = 5;
    }
    ble_gattc_rx(r, (uint16_t)n);
}
static void run(const attr_t *d)
{
    int i;
    db = d;
    ready = failed = auth_asks = enc = 0;
    mtu_now = 23;
    rq_n = 0;
    memset(cccd, 0, sizeof cccd);
    ble_gattc_start();
    for (i = 0; i < 100 && !ready && !failed; i++) {
        us += 11250;
        if (rq_n)
            answer();
        else if (auth_asks && !enc) {
            enc = 1;
            ble_gattc_retry();
        }
        ble_gattc_event(us);
    }
}
static void check(const char *what, int ok) { printf("%-90s %s\n", what, ok ? "ok" : "FAIL"); fails += !ok; }

static void ind(uint8_t op, uint8_t h, uint32_t n)       /* the car sends n octets */
{
    uint8_t p[256] = {op, h, 0};
    uint32_t i;
    for (i = 0; i < n; i++)
        p[3 + i] = (uint8_t)(i * 7u);
    ble_gattc_rx(p, (uint16_t)(n + 3u));
}

int main(void)
{
    uint8_t msg[330], b[600];
    uint32_t i, n;
    int g, m;
    for (i = 0; i < sizeof msg; i++)
        msg[i] = (uint8_t)(i * 31u);
    for (m = 0; m < 2; m++) {
        mtu = m ? 247 : 23;
        run(CAR);
        check("the car: subscribed to its indications", ready == 1 && !failed && cccd[17] == 2);
        got_n = 0;
        check("a message of 330 octets taken", car_tx_put(msg, sizeof msg) && !car_tx_put(msg, 5));
        for (i = 0; i < 40 && car_tx_n; i++) {
            ble_gattc_event(us += 11250);
            if (rq_n)
                answer();
        }
        check("... and the car has it, in order", !car_tx_n && got_n == sizeof msg && !memcmp(got, msg, got_n));
        car_rx_r = car_rx_w;
        n = confirms;
        ind(0x1D, 15, 20);
        ind(0x1D, 15, 200);
        ind(0x1D, 12, 9);
        i = car_rx_get(b, sizeof b);
        check("its indications: confirmed, 213's kept", confirms == n + 3 && i == 220 && b[1] == 7 && b[20] == 0 && b[21] == 7);
    }
    for (i = 0; i < 12; i++)
        ind(0x1D, 15, 200);
    check("nobody reads: what does not fit is dropped whole", car_rx_w - car_rx_r == 2000 && car_rx_lost == 2);
    check("never a MIDI link", ble_gattc_midi() == 0);
    car_tx_put(msg, 10);
    ble_gattc_event(us += 11250);
    {
        const uint8_t no[5] = {0x01, 0x12, 12, 0, 0x0E};
        rq_n = 0;
        ble_gattc_rx(no, 5);
    }
    check("a write refused: the message is given up, the link stays", !car_tx_n && !failed);
    run(LAST);
    check("the service last, 213 before 212", ready == 1 && cccd[6] == 2 && bgc.out == 8);
    need_enc = 1;
    run(CAR);
    check("encryption asked: asked, retried", ready == 1 && auth_asks == 1 && cccd[17] == 2);
    need_enc = 0;
    run(LAMP);
    check("not a car: left, and says so", !ready && failed == BLE_CF_NO_MIDI);
    run(MUTE);
    check("no CCCD: the same", !ready && failed == BLE_CF_NO_MIDI);
    no_room = 1;
    db = CAR;
    ready = failed = 0;
    ble_gattc_start();
    ble_gattc_event(us += 11250);
    check("no room to send: waits", !ready && !failed && !rq_n);
    no_room = 0;
    ble_gattc_event(us += 11250);
    check("... and asks at the next event", rq_n == 3);
    ble_gattc_event(us += 31000000);
    check("no answer in 30 s: failed", failed == BLE_CF_GATT);
    for (g = 1; g < 40; g++) {           /* any element length in the answers: it ends, one way or the other */
        garble = g;
        run(CAR);
        if (!ready && !failed)
            break;
    }
    check("malformed answers: it always comes to an end", g == 40);
    printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
