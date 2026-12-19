/* TLS 1.2 client: ECDHE with X25519 or P-256, AES-128-GCM (suites 0xC02B and 0xC02F). See tls.h. */
#include "tls.h"
#include "bigmem.h"

#include "crypt.h"
#include "log.h"
#include "x509.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h> /* struct in6_addr -- some PS4 toolchains' <arpa/inet.h> does not pull this in on its own */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifdef PS4DM_ORBIS
/* Some PS4 toolchains' <unistd.h> does not declare this (the console's libc has the symbol) */
extern int getentropy(void *buf, size_t buflen);
#endif

#define REC_MAX   16384
#define RBUF_SIZE (5 + REC_MAX + 2048)
#define HS_MAX    (256 * 1024)

struct tls {
    int fd;
    gcm_t wk, rk;
    uint8_t wiv[4], riv[4];
    uint64_t wseq, rseq;
    int enc_w, enc_r;
    sha256_t th; /* handshake transcript */
    uint8_t rbuf[RBUF_SIZE];
    size_t rlen;      /* bytes in rbuf */
    uint8_t pbuf[REC_MAX + 64];
    uint8_t wbuf[5 + 8 + REC_MAX + 16];
    size_t poff, plen; /* unread application data in pbuf */
    int eof;
    char *err;
    size_t errn;
    /* handshake message reassembly */
    uint8_t *hs;
    size_t hs_len, hs_cap;
    char why[80]; /* what really went wrong while reading the server's answer (0.16.34, for the log) */
};

static void fail(tls_t *t, const char *m)
{
    if (t->err && t->errn && !t->err[0]) snprintf(t->err, t->errn, "%s", m);
}

static void random_bytes(uint8_t *p, size_t n)
{
    size_t got = 0;
    while (got < n) {
        size_t k = n - got > 256 ? 256 : n - got;
        if (getentropy(p + got, k) != 0) break;
        got += k;
    }
    if (got < n) { /* no kernel source: /dev/urandom, then the clock as a last resort */
        int fd = open("/dev/urandom", O_RDONLY);
        if (fd >= 0) {
            while (got < n) {
                ssize_t r = read(fd, p + got, n - got);
                if (r <= 0) break;
                got += (size_t)r;
            }
            close(fd);
        }
    }
    if (got < n) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        uint64_t s = (uint64_t)ts.tv_nsec * 6364136223846793005ull + (uint64_t)ts.tv_sec + (uint64_t)(uintptr_t)p;
        while (got < n) {
            s = s * 6364136223846793005ull + 1442695040888963407ull;
            p[got++] = (uint8_t)(s >> 33);
        }
    }
}

static int send_all(int fd, const uint8_t *p, size_t n)
{
    while (n) {
        ssize_t r = send(fd, p, n, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return 0;
        p += r;
        n -= (size_t)r;
    }
    return 1;
}

/* Makes rbuf hold at least need bytes. 1 on success, 0 on error or end. */
static int fill(tls_t *t, size_t need)
{
    while (t->rlen < need) {
        ssize_t r = recv(t->fd, t->rbuf + t->rlen, RBUF_SIZE - t->rlen, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r == 0) snprintf(t->why, sizeof(t->why), "the server closed the connection");
        else if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) snprintf(t->why, sizeof(t->why), "no answer in time");
        else if (r < 0) snprintf(t->why, sizeof(t->why), "connection error %d", errno);
        if (r <= 0) return 0;
        t->rlen += (size_t)r;
    }
    return 1;
}

static void be16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void seq_bytes(uint8_t *o, uint64_t s)
{
    for (int i = 7; i >= 0; i--) {
        o[i] = (uint8_t)s;
        s >>= 8;
    }
}

static int send_record(tls_t *t, int type, const uint8_t *d, size_t n)
{
    uint8_t *out = t->wbuf;
    out[0] = (uint8_t)type;
    out[1] = 3;
    out[2] = 3;
    if (!t->enc_w) {
        be16(out + 3, (unsigned)n);
        memcpy(out + 5, d, n);
        return send_all(t->fd, out, 5 + n);
    }
    uint8_t nonce[12], aad[13];
    memcpy(nonce, t->wiv, 4);
    seq_bytes(nonce + 4, t->wseq);
    memcpy(aad, nonce + 4, 8);
    aad[8] = (uint8_t)type;
    aad[9] = 3;
    aad[10] = 3;
    be16(aad + 11, (unsigned)n);
    be16(out + 3, (unsigned)(8 + n + 16));
    memcpy(out + 5, nonce + 4, 8);
    gcm_encrypt(&t->wk, nonce, aad, 13, d, out + 13, n, out + 13 + n);
    t->wseq++;
    return send_all(t->fd, out, 5 + 8 + n + 16);
}

