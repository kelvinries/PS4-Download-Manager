#include "tvanim.h"

#include "log.h"
#include "tvpad.h"
#include "util.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define PACE 16.683 /* ms between two pictures of the TV */

typedef struct {
    const tvanim_t *t;
    uint32_t *pic[2];
    ui_anim_t *an[2];
    ui_state_t *st, *next;
    uint8_t rows[UI_H]; /* the lines that differ between the two pictures */
    int whole;
    int ready, shown, stop, over, hidden; /* shared, read and written whole */
} run_t;

#define GET(v) __atomic_load_n(&(v), __ATOMIC_ACQUIRE)
#define SET(v, x) __atomic_store_n(&(v), (x), __ATOMIC_RELEASE)

/* makes the whole pictures, one behind the other */
static void *maker(void *arg)
{
    run_t *r = arg;
    while (!GET(r->stop)) {
        for (int i = 0; i < 10 && !GET(r->stop) && tvpad_apoio() == r->st->apoio; i++) sleep_ms(50);
        SET(r->hidden, r->t->hidden());
        r->t->collect(r->next);
        if (!memcmp(r->next, r->st, sizeof(*r->st))) continue;
        while (GET(r->shown) != r->ready && !GET(r->stop)) sleep_ms(4); /* the other picture is still in use */
        if (GET(r->stop)) break;
        const int k = r->ready ^ 1;
        ui_state_t *s = r->next;
        r->next = r->st;
        r->st = s;
        int moves = 0;
        if (s->theme == r->next->theme && !s->upd && s->apoio != 2) {
            ui_draw(r->pic[k], UI_W, s);
            moves = ui_anim(s, r->an[k], r->an[k ^ 1]);
        }
        if (!moves) break; /* it ended, or another look: the usual way goes on */
        r->whole = moves == 2;
        for (int y = 0; y < UI_H; y++) r->rows[y] = memcmp(r->pic[0] + (size_t)y * UI_W, r->pic[1] + (size_t)y * UI_W, UI_W * 4) != 0;
        SET(r->ready, k);
    }
    SET(r->over, 1);
    return NULL;
}

int tvanim_run(const tvanim_t *t, const ui_state_t *st, int cur, int *played)
{
    *played = 0;
    if ((st->theme != 2 && st->theme != 4 && st->theme != 5) || st->upd || st->apoio == 2 || (!st->active_dl && !st->job_present && !st->inst_present)) return cur;
    run_t *r = calloc(1, sizeof(*r));
    ui_anim_was_t *was = calloc(2, sizeof(*was));
    const size_t bytes = (size_t)UI_W * UI_H * 4;
    int ok = r && was;
    for (int i = 0; ok && i < 2; i++) ok = (r->pic[i] = malloc(bytes)) && (r->an[i] = calloc(1, sizeof(ui_anim_t)));
    ok = ok && (r->st = malloc(sizeof(*st))) && (r->next = malloc(sizeof(*st)));
    pthread_t th;
    if (ok) {
        r->t = t;
        memcpy(r->st, st, sizeof(*st));
        ui_draw(r->pic[0], UI_W, st);
        ok = ui_anim(st, r->an[0], NULL) && thread_start(&th, maker, r, "tv picture");
    }
    if (ok) {
        uint8_t need[2][UI_H];
        int whole[2] = { 1, 1 }, at = 0, late = 0;
        long n = 0, took = 0, worst = 0;
        double clock = (double)now_ms(), t_sent = 0;
        const long long t_start = now_ms();
        memset(need, 0, sizeof(need));
        *played = 1;
        while (*t->run && !GET(r->over)) {
            t->stage("moving the lights");
            t->flipped();
            const int fresh = GET(r->ready) != at;
            if (GET(r->hidden) && !fresh) { sleep_ms(100); clock = (double)now_ms(); continue; }
            double now = (double)now_ms();
            if (now - t_sent < 12) { sleep_ms((int)(13 - (now - t_sent))); now = (double)now_ms(); } /* a TV that does not say when */
            int steps = (int)((now - clock) / PACE + 0.5); /* the lights go by the TV's pictures, not by this clock's small steps */
            if (steps > 1 && n) late++;
            clock = steps > 30 ? now : clock + (steps < 1 ? 1 : steps) * PACE;
            const long long t0 = now_ms();
            if (fresh) {
                for (int b = 0; b < 2; b++) { whole[b] |= r->whole; for (int y = 0; y < UI_H; y++) need[b][y] |= r->rows[y]; }
                at ^= 1;
                SET(r->shown, at);
            }
            cur ^= 1;
            if (whole[cur]) {
                memcpy(t->addr[cur], r->pic[at], bytes);
                memset(&was[cur], 0, sizeof(was[cur]));
            } else
                for (int y = 0; y < UI_H; y++) if (need[cur][y]) memcpy(t->addr[cur] + (size_t)y * UI_W, r->pic[at] + (size_t)y * UI_W, UI_W * 4);
            whole[cur] = 0;
            memset(need[cur], 0, UI_H);
            ui_anim_draw(r->an[at], r->pic[at], t->addr[cur], &was[cur], (long long)clock);
            const long ms = (long)(now_ms() - t0);
            took += ms;
            if (ms > worst) worst = ms;
            t_sent = (double)now_ms();
            t->flip(cur);
            n++;
            if (n == 3600) log_line("screen: the lights move: %ld pictures in %lld s, %.1f ms each, the slowest %ld, %d late", n, (now_ms() - t_start) / 1000, (double)took / n, worst, late);
        }
        SET(r->stop, 1);
        pthread_join(th, NULL);
        log_line("screen: the lights stopped after %ld pictures in %lld s, %.1f ms each, the slowest %ld, %d late", n, (now_ms() - t_start) / 1000, n ? (double)took / n : 0.0, worst, late);
        t->flipped();
    }
    for (int i = 0; r && i < 2; i++) { free(r->pic[i]); free(r->an[i]); }
    if (r) { free(r->st); free(r->next); }
    free(r);
    free(was);
    return cur;
}
