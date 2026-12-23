#include "auto.h"
#include "dl.h"
#include "extract.h"
#include "fs.h"
#include "json.h"
#include "log.h"
#include "pkg.h"
#include "ui_text.h"

#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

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

/* ---------------------------------------------------------------- the smart order (pure, tested) */

int auto_ver_cmp(const char *a, const char *b)
{
    while (*a || *b) {
        while (*a && !isdigit((unsigned char)*a)) a++;
        while (*b && !isdigit((unsigned char)*b)) b++;
        if (!*a || !*b) return *a ? 1 : *b ? -1 : 0;
        long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

int auto_queue_place(const auto_qkey_t *q, int n, const auto_qkey_t *k)
{
    if (!k->tid[0]) return n;
    for (int i = 0; i < n; i++) {
        if (strcmp(q[i].tid, k->tid)) continue;
        if (q[i].rank > k->rank) return i;
        if (q[i].rank == k->rank && k->rank == 1 && auto_ver_cmp(q[i].ver, k->ver) > 0) return i;
    }
    return n;
}

int auto_qkey_of(const char *path, auto_qkey_t *k)
{
    char title[8], cat[16];
    long long size;
    memset(k, 0, sizeof(*k));
    k->rank = 3;
    if (!pkg_read_meta(path, title, sizeof(title), k->tid, sizeof(k->tid), k->ver, sizeof(k->ver), cat, sizeof(cat), &size)) return 0;
    k->rank = auto_category_rank(cat);
    return 1;
}

/* ---------------------------------------------------------------- the steps */

#define MAX_STEPS 32
#define SCAN_DEPTH 4
#define PW_MAX 256

enum { S_EXTRACT, S_EXTRACTING, S_INSTALL, S_NEEDPW };
#define NEEDPW_KEEP_S (6 * 3600)
#define STALLED_KEEP_S (6 * 3600) /* an update/DLC waits this long for its game's paused or failed download */ /* S_NEEDPW: how long its updates/DLCs wait for the user to extract it by hand */

typedef struct {
    int kind;
    int rank;                   /* S_INSTALL: auto_category_rank */
    int said;                   /* S_INSTALL: "waits for the game" was said (2: "...which is paused or failed") */
    long long stalled_since;    /* S_INSTALL: since when its game's download is paused or failed (time()), 0 not */
    char tid[16];               /* S_INSTALL: the game's title id */
    int del;                    /* S_EXTRACT: delete the archive after */
    long long since;            /* S_NEEDPW: when the extraction asked for a password (time()) */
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
/* 0.16.59: the games installed lately (their title ids): a failed download of one left in the list holds nothing */
#define GAMES_SEEN 16
static char g_games_seen[GAMES_SEEN][16];
static int g_games_next;

void auto_note_game_installed(const char *tid)
{
    if (!tid || !tid[0]) return;
    pthread_mutex_lock(&g_lock);
    int have = 0;
    for (int i = 0; i < GAMES_SEEN && !have; i++) have = !strcmp(g_games_seen[i], tid);
    if (!have) {
        snprintf(g_games_seen[g_games_next], sizeof(g_games_seen[0]), "%s", tid);
        g_games_next = (g_games_next + 1) % GAMES_SEEN;
    }
    pthread_mutex_unlock(&g_lock);
}

static int game_seen_locked(const char *tid)
{
    for (int i = 0; i < GAMES_SEEN; i++)
        if (g_games_seen[i][0] && !strcmp(g_games_seen[i], tid)) return 1;
    return 0;
}
static int (*g_pending)(const char *tid) = dl_pending_name;
static int (*g_pending_archive)(void) = dl_pending_auto_archive;

void auto_set_pending_check(int (*fn)(const char *tid))
{
    g_pending = fn;
}

void auto_set_pending_archive_check(int (*fn)(void))
{
    g_pending_archive = fn;
}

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

static char g_state_dir[FS_PATH_MAX];

void auto_set_state_dir(const char *dir)
{
    snprintf(g_state_dir, sizeof(g_state_dir), "%s", dir ? dir : "");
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
    snprintf(s->tid, sizeof(s->tid), "%s", tid);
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

/* The PKGs an extraction left in out. Straight into a folder that was there before (0.0.104), only the ones that came
 * out of the archive: at the root of a drive a scan would install every game on it. */
static void add_extracted_locked(const char *out, int *found)
{
    const char *in;
    if (extract_last_made_folder()) {
        scan_locked(out, SCAN_DEPTH, found);
        return;
    }
    for (int i = 0; (in = extract_last_pkg(i)) != NULL; i++) {
        char p[FS_PATH_MAX];
        if (auto_kind(in) != AUTO_PKG || snprintf(p, sizeof(p), "%s/%s", out, in) >= (int)sizeof(p)) continue;
        add_install_locked(p);
        (*found)++;
    }
}

/* The S_NEEDPW step of archive (any part of it, in the same folder), or -1. Called with g_lock held. */
static int needpw_of_locked(const char *archive)
{
    char key[256];
    auto_set_key(base_of(archive), key, sizeof(key));
    size_t dirlen = (size_t)(base_of(archive) - archive);
    for (int i = 0; i < g_n; i++)
        if (g_step[i].kind == S_NEEDPW && !strcmp(g_step[i].key, key) && !strncmp(g_step[i].path, archive, dirlen) &&
            !strchr(g_step[i].path + dirlen, '/'))
            return i;
    return -1;
}

/* 0.0.103: the archives that wait for their password, in <state>/needpw.json, for the app's page and TV (the PS4's
 * pop-up alone was missed): {"ts":..,"items":["/path/part1.rar",..]}. Rewritten only when the list changes. Called with
 * g_lock held. */
static void needpw_publish_locked(void)
{
    static char last[4096] = "\001"; /* the first call writes, so a list left by a daemon that stopped is cleared */
    if (!g_state_dir[0]) return;
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "[");
    int n = 0;
    for (int i = 0; i < g_n; i++)
        if (g_step[i].kind == S_NEEDPW) {
            if (n++) jb_printf(&b, ",");
            jb_str(&b, g_step[i].path);
        }
    jb_printf(&b, "]");
    if (!b.failed && b.buf && strcmp(b.buf, last) && strlen(b.buf) < sizeof(last)) {
        char tmp[FS_PATH_MAX + 32], fin[FS_PATH_MAX + 32];
        snprintf(tmp, sizeof(tmp), "%s/needpw.json.tmp", g_state_dir);
        snprintf(fin, sizeof(fin), "%s/needpw.json", g_state_dir);
        FILE *f = fopen(tmp, "w");
        if (f) {
            fprintf(f, "{\"ts\":%lld,\"items\":%s}\n", (long long)time(NULL), b.buf);
            if (fclose(f) == 0 && rename(tmp, fin) == 0) snprintf(last, sizeof(last), "%s", b.buf);
        }
    }
    jb_free(&b);
}

void auto_on_extracted(int ok, const char *archive, const char *out)
{
    pthread_mutex_lock(&g_lock);
    int at = -1;
    for (int i = 0; i < g_n && at < 0; i++)
        if (g_step[i].kind == S_EXTRACTING) at = i;
    if (at < 0) {
        /* an extraction the user started: ours only when it is an archive that waited for its password (0.16.59) -- then
         * its PKGs go on to be installed, and the updates/DLCs that waited for them after */
        int w = ok ? needpw_of_locked(archive) : -1;
        if (w >= 0) {
            drop_locked(w);
            int found = 0;
            add_extracted_locked(out, &found);
            log_line("auto: %s was extracted by hand with its password; %d PKG(s) found in it go on", base_of(archive), found);
        }
        pthread_mutex_unlock(&g_lock);
        return;
    }
    if (!ok) {
        char code[32] = "", msg[192] = "";
        fs_job_failure(code, sizeof(code), msg, sizeof(msg));
        if (!strcmp(code, "need_password") || !strcmp(code, "wrong_password")) {
            /* 0.16.59: it stays as "waits for its password": the updates/DLCs of its game wait for it, and an extraction
             * by hand in Files (with the password) goes on with its PKGs */
            g_step[at].kind = S_NEEDPW;
            g_step[at].since = (long long)time(NULL);
            log_line("auto: %s needs %s password -- it waits to be extracted by hand in Files (its updates/DLCs wait too)",
                     base_of(archive), code[0] == 'w' ? "the right" : "its");
            notify_ps5(ui_text(UI_NEED_PW), base_of(archive));
            pthread_mutex_unlock(&g_lock);
            return;
        }
        drop_locked(at);
        log_line("auto: the extraction of %s did not finish -- nothing installed", base_of(archive));
    } else {
        drop_locked(at);
        int found = 0;
        scan_locked(out, SCAN_DEPTH, &found);
        log_line("auto: %s extracted; %d PKG(s) found in it", base_of(archive), found);
        if (!found) notify_ps5("%s: no PKG inside to install", base_of(archive));
    }
    pthread_mutex_unlock(&g_lock);
}

/* Is word in text, any case? (strcasestr is not in every libc) */
static int has_word(const char *text, const char *word)
{
    size_t n = strlen(word);
    for (; n && *text; text++)
        if (!strncasecmp(text, word, n)) return 1;
    return 0;
}

/* Has name a title id in it (4 letters and 5 digits, like CUSA12345)? */
static int has_title_id(const char *name)
{
    for (const char *c = name; *c; c++) {
        int ok = 1;
        for (int j = 0; j < 9 && ok; j++) ok = c[j] && (j < 4 ? isalpha((unsigned char)c[j]) : isdigit((unsigned char)c[j]));
        if (ok) return 1;
    }
    return 0;
}

/* Is the game of the update/DLC step i still on its way: its own install step, any archive still to be extracted or still
 * downloading to be extracted (its content is not known before), or a download of it still going -- found by the name or,
 * for a renamed .pkg, by the title id in the head of the file. Called with g_lock held. */
static int base_on_the_way_locked(int i)
{
    const char *tid = g_step[i].tid;
    if (!tid[0]) return 0;
    for (int k = 0; k < g_n; k++) {
        if (k == i) continue;
        if (g_step[k].kind == S_INSTALL && g_step[k].rank == 0 && !strcmp(g_step[k].tid, tid)) return 1;
        /* 0.16.59: any archive still to be extracted, whatever its name (a renamed one can hold the game) */
        if (g_step[k].kind == S_EXTRACT || g_step[k].kind == S_EXTRACTING) return 1;
        /* 0.16.59: an archive waiting for its password holds the updates/DLCs of its own game -- or of any game when its
         * name has no title id (its content is not known) */
        if (g_step[k].kind == S_NEEDPW && (has_word(base_of(g_step[k].path), tid) || !has_title_id(base_of(g_step[k].path))))
            return 1;
    }
    if (g_pending_archive && g_pending_archive()) return 1;
    int p = g_pending ? g_pending(tid) : 0;
    if (p == 1) {
        g_step[i].stalled_since = 0;
        return 1;
    }
    /* 0.16.59: its game's download is paused or failed but still in the list: it waits for it to be resumed or retried,
     * up to STALLED_KEEP_S -- unless that game was installed meanwhile (from another link, by hand) */
    if (p == 2 && !game_seen_locked(tid)) {
        long long now = (long long)time(NULL);
        if (!g_step[i].stalled_since) g_step[i].stalled_since = now;
        if (now - g_step[i].stalled_since <= STALLED_KEEP_S) return 2;
        if (g_step[i].said != 3) {
            g_step[i].said = 3;
            log_line("auto: %s waited %d h for its game's paused or failed download -- it goes now", base_of(g_step[i].path),
                     STALLED_KEEP_S / 3600);
        }
    }
    return 0;
}

void auto_tick(void)
{
    pthread_mutex_lock(&g_lock);
    if (!g_n) {
        needpw_publish_locked(); /* an empty list, once */
        pthread_mutex_unlock(&g_lock);
        return;
    }
    /* 0.16.58: an update or DLC whose game is still on its way (its download, its archive or its install step waits) lets
     * the steps after it go first; it goes when its game is no longer on the way */
    /* 0.16.59: an archive that waits for its password is let go when it is gone (deleted) or after NEEDPW_KEEP_S */
    long long tnow = (long long)time(NULL);
    for (int i = 0; i < g_n; i++) {
        struct stat st;
        if (g_step[i].kind != S_NEEDPW) continue;
        /* 0.0.107: not while a file job runs. "Delete after" removes the archive just before that same extraction says it
         * is done: a tick in between took the step off, and the UFC 4 update came out but was never installed (23/12).
         * The job is over only after auto_on_extracted(), which waits for g_lock. */
        int gone = stat(g_step[i].path, &st) != 0 && !fs_job_running();
        if (gone || tnow - g_step[i].since > NEEDPW_KEEP_S) {
            log_line("auto: %s no longer waits for its password (%s)", base_of(g_step[i].path), gone ? "it is gone" : "too long");
            drop_locked(i--);
        }
    }
    needpw_publish_locked();
    int at = 0;
    int why = 0;
    while (at < g_n && (g_step[at].kind == S_NEEDPW ||
                        (g_step[at].kind == S_INSTALL && g_step[at].rank > 0 && (why = base_on_the_way_locked(at)) != 0))) {
        if (g_step[at].kind == S_NEEDPW) {
            at++;
            continue;
        }
        if (why == 2 && g_step[at].said != 2) {
            g_step[at].said = 2;
            log_line("auto: %s waits for its game (%s), whose download is paused or failed -- resume or retry it, or "
                     "remove it from the list to let this go (at most %d h)", base_of(g_step[at].path), g_step[at].tid,
                     STALLED_KEEP_S / 3600);
            notify_ps5(ui_text(UI_WAIT_GAME), base_of(g_step[at].path));
        } else if (why == 1 && g_step[at].said != 1) {
            g_step[at].said = 1;
            log_line("auto: %s waits for its game (%s), which is still on its way", base_of(g_step[at].path), g_step[at].tid);
        }
        at++;
    }
    if (at >= g_n) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    if (at > 0) { /* the ready one goes first */
        step_t t = g_step[at];
        memmove(&g_step[1], &g_step[0], (size_t)at * sizeof(step_t));
        g_step[0] = t;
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
    if (s->rank == 0 && s->tid[0] && !game_seen_locked(s->tid)) { /* g_lock is held: note it here */
        snprintf(g_games_seen[g_games_next], sizeof(g_games_seen[0]), "%s", s->tid);
        g_games_next = (g_games_next + 1) % GAMES_SEEN;
    }
    if (!b.failed) g_install(b.buf);
    jb_free(&b);
    drop_locked(0);
    pthread_mutex_unlock(&g_lock);
}

int auto_is_active(void)
{
    pthread_mutex_lock(&g_lock);
    int n = 0;
    for (int i = 0; i < g_n; i++) n += g_step[i].kind != S_NEEDPW;
    pthread_mutex_unlock(&g_lock);
    return n > 0;
}
