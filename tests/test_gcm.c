/* AES-GCM and X25519 against known answers (RFC 7748 for X25519; GCM values from an independent implementation) */
#include "crypt.h"
#include <stdio.h>
#include <string.h>
static int hexeq(const uint8_t *p, const char *h)
{
    for (size_t i = 0; h[i]; i += 2) {
        unsigned v;
        sscanf(h + i, "%2x", &v);
        if (p[i / 2] != v) return 0;
    }
    return 1;
}
int main(void)
{
    int bad = 0;
    uint8_t a[32] = { 0x77, 0x07, 0x6d, 0x0a, 0x73, 0x18, 0xa5, 0x7d, 0x3c, 0x16, 0xc1, 0x72, 0x51, 0xb2, 0x66, 0x45, 0xdf, 0x4c, 0x2f, 0x87, 0xeb, 0xc0, 0x99, 0x2a, 0xb1, 0x77, 0xfb, 0xa5, 0x1d, 0xb9, 0x2c, 0x2a }, o[32];
    x25519_base(o, a);
    if (!hexeq(o, "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a")) { puts("FAIL x25519"); bad++; }
    uint8_t key[16] = { 0xfe, 0xff, 0xe9, 0x92, 0x86, 0x65, 0x73, 0x1c, 0x6d, 0x6a, 0x8f, 0x94, 0x67, 0x30, 0x83, 0x08 };
    uint8_t iv[12] = { 0xca, 0xfe, 0xba, 0xbe, 0xfa, 0xce, 0xdb, 0xad, 0xde, 0xca, 0xf8, 0x88 };
    uint8_t pt[64], aad[20], ct[64], tag[16], back[64];
    for (int i = 0; i < 64; i++) pt[i] = (uint8_t)(i * 7 + 3);
    for (int i = 0; i < 20; i++) aad[i] = (uint8_t)(i + 1);
    gcm_t g;
    gcm_init(&g, key);
    gcm_encrypt(&g, iv, aad, 20, pt, ct, 60, tag);
    if (!hexeq(ct, "98b83dffc6d55ff5d56961227c7b976a167709f4b6a0ce9eb03ff7de6453fe80de03e9df3e08975b49624d4ed21c5a6cf99387a4af7137440ca90208") || !hexeq(tag, "7a95553b3f3a614d951ee1acc9097cff")) { puts("FAIL gcm encrypt"); bad++; }
    if (!gcm_decrypt(&g, iv, aad, 20, ct, back, 60, tag) || memcmp(back, pt, 60)) { puts("FAIL gcm decrypt"); bad++; }
    tag[0] ^= 1;
    if (gcm_decrypt(&g, iv, aad, 20, ct, back, 60, tag)) { puts("FAIL gcm bad tag accepted"); bad++; }
    printf("test_gcm: %d failures\n", bad);
    return bad != 0;
}