/* Reads one record into type/body (body points into pbuf for encrypted ones, rbuf otherwise).
 * Returns the body length, or -1. */
static ssize_t read_record(tls_t *t, int *type, uint8_t **body)
{
    if (!fill(t, 5)) return -1;
    size_t len = (size_t)t->rbuf[3] << 8 | t->rbuf[4];
    if (len > REC_MAX + 2048 || t->rbuf[1] != 3) {
        if (t->rbuf[0] >= 0x20 && t->rbuf[0] < 0x7f)
            snprintf(t->why, sizeof(t->why), "it answered in plain text (\"%.5s\"), not TLS", (const char *)t->rbuf);
        else
            snprintf(t->why, sizeof(t->why), "unexpected record %02x %02x %02x", t->rbuf[0], t->rbuf[1], t->rbuf[2]);
        return -1;
    }
    if (!fill(t, 5 + len)) return -1;
    *type = t->rbuf[0];
    ssize_t outn;
    if (!t->enc_r) {
        memcpy(t->pbuf, t->rbuf + 5, len > sizeof(t->pbuf) ? sizeof(t->pbuf) : len);
        if (len > sizeof(t->pbuf)) return -1;
        outn = (ssize_t)len;
    } else {
        if (len < 8 + 16 || len - 24 > REC_MAX) return -1;
        size_t n = len - 24;
        uint8_t nonce[12], aad[13];
        memcpy(nonce, t->riv, 4);
        memcpy(nonce + 4, t->rbuf + 5, 8);
        seq_bytes(aad, t->rseq);
        aad[8] = t->rbuf[0];
        aad[9] = 3;
        aad[10] = 3;
        be16(aad + 11, (unsigned)n);
        if (!gcm_decrypt(&t->rk, nonce, aad, 13, t->rbuf + 13, t->pbuf, n, t->rbuf + 13 + n)) return -1;
        t->rseq++;
        outn = (ssize_t)n;
    }
    memmove(t->rbuf, t->rbuf + 5 + len, t->rlen - 5 - len);
    t->rlen -= 5 + len;
    *body = t->pbuf;
    return outn;
}

/* ---- PRF (TLS 1.2: P_SHA256) */
static void prf(const uint8_t *secret, size_t sn, const char *label, const uint8_t *seed, size_t seedn, uint8_t *out, size_t outn)
{
    uint8_t buf[64 + 128], a[32], blk[32];
    size_t ln = strlen(label);
    if (ln + seedn > sizeof(buf) - 32) return;
    memcpy(buf + 32, label, ln);
    memcpy(buf + 32 + ln, seed, seedn);
    size_t sl = ln + seedn;
    hmac_sha256(secret, sn, buf + 32, sl, a);
    for (size_t off = 0; off < outn; off += 32) {
        memcpy(buf, a, 32);
        hmac_sha256(secret, sn, buf, 32 + sl, blk);
        size_t k = outn - off < 32 ? outn - off : 32;
        memcpy(out + off, blk, k);
        hmac_sha256(secret, sn, a, 32, a);
    }
}

/* ---- handshake messages */
static int send_hs(tls_t *t, int type, const uint8_t *body, size_t n)
{
    uint8_t *m = malloc(4 + n);
    if (!m) return 0;
    m[0] = (uint8_t)type;
    m[1] = (uint8_t)(n >> 16);
    m[2] = (uint8_t)(n >> 8);
    m[3] = (uint8_t)n;
    memcpy(m + 4, body, n);
    sha256_update(&t->th, m, 4 + n);
    int ok = send_record(t, 22, m, 4 + n);
    free(m);
    return ok;
}

/* Next handshake message into t->hs (type, then body at hs+4). Returns its type, or -1. If a record of
 * another type comes first (ChangeCipherSpec) it is returned as -2 - type with nothing in hs. */
