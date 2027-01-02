/* The TV in the page's glass look (web/tema-vidro.css). Included by ui.c for UI_THEME 1.
 * The waves are drawn once; the glass shows them blurred. The still part (glass, frames) is kept, each picture copies it and
 * adds texts, numbers and the liquid. Composed in normal memory and copied to the video at the end. */
#include <xmmintrin.h>
enum { N_TITLE, N_FOOT, N_NET };
static const str_t N[] = {
    [N_TITLE] = { "Downloads", "Downloads", "İndirmeler" },
    [N_FOOT] = { "O botão PS volta ao menu: o app continua trabalhando.", "The PS button opens the menu: the app keeps working.", "PS düğmesi menüye döner: uygulama çalışmaya devam eder." },
    [N_NET] = { "Rede", "Network", "Ağ" },
};
#define NX(s, id) ((s)->lang == 1 ? N[id].pt : (s)->lang == 2 ? N[id].tr : N[id].en)

static inline float rsq(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
static inline float fab(float v) { return v < 0 ? -v : v; }
static inline float cl1(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* the end of an arc: angle = frac of a turn, from the top, clockwise */
static void arc_end(float frac, float *x, float *y)
{
    float a = frac * 6.2831853f;
    if (a > 3.1415927f) a -= 6.2831853f;
    float q = a * a;
    *x = a * (1 - q / 6 * (1 - q / 20 * (1 - q / 42 * (1 - q / 72 * (1 - q / 110)))));
    *y = -(1 - q / 2 * (1 - q / 12 * (1 - q / 30 * (1 - q / 56 * (1 - q / 90 * (1 - q / 132))))));
}

/* A glowing ring with round ends, over its dim track: the app's icon, showing the progress */
static void ring(cv_t *c, int cx, int cy, float R, float th, float frac, uint32_t a, uint32_t b)
{
    const float G = 11, h = th / 2;
    frac = cl1(frac);
    float ex, ey;
    arc_end(frac, &ex, &ey);
    float lo = R - h - G, hi = R + h + G;
    int m = (int)hi + 1;
    for (int j = -m; j <= m; j++)
        for (int i = -m; i <= m; i++) {
            float x = i + 0.5f, y = j + 0.5f, r2 = x * x + y * y;
            if (r2 > hi * hi || r2 < lo * lo) continue;
            float r = rsq(r2), band = fab(r - R) - h, tr = cl1(0.5f - band);
            if (tr > 0) blend(c, cx + i, cy + j, 0xffffff, (int)(tr * 56));
            if (frac <= 0) continue;
            int in;
            if (frac >= 1) in = 1;
            else if (frac <= 0.5f) in = x >= 0 && x * ey - y * ex >= 0;
            else in = !(x < 0 && x * ey - y * ex < 0);
            float d = band;
            if (!in) {
                float ux = x, uy = y + R, vx = x - ex * R, vy = y - ey * R, p = ux * ux + uy * uy, q = vx * vx + vy * vy;
                d = rsq(p < q ? p : q) - h;
            }
            if (d > G) continue;
            uint32_t col = mix(a, b, (int)(255 * cl1((x - y) / (2.6f * R) + 0.5f))) & 0xffffff;
            if (d > 0.5f) {
                float g = 1 - d / G;
                blend(c, cx + i, cy + j, col, (int)(g * g * 50));
            } else {
                blend(c, cx + i, cy + j, col, (int)(cl1(0.5f - d) * 255));
            }
        }
}

/* the background again, small and blurred: what is seen through the glass */
#define MW (UI_W / 8)
#define MH (UI_H / 8)
static float mini[MH][MW][3];

static void blur_make(const uint32_t *px)
{
    static float t[MW > MH ? MW : MH][3];
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) {
            uint32_t p = px[(y * 8 + 4) * UI_W + x * 8 + 4];
            mini[y][x][0] = p >> 16 & 255;
            mini[y][x][1] = p >> 8 & 255;
            mini[y][x][2] = p & 255;
        }
    for (int pass = 0; pass < 4; pass++) {
        int across = !(pass & 1), n = across ? MW : MH, m = across ? MH : MW;
        for (int l = 0; l < m; l++) {
            for (int i = 0; i < n; i++)
                for (int k = 0; k < 3; k++) {
                    float v = 0;
                    for (int q = i - 4; q <= i + 4; q++) {
                        int z = q < 0 ? 0 : q >= n ? n - 1 : q;
                        v += across ? mini[l][z][k] : mini[z][l][k];
                    }
                    t[i][k] = v / 9;
                }
            for (int i = 0; i < n; i++)
                for (int k = 0; k < 3; k++) { if (across) mini[l][i][k] = t[i][k]; else mini[i][l][k] = t[i][k]; }
        }
    }
}

static uint32_t blur_at(int x, int y)
{
    float fx = (x + 0.5f) / 8 - 0.5f, fy = (y + 0.5f) / 8 - 0.5f;
    fx = fx < 0 ? 0 : fx > MW - 1.01f ? MW - 1.01f : fx;
    fy = fy < 0 ? 0 : fy > MH - 1.01f ? MH - 1.01f : fy;
    int ix = (int)fx, iy = (int)fy;
    float tx = fx - ix, ty = fy - iy;
    uint32_t o = 0;
    for (int k = 0; k < 3; k++) {
        float v = (mini[iy][ix][k] * (1 - tx) + mini[iy][ix + 1][k] * tx) * (1 - ty) + (mini[iy + 1][ix][k] * (1 - tx) + mini[iy + 1][ix + 1][k] * tx) * ty;
        o = o << 8 | (uint32_t)(v + 0.5f);
    }
    return o;
}

static inline float box_d(float x, float y, float w, float h, float r)
{
    float qx = fab(x - w / 2) - (w / 2 - r), qy = fab(y - h / 2) - (h / 2 - r);
    if (qx > 0 && qy > 0) return rsq(qx * qx + qy * qy) - r;
    return (qx > qy ? qx : qy) - r;
}

/* A block: glass (the blurred waves, a light across it, a lit edge) or solid cream; its shadow falls below.
 * tint: colour put on the glass, 0 = none */
static void glass(cv_t *c, int x, int y, int w, int h, int r, int cream, uint32_t tint)
{
    const int G = 26;
    for (int j = -G; j < h + G + 10; j++)
        for (int i = -G; i < w + G; i++) {
            float d = box_d(i + 0.5f, j + 0.5f, w, h, r);
            if (d > -1) {
                float e = 1 - (box_d(i + 0.5f, j + 0.5f - 10, w, h, r) + 6) / (G + 6);
                if (e > 0) blend(c, x + i, y + j, 0x050e22, (int)((e > 1 ? 1 : e) * (e > 1 ? 1 : e) * 84));
            }
            if (d > 1) continue;
            float in = cl1(0.5f - d), u = (float)(i + j) / (w + h);
            if (cream) {
                blend(c, x + i, y + j, mix(0xfffefa, 0xefeada, (int)(255 * cl1((float)j / h))) & 0xffffff, (int)(in * 255));
                continue;
            }
            uint32_t col = blur_at(x + i, y + j);
            if (tint) col = mix(col, tint, 96) & 0xffffff;
            float k = u < 0.4f ? 0.23f - 0.36f * u : u < 0.65f ? 0.086f : 0.086f + 0.2f * (u - 0.65f);
            blend(c, x + i, y + j, mix(col, 0xffffff, (int)(k * 255)) & 0xffffff, (int)(in * 255));
            float e = 1.5f - fab(d + 1.1f);
            if (e > 0) { float q = fab(u - 0.52f) * 2; blend(c, x + i, y + j, 0xffffff, (int)(cl1(e) * (36 + 170 * cl1(q * q)))); }
        }
}

/* Tall thin numbers, like a lock screen clock: each digit is strokes (lines and quarter circles), smooth at any size */
typedef struct { float x1, y1, x2, y2; int q; } stroke_t; /* q: 0 = line; else circle centre x1,y1 radius x2, quarters 1 TL 2 TR 4 BR 8 BL */
static int strokes(char ch, float W, float H, stroke_t *o)
{
    const float r = W / 2, M = H * 0.48f, A = H * 0.42f, B = H * 0.58f;
    int n = 0;
#define L(a, b, c, d) o[n++] = (stroke_t){ a, b, c, d, 0 }
#define Q(cx, cy, m) o[n++] = (stroke_t){ cx, cy, r, 0, m }
    switch (ch) {
    case '0': Q(r, r, 3); Q(r, H - r, 12); L(0, r, 0, H - r); L(W, r, W, H - r); break;
    case '1': L(W * 0.5f, 0, W * 0.5f, H); L(W * 0.5f, 0, 0, H * 0.15f); break;
    case '2': Q(r, r, 3); L(0, r, 0, r * 1.2f); L(W, r, W, H * 0.3f); L(W, H * 0.3f, 0, H); L(0, H, W, H); break;
    case '3': Q(r, r, 3); L(0, r, 0, r * 1.1f); L(W, r, W, M - r); Q(r, M - r, 4); L(r, M, r * 0.7f, M); Q(r, M + r, 2); L(W, M + r, W, H - r); Q(r, H - r, 12); L(0, H - r, 0, H - r * 1.1f); break;
    case '4': L(W * 0.76f, 0, W * 0.76f, H); L(W * 0.76f, 0, 0, H * 0.7f); L(0, H * 0.7f, W * 1.02f, H * 0.7f); break;
    case '5': L(W * 0.94f, 0, W * 0.05f, 0); L(W * 0.05f, 0, 0, A + r); Q(r, A + r, 3); L(W, A + r, W, H - r); Q(r, H - r, 12); L(0, H - r, 0, H - r * 1.1f); break;
    case '6': Q(r, r, 3); L(W, r, W, r * 1.1f); L(0, r, 0, H - r); Q(r, H - r, 12); L(W, A + r, W, H - r); Q(r, A + r, 3); break;
    case '7': L(0, 0, W, 0); L(W, 0, W * 0.28f, H); break;
    case '8': Q(r, r, 3); L(0, r, 0, M - r); L(W, r, W, M - r); Q(r, M - r, 12); Q(r, M + r, 3); L(0, M + r, 0, H - r); L(W, M + r, W, H - r); Q(r, H - r, 12); break;
    case '9': Q(r, r, 3); L(0, r, 0, B - r); Q(r, B - r, 12); L(W, r, W, H - r); Q(r, H - r, 12); L(0, H - r, 0, H - r * 1.1f); break;
    case '.': L(0, H, 0, H); break;
    case ':': L(0, H * 0.3f, 0, H * 0.3f); L(0, H * 0.74f, 0, H * 0.74f); break;
    case 'h': L(0, H * 0.2f, 0, H); Q(r, H * 0.5f + r, 3); L(W, H * 0.5f + r, W, H); break;
    case '-': L(0, H * 0.55f, W, H * 0.55f); break;
    default: break;
    }
#undef L
#undef Q
    return n;
}

static float tall_w(char ch, float W) { return ch == '1' ? W * 0.5f : ch == '.' || ch == ':' ? 0 : W; }

static int tall_len(const char *s, int H)
{
    float W = H * 0.36f, gap = H * 0.17f, x = 0;
    for (; *s; s++) x += tall_w(*s, W) + (s[1] ? gap : 0);
    return (int)x;
}

/* returns the width; x, y = the box of the strokes' middle lines */
static int tall(cv_t *c, int x, int y, const char *s, int H, float th, uint32_t col)
{
    float W = H * 0.36f, gap = H * 0.17f, px = 0, h = th / 2;
    for (; *s; s++) {
        stroke_t st[12];
        int n = strokes(*s, W, H, st), m = (int)h + 2;
        float dot = *s == '.' || *s == ':' ? 0.35f * th : 0;
        int x0 = (int)px, gw = (int)tall_w(*s, W);
        for (int j = -m; j <= H + m; j++)
            for (int i = -m; i <= gw + m + 1; i++) {
                float X = x0 + i + 0.5f - px, Y = j + 0.5f, best = 1e9f;
                for (int k = 0; k < n; k++) {
                    const stroke_t *t = &st[k];
                    float d;
                    if (!t->q) {
                        float ax = t->x2 - t->x1, ay = t->y2 - t->y1, bx = X - t->x1, by = Y - t->y1, l = ax * ax + ay * ay, f = l > 0 ? cl1((ax * bx + ay * by) / l) : 0;
                        bx -= ax * f;
                        by -= ay * f;
                        d = bx * bx + by * by;
                        if (d >= best) continue;
                    } else {
                        float bx = X - t->x1, by = Y - t->y1;
                        int q = by < 0 ? (bx < 0 ? 1 : 2) : (bx < 0 ? 8 : 4);
                        if (!(t->q & q)) continue;
                        d = rsq(bx * bx + by * by) - t->x2;
                        d *= d;
                        if (d >= best) continue;
                    }
                    best = d;
                }
                if (best > (h + dot + 1) * (h + dot + 1)) continue;
                float a = cl1(h + dot + 0.5f - rsq(best));
                if (a > 0) blend(c, x + x0 + i, y + j, col, (int)(a * 255));
            }
        px += tall_w(*s, W) + (s[1] ? gap : 0);
    }
    return (int)px;
}

/* the app's new icon: an arrow into a tray, on glass */
static void icon_arrow(cv_t *c, int cx, int cy, float k, uint32_t col)
{
    static const float P[4][4] = { { 0, -23, 0, 17 }, { -16, 1, 0, 17 }, { 16, 1, 0, 17 }, { -20, 31, 20, 31 } };
    float h = 4.3f * k;
    int m = (int)(38 * k);
    for (int j = -m; j <= m; j++)
        for (int i = -m; i <= m; i++) {
            float best = 1e9f;
            for (int q = 0; q < 4; q++) {
                float ax = (P[q][2] - P[q][0]) * k, ay = (P[q][3] - P[q][1]) * k, bx = i + 0.5f - P[q][0] * k, by = j + 0.5f - P[q][1] * k, f = cl1((ax * bx + ay * by) / (ax * ax + ay * ay));
                bx -= ax * f;
                by -= ay * f;
                float d = bx * bx + by * by;
                if (d < best) best = d;
            }
            float a = cl1(h + 0.5f - rsq(best));
            if (a > 0) blend(c, cx + i, cy + j, col, (int)(a * 255));
        }
}

/* Text at any size with smooth edges (the font's own pixels showed when doubled), from colour a to b */
static int big_text(cv_t *c, int x, int y, const char *s, int sc, uint32_t a, uint32_t b)
{
    int n = text_cols(s), k = 0, W = FONT_W * sc, H = FONT_H * sc;
    float inv = 1.0f / sc;
    while (*s) {
        const unsigned char *px = font_px[glyph_of(next_cp(&s))];
        for (int j = 0; j < H; j++) {
            float fy = (j + 0.5f) * inv - 0.5f;
            int iy = fy < 0 ? -1 : (int)fy;
            float ty = fy - iy;
            for (int i = 0; i < W; i++) {
                float fx = (i + 0.5f) * inv - 0.5f;
                int ix = fx < 0 ? -1 : (int)fx;
                float tx = fx - ix;
#define PX(u, v) ((u) < 0 || (v) < 0 || (u) >= FONT_W || (v) >= FONT_H ? 0 : px[(v) * FONT_W + (u)])
                int p00 = PX(ix, iy), p10 = PX(ix + 1, iy), p01 = PX(ix, iy + 1), p11 = PX(ix + 1, iy + 1);
#undef PX
                if (!(p00 | p10 | p01 | p11)) continue;
                float v = (p00 * (1 - tx) + p10 * tx) * (1 - ty) + (p01 * (1 - tx) + p11 * tx) * ty;
                v = (v - 118) * sc * 0.9f + 128;
                if (v <= 0) continue;
                blend(c, x + k * W + i, y + j, mix(a, b, (k * W + i) * 255 / (n * W)) & 0xffffff, v > 255 ? 255 : (int)v);
            }
        }
        k++;
    }
    return n * W;
}

/* the speed of the last minute, two seconds a bar */
static void graph(cv_t *c, int x, int y, int w, int h, const float *v)
{
    enum { NB = UI_HIST / 2 };
    float top = 1;
    for (int i = 0; i < UI_HIST; i++) if (v[i] > top) top = v[i];
    int step = w / NB, bw = step > 9 ? step - 5 : step - 3;
    x += w - step * NB;
    for (int i = 0; i < NB; i++) {
        int bh = (int)((v[i * 2] + v[i * 2 + 1]) / 2 / top * h);
        if (bh < 3) bh = 3;
        for (int j = 0; j < bh; j++)
            for (int k = 0; k < bw; k++) {
                float d = j < bw / 2 ? box_d(k + 0.5f, j + 0.5f, bw, bh + bw, bw / 2.0f) : -1;
                blend(c, x + i * step + k, y + h - bh + j, i == NB - 1 ? 0xf7f4ea : mix(0xffffff, 0xb5d2ff, j * 255 / h) & 0xffffff, (int)(cl1(0.5f - d) * (i == NB - 1 ? 255 : 245 - 130 * j / h)));
            }
    }
    rect(c, x, y + h + 1, step * NB - 4, 1, 0x9db4d8);
}

/* 0 waiting, 1 running, 2 paused/asks, 3 failed, 4 done: the liquid's colour */
static const uint32_t LIQ[] = { 0x76a8f0, 0x7fb0f6, 0xecbe6e, 0xf0786c, 0x70cea0 };
#define ROW_X 640
#define ROW_W 1200
#define ROW_Y 322
#define ROW_H 120
#define ROW_STEP 134

/* the row fills up with it, its edge a small wave that moves a bit at each picture */
static void liquid(cv_t *c, int x, int y, int w, int h, int r, double frac, uint32_t col, float phase)
{
    float fw = (float)(w * (frac < 0 ? 0 : frac > 1 ? 1 : frac));
    if (fw < 1) return;
    for (int j = 1; j < h - 1; j++) {
        float sx, sy, p = j / 60.0f + phase, e = fw;
        p -= (int)p;
        arc_end(p, &sx, &sy);
        if (frac < 1) e += sx * 6;
        int end = (int)e + 1;
        if (end > w - 1) end = w - 1;
        for (int i = 1; i < end; i++) {
            float a = 46 + 112.0f * i / fw, cov = cl1(e - i);
            if ((i < r || i >= w - r) && (j < r || j >= h - r)) cov *= cl1(-0.5f - box_d(i + 0.5f, j + 0.5f, w, h, r));
            if (cov > 0) blend(c, x + i, y + j, col, (int)((a > 158 ? 158 : a) * cov));
            if (frac < 1 && cov > 0 && i > e - 3) blend(c, x + i, y + j, 0xffffff, (int)(110 * cov));
        }
    }
}

static float wave(float x, float period, float phase, float amp, float y0)
{
    float a, b, p = x / period + phase;
    p -= (int)p;
    arc_end(p, &a, &b);
    return y0 + a * amp;
}

/* the waves behind it all (also behind the intro: assets/intro-src/vidro.html) */
static void draw_back(uint32_t *px)
{
    static const float dith[4] = { 0.1f, 0.6f, 0.85f, 0.35f }; /* no bands in the dark gradients */
    for (int x = 0; x < UI_W; x++) {
        float e[4] = { wave(x, 1500, 0.52f, 120, 470), wave(x, 1700, 0.40f, 90, 690), wave(x, 1650, 0.05f, 95, 830), wave(x, 1900, 0.95f, 70, 1010) };
        for (int y = 0; y < UI_H; y++) {
            float v = (float)y / UI_H, o[3] = { 27 - 14 * v, 55 - 24 * v, 97 - 36 * v };
            float dx = (x - 1560) / 1150.0f, dy = (y + 80) / 760.0f, d = 1 - dx * dx - dy * dy;
            if (d > 0) { o[0] += 42 * d; o[1] += 52 * d; o[2] += 66 * d; }
            for (int k = 0; k < 4; k += 2) {
                float t = y - e[k], b = e[k + 1] - y;
                if (t > 0 && b > 0) { float g = 0.32f + 0.5f * (k ? (float)x / UI_W : 1 - (float)x / UI_W); o[0] += 26 * g; o[1] += 46 * g; o[2] += 84 * g; }
                for (int q = 0; q < 2; q++) {
                    float z = fab(q ? b : t), l = z < 1.6f ? 1 : z < 14 ? (1 - z / 14) * (1 - z / 14) * 0.3f : 0;
                    l *= q ? 46 : 84;
                    o[0] += l; o[1] += l * 1.05f; o[2] += l * 1.1f;
                }
            }
            float dt = dith[(x & 1) | (y & 1) << 1];
            int r = (int)(o[0] + dt), g = (int)(o[1] + dt), b = (int)(o[2] + dt);
            px[y * UI_W + x] = 0xff000000u | (uint32_t)(r > 255 ? 255 : r) << 16 | (uint32_t)(g > 255 ? 255 : g) << 8 | (uint32_t)(b > 255 ? 255 : b);
        }
    }
}

/* the waves and the blocks that are always there: once */
static void draw_base(uint32_t *px)
{
    draw_back(px);
    blur_make(px);
    cv_t cv = { px, UI_W }, *c = &cv;
    glass(c, 80, 40, 88, 88, 24, 0, 0);
    icon_arrow(c, 124, 80, 0.86f, 0xf9f6ee);
    glass(c, 80, 592, 520, 170, 28, 0, 0);
    glass(c, ROW_X, 112, 690, 192, 28, 0, 0);
    glass(c, 1348, 112, 226, 192, 28, 0, 0);
    glass(c, 1592, 112, 248, 192, 28, 1, 0);
}

/* the blocks of what is there now: when one appears, goes or changes its state */
static void draw_frames(uint32_t *px, const int *kind, int n, int have_ip, int warn, int disk)
{
    cv_t cv = { px, UI_W }, *c = &cv;
    if (disk) glass(c, 80, 780, 520, 206, 28, 0, 0);
    glass(c, 80, 152, 520, 304, 28, have_ip, have_ip ? 0 : 0x7a2c36);
    if (have_ip) glass(c, 80, 474, 520, 100, 28, 0, 0);
    if (warn) glass(c, ROW_X, 998, ROW_W, 54, 24, 0, 0xa03a40);
    for (int i = 0; i < n; i++) glass(c, ROW_X, ROW_Y + i * ROW_STEP, ROW_W, ROW_H, 26, 0, kind[i] == 3 ? 0x7a2c36 : 0);
}

typedef struct { const char *name, *sub, *right; double frac; int kind, no_pct; } row_t;

static void draw_row(cv_t *c, int y, const row_t *r, float phase)
{
    char p[16];
    int xr = ROW_X + ROW_W - 30, tw = 0;
    liquid(c, ROW_X, y, ROW_W, ROW_H, 26, r->frac, LIQ[r->kind], phase);
    if (!r->no_pct) {
        snprintf(p, sizeof(p), "%d", (int)(r->frac * 100));
        tw = tall_len(p, 62) + 26;
        text(c, xr - 16, y + 62, "%", 1, C_TEXT, 0);
        tall(c, xr - tw, y + 28, p, 62, 4.6f, C_TEXT);
    }
    int x = ROW_X + 30, end = xr - (tw ? 136 : 0), rw = text_cols(r->right) * FONT_W;
    text(c, x, y + 20, r->name, 1, C_TEXT, end - x - (rw ? rw + 24 : 0));
    if (rw) text_right(c, end, y + 20, r->right, 1, C_TEXT);
    text(c, x, y + 66, r->sub, 1, r->kind == 2 ? 0xfff0d2 : r->kind == 3 ? 0xffe0da : r->kind == 4 ? 0xe2ffee : 0xe4ecf8, end - x);
}

/* text in a narrow column, broken at the spaces; returns the y after it */
static int wrapped(cv_t *c, int x, int y, int w, const char *s, uint32_t col)
{
    char l[128];
    int cols = w / FONT_W;
    l[0] = 0;
    while (*s) {
        const char *e = s;
        char t[128];
        while (*e && *e != ' ') e++;
        snprintf(t, sizeof(t), "%s%s%.*s", l, l[0] ? " " : "", (int)(e - s > 60 ? 60 : e - s), s);
        if (l[0] && text_cols(t) > cols) {
            text(c, x, y, l, 1, col, w);
            y += 36;
            snprintf(l, sizeof(l), "%.*s", (int)(e - s > 60 ? 60 : e - s), s);
        } else {
            memcpy(l, t, sizeof(l));
        }
        s = *e ? e + 1 : e;
    }
    text(c, x, y, l, 1, col, w);
    return y + 36;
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

static void rail_row(cv_t *c, int y, const char *label, const char *val, uint32_t col)
{
    const int x = 106, xr = 574;
    int used = text(c, x, y, label, 1, C_DIM, 0) + 2 * FONT_W, room = xr - x - used;
    if (text_cols(val) * FONT_W <= room) text_right(c, xr, y, val, 1, col);
    else text(c, x + used, y, val, 1, col, room);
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
        if (ui_base) draw_base(ui_base);
        skey[0] = -1;
    }
    uint32_t *const base = ui_base, *const still = ui_still, *const work = ui_work;
    uint32_t *px = work && pitch == UI_W ? work : video;
    int key[8] = { n, s->have_ip, (warn != NULL) | (s->disk_total > 0) << 1, 0, 0, 0, 0, 0 };
    for (int i = 0; i < n; i++) key[3 + i] = kind[i] = row[i].kind;
    if (!still || pitch != UI_W) {
        if (pitch == UI_W && base) memcpy(px, base, bytes);
        else if (pitch == UI_W) draw_base(px);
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

    /* all that runs, together */
    double done = 0, size = 0;
    long long eta = -1;
    for (int i = 0; i < s->n_dl; i++)
        if (s->dl[i].state == 0 && s->dl[i].size > 0) {
            done += (double)s->dl[i].done;
            size += (double)s->dl[i].size;
            if (s->dl[i].eta > eta) eta = s->dl[i].eta;
        }

    /* the rail: the name, the QR code and the page's code, the address, the console, the disk */
    big_text(c, 190, 34, "PS4 Download", 2, 0xffffff, 0xffffff);
    int nx = 190 + big_text(c, 190, 80, "Manager", 2, 0xffffff, 0xffffff);
    snprintf(buf, sizeof(buf), "v%s", s->version);
    text(c, nx + 18, 98, buf, 1, C_DIM, 170);
    if (s->have_ip) {
        char url[96];
        snprintf(url, sizeof(url), "http://%s:%d", s->ip, s->port);
        draw_qr(c, s->pin[0] ? 96 : 204, 168, 272, url); /* no code: in the middle of its card */
        text(c, 106, 488, TX(s, S_SCAN), 1, C_DIM, 480);
        text(c, 106, 526, url, 1, C_TEXT, 480);
        if (s->pin[0]) {
            int py = wrapped(c, 388, 190, 200, TX(s, S_PIN), 0x3b5176);
            tall(c, 392, py + 40, s->pin, 88, 5.6f, 0x14294b);
        }
    } else {
        big_text(c, 106, 180, TX(s, S_OFFLINE), 2, 0xffffff, 0xffffff);
        if (s->pin[0]) { text(c, 106, 280, TX(s, S_PIN), 1, C_DIM, 480); tall(c, 110, 336, s->pin, 88, 5.6f, C_TEXT); }
    }
    int ry = 612;
    if (s->link >= 0) {
        const char *v = s->link == 1 ? (s->ssid[0] ? s->ssid : "Wi-Fi") : s->lang == 1 ? "Cabo" : s->lang == 2 ? "Kablo" : "Cable";
        rail_row(c, ry, s->link == 1 && s->ssid[0] ? "Wi-Fi" : NX(s, N_NET), v, C_TEXT);
    }
    ry += 48;
    snprintf(buf, sizeof(buf), "%d / %d", s->active_dl, s->total_dl);
    rail_row(c, ry, TX(s, S_ACTIVE), buf, C_TEXT);
    ry += 48;
    fmt_time(s->uptime_s, a, sizeof(a), s->lang == 1);
    rail_row(c, ry, TX(s, S_UP), a, C_TEXT);
    if (s->disk_total > 0) {
        double used = (double)(s->disk_total - s->disk_free), f = used / (double)s->disk_total;
        snprintf(buf, sizeof(buf), "%.1f GB / %.1f GB", used / 1e9, (double)s->disk_total / 1e9);
        if (s->lang) for (char *q = buf; *q; q++) if (*q == '.') *q = ',';
        rail_row(c, 798, TX(s, S_DISK), buf, f > 0.9 ? C_AMBER : C_TEXT);
        snprintf(a, sizeof(a), "%d", (int)(f * 100));
        int dw = tall(c, 110, 854, a, 68, 5, C_TEXT);
        text(c, 110 + dw + 14, 896, "%", 1, C_TEXT, 0);
        rrect(c, 106, 948, 468, 14, 7, C_TRACK);
        int fw = (int)(468 * f);
        if (fw >= 14) rrect(c, 106, 948, fw > 468 ? 468 : fw, 14, 7, f > 0.9 ? 0xecbe6e : 0xf7f4ea);
    }

    /* the title and the rest mode warning */
    int tx = ROW_X + big_text(c, ROW_X, 34, NX(s, N_TITLE), 2, 0xffffff, 0xffffff) + 24;
    if (s->total_dl > rows) snprintf(buf, sizeof(buf), "%d / %d", rows, s->total_dl);
    else snprintf(buf, sizeof(buf), "%d", s->total_dl);
    if (s->total_dl > 0) text(c, tx, 52, buf, 1, C_DIM, 0);
    text_right(c, ROW_X + ROW_W, 52, TX(s, S_REST), 1, C_AMBER);

    /* the three blocks: speed, how much, how long */
    text(c, ROW_X + 26, 128, TX(s, S_SPEED), 1, C_DIM, 420);
    fmt_bytes(s->total_speed, a, sizeof(a) - 3);
    char *unit = strchr(a, ' ');
    if (unit) *unit++ = 0;
    int sx = ROW_X + 32 + tall(c, ROW_X + 32, 184, a, 92, 6, C_TEXT) + 18;
    snprintf(buf, sizeof(buf), "%.12s/s", unit ? unit : "");
    sx += text(c, sx, 250, buf, 1, C_TEXT, 0) + 24;
    if (sx < ROW_X + 330) sx = ROW_X + 330;
    graph(c, sx, 172, ROW_X + 690 - 26 - sx, 106, s->hist);
    if (s->total_speed > 1) { snprintf(buf, sizeof(buf), "%.0f Mbps", s->total_speed * 8 / 1e6); text_right(c, ROW_X + 690 - 26, 128, buf, 1, C_DIM); }
    ring(c, 1532, 154, 21, 6, size > 0 ? (float)(done / size) : 0, 0xf7f4ea, 0xffffff);
    snprintf(a, sizeof(a), "%d", size > 0 ? (int)(done * 100 / size) : 0);
    text(c, 1380 + tall(c, 1376, 184, a, 92, 6, C_TEXT) + 12, 250, "%", 1, C_TEXT, 0);
    text(c, 1616, 128, s->lang == 1 ? "Falta" : s->lang == 2 ? "Kalan" : "Time left", 1, 0x3b5176, 210);
    if (eta < 0 || eta >= 360000) snprintf(a, sizeof(a), "-");
    else if (eta >= 3600) snprintf(a, sizeof(a), "%dh%02d", (int)(eta / 3600), (int)(eta % 3600 / 60));
    else snprintf(a, sizeof(a), "%d:%02d", (int)(eta / 60), (int)(eta % 60));
    int eh = tall_len(a, 92) > 196 ? 72 : 92;
    tall(c, 1622, 184 + 92 - eh, a, eh, 6, 0x14294b);

    if (n == 0) {
        icon_arrow(c, ROW_X + ROW_W / 2, 530, 2.4f, 0xf9f6ee);
        big_text(c, ROW_X + (ROW_W - text_cols(TX(s, S_NONE)) * 32) / 2, 660, TX(s, S_NONE), 2, 0xffffff, 0xffffff);
        text(c, ROW_X + (ROW_W - text_cols(TX(s, S_NONE2)) * FONT_W) / 2, 740, TX(s, S_NONE2), 1, C_DIM, 0);
    }
    for (int i = 0; i < n; i++) {
        row[i].sub = sub[i];
        row[i].right = right[i];
        draw_row(c, ROW_Y + i * ROW_STEP, &row[i], (row[i].kind == 1 ? (float)(s->uptime_s % 4) * 0.25f : 0) + i * 0.3f);
    }
    if (s->apoio) { /* under the drive's block */
        ap_button(c, 98, 1024, 0, AP_TRI);
        text(c, 128, 1008, TX(s, S_AP_HINT), 1, C_DIM, 450);
    }
    if (warn) text(c, ROW_X + 26, 1008, warn, 1, C_TEXT, ROW_W - 52);
    else { text(c, ROW_X, 1008, NX(s, N_FOOT), 1, C_DIM, ROW_W - 140); text_right(c, ROW_X + ROW_W, 1008, "GPL-3.0", 1, C_DIM); }
    if (px != video) memcpy(video, px, bytes);
}
