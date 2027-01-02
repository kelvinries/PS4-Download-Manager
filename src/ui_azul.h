/* The TV in the blue theme (web/tema-azul.css), made after the model Kelvin chose on 01/01/2027, "Largada" (assets/intro-src/maquetes-tv/azul-novo/B62.html):
 * the whole screen is the progress bar. A slanted blue field goes from the left to the right with the download that runs; its number is as
 * tall as it can be. At the right the others, along the same slant, and the code to open the page. The letters are Saira Italic, drawn by
 * src/type.c. Included by ui.c for UI_THEME 3. What is still is kept (ui_base: behind the field; ui_still: with the field and the number). */
#include <emmintrin.h>
#include "type.h"
#include "ui_partes.h"
enum { N_FOOT, N_NET, N_SPEED, N_LEFT, N_GOT, N_OF, N_FREE, N_NOW, N_CODE, N_OPEN, N_HOW, N_S1, N_S2, N_S3, N_PREP };
static const str_t N[] = {
    [N_FOOT] = { "O botão PS volta ao menu", "The PS button opens the menu", "PS düğmesi menüye döner" },
    [N_NET] = { "Cabo", "Cable", "Kablo" },
    [N_SPEED] = { "Velocidade", "Speed", "Hız" },
    [N_LEFT] = { "Falta", "Time left", "Kalan" },
    [N_GOT] = { "Baixado", "Downloaded", "İndirilen" },
    [N_OF] = { "de", "of", "/" },
    [N_FREE] = { "livres", "free", "boş" },
    [N_NOW] = { "Baixando agora", "Downloading now", "Şimdi indiriliyor" },
    [N_CODE] = { "Código da página", "Page code", "Sayfa kodu" },
    [N_OPEN] = { "Abra no celular", "Open on your phone", "Telefonda açın" },
    [N_HOW] = { "Como usar", "How to use", "Nasıl kullanılır" },
    [N_S1] = { "Aponte o celular para o código", "Point your phone at the code", "Telefonu koda tutun" },
    [N_S2] = { "Cole o link na página que abrir", "Paste the link on the page", "Bağlantıyı sayfaya yapıştırın" },
    [N_S3] = { "Aperte Baixar: o PS4 faz o resto", "Press Download: the PS4 does the rest", "İndir'e basın: gerisini PS4 yapar" },
    [N_PREP] = { "Baixando", "Downloading", "İndiriliyor" },
};
#define NX(s, id) ((s)->lang == 1 ? N[id].pt : (s)->lang == 2 ? N[id].tr : N[id].en)
#define SOFT 0xa9c6f2
#define PALE 0xcfe2ff
#define WARM 0xffd58a
#define SLANT (250.0f / 1080) /* how much the field's edge goes back at each line */

/* e to the -v */
static float fade(float v)
{
    float q = 1 / (1 + v / 64 + v * v / 8192);
    for (int i = 0; i < 6; i++) q *= q;
    return q;
}

/* what is behind the field: near black, some blue at the bottom right */
static void draw_back(uint32_t *px)
{
    static const float A[3] = { 2, 6, 14 }, B[3] = { 4, 21, 52 }, C[3] = { 6, 42, 108 };
    for (int y = 0; y < UI_H; y++)
        for (int x = 0; x < UI_W; x++) {
            float t = cl1((x * 0.985f + y * 0.174f) / (UI_W * 0.985f + UI_H * 0.174f)), u = (UI_W - x) / 900.0f, v = (UI_H - y) / 700.0f, g = cl1(1 - rsq(u * u + v * v) / 0.7f), dt = noise(x, y) / 256.0f;
            uint32_t o = 0xff000000u;
            for (int k = 0; k < 3; k++) { float c = A[k] + (B[k] - A[k]) * t; c += (C[k] - c) * g; o |= (uint32_t)(c + dt) << (16 - 8 * k); }
            px[y * UI_W + x] = o;
        }
}