static int next_hs(tls_t *t, size_t *bodyn, int add_to_hash)
{
    for (;;) {
        if (t->hs_len >= 4) {
            size_t n = (size_t)t->hs[1] << 16 | (size_t)t->hs[2] << 8 | t->hs[3];
            if (n > HS_MAX) return -1;
            if (t->hs_len >= 4 + n) {
                *bodyn = n;
                return t->hs[0];
            }
        }
        int type;
        uint8_t *body;
        ssize_t r = read_record(t, &type, &body);
        if (r < 0) return -1;
        if (type == 21) { /* alert during the handshake */
            if (r >= 2) snprintf(t->why, sizeof(t->why), "the server refused (TLS alert %d)", body[1]);
            return -1;
        }
        if (type != 22) {
            if (t->hs_len == 0) return -2 - type;
            return -1;
        }
        if (t->hs_len + (size_t)r > t->hs_cap) {
            size_t cap = t->hs_cap ? t->hs_cap * 2 : 8192;
            while (cap < t->hs_len + (size_t)r) cap *= 2;
            if (cap > HS_MAX + 4096) return -1;
            uint8_t *p = realloc(t->hs, cap);
            if (!p) return -1;
            t->hs = p;
            t->hs_cap = cap;
        }
        memcpy(t->hs + t->hs_len, body, (size_t)r);
        t->hs_len += (size_t)r;
        (void)add_to_hash;
    }
}

static void hs_consume(tls_t *t, size_t bodyn, int add_to_hash)
{
    if (add_to_hash) sha256_update(&t->th, t->hs, 4 + bodyn);
    memmove(t->hs, t->hs + 4 + bodyn, t->hs_len - 4 - bodyn);
    t->hs_len -= 4 + bodyn;
}

static int is_ip_literal(const char *h)
{
    struct in_addr a;
    struct in6_addr b;
    return inet_pton(AF_INET, h, &a) == 1 || inet_pton(AF_INET6, h, &b) == 1;
}

