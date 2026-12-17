/* LZMA, LZMA2 and the filters 7z and xz put in front of them (BCJ for programs, delta), as pull streams. */
#include "bigmem.h"
#include "util.h"
#include "bs.h"

#include <stdint.h>

#define IBUF (64 * 1024 + 64)

#define PROB_INIT 1024
#define TOP       (1u << 24)

typedef uint16_t prob_t;

typedef struct {
    prob_t choice, choice2, low[16 << 3], mid[16 << 3], high[256];
} lenc_t;

typedef struct {
    bs_t b, *src;
    int lzma2;
    /* range decoder */
    uint32_t range, code;
    uint8_t *ib;
    size_t ip, ie;
    int src_eof, rc_err, can_refill;
    /* model */
    unsigned lc, lp, pb;
    prob_t *lit;
    size_t lit_n;
    prob_t is_match[12 << 4], is_rep[12], is_g0[12], is_g1[12], is_g2[12], is_rep0long[12 << 4], pos_slot[4 << 6], pos_spec[116], align[16];
    lenc_t len, rlen;
    int state;
    uint32_t rep0, rep1, rep2, rep3;
    uint32_t remain_len;
    /* dictionary */
    uint8_t *dict;
    size_t dsize, dpos;
    uint64_t total;
    /* what is left to give */
    uint64_t left;   /* bytes the stream still has (UINT64_MAX when unknown) */
    int ended, props_set, need_dict_reset, need_props;
    /* lzma2 chunk */
    uint32_t chunk_left;  /* unpacked bytes of the lzma chunk still to decode */
    uint32_t raw_left;    /* ... of an uncompressed chunk */
    int in_chunk;
    size_t dict_max;
} lz_t;

/* ---------------------------------------------------------------- range decoder */

static int rc_refill(lz_t *s)
{
    if (!s->can_refill || s->src_eof) return 0;
    long r = s->src->read(s->src, s->ib, 64 * 1024);
    if (r < 0) {
        bs_pass(&s->b, s->src);
        s->rc_err = 2;
        return 0;
    }
    if (r == 0) {
        s->src_eof = 1;
        return 0;
    }
    s->ip = 0;
    s->ie = (size_t)r;
    return 1;
}

static inline uint8_t rc_byte(lz_t *s)
{
    if (s->ip == s->ie && !rc_refill(s)) {
        if (!s->rc_err) s->rc_err = 1;
        return 0;
    }
    return s->ib[s->ip++];
}

#define NORM(s) do { if ((s)->range < TOP) { (s)->range <<= 8; (s)->code = ((s)->code << 8) | rc_byte(s); } } while (0)

static inline int bit(lz_t *s, prob_t *p)
{
    NORM(s);
    uint32_t bound = (s->range >> 11) * *p;
    if (s->code < bound) {
        s->range = bound;
        *p = (prob_t)(*p + ((2048 - *p) >> 5));
        return 0;
    }
    s->range -= bound;
    s->code -= bound;
    *p = (prob_t)(*p - (*p >> 5));
    return 1;
}

static inline uint32_t tree(lz_t *s, prob_t *p, int bits)
{
    uint32_t m = 1;
    for (int i = 0; i < bits; i++) m = (m << 1) | (uint32_t)bit(s, p + m);
    return m - (1u << bits);
}

static inline uint32_t rtree(lz_t *s, prob_t *p, int bits)
{
    uint32_t m = 1, r = 0;
    for (int i = 0; i < bits; i++) {
        uint32_t b = (uint32_t)bit(s, p + m);
        m = (m << 1) | b;
        r |= b << i;
    }
    return r;
}

static uint32_t direct(lz_t *s, int bits)
{
    uint32_t r = 0;
    while (bits--) {
        NORM(s);
        s->range >>= 1;
        uint32_t b = s->code >= s->range;
        if (b) s->code -= s->range;
        r = (r << 1) | b;
    }
    return r;
}

static int rc_init(lz_t *s)
{
    s->range = 0xFFFFFFFFu;
    s->code = 0;
    if (rc_byte(s) != 0) return 0;
    for (int i = 0; i < 4; i++) s->code = (s->code << 8) | rc_byte(s);
    return !s->rc_err;
}

