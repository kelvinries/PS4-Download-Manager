#include "settings.h"
#include "fs.h"
#include "log.h"
#include "util.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#ifdef PS4DM_ORBIS
/* Some PS4 toolchains' <unistd.h> does not declare this (the console's libc has the symbol) */
extern int getentropy(void *buf, size_t buflen);
#endif

#define FAV_MAX 16

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_file[FS_PATH_MAX];
static char g_fav[FAV_MAX][FS_PATH_MAX];
static int g_nfav;
static long long g_limit;
static int g_parallel = 1;                    /* downloads at the same time, 1 to 3 */
static int g_sched_on, g_sched_from = 2, g_sched_to = 7; /* only start downloads between these hours (local) */
static int g_tz;                                /* minutes to add to UTC for the local hour (the page tells) */
static int g_trash = 0;                         /* deleting moves to a trash folder for a few days (off by default since 0.16.46) */
static int g_tb_fallback = 0; /* 0.16.58: off unless turned on ("tb_auto"): most people have no TorBox, and Kelvin asked */
static int g_conns = 32;                        /* 0.16.54: connections of a new download (1-64), the box above Download */                   /* a link that fails as a page, or crawls, goes to TorBox by itself */
static int g_verify;     /* refuse HTTPS sites whose certificate is not valid */
static int g_guard;      /* the page asks for the TV's code; off unless turned on (Kelvin, 01/01/2027: the address is enough) */
static char g_code[8], g_last_bad[16];
static int g_code_tries;
static char g_key[SETTINGS_KEY_MAX];  /* the TorBox key: saved, never sent to the page */

/* secret: the file, with the key; otherwise /api/state, which only says whether there is one */
static void body_locked(jb_t *b, int secret)
{
    jb_printf(b, "{\"limit\":%lld,\"favorites\":[", g_limit);
    for (int i = 0; i < g_nfav; i++) {
        if (i) jb_printf(b, ",");
        jb_str(b, g_fav[i]);
    }
    jb_printf(b, "]");
    jb_printf(b, ",\"guard\":%s,\"verify\":%s,\"verify_v\":2,\"trash_v\":2,\"guard_v\":2", g_guard ? "true" : "false", g_verify ? "true" : "false");
    jb_printf(b, ",\"parallel\":%d,\"sched_on\":%s,\"sched_from\":%d,\"sched_to\":%d,\"tz\":%d,\"trash\":%s,\"tb_auto\":%s,\"conns\":%d", g_parallel,
              g_sched_on ? "true" : "false", g_sched_from, g_sched_to, g_tz, g_trash ? "true" : "false", g_tb_fallback ? "true" : "false", g_conns);
    if (secret && g_key[0]) {
        jb_printf(b, ",\"torbox_key\":");
        jb_str(b, g_key);
    } else if (!secret) {
        jb_printf(b, ",\"torbox\":%s", g_key[0] ? "true" : "false");
    }
    jb_printf(b, "}");
}

/* Content of settings.json at the last read/write here. The page changes settings in the app, while the daemon
 * runs the downloads: until 0.16.30 the daemon read the file only when it started, so a new speed limit, number
 * of downloads at once, schedule, trash or TorBox key reached it only after a restart. */
static unsigned long long g_sig;
#define SETTINGS_FILE_MAX (FAV_MAX * FS_PATH_MAX + 256)

static void save_locked(void)
{
    jb_t b;
    char tmp[FS_PATH_MAX + 8];
    jb_init(&b);
    body_locked(&b, 1);
    snprintf(tmp, sizeof(tmp), "%s.tmp", g_file);
    FILE *f = b.failed ? NULL : fopen(tmp, "wb");
    int ok = f && fwrite(b.buf, 1, b.len, f) == b.len;
    if (f && fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, g_file) != 0) log_line("settings: not saved (%s)", strerror(errno));
    else g_sig = buf_sig(b.buf, b.len);
    jb_free(&b);
}

static void drop_locked(int i)
{
    g_nfav--;
    if (i < g_nfav) memmove(g_fav[i], g_fav[i + 1], (size_t)(g_nfav - i) * sizeof(g_fav[0]));
}

