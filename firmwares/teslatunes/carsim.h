/* SPDX-License-Identifier: MPL-2.0 */
/* The simulator's car (host only, never in the firmware): it speaks the protocol from the other end, with a key of its
 * own, VIN 5YJ30123456789ABC. tests/ move it over SysEx: F0 7D 54 <what> <octets as two nibbles each> F7
 *   1 on | card taken           it is there (1) or gone (0)
 *   2 gear km/h kW(signed)      what it does (gear: G_*)
 *   3 1/0                       the owner takes the card: the key offered is in its list; 0: out of it again
 *   4                           the link drops
 *   5 1/0                       it answers no more (1), or again
 *   6 VIN                       the app's VIN set, as if entered
 *   7                           a new epoch, as after a sleep
 * Against Tesla's own code instead: tests/proto_test.sh */
static struct {
    int dev;
    uint32_t t, there, listed, offered, role, mute, gear, kmh;
    int32_t kw;
    uint32_t flashes, horns, polls, refused, adv_t;
    uint8_t key[65], priv[32], pub[65], k[16], epoch[16];
    uint32_t have_k, counter;
    gcm_t gcm;
    uint8_t out[600];                    /* its answer, on its way */
    uint32_t out_n, out_t;
    int beat_err;                        /* the last flash: how long after a half bar began, ms */
} sim = {.dev = BLE_DEV_OFF, .gear = G_P, .beat_err = -1};
static int sim_beat(void);               /* (app.c) */
static const char SIM_VIN[] = "5YJ30123456789ABC";

static void cp_random(uint8_t *p, uint32_t n)
{
    static uint32_t x = 0x2545F491u;
    while (n--) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        *p++ = (uint8_t)(x >> 11);
    }
}
static int car_dev(void)
{
    if (sim.dev == BLE_DEV_CONNECTING && plat_ms() - sim.t > 300u)
        sim.dev = BLE_DEV_READY;
    return sim.dev;
}
static void car_scan(void) { sim.dev = plat_ble_state() == BLE_READY ? BLE_DEV_SCANNING : BLE_DEV_OFF; }
static int car_dial(void)
{
    sim.dev = BLE_DEV_CONNECTING;
    sim.t = plat_ms();
    return 0;
}
static void car_hangup(void)
{
    sim.dev = BLE_DEV_OFF;
    sim.out_n = 0;
}
static int car_fail(void) { return PLAT_BLE_CF_LOST; }

static void sim_put(const pbw_t *w)
{
    sim.out[0] = (uint8_t)(w->n >> 8);
    sim.out[1] = (uint8_t)w->n;
    sim.out_n = w->n + 2u;
    sim.out_t = plat_ms();
}
static void sim_epoch(void)
{
    cp_random(sim.epoch, 16);
    sim.counter = 0;
}

