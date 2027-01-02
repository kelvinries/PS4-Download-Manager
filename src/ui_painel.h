/* The TV in the panel theme (web/tema-painel.css), made after the model Kelvin chose on 01/01/2027 (assets/intro-src/maquetes-tv/painel-b.html):
 * at the left the download that runs, in a great ring of light; at the right the others, each with its label, and the code to open the page.
 * The letters are Figtree, drawn by src/type.c. Included by ui.c for UI_THEME 6. What is still is kept (ui_base, ui_still). */
#include <xmmintrin.h>
#include "type.h"
enum { N_FOOT, N_NET, N_SPEED, N_LEFT, N_OF, N_FREE, N_ACT, N_UP, N_CODE, N_OPEN, N_HOW, N_S1, N_S2, N_S3, N_PREP };
static const str_t N[] = {
    [N_FOOT] = { "O botão PS volta ao menu", "The PS button opens the menu", "PS düğmesi menüye döner" },
    [N_NET] = { "Cabo", "Cable", "Kablo" },
    [N_SPEED] = { "Velocidade", "Speed", "Hız" },
    [N_LEFT] = { "Falta", "Time left", "Kalan" },
    [N_OF] = { "de", "of", "/" },
    [N_FREE] = { "Livres", "Free", "Boş" },
    [N_ACT] = { "Ativos", "Active", "Etkin" },
    [N_UP] = { "ligado há %s", "up for %s", "açık: %s" },
    [N_CODE] = { "Código", "Code", "Kod" },
    [N_OPEN] = { "Abra no celular", "Open on your phone", "Telefonda açın" },
    [N_HOW] = { "Como usar", "How to use", "Nasıl kullanılır" },
    [N_S1] = { "Aponte o celular para o código", "Point your phone at the code", "Telefonu koda tutun" },
    [N_S2] = { "Cole o link na página que abrir", "Paste the link on the page", "Bağlantıyı sayfaya yapıştırın" },
    [N_S3] = { "Aperte Baixar: o PS4 faz o resto", "Press Download: the PS4 does the rest", "İndir'e basın: gerisini PS4 yapar" },
    [N_PREP] = { "Baixando", "Downloading", "İndiriliyor" },
};
#define NX(s, id) ((s)->lang == 1 ? N[id].pt : (s)->lang == 2 ? N[id].tr : N[id].en)
#define SKY 0x6cc0ff
#define SOFT 0x9fb3d9
#define PALE 0xcfe0ff

