#include "filme.h"

#include "bs.h"

#include <emmintrin.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

const uint8_t filme_zig[64] = { 0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36,
                                29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };

int filme_step(int k, int colour)
{
    const int f = (k & 7) + (k >> 3);
    return colour ? 6 + f : 4 + (f * 9 + 5) / 10;
}

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER; /* the file's place is one for all threads */

/* ---- the DCT back, in whole numbers: the packer uses the same, so nothing drifts */
#define P2(a, b) { a, b, a, b, a, b, a, b }
static const int16_t K[4][4][8] __attribute__((aligned(16))) = { /* output row; (x0,x2) (x4,x6) (x1,x3) (x5,x7), cosines times 2^14 */
    { P2(5793, 7568), P2(5793, 3135), P2(8035, 6811), P2(4551, 1598) },
    { P2(5793, 3135), P2(-5793, -7568), P2(6811, -1598), P2(-8035, -4551) },
    { P2(5793, -3135), P2(-5793, 7568), P2(4551, -8035), P2(1598, 6811) },
    { P2(5793, -7568), P2(5793, -3135), P2(1598, -4551), P2(6811, -8035) },
};
static inline void pass(__m128i *x, int shift)
{
    const __m128i round = _mm_set1_epi32(1 << (shift - 1));
    const __m128i a0 = _mm_unpacklo_epi16(x[0], x[2]), a1 = _mm_unpackhi_epi16(x[0], x[2]), b0 = _mm_unpacklo_epi16(x[4], x[6]), b1 = _mm_unpackhi_epi16(x[4], x[6]);
    const __m128i c0 = _mm_unpacklo_epi16(x[1], x[3]), c1 = _mm_unpackhi_epi16(x[1], x[3]), d0 = _mm_unpacklo_epi16(x[5], x[7]), d1 = _mm_unpackhi_epi16(x[5], x[7]);
    for (int k = 0; k < 4; k++) {
        const __m128i *q = (const __m128i *)K[k];
        const __m128i e0 = _mm_add_epi32(_mm_add_epi32(_mm_madd_epi16(a0, q[0]), _mm_madd_epi16(b0, q[1])), round), e1 = _mm_add_epi32(_mm_add_epi32(_mm_madd_epi16(a1, q[0]), _mm_madd_epi16(b1, q[1])), round);
        const __m128i o0 = _mm_add_epi32(_mm_madd_epi16(c0, q[2]), _mm_madd_epi16(d0, q[3])), o1 = _mm_add_epi32(_mm_madd_epi16(c1, q[2]), _mm_madd_epi16(d1, q[3]));
        x[k] = _mm_packs_epi32(_mm_srai_epi32(_mm_add_epi32(e0, o0), shift), _mm_srai_epi32(_mm_add_epi32(e1, o1), shift));
        x[7 - k] = _mm_packs_epi32(_mm_srai_epi32(_mm_sub_epi32(e0, o0), shift), _mm_srai_epi32(_mm_sub_epi32(e1, o1), shift));
    }
}
static inline void turn(__m128i *x)
{
    __m128i a[8], b[8];
    for (int i = 0; i < 4; i++) { a[2 * i] = _mm_unpacklo_epi16(x[i], x[i + 4]); a[2 * i + 1] = _mm_unpackhi_epi16(x[i], x[i + 4]); }
    for (int i = 0; i < 4; i++) { b[2 * i] = _mm_unpacklo_epi16(a[i], a[i + 4]); b[2 * i + 1] = _mm_unpackhi_epi16(a[i], a[i + 4]); }
    for (int i = 0; i < 4; i++) { x[2 * i] = _mm_unpacklo_epi16(b[i], b[i + 4]); x[2 * i + 1] = _mm_unpackhi_epi16(b[i], b[i + 4]); }
}
void filme_idct(const int16_t *c, int16_t *out)
{
    __m128i x[8];
    for (int i = 0; i < 8; i++) x[i] = _mm_loadu_si128((const __m128i *)(c + 8 * i));
    pass(x, 11);
    turn(x);
    pass(x, 17);
    turn(x);
    for (int i = 0; i < 8; i++) _mm_storeu_si128((__m128i *)(out + 8 * i), x[i]);
}

static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* "PSDFILM1", u32: width, height, fps, piece, clips, pieces; each clip: pictures; each piece: where, how long. A piece is one deflate
 * stream; each picture in it: u32 x 4, how long its four lists are; the lists: blocks skipped before each one that changed, how many
 * values it has, the zeros before each value, the values */
