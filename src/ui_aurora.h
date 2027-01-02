/* The TV in the aurora theme (web/tema-aurora.css), after the model Kelvin chose on 01/01/2027, "Portal" (assets/intro-src/maquetes-tv/aurora-novo/A2.html):
 * the icon becomes a tunnel of 20 frames of light around the number, each lit one is 5%. At the left the speed, the time and the code to
 * open the page; at the right the others. Pure black, blue light from above and violet from below (his video abertura_ps4_1.mp4). The
 * letters are Chakra Petch, drawn by src/type.c. Included by ui.c for UI_THEME 4. What is still is kept (ui_base: the light behind;
 * ui_still: with the lit frames and the number). */
#include <emmintrin.h>
#include "type.h"
#include "ui_partes.h"
enum { N_FOOT, N_NET, N_SPEED, N_LEFT, N_OF, N_FREE, N_CODE, N_OPEN, N_HOW, N_S1, N_S2, N_S3, N_PREP };
static const str_t N[] = {
    [N_FOOT] = { "O botão PS volta ao menu", "The PS button opens the menu", "PS düğmesi menüye döner" },
    [N_NET] = { "Cabo", "Cable", "Kablo" },
    [N_SPEED] = { "Velocidade", "Speed", "Hız" },
    [N_LEFT] = { "Falta", "Time left", "Kalan" },
    [N_OF] = { "de", "of", "/" },
    [N_FREE] = { "livres", "free", "boş" },
    [N_CODE] = { "Código", "Code", "Kod" },
    [N_OPEN] = { "Abra no celular", "Open on your phone", "Telefonda açın" },
    [N_HOW] = { "Como usar", "How to use", "Nasıl kullanılır" },
    [N_S1] = { "Aponte o celular para o código", "Point your phone at the code", "Telefonu koda tutun" },
    [N_S2] = { "Cole o link na página que abrir", "Paste the link on the page", "Bağlantıyı sayfaya yapıştırın" },
    [N_S3] = { "Aperte Baixar: o PS4 faz o resto", "Press Download: the PS4 does the rest", "İndir'e basın: gerisini PS4 yapar" },
    [N_PREP] = { "Baixando", "Downloading", "İndiriliyor" },
};
#define NX(s, id) ((s)->lang == 1 ? N[id].pt : (s)->lang == 2 ? N[id].tr : N[id].en)
#define SOFT 0x98a8dc
#define UNIT 0x9fd6ff
#define CYAN 0x45c8ff
#define WARM 0xffd58a
#define MID_X 960
#define MID_Y 500
#define SKEW 0.0279f /* the frames lean a little, like the icon */
#define FRAMES 20

/* colours along a line, t 0..1 */
static uint32_t ramp(const uint32_t *k, int n, float t)
{
    t = cl1(t) * (n - 1.001f);
    int i = (int)t;
    return mix(k[i], k[i + 1], (int)((t - i) * 255)) & 0xffffff;
}

/* the colours by state (waiting, running, paused, failed, done): from the frames' lower left to their upper right, and the bars' */
static const uint32_t LIGHT[5][3] = { { 0x3d4a8c, 0x5a6cc0, 0x98a8dc }, { 0xa84ff5, 0x3a5bff, 0x45c8ff }, { 0x8a5a14, 0xe0a040, 0xffd58a }, { 0x8a1c3a, 0xff3d62, 0xff9dac }, { 0x0f6a50, 0x23c08f, 0x86f5cc } };
static const uint32_t BEAM[5][3] = { { 0x2a3260, 0x5a6cc0, 0x98a8dc }, { 0x8a2cf0, 0x2a6bff, 0x45c8ff }, { 0x6b4210, 0xe0a040, 0xffd58a }, { 0x5a1024, 0xe03a5c, 0xffa3ae }, { 0x0c4a38, 0x23c08f, 0x86f5cc } };
#define STATE_COL(k) ((k) == 0 ? SOFT : LIGHT[k][2])

