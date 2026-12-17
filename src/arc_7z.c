/* .7z: the container (headers, folders, coders) and the way a folder is unpacked: copy, LZMA, LZMA2, deflate,
 * the BCJ filters, delta and AES-256 (a password). A 7z cut in parts (.7z.001) is read as one file. */
#include "arcx.h"
#include "crypt.h"
#include "readahead.h"

#include <stdlib.h>
#include <string.h>

#define DICT_MAX    ((size_t)256 << 20)
#define HEADER_MAX  ((uint64_t)256 << 20)
#define MAX_CODERS  4
#define MAX_COUNT   (1u << 22)

typedef struct {
    uint64_t id;
    int nin, nout, inbase;
    uint8_t props[40];
    size_t plen;
} coder_t;

typedef struct {
    int ncoders, nbind, npacked;
    coder_t c[MAX_CODERS];
    uint32_t bind_in[MAX_CODERS], bind_out[MAX_CODERS], packed_in[MAX_CODERS];
    uint64_t unpack[MAX_CODERS];
    int crc_def;
    uint32_t crc;
    uint64_t nsub;       /* files in it */
    uint64_t first_pack; /* index of its packed stream */
    int aes;
} folder_t;

typedef struct {
    folder_t *f;
    uint32_t nf;
    uint64_t *pack_size;
    uint32_t np;
    uint64_t pack_pos;
    uint64_t *sub_size;
    uint32_t *sub_crc;
    uint8_t *sub_crc_def;
    uint64_t nsub;
} streams_t;

typedef struct {
    char *name;
    uint64_t size;
    uint32_t crc;
    int crc_def, dir, link, has_stream, folder;
} file7_t;

typedef struct {
    arcx_t a;
    streams_t st;
    file7_t *files;
    uint32_t nfiles;
    uint64_t *pack_off; /* where each packed stream starts, in the file */
    /* reading */
    int64_t idx;        /* the entry returned last */
    int cur_open;
    int fs_folder;
    bs_t *fs;
    uint64_t left;      /* of the current entry */
    uint32_t crc_run;
    int has_key;
    uint8_t key_salt[16], key[32];
    int key_slen, key_cycles;
} sz_t;

/* ---------------------------------------------------------------- a reader over a header in memory */

typedef struct {
    const uint8_t *p;
    size_t n, pos;
    int err;
} rd_t;

static uint8_t r8(rd_t *r)
{
    if (r->pos >= r->n) {
        r->err = 1;
        return 0;
    }
    return r->p[r->pos++];
}

static uint32_t r32(rd_t *r)
{
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)r8(r) << (8 * i);
    return v;
}

static uint64_t rnum(rd_t *r)
{
    uint8_t first = r8(r), mask = 0x80;
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) {
        if (!(first & mask)) {
            v += (uint64_t)(first & (mask - 1)) << (8 * i);
            return v;
        }
        v |= (uint64_t)r8(r) << (8 * i);
        mask >>= 1;
    }
    return v;
}

static void rskip(rd_t *r, uint64_t n)
{
    if (n > r->n - r->pos) {
        r->err = 1;
        r->pos = r->n;
    } else {
        r->pos += (size_t)n;
    }
}

/* n bits, the first in the top bit of the first byte */
static uint8_t *rbits(rd_t *r, uint64_t n)
{
    uint8_t *v = calloc((size_t)n + 1, 1);
    if (!v) {
        r->err = 2;
        return NULL;
    }
    uint8_t b = 0, m = 0;
    for (uint64_t i = 0; i < n; i++) {
        if (!m) {
            b = r8(r);
            m = 0x80;
        }
        v[i] = (b & m) != 0;
        m >>= 1;
    }
    return v;
}

/* "all defined" byte, then a bit vector if not all */
static uint8_t *rdefined(rd_t *r, uint64_t n)
{
    if (r8(r)) {
        uint8_t *v = malloc((size_t)n + 1);
        if (!v) {
            r->err = 2;
            return NULL;
        }
        memset(v, 1, (size_t)n + 1);
        return v;
    }
    return rbits(r, n);
}

/* ---------------------------------------------------------------- StreamsInfo */

static void streams_free(streams_t *s)
{
    free(s->f);
    free(s->pack_size);
    free(s->sub_size);
    free(s->sub_crc);
    free(s->sub_crc_def);
    memset(s, 0, sizeof(*s));
}

