#include "bigmem.h"
#include "dl.h"
#include "fs.h"
#include "history.h"
#include "http.h"
#include "log.h"
#include "resolve.h"
#include "settings.h"
#include "torbox.h"
#include "crypt.h"
#include "ui_text.h"
#include "util.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <strings.h>
#include <unistd.h>

/* Only the app (OpenOrbis build, see tools/build-ps4.sh's -DPS4DM_APP) carries the daemon's own
 * compiled .elf embedded in it -- see dl_self_load_daemon() below. Neither the daemon's own build nor
 * the host test build defines PS4DM_APP, so neither needs this generated header to exist; --optional
 * in the embed_web.py call that produces it means it is still fine (an empty, 0-length array) even
 * for an app build made before the daemon's own .elf has ever been built once. */
#include "version.h"
#ifdef PS4DM_APP
#include "daemon_elf.h" /* generated from daemon/ps4dm-daemon/ps4dm-daemon.elf by tools/embed_web.py */
#endif

#define MAX_DL        64
#define MAX_SEG       256                   /* room to split with 64 connections */
#define MIN_SPLIT     (1024LL * 1024)       /* a split leaves at least this much to each side */
/* Bytes gathered before each write: writing every small read capped a PS5 downloader near 8 MB/s,
 * 1 MiB writes reached 137 MB/s (ps5-patchdl issue 17, PS5 13.60, Oct) */
#define BUF_SIZE      (1024 * 1024)
#define MAX_TRIES     6                     /* failures in a row before a connection gives up */
#define MAX_ROUNDS    2                     /* rounds of connections with no progress before failing */
#define SPACE_MARGIN  (16LL * 1024 * 1024)
#define PAGE_MSG      "the link opens a web page, not a file"
#define DEFAULT_CONNS 32
#define MAX_REFRESH   3                     /* new links asked for in a run without progress */
#define OPTS_MSG      "the cookie and the other headers must be one line each"

enum { ST_QUEUED, ST_RUNNING, ST_PAUSED, ST_DONE, ST_FAILED };
static const char *const k_state[] = { "queued", "running", "paused", "done", "failed" };
enum { STOP_NONE, STOP_PAUSE, STOP_CANCEL, STOP_SHUTDOWN, STOP_FATAL };

typedef struct {
    long long start, pos, end;  /* end is inclusive, -1 while the size is unknown */
    int owner;                  /* the worker on it, -1 for none */
} seg_t;

typedef struct dl dl_t;

typedef struct {
    dl_t *d;
    int idx;
    pthread_t th;
    int started;
    volatile int finished;
    http_conn_t *conn;          /* under g_lock, so it can be aborted */
    char name[8];
} worker_t;

struct dl {
    int used, id;
    char url[HTTP_URL_MAX];
    char link[HTTP_URL_MAX];    /* the file's link: url, or what its site's page leads to */
    char final_url[HTTP_URL_MAX];
    char dir[FS_PATH_MAX];
    char name[256];
    http_opts_t opts;           /* never logged nor shown; forgotten when the file is complete */
    int conns, insecure;
    long long pub_speed, pub_avg, pub_eta; /* passive: what the daemon wrote in queue.json */
    int state;
    char error[192];
    int cert_error;
    char sha[65];               /* the SHA-256 the user expects ("" for none) */
    int sha_res;                /* 0 none, 1 checking, 2 matches, 3 different */
    int after;                  /* when done: extract it (an archive) and install the PKGs (auto.c) */
    int after_del;              /* ... and delete the archive once extracted */
    char after_pw[256];         /* the archive's password: in memory only, never saved */
    int page_error;             /* the link gave a web page, not a file */
    int nomem;                  /* a connection of this round found no memory for its buffer */
    int pass_error;             /* the site asks for the file's password: 1 none given, 2 the given one is wrong */
    int one_shot;               /* the site's link works for one request: no probe, one connection, no ranges */
    char late_name[256];        /* the name the file's own answer gave, when it was not known before it (a link for one request) */
    int aes_ctr;                /* the bytes come ciphered (MEGA): deciphered at their place before they are written */
    aes_t aes;
    uint8_t aes_nonce[8];
    int open;                   /* the user just gave this link: it is looked at early (a page fails at once, and TorBox can take it) */
    int looked;                 /* a queued link was already looked at */
    long long size;
    int ranges;
    char etag[128], lastmod[64];
    seg_t seg[MAX_SEG];
    int nseg;
    long long done;
    long long recv;             /* bytes received, written or not, for the speed */
    /* while it runs */
    int active, accepted, refused;
    double speed, avg;
    double eta;                 /* seconds left, smoothed so that it does not jump; < 0 when unknown */
    volatile int stop;
    char werr[192];
    int fd;
    worker_t w[DL_MAX_CONNS];
};

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static dl_t g_dl[MAX_DL];
static int g_next_id = 1;
static char g_state_dir[FS_PATH_MAX];
static int g_dirty;
static volatile int g_running;
static pthread_t g_sched;

/* ------------------------------------------------- daemon/app coordination
 * When a PS4 Download Manager daemon (a separate, always-on payload) is already working the queue,
 * this process only displays it and relays what the person asks for -- it never touches queue.json
 * itself, so the two never fight over the same file. See daemon/README.md for the full protocol.
 *
 * g_passive: 1 once dl_init() finds the daemon's heartbeat fresh. g_pending_path/g_pending_next:
 * so a dl_set_sha256() called right after a passive dl_add() (same request, same thread -- web.c's
 * server is single-threaded) can still fold the hash into that same not-yet-collected "add" command,
 * since the real id is only known once the daemon applies it. */
#define HEARTBEAT_FRESH_S 10
static int g_passive;
static int g_is_daemon; /* 1 only in the standalone daemon binary -- see dl_daemon_mode() */
static int (*g_extract_handler)(const char *json); /* see dl_set_extract_handler() */
static char g_extract_waiting[FS_PATH_MAX + 32];   /* the extract command last kept for later, logged once */
static char g_fileop_waiting[FS_PATH_MAX + 32];    /* the same, for a relayed copy/move/delete */
static int (*g_ask_handler)(const char *what, const char *path, jb_t *out); /* daemon: reads a folder/PKGs for the app */
static int (*g_install_handler)(const char *json); /* see dl_set_install_handler() */
static int (*g_selfupdate_handler)(const char *json); /* see dl_set_selfupdate_handler() (0.16.43) */
static void (*g_done_handler)(const char *path, const char *password, int del_archive); /* dl_set_done_handler() */

static void wipe_mem(char *p, size_t n)
{
    volatile char *v = p;
    for (size_t i = 0; i < n; i++) v[i] = 0;
}
static char g_inbox_dir[FS_PATH_MAX + 16];
static int g_pending_next = -1;
static char g_pending_path[FS_PATH_MAX + 64];
static long long g_pending_tag; /* the "tag" of that add: the daemon answers in answers/add-<tag>.json (0.16.19) */
static long long g_inbox_seq;
static int inbox_write(const char *json, size_t len, char *out_path, size_t out_n);
static int relay(const char *json, size_t len);
#define MAX_RUNNERS 3
typedef struct {
    pthread_t th;
    int busy, joinable;
    dl_t *dl;
} runner_t;
static runner_t g_run[MAX_RUNNERS];
static pthread_t g_look;
static int g_look_busy, g_look_joinable;

/* ---------------------------------------------------------------- helpers */

static dl_t *find(int id)
{
    for (int i = 0; i < MAX_DL; i++)
        if (g_dl[i].used && g_dl[i].id == id) return &g_dl[i];
    return NULL;
}

static void part_path(const dl_t *d, char *out, size_t n, const char *ext)
{
    snprintf(out, n, "%s/%s%s", d->dir, d->name, ext);
}

static int exists(const char *path)
{
    struct stat st;
    return lstat(path, &st) == 0;
}

static int inside(const char *path, const char *dir)
{
    size_t n = strlen(dir);
    if (n > 1 && dir[n - 1] == '/') n--;
    return strncmp(path, dir, n) == 0 && (path[n] == 0 || path[n] == '/');
}

static void host_of(const char *url, char *out, size_t n)
{
    const char *s = strstr(url, "://");
    s = s ? s + 3 : url;
    snprintf(out, n, "%.*s", (int)strcspn(s, "/?#"), s);
}

static void gb(long long bytes, char *out, size_t n)
{
    snprintf(out, n, "%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
}

static int write_file(const char *path, const char *data, size_t len)
{
    char tmp[FS_PATH_MAX + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return 0;
    int ok = write(fd, data, len) == (ssize_t)len;
    if (close(fd) != 0) ok = 0;
    if (ok && rename(tmp, path) != 0) ok = 0;
    if (!ok) unlink(tmp);
    return ok;
}

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = n >= 0 && n < 4 * 1024 * 1024 ? malloc((size_t)n + 1) : NULL;
    if (buf) {
        size_t got = fread(buf, 1, (size_t)n, f);
        buf[got] = 0;
    }
    fclose(f);
    return buf;
}

/* The download's line in the history */
static void record(const dl_t *d, int done)
{
    char path[FS_PATH_MAX + 300], host[256];
    host_of(d->url, host, sizeof(host));
    part_path(d, path, sizeof(path), "");
    history_add(d->id, d->name[0] ? d->name : host, path, d->size, done);
}

/* ---------------------------------------------------------------- saved state */

static const struct { const char *key; size_t at, size; } k_opt[] = {
    { "cookie", offsetof(http_opts_t, cookie), sizeof(((http_opts_t *)0)->cookie) },
    { "auth", offsetof(http_opts_t, auth), sizeof(((http_opts_t *)0)->auth) },
    { "referer", offsetof(http_opts_t, referer), sizeof(((http_opts_t *)0)->referer) },
    { "agent", offsetof(http_opts_t, agent), sizeof(((http_opts_t *)0)->agent) },
    { "pass", offsetof(http_opts_t, pass), sizeof(((http_opts_t *)0)->pass) },
};
#define N_OPT ((int)(sizeof(k_opt) / sizeof(k_opt[0])))

static char *opt_of(dl_t *d, int k)
{
    return (char *)&d->opts + k_opt[k].at;
}

/* queue.json: the list. Called with g_lock held. */
static void save_queue_locked(void)
{
    jb_t b;
    char path[FS_PATH_MAX + 16];
    jb_init(&b);
    jb_printf(&b, "{\"next_id\":%d,\"downloads\":[", g_next_id);
    int first = 1;
    for (int i = 0; i < MAX_DL; i++) {
        dl_t *d = &g_dl[i];
        if (!d->used) continue;
        /* The real state, "running" included (0.15.35): a passive app shows exactly this file, and used to
         * label every download the daemon was running as "queued" (reported on console 09/12, bytes and
         * bar moving but the badge wrong). A restart still resumes it: load_queue() turns "running" back
         * into "queued" for whichever side owns the queue. */
        int st = d->state;
        jb_printf(&b, "%s{\"id\":%d,\"url\":", first ? "" : ",", d->id);
        jb_str(&b, d->url);
        jb_printf(&b, ",\"dir\":");
        jb_str(&b, d->dir);
        jb_printf(&b, ",\"name\":");
        jb_str(&b, d->name);
        jb_printf(&b, ",\"conns\":%d,\"skip_cert\":%d,\"speed\":%lld,\"avg\":%lld,\"eta\":%lld,\"state\":\"%s\",\"size\":%lld,\"done\":%lld,\"error\":", d->conns,
                  d->insecure,
                  st == ST_RUNNING ? (long long)d->speed : 0LL, (long long)d->avg,
                  st == ST_RUNNING && d->eta >= 0 ? (long long)(d->eta + 0.5) : -1LL, k_state[st], d->size, d->done);
        jb_str(&b, d->error);
        for (int k = 0; k < N_OPT; k++) {
            if (!opt_of(d, k)[0]) continue;
            jb_printf(&b, ",\"%s\":", k_opt[k].key);
            jb_str(&b, opt_of(d, k));
        }
        jb_printf(&b, ",\"cert_error\":%d,\"page_error\":%d,\"pass_error\":%d,\"after\":%d,\"after_del\":%d}", d->cert_error,
                  d->page_error, d->pass_error, d->after, d->after_del);
        first = 0;
    }
    jb_printf(&b, "]}\n");
    snprintf(path, sizeof(path), "%s/queue.json", g_state_dir);
    if (!b.failed && !write_file(path, b.buf, b.len)) log_line("dl: queue.json not written (%s)", strerror(errno));
    jb_free(&b);
    g_dirty = 0;
}

/* <name>.part.json: what is done. Built under g_lock, written outside it. */
static void save_part(dl_t *d)
{
    jb_t b;
    char path[FS_PATH_MAX + 300];
    jb_init(&b);
    pthread_mutex_lock(&g_lock);
    jb_printf(&b, "{\"size\":%lld,\"ranges\":%d,\"etag\":", d->size, d->ranges);
    jb_str(&b, d->etag);
    jb_printf(&b, ",\"lastmod\":");
    jb_str(&b, d->lastmod);
    jb_printf(&b, ",\"segs\":[");
    for (int i = 0; i < d->nseg; i++)
        jb_printf(&b, "%s[%lld,%lld,%lld]", i ? "," : "", d->seg[i].start, d->seg[i].pos, d->seg[i].end);
    jb_printf(&b, "]}\n");
    part_path(d, path, sizeof(path), ".part.json");
    pthread_mutex_unlock(&g_lock);
    if (!b.failed) write_file(path, b.buf, b.len);
    jb_free(&b);
}

static void load_part(dl_t *d)
{
    char path[FS_PATH_MAX + 300];
    part_path(d, path, sizeof(path), ".part.json");
    char *s = read_file(path);
    if (!s) return;
    d->size = json_num(s, "size", -1);
    d->ranges = json_bool(s, "ranges", 0);
    json_str(s, "etag", d->etag, sizeof(d->etag));
    json_str(s, "lastmod", d->lastmod, sizeof(d->lastmod));
    const char *arr = json_get(s, "segs"), *item, *p = arr;
    d->nseg = 0;
    d->done = 0;
    long long remaining = 0;
    while (p && d->nseg < MAX_SEG && (p = json_next(p, &item)) != NULL) {
        long long v[3];
        const char *q = item + 1;
        int k = 0;
        for (; k < 3; k++) {
            char *end;
            v[k] = strtoll(q, &end, 10);
            if (end == q) break;
            q = end + 1;
        }
        if (k < 3) break;
        seg_t *sg = &d->seg[d->nseg++];
        sg->start = v[0];
        sg->pos = v[1];
        sg->end = v[2];
        sg->owner = -1;
        if (sg->end >= 0 && sg->pos <= sg->end) remaining += sg->end - sg->pos + 1;
    }
    if (d->size > 0) d->done = d->size - remaining;
    free(s);
}

static void load_queue(void)
{
    char path[FS_PATH_MAX + 16];
    memset(g_dl, 0, sizeof(g_dl));
    for (int i = 0; i < MAX_DL; i++) g_dl[i].fd = -1;
    snprintf(path, sizeof(path), "%s/queue.json", g_state_dir);
    char *s = read_file(path);
    if (!s) return;
    g_next_id = (int)json_num(s, "next_id", 1);
    const char *p = json_get(s, "downloads"), *item;
    int n = 0;
    while (p && n < MAX_DL && (p = json_next(p, &item)) != NULL) {
        dl_t *d = &g_dl[n];
        char st[16];
        memset(d, 0, sizeof(*d));
        d->id = (int)json_num(item, "id", 0);
        if (d->id <= 0 || !json_str(item, "url", d->url, sizeof(d->url)) || !json_str(item, "dir", d->dir, sizeof(d->dir)))
            continue;
        json_str(item, "name", d->name, sizeof(d->name));
        d->conns = (int)json_num(item, "conns", DEFAULT_CONNS);
        d->insecure = json_bool(item, "skip_cert", 0);
        d->pub_speed = json_num(item, "speed", -1); /* -1: an older daemon, which does not say */
        d->pub_avg = json_num(item, "avg", 0);
        d->pub_eta = json_num(item, "eta", -1);
        d->size = json_num(item, "size", -1);
        d->done = json_num(item, "done", 0);
        json_str(item, "error", d->error, sizeof(d->error));
        d->cert_error = json_bool(item, "cert_error", 0);
        d->page_error = json_bool(item, "page_error", 0);
        d->pass_error = (int)json_num(item, "pass_error", 0);
        d->after = (int)json_num(item, "after", 0);
        d->after_del = (int)json_num(item, "after_del", 0);
        for (int k = 0; k < N_OPT; k++) json_str(item, k_opt[k].key, opt_of(d, k), k_opt[k].size);
        json_str(item, "state", st, sizeof(st));
        d->state = ST_QUEUED;
        for (int k = 0; k < 5; k++)
            if (!strcmp(st, k_state[k])) d->state = k == ST_RUNNING && !g_passive ? ST_QUEUED : k;
        if (d->state != ST_DONE && d->name[0]) load_part(d);
        d->fd = -1;
        d->used = 1;
        if (d->state == ST_DONE) record(d, 1);  /* finished before there was a history */
        if (d->id >= g_next_id) g_next_id = d->id + 1;
        n++;
    }
    free(s);
    static int logged = -1; /* the passive app reloads every 1.5 s: say it only when it changes */
    if (n != logged) log_line("dl: %d download(s) in the queue", n);
    logged = n;
}

/* ---------------------------------------------------------------- workers */

/* On an external drive (exFAT), writing far past the end of the file makes the console fill the gap with zeros
 * first, and nothing else moves meanwhile: a 40 GB game on the SSD stood ~10 min at 3 MB while the 4th connection
 * waited to write at 30 GB, and the drive did not even list its folder (16/12). There a new connection starts at
 * most this far ahead of the one it splits from, so the connections move together and the file grows in order.
 * The console's own storage (/data) has no such cost and keeps splitting in halves. */
#define SPLIT_AHEAD (64LL * 1024 * 1024)

static long long split_ahead(const dl_t *d)
{
#ifndef PS4DM_ORBIS
    const char *t = getenv("PS4DM_SPLIT_AHEAD"); /* tests: small files, the same rule */
    if (t && atoll(t) > 0) return atoll(t);
#endif
    return !strncmp(d->dir, "/mnt/", 5) ? SPLIT_AHEAD : 0;
}

/* A segment for worker idx: one nobody works on, or a split of the largest one left (its second half, or on an
 * external drive the part from SPLIT_AHEAD on). Returns its index or -1. Called with g_lock held. */
static int acquire_locked(dl_t *d, int idx)
{
    for (int i = 0; i < d->nseg; i++) {
        seg_t *s = &d->seg[i];
        if (s->owner < 0 && (s->end < 0 || s->pos <= s->end)) {
            s->owner = idx;
            return i;
        }
    }
    if (!d->ranges) return -1;
    /* a new slot, or one of a finished segment nobody holds (splitting every 64 MB uses many: what no segment
     * covers counts as done, see load_part) */
    int slot = d->nseg < MAX_SEG ? d->nseg : -1;
    for (int i = 0; slot < 0 && i < d->nseg; i++)
        if (d->seg[i].owner < 0 && d->seg[i].end >= 0 && d->seg[i].pos > d->seg[i].end) slot = i;
    if (slot < 0) return -1;
    int best = -1;
    long long best_left = 0;
    for (int i = 0; i < d->nseg; i++) {
        seg_t *s = &d->seg[i];
        if (s->owner < 0 || s->end < 0) continue;
        long long left = s->end - s->pos + 1;
        if (left > best_left) {
            best_left = left;
            best = i;
        }
    }
    if (best < 0 || best_left < 2 * MIN_SPLIT) return -1;
    seg_t *old = &d->seg[best], *s = &d->seg[slot];
    long long half = best_left / 2, ahead = split_ahead(d);
    long long mid = old->pos + (ahead > 0 && ahead < half ? (ahead > MIN_SPLIT ? ahead : MIN_SPLIT) : half);
    s->start = s->pos = mid;
    s->end = old->end;
    s->owner = idx;
    old->end = mid - 1;
    if (slot == d->nseg) d->nseg++;
    return slot;
}

static void release(dl_t *d, int si)
{
    pthread_mutex_lock(&g_lock);
    if (si >= 0) d->seg[si].owner = -1;
    pthread_mutex_unlock(&g_lock);
}

static void set_werr(dl_t *d, const char *msg)
{
    pthread_mutex_lock(&g_lock);
    snprintf(d->werr, sizeof(d->werr), "%s", msg);
    pthread_mutex_unlock(&g_lock);
}

/* Waits sec seconds, or less when the download is stopped. */
static void backoff(dl_t *d, int sec)
{
    for (int i = 0; i < sec * 10 && !d->stop; i++) sleep_ms(100);
}

static int write_at(dl_t *d, const char *buf, long long len, long long off)
{
    long long w = 0;
    while (w < len) {
        ssize_t k = pwrite(d->fd, buf + w, (size_t)(len - w), (off_t)(off + w));
        if (k <= 0) {
            char msg[192];
            snprintf(msg, sizeof(msg), "cannot write the file: %s", errno == ENOSPC ? "drive full" : strerror(errno));
            pthread_mutex_lock(&g_lock);
            snprintf(d->error, sizeof(d->error), "%s", msg);
            d->stop = STOP_FATAL;
            pthread_mutex_unlock(&g_lock);
            log_line("dl %d: %s", d->id, msg);
            return 0;
        }
        w += k;
    }
    return 1;
}

/* The speed limit: all connections take turns on one clock. Each waits until the bytes it read have
 * been paid for. */
#define LIMIT_READ (64 * 1024)

static void pace(dl_t *d, long long bytes)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static long long free_at, for_limit;   /* microseconds */
    long long limit = settings_limit();
    if (limit <= 0) return;
    long long now = now_ms() * 1000;
    pthread_mutex_lock(&lock);
    if (free_at < now || for_limit != limit) free_at = now;
    for_limit = limit;
    free_at += bytes * 1000000 / limit;
    long long wait = free_at - now;
    pthread_mutex_unlock(&lock);
    while (wait > 0 && !d->stop && settings_limit() == limit) {
        sleep_ms(wait < 100000 ? (int)(wait / 1000) + 1 : 100);
        wait -= 100000;
    }
}

