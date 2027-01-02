#include "intro.h"

#include "bs.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define PARTS 8 /* most parts of a file */

/* A file read by a thread of its own: first the beginning of each part of the picture, then the end (the texts and the sound are
 * there), then the rest */
typedef struct { size_t from, to, ready; } span_t;
typedef struct {
    FILE *f;
    uint8_t *bin;
    size_t len;
    span_t part[PARTS + 1]; /* the picture's parts, then the end; ready: [from, ready) */
    int parts;
    int stop, over;
    pthread_t th;
    pthread_mutex_t mu;
    pthread_cond_t cv;
} load_t;

/* waits until something at p is read; how many of the n bytes are there, 0 when the file could not be read */
static size_t load_wait(load_t *l, const uint8_t *p, size_t n)
{
    if (!l->parts) return n; /* the first intro's file is read whole: nothing to wait for (0.0.160 waited for ever, and the TV with it) */
    size_t at = (size_t)(p - l->bin), k;
    const span_t *s = l->part;
    while (s < l->part + l->parts && at >= s->to) s++;
    pthread_mutex_lock(&l->mu);
    for (;;) {
        k = at >= s->from && at < s->ready ? s->ready - at : 0;
        if (k || l->over) break;
        pthread_cond_wait(&l->cv, &l->mu);
    }
    pthread_mutex_unlock(&l->mu);
    return k < n ? k : n;
}

/* A stream over bytes in memory, for the inflater */
typedef struct {
    bs_t b;
    const uint8_t *p;
    size_t left;
    load_t *load; /* NULL: all there */
} mem_bs_t;

static long mem_read(bs_t *s, uint8_t *buf, size_t n)
{
    mem_bs_t *m = (mem_bs_t *)s;
    if (n > m->left) n = m->left;
    if (n && m->load && !(n = load_wait(m->load, m->p, n))) return -1;
    memcpy(buf, m->p, n);
    m->p += n;
    m->left -= n;
    return (long)n;
}

static void mem_close(bs_t *s)
{
    free(s);
}

static bs_t *mem_open(const uint8_t *p, size_t n, load_t *load)
{
    mem_bs_t *m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->b.read = mem_read;
    m->b.close = mem_close;
    m->p = p;
    m->left = n;
    m->load = load;
    return &m->b;
}

static void load_close(load_t *l);

struct intro {
    int w, h, frames, fps, done, tile, tx, ty;
    uint8_t *changed;
    const uint8_t *audio_z;
    size_t audio_zlen, pcm_len;
    bs_t *video[PARTS];
    bs_t *text[PARTS]; /* PSDMINT3 and 4: the tiles of this language's texts, over the common picture */
    int v3, parts;     /* frame f is in part f % parts */
    size_t most;       /* PSDMINT4: the most tiles of a frame after the first */
    uint32_t *cur;   /* the frame so far */
    uint8_t *buf;    /* one tile's pixels */
    load_t *load;    /* intro_open_file */
};

static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bs_t *stream(const uint8_t *p, size_t n, load_t *load)
{
    bs_t *m = mem_open(p, n, load), *z = m ? inflate_open(m) : NULL;
    if (!z && m) bs_close(m);
    return z;
}

/* The themes' intros. tools/intro_pack3.c: "PSDMINT3", then u32: width, height, frames, fps, tile, pcm bytes, and the lengths of
 * four streams: the picture, then the texts in pt, en, tr; the streams; the sound. tools/intro_split.py: "PSDMINT4", the same with
 * the frames dealt in turn to several parts: after pcm bytes, how many parts and the most tiles of a frame; then the lengths of
 * the picture's parts, then pt's, en's, tr's.
 * Where each stream is: at[0 .. 4 x parts], the last one the sound's. 0 when it is not such a file */
#define HEAD_MAX (40 + 16 * PARTS)
static int layout(const uint8_t *bin, size_t len, size_t *at, int *parts)
{
    int four = len >= 40 && !memcmp(bin, "PSDMINT4", 8);
    if (!four && (len < 48 || memcmp(bin, "PSDMINT3", 8))) return 0;
    uint32_t k = four ? u32(bin + 32) : 1, lens = four ? 40 : 32;
    if (!k || k > PARTS || len < lens + 16 * k) return 0;
    at[0] = lens + 16 * k;
    for (uint32_t i = 0; i < 4 * k; i++) {
        uint32_t l = u32(bin + lens + 4 * i);
        if (l > len - at[i]) return 0;
        at[i + 1] = at[i] + l;
    }
    *parts = (int)k;
    return 1;
}

