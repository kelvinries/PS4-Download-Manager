#include "history.h"
#include "fs.h"
#include "log.h"
#include "util.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <time.h>

#define MAX_HIST  20
/* A file saved by an older build (MAX_HIST used to be 100) can still have up to this many records in
 * it; history_init() below reads all of them (so it can keep the newest MAX_HIST, not the oldest) but
 * never more than this many, to keep that one-time read bounded. */
#define MAX_HIST_ON_DISK 100
#define PATH_LEN  (FS_PATH_MAX + 300)
#define FILE_MAX  (1024 * 1024)

enum { H_DONE, H_DELETED, H_CANCELLED };
static const char *const k_state[] = { "done", "deleted", "cancelled" };

typedef struct {
    int id, state;
    char name[256];
    char path[PATH_LEN];
    long long size, time;
} hist_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static hist_t g_hist[MAX_HIST];  /* oldest first */
static int g_n;
static char g_file[FS_PATH_MAX + 32];

static int inside(const char *path, const char *dir)
{
    size_t n = strlen(dir);
    return strncmp(path, dir, n) == 0 && (path[n] == 0 || path[n] == '/');
}

/* live: newest first, with files that are no longer there as "missing" */
/* The app cannot see the USB/external drives (sandbox): a file there is "missing" only if its folder is visible */
static int parent_visible(const char *path)
{
    char dir[PATH_LEN];
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/');
    if (!slash || slash == dir) return 1;
    *slash = 0;
    struct stat st;
    return stat(dir, &st) == 0;
}

static void write_records(jb_t *b, int live)
{
    jb_printf(b, "{\"history\":[");
    for (int i = 0; i < g_n; i++) {
        const hist_t *h = &g_hist[live ? g_n - 1 - i : i];
        struct stat st;
        const char *state = k_state[h->state];
        if (live && h->state == H_DONE && stat(h->path, &st) != 0 && parent_visible(h->path)) state = "missing";
        jb_printf(b, "%s{\"id\":%d,\"name\":", i ? "," : "", h->id);
        jb_str(b, h->name);
        jb_printf(b, ",\"path\":");
        jb_str(b, h->path);
        jb_printf(b, ",\"size\":%lld,\"time\":%lld,\"state\":\"%s\"}", h->size, h->time, state);
    }
    jb_printf(b, "]}\n");
}

/* Fingerprint of history.json's content when it was last read or written here: the daemon writes it (it runs
 * the downloads, deletes and renames) and the app can too ("forget"); each re-reads it when the other changed it.
 * 0.16.27 compared mtime/size, but the console's stat() is not trusted and the app's copy stayed stale (0.16.30). */
static unsigned long long g_sig;
static int g_unreadable; /* the file is there but could not be read: never save over it */

static void save_locked(void)
{
    char tmp[FS_PATH_MAX + 40];
    jb_t b;
    if (g_unreadable) {
        log_line("history: not saved (the file on disk could not be read, so it is kept)");
        return;
    }
    jb_init(&b);
    write_records(&b, 0);
    snprintf(tmp, sizeof(tmp), "%s.tmp", g_file);
    FILE *f = b.failed ? NULL : fopen(tmp, "wb");
    int ok = f && fwrite(b.buf, 1, b.len, f) == b.len;
    if (f && fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, g_file) != 0) log_line("history: not saved");
    else g_sig = buf_sig(b.buf, b.len); /* our own write: no need to read it back */
    jb_free(&b);
}

static void load_locked(void)
{
    FILE *f = fopen(g_file, "rb");
    /* 0.16.50: a buffer the size of the file, not FILE_MAX every time (the daemon has ~10 MB in all), and a file that
     * is there but cannot be read is never written over: with no memory left (17/12, after a leak elsewhere) the
     * daemon read nothing, started from 0 records and saved that over the whole history. */
    long long fsz = f ? file_size_of(g_file) : 0;
    size_t want = fsz > 0 ? (size_t)(fsz < FILE_MAX - 1 ? fsz : FILE_MAX - 1) : 0;
    char *s = f && want ? calloc(1, want + 1) : NULL;
    size_t got = s ? fread(s, 1, want, f) : 0;
    g_unreadable = f && want && got == 0;
    if (g_unreadable) log_line("%s: %s is there but could not be read (memory?): it is not written over", "history", g_file);
    if (got > 0) {
        g_n = 0;
        g_sig = buf_sig(s, got);
        /* Read every record first (a file from before MAX_HIST shrank can have up to
         * MAX_HIST_ON_DISK, oldest first), so that when there are more than MAX_HIST the ones kept
         * below are the newest, not whichever happened to come first in the file. */
        static hist_t all[MAX_HIST_ON_DISK];
        int n_all = 0;
        const char *p = json_get(s, "history"), *item;
        char st[16];
        while (p && n_all < MAX_HIST_ON_DISK && (p = json_next(p, &item)) != NULL) {
            hist_t *h = &all[n_all++];
            memset(h, 0, sizeof(*h));
            h->id = (int)json_num(item, "id", 0);
            json_str(item, "name", h->name, sizeof(h->name));
            json_str(item, "path", h->path, sizeof(h->path));
            h->size = json_num(item, "size", -1);
            h->time = json_num(item, "time", 0);
            json_str(item, "state", st, sizeof(st));
            for (int k = 0; k < 3; k++)
                if (!strcmp(st, k_state[k])) h->state = k;
        }
        int skip = n_all > MAX_HIST ? n_all - MAX_HIST : 0;
        g_n = n_all - skip;
        memcpy(g_hist, all + skip, sizeof(hist_t) * (size_t)g_n);
    }
    free(s);
    if (f) fclose(f);
}

