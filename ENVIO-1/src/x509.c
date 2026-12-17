#include "x509.h"
#include "crypt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

/* ================================================================ big numbers (Montgomery, 32-bit limbs) */

#define MAXL 130 /* 4160 bits: RSA 4096 */

typedef struct {
    int n;
    uint32_t m[MAXL], rr[MAXL], ninv;
} mont_t;

static int bn_cmp(const uint32_t *a, const uint32_t *b, int n)
{
    for (int i = n - 1; i >= 0; i--)
        if (a[i] != b[i]) return a[i] > b[i] ? 1 : -1;
    return 0;
}

static uint32_t bn_sub(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) /* r = a - b, returns the borrow */
{
    uint64_t borrow = 0;
    for (int i = 0; i < n; i++) {
        uint64_t d = (uint64_t)a[i] - b[i] - borrow;
        r[i] = (uint32_t)d;
        borrow = (d >> 32) & 1;
    }
    return (uint32_t)borrow;
}

static uint32_t bn_add(uint32_t *r, const uint32_t *a, const uint32_t *b, int n)
{
    uint64_t carry = 0;
    for (int i = 0; i < n; i++) {
        uint64_t s = (uint64_t)a[i] + b[i] + carry;
        r[i] = (uint32_t)s;
        carry = s >> 32;
    }
    return (uint32_t)carry;
}

static int bn_is_zero(const uint32_t *a, int n)
{
    uint32_t z = 0;
    for (int i = 0; i < n; i++) z |= a[i];
    return z == 0;
}

/* big-endian bytes to limbs (little-endian), leading zeros dropped. Returns the limb count, 0 on failure. */
static int bn_from_be(uint32_t *x, int maxl, const uint8_t *p, size_t len)
{
    while (len > 0 && *p == 0) p++, len--;
    int n = (int)((len + 3) / 4);
    if (n == 0 || n > maxl) return 0;
    memset(x, 0, (size_t)maxl * 4);
    for (size_t i = 0; i < len; i++) {
        size_t pos = len - 1 - i;
        x[pos / 4] |= (uint32_t)p[i] << (8 * (pos % 4)) ;
    }
    return n;
}

static void bn_to_be(const uint32_t *x, int n, uint8_t *out, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        size_t pos = len - 1 - i;
        out[i] = pos / 4 < (size_t)n ? (uint8_t)(x[pos / 4] >> (8 * (pos % 4))) : 0;
    }
}

static int mont_init(mont_t *m, const uint8_t *be, size_t len)
{
    memset(m, 0, sizeof(*m));
    m->n = bn_from_be(m->m, MAXL, be, len);
    if (m->n == 0 || !(m->m[0] & 1) || m->m[m->n - 1] == 0) return 0;
    uint32_t inv = m->m[0];
    for (int i = 0; i < 4; i++) inv *= 2 - m->m[0] * inv;
    m->ninv = (uint32_t)(0u - inv);
    /* R^2 mod m by doubling 1, 64 * n times */
    uint32_t x[MAXL] = { 1 };
    for (int i = 0; i < 64 * m->n; i++) {
        uint32_t carry = 0;
        for (int j = 0; j < m->n; j++) {
            uint32_t c2 = x[j] >> 31;
            x[j] = x[j] << 1 | carry;
            carry = c2;
        }
        if (carry || bn_cmp(x, m->m, m->n) >= 0) bn_sub(x, x, m->m, m->n);
    }
    memcpy(m->rr, x, sizeof(x));
    return 1;
}

static void mont_mul(const mont_t *m, uint32_t *r, const uint32_t *a, const uint32_t *b)
{
    int n = m->n;
    uint32_t t[MAXL + 2] = { 0 };
    for (int i = 0; i < n; i++) {
        uint64_t c = 0, s;
        for (int j = 0; j < n; j++) {
            s = (uint64_t)t[j] + (uint64_t)a[j] * b[i] + c;
            t[j] = (uint32_t)s;
            c = s >> 32;
        }
        s = (uint64_t)t[n] + c;
        t[n] = (uint32_t)s;
        t[n + 1] = (uint32_t)(s >> 32);
        uint32_t u = t[0] * m->ninv;
        s = (uint64_t)t[0] + (uint64_t)u * m->m[0];
        c = s >> 32;
        for (int j = 1; j < n; j++) {
            s = (uint64_t)t[j] + (uint64_t)u * m->m[j] + c;
            t[j - 1] = (uint32_t)s;
            c = s >> 32;
        }
        s = (uint64_t)t[n] + c;
        t[n - 1] = (uint32_t)s;
        t[n] = t[n + 1] + (uint32_t)(s >> 32);
    }
    if (t[n] || bn_cmp(t, m->m, n) >= 0) bn_sub(t, t, m->m, n);
    memcpy(r, t, (size_t)n * 4);
}

static void mont_to(const mont_t *m, uint32_t *r, const uint32_t *a) { mont_mul(m, r, a, m->rr); }

static void mont_from(const mont_t *m, uint32_t *r, const uint32_t *a)
{
    uint32_t one[MAXL] = { 1 };
    mont_mul(m, r, a, one);
}

static void mont_one(const mont_t *m, uint32_t *r)
{
    uint32_t one[MAXL] = { 1 };
    mont_to(m, r, one);
}

