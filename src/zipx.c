#include "zipx.h"
#include "util.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define IN_SIZE   (256 * 1024)
#define OUT_SIZE  (1024 * 1024)
#define OUT_SLACK 512
#define WINDOW    32768
#define CD_MAX    (512LL * 1024 * 1024)
#define TAIL_MAX  (66 * 1024)

struct zipx {
    char **ppath;               /* the parts, in order; one part for an ordinary zip */
    long long *psize, *pstart;  /* size of each, and where it starts in the joined file */
    int np, cur, cfd;           /* how many; the one open now */
    long long size;             /* of all of them joined */
    zipx_entry_t *e;
    int n;
    uint8_t *in, *out;
};

/* ---------------------------------------------------------------- CRC-32 */

static uint32_t g_crc_table[256];
static int g_crc_ready;

static void crc_init(void)
{
    if (g_crc_ready) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        g_crc_table[i] = c;
    }
    g_crc_ready = 1;
}

static uint32_t crc_update(uint32_t crc, const uint8_t *p, size_t n)
{
    crc = ~crc;
    while (n--) crc = g_crc_table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

/* ---------------------------------------------------------------- the directory */

static uint64_t le(const uint8_t *p, int n)
{
    uint64_t v = 0;
    for (int i = 0; i < n; i++) v |= (uint64_t)p[i] << (8 * i);
    return v;
}

static int pread_all(int fd, void *buf, size_t n, long long off)
{
    uint8_t *p = buf;
    while (n) {
        ssize_t r = pread(fd, p, n, (off_t)off);
        if (r <= 0) return 0;
        p += r;
        n -= (size_t)r;
        off += r;
    }
    return 1;
}

/* Reads from the parts as if they were one file */
static int read_at(zipx_t *z, void *buf, size_t n, long long off)
{
    uint8_t *p = buf;
    while (n) {
        int i = z->cur >= 0 && off >= z->pstart[z->cur] && off < z->pstart[z->cur] + z->psize[z->cur] ? z->cur : -1;
        for (int k = 0; i < 0 && k < z->np; k++)
            if (off >= z->pstart[k] && off < z->pstart[k] + z->psize[k]) i = k;
        if (i < 0) return 0;
        if (i != z->cur) {
            if (z->cfd >= 0) close(z->cfd);
            z->cfd = open(z->ppath[i], O_RDONLY);
            z->cur = i;
            if (z->cfd < 0) return 0;
        }
        long long in_part = off - z->pstart[i];
        size_t can = (size_t)(z->psize[i] - in_part);
        if (can > n) can = n;
        if (!pread_all(z->cfd, p, can, in_part)) return 0;
        p += can;
        n -= can;
        off += (long long)can;
    }
    return 1;
}

static void say(char *err, size_t n, const char *text)
{
    if (err && n) snprintf(err, n, "%s", text);
}

/* ---------------------------------------------------------------- the parts of a split zip */

#define PARTS_MAX 1000

/* The file in dir whose name is want, whatever its case, as a path. NULL if there is none. */
static char *find_ci(const char *dir, const char *want)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char *found = NULL;
    while (d && !found && (e = readdir(d)) != NULL) {
        if (strcasecmp(e->d_name, want)) continue;
        size_t n = strlen(dir) + strlen(e->d_name) + 2;
        found = malloc(n);
        if (found) snprintf(found, n, "%s/%s", dir, e->d_name);
    }
    if (d) closedir(d);
    return found;
}

static int all_digits(const char *s, size_t n)
{
    if (!n) return 0;
    for (size_t i = 0; i < n; i++)
        if (s[i] < '0' || s[i] > '9') return 0;
    return 1;
}

/* Finds the parts that go with path, which may be any of them: name.zip.001 .002 ... (cut in pieces),
 * or name.z01 .z02 ... name.zip (a zip split over disks). Returns the list, or NULL with *why set. */
