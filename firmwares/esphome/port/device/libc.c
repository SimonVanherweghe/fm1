/* SPDX-License-Identifier: GPL-3.0-only */
/* The part of the C library that ESPHome and lwIP use, for the FM-1: the open toolchain comes with compiler-rt's
 * arithmetic only, and fm1-base's memcpy, memset and memcmp. Main loop only. Tested on the computer: tests/libc_test.c. */
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "esph.h"

#ifndef LC                                 /* (the test names them lc_*: beside the computer's own) */
#define LC(name) name
static int s_errno;
int *__errno(void) { return &s_errno; }
void abort(void)
{
    fm1p_die("ABORT");
    for (;;) {
    }
}
int atexit(void (*f)(void)) { (void)f; return 0; }     /* (never ends: no destructors) */
#endif

/* ---- the heap: first fit over blocks in address order, each with a header; neighbours that are free are joined when
 * one is asked for. size counts the header, bit 0: in use */
#define HDR 8u
struct blk { uint32_t size, pad; };
static uint32_t s_free, s_low;
static struct blk *at(uint32_t off) { return (struct blk *)(void *)((uint8_t *)esph_heap + off); }
static void heap_init(void)
{
    if (at(0)->size)
        return;
    at(0)->size = ESPH_HEAP;
    s_free = s_low = ESPH_HEAP;
}
static void take(struct blk *b, uint32_t need)          /* b (free, long enough) in use, what is over split off */
{
    uint32_t rest = b->size - need;
    if (rest >= HDR + 8u) {
        ((struct blk *)(void *)((uint8_t *)b + need))->size = rest;
        b->size = need;
    }
    s_free -= b->size;
    if (s_free < s_low)
        s_low = s_free;
    b->size |= 1u;
}
static void join(uint32_t off)                          /* the free block at off with the free ones after it */
{
    struct blk *b = at(off);
    while (off + b->size < ESPH_HEAP && !(at(off + b->size)->size & 1u))
        b->size += at(off + b->size)->size;
}
void *LC(malloc)(size_t n)
{
    uint32_t off, need;
    heap_init();
    if (n > ESPH_HEAP)
        return 0;
    need = (((uint32_t)n + 7u) & ~7u) + HDR;
    if (need < HDR + 8u)
        need = HDR + 8u;
    for (off = 0; off < ESPH_HEAP; off += at(off)->size & ~1u) {
        if (at(off)->size & 1u)
            continue;
        join(off);
        if (at(off)->size >= need) {
            take(at(off), need);
            return (uint8_t *)at(off) + HDR;
        }
    }
    return 0;
}
void LC(free)(void *p)
{
    struct blk *b;
    if (!p)
        return;
    b = (struct blk *)(void *)((uint8_t *)p - HDR);
    if (!(b->size & 1u) || (uint8_t *)b < (uint8_t *)esph_heap || (uint8_t *)b >= (uint8_t *)esph_heap + ESPH_HEAP)
        fm1p_die("HEAP");
    b->size &= ~1u;
    s_free += b->size;
}
void *LC(calloc)(size_t a, size_t b)
{
    void *p;
    if (b && a > ESPH_HEAP / b)
        return 0;
    p = LC(malloc)(a * b);
    if (p)
        memset(p, 0, a * b);
    return p;
}
void *LC(realloc)(void *p, size_t n)
{
    uint32_t had;
    void *q;
    if (!p)
        return LC(malloc)(n);
    had = (((struct blk *)(void *)((uint8_t *)p - HDR))->size & ~1u) - HDR;
    if (n <= had)
        return p;
    q = LC(malloc)(n);
    if (q) {
        memcpy(q, p, had);
        LC(free)(p);
    }
    return q;
}
uint32_t esph_heap_low(void) { heap_init(); return s_low; }

