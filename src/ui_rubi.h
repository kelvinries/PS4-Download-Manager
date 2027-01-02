/* The TV in the ruby theme (web/tema-rubi.css), after the model Kelvin chose on 01/01/2027, "Árvore" (assets/intro-src/maquetes-tv/rubi-novo/R.png):
 * a tree by a lake at night, and its leaves are what is done; each of the others is a small tree on the far side. Green when it is done,
 * without colour when it waits. The letters are Cormorant and Jost. ui_base: the sky, the hills and the great tree without leaves, worked
 * out once; ui_still: with the leaves, the small trees and all of it on the water, when a percent changes. Included by ui.c for UI_THEME 5. */
#include "ui_cena.h"
#include "cena_data.h"
#define INK 0xffd9e0
#define SOFT 0xeab6c4
#define PINK 0xff9dbd
#define WARM 0xffdf9c
#define HY 872 /* where the water starts */
static const uint32_t STATE_COL[5] = { 0xdcc0c8, 0xffb3c8, 0xdcc0c8, 0xffb3a8, 0xb8f2d2 };
/* the leaves' colours by state: dark, full, and the few bright ones */
static const rgb_t LEAF[5][3] = { { { 86, 58, 66 }, { 160, 128, 138 }, { 214, 192, 198 } }, { { 138, 14, 54 }, { 236, 70, 122 }, { 255, 214, 222 } }, { { 86, 58, 66 }, { 160, 128, 138 }, { 214, 192, 198 } },
                                  { { 78, 30, 20 }, { 168, 74, 48 }, { 236, 170, 140 } }, { { 30, 100, 78 }, { 120, 206, 168 }, { 214, 255, 236 } } };

typedef struct { float x, y, d, size; unsigned char tone, turn; } leaf_t; /* tone 0..12, 13 a bright one */
typedef struct { float p[6], w; } branch_t;
typedef struct { leaf_t *leaf; branch_t *br; int leaves, brs, max_leaf, max_br; double h; int dep; } tree_t;
#define MASK 40
#define TURNS 64
typedef struct { unsigned char a[TURNS][MASK * MASK]; } masks_t; /* a leaf of size 16, turned */
static masks_t *g_mask;
static tree_t g_tree[5]; /* the great one and the four small ones */

/* the leaf's outline, then each of its turns, 4 x 4 points for each point */
static void make_masks(void)
{
    static const float Q[6][8] = { { 0, .9f, -.3f, .2f, -1.1f, -.1f, -.95f, -.55f }, { -.95f, -.55f, -.6167f, -.85f, -.3f, -.85f, 0, -.55f }, { 0, -.55f, .3f, -.85f, .6167f, -.85f, .95f, -.55f }, { .95f, -.55f, 1.1f, -.1f, .3f, .2f, 0, .9f } };
    float ox[49], oy[49];
    int n = 0;
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 12; i++) {
            const float t = i / 12.0f, u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
            ox[n] = a * Q[k][0] + b * Q[k][2] + c * Q[k][4] + d * Q[k][6];
            oy[n++] = a * Q[k][1] + b * Q[k][3] + c * Q[k][5] + d * Q[k][7];
        }
    g_mask = calloc(1, sizeof(*g_mask));
    for (int t = 0; g_mask && t < TURNS; t++) {
        const float co = (float)dcos(t * 6.283185307 / TURNS) * 16, si = (float)dsin(t * 6.283185307 / TURNS) * 16;
        float x[49], y[49];
        for (int i = 0; i < n; i++) { x[i] = (ox[i] * co - oy[i] * si + MASK / 2) * 4; y[i] = (ox[i] * si + oy[i] * co + MASK / 2) * 4; }
        for (int j = 0; j < MASK * 4; j++) {
            float cut[16];
            int m = 0;
            for (int i = 0; i < n && m < 16; i++) { const int e = (i + 1) % n; if ((y[i] <= j + .5f) != (y[e] <= j + .5f)) cut[m++] = x[i] + (j + .5f - y[i]) * (x[e] - x[i]) / (y[e] - y[i]); }
            for (int a = 1; a < m; a++) for (int b = a; b > 0 && cut[b] < cut[b - 1]; b--) { const float q = cut[b]; cut[b] = cut[b - 1]; cut[b - 1] = q; }
            for (int i = 0; i + 1 < m; i += 2) for (int v = (int)(cut[i] + .5f); v < (int)(cut[i + 1] + .5f); v++) if (v >= 0 && v < MASK * 4) { unsigned char *o = &g_mask->a[t][(j / 4) * MASK + v / 4]; *o = (unsigned char)(*o > 239 ? 255 : *o + 16); }
        }
    }
}

