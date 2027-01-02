/* The TV in the gold theme (web/tema-ouro.css), after the model Kelvin chose on 01/01/2027, "Deserto" (assets/intro-src/maquetes-tv/ouro-novo/H62.png):
 * the sun crosses the sky of a desert, and where it is tells how much is done: night at both ends, day in the middle. The letters are
 * Urbanist. The dunes are worked out once (ui_base, with nothing but their own colours), the sky and their light when the percent
 * changes (ui_still). Included by ui.c for UI_THEME 2. */
#include "ui_cena.h"
#define INK 0xfff3d8
#define SOFT 0xffe2b4
#define WARM 0xffd98a
#define SUN_R 76
static const uint32_t STATE_COL[5] = { 0xe8d2aa, 0xffd98a, 0xe6d6b4, 0xffb09a, 0xb4efa4 };

typedef struct {
    float rid[4][UI_W]; /* the dunes' lines, from the far one */
    float dot[120][2];  /* the sun's way */
    float star[190][4];
    int dots;
} desert_t;
static desert_t *g_des;

static void sun_at(float p, float *x, float *y) { *x = 600 + 1160 * p; *y = 790 - 590 * (float)dsin(3.14159265 * p); }

/* x to the 1.35, 0..1 */
static float pow135(float x)
{
    if (x <= 0) return 0;
    union { float f; uint32_t u; } v = { x };
    const float e = (float)((int)(v.u >> 23) - 127);
    v.u = (v.u & 0x7fffff) | 0x3f800000;
    const float m = v.f, l = e + (-2.153620718f + m * (3.047884161f + m * (-1.051875031f + m * 0.158248731f))); /* log2 */
    return fexp(l * 1.35f * 0.69314718f);
}

/* the dunes: each with the curve that falls from its top and splits light from shade, and the wind's lines on the sand */
static void draw_dunes(uint32_t *px)
{
    static const struct { float y, a, l, p; rgb_t hi, lo; } D[4] = { { 600, 46, 520, .4f, { 150, 84, 36 }, { 64, 32, 20 } }, { 690, 84, 640, 2.4f, { 206, 128, 50 }, { 78, 38, 20 } },
                                                                     { 800, 104, 820, 4.2f, { 238, 164, 68 }, { 74, 34, 16 } }, { 930, 86, 980, .9f, { 226, 142, 62 }, { 52, 24, 12 } } };
    enum { TN = 640 };
    float *t_ = malloc(sizeof(float) * TN * 5 + sizeof(float) * 4096 + sizeof(float) * UI_W * 9);
    if (!t_ || !g_des) { free(t_); for (int i = 0; i < UI_W * UI_H; i++) px[i] = 0xff6e3a18u; return; }
    float *e360 = t_, *e16 = t_ + TN, *e200 = t_ + 2 * TN, *crest = t_ + 3 * TN, *s80 = t_ + 4 * TN, *sn = t_ + 5 * TN, *dx = sn + 4096, *far = dx + 4 * UI_W, *sx = far + 4 * UI_W;
    for (int t = 0; t < TN; t++) {
        e360[t] = fexp(-t / 360.0f); e16[t] = fexp(-t / 16.0f); e200[t] = fexp(-t / 200.0f);
        crest[t] = -t * 1.15f * (float)dsin(t / 120.0 + .5) - 34 * (float)dsin(t / 70.0);
        s80[t] = t / 80.0f;
    }
    for (int i = 0; i < 4096; i++) sn[i] = (float)dsin(i * (6.283185307 / 4096));
#define SN(v) sn[(int)((v) * 651.8986f + 65536) & 4095]
    for (int x = 0; x < UI_W; x++) {
        sx[x] = x / 90.0f;
        for (int i = 0; i < 4; i++) {
            const double w = D[i].l / 3.1, ph = x / w + D[i].p - 1.5707963, n = (double)(int)(ph / 6.283185307 + 1000.5) - 1000, top = (n * 6.283185307 + 1.5707963 - D[i].p) * w;
            g_des->rid[i][x] = D[i].y - D[i].a * pow135(.5f + .5f * (float)dsin(x / w + D[i].p)) - D[i].a * .25f * (float)dsin(x / D[i].l * 7.0 + D[i].p * 2);
            dx[i * UI_W + x] = (float)(x - top);
            far[i * UI_W + x] = smooth((float)w * 2.6f, (float)w * 1.3f, (float)(x - top));
        }
    }
    for (int y = 0; y < UI_H; y++) {
        const float deep = smooth(800, 1000, y) * .74f;
        for (int x = 0; x < UI_W; x++) {
            rgb_t c = { 214, 122, 46 };
            int i = 3;
            while (i > 0 && y < g_des->rid[i][x] + 1) i--; /* the nearest dune that hides the ones behind */
            if (y < g_des->rid[0][x] - 2) { px[y * UI_W + x] = 0xff000000u; continue; }
            for (; i < 4; i++) {
                const float r = g_des->rid[i][x], t = y - r;
                if (t < -1) continue;
                int k = (int)t;
                if (k < 0) k = 0;
                if (k >= TN) k = TN - 1;
                const float d = dx[i * UI_W + x], sh = smooth(-3 - t * .05f, 3 + t * .05f, d - (crest[k] + (k < TN - 1 && t > k ? (crest[k + 1] - crest[k]) * (t - k) : 0))) * far[i * UI_W + x];
                const float rp = SN((t + 22 * SN(sx[x] + s80[k]) + x * .10f) * (.34f - .04f * i)) * .5f + .5f;
                rgb_t q = mixf(D[i].hi, D[i].lo, 1 - e360[k]);
                q = mixf(q, (rgb_t){ 255, 232, 178 }, e16[k] * .5f * (1 - sh));
                q = mixf(q, D[i].lo, .10f * rp * (i > 1 ? 1.5f : .6f));
                q = mixf(q, mixf(D[i].lo, (rgb_t){ 24, 11, 9 }, .45f), sh * .86f);
                q = mixf(q, (rgb_t){ 224, 138, 62 }, (3 - i) * .13f * e200[k]);
                c = mixf(c, q, smooth(-1, 1, t));
            }
            px[y * UI_W + x] = pack(mixf(c, (rgb_t){ 30, 13, 7 }, deep), noise(x, y) / 256.0f);
        }
    }
#undef SN
    free(t_);
}

