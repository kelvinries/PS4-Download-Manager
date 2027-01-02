#include <pthread.h>
#include "dl.h"
#include "exhistory.h"
#include "fs.h"
#include "history.h"
#include "http.h"
#include "launcher.h"
#include "log.h"
#include "crypt.h"
#include "probe.h"
#include "pkg.h"
#include "screen.h"
#include "settings.h"
#include "torbox.h"
#include "theme.h"
#include "usage.h"
#include "ui_text.h"
#include "update.h"
#include "util.h"
#include "version.h"
#include "web.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <sys/time.h>
#include <unistd.h>

#ifdef PS4DM_SYSSVC
#include <stdint.h>
/* libSceSystemService (linked by tools/build-ps4.sh): "exit" closes the app the way the system expects */
int32_t sceSystemServiceLoadExec(const char *path, const char *args[]);
void sceSystemServicePowerTick(void); /* resets the automatic rest-mode timer (0.16.46) */
#endif

#ifdef __PROSPERO__
#include <dlfcn.h>
#include <ps5/kernel.h>
#include <sys/sysctl.h>
#endif

#define GAP_MS    3000
#define AWAKE_MS  25000

static char STATE_DIR[256], LOG_PATH[300], STOP_FLAG[300], PID_FILE[300];

static volatile sig_atomic_t g_running = 1;

/* 0.16.55: the firmware and whether it is a Pro, for the "This PS4" box and the "Send report" button (the
 * reports said only which CPU it was). sceKernelHasNeoMode() is 1 on a PS4 Pro's hardware. */
#ifdef PS4DM_APP
typedef struct { uint64_t size; char str[0x1C]; uint32_t ver; } psdm_sw_version_t;
int32_t sceKernelGetSystemSwVersion(psdm_sw_version_t *version);
int32_t sceKernelHasNeoMode(void);
#endif
static void system_info(void)
{
#ifdef PS4DM_APP
    psdm_sw_version_t v;
    memset(&v, 0, sizeof(v));
    v.size = sizeof(v);
    char line[160];
    if (sceKernelGetSystemSwVersion(&v) == 0 && v.ver) {
        char fw[12];
        snprintf(fw, sizeof(fw), "%x.%02x", (unsigned)(v.ver >> 24), (unsigned)((v.ver >> 16) & 0xFF));
        usage_firmware(fw);
        snprintf(line, sizeof(line), "Firmware: %x.%02x, console: %s", (unsigned)(v.ver >> 24), (unsigned)((v.ver >> 16) & 0xFF),
                 sceKernelHasNeoMode() ? "PS4 Pro" : "PS4 (Fat or Slim)");
    } else
        snprintf(line, sizeof(line), "Firmware: unknown, console: %s", sceKernelHasNeoMode() ? "PS4 Pro" : "PS4 (Fat or Slim)");
    log_line("main: %s", line);
    web_info_add(line);
#endif
}

static void *hw_check_main(void *arg)
{
    (void)arg;
    char line[512];
    crypt_hw_report(line, sizeof(line));
    log_line("cpu check: %s", line);
    log_line("cpu check: HTTPS decryption %s", crypt_hw_active() ? "by the CPU's AES-NI/PCLMUL instructions (same answer as the software, checked)" : "in software");
    char top[600];
    snprintf(top, sizeof(top), "cpu check: %s", line);
    web_info_add(top);
    snprintf(top, sizeof(top), "cpu check: HTTPS decryption %s",
             crypt_hw_active() ? "by the CPU's AES-NI/PCLMUL instructions (same answer as the software, checked)" : "in software");
    web_info_add(top);
    return NULL;
}

static void on_signal(int sig)
{
    (void)sig;
    g_running = 0;
}

/* A process's name, as the PS4 kernel lays out kinfo_proc (the offsets BlueBird uses). Returns 1 if read. */
static int process_name(pid_t pid, char *out, size_t n)
{
#ifdef __PROSPERO__
    static unsigned char buf[4096];
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid };
    size_t sz = sizeof(buf);
    if (sysctl(mib, 4, buf, &sz, NULL, 0) != 0 || sz < 447 + 20) return 0;
    snprintf(out, n, "%.19s", (const char *)buf + 447);
    return out[0] != 0;
