#include "bigmem.h"
#include "fs.h"
#include "log.h"
#include "util.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#ifdef __PROSPERO__
#include <sys/mount.h>
#include <sys/param.h>
#elif !defined(PS4DM_ORBIS)
#include <sys/vfs.h>
#endif
#ifdef PS4DM_ORBIS
/* The console's statfs fills a FreeBSD struct (the toolchain's headers describe the Linux one): version u32, type u32,
 * flags u64, bsize u64 at 16, iosize u64, blocks u64 at 32, bfree u64, bavail i64 at 48. Read it from a plain buffer. */
extern int statfs(const char *path, void *buf);
extern int _fstatfs(int fd, void *buf); /* the console's libc exports it with the underscore */
#endif

#define MAX_ROOTS 16
#define COPY_BUF  (1024 * 1024)
#define JOB_MAX   256

static const char *g_default_roots[] = {
    "/data", "/mnt/usb0", "/mnt/usb1", "/mnt/usb2", "/mnt/usb3", "/mnt/usb4", "/mnt/usb5", "/mnt/usb6", "/mnt/usb7",
    "/mnt/ext0", "/mnt/ext1",
};
static char g_roots[MAX_ROOTS][FS_PATH_MAX];
static int g_nroots = -1;
static int (*g_busy)(const char *path);
static void (*g_changed)(const char *from, const char *to);

void fs_set_roots(const char *const *roots, int n)
{
    g_nroots = 0;
    for (int i = 0; i < n && i < MAX_ROOTS; i++) snprintf(g_roots[g_nroots++], FS_PATH_MAX, "%s", roots[i]);
}

void fs_set_busy_check(int (*busy)(const char *path))
{
    g_busy = busy;
}

void fs_set_changed(void (*changed)(const char *from, const char *to))
{
    g_changed = changed;
}

void fs_tell_changed(const char *from, const char *to)
{
    if (g_changed) g_changed(from, to);
}

static void ensure_roots(void)
{
    if (g_nroots < 0)
        fs_set_roots(g_default_roots, (int)(sizeof(g_default_roots) / sizeof(g_default_roots[0])));
}

/* A root counts when it exists and, for the drives, is a mount point of its own: an empty
 * /mnt/usb0 left on the system drive is not a USB drive */
static int root_mounted(const char *root)
{
    struct stat st;
    if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return 0;
#ifdef __PROSPERO__
    if (strcmp(root, "/data") != 0) {
        struct statfs sf;
        if (statfs(root, &sf) != 0 || strcmp(sf.f_mntonname, root) != 0) return 0;
    }
#endif
    return 1;
}

/* path inside (or equal to) dir, both resolved */
static int inside(const char *path, const char *dir)
{
    size_t n = strlen(dir);
    if (n > 1 && dir[n - 1] == '/') n--;
    return strncmp(path, dir, n) == 0 && (path[n] == 0 || path[n] == '/');
}

/* The resolved root holding a resolved path, or NULL */
static const char *root_of(const char *resolved)
{
    static char real[PATH_MAX];   /* realpath may write PATH_MAX bytes; FS_PATH_MAX is smaller on Linux */
    ensure_roots();
    for (int i = 0; i < g_nroots; i++) {
        if (!root_mounted(g_roots[i]) || !realpath(g_roots[i], real)) continue;
        if (inside(resolved, real)) return g_roots[i];
    }
    return NULL;
}

int fs_resolve(const char *path, char *out, size_t n)
{
    char real[PATH_MAX];
    if (!path || !*path || strlen(path) >= FS_PATH_MAX || !realpath(path, real)) return 0;
    if (!root_of(real)) return 0;
    snprintf(out, n, "%s", real);
    return 1;
}

int fs_name_ok(const char *name)
{
    if (!name || !*name || strlen(name) > 255 || !strcmp(name, ".") || !strcmp(name, "..")) return 0;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
        if (*p < 0x20 || strchr("/\\:*?\"<>|", *p)) return 0;
    return 1;
}

void fs_clean_name(const char *name, char *out, size_t n)
{
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p && o + 1 < n; p++)
        out[o++] = (*p < 0x20 || strchr("/\\:*?\"<>|", *p)) ? '_' : (char)*p;
    while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '.')) o--;  /* exFAT drops them */
    out[o] = 0;
    if (!out[0] || !strcmp(out, ".") || !strcmp(out, "..")) snprintf(out, n, "download");
}

int fs_resolve_new(const char *path, char *out, size_t n)
{
    char dir[FS_PATH_MAX], real[PATH_MAX];
    if (!path || strlen(path) >= FS_PATH_MAX) return 0;
    const char *slash = strrchr(path, '/');
    if (!slash || !fs_name_ok(slash + 1)) return 0;
    snprintf(dir, sizeof(dir), "%.*s", (int)(slash - path), path);
    if (!dir[0]) return 0;
    if (!realpath(dir, real) || !root_of(real)) return 0;
    int k = snprintf(out, n, "%s/%s", strcmp(real, "/") ? real : "", slash + 1);
    return k > 0 && (size_t)k < n;
}

int fs_is_root(const char *resolved)
{
    char real[PATH_MAX];
    ensure_roots();
    for (int i = 0; i < g_nroots; i++)
        if (realpath(g_roots[i], real) && !strcmp(real, resolved)) return 1;
    return 0;
}

/* Free and total bytes of the filesystem holding path. The console's statvfs can answer with zeros for the
 * partition: then the size is unknown (-1), and callers go ahead instead of refusing for "no space". */
static pthread_mutex_t g_space_lock = PTHREAD_MUTEX_INITIALIZER;

/* numbers that fit together: a block size that is a power of two from 512 to 1 MiB, a total between 1 GB and 64 TB
 * (the multiplication cannot overflow), and free space that is not more than the total */
static int space_ok(long long bsize, long long blocks, long long bfree, long long bavail)
{
    if (bsize < 512 || bsize > (1 << 20) || (bsize & (bsize - 1))) return 0;
    if (blocks <= 0 || blocks > (64LL << 40) / bsize || blocks * bsize < (1LL << 30)) return 0;
    if (bavail < 0 || bavail > blocks || bfree < bavail || bfree > blocks) return 0;
    return 1;
}

