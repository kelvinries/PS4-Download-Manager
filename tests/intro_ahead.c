/* The intro's frames made ahead (src/intro.c): the same pictures as one by one, and played in real time by a decoder made
 * <slow> times slower, which ones are late. intro_ahead <bin> <lang> <slow x10> [the file it was
 * split from: the pictures are compared with that one's] */
#include <time.h>
#include <stdint.h>
static void slower(void);
#define AHEAD_MADE slower
#include "intro.c"
#include <stdio.h>
#include <unistd.h>
static double slow = 1;
static double now(void) { struct timespec x; clock_gettime(CLOCK_MONOTONIC, &x); return x.tv_sec * 1e3 + x.tv_nsec / 1e6; }
/* this thread's own work since the last time, slow - 1 times more of it */
static void slower(void)
{
    static __thread double last;
    struct timespec x;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &x);
    double t = x.tv_sec * 1e3 + x.tv_nsec / 1e6, d = (t - last) * (slow - 1);
    last = t;
    if (d > 0) usleep((unsigned)(d * 1000));
}
int main(int c, char **v)
{
    if (c < 4) return 2;
    FILE *f = fopen(v[1], "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    rewind(f);
    uint8_t *b = malloc((size_t)len);
    if (fread(b, 1, (size_t)len, f) != (size_t)len) return 2;
    int lang = atoi(v[2]), w, h, n, fps, bad = 0, i, tx, ty, T;
    /* 1: the same pictures; and closing in the middle */
    intro_t *p = c > 4 ? intro_open_file(fopen(v[4], "rb"), lang) : intro_open(b, (size_t)len, lang), *q = intro_open_file(f, lang);
    if (!p || !q) return puts("not opened"), 1;
    intro_info(p, &w, &h, &n, &fps);
    intro_changed(p, &tx, &ty, &T);
    size_t px = (size_t)w * h * 4;
    const uint32_t *pic;
    uint8_t *m0 = calloc((size_t)tx * ty, 1), *m1 = calloc((size_t)tx * ty, 1);
    intro_next(p);
    intro_next(q);
    ahead_t *a = ahead_open(q, 16u << 20);
    if (!a) return puts("no ahead"), 1;
    for (i = 1; (pic = ahead_next(a, m0, m1)) != NULL; i++) {
        const uint32_t *o = intro_next(p);
        if (!o || memcmp(o, pic, px)) bad++;
        for (int t = 0; o && t < tx * ty; t++) bad += p->changed[t] && !(m0[t] && m1[t]);
        memset(m0, 0, (size_t)tx * ty), memset(m1, 0, (size_t)tx * ty);
    }
    ahead_close(a);
    intro_close(p), intro_close(q);
    bad += i != n;
    for (int k = 0; k < 4; k++) {
        q = intro_open_file(fopen(v[1], "rb"), lang); /* also closed before the file is read */
        if (k == 3) { intro_close(q); continue; }
        intro_next(q);
        a = ahead_open(q, 16u << 20);
        for (int j = 0; j < k * 9; j++) ahead_next(a, m0, m1);
        ahead_close(a), intro_close(q);
    }
    /* 2: the clock */
    double t1 = now();
    q = intro_open_file(fopen(v[1], "rb"), lang);
    size_t s0, s1;
    intro_next(q);
    printf("first picture after %.0f ms; ", now() - t1);
    p = intro_open(b, (size_t)len, lang);
    int16_t *w0 = intro_audio(p, &s0), *w1 = intro_audio(q, &s1);
    bad += s0 != s1 || (s0 && memcmp(w0, w1, s0));
    free(w0), free(w1), intro_close(p);
    slow = atoi(v[3]) / 10.0;
    a = ahead_open(q, 16u << 20);
    double t0 = now(), worst = 0;
    int late = 0;
    for (i = 1; (pic = ahead_next(a, m0, m1)) != NULL; i++) {
        double due = t0 + i * 1000.0 / fps, d = now() - due;
        if (d > 4) late++;
        if (d > worst) worst = d;
        if (d < 0) usleep((unsigned)(-d * 1000));
    }
    ahead_close(a), intro_close(q);
    printf("%s: %s, %d frames, %d wrong; %.1fx slower: %d late, worst %.0f ms\n", bad ? "FAIL" : "ok", v[1], n, bad, slow, late, worst);
    free(m0), free(m1), free(b);
    return bad != 0;
}
