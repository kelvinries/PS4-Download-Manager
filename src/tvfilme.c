#include "tvfilme.h"

#include "filme.h"
#include "log.h"
#include "theme.h"
#include "util.h"

#include <emmintrin.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define GET(v) __atomic_load_n(&(v), __ATOMIC_ACQUIRE)
#define SET(v, x) __atomic_store_n(&(v), (x), __ATOMIC_RELEASE)
#define PACE 33.366 /* ms: two pictures of the TV */
#define LOOP (FILME_ROOM / 2)
#define MELT 36 /* pictures */
#ifndef FILME_PATH
#define FILME_PATH "/app0/assets/videos/filme_anime.bin"
#define FILME_INTRO "/app0/assets/videos/filme_intro.bin"
#endif

/* ---- the big memory: outside the program's own, which is small */
static uint8_t *g_room;
#ifdef PS4DM_ORBIS
int sceKernelAllocateDirectMemory(int64_t searchStart, int64_t searchEnd, size_t length, size_t alignment, int type, int64_t *physAddrOut);
int sceKernelMapDirectMemory(void **addr, size_t length, int prot, int flags, int64_t directMemoryStart, size_t alignment);
int sceKernelReleaseDirectMemory(int64_t start, size_t length);
int sceKernelMunmap(void *addr, size_t length);
size_t sceKernelGetDirectMemorySize(void);
static int64_t g_phys;
#endif
#define ROOM_BYTES ((FILME_ROOM * FILME_BYTES + 0x1fffff) & ~(size_t)0x1fffff)
uint8_t *tvfilme_room(void)
{
    static int said;
    if (g_room) return g_room;
#ifdef PS4DM_ORBIS
    void *p = NULL;
    int r = sceKernelAllocateDirectMemory(0, (int64_t)sceKernelGetDirectMemorySize(), ROOM_BYTES, 0x200000, 0 /* as the program's own */, &g_phys);
    if (r == 0 && (r = sceKernelMapDirectMemory(&p, ROOM_BYTES, 0x03, 0, g_phys, 0x200000)) != 0) sceKernelReleaseDirectMemory(g_phys, ROOM_BYTES);
    if (r == 0) g_room = p;
    if (!said++) log_line("anime: %zu MB for the scene: %s (0x%x), of %zu MB", ROOM_BYTES >> 20, r ? "not given" : "ok", (unsigned)r, sceKernelGetDirectMemorySize() >> 20);
#else
    g_room = malloc(ROOM_BYTES);
    (void)said;
#endif
    return g_room;
}
void tvfilme_end(void)
{
    if (!g_room) return;
#ifdef PS4DM_ORBIS
    sceKernelMunmap(g_room, ROOM_BYTES);
    sceKernelReleaseDirectMemory(g_phys, ROOM_BYTES);
#else
    free(g_room);
#endif
    g_room = NULL;
    log_line("anime: the scene's memory was given back");
}

/* ---- the words: drawn on black and on white; what differs is where the scene is seen */
int words_make(words_t *w, const ui_state_t *s, uint32_t *a, uint32_t *b)
{
    const size_t n = (size_t)UI_W * UI_H;
    if (!w->pre) w->pre = malloc(n * 4);
    if (!w->seen) w->seen = malloc(n);
    if (!w->pre || !w->seen) return 0;
    const uint32_t *const pic = ui_anime_pic;
    const uint32_t col = ui_anime_col;
    ui_anime_pic = NULL;
    ui_anime_col = 0xff000000u;
    ui_draw(a, UI_W, s);
    ui_anime_col = 0xffffffffu;
    ui_draw(b, UI_W, s);
    ui_anime_pic = pic;
    ui_anime_col = col;
    for (int y = 0; y < UI_H; y++) {
        int l = UI_W, r = 0;
        for (int x = 0; x < UI_W; x++) {
            const size_t i = (size_t)y * UI_W + x;
            const int v = (int)(b[i] >> 8 & 255) - (int)(a[i] >> 8 & 255);
            w->seen[i] = (uint8_t)(v < 0 ? 0 : v);
            w->pre[i] = a[i];
            if (v < 255) { if (x < l) l = x; r = x + 1; }
        }
        w->l[y] = (short)(l & ~3);
        w->r[y] = (short)((r + 3) & ~3);
    }
    return 1;
}

