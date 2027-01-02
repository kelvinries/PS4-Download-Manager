/* .rar, the RAR 5 format: the blocks, volumes (.part1.rar ...), AES-256 for the headers and for the files, and
 * the decompression (LZ with Huffman tables and the E8/E8E9, ARM and delta filters). */
#include "bigmem.h"
#include "util.h"
#include "arcx.h"
#include "log.h"
#include "crypt.h"
#include "readahead.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define DICT_MAX   ((uint64_t)256 << 20)
#define FILT_MAX   0x400000u
#define CHUNK      (1u << 20)
#define MAX_FILTS  2048

/* one piece of a file's data, in one volume. An encrypted file split over volumes has a header (with its own IV, and
 * its own salt) in every volume: each piece is encrypted on its own, CBC starting again from the piece's IV. */
typedef struct {
    long long off, len;
    uint8_t iv[16], salt[16];
    int lg2;
} seg_t;

typedef struct {
    char *name;
    int dir, link, solid, method, ver, enc, tweaked, has_check, lg2, crc_def;
    int rar4;           /* this entry came from a RAR 4 (older format) archive */
    int unk;            /* the header says the unpacked size is not known (0x0008): the data goes on until its own end */
    uint64_t usize, dict;
    uint32_t crc;
    uint8_t salt[16], iv[16], check[12];
    seg_t *seg;
    int nseg;
} rent_t;

/* ---------------------------------------------------------------- Huffman, the bits taken from the top of each byte */

#define FASTB 10
typedef struct {
    uint16_t fast[1 << FASTB];
    uint16_t count[16];
    uint16_t sym[320];
    int n;
} huff_t;

static int huff_build(huff_t *h, const uint8_t *len, int n)
{
    uint16_t offs[17];
    uint32_t code = 0;
    memset(h, 0, sizeof(*h));
    h->n = n;
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (int l = 1; l < 16; l++) offs[l + 1] = (uint16_t)(offs[l] + h->count[l]);
    int left = 1;
    for (int l = 1; l < 16; l++) {
        left = (left << 1) - h->count[l];
        if (left < 0) return 0;
    }
    uint16_t o2[17];
    memcpy(o2, offs, sizeof(o2));
    for (int i = 0; i < n; i++)
        if (len[i]) h->sym[o2[len[i]]++] = (uint16_t)i;
    int idx = 0;
    for (int l = 1; l <= 15; l++) {
        for (int k = 0; k < h->count[l]; k++, idx++) {
            if (l <= FASTB) {
                uint32_t c = code + (uint32_t)k;
                uint32_t base = c << (FASTB - l);
                for (uint32_t f = 0; f < (1u << (FASTB - l)); f++)
                    if (base + f < (1u << FASTB)) h->fast[base + f] = (uint16_t)((l << 9) | h->sym[idx]);
            }
        }
        code = (code + h->count[l]) << 1;
    }
    return 1;
}

/* ---------------------------------------------------------------- the decoder */

typedef struct {
    uint64_t start;
    uint32_t len;
    int type, ch;
} filt_t;

typedef struct {
    bs_t b, *src;       /* what is read: the packed data of the file */
    uint8_t *ib;
    size_t ip, ie;
    int eof;
    uint64_t acc;
    int nacc;
    uint64_t bitpos, in_bits;
    uint8_t *win;
    size_t wsize, wpos;
    uint64_t total, emitted, fbase, usize, dict;
    huff_t ld, dd, ldd, rd;
    int dc;
    uint32_t old[4], last_len;
    int tables_ok, in_block, last_block, done, started, ver;
    uint64_t block_end_bits;
    filt_t f[MAX_FILTS];
    int nf;
    uint8_t *fbuf;
    size_t fb_len, fb_pos;
} r5_t;

static int refill_bits(r5_t *d)
{
    while (d->nacc <= 56) {
        if (d->ip == d->ie) {
            if (!d->eof) {
                long r = d->src->read(d->src, d->ib, 64 * 1024);
                if (r < 0) {
                    bs_pass(&d->b, d->src);
                    return 0;
                }
                if (r == 0) d->eof = 1;
                else {
                    d->ip = 0;
                    d->ie = (size_t)r;
                }
            }
            if (d->eof) { /* zeros after the end; the position says when they were used */
                d->nacc += 8;
                continue;
            }
        }
        d->acc |= (uint64_t)d->ib[d->ip++] << (56 - d->nacc);
        d->nacc += 8;
        d->in_bits += 8;
    }
    return 1;
}

static inline uint32_t peek(r5_t *d, int n) { return (uint32_t)(d->acc >> (64 - n)); }
static inline void eat(r5_t *d, int n)
{
    d->acc <<= n;
    d->nacc -= n;
    d->bitpos += (uint64_t)n;
}