static char **find_parts(const char *path, int *count, char *why, size_t whyn)
{
    char dir[1100], name[300], base[300], want[320];
    const char *slash = strrchr(path, '/');
    char **list = calloc(PARTS_MAX + 2, sizeof(*list));
    int n = 0;
    snprintf(dir, sizeof(dir), "%.*s", slash ? (int)(slash - path) : 1, slash ? path : ".");
    snprintf(name, sizeof(name), "%s", slash ? slash + 1 : path);
    size_t nl = strlen(name);
    enum { SINGLE, CUT, DISKS } mode = SINGLE;
    int width = 3;
    if (!list) return NULL;
    /* name.zip.001 */
    const char *dot = strrchr(name, '.');
    if (dot && all_digits(dot + 1, strlen(dot + 1)) && strlen(dot + 1) >= 3 && nl > 8 &&
        !strncasecmp(dot - 4, ".zip", 4)) {
        mode = CUT;
        width = (int)strlen(dot + 1);
        snprintf(base, sizeof(base), "%.*s", (int)(dot - name), name);  /* name.zip */
    } else if (dot && (dot[1] == 'z' || dot[1] == 'Z') && all_digits(dot + 2, strlen(dot + 2)) && strlen(dot + 2) >= 2) {
        mode = DISKS;
        snprintf(base, sizeof(base), "%.*s", (int)(dot - name), name);
    } else if (dot && !strcasecmp(dot, ".zip")) {
        snprintf(base, sizeof(base), "%.*s", (int)(dot - name), name);
        snprintf(want, sizeof(want), "%s.z01", base);
        char *z1 = find_ci(dir, want);
        if (z1) {
            mode = DISKS;
            free(z1);
        }
    }
    if (mode == SINGLE) {
        list[0] = strdup(path);
        *count = 1;
        return list[0] ? list : NULL;
    }
    for (int i = 1; i < PARTS_MAX; i++) {
        if (mode == CUT) snprintf(want, sizeof(want), "%s.%0*d", base, width, i);
        else snprintf(want, sizeof(want), "%s.z%02d", base, i);
        char *f = find_ci(dir, want);
        if (!f) {
            if (i == 1) {
                snprintf(why, whyn, "the first part, %s, is not in the folder", want);
                goto fail;
            }
            break;
        }
        list[n++] = f;
    }
    if (mode == DISKS) {  /* the last disk is the .zip itself */
        snprintf(want, sizeof(want), "%s.zip", base);
        char *f = find_ci(dir, want);
        if (!f) {
            snprintf(why, whyn, "the last part, %s, is not in the folder", want);
            goto fail;
        }
        list[n++] = f;
    }
    *count = n;
    return list;
fail:
    for (int i = 0; i < n; i++) free(list[i]);
    free(list);
    return NULL;
}

void zipx_close(zipx_t *z)
{
    if (!z) return;
    for (int i = 0; i < z->n; i++) free(z->e[i].name);
    free(z->e);
    free(z->in);
    free(z->out);
    if (z->cfd >= 0) close(z->cfd);
    for (int i = 0; i < z->np; i++) free(z->ppath[i]);
    free(z->ppath);
    free(z->psize);
    free(z->pstart);
    free(z);
}

