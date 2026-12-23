/* Extracting an archive into a folder, as a file job (see fs.h). The unpacking is src/arcx.c and the formats
 * behind it; this file is the job around it: where the files go, the space check, the password, all or nothing at the target. */
#include "extract.h"

#include "exhistory.h"
#include "fs.h"
#include "json.h"
#include "log.h"
#include "ui_text.h"
#include "arcx.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define MARGIN     (256LL * 1024 * 1024)  /* kept free on the drive */
#define CHECK_EACH (256LL * 1024 * 1024)
#define OUT_MAX    (FS_PATH_MAX * 2)

static struct {
    char path[FS_PATH_MAX], to[FS_PATH_MAX], password[256];
    int subfolder, delete_after;
} g_req;

static char g_pkg[EXHIST_PKGS][EXHIST_NAME];  /* packages that came out, inside the folder */
static int g_npkg;
static int g_asks_password;  /* the page asks for it: not a failure to notify about */

static void wipe_password(void)
{
    volatile char *p = g_req.password;
    for (size_t i = 0; i < sizeof(g_req.password); i++) p[i] = 0;
}

/* Where an entry goes under root. Returns 0 for a name that tries to leave it or is too long, and -1 for
 * root itself. */
static int safe_path(const char *root, const char *name, char *out)
{
    size_t o = (size_t)snprintf(out, OUT_MAX, "%s", root);
    int parts = 0;
    while (*name) {
        size_t n = strcspn(name, "/\\");
        if (n > 0 && !(n == 1 && name[0] == '.')) {
            char comp[1024], clean[256];
            if (n >= sizeof(comp) || (n == 2 && name[0] == '.' && name[1] == '.')) return 0;
            memcpy(comp, name, n);
            comp[n] = 0;
            fs_clean_name(comp, clean, sizeof(clean));
            int k = snprintf(out + o, OUT_MAX - o, "/%s", clean);
            if (k < 0 || o + (size_t)k >= FS_PATH_MAX - 1) return 0;
            o += (size_t)k;
            parts++;
        }
        name += n;
        if (*name) name++;
    }
    return parts > 0 ? 1 : -1;
}

/* Creates the folders of path below root */
static int make_dirs(const char *root, const char *path, int last_too)
{
    char p[OUT_MAX];
    snprintf(p, sizeof(p), "%s", path);
    for (char *s = p + strlen(root) + 1; *s; s++)
        if (*s == '/') {
            *s = 0;
            if (mkdir(p, 0777) != 0 && errno != EEXIST) return 0;
            *s = '/';
        }
    return !last_too || mkdir(p, 0777) == 0 || errno == EEXIST;
}

static int write_all(int fd, const uint8_t *b, size_t n)
{
    while (n) {
        ssize_t w = write(fd, b, n);
        if (w <= 0) return 0;
        b += w;
        n -= (size_t)w;
    }
    return 1;
}

static int free_for(const char *dir, long long need)
{
    long long have = fs_free_bytes(dir);
    char msg[160];
#ifdef PS4DM_ORBIS
    /* On real hardware this console's statfs has been seen to answer "0 bytes free" for a drive that
     * actually has over 100 GB free (same path, same drive, moments after a first call on it failed
     * outright with EPERM -- see daemon/README.md, item 8) -- so a *tiny* reading (not a healthy-looking
     * one) is treated the same as "unknown" (have < 0) rather than trusted enough to block on. A real
     * out-of-space drive still gets caught for real, just later: write_all() in sink() reports ENOSPC
     * ("cannot write the file: drive full") the moment an actual write fails, which this was always meant
     * to be a faster warning in front of, not the only thing standing between a full drive and a mess. */
    if (have >= 0 && have < MARGIN) have = -1;
#endif
    if (have < 0 || have >= need + MARGIN) return 1;
    snprintf(msg, sizeof(msg), "not enough space: needs %.2f GB, %.2f GB free", (double)(need + MARGIN) / 1e9,
             (double)have / 1e9);
    fs_job_error("space", msg);
    return 0;
}