static int space_of(const char *path, long long *freeb, long long *total)
{
#ifndef PS4DM_NEED_LIBC_SHIMS /* 0.16.60: the app's C library says "ok" and fills nothing: 150 million GB free (report 27) */
    struct statvfs sv;
    if (statvfs(path, &sv) == 0 && sv.f_blocks != 0) {
        /* The PS4 Storage screen hides a reserved area: its "total" is the raw partition minus the blocks
         * that are free-but-not-available-to-the-user (f_bfree - f_bavail). Verified on hardware 09/12:
         * /data f_blocks=948662 MB, f_bfree-f_bavail=75893 MB -> 872769 MB, matching the shell's 872.8 GB.
         * Computing it this way (not a hardcoded reserve) works on any console/drive size. */
        long long reserved = (long long)(sv.f_bfree - sv.f_bavail) * (long long)sv.f_frsize;
        if (reserved < 0) reserved = 0;
        *freeb = (long long)sv.f_bavail * (long long)sv.f_frsize;
        *total = (long long)sv.f_blocks * (long long)sv.f_frsize - reserved;
        return 0;
    }
#endif
    /* the console's statvfs may answer zeros: try statfs, and log the raw numbers once per path */
    long long bsize = 0, blocks = 0, bfree = 0, bavail = 0;
    static char logged[MAX_ROOTS][FS_PATH_MAX];
    static int nlogged;
    int ok;
    char raw[96] = "";
#ifdef PS4DM_ORBIS
    static unsigned char buf[4096] __attribute__((aligned(8)));
    pthread_mutex_lock(&g_space_lock);
    memset(buf, 0, sizeof(buf));
    ok = statfs(path, buf) == 0;
    if (!ok) { /* the sandbox may refuse the path form (EPERM): ask through an open folder */
        int dfd = open(path, O_RDONLY);
        if (dfd >= 0) {
            memset(buf, 0, sizeof(buf));
            ok = _fstatfs(dfd, buf) == 0;
            close(dfd);
        }
    }
    if (ok) {
        uint64_t u[8];
        memcpy(u, buf + 16, 8);
        bsize = (long long)u[0];
        memcpy(u, buf + 32, 24);
        blocks = (long long)u[0], bfree = (long long)u[1], bavail = (long long)u[2];
        snprintf(raw, sizeof(raw), "version %08x", (unsigned)(buf[0] | buf[1] << 8 | buf[2] << 16 | (unsigned)buf[3] << 24));
        if (!space_ok(bsize, blocks, bfree, bavail)) {
            /* the layout is not the FreeBSD one: look for four numbers that fit together (block size, blocks, free, available) */
            for (int o = 0; o <= 64; o += 8) {
                for (int gap = 8; gap <= 16; gap += 8) {
                    uint64_t v[4];
                    memcpy(&v[0], buf + o, 8);
                    memcpy(&v[1], buf + o + gap, 8);
                    memcpy(&v[2], buf + o + gap + 8, 8);
                    memcpy(&v[3], buf + o + gap + 16, 8);
                    if (v[0] < (1ULL << 40) && v[1] < (1ULL << 62) && v[2] < (1ULL << 62) && v[3] < (1ULL << 62) &&
                        space_ok((long long)v[0], (long long)v[1], (long long)v[2], (long long)v[3])) {
                        bsize = (long long)v[0], blocks = (long long)v[1], bfree = (long long)v[2], bavail = (long long)v[3];
                        snprintf(raw, sizeof(raw), "found at byte %d", o);
                        o = 1000;
                        break;
                    }
                }
            }
        }
    }
    pthread_mutex_unlock(&g_space_lock);
#else
    struct statfs sf;
    ok = statfs(path, &sf) == 0;
    if (ok) bsize = (long long)sf.f_bsize, blocks = (long long)sf.f_blocks, bfree = (long long)sf.f_bfree, bavail = (long long)sf.f_bavail;
#endif
    int seen = 0;
    pthread_mutex_lock(&g_space_lock);
    for (int i = 0; i < nlogged; i++) if (strcmp(logged[i], path) == 0) seen = 1;
    if (!seen && nlogged < MAX_ROOTS) snprintf(logged[nlogged++], FS_PATH_MAX, "%s", path);
    else seen = 1; /* 0.16.56: the table is full: stop logging (it logged every call after that, report 13) */
    pthread_mutex_unlock(&g_space_lock);
    if (!seen) {
        if (ok) {
            log_line("fs: space of %s: statfs bsize %lld blocks %lld bfree %lld bavail %lld %s", path, bsize, blocks, bfree, bavail, raw);
#ifdef PS4DM_ORBIS
            char hex[200];
            int hn = 0;
            for (int i = 0; i < 96 && hn < (int)sizeof(hex) - 4; i++) hn += snprintf(hex + hn, sizeof(hex) - (size_t)hn, "%02x%s", buf[i], i % 8 == 7 ? " " : "");
            log_line("fs: statfs raw: %s", hex);
#endif
        }
        else log_line("fs: space of %s: statfs failed (%s)", path, strerror(errno));
    }
    if (!ok || !space_ok(bsize, blocks, bfree, bavail)) return -1;
    long long reserved = (bfree - bavail) * bsize; /* usable total, as the Storage screen shows -- see above */
    if (reserved < 0) reserved = 0;
    *freeb = bavail * bsize;
    *total = blocks * bsize - reserved;
    return 0;
}

long long fs_free_bytes(const char *path)
{
    long long f, t;
    return space_of(path, &f, &t) == 0 ? f : -1; /* unknown: callers go ahead instead of refusing */
}

#define UPDATE_MARGIN (256LL << 20) /* what the PS4 writes besides the pkg itself */

long long fs_update_short(long long pkg, int copies, long long free_b)
{
    if (pkg <= 0 || free_b < 0) return 0;
    long long need = pkg * copies + UPDATE_MARGIN;
    return need > free_b ? need - free_b : 0;
}

