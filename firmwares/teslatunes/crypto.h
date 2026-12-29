/* SPDX-License-Identifier: MPL-2.0 */
/* What Tesla's vehicle command protocol needs (github.com/teslamotors/vehicle-command, pkg/protocol/protocol.md): SHA-1,
 * SHA-256, HMAC-SHA256, AES-128-GCM, from FIPS 180-4, FIPS 197 and SP 800-38D. The curve P-256 is micro-ecc's (ecc/).
 * Checked by tests/crypto_test.c against the standards' and Tesla's own examples. Main loop only. */
#ifndef CRYPTO_H
#define CRYPTO_H
#include <stdint.h>

static uint32_t cr_rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void cr_wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}
static void cr_copy(uint8_t *d, const uint8_t *s, uint32_t n)
{
    while (n--)
        *d++ = *s++;
}
static void cr_wipe(void *p, uint32_t n)
{
    volatile uint8_t *b = p;
    while (n--)
        *b++ = 0;
}
static int cr_same(const uint8_t *a, const uint8_t *b, uint32_t n)   /* in constant time */
{
    uint32_t d = 0;
    while (n--)
        d |= (uint32_t)(*a++ ^ *b++);
    return d == 0u;
}

/* ------------------------------------------------------ SHA-1, SHA-256 --- */
typedef struct {
    uint32_t h[8], len;
    uint8_t b[64], sha1;
} sha_t;
static uint32_t cr_rol(uint32_t x, uint32_t n) { return x << n | x >> (32u - n); }

static void sha1_block(sha_t *s)
{
    uint32_t w[16], a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4], i, f, t;
    for (i = 0; i < 16u; i++)
        w[i] = cr_rd32(s->b + 4u * i);
    for (i = 0; i < 80u; i++) {
        if (i >= 16u)
            w[i & 15u] = cr_rol(w[(i + 13u) & 15u] ^ w[(i + 8u) & 15u] ^ w[(i + 2u) & 15u] ^ w[i & 15u], 1);
        f = i < 20u ? ((b & c) | (~b & d)) + 0x5A827999u : i < 40u ? (b ^ c ^ d) + 0x6ED9EBA1u
            : i < 60u ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDCu : (b ^ c ^ d) + 0xCA62C1D6u;
        t = cr_rol(a, 5) + f + e + w[i & 15u];
        e = d;
        d = c;
        c = cr_rol(b, 30);
        b = a;
        a = t;
    }
    s->h[0] += a;
    s->h[1] += b;
    s->h[2] += c;
    s->h[3] += d;
    s->h[4] += e;
}

static const uint32_t SHA_K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
    0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
    0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
    0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static void sha256_block(sha_t *s)
{
    uint32_t w[16], v[8], i, t1, t2, x;
    for (i = 0; i < 16u; i++)
        w[i] = cr_rd32(s->b + 4u * i);
    for (i = 0; i < 8u; i++)
        v[i] = s->h[i];
    for (i = 0; i < 64u; i++) {
        if (i >= 16u) {
            t1 = w[(i + 14u) & 15u];
            t2 = w[(i + 1u) & 15u];
            w[i & 15u] += (cr_rol(t1, 15) ^ cr_rol(t1, 13) ^ t1 >> 10) + w[(i + 9u) & 15u]
                + (cr_rol(t2, 25) ^ cr_rol(t2, 14) ^ t2 >> 3);
        }
        x = v[4];
        t1 = v[7] + (cr_rol(x, 26) ^ cr_rol(x, 21) ^ cr_rol(x, 7)) + ((x & v[5]) ^ (~x & v[6])) + SHA_K[i] + w[i & 15u];
        x = v[0];
        t2 = (cr_rol(x, 30) ^ cr_rol(x, 19) ^ cr_rol(x, 10)) + ((x & v[1]) ^ (x & v[2]) ^ (v[1] & v[2]));
        v[7] = v[6];
        v[6] = v[5];
        v[5] = v[4];
        v[4] = v[3] + t1;
        v[3] = v[2];
        v[2] = v[1];
        v[1] = v[0];
        v[0] = t1 + t2;
    }
    for (i = 0; i < 8u; i++)
        s->h[i] += v[i];
}

