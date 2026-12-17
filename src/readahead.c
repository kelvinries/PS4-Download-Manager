#include "bigmem.h"
#include "readahead.h"
#include "log.h"
#include "util.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Two buffers: the background thread fills one (or both, if the caller is slow) while the caller is
 * served from the other. "ended" is set once the end or a failure has been reported once, so a stream
 * that is read past its end keeps returning 0 rather than touching the thread or the buffers again. */
typedef struct {
    bs_t b;
    bs_t *src;
    pthread_t th;
    pthread_mutex_t lock;
    pthread_cond_t cond;
    uint8_t *buf[2];
    size_t cap, have[2], pos;
    int full[2];
    int take, fill;
    int stop, done, fail, ended, started;
    int err_code;
    char err[96];
} ra_t;

static void *producer(void *arg)
{
    ra_t *r = arg;
    for (;;) {
        pthread_mutex_lock(&r->lock);
        while (!r->stop && r->full[r->fill]) pthread_cond_wait(&r->cond, &r->lock);
        int stop = r->stop, slot = r->fill;
        pthread_mutex_unlock(&r->lock);
        if (stop) return NULL;
        long got = r->src->read(r->src, r->buf[slot], r->cap);
        pthread_mutex_lock(&r->lock);
        if (got < 0) {
            r->fail = 1;
            r->err_code = r->src->code;
            snprintf(r->err, sizeof(r->err), "%s", r->src->err);
        }
        r->have[slot] = got > 0 ? (size_t)got : 0;
        r->full[slot] = 1;
        if (got <= 0) r->done = 1;
        else r->fill ^= 1;
        pthread_cond_broadcast(&r->cond);
        int finished = got <= 0;
        pthread_mutex_unlock(&r->lock);
        if (finished) return NULL;
    }
}

static long ra_read(bs_t *b, uint8_t *out, size_t n)
{
    ra_t *r = (ra_t *)b;
    if (n == 0) return 0;
    pthread_mutex_lock(&r->lock);
    if (r->ended) {
        int fail = r->fail;
        if (fail) {
            b->code = r->err_code;
            memcpy(b->err, r->err, sizeof(b->err));
        }
        pthread_mutex_unlock(&r->lock);
        return fail ? -1 : 0;
    }
    while (!r->full[r->take]) pthread_cond_wait(&r->cond, &r->lock);
    int slot = r->take;
    if (r->have[slot] == 0 && r->done) {
        r->ended = 1;
        int fail = r->fail;
        if (fail) {
            b->code = r->err_code;
            memcpy(b->err, r->err, sizeof(b->err));
        }
        pthread_mutex_unlock(&r->lock);
        return fail ? -1 : 0;
    }
    size_t avail = r->have[slot] - r->pos, k = avail < n ? avail : n;
    const uint8_t *from = r->buf[slot] + r->pos;
    pthread_mutex_unlock(&r->lock); /* the slot's bytes stay put until this thread frees it, below */
    memcpy(out, from, k);
    r->pos += k;
    if (r->pos == r->have[slot]) {
        pthread_mutex_lock(&r->lock);
        r->full[slot] = 0;
        r->pos = 0;
        r->take ^= 1;
        pthread_cond_broadcast(&r->cond);
        pthread_mutex_unlock(&r->lock);
    }
    return (long)k;
}

static void ra_close(bs_t *b)
{
    ra_t *r = (ra_t *)b;
    if (r->started) {
        pthread_mutex_lock(&r->lock);
        r->stop = 1;
        pthread_cond_broadcast(&r->cond);
        pthread_mutex_unlock(&r->lock);
        pthread_join(r->th, NULL);
    }
    bs_close(r->src);
    pthread_mutex_destroy(&r->lock);
    pthread_cond_destroy(&r->cond);
    big_free(r->buf[0]);
    big_free(r->buf[1]);
    free(r);
}

bs_t *readahead_open(bs_t *src, size_t chunk)
{
    if (!src || chunk == 0) return src;
    ra_t *r = calloc(1, sizeof(*r));
    if (!r) return src;
    r->cap = chunk;
    r->buf[0] = big_alloc(chunk);
    r->buf[1] = big_alloc(chunk);
    if (!r->buf[0] || !r->buf[1] || pthread_mutex_init(&r->lock, NULL) != 0) {
        big_free(r->buf[0]);
        big_free(r->buf[1]);
        free(r);
        return src;
    }
    if (pthread_cond_init(&r->cond, NULL) != 0) {
        pthread_mutex_destroy(&r->lock);
        big_free(r->buf[0]);
        big_free(r->buf[1]);
        free(r);
        return src;
    }
    r->src = src;
    r->b.read = ra_read;
    r->b.close = ra_close;
    if (!thread_start(&r->th, producer, r, "extract read-ahead")) {
        log_line("readahead: could not start: extracting without it");
        pthread_mutex_destroy(&r->lock);
        pthread_cond_destroy(&r->cond);
        big_free(r->buf[0]);
        big_free(r->buf[1]);
        free(r);
        return src;
    }
    r->started = 1;
    return &r->b;
}
