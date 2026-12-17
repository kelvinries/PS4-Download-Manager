#include "ui.h"

#include "font_data.h"
#include "qr.h"

#include <stdio.h>
#include <string.h>

/* ---- colours (0xAARRGGBB) */
#define C_BG1   0x0a1020
#define C_BG2   0x12203f
#define C_CARD  0x15213d
#define C_EDGE  0x25385f
#define C_TEXT  0xe8eefc
#define C_DIM   0x8fa1c4
#define C_ACC   0x4cc2ff
#define C_ACC2  0x8a6bff
#define C_GREEN 0x3ddc97
#define C_RED   0xff6b6b
#define C_AMBER 0xffc857
#define C_TRACK 0x1f3052

typedef struct {
    uint32_t *px;
    int pitch;
} cv_t;

static float fsqrt(float v) /* no libm needed on the console */
{
    if (v <= 0) return 0;
    float x = v > 1 ? v : 1;
    for (int i = 0; i < 12; i++) x = 0.5f * (x + v / x);
    return x;
}

static uint32_t mix(uint32_t a, uint32_t b, int t) /* t 0..255 of b */
{
    uint32_t r = (((a >> 16) & 255) * (255 - t) + ((b >> 16) & 255) * t) / 255;
    uint32_t g = (((a >> 8) & 255) * (255 - t) + ((b >> 8) & 255) * t) / 255;
    uint32_t bl = ((a & 255) * (255 - t) + (b & 255) * t) / 255;
    return 0xff000000u | r << 16 | g << 8 | bl;
}

static void blend(cv_t *c, int x, int y, uint32_t col, int a)
{
    if (x < 0 || y < 0 || x >= UI_W || y >= UI_H || a <= 0) return;
    uint32_t *p = &c->px[y * c->pitch + x];
    *p = a >= 255 ? (0xff000000u | col) : mix(*p, col, a);
}

static void rect(cv_t *c, int x, int y, int w, int h, uint32_t col)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) blend(c, i, j, col, 255);
}

/* Rounded rectangle with soft edges; colour from f(row) when grad is set (top to bottom colours a, b) */
static void rrect_g(cv_t *c, int x, int y, int w, int h, int r, uint32_t a, uint32_t b, int horizontal)
{
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float cx = i < r ? r - i - 0.5f : (i >= w - r ? i - (w - r) + 0.5f : 0), cy = j < r ? r - j - 0.5f : (j >= h - r ? j - (h - r) + 0.5f : 0);
            float cov = 1;
            if (cx > 0 && cy > 0) {
                float d = fsqrt(cx * cx + cy * cy);
                cov = (float)r - d + 0.5f;
                cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
            }
            int t = horizontal ? (w > 1 ? i * 255 / (w - 1) : 0) : (h > 1 ? j * 255 / (h - 1) : 0);
            blend(c, x + i, y + j, mix(a, b, t), (int)(cov * 255));
        }
}

static void rrect(cv_t *c, int x, int y, int w, int h, int r, uint32_t col) { rrect_g(c, x, y, w, h, r, col, col, 0); }

static void card(cv_t *c, int x, int y, int w, int h)
{
    rrect(c, x, y, w, h, 22, C_EDGE);
    rrect(c, x + 2, y + 2, w - 4, h - 4, 20, C_CARD);
}

/* ---- text */
static int glyph_of(unsigned cp)
{
    int lo = 0, hi = FONT_N - 1;
    /* font_cp is ascending for ASCII, then not sorted: linear for the tail */
    if (cp >= 32 && cp < 127) return (int)cp - 32;
    for (int i = 95; i < FONT_N; i++)
        if (font_cp[i] == cp) return i;
    (void)lo;
    (void)hi;
    return '?' - 32;
}

static unsigned next_cp(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned cp = *p;
    int extra = 0;
    if (cp >= 0xf0) { cp &= 7; extra = 3; }
    else if (cp >= 0xe0) { cp &= 15; extra = 2; }
    else if (cp >= 0xc0) { cp &= 31; extra = 1; }
    p++;
    while (extra-- > 0 && (*p & 0xc0) == 0x80) cp = cp << 6 | (*p++ & 63);
    *s = (const char *)p;
    return cp;
}