/* ---- memory and strings */
void *LC(memmove)(void *d, const void *s, size_t n)
{
    uint8_t *a = d;
    const uint8_t *b = s;
    if (a <= b || a >= b + n)
        while (n--)
            *a++ = *b++;
    else
        while (n--)
            a[n] = b[n];
    return d;
}
void *LC(memchr)(const void *s, int c, size_t n)
{
    const uint8_t *p = s;
    for (; n--; p++)
        if (*p == (uint8_t)c)
            return (void *)(uintptr_t)p;
    return 0;
}
size_t LC(strnlen)(const char *s, size_t max)
{
    size_t n = 0;
    while (n < max && s[n])
        n++;
    return n;
}
size_t LC(strlen)(const char *s) { return LC(strnlen)(s, (size_t)-1); }
int LC(tolower)(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int LC(toupper)(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int cmp(const char *a, const char *b, size_t n, int fold)
{
    for (; n--; a++, b++) {
        int x = (uint8_t)*a, y = (uint8_t)*b;
        if (fold)
            x = LC(tolower)(x), y = LC(tolower)(y);
        if (x != y)
            return x - y;
        if (!x)
            break;
    }
    return 0;
}
int LC(strcmp)(const char *a, const char *b) { return cmp(a, b, (size_t)-1, 0); }
int LC(strncmp)(const char *a, const char *b, size_t n) { return cmp(a, b, n, 0); }
int LC(strcasecmp)(const char *a, const char *b) { return cmp(a, b, (size_t)-1, 1); }
int LC(strncasecmp)(const char *a, const char *b, size_t n) { return cmp(a, b, n, 1); }
char *LC(strchr)(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c)
            return (char *)(uintptr_t)s;
        if (!*s)
            return 0;
    }
}
char *LC(strncpy)(char *d, const char *s, size_t n)
{
    size_t i;
    for (i = 0; i < n && s[i]; i++)
        d[i] = s[i];
    for (; i < n; i++)
        d[i] = 0;
    return d;
}

/* ---- numbers */
float LC(roundf)(float x)
{
    float t;
    if (!(x > -8388608.f && x < 8388608.f))             /* (whole already, or not a number) */
        return x;
    t = (float)(int32_t)x;
    if (x - t >= .5f)
        t += 1.f;
    else if (t - x >= .5f)
        t -= 1.f;
    return t;
}
long long LC(llrint)(double x)                          /* to the nearest, a half to the even one */
{
    long long t = (long long)x;
    double r = x - (double)t;
    if (r > .5 || (r == .5 && (t & 1)))
        t++;
    else if (r < -.5 || (r == -.5 && (t & 1)))
        t--;
    return t;
}
float LC(fmodf)(float x, float y)                       /* (exact: by doubling and subtracting) */
{
    float a = x < 0 ? -x : x, b = y < 0 ? -y : y, t;
    if (!(b > 0) || !(a < 3.4e38f))
        return (x - x) / (y - y);                       /* (not a number) */
    while (a >= b) {
        for (t = b; a - t >= t; t += t) {
        }
        a -= t;
    }
    return x < 0 ? -a : a;
}
float LC(strtof)(const char *s, char **end)
{
    const char *p = s, *q;
    float v = 0, scale = 1;
    int neg = 0, any = 0, e = 0, eneg = 0;
    while (*p == ' ' || (*p >= '\t' && *p <= '\r'))
        p++;
    if (*p == '-' || *p == '+')
        neg = *p++ == '-';
    for (; *p >= '0' && *p <= '9'; p++, any = 1)
        v = v * 10.f + (float)(*p - '0');
    if (*p == '.')
        for (p++; *p >= '0' && *p <= '9'; p++, any = 1)
            if (scale < 1e30f) {
                scale *= 10.f;
                v = v * 10.f + (float)(*p - '0');
            }
    if (any && (*p == 'e' || *p == 'E')) {
        q = p + 1;
        if (*q == '-' || *q == '+')
            eneg = *q++ == '-';
        if (*q >= '0' && *q <= '9') {
            for (; *q >= '0' && *q <= '9'; q++)
                e = e < 100 ? e * 10 + (*q - '0') : e;
            p = q;
        }
    }
    v /= scale;
    while (e--)
        v = eneg ? v / 10.f : v * 10.f;
    if (end)
        *end = (char *)(uintptr_t)(any ? p : s);
    return neg ? -v : v;
}
int LC(atoi)(const char *s)
{
    int v = 0, neg = 0;
    while (*s == ' ' || (*s >= '\t' && *s <= '\r'))
        s++;
    if (*s == '-' || *s == '+')
        neg = *s++ == '-';
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (*s++ - '0');
    return neg ? -v : v;
}