static uint32_t decode_len(lz_t *s, lenc_t *l, unsigned pos_state)
{
    if (!bit(s, &l->choice)) return tree(s, l->low + (pos_state << 3), 3);
    if (!bit(s, &l->choice2)) return 8 + tree(s, l->mid + (pos_state << 3), 3);
    return 16 + tree(s, l->high, 8);
}

/* ---------------------------------------------------------------- the model */

static int model_alloc(lz_t *s)
{
    size_t n = (size_t)0x300 << (s->lc + s->lp);
    if (n != s->lit_n) {
        free(s->lit);
        s->lit = malloc(n * sizeof(prob_t));
        s->lit_n = s->lit ? n : 0;
        if (!s->lit) return 0;
    }
    return 1;
}

static void state_reset(lz_t *s)
{
    for (size_t i = 0; i < s->lit_n; i++) s->lit[i] = PROB_INIT;
    prob_t *a[] = { s->is_match, s->is_rep, s->is_g0, s->is_g1, s->is_g2, s->is_rep0long, s->pos_slot, s->pos_spec, s->align };
    size_t n[] = { sizeof(s->is_match), sizeof(s->is_rep), sizeof(s->is_g0), sizeof(s->is_g1), sizeof(s->is_g2), sizeof(s->is_rep0long), sizeof(s->pos_slot), sizeof(s->pos_spec), sizeof(s->align) };
    for (int k = 0; k < 9; k++)
        for (size_t i = 0; i < n[k] / sizeof(prob_t); i++) a[k][i] = PROB_INIT;
    lenc_t *ls[2] = { &s->len, &s->rlen };
    for (int k = 0; k < 2; k++) {
        prob_t *p = (prob_t *)ls[k];
        for (size_t i = 0; i < sizeof(lenc_t) / sizeof(prob_t); i++) p[i] = PROB_INIT;
    }
    s->state = 0;
    s->rep0 = s->rep1 = s->rep2 = s->rep3 = 0;
    s->remain_len = 0;
}

static int set_props(lz_t *s, uint8_t d)
{
    if (d >= 9 * 5 * 5) return 0;
    s->lc = d % 9;
    d /= 9;
    s->lp = d % 5;
    s->pb = d / 5;
    return model_alloc(s);
}

/* Decodes up to want bytes of the lzma data into the dictionary (no wrap: the caller keeps want within the
 * end of it). Returns the count, or -1 on a failure. Sets s->ended on the end marker. */