/* Takes whatever of parallel, sched_on, sched_from, sched_to, tz, trash the JSON has; out-of-range numbers are ignored */
static void apply_locked(const char *js)
{
    long long v;
    if (json_get(js, "parallel") && (v = json_num(js, "parallel", 1)) >= 1 && v <= 3) g_parallel = (int)v;
    if (json_get(js, "sched_on")) g_sched_on = json_bool(js, "sched_on", 0);
    if (json_get(js, "sched_from") && (v = json_num(js, "sched_from", 2)) >= 0 && v <= 23) g_sched_from = (int)v;
    if (json_get(js, "sched_to") && (v = json_num(js, "sched_to", 7)) >= 0 && v <= 23) g_sched_to = (int)v;
    if (json_get(js, "tz") && (v = json_num(js, "tz", 0)) >= -840 && v <= 840) g_tz = (int)v;
    if (json_get(js, "trash")) g_trash = json_bool(js, "trash", 0);
    /* 0.16.58: a new name, so the old "tb_fallback": true written by every saved settings file does not keep it on */
    if (json_get(js, "tb_auto")) g_tb_fallback = json_bool(js, "tb_auto", 0);
    if (json_get(js, "conns") && (v = json_num(js, "conns", 32)) >= 1) g_conns = v > 64 ? 64 : (int)v;
    fs_set_trash(g_trash);
}

/* (Re)reads settings.json over the defaults; the TV code and its tries are not in the file and stay */
static void load_locked(void)
{
    static char buf[SETTINGS_FILE_MAX];
    const char *p, *item;
    g_nfav = 0;
    g_limit = 0;
    g_key[0] = 0;
    g_guard = 0;
    g_verify = 1;
    g_parallel = 1;
    g_sched_on = 0;
    g_sched_from = 2;
    g_sched_to = 7;
    g_tz = 0;
    g_trash = 0;
    g_tb_fallback = 0;
    g_conns = 32;
    fs_set_trash(0);
#ifndef PS4DM_ORBIS
    if (getenv("PS4DM_NO_GUARD")) g_guard = 0; /* tests: the e2e scripts call the API without the code */
#endif
    FILE *f = fopen(g_file, "rb");
    if (f) {
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        buf[n] = 0;
        fclose(f);
        g_sig = n ? buf_sig(buf, n) : 0;
        g_limit = json_num(buf, "limit", 0);
        if (g_limit < 0) g_limit = 0;
        json_str(buf, "torbox_key", g_key, sizeof(g_key));
        /* Up to 0.16.7 the check was off by default and "verify":false was always saved: only a choice
         * saved with "verify_v":2 counts */
        g_verify = json_num(buf, "verify_v", 0) >= 2 ? json_bool(buf, "verify", 1) : 1;
        apply_locked(buf);
        /* Up to 0.16.45 the trash was on by default and "trash":true was saved for everyone: a deleted 40 GB game
         * kept its space for 7 days in a hidden folder. Only a choice saved with "trash_v":2 counts (0.16.46). */
        if (json_num(buf, "trash_v", 0) < 2) {
            g_trash = 0;
            fs_set_trash(0);
        }
        /* Up to 0.16.61 the code was asked for by default and "guard":true was saved for everyone: only a choice saved
         * with "guard_v":2 counts */
        if (json_num(buf, "guard_v", 0) >= 2 && !getenv("PS4DM_NO_GUARD")) g_guard = json_bool(buf, "guard", 0);
        for (p = json_get(buf, "favorites"); p && g_nfav < FAV_MAX && (p = json_next(p, &item)) != NULL;)
            if (json_str_at(item, g_fav[g_nfav], FS_PATH_MAX)) g_nfav++;
    }
}

void settings_init(const char *state_dir)
{
    pthread_mutex_lock(&g_lock);
    snprintf(g_file, sizeof(g_file), "%s/settings.json", state_dir);
    g_sig = 0;
    load_locked();
    pthread_mutex_unlock(&g_lock);
    log_line("settings: limit %lld bytes/s, %d favourite folder(s), TorBox key %s", g_limit, g_nfav, g_key[0] ? "saved" : "none");
}

