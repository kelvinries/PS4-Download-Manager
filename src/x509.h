#ifndef PS4DM_X509_H
#define PS4DM_X509_H

#include <stddef.h>
#include <stdint.h>

/* Checking a server's certificate for the console's own TLS client: certificate chains up to the roots that come with the app
 * (certs/mozilla-roots.pem), RSA (PKCS#1 v1.5) and ECDSA (P-256, P-384) signatures with SHA-256/384/512, the site's name, the dates. */

/* TLS SignatureScheme values this file can check */
#define X509_SIG_RSA_SHA256 0x0401
#define X509_SIG_RSA_SHA384 0x0501
#define X509_SIG_RSA_SHA512 0x0601
#define X509_SIG_ECDSA_P256_SHA256 0x0403
#define X509_SIG_ECDSA_P384_SHA384 0x0503

/* The roots, as PEM text. Called by whoever has the text; once is enough (a second call replaces it). */
void x509_set_roots(const char *pem, size_t len);

/* How many roots were loaded */
int x509_root_count(void);

/* The certificates a server sent (DER, leaf first). 1 when the leaf is for host and a chain of good signatures and dates leads
 * to a root. now: seconds since 1970 (0 to skip the date checks). On success the leaf's public key info (DER) goes to
 * spki (spki_n bytes at most) with its length in *spki_len. On failure why says what was wrong. */
int x509_verify_chain(const uint8_t *const *certs, const size_t *lens, int n, const char *host, long long now, uint8_t *spki,
                      size_t spki_n, size_t *spki_len, char *why, size_t whyn);

/* A signature (DER for ECDSA, raw for RSA) over msg, made with the key in spki (a SubjectPublicKeyInfo) by scheme (X509_SIG_*). */
int x509_verify_signature(const uint8_t *spki, size_t spki_len, int scheme, const uint8_t *msg, size_t msg_len, const uint8_t *sig,
                          size_t sig_len);

/* ECDH on P-256: priv a 32-byte big-endian scalar (1 <= priv < n), peer the server's point (65 bytes, 0x04 x y).
 * Writes our public point (65 bytes) and the shared x (32 bytes). Returns 0 for a bad scalar or a point not on the curve. */
int x509_p256_ecdh(const uint8_t priv[32], const uint8_t peer[65], uint8_t pub[65], uint8_t shared[32]);
/* which = 256 or 384: priv 32/48 bytes, peer and pub 65/97, shared 32/48. Returns 0 on a bad point or scalar. */
int x509_ecdh(int which, const uint8_t *priv, const uint8_t *peer, uint8_t *pub, uint8_t *shared);

#endif
