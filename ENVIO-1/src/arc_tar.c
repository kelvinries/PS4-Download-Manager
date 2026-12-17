/* .tar, .tar.gz (.tgz), .tar.xz (.txz), and a lone .gz or .xz file. */
#include "arcx.h"
#include "crypt.h"
#include "readahead.h"

#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- gzip */

typedef struct {
    bs_t b, *inf;
    uint32_t crc;
    uint64_t size;
    int done;
    char name[256];
} gz_t;

static long gz_read(bs_t *b, uint8_t *buf, size_t n)
{
    gz_t *g = (gz_t *)b;
    if (g->done) return 0;
    long r = g->inf->read(g->inf, buf, n);
    if (r < 0) return bs_pass(b, g->inf);
    if (r > 0) {
        g->crc = crc32_update(g->crc, buf, (size_t)r);
        g->size += (uint64_t)r;
        return r;
    }
    uint8_t t[8];
    g->done = 1;
    if (inflate_tail(g->inf, t, 8) != 8) return bs_fail(b, BS_BAD, "the gzip data is cut short");
    uint32_t crc = (uint32_t)(t[0] | t[1] << 8 | t[2] << 16 | (uint32_t)t[3] << 24);
    uint32_t sz = (uint32_t)(t[4] | t[5] << 8 | t[6] << 16 | (uint32_t)t[7] << 24);
    if (crc != g->crc || sz != (uint32_t)g->size) return bs_fail(b, BS_BAD, "the gzip data is damaged (checksum)");
    return 0;
}

static void gz_close(bs_t *b)
{
    gz_t *g = (gz_t *)b;
    bs_close(g->inf);
    free(g);
}

/* Takes src (also when it fails, NULL with *code set) */
static bs_t *gz_open(bs_t *src, int *code, char *why, size_t whyn, char *name, size_t namen)
{
    uint8_t h[10];
    *code = BS_BAD;
    if (bs_read_full(src, h, 10) != 10 || h[0] != 0x1f || h[1] != 0x8b || h[2] != 8) {
        snprintf(why, whyn, "this is not a gzip file");
        bs_close(src);
        return NULL;
    }
    if (h[3] & 4) {
        uint8_t x[2];
        if (bs_read_full(src, x, 2) != 2 || !bs_skip(src, (uint64_t)(x[0] | x[1] << 8))) goto cut;
    }
    for (int f = 8; f <= 16; f <<= 1) {
        if (!(h[3] & f)) continue;
        size_t k = 0;
        uint8_t c;
        for (;;) {
            if (bs_read_full(src, &c, 1) != 1) goto cut;
            if (c == 0) break;
            if (f == 8 && k + 1 < namen && name) name[k++] = (char)c;
        }
        if (f == 8 && name && namen) name[k] = 0;
    }
    if ((h[3] & 2) && !bs_skip(src, 2)) goto cut;
    gz_t *g = calloc(1, sizeof(*g));
    bs_t *inf = inflate_open(src);
    if (!g || !inf) {
        free(g);
        if (inf) inf->close(inf);
        else bs_close(src);
        *code = BS_MEM;
        return NULL;
    }
    g->inf = inf;
    g->b.read = gz_read;
    g->b.close = gz_close;
    return &g->b;
cut:
    snprintf(why, whyn, "the gzip header is cut short");
    bs_close(src);
    return NULL;
}

/* ---------------------------------------------------------------- xz */

typedef struct {
    bs_t b, *src;     /* what is read from, counted */
    uint64_t got;
} cnt_t;

static long cnt_read(bs_t *b, uint8_t *buf, size_t n)
{
    cnt_t *c = (cnt_t *)b;
    long r = c->src->read(c->src, buf, n);
    if (r < 0) return bs_pass(b, c->src);
    c->got += (uint64_t)r;
    return r;
}

static void cnt_close(bs_t *b) { free(b); }