static long decode_run(lz_t *s, size_t want)
{
    size_t start = s->dpos, end = start + want;
    uint8_t *d = s->dict;
    size_t dpos = s->dpos;
    unsigned pbmask = (1u << s->pb) - 1, lpmask = (1u << s->lp) - 1;
    uint64_t total = s->total;
    size_t hist_max = s->dsize;
    while (dpos < end) {
        if (s->remain_len) {
            size_t k = end - dpos < s->remain_len ? end - dpos : s->remain_len;
            size_t from = dpos >= (size_t)s->rep0 + 1 ? dpos - s->rep0 - 1 : dpos + s->dsize - s->rep0 - 1;
            for (size_t i = 0; i < k; i++) {
                d[dpos++] = d[from++];
                if (from == s->dsize) from = 0;
            }
            s->remain_len -= (uint32_t)k;
            total += k;
            continue;
        }
        if (s->rc_err) return s->b.code ? -1 : bs_fail(&s->b, BS_BAD, "unexpected end of the data");
        unsigned pos_state = (unsigned)total & pbmask;
        int st = s->state;
        if (!bit(s, &s->is_match[(st << 4) + pos_state])) {
            uint8_t prev = total ? d[dpos ? dpos - 1 : s->dsize - 1] : 0;
            prob_t *pr = s->lit + (size_t)0x300 * ((((unsigned)total & lpmask) << s->lc) + (prev >> (8 - s->lc)));
            unsigned sym = 1;
            if (st < 7) {
                while (sym < 0x100) sym = (sym << 1) | (unsigned)bit(s, pr + sym);
            } else {
                size_t mp = dpos >= (size_t)s->rep0 + 1 ? dpos - s->rep0 - 1 : dpos + s->dsize - s->rep0 - 1;
                unsigned mb = d[mp], offs = 0x100;
                while (sym < 0x100) {
                    mb <<= 1;
                    unsigned b = mb & offs;
                    int r = bit(s, pr + offs + b + sym);
                    sym = (sym << 1) | (unsigned)r;
                    if (r) offs &= b;
                    else offs &= ~b;
                }
            }
            d[dpos++] = (uint8_t)sym;
            total++;
            s->state = st < 4 ? 0 : st < 10 ? st - 3 : st - 6;
            continue;
        }
        uint32_t len;
        if (!bit(s, &s->is_rep[st])) {
            s->rep3 = s->rep2;
            s->rep2 = s->rep1;
            s->rep1 = s->rep0;
            len = decode_len(s, &s->len, pos_state);
            s->state = st < 7 ? 7 : 10;
            uint32_t slot = tree(s, s->pos_slot + ((len < 4 ? len : 3) << 6), 6);
            uint32_t dist;
            if (slot < 4) {
                dist = slot;
            } else {
                int nd = (int)(slot >> 1) - 1;
                dist = (2 | (slot & 1)) << nd;
                if (slot < 14) {
                    dist += rtree(s, s->pos_spec + dist - slot - 1, nd);
                } else {
                    dist += direct(s, nd - 4) << 4;
                    dist += rtree(s, s->align, 4);
                }
            }
            if (dist == 0xFFFFFFFFu) {
                s->ended = 1;
                break;
            }
            s->rep0 = dist;
        } else {
            if (total == 0) return bs_fail(&s->b, BS_BAD, "bad lzma data");
            if (!bit(s, &s->is_g0[st])) {
                if (!bit(s, &s->is_rep0long[(st << 4) + pos_state])) {
                    size_t mp = dpos >= (size_t)s->rep0 + 1 ? dpos - s->rep0 - 1 : dpos + s->dsize - s->rep0 - 1;
                    if ((uint64_t)s->rep0 >= total || s->rep0 >= hist_max) return bs_fail(&s->b, BS_BAD, "bad lzma data");
                    d[dpos++] = d[mp];
                    total++;
                    s->state = st < 7 ? 9 : 11;
                    continue;
                }
            } else {
                uint32_t dist;
                if (!bit(s, &s->is_g1[st])) {
                    dist = s->rep1;
                } else {
                    if (!bit(s, &s->is_g2[st])) {
                        dist = s->rep2;
                    } else {
                        dist = s->rep3;
                        s->rep3 = s->rep2;
                    }
                    s->rep2 = s->rep1;
                }
                s->rep1 = s->rep0;
                s->rep0 = dist;
            }
            len = decode_len(s, &s->rlen, pos_state);
            s->state = st < 7 ? 8 : 11;
        }
        if ((uint64_t)s->rep0 >= total || s->rep0 >= hist_max) return bs_fail(&s->b, BS_BAD, "bad lzma data");
        s->remain_len = len + 2;
    }
    s->dpos = dpos;
    s->total = total;
    if (s->rc_err) return s->b.code ? -1 : bs_fail(&s->b, BS_BAD, "unexpected end of the data");
    return (long)(dpos - start);
}

/* ---------------------------------------------------------------- the stream */