/* black, with the blue light above, the violet one below and a little blue in the middle */
static void draw_back(uint32_t *px)
{
    static const float S[2][4][3] = { { { 0, 58, 144 }, { 0, 35, 80 }, { 0, 19, 44 }, { 0, 8, 18 } }, { { 68, 22, 148 }, { 38, 12, 80 }, { 20, 6, 40 }, { 10, 2, 20 } } };
    for (int y = 0; y < UI_H; y++)
        for (int x = 0; x < UI_W; x++) {
            const float u = (x - UI_W / 2) / 1344.0f, dt = noise(x, y) / 256.0f, a = (x - MID_X) / 520.0f, b = (y - MID_Y) / 420.0f, m = cl1(1 - rsq(a * a + b * b)) * 0.6f;
            float o[3] = { 0, 0, 0 };
            for (int k = 0; k < 2; k++) {
                const float v = (k ? UI_H - y : y) / 367.0f, t = rsq(u * u + v * v) * 4;
                if (t >= 4) continue;
                const int i = (int)t;
                for (int n = 0; n < 3; n++) { const float p = S[k][i][n], q = i < 3 ? S[k][i + 1][n] : 0; o[n] += p + (q - p) * (t - i); }
            }
            o[0] += (10 - o[0]) * m; o[1] += (43 - o[1]) * m * 0.7f; o[2] += (122 - o[2]) * m * 0.7f;
            px[y * UI_W + x] = 0xff000000u | (uint32_t)(o[0] + dt) << 16 | (uint32_t)(o[1] + dt) << 8 | (uint32_t)(o[2] + dt);
        }
}

typedef struct { float w, h, r; } frame_t; /* half sizes and the corner */
static frame_t frame_of(int i) /* 0 the inner one */
{
    const float t = i / (FRAMES - 1.0f), k = t * rsq(t) * rsq(rsq(t)); /* t to the 1.75 */
    return (frame_t){ 196 + k * 214, 178 + k * 206, 72 + k * 34 };
}

/* where along the frame a point is, 0..1 clockwise from the upper left (even speed in the corners too) */
static float along(const frame_t *f, float x, float y)
{
    const float a = f->w - f->r, b = f->h - f->r, q = 1.5708f * f->r, all = 4 * (a + b + q), ax = fab(x) - a, ay = fab(y) - b;
    float s;
    if (ax > 0 && ay > 0) {
        const float z = ax < ay ? ax / ay : ay / ax, g = z * (0.9724f - 0.1919f * z * z) / 1.5708f, t = (ax < ay ? g : 1 - g) * q; /* the angle, from the top or bottom to the side */
        s = y < 0 ? (x > 0 ? 2 * a + t : all - t) : (x > 0 ? 2 * a + q + 2 * b + q - t : 4 * a + 2 * b + 2 * q + t);
    } else if (ay > ax) s = y < 0 ? x + a : 2 * a + 2 * q + 2 * b + (a - x);
    else s = x > 0 ? 2 * a + q + y + b : 4 * a + 2 * b + 3 * q + (b - y);
    return s / all;
}

/* one frame: a line of width th; glow: how far its light goes.
 * Only the points near the line are looked at: from the others it jumps as far as the line is */
static void draw_frame(cv_t *c, const frame_t *f, const uint32_t *col, float th, int alpha, int glow)
{
    const int mx = (int)f->w + glow + 4, my = (int)(f->h + f->w * SKEW) + glow + 4;
    const float half = th / 2, near = half + glow + 1, w = 2 * f->w, h = 2 * f->h;
    for (int j = -my; j < my; j++)
        for (int i = -mx; i < mx; i++) {
            const float x = i + 0.5f, y = j + 0.5f - x * SKEW, d = fab(box_d(x + f->w, y + f->h, w, h, f->r));
            if (d > near) { const int jump = (int)((d - near) * 0.96f) - 1; if (jump > 0) i += jump; continue; }
            float a = cl1(half + 0.5f - d);
            const uint32_t k = ramp(col, 3, (x / w + 0.5f + 0.5f - y / h) / 2);
            if (glow && a < 1) { const float g = 1 - (d - half) / glow; if (g > 0) blend(c, MID_X + i, MID_Y + j, k, (int)(cl1(g) * cl1(g) * cl1(g) * 175)); }
            if (a > 0) blend(c, MID_X + i, MID_Y + j, k, (int)(a * alpha));
        }
}

/* the light behind the great number: the number drawn 8 times smaller and blurred */
static void num_light(cv_t *c, float x, int y, const char *num, int size, float sp, uint32_t col)
{
    enum { W = UI_W / 8, H = UI_H / 8, R = 3 };
    uint32_t *m = calloc((size_t)W * H, 4);
    unsigned char *a = malloc((size_t)W * H * 2), *t = a + W * H;
    if (m && a) {
        type_draw(m, W, W, H, x / 8, y / 8, num, CHAKRA_700, size / 8, sp / 8, 0xffffff);
        for (int i = 0; i < W * H; i++) a[i] = (unsigned char)(m[i] & 255);
        for (int pass = 0; pass < 3; pass++) {
            for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) { int s = 0; for (int k = -R; k <= R; k++) if (i + k >= 0 && i + k < W) s += a[j * W + i + k]; t[j * W + i] = (unsigned char)(s / (2 * R + 1)); }
            for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) { int s = 0; for (int k = -R; k <= R; k++) if (j + k >= 0 && j + k < H) s += t[(j + k) * W + i]; a[j * W + i] = (unsigned char)(s / (2 * R + 1)); }
        }
        for (int Y = 0; Y < H - 1; Y++)
            for (int X = 0; X < W - 1; X++) {
                const unsigned char *q = a + Y * W + X;
                if (!(q[0] | q[1] | q[W] | q[W + 1])) continue;
                for (int j = 0; j < 8; j++)
                    for (int i = 0; i < 8; i++) blend(c, X * 8 + i, Y * 8 + j, col, ((q[0] * (8 - i) + q[1] * i) * (8 - j) + (q[W] * (8 - i) + q[W + 1] * i) * j) * 42 >> 12);
            }
    }
    free(m);
    free(a);
}