zipx_t *zipx_open(const char *path, int *code, char *err, size_t errn)
{
    zipx_t *z = calloc(1, sizeof(*z));
    uint8_t *tail = NULL, *cd = NULL;
    int rc = ZIPX_BAD;
    crc_init();
    if (!z) {
        *code = ZIPX_MEM;
        say(err, errn, "out of memory");
        return NULL;
    }
    z->cur = -1;
    z->cfd = -1;
    {
        char why[200] = "";
        int np = 0;
        char **parts = find_parts(path, &np, why, sizeof(why));
        if (!parts) {
            *code = why[0] ? ZIPX_MISSING : ZIPX_MEM;
            say(err, errn, why[0] ? why : "out of memory");
            zipx_close(z);
            return NULL;
        }
        z->ppath = parts;
        z->np = np;
        z->psize = calloc((size_t)np, sizeof(*z->psize));
        z->pstart = calloc((size_t)np, sizeof(*z->pstart));
        if (!z->psize || !z->pstart) {
            *code = ZIPX_MEM;
            say(err, errn, "out of memory");
            zipx_close(z);
            return NULL;
        }
        for (int i = 0; i < np; i++) {
            struct stat ps;
            if (stat(z->ppath[i], &ps) != 0) {
                *code = ZIPX_IO;
                say(err, errn, "a part of the file could not be opened");
                zipx_close(z);
                return NULL;
            }
            z->pstart[i] = z->size;
            long long psz = file_size_of(z->ppath[i]);
            if (psz < 0) psz = ps.st_size;
            z->psize[i] = psz;
            z->size += psz;
        }
    }
    uint8_t magic[8] = { 0 };
    if (read_at(z, magic, 8, 0)) {
        if (!memcmp(magic, "Rar!", 4)) {
            say(err, errn, "this is a RAR archive: only .zip is supported");
            rc = ZIPX_UNSUPPORTED;
            goto fail;
        }
        if (!memcmp(magic, "7z\xBC\xAF\x27\x1C", 6)) {
            say(err, errn, "this is a 7z archive: only .zip is supported");
            rc = ZIPX_UNSUPPORTED;
            goto fail;
        }
    }
    long long tl = z->size < TAIL_MAX ? z->size : TAIL_MAX;
    tail = malloc((size_t)tl + 1);
    if (!tail || tl < 22 || !read_at(z, tail, (size_t)tl, z->size - tl)) goto bad;
    long long ei = -1;
    for (long long i = tl - 22; i >= 0; i--)
        if (!memcmp(tail + i, "PK\5\6", 4)) {
            ei = i;
            break;
        }
    if (ei < 0) {
        say(err, errn, "this is not a zip file, or it is cut short");
        goto fail;
    }
    const uint8_t *e = tail + ei;
    uint64_t disk = le(e + 4, 2), cd_disk = le(e + 6, 2), count = le(e + 10, 2), cdsize = le(e + 12, 4), cdoff = le(e + 16, 4);
    if (ei >= 20 && !memcmp(e - 20, "PK\6\7", 4)) {
        uint8_t r64[56];
        uint64_t zdisk = le(e - 20 + 4, 4), zoff = le(e - 20 + 8, 8);
        long long zbase = disk > 0 && zdisk < (uint64_t)z->np ? z->pstart[zdisk] : 0;
        if (!read_at(z, r64, 56, zbase + (long long)zoff) || memcmp(r64, "PK\6\6", 4)) goto bad;
        disk = le(r64 + 16, 4);
        cd_disk = le(r64 + 20, 4);
        count = le(r64 + 32, 8);
        cdsize = le(r64 + 40, 8);
        cdoff = le(r64 + 48, 8);
    }
    /* A zip over disks (name.z01 ... name.zip) says which disk the end record is on; a zip only cut in
     * pieces (name.zip.001 ...) is one file and says 0 */
    int disks = disk > 0;
    if (disks && (uint64_t)z->np != disk + 1) {
        char m[260], base[260];
        const char *last = z->ppath[z->np - 1], *sl = strrchr(last, '/');
        snprintf(base, sizeof(base), "%s", sl ? sl + 1 : last);
        char *dot = strrchr(base, '.');
        if (dot) *dot = 0;
        snprintf(m, sizeof(m), "this zip is split in %llu parts and %s.z%02d is missing from the folder", (unsigned long long)disk + 1, base, z->np);
        say(err, errn, m);
        rc = ZIPX_MISSING;
        goto fail;
    }
    if (cd_disk >= (uint64_t)z->np) goto bad;
    long long cd_start = (disks ? z->pstart[cd_disk] : 0) + (long long)cdoff;
    if (cdsize > (uint64_t)CD_MAX || cd_start + (long long)cdsize > z->size || count > 4000000) goto bad;
    cd = malloc((size_t)cdsize + 1);
    z->e = calloc((size_t)count + 1, sizeof(*z->e));
    if (!cd || !z->e) {
        rc = ZIPX_MEM;
        say(err, errn, "out of memory");
        goto fail;
    }
    if (!read_at(z, cd, (size_t)cdsize, cd_start)) goto bad;
    size_t p = 0;
    for (uint64_t i = 0; i < count; i++) {
        if (p + 46 > cdsize || memcmp(cd + p, "PK\1\2", 4)) goto bad;
        zipx_entry_t *x = &z->e[z->n];
        uint8_t made_host = cd[p + 5];
        x->flags = (int)le(cd + p + 8, 2);
        x->method = (int)le(cd + p + 10, 2);
        x->dostime = (uint16_t)le(cd + p + 12, 2);
        x->crc = (uint32_t)le(cd + p + 16, 4);
        x->csize = le(cd + p + 20, 4);
        x->usize = le(cd + p + 24, 4);
        size_t nl = (size_t)le(cd + p + 28, 2), xl = (size_t)le(cd + p + 30, 2), cl = (size_t)le(cd + p + 32, 2);
        uint64_t start_disk = le(cd + p + 34, 2), ext = le(cd + p + 38, 4);
        x->off = le(cd + p + 42, 4);
        if (p + 46 + nl + xl + cl > cdsize) goto bad;
        x->name = malloc(nl + 1);
        if (!x->name) {
            rc = ZIPX_MEM;
            say(err, errn, "out of memory");
            goto fail;
        }
        memcpy(x->name, cd + p + 46, nl);
        x->name[nl] = 0;
        z->n++;
        const uint8_t *xf = cd + p + 46 + nl;
        for (size_t o = 0; o + 4 <= xl;) {
            unsigned id = (unsigned)le(xf + o, 2), sz = (unsigned)le(xf + o + 2, 2);
            if (o + 4 + sz > xl) break;
            if (id == 1) {  /* zip64: only the fields that did not fit in 32 bits */
                size_t q = o + 4;
                if (x->usize == 0xFFFFFFFFu && q + 8 <= o + 4 + sz) { x->usize = le(xf + q, 8); q += 8; }
                if (x->csize == 0xFFFFFFFFu && q + 8 <= o + 4 + sz) { x->csize = le(xf + q, 8); q += 8; }
                if (x->off == 0xFFFFFFFFu && q + 8 <= o + 4 + sz) { x->off = le(xf + q, 8); q += 8; }
                if (start_disk == 0xFFFFu && q + 4 <= o + 4 + sz) { start_disk = le(xf + q, 4); q += 4; }
            }
            o += 4 + sz;
        }
        if (start_disk >= (uint64_t)z->np) goto bad;
        if (disks) x->off += (uint64_t)z->pstart[start_disk];
        x->encrypted = x->flags & 1;
        x->aes = x->method == 99;
        x->dir = (nl > 0 && x->name[nl - 1] == '/') || (made_host == 0 && (ext & 0x10));
        x->link = made_host == 3 && ((ext >> 16) & 0xF000) == 0xA000;
        p += 46 + nl + xl + cl;
    }
    free(tail);
    free(cd);
    *code = ZIPX_OK;
    return z;
bad:
    say(err, errn, "the zip file is damaged or incomplete");
fail:
    free(tail);
    free(cd);
    *code = rc;
    zipx_close(z);
    return NULL;
}

