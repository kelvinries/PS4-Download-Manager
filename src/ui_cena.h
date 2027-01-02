/* What the two looks with a scene share (ui_ouro.h: a desert, ui_rubi.h: a tree by a lake): the maths (there is no libm on the console),
 * words with a soft shade behind, the code to open the page, the steps, the last line, and small things that drift. Included by them. */
#include <emmintrin.h>
#include "type.h"
#include "ui_partes.h"

enum { N_SPEED, N_LEFT, N_OF, N_FREE, N_OPEN, N_HOW, N_S1, N_S2, N_S3, N_PREP };
static const str_t N[] = {
    [N_SPEED] = { "/s", "/s", "/sn" },
    [N_LEFT] = { "faltam ", "", "" },
    [N_OF] = { "de", "of", "/" },
    [N_FREE] = { "livres", "free", "boş" },
    [N_OPEN] = { "Abra no celular", "Open on your phone", "Telefonda açın" },
    [N_HOW] = { "Como usar", "How to use", "Nasıl kullanılır" },
    [N_S1] = { "Aponte o celular para o código", "Point your phone at the code", "Telefonu koda tutun" },
    [N_S2] = { "Cole o link na página que abrir", "Paste the link on the page", "Bağlantıyı sayfaya yapıştırın" },
    [N_S3] = { "Aperte Baixar: o PS4 faz o resto", "Press Download: the PS4 does the rest", "İndir'e basın: gerisini PS4 yapar" },
    [N_PREP] = { "Baixando", "Downloading", "İndiriliyor" },
};
#define NX(s, id) ((s)->lang == 1 ? N[id].pt : (s)->lang == 2 ? N[id].tr : N[id].en)

static double dsin(double a)
{
    const double tau = 6.283185307179586;
    a -= tau * (double)(long long)(a / tau);
    if (a > tau / 2) a -= tau;
    if (a < -tau / 2) a += tau;
    if (a > tau / 4) a = tau / 2 - a;
    if (a < -tau / 4) a = -tau / 2 - a;
    const double q = a * a;
    return a * (1 - q / 6 * (1 - q / 20 * (1 - q / 42 * (1 - q / 72 * (1 - q / 110 * (1 - q / 156))))));
}
static inline double dcos(double a) { return dsin(a + 1.5707963267948966); }
static inline float fexp(float v) /* e to the v, v <= 0 */
{
    if (v < -30) return 0;
    float r = 1 + v / 1024;
    for (int i = 0; i < 10; i++) r *= r;
    return r;
}
static inline float smooth(float a, float b, float v) { v = cl1((v - a) / (b - a)); return v * v * (3 - 2 * v); }

/* the random numbers of the preview: the same ones give the same picture as the intro's */
static long long g_seed;
static inline double rnd(void) { g_seed = g_seed * 16807 % 2147483647; return (double)g_seed / 2147483647.0; }