static void lines(const uint8_t *a, const uint8_t *b, int melt, const words_t *w, uint32_t *dst, int y0, int y1)
{
    uint32_t row[UI_W] __attribute__((aligned(16)));
    const __m128i z = _mm_setzero_si128(), r128 = _mm_set1_epi16(128);
    for (int y = y0; y < y1; y++) {
        filme_rgb(a, b, melt, y, y + 1, row);
        for (int x = w ? w->l[y] : 0, e = w ? w->r[y] : 0; x < e; x += 4) { /* pre + scene x seen / 255 */
            const size_t i = (size_t)y * UI_W + x;
            uint32_t q;
            memcpy(&q, w->seen + i, 4);
            if (q == 0xffffffffu) continue;
            __m128i s = _mm_cvtsi32_si128((int)q), p = _mm_load_si128((const __m128i *)(row + x));
            s = _mm_unpacklo_epi8(s, s);
            s = _mm_unpacklo_epi16(s, s); /* each four times */
            __m128i lo = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(p, z), _mm_unpacklo_epi8(s, z)), r128), hi = _mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(p, z), _mm_unpackhi_epi8(s, z)), r128);
            lo = _mm_srli_epi16(_mm_add_epi16(lo, _mm_srli_epi16(lo, 8)), 8);
            hi = _mm_srli_epi16(_mm_add_epi16(hi, _mm_srli_epi16(hi, 8)), 8);
            _mm_store_si128((__m128i *)(row + x), _mm_adds_epu8(_mm_packus_epi16(lo, hi), _mm_loadu_si128((const __m128i *)(w->pre + i))));
        }
        memcpy(dst + (size_t)y * UI_W, row, sizeof(row)); /* video memory: only written, a line at once */
    }
}

/* ---- the second thread: the lower half of each picture */
static struct { pthread_mutex_t mu; pthread_cond_t go, done; int on, asked, made; const uint8_t *a, *b; int melt; const words_t *w; uint32_t *dst; } g_half = { .mu = PTHREAD_MUTEX_INITIALIZER, .go = PTHREAD_COND_INITIALIZER, .done = PTHREAD_COND_INITIALIZER };
static void *half(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&g_half.mu);
    for (;;) {
        while (g_half.asked == g_half.made) pthread_cond_wait(&g_half.go, &g_half.mu);
        pthread_mutex_unlock(&g_half.mu);
        lines(g_half.a, g_half.b, g_half.melt, g_half.w, g_half.dst, UI_H / 2, UI_H);
        pthread_mutex_lock(&g_half.mu);
        g_half.made = g_half.asked;
        pthread_cond_signal(&g_half.done);
    }
    return NULL;
}
void tvfilme_show(const uint8_t *a, const uint8_t *b, int melt, const words_t *w, uint32_t *dst)
{
    pthread_t th;
    if (!g_half.on) g_half.on = thread_start(&th, half, NULL, "tv half") ? 1 : 2;
    if (g_half.on == 2) { lines(a, b, melt, w, dst, 0, UI_H); return; }
    pthread_mutex_lock(&g_half.mu);
    g_half.a = a; g_half.b = b; g_half.melt = melt; g_half.w = w; g_half.dst = dst;
    g_half.asked++;
    pthread_cond_signal(&g_half.go);
    pthread_mutex_unlock(&g_half.mu);
    lines(a, b, melt, w, dst, 0, UI_H / 2);
    pthread_mutex_lock(&g_half.mu);
    while (g_half.made != g_half.asked) pthread_cond_wait(&g_half.done, &g_half.mu);
    pthread_mutex_unlock(&g_half.mu);
}

/* ---- what runs while the theme is on */
typedef struct {
    const tvanim_t *t;
    filme_t *film;
    uint8_t *room;
    uint8_t there[FILME_ROOM]; /* this picture of the room is made */
    int len[2];                /* pictures of the loop in each half of the room */
    int want, clip[2], full[2]; /* the loop asked for; which one each half holds, and whether all of it is there */
    int shown;                 /* the half on the TV */
    int melting, broken;
    ui_state_t *st, *next;
    words_t w[2];
    uint32_t *work[2];
    int ready, used; /* which words are made, which ones the TV has */
    volatile int stop;
    int over, hidden;
} play_t;

typedef struct { play_t *p; int half, clip, piece, ok; } piece_t;
static uint8_t *piece_dst(void *arg, int k) { piece_t *q = arg; return q->p->room + (size_t)(q->half * LOOP + q->piece * q->p->film->piece + k) * FILME_BYTES; }
static void piece_made(void *arg, int k) { piece_t *q = arg; SET(q->p->there[q->half * LOOP + q->piece * q->p->film->piece + k], 1); if (GET(q->p->clip[q->p->shown]) >= 0 && q->half != q->p->shown) sleep_ms(4); /* not the first loop: no hurry */ }
static void *piece_main(void *arg) { piece_t *q = arg; q->ok = filme_piece(q->p->film, q->clip, q->piece, piece_dst, piece_made, q, &q->p->stop); return NULL; }

