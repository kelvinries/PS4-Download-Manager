/* PS4 Download Manager daemon -- step 3: the real download engine (same src/dl.c the app uses),
 * built as a standalone payload with the ps4-payload-dev/sdk toolchain instead of OpenOrbis, so it
 * can be loaded once through GoldHEN (see daemon/README.md) and keep the queue going from boot,
 * independent of whatever game is open.
 *
 * This is NOT the full app: no screen, no QR code, only a page to look at (:8132, src/view.c), no TorBox job management,
 * no PKG install, no "open a page link in the browser" -- just the plain HTTP(S) download queue
 * (dl.c), talking the same app<->daemon protocol (src/dl.c's g_is_daemon path, from 0.15.15/0.15.16)
 * so the app can still show and control the queue while this is the one actually downloading.
 *
 * State lives at /data/ps4dm -- the exact same folder the app uses -- because the heartbeat file,
 * the inbox/ folder and queue.json only work as a hand-off if both sides agree on where they are.
 */

#include "dl.h"
#include "crypt.h"
#include "auto.h"
#include "extract.h"
#include "fs.h"
#include "pkg_probe.h"
#include "pkg.h"
#include "http.h"
#include "log.h"
#include "settings.h"
#include "history.h"
#include "exhistory.h"
#include "view.h"
#include "ui_text.h"
#include "util.h"
#include "version.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define STATE_DIR "/data/ps4dm"

static volatile sig_atomic_t g_running = 1;

/* A file the daemon moved or deleted (an archive's parts, after an extraction with "delete after") */
static void path_changed(const char *from, const char *to)
{
    history_path_changed(from, to);
    settings_path_changed(from, to);
    exhist_path_changed(from, to);
}

static void on_signal(int sig)
{
    (void)sig;
    g_running = 0;
}

/* How much memory this process gets: the biggest single block from malloc and from mmap (each freed right away),
 * and how many 1 MB blocks malloc gives in all. Only logged, to size buffers and archive windows. */