/* the field's colours by state: at the left, near the edge, at the edge; its light; its line */
static const uint32_t FIELD[5][5] = {
    { 0x132444, 0x24406f, 0x3d5d92, 0x6f8fc4, 0xdfeaff }, { 0x012a6e, 0x0356c5, 0x2b8bff, 0x5fb0ff, 0xe6f3ff }, { 0x2c1f06, 0x5f4511, 0x8c671a, 0xffc864, 0xffe7b4 },
    { 0x3a0f1c, 0x701c30, 0x9c2a42, 0xff8f8f, 0xffd9d9 }, { 0x03382a, 0x07644a, 0x0f8f69, 0x5fe8b8, 0xdcfff1 },
};

/* the field up to edge (on the first line), over base. Everything but the colour along x depends on x + y * SLANT only, so each line is the
 * same small table read from another place */
#define SUB 4
#define OVER ((UI_W + 260) * SUB)
typedef struct { uint16_t lx[UI_W + 2][4], over[OVER][4], keep[OVER][4], dt[64][66][4]; } field_t; /* blue, green, red, nothing */
static inline __m128i two(const uint16_t *a, const uint16_t *b) { return _mm_unpacklo_epi64(_mm_loadl_epi64((const __m128i *)a), _mm_loadl_epi64((const __m128i *)b)); }

static void draw_field(uint32_t *px, const uint32_t *base, int edge, int kind)
{
    static field_t *m;
    const uint32_t *f = FIELD[kind];
    if (!m) {
        m = calloc(1, sizeof(*m));
        if (m) for (int y = 0; y < 64; y++) for (int x = 0; x < 66; x++) for (int k = 0; k < 3; k++) m->dt[y][x][k] = (uint16_t)(noise(x & 63, y) >> 1);
    }
    if (!m) { memcpy(px, base, (size_t)UI_W * UI_H * 4); return; }
    for (int x = 0; x < UI_W; x++) {
        float t = cl1((float)x / (edge > 1 ? edge : 1));
        for (int k = 0; k < 3; k++) {
            float a = f[0] >> 8 * k & 255, b = f[1] >> 8 * k & 255, c = f[2] >> 8 * k & 255;
            m->lx[x][k] = (uint16_t)((t < 0.55f ? a + (b - a) * t / 0.55f : b + (c - b) * (t - 0.55f) / 0.45f) * 128);
        }
    }
    for (int i = 0; i < OVER; i++) {
        const float u = (float)i / SUB, d = fab(u - edge) * 0.974f;
        float c[3] = { 0, 0, 0 }, al = 0;
        for (int n = 0; n < 7; n++) { /* the light stripes, each narrower and weaker */
            float w = 70 - 8 * n, x0 = edge - 130 - 150 * n, in = cl1(u - x0 + 0.5f) * cl1(x0 + w - u + 0.5f) * (0.085f - 0.011f * n);
            if (in > 0) { for (int k = 0; k < 3; k++) c[k] += (255 - c[k]) * in; al += (1 - al) * in; }
        }
        if (d < 110) {
            float g = 0;
            for (int k = -4; k <= 4; k++) { float e = (d + k * 5) / 26; g += fade(e * e / 2); }
            g *= 5 * 0.01534f;
            for (int k = 0; k < 3; k++) c[k] += ((f[3] >> 8 * k & 255) - c[k]) * g;
            al += (1 - al) * g;
            g = cl1(3.5f - d);
            for (int k = 0; k < 3; k++) c[k] += ((f[4] >> 8 * k & 255) - c[k]) * g;
            al += (1 - al) * g;
        }
        for (int k = 0; k < 3; k++) { m->over[i][k] = (uint16_t)(c[k] * 128); m->keep[i][k] = (uint16_t)((1 - al) * 65535); }
    }
    const __m128i zero = _mm_setzero_si128();
    for (int y = 0; y < UI_H; y++) {
        const int at = (int)(y * SLANT * SUB), ay = y * 141 / UI_H; /* darker to the bottom */
        int in = edge - (int)(y * SLANT), end = in + 120;
        uint32_t *p = px + y * UI_W;
        const uint32_t *b = base + y * UI_W;
        in = in < 0 ? 0 : in > UI_W ? UI_W : in & ~1; /* two points at a time; the line covers where they meet */
        end = end < 0 ? 0 : end > UI_W ? UI_W : end & ~1;
        const __m128i iy = _mm_set1_epi16((short)(ay ? (256 - ay) << 8 : 65535)), dark = _mm_set_epi16(0, (short)(ay), (short)(3 * ay), (short)(7 * ay), 0, (short)(ay), (short)(3 * ay), (short)(7 * ay));
        for (int x = 0; x < end; x += 2) {
            const int o = x * SUB + at;
            const __m128i ov = two(m->over[o], m->over[o + SUB]), ke = two(m->keep[o], m->keep[o + SUB]);
            __m128i v = x < in ? _mm_add_epi16(_mm_mulhi_epu16(_mm_loadu_si128((const __m128i *)m->lx[x]), iy), dark)
                               : _mm_slli_epi16(_mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)(b + x)), zero), 7);
            v = _mm_add_epi16(_mm_add_epi16(_mm_mulhi_epu16(v, ke), ov), _mm_loadu_si128((const __m128i *)m->dt[y & 63][x & 63]));
            _mm_storel_epi64((__m128i *)(p + x), _mm_or_si128(_mm_packus_epi16(_mm_srli_epi16(v, 7), zero), _mm_set1_epi32((int)0xff000000u)));
        }
        if (end < UI_W) memcpy(p + end, b + end, (size_t)(UI_W - end) * 4);
    }
}