static long lz_read(bs_t *b, uint8_t *buf, size_t n)
{
    lz_t *s = (lz_t *)b;
    for (;;) {
        if (s->ended || s->left == 0) return 0;
        if (s->dpos == s->dsize) s->dpos = 0;
        size_t want = n;
        if (want > s->dsize - s->dpos) want = s->dsize - s->dpos;
        if (want > s->left) want = (size_t)s->left;
        size_t start = s->dpos;
        long got;
        if (!s->lzma2) {
            got = decode_run(s, want);
            if (got < 0) return -1;
        } else {
            if (!s->in_chunk) {
                uint8_t h[6];
                long r = bs_read_full(s->src, h, 1);
                if (r < 0) return bs_pass(b, s->src);
                if (r == 0 || h[0] == 0) {
                    s->ended = 1;
                    if (r == 0) return bs_fail(b, BS_BAD, "unexpected end of the data");
                    return 0;
                }
                if (h[0] == 1 || h[0] == 2) {
                    if (bs_read_full(s->src, h + 1, 2) != 2) return bs_fail(b, BS_BAD, "unexpected end of the data");
                    if (h[0] == 1) s->need_dict_reset = 0;
                    else if (s->need_dict_reset) return bs_fail(b, BS_BAD, "bad lzma2 data");
                    s->raw_left = (uint32_t)((h[1] << 8 | h[2]) + 1);
                    s->in_chunk = 1;
                    s->chunk_left = 0;
                    if (h[0] == 1) { s->total = 0; s->dpos = 0; }
                } else if (h[0] >= 0x80) {
                    if (bs_read_full(s->src, h + 1, 4) != 4) return bs_fail(b, BS_BAD, "unexpected end of the data");
                    uint32_t usz = (uint32_t)((h[0] & 0x1F) << 16 | h[1] << 8 | h[2]) + 1, psz = (uint32_t)(h[3] << 8 | h[4]) + 1;
                    int mode = (h[0] >> 5) & 3;
                    if (mode == 3) { s->need_dict_reset = 0; s->total = 0; s->dpos = 0; }
                    if (s->need_dict_reset) return bs_fail(b, BS_BAD, "bad lzma2 data");
                    if (mode >= 2) {
                        uint8_t pr;
                        if (bs_read_full(s->src, &pr, 1) != 1) return bs_fail(b, BS_BAD, "unexpected end of the data");
                        if (!set_props(s, pr) || s->lc + s->lp > 4) return bs_fail(b, BS_BAD, "bad lzma2 properties");
                        s->props_set = 1;
                    } else if (!s->props_set) {
                        return bs_fail(b, BS_BAD, "bad lzma2 data");
                    }
                    if (mode >= 1) state_reset(s);
                    if (bs_read_full(s->src, s->ib, psz) != (long)psz) return bs_fail(b, BS_BAD, "unexpected end of the data");
                    s->ip = 0;
                    s->ie = psz;
                    s->can_refill = 0;
                    s->rc_err = 0;
                    if (!rc_init(s)) return bs_fail(b, BS_BAD, "bad lzma2 data");
                    s->chunk_left = usz;
                    s->raw_left = 0;
                    s->in_chunk = 1;
                } else {
                    return bs_fail(b, BS_BAD, "bad lzma2 data");
                }
                continue;
            }
            if (s->raw_left) {
                if (want > s->raw_left) want = s->raw_left;
                if (bs_read_full(s->src, s->dict + s->dpos, want) != (long)want) return bs_fail(b, BS_BAD, "unexpected end of the data");
                s->dpos += want;
                s->total += want;
                s->raw_left -= (uint32_t)want;
                got = (long)want;
                if (!s->raw_left) s->in_chunk = 0;
            } else {
                if (want > s->chunk_left) want = s->chunk_left;
                got = decode_run(s, want);
                if (got < 0) return -1;
                if (s->ended) return bs_fail(b, BS_BAD, "bad lzma2 data");
                s->chunk_left -= (uint32_t)got;
                if (!s->chunk_left) {
                    if (s->remain_len) return bs_fail(b, BS_BAD, "bad lzma2 data");
                    s->in_chunk = 0;
                }
            }
        }
        if (got == 0 && s->ended) return 0;
        if (got == 0) continue;
        memcpy(buf, s->dict + start, (size_t)got);
        if (s->left != UINT64_MAX) s->left -= (uint64_t)got;
        return got;
    }
}

static void lz_close(bs_t *b)
{
    lz_t *s = (lz_t *)b;
    bs_close(s->src);
    big_free(s->dict);
    free(s->lit);
    free(s->ib);
    free(s);
}

static lz_t *lz_new(bs_t *src, size_t dict, size_t dict_max)
{
    lz_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    if (dict < 4096) dict = 4096;
    if (dict > dict_max) dict = dict_max;
    s->dict = big_alloc(dict);
    s->ib = malloc(IBUF);
    if (!s->dict || !s->ib) {
        big_free(s->dict); free(s->ib); free(s);
        return NULL;
    }
    s->dsize = dict;
    s->src = src;
    s->b.read = lz_read;
    s->b.close = lz_close;
    s->left = UINT64_MAX;
    s->dict_max = dict_max;
    return s;
}