static int parse_streams(rd_t *r, streams_t *s, int *unsupported)
{
    uint64_t t;
    memset(s, 0, sizeof(*s));
    for (;;) {
        t = rnum(r);
        if (r->err) return 0;
        if (t == 0) return 1;
        if (t == 6) { /* PackInfo */
            s->pack_pos = rnum(r);
            uint64_t n = rnum(r);
            if (n > MAX_COUNT || n > r->n) return 0;
            s->np = (uint32_t)n;
            s->pack_size = calloc(n + 1, sizeof(uint64_t));
            if (!s->pack_size) return 0;
            for (;;) {
                uint64_t u = rnum(r);
                if (r->err) return 0;
                if (u == 0) break;
                if (u == 9) {
                    for (uint32_t i = 0; i < s->np; i++) s->pack_size[i] = rnum(r);
                } else if (u == 0xA) {
                    uint8_t *d = rdefined(r, s->np);
                    for (uint32_t i = 0; d && i < s->np; i++)
                        if (d[i]) r32(r);
                    free(d);
                } else {
                    return 0;
                }
            }
        } else if (t == 7) { /* UnpackInfo */
            if (rnum(r) != 0xB) return 0;
            uint64_t n = rnum(r);
            if (n > MAX_COUNT || n > r->n) return 0;
            if (r8(r) != 0) return 0; /* external */
            s->nf = (uint32_t)n;
            s->f = calloc(n + 1, sizeof(folder_t));
            if (!s->f) return 0;
            uint64_t pk = 0;
            for (uint32_t i = 0; i < s->nf; i++) {
                folder_t *f = &s->f[i];
                uint64_t nc = rnum(r), tin = 0, tout = 0;
                if (r->err || nc == 0 || nc > MAX_CODERS) {
                    if (!r->err) *unsupported = 1;
                    return 0;
                }
                f->ncoders = (int)nc;
                for (int k = 0; k < f->ncoders; k++) {
                    coder_t *c = &f->c[k];
                    uint8_t fl = r8(r);
                    int idsz = fl & 15;
                    if (idsz > 8) return 0;
                    for (int j = 0; j < idsz; j++) c->id = c->id << 8 | r8(r);
                    c->nin = c->nout = 1;
                    if (fl & 0x10) {
                        c->nin = (int)rnum(r);
                        c->nout = (int)rnum(r);
                    }
                    if (fl & 0x20) {
                        uint64_t pl = rnum(r);
                        if (pl > sizeof(c->props)) {
                            if (pl > r->n) return 0;
                            rskip(r, pl); /* longer than any we use */
                            c->plen = 0;
                        } else {
                            c->plen = (size_t)pl;
                            for (size_t j = 0; j < c->plen; j++) c->props[j] = r8(r);
                        }
                    }
                    if (fl & 0x80) {
                        *unsupported = 1;
                        return 0;
                    }
                    if (c->nin < 1 || c->nin > 4 || c->nout != 1) {
                        *unsupported = 1;
                        return 0;
                    }
                    c->inbase = (int)tin;
                    tin += (uint64_t)c->nin;
                    tout += (uint64_t)c->nout;
                    if (c->id == 0x06F10701) f->aes = 1;
                }
                f->nbind = (int)tout - 1;
                if (f->nbind < 0 || f->nbind > MAX_CODERS) return 0;
                for (int k = 0; k < f->nbind; k++) {
                    f->bind_in[k] = (uint32_t)rnum(r);
                    f->bind_out[k] = (uint32_t)rnum(r);
                }
                f->npacked = (int)tin - f->nbind;
                if (f->npacked < 1 || f->npacked > MAX_CODERS) {
                    *unsupported = 1;
                    return 0;
                }
                if (f->npacked == 1) {
                    /* the one input not fed by another coder */
                    for (uint32_t in = 0; in < tin; in++) {
                        int bound = 0;
                        for (int k = 0; k < f->nbind; k++)
                            if (f->bind_in[k] == in) bound = 1;
                        if (!bound) f->packed_in[0] = in;
                    }
                } else {
                    for (int k = 0; k < f->npacked; k++) f->packed_in[k] = (uint32_t)rnum(r);
                }
                f->first_pack = pk;
                pk += (uint64_t)f->npacked;
                f->nsub = 1;
            }
            if (rnum(r) != 0xC) return 0;
            for (uint32_t i = 0; i < s->nf; i++)
                for (int k = 0; k < s->f[i].ncoders; k++) s->f[i].unpack[k] = rnum(r);
            for (;;) {
                uint64_t u = rnum(r);
                if (r->err) return 0;
                if (u == 0) break;
                if (u == 0xA) {
                    uint8_t *d = rdefined(r, s->nf);
                    for (uint32_t i = 0; d && i < s->nf; i++)
                        if (d[i]) {
                            s->f[i].crc_def = 1;
                            s->f[i].crc = r32(r);
                        }
                    free(d);
                } else {
                    return 0;
                }
            }
        } else if (t == 8) { /* SubStreamsInfo */
            uint64_t u = rnum(r);
            if (u == 0xD) {
                for (uint32_t i = 0; i < s->nf; i++) {
                    s->f[i].nsub = rnum(r);
                    if (s->f[i].nsub > MAX_COUNT) return 0;
                }
                u = rnum(r);
            }
            uint64_t total = 0;
            for (uint32_t i = 0; i < s->nf; i++) total += s->f[i].nsub;
            if (total > MAX_COUNT || r->err) return 0;
            s->nsub = total;
            s->sub_size = calloc(total + 1, sizeof(uint64_t));
            s->sub_crc = calloc(total + 1, sizeof(uint32_t));
            s->sub_crc_def = calloc(total + 1, 1);
            if (!s->sub_size || !s->sub_crc || !s->sub_crc_def) return 0;
            uint64_t k = 0;
            for (uint32_t i = 0; i < s->nf; i++) {
                folder_t *f = &s->f[i];
                if (f->nsub == 0) continue;
                uint64_t sum = 0, fsz = f->unpack[f->ncoders - 1];
                /* the final out stream is the one no bind pair takes */
                for (int c = 0; c < f->ncoders; c++) {
                    int taken = 0;
                    for (int b = 0; b < f->nbind; b++)
                        if (f->bind_out[b] == (uint32_t)c) taken = 1;
                    if (!taken) fsz = f->unpack[c];
                }
                if (u == 9) {
                    for (uint64_t j = 0; j + 1 < f->nsub; j++) {
                        uint64_t v = rnum(r);
                        s->sub_size[k + j] = v;
                        sum += v;
                    }
                } else if (f->nsub > 1) {
                    return 0;
                }
                if (sum > fsz) return 0;
                s->sub_size[k + f->nsub - 1] = fsz - sum;
                k += f->nsub;
            }
            if (u == 9) u = rnum(r);
            /* CRCs: those the folders do not already give */
            k = 0;
            for (uint32_t i = 0; i < s->nf; i++) {
                if (s->f[i].nsub == 1 && s->f[i].crc_def) {
                    s->sub_crc[k] = s->f[i].crc;
                    s->sub_crc_def[k] = 1;
                }
                k += s->f[i].nsub;
            }
            while (u != 0 && !r->err) {
                if (u == 0xA) {
                    uint64_t need = 0;
                    for (uint32_t i = 0; i < s->nf; i++)
                        if (!(s->f[i].nsub == 1 && s->f[i].crc_def)) need += s->f[i].nsub;
                    uint8_t *d = rdefined(r, need);
                    uint64_t di = 0;
                    k = 0;
                    for (uint32_t i = 0; d && i < s->nf; i++) {
                        if (s->f[i].nsub == 1 && s->f[i].crc_def) {
                            k++;
                            continue;
                        }
                        for (uint64_t j = 0; j < s->f[i].nsub; j++, k++, di++)
                            if (d[di]) {
                                s->sub_crc_def[k] = 1;
                                s->sub_crc[k] = r32(r);
                            }
                    }
                    free(d);
                } else {
                    return 0;
                }
                u = rnum(r);
            }
        } else {
            return 0;
        }
    }
}

