#!/usr/bin/env python3
"""usbser.h against felucca-bsp's model of the USB controller (base/bsp/tests/usb_host_test.c): each kind of adapter, on the
port and behind a hub, is found, set up for 9600 8N1 and moves bytes both ways; the cable pulled ends it. The adapter's
answers are the model's, not a real chip's.  python3 firmwares/partituur/tests/usbser_test.py"""
import pathlib
import subprocess
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
BSP = HERE.parents[2] / "base" / "bsp"
src = (BSP / "tests" / "usb_host_test.c").read_text()


def patch(old, new):
    global src
    assert src.count(old) == 1, (src.count(old), old)
    src = src.replace(old, new)


MODEL = r'''
/* ---- the serial adapter: takes the stick's place (dev[STICK]) */
static struct { uint16_t vid, pid, usb, rel; uint8_t mps0; const uint8_t *cfg; uint16_t cfglen; uint8_t probe_ok; } ad;
static char ad_log[4096];
static uint8_t ad_out[256], ad_in[8][64], ad_in_n[8], ad_setup[8];
static uint32_t ad_out_n, ad_ih, ad_it;
static int ad_answer(dev_t_ *d, const uint8_t *s, uint32_t *n)
{
    uint16_t val = (uint16_t)(s[2] | s[3] << 8), idx = (uint16_t)(s[4] | s[5] << 8);
    (void)d;
    if (s[0] == 0x80 && s[1] == 6 && (val >> 8) == 1) {
        uint8_t dd[18] = {18, 1, (uint8_t)ad.usb, (uint8_t)(ad.usb >> 8), 0, 0, 0, ad.mps0, (uint8_t)ad.vid,
                          (uint8_t)(ad.vid >> 8), (uint8_t)ad.pid, (uint8_t)(ad.pid >> 8), (uint8_t)ad.rel,
                          (uint8_t)(ad.rel >> 8), 1, 2, 0, 1};
        memcpy(rsp, dd, 18);
        *n = 18;
        return 1;
    }
    if (s[0] == 0x80 && s[1] == 6 && (val >> 8) == 2) {
        memcpy(rsp, ad.cfg, ad.cfglen);
        *n = ad.cfglen;
        return 1;
    }
    if (s[0] < 0x20u || (s[0] == 0x80u))
        return -1;
    sprintf(ad_log + strlen(ad_log), "%02X.%02X.%04X.%04X ", s[0], s[1], val, idx);
    memcpy(ad_setup, s, 8);
    if (s[0] & 0x80u) {
        rsp[0] = 0x31, rsp[1] = 0;
        *n = s[6];
        return s[0] == 0xC0 && s[1] == 1 && val == 0x8080 && !ad.probe_ok ? 0 : 1;
    }
    return 1;
}
static void ad_in_pkt(void)
{
    if (regs[1][20] & 1u || !(regs[1][20] & 0x20u) || ad_ih == ad_it)
        return;
    memcpy(ep_radr[1], ad_in[ad_it % 8], ad_in_n[ad_it % 8]);
    regs[1][22] = ad_in_n[ad_it++ % 8];
    regs[1][23] = 0;
    regs[1][20] = 1;
}
'''
patch("/* a SETUP packet to `d`: fill rsp", MODEL + "\n/* a SETUP packet to `d`: fill rsp")
patch("    ctl_requests++;\n", """    ctl_requests++;
    if (d == &dev[STICK]) {
        int a = ad_answer(d, s, &n);
        if (a >= 0) {
            rsp_len = n < len ? n : len;
            return a;
        }
    }
""")
patch("        } else if (v == 0x42) {\n", """        } else if (v == 0x02) {                       /* the data stage of a request out */
            uint32_t k;
            for (k = 0; k < ep_cnt[0]; k++)
                sprintf(ad_log + strlen(ad_log), "%02X", ((uint8_t *)ep_tadr[0])[k]);
            strcat(ad_log, " ");
            assert(ep_cnt[0] == ad_setup[6]);
            regs[0][17] = 0;
        } else if (v == 0x42) {
""")
patch("            bot_out(ep_tadr[1], ep_cnt[1]);\n",
      "            assert(ad_out_n + ep_cnt[1] <= sizeof ad_out);\n"
      "            memcpy(ad_out + ad_out_n, ep_tadr[1], ep_cnt[1]), ad_out_n += ep_cnt[1];\n")
