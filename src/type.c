#include "type.h"
#include "log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned short cp, adv; unsigned at; } tglyph_t;
typedef struct { const tglyph_t *g; int n; const short *d; int upm; } tface_t;
#include "type_data.h"

/* ---- the faces of letras.bin; without the file, the ones in the program */
#ifdef PS4DM_APP
#define LETTERS "/app0/assets/videos/letras.bin"
#else
#define LETTERS (getenv("PS4DM_LETTERS") ? getenv("PS4DM_LETTERS") : "assets/fontes/letras.bin")
#endif
static tface_t g_more[TYPE_FACES - URBANIST_200];

static int load_letters(void)
{
    enum { N = TYPE_FACES - URBANIST_200 };
    FILE *f = fopen(LETTERS, "rb");
    const size_t cap = 1024 * 1024;
    unsigned char *b = f ? malloc(cap) : NULL;
    const size_t n = b ? fread(b, 1, cap, f) : 0;
    if (f) fclose(f);
    unsigned head[1 + 3 * N];
    size_t at = 8 + sizeof(head);
    int ok = n > at && !memcmp(b, "PSDMLET1", 8);
    if (ok) memcpy(head, b + 8, sizeof(head));
    ok = ok && head[0] == N;
    for (int i = 0; ok && i < N; i++) {
        const unsigned *h = head + 1 + 3 * i;
        ok = h[0] && h[1] && h[1] < 2000 && h[2] < 200000 && at + h[1] * sizeof(tglyph_t) + h[2] * 2 <= n;
        if (!ok) break;
        g_more[i] = (tface_t){ (const tglyph_t *)(b + at), (int)h[1], (const short *)(b + at + h[1] * sizeof(tglyph_t)), (int)h[0] };
        for (unsigned k = 0; k < h[1]; k++) ok = ok && g_more[i].g[k].at < h[2];
        at += h[1] * sizeof(tglyph_t) + (h[2] + (h[2] & 1)) * 2;
    }
    if (!ok) { free(b); memset(g_more, 0, sizeof(g_more)); }
    log_line("screen: the letters of the theme: %s", ok ? "read" : "not read, others in their place");
    return ok;
}

static const tface_t *face_of(int face)
{
    static int state; /* 0 not read yet, 1 read, 2 not there */
    if (face < URBANIST_200) return &FACE[face];
    if (!state) state = load_letters() ? 1 : 2;
    return state == 1 ? &g_more[face - URBANIST_200] : &FACE[face == URBANIST_600 || face == CORMORANT_600 ? FIGTREE_600 : FIGTREE_500];
}

/* ---- the drawn letters are kept: the same few are drawn again and again */
typedef struct { const tglyph_t *g; unsigned char *a; short size, sub, x, y, w, h; } kept_t;
#define KEPT_MAX 1024 /* a power of two */
#define KEPT_BYTES (3 * 1024 * 1024)
static kept_t g_kept[KEPT_MAX];
static int g_kept_n;
static size_t g_kept_bytes;

static unsigned next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned c = p[0];
    int n = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 1;
    if (n > 1) c &= 0x7fu >> n;
    for (int i = 1; i < n; i++) {
        if ((p[i] & 0xc0) != 0x80) { n = i; c = '?'; break; }
        c = c << 6 | (p[i] & 0x3f);
    }
    *s += n;
    return c;
}

static const tglyph_t *glyph(const tface_t *f, unsigned cp)
{
    for (int pass = 0; pass < 2; pass++, cp = '?') {
        int lo = 0, hi = f->n - 1;
        while (lo <= hi) {
            int m = (lo + hi) / 2;
            if (f->g[m].cp == cp) return &f->g[m];
            if (f->g[m].cp < cp) lo = m + 1;
            else hi = m - 1;
        }
    }
    return NULL;
}