static int cp_send(const uint8_t *p, uint32_t n)         /* a message to the car: taken, and answered 150 ms later */
{
    static uint8_t b[256], c[256];
    pbr_t m = {p + 2, p + n};
    pbf_t f, g, h, from, uuid = {0, 0, {0, 0}};
    pbw_t w = {sim.out + 2, 0, sizeof sim.out - 2u}, x = {b, 0, sizeof b}, y = {c, 0, sizeof c};
    uint8_t t[32], key[32], hash[17];
    uint32_t i, now = plat_ms();
    sha_t s;
    if (sim.dev != BLE_DEV_READY || sim.mute || !sim.there)
        return 1;
    if (pr_find(m, 1, &f)) {             /* ToVCSECMessage: a key offered */
        if (!pr_find(f.sub, 2, &g) || !pr_find(g.sub, 16, &h) || !pr_find(h.sub, 5, &f) || !pr_find(f.sub, 1, &g)
            || !pr_find(g.sub, 1, &h) || pr_len(&h.sub) != 65u)
            return 1;
        cr_copy(sim.key, h.sub.p, 65);
        sim.role = pr_uint(f.sub, 4);
        sim.offered = 1;
        pw_uint(&x, 1, 1);
        pw_bytes(&w, 4, b, x.n);
        sim_put(&w);
        return 1;
    }
    if (!pr_find(m, 7, &f) || !pr_find(f.sub, 2, &from) || !pr_find(m, 51, &uuid))
        return 1;
    pw_bytes(&x, 2, from.sub.p, 16);
    pw_bytes(&w, 6, b, x.n);
    x.n = 0;
    pw_uint(&x, 1, DOM_INFO);
    pw_bytes(&w, 7, b, x.n);
    pw_bytes(&w, 50, uuid.sub.p, 16);
    if (pr_find(m, 14, &f)) {            /* a session asked */
        if (!pr_find(f.sub, 1, &g))
            return 1;
        if (!sim.listed || !cr_same(g.sub.p, sim.key, 65)) {
            x.n = 0;
            pw_uint(&x, 5, 1);
            pw_bytes(&w, 15, b, x.n);
            sim_put(&w);
            return 1;
        }
        if (!sim.have_k) {
            for (i = 0; i < 32u; i++)
                sim.priv[i] = (uint8_t)(17u + 5u * i);
            p256_public(sim.priv, sim.pub);
            p256_shared(sim.priv, sim.key, t);
            sha_init(&s, 1);
            sha_add(&s, t, 32);
            sha_end(&s, t);
            cr_copy(sim.k, t, 16);
            gcm_key(&sim.gcm, sim.k);
            sim_epoch();
            sim.have_k = 1;
        }
        x.n = 0;
        pw_uint(&x, 1, sim.counter);
        pw_bytes(&x, 2, sim.pub, 65);
        pw_bytes(&x, 3, sim.epoch, 16);
        pw_fix32(&x, 4, now / 1000u);
        pw_bytes(&w, 15, b, x.n);
        hmac_init(&s, sim.k, 16);
        sha_add(&s, "session info", 12);
        hmac_end(&s, sim.k, 16, key);
        hmac_init(&s, key, 32);
        meta8(&s, 0, 6);
        meta(&s, 2, SIM_VIN, 17);
        meta(&s, 6, uuid.sub.p, 16);
        meta_end(&s);
        sha_add(&s, b, x.n);
        hmac_end(&s, key, 32, t);
        x.n = 0;
        pw_bytes(&x, 1, t, 32);
        pw_bytes(&y, 6, b, x.n);
        pw_bytes(&w, 13, c, y.n);
        sim_put(&w);
        return 1;
    }
    if (!pr_find(m, 10, &f) || !pr_find(m, 13, &g) || !pr_find(g.sub, 5, &h) || pr_len(&f.sub) > sizeof b)
        return 1;
    {
        pbf_t ep, iv, tag;
        uint8_t plain[64], aad[32], nonce[12];
        const uint32_t len = pr_len(&f.sub), counter = pr_uint(h.sub, 3), until = pr_uint(h.sub, 4);
        uint32_t fault = 0;
        pbr_t a;
        if (!pr_find(h.sub, 1, &ep) || !pr_find(h.sub, 2, &iv) || !pr_find(h.sub, 5, &tag) || len > sizeof plain)
            return 1;
        if (!sim.have_k || !cr_same(ep.sub.p, sim.epoch, 16))
            fault = 15;
        else if (counter <= sim.counter)
            fault = 6;
        else if (until < now / 1000u)
            fault = 17;
        sha_init(&s, 0);
        meta8(&s, 0, 5);
        meta8(&s, 1, DOM_INFO);
        meta(&s, 2, SIM_VIN, 17);
        meta(&s, 3, ep.sub.p, 16);
        meta32(&s, 4, until);
        meta32(&s, 5, counter);
        meta32(&s, 7, pr_uint(m, 52));
        meta_end(&s);
        sha_end(&s, aad);
        cr_copy(plain, f.sub.p, len);
        gcm_tag(&sim.gcm, iv.sub.p, aad, 32, plain, len, t);
        if (!fault && !cr_same(t, tag.sub.p, 16))
            fault = 5;
        if (!fault) {
            gcm_ctr(&sim.gcm, iv.sub.p, plain, len);
            sim.counter = counter;
        }
        x.n = y.n = 0;
        a.p = plain;
        a.e = plain + len;
        if (!fault && (!pr_find(a, 2, &f)))
            return 1;
        if (!fault && (pr_find(f.sub, 26, &g) || pr_find(f.sub, 27, &g))) {
            if (sim.role != ROLE_PLAY) {
                fault = FAULT_PRIVILEGES;
            } else if (sim.gear != G_P) {
                pw_uint(&y, 1, 1);
                sim.refused++;
            } else if (g.f == 26u) {
                sim.flashes++;
                sim.beat_err = sim_beat();
            } else {
                sim.horns++;
            }
            pw_bytes(&x, 1, c, y.n);
        } else if (!fault) {
            static const uint8_t GEAR[5] = {1, 2, 3, 4, 5};
            uint8_t d[40], e[4];
            pbw_t z = {e, 0, sizeof e}, dr = {d, 0, sizeof d};
            union { float f; uint32_t u; } mph;
            mph.f = (float)sim.kmh / 1.609344f;
            pw_bytes(&z, GEAR[sim.gear], e, 0);
            pw_bytes(&dr, 1, e, z.n);
            pw_uint(&dr, 102, (uint32_t)mph.f);
            pw_uint(&dr, 103, (uint32_t)sim.kw);
            pw_fix32(&dr, 106, mph.u);
            pw_bytes(&y, 5, d, dr.n);
            pw_bytes(&x, 2, c, y.n);
            sim.polls++;
        }
        if (fault) {
            x.n = 0;
            pw_uint(&x, 1, 2);
            pw_uint(&x, 2, fault);
            pw_bytes(&w, 12, b, x.n);
            sim_put(&w);
            return 1;
        }
        hash[0] = 5;
        cr_copy(hash + 1, tag.sub.p, 16);
        cp_random(nonce, 12);
        sha_init(&s, 0);
        meta8(&s, 0, 9);
        meta8(&s, 1, DOM_INFO);
        meta(&s, 2, SIM_VIN, 17);
        meta32(&s, 5, counter);
        meta32(&s, 7, 2);
        meta(&s, 8, hash, 17);
        meta32(&s, 9, 0);
        meta_end(&s);
        sha_end(&s, aad);
        gcm_ctr(&sim.gcm, nonce, b, x.n);
        gcm_tag(&sim.gcm, nonce, aad, 32, b, x.n, t);
        pw_bytes(&w, 10, b, x.n);
        x.n = y.n = 0;
        pw_bytes(&x, 1, nonce, 12);
        pw_uint(&x, 2, counter);
        pw_bytes(&x, 3, t, 16);
        pw_bytes(&y, 9, b, x.n);
        pw_bytes(&w, 13, c, y.n);
        pw_uint(&w, 52, 2);
        sim_put(&w);
    }
    return 1;
}