/* how much a leaf covers at x, y from its middle */
static inline int leaf_at(const unsigned char *m, float x, float y, float k) /* k: 16 / size */
{
    const float u = x * k + MASK / 2 - .5f, v = y * k + MASK / 2 - .5f;
    if (u < 0 || v < 0 || u >= MASK - 1 || v >= MASK - 1) return 0;
    const int i = (int)u, j = (int)v, a = (int)((u - i) * 16), b = (int)((v - j) * 16);
    m += j * MASK + i;
    return ((m[0] * (16 - a) + m[1] * a) * (16 - b) + (m[MASK] * (16 - a) + m[MASK + 1] * a) * b) >> 8;
}
static void draw_leaf(cv_t *c, float x, float y, float size, int turn, uint32_t col, int alpha)
{
    const int r = (int)(size * 1.25f + 1);
    const float k = 16 / size;
    if (!g_mask) return;
    for (int j = (int)y - r; j <= (int)y + r; j++)
        for (int i = (int)x - r; i <= (int)x + r; i++) { const int v = leaf_at(g_mask->a[turn & (TURNS - 1)], i + .5f - x, j + .5f - y, k); if (v) blend(c, i, j, col, v * alpha >> 8); }
}

/* the tree of the preview, number for number: a branch, its leaves, and the branches that leave it */
static void grow(tree_t *t, double x, double y, double a, double len, double w, int d)
{
    const double q = (rnd() - .5) * .5, x1 = x + dcos(a + q) * len * .5, y1 = y + dsin(a + q) * len * .5, x2 = x1 + dcos(a - q * .6) * len * .5, y2 = y1 + dsin(a - q * .6) * len * .5;
    if (t->brs < t->max_br) t->br[t->brs++] = (branch_t){ { (float)x, (float)y, (float)x1, (float)y1, (float)x2, (float)y2 }, (float)w };
    if (d <= 2)
        for (int i = 0; i < (d == 0 ? 6 : d == 1 ? 4 : 2); i++) {
            const double k = rnd(), lx = x + (x2 - x) * k + (rnd() - .5) * t->h * .075, ly = y + (y2 - y) * k + (rnd() - .5) * t->h * .065;
            if (t->leaves < t->max_leaf) { t->leaf[t->leaves].x = (float)lx; t->leaf[t->leaves++].y = (float)ly; }
        }
    if (d <= 0) return;
    const int n = d > t->dep - 2 ? 3 : rnd() < .45 ? 3 : 2;
    for (int i = 0; i < n; i++) {
        double s = (i - (n - 1) / 2.0) * (.62 + .2 * rnd());
        s += (rnd() - .5) * .24;
        double na = a + s;
        na += (-1.5707963267948966 - na) * .07;
        const double l = len * (.72 + .12 * rnd()), v = w * (.60 + .08 * rnd());
        grow(t, x2, y2, na, l, v, d - 1);
    }
}
static int by_d(const void *a, const void *b) { const float p = ((const leaf_t *)a)->d, q = ((const leaf_t *)b)->d; return p < q ? -1 : p > q; }
static void make_tree(tree_t *t, double x, double h, int dep, double ls, int seed, int again)
{
    t->max_br = dep > 5 ? 2400 : 120;
    t->max_leaf = dep > 5 ? 8000 : 400;
    t->brs = t->leaves = 0;
    t->h = h; t->dep = dep;
    t->br = malloc(sizeof(branch_t) * (size_t)t->max_br);
    t->leaf = malloc(sizeof(leaf_t) * (size_t)t->max_leaf);
    if (!t->br || !t->leaf) { free(t->br); free(t->leaf); memset(t, 0, sizeof(*t)); return; }
    g_seed = seed;
    grow(t, x, HY, -1.5707963267948966 + .04, h * .25, h * .052, dep);
    for (int i = 0; i < t->leaves; i++) { leaf_t *l = &t->leaf[i]; const float dx = l->x - (float)x, dy = (l->y - (float)(HY - h * .52)) * 1.15f; l->d = rsq(dx * dx + dy * dy) + (float)(rnd() * h * .16); }
    qsort(t->leaf, (size_t)t->leaves, sizeof(leaf_t), by_d);
    if (again) g_seed = again; /* the intro's leaves are turned with these */
    for (int i = 0; i < t->leaves; i++) {
        leaf_t *l = &t->leaf[i];
        const float z = (float)rnd(), hh = cl1((HY - l->y) / (float)h), lt = cl1(.15f + 1.5f * (hh - .45f) + .35f * ((float)x - l->x) / (float)h);
        l->size = (float)(ls * (.7 + .6 * rnd()));
        l->turn = (unsigned char)((int)(rnd() * 6.28 / 6.283185 * TURNS + .5) & (TURNS - 1));
        l->tone = z > .9f && lt > .45f ? 13 : (unsigned char)(12 * cl1(lt * .85f + z * .35f - .1f) + .5f);
    }
}

