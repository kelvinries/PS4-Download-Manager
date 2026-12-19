#include "crypt.h"

#include <time.h>

#include <string.h>

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

/* ---------------------------------------------------------------- SHA-1 */

static void sha1_block(uint32_t h[5], const uint8_t *p)
{
    uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 80; i++) w[i] = ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    for (int i = 0; i < 80; i++) {
        uint32_t f, k;
        if (i < 20) f = (b & c) | (~b & d), k = 0x5A827999;
        else if (i < 40) f = b ^ c ^ d, k = 0x6ED9EBA1;
        else if (i < 60) f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
        else f = b ^ c ^ d, k = 0xCA62C1D6;
        uint32_t t = ROL(a, 5) + f + e + k + w[i];
        e = d; d = c; c = ROL(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void sha1_init(sha1_t *c)
{
    static const uint32_t i[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    memcpy(c->h, i, sizeof(i));
    c->len = 0;
    c->n = 0;
}

void sha1_update(sha1_t *c, const void *data, size_t n)
{
    const uint8_t *p = data;
    c->len += n;
    if (c->n) {
        size_t k = 64 - c->n < n ? 64 - c->n : n;
        memcpy(c->buf + c->n, p, k);
        c->n += k; p += k; n -= k;
        if (c->n < 64) return;
        sha1_block(c->h, c->buf);
        c->n = 0;
    }
    for (; n >= 64; p += 64, n -= 64) sha1_block(c->h, p);
    memcpy(c->buf, p, n);
    c->n = n;
}

void sha1_final(sha1_t *c, uint8_t out[20])
{
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80, z = 0, l[8];
    sha1_update(c, &pad, 1);
    while (c->n != 56) sha1_update(c, &z, 1);
    for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha1_update(c, l, 8);
    for (int i = 0; i < 5; i++) {
        out[i * 4] = (uint8_t)(c->h[i] >> 24); out[i * 4 + 1] = (uint8_t)(c->h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(c->h[i] >> 8); out[i * 4 + 3] = (uint8_t)c->h[i];
    }
}

/* ---------------------------------------------------------------- SHA-256 */

static const uint32_t K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static void sha256_block(uint32_t h[8], const uint8_t *p)
{
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    memcpy(v, h, sizeof(v));
    for (int i = 0; i < 64; i++) {
        uint32_t s1 = ROR(v[4], 6) ^ ROR(v[4], 11) ^ ROR(v[4], 25);
        uint32_t ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
        uint32_t t1 = v[7] + s1 + ch + K256[i] + w[i];
        uint32_t s0 = ROR(v[0], 2) ^ ROR(v[0], 13) ^ ROR(v[0], 22);
        uint32_t mj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
        uint32_t t2 = s0 + mj;
        v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + t1; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
}

void sha256_init(sha256_t *c)
{
    static const uint32_t i[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    memcpy(c->h, i, sizeof(i));
    c->len = 0;
    c->n = 0;
}

void sha256_update(sha256_t *c, const void *data, size_t n)
{
    const uint8_t *p = data;
    c->len += n;
    if (c->n) {
        size_t k = 64 - c->n < n ? 64 - c->n : n;
        memcpy(c->buf + c->n, p, k);
        c->n += k; p += k; n -= k;
        if (c->n < 64) return;
        sha256_block(c->h, c->buf);
        c->n = 0;
    }
    for (; n >= 64; p += 64, n -= 64) sha256_block(c->h, p);
    memcpy(c->buf, p, n);
    c->n = n;
}

void sha256_final(sha256_t *c, uint8_t out[32])
{
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80, z = 0, l[8];
    sha256_update(c, &pad, 1);
    while (c->n != 56) sha256_update(c, &z, 1);
    for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha256_update(c, l, 8);
    for (int i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)(c->h[i] >> 24); out[i * 4 + 1] = (uint8_t)(c->h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(c->h[i] >> 8); out[i * 4 + 3] = (uint8_t)c->h[i];
    }
}

/* ---------------------------------------------------------------- HMAC and PBKDF2 */

typedef struct { sha256_t in, out; } hmac_t;

static void hmac_init(hmac_t *h, const uint8_t *key, size_t klen)
{
    uint8_t k[64] = { 0 }, pad[64];
    if (klen > 64) {
        sha256_t c;
        sha256_init(&c);
        sha256_update(&c, key, klen);
        sha256_final(&c, k);
    } else {
        memcpy(k, key, klen);
    }
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    sha256_init(&h->in);
    sha256_update(&h->in, pad, 64);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    sha256_init(&h->out);
    sha256_update(&h->out, pad, 64);
}

static void hmac_run(const hmac_t *h, const uint8_t *data, size_t n, uint8_t out[32])
{
    sha256_t a = h->in, b = h->out;
    uint8_t inner[32];
    sha256_update(&a, data, n);
    sha256_final(&a, inner);
    sha256_update(&b, inner, 32);
    sha256_final(&b, out);
}

void hmac_sha256(const uint8_t *key, size_t klen, const uint8_t *data, size_t n, uint8_t out[32])
{
    hmac_t h;
    hmac_init(&h, key, klen);
    hmac_run(&h, data, n, out);
}

void pbkdf2_sha256_multi(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint32_t iter, uint32_t x1, uint32_t x2,
                         uint8_t v0[32], uint8_t v1[32], uint8_t v2[32])
{
    hmac_t h;
    uint8_t first[64 + 4], u[32], t[32];
    size_t sl = slen > 64 ? 64 : slen;
    hmac_init(&h, pw, pwlen);
    memcpy(first, salt, sl);
    first[sl] = first[sl + 1] = first[sl + 2] = 0;
    first[sl + 3] = 1;
    hmac_run(&h, first, sl + 4, u);
    memcpy(t, u, 32);
    uint32_t total = iter + x1 + x2;
    for (uint32_t i = 1; i <= total; i++) {
        if (i > 1) {
            hmac_run(&h, u, 32, u);
            for (int k = 0; k < 32; k++) t[k] ^= u[k];
        }
        if (i == iter && v0) memcpy(v0, t, 32);
        if (i == iter + x1 && v1) memcpy(v1, t, 32);
        if (i == total && v2) memcpy(v2, t, 32);
    }
}

void pbkdf2_sha256(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint32_t iter, uint8_t *out, size_t outlen)
{
    hmac_t h;
    uint8_t first[64 + 4], u[32], t[32];
    size_t sl = slen > 64 ? 64 : slen;
    hmac_init(&h, pw, pwlen);
    for (uint32_t blk = 1; outlen; blk++) {
        memcpy(first, salt, sl);
        first[sl] = (uint8_t)(blk >> 24); first[sl + 1] = (uint8_t)(blk >> 16); first[sl + 2] = (uint8_t)(blk >> 8); first[sl + 3] = (uint8_t)blk;
        hmac_run(&h, first, sl + 4, u);
        memcpy(t, u, 32);
        for (uint32_t i = 1; i < iter; i++) {
            hmac_run(&h, u, 32, u);
            for (int k = 0; k < 32; k++) t[k] ^= u[k];
        }
        size_t k = outlen < 32 ? outlen : 32;
        memcpy(out, t, k);
        out += k;
        outlen -= k;
    }
}

/* ---------------------------------------------------------------- AES (decryption only) */

static uint8_t g_sbox[256], g_isbox[256];
static uint32_t g_td[4][256];
static int g_aes_ready;

static uint8_t xtime(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }
static uint8_t gmul(uint8_t a, uint8_t b)
{
    uint8_t r = 0;
    while (b) {
        if (b & 1) r ^= a;
        a = xtime(a);
        b >>= 1;
    }
    return r;
}

static void aes_tables(void)
{
    if (g_aes_ready) return;
    uint8_t p = 1, q = 1;
    do { /* multiplicative inverse by walking the field, the usual way */
        p = (uint8_t)(p ^ (p << 1) ^ ((p & 0x80) ? 0x1b : 0));
        q ^= (uint8_t)(q << 1);
        q ^= (uint8_t)(q << 2);
        q ^= (uint8_t)(q << 4);
        if (q & 0x80) q ^= 0x09;
        uint8_t x = (uint8_t)(q ^ (uint8_t)((q << 1) | (q >> 7)) ^ (uint8_t)((q << 2) | (q >> 6)) ^ (uint8_t)((q << 3) | (q >> 5)) ^ (uint8_t)((q << 4) | (q >> 4)));
        g_sbox[p] = (uint8_t)(x ^ 0x63);
    } while (p != 1);
    g_sbox[0] = 0x63;
    for (int i = 0; i < 256; i++) g_isbox[g_sbox[i]] = (uint8_t)i;
    for (int i = 0; i < 256; i++) {
        uint8_t s = g_isbox[i];
        uint32_t w = (uint32_t)gmul(s, 14) << 24 | (uint32_t)gmul(s, 9) << 16 | (uint32_t)gmul(s, 13) << 8 | gmul(s, 11);
        g_td[0][i] = w;
        g_td[1][i] = ROR(w, 8);
        g_td[2][i] = ROR(w, 16);
        g_td[3][i] = ROR(w, 24);
    }
    g_aes_ready = 1;
}

void aes_init_dec(aes_t *a, const uint8_t *key, int bits)
{
    uint32_t e[60];
    int nk = bits / 32, nr = nk + 6, total = 4 * (nr + 1);
    uint8_t rcon = 1;
    aes_tables();
    for (int i = 0; i < nk; i++) e[i] = (uint32_t)key[4 * i] << 24 | (uint32_t)key[4 * i + 1] << 16 | (uint32_t)key[4 * i + 2] << 8 | key[4 * i + 3];
    for (int i = nk; i < total; i++) {
        uint32_t t = e[i - 1];
        if (i % nk == 0) {
            t = ROL(t, 8);
            t = (uint32_t)g_sbox[t >> 24] << 24 | (uint32_t)g_sbox[(t >> 16) & 255] << 16 | (uint32_t)g_sbox[(t >> 8) & 255] << 8 | g_sbox[t & 255];
            t ^= (uint32_t)rcon << 24;
            rcon = xtime(rcon);
        } else if (nk > 6 && i % nk == 4) {
            t = (uint32_t)g_sbox[t >> 24] << 24 | (uint32_t)g_sbox[(t >> 16) & 255] << 16 | (uint32_t)g_sbox[(t >> 8) & 255] << 8 | g_sbox[t & 255];
        }
        e[i] = e[i - nk] ^ t;
    }
    a->rounds = nr;
    for (int r = 0; r <= nr; r++)
        for (int c = 0; c < 4; c++) {
            uint32_t w = e[(nr - r) * 4 + c];
            if (r > 0 && r < nr)
                w = g_td[0][g_sbox[w >> 24]] ^ g_td[1][g_sbox[(w >> 16) & 255]] ^ g_td[2][g_sbox[(w >> 8) & 255]] ^ g_td[3][g_sbox[w & 255]];
            a->rk[r * 4 + c] = w;
        }
}

static void aes_block_dec(const aes_t *a, const uint8_t *in, uint8_t *out)
{
    const uint32_t *rk = a->rk;
    uint32_t s0, s1, s2, s3, t0, t1, t2, t3;
    s0 = ((uint32_t)in[0] << 24 | (uint32_t)in[1] << 16 | (uint32_t)in[2] << 8 | in[3]) ^ rk[0];
    s1 = ((uint32_t)in[4] << 24 | (uint32_t)in[5] << 16 | (uint32_t)in[6] << 8 | in[7]) ^ rk[1];
    s2 = ((uint32_t)in[8] << 24 | (uint32_t)in[9] << 16 | (uint32_t)in[10] << 8 | in[11]) ^ rk[2];
    s3 = ((uint32_t)in[12] << 24 | (uint32_t)in[13] << 16 | (uint32_t)in[14] << 8 | in[15]) ^ rk[3];
    for (int r = 1; r < a->rounds; r++) {
        rk += 4;
        t0 = g_td[0][s0 >> 24] ^ g_td[1][(s3 >> 16) & 255] ^ g_td[2][(s2 >> 8) & 255] ^ g_td[3][s1 & 255] ^ rk[0];
        t1 = g_td[0][s1 >> 24] ^ g_td[1][(s0 >> 16) & 255] ^ g_td[2][(s3 >> 8) & 255] ^ g_td[3][s2 & 255] ^ rk[1];
        t2 = g_td[0][s2 >> 24] ^ g_td[1][(s1 >> 16) & 255] ^ g_td[2][(s0 >> 8) & 255] ^ g_td[3][s3 & 255] ^ rk[2];
        t3 = g_td[0][s3 >> 24] ^ g_td[1][(s2 >> 16) & 255] ^ g_td[2][(s1 >> 8) & 255] ^ g_td[3][s0 & 255] ^ rk[3];
        s0 = t0; s1 = t1; s2 = t2; s3 = t3;
    }
    rk += 4;
    t0 = ((uint32_t)g_isbox[s0 >> 24] << 24 | (uint32_t)g_isbox[(s3 >> 16) & 255] << 16 | (uint32_t)g_isbox[(s2 >> 8) & 255] << 8 | g_isbox[s1 & 255]) ^ rk[0];
    t1 = ((uint32_t)g_isbox[s1 >> 24] << 24 | (uint32_t)g_isbox[(s0 >> 16) & 255] << 16 | (uint32_t)g_isbox[(s3 >> 8) & 255] << 8 | g_isbox[s2 & 255]) ^ rk[1];
    t2 = ((uint32_t)g_isbox[s2 >> 24] << 24 | (uint32_t)g_isbox[(s1 >> 16) & 255] << 16 | (uint32_t)g_isbox[(s0 >> 8) & 255] << 8 | g_isbox[s3 & 255]) ^ rk[2];
    t3 = ((uint32_t)g_isbox[s3 >> 24] << 24 | (uint32_t)g_isbox[(s2 >> 16) & 255] << 16 | (uint32_t)g_isbox[(s1 >> 8) & 255] << 8 | g_isbox[s0 & 255]) ^ rk[3];
    uint32_t o[4] = { t0, t1, t2, t3 };
    for (int i = 0; i < 4; i++) {
        out[i * 4] = (uint8_t)(o[i] >> 24); out[i * 4 + 1] = (uint8_t)(o[i] >> 16); out[i * 4 + 2] = (uint8_t)(o[i] >> 8); out[i * 4 + 3] = (uint8_t)o[i];
    }
}

void aes_cbc_decrypt(const aes_t *a, uint8_t iv[16], const uint8_t *in, uint8_t *out, size_t n)
{
    uint8_t prev[16], cur[16];
    memcpy(prev, iv, 16);
    for (size_t off = 0; off + 16 <= n; off += 16) {
        memcpy(cur, in + off, 16); /* in and out may be the same buffer */
        aes_block_dec(a, cur, out + off);
        for (int i = 0; i < 16; i++) out[off + i] ^= prev[i];
        memcpy(prev, cur, 16);
    }
    memcpy(iv, prev, 16);
}

/* ---------------------------------------------------------------- CRCs */

static uint32_t g_c32[256];
static uint64_t g_c64[256];
static int g_crc_ready;

static void crc_tables(void)
{
    if (g_crc_ready) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        uint64_t d = i;
        for (int k = 0; k < 8; k++) {
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            d = (d & 1) ? 0xC96C5795D7870F42ULL ^ (d >> 1) : d >> 1;
        }
        g_c32[i] = c;
        g_c64[i] = d;
    }
    g_crc_ready = 1;
}

uint32_t crc32_update(uint32_t crc, const uint8_t *p, size_t n)
{
    crc_tables();
    crc = ~crc;
    while (n--) crc = g_c32[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

uint64_t crc64_update(uint64_t crc, const uint8_t *p, size_t n)
{
    crc_tables();
    crc = ~crc;
    while (n--) crc = g_c64[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

/* ---------------------------------------------------------------- AES encryption (128 bit), GCM */

static void aes_enc_block(const uint32_t *ek, int rounds, const uint8_t *in, uint8_t *out)
{
    uint8_t st[16];
    for (int i = 0; i < 16; i++) st[i] = in[i] ^ (uint8_t)(ek[i / 4] >> (24 - 8 * (i % 4)));
    for (int r = 1; r <= rounds; r++) {
        uint8_t t[16];
        for (int i = 0; i < 16; i++) t[i] = g_sbox[st[i]];
        /* shift rows */
        uint8_t u[16];
        for (int c = 0; c < 4; c++)
            for (int rr = 0; rr < 4; rr++) u[c * 4 + rr] = t[((c + rr) % 4) * 4 + rr];
        if (r < rounds) {
            for (int c = 0; c < 4; c++) {
                uint8_t *p = u + c * 4, a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
                p[0] = (uint8_t)(xtime(a0) ^ (xtime(a1) ^ a1) ^ a2 ^ a3);
                p[1] = (uint8_t)(a0 ^ xtime(a1) ^ (xtime(a2) ^ a2) ^ a3);
                p[2] = (uint8_t)(a0 ^ a1 ^ xtime(a2) ^ (xtime(a3) ^ a3));
                p[3] = (uint8_t)((xtime(a0) ^ a0) ^ a1 ^ a2 ^ xtime(a3));
            }
        }
        for (int i = 0; i < 16; i++) st[i] = u[i] ^ (uint8_t)(ek[r * 4 + i / 4] >> (24 - 8 * (i % 4)));
    }
    memcpy(out, st, 16);
}

static void aes_enc_keys(uint32_t *e, const uint8_t *key)
{
    uint8_t rcon = 1;
    aes_tables();
    for (int i = 0; i < 4; i++) e[i] = (uint32_t)key[4 * i] << 24 | (uint32_t)key[4 * i + 1] << 16 | (uint32_t)key[4 * i + 2] << 8 | key[4 * i + 3];
    for (int i = 4; i < 44; i++) {
        uint32_t t = e[i - 1];
        if (i % 4 == 0) {
            t = ROL(t, 8);
            t = (uint32_t)g_sbox[t >> 24] << 24 | (uint32_t)g_sbox[(t >> 16) & 255] << 16 | (uint32_t)g_sbox[(t >> 8) & 255] << 8 | g_sbox[t & 255];
            t ^= (uint32_t)rcon << 24;
            rcon = xtime(rcon);
        }
        e[i] = e[i - 4] ^ t;
    }
}

static uint64_t be64(const uint8_t *p)
{
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v = v << 8 | p[i];
    return v;
}

static void put64(uint8_t *p, uint64_t v)
{
    for (int i = 7; i >= 0; i--) {
        p[i] = (uint8_t)v;
        v >>= 8;
    }
}

/* T-tables for AES encryption, 32 bits a step: some 5 times the speed of the byte steps above, for MEGA's
 * whole files (the TLS records keep the plain version). Filled once; the same values whoever fills them. */
static uint32_t g_te[4][256];
static int g_te_ready;

static void te_init(void)
{
    if (__atomic_load_n(&g_te_ready, __ATOMIC_ACQUIRE)) return;
    aes_tables();
    for (int i = 0; i < 256; i++) {
        uint8_t s1 = g_sbox[i], s2 = xtime(s1), s3 = (uint8_t)(s2 ^ s1);
        uint32_t w = (uint32_t)s2 << 24 | (uint32_t)s1 << 16 | (uint32_t)s1 << 8 | s3;
        g_te[0][i] = w;
        g_te[1][i] = w >> 8 | w << 24;
        g_te[2][i] = w >> 16 | w << 16;
        g_te[3][i] = w >> 24 | w << 8;
    }
    __atomic_store_n(&g_te_ready, 1, __ATOMIC_RELEASE);
}

static void aes_enc_fast(const uint32_t *rk, const uint8_t *in, uint8_t *out)
{
    uint32_t s0 = (uint32_t)in[0] << 24 | (uint32_t)in[1] << 16 | (uint32_t)in[2] << 8 | in[3];
    uint32_t s1 = (uint32_t)in[4] << 24 | (uint32_t)in[5] << 16 | (uint32_t)in[6] << 8 | in[7];
    uint32_t s2 = (uint32_t)in[8] << 24 | (uint32_t)in[9] << 16 | (uint32_t)in[10] << 8 | in[11];
    uint32_t s3 = (uint32_t)in[12] << 24 | (uint32_t)in[13] << 16 | (uint32_t)in[14] << 8 | in[15];
    s0 ^= rk[0];
    s1 ^= rk[1];
    s2 ^= rk[2];
    s3 ^= rk[3];
    for (int r = 1; r < 10; r++) {
        const uint32_t *k = rk + 4 * r;
        uint32_t t0 = g_te[0][s0 >> 24] ^ g_te[1][(s1 >> 16) & 255] ^ g_te[2][(s2 >> 8) & 255] ^ g_te[3][s3 & 255] ^ k[0];
        uint32_t t1 = g_te[0][s1 >> 24] ^ g_te[1][(s2 >> 16) & 255] ^ g_te[2][(s3 >> 8) & 255] ^ g_te[3][s0 & 255] ^ k[1];
        uint32_t t2 = g_te[0][s2 >> 24] ^ g_te[1][(s3 >> 16) & 255] ^ g_te[2][(s0 >> 8) & 255] ^ g_te[3][s1 & 255] ^ k[2];
        uint32_t t3 = g_te[0][s3 >> 24] ^ g_te[1][(s0 >> 16) & 255] ^ g_te[2][(s1 >> 8) & 255] ^ g_te[3][s2 & 255] ^ k[3];
        s0 = t0;
        s1 = t1;
        s2 = t2;
        s3 = t3;
    }
    const uint32_t *k = rk + 40;
    uint32_t o[4];
    o[0] = ((uint32_t)g_sbox[s0 >> 24] << 24 | (uint32_t)g_sbox[(s1 >> 16) & 255] << 16 | (uint32_t)g_sbox[(s2 >> 8) & 255] << 8 | g_sbox[s3 & 255]) ^ k[0];
    o[1] = ((uint32_t)g_sbox[s1 >> 24] << 24 | (uint32_t)g_sbox[(s2 >> 16) & 255] << 16 | (uint32_t)g_sbox[(s3 >> 8) & 255] << 8 | g_sbox[s0 & 255]) ^ k[1];
    o[2] = ((uint32_t)g_sbox[s2 >> 24] << 24 | (uint32_t)g_sbox[(s3 >> 16) & 255] << 16 | (uint32_t)g_sbox[(s0 >> 8) & 255] << 8 | g_sbox[s1 & 255]) ^ k[2];
    o[3] = ((uint32_t)g_sbox[s3 >> 24] << 24 | (uint32_t)g_sbox[(s0 >> 16) & 255] << 16 | (uint32_t)g_sbox[(s1 >> 8) & 255] << 8 | g_sbox[s2 & 255]) ^ k[3];
    for (int i = 0; i < 4; i++) {
        out[4 * i] = (uint8_t)(o[i] >> 24);
        out[4 * i + 1] = (uint8_t)(o[i] >> 16);
        out[4 * i + 2] = (uint8_t)(o[i] >> 8);
        out[4 * i + 3] = (uint8_t)o[i];
    }
}

void aes_ctr_init(aes_t *a, const uint8_t key[16])
{
    te_init();
    aes_enc_keys(a->rk, key);
    a->rounds = 10;
}

void aes_ctr_xor(const aes_t *a, const uint8_t nonce[8], uint64_t pos, uint8_t *buf, size_t n)
{
    uint8_t ctr[16], ks[16];
    memcpy(ctr, nonce, 8);
    uint64_t blk = pos / 16;
    size_t off = (size_t)(pos % 16), i = 0;
    while (i < n) {
        for (int b = 0; b < 8; b++) ctr[8 + b] = (uint8_t)(blk >> (56 - 8 * b));
        aes_enc_fast(a->rk, ctr, ks);
        for (; off < 16 && i < n; off++, i++) buf[i] ^= ks[off];
        off = 0;
        blk++;
    }
}

static void gcm_init_hw(gcm_t *g);

static void gcm_init_sw(gcm_t *g, const uint8_t key[16])
{
    uint8_t h[16] = { 0 };
    te_init(); /* the T-tables gcm_core uses (0.16.34) */
    aes_enc_keys(g->k.rk, key);
    g->k.rounds = 10;
    aes_enc_block(g->k.rk, 10, h, h);
    uint64_t vh = be64(h), vl = be64(h + 8);
    g->hl[8] = vl;
    g->hh[8] = vh;
    g->hh[0] = g->hl[0] = 0;
    for (int i = 4; i > 0; i >>= 1) {
        uint32_t t = (uint32_t)(vl & 1) * 0xe1000000u;
        vl = (vh << 63) | (vl >> 1);
        vh = (vh >> 1) ^ ((uint64_t)t << 32);
        g->hl[i] = vl;
        g->hh[i] = vh;
    }
    for (int i = 2; i <= 8; i *= 2) {
        uint64_t *hil = g->hl + i, *hih = g->hh + i;
        vh = *hih;
        vl = *hil;
        for (int j = 1; j < i; j++) {
            hih[j] = vh ^ g->hh[j];
            hil[j] = vl ^ g->hl[j];
        }
    }
    g->hw = 0;
}

void gcm_init(gcm_t *g, const uint8_t key[16])
{
    gcm_init_sw(g, key);
    if (crypt_hw_active()) gcm_init_hw(g);
}

static void gcm_mult(const gcm_t *g, uint8_t x[16])
{
    static const uint64_t last4[16] = { 0x0000, 0x1c20, 0x3840, 0x2460, 0x7080, 0x6ca0, 0x48c0, 0x54e0, 0xe100, 0xfd20, 0xd940, 0xc560, 0x9180, 0x8da0, 0xa9c0, 0xb5e0 };
    int lo = x[15] & 0xf;
    uint64_t zh = g->hh[lo], zl = g->hl[lo];
    for (int i = 15; i >= 0; i--) {
        lo = x[i] & 0xf;
        int hi = (x[i] >> 4) & 0xf;
        if (i != 15) {
            int rem = (int)(zl & 0xf);
            zl = (zh << 60) | (zl >> 4);
            zh >>= 4;
            zh ^= last4[rem] << 48;
            zh ^= g->hh[lo];
            zl ^= g->hl[lo];
        }
        int rem = (int)(zl & 0xf);
        zl = (zh << 60) | (zl >> 4);
        zh >>= 4;
        zh ^= last4[rem] << 48;
        zh ^= g->hh[hi];
        zl ^= g->hl[hi];
    }
    put64(x, zh);
    put64(x + 8, zl);
}

static void ghash(const gcm_t *g, uint8_t y[16], const uint8_t *d, size_t n)
{
    while (n) {
        size_t k = n < 16 ? n : 16;
        for (size_t i = 0; i < k; i++) y[i] ^= d[i];
        gcm_mult(g, y);
        d += k;
        n -= k;
    }
}

static void gcm_core_hw(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, int decrypt, uint8_t tag[16]);
static void gcm_core_sw(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, int decrypt, uint8_t tag[16])
{
    uint8_t y[16] = { 0 }, cb[16], ks[16], j0[16];
    uint8_t lens[16];
    memcpy(cb, nonce, 12);
    cb[12] = cb[13] = cb[14] = 0;
    cb[15] = 1;
    memcpy(j0, cb, 16);
    ghash(g, y, aad, aadn);
    if (decrypt) ghash(g, y, in, n);
    for (size_t off = 0; off < n; off += 16) {
        for (int i = 15; i >= 12; i--)
            if (++cb[i]) break;
        aes_enc_fast(g->k.rk, cb, ks); /* 0.16.34: T-tables -- byte steps capped HTTPS at ~19 MB/s on the PS4 */
        size_t k = n - off < 16 ? n - off : 16;
        for (size_t i = 0; i < k; i++) out[off + i] = in[off + i] ^ ks[i];
    }
    if (!decrypt) ghash(g, y, out, n);
    put64(lens, (uint64_t)aadn * 8);
    put64(lens + 8, (uint64_t)n * 8);
    ghash(g, y, lens, 16);
    aes_enc_block(g->k.rk, 10, j0, ks);
    for (int i = 0; i < 16; i++) tag[i] = y[i] ^ ks[i];
}

static void gcm_core(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, int decrypt, uint8_t tag[16])
{
    if (g->hw)
        gcm_core_hw(g, nonce, aad, aadn, in, out, n, decrypt, tag);
    else
        gcm_core_sw(g, nonce, aad, aadn, in, out, n, decrypt, tag);
}

void gcm_encrypt(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, uint8_t tag[16])
{
    gcm_core(g, nonce, aad, aadn, in, out, n, 0, tag);
}

/* 0.16.54: how much time the HTTPS decryption takes, for the CPU line of each download (Issue #2: games
 * slowed down while downloading). Wall time of a pure computation, so close to its CPU time. */
static uint64_t g_gcm_ns, g_gcm_bytes;

static uint64_t mono_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

/* the calling thread's CPU time: the wall time also counted the time the thread waited for a core while 32 others
 * ran (the first measurement said 254% of one core). The wall time when the clock is not there. */
static uint64_t cpu_ns(void)
{
    struct timespec t;
#ifdef CLOCK_THREAD_CPUTIME_ID
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) == 0) return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
#endif
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

void gcm_stats(uint64_t *ns, uint64_t *bytes)
{
    *ns = __atomic_load_n(&g_gcm_ns, __ATOMIC_RELAXED);
    *bytes = __atomic_load_n(&g_gcm_bytes, __ATOMIC_RELAXED);
}

int gcm_decrypt(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, const uint8_t tag[16])
{
    uint8_t t[16];
    int diff = 0;
    uint64_t t0 = cpu_ns();
    gcm_core(g, nonce, aad, aadn, in, out, n, 1, t);
    __atomic_add_fetch(&g_gcm_ns, cpu_ns() - t0, __ATOMIC_RELAXED);
    __atomic_add_fetch(&g_gcm_bytes, (uint64_t)n, __ATOMIC_RELAXED);
    for (int i = 0; i < 16; i++) diff |= t[i] ^ tag[i];
    return diff == 0;
}

/* ---------------------------------------------------------------- X25519 (after TweetNaCl) */

typedef int64_t gf[16];

static void car25519(gf o)
{
    for (int i = 0; i < 16; i++) {
        o[i] += (int64_t)1 << 16;
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c * 65536;
    }
}

static void sel25519(gf p, gf q, int64_t b)
{
    int64_t c = ~(b - 1);
    for (int i = 0; i < 16; i++) {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

static void pack25519(uint8_t *o, const gf n)
{
    gf m, t;
    for (int i = 0; i < 16; i++) t[i] = n[i];
    car25519(t);
    car25519(t);
    car25519(t);
    for (int j = 0; j < 2; j++) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; i++) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int64_t b = (m[15] >> 16) & 1;
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for (int i = 0; i < 16; i++) {
        o[2 * i] = (uint8_t)(t[i] & 0xff);
        o[2 * i + 1] = (uint8_t)(t[i] >> 8);
    }
}

static void unpack25519(gf o, const uint8_t *n)
{
    for (int i = 0; i < 16; i++) o[i] = n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
    o[15] &= 0x7fff;
}

static void fA(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] + b[i]; }
static void fZ(gf o, const gf a, const gf b) { for (int i = 0; i < 16; i++) o[i] = a[i] - b[i]; }
static void fM(gf o, const gf a, const gf b)
{
    int64_t t[31] = { 0 };
    for (int i = 0; i < 16; i++)
        for (int j = 0; j < 16; j++) t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; i++) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; i++) o[i] = t[i];
    car25519(o);
    car25519(o);
}
static void fS(gf o, const gf a) { fM(o, a, a); }

static void inv25519(gf o, const gf i)
{
    gf c;
    for (int a = 0; a < 16; a++) c[a] = i[a];
    for (int a = 253; a >= 0; a--) {
        fS(c, c);
        if (a != 2 && a != 4) fM(c, c, i);
    }
    for (int a = 0; a < 16; a++) o[a] = c[a];
}

void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32])
{
    static const gf k121665 = { 0xDB41, 1 };
    uint8_t z[32];
    int64_t r;
    gf x, a, b, c, d, e, f, x32, x16;
    memcpy(z, scalar, 32);
    z[31] = (uint8_t)((scalar[31] & 127) | 64);
    z[0] &= 248;
    unpack25519(x, point);
    for (int i = 0; i < 16; i++) {
        b[i] = x[i];
        d[i] = a[i] = c[i] = 0;
    }
    a[0] = d[0] = 1;
    for (int i = 254; i >= 0; i--) {
        r = (z[i >> 3] >> (i & 7)) & 1;
        sel25519(a, b, r);
        sel25519(c, d, r);
        fA(e, a, c);
        fZ(a, a, c);
        fA(c, b, d);
        fZ(b, b, d);
        fS(d, e);
        fS(f, a);
        fM(a, c, a);
        fM(c, b, e);
        fA(e, a, c);
        fZ(a, a, c);
        fS(b, a);
        fZ(c, d, f);
        fM(a, c, k121665);
        fA(a, a, d);
        fM(c, c, a);
        fM(a, d, f);
        fM(d, b, x);
        fS(b, e);
        sel25519(a, b, r);
        sel25519(c, d, r);
    }
    inv25519(x32, c);
    fM(x16, a, x32);
    pack25519(out, x16);
}

void x25519_base(uint8_t out[32], const uint8_t scalar[32])
{
    uint8_t nine[32] = { 9 };
    x25519(out, scalar, nine);
}


/* ---- SHA-512 and SHA-384 (for the certificates' signatures) */
static const uint64_t K512[80] = {
    0x428a2f98d728ae22ULL,
    0x7137449123ef65cdULL,
    0xb5c0fbcfec4d3b2fULL,
    0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL,
    0x59f111f1b605d019ULL,
    0x923f82a4af194f9bULL,
    0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL,
    0x12835b0145706fbeULL,
    0x243185be4ee4b28cULL,
    0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL,
    0x80deb1fe3b1696b1ULL,
    0x9bdc06a725c71235ULL,
    0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL,
    0xefbe4786384f25e3ULL,
    0x0fc19dc68b8cd5b5ULL,
    0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL,
    0x4a7484aa6ea6e483ULL,
    0x5cb0a9dcbd41fbd4ULL,
    0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL,
    0xa831c66d2db43210ULL,
    0xb00327c898fb213fULL,
    0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL,
    0xd5a79147930aa725ULL,
    0x06ca6351e003826fULL,
    0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL,
    0x2e1b21385c26c926ULL,
    0x4d2c6dfc5ac42aedULL,
    0x53380d139d95b3dfULL,
    0x650a73548baf63deULL,
    0x766a0abb3c77b2a8ULL,
    0x81c2c92e47edaee6ULL,
    0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL,
    0xa81a664bbc423001ULL,
    0xc24b8b70d0f89791ULL,
    0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL,
    0xd69906245565a910ULL,
    0xf40e35855771202aULL,
    0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL,
    0x1e376c085141ab53ULL,
    0x2748774cdf8eeb99ULL,
    0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL,
    0x4ed8aa4ae3418acbULL,
    0x5b9cca4f7763e373ULL,
    0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL,
    0x78a5636f43172f60ULL,
    0x84c87814a1f0ab72ULL,
    0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL,
    0xa4506cebde82bde9ULL,
    0xbef9a3f7b2c67915ULL,
    0xc67178f2e372532bULL,
    0xca273eceea26619cULL,
    0xd186b8c721c0c207ULL,
    0xeada7dd6cde0eb1eULL,
    0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL,
    0x0a637dc5a2c898a6ULL,
    0x113f9804bef90daeULL,
    0x1b710b35131c471bULL,
    0x28db77f523047d84ULL,
    0x32caab7b40c72493ULL,
    0x3c9ebe0a15c9bebcULL,
    0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL,
    0x597f299cfc657e2aULL,
    0x5fcb6fab3ad6faecULL,
    0x6c44198c4a475817ULL
};
static const uint64_t H512_INIT[8] = {
    0x6a09e667f3bcc908ULL,
    0xbb67ae8584caa73bULL,
    0x3c6ef372fe94f82bULL,
    0xa54ff53a5f1d36f1ULL,
    0x510e527fade682d1ULL,
    0x9b05688c2b3e6c1fULL,
    0x1f83d9abfb41bd6bULL,
    0x5be0cd19137e2179ULL
};
static const uint64_t H384_INIT[8] = {
    0xcbbb9d5dc1059ed8ULL,
    0x629a292a367cd507ULL,
    0x9159015a3070dd17ULL,
    0x152fecd8f70e5939ULL,
    0x67332667ffc00b31ULL,
    0x8eb44a8768581511ULL,
    0xdb0c2e0d64f98fa7ULL,
    0x47b5481dbefa4fa4ULL
};

#define ROR64(x, n) (((x) >> (n)) | ((x) << (64 - (n))))

static void sha512_block(uint64_t h[8], const uint8_t *p)
{
    uint64_t w[80], v[8];
    for (int i = 0; i < 16; i++) {
        w[i] = 0;
        for (int k = 0; k < 8; k++) w[i] = w[i] << 8 | p[i * 8 + k];
    }
    for (int i = 16; i < 80; i++) {
        uint64_t s0 = ROR64(w[i - 15], 1) ^ ROR64(w[i - 15], 8) ^ (w[i - 15] >> 7);
        uint64_t s1 = ROR64(w[i - 2], 19) ^ ROR64(w[i - 2], 61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    memcpy(v, h, sizeof(v));
    for (int i = 0; i < 80; i++) {
        uint64_t s1 = ROR64(v[4], 14) ^ ROR64(v[4], 18) ^ ROR64(v[4], 41);
        uint64_t ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
        uint64_t t1 = v[7] + s1 + ch + K512[i] + w[i];
        uint64_t s0 = ROR64(v[0], 28) ^ ROR64(v[0], 34) ^ ROR64(v[0], 39);
        uint64_t mj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
        uint64_t t2 = s0 + mj;
        v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + t1; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
}

void sha512_init(sha512_t *c)
{
    memcpy(c->h, H512_INIT, sizeof(c->h));
    c->len = 0;
    c->n = 0;
    c->is384 = 0;
}

void sha384_init(sha512_t *c)
{
    memcpy(c->h, H384_INIT, sizeof(c->h));
    c->len = 0;
    c->n = 0;
    c->is384 = 1;
}

void sha512_update(sha512_t *c, const void *data, size_t n)
{
    const uint8_t *p = data;
    c->len += n;
    if (c->n) {
        size_t k = 128 - c->n < n ? 128 - c->n : n;
        memcpy(c->buf + c->n, p, k);
        c->n += k; p += k; n -= k;
        if (c->n < 128) return;
        sha512_block(c->h, c->buf);
        c->n = 0;
    }
    for (; n >= 128; p += 128, n -= 128) sha512_block(c->h, p);
    memcpy(c->buf, p, n);
    c->n = n;
}

void sha512_final(sha512_t *c, uint8_t *out)
{
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80, z = 0, l[16] = { 0 };
    sha512_update(c, &pad, 1);
    while (c->n != 112) sha512_update(c, &z, 1);
    for (int i = 0; i < 8; i++) l[8 + i] = (uint8_t)(bits >> (56 - 8 * i));
    sha512_update(c, l, 16);
    int words = c->is384 ? 6 : 8;
    for (int i = 0; i < words; i++)
        for (int k = 0; k < 8; k++) out[i * 8 + k] = (uint8_t)(c->h[i] >> (56 - 8 * k));
}

/* ---------------------------------------------------------------- the CPU's own AES and carry-less multiply (0.16.54)
 * The PS4's Jaguar cores have AES-NI and PCLMULQDQ, which would make the HTTPS decryption several times lighter. Before
 * using them: does this console let a payload run them, do they give the right answer, and how fast are they? Only
 * measured and written to the log here -- nothing uses them yet. */
#if defined(__x86_64__)
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>

static sigjmp_buf g_hw_jmp;
static void hw_sigill(int s)
{
    (void)s;
    siglongjmp(g_hw_jmp, 1);
}

static void hw_cpuid(uint32_t leaf, uint32_t r[4])
{
    __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(0));
}

/* n (> 0) blocks, AES-128 with AES-NI; k = the 11 round keys as bytes */
static void hw_aes_blocks(const uint8_t *k, const uint8_t *in, uint8_t *out, size_t n)
{
    __asm__ volatile("movdqu 0(%[k]), %%xmm1\n\t movdqu 16(%[k]), %%xmm2\n\t movdqu 32(%[k]), %%xmm3\n\t"
                     "movdqu 48(%[k]), %%xmm4\n\t movdqu 64(%[k]), %%xmm5\n\t movdqu 80(%[k]), %%xmm6\n\t"
                     "movdqu 96(%[k]), %%xmm7\n\t movdqu 112(%[k]), %%xmm8\n\t movdqu 128(%[k]), %%xmm9\n\t"
                     "movdqu 144(%[k]), %%xmm10\n\t movdqu 160(%[k]), %%xmm11\n"
                     "1:\n\t movdqu (%[in]), %%xmm0\n\t pxor %%xmm1, %%xmm0\n\t"
                     "aesenc %%xmm2, %%xmm0\n\t aesenc %%xmm3, %%xmm0\n\t aesenc %%xmm4, %%xmm0\n\t aesenc %%xmm5, %%xmm0\n\t"
                     "aesenc %%xmm6, %%xmm0\n\t aesenc %%xmm7, %%xmm0\n\t aesenc %%xmm8, %%xmm0\n\t aesenc %%xmm9, %%xmm0\n\t"
                     "aesenc %%xmm10, %%xmm0\n\t aesenclast %%xmm11, %%xmm0\n\t movdqu %%xmm0, (%[out])\n\t"
                     "add $16, %[in]\n\t add $16, %[out]\n\t dec %[n]\n\t jnz 1b\n"
                     : [in] "+r"(in), [out] "+r"(out), [n] "+r"(n)
                     : [k] "r"(k)
                     : "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "memory", "cc");
}

/* n carry-less multiplies in a row (each on the last one's result), the low 64 bits of the last one */
static uint64_t hw_clmul_chain(uint64_t a, uint64_t b, long n)
{
    uint64_t r;
    __asm__ volatile("movq %[a], %%xmm0\n\t movq %[b], %%xmm1\n"
                     "1:\n\t pclmulqdq $0x00, %%xmm1, %%xmm0\n\t dec %[n]\n\t jnz 1b\n\t movq %%xmm0, %[r]\n"
                     : [r] "=r"(r), [n] "+r"(n)
                     : [a] "r"(a), [b] "r"(b)
                     : "xmm0", "xmm1", "cc");
    return r;
}

void crypt_hw_report(char *out, size_t n)
{
    uint32_t r[4], vendor[4];
    hw_cpuid(0, vendor);
    char vname[13];
    memcpy(vname, &vendor[1], 4);
    memcpy(vname + 4, &vendor[3], 4);
    memcpy(vname + 8, &vendor[2], 4);
    vname[12] = 0;
    hw_cpuid(1, r);
    int aes = (r[2] >> 25) & 1, clmul = (r[2] >> 1) & 1, ssse3 = (r[2] >> 9) & 1, sse41 = (r[2] >> 19) & 1, avx = (r[2] >> 28) & 1;
    unsigned fam = ((r[0] >> 8) & 15) + ((r[0] >> 20) & 255), model = ((r[0] >> 4) & 15) | ((r[0] >> 12) & 0xf0);
    volatile int k = snprintf(out, n, "cpu %s family 0x%x model 0x%x: AES-NI %s, PCLMUL %s, SSSE3 %s, SSE4.1 %s, AVX %s", vname, fam, model,
                     aes ? "yes" : "no", clmul ? "yes" : "no", ssse3 ? "yes" : "no", sse41 ? "yes" : "no", avx ? "yes" : "no");
    if (k < 0 || (size_t)k >= n) return;

    /* the FIPS-197 example, against this file's own AES */
    static const uint8_t key[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    static const uint8_t pt[16] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff };
    static const uint8_t ct[16] = { 0x69, 0xc4, 0xe0, 0xd8, 0x6a, 0x7b, 0x04, 0x30, 0xd8, 0xcd, 0xb7, 0x80, 0x70, 0xb4, 0xc5, 0x5a };
    uint32_t ek[44];
    uint8_t kb[176], got[16];
    te_init();
    aes_enc_keys(ek, key);
    for (int i = 0; i < 176; i++) kb[i] = (uint8_t)(ek[i / 4] >> (24 - 8 * (i % 4)));
    enum { BLOCKS = 524288 }; /* 8 MB */
    static uint8_t buf[16 * 4096];
    struct sigaction sa, old;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = hw_sigill;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGILL, &sa, &old);

    if (aes) {
        if (sigsetjmp(g_hw_jmp, 1) == 0) {
            hw_aes_blocks(kb, pt, got, 1);
            int ok = !memcmp(got, ct, 16);
            uint64_t t0 = mono_ns();
            for (int i = 0; i < BLOCKS / 4096; i++) hw_aes_blocks(kb, buf, buf, 4096);
            uint64_t t1 = mono_ns();
            k += snprintf(out + k, n - (size_t)k, "; AES-NI runs, FIPS-197 %s, %.0f MB/s", ok ? "ok" : "WRONG",
                          8.0 / ((double)(t1 - t0) / 1e9));
        } else {
            k += snprintf(out + k, n - (size_t)k, "; AES-NI refused (SIGILL)");
        }
    }
    if (clmul && (size_t)k < n) {
        if (sigsetjmp(g_hw_jmp, 1) == 0) {
            int ok = hw_clmul_chain(3, 3, 1) == 5; /* (x+1)^2 = x^2+1 */
            uint64_t t0 = mono_ns();
            hw_clmul_chain(0x87, 0x1b, 4000000);
            uint64_t t1 = mono_ns();
            k += snprintf(out + k, n - (size_t)k, "; PCLMUL runs, test %s, %.0f M/s in a chain", ok ? "ok" : "WRONG",
                          4.0 / ((double)(t1 - t0) / 1e9));
        } else {
            k += snprintf(out + k, n - (size_t)k, "; PCLMUL refused (SIGILL)");
        }
    }
    sigaction(SIGILL, &old, NULL);
    if ((size_t)k < n) { /* this file's AES now, for the comparison */
        uint64_t t0 = mono_ns();
        for (int i = 0; i < BLOCKS / 4; i++) aes_enc_fast(ek, buf + (i % 4096) * 16, buf + (i % 4096) * 16);
        uint64_t t1 = mono_ns();
        snprintf(out + k, n - (size_t)k, "; software AES %.0f MB/s", 2.0 / ((double)(t1 - t0) / 1e9));
    }
}

/* ---- GCM with AES-NI and PCLMULQDQ (0.16.54). On the PS4 Pro: AES-NI 1012 MB/s against 95 MB/s for the software
 * AES, and the GHASH of the software path was the slowest half of it. Same answer as gcm_core_sw, checked when the
 * program starts (hw_selftest) and by tests/test_gcm.c. GHASH as in Intel's white paper "Carry-Less Multiplication
 * and Its Usage for Computing the GCM Mode" (Gueron and Kounavis): the blocks byte-reversed, four at a time with
 * H^4..H^1 and one reduction. */
#include <emmintrin.h>
#include <tmmintrin.h>
#include <wmmintrin.h>
#include <pthread.h>

#define HWT __attribute__((target("aes,pclmul,ssse3,sse2")))

HWT static inline __m128i hw_bswap(__m128i x)
{
    return _mm_shuffle_epi8(x, _mm_set_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15));
}

/* a*b without the reduction: lo, hi of the 256-bit product */
HWT static inline void hw_clmul(__m128i a, __m128i b, __m128i *lo, __m128i *hi)
{
    __m128i t3 = _mm_clmulepi64_si128(a, b, 0x00), t6 = _mm_clmulepi64_si128(a, b, 0x11);
    __m128i t4 = _mm_xor_si128(_mm_shuffle_epi32(a, 78), a), t5 = _mm_xor_si128(_mm_shuffle_epi32(b, 78), b);
    t4 = _mm_clmulepi64_si128(t4, t5, 0x00);
    t4 = _mm_xor_si128(t4, _mm_xor_si128(t3, t6));
    *lo = _mm_xor_si128(t3, _mm_slli_si128(t4, 8));
    *hi = _mm_xor_si128(t6, _mm_srli_si128(t4, 8));
}

HWT static inline __m128i hw_reduce(__m128i t3, __m128i t6)
{
    __m128i t7 = _mm_srli_epi32(t3, 31), t8 = _mm_srli_epi32(t6, 31), t9;
    t3 = _mm_slli_epi32(t3, 1);
    t6 = _mm_slli_epi32(t6, 1);
    t9 = _mm_srli_si128(t7, 12);
    t8 = _mm_slli_si128(t8, 4);
    t7 = _mm_slli_si128(t7, 4);
    t3 = _mm_or_si128(t3, t7);
    t6 = _mm_or_si128(_mm_or_si128(t6, t8), t9);
    t7 = _mm_xor_si128(_mm_xor_si128(_mm_slli_epi32(t3, 31), _mm_slli_epi32(t3, 30)), _mm_slli_epi32(t3, 25));
    t8 = _mm_srli_si128(t7, 4);
    t7 = _mm_slli_si128(t7, 12);
    t3 = _mm_xor_si128(t3, t7);
    __m128i t2 = _mm_xor_si128(_mm_xor_si128(_mm_srli_epi32(t3, 1), _mm_srli_epi32(t3, 2)), _mm_srli_epi32(t3, 7));
    t2 = _mm_xor_si128(t2, t8);
    t3 = _mm_xor_si128(t3, t2);
    return _mm_xor_si128(t6, t3);
}

HWT static inline __m128i hw_gfmul(__m128i a, __m128i b)
{
    __m128i lo, hi;
    hw_clmul(a, b, &lo, &hi);
    return hw_reduce(lo, hi);
}

/* y (byte-reversed) absorbs n bytes; a short last block is padded with zeros */
HWT static __m128i hw_ghash(const gcm_t *g, __m128i y, const uint8_t *d, size_t n)
{
    __m128i h1 = _mm_loadu_si128((const __m128i *)g->hp[0]);
    if (n >= 64) {
        __m128i h2 = _mm_loadu_si128((const __m128i *)g->hp[1]), h3 = _mm_loadu_si128((const __m128i *)g->hp[2]), h4 = _mm_loadu_si128((const __m128i *)g->hp[3]);
        while (n >= 64) {
            __m128i x1 = _mm_xor_si128(y, hw_bswap(_mm_loadu_si128((const __m128i *)d)));
            __m128i lo, hi, l, h;
            hw_clmul(x1, h4, &lo, &hi);
            hw_clmul(hw_bswap(_mm_loadu_si128((const __m128i *)(d + 16))), h3, &l, &h);
            lo = _mm_xor_si128(lo, l);
            hi = _mm_xor_si128(hi, h);
            hw_clmul(hw_bswap(_mm_loadu_si128((const __m128i *)(d + 32))), h2, &l, &h);
            lo = _mm_xor_si128(lo, l);
            hi = _mm_xor_si128(hi, h);
            hw_clmul(hw_bswap(_mm_loadu_si128((const __m128i *)(d + 48))), h1, &l, &h);
            y = hw_reduce(_mm_xor_si128(lo, l), _mm_xor_si128(hi, h));
            d += 64;
            n -= 64;
        }
    }
    while (n >= 16) {
        y = hw_gfmul(_mm_xor_si128(y, hw_bswap(_mm_loadu_si128((const __m128i *)d))), h1);
        d += 16;
        n -= 16;
    }
    if (n) {
        uint8_t b[16] = { 0 };
        memcpy(b, d, n);
        y = hw_gfmul(_mm_xor_si128(y, hw_bswap(_mm_loadu_si128((const __m128i *)b))), h1);
    }
    return y;
}

HWT static inline __m128i hw_aes1(const __m128i *k, __m128i b)
{
    b = _mm_xor_si128(b, k[0]);
    for (int r = 1; r < 10; r++) b = _mm_aesenc_si128(b, k[r]);
    return _mm_aesenclast_si128(b, k[10]);
}

HWT static void gcm_core_hw(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, int decrypt, uint8_t tag[16])
{
    __m128i k[11];
    for (int i = 0; i < 11; i++) k[i] = _mm_loadu_si128((const __m128i *)(g->kb + 16 * i));
    uint8_t cb[16];
    memcpy(cb, nonce, 12);
    cb[12] = cb[13] = cb[14] = 0;
    cb[15] = 1;
    __m128i j0 = _mm_loadu_si128((const __m128i *)cb);
    __m128i y = hw_ghash(g, _mm_setzero_si128(), aad, aadn);
    uint32_t ctr = 2; /* the counter of the first data block, big-endian in the last 4 bytes */
    size_t off = 0;
    const __m128i bs = _mm_set_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15);
    __m128i base = _mm_shuffle_epi8(j0, bs); /* counter in the low 32-bit lane, so it can be added to */
    base = _mm_insert_epi16(_mm_insert_epi16(base, 0, 0), 0, 1);
    while (n - off >= 64) {
        __m128i c0 = _mm_shuffle_epi8(_mm_add_epi32(base, _mm_cvtsi32_si128((int)ctr)), bs);
        __m128i c1 = _mm_shuffle_epi8(_mm_add_epi32(base, _mm_cvtsi32_si128((int)(ctr + 1))), bs);
        __m128i c2 = _mm_shuffle_epi8(_mm_add_epi32(base, _mm_cvtsi32_si128((int)(ctr + 2))), bs);
        __m128i c3 = _mm_shuffle_epi8(_mm_add_epi32(base, _mm_cvtsi32_si128((int)(ctr + 3))), bs);
        ctr += 4;
        c0 = _mm_xor_si128(c0, k[0]);
        c1 = _mm_xor_si128(c1, k[0]);
        c2 = _mm_xor_si128(c2, k[0]);
        c3 = _mm_xor_si128(c3, k[0]);
        for (int r = 1; r < 10; r++) {
            c0 = _mm_aesenc_si128(c0, k[r]);
            c1 = _mm_aesenc_si128(c1, k[r]);
            c2 = _mm_aesenc_si128(c2, k[r]);
            c3 = _mm_aesenc_si128(c3, k[r]);
        }
        c0 = _mm_aesenclast_si128(c0, k[10]);
        c1 = _mm_aesenclast_si128(c1, k[10]);
        c2 = _mm_aesenclast_si128(c2, k[10]);
        c3 = _mm_aesenclast_si128(c3, k[10]);
        if (decrypt) y = hw_ghash(g, y, in + off, 64); /* before out (it may be in) is written */
        _mm_storeu_si128((__m128i *)(out + off), _mm_xor_si128(c0, _mm_loadu_si128((const __m128i *)(in + off))));
        _mm_storeu_si128((__m128i *)(out + off + 16), _mm_xor_si128(c1, _mm_loadu_si128((const __m128i *)(in + off + 16))));
        _mm_storeu_si128((__m128i *)(out + off + 32), _mm_xor_si128(c2, _mm_loadu_si128((const __m128i *)(in + off + 32))));
        _mm_storeu_si128((__m128i *)(out + off + 48), _mm_xor_si128(c3, _mm_loadu_si128((const __m128i *)(in + off + 48))));
        if (!decrypt) y = hw_ghash(g, y, out + off, 64);
        off += 64;
    }
    while (off < n) {
        size_t m = n - off < 16 ? n - off : 16;
        __m128i ks = hw_aes1(k, _mm_shuffle_epi8(_mm_add_epi32(base, _mm_cvtsi32_si128((int)ctr)), bs));
        ctr++;
        uint8_t kb[16], blk[16] = { 0 };
        _mm_storeu_si128((__m128i *)kb, ks);
        memcpy(blk, in + off, m);
        if (decrypt) y = hw_ghash(g, y, blk, m);
        for (size_t i = 0; i < m; i++) blk[i] ^= kb[i];
        memcpy(out + off, blk, m);
        if (!decrypt) y = hw_ghash(g, y, blk, m);
        off += m;
    }
    uint8_t lens[16];
    put64(lens, (uint64_t)aadn * 8);
    put64(lens + 8, (uint64_t)n * 8);
    y = hw_ghash(g, y, lens, 16);
    __m128i t = _mm_xor_si128(hw_bswap(y), hw_aes1(k, j0));
    _mm_storeu_si128((__m128i *)tag, t);
}

HWT static void gcm_init_hw(gcm_t *g)
{
    for (int i = 0; i < 176; i++) g->kb[i] = (uint8_t)(g->k.rk[i / 4] >> (24 - 8 * (i % 4)));
    __m128i k[11];
    for (int i = 0; i < 11; i++) k[i] = _mm_loadu_si128((const __m128i *)(g->kb + 16 * i));
    __m128i h = hw_bswap(hw_aes1(k, _mm_setzero_si128())), p = h;
    _mm_storeu_si128((__m128i *)g->hp[0], h);
    for (int i = 1; i < 4; i++) {
        p = hw_gfmul(p, h);
        _mm_storeu_si128((__m128i *)g->hp[i], p);
    }
    g->hw = 1;
}

static int g_hw_force = -1, g_hw_state; /* state: 1 works, -1 does not */
static pthread_once_t g_hw_once = PTHREAD_ONCE_INIT;

/* same output and tag as the software path, on lengths that use every branch, under a SIGILL guard */
static void hw_selftest(void)
{
    uint32_t r[4];
    hw_cpuid(1, r);
    if (!((r[2] >> 25) & 1) || !((r[2] >> 1) & 1) || !((r[2] >> 9) & 1)) {
        g_hw_state = -1;
        return;
    }
    static gcm_t a, b;
    static uint8_t key[16], nonce[12], aad[13], in[300], o1[300], o2[300];
    uint8_t t1[16], t2[16];
    uint32_t x = 0x9e3779b9u;
    for (int i = 0; i < 16; i++) key[i] = (uint8_t)(x = x * 1103515245u + 12345u) >> 3;
    for (int i = 0; i < 12; i++) nonce[i] = (uint8_t)((x = x * 1103515245u + 12345u) >> 16);
    for (int i = 0; i < 13; i++) aad[i] = (uint8_t)((x = x * 1103515245u + 12345u) >> 16);
    for (int i = 0; i < 300; i++) in[i] = (uint8_t)((x = x * 1103515245u + 12345u) >> 16);
    struct sigaction sa, old;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = hw_sigill;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGILL, &sa, &old);
    volatile int ok = 0;
    if (sigsetjmp(g_hw_jmp, 1) == 0) {
        gcm_init_sw(&a, key);
        b = a;
        gcm_init_hw(&b);
        ok = 1;
        static const size_t lens[] = { 0, 1, 15, 16, 17, 63, 64, 65, 128, 200, 300 };
        for (size_t i = 0; ok && i < sizeof(lens) / sizeof(lens[0]); i++) {
            for (int dec = 0; dec < 2 && ok; dec++) {
                gcm_core_sw(&a, nonce, aad, 13, in, o1, lens[i], dec, t1);
                gcm_core_hw(&b, nonce, aad, 13, in, o2, lens[i], dec, t2);
                ok = !memcmp(o1, o2, lens[i]) && !memcmp(t1, t2, 16);
            }
        }
    }
    sigaction(SIGILL, &old, NULL);
    g_hw_state = ok ? 1 : -1;
}

int crypt_hw_active(void)
{
    if (g_hw_force == 0) return 0;
    pthread_once(&g_hw_once, hw_selftest);
    return g_hw_state == 1;
}

void crypt_hw_force(int mode)
{
    g_hw_force = mode;
}
#else
static void gcm_core_hw(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, int decrypt, uint8_t tag[16])
{
    gcm_core_sw(g, nonce, aad, aadn, in, out, n, decrypt, tag);
}
static void gcm_init_hw(gcm_t *g)
{
    g->hw = 0;
}
int crypt_hw_active(void)
{
    return 0;
}
void crypt_hw_force(int mode)
{
    (void)mode;
}
void crypt_hw_report(char *out, size_t n)
{
    snprintf(out, n, "not an x86-64 build");
}
#endif
