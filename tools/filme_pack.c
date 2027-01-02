/* filme_pack: makes the files that src/filme.c plays (the Anime theme).
 *   filme_pack clip <out.clip> <pictures in a piece> < raw RGBA 1920x1080 pictures
 *   filme_pack join <out.bin> <fps> <a.clip>...
 *   filme_pack check <file.bin> <clip> <picture> <out.ppm>: unpacks the clip as the console does, says how long it takes, saves one picture
 * Build: gcc -O2 -Isrc tools/filme_pack.c src/filme.c src/inflate.c -lz -lpthread -lm -o filme_pack */
#include "filme.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zlib.h>
enum { W = FILME_W, H = FILME_H, L = FILME_LINES };
static void die(const char *m) { fprintf(stderr, "filme_pack: %s\n", m); exit(1); }
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
typedef struct { uint8_t *b; size_t n, cap; } buf_t;
static void put(buf_t *b, int v) { if (b->n == b->cap) b->b = realloc(b->b, b->cap = b->cap * 2 + 65536); b->b[b->n++] = (uint8_t)v; }
static void to_yuv(const uint8_t *s, uint8_t *o)
{
    static float cb[W * L], cr[W * L];
    for (int y = 0; y < L; y++) for (int x = 0; x < W; x++) {
        const uint8_t *p = s + ((size_t)(y < H ? y : H - 1) * W + x) * 4;
        const float Y = .299f * p[0] + .587f * p[1] + .114f * p[2];
        o[y * W + x] = (uint8_t)(Y + .5f); cb[y * W + x] = (p[2] - Y) / 1.772f; cr[y * W + x] = (p[0] - Y) / 1.402f;
    }
    for (int k = 0; k < 2; k++) for (int y = 0; y < L / 2; y++) for (int x = 0; x < W / 2; x++) {
        const float *c = (k ? cr : cb) + y * 2 * W + x * 2, v = (c[0] + c[1] + c[W] + c[W + 1]) / 4 + 128.5f;
        o[W * L + k * W * L / 4 + y * W / 2 + x] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
}
static float COS[8][8];
static void fdct(const float *s, float *o)
{
    float t[64];
    for (int u = 0; u < 8; u++) for (int x = 0; x < 8; x++) { float v = 0; for (int y = 0; y < 8; y++) v += COS[u][y] * s[y * 8 + x]; t[u * 8 + x] = v; }
    for (int u = 0; u < 8; u++) for (int v = 0; v < 8; v++) { float q = 0; for (int x = 0; x < 8; x++) q += COS[v][x] * t[u * 8 + x]; o[u * 8 + v] = q; }
}
static void clip(const char *out, int piece)
{
    FILE *f = fopen(out, "wb");
    uint8_t *raw = malloc((size_t)W * H * 4), *in = malloc(FILME_BYTES), *now = malloc(FILME_BYTES);
    if (!f || !raw || !in || !now) die("memory");
    for (int u = 0; u < 8; u++) for (int x = 0; x < 8; x++) COS[u][x] = (u ? .5f : .35355339f) * cosf((2 * x + 1) * u * 3.14159265f / 16);
    buf_t l[4] = { 0 };
    uint8_t *z = malloc(64 << 20);
    z_stream s;
    int n = 0, open = 0;
    double err = 0;
    for (; fread(raw, 1, (size_t)W * H * 4, stdin) == (size_t)W * H * 4; n++) {
        const int first = n % piece == 0;
        to_yuv(raw, in);
        if (first) {
            if (open) { s.avail_in = 0; if (deflate(&s, Z_FINISH) != Z_STREAM_END) die("deflate"); uint32_t k = (uint32_t)(s.next_out - z); fwrite(&k, 4, 1, f); fwrite(z, 1, k, f); deflateEnd(&s); }
            memset(&s, 0, sizeof(s)); deflateInit2(&s, 9, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY); s.next_out = z; s.avail_out = 64 << 20; open = 1;
            memset(now, 128, FILME_BYTES);
        }
        for (int i = 0; i < 4; i++) l[i].n = 0;
        int skip = 0;
        size_t off = 0;
        for (int p = 0; p < 3; p++) {
            const int w = p ? W / 2 : W, h = p ? L / 2 : L;
            int dc = 0;
            for (int y = 0; y < h; y += 8) for (int x = 0; x < w; x += 8) {
                float a[64], c[64];
                uint8_t *o = now + off + (size_t)y * w + x;
                const uint8_t *q = in + off + (size_t)y * w + x;
                for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) a[j * 8 + i] = (float)q[j * w + i] - o[j * w + i];
                fdct(a, c);
                int lev[64], last = -1, vals = 0;
                for (int k = 0; k < 64; k++) {
                    const float v = c[filme_zig[k]] / filme_step(filme_zig[k], p > 0), m = fabsf(v) + (k ? first ? .42f : .36f : .5f);
                    lev[k] = (int)m * (v < 0 ? -1 : 1);
                }
                const int d0 = lev[0];
                if (first) { lev[0] -= dc; dc = d0; }
                for (int k = 0; k < 64; k++) if (lev[k]) { last = k; vals++; }
                if (first && (last >= 0 || d0) && !lev[0]) { vals++; if (last < 0) last = 0; } /* the first value is told even when it is the same as the block's before */
                int16_t cc[64] = { 0 }, d[64];
                if (last < 0) { skip++; continue; }
                {
                    while (skip >= 255) { put(&l[0], 255); skip -= 255; }
                    put(&l[0], skip); skip = 0;
                    put(&l[1], vals);
                    for (int k = 0, z0 = 0; k <= last; k++) {
                        if (!lev[k] && (!first || k)) { z0++; continue; }
                        put(&l[2], z0); z0 = 0;
                        const int v = lev[k] < 0 ? -lev[k] * 2 - 1 : lev[k] * 2;
                        if (v < 255) put(&l[3], v); else { put(&l[3], 255); put(&l[3], v & 255); put(&l[3], v >> 8); }
                    }
                }
                lev[0] = d0;
                for (int k = 0; k < 64; k++) { const int v = lev[k] * filme_step(filme_zig[k], p > 0); cc[filme_zig[k]] = (int16_t)(v > 4095 ? 4095 : v < -4096 ? -4096 : v); }
                int top = 0;
                for (int k = 1; k < 64; k++) top |= lev[k];
                if (top) filme_idct(cc, d); else for (int k = 0; k < 64; k++) d[k] = (int16_t)(((((cc[0] * 5793 + 1024) >> 11) * 5793) + 65536) >> 17);
                for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) { const int v = o[j * w + i] + d[j * 8 + i]; o[j * w + i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
            }
            off += (size_t)w * h;
        }
        skip += 1; while (skip >= 255) { put(&l[0], 255); skip -= 255; } put(&l[0], skip); /* past the last block: the end mark */
        for (size_t i = 0; i < (size_t)W * H; i++) { const int e = in[i] - now[i]; err += e * e; }
        uint32_t h[4];
        for (int i = 0; i < 4; i++) h[i] = (uint32_t)l[i].n;
        s.next_in = (Bytef *)h; s.avail_in = 16; deflate(&s, Z_NO_FLUSH);
        for (int i = 0; i < 4; i++) { s.next_in = l[i].b; s.avail_in = (uInt)l[i].n; deflate(&s, Z_NO_FLUSH); }
    }
    if (!n) die("no pictures");
    s.avail_in = 0; if (deflate(&s, Z_FINISH) != Z_STREAM_END) die("deflate");
    uint32_t k = (uint32_t)(s.next_out - z), end[3] = { 0, (uint32_t)n, (uint32_t)piece };
    fwrite(&k, 4, 1, f); fwrite(z, 1, k, f); fwrite(end, 4, 3, f);
    printf("%s: %d pictures, %ld KB each, %.1f dB\n", out, n, ftell(f) / 1024 / n, 10 * log10(65025.0 * W * H * n / (err + 1)));
    if (fclose(f)) die("not written");
}
static void join(char **v, int c)
{
    FILE *o = fopen(v[0], "wb");
    uint32_t h[6] = { W, H, (uint32_t)atoi(v[1]), 0, (uint32_t)(c - 2), 0 }, frames[FILME_CLIPS], at[8192], *len = at;
    uint8_t *b[FILME_CLIPS];
    if (c - 2 > FILME_CLIPS || !o) die("join");
    for (int i = 0; i < c - 2; i++) {
        FILE *f = fopen(v[i + 2], "rb"); if (!f) die(v[i + 2]);
        fseek(f, 0, SEEK_END); size_t n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); b[i] = malloc(n); if (fread(b[i], 1, n, f) != n) die("read"); fclose(f);
        uint32_t k; size_t p = 0;
        for (;;) { memcpy(&k, b[i] + p, 4); if (!k) break; len[2 * h[5]++ + 1] = k; p += 4 + k; }
        memcpy(&frames[i], b[i] + p + 4, 4); memcpy(&k, b[i] + p + 8, 4); if (h[3] && h[3] != k) die("pieces differ"); h[3] = k;
    }
    uint32_t pos = 32 + 4 * h[4] + 8 * h[5];
    for (uint32_t i = 0; i < h[5]; i++) { at[2 * i] = pos; pos += at[2 * i + 1]; }
    fwrite("PSDFILM1", 1, 8, o); fwrite(h, 4, 6, o); fwrite(frames, 4, h[4], o); fwrite(at, 8, h[5], o);
    for (uint32_t i = 0; i < h[4]; i++) { uint32_t k; size_t p = 0; for (;;) { memcpy(&k, b[i] + p, 4); if (!k) break; fwrite(b[i] + p + 4, 1, k, o); p += 4 + k; } }
    printf("%s: %u clips, %u pieces, %u MB\n", v[0], h[4], h[5], pos >> 20);
    if (fclose(o)) die("not written");
}
static uint8_t *pic[600]; static int base;
static uint8_t *dst(void *a, int k) { (void)a; return pic[base + k] ? pic[base + k] : (pic[base + k] = malloc(FILME_BYTES)); }
static void made(void *a, int k) { (void)a; (void)k; }
int main(int c, char **v)
{
    if (c == 4 && !strcmp(v[1], "clip")) clip(v[2], atoi(v[3]));
    else if (c > 4 && !strcmp(v[1], "join")) join(v + 2, c - 2);
    else if (c == 6 && !strcmp(v[1], "check")) {
        filme_t *m = filme_open(v[2]); volatile int stop = 0; if (!m) die("not a film");
        const int k = atoi(v[3]), want = atoi(v[4]); double t = ms();
        for (int i = 0; i < filme_pieces(m, k); i++) { base = i * m->piece; if (!filme_piece(m, k, i, dst, made, NULL, &stop)) die("broken"); }
        printf("clip %d: %.1f ms a picture", k, (ms() - t) / m->frames[k]);
        uint32_t *o = malloc((size_t)W * H * 4); t = ms(); filme_rgb(pic[want], NULL, 0, 0, H, o); printf(", to the screen %.1f ms", ms() - t);
        uint32_t *q = malloc((size_t)W * H * 4); t = ms(); filme_rgb(pic[want], pic[0], 100, 0, H, q); printf(", melting %.1f ms\n", ms() - t);
        FILE *f = fopen(v[5], "wb"); fprintf(f, "P6 %d %d 255\n", W, H); for (int i = 0; i < W * H; i++) { fputc(o[i] >> 16, f); fputc(o[i] >> 8, f); fputc(o[i], f); } fclose(f);
    } else die("clip, join or check");
    return 0;
}
