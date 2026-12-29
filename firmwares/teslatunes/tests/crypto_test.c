/* SPDX-License-Identifier: MPL-2.0 */
/* crypto.h and ecc/ against the examples of the standards and of Tesla's protocol.md. tests/proto_test.sh */
#include <stdio.h>
#include <string.h>
#include "crypto.h"
#include "ecc_p256.h"
static int fails;
static uint32_t hex(const char *s, uint8_t *o)
{
    uint32_t n = 0, v;
    for (; *s; s += 2, n++)
        sscanf(s, "%2x", &v), o[n] = (uint8_t)v;
    return n;
}
static void check(const char *what, const uint8_t *got, const char *want)
{
    uint8_t w[256];
    const uint32_t n = hex(want, w);
    const int ok = !memcmp(got, w, n);
    printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    fails += !ok;
}
int main(void)
{
    uint8_t a[256], b[256], o[64], k[32], pub[65];
    uint32_t n, m;
    sha_t s;
    gcm_t g;
    sha_init(&s, 1), sha_add(&s, "abc", 3), sha_end(&s, o);
    check("SHA-1 abc", o, "a9993e364706816aba3e25717850c26c9cd0d89d");
    sha_init(&s, 0), sha_add(&s, "abc", 3), sha_end(&s, o);
    check("SHA-256 abc", o, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    sha_init(&s, 0), sha_add(&s, "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56), sha_end(&s, o);
    check("SHA-256 two blocks", o, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    sha_init(&s, 1), sha_add(&s, "5YJS0000000000000", 17), sha_end(&s, o);
    check("Tesla: a VIN's Bluetooth name", o, "1a87a5a75f3df858");
    /* the GCM specification's test case 4 */
    hex("feffe9928665731c6d6a8f9467308308", k), gcm_key(&g, k);
    n = hex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39", a);
    m = hex("feedfacedeadbeeffeedfacedeadbeefabaddad2", b), hex("cafebabefacedbaddecaf888", o);
    gcm_ctr(&g, o, a, n);
    check("AES-GCM ciphertext", a, "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091");
    gcm_tag(&g, o, b, m, a, n, k);
    check("AES-GCM tag", k, "5bc94fbc3221a5db94fae95ae7121a47");
    /* Tesla's protocol.md: the example's keys, its shared key, its session information's tag, its climate command */
    hex("2538CDC29A97C19C1E99A637D6CF4F8C970C118B56EDE1E6323E6D162C4B30DB", k);
    p256_public(k, pub);
    check("Tesla: the client's public key", pub, "04b2b6bc68c2da0665ce656815594996c62394edd8bea905fe781a754fe6a845a714330902f225e9269d466e05b349981fda9d85cc23c6fb444aa73b629105dc6e");
    hex("04c7a1f47138486aa4729971494878d33b1a24e39571f748a6e16c5955b3d877d3a6aaa0e955166474af5d32c410f439a2234137ad1bb085fd4e8813c958f11d97", pub);
    fails += !p256_shared(k, pub, o);
    sha_init(&s, 1), sha_add(&s, o, 32), sha_end(&s, k);
    check("Tesla: K = SHA1(ECDH)", k, "1b2fce19967b79db696f909cff89ea9a");
    pub[5] ^= 1;
    if (p256_shared(k, pub, o))
        puts("a point off the curve taken: FAIL"), fails++;
    hmac_init(&s, k, 16), sha_add(&s, "session info", 12), hmac_end(&s, k, 16, o);
    check("Tesla: the session information's key", o, "fceb679ee7bca756fcd441bf238bf2f338629b41d9eb9c67be1b32c9672ce300");
    n = hex("000105010103021135594a333031323334353637383941424303104c463f9cc0d3d26906e982ed224adde6040400000a5f050400000007070400000002ff", b);
    sha_init(&s, 0), sha_add(&s, b, n), sha_end(&s, o);
    gcm_key(&g, k), n = hex("120452020801", a), hex("dbf79447fa156674dae1caed", b), gcm_ctr(&g, b, a, n);
    check("Tesla: climate on, encrypted", a, "38038e8c0f2e");
    gcm_tag(&g, b, o, 32, a, n, k);
    check("Tesla: its tag", k, "c228e0ff64991481db3a7bbc133696c5");
    return fails != 0;
}
