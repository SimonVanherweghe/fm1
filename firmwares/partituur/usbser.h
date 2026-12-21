/* SPDX-License-Identifier: MPL-2.0 */
/* PARTITUUR: a USB-to-serial adapter on the FM-1's USB port (the port as a host), 9600 baud 8N1. On the device only.
 * felucca-bsp's USB host (chip/usb_host.c) enumerates MIDI devices and drives; an adapter is neither, so it is left
 * addressed and not configured. us_poll finds it there, sets it up and starts a bulk session on felucca-bsp's
 * mass-storage transport (usb_msc_out, usb_msc_rx_*: two bulk endpoints, nothing of SCSI). app.c is compiled in one unit with
 * the platform, after it, so usb_host.c's functions are in scope; app.h turns FELUCCA_USB_HOST_MSC on.
 * The chips: FTDI, Prolific PL2303 (old and new), WCH CH340, Silicon Labs CP210x, and CDC-ACM. Their set-up requests as in
 * Linux's drivers (facts about the chips; no code taken). Main loop only. */
enum { US_NONE, US_FTDI, US_PL2303, US_CH340, US_CP210X, US_CDC };
static struct {
    uint8_t kind, asked, foreign;            /* foreign: something on the port, no adapter known here */
    uint8_t mps;                             /* the bulk OUT packet */
    uint32_t session, t_scan;
    uint8_t rx[64];
    uint8_t rx_n, rx_i;
} us;

/* a control transfer with up to 8 bytes out (uh_ctl has none) */
static int us_out(uint8_t addr, uint8_t rt, uint8_t rq, uint16_t val, uint16_t idx, const uint8_t *d, uint8_t len)
{
    uint32_t i;
    int r;
    sie_wr(S_FADDR, addr);
    sie_wr(S_INDEX, 0);
    ep0buf[0] = rt, ep0buf[1] = rq;
    ep0buf[2] = (uint8_t)val, ep0buf[3] = (uint8_t)(val >> 8);
    ep0buf[4] = (uint8_t)idx, ep0buf[5] = (uint8_t)(idx >> 8);
    ep0buf[6] = len, ep0buf[7] = 0;
    fm1_usb_ep0_send(ep0buf, 8);
    sie_wr(S_CSR0, 0x0Au);                   /* SetupPkt | TxPktRdy */
    if ((r = uh_csr0(0, 0x02u)) < 0)
        return r;
    for (i = 0; i < len; i++)
        ep0buf[i] = d[i];
    fm1_usb_ep0_send(ep0buf, len);
    sie_wr(S_CSR0, 0x02u);                   /* TxPktRdy: the data */
    if ((r = uh_csr0(0, 0x02u)) < 0)
        return r;
    sie_wr(S_CSR0, 0x60u);                   /* status: StatusPkt | ReqPkt */
    if ((r = uh_csr0(0x01u, 0)) < 0)
        return r;
    sie_wr(S_CSR0, 0);
    return 0;
}

