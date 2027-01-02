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
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <strings.h>
#include <ctype.h>
#include <unistd.h>

/* Only the app (OpenOrbis build, see tools/build-ps4.sh's -DPS4DM_APP) carries the daemon's own
 * compiled .elf: a file of its package (servico.elf) since 0.0.156, because the program has a limit of size -- see
 * dl_self_load_daemon() below; the header says how long it must be. Neither the daemon's own build nor
 * the host test build defines PS4DM_APP, so neither needs this generated header to exist; --optional
 * in the embed_web.py call that produces it means it is still fine (an empty, 0-length array) even
 * for an app build made before the daemon's own .elf has ever been built once. */
#include "version.h"
#ifdef PS4DM_APP
#include "daemon_elf.h" /* DAEMON_ELF_LEN, written by tools/build-ps4.sh */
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
enum { STOP_NONE, STOP_PAUSE, STOP_CANCEL, STOP_SHUTDOWN, STOP_FATAL, STOP_RESTART };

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
    char wanted[256];           /* the name it was added with, before a " (1)": see adopt_part(). Not saved */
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
    char tid[16];               /* 0.16.59: the game's title id, read from the head of the .pkg while it downloads */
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
    int try_direct;             /* 0.16.58: final_url is the file link the link box found moments ago: tried first */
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
    int cap_seen;               /* conns_cap() when its connections started, to see when it changes (0.16.54) */
    long long run_ms;           /* when this run started */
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
/* The relayed commands (inbox files) that wait for the file job running now: each is logged once and never counts as
 * stale. 0.0.107: a list, not only the last one -- with two waiting the log line came every tick, and the one forgotten
 * was dropped as stale when the job took long. Only the inbox's thread uses it. */
#define WAITING_MAX 32
static char g_waiting[WAITING_MAX][FS_PATH_MAX + 32];
static int g_waiting_next;

static int waiting_at(const char *path)
{
    for (int i = 0; i < WAITING_MAX; i++)
        if (g_waiting[i][0] && !strcmp(g_waiting[i], path)) return i;
    return -1;
}

/* Returns 1 the first time */
static int waiting_add(const char *path)
{
    if (waiting_at(path) >= 0) return 0;
    int at = -1;
    for (int i = 0; i < WAITING_MAX && at < 0; i++)
        if (!g_waiting[i][0]) at = i;
    if (at < 0) at = g_waiting_next, g_waiting_next = (g_waiting_next + 1) % WAITING_MAX;
    snprintf(g_waiting[at], sizeof(g_waiting[at]), "%s", path);
    return 1;
}

static void waiting_done(const char *path)
{
    int at = waiting_at(path);
    if (at >= 0) g_waiting[at][0] = 0;
}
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

/* The text of queue.json. Called with g_lock held. */
static void build_queue_locked(jb_t *out)
{
    jb_t b;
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
        jb_printf(&b, ",\"cert_error\":%d,\"page_error\":%d,\"pass_error\":%d,\"after\":%d,\"after_del\":%d", d->cert_error,
                  d->page_error, d->pass_error, d->after, d->after_del);
        /* 0.16.54: the connections, for the app showing the daemon's queue -- it said "0 open of 32" (Issue #4) */
        jb_printf(&b, ",\"active\":%d,\"accepted\":%d,\"refused\":%d,\"ranges\":%d}", st == ST_RUNNING ? d->active : 0,
                  d->accepted, d->refused, d->ranges ? 1 : 0);
        first = 0;
    }
    jb_printf(&b, "]}\n");
    *out = b;
}

/* queue.json: the list. Called with g_lock held. */
static void save_queue_locked(void)
{
    jb_t b;
    char path[FS_PATH_MAX + 16];
    build_queue_locked(&b);
    snprintf(path, sizeof(path), "%s/queue.json", g_state_dir);
    if (!b.failed && !write_file(path, b.buf, b.len)) log_line("dl: queue.json not written (%s)", strerror(errno));
    jb_free(&b);
    g_dirty = 0;
}

/* queue.bak.json (0.16.59): the list again, really on the disk (fsync). queue.json is rewritten every 2 s and never waits
 * for the disk, so a console that lost power could come back with it empty: on 23/12 a tester's 38 GB download left the
 * list that way (its .part stayed). Written when the list changes, not when only the progress does (that is in each
 * .part.json), and by a thread of its own: an fsync beside a game being written can take seconds. */
static pthread_t g_bak_th;
static int g_bak_joinable;

static uint64_t fnv(uint64_t h, const char *s)
{
    do h = (h ^ (unsigned char)*s) * 1099511628211ULL;
    while (*s++);
    return h;
}

static uint64_t queue_sig_locked(void)
{
    uint64_t h = 1469598103934665603ULL;
    char n[64];
    for (int i = 0; i < MAX_DL; i++) {
        const dl_t *d = &g_dl[i];
        if (!d->used) continue;
        snprintf(n, sizeof(n), "%d %d %d %d", d->id, d->state, d->after, d->after_del);
        h = fnv(fnv(fnv(fnv(h, n), d->url), d->dir), d->name);
    }
    return h;
}

static void backup_queue(uint64_t *last)
{
    jb_t b;
    char path[FS_PATH_MAX + 24], tmp[FS_PATH_MAX + 32];
    pthread_mutex_lock(&g_lock);
    uint64_t sig = queue_sig_locked();
    if (sig == *last) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    build_queue_locked(&b);
    pthread_mutex_unlock(&g_lock);
    snprintf(path, sizeof(path), "%s/queue.bak.json", g_state_dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = b.failed ? -1 : open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666), ok = 0;
    if (fd >= 0) {
        ok = write(fd, b.buf, b.len) == (ssize_t)b.len && fsync(fd) == 0;
        if (close(fd) != 0) ok = 0;
        if (ok && rename(tmp, path) != 0) ok = 0;
        if (!ok) unlink(tmp);
    }
    static int told;
    if (!ok && !told) log_line("dl: queue.bak.json not written (%s)", strerror(errno));
    told = !ok;
    if (ok) *last = sig;
    jb_free(&b);
}

static void *backup_main(void *arg)
{
    (void)arg;
    uint64_t last = 0;
    while (g_running) {
        backup_queue(&last);
        for (int i = 0; i < 10 && g_running; i++) usleep(200 * 1000);
    }
    return NULL;
}

/* The whole list, not a piece of one nor the zeros a power cut leaves */
static int queue_ok(const char *s)
{
    size_t n = s ? strlen(s) : 0;
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) n--;
    if (n < 2 || s[0] != '{' || s[n - 1] != '}' || s[n - 2] != ']') return 0;
    const char *p = json_get(s, "downloads");
    return p && *p == '[';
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
    /* 0.16.54: the file's own link, so a resume (pause, update, connections changed) can go on with it instead
     * of asking the site again -- AkiraBox's /download/e1... works once, and a 44.8 GB game was lost asking again */
    jb_printf(&b, ",\"file\":");
    jb_str(&b, d->final_url);
    jb_printf(&b, ",\"link\":");
    jb_str(&b, d->link);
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
    if (!d->final_url[0]) json_str(s, "file", d->final_url, sizeof(d->final_url));
    if (!d->link[0]) json_str(s, "link", d->link, sizeof(d->link));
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
    if (!g_passive && !queue_ok(s)) { /* the passive app only shows what the daemon writes */
        char bak[FS_PATH_MAX + 24];
        snprintf(bak, sizeof(bak), "%s/queue.bak.json", g_state_dir);
        char *k = read_file(bak);
        if (queue_ok(k)) {
            log_line("dl: queue.json is %s: the list comes from its copy", s ? "damaged" : "missing");
            free(s);
            s = k;
            g_dirty = 1;
        } else {
            if (s) log_line("dl: queue.json is damaged and there is no good copy: the list starts empty");
            free(k);
        }
    }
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
        if (g_passive) { /* only shown: the active side counts its own */
            d->active = (int)json_num(item, "active", 0);
            d->accepted = (int)json_num(item, "accepted", 0);
            d->refused = (int)json_num(item, "refused", 0);
            d->ranges = (int)json_num(item, "ranges", 0);
        }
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
    /* with more than 32 connections half as far, so together they still reach at most 2 GB ahead */
    return strncmp(d->dir, "/mnt/", 5) ? 0 : d->conns > 32 ? SPLIT_AHEAD / 2 : SPLIT_AHEAD;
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