/* unpacks the loops: the first one with a thread for each piece, to be there soon; the others one piece behind the other, out of the way */
static void *loader(void *arg)
{
    play_t *p = arg;
    for (int first = 1; !GET(p->stop); first = 0) {
        const int on = GET(p->shown), want = GET(p->want), h = first ? on : !on;
        if (!first && (GET(p->melting) || p->clip[on] == want || (p->full[h] && p->clip[h] == want))) { sleep_ms(40); continue; }
        const int n = filme_pieces(p->film, want);
        piece_t q[8];
        pthread_t th[8];
        int run[8] = { 0 }, ok = n <= 8 && p->film->frames[want] <= LOOP;
        const long long t0 = now_ms();
        SET(p->full[h], 0);
        for (int i = 0; i < LOOP; i++) SET(p->there[h * LOOP + i], 0);
        p->len[h] = p->film->frames[want];
        SET(p->clip[h], want);
        for (int i = 0; ok && i < n; i++) {
            q[i] = (piece_t){ p, h, want, i, 0 };
            if (first && i < n - 1) run[i] = thread_start(&th[i], piece_main, &q[i], "tv scene");
            if (!run[i]) piece_main(&q[i]);
        }
        for (int i = 0; ok && i < n; i++) if (run[i]) pthread_join(th[i], NULL);
        for (int i = 0; ok && i < n; i++) ok = q[i].ok;
        if (GET(p->stop)) break;
        if (!ok) { log_line("anime: the scene of %d%% could not be unpacked", want * 5); SET(p->broken, 1); break; }
        static int told;
        if (told++ < 6) log_line("anime: the scene of %d%% ready in %lld ms", want * 100 / (p->film->clips - 1), now_ms() - t0);
        SET(p->full[h], 1);
    }
    return NULL;
}

static int part_of(const ui_state_t *s, int clips) /* the download shown big, as ui_anime.h chooses it */
{
    double f = 0;
    int got = 0;
    for (int i = 0; i < s->n_dl && !got; i++) if (s->dl[i].state == 0 || s->dl[i].state == 5) { f = s->dl[i].size > 0 ? (double)s->dl[i].done / (double)s->dl[i].size : 0; got = 1; }
    if (!got && s->inst_present && s->inst_state == 0) { f = s->inst_pct / 100.0; got = 1; }
    if (!got && s->job_present && s->job_state == 0) { f = s->job_total > 0 ? (double)s->job_done / (double)s->job_total : 0; got = 1; }
    if (!got && !s->n_dl && s->inst_present) f = s->inst_state == 1 || s->inst_state == 3 ? 1 : s->inst_pct / 100.0;
    if (!got && s->n_dl) f = s->dl[0].state == 4 ? 1 : s->dl[0].size > 0 ? (double)s->dl[0].done / (double)s->dl[0].size : 0;
    const int k = (int)(f * (clips - 1) + 0.0001);
    return k < 0 ? 0 : k > clips - 1 ? clips - 1 : k;
}

/* ---- a still one */
static uint32_t *g_still;
static int g_still_of = -1;
static uint8_t *one_dst(void *arg, int k) { (void)k; return *(uint8_t **)arg; }
static volatile int g_one;
static void one_made(void *arg, int k) { (void)arg; (void)k; g_one = 1; }
void tvfilme_still(const ui_state_t *st)
{
    static int said;
    if (st->theme != THEME_ANIME) return;
    filme_t *m = filme_open(FILME_PATH);
    const int k = m ? part_of(st, m->clips) : 0;
    if (m && k != g_still_of) {
        uint8_t *p = malloc(FILME_BYTES);
        if (!g_still) g_still = malloc((size_t)UI_W * UI_H * 4);
        g_one = 0;
        if (p && g_still) filme_piece(m, k, 0, one_dst, one_made, &p, &g_one); /* stops after the first */
        if (g_one) { filme_rgb(p, NULL, 0, 0, UI_H, g_still); g_still_of = k; ui_anime_pic = g_still; }
        free(p);
    } else if (!m && !said++) log_line("anime: %s was not read", FILME_PATH);
    filme_close(m);
}

