#include "auto.h"
#include "dl.h"
#include "extract.h"
#include "fs.h"
#include "json.h"
#include "log.h"
#include "pkg.h"

#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* ---------------------------------------------------------------- names (pure, tested) */

static int ends_ci(const char *s, size_t len, const char *end)
{
    size_t e = strlen(end);
    return len >= e && !strncasecmp(s + len - e, end, e);
}

/* Length of name without a trailing ".NNN" (all digits, 3 of them: 7z.001, zip.001) */
static size_t strip_number(const char *name, size_t len)
{
    if (len > 4 && name[len - 4] == '.' && isdigit((unsigned char)name[len - 3]) && isdigit((unsigned char)name[len - 2]) &&
        isdigit((unsigned char)name[len - 1]))
        return len - 4;
    return len;
}

int auto_kind(const char *name)
{
    static const char *const arc[] = {".zip", ".7z", ".rar", ".tar", ".tgz", ".txz", ".gz", ".xz", NULL};
    size_t len = strlen(name);
    if (ends_ci(name, len, ".pkg")) return AUTO_PKG;
    len = strip_number(name, len);
    for (int i = 0; arc[i]; i++)
        if (ends_ci(name, len, arc[i])) return AUTO_ARCHIVE;
    /* a split zip: name.z01, name.z02 ... (name.zip is the last part) */
    if (len > 4 && name[len - 4] == '.' && tolower((unsigned char)name[len - 3]) == 'z' && isdigit((unsigned char)name[len - 2]) &&
        isdigit((unsigned char)name[len - 1]))
        return AUTO_ARCHIVE;
    return AUTO_OTHER;
}

void auto_set_key(const char *name, char *out, size_t n)
{
    static const char *const ext[] = {".tar.gz", ".tar.xz", ".zip", ".7z", ".rar", ".tar", ".tgz", ".txz", ".gz", ".xz", NULL};
    size_t len = strip_number(name, strlen(name));
    if (len > 4 && name[len - 4] == '.' && tolower((unsigned char)name[len - 3]) == 'z' && isdigit((unsigned char)name[len - 2]) &&
        isdigit((unsigned char)name[len - 1]))
        len -= 4;
    for (int i = 0; ext[i]; i++)
        if (ends_ci(name, len, ext[i])) {
            len -= strlen(ext[i]);
            break;
        }
    /* name.part2 (RAR volumes) */
    size_t k = len;
    while (k > 0 && isdigit((unsigned char)name[k - 1])) k--;
    if (k < len && k >= 5 && !strncasecmp(name + k - 5, ".part", 5)) len = k - 5;
    snprintf(out, n, "%.*s", (int)len, name);
}

int auto_category_rank(const char *category)
{
    if (!strcmp(category, "gd")) return 0;
    if (!strcmp(category, "gp")) return 1;
    if (!strcmp(category, "ac")) return 2;
    return 3;
}

/* ---------------------------------------------------------------- the steps */

#define MAX_STEPS 32
#define SCAN_DEPTH 4
#define PW_MAX 256

enum { S_EXTRACT, S_EXTRACTING, S_INSTALL };

typedef struct {
    int kind;
    int rank;                   /* S_INSTALL: auto_category_rank */
    int del;                    /* S_EXTRACT: delete the archive after */
    char path[FS_PATH_MAX];     /* the archive (any part) or the package */
    char key[256];              /* S_EXTRACT*: which archive, so its parts start it once */
    char password[PW_MAX];      /* S_EXTRACT: kept in memory only, wiped when used */
} step_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static step_t g_step[MAX_STEPS];
static int g_n;
static int (*g_install)(const char *json);
static int (*g_busy)(void);
static char g_own[16];
static int g_said_wait;

static void wipe(char *s, size_t n)
{
    volatile char *v = s;
    for (size_t i = 0; i < n; i++) v[i] = 0;
}

static void drop_locked(int i)
{
    wipe(g_step[i].password, sizeof(g_step[i].password));
    memmove(&g_step[i], &g_step[i + 1], (size_t)(g_n - i - 1) * sizeof(step_t));
    g_n--;
    wipe(g_step[g_n].password, sizeof(g_step[g_n].password));
}

static step_t *push_locked(int kind)
{
    if (g_n >= MAX_STEPS) {
        log_line("auto: too many steps waiting -- one was dropped");
        return NULL;
    }
    step_t *s = &g_step[g_n++];
    memset(s, 0, sizeof(*s));
    s->kind = kind;
    return s;
}

void auto_init(int (*install)(const char *json), int (*busy)(void), const char *own_titleid)
{
    g_install = install;
    g_busy = busy;
    snprintf(g_own, sizeof(g_own), "%s", own_titleid ? own_titleid : "");
}

static const char *base_of(const char *path)
{
    const char *b = strrchr(path, '/');
    return b ? b + 1 : path;
}

/* An install step for path, in its place by category. Called with g_lock held. */
static void add_install_locked(const char *path)
{
    char title[256], tid[32], ver[32], cat[16];
    long long size;
    if (!pkg_read_meta(path, title, sizeof(title), tid, sizeof(tid), ver, sizeof(ver), cat, sizeof(cat), &size)) {
        log_line("auto: %s is not a valid PKG -- not installed", base_of(path));
        return;
    }
    if (g_own[0] && !strcmp(tid, g_own)) {
        log_line("auto: %s is this app itself (%s) -- not installed automatically", base_of(path), tid);
        notify_ps5("%s: install it with GoldHEN's Package Installer", title[0] ? title : base_of(path));
        return;
    }
    for (int i = 0; i < g_n; i++)
        if (g_step[i].kind == S_INSTALL && !strcmp(g_step[i].path, path)) return;
    step_t *s = push_locked(S_INSTALL);
    if (!s) return;
    snprintf(s->path, sizeof(s->path), "%s", path);
    s->rank = auto_category_rank(cat);
    /* keep the install steps in order of rank, after the ones of the same rank */
    int at = g_n - 1;
    while (at > 0 && g_step[at - 1].kind == S_INSTALL && g_step[at - 1].rank > s->rank) at--;
    if (at < g_n - 1) {
        step_t t = g_step[g_n - 1];
        memmove(&g_step[at + 1], &g_step[at], (size_t)(g_n - 1 - at) * sizeof(step_t));
        g_step[at] = t;
    }
    log_line("auto: %s (%s, %s) waits to be installed", base_of(path), tid[0] ? tid : "?", cat[0] ? cat : "?");
}