/* Extracting without a new folder: a folder at path's top may not have the name of something in the target.
 * Said when the folder's first entry comes, before it is unpacked. A loose file (0.0.104) is no reason to stop:
 * move_out() gives it a free name -- a 1 KB "nfo.txt" left from another archive threw 19 GB away at the very end.
 * last keeps the one looked at, as entries come in order. */
static int top_is_free(const char *tmp, const char *path, int dir, char *last)
{
    char top[256], there[OUT_MAX], msg[192];
    struct stat st;
    const char *p = path + strlen(tmp) + 1;
    if (!dir && !strchr(p, '/')) return 1;
    snprintf(top, sizeof(top), "%.*s", (int)strcspn(p, "/"), p);
    if (!strcmp(top, last)) return 1;
    strcpy(last, top);
    snprintf(there, sizeof(there), "%s/%s", g_req.to, top);
    if (lstat(there, &st) != 0) return 1;
    snprintf(msg, sizeof(msg), "%.160s", top);
    fs_job_error("exists", msg);
    return 0;
}

/* A package at the top that got another name on the way out: the history and auto.c look for the new one */
static void pkg_renamed(const char *was, const char *now)
{
    for (int i = 0; i < g_npkg; i++)
        if (!strcmp(g_pkg[i], was)) {
            snprintf(g_pkg[i], EXHIST_NAME, "%s", now);
            return;
        }
}

/* Moves what is in tmp to the target: all of it, or nothing. Nothing there is replaced: a file whose name is
 * taken becomes "name (1).ext", a folder whose name is taken stops it. */