/* Without a SubStreamsInfo each folder is one stream */
static int streams_finish(streams_t *s)
{
    if (s->sub_size) return 1;
    s->nsub = s->nf;
    s->sub_size = calloc(s->nf + 1, sizeof(uint64_t));
    s->sub_crc = calloc(s->nf + 1, sizeof(uint32_t));
    s->sub_crc_def = calloc(s->nf + 1, 1);
    if (!s->sub_size || !s->sub_crc || !s->sub_crc_def) return 0;
    for (uint32_t i = 0; i < s->nf; i++) {
        folder_t *f = &s->f[i];
        uint64_t sz = f->unpack[f->ncoders - 1];
        for (int c = 0; c < f->ncoders; c++) {
            int taken = 0;
            for (int b = 0; b < f->nbind; b++)
                if (f->bind_out[b] == (uint32_t)c) taken = 1;
            if (!taken) sz = f->unpack[c];
        }
        s->sub_size[i] = sz;
        s->sub_crc[i] = f->crc;
        s->sub_crc_def[i] = (uint8_t)f->crc_def;
    }
    return 1;
}

/* ---------------------------------------------------------------- unpacking a folder */

typedef struct {
    bs_t b, *src;
    aes_t aes;
    uint8_t iv[16], *buf;
    size_t pos, have;
} aes_bs_t;

static long aes_read(bs_t *b, uint8_t *out, size_t n)
{
    aes_bs_t *s = (aes_bs_t *)b;
    if (s->pos == s->have) {
        long r = bs_read_full(s->src, s->buf, 64 * 1024);
        if (r < 0) return bs_pass(b, s->src);
        if (r == 0) return 0;
        if (r % 16) return bs_fail(b, BS_BAD, "the encrypted data is cut short");
        aes_cbc_decrypt(&s->aes, s->iv, s->buf, s->buf, (size_t)r);
        s->pos = 0;
        s->have = (size_t)r;
    }
    size_t k = s->have - s->pos < n ? s->have - s->pos : n;
    memcpy(out, s->buf + s->pos, k);
    s->pos += k;
    return (long)k;
}

static void aes_close(bs_t *b)
{
    aes_bs_t *s = (aes_bs_t *)b;
    bs_close(s->src);
    memset(s->buf, 0, 64 * 1024);
    free(s->buf);
    memset(s, 0, sizeof(*s));
    free(s);
}

/* The password as UTF-16LE */
static size_t utf16le(const char *pw, uint8_t *out, size_t max)
{
    size_t o = 0;
    const uint8_t *p = (const uint8_t *)pw;
    while (*p && o + 4 <= max) {
        uint32_t c = *p++;
        int more = 0;
        if (c >= 0xF0) { c &= 7; more = 3; }
        else if (c >= 0xE0) { c &= 15; more = 2; }
        else if (c >= 0xC0) { c &= 31; more = 1; }
        while (more-- > 0 && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 63);
        if (c >= 0x10000) {
            c -= 0x10000;
            uint32_t hi = 0xD800 + (c >> 10), lo = 0xDC00 + (c & 0x3FF);
            out[o++] = (uint8_t)hi; out[o++] = (uint8_t)(hi >> 8);
            out[o++] = (uint8_t)lo; out[o++] = (uint8_t)(lo >> 8);
        } else {
            out[o++] = (uint8_t)c;
            out[o++] = (uint8_t)(c >> 8);
        }
    }
    return o;
}

static bs_t *aes_open7(sz_t *z, bs_t *src, const coder_t *c)
{
    uint8_t salt[16] = { 0 }, iv[16] = { 0 };
    int cycles = 0, slen = 0, ivlen = 0;
    if (c->plen >= 1) {
        cycles = c->props[0] & 0x3F;
        if (c->props[0] & 0xC0) {
            if (c->plen < 2) return NULL;
            slen = ((c->props[0] >> 7) & 1) + (c->props[1] >> 4);
            ivlen = ((c->props[0] >> 6) & 1) + (c->props[1] & 15);
            if ((size_t)(2 + slen + ivlen) > c->plen || slen > 16 || ivlen > 16) return NULL;
            memcpy(salt, c->props + 2, (size_t)slen);
            memcpy(iv, c->props + 2 + slen, (size_t)ivlen);
        }
    }
    if (!(z->has_key && z->key_slen == slen && z->key_cycles == cycles && !memcmp(z->key_salt, salt, 16))) {
        uint8_t pw[1024];
        size_t pl = utf16le(z->a.password, pw, sizeof(pw));
        if (cycles == 0x3F) {
            memset(z->key, 0, 32);
            memcpy(z->key, salt, (size_t)slen);
            memcpy(z->key + slen, pw, pl < (size_t)(32 - slen) ? pl : (size_t)(32 - slen));
        } else {
            sha256_t h;
            sha256_init(&h);
            uint64_t rounds = (uint64_t)1 << cycles;
            for (uint64_t i = 0; i < rounds; i++) {
                uint8_t ctr[8];
                for (int k = 0; k < 8; k++) ctr[k] = (uint8_t)(i >> (8 * k));
                sha256_update(&h, salt, (size_t)slen);
                sha256_update(&h, pw, pl);
                sha256_update(&h, ctr, 8);
            }
            sha256_final(&h, z->key);
        }
        memset(pw, 0, sizeof(pw));
        memcpy(z->key_salt, salt, 16);
        z->key_slen = slen;
        z->key_cycles = cycles;
        z->has_key = 1;
    }
    aes_bs_t *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->buf = malloc(64 * 1024);
    if (!s->buf) {
        free(s);
        return NULL;
    }
    aes_init_dec(&s->aes, z->key, 256);
    memcpy(s->iv, iv, 16);
    s->src = src;
    s->b.read = aes_read;
    s->b.close = aes_close;
    return &s->b;
}