/* Draws one glyph at scale sc (1..3), nearest neighbour */
static void draw_glyph(cv_t *c, int x, int y, int g, int sc, uint32_t col)
{
    const unsigned char *px = font_px[g];
    for (int j = 0; j < FONT_H; j++)
        for (int i = 0; i < FONT_W; i++) {
            int a = px[j * FONT_W + i];
            if (!a) continue;
            for (int v = 0; v < sc; v++)
                for (int u = 0; u < sc; u++) blend(c, x + i * sc + u, y + j * sc + v, col, a);
        }
}

static int text_cols(const char *s)
{
    int n = 0;
    while (*s) {
        next_cp(&s);
        n++;
    }
    return n;
}

/* Draws s, cut with "…" so that it fits maxw pixels. Returns the pixel width drawn. */
static int text(cv_t *c, int x, int y, const char *s, int sc, uint32_t col, int maxw)
{
    int cell = FONT_W * sc, cols = text_cols(s), fit = maxw > 0 ? maxw / cell : 1 << 20;
    int n = 0;
    while (*s) {
        unsigned cp = next_cp(&s);
        if (cols > fit && n == fit - 1) {
            draw_glyph(c, x + n * cell, y, glyph_of(0x2026), sc, col);
            n++;
            break;
        }
        draw_glyph(c, x + n * cell, y, glyph_of(cp), sc, col);
        n++;
    }
    return n * cell;
}

static void text_right(cv_t *c, int xr, int y, const char *s, int sc, uint32_t col)
{
    text(c, xr - text_cols(s) * FONT_W * sc, y, s, sc, col, 0);
}

/* ---- formatting */
static void fmt_bytes(double b, char *o, size_t n)
{
    if (b < 0) b = 0;
    /* decimal units, like the PS4's own storage screen and the free-space line (0.16.21) */
    if (b >= 1e9) snprintf(o, n, "%.2f GB", b / 1e9);
    else if (b >= 1e6) snprintf(o, n, "%.1f MB", b / 1e6);
    else if (b >= 1e3) snprintf(o, n, "%.0f KB", b / 1e3);
    else snprintf(o, n, "%.0f B", b);
}

static void fmt_time(long long s, char *o, size_t n, int pt)
{
    if (s >= 3600) snprintf(o, n, "%lld h %lld min", s / 3600, (s % 3600) / 60);
    else if (s >= 600) snprintf(o, n, "%lld min", s / 60);
    else if (s >= 60) snprintf(o, n, "%lld min %lld s", s / 60, s % 60); /* under 10 min: the seconds too (0.16.21) */
    else snprintf(o, n, pt ? "%lld s" : "%lld s", s);
}

/* ---- strings */
typedef struct {
    const char *pt, *en;
} str_t;

enum { S_TITLE, S_OPEN, S_SCAN, S_STEP1, S_STEP2, S_STEP3, S_NET, S_ONLINE, S_OFFLINE, S_NOIP, S_ACTIVE, S_SPEED, S_DOWNLOADS, S_NONE, S_NONE2,
       S_QUEUED, S_PAUSED, S_FAILED, S_DONE, S_FOOT, S_UP, S_EXTRACT, S_COPY, S_MOVE, S_DELETE, S_JOBDONE, S_JOBFAIL, S_JOBCANCEL, S_ADDR, S_PORT, S_STATUS, S_MORE, S_PIN, S_LOCKED, S_DISK, S_FREE, S_USED, S_TB_PREP, S_TB_ADD,
       S_U_NEW, S_U_HAVE, S_U_DL, S_U_READY, S_U_READY2, S_U_INST, S_U_INST2, S_U_ERR, S_U_GET, S_U_LATER, S_U_INSTALL, S_U_RETRY, S_U_NOPAD, S_U_WAIT };