static intro_t *open3(const uint8_t *bin, size_t len, int lang, load_t *load)
{
    size_t at[4 * PARTS + 1];
    int k;
    if (!layout(bin, len, at, &k)) return NULL;
    uint32_t w = u32(bin + 8), h = u32(bin + 12), n = u32(bin + 16), fps = u32(bin + 20), t = u32(bin + 24);
    if (!w || !h || w > 1920 || h > 1080 || !n || !fps || fps > 60 || !t || t > 64) return NULL;
    intro_t *in = calloc(1, sizeof(*in));
    if (!in) return NULL;
    in->v3 = 1;
    in->parts = k;
    in->w = (int)w, in->h = (int)h, in->frames = (int)n, in->fps = (int)fps, in->tile = (int)t;
    in->tx = (int)((w + t - 1) / t), in->ty = (int)((h + t - 1) / t);
    in->most = bin[7] == '4' ? u32(bin + 36) : 0;
    if (in->most > 2 * (size_t)in->tx * in->ty) in->most = 0;
    in->pcm_len = u32(bin + 28);
    in->audio_z = bin + at[4 * k];
    in->audio_zlen = len - at[4 * k];
    in->cur = calloc((size_t)w * h, 4);
    in->buf = malloc((size_t)t * t * 4);
    in->changed = calloc((size_t)in->tx * in->ty, 1);
    lang = lang < 0 || lang > 2 ? 1 : lang;
    int ok = in->cur && in->buf && in->changed;
    for (int i = 0; i < k && ok; i++) {
        int x = (1 + lang) * k + i;
        in->video[i] = stream(bin + at[i], at[i + 1] - at[i], load);
        in->text[i] = stream(bin + at[x], at[x + 1] - at[x], load);
        ok = in->video[i] && in->text[i];
    }
    if (!ok) {
        intro_close(in);
        return NULL;
    }
    return in;
}

/* how many tiles the next frame of a stream has; -1: it ended */
static int tile_count(bs_t *s)
{
    uint8_t c[2];
    return bs_read_full(s, c, 2) == 2 ? c[0] | c[1] << 8 : -1;
}

/* a tile's place and size in the picture */
typedef struct { int x, y, w, h; } rect_t;
static rect_t tile_rect(const intro_t *in, int idx)
{
    int T = in->tile, x = idx % in->tx * T, y = idx / in->tx * T;
    return (rect_t){ x, y, in->w - x < T ? in->w - x : T, in->h - y < T ? in->h - y : T };
}

/* the next tile of a stream, into buf: each colour apart, each value as the difference from what its neighbours suggest. Its
 * number, or -1 */
static int tile_read(const intro_t *in, bs_t *s, uint8_t *buf)
{
    uint8_t c2[2];
    if (bs_read_full(s, c2, 2) != 2) return -1;
    int idx = c2[0] | c2[1] << 8;
    if (idx >= in->tx * in->ty) return -1;
    rect_t q = tile_rect(in, idx);
    int tw = q.w, th = q.h;
    size_t n = (size_t)tw * th * 3;
    if (bs_read_full(s, buf, n) != (long)n) return -1;
    for (int k = 0; k < 3; k++) {
        uint8_t *p = buf + (size_t)k * tw * th;
        for (int x = 1; x < tw; x++) p[x] = (uint8_t)(p[x] + p[x - 1]);
        for (int y = 1; y < th; y++) {
            p += tw;
            const uint8_t *up = p - tw;
            int c = up[0], a = p[0] = (uint8_t)(p[0] + c);
            for (int x = 1; x < tw; x++) { /* the middle one of left, above and left + above - corner; without jumps: they cannot be foreseen */
                const int b = up[x], lo = a < b ? a : b, hi = a < b ? b : a, m = a + b - c, g = m < lo ? lo : m > hi ? hi : m;
                a = p[x] = (uint8_t)(p[x] + g);
                c = b;
            }
        }
    }
    return idx;
}