/* Downloads one segment until it is done, the server refuses or it fails too often.
 * Returns 1 when it may take another segment, 0 when this worker should stop. */
static int work_segment(worker_t *w, int si, char *buf)
{
    dl_t *d = w->d;
    int fails = 0, use_original = 0;
    for (;;) {
        if (d->stop) return 0;
        pthread_mutex_lock(&g_lock);
        long long pos = d->seg[si].pos, end = d->seg[si].end;
        pthread_mutex_unlock(&g_lock);
        if (end >= 0 && pos > end) return 1;

        http_info_t info;
        int ignored_range = 0;
        const char *url = use_original ? d->link : d->final_url;
        http_conn_t *c = http_get(url, d->ranges ? pos : -1, d->ranges ? end : -1, d->insecure, &d->opts, d->url, &info, NULL, 0);
        if (c && info.page) {
            /* It was a file when the download started: a link that works once, or has expired */
            http_close(c);
            c = NULL;
            ignored_range = 1;
            d->page_error = 1;
            snprintf(info.error, sizeof(info.error), "%s", PAGE_MSG);
        }
        if (c && d->ranges && (info.status != 206 || info.range_start != pos)) {
            http_close(c);
            c = NULL;
            ignored_range = 1;
            snprintf(info.error, sizeof(info.error), "the server ignored the range (HTTP %d)", info.status);
        }
        if (!c) {
            /* A signed redirect target can expire: go through the pasted link again */
            if (info.status == 403 && !use_original && strcmp(d->link, d->final_url)) {
                use_original = 1;
                continue;
            }
            int limit = ignored_range || info.status == 403 || info.status == 429 || info.status == 503 ||
                        info.status == 509;
            pthread_mutex_lock(&g_lock);
            int others = d->active;
            pthread_mutex_unlock(&g_lock);
            if (limit && others > 0) {
                pthread_mutex_lock(&g_lock);
                d->refused++;
                snprintf(d->werr, sizeof(d->werr), "%s", info.error);
                d->seg[si].owner = -1;
                pthread_mutex_unlock(&g_lock);
                log_line("dl %d: connection %d refused (%s); going on with %d", d->id, w->idx + 1, info.error, others);
                return 0;
            }
            set_werr(d, info.error);
            if (++fails >= MAX_TRIES) {
                log_line("dl %d: connection %d gave up after %d tries: %s", d->id, w->idx + 1, fails, info.error);
                release(d, si);
                return 0;
            }
            log_line("dl %d: connection %d try %d failed: %s", d->id, w->idx + 1, fails, info.error);
            backoff(d, fails < 5 ? 1 << fails : 30);
            continue;
        }

        pthread_mutex_lock(&g_lock);
        if (!d->ranges && d->size < 0 && info.length > 0 && d->seg[si].start == 0 && d->seg[si].end < 0) {
            /* No probe was made (a link for one request): the answer gives the size */
            d->size = info.length;
            d->seg[si].end = info.length - 1;
        }
        if (d->one_shot && info.filename[0] && strcmp(info.filename, d->name) && !d->late_name[0]) {
            /* and the name, which a page that asks for a password does not show: the file takes it when it is complete */
            snprintf(d->late_name, sizeof(d->late_name), "%s", info.filename);
            log_line("dl %d: the server names the file %s", d->id, d->late_name);
        }
        w->conn = c;
        d->active++;
        if (d->active > d->accepted) d->accepted = d->active;
        pthread_mutex_unlock(&g_lock);

        /* Reads gather in buf and are written in one go when it is full, when the segment ends
         * and when the connection stops. The segment's pos (what the state file calls done) moves
         * only when bytes are on disk. */
        long long got = 0, at = pos;
        size_t fill = 0;
        int ended = 0, broken = 0, seg_done = 0;
        while (!seg_done) {
            size_t room = BUF_SIZE - fill;
            if (settings_limit() > 0 && room > LIMIT_READ) room = LIMIT_READ;
            int n = d->stop ? 0 : http_read(c, buf + fill, room);
            if (n > 0) {
                fill += (size_t)n;
                pace(d, n);
                pthread_mutex_lock(&g_lock);
                d->recv += n;
                pthread_mutex_unlock(&g_lock);
            }
            if (n == 0 && !d->stop) ended = 1;
            if (n < 0) broken = 1;
            if (fill == BUF_SIZE || n <= 0) {
                pthread_mutex_lock(&g_lock);
                long long e = d->seg[si].end;
                pthread_mutex_unlock(&g_lock);
                long long k = (long long)fill;
                if (e >= 0 && at + k - 1 > e) k = e - at + 1;  /* split off while reading */
                if (k > 0 && d->aes_ctr) aes_ctr_xor(&d->aes, d->aes_nonce, (uint64_t)at, (uint8_t *)buf, (size_t)k);
                if (k > 0 && !write_at(d, buf, k, at)) break;
                if (k > 0) {
                    pthread_mutex_lock(&g_lock);
                    d->seg[si].pos = at + k;
                    d->done += k;
                    pthread_mutex_unlock(&g_lock);
                    got += k;
                }
                at += (long long)fill;
                fill = 0;
                if (e >= 0 && at > e) seg_done = 1;
            }
            if (n <= 0) break;
        }

        pthread_mutex_lock(&g_lock);
        w->conn = NULL;
        d->active--;
        long long p = d->seg[si].pos, e = d->seg[si].end;
        if (ended && e < 0) {
            /* No size from the server: the end of the body is the end of the file */
            d->seg[si].end = p - 1;
            d->size = p;
            e = p - 1;
        }
        pthread_mutex_unlock(&g_lock);
        http_close(c);
        if (d->stop) return 0;
        if (e >= 0 && p > e) return 1;

        if (got > 0) fails = 0;
        if (!d->ranges) {
            /* Without ranges a cut connection starts over */
            pthread_mutex_lock(&g_lock);
            d->done -= d->seg[si].pos - d->seg[si].start;
            d->seg[si].pos = d->seg[si].start;
            pthread_mutex_unlock(&g_lock);
        }
        char msg[96];
        snprintf(msg, sizeof(msg), "the connection %s", broken ? "failed while reading" : "was closed early");
        set_werr(d, msg);
        if (++fails >= MAX_TRIES) {
            log_line("dl %d: connection %d gave up: %s", d->id, w->idx + 1, msg);
            release(d, si);
            return 0;
        }
        backoff(d, 1);
    }
}

static void *worker_main(void *arg)
{
    worker_t *w = arg;
    dl_t *d = w->d;
    log_thread_name(w->name);
    char *buf = big_alloc(BUF_SIZE);
    if (!buf) {
        log_line("dl %d: connection %d has no memory for its buffer", d->id, w->idx + 1);
        __atomic_store_n(&d->nomem, 1, __ATOMIC_RELEASE);
    }
    while (buf && !d->stop) {
        pthread_mutex_lock(&g_lock);
        int si = acquire_locked(d, w->idx);
        pthread_mutex_unlock(&g_lock);
        if (si < 0 || !work_segment(w, si, buf)) break;
    }
    big_free(buf);
    __atomic_store_n(&w->finished, 1, __ATOMIC_RELEASE);
    return NULL;
}

/* ---------------------------------------------------------------- one download */

static int complete_locked(const dl_t *d)
{
    if (d->nseg == 0) return 0;
    for (int i = 0; i < d->nseg; i++)
        if (d->seg[i].end < 0 || d->seg[i].pos <= d->seg[i].end) return 0;
    return 1;
}

/* name gets what to call it. (Up to 0.16.32 a page link could open OrbisWeb from here; removed in 0.16.33.) */
static void fail_locked(dl_t *d, const char *msg, int cert, char *name, size_t n)
{
    d->state = ST_FAILED;
    snprintf(d->error, sizeof(d->error), "%s", msg);
    d->cert_error = cert;
    d->speed = 0;
    d->open = 0;
    if (d->name[0]) snprintf(name, n, "%s", d->name);
    else host_of(d->url, name, n);
    g_dirty = 1;
}

/* Outside the lock */
static void tell_failed(int id, const char *msg, const char *name)
{
    log_line("dl %d: failed: %s", id, msg);
    notify_ps5(ui_text(UI_DL_FAILED), name);
}

static void fail(dl_t *d, const char *msg, int cert)
{
    char name[256];
    pthread_mutex_lock(&g_lock);
    int id = d->id;
    fail_locked(d, msg, cert, name, sizeof(name));
    pthread_mutex_unlock(&g_lock);
    tell_failed(id, msg, name);
}

