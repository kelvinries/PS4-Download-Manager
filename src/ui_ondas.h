/* The TV in the waves theme (web/tema-ondas.css): an open screen like a film's page, made after the model Kelvin approved on 01/01/2027
 * (assets/intro-src/maquetes-tv/ondas.html). Ribbons of light behind, no boxes; what runs is shown big, the others in a row below.
 * The letters are Outfit, drawn by src/type.c. Included by ui.c for UI_THEME 7. What is still is kept (ui_base, ui_still). */
#include <xmmintrin.h>
#include "type.h"
enum { N_FOOT, N_NET, N_NOW, N_SPEED, N_LEFT, N_GOT, N_OF, N_FREE, N_ACT, N_UP, N_CODE };
static const str_t N[] = {
    [N_FOOT] = { "O botão PS volta ao menu", "The PS button opens the menu", "PS düğmesi menüye döner" },
    [N_NET] = { "Cabo", "Cable", "Kablo" },
    [N_NOW] = { "Baixando agora", "Downloading now", "Şimdi indiriliyor" },
    [N_SPEED] = { "Velocidade", "Speed", "Hız" },
    [N_LEFT] = { "Falta", "Time left", "Kalan" },
    [N_GOT] = { "Baixado", "Downloaded", "İndirilen" },
    [N_OF] = { "de", "of", "/" },
    [N_FREE] = { "%s livres", "%s free", "%s boş" },
    [N_ACT] = { "%d de %d ativos", "%d of %d active", "%d / %d etkin" },
    [N_UP] = { "ligado há %s", "up for %s", "açık: %s" },
    [N_CODE] = { "Código", "Code", "Kod" },
};
#define NX(s, id) ((s)->lang == 1 ? N[id].pt : (s)->lang == 2 ? N[id].tr : N[id].en)
#define SKY 0x7cc8ff
#define SOFT 0xa9bde0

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

/* the sine of an angle in radians (a >= 0) */
static float sine(float a)
{
    float s, k;
    a /= 6.2831853f;
    arc_end(a - (int)a, &s, &k);
    return s;
}