tls_t *tls_connect(int fd, const char *host, int check, int *cert_failed, char *err, size_t errn)
{
    if (cert_failed) *cert_failed = 0;
    tls_t *t = big_alloc(sizeof(*t)); /* mmap: the daemon's malloc may be empty (bigmem.h) */
    if (!t) return NULL;
    memset(t, 0, sizeof(*t));
    t->fd = fd;
    t->err = err;
    t->errn = errn;
    if (err && errn) err[0] = 0;
    sha256_init(&t->th);

    uint8_t cr[32], sr[32], priv[32], pub[32];
    random_bytes(cr, 32);
    random_bytes(priv, 32);
    x25519_base(pub, priv);

    /* ClientHello */
    uint8_t ch[600];
    size_t o = 0;
    ch[o++] = 3;
    ch[o++] = 3;
    memcpy(ch + o, cr, 32);
    o += 32;
    ch[o++] = 0; /* session id */
    be16(ch + o, 4);
    o += 2;
    be16(ch + o, 0xC02B);
    be16(ch + o + 2, 0xC02F);
    o += 4;
    ch[o++] = 1; /* compression: null */
    ch[o++] = 0;
    size_t ext_len_at = o;
    o += 2;
    size_t ext_start = o;
    size_t hn = strlen(host);
    if (hn > 0 && hn < 255 && !is_ip_literal(host)) {
        be16(ch + o, 0);
        be16(ch + o + 2, (unsigned)(hn + 5));
        be16(ch + o + 4, (unsigned)(hn + 3));
        ch[o + 6] = 0;
        be16(ch + o + 7, (unsigned)hn);
        memcpy(ch + o + 9, host, hn);
        o += 9 + hn;
    }
    static const uint8_t rest[] = { 0x00, 0x0a, 0x00, 0x08, 0x00, 0x06, 0x00, 0x1d, 0x00, 0x17, 0x00, 0x18, /* groups: x25519, P-256, P-384 (0.16.40: TorBox) */
                                    0x00, 0x0b, 0x00, 0x02, 0x01, 0x00,                               /* point formats: uncompressed */
                                    0x00, 0x0d, 0x00, 0x0e, 0x00, 0x0c, 0x04, 0x03, 0x08, 0x04, 0x04, 0x01, /* signature algorithms */
                                    0x05, 0x01, 0x08, 0x05, 0x06, 0x01 };
    if (check == TLS_CHECK_ENFORCE) {
        /* only what x509.c can verify: RSA PKCS#1 and ECDSA, SHA-256/384/512 */
        static const uint8_t strict[] = { 0x00, 0x0a, 0x00, 0x08, 0x00, 0x06, 0x00, 0x1d, 0x00, 0x17, 0x00, 0x18,
                                          0x00, 0x0b, 0x00, 0x02, 0x01, 0x00,
                                          0x00, 0x0d, 0x00, 0x0c, 0x00, 0x0a, 0x04, 0x03, 0x05, 0x03, 0x04, 0x01, 0x05, 0x01, 0x06, 0x01 };
        memcpy(ch + o, strict, sizeof(strict));
        o += sizeof(strict);
    } else {
        memcpy(ch + o, rest, sizeof(rest));
        o += sizeof(rest);
    }
    be16(ch + ext_len_at, (unsigned)(o - ext_start));

    if (!send_hs(t, 1, ch, o)) {
        fail(t, "could not send to the server");
        goto bad;
    }

    /* server flight */
    int suite = 0, have_ske = 0, hello = 0, have_cert = 0;
    uint8_t spub[97];
    int group = 0; /* 0x1d X25519, 0x17 P-256, 0x18 P-384 */
    uint8_t leaf_spki[640];
    size_t leaf_spki_len = 0;
    size_t bn;
    for (;;) {
        int ty = next_hs(t, &bn, 1);
        if (ty < 0) {
            /* 0.16.34: say why -- a TorBox server failed like this three times on 16/12 with nothing more to go on */
            char m[200];
            snprintf(m, sizeof(m), "the server's answer was not TLS 1.2 (%s)", t->why[0] ? t->why : "no detail");
            fail(t, m);
            goto bad;
        }
        const uint8_t *b = t->hs + 4;
        if (ty == 2) { /* ServerHello */
            if (bn < 38 || b[0] != 3 || b[1] != 3) {
                fail(t, "the server does not speak TLS 1.2");
                goto bad;
            }
            memcpy(sr, b + 2, 32);
            size_t sid = b[34];
            if (bn < 35 + sid + 3) goto malformed;
            suite = b[35 + sid] << 8 | b[36 + sid];
            if ((suite != 0xC02B && suite != 0xC02F) || b[37 + sid] != 0) {
                fail(t, "the server chose a cipher this app does not have");
                goto bad;
            }
            hello = 1;
        } else if (ty == 12) { /* ServerKeyExchange */
            /* named curve: X25519 (32-byte key), P-256 (65-byte point; some servers, 1fichier's, take only it) or
             * P-384 (97-byte point; some of TorBox's servers take only it, 0.16.40) */
            int x25519_ske = bn >= 4 + 32 && b[0] == 3 && b[1] == 0 && b[2] == 0x1d && b[3] == 32;
            int p256_ske = bn >= 4 + 65 && b[0] == 3 && b[1] == 0 && b[2] == 0x17 && b[3] == 65 && b[4] == 4;
            int p384_ske = bn >= 4 + 97 && b[0] == 3 && b[1] == 0 && b[2] == 0x18 && b[3] == 97 && b[4] == 4;
            if (!hello || (!x25519_ske && !p256_ske && !p384_ske)) {
                fail(t, "the server key exchange is not X25519, P-256 or P-384");
                goto bad;
            }
            group = x25519_ske ? 0x1d : p256_ske ? 0x17 : 0x18;
            size_t plen = 4 + (size_t)b[3]; /* the parameters: curve type, curve, key length, key */
            memcpy(spub, b + 4, b[3]);
            if (check == TLS_CHECK_ENFORCE) {
                /* the key exchange must be signed by the certificate's key: client random, server random, the parameters */
                if (!have_cert || bn < plen + 4) {
                    if (cert_failed) *cert_failed = 1;
                    fail(t, "certificate not trusted: the server sent no certificate");
                    goto bad;
                }
                unsigned scheme = (unsigned)(b[plen] << 8 | b[plen + 1]), slen = (unsigned)(b[plen + 2] << 8 | b[plen + 3]);
                uint8_t signed_data[64 + 4 + 97];
                memcpy(signed_data, cr, 32);
                memcpy(signed_data + 32, sr, 32);
                memcpy(signed_data + 64, b, plen);
                if (bn < plen + 4 + slen ||
                    !x509_verify_signature(leaf_spki, leaf_spki_len, (int)scheme, signed_data, 64 + plen, b + plen + 4, slen)) {
                    if (cert_failed) *cert_failed = 1;
                    fail(t, "certificate not trusted: the key exchange is not signed by the site's key");
                    goto bad;
                }
            }
            have_ske = 1;
        } else if (ty == 11 && check != TLS_CHECK_NONE) { /* Certificate */
            const uint8_t *certs[10];
            size_t lens[10];
            int nc = 0;
            char why[120] = "";
            if (bn < 3) goto malformed;
            size_t total = (size_t)b[0] << 16 | (size_t)b[1] << 8 | b[2], at = 3;
            if (total + 3 > bn) goto malformed;
            while (at + 3 <= total + 3 && nc < 10) {
                size_t cl = (size_t)b[at] << 16 | (size_t)b[at + 1] << 8 | b[at + 2];
                at += 3;
                if (at + cl > total + 3) goto malformed;
                certs[nc] = b + at;
                lens[nc++] = cl;
                at += cl;
            }
            time_t nowt = time(NULL);
            int clock_ok = nowt > 1735689600; /* 1 Jan 2025: a console clock before that is not trusted for the dates */
            int ok = nc > 0 && x509_verify_chain(certs, lens, nc, host, clock_ok ? (long long)nowt : 0, leaf_spki, sizeof(leaf_spki),
                                                 &leaf_spki_len, why, sizeof(why));
            if (!nc) snprintf(why, sizeof(why), "the server sent no certificate");
            {
                static char last[160];
                char now_s[160];
                snprintf(now_s, sizeof(now_s), "%s %s%s", host, ok ? "ok" : why, clock_ok ? "" : " (clock not trusted: dates not checked)");
                if (strcmp(now_s, last) != 0) { /* once per change, not for each of 32 connections */
                    snprintf(last, sizeof(last), "%s", now_s);
                    log_line("tls: certificate of %s: %s%s", host, ok ? "valid" : "NOT valid: ", ok ? "" : why);
                }
            }
            if (!ok && check == TLS_CHECK_ENFORCE) {
                if (cert_failed) *cert_failed = 1;
                char m[160];
                snprintf(m, sizeof(m), "certificate not trusted: %s", why);
                fail(t, m);
                goto bad;
            }
            have_cert = ok;
        } else if (ty == 14) { /* ServerHelloDone */
            hs_consume(t, bn, 1);
            break;
        }
        /* Certificate (11), CertificateRequest (13), status (22): skipped, but part of the hash */
        hs_consume(t, bn, 1);
    }
    if (check == TLS_CHECK_ENFORCE && !have_cert) {
        if (cert_failed) *cert_failed = 1;
        fail(t, "certificate not trusted: the server sent no certificate");
        goto bad;
    }
    if (!hello || !have_ske) {
        fail(t, "the server did not finish its hello");
        goto bad;
    }

    /* keys */
    uint8_t pms[48], ms[48], seed[64], kb[40], cke[98];
    size_t cke_len = 33, pms_len = 32;
    if (group == 0x17 || group == 0x18) {
        int which = group == 0x18 ? 384 : 256;
        size_t l = which == 384 ? 48 : 32;
        uint8_t ppriv[48];
        int got = 0;
        for (int tries = 0; tries < 4 && !got; tries++) { /* a scalar below the curve's order: almost always the first */
            random_bytes(ppriv, l);
            got = x509_ecdh(which, ppriv, spub, cke + 1, pms);
        }
        memset(ppriv, 0, sizeof(ppriv));
        if (!got) {
            fail(t, "the server sent a bad key");
            goto bad;
        }
        cke[0] = (uint8_t)(1 + 2 * l);
        cke_len = 2 + 2 * l;
        pms_len = l;
    } else {
        x25519(pms, priv, spub);
        cke[0] = 32;
        memcpy(cke + 1, pub, 32);
    }
    {
        uint8_t z = 0;
        for (size_t i = 0; i < pms_len; i++) z |= pms[i];
        if (!z) {
            fail(t, "the server sent a bad key");
            goto bad;
        }
    }
    memcpy(seed, cr, 32);
    memcpy(seed + 32, sr, 32);
    prf(pms, pms_len, "master secret", seed, 64, ms, 48);
    memcpy(seed, sr, 32);
    memcpy(seed + 32, cr, 32);
    prf(ms, 48, "key expansion", seed, 64, kb, 40);
    memset(pms, 0, sizeof(pms));
    memset(priv, 0, 32);

    if (!send_hs(t, 16, cke, cke_len)) goto io_bad;
    {
        uint8_t one = 1;
        if (!send_record(t, 20, &one, 1)) goto io_bad;
    }
    gcm_init(&t->wk, kb);
    gcm_init(&t->rk, kb + 16);
    memcpy(t->wiv, kb + 32, 4);
    memcpy(t->riv, kb + 36, 4);
    t->enc_w = 1;

    uint8_t fin[12], hash[32];
    {
        sha256_t c = t->th;
        sha256_final(&c, hash);
        prf(ms, 48, "client finished", hash, 32, fin, 12);
        if (!send_hs(t, 20, fin, 12)) goto io_bad;
    }

    /* server's ChangeCipherSpec and Finished */
    uint8_t want[12];
    {
        sha256_t c = t->th;
        sha256_final(&c, hash);
        prf(ms, 48, "server finished", hash, 32, want, 12);
    }
    for (;;) {
        int ty = next_hs(t, &bn, 0);
        if (ty == -2 - 20) { /* CCS record: consume it */
            t->enc_r = 1; /* next_hs already took the record */
            continue;
        }
        if (ty < 0) {
            fail(t, "the server closed during the handshake");
            goto bad;
        }
        if (ty == 20 && t->enc_r) {
            uint8_t diff = 0;
            if (bn != 12) goto malformed;
            for (int i = 0; i < 12; i++) diff |= t->hs[4 + i] ^ want[i];
            if (diff) {
                fail(t, "the secure handshake did not verify");
                goto bad;
            }
            hs_consume(t, bn, 0);
            break;
        }
        hs_consume(t, bn, 1); /* NewSessionTicket and the like */
    }
    free(t->hs);
    t->hs = NULL;
    t->err = NULL;
    return t;

malformed:
    fail(t, "the server's handshake was not understood");
    goto bad;
io_bad:
    fail(t, "could not send to the server");
bad:
    if (err && errn && !err[0]) snprintf(err, errn, "secure connection failed");
    free(t->hs);
    big_free(t);
    return NULL;
}