static void sim_poll(uint32_t now)
{
    if (sim.out_n && now - sim.out_t >= 150u) {
        car_rx_put(sim.out, sim.out_n);
        sim.out_n = 0;
    }
    if (sim.there && sim.dev == BLE_DEV_SCANNING && now - sim.adv_t >= 200u) {
        uint8_t pdu[8 + 3 + 20] = {0x00, 0, 1, 2, 3, 4, 5, 6, 2, 1, 6, 19, 9}, h[32];
        static const char HEX[] = "0123456789abcdef";
        uint32_t i;
        sha_t s;
        sim.adv_t = now;
        sha_init(&s, 1);
        sha_add(&s, SIM_VIN, 17);
        sha_end(&s, h);
        pdu[13] = 'S';
        for (i = 0; i < 16u; i++)
            pdu[14u + i] = (uint8_t)HEX[i & 1u ? h[i / 2u] & 15u : h[i / 2u] >> 4];
        pdu[30] = 'C';
        app_ble_scan_report(pdu, sizeof pdu, 60u);
    }
}

static void car_vin_changed(void);
int app_sysex(const uint8_t *p, uint32_t n)
{
    uint8_t b[32] = {0};
    uint32_t i;
    if (n < 3u || p[0] != 0x7Du || p[1] != 0x54u)
        return 0;
    for (i = 0; 4u + 2u * i < n && i < sizeof b; i++)
        b[i] = (uint8_t)(p[3u + 2u * i] << 4 | p[4u + 2u * i]);
    switch (p[2]) {
    case 1:
        sim.there = b[0];
        break;
    case 2:
        sim.gear = b[0] <= G_D ? b[0] : G_P;
        sim.kmh = b[1];
        sim.kw = (int8_t)b[2];
        break;
    case 3:
        sim.listed = b[0] && sim.offered;
        break;
    case 4:
        car_hangup();
        break;
    case 5:
        sim.mute = b[0];
        break;
    case 6:
        for (i = 0; i < 17u; i++)
            car.mem->vin[i] = (char)b[i];
        car.mem->vin[17] = 0;
        car_vin_changed();
        break;
    case 7:
        sim_epoch();
        break;
    default:
        break;
    }
    return 1;
}