static void draw_base(uint32_t *px)
{
    if (!g_des) g_des = calloc(1, sizeof(*g_des));
    draw_dunes(px);
    if (!g_des) return;
    g_seed = 7;
    for (int i = 0; i < 190; i++) { float *s = g_des->star[i]; s[0] = (float)(rnd() * UI_W); s[1] = (float)(rnd() * 560); s[2] = (float)(.6 + rnd() * 1.2); s[3] = (float)(rnd() * 6); }
    float lx = 0, ly = 0, run = 0; /* a dot each 14 points along the way */
    g_des->dots = 0;
    for (int i = 0; i <= 4000 && g_des->dots < 120; i++) {
        float x, y;
        sun_at(i / 4000.0f, &x, &y);
        if (i) run += rsq((x - lx) * (x - lx) + (y - ly) * (y - ly));
        lx = x; ly = y;
        if (run >= 14 || !i) { run = 0; if (y < 545) { g_des->dot[g_des->dots][0] = x; g_des->dot[g_des->dots++][1] = y; } }
    }
}

static void disc(cv_t *c, float x, float y, float r, uint32_t col, int a)
{
    for (int j = (int)(y - r - 1); j <= (int)(y + r + 1); j++)
        for (int i = (int)(x - r - 1); i <= (int)(x + r + 1); i++) {
            const float dx = i + .5f - x, dy = j + .5f - y, v = cl1(r + .5f - rsq(dx * dx + dy * dy));
            if (v > 0) blend(c, i, j, col, (int)(v * a));
        }
}