/* -1 for no such code, -2 if the input failed */
static int sym(r5_t *d, const huff_t *h)
{
    if (d->nacc < 32 && !refill_bits(d)) return -2;
    uint16_t f = h->fast[peek(d, FASTB)];
    if (f) {
        eat(d, f >> 9);
        return f & 511;
    }
    uint32_t bits = peek(d, 15);
    int code = 0, first = 0, index = 0;
    for (int l = 1; l <= 15; l++) {
        code |= (int)((bits >> (15 - l)) & 1);
        int c = h->count[l];
        if (code - c < first) {
            eat(d, l);
            return h->sym[index + (code - first)];
        }
        index += c;
        first += c;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static int overrun(r5_t *d) { return d->bitpos > d->in_bits; }

static long r5_bad(r5_t *d, const char *why) { return bs_fail(&d->b, BS_BAD, why); }

static long read_tables(r5_t *d)
{
    uint8_t bl[20], table[446];
    int tsize = 306 + d->dc + 16 + 44;
    if (d->nacc < 32 && !refill_bits(d)) return -1;
    eat(d, (int)((8 - d->bitpos % 8) % 8));
    for (int i = 0; i < 20; i++) {
        if (d->nacc < 32 && !refill_bits(d)) return -1;
        int l = (int)peek(d, 4);
        eat(d, 4);
        if (l == 15) {
            int z = (int)peek(d, 4);
            eat(d, 4);
            if (z == 0) bl[i] = 15;
            else {
                z += 2;
                while (z-- > 0 && i < 20) bl[i++] = 0;
                i--;
            }
        } else {
            bl[i] = (uint8_t)l;
        }
    }
    huff_t bd;
    if (!huff_build(&bd, bl, 20)) return r5_bad(d, "bad RAR table");
    for (int i = 0; i < tsize;) {
        int n = sym(d, &bd);
        if (n == -2) return -1;
        if (n < 0 || overrun(d)) return r5_bad(d, "bad RAR table");
        if (n < 16) {
            table[i++] = (uint8_t)n;
            continue;
        }
        int cnt;
        if (d->nacc < 32 && !refill_bits(d)) return -1;
        if (n == 16 || n == 18) {
            cnt = (int)peek(d, 3) + 3;
            eat(d, 3);
        } else {
            cnt = (int)peek(d, 7) + 11;
            eat(d, 7);
        }
        if (n < 18) {
            if (i == 0) return r5_bad(d, "bad RAR table");
            while (cnt-- > 0 && i < tsize) {
                table[i] = table[i - 1];
                i++;
            }
        } else {
            while (cnt-- > 0 && i < tsize) table[i++] = 0;
        }
    }
    if (overrun(d)) return r5_bad(d, "unexpected end of the data");
    if (!huff_build(&d->ld, table, 306) || !huff_build(&d->dd, table + 306, d->dc) || !huff_build(&d->ldd, table + 306 + d->dc, 16) ||
        !huff_build(&d->rd, table + 306 + d->dc + 16, 44))
        return r5_bad(d, "bad RAR table");
    d->tables_ok = 1;
    return 0;
}

static long read_block_header(r5_t *d)
{
    if (d->nacc < 32 && !refill_bits(d)) return -1;
    eat(d, (int)((8 - d->bitpos % 8) % 8));
    if (d->nacc < 40 && !refill_bits(d)) return -1;
    uint32_t flags = peek(d, 8);
    eat(d, 8);
    uint32_t sum = peek(d, 8);
    eat(d, 8);
    int bc = (int)((flags >> 3) & 3) + 1;
    if (bc == 4) return r5_bad(d, "bad RAR block");
    uint32_t size = 0;
    for (int i = 0; i < bc; i++) {
        size |= peek(d, 8) << (8 * i);
        eat(d, 8);
    }
    if ((0x5A ^ flags ^ size ^ (size >> 8) ^ (size >> 16)) % 256 != sum) return r5_bad(d, "bad RAR block (checksum)");
    d->last_block = (flags & 0x40) != 0;
    uint64_t start = d->bitpos / 8;
    d->block_end_bits = (start + size - 1) * 8 + (flags & 7) + 1;
    if (size == 0) return r5_bad(d, "bad RAR block");
    d->in_block = 1;
    if (flags & 0x80) return read_tables(d);
    if (!d->tables_ok) return r5_bad(d, "bad RAR data (no tables)");
    return 0;
}

static uint32_t slot_len(r5_t *d, int slot)
{
    int lb = 0;
    uint32_t len = 2;
    if (slot < 8) len += (uint32_t)slot;
    else {
        lb = slot / 4 - 1;
        len += (uint32_t)(4 | (slot & 3)) << lb;
    }
    if (lb > 0) {
        len += peek(d, lb);
        eat(d, lb);
    }
    return len;
}

static uint32_t filter_data(r5_t *d)
{
    int n = (int)peek(d, 2) + 1;
    eat(d, 2);
    uint32_t v = 0;
    for (int i = 0; i < n; i++) {
        v |= peek(d, 8) << (8 * i);
        eat(d, 8);
    }
    return v;
}

static void copy_match(r5_t *d, uint32_t len, uint32_t dist)
{
    size_t dst = d->wpos, src = dst >= dist ? dst - dist : dst + d->wsize - dist;
    uint8_t *w = d->win;
    size_t ws = d->wsize;
    for (uint32_t i = 0; i < len; i++) {
        w[dst] = w[src];
        if (++dst == ws) dst = 0;
        if (++src == ws) src = 0;
    }
    d->wpos = dst;
    d->total += len;
}

/* Decodes until a chunk is waiting (or more, while a filter waits for its data), or until the end */
static long decode_some(r5_t *d, uint64_t want_until)
{
    while (d->total < d->usize && (d->total - d->emitted < CHUNK || d->total < want_until)) {
        if (!d->in_block || d->bitpos >= d->block_end_bits) {
            if (d->in_block && d->last_block) {
                d->done = 1;
                return 0;
            }
            if (d->in_block && d->bitpos > d->block_end_bits) return r5_bad(d, "bad RAR data");
            long r = read_block_header(d);
            if (r < 0) return r;
            continue;
        }
        if (d->nacc < 32 && !refill_bits(d)) return -1;
        int slot = sym(d, &d->ld);
        if (slot == -2) return -1;
        if (slot < 0 || overrun(d)) return r5_bad(d, overrun(d) ? "unexpected end of the data" : "bad RAR data");
        if (slot < 256) {
            d->win[d->wpos] = (uint8_t)slot;
            if (++d->wpos == d->wsize) d->wpos = 0;
            d->total++;
            continue;
        }
        uint32_t len, dist;
        if (slot >= 262) {
            len = slot_len(d, slot - 262);
            int ds = sym(d, &d->dd);
            if (ds < 0) return ds == -2 ? -1 : r5_bad(d, "bad RAR data");
            int db;
            dist = 1;
            if (ds < 4) {
                db = 0;
                dist += (uint32_t)ds;
            } else {
                db = ds / 2 - 1;
                dist += (uint32_t)(2 | (ds & 1)) << db;
            }
            if (db > 0) {
                if (db >= 4) {
                    if (db > 4) {
                        if (d->nacc < 40 && !refill_bits(d)) return -1;
                        dist += peek(d, db - 4) << 4;
                        eat(d, db - 4);
                    }
                    int low = sym(d, &d->ldd);
                    if (low < 0) return low == -2 ? -1 : r5_bad(d, "bad RAR data");
                    dist += (uint32_t)low;
                } else {
                    dist += peek(d, db);
                    eat(d, db);
                }
            }
            if (dist > 0x100) {
                len++;
                if (dist > 0x2000) {
                    len++;
                    if (dist > 0x40000) len++;
                }
            }
            d->old[3] = d->old[2]; d->old[2] = d->old[1]; d->old[1] = d->old[0]; d->old[0] = dist;
            d->last_len = len;
        } else if (slot == 256) {
            filt_t f;
            if (d->nacc < 48 && !refill_bits(d)) return -1;
            uint32_t bs = filter_data(d);
            if (d->nacc < 48 && !refill_bits(d)) return -1;
            uint32_t bl = filter_data(d);
            f.type = (int)peek(d, 3);
            eat(d, 3);
            f.ch = 0;
            if (f.type == 0) {
                f.ch = (int)peek(d, 5) + 1;
                eat(d, 5);
            }
            if (f.type > 3) {
                char m[96];
                snprintf(m, sizeof(m), "this RAR file uses a filter that is not supported (type %d)", f.type);
                return bs_fail(&d->b, BS_UNSUPPORTED, m);
            }
            if (d->nf >= MAX_FILTS) return bs_fail(&d->b, BS_UNSUPPORTED, "this RAR file has too many filters waiting at once");
            if (bl > FILT_MAX) bl = 0; /* a block larger than the limit is skipped, as the RAR program itself does */
            f.start = d->total + bs;
            f.len = bl;
            if (bl) d->f[d->nf++] = f;
            continue;
        } else if (slot == 257) {
            if (d->last_len == 0) continue;
            len = d->last_len;
            dist = d->old[0];
        } else {
            int n = slot - 258;
            dist = d->old[n];
            for (int i = n; i > 0; i--) d->old[i] = d->old[i - 1];
            d->old[0] = dist;
            int ls = sym(d, &d->rd);
            if (ls < 0) return ls == -2 ? -1 : r5_bad(d, "bad RAR data");
            len = slot_len(d, ls);
            d->last_len = len;
        }
        if ((uint64_t)dist > d->total - d->fbase + (d->fbase ? 0 : 0) && (uint64_t)dist > d->total) return r5_bad(d, "bad RAR data (distance)");
        if ((uint64_t)dist > d->dict || dist == 0) return r5_bad(d, "bad RAR data (distance)");
        if (d->total + len > d->usize) len = (uint32_t)(d->usize - d->total);
        copy_match(d, len, dist);
    }
    if (d->total >= d->usize) d->done = 1;
    return 0;
}

static void run_filter(const filt_t *f, uint8_t *p, uint32_t len, uint32_t file_off)
{
    if (f->type == 1 || f->type == 2) {
        uint8_t cmp2 = f->type == 2 ? 0xE9 : 0xE8;
        const uint32_t fsz = 0x1000000;
        for (uint32_t pos = 0; pos + 4 < len;) {
            uint8_t c = p[pos++];
            if (c == 0xE8 || c == cmp2) {
                uint32_t off = (pos + file_off) % fsz;
                uint32_t addr = (uint32_t)(p[pos] | p[pos + 1] << 8 | p[pos + 2] << 16 | (uint32_t)p[pos + 3] << 24), na;
                if (addr & 0x80000000u) {
                    if (((addr + off) & 0x80000000u) == 0) na = addr + fsz;
                    else na = addr;
                } else {
                    if (((addr - fsz) & 0x80000000u) != 0) na = addr - off;
                    else na = addr;
                }
                p[pos] = (uint8_t)na; p[pos + 1] = (uint8_t)(na >> 8); p[pos + 2] = (uint8_t)(na >> 16); p[pos + 3] = (uint8_t)(na >> 24);
                pos += 4;
            }
        }
    } else if (f->type == 3) {
        for (uint32_t pos = 0; pos + 3 < len; pos += 4) {
            uint8_t *q = p + pos;
            if (q[3] == 0xEB) {
                uint32_t off = (uint32_t)(q[0] | q[1] << 8 | q[2] << 16);
                off -= (file_off + pos) / 4;
                q[0] = (uint8_t)off; q[1] = (uint8_t)(off >> 8); q[2] = (uint8_t)(off >> 16);
            }
        }
    } else {
        /* the bytes are stored channel after channel and come out interleaved */
        uint8_t *src = big_alloc(len);
        if (src) {
            uint32_t sp = 0;
            memcpy(src, p, len);
            for (int c = 0; c < f->ch; c++) {
                uint8_t prev = 0;
                for (uint32_t i = (uint32_t)c; i < len; i += (uint32_t)f->ch) {
                    prev = (uint8_t)(prev - src[sp++]);
                    p[i] = prev;
                }
            }
            big_free(src);
        }
    }
}

static long r5_read(bs_t *b, uint8_t *out, size_t n)
{
    r5_t *d = (r5_t *)b;
    for (;;) {
        if (d->fb_pos < d->fb_len) {
            size_t k = d->fb_len - d->fb_pos < n ? d->fb_len - d->fb_pos : n;
            memcpy(out, d->fbuf + d->fb_pos, k);
            d->fb_pos += k;
            return (long)k;
        }
        uint64_t limit = d->total, need = 0;
        if (d->nf) {
            filt_t *f = &d->f[0];
            if (f->start < d->emitted) {
                memmove(d->f, d->f + 1, (size_t)(--d->nf) * sizeof(filt_t));
                continue;
            }
            if (d->emitted == f->start) {
                if (d->total >= f->start + f->len || d->done) {
                    if (d->total < f->start + f->len) return r5_bad(d, "bad RAR data (filter)");
                    size_t from = d->wpos >= d->total - f->start ? d->wpos - (size_t)(d->total - f->start) : d->wpos + d->wsize - (size_t)(d->total - f->start);
                    if (!d->fbuf) d->fbuf = big_alloc(FILT_MAX + 16);
                    if (!d->fbuf) return bs_fail(&d->b, BS_MEM, "out of memory");
                    for (uint32_t i = 0; i < f->len; i++) {
                        d->fbuf[i] = d->win[from];
                        if (++from == d->wsize) from = 0;
                    }
                    run_filter(f, d->fbuf, f->len, (uint32_t)(f->start - d->fbase));
                    d->fb_len = f->len;
                    d->fb_pos = 0;
                    d->emitted += f->len;
                    memmove(d->f, d->f + 1, (size_t)(--d->nf) * sizeof(filt_t));
                    continue;
                }
                /* not all of the filter's block is decoded yet: nothing goes out before it is (raw bytes would
                 * leave unfiltered, and the filter be dropped as already passed) */
                need = f->start + f->len;
                limit = d->emitted;
            } else {
                limit = f->start < d->total ? f->start : d->total;
            }
        }
        if (limit > d->emitted) {
            size_t k = (size_t)(limit - d->emitted);
            if (k > n) k = n;
            size_t from = d->wpos >= d->total - d->emitted ? d->wpos - (size_t)(d->total - d->emitted) : d->wpos + d->wsize - (size_t)(d->total - d->emitted);
            size_t first = d->wsize - from < k ? d->wsize - from : k;
            memcpy(out, d->win + from, first);
            if (first < k) memcpy(out + first, d->win, k - first);
            d->emitted += k;
            return (long)k;
        }
        if (d->done) return 0;
        long r = decode_some(d, need);
        if (r < 0) return -1;
        if (d->done && d->total <= d->emitted && !d->nf) return 0;
    }
}

static void r5_close(bs_t *b)
{
    r5_t *d = (r5_t *)b;
    bs_close(d->src);
    free(d->ib);
    big_free(d->win);
    big_free(d->fbuf);
    free(d);
}

/* A decoder for a file of usize bytes; with solid, the previous one's window and tables carry on (prev) */
static r5_t *r5_new(bs_t *src, uint64_t usize, uint64_t dict, int ver, r5_t *prev)
{
    r5_t *d = prev;
    size_t need = (size_t)(dict + FILT_MAX + CHUNK + 4096);
    if (!d) {
        d = calloc(1, sizeof(*d));
        if (!d) return NULL;
        d->win = big_alloc(need);
        d->ib = malloc(64 * 1024);
        if (!d->win || !d->ib) {
            big_free(d->win); free(d->ib); free(d);
            return NULL;
        }
        d->wsize = need;
    }
    d->b.read = r5_read;
    d->b.close = r5_close;
    d->src = src;
    d->usize = usize;
    d->ip = d->ie = 0;
    d->eof = 0;
    d->acc = 0;
    d->nacc = 0;
    d->bitpos = d->in_bits = 0;
    d->in_block = 0;
    d->last_block = 0;
    d->done = 0;
    d->nf = 0;
    d->fb_len = d->fb_pos = 0;
    d->emitted = d->total;
    d->fbase = d->total;
    d->dc = ver == 1 ? 80 : 64;
    d->ver = ver;
    d->dict = dict;
    return d;
}

static void r5_reset(r5_t *d)
{
    d->wpos = 0;
    d->total = d->emitted = d->fbase = 0;
    memset(d->old, 0, sizeof(d->old));
    d->last_len = 0;
    d->tables_ok = 0;
}

/* ---------------------------------------------------------------- the archive */

typedef struct {
    arcx_t a;
    rent_t *e;
    int ne, cap;
    int idx, pending;
    r5_t *dec;          /* kept between the files of a solid archive */
    uint64_t dec_dict;
    uint8_t pswkey_salt[16];
    uint32_t crc_run;
    uint64_t left;
    bs_t *data;
    int data_enc;
    uint8_t hashkey[32];
    int started;
} rar_t;

static uint64_t vint(const uint8_t *p, size_t n, size_t *pos, int *err)
{
    uint64_t v = 0;
    int s = 0;
    while (*pos < n && s < 70) {
        uint8_t c = p[(*pos)++];
        if (s < 64) v |= (uint64_t)(c & 0x7F) << s;
        s += 7;
        if (!(c & 0x80)) return v;
    }
    *err = 1;
    return 0;
}

static void rent_free(rent_t *e)
{
    free(e->name);
    free(e->seg);
}

static void rar_free(rar_t *r)
{
    for (int i = 0; i < r->ne; i++) rent_free(&r->e[i]);
    free(r->e);
    r->e = NULL;
    r->ne = 0;
}

/* The keys from a password: the key for AES, the one that tweaks the checksums and the password check */
static void derive(const char *pw, const uint8_t salt[16], int lg2, uint8_t key[32], uint8_t hk[32], uint8_t chk[8])
{
    uint8_t v2[32];
    pbkdf2_sha256_multi((const uint8_t *)pw, strlen(pw), salt, 16, (uint32_t)1 << lg2, 16, 16, key, hk, v2);
    memset(chk, 0, 8);
    for (int i = 0; i < 32; i++) chk[i % 8] ^= v2[i];
    memset(v2, 0, sizeof(v2));
}

/* 1 if the check value (8 bytes + 4 of SHA-256) in the header matches the password */
static int check_ok(const uint8_t chk[8], const uint8_t *stored)
{
    uint8_t h[32];
    sha256_t c;
    sha256_init(&c);
    sha256_update(&c, chk, 8);
    sha256_final(&c, h);
    return !memcmp(chk, stored, 8) && !memcmp(h, stored + 8, 4);
}

static int add_entry(rar_t *r, rent_t *e)
{
    if (r->ne == r->cap) {
        int nc = r->cap ? r->cap * 2 : 64;
        void *p = realloc(r->e, (size_t)nc * sizeof(rent_t));
        if (!p) return 0;
        r->e = p;
        r->cap = nc;
    }
    r->e[r->ne++] = *e;
    return 1;
}

static int fail(int *code, char *err, size_t errn, int c, const char *why)
{
    *code = c;
    arcx_say(err, errn, why);
    return 0;
}

/* The list of the volumes of a set from any of them: .part1.rar .part2.rar ..., or .rar .r00 .r01 ... */
static char **find_volumes(const char *path, int *count, char *why, size_t whyn)
{
    char dir[1100], name[300], stem[300], want[340];
    const char *slash = strrchr(path, '/');
    char **list = calloc(1002, sizeof(*list));
    size_t nl;
    *count = 0;
    if (!list) return NULL;
    snprintf(dir, sizeof(dir), "%.*s", slash ? (int)(slash - path) : 1, slash ? path : ".");
    snprintf(name, sizeof(name), "%s", slash ? slash + 1 : path);
    nl = strlen(name);
    /* name.partN.rar */
    const char *dot = strrchr(name, '.');
    if (dot && !strcasecmp(dot, ".rar") && nl > 8) {
        const char *q = name + (dot - name);
        size_t dg = 0;
        while (q - name > 0 && q[-1] >= '0' && q[-1] <= '9') { q--; dg++; }
        if (dg && q - name >= 5 && !strncasecmp(q - 5, ".part", 5)) {
            int given = atoi(q);
            snprintf(stem, sizeof(stem), "%.*s", (int)(q - name), name);
            for (int k = 1; k <= 1000; k++) {
                snprintf(want, sizeof(want), "%s%0*d.rar", stem, (int)dg, k);
                char *p = vf_find_ci(dir, want);
                if (!p) break;
                list[(*count)++] = p;
            }
            if (*count < given || *count == 0) {
                snprintf(why, whyn, "a volume of the archive is missing (%.120s%0*d.rar)", stem, (int)dg, *count + 1);
                vf_free_list(list, *count);
                *count = 0;
                return NULL;
            }
            return list;
        }
    }
    /* name.rar, name.r00, name.r01 ... (any of them) */
    if (dot && dot[1] && (!strcasecmp(dot, ".rar") || ((dot[1] == 'r' || dot[1] == 'R') && strlen(dot) >= 4 && strspn(dot + 2, "0123456789") == strlen(dot + 2)))) {
        snprintf(stem, sizeof(stem), "%.*s", (int)(dot - name), name);
        snprintf(want, sizeof(want), "%s.rar", stem);
        char *first = vf_find_ci(dir, want);
        snprintf(want, sizeof(want), "%s.r00", stem);
        char *second = vf_find_ci(dir, want);
        if (first && second) {
            list[(*count)++] = first;
            list[(*count)++] = second;
            for (int k = 1; k <= 999; k++) {
                snprintf(want, sizeof(want), "%s.r%02d", stem, k);
                if (k >= 100) snprintf(want, sizeof(want), "%s.s%02d", stem, k - 100);
                char *p = vf_find_ci(dir, want);
                if (!p) break;
                list[(*count)++] = p;
            }
            if (strcasecmp(dot, ".rar")) { /* given .rNN: it has to be inside the list */
                int given = atoi(dot + 2) + 2;
                if (given > *count) {
                    snprintf(why, whyn, "a volume of the archive is missing (%.120s.r%02d)", stem, *count - 1);
                    vf_free_list(list, *count);
                    *count = 0;
                    return NULL;
                }
            }
            return list;
        }
        free(first);
        free(second);
    }
    list[0] = strdup(path);
    *count = list[0] ? 1 : 0;
    return list;
}

#define HDR_MAX (2u << 20)

/* Reads all the blocks: the entries, and what the archive is. */
static int walk(rar_t *r, const char *password, int *code, char *err, size_t errn)
{
    vfile_t *vf = r->a.vf;
    long long size = vf_size(vf), pos = 0;
    int part = -1, henc = 0, nparts = vf_parts(vf);
    uint8_t *buf = big_alloc(HDR_MAX + 64);
    uint8_t key[32] = { 0 }, hk[32] = { 0 };
    int have_key = 0, solid = 0, ok = 0, ended = 1;
    uint8_t key_salt[16] = { 0 };
    int key_lg2 = -1, nblocks = 0;
    uint64_t ltype = 0, ldata = 0;
    long long lstart = 0;
    if (!buf) return fail(code, err, errn, ZIPX_MEM, "out of memory");
    for (;;) {
        /* a new volume starts at a part's start */
        if (pos >= size) {
            if (ended) {
                ok = 1;
                break;
            }
            char m[200];
            snprintf(m, sizeof(m), "volume %d of %d ends without an end block (%d blocks read, the last one type %d at byte %lld with %lld bytes of data, file size %lld): incomplete or unusual file", part + 1, nparts, nblocks, (int)ltype, lstart, (long long)ldata, size);
            fail(code, err, errn, ZIPX_MISSING, m);
            goto out;
        }
        for (int i = 0; i < nparts; i++)
            if (vf_part_start(vf, i) == pos && i != part) {
                uint8_t sig[8];
                part = i;
                henc = 0;
                if (!vf_read_at(vf, sig, 8, pos) || memcmp(sig, "Rar!\x1a\x07\x01\x00", 8)) {
                    fail(code, err, errn, ZIPX_BAD, "a volume is not a RAR 5 archive");
                    goto out;
                }
                pos += 8;
            }
        ended = 0;
        size_t hlen, total_len;
        long long block_end;
        uint8_t first[32];
        size_t avail = (size_t)(size - pos < 32 ? size - pos : 32);
        if (avail < (henc ? 32u : 7u)) {
            fail(code, err, errn, ZIPX_BAD, "the RAR archive is cut short");
            goto out;
        }
        if (!vf_read_at(vf, first, avail, pos)) {
            fail(code, err, errn, ZIPX_IO, "the archive could not be read from the drive");
            goto out;
        }
        if (henc) {
            aes_t a;
            uint8_t iv[16], blk[16];
            memcpy(iv, first, 16);
            aes_init_dec(&a, key, 256);
            memcpy(blk, first + 16, 16);
            aes_cbc_decrypt(&a, iv, blk, blk, 16);
            size_t p = 4, vl = 0;
            int e = 0;
            uint64_t hs = vint(blk, 16, &p, &e);
            vl = p - 4;
            if (e || hs > HDR_MAX) {
                fail(code, err, errn, ZIPX_WRONG_PASSWORD, "wrong password");
                goto out;
            }
            hlen = (size_t)hs;
            total_len = 4 + vl + hlen;
            size_t enc_len = (total_len + 15) / 16 * 16;
            if (pos + 16 + (long long)enc_len > size || !vf_read_at(vf, buf, enc_len, pos + 16)) {
                fail(code, err, errn, ZIPX_BAD, "the RAR archive is cut short");
                goto out;
            }
            memcpy(iv, first, 16);
            aes_cbc_decrypt(&a, iv, buf, buf, enc_len);
            block_end = pos + 16 + (long long)enc_len;
        } else {
            size_t p = 4;
            int e = 0;
            uint64_t hs = vint(first, avail, &p, &e);
            if (e || hs > HDR_MAX) {
                fail(code, err, errn, ZIPX_BAD, "the RAR archive is damaged");
                goto out;
            }
            hlen = (size_t)hs;
            total_len = p + hlen;
            if (pos + (long long)total_len > size || !vf_read_at(vf, buf, total_len, pos)) {
                fail(code, err, errn, ZIPX_BAD, "the RAR archive is cut short");
                goto out;
            }
            block_end = pos + (long long)total_len;
        }
        size_t hp = 4;
        int perr = 0;
        uint64_t hs2 = vint(buf, total_len, &hp, &perr);
        (void)hs2;
        if (crc32_update(0, buf + 4, total_len - 4) != (uint32_t)(buf[0] | buf[1] << 8 | buf[2] << 16 | (uint32_t)buf[3] << 24)) {
            fail(code, err, errn, henc ? ZIPX_WRONG_PASSWORD : ZIPX_BAD, henc ? "wrong password" : "a RAR header is damaged");
            goto out;
        }
        uint64_t type = vint(buf, total_len, &hp, &perr), flags = vint(buf, total_len, &hp, &perr), extra = 0, data = 0;
        if (flags & 1) extra = vint(buf, total_len, &hp, &perr);
        if (flags & 2) data = vint(buf, total_len, &hp, &perr);
        if (perr || extra > total_len) {
            fail(code, err, errn, ZIPX_BAD, "a RAR header is damaged");
            goto out;
        }
        size_t body_end = total_len - (size_t)extra; /* the extra area is the last of the header */
        long long data_off = block_end;
        lstart = pos;
        ltype = type;
        ldata = data;
        nblocks++;
        pos = block_end + (long long)data;
        if (type == 4) { /* encryption header */
            uint64_t ver = vint(buf, total_len, &hp, &perr), ef = vint(buf, total_len, &hp, &perr);
            if (perr || ver != 0 || hp + 17 > total_len) {
                fail(code, err, errn, ZIPX_UNSUPPORTED, "this RAR encryption is not supported");
                goto out;
            }
            int lg2 = buf[hp++];
            uint8_t salt[16];
            memcpy(salt, buf + hp, 16);
            hp += 16;
            if (lg2 > 24) {
                fail(code, err, errn, ZIPX_BAD, "a RAR header is damaged");
                goto out;
            }
            if (!password || !password[0]) {
                fail(code, err, errn, ZIPX_NEED_PASSWORD, "password needed");
                goto out;
            }
            if (!(have_key && key_lg2 == lg2 && !memcmp(key_salt, salt, 16))) {
                uint8_t chk[8];
                derive(password, salt, lg2, key, hk, chk);
                memcpy(key_salt, salt, 16);
                key_lg2 = lg2;
                have_key = 1;
                if ((ef & 1) && hp + 12 <= total_len && !check_ok(chk, buf + hp)) {
                    fail(code, err, errn, ZIPX_WRONG_PASSWORD, "wrong password");
                    goto out;
                }
            }
            henc = 1;
            r->a.encrypted = 1;
            continue;
        }
        if (type == 1) { /* main header */
            uint64_t af = vint(buf, total_len, &hp, &perr);
            solid = (af & 4) != 0;
            (void)solid;
            continue;
        }
        if (type == 5) { /* end of the archive */
            uint64_t ef = vint(buf, total_len, &hp, &perr);
            if (ef & 1) {
                /* more volumes: the next one starts where this part ends */
                long long next = part + 1 < nparts ? vf_part_start(vf, part + 1) : -1;
                if (next < 0) {
                    char m[200];
                    snprintf(m, sizeof(m), "the archive goes on after volume %d, but only %d volume(s) were found next to it", part + 1, nparts);
                    fail(code, err, errn, ZIPX_MISSING, m);
                    goto out;
                }
                pos = next;
                ended = 1; /* until the next one is read */
                ended = 0;
                continue;
            }
            ended = 1;
            pos = size;
            continue;
        }
        if (type != 2) continue; /* services (comments, quick open, ...) and anything unknown: skipped with their data */
        {
            rent_t e;
            memset(&e, 0, sizeof(e));
            uint64_t ff = vint(buf, body_end, &hp, &perr);
            e.usize = vint(buf, body_end, &hp, &perr);
            vint(buf, body_end, &hp, &perr); /* attributes */
            if (ff & 2) hp += 4;
            if (ff & 4) {
                if (hp + 4 > body_end) perr = 1;
                else e.crc = (uint32_t)(buf[hp] | buf[hp + 1] << 8 | buf[hp + 2] << 16 | (uint32_t)buf[hp + 3] << 24);
                hp += 4;
                e.crc_def = 1;
            }
            uint64_t ci = vint(buf, body_end, &hp, &perr);
            vint(buf, body_end, &hp, &perr); /* host OS */
            uint64_t nl = vint(buf, body_end, &hp, &perr);
            if (perr || nl > body_end - hp) {
                fail(code, err, errn, ZIPX_BAD, "a RAR header is damaged");
                goto out;
            }
            e.name = malloc(nl + 1);
            if (!e.name) {
                fail(code, err, errn, ZIPX_MEM, "out of memory");
                goto out;
            }
            memcpy(e.name, buf + hp, nl);
            e.name[nl] = 0;
            e.dir = (ff & 1) != 0;
            e.ver = (int)(ci & 0x3f);
            e.solid = (ci & 0x40) != 0;
            e.method = (int)((ci >> 7) & 7);
            e.dict = (uint64_t)0x20000 << ((ci >> 10) & 15);
            if (e.ver == 1) e.dict += e.dict / 32 * ((ci >> 15) & 31);
            /* 0.16.59: it was taken as an empty file -- a 69 GB game in 4 parts "extracted" in 0 s with 0 bytes (report 26) */
            if (ff & 8) {
                e.usize = 0;
                e.unk = 1;
            }
            /* the extra area */
            size_t xp = body_end;
            while (xp < total_len) {
                uint64_t sz = vint(buf, total_len, &xp, &perr);
                size_t rec_end = xp + (size_t)sz;
                if (perr || rec_end > total_len) break;
                uint64_t xt = vint(buf, rec_end, &xp, &perr);
                if (xt == 1) { /* file encryption */
                    uint64_t v = vint(buf, rec_end, &xp, &perr), xf = vint(buf, rec_end, &xp, &perr);
                    if (v != 0 || perr || xp + 33 > rec_end) {
                        fail(code, err, errn, ZIPX_UNSUPPORTED, "this RAR encryption is not supported");
                        goto out;
                    }
                    e.enc = 1;
                    e.lg2 = buf[xp++];
                    memcpy(e.salt, buf + xp, 16);
                    memcpy(e.iv, buf + xp + 16, 16);
                    xp += 32;
                    e.tweaked = (xf & 2) != 0;
                    if (xf & 1) {
                        if (xp + 12 > rec_end) break;
                        memcpy(e.check, buf + xp, 12);
                        e.has_check = 1;
                    }
                } else if (xt == 5) {
                    e.link = 1;
                }
                xp = rec_end;
            }
            if (e.lg2 > 24) {
                fail(code, err, errn, ZIPX_BAD, "a RAR header is damaged");
                goto out;
            }
            /* the data goes on from the volume before: it is a part of the last entry */
            if ((flags & 8) && r->ne > 0) {
                rent_t *last = &r->e[r->ne - 1];
                seg_t *ns = realloc(last->seg, (size_t)(last->nseg + 1) * sizeof(seg_t));
                if (!ns) {
                    fail(code, err, errn, ZIPX_MEM, "out of memory");
                    goto out;
                }
                last->seg = ns;
                ns[last->nseg].off = data_off;
                ns[last->nseg].len = (long long)data;
                memcpy(ns[last->nseg].iv, e.iv, 16);
                memcpy(ns[last->nseg].salt, e.salt, 16);
                ns[last->nseg].lg2 = e.lg2;
                last->nseg++;
                /* the checksum of a file in volumes is the one in the header of its last piece: the headers before it hold
                 * the checksum of their own piece of the packed data */
                if (last->unk && !e.unk) { /* only the last volume knows it when the file came from a pipe */
                    last->usize = e.usize;
                    last->unk = 0;
                }
                if (!(flags & 0x10) && e.crc_def) {
                    last->crc = e.crc;
                    last->crc_def = 1;
                    last->tweaked = e.tweaked;
                }
                free(e.name);
                continue;
            }
            e.seg = malloc(sizeof(seg_t));
            if (!e.seg) {
                fail(code, err, errn, ZIPX_MEM, "out of memory");
                goto out;
            }
            e.seg[0].off = data_off;
            e.seg[0].len = (long long)data;
            memcpy(e.seg[0].iv, e.iv, 16);
            memcpy(e.seg[0].salt, e.salt, 16);
            e.seg[0].lg2 = e.lg2;
            e.nseg = 1;
            if (!add_entry(r, &e)) {
                rent_free(&e);
                fail(code, err, errn, ZIPX_MEM, "out of memory");
                goto out;
            }
        }
    }
out:
    big_free(buf);
    memset(key, 0, sizeof(key));
    memset(hk, 0, sizeof(hk));
    return ok;
}

/* ---------------------------------------------------------------- RAR 4 (the older format)
 * Reads the blocks of a RAR 4 archive and fills the same rent_t/seg_t as walk() does, so a stored file (method 0x30) is
 * then extracted by the shared raw-copy path. A compressed RAR 4 file (the LZ of RAR 2.9/3.x, PPMd or the VM filters) is
 * still listed, but its extraction says it is not read yet; so is an encrypted (password) RAR 4. Fixed-size little-endian
 * header fields, not the vints of RAR 5. The header CRC is not checked: the file's own CRC-32, checked after the data, is
 * the real guard, and a wrong header CRC formula would only reject good archives. */
static inline unsigned r4_u16(const uint8_t *p) { return (unsigned)(p[0] | (p[1] << 8)); }
static inline uint32_t r4_u32(const uint8_t *p) { return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); }

static int walk4(rar_t *r, const char *password, int *code, char *err, size_t errn)
{
    vfile_t *vf = r->a.vf;
    long long size = vf_size(vf), pos = 0;
    int part = -1, nparts = vf_parts(vf);
    uint8_t *buf = big_alloc(HDR_MAX + 64);
    int ok = 0, goes_on = 0; /* goes_on: the last file continues in the next volume */
    (void)password; /* RAR 4 encryption is not read yet */
    if (!buf) return fail(code, err, errn, ZIPX_MEM, "out of memory");
    for (;;) {
        if (pos >= size) { ok = 1; break; }
        /* each volume starts with the 7-byte RAR 4 marker */
        for (int i = 0; i < nparts; i++)
            if (vf_part_start(vf, i) == pos && i != part) {
                uint8_t sig[7];
                part = i;
                if (!vf_read_at(vf, sig, 7, pos) || memcmp(sig, "Rar!\x1a\x07\x00", 7)) {
                    fail(code, err, errn, ZIPX_BAD, "a volume is not a RAR 4 archive");
                    goto out;
                }
                pos += 7;
                if (pos >= size) { ok = 1; goto out; }
            }
        if (pos + 7 > size || !vf_read_at(vf, buf, 7, pos)) {
            fail(code, err, errn, ZIPX_BAD, "the RAR archive is cut short");
            goto out;
        }
        unsigned htype = buf[2], hflags = r4_u16(buf + 3);
        size_t hlen = r4_u16(buf + 5);
        if (hlen < 7 || hlen > HDR_MAX) {
            fail(code, err, errn, ZIPX_BAD, "a RAR header is damaged");
            goto out;
        }
        if (pos + (long long)hlen > size || !vf_read_at(vf, buf, hlen, pos)) {
            fail(code, err, errn, ZIPX_BAD, "the RAR archive is cut short");
            goto out;
        }
        long long block_end = pos + (long long)hlen, data = 0;
        if ((htype == 0x74 || htype == 0x7a || (hflags & 0x8000)) && hlen >= 11)
            data = (long long)r4_u32(buf + 7); /* ADD_SIZE: data follows the header */
        if (data > size - block_end) {
            fail(code, err, errn, ZIPX_BAD, "the RAR archive is cut short");
            goto out;
        }
        if (htype == 0x73) { /* the archive header */
            if (hflags & 0x0080) { /* whole-archive (header) encryption */
                fail(code, err, errn, ZIPX_UNSUPPORTED, "encrypted RAR 4 archives are not supported yet");
                goto out;
            }
            pos = block_end + data;
            continue;
        }
        if (htype == 0x7b) { /* end of the archive */
            if (hflags & 0x0001) { /* another volume follows */
                long long next = part + 1 < nparts ? vf_part_start(vf, part + 1) : -1;
                if (next < 0) {
                    char m[200];
                    snprintf(m, sizeof(m), "the archive goes on after volume %d, but only %d volume(s) were found next to it", part + 1, nparts);
                    fail(code, err, errn, ZIPX_MISSING, m);
                    goto out;
                }
                pos = next;
                continue;
            }
            pos = block_end + data;
            continue;
        }
        if (htype != 0x74) { /* comments, sub blocks, anything unknown: skipped with their data */
            pos = block_end + data;
            continue;
        }
        /* ---- a file ---- */
        if (hlen < 32) {
            fail(code, err, errn, ZIPX_BAD, "a RAR header is damaged");
            goto out;
        }
        {
            unsigned ff = hflags;
            uint64_t upack = r4_u32(buf + 7), uunp = r4_u32(buf + 11);
            uint32_t fcrc = r4_u32(buf + 16);
            unsigned unpver = buf[24], method = buf[25];
            unsigned namesz = r4_u16(buf + 26);
            size_t off = 32;
            if (ff & 0x100) { /* 64-bit sizes */
                if (hlen < 40) {
                    fail(code, err, errn, ZIPX_BAD, "a RAR header is damaged");
                    goto out;
                }
                upack |= (uint64_t)r4_u32(buf + 32) << 32;
                uunp |= (uint64_t)r4_u32(buf + 36) << 32;
                off = 40;
            }
            if (namesz > hlen - off) {
                fail(code, err, errn, ZIPX_BAD, "a RAR header is damaged");
                goto out;
            }
            if (upack > (uint64_t)(size - block_end)) {
                fail(code, err, errn, ZIPX_BAD, "the RAR archive is cut short");
                goto out;
            }
            goes_on = (ff & 0x02) != 0;
            /* a unicode name (flag 0x200) follows a NUL: keep the plain name before it */
            size_t nl = namesz;
            for (size_t k = 0; k < namesz; k++)
                if (buf[off + k] == 0) { nl = k; break; }
            int is_dir = (ff & 0xE0) == 0xE0;
            if ((ff & 0x01) && r->ne == 0) {
                fail(code, err, errn, ZIPX_MISSING, "the first volume of the archive is missing");
                goto out;
            }
            if (ff & 0x01) { /* the file goes on from the volume before: a new piece of the last entry */
                rent_t *last = &r->e[r->ne - 1];
                seg_t *ns = realloc(last->seg, (size_t)(last->nseg + 1) * sizeof(seg_t));
                if (!ns) {
                    fail(code, err, errn, ZIPX_MEM, "out of memory");
                    goto out;
                }
                last->seg = ns;
                memset(&ns[last->nseg], 0, sizeof(seg_t));
                ns[last->nseg].off = block_end;
                ns[last->nseg].len = (long long)upack;
                last->nseg++;
                /* 01/01/2027, seen in the volumes of Hitman 2: each header before the last holds the CRC of its own piece; the
                 * one of the whole file is in the last piece's */
                last->crc = fcrc;
                pos = block_end + (long long)upack;
                continue;
            }
            rent_t e;
            memset(&e, 0, sizeof(e));
            e.rar4 = 1;
            e.name = malloc(nl + 1);
            if (!e.name) {
                fail(code, err, errn, ZIPX_MEM, "out of memory");
                goto out;
            }
            memcpy(e.name, buf + off, nl);
            e.name[nl] = 0;
            for (char *c = e.name; *c; c++) if (*c == '\\') *c = '/'; /* RAR 4 writes folders as a\b */
            e.dir = is_dir;
            e.usize = uunp;
            e.crc = fcrc;
            e.crc_def = 1;
            e.ver = unpver;                     /* 15..29 for RAR 4: tells rar_extract it is the old format */
            e.method = method == 0x30 ? 0 : 1;  /* 0 = stored (shared raw path); non-0 = compressed (not read yet) */
            if (ff & 0x04) e.enc = 1;           /* a password file: not read yet */
            e.seg = malloc(sizeof(seg_t));
            if (!e.seg) {
                fail(code, err, errn, ZIPX_MEM, "out of memory");
                goto out;
            }
            memset(&e.seg[0], 0, sizeof(seg_t));
            e.seg[0].off = block_end;
            e.seg[0].len = (long long)upack;
            e.nseg = 1;
            if (!add_entry(r, &e)) {
                rent_free(&e);
                fail(code, err, errn, ZIPX_MEM, "out of memory");
                goto out;
            }
            pos = block_end + (long long)upack;
        }
    }
out:
    if (ok && goes_on) { /* older archives have no end block to say it */
        char m[200];
        snprintf(m, sizeof(m), "the archive goes on after volume %d, but only %d volume(s) were found next to it", nparts, nparts);
        fail(code, err, errn, ZIPX_MISSING, m);
        ok = 0;
    }
    big_free(buf);
    return ok;
}

/* ---- the packed data of an entry: its segments, one after the other, and decrypted ---- */

typedef struct {
    bs_t b;
    vfile_t *v;
    const seg_t *seg;
    int n, i;
    long long pos;
    int enc, started, cont;
    aes_t aes;
    uint8_t iv[16], *buf;
    size_t bpos, bhave;
    const char *password;
    uint8_t salt[16];
    int lg2;
} segs_t;

static long segs_raw(segs_t *s, uint8_t *out, size_t n)
{
    while (s->i < s->n && s->pos >= s->seg[s->i].len) {
        s->i++;
        s->pos = 0;
    }
    if (s->i >= s->n) return 0;
    long long left = s->seg[s->i].len - s->pos;
    if ((long long)n > left) n = (size_t)left;
    if (n > 64 * 1024) n = 64 * 1024;
    if (!vf_read_at(s->v, out, n, s->seg[s->i].off + s->pos)) return bs_fail(&s->b, BS_IO, "the archive could not be read from the drive");
    s->pos += (long long)n;
    return (long)n;
}

static long segs_read(bs_t *b, uint8_t *out, size_t n)
{
    segs_t *s = (segs_t *)b;
    if (!s->enc) return segs_raw(s, out, n);
    if (s->cont && s->bpos == s->bhave) {
        /* the pieces are cut anywhere (a block of 16 bytes can run over from one volume into the next): the encrypted data
         * of all of them is one stream, from the first IV */
        size_t got = 0;
        while (got < 64 * 1024) {
            long r = segs_raw(s, s->buf + got, 64 * 1024 - got);
            if (r < 0) return -1;
            if (r == 0) break;
            got += (size_t)r;
        }
        if (got == 0) return 0;
        got &= ~(size_t)15;
        if (got == 0) return bs_fail(b, BS_BAD, "the encrypted data is cut short");
        aes_cbc_decrypt(&s->aes, s->iv, s->buf, s->buf, got);
        s->bpos = 0;
        s->bhave = got;
    } else if (s->bpos == s->bhave) {
        /* decrypted one piece at a time: a new piece starts from its own IV (and key, if its salt is another) */
        while (s->i < s->n && s->pos >= s->seg[s->i].len) {
            s->i++;
            s->pos = 0;
            s->started = 0;
        }
        if (s->i >= s->n) return 0;
        const seg_t *g = &s->seg[s->i];
        if (!s->started) {
            if (g->lg2 != s->lg2 || memcmp(g->salt, s->salt, 16)) {
                uint8_t key[32], hk[32], chk[8];
                derive(s->password, g->salt, g->lg2, key, hk, chk);
                aes_init_dec(&s->aes, key, 256);
                memset(key, 0, sizeof(key));
                memset(hk, 0, sizeof(hk));
                memcpy(s->salt, g->salt, 16);
                s->lg2 = g->lg2;
            }
            memcpy(s->iv, g->iv, 16);
            s->started = 1;
        }
        long long left = g->len - s->pos;
        size_t want = left < 64 * 1024 ? (size_t)left : 64 * 1024;
        want &= ~(size_t)15;
        if (want == 0) {
            char m[96];
            snprintf(m, sizeof(m), "encrypted data cut short (piece %d of %d has %lld bytes left)", s->i + 1, s->n, left);
            return bs_fail(b, BS_BAD, m);
        }
        if (!vf_read_at(s->v, s->buf, want, g->off + s->pos)) return bs_fail(b, BS_IO, "the archive could not be read from the drive");
        s->pos += (long long)want;
        aes_cbc_decrypt(&s->aes, s->iv, s->buf, s->buf, want);
        s->bpos = 0;
        s->bhave = want;
    }
    size_t k = s->bhave - s->bpos < n ? s->bhave - s->bpos : n;
    memcpy(out, s->buf + s->bpos, k);
    s->bpos += k;
    return (long)k;
}

static void segs_close(bs_t *b)
{
    segs_t *s = (segs_t *)b;
    if (s->buf) memset(s->buf, 0, 64 * 1024);
    free(s->buf);
    memset(&s->aes, 0, sizeof(s->aes));
    free(s);
}

static bs_t *segs_open(vfile_t *v, const rent_t *e, const uint8_t *key, const char *password)
{
    segs_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->v = v;
    s->seg = e->seg;
    s->n = e->nseg;
    s->b.read = segs_read;
    s->b.close = segs_close;
    if (key) {
        s->enc = 1;
        s->buf = malloc(64 * 1024);
        if (!s->buf) {
            free(s);
            return NULL;
        }
        aes_init_dec(&s->aes, key, 256);
        memcpy(s->iv, e->iv, 16);
        memcpy(s->salt, e->salt, 16);
        s->lg2 = e->lg2;
        s->password = password;
        /* pieces that are not a multiple of 16 bytes can only be one continuous stream; pieces that are, with an IV of
         * their own in every volume, each start again. 0.16.58: WinRAR writes one stream cut at multiples of 16 and copies
         * the same IV into the header of every piece (Hitman 2, 3 volumes: the first file over a volume's end failed its
         * checksum, as its second piece was started again from that IV). A piece with the first piece's IV goes on. */
        for (int k = 0; k + 1 < e->nseg; k++) {
            if (e->seg[k].len & 15) s->cont = 1;
        }
        for (int k = 1; k < e->nseg; k++) {
            if (!memcmp(e->seg[k].iv, e->seg[0].iv, 16)) s->cont = 1;
        }

    }
    return &s->b;
}

/* ---- entries ---- */

static int rar_next(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn);
static int rar_extract(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn);

static void rar_close(arcx_t *a)
{
    rar_t *r = (rar_t *)a;
    if (r->dec) {
        r->dec->src = NULL;
        free(r->dec->ib); big_free(r->dec->win); big_free(r->dec->fbuf); free(r->dec);
    }
    bs_close(r->data);
    rar_free(r);
    vf_close(a->vf);
    memset(a->password, 0, sizeof(a->password));
    free(r);
}

static const struct arcx_ops rar_ops = { rar_next, rar_extract, rar_close };

static uint64_t packed_size(const rent_t *e)
{
    uint64_t n = 0;
    for (int i = 0; i < e->nseg; i++) n += (uint64_t)e->seg[i].len;
    return n;
}

/* the unpacked size, or the packed one as a guess when the archive does not say it */
static uint64_t rent_size(const rent_t *e)
{
    return e->unk ? packed_size(e) : e->usize;
}

arcx_t *rar_open(vfile_t *vf, const char *path, const char *password, int *code, char *err, size_t errn)
{
    uint8_t sig[8];
    rar_t *r = calloc(1, sizeof(*r));
    *code = ZIPX_MEM;
    if (!r) {
        vf_close(vf);
        return NULL;
    }
    r->a.ops = &rar_ops;
    snprintf(r->a.password, sizeof(r->a.password), "%s", password ? password : "");
    int is4 = 0;
    if (!vf_read_at(vf, sig, 8, 0) ||
        (memcmp(sig, "Rar!\x1a\x07\x01\x00", 8) && memcmp(sig, "Rar!\x1a\x07\x00", 7))) {
        vf_close(vf);
        free(r);
        *code = ZIPX_UNSUPPORTED;
        arcx_say(err, errn, "this is not a RAR archive");
        return NULL;
    }
    if (memcmp(sig, "Rar!\x1a\x07\x01\x00", 8)) is4 = 1; /* the older RAR 4 format: stored files only, see walk4 */
    /* the volumes of the set, if it is one */
    if (vf_parts(vf) == 1) {
        int n = 0;
        char why[200] = "";
        char **list = find_volumes(path, &n, why, sizeof(why));
        if (!list && why[0]) {
            vf_close(vf);
            free(r);
            *code = ZIPX_MISSING;
            arcx_say(err, errn, why);
            return NULL;
        }
        if (list && n > 1) {
            vfile_t *nv = vf_open(list, n);
            if (nv) {
                vf_close(vf);
                vf = nv;
            }
        }
        vf_free_list(list, n);
    }
    r->a.vf = vf;
    r->idx = -1;
    if (!(is4 ? walk4 : walk)(r, password, code, err, errn)) {
        rar_close(&r->a);
        return NULL;
    }
    for (int i = 0; i < r->ne; i++) {
        rent_t *e = &r->e[i];
        if (e->dir || e->link) continue;
        long long sz = (long long)rent_size(e);
        r->a.unpacked += sz;
        if (sz > r->a.largest) r->a.largest = sz;
        if (e->unk) log_line("rar: %s: unpacked size not in the archive, at least %lld bytes packed", e->name, sz);
        if (e->enc) r->a.encrypted = 1;
        if (e->enc && e->nseg > 1) { /* what the pieces of an encrypted file in volumes look like, for the log */
            int odd = 0;
            for (int k = 0; k < e->nseg - 1; k++) odd += (e->seg[k].len & 15) != 0;
            log_line("rar: %s: %d pieces in volumes, %d of them (not counting the last) not a multiple of 16 bytes", e->name, e->nseg, odd);
        }
    }
    return &r->a;
}

/* Reads and throws away what the entry holds, when the entry is not wanted but a solid archive needs it unpacked */
static int discard_sink(void *ctx, const uint8_t *d, size_t n)
{
    (void)ctx; (void)d; (void)n;
    return 1;
}

static int rar_next(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn)
{
    rar_t *r = (rar_t *)a;
    if (r->pending && r->idx >= 0) {
        rent_t *p = &r->e[r->idx];
        r->pending = 0;
        if (p->solid && !p->dir && p->method != 0 && (p->usize || p->unk)) {
            int rc = rar_extract(a, discard_sink, NULL, err, errn);
            if (rc != ZIPX_OK) {
                *code = rc;
                return -1;
            }
        }
    }
    if (r->idx + 1 >= r->ne) return 0;
    rent_t *x = &r->e[++r->idx];
    memset(e, 0, sizeof(*e));
    snprintf(e->name, sizeof(e->name), "%s", x->name);
    e->dir = x->dir;
    e->link = x->link;
    e->encrypted = x->enc;
    e->usize = x->dir || x->link ? 0 : rent_size(x);
    r->pending = 1;
    return 1;
}

static uint32_t mac_crc(const uint8_t hk[32], uint32_t crc)
{
    uint8_t raw[4] = { (uint8_t)crc, (uint8_t)(crc >> 8), (uint8_t)(crc >> 16), (uint8_t)(crc >> 24) }, dg[32];
    uint32_t v = 0;
    hmac_sha256(hk, 32, raw, 4, dg);
    for (int i = 0; i < 32; i++) v ^= (uint32_t)dg[i] << ((i & 3) * 8);
    return v;
}

/* The end of an encrypted stored file of unknown size: the last bytes may be the padding of the 16-byte block. The
 * checksum tells how many of them are the file's */
static size_t unpad(const rent_t *e, const uint8_t hk[32], uint32_t crc, const uint8_t *p, size_t n)
{
    for (size_t k = n + 1; e->crc_def && k-- > 0;) {
        uint32_t c = crc32_update(crc, p, k);
        if ((e->tweaked ? mac_crc(hk, c) : c) == e->crc) return k;
    }
    return n;
}

static int rar_extract(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn)
{
    rar_t *r = (rar_t *)a;
    rent_t *e = &r->e[r->idx];
    uint8_t key[32], hk[32], chk[8];
    static uint8_t buf[256 * 1024 + 16];
    const size_t room = 256 * 1024;
    int rc = ZIPX_OK;
    uint32_t crc = 0;
    r->pending = 0;
    if (e->dir || e->link) return ZIPX_OK;
    if (e->rar4 && e->enc) {
        arcx_say(err, errn, "encrypted RAR 4 archives are not supported yet");
        return ZIPX_UNSUPPORTED;
    }
    if (e->rar4 && e->method != 0) {
        arcx_say(err, errn, "compressed RAR 4 archives are not supported yet (only stored RAR 4 is read)");
        return ZIPX_UNSUPPORTED;
    }
    if (e->usize == 0 && e->method == 0 && !e->unk) {
        if (packed_size(e) == 0) return ZIPX_OK;
        arcx_say(err, errn, "a RAR header is damaged"); /* data, but a size of 0: never a silent "done" */
        return ZIPX_BAD;
    }
    if (e->enc) {
        if (!a->password[0]) {
            arcx_say(err, errn, "password needed");
            return ZIPX_NEED_PASSWORD;
        }
        derive(a->password, e->salt, e->lg2, key, hk, chk);
        if (e->has_check && !check_ok(chk, e->check)) {
            memset(key, 0, sizeof(key));
            arcx_say(err, errn, "wrong password");
            return ZIPX_WRONG_PASSWORD;
        }
    }
    bs_t *in = segs_open(a->vf, e, e->enc ? key : NULL, a->password);
    memset(key, 0, sizeof(key));
    if (!in) return ZIPX_MEM;
    in = readahead_open(in, 256 * 1024); /* reads (and decrypts) the next piece while this one decompresses */
    bs_t *src;
    r5_t *dec = NULL;
    if (e->method == 0) {
        src = in;
    } else {
        if (e->method > 5 || (e->ver != 0 && e->ver != 1)) {
            bs_close(in);
            arcx_say(err, errn, "this RAR file uses a compression version that is not supported");
            return ZIPX_UNSUPPORTED;
        }
        if (e->dict > DICT_MAX) {
            bs_close(in);
            arcx_say(err, errn, "out of memory (the dictionary of this archive is too large)");
            return ZIPX_MEM;
        }
        if (r->dec && (!e->solid || r->dec_dict < e->dict)) {
            /* a new window */
            r->dec->src = NULL;
            free(r->dec->ib); big_free(r->dec->win); big_free(r->dec->fbuf); free(r->dec);
            r->dec = NULL;
        }
        if (r->dec) {
            dec = r5_new(in, e->usize, e->dict, e->ver, r->dec);
        } else {
            dec = r5_new(in, e->usize, e->dict, e->ver, NULL);
            if (dec) {
                r->dec = dec;
                r->dec_dict = e->dict;
                r5_reset(dec);
            }
        }
        if (!dec) {
            bs_close(in);
            arcx_say(err, errn, "out of memory");
            return ZIPX_MEM;
        }
        if (!e->solid) r5_reset(dec);
        dec->usize = e->unk ? UINT64_MAX : dec->total + e->usize;
        src = &dec->b;
    }
    uint64_t left = e->unk ? UINT64_MAX : e->usize;
    const uint64_t left0 = left;
    size_t held = 0, hold = e->unk && e->enc && e->method == 0 ? 15 : 0; /* see unpad() */
    while (left) {
        long n = src->read(src, buf + held, left < room ? (size_t)left : room);
        if (n == 0 && e->unk) { /* its own end: the checksum below says whether it is all there */
            size_t k = held ? unpad(e, hk, crc, buf, held) : 0;
            crc = crc32_update(crc, buf, k);
            if (k && !sink(ctx, buf, k)) rc = ZIPX_SINK;
            break;
        }
        if (n <= 0) {
            rc = n < 0 ? src->code : ZIPX_BAD;
            arcx_say(err, errn, n < 0 ? src->err : "the RAR data is cut short");
            long long made = (long long)(left0 - left);
            if (rc == ZIPX_BAD && e->enc && !e->has_check && made == 0) {
                /* garbage from the very first byte, and no way to check the password beforehand: it is the password */
                rc = ZIPX_WRONG_PASSWORD;
                arcx_say(err, errn, "wrong password");
            } else {
                char m[160];
                snprintf(m, sizeof(m), "%.90s (at byte %lld of %llu)", n < 0 ? src->err : "the RAR data is cut short", made, (unsigned long long)e->usize);
                arcx_say(err, errn, m);
                log_line("rar: %s failed at byte %lld of %llu: %s (piece %d of %d)", e->name, made, (unsigned long long)rent_size(e), n < 0 ? src->err : "data cut short", ((segs_t *)in)->i + 1, e->nseg);
            }
            break;
        }
        left -= (uint64_t)n;
        size_t have = held + (size_t)n, out = have > hold ? have - hold : 0;
        crc = crc32_update(crc, buf, out);
        if (out && !sink(ctx, buf, out)) {
            rc = ZIPX_SINK;
            break;
        }
        held = have - out;
        if (held) memmove(buf, buf + out, held);
    }
    /* the decoder stays for a solid archive; its input belongs to this file only */
    if (dec) {
        bs_close(in);
        dec->src = NULL;
        if (!e->solid || rc != ZIPX_OK) {
            /* nothing to carry on with */
            if (rc != ZIPX_OK) {
                free(dec->ib); big_free(dec->win); big_free(dec->fbuf); free(dec);
                r->dec = NULL;
            }
        }
    } else {
        bs_close(in);
    }
    if (rc == ZIPX_OK && e->crc_def) {
        uint32_t want = e->crc, have = crc;
        if (e->enc && e->tweaked) have = mac_crc(hk, crc);
        if (have != want) {
            int pw = e->enc && !e->has_check; /* with a check value the password was right: the data is what is wrong */
            arcx_say(err, errn, pw ? "wrong password" : "damaged (checksum does not match)");
            rc = pw ? ZIPX_WRONG_PASSWORD : ZIPX_BAD;
            log_line("rar: %s: checksum %08x, expected %08x (%d piece(s)%s)", e->name, (unsigned)have, (unsigned)want, e->nseg, e->tweaked ? ", tweaked" : "");
        }
    }
    memset(hk, 0, sizeof(hk));
    return rc;
}