typedef struct {
    bs_t b, *src;       /* the file, owned */
    cnt_t *cnt;         /* counts what the block decoder takes from src (not owned) */
    bs_t *chain;        /* decoding the current block, or NULL */
    int check;          /* kind of check: 0 none, 1 crc32, 4 crc64, 10 sha256 */
    uint32_t c32;
    uint64_t c64;
    uint64_t hdr;       /* the size of the block header */
    int started, finished;
} xz_t;

static int rd(bs_t *s, uint8_t *p, size_t n) { return bs_read_full(s, p, n) == (long)n; }

static int varint(bs_t *s, uint64_t *v, size_t *used)
{
    uint64_t r = 0;
    for (int i = 0; i < 9; i++) {
        uint8_t c;
        if (!rd(s, &c, 1)) return 0;
        if (used) (*used)++;
        r |= (uint64_t)(c & 0x7F) << (7 * i);
        if (!(c & 0x80)) {
            *v = r;
            return 1;
        }
    }
    return 0;
}

static int vint_mem(const uint8_t *p, size_t n, size_t *pos, uint64_t *v)
{
    uint64_t r = 0;
    for (int i = 0; i < 9; i++) {
        if (*pos >= n) return 0;
        uint8_t c = p[(*pos)++];
        r |= (uint64_t)(c & 0x7F) << (7 * i);
        if (!(c & 0x80)) {
            *v = r;
            return 1;
        }
    }
    return 0;
}

static long xz_fail(xz_t *x, const char *why) { return bs_fail(&x->b, BS_BAD, why); }

static int check_size(int c) { return c == 0 ? 0 : c == 1 ? 4 : c == 4 ? 8 : c == 10 ? 32 : c <= 3 ? 4 : c <= 6 ? 8 : c <= 9 ? 16 : c <= 12 ? 32 : c <= 15 ? 64 : 0; }

/* Reads a stream header (after its first byte was checked, if first >= 0). */
static long xz_stream_header(xz_t *x, int have_first)
{
    uint8_t h[12];
    if (have_first) h[0] = 0xFD;
    if (!rd(x->src, h + (have_first ? 1 : 0), have_first ? 11 : 12)) return xz_fail(x, "the xz data is cut short");
    static const uint8_t magic[6] = { 0xFD, '7', 'z', 'X', 'Z', 0 };
    if (memcmp(h, magic, 6)) return xz_fail(x, "this is not an xz file");
    if (crc32_update(0, h + 6, 2) != (uint32_t)(h[8] | h[9] << 8 | h[10] << 16 | (uint32_t)h[11] << 24)) return xz_fail(x, "the xz header is damaged");
    x->check = h[7] & 15;
    if (h[6] != 0 || (h[7] & 0xF0)) return bs_fail(&x->b, BS_UNSUPPORTED, "this xz file uses a feature that is not supported");
    return 0;
}