static const char *method_name(uint64_t id)
{
    switch (id) {
    case 0x030401: return "PPMd";
    case 0x040202: return "BZip2";
    case 0x04F71101: return "Zstandard";
    case 0x0A: return "ARM64 (7z)";
    default: return NULL;
    }
}

/* ---- BCJ2: four streams in (the main one, the calls, the jumps and the range coder's) ---- */

typedef struct {
    bs_t *s;
    uint8_t *buf;
    size_t pos, have;
    int eof;
} rb_t;

static int rb_byte(rb_t *r, bs_t *owner)
{
    if (r->pos == r->have) {
        if (r->eof) return -1;
        long n = r->s->read(r->s, r->buf, 32 * 1024);
        if (n < 0) {
            bs_pass(owner, r->s);
            return -2;
        }
        if (n == 0) {
            r->eof = 1;
            return -1;
        }
        r->pos = 0;
        r->have = (size_t)n;
    }
    return r->buf[r->pos++];
}

typedef struct {
    bs_t b;
    rb_t in[4];
    uint32_t range, code, total;
    uint16_t prob[258];
    uint8_t prev, pend[4];
    int pend_i, pend_n, started;
} bcj2_t;

static long bcj2_read(bs_t *b, uint8_t *out, size_t n)
{
    bcj2_t *s = (bcj2_t *)b;
    size_t o = 0;
    if (!s->started) {
        s->started = 1;
        for (int i = 0; i < 5; i++) {
            int c = rb_byte(&s->in[3], b);
            if (c == -2) return -1;
            if (c < 0) return bs_fail(b, BS_BAD, "the BCJ2 data is cut short");
            s->code = s->code << 8 | (uint32_t)c;
        }
        s->range = 0xFFFFFFFFu;
        for (int i = 0; i < 258; i++) s->prob[i] = 1024;
    }
    while (o < n) {
        if (s->pend_i < s->pend_n) {
            out[o++] = s->pend[s->pend_i++];
            continue;
        }
        int c = rb_byte(&s->in[0], b);
        if (c == -2) return -1;
        if (c < 0) break;
        uint8_t byte = (uint8_t)c;
        out[o++] = byte;
        s->total++;
        int isj = (byte & 0xFE) == 0xE8 || (s->prev == 0x0F && (byte & 0xF0) == 0x80);
        if (!isj) {
            s->prev = byte;
            continue;
        }
        uint16_t *p = byte == 0xE8 ? &s->prob[s->prev] : byte == 0xE9 ? &s->prob[256] : &s->prob[257];
        uint32_t bound = (s->range >> 11) * *p;
        int bit;
        if (s->code < bound) {
            s->range = bound;
            *p = (uint16_t)(*p + ((2048 - *p) >> 5));
            bit = 0;
        } else {
            s->range -= bound;
            s->code -= bound;
            *p = (uint16_t)(*p - (*p >> 5));
            bit = 1;
        }
        if (s->range < (1u << 24)) {
            int rc = rb_byte(&s->in[3], b);
            if (rc == -2) return -1;
            if (rc < 0) return bs_fail(b, BS_BAD, "the BCJ2 data is cut short");
            s->range <<= 8;
            s->code = s->code << 8 | (uint32_t)rc;
        }
        if (!bit) {
            s->prev = byte;
            continue;
        }
        uint32_t src = 0;
        rb_t *r = &s->in[byte == 0xE8 ? 1 : 2];
        for (int i = 0; i < 4; i++) {
            int v = rb_byte(r, b);
            if (v == -2) return -1;
            if (v < 0) return bs_fail(b, BS_BAD, "the BCJ2 data is cut short");
            src = src << 8 | (uint32_t)v;
        }
        uint32_t dest = src - (s->total + 4);
        for (int i = 0; i < 4; i++) s->pend[i] = (uint8_t)(dest >> (8 * i));
        s->pend_i = 0;
        s->pend_n = 4;
        s->total += 4;
        s->prev = (uint8_t)(dest >> 24);
    }
    return (long)o;
}

static void bcj2_close(bs_t *b)
{
    bcj2_t *s = (bcj2_t *)b;
    for (int i = 0; i < 4; i++) {
        bs_close(s->in[i].s);
        free(s->in[i].buf);
    }
    free(s);
}

/* Takes the four streams */
static bs_t *bcj2_open(bs_t *in[4])
{
    bcj2_t *s = calloc(1, sizeof(*s));
    int ok = s != NULL;
    for (int i = 0; ok && i < 4; i++) {
        s->in[i].buf = malloc(32 * 1024);
        s->in[i].s = in[i];
        if (!s->in[i].buf) ok = 0;
    }
    if (!ok) {
        if (s) {
            for (int i = 0; i < 4; i++) {
                free(s->in[i].buf);
                s->in[i].s = NULL;
            }
            free(s);
        }
        return NULL;
    }
    s->b.read = bcj2_read;
    s->b.close = bcj2_close;
    return &s->b;
}

/* ---- a folder as a graph of coders ---- */