static int num_size(const char *num) { return strlen(num) > 2 ? 440 : 560; } /* 100 would reach the list */

/* the soft shadow of the great number: the same number drawn 8 times smaller, blurred and laid back */
static void num_shadow(cv_t *c, const char *num, int size)
{
    enum { W = UI_W / 8, H = UI_H / 8, R = 4 };
    uint32_t *m = calloc((size_t)W * H, 4);
    unsigned char *a = malloc((size_t)W * H * 2), *t = a + W * H;
    if (m && a) {
        type_draw(m, W, W, H, 76 / 8.0f, (737 + 24) / 8, num, SAIRA_800, size / 8, -size / 160.0f, 0xffffff);
        for (int i = 0; i < W * H; i++) a[i] = (unsigned char)(m[i] & 255);
        for (int pass = 0; pass < 3; pass++) {
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int s = 0; for (int k = -R; k <= R; k++) if (x + k >= 0 && x + k < W) s += a[y * W + x + k]; t[y * W + x] = (unsigned char)(s / (2 * R + 1)); }
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int s = 0; for (int k = -R; k <= R; k++) if (y + k >= 0 && y + k < H) s += t[(y + k) * W + x]; a[y * W + x] = (unsigned char)(s / (2 * R + 1)); }
        }
        for (int Y = 0; Y < H - 1; Y++)
            for (int X = 0; X < W - 1; X++) {
                const unsigned char *q = a + Y * W + X;
                if (!(q[0] | q[1] | q[W] | q[W + 1])) continue;
                for (int y = 0; y < 8; y++)
                    for (int x = 0; x < 8; x++) blend(c, X * 8 + x, Y * 8 + y, 0x00103c, ((q[0] * (8 - x) + q[1] * x) * (8 - y) + (q[W] * (8 - x) + q[W + 1] * x) * y) * 35 >> 12);
            }
    }
    free(m);
    free(a);
}

/* an arrow that leans like the letters: k its size, w half of its line; the line below it too */
static void arrow(cv_t *c, int cx, int cy, float k, float w, float lean, uint32_t col)
{
    const int A = (int)(46 * k + w) + 4, L = (int)(A * (1 + lean)) + 2;
    for (int j = -A; j < A; j++)
        for (int i = -L; i < L; i++) {
            float y = j + 0.5f, x = i + 0.5f + y * lean, d = line_d(x, y, 0, -36 * k, 0, 22 * k), a = line_d(x, y, -25 * k, -2 * k, 0, 23 * k), b = line_d(x, y, 25 * k, -2 * k, 0, 23 * k), e = line_d(x, y, -29 * k, 40 * k, 29 * k, 40 * k);
            if (a < d) d = a;
            if (b < d) d = b;
            if (e < d) d = e;
            if (d < w + 0.5f) blend(c, cx + i, cy + j, col, (int)(cl1(w + 0.5f - d) * 255));
        }
}

