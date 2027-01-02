/* Reads a theme's intro with the app's own decoder and compares every frame with the pictures it was made from:
 * intro_check <bin> <0 pt|1 en|2 tr> <most a colour may differ> <strip.png>...
 * With fewer pictures than frames, only the first ones are compared. */
#define main pack_main
#include "intro_pack3.c" /* for its PNG reader */
#undef main
#include "intro.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
int main(int c, char **v)
{
    if (c < 4) return 2;
    FILE *f = fopen(v[1], "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    unsigned char *b = malloc((size_t)n);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    intro_t *in = intro_open(b, (size_t)n, atoi(v[2]));
    if (!in) return puts("not opened"), 1;
    int w, h, k, fps, i = 0, worst = 0, seen = 0;
    double first = 0, slow = 0, sum = 0;
    intro_info(in, &w, &h, &k, &fps);
    src_t src = { v + 4, c - 4, 0, 0, 0, NULL };
    for (const uint32_t *q;; i++) {
        struct timespec x, y;
        clock_gettime(CLOCK_MONOTONIC, &x);
        q = intro_next(in);
        clock_gettime(CLOCK_MONOTONIC, &y);
        double m = (double)(y.tv_sec - x.tv_sec) * 1e3 + (double)(y.tv_nsec - x.tv_nsec) / 1e6;
        if (!q) break;
        if (!i) first = m; else { sum += m; if (m > slow) slow = m; }
        const uint8_t *o = next(&src);
        for (size_t p = 0; o && p < (size_t)w * (size_t)h; p++)
            for (int j = 0; j < 3; j++) {
                int d = abs((int)(q[p] >> (j * 8) & 255) - o[p * 4 + (size_t)j]);
                if (d > worst) worst = d;
            }
        seen += o != NULL;
    }
    printf("%s [%s]: %d of %d frames, %d compared, biggest difference %d, first %.1f ms, then %.1f on average, %.1f at most\n", v[1], v[2], i, k, seen, worst, first, sum / (i > 1 ? i - 1 : 1), slow);
    return i != k || worst > atoi(v[3]);
}