/* ---- the intro */
typedef struct { filme_t *film; uint8_t *room; int clip, next; volatile int stop; uint8_t there[FILME_ROOM]; } show_t;
typedef struct { show_t *s; int at; } show_piece_t;
static uint8_t *show_dst(void *arg, int k) { show_piece_t *q = arg; return q->s->room + (size_t)(q->at + k) * FILME_BYTES; }
static void show_made(void *arg, int k) { show_piece_t *q = arg; SET(q->s->there[q->at + k], 1); }
static void *show_main(void *arg)
{
    show_t *s = arg;
    for (;;) {
        const int i = __atomic_fetch_add(&s->next, 1, __ATOMIC_ACQ_REL);
        if (i >= filme_pieces(s->film, s->clip) || s->stop) return NULL;
        show_piece_t q = { s, i * s->film->piece };
        if (!filme_piece(s->film, s->clip, i, show_dst, show_made, &q, &s->stop)) { s->stop = 1; return NULL; }
    }
}
int tvfilme_intro(const tvanim_t *t, int lang, int cur, void (*first)(void *), void *arg, int *shown)
{
    enum { TH = 5 };
    pthread_t th[TH];
    int on[TH] = { 0 }, n = 0, held = 0, late = 0;
    long took = 0;
    *shown = 0;
    show_t *s = calloc(1, sizeof(*s));
    if (!s) return cur;
    s->film = filme_open(FILME_INTRO);
    if (!s->film || lang >= s->film->clips || s->film->frames[lang] > FILME_ROOM || !(s->room = tvfilme_room())) {
        log_line("anime: the intro was not opened (%s)", s->film ? "no memory" : FILME_INTRO);
        goto end;
    }
    s->clip = lang;
    n = s->film->frames[lang];
    const long long t0 = now_ms();
    for (int i = 0; i < TH; i++) on[i] = thread_start(&th[i], show_main, s, "tv intro");
    const int ahead = s->film->piece < n ? s->film->piece : n;
    while (*t->run && !s->stop && !GET(s->there[ahead - 1]) && now_ms() - t0 < 8000) sleep_ms(2); /* a piece first: from here on they come faster than they go */
    const long long t1 = now_ms();
    double clock = (double)t1;
    for (int i = 0; i < n && *t->run; i++) {
        while (*t->run && !s->stop && !GET(s->there[i])) { held++; sleep_ms(3); clock = (double)now_ms(); }
        if (!GET(s->there[i])) break;
        t->stage("playing the intro");
        if (i) t->flipped();
        const long long d = now_ms();
        cur ^= 1;
        tvfilme_show(s->room + (size_t)i * FILME_BYTES, NULL, 0, NULL, t->addr[cur]);
        took += (long)(now_ms() - d);
        const double wait = clock - (double)now_ms();
        if (wait >= 1) sleep_ms((int)wait);
        else if (wait < -12 && i) late++;
        t->flip(cur);
        ++*shown;
        if (!i) { t->flipped(); clock = (double)now_ms(); first(arg); }
        clock += PACE;
    }
    log_line("anime: the intro: %d of %d pictures, the first after %lld ms, %ld ms each, %d late, %d waits", *shown, n, t1 - t0, *shown ? took / *shown : 0, late, held);
end:
    s->stop = 1;
    for (int i = 0; i < TH; i++) if (on[i]) pthread_join(th[i], NULL);
    filme_close(s->film);
    free(s);
    return cur;
}

/* the words, when something they say has changed */
static void *writer(void *arg)
{
    play_t *p = arg;
    while (!GET(p->stop)) {
        for (int i = 0; i < 10 && !GET(p->stop); i++) sleep_ms(50);
        SET(p->hidden, p->t->hidden());
        if (p->hidden) continue;
        p->t->collect(p->next);
        if (!memcmp(p->next, p->st, sizeof(*p->st))) continue;
        if (p->next->theme != THEME_ANIME || p->next->upd) break; /* the usual way goes on */
        SET(p->want, part_of(p->next, p->film->clips));
        while (GET(p->used) != p->ready && !GET(p->stop)) sleep_ms(5);
        ui_state_t *s = p->next;
        p->next = p->st;
        p->st = s;
        const int k = !p->ready;
        if (!words_make(&p->w[k], s, p->work[0], p->work[1])) break;
        SET(p->ready, k);
    }
    SET(p->over, 1);
    return NULL;
}