/* an arrow and the line below it; k its size, w half of its line */
static void arrow(cv_t *c, int cx, int cy, float k, float w, float lean, uint32_t top, uint32_t low)
{
    const int A = (int)(46 * k + w) + 4;
    for (int j = -A; j < A; j++)
        for (int i = -A; i < A; i++) {
            const float x = i + 0.5f, y = j + 0.5f - x * lean, e = line_d(x, y, -26 * k, 36 * k, 26 * k, 36 * k);
            float d = line_d(x, y, 0, -32 * k, 0, 18 * k), a = line_d(x, y, -22 * k, -4 * k, 0, 18 * k), b = line_d(x, y, 22 * k, -4 * k, 0, 18 * k);
            if (a < d) d = a;
            if (b < d) d = b;
            if (e < d) d = e;
            if (d < w + 0.5f) blend(c, cx + i, cy + j, mix(top, low, (int)(cl1(y / (72 * k) + 0.5f) * 255)) & 0xffffff, (int)(cl1(w + 0.5f - d) * 255));
        }
}

/* the icon and the name, blue to violet */
static void draw_mark(cv_t *c)
{
    static const uint32_t RIM[3] = { 0x0b5cff, 0x8f30f5, 0xffffff }, NAME[4] = { 0x45c8ff, 0x2a80ff, 0x5a63ff, 0xa84ff5 };
    static const char *const T = "Download Manager";
    for (int j = -4; j < 76; j++)
        for (int i = -2; i < 74; i++) {
            const float x = i + 0.5f, y = j + 0.5f - (x - 36) * 0.07f, d = box_d(x - 3, y - 3, 66, 66, 19);
            if (d >= 0.5f) continue;
            blend(c, 96 + i, 54 + j, 0x03030a, (int)(cl1(0.5f - d) * 255));
            if (d > -4.5f) blend(c, 96 + i, 54 + j, ramp(RIM, 3, (x + y) / 144), (int)(cl1(0.5f - d) * cl1(d + 4.5f) * 255));
        }
    arrow(c, 132, 90, 0.56f, 2.8f, 0.07f, CYAN, CYAN);
    float x = put(c, 188, 103, "PS4 ", CHAKRA_600, 36, 0, 0xffffff);
    const float x0 = x, w = type_width(T, CHAKRA_600, 36, 0);
    for (const char *q = T; *q; q++) { const char one[2] = { *q, 0 }; x = put(c, x, 103, one, CHAKRA_600, 36, 0, ramp(NAME, 4, (x - x0 + 10) / w)); }
}

/* the four corners around a part of the screen */
static void corners(cv_t *c, int x, int y, int w, int h)
{
    for (int k = 0; k < 4; k++) {
        const int a = k & 1 ? x + w - 18 : x, b = k & 2 ? y + h - 2 : y, e = k & 1 ? x + w - 2 : x, f = k & 2 ? y + h - 18 : y;
        const uint32_t col = k & 2 ? 0x7446d8 : 0x4a67d8;
        rect(c, a, b, 18, 2, col);
        rect(c, e, f, 2, 18, col);
    }
}

/* a bar that is a beam: it starts thin and violet, grows, and ends in a white tip */
static void beam(cv_t *c, int x, int cy, int w, float f, int kind)
{
    enum { G = 9 };
    const float fw = w * cl1(f);
    for (int i = 0; i < w; i++) { blend(c, x + i, cy - 1, 0x8c9bff, 72); blend(c, x + i, cy, 0x8c9bff, 72); }
    if (fw < 1) return;
    for (int i = -G; i < (int)fw + G; i++) {
        const float u = i + 0.5f, t = cl1(u / fw), half = 1 + 4.2f * t, out = u < 0 ? -u : u > fw ? u - fw : 0;
        const uint32_t col = ramp(BEAM[kind], 3, t);
        for (int j = -6 - G; j < 6 + G; j++) {
            float dy = fab(j + 0.5f) - half;
            const float a = cl1(0.5f - dy) * cl1(fw - u + 0.5f) * cl1(u + 0.5f);
            if (a < 1) { if (dy < 0) dy = 0; const float g = 1 - rsq(out * out + dy * dy) / G; if (g > 0) blend(c, x + i, cy + j, col, (int)(g * g * (40 + 90 * t))); }
            if (a > 0) blend(c, x + i, cy + j, col, (int)(a * 255));
        }
    }
    for (int j = 0; j < 20; j++) for (int i = 0; i < 5; i++) blend(c, x + (int)fw - 3 + i, cy - 10 + j, 0xffffff, (int)(cl1(0.5f - box_d(i + 0.5f, j + 0.5f, 5, 20, 2.5f)) * 255));
}

