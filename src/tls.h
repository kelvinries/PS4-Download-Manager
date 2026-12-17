#ifndef PS4DM_TLS_H
#define PS4DM_TLS_H

#include <stddef.h>
#include <sys/types.h>

/* A small TLS 1.2 client for the console, where the system's secure-connection library cannot be loaded.
 * ECDHE (X25519) with AES-128-GCM, the two suites every current server still offers. What it does with the server's certificate
 * depends on check (see x509.h, with the roots that come with the app):
 *   TLS_CHECK_NONE    nothing: the traffic is encrypted, but whoever sits in the middle can pretend to be the site;
 *   TLS_CHECK_ENFORCE the chain, the site's name, the dates and the key exchange's signature must be good, or the connection fails;
 *   TLS_CHECK_REPORT  the chain is checked and the result written to the log, and the connection goes on either way. */
#define TLS_CHECK_NONE    0
#define TLS_CHECK_ENFORCE 1
#define TLS_CHECK_REPORT  2

typedef struct tls tls_t;

/* Handshake on a connected socket. NULL with err filled when it fails; *cert_failed (if given) is 1 when it failed because of the certificate. */
tls_t *tls_connect(int fd, const char *host, int check, int *cert_failed, char *err, size_t errn);
/* Bytes written (all of n) or -1 */
ssize_t tls_write(tls_t *t, const void *buf, size_t n);
/* Bytes read, 0 at the end of the stream, -1 on an error */
ssize_t tls_read(tls_t *t, void *buf, size_t n);
void tls_close(tls_t *t);

#endif