/* the icon and the name */
static void draw_mark(cv_t *c)
{
    for (int j = 0; j < 70; j++)
        for (int i = 0; i < 70; i++) {
            float d = box_d(i + 0.5f, j + 0.5f, 70, 70, 18), in = cl1(0.5f - d);
            if (in <= 0) continue;
            blend(c, 96 + i, 58 + j, mix(0x2f86ff, 0x02307c, (i + j) * 255 / 138) & 0xffffff, (int)(in * 255));
            blend(c, 96 + i, 58 + j, 0x9cc8ff, (int)(in * cl1(1.5f + d) * 178));
        }
    arrow(c, 131, 93, 0.547f, 3, 0, 0xffffff);
    put(c, 186, 106, "PS4 Download Manager", SAIRA_700, 38, 0, 0xffffff);
}

/* a slanted bar with light around the part that is done; over: the field is behind it */
static void slant_bar(cv_t *c, int x, int y, int w, float f, uint32_t col, int over)
{
    const int H = 16, G = 18;
    const float fw = w * cl1(f);
    for (int j = -G; j < H + G; j++) {
        const float off = (H / 2.0f - j - 0.5f) * 0.231f;
        for (int i = -G; i < w + G; i++) {
            const float u = i + 0.5f - off;
            if (j >= 0 && j < H) {
                float in = cl1(u + 0.5f) * cl1(w - u + 0.5f);
                if (in > 0) blend(c, x + i, y + j, over ? 0x000c2d : 0x78afff, (int)(in * (over ? 128 : 46)));
            }
            if (fw < 1) continue;
            float dx = u < 0 ? -u : u > fw ? u - fw : 0, dy = j < 0 ? -j : j >= H ? j - H + 1 : 0;
            if (dy == 0 && dx < 0.5f) blend(c, x + i, y + j, col, (int)(cl1(u + 0.5f) * cl1(fw - u + 0.5f) * (85 + 170 * cl1(u / fw))));
            else { float d = 1 - rsq(dx * dx + dy * dy) / G; if (d > 0) blend(c, x + i, y + j, col, (int)(d * d * 90)); }
        }
    }
}

/* the colours of a state in the list; lighter when the field is behind */
static uint32_t state_col(int kind, int over)
{
    static const uint32_t C[2][5] = { { 0xa9c6f2, 0x4fa2ff, 0xffc257, 0xff8f8f, 0x37d69a }, { 0xd3e7ff, 0xd3e7ff, 0xffe3ad, 0xffd0d0, 0xb4ffe0 } };
    return C[over][kind];
}

/* the still part: the field, the mark, the great number, the plates */
static void draw_still(uint32_t *px, const uint32_t *base, const int *key, const char *num)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    draw_field(px, base, key[0], key[1]);
    draw_mark(c);
    if (num[0]) {
        const int size = num_size(num);
        num_shadow(c, num, size);
        float x = put(c, 76, 737, num, SAIRA_800, size, -size / 20.0f, 0xffffff);
        put(c, x + 36, 737, "%", SAIRA_600, 220, 0, key[1] == 1 ? 0xbfe0ff : state_col(key[1], 1));
    } else arrow(c, 400, 545, 4.4f, 30, 0.231f, 0xffffff);
    if (key[3]) fill_round(c, 1592, 706, 232, 232, 21, 0xffffff, 255);
    if (key[4]) fill_round(c, 96, 970, 1728, 56, 10, 0xb3263a, 225);
}