/* A name for the file that is free in its folder and among the other downloads there */
static void pick_name(dl_t *d, const char *wanted)
{
    char clean[256], cand[256], path[FS_PATH_MAX + 300];
    fs_clean_name(wanted, clean, sizeof(clean));
    const char *dot = strrchr(clean, '.');
    size_t stem = dot && dot != clean ? (size_t)(dot - clean) : strlen(clean);
    for (int i = 0; i < 10000; i++) {
        if (i == 0) snprintf(cand, sizeof(cand), "%s", clean);
        else snprintf(cand, sizeof(cand), "%.*s (%d)%s", (int)stem, clean, i, clean + stem);
        int taken = 0;
        dl_t *stale = NULL;
        snprintf(path, sizeof(path), "%s/%s", d->dir, cand);
        if (exists(path)) taken = 1;
        snprintf(path, sizeof(path), "%s/%s.part", d->dir, cand);
        if (exists(path)) taken = 1;
        pthread_mutex_lock(&g_lock);
        for (int k = 0; k < MAX_DL && !taken; k++) {
            dl_t *o = &g_dl[k];
            if (!o->used || o == d || o->state == ST_DONE || strcmp(o->dir, d->dir) || strcmp(o->name, cand)) continue;
            /* 0.16.41: a card that failed with nothing downloaded (no file on disk either, checked above) does not
             * hold the name: the new download takes it and the old card is renamed instead. Before, TorBox's
             * part1 came as "...part1 (1).rar" next to a dead card, and the 3-part RAR could not be extracted. */
            if (o->state == ST_FAILED && o->done <= 0 && !stale) stale = o;
            else taken = 1;
        }
        if (!taken) snprintf(d->name, sizeof(d->name), "%s", cand);
        pthread_mutex_unlock(&g_lock);
        if (!taken) {
            if (stale) {
                int sid = stale->id;
                pick_name(stale, cand); /* d holds cand now: the old card gets the next free name */
                pthread_mutex_lock(&g_lock);
                g_dirty = 1;
                pthread_mutex_unlock(&g_lock);
                log_line("dl %d: took the name %s from dl %d, which had failed with nothing downloaded (now %s)", d->id, cand, sid, stale->name);
            }
            return;
        }
    }
}

static void delete_files(const char *dir, const char *name)
{
    char path[FS_PATH_MAX + 300];
    if (!name[0]) return;
    snprintf(path, sizeof(path), "%s/%s.part", dir, name);
    unlink(path);
    snprintf(path, sizeof(path), "%s/%s.part.json", dir, name);
    unlink(path);
}

/* The end of a run that was paused, cancelled or stopped for shutdown */
static void finish_stopped(dl_t *d, int stop)
{
    if (stop == STOP_CANCEL) {
        delete_files(d->dir, d->name);
        record(d, 0);
        pthread_mutex_lock(&g_lock);
        d->used = 0;
        g_dirty = 1;
        pthread_mutex_unlock(&g_lock);
        log_line("dl %d: cancelled, temporary files deleted", d->id);
        return;
    }
    pthread_mutex_lock(&g_lock);
    d->state = stop == STOP_PAUSE ? ST_PAUSED : ST_QUEUED;
    d->speed = 0;
    g_dirty = 1;
    pthread_mutex_unlock(&g_lock);
    log_line("dl %d: %s at %lld of %lld", d->id, stop == STOP_PAUSE ? "paused" : "stopped for shutdown", d->done, d->size);
}

/* Asks for one byte, to learn the size, whether ranges work, and where redirects end. link is the file's own link,
 * which a site's page link leads to: another place each time, so it is looked up at every start. 0 on an error. */
static int probe(const char *url, int insecure, const http_opts_t *opts, char *link, char *final_url, http_info_t *info, resolve_info_t *rio)
{
    char err[192];
    resolve_info_t ri;
    memset(&ri, 0, sizeof(ri));
    if (rio) memset(rio, 0, sizeof(*rio));
    int tb = tb_file_link(url, link, HTTP_URL_MAX, err, sizeof(err));
    if (tb < 0) {
        memset(info, 0, sizeof(*info));
        snprintf(info->error, sizeof(info->error), "%s", err);
        return 0;
    }
    if (!tb && !resolve_link_info(url, insecure, opts, link, HTTP_URL_MAX, &ri)) snprintf(link, HTTP_URL_MAX, "%s", url);
    if (ri.pass) {
        /* The site wants the file's password: nothing more to ask it until the user types one */
        memset(info, 0, sizeof(*info));
        snprintf(info->error, sizeof(info->error), "%s", ri.pass == 2 ? "the file's password is wrong" : "the file has a password");
        if (rio) *rio = ri;
        memset(&ri, 0, sizeof(ri));
        return 0;
    }
    if (ri.one_shot) {
        /* Asking would spend the link: the download's own request is the first. A file of unknown size, no ranges. */
        memset(info, 0, sizeof(*info));
        info->status = 200;
        info->length = info->range_start = info->range_total = -1;
        info->typed = 1;
        snprintf(info->filename, sizeof(info->filename), "%s", ri.name);
        snprintf(final_url, HTTP_URL_MAX, "%s", link);
        if (rio) *rio = ri;
        memset(&ri, 0, sizeof(ri));
        return 1;
    }
    if (rio) *rio = ri;
    memset(&ri, 0, sizeof(ri));
    http_conn_t *c = http_get(link, 0, 0, insecure, opts, url, info, final_url, HTTP_URL_MAX);
    if (!c) return 0;
    if (!info->typed && info->status == 200) {
        char head[256];
        int n = http_read(c, head, sizeof(head));
        info->page = n > 0 && http_looks_like_page(head, (size_t)n);
    }
    http_close(c);
    if (info->page && !tb && info->status == 200) {
        /* A page of a file host (a share page): the file's link may be in its text */
        char found[HTTP_URL_MAX];
        int pass_need = 0;
        if (resolve_from_page(link, insecure, opts, found, sizeof(found), &pass_need)) {
            snprintf(link, HTTP_URL_MAX, "%s", found);
            memset(info, 0, sizeof(*info));
            c = http_get(link, 0, 0, insecure, opts, url, info, final_url, HTTP_URL_MAX);
            if (!c) return 0;
            http_close(c);
        } else if (pass_need) {
            memset(info, 0, sizeof(*info));
            snprintf(info->error, sizeof(info->error), "%s", pass_need == 2 ? "the file's password is wrong" : "the file has a password");
            if (rio) rio->pass = pass_need;
            return 0;
        }
    }
    return 1;
}

/* A link given while another download runs is looked at right away: a page fails at once (and TorBox, if on, can take
 * it) instead of waiting in line */
static void *look_main(void *arg)
{
    static char url[HTTP_URL_MAX], link[HTTP_URL_MAX], final_url[HTTP_URL_MAX];
    static http_opts_t opts;
    http_info_t info;
    char name[256];
    int id = (int)(intptr_t)arg, insecure = 1;
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    int ok = d && d->state == ST_QUEUED;
    if (ok) {
        snprintf(url, sizeof(url), "%s", d->url);
        opts = d->opts;
        insecure = d->insecure;
    }
    pthread_mutex_unlock(&g_lock);
    if (ok) {
        memset(&info, 0, sizeof(info));
        probe(url, insecure, &opts, link, final_url, &info, NULL);
        pthread_mutex_lock(&g_lock);
        d = find(id);
        ok = info.page && g_running && d && d->state == ST_QUEUED && !strcmp(d->url, url);
        if (ok) {
            d->page_error = 1;
            fail_locked(d, PAGE_MSG, 0, name, sizeof(name));
        }
        pthread_mutex_unlock(&g_lock);
        if (ok) tell_failed(id, PAGE_MSG, name);
    }
    memset(&opts, 0, sizeof(opts));
    pthread_mutex_lock(&g_lock);
    g_look_busy = 0;
    pthread_mutex_unlock(&g_lock);
    return NULL;
}

/* Between rounds, with no worker running: asks the site for the file's link again. 1 when the new one
 * gives the same file. */
static int refresh_link(dl_t *d)
{
    static char link[HTTP_URL_MAX], final_url[HTTP_URL_MAX];
    char where[300];
    http_info_t info;
    resolve_info_t ri;
    if (d->stop || !probe(d->url, d->insecure, &d->opts, link, final_url, &info, &ri) || info.page) return 0;
    int os = ri.one_shot;
    memset(&ri, 0, sizeof(ri));
    long long size = info.status == 206 && info.range_total > 0 ? info.range_total : -1;
    if (size != d->size && !os) {
        log_line("dl %d: a new link was asked for, but its size is %lld", d->id, size);
        return 0;
    }
    pthread_mutex_lock(&g_lock);
    snprintf(d->link, sizeof(d->link), "%s", link);
    snprintf(d->final_url, sizeof(d->final_url), "%s", final_url);
    pthread_mutex_unlock(&g_lock);
    http_url_for_log(final_url, where, sizeof(where));
    log_line("dl %d: the file's link was asked for again: %s", d->id, where);
    return 1;
}

/* Seconds left: the bytes left over the average of the last 30 seconds. -1 until there is enough to tell. */
static void update_eta(dl_t *d, ratewin_t *w, long long now)
{
    ratewin_add(w, now, d->recv, 30000);
    double rate = ratewin_rate(w, now, d->recv);
    long long left = d->size - d->done;
    d->eta = d->size > 0 && rate >= 1 ? (double)(left > 0 ? left : 0) / rate : -1;
}

static void check_sha(dl_t *d, const char *path);

/* Connections this download may open: what it asked for, but all the downloads running together share TOTAL_CONNS (many
 * handshakes at once make servers close the connection and the console's network time out) */
#define TOTAL_CONNS 32
static int conns_cap(const dl_t *d)
{
    int cap = TOTAL_CONNS / settings_parallel();
    if (cap < 1) cap = 1;
    return d->conns < cap ? d->conns : cap;
}

