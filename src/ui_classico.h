/* The TV in the Classic look of 01/01/2027, made after the model Kelvin approved (assets/intro-src/maquetes-tv/classico-novo/tv.inc): the
 * opening's curves, symbols and controller behind, the address and the network at the left, the downloads at the right with a great percentage.
 * The letters are Inter, drawn by src/type.c. Included by ui.c for UI_THEME 0. What is still is kept (ui_base, ui_still). */
#include <xmmintrin.h>
#include "type.h"
enum { K_OPEN, K_NET, K_DOWN, K_CABLE };
static const str_t K[] = {
    [K_OPEN] = { "Abra no celular ou no PC", "Open on your phone or PC", "Telefon veya PC'de açın" },
    [K_NET] = { "Rede", "Network", "Ağ" },
    [K_DOWN] = { "Downloads", "Downloads", "İndirmeler" },
    [K_CABLE] = { "Cabo", "Cable", "Kablo" },
};
#define KX(s, id) ((s)->lang == 1 ? K[id].pt : (s)->lang == 2 ? K[id].tr : K[id].en)
#define MUTE 0x9fa8d8
#define SKY 0x6cb8ff
#define PALE 0xc4cdf2

static inline float rsq(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
static inline float fab(float v) { return v < 0 ? -v : v; }
static inline float cl1(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static inline float box_d(float x, float y, float w, float h, float r)
{
    float qx = fab(x - w / 2) - (w / 2 - r), qy = fab(y - h / 2) - (h / 2 - r);
    if (qx > 0 && qy > 0) return rsq(qx * qx + qy * qy) - r;
    return (qx > qy ? qx : qy) - r;
}

static float put(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { return type_draw(c->px, c->pitch, UI_W, UI_H, x, y, s, face, size, sp, col); }
static void put_right(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { put(c, x - type_width(s, face, size, sp) + sp, y, s, face, size, sp, col); }
static void put_mid(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { put(c, x - (type_width(s, face, size, sp) - sp) / 2, y, s, face, size, sp, col); }

/* the colours of a line of stops, k from 0 to 1 */
typedef struct { float at; uint32_t col; } stop_t;
static uint32_t ramp(const stop_t *s, int n, float k)
{
    for (int i = 1; i < n; i++) if (k < s[i].at) return mix(s[i - 1].col, s[i].col, (int)(cl1((k - s[i - 1].at) / (s[i].at - s[i - 1].at)) * 255)) & 0xffffff;
    return s[n - 1].col;
}
static const stop_t NAME[] = { { 0, 0x3fa2ff }, { 0.4f, 0x4f86ff }, { 0.62f, 0x7a78ff }, { 1, 0xa05cff } }, BEAM[] = { { 0, 0x19b4ff }, { 0.55f, 0x3f6bff }, { 1, 0x9a5cff } };

/* letters whose colour runs from the left to the right over span; the letters are first drawn white on black, to know their shape */
#define TW 720
#define TH 130
static void put_ramp(cv_t *c, float x, int y, const char *s, int face, int size, float sp, float from, float span)
{
    static uint32_t *t; /* asked for once: as a fixed array it made the program 370 KB bigger in memory */
    const int X = (int)x - 4, Y = y - size;
    if (!t && !(t = malloc(TW * TH * sizeof(*t)))) { put(c, x, y, s, face, size, sp, ramp(NAME, 4, (x - from) / span)); return; }
    memset(t, 0, TW * TH * sizeof(*t));
    type_draw(t, TW, TW, TH, x - X, size, s, face, size, sp, 0xffffff);
    for (int j = 0; j < TH && j < size * 5 / 4; j++)
        for (int i = 0; i < TW; i++) if (t[j * TW + i] & 255) blend(c, X + i, Y + j, ramp(NAME, 4, (X + i - from) / span), t[j * TW + i] & 255);
}

/* ---- small drawings, from the same paths as the opening's (M L H V C Z) */
#define PMAX 160
typedef struct { float x[PMAX], y[PMAX]; unsigned char up[PMAX]; int n; } path_t; /* up: the pen goes there without drawing */
static float num_at(const char **s)
{
    float v = 0, k = 1, neg = 1;
    while (**s == ' ' || **s == ',') (*s)++;
    if (**s == '-') { neg = -1; (*s)++; }
    for (; **s >= '0' && **s <= '9'; (*s)++) v = v * 10 + (**s - '0');
    if (**s == '.') for ((*s)++; **s >= '0' && **s <= '9'; (*s)++) v += (**s - '0') * (k *= 0.1f);
    return v * neg;
}
static void path_add(path_t *p, float x, float y, int up) { if (p->n < PMAX) { p->x[p->n] = x; p->y[p->n] = y; p->up[p->n++] = (unsigned char)up; } }
/* co, si: the turn; k: the size; then moved to tx, ty */
static void path_make(path_t *p, const char *s, float tx, float ty, float co, float si, float k)
{
    float x = 0, y = 0, x0 = 0, y0 = 0;
    char op = 'M';
    p->n = 0;
    while (*s) {
        if ((*s >= 'A' && *s <= 'Z')) op = *s++;
        if (op == 'Z') { path_add(p, x0, y0, 0); x = x0; y = y0; while (*s == ' ') s++; continue; }
        if (op == 'C') {
            float a = num_at(&s), b = num_at(&s), c = num_at(&s), d = num_at(&s), e = num_at(&s), f = num_at(&s);
            for (int i = 1; i <= 8; i++) {
                float t = i / 8.0f, u = 1 - t;
                path_add(p, u * u * u * x + 3 * u * u * t * a + 3 * u * t * t * c + t * t * t * e, u * u * u * y + 3 * u * u * t * b + 3 * u * t * t * d + t * t * t * f, 0);
            }
            x = e; y = f;
        } else {
            if (op != 'V') x = num_at(&s);
            if (op != 'H') y = num_at(&s);
            path_add(p, x, y, op == 'M');
            if (op == 'M') { x0 = x; y0 = y; op = 'L'; }
        }
        while (*s == ' ') s++;
    }
    for (int i = 0; i < p->n; i++) { float a = p->x[i] * k, b = p->y[i] * k; p->x[i] = tx + a * co - b * si; p->y[i] = ty + a * si + b * co; }
}

/* fa: how much of fill (0: empty inside); w: half of the line, in col with strength sa; g: the light around, ga its strength */
static void path_draw(cv_t *c, const path_t *p, uint32_t fill, float fa, float w, uint32_t col, float sa, int g, float ga)
{
    float l = 1e9f, r = -1e9f, t = 1e9f, b = -1e9f;
    for (int i = 0; i < p->n; i++) { if (p->x[i] < l) l = p->x[i]; if (p->x[i] > r) r = p->x[i]; if (p->y[i] < t) t = p->y[i]; if (p->y[i] > b) b = p->y[i]; }
    const int m = (int)w + g + 2;
    for (int y = (int)t - m; y <= (int)b + m; y++)
        for (int x = (int)l - m; x <= (int)r + m; x++) {
            float px = x + 0.5f, py = y + 0.5f, best = 1e9f;
            int in = 0;
            for (int i = 0; i < p->n; i++) {
                float bx = p->x[i], by = p->y[i], ax = i && !p->up[i] ? p->x[i - 1] : bx, ay = i && !p->up[i] ? p->y[i - 1] : by, ux = bx - ax, uy = by - ay, q = ux * ux + uy * uy;
                float f = q > 0 ? cl1((ux * (px - ax) + uy * (py - ay)) / q) : 0, dx = px - ax - ux * f, dy = py - ay - uy * f;
                q = dx * dx + dy * dy;
                if (q < best) best = q;
                if ((ay > py) != (by > py) && px < ax + (py - ay) * ux / uy) in = !in;
            }
            best = rsq(best);
            if (fa > 0) blend(c, x, y, fill, (int)(cl1(0.5f + (in ? best : -best)) * fa * 255));
            if (w <= 0) continue;
            if (best < w + 0.5f) blend(c, x, y, col, (int)(cl1(w + 0.5f - best) * sa * 255));
            else if (g && best < w + g) { float q = 1 - (best - w) / g; blend(c, x, y, col, (int)(q * q * ga * 255)); }
        }
}

/* a round line (w half of it), or a full dot with w = 0 */
static void circle(cv_t *c, float cx, float cy, float R, float w, uint32_t col, float sa, int g, float ga)
{
    const int A = (int)(R + w) + g + 2;
    for (int y = (int)cy - A; y <= (int)cy + A; y++)
        for (int x = (int)cx - A; x <= (int)cx + A; x++) {
            float u = x + 0.5f - cx, v = y + 0.5f - cy, d = rsq(u * u + v * v) - R;
            if (w > 0) d = fab(d) - w;
            if (d < 0.5f) blend(c, x, y, col, (int)(cl1(0.5f - d) * sa * 255));
            else if (g && d < g) { float q = 1 - d / g; blend(c, x, y, col, (int)(q * q * ga * 255)); }
        }
}

static void fill_round(cv_t *c, int x, int y, int w, int h, float r, uint32_t col, int a)
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) blend(c, x + i, y + j, col, (int)(cl1(0.5f - box_d(i + 0.5f, j + 0.5f, w, h, r)) * a));
}

static void symbol(cv_t *c, char k, float x, float y, float z, float co, float si, uint32_t col, float a)
{
    path_t p;
    if (k == 'o') { circle(c, x, y, 46 * z, 5 * z, col, a, 9, a * 0.55f); return; }
    path_make(&p, k == 'x' ? "M-40-40L40 40M40-40L-40 40" : "M0-46L48 40H-48Z", x, y, co, si, z);
    path_draw(c, &p, 0, 0, 5 * z, col, a, 9, a * 0.55f);
}

/* the controller, turned 8 degrees to the left; a its strength */
static void controller(cv_t *c, float x, float y, float z, float a, int glow)
{
    static const signed char B[4][2] = { { 46, -26 }, { 59, -13 }, { 46, 0 }, { 33, -13 } };
    const float co = 0.99027f, si = -0.13917f;
    const uint32_t L = 0xc3b6ff;
    path_t p;
#define AT(u, v) x + ((u) * co - (v) * si) * z, y + ((u) * si + (v) * co) * z
    path_make(&p, "M-44-38H44C60-38 66-26 70-8L82 36C87 58 64 64 53 46L39 26H-39L-53 46C-64 64-87 58-82 36L-70-8C-66-26-60-38-44-38Z", x, y, co, si, z);
    path_draw(c, &p, 0x1a1550, 0.75f * a, 2 * z, L, a, glow, a * 0.5f);
    path_make(&p, "M-18-38V-18H18V-38", x, y, co, si, z);
    path_draw(c, &p, 0, 0, 1.5f * z, L, a, 0, 0);
    path_make(&p, "M-46-25V-1M-58-13H-34", x, y, co, si, z);
    path_draw(c, &p, 0, 0, 3.5f * z, L, a, 0, 0);
    circle(c, AT(-20, 9), 10 * z, 1.5f * z, L, a, 0, 0);
    circle(c, AT(20, 9), 10 * z, 1.5f * z, L, a, 0, 0);
    for (int i = 0; i < 4; i++) circle(c, AT(B[i][0], B[i][1]), 4.5f * z, 0, 0xcfdcff, a, 0, 0);
#undef AT
}

/* phone, console, PC in one small line */
static void minis(cv_t *c, float x, float y, float z)
{
    static const char *const P[] = { "M8 3H21C24 3 26 5 26 8V38C26 41 24 43 21 43H8C5 43 3 41 3 38V8C3 5 5 3 8 3Z", "M12 37H17", "M66 5L83 3V43L66 41Z", "M83 7L94 9V22", "M71 14V32", "M156 7H184C186 7 187 8 187 10V29C187 31 186 32 184 32H156C154 32 153 31 153 29V10C153 8 154 7 156 7Z", "M147 39H193" };
    static const unsigned char D[] = { 36, 45, 54, 120, 129, 138 };
    const uint32_t L = 0xa9b4ea;
    path_t p;
    for (unsigned i = 0; i < sizeof(P) / sizeof(P[0]); i++) { path_make(&p, P[i], x, y, 1, 0, z); path_draw(c, &p, 0, 0, 1.5f * z, L, 1, 0, 0); }
    for (unsigned i = 0; i < sizeof(D); i++) circle(c, x + D[i] * z, y + 24 * z, 2.25f * z, 0, L, 1, 0, 0);
    path_make(&p, "M92 29H106C110 29 111 33 112 38C113 44 108 44 105 39H93C90 44 85 44 86 38C87 33 88 29 92 29Z", x, y, 1, 0, z);
    path_draw(c, &p, L, 1, 0, 0, 0, 0, 0);
}

/* the icon: k its size against the opening's (224) */
static void tile(cv_t *c, int x, int y, float k)
{
    static const stop_t IN[] = { { 0, 0x2aa0f5 }, { 0.35f, 0x2459a8 }, { 0.62f, 0x26306e }, { 1, 0x4a34a8 } }, OUT[] = { { 0, 0x6fd0ff }, { 0.5f, 0x4a6fd8 }, { 1, 0x8a6bff } };
    const int z = (int)(224 * k + 0.5f), G = 34;
    path_t p;
    for (int j = -G; j < z + G; j++)
        for (int i = -G; i < z + G; i++) {
            float d = box_d(i + 0.5f, j + 0.5f, z, z, 52 * k), t = (i + j) / (2.0f * z);
            if (d < 0.5f) blend(c, x + i, y + j, mix(ramp(IN, 4, t), ramp(OUT, 3, t), (int)(cl1(2.5f + d) * 255)) & 0xffffff, (int)(cl1(0.5f - d) * 255));
            else if (d < G) { float g = 1 - d / G; blend(c, x + i, y + j, 0x3c78ff, (int)(g * g * 130)); }
        }
    path_make(&p, "M-8-64H8V-1H49L0 52L-49-1H-8Z", x + 111 * k, y + 112 * k, 1, 0, k);
    path_draw(c, &p, 0xffffff, 1, 2.5f * k, 0xffffff, 1, 0, 0);
    fill_round(c, x + (int)(53 * k + 0.5f), y + (int)(177 * k + 0.5f), (int)(116 * k + 0.5f), (int)(16 * k + 0.5f), 8 * k, 0xf2f3ff, 255);
}

/* ---- the background */
/* where a curve of the corners passes, for each x: y[], and how long the step is there (to measure across it) */
static void curve(const float *q, int n, float *y, float *len)
{
    for (int x = 0; x < UI_W; x++) { y[x] = -1e6f; len[x] = 1; }
    for (int s = 0; s < n; s++, q += 6) {
        int last = -1;
        float py = 0, pxx = 0;
        for (int i = 0; i <= 4000; i++) {
            float t = i / 4000.0f, u = 1 - t, X = u * u * u * q[0] + 3 * u * u * t * q[2] + 3 * u * t * t * q[4] + t * t * t * q[6], Y = u * u * u * q[1] + 3 * u * u * t * q[3] + 3 * u * t * t * q[5] + t * t * t * q[7];
            int x = (int)X;
            if (i && x != last && x >= 0 && x < UI_W && X != pxx) { float m = (Y - py) / (X - pxx); y[x] = Y; len[x] = rsq(1 + m * m); }
            last = x; py = Y; pxx = X;
        }
    }
    for (int x = 1; x < UI_W; x++) /* a little beyond the picture's edge, for its light */
        if (y[x] < -1e5f && y[x - 1] > -1e5f) { float m = y[x - 1] - y[x - 2]; for (int i = 0; i < 20 && x + i < UI_W; i++) { y[x + i] = y[x - 1] + m * (i + 1); len[x + i] = len[x - 1]; } break; }
    for (int x = UI_W - 2; x >= 0; x--)
        if (y[x] < -1e5f && y[x + 1] > 900) { float m = y[x + 1] - y[x + 2]; for (int i = 0; i < 20 && x - i >= 0; i++) { y[x - i] = y[x + 1] + m * (i + 1); len[x - i] = len[x + 1]; } break; }
}

static inline void over(float *p, uint32_t col, float a) { p[0] += ((float)(col >> 16 & 255) - p[0]) * a; p[1] += ((float)(col >> 8 & 255) - p[1]) * a; p[2] += ((float)(col & 255) - p[2]) * a; }

static void glass(float (*b)[3], int x, int y, int w, int h)
{
    const int G = 40;
    for (int j = -G; j < h + G; j++)
        for (int i = -G; i < w + G; i++) {
            if (x + i < 0 || y + j < 0 || x + i >= UI_W || y + j >= UI_H) continue;
            float *p = b[(y + j) * UI_W + x + i], d = box_d(i + 0.5f, j + 0.5f, w, h, 28), in = cl1(0.5f - d);
            if (d > 0 && d < G) { float g = 1 - d / G; over(p, 0x2846dc, g * g * 0.13f * (1 - in)); }
            if (in <= 0) continue;
            float t = cl1((i * 0.5f + j * 0.866f) / (w * 0.5f + h * 0.866f)), q = t < 0.45f ? t / 0.45f : (t - 0.45f) / 0.55f;
            over(p, t < 0.45f ? mix(0x182860, 0x0a0d26, (int)(q * 255)) : mix(0x0a0d26, 0x181242, (int)(q * 255)), (t < 0.45f ? 0.8f + 0.06f * q : 0.86f - 0.02f * q) * in);
            over(p, 0x6080f0, cl1(2.5f + d) * 0.32f * in);
        }
}

static void draw_back(uint32_t *px)
{
    static const float E1[] = { 525, 0, 440, 120, 330, 180, 180, 228, 110, 252, 50, 278, 0, 301 }, E2[] = { 744, 0, 690, 150, 600, 320, 400, 333, 250, 350, 120, 370, 0, 471 }, E3[] = { 1920, 726, 1840, 830, 1740, 865, 1620, 900, 1460, 947, 1340, 1000, 1249, 1080 };
    static const float LIGHT[3][4] = { { 1920, 0, 620, 460 }, { 0, 0, 900, 760 }, { 0, 1080, 760, 620 } };
    static const uint32_t LC[3] = { 0x2a2050, 0x0e2450, 0x0b2f5c };
    static const stop_t F1[] = { { 0, 0x1f4fb4 }, { 0.55f, 0x1a3a8c }, { 1, 0x14225c } }, F2[] = { { 0, 0x10275a }, { 0.6f, 0x0a1230 }, { 1, 0x070b1e } }, F3[] = { { 0, 0x3b22a0 }, { 0.45f, 0x221a66 }, { 1, 0x11123a } };
    float (*b)[3] = malloc((size_t)UI_W * UI_H * sizeof(*b)), *y = malloc(6 * UI_W * sizeof(float));
    cv_t cv = { px, UI_W }, *c = &cv;
    if (!b || !y) { /* no memory for the fine picture: a plain one */
        for (int i = 0; i < UI_W * UI_H; i++) px[i] = 0xff070b20u;
        free(b);
        free(y);
        return;
    }
    curve(E1, 2, y, y + UI_W);
    curve(E2, 2, y + 2 * UI_W, y + 3 * UI_W);
    curve(E3, 2, y + 4 * UI_W, y + 5 * UI_W);
    for (int j = 0; j < UI_H; j++)
        for (int i = 0; i < UI_W; i++) {
            float *p = b[j * UI_W + i], X = i + 0.5f, Y = j + 0.5f, d;
            p[0] = 4; p[1] = 5; p[2] = 13;
            for (int k = 0; k < 3; k++) { float u = (X - LIGHT[k][0]) / LIGHT[k][2], v = (Y - LIGHT[k][1]) / LIGHT[k][3]; u = u * u + v * v; if (u < 1) over(p, LC[k], 1 - rsq(u)); }
            if (i < 764) {
                d = (Y - y[2 * UI_W + i]) / y[3 * UI_W + i];
                if (d < 0.5f) over(p, ramp(F2, 3, cl1((X * 700 - (Y - 420) * 420) / (700 * 700 + 420 * 420))), cl1(0.5f - d));
                over(p, 0x3a5cb0, cl1(1.25f - fab(d)) * 0.3f);
                if (i < 545) {
                    d = (Y - y[i]) / y[UI_W + i];
                    if (d < 0.5f) over(p, ramp(F1, 3, cl1((X * 470 + Y * 250) / (470 * 470 + 250 * 250))), cl1(0.5f - d));
                    d = fab(d);
                    if (d < 14) { float g = 1 - d / 14; over(p, 0x3f7dff, d < 2 ? cl1(2 - d) + (1 - cl1(2 - d)) * 0.45f : g * g * 0.5f); }
                }
            } else if (i > 1228) {
                d = (y[4 * UI_W + i] - Y) / y[5 * UI_W + i];
                if (y[4 * UI_W + i] < 0) continue;
                if (d < 0.5f) over(p, ramp(F3, 3, cl1(((X - 1920) * -500 + (Y - 740) * 340) / (500 * 500 + 340 * 340))), cl1(0.5f - d));
                d = fab(d);
                if (d < 14) { float g = 1 - d / 14; over(p, 0x7a4dff, d < 2 ? cl1(2 - d) + (1 - cl1(2 - d)) * 0.45f : g * g * 0.5f); }
            }
        }
    glass(b, 96, 190, 690, 456);
    glass(b, 96, 670, 690, 264);
    glass(b, 810, 190, 1014, 744);
    for (int j = 0; j < UI_H; j++)
        for (int i = 0; i < UI_W; i++) {
            uint32_t o = 0xff000000u, h = (uint32_t)i * 73856093u ^ (uint32_t)j * 19349663u;
            h = (h ^ h >> 13) * 1274126177u;
            float dt = (float)(h >> 24) / 256; /* noise instead of steps of colour */
            for (int k = 0; k < 3; k++) { float q = b[j * UI_W + i][k] + dt; o |= (uint32_t)(q > 255 ? 255 : (int)q) << (16 - 8 * k); }
            px[j * UI_W + i] = o;
        }
    free(b);
    free(y);

    symbol(c, 'x', 1010, 92, 0.52f, 0.990f, -0.139f, 0x9cc8ff, 0.5f);
    symbol(c, 't', 1096, 84, 0.50f, 0.990f, 0.139f, 0xa58bff, 0.5f);
    symbol(c, 'o', 1180, 96, 0.48f, 1, 0, 0x8f8bff, 0.5f);
    symbol(c, 't', 48, 800, 0.50f, 0.978f, -0.208f, 0x5fa8ff, 0.6f);
    symbol(c, 'o', 46, 640, 0.42f, 1, 0, 0x5f9cff, 0.55f);
    symbol(c, 'x', 1872, 420, 0.44f, 0.985f, 0.174f, 0xa58bff, 0.55f);
    symbol(c, 'o', 1874, 560, 0.40f, 1, 0, 0x8f8bff, 0.5f);
    controller(c, 1742, 992, 0.84f, 1, 12);
    tile(c, 97, 53, 0.44f);
    {
        const float x = 222, w = type_width("PS4 ", INTER_700, 54, -1.2f);
        put(c, x, 99, "PS4", INTER_700, 54, -1.2f, 0xffffff);
        put_ramp(c, x + w, 99, "Download Manager", INTER_700, 54, -1.2f, x + w, type_width("Download Manager", INTER_700, 54, -1.2f));
    }
    minis(c, 582, 220, 0.867f);
}

/* the parts that only change now and then: with few downloads, the great controller in the empty place */
static void draw_frames(cv_t *c, int n, int have_ip, int qr)
{
    if (qr) fill_round(c, 132, 286, 262, 262, 18, 0xffffff, 255);
    if (n == 0) controller(c, 1317, 480, 2.1f, 0.85f, 24);
    else if (n < 3) controller(c, 1317, n == 1 ? 690 : 760, n == 1 ? 1.9f : 1.5f, 0.3f, 16);
    if (have_ip) for (int i = 0; i < 3; i++)
        for (int y = 0; y < 40; y++) for (int x = 0; x < 40; x++) blend(c, 418 + x, 395 + i * 58 + y, mix(0x2f9bff, 0x7a5cff, (x + y) * 255 / 78) & 0xffffff, (int)(cl1(0.5f - box_d(x + 0.5f, y + 0.5f, 40, 40, 20)) * 255));
}

static uint32_t state_col(int kind) { return kind == 3 ? 0xff9a9a : kind == 4 ? 0x6ee7b7 : kind == 2 ? 0xffd078 : PALE; }

/* a bar; big: with light around what is done, and a bright point at its end */
static void beam(cv_t *c, int x, int y, int w, int h, float f, int kind, int big)
{
    const int fw = (int)(w * cl1(f) + 0.5f), G = big ? 22 : 0;
    fill_round(c, x, y, w, h, h / 2.0f, 0x171b47, 255);
    if (fw < 1) return;
    const int z = fw < h ? h : fw;
    for (int j = -G; j < h + G; j++)
        for (int i = -G; i < z + G; i++) {
            float d = box_d(i + 0.5f, j + 0.5f, z, h, h / 2.0f);
            if (d >= 0.5f && d >= G) continue;
            uint32_t col = kind == 3 ? 0xf06a6a : kind == 4 ? 0x35dd94 : kind == 2 ? 0xffc14d : ramp(BEAM, 3, cl1((float)i / z));
            if (d < 0.5f) blend(c, x + i, y + j, col, (int)(cl1(0.5f - d) * 255));
            else { float g = 1 - d / G; blend(c, x + i, y + j, kind == 1 ? 0x3c6eff : col, (int)(g * g * 120)); }
        }
    if (big && kind == 1) for (int j = -30; j <= 30; j++) for (int i = -30; i <= 30; i++) {
        float d = rsq((float)(i * i + j * j)) / 30;
        if (d < 1) blend(c, x + z - 6 + i, y + h / 2 + j, d < 0.28f ? mix(0xffffff, 0x8fb4ff, (int)(d * 910)) & 0xffffff : 0x8fb4ff, (int)((d < 0.28f ? 1 - d * 1.43f : (1 - d) / 0.72f * 0.6f) * 255));
    }
}

static void add(char *o, size_t n, const char *t)
{
    size_t k = strlen(o);
    if (t[0] && k < n) snprintf(o + k, n - k, "%s%s", k ? "  ·  " : "", t);
}

static void left_text(char *o, size_t n, long long eta, int lang)
{
    char t[40];
    o[0] = 0;
    if (eta < 0) return;
    fmt_time(eta, t, sizeof(t), lang == 1);
    snprintf(o, n, lang == 1 ? "faltam %s" : lang == 2 ? "%s kaldı" : "%s left", t);
}

static void size_text(char *o, size_t n, long long done, long long size)
{
    char a[32], b[32];
    fmt_bytes((double)done, a, sizeof(a));
    fmt_bytes((double)size, b, sizeof(b));
    if (size > 0) snprintf(o, n, "%s / %s", a, b);
    else snprintf(o, n, "%s", a);
}

/* st: the state in words ("" while it runs); more: what else there is to say */
typedef struct { char name[200], st[160], speed[40], size[72], left[64], more[64]; double frac; int kind, no_pct; } row_t;

static int pill(cv_t *c, int xr, const char *t, const char *v, uint32_t dot, uint32_t col)
{
    const int tw = (int)type_width(t, INTER_400, 28, 0), vw = v[0] ? (int)type_width(v, INTER_600, 28, 0) + 20 : 0, w = tw + vw + 52 + (dot ? 28 : 0), x = xr - w, y = 66, h = 60;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float d = box_d(i + 0.5f, j + 0.5f, w, h, 30), in = cl1(0.5f - d);
            if (in <= 0) continue;
            blend(c, x + i, y + j, 0x0e1436, (int)(in * 217));
            blend(c, x + i, y + j, 0x6080f0, (int)(in * cl1(2.5f + d) * 115));
        }
    if (dot) circle(c, x + 34, y + 30, 8, 0, dot, 1, 10, 0.4f);
    put(c, x + 26 + (dot ? 28 : 0), y + 40, t, INTER_400, 28, 0, col);
    if (vw) put(c, xr - 26 - vw + 20, y + 40, v, INTER_600, 28, 0, 0x7cc0ff);
    return x;
}

static void draw_main_new(uint32_t *video, int pitch, const ui_state_t *s)
{
    static int skey[3];
    static row_t row[5];
    int n = 0;
    char buf[300], a[64], t[300], num[24];
    memset(row, 0, sizeof(row));

    /* what goes in the five lines */
    int rows = s->n_dl, room = 5 - (s->job_present ? 1 : 0) - (s->inst_present ? 1 : 0);
    if (rows > room) rows = room;
    for (int i = 0; i < rows; i++, n++) {
        const ui_dl_t *d = &s->dl[i];
        row_t *r = &row[n];
        snprintf(r->name, sizeof(r->name), "%s", d->name);
        r->frac = d->size > 0 ? (double)d->done / (double)d->size : 0;
        r->no_pct = d->size <= 0 && d->state != 4;
        if (d->speed > 0 && (d->state == 0 || d->state == 5)) { fmt_bytes(d->speed, a, sizeof(a)); snprintf(r->speed, sizeof(r->speed), "%.30s/s", a); }
        if (d->state != 4) size_text(r->size, sizeof(r->size), d->done, d->size);
        switch (d->state) {
        case 0: r->kind = 1; if (!r->speed[0]) snprintf(r->speed, sizeof(r->speed), "0 B/s"); if (d->size > 0) left_text(r->left, sizeof(r->left), d->eta, s->lang); break;
        case 1: snprintf(r->st, sizeof(r->st), "%s", TX(s, S_QUEUED)); break;
        case 2: r->kind = 2; snprintf(r->st, sizeof(r->st), "%s", TX(s, S_PAUSED)); break;
        case 3: r->kind = 3; r->size[0] = 0; snprintf(r->st, sizeof(r->st), d->err[0] ? "%s: %s" : "%s", TX(s, S_FAILED), d->err); break;
        case 4: r->kind = 4; r->frac = 1; snprintf(r->st, sizeof(r->st), "%s", TX(s, S_DONE)); if (d->size > 0) fmt_bytes((double)d->size, r->size, sizeof(r->size)); break;
        case 5: r->kind = 1; r->size[0] = 0; snprintf(r->st, sizeof(r->st), "%s", TX(s, S_TB_PREP)); left_text(r->left, sizeof(r->left), d->eta, s->lang); break;
        default: r->frac = 0; r->no_pct = 1; r->size[0] = 0; snprintf(r->st, sizeof(r->st), "%s", TX(s, S_TB_ADD)); break;
        }
    }
    if (s->inst_present) {
        row_t *r = &row[n++];
        r->frac = s->inst_state == 1 ? 1 : s->inst_pct / 100.0;
        r->kind = s->inst_state == 0 ? 1 : s->inst_state == 1 ? 4 : s->inst_state == 2 ? 3 : 2;
        snprintf(r->name, sizeof(r->name), "%s  %s", TX(s, s->inst_state == 3 ? S_PW_WAIT : s->inst_state == 2 ? S_JOBFAIL : s->inst_state == 1 ? S_INSTALLED : S_INSTALLING), s->inst_name);
        if (s->inst_state == 3) { r->no_pct = 1; snprintf(r->st, sizeof(r->st), "%s", TX(s, S_PW_HOW)); }
        else if (s->inst_state == 2) snprintf(r->st, sizeof(r->st), "0x%08X%s", s->inst_err, inst_why(s->inst_err, s->lang));
        else if (s->inst_state == 0) left_text(r->left, sizeof(r->left), s->inst_eta, s->lang);
        if (s->inst_queued > 0) snprintf(r->more, sizeof(r->more), TX(s, s->inst_state == 3 ? S_PW_MORE : S_INST_QUEUE), s->inst_queued);
    }
    if (s->job_present) {
        const char *op = !strcmp(s->job_op, "extract") ? TX(s, S_EXTRACT) : !strcmp(s->job_op, "copy") ? TX(s, S_COPY) : !strcmp(s->job_op, "move") ? TX(s, S_MOVE) : TX(s, S_DELETE);
        row_t *r = &row[n++];
        r->kind = s->job_state == 0 ? 1 : s->job_state == 1 ? 4 : s->job_state == 2 ? 3 : 2;
        if (s->job_state) op = TX(s, s->job_state == 1 ? S_JOBDONE : s->job_state == 2 ? S_JOBFAIL : S_JOBCANCEL);
        snprintf(r->name, sizeof(r->name), "%s  %s", op, s->job_cur);
        r->frac = s->job_total > 0 ? (double)s->job_done / (double)s->job_total : (s->job_state == 1 ? 1 : 0);
        if (s->job_total > 0 && strcmp(s->job_op, "delete")) {
            size_text(r->size, sizeof(r->size), s->job_done, s->job_total);
            if (s->job_state == 0) left_text(r->left, sizeof(r->left), s->job_eta, s->lang);
        }
    }
    static const int dm_text[] = { [DL_DIAG_NO_IP] = S_DM_NO_IP, [DL_DIAG_NO_GOLDHEN] = S_DM_NO_GOLDHEN, [DL_DIAG_SEND_FAILED] = S_DM_SEND, [DL_DIAG_NOT_STARTED] = S_DM_NOT_STARTED,
                                   [DL_DIAG_STOPPED] = S_DM_STOPPED, [DL_DIAG_LATE] = S_DM_LATE, [DL_DIAG_NO_ELF] = S_DM_NO_ELF };
    const char *warn = s->have_ip && s->dm > DL_DIAG_OK && s->dm < (int)(sizeof(dm_text) / sizeof(dm_text[0])) ? TX(s, dm_text[s->dm]) : NULL;

    /* the still part */
    const size_t bytes = (size_t)UI_W * UI_H * 4;
    if (ui_own != UI_THEME) { /* the first picture of this theme */
        ui_own = UI_THEME;
        if (!ui_base) ui_base = malloc(bytes);
        if (!ui_still && ui_base) ui_still = malloc(bytes);
        if (!ui_work) ui_work = malloc(bytes);
        if (ui_base) draw_back(ui_base);
        skey[0] = -1;
    }
    uint32_t *const base = ui_base, *const still = ui_still, *px = ui_work && pitch == UI_W ? ui_work : video;
    const int key[3] = { n < 3 ? n : 3, s->have_ip, 0 };
    if (pitch != UI_W) return; /* the console's and the PC's pictures are all UI_W wide */
    if (!still) {
        cv_t v = { px, UI_W };
        if (base) memcpy(px, base, bytes);
        else draw_back(px);
        draw_frames(&v, n, s->have_ip, s->have_ip);
    } else {
        if (memcmp(key, skey, sizeof(key))) {
            cv_t v = { still, UI_W };
            memcpy(still, base, bytes);
            draw_frames(&v, n, s->have_ip, s->have_ip);
            memcpy(skey, key, sizeof(key));
        }
        memcpy(px, still, bytes);
    }
    cv_t cv = { px, UI_W }, *c = &cv;

    /* the top */
    snprintf(buf, sizeof(buf), "v%s  ·  GPL-3.0", s->version);
    put(c, 224, 141, buf, INTER_400, 28, 0, MUTE);
    int x = pill(c, 1824, TX(s, s->have_ip ? S_ONLINE : S_OFFLINE), "", s->have_ip ? 0x35dd94 : 0xff6b6b, 0xffffff);
    if (s->pin[0]) pill(c, x - 34, TX(s, S_PIN), s->pin, 0, 0xffffff); /* no code is asked for by default */

    /* how to open the page */
    put(c, 132, 249, KX(s, K_OPEN), INTER_600, 32, 0, 0xffffff);
    if (s->have_ip) {
        static const int STEP[3] = { S_STEP1, S_STEP2, S_STEP3 };
        uint8_t m[QR_MAX * QR_MAX];
        char url[96];
        snprintf(url, sizeof(url), "http://%s:%d", s->ip, s->port);
        int q = qr_make(url, m), unit = q ? 232 / q : 0, off = (262 - unit * q) / 2;
        for (int j = 0; j < q; j++) for (int i = 0; i < q; i++) if (m[j * q + i]) rect(c, 132 + off + i * unit, 286 + off + j * unit, unit, unit, 0x0b1222);
        put(c, 418, 312, TX(s, S_ADDR), INTER_400, 28, 0, MUTE);
        int z = 33;
        while (z > 28 && type_width(url + 7, INTER_600, z, 0) > 340) z--;
        put(c, 418, 358, url + 7, INTER_600, z, 0, SKY);
        for (int i = 0; i < 3; i++) {
            const char *w = TX(s, STEP[i]);
            snprintf(num, sizeof(num), "%d", i + 1);
            put_mid(c, 438, 425 + i * 58, num, INTER_600, 28, 0, 0xffffff);
            put(c, 470, 425 + i * 58, type_fit(w + 3, INTER_400, 28, 0, 296, t, sizeof(t)), INTER_400, 28, 0, 0xffffff); /* the text has its number: "1  " */
        }
        put(c, 132, 601, TX(s, S_SCAN), INTER_400, 28, 0, MUTE);
    } else put_mid(c, 441, 440, type_fit(TX(s, S_NOIP), INTER_400, 28, 0, 626, t, sizeof(t)), INTER_400, 28, 0, 0xffd078);

    /* the network */
    put(c, 132, 729, KX(s, K_NET), INTER_600, 32, 0, 0xffffff);
    if (s->link >= 0) {
        if (s->link == 1 && s->ssid[0]) snprintf(buf, sizeof(buf), "Wi-Fi · %.32s", s->ssid);
        else snprintf(buf, sizeof(buf), "%s", s->link == 1 ? "Wi-Fi" : KX(s, K_CABLE));
        put_right(c, 750, 727, type_fit(buf, INTER_400, 28, 0, 440, t, sizeof(t)), INTER_400, 28, 0, SKY);
    }
    if (s->disk_total > 0) {
        const double used = (double)(s->disk_total - s->disk_free) / (double)s->disk_total;
        snprintf(buf, sizeof(buf), "%.1f / %.1f GB", (double)(s->disk_total - s->disk_free) / 1e9, (double)s->disk_total / 1e9); /* decimal GB, as the PS4 storage screen */
        for (char *q = buf; s->lang && *q; q++) if (*q == '.') *q = ',';
        put(c, 132, 783, TX(s, S_DISK), INTER_400, 28, 0, MUTE);
        put_right(c, 750, 783, buf, INTER_400, 28, 0, used > 0.9 ? 0xffd078 : 0xffffff);
        beam(c, 132, 896, 618, 12, (float)used, used > 0.9 ? 2 : 1, 0);
    } else {
        snprintf(buf, sizeof(buf), "%d", s->port);
        put(c, 132, 783, TX(s, S_PORT), INTER_400, 28, 0, MUTE);
        put_right(c, 750, 783, buf, INTER_400, 28, 0, 0xffffff);
    }
    snprintf(buf, sizeof(buf), "%d / %d", s->active_dl, s->total_dl);
    put(c, 132, 826, TX(s, S_ACTIVE), INTER_400, 28, 0, MUTE);
    put_right(c, 750, 826, buf, INTER_400, 28, 0, 0xffffff);
    fmt_bytes(s->total_speed, a, sizeof(a));
    if (s->total_speed > 1) snprintf(buf, sizeof(buf), "%s/s · %.0f Mbps", a, s->total_speed * 8 / 1e6);
    else snprintf(buf, sizeof(buf), "%s/s", a);
    put(c, 132, 869, TX(s, S_SPEED), INTER_400, 28, 0, MUTE);
    put_right(c, 750, 869, buf, INTER_400, 28, 0, s->total_speed > 1 ? SKY : 0xffffff);

    /* the downloads */
    x = (int)put(c, 846, 249, KX(s, K_DOWN), INTER_600, 32, 0, 0xffffff) + 16;
    if (s->total_dl > 0) {
        snprintf(num, sizeof(num), "%d", s->total_dl);
        const int w = (int)type_width(num, INTER_600, 28, 0) + 32;
        fill_round(c, x, 218, w, 42, 21, 0x5f7dff, 71);
        put(c, x + 16, 249, num, INTER_600, 28, 0, 0xc9d6ff);
    }
    if (s->total_dl > rows && s->n_dl > 0) {
        snprintf(buf, sizeof(buf), TX(s, S_MORE), s->total_dl - rows);
        put_right(c, 1784, 249, buf, INTER_400, 28, 0, MUTE);
    }
    if (n == 0) {
        put_mid(c, 1317, 712, TX(s, S_NONE), INTER_600, 50, -1, 0xffffff);
        put_mid(c, 1317, 772, TX(s, S_NONE2), INTER_400, 30, 0, PALE);
    } else {
        int hero = 0;
        for (int i = n - 1; i >= 0; i--) if (row[i].kind == 1) hero = i; /* the first that runs, or the first */
        const row_t *r = &row[hero];
        float edge = 1784;
        if (!r->no_pct) {
            snprintf(num, sizeof(num), "%d", r->frac >= 1 ? 100 : r->frac > 0.99 ? 99 : (int)(r->frac * 100 + 0.5));
            const float w = type_width(num, INTER_700, 112, -4), p = type_width("%", INTER_700, 52, 0);
            edge = 1784 - w - p;
            put_ramp(c, edge, 365, num, INTER_700, 112, -4, edge, w + p);
            put_ramp(c, edge + w, 365, "%", INTER_700, 52, 0, edge, w + p);
            edge -= 30;
        }
        put(c, 850, 321, type_fit(r->name, INTER_600, 36, 0, edge - 850, t, sizeof(t)), INTER_600, 36, 0, 0xffffff);
        buf[0] = 0;
        add(buf, sizeof(buf), r->st);
        add(buf, sizeof(buf), r->speed);
        add(buf, sizeof(buf), r->left);
        put(c, 850, 372, type_fit(buf, INTER_400, 30, 0, edge - 850, t, sizeof(t)), INTER_400, 30, 0, state_col(r->kind));
        beam(c, 850, 404, 934, 20, r->no_pct ? 0 : (float)r->frac, r->kind, 1);
        buf[0] = 0;
        add(buf, sizeof(buf), r->size);
        add(buf, sizeof(buf), r->more);
        put(c, 850, 463, buf, INTER_400, 28, 0, MUTE);
        for (int i = 0, y = 523; i < n; i++) {
            r = &row[i];
            if (i == hero) continue;
            edge = 1784;
            if (r->kind == 4 || !r->no_pct) {
                if (r->kind == 4) snprintf(num, sizeof(num), "✓");
                else snprintf(num, sizeof(num), "%.1f%%", r->frac * 100);
                put_right(c, 1784, y, num, INTER_400, 28, 0, r->kind == 4 ? 0x6ee7b7 : 0xb7c4f4);
                edge -= type_width(num, INTER_400, 28, 0) + 24;
            }
            put(c, 850, y, type_fit(r->name, INTER_600, 28, 0, edge - 850, t, sizeof(t)), INTER_600, 28, 0, 0xffffff);
            beam(c, 850, y + 16, 934, 12, r->no_pct ? 0 : (float)r->frac, r->kind, 0);
            buf[0] = 0;
            add(buf, sizeof(buf), r->st);
            add(buf, sizeof(buf), r->speed);
            add(buf, sizeof(buf), r->size);
            add(buf, sizeof(buf), r->left);
            add(buf, sizeof(buf), r->more);
            put(c, 850, y + 61, type_fit(buf, INTER_400, 28, 0, 934, t, sizeof(t)), INTER_400, 28, 0, r->kind == 1 ? 0x9fb0e6 : state_col(r->kind));
            y += 106;
        }
    }

    /* the last lines */
    fmt_time(s->uptime_s, a, sizeof(a), s->lang == 1);
    snprintf(buf, sizeof(buf), "%s %s", TX(s, S_UP), a);
    put_right(c, 1640, s->apoio ? 985 : 1004, buf, INTER_400, 28, 0, MUTE);
    if (s->apoio) ap_hint_at(c, s, 1640 - ap_hint_w(s, INTER_400), 1024, INTER_400, 0xc9d2f5);
    const float up_w = type_width(buf, INTER_400, 28, 0), ap_w = s->apoio ? ap_hint_w(s, INTER_400) : 0, free_w = 1640 - (up_w > ap_w ? up_w : ap_w) - 30 - 96;
    put(c, 96, 985, TX(s, S_REST), INTER_400, 28, 0, 0xffd078);
    put(c, 96, 1023, type_fit(warn ? warn : TX(s, S_FOOT), warn ? INTER_600 : INTER_400, 28, 0, free_w, t, sizeof(t)), warn ? INTER_600 : INTER_400, 28, 0, warn ? 0xff9a9a : MUTE);
    if (px != video) memcpy(video, px, bytes);
}