long long fs_space_json_free(const char *json)
{
    const char *p = json ? strstr(json, "\"path\":\"/data\"") : NULL;
    const char *end = p ? strchr(p, '}') : NULL, *f = p ? strstr(p, "\"free\":") : NULL;
    const char *t = p ? strstr(p, "\"total\":") : NULL;
    if (!end || !f || !t || f > end || t > end) return -1;
    if (strtoll(t + 8, NULL, 10) <= 0) return -1; /* written as 0 of 0 when the size could not be read */
    long long v = strtoll(f + 7, NULL, 10);
    return v < 0 ? -1 : v;
}

long long fs_test_free(const char *dir, const char *name)
{
    char fp[FS_PATH_MAX], b[32] = "";
    snprintf(fp, sizeof(fp), "%s/%s", dir, name);
    FILE *f = fopen(fp, "rb");
    if (!f) return -1;
    size_t n = fread(b, 1, sizeof(b) - 1, f);
    fclose(f);
    b[n] = 0;
    return b[0] >= '0' && b[0] <= '9' ? strtoll(b, NULL, 10) << 20 : -1;
}

/* The console's screen asks for this twice a second, so it only reads two numbers; fs_refresh_space (called every few seconds
 * from the download scheduler, never from the screen's thread) is what asks the console. */
static long long g_main_free, g_main_total;

void fs_main_space(long long *freeb, long long *total)
{
    *freeb = __atomic_load_n(&g_main_free, __ATOMIC_RELAXED);
    *total = __atomic_load_n(&g_main_total, __ATOMIC_RELAXED);
}

void fs_refresh_space(void)
{
    long long f = 0, t = 0, t0 = now_ms();
    ensure_roots();
    for (int i = 0; i < g_nroots; i++) {
        long long fr, to;
        if (root_mounted(g_roots[i]) && space_of(g_roots[i], &fr, &to) == 0) {
            f = fr / (1 << 28) * (1 << 28); /* in steps of 256 MiB, so the screen is not redrawn for every few bytes */
            t = to;
            break;
        }
    }
    __atomic_store_n(&g_main_free, f, __ATOMIC_RELAXED);
    __atomic_store_n(&g_main_total, t, __ATOMIC_RELAXED);
    if (now_ms() - t0 > 1000) log_line("fs: reading the drive size took %lld ms", now_ms() - t0);
}

int fs_mounted_roots(char out[][FS_PATH_MAX], int max)
{
    ensure_roots();
    int n = 0;
    for (int i = 0; i < g_nroots && n < max; i++) {
        if (!root_mounted(g_roots[i])) continue;
        snprintf(out[n++], FS_PATH_MAX, "%s", g_roots[i]);
    }
    return n;
}

void fs_roots_json(jb_t *b)
{
    ensure_roots();
    jb_printf(b, "{\"roots\":[");
    int first = 1;
    for (int i = 0; i < g_nroots; i++) {
        long long fr = 0, tot = 0;
        if (!root_mounted(g_roots[i])) continue;
        if (space_of(g_roots[i], &fr, &tot) != 0) fr = tot = 0; /* unknown: the page shows no numbers */
        /* The USB/ext mount points always exist on the console; an empty one (no pen drive / HDD) reports
         * a tiny stub size (512 KiB). Only /data is always a real drive -- show a removable one only when
         * media is actually in it, so the picker/panel aren't cluttered with 9 empty slots. */
        if (strcmp(g_roots[i], "/data") != 0 && tot < (64LL << 20)) continue;
        jb_printf(b, "%s{\"path\":", first ? "" : ",");
        jb_str(b, g_roots[i]);
        jb_printf(b, ",\"free\":%lld,\"total\":%lld}", fr, tot);
        first = 0;
    }
    jb_printf(b, "]}");
}

typedef struct {
    char name[256];
    int dir;
    long long size, mtime;
} entry_t;

static int entry_cmp(const void *a, const void *b)
{
    const entry_t *x = a, *y = b;
    if (x->dir != y->dir) return y->dir - x->dir;
    return strcasecmp(x->name, y->name);
}