static int us_setup(uint8_t a, uint8_t kind, uint8_t mps, uint8_t iface, uint8_t nif, uint8_t comm, uint16_t bcd_usb,
                    uint16_t bcd_dev)
{
    static const uint8_t LINE[7] = {0x80, 0x25, 0, 0, 0, 0, 8};   /* 9600, one stop bit, no parity, 8 bits */
    uint8_t b[2];
    uint16_t p;
    int r = 0;
    switch (kind) {
    case US_FTDI:
        p = nif > 1u ? (uint16_t)(iface + 1u) : 0u;
        r = uh_ctl(a, 0x40, 0, 0, p, 0, 0, mps);                    /* reset */
        r |= uh_ctl(a, 0x40, 3, 0x4138, p, 0, 0, mps);             /* 3 MHz / 312.5 */
        r |= uh_ctl(a, 0x40, 4, 0x0008, p, 0, 0, mps);              /* 8N1 */
        r |= uh_ctl(a, 0x40, 2, 0, p, 0, 0, mps);                   /* no flow control */
        r |= uh_ctl(a, 0x40, 1, 0x0303, p, 0, 0, mps);              /* DTR, RTS on */
        break;
    case US_PL2303: {
        int hxn = 0;                         /* the newer ones (GC, GS, GT ...): other requests, no start sequence */
        if (mps == 64u && bcd_usb == 0x0200u) {
            hxn = 1;
            if ((bcd_dev == 0x0300u || bcd_dev == 0x0500u) && uh_ctl(a, 0xC0, 1, 0x8080, 0, 1, b, mps) == 1)
                hxn = 0;                     /* (TA, TB: as the older) */
        }
        if (hxn) {
            r |= uh_ctl(a, 0x40, 0x80, 0x07, 0x03, 0, 0, mps);
            r |= us_out(a, 0x21, 0x20, 0, iface, LINE, 7);
            r |= uh_ctl(a, 0x40, 0x80, 0x0A, 0xFF, 0, 0, mps);
        } else {
            static const uint16_t SEQ[][2] = {{0x8484, 0xFFFF}, {0x0404, 0}, {0x8484, 0xFFFF}, {0x8383, 0xFFFF},
                                              {0x8484, 0xFFFF}, {0x0404, 1}, {0x8484, 0xFFFF}, {0x8383, 0xFFFF},
                                              {0, 1}, {1, 0}, {2, 0x44}, {8, 0}, {9, 0}};
            uint32_t i;
            for (i = 0; i < sizeof SEQ / sizeof SEQ[0]; i++)
                if (SEQ[i][1] == 0xFFFFu)
                    (void)uh_ctl(a, 0xC0, 1, SEQ[i][0], 0, 1, b, mps);
                else
                    (void)uh_ctl(a, 0x40, 1, SEQ[i][0], i == 10u && mps != 64u ? 0x24 : SEQ[i][1], 0, 0, mps);
            r |= us_out(a, 0x21, 0x20, 0, iface, LINE, 7);
            (void)uh_ctl(a, 0x40, 1, 0, 0, 0, 0, mps);
        }
        r |= uh_ctl(a, 0x21, 0x22, 3, iface, 0, 0, mps);
        break;
    }
    case US_CH340:
        b[0] = 0x31;
        (void)uh_ctl(a, 0xC0, 0x5F, 0, 0, 2, b, mps);              /* the version */
        r |= uh_ctl(a, 0x40, 0xA1, 0, 0, 0, 0, mps);
        r |= uh_ctl(a, 0x40, 0x9A, 0x1312, b[0] > 0x27u ? 0xB282 : 0xB202, 0, 0, mps);   /* 9600 */
        if (b[0] >= 0x30u)
            r |= uh_ctl(a, 0x40, 0x9A, 0x2518, 0x00C3, 0, 0, mps);  /* RX, TX, 8N1 */
        r |= uh_ctl(a, 0x40, 0xA4, 0xFF9F, 0, 0, 0, mps);          /* DTR, RTS on (active low) */
        break;
    case US_CP210X:
        r |= uh_ctl(a, 0x41, 0x00, 1, iface, 0, 0, mps);           /* the UART on */
        r |= us_out(a, 0x41, 0x1E, 0, iface, LINE, 4);
        r |= uh_ctl(a, 0x41, 0x03, 0x0800, iface, 0, 0, mps);      /* 8N1 */
        r |= uh_ctl(a, 0x41, 0x07, 0x0303, iface, 0, 0, mps);      /* DTR, RTS on */
        break;
    case US_CDC:
        r |= us_out(a, 0x21, 0x20, 0, comm, LINE, 7);
        r |= uh_ctl(a, 0x21, 0x22, 3, comm, 0, 0, mps);
        break;
    }
    return r < 0 ? -1 : 0;
}

static uint8_t us_kind(uint16_t vid, uint16_t pid)
{
    if (vid == 0x0403u)
        return US_FTDI;
    if (vid == 0x067Bu || (vid == 0x0557u && pid == 0x2008u))
        return US_PL2303;
    if ((vid == 0x1A86u && (pid == 0x5523u || pid == 0x7522u || pid == 0x7523u)) || (vid == 0x4348u && pid == 0x5523u))
        return US_CH340;
    if (vid == 0x10C4u)
        return US_CP210X;
    return US_NONE;
}