static __attribute__((noinline)) int move_out(const char *tmp)
{
    char (*name)[256] = NULL, (*put)[256] = NULL, from[OUT_MAX], to[OUT_MAX];
    int n = 0, moved = 0, ok = 1;
    struct stat st;
    struct dirent *e;
    DIR *d = opendir(tmp);
    while (d && ok && (e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        void *p = (n & 63) ? name : realloc(name, sizeof(*name) * (size_t)(n + 64));
        ok = p != NULL;
        if (!ok) break;
        name = p;
        snprintf(name[n++], sizeof(*name), "%.255s", e->d_name);
        snprintf(from, sizeof(from), "%s/%s", tmp, e->d_name);
        snprintf(to, sizeof(to), "%s/%s", g_req.to, e->d_name);
        if (lstat(to, &st) == 0 && (lstat(from, &st) != 0 || !S_ISREG(st.st_mode))) {
            fs_job_error("exists", e->d_name);
            ok = 0;
        }
    }
    if (d) closedir(d);
    else ok = 0;
    if (ok && n && !(put = malloc(sizeof(*put) * (size_t)n))) ok = 0;
    for (; ok && moved < n; moved++) {
        snprintf(from, sizeof(from), "%s/%s", tmp, name[moved]);
        fs_free_name(g_req.to, name[moved], to, sizeof(to));
        const char *got = to + strlen(g_req.to) + 1;
        /* still taken after every number, or too long with one: rename() would replace, so stop */
        if (lstat(to, &st) == 0 || strlen(got) >= sizeof(*put) || rename(from, to) != 0) {
            ok = 0;
            break;
        }
        snprintf(put[moved], sizeof(*put), "%s", got);
    }
    while (!ok && moved-- > 0) {
        snprintf(from, sizeof(from), "%s/%s", tmp, name[moved]);
        snprintf(to, sizeof(to), "%s/%s", g_req.to, put[moved]);
        rename(to, from);
    }
    for (int i = 0; ok && i < n; i++)
        if (strcmp(name[i], put[i])) {
            log_line("extract: %s was already there: saved as %s", name[i], put[i]);
            pkg_renamed(name[i], put[i]);
        }
    free(name);
    free(put);
    if (!ok) fs_job_error("write", "the files were extracted but could not be moved into the folder");
    fs_remove_tree(tmp);
    return ok;
}

static void note_pkg(const char *inner)
{
    const char *dot = strrchr(inner, '.');
    if (!dot || (strcasecmp(dot, ".pkg") && strcasecmp(dot, ".fpkg"))) return;
    if (g_npkg < EXHIST_PKGS && strlen(inner) < EXHIST_NAME) snprintf(g_pkg[g_npkg++], EXHIST_NAME, "%s", inner);
}

/* One that only waits for its password is not an extraction that ended */
static void record(int ok, const char *out)
{
    char code[20], error[192];
    if (!ok && g_asks_password) return;
    fs_job_failure(code, sizeof(code), error, sizeof(error));
    exhist_t e = { g_req.path, out, ok ? "done" : fs_job_cancelled() ? "cancelled" : "failed", code, error, g_pkg, ok ? g_npkg : 0 };
    exhist_add(&e);
}

/* ---- one file out of the zip ---- */

typedef struct {
    int fd, write_failed;
    long long since_check;
    const char *dir;
} out_t;

static int sink(void *ctx, const uint8_t *data, size_t n)
{
    out_t *o = ctx;
    char msg[160];
    if (fs_job_cancelled()) return 0;
    if (!write_all(o->fd, data, n)) {
        snprintf(msg, sizeof(msg), "cannot write the file: %s",
                 errno == ENOSPC ? "drive full" : errno == EFBIG ? "too large for this drive" : strerror(errno));
        fs_job_error("write", msg);
        o->write_failed = 1;
        return 0;
    }
    fs_job_add((long long)n);
    o->since_check += (long long)n;
    if (o->since_check >= CHECK_EACH) {
        o->since_check = 0;
        if (!free_for(o->dir, 0)) {
            o->write_failed = 1;
            return 0;
        }
    }
    return 1;
}

/* A zipx failure as the job's error. Returns 0. */
static int fail_zip(int rc, const char *name, const char *detail, int had_pw)
{
    char msg[256];
    switch (rc) {
    case ZIPX_NEED_PASSWORD:
        g_asks_password = 1;
        fs_job_error("need_password", "password needed");
        break;
    case ZIPX_WRONG_PASSWORD:
        g_asks_password = 1;
        fs_job_error("wrong_password", "wrong password");
        break;
    case ZIPX_UNSUPPORTED:
        snprintf(msg, sizeof(msg), "%.200s", detail[0] ? detail : "this kind of zip is not supported");
        fs_job_error("unsupported", msg);
        break;
    case ZIPX_MISSING:
        snprintf(msg, sizeof(msg), "%.220s", detail[0] ? detail : "a part of the archive is missing");
        fs_job_error("missing", msg);
        break;
    case ZIPX_IO:
        fs_job_error("read", detail[0] ? detail : "the archive could not be read from the drive");
        break;
    case ZIPX_MEM:
        fs_job_error("memory", "out of memory");
        break;
    default:
        snprintf(msg, sizeof(msg), "%s: %.120s", name, detail[0] ? detail : (had_pw ? "wrong password, or damaged" : "damaged"));
        fs_job_error("damaged", msg);
    }
    return 0;
}

static __attribute__((noinline)) int run(arcx_t *z, const char *tmp)
{
    char path[OUT_MAX], top[256] = "", detail[160];
    int ok = 1, had_pw = g_req.password[0] != 0;
    static arcx_entry_t e;
    for (;;) {
        int code = ZIPX_BAD;
        detail[0] = 0;
        if (fs_job_cancelled()) break;
        int more = arcx_next(z, &e, &code, detail, sizeof(detail));
        if (more < 0) return fail_zip(code, "archive", detail, had_pw);
        if (more == 0) break;
        if (e.link) {
            log_line("extract: link left out");
            continue;
        }
        int where = safe_path(tmp, e.name, path);
        if (where == 0) {
            fs_job_error("unsafe", "the archive has a file name that is not allowed");
            return 0;
        }
        if (where < 0) continue;
        if (!g_req.subfolder && !top_is_free(tmp, path, e.dir, top)) return 0;
        if (e.dir) {
            if (!make_dirs(tmp, path, 1)) {
                fs_job_error("write", "cannot create a folder on the drive");
                return 0;
            }
            continue;
        }
        fs_job_current(path);
        int fd = make_dirs(tmp, path, 0) ? open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666) : -1;
        if (fd < 0) {
            char msg[160];
            snprintf(msg, sizeof(msg), "cannot create a file on the drive (%s)", strerror(errno));
            fs_job_error("write", msg);
            return 0;
        }
        /* g_req.to (not tmp): on real hardware tmp's own statfs can come back with a bogus "0 bytes free"
         * even though the drive has plenty of room (see daemon/README.md) -- g_req.to is the same drive and
         * already goes through free_for() once before any of this starts, so re-using it here keeps the
         * mid-write safety check consistent with that first, already-correct answer. */
        out_t o = { fd, 0, 0, g_req.to };
        detail[0] = 0;
        int rc = arcx_extract(z, sink, &o, detail, sizeof(detail));
        if (close(fd) != 0 && rc == ZIPX_OK && !o.write_failed) {
            fs_job_error("write", "cannot write the file");
            return 0;
        }
        if (rc == ZIPX_SINK) {
            if (!o.write_failed && !fs_job_cancelled()) fs_job_error("write", "the file could not be written");
            ok = 0;
        } else if (rc != ZIPX_OK) {
            ok = fail_zip(rc, e.name, detail, had_pw);
        } else {
            note_pkg(path + strlen(tmp) + 1);
        }
        if (!ok) break;
    }
    return ok && !fs_job_cancelled();
}

