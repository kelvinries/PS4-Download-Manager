#include "log.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifdef __PROSPERO__
#include <ps5/kernel.h>
#include <ps5/klog.h>
#endif

typedef struct {
    char reserved[45];
    char message[3075];
} notify_request_t;

#if defined(__PROSPERO__) || defined(PS4DM_ORBIS)
extern int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
#endif

static FILE *g_log_file = NULL;
static char g_log_path[200];
static int g_log_fd = -1;                 /* the same file, for the crash handler */
static pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;
static __thread const char *t_name;
static const char *volatile g_step = "start-up";
static const char *g_crash_text;
/* 0.16.54, the "black box": fflush only hands the text to the system; a PS4 frozen and switched off by force
 * lost the last lines. A thread writes them to the disk for real every 2 s, when there is something new. */
static volatile int g_log_dirty;
static pthread_t g_sync_th;
static int g_sync_started;

static void *log_sync_main(void *arg)
{
    (void)arg;
    for (;;) {
        sleep(2);
        if (!g_log_dirty) continue;
        g_log_dirty = 0;
        pthread_mutex_lock(&g_log_mutex);
        int fd = g_log_fd >= 0 ? dup(g_log_fd) : -1;
        pthread_mutex_unlock(&g_log_mutex);
        if (fd >= 0) { /* outside the lock: the threads that log never wait for the disk */
            fsync(fd);
            close(fd);
        }
    }
    return NULL;
}

void log_init(const char *path)
{
    pthread_mutex_lock(&g_log_mutex);
    if (g_log_file) fclose(g_log_file);
    snprintf(g_log_path, sizeof(g_log_path), "%s", path);
    errno = 0;
    g_log_file = fopen(path, "a");
    if (!g_log_file) {
        /* log_line() itself always writes to stdout even with no file open, but this failure would
         * otherwise be silent -- print it directly here so it shows up wherever stdout goes (a
         * terminal, in elfldr's case) instead of only being inferred from a missing log file later. */
        fprintf(stdout, "log_init: fopen(\"%s\", \"a\") failed: %s (errno=%d)\n", path, strerror(errno), errno);
        fflush(stdout);
    }
    g_log_fd = g_log_file ? fileno(g_log_file) : -1;
    if (!g_sync_started && g_log_file && pthread_create(&g_sync_th, NULL, log_sync_main, NULL) == 0) {
        pthread_detach(g_sync_th);
        g_sync_started = 1;
    }
    pthread_mutex_unlock(&g_log_mutex);
}

void log_thread_name(const char *name)
{
    t_name = name;
}

void log_step(const char *step)
{
    g_step = step;
    if (g_log_fd >= 0) return;
    /* before the log is open: a fall here left no trace (Teste 0.0.140, 01/01/2027). Straight to the system, no buffers. */
    static int begun;
    int fd = open("/data/ps4dm/start.txt", O_WRONLY | O_CREAT | (begun ? O_APPEND : O_TRUNC), 0644);
    if (fd < 0) return;
    begun = 1;
    if (write(fd, step, strlen(step)) < 0 || write(fd, "\n", 1) < 0) { /* nothing to do about it */ }
    close(fd);
}

const char *log_current_step(void)
{
    return g_step;
}

void log_line(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    struct timeval tv;
    struct tm tm;

    gettimeofday(&tv, NULL);
    localtime_r(&tv.tv_sec, &tm);
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    char line[1100];
    snprintf(line, sizeof(line), "[%02d:%02d:%02d.%03d] %s%s%s\n", tm.tm_hour, tm.tm_min, tm.tm_sec,
             (int)(tv.tv_usec / 1000), t_name ? t_name : "", t_name ? " | " : "", buf);
    pthread_mutex_lock(&g_log_mutex);
    fputs(line, stdout);
    fflush(stdout);
    if (g_log_file) {
        fputs(line, g_log_file);
        fflush(g_log_file);
        g_log_dirty = 1;
        if (ftell(g_log_file) > LOG_MAX_BYTES) {
            char old[220];
            snprintf(old, sizeof(old), "%s.old", g_log_path);
            fclose(g_log_file);
            rename(g_log_path, old);
            g_log_file = fopen(g_log_path, "a");
            g_log_fd = g_log_file ? fileno(g_log_file) : -1;
        }
    }
    pthread_mutex_unlock(&g_log_mutex);
#ifdef __PROSPERO__
    klog_printf("[PS5DM] %s\n", buf);
#endif
}