static const str_t T[] = {
    [S_TITLE] = { "PS4 Download Manager", "PS4 Download Manager" },
    [S_OPEN] = { "ABRA NO CELULAR OU NO PC", "OPEN ON YOUR PHONE OR PC" },
    [S_SCAN] = { "Aponte a câmera para o QR code", "Point the camera at the QR code" },
    [S_STEP1] = { "1  Fique na mesma rede", "1  Join the same network" },
    [S_STEP2] = { "2  Abra o endereço acima", "2  Open the address above" },
    [S_STEP3] = { "3  Cole o link e baixe", "3  Paste a link, tap Get" },
    [S_NET] = { "REDE", "NETWORK" },
    [S_ONLINE] = { "Online", "Online" },
    [S_OFFLINE] = { "Sem rede", "No network" },
    [S_NOIP] = { "Conecte o PS4 à rede para abrir a página", "Connect the PS4 to a network to open the page" },
    [S_ACTIVE] = { "Downloads ativos", "Active downloads" },
    [S_SPEED] = { "Velocidade total", "Total speed" },
    [S_DOWNLOADS] = { "DOWNLOADS", "DOWNLOADS" },
    [S_NONE] = { "Nenhum download ainda", "No downloads yet" },
    [S_NONE2] = { "Cole um link na página para começar", "Paste a link on the page to start" },
    [S_QUEUED] = { "na fila", "queued" },
    [S_PAUSED] = { "pausado", "paused" },
    [S_FAILED] = { "falhou", "failed" },
    [S_DONE] = { "concluído", "done" },
    [S_FOOT] = { "Aperte o botão PS para voltar ao menu: o app continua trabalhando em segundo plano.", "Press the PS button to go back to the menu: the app keeps working in the background." },
    [S_UP] = { "Ligado há", "Up for" },
    [S_EXTRACT] = { "Extraindo", "Extracting" },
    [S_COPY] = { "Copiando", "Copying" },
    [S_MOVE] = { "Movendo", "Moving" },
    [S_DELETE] = { "Apagando", "Deleting" },
    [S_JOBDONE] = { "Concluído", "Finished" },
    [S_JOBFAIL] = { "Falhou", "Failed" },
    [S_JOBCANCEL] = { "Cancelado", "Cancelled" },
    [S_ADDR] = { "Endereço", "Address" },
    [S_PORT] = { "Porta", "Port" },
    [S_STATUS] = { "Estado", "Status" },
    [S_MORE] = { "e mais %d", "and %d more" },
    [S_PIN] = { "Código da página", "Page code" },
    [S_LOCKED] = { "Página aberta a todos", "Page open to everyone" },
    [S_DISK] = { "Disco", "Disk" },
    [S_FREE] = { "livres", "free" },
    [S_USED] = { "usado", "used" },
    [S_TB_PREP] = { "Preparando", "Preparing" }, /* the TorBox stage, without the name (Kelvin, 0.16.39) */
    [S_TB_ADD] = { "Preparando…", "Preparing…" },
    /* the update card (0.16.50) */
    [S_U_NEW] = { "Versão %s disponível", "Version %s is out" },
    [S_U_HAVE] = { "Você tem a %s. Seus downloads e configurações continuam.", "You have %s. Your downloads and settings stay." },
    [S_U_DL] = { "Baixando a versão %s", "Downloading version %s" },
    [S_U_READY] = { "Versão %s baixada", "Version %s downloaded" },
    [S_U_READY2] = { "Conferida. Ao instalar, o app fecha e volta atualizado.", "Checked. To install, the app closes and comes back updated." },
    [S_U_INST] = { "Instalando a versão %s…", "Installing version %s…" },
    [S_U_INST2] = { "Espere o aviso \"PS4DM atualizado\" e abra o app de novo.", "Wait for \"PS4DM updated\" and open the app again." },
    [S_U_ERR] = { "Atualização: %s", "Update: %s" },
    [S_U_GET] = { "Baixar", "Download" },
    [S_U_LATER] = { "Agora não", "Not now" },
    [S_U_INSTALL] = { "Instalar agora", "Install now" },
    [S_U_RETRY] = { "Tentar de novo", "Try again" },
    [S_U_NOPAD] = { "Para atualizar, abra a página no celular ou no PC.", "To update, open the page on your phone or PC." },
    [S_U_WAIT] = { "Pode continuar usando o app enquanto baixa.", "You can keep using the app while it downloads." },
};
#define TX(s, id) ((s)->lang_pt ? T[id].pt : T[id].en)