static inline float rsq(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
static inline float fab(float v) { return v < 0 ? -v : v; }
static inline float cl1(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* sine and cosine: angle = frac of a turn, from the top, clockwise */
static void arc_end(float frac, float *x, float *y)
{
    float a = frac * 6.2831853f;
    if (a > 3.1415927f) a -= 6.2831853f;
    float q = a * a;
    *x = a * (1 - q / 6 * (1 - q / 20 * (1 - q / 42 * (1 - q / 72 * (1 - q / 110)))));
    *y = -(1 - q / 2 * (1 - q / 12 * (1 - q / 30 * (1 - q / 56 * (1 - q / 90 * (1 - q / 132))))));
}

static inline float box_d(float x, float y, float w, float h, float r)
{
    float qx = fab(x - w / 2) - (w / 2 - r), qy = fab(y - h / 2) - (h / 2 - r);
    if (qx > 0 && qy > 0) return rsq(qx * qx + qy * qy) - r;
    return (qx > qy ? qx : qy) - r;
}

/* one letter size: where it goes and how it looks. Left, or right, or in the middle of x */
static float put(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { return type_draw(c->px, c->pitch, UI_W, UI_H, x, y, s, face, size, sp, col); }
static void put_right(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { put(c, x - type_width(s, face, size, sp) + sp, y, s, face, size, sp, col); }

static void put_mid(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { put(c, x - (type_width(s, face, size, sp) - sp) / 2, y, s, face, size, sp, col); }

/* how far a point is from a line from a to b */
static float line_d(float x, float y, float ax, float ay, float bx, float by)
{
    float ux = bx - ax, uy = by - ay, px = x - ax, py = y - ay, f = cl1((ux * px + uy * py) / (ux * ux + uy * uy));
    px -= ux * f;
    py -= uy * f;
    return rsq(px * px + py * py);
}

/* a card: its shadow or its light around, and a thin edge that is brighter at the top */
static void big_card(float (*b)[3], int x, int y, int w, int h, int hero)
{
    static const float SH[2][3] = { { 0, 2, 12 }, { 10, 80, 240 } };
    const int G = hero ? 80 : 44, dy = hero ? 26 : 22;
    for (int j = -G; j < h + G + dy; j++)
        for (int i = -G; i < w + G; i++) {
            int X = x + i, Y = y + j;
            if (X < 0 || Y < 0 || X >= UI_W || Y >= UI_H) continue;
            float *p = b[Y * UI_W + X], in = cl1(0.5f - box_d(i + 0.5f, j + 0.5f, w, h, 28));
            if (in < 1) {
                float g = cl1(0.5f - box_d(i + 0.5f, j + 0.5f - dy, w, h, 28) / (2.0f * G));
                g = g * g * (3 - 2 * g) * (hero ? 0.35f : 0.5f);
                for (int k = 0; k < 3; k++) p[k] += (SH[hero][k] - p[k]) * g;
            }
            if (in <= 0) continue;
            float c[3];
            if (hero) {
                static const float A[3] = { 10, 58, 168 }, B[3] = { 7, 28, 86 }, P1[3] = { 13, 91, 234 }, P2[3] = { 11, 73, 200 };
                float t = cl1((i * 0.866f + j * 0.5f) / (w * 0.866f + h * 0.5f)), u = i / 900.0f, v = j / 560.0f, a1, a2;
                a1 = cl1(1 - rsq(u * u + v * v) / 0.75f);
                u = (w - i) / 700.0f;
                v = (h - j) / 420.0f;
                a2 = cl1(1 - rsq(u * u + v * v) / 0.75f);
                for (int k = 0; k < 3; k++) { c[k] = A[k] + (B[k] - A[k]) * t; c[k] += (P2[k] - c[k]) * a2; c[k] += (P1[k] - c[k]) * a1; }
            } else {
                static const float A[3] = { 18, 30, 55 }, B[3] = { 10, 17, 33 };
                float t = cl1((i * 0.26f + j * 0.966f) / (w * 0.26f + h * 0.966f));
                for (int k = 0; k < 3; k++) c[k] = A[k] + (B[k] - A[k]) * t;
            }
            float d = -box_d(i + 0.5f, j + 0.5f, w, h, 28), up = -box_d(i + 0.5f, j + 0.5f - 1.5f, w, h, 28), e = cl1(2 - d) * (hero ? 0.28f : 0.14f), l = cl1(0.5f - up) * (hero ? 0.5f : 0.28f);
            static const float E[3] = { 120, 170, 255 }, L[3] = { 180, 212, 255 };
            for (int k = 0; k < 3; k++) { c[k] += (E[k] - c[k]) * e; c[k] += (L[k] - c[k]) * l; p[k] += (c[k] - p[k]) * in; }
        }
}

/* the kept background: near black with some blue, and the three cards */
static void draw_back(uint32_t *px, int cards) /* cards: 0 none, 1 the one at the left (the intro), 2 all */
{
    float (*b)[3] = malloc((size_t)UI_W * UI_H * sizeof(*b));
    static const float C0[3] = { 10, 28, 72 }, C1[3] = { 5, 10, 21 };
    if (!b) { /* no memory for the fine picture: a plain one */
        for (int i = 0; i < UI_W * UI_H; i++) px[i] = 0xff071128u;
    } else {
        for (int y = 0; y < UI_H; y++)
            for (int x = 0; x < UI_W; x++) {
                float u = (x - 576) / 1100.0f, v = (y - 324) / 700.0f, a = cl1(1 - rsq(u * u + v * v));
                for (int k = 0; k < 3; k++) b[y * UI_W + x][k] = C1[k] + (C0[k] - C1[k]) * a;
            }
        if (cards > 1) {
            big_card(b, 900, 136, 924, 508, 0);
            big_card(b, 900, 668, 924, 300, 0);
        }
        if (cards) big_card(b, 96, 136, 780, 832, 1);
        for (int y = 0; y < UI_H; y++)
            for (int x = 0; x < UI_W; x++) {
                uint32_t o = 0xff000000u, h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
                h = (h ^ h >> 13) * 1274126177u;
                float dt = (float)(h >> 24) / 256; /* noise instead of steps of colour */
                for (int k = 0; k < 3; k++) { float q = b[y * UI_W + x][k] + dt; o |= (uint32_t)(q > 255 ? 255 : (int)q) << (16 - 8 * k); }
                px[y * UI_W + x] = o;
            }
        free(b);
    }
}

/* the one shown big: the first that runs, or the first of the list */
static int featured(const int *kind, int n)
{
    for (int i = 0; i < n; i++) if (kind[i] == 1) return i;
    return 0;
}

/* the colours of a state: the light one (texts, the bar's end) and the strong one */
static uint32_t state_col(int kind) { return kind == 3 ? 0xff9a9a : kind == 4 ? 0x4df0a0 : kind == 2 ? 0xffd257 : kind == 1 ? SKY : 0xb9c8e6; }
static uint32_t state_deep(int kind) { return kind == 3 ? 0xe03a4e : kind == 4 ? 0x0aa855 : kind == 2 ? 0xf09a00 : kind == 1 ? 0x1262ff : 0x5f76a5; }

/* a bar with light around the part that is done */
static void glow_bar(cv_t *c, int x, int y, int w, int h, float f, int kind)
{
    const int fw = (int)(w * cl1(f)), G = 20;
    const uint32_t a = state_deep(kind), b = state_col(kind);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) blend(c, x + i, y + j, 0xa0c8ff, (int)(cl1(0.5f - box_d(i + 0.5f, j + 0.5f, w, h, h / 2.0f)) * 33));
    if (fw < h) return;
    for (int j = -G; j < h + G; j++)
        for (int i = -G; i < fw + G; i++) {
            float d = box_d(i + 0.5f, j + 0.5f, fw, h, h / 2.0f);
            if (d < 0.5f) blend(c, x + i, y + j, mix(a, b, (i < 0 ? 0 : i) * 255 / fw) & 0xffffff, (int)(cl1(0.5f - d) * 255));
            else if (d < G) { float g = 1 - d / G; blend(c, x + i, y + j, a, (int)(g * g * 80)); }
        }
}

/* the great ring: its path, and the part that is done with its light; the colour goes from the top right to the bottom left */
#define RX 486
#define RY 406
static void ring_at(cv_t *c, int cx, int cy, float R0, float W, int G, float f, uint32_t lo, uint32_t hi)
{
    const int A = (int)(R0 + W) + G + 1;
    float sm, cm, sh, ch;
    f = cl1(f);
    arc_end(f / 2, &sm, &cm); /* where the middle of the arc is; then half of its opening */
    arc_end(f / 2, &sh, &ch);
    cm = -cm; /* arc_end's y goes down */
    ch = -ch;
    for (int j = -A; j <= A; j++)
        for (int i = -A; i <= A; i++) {
            float q = (float)(i * i + j * j);
            if (q > (R0 + W + G) * (R0 + W + G) || q < (R0 - W - G) * (R0 - W - G)) continue;
            float r = rsq(q), d0 = fab(r - R0) - W, u, v, d;
            if (d0 < 0.5f) blend(c, cx + i, cy + j, 0xa0c8ff, (int)(cl1(0.5f - d0) * 33));
            if (f <= 0) continue;
            v = i * sm + -j * cm; /* along the middle of the arc */
            u = fab(i * cm - -j * sm);
            if (f < 0.9999f && ch * u > sh * v) { float du = u - sh * R0, dv = v - ch * R0; d = rsq(du * du + dv * dv) - W; }
            else d = d0;
            if (d < 0.5f) blend(c, cx + i, cy + j, mix(lo, hi, (int)(cl1((j - i) / (2.4f * R0) + 0.5f) * 255)) & 0xffffff, (int)(cl1(0.5f - d) * 255));
            else if (d < G) { float g = 1 - d / G; blend(c, cx + i, cy + j, lo, (int)(g * g * 105)); }
        }
}

static void ring(cv_t *c, float f, int kind) { ring_at(c, RX, RY, 208.4f, 14.4f, 48, f, kind == 1 ? 0x2b8cff : state_deep(kind), kind == 1 ? 0xd8f0ff : state_col(kind)); }

/* the arrow of the icon: k its size */
static void arrow(cv_t *c, int cx, int cy, float k, float w)
{
    const int X = (int)(52 * k + w) + 2, T = (int)(74 * k + w) + 2, B = (int)(46 * k + w) + 2;
    for (int j = -T; j < B; j++)
        for (int i = -X; i < X; i++) {
            float x = i + 0.5f, y = j + 0.5f, d = line_d(x, y, 0, -74 * k, 0, 42 * k), a = line_d(x, y, -52 * k, -8 * k, 0, 46 * k), b = line_d(x, y, 52 * k, -8 * k, 0, 46 * k);
            if (a < d) d = a;
            if (b < d) d = b;
            blend(c, cx + i, cy + j, mix(0xffffff, 0x8fc8ff, (j + T) * 255 / (T + B)) & 0xffffff, (int)(cl1(w + 0.5f - d) * 255));
        }
}

/* the icon and the name: an arrow in a ring of light; and the line in the card */
static void draw_mark(uint32_t *px)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    ring_at(c, 124, 80, 24.5f, 2.5f, 10, 0.72f, 0x2b8cff, 0xd8f0ff);
    arrow(c, 124, 82, 0.17f, 1.9f);
    put(c, 172, 92, "PS4 Download Manager", FIGTREE_600, 34, 0, 0xffffff);
    for (int i = 0; i < 684; i++) { float a = 1 - fab(i / 342.0f - 1); for (int j = 0; j < 2; j++) blend(c, 144 + i, 796 + j, 0x8fc4ff, (int)(a * 136)); }
}

static void fill_round(cv_t *c, int x, int y, int w, int h, float r, uint32_t col, int a)
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) blend(c, x + i, y + j, col, (int)(cl1(0.5f - box_d(i + 0.5f, j + 0.5f, w, h, r)) * a));
}

static void draw_frames(uint32_t *px, const int *kind, int n, int have_ip, int warn, int disk)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    (void)kind; (void)n; (void)disk;
    if (have_ip) fill_round(c, 932, 700, 236, 236, 20, 0xffffff, 255);
    if (warn) fill_round(c, 96, 984, 1728, 56, 18, 0xb3263a, 205);
}