/* how much of each point a line leaves at its right (the sum along the row gives the filled part) */
static void edge(float *acc, int w, int h, float x0, float y0, float x1, float y1)
{
    if (y0 == y1) return;
    float dir = 1;
    if (y0 > y1) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
    float dxdy = (x1 - x0) / (y1 - y0), x = x0;
    for (int y = (int)y0; y < h && (float)y < y1; y++) {
        float *row = acc + y * (w + 2), dy = ((float)(y + 1) < y1 ? (float)(y + 1) : y1) - ((float)y > y0 ? (float)y : y0);
        float xn = x + dxdy * dy, d = dy * dir, a = x < xn ? x : xn, b = x < xn ? xn : x;
        int ia = (int)a, ib = (int)b + ((float)(int)b < b);
        if (ib <= ia + 1) {
            float m = 0.5f * (a + b) - ia;
            row[ia] += d - d * m;
            row[ia + 1] += d * m;
        } else {
            float s = 1 / (b - a), fa = a - ia, a0 = 0.5f * s * (1 - fa) * (1 - fa), fb = b - ib + 1, am = 0.5f * s * fb * fb;
            row[ia] += d * a0;
            if (ib == ia + 2) {
                row[ia + 1] += d * (1 - a0 - am);
            } else {
                float a1 = s * (1.5f - fa), a2 = a1 + (float)(ib - ia - 3) * s;
                row[ia + 1] += d * (a1 - a0);
                for (int i = ia + 2; i < ib - 1; i++) row[i] += d * s;
                row[ib - 1] += d * (1 - a2 - am);
            }
            row[ib] += d * am;
        }
        x = xn;
    }
}

static int make(kept_t *k, const tface_t *f, const tglyph_t *g, int size, int sub)
{
    const float sc = (float)size / f->upm, ox = sub / 4.0f;
    const short *d = f->d + g->at, *p = d + 1;
    int x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
    for (int c = 0; c < d[0]; c++) {
        int n = p[0] < 0 ? 1 - p[0] : p[0] * 2 + 1; /* minus: straight lines only, one point for each */
        p++;
        for (int i = 0; i < n; i++, p += 2) {
            if (p[0] < x0) x0 = p[0];
            if (p[0] > x1) x1 = p[0];
            if (p[1] < y0) y0 = p[1];
            if (p[1] > y1) y1 = p[1];
        }
    }
    memset(k, 0, sizeof(*k));
    k->g = g;
    k->size = (short)size;
    k->sub = (short)sub;
    if (x1 <= x0 || y1 <= y0) return 1; /* a space */
    int L = (int)(x0 * sc + ox + 1000) - 1001, T = (int)(-y1 * sc + 1000) - 1001, w = (int)(x1 * sc + ox + 1000) - 998 - L, h = (int)(-y0 * sc + 1000) - 998 - T;
    float *acc = calloc((size_t)(w + 2) * (size_t)h, sizeof(float));
    unsigned char *a = malloc((size_t)w * (size_t)h);
    if (!acc || !a) { free(acc); free(a); return 0; }
    p = d + 1;
    for (int c = 0; c < d[0]; c++) {
        const int step = p[0] < 0 ? 2 : 4, n = p[0] < 0 ? -p[0] : p[0];
        float x = p[1] * sc + ox - L, y = -p[2] * sc - T;
        p += 3;
        for (int i = 0; i < n; i++, p += step) {
            const short *to = p + step - 2;
            float cx = p[0] * sc + ox - L, cy = -p[1] * sc - T, ex = to[0] * sc + ox - L, ey = -to[1] * sc - T, px = x, py = y;
            float bx = x - 2 * cx + ex, by = y - 2 * cy + ey, bend = (bx < 0 ? -bx : bx) + (by < 0 ? -by : by);
            int steps = p[0] == to[0] && p[1] == to[1] ? 1 : bend < 1 ? 2 : bend < 8 ? 5 : bend < 40 ? 12 : 24;
            for (int s = 1; s <= steps; s++) {
                float t = (float)s / steps, u = 1 - t, nx = s == steps ? ex : u * u * x + 2 * u * t * cx + t * t * ex, ny = s == steps ? ey : u * u * y + 2 * u * t * cy + t * t * ey;
                edge(acc, w, h, px, py, nx, ny);
                px = nx;
                py = ny;
            }
            x = ex;
            y = ey;
        }
    }
    for (int j = 0; j < h; j++) {
        float s = 0;
        for (int i = 0; i < w; i++) {
            s += acc[j * (w + 2) + i];
            float v = s < 0 ? -s : s;
            a[j * w + i] = (unsigned char)((v > 1 ? 1 : v) * 255 + 0.5f);
        }
    }
    free(acc);
    k->a = a;
    k->x = (short)L;
    k->y = (short)T;
    k->w = (short)w;
    k->h = (short)h;
    return 1;
}