/* ---- pieces */
static void draw_icon(cv_t *c, int x, int y, int sz)
{
    rrect_g(c, x, y, sz, sz, sz / 4, C_ACC, C_ACC2, 0);
    int cx = x + sz / 2, s = sz / 100.0f > 0 ? sz : 80;
    int stem_w = s / 8, top = y + s * 18 / 100, mid = y + s * 52 / 100;
    rect(c, cx - stem_w / 2, top, stem_w, mid - top, 0xffffff);
    for (int j = 0; j < s * 22 / 100; j++) { /* arrow head */
        int half = s * 22 / 100 - j;
        for (int i = -half; i <= half; i++) blend(c, cx + i, mid + j - s * 2 / 100, 0xffffff, 255);
    }
    rrect(c, x + s * 22 / 100, y + s * 76 / 100, s * 56 / 100, s * 7 / 100, s * 3 / 100, 0xffffff);
}

static void bar(cv_t *c, int x, int y, int w, int h, double frac, uint32_t a, uint32_t b)
{
    rrect(c, x, y, w, h, h / 2, C_TRACK);
    int fw = (int)(w * (frac < 0 ? 0 : frac > 1 ? 1 : frac));
    if (fw >= h) rrect_g(c, x, y, fw, h, h / 2, a, b, 1);
    else if (fw > 0) rrect(c, x, y, h, h, h / 2, a); /* never thinner than a dot */
}

static void draw_qr(cv_t *c, int x, int y, int size, const char *url)
{
    uint8_t m[QR_MAX * QR_MAX];
    int n = qr_make(url, m);
    rrect(c, x, y, size, size, 16, 0xffffff);
    if (!n) return;
    int quiet = 3, unit = size / (n + 2 * quiet), used = unit * n, off = (size - used) / 2;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++)
            if (m[j * n + i]) rect(c, x + off + i * unit, y + off + j * unit, unit, unit, 0x0b1222);
}

/* A controller button and what it does: a round chip with X or O, then the words. Returns the width drawn. */
static int pad_hint(cv_t *c, int x, int y, int cross, const char *label)
{
    const int d = 56;
    rrect(c, x, y, d, d, d / 2, cross ? 0x5a8dff : 0xff6b8a);
    rrect(c, x + 3, y + 3, d - 6, d - 6, (d - 6) / 2, C_CARD);
    text(c, x + (d - FONT_W) / 2, y + (d - FONT_H) / 2, cross ? "X" : "O", 1, cross ? 0x5a8dff : 0xff6b8a, 0);
    return d + 16 + text(c, x + d + 16, y + (d - FONT_H) / 2, label, 1, C_TEXT, 0);
}

/* The update card over everything (0.16.50): the screen behind is dimmed, the card says what is going on and which
 * buttons do what. */