int zipx_parts(const zipx_t *z)
{
    return z->np;
}

const char *zipx_part(const zipx_t *z, int i)
{
    return i >= 0 && i < z->np ? z->ppath[i] : "";
}

int zipx_count(const zipx_t *z)
{
    return z->n;
}

const zipx_entry_t *zipx_entry(const zipx_t *z, int i)
{
    return i >= 0 && i < z->n ? &z->e[i] : NULL;
}

long long zipx_unpacked(const zipx_t *z)
{
    long long t = 0;
    for (int i = 0; i < z->n; i++)
        if (!z->e[i].dir && !z->e[i].link) t += (long long)z->e[i].usize;
    return t;
}

/* ---------------------------------------------------------------- inflate */

typedef struct {
    zipx_t *z;
    /* input */
    uint64_t bb;
    int bc, fake;
    size_t ipos, ilen;
    long long ioff, iremain;
    int ioerr;
    /* ZipCrypto */
    int crypt;
    uint32_t k0, k1, k2;
    /* output */
    uint8_t *out;
    size_t wpos, fpos;
    uint64_t produced;
    uint32_t crc;
    zipx_sink_t sink;
    void *ctx;
    int sink_stop;
} inf_t;

static void key_update(inf_t *s, uint8_t c)
{
    s->k0 = g_crc_table[(s->k0 ^ c) & 0xFF] ^ (s->k0 >> 8);
    s->k1 = (s->k1 + (s->k0 & 0xFF)) * 134775813u + 1;
    s->k2 = g_crc_table[(s->k2 ^ (s->k1 >> 24)) & 0xFF] ^ (s->k2 >> 8);
}

static uint8_t decrypt_byte(inf_t *s, uint8_t c)
{
    uint32_t t = (s->k2 | 2) & 0xFFFF;
    c ^= (uint8_t)((t * (t ^ 1)) >> 8);
    key_update(s, c);
    return c;
}