bs_t *lzma_open(bs_t *src, const uint8_t props[5], uint64_t usize, size_t dict_max)
{
    uint32_t dsz = (uint32_t)(props[1] | props[2] << 8 | props[3] << 16 | (uint32_t)props[4] << 24);
    size_t d = dsz;
    if (usize != UINT64_MAX && usize < d) d = (size_t)usize;
    lz_t *s = lz_new(src, d, dict_max);
    if (!s) return NULL;
    s->left = usize;
    s->can_refill = 1;
    if (!set_props(s, props[0])) {
        s->b.err[0] = 0;
        s->src = NULL; /* the caller still owns src when this fails */
        lz_close(&s->b);
        return NULL;
    }
    state_reset(s);
    if (usize != 0 && !rc_init(s)) {
        s->rc_err = 1;
    }
    return &s->b;
}

bs_t *lzma2_open(bs_t *src, uint8_t dict_prop, size_t dict_max)
{
    if (dict_prop > 40) return NULL;
    uint64_t d = dict_prop == 40 ? 0xFFFFFFFFu : (uint64_t)(2 | (dict_prop & 1)) << (dict_prop / 2 + 11);
    lz_t *s = lz_new(src, (size_t)(d > dict_max ? dict_max : d), dict_max);
    if (!s) return NULL;
    s->lzma2 = 1;
    s->need_dict_reset = 1;
    return &s->b;
}

/* ---------------------------------------------------------------- filters */

#define FBUF (64 * 1024)

typedef struct {
    bs_t b, *src;
    int kind;
    uint8_t *buf;
    size_t pos, done, have;
    int eof;
    uint32_t now;
    uint32_t prev_mask, prev_pos; /* x86 */
} bcj_t;

static int x86_ok(uint8_t b) { return b == 0x00 || b == 0xFF; }

static size_t bcj_x86(bcj_t *s, uint8_t *p, size_t size)
{
    static const int allowed[8] = { 1, 1, 1, 0, 1, 0, 0, 0 };
    static const uint32_t bitno[8] = { 0, 1, 2, 2, 3, 3, 3, 3 };
    uint32_t prev_mask = s->prev_mask, prev_pos = s->prev_pos, now = s->now;
    size_t pos = 0;
    if (size < 5) return 0;
    if (now - prev_pos > 5) prev_pos = now - 5;
    size_t limit = size - 5;
    while (pos <= limit) {
        uint8_t b = p[pos];
        if (b != 0xE8 && b != 0xE9) {
            pos++;
            continue;
        }
        uint32_t off = now + (uint32_t)pos - prev_pos;
        prev_pos = now + (uint32_t)pos;
        if (off > 5) {
            prev_mask = 0;
        } else {
            for (uint32_t i = 0; i < off; i++) {
                prev_mask &= 0x77;
                prev_mask <<= 1;
            }
        }
        b = p[pos + 4];
        if (x86_ok(b) && allowed[(prev_mask >> 1) & 7] && (prev_mask >> 1) < 0x10) {
            uint32_t src = (uint32_t)b << 24 | (uint32_t)p[pos + 3] << 16 | (uint32_t)p[pos + 2] << 8 | p[pos + 1], dest;
            for (;;) {
                dest = src - (now + (uint32_t)pos + 5);
                if (prev_mask == 0) break;
                uint32_t i = bitno[prev_mask >> 1];
                b = (uint8_t)(dest >> (24 - i * 8));
                if (!x86_ok(b)) break;
                src = dest ^ ((1u << (32 - i * 8)) - 1);
            }
            p[pos + 4] = (uint8_t)(~(((dest >> 24) & 1) - 1));
            p[pos + 3] = (uint8_t)(dest >> 16);
            p[pos + 2] = (uint8_t)(dest >> 8);
            p[pos + 1] = (uint8_t)dest;
            pos += 5;
            prev_mask = 0;
        } else {
            pos++;
            prev_mask |= 1;
            if (x86_ok(b)) prev_mask |= 0x10;
        }
    }
    s->prev_mask = prev_mask;
    s->prev_pos = prev_pos;
    return pos;
}