/* what never changes: the light behind, the frames that are off, the icon and the name, the corners */
static void draw_base(uint32_t *px)
{
    static const uint32_t OFF[3] = { 0x5f6fd0, 0x5f6fd0, 0x5f6fd0 };
    cv_t cv = { px, UI_W }, *c = &cv;
    draw_back(px);
    for (int i = 0; i < FRAMES; i++) { const frame_t f = frame_of(i); draw_frame(c, &f, OFF, 1.4f, 61, 0); }
    draw_mark(c);
    corners(c, 68, 196, 430, 616);
    corners(c, 1412, 176, 440, 640);
}

/* what changes only with the percent, the state, or when a part comes or goes: the frames, the number, the corners */
enum { K_LIT, K_KIND, K_NUM, K_QR, K_WARN, K_EMPTY, K_N };
static void draw_still(uint32_t *px, const int *key)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    const int lit = key[K_LIT], kind = key[K_KIND];
    for (int i = 0; i < lit - 1; i++) {
        const frame_t f = frame_of(i);
        draw_frame(c, &f, LIGHT[kind], 1.6f + 2.2f * (i + 1) / lit, 64 + 191 * (i + 1) / lit, 0);
    }
    if (lit > 0) { const frame_t f = frame_of(lit - 1); draw_frame(c, &f, LIGHT[kind], 6, 255, 34); }
    if (key[K_NUM] >= 0) {
        char num[8];
        snprintf(num, sizeof(num), "%d", key[K_NUM]);
        const int size = key[K_NUM] > 99 ? 168 : 230, ps = key[K_NUM] > 99 ? 76 : 96, base = MID_Y + size * 296 / 1000;
        const float sp = -size * 0.03f, w = type_width(num, CHAKRA_700, size, sp) - sp + 8 + type_width("%", CHAKRA_500, ps, 0), x = MID_X - w / 2;
        num_light(c, x, base, num, size, sp, kind == 1 ? 0x3c78ff : mix(0, LIGHT[kind][1], 190) & 0xffffff);
        put(c, put(c, x, base, num, CHAKRA_700, size, sp, 0xffffff) - sp + 8, base, "%", CHAKRA_500, ps, 0, kind == 1 ? UNIT : STATE_COL(kind));
    } else arrow(c, MID_X, key[K_EMPTY] ? MID_Y : MID_Y - 28, key[K_EMPTY] ? 2.9f : 2.3f, key[K_EMPTY] ? 13 : 11, SKEW, kind == 1 ? CYAN : STATE_COL(kind), kind == 1 ? 0x7a5cff : LIGHT[kind][1]);
    if (key[K_QR]) {
        if (key[K_EMPTY]) fill_round(c, 96, 226, 300, 300, 18, 0xffffff, 255);
        else fill_round(c, 96, 556, 180, 180, 14, 0xffffff, 255);
    }
    if (key[K_WARN]) fill_round(c, 96, 974, 1728, 56, 6, 0xa82440, 235);
}