static void memory_probe(void)
{
    size_t big_m = 0, big_p = 0;
    for (size_t mb = 1; mb <= 1024; mb *= 2) {
        void *p = malloc(mb << 20);
        if (!p) break;
        ((volatile char *)p)[0] = 1;
        free(p);
        big_m = mb;
    }
    for (size_t mb = 1; mb <= 1024; mb *= 2) {
        void *p = mmap(NULL, mb << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (p == MAP_FAILED) break;
        ((volatile char *)p)[0] = 1;
        munmap(p, mb << 20);
        big_p = mb;
    }
    void *blk[512];
    int n = 0;
    while (n < 512 && (blk[n] = malloc(1 << 20)) != NULL) n++;
    for (int i = 0; i < n; i++) free(blk[i]);
    log_line("daemon: memory: biggest malloc block %zu MB, biggest mmap block %zu MB, %d MB of 1 MB malloc blocks in all%s", big_m, big_p, n,
             n == 512 ? " (or more)" : "");
}

/* 0.16.14: reads for the sandboxed app what it cannot see itself (the USB and external drives) */
static int ask_apply(const char *what, const char *path, jb_t *out)
{
    char err[192] = "";
    if (!strcmp(what, "list")) {
        if (!fs_list_json(path, out, err, sizeof(err))) {
            jb_free(out);
            jb_init(out);
            jb_printf(out, "{\"ok\":false,\"error\":");
            jb_str(out, err[0] ? err : "cannot open the folder");
            jb_printf(out, "}");
        }
        return 1;
    }
    if (!strcmp(what, "pkglist")) {
        pkg_list_json(out);
        return 1;
    }
    if (!strcmp(what, "pkgmeta")) {
        pkg_meta_json(path, out);
        return 1;
    }
    return 0;
}

int main(void)
{
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);

    /* log_line() writes to stdout unconditionally, even before log_init() -- so this always shows up
     * over the loader's connection, which is the one piece of diagnosis that must never depend on the
     * state-dir file write actually working. */
    log_line("ps4dm-daemon: uid=%d gid=%d euid=%d egid=%d", (int)getuid(), (int)getgid(), (int)geteuid(),
              (int)getegid());

    /* what the daemon creates must stay writable by the sandboxed app, which renames and deletes it */
    umask(0);

    int rc_data = mkdir("/data", 0777);
    log_line("mkdir(/data) -> %d (errno=%d %s)", rc_data, errno, rc_data ? strerror(errno) : "-");
    int rc_state = mkdir(STATE_DIR, 0777);
    log_line("mkdir(%s) -> %d (errno=%d %s)", STATE_DIR, rc_state, errno, rc_state ? strerror(errno) : "-");
    /* The folder may already exist from the app's own earlier run, owned by whatever user that ran
     * as -- make sure *this* process, whichever user it is, can still create new files in it. */
    int rc_chmod = chmod(STATE_DIR, 0777);
    log_line("chmod(%s, 0777) -> %d (errno=%d %s)", STATE_DIR, rc_chmod, errno, rc_chmod ? strerror(errno) : "-");

    char log_path[300];
    snprintf(log_path, sizeof(log_path), "%s/daemon.txt", STATE_DIR);
    log_init(log_path);
    ui_lang_init(STATE_DIR); /* 0.16.54: reads the language the app recorded */
    log_thread_name("daemon-main");
    log_catch_crashes(ui_text(UI_CRASH));

    log_line("==================================================");
    log_line("ps4dm-daemon %s (build %d) starting, state at %s", PSDM_VERSION, PSDM_BUILD, STATE_DIR);
    memory_probe();

    if (!http_init()) log_line("daemon: the HTTP library did not start: downloads will fail");
    /* 0.15.33 (experimental): extractions relayed by a passive app run here too (daemon/README.md,
     * item 9). Same guards as the app: never touch a part that is still being downloaded. */
    fs_set_busy_check(dl_busy_path);
    fs_set_changed(path_changed);
    dl_set_extract_handler(extract_apply_json);
    dl_set_install_handler(pkg_install_apply_json);
    dl_set_selfupdate_handler(pkg_selfupdate_apply_json); /* 0.16.43, the update notice */
    dl_set_ask_handler(ask_apply);
    pkg_init(STATE_DIR); /* the icon cache the PKG search fills (0.16.26) */
    /* 0.15.80: "download, extract, install" -- never this app's own title id (installing over the running
     * app broke it, daemon/README.md item 11) */
    auto_init(pkg_install_apply_json, pkg_install_busy, "BREW00084");
    auto_set_state_dir(STATE_DIR);
    dl_set_done_handler(auto_on_download);
    extract_set_done_hook(auto_on_extracted);
    pkg_install_init(STATE_DIR);
    settings_init(STATE_DIR);
    history_init(STATE_DIR);
    exhist_init(STATE_DIR); /* it was missing: what this service extracted never reached the extraction history */
    dl_daemon_mode();
    if (!dl_init(STATE_DIR)) {
        log_line("daemon: the download queue did not start, giving up");
        log_close();
        return 1;
    }
    /* dl_init() creates state_dir/inbox if it was missing, but if the app created it earlier (the
     * common case -- it exists from before this daemon ever ran), it's owned by whatever user *that*
     * was, same story as state_dir itself above. Deleting a file only needs write access to its
     * *directory*, not the file -- so an inbox/ this process can read but not write to means every
     * relayed command gets applied over and over, once per 250ms tick, forever, because unlink() on
     * the processed file silently fails every time. Confirmed on console 08/12: the first real-world
     * passive-mode relay test added the same download 10 times before anyone noticed. */
    char inbox_path[300];
    snprintf(inbox_path, sizeof(inbox_path), "%s/inbox", STATE_DIR);
    int rc_chmod_inbox = chmod(inbox_path, 0777);
    log_line("chmod(%s, 0777) -> %d (errno=%d %s)", inbox_path, rc_chmod_inbox, errno,
              rc_chmod_inbox ? strerror(errno) : "-");
    log_line("daemon: started, queue running");
    if (!view_start(STATE_DIR)) log_line("daemon: the following page did not start (downloads go on)");
    if (!bgft_heap_reserve()) log_line("daemon: WARNING no memory kept for installs");
    log_line("daemon: HTTPS decryption %s", crypt_hw_active() ? "by the CPU's AES-NI/PCLMUL instructions (same answer as the software, checked)" : "in software");

    /* 0.15.36 (experimental, diagnostic only): if someone dropped state_dir/pkg_probe.txt over FTP,
     * walk the PKG-install path once and log where it stops -- see src/pkg_probe.c and README item 11.
     * A no-op (and silent) when that file is absent, which is the normal case. */
    pkg_probe_run(STATE_DIR);

    char takeover_path[300];
    snprintf(takeover_path, sizeof(takeover_path), "%s/daemon.takeover", STATE_DIR);
    char fsjob_path[300];
    snprintf(fsjob_path, sizeof(fsjob_path), "%s/fsjob.json", STATE_DIR);
    fs_job_write_file(fsjob_path); /* clear any stale job left from a previous run */
    long long last_ended = 0;
    char space_path[300];
    snprintf(space_path, sizeof(space_path), "%s/space.json", STATE_DIR);
    fs_space_write_file(space_path); /* drive sizes, read unsandboxed -- the app's statfs is refused */
    {
        char old_catch[300]; /* 0.16.33: the browser "catch" (OrbisWeb) is gone; its last state file too */
        snprintf(old_catch, sizeof(old_catch), "%s/catch.json", STATE_DIR);
        unlink(old_catch);
    }
    int jtick = 0, had_job = 0, stick = 0;
    while (g_running) {
        sleep_ms(250);
        auto_tick();
        if (++stick >= 8) { /* ~1x/2s, republish the drive sizes so the app shows space in near real time */
            stick = 0;
            fs_space_write_file(space_path);
            /* settings changed on the page (in the app) reach the downloads here, not at the next start (0.16.30) */
            settings_refresh();
        }
        /* ~1x/s, publish the running job (or its final state once) so a passive app can show the bar
         * for work this daemon is doing -- e.g. a handed-over extraction (daemon/README.md item 11). */
        if (++jtick >= 4) {
            jtick = 0;
            if (fs_job_running()) {
                fs_job_write_file(fsjob_path);
                had_job = 1;
            }
        }
        /* The final done/failed/cancelled state, every time a job ends -- checked every tick (250 ms), not
         * only after a job was seen running: a delete of one file takes milliseconds, ended between two
         * looks, its result never reached the page and the folder kept showing the file (0.16.17). A refused
         * relayed job (fs_job_refused) ends the same way. */
        {
            long long ended = fs_job_ended_at();
            if (ended && (ended != last_ended || had_job)) {
                fs_job_write_file(fsjob_path);
                last_ended = ended;
                had_job = 0;
            }
        }
        /* A newer daemon was just loaded and found this one already alive -- see
         * daemon_request_takeover() in src/dl.c. Sending a new payload never replaces this process
         * (confirmed on hardware 08/12: it just runs alongside it), so without this check the only
         * way to hand the active role to the new one would be rebooting the whole console. Stepping
         * down here means falling through to the exact same clean shutdown below as a normal
         * SIGINT/SIGTERM would. */
        struct stat ts;
        if (stat(takeover_path, &ts) == 0) {
            /* Never step down in the middle of a PKG install -- that killed the install and corrupted
             * the app on 09/12 (daemon/README.md item 11). The guard auto-clears if the install hangs
             * past the watchdog, so this can never wedge the daemon forever. */
            if (pkg_probe_install_busy()) {
                static int said;
                if (!said) {
                    said = 1;
                    log_line("daemon: a takeover was asked for, but a PKG install is running -- holding it off "
                             "until the install finishes");
                }
                continue;
            }
            log_line("daemon: a newer daemon asked to take over, stepping down");
            unlink(takeover_path);
            break;
        }
    }

    log_line("daemon: stopping");
    view_stop();
    dl_stop();
    fs_stop(); /* cancels a running extraction (its .extracting folder is removed by the job itself) */
    log_line("daemon: stopped");
    log_close();
    return 0;
}