/* a label with its thin edge, ending at x; returns where it starts */
static int pill(cv_t *c, int x, int y, const char *t, int kind)
{
    const int w = (int)type_width(t, FIGTREE_600, 28, 0) + 44, h = 46;
    x -= w;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float d = box_d(i + 0.5f, j + 0.5f, w, h, 23), in = cl1(0.5f - d);
            if (in > 0) blend(c, x + i, y + j, state_deep(kind), (int)(in * (46 + cl1(2 + d) * 124)));
        }
    put(c, x + 22, y + 32, t, FIGTREE_600, 28, 0, state_col(kind));
    return x;
}

typedef struct { const char *name, *sub, *right; double frac; int kind, no_pct; } row_t;

/* the first part of "a  ·  b", with a capital letter; *rest is what follows */
static void first_part(const char *s, int lang, char *o, size_t size, const char **rest)
{
    const char *e = strstr(s, "  ·  ");
    int n = e ? (int)(e - s) : (int)strlen(s);
    *rest = e ? e + strlen("  ·  ") : "";
    if (lang == 2 && s[0] == 'i') snprintf(o, size, "İ%.*s", n - 1, s + 1);
    else {
        snprintf(o, size, "%.*s", n, s);
        if (o[0] >= 'a' && o[0] <= 'z') o[0] = (char)(o[0] - 32);
    }
}

