/* A deflate decoder that is read from, a piece at a time (for .gz and for the deflate coder of a 7z). */
#include "bs.h"

#define IN_BUF  (64 * 1024)
#define WIN     (64 * 1024)
#define WMASK   (WIN - 1)
#define CHUNK   16384
#define FAST    10

typedef struct {
    uint16_t fast[1 << FAST];
    uint16_t count[16];
    uint16_t sym[320];
} huff_t;

typedef struct {
    bs_t b, *src;
    uint8_t *in;
    size_t ip, ie;
    int src_eof;
    uint64_t bits;
    int nbits, fake;
    uint8_t *win;
    uint32_t wpos;     /* next write */
    uint32_t unread;   /* bytes produced and not yet read out */
    uint64_t total;    /* bytes ever produced */
    int state;         /* 0 header, 1 stored, 2 huffman, 3 done */
    int last;
    uint32_t stored;
    huff_t lit, dist;
    int fixed_ready;
} inf_t;

static const uint16_t LB[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t LE[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t DB[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t DE[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

static int refill(inf_t *s)
{
    if (s->src_eof) return 0;
    long r = s->src->read(s->src, s->in, IN_BUF);
    if (r < 0) {
        bs_pass(&s->b, s->src);
        return -1;
    }
    if (r == 0) {
        s->src_eof = 1;
        return 0;
    }
    s->ip = 0;
    s->ie = (size_t)r;
    return 1;
}

/* Makes sure n (<= 32) bits are in the buffer; past the end of the data it supplies zeros and counts them */
static int need(inf_t *s, int n)
{
    while (s->nbits < n) {
        if (s->ip == s->ie) {
            int r = refill(s);
            if (r < 0) return 0;
            if (r == 0) {
                s->bits |= 0; /* zero byte */
                s->nbits += 8;
                s->fake += 8;
                continue;
            }
        }
        s->bits |= (uint64_t)s->in[s->ip++] << s->nbits;
        s->nbits += 8;
    }
    return 1;
}

static int fill_fast(inf_t *s)
{
    /* top the buffer up cheaply when there is plenty of input */
    while (s->nbits <= 56 && s->ip < s->ie) {
        s->bits |= (uint64_t)s->in[s->ip++] << s->nbits;
        s->nbits += 8;
    }
    return s->nbits >= 15 ? 1 : need(s, 15);
}

static int overrun(inf_t *s) { return s->nbits < s->fake; }

static int build(huff_t *h, const uint8_t *len, int n)
{
    uint16_t offs[16];
    memset(h->count, 0, sizeof(h->count));
    memset(h->fast, 0, sizeof(h->fast));
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    int left = 1;
    for (int l = 1; l < 16; l++) {
        left <<= 1;
        left -= h->count[l];
        if (left < 0) return 0;
    }
    offs[1] = 0;
    for (int l = 1; l < 15; l++) offs[l + 1] = (uint16_t)(offs[l] + h->count[l]);
    for (int i = 0; i < n; i++)
        if (len[i]) h->sym[offs[len[i]]++] = (uint16_t)i;
    /* codes for the fast table */
    uint32_t code = 0;
    int idx = 0;
    for (int l = 1; l <= 15; l++) {
        for (int k = 0; k < h->count[l]; k++, idx++) {
            if (l <= FAST) {
                uint32_t c = code + (uint32_t)k, r = 0;
                for (int b = 0; b < l; b++) r |= ((c >> b) & 1) << (l - 1 - b);
                for (uint32_t f = r; f < (1u << FAST); f += 1u << l) h->fast[f] = (uint16_t)((l << 9) | h->sym[idx]);
            }
        }
        code = (code + h->count[l]) << 1;
    }
    return 1;
}

/* One symbol, -1 for an invalid code */
static inline int decode(inf_t *s, const huff_t *h)
{
    if (!fill_fast(s)) return -2;
    uint16_t f = h->fast[s->bits & ((1u << FAST) - 1)];
    if (f) {
        int l = f >> 9;
        s->bits >>= l;
        s->nbits -= l;
        return f & 511;
    }
    int code = 0, first = 0, index = 0;
    uint64_t b = s->bits;
    for (int l = 1; l < 16; l++) {
        code |= (int)(b & 1);
        b >>= 1;
        int c = h->count[l];
        if (code - c < first) {
            s->bits >>= l;
            s->nbits -= l;
            return h->sym[index + (code - first)];
        }
        index += c;
        first += c;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static void fixed_tables(inf_t *s)
{
    uint8_t l[288];
    int i = 0;
    for (; i < 144; i++) l[i] = 8;
    for (; i < 256; i++) l[i] = 9;
    for (; i < 280; i++) l[i] = 7;
    for (; i < 288; i++) l[i] = 8;
    build(&s->lit, l, 288);
    for (i = 0; i < 30; i++) l[i] = 5;
    build(&s->dist, l, 30);
}

static long dynamic_tables(inf_t *s)
{
    static const uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    uint8_t len[320] = { 0 };
    huff_t *cl = &s->dist; /* borrowed while the code lengths are read */
    if (!need(s, 14)) return -1;
    int nlen = (int)(s->bits & 31) + 257, ndist = (int)((s->bits >> 5) & 31) + 1, ncode = (int)((s->bits >> 10) & 15) + 4;
    s->bits >>= 14;
    s->nbits -= 14;
    if (nlen > 286 || ndist > 30) return bs_fail(&s->b, BS_BAD, "bad deflate block");
    for (int i = 0; i < ncode; i++) {
        if (!need(s, 3)) return -1;
        len[order[i]] = (uint8_t)(s->bits & 7);
        s->bits >>= 3;
        s->nbits -= 3;
    }
    uint8_t cl_len[19];
    memcpy(cl_len, len, 19);
    if (!build(cl, cl_len, 19)) return bs_fail(&s->b, BS_BAD, "bad deflate code lengths");
    uint8_t all[320] = { 0 };
    int i = 0;
    while (i < nlen + ndist) {
        int sym = decode(s, cl);
        if (sym == -2) return -1;
        if (sym < 0 || overrun(s)) return bs_fail(&s->b, BS_BAD, "bad deflate code lengths");
        if (sym < 16) {
            all[i++] = (uint8_t)sym;
        } else {
            int rep, val = 0;
            if (!need(s, 7)) return -1;
            if (sym == 16) {
                if (i == 0) return bs_fail(&s->b, BS_BAD, "bad deflate code lengths");
                val = all[i - 1];
                rep = 3 + (int)(s->bits & 3);
                s->bits >>= 2; s->nbits -= 2;
            } else if (sym == 17) {
                rep = 3 + (int)(s->bits & 7);
                s->bits >>= 3; s->nbits -= 3;
            } else {
                rep = 11 + (int)(s->bits & 127);
                s->bits >>= 7; s->nbits -= 7;
            }
            if (i + rep > nlen + ndist) return bs_fail(&s->b, BS_BAD, "bad deflate code lengths");
            while (rep--) all[i++] = (uint8_t)val;
        }
    }
    if (all[256] == 0) return bs_fail(&s->b, BS_BAD, "bad deflate block");
    if (!build(&s->lit, all, nlen)) return bs_fail(&s->b, BS_BAD, "bad deflate literal codes");
    if (!build(&s->dist, all + nlen, ndist)) return bs_fail(&s->b, BS_BAD, "bad deflate distance codes");
    return 0;
}

/* Produces at least CHUNK bytes into the window, or finishes the stream */
static long produce(inf_t *s)
{
    while (s->unread < CHUNK && s->state != 3) {
        if (s->state == 0) {
            if (s->last) {
                s->state = 3;
                break;
            }
            if (!need(s, 3)) return -1;
            s->last = (int)(s->bits & 1);
            int type = (int)((s->bits >> 1) & 3);
            s->bits >>= 3;
            s->nbits -= 3;
            if (type == 0) {
                int drop = s->nbits & 7;
                s->bits >>= drop;
                s->nbits -= drop;
                if (!need(s, 32)) return -1;
                uint32_t len = (uint32_t)(s->bits & 0xFFFF), nlen = (uint32_t)((s->bits >> 16) & 0xFFFF);
                s->bits >>= 32;
                s->nbits -= 32;
                if ((len ^ 0xFFFF) != nlen) return bs_fail(&s->b, BS_BAD, "bad stored block");
                s->stored = len;
                s->state = 1;
            } else if (type == 1) {
                if (!s->fixed_ready) {
                    fixed_tables(s);
                    s->fixed_ready = 1;
                } else {
                    fixed_tables(s);
                }
                s->state = 2;
            } else if (type == 2) {
                s->fixed_ready = 0;
                long r = dynamic_tables(s);
                if (r < 0) return r;
                s->state = 2;
            } else {
                return bs_fail(&s->b, BS_BAD, "bad deflate block type");
            }
            continue;
        }
        if (s->state == 1) {
            if (s->stored == 0) {
                s->state = 0;
                continue;
            }
            /* whole bytes in the bit buffer first, then the input directly */
            while (s->stored && s->nbits >= 8 && s->unread < CHUNK) {
                if (overrun(s)) return bs_fail(&s->b, BS_BAD, "unexpected end of the data");
                s->win[s->wpos++ & WMASK] = (uint8_t)s->bits;
                s->wpos &= WMASK;
                s->bits >>= 8;
                s->nbits -= 8;
                s->stored--; s->unread++; s->total++;
            }
            while (s->stored && s->nbits < 8 && s->unread < CHUNK) {
                if (s->ip == s->ie) {
                    int r = refill(s);
                    if (r < 0) return -1;
                    if (r == 0) return bs_fail(&s->b, BS_BAD, "unexpected end of the data");
                }
                size_t k = s->ie - s->ip;
                if (k > s->stored) k = s->stored;
                if (k > CHUNK - s->unread) k = CHUNK - s->unread;
                for (size_t i = 0; i < k; i++) {
                    s->win[s->wpos] = s->in[s->ip + i];
                    s->wpos = (s->wpos + 1) & WMASK;
                }
                s->ip += k; s->stored -= (uint32_t)k; s->unread += (uint32_t)k; s->total += k;
            }
            continue;
        }
        /* state 2: Huffman */
        while (s->unread < CHUNK) {
            int sym = decode(s, &s->lit);
            if (sym == -2) return -1;
            if (sym < 0 || overrun(s)) return bs_fail(&s->b, BS_BAD, "bad deflate data");
            if (sym < 256) {
                s->win[s->wpos] = (uint8_t)sym;
                s->wpos = (s->wpos + 1) & WMASK;
                s->unread++; s->total++;
                continue;
            }
            if (sym == 256) {
                s->state = 0;
                break;
            }
            sym -= 257;
            if (sym >= 29) return bs_fail(&s->b, BS_BAD, "bad deflate length");
            if (!need(s, 16)) return -1;
            int len = LB[sym] + (int)(s->bits & ((1u << LE[sym]) - 1));
            s->bits >>= LE[sym];
            s->nbits -= LE[sym];
            int d = decode(s, &s->dist);
            if (d == -2) return -1;
            if (d < 0 || d >= 30 || overrun(s)) return bs_fail(&s->b, BS_BAD, "bad deflate distance");
            if (!need(s, 16)) return -1;
            uint32_t dist = DB[d] + (uint32_t)(s->bits & ((1u << DE[d]) - 1));
            s->bits >>= DE[d];
            s->nbits -= DE[d];
            if (overrun(s)) return bs_fail(&s->b, BS_BAD, "unexpected end of the data");
            if (dist > s->total || dist > 32768) return bs_fail(&s->b, BS_BAD, "deflate distance too far");
            uint32_t from = (s->wpos - dist) & WMASK;
            for (int i = 0; i < len; i++) {
                s->win[s->wpos] = s->win[from];
                s->wpos = (s->wpos + 1) & WMASK;
                from = (from + 1) & WMASK;
            }
            s->unread += (uint32_t)len;
            s->total += (uint64_t)len;
        }
    }
    return 0;
}

static long inf_read(bs_t *b, uint8_t *buf, size_t n)
{
    inf_t *s = (inf_t *)b;
    if (s->unread == 0) {
        long r = produce(s);
        if (r < 0) return -1;
        if (s->unread == 0) return 0;
    }
    size_t k = n < s->unread ? n : s->unread;
    uint32_t start = (s->wpos - s->unread) & WMASK;
    for (size_t i = 0; i < k; i++) buf[i] = s->win[(start + i) & WMASK];
    s->unread -= (uint32_t)k;
    return (long)k;
}

static void inf_close(bs_t *b)
{
    inf_t *s = (inf_t *)b;
    bs_close(s->src);
    free(s->in);
    free(s->win);
    free(s);
}

bs_t *inflate_open(bs_t *src)
{
    inf_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->in = malloc(IN_BUF);
    s->win = malloc(WIN);
    if (!s->in || !s->win) {
        free(s->in); free(s->win); free(s);
        return NULL;
    }
    s->src = src;
    s->b.read = inf_read;
    s->b.close = inf_close;
    return &s->b;
}

/* After the last block: the bytes that follow the deflate data, from the bit buffer, the input and then the source */
size_t inflate_tail(bs_t *b, uint8_t *out, size_t n)
{
    inf_t *s = (inf_t *)b;
    size_t got = 0;
    int drop = s->nbits & 7;
    s->bits >>= drop;
    s->nbits -= drop;
    while (got < n && s->nbits - s->fake >= 8) {
        out[got++] = (uint8_t)s->bits;
        s->bits >>= 8;
        s->nbits -= 8;
    }
    while (got < n && s->ip < s->ie) out[got++] = s->in[s->ip++];
    if (got < n && !s->src_eof) {
        long r = bs_read_full(s->src, out + got, n - got);
        if (r > 0) got += (size_t)r;
    }
    return got;
}