enum { K_AT, K_KIND, K_QR, K_WARN, K_EMPTY, K_N };
/* the sky with the sun where it is, and its light on the dunes */
static void draw_still(uint32_t *px, const uint32_t *base, const int *key)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    const float p = key[K_AT] / 200.0f;
    float X, Y;
    sun_at(p, &X, &Y);
    const int sun = !key[K_EMPTY], kind = key[K_KIND];
    const float al = sun ? cl1((790 - Y) / 590) : 0, d = smooth(.02f, .75f, al);
    const rgb_t A = mixf((rgb_t){ 16, 12, 28 }, (rgb_t){ 62, 36, 32 }, d), B = mixf((rgb_t){ 56, 26, 40 }, (rgb_t){ 134, 76, 38 }, d), C = mixf((rgb_t){ 176, 70, 38 }, (rgb_t){ 222, 136, 58 }, d);
    /* the sun's light: how much of the sky is left at each distance, and what is added */
    enum { R = 760 };
    static const float REACH[3] = { 760, 330, 140 }, FORCE[3] = { .34f, .5f, .6f };
    struct { float keep; rgb_t add; } *lit = malloc(sizeof(*lit) * (R + 2));
    rgb_t g1 = mixf((rgb_t){ 255, 140, 60 }, (rgb_t){ 255, 208, 120 }, d), g2 = mixf((rgb_t){ 255, 130, 56 }, (rgb_t){ 255, 196, 104 }, d), disc_col = mixf((rgb_t){ 255, 150, 74 }, (rgb_t){ 255, 248, 224 }, smooth(0, .5f, al));
    float force = 1;
    if (kind == 2 || kind == 0) { disc_col = mixf(disc_col, (rgb_t){ 206, 190, 164 }, .75f); force = .45f; } /* it waits: the sun is pale */
    if (kind == 3) { disc_col = (rgb_t){ 232, 92, 60 }; g1 = (rgb_t){ 236, 88, 56 }; g2 = (rgb_t){ 196, 62, 40 }; force = .7f; }
    for (int r = 0; lit && r < R + 2; r++) {
        float keep = 1;
        rgb_t add = { 0, 0, 0 };
        for (int k = 0; k < 3; k++) {
            const float u = r / REACH[k];
            if (u >= 1 || !sun) continue;
            const float v = u < .4f ? u / .4f : (u - .4f) / .6f, a = force * (u < .4f ? FORCE[k] * (1 - .65f * v) : FORCE[k] * .35f * (1 - v));
            const rgb_t q = u < .4f ? mixf(g1, g2, v) : g2;
            add = (rgb_t){ add.r * (1 - a) + q.r * a, add.g * (1 - a) + q.g * a, add.b * (1 - a) + q.b * a };
            keep *= 1 - a;
        }
        lit[r].keep = keep;
        lit[r].add = add;
    }
    const int day[3] = { (int)(112 + 144 * d), (int)(74 + 182 * d), (int)(92 + 164 * d) };
    const float *rid = g_des ? g_des->rid[0] : NULL;
    for (int y = 0; y < UI_H; y++) {
        uint32_t *o = px + y * UI_W;
        const uint32_t *b = base + y * UI_W;
        const float v = y / 330.0f, dy = (y + .5f - Y) * (y + .5f - Y);
        const rgb_t sky = v < 1 ? mixf(A, B, v) : mixf(B, C, cl1(v - 1));
        for (int x = 0; x < UI_W; x++) {
            const float t = rid ? y - rid[x] : 1;
            uint32_t sand = 0;
            if (t > -1) {
                const uint32_t q = b[x];
                sand = 0xff000000u | ((q >> 16 & 255) * (uint32_t)day[0] >> 8) << 16 | ((q >> 8 & 255) * (uint32_t)day[1] >> 8) << 8 | (q & 255) * (uint32_t)day[2] >> 8;
                if (t >= 1) { o[x] = sand; continue; }
            }
            rgb_t k = sky;
            const float dx = x + .5f - X, r2 = dx * dx + dy;
            if (lit && r2 < (float)R * R) { const int r = (int)rsq(r2); k = (rgb_t){ k.r * lit[r].keep + lit[r].add.r, k.g * lit[r].keep + lit[r].add.g, k.b * lit[r].keep + lit[r].add.b }; }
            o[x] = pack(k, noise(x, y) / 256.0f);
            if (t > -1) o[x] = mix(o[x], sand, (int)((t + 1) * 127));
        }
    }
    free(lit);
#define SKY(x, y) (!rid || (y) < rid[(int)(x) < 0 ? 0 : (int)(x) >= UI_W ? UI_W - 1 : (int)(x)] - 2)
    if (g_des && d < .9f) for (int i = 0; i < 190; i++) { const float *s = g_des->star[i]; if (SKY(s[0], s[1] + 2)) disc(c, s[0], s[1], s[2], 0xffeed2, (int)(255 * .8f * (1 - d / .9f) * (.6f + .4f * (float)dsin(s[3])))); }
    if (sun) {
        for (int i = 0; g_des && i < g_des->dots; i++) disc(c, g_des->dot[i][0], g_des->dot[i][1], 1.5f, 0xffecc4, 100);
        const uint32_t col = pack(disc_col, 0) & 0xffffff;
        for (int j = (int)Y - SUN_R - 1; j <= (int)Y + SUN_R + 1; j++)
            for (int i = (int)X - SUN_R - 1; i <= (int)X + SUN_R + 1; i++) {
                const float dx = i + .5f - X, dy = j + .5f - Y, q = cl1(SUN_R + .5f - rsq(dx * dx + dy * dy)) * (rid && i >= 0 && i < UI_W ? cl1((rid[i] - j + 1) / 2) : 1);
                if (q > 0) blend(c, i, j, col, (int)(q * 255));
            }
    }
