/* SPDX-License-Identifier: MPL-2.0 */
/* The ATT client of the central role for a Tesla, in the place of fm1-base's bt/ble/ble_gattc.c (the same calls,
 * ble_host.h; Henri David's, whose handling of security this keeps):
 *   1. Exchange MTU;
 *   2. Read By Group Type over the primary services -> the range of the car's service (00000211-b2d1-...);
 *   3. Read By Type 0x2803 -> its two characteristics (212 to write to, 213 indicates), Find Information -> 213's CCCD,
 *      Write Request CCCD = indications;
 *   4. ready: car_rx.h's messages go out as Write Requests of an MTU each, one at a time; the indications come in.
 * One request outstanding, 30 s at most. Runs in the BLE interrupts. */
#include "ble.h"
#include "ble_host.h"
#include "ble_hw.h"
#include "ble_ll.h"
#include "ble_util.h"
#include "ble_diag.h"
#include "car_rx.h"

enum { G_IDLE, G_MTU, G_SVC, G_CHR, G_DSC, G_CCCD, G_READY, G_FAIL };
enum { GE_AUTHEN = 0x05, GE_KEY_SIZE = 0x0C, GE_ENC = 0x0F };
/* 0000021x-b2d1-43f0-9b88-960cebf8b91e, the least significant octet first; x at 12 */
static const uint8_t GC_UUID[16] = {0x1E, 0xB9, 0xF8, 0xEB, 0x0C, 0x96, 0x88, 0x9B, 0xF0, 0x43, 0xD1, 0xB2, 0x11, 0x02, 0, 0};
#define GC_OUT 0x12u
#define GC_IN 0x13u

/* (ble_central.c) */
static void ble_central_gattc_ready(void);
static void ble_central_gattc_fail(uint8_t why, uint8_t code);
static int ble_central_gattc_auth(uint8_t code);

static struct {
    uint8_t st, wait_sec, due;                 /* G_*; a request waits for the link's security; one waits for room */
    uint8_t late_n;                            /* asked again after Insufficient Encryption on the encrypted link */
    uint8_t cccd;                              /* what its CCCD gets: 2 indications, 1 notifications */
    uint32_t late_at;                          /* when to ask again (0: not waiting) */
    uint8_t req[3u + 244u];                    /* the request outstanding (sent again after security) */
    uint16_t req_n;
    uint32_t t_req;                            /* when it went */
    uint16_t s, e, out, in, end;               /* the service's range; the values' handles; 213's last handle */
    uint16_t sent, part;                       /* of the message under way: octets the car has; in the request now */
} bgc;

static void gc_send(void)
{
    if (!ble_ll_send(L2CAP_CID_ATT, bgc.req, bgc.req_n)) {
        bgc.due = 1;                           /* no room now: the next event */
        return;
    }
    bgc.due = 0;
    bgc.t_req = ble_hw_time_us() | 1u;         /* (0: nothing outstanding) */
}

static void gc_req_range(uint8_t st, uint8_t op, uint16_t s, uint16_t e, uint16_t type)
{
    bgc.st = st;
    BLE_DG(ble_dgc.gc_state = st);
    bgc.req[0] = op;
    ble_wr16(bgc.req + 1, s);
    ble_wr16(bgc.req + 3, e);
    ble_wr16(bgc.req + 5, type);
    bgc.req_n = type ? 7u : 5u;
    gc_send();
}

static void gc_fail(uint8_t why, uint8_t code)
{
    bgc.st = G_FAIL;
    BLE_DG(ble_dgc.gc_state = G_FAIL);
    ble_central_gattc_fail(why, code);
}

static int gc_uuid(const uint8_t *p, uint8_t which)     /* 0000021x-..., x: which */
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        if (p[i] != (i == 12u ? which : GC_UUID[i]))
            return 0;
    return 1;
}

static void gc_services_done(void)
{
    if (bgc.s)
        gc_req_range(G_CHR, 0x08, bgc.s, bgc.e, 0x2803);
    else
        gc_fail(BLE_CF_NO_MIDI, 0);            /* (car.h: "not a Tesla") */
}

/* Read By Group Type Response: handle, end, UUID (all of one length) */
static void gc_groups_rsp(const uint8_t *p, uint16_t n)
{
    uint16_t i, el = p[1], last = 0;
    if (el < 6u) {
        gc_fail(BLE_CF_GATT, 0);
        return;
    }
    for (i = 2; i + el <= n; i = (uint16_t)(i + el)) {
        last = ble_rd16(p + i + 2);
        if (el == 20u && gc_uuid(p + i + 4, GC_UUID[12])) {
            bgc.s = ble_rd16(p + i);
            bgc.e = last;
        }
    }
    if (bgc.s || last < ble_rd16(bgc.req + 1) || last == 0xFFFFu)
        gc_services_done();                    /* (found; or the last one, or a server that does not move on) */
    else
        gc_req_range(G_SVC, 0x10, (uint16_t)(last + 1u), 0xFFFF, 0x2800);
}