static void run(dl_t *d)
{
    char where[300], host[256], msg[192];
    http_info_t info;
    long long t_start = now_ms();

    http_url_for_log(d->url, where, sizeof(where));
    host_of(d->url, host, sizeof(host));
    log_line("dl %d: starting %s, %d connection(s)%s", d->id, where, d->conns, d->insecure ? ", certificate not checked" : "");

    /* 1. Probe */
    resolve_info_t ri;
    int probed = probe(d->url, d->insecure, &d->opts, d->link, d->final_url, &info, &ri);
    d->one_shot = ri.one_shot;
    d->pass_error = ri.pass;
    d->aes_ctr = ri.aes_ctr;
    if (ri.aes_ctr) {
        aes_ctr_init(&d->aes, ri.key);
        memcpy(d->aes_nonce, ri.nonce, sizeof(d->aes_nonce));
    }
    memset(&ri, 0, sizeof(ri));
    if (!probed) {
        d->page_error = info.page;
        if (d->stop) finish_stopped(d, d->stop);
        else fail(d, info.error, info.cert_error);
        return;
    }
    int ranges = info.status == 206 && info.range_total > 0;
    long long size = ranges ? info.range_total : info.status == 200 ? info.length : -1;
    http_url_for_log(d->final_url, where, sizeof(where));
    if (d->one_shot)
        log_line("dl %d: %s is a link for one request: not asked before, one connection", d->id, where);
    else
        log_line("dl %d: %s answers HTTP %d, size %lld, ranges %s%s%s", d->id, where, info.status, size, ranges ? "yes" : "no",
                 info.etag[0] ? ", ETag " : "", info.etag);

    /* A page: refused before anything on disk is touched, so a resumed download keeps its part */
    if (info.page) {
        d->page_error = 1;
        if (d->stop) finish_stopped(d, d->stop);
        else fail(d, PAGE_MSG, 0);
        return;
    }

    d->open = 0;
    /* 2. Name, and whether what is on disk can be kept */
    if (!d->name[0]) {
        char wanted[256];
        if (!info.filename[0] && !http_url_name(d->final_url, wanted, sizeof(wanted)) &&
            !http_url_name(d->link, wanted, sizeof(wanted)))
            snprintf(wanted, sizeof(wanted), "download");
        pick_name(d, info.filename[0] ? info.filename : wanted);
        log_line("dl %d: file name %s", d->id, d->name);
    }
    char part[FS_PATH_MAX + 300];
    part_path(d, part, sizeof(part), ".part");
    const char *why = NULL;
    pthread_mutex_lock(&g_lock);
    if (d->nseg > 0) {
        if (!exists(part)) why = "the temporary file is gone";
        else if (!ranges) why = "the server cannot resume";
        else if (d->size != size) why = "the file size changed on the server";
        else if (d->etag[0] && info.etag[0] && strcmp(d->etag, info.etag)) why = "the file changed on the server (ETag)";
        else if (!d->etag[0] && d->lastmod[0] && info.last_modified[0] && strcmp(d->lastmod, info.last_modified))
            why = "the file changed on the server (Last-Modified)";
    }
    int restart = d->nseg == 0 || why;
    if (restart) {
        d->nseg = 0;
        d->done = 0;
    }
    d->size = size;
    d->ranges = ranges;
    snprintf(d->etag, sizeof(d->etag), "%s", info.etag);
    snprintf(d->lastmod, sizeof(d->lastmod), "%s", info.last_modified);
    pthread_mutex_unlock(&g_lock);
    if (why) log_line("dl %d: starting over: %s", d->id, why);
    else if (!restart) log_line("dl %d: resuming at %lld of %lld", d->id, d->done, d->size);
    notify_ps5(ui_text(UI_DL_STARTED), d->name);

    long long free_b = fs_free_bytes(d->dir);
    if (size > 0 && free_b >= 0 && size - d->done + SPACE_MARGIN > free_b) {
        char need[32], have[32];
        gb(size - d->done, need, sizeof(need));
        gb(free_b, have, sizeof(have));
        snprintf(msg, sizeof(msg), "not enough space: needs %s, %s free", need, have);
        fail(d, msg, 0);
        return;
    }

    d->fd = open(part, O_RDWR | O_CREAT | (restart ? O_TRUNC : 0), 0666);
    if (d->fd < 0) {
        snprintf(msg, sizeof(msg), "cannot create the file (%s)", strerror(errno));
        fail(d, msg, 0);
        return;
    }

    /* 3. Segments: one per connection, none under 1 MiB */
    pthread_mutex_lock(&g_lock);
    if (d->nseg == 0) {
        int n = 1;
        if (ranges && size > 0) {
            n = conns_cap(d);
            while (n > 1 && size / n < MIN_SPLIT) n--;
            /* On an external drive one segment from the start: the other connections split it as they
             * come (acquire_locked, at most SPLIT_AHEAD ahead). Spreading them over the file here put one at
             * 21 GB of a 28 GB update and the drive stood still while the console zeroed up to there --
             * 0.16.31 only fixed the later splits (16/12). */
            if (split_ahead(d) > 0) n = 1;
        }
        long long step = size > 0 ? size / n : 0;
        for (int i = 0; i < n; i++) {
            d->seg[i].start = d->seg[i].pos = step * i;
            d->seg[i].end = size > 0 ? (i == n - 1 ? size - 1 : step * (i + 1) - 1) : -1;
        }
        d->nseg = n;
    }
    for (int i = 0; i < d->nseg; i++) d->seg[i].owner = -1;
    d->accepted = d->refused = 0;
    d->werr[0] = 0;
    pthread_mutex_unlock(&g_lock);
    save_part(d);

    /* 4. Connections, in rounds: a round that ends with work left and some progress starts another
     * with as many connections as the server took */
    long long done_at_start = d->done, last_save = now_ms();
    ratewin_t eta_win;
    eta_win.n = 0;
    d->recv = d->done;
    /* the speed shown: bytes over the last ~5 s (20 looks, 250 ms apart) -- 8 looks (~1.75 s) jumped about,
     * 3.08..3.50 MB/s for a steady 3.41 measured on console 15/12 (0.16.21) */
    long long samples_t[20], samples_b[20];
    int ns = 0, rounds_idle = 0, refreshed = 0, nworkers = ranges ? conns_cap(d) : 1, mem_waits = 0;
    __atomic_store_n(&d->nomem, 0, __ATOMIC_RELEASE);
    for (;;) {
        long long round_start_done = d->done;
        for (int i = 0; i < nworkers; i++) {
            worker_t *w = &d->w[i];
            memset(w, 0, sizeof(*w));
            w->d = d;
            w->idx = i;
            snprintf(w->name, sizeof(w->name), "dl%d.%d", d->id % 100, i + 1);
            w->started = thread_start(&w->th, worker_main, w, w->name);
            if (!w->started) w->finished = 1;
        }
        for (;;) {
            sleep_ms(250);
            long long now = now_ms();
            int alive = 0;
            for (int i = 0; i < nworkers; i++)
                if (!__atomic_load_n(&d->w[i].finished, __ATOMIC_ACQUIRE)) alive++;
            pthread_mutex_lock(&g_lock);
            if (d->stop) {
                for (int i = 0; i < nworkers; i++)
                    if (d->w[i].conn) http_abort(d->w[i].conn);
            }
            if (ns == 20) {
                memmove(samples_t, samples_t + 1, sizeof(samples_t[0]) * 19);
                memmove(samples_b, samples_b + 1, sizeof(samples_b[0]) * 19);
                ns = 19;
            }
            samples_t[ns] = now;
            samples_b[ns] = d->recv;
            ns++;
            if (ns > 1 && samples_t[ns - 1] > samples_t[0])
                d->speed = (double)(samples_b[ns - 1] - samples_b[0]) * 1000.0 / (double)(samples_t[ns - 1] - samples_t[0]);
            if (now > t_start) d->avg = (double)(d->recv - done_at_start) * 1000.0 / (double)(now - t_start);
            update_eta(d, &eta_win, now);
            pthread_mutex_unlock(&g_lock);
            if (now - last_save >= 2000) {
                save_part(d);
                last_save = now;
                /* The daemon republishes queue.json too, so a passive app sees the bytes and the bar
                 * move while it downloads -- otherwise "done" only reaches the file on a state change,
                 * leaving the bar frozen at 0 for the whole download (reported on console 09/12). The PC
                 * reads its own memory, so it needs none of this. */
                if (g_is_daemon) {
                    pthread_mutex_lock(&g_lock);
                    save_queue_locked();
                    pthread_mutex_unlock(&g_lock);
                }
            }
            if (!alive) break;
        }
        for (int i = 0; i < nworkers; i++)
            if (d->w[i].started) pthread_join(d->w[i].th, NULL);
        pthread_mutex_lock(&g_lock);
        int complete = complete_locked(d);
        int accepted = d->accepted;
        pthread_mutex_unlock(&g_lock);
        if (complete || d->stop) break;
        int nomem = __atomic_exchange_n(&d->nomem, 0, __ATOMIC_ACQ_REL);
        if (nomem && d->done == round_start_done) {
            /* Nothing ran for want of memory (other downloads or an extraction hold it): wait for it instead
             * of failing, without asking the site for the link again. Up to 30 minutes. */
            if (++mem_waits > 180) {
                snprintf(d->werr, sizeof(d->werr), "the PS4 had no free memory for this download for 30 minutes (too much at once)");
                break;
            }
            if (mem_waits == 1 || mem_waits % 30 == 0)
                log_line("dl %d: no free memory for a connection now (other downloads or an extraction): waiting", d->id);
            nworkers = 1;
            backoff(d, 10);
            continue;
        }
        mem_waits = 0;
        rounds_idle = d->done > round_start_done ? 0 : rounds_idle + 1;
        /* A link the site gives at each start lasts some hours (TorBox: 3): a new one is asked for */
        if (rounds_idle && refreshed < MAX_REFRESH && strcmp(d->url, d->link) && refresh_link(d)) {
            refreshed++;
            rounds_idle = 0;
        }
        if (rounds_idle >= MAX_ROUNDS) break;
        nworkers = ranges ? (accepted > 0 ? accepted : 1) : 1;
        if (nworkers > conns_cap(d)) nworkers = conns_cap(d);
        log_line("dl %d: round ended with work left (%s); again with %d connection(s)", d->id,
                 d->werr[0] ? d->werr : "no error", nworkers);
        backoff(d, rounds_idle ? 5 : 1);
    }

    /* 5. The outcome */
    long long secs10 = (now_ms() - t_start) / 100;
    pthread_mutex_lock(&g_lock);
    int complete = complete_locked(d), stop = d->stop;
    double avg = d->avg;
    int accepted = d->accepted, refused = d->refused;
    pthread_mutex_unlock(&g_lock);
    log_line("dl %d: %lld bytes in %lld.%lld s, average %.2f MB/s, %d connection(s) at most, %d refused", d->id,
             d->done - done_at_start, secs10 / 10, secs10 % 10, avg / (1024.0 * 1024.0), accepted, refused);
    http_log_pools();
    if (complete) fsync(d->fd);
    close(d->fd);
    d->fd = -1;

    if (stop == STOP_CANCEL) {
        finish_stopped(d, stop);
        return;
    }
    if (complete) {
        char final_path[FS_PATH_MAX + 300], json[FS_PATH_MAX + 300];
        part_path(d, json, sizeof(json), ".part.json");
        char was[sizeof(d->name)];
        snprintf(was, sizeof(was), "%s", d->name);
        if (d->late_name[0]) {
            /* the .part keeps its path; only the finished file takes the server's name */
            pick_name(d, d->late_name);
            d->late_name[0] = 0;
        }
        snprintf(final_path, sizeof(final_path), "%s/%s", d->dir, d->name);
        if (exists(final_path)) {
            char old[256];
            snprintf(old, sizeof(old), "%s", d->name);
            pick_name(d, old);
            snprintf(final_path, sizeof(final_path), "%s/%s", d->dir, d->name);
        }
        if (rename(part, final_path) != 0) {
            snprintf(msg, sizeof(msg), "the file is complete but could not be renamed (%s)", strerror(errno));
            snprintf(d->name, sizeof(d->name), "%s", was); /* the .part is still under its old name */
            fail(d, msg, 0);
            return;
        }
        unlink(json);
        pthread_mutex_lock(&g_lock);
        d->state = ST_DONE;
        record(d, 1);
        memset(&d->opts, 0, sizeof(d->opts));
        d->speed = 0;
        d->error[0] = 0;
        g_dirty = 1;
        pthread_mutex_unlock(&g_lock);
        log_line("dl %d: done: %s", d->id, final_path);
        notify_ps5(ui_text(UI_DL_DONE), d->name);
        check_sha(d, final_path);
        pthread_mutex_lock(&g_lock);
        int after = d->after, del = d->after_del;
        char pw[sizeof(d->after_pw)];
        memcpy(pw, d->after_pw, sizeof(pw));
        wipe_mem(d->after_pw, sizeof(d->after_pw));
        pthread_mutex_unlock(&g_lock);
        if (after && g_done_handler) g_done_handler(final_path, pw, del);
        else if (after) log_line("dl %d: marked to extract and install, but this side cannot (no daemon)", d->id);
        wipe_mem(pw, sizeof(pw));
        return;
    }
    save_part(d);
    if (stop == STOP_PAUSE || stop == STOP_SHUTDOWN) {
        finish_stopped(d, stop);
        return;
    }
    if (stop == STOP_FATAL) {
        fail(d, d->error, 0);
        return;
    }
    fail(d, d->werr[0] ? d->werr : "the server stopped sending", 0);
}

/* With a SHA-256 given by the user: reads the finished file and compares. A different hash is only reported: the file stays. */
static void check_sha(dl_t *d, const char *path)
{
    if (!d->sha[0]) return;
    pthread_mutex_lock(&g_lock);
    d->sha_res = 1;
    pthread_mutex_unlock(&g_lock);
    int fd = open(path, O_RDONLY);
    char *buf = fd >= 0 ? big_alloc(1 << 20) : NULL;
    sha256_t c;
    uint8_t out[32];
    char hex[65];
    sha256_init(&c);
    ssize_t n;
    while (buf && (n = read(fd, buf, 1 << 20)) > 0) sha256_update(&c, buf, (size_t)n);
    int ok = buf && n == 0;
    if (fd >= 0) close(fd);
    big_free(buf);
    sha256_final(&c, out);
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", out[i]);
    pthread_mutex_lock(&g_lock);
    d->sha_res = ok && !strcasecmp(hex, d->sha) ? 2 : 3;
    int res = d->sha_res;
    pthread_mutex_unlock(&g_lock);
    log_line("dl %d: SHA-256 %s", d->id, !ok ? "could not be read" : res == 2 ? "matches" : "is DIFFERENT from the one given");
    if (res == 3) notify_ps5("%s: SHA-256 different", d->name);
}

int dl_set_sha256(int id, const char *hex)
{
    if (!hex || strlen(hex) != 64) return 0;
    if (id < 0) {
        /* A pending passive dl_add() from moments ago, same request: fold the hash into that
         * still-uncollected "add" command instead (the daemon has not assigned a real id yet). */
        int ok = 0;
        pthread_mutex_lock(&g_lock);
        if (g_passive && g_pending_path[0]) {
            char *s = read_file(g_pending_path);
            if (s) {
                char *brace = strrchr(s, '}');
                if (brace) {
                    jb_t b;
                    jb_init(&b);
                    jb_printf(&b, "%.*s,\"sha256\":", (int)(brace - s), s);
                    jb_str(&b, hex);
                    jb_printf(&b, "}");
                    if (!b.failed) ok = write_file(g_pending_path, b.buf, b.len);
                    jb_free(&b);
                }
                free(s);
            }
        }
        pthread_mutex_unlock(&g_lock);
        return ok;
    }
    if (g_passive) {
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{\"cmd\":\"set_sha256\",\"id\":%d,\"sha256\":", id);
        jb_str(&b, hex);
        jb_printf(&b, "}");
        int ok = 0;
        if (!b.failed) ok = relay(b.buf, b.len);
        jb_free(&b);
        return ok;
    }
    int ok = 0;
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    if (d) {
        snprintf(d->sha, sizeof(d->sha), "%s", hex);
        ok = 1;
    }
    pthread_mutex_unlock(&g_lock);
    return ok;
}

void dl_set_done_handler(void (*fn)(const char *path, const char *password, int del_archive))
{
    g_done_handler = fn;
}

int dl_set_after(int id, int del_archive, const char *password)
{
    const char *pw = password ? password : "";
    if (strlen(pw) >= 256) return 0;
    if (g_passive) {
        jb_t b;
        jb_init(&b);
        int ok = 0;
        if (id < 0) {
            /* A pending passive dl_add(): fold it into that "add" command, as dl_set_sha256() does */
            pthread_mutex_lock(&g_lock);
            char *s = g_pending_path[0] ? read_file(g_pending_path) : NULL;
            char *brace = s ? strrchr(s, '}') : NULL;
            if (brace) {
                jb_printf(&b, "%.*s,\"after\":1,\"after_del\":%d,\"after_pw\":", (int)(brace - s), s, del_archive ? 1 : 0);
                jb_str(&b, pw);
                jb_printf(&b, "}");
                if (!b.failed) ok = write_file(g_pending_path, b.buf, b.len);
            }
            pthread_mutex_unlock(&g_lock);
            if (s) {
                wipe_mem(s, strlen(s));
                free(s);
            }
        } else {
            jb_printf(&b, "{\"cmd\":\"set_after\",\"id\":%d,\"after_del\":%d,\"after_pw\":", id, del_archive ? 1 : 0);
            jb_str(&b, pw);
            jb_printf(&b, "}");
            if (!b.failed) ok = relay(b.buf, b.len);
        }
        if (b.buf) wipe_mem(b.buf, b.len);
        jb_free(&b);
        return ok;
    }
    int ok = 0;
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    if (d) {
        d->after = 1;
        d->after_del = del_archive ? 1 : 0;
        snprintf(d->after_pw, sizeof(d->after_pw), "%s", pw);
        g_dirty = 1;
        ok = 1;
    }
    pthread_mutex_unlock(&g_lock);
    return ok;
}

static void *runner_main(void *arg)
{
    runner_t *r = arg;
    run(r->dl);
    pthread_mutex_lock(&g_lock);
    r->busy = 0;
    r->dl = NULL;
    pthread_mutex_unlock(&g_lock);
    return NULL;
}

static int runners_busy_locked(void)
{
    int n = 0;
    for (int i = 0; i < MAX_RUNNERS; i++) n += g_run[i].busy;
    return n;
}

/* Active side only (the daemon, or the app when no daemon is running): touches
 * STATE_DIR/daemon.heartbeat so any passive side can tell this side is alive (daemon_alive(),
 * below). Harmless for the app to also do -- it just means "whoever is active is alive". */
