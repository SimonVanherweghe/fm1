/* SPDX-License-Identifier: MPL-2.0 */
/* The curve P-256 for the key agreement with the car: micro-ecc 1.1 (ecc/, Kenneth MacKay, BSD 2-clause, unchanged),
 * in portable C and with that curve alone. */
#ifndef ECC_P256_H
#define ECC_P256_H
#define uECC_PLATFORM uECC_arch_other
#define uECC_WORD_SIZE 4
#define uECC_SUPPORTS_secp160r1 0
#define uECC_SUPPORTS_secp192r1 0
#define uECC_SUPPORTS_secp224r1 0
#define uECC_SUPPORTS_secp256k1 0
#define uECC_SUPPORT_COMPRESSED_POINT 0
#define uECC_VLI_API static
#define _UECC_PLATFORM_SPECIFIC_H_       /* (its own random source: not wanted, a key comes from car.h) */
#include "ecc/uECC.h"
#include "ecc/types.h"
/* its multiplication, with the 64-bit multiply in a function of its own: beside loads one may go wrong on this chip
 * (felucca-bsp docs/CPU.md) */
#define asm_mult 1
static __attribute__((noinline)) uint64_t p256_mul32(uint32_t a, uint32_t b) { return (uint64_t)a * b; }
static void uECC_vli_mult(uint32_t *result, const uint32_t *left, const uint32_t *right, int8_t num_words)
{
    const int32_t n = num_words;
    uint32_t r0 = 0, r1 = 0, r2 = 0;
    int32_t i, k;
    for (k = 0; k < 2 * n - 1; k++) {
        for (i = k < n ? 0 : k + 1 - n; i <= k && i < n; i++) {
            const uint64_t p = p256_mul32(left[i], right[k - i]);
            const uint32_t lo = (uint32_t)p;
            uint32_t hi = (uint32_t)(p >> 32);
            r0 += lo;
            hi += r0 < lo;               /* (no overflow: a product's high half is at most 2^32 - 2) */
            r1 += hi;
            r2 += r1 < hi;
        }
        result[k] = r0;
        r0 = r1;
        r1 = r2;
        r2 = 0;
    }
    result[2 * n - 1] = r0;
}
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "ecc/uECC.c"
#pragma GCC diagnostic pop

/* a private key's public one, uncompressed: 04 X Y. 0: not a private key */
static int p256_public(const uint8_t priv[32], uint8_t pub[65])
{
    pub[0] = 4;
    return uECC_compute_public_key(priv, pub + 1, uECC_secp256r1());
}
/* the shared secret's X with another's public key; 0: not a point of the curve */
static int p256_shared(const uint8_t priv[32], const uint8_t pub[65], uint8_t x[32])
{
    return pub[0] == 4u && uECC_valid_public_key(pub + 1, uECC_secp256r1())
        && uECC_shared_secret(pub + 1, priv, x, uECC_secp256r1());
}
#endif