ssize_t tls_write(tls_t *t, const void *buf, size_t n)
{
    const uint8_t *p = buf;
    size_t left = n;
    while (left) {
        size_t k = left > 16000 ? 16000 : left;
        if (!send_record(t, 23, p, k)) return -1;
        p += k;
        left -= k;
    }
    return (ssize_t)n;
}

ssize_t tls_read(tls_t *t, void *buf, size_t n)
{
    while (t->poff >= t->plen) {
        if (t->eof) return 0;
        int type;
        uint8_t *body;
        ssize_t r = read_record(t, &type, &body);
        if (r < 0) {
            /* the transport ended without close_notify: a normal end of a Connection: close body */
            if (t->rlen == 0 && t->enc_r) {
                t->eof = 1;
                return 0;
            }
            return -1;
        }
        if (type == 23) {
            t->poff = 0;
            t->plen = (size_t)r;
        } else if (type == 21) {
            if (r >= 2 && body[1] == 0) {
                t->eof = 1;
                return 0;
            }
            return -1;
        } /* handshake records after the handshake are ignored */
    }
    size_t k = t->plen - t->poff;
    if (k > n) k = n;
    memcpy(buf, t->pbuf + t->poff, k);
    t->poff += k;
    return (ssize_t)k;
}

void tls_close(tls_t *t)
{
    if (!t) return;
    uint8_t al[2] = { 1, 0 };
    if (t->enc_w) send_record(t, 21, al, 2);
    memset(t, 0, sizeof(*t));
    big_free(t);
}