static size_t bcj_other(bcj_t *s, uint8_t *p, size_t size)
{
    size_t i = 0;
    uint32_t now = s->now;
    switch (s->kind) {
    case BCJ_ARM:
        for (; i + 4 <= size; i += 4)
            if (p[i + 3] == 0xEB) {
                uint32_t src = (uint32_t)p[i + 2] << 16 | (uint32_t)p[i + 1] << 8 | p[i];
                src <<= 2;
                uint32_t dest = src - (now + (uint32_t)i + 8);
                dest >>= 2;
                p[i + 2] = (uint8_t)(dest >> 16); p[i + 1] = (uint8_t)(dest >> 8); p[i] = (uint8_t)dest;
            }
        return i;
    case BCJ_ARMT:
        for (; i + 4 <= size; i += 2)
            if ((p[i + 1] & 0xF8) == 0xF0 && (p[i + 3] & 0xF8) == 0xF8) {
                uint32_t src = (((uint32_t)p[i + 1] & 7) << 19) | ((uint32_t)p[i] << 11) | (((uint32_t)p[i + 3] & 7) << 8) | p[i + 2];
                src <<= 1;
                uint32_t dest = src - (now + (uint32_t)i + 4);
                dest >>= 1;
                p[i + 1] = (uint8_t)(0xF0 | ((dest >> 19) & 7));
                p[i] = (uint8_t)(dest >> 11);
                p[i + 3] = (uint8_t)(0xF8 | ((dest >> 8) & 7));
                p[i + 2] = (uint8_t)dest;
                i += 2;
            }
        return i;
    case BCJ_PPC:
        for (; i + 4 <= size; i += 4)
            if ((p[i] >> 2) == 0x12 && (p[i + 3] & 3) == 1) {
                uint32_t src = ((uint32_t)(p[i] & 3) << 24) | ((uint32_t)p[i + 1] << 16) | ((uint32_t)p[i + 2] << 8) | (p[i + 3] & ~3u);
                uint32_t dest = src - (now + (uint32_t)i);
                p[i] = (uint8_t)(0x48 | ((dest >> 24) & 3));
                p[i + 1] = (uint8_t)(dest >> 16);
                p[i + 2] = (uint8_t)(dest >> 8);
                p[i + 3] = (uint8_t)((p[i + 3] & 3) | (dest & ~3u));
            }
        return i;
    case BCJ_SPARC:
        for (; i + 4 <= size; i += 4)
            if ((p[i] == 0x40 && (p[i + 1] & 0xC0) == 0x00) || (p[i] == 0x7F && (p[i + 1] & 0xC0) == 0xC0)) {
                uint32_t src = (uint32_t)p[i] << 24 | (uint32_t)p[i + 1] << 16 | (uint32_t)p[i + 2] << 8 | p[i + 3];
                src <<= 2;
                uint32_t dest = src - (now + (uint32_t)i);
                dest >>= 2;
                dest = (((0 - ((dest >> 22) & 1)) << 22) & 0x3FFFFFFF) | (dest & 0x3FFFFF) | 0x40000000;
                p[i] = (uint8_t)(dest >> 24); p[i + 1] = (uint8_t)(dest >> 16); p[i + 2] = (uint8_t)(dest >> 8); p[i + 3] = (uint8_t)dest;
            }
        return i;
    case BCJ_ARM64:
        for (; i + 4 <= size; i += 4) {
            uint32_t v = (uint32_t)p[i] | (uint32_t)p[i + 1] << 8 | (uint32_t)p[i + 2] << 16 | (uint32_t)p[i + 3] << 24;
            uint32_t pc = now + (uint32_t)i;
            if ((v >> 26) == 0x25) { /* BL */
                uint32_t dest = v - (pc >> 2);
                v = 0x94000000u | (dest & 0x03FFFFFFu);
            } else if ((v & 0x9F000000u) == 0x90000000u) { /* ADRP */
                uint32_t z = ((v >> 29) & 3) | ((v >> 3) & 0x1FFFFCu);
                if (((z + 0x20000u) & 0x1C0000u) != 0) continue;
                z -= pc >> 12;
                v &= 0x9000001Fu;
                v |= (z & 3) << 29;
                v |= (z & 0x3FFFCu) << 3;
                v |= (0u - (z & 0x20000u)) & 0xE00000u;
            } else {
                continue;
            }
            p[i] = (uint8_t)v; p[i + 1] = (uint8_t)(v >> 8); p[i + 2] = (uint8_t)(v >> 16); p[i + 3] = (uint8_t)(v >> 24);
        }
        return i;
    default:
        return size; /* IA64 and the rest are left as they are */
    }
}