/* Begins the next block, or finishes the stream. 1: a block is ready, 0: the end, -1: failure */
static int xz_next_block(xz_t *x)
{
    uint8_t first;
    if (!x->started) {
        if (xz_stream_header(x, 0) < 0) return -1;
        x->started = 1;
    }
    if (!rd(x->src, &first, 1)) {
        xz_fail(x, "the xz data is cut short");
        return -1;
    }
    if (first == 0) { /* the index: skip it, then the footer */
        uint64_t nrec, v;
        size_t used = 1;
        if (!varint(x->src, &nrec, &used)) goto cut;
        for (uint64_t i = 0; i < nrec * 2; i++)
            if (!varint(x->src, &v, &used)) goto cut;
        if (!bs_skip(x->src, (4 - used % 4) % 4 + 4 + 12)) goto cut;
        /* padding, then maybe another stream */
        for (;;) {
            uint8_t c;
            long r = bs_read_full(x->src, &c, 1);
            if (r < 0) return bs_pass(&x->b, x->src), -1;
            if (r == 0) return 0;
            if (c == 0) continue;
            if (c != 0xFD) {
                xz_fail(x, "there is something after the xz data");
                return -1;
            }
            if (xz_stream_header(x, 1) < 0) return -1;
            if (!rd(x->src, &first, 1)) goto cut;
            if (first == 0) {
                x->started = 1;
                continue; /* an empty stream: its index follows; handled by looping through here again */
            }
            break;
        }
    }
    {
        size_t hs = ((size_t)first + 1) * 4;
        uint8_t h[1024];
        if (hs < 12 || hs > sizeof(h)) return xz_fail(x, "bad xz block"), -1;
        h[0] = first;
        if (!rd(x->src, h + 1, hs - 1)) goto cut;
        if (crc32_update(0, h, hs - 4) != (uint32_t)(h[hs - 4] | h[hs - 3] << 8 | h[hs - 2] << 16 | (uint32_t)h[hs - 1] << 24)) return xz_fail(x, "an xz block header is damaged"), -1;
        size_t pos = 2;
        uint64_t v;
        int nf = (h[1] & 3) + 1;
        if (h[1] & 0x40 && !vint_mem(h, hs - 4, &pos, &v)) return xz_fail(x, "bad xz block"), -1;
        if (h[1] & 0x80 && !vint_mem(h, hs - 4, &pos, &v)) return xz_fail(x, "bad xz block"), -1;
        uint64_t id[4], psz[4];
        size_t poff[4];
        for (int i = 0; i < nf; i++) {
            if (!vint_mem(h, hs - 4, &pos, &id[i]) || !vint_mem(h, hs - 4, &pos, &psz[i]) || pos + psz[i] > hs - 4) return xz_fail(x, "bad xz block"), -1;
            poff[i] = pos;
            pos += (size_t)psz[i];
        }
        if (id[nf - 1] != 0x21 || psz[nf - 1] != 1) return bs_fail(&x->b, BS_UNSUPPORTED, "this xz file uses a filter that is not supported"), -1;
        x->cnt->got = 0;
        bs_t *c = borrow_open(&x->cnt->b);
        if (!c) return bs_fail(&x->b, BS_MEM, "out of memory"), -1;
        bs_t *loan = c;
        c = lzma2_open(loan, h[poff[nf - 1]], (size_t)256 << 20);
        if (!c) {
            loan->close(loan);
            return bs_fail(&x->b, BS_MEM, "out of memory (the dictionary of this xz file is too large)"), -1;
        }
        for (int i = nf - 2; i >= 0 && c; i--) {
            bs_t *n = NULL;
            if (id[i] == 3 && psz[i] == 1) n = delta_open(c, h[poff[i]] + 1);
            else if (id[i] >= 4 && id[i] <= 0xA && psz[i] == 0) {
                static const int kinds[] = { 0, 0, 0, 0, BCJ_X86, BCJ_PPC, BCJ_IA64, BCJ_ARM, BCJ_ARMT, BCJ_SPARC, BCJ_ARM64 };
                n = bcj_open(c, kinds[id[i]]);
            } else {
                c->close(c);
                return bs_fail(&x->b, BS_UNSUPPORTED, "this xz file uses a filter that is not supported"), -1;
            }
            if (!n) {
                c->close(c);
                return bs_fail(&x->b, BS_MEM, "out of memory"), -1;
            }
            c = n;
        }
        x->chain = c;
        x->hdr = hs;
        x->c32 = 0;
        x->c64 = 0;
        return 1;
    }
cut:
    xz_fail(x, "the xz data is cut short");
    return -1;
}