/* one of the numbers at the bottom; returns where the next one goes */
static float cell(cv_t *c, float x, const char *label, const char *num, const char *unit)
{
    float a = put(c, x, 875, label, SAIRA_400, 30, 0, PALE), b = put(c, x, 950, num, SAIRA_700, 76, 0, 0xffffff);
    if (unit[0]) b = put(c, b + 10, 950, unit, SAIRA_500, 36, 0, 0xffffff);
    if (a > b) b = a;
    return (float)(((int)b + 64 + 23) / 24 * 24 + 6); /* in steps, so the next one does not shake when a digit changes */
}

static void draw_main_new(uint32_t *video, int pitch, const ui_state_t *s)
{
    static int skey[10];
    static char sub[5][256], right[5][40], name[200];
    row_t row[5];
    int kind[5];
    char buf[256];
    int rows;
    const int n = make_rows(s, row, sub, right, name, &rows);
    const char *const warn = warning(s);

    for (int i = 0; i < n; i++) { row[i].sub = sub[i]; row[i].right = right[i]; kind[i] = row[i].kind; }
    const int hero = featured(kind, n);
    int run = 0;
    for (int i = 0; i < s->n_dl; i++) run += s->dl[i].state == 0;
    char t[300], st[200], num[24], num2[24], big[8] = "";
    const char *rest = "";
    if (n && !row[hero].no_pct) snprintf(big, sizeof(big), "%d", (int)(cl1((float)row[hero].frac) * 100));

    /* the still part, drawn again only when the field moves (in steps of 2 points), the number changes or a plate comes or goes */
    const size_t bytes = (size_t)UI_W * UI_H * 4;
    if (ui_own != UI_THEME) { /* the first picture of this theme */
        ui_own = UI_THEME;
        if (!ui_base) ui_base = malloc(bytes);
        if (!ui_still && ui_base) ui_still = malloc(bytes);
        if (!ui_work) ui_work = malloc(bytes);
        if (ui_base) draw_back(ui_base);
        skey[0] = -1;
    }
    uint32_t *const base = ui_base, *const still = ui_still, *const work = ui_work;
    uint32_t *px = work && pitch == UI_W ? work : video;
    const float part = n && !row[hero].no_pct ? cl1((float)row[hero].frac) : 0;
    const int edge = 125 + (int)(part * UI_W / 2) * 2 + (part >= 1 ? 400 : 0); /* done: the whole screen */
    int key[10] = { edge, n ? kind[hero] : 1, n ? atoi(big[0] ? big : "-1") : -1, s->have_ip != 0, warn != NULL, 0, 0, 0, 0, 0 };
    if (!still || pitch != UI_W) { /* no memory for the kept pictures: plain, but all the words */
        for (int y = 0; y < UI_H; y++) for (int x = 0; x < UI_W; x++) px[y * pitch + x] = 0xff041534u;
        cv_t cv = { px, pitch };
        if (key[3]) fill_round(&cv, 1592, 706, 232, 232, 21, 0xffffff, 255);
        if (big[0]) put(&cv, 76, 737, big, SAIRA_800, num_size(big), -num_size(big) / 20.0f, 0xffffff);
    } else {
        if (memcmp(key, skey, sizeof(key))) {
            draw_still(still, base, key, big);
            memcpy(skey, key, sizeof(key));
        }
        memcpy(px, still, bytes);
    }
    cv_t cv = { px, pitch }, *c = &cv;

    /* the one that runs */
    if (n == 0) {
        int z = 76;
        while (z > 40 && type_width(TX(s, S_NONE), SAIRA_600, z, 0) > 1080) z -= 4;
        put(c, 96, 276, TX(s, S_NONE), SAIRA_600, z, 0, 0xffffff);
        put(c, 96, 875, type_fit(TX(s, S_NONE2), SAIRA_400, 34, 0, 1080, t, sizeof(t)), SAIRA_400, 34, 0, PALE);
    } else {
        const row_t *r = &row[hero];
        const int dl = hero < rows, going = dl && s->dl[hero].state == 0;
        first_part(r->sub, s->lang, st, sizeof(st), &rest);
        put(c, 96, 219, going ? NX(s, N_NOW) : type_fit(st, SAIRA_400, 30, 0, 1000, t, sizeof(t)), SAIRA_400, 30, 0, going ? PALE : state_col(r->kind, 1));
        int z = 46;
        while (z > 34 && type_width(r->name, SAIRA_600, z, 0) > 1080) z -= 2;
        put(c, 96, 270, type_fit(r->name, SAIRA_600, z, 0, 1080, t, sizeof(t)), SAIRA_600, z, 0, 0xffffff);

        double got = dl ? (double)s->dl[hero].done : 0, all = dl ? (double)s->dl[hero].size : 0;
        const int job = !dl && s->job_present && r->name == s->job_cur;
        if (job && strcmp(s->job_op, "delete")) { got = (double)s->job_done; all = (double)s->job_total; }
        const double speed = going ? s->dl[hero].speed : 0;
        const long long left = dl ? s->dl[hero].eta : job ? s->job_eta : s->inst_eta;
        float x = 96;
        if (speed > 1) {
            const char *u = amount(speed, s->lang, num, sizeof(num));
            snprintf(buf, sizeof(buf), "%s/s", u);
            x = cell(c, x, NX(s, N_SPEED), num, buf);
        }
        if (r->kind == 1 && left >= 0 && left < 360000) {
            if (left >= 3600) snprintf(num, sizeof(num), "%dh%02d", (int)(left / 3600), (int)(left % 3600 / 60));
            else snprintf(num, sizeof(num), "%d:%02d", (int)(left / 60), (int)(left % 60));
            x = cell(c, x, NX(s, N_LEFT), num, "");
        }
        if (got > 0) {
            const char *u = amount(got, s->lang, num, sizeof(num)), *ua = amount(all, s->lang, num2, sizeof(num2));
            if (all <= 0) snprintf(buf, sizeof(buf), "%s", u);
            else if (strcmp(u, ua)) snprintf(buf, sizeof(buf), "%s %s %s %s", u, NX(s, N_OF), num2, ua);
            else snprintf(buf, sizeof(buf), "%s %s %s", NX(s, N_OF), num2, ua);
            cell(c, x, dl ? NX(s, N_GOT) : st, num, buf);
        }
    }

    /* the others, along the slant; with none, how to use the app */
    if (n < 2) {
        static const int STEP[3] = { N_S1, N_S2, N_S3 };
        put(c, 1418, 104, NX(s, N_HOW), SAIRA_600, 46, 0, 0xffffff);
        for (int i = 0; i < 3; i++) {
            const int y = 206 + i * 116, x = 1394 - i * 27;
            snprintf(num, sizeof(num), "%d", i + 1);
            put(c, x, y + 18, num, SAIRA_800, 84, 0, edge - (int)(y * SLANT) > x ? 0xbfe0ff : 0x2b8bff);
            const char *p = NX(s, STEP[i]);
            const int w = 1824 - x - 76;
            lines(c, x + 76, type_width(p, SAIRA_600, 28, 0) > w ? y - 18 : y, p, SAIRA_600, 28, w, 2, 36, 0xffffff);
        }
    } else
        for (int i = 0, k = 0; i < n; i++) {
            const row_t *r = &row[i];
            if (i == hero) continue;
            const int y = 64 + k * 142, x = 1418 - k * 33, over = edge - (int)((y + 60) * SLANT) > x + 20;
            int right_x = 1824;
            k++;
            first_part(r->sub, s->lang, st, sizeof(st), &rest);
            if (i < rows && s->dl[i].state == 0) { /* it runs too: its own speed */
                const char *u = amount(s->dl[i].speed, s->lang, num, sizeof(num));
                if (s->dl[i].speed > 1) snprintf(st, sizeof(st), "%s %s/s", num, u);
                else snprintf(st, sizeof(st), "%s", NX(s, N_PREP));
            }
            if (!r->no_pct) {
                snprintf(num, sizeof(num), "%d%%", (int)(r->frac * 100));
                put_right(c, 1824, y + 34, num, SAIRA_700, 40, 0, 0xffffff);
                right_x -= (int)type_width("100%", SAIRA_700, 40, 0) + 18;
            }
            put(c, x, y + 31, type_fit(r->name, SAIRA_600, 28, 0, right_x - x, t, sizeof(t)), SAIRA_600, 28, 0, 0xffffff);
            if (r->no_pct && r->kind == 2) { /* it waits for a password: the advice takes the bar's place */
                lines(c, x, y + 67, r->sub, SAIRA_400, 28, 1824 - x, 3, 35, state_col(2, over));
                continue;
            }
            put(c, x, y + 67, type_fit(st, SAIRA_400, 28, 0, 1824 - x, t, sizeof(t)), SAIRA_400, 28, 0, state_col(r->kind, over));
            slant_bar(c, x, y + 83, 1824 - x, r->no_pct ? 0 : (float)r->frac, state_col(r->kind, 0), over);
        }

    /* how to open the page, and the console */
    {
        const int x = s->have_ip ? 1562 : 1824, over = edge - (int)(800 * SLANT) > x - 120;
        const uint32_t soft = over ? 0xd3e7ff : SOFT;
        char url[64];
        if (s->pin[0]) {
            put_right(c, x, 735, NX(s, N_CODE), SAIRA_400, 28, 0, soft);
            put_right(c, x, 845, s->pin, SAIRA_800, 120, 0, 0xffffff);
        } else {
            put_right(c, x, 845, NX(s, N_OPEN), SAIRA_600, 34, 0, 0xffffff);
        }
        snprintf(url, sizeof(url), "%s:%d", s->ip, s->port);
        put_right(c, x, 893, s->have_ip ? url : TX(s, S_OFFLINE), SAIRA_600, 28, 0, s->have_ip ? 0xffffff : WARM);
        buf[0] = 0;
        if (s->link >= 0) snprintf(buf, sizeof(buf), "%s", s->link != 1 ? NX(s, N_NET) : s->ssid[0] ? type_fit(s->ssid, SAIRA_400, 28, 0, 150, t, sizeof(t)) : "Wi-Fi");
        if (s->disk_total > 0) {
            const char *u = amount((double)s->disk_free, s->lang, num, sizeof(num));
            size_t k = strlen(buf);
            snprintf(buf + k, sizeof(buf) - k, "%s%s %s %s", k ? " · " : "", num, u, NX(s, N_FREE));
        }
        put_right(c, x, 928, buf, SAIRA_400, 28, 0, s->disk_total > 0 && s->disk_free < s->disk_total / 10 ? WARM : soft);
        if (s->have_ip) {
            uint8_t m[QR_MAX * QR_MAX];
            snprintf(url, sizeof(url), "http://%s:%d", s->ip, s->port);
            int q = qr_make(url, m), unit = q ? 204 / q : 0, off = (232 - unit * q) / 2;
            for (int j = 0; j < q; j++) for (int i = 0; i < q; i++) if (m[j * q + i]) rect(c, 1592 + off + i * unit, 706 + off + j * unit, unit, unit, 0x0a1020);
        }
    }

    /* the last line: what is wrong, or the two advices */
    if (warn) put(c, 124, 1008, type_fit(warn, SAIRA_600, 28, 0, 1670, t, sizeof(t)), SAIRA_600, 28, 0, 0xffffff);
    else {
        float x = put(c, 96, 1013, NX(s, N_FOOT), SAIRA_400, 28, 0, PALE);
        if (run > 1) { /* all of them together */
            const char *u = amount(s->total_speed, s->lang, num, sizeof(num));
            snprintf(buf, sizeof(buf), "Total: %s %s/s", num, u);
            x = put(c, x + 48, 1013, buf, SAIRA_600, 28, 0, 0xffffff);
        }
        ap_gap(x, 1060); /* up to the slanted edge */
        ap_hint(c, s, 1013, SAIRA_400, 0xffffff);
        put_right(c, 1824, 1013, TX(s, S_REST), SAIRA_400, 28, 0, WARM);
    }
    if (px != video) memcpy(video, px, bytes);
}
