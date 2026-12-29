/* SPDX-License-Identifier: MPL-2.0 */
/* car_proto.h talking to a car made of Tesla's own Go code (proto_test.go), a line of hex per message each way:
 *   > HEX a message to the car, < HEX one from it, "T ms" our clock moves on, "." nothing more now */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../car_proto.h"

static uint32_t now_ms = 1000, seed = 12345;
static uint32_t cp_ms(void) { return now_ms; }
static void cp_random(uint8_t *p, uint32_t n)
{
    while (n--) {
        seed = seed * 1664525u + 1013904223u;
        *p++ = (uint8_t)(seed >> 24);
    }
}
static int cp_send(const uint8_t *p, uint32_t n)
{
    printf("> ");
    while (n--)
        printf("%02x", *p++);
    printf("\n");
    return 1;
}
static void turn(uint32_t ms)            /* our clock moves; what we send goes; what the car answers comes, in pieces */
{
    static char line[8192];
    now_ms += ms;
    cp_poll();
    printf(".\n");
    fflush(stdout);
    while (fgets(line, sizeof line, stdin) && line[0] == '<') {
        const char *q = line + 2;
        uint8_t b[23];
        uint32_t n = 0;
        unsigned v;
        for (; sscanf(q, "%2x", &v) == 1; q += 2) {
            b[n++] = (uint8_t)v;
            if (n == sizeof b) {
                cp_bytes(b, n);
                n = 0;
            }
        }
        cp_bytes(b, n);
    }
}
static int fails;
static void ok(int c, const char *what)
{
    fprintf(stderr, "  %s %s\n", c ? "ok  " : "FAIL", what);
    fails += !c;
}
int main(void)
{
    uint32_t n, i;
    cp_random(cp.priv, 32);
    p256_public(cp.priv, cp.pub);
    strcpy(cp.vin, "5YJ30123456789ABC");
    cp.period = 200;
    cp_open();
    turn(0);
    ok(cp.key == KEY_NO && cp.st == CP_HELLO, "a car that does not know the key says so");
    cp_pair(ROLE_PLAY);
    turn(1);
    ok(cp.pair == PAIR_CARD, "the key offered; the car waits for the card");
    turn(1500);                          /* (the test car takes the card here) */
    turn(1500);
    ok(cp.st == CP_READY && cp.key == KEY_YES && cp.pair == PAIR_NONE, "a session, its tag checked");
    turn(200);
    ok(cp.drive_n == 1 && cp.gear == G_P && cp.kmh == 0.0f, "the drive state: P");
    ok(cp_command(RQ_FLASH), "the lights are allowed in P");
    turn(1);
    ok(cp.done_n == 1 && !cp.refused, "the lights: carried out");
    cp_command(RQ_HORN);
    turn(1);
    ok(cp.done_n == 1 && cp.refused == 1, "the horn: this car says no, and we hear it");
    turn(200);
    ok(cp.gear == G_D && cp.kmh > 88.0f && cp.kmh < 89.0f && cp.kw == -42.0f, "driving: 55.3 mph, -42 kW");
    ok(!cp_command(RQ_HORN), "no commands while driving");
    turn(200);                           /* an answer with an octet turned */
    n = cp.drive_n;
    ok(cp.faults == 1 && n == 2, "a forged answer is not believed");
    turn(2001);
    ok(cp.silent == 0 && cp.drive_n == 3, "asked again, answered");
    turn(200);                           /* the car wakes up with a new epoch */
    ok(cp.st == CP_HELLO && cp.fault, "another epoch: a fault");
    turn(300);
    turn(200);
    ok(cp.st == CP_READY && cp.drive_n == 4, "a new session, and on it goes");
    for (i = 0; i < 1000; i++)
        turn(200);
    ok(cp.drive_n == 1004 && cp.faults == 2, "a thousand times");
    n = cp.drive_n;
    turn(200);                           /* silence */
    for (i = 0; i < 3; i++)
        turn(2001);
    ok(cp.drive_n == n && cp.st == CP_HELLO, "a silent car: a new session is asked for");
    fprintf(stderr, fails ? "FAILED\n" : "all good\n");
    return fails != 0;
}