static const kept_t *kept(const tface_t *f, const tglyph_t *g, int size, int sub)
{
    if (g_kept_n > KEPT_MAX * 3 / 4 || g_kept_bytes > KEPT_BYTES) {
        for (int i = 0; i < KEPT_MAX; i++) free(g_kept[i].a);
        memset(g_kept, 0, sizeof(g_kept));
        g_kept_n = 0;
        g_kept_bytes = 0;
    }
    unsigned i = (unsigned)((uintptr_t)g / sizeof(*g)) * 31u + (unsigned)size * 131u + (unsigned)sub * 17u;
    for (i &= KEPT_MAX - 1; g_kept[i].g; i = (i + 1) & (KEPT_MAX - 1))
        if (g_kept[i].g == g && g_kept[i].size == size && g_kept[i].sub == sub) return &g_kept[i];
    kept_t k;
    if (!make(&k, f, g, size, sub)) return NULL;
    g_kept[i] = k;
    g_kept_n++;
    g_kept_bytes += (size_t)k.w * (size_t)k.h;
    return &g_kept[i];
}

float type_width(const char *s, int face, int size, float space)
{
    const tface_t *f = face_of(face);
    float x = 0;
    while (*s) {
        const tglyph_t *g = glyph(f, next(&s));
        if (g) x += (float)g->adv * size / f->upm + space;
    }
    return x;
}

float type_draw(uint32_t *px, int pitch, int w, int h, float x, int y, const char *s, int face, int size, float space, uint32_t col)
{
    const tface_t *f = face_of(face);
    const int r = col >> 16 & 255, gr = col >> 8 & 255, b = col & 255;
    while (*s) {
        const tglyph_t *g = glyph(f, next(&s));
        if (!g) continue;
        int q = (int)(x * 4 + 0.5f), ix = q >> 2;
        const kept_t *k = kept(f, g, size, q & 3);
        for (int j = 0; k && k->a && j < k->h; j++) {
            int yy = y + k->y + j;
            if (yy < 0 || yy >= h) continue;
            const unsigned char *a = k->a + j * k->w;
            uint32_t *p = px + yy * pitch + ix + k->x;
            for (int i = 0; i < k->w; i++) {
                int t = a[i], X = ix + k->x + i;
                if (!t || X < 0 || X >= w) continue;
                uint32_t o = p[i];
                int R = o >> 16 & 255, G = o >> 8 & 255, B = o & 255;
                p[i] = 0xff000000u | (uint32_t)(R + (r - R) * t / 255) << 16 | (uint32_t)(G + (gr - G) * t / 255) << 8 | (uint32_t)(B + (b - B) * t / 255);
            }
        }
        x += (float)g->adv * size / f->upm + space;
    }
    return x;
}

const char *type_fit(const char *s, int face, int size, float space, float max, char *buf, int buf_size)
{
    if (type_width(s, face, size, space) <= max) return s;
    int len = (int)strlen(s), cut = 1;
    while (cut < len) {
        int a = (len - cut) * 3 / 5, e = a + cut;
        while (a > 0 && ((unsigned char)s[a] & 0xc0) == 0x80) a--;
        while (e < len && ((unsigned char)s[e] & 0xc0) == 0x80) e++;
        snprintf(buf, (size_t)buf_size, "%.*s…%s", a, s, s + e);
        if (type_width(buf, face, size, space) <= max) break;
        cut++;
    }
    return buf;
}