int settings_refresh(void)
{
    if (!g_file[0]) return 0;
    unsigned long long now = file_sig(g_file, SETTINGS_FILE_MAX - 1);
    pthread_mutex_lock(&g_lock);
    int changed = now && now != g_sig;
    if (changed) load_locked();
    long long limit = g_limit;
    int parallel = g_parallel, sched = g_sched_on, key = g_key[0] != 0, conns = g_conns;
    pthread_mutex_unlock(&g_lock);
    if (changed)
        log_line("settings: re-read (changed by the other process): limit %lld bytes/s, %d at once, %d connection(s), schedule %s, TorBox key %s",
                 limit, parallel, conns, sched ? "on" : "off", key ? "saved" : "none");
    return changed;
}

long long settings_limit(void)
{
    return __atomic_load_n(&g_limit, __ATOMIC_RELAXED);
}

void settings_set_limit(long long bytes)
{
    pthread_mutex_lock(&g_lock);
    __atomic_store_n(&g_limit, bytes > 0 ? bytes : 0, __ATOMIC_RELAXED);
    save_locked();
    pthread_mutex_unlock(&g_lock);
    log_line("settings: limit %lld bytes/s", g_limit);
}

int settings_favorite(const char *path, int on, char *err, size_t errn)
{
    char dir[FS_PATH_MAX];
    struct stat st;
    if (!on) {
        /* A drive taken out must not keep its favourites there for ever: no path check here */
        snprintf(dir, sizeof(dir), "%s", path);
    } else if (!fs_resolve(path, dir, sizeof(dir)) || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
        snprintf(err, errn, "the folder is outside the allowed drives");
        return 0;
    }
    int at = -1, ok = 1;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < g_nfav; i++)
        if (!strcmp(g_fav[i], dir)) at = i;
    if (on && at < 0 && g_nfav == FAV_MAX) {
        snprintf(err, errn, "there are already %d favourites", FAV_MAX);
        ok = 0;
    } else if (on && at < 0) {
        snprintf(g_fav[g_nfav++], FS_PATH_MAX, "%s", dir);
        save_locked();
    } else if (!on && at >= 0) {
        drop_locked(at);
        save_locked();
    }
    pthread_mutex_unlock(&g_lock);
    return ok;
}

void settings_path_changed(const char *from, const char *to)
{
    size_t n = strlen(from);
    int changed = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = g_nfav - 1; i >= 0; i--) {
        char now[FS_PATH_MAX * 2];
        if (strncmp(g_fav[i], from, n) || (g_fav[i][n] != 0 && g_fav[i][n] != '/')) continue;
        changed = 1;
        if (to) snprintf(now, sizeof(now), "%s%s", to, g_fav[i] + n);
        if (!to || strlen(now) >= FS_PATH_MAX) drop_locked(i);
        else memcpy(g_fav[i], now, strlen(now) + 1);
    }
    if (changed) save_locked();
    pthread_mutex_unlock(&g_lock);
}

int settings_torbox_key(char *out, size_t n)
{
    pthread_mutex_lock(&g_lock);
    snprintf(out, n, "%s", g_key);
    pthread_mutex_unlock(&g_lock);
    return out[0] != 0;
}

void settings_set_torbox_key(const char *key)
{
    pthread_mutex_lock(&g_lock);
    snprintf(g_key, sizeof(g_key), "%s", key);
    save_locked();
    pthread_mutex_unlock(&g_lock);
    log_line("settings: TorBox key %s", key[0] ? "saved" : "removed");
}

void settings_json(jb_t *b)
{
    pthread_mutex_lock(&g_lock);
    jb_printf(b, "\"settings\":");
    body_locked(b, 0);
    pthread_mutex_unlock(&g_lock);
}

int settings_verify_certs(void)
{
    return __atomic_load_n(&g_verify, __ATOMIC_RELAXED);
}

void settings_set_verify_certs(int on)
{
    pthread_mutex_lock(&g_lock);
    __atomic_store_n(&g_verify, on != 0, __ATOMIC_RELAXED);
    save_locked();
    pthread_mutex_unlock(&g_lock);
    log_line("settings: HTTPS certificates are %s", on ? "checked, and a site with a bad one is refused" : "looked at, and the result only goes to the log");
}

int settings_guard_on(void)
{
    pthread_mutex_lock(&g_lock);
    int on = g_guard;
    pthread_mutex_unlock(&g_lock);
    return on;
}