#undef SKY
    if (key[K_QR]) fill_round(c, 1644, 54, 180, 180, 24, 0xffffff, 255);
    if (key[K_WARN]) fill_round(c, 72, 978, 1776, 66, 33, 0xa03420, 235);
}

/* ---- while something runs, grains of sand fly over the dunes */
static int g_blow;
int ui_anim_ouro(ui_anim_t *a, const ui_anim_t *old)
{
    (void)old;
    a->path = g_blow ? 2000 + g_blow : 0; /* how much light there is */
    return g_blow != 0;
}
static int grain(const bit_t *b, float x, float y) { return (int)(cl1(b->size + .5f - rsq(x * x + y * y)) * 255); }
void ui_anim_draw_ouro(const ui_anim_t *a, const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, long long ms)
{
    enum { GRAINS = 40 };
    bit_t b[GRAINS];
    const float day = a->path ? (a->path - 2000) / 100.0f : 0, t = (float)(ms % 3600000) / 1000;
    for (int i = 0; i < GRAINS; i++) {
        uint32_t r = (uint32_t)(i + 1) * 2654435761u;
        r ^= r >> 13;
        const float speed = 50 + (r >> 3 & 127), phase = (r >> 9 & 1023) / 160.0f, span = UI_W - 20, x = (r >> 4 & 2047) + t * speed;
        b[i].size = .9f + (r >> 20 & 63) / 50.0f;
        b[i].x = 10 + x - span * (float)(int)(x / span);
        b[i].y = 640 + (r >> 15 & 255) * .78f + 9 * (float)dsin(t * (.5 + (r >> 6 & 7) / 10.0) + phase);
        b[i].a = .62f * day * (.55f + .45f * (float)dsin(t * 1.7 + phase * 2)) * cl1((b[i].x - 10) / 60) * cl1((UI_W - 10 - b[i].x) / 60);
        b[i].turn = 0;
        b[i].col = 0xffe4a8;
    }
    bits_draw(pic, dst, was, b, a->path ? GRAINS : 0, grain);
}