/* the device at address a: an adapter -> set up, its session started: 1; 0 something else, -1 nobody there */
static int us_probe(uint8_t a)
{
    uint8_t d[18], mps, cls = 0xFF, iface = 0, comm = 0, in = 0, out = 0, omps = 0, kind, cdc = 0;
    uint32_t total, i;
    if (uh_ctl(a, 0x80, 6, 0x0100, 0, 8, d, 8) < 8)
        return -1;
    mps = d[7] == 16u || d[7] == 32u || d[7] == 64u ? d[7] : 8u;
    if (d[4] == 9u || uh_ctl(a, 0x80, 6, 0x0100, 0, 18, d, mps) < 18)
        return 0;
    if (uh_ctl(a, 0x80, 6, 0x0200, 0, 9, uh_cfg, mps) < 9)
        return 0;
    total = (uint32_t)(uh_cfg[2] | uh_cfg[3] << 8);
    if (total > sizeof uh_cfg)
        total = sizeof uh_cfg;
    i = (uint32_t)uh_ctl(a, 0x80, 6, 0x0200, 0, (uint16_t)total, uh_cfg, mps);
    if ((int32_t)i < 9)
        return 0;
    total = i;
    for (i = 0; i + 2u <= total && uh_cfg[i] >= 2u && i + uh_cfg[i] <= total; i += uh_cfg[i]) {
        const uint8_t *p = &uh_cfg[i];
        if (p[1] == 4u && p[0] >= 9u) {      /* an interface: the first with both bulk endpoints */
            if (in && out)
                break;
            in = out = 0;
            cls = p[5];
            iface = p[2];
            if (cls == 2u) {
                comm = p[2];
                cdc = 1;
            }
        } else if (p[1] == 5u && p[0] >= 7u && (p[3] & 3u) == 2u && !(in && out)) {
            if (p[2] & 0x80u) {
                in = in ? in : p[2] & 15u;
            } else if (!out) {
                out = p[2] & 15u;
                omps = p[4] & 0xFFu;
            }
        }
    }
    if (!in || !out)
        return 0;
    kind = us_kind((uint16_t)(d[8] | d[9] << 8), (uint16_t)(d[10] | d[11] << 8));
    if (!kind && cdc && cls == 10u)
        kind = US_CDC;
    if (!kind || uh_ctl(a, 0x00, 9, uh_cfg[5], 0, 0, 0, mps) < 0)
        return 0;
    if (us_setup(a, kind, mps, iface, uh_cfg[4], comm, (uint16_t)(d[2] | d[3] << 8), (uint16_t)(d[12] | d[13] << 8)) < 0)
        return 0;
    uh.slot = 0;
    uh.found = a;
    uh.mps0 = mps;
    uh.msc_in = in;
    uh.msc_out = out;
    uh.msc_if = iface;
    uh_msc_start();
    uh.tried = 0;
    us.kind = kind;
    us.mps = omps && omps < 64u ? omps : 64u;
    us.session = usb_msc_session();
    us.asked = us.rx_n = us.rx_i = 0;
    return 1;
}

static int us_up(void) { return us.kind && usb_msc_ready() && usb_msc_session() == us.session; }

/* every frame, the port a host: look for an adapter (once a second), take what it sent */
static void us_poll(uint32_t now)
{
    uint32_t p, done;
    int r;
    if (us_up()) {
        if (us.rx_i < us.rx_n)
            return;
        if (!us.asked) {
            usb_msc_rx_req(0, 0);
            us.asked = 1;
        }
        r = usb_msc_rx_poll(64u, &done);
        if (r == USB_MSC_STALL) {
            (void)usb_msc_clear(1);
            us.asked = 0;
        }
        if (!done)
            return;
        us.asked = 0;
        for (p = 0; p < (uint32_t)r && p < 64u; p++)
            us.rx[p] = usb_msc_rx_buf()[p];
        us.rx_n = (uint8_t)p;
        us.rx_i = us.kind == US_FTDI ? 2u : 0u;   /* (FTDI: two status bytes before the data) */
        return;
    }
    us.kind = US_NONE;
    if (!uh.on || !uh.want || uh.fault || uh.run || !fm1_usb_line())
        us.foreign = 0;
    if (!uh.on || !uh.want || uh.fault || uh.run || !uh.tried || !fm1_usb_line() || now - us.t_scan < 1000u)
        return;
    us.t_scan = now;
    if (uh.hub_addr) {                       /* (behind a hub: port p's device has address p + 1, uh_hub_port_probe) */
        for (p = 1; p <= uh.hub_ports; p++) {
            uint8_t b[4];
            if (uh_ctl(uh.hub_addr, 0xA3, 0, 0, (uint16_t)p, 4, b, uh.hub_mps) < 4)
                return;
            if (!(b[0] & 1u) || !(b[0] & 2u) || (b[2] & 1u))   /* empty, not enabled, or just plugged (the platform's) */
                continue;
            r = us_probe((uint8_t)(UH_FIRST_ADDR + p));
            if (r > 0)
                return;
            us.foreign |= r == 0;
        }
    } else
        us.foreign = us_probe(UH_FIRST_ADDR) == 0;
}
static int us_read(void) { return us_up() && us.rx_i < us.rx_n ? us.rx[us.rx_i++] : -1; }
static int us_write(const uint8_t *p, uint32_t n)
{
    while (n) {
        uint32_t k = n < us.mps ? n : us.mps;
        if (!us_up() || usb_msc_out(p, k) < 0)
            return -1;
        p += k;
        n -= k;
    }
    return 0;
}
