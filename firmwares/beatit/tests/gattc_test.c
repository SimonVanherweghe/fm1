/* SPDX-License-Identifier: MPL-2.0 */
/* sensor_gattc.c against simulated sensors: an attribute table answers its requests as a GATT server does, 23 octets a
 * PDU. A watch in Virtual Run (both services), a strap (heart rate alone, an encrypted link asked), a sensor without
 * either, a characteristic without a CCCD, a link with no room to send, malformed answers. tests/gattc_test.sh */
#include <stdio.h>
#include <string.h>
#define BLE_CENTRAL 1
#define BLE_LL_ENC 1
#define BLE_SMP_LEGACY 1
#define BLE_DIAG 0
#include "sensor_gattc.c"

typedef struct { uint16_t h, type; uint8_t v[8]; uint8_t n; } attr_t;
#define SVC(h, u) {h, 0x2800, {(u) & 255, (u) >> 8}, 2}
#define CHR(h, props, u) {h, 0x2803, {props, (h) + 1, 0, (u) & 255, (u) >> 8}, 5}, {(h) + 1, u, {0}, 0}
#define CCC(h) {h, 0x2902, {0}, 2}
static const attr_t WATCH[] = {SVC(1, 0x1800), CHR(2, 2, 0x2A00), CHR(4, 2, 0x2A01), SVC(6, 0x1801), SVC(10, 0x180A),
    CHR(11, 2, 0x2A29), SVC(20, 0x180D), CHR(21, 0x10, 0x2A37), CCC(23), CHR(24, 2, 0x2A38), SVC(40, 0x1814),
    CHR(41, 2, 0x2A54), CHR(43, 0x10, 0x2A53), {45, 0x2901, {0}, 0}, CCC(46), {0}};
static const attr_t STRAP[] = {SVC(1, 0x1800), CHR(2, 2, 0x2A00), SVC(5, 0x180D), CHR(6, 0x10, 0x2A37), CCC(8),
    SVC(9, 0x180F), CHR(10, 0x12, 0x2A19), CCC(12), {0}};
static const attr_t LAMP[] = {SVC(1, 0x1800), CHR(2, 2, 0x2A00), SVC(5, 0x180F), CHR(6, 0x12, 0x2A19), CCC(8), {0}};
static const attr_t ODD[] = {SVC(1, 0x180D), CHR(2, 0x10, 0x2A37), SVC(10, 0x1814), CHR(11, 0x10, 0x2A53), CCC(13), {0}};

static const attr_t *db;
static int fails, ready, failed, need_enc, enc, auth_asks, no_room, cccd[64], garble;
static uint8_t rq[32], rq_n;
static uint32_t us = 5;

int ble_ll_send(uint16_t cid, const uint8_t *p, uint16_t n)
{
    if (cid != L2CAP_CID_ATT || no_room)
        return 0;
    memcpy(rq, p, n);
    rq_n = (uint8_t)n;
    return 1;
}
uint32_t ble_hw_time_us(void) { return us; }
int ble_ll_encrypted(void) { return enc; }
void ble_att_set_mtu(uint16_t m) { (void)m; }
uint16_t ble_att_mtu(void) { return 23; }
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
    uint8_t r[23], op = rq[0], n = 0, err = 0x0A;
    uint16_t s = ble_rd16(rq + 1), e = ble_rd16(rq + 3);
    const attr_t *a;
    rq_n = 0;
    r[0] = (uint8_t)(op + 1);
    if (op == 0x02) {
        r[1] = 23, r[2] = 0, n = 3;
    } else if (op == 0x12) {
        if (need_enc && !enc)
            err = 0x05;
        else
            cccd[s] = rq[3], n = 1;
    } else {
        for (a = db; a->h; a++) {
            uint8_t el = op == 0x10 ? 6 : op == 0x08 ? 7 : 4;
            if (a->h < s || a->h > e || (op != 0x04 && a->type != (op == 0x10 ? 0x2800 : 0x2803)))
                continue;
            if (!n)
                r[1] = op == 0x04 ? 1 : el, n = 2;
            if (n + el > 23)
                break;
            ble_wr16(r + n, a->h);
            if (op == 0x10)
                ble_wr16(r + n + 2, group_end(a)), memcpy(r + n + 4, a->v, 2);
            else if (op == 0x08)
                memcpy(r + n + 2, a->v, 5);
            else
                ble_wr16(r + n + 2, a->type);
            n = (uint8_t)(n + el);
        }
        if (garble && n)
            r[1] = (uint8_t)(garble - 1);
    }
    if (!n) {
        r[0] = 0x01, r[1] = op, ble_wr16(r + 2, s), r[4] = err, n = 5;
    }
    ble_gattc_rx(r, n);
}
static void run(const attr_t *d)
{
    int i;
    db = d;
    ready = failed = auth_asks = enc = 0;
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

int main(void)
{
    static const uint8_t hr[] = {0x1B, 22, 0, 0x16, 151, 0x9A, 0x01}, rsc[] = {0x1B, 44, 0, 0x04, 0xEE, 0x02, 86, 1, 2, 3, 4},
                         hr16[] = {0x1B, 22, 0, 0x01, 0x8C, 0x00}, off[] = {0x1B, 22, 0, 0x04, 90}, cut[] = {0x1B, 44, 0, 0x04};
    uint32_t n;
    int g;
    run(WATCH);
    check("a watch: both services subscribed, ready once", ready == 1 && !failed && cccd[23] == 1 && cccd[46] == 1 &&
          sn_have == (SN_HR | SN_RSC));
    ble_gattc_rx(hr, sizeof hr);
    ble_gattc_rx(rsc, sizeof rsc);
    check("its notifications: heart rate 151 (with an RR interval), 750/256 m/s, cadence 86", sn_hr_w == 151 &&
          sn_rsc_w == (750u << 16 | 86u));
    ble_gattc_rx(hr16, sizeof hr16);
    check("a heart rate in 16 bits", sn_hr_w == 140);
    ble_gattc_rx(off, sizeof off);
    check("no skin contact: no heart rate", sn_hr_w == 0);
    n = sn_rsc_n;
    ble_gattc_rx(cut, sizeof cut);
    check("a notification cut short is dropped", sn_rsc_n == n);
    check("never a MIDI link", ble_gattc_midi() == 0);
    need_enc = 1;
    run(STRAP);
    check("a strap that wants encryption: asked, retried, the heart rate alone", ready == 1 && auth_asks == 1 &&
          cccd[8] == 1 && !cccd[12] && sn_have == SN_HR);
    need_enc = 0;
    run(LAMP);
    check("neither service: left, and says so", !ready && failed == BLE_CF_NO_MIDI && !sn_have);
    run(ODD);
    check("a service without a CCCD is passed over, the other one taken", ready == 1 && sn_have == SN_RSC && cccd[13] == 1);
    no_room = 1;
    db = WATCH;
    ready = failed = 0;
    ble_gattc_start();
    ble_gattc_event(us += 11250);
    check("no room to send: waits", !ready && !failed && !rq_n);
    no_room = 0;
    ble_gattc_event(us += 11250);
    check("... and asks at the next event", rq_n == 3);
    ble_gattc_event(us += 31000000);
    check("no answer in 30 s: failed", failed == BLE_CF_GATT);
    rq_n = 0;
    for (g = 1; g < 40; g++) {           /* any element length in the answers: it ends, one way or the other */
        garble = g;
        run(WATCH);
        if (!ready && !failed)
            break;
    }
    check("malformed answers: it always comes to an end", g == 40);
    printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