/* 17100000000 -> "17.1" and "GB", with the comma where it is used */
static const char *amount(double v, int lang, char *o, size_t size)
{
    static const char *const U[] = { "B", "KB", "MB", "GB", "TB" };
    int u = 0;
    while (v >= 999.5 && u < 4) { v /= 1000; u++; }
    snprintf(o, size, u && v < 100 ? "%.1f" : "%.0f", v);
    for (char *q = o; lang && *q; q++) if (*q == '.') *q = ',';
    return U[u];
}

static void add(char *o, size_t n, const char *t)
{
    size_t k = strlen(o);
    if (t[0] && k < n) snprintf(o + k, n - k, "%s%s", k ? "  ·  " : "", t);
}

static void add_left(char *o, size_t n, long long eta, int lang)
{
    char t[40], b[64];
    if (eta < 0) return;
    fmt_time(eta, t, sizeof(t), lang == 1);
    snprintf(b, sizeof(b), lang == 1 ? "faltam %s" : lang == 2 ? "%s kaldı" : "%s left", t);
    add(o, n, b);
}

static void add_size(char *o, size_t n, long long done, long long size)
{
    char a[32], b[32], t[72];
    fmt_bytes((double)done, a, sizeof(a));
    fmt_bytes((double)size, b, sizeof(b));
    if (size > 0) snprintf(t, sizeof(t), "%s / %s", a, b);
    else snprintf(t, sizeof(t), "%s", a);
    add(o, n, t);
}