static long xz_read(bs_t *b, uint8_t *buf, size_t n)
{
    xz_t *x = (xz_t *)b;
    for (;;) {
        if (x->finished) return 0;
        if (!x->chain) {
            int r = xz_next_block(x);
            if (r < 0) return -1;
            if (r == 0) {
                x->finished = 1;
                return 0;
            }
        }
        long r = x->chain->read(x->chain, buf, n);
        if (r < 0) return bs_pass(b, x->chain);
        if (r > 0) {
            if (x->check == 1) x->c32 = crc32_update(x->c32, buf, (size_t)r);
            else if (x->check == 4) x->c64 = crc64_update(x->c64, buf, (size_t)r);
            return r;
        }
        /* the block is done: padding and the check */
        size_t pad = (4 - x->cnt->got % 4) % 4, cs = (size_t)check_size(x->check);
        uint8_t t[64];
        x->chain->close(x->chain);
        x->chain = NULL;
        if (!rd(x->src, t, pad + cs)) return xz_fail(x, "the xz data is cut short");
        if (x->check == 1 && x->c32 != (uint32_t)(t[pad] | t[pad + 1] << 8 | t[pad + 2] << 16 | (uint32_t)t[pad + 3] << 24))
            return xz_fail(x, "the xz data is damaged (checksum)");
        if (x->check == 4) {
            uint64_t want = 0;
            for (int i = 7; i >= 0; i--) want = want << 8 | t[pad + (size_t)i];
            if (want != x->c64) return xz_fail(x, "the xz data is damaged (checksum)");
        }
    }
}

static void xz_close(bs_t *b)
{
    xz_t *x = (xz_t *)b;
    if (x->chain) x->chain->close(x->chain);
    bs_close(x->src);
    free(x->cnt);
    free(x);
}

static bs_t *xz_open(bs_t *src)
{
    xz_t *x = calloc(1, sizeof(*x));
    cnt_t *c = calloc(1, sizeof(*c));
    if (!x || !c) {
        free(x); free(c); bs_close(src);
        return NULL;
    }
    c->src = src;
    c->b.read = cnt_read;
    c->b.close = cnt_close;
    x->cnt = c;
    x->src = src;
    x->b.read = xz_read;
    x->b.close = xz_close;
    return &x->b;
}

/* The size an .xz file unpacks to, from its index (0 if it can't be told) */
static long long xz_unpacked_size(vfile_t *vf)
{
    long long size = vf_size(vf);
    uint8_t f[12];
    if (size < 32) return 0;
    long long end = size;
    uint8_t zero;
    while (end > 12 && vf_read_at(vf, &zero, 1, end - 1) && zero == 0) end--;
    if (!vf_read_at(vf, f, 12, end - 12) || f[10] != 'Y' || f[11] != 'Z') return 0;
    long long back = ((long long)(f[4] | f[5] << 8 | f[6] << 16 | (uint32_t)f[7] << 24) + 1) * 4;
    long long start = end - 12 - back;
    if (start < 12 || back > (1 << 24)) return 0;
    uint8_t *idx = malloc((size_t)back);
    long long total = 0;
    if (idx && vf_read_at(vf, idx, (size_t)back, start) && idx[0] == 0) {
        size_t pos = 1;
        uint64_t n, a, u;
        if (vint_mem(idx, (size_t)back, &pos, &n)) {
            for (uint64_t i = 0; i < n; i++) {
                if (!vint_mem(idx, (size_t)back, &pos, &a) || !vint_mem(idx, (size_t)back, &pos, &u)) {
                    total = 0;
                    break;
                }
                total += (long long)u;
            }
        }
    }
    free(idx);
    return total;
}

/* ---------------------------------------------------------------- tar */

typedef struct {
    arcx_t a;
    int kind, single;
    char path[1100];
    bs_t *s;
    uint64_t data_left, pad;
    int given, finished;
    char single_name[256];
    char name_override[1100];
    uint64_t size_override;
    int has_size_override;
} tar_t;

static uint64_t octal(const uint8_t *p, size_t n, int *ok)
{
    uint64_t v = 0;
    if (p[0] & 0x80) { /* base 256 (GNU) */
        v = p[0] & 0x7F;
        for (size_t i = 1; i < n; i++) v = v << 8 | p[i];
        return v;
    }
    size_t i = 0;
    while (i < n && (p[i] == ' ' || p[i] == 0)) i++;
    for (; i < n && p[i] >= '0' && p[i] <= '7'; i++) v = v * 8 + (uint64_t)(p[i] - '0');
    for (; i < n; i++)
        if (p[i] != ' ' && p[i] != 0) *ok = 0;
    return v;
}