/* a branch: its curve in short pieces, round at the ends; then a thin line of light at its left */
static void stroke(cv_t *c, const float *p, float w, float off, uint32_t col, int alpha)
{
    enum { MAX = 10 };
    const float s0 = off, s1 = off * .94f, s2 = off * .7f;
    const int n = w > 12 || off != 0 ? MAX : 5;
    float x[MAX + 1], y[MAX + 1], l = 1e9f, t = 1e9f, r = -1e9f, b = -1e9f;
    for (int i = 0; i <= n; i++) {
        const float k = i / (float)n, u = 1 - k;
        x[i] = u * u * (p[0] + s0) + 2 * u * k * (p[2] + s1) + k * k * (p[4] + s2);
        y[i] = u * u * p[1] + 2 * u * k * p[3] + k * k * p[5];
        if (x[i] < l) l = x[i];
        if (x[i] > r) r = x[i];
        if (y[i] < t) t = y[i];
        if (y[i] > b) b = y[i];
    }
    const float hw = w / 2, lim = hw + .5f;
    for (int j = (int)(t - lim); j <= (int)(b + lim); j++)
        for (int i = (int)(l - lim); i <= (int)(r + lim); i++) {
            float d = 1e9f;
            for (int k = 0; k < n; k++) { const float q = line_d(i + .5f, j + .5f, x[k], y[k], x[k + 1], y[k + 1]); if (q < d) d = q; }
            if (d < lim) blend(c, i, j, col, (int)(cl1(lim - d) * (w < 1 ? w : 1) * alpha));
        }
}
static void draw_branches(cv_t *c, const tree_t *t)
{
    for (int i = 0; i < t->brs; i++) {
        const branch_t *b = &t->br[i];
        stroke(c, b->p, b->w, 0, b->w > 8 ? 0x2a0712 : 0x430d20, 255);
        if (b->w > 3) stroke(c, b->p, b->w * .16f, -b->w * .34f, 0xff8cac, 107);
    }
}
/* the first m leaves from the one after "from", then the buds of the rest */
static void draw_leaves(cv_t *c, const tree_t *t, int from, int m, int kind, int buds)
{
    uint32_t col[14];
    for (int i = 0; i < 13; i++) col[i] = pack(mixf(mixf(LEAF[kind][0], (rgb_t){ 44, 3, 18 }, .35f), LEAF[kind][1], i / 12.0f), 0) & 0xffffff;
    col[13] = pack(LEAF[kind][2], 0) & 0xffffff;
    for (int i = from; i < (buds ? t->leaves : m); i++) {
        const leaf_t *l = &t->leaf[i];
        if (i < m) draw_leaf(c, l->x, l->y, l->size, l->turn, col[l->tone], 255);
        else if (i % 5 == 0) draw_leaf(c, l->x, l->y, t->h > 400 ? 3.4f : 1.9f, 0, 0xc65a80, 140); /* the buds */
    }
}

