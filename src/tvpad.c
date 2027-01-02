#include "tvpad.h"
#include "theme.h"
#include "ui_text.h"

#include "log.h"
#include "screen.h"
#include "update.h"
#include "util.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_usable;
static char g_dismissed[24];
static volatile int g_run;
static pthread_t g_th;
static int g_started;
static int g_scroll, g_scroll_max;
static int g_apoio; /* the support window is open */
static volatile int g_rstick_y = 128; /* the right stick, up/down: 0 top, 128 centre, 255 bottom */

int tvpad_scroll(void)
{
    pthread_mutex_lock(&g_lock);
    int v = g_scroll;
    pthread_mutex_unlock(&g_lock);
    return v;
}

void tvpad_scroll_max(int max)
{
    pthread_mutex_lock(&g_lock);
    g_scroll_max = max < 0 ? 0 : max;
    if (g_scroll > g_scroll_max) g_scroll = g_scroll_max;
    pthread_mutex_unlock(&g_lock);
}

static void scroll_by(int d)
{
    pthread_mutex_lock(&g_lock);
    g_scroll += d;
    if (g_scroll > g_scroll_max) g_scroll = g_scroll_max;
    if (g_scroll < 0) g_scroll = 0;
    pthread_mutex_unlock(&g_lock);
}

/* Pix is only for Brazil, so the support is on the TV only in Portuguese (Kelvin, 01/01/2027) */
static int apoio_lang(void) { return !strcmp(ui_lang_code(), "pt") && theme_get() != THEME_ANIME; } /* nor in the theme with other people's characters */

int tvpad_apoio(void)
{
    pthread_mutex_lock(&g_lock);
    int v = g_usable && apoio_lang() ? 1 + g_apoio : 0;
    pthread_mutex_unlock(&g_lock);
    return v;
}

static void apoio(int on, const char *why)
{
    pthread_mutex_lock(&g_lock);
    int was = g_apoio;
    g_apoio = on;
    pthread_mutex_unlock(&g_lock);
    if (was != on) log_line("tvpad: the support window %s (%s)", on ? "opens" : "closes", why);
}

void tvpad_view(char *dismissed, size_t n, int *usable)
{
    pthread_mutex_lock(&g_lock);
    if (dismissed && n) snprintf(dismissed, n, "%s", g_dismissed);
    if (usable) *usable = g_usable;
    pthread_mutex_unlock(&g_lock);
}

static void dismiss(const char *ver)
{
    pthread_mutex_lock(&g_lock);
    snprintf(g_dismissed, sizeof(g_dismissed), "%s", ver);
    pthread_mutex_unlock(&g_lock);
    log_line("tvpad: O pressed: the update card for %s is hidden on the TV (the page still offers it)", ver);
}

/* What the card does when X is pressed, for the update state st (see upd_screen_view) */
static void cross(int st, const char *ver)
{
    char err[192] = "";
    if (st == 1 || st == 5) {
        log_line("tvpad: X pressed: downloading the update %s", ver);
        if (!upd_download(err, sizeof(err))) log_line("tvpad: the download did not start: %s", err);
    } else if (st == 3) {
        /* no "install now?" step (Kelvin, 17/12): the card already says the app closes and comes back updated */
        log_line("tvpad: X pressed: installing %s", ver);
        if (!upd_install(err, sizeof(err))) log_line("tvpad: the install did not start: %s", err);
    }
}

static void circle(int st, const char *ver)
{
    (void)st;
    dismiss(ver);
}

#if defined(PS4DM_ORBIS) && defined(PS4DM_PAD)
#include <orbis/Pad.h>
#include <orbis/UserService.h>

/* 0.0.118: the user, for the daemon's installs when it cannot ask (src/pkg_probe.c). 0.0.119: written when the app starts --
 * the controller is only opened for the update card, so the file was hardly ever there */
static void keep_user(int32_t user)
{
    static int32_t kept = -1;
    if (user <= 0 || user == kept) return;
    FILE *f = fopen("/data/ps4dm/user_id", "w");
    if (!f) return;
    fprintf(f, "%d\n", (int)user);
    fclose(f);
    kept = user;
}

static void keep_user_at_start(void)
{
    int32_t user = -1;
    sceUserServiceInitialize(NULL);
    int r = sceUserServiceGetInitialUser(&user);
    if (r == 0) keep_user(user);
    log_line("tvpad: user for the installs: 0x%x, id %d", (unsigned)r, (int)user);
}

static int open_pad(void)
{
    static int said;
    int32_t user = -1;
    int r1 = sceUserServiceInitialize(NULL); /* 0x80960003 when the app already did it: fine */
    int r2 = scePadInit();
    int r3 = sceUserServiceGetInitialUser(&user);
    int h = r3 == 0 ? scePadOpen(user, 0, 0, NULL) : -1;
    if (r3 == 0) keep_user(user);
    if (h >= 0 || !said) {
        log_line("tvpad: controller %s (userservice 0x%x, pad init 0x%x, user 0x%x id %d, handle %d)", h >= 0 ? "open" : "NOT open",
                 (unsigned)r1, (unsigned)r2, (unsigned)r3, (int)user, h);
        said = 1;
    }
    return h;
}