static void sha_init(sha_t *s, uint32_t sha1)
{
    static const uint32_t H1[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    static const uint32_t H2[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint32_t i;
    for (i = 0; i < 8u; i++)
        s->h[i] = sha1 ? (i < 5u ? H1[i] : 0u) : H2[i];
    s->len = 0;
    s->sha1 = (uint8_t)sha1;
}
static void sha_add(sha_t *s, const void *d, uint32_t n)
{
    const uint8_t *p = d;
    while (n--) {
        s->b[s->len++ & 63u] = *p++;
        if (!(s->len & 63u)) {
            if (s->sha1)
                sha1_block(s);
            else
                sha256_block(s);
        }
    }
}
static void sha_end(sha_t *s, uint8_t *out)      /* 20 or 32 octets */
{
    static const uint8_t pad = 0x80, zero = 0;
    const uint32_t bits = s->len * 8u;
    uint8_t l[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    uint32_t i;
    sha_add(s, &pad, 1);
    while ((s->len & 63u) != 56u)
        sha_add(s, &zero, 1);
    cr_wr32(l + 4, bits);
    sha_add(s, l, 8);
    for (i = 0; i < (s->sha1 ? 5u : 8u); i++)
        cr_wr32(out + 4u * i, s->h[i]);
}

/* HMAC-SHA256 with a key of at most 64 octets: hmac_init, sha_add ..., hmac_end */
static void hmac_init(sha_t *s, const uint8_t *key, uint32_t n)
{
    uint8_t k[64];
    uint32_t i;
    for (i = 0; i < 64u; i++)
        k[i] = (uint8_t)((i < n ? key[i] : 0u) ^ 0x36u);
    sha_init(s, 0);
    sha_add(s, k, 64);
    cr_wipe(k, sizeof k);
}
static void hmac_end(sha_t *s, const uint8_t *key, uint32_t n, uint8_t out[32])
{
    uint8_t k[64], in[32];
    uint32_t i;
    sha_end(s, in);
    for (i = 0; i < 64u; i++)
        k[i] = (uint8_t)((i < n ? key[i] : 0u) ^ 0x5Cu);
    sha_init(s, 0);
    sha_add(s, k, 64);
    sha_add(s, in, 32);
    sha_end(s, out);
    cr_wipe(k, sizeof k);
}

/* ---------------------------------------------------------- AES-128-GCM --- */
static uint8_t AES_S[256];               /* made by aes_tables */
typedef struct {
    uint8_t rk[176];
    uint32_t h[4];                       /* the hash's key */
} gcm_t;

static uint8_t aes_x2(uint8_t x) { return (uint8_t)(x << 1 ^ (x >> 7) * 0x1Bu); }
static void aes_tables(void)             /* the S-box from the inverses over GF(2^8): p runs up by 3, q down by it */
{
    uint8_t p = 1, q = 1;
    do {
        p = (uint8_t)(p ^ aes_x2(p));
        q ^= (uint8_t)(q << 1);
        q ^= (uint8_t)(q << 2);
        q ^= (uint8_t)(q << 4);
        if (q & 0x80u)
            q ^= 0x09u;
        AES_S[p] = (uint8_t)(q ^ (uint8_t)(q << 1 | q >> 7) ^ (uint8_t)(q << 2 | q >> 6) ^ (uint8_t)(q << 3 | q >> 5)
                             ^ (uint8_t)(q << 4 | q >> 4) ^ 0x63u);
    } while (p != 1u);
    AES_S[0] = 0x63;
}
static void aes_key(uint8_t rk[176], const uint8_t key[16])
{
    uint32_t i;
    uint8_t rc = 1, t[4], x;
    if (!AES_S[0])
        aes_tables();
    cr_copy(rk, key, 16);
    for (i = 16; i < 176u; i += 4u) {
        cr_copy(t, rk + i - 4u, 4);
        if (!(i & 15u)) {
            x = t[0];
            t[0] = (uint8_t)(AES_S[t[1]] ^ rc);
            t[1] = AES_S[t[2]];
            t[2] = AES_S[t[3]];
            t[3] = AES_S[x];
            rc = aes_x2(rc);
        }
        rk[i] = rk[i - 16u] ^ t[0];
        rk[i + 1u] = rk[i - 15u] ^ t[1];
        rk[i + 2u] = rk[i - 14u] ^ t[2];
        rk[i + 3u] = rk[i - 13u] ^ t[3];
    }
}
static void aes_block(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16], t[16];
    uint32_t r, i;
    for (i = 0; i < 16u; i++)
        s[i] = in[i] ^ rk[i];
    for (r = 1; r <= 10u; r++) {
        for (i = 0; i < 16u; i++)        /* SubBytes, ShiftRows */
            t[i] = AES_S[s[(i + 4u * (i & 3u)) & 15u]];
        for (i = 0; i < 16u; i += 4u) {
            const uint8_t a = t[i], b = t[i + 1u], c = t[i + 2u], d = t[i + 3u], e = a ^ b ^ c ^ d;
            if (r == 10u) {
                cr_copy(s + i, t + i, 4);
                continue;
            }
            s[i] = a ^ e ^ aes_x2(a ^ b);
            s[i + 1u] = b ^ e ^ aes_x2(b ^ c);
            s[i + 2u] = c ^ e ^ aes_x2(c ^ d);
            s[i + 3u] = d ^ e ^ aes_x2(d ^ a);
        }
        for (i = 0; i < 16u; i++)
            s[i] ^= rk[16u * r + i];
    }
    cr_copy(out, s, 16);
}
static void gcm_key(gcm_t *g, const uint8_t key[16])
{
    uint8_t z[16] = {0};
    uint32_t i;
    aes_key(g->rk, key);
    aes_block(g->rk, z, z);
    for (i = 0; i < 4u; i++)
        g->h[i] = cr_rd32(z + 4u * i);
}
static void gcm_hash(const gcm_t *g, uint32_t y[4], const uint8_t *p, uint32_t n)   /* p padded with zeros to 16 */
{
    while (n) {
        uint8_t b[16] = {0};
        uint32_t z[4] = {0, 0, 0, 0}, v[4], i, m, k = n < 16u ? n : 16u;
        cr_copy(b, p, k);
        p += k;
        n -= k;
        for (i = 0; i < 4u; i++) {
            y[i] ^= cr_rd32(b + 4u * i);
            v[i] = g->h[i];
        }
        for (i = 0; i < 128u; i++) {     /* times the key in GF(2^128) */
            m = 0u - (y[i >> 5] >> (31u - (i & 31u)) & 1u);
            z[0] ^= v[0] & m;
            z[1] ^= v[1] & m;
            z[2] ^= v[2] & m;
            z[3] ^= v[3] & m;
            m = 0u - (v[3] & 1u);
            v[3] = v[3] >> 1 | v[2] << 31;
            v[2] = v[2] >> 1 | v[1] << 31;
            v[1] = v[1] >> 1 | v[0] << 31;
            v[0] = v[0] >> 1 ^ (0xE1000000u & m);
        }
        for (i = 0; i < 4u; i++)
            y[i] = z[i];
    }
}
static void gcm_tag(const gcm_t *g, const uint8_t iv[12], const uint8_t *aad, uint32_t an, const uint8_t *c, uint32_t n,
                    uint8_t tag[16])
{
    uint32_t y[4] = {0, 0, 0, 0}, i;
    uint8_t b[16] = {0};
    gcm_hash(g, y, aad, an);
    gcm_hash(g, y, c, n);
    cr_wr32(b + 4, an * 8u);
    cr_wr32(b + 12, n * 8u);
    gcm_hash(g, y, b, 16);
    cr_copy(b, iv, 12);
    cr_wr32(b + 12, 1);
    aes_block(g->rk, b, b);
    for (i = 0; i < 4u; i++)
        cr_wr32(tag + 4u * i, y[i] ^ cr_rd32(b + 4u * i));
}
static void gcm_ctr(const gcm_t *g, const uint8_t iv[12], uint8_t *d, uint32_t n)    /* encrypts or decrypts in place */
{
    uint8_t c[16], k[16];
    uint32_t i, ctr = 2;
    cr_copy(c, iv, 12);
    for (i = 0; i < n; i++) {
        if (!(i & 15u)) {
            cr_wr32(c + 12, ctr++);
            aes_block(g->rk, c, k);
        }
        d[i] ^= k[i & 15u];
    }
}
#endif