/* one letter size: where it goes and how it looks. Left, or right, or in the middle of x */
static float put(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { return type_draw(c->px, c->pitch, UI_W, UI_H, x, y, s, face, size, sp, col); }
static void put_right(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { put(c, x - type_width(s, face, size, sp) + sp, y, s, face, size, sp, col); }

/* a ribbon: n lines between two curves, added as light; soft ones are wide and blurred */
typedef struct { float a0, aa, aw, ap, b0, ba, bw, bp, alpha, hue[3]; int n, soft; } ribbon_t;
static void ribbon(float (*acc)[3], int x, const ribbon_t *r)
{
    float A = r->a0 + r->aa * sine(x / r->aw + r->ap), B = r->b0 + r->ba * sine(x / r->bw + r->bp), u = x / 1920.0f, k[3], ka;
    /* dark at the left, brightest at 72 % */
    if (u < 0.35f) { ka = u / 0.35f * 0.55f; for (int i = 0; i < 3; i++) k[i] = r->hue[i]; }
    else {
        static const float HI[3] = { 150, 215, 255 };
        float t = u < 0.72f ? (u - 0.35f) / 0.37f : 1 - (u - 0.72f) / 0.28f;
        ka = (u < 0.72f ? 0.55f : 0.5f) + (u < 0.72f ? 0.45f : 0.5f) * t;
        for (int i = 0; i < 3; i++) k[i] = r->hue[i] + (HI[i] - r->hue[i]) * t;
    }
    for (int l = 0; l < r->n; l++) {
        float t = (float)l / (r->n - 1), y = A * (1 - t) + B * t + sine(x / 260.0f + t * 5) * 14 * t, e = fab(t * 2 - 1), al = r->alpha * (0.25f + e * e * e) * ka, w = r->soft ? 76 : 1.3f;
        for (int j = (int)(y - w); j <= (int)(y + w); j++) {
            if (j < 0 || j >= UI_H) continue;
            float d = fab(j + 0.5f - y), g;
            if (r->soft) { g = cl1(1 - d * d / (76 * 76)); g *= g; g *= g; g *= 0.023f; }
            else g = cl1(1.25f - d);
            for (int i = 0; i < 3; i++) acc[j][i] += k[i] * al * g;
        }
    }
}

/* how far a point is from a line from a to b */
static float line_d(float x, float y, float ax, float ay, float bx, float by)
{
    float ux = bx - ax, uy = by - ay, px = x - ax, py = y - ay, f = cl1((ux * px + uy * py) / (ux * ux + uy * uy));
    px -= ux * f;
    py -= uy * f;
    return rsq(px * px + py * py);
}

/* the kept background: night blue with light from the right, the ribbons, and darker where the texts are */
static void draw_back(uint32_t *px)
{
    static const ribbon_t RIB[] = {
        { 600, 150, 420, 2.4f, 800, 120, 330, 0.6f, 0.5f, { 20, 90, 255 }, 16, 1 },
        { 560, 170, 430, 2.5f, 790, 130, 340, 0.5f, 0.26f, { 40, 120, 255 }, 90, 0 },
        { 930, 70, 300, 1.0f, 700, 190, 520, 3.4f, 0.16f, { 30, 90, 240 }, 70, 0 },
    };
    static const float C0[3] = { 11, 59, 176 }, C1[3] = { 5, 25, 90 }, C2[3] = { 1, 4, 15 };
    static float acc[UI_H][3];
    for (int x = 0; x < UI_W; x++) {
        for (int y = 0; y < UI_H; y++) {
            float dx = x - 1500.0f, dy = y - 420.0f, d = cl1(rsq(dx * dx + dy * dy) / 1400), t = d < 0.45f ? d / 0.45f : (d - 0.45f) / 0.55f;
            for (int i = 0; i < 3; i++) acc[y][i] = d < 0.45f ? C0[i] + (C1[i] - C0[i]) * t : C1[i] + (C2[i] - C1[i]) * t;
        }
        for (int i = 0; i < 3; i++) ribbon(acc, x, &RIB[i]);
        float side = x < 1300 ? 0.75f * (1 - x / 1300.0f) : 0;
        for (int y = 0; y < UI_H; y++) {
            float v = y / 1080.0f, a = v < 0.35f ? 0.35f * (1 - v / 0.35f) : v < 0.6f ? (v - 0.35f) : 0.25f + (v - 0.6f) / 0.4f * 0.57f, keep = (1 - a) * (1 - side);
            uint32_t o = 0xff000000u, h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
            h = (h ^ h >> 13) * 1274126177u;
            float dt = (float)(h >> 24) / 256; /* noise instead of steps of colour */
            for (int i = 0; i < 3; i++) {
                float q = (acc[y][i] > 255 ? 255 : acc[y][i]) * keep + C2[i] * (1 - keep) + dt;
                o |= (uint32_t)(q > 255 ? 255 : (int)q) << (16 - 8 * i);
            }
            px[y * UI_W + x] = o;
        }
    }
}

/* the icon and the name: a fine arrow that falls on a wave */
static void draw_mark(uint32_t *px)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    float w[25][2];
    for (int i = 0; i < 25; i++) { /* the wave: two curves, as in assets/intro-src/temas.html */
        static const float B[2][4][2] = { { { -170, 96 }, { -120, 50 }, { -70, 50 }, { -20, 92 } }, { { -20, 92 }, { 30, 134 }, { 90, 140 }, { 170, 78 } } };
        const float (*b)[2] = B[i > 12];
        float t = (i > 12 ? i - 12 : i) / 12.0f, u = 1 - t;
        for (int k = 0; k < 2; k++) w[i][k] = u * u * u * b[0][k] + 3 * u * u * t * b[1][k] + 3 * u * t * t * b[2][k] + t * t * t * b[3][k];
    }
    const float K = 0.17f; /* points of the screen for one of the drawing */
    for (int j = -36; j < 40; j++)
        for (int i = -40; i < 40; i++) {
            float x = (i + 0.5f) / K, y = (j + 0.5f) / K, a = line_d(x, y, 0, -120, 0, 44), h = line_d(x, y, -62, -20, 0, 44), v = line_d(x, y, 62, -20, 0, 44), d = 1e9f;
            if (v < h) h = v;
            for (int k = 0; k < 24; k++) { v = line_d(x, y, w[k][0], w[k][1], w[k + 1][0], w[k + 1][1]); if (v < d) d = v; }
            float near = a < h ? a : h, g;
            if (d < near) near = d;
            g = cl1(1 - (near * K - 2) / 9);
            blend(c, 124 + i, 86 + j, 0x2b7cff, (int)(g * g * 130));
            blend(c, 124 + i, 86 + j, mix(0x3f8cf0, 0xffffff, (int)(cl1((y + 120) / 100) * 255)) & 0xffffff, (int)(cl1(2.4f - a * K) * 255));
            blend(c, 124 + i, 86 + j, x < 0 ? mix(0x2b7cff, 0xffffff, (int)(cl1(x / 170 + 1) * 255)) & 0xffffff : mix(0xffffff, SKY, (int)(cl1(x / 170) * 255)) & 0xffffff, (int)(cl1(2.4f - d * K) * 255));
            blend(c, 124 + i, 86 + j, 0xffffff, (int)(cl1(2.4f - h * K) * 255));
        }
    put(c, 172, 99, "PS4 Download Manager", OUTFIT_500, 34, 0, 0xffffff);
}

/* the one shown big: the first that runs, or the first of the list */
static int featured(const int *kind, int n)
{
    for (int i = 0; i < n; i++) if (kind[i] == 1) return i;
    return 0;
}

/* a soft line of light from x to x + w: its height th, the part that is done, its two colours */
static void beam(cv_t *c, int x, int y, int w, int th, float f, uint32_t a, uint32_t b, int big)
{
    const int G = big ? 34 : 0, fw = (int)(w * cl1(f));
    for (int j = 0; j < th; j++) for (int i = 0; i < w; i++) blend(c, x + i, y + j, 0xa0c8ff, (int)(cl1(0.5f - box_d(i + 0.5f, j + 0.5f, w, th, th / 2.0f)) * 52));
    if (fw < th) return;
    for (int j = -G; j < th + G; j++)
        for (int i = -G; i < fw + G; i++) {
            float d = box_d(i + 0.5f, j + 0.5f, fw, th, th / 2.0f);
            if (d < 0.5f) blend(c, x + i, y + j, mix(a, b, (i < 0 ? 0 : i) * 255 / fw) & 0xffffff, (int)(cl1(0.5f - d) * 255));
            else if (d < G) { float g = 1 - d / G; blend(c, x + i, y + j, b == 0xb8ecff ? 0x46a0ff : a, (int)(g * g * g * 125)); }
        }
    if (!big) return;
    for (int j = -46; j <= 46; j++)
        for (int i = -46; i <= 46; i++) {
            float d = rsq((float)(i * i + j * j)), g = 1 - d / 46;
            if (d < 11.5f) blend(c, x + fw + i, y + th / 2 + j, 0xffffff, (int)(cl1(11.5f - d) * 255));
            else if (g > 0) blend(c, x + fw + i, y + th / 2 + j, b == 0xb8ecff ? 0x4da6ff : a, (int)(g * g * 170));
        }
}

static void draw_frames(uint32_t *px, const int *kind, int n, int have_ip, int warn, int disk)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    (void)kind; (void)n; (void)disk;
    if (have_ip) for (int j = 0; j < 232; j++) for (int i = 0; i < 232; i++) blend(c, 1592 + i, 196 + j, 0xffffff, (int)(cl1(0.5f - box_d(i + 0.5f, j + 0.5f, 232, 232, 22)) * 255));
    if (warn) for (int j = 0; j < 58; j++) for (int i = 0; i < 1728; i++) blend(c, 96 + i, 902 + j, 0xb3263a, (int)(cl1(0.5f - box_d(i + 0.5f, j + 0.5f, 1728, 58, 18)) * 190));
}