/* r = a^e, a in Montgomery form, e plain limbs (en of them) */
static void mont_pow(const mont_t *m, uint32_t *r, const uint32_t *a, const uint32_t *e, int en)
{
    uint32_t acc[MAXL], base[MAXL];
    memcpy(base, a, (size_t)m->n * 4);
    mont_one(m, acc);
    for (int i = en * 32 - 1; i >= 0; i--) {
        mont_mul(m, acc, acc, acc);
        if (e[i / 32] >> (i % 32) & 1) mont_mul(m, acc, acc, base);
    }
    memcpy(r, acc, (size_t)m->n * 4);
}

/* ================================================================ DER */

typedef struct {
    const uint8_t *p; /* the whole element: tag, length, value */
    const uint8_t *v; /* its value */
    size_t len;       /* the value's length */
    size_t total;     /* tag + length + value */
    int tag;
} der_t;

/* The element at *p (within end). Moves *p past it. 1 on success */
static int der_next(const uint8_t **p, const uint8_t *end, der_t *d)
{
    const uint8_t *q = *p;
    if (end - q < 2) return 0;
    d->p = q;
    d->tag = q[0];
    size_t len = q[1];
    q += 2;
    if (len & 0x80) {
        int k = (int)(len & 0x7f);
        if (k == 0 || k > 4 || end - q < k) return 0;
        len = 0;
        for (int i = 0; i < k; i++) len = len << 8 | *q++;
    }
    if ((size_t)(end - q) < len) return 0;
    d->v = q;
    d->len = len;
    d->total = (size_t)(q - d->p) + len;
    *p = q + len;
    return 1;
}

static int oid_is(const der_t *d, const uint8_t *oid, size_t n)
{
    return d->tag == 0x06 && d->len == n && memcmp(d->v, oid, n) == 0;
}

/* ================================================================ elliptic curves (P-256, P-384) */

#define MAXE 12

typedef struct {
    int nl, bits;
    mont_t fp, fn;
    uint32_t b[MAXE], gx[MAXE], gy[MAXE], one[MAXE];
    uint32_t pm2[MAXE], nm2[MAXE];
} curve_t;

typedef struct {
    uint32_t x[MAXE], y[MAXE], z[MAXE];
} jp_t;

#include "x509_curves.h"

static int curve_init(curve_t *c, int which)
{
    const uint8_t *p, *b, *gx, *gy, *n;
    size_t l;
    if (which == 256) { p = P256_P; b = P256_B; gx = P256_GX; gy = P256_GY; n = P256_N; l = 32; }
    else if (which == 384) { p = P384_P; b = P384_B; gx = P384_GX; gy = P384_GY; n = P384_N; l = 48; }
    else return 0;
    memset(c, 0, sizeof(*c));
    if (!mont_init(&c->fp, p, l) || !mont_init(&c->fn, n, l)) return 0;
    c->nl = c->fp.n;
    c->bits = which;
    uint32_t t[MAXE] = { 0 };
    bn_from_be(t, MAXE, b, l);
    mont_to(&c->fp, c->b, t);
    memset(t, 0, sizeof(t));
    bn_from_be(t, MAXE, gx, l);
    mont_to(&c->fp, c->gx, t);
    memset(t, 0, sizeof(t));
    bn_from_be(t, MAXE, gy, l);
    mont_to(&c->fp, c->gy, t);
    mont_one(&c->fp, c->one);
    memcpy(c->pm2, c->fp.m, sizeof(c->pm2));
    c->pm2[0] -= 2;
    memcpy(c->nm2, c->fn.m, sizeof(c->nm2));
    c->nm2[0] -= 2;
    return 1;
}

static void fe_add(const curve_t *c, uint32_t *r, const uint32_t *a, const uint32_t *b)
{
    uint32_t carry = bn_add(r, a, b, c->nl);
    if (carry || bn_cmp(r, c->fp.m, c->nl) >= 0) bn_sub(r, r, c->fp.m, c->nl);
}

static void fe_sub(const curve_t *c, uint32_t *r, const uint32_t *a, const uint32_t *b)
{
    if (bn_sub(r, a, b, c->nl)) bn_add(r, r, c->fp.m, c->nl);
}

static void fe_mul(const curve_t *c, uint32_t *r, const uint32_t *a, const uint32_t *b) { mont_mul(&c->fp, r, a, b); }

static int jp_inf(const curve_t *c, const jp_t *p) { return bn_is_zero(p->z, c->nl); }

static void jp_dbl(const curve_t *c, jp_t *r, const jp_t *p)
{
    if (jp_inf(c, p) || bn_is_zero(p->y, c->nl)) {
        memset(r, 0, sizeof(*r));
        return;
    }
    uint32_t delta[MAXE], gamma[MAXE], beta[MAXE], alpha[MAXE], t1[MAXE], t2[MAXE], x3[MAXE], y3[MAXE], z3[MAXE];
    fe_mul(c, delta, p->z, p->z);
    fe_mul(c, gamma, p->y, p->y);
    fe_mul(c, beta, p->x, gamma);
    fe_sub(c, t1, p->x, delta);
    fe_add(c, t2, p->x, delta);
    fe_mul(c, alpha, t1, t2);
    fe_add(c, t1, alpha, alpha);
    fe_add(c, alpha, t1, alpha); /* 3 (x - delta)(x + delta) */
    fe_mul(c, x3, alpha, alpha);
    fe_add(c, t1, beta, beta);
    fe_add(c, t1, t1, t1);
    fe_add(c, t2, t1, t1); /* 8 beta */
    fe_sub(c, x3, x3, t2);
    fe_add(c, z3, p->y, p->z);
    fe_mul(c, z3, z3, z3);
    fe_sub(c, z3, z3, gamma);
    fe_sub(c, z3, z3, delta);
    fe_sub(c, t1, t1, x3); /* 4 beta - x3 */
    fe_mul(c, y3, alpha, t1);
    fe_mul(c, t2, gamma, gamma);
    fe_add(c, t2, t2, t2);
    fe_add(c, t2, t2, t2);
    fe_add(c, t2, t2, t2); /* 8 gamma^2 */
    fe_sub(c, y3, y3, t2);
    memcpy(r->x, x3, sizeof(x3));
    memcpy(r->y, y3, sizeof(y3));
    memcpy(r->z, z3, sizeof(z3));
}