/* 0.0.136 (Kelvin, 30/12): a 10.6 GB file stopped at 4 GB on a FAT32 drive with "File too large", and a retry with the
 * drive taken out said "0.00 GB free" and forgot what was done */
#define FAT32_MAX 4294967295LL
#define FAT32_MSG "this drive is FAT32 and does not take a file larger than 4 GB"
#define NO_DRIVE_MSG "the USB/external drive is not connected"

static int write_at(dl_t *d, const char *buf, long long len, long long off)
{
    long long w = 0;
    while (w < len) {
        ssize_t k = pwrite(d->fd, buf + w, (size_t)(len - w), (off_t)(off + w));
        if (k <= 0) {
            char msg[192];
            snprintf(msg, sizeof(msg), "%s%s", errno == EFBIG ? "" : "cannot write the file: ",
                     errno == EFBIG ? FAT32_MSG : errno == ENOSPC ? "drive full" : strerror(errno));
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
    int si = -1;
    while (buf && !d->stop) {
        pthread_mutex_lock(&g_lock);
        /* 0.16.54: let go of the segment just finished, so its slot can be used again. On an external drive the
         * splits are 64 MB, and the finished ones kept their owner: after MAX_SEG (256) splits, ~16 GB, no slot was
         * left, each connection stopped when its piece ended, and a 35 GB game went on with 1 of 10 connections,
         * 48 -> 2 MB/s (Kelvin, 18/12). */
        if (si >= 0 && d->seg[si].owner == w->idx) d->seg[si].owner = -1;
        si = acquire_locked(d, w->idx);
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

/* 0.16.59: a new download of a file whose .part is in the folder with no download of the list on it (the list was lost,
 * or the card cleared): it takes that .part and goes on, instead of starting a "name (1)" from zero. Only when it is
 * surely the same file: same name, same size, and the same ETag (or, without one, the same Last-Modified). */
static int adopt_part(dl_t *d, const char *wanted, const http_info_t *info, long long size)
{
    char clean[256], path[FS_PATH_MAX + 300];
    fs_clean_name(wanted, clean, sizeof(clean));
    const char *dot = strrchr(clean, '.');
    size_t stem = dot && dot != clean ? (size_t)(dot - clean) : strlen(clean);
    dl_t *o = calloc(1, sizeof(*o));
    if (!o) return 0;
    int got = 0;
    for (int i = 0; i < 10 && !got; i++) {
        memset(o, 0, sizeof(*o));
        snprintf(o->dir, sizeof(o->dir), "%s", d->dir);
        if (i == 0) snprintf(o->name, sizeof(o->name), "%s", clean);
        else snprintf(o->name, sizeof(o->name), "%.*s (%d)%s", (int)stem, clean, i, clean + stem);
        part_path(o, path, sizeof(path), ".part");
        if (!exists(path)) continue;
        load_part(o);
        int same = o->nseg > 0 && o->ranges && o->size == size && o->done > 0 && o->done <= size;
        if (o->etag[0] && info->etag[0]) same = same && !strcmp(o->etag, info->etag);
        else same = same && o->lastmod[0] && !strcmp(o->lastmod, info->last_modified);
        for (int k = 0; k < o->nseg && same; k++)
            same = o->seg[k].start >= 0 && o->seg[k].pos >= o->seg[k].start && o->seg[k].end < size && o->seg[k].pos <= o->seg[k].end + 1;
        if (!same) continue;
        pthread_mutex_lock(&g_lock);
        int taken = 0;
        for (int k = 0; k < MAX_DL && !taken; k++)
            taken = g_dl[k].used && &g_dl[k] != d && g_dl[k].state != ST_DONE && !strcmp(g_dl[k].dir, d->dir) && !strcmp(g_dl[k].name, o->name);
        if (!taken) {
            snprintf(d->name, sizeof(d->name), "%s", o->name);
            memcpy(d->seg, o->seg, sizeof(d->seg));
            d->nseg = o->nseg;
            d->done = o->done;
            d->size = o->size;
            d->ranges = o->ranges;
            snprintf(d->etag, sizeof(d->etag), "%s", o->etag);
            snprintf(d->lastmod, sizeof(d->lastmod), "%s", o->lastmod);
            g_dirty = got = 1;
        }
        pthread_mutex_unlock(&g_lock);
    }
    if (got) log_line("dl %d: %s.part was already in the folder, from a download no longer in the list: going on with it", d->id, d->name);
    free(o);
    return got;
}

/* 0.0.136: the drive is back after a try without it (or the service started without it): what was done is read again
 * from the .part.json. The drive may have been pulled out while writing, so each connection goes back a little, and
 * nothing past the file's real end counts as done. */
#define STEP_BACK (4LL * 1024 * 1024)
static void reload_part(dl_t *d)
{
    char path[FS_PATH_MAX + 300];
    dl_t *o = calloc(1, sizeof(*o));
    if (!o) return;
    snprintf(o->dir, sizeof(o->dir), "%s", d->dir);
    snprintf(o->name, sizeof(o->name), "%s", d->name);
    part_path(o, path, sizeof(path), ".part");
    long long len = file_size_of(path);
    if (len >= 0) load_part(o);
    int ok = o->nseg > 0 && o->ranges && o->size > 0 && o->done > 0 && o->done <= o->size;
    long long first = o->size, last = 0, left = 0;
    for (int k = 0; k < o->nseg && ok; k++) {
        seg_t *s = &o->seg[k];
        ok = s->start >= 0 && s->pos >= s->start && s->end < o->size && s->pos <= s->end + 1;
        if (s->pos > s->start && s->pos > last) last = s->pos;
        if (s->pos <= s->end) {
            if (s->pos < first) first = s->pos;
            s->pos = s->pos - s->start > STEP_BACK ? s->pos - STEP_BACK : s->start;
        }
        left += s->end - s->pos + 1;
    }
    if (ok && last > len) { /* the file is shorter than its notes say: only its beginning is sure */
        if (first > len) first = len;
        first = first > STEP_BACK ? first - STEP_BACK : 0;
        o->nseg = 1;
        o->seg[0].start = o->seg[0].pos = first;
        o->seg[0].end = o->size - 1;
        o->seg[0].owner = -1;
        left = o->size - first;
    }
    if (ok) {
        pthread_mutex_lock(&g_lock);
        memcpy(d->seg, o->seg, sizeof(d->seg));
        d->nseg = o->nseg;
        d->size = o->size;
        d->done = o->size - left;
        d->ranges = o->ranges;
        snprintf(d->etag, sizeof(d->etag), "%s", o->etag);
        snprintf(d->lastmod, sizeof(d->lastmod), "%s", o->lastmod);
        if (!d->final_url[0]) snprintf(d->final_url, sizeof(d->final_url), "%s", o->final_url);
        if (!d->link[0]) snprintf(d->link, sizeof(d->link), "%s", o->link);
        g_dirty = 1;
        pthread_mutex_unlock(&g_lock);
        log_line("dl %d: the unfinished file is on the drive: going on with it from %lld of %lld", d->id, d->done, d->size);
    }
    free(o);
}

/* The drive is out: the download fails, and the next try reads what was done from the drive itself (reload_part) */
static void fail_no_drive(dl_t *d)
{
    pthread_mutex_lock(&g_lock);
    d->nseg = 0;
    pthread_mutex_unlock(&g_lock);
    fail(d, NO_DRIVE_MSG, 0);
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
    int conns = d->conns;
    pthread_mutex_unlock(&g_lock);
    if (stop == STOP_RESTART)
        log_line("dl %d: connections changed (asked %d): it goes on from %lld of %lld", d->id, conns, d->done, d->size);
    else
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
    char why[sizeof(ri.why)];
    snprintf(why, sizeof(why), "%s", ri.why);
    memset(&ri, 0, sizeof(ri));
    http_conn_t *c = http_get(link, 0, 0, insecure, opts, url, info, final_url, HTTP_URL_MAX);
    if (!c) {
        /* 0.16.54: the site's own reason ("paste the share link, not /download") says more than its HTTP 404 */
        if (why[0]) snprintf(info->error, sizeof(info->error), "%s", why);
        return 0;
    }
    if (!info->typed && info->status == 200) {
        char head[256];
        int n = http_read(c, head, sizeof(head));
        info->page = n > 0 && http_looks_like_page(head, (size_t)n);
    }
    http_close(c);
    if (info->page && !tb && info->status == 200 && final_url[0] && strcmp(final_url, link)) {
        /* 0.16.54: the link led to a page of a site the app knows. AkiraBox's akirabox.com/download/e1.<token> works
         * once: the link check spent it, and the download then landed on akirabox.to/<id>/file, "a web page"
         * (Kelvin, 18/12). From that page the AkiraBox resolver gets a new file link. */
        char *again = malloc(HTTP_URL_MAX), *page = malloc(HTTP_URL_MAX);
        resolve_info_t r2;
        if (again && page) {
            snprintf(page, HTTP_URL_MAX, "%s", final_url);
            if (resolve_link_info(page, insecure, opts, again, HTTP_URL_MAX, &r2) && !r2.pass && !r2.one_shot) {
                log_line("resolve: the link led to a page the app knows; the file is looked up from there");
                http_info_t i2;
                http_conn_t *c2 = http_get(again, 0, 0, insecure, opts, page, &i2, final_url, HTTP_URL_MAX);
                if (c2) {
                    if (!i2.typed && i2.status == 200) {
                        char head[256];
                        int k = http_read(c2, head, sizeof(head));
                        i2.page = k > 0 && http_looks_like_page(head, (size_t)k);
                    }
                    http_close(c2);
                    snprintf(link, HTTP_URL_MAX, "%s", again);
                    *info = i2;
                } else {
                    snprintf(final_url, HTTP_URL_MAX, "%s", page); /* as it was: a page */
                }
            }
            memset(&r2, 0, sizeof(r2));
        }
        free(again);
        free(page);
    }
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

/* 0.16.54: the link box checks a pasted link by itself, without downloading it (the same probe a download starts
 * with): a working file, a page, a broken link. In its own thread -- the page server answers one request at a
 * time, and a site may take seconds. One check at a time; a newer link waits and replaces the older result. */
static struct {
    int state; /* 0 nothing yet, 1 checking, 2 done */
    char url[HTTP_URL_MAX], next[HTTP_URL_MAX];
    int ok, status, page, one_shot, pass, resolved;
    long long size;
    char name[256], error[192], direct[HTTP_URL_MAX];
    long long at; /* 0.16.58: when the check ended (ms), so a download can reuse a fresh direct link */
} g_lc;
static int g_lc_running;
static void set_direct(int id, const char *direct); /* 0.16.58, below dl_add */

static void *lc_main(void *arg)
{
    (void)arg;
    static char url[HTTP_URL_MAX], link[HTTP_URL_MAX], final_url[HTTP_URL_MAX];
    static http_info_t info;
    static resolve_info_t ri;
    for (;;) {
        pthread_mutex_lock(&g_lock);
        if (!g_lc.next[0] || !g_running) {
            g_lc_running = 0;
            pthread_mutex_unlock(&g_lock);
            return NULL;
        }
        snprintf(url, sizeof(url), "%s", g_lc.next);
        g_lc.next[0] = 0;
        snprintf(g_lc.url, sizeof(g_lc.url), "%s", url);
        g_lc.state = 1;
        pthread_mutex_unlock(&g_lock);
        memset(&info, 0, sizeof(info));
        link[0] = final_url[0] = 0;
        int ok = probe(url, !settings_verify_certs(), NULL, link, final_url, &info, &ri);
        char name[256] = "";
        if (info.filename[0]) snprintf(name, sizeof(name), "%s", info.filename);
        else if (ri.name[0]) snprintf(name, sizeof(name), "%s", ri.name);
        else if (ok && !info.page) { /* the last part of the final link, without its query */
            const char *f = final_url[0] ? final_url : link[0] ? link : url, *q = strchr(f, '?'), *e = q ? q : f + strlen(f), *b = e;
            while (b > f && b[-1] != '/') b--;
            if (e > b && e - b < (long)sizeof(name)) snprintf(name, sizeof(name), "%.*s", (int)(e - b), b);
        }
        pthread_mutex_lock(&g_lock);
        if (!strcmp(g_lc.url, url)) {
            g_lc.state = 2;
            g_lc.ok = ok;
            g_lc.status = info.status;
            g_lc.page = info.page;
            g_lc.one_shot = ri.one_shot;
            g_lc.pass = ri.pass;
            g_lc.resolved = link[0] && strcmp(link, url) != 0;
            g_lc.size = info.status == 206 && info.range_total > 0 ? info.range_total : info.status == 200 ? info.length : -1;
            snprintf(g_lc.name, sizeof(g_lc.name), "%s", name);
            snprintf(g_lc.error, sizeof(g_lc.error), "%s", info.error);
            /* where the file really is (after a site's page and the redirects), shown to check it: it expires */
            snprintf(g_lc.direct, sizeof(g_lc.direct), "%s", ok && !info.page ? (final_url[0] ? final_url : link) : "");
            g_lc.at = now_ms();
        }
        pthread_mutex_unlock(&g_lock);
        log_line("linkcheck: HTTP %d, %s%s, size %lld%s%s", info.status, ok ? "answered" : "failed", info.page ? " (a page)" : "",
                 g_lc.size, info.error[0] ? ", " : "", info.error);
        memset(&ri, 0, sizeof(ri));
    }
}

int dl_linkcheck_start(const char *url)
{
    if (!url || (strncasecmp(url, "http://", 7) && strncasecmp(url, "https://", 8)) || strlen(url) >= HTTP_URL_MAX) return 0;
    pthread_mutex_lock(&g_lock);
    snprintf(g_lc.next, sizeof(g_lc.next), "%s", url);
    snprintf(g_lc.url, sizeof(g_lc.url), "%s", url);
    g_lc.state = 1;
    int start = !g_lc_running;
    if (start) g_lc_running = 1;
    pthread_mutex_unlock(&g_lock);
    if (start) {
        pthread_t th;
        if (!thread_start(&th, lc_main, NULL, "link check")) {
            pthread_mutex_lock(&g_lock);
            g_lc_running = 0;
            g_lc.state = 0;
            pthread_mutex_unlock(&g_lock);
            return 0;
        }
        pthread_detach(th);
    }
    return 1;
}

void dl_linkcheck_json(jb_t *b)
{
    pthread_mutex_lock(&g_lock);
    jb_printf(b, "{\"state\":\"%s\",\"url\":", g_lc.state == 1 ? "checking" : g_lc.state == 2 ? "done" : "idle");
    jb_str(b, g_lc.url);
    jb_printf(b, ",\"found\":%s,\"status\":%d,\"page\":%s,\"one_shot\":%s,\"pass\":%d,\"resolved\":%s,\"size\":%lld,\"name\":",
              g_lc.ok ? "true" : "false", g_lc.status, g_lc.page ? "true" : "false", g_lc.one_shot ? "true" : "false", g_lc.pass,
              g_lc.resolved ? "true" : "false", g_lc.size);
    jb_str(b, g_lc.name);
    jb_printf(b, ",\"error\":");
    jb_str(b, g_lc.error);
    jb_printf(b, ",\"direct\":");
    jb_str(b, g_lc.direct);
    jb_printf(b, "}");
    pthread_mutex_unlock(&g_lock);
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
/* 0.0.137 (Kelvin): 64 is back, for a download that asks for more than 32 (the choice stays at 32 unless changed). Its
 * share comes from 64 instead of 32, so all together never pass 64. */
static int total_for(int conns)
{
    return conns > TOTAL_CONNS ? DL_MAX_CONNS : TOTAL_CONNS;
}

/* the downloads running now (a plain read of the states: called with and without g_lock) */
static int running_now(void)
{
    int n = 0;
    for (int i = 0; i < MAX_DL; i++)
        if (g_dl[i].used && g_dl[i].state == ST_RUNNING) n++;
    return n;
}

static int conns_cap(const dl_t *d)
{
    /* 0.16.54 (Kelvin): shared among the downloads running now, not among "how many at once". With 3 at once and
     * one download, it got 10 of 32 connections (the Naruto's "10 accepted" was this cap, not the server). */
    int running = running_now();
    int cap = total_for(d->conns) / (running > 0 ? running : 1);
    if (cap < 1) cap = 1;
    return d->conns < cap ? d->conns : cap;
}

static void run(dl_t *d)
{
    char where[300], host[256], msg[192];
    http_info_t info;
    long long t_start = now_ms();
    /* 0.16.54: the process's CPU time and the decryption time, for the CPU part of the summary line */
    struct rusage ru0;
    uint64_t gcm_ns0, gcm_b0;
    int ru_ok = getrusage(RUSAGE_SELF, &ru0) == 0;
    gcm_stats(&gcm_ns0, &gcm_b0);

    http_url_for_log(d->url, where, sizeof(where));
    host_of(d->url, host, sizeof(host));
    log_line("dl %d: starting %s, %d connection(s)%s", d->id, where, d->conns, d->insecure ? ", certificate not checked" : "");

    if (fs_drive_missing(d->dir)) { /* before the site is asked: its link may work only once */
        fail_no_drive(d);
        return;
    }
    if (d->nseg == 0 && d->name[0] && !d->wanted[0]) reload_part(d);

    /* 1. Probe. 0.16.54: a download that goes on (part on disk, its file's link known) asks that link first: the
     * site's page link may work only once (AkiraBox /download/e1...: asked again, it wanted a captcha and the
     * game was lost). Not MEGA: its key comes from the look-up. */
    resolve_info_t ri;
    memset(&ri, 0, sizeof(ri));
    int probed = 0, reused = 0;
    if (d->nseg > 0 && d->size > 0 && d->final_url[0] && !strstr(host, "mega.")) {
        http_info_t i0;
        http_conn_t *c0 = http_get(d->final_url, 0, 0, d->insecure, &d->opts, d->url, &i0, NULL, 0);
        if (c0) {
            http_close(c0);
            if (i0.status == 206 && i0.range_total == d->size && !i0.page) {
                info = i0;
                probed = reused = 1;
                if (!d->link[0]) snprintf(d->link, sizeof(d->link), "%s", d->final_url);
                log_line("dl %d: the file's link still works: going on with it, the site is not asked again", d->id);
            }
        }
        if (!reused) log_line("dl %d: the file's link no longer works (%s): asking the site again", d->id, c0 ? "it answers otherwise" : i0.error);
    }
    /* 0.16.58: a new download whose file link the link box found moments ago: that link first, the site's page only
     * if it no longer works (the page may refuse the second ask: MediaFire, 21/12) */
    if (!reused && d->try_direct && d->final_url[0] && d->nseg == 0 && !strstr(host, "mega.")) {
        http_info_t i0;
        http_conn_t *c0 = http_get(d->final_url, 0, 0, d->insecure, &d->opts, d->url, &i0, NULL, 0);
        if (c0) {
            http_close(c0);
            if (i0.status == 206 && i0.range_total > 0 && !i0.page) {
                info = i0;
                probed = reused = 1;
                snprintf(d->link, sizeof(d->link), "%s", d->final_url);
                log_line("dl %d: the file link the link box found works: the site is not asked again", d->id);
            }
        }
        if (!reused) {
            log_line("dl %d: the file link the link box found no longer works (%s): asking the site", d->id, c0 ? "it answers otherwise" : i0.error);
            d->final_url[0] = 0;
        }
    }
    d->try_direct = 0;
    if (!reused) probed = probe(d->url, d->insecure, &d->opts, d->link, d->final_url, &info, &ri);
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

    /* also before anything on disk is touched */
    if (size > FAT32_MAX && fs_is_fat32(d->dir)) {
        if (d->stop) finish_stopped(d, d->stop);
        else fail(d, FAT32_MSG, 0);
        return;
    }

    d->open = 0;
    /* 2. Name, and whether what is on disk can be kept */
    int may_adopt = d->nseg == 0 && ranges && size > 0 && !d->one_shot && !d->aes_ctr;
    if (d->name[0] && d->wanted[0] && may_adopt) adopt_part(d, d->wanted, &info, size);
    d->wanted[0] = 0;
    if (!d->name[0]) {
        char wanted[256];
        if (!info.filename[0] && !http_url_name(d->final_url, wanted, sizeof(wanted)) &&
            !http_url_name(d->link, wanted, sizeof(wanted)))
            snprintf(wanted, sizeof(wanted), "download");
        if (info.filename[0]) snprintf(wanted, sizeof(wanted), "%s", info.filename);
        if (!may_adopt || !adopt_part(d, wanted, &info, size)) pick_name(d, wanted);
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
    d->cap_seen = ranges ? conns_cap(d) : 0;
    d->run_ms = now_ms();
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
        if (ranges) d->cap_seen = conns_cap(d);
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
    {
        /* the whole process (other downloads at the same time count too); 100% = one CPU core busy */
        struct rusage ru1;
        uint64_t gcm_ns1, gcm_b1;
        gcm_stats(&gcm_ns1, &gcm_b1);
        double wall = (now_ms() - t_start) / 1000.0;
        if (ru_ok && getrusage(RUSAGE_SELF, &ru1) == 0 && wall > 1) {
            double cpu = (ru1.ru_utime.tv_sec - ru0.ru_utime.tv_sec) + (ru1.ru_stime.tv_sec - ru0.ru_stime.tv_sec) +
                         ((ru1.ru_utime.tv_usec - ru0.ru_utime.tv_usec) + (ru1.ru_stime.tv_usec - ru0.ru_stime.tv_usec)) / 1e6;
            double dec = (gcm_ns1 - gcm_ns0) / 1e9, decmb = (gcm_b1 - gcm_b0) / (1024.0 * 1024.0);
            log_line("dl %d: cpu %.1f s in %.1f s = %.0f%% of one core; HTTPS decryption %.1f s (%.0f%% of one core, %.0f MB at %.1f MB/s per core, %s)",
                     d->id, cpu, wall, 100 * cpu / wall, dec, 100 * dec / wall, decmb, dec > 0 ? decmb / dec : 0,
                     crypt_hw_active() ? "by the CPU's AES-NI/PCLMUL" : "in software");
        }
    }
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
    if (stop == STOP_PAUSE || stop == STOP_SHUTDOWN || stop == STOP_RESTART) {
        finish_stopped(d, stop);
        return;
    }
    if (stop == STOP_FATAL && fs_drive_missing(d->dir)) {
        fail_no_drive(d);
        return;
    }
    if (stop == STOP_FATAL) {
        snprintf(msg, sizeof(msg), "%s", d->error); /* 0.0.136: fail() writes d->error: from itself, it could come out empty */
        fail(d, msg, 0);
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
    int waiting = waiting_at(path) >= 0;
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
        /* 0.16.58: the file link the app's link box found moments ago */
        static char direct[HTTP_URL_MAX];
        direct[0] = 0;
        if (newid > 0 && json_str(s, "direct", direct, sizeof(direct)) && direct[0]) set_direct(newid, direct);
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
    } else if (!strcmp(cmd, "conns")) {
        dl_set_conns(id, (int)json_num(s, "n", 0));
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
    } else if (!strcmp(cmd, "clear_log")) {
        log_clear();
        log_line("log cleared by the person, on the page");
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
            if (waiting_add(path)) {
                log_line("dl: a relayed extraction waits for the file job that is running now");
            }
            free(s);
            return;
        }
        waiting_done(path);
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
            if (waiting_add(path)) {
                log_line("dl: a relayed %s waits for the file job that is running now", op);
            }
            free(s);
            return;
        }
        waiting_done(path);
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

static void set_diag(int code, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static int state_file_running(const char *name);

/* 0.16.54, the black box: one line a minute with what this side is doing, so the log of a PS4 that froze
 * shows the last minute before it (memory is the peak so far: ru_maxrss). */
static void alive_line(const char *who)
{
    static long long last, started;
    long long now = now_ms();
    if (!started) started = now;
    if (now - last < 60000) return;
    last = now;
    int total = 0, running = 0, queued = 0;
    long long speed = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL; i++) {
        if (!g_dl[i].used) continue;
        total++;
        if (g_dl[i].state == ST_RUNNING) running++, speed += (long long)g_dl[i].speed;
        else if (g_dl[i].state == ST_QUEUED) queued++;
    }
    pthread_mutex_unlock(&g_lock);
    struct rusage ru;
    long peak = getrusage(RUSAGE_SELF, &ru) == 0 ? ru.ru_maxrss / 1024 : -1;
    log_line("alive: %s, up %lld min, downloads %d running (%.1f MB/s) %d queued %d in all, file job %s, install %s, peak memory %ld MB",
             who, (now - started) / 60000, running, speed / 1048576.0, queued, total, fs_job_running() ? "yes" : "no",
             state_file_running("install.json") ? "yes" : "no", peak);
}

/* The app downloading by itself: a daemon that shows up later (a slow console, or loaded by hand) would then
 * run the same queue. Only seen and told, every 10 s, by the heartbeat changing -- no sleep here. */
static void late_daemon_check(void)
{
    static long long last;
    static char prev[64];
    static int told;
    long long now = now_ms();
    if (told || now - last < 10000) return;
    last = now;
    char path[FS_PATH_MAX + 32];
    snprintf(path, sizeof(path), "%s/daemon.heartbeat", g_state_dir);
    char *t = read_file(path);
    char cur[64] = "";
    if (t) {
        snprintf(cur, sizeof(cur), "%s", t);
        free(t);
    }
    if (prev[0] && cur[0] && strcmp(prev, cur)) {
        told = 1;
        set_diag(DL_DIAG_LATE, "build %d", atoi(strchr(cur, ' ') ? strchr(cur, ' ') + 1 : "0"));
        log_line("dl: a background service started after this app (it downloads by itself): reopen the app to hand the downloads to it");
    }
    snprintf(prev, sizeof(prev), "%s", cur);
}

static void *sched_main(void *arg)
{
    (void)arg;
    while (g_running) {
        alive_line(g_is_daemon ? "daemon" : "app downloading by itself");
        if (!g_is_daemon) late_daemon_check();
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
                d->cap_seen = 0; /* until run() starts its connections: no share to compare (it restarted twice) */
                d->run_ms = now_ms();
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
        /* 0.16.54: when a download starts or ends, the others' share of the connections changes: a running one
         * whose share changed goes on from where it is with the new number (it stops for a moment, keeps its
         * .part). Up only when the server took all it had (more would not help otherwise); never in its first
         * 15 s; never one without ranges (it would start over). */
        {
            long long now = now_ms();
            for (int i = 0; i < MAX_DL; i++) {
                dl_t *d = &g_dl[i];
                if (!d->used || d->state != ST_RUNNING || d->stop || !d->ranges || d->cap_seen <= 0 || now - d->run_ms < 15000) continue;
                int cap = conns_cap(d), was = d->cap_seen;
                if (cap == was) continue;
                if (d->size > 0 && d->size - d->done < 256LL * 1024 * 1024) {
                    d->cap_seen = cap; /* almost done: not worth a stop */
                    continue;
                }
                int want = d->conns;
                int had = want < was ? want : was, will = want < cap ? want : cap;
                if (will == had) {
                    d->cap_seen = cap; /* its own number is below both: nothing changes for it */
                    continue;
                }
                if (will > had && d->accepted < had) {
                    d->cap_seen = cap; /* the server took fewer than it had: more would not help */
                    continue;
                }
                d->stop = STOP_RESTART;
                log_line("dl %d: %d download(s) running now: going on with %d connection(s) instead of %d", d->id, running_now(), will, had);
            }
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

/* 0.16.54: why the background service is or isn't running, for the TV, the page and the log (Issues #4/#5:
 * on 6.72 downloads were slow and stopped when the app closed: no daemon, and nobody could tell why). */
static int g_diag = DL_DIAG_NONE;
static char g_diag_detail[160];
static int heartbeat_build(const char *state_dir);

static void set_diag(int code, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void set_diag(int code, const char *fmt, ...)
{
    char d[sizeof(g_diag_detail)] = "";
    if (fmt) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(d, sizeof(d), fmt, ap);
        va_end(ap);
    }
    pthread_mutex_lock(&g_lock);
    g_diag = code;
    memcpy(g_diag_detail, d, sizeof(d));
    pthread_mutex_unlock(&g_lock);
    log_line("diag: background service: %s%s%s", dl_diag_key(code), d[0] ? ": " : "", d);
}

const char *dl_diag_key(int code)
{
    switch (code) {
    case DL_DIAG_OK: return "ok";
    case DL_DIAG_NO_IP: return "no_ip";
    case DL_DIAG_NO_GOLDHEN: return "no_goldhen";
    case DL_DIAG_SEND_FAILED: return "send_failed";
    case DL_DIAG_NOT_STARTED: return "not_started";
    case DL_DIAG_STOPPED: return "stopped";
    case DL_DIAG_LATE: return "late";
    case DL_DIAG_NO_ELF: return "no_elf";
    default: return "none";
    }
}

int dl_daemon_diag(char *detail, size_t n)
{
    pthread_mutex_lock(&g_lock);
    int c = g_diag;
    if (detail && n) snprintf(detail, n, "%s", g_diag_detail);
    pthread_mutex_unlock(&g_lock);
    return c;
}

/* After a send that gave no heartbeat: did the daemon write its log at all (else it never got to main(),
 * e.g. the loader refused it), and if it did, what was its last line? */
/* 0.0.119: the stages the daemon went through before main() ("start 0", "klog 0", "kernel -78"...), written by the kit's
 * crt1.o, in one line. "" when there is no file: it never started, or could not write it. Returns 1 when its last
 * stage is the kernel one, failed: a firmware the kit does not know, where sending it again changes nothing. */
static int __attribute__((unused)) boot_trace_read(const char *state_dir, char *out, size_t n)
{
    char path[FS_PATH_MAX + 32];
    out[0] = 0;
    snprintf(path, sizeof(path), "%s/daemon-boot.txt", state_dir);
    char *s = read_file(path);
    if (!s) return 0;
    snprintf(out, n, "%s", s);
    free(s);
    size_t k = strlen(out);
    while (k && (out[k - 1] == '\n' || out[k - 1] == '\r')) out[--k] = 0;
    char *last = strrchr(out, '\n');
    last = last ? last + 1 : out;
    int kernel = !strncmp(last, "kernel ", 7) && atoi(last + 7) != 0;
    for (char *p = out; *p; p++)
        if (*p == '\n') *p = ',';
        else if ((unsigned char)*p < 0x20 || (unsigned char)*p > 0x7e || *p == '"' || *p == '\\') *p = '?';
    return kernel;
}

static void __attribute__((unused)) diag_after_send(const char *state_dir, time_t sent_at)
{
    char path[FS_PATH_MAX + 32];
    struct stat st;
    snprintf(path, sizeof(path), "%s/daemon.txt", state_dir);
    if (stat(path, &st) != 0 || st.st_mtime + 2 < sent_at) {
        char boot[120];
        boot_trace_read(state_dir, boot, sizeof(boot));
        if (boot[0]) set_diag(DL_DIAG_NOT_STARTED, "GoldHEN took it, but it stopped at: %s", boot);
        else set_diag(DL_DIAG_NOT_STARTED, "GoldHEN took it, but it wrote nothing (no start record)");
        return;
    }
    FILE *f = fopen(path, "r");
    char last[300] = "", line[300];
    if (f) {
        if (st.st_size > 4096) fseek(f, -4096, SEEK_END);
        while (fgets(line, sizeof(line), f))
            if (line[0] && line[0] != '\n') memcpy(last, line, sizeof(line));
        fclose(f);
    }
    size_t k = strlen(last);
    while (k && (last[k - 1] == '\n' || last[k - 1] == '\r')) last[--k] = 0;
    const char *msg = strstr(last, "| ") ? strstr(last, "| ") + 2 : last; /* without the time and thread */
    set_diag(DL_DIAG_STOPPED, "%.140s", msg[0] ? msg : "?");
}

/* The daemon's .elf from the package, whole, or NULL: a piece of it must never be sent */
__attribute__((unused)) static char *service_file(const char *path, size_t len)
{
    FILE *f = fopen(path, "rb");
    char *b = f ? malloc(len + 1) : NULL;
    const size_t n = b ? fread(b, 1, len + 1, f) : 0;
    if (f) fclose(f);
    if (b && n == len && len > 64 && !memcmp(b, "\177ELF", 4)) return b;
    log_line("dl: self-load: %s was not read: %s, %zu of %zu byte(s)", path, f ? "opened" : strerror(errno), n, len);
    free(b);
    return NULL;
}

/* Only meaningful in the app build (see PS4DM_APP above) and only called when daemon_alive() just
 * said no: tries to start a daemon itself, from the console alone, with no PC involved at all. Sends
 * the daemon's own .elf -- a file of this app's package -- straight to GoldHEN's own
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
static int self_load_once(const char *state_dir, int wait_ms, char *err, size_t errn)
{
    (void)wait_ms;
#ifdef PS4DM_APP
    char ip[INET_ADDRSTRLEN];
    if (!local_ipv4(ip, sizeof(ip))) {
        log_line("dl: self-load: no local IP yet, cannot reach GoldHEN's loader");
        set_diag(DL_DIAG_NO_IP, NULL);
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
        set_diag(DL_DIAG_NO_GOLDHEN, "port 9090: %s", strerror(errno));
        if (err) snprintf(err, errn, "could not reach GoldHEN's loader at %s:9090 -- is GoldHEN active this boot?", ip);
        close(fd);
        return 0;
    }
    char *elf = service_file("/app0/assets/videos/servico.elf", DAEMON_ELF_LEN);
    if (!elf) {
        set_diag(DL_DIAG_NO_ELF, NULL);
        if (err) snprintf(err, errn, "the daemon's file is missing from this app");
        close(fd);
        return 0;
    }
    char boot[120];
    snprintf(boot, sizeof(boot), "%.90s/daemon-boot.txt", state_dir);
    unlink(boot); /* only what this send writes counts */
    size_t sent = 0;
    while (sent < DAEMON_ELF_LEN) {
        ssize_t n = send(fd, elf + sent, DAEMON_ELF_LEN - sent, 0);
        if (n <= 0) {
            log_line("dl: self-load: send() failed after %zu/%u byte(s): %s", sent, DAEMON_ELF_LEN, strerror(errno));
            set_diag(DL_DIAG_SEND_FAILED, "%zu of %u bytes: %s", sent, DAEMON_ELF_LEN, strerror(errno));
            if (err) snprintf(err, errn, "send() failed after %zu/%u byte(s): %s", sent, DAEMON_ELF_LEN, strerror(errno));
            close(fd);
            free(elf);
            return 0;
        }
        sent += (size_t)n;
    }
    close(fd);
    free(elf);
    log_line("dl: self-load: sent the daemon (%u byte(s)) to GoldHEN's loader, waiting for it to start", DAEMON_ELF_LEN);
    /* 0.16.54: up to 12 s, not a fixed 3 s -- a slower console (6.72 Fat) may need more to start it, and the
     * app decides only once whether it downloads itself */
    time_t sent_at = time(NULL);
    long long t0 = now_ms();
    sleep_ms(1500);
    while (!daemon_alive(state_dir)) {
        if (now_ms() - t0 > wait_ms) {
            log_line("dl: self-load: no heartbeat from the daemon %lld s after the send", (now_ms() - t0) / 1000);
            diag_after_send(state_dir, sent_at);
            return 1;
        }
        sleep_ms(500);
    }
    log_line("dl: self-load: the daemon answered after %lld.%lld s", (now_ms() - t0) / 1000, (now_ms() - t0) % 1000 / 100);
    boot_trace_read(state_dir, boot, sizeof(boot));
    log_line("dl: self-load: start record: %s", boot[0] ? boot : "none");
    set_diag(DL_DIAG_OK, "build %d", heartbeat_build(state_dir));
    return 1;
#else
    (void)state_dir;
    if (err) snprintf(err, errn, "not built into this binary");
    return 0;
#endif
}

static int dl_self_load_daemon(const char *state_dir, char *err, size_t errn)
{
    return self_load_once(state_dir, 12000, err, errn);
}

/* 0.0.119, only while the app starts (before it decides who downloads): up to 3 sends. On a 12.02 the first gave nothing
 * and the next opening of the app, a minute later, worked (report 29). A daemon that comes late and one from the next
 * send do not both stay: the newer asks the older to step down (daemon_request_takeover). */
static void self_load_at_start(const char *state_dir)
{
    for (int i = 1; i <= 3; i++) {
        self_load_once(state_dir, i == 1 ? 12000 : 8000, NULL, 0);
        if (dl_daemon_diag(NULL, 0) != DL_DIAG_NOT_STARTED) return;
        char boot[120];
        if (boot_trace_read(state_dir, boot, sizeof(boot))) {
            log_line("dl: self-load: the daemon does not know this firmware: not trying again");
            return;
        }
        if (i == 3) break;
        sleep_ms(2000);
        if (daemon_alive(state_dir)) {
            log_line("dl: self-load: the daemon was only late");
            set_diag(DL_DIAG_OK, "build %d", heartbeat_build(state_dir));
            return;
        }
        log_line("dl: self-load: sending it again (try %d of 3)", i + 1);
    }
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

/* The running daemon's build, from its heartbeat ("<time> <build>"); -1 when it cannot be read. */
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
    /* 0.16.56: a heartbeat read while the daemon rewrites it (every 250 ms) can come half written. That read as
     * "build 0", and the app took the daemon for an old one to replace (user log, 19/12: "the daemon running is
     * older (build 0, this app has 229)"). Anything but "<time> <build>" is now "unknown", like no file. (Daemons
     * before 0.16.23 wrote only the time; none is left in use.) */
    return n == 2 ? build : -1;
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
    static int told, tried_from = -1;
    if (g_is_daemon || !g_passive) return 0;
    int build = heartbeat_build(g_state_dir);
    if (build < 0 || build >= PSDM_BUILD) return 0;
    /* 0.16.57: once only per build seen. 0.16.56 shipped an embedded daemon still saying build 229 (not rebuilt), so
     * the app sent it every minute and GoldHEN showed its payload notice each time (Kelvin, 20/12). If the one just
     * sent answers with the same old build, the embedded copy is that build: stop and say so. */
    if (tried_from == build) {
        if (told != 2) log_line("dl: the daemon in this app also says build %d (not %d): not sending it again", build, PSDM_BUILD);
        told = 2;
        return 0;
    }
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
    tried_from = build;
    return dl_self_load_daemon(g_state_dir, NULL, 0);
}

static void *passive_main(void *arg)
{
    (void)arg;
    int ticks = 0;
    while (g_running) {
        alive_line("app (the background service downloads)");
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
    int seen_alive = 0;
    if (!g_is_daemon) {
        if (!daemon_alive(state_dir)) self_load_at_start(state_dir);
        else {
            seen_alive = 1;
            set_diag(DL_DIAG_OK, "build %d, already running", heartbeat_build(state_dir));
        }
    }
    g_passive = daemon_alive(state_dir);
    /* 0.16.55: a daemon that just answered is not given up on after one 3 s look. On 19/12 the daemon was writing a
     * 45 GB game to the internal drive, its heartbeat stood still for a few seconds, and this second look said
     * "stopped" -- so the app downloaded the same file next to the daemon (its alive lines went on every minute).
     * Wait up to 6 s more for the heartbeat to move before deciding. */
    if (!g_passive && seen_alive && heartbeat_moved(state_dir, 6000)) {
        g_passive = 1;
        log_line("dl: the background service was slow to answer (its drive is busy), but it is running");
    }
    if (!g_is_daemon && !g_passive && dl_daemon_diag(NULL, 0) == DL_DIAG_OK) set_diag(DL_DIAG_STOPPED, "it answered once, then stopped");
    if (!g_is_daemon && !g_passive)
        log_line("dl: no background service: this app downloads by itself, and its downloads stop when it closes");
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
    if (!g_passive) g_bak_joinable = thread_start(&g_bak_th, backup_main, NULL, "queue copy");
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
    if (g_bak_joinable) {
        pthread_join(g_bak_th, NULL);
        g_bak_joinable = 0;
    }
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
    uint64_t none = 0;
    backup_queue(&none);
}

/* 0.16.58: the file link the link box found for this same link moments ago (21/12: MediaFire let the box through
 * once in four, then refused the download 14 s later, when it asked for the page again). Copied into out, or "". */
#define LC_REUSE_MS (30LL * 60 * 1000)
static void lc_direct_for(const char *url, char *out, size_t outn)
{
    out[0] = 0;
    pthread_mutex_lock(&g_lock);
    if (g_lc.state == 2 && g_lc.ok && !g_lc.page && !g_lc.one_shot && !g_lc.pass && g_lc.direct[0] &&
        !strcmp(g_lc.url, url) && strcmp(g_lc.direct, url) && now_ms() - g_lc.at < LC_REUSE_MS &&
        (!strncmp(g_lc.direct, "http://", 7) || !strncmp(g_lc.direct, "https://", 8)) && !strstr(g_lc.direct, "mega."))
        snprintf(out, outn, "%s", g_lc.direct);
    pthread_mutex_unlock(&g_lock);
}

/* 0.16.58: give a new download the file link to try before the site's page (the daemon's side of "direct") */
static void set_direct(int id, const char *direct)
{
    if (!direct || !direct[0] || strlen(direct) >= HTTP_URL_MAX ||
        (strncmp(direct, "http://", 7) && strncmp(direct, "https://", 8)) || strstr(direct, "mega."))
        return;
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    if (d && d->state == ST_QUEUED && !d->nseg) {
        snprintf(d->final_url, sizeof(d->final_url), "%s", direct);
        d->try_direct = 1;
        d->looked = 1; /* no early look at the page: the file link goes first */
    }
    pthread_mutex_unlock(&g_lock);
}

int dl_add(const char *url, const char *dir, const char *name, int conns, int insecure, const http_opts_t *opts, char *err,
           size_t errn)
{
    char direct[HTTP_URL_MAX];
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
    if (conns <= 0) conns = settings_conns(); /* 0.16.54: the Options choice (32 unless changed) */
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
        lc_direct_for(url, direct, sizeof(direct));
        if (direct[0]) {
            jb_printf(&b, ",\"direct\":");
            jb_str(&b, direct);
        }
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
    if (name) snprintf(d->wanted, sizeof(d->wanted), "%s", name);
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
    /* the app on its own (no daemon) has the link box's result right here */
    lc_direct_for(url, direct, sizeof(direct));
    if (direct[0]) set_direct(id, direct);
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

/* 0.0.103: the daemon's needpw.json (src/auto.c), read at most every 2 s, the last answer kept: the archives waiting for
 * their password. The TV's thread and the page both ask. */
static pthread_mutex_t g_needpw_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_needpw[4096];

static void needpw_refresh(void)
{
    static long long read_at;
    long long nowr = now_ms();
    pthread_mutex_lock(&g_needpw_lock);
    if (!read_at || nowr - read_at >= 2000) {
        char fp[FS_PATH_MAX + 16];
        snprintf(fp, sizeof(fp), "%s/needpw.json", g_state_dir);
        char *s = read_file(fp);
        snprintf(g_needpw, sizeof(g_needpw), "%s", s && strlen(s) < sizeof(g_needpw) ? s : "");
        free(s);
        read_at = nowr;
    }
    pthread_mutex_unlock(&g_needpw_lock);
}

int dl_needpw_view(char *name, size_t namen)
{
    needpw_refresh();
    char copy[sizeof(g_needpw)];
    pthread_mutex_lock(&g_needpw_lock);
    memcpy(copy, g_needpw, sizeof(copy));
    pthread_mutex_unlock(&g_needpw_lock);
    const char *arr = copy[0] ? json_get(copy, "items") : NULL, *item, *p = arr && *arr == '[' ? arr : NULL;
    int n = 0;
    while (p && (p = json_next(p, &item)) != NULL) {
        char path[FS_PATH_MAX];
        if (!n && json_str_at(item, path, sizeof(path))) {
            const char *b = strrchr(path, '/');
            snprintf(name, namen, "%s", b ? b + 1 : path);
        }
        n++;
    }
    return n;
}

static pthread_mutex_t g_instview_lock = PTHREAD_MUTEX_INITIALIZER; /* the TV's thread and the page both ask */

int dl_install_view(char *name, size_t namen, int *state, int *percent, int *queued, unsigned *err, long long *eta)
{
    /* 0.16.59: the TV's line for the PKG the PS4 installs, from the daemon's install.json (under 300 bytes). The TV's
     * thread calls this twice a second: the file is read at most every 2 s, the last answer kept in between. */
    static long long read_at;
    static char kept[512];
    char last[sizeof(kept)];
    long long nowr = now_ms();
    pthread_mutex_lock(&g_instview_lock);
    if (!read_at || nowr - read_at >= 2000) {
        char fp[FS_PATH_MAX + 16];
        snprintf(fp, sizeof(fp), "%s/install.json", g_state_dir);
        char *s = read_file(fp);
        snprintf(kept, sizeof(kept), "%s", s ? s : "");
        free(s);
        read_at = nowr;
    }
    memcpy(last, kept, sizeof(last));
    pthread_mutex_unlock(&g_instview_lock);
    if (!last[0]) return 0;
    char st[16] = "";
    if (!json_str(last, "name", name, namen) || !json_str(last, "state", st, sizeof(st))) return 0;
    long long ts = (long long)json_num(last, "ts", 0), age = (long long)time(NULL) - ts;
    *percent = (int)json_num(last, "percent", 0);
    *queued = (int)json_num(last, "queued", 0);
    *err = (unsigned)json_num(last, "error", 0);
    *eta = (long long)json_num(last, "eta", -1); /* 0.0.105 */
    /* installing: rewritten every couple of seconds while it runs, so an old one is a daemon that went away; a finished
     * one stays a minute */
    if (!strcmp(st, "installing")) {
        *state = 0;
        return age < 120;
    }
    *state = !strcmp(st, "done") ? 1 : 2;
    return age >= 0 && age < 60;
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

int dl_relay_install(const char *path, int del, char *err, size_t errn)
{
    if (!g_passive) {
        snprintf(err, errn, "the background service (daemon) is not running, and only it can install. Open the app again; if it goes on, install with GoldHEN → Debug Settings → Package Installer");
        return 0;
    }
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{\"cmd\":\"install\",\"path\":");
    jb_str(&b, path);
    jb_printf(&b, ",\"delete\":%s}", del ? "true" : "false");
    int ok = !b.failed && relay(b.buf, b.len);
    jb_free(&b);
    if (!ok) {
        snprintf(err, errn, "could not reach the daemon's inbox");
        return 0;
    }
    log_line("dl: install of %s handed to the daemon%s", path, del ? " (the PKG is deleted after)" : "");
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

/* 0.16.54 (Kelvin): change a download's connections without losing what it has. A running one stops, keeps its .part
 * and goes back to the queue, and takes up from where it was with the new number (an AkiraBox game added with 4
 * connections by mistake went at 4-29 MB/s; the server took all 4 and would have taken more). */
int dl_set_conns(int id, int n)
{
    if (n < 1) return 0;
    if (n > DL_MAX_CONNS) n = DL_MAX_CONNS;
    if (g_passive) {
        char j[80];
        if (id <= 0) return 0;
        return relay(j, (size_t)snprintf(j, sizeof(j), "{\"cmd\":\"conns\",\"id\":%d,\"n\":%d}", id, n));
    }
    int ok = 0, was = 0, running = 0;
    pthread_mutex_lock(&g_lock);
    dl_t *d = find(id);
    if (d && d->state != ST_DONE) {
        was = d->conns;
        d->conns = n;
        g_dirty = ok = 1;
        if (d->state == ST_RUNNING && was != n && !d->stop) {
            d->stop = STOP_RESTART;
            running = 1;
        }
    }
    pthread_mutex_unlock(&g_lock);
    if (ok) log_line("dl %d: connections %d -> %d%s", id, was, n, running ? ": it goes on from where it is" : "");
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
        d->final_url[0] = d->link[0] = 0; /* a new link: the old file link is not tried first (0.16.54) */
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

int dl_clear_daemon_log(void)
{
    if (g_passive) {
        char j[32];
        return relay(j, (size_t)snprintf(j, sizeof(j), "{\"cmd\":\"clear_log\"}"));
    }
    char path[FS_PATH_MAX + 24];
    snprintf(path, sizeof(path), "%s/daemon.txt.old", g_state_dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/daemon.txt", g_state_dir);
    if (!exists(path)) return 1;
    FILE *f = fopen(path, "wb"); /* emptied, not deleted: a service started late may have it open */
    if (f) fclose(f);
    return f != NULL;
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
    /* 0.0.103: the archives waiting for their password (the daemon's needpw.json), for the page's notice */
    needpw_refresh();
    pthread_mutex_lock(&g_needpw_lock);
    const char *arr = g_needpw[0] ? json_get(g_needpw, "items") : NULL;
    jb_printf(b, ",\"needpw\":[");
    const char *item, *p = arr && *arr == '[' ? arr : NULL; /* item by item: names have ']' in them ([SPSX]-...) */
    int n = 0;
    while (p && (p = json_next(p, &item)) != NULL) {
        char path[FS_PATH_MAX];
        if (!json_str_at(item, path, sizeof(path))) continue;
        if (n++) jb_printf(b, ",");
        jb_str(b, path);
    }
    jb_printf(b, "]");
    pthread_mutex_unlock(&g_needpw_lock);
    /* 0.0.105: the PKG being installed, the same line the TV shows, for the page's bar */
    char iname[256];
    int ist, ipct, iq;
    unsigned ierr;
    long long ieta;
    jb_printf(b, ",\"install\":");
    if (dl_install_view(iname, sizeof(iname), &ist, &ipct, &iq, &ierr, &ieta)) {
        jb_printf(b, "{\"name\":");
        jb_str(b, iname);
        jb_printf(b, ",\"state\":\"%s\",\"percent\":%d,\"eta\":%lld,\"queued\":%d,\"error\":%u}",
                  ist == 0 ? "installing" : ist == 1 ? "done" : "error", ipct, ieta, iq, ierr);
    } else jb_printf(b, "null");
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
            /* 0.0.102: the finished ones are not counted (the TV said "and 11 more" with 9 of 16 done) */
            if (g_dl[i].state != ST_DONE) (*total)++;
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

/* The title id in a PKG's head: its content id at 0x40 ("UP0000-CUSA12401_00-..."), the first bytes a download gets, so it
 * is there long before the file is done -- even when the file was renamed (Telegram groups do). 0 when not there yet. */
static int pkg_head_tid(const char *path, char *tid, size_t n)
{
    unsigned char h[0x80];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t got = fread(h, 1, sizeof(h), f);
    fclose(f);
    if (got < sizeof(h) || memcmp(h, "\x7f" "CNT", 4) != 0) return 0;
    const char *cid = (const char *)h + 0x40;
    if (cid[6] != '-' || cid[16] != '_') return 0;
    for (int k = 7; k < 16; k++)
        if (!isalnum((unsigned char)cid[k])) return 0;
    snprintf(tid, n, "%.9s", cid + 7);
    return 1;
}

/* 0.16.59: a paused or failed download of a DLC (its head says so) is not the game the others wait for */
static int head_is_dlc(const char *path)
{
    unsigned char h[0x80];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t got = fread(h, 1, sizeof(h), f);
    fclose(f);
    if (got < sizeof(h) || memcmp(h, "\x7f" "CNT", 4) != 0) return 0;
    unsigned type = (unsigned)h[0x74] << 24 | (unsigned)h[0x75] << 16 | (unsigned)h[0x76] << 8 | h[0x77];
    return type == 0x1B || type == 0x1C;
}

int dl_pending_name(const char *needle)
{
    size_t n = needle ? strlen(needle) : 0;
    int active = 0, stalled = 0, nread = 0;
    enum { READ_MAX = 8 };
    int read_id[READ_MAX], read_stalled[READ_MAX];
    char read_path[READ_MAX][FS_PATH_MAX + 300];
    if (!n) return 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL && !active; i++) {
        dl_t *d = &g_dl[i];
        if (!d->used) continue;
        /* running or queued: on its way. 0.16.59: paused or failed (still in the list): stalled -- it may still come */
        int on = d->state == ST_RUNNING || d->state == ST_QUEUED, st = d->state == ST_PAUSED || d->state == ST_FAILED;
        if (!on && !st) continue;
        int found = 0;
        if (d->tid[0]) { /* read from its head already */
            found = !strcasecmp(d->tid, needle);
        } else {
            const char *texts[2] = { d->name, d->url };
            for (int t = 0; t < 2 && !found; t++)
                for (const char *p = texts[t]; *p && !found; p++)
                    if (!strncasecmp(p, needle, n)) found = 1;
        }
        size_t ln = strlen(d->name);
        int is_pkg = ln > 4 && !strcasecmp(d->name + ln - 4, ".pkg");
        /* read the head: for a running .pkg with a name that does not tell, and for a stalled one (is it a DLC?) */
        if (is_pkg && nread < READ_MAX && ((!found && !d->tid[0] && d->state != ST_QUEUED) || (found && st))) {
            read_id[nread] = d->id;
            read_stalled[nread] = st;
            part_path(d, read_path[nread], sizeof(read_path[nread]), ".part");
            nread++;
            if (found && st) continue; /* decided after the read */
        }
        if (found && on) active = 1;
        else if (found) stalled = 1;
    }
    pthread_mutex_unlock(&g_lock);
    /* the files are read with the lock let go */
    for (int r = 0; r < nread && !active; r++) {
        char tid[16];
        if (!pkg_head_tid(read_path[r], tid, sizeof(tid))) {
            if (read_stalled[r]) stalled = 1; /* nothing on disk to read: the name said it is this game's */
            continue;
        }
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < MAX_DL; i++)
            if (g_dl[i].used && g_dl[i].id == read_id[r] && !g_dl[i].tid[0]) {
                snprintf(g_dl[i].tid, sizeof(g_dl[i].tid), "%s", tid);
                log_line("dl %d: its PKG head says %s (the name does not need to)", g_dl[i].id, tid);
            }
        pthread_mutex_unlock(&g_lock);
        if (strcasecmp(tid, needle)) continue;
        if (!read_stalled[r]) active = 1;
        else if (!head_is_dlc(read_path[r])) stalled = 1;
    }
    return active ? 1 : stalled ? 2 : 0;
}

int dl_pending_auto_archive(void)
{
    int found = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_DL && !found; i++) {
        dl_t *d = &g_dl[i];
        if (!d->used || !d->after || (d->state != ST_RUNNING && d->state != ST_QUEUED)) continue;
        /* an archive marked "extract and install", or one whose name is not known yet */
        size_t ln = strlen(d->name);
        found = !d->name[0] || !(ln > 4 && !strcasecmp(d->name + ln - 4, ".pkg"));
    }
    pthread_mutex_unlock(&g_lock);
    return found;
}