/* The folder an archive opens into: its name without .zip, .7z, .tar.gz, .zip.001, .z01 and the like */
static int ends_with(const char *s, const char *ext)
{
    size_t n = strlen(s), k = strlen(ext);
    return n > k && !strcasecmp(s + n - k, ext);
}

static void base_name(const char *path, char *out, size_t n)
{
    const char *s = strrchr(path, '/') + 1;
    char clean[256];
    fs_clean_name(s, clean, sizeof(clean));
    char *dot = strrchr(clean, '.');
    if (dot && dot != clean) {
        size_t dl = strlen(dot + 1);
        if (dl >= 3 && strspn(dot + 1, "0123456789") == dl) *dot = 0; /* name.zip.001, name.7z.001 */
        else if (dl >= 3 && strchr("zZrRsS", dot[1]) && strspn(dot + 2, "0123456789") == dl - 1) *dot = 0; /* name.z01, name.r00 */
    }
    static const char *known[] = { ".zip", ".7z", ".tgz", ".txz", ".tar", ".gz", ".xz", ".rar" };
    for (size_t i = 0; i < sizeof(known) / sizeof(*known); i++) {
        if (!ends_with(clean, known[i])) continue;
        clean[strlen(clean) - strlen(known[i])] = 0;
        if ((i == 5 || i == 6) && ends_with(clean, ".tar")) clean[strlen(clean) - 4] = 0;
        if (i == 7) { /* name.part1.rar */
            char *p = strrchr(clean, '.');
            if (p && !strncasecmp(p, ".part", 5) && p[5] && strspn(p + 5, "0123456789") == strlen(p + 5)) *p = 0;
        }
        break;
    }
    if (!clean[0]) snprintf(clean, sizeof(clean), "extracted");
    snprintf(out, n, "%s", clean);
}

static char g_final[OUT_MAX]; /* the folder the last extraction made (with a subfolder) */