static void jp_add(const curve_t *c, jp_t *r, const jp_t *p, const jp_t *q)
{
    if (jp_inf(c, p)) { *r = *q; return; }
    if (jp_inf(c, q)) { *r = *p; return; }
    uint32_t z1z1[MAXE], z2z2[MAXE], u1[MAXE], u2[MAXE], s1[MAXE], s2[MAXE], h[MAXE], i[MAXE], j[MAXE], rr[MAXE], v[MAXE], t[MAXE];
    uint32_t x3[MAXE], y3[MAXE], z3[MAXE];
    fe_mul(c, z1z1, p->z, p->z);
    fe_mul(c, z2z2, q->z, q->z);
    fe_mul(c, u1, p->x, z2z2);
    fe_mul(c, u2, q->x, z1z1);
    fe_mul(c, t, q->z, z2z2);
    fe_mul(c, s1, p->y, t);
    fe_mul(c, t, p->z, z1z1);
    fe_mul(c, s2, q->y, t);
    fe_sub(c, h, u2, u1);
    fe_sub(c, rr, s2, s1);
    if (bn_is_zero(h, c->nl)) {
        if (bn_is_zero(rr, c->nl)) jp_dbl(c, r, p);
        else memset(r, 0, sizeof(*r));
        return;
    }
    fe_add(c, rr, rr, rr);
    fe_add(c, t, h, h);
    fe_mul(c, i, t, t);
    fe_mul(c, j, h, i);
    fe_mul(c, v, u1, i);
    fe_mul(c, x3, rr, rr);
    fe_sub(c, x3, x3, j);
    fe_sub(c, x3, x3, v);
    fe_sub(c, x3, x3, v);
    fe_sub(c, t, v, x3);
    fe_mul(c, y3, rr, t);
    fe_mul(c, t, s1, j);
    fe_add(c, t, t, t);
    fe_sub(c, y3, y3, t);
    fe_add(c, t, p->z, q->z);
    fe_mul(c, t, t, t);
    fe_sub(c, t, t, z1z1);
    fe_sub(c, t, t, z2z2);
    fe_mul(c, z3, t, h);
    memcpy(r->x, x3, sizeof(x3));
    memcpy(r->y, y3, sizeof(y3));
    memcpy(r->z, z3, sizeof(z3));
}

/* Is (x, y), plain big-endian of l bytes each, a point on the curve? On success it is loaded in Montgomery form. */
static int point_load(const curve_t *c, uint32_t *x, uint32_t *y, const uint8_t *bx, const uint8_t *by, size_t l)
{
    uint32_t t[MAXE] = { 0 };
    if (!bn_from_be(t, MAXE, bx, l) || bn_cmp(t, c->fp.m, c->nl) >= 0) return 0;
    mont_to(&c->fp, x, t);
    memset(t, 0, sizeof(t));
    if (!bn_from_be(t, MAXE, by, l) || bn_cmp(t, c->fp.m, c->nl) >= 0) return 0;
    mont_to(&c->fp, y, t);
    uint32_t lhs[MAXE], rhs[MAXE], x2[MAXE];
    fe_mul(c, lhs, y, y);
    fe_mul(c, x2, x, x);
    fe_mul(c, rhs, x2, x);
    uint32_t x3_[MAXE];
    fe_add(c, x3_, x, x);
    fe_add(c, x3_, x3_, x); /* 3x */
    fe_sub(c, rhs, rhs, x3_);
    fe_add(c, rhs, rhs, c->b);
    return bn_cmp(lhs, rhs, c->nl) == 0;
}