filme_t *filme_open(const char *path)
{
    uint8_t h[32 + 4 * FILME_CLIPS];
    FILE *f = fopen(path, "rb");
    filme_t *m = f ? calloc(1, sizeof(*m)) : NULL;
    if (!m || fread(h, 1, 32, f) != 32 || memcmp(h, "PSDFILM1", 8) || u32(h + 8) != FILME_W || u32(h + 12) != FILME_H) goto bad;
    m->fps = (int)u32(h + 16); m->piece = (int)u32(h + 20); m->clips = (int)u32(h + 24); m->pieces = (int)u32(h + 28);
    if (m->fps < 1 || m->fps > 60 || m->piece < 1 || m->piece > 600 || m->clips < 1 || m->clips > FILME_CLIPS || m->pieces < 1 || m->pieces > 4096) goto bad;
    if (fread(h, 4, (size_t)m->clips, f) != (size_t)m->clips) goto bad;
    int k = 0;
    for (int i = 0; i < m->clips; i++) {
        m->frames[i] = (int)u32(h + 4 * i);
        m->first[i] = k;
        if (m->frames[i] < 1 || m->frames[i] > 6000) goto bad;
        k += filme_pieces(m, i);
    }
    if (k != m->pieces || !(m->at = malloc((size_t)k * 8)) || fread(m->at, 8, (size_t)k, f) != (size_t)k) goto bad;
    m->f = f;
    return m;
bad:
    if (f) fclose(f);
    if (m) free(m->at);
    free(m);
    return NULL;
}
void filme_close(filme_t *m) { if (m) { fclose(m->f); free(m->at); free(m); } }
int filme_pieces(const filme_t *m, int clip) { return (m->frames[clip] + m->piece - 1) / m->piece; }

/* a stream over bytes in memory */
typedef struct { bs_t b; const uint8_t *p; size_t left; } mem_t;
static long mem_read(bs_t *s, uint8_t *buf, size_t n)
{
    mem_t *m = (mem_t *)s;
    if (n > m->left) n = m->left;
    memcpy(buf, m->p, n);
    m->p += n; m->left -= n;
    return (long)n;
}
static void mem_close(bs_t *s) { free(s); }

typedef struct { const uint8_t *p, *e; } list_t;
static inline int get(list_t *l) { return l->p < l->e ? *l->p++ : -1; }

enum { BLOCKS = FILME_W / 8 * FILME_LINES / 8 * 3 / 2 };

/* one picture's lists, onto the picture (which holds the one before, or grey) */
static int apply(const uint8_t *b, const uint32_t *len, uint8_t *pic, int first)
{
    static const int BW[3] = { 240, 120, 120 }, NB[3] = { 240 * 136, 120 * 68, 120 * 68 };
    static __thread int16_t step[2][64];
    if (!step[0][0]) for (int c = 0; c < 2; c++) for (int k = 0; k < 64; k++) step[c][k] = (int16_t)filme_step(filme_zig[k], c);
    list_t l[4];
    for (int i = 0; i < 4; i++) { l[i].p = b; b += len[i]; l[i].e = b; }
    int16_t c[64] __attribute__((aligned(16))), d[64] __attribute__((aligned(16)));
    int n = 0, base = 0, plane = 0, dc = 0;
    size_t off = 0;
    memset(c, 0, sizeof(c));
    while (l[0].p < l[0].e) {
        int s = get(&l[0]), more = s;
        while (more == 255) { more = get(&l[0]); if (more < 0) return 0; s += more; }
        n += s;
        if (n >= BLOCKS) break; /* the end mark */
        while (n - base >= NB[plane]) { base += NB[plane]; off += (size_t)NB[plane] * 64; plane++; dc = 0; }
        const int k = n - base, w = BW[plane], x = k % w, y = k / w, vals = get(&l[1]);
        int at = -1, top = 0;
        if (vals < 1 || vals > 64) return 0;
        for (int i = 0; i < vals; i++) {
            const int z = get(&l[2]);
            int v = get(&l[3]);
            if (z < 0 || v < 0) return 0;
            if (v == 255) { const int lo = get(&l[3]), hi = get(&l[3]); if (hi < 0) return 0; v = lo | hi << 8; }
            v = v & 1 ? -(v + 1) / 2 : v / 2;
            at += z + 1;
            if (at > 63) return 0;
            if (first && !at) { dc += v; v = dc; }
            v *= step[plane > 0][at];
            c[filme_zig[at]] = (int16_t)(v > 4095 ? 4095 : v < -4096 ? -4096 : v);
            top |= at;
        }
        uint8_t *o = pic + off + (size_t)y * 8 * (size_t)w * 8 + (size_t)x * 8;
        const int st = w * 8;
        if (!top) { /* one value: the same for the whole block */
            __m128i q = _mm_set1_epi16((int16_t)(((((c[0] * 5793 + 1024) >> 11) * 5793) + 65536) >> 17));
            for (int j = 0; j < 8; j++, o += st) _mm_storel_epi64((__m128i *)o, _mm_packus_epi16(_mm_add_epi16(_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)o), _mm_setzero_si128()), q), q));
            c[0] = 0;
        } else {
            filme_idct(c, d);
            for (int j = 0; j < 8; j++, o += st)
                _mm_storel_epi64((__m128i *)o, _mm_packus_epi16(_mm_add_epi16(_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)o), _mm_setzero_si128()), _mm_load_si128((const __m128i *)(d + 8 * j))), _mm_setzero_si128()));
            memset(c, 0, sizeof(c));
        }
        n++;
    }
    return 1;
}