static void draw_main_new(uint32_t *video, int pitch, const ui_state_t *s)
{
    static int skey[K_N];
    static char sub[5][256], right[5][40], name[200];
    row_t row[5];
    hero_t h;
    int kind[5], rows, run = 0;
    char buf[256], num[24];
    const int n = make_rows(s, row, sub, right, name, &rows);
    const char *const warn = warning(s);
    for (int i = 0; i < n; i++) { row[i].sub = sub[i]; row[i].right = right[i]; kind[i] = row[i].kind; }
    const int hero = featured(kind, n);
    for (int i = 0; i < s->n_dl; i++) run += s->dl[i].state == 0;
    const int counted = n && !row[hero].no_pct;
    const float part = counted ? cl1((float)row[hero].frac) : .5f; /* not known: noon */

    const size_t bytes = (size_t)UI_W * UI_H * 4;
    if (ui_own != UI_THEME) { /* the first picture of this theme */
        ui_own = UI_THEME;
        if (!ui_base) ui_base = malloc(bytes);
        if (!ui_still && ui_base) ui_still = malloc(bytes);
        if (!ui_work) ui_work = malloc(bytes);
        if (ui_base) draw_base(ui_base);
        skey[K_AT] = -1;
    }
    uint32_t *const base = ui_base, *const still = ui_still, *const work = ui_work;
    uint32_t *px = work && pitch == UI_W ? work : video;
    const int key[K_N] = { (int)(part * 200), n ? kind[hero] : 1, s->have_ip != 0, warn != NULL, n == 0 };
    {
        float x, y;
        sun_at(part, &x, &y);
        g_blow = n && kind[hero] == 1 ? 25 + (int)(75 * smooth(.02f, .75f, cl1((790 - y) / 590))) : 0;
    }
    if (!still || pitch != UI_W) { /* no memory for the kept pictures: plain, but all the words */
        for (int y = 0; y < UI_H; y++) for (int x = 0; x < UI_W; x++) px[y * pitch + x] = 0xff3a1a0du;
        cv_t q = { px, pitch };
        if (key[K_QR]) fill_round(&q, 1644, 54, 180, 180, 24, 0xffffff, 255);
    } else {
        if (memcmp(key, skey, sizeof(key))) { draw_still(still, base, key); memcpy(skey, key, sizeof(key)); }
        memcpy(px, still, bytes);
    }
    cv_t cv = { px, pitch }, *c = &cv;

    say(96, 83, TX(s, S_TITLE), URBANIST_500, 30, 0, 0xf4dcb0, LEFT, 0);
    /* the one that runs */
    if (n == 0) {
        int z = 84;
        while (z > 48 && type_width(TX(s, S_NONE), URBANIST_600, z, 0) > 1100) z -= 4;
        say(96, 400, TX(s, S_NONE), URBANIST_600, z, 0, INK, LEFT, 0);
        say(98, 466, TX(s, S_NONE2), URBANIST_500, 34, 0, SOFT, LEFT, 1100);
    } else {
        const row_t *r = &row[hero];
        hero_words(s, r, hero, rows, &h);
        int y = 470;
        if (counted) {
            snprintf(buf, sizeof(buf), "%d%%", (int)(part * 100));
            say(92, 392, buf, URBANIST_200, 200, -6, INK, LEFT, 0);
        } else y = 380;
        int z = 40;
        while (z > 30 && type_width(r->name, URBANIST_600, z, 0) > 580) z -= 2;
        say(100, y, r->name, URBANIST_600, z, 0, 0xffffff, LEFT, 580);
        say_lines(100, y + 46, h.now, URBANIST_500, 32, h.running ? 0xfff0cf : STATE_COL[r->kind], LEFT, 580, h.more[0] || h.size[0] ? 1 : 2, 38);
        if (h.more[0]) say_lines(100, y + 86, h.more, URBANIST_500, 28, SOFT, LEFT, 580, 2, 34);
        else say(100, y + 86, h.size, URBANIST_500, 28, 0, SOFT, LEFT, 580);
    }

    /* the others, on the near sand; with none, how to use the app */
    if (n < 2) {
        static const int STEP[3] = { N_S1, N_S2, N_S3 };
        for (int i = 0; i < 3; i++) {
            const int x = 96 + i * 588;
            snprintf(num, sizeof(num), "%d", i + 1);
            const float e = say(x, 926, num, URBANIST_200, 92, 0, WARM, LEFT, 0);
            say_lines(e + 20, type_width(NX(s, STEP[i]), URBANIST_500, 30, 0) > 470 ? 888 : 907, NX(s, STEP[i]), URBANIST_500, 30, 0xffffff, LEFT, 470, 2, 38);
        }
    } else
        for (int i = 0, k = 0; i < n; i++) {
            const row_t *r = &row[i];
            if (i == hero) continue;
            const int x = 96 + 441 * k++;
            float at = x;
            say(x, 901, row_name(s, r), URBANIST_600, 30, 0, 0xffffff, LEFT, 400);
            if (!r->no_pct) { snprintf(num, sizeof(num), "%d%%", (int)(r->frac * 100)); at = say(x, 943, num, URBANIST_600, 28, 0, INK, LEFT, 0) + 14; }
            row_words(s, r, i, rows, buf, sizeof(buf));
            say(at, 943, buf, URBANIST_500, 28, 0, STATE_COL[r->kind], LEFT, x + 400 - at);
        }

    /* how to open the page */
    if (s->have_ip) scene_qr(c, s, 1644, 54, 180);
    if (s->pin[0]) say(s->have_ip ? 1734 : 1824, s->have_ip ? 305 : 120, s->pin, URBANIST_500, 70, 0, INK, s->have_ip ? MIDDLE : RIGHT, 0);
    else if (s->have_ip) {
        char at[64];
        snprintf(at, sizeof(at), "%s:%d", s->ip, s->port);
        say(1824, 276, NX(s, N_OPEN), URBANIST_600, 28, 0, 0xffffff, RIGHT, 0);
        say(1824, 312, at, URBANIST_500, 28, 0, INK, RIGHT, 0);
    }

    if (warn) say(960, 1021, warn, URBANIST_600, 28, 0, 0xffffff, MIDDLE, 1700);
    else last_line(s, row, n, hero, run, URBANIST_500, URBANIST_600, WARM, 0xfff0cf);
    words_out(c, 0x1a0c06, 300);
    ap_hint(c, s, 1023, URBANIST_500, 0xfff0cf);
    if (px != video) memcpy(video, px, bytes);
}
