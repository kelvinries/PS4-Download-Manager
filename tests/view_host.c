/* The background service's following page (src/view.c) on the PC, for tests/view_e2e.sh: what daemon/ps4dm-daemon/main.c
 * starts, without the console-only parts. view_host <state dir> */
#include "dl.h"
#include "exhistory.h"
#include "fs.h"
#include "history.h"
#include "http.h"
#include "log.h"
#include "pkg.h"
#include "settings.h"
#include "ui_text.h"
#include "util.h"
#include "view.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

static volatile sig_atomic_t g_go = 1;
static void stop(int s) { (void)s; g_go = 0; }

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    char p[300];
    signal(SIGTERM, stop);
    signal(SIGPIPE, SIG_IGN);
    snprintf(p, sizeof(p), "%s/..", argv[1]); /* <home>/ps4dm: the home is the only drive, as in the app */
    static char home[4096];
    if (!realpath(p, home)) return 2;
    const char *roots[] = { home };
    fs_set_roots(roots, 1);
    snprintf(p, sizeof(p), "%s/daemon.txt", argv[1]);
    log_init(p);
    ui_lang_init(argv[1]);
    http_init();
    pkg_init(argv[1]);
    settings_init(argv[1]);
    history_init(argv[1]);
    exhist_init(argv[1]);
    dl_daemon_mode();
    if (!dl_init(argv[1])) return 1;
    view_start(argv[1]);
    for (int i = 0; g_go; i++) {
        sleep_ms(250);
        if (i % 4 == 0) settings_refresh();
    }
    view_stop();
    dl_stop();
    return 0;
}