static int tar_checksum_ok(const uint8_t *h)
{
    uint32_t sum = 0, ssum = 0;
    int ok = 1;
    for (int i = 0; i < 512; i++) {
        uint8_t c = (i >= 148 && i < 156) ? ' ' : h[i];
        sum += c;
        ssum += (uint32_t)(int8_t)c;
    }
    uint64_t want = octal(h + 148, 8, &ok);
    return ok && (want == sum || want == (uint32_t)ssum);
}

static int is_zero_block(const uint8_t *h)
{
    for (int i = 0; i < 512; i++)
        if (h[i]) return 0;
    return 1;
}

static bs_t *tar_stream(tar_t *t, int *code, char *why, size_t whyn)
{
    bs_t *s = vf_range(t->a.vf, 0, vf_size(t->a.vf));
    *code = BS_MEM;
    if (!s) return NULL;
    s = readahead_open(s, 256 * 1024); /* reads ahead while gzip/xz/the tar parsing run on what came before */
    if (t->kind == TAR_GZ) return gz_open(s, code, why, whyn, t->single_name, sizeof(t->single_name));
    if (t->kind == TAR_XZ) return xz_open(s);
    return s;
}

static void pax_apply(tar_t *t, const uint8_t *d, size_t n)
{
    size_t i = 0;
    while (i < n) {
        size_t len = 0, j = i;
        while (j < n && d[j] >= '0' && d[j] <= '9') len = len * 10 + (size_t)(d[j++] - '0');
        if (j >= n || d[j] != ' ' || len == 0 || i + len > n) break;
        const uint8_t *rec = d + j + 1;
        size_t rl = len - (j + 1 - i);
        if (rl && rec[rl - 1] == '\n') rl--;
        const uint8_t *eq = memchr(rec, '=', rl);
        if (eq) {
            size_t kl = (size_t)(eq - rec), vl = rl - kl - 1;
            if (kl == 4 && !memcmp(rec, "path", 4) && vl < sizeof(t->name_override)) {
                memcpy(t->name_override, eq + 1, vl);
                t->name_override[vl] = 0;
            } else if (kl == 4 && !memcmp(rec, "size", 4)) {
                char tmp[32] = { 0 };
                memcpy(tmp, eq + 1, vl < 31 ? vl : 31);
                t->size_override = strtoull(tmp, NULL, 10);
                t->has_size_override = 1;
            }
        }
        i += len;
    }
}

