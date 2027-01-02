/* The Anime theme's TV on a PC: plays the recorded scene as the console does, with downloads that go on, and saves pictures.
 *   anime_tv <folder for the pictures> <language 0 en 1 pt 2 tr>
 * Build: see the line in tests/anime_tv.sh */
#include "tvfilme.h"
#include "theme.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile int run = 1;
static int lang, frame, hid, kind;
static long long t0;
static uint32_t *buf[2];
static const char *dir;
static void save(const char *n, const uint32_t *p)
{
    char b[300];
    snprintf(b, sizeof(b), "%s/%s.ppm", dir, n);
    FILE *f = fopen(b, "wb");
    fprintf(f, "P6 %d %d 255\n", UI_W, UI_H);
    for (int i = 0; i < UI_W * UI_H; i++) { fputc(p[i] >> 16 & 255, f); fputc(p[i] >> 8 & 255, f); fputc(p[i] & 255, f); }
    fclose(f);
}
static void state(ui_state_t *s)
{
    static const char *const N[5] = { "Jogo-de-exemplo_CUSA00000_v1.00.pkg", "DLC-de-exemplo.pkg", "Atualizacao-de-exemplo.part01.rar", "Trilha-sonora.zip", "Jogo-pequeno.pkg" };
    memset(s, 0, sizeof(*s));
    s->lang = lang; s->theme = THEME_ANIME; s->have_ip = 1; s->port = 8130; strcpy(s->ip, "192.168.1.80"); strcpy(s->version, "0.0.160");
    s->link = 0; s->disk_free = 312000000000LL; s->disk_total = 1000000000000LL;
    if (kind == 1) return;
    const double p = (double)(now_ms() - t0) / 1000 * .03 + .02;
    s->n_dl = kind == 2 ? 5 : 1; s->total_dl = s->n_dl; s->active_dl = 1;
    for (int i = 0; i < s->n_dl; i++) {
        ui_dl_t *d = &s->dl[i];
        strcpy(d->name, N[i]);
        d->state = i == 0 ? 0 : i == 2 ? 4 : i == 3 ? 3 : i == 1 ? 2 : 1;
        d->size = 27600000000LL; d->done = (long long)((i ? .43 : p > 1 ? 1 : p) * 27.6e9); d->speed = i ? 0 : 44.3e6; d->eta = i ? -1 : 312;
    }
}
static void collect(ui_state_t *s) { state(s); if (now_ms() - t0 > 9000) s->upd = 1; }
static void flip(int b)
{
    char n[40];
    if (frame == 1 || frame == 70 || frame == 140) { snprintf(n, sizeof(n), "tv-%d-%d-%03d", lang, kind, frame); save(n, buf[b]); }
    frame++;
}
static void flip_intro(int b)
{
    char n[40];
    if (frame == 60 || frame == 120 || frame == 179) { snprintf(n, sizeof(n), "intro-%d-%03d", lang, frame); save(n, buf[b]); }
    frame++;
}
static void flipped(void) {}
static int hidden(void) { return hid; }
static void stage(const char *w) { (void)w; }
static void first(void *a) { (void)a; printf("the intro's first picture\n"); }
int main(int c, char **v)
{
    if (c != 3) return 2;
    dir = v[1]; lang = atoi(v[2]);
    for (int i = 0; i < 2; i++) buf[i] = calloc(UI_W * UI_H, 4);
    tvanim_t t = { collect, flip_intro, flipped, hidden, stage, &run, { buf[0], buf[1] } };
    int shown = 0, played = 0, bad = 0;
    int cur = tvfilme_intro(&t, lang == 1 ? 0 : lang == 0 ? 1 : 2, 0, first, NULL, &shown);
    printf("intro: %d pictures\n", shown);
    if (shown != 180) bad = 1;
    ui_state_t *s = malloc(sizeof(*s));
    for (kind = lang == 1 ? 0 : 1; kind < 3; kind += lang == 1 ? 2 : 1) {
        frame = 0; t0 = now_ms();
        state(s);
        tvfilme_still(s);
        ui_draw(buf[cur ^= 1], UI_W, s);
        t.flip = flip;
        long long a = now_ms();
        cur = tvfilme_run(&t, s, cur, &played);
        printf("kind %d: played %d, %d pictures in %lld ms\n", kind, played, frame, now_ms() - a);
        if (!played || frame < 100) bad = 1;
    }
    collect(s);
    strcpy(s->upd_ver, "0.0.161");
    ui_draw(buf[0], UI_W, s);
    save(lang == 1 ? "card-1" : lang ? "card-2" : "card-0", buf[0]);
    tvfilme_end();
    printf(bad ? "anime_tv: FAILED\n" : "anime_tv: ok\n");
    return bad;
}