int filme_piece(filme_t *m, int clip, int piece, uint8_t *(*dst)(void *, int), void (*made)(void *, int), void *arg, const volatile int *stop)
{
    const int i = m->first[clip] + piece, n = piece == filme_pieces(m, clip) - 1 ? m->frames[clip] - piece * m->piece : m->piece;
    const size_t size = m->at[2 * i + 1];
    uint8_t *z = malloc(size), *b = NULL;
    size_t cap = 0;
    mem_t *s = calloc(1, sizeof(*s));
    bs_t *in = NULL;
    int ok = 0;
    if (!z || !s) { free(s); goto end; }
    pthread_mutex_lock(&g_mu);
    ok = fseek(m->f, (long)m->at[2 * i], SEEK_SET) == 0 && fread(z, 1, size, m->f) == size;
    pthread_mutex_unlock(&g_mu);
    s->b.read = mem_read; s->b.close = mem_close; s->p = z; s->left = size;
    in = ok ? inflate_open(&s->b) : NULL;
    if (!in) { free(s); ok = 0; goto end; }
    const uint8_t *was = NULL;
    for (int k = 0; ok && k < n; k++) {
        uint8_t h[16];
        uint32_t len[4];
        if (*stop || bs_read_full(in, h, 16) != 16) { ok = 0; break; }
        for (int j = 0; j < 4; j++) { len[j] = u32(h + 4 * j); if (len[j] > 8u << 20) { ok = 0; break; } }
        if (!ok) break;
        const size_t all = (size_t)len[0] + len[1] + len[2] + len[3];
        if (all > cap) { free(b); cap = all + all / 2; b = malloc(cap); }
        if (!b || bs_read_full(in, b, all) != (long)all) { ok = 0; break; }
        uint8_t *p = dst(arg, k);
        if (k) memcpy(p, was, FILME_BYTES); else memset(p, 128, FILME_BYTES);
        ok = apply(b, len, p, !k);
        was = p;
        if (ok) made(arg, k);
    }
end:
    if (in) bs_close(in);
    free(b);
    free(z);
    return ok;
}