patch("    if (ep == 1 && bot_live()) {\n        bot_in();", "    if (ep == 1 && bot_live()) {\n        ad_in_pkt();")

cut = src.index("static void stick_up(int via_hub)")
src = src[:cut]
src += r'''
#endif   /* (the bulk transport's helpers) */
#include "USBSER"

static const uint8_t VENDOR[] = {9, 2, 39, 0, 1, 1, 0, 0x80, 50, 9, 4, 0, 0, 3, 0xFF, 0, 0, 0, 7, 5, 0x81, 3, 10, 0, 1,
                                 7, 5, 0x02, 2, 64, 0, 0, 7, 5, 0x83, 2, 64, 0, 0};
static const uint8_t CDC[] = {9, 2, 67, 0, 2, 1, 0, 0x80, 50, 9, 4, 0, 0, 1, 2, 2, 1, 0, 5, 0x24, 0, 0x10, 1,
                              5, 0x24, 1, 0, 1, 4, 0x24, 2, 2, 5, 0x24, 6, 0, 1, 7, 5, 0x82, 3, 8, 0, 16,
                              9, 4, 1, 0, 2, 10, 0, 0, 0, 7, 5, 0x01, 2, 64, 0, 0, 7, 5, 0x81, 2, 64, 0, 0};
typedef struct { const char *name; uint16_t vid, pid, usb, rel; uint8_t mps0, probe_ok, cdc, kind; const char *log; } case_t;
static const case_t CASES[] = {
    {"FTDI FT232R", 0x0403, 0x6001, 0x0200, 0x0600, 8, 0, 0, US_FTDI,
     "40.00.0000.0000 40.03.4138.0000 40.04.0008.0000 40.02.0000.0000 40.01.0303.0000 "},
    {"PL2303 HX", 0x067B, 0x2303, 0x0110, 0x0300, 64, 1, 0, US_PL2303,
     "C0.01.8484.0000 40.01.0404.0000 C0.01.8484.0000 C0.01.8383.0000 C0.01.8484.0000 40.01.0404.0001 C0.01.8484.0000 "
     "C0.01.8383.0000 40.01.0000.0001 40.01.0001.0000 40.01.0002.0044 40.01.0008.0000 40.01.0009.0000 "
     "21.20.0000.0000 80250000000008 40.01.0000.0000 21.22.0003.0000 "},
    {"PL2303 GC", 0x067B, 0x23A3, 0x0200, 0x0105, 64, 0, 0, US_PL2303,
     "40.80.0007.0003 21.20.0000.0000 80250000000008 40.80.000A.00FF 21.22.0003.0000 "},
    {"CH340", 0x1A86, 0x7523, 0x0110, 0x0264, 8, 0, 0, US_CH340,
     "C0.5F.0000.0000 40.A1.0000.0000 40.9A.1312.B282 40.9A.2518.00C3 40.A4.FF9F.0000 "},
    {"CP2102", 0x10C4, 0xEA60, 0x0110, 0x0100, 64, 0, 0, US_CP210X,
     "41.00.0001.0000 41.1E.0000.0000 80250000 41.03.0800.0000 41.07.0303.0000 "},
    {"CDC-ACM", 0x2341, 0x0043, 0x0110, 0x0001, 8, 0, 1, US_CDC, "21.20.0000.0000 80250000000008 21.22.0003.0000 "},
};

static void loop(uint32_t ms)
{
    uint32_t t = fm1_ms;
    while (fm1_ms - t < ms) {
        uint32_t f = fm1_ms;
        usb_host_task(fm1_ms);
        us_poll(fm1_ms);
        if (fm1_ms == f)
            fm1_ms++;
    }
}

static void adapter(const case_t *c, int hub)
{
    static uint8_t w[100];
    uint32_t i;
    int st = c->kind == US_FTDI ? 2 : 0;
    ad = (__typeof__(ad)){c->vid, c->pid, c->usb, c->rel, c->mps0, c->cdc ? CDC : VENDOR,
                          c->cdc ? sizeof CDC : sizeof VENDOR, c->probe_ok};
    assert(ad.cfg[2] == ad.cfglen);
    ad_log[0] = 0;
    ad_out_n = ad_ih = ad_it = 0;
    connect(hub ? HUB : STICK);              /* (makes the devices anew) */
    dev[STICK].mps0 = c->mps0;
    if (hub)
        dev[HUB].port_dev[1] = 0, dev[HUB].port_dev[2] = STICK + 1, dev[HUB].port_dev[3] = 0;
    host_on();
    loop(6000);
    if (!us_up() || strcmp(ad_log, c->log)) {
        printf("%s%s: up %d\n  %s\n  %s\n", c->name, hub ? " (hub)" : "", us_up(), ad_log, c->log);
        exit(1);
    }
    assert(us.kind == c->kind && dev[STICK].cfg == 1 && !us.foreign);
    for (i = 0; i < sizeof w; i++)
        w[i] = (uint8_t)(i * 7u);
    assert(us_write(w, sizeof w) == 0 && ad_out_n == sizeof w && !memcmp(ad_out, w, sizeof w));
    assert(us_read() < 0);
    if (st)
        ad_in[ad_ih % 8][0] = 1, ad_in[ad_ih % 8][1] = 0x60, ad_in_n[ad_ih % 8] = 2, ad_ih++;   /* only the status */
    memcpy(ad_in[ad_ih % 8] + st, "1024\r", 5), ad_in_n[ad_ih % 8] = (uint8_t)(5 + st), ad_ih++;
    for (i = 0; i < 5; i++) {
        int b;
        for (uint32_t t = 0; (b = us_read()) < 0 && t < 20; t++)
            loop(1);
        assert(b == "1024\r"[i]);
    }
    assert(us_read() < 0);
    if (!hub) {                              /* the cable out, and in again */
        line_state = 0;
        for (i = 0; i < 16; i++)
            uh_poll();
        assert(!us_up() && us_write(w, 1) < 0);
        loop(100);
        line_state = 2;
        loop(8000);
        assert(us_up());
    }
    usb_host_switch(0);
    loop(10);
    assert(!us_up());
    uh.msg = 0;
    printf("  ok   %s%s\n", c->name, hub ? ", behind a hub" : "");
}

static void test_isr_tick(void) {}
int main(void)
{
    uint32_t i;
    for (i = 0; i < sizeof CASES / sizeof CASES[0]; i++)
        adapter(&CASES[i], 0), adapter(&CASES[i], 1);
    connect(HID);                            /* a keyboard for the computer: no adapter */
    host_on();
    loop(4000);
    assert(!us_up() && us.foreign);
    printf("  ok   something else\n");
    return 0;
}
#endif
'''.replace("USBSER", str(HERE.parent / "usbser.h"))
src = src.replace('"../chip/', f'"{BSP}/chip/')
with tempfile.TemporaryDirectory() as t:
    c = pathlib.Path(t) / "t.c"
    c.write_text(src)
    subprocess.run(["cc", "-std=gnu11", "-O1", "-g", "-w", "-fsanitize=address,undefined", "-DFELUCCA_USB_HOST_MSC=1",
                    f"-I{BSP}/chip", str(c), "-o", f"{t}/t", "-lm"], check=True)
    raise SystemExit(subprocess.run([f"{t}/t"]).returncode)