static void heartbeat_touch(void)
{
    char path[FS_PATH_MAX + 32];
    snprintf(path, sizeof(path), "%s/daemon.heartbeat", g_state_dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    /* + this binary's build: an app with a newer daemon inside replaces an older one (0.16.23). Older
     * readers take only the first number (atoll), so the format stays compatible both ways. */
    fprintf(f, "%lld %d\n", (long long)time(NULL), PSDM_BUILD);
    fclose(f);
}

/* Builds an http_opts_t from whichever of cookie/auth/referer/agent are present in obj. Returns 1
 * (and fills *out) if at least one was present, 0 (out untouched) if none were -- callers that
 * distinguish "no opts given" from "opts given, all empty" (dl_set_url) need that. */
static int opts_from_json(const char *obj, http_opts_t *out)
{
    int any = 0;
    http_opts_t o;
    memset(&o, 0, sizeof(o));
    for (int k = 0; k < 4; k++) {
        if (!json_get(obj, k_opt[k].key)) continue;
        any = 1;
        json_str(obj, k_opt[k].key, (char *)&o + k_opt[k].at, k_opt[k].size);
    }
    if (any) *out = o;
    return any;
}

/* Applies one relayed command (written by the passive side's dl_add/dl_pause/.../relay()) and
 * removes the file whether it succeeded or not -- a command this side cannot make sense of (a
 * download already gone, say) is not worth retrying forever. Called with no lock held: it goes
 * through the same public dl_*() functions the app's own web.c calls, which take g_lock themselves. */
/* The inbox (0.16.32). Anyone who can write /data/ps4dm -- GoldHEN's FTP has no password -- can drop commands
 * here; a secret key would sit in a file that same FTP reads, so there is no real lock to add, and the daemon
 * only touches the allowed drives (fs_resolve), as that FTP already can. What is guarded: a command older than
 * INBOX_MAX_AGE is dropped (the daemon was down, and a delete or download asked for then must not happen now);
 * at most INBOX_PER_TICK commands per pass, so a flood cannot stall the daemon's loop; files above
 * INBOX_MAX_SIZE are not read; unknown commands are logged. */
#define INBOX_MAX_AGE  300
#define INBOX_PER_TICK 16
#define INBOX_MAX_SIZE (256 * 1024)

static void inbox_apply_one(const char *path)
{
    long long sz = file_size_of(path);
    char *s = sz >= 0 && sz <= INBOX_MAX_SIZE ? read_file(path) : NULL;
    if (!s) {
        if (sz > INBOX_MAX_SIZE) log_line("dl: dropped an inbox file of %lld bytes (commands are small)", sz);
        unlink(path);
        return;
    }
    char cmd[32] = "";
    json_str(s, "cmd", cmd, sizeof(cmd));
    long long ts = (long long)json_num(s, "ts", 0), age = (long long)time(NULL) - ts;
    /* a command already waiting here for the running file job (an extraction behind a long one) keeps waiting */
    int waiting = !strcmp(path, g_extract_waiting) || !strcmp(path, g_fileop_waiting);
    if (ts > 0 && age > INBOX_MAX_AGE && !waiting) {
        log_line("dl: dropped a stale \"%s\" command (%lld s old: the daemon was not running when it was asked)", cmd, age);
        wipe_mem(s, strlen(s)); /* an extract or an add can carry a password */
        free(s);
        unlink(path);
        return;
    }
    int id = (int)json_num(s, "id", 0);
    char err[192];
    if (!strcmp(cmd, "add")) {
        char url[HTTP_URL_MAX], dir[FS_PATH_MAX], name[256], sha[72] = "";
        url[0] = dir[0] = name[0] = 0;
        json_str(s, "url", url, sizeof(url));
        json_str(s, "dir", dir, sizeof(dir));
        json_str(s, "name", name, sizeof(name));
        json_str(s, "sha256", sha, sizeof(sha));
        int conns = (int)json_num(s, "conns", 0);
        int insecure = (int)json_num(s, "insecure", 0);
        http_opts_t opts;
        memset(&opts, 0, sizeof(opts));
        opts_from_json(s, &opts);
        err[0] = 0;
        int newid = dl_add(url, dir, name, conns, insecure, &opts, err, sizeof(err));
        if (newid > 0 && sha[0]) dl_set_sha256(newid, sha);
        if (newid > 0 && json_num(s, "after", 0)) {
            char pw[256] = "";
            json_str(s, "after_pw", pw, sizeof(pw));
            dl_set_after(newid, (int)json_num(s, "after_del", 0), pw);
            wipe_mem(pw, sizeof(pw));
        }
        /* dl_add() fails silently to its caller (just a 0 return + err[]) because the app's own
         * passive-mode caller already turns that into a page-visible error. Relayed through the
         * inbox, though, there is no caller left to show it to -- confirmed on console 08/12 that a
         * full queue (MAX_DL reached, all old test entries never cleaned up) made every relayed add
         * disappear with zero trace: the command file still got deleted below, same as a successful
         * one, so it looked exactly like nothing had happened. */
        if (newid <= 0) log_line("dl: the daemon could not apply a relayed add (%s): %s", url, err[0] ? err : "unknown error");
        /* 0.16.19: tell the app too, so the page shows why (a USB folder that is gone, a full queue...) */
        long long tag = (long long)json_num(s, "tag", 0);
        if (tag > 0) {
            char fp[FS_PATH_MAX + 48];
            jb_t b;
            jb_init(&b);
            jb_printf(&b, "{\"tag\":%lld,\"ok\":%s,\"id\":%d,\"error\":", tag, newid > 0 ? "true" : "false", newid > 0 ? newid : 0);
            jb_str(&b, newid > 0 ? "" : err[0] ? err : "unknown error");
            jb_printf(&b, "}");
            snprintf(fp, sizeof(fp), "%s/answers/add-%lld.json", g_state_dir, tag);
            if (b.failed || !write_file(fp, b.buf, b.len)) log_line("dl: could not write %s", fp);
            jb_free(&b);
        }
    } else if (!strcmp(cmd, "pause")) {
        dl_pause(id);
    } else if (!strcmp(cmd, "resume")) {
        dl_resume(id);
    } else if (!strcmp(cmd, "retry")) {
        char pass[128];
        int has_pass = json_get(s, "pass") && json_str(s, "pass", pass, sizeof(pass));
        dl_retry(id, (int)json_num(s, "insecure", -1), has_pass ? pass : NULL);
        memset(pass, 0, sizeof(pass));
    } else if (!strcmp(cmd, "remove")) {
        dl_remove(id);
    } else if (!strcmp(cmd, "clear_finished")) {
        dl_clear_finished();
    } else if (!strcmp(cmd, "set_url")) {
        char url[HTTP_URL_MAX] = "";
        json_str(s, "url", url, sizeof(url));
        http_opts_t opts;
        int has = opts_from_json(s, &opts);
        dl_set_url(id, url, has ? &opts : NULL, (int)json_num(s, "open", 1), err, sizeof(err));
    } else if (!strcmp(cmd, "set_after")) {
        char pw[256] = "";
        json_str(s, "after_pw", pw, sizeof(pw));
        dl_set_after(id, (int)json_num(s, "after_del", 0), pw);
        wipe_mem(pw, sizeof(pw));
    } else if (!strcmp(cmd, "set_sha256")) {
        char sha[72] = "";
        json_str(s, "sha256", sha, sizeof(sha));
        dl_set_sha256(id, sha);
    } else if (!strcmp(cmd, "extract")) {
        /* It may carry an archive password: the buffer is wiped before it is freed, either way. */
        int used = 1;
        if (!g_extract_handler) log_line("dl: an extract command was relayed, but this build cannot extract: dropped");
        else used = g_extract_handler(s);
        size_t n = strlen(s);
        volatile char *v = s;
        for (size_t i = 0; i < n; i++) v[i] = 0;
        if (!used) {
            /* Another file job is still running here: keep the file, try again next tick. Logged once
             * per command, not every 250ms. */
            if (strcmp(g_extract_waiting, path)) {
                snprintf(g_extract_waiting, sizeof(g_extract_waiting), "%s", path);
                log_line("dl: a relayed extraction waits for the file job that is running now");
            }
            free(s);
            return;
        }
        g_extract_waiting[0] = 0;
    } else if (!strcmp(cmd, "install")) {
        if (!g_install_handler)
            log_line("dl: an install command was relayed, but this build cannot install: dropped");
        else
            g_install_handler(s); /* always used up: the handler starts its own thread */
    } else if (!strcmp(cmd, "selfupdate")) {
        if (!g_selfupdate_handler)
            log_line("dl: an update install was relayed, but this build cannot install: dropped");
        else
            g_selfupdate_handler(s); /* always used up: the handler starts its own thread */
    } else if (!strcmp(cmd, "ask")) {
        /* 0.16.14: the sandboxed app cannot see the USB/external drives (they are not in its sandbox, so
         * stat("/mnt/usb0") fails there) -- the daemon reads the folder or the PKGs for it and leaves the
         * page's JSON in answers/<tag>.json */
        char what[16] = "", target[FS_PATH_MAX] = "", fp[FS_PATH_MAX + 48];
        json_str(s, "what", what, sizeof(what));
        json_str(s, "path", target, sizeof(target));
        long long tag = (long long)json_num(s, "tag", 0);
        jb_t b;
        jb_init(&b);
        if (!g_ask_handler || !g_ask_handler(what, target, &b)) {
            jb_free(&b);
            jb_init(&b);
            jb_printf(&b, "{\"ok\":false,\"error\":\"the daemon cannot answer this\"}");
        }
        snprintf(fp, sizeof(fp), "%s/answers/%lld.json", g_state_dir, tag);
        if (b.failed || !write_file(fp, b.buf, b.len)) log_line("dl: could not write %s", fp);
        jb_free(&b);
    } else if (!strcmp(cmd, "fsop")) {
        /* 0.16.13: rename / new folder for a passive app (EPERM there on other programs' files). Instant,
         * so the app waits for the answer in fsop.json (matched by tag) and the page gets it right away.
         * fs_rename also tells the queue when a download's folder or file was renamed (path_changed). */
        char op[16] = "", target[FS_PATH_MAX] = "", name[256] = "", fp[FS_PATH_MAX + 16];
        json_str(s, "op", op, sizeof(op));
        json_str(s, "path", target, sizeof(target));
        json_str(s, "name", name, sizeof(name));
        long long tag = (long long)json_num(s, "tag", 0);
        err[0] = 0;
        int ok = !strcmp(op, "rename") ? fs_rename(target, name, err, sizeof(err))
               : !strcmp(op, "mkdir")  ? fs_mkdir(target, err, sizeof(err))
                                        : (snprintf(err, sizeof(err), "unknown file operation"), 0);
        if (!ok) log_line("dl: the daemon refused a relayed %s of %s: %s", op, target, err);
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{\"tag\":%lld,\"ok\":%s,\"error\":", tag, ok ? "true" : "false");
        jb_str(&b, ok ? "" : err);
        jb_printf(&b, "}");
        snprintf(fp, sizeof(fp), "%s/fsop.json", g_state_dir);
        if (b.failed || !write_file(fp, b.buf, b.len)) log_line("dl: could not write %s", fp);
        jb_free(&b);
    } else if (!strcmp(cmd, "fileop")) {
        /* 0.16.13: copy/move/delete relayed by a passive app. The app is sandboxed and gets EPERM on files
         * other programs made (confirmed on console: the .iso files in /data/rpcs3/games, 0.16.8 log); the daemon is
         * not. Same checks as the app's own jobs: inside the allowed drives (realpath), never a drive itself,
         * never a file a download or an installation is using. */
        char op[16] = "", to[FS_PATH_MAX] = "";
        json_str(s, "op", op, sizeof(op));
        json_str(s, "to", to, sizeof(to));
        long long tag = (long long)json_num(s, "tag", 0);
        if (fs_job_running()) {
            /* another job (an extraction, say) is running here: keep the file, try again next tick */
            if (strcmp(g_fileop_waiting, path)) {
                snprintf(g_fileop_waiting, sizeof(g_fileop_waiting), "%s", path);
                log_line("dl: a relayed %s waits for the file job that is running now", op);
            }
            free(s);
            return;
        }
        g_fileop_waiting[0] = 0;
        enum { FILEOP_MAX = 256 };
        char **list = calloc(FILEOP_MAX, sizeof(char *));
        int n = 0;
        const char *p = json_get(s, "paths"), *item;
        while (list && p && n < FILEOP_MAX && (p = json_next(p, &item)) != NULL) {
            if (!(list[n] = malloc(FS_PATH_MAX)) || !json_str_at(item, list[n], FS_PATH_MAX)) {
                free(list[n]);
                list[n] = NULL;
                break;
            }
            n++;
        }
        err[0] = 0;
        int ok = 0, known = !strcmp(op, "delete") || !strcmp(op, "move") || !strcmp(op, "copy");
        if (!list) {
            snprintf(err, sizeof(err), "out of memory");
        } else if (!known) {
            snprintf(err, sizeof(err), "unknown file operation");
        } else {
            fs_job_next_tag(tag);
            ok = !strcmp(op, "delete") ? fs_delete((const char *const *)list, n, err, sizeof(err))
                                       : fs_paste(!strcmp(op, "move"), (const char *const *)list, n, to, err, sizeof(err));
        }
        if (!ok) {
            fs_job_refused(known ? op : "delete", tag, n ? list[0] : "", err);
            log_line("dl: the daemon refused a relayed %s: %s", op, err[0] ? err : "unknown error");
        }
        for (int i = 0; i < n; i++) free(list[i]);
        free(list);
    } else if (!strcmp(cmd, "job_cancel")) {
        /* The daemon owns the running file job (an extraction, say); cancel it here */
        fs_job_cancel();
    } else {
        static int told;
        if (told++ < 10) log_line("dl: unknown inbox command \"%.31s\": dropped", cmd);
    }
    free(s);
    /* If this fails (e.g. the inbox folder's permissions don't let this process delete from it --
     * confirmed to happen on real hardware, see daemon/ps4dm-daemon/main.c), the very same command
     * gets applied again next tick, and the tick after that, forever: log it instead of staying
     * silent about a bug that otherwise only shows up as the same download appearing many times. */
    if (unlink(path) != 0) log_line("dl: could not remove applied inbox command %s: %s (will retry forever if this keeps happening)", path, strerror(errno));
}

/* Active side only: picks up every command the passive side (the app, when the daemon is the one
 * running the queue) left behind, applies each one and deletes it. */
static void inbox_drain(void)
{
    DIR *dp = opendir(g_inbox_dir);
    if (!dp) return;
    struct dirent *e;
    int done = 0;
    while (done < INBOX_PER_TICK && (e = readdir(dp)) != NULL) {
        size_t n = strlen(e->d_name);
        if (n < 6 || strcmp(e->d_name + n - 5, ".json")) continue;
        char path[FS_PATH_MAX + 32];
        snprintf(path, sizeof(path), "%s/%s", g_inbox_dir, e->d_name);
        inbox_apply_one(path);
        done++; /* the rest wait for the next pass, 250 ms later */
    }
    closedir(dp);
}

/* The drive size can take very long on a busy disk (98 s seen on console with 0.16.7). It is read in
 * its own thread, so the scheduler keeps the heartbeat, the inbox and pause/resume going. */
static int g_space_busy;

static void *space_main(void *arg)
{
    (void)arg;
    fs_refresh_space();
    __atomic_store_n(&g_space_busy, 0, __ATOMIC_RELEASE);
    return NULL;
}

static void space_refresh_start(void)
{
    pthread_t t;
    if (__atomic_exchange_n(&g_space_busy, 1, __ATOMIC_ACQ_REL)) return; /* the last one is still reading */
    if (thread_start(&t, space_main, NULL, "drive size")) pthread_detach(t);
    else __atomic_store_n(&g_space_busy, 0, __ATOMIC_RELEASE);
}

static void *sched_main(void *arg)
{
    (void)arg;
    while (g_running) {
        pthread_mutex_lock(&g_lock);
        for (int k = 0; k < MAX_RUNNERS; k++) {
            if (!g_run[k].busy && g_run[k].joinable) {
                pthread_t th = g_run[k].th;
                g_run[k].joinable = 0;
                pthread_mutex_unlock(&g_lock);
                pthread_join(th, NULL);
                pthread_mutex_lock(&g_lock);
            }
        }
        /* start queued downloads while there is room (settings: how many at a time, and the time window) */
        int room = settings_parallel() - runners_busy_locked();
        if (room > 0 && settings_may_start()) {
            while (room > 0) {
                /* the oldest queued download first (ids grow as they are added): a slot freed by a removed
                 * download must not let a newer one pass an older one */
                dl_t *d = NULL;
                for (int i = 0; i < MAX_DL; i++)
                    if (g_dl[i].used && g_dl[i].state == ST_QUEUED && (!d || g_dl[i].id < d->id)) d = &g_dl[i];
                if (!d) break;
                runner_t *r = NULL;
                for (int k = 0; k < MAX_RUNNERS && !r; k++)
                    if (!g_run[k].busy && !g_run[k].joinable) r = &g_run[k];
                if (!r) break;
                d->state = ST_RUNNING;
                d->stop = STOP_NONE;
                d->error[0] = 0;
                d->cert_error = d->page_error = 0;
                d->speed = d->avg = 0;
                d->eta = -1;
                d->active = 0;
                r->busy = 1;
                r->dl = d;
                if (thread_start(&r->th, runner_main, r, "download")) {
                    r->joinable = 1;
                    room--;
                } else {
                    r->busy = 0;
                    r->dl = NULL;
                    d->state = ST_FAILED;
                    snprintf(d->error, sizeof(d->error), "could not start");
                }
                g_dirty = 1;
            }
        }
        if (g_look_joinable && !g_look_busy) {
            pthread_mutex_unlock(&g_lock);
            pthread_join(g_look, NULL);
            pthread_mutex_lock(&g_lock);
            g_look_joinable = 0;
        }
        for (int i = 0; runners_busy_locked() && !g_look_joinable && i < MAX_DL; i++) {
            dl_t *d = &g_dl[i];
            if (!d->used || d->state != ST_QUEUED || !d->open || d->looked) continue;
            d->looked = 1;
            g_look_busy = 1;
            g_look_joinable = thread_start(&g_look, look_main, (void *)(intptr_t)d->id, "link check");
            if (!g_look_joinable) g_look_busy = 0;
            break;
        }
        if (g_dirty) save_queue_locked();
        pthread_mutex_unlock(&g_lock);
        {
            static long long last_space;
            long long now = now_ms();
            if (now - last_space > 15000) {
                last_space = now;
                space_refresh_start();
            }
        }
        if (g_is_daemon) {
            heartbeat_touch();
            inbox_drain();
        }
        sleep_ms(250);
    }
    return NULL;
}

/* 1 when the daemon's heartbeat file was touched in the last HEARTBEAT_FRESH_S seconds, by this
 * process's own clock. True on real hardware whenever the daemon (loaded via elfldr, unsandboxed) and
 * this app (OpenOrbis, running as a signed/sandboxed title) agree on what time it is -- which, on a
 * console confirmed on 08/12, they do not always do: the daemon ran for hours, touching
 * daemon.heartbeat every 250ms the whole time, and this check still never once saw it as fresh across
 * dozens of app launches. So when the direct comparison says "not fresh" but the file exists, fall
 * back to asking a clock-independent question instead: is something touching this file *right now*?
 * Confirmed on the same console (still 08/12) that comparing the filesystem mtime across a 2s wait is
 * not reliable either -- exFAT-style mtimes are commonly quantized to 2s buckets, so a 2s wait can
 * land both reads in the same bucket by bad luck and read as "unchanged" even though it moved. The
 * heartbeat file's own content (the plain integer heartbeat_touch() writes) does not have that
 * problem: it is a wall-clock second count written fresh every 250ms, so comparing two reads of *that*
 * a few seconds apart is a reliable "did this move" check regardless of the filesystem's mtime
 * granularity or whose clock either process trusts. Costs a one-time delay, paid only in this
 * fallback case (no heartbeat file at all, the overwhelmingly common no-daemon case, costs nothing
 * extra; a clock-agreeing fresh daemon is still detected instantly). */
static int daemon_alive(const char *state_dir)
{
    char path[FS_PATH_MAX + 32];
    struct stat st;
    snprintf(path, sizeof(path), "%s/daemon.heartbeat", state_dir);
    if (stat(path, &st) != 0) return 0;
    time_t now = time(NULL);
    if (now >= st.st_mtime && now - st.st_mtime < HEARTBEAT_FRESH_S) return 1;

    char *s1 = read_file(path);
    if (!s1) return 0;
    long long t1 = atoll(s1);
    free(s1);

    sleep_ms(3000);

    char *s2 = read_file(path);
    if (!s2) return 0;
    long long t2 = atoll(s2);
    free(s2);

    return t2 > t1;
}

/* Only meaningful in the app build (see PS4DM_APP above) and only called when daemon_alive() just
 * said no: tries to start a daemon itself, from the console alone, with no PC involved at all. Sends
 * the daemon's own .elf -- embedded into this very binary at build time -- straight to GoldHEN's own
 * PayLoader (port 9090, confirmed on 08/12 to already be listening the moment GoldHEN itself is
 * activated, through its own webkit exploit run in the console's browser -- also no PC needed for
 * that part). This is the exact same port a PC's "nc -q0 <ip> 9090 < ps4dm-daemon.elf" has always
 * been sent to by hand; GoldHEN loading and running an arbitrary raw .elf handed to that port is
 * also how elfldr itself gets loaded in the first place, so there is nothing elfldr-specific about
 * it. If GoldHEN has not been activated yet this boot, connect() simply fails -- completely ordinary
 * (not every console session uses this), logged but never surfaced as an error to the user. After a
 * successful send, waits a fixed few seconds for the new daemon to actually start up and write its
 * first heartbeat, so the daemon_alive() call right after this one (see dl_init()) has a real chance
 * of finding it already -- the app only ever decides active-vs-passive once, at its own startup, so
 * this has to happen before that decision, not after it. Returns 1 if the embedded daemon was handed
 * off to GoldHEN's loader (not proof it actually started -- just that the send succeeded), 0
 * otherwise, with a reason in err/errn either way (err may be NULL, e.g. the boot-time caller in
 * dl_init() below does not need one). */
static int dl_self_load_daemon(const char *state_dir, char *err, size_t errn)
{
#ifdef PS4DM_APP
    (void)state_dir;
    if (DAEMON_ELF_LEN == 0) {
        log_line("dl: self-load: no daemon build is embedded in this app, skipping");
        if (err) snprintf(err, errn, "no daemon build is embedded in this app");
        return 0;
    }
    char ip[INET_ADDRSTRLEN];
    if (!local_ipv4(ip, sizeof(ip))) {
        log_line("dl: self-load: no local IP yet, cannot reach GoldHEN's loader");
        if (err) snprintf(err, errn, "no local IP yet");
        return 0;
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        log_line("dl: self-load: socket() failed: %s", strerror(errno));
        if (err) snprintf(err, errn, "socket() failed: %s", strerror(errno));
        return 0;
    }
    struct timeval tv = { 3, 0 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(9090); /* GoldHEN's own PayLoader -- see daemon/README.md */
    if (inet_pton(AF_INET, ip, &sa.sin_addr) != 1 || connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        log_line("dl: self-load: could not reach GoldHEN's loader at %s:9090 (%s) -- "
                  "GoldHEN may not be active yet this boot", ip, strerror(errno));
        if (err) snprintf(err, errn, "could not reach GoldHEN's loader at %s:9090 -- is GoldHEN active this boot?", ip);
        close(fd);
        return 0;
    }
    size_t sent = 0;
    while (sent < DAEMON_ELF_LEN) {
        ssize_t n = send(fd, DAEMON_ELF + sent, DAEMON_ELF_LEN - sent, 0);
        if (n <= 0) {
            log_line("dl: self-load: send() failed after %zu/%u byte(s): %s", sent, DAEMON_ELF_LEN, strerror(errno));
            if (err) snprintf(err, errn, "send() failed after %zu/%u byte(s): %s", sent, DAEMON_ELF_LEN, strerror(errno));
            close(fd);
            return 0;
        }
        sent += (size_t)n;
    }
    close(fd);
    log_line("dl: self-load: sent the embedded daemon (%u byte(s)) to GoldHEN's loader, waiting for it to start", DAEMON_ELF_LEN);
    sleep_ms(3000);
    return 1;
#else
    (void)state_dir;
    if (err) snprintf(err, errn, "not built into this binary");
    return 0;
#endif
}

/* Public: lets the web page (the "Carregar daemon" button) ask for the same self-load on demand,
 * any time, not just at the app's own startup -- for the one case the automatic attempt in dl_init()
 * cannot cover, GoldHEN only being activated after the app was already open. Does nothing (and says
 * so) if a daemon already looks alive, so pressing it when there is nothing to do is harmless. */
int dl_self_load_daemon_now(char *err, size_t errn)
{
    if (err && errn) err[0] = 0;
    if (g_is_daemon) {
        if (err) snprintf(err, errn, "the daemon does not load another daemon");
        return 0;
    }
    if (daemon_alive(g_state_dir)) {
        if (err) snprintf(err, errn, "a daemon already looks alive -- nothing to do");
        return 0;
    }
    if (!dl_self_load_daemon(g_state_dir, err, errn)) return 0;
    if (!daemon_alive(g_state_dir)) {
        if (err) snprintf(err, errn, "sent it, but no daemon looked alive afterward -- check the daemon's own log");
        return 0;
    }
    return 1;
}

/* 1 if the heartbeat's content changed over the next wait_ms, 0 if it didn't (including "no
 * heartbeat file at all" -- nothing to have moved). Unlike daemon_alive()'s own fallback, this never
 * needs to be clock-skew-safe: both sides of a takeover are standalone elfldr-loaded daemons, not an
 * app-vs-daemon pair, so they share one clock -- but the file's mtime is still coarse (confirmed on
 * hardware 08/12), so content is still what has to be compared. */
static int heartbeat_moved(const char *state_dir, int wait_ms)
{
    char path[FS_PATH_MAX + 32];
    snprintf(path, sizeof(path), "%s/daemon.heartbeat", state_dir);
    char *s1 = read_file(path);
    if (!s1) return 0;
    long long t1 = atoll(s1);
    free(s1);
    sleep_ms(wait_ms);
    char *s2 = read_file(path);
    if (!s2) return 0;
    long long t2 = atoll(s2);
    free(s2);
    return t2 > t1;
}

/* Only called from the standalone daemon binary (never the app) when another daemon's heartbeat
 * already looks alive: a loaded payload is never replaced by GoldHEN when a new one is sent, so
 * without this, updating the daemon would otherwise mean rebooting the whole console every single
 * time (confirmed a real nuisance on hardware 08/12). Asks the currently active one to step down by
 * dropping a request file it polls for (see daemon/ps4dm-daemon/main.c), then waits to see the
 * heartbeat actually stop. Returns 1 if it looks like the old one stepped down in time (so this
 * process should become active itself), 0 if it didn't -- including when the other side is an older
 * daemon binary that predates this and simply never notices the file -- in which case the caller
 * falls back to passive, exactly as if this did not exist. */
static int daemon_request_takeover(const char *state_dir)
{
    char path[FS_PATH_MAX + 32];
    snprintf(path, sizeof(path), "%s/daemon.takeover", state_dir);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "%lld\n", (long long)time(NULL));
        fclose(f);
    }
    int won = 0;
    for (int i = 0; i < 6; i++)
        if (!heartbeat_moved(state_dir, 1000)) {
            won = 1;
            break;
        }
    /* Remove our own request before returning, win or lose. Without this the file lingers and this
     * very daemon's own main loop later sees it and steps itself down -- a self-takeover that killed a
     * PKG install mid-flight on 09/12 (daemon/README.md item 11). The old daemon, if it stepped down,
     * already unlinked it; a second unlink is a harmless no-op. During the up-to-6s wait above the file
     * stayed in place for the old daemon to see (it polls every 250ms), so the takeover still works. */
    unlink(path);
    return won;
}