static void draw_update(cv_t *c, const ui_state_t *s)
{
    char buf[200];
    /* the screen behind at about 3/8 of its brightness, with shifts and masks: mix() on every pixel took ~300 ms per
     * picture on the console (log, 17/12), and the TV thread must stay light */
    for (int y = 0; y < UI_H; y++) {
        uint32_t *row = c->px + (long)y * c->pitch;
        for (int x = 0; x < UI_W; x++) {
            uint32_t p = row[x];
            row[x] = ((p >> 2) & 0x3f3f3f) + ((p >> 3) & 0x1f1f1f);
        }
    }
    const int W = 1180, H = 460, X = (UI_W - W) / 2, Y = (UI_H - H) / 2 - 20;
    rrect(c, X - 3, Y - 3, W + 6, H + 6, 26, C_ACC);
    rrect(c, X, Y, W, H, 24, C_CARD);
    rrect_g(c, X + 40, Y + 44, 10, 64, 5, C_ACC, C_ACC2, 0);
    int title, line2;
    uint32_t line2col = C_DIM;
    switch (s->upd) {
    case 1: title = S_U_NEW; line2 = S_U_HAVE; break;
    case 2: title = S_U_DL; line2 = S_U_WAIT; break;
    case 3: title = S_U_READY; line2 = S_U_READY2; break;
    case 4: title = S_U_INST; line2 = S_U_INST2; break;
    default: title = S_U_NEW; line2 = S_U_ERR; line2col = C_RED; break;
    }
    snprintf(buf, sizeof(buf), TX(s, title), s->upd_ver);
    text(c, X + 74, Y + 40, buf, 2, C_TEXT, W - 114);
    if (line2 == S_U_HAVE) snprintf(buf, sizeof(buf), TX(s, S_U_HAVE), s->version);
    else if (line2 == S_U_ERR) snprintf(buf, sizeof(buf), TX(s, S_U_ERR), s->upd_err);
    else snprintf(buf, sizeof(buf), "%s", TX(s, line2));
    text(c, X + 74, Y + 140, buf, 1, line2col, W - 114);
    if (s->upd == 2) {
        double f = s->upd_pct >= 0 ? s->upd_pct / 100.0 : 0;
        bar(c, X + 74, Y + 230, W - 148, 22, f, C_ACC, C_ACC2);
        if (s->upd_pct >= 0) {
            snprintf(buf, sizeof(buf), "%d%%", s->upd_pct);
            text_right(c, X + W - 74, Y + 270, buf, 1, C_DIM);
        }
    }
    int by = Y + H - 110, bx = X + 74;
    if (s->upd == 1 || s->upd == 3 || s->upd == 5) {
        if (!s->upd_pad) {
            text(c, bx, by + 12, TX(s, S_U_NOPAD), 1, C_AMBER, W - 148);
        } else {
            const char *yes = s->upd == 1 ? TX(s, S_U_GET) : s->upd == 5 ? TX(s, S_U_RETRY) : TX(s, S_U_INSTALL);
            const char *no = TX(s, S_U_LATER);
            bx += pad_hint(c, bx, by, 1, yes) + 64;
            pad_hint(c, bx, by, 0, no);
        }
    }
}