/* ECDSA: hash (as many bytes as the digest has), key point (x, y) in Montgomery form, signature r and s plain */
static int ecdsa_check(const curve_t *c, const uint32_t *qx, const uint32_t *qy, const uint8_t *hash, size_t hlen, const uint8_t *rb,
                       size_t rlen, const uint8_t *sb, size_t slen)
{
    int nl = c->nl;
    uint32_t r[MAXE] = { 0 }, s[MAXE] = { 0 }, e[MAXE] = { 0 };
    if (!bn_from_be(r, MAXE, rb, rlen) || !bn_from_be(s, MAXE, sb, slen)) return 0;
    if (bn_cmp(r, c->fn.m, nl) >= 0 || bn_cmp(s, c->fn.m, nl) >= 0) return 0;
    /* the leftmost bits of the hash, as a number */
    size_t use = hlen > (size_t)c->bits / 8 ? (size_t)c->bits / 8 : hlen;
    if (!bn_from_be(e, MAXE, hash, use)) memset(e, 0, sizeof(e));
    if (bn_cmp(e, c->fn.m, nl) >= 0) bn_sub(e, e, c->fn.m, nl);

    uint32_t sm[MAXE], w[MAXE], em[MAXE], rm[MAXE], u1m[MAXE], u2m[MAXE], u1[MAXE], u2[MAXE];
    mont_to(&c->fn, sm, s);
    mont_pow(&c->fn, w, sm, c->nm2, nl);
    mont_to(&c->fn, em, e);
    mont_to(&c->fn, rm, r);
    mont_mul(&c->fn, u1m, em, w);
    mont_mul(&c->fn, u2m, rm, w);
    mont_from(&c->fn, u1, u1m);
    mont_from(&c->fn, u2, u2m);

    jp_t g, q, gq, acc;
    memset(&g, 0, sizeof(g));
    memcpy(g.x, c->gx, sizeof(g.x));
    memcpy(g.y, c->gy, sizeof(g.y));
    memcpy(g.z, c->one, sizeof(g.z));
    memset(&q, 0, sizeof(q));
    memcpy(q.x, qx, (size_t)nl * 4);
    memcpy(q.y, qy, (size_t)nl * 4);
    memcpy(q.z, c->one, sizeof(q.z));
    jp_add(c, &gq, &g, &q);
    memset(&acc, 0, sizeof(acc));
    for (int i = nl * 32 - 1; i >= 0; i--) {
        int b1 = u1[i / 32] >> (i % 32) & 1, b2 = u2[i / 32] >> (i % 32) & 1;
        jp_dbl(c, &acc, &acc);
        if (b1 && b2) jp_add(c, &acc, &acc, &gq);
        else if (b1) jp_add(c, &acc, &acc, &g);
        else if (b2) jp_add(c, &acc, &acc, &q);
    }
    if (jp_inf(c, &acc)) return 0;
    uint32_t zi[MAXE], zi2[MAXE], xa[MAXE], xp[MAXE];
    mont_pow(&c->fp, zi, acc.z, c->pm2, nl);
    fe_mul(c, zi2, zi, zi);
    fe_mul(c, xa, acc.x, zi2);
    mont_from(&c->fp, xp, xa);
    if (bn_cmp(xp, c->fn.m, nl) >= 0) bn_sub(xp, xp, c->fn.m, nl);
    return bn_cmp(xp, r, nl) == 0;
}

/* ================================================================ ECDH on P-256, for the TLS key exchange */

/* r = k * p, a Montgomery ladder (the same steps whatever the bits) */
static void jp_mul(const curve_t *c, jp_t *r, const jp_t *p, const uint32_t *k)
{
    jp_t r0, r1, t;
    memset(&r0, 0, sizeof(r0));
    r1 = *p;
    for (int i = c->nl * 32 - 1; i >= 0; i--) {
        if (k[i / 32] >> (i % 32) & 1) {
            jp_add(c, &t, &r0, &r1);
            r0 = t;
            jp_dbl(c, &t, &r1);
            r1 = t;
        } else {
            jp_add(c, &t, &r0, &r1);
            r1 = t;
            jp_dbl(c, &t, &r0);
            r0 = t;
        }
    }
    *r = r0;
    memset(&r0, 0, sizeof(r0));
    memset(&r1, 0, sizeof(r1));
}

/* The plain x and y of p, big-endian l bytes each. 0 for the point at infinity. */
static int jp_affine(const curve_t *c, const jp_t *p, uint8_t *x, uint8_t *y, size_t l)
{
    if (jp_inf(c, p)) return 0;
    uint32_t zi[MAXE], zi2[MAXE], zi3[MAXE], a[MAXE], plain[MAXE];
    mont_pow(&c->fp, zi, p->z, c->pm2, c->nl);
    fe_mul(c, zi2, zi, zi);
    fe_mul(c, zi3, zi2, zi);
    fe_mul(c, a, p->x, zi2);
    mont_from(&c->fp, plain, a);
    bn_to_be(plain, c->nl, x, l);
    if (y) {
        fe_mul(c, a, p->y, zi3);
        mont_from(&c->fp, plain, a);
        bn_to_be(plain, c->nl, y, l);
    }
    return 1;
}

/* ECDH on P-256 (l = 32) or P-384 (l = 48): priv l bytes, the points 1 + 2l bytes, shared l bytes.
 * P-384 since 0.16.40: some of TorBox's servers take only that curve (alert 40 for X25519/P-256, 16/12). */
int x509_ecdh(int which, const uint8_t *priv, const uint8_t *peer, uint8_t *pub, uint8_t *shared)
{
    curve_t c;
    size_t l = which == 384 ? 48 : 32;
    if ((which != 256 && which != 384) || !curve_init(&c, which) || peer[0] != 4) return 0;
    jp_t g, q, r;
    memset(&q, 0, sizeof(q));
    if (!point_load(&c, q.x, q.y, peer + 1, peer + 1 + l, l)) return 0; /* the server's point must be on the curve */
    memcpy(q.z, c.one, sizeof(q.z));
    uint32_t k[MAXE] = { 0 };
    bn_from_be(k, MAXE, priv, l);
    if (bn_is_zero(k, c.nl) || bn_cmp(k, c.fn.m, c.nl) >= 0) return 0;
    memset(&g, 0, sizeof(g));
    memcpy(g.x, c.gx, sizeof(g.x));
    memcpy(g.y, c.gy, sizeof(g.y));
    memcpy(g.z, c.one, sizeof(g.z));
    jp_mul(&c, &r, &g, k);
    pub[0] = 4;
    int ok = jp_affine(&c, &r, pub + 1, pub + 1 + l, l);
    jp_mul(&c, &r, &q, k);
    ok = ok && jp_affine(&c, &r, shared, NULL, l);
    memset(k, 0, sizeof(k));
    memset(&r, 0, sizeof(r));
    return ok;
}