static int tar_next(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn)
{
    tar_t *t = (tar_t *)a;
    uint8_t h[512];
    *code = ZIPX_BAD;
    if (t->single) {
        if (t->given) return 0;
        t->given = 1;
        memset(e, 0, sizeof(*e));
        snprintf(e->name, sizeof(e->name), "%s", t->single_name);
        e->usize = (uint64_t)(a->unpacked > 0 ? a->unpacked : 0);
        return 1;
    }
    if (t->finished) return 0;
    if (t->data_left + t->pad && !bs_skip(t->s, t->data_left + t->pad)) {
        if (t->s->code) {
            *code = t->s->code;
            arcx_say(err, errn, t->s->err);
        } else {
            arcx_say(err, errn, "the tar archive is cut short");
        }
        return -1;
    }
    t->data_left = t->pad = 0;
    t->name_override[0] = 0;
    t->has_size_override = 0;
    for (;;) {
        long r = bs_read_full(t->s, h, 512);
        if (r < 0) {
            *code = t->s->code;
            arcx_say(err, errn, t->s->err);
            return -1;
        }
        if (r == 0 || is_zero_block(h)) {
            t->finished = 1;
            /* read to the end, so that the check of a .gz or .xz is made */
            if (r != 0 || t->kind != TAR_PLAIN) {
                static uint8_t sink[4096];
                long k;
                while ((k = t->s->read(t->s, sink, sizeof(sink))) > 0) {}
                if (k < 0) {
                    *code = t->s->code;
                    arcx_say(err, errn, t->s->err);
                    return -1;
                }
            }
            return 0;
        }
        if (r != 512) {
            arcx_say(err, errn, "the tar archive is cut short");
            return -1;
        }
        if (!tar_checksum_ok(h)) {
            arcx_say(err, errn, "damaged tar header");
            return -1;
        }
        int ok = 1;
        uint64_t size = octal(h + 124, 12, &ok);
        char type = (char)h[156];
        if (t->has_size_override && type != 'x' && type != 'g' && type != 'L' && type != 'K') size = t->size_override;
        if (type == 'x' || type == 'g' || type == 'L' || type == 'K') {
            if (size > (1u << 20)) {
                arcx_say(err, errn, "damaged tar header");
                return -1;
            }
            uint8_t *d = malloc((size_t)size + 1);
            if (!d) {
                *code = ZIPX_MEM;
                return -1;
            }
            if (bs_read_full(t->s, d, (size_t)size) != (long)size || !bs_skip(t->s, (512 - size % 512) % 512)) {
                free(d);
                arcx_say(err, errn, "the tar archive is cut short");
                return -1;
            }
            d[size] = 0;
            if (type == 'x') pax_apply(t, d, (size_t)size);
            else if (type == 'L') snprintf(t->name_override, sizeof(t->name_override), "%s", (char *)d);
            free(d);
            continue;
        }
        if (type == 'S') {
            *code = ZIPX_UNSUPPORTED;
            arcx_say(err, errn, "tar archives with sparse files are not supported");
            return -1;
        }
        memset(e, 0, sizeof(*e));
        if (t->name_override[0]) {
            snprintf(e->name, sizeof(e->name), "%s", t->name_override);
        } else {
            char name[101], prefix[156];
            memcpy(name, h, 100);
            name[100] = 0;
            memcpy(prefix, h + 345, 155);
            prefix[155] = 0;
            if (!memcmp(h + 257, "ustar", 5) && prefix[0]) snprintf(e->name, sizeof(e->name), "%s/%s", prefix, name);
            else snprintf(e->name, sizeof(e->name), "%s", name);
        }
        e->dir = type == '5' || (type != '1' && type != '2' && strlen(e->name) && e->name[strlen(e->name) - 1] == '/' && size == 0);
        e->link = type == '1' || type == '2' || type == '3' || type == '4' || type == '6' || type == 'V' || type == 'D';
        e->usize = (e->dir || e->link) ? 0 : size;
        t->data_left = (type == '1' || type == '2') ? 0 : size; /* a link has no data of its own */
        t->pad = t->data_left ? (512 - t->data_left % 512) % 512 : 0;
        return 1;
    }
}

static int tar_extract(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn)
{
    tar_t *t = (tar_t *)a;
    static uint8_t buf[256 * 1024];
    (void)errn;
    for (;;) {
        size_t want = sizeof(buf);
        if (!t->single) {
            if (t->data_left == 0) return ZIPX_OK;
            if (want > t->data_left) want = (size_t)t->data_left;
        }
        long r = t->s->read(t->s, buf, want);
        if (r < 0) {
            arcx_say(err, errn, t->s->err);
            return t->s->code;
        }
        if (r == 0) {
            if (t->single) return ZIPX_OK;
            arcx_say(err, errn, "the tar archive is cut short");
            return ZIPX_BAD;
        }
        if (!t->single) t->data_left -= (uint64_t)r;
        if (!sink(ctx, buf, (size_t)r)) return ZIPX_SINK;
    }
}

static void tar_close(arcx_t *a)
{
    tar_t *t = (tar_t *)a;
    bs_close(t->s);
    vf_close(a->vf);
    free(t);
}

static const struct arcx_ops tar_ops = { tar_next, tar_extract, tar_close };