typedef struct { float r, g, b; } rgb_t;
static inline rgb_t mixf(rgb_t a, rgb_t b, float t) { return (rgb_t){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
static inline uint32_t pack(rgb_t c, float n) /* n: a little noise, so that no steps show */
{
    const float r = c.r + n, g = c.g + n, b = c.b + n;
    return 0xff000000u | (uint32_t)(r < 0 ? 0 : r > 255 ? 255 : r) << 16 | (uint32_t)(g < 0 ? 0 : g > 255 ? 255 : g) << 8 | (uint32_t)(b < 0 ? 0 : b > 255 ? 255 : b);
}

/* ---- words: kept in a list, then a soft shade for all of them, then they */
typedef struct { char t[200]; float x, sp; short y, size; int face; uint32_t col; } word_t;
#define WORDS 64
static word_t g_word[WORDS];
static int g_words;
enum { LEFT, MIDDLE, RIGHT };
static float say(float x, int y, const char *s, int face, int size, float sp, uint32_t col, int side, float max)
{
    if (g_words >= WORDS || !s || !s[0]) return x;
    word_t *w = &g_word[g_words++];
    char b[300];
    if (max > 0) s = type_fit(s, face, size, sp, max, b, sizeof(b));
    snprintf(w->t, sizeof(w->t), "%s", s);
    const float wd = type_width(w->t, face, size, sp) - sp;
    w->x = side == LEFT ? x : side == MIDDLE ? x - wd / 2 : x - wd;
    w->y = (short)y; w->size = (short)size; w->face = face; w->sp = sp; w->col = col;
    return w->x + wd;
}
/* the text in up to n lines */
static void say_lines(float x, int y, const char *s, int face, int size, uint32_t col, int side, float max, int n, int lh)
{
    char b[256];
    for (; n > 1 && type_width(s, face, size, 0) > max; n--, y += lh) {
        const char *cut = NULL;
        for (const char *q = s; *q && q - s < (int)sizeof(b); q++)
            if (*q == ' ') { snprintf(b, sizeof(b), "%.*s", (int)(q - s), s); if (type_width(b, face, size, 0) > max) break; cut = q; }
        if (!cut) break;
        snprintf(b, sizeof(b), "%.*s", (int)(cut - s), s);
        say(x, y, b, face, size, 0, col, side, max);
        s = cut + 1;
    }
    say(x, y, s, face, size, 0, col, side, max);
}
static void words_out(cv_t *c, uint32_t shade, int strength)
{
    enum { Q = 4, W = UI_W / Q, H = UI_H / Q, LH = 84 };
    uint32_t *m = malloc((size_t)UI_W * LH * 4); /* one word at a time, then 4 times smaller */
    unsigned char *a = calloc((size_t)W * H * 2, 1);
    if (m && a) {
        unsigned char *t = a + W * H;
        for (int i = 0; i < g_words; i++) {
            const word_t *w = &g_word[i];
            if (w->size > 64) continue;
            const int top = (w->y + 2 - 62) / Q, l = (int)w->x / Q, r = (int)(w->x + type_width(w->t, w->face, w->size, w->sp)) / Q + 1;
            memset(m, 0, (size_t)UI_W * LH * 4);
            type_draw(m, UI_W, UI_W, LH, w->x, w->y + 2 - top * Q, w->t, w->face, w->size, w->sp, 0xffffff);
            for (int y = 0; y < LH / Q; y++)
                for (int x = l < 0 ? 0 : l; x <= r && x < W; x++) {
                    unsigned v = 0;
                    for (int j = 0; j < Q; j++) for (int k = 0; k < Q; k++) v += m[(y * Q + j) * UI_W + x * Q + k] & 255;
                    if (v && top + y >= 0 && top + y < H) { unsigned char *o = a + (top + y) * W + x; v = *o + v / (Q * Q); *o = (unsigned char)(v > 255 ? 255 : v); }
                }
        }
        for (int pass = 0; pass < 2; pass++) { /* soft: each point and the two at its sides */
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const unsigned char *q = a + y * W + x; t[y * W + x] = (unsigned char)((q[0] * 2 + (x ? q[-1] : 0) + (x < W - 1 ? q[1] : 0)) / 4); }
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const unsigned char *q = t + y * W + x; a[y * W + x] = (unsigned char)((q[0] * 2 + (y ? q[-W] : 0) + (y < H - 1 ? q[W] : 0)) / 4); }
        }
        for (int Y = 0; Y < H - 1; Y++)
            for (int X = 0; X < W - 1; X++) {
                const unsigned char *q = a + Y * W + X;
                if (!(q[0] | q[1] | q[W] | q[W + 1])) continue;
                for (int j = 0; j < Q; j++)
                    for (int i = 0; i < Q; i++) {
                        const int v = ((q[0] * (Q - i) + q[1] * i) * (Q - j) + (q[W] * (Q - i) + q[W + 1] * i) * j) * strength >> 11;
                        blend(c, X * Q + i + Q / 2, Y * Q + j + Q / 2, shade, v > 170 ? 170 : v);
                    }
            }
    }
    free(m);
    free(a);
    for (int i = 0; i < g_words; i++) { const word_t *w = &g_word[i]; put(c, w->x, w->y, w->t, w->face, w->size, w->sp, w->col); }
    g_words = 0;
}

/* the code's picture, qs wide */
static void scene_qr(cv_t *c, const ui_state_t *s, int x, int y, int qs)
{
    char url[64];
    uint8_t m[QR_MAX * QR_MAX];
    snprintf(url, sizeof(url), "http://%s:%d", s->ip, s->port);
    const int q = qr_make(url, m), unit = q ? (qs - 20) / q : 0, off = (qs - unit * q) / 2;
    for (int j = 0; j < q; j++) for (int i = 0; i < q; i++) if (m[j * q + i]) rect(c, x + off + i * unit, y + off + j * unit, unit, unit, 0x0a1020);
}

