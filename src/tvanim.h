#ifndef PS4DM_TVANIM_H
#define PS4DM_TVANIM_H
#include "ui.h"

/* The lights that run on the TV while something downloads (ui_anim), at the TV's own pace. The whole picture is still made only when
 * something changed, twice a second at most, by another thread and in plain memory; the video memory gets the lines that changed and the
 * points the lights are on. */
typedef struct {
    void (*collect)(ui_state_t *s); /* what to show now */
    void (*flip)(int buf);          /* sends a buffer to the TV */
    void (*flipped)(void);          /* waits until it is there */
    int (*hidden)(void);            /* 1: the PS4's menu is over the app, the lights can rest */
    void (*stage)(const char *what);
    volatile int *run;
    uint32_t *addr[2];
} tvanim_t;

/* st: what is on the TV now, in buffer cur. Returns at once when nothing moves; else when nothing moves any more. Returns the buffer shown
 * last; *played: the picture is old, draw again */
int tvanim_run(const tvanim_t *t, const ui_state_t *st, int cur, int *played);
#endif