static const char *base_of(const char *p)
{
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

arcx_t *tar_open(vfile_t *vf, const char *path, int kind, const char *password, int *code, char *err, size_t errn)
{
    tar_t *t = calloc(1, sizeof(*t));
    (void)password;
    *code = ZIPX_MEM;
    if (!t) {
        vf_close(vf);
        return NULL;
    }
    t->a.ops = &tar_ops;
    t->a.vf = vf;
    t->kind = kind;
    snprintf(t->path, sizeof(t->path), "%s", path);
    t->s = tar_stream(t, code, err, errn);
    if (!t->s) {
        if (err && errn && !err[0]) arcx_say(err, errn, "out of memory");
        tar_close(&t->a);
        return NULL;
    }
    /* is it a tar? the first block says */
    uint8_t h[512];
    long r = bs_read_full(t->s, h, 512);
    if (r < 0) {
        *code = t->s->code;
        arcx_say(err, errn, t->s->err);
        tar_close(&t->a);
        return NULL;
    }
    int is_tar = r == 512 && !is_zero_block(h) && tar_checksum_ok(h);
    if (kind == TAR_PLAIN && !is_tar) {
        *code = ZIPX_BAD;
        arcx_say(err, errn, "this is not a archive that can be opened (not a tar file)");
        tar_close(&t->a);
        return NULL;
    }
    bs_close(t->s);
    t->s = tar_stream(t, code, err, errn);
    if (!t->s) {
        tar_close(&t->a);
        return NULL;
    }
    if (kind == TAR_GZ) {
        /* the name inside the gzip, or the file name without .gz */
    }
    if (!is_tar) {
        t->single = 1;
        const char *b = base_of(path);
        char nm[256];
        snprintf(nm, sizeof(nm), "%s", b);
        size_t n = strlen(nm);
        if (n > 3 && !strcasecmp(nm + n - 3, ".gz")) nm[n - 3] = 0;
        else if (n > 3 && !strcasecmp(nm + n - 3, ".xz")) nm[n - 3] = 0;
        else if (n > 4 && !strcasecmp(nm + n - 4, ".tgz")) nm[n - 4] = 0;
        else if (n > 4 && !strcasecmp(nm + n - 4, ".txz")) nm[n - 4] = 0;
        snprintf(t->single_name, sizeof(t->single_name), "%s", nm[0] ? nm : "file");
        long long csz = vf_size(vf), est = 0;
        if (kind == TAR_XZ) {
            est = xz_unpacked_size(vf);
        } else {
            uint8_t tail[4];
            if (vf_read_at(vf, tail, 4, csz - 4)) {
                est = (long long)(tail[0] | tail[1] << 8 | tail[2] << 16 | (uint32_t)tail[3] << 24);
                while (est < csz) est += 4294967296LL;
            }
        }
        t->a.unpacked = est ? est : csz * 3;
        t->a.largest = 0;
        return &t->a;
    }
    /* a tar: for a plain one the list is read now, for the size and the checks; a compressed one gives an estimate */
    if (kind == TAR_PLAIN) {
        static arcx_entry_t e;
        int rc, c2;
        char w2[160] = "";
        long long total = 0, largest = 0;
        while ((rc = tar_next(&t->a, &e, &c2, w2, sizeof(w2))) > 0) {
            total += (long long)e.usize;
            if ((long long)e.usize > largest) largest = (long long)e.usize;
        }
        if (rc < 0) {
            *code = c2;
            arcx_say(err, errn, w2);
            tar_close(&t->a);
            return NULL;
        }
        t->a.unpacked = total;
        t->a.largest = largest;
        bs_close(t->s);
        t->s = tar_stream(t, code, err, errn);
        t->data_left = t->pad = 0;
        t->finished = 0;
        if (!t->s) {
            tar_close(&t->a);
            return NULL;
        }
    } else {
        long long csz = vf_size(vf), est = 0;
        if (kind == TAR_XZ) {
            est = xz_unpacked_size(vf);
        } else {
            uint8_t tail[4];
            if (vf_read_at(vf, tail, 4, csz - 4)) {
                est = (long long)(tail[0] | tail[1] << 8 | tail[2] << 16 | (uint32_t)tail[3] << 24);
                while (est < csz) est += 4294967296LL;
            }
        }
        t->a.unpacked = est ? est : csz * 3;
        t->a.largest = 0;
    }
    return &t->a;
}