void settings_set_guard(int on)
{
    pthread_mutex_lock(&g_lock);
    g_guard = on != 0;
    save_locked();
    pthread_mutex_unlock(&g_lock);
    log_line("settings: the page %s the TV's code", on ? "asks for" : "no longer asks for");
}

static void new_code_locked(void)
{
    unsigned r = 0;
    const char *fixed = getenv("PS4DM_TEST_PIN"); /* tests only: a fixed code */
    g_last_bad[0] = 0;
    g_code_tries = 0;
    if (fixed && strlen(fixed) == 4) {
        snprintf(g_code, sizeof(g_code), "%s", fixed);
        return;
    }
    if (getentropy(&r, sizeof(r)) != 0) { /* no kernel source: the clock and the process; enough with a 5-try limit */
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        r = (unsigned)ts.tv_nsec * 2654435761u ^ (unsigned)ts.tv_sec ^ (unsigned)getpid();
    }
    snprintf(g_code, sizeof(g_code), "%04u", r % 10000);
}

void settings_code(char *out, size_t n)
{
    pthread_mutex_lock(&g_lock);
    if (!g_code[0]) new_code_locked();
    snprintf(out, n, "%s", g_code);
    pthread_mutex_unlock(&g_lock);
}

int settings_code_ok(const char *given)
{
    pthread_mutex_lock(&g_lock);
    if (!g_code[0]) new_code_locked();
    int ok = !g_guard || (given && !strcmp(given, g_code));
    if (!ok && given && strncmp(given, g_last_bad, sizeof(g_last_bad)) != 0) {
        snprintf(g_last_bad, sizeof(g_last_bad), "%s", given);
        if (++g_code_tries >= 5) {
            new_code_locked();
            log_line("settings: 5 different wrong codes, the TV shows a new code");
        }
    }
    pthread_mutex_unlock(&g_lock);
    return ok;
}

void settings_apply(const char *js)
{
    pthread_mutex_lock(&g_lock);
    apply_locked(js);
    save_locked();
    pthread_mutex_unlock(&g_lock);
    log_line("settings: %d download(s) at a time, %d connection(s) per download, schedule %s (%02d-%02d h), trash %s, TorBox switch %s",
             g_parallel, g_conns, g_sched_on ? "on" : "off", g_sched_from, g_sched_to, g_trash ? "on" : "off", g_tb_fallback ? "on" : "off");
}

int settings_parallel(void)
{
    return __atomic_load_n(&g_parallel, __ATOMIC_RELAXED);
}

int settings_conns(void)
{
    return __atomic_load_n(&g_conns, __ATOMIC_RELAXED);
}

int settings_tb_fallback(void)
{
    return __atomic_load_n(&g_tb_fallback, __ATOMIC_RELAXED);
}

int settings_trash_on(void)
{
    return __atomic_load_n(&g_trash, __ATOMIC_RELAXED);
}

int settings_may_start(void)
{
    pthread_mutex_lock(&g_lock);
    int on = g_sched_on, from = g_sched_from, to = g_sched_to, tz = g_tz;
    pthread_mutex_unlock(&g_lock);
    time_t now = time(NULL);
    if (!on || now < 1735689600 /* 2025-01-01: the console's clock is not set */) return 1;
    int h = (int)(((now + (time_t)tz * 60) / 3600) % 24);
    if (h < 0) h += 24;
    if (from == to) return 1;
    return from < to ? (h >= from && h < to) : (h >= from || h < to);
}

void settings_export(jb_t *b)
{
    pthread_mutex_lock(&g_lock);
    body_locked(b, 0); /* the TorBox key is never in it */
    pthread_mutex_unlock(&g_lock);
}

int settings_import(const char *js)
{
    const char *p, *item;
    int n = 0;
    if (!json_get(js, "limit") && !json_get(js, "favorites") && !json_get(js, "parallel")) return -1;
    if (json_get(js, "limit")) settings_set_limit(json_num(js, "limit", 0));
    if (json_get(js, "verify")) settings_set_verify_certs(json_bool(js, "verify", 0));
    settings_apply(js);
    for (p = json_get(js, "favorites"); p && (p = json_next(p, &item)) != NULL;) {
        char path[FS_PATH_MAX], err[64];
        if (json_str_at(item, path, sizeof(path)) && settings_favorite(path, 1, err, sizeof(err))) n++;
    }
    return n;
}