static void tile_put(const intro_t *in, int idx, const uint8_t *buf, uint32_t *o, int stride)
{
    rect_t q = tile_rect(in, idx);
    const uint8_t *b = buf, *g = b + (size_t)q.w * q.h, *r = g + (size_t)q.w * q.h;
    for (int y = 0; y < q.h; y++, o += stride)
        for (int x = 0; x < q.w; x++) o[x] = 0xff000000u | (uint32_t)*r++ << 16 | (uint32_t)*g++ << 8 | *b++;
}

/* one frame's tiles of a stream, onto the picture */
static int tiles3(intro_t *in, bs_t *s)
{
    int count = tile_count(s);
    for (int i = 0; i < count; i++) {
        int idx = tile_read(in, s, in->buf);
        if (idx < 0) return 0;
        rect_t q = tile_rect(in, idx);
        tile_put(in, idx, in->buf, in->cur + (size_t)q.y * in->w + q.x, in->w);
        in->changed[idx] = 1;
    }
    return count >= 0;
}

#define LOAD_STEP (256u << 10)

/* [from, to) in steps; ready is moved as it comes. 0 when it cannot be read or is no longer wanted */
static int load_part(load_t *l, size_t from, size_t to, size_t *ready)
{
    if (fseek(l->f, (long)from, SEEK_SET) != 0) return 0;
    while (from < to) {
        size_t n = to - from < LOAD_STEP ? to - from : LOAD_STEP;
        int ok = fread(l->bin + from, 1, n, l->f) == n;
        from += n;
        pthread_mutex_lock(&l->mu);
        if (ok && ready) *ready = from;
        ok = ok && !l->stop;
        pthread_cond_broadcast(&l->cv);
        pthread_mutex_unlock(&l->mu);
        if (!ok) return 0;
    }
    return 1;
}

static void *load_none(void *arg) { return arg; } /* nothing left to read */

static void *load_main(void *arg)
{
    load_t *l = arg;
    size_t first = (1u << 20) / (size_t)(l->parts - 1), step = 1u << 20; /* the first turn is short: every part is needed at once */
    int ok = 1, more = 1;
    for (int turn = 0; ok && more; turn++) {
        more = 0;
        for (int i = 0; i < l->parts && ok; i++) {
            span_t *s = &l->part[i];
            size_t left = s->to - s->ready, n = i == l->parts - 1 ? left : turn ? step : first;
            if (!left) continue;
            if (n > left) n = left;
            ok = load_part(l, s->ready, s->ready + n, &s->ready);
            more |= n < left;
        }
    }
    pthread_mutex_lock(&l->mu);
    l->over = 1;
    pthread_cond_broadcast(&l->cv);
    pthread_mutex_unlock(&l->mu);
    return NULL;
}

static void load_close(load_t *l)
{
    pthread_mutex_lock(&l->mu);
    l->stop = 1;
    pthread_mutex_unlock(&l->mu);
    pthread_join(l->th, NULL);
    pthread_cond_destroy(&l->cv);
    pthread_mutex_destroy(&l->mu);
    fclose(l->f);
    free(l->bin);
    free(l);
}

intro_t *intro_open_file(FILE *f, int lang)
{
    long n = -1;
    load_t *l = calloc(1, sizeof(*l));
    if (l && fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 48 && fseek(f, 0, SEEK_SET) == 0) l->bin = malloc((size_t)n);
    if (!l || !l->bin || fread(l->bin, 1, 48, f) != 48) goto bad;
    l->f = f;
    l->len = (size_t)n;
    int three = !memcmp(l->bin, "PSDMINT3", 8) || !memcmp(l->bin, "PSDMINT4", 8);
    size_t rest = (three && l->len > HEAD_MAX ? HEAD_MAX : l->len) - 48; /* the first intro: short, read whole */
    if (fread(l->bin + 48, 1, rest, f) != rest) goto bad;
    if (three) {
        size_t at[4 * PARTS + 1];
        int k;
        if (!layout(l->bin, l->len, at, &k)) goto bad;
        for (int i = 0; i < k; i++) l->part[i] = (span_t){ at[i], at[i + 1], at[i] };
        l->part[k] = (span_t){ at[k], l->len, at[k] };
        l->parts = k + 1;
    }
    pthread_mutex_init(&l->mu, NULL);
    pthread_cond_init(&l->cv, NULL);
    if (three ? pthread_create(&l->th, NULL, load_main, l) != 0 : pthread_create(&l->th, NULL, load_none, l) != 0) {
        pthread_cond_destroy(&l->cv);
        pthread_mutex_destroy(&l->mu);
        goto bad;
    }
    intro_t *in = three ? open3(l->bin, l->len, lang, l) : intro_open(l->bin, l->len, lang);
    if (in) in->load = l;
    else load_close(l);
    return in;
bad:
    if (l) free(l->bin);
    free(l);
    fclose(f);
    return NULL;
}