static void draw_base(uint32_t *px)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    float *far = malloc(sizeof(float) * 1400), *line = malloc(sizeof(float) * UI_W);
    for (int i = 0; far && i < 1400; i++) far[i] = fexp(-i / 300.0f) * .42f;
    for (int x = 0; line && x < UI_W; x++) { const float q = (x - 560) / 620.0f; line[x] = fexp(-q * q) * .5f; }
    for (int y = 0; y < UI_H; y++) {
        const float u = y / (float)HY, dy = (y - 430.0f) * (y - 430.0f), near = fexp(-fab(y - (float)HY) / 70);
        /* u to the 2.6 */
        const float p = u * u * rsq(u) * (1 - .1f * (1 - u) * 1.6f * (u < .5f ? 1 : 2 * (1 - u))), k = p > 1 ? 1 : p;
        for (int x = 0; x < UI_W; x++) {
            if (y >= HY || !far || !line) { px[y * UI_W + x] = 0xff22030fu; continue; }
            rgb_t q = mixf((rgb_t){ 22, 4, 14 }, (rgb_t){ 132, 30, 62 }, k);
            const float dx = (x - 560) * .8f;
            int d = (int)rsq(dx * dx + dy);
            q = mixf(q, (rgb_t){ 206, 56, 100 }, far[d > 1399 ? 1399 : d]);
            q = mixf(q, (rgb_t){ 255, 150, 178 }, near * line[x]);
            if (y > HY - HILL[x]) q = mixf(q, (rgb_t){ 34, 5, 17 }, .86f);
            px[y * UI_W + x] = pack(q, noise(x, y) / 256.0f);
        }
    }
    free(far);
    free(line);
    for (size_t i = 0; i < sizeof(STAR) / sizeof(STAR[0]); i++) blend(c, STAR[i][0], STAR[i][1], 0xffd6e0, 178);
    if (!g_mask) {
        static const struct { short x, seed; } SMALL[4] = { { 1210, 5 }, { 1380, 9 }, { 1550, 21 }, { 1720, 33 } };
        make_masks();
        make_tree(&g_tree[0], 560, 770, 7, 11.5, 11, 99);
        for (int i = 0; i < 4; i++) make_tree(&g_tree[i + 1], SMALL[i].x, 186, 4, 6.2, SMALL[i].seed, 0);
    }
    draw_branches(c, &g_tree[0]);
}

