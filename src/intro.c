#include "intro.h"

#include "bs.h"

#include <stdlib.h>
#include <string.h>

/* A stream over bytes in memory, for the inflater */
typedef struct {
    bs_t b;
    const uint8_t *p;
    size_t left;
} mem_bs_t;

static long mem_read(bs_t *s, uint8_t *buf, size_t n)
{
    mem_bs_t *m = (mem_bs_t *)s;
    if (n > m->left) n = m->left;
    memcpy(buf, m->p, n);
    m->p += n;
    m->left -= n;
    return (long)n;
}

static void mem_close(bs_t *s)
{
    free(s);
}

static bs_t *mem_open(const uint8_t *p, size_t n)
{
    mem_bs_t *m = calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->b.read = mem_read;
    m->b.close = mem_close;
    m->p = p;
    m->left = n;
    return &m->b;
}

struct intro {
    int w, h, frames, fps, done, tile, tx, ty;
    uint8_t *changed;
    const uint8_t *audio_z;
    size_t audio_zlen, pcm_len;
    bs_t *video;
    uint32_t *cur;   /* the frame so far */
    uint8_t *buf;    /* one tile's pixels */
};

static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

intro_t *intro_open(const uint8_t *bin, size_t len)
{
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
    bs_t *m = mem_open(bin + 36, vlen);
    in->video = m ? inflate_open(m) : NULL;
    if (!in->video && m) bs_close(m);
    if (!in->cur || !in->buf || !in->changed || !in->video) {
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
    if (in->done >= in->frames || bs_read_full(in->video, c2, 2) != 2) return NULL;
    int count = c2[0] | c2[1] << 8, nt = in->tx * in->ty;
    memset(in->changed, 0, (size_t)nt);
    for (int i = 0; i < count; i++) {
        if (bs_read_full(in->video, c2, 2) != 2) return NULL;
        int idx = c2[0] | c2[1] << 8;
        if (idx >= nt) return NULL;
        int x0 = idx % in->tx * in->tile, y0 = idx / in->tx * in->tile;
        int tw = in->w - x0 < in->tile ? in->w - x0 : in->tile, th = in->h - y0 < in->tile ? in->h - y0 : in->tile;
        size_t n = (size_t)tw * th * 4;
        if (bs_read_full(in->video, in->buf, n) != (long)n) return NULL;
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
    bs_t *m = mem_open(in->audio_z, in->audio_zlen);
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
    if (in->video) bs_close(in->video);
    free(in->cur);
    free(in->buf);
    free(in->changed);
    free(in);
}