intro_t *intro_open(const uint8_t *bin, size_t len, int lang)
{
    if (bin && len >= 48 && (!memcmp(bin, "PSDMINT3", 8) || !memcmp(bin, "PSDMINT4", 8))) return open3(bin, len, lang, NULL);
    if (!bin || len < 36 || memcmp(bin, "PSDMINT2", 8)) return NULL;
    uint32_t w = u32(bin + 8), h = u32(bin + 12), n = u32(bin + 16), fps = u32(bin + 20), vlen = u32(bin + 24), plen = u32(bin + 28),
             t = u32(bin + 32);
    if (!w || !h || w > 1920 || h > 1080 || !n || !fps || fps > 60 || !t || t > 256 || vlen > len - 36) return NULL;
    intro_t *in = calloc(1, sizeof(*in));
    if (!in) return NULL;
    in->w = (int)w, in->h = (int)h, in->frames = (int)n, in->fps = (int)fps;
    in->tile = (int)t;
    in->tx = (int)((w + t - 1) / t), in->ty = (int)((h + t - 1) / t);
    in->audio_z = bin + 36 + vlen;
    in->audio_zlen = len - 36 - vlen;
    in->pcm_len = plen;
    in->cur = calloc((size_t)w * h, 4);
    in->buf = malloc((size_t)t * t * 4);
    in->changed = calloc((size_t)in->tx * in->ty, 1);
    bs_t *m = mem_open(bin + 36, vlen, NULL);
    in->parts = 1;
    in->video[0] = m ? inflate_open(m) : NULL;
    if (!in->video[0] && m) bs_close(m);
    if (!in->cur || !in->buf || !in->changed || !in->video[0]) {
        intro_close(in);
        return NULL;
    }
    return in;
}

void intro_info(const intro_t *in, int *w, int *h, int *frames, int *fps)
{
    *w = in->w, *h = in->h, *frames = in->frames, *fps = in->fps;
}

const uint32_t *intro_next(intro_t *in)
{
    uint8_t c2[2];
    if (in->v3) {
        if (in->done >= in->frames) return NULL;
        memset(in->changed, 0, (size_t)in->tx * in->ty);
        if (!tiles3(in, in->video[in->done % in->parts]) || !tiles3(in, in->text[in->done % in->parts])) return NULL;
        in->done++;
        return in->cur;
    }
    if (in->done >= in->frames || bs_read_full(in->video[0], c2, 2) != 2) return NULL;
    int count = c2[0] | c2[1] << 8, nt = in->tx * in->ty;
    memset(in->changed, 0, (size_t)nt);
    for (int i = 0; i < count; i++) {
        if (bs_read_full(in->video[0], c2, 2) != 2) return NULL;
        int idx = c2[0] | c2[1] << 8;
        if (idx >= nt) return NULL;
        int x0 = idx % in->tx * in->tile, y0 = idx / in->tx * in->tile;
        int tw = in->w - x0 < in->tile ? in->w - x0 : in->tile, th = in->h - y0 < in->tile ? in->h - y0 : in->tile;
        size_t n = (size_t)tw * th * 4;
        if (bs_read_full(in->video[0], in->buf, n) != (long)n) return NULL;
        for (int y = 0; y < th; y++) memcpy(in->cur + (size_t)(y0 + y) * in->w + x0, in->buf + (size_t)y * tw * 4, (size_t)tw * 4);
        in->changed[idx] = 1;
    }
    in->done++;
    return in->cur;
}

const uint8_t *intro_changed(const intro_t *in, int *tiles_x, int *tiles_y, int *tile)
{
    *tiles_x = in->tx, *tiles_y = in->ty, *tile = in->tile;
    return in->changed;
}