enum { K_PART, K_KIND, K_QR, K_WARN, K_SMALL, K_N = K_SMALL + 8 };
/* the leaves, the light around them, the small trees, and all of it on the water */
static void draw_still(uint32_t *px, const uint32_t *base, const int *key)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    /* the leaves that are out are kept (4 MB), and only the new ones are drawn: some 3000 of them took too long each time */
    enum { LW = 1184, LH_ = HY };
    static uint32_t *leafy;
    static int out, was = -1;
    tree_t *t = &g_tree[0];
    const int m = (int)(t->leaves * (key[K_PART] / 200.0f) + .5f);
    if (!leafy) { leafy = malloc((size_t)LW * LH_ * 4); was = -1; }
    if (!leafy) draw_leaves(c, t, 0, m, key[K_KIND], 0);
    else {
        if (was != key[K_KIND] || m < out) out = 0;
        else if (out) for (int y = 0; y < LH_; y++) memcpy(px + (size_t)y * UI_W, leafy + (size_t)y * LW, LW * 4);
        was = key[K_KIND];
        if (m > out || !out) {
            draw_leaves(c, t, out, m, key[K_KIND], 0);
            for (int y = 0; y < LH_; y++) memcpy(leafy + (size_t)y * LW, px + (size_t)y * UI_W, LW * 4);
            out = m;
        }
    }
    draw_leaves(c, t, m, m, key[K_KIND], 1);
    enum { B = 16, GW = 1184 / B, GH = 800 / B };
    short *g = calloc((size_t)(GW + 1) * (GH + 1) * 3, sizeof(short));
    if (g) { /* the leaves' own light, 16 times smaller, added softly */
        for (int y = 0; y < GH; y++)
            for (int x = 0; x < GW; x++) {
                int s[3] = { 0, 0, 0 };
                for (int j = 2; j < B; j += 4) for (int i = 2; i < B; i += 4) {
                    const size_t o = (size_t)(y * B + j) * UI_W + x * B + i;
                    if (px[o] == base[o]) continue;
                    s[0] += px[o] >> 16 & 255; s[1] += px[o] >> 8 & 255; s[2] += px[o] & 255;
                }
                for (int k = 0; k < 3; k++) g[(y * (GW + 1) + x) * 3 + k] = (short)(s[k] * 66 >> 12); /* of 16 points, at .26 */
            }
        for (int y = 0; y < (GH - 1) * B; y++) {
            const int j = y / B, v = y % B;
            for (int x = 0; x < (GW - 1) * B; x++) {
                const short *q = g + (j * (GW + 1) + x / B) * 3, *r = q + (GW + 1) * 3;
                if (!(q[0] | q[3] | r[0] | r[3])) { x |= B - 1; continue; }
                const int u = x % B;
                uint32_t *o = px + (size_t)(y + B / 2) * UI_W + x + B / 2, p = *o;
                int w[3];
                for (int k = 0; k < 3; k++) { w[k] = (int)(p >> (16 - 8 * k) & 255) + (((q[k] * (B - u) + q[k + 3] * u) * (B - v) + (r[k] * (B - u) + r[k + 3] * u) * v) >> 8); if (w[k] > 255) w[k] = 255; }
                *o = 0xff000000u | (uint32_t)w[0] << 16 | (uint32_t)w[1] << 8 | (uint32_t)w[2];
            }
        }
        free(g);
    }
    for (int i = 0; i < 4; i++)
        if (key[K_SMALL + i * 2] >= 0) { draw_branches(c, &g_tree[i + 1]); draw_leaves(c, &g_tree[i + 1], 0, (int)(g_tree[i + 1].leaves * (key[K_SMALL + i * 2] / 100.0f) + .5f), key[K_SMALL + i * 2 + 1], 1); }
    for (int y = HY; y < UI_H; y++) {
        const int d = y - HY, sy = HY - 1 - (int)(d * 3.9f), o = (int)(dsin(d * .55 + dsin(d * .13) * 3) * (1 + d * .045) + 100.5) - 100;
        const float q = d / (float)(UI_H - HY), a = q < .5f ? .15f + .66f * q : .48f + .76f * (q - .5f);
        const rgb_t tint = mixf((rgb_t){ 30, 3, 14 }, (rgb_t){ 20, 2, 9 }, q);
        const int k = (int)(256 * (1 - a)), t[3] = { (int)(tint.r * a * 256), (int)(tint.g * a * 256), (int)(tint.b * a * 256) };
        uint32_t *w = px + (size_t)y * UI_W;
        const uint32_t *s = px + (size_t)(sy < 0 ? 0 : sy) * UI_W;
        for (int x = 0; x < UI_W; x++) {
            int f = x - o;
            f = f < 0 ? 0 : f >= UI_W ? UI_W - 1 : f;
            const uint32_t p = s[f], n = noise(x, y);
            w[x] = 0xff000000u | (((p >> 16 & 255) * (uint32_t)k + (uint32_t)t[0] + n) >> 8) << 16 | (((p >> 8 & 255) * (uint32_t)k + (uint32_t)t[1] + n) >> 8) << 8 | ((p & 255) * (uint32_t)k + (uint32_t)t[2] + n) >> 8;
        }
    }
    for (int x = 0; x < UI_W; x++) { blend(c, x, HY, 0xffaac0, 140); blend(c, x, HY + 1, 0xffaac0, 50); }
    g_seed = 5; /* leaves on the water */
    for (int i = 0; i < 34; i++) {
        const float x = (float)(170 + rnd() * 860), y = (float)(HY + 14 + rnd() * 90), z = (float)(7 + rnd() * 4), t = (float)rnd(), m = (float)rnd();
        if (i < 34 * key[K_PART] / 200) draw_leaf(c, x, y, z, (int)(t * TURNS), pack(mixf(LEAF[key[K_KIND]][0], LEAF[key[K_KIND]][1], m), 0) & 0xffffff, 190);
    }
    if (key[K_QR]) fill_round(c, 1644, 206, 180, 180, 10, 0xffffff, 255);
    if (key[K_WARN]) fill_round(c, 72, 978, 1776, 66, 33, 0xa8203c, 235);
}