int x509_p256_ecdh(const uint8_t priv[32], const uint8_t peer[65], uint8_t pub[65], uint8_t shared[32])
{
    return x509_ecdh(256, priv, peer, pub, shared);
}

/* ================================================================ public keys and signatures */

static const uint8_t OID_RSA[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01 };
static const uint8_t OID_EC[] = { 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01 };
static const uint8_t OID_P256[] = { 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07 };
static const uint8_t OID_P384[] = { 0x2b, 0x81, 0x04, 0x00, 0x22 };

enum { H_SHA256 = 1, H_SHA384, H_SHA512 };

static size_t digest(int h, const uint8_t *msg, size_t n, uint8_t *out)
{
    if (h == H_SHA256) {
        sha256_t c;
        sha256_init(&c);
        sha256_update(&c, msg, n);
        sha256_final(&c, out);
        return 32;
    }
    sha512_t c;
    if (h == H_SHA384) sha384_init(&c);
    else sha512_init(&c);
    sha512_update(&c, msg, n);
    sha512_final(&c, out);
    return h == H_SHA384 ? 48 : 64;
}

static int rsa_check(const uint8_t *nbe, size_t nlen, const uint8_t *ebe, size_t elen, int h, const uint8_t *msg, size_t mlen,
                     const uint8_t *sig, size_t slen)
{
    static const uint8_t pre256[] = { 0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20 };
    static const uint8_t pre384[] = { 0x30, 0x41, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x02, 0x05, 0x00, 0x04, 0x30 };
    static const uint8_t pre512[] = { 0x30, 0x51, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x03, 0x05, 0x00, 0x04, 0x40 };
    const uint8_t *pre = h == H_SHA256 ? pre256 : h == H_SHA384 ? pre384 : pre512;
    size_t prelen = sizeof(pre256);
    while (nlen > 0 && *nbe == 0) nbe++, nlen--;
    if (nlen < 128 || nlen > 512 || slen != nlen || elen == 0 || elen > 8) return 0; /* 1024 to 4096 bits */
    mont_t m;
    if (!mont_init(&m, nbe, nlen)) return 0;
    uint32_t s[MAXL] = { 0 }, sm[MAXL], e[MAXL] = { 0 }, r[MAXL], out[MAXL];
    if (!bn_from_be(s, MAXL, sig, slen) || bn_cmp(s, m.m, m.n) >= 0) return 0;
    int en = bn_from_be(e, MAXL, ebe, elen);
    if (!en || (e[0] & 1) == 0 || (en == 1 && e[0] < 3)) return 0;
    mont_to(&m, sm, s);
    mont_pow(&m, r, sm, e, en);
    mont_from(&m, out, r);
    uint8_t em[512], d[64];
    bn_to_be(out, m.n, em, nlen);
    size_t dl = digest(h, msg, mlen, d);
    size_t tlen = prelen + dl;
    if (nlen < tlen + 11) return 0;
    size_t ps = nlen - tlen - 3;
    if (em[0] != 0 || em[1] != 1) return 0;
    for (size_t i = 0; i < ps; i++)
        if (em[2 + i] != 0xff) return 0;
    if (em[2 + ps] != 0) return 0;
    return memcmp(em + 3 + ps, pre, prelen) == 0 && memcmp(em + 3 + ps + prelen, d, dl) == 0;
}

/* The two integers of an ECDSA signature in DER */
static int ecdsa_split(const uint8_t *sig, size_t n, const uint8_t **r, size_t *rl, const uint8_t **s, size_t *sl)
{
    const uint8_t *p = sig;
    der_t seq, a, b;
    if (!der_next(&p, sig + n, &seq) || seq.tag != 0x30 || p != sig + n) return 0;
    const uint8_t *q = seq.v;
    if (!der_next(&q, seq.v + seq.len, &a) || !der_next(&q, seq.v + seq.len, &b) || q != seq.v + seq.len) return 0;
    if (a.tag != 0x02 || b.tag != 0x02 || a.len == 0 || b.len == 0) return 0;
    *r = a.v;
    *rl = a.len;
    *s = b.v;
    *sl = b.len;
    return 1;
}

typedef struct {
    int kind; /* 1 RSA, 2 EC */
    const uint8_t *n, *e;
    size_t nl, el;
    int curve;
    const uint8_t *pt;
    size_t ptl;
} pubkey_t;