/* The next block of packed bytes, decrypted when needed. 0 at the end of the entry or on a read error. */
static int load(inf_t *s)
{
    if (s->iremain <= 0) return 0;
    size_t n = s->iremain < IN_SIZE ? (size_t)s->iremain : IN_SIZE;
    if (!read_at(s->z, s->z->in, n, s->ioff)) {
        s->ioerr = 1;
        return 0;
    }
    if (s->crypt)
        for (size_t i = 0; i < n; i++) s->z->in[i] = decrypt_byte(s, s->z->in[i]);
    s->ioff += (long long)n;
    s->iremain -= (long long)n;
    s->ipos = 0;
    s->ilen = n;
    return 1;
}

static void refill(inf_t *s)
{
    while (s->bc <= 56) {
        if (s->ipos == s->ilen && !load(s)) {
            s->bc += 8;  /* zeros past the end: the use of them is noticed by bc < fake */
            s->fake += 8;
            continue;
        }
        s->bb |= (uint64_t)s->z->in[s->ipos++] << s->bc;
        s->bc += 8;
    }
}

static int flush_out(inf_t *s)
{
    size_t n = s->wpos - s->fpos;
    if (n) {
        s->crc = crc_update(s->crc, s->out + s->fpos, n);
        s->produced += n;
        if (!s->sink(s->ctx, s->out + s->fpos, n)) {
            s->sink_stop = 1;
            return 0;
        }
    }
    s->fpos = s->wpos;
    return 1;
}

/* Everything is out: keep the last 32 KB as the window of what follows */
static int roll(inf_t *s)
{
    if (!flush_out(s)) return 0;
    size_t keep = s->wpos < WINDOW ? s->wpos : WINDOW;
    memmove(s->out, s->out + s->wpos - keep, keep);
    s->wpos = s->fpos = keep;
    return 1;
}

typedef struct {
    uint16_t t[1 << 15];
    int bits;
} huff_t;

static int build(huff_t *h, const uint8_t *len, int n)
{
    int count[16] = { 0 }, next[16], maxb = 0, left = 1;
    for (int i = 0; i < n; i++) count[len[i]]++;
    count[0] = 0;
    for (int l = 1; l <= 15; l++) {
        left <<= 1;
        left -= count[l];
        if (left < 0) return 0;
        if (count[l]) maxb = l;
    }
    if (maxb == 0) {
        h->bits = 1;
        h->t[0] = h->t[1] = 0;
        return 1;
    }
    h->bits = maxb;
    int code = 0;
    for (int l = 1; l <= 15; l++) {
        code = (code + count[l - 1]) << 1;
        next[l] = code;
    }
    size_t size = (size_t)1 << maxb;
    memset(h->t, 0, size * sizeof(h->t[0]));
    for (int i = 0; i < n; i++) {
        int l = len[i];
        if (!l) continue;
        uint32_t c = (uint32_t)next[l]++, r = 0;
        for (int b = 0; b < l; b++) r |= ((c >> b) & 1) << (l - 1 - b);
        for (size_t k = r; k < size; k += (size_t)1 << l) h->t[k] = (uint16_t)((i << 4) | l);
    }
    return 1;
}

static const uint16_t g_len_base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const uint8_t g_len_extra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const uint16_t g_dist_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const uint8_t g_dist_extra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

static inline uint32_t take(inf_t *s, int n)
{
    uint32_t v = (uint32_t)(s->bb & ((1ULL << n) - 1));
    s->bb >>= n;
    s->bc -= n;
    return v;
}

static int decode_block(inf_t *s, const huff_t *lit, const huff_t *dist)
{
    uint32_t lmask = (1u << lit->bits) - 1, dmask = (1u << dist->bits) - 1;
    for (;;) {
        if (s->wpos >= OUT_SIZE && !roll(s)) return ZIPX_SINK;
        refill(s);
        uint16_t e = lit->t[s->bb & lmask];
        int l = e & 15;
        if (!l) return ZIPX_BAD;
        s->bb >>= l;
        s->bc -= l;
        int sym = e >> 4;
        if (sym < 256) {
            s->out[s->wpos++] = (uint8_t)sym;
        } else if (sym == 256) {
            return s->bc < s->fake ? ZIPX_BAD : ZIPX_OK;
        } else {
            sym -= 257;
            if (sym >= 29) return ZIPX_BAD;
            size_t len = g_len_base[sym] + take(s, g_len_extra[sym]);
            uint16_t d = dist->t[s->bb & dmask];
            int dl = d & 15;
            if (!dl) return ZIPX_BAD;
            s->bb >>= dl;
            s->bc -= dl;
            int ds = d >> 4;
            if (ds >= 30) return ZIPX_BAD;
            size_t off = g_dist_base[ds] + take(s, g_dist_extra[ds]);
            if (off > s->wpos || s->bc < s->fake) return ZIPX_BAD;
            uint8_t *dst = s->out + s->wpos;
            const uint8_t *src = dst - off;
            s->wpos += len;
            if (off >= len) memcpy(dst, src, len);
            else
                while (len--) *dst++ = *src++;
        }
    }
}