typedef struct { const char *name, *sub, *right; double frac; int kind, no_pct; } row_t;

static uint32_t state_col(int kind) { return kind == 3 ? 0xff8f8f : kind == 4 ? 0x5cf0a8 : kind == 2 ? 0xffcf5c : kind == 1 ? SKY : SOFT; }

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
        if (ui_base) { draw_back(ui_base); draw_mark(ui_base); }
        skey[0] = -1;
    }
    uint32_t *const base = ui_base, *const still = ui_still, *const work = ui_work;
    uint32_t *px = work && pitch == UI_W ? work : video;
    int key[8] = { n, s->have_ip, (warn != NULL) | (s->disk_total > 0) << 1, 0, 0, 0, 0, 0 };
    for (int i = 0; i < n; i++) key[3 + i] = kind[i] = row[i].kind;
    if (!still || pitch != UI_W) {
        if (pitch == UI_W && base) memcpy(px, base, bytes);
        else if (pitch == UI_W) { draw_back(px); draw_mark(px); }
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
    put_right(c, 1824, 97, TX(s, S_REST), OUTFIT_400, 28, 0, 0xffd27a);

    /* the page's code, the QR code, the address */
    float free_x = 1824; /* what is at the right starts here */
    {
        int R = s->have_ip ? 1562 : 1824;
        char url[64];
        if (s->pin[0]) {
            put_right(c, R, 255, NX(s, N_CODE), OUTFIT_400, 28, 0, SOFT);
            put_right(c, R, 338, s->pin, OUTFIT_600, 84, 4, 0xffffff);
            free_x = R - type_width(s->pin, OUTFIT_600, 84, 4);
        } else {
            const char *o = s->lang == 1 ? "Abra no celular" : s->lang == 2 ? "Telefonda açın" : "Open on your phone";
            put_right(c, R, 302, o, OUTFIT_400, 28, 0, SOFT);
            free_x = R - type_width(o, OUTFIT_400, 28, 0);
        }
        snprintf(url, sizeof(url), "%s:%d", s->ip, s->port);
        const char *l = s->have_ip ? url : TX(s, S_OFFLINE);
        put_right(c, R, s->pin[0] ? 390 : 344, l, OUTFIT_400, 28, 0, s->have_ip ? SKY : 0xffcf5c);
        if (R - type_width(l, OUTFIT_400, 28, 0) < free_x) free_x = R - type_width(l, OUTFIT_400, 28, 0);
        if (s->have_ip) {
            uint8_t m[QR_MAX * QR_MAX];
            snprintf(url, sizeof(url), "http://%s:%d", s->ip, s->port);
            int q = qr_make(url, m), unit = q ? 204 / q : 0, off = (232 - unit * q) / 2;
            for (int j = 0; j < q; j++) for (int i = 0; i < q; i++) if (m[j * q + i]) rect(c, 1592 + off + i * unit, 196 + off + j * unit, unit, unit, 0x06102a);
        }
    }

    /* the one shown big */
    const int hero = featured(kind, n);
    int run = 0;
    for (int i = 0; i < s->n_dl; i++) run += s->dl[i].state == 0;
    char t[300], st[200], num[24];
    const char *rest = "";
    if (n == 0) {
        put(c, 93, 324, type_fit(TX(s, S_NONE), OUTFIT_600, 84, -1.5f, free_x - 160, t, sizeof(t)), OUTFIT_600, 84, -1.5f, 0xffffff);
        put(c, 96, 396, TX(s, S_NONE2), OUTFIT_400, 34, 0, SOFT);
        beam(c, 96, 664, 1728, 6, 0, 0, 0, 1);
    } else {
        const row_t *r = &row[hero];
        const int dl = hero < s->n_dl && hero < rows, going = dl && s->dl[hero].state == 0;
        first_part(r->sub, s->lang, st, sizeof(st), &rest);
        put(c, 96, 235, type_fit(going ? NX(s, N_NOW) : st, OUTFIT_500, 28, 0, free_x - 160, t, sizeof(t)), OUTFIT_500, 28, 0, state_col(r->kind));
        int ts = 84;
        while (ts > 52 && type_width(r->name, OUTFIT_600, ts, -ts / 56.0f) > free_x - 160) ts -= 16;
        put(c, 96 - ts / 28.0f, 324 - (84 - ts) / 4, type_fit(r->name, OUTFIT_600, ts, -ts / 56.0f, free_x - 160, t, sizeof(t)), OUTFIT_600, ts, -ts / 56.0f, 0xffffff);
        if (!r->no_pct) {
            snprintf(num, sizeof(num), "%d", (int)(r->frac * 100));
            float x = put(c, 80, 596, num, OUTFIT_200, 300, -12, 0xffffff);
            put(c, x + 30, 596, "%", OUTFIT_300, 110, 0, r->kind == 1 ? SKY : state_col(r->kind));
        }
        /* the numbers: of all that runs; or the size of this one */
        float x = r->no_pct ? 96 : 640;
        const double speed = !dl ? 0 : run > 1 || !going ? s->dl[hero].speed : s->total_speed;
        if (r->kind == 1 && speed > 1) {
            const char *u = amount(speed, s->lang, num, sizeof(num));
            put(c, x, 452, NX(s, N_SPEED), OUTFIT_400, 28, 0, SOFT);
            float e = put(c, x, 527, num, OUTFIT_400, 64, 0, 0xffffff), l = x + type_width(NX(s, N_SPEED), OUTFIT_400, 28, 0);
            snprintf(buf, sizeof(buf), "%s/s", u);
            e = put(c, e + 14, 527, buf, OUTFIT_500, 34, 0, SOFT);
            x = (e > l ? e : l) + 84;
        }
        long long left = dl ? s->dl[hero].eta : !dl && s->inst_present && r->name == s->inst_name ? s->inst_eta : !dl && s->job_present && r->name == s->job_cur ? s->job_eta : -1;
        if (r->kind == 1 && left >= 0 && left < 360000) {
            if (left >= 3600) snprintf(num, sizeof(num), "%dh%02d", (int)(left / 3600), (int)(left % 3600 / 60));
            else snprintf(num, sizeof(num), "%d:%02d", (int)(left / 60), (int)(left % 60));
            put(c, x, 452, NX(s, N_LEFT), OUTFIT_400, 28, 0, SOFT);
            float e = put(c, x, 527, num, OUTFIT_400, 64, 0, 0xffffff), l = x + type_width(NX(s, N_LEFT), OUTFIT_400, 28, 0);
            x = (e > l ? e : l) + 84;
        }
        double got = dl ? (double)s->dl[hero].done : 0, all = dl ? (double)s->dl[hero].size : 0;
        if (!dl && s->job_present && r->name == s->job_cur) { got = (double)s->job_done; all = (double)s->job_total; }
        if (all > 0) {
            char g[24], ga[24];
            const char *u = amount(got, s->lang, g, sizeof(g)), *ua = amount(all, s->lang, ga, sizeof(ga));
            put(c, x, 452, dl ? NX(s, N_GOT) : "Total", OUTFIT_400, 28, 0, SOFT);
            float e = put(c, x, 527, g, OUTFIT_400, 64, 0, 0xffffff);
            if (strcmp(u, ua)) snprintf(buf, sizeof(buf), "%s %s %s %s", u, NX(s, N_OF), ga, ua);
            else snprintf(buf, sizeof(buf), "%s %s %s", NX(s, N_OF), ga, ua);
            put(c, e + 14, 527, buf, OUTFIT_500, 34, 0, SOFT);
        } else if (r->kind == 2 || r->kind == 3) {
            put(c, x, 527, type_fit(rest[0] ? rest : r->right, OUTFIT_500, 34, 0, 1800 - x, t, sizeof(t)), OUTFIT_500, 34, 0, SOFT);
        }
        uint32_t k = state_col(r->kind);
        beam(c, 96, 664, 1728, 6, (float)r->frac, r->kind == 1 ? 0x1a6cff : k, r->kind == 1 ? 0xb8ecff : k, 1);
    }

    /* the others, side by side */
    for (int i = 0, k = 0; i < n; i++) {
        const row_t *r = &row[i];
        if (i == hero) continue;
        const int x = 96 + k++ * 444, w = r->kind == 2 && r->no_pct && i == n - 1 ? 1824 - x : 396; /* the password's advice is long */
        put(c, x, 776, type_fit(r->name, OUTFIT_500, 34, 0, w, t, sizeof(t)), OUTFIT_500, 34, 0, 0xffffff);
        first_part(r->sub, s->lang, st, sizeof(st), &rest);
        if (i < rows && s->dl[i].state == 0) { /* it runs too: its own speed */
            const char *u = amount(s->dl[i].speed, s->lang, num, sizeof(num));
            snprintf(st, sizeof(st), "%s %s/s", num, u);
        }
        num[0] = 0;
        if (r->kind == 4 && rest[0]) { char *q; snprintf(num, sizeof(num), "%.20s", rest); for (q = num; s->lang && *q; q++) if (*q == '.') *q = ','; }
        else if (!r->no_pct) snprintf(num, sizeof(num), "%d%%", (int)(r->frac * 100));
        float rw = num[0] ? type_width(num, OUTFIT_400, 28, 0) + 20 : 0;
        put(c, x, 821, type_fit(st, OUTFIT_400, 28, 0, w - rw, t, sizeof(t)), OUTFIT_400, 28, 0, state_col(r->kind));
        put_right(c, x + w, 821, num, OUTFIT_400, 28, 0, 0xffffff);
        beam(c, x, 846, 396, 4, r->no_pct ? 0 : (float)r->frac, state_col(r->kind), state_col(r->kind), 0);
    }
    if (warn) put(c, 124, 941, type_fit(warn, OUTFIT_500, 28, 0, 1670, t, sizeof(t)), OUTFIT_500, 28, 0, 0xffffff);

    /* the console */
    float x = 96;
    if (s->link >= 0) x = put(c, x, 1017, s->link != 1 ? NX(s, N_NET) : s->ssid[0] ? s->ssid : "Wi-Fi", OUTFIT_400, 28, 0, SOFT) + 48;
    snprintf(buf, sizeof(buf), NX(s, N_ACT), s->active_dl, s->total_dl);
    if (run > 1) { /* all of them together */
        const char *u = amount(s->total_speed, s->lang, num, sizeof(num));
        snprintf(a, sizeof(a), ": %s %s/s", num, u);
        strncat(buf, a, sizeof(buf) - strlen(buf) - 1);
    }
    x = put(c, x, 1017, buf, OUTFIT_400, 28, 0, SOFT) + 48;
    if (s->disk_total > 0) {
        const char *u = amount((double)s->disk_free, s->lang, num, sizeof(num));
        snprintf(a, sizeof(a), "%s %s", num, u);
        snprintf(buf, sizeof(buf), NX(s, N_FREE), a);
        x = put(c, x, 1017, buf, OUTFIT_400, 28, 0, s->disk_free < s->disk_total / 10 ? 0xffcf5c : SOFT) + 48;
    }
    fmt_time(s->uptime_s, a, sizeof(a), s->lang == 1);
    snprintf(buf, sizeof(buf), NX(s, N_UP), a);
    x = put(c, x, 1017, buf, OUTFIT_400, 28, 0, SOFT) + 48;
    snprintf(buf, sizeof(buf), "v%s", s->version);
    x = put(c, x, 1017, buf, OUTFIT_400, 28, 0, SOFT);
    put_right(c, 1824, 1017, NX(s, N_FOOT), OUTFIT_400, 28, 0, SOFT);
    ap_gap(x, 1824 - type_width(NX(s, N_FOOT), OUTFIT_400, 28, 0));
    ap_hint(c, s, 1017, OUTFIT_400, 0xdfe8ff);
    if (px != video) memcpy(video, px, bytes);
}