/* One coder over one stream (takes s; on failure closes it and returns NULL) */
static bs_t *wrap_one(sz_t *z, const coder_t *c, bs_t *s, uint64_t usz, int *code, char *why, size_t whyn)
{
    bs_t *n = NULL;
    *code = ZIPX_MEM;
    switch (c->id) {
    case 0x00: return s;
    case 0x21:
        if (c->plen < 1) goto bad;
        n = lzma2_open(s, c->props[0], DICT_MAX);
        if (!n) {
            bs_close(s);
            snprintf(why, whyn, "out of memory (the dictionary of this archive is too large)");
            return NULL;
        }
        s = n;
        n = limit_open(s, usz);
        break;
    case 0x030101:
        if (c->plen < 5) goto bad;
        n = lzma_open(s, c->props, usz, DICT_MAX);
        break;
    case 0x040108: /* deflate */
        n = inflate_open(s);
        if (n) {
            s = n;
            n = limit_open(s, usz);
        }
        break;
    case 0x03:
        if (c->plen < 1) goto bad;
        n = delta_open(s, c->props[0] + 1);
        break;
    case 0x04: case 0x03030103: n = bcj_open(s, BCJ_X86); break;
    case 0x05: case 0x03030205: n = bcj_open(s, BCJ_PPC); break;
    case 0x06: case 0x03030401: n = bcj_open(s, BCJ_IA64); break;
    case 0x07: case 0x03030501: n = bcj_open(s, BCJ_ARM); break;
    case 0x08: case 0x03030701: n = bcj_open(s, BCJ_ARMT); break;
    case 0x09: case 0x03030805: n = bcj_open(s, BCJ_SPARC); break;
    case 0x06F10701:
        if (!z->a.password[0]) {
            bs_close(s);
            *code = ZIPX_NEED_PASSWORD;
            return NULL;
        }
        n = aes_open7(z, s, c);
        if (!n) goto bad;
        s = n;
        n = limit_open(s, usz);
        break;
    default: {
        const char *m = method_name(c->id);
        bs_close(s);
        *code = ZIPX_UNSUPPORTED;
        if (m) snprintf(why, whyn, "this 7z uses the %s method, which is not supported", m);
        else snprintf(why, whyn, "this 7z uses a compression method that is not supported");
        return NULL;
    }
    }
    if (!n) {
        bs_close(s);
        return NULL;
    }
    return n;
bad:
    bs_close(s);
    *code = ZIPX_BAD;
    snprintf(why, whyn, "the 7z archive is damaged");
    return NULL;
}

/* The stream that coder ci of folder f outputs */
static bs_t *coder_out(sz_t *z, folder_t *f, int ci, int depth, int *code, char *why, size_t whyn)
{
    coder_t *c = &f->c[ci];
    bs_t *in[4] = { NULL, NULL, NULL, NULL };
    *code = ZIPX_BAD;
    if (depth > MAX_CODERS) {
        snprintf(why, whyn, "the 7z archive is damaged");
        return NULL;
    }
    for (int j = 0; j < c->nin; j++) {
        uint32_t gi = (uint32_t)(c->inbase + j);
        int from = -1, pk = -1;
        for (int b = 0; b < f->nbind; b++)
            if (f->bind_in[b] == gi) from = (int)f->bind_out[b];
        for (int k = 0; k < f->npacked; k++)
            if (f->packed_in[k] == gi) pk = k;
        if (from >= 0 && from < f->ncoders) {
            in[j] = coder_out(z, f, from, depth + 1, code, why, whyn);
        } else if (pk >= 0) {
            uint64_t idx = f->first_pack + (uint64_t)pk;
            if (z->st.pack_size[idx] > (uint64_t)vf_size(z->a.vf)) {
                snprintf(why, whyn, "the 7z archive is damaged");
                in[j] = NULL;
            } else {
                in[j] = vf_range(z->a.vf, 32 + (long long)z->pack_off[idx], (long long)z->st.pack_size[idx]);
                if (in[j]) in[j] = readahead_open(in[j], 256 * 1024); /* reads ahead while AES/LZMA of this piece run */
                else *code = ZIPX_MEM;
            }
        }
        if (!in[j]) {
            for (int i = 0; i < j; i++) bs_close(in[i]);
            if (why[0] == 0 && *code == ZIPX_BAD) snprintf(why, whyn, "the 7z archive is damaged");
            return NULL;
        }
    }
    if (c->id == 0x0303011B) {
        if (c->nin != 4) {
            for (int i = 0; i < c->nin; i++) bs_close(in[i]);
            snprintf(why, whyn, "the 7z archive is damaged");
            return NULL;
        }
        bs_t *n = bcj2_open(in);
        if (!n) {
            for (int i = 0; i < 4; i++) bs_close(in[i]);
            *code = ZIPX_MEM;
            return NULL;
        }
        bs_t *l = limit_open(n, f->unpack[ci]);
        if (!l) {
            bs_close(n);
            *code = ZIPX_MEM;
        }
        return l;
    }
    if (c->nin != 1) {
        for (int i = 0; i < c->nin; i++) bs_close(in[i]);
        *code = ZIPX_UNSUPPORTED;
        snprintf(why, whyn, "this 7z uses a compression method that is not supported");
        return NULL;
    }
    return wrap_one(z, c, in[0], f->unpack[ci], code, why, whyn);
}

/* The stream of what a folder unpacks to. NULL with *code and why on failure. */
static bs_t *folder_stream(sz_t *z, uint32_t fi, int *code, char *why, size_t whyn)
{
    folder_t *f = &z->st.f[fi];
    int final = 0;
    for (int c = 0; c < f->ncoders; c++) {
        int taken = 0;
        for (int b = 0; b < f->nbind; b++)
            if (f->bind_out[b] == (uint32_t)c) taken = 1;
        if (!taken) final = c;
    }
    why[0] = 0;
    return coder_out(z, f, final, 0, code, why, whyn);
}

/* ---------------------------------------------------------------- the headers */