static int inflate_entry(inf_t *s)
{
    static huff_t lit, dist, fixed_lit, fixed_dist, clh;
    uint8_t lens[320];
    int last;
    do {
        refill(s);
        last = (int)take(s, 1);
        int type = (int)take(s, 2);
        if (type == 0) {
            take(s, s->bc & 7);
            refill(s);
            uint32_t len = take(s, 16), nlen = take(s, 16);
            if ((len ^ 0xFFFF) != nlen) return ZIPX_BAD;
            while (len) {
                if (s->wpos >= OUT_SIZE && !roll(s)) return ZIPX_SINK;
                if (s->bc >= 8) {
                    if (s->bc - 8 < s->fake) return ZIPX_BAD;
                    s->out[s->wpos++] = (uint8_t)take(s, 8);
                    len--;
                    continue;
                }
                if (s->ipos == s->ilen && !load(s)) return ZIPX_BAD;
                size_t n = s->ilen - s->ipos;
                if (n > len) n = len;
                if (n > OUT_SIZE - s->wpos) n = OUT_SIZE - s->wpos;
                memcpy(s->out + s->wpos, s->z->in + s->ipos, n);
                s->wpos += n;
                s->ipos += n;
                len -= (uint32_t)n;
            }
        } else if (type == 1) {
            for (int i = 0; i < 288; i++) lens[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            build(&fixed_lit, lens, 288);
            for (int i = 0; i < 30; i++) lens[i] = 5;
            build(&fixed_dist, lens, 30);
            int r = decode_block(s, &fixed_lit, &fixed_dist);
            if (r) return r;
        } else if (type == 2) {
            static const uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            refill(s);
            int hlit = (int)take(s, 5) + 257, hdist = (int)take(s, 5) + 1, hclen = (int)take(s, 4) + 4;
            if (hlit > 286 || hdist > 30) return ZIPX_BAD;
            memset(lens, 0, 19);
            for (int i = 0; i < hclen; i++) {
                refill(s);
                lens[order[i]] = (uint8_t)take(s, 3);
            }
            if (!build(&clh, lens, 19)) return ZIPX_BAD;
            uint8_t all[320];
            int n = 0;
            uint32_t cmask = (1u << clh.bits) - 1;
            while (n < hlit + hdist) {
                refill(s);
                uint16_t e = clh.t[s->bb & cmask];
                int l = e & 15;
                if (!l) return ZIPX_BAD;
                s->bb >>= l;
                s->bc -= l;
                int sym = e >> 4, rep, val = 0;
                if (sym < 16) {
                    all[n++] = (uint8_t)sym;
                    continue;
                }
                if (sym == 16) {
                    if (n == 0) return ZIPX_BAD;
                    val = all[n - 1];
                    rep = 3 + (int)take(s, 2);
                } else if (sym == 17) {
                    rep = 3 + (int)take(s, 3);
                } else {
                    rep = 11 + (int)take(s, 7);
                }
                if (n + rep > hlit + hdist) return ZIPX_BAD;
                while (rep--) all[n++] = (uint8_t)val;
            }
            if (all[256] == 0) return ZIPX_BAD;
            if (!build(&lit, all, hlit) || !build(&dist, all + hlit, hdist)) return ZIPX_BAD;
            int r = decode_block(s, &lit, &dist);
            if (r) return r;
        } else {
            return ZIPX_BAD;
        }
        if (s->bc < s->fake) return ZIPX_BAD;
    } while (!last);
    return ZIPX_OK;
}

int zipx_extract(zipx_t *z, int i, const char *password, zipx_sink_t sink, void *ctx, char *err, size_t errn)
{
    const zipx_entry_t *x = zipx_entry(z, i);
    uint8_t lh[30];
    int rc;
    if (!x) return ZIPX_BAD;
    if (x->aes) {
        say(err, errn, "this entry uses AES encryption, which is not supported (ZipCrypto is)");
        return ZIPX_UNSUPPORTED;
    }
    if (x->method != 0 && x->method != 8) {
        char m[96];
        snprintf(m, sizeof(m), "compression method %d is not supported (only stored and deflate)", x->method);
        say(err, errn, m);
        return ZIPX_UNSUPPORTED;
    }
    if (x->flags & 0x40) {
        say(err, errn, "this entry uses strong encryption, which is not supported");
        return ZIPX_UNSUPPORTED;
    }
    if (x->encrypted && (!password || !password[0])) {
        say(err, errn, "password needed");
        return ZIPX_NEED_PASSWORD;
    }
    if (!z->in) z->in = malloc(IN_SIZE);
    if (!z->out) z->out = malloc(OUT_SIZE + OUT_SLACK);
    if (!z->in || !z->out) {
        say(err, errn, "out of memory");
        return ZIPX_MEM;
    }
    if (!read_at(z, lh, 30, (long long)x->off) || memcmp(lh, "PK\3\4", 4)) {
        say(err, errn, "the zip file is damaged: an entry header is missing");
        return ZIPX_BAD;
    }
    inf_t *s = calloc(1, sizeof(*s));
    if (!s) {
        say(err, errn, "out of memory");
        return ZIPX_MEM;
    }
    s->z = z;
    s->ioff = (long long)x->off + 30 + (long long)le(lh + 26, 2) + (long long)le(lh + 28, 2);
    s->iremain = (long long)x->csize;
    if (s->ioff + s->iremain > z->size) {
        free(s);
        say(err, errn, "the zip file is cut short");
        return ZIPX_BAD;
    }
    s->out = z->out;
    s->sink = sink;
    s->ctx = ctx;
    if (x->encrypted) {
        s->crypt = 1;
        s->k0 = 0x12345678u;
        s->k1 = 0x23456789u;
        s->k2 = 0x34567890u;
        for (const char *p = password; *p; p++) key_update(s, (uint8_t)*p);
        uint8_t hdr[12];
        if (s->iremain < 12 || !read_at(z, hdr, 12, s->ioff)) {
            free(s);
            say(err, errn, "the zip file is cut short");
            return ZIPX_BAD;
        }
        for (int k = 0; k < 12; k++) hdr[k] = decrypt_byte(s, hdr[k]);
        s->ioff += 12;
        s->iremain -= 12;
        uint8_t want_crc = (uint8_t)(x->crc >> 24), want_time = (uint8_t)(x->dostime >> 8);
        if (hdr[11] != want_crc && !((x->flags & 8) && hdr[11] == want_time)) {
            free(s);
            say(err, errn, "wrong password");
            return ZIPX_WRONG_PASSWORD;
        }
    }
    if (x->method == 0) {
        long long left = s->iremain;
        rc = ZIPX_OK;
        while (left > 0 && rc == ZIPX_OK) {
            if (!load(s)) {
                rc = ZIPX_BAD;
                break;
            }
            left -= (long long)s->ilen;
            s->crc = crc_update(s->crc, z->in, s->ilen);
            s->produced += s->ilen;
            if (!sink(ctx, z->in, s->ilen)) rc = ZIPX_SINK;
        }
    } else {
        rc = inflate_entry(s);
        if (rc == ZIPX_OK && !flush_out(s)) rc = ZIPX_SINK;
    }
    if (rc == ZIPX_OK && s->ioerr) rc = ZIPX_IO;
    if (rc == ZIPX_OK && (s->produced != x->usize || s->crc != x->crc)) {
        rc = x->encrypted ? ZIPX_WRONG_PASSWORD : ZIPX_BAD;
        say(err, errn, x->encrypted ? "wrong password, or damaged" : "the data does not match its checksum: the file is damaged");
    } else if (rc == ZIPX_BAD) {
        say(err, errn, "the compressed data is damaged");
    } else if (rc == ZIPX_IO) {
        say(err, errn, "the zip file could not be read from the drive");
    }
    free(s);
    return rc;
}
