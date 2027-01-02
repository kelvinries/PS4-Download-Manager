/* Support on the TV (Kelvin, 01/01/2027: "algo sutil"): one small line, "triangle: Support the app", where each look has room in its last
 * line, and the window that the button opens: a QR code and three steps.
 * Only in Portuguese: it is a Pix. Included by ui.c before the looks, so each has its own letters. */
#include "pix_qr.h"
#include "type.h"

#if UI_THEME == 2
#define AP_TITLE URBANIST_600
#define AP_FACE URBANIST_500
#elif UI_THEME == 3
#define AP_TITLE SAIRA_600
#define AP_FACE SAIRA_400
#elif UI_THEME == 4
#define AP_TITLE CHAKRA_600
#define AP_FACE CHAKRA_500
#elif UI_THEME == 5
#define AP_TITLE CORMORANT_600
#define AP_FACE JOST_400
#elif UI_THEME == 6
#define AP_TITLE FIGTREE_700
#define AP_FACE FIGTREE_500
#elif UI_THEME == 7
#define AP_TITLE OUTFIT_600
#define AP_FACE OUTFIT_400
#else
#define AP_TITLE INTER_600
#define AP_FACE INTER_400
#endif
#define AP_TRI 0x4fd8a8
#define AP_O   0xff6b8a

static float ap_put(cv_t *c, float x, int y, const char *s, int face, int size, uint32_t col) { return type_draw(c->px, c->pitch, UI_W, UI_H, x, y, s, face, size, 0, col); }

static float ap_seg(float x, float y, float ax, float ay, float bx, float by)
{
    float ux = bx - ax, uy = by - ay, px = x - ax, py = y - ay, f = (ux * px + uy * py) / (ux * ux + uy * uy);
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    px -= ux * f;
    py -= uy * f;
    return fsqrt(px * px + py * py);
}

/* a controller's button, 36 wide: a thin ring with the triangle or the circle in it. cx, cy: its middle */
static void ap_button(cv_t *c, int cx, int cy, int circle, uint32_t col)
{
    for (int j = -19; j <= 19; j++)
        for (int i = -19; i <= 19; i++) {
            float x = i + 0.5f, y = j + 0.5f, r = fsqrt(x * x + y * y), d = r - 17, in;
            if (d < 0) d = -d;
            if (circle) { in = r - 7.5f; if (in < 0) in = -in; }
            else {
                float a = ap_seg(x, y, 0, -9, 8.5f, 5.5f), b = ap_seg(x, y, 8.5f, 5.5f, -8.5f, 5.5f), e = ap_seg(x, y, -8.5f, 5.5f, 0, -9);
                in = a < b ? a : b;
                if (e < in) in = e;
            }
            if (in < d) d = in;
            d = 1.7f - d;
            if (d > 0) blend(c, cx + i, cy + j, col, d >= 1 ? 255 : (int)(d * 255));
        }
}

/* the widest place left free in the last line: each look says where it wrote */
static float ap_l, ap_r;
__attribute__((unused)) static void ap_gap(float l, float r)
{
    if (r - l > ap_r - ap_l) { ap_l = l; ap_r = r; }
}

static float ap_hint_w(const ui_state_t *s, int face) { return 48 + type_width(TX(s, S_AP_HINT), face, 28, 0); }

/* the line, from x, its words standing on y */
static void ap_hint_at(cv_t *c, const ui_state_t *s, float x, int y, int face, uint32_t col)
{
    ap_button(c, (int)x + 18, y - 10, 0, AP_TRI);
    ap_put(c, (int)x + 48, y, TX(s, S_AP_HINT), face, 28, col);
}

/* the line in the middle of that place, when it fits there and there is a controller to press it on */
__attribute__((unused)) static void ap_hint(cv_t *c, const ui_state_t *s, int y, int face, uint32_t col)
{
    const float w = ap_hint_w(s, face), l = ap_l, r = ap_r;
    ap_l = ap_r = 0;
    if (s->apoio && r - l >= w + 64) ap_hint_at(c, s, (l + r - w) / 2, y, face, col);
}

