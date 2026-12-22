/* SPDX-License-Identifier: MPL-2.0 */
/* The ATT client of the central role for heart rate sensors and foot pods, in the place of fm1-base's
 * bt/ble/ble_gattc.c (the same calls, ble_host.h; Henri David's, whose handling of security this keeps):
 *   1. Exchange MTU;
 *   2. Read By Group Type over the primary services -> the ranges of Heart Rate and Running Speed and Cadence;
 *   3. for each of the two: Read By Type 0x2803 -> its measurement characteristic, Find Information -> its CCCD,
 *      Write Request CCCD = notifications;
 *   4. ready once one of them at least is subscribed: the notifications go to sensor_rx.h.
 * A watch in Virtual Run has both, a strap the heart rate alone. A service that is there but does not work out (no
 * characteristic, no CCCD) is passed over. One request outstanding, 30 s at most. Runs in the BLE interrupts. */
#include "ble.h"
#include "ble_host.h"
#include "ble_hw.h"
#include "ble_ll.h"
#include "ble_util.h"
#include "ble_diag.h"
#include "sensor_rx.h"

enum { G_IDLE, G_MTU, G_SVC, G_CHR, G_DSC, G_CCCD, G_READY, G_FAIL };
enum { GE_AUTHEN = 0x05, GE_KEY_SIZE = 0x0C, GE_ENC = 0x0F };
#define GS_N 2u
static const uint16_t GS_SVC[GS_N] = {SN_UUID_HR_SVC, SN_UUID_RSC_SVC};
static const uint16_t GS_CHR[GS_N] = {SN_UUID_HR, SN_UUID_RSC};

/* (ble_central.c) */
static void ble_central_gattc_ready(void);
static void ble_central_gattc_fail(uint8_t why, uint8_t code);
static int ble_central_gattc_auth(uint8_t code);

static struct {
    uint8_t st, wait_sec, due;                 /* G_*; a request waits for the link's security; one waits for room */
    uint8_t late_n;                            /* asked again after Insufficient Encryption on the encrypted link */
    uint8_t k, have;                           /* the service under way (GS_*); SN_* subscribed */
    uint32_t late_at;                          /* when to ask again (0: not waiting) */
    uint8_t req[7], req_n;                     /* the request outstanding (sent again after security) */
    uint32_t t_req;                            /* when it went */
    uint16_t s[GS_N], e[GS_N], val[GS_N];      /* each service's range (0: none), its value's handle */
    uint16_t end;                              /* the characteristic's last handle */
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

/* the service after this one, or the end: ready with what there is */
static void gc_next(void)
{
    while (++bgc.k < GS_N)
        if (bgc.s[bgc.k]) {
            gc_req_range(G_CHR, 0x08, bgc.s[bgc.k], bgc.e[bgc.k], 0x2803);
            return;
        }
    if (!bgc.have) {
        gc_fail(BLE_CF_NO_MIDI, 0);            /* (sensors.h: "no heart rate found") */
        return;
    }
    bgc.st = G_READY;
    BLE_DG(ble_dgc.gc_state = G_READY);
    ble_central_gattc_ready();
}

static void gc_services_done(void)
{
    bgc.k = 0xFFu;                             /* (gc_next: from the first) */
    gc_next();
}

/* Read By Group Type Response: handle, end, UUID */
static void gc_groups_rsp(const uint8_t *p, uint16_t n)
{
    uint16_t i, k, el = p[1], last = 0;
    if (el < 6u) {
        gc_fail(BLE_CF_GATT, 0);
        return;
    }
    for (i = 2; i + el <= n; i = (uint16_t)(i + el)) {
        last = ble_rd16(p + i + 2);
        for (k = 0; k < GS_N; k++)
            if (el == 6u && ble_rd16(p + i + 4) == GS_SVC[k] && !bgc.s[k]) {
                bgc.s[k] = ble_rd16(p + i);
                bgc.e[k] = last;
            }
    }
    if (last < ble_rd16(bgc.req + 1) || last == 0xFFFFu)   /* (the last one, or a server that does not move on) */
        gc_services_done();
    else
        gc_req_range(G_SVC, 0x10, (uint16_t)(last + 1u), 0xFFFF, 0x2800);
}

static void gc_descs(uint16_t from)
{
    if (from > bgc.end || !from)
        gc_next();                             /* no CCCD */
    else
        gc_req_range(G_DSC, 0x04, from, bgc.end, 0);
}

/* Read By Type Response (0x2803 declarations): handle, properties, value handle, UUID */
static void gc_chars_rsp(const uint8_t *p, uint16_t n)
{
    const uint8_t k = bgc.k;
    uint16_t i, el = p[1], last = 0;
    if (el < 7u) {
        gc_next();
        return;
    }
    for (i = 2; i + el <= n; i = (uint16_t)(i + el)) {
        last = ble_rd16(p + i);
        if (bgc.val[k] && last > bgc.val[k]) {  /* the declaration after ours: our characteristic ends before it */
            bgc.end = (uint16_t)(last - 1u);
            gc_descs((uint16_t)(bgc.val[k] + 1u));
            return;
        }
        if (!bgc.val[k] && el == 7u && ble_rd16(p + i + 5) == GS_CHR[k] && (p[i + 2] & 0x10u))
            bgc.val[k] = ble_rd16(p + i + 3);   /* (notify among its properties) */
    }
    if (last >= bgc.e[k] || last < ble_rd16(bgc.req + 1)) {   /* the service's end */
        bgc.end = bgc.e[k];
        if (bgc.val[k])
            gc_descs((uint16_t)(bgc.val[k] + 1u));
        else
            gc_next();
        return;
    }
    gc_req_range(G_CHR, 0x08, (uint16_t)(last + 1u), bgc.e[k], 0x2803);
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
            bgc.req[0] = 0x12;                 /* Write Request: notifications */
            ble_wr16(bgc.req + 1, last);
            ble_wr16(bgc.req + 3, 1);
            bgc.req_n = 5;
            gc_send();
            return;
        }
    }
    if (last < ble_rd16(bgc.req + 1))
        gc_next();
    else
        gc_descs((uint16_t)(last + 1u));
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
    case G_CHR:
        if (bgc.val[bgc.k]) {                  /* no declaration after ours: it runs to the service's end */
            bgc.end = bgc.e[bgc.k];
            gc_descs((uint16_t)(bgc.val[bgc.k] + 1u));
            return;
        }
        gc_next();
        return;
    default:
        gc_next();
        return;
    }
}