int16_t *intro_audio(intro_t *in, size_t *bytes)
{
    *bytes = 0;
    if (!in->pcm_len || !in->audio_zlen) return NULL;
    uint8_t *pcm = malloc(in->pcm_len);
    bs_t *m = mem_open(in->audio_z, in->audio_zlen, in->load);
    bs_t *z = m ? inflate_open(m) : NULL;
    if (!z && m) bs_close(m);
    long got = pcm && z ? bs_read_full(z, pcm, in->pcm_len) : -1;
    if (z) bs_close(z);
    if (got <= 0) {
        free(pcm);
        return NULL;
    }
    *bytes = (size_t)got & ~(size_t)3;
    return (int16_t *)pcm;
}

void intro_close(intro_t *in)
{
    if (!in) return;
    for (int i = 0; i < PARTS; i++) {
        if (in->video[i]) bs_close(in->video[i]);
        if (in->text[i]) bs_close(in->text[i]);
    }
    if (in->load) load_close(in->load);
    free(in->cur);
    free(in->buf);
    free(in->changed);
    free(in);
}

/* ---- frames made ahead: for each part of the file a thread and a ring of tiles, and how many of them each frame has */

#ifndef AHEAD_MADE
#define AHEAD_MADE() ((void)0) /* after each frame: the test makes the thread slower here */
#endif
#define AHEAD_FRAMES 64

typedef struct {
    const intro_t *in;
    bs_t *video, *text;
    pthread_t th;
    pthread_mutex_t mu;
    pthread_cond_t cv;
    uint32_t *px;  /* slots x tile x tile */
    uint16_t *idx; /* which tile each slot is */
    uint8_t *buf;
    size_t slots, head, used; /* used: of the frames waiting, and of the one being made */
    int count[AHEAD_FRAMES], fh, fn; /* the frames waiting */
    int go, stop, over, on;
} lane_t;

struct ahead {
    intro_t *in;
    int lanes, next; /* the lane of the next frame */
    lane_t lane[PARTS];
};

/* n more slots for the frame being made, which has mine already: where they begin, or -1 */
static long lane_room(lane_t *a, size_t mine, size_t n)
{
    if (mine + n > a->slots) return -1;
    pthread_mutex_lock(&a->mu);
    while (!a->stop && a->used + n > a->slots) pthread_cond_wait(&a->cv, &a->mu);
    long at = a->stop ? -1 : (long)((a->head + a->used) % a->slots);
    a->used += n;
    pthread_mutex_unlock(&a->mu);
    return at;
}

static void *lane_main(void *arg)
{
    lane_t *a = arg;
    size_t one = (size_t)a->in->tile * a->in->tile;
    pthread_mutex_lock(&a->mu);
    while (!a->go && !a->stop) pthread_cond_wait(&a->cv, &a->mu);
    int ok = !a->stop;
    pthread_mutex_unlock(&a->mu);
    while (ok) {
        size_t mine = 0;
        for (int s = 0; s < 2 && ok; s++) { /* the picture's tiles, then the texts': put in this order, the texts stay over */
            bs_t *from = s ? a->text : a->video;
            int n = tile_count(from);
            long at = n < 0 ? -1 : lane_room(a, mine, (size_t)n);
            ok = at >= 0;
            for (int i = 0; i < n && ok; i++) { /* these slots are free: the reader does not touch them yet */
                int t = tile_read(a->in, from, a->buf);
                if (!(ok = t >= 0)) break;
                tile_put(a->in, t, a->buf, a->px + (size_t)at * one, a->in->tile);
                a->idx[at] = (uint16_t)t;
                at = (size_t)at + 1 == a->slots ? 0 : at + 1;
            }
            if (ok) mine += (size_t)n;
        }
        if (!ok) break;
        AHEAD_MADE();
        pthread_mutex_lock(&a->mu);
        while (!a->stop && a->fn == AHEAD_FRAMES) pthread_cond_wait(&a->cv, &a->mu);
        ok = !a->stop;
        if (ok) a->count[(a->fh + a->fn++) % AHEAD_FRAMES] = (int)mine;
        pthread_cond_broadcast(&a->cv);
        pthread_mutex_unlock(&a->mu);
    }
    pthread_mutex_lock(&a->mu);
    a->over = 1;
    pthread_cond_broadcast(&a->cv);
    pthread_mutex_unlock(&a->mu);
    return NULL;
}