/* Re-reads history.json if someone else wrote it since; before every read or change of the records */
static void refresh_locked(void)
{
    if (!g_file[0]) return;
    unsigned long long now = file_sig(g_file, FILE_MAX - 1); /* what load_locked reads */
    if (!now || now == g_sig) return;
    int before = g_n;
    load_locked();
    static int told;
    if (told < 5) {
        told++;
        log_line("history: re-read %d record(s) (was %d), written by the other process", g_n, before);
    }
}

void history_init(const char *state_dir)
{
    pthread_mutex_lock(&g_lock);
    snprintf(g_file, sizeof(g_file), "%s/history.json", state_dir);
    g_n = 0;
    g_sig = 0;
    load_locked();
    log_line("history: %d record(s)", g_n);
    pthread_mutex_unlock(&g_lock);
}

void history_add(int id, const char *name, const char *path, long long size, int done)
{
    int known = 0;
    pthread_mutex_lock(&g_lock);
    refresh_locked();
    for (int i = 0; i < g_n; i++)
        if (g_hist[i].id == id) known = 1;
    if (!known) {
        /* A new file where an old one was: the old one is gone */
        for (int i = 0; done && i < g_n; i++)
            if (g_hist[i].state == H_DONE && !strcmp(g_hist[i].path, path)) g_hist[i].state = H_DELETED;
        if (g_n == MAX_HIST) {
            g_n--;
            memmove(g_hist, g_hist + 1, sizeof(g_hist[0]) * (size_t)g_n);
        }
        hist_t *h = &g_hist[g_n++];
        memset(h, 0, sizeof(*h));
        h->id = id;
        h->state = done ? H_DONE : H_CANCELLED;
        snprintf(h->name, sizeof(h->name), "%s", name);
        snprintf(h->path, sizeof(h->path), "%s", path);
        h->size = size;
        h->time = (long long)time(NULL);
        save_locked();
    }
    pthread_mutex_unlock(&g_lock);
}

void history_path_changed(const char *from, const char *to)
{
    int changed = 0;
    pthread_mutex_lock(&g_lock);
    refresh_locked();
    for (int i = 0; i < g_n; i++) {
        hist_t *h = &g_hist[i];
        char moved[PATH_LEN * 2];
        if (h->state != H_DONE || !inside(h->path, from)) continue;
        changed = 1;
        if (!to) {
            h->state = H_DELETED;
            continue;
        }
        snprintf(moved, sizeof(moved), "%s%s", to, h->path + strlen(from));
        if (strlen(moved) >= sizeof(h->path)) continue;
        memcpy(h->path, moved, strlen(moved) + 1);
        snprintf(h->name, sizeof(h->name), "%s", strrchr(h->path, '/') + 1);
    }
    if (changed) save_locked();
    pthread_mutex_unlock(&g_lock);
}

int history_remove(int id)
{
    int found = 0;
    pthread_mutex_lock(&g_lock);
    refresh_locked();
    for (int i = 0; i < g_n && !found; i++) {
        if (g_hist[i].id != id) continue;
        g_n--;
        memmove(&g_hist[i], &g_hist[i + 1], sizeof(g_hist[0]) * (size_t)(g_n - i));
        found = 1;
    }
    if (found) save_locked();
    pthread_mutex_unlock(&g_lock);
    return found;
}

int history_clear(void)
{
    pthread_mutex_lock(&g_lock);
    refresh_locked();
    int n = g_n;
    g_n = 0;
    if (n) save_locked();
    pthread_mutex_unlock(&g_lock);
    return n;
}

int history_has_file(const char *name, long long size)
{
    int found = 0;
    pthread_mutex_lock(&g_lock);
    refresh_locked();
    for (int i = 0; i < g_n && !found; i++)
        found = g_hist[i].size == size && !strcmp(g_hist[i].name, name);
    pthread_mutex_unlock(&g_lock);
    return found;
}

void history_json(jb_t *b)
{
    pthread_mutex_lock(&g_lock);
    refresh_locked(); /* a page request, never the TV thread; the file is a few KB */
    write_records(b, 1);
    pthread_mutex_unlock(&g_lock);
}