int tvfilme_run(const tvanim_t *t, const ui_state_t *st, int cur, int *played)
{
    static int failed;
    *played = 0;
    if (st->theme != THEME_ANIME || st->upd || failed) return cur;
    const size_t bytes = (size_t)UI_W * UI_H * 4;
    play_t *p = calloc(1, sizeof(*p));
    int ok = p != NULL;
    if (ok) {
        p->t = t;
        p->film = filme_open(FILME_PATH);
        p->room = p->film ? tvfilme_room() : NULL;
        ok = p->room && (p->st = malloc(sizeof(*st))) && (p->next = malloc(sizeof(*st))) && (p->work[0] = malloc(bytes)) && (p->work[1] = malloc(bytes));
        if (!p->film) log_line("anime: %s was not read", FILME_PATH);
    }
    pthread_t lo, wr;
    int lo_on = 0, wr_on = 0;
    if (ok) {
        memcpy(p->st, st, sizeof(*st));
        p->clip[0] = p->clip[1] = -1;
        p->want = part_of(st, p->film->clips);
        ok = words_make(&p->w[0], st, p->work[0], p->work[1]) && (lo_on = thread_start(&lo, loader, p, "tv loops")) && (wr_on = thread_start(&wr, writer, p, "tv words"));
    }
    long n = 0, took = 0, worst = 0, held = 0, late = 0;
    const long long t_start = now_ms();
    int i = 0, melt = 0;
    if (ok) {
        double clock = (double)now_ms();
        const uint8_t *last = NULL;
        *played = 1;
        while (*t->run && !GET(p->over) && !GET(p->broken)) {
            t->stage("playing the scene");
            if (GET(p->hidden)) { sleep_ms(100); clock = (double)now_ms(); continue; }
            const int h = p->shown, o = !h;
            const uint8_t *a = p->room + (size_t)(h * LOOP + i) * FILME_BYTES, *b = NULL;
            if (!GET(p->there[h * LOOP + (n ? i : p->film->piece - 1)])) { /* the first time round: it is still being made */
                held++;
                sleep_ms(4);
                clock = (double)now_ms();
                continue;
            }
            if (!melt && GET(p->full[o]) && p->clip[o] == GET(p->want) && p->clip[o] != p->clip[h]) { SET(p->melting, 1); melt = 1; }
            int w = 0;
            if (melt) {
                b = p->room + (size_t)(o * LOOP + i % p->len[o]) * FILME_BYTES; /* the same moment of both: what moves goes on */
                const float u = (float)melt / MELT;
                w = (int)(256 * u * u * (3 - 2 * u));
            }
            t->flipped();
            const double wait = clock - (double)now_ms();
            if (wait >= 1) sleep_ms((int)wait);
            else if (wait < -12 && n) late++;
            clock = wait < -200 ? (double)now_ms() : clock + PACE;
            const int k = GET(p->ready);
            const long long t0 = now_ms();
            cur ^= 1;
            tvfilme_show(a, b, w, &p->w[k], t->addr[cur]);
            SET(p->used, k);
            const long ms = (long)(now_ms() - t0);
            took += ms;
            if (ms > worst) worst = ms;
            t->flip(cur);
            last = a;
            if (melt && ++melt > MELT) { melt = 0; SET(p->shown, o); SET(p->full[h], 0); SET(p->melting, 0); }
            i = (i + 1) % p->len[p->shown];
            if (++n == 300 || n == 1800) log_line("anime: %ld pictures in %lld s, %.1f ms each, the slowest %ld, %ld late", n, (now_ms() - t_start) / 1000, (double)took / n, worst, late);
        }
        if (last) { /* for the card that comes over it */
            if (!g_still) g_still = malloc(bytes);
            if (g_still) { filme_rgb(last, NULL, 0, 0, UI_H, g_still); ui_anime_pic = g_still; g_still_of = p->clip[p->shown]; }
        }
        log_line("anime: stopped after %ld pictures in %lld s, %.1f ms each, the slowest %ld, %ld late, %ld waits at the start", n, (now_ms() - t_start) / 1000, n ? (double)took / n : 0.0, worst, late, held);
    }
    if (p) SET(p->stop, 1);
    if (lo_on) pthread_join(lo, NULL);
    if (wr_on) pthread_join(wr, NULL);
    if (!ok || (p && p->broken)) { failed = 1; log_line("anime: the TV shows the theme without its scene"); }
    if (p) {
        filme_close(p->film);
        for (int k = 0; k < 2; k++) { free(p->w[k].pre); free(p->w[k].seen); free(p->work[k]); }
        free(p->st);
        free(p->next);
        free(p);
    }
    if (*played) t->flipped();
    return cur;
}