#else
    (void)pid;
    (void)out;
    (void)n;
    return 0;
#endif
}

/* A copy already running is asked to stop with the flag file. If it is still there after 10 s, it
 * is ended by its pid, but only when that pid carries our own process name. */
static void replace_running_copy(void)
{
    int fd = open(STOP_FLAG, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) close(fd);
    int pfd = open(PID_FILE, O_RDONLY);
    if (pfd >= 0) {
        char buf[32];
        ssize_t r = read(pfd, buf, sizeof(buf) - 1);
        close(pfd);
        pid_t old = r > 0 ? (pid_t)atoi((buf[r] = 0, buf)) : 0;
        if (old > 1 && old != getpid() && kill(old, 0) == 0) {
            char mine[24] = "", theirs[24] = "";
            int named = process_name(getpid(), mine, sizeof(mine)) && process_name(old, theirs, sizeof(theirs));
            log_line("main: pid %d from the last run is alive (\"%s\", we are \"%s\")", (int)old, theirs, mine);
            if (named && strcmp(mine, theirs) == 0) {
                /* It saves its downloads before leaving: give it time */
                int t = 0;
                for (; t < 100 && kill(old, 0) == 0; t++) sleep_ms(100);
                if (kill(old, 0) == 0) {
                    log_line("main: the old copy did not stop in 10 s, ending it");
                    kill(old, SIGKILL);
                    sleep_ms(300);
                } else {
                    log_line("main: the old copy stopped after %d ms", t * 100);
                }
            } else {
                log_line("main: that pid is another process, left alone");
                sleep_ms(500);
            }
        }
    }
    unlink(STOP_FLAG);
    pfd = open(PID_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (pfd >= 0) {
        char buf[32];
        int n = snprintf(buf, sizeof(buf), "%d\n", (int)getpid());
        if (write(pfd, buf, (size_t)n) != n) log_line("main: pid file not written");
        close(pfd);
    }
}

/* /data/ps4dm on the console. A PC run (browser checks of the page) keeps everything in
 * $PS4DM_HOME, which is then its only drive. */
static void set_paths(void)
{
#if defined(__PROSPERO__) || defined(PS4DM_ORBIS)
    snprintf(STATE_DIR, sizeof(STATE_DIR), "/data/ps4dm");
    mkdir("/data", 0755);
#else
    const char *home = getenv("PS4DM_HOME");
    static char root[256];
    snprintf(root, sizeof(root), "%s", home && home[0] ? home : "/tmp/ps4dm-home");
    mkdir(root, 0755);
    const char *roots[] = { root };
    fs_set_roots(roots, 1);
    snprintf(STATE_DIR, sizeof(STATE_DIR), "%s/ps4dm", root);
#endif
    mkdir(STATE_DIR, 0755);
    snprintf(LOG_PATH, sizeof(LOG_PATH), "%s/ps4dm.txt", STATE_DIR);
    snprintf(STOP_FLAG, sizeof(STOP_FLAG), "%s/stop", STATE_DIR);
    snprintf(PID_FILE, sizeof(PID_FILE), "%s/ps4dm.pid", STATE_DIR);
}

static void trim_log(void)
{
    if (file_size_of(LOG_PATH) > LOG_MAX_BYTES) { /* not stat's st_size: wrong in the app (see pkg.c) */
        char old[320];
        snprintf(old, sizeof(old), "%s.old", LOG_PATH);
        rename(LOG_PATH, old);
    }
}

/* The rights OmniPad and BlueBird run with: the tile is registered through sceAppInstUtil, and
 * USB drives are written to */
static void log_system_and_elevate(void)
{
#ifdef __PROSPERO__
    uint32_t fw = kernel_get_fw_version();
    uint8_t caps[16];
    memset(caps, 0xff, sizeof(caps));
    int a = kernel_set_ucred_authid(-1, 0x4800000000010003ULL);
    int c = kernel_set_ucred_caps(-1, caps);
    log_line("main: firmware %x.%02x, pid %d, rights raised (authid %s, caps %s)", (fw >> 24) & 0xFF, (fw >> 16) & 0xFF,
             (int)getpid(), a == 0 ? "ok" : "refused", c == 0 ? "ok" : "refused");
#endif
}

/* While there is work, the console is told that it is in use: it would go to rest mode by itself in
 * the middle of a long download */
static void keep_awake(void)
{
#ifdef __PROSPERO__
    static int (*tick)(void), (*reset)(void);
    static int looked, said;
    if (!looked) {
        looked = 1;
        tick = (int (*)(void))dlsym(RTLD_DEFAULT, "sceSystemServicePowerTick");
        reset = (int (*)(void))dlsym(RTLD_DEFAULT, "sceShellCoreUtilResetAutoPowerDownTimer");
    }
    int a = tick ? tick() : -1, b = reset ? reset() : -1;
    if (!said) {
        said = 1;
        log_line("main: keeping the console awake (power tick %s 0x%08x, timer reset %s 0x%08x)", tick ? "found" : "missing",
                 (unsigned)a, reset ? "found" : "missing", (unsigned)b);
    }
#elif defined(PS4DM_SYSSVC)
    /* PS4 (0.16.46): the console froze whole (PS button dead) when it went to rest mode by itself, one hour
     * after the last button press, with the app and the daemon running. While the app is open it says it is
     * in use, as a video player does, so the automatic rest mode never starts under it. */
    static int said;
    sceSystemServicePowerTick();
    if (!said) {
        said = 1;
        log_line("main: keeping the console awake while the app is open (no automatic rest mode under it)");
    }
#endif
}

static void path_changed(const char *from, const char *to)
{
    history_path_changed(from, to);
    settings_path_changed(from, to);
    exhist_path_changed(from, to);
    pkg_path_changed(from, to);
}

/* What a download writes and what the PS4 is installing stay where they are */
static int busy_path(const char *path)
{
    return dl_busy_path(path) || pkg_busy_path(path);
}

/* A link of a page, just given by the user: the PS4's browser opens it */

int main(void)
{
    long long began = now_ms();
    log_step("main " PSDM_VERSION);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);

    log_step("probe");
    probe_start();
    log_step("paths");
    set_paths();
    log_step("theme");
    theme_init(STATE_DIR); /* before the intro: each theme has its own */
    log_step("language");
    ui_lang_init(STATE_DIR); /* 0.16.54: the console's language, or the one chosen on the page */
    probe_set_log(LOG_PATH);
    log_step("log");
    trim_log();
    log_init(LOG_PATH);
    log_thread_name("main");
    log_catch_crashes(ui_text(UI_CRASH));
    pkg_preload();

    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    log_line("==================================================");
    log_line("%s %s (build %d), %04d-%02d-%02d %02d:%02d", PSDM_NAME, PSDM_VERSION, PSDM_BUILD, tm.tm_year + 1900,
             tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
    {
        char top[160];
        snprintf(top, sizeof(top), "%s %s (build %d), opened %04d-%02d-%02d %02d:%02d", PSDM_NAME, PSDM_VERSION, PSDM_BUILD,
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
        web_info_add(top);
    }
    log_line("main: %lld ms from the program's start to here", now_ms() - began);
#if defined(PS4DM_SCREEN) && defined(PS4DM_INTRO)
    screen_intro_start(STATE_DIR); /* the intro plays during the start below, and stays until the app is ready */
#endif
    system_info();

    char ip[INET_ADDRSTRLEN];
    int have_ip = local_ipv4(ip, sizeof(ip));
    if (have_ip) notify_ps5(ui_text(UI_RUNNING_IP), PSDM_VERSION, ip, PSDM_PORT);
    else notify_ps5(ui_text(UI_RUNNING), PSDM_VERSION);
    log_line("main: address %s, page port %d, language %s", have_ip ? ip : "(none)", PSDM_PORT, ui_lang_code());

    log_step("replacing a running copy");
    replace_running_copy();
    log_step("raising rights");
    log_system_and_elevate();
    log_step("starting HTTP");
    if (!http_init()) log_line("main: the HTTP library did not start: downloads will fail");
    log_step("starting downloads");
    fs_set_busy_check(busy_path);
    fs_set_changed(path_changed);
    settings_init(STATE_DIR);
    fs_trash_purge();
    history_init(STATE_DIR);
    exhist_init(STATE_DIR);
    if (!dl_init(STATE_DIR)) log_line("main: the download queue did not start");
    if (!pkg_init(STATE_DIR)) log_line("main: the package installer did not start");
    if (!tb_init(STATE_DIR)) log_line("main: TorBox did not start");
    {
        /* 0.16.43, the update notice: new versions are downloaded to /data/pkg (src/update.h) */
#if defined(__PROSPERO__) || defined(PS4DM_ORBIS)
        upd_init(STATE_DIR, "/data/pkg");
#else
        char pkg_dir[300];
        size_t sl = strlen(STATE_DIR); /* <home>/ps4dm -> <home>/pkg */
        snprintf(pkg_dir, sizeof(pkg_dir), "%.*s/pkg", (int)(sl > 6 ? sl - 6 : sl), STATE_DIR);
        upd_init(STATE_DIR, pkg_dir);
#endif
    }
    usage_init(STATE_DIR);
    log_step("starting the page");
    if (!web_init(PSDM_PORT, LOG_PATH)) log_line("main: the page did not start");
    log_step("starting the screen");
    screen_start(STATE_DIR, PSDM_PORT);
    log_step("installing the tile");
    launcher_install(PSDM_PORT);
    log_step("running");
    log_line("main: started");
    { /* 0.16.54 test: can this console run the CPU's AES/carry-less instructions (for a lighter HTTPS decryption)? */
        pthread_t th;
        if (pthread_create(&th, NULL, hw_check_main, NULL) == 0) pthread_detach(th);
    }

    long long last = now_ms(), awake = 0;
    long long clk0 = last; /* 0.16.34: the clock check below */
    time_t wall0 = time(NULL);
    int clk_told = 0;
    long long upd_exit_at = 0;
    while (g_running && !web_exit_requested()) {
        /* 0.16.43: the daemon installs the new version once this app is gone; the page gets its answer first */
        if (upd_exit_requested()) {
            if (!upd_exit_at) upd_exit_at = now_ms();
            else if (now_ms() - upd_exit_at > 1500) {
                log_line("main: closing so the daemon can install the update");
                break;
            }
        }
        if (access(STOP_FLAG, F_OK) == 0) {
            unlink(STOP_FLAG);
            log_line("main: asked to stop by a newer copy");
            break;
        }
        sleep_ms(250);
        long long now = now_ms();
        /* A loop that ticks every 250 ms going silent for seconds means the console slept */
        if (now - last > GAP_MS) log_line("main: the loop stood still for %lld ms (rest mode?)", now - last);
        last = now;
        screen_watch();
        if (now - clk0 > 12000) screen_hide_splash("(12 s after the start: the screen did not take over)");
        if (!clk_told && time(NULL) - wall0 >= 60) {
            /* the two should match: before 0.16.34 the app's clock was its CPU time and lagged far behind */
            log_line("main: clock check: %lld s by the app's clock, %lld s by the wall clock", (now - clk0) / 1000, (long long)(time(NULL) - wall0));
            clk_told = 1;
        }
#ifdef PS4DM_SYSSVC
        if (now - awake >= AWAKE_MS) { /* PS4: always while open, see keep_awake */
#else
        if (now - awake >= AWAKE_MS && (dl_is_active() || fs_job_running() || pkg_is_active() || tb_is_active())) {
#endif
            awake = now;
            keep_awake();
        }
    }

    log_step("stopping");
    log_line("main: shutting down");
    usage_stop();
    upd_stop();
    tb_stop();
    screen_stop();
    dl_stop();
    fs_stop();
    pkg_stop();
    web_cleanup();
    unlink(PID_FILE);
    notify_ps5("%s", ui_text(UI_STOPPED));
    log_line("main: stopped");
#ifdef PS4DM_SYSSVC
    /* 0.16.44: only returning from main left the app's screen blue until the system noticed; asking it to close the
     * app ends it cleanly and the PS4 goes back to the home screen */
    log_line("main: asking the system to close the app");
    log_close();
    sceSystemServiceLoadExec("exit", NULL);
    return 0;
#else
    log_close();
    return 0;
#endif
}
