/* SPDX-License-Identifier: GPL-3.0-only */
/* port/device/libc.c against the computer's own C library: printf, strtof, roundf, llrint, fmodf, the strings, and the
 * heap under a long random run (nothing overlaps, everything comes back). */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#define LC(name) lc_##name
#include "../port/device/libc.c"

uint32_t esph_heap[ESPH_HEAP / 4u + 4u] __attribute__((aligned(8)));
void fm1p_die(const char *why) { printf("die %s\n", why); exit(1); }
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
#define P(...) do { char a[200], b[200]; int x = snprintf(a, sizeof a, __VA_ARGS__), y = lc_snprintf(b, sizeof b, __VA_ARGS__); \
    CHECK(x == y && !strcmp(a, b), "printf line %d: \"%s\", not \"%s\"", __LINE__, b, a); } while (0)

static void numbers(void)
{
    static const char *const F[] = {"0", "-1.5", "3.25e2", "  42", "1e-3", "x", "-", "12.5abc", ".5", "7.", "1e", "100000", "64"};
    char *e, *g;
    int i, k;
    for (i = 0; i < 200000; i++) {
        float f = (float)(rand() - RAND_MAX / 2) / (float)(1 + rand() % 100000), h = (float)(1 + rand() % 5000) / 16.f;
        CHECK(lc_roundf(f) == roundf(f), "roundf %a", (double)f);
        CHECK(lc_llrint(f * 8.0) == llrint(f * 8.0), "llrint %a", (double)f);
        CHECK(lc_fmodf(f, h) == fmodf(f, h), "fmodf %a %a", (double)f, (double)h);
        if (i < 20000)
            for (k = 0; k < 5; k++) {
                P("%.*f|%8.2f", k * 2, (double)f, (double)f / 1000.);
            }
    }
    for (i = 0; i < (int)(sizeof F / sizeof F[0]); i++) {
        float a = strtof(F[i], &e), b = lc_strtof(F[i], &g);
        CHECK(e == g && fabsf(a - b) <= fabsf(a) * 3e-7f, "strtof %s: %g", F[i], (double)b);
        CHECK(atoi(F[i]) == lc_atoi(F[i]), "atoi %s", F[i]);
    }
}
static void heap(void)
{
    static struct { uint8_t *p; uint32_t n; uint8_t v; } b[200];
    uint32_t i, k, r, full = 0;
    for (i = 0; i < 400000; i++) {
        r = (uint32_t)rand() % 200u;
        for (k = 0; k < b[r].n; k++)
            if (b[r].p[k] != b[r].v) {
                CHECK(0, "heap: block %u overwritten", r);
                return;
            }
        k = (uint32_t)rand() % (rand() % 20 ? 300u : 3000u);
        if (b[r].p && rand() % 4 == 0) {
            uint8_t *q = lc_realloc(b[r].p, k);
            if (!q)
                continue;
            b[r].p = q;
        } else {
            lc_free(b[r].p);
            b[r].p = lc_malloc(k);
        }
        full += !b[r].p;
        b[r].n = b[r].p ? k : 0;
        b[r].v = (uint8_t)rand();
        CHECK(((uintptr_t)b[r].p & 7u) == 0, "heap: not aligned");
        memset(b[r].p ? b[r].p : &b[r].v, b[r].v, b[r].n ? b[r].n : 1u);
    }
    CHECK(full > 0, "heap: never full, not much of a test");
    for (i = 0; i < 200u; i++)
        lc_free(b[i].p);
    CHECK(s_free == ESPH_HEAP, "heap: %u bytes lost", ESPH_HEAP - s_free);
    CHECK(lc_malloc(ESPH_HEAP - HDR) != 0, "heap: in pieces when all is free");
    CHECK(esph_heap[ESPH_HEAP / 4u] == 0, "heap: past its end");
}
int main(void)
{
    char a[20], b[20];
    int64_t big = -1234567890123456789;
    P("%d %5d %-5d| %05d %+d % d %i", 0, -42, 42, -42, 7, 7, -2147483647 - 1);
    P("%u %x %X %#x %08x %o %.3d %5.3d", 4294967295u, 255u, 0xBEEFu, 16u, 0xABCu, 8u, 5, -5);
    P("%lld %llu %llx %zu %ld %lu", (long long)big, 18446744073709551615ull, 0xFFFFFFFFFFull, (size_t)9, -5L, 5ul);
    P("%s|%10s|%-10s|%.2s|%.*s|%c|%%", "abc", "abc", "abc", "abc", 1, "abc", 'x');
    P("%f %.0f %.0f %.0f %.1f %6.2f|%-8.1f|%08.3f %.2f", 1.5, .5, 1.5, 2.5, .25, 3.14159, 2., -2.5, 9.999);
    P("%.3f %.2f %f", 1e-30, 0., 123456789.125);
    P("%02X:%02X %hhu %hd", 0xAu, 0xFFu, 200, -3);
    P("%f %f", (double)INFINITY, -(double)INFINITY);
    CHECK(lc_snprintf(a, 4, "%s", "abcdef") == 6 && !strcmp(a, "abc"), "snprintf cut");
    CHECK(lc_snprintf(0, 0, "%d", 123) == 3, "snprintf measure");
    memcpy(a, "0123456789", 11);
    memcpy(b, "0123456789", 11);
    memmove(a + 2, a, 6);
    lc_memmove(b + 2, b, 6);
    CHECK(!strcmp(a, b), "memmove up");
    lc_memmove(b, b + 3, 6);
    memmove(a, a + 3, 6);
    CHECK(!strcmp(a, b), "memmove down");
    CHECK(lc_strcasecmp("AbC", "aBc") == 0 && lc_strncmp("abx", "aby", 2) == 0 && lc_strcmp("a", "b") < 0, "compare");
    CHECK(!strcmp(lc_strchr("a.b", '.'), ".b") && !lc_strchr("ab", 'z') && *lc_strchr("ab", 0) == 0, "strchr");
    CHECK(!lc_memchr("abc", 'd', 3), "memchr");
    numbers();
    heap();
    printf(fails ? "  FAIL libc_test: %d\n" : "  ok   libc_test\n", fails);
    return fails != 0;
}