static int spki_parse(const uint8_t *spki, size_t len, pubkey_t *k)
{
    const uint8_t *p = spki;
    der_t seq, alg, oid, bits;
    const uint8_t *q;
    memset(k, 0, sizeof(*k));
    if (!der_next(&p, spki + len, &seq) || seq.tag != 0x30) return 0;
    q = seq.v;
    if (!der_next(&q, seq.v + seq.len, &alg) || alg.tag != 0x30 || !der_next(&q, seq.v + seq.len, &bits) || bits.tag != 0x03 || bits.len < 2 ||
        bits.v[0] != 0)
        return 0;
    const uint8_t *a = alg.v;
    if (!der_next(&a, alg.v + alg.len, &oid)) return 0;
    if (oid_is(&oid, OID_RSA, sizeof(OID_RSA))) {
        der_t rs, ni, ei;
        const uint8_t *kp = bits.v + 1, *r;
        if (!der_next(&kp, bits.v + bits.len, &rs) || rs.tag != 0x30) return 0;
        r = rs.v;
        if (!der_next(&r, rs.v + rs.len, &ni) || !der_next(&r, rs.v + rs.len, &ei) || ni.tag != 0x02 || ei.tag != 0x02) return 0;
        k->kind = 1;
        k->n = ni.v;
        k->nl = ni.len;
        k->e = ei.v;
        k->el = ei.len;
        return 1;
    }
    if (oid_is(&oid, OID_EC, sizeof(OID_EC))) {
        der_t cv;
        if (!der_next(&a, alg.v + alg.len, &cv)) return 0;
        k->curve = oid_is(&cv, OID_P256, sizeof(OID_P256)) ? 256 : oid_is(&cv, OID_P384, sizeof(OID_P384)) ? 384 : 0;
        if (!k->curve) return 0;
        size_t l = (size_t)k->curve / 8;
        if (bits.len != 2 + 2 * l || bits.v[1] != 4) return 0;
        k->kind = 2;
        k->pt = bits.v + 2;
        k->ptl = l;
        return 1;
    }
    return 0;
}

int x509_verify_signature(const uint8_t *spki, size_t spki_len, int scheme, const uint8_t *msg, size_t msg_len, const uint8_t *sig,
                          size_t sig_len)
{
    pubkey_t k;
    if (!spki_parse(spki, spki_len, &k)) return 0;
    int h = (scheme == X509_SIG_RSA_SHA256 || scheme == X509_SIG_ECDSA_P256_SHA256)   ? H_SHA256
            : (scheme == X509_SIG_RSA_SHA384 || scheme == X509_SIG_ECDSA_P384_SHA384) ? H_SHA384
            : scheme == X509_SIG_RSA_SHA512                                          ? H_SHA512
                                                                                      : 0;
    if (!h) return 0;
    if (k.kind == 1) {
        if (scheme != X509_SIG_RSA_SHA256 && scheme != X509_SIG_RSA_SHA384 && scheme != X509_SIG_RSA_SHA512) return 0;
        return rsa_check(k.n, k.nl, k.e, k.el, h, msg, msg_len, sig, sig_len);
    }
    if (scheme != X509_SIG_ECDSA_P256_SHA256 && scheme != X509_SIG_ECDSA_P384_SHA384) return 0;
    {
        curve_t local, *cv = &local;
        if (!curve_init(cv, k.curve)) return 0;
        uint32_t qx[MAXE], qy[MAXE];
        size_t l = k.ptl;
        if (!point_load(cv, qx, qy, k.pt, k.pt + l, l)) return 0;
        uint8_t d[64];
        size_t dl = digest(h, msg, msg_len, d);
        const uint8_t *rb, *sb;
        size_t rl, sl;
        if (!ecdsa_split(sig, sig_len, &rb, &rl, &sb, &sl)) return 0;
        return ecdsa_check(cv, qx, qy, d, dl, rb, rl, sb, sl);
    }
}

/* ================================================================ certificates */

typedef struct {
    const uint8_t *der;
    size_t der_len;
    const uint8_t *tbs;
    size_t tbs_len;
    int scheme; /* how its issuer signed it (X509_SIG_*), 0 if unknown */
    const uint8_t *sig;
    size_t sig_len;
    const uint8_t *issuer, *subject;
    size_t issuer_len, subject_len;
    const uint8_t *spki;
    size_t spki_len;
    long long not_before, not_after; /* YYYYMMDDHHMMSS */
    const uint8_t *san;              /* the SubjectAltName extension's value, or NULL */
    size_t san_len;
    int is_ca, has_bc;
} cert_t;

static int time_num(const der_t *t, long long *out)
{
    char s[20];
    size_t need = t->tag == 0x17 ? 13 : 15;
    if ((t->tag != 0x17 && t->tag != 0x18) || t->len != need || t->v[need - 1] != 'Z') return 0;
    size_t k = 0;
    if (t->tag == 0x17) {
        s[0] = t->v[0] < '5' ? '2' : '1';
        s[1] = t->v[0] < '5' ? '0' : '9';
        k = 2;
    }
    for (size_t i = 0; i < need - 1; i++) {
        if (t->v[i] < '0' || t->v[i] > '9') return 0;
        s[k++] = (char)t->v[i];
    }
    s[k] = 0;
    *out = atoll(s);
    return 1;
}

static int sig_scheme(const der_t *alg)
{
    static const uint8_t rsa256[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x0b };
    static const uint8_t rsa384[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x0c };
    static const uint8_t rsa512[] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x0d };
    static const uint8_t ec256[] = { 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x04, 0x03, 0x02 };
    static const uint8_t ec384[] = { 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x04, 0x03, 0x03 };
    const uint8_t *p = alg->v;
    der_t oid;
    if (!der_next(&p, alg->v + alg->len, &oid)) return 0;
    if (oid_is(&oid, rsa256, sizeof(rsa256))) return X509_SIG_RSA_SHA256;
    if (oid_is(&oid, rsa384, sizeof(rsa384))) return X509_SIG_RSA_SHA384;
    if (oid_is(&oid, rsa512, sizeof(rsa512))) return X509_SIG_RSA_SHA512;
    if (oid_is(&oid, ec256, sizeof(ec256))) return X509_SIG_ECDSA_P256_SHA256;
    if (oid_is(&oid, ec384, sizeof(ec384))) return X509_SIG_ECDSA_P384_SHA384;
    return 0;
}