static size_t utf8_from_16(const uint8_t *p, size_t units, char *out)
{
    size_t o = 0;
    for (size_t i = 0; i < units; i++) {
        uint32_t c = (uint32_t)(p[2 * i] | p[2 * i + 1] << 8);
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < units) {
            uint32_t d = (uint32_t)(p[2 * i + 2] | p[2 * i + 3] << 8);
            if (d >= 0xDC00 && d < 0xE000) {
                c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
                i++;
            }
        }
        if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;
        if (c < 0x80) out[o++] = (char)c;
        else if (c < 0x800) { out[o++] = (char)(0xC0 | c >> 6); out[o++] = (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { out[o++] = (char)(0xE0 | c >> 12); out[o++] = (char)(0x80 | ((c >> 6) & 63)); out[o++] = (char)(0x80 | (c & 63)); }
        else { out[o++] = (char)(0xF0 | c >> 18); out[o++] = (char)(0x80 | ((c >> 12) & 63)); out[o++] = (char)(0x80 | ((c >> 6) & 63)); out[o++] = (char)(0x80 | (c & 63)); }
    }
    out[o] = 0;
    return o;
}

static int parse_files(sz_t *z, rd_t *r)
{
    uint64_t n = rnum(r);
    if (r->err || n > MAX_COUNT || n > r->n * 8 + 8) return 0;
    z->nfiles = (uint32_t)n;
    z->files = calloc(n + 1, sizeof(file7_t));
    if (!z->files) return 0;
    uint8_t *empty = NULL, *emptyfile = NULL, *attr_def = NULL;
    uint32_t *attrs = NULL;
    uint64_t nempty = 0;
    int ok = 1;
    for (;;) {
        uint64_t t = rnum(r);
        if (r->err) { ok = 0; break; }
        if (t == 0) break;
        uint64_t sz = rnum(r);
        if (r->err || sz > r->n - r->pos) { ok = 0; break; }
        rd_t sub = { r->p + r->pos, (size_t)sz, 0, 0 };
        r->pos += (size_t)sz;
        if (t == 0xE) {
            free(empty);
            empty = rbits(&sub, n);
            nempty = 0;
            for (uint64_t i = 0; empty && i < n; i++) nempty += empty[i];
        } else if (t == 0xF) {
            free(emptyfile);
            emptyfile = rbits(&sub, nempty);
        } else if (t == 0x11) {
            if (r8(&sub) != 0) { ok = 0; break; }
            for (uint64_t i = 0; i < n; i++) {
                size_t units = 0;
                while (sub.pos + 2 * units + 1 < sub.n && (sub.p[sub.pos + 2 * units] | sub.p[sub.pos + 2 * units + 1])) units++;
                if (sub.pos + 2 * units + 1 >= sub.n) { ok = 0; break; }
                z->files[i].name = malloc(units * 4 + 1);
                if (!z->files[i].name) { ok = 0; break; }
                utf8_from_16(sub.p + sub.pos, units, z->files[i].name);
                sub.pos += 2 * units + 2;
            }
            if (!ok) break;
        } else if (t == 0x15) {
            free(attr_def);
            free(attrs);
            attr_def = rdefined(&sub, n);
            if (r8(&sub) != 0) { ok = 0; break; }
            attrs = calloc(n + 1, sizeof(uint32_t));
            for (uint64_t i = 0; attr_def && attrs && i < n; i++)
                if (attr_def[i]) attrs[i] = r32(&sub);
            if (!attrs || sub.err) { ok = 0; break; }
        }
        if (sub.err == 2) { ok = 0; break; }
    }
    if (ok) {
        uint64_t si = 0, ei = 0;
        uint32_t fold = 0;
        uint64_t in_fold = 0;
        for (uint64_t i = 0; i < n; i++) {
            file7_t *f = &z->files[i];
            if (!f->name) {
                f->name = strdup("");
                if (!f->name) { ok = 0; break; }
            }
            int is_empty = empty && empty[i];
            f->has_stream = !is_empty;
            f->folder = -1;
            if (is_empty) {
                int efile = emptyfile && ei < nempty && emptyfile[ei];
                ei++;
                f->dir = !efile;
            }
            if (attrs && attr_def && attr_def[i]) {
                if (attrs[i] & 0x10) f->dir = 1;
                if ((attrs[i] & 0x8000) && ((attrs[i] >> 16) & 0xF000) == 0xA000) f->link = 1;
            }
            if (f->has_stream) {
                while (fold < z->st.nf && z->st.f[fold].nsub == 0) fold++;
                if (fold >= z->st.nf || si >= z->st.nsub) { ok = 0; break; }
                f->folder = (int)fold;
                f->size = z->st.sub_size[si];
                f->crc = z->st.sub_crc[si];
                f->crc_def = z->st.sub_crc_def[si];
                si++;
                if (++in_fold == z->st.f[fold].nsub) {
                    fold++;
                    in_fold = 0;
                }
            }
        }
    }
    free(empty);
    free(emptyfile);
    free(attr_def);
    free(attrs);
    return ok;
}

static void sz_free(sz_t *z)
{
    for (uint32_t i = 0; z->files && i < z->nfiles; i++) free(z->files[i].name);
    free(z->files);
    free(z->pack_off);
    streams_free(&z->st);
}

static int compute_pack_offsets(sz_t *z)
{
    z->pack_off = calloc((size_t)z->st.np + 1, sizeof(uint64_t));
    if (!z->pack_off) return 0;
    uint64_t off = z->st.pack_pos;
    for (uint32_t i = 0; i < z->st.np; i++) {
        z->pack_off[i] = off;
        if (z->st.pack_size[i] > (uint64_t)1 << 62) return 0;
        off += z->st.pack_size[i];
    }
    return 1;
}

static int fail(int *code, char *err, size_t errn, int c, const char *why)
{
    *code = c;
    arcx_say(err, errn, why);
    return 0;
}

static int sz_next(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn);
static int sz_extract(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn);

static void sz_close(arcx_t *a)
{
    sz_t *z = (sz_t *)a;
    bs_close(z->fs);
    memset(z->key, 0, sizeof(z->key));
    memset(a->password, 0, sizeof(a->password));
    sz_free(z);
    vf_close(a->vf);
    free(z);
}

static const struct arcx_ops sz_ops = { sz_next, sz_extract, sz_close };

arcx_t *sevenz_open(vfile_t *vf, const char *password, int *code, char *err, size_t errn)
{
    uint8_t sh[32];
    sz_t *z = calloc(1, sizeof(*z));
    uint8_t *hdr = NULL;
    *code = ZIPX_MEM;
    if (!z) {
        vf_close(vf);
        return NULL;
    }
    z->a.ops = &sz_ops;
    z->a.vf = vf;
    z->idx = -1;
    z->fs_folder = -1;
    snprintf(z->a.password, sizeof(z->a.password), "%s", password ? password : "");
    if (!vf_read_at(vf, sh, 32, 0) || memcmp(sh, "7z\xBC\xAF\x27\x1C", 6)) {
        fail(code, err, errn, ZIPX_BAD, "this is not a 7z archive");
        goto bad;
    }
    if (sh[6] != 0) {
        fail(code, err, errn, ZIPX_UNSUPPORTED, "this version of the 7z format is not supported");
        goto bad;
    }
    if (crc32_update(0, sh + 12, 20) != (uint32_t)(sh[8] | sh[9] << 8 | sh[10] << 16 | (uint32_t)sh[11] << 24)) {
        fail(code, err, errn, ZIPX_BAD, "the 7z header is damaged");
        goto bad;
    }
    uint64_t noff = 0, nsize = 0;
    for (int i = 7; i >= 0; i--) {
        noff = noff << 8 | sh[12 + i];
        nsize = nsize << 8 | sh[20 + i];
    }
    uint32_t ncrc = (uint32_t)(sh[28] | sh[29] << 8 | sh[30] << 16 | (uint32_t)sh[31] << 24);
    if (nsize == 0) return &z->a; /* an empty archive */
    if (nsize > HEADER_MAX || noff > (uint64_t)vf_size(vf) || noff + 32 + nsize > (uint64_t)vf_size(vf)) {
        fail(code, err, errn, ZIPX_BAD, "the 7z archive is cut short (is a part missing?)");
        goto bad;
    }
    hdr = malloc((size_t)nsize);
    size_t hlen = (size_t)nsize;
    if (!hdr || !vf_read_at(vf, hdr, hlen, 32 + (long long)noff)) {
        fail(code, err, errn, hdr ? ZIPX_IO : ZIPX_MEM, "the 7z header could not be read");
        goto bad;
    }
    if (crc32_update(0, hdr, hlen) != ncrc) {
        fail(code, err, errn, ZIPX_BAD, "the 7z header is damaged");
        goto bad;
    }
    for (int depth = 0; depth < 4; depth++) {
        rd_t r = { hdr, hlen, 0, 0 };
        uint8_t kind = r8(&r);
        if (kind == 0x17) { /* the header is itself packed (and maybe encrypted) */
            int unsup = 0;
            streams_t st;
            if (!parse_streams(&r, &st, &unsup) || st.nf < 1) {
                streams_free(&st);
                fail(code, err, errn, unsup ? ZIPX_UNSUPPORTED : ZIPX_BAD, unsup ? "this 7z uses a feature that is not supported" : "the 7z header is damaged");
                goto bad;
            }
            sz_t tmp = *z;
            tmp.st = st;
            if (!compute_pack_offsets(&tmp)) {
                streams_free(&st);
                fail(code, err, errn, ZIPX_BAD, "the 7z header is damaged");
                goto bad;
            }
            folder_t *f = &st.f[0];
            uint64_t usz = f->unpack[f->ncoders - 1];
            for (int c = 0; c < f->ncoders; c++) {
                int taken = 0;
                for (int b = 0; b < f->nbind; b++)
                    if (f->bind_out[b] == (uint32_t)c) taken = 1;
                if (!taken) usz = f->unpack[c];
            }
            char why[100] = "";
            int c2 = 0;
            bs_t *s = usz <= HEADER_MAX ? folder_stream(&tmp, 0, &c2, why, sizeof(why)) : NULL;
            if (!s) {
                if (usz > HEADER_MAX) { c2 = ZIPX_BAD; snprintf(why, sizeof(why), "the 7z header is too large"); }
                memcpy(z->key, tmp.key, 32);
                z->has_key = tmp.has_key;
                free(tmp.pack_off);
                streams_free(&st);
                fail(code, err, errn, c2, why);
                goto bad;
            }
            uint8_t *nh = malloc((size_t)usz + 1);
            long got = nh ? bs_read_full(s, nh, (size_t)usz) : -1;
            int enc = f->aes;
            bs_t *sc = s;
            int sc_code = s->code;
            char sc_err[96];
            memcpy(sc_err, s->err, sizeof(sc_err));
            bs_close(sc);
            memcpy(z->key, tmp.key, 32);
            memcpy(z->key_salt, tmp.key_salt, 16);
            z->key_slen = tmp.key_slen;
            z->key_cycles = tmp.key_cycles;
            z->has_key = tmp.has_key;
            int crc_ok = !f->crc_def || (got == (long)usz && crc32_update(0, nh, (size_t)usz) == f->crc);
            free(tmp.pack_off);
            streams_free(&st);
            if (!nh || got != (long)usz || !crc_ok) {
                free(nh);
                if (enc) fail(code, err, errn, ZIPX_WRONG_PASSWORD, "wrong password");
                else fail(code, err, errn, got < 0 && sc_code ? sc_code : ZIPX_BAD, got < 0 && sc_err[0] ? sc_err : "the 7z header is damaged");
                goto bad;
            }
            z->a.encrypted = 0;
            free(hdr);
            hdr = nh;
            hlen = (size_t)usz;
            continue;
        }
        if (kind != 1) {
            fail(code, err, errn, ZIPX_BAD, "the 7z header is damaged");
            goto bad;
        }
        int unsup = 0;
        uint64_t t = rnum(&r);
        if (t == 2) { /* archive properties: skipped */
            for (;;) {
                uint64_t pt = rnum(&r);
                if (pt == 0 || r.err) break;
                rskip(&r, rnum(&r));
            }
            t = rnum(&r);
        }
        if (t == 3) { /* additional streams: not used by anything we read */
            streams_t extra;
            if (!parse_streams(&r, &extra, &unsup)) {
                streams_free(&extra);
                fail(code, err, errn, ZIPX_BAD, "the 7z header is damaged");
                goto bad;
            }
            streams_free(&extra);
            t = rnum(&r);
        }
        if (t == 4) {
            if (!parse_streams(&r, &z->st, &unsup)) {
                fail(code, err, errn, unsup ? ZIPX_UNSUPPORTED : ZIPX_BAD, unsup ? "this 7z uses a feature that is not supported (BCJ2 or similar)" : "the 7z header is damaged");
                goto bad;
            }
            if (!streams_finish(&z->st) || !compute_pack_offsets(z)) {
                fail(code, err, errn, ZIPX_MEM, "out of memory");
                goto bad;
            }
            t = rnum(&r);
        }
        if (t == 5) {
            if (!parse_files(z, &r)) {
                fail(code, err, errn, ZIPX_BAD, "the 7z header is damaged");
                goto bad;
            }
            t = rnum(&r);
        }
        if (t != 0 || r.err) {
            fail(code, err, errn, ZIPX_BAD, "the 7z header is damaged");
            goto bad;
        }
        free(hdr);
        hdr = NULL;
        /* totals */
        for (uint32_t i = 0; i < z->nfiles; i++) {
            file7_t *f = &z->files[i];
            if (f->dir || f->link) continue;
            z->a.unpacked += (long long)f->size;
            if ((long long)f->size > z->a.largest) z->a.largest = (long long)f->size;
            if (f->folder >= 0 && z->st.f[f->folder].aes) z->a.encrypted = 1;
        }
        return &z->a;
    }
    fail(code, err, errn, ZIPX_BAD, "the 7z header is damaged");
bad:
    free(hdr);
    sz_close(&z->a);
    return NULL;
}

/* ---------------------------------------------------------------- entries */

static int wrong_pw_or(const sz_t *z, int folder, int code)
{
    if (folder >= 0 && z->st.f[folder].aes && (code == ZIPX_BAD)) return ZIPX_WRONG_PASSWORD;
    return code;
}

/* Makes the stream of the folder entry f is in the one being read */
static int open_folder(sz_t *z, const file7_t *f, int *code, char *err, size_t errn)
{
    char why[100] = "";
    if (z->fs_folder == f->folder) return 1;
    bs_close(z->fs);
    z->fs = NULL;
    z->fs_folder = -1;
    z->fs = folder_stream(z, (uint32_t)f->folder, code, why, sizeof(why));
    if (!z->fs) {
        arcx_say(err, errn, why);
        return 0;
    }
    z->fs_folder = f->folder;
    return 1;
}

/* Reads and throws away what is left of the entry (for the ones not unpacked) */
static int sz_skip_rest(sz_t *z, int *code, char *err, size_t errn)
{
    static uint8_t buf[64 * 1024];
    if (z->fs_folder == -2) return 0;
    if (!open_folder(z, &z->files[z->idx], code, err, errn)) return 0;
    while (z->left) {
        long r = z->fs->read(z->fs, buf, z->left < sizeof(buf) ? (size_t)z->left : sizeof(buf));
        if (r <= 0) {
            *code = wrong_pw_or(z, z->fs_folder, r < 0 ? z->fs->code : ZIPX_BAD);
            arcx_say(err, errn, r < 0 && *code != ZIPX_WRONG_PASSWORD ? z->fs->err : "the 7z data is cut short");
            z->fs_folder = -2; /* unusable now */
            return 0;
        }
        z->left -= (uint64_t)r;
    }
    return 1;
}

static int sz_next(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn)
{
    sz_t *z = (sz_t *)a;
    *code = ZIPX_BAD;
    if (z->cur_open && z->left && !sz_skip_rest(z, code, err, errn)) return -1;
    z->cur_open = 0;
    if (z->idx + 1 >= (int64_t)z->nfiles) return 0;
    z->idx++;
    file7_t *f = &z->files[z->idx];
    memset(e, 0, sizeof(*e));
    snprintf(e->name, sizeof(e->name), "%s", f->name);
    e->dir = f->dir;
    e->link = f->link;
    e->usize = f->dir || f->link ? 0 : f->size;
    e->encrypted = f->folder >= 0 && z->st.f[f->folder].aes;
    z->cur_open = f->has_stream;
    z->left = f->has_stream ? f->size : 0;
    z->crc_run = 0;
    return 1;
}

static int sz_extract(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn)
{
    sz_t *z = (sz_t *)a;
    static uint8_t buf[256 * 1024];
    file7_t *f = &z->files[z->idx];
    if (!f->has_stream) return ZIPX_OK;
    if (z->fs_folder == -2) return ZIPX_BAD;
    if (z->fs_folder != f->folder) {
        int code = ZIPX_BAD;
        if (!open_folder(z, f, &code, err, errn)) return code;
    }
    while (z->left) {
        long r = z->fs->read(z->fs, buf, z->left < sizeof(buf) ? (size_t)z->left : sizeof(buf));
        if (r <= 0) {
            int code = wrong_pw_or(z, f->folder, r < 0 ? z->fs->code : ZIPX_BAD);
            arcx_say(err, errn, code == ZIPX_WRONG_PASSWORD ? "wrong password" : r < 0 ? z->fs->err : "the 7z data is cut short");
            z->fs_folder = -2;
            return code;
        }
        z->left -= (uint64_t)r;
        z->crc_run = crc32_update(z->crc_run, buf, (size_t)r);
        if (!sink(ctx, buf, (size_t)r)) return ZIPX_SINK;
    }
    z->cur_open = 0;
    if (f->crc_def && z->crc_run != f->crc) {
        if (z->st.f[f->folder].aes) {
            arcx_say(err, errn, "wrong password");
            return ZIPX_WRONG_PASSWORD;
        }
        arcx_say(err, errn, "damaged (checksum does not match)");
        return ZIPX_BAD;
    }
    return ZIPX_OK;
}