/* buttons held now, -1 when the controller cannot be read */
static long read_buttons(int h)
{
    OrbisPadData d;
    memset(&d, 0, sizeof(d));
    if (scePadReadState(h, &d) != 0 || !d.connected) return -1;
    g_rstick_y = d.rightStick.y;
    return (long)d.buttons;
}
#define B_CROSS  ORBIS_PAD_BUTTON_CROSS
#define B_CIRCLE ORBIS_PAD_BUTTON_CIRCLE
#define B_TRI    ORBIS_PAD_BUTTON_TRIANGLE
#define B_UP     ORBIS_PAD_BUTTON_UP
#define B_DOWN   ORBIS_PAD_BUTTON_DOWN
#define HAVE_PAD 1
#else
#define HAVE_PAD 0
#define B_CROSS  0x4000
#define B_CIRCLE 0x2000
#define B_TRI    0x1000
#define B_UP     0x0010
#define B_DOWN   0x0040
#endif

static void *pad_main(void *arg)
{
    (void)arg;
    log_thread_name("tvpad");
    int h = -1, tries = 0, fresh = 1;
    long prev = 0;
    long long next_try = 0, quiet = 0, held_since = 0, next_rep = 0, look = 0, opened = 0;
    int hidden = 0;
#if HAVE_PAD
    keep_user_at_start();
#endif
    while (g_run) {
        char ver[24];
        int st = upd_screen_view(ver, sizeof(ver), NULL, 0, NULL, 0);
        char gone[24];
        tvpad_view(gone, sizeof(gone), NULL);
        int wants = (st == 1 || st == 3 || st == 5) && strcmp(ver, gone) != 0;
        if (!wants) {
            if (!fresh) scroll_by(-100000); /* the next card starts at the top */
            fresh = 1;
        } else apoio(0, "the update card");
#if HAVE_PAD
        long long now = now_ms();
        if (!wants && now >= look) { /* behind a game or the PS4's menu the controller is not ours: not read at all */
            look = now + 500;
            hidden = screen_hidden();
        }
        if (!wants && hidden) {
            prev = -1; /* what is held when the app comes back does not count */
            sleep_ms(300);
            continue;
        }
        if (h < 0) {
            if (tries < 6 && now >= next_try) {
                h = open_pad();
                tries++;
                next_try = now + 10000;
                pthread_mutex_lock(&g_lock);
                g_usable = h >= 0;
                pthread_mutex_unlock(&g_lock);
            }
            if (h < 0) {
                sleep_ms(300);
                continue;
            }
        }
        long b = read_buttons(h);
        if (b < 0) {
            sleep_ms(100);
            continue;
        }
        long pressed = b & ~prev;
        prev = b;
        if (!wants) { /* the app's own screen: only Triangle, and Circle to close */
            if (!apoio_lang()) { /* no line and no window in this language: the button does nothing */
                apoio(0, "the language");
                prev = -1;
                sleep_ms(300);
                continue;
            }
            int open = tvpad_apoio() == 2;
            if (pressed & B_TRI) { apoio(!open, "Triangle"); opened = now; }
            else if (open && (pressed & B_CIRCLE)) apoio(0, "Circle");
            else if (open && now - opened > 180000) apoio(0, "3 minutes");
            sleep_ms(50);
            continue;
        }
        if (fresh) { /* the card just came up: a button already held does not count */
            fresh = 0;
            quiet = now + 400;
        } else if (now >= quiet && (pressed & B_CROSS)) {
            cross(st, ver);
            quiet = now_ms() + 800;
        } else if (now >= quiet && (pressed & B_CIRCLE)) {
            circle(st, ver);
            quiet = now_ms() + 800;
        } else if (b & (B_UP | B_DOWN)) { /* a press moves one line; held, it keeps going */
            int d = b & B_DOWN ? 1 : -1;
            if (pressed & (B_UP | B_DOWN)) {
                scroll_by(d);
                held_since = now;
                next_rep = now + 350;
            } else if (held_since && now >= next_rep) {
                scroll_by(d);
                next_rep = now + 90;
            }
        } else {
            held_since = 0;
            /* 0.16.52 (Kelvin): the right stick scrolls too, faster the further it is pushed */
            int dy = g_rstick_y - 128, a = dy < 0 ? -dy : dy;
            if (a > 48 && now >= next_rep) {
                scroll_by(dy > 0 ? 1 : -1);
                next_rep = now + (a > 110 ? 70 : a > 80 ? 140 : 260);
            }
        }
        sleep_ms(50);
#else
        (void)h; (void)tries; (void)fresh; (void)prev; (void)look; (void)opened; (void)hidden; (void)next_try; (void)quiet; (void)held_since; (void)next_rep;
        sleep_ms(300);
#endif
    }
#if HAVE_PAD
    if (h >= 0) scePadClose(h);
#endif
    return NULL;
}

void tvpad_start(void)
{
#if !HAVE_PAD && !defined(PS4DM_ORBIS)
    /* a PC: no controller; PS4DM_TV_PAD=1 draws the button hints for a look */
    g_usable = getenv("PS4DM_TV_PAD") != NULL;
    return;
#endif
    g_run = 1;
    if (thread_start(&g_th, pad_main, NULL, "tvpad")) g_started = 1;
    else g_run = 0;
}

void tvpad_stop(void)
{
    g_run = 0;
    if (g_started) {
        pthread_join(g_th, NULL);
        g_started = 0;
    }
}

/* the PC build keeps these referenced */
void tvpad_test_press(int cross_btn)
{
    char ver[24];
    int st = upd_screen_view(ver, sizeof(ver), NULL, 0, NULL, 0);
    if (cross_btn) cross(st, ver);
    else circle(st, ver);
}