static int cert_parse(const uint8_t *der, size_t len, cert_t *c)
{
    static const uint8_t OID_SAN[] = { 0x55, 0x1d, 0x11 }, OID_BC[] = { 0x55, 0x1d, 0x13 };
    const uint8_t *p = der, *q;
    der_t cert, tbs, d, sigalg, sigbits;
    memset(c, 0, sizeof(*c));
    if (!der_next(&p, der + len, &cert) || cert.tag != 0x30 || p != der + len) return 0;
    c->der = der;
    c->der_len = len;
    q = cert.v;
    if (!der_next(&q, cert.v + cert.len, &tbs) || tbs.tag != 0x30) return 0;
    c->tbs = tbs.p;
    c->tbs_len = tbs.total;
    if (!der_next(&q, cert.v + cert.len, &sigalg) || sigalg.tag != 0x30 || !der_next(&q, cert.v + cert.len, &sigbits) || sigbits.tag != 0x03 ||
        sigbits.len < 1 || sigbits.v[0] != 0)
        return 0;
    c->scheme = sig_scheme(&sigalg);
    c->sig = sigbits.v + 1;
    c->sig_len = sigbits.len - 1;

    const uint8_t *t = tbs.v, *tend = tbs.v + tbs.len;
    if (!der_next(&t, tend, &d)) return 0;
    if (d.tag == 0xa0 && !der_next(&t, tend, &d)) return 0; /* version, then the serial number */
    if (!der_next(&t, tend, &d) || d.tag != 0x30) return 0;   /* signature algorithm */
    if (!der_next(&t, tend, &d) || d.tag != 0x30) return 0;   /* issuer */
    c->issuer = d.p;
    c->issuer_len = d.total;
    der_t val;
    if (!der_next(&t, tend, &val) || val.tag != 0x30) return 0;
    {
        const uint8_t *v = val.v;
        der_t a, b;
        if (!der_next(&v, val.v + val.len, &a) || !der_next(&v, val.v + val.len, &b) || !time_num(&a, &c->not_before) ||
            !time_num(&b, &c->not_after))
            return 0;
    }
    if (!der_next(&t, tend, &d) || d.tag != 0x30) return 0; /* subject */
    c->subject = d.p;
    c->subject_len = d.total;
    if (!der_next(&t, tend, &d) || d.tag != 0x30) return 0; /* public key */
    c->spki = d.p;
    c->spki_len = d.total;
    while (t < tend) {
        if (!der_next(&t, tend, &d)) return 0;
        if (d.tag != 0xa3) continue;
        der_t exts, ext;
        const uint8_t *e = d.v;
        if (!der_next(&e, d.v + d.len, &exts) || exts.tag != 0x30) return 0;
        const uint8_t *x = exts.v;
        while (x < exts.v + exts.len) {
            if (!der_next(&x, exts.v + exts.len, &ext) || ext.tag != 0x30) return 0;
            der_t oid, f;
            const uint8_t *y = ext.v;
            if (!der_next(&y, ext.v + ext.len, &oid)) return 0;
            if (!der_next(&y, ext.v + ext.len, &f)) return 0;
            if (f.tag == 0x01 && !der_next(&y, ext.v + ext.len, &f)) return 0; /* critical flag */
            if (f.tag != 0x04) continue;
            if (oid_is(&oid, OID_SAN, sizeof(OID_SAN))) {
                c->san = f.v;
                c->san_len = f.len;
            } else if (oid_is(&oid, OID_BC, sizeof(OID_BC))) {
                der_t bc, flag;
                const uint8_t *b = f.v;
                c->has_bc = 1;
                if (der_next(&b, f.v + f.len, &bc) && bc.tag == 0x30) {
                    const uint8_t *z = bc.v;
                    if (der_next(&z, bc.v + bc.len, &flag) && flag.tag == 0x01 && flag.len == 1) c->is_ca = flag.v[0] != 0;
                }
            }
        }
    }
    return 1;
}

static int host_matches(const char *pat, size_t pl, const char *host)
{
    size_t hl = strlen(host);
    if (pl > 2 && pat[0] == '*' && pat[1] == '.') { /* one whole label only */
        const char *dot = strchr(host, '.');
        if (!dot || dot == host) return 0;
        return strlen(dot + 1) == pl - 2 && strncasecmp(dot + 1, pat + 2, pl - 2) == 0;
    }
    return pl == hl && strncasecmp(pat, host, pl) == 0;
}

static int cert_for_host(const cert_t *c, const char *host)
{
    if (!c->san) return 0;
    const uint8_t *p = c->san;
    der_t seq, n;
    if (!der_next(&p, c->san + c->san_len, &seq) || seq.tag != 0x30) return 0;
    const uint8_t *q = seq.v;
    while (q < seq.v + seq.len) {
        if (!der_next(&q, seq.v + seq.len, &n)) return 0;
        if (n.tag == 0x82 && host_matches((const char *)n.v, n.len, host)) return 1; /* dNSName */
    }
    return 0;
}

/* ================================================================ roots */

#define MAX_ROOTS 256

typedef struct {
    cert_t c;
} root_t;

static root_t *g_roots;
static int g_nroots;
static uint8_t *g_root_pool;