static void ap_heart(cv_t *c, int x0, int y0, int size)
{
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            int in = 0;
            for (int k = 0; k < 16; k++) {
                float x = ((i + (k % 4) * 0.25f + 0.125f) / size - 0.5f) * 2.5f, y = (0.54f - (j + (k / 4) * 0.25f + 0.125f) / size) * 2.5f, q = x * x + y * y - 1;
                in += q * q * q - x * x * y * y * y < 0;
            }
            if (in) blend(c, x0 + i, y0 + j, mix(C_ACC, C_ACC2, (i + j) * 255 / (2 * size)) & 0xffffff, in * 255 / 16);
        }
}

/* the words in lines of up to w; returns where the next would stand */
static int ap_lines(cv_t *c, int x, int y, const char *s, int face, int size, int w, int lh, uint32_t col)
{
    char b[200];
    while (*s) {
        int cut = 0, n = 0;
        for (;; n++)
            if (s[n] == ' ' || !s[n]) {
                snprintf(b, sizeof(b), "%.*s", n, s);
                if (cut && type_width(b, face, size, 0) > w) break;
                cut = n;
                if (!s[n]) break;
            }
        snprintf(b, sizeof(b), "%.*s", cut, s);
        ap_put(c, x, y, b, face, size, col);
        y += lh;
        s += cut;
        while (*s == ' ') s++;
    }
    return y;
}

static void draw_support(cv_t *c, const ui_state_t *s)
{
    const int W = 1260, H = 650, X = (UI_W - W) / 2, Y = (UI_H - H) / 2, Q = 470, qx = X + 60, qy = Y + (H - Q) / 2, tx = qx + Q + 60, tw = X + W - 60 - tx;
    for (int y = 0; y < UI_H; y++) { /* the screen behind, darker: see draw_update */
        uint32_t *row = c->px + (long)y * c->pitch;
        for (int x = 0; x < UI_W; x++) row[x] = (row[x] >> 2) & 0x3f3f3f;
    }
    rrect(c, X - 2, Y - 2, W + 4, H + 4, 38, mix(C_EDGE, C_CARD, 70) & 0xffffff);
    rrect_g(c, X, Y, W, H, 36, mix(C_CARD, C_ACC, 46) & 0xffffff, C_CARD, 0);
    rrect(c, qx, qy, Q, Q, 28, 0xffffff);
    const int u = (Q - 40) / PIX_N, off = (Q - u * PIX_N) / 2;
    for (int j = 0; j < PIX_N; j++) for (int i = 0; i < PIX_N; i++) if (PIX_QR[j] >> i & 1) rect(c, qx + off + i * u, qy + off + j * u, u, u, 0x0a1020);
    ap_heart(c, tx, qy - 2, 62);
    ap_put(c, tx + 80, qy + 45, TX(s, S_AP_T), AP_TITLE, UI_THEME == 5 ? 54 : 44, C_TEXT);
    int y = ap_lines(c, tx, qy + 116, TX(s, S_AP_TEXT), AP_FACE, 30, tw, 42, C_DIM) + 30;
    for (int i = 0; i < 3; i++, y += 58) {
        char num[2] = { (char)('1' + i), 0 };
        rrect_g(c, tx, y - 32, 42, 42, 21, C_ACC, mix(C_ACC, C_ACC2, 150) & 0xffffff, 0);
        ap_put(c, tx + 21 - type_width(num, AP_FACE, 28, 0) / 2, y - 1, num, AP_FACE, 28, UI_THEME == 1 || UI_THEME == 2 || UI_THEME == 5 ? 0x1c0c14 : 0xffffff);
        ap_put(c, tx + 60, y, TX(s, S_AP_1 + i), AP_FACE, 30, C_TEXT);
    }
    const float cw = type_width(TX(s, S_AP_CLOSE), AP_FACE, 28, 0);
    ap_put(c, X + W - 60 - cw, Y + H - 40, TX(s, S_AP_CLOSE), AP_FACE, 28, C_DIM);
    ap_button(c, (int)(X + W - 60 - cw) - 30, Y + H - 50, 1, AP_O);
}
