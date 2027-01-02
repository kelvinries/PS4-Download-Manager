#ifndef PS4DM_UI_H
#define PS4DM_UI_H

#include <stdint.h>

/* The console's screen: what it shows, and a software renderer for it (no console calls in here, so the PC
 * can draw the same picture into a file). */
#define UI_W 1920
#define UI_H 1080
#define UI_ROWS 5

typedef struct {
    char name[128];
    int state; /* 0 running, 1 queued, 2 paused, 3 failed, 4 done, 5 TorBox getting it ready (6 sent to TorBox) */
    long long done, size;
    double speed;
    long long eta; /* seconds left, -1 unknown */
    char err[96];
} ui_dl_t;

typedef struct {
    int lang; /* 0 en, 1 pt, 2 tr */
    char version[16];
    char ip[48];
    int have_ip, port;
    int total_dl, active_dl;
    double total_speed;
    ui_dl_t dl[UI_ROWS];
    int n_dl;
    int job_present, job_state; /* state: 0 running, 1 done, 2 failed, 3 cancelled */
    char job_op[16], job_cur[128];
    long long job_done, job_total, job_eta; /* job_eta: seconds left, -1 when not known */
    /* 0.16.59: the PKG the PS4 is installing (the daemon's install.json): state 0 installing, 1 done, 2 failed; queued =
     * how many more wait their turn */
    int inst_present, inst_state, inst_pct, inst_queued;
    unsigned inst_err;
    long long inst_eta; /* seconds left, -1 not known */
    char inst_name[128];
    long long uptime_s;
    char pin[8];   /* the page code on the TV; "" when the page is open to all */
    int protected_page;
    long long disk_free, disk_total; /* the first drive whose size is known; 0 when it is not */
    int link;      /* the console's connection: -1 unknown, 0 cable, 1 Wi-Fi */
    char ssid[34]; /* the Wi-Fi network's name; "" for cable or unknown */
    /* the update card over the screen (0.16.50): 0 none, 1 a newer version, 2 downloading, 3 downloaded, 4 installing,
     * 5 an error; pad = the controller works (else: use the page) */
    int upd, upd_pad, upd_pct;
    char upd_ver[24], upd_err[96];
    /* 0.16.54: the background service's diagnosis (dl_daemon_diag) -- not OK: a line on the TV */
    int dm;
    /* the release's text on the card, like the page's (0.16.52), and how far it is scrolled with the d-pad */
    char upd_notes[8192];
    int upd_scroll;
    int theme; /* theme_get() */
    int apoio; /* support: 0 nothing (no controller, or not in Portuguese), 1 the small line, 2 its window is open (ui_apoio.h) */
#define UI_HIST 60
    float hist[UI_HIST]; /* the total speed, one a second, the newest last (themes only) */
} ui_state_t;

/* What moves between two pictures (src/ui_aurora.h, ui_ouro.h, ui_rubi.h; the other looks have none). ui_anim: right after ui_draw, by the same thread; 1 when
 * something moves, 2 when also where it moves is another than in old (then the picture has to be copied whole). ui_anim_draw: puts the
 * moving lights of the moment ms on dst (video memory: only written), which holds pic and the lights drawn there before (*was). */
#define UI_ANIM_MAX 90000
#define UI_ANIM_STEPS 1024
#define UI_ANIM_BITS 56
typedef struct {
    int path; /* which way the lights go; 0: nothing moves; 1000 and more: the ruby's petals, 2000 and more: the gold's sand */
    int from[UI_ANIM_STEPS + 1]; /* the points of each step along it */
    int at[UI_ANIM_MAX];
    uint16_t s[UI_ANIM_MAX];
    uint8_t a[UI_ANIM_MAX], glow[UI_ANIM_MAX];
} ui_anim_t;
typedef struct { uint8_t step[UI_ANIM_STEPS]; short x[UI_ANIM_BITS], y[UI_ANIM_BITS], w[UI_ANIM_BITS], h[UI_ANIM_BITS]; } ui_anim_was_t;
int ui_anim(const ui_state_t *s, ui_anim_t *a, const ui_anim_t *old);
void ui_anim_draw(const ui_anim_t *a, const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, long long ms);

/* Draws the whole screen into px (UI_W x UI_H, 0xAARRGGBB, pitch in pixels) */
void ui_draw(uint32_t *px, int pitch, const ui_state_t *s);

/* How many lines the release text takes on the card, and how many fit: the controller scrolls up to the difference */
int ui_notes_lines(const char *md);
#define UI_NOTES_ROWS 13

#endif
