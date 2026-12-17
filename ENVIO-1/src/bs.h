#ifndef BS_H
#define BS_H
/* A pull stream of bytes: what the decoders read from and are read from. They stack: a file range, then
 * the decryption, then the decompression, then a filter. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The codes a decoder fails with (the same numbers as ZIPX_*, see zipx.h) */
enum { BS_BAD = 1, BS_UNSUPPORTED = 2, BS_IO = 5, BS_MEM = 7 };

typedef struct bs bs_t;
struct bs {
    /* Gives 1..n bytes, 0 at the end, -1 on failure (code and err say why) */
    long (*read)(bs_t *s, uint8_t *buf, size_t n);
    void (*close)(bs_t *s); /* frees it, and the stream it reads from */
    /* Optional: skips n bytes without reading them. Returns how many were skipped, or -1 */
    long long (*skip)(bs_t *s, uint64_t n);
    int code;
    char err[96];
};

static inline long bs_fail(bs_t *s, int code, const char *why)
{
    s->code = code;
    size_t n = strlen(why);
    if (n >= sizeof(s->err)) n = sizeof(s->err) - 1;
    memcpy(s->err, why, n);
    s->err[n] = 0;
    return -1;
}

/* Copies the failure of an inner stream */
static inline long bs_pass(bs_t *s, const bs_t *from)
{
    s->code = from->code;
    memcpy(s->err, from->err, sizeof(s->err));
    return -1;
}

/* Reads exactly n bytes: n, or fewer at the end, or -1 */
static inline long bs_read_full(bs_t *s, uint8_t *buf, size_t n)
{
    size_t got = 0;
    while (got < n) {
        long r = s->read(s, buf + got, n - got);
        if (r < 0) return -1;
        if (r == 0) break;
        got += (size_t)r;
    }
    return (long)got;
}

/* Throws away n bytes. Returns 1 when they were all there. */
static inline int bs_skip(bs_t *s, uint64_t n)
{
    static uint8_t tmp[8192]; /* one thread reads archives at a time */
    if (s->skip) {
        long long k = s->skip(s, n);
        return k >= 0 && (uint64_t)k == n;
    }
    while (n) {
        long r = s->read(s, tmp, n < sizeof(tmp) ? (size_t)n : sizeof(tmp));
        if (r <= 0) return 0;
        n -= (uint64_t)r;
    }
    return 1;
}

static inline void bs_close(bs_t *s)
{
    if (s) s->close(s);
}

/* Decoders (inflate.c, lzma.c). They take ownership of src. NULL on a failed allocation. */
bs_t *inflate_open(bs_t *src);                              /* raw deflate */
bs_t *lzma_open(bs_t *src, const uint8_t props[5], uint64_t usize, size_t dict_max); /* usize may be UINT64_MAX when unknown */
bs_t *lzma2_open(bs_t *src, uint8_t dict_prop, size_t dict_max);
enum { BCJ_X86 = 1, BCJ_PPC, BCJ_IA64, BCJ_ARM, BCJ_ARMT, BCJ_SPARC, BCJ_ARM64 };
bs_t *bcj_open(bs_t *src, int kind);
bs_t *delta_open(bs_t *src, int distance);
/* Reads what is left in the input of an inflate stream that has ended (for the 8 bytes after a gzip body) */
size_t inflate_tail(bs_t *s, uint8_t *out, size_t n);
/* Lends a stream: closing the loan leaves it open */
bs_t *borrow_open(bs_t *src);
/* Stops a stream after n bytes */
bs_t *limit_open(bs_t *src, uint64_t n);
#endif