static const char *find(const char *h, const char *end, const char *needle, size_t nl)
{
    for (; (size_t)(end - h) >= nl; h++)
        if (*h == *needle && memcmp(h, needle, nl) == 0) return h;
    return NULL;
}

static int b64_val(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

void x509_set_roots(const char *pem, size_t len)
{
    free(g_roots);
    free(g_root_pool);
    g_roots = calloc(MAX_ROOTS, sizeof(root_t));
    g_root_pool = malloc(len + 16);
    g_nroots = 0;
    if (!g_roots || !g_root_pool) {
        g_nroots = 0;
        return;
    }
    size_t used = 0;
    const char *p = pem, *end = pem + len;
    static const char BEGIN[] = "-----BEGIN CERTIFICATE-----", END[] = "-----END CERTIFICATE-----";
    while (g_nroots < MAX_ROOTS) {
        const char *b = find(p, end, BEGIN, sizeof(BEGIN) - 1);
        if (!b) break;
        b += sizeof(BEGIN) - 1;
        const char *e = find(b, end, END, sizeof(END) - 1);
        if (!e) break;
        uint8_t *out = g_root_pool + used;
        size_t n = 0;
        unsigned acc = 0;
        int bits = 0;
        for (const char *s = b; s < e; s++) {
            int v = b64_val((unsigned char)*s);
            if (v < 0) continue;
            acc = acc << 6 | (unsigned)v;
            bits += 6;
            if (bits >= 8) {
                bits -= 8;
                out[n++] = (uint8_t)(acc >> bits);
            }
        }
        cert_t c;
        if (cert_parse(out, n, &c)) {
            g_roots[g_nroots++].c = c;
            used += n;
        }
        p = e + sizeof(END) - 1;
    }
}

int x509_root_count(void) { return g_nroots; }

/* ================================================================ chains */

static int signed_by(const cert_t *c, const cert_t *issuer)
{
    if (!c->scheme) return 0;
    return x509_verify_signature(issuer->spki, issuer->spki_len, c->scheme, c->tbs, c->tbs_len, c->sig, c->sig_len);
}

static int same(const uint8_t *a, size_t an, const uint8_t *b, size_t bn) { return an == bn && memcmp(a, b, an) == 0; }

/* seconds since 1970 as YYYYMMDDHHMMSS (UTC), without the C library's calendar functions */
static long long to_num(long long now)
{
    long long days = now / 86400, rem = now % 86400;
    long long z = days + 719468, era = z / 146097, doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, y = yoe + era * 400;
    long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    long long d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2) y++;
    return ((((y * 100 + m) * 100 + d) * 100 + rem / 3600) * 100 + rem % 3600 / 60) * 100 + rem % 60;
}

static void say(char *why, size_t n, const char *text)
{
    if (why && n) snprintf(why, n, "%s", text);
}

int x509_verify_chain(const uint8_t *const *certs, const size_t *lens, int n, const char *host, long long now, uint8_t *spki,
                      size_t spki_n, size_t *spki_len, char *why, size_t whyn)
{
    cert_t list[10];
    if (n < 1 || n > 10) {
        say(why, whyn, "no certificate, or too many");
        return 0;
    }
    for (int i = 0; i < n; i++)
        if (!cert_parse(certs[i], lens[i], &list[i])) {
            say(why, whyn, "a certificate could not be read");
            return 0;
        }
    if (!g_nroots) {
        say(why, whyn, "no trusted roots loaded");
        return 0;
    }
    if (!cert_for_host(&list[0], host)) {
        say(why, whyn, "the certificate is for another site");
        return 0;
    }
    long long today = now > 0 ? to_num(now) : 0;
    const cert_t *cur = &list[0];
    int used[10] = { 0 };
    used[0] = 1;
    for (int depth = 0; depth < 10; depth++) {
        if (today && (today < cur->not_before || today > cur->not_after)) {
            say(why, whyn, today < cur->not_before ? "a certificate is not valid yet (is the PS4 clock right?)" : "a certificate has expired");
            return 0;
        }
        /* a root that is this very certificate, or one that signed it */
        for (int r = 0; r < g_nroots; r++) {
            const cert_t *root = &g_roots[r].c;
            if (same(root->der, root->der_len, cur->der, cur->der_len)) goto trusted;
        }
        for (int r = 0; r < g_nroots; r++) {
            const cert_t *root = &g_roots[r].c;
            if (!same(root->subject, root->subject_len, cur->issuer, cur->issuer_len)) continue;
            if (today && (today < root->not_before || today > root->not_after)) continue;
            if (signed_by(cur, root)) goto trusted;
        }
        /* otherwise one of the certificates the server sent */
        const cert_t *next = NULL;
        for (int i = 1; i < n && !next; i++) {
            if (used[i] || !same(list[i].subject, list[i].subject_len, cur->issuer, cur->issuer_len)) continue;
            if (list[i].has_bc && !list[i].is_ca) continue;
            if (signed_by(cur, &list[i])) {
                next = &list[i];
                used[i] = 1;
            }
        }
        if (!next) {
            say(why, whyn, "the certificate does not lead to a trusted root");
            return 0;
        }
        cur = next;
    }
    say(why, whyn, "the certificate chain is too long");
    return 0;
trusted:
    if (spki && spki_len) {
        if (list[0].spki_len > spki_n) {
            say(why, whyn, "the site's key is too large");
            return 0;
        }
        memcpy(spki, list[0].spki, list[0].spki_len);
        *spki_len = list[0].spki_len;
    }
    return 1;
}