/* A unique path under g_inbox_dir. Called with g_lock held (serializes g_inbox_seq). */
static void inbox_path(char *out, size_t n)
{
    snprintf(out, n, "%s/%lld-%d-%lld.json", g_inbox_dir, (long long)time(NULL), (int)getpid(), ++g_inbox_seq);
}

/* Writes one relayed command for the daemon to pick up and delete. Called with g_lock held. out_path,
 * when given, gets the path written (so dl_set_sha256() can still amend a just-written "add"). */
static int inbox_write(const char *json, size_t len, char *out_path, size_t out_n)
{
    char path[FS_PATH_MAX + 64];
    inbox_path(path, sizeof(path));
    /* 0.16.32: each command carries when it was written ("ts"), so a daemon that comes back later does not
     * apply a delete or a download asked for long ago (see INBOX_MAX_AGE) */
    int ok;
    if (len > 1 && json[0] == '{') {
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{\"ts\":%lld%s%.*s", (long long)time(NULL), json[1] == '}' ? "" : ",", (int)(len - 1), json + 1);
        ok = !b.failed && write_file(path, b.buf, b.len);
        jb_free(&b);
    } else ok = write_file(path, json, len);
    if (!ok) return 0;
    if (out_path) snprintf(out_path, out_n, "%s", path);
    return 1;
}

/* Passive mode: no scheduler, no runners -- just keep g_dl mirroring what the daemon writes to
 * queue.json, so the UI (dl_state_json/dl_screen_view) stays live. */
/* Passive mode: the daemon's speed is not in its files, so it is worked out here from how its
 * "done" moves. Measured between changes of done, not between reads: the daemon writes its
 * .part.json every 2s and this reads every 1.5s, so per-read deltas would swing between 0 and double. */
static void passive_speeds_locked(void)
{
    static struct { int id; long long done, at; double speed; } prev[MAX_DL];
    long long now = now_ms();
    for (int k = 0; k < MAX_DL; k++) { /* forget downloads that left the list */
        int alive = 0;
        for (int j = 0; j < MAX_DL && !alive && prev[k].id; j++) alive = g_dl[j].used && g_dl[j].id == prev[k].id;
        if (!alive) prev[k].id = 0;
    }
    for (int i = 0; i < MAX_DL; i++) {
        dl_t *d = &g_dl[i];
        if (!d->used) continue;
        int k = 0, fresh = 0;
        while (k < MAX_DL && prev[k].id != d->id) k++;
        if (k == MAX_DL) {
            for (k = 0; k < MAX_DL && prev[k].id; k++) {}
            if (k == MAX_DL) continue;
            fresh = 1;
        }
        if (fresh || d->state != ST_RUNNING || d->done < prev[k].done) {
            prev[k].id = d->id;
            prev[k].done = d->done;
            prev[k].at = now;
            prev[k].speed = 0;
        } else if (d->done > prev[k].done && now > prev[k].at) {
            double inst = (double)(d->done - prev[k].done) * 1000.0 / (double)(now - prev[k].at);
            prev[k].speed = prev[k].speed > 0 ? 0.6 * prev[k].speed + 0.4 * inst : inst;
            prev[k].done = d->done;
            prev[k].at = now;
        } else if (now - prev[k].at > 8000) {
            prev[k].speed = 0; /* nothing moved for a while */
        }
        if (d->state != ST_RUNNING) continue;
        d->speed = d->avg = prev[k].speed;
        d->eta = prev[k].speed > 0 && d->size > 0 ? (double)(d->size - d->done) / prev[k].speed : -1;
        if (d->pub_speed >= 0) { /* the daemon measures it itself: better than what two file reads can tell */
            int stalled = now - prev[k].at > 8000;
            d->speed = stalled ? 0 : (double)d->pub_speed;
            d->avg = (double)d->pub_avg;
            d->eta = stalled ? -1 : (double)d->pub_eta;
        }
    }
}

/* The running daemon's build, from its heartbeat ("<time> <build>"); 0 for a daemon older than 0.16.23,
 * which wrote only the time. */
static int heartbeat_build(const char *state_dir)
{
    char path[FS_PATH_MAX + 32];
    snprintf(path, sizeof(path), "%s/daemon.heartbeat", state_dir);
    char *s = read_file(path);
    if (!s) return -1;
    long long t = 0;
    int build = 0;
    int n = sscanf(s, "%lld %d", &t, &build);
    free(s);
    return n == 2 ? build : 0;
}

static int state_file_running(const char *name)
{
    char path[FS_PATH_MAX + 32];
    snprintf(path, sizeof(path), "%s/%s", g_state_dir, name);
    char *s = read_file(path);
    int r = s && strstr(s, "\"state\":\"running\"") != NULL;
    free(s);
    return r;
}

/* App, passive: the daemon running is older than the one inside this app (an older app started it -- seen
 * on console 15/12: the 0.16.21 app, still installed, loaded its 0.16.21 daemon; the 0.16.22 app then just
 * used it, and the page waited for job numbers that old daemon never wrote). Sends the embedded one, which
 * asks the old one to step down (daemon_request_takeover). Only with nothing running: a download, a file
 * job or an install would be cut. Returns 1 when it sent it. */
static int maybe_update_daemon(void)
{
    static int told;
    if (g_is_daemon || !g_passive) return 0;
    int build = heartbeat_build(g_state_dir);
    if (build < 0 || build >= PSDM_BUILD) return 0;
    int busy = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL && !busy; i++)
        busy = g_dl[i].used && (g_dl[i].state == ST_RUNNING || g_dl[i].state == ST_QUEUED);
    pthread_mutex_unlock(&g_lock);
    if (!busy) busy = state_file_running("fsjob.json") || state_file_running("install.json");
    if (busy) {
        if (!told) log_line("dl: the daemon running is older (build %d, this app has %d): it is replaced once nothing is running", build, PSDM_BUILD);
        told = 1;
        return 0;
    }
    log_line("dl: the daemon running is older (build %d): replacing it with the one in this app (build %d)", build, PSDM_BUILD);
    told = 0;
    return dl_self_load_daemon(g_state_dir, NULL, 0);
}

static void *passive_main(void *arg)
{
    (void)arg;
    int ticks = 0;
    while (g_running) {
        pthread_mutex_lock(&g_lock);
        load_queue();
        passive_speeds_locked();
        pthread_mutex_unlock(&g_lock);
        /* about once a minute: an older daemon that was busy may be free to be replaced now */
        if (++ticks >= 40) {
            ticks = 0;
            maybe_update_daemon();
        }
        sleep_ms(1500);
    }
    return NULL;
}

/* ---------------------------------------------------------------- API */

/* Call before dl_init(), only from the standalone daemon binary: makes the scheduler, once active,
 * also touch daemon.heartbeat and drain inbox/ -- see daemon/README.md. The app never calls this,
 * so its own active mode behaves exactly as before (no heartbeat writes of its own to confuse a
 * later restart into thinking a daemon is running). */