void log_clear(void)
{
    char old[220];
    pthread_mutex_lock(&g_log_mutex);
    if (g_log_path[0]) {
        snprintf(old, sizeof(old), "%s.old", g_log_path);
        unlink(old);
        if (g_log_file) fclose(g_log_file);
        FILE *f = fopen(g_log_path, "w");
        if (f) fclose(f);
        g_log_file = fopen(g_log_path, "a");
        g_log_fd = g_log_file ? fileno(g_log_file) : -1;
    }
    pthread_mutex_unlock(&g_log_mutex);
}

void log_close(void)
{
    pthread_mutex_lock(&g_log_mutex);
    if (g_log_file) {
        fclose(g_log_file);
        g_log_file = NULL;
        g_log_fd = -1;
    }
    pthread_mutex_unlock(&g_log_mutex);
}

void notify_ps5(const char *fmt, ...)
{
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    log_line("notify: %s", msg);
#if defined(__PROSPERO__) || defined(PS4DM_ORBIS)
    notify_request_t req;
    memset(&req, 0, sizeof(req));
    snprintf(req.message, sizeof(req.message), "%s", msg);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
#endif
}

/* 0.0.118: also in the PS4 daemon (its kit has sigaction): on a 12.52 it died in every install and the log said nothing */
#if !defined(PS4DM_ORBIS) || defined(PS4DM_DAEMON)
static const char *signal_name(int sig)
{
    switch (sig) {
    case SIGSEGV: return "SIGSEGV (bad memory access)";
    case SIGBUS:  return "SIGBUS (bad memory access)";
    case SIGILL:  return "SIGILL (bad instruction)";
    case SIGFPE:  return "SIGFPE (arithmetic error)";
    case SIGABRT: return "SIGABRT (abort)";
    default:      return "signal";
    }
}

/* Plain writes only: the stdio lock may be held by the thread that crashed */
static void on_crash(int sig, siginfo_t *info, void *uc)
{
    (void)uc;
    char line[300];
    int n = snprintf(line, sizeof(line), "!!! crash: %s (%d) in thread \"%s\" at address %p, step \"%s\"\n",
                     signal_name(sig), sig, t_name ? t_name : "main", info ? info->si_addr : NULL, g_step);
    if (g_log_fd >= 0 && n > 0) {
        ssize_t w = write(g_log_fd, line, (size_t)n);
        (void)w;
    }
    ssize_t w = write(2, line, n > 0 ? (size_t)n : 0);
    (void)w;
#ifdef __PROSPERO__
    klog_printf("[PS5DM] %s", line);
    if (g_crash_text) {
        notify_request_t req;
        memset(&req, 0, sizeof(req));
        snprintf(req.message, sizeof(req.message), g_crash_text, sig);
        sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
    }
#endif
    signal(sig, SIG_DFL);
#ifdef PS4DM_DAEMON
    kill(getpid(), sig); /* not raise(): a function no daemon has needed yet, and one missing on a PS4 stops it from starting */
#else
    raise(sig);
#endif
}

void log_catch_crashes(const char *crash_text)
{
    static const int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
    g_crash_text = crash_text;
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = on_crash;
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    for (int i = 0; i < 5; i++) sigaction(sigs[i], &sa, NULL);
}
#else
void log_catch_crashes(const char *crash_text)
{
    g_crash_text = crash_text;
}
#endif