/* ---- what moves while something runs: two comets along the last lit frame, and pieces of data that fly into the tunnel */
static int g_path; /* of the last picture: how many frames are lit, 0 when nothing runs */
#define GLOW 8
int ui_anim_aurora(ui_anim_t *a, const ui_anim_t *old)
{
    a->path = g_path;
    if (!g_path) return 0;
    if (old && old->path == g_path) { memcpy(a, old, sizeof(*a)); return 1; }
    const frame_t f = frame_of(g_path - 1);
    const int mx = (int)f.w + GLOW + 6, my = (int)(f.h + f.w * SKEW) + GLOW + 6;
    const float near = 3 + GLOW, w = 2 * f.w, h = 2 * f.h;
    int n = 0;
    memset(a->from, 0, sizeof(a->from));
    for (int pass = 0; pass < 2; pass++) { /* how many in each step, then each in its place */
        for (int j = -my; j < my; j++)
            for (int i = -mx; i < mx; i++) {
                const float x = i + 0.5f, y = j + 0.5f - x * SKEW, d = fab(box_d(x + f.w, y + f.h, w, h, f.r));
                if (d > near) { const int jump = (int)((d - near) * 0.96f) - 1; if (jump > 0) i += jump; continue; }
                const int s = (int)(along(&f, x, y) * 65536) & 65535, k = s * UI_ANIM_STEPS >> 16;
                if (!pass) { if (n < UI_ANIM_MAX) { n++; a->from[k + 1]++; } continue; }
                if (n-- <= 0) continue;
                const int to = a->from[k]++;
                const float g = cl1(1 - (d - 2) / GLOW);
                a->at[to] = (MID_Y + j) * UI_W + MID_X + i;
                a->s[to] = (uint16_t)s;
                a->a[to] = (uint8_t)(cl1(3 - d) * 255);
                a->glow[to] = (uint8_t)(g * g * 150);
            }
        if (!pass) for (int k = 0; k < UI_ANIM_STEPS; k++) a->from[k + 1] += a->from[k];
    }
    for (int k = UI_ANIM_STEPS; k > 0; k--) a->from[k] = a->from[k - 1]; /* each was moved to the next one's start */
    a->from[0] = 0;
    return 2;
}

static inline uint32_t over(uint32_t p, uint32_t col, int a) /* a 0..256 */
{
    const uint32_t rb = p & 0xff00ff, g = p & 0xff00;
    return 0xff000000u | ((rb + ((((col & 0xff00ff) - rb) * (uint32_t)a) >> 8)) & 0xff00ff) | ((g + ((((col & 0xff00) - g) * (uint32_t)a) >> 8)) & 0xff00);
}

#define LAP 4200  /* ms for a comet to go round */
#define TAIL 13000 /* of 65536: how long it is */
void ui_anim_draw_aurora(const ui_anim_t *a, const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, long long ms)
{
    static uint8_t lut[TAIL / 32 + 2];
    if (!lut[1]) for (int i = 0; i < TAIL / 32 + 1; i++) { const float v = 1 - i * 32.0f / TAIL; lut[i] = (uint8_t)(v < 0 ? 1 : 1 + v * v * 254); }
    /* the pieces first: what they covered comes back, then where they are now */
    for (int i = 0; i < UI_ANIM_BITS; i++)
        for (int y = 0; y < was->h[i]; y++) { const size_t o = (size_t)(was->y[i] + y) * UI_W + was->x[i]; memcpy(dst + o, pic + o, (size_t)was->w[i] * 4); }
    const frame_t f = frame_of(a->path ? a->path - 1 : 0);
    const float in = f.w + 12, out = 446, side = f.h - f.r * 0.6f;
    for (int i = 0; i < UI_ANIM_BITS; i++) {
        uint32_t r = (uint32_t)(i + 1) * 2654435761u;
        const int right = i & 1, th = 2 + (r >> 8 & 1), len = 10 + (int)(r >> 10 & 31), life = 1300 + (int)(r >> 16 & 1023);
        const long long tt = ms + (r >> 4 & 8191);
        const float t = (float)(tt % life) / life;
        r = (r ^ (uint32_t)(tt / life) * 40503u) * 2246822519u; /* another place each time */
        r ^= r >> 15;
        const float y0 = ((int)(r >> 4 & 1023) - 512) / 512.0f * side, d = out - (out - in) * t * (0.45f + 0.55f * t); /* faster and faster */
        int l = (int)(len * (0.5f + t)), x = right ? MID_X + (int)d : MID_X - (int)d - l, y = MID_Y + (int)(y0 + (right ? d : -d) * SKEW);
        if (d + l > out + 20) l = (int)(out + 20 - d);
        was->h[i] = 0;
        if (l < 3 || !a->path) continue;
        if (!right) x = MID_X - (int)d - l;
        const uint32_t col = ramp(LIGHT[1], 3, (r >> 14 & 255) / 255.0f);
        const float al = cl1(t * 4) * (0.45f + 0.55f * t) * cl1((1 - t) * 9);
        uint32_t row[64];
        for (int k = 0; k < th; k++) {
            const size_t o = (size_t)(y + k) * UI_W + x;
            for (int u = 0; u < l; u++) row[u] = over(pic[o + u], col, (int)(al * (right ? l - u : u + 1) * 256 / l)); /* bright at the front */
            memcpy(dst + o, row, (size_t)l * 4);
        }
        was->x[i] = (short)x; was->y[i] = (short)y; was->w[i] = (short)l; was->h[i] = (short)th;
    }
    /* the comets: only the steps they are on, and those they were on */
    const unsigned head = (unsigned)(ms % LAP * 65536 / LAP);
    for (int k = 0; k < UI_ANIM_STEPS; k++) {
        const unsigned mid = (unsigned)k * (65536 / UI_ANIM_STEPS), back = (head - mid) & 32767; /* two of them, half the way apart */
        const int on = a->path && (back < TAIL + 64 || back > 32767 - 64);
        if (!on && !was->step[k]) continue;
        was->step[k] = (uint8_t)on;
        for (int i = a->from[k]; i < a->from[k + 1]; i++) {
            const unsigned b = (head - a->s[i]) & 32767;
            uint32_t p = pic[a->at[i]];
            if (on && b < TAIL) {
                const int v = lut[b / 32];
                if (a->glow[i]) p = over(p, 0x8fd0ff, a->glow[i] * v >> 8);
                if (a->a[i]) p = over(p, 0xffffff, a->a[i] * v >> 8);
            }
            dst[a->at[i]] = p;
        }
    }
}