static int job_body(void)
{
    char err[200], base[256], tmp[OUT_MAX], *final = g_final;
    int code, ok = 0;
    fs_job_current(g_req.path);
    g_asks_password = 0;
    g_npkg = 0;
    snprintf(final, sizeof(g_final), "%s", g_req.to);
    err[0] = 0;
    arcx_t *z = arcx_open(g_req.path, g_req.password, &code, err, sizeof(err));
    if (!z) {
        fail_zip(code, "archive", err, 0);
        if (!g_asks_password) notify_ps5(ui_text(UI_EXTRACT_FAILED), strrchr(g_req.path, '/') + 1);
        record(0, final);
        wipe_password();
        return 0;
    }
    /* Ask for the password before anything is written */
    if (arcx_encrypted(z) && !g_req.password[0]) {
        fail_zip(ZIPX_NEED_PASSWORD, "", "", 0);
        record(0, final);
        arcx_close(z);
        wipe_password();
        return 0;
    }
    long long need = arcx_unpacked(z), largest = arcx_largest(z);
    log_line("extract: %s, %d part(s), %lld bytes unpacked", strrchr(g_req.path, '/') + 1, arcx_parts(z), need);
    fs_job_total(need);
    base_name(g_req.path, base, sizeof(base));
    snprintf(tmp, sizeof(tmp), "%s/%s.extracting", g_req.to, base);
    for (int i = 0; i < arcx_parts(z); i++)
        if (fs_path_busy(arcx_part(z, i))) {
            fs_job_error("busy", "a part is still being downloaded");
            goto out;
        }
    if (!free_for(g_req.to, need)) goto out;
    if (largest >= 4294967295LL && fs_is_fat32(g_req.to)) {
        fs_job_error("space", "this drive is FAT32 and the archive has a file larger than 4 GB");
        goto out;
    }
    if (mkdir(tmp, 0777) != 0) {
        snprintf(err, sizeof(err), errno == EEXIST ? "%s.extracting is left from before: delete it first" : "cannot create a folder in the target (%s)",
                 errno == EEXIST ? base : strerror(errno));
        fs_job_error("write", err);
        goto out;
    }
    ok = run(z, tmp);
    if (ok && !g_req.subfolder) {
        ok = move_out(tmp);
        if (ok) log_line("extract: done");
    } else if (ok) {
        fs_free_name(g_req.to, base, final, sizeof(g_final));
        if (rename(tmp, final) != 0) {
            fs_job_error("write", "the files were extracted but the folder could not be renamed");
            ok = 0;
        } else {
            log_line("extract: done");
        }
    } else {
        fs_remove_tree(tmp);
    }
    for (int i = 0; ok && g_req.delete_after && i < arcx_parts(z); i++) {
        const char *part = arcx_part(z, i);
        if (unlink(part) == 0) fs_tell_changed(part, NULL);
        else log_line("extract: %s could not be deleted (%s)", part, strerror(errno));
    }
out:
    if (!fs_job_cancelled() && !g_asks_password)
        notify_ps5(ui_text(ok ? UI_EXTRACT_DONE : UI_EXTRACT_FAILED), strrchr(g_req.path, '/') + 1);
    record(ok, final);
    arcx_close(z);
    wipe_password();
    return ok;
}

int extract_last_made_folder(void)
{
    return g_req.subfolder;
}

const char *extract_last_pkg(int i)
{
    return i >= 0 && i < g_npkg ? g_pkg[i] : NULL;
}

static void (*g_done_hook)(int ok, const char *archive, const char *out);

void extract_set_done_hook(void (*fn)(int ok, const char *archive, const char *out))
{
    g_done_hook = fn;
}

static int job(void)
{
    int ok = job_body();
    if (g_done_hook) g_done_hook(ok, g_req.path, g_final);
    return ok;
}

int extract_start(const char *path, const char *to, const char *password, int subfolder, int delete_after, char *err,
                  size_t errn)
{
    char p[FS_PATH_MAX], d[FS_PATH_MAX];
    struct stat st;
    if (!fs_resolve(path, p, sizeof(p)) || stat(p, &st) != 0 || !S_ISREG(st.st_mode)) {
        snprintf(err, errn, "the archive was not found in the allowed drives");
        return 0;
    }
    if (!fs_resolve(to, d, sizeof(d)) || stat(d, &st) != 0 || !S_ISDIR(st.st_mode)) {
        snprintf(err, errn, "the target folder is outside the allowed drives");
        return 0;
    }
    if (!fs_job_begin(p, d, err, errn)) return 0;
    snprintf(g_req.path, sizeof(g_req.path), "%s", p);
    snprintf(g_req.to, sizeof(g_req.to), "%s", d);
    snprintf(g_req.password, sizeof(g_req.password), "%s", password ? password : "");
    g_req.subfolder = subfolder;
    g_req.delete_after = delete_after;
    return fs_job_launch(job, err, errn);
}

/* Stops at the first piece of data: by then the password was already checked */
static int probe_sink(void *ctx, const uint8_t *data, size_t n)
{
    (void)ctx;
    (void)data;
    (void)n;
    return 0;
}