static void draw_main_new(uint32_t *video, int pitch, const ui_state_t *s)
{
    static int skey[8];
    static char sub[5][256], right[5][40], name[2][200];
    row_t row[5];
    int kind[5], n = 0;
    char buf[256], a[64];
    memset(row, 0, sizeof(row));
    memset(sub, 0, sizeof(sub));
    memset(right, 0, sizeof(right));

    /* what goes in the five blocks */
    int rows = s->n_dl, room = 5 - (s->job_present ? 1 : 0) - (s->inst_present ? 1 : 0);
    if (rows > room) rows = room;
    for (int i = 0; i < rows; i++, n++) {
        const ui_dl_t *d = &s->dl[i];
        row_t *r = &row[n];
        r->name = d->name;
        r->frac = d->size > 0 ? (double)d->done / (double)d->size : 0;
        r->no_pct = d->size <= 0 && d->state != 4;
        fmt_bytes(d->speed, a, sizeof(a) - 3);
        strcat(a, "/s");
        switch (d->state) {
        case 0: r->kind = 1; snprintf(right[n], sizeof(right[n]), "%.36s", a); add_size(sub[n], sizeof(sub[n]), d->done, d->size); if (d->size > 0) add_left(sub[n], sizeof(sub[n]), d->eta, s->lang); break;
        case 1: add(sub[n], sizeof(sub[n]), TX(s, S_QUEUED)); add_size(sub[n], sizeof(sub[n]), d->done, d->size); break;
        case 2: r->kind = 2; add(sub[n], sizeof(sub[n]), TX(s, S_PAUSED)); add_size(sub[n], sizeof(sub[n]), d->done, d->size); break;
        case 3: r->kind = 3; add(sub[n], sizeof(sub[n]), d->err[0] ? d->err : TX(s, S_FAILED)); if (d->err[0]) snprintf(right[n], sizeof(right[n]), "%s", TX(s, S_FAILED)); break;
        case 4: r->kind = 4; r->frac = 1; add(sub[n], sizeof(sub[n]), TX(s, S_DONE)); if (d->size > 0) { fmt_bytes((double)d->size, a, sizeof(a)); add(sub[n], sizeof(sub[n]), a); } break;
        case 5: r->kind = 1; if (d->speed > 0) snprintf(right[n], sizeof(right[n]), "%.36s", a); add(sub[n], sizeof(sub[n]), TX(s, S_TB_PREP)); add_left(sub[n], sizeof(sub[n]), d->eta, s->lang); break;
        default: r->frac = 0; r->no_pct = 1; add(sub[n], sizeof(sub[n]), TX(s, S_TB_ADD)); break;
        }
    }
    if (s->inst_present) {
        row_t *r = &row[n];
        r->name = s->inst_name;
        r->frac = s->inst_state == 1 || s->inst_state == 3 ? 1 : s->inst_pct / 100.0;
        r->kind = s->inst_state == 0 ? 1 : s->inst_state == 1 ? 4 : s->inst_state == 2 ? 3 : 2;
        if (s->inst_state == 3) {
            snprintf(name[0], sizeof(name[0]), "%s  %s", TX(s, S_PW_WAIT), s->inst_name);
            r->name = name[0];
            r->frac = 0;
            r->no_pct = 1;
            add(sub[n], sizeof(sub[n]), TX(s, S_PW_HOW));
            if (s->inst_queued > 0) snprintf(right[n], sizeof(right[n]), "+%d", s->inst_queued);
        } else {
            if (s->inst_state == 2) snprintf(sub[n], sizeof(sub[n]), "%s  0x%08X%s", TX(s, S_JOBFAIL), s->inst_err, inst_why(s->inst_err, s->lang));
            else add(sub[n], sizeof(sub[n]), TX(s, s->inst_state == 1 ? S_INSTALLED : S_INSTALLING));
            if (s->inst_state == 0) add_left(sub[n], sizeof(sub[n]), s->inst_eta, s->lang);
            if (s->inst_queued > 0) { snprintf(a, sizeof(a), TX(s, S_INST_QUEUE), s->inst_queued); add(sub[n], sizeof(sub[n]), a); }
        }
        n++;
    }
    if (s->job_present) {
        const char *op = !strcmp(s->job_op, "extract") ? TX(s, S_EXTRACT) : !strcmp(s->job_op, "copy") ? TX(s, S_COPY) : !strcmp(s->job_op, "move") ? TX(s, S_MOVE) : TX(s, S_DELETE);
        row_t *r = &row[n];
        r->kind = s->job_state == 0 ? 1 : s->job_state == 1 ? 4 : s->job_state == 2 ? 3 : 2;
        if (s->job_state) op = TX(s, s->job_state == 1 ? S_JOBDONE : s->job_state == 2 ? S_JOBFAIL : S_JOBCANCEL);
        r->name = s->job_cur;
        r->frac = s->job_total > 0 ? (double)s->job_done / (double)s->job_total : (s->job_state == 1 ? 1 : 0);
        add(sub[n], sizeof(sub[n]), op);
        if (s->job_total > 0 && strcmp(s->job_op, "delete")) {
            add_size(sub[n], sizeof(sub[n]), s->job_done, s->job_total);
            if (s->job_state == 0) add_left(sub[n], sizeof(sub[n]), s->job_eta, s->lang);
        }
        n++;
    }
    static const int dm_text[] = { [DL_DIAG_NO_IP] = S_DM_NO_IP, [DL_DIAG_NO_GOLDHEN] = S_DM_NO_GOLDHEN, [DL_DIAG_SEND_FAILED] = S_DM_SEND, [DL_DIAG_NOT_STARTED] = S_DM_NOT_STARTED,
                                   [DL_DIAG_STOPPED] = S_DM_STOPPED, [DL_DIAG_LATE] = S_DM_LATE, [DL_DIAG_NO_ELF] = S_DM_NO_ELF };
    const char *warn = !s->have_ip ? TX(s, S_NOIP) : s->dm > DL_DIAG_OK && s->dm < (int)(sizeof(dm_text) / sizeof(dm_text[0])) ? TX(s, dm_text[s->dm]) : NULL;

    /* the still part, redrawn only when a block appears, goes or changes its state */
    const size_t bytes = (size_t)UI_W * UI_H * 4;
    if (ui_own != UI_THEME) { /* the first picture of this theme */
        ui_own = UI_THEME;
        if (!ui_base) ui_base = malloc(bytes);
        if (!ui_still && ui_base) ui_still = malloc(bytes);
        if (!ui_work) ui_work = malloc(bytes);
        if (ui_base) { draw_back(ui_base, 2); draw_mark(ui_base); }
        skey[0] = -1;
    }
    uint32_t *const base = ui_base, *const still = ui_still, *const work = ui_work;
    uint32_t *px = work && pitch == UI_W ? work : video;
    int key[8] = { n, s->have_ip, (warn != NULL) | (s->disk_total > 0) << 1, 0, 0, 0, 0, 0 };
    for (int i = 0; i < n; i++) key[3 + i] = kind[i] = row[i].kind;
    if (!still || pitch != UI_W) {
        if (pitch == UI_W && base) memcpy(px, base, bytes);
        else if (pitch == UI_W) { draw_back(px, 2); draw_mark(px); }
        if (pitch == UI_W) draw_frames(px, kind, n, s->have_ip, warn != NULL, s->disk_total > 0);
    } else {
        if (memcmp(key, skey, sizeof(key))) {
            memcpy(still, base, bytes);
            draw_frames(still, kind, n, s->have_ip, warn != NULL, s->disk_total > 0);
            memcpy(skey, key, sizeof(key));
        }
        memcpy(px, still, bytes);
    }
    cv_t cv = { px, UI_W }, *c = &cv;

    for (int i = 0; i < n; i++) { row[i].sub = sub[i]; row[i].right = right[i]; }
    put_right(c, 1824, 90, TX(s, S_REST), FIGTREE_500, 28, 0, 0xffd27a);
    const int hero = featured(kind, n);
    int run = 0;
    for (int i = 0; i < s->n_dl; i++) run += s->dl[i].state == 0;
    char t[300], st[200], num[24], num2[24];
    const char *rest = "";

    /* the one that runs */
    if (n == 0) {
        ring(c, 0, 1);
        arrow(c, RX, RY + 14, 1.45f, 15);
        put_mid(c, RX, 712, TX(s, S_NONE), FIGTREE_700, 50, -1, 0xffffff);
        put_mid(c, RX, 888, type_fit(TX(s, S_NONE2), FIGTREE_500, 34, 0, 720, t, sizeof(t)), FIGTREE_500, 34, 0, PALE);
    } else {
        const row_t *r = &row[hero];
        const int dl = hero < rows, going = dl && s->dl[hero].state == 0;
        ring(c, r->no_pct ? 0 : (float)r->frac, r->kind);
        if (r->no_pct) arrow(c, RX, RY + 14, 1.45f, 15);
        else {
            snprintf(num, sizeof(num), "%d", (int)(r->frac * 100));
            float w = type_width(num, FIGTREE_700, 165, -7), p = type_width("%", FIGTREE_700, 75, 0), x = RX - (w + 7 + p) / 2;
            put(c, x, 451, num, FIGTREE_700, 165, -7, 0xffffff);
            put(c, x + w + 7, 451, "%", FIGTREE_700, 75, 0, r->kind == 1 ? 0xa9d4ff : state_col(r->kind));
        }
        int ts = 50;
        while (ts > 32 && type_width(r->name, FIGTREE_700, ts, -1) > 704) ts -= 3;
        put_mid(c, RX, 712, type_fit(r->name, FIGTREE_700, ts, -1, 704, t, sizeof(t)), FIGTREE_700, ts, -1, 0xffffff);

        first_part(r->sub, s->lang, st, sizeof(st), &rest);
        double got = dl ? (double)s->dl[hero].done : 0, all = dl ? (double)s->dl[hero].size : 0;
        const int job = !dl && s->job_present && r->name == s->job_cur;
        if (job) { got = (double)s->job_done; all = (double)s->job_total; }
        if (all > 0 || got > 0) {
            const char *u = amount(got, s->lang, num, sizeof(num)), *ua = amount(all, s->lang, num2, sizeof(num2));
            if (all <= 0) snprintf(buf, sizeof(buf), "%s %s", num, u);
            else if (strcmp(u, ua)) snprintf(buf, sizeof(buf), "%s %s %s %s %s", num, u, NX(s, N_OF), num2, ua);
            else snprintf(buf, sizeof(buf), "%s %s %s %s", num, NX(s, N_OF), num2, ua);
            put_mid(c, RX, 756, buf, FIGTREE_500, 28, 0, PALE);
        }
        /* two numbers below; one, or the state in words, goes in the middle */
        const double speed = !dl ? 0 : run > 1 || !going ? s->dl[hero].speed : s->total_speed;
        const long long left = dl ? s->dl[hero].eta : job ? s->job_eta : s->inst_eta;
        const int has_left = r->kind == 1 && left >= 0 && left < 360000, has_speed = r->kind == 1 && speed > 1, word = !going;
        const int cells = has_left + has_speed + word;
        int at = 0;
        if (word && cells == 1) {
            int z = 50;
            while (z > 28 && type_width(st, FIGTREE_700, z, 0) > 710) z -= 2;
            put_mid(c, RX, 898, type_fit(st, FIGTREE_700, z, 0, 710, t, sizeof(t)), FIGTREE_700, z, 0, state_col(r->kind));
        } else if (word && cells == 2) {
            put_mid(c, 311, 898, type_fit(st, FIGTREE_700, 44, 0, 340, t, sizeof(t)), FIGTREE_700, 44, 0, state_col(r->kind));
            at = 1;
        } else if (word) put_mid(c, RX, 790, type_fit(st, FIGTREE_500, 28, 0, 700, t, sizeof(t)), FIGTREE_500, 28, 0, state_col(r->kind));
        const int mid = has_left + has_speed == 1 && !at;
        if (has_speed) {
            const char *u = amount(speed, s->lang, num, sizeof(num));
            snprintf(buf, sizeof(buf), "%s/s", u);
            float w = type_width(num, FIGTREE_700, 68, -2.7f), x = mid ? RX : at++ ? 661 : 311;
            put_mid(c, x, 849, NX(s, N_SPEED), FIGTREE_500, 28, 0, PALE);
            x -= (w + 12 + type_width(buf, FIGTREE_600, 34, 0)) / 2;
            put(c, x, 920, num, FIGTREE_700, 68, -2.7f, 0xffffff);
            put(c, x + w + 12, 920, buf, FIGTREE_600, 34, 0, PALE);
        }
        if (has_left) {
            float x = mid ? RX : at ? 661 : 311;
            if (left >= 3600) snprintf(num, sizeof(num), "%dh%02d", (int)(left / 3600), (int)(left % 3600 / 60));
            else snprintf(num, sizeof(num), "%d:%02d", (int)(left / 60), (int)(left % 60));
            put_mid(c, x, 849, NX(s, N_LEFT), FIGTREE_500, 28, 0, PALE);
            put_mid(c, x, 920, num, FIGTREE_700, 68, -2.7f, 0xffffff);
        }
    }

    /* the others; with none, how to use the app */
    if (n < 2) {
        static const int STEP[3] = { N_S1, N_S2, N_S3 };
        put(c, 940, 214, NX(s, N_HOW), FIGTREE_700, 50, -1, 0xffffff);
        for (int i = 0; i < 3; i++) {
            const int y = 272 + i * 112;
            fill_round(c, 940, y, 72, 72, 36, 0x1262ff, 255);
            snprintf(num, sizeof(num), "%d", i + 1);
            put_mid(c, 976, y + 49, num, FIGTREE_700, 38, 0, 0xffffff);
            put(c, 1040, y + 48, type_fit(NX(s, STEP[i]), FIGTREE_600, 34, 0, 750, t, sizeof(t)), FIGTREE_600, 34, 0, 0xffffff);
        }
    } else
        for (int i = 0, k = 0; i < n; i++) {
            const row_t *r = &row[i];
            if (i == hero) continue;
            const int y = 168 + k++ * 116;
            first_part(r->sub, s->lang, st, sizeof(st), &rest);
            if (i < rows && s->dl[i].state == 0) { /* it runs too: its own speed */
                const char *u = amount(s->dl[i].speed, s->lang, num, sizeof(num));
                if (s->dl[i].speed > 1) snprintf(st, sizeof(st), "%s %s/s", num, u);
                else snprintf(st, sizeof(st), "%s", NX(s, N_PREP));
            }
            if (r->no_pct && r->kind == 2) { /* it waits for a password: the advice takes the bar's place */
                put(c, 940, y + 33, type_fit(r->name, FIGTREE_600, 34, 0, 844, t, sizeof(t)), FIGTREE_600, 34, 0, 0xffffff);
                put(c, 940, y + 76, type_fit(st, FIGTREE_500, 28, 0, 844, t, sizeof(t)), FIGTREE_500, 28, 0, state_col(2));
                continue;
            }
            int x = pill(c, 1784, y - 4, type_fit(st, FIGTREE_600, 28, 0, 330, t, sizeof(t)), r->kind);
            put(c, 940, y + 33, type_fit(r->name, FIGTREE_600, 34, 0, x - 964, t, sizeof(t)), FIGTREE_600, 34, 0, 0xffffff);
            glow_bar(c, 940, y + 62, 724, 12, r->no_pct ? 0 : (float)r->frac, r->kind);
            if (!r->no_pct) { snprintf(num, sizeof(num), "%d%%", (int)(r->frac * 100)); put_right(c, 1784, y + 80, num, FIGTREE_600, 34, 0, 0xffffff); }
        }

    /* how to open the page, and the console */
    {
        const int x = s->have_ip ? 1210 : 940, d = s->pin[0] ? 0 : 54; /* no code: in the middle of the QR code's height */
        char url[64];
        put(c, x, 739 + d, NX(s, N_OPEN), FIGTREE_500, 28, 0, SOFT);
        snprintf(url, sizeof(url), "%s:%d", s->ip, s->port);
        put(c, x, 783 + d, s->have_ip ? url : TX(s, S_OFFLINE), FIGTREE_600, 34, 0, s->have_ip ? SKY : 0xffcf5c);
        if (s->pin[0]) {
            put(c, x, 849, NX(s, N_CODE), FIGTREE_500, 28, 0, SOFT);
            put(c, x - 3, 933, s->pin, FIGTREE_700, 88, 2, 0xffffff);
        }
        if (s->have_ip) {
            uint8_t m[QR_MAX * QR_MAX];
            snprintf(url, sizeof(url), "http://%s:%d", s->ip, s->port);
            int q = qr_make(url, m), unit = q ? 208 / q : 0, off = (236 - unit * q) / 2;
            for (int j = 0; j < q; j++) for (int i = 0; i < q; i++) if (m[j * q + i]) rect(c, 932 + off + i * unit, 700 + off + j * unit, unit, unit, 0x0a1a44);
        }
    }
    float x;
    if (s->disk_total > 0) {
        const char *u = amount((double)s->disk_free, s->lang, num, sizeof(num));
        put(c, 1590, 739, NX(s, N_FREE), FIGTREE_500, 28, 0, SOFT);
        x = put(c, 1588, 803, num, FIGTREE_700, 60, -2.4f, s->disk_free < s->disk_total / 10 ? 0xffcf5c : 0xffffff);
        put(c, x + 10, 803, u, FIGTREE_600, 34, 0, SOFT);
    }
    put(c, 1590, 849, NX(s, N_ACT), FIGTREE_500, 28, 0, SOFT);
    snprintf(num, sizeof(num), "%d", s->active_dl);
    x = put(c, 1588, 917, num, FIGTREE_700, 60, -2.4f, 0xffffff);
    snprintf(buf, sizeof(buf), "%s %d", NX(s, N_OF), s->total_dl);
    put(c, x + 12, 917, buf, FIGTREE_600, 34, 0, SOFT);

    /* the last line: what is wrong, or the console's state */
    if (warn) put(c, 124, 1022, type_fit(warn, FIGTREE_600, 28, 0, 1670, t, sizeof(t)), FIGTREE_600, 28, 0, 0xffffff);
    else {
        x = 96;
        if (run > 1) { /* all of them together */
            const char *u = amount(s->total_speed, s->lang, num, sizeof(num));
            snprintf(buf, sizeof(buf), "Total: %s %s/s", num, u);
            x = put(c, x, 1022, buf, FIGTREE_600, 28, 0, SKY) + 48;
        }
        if (s->link >= 0) x = put(c, x, 1022, s->link != 1 ? NX(s, N_NET) : s->ssid[0] ? s->ssid : "Wi-Fi", FIGTREE_500, 28, 0, SOFT) + 48;
        fmt_time(s->uptime_s, a, sizeof(a), s->lang == 1);
        snprintf(buf, sizeof(buf), NX(s, N_UP), a);
        x = put(c, x, 1022, buf, FIGTREE_500, 28, 0, SOFT) + 48;
        snprintf(buf, sizeof(buf), "v%s", s->version);
        x = put(c, x, 1022, buf, FIGTREE_500, 28, 0, SOFT);
        put_right(c, 1824, 1022, NX(s, N_FOOT), FIGTREE_500, 28, 0, SOFT);
        ap_gap(x, 1824 - type_width(NX(s, N_FOOT), FIGTREE_500, 28, 0));
        ap_hint(c, s, 1022, FIGTREE_500, 0xdfe8ff);
    }
    if (px != video) memcpy(video, px, bytes);
}