void dl_daemon_mode(void)
{
    g_is_daemon = 1;
}

int dl_init(const char *state_dir)
{
    snprintf(g_state_dir, sizeof(g_state_dir), "%s", state_dir);
    snprintf(g_inbox_dir, sizeof(g_inbox_dir), "%s/inbox", state_dir);
    mkdir(g_inbox_dir, 0755);
    {
        /* answers to the app's "ask" requests (0.16.14); the app deletes each one it reads */
        char ans[FS_PATH_MAX + 16];
        snprintf(ans, sizeof(ans), "%s/answers", state_dir);
        mkdir(ans, 0777);
        chmod(ans, 0777);
    }
    /* Only the app (never the daemon calling this on itself) gets here with no daemon alive yet --
     * give it one shot at starting one itself, with no PC involved, before deciding active-vs-passive
     * below. See dl_self_load_daemon(). */
    if (!g_is_daemon && !daemon_alive(state_dir)) dl_self_load_daemon(state_dir, NULL, 0);
    g_passive = daemon_alive(state_dir);
    /* The app always just accepts that verdict (there is an active side or there isn't). A
     * standalone daemon finding another one already active instead asks it to step down, since
     * nothing else will ever do that for it -- see daemon_request_takeover(). */
    if (g_passive && g_is_daemon) g_passive = !daemon_request_takeover(state_dir);
    load_queue();
    maybe_update_daemon(); /* the app: an older daemon is replaced by the one inside it (0.16.23) */
    g_running = 1;
    if (!thread_start(&g_sched, g_passive ? passive_main : sched_main, NULL, g_passive ? "downloads(passive)" : "downloads")) {
        g_running = 0;
        return 0;
    }
    if (g_passive) log_line("dl: the daemon is active, showing its queue (not downloading here)");
    return 1;
}

void dl_stop(void)
{
    if (g_passive) {
        /* Never touched queue.json: the daemon owns it, nothing of ours to save. */
        if (g_running) {
            g_running = 0;
            pthread_join(g_sched, NULL);
        }
        return;
    }
    pthread_mutex_lock(&g_lock);
    for (int k = 0; k < MAX_RUNNERS; k++)
        if (g_run[k].dl) g_run[k].dl->stop = STOP_SHUTDOWN;
    pthread_mutex_unlock(&g_lock);
    if (!g_running) return;
    g_running = 0;
    pthread_join(g_sched, NULL);
    for (int k = 0; k < MAX_RUNNERS; k++) {
        if (g_run[k].joinable) {
            pthread_join(g_run[k].th, NULL);
            g_run[k].joinable = 0;
        }
    }
    if (g_look_joinable) {
        pthread_join(g_look, NULL);
        g_look_joinable = 0;
    }
    pthread_mutex_lock(&g_lock);
    save_queue_locked();
    pthread_mutex_unlock(&g_lock);
}

int dl_add(const char *url, const char *dir, const char *name, int conns, int insecure, const http_opts_t *opts, char *err,
           size_t errn)
{
    char resolved[FS_PATH_MAX], where[300];
    struct stat st;
    if (!url || (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) || strlen(url) >= HTTP_URL_MAX) {
        snprintf(err, errn, "the link must start with http:// or https://");
        return 0;
    }
    if (!fs_resolve(dir, resolved, sizeof(resolved)) || stat(resolved, &st) != 0 || !S_ISDIR(st.st_mode)) {
        /* 0.16.14: a USB/external drive is outside the app's sandbox, so the app cannot see it; with a daemon
         * running, it checks the folder itself (same rules) when it applies the add */
        if (!g_passive || !dir || dir[0] != '/' || strstr(dir, "/../") || strlen(dir) >= sizeof(resolved)) {
            snprintf(err, errn, "the folder is outside the allowed drives");
            return 0;
        }
        snprintf(resolved, sizeof(resolved), "%s", dir);
    }
    if (name && name[0] && !fs_name_ok(name)) {
        snprintf(err, errn, "invalid file name");
        return 0;
    }
    if (opts && !http_opts_ok(opts)) {
        snprintf(err, errn, OPTS_MSG);
        return 0;
    }
    if (conns <= 0) conns = DEFAULT_CONNS;
    if (conns > DL_MAX_CONNS) conns = DL_MAX_CONNS;

    if (g_passive) {
        /* The daemon owns queue.json; relay the request and hand back a negative "pending" id --
         * the real one is only known once the daemon applies it (see daemon/README.md). */
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{\"cmd\":\"add\",\"url\":");
        jb_str(&b, url);
        jb_printf(&b, ",\"dir\":");
        jb_str(&b, resolved);
        jb_printf(&b, ",\"name\":");
        jb_str(&b, name ? name : "");
        static long long last_tag;
        long long tag = now_ms();
        if (tag <= last_tag) tag = last_tag + 1;
        last_tag = tag;
        jb_printf(&b, ",\"conns\":%d,\"insecure\":%d,\"tag\":%lld", conns, insecure, tag);
        if (opts) {
            for (int k = 0; k < 4; k++) {
                const char *v = (const char *)opts + k_opt[k].at;
                if (!v[0]) continue;
                jb_printf(&b, ",\"%s\":", k_opt[k].key);
                jb_str(&b, v);
            }
        }
        jb_printf(&b, "}");
        int id = 0;
        pthread_mutex_lock(&g_lock);
        if (!b.failed && inbox_write(b.buf, b.len, g_pending_path, sizeof(g_pending_path))) {
            id = g_pending_next--;
            g_pending_tag = tag;
        }
        pthread_mutex_unlock(&g_lock);
        jb_free(&b);
        if (!id) {
            snprintf(err, errn, "could not reach the daemon's inbox");
            return 0;
        }
        http_url_for_log(url, where, sizeof(where));
        log_line("dl: queued for the daemon: %s to %s (pending %d)", where, resolved, id);
        return id;
    }

    pthread_mutex_lock(&g_lock);
    dl_t *d = NULL;
    for (int i = 0; i < MAX_DL && !d; i++)
        if (!g_dl[i].used) d = &g_dl[i];
    /* Finished ones live in the history: their entries can be reused */
    for (int i = 0; i < MAX_DL && !d; i++)
        if (g_dl[i].state == ST_DONE) d = &g_dl[i];
    if (!d) {
        pthread_mutex_unlock(&g_lock);
        snprintf(err, errn, "the list is full");
        return 0;
    }
    memset(d, 0, sizeof(*d));
    d->used = 1;
    d->id = g_next_id++;
    snprintf(d->url, sizeof(d->url), "%s", url);
    snprintf(d->dir, sizeof(d->dir), "%s", resolved);
    if (name) snprintf(d->name, sizeof(d->name), "%s", name);
    if (opts) d->opts = *opts;
    d->conns = conns;
    d->insecure = insecure;
    d->state = ST_QUEUED;
    d->open = 1;
    d->size = -1;
    d->fd = -1;
    int id = d->id;
    g_dirty = 1;
    pthread_mutex_unlock(&g_lock);
    if (name && name[0]) pick_name(d, name);
    http_url_for_log(url, where, sizeof(where));
    log_line("dl %d: added %s to %s, %d connection(s)%s", id, where, resolved, conns, opts ? ", with headers" : "");
    return id;
}

/* Relays a simple {cmd,id[,extra]} request to the daemon's inbox. Called with no lock held. */
static int relay(const char *json, size_t len)
{
    int ok;
    pthread_mutex_lock(&g_lock);
    ok = inbox_write(json, len, NULL, 0);
    pthread_mutex_unlock(&g_lock);
    return ok;
}

int dl_is_passive(void)
{
    return g_passive;
}

int dl_relay_extract(const char *path, const char *to, const char *password, int subfolder, int delete_after, long long tag,
                     char *err, size_t errn)
{
    if (!g_passive) {
        snprintf(err, errn, "no daemon owns the queue: extract here instead");
        return 0;
    }
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{\"cmd\":\"extract\",\"path\":");
    jb_str(&b, path);
    jb_printf(&b, ",\"to\":");
    jb_str(&b, to);
    jb_printf(&b, ",\"password\":");
    jb_str(&b, password ? password : "");
    jb_printf(&b, ",\"subfolder\":%s,\"delete\":%s,\"tag\":%lld}", subfolder ? "true" : "false", delete_after ? "true" : "false", tag);
    int ok = !b.failed && relay(b.buf, b.len);
    if (b.buf) {
        volatile char *v = b.buf;
        for (size_t i = 0; i < b.len; i++) v[i] = 0;
    }
    jb_free(&b);
    if (!ok) {
        snprintf(err, errn, "could not reach the daemon's inbox");
        return 0;
    }
    log_line("dl: extraction of %s handed to the daemon", path);
    return 1;
}

int dl_daemon_job_view(char *op, size_t opn, int *state, char *cur, size_t curn, long long *done, long long *total,
                       long long *eta)
{
    if (!g_passive) return 0;
    /* called by the TV's thread twice a second: the file is read again only when it changed (same
     * mtime and size -> the last answer). That thread must stay light -- PS4 menus felt slow before. */
    static time_t seen_mtime;
    static off_t seen_size = -1;
    static long long read_at;
    static char last[1024];
    char fp[FS_PATH_MAX + 16];
    struct stat st;
    snprintf(fp, sizeof(fp), "%s/fsjob.json", g_state_dir);
    if (stat(fp, &st) != 0) return 0;
    char *s;
    /* 0.16.42: the console's stat of a file the daemon rewrites is not to be trusted (same as history, 0.16.30):
     * the TV kept the first, failed try ("password needed") of an extraction and never showed the bar of the
     * one that ran. So it is read again every 2 s anyway -- under 1 KB, cheap enough for this thread. */
    long long nowr = now_ms();
    if (st.st_mtime == seen_mtime && st.st_size == seen_size && nowr - read_at < 2000) {
        if (!last[0]) return 0;
        s = strdup(last);
    } else {
        s = read_file(fp);
        seen_mtime = st.st_mtime;
        seen_size = st.st_size;
        read_at = nowr;
        snprintf(last, sizeof(last), "%s", s ? s : "");
    }
    if (!s) return 0;
    char sname[16] = "";
    int ok = json_str(s, "op", op, opn) && json_str(s, "state", sname, sizeof(sname));
    int running = !strcmp(sname, "running");
    /* a finished job stays on the TV for a minute, like the page's message -- a minute from when the TV first saw
     * it finished (by its id and state), not from the file's mtime, which the console reports wrong (0.16.42) */
    if (ok && !running) {
        static char fin_key[48];
        static long long fin_seen;
        char key[48];
        snprintf(key, sizeof(key), "%lld:%s", (long long)json_num(s, "id", 0), sname);
        if (strcmp(key, fin_key)) {
            snprintf(fin_key, sizeof(fin_key), "%s", key);
            /* a job already finished when the app opened (the file's own time says over a minute ago) stays hidden */
            fin_seen = time(NULL) - st.st_mtime > 600 ? nowr - 61000 : nowr;
        }
        if (nowr - fin_seen > 60000) ok = 0;
    }
    if (ok) {
        *state = running ? 0 : !strcmp(sname, "done") ? 1 : !strcmp(sname, "failed") ? 2 : 3;
        if (!json_str(s, "current", cur, curn)) cur[0] = 0;
        *done = (long long)json_num(s, "done", 0);
        *total = (long long)json_num(s, "total", 0);
        *eta = (long long)json_num(s, "eta", -1);
    }
    free(s);
    return ok;
}

void dl_set_extract_handler(int (*fn)(const char *json))
{
    g_extract_handler = fn;
}

int dl_relay_fileop(const char *op, const char *const *paths, int n, const char *to, long long tag, char *err, size_t errn)
{
    if (!g_passive) {
        snprintf(err, errn, "no daemon owns the queue: do it here instead");
        return 0;
    }
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{\"cmd\":\"fileop\",\"op\":");
    jb_str(&b, op);
    jb_printf(&b, ",\"tag\":%lld,\"to\":", tag);
    jb_str(&b, to ? to : "");
    jb_printf(&b, ",\"paths\":[");
    for (int i = 0; i < n; i++) {
        if (i) jb_printf(&b, ",");
        jb_str(&b, paths[i]);
    }
    jb_printf(&b, "]}");
    int ok = !b.failed && relay(b.buf, b.len);
    jb_free(&b);
    if (!ok) {
        snprintf(err, errn, "could not reach the daemon's inbox");
        return 0;
    }
    log_line("dl: %s of %d item(s) handed to the daemon (job %lld)", op, n, tag);
    return 1;
}

int dl_relay_fsop(const char *op, const char *path, const char *name, char *err, size_t errn)
{
    static long long last;
    if (!g_passive) {
        snprintf(err, errn, "no daemon owns the queue: do it here instead");
        return 0;
    }
    long long tag = now_ms();
    pthread_mutex_lock(&g_lock);
    if (tag <= last) tag = last + 1;
    last = tag;
    pthread_mutex_unlock(&g_lock);
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{\"cmd\":\"fsop\",\"op\":");
    jb_str(&b, op);
    jb_printf(&b, ",\"tag\":%lld,\"path\":", tag);
    jb_str(&b, path);
    jb_printf(&b, ",\"name\":");
    jb_str(&b, name ? name : "");
    jb_printf(&b, "}");
    int ok = !b.failed && relay(b.buf, b.len);
    jb_free(&b);
    if (!ok) {
        snprintf(err, errn, "could not reach the daemon's inbox");
        return 0;
    }
    /* the daemon drains the inbox every 250 ms; give it a few seconds (a busy disk) */
    char fp[FS_PATH_MAX + 16];
    snprintf(fp, sizeof(fp), "%s/fsop.json", g_state_dir);
    for (int i = 0; i < 40; i++) {
        sleep_ms(200);
        char *r = read_file(fp);
        if (!r) continue;
        int mine = (long long)json_num(r, "tag", 0) == tag;
        if (mine) {
            ok = json_bool(r, "ok", 0);
            if (!ok && !json_str(r, "error", err, errn)) snprintf(err, errn, "the daemon refused it");
            free(r);
            return ok;
        }
        free(r);
    }
    snprintf(err, errn, "the daemon did not answer in time; refresh the folder to see if it was done");
    return 0;
}

int dl_wait_add_answer(int wait_ms, int *real_id, char *err, size_t errn)
{
    static char unread[FS_PATH_MAX + 48]; /* an answer that came too late last time */
    if (unread[0]) {
        unlink(unread);
        unread[0] = 0;
    }
    if (!g_passive || !g_pending_tag) return -1;
    char fp[FS_PATH_MAX + 48];
    snprintf(fp, sizeof(fp), "%s/answers/add-%lld.json", g_state_dir, g_pending_tag);
    g_pending_tag = 0;
    for (int waited = 0; waited < wait_ms; waited += 150) {
        sleep_ms(150);
        char *r = read_file(fp);
        if (!r) continue;
        unlink(fp);
        int ok = json_bool(r, "ok", 0);
        if (real_id) *real_id = (int)json_num(r, "id", 0);
        if (!ok && !json_str(r, "error", err, errn)) snprintf(err, errn, "the daemon refused it");
        free(r);
        return ok;
    }
    snprintf(unread, sizeof(unread), "%s", fp);
    return -1;
}

void dl_set_ask_handler(int (*fn)(const char *what, const char *path, jb_t *out))
{
    g_ask_handler = fn;
}