/* With a password given: tries it on the first file in the archive, if that one is encrypted (the
 * usual case: everything is). RAR5 without encrypted headers, and zip, only tell a wrong password
 * once a file's data starts -- in the daemon that would fail with nobody to tell. Writes nothing.
 * Returns 1 when the password looks wrong. */
static int wrong_on_first(arcx_t *z)
{
    arcx_entry_t *e = malloc(sizeof(*e));
    char why[160];
    int code = ZIPX_BAD, wrong = 0;
    for (int i = 0; e && i < 16; i++) {
        if (arcx_next(z, e, &code, why, sizeof(why)) <= 0) {
            wrong = code == ZIPX_WRONG_PASSWORD;
            break;
        }
        if (e->dir || e->link) continue;
        if (e->encrypted) wrong = arcx_extract(z, probe_sink, NULL, why, sizeof(why)) == ZIPX_WRONG_PASSWORD;
        break;
    }
    free(e);
    return wrong;
}

int extract_check(const char *path, const char *to, const char *password, char *code, size_t coden, char *err,
                  size_t errn)
{
    char p[FS_PATH_MAX], d[FS_PATH_MAX], why[200] = "";
    struct stat st;
    int rc = ZIPX_BAD;
    snprintf(code, coden, "%s", "");
    if (!fs_resolve(path, p, sizeof(p)) || stat(p, &st) != 0 || !S_ISREG(st.st_mode)) {
        snprintf(err, errn, "the archive was not found in the allowed drives");
        return 0;
    }
    if (!fs_resolve(to, d, sizeof(d)) || stat(d, &st) != 0 || !S_ISDIR(st.st_mode)) {
        snprintf(err, errn, "the target folder is outside the allowed drives");
        return 0;
    }
    arcx_t *z = arcx_open(p, password, &rc, why, sizeof(why));
    if (!z) {
        if (rc == ZIPX_NEED_PASSWORD || rc == ZIPX_WRONG_PASSWORD) {
            snprintf(code, coden, "%s", rc == ZIPX_NEED_PASSWORD ? "need_password" : "wrong_password");
            snprintf(err, errn, "%s", rc == ZIPX_NEED_PASSWORD ? "password needed" : "wrong password");
        } else {
            snprintf(err, errn, "%s", why[0] ? why : "the archive could not be opened");
        }
        return 0;
    }
    int needs = arcx_encrypted(z) && !(password && password[0]);
    int wrong = !needs && arcx_encrypted(z) && wrong_on_first(z);
    arcx_close(z);
    if (needs || wrong) {
        snprintf(code, coden, "%s", needs ? "need_password" : "wrong_password");
        snprintf(err, errn, "%s", needs ? "password needed" : "wrong password");
        return 0;
    }
    return 1;
}

int extract_apply_json(const char *json)
{
    if (fs_job_running()) return 0;
    char path[FS_PATH_MAX] = "", to[FS_PATH_MAX] = "", err[200] = "";
    char pw[256] = "";
    json_str(json, "path", path, sizeof(path));
    json_str(json, "to", to, sizeof(to));
    json_str(json, "password", pw, sizeof(pw));
    long long tag = (long long)json_num(json, "tag", 0);
    fs_job_next_tag(tag); /* the job (and fsjob.json) carries the page's number: it waits for that one (0.16.22) */
    int ok = extract_start(path, to, pw, json_bool(json, "subfolder", 1), json_bool(json, "delete", 0), err, sizeof(err));
    volatile char *v = pw;
    for (size_t i = 0; i < sizeof(pw); i++) v[i] = 0;
    if (ok) log_line("extract: the daemon took over the extraction of %s into %s", path, to);
    else {
        log_line("extract: the daemon could not start the extraction of %s: %s", path, err[0] ? err : "unknown error");
        fs_job_next_tag(0);
        /* the page is waiting for this number: tell it why (before, it waited 2 minutes for nothing) */
        if (tag) fs_job_refused("extract", tag, path, err[0] ? err : "the extraction could not start");
    }
    return 1;
}