void auto_on_download(const char *path, const char *password, int del_archive)
{
    int kind = auto_kind(base_of(path));
    pthread_mutex_lock(&g_lock);
    if (kind == AUTO_PKG) {
        add_install_locked(path);
    } else if (kind == AUTO_ARCHIVE) {
        char key[256];
        auto_set_key(base_of(path), key, sizeof(key));
        size_t dirlen = (size_t)(base_of(path) - path);
        int dup = 0;
        for (int i = 0; i < g_n && !dup; i++)
            dup = (g_step[i].kind == S_EXTRACT || g_step[i].kind == S_EXTRACTING) && !strcmp(g_step[i].key, key) &&
                  !strncmp(g_step[i].path, path, dirlen) && !strchr(g_step[i].path + dirlen, '/');
        step_t *s = dup ? NULL : push_locked(S_EXTRACT);
        if (s) {
            snprintf(s->path, sizeof(s->path), "%s", path);
            snprintf(s->key, sizeof(s->key), "%s", key);
            snprintf(s->password, sizeof(s->password), "%s", password ? password : "");
            s->del = del_archive;
            log_line("auto: %s will be extracted, then its PKGs installed", base_of(path));
        }
    } else {
        log_line("auto: %s is neither a PKG nor an archive -- nothing to do", base_of(path));
    }
    pthread_mutex_unlock(&g_lock);
}

/* The .pkg files under dir, a few folders deep */
static void scan_locked(const char *dir, int depth, int *found)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    if (!d) return;
    while ((e = readdir(d)) != NULL) {
        char p[FS_PATH_MAX];
        struct stat st;
        if (e->d_name[0] == '.') continue;
        if (snprintf(p, sizeof(p), "%s/%s", dir, e->d_name) >= (int)sizeof(p) || stat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth > 0) scan_locked(p, depth - 1, found);
        } else if (S_ISREG(st.st_mode) && auto_kind(e->d_name) == AUTO_PKG) {
            add_install_locked(p);
            (*found)++;
        }
    }
    closedir(d);
}

void auto_on_extracted(int ok, const char *archive, const char *out)
{
    pthread_mutex_lock(&g_lock);
    int at = -1;
    for (int i = 0; i < g_n && at < 0; i++)
        if (g_step[i].kind == S_EXTRACTING) at = i;
    if (at < 0) { /* an extraction the user started: not ours */
        pthread_mutex_unlock(&g_lock);
        return;
    }
    drop_locked(at);
    if (!ok) {
        log_line("auto: the extraction of %s did not finish -- nothing installed", base_of(archive));
    } else {
        int found = 0;
        scan_locked(out, SCAN_DEPTH, &found);
        log_line("auto: %s extracted; %d PKG(s) found in it", base_of(archive), found);
        if (!found) notify_ps5("%s: no PKG inside to install", base_of(archive));
    }
    pthread_mutex_unlock(&g_lock);
}

void auto_tick(void)
{
    pthread_mutex_lock(&g_lock);
    if (!g_n) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    step_t *s = &g_step[0];
    if (s->kind == S_EXTRACTING) { /* auto_on_extracted() takes it off */
        pthread_mutex_unlock(&g_lock);
        return;
    }
    if (s->kind == S_EXTRACT) {
        char dir[FS_PATH_MAX], err[192] = "";
        snprintf(dir, sizeof(dir), "%.*s", (int)(base_of(s->path) - s->path - 1), s->path);
        /* its other parts may still be downloading, and the job may be another's */
        if (dl_waiting_path(dir) || fs_job_running()) {
            if (!g_said_wait) log_line("auto: %s waits for the downloads in its folder and for the file job", base_of(s->path));
            g_said_wait = 1;
            pthread_mutex_unlock(&g_lock);
            return;
        }
        g_said_wait = 0;
        s->kind = S_EXTRACTING;
        int started = extract_start(s->path, dir, s->password, 1, s->del, err, sizeof(err));
        wipe(s->password, sizeof(s->password));
        if (!started) {
            log_line("auto: %s could not be extracted: %s", base_of(s->path), err);
            notify_ps5("%s: %s", base_of(s->path), err);
            drop_locked(0);
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }
    /* S_INSTALL: one at a time, after any install the user started */
    if (!g_install || (g_busy && g_busy())) {
        if (!g_install) {
            log_line("auto: this build cannot install -- %s left as it is", base_of(s->path));
            drop_locked(0);
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{\"cmd\":\"install\",\"path\":");
    jb_str(&b, s->path);
    jb_printf(&b, "}");
    log_line("auto: installing %s", base_of(s->path));
    if (!b.failed) g_install(b.buf);
    jb_free(&b);
    drop_locked(0);
    pthread_mutex_unlock(&g_lock);
}

int auto_is_active(void)
{
    pthread_mutex_lock(&g_lock);
    int n = g_n;
    pthread_mutex_unlock(&g_lock);
    return n > 0;
}
