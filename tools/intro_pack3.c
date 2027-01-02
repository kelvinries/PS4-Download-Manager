/* Packs browser screenshots into a theme's intro (assets/temas/tema_<theme>.bin), "PSDMINT3" (see open3() in src/intro.c):
 * intro_pack3 <out.bin> <fps> <noise> <bin the sound is taken from> <no-strip.png>... -- <pt>... -- <en>... -- <tr>...
 * The first pictures have no texts that change with the language; a language's stream holds only the tiles that differ from them.
 * A language with fewer pictures than the first: from there on its texts stay as they are.
 * <noise> "2,1": besides, a value may be 1 away from the true one when that makes it follow from its neighbours: nobody sees it, and
 * the grain of a soft picture, most of the file, goes away (the gold's and the ruby's scenes).
 * Only where there is texture, 25 or more between the values of a tile; "2,1,0": everywhere.
 * Build: gcc -O2 tools/intro_pack3.c -lz -o intro_pack3 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
enum { W = 1920, H = 1080, T = 16, TX = 120, TY = 68 };
static void die(const char *m, const char *a) { fprintf(stderr, "%s: %s\n", m, a); exit(1); }
static uint8_t *slurp(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    if (!f) die("cannot read", p);
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 1);
    if (!b || fread(b, 1, *n, f) != *n) die("short read", p);
    fclose(f);
    return b;
}
static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t le(const uint8_t *p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
/* 8-bit RGB or RGBA, not interlaced -> BGRA */
static uint8_t *png(const char *path, int *h)
{
    size_t n, zn = 0;
    uint8_t *b = slurp(path, &n), *z = malloc(n);
    if (n < 40 || memcmp(b, "\x89PNG\r\n\x1a\n", 8) || be(b + 16) != W || b[24] != 8 || (b[25] != 2 && b[25] != 6) || b[28]) die("not a picture I can read", path);
    *h = (int)be(b + 20);
    int bpp = b[25] == 6 ? 4 : 3, st = W * bpp;
    for (size_t o = 8; o + 12 <= n; ) {
        size_t l = be(b + o);
        if (l > n - o - 12) die("cut short", path);
        if (!memcmp(b + o + 4, "IDAT", 4)) memcpy(z + zn, b + o + 8, l), zn += l;
        o += l + 12;
    }
    uLongf rn = (uLongf)(st + 1) * *h;
    uint8_t *r = malloc(rn), *out = malloc((size_t)W * *h * 4);
    if (uncompress(r, &rn, z, zn) != Z_OK || rn != (uLongf)(st + 1) * *h) die("bad picture data", path);
    for (int y = 0; y < *h; y++) {
        uint8_t *c = r + (size_t)y * (st + 1) + 1, *u = y ? c - st - 1 : NULL;
        int f = c[-1];
        for (int i = 0; i < st; i++) {
            int a = i >= bpp ? c[i - bpp] : 0, p = u ? u[i] : 0, q = u && i >= bpp ? u[i - bpp] : 0, v = 0;
            if (f == 1) v = a; else if (f == 2) v = p; else if (f == 3) v = (a + p) / 2;
            else if (f == 4) { int e = a + p - q, x = abs(e - a), k = abs(e - p), m = abs(e - q); v = x <= k && x <= m ? a : k <= m ? p : q; }
            c[i] = (uint8_t)(c[i] + v);
        }
        for (int x = 0; x < W; x++) {
            uint8_t *o = out + ((size_t)y * W + x) * 4;
            o[0] = c[x * bpp + 2]; o[1] = c[x * bpp + 1]; o[2] = c[x * bpp]; o[3] = 255;
        }
    }
    free(b); free(z); free(r);
    return out;
}
static uint8_t *zo[4]; static size_t zl[4], zc[4];
static void put(z_stream *s, int q, const void *p, size_t n, int fl)
{
#define zout zo[q]
#define zlen zl[q]
#define zcap zc[q]
    s->next_in = (Bytef *)(uintptr_t)p; s->avail_in = (uInt)n;
    do {
        if (zcap - zlen < 1 << 20) { zcap += 8 << 20; zout = realloc(zout, zcap); if (!zout) die("memory", ""); }
        s->next_out = zout + zlen; s->avail_out = 1 << 20;
        deflate(s, fl);
        zlen += (1 << 20) - s->avail_out;
    } while (s->avail_out == 0);
}
#undef zout
#undef zlen
#undef zcap
static int texture = 25; /* this much between the values of a tile is texture */
static int near_by; /* how far from the true value, where there is texture: in a soft sky the steps could be seen */
static int busy(const uint8_t *f, int t)
{
    int x = t % TX * T, y = t / TX * T, th = H - y < T ? H - y : T;
    for (int k = 0; k < 3; k++) {
        int lo = 255, hi = 0;
        for (int j = 0; j < th; j++) for (int i = 0; i < T; i++) { int v = f[((size_t)(y + j) * W + x + i) * 4 + k]; if (v < lo) lo = v; if (v > hi) hi = v; }
        if (hi - lo >= texture) return 1;
    }
    return 0;
}
static int differs(const uint8_t *a, const uint8_t *b, int t, int noise)
{
    if (near_by && busy(a, t)) noise += near_by;
    int x = t % TX * T, y = t / TX * T, th = H - y < T ? H - y : T;
    for (int j = 0; j < th; j++) {
        size_t q = ((size_t)(y + j) * W + x) * 4;
        for (int i = 0; i < T * 4; i++) if (abs(a[q + i] - b[q + i]) > noise) return 1;
    }
    return 0;
}
static void take(uint8_t *to, const uint8_t *from, int t)
{
    int x = t % TX * T, y = t / TX * T, th = H - y < T ? H - y : T;
    for (int j = 0; j < th; j++) { size_t q = ((size_t)(y + j) * W + x) * 4; memcpy(to + q, from + q, T * 4); }
}
static size_t tile(uint8_t *o, uint8_t *f, int t) /* f becomes what the console will show */
{
    int x0 = t % TX * T, y0 = t / TX * T, th = H - y0 < T ? H - y0 : T;
    uint8_t *s = o;
    *o++ = (uint8_t)t; *o++ = (uint8_t)(t >> 8);
    const int nb = near_by && busy(f, t) ? near_by : 0, st = 2 * nb + 1;
    for (int k = 0; k < 3; k++)
        for (int y = 0; y < th; y++)
            for (int x = 0; x < T; x++) {
#define P(X, Y) f[((size_t)(y0 + (Y)) * W + x0 + (X)) * 4 + k]
                int g = 0;
                if (y && x) { int a = P(x - 1, y), b = P(x, y - 1), c = P(x - 1, y - 1), lo = a < b ? a : b, hi = a < b ? b : a; g = c >= hi ? lo : c <= lo ? hi : a + b - c; }
                else if (x) g = P(x - 1, y);
                else if (y) g = P(x, y - 1);
                int d = P(x, y) - g;
                d = (d >= 0 ? (d + nb) / st : -((nb - d) / st)) * st;
                if (g + d < 0 || g + d > 255) d = P(x, y) - g;
                P(x, y) = (uint8_t)(g + d);
                *o++ = (uint8_t)d;
            }
    return (size_t)(o - s);
}
typedef struct { char **v; int n, at, k, h; uint8_t *p; } src_t;
static const uint8_t *next(src_t *s) /* the next frame, or NULL */
{
    if (s->p && s->k >= s->h / H) { free(s->p); s->p = NULL; }
    if (!s->p) {
        if (s->at >= s->n) return NULL;
        s->p = png(s->v[s->at++], &s->h);
        s->k = 0;
        if (s->h % H) die("height is not whole frames", s->v[s->at - 1]);
    }
    return s->p + (size_t)s->k++ * W * H * 4;
}
int main(int argc, char **argv)
{
    if (argc < 12) die("usage", "see the top of this file");
    int noise = atoi(argv[3]), frames = 0, q = 0;
    size_t an, most = 0, total = 0, ntext = 0;
    uint8_t *old = slurp(argv[4], &an);
    if (strchr(argv[3], ',')) sscanf(strchr(argv[3], ','), ",%d,%d", &near_by, &texture);
    if (an < 36 || memcmp(old, "PSDMINT2", 8) || le(old + 24) > an - 36) die("not an intro", argv[4]);
    src_t s[4] = { { argv + 5, 0, 0, 0, 0, NULL } };
    for (int a = 5; a < argc; a++) {
        if (!strcmp(argv[a], "--")) { if (++q > 3) die("too many", "--"); s[q].v = argv + a + 1; continue; }
        s[q].n++;
    }
    if (q != 3) die("needs", "four groups");
    uint8_t *cur[4], *tl = malloc(TX * TY * (2 + T * T * 3) + 2), *ch = malloc(TX * TY), *own = calloc(TX * TY, 4);
    z_stream z[4];
    memset(z, 0, sizeof(z));
    for (int i = 0; i < 4; i++) { cur[i] = calloc(W * H, 4); deflateInit2(&z[i], 9, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY); }
    for (const uint8_t *f; (f = next(&s[0])) != NULL; frames++) {
        size_t o = 2, cnt = 0;
        for (int t = 0; t < TX * TY; t++) {
            ch[t] = !frames || differs(f, cur[0], t, noise);
            if (!ch[t]) continue;
            take(cur[0], f, t);
            o += tile(tl + o, cur[0], t);
            cnt++;
        }
        tl[0] = (uint8_t)cnt; tl[1] = (uint8_t)(cnt >> 8);
        put(&z[0], 0, tl, o, Z_NO_FLUSH);
        if (frames) { total += cnt; if (cnt > most) most = cnt; }
        for (int l = 1; l < 4; l++) {
            const uint8_t *g = next(&s[l]);
            o = 2, cnt = 0;
            for (int t = 0; t < TX * TY; t++) {
                if (ch[t]) take(cur[l], cur[0], t);
                if (!g) { if (ch[t] && own[(l - 1) * TX * TY + t]) die("the picture moves behind a text that has no more pictures", argv[1]); continue; }
                if (!differs(g, cur[l], t, noise)) continue;
                take(cur[l], g, t);
                o += tile(tl + o, cur[l], t);
                cnt++;
                own[(l - 1) * TX * TY + t] = differs(cur[l], cur[0], t, noise) != 0;
            }
            ntext += cnt;
            tl[0] = (uint8_t)cnt; tl[1] = (uint8_t)(cnt >> 8);
            put(&z[l], l, tl, o, Z_NO_FLUSH);
        }
    }
    for (int i = 0; i < 4; i++) put(&z[i], i, NULL, 0, Z_FINISH);
    FILE *f = fopen(argv[1], "wb");
    if (!f) die("cannot write", argv[1]);
    uint32_t hd[10] = { W, H, (uint32_t)frames, (uint32_t)atoi(argv[2]), T, le(old + 28), (uint32_t)zl[0], (uint32_t)zl[1], (uint32_t)zl[2], (uint32_t)zl[3] };
    size_t al = an - 36 - le(old + 24);
    int ok = fwrite("PSDMINT3", 1, 8, f) == 8 && fwrite(hd, 4, 10, f) == 10;
    for (int i = 0; i < 4; i++) ok = ok && fwrite(zo[i], 1, zl[i], f) == zl[i];
    ok = ok && fwrite(old + 36 + le(old + 24), 1, al, f) == al;
    if (fclose(f) || !ok) die("cannot write", argv[1]);
    printf("%s: %d frames, picture %zu + texts %zu %zu %zu + sound %zu bytes, tiles changed: %zu on average, %zu at most (texts %zu)\n", argv[1], frames, zl[0], zl[1], zl[2], zl[3], al, total / (size_t)(frames > 1 ? frames - 1 : 1), most, ntext);
    return 0;
}