int fs_list_json(const char *path, jb_t *b, char *err, size_t errn)
{
    char dir[FS_PATH_MAX];
    if (!fs_resolve(path, dir, sizeof(dir))) {
        snprintf(err, errn, "folder outside the allowed drives");
        return 0;
    }
    DIR *d = opendir(dir);
    if (!d) {
        snprintf(err, errn, "cannot open the folder (%s)", strerror(errno));
        return 0;
    }
    int cap = 256, n = 0;
    entry_t *list = malloc(sizeof(*list) * (size_t)cap);
    struct dirent *e;
    while (list && (e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char full[FS_PATH_MAX * 2];
        struct stat st;
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        if (stat(full, &st) != 0) continue;
        if (n == cap) {
            entry_t *nl = realloc(list, sizeof(*list) * (size_t)cap * 2);
            if (!nl) break;
            list = nl;
            cap *= 2;
        }
        snprintf(list[n].name, sizeof(list[n].name), "%s", e->d_name);
        list[n].dir = S_ISDIR(st.st_mode);
        list[n].size = 0;
        if (!list[n].dir) {
            char full[PATH_MAX];
            snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
            long long sz = file_size_of(full);
            list[n].size = sz >= 0 ? sz : (long long)st.st_size;
        }
        list[n].mtime = (long long)st.st_mtime;
        n++;
    }
    closedir(d);
    if (list) qsort(list, (size_t)n, sizeof(*list), entry_cmp);
    jb_printf(b, "{\"path\":");
    jb_str(b, dir);
    jb_printf(b, ",\"root\":%s,\"entries\":[", fs_is_root(dir) ? "true" : "false");
    for (int i = 0; i < n; i++) {
        jb_printf(b, "%s{\"name\":", i ? "," : "");
        jb_str(b, list[i].name);
        jb_printf(b, ",\"dir\":%s,\"size\":%lld,\"mtime\":%lld}", list[i].dir ? "true" : "false", list[i].size,
                  list[i].mtime);
    }
    jb_printf(b, "]}");
    free(list);
    return 1;
}

int fs_mkdir(const char *path, char *err, size_t errn)
{
    char target[FS_PATH_MAX];
    if (!fs_resolve_new(path, target, sizeof(target))) {
        snprintf(err, errn, "invalid name or folder outside the allowed drives");
        return 0;
    }
    if (mkdir(target, 0777) != 0) {
        snprintf(err, errn, "%s", errno == EEXIST ? "a file or folder with that name exists" : strerror(errno));
        return 0;
    }
    log_line("fs: folder %s created", target);
    return 1;
}

static int busy(const char *resolved)
{
    return g_busy && g_busy(resolved);
}

int fs_rename(const char *path, const char *name, char *err, size_t errn)
{
    char src[FS_PATH_MAX], dst[FS_PATH_MAX * 2];
    struct stat st;
    if (!fs_resolve(path, src, sizeof(src)) || fs_is_root(src)) {
        snprintf(err, errn, "this item cannot be renamed");
        return 0;
    }
    if (!fs_name_ok(name)) {
        snprintf(err, errn, "invalid name");
        return 0;
    }
    if (busy(src)) {
        snprintf(err, errn, "a download or an installation is using it");
        return 0;
    }
    snprintf(dst, sizeof(dst), "%.*s/%s", (int)(strrchr(src, '/') - src), src, name);
    if (lstat(dst, &st) == 0) {
        snprintf(err, errn, "a file or folder with that name exists");
        return 0;
    }
    if (rename(src, dst) != 0) {
        snprintf(err, errn, "%s", strerror(errno));
        return 0;
    }
    fs_tell_changed(src, dst);
    log_line("fs: renamed %s to %s", src, name);
    return 1;
}

/* ---------------------------------------------------------------- jobs */

enum { JOB_COPY, JOB_MOVE, JOB_DELETE, JOB_EXTRACT };
enum { JS_RUNNING, JS_DONE, JS_FAILED, JS_CANCELLED };

static struct {
    pthread_mutex_t lock;
    int present, state, op;
    char paths[JOB_MAX][FS_PATH_MAX];
    int n;
    char to[FS_PATH_MAX];
    long long total, done;     /* bytes for copy and move, items for delete */
    char current[256];
    char error[192], code[24];
    int (*fn)(void);
    volatile int cancel;
    char created[JOB_MAX][FS_PATH_MAX * 2];  /* what a copy made, removed if it is cancelled */
    int ncreated;
    pthread_t thread;
    int has_thread;
    ratewin_t win; /* bytes done over the last minute */
    long long ended; /* now_ms() when the last job finished */
    long long tag;   /* the number a passive app gave a relayed job, so its page knows the result is its own; 0 otherwise */
} g_job = { .lock = PTHREAD_MUTEX_INITIALIZER };

static void job_set_current(const char *path)
{
    const char *base = strrchr(path, '/');
    pthread_mutex_lock(&g_job.lock);
    snprintf(g_job.current, sizeof(g_job.current), "%s", base ? base + 1 : path);
    pthread_mutex_unlock(&g_job.lock);
}

static void job_add_done(long long k)
{
    pthread_mutex_lock(&g_job.lock);
    g_job.done += k;
    ratewin_add(&g_job.win, now_ms(), g_job.done, 60000);
    pthread_mutex_unlock(&g_job.lock);
}

/* Seconds until the job ends, or -1 when it cannot be told yet (call with the lock held) */
static long long job_eta_locked(void)
{
    if (g_job.state != JS_RUNNING || g_job.total <= 0 || g_job.done >= g_job.total) return -1;
    double rate = ratewin_rate(&g_job.win, now_ms(), g_job.done);
    return rate < 1 ? -1 : (long long)((double)(g_job.total - g_job.done) / rate + 0.5);
}

static void job_fail(const char *fmt, const char *a, const char *b)
{
    pthread_mutex_lock(&g_job.lock);
    if (!g_job.error[0]) snprintf(g_job.error, sizeof(g_job.error), fmt, a, b);
    pthread_mutex_unlock(&g_job.lock);
}

/* Bytes (or items, for delete) under path */
static long long measure(const char *path, int items)
{
    /* a folder is whatever opendir opens; the rest counts as a file */
    DIR *d = opendir(path);
    struct dirent *e;
    if (!d) {
        long long sz = items ? 1 : file_size_of(path);
        return items ? 1 : (sz >= 0 ? sz : 0);
    }
    long long sum = items ? 1 : 0;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char sub[FS_PATH_MAX * 2];
        snprintf(sub, sizeof(sub), "%s/%s", path, e->d_name);
        sum += measure(sub, items);
    }
    closedir(d);
    return sum;
}

/* Recursive delete. count adds each removed item to the job's progress. A file is tried with unlink first and
 * only what unlink refuses is opened as a folder: the console's lstat/stat have given wrong answers, so the
 * kind of an item is not taken from them. */
static int remove_tree(const char *path, int count)
{
    int ok = 1;
    if (count) job_set_current(path);
    if (unlink(path) == 0) {
        if (count) job_add_done(1);
        return 1;
    }
    int uerr = errno;
    if (uerr == ENOENT) return 1;
    DIR *d = opendir(path);
    struct dirent *e;
    if (!d) {
        job_fail("cannot remove %s (%s)", path, strerror(uerr));
        return 0;
    }
    while ((e = readdir(d)) != NULL && (!count || !g_job.cancel)) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char sub[FS_PATH_MAX * 2];
        snprintf(sub, sizeof(sub), "%s/%s", path, e->d_name);
        ok &= remove_tree(sub, count);
    }
    closedir(d);
    if (count && g_job.cancel) return 0;
    if (rmdir(path) != 0) {
        job_fail("cannot remove %s (%s)", path, strerror(errno));
        return 0;
    }
    if (count) job_add_done(1);
    return ok;
}