static void gc_chars_done(void)
{
    if (!bgc.end)
        bgc.end = bgc.e;
    if (bgc.out && bgc.in && bgc.in < bgc.end)
        gc_req_range(G_DSC, 0x04, (uint16_t)(bgc.in + 1u), bgc.end, 0);
    else
        gc_fail(BLE_CF_NO_MIDI, 1);
}

/* Read By Type Response (0x2803 declarations): handle, properties, value handle, UUID */
static void gc_chars_rsp(const uint8_t *p, uint16_t n)
{
    uint16_t i, el = p[1], last = 0;
    if (el < 7u) {
        gc_fail(BLE_CF_GATT, 0);
        return;
    }
    for (i = 2; i + el <= n; i = (uint16_t)(i + el)) {
        last = ble_rd16(p + i);
        if (bgc.in && !bgc.end && last > bgc.in)
            bgc.end = (uint16_t)(last - 1u);   /* the declaration after 213's: it ends before it */
        if (el != 21u)
            continue;
        if (gc_uuid(p + i + 5, GC_OUT) && (p[i + 2] & 0x08u))
            bgc.out = ble_rd16(p + i + 3);     /* (write among its properties) */
        if (gc_uuid(p + i + 5, GC_IN) && (p[i + 2] & 0x30u)) {
            bgc.in = ble_rd16(p + i + 3);
            bgc.cccd = p[i + 2] & 0x20u ? 2u : 1u;
        }
    }
    if (last >= bgc.e || last < ble_rd16(bgc.req + 1))   /* the service's end */
        gc_chars_done();
    else
        gc_req_range(G_CHR, 0x08, (uint16_t)(last + 1u), bgc.e, 0x2803);
}

/* Find Information Response: handle + UUID pairs (format 1: 16-bit, 2: 128-bit) */
static void gc_descs_rsp(const uint8_t *p, uint16_t n)
{
    uint16_t i, el = p[1] == 1u ? 4u : 18u, last = 0;
    for (i = 2; i + el <= n; i = (uint16_t)(i + el)) {
        last = ble_rd16(p + i);
        if (el == 4u && ble_rd16(p + i + 2) == 0x2902u) {
            bgc.st = G_CCCD;
            BLE_DG(ble_dgc.gc_state = G_CCCD);
            bgc.req[0] = 0x12;                 /* Write Request: indications */
            ble_wr16(bgc.req + 1, last);
            ble_wr16(bgc.req + 3, bgc.cccd);
            bgc.req_n = 5;
            gc_send();
            return;
        }
    }
    if (last < ble_rd16(bgc.req + 1) || last >= bgc.end)
        gc_fail(BLE_CF_NO_MIDI, 2);
    else
        gc_req_range(G_DSC, 0x04, (uint16_t)(last + 1u), bgc.end, 0);
}

/* ready: the message waiting, a piece at a time */
static void gc_write(void)
{
    const uint32_t n = car_tx_n;
    uint32_t max = ble_att_mtu(), i;
    if (bgc.st != G_READY || bgc.t_req || bgc.due || bgc.wait_sec || bgc.late_at || !n)
        return;
    max = max < 23u ? 20u : max > 247u ? 244u : max - 3u;
    bgc.part = (uint16_t)(n - bgc.sent < max ? n - bgc.sent : max);
    bgc.req[0] = 0x12;
    ble_wr16(bgc.req + 1, bgc.out);
    for (i = 0; i < bgc.part; i++)
        bgc.req[3u + i] = car_tx[bgc.sent + i];
    bgc.req_n = (uint16_t)(3u + bgc.part);
    gc_send();
}

static void gc_error(const uint8_t *p)
{
    uint8_t code = p[4];
    BLE_DG(ble_dgc.gc_errs++);
    BLE_DG(ble_dgc.gc_last_err_op = p[1]);
    BLE_DG(ble_dgc.gc_last_err_h = ble_rd16(p + 2));
    BLE_DG(ble_dgc.gc_last_err = code);
    if (code == GE_AUTHEN || code == GE_ENC || code == GE_KEY_SIZE) {
        if (ble_central_gattc_auth(code))
            bgc.wait_sec = 1;                  /* sent again once encrypted (ble_gattc_retry) */
#if BLE_CEN_PAIR
        else if (code == GE_ENC && ble_ll_encrypted() && bgc.late_n < BLE_GATTC_LATE_TRIES) {
            bgc.late_n++;                      /* encrypted already: its side not yet, asked again a moment later */
            bgc.late_at = ble_hw_time_us() + BLE_GATTC_LATE_US;
            if (!bgc.late_at)
                bgc.late_at = 1;
        }
#endif
        else
            gc_fail(BLE_CF_AUTH, code);
        return;
    }
    switch (bgc.st) {
    case G_MTU:                                /* (no MTU exchange: 23 octets) */
        gc_req_range(G_SVC, 0x10, 1, 0xFFFF, 0x2800);
        return;
    case G_SVC:                                /* (Attribute Not Found: the last service was the one before) */
        gc_services_done();
        return;
    case G_CHR:                                /* (no declaration after the last one) */
        gc_chars_done();
        return;
    case G_READY:                              /* a write refused: the message is given up */
        bgc.sent = 0;
        car_tx_n = 0;
        return;
    default:
        gc_fail(BLE_CF_NO_MIDI, 3);
        return;
    }
}