static long bcj_read(bs_t *b, uint8_t *out, size_t n)
{
    bcj_t *s = (bcj_t *)b;
    if (s->pos == s->done) {
        if (s->eof && s->have == s->done) return 0;
        size_t keep = s->have - s->done;
        memmove(s->buf, s->buf + s->done, keep);
        s->have = keep;
        s->pos = s->done = 0;
        while (s->have < FBUF && !s->eof) {
            long r = s->src->read(s->src, s->buf + s->have, FBUF - s->have);
            if (r < 0) return bs_pass(b, s->src);
            if (r == 0) s->eof = 1;
            else s->have += (size_t)r;
        }
        size_t used = s->kind == BCJ_X86 ? bcj_x86(s, s->buf, s->have) : bcj_other(s, s->buf, s->have);
        s->now += (uint32_t)used;
        s->done = s->eof ? s->have : used;
        if (s->done == 0) return 0;
    }
    size_t k = s->done - s->pos < n ? s->done - s->pos : n;
    memcpy(out, s->buf + s->pos, k);
    s->pos += k;
    return (long)k;
}

static void bcj_close(bs_t *b)
{
    bcj_t *s = (bcj_t *)b;
    bs_close(s->src);
    free(s->buf);
    free(s);
}

bs_t *bcj_open(bs_t *src, int kind)
{
    bcj_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->buf = malloc(FBUF);
    if (!s->buf) {
        free(s);
        return NULL;
    }
    s->src = src;
    s->kind = kind;
    s->prev_pos = (uint32_t)-5;
    s->b.read = bcj_read;
    s->b.close = bcj_close;
    return &s->b;
}

typedef struct {
    bs_t b, *src;
    int dist;
    uint8_t hist[256];
    int pos;
} delta_t;

static long delta_read(bs_t *b, uint8_t *out, size_t n)
{
    delta_t *s = (delta_t *)b;
    long r = s->src->read(s->src, out, n);
    if (r < 0) return bs_pass(b, s->src);
    for (long i = 0; i < r; i++) {
        uint8_t v = (uint8_t)(out[i] + s->hist[(s->pos + 256 - s->dist) & 255]);
        s->hist[s->pos & 255] = v;
        s->pos = (s->pos + 1) & 255;
        out[i] = v;
    }
    return r;
}

static void delta_close(bs_t *b)
{
    delta_t *s = (delta_t *)b;
    bs_close(s->src);
    free(s);
}

bs_t *delta_open(bs_t *src, int distance)
{
    delta_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->src = src;
    s->dist = distance;
    s->b.read = delta_read;
    s->b.close = delta_close;
    return &s->b;
}

/* ---------------------------------------------------------------- a stream cut short */

typedef struct {
    bs_t b, *src;
    uint64_t left;
} lim_t;

static long lim_read(bs_t *b, uint8_t *out, size_t n)
{
    lim_t *s = (lim_t *)b;
    if (s->left == 0) return 0;
    if (n > s->left) n = (size_t)s->left;
    long r = s->src->read(s->src, out, n);
    if (r < 0) return bs_pass(b, s->src);
    if (r == 0) return bs_fail(b, BS_BAD, "unexpected end of the data");
    s->left -= (uint64_t)r;
    return r;
}

static void lim_close(bs_t *b)
{
    lim_t *s = (lim_t *)b;
    bs_close(s->src);
    free(s);
}

bs_t *limit_open(bs_t *src, uint64_t n)
{
    lim_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->src = src;
    s->left = n;
    s->b.read = lim_read;
    s->b.close = lim_close;
    return &s->b;
}

/* ---------------------------------------------------------------- a loan */

typedef struct {
    bs_t b, *src;
} loan_t;

static long loan_read(bs_t *b, uint8_t *out, size_t n)
{
    loan_t *s = (loan_t *)b;
    long r = s->src->read(s->src, out, n);
    if (r < 0) return bs_pass(b, s->src);
    return r;
}

static void loan_close(bs_t *b) { free(b); }

bs_t *borrow_open(bs_t *src)
{
    loan_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->src = src;
    s->b.read = loan_read;
    s->b.close = loan_close;
    return &s->b;
}