ahead_t *ahead_open(intro_t *in, size_t bytes)
{
    size_t one = (size_t)in->tile * in->tile * 4, nt = (size_t)in->tx * in->ty;
    if (!in->v3 || nt > 65535) return NULL;
    size_t slots = bytes / one / (size_t)in->parts, least = in->most ? in->most + in->most / 2 : 2 * nt; /* a whole frame must fit */
    if (slots < least) slots = least;
    ahead_t *a = calloc(1, sizeof(*a));
    if (!a) return NULL;
    a->in = in;
    a->next = in->done % in->parts;
    int ok = 1;
    for (; a->lanes < in->parts && ok; a->lanes++) {
        lane_t *l = &a->lane[a->lanes];
        l->in = in, l->video = in->video[a->lanes], l->text = in->text[a->lanes];
        l->slots = slots;
        l->px = malloc(slots * one);
        l->idx = malloc(slots * sizeof(*l->idx));
        l->buf = malloc(one);
        pthread_mutex_init(&l->mu, NULL);
        pthread_cond_init(&l->cv, NULL);
        l->on = l->px && l->idx && l->buf && pthread_create(&l->th, NULL, lane_main, l) == 0;
        ok = l->on;
    }
    if (!ok) { /* none has begun: the streams are as they were */
        ahead_close(a);
        return NULL;
    }
    for (int i = 0; i < a->lanes; i++) {
        pthread_mutex_lock(&a->lane[i].mu);
        a->lane[i].go = 1;
        pthread_cond_broadcast(&a->lane[i].cv);
        pthread_mutex_unlock(&a->lane[i].mu);
    }
    return a;
}

const uint32_t *ahead_next(ahead_t *h, uint8_t *mark0, uint8_t *mark1)
{
    intro_t *in = h->in;
    lane_t *a = &h->lane[h->next];
    size_t T = (size_t)in->tile;
    if (in->done >= in->frames) return NULL;
    pthread_mutex_lock(&a->mu);
    while (!a->fn && !a->over) pthread_cond_wait(&a->cv, &a->mu);
    int have = a->fn > 0, n = have ? a->count[a->fh] : 0;
    size_t at = a->head;
    pthread_mutex_unlock(&a->mu);
    if (!have) return NULL;
    for (int i = 0; i < n; i++, at = at + 1 == a->slots ? 0 : at + 1) {
        int t = a->idx[at];
        rect_t q = tile_rect(in, t);
        const uint32_t *o = a->px + at * T * T;
        for (int y = 0; y < q.h; y++) memcpy(in->cur + (size_t)(q.y + y) * in->w + q.x, o + (size_t)y * T, (size_t)q.w * 4);
        mark0[t] = mark1[t] = 1;
    }
    pthread_mutex_lock(&a->mu);
    a->head = at;
    a->used -= (size_t)n;
    a->fh = (a->fh + 1) % AHEAD_FRAMES;
    a->fn--;
    pthread_cond_broadcast(&a->cv);
    pthread_mutex_unlock(&a->mu);
    h->next = (h->next + 1) % h->lanes;
    in->done++;
    return in->cur;
}

void ahead_close(ahead_t *h)
{
    if (!h) return;
    for (int i = 0; i < h->lanes; i++) {
        pthread_mutex_lock(&h->lane[i].mu);
        h->lane[i].stop = 1;
        pthread_cond_broadcast(&h->lane[i].cv);
        pthread_mutex_unlock(&h->lane[i].mu);
    }
    for (int i = 0; i < h->lanes; i++) {
        lane_t *l = &h->lane[i];
        if (l->on) pthread_join(l->th, NULL);
        pthread_cond_destroy(&l->cv);
        pthread_mutex_destroy(&l->mu);
        free(l->px);
        free(l->idx);
        free(l->buf);
    }
    free(h);
}

int16_t *intro_pcm_file(const char *path, size_t *bytes)
{
    *bytes = 0;
    FILE *f = fopen(path, "rb");
    long n = f && fseek(f, 0, SEEK_END) == 0 ? ftell(f) : 0;
    int16_t *p = n >= 4 && n <= 4 << 20 && fseek(f, 0, SEEK_SET) == 0 ? malloc((size_t)n) : NULL;
    if (p && fread(p, 1, (size_t)n, f) != (size_t)n) { free(p); p = NULL; }
    if (f) fclose(f);
    if (p) *bytes = (size_t)n & ~(size_t)3;
    return p;
}