BLE_API void ble_gattc_reset(void)
{
    ble_zero((uint8_t *)&bgc, sizeof bgc);
    car_tx_n = 0;
}

/* a link as central is up: MTU first */
BLE_API void ble_gattc_start(void)
{
    ble_gattc_reset();
    BLE_DG(ble_dgc.gc_starts++);
    bgc.st = G_MTU;
    BLE_DG(ble_dgc.gc_state = G_MTU);
    bgc.req[0] = 0x02;
    ble_wr16(bgc.req + 1, BLE_ATT_MTU_MAX);
    bgc.req_n = 3;
    gc_send();
}

/* the link is encrypted now: the request that asked for it again */
BLE_API void ble_gattc_retry(void)
{
    if (!bgc.wait_sec)
        return;
    bgc.wait_sec = 0;
    BLE_DG(ble_dgc.gc_retries++);
    gc_send();
}

BLE_API uint16_t ble_gattc_midi(void) { return 0; }   /* (never a MIDI link: no MIDI is written to the car) */

/* an ATT PDU from the car's server: 1 taken (a response to us, a notification or an indication), 0 not ours
 * (a request from its client to our server: ble_att.c) */
BLE_API int ble_gattc_rx(const uint8_t *p, uint16_t n)
{
    uint8_t op = p[0];
    if (op == 0x1Bu || op == 0x1Du) {          /* Handle Value Notification / Indication */
        uint16_t h = n >= 3u ? ble_rd16(p + 1) : 0u;
        if (op == 0x1Du) {
            static const uint8_t conf = 0x1E;
            ble_ll_send(L2CAP_CID_ATT, &conf, 1);
            BLE_DG(ble_dgc.gc_ind_rx++);
        } else
            BLE_DG(ble_dgc.gc_ntf_rx++);
        if (h && h == bgc.in && bgc.st == G_READY)
            car_rx_put(p + 3, (uint32_t)n - 3u);
        return 1;
    }
    if (op != 0x01u && (!(op & 1u) || op > 0x19u))
        return 0;                              /* requests and commands: the server's */
    if (bgc.st == G_IDLE || bgc.st == G_FAIL || bgc.wait_sec || bgc.late_at || !bgc.t_req)
        return 1;                              /* (nothing of ours outstanding) */
    if (op == 0x01u) {
        if (n == 5u && p[1] == bgc.req[0]) {
            bgc.t_req = 0;
            gc_error(p);
        }
        return 1;
    }
    if (op != (uint8_t)(bgc.req[0] + 1u) || (bgc.st != G_CCCD && bgc.st != G_READY && n < 2u))
        return 1;                              /* (not the answer to ours) */
    bgc.t_req = 0;
    switch (bgc.st) {
    case G_MTU:
        if (n == 3u)
            ble_att_set_mtu(ble_rd16(p + 1));
        BLE_DG(ble_dgc.gc_mtu = ble_att_mtu());
        gc_req_range(G_SVC, 0x10, 1, 0xFFFF, 0x2800);
        return 1;
    case G_SVC:
        gc_groups_rsp(p, n);
        return 1;
    case G_CHR:
        gc_chars_rsp(p, n);
        return 1;
    case G_DSC:
        gc_descs_rsp(p, n);
        return 1;
    case G_READY:                              /* Write Response: the car has the piece */
        bgc.sent = (uint16_t)(bgc.sent + bgc.part);
        if (bgc.sent >= car_tx_n) {
            bgc.sent = 0;
            car_tx_n = 0;
        }
        gc_write();
        return 1;
    default:                                   /* G_CCCD, Write Response: subscribed */
        BLE_DG(ble_dgc.gc_subscribed++);
        bgc.st = G_READY;
        BLE_DG(ble_dgc.gc_state = G_READY);
        ble_central_gattc_ready();
        return 1;
    }
}

/* each connection event: a request waiting for room, or to be asked again; the 30 s timeout */
BLE_API void ble_gattc_event(uint32_t now)
{
    if (bgc.st == G_IDLE || bgc.st == G_FAIL || bgc.wait_sec)
        return;
    if (bgc.late_at) {
        if ((int32_t)(now - bgc.late_at) >= 0) {
            bgc.late_at = 0;
            BLE_DG(ble_dgc.gc_retries++);
            gc_send();
        }
        return;
    }
    if (bgc.due) {
        gc_send();
        return;
    }
    if (bgc.t_req && (int32_t)(now - bgc.t_req) > (int32_t)BLE_GATTC_TIMEOUT_US) {
        BLE_DG(ble_dgc.gc_timeouts++);
        gc_fail(BLE_CF_GATT, 0xFF);
        return;
    }
    gc_write();
}