static void put_mid(cv_t *c, int y, const char *s, int face, int size, uint32_t col) { put(c, MID_X - type_width(s, face, size, 0) / 2, y, s, face, size, 0, col); }

static void draw_main_new(uint32_t *video, int pitch, const ui_state_t *s)
{
    static int skey[K_N];
    static char sub[5][256], right[5][40], name[200];
    row_t row[5];
    int kind[5], rows;
    char buf[256], t[300], st[200], num[24], num2[24];
    const int n = make_rows(s, row, sub, right, name, &rows);
    const char *const warn = warning(s), *rest = "";
    for (int i = 0; i < n; i++) { row[i].sub = sub[i]; row[i].right = right[i]; kind[i] = row[i].kind; }
    const int hero = featured(kind, n);
    int run = 0;
    for (int i = 0; i < s->n_dl; i++) run += s->dl[i].state == 0;
    const float part = n && !row[hero].no_pct ? cl1((float)row[hero].frac) : 0;
    const int pct = (int)(part * 100), lit = n ? (pct < 5 ? 1 : pct / 5) : 0; /* the first one is always lit */
    g_path = n && kind[hero] == 1 ? lit : 0;

    const size_t bytes = (size_t)UI_W * UI_H * 4;
    if (ui_own != UI_THEME) { /* the first picture of this theme */
        ui_own = UI_THEME;
        if (!ui_base) ui_base = malloc(bytes);
        if (!ui_still && ui_base) ui_still = malloc(bytes);
        if (!ui_work) ui_work = malloc(bytes);
        if (ui_base) draw_base(ui_base);
        skey[K_LIT] = -1;
    }
    uint32_t *const base = ui_base, *const still = ui_still, *const work = ui_work;
    uint32_t *px = work && pitch == UI_W ? work : video;
    const int key[K_N] = { lit, n ? kind[hero] : 1, n && !row[hero].no_pct ? pct : -1, s->have_ip != 0, warn != NULL, n == 0 };
    if (!still || pitch != UI_W) { /* no memory for the kept pictures: plain, but all the words */
        for (int y = 0; y < UI_H; y++) for (int x = 0; x < UI_W; x++) px[y * pitch + x] = 0xff03040cu;
        if (pitch == UI_W) { draw_base(px); draw_still(px, key); }
    } else {
        if (memcmp(key, skey, sizeof(key))) {
            memcpy(still, base, bytes);
            draw_still(still, key);
            memcpy(skey, key, sizeof(key));
        }
        memcpy(px, still, bytes);
    }
    cv_t cv = { px, pitch }, *c = &cv;

    /* the one that runs */
    if (n == 0) {
        int z = 42;
        while (z > 30 && type_width(TX(s, S_NONE), CHAKRA_600, z, 0) > 1000) z -= 2;
        put_mid(c, 952, TX(s, S_NONE), CHAKRA_600, z, 0xffffff);
        if (!warn) put_mid(c, 1013, type_fit(TX(s, S_NONE2), CHAKRA_500, 28, 0, 960, t, sizeof(t)), CHAKRA_500, 28, SOFT);
    } else {
        const row_t *r = &row[hero];
        const int dl = hero < rows, going = dl && s->dl[hero].state == 0, job = !dl && s->job_present && r->name == s->job_cur;
        const double speed = going ? s->dl[hero].speed : 0;
        const long long left = dl ? s->dl[hero].eta : job ? s->job_eta : s->inst_eta;
        double got = dl ? (double)s->dl[hero].done : 0, all = dl ? (double)s->dl[hero].size : 0;
        if (job && strcmp(s->job_op, "delete")) { got = (double)s->job_done; all = (double)s->job_total; }
        int z = 42;
        while (z > 32 && type_width(r->name, CHAKRA_600, z, 0) > 1180) z -= 2;
        put_mid(c, 952, type_fit(r->name, CHAKRA_600, z, 0, 1180, t, sizeof(t)), CHAKRA_600, z, 0xffffff);
        if (got > 0) {
            const char *u = amount(got, s->lang, num, sizeof(num)), *ua = amount(all, s->lang, num2, sizeof(num2));
            if (all <= 0) snprintf(buf, sizeof(buf), "%s %s", num, u);
            else if (strcmp(u, ua)) snprintf(buf, sizeof(buf), "%s %s %s %s %s", num, u, NX(s, N_OF), num2, ua);
            else snprintf(buf, sizeof(buf), "%s %s %s %s", num, NX(s, N_OF), num2, ua);
            put_mid(c, 634, buf, CHAKRA_500, 28, SOFT);
        }

        /* at the left: how fast and how long; or how it is */
        first_part(r->sub, s->lang, st, sizeof(st), &rest);
        int y = 241;
        if (speed > 1) {
            const char *u = amount(speed, s->lang, num, sizeof(num));
            snprintf(buf, sizeof(buf), "%s/s", u);
            put(c, 96, y, NX(s, N_SPEED), CHAKRA_500, 28, 0, SOFT);
            put(c, put(c, 96, y + 80, num, CHAKRA_600, 84, 0, 0xffffff) + 12, y + 80, buf, CHAKRA_500, 34, 0, UNIT);
            y += 154;
        } else {
            const char *w = going ? NX(s, N_PREP) : r->no_pct && r->kind == 2 ? TX(s, S_PW_WAIT) : st;
            const int big = type_width(w, CHAKRA_600, 48, 0) <= 376;
            if (big) put(c, 96, y + 24, w, CHAKRA_600, 48, 0, STATE_COL(r->kind));
            else lines(c, 96, y, w, CHAKRA_600, 30, 376, 3, 38, STATE_COL(r->kind));
            first_part(right[hero], s->lang, num2, sizeof(num2), &rest);
            if (r->kind != 1) lines(c, 96, y + (big ? 76 : 126), r->kind == 2 && r->no_pct ? r->sub : num2, CHAKRA_500, 28, 376, 4, 36, SOFT);
            y += big ? 100 : 130;
        }
        if (r->kind == 1 && left >= 0 && left < 360000) {
            if (left >= 3600) snprintf(num, sizeof(num), "%dh%02d", (int)(left / 3600), (int)(left % 3600 / 60));
            else snprintf(num, sizeof(num), "%d:%02d", (int)(left / 60), (int)(left % 60));
            put(c, 96, y, NX(s, N_LEFT), CHAKRA_500, 28, 0, SOFT);
            put(c, 96, y + 80, num, CHAKRA_600, 84, 0, 0xffffff);
        }
    }

    /* the others; with none, how to use the app */
    if (n < 2) {
        static const int STEP[3] = { N_S1, N_S2, N_S3 };
        put(c, 1440, 240, NX(s, N_HOW), CHAKRA_600, 40, 0, 0xffffff);
        for (int i = 0; i < 3; i++) {
            const int y = 358 + i * 156;
            snprintf(num, sizeof(num), "%d", i + 1);
            put(c, 1440, y + 30, num, CHAKRA_700, 84, 0, ramp(LIGHT[1], 3, 1 - i / 2.0f));
            lines(c, 1514, y, NX(s, STEP[i]), CHAKRA_500, 28, 310, 3, 36, 0xffffff);
        }
    } else
        for (int i = 0, k = 0; i < n; i++) {
            const row_t *r = &row[i];
            if (i == hero) continue;
            const int y = 223 + k++ * 158;
            put(c, 1440, y, type_fit(r->name, CHAKRA_500, 28, 0, 384, t, sizeof(t)), CHAKRA_500, 28, 0, 0xffffff);
            if (r->no_pct && r->kind == 2) { /* it waits for a password: the advice takes the bar's place */
                lines(c, 1440, y + 37, r->sub, CHAKRA_500, 28, 384, 3, 35, STATE_COL(2));
                continue;
            }
            first_part(r->sub, s->lang, st, sizeof(st), &rest);
            if (i < rows && s->dl[i].state == 0) { /* it runs too: its own speed */
                const char *u = amount(s->dl[i].speed, s->lang, num, sizeof(num));
                if (s->dl[i].speed > 1) snprintf(st, sizeof(st), "%s %s/s", num, u);
                else snprintf(st, sizeof(st), "%s", NX(s, N_PREP));
            }
            int room = 384;
            if (!r->no_pct) {
                snprintf(num, sizeof(num), "%d%%", (int)(r->frac * 100));
                put_right(c, 1824, y + 40, num, CHAKRA_600, 38, 0, 0xffffff);
                room -= (int)type_width("100%", CHAKRA_600, 38, 0) + 14;
            }
            put(c, 1440, y + 37, type_fit(st, CHAKRA_500, 28, 0, room, t, sizeof(t)), CHAKRA_500, 28, 0, STATE_COL(r->kind));
            beam(c, 1440, y + 63, 384, r->no_pct ? 0 : (float)r->frac, r->kind);
        }

    /* how to open the page */
    {
        const int big = n == 0, qx = 96, qy = big ? 226 : 556, qs = big ? 300 : 180, x = !s->have_ip || big ? 96 : 300;
        char url[64];
        if (s->pin[0]) {
            const int y = big ? 590 : 614;
            put(c, x, y, NX(s, N_CODE), CHAKRA_500, 28, 0, SOFT);
            put(c, x, y + (big ? 94 : 76), s->pin, CHAKRA_600, big ? 104 : 80, 0, 0xffffff);
        } else {
            lines(c, x, big ? 590 : s->have_ip ? 638 : 735, NX(s, N_OPEN), CHAKRA_600, 28, 484 - x, 2, 34, 0xffffff);
        }
        snprintf(url, sizeof(url), "%s:%d", s->ip, s->port);
        put(c, 96, big && s->have_ip && !s->pin[0] ? 632 : 779, type_fit(s->have_ip ? url : TX(s, S_OFFLINE), CHAKRA_500, 28, 0, 384, t, sizeof(t)), CHAKRA_500, 28, 0, s->have_ip ? CYAN : WARM);
        if (s->have_ip) {
            uint8_t m[QR_MAX * QR_MAX];
            snprintf(url, sizeof(url), "http://%s:%d", s->ip, s->port);
            const int q = qr_make(url, m), unit = q ? (qs - 20) / q : 0, off = (qs - unit * q) / 2;
            for (int j = 0; j < q; j++) for (int i = 0; i < q; i++) if (m[j * q + i]) rect(c, qx + off + i * unit, qy + off + j * unit, unit, unit, 0x0a1020);
        }
    }

    /* the last line: what is wrong, or the console and the advices */
    put_right(c, 1824, 99, TX(s, S_REST), CHAKRA_500, 28, 0, WARM);
    if (warn) put(c, 124, 1012, type_fit(warn, CHAKRA_600, 28, 0, 1670, t, sizeof(t)), CHAKRA_600, 28, 0, 0xffffff);
    else {
        buf[0] = 0;
        if (s->link >= 0) snprintf(buf, sizeof(buf), "%s", s->link != 1 ? NX(s, N_NET) : s->ssid[0] ? type_fit(s->ssid, CHAKRA_500, 28, 0, 150, t, sizeof(t)) : "Wi-Fi");
        if (s->disk_total > 0) {
            const char *u = amount((double)s->disk_free, s->lang, num, sizeof(num));
            size_t k = strlen(buf);
            snprintf(buf + k, sizeof(buf) - k, "%s%s %s %s", k ? " · " : "", num, u, NX(s, N_FREE));
        }
        const float xe = put(c, 96, 1013, buf, CHAKRA_500, 28, 0, s->disk_total > 0 && s->disk_free < s->disk_total / 10 ? WARM : SOFT);
        put_right(c, 1824, 1013, NX(s, N_FOOT), CHAKRA_500, 28, 0, SOFT);
        if (run > 1) { /* all of them together */
            const char *u = amount(s->total_speed, s->lang, num, sizeof(num));
            snprintf(buf, sizeof(buf), "Total: %s %s/s", num, u);
            put_mid(c, 1013, buf, CHAKRA_600, 28, UNIT);
            const float h = type_width(buf, CHAKRA_600, 28, 0) / 2;
            ap_gap(xe, 960 - h);
            ap_gap(960 + h, 1824 - type_width(NX(s, N_FOOT), CHAKRA_500, 28, 0));
        } else if (n == 0) { /* "paste a link" is in the middle */
            const float h = type_width(type_fit(TX(s, S_NONE2), CHAKRA_500, 28, 0, 960, t, sizeof(t)), CHAKRA_500, 28, 0) / 2;
            ap_gap(xe, 960 - h);
            ap_gap(960 + h, 1824 - type_width(NX(s, N_FOOT), CHAKRA_500, 28, 0));
        } else ap_gap(xe, 1824 - type_width(NX(s, N_FOOT), CHAKRA_500, 28, 0));
        ap_hint(c, s, 1013, CHAKRA_500, 0xdfe4ff);
    }
    if (px != video) memcpy(video, px, bytes);
}