/* "5:12", "2h05"; empty when it is not known */
static void short_time(long long left, char *o, size_t n)
{
    o[0] = 0;
    if (left < 0 || left >= 360000) return;
    if (left >= 3600) snprintf(o, n, "%dh%02d", (int)(left / 3600), (int)(left % 3600 / 60));
    else snprintf(o, n, "%d:%02d", (int)(left / 60), (int)(left % 60));
}

/* the one shown big, in words: how it goes (one line), what is done of it, and what else there is to say */
typedef struct { char now[160], size[80]; const char *more; int running; } hero_t;
static void hero_words(const ui_state_t *s, const row_t *r, int hero, int rows, hero_t *h)
{
    char a[24], b[24], t[40], st[160];
    const char *rest = "";
    const int dl = hero < rows, going = dl && s->dl[hero].state == 0, job = !dl && s->job_present && r->name == s->job_cur;
    const double speed = going ? s->dl[hero].speed : 0;
    double got = dl ? (double)s->dl[hero].done : 0, all = dl ? (double)s->dl[hero].size : 0;
    if (job && strcmp(s->job_op, "delete")) { got = (double)s->job_done; all = (double)s->job_total; }
    memset(h, 0, sizeof(*h));
    h->more = "";
    h->running = r->kind == 1;
    first_part(r->sub, s->lang, st, sizeof(st), &rest);
    if (speed > 1) {
        const char *u = amount(speed, s->lang, a, sizeof(a));
        snprintf(h->now, sizeof(h->now), "%s %s%s", a, u, NX(s, N_SPEED));
    } else snprintf(h->now, sizeof(h->now), "%s", going ? NX(s, N_PREP) : r->no_pct && r->kind == 2 ? TX(s, S_PW_WAIT) : st);
    short_time(dl ? s->dl[hero].eta : job ? s->job_eta : s->inst_eta, t, sizeof(t));
    if (h->running && t[0]) {
        const size_t k = strlen(h->now);
        snprintf(h->now + k, sizeof(h->now) - k, " · %s%s%s", NX(s, N_LEFT), t, s->lang == 2 ? " kaldı" : s->lang ? "" : " left");
    }
    if (got > 0) {
        const char *u = amount(got, s->lang, a, sizeof(a)), *ua = amount(all, s->lang, b, sizeof(b));
        if (all <= 0) snprintf(h->size, sizeof(h->size), "%s %s", a, u);
        else if (strcmp(u, ua)) snprintf(h->size, sizeof(h->size), "%s %s %s %s %s", a, u, NX(s, N_OF), b, ua);
        else snprintf(h->size, sizeof(h->size), "%s %s %s %s", a, NX(s, N_OF), b, ua);
    }
    if (r->no_pct && r->kind == 2) h->more = r->sub; /* it waits for a password: what to do */
    else if (r->kind == 3) { h->more = dl ? "" : rest; if (dl) h->size[0] = 0; } /* the error has the room for two lines */
}

/* a small one: its name, without the "needs its password" that make_rows puts before it */
static const char *row_name(const ui_state_t *s, const row_t *r) { return r->no_pct && r->kind == 2 ? s->inst_name : r->name; }
/* and how it goes */
static void row_words(const ui_state_t *s, const row_t *r, int i, int rows, char *o, size_t n)
{
    const char *rest;
    char a[24];
    if (r->no_pct && r->kind == 2) snprintf(o, n, "%s", TX(s, S_PW_WAIT));
    else if (i < rows && s->dl[i].state == 0) {
        const char *u = amount(s->dl[i].speed, s->lang, a, sizeof(a));
        if (s->dl[i].speed > 1) snprintf(o, n, "%s %s%s", a, u, NX(s, N_SPEED));
        else snprintf(o, n, "%s", NX(s, N_PREP));
    } else if (r->kind == 3 && r->right && r->right[0]) snprintf(o, n, "%s", TX(s, S_FAILED));
    else first_part(r->sub, s->lang, o, n, &rest);
    if (o[0] >= 'a' && o[0] <= 'z') o[0] = (char)(o[0] - 32);
}