/* ---- printf: d i u x X o c s p f F g(as f, its zeros cut) %, with - 0 + space #, width, precision, h l ll z t j */
struct out { char *b; size_t cap, n; };
static void put(struct out *o, char c)
{
    if (o->n + 1u < o->cap)
        o->b[o->n] = c;
    o->n++;
}
static void field(struct out *o, const char *sign, const char *s, size_t n, int zeros, int width, int left, int zero)
{
    int pad = width - (int)(LC(strlen)(sign) + n) - zeros;
    if (!left && !zero)
        while (pad-- > 0)
            put(o, ' ');
    while (*sign)
        put(o, *sign++);
    if (!left && zero)
        while (pad-- > 0)
            put(o, '0');
    while (zeros-- > 0)
        put(o, '0');
    while (n--)
        put(o, *s++);
    if (left)
        while (pad-- > 0)
            put(o, ' ');
}
static char *digits(char *e, uint64_t v, uint32_t base, int upper)      /* written backwards from e */
{
    do {
        uint32_t d = (uint32_t)(v % base);
        *--e = (char)(d < 10u ? '0' + d : (upper ? 'A' : 'a') + d - 10u);
        v /= base;
    } while (v);
    return e;
}
int LC(vsnprintf)(char *b, size_t cap, const char *f, va_list ap)
{
    struct out o = {b, cap, 0};
    char t[48];
    for (; *f; f++) {
        int left = 0, zero = 0, alt = 0, width = 0, prec = -1, lng = 0;
        char plus = 0;
        const char *sign = "";
        char *e = t + sizeof t;
        if (*f != '%') {
            put(&o, *f);
            continue;
        }
        for (f++;; f++) {
            if (*f == '-')
                left = 1;
            else if (*f == '0')
                zero = 1;
            else if (*f == '+' || (*f == ' ' && !plus))
                plus = *f;
            else if (*f == '#')
                alt = 1;
            else if (*f != ' ')
                break;
        }
        if (*f == '*') {
            width = va_arg(ap, int);
            if (width < 0)
                left = 1, width = -width;
            f++;
        } else {
            while (*f >= '0' && *f <= '9')
                width = width * 10 + (*f++ - '0');
        }
        if (*f == '.') {
            f++;
            prec = 0;
            if (*f == '*') {
                prec = va_arg(ap, int);
                f++;
            } else {
                while (*f >= '0' && *f <= '9')
                    prec = prec * 10 + (*f++ - '0');
            }
        }
        for (;; f++) {
            if (*f == 'l')
                lng += sizeof(long) == 8 ? 2 : 1;
            else if (*f == 'z' || *f == 't')
                lng = sizeof(size_t) == 8 ? 2 : 1;
            else if (*f == 'j')
                lng = 2;
            else if (*f != 'h')
                break;
        }
        switch (*f) {
        case 'd':
        case 'i':
        case 'u':
        case 'x':
        case 'X':
        case 'o':
        case 'p': {
            uint64_t v;
            char *s;
            int n;
            if (*f == 'p') {
                v = (uintptr_t)va_arg(ap, void *);
                sign = "0x";
            } else if (*f == 'd' || *f == 'i') {
                int64_t i = lng >= 2 ? va_arg(ap, long long) : va_arg(ap, int);     /* (long is an int here) */
                sign = i < 0 ? "-" : plus == '+' ? "+" : plus ? " " : "";
                v = i < 0 ? 0u - (uint64_t)i : (uint64_t)i;
            } else {
                v = lng >= 2 ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned);
                if (alt && v && *f != 'u' && *f != 'o')
                    sign = *f == 'x' ? "0x" : "0X";
            }
            s = v || prec ? digits(e, v, *f == 'o' ? 8u : *f == 'd' || *f == 'i' || *f == 'u' ? 10u : 16u, *f == 'X') : e;
            n = (int)(e - s);
            field(&o, sign, s, (size_t)n, prec > n ? prec - n : 0, width, left, zero && prec < 0);
            break;
        }
        case 'c':
            t[0] = (char)va_arg(ap, int);
            field(&o, "", t, 1, 0, width, left, 0);
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s)
                s = "(null)";
            field(&o, "", s, prec >= 0 ? LC(strnlen)(s, (size_t)prec) : LC(strlen)(s), 0, width, left, 0);
            break;
        }
        case 'f':
        case 'F':
        case 'g':
        case 'G': {
            /* by its bits: the FM-1's FPU has no doubles, and the software's are slow and large */
            union { double d; uint64_t u; } d;
            int p = prec < 0 ? 6 : prec > 9 ? 9 : prec, i, sh;
            uint64_t m, whole = 0, frac = 0, ten = 1, lo, mid;      /* frac: 64 bits after the point */
            char *s = e;
            d.d = va_arg(ap, double);
            sh = (int)(d.u >> 52 & 0x7FFu) - 1075;                  /* m times 2^sh */
            m = (d.u & 0xFFFFFFFFFFFFFull) | 1ull << 52;
            if (d.u >> 63)
                sign = "-";
            else if (plus)
                sign = plus == '+' ? "+" : " ";
            if (sh > 11) {                                          /* (2^64 and more: nothing here is) */
                const int nan = sh == 972 && m != 1ull << 52;
                field(&o, nan ? "" : sign, nan ? "nan" : "inf", 3, 0, width, left, 0);
                break;
            }
            if (sh >= 0)
                whole = m << sh;
            else if (sh > -64)
                whole = m >> -sh, frac = m << (64 + sh);
            else if (sh > -128)
                frac = m >> (-sh - 64);
            for (i = 0; i < p; i++)
                ten *= 10u;
            lo = (frac & 0xFFFFFFFFu) * ten;
            mid = (frac >> 32) * ten + (lo >> 32);
            frac = mid >> 32;
            lo = mid << 32 | (lo & 0xFFFFFFFFu);                    /* what is cut off: to the nearest, a half to the even one */
            if (lo > 1ull << 63 || (lo == 1ull << 63 && ((p ? frac : whole) & 1u)))
                frac++;
            if (frac >= ten)
                frac -= ten, whole++;
            if (p) {
                for (i = 0; i < p; i++, frac /= 10u)
                    *--s = (char)('0' + frac % 10u);
                if (*f == 'g' || *f == 'G') {
                    while (e > s && e[-1] == '0')
                        e--;
                }
                if (e > s)
                    *--s = '.';
            }
            s = digits(s, whole, 10u, 0);
            field(&o, sign, s, (size_t)(e - s), 0, width, left, zero);
            break;
        }
        case '%':
            put(&o, '%');
            break;
        default:                                         /* (not one of ours: as written) */
            put(&o, '%');
            if (!*f)
                f--;
            else
                put(&o, *f);
        }
    }
    if (cap)
        b[o.n < cap ? o.n : cap - 1u] = 0;
    return (int)o.n;
}
int LC(snprintf)(char *b, size_t cap, const char *f, ...)
{
    va_list ap;
    int n;
    va_start(ap, f);
    n = LC(vsnprintf)(b, cap, f, ap);
    va_end(ap);
    return n;
}