/* ---------------------------------------------------------------- trash
 * With the trash on, deleting renames the item into <drive>/.ps4dm-trash/<seconds>-<name>, which costs no time and no space;
 * a week later the app removes it for real (or the user deletes the trash folder, which is never moved into itself). */
#define TRASH_DIR ".ps4dm-trash"
#define TRASH_DAYS 7
static int g_trash_on;

void fs_set_trash(int on)
{
    __atomic_store_n(&g_trash_on, on != 0, __ATOMIC_RELAXED);
}

static int trash_move(const char *src)
{
    const char *root = root_of(src);
    char tdir[FS_PATH_MAX * 2], dst[FS_PATH_MAX * 3];
    if (!root || !__atomic_load_n(&g_trash_on, __ATOMIC_RELAXED)) return 0;
    snprintf(tdir, sizeof(tdir), "%s/%s", root, TRASH_DIR);
    if (inside(src, tdir) || strstr(src, "/" TRASH_DIR) != NULL) return 0; /* already in a trash: delete for real */
    if (mkdir(tdir, 0777) != 0 && errno != EEXIST) return 0;
    const char *base = strrchr(src, '/');
    snprintf(dst, sizeof(dst), "%s/%lld-%s", tdir, (long long)time(NULL), base ? base + 1 : src);
    if (rename(src, dst) != 0) return 0;
    log_line("fs: %s moved to the trash", src);
    return 1;
}

static void *purge_main(void *arg)
{
    (void)arg;
    time_t now = time(NULL);
    if (now < 1735689600) return NULL; /* clock not set */
    for (int i = 0; i < g_nroots; i++) {
        char tdir[FS_PATH_MAX * 2];
        if (!root_mounted(g_roots[i])) continue;
        snprintf(tdir, sizeof(tdir), "%s/%s", g_roots[i], TRASH_DIR);
        DIR *d = opendir(tdir);
        if (!d) continue;
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            long long when = atoll(e->d_name);
            char sub[FS_PATH_MAX * 3];
            if (when <= 0 || now - when < (time_t)TRASH_DAYS * 86400) continue;
            snprintf(sub, sizeof(sub), "%s/%s", tdir, e->d_name);
            if (remove_tree(sub, 0)) log_line("fs: trash: %s removed (older than %d days)", sub, TRASH_DAYS);
        }
        closedir(d);
    }
    return NULL;
}

void fs_trash_purge(void)
{
    static pthread_t th;
    ensure_roots();
    if (thread_start(&th, purge_main, NULL, "trash")) pthread_detach(th);
}