char *dl_ask_daemon(const char *what, const char *path, int wait_ms)
{
    static long long last;
    if (!g_passive) return NULL;
    long long tag = now_ms();
    pthread_mutex_lock(&g_lock);
    if (tag <= last) tag = last + 1;
    last = tag;
    pthread_mutex_unlock(&g_lock);
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{\"cmd\":\"ask\",\"what\":");
    jb_str(&b, what);
    jb_printf(&b, ",\"tag\":%lld,\"path\":", tag);
    jb_str(&b, path ? path : "");
    jb_printf(&b, "}");
    int ok = !b.failed && relay(b.buf, b.len);
    jb_free(&b);
    if (!ok) return NULL;
    char fp[FS_PATH_MAX + 48];
    snprintf(fp, sizeof(fp), "%s/answers/%lld.json", g_state_dir, tag);
    for (int waited = 0; waited < wait_ms; waited += 100) {
        sleep_ms(100);
        char *r = read_file(fp);
        if (r) {
            unlink(fp);
            return r;
        }
    }
    log_line("dl: the daemon did not answer the %s request for %s in %d ms", what, path ? path : "-", wait_ms);
    return NULL;
}

int dl_relay_install(const char *path, char *err, size_t errn)
{
    if (!g_passive) {
        snprintf(err, errn, "the background service (daemon) is not running, and only it can install. Open the app again; if it goes on, install with GoldHEN → Debug Settings → Package Installer");
        return 0;
    }
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{\"cmd\":\"install\",\"path\":");
    jb_str(&b, path);
    jb_printf(&b, "}");
    int ok = !b.failed && relay(b.buf, b.len);
    jb_free(&b);
    if (!ok) {
        snprintf(err, errn, "could not reach the daemon's inbox");
        return 0;
    }
    log_line("dl: install of %s handed to the daemon", path);
    return 1;
}

void dl_set_install_handler(int (*fn)(const char *json))
{
    g_install_handler = fn;
}

int dl_relay_selfupdate(const char *path, const char *title, const char *version, const char *sha, int pid, char *err, size_t errn)
{
    if (!g_passive) {
        snprintf(err, errn, "the background service (daemon) is not running, and only it can install. Open the app again; if it goes on, install with GoldHEN → Debug Settings → Package Installer");
        return 0;
    }
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{\"cmd\":\"selfupdate\",\"path\":");
    jb_str(&b, path);
    jb_printf(&b, ",\"title\":");
    jb_str(&b, title);
    jb_printf(&b, ",\"version\":");
    jb_str(&b, version);
    jb_printf(&b, ",\"sha\":");
    jb_str(&b, sha);
    jb_printf(&b, ",\"pid\":%d}", pid);
    int ok = !b.failed && relay(b.buf, b.len);
    jb_free(&b);
    if (!ok) {
        snprintf(err, errn, "could not reach the daemon's inbox");
        return 0;
    }
    log_line("dl: install of the update %s (%s) handed to the daemon", version, path);
    return 1;
}

void dl_set_selfupdate_handler(int (*fn)(const char *json))
{
    g_selfupdate_handler = fn;
}

int dl_relay_job_cancel(void)
{
    static const char j[] = "{\"cmd\":\"job_cancel\"}";
    return g_passive && relay(j, sizeof(j) - 1);
}

int dl_pause(int id)
{
    if (g_passive) {
        char j[64];
        if (id <= 0) return 0; /* a pending add the daemon has not applied yet */
        return relay(j, (size_t)snprintf(j, sizeof(j), "{\"cmd\":\"pause\",\"id\":%d}", id));
    }
    int ok = 0;
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    if (d && d->state == ST_RUNNING) {
        d->stop = STOP_PAUSE;
        ok = 1;
    } else if (d && d->state == ST_QUEUED) {
        d->state = ST_PAUSED;
        g_dirty = ok = 1;
    }
    pthread_mutex_unlock(&g_lock);
    return ok;
}

int dl_resume(int id)
{
    if (g_passive) {
        char j[64];
        if (id <= 0) return 0;
        return relay(j, (size_t)snprintf(j, sizeof(j), "{\"cmd\":\"resume\",\"id\":%d}", id));
    }
    int ok = 0;
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    if (d && d->state == ST_PAUSED) {
        d->state = ST_QUEUED;
        g_dirty = ok = 1;
    }
    pthread_mutex_unlock(&g_lock);
    return ok;
}

int dl_retry(int id, int insecure, const char *pass)
{
    if (pass && (strlen(pass) >= sizeof(((http_opts_t *)0)->pass) || strpbrk(pass, "\r\n"))) return 0;
    if (g_passive) {
        if (id <= 0) return 0;
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{\"cmd\":\"retry\",\"id\":%d,\"insecure\":%d", id, insecure);
        if (pass) {
            jb_printf(&b, ",\"pass\":");
            jb_str(&b, pass);
        }
        jb_printf(&b, "}");
        int r = !b.failed && relay(b.buf, b.len);
        jb_free(&b);
        return r;
    }
    int ok = 0;
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    if (d && (d->state == ST_FAILED || d->state == ST_PAUSED)) {
        if (insecure >= 0) d->insecure = insecure;
        if (pass) snprintf(d->opts.pass, sizeof(d->opts.pass), "%s", pass);
        d->pass_error = 0;
        d->state = ST_QUEUED;
        d->open = 1;
        d->looked = 0;
        d->error[0] = 0;
        d->cert_error = 0;
        g_dirty = ok = 1;
    }
    pthread_mutex_unlock(&g_lock);
    if (ok) log_line("dl %d: retry%s", id, insecure == 1 ? " without checking the certificate" : "");
    return ok;
}

int dl_set_url(int id, const char *url, const http_opts_t *opts, int open, char *err, size_t errn)
{
    char where[300];
    if (!url || (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) || strlen(url) >= HTTP_URL_MAX) {
        snprintf(err, errn, "the link must start with http:// or https://");
        return 0;
    }
    if (opts && !http_opts_ok(opts)) {
        snprintf(err, errn, OPTS_MSG);
        return 0;
    }
    if (g_passive) {
        if (id <= 0) {
            snprintf(err, errn, "wait a moment for the daemon to add this download, then try again");
            return 0;
        }
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{\"cmd\":\"set_url\",\"id\":%d,\"url\":", id);
        jb_str(&b, url);
        if (opts) {
            for (int k = 0; k < 4; k++) {
                const char *v = (const char *)opts + k_opt[k].at;
                if (!v[0]) continue;
                jb_printf(&b, ",\"%s\":", k_opt[k].key);
                jb_str(&b, v);
            }
        }
        jb_printf(&b, ",\"open\":%d}", open);
        int ok = 0;
        if (!b.failed) ok = relay(b.buf, b.len);
        jb_free(&b);
        if (!ok) snprintf(err, errn, "could not reach the daemon's inbox");
        return ok;
    }
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    int ok = d && (d->state == ST_FAILED || d->state == ST_PAUSED);
    if (ok) {
        if (opts) d->opts = *opts;
        else if (!http_same_site(d->url, url)) memset(&d->opts, 0, sizeof(d->opts));
        snprintf(d->url, sizeof(d->url), "%s", url);
        d->state = ST_QUEUED;
        d->open = open;
        d->looked = 0;
        d->error[0] = 0;
        d->cert_error = 0;
        g_dirty = 1;
    }
    pthread_mutex_unlock(&g_lock);
    if (!ok) {
        snprintf(err, errn, "pause the download before changing its link");
        return 0;
    }
    http_url_for_log(url, where, sizeof(where));
    log_line("dl %d: new link %s", id, where);
    return 1;
}

int dl_get_url(int id, char *url, size_t n, int *insecure)
{
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    int ok = d && (d->state == ST_FAILED || d->state == ST_PAUSED);
    if (ok) {
        snprintf(url, n, "%s", d->url);
        *insecure = d->insecure;
    }
    pthread_mutex_unlock(&g_lock);
    return ok;
}

int dl_is_active(void)
{
    int active = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL && !active; i++) active = g_dl[i].used && (g_dl[i].state == ST_RUNNING || g_dl[i].state == ST_QUEUED);
    pthread_mutex_unlock(&g_lock);
    return active;
}

int dl_remove(int id)
{
    char dir[FS_PATH_MAX], name[256];
    int del = 0;
    if (g_passive) {
        char j[64];
        if (id <= 0) return 0; /* nothing on disk yet for a pending add */
        return relay(j, (size_t)snprintf(j, sizeof(j), "{\"cmd\":\"remove\",\"id\":%d}", id));
    }
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    if (!d) {
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    if (d->state == ST_RUNNING) {
        d->stop = STOP_CANCEL;  /* the runner deletes the files and frees the entry */
        pthread_mutex_unlock(&g_lock);
        log_line("dl %d: cancel asked", id);
        return 1;
    }
    if (d->state != ST_DONE) {
        snprintf(dir, sizeof(dir), "%s", d->dir);
        snprintf(name, sizeof(name), "%s", d->name);
        del = 1;
        record(d, 0);
    }
    d->used = 0;
    g_dirty = 1;
    pthread_mutex_unlock(&g_lock);
    if (del) delete_files(dir, name);
    log_line("dl %d: removed from the list%s", id, del ? ", temporary files deleted" : "");
    return 1;
}

int dl_clear_finished(void)
{
    if (g_passive) {
        char j[48];
        return relay(j, (size_t)snprintf(j, sizeof(j), "{\"cmd\":\"clear_finished\"}"));
    }
    int n = 0;
    for (int i = 0; i < MAX_DL; i++) {
        char dir[FS_PATH_MAX], name[256];
        int del = 0, hit = 0;
        pthread_mutex_lock(&g_lock);
        dl_t *d = &g_dl[i];
        if (d->used && (d->state == ST_DONE || d->state == ST_FAILED)) {
            hit = 1;
            if (d->state != ST_DONE) {
                snprintf(dir, sizeof(dir), "%s", d->dir);
                snprintf(name, sizeof(name), "%s", d->name);
                del = 1;
                record(d, 0);
            }
            d->used = 0;
            g_dirty = 1;
        }
        pthread_mutex_unlock(&g_lock);
        if (!hit) continue;
        if (del) delete_files(dir, name);
        n++;
    }
    if (n) log_line("dl: cleared %d finished download(s) from the list", n);
    return n;
}

void dl_state_json(jb_t *b)
{
    char host[256];
    pthread_mutex_lock(&g_lock);
    jb_printf(b, "\"downloads\":[");
    int first = 1;
    for (int i = 0; i < MAX_DL; i++) {
        dl_t *d = &g_dl[i];
        if (!d->used) continue;
        host_of(d->url, host, sizeof(host));
        long long eta = d->state == ST_RUNNING && d->eta >= 0 ? (long long)(d->eta + 0.5) : -1;
        jb_printf(b, "%s{\"id\":%d,\"name\":", first ? "" : ",", d->id);
        jb_str(b, d->name);
        jb_printf(b, ",\"host\":");
        jb_str(b, host);
        jb_printf(b, ",\"dir\":");
        jb_str(b, d->dir);
        jb_printf(b, ",\"url\":");
        jb_str(b, d->url);
        jb_printf(b,
                  ",\"state\":\"%s\",\"size\":%lld,\"done\":%lld,\"speed\":%.0f,\"avg\":%.0f,\"eta\":%lld,\"conns\":%d,"
                  "\"active\":%d,\"accepted\":%d,\"refused\":%d,\"ranges\":%s,\"insecure\":%s,\"cert_error\":%s,\"page_error\":%s,\"pass_error\":%d,\"sha\":%d,\"after\":%d,\"error\":",
                  k_state[d->state], d->size, d->done, d->state == ST_RUNNING ? d->speed : 0.0, d->avg, eta, d->conns,
                  d->state == ST_RUNNING ? d->active : 0, d->accepted, d->refused, d->ranges ? "true" : "false",
                  d->insecure ? "true" : "false", d->cert_error ? "true" : "false", d->state == ST_FAILED && d->page_error ? "true" : "false",
                  d->state == ST_FAILED ? d->pass_error : 0, d->sha_res, d->after);
        jb_str(b, d->state == ST_FAILED ? d->error : "");
        jb_printf(b, "}");
        first = 0;
    }
    jb_printf(b, "]");
    pthread_mutex_unlock(&g_lock);
}

int dl_snapshot(dl_snap_t *out, int max)
{
    int n = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL && n < max; i++) {
        const dl_t *d = &g_dl[i];
        if (!d->used) continue;
        dl_snap_t *s = &out[n++];
        memset(s, 0, sizeof(*s));
        s->id = d->id;
        s->running = d->state == ST_RUNNING;
        s->failed = d->state == ST_FAILED;
        s->page_error = d->page_error;
        s->pass_error = d->pass_error;
        s->cert_error = d->cert_error;
        s->after = d->after;
        s->after_del = d->after_del;
        s->conns = d->conns;
        s->done = d->done;
        s->size = d->size;
        snprintf(s->url, sizeof(s->url), "%s", d->url);
        snprintf(s->dir, sizeof(s->dir), "%s", d->dir);
    }
    pthread_mutex_unlock(&g_lock);
    return n;
}

int dl_screen_view(dl_view_t *out, int max, int *total, int *active, double *speed)
{
    /* the order of states on the screen: running, queued, paused, failed, done */
    static const int order[5] = { ST_RUNNING, ST_QUEUED, ST_PAUSED, ST_FAILED, ST_DONE };
    static const int shown[5] = { 0, 1, 2, 3, 4 };
    int n = 0;
    *total = *active = 0;
    *speed = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL; i++)
        if (g_dl[i].used) {
            (*total)++;
            if (g_dl[i].state == ST_RUNNING) {
                (*active)++;
                *speed += g_dl[i].speed;
            }
        }
    /* within each state, newest first (by id): a new download used to land in whatever slot an old one had
     * freed, below older ones (0.16.27) */
    int idx[MAX_DL], ni = 0;
    for (int i = 0; i < MAX_DL; i++)
        if (g_dl[i].used) {
            int k = ni++;
            while (k > 0 && g_dl[idx[k - 1]].id < g_dl[i].id) {
                idx[k] = idx[k - 1];
                k--;
            }
            idx[k] = i;
        }
    for (int o = 0; o < 5 && n < max; o++)
        for (int j = 0; j < ni && n < max; j++) {
            dl_t *d = &g_dl[idx[j]];
            if (d->state != order[o]) continue;
            snprintf(out[n].name, sizeof(out[n].name), "%s", d->name[0] ? d->name : d->url);
            out[n].state = shown[o];
            out[n].size = d->size;
            out[n].done = d->done;
            out[n].speed = d->state == ST_RUNNING ? d->speed : 0;
            out[n].eta = d->state == ST_RUNNING && d->eta >= 0 ? (long long)(d->eta + 0.5) : -1;
            snprintf(out[n].err, sizeof(out[n].err), "%s", d->state == ST_FAILED ? d->error : "");
            n++;
        }
    pthread_mutex_unlock(&g_lock);
    return n;
}

int dl_has_file(const char *name, long long size, int except)
{
    int found = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL && !found; i++)
        found = g_dl[i].used && g_dl[i].id != except && g_dl[i].size == size && !strcmp(g_dl[i].name, name);
    pthread_mutex_unlock(&g_lock);
    return found;
}

static int busy_path(const char *path, int paused_too)
{
    char part[FS_PATH_MAX + 300];
    int busy = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL && !busy; i++) {
        dl_t *d = &g_dl[i];
        if (!d->used || (d->state != ST_RUNNING && d->state != ST_QUEUED && (!paused_too || d->state != ST_PAUSED))) continue;
        if (d->name[0]) part_path(d, part, sizeof(part), ".part");
        else snprintf(part, sizeof(part), "%s", d->dir);
        busy = inside(part, path);
    }
    pthread_mutex_unlock(&g_lock);
    return busy;
}

int dl_busy_path(const char *path)
{
    return busy_path(path, 0);
}

int dl_waiting_path(const char *path)
{
    return busy_path(path, 1);
}