void ui_draw(uint32_t *px, int pitch, const ui_state_t *s)
{
    cv_t cv = { px, pitch }, *c = &cv;
    char buf[256], a[64], b[64];
    /* background */
    for (int y = 0; y < UI_H; y++) {
        uint32_t col = mix(C_BG1, C_BG2, y * 255 / (UI_H - 1));
        for (int x = 0; x < UI_W; x++) px[y * pitch + x] = col;
    }
    /* header */
    draw_icon(c, 80, 40, 88);
    text(c, 196, 36, TX(s, S_TITLE), 2, C_TEXT, 0);
    snprintf(buf, sizeof(buf), "v%s  ·  GPL-3.0", s->version);
    text(c, 198, 108, buf, 1, C_DIM, 0);
    {
        const char *st = s->have_ip ? TX(s, S_ONLINE) : TX(s, S_OFFLINE);
        uint32_t col = s->have_ip ? C_GREEN : C_RED;
        int w = (text_cols(st) + 3) * FONT_W + 30;
        rrect(c, UI_W - 80 - w, 58, w, 52, 26, C_EDGE);
        rrect(c, UI_W - 80 - w + 2, 60, w - 4, 48, 24, C_CARD);
        rrect(c, UI_W - 80 - w + 22, 74, 20, 20, 10, col);
        text(c, UI_W - 80 - w + 52, 66, st, 1, C_TEXT, 0);
    }

    /* the PIN for the first password, or a note that there is one; left of the network chip */
    {
        char tag[96];
        if (s->pin[0]) snprintf(tag, sizeof(tag), "%s  %s", TX(s, S_PIN), s->pin);
        else snprintf(tag, sizeof(tag), "%s", TX(s, S_LOCKED));
        if (tag[0]) {
            const char *st = s->have_ip ? TX(s, S_ONLINE) : TX(s, S_OFFLINE);
            int chip = (text_cols(st) + 3) * FONT_W + 30;
            int w = (text_cols(tag) + 3) * FONT_W + 30, x = UI_W - 80 - chip - 24 - w;
            uint32_t col = s->pin[0] ? C_ACC : C_AMBER;
            rrect(c, x, 58, w, 52, 26, col);
            rrect(c, x + 2, 60, w - 4, 48, 24, C_CARD);
            text(c, x + 30, 66, tag, 1, s->pin[0] ? C_ACC : C_AMBER, 0);
        }
    }

    /* left column */
    const int LX = 80, LW = 820, TOP = 200;
    card(c, LX, TOP, LW, 450);
    text(c, LX + 36, TOP + 28, TX(s, S_OPEN), 1, C_DIM, 0);
    char url[96] = "";
    if (s->have_ip) snprintf(url, sizeof(url), "http://%s:%d", s->ip, s->port);
    if (s->have_ip) {
        draw_qr(c, LX + 36, TOP + 86, 290, url);
        int tx = LX + 360, tw = LW - 360 - 30;
        text(c, tx, TOP + 92, TX(s, S_ADDR), 1, C_DIM, tw);
        text(c, tx, TOP + 132, url, 1, C_ACC, tw);
        text(c, tx, TOP + 196, TX(s, S_STEP1), 1, C_TEXT, tw);
    }
    if (s->have_ip) {
        /* the steps wrap by hand: short lines */
        (void)0;
    } else {
        text(c, LX + 36, TOP + 150, TX(s, S_NOIP), 1, C_AMBER, LW - 72);
    }
    if (s->have_ip) {
        text(c, LX + 360, TOP + 242, TX(s, S_STEP2), 1, C_TEXT, LW - 390);
        text(c, LX + 360, TOP + 288, TX(s, S_STEP3), 1, C_TEXT, LW - 390);
        text(c, LX + 36, TOP + 392, TX(s, S_SCAN), 1, C_DIM, LW - 72);
    }

    card(c, LX, 680, LW, 250);
    text(c, LX + 36, 704, TX(s, S_NET), 1, C_DIM, 0);
    if (s->link >= 0) {
        /* 0.16.14: how the console is connected, and to which Wi-Fi -- on the card's title line, so the card
         * keeps its size */
        if (s->link == 1 && s->ssid[0]) snprintf(buf, sizeof(buf), "Wi-Fi  ·  %.32s", s->ssid);
        else snprintf(buf, sizeof(buf), "%s", s->link == 1 ? "Wi-Fi" : s->lang_pt ? "Cabo" : "Cable");
        text_right(c, LX + LW - 36, 704, buf, 1, C_ACC);
    }
    int ry = 748;
    text(c, LX + 36, ry, TX(s, S_ADDR), 1, C_DIM, 0);
    text_right(c, LX + LW - 36, ry, s->have_ip ? s->ip : "—", 1, C_TEXT);
    ry += 44;
    if (s->disk_total > 0) {
        /* the drive's use, where the downloads go: the port is already in the address above */
        double frac = (double)(s->disk_total - s->disk_free) / (double)s->disk_total;
        /* like the console's own storage screen: used/total, one decimal */
        snprintf(buf, sizeof(buf), "%.1f GB / %.1f GB", (double)(s->disk_total - s->disk_free) / 1e9, (double)s->disk_total / 1e9); /* decimal GB, as the PS4 storage screen and the page */
        if (s->lang_pt) for (char *q = buf; *q; q++) if (*q == '.') *q = ',';
        text(c, LX + 36, ry, TX(s, S_DISK), 1, C_DIM, 0);
        text_right(c, LX + LW - 36, ry, buf, 1, frac > 0.9 ? C_AMBER : C_TEXT);
    } else {
        snprintf(buf, sizeof(buf), "%d", s->port);
        text(c, LX + 36, ry, TX(s, S_PORT), 1, C_DIM, 0);
        text_right(c, LX + LW - 36, ry, buf, 1, C_TEXT);
    }
    ry += 44;
    snprintf(buf, sizeof(buf), "%d / %d", s->active_dl, s->total_dl);
    text(c, LX + 36, ry, TX(s, S_ACTIVE), 1, C_DIM, 0);
    text_right(c, LX + LW - 36, ry, buf, 1, C_TEXT);
    ry += 44;
    fmt_bytes(s->total_speed, a, sizeof(a));
    /* and in megabits, the unit internet plans are sold in (0.16.21) */
    if (s->total_speed > 1) snprintf(buf, sizeof(buf), "%s/s  ·  %.0f Mbps", a, s->total_speed * 8 / 1e6);
    else snprintf(buf, sizeof(buf), "%s/s", a);
    text(c, LX + 36, ry, TX(s, S_SPEED), 1, C_DIM, 0);
    text_right(c, LX + LW - 36, ry, buf, 1, s->total_speed > 1 ? C_ACC : C_TEXT);

    /* right column: downloads */
    const int RX = 940, RW = UI_W - 80 - RX;
    card(c, RX, TOP, RW, 730);
    text(c, RX + 36, TOP + 28, TX(s, S_DOWNLOADS), 1, C_DIM, 0);
    if (s->total_dl > 0) {
        snprintf(buf, sizeof(buf), "%d", s->total_dl);
        text_right(c, RX + RW - 36, TOP + 28, buf, 1, C_DIM);
    }
    int y = TOP + 86, rows = s->n_dl;
    int room = s->job_present ? 4 : 5;
    if (rows > room) rows = room;
    if (s->n_dl == 0) {
        text(c, RX + 36, TOP + 250, TX(s, S_NONE), 2, C_TEXT, RW - 72);
        text(c, RX + 36, TOP + 340, TX(s, S_NONE2), 1, C_DIM, RW - 72);
    }
    for (int i = 0; i < rows; i++) {
        const ui_dl_t *d = &s->dl[i];
        /* while it runs, "done / size" goes on the right of the name line: with the time left in
         * minutes and seconds the line under the bar had no room for it (0.16.21) */
        int namew = RW - 72;
        if (d->state == 0) {
            char da[24], db[24], sz[56];
            fmt_bytes((double)d->done, da, sizeof(da));
            if (d->size > 0) {
                fmt_bytes((double)d->size, db, sizeof(db));
                snprintf(sz, sizeof(sz), "%s / %s", da, db);
            } else snprintf(sz, sizeof(sz), "%s", da);
            text_right(c, RX + RW - 36, y, sz, 1, C_DIM);
            namew -= (text_cols(sz) + 2) * FONT_W;
        } else if (d->state == 5 && d->speed > 0) {
            char sp[40], sz[56];
            fmt_bytes(d->speed, sp, sizeof(sp));
            snprintf(sz, sizeof(sz), "%s/s", sp); /* TorBox's speed on the right, so the line under fits */
            text_right(c, RX + RW - 36, y, sz, 1, C_DIM);
            namew -= (text_cols(sz) + 2) * FONT_W;
        }
        text(c, RX + 36, y, d->name, 1, C_TEXT, namew);
        double frac = d->size > 0 ? (double)d->done / (double)d->size : 0;
        uint32_t c1 = C_ACC, c2 = C_ACC2;
        const char *st = "";
        if (d->state == 2) { c1 = c2 = C_AMBER; st = TX(s, S_PAUSED); }
        else if (d->state == 3) { c1 = c2 = C_RED; st = TX(s, S_FAILED); }
        else if (d->state == 4) { c1 = c2 = C_GREEN; st = TX(s, S_DONE); frac = 1; }
        else if (d->state == 1) { st = TX(s, S_QUEUED); }
        else if (d->state == 5) { c1 = c2 = C_ACC2; st = TX(s, S_TB_PREP); }
        else if (d->state == 6) { st = TX(s, S_TB_ADD); frac = 0; }
        bar(c, RX + 36, y + 46, RW - 72, 16, frac, c1, c2);
        fmt_bytes((double)d->done, a, sizeof(a));
        fmt_bytes((double)d->size, b, sizeof(b));
        if (d->state == 0) {
            char sp[40];
            fmt_bytes(d->speed, sp, sizeof(sp));
            if (d->size > 0 && d->eta >= 0) {
                char left[40];
                fmt_time(d->eta, left, sizeof(left), s->lang_pt);
                if (s->lang_pt) snprintf(buf, sizeof(buf), "%.1f%%  ·  %s/s  ·  faltam %s", frac * 100, sp, left);
                else snprintf(buf, sizeof(buf), "%.1f%%  ·  %s/s  ·  %s left", frac * 100, sp, left);
            } else if (d->size > 0) snprintf(buf, sizeof(buf), "%.1f%%  ·  %s/s", frac * 100, sp);
            else snprintf(buf, sizeof(buf), "%s/s", sp);
        } else if (d->state == 5) {
            /* TorBox fetching the file on its side (0.16.38) */
            char left[40];
            int k = snprintf(buf, sizeof(buf), "%s  ·  %.1f%%", st, frac * 100);
            /* no size here: with "Preparando" and an hour-long time left the line was cut (0.16.39) */
            if (d->eta >= 0 && k < (int)sizeof(buf)) {
                fmt_time(d->eta, left, sizeof(left), s->lang_pt);
                snprintf(buf + k, sizeof(buf) - (size_t)k, s->lang_pt ? "  ·  faltam %s" : "  ·  %s left", left);
            }
        } else if (d->state == 6) {
            snprintf(buf, sizeof(buf), "%s", st);
        } else if (d->state == 3 && d->err[0]) {
            snprintf(buf, sizeof(buf), "%s: %s", st, d->err);
        } else if (d->state == 4) {
            snprintf(buf, sizeof(buf), "%s  ·  %s", st, b);
        } else if (d->size > 0) {
            snprintf(buf, sizeof(buf), "%s  ·  %.1f%%  ·  %s / %s", st, frac * 100, a, b);
        } else {
            snprintf(buf, sizeof(buf), "%s", st);
        }
        text(c, RX + 36, y + 72, buf, 1, d->state == 3 ? C_RED : C_DIM, RW - 72);
        y += 118;
    }
    if (s->total_dl > rows && s->n_dl > 0) {
        snprintf(buf, sizeof(buf), TX(s, S_MORE), s->total_dl - rows);
        text(c, RX + 36, TOP + 86 + rows * 118 - 6, buf, 1, C_DIM, 0);
    }
    if (s->job_present) { /* a file job: extraction, copy, move, delete */
        int jy = TOP + 730 - 118;
        rect(c, RX + 36, jy - 18, RW - 72, 2, C_EDGE);
        const char *op = !strcmp(s->job_op, "extract") ? TX(s, S_EXTRACT) : !strcmp(s->job_op, "copy") ? TX(s, S_COPY) : !strcmp(s->job_op, "move") ? TX(s, S_MOVE) : TX(s, S_DELETE);
        uint32_t c1 = C_ACC, c2 = C_ACC2;
        if (s->job_state == 1) { op = TX(s, S_JOBDONE); c1 = c2 = C_GREEN; }
        else if (s->job_state == 2) { op = TX(s, S_JOBFAIL); c1 = c2 = C_RED; }
        else if (s->job_state == 3) { op = TX(s, S_JOBCANCEL); c1 = c2 = C_AMBER; }
        snprintf(buf, sizeof(buf), "%s  %s", op, s->job_cur);
        text(c, RX + 36, jy, buf, 1, C_TEXT, RW - 72);
        double frac = s->job_total > 0 ? (double)s->job_done / (double)s->job_total : (s->job_state == 1 ? 1 : 0);
        bar(c, RX + 36, jy + 46, RW - 72, 16, frac, c1, c2);
        if (s->job_total > 0 && strcmp(s->job_op, "delete")) {
            fmt_bytes((double)s->job_done, a, sizeof(a));
            fmt_bytes((double)s->job_total, b, sizeof(b));
            snprintf(buf, sizeof(buf), "%.1f%%  ·  %s / %s", frac * 100, a, b);
            if (s->job_state == 0 && s->job_eta >= 0) {
                char lt[32];
                fmt_time(s->job_eta, lt, sizeof(lt), s->lang_pt);
                size_t k = strlen(buf);
                snprintf(buf + k, sizeof(buf) - k, "  ·  %s %s", lt, s->lang_pt ? "restantes" : "left");
            }
        } else {
            snprintf(buf, sizeof(buf), "%.1f%%", frac * 100);
        }
        text(c, RX + 36, jy + 72, buf, 1, C_DIM, RW - 72);
    }

    /* footer */
    text(c, 80, 982, TX(s, S_FOOT), 1, C_DIM, UI_W - 160 - 380);
    fmt_time(s->uptime_s, a, sizeof(a), s->lang_pt);
    snprintf(buf, sizeof(buf), "%s %s", TX(s, S_UP), a);
    text_right(c, UI_W - 80, 982, buf, 1, C_DIM);
    if (s->upd) draw_update(c, s);
}
