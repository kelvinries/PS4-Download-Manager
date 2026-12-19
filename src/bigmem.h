#ifndef BIGMEM_H
#define BIGMEM_H

/* A big block (a buffer, an archive's window): from 64 KB up straight from the system (mmap), since the daemon's
 * malloc has only a few MB in all (measured 11/12: 4 MB, biggest block 2 MB; mmap gave 1 GB); malloc otherwise or
 * when mmap fails. Not zeroed. Free it only with big_free. Inline, so it links anywhere. */

#include <stdlib.h>
#include <sys/mman.h>

#ifndef MAP_ANON
#define MAP_ANON MAP_ANONYMOUS
#endif

#define BIG_HEAD    32
/* 0.16.54: from 8 KB (was 64 KB). A daemon replaced many times finds the shared malloc heap empty (PayLoader keeps
 * what each one leaked until the PS4 restarts): with 0 MB left, every connection's TLS state (~19 KB) and URL
 * buffers (12 KB) failed and a 45 GB download could not open one (Kelvin, 19/12, the 8th daemon of the night). */
#define BIG_MAP_MIN (8 * 1024)

typedef struct { size_t n; int mapped; } big_head_t;

static inline void *big_alloc(size_t n)
{
    if (n > (size_t)-1 - BIG_HEAD) return NULL;
    size_t all = n + BIG_HEAD;
    unsigned char *p = NULL;
    int mapped = 0;
    if (all >= BIG_MAP_MIN) {
        void *m = mmap(NULL, all, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (m != MAP_FAILED) {
            p = (unsigned char *)m;
            mapped = 1;
        }
    }
    if (!p) p = (unsigned char *)malloc(all);
    if (!p) return NULL;
    big_head_t *h = (big_head_t *)p;
    h->n = all;
    h->mapped = mapped;
    return p + BIG_HEAD;
}

static inline void big_free(void *q)
{
    if (!q) return;
    unsigned char *p = (unsigned char *)q - BIG_HEAD;
    big_head_t *h = (big_head_t *)p;
    if (h->mapped) munmap(p, h->n);
    else free(p);
}

#endif /* BIGMEM_H */