BLE_API void ble_gattc_reset(void)
{
    ble_zero((uint8_t *)&bgc, sizeof bgc);
    sn_have = 0;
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

BLE_API uint16_t ble_gattc_midi(void) { return 0; }   /* (never a MIDI link: nothing is written to the sensor) */

/* an ATT PDU from the sensor's server: 1 taken (a response to us, a notification or an indication), 0 not ours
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
        if (h && h == bgc.val[0])
            sn_rx_hr(p + 3, (uint32_t)n - 3u);
        else if (h && h == bgc.val[1])
            sn_rx_rsc(p + 3, (uint32_t)n - 3u);
        return 1;
    }
    if (op != 0x01u && (!(op & 1u) || op > 0x19u))
        return 0;                              /* requests and commands: the server's */
    if (bgc.st == G_IDLE || bgc.st == G_READY || bgc.st == G_FAIL || bgc.wait_sec || bgc.late_at || !bgc.t_req)
        return 1;                              /* (nothing of ours outstanding) */
    if (op == 0x01u) {
        if (n == 5u && p[1] == bgc.req[0]) {
            bgc.t_req = 0;
            gc_error(p);
        }
        return 1;
    }
    if (op != (uint8_t)(bgc.req[0] + 1u) || (bgc.st != G_CCCD && n < 2u))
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
    default:                                   /* G_CCCD, Write Response: subscribed */
        bgc.have |= (uint8_t)(1u << bgc.k);
        sn_have = bgc.have;
        BLE_DG(ble_dgc.gc_subscribed++);
        gc_next();
        return 1;
    }
}

/* each connection event: a request waiting for room, or to be asked again; the 30 s timeout */
BLE_API void ble_gattc_event(uint32_t now)
{
    if (bgc.st == G_IDLE || bgc.st == G_READY || bgc.st == G_FAIL || bgc.wait_sec)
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
    }
}
