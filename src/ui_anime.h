/* The TV in the anime theme (web/tema-anime.css), after the model Kelvin approved on 01/01/2027 (assets/intro-src/maquetes-tv/troca-vidro): five
 * fighters who reach their best form as the download goes on. The scene moves and is recorded (src/filme.c, played by src/tvfilme.c): here are only
 * the words and the code, drawn over what ui_anime_back says. Letters: Saira, slanted. Included by ui.c for UI_THEME 1. */
#include "tvfilme.h"
#include "ui_cena.h"
#define WARM 0xffdf74
#define SOFT 0xfff0d8
static const uint32_t STATE_COL[5] = { 0xe8dcc8, 0xffdf74, 0xf0dcb4, 0xffb0a0, 0xb4f0b4 };

const uint32_t *ui_anime_pic; /* the picture behind the words, or NULL: one colour */
uint32_t ui_anime_col = 0xff1c1018u;

/* where a fighter's feet are at the start and at the end: the other downloads' names go under them */
static const short FEET[4][2] = { { 711, 530 }, { 938, 808 }, { 1472, 1428 }, { 1696, 1704 } };

static void draw_main_new(uint32_t *px, int pitch, const ui_state_t *s)
{
    static char sub[5][256], right[5][40], name[200];
    row_t row[5];
    hero_t h;
    int kind[5], rows;
    char buf[256], num[24];
    const int n = make_rows(s, row, sub, right, name, &rows);
    const char *const warn = warning(s);
    for (int i = 0; i < n; i++) { row[i].sub = sub[i]; row[i].right = right[i]; kind[i] = row[i].kind; }
    const int hero = featured(kind, n);
    for (int y = 0; y < UI_H; y++) {
        if (ui_anime_pic) memcpy(px + (size_t)y * pitch, ui_anime_pic + (size_t)y * UI_W, UI_W * 4);
        else for (int x = 0; x < UI_W; x++) px[(size_t)y * pitch + x] = ui_anime_col;
    }
    cv_t cv = { px, pitch }, *c = &cv;
    if (s->have_ip) fill_round(c, 96, 622, 200, 200, 16, 0xffffff, 255);

    say(96, 84, TX(s, S_TITLE), SAIRA_600, 30, 0, SOFT, LEFT, 0);
    if (n == 0) {
        say_lines(96, 300, TX(s, S_NONE), SAIRA_600, 58, 0xffffff, LEFT, 480, 3, 66);
        say_lines(97, 300 + 66 * 2 + 20, TX(s, S_NONE2), SAIRA_400, 30, SOFT, LEFT, 470, 3, 40);
    } else {
        const row_t *r = &row[hero];
        hero_words(s, r, hero, rows, &h);
        int y = 402;
        if (!r->no_pct) {
            snprintf(num, sizeof(num), "%d", (int)(cl1((float)r->frac) * 100));
            const float e = say(92, 312, num, SAIRA_800, 196, -6, 0xffffff, LEFT, 0);
            say(e + 16, 312, "%", SAIRA_400, 98, 0, 0xffffff, LEFT, 0);
        } else y = 262;
        say(96, y, r->name, SAIRA_600, 34, 0, 0xffffff, LEFT, 440);
        say_lines(96, y + 50, h.now, SAIRA_400, 32, h.running ? WARM : STATE_COL[r->kind], LEFT, 460, h.more[0] || h.size[0] ? 1 : 2, 38);
        if (h.more[0]) say_lines(96, y + 92, h.more, SAIRA_400, 28, SOFT, LEFT, 470, 3, 34);
        else say(96, y + 94, h.size, SAIRA_400, 28, 0, 0xffffff, LEFT, 440);
        /* the others: each under a fighter */
        float p = cl1((float)r->frac);
        p = p * p * (3 - 2 * p);
        for (int i = 0, k = 0; i < n; i++) {
            const row_t *o = &row[i];
            if (i == hero) continue;
            const float x = FEET[k][0] + (FEET[k][1] - FEET[k][0]) * p;
            k++;
            say(x, 968, row_name(s, o), SAIRA_600, 26, 0, 0xffffff, MIDDLE, 210);
            row_words(s, o, i, rows, buf, sizeof(buf));
            if (!o->no_pct && o->kind != 4 && o->kind != 3) { snprintf(num, sizeof(num), "%d%%", (int)(o->frac * 100)); say(x, 1002, num, SAIRA_600, 28, 0, STATE_COL[o->kind], MIDDLE, 0); }
            else say(x, 1002, buf, SAIRA_400, 26, 0, STATE_COL[o->kind], MIDDLE, 214);
        }
    }

    /* how to open the page: under the percent, above the advice */
    if (s->have_ip) {
        scene_qr(c, s, 96, 622, 200);
        snprintf(buf, sizeof(buf), "%s:%d", s->ip, s->port);
        say(96, 861, NX(s, N_OPEN), SAIRA_600, 28, 0, 0xffffff, LEFT, 0);
        say(96, 898, buf, SAIRA_400, 28, 0, SOFT, LEFT, 0);
    }
    if (s->pin[0]) say(s->have_ip ? 322 : 96, s->have_ip ? 744 : 700, s->pin, SAIRA_700, 60, 0, WARM, LEFT, 0);

    /* the advice (or what a password is needed for), the network and the space */
    const char *l = TX(s, S_REST);
    for (int i = 0; i < n; i++) if (i != hero && row[i].no_pct && row[i].kind == 2) l = row[i].sub;
    say_lines(96, 957, l, SAIRA_400, 25, WARM, LEFT, 310, 2, 30);
    buf[0] = 0;
    if (s->link >= 0 && s->have_ip) snprintf(buf, sizeof(buf), "%s", s->link != 1 ? (s->lang == 1 ? "Cabo" : s->lang == 2 ? "Kablo" : "Cable") : s->ssid[0] ? type_fit(s->ssid, SAIRA_400, 28, 0, 150, name, sizeof(name)) : "Wi-Fi");
    else if (!s->have_ip) snprintf(buf, sizeof(buf), "%s", TX(s, S_OFFLINE));
    if (s->disk_total > 0) {
        const char *u = amount((double)s->disk_free, s->lang, num, sizeof(num));
        const size_t k = strlen(buf);
        snprintf(buf + k, sizeof(buf) - k, "%s%s %s %s", k ? " · " : "", num, u, NX(s, N_FREE));
    }
    say(96, 1026, buf, SAIRA_400, 28, 0, s->disk_total > 0 && s->disk_free < s->disk_total / 10 ? WARM : 0xffffff, LEFT, 0);
    if (warn) say_lines(620, 1036, warn, SAIRA_600, 27, 0xffc4ba, LEFT, 1204, 1, 32);
    words_out(c, 0x140810, 300);
}
