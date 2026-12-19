#ifndef CRYPT_H
#define CRYPT_H
/* The hashes and the cipher the archives use: SHA-1, SHA-256, HMAC and PBKDF2 over SHA-256, AES-128/256 in CBC. */
#include <stddef.h>
#include <stdint.h>

typedef struct { uint32_t h[5]; uint64_t len; uint8_t buf[64]; size_t n; } sha1_t;
typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t n; } sha256_t;

void sha1_init(sha1_t *c);
void sha1_update(sha1_t *c, const void *data, size_t n);
void sha1_final(sha1_t *c, uint8_t out[20]);
typedef struct { uint64_t h[8]; uint64_t len; uint8_t buf[128]; size_t n; int is384; } sha512_t;
void sha512_init(sha512_t *c);
void sha384_init(sha512_t *c);
void sha512_update(sha512_t *c, const void *data, size_t n);
void sha512_final(sha512_t *c, uint8_t *out); /* 64 bytes, or 48 for SHA-384 */

void sha256_init(sha256_t *c);
void sha256_update(sha256_t *c, const void *data, size_t n);
void sha256_final(sha256_t *c, uint8_t out[32]);

void hmac_sha256(const uint8_t *key, size_t klen, const uint8_t *data, size_t n, uint8_t out[32]);
/* PBKDF2-HMAC-SHA256; may also give the values after `extra` more rounds (RAR5 wants three of them) */
void pbkdf2_sha256(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint32_t iter, uint8_t *out, size_t outlen);
/* The same, but writes the 32-byte values after iter, iter+extra1 and iter+extra1+extra2 rounds (only the first block) */
void pbkdf2_sha256_multi(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint32_t iter, uint32_t x1, uint32_t x2,
                         uint8_t v0[32], uint8_t v1[32], uint8_t v2[32]);

typedef struct { uint32_t rk[60]; int rounds; } aes_t;
/* bits: 128 or 256 */
void aes_init_dec(aes_t *a, const uint8_t *key, int bits);
void aes_cbc_decrypt(const aes_t *a, uint8_t iv[16], const uint8_t *in, uint8_t *out, size_t n); /* n a multiple of 16; iv is updated */

/* AES-128 encryption and GCM, for the TLS record layer; X25519 for its key exchange */
/* hw: the CPU's AES-NI and PCLMULQDQ do the work (0.16.54); kb = the round keys as bytes, hp = H^1..H^4 byte-reversed */
typedef struct { aes_t k; uint64_t hh[16], hl[16]; int hw; uint8_t kb[176], hp[4][16]; } gcm_t;
void gcm_init(gcm_t *g, const uint8_t key[16]);
/* AES-128 in CTR mode, as MEGA ciphers its files: the counter block is nonce (8 bytes) then the block number
 * (pos / 16) big-endian. aes_ctr_xor ciphers or deciphers the n bytes that sit at pos in the stream. */
void aes_ctr_init(aes_t *a, const uint8_t key[16]);
void aes_ctr_xor(const aes_t *a, const uint8_t nonce[8], uint64_t pos, uint8_t *buf, size_t n);
/* nonce 12 bytes. Encrypts n bytes (in may equal out) and writes the 16-byte tag. */
void gcm_encrypt(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, uint8_t tag[16]);
/* Decrypts and checks the tag: 1 when it is right (out is only good then) */
/* Totals since start: nanoseconds spent in gcm_decrypt and bytes it decrypted (0.16.54). */
void gcm_stats(uint64_t *ns, uint64_t *bytes);
/* 0.16.54: whether this CPU runs AES-NI and PCLMULQDQ, their answer and speed, against this file's AES (one line, for the log). */
void crypt_hw_report(char *out, size_t n);
/* 1 when GCM uses the CPU's instructions (checked once: CPUID, then the same answer as the software on a test). */
int crypt_hw_active(void);
/* tests: -1 = decide as usual, 0 = software only, 1 = the CPU's instructions when they work. Before gcm_init. */
void crypt_hw_force(int mode);
int gcm_decrypt(const gcm_t *g, const uint8_t nonce[12], const uint8_t *aad, size_t aadn, const uint8_t *in, uint8_t *out, size_t n, const uint8_t tag[16]);
void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
void x25519_base(uint8_t out[32], const uint8_t scalar[32]);

uint32_t crc32_update(uint32_t crc, const uint8_t *p, size_t n);
uint64_t crc64_update(uint64_t crc, const uint8_t *p, size_t n); /* the xz one (ECMA-182, reflected) */

#endif