static int copy_file(const char *src, const char *dst, char *buf)
{
    int in = open(src, O_RDONLY), out = -1, ok = 0;
    struct stat st;
    if (in < 0 || fstat(in, &st) != 0) {
        job_fail("cannot read %s (%s)", src, strerror(errno));
        if (in >= 0) close(in);
        return 0;
    }
    out = open(dst, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (out < 0) {
        job_fail("cannot write %s (%s)", dst, strerror(errno));
        close(in);
        return 0;
    }
    job_set_current(src);
    for (;;) {
        if (g_job.cancel) break;
        ssize_t r = read(in, buf, COPY_BUF);
        if (r < 0) {
            job_fail("cannot read %s (%s)", src, strerror(errno));
            break;
        }
        if (r == 0) {
            ok = 1;
            break;
        }
        ssize_t w = 0;
        while (w < r) {
            ssize_t k = write(out, buf + w, (size_t)(r - w));
            if (k <= 0) break;
            w += k;
        }
        if (w < r) {
            job_fail("cannot write %s (%s)", dst, errno == ENOSPC ? "drive full" : strerror(errno));
            break;
        }
        job_add_done(r);
    }
    close(in);
    if (close(out) != 0) ok = 0;
    return ok;
}

static int copy_tree(const char *src, const char *dst, char *buf)
{
    DIR *d = opendir(src);
    struct dirent *e;
    if (!d) return copy_file(src, dst, buf); /* not a folder: a file */
    if (mkdir(dst, 0777) != 0) {
        job_fail("cannot create %s (%s)", dst, strerror(errno));
        closedir(d);
        return 0;
    }
    int ok = 1;
    while (d && ok && !g_job.cancel && (e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char s[FS_PATH_MAX * 2], t[FS_PATH_MAX * 2];
        snprintf(s, sizeof(s), "%s/%s", src, e->d_name);
        snprintf(t, sizeof(t), "%s/%s", dst, e->d_name);
        ok = copy_tree(s, t, buf);
    }
    if (d) closedir(d);
    return ok && !g_job.cancel;
}

/* A free name for base in dir: "name", then "name (1).ext", "name (2).ext"... */
static void free_target(const char *dir, const char *base, char *out, size_t n)
{
    struct stat st;
    snprintf(out, n, "%s/%s", dir, base);
    if (lstat(out, &st) != 0) return;
    const char *dot = strrchr(base, '.');
    size_t stem = dot && dot != base ? (size_t)(dot - base) : strlen(base);
    for (int i = 1; i < 10000; i++) {
        snprintf(out, n, "%s/%.*s (%d)%s", dir, (int)stem, base, i, base + stem);
        if (lstat(out, &st) != 0) return;
    }
}

static void *job_main(void *arg)
{
    (void)arg;
    char *buf = g_job.op == JOB_DELETE ? NULL : big_alloc(COPY_BUF);
    int ok = 1;
    if (g_job.op == JOB_EXTRACT) ok = g_job.fn();
    if (g_job.op != JOB_DELETE && !buf) {
        job_fail("out of memory%s%s", "", "");
        ok = 0;
    }
    for (int i = 0; ok && g_job.op != JOB_EXTRACT && i < g_job.n && !g_job.cancel; i++) {
        const char *src = g_job.paths[i];
        if (g_job.op == JOB_DELETE) {
            job_set_current(src);
            if (trash_move(src)) {
                job_add_done(1);
                fs_tell_changed(src, NULL);
                continue;
            }
            ok = remove_tree(src, 1);
            if (ok) fs_tell_changed(src, NULL);
            continue;
        }
        const char *base = strrchr(src, '/') + 1;
        char dst[FS_PATH_MAX * 2];
        free_target(g_job.to, base, dst, sizeof(dst));
        if (g_job.op == JOB_MOVE) {
            /* rename works inside one drive and fails (EXDEV) between two: then it is copied and the original removed */
            job_set_current(src);
            if (rename(src, dst) == 0) {
                job_add_done(measure(dst, 0));
                fs_tell_changed(src, dst);
                continue;
            }
        }
        snprintf(g_job.created[g_job.ncreated++], sizeof(g_job.created[0]), "%s", dst);
        ok = copy_tree(src, dst, buf);
        if (ok && g_job.op == JOB_MOVE) {
            ok = remove_tree(src, 0);
            fs_tell_changed(src, dst);
            g_job.ncreated--;  /* the copy is now the only one: keep it */
        }
    }
    if (g_job.cancel && g_job.op != JOB_DELETE && g_job.op != JOB_EXTRACT)
        for (int i = 0; i < g_job.ncreated; i++) remove_tree(g_job.created[i], 0);
    big_free(buf);
    pthread_mutex_lock(&g_job.lock);
    g_job.ended = now_ms();
    g_job.state = g_job.cancel ? JS_CANCELLED : ok && !g_job.error[0] ? JS_DONE : JS_FAILED;
    g_job.current[0] = 0;
    pthread_mutex_unlock(&g_job.lock);
    static const char *names[] = { "copy", "move", "delete", "extraction" }, *states[] = { "", "done", "failed", "cancelled" };
    log_line("fs: %s of %d item(s) %s%s%s", names[g_job.op], g_job.n, states[g_job.state], g_job.error[0] ? ": " : "",
             g_job.error);
    return NULL;
}

/* Set just before a relayed copy/move/delete starts; the next job takes it (0 for the app's own jobs) */
static long long g_next_tag;

void fs_job_next_tag(long long tag)
{
    g_next_tag = tag;
}

static int job_start_inner(int op, const char *const *paths, int n, const char *to, char *err, size_t errn)
{
    char resolved[FS_PATH_MAX], dir[FS_PATH_MAX] = "";
    if (n <= 0 || n > JOB_MAX) {
        snprintf(err, errn, "nothing selected, or too many items");
        return 0;
    }
    pthread_mutex_lock(&g_job.lock);
    int running = g_job.present && g_job.state == JS_RUNNING;
    pthread_mutex_unlock(&g_job.lock);
    if (running) {
        snprintf(err, errn, "another file operation is running");
        return 0;
    }
    if (op != JOB_DELETE) {
        DIR *td = NULL;
        if (!fs_resolve(to, dir, sizeof(dir))) {
            snprintf(err, errn, "the target folder is outside the allowed drives");
            return 0;
        }
        if (!(td = opendir(dir))) {
            snprintf(err, errn, "cannot open the target folder %s (%s)", dir, strerror(errno));
            return 0;
        }
        closedir(td);
    }
    if (g_job.has_thread) {
        pthread_join(g_job.thread, NULL);
        g_job.has_thread = 0;
    }
    static char checked[JOB_MAX][FS_PATH_MAX];
    for (int i = 0; i < n; i++) {
        if (!fs_resolve(paths[i], resolved, sizeof(resolved))) {
            snprintf(err, errn, "an item is outside the allowed drives");
            return 0;
        }
        if (op != JOB_COPY && fs_is_root(resolved)) {
            snprintf(err, errn, "a drive itself cannot be moved or deleted");
            return 0;
        }
        if (op != JOB_COPY && busy(resolved)) {
            snprintf(err, errn, "a download or an installation is using %s", resolved);
            return 0;
        }
        if (op != JOB_DELETE && inside(dir, resolved)) {
            snprintf(err, errn, "a folder cannot go inside itself");
            return 0;
        }
        snprintf(checked[i], FS_PATH_MAX, "%s", resolved);
    }
    pthread_mutex_lock(&g_job.lock);
    g_job.present = 1;
    g_job.state = JS_RUNNING;
    g_job.win.n = 0;
    g_job.op = op;
    g_job.n = n;
    for (int i = 0; i < n; i++) memcpy(g_job.paths[i], checked[i], FS_PATH_MAX);
    snprintf(g_job.to, sizeof(g_job.to), "%s", dir);
    g_job.done = 0;
    g_job.total = 0;
    g_job.current[0] = g_job.error[0] = g_job.code[0] = 0;
    g_job.cancel = 0;
    g_job.ncreated = 0;
    g_job.tag = g_next_tag;
    pthread_mutex_unlock(&g_job.lock);
    long long total = 0;
    for (int i = 0; i < n; i++) total += measure(checked[i], op == JOB_DELETE);
    g_job.total = total;
    if (!thread_start(&g_job.thread, job_main, NULL, "file job")) {
        g_job.state = JS_FAILED;
        snprintf(err, errn, "could not start the job");
        return 0;
    }
    g_job.has_thread = 1;
    log_line("fs: %s of %d item(s)%s%s started", op == JOB_COPY ? "copy" : op == JOB_MOVE ? "move" : "delete", n,
             op == JOB_DELETE ? "" : " to ", op == JOB_DELETE ? "" : dir);
    return 1;
}

int fs_job_begin(const char *path, const char *to, char *err, size_t errn)
{
    pthread_mutex_lock(&g_job.lock);
    int running = g_job.present && g_job.state == JS_RUNNING;
    pthread_mutex_unlock(&g_job.lock);
    if (running) {
        snprintf(err, errn, "another file operation is running");
        return 0;
    }
    if (g_job.has_thread) pthread_join(g_job.thread, NULL);
    g_job.has_thread = 0;
    pthread_mutex_lock(&g_job.lock);
    g_job.present = 1;
    g_job.state = JS_RUNNING;
    g_job.win.n = 0;
    g_job.op = JOB_EXTRACT;
    g_job.n = 1;
    snprintf(g_job.paths[0], FS_PATH_MAX, "%s", path);
    snprintf(g_job.to, sizeof(g_job.to), "%s", to);
    g_job.done = g_job.total = 0;
    g_job.current[0] = g_job.error[0] = g_job.code[0] = 0;
    g_job.cancel = g_job.ncreated = 0;
    g_job.tag = g_next_tag; /* a relayed extraction carries the page's number too (0.16.22) */
    g_next_tag = 0;
    pthread_mutex_unlock(&g_job.lock);
    return 1;
}

int fs_job_launch(int (*fn)(void), char *err, size_t errn)
{
    g_job.fn = fn;
    if (!thread_start(&g_job.thread, job_main, NULL, "file job")) {
        g_job.state = JS_FAILED;
        snprintf(err, errn, "could not start the job");
        return 0;
    }
    g_job.has_thread = 1;
    return 1;
}

void fs_job_total(long long total)
{
    pthread_mutex_lock(&g_job.lock);
    g_job.total = total;
    pthread_mutex_unlock(&g_job.lock);
}

void fs_job_add(long long n)
{
    job_add_done(n);
}

void fs_job_current(const char *path)
{
    job_set_current(path);
}

int fs_job_cancelled(void)
{
    return g_job.cancel;
}

void fs_job_error(const char *code, const char *msg)
{
    pthread_mutex_lock(&g_job.lock);
    if (!g_job.error[0]) {
        snprintf(g_job.error, sizeof(g_job.error), "%s", msg);
        snprintf(g_job.code, sizeof(g_job.code), "%s", code);
    }
    pthread_mutex_unlock(&g_job.lock);
}

void fs_job_failure(char *code, size_t coden, char *msg, size_t msgn)
{
    pthread_mutex_lock(&g_job.lock);
    snprintf(code, coden, "%s", g_job.code);
    snprintf(msg, msgn, "%s", g_job.error);
    pthread_mutex_unlock(&g_job.lock);
}

int fs_job_running(void)
{
    pthread_mutex_lock(&g_job.lock);
    int running = g_job.present && g_job.state == JS_RUNNING;
    pthread_mutex_unlock(&g_job.lock);
    return running;
}

int fs_path_busy(const char *path)
{
    return busy(path);
}

/* 0.0.136: 1 when path is on a USB/external drive that is not connected. Its folder (/mnt/usb0) is always there: without a
 * drive it is empty and reports a tiny size (512 KiB). Both are asked for: a connected drive has been seen to answer
 * "0 bytes" (see free_for() in extract.c). Anything unknown counts as connected. */
int fs_drive_missing(const char *path)
{
    char root[FS_PATH_MAX];
#ifndef PS4DM_ORBIS
    const char *t = getenv("PS4DM_TEST_NO_DRIVE"); /* tests: this folder plays the drive that was taken out */
    if (t && *t && inside(path, t)) return 1;
#endif
    if (strncmp(path, "/mnt/usb", 8) && strncmp(path, "/mnt/ext", 8)) return 0;
    snprintf(root, sizeof(root), "%.*s", (int)(5 + strcspn(path + 5, "/")), path);
    long long fr, tot;
    if (space_of(root, &fr, &tot) != 0 || tot >= (64LL << 20)) return 0;
    DIR *d = opendir(root);
    if (!d) return 0;
    struct dirent *e;
    int empty = 1;
    while (empty && (e = readdir(d)) != NULL)
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) empty = 0;
    closedir(d);
    return empty;
}

/* What a drive's first sector says: 1 FAT32, 0 another one, -1 neither known */
int fs_boot_is_fat32(const unsigned char *b)
{
    if (b[510] != 0x55 || b[511] != 0xAA) return -1;
    if (!memcmp(b + 3, "EXFAT   ", 8) || !memcmp(b + 3, "NTFS    ", 8)) return 0;
    return !memcmp(b + 82, "FAT32   ", 8) ? 1 : -1;
}

int fs_is_fat32(const char *path)
{
#ifdef __PROSPERO__
    struct statfs sf;
    return statfs(path, &sf) == 0 && strstr(sf.f_fstypename, "msdos") != NULL;
#elif defined(PS4DM_ORBIS)
    /* 0.0.136: FreeBSD's struct again (see the top): type name at 280 (16 bytes), device at 296 (88). The name alone
     * may not tell FAT32 from exFAT, so the drive's first sector is read too (only read). Not known: 0, and the
     * write that passes 4 GB says it. */
    static unsigned char buf[4096] __attribute__((aligned(4096)));
    char type[17] = "", from[89] = "", dev[96];
    int fat = -1;
    if (strncmp(path, "/mnt/", 5)) return 0;
    pthread_mutex_lock(&g_space_lock);
    memset(buf, 0, sizeof(buf));
    if (statfs(path, buf) == 0) {
        memcpy(type, buf + 280, 16);
        memcpy(from, buf + 296, 88);
    }
    if (strstr(type, "msdos")) fat = 1;
    else if (from[0]) {
        snprintf(dev, sizeof(dev), "%s%s", from[0] == '/' ? "" : "/dev/", from);
        int fd = strncmp(dev, "/dev/", 5) ? -1 : open(dev, O_RDONLY);
        if (fd >= 0) {
            memset(buf, 0, sizeof(buf));
            if (read(fd, buf, sizeof(buf)) == (ssize_t)sizeof(buf)) fat = fs_boot_is_fat32(buf);
            close(fd);
        }
    }
    pthread_mutex_unlock(&g_space_lock);
    log_line("fs: %s is of type \"%s\" on \"%s\": %s", path, type, from, fat == 1 ? "FAT32" : fat == 0 ? "not FAT32" : "not known whether FAT32");
    return fat == 1;
#else
    const char *t = getenv("PS4DM_TEST_FAT32"); /* tests: this folder plays a FAT32 drive */
    return t && *t && inside(path, t);
#endif
}

void fs_free_name(const char *dir, const char *base, char *out, size_t n)
{
    free_target(dir, base, out, n);
}

void fs_remove_tree(const char *path)
{
    remove_tree(path, 0);
}

static int job_start(int op, const char *const *paths, int n, const char *to, char *err, size_t errn)
{
    int ok = job_start_inner(op, paths, n, to, err, errn);
    g_next_tag = 0;
    if (!ok) log_line("fs: %s refused: %s (target %s, first item %s)", op == JOB_COPY ? "copy" : op == JOB_MOVE ? "move" : "delete",
                      err[0] ? err : "?", to ? to : "-", n > 0 && paths[0] ? paths[0] : "-");
    return ok;
}

int fs_paste(int move, const char *const *paths, int n, const char *to, char *err, size_t errn)
{
    return job_start(move ? JOB_MOVE : JOB_COPY, paths, n, to, err, errn);
}

int fs_delete(const char *const *paths, int n, char *err, size_t errn)
{
    return job_start(JOB_DELETE, paths, n, NULL, err, errn);
}

int fs_job_recent(void)
{
    pthread_mutex_lock(&g_job.lock);
    int r = g_job.present && (g_job.state == JS_RUNNING || now_ms() - g_job.ended < 30000);
    pthread_mutex_unlock(&g_job.lock);
    return r;
}

long long fs_job_ended_at(void)
{
    pthread_mutex_lock(&g_job.lock);
    long long e = g_job.present && g_job.state != JS_RUNNING ? g_job.ended : 0;
    pthread_mutex_unlock(&g_job.lock);
    return e;
}

void fs_job_refused(const char *op, long long tag, const char *path, const char *error)
{
    pthread_mutex_lock(&g_job.lock);
    if (!(g_job.present && g_job.state == JS_RUNNING)) {
        g_job.present = 1;
        g_job.state = JS_FAILED;
        g_job.op = !strcmp(op, "copy") ? JOB_COPY : !strcmp(op, "move") ? JOB_MOVE : !strcmp(op, "extract") ? JOB_EXTRACT : JOB_DELETE;
        g_job.n = 1;
        snprintf(g_job.paths[0], FS_PATH_MAX, "%s", path ? path : "");
        g_job.to[0] = g_job.current[0] = g_job.code[0] = 0;
        g_job.done = g_job.total = 0;
        snprintf(g_job.error, sizeof(g_job.error), "%s", error && *error ? error : "the operation was refused");
        g_job.ended = now_ms();
        g_job.tag = tag;
    }
    pthread_mutex_unlock(&g_job.lock);
}

void fs_job_cancel(void)
{
    g_job.cancel = 1;
}

/* The job as a standalone JSON value: {...} or null (no "job": prefix). */
static void job_object_json(jb_t *b)
{
    static const char *ops[] = { "copy", "move", "delete", "extract" }, *states[] = { "running", "done", "failed", "cancelled" };
    pthread_mutex_lock(&g_job.lock);
    if (!g_job.present) {
        jb_printf(b, "null");
    } else {
        jb_printf(b, "{\"op\":\"%s\",\"state\":\"%s\",\"count\":%d,\"total\":%lld,\"done\":%lld,\"eta\":%lld,\"current\":",
                  ops[g_job.op], states[g_job.state], g_job.n, g_job.total, g_job.done, job_eta_locked());
        jb_str(b, g_job.current);
        jb_printf(b, ",\"to\":");
        jb_str(b, g_job.to);
        jb_printf(b, ",\"path\":");
        jb_str(b, g_job.n ? g_job.paths[0] : "");
        jb_printf(b, ",\"code\":\"%s\",\"id\":%lld,\"error\":", g_job.code, g_job.tag);
        jb_str(b, g_job.error);
        jb_printf(b, "}");
    }
    pthread_mutex_unlock(&g_job.lock);
}

void fs_job_json(jb_t *b)
{
    jb_printf(b, "\"job\":");
    job_object_json(b);
}

/* Daemon side (0.15.41): writes the current job object to `path` (atomic tmp+rename), so a passive app
 * can show the progress of a job the daemon is running -- e.g. an extraction handed over to it. Without
 * this the app's own job is empty when the daemon does the work, so its progress bar never appears. */
/* The daemon runs unsandboxed, so its statfs works where the app's is refused (EPERM). It writes the
 * drive sizes here for the passive app to read -- see daemon/README.md item 15. Same atomic tmp+rename. */
void fs_space_write_file(const char *path)
{
    jb_t b;
    jb_init(&b);
    fs_roots_json(&b); /* {"roots":[{path,free,total}]} -- space_of per mounted drive */
    char tmp[FS_PATH_MAX + 16];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (f) {
        if (!b.failed && b.buf && b.len) fwrite(b.buf, 1, b.len, f);
        else fputs("{\"roots\":[]}", f);
        fputc('\n', f);
        fclose(f);
        rename(tmp, path);
    }
    jb_free(&b);
}

void fs_job_write_file(const char *path)
{
    jb_t b;
    jb_init(&b);
    job_object_json(&b);
    char tmp[FS_PATH_MAX + 16];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (f) {
        if (!b.failed && b.buf && b.len) fwrite(b.buf, 1, b.len, f);
        else fputs("null", f);
        fputc('\n', f);
        fclose(f);
        rename(tmp, path);
    }
    jb_free(&b);
}

int fs_job_view(char *op, size_t opn, int *state, char *cur, size_t curn, long long *done, long long *total, long long *eta)
{
    static const char *ops[] = { "copy", "move", "delete", "extract" };
    pthread_mutex_lock(&g_job.lock);
    int present = g_job.present;
    if (present) {
        snprintf(op, opn, "%s", ops[g_job.op]);
        *state = g_job.state;
        snprintf(cur, curn, "%s", g_job.current);
        *done = g_job.done;
        *total = g_job.total;
        *eta = job_eta_locked();
    }
    pthread_mutex_unlock(&g_job.lock);
    return present;
}

void fs_stop(void)
{
    g_job.cancel = 1;
    if (g_job.has_thread) {
        pthread_join(g_job.thread, NULL);
        g_job.has_thread = 0;
    }
}