/* ---- while something runs, petals fall from the tree to the water */
static int g_fall;
int ui_anim_rubi(ui_anim_t *a, const ui_anim_t *old)
{
    (void)old;
    a->path = g_fall ? 1000 : 0;
    return g_fall;
}
static int petal(const bit_t *b, float x, float y) { return leaf_at(g_mask->a[(int)b->turn & (TURNS - 1)], x, y, 16 / b->size); }
void ui_anim_draw_rubi(const ui_anim_t *a, const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, long long ms)
{
    enum { PETALS = 22 };
    static const uint32_t COL[4] = { 0xf0608c, 0xff8fb2, 0xffb9cc, 0xffe0e6 };
    bit_t b[PETALS];
    for (int i = 0; i < PETALS; i++) {
        uint32_t r = (uint32_t)(i + 1) * 2654435761u;
        const int life = 6500 + (int)(r >> 12 & 4095);
        const long long tt = ms + (r >> 3 & 16383);
        const float u = (float)(tt % life) / life, sec = (float)(tt % life) / 1000;
        r = (r ^ (uint32_t)(tt / life) * 40503u) * 2246822519u; /* another way each time */
        r ^= r >> 15;
        b[i].size = 7 + (r >> 20 & 63) / 13.0f;
        b[i].x = 290 + (r >> 2 & 1023) * .6f - u * 70 + 34 * (float)dsin(sec * 1.25 + (r >> 8 & 63) / 10.0);
        b[i].y = 440 + u * (HY - 448);
        b[i].turn = (float)(r >> 5 & 63) + sec * (r & 1 ? 11 : -11) + 6400;
        b[i].a = .95f * cl1(u * 8) * cl1((1 - u) * 14);
        b[i].col = COL[r >> 26 & 3];
    }
    bits_draw(pic, dst, was, b, a->path && g_mask ? PETALS : 0, petal);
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
    const float part = counted ? cl1((float)row[hero].frac) : n ? .5f : 1; /* nothing to do: in full bloom */
    g_fall = n && kind[hero] == 1;

    const size_t bytes = (size_t)UI_W * UI_H * 4;
    if (ui_own != UI_THEME) { /* the first picture of this theme */
        ui_own = UI_THEME;
        if (!ui_base) ui_base = malloc(bytes);
        if (!ui_still && ui_base) ui_still = malloc(bytes);
        if (!ui_work) ui_work = malloc(bytes);
        if (ui_base) draw_base(ui_base);
        skey[K_PART] = -1;
    }
    uint32_t *const base = ui_base, *const still = ui_still, *const work = ui_work;
    uint32_t *px = work && pitch == UI_W ? work : video;
    int key[K_N] = { (int)(part * 200), n ? kind[hero] : 1, s->have_ip != 0, warn != NULL, -1, 0, -1, 0, -1, 0, -1, 0 };
    for (int i = 0, k = 0; n > 1 && i < n; i++) if (i != hero) { key[K_SMALL + 2 * k] = (int)(cl1((float)row[i].frac) * 100); key[K_SMALL + 2 * k++ + 1] = kind[i]; }
    if (!still || pitch != UI_W) { /* no memory for the kept pictures: plain, but all the words */
        for (int y = 0; y < UI_H; y++) for (int x = 0; x < UI_W; x++) px[y * pitch + x] = 0xff2b0410u;
        cv_t q = { px, pitch };
        if (key[K_QR]) fill_round(&q, 1644, 206, 180, 180, 10, 0xffffff, 255);
    } else {
        if (memcmp(key, skey, sizeof(key))) { memcpy(still, base, bytes); draw_still(still, base, key); memcpy(skey, key, sizeof(key)); }
        memcpy(px, still, bytes);
    }
    cv_t cv = { px, pitch }, *c = &cv;

    say(1124, 83, TX(s, S_TITLE), JOST_400, 30, 0, SOFT, LEFT, 0);
    /* the one that runs */
    if (n == 0) {
        int z = 72;
        while (z > 44 && type_width(TX(s, S_NONE), CORMORANT_600, z, 0) > 700) z -= 2;
        say(1124, 176, TX(s, S_NONE), CORMORANT_600, z, 0, 0xfff6f2, LEFT, 700);
        say_lines(1126, 250, TX(s, S_NONE2), JOST_400, 34, PINK, LEFT, 480, 2, 44);
    } else {
        const row_t *r = &row[hero];
        hero_words(s, r, hero, rows, &h);
        int z = 64, y = 405;
        while (z > 40 && type_width(r->name, CORMORANT_600, z, 0) > 700) z -= 2;
        say(1124, 176, r->name, CORMORANT_600, z, 0, 0xfff6f2, LEFT, 700);
        if (counted) {
            snprintf(buf, sizeof(buf), "%d%%", (int)(part * 100));
            say(1124, 329, buf, CORMORANT_500, 150, 0, INK, LEFT, 0);
        } else y = 260;
        const int two = !h.more[0] && !h.size[0];
        say_lines(1126, y, h.now, JOST_400, 34, h.running ? PINK : STATE_COL[r->kind], LEFT, 490, two ? 2 : 1, 42);
        if (h.more[0]) say_lines(1126, y + 42, h.more, JOST_400, 28, SOFT, LEFT, 490, 3, 36);
        else say(1126, y + 42, h.size, JOST_400, 28, 0, SOFT, LEFT, 490);
    }

    /* the others; with none, how to use the app */
    if (n < 2) {
        static const int STEP[3] = { N_S1, N_S2, N_S3 };
        say(1124, 560, NX(s, N_HOW), CORMORANT_600, 46, 0, 0xfff6f2, LEFT, 0);
        for (int i = 0; i < 3; i++) {
            snprintf(num, sizeof(num), "%d", i + 1);
            say(1144, 632 + i * 62, num, CORMORANT_500, 52, 0, PINK, MIDDLE, 0);
            say(1180, 630 + i * 62, NX(s, STEP[i]), JOST_400, 30, 0, 0xffe9ee, LEFT, 644);
        }
    } else
        for (int i = 0, k = 0; i < n; i++) {
            const row_t *r = &row[i];
            if (i == hero) continue;
            const int x = 1210 + 170 * k++;
            if (!r->no_pct) { snprintf(num, sizeof(num), "%d%%", (int)(r->frac * 100)); say(x, 593, num, JOST_400, 34, 0, INK, MIDDLE, 0); }
            row_words(s, r, i, rows, buf, sizeof(buf));
            say_lines(x, r->no_pct && type_width(buf, JOST_400, 28, 0) > 166 ? 593 : 631, buf, JOST_400, 28, STATE_COL[r->kind], MIDDLE, 166, r->no_pct ? 2 : 1, 38);
            say(x, 919, row_name(s, r), JOST_400, 28, 0, 0xfff0f2, MIDDLE, 154);
        }

    /* how to open the page */
    if (s->have_ip) scene_qr(c, s, 1644, 206, 180);
    if (s->pin[0]) say(1734, s->have_ip ? 452 : 300, s->pin, CORMORANT_600, 64, 0, INK, MIDDLE, 0);
    else if (s->have_ip) {
        char at[64];
        snprintf(at, sizeof(at), "%s:%d", s->ip, s->port);
        say(1824, 430, NX(s, N_OPEN), JOST_400, 28, 0, 0xffffff, RIGHT, 0);
        say(1824, 466, at, JOST_400, 28, 0, INK, RIGHT, 0);
    }

    if (warn) say(960, 1021, warn, JOST_400, 30, 0, 0xffffff, MIDDLE, 1700);
    else last_line(s, row, n, hero, run, JOST_400, JOST_400, WARM, 0xffe4ea);
    words_out(c, 0x22030f, 300);
    ap_hint(c, s, 1023, JOST_400, 0xffe4ea);
    if (px != video) memcpy(video, px, bytes);
}