/* ---- to the TV's colours */
static inline __m128i melt(__m128i a, __m128i b, __m128i w, __m128i v)
{
    const __m128i z = _mm_setzero_si128(), r = _mm_set1_epi16(128);
    const __m128i lo = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(a, z), v), _mm_mullo_epi16(_mm_unpacklo_epi8(b, z), w)), r), 8);
    const __m128i hi = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(a, z), v), _mm_mullo_epi16(_mm_unpackhi_epi8(b, z), w)), r), 8);
    return _mm_packus_epi16(lo, hi);
}
static const uint8_t *line(const uint8_t *a, const uint8_t *b, int w, int n, uint8_t *o)
{
    if (!b || w <= 0) return a;
    if (w >= 256) return b;
    const __m128i W = _mm_set1_epi16((int16_t)w), V = _mm_set1_epi16((int16_t)(256 - w));
    for (int x = 0; x < n; x += 16) _mm_storeu_si128((__m128i *)(o + x), melt(_mm_loadu_si128((const __m128i *)(a + x)), _mm_loadu_si128((const __m128i *)(b + x)), W, V));
    return o;
}
void filme_rgb(const uint8_t *a, const uint8_t *b, int w, int y0, int y1, uint32_t *dst)
{
    enum { Y = FILME_W * FILME_LINES, C = Y / 4, CW = FILME_W / 2 };
    uint8_t l[FILME_W], c[2][2][CW + 16], *up[2]; /* the colours' lines, smooth between their points */
    const __m128i z = _mm_setzero_si128(), full = _mm_set1_epi8((char)255), r4 = _mm_set1_epi16(4), mid = _mm_set1_epi16(128);
    for (int y = y0; y < y1; y++, dst += FILME_W) {
        const int cy = y / 2, near_ = y & 1 ? (cy < FILME_H / 2 - 1 ? cy + 1 : cy) : (cy ? cy - 1 : 0);
        const uint8_t *yl = line(a + (size_t)y * FILME_W, b ? b + (size_t)y * FILME_W : NULL, w, FILME_W, l);
        for (int k = 0; k < 2; k++) { /* 3/4 of the nearer line, 1/4 of the other */
            const size_t o = Y + (size_t)k * C;
            const uint8_t *p = line(a + o + (size_t)cy * CW, b ? b + o + (size_t)cy * CW : NULL, w, CW, c[0][k] + 1), *q = line(a + o + (size_t)near_ * CW, b ? b + o + (size_t)near_ * CW : NULL, w, CW, c[1][k] + 1);
            for (int x = 0; x < CW; x += 16) {
                const __m128i m = _mm_loadu_si128((const __m128i *)(p + x));
                _mm_storeu_si128((__m128i *)(c[0][k] + 1 + x), _mm_avg_epu8(m, _mm_avg_epu8(m, _mm_loadu_si128((const __m128i *)(q + x)))));
            }
            c[0][k][0] = c[0][k][1];
            c[0][k][CW + 1] = c[0][k][CW];
            up[k] = c[0][k] + 1;
        }
        for (int x = 0; x < FILME_W; x += 16) {
            const __m128i yy = _mm_loadu_si128((const __m128i *)(yl + x));
            __m128i cc[2][2];
            for (int k = 0; k < 2; k++) {
                const uint8_t *p = up[k] + x / 2;
                const __m128i m = _mm_loadl_epi64((const __m128i *)p), lf = _mm_loadl_epi64((const __m128i *)(p - 1)), rt = _mm_loadl_epi64((const __m128i *)(p + 1));
                const __m128i e = _mm_avg_epu8(m, _mm_avg_epu8(m, lf)), o = _mm_avg_epu8(m, _mm_avg_epu8(m, rt)), v = _mm_unpacklo_epi8(e, o);
                cc[k][0] = _mm_slli_epi16(_mm_sub_epi16(_mm_unpacklo_epi8(v, z), mid), 7);
                cc[k][1] = _mm_slli_epi16(_mm_sub_epi16(_mm_unpackhi_epi8(v, z), mid), 7);
            }
            __m128i R[2], G[2], B[2];
            for (int h = 0; h < 2; h++) {
                const __m128i Y3 = _mm_add_epi16(_mm_slli_epi16(h ? _mm_unpackhi_epi8(yy, z) : _mm_unpacklo_epi8(yy, z), 3), r4), cb = cc[0][h], cr = cc[1][h];
                R[h] = _mm_srai_epi16(_mm_add_epi16(Y3, _mm_mulhi_epi16(cr, _mm_set1_epi16(5743))), 3);
                G[h] = _mm_srai_epi16(_mm_sub_epi16(Y3, _mm_add_epi16(_mm_mulhi_epi16(cb, _mm_set1_epi16(1410)), _mm_mulhi_epi16(cr, _mm_set1_epi16(2925)))), 3);
                B[h] = _mm_srai_epi16(_mm_add_epi16(Y3, _mm_mulhi_epi16(cb, _mm_set1_epi16(7258))), 3);
            }
            const __m128i r = _mm_packus_epi16(R[0], R[1]), g = _mm_packus_epi16(G[0], G[1]), bb = _mm_packus_epi16(B[0], B[1]);
            const __m128i bg0 = _mm_unpacklo_epi8(bb, g), bg1 = _mm_unpackhi_epi8(bb, g), ra0 = _mm_unpacklo_epi8(r, full), ra1 = _mm_unpackhi_epi8(r, full);
            __m128i *d = (__m128i *)(dst + x);
            _mm_storeu_si128(d, _mm_unpacklo_epi16(bg0, ra0));
            _mm_storeu_si128(d + 1, _mm_unpackhi_epi16(bg0, ra0));
            _mm_storeu_si128(d + 2, _mm_unpacklo_epi16(bg1, ra1));
            _mm_storeu_si128(d + 3, _mm_unpackhi_epi16(bg1, ra1));
        }
    }
}