/* the last line: the advice at the left (or what a password is needed for), all together in the middle, the console at the right */
static inline void last_line(const ui_state_t *s, const row_t *row, int n, int hero, int run, int face, int strong, uint32_t advice, uint32_t soft)
{
    char b[200], num[24], t[80];
    const char *l = TX(s, S_REST);
    for (int i = 0; i < n; i++) if (i != hero && row[i].no_pct && row[i].kind == 2) l = row[i].sub;
    float xe = say(96, 1023, l, face, 28, 0, advice, LEFT, 800), xs;
    b[0] = 0;
    if (s->link >= 0 && s->have_ip) snprintf(b, sizeof(b), "%s", s->link != 1 ? (s->lang == 1 ? "Cabo" : s->lang == 2 ? "Kablo" : "Cable") : s->ssid[0] ? type_fit(s->ssid, face, 28, 0, 150, t, sizeof(t)) : "Wi-Fi");
    size_t k = strlen(b);
    if (s->have_ip && s->pin[0]) snprintf(b + k, sizeof(b) - k, "%s%s:%d", k ? " · " : "", s->ip, s->port); /* no code: it is under the QR code */
    else if (!s->have_ip) snprintf(b, sizeof(b), "%s", TX(s, S_OFFLINE));
    if (s->disk_total > 0) {
        const char *u = amount((double)s->disk_free, s->lang, num, sizeof(num));
        k = strlen(b);
        snprintf(b + k, sizeof(b) - k, "%s%s %s %s", k ? " · " : "", num, u, NX(s, N_FREE));
    }
    xs = 1824 - type_width(b, face, 28, 0);
    say(1824, 1023, b, face, 28, 0, s->disk_total > 0 && s->disk_free < s->disk_total / 10 ? advice : soft, RIGHT, 0);
    if (run > 1) {
        const char *u = amount(s->total_speed, s->lang, num, sizeof(num));
        snprintf(b, sizeof(b), "Total: %s %s%s", num, u, NX(s, N_SPEED));
        const float h = type_width(b, strong, 28, 0) / 2;
        if (xs - xe > h * 2 + 60) {
            say((xs + xe) / 2, 1023, b, strong, 28, 0, 0xffffff, MIDDLE, 0);
            xs = (xs + xe) / 2 - h;
        }
    }
    ap_gap(xe, xs);
}

/* ---- small things that drift while something runs: each is drawn over the kept picture, in a small square of its own */
typedef struct { float x, y, size, turn, a; uint32_t col; } bit_t;
typedef int (*cover_fn)(const bit_t *b, float x, float y); /* how much of the point is covered, 0..255; x, y from the middle */
static inline void bits_draw(const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, const bit_t *bit, int n, cover_fn cover)
{
    for (int i = 0; i < UI_ANIM_BITS; i++) /* what they covered comes back */
        for (int y = 0; y < was->h[i]; y++) { const size_t o = (size_t)(was->y[i] + y) * UI_W + was->x[i]; memcpy(dst + o, pic + o, (size_t)was->w[i] * 4); }
    for (int i = 0; i < UI_ANIM_BITS; i++) {
        was->h[i] = 0;
        if (i >= n || bit[i].a <= 0.01f) continue;
        const bit_t *b = &bit[i];
        const int r = (int)(b->size + 2.5f), x0 = (int)b->x - r, y0 = (int)b->y - r, w = 2 * r + 1;
        uint32_t row[64];
        if (w > 64 || x0 < 0 || y0 < 0 || x0 + w > UI_W || y0 + w > UI_H) continue;
        for (int y = 0; y < w; y++) {
            const size_t o = (size_t)(y0 + y) * UI_W + x0;
            for (int x = 0; x < w; x++) {
                const int v = (int)((float)cover(b, x0 + x + 0.5f - b->x, y0 + y + 0.5f - b->y) * b->a);
                row[x] = v > 0 ? mix(pic[o + x], b->col, v > 255 ? 255 : v) : pic[o + x];
            }
            memcpy(dst + o, row, (size_t)w * 4);
        }
        was->x[i] = (short)x0; was->y[i] = (short)y0; was->w[i] = (short)w; was->h[i] = (short)w;
    }
}
