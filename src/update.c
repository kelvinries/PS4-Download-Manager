/* See update.h. The update notice: check GitHub's latest release, download the pkg, hand the install to the daemon. */
#include "update.h"
#include "fs.h"

#include "crypt.h"
#include "dl.h"
#include "http.h"
#include "log.h"
#include "ui_text.h"
#include "util.h"
#include "version.h"

#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef PSDM_UPDATE_REPO
#define PSDM_UPDATE_REPO ""
#endif
#ifndef PSDM_TITLE_ID
#define PSDM_TITLE_ID "BREW00084"
#endif

#define FIRST_CHECK_MS (5 * 1000)
#define RETRY_MS       (20 * 1000) /* the first look failed (the network may still be connecting): once more */
#define EVERY_MS       (6LL * 3600 * 1000)
#define ANSWER_MAX     (256 * 1024)

enum { U_OFF, U_IDLE, U_CHECKING, U_LATEST, U_NEWER, U_DOWNLOADING, U_READY, U_INSTALLING, U_ERROR, U_PREPARING };
static const char *const k_state[] = { "off", "idle", "checking", "latest", "newer", "downloading", "ready", "installing", "error", "preparing" };

static struct {
    pthread_mutex_t lock;
    pthread_t th;
    int started, stop, asked, exit_asked;
    char good[512];     /* the pkg whose SHA-256 matched since the app opened: "try again" does not read it again */
    int get;            /* the user said yes: the update's thread starts the download (0.16.63) */
    int state;
    char error[192];
    upd_release_t rel;
    char state_dir[256], pkg_dir[256];
    char pkg_path[512];
    int dl_id;          /* the download of the pkg; 0 none */
    long long dl_since; /* when it was queued (now_ms) */
    long long checked;  /* time(NULL) of the last check, 0 never */
    char notified[24];  /* the version a notification was given for (kept in update.json) */
} U = { .lock = PTHREAD_MUTEX_INITIALIZER };

/* ---------------- pure helpers ---------------- */

static void ver3(const char *s, long v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (!s) return;
    while (*s == 'v' || *s == 'V' || *s == ' ') s++;
    for (int i = 0; i < 3 && isdigit((unsigned char)*s); i++) {
        v[i] = strtol(s, (char **)&s, 10);
        if (*s == '.') s++;
        else break;
    }
}

int upd_version_cmp(const char *a, const char *b)
{
    long x[3], y[3];
    ver3(a, x);
    ver3(b, y);
    for (int i = 0; i < 3; i++)
        if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

static int ends_with(const char *s, const char *tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !strcasecmp(s + a - b, tail);
}

static int hex64(const char *s, char *out)
{
    for (int i = 0; i < 64; i++)
        if (!isxdigit((unsigned char)s[i])) return 0;
    if (isxdigit((unsigned char)s[64])) return 0;
    for (int i = 0; i < 64; i++) out[i] = (char)tolower((unsigned char)s[i]);
    out[64] = 0;
    return 1;
}

int upd_parse_sha_file(const char *text, char *out)
{
    if (!text) return 0;
    for (const char *p = text; *p; p++) {
        if (p != text && isxdigit((unsigned char)p[-1])) continue;
        if (hex64(p, out)) return 1;
    }
    return 0;
}

/* The language a "## " title starts: 'p', 'e', 't', '?' another flag, 0 no flag. Flags are two regional letters, each
 * F0 9F 87 A6 (A) .. BF (Z). */
static char flag_lang(const char *l, size_t len)
{
    if (len < 11 || strncmp(l, "## ", 3)) return 0;
    const unsigned char *f = (const unsigned char *)l + 3;
    if (memcmp(f, "\xF0\x9F\x87", 3) || memcmp(f + 4, "\xF0\x9F\x87", 3)) return 0;
    char a = (char)('A' + f[3] - 0xA6), b = (char)('A' + f[7] - 0xA6);
    if ((a == 'B' && b == 'R') || (a == 'P' && b == 'T')) return 'p';
    if ((a == 'U' && b == 'S') || (a == 'G' && b == 'B')) return 'e';
    if (a == 'T' && b == 'R') return 't';
    return '?';
}

/* The part in want ('p', 'e', 't'); returns 1 when there is one */
static int notes_part(const char *md, char want, char *out, size_t n)
{
    char cur = 'p';
    int titled = 0, flags = 0;
    size_t k = 0;
    out[0] = 0;
    for (const char *p = md; *p;) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) + 1 : strlen(p);
        char f = flag_lang(p, len);
        if (f) {
            flags = 1;
            cur = f;
            if (cur == want) titled = 1, k = 0; /* what came before was only the opening lines */
        } else if (cur == want && strncmp(p, "---", 3)) {
            if (!strncmp(p, "## ", 3)) titled = 1;
            if (k + len + 1 > n) len = n - 1 - k;
            memcpy(out + k, p, len);
            k += len;
            if (k + 1 >= n) break;
        }
        p = e ? e + 1 : p + strlen(p);
    }
    out[k] = 0;
    return flags && titled && k > 0;
}

void upd_notes_pick(const char *md, const char *lang, char *out, size_t n)
{
    if (!n) return;
    if (notes_part(md, lang[0], out, n) || notes_part(md, 'e', out, n)) return;
    snprintf(out, n, "%s", md);
}

static int parse_one(const char *json, upd_release_t *r, int test)
{
    memset(r, 0, sizeof(*r));
    if (!json) return 0;
    while (*json == ' ' || *json == '\n' || *json == '\r' || *json == '\t') json++;
    if (*json != '{') return 0;
    if (!json_str(json, "tag_name", r->tag, sizeof(r->tag)) || !r->tag[0]) return 0;
    const char *t = r->tag;
    if (test) { /* the testers' channel: only "teste-v0.0.33" pre-releases */
        if (strncmp(t, "teste-", 6)) return 0;
        t += 6;
    }
    while (*t == 'v' || *t == 'V') t++;
    snprintf(r->version, sizeof(r->version), "%s", t);
    if (!json_str(json, "body", r->notes, sizeof(r->notes))) r->notes[0] = 0;
    if (json_bool(json, "draft", 0) || json_bool(json, "prerelease", 0) != test) return 0;
    const char *arr = json_get(json, "assets"), *item;
    if (arr && *arr != '[') arr = NULL;
    for (const char *p = arr; p && (p = json_next(p, &item)) != NULL;) {
        char name[128] = "", url[1024] = "", digest[80] = "";
        json_str(item, "name", name, sizeof(name));
        json_str(item, "browser_download_url", url, sizeof(url));
        if (!name[0] || !url[0]) continue;
        if (ends_with(name, ".pkg") && !r->pkg_url[0]) {
            snprintf(r->pkg_name, sizeof(r->pkg_name), "%s", name);
            snprintf(r->pkg_url, sizeof(r->pkg_url), "%s", url);
            r->pkg_size = json_num(item, "size", 0);
            /* GitHub gives the asset's own SHA-256 ("digest":"sha256:...") since 2025 */
            if (json_str(item, "digest", digest, sizeof(digest)) && !strncmp(digest, "sha256:", 7)) hex64(digest + 7, r->sha);
        } else if (ends_with(name, ".sha256") && !r->sha_url[0]) {
            snprintf(r->sha_url, sizeof(r->sha_url), "%s", url);
        }
    }
    return r->pkg_url[0] != 0;
}

int upd_parse_release(const char *json, upd_release_t *r)
{
    return parse_one(json, r, 0);
}

/* 0.16.54: the test app (PS4DM Teste) reads the list of releases and takes the newest "teste-v..." pre-release
 * with a .pkg. GitHub lists the newest first. The real app never reads this: its "latest" skips pre-releases. */
int upd_parse_test_release(const char *json, upd_release_t *r)
{
    memset(r, 0, sizeof(*r));
    if (!json) return 0;
    while (*json == ' ' || *json == '\n' || *json == '\r' || *json == '\t') json++;
    if (*json != '[') return 0;
    const char *item;
    for (const char *p = json; (p = json_next(p, &item)) != NULL;)
        if (parse_one(item, r, 1)) return 1;
    memset(r, 0, sizeof(*r));
    return 0;
}

int upd_file_sha256(const char *path, char *hex65)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    sha256_t c;
    sha256_init(&c);
    unsigned char *buf = malloc(64 * 1024); /* its own: two threads may check a file at the same time */
    if (!buf) {
        fclose(f);
        return 0;
    }
    size_t n;
    while ((n = fread(buf, 1, 64 * 1024, f)) > 0) sha256_update(&c, buf, n);
    int bad = ferror(f);
    free(buf);
    fclose(f);
    if (bad) return 0;
    uint8_t d[32];
    sha256_final(&c, d);
    for (int i = 0; i < 32; i++) snprintf(hex65 + i * 2, 3, "%02x", d[i]);
    return 1;
}

/* ---------------- state ---------------- */

static const char *tr_msg(const char *en, const char *pt, const char *tr)
{
    const char *c = ui_lang_code();
    return c[0] == 'p' ? pt : c[0] == 't' ? tr : en;
}

static void save_locked(void)
{
    char fp[300], buf[128];
    snprintf(fp, sizeof(fp), "%s/update.json", U.state_dir);
    int n = snprintf(buf, sizeof(buf), "{\"notified\":\"%s\"}\n", U.notified);
    FILE *f = fopen(fp, "wb");
    if (!f) return;
    fwrite(buf, 1, (size_t)n, f);
    fclose(f);
}

static void load(void)
{
    char fp[300], buf[256] = "";
    snprintf(fp, sizeof(fp), "%s/update.json", U.state_dir);
    FILE *f = fopen(fp, "rb");
    if (!f) return;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    json_str(buf, "notified", U.notified, sizeof(U.notified));
}

/* update_source.txt is for tests only: a PC build, or a console build with another title id (the throwaway test app,
 * tools/build-ps4.sh with PS4DM_TEST=1). The real app on the console ignores it, so a file left behind by a test can
 * never point it somewhere else. */
static int test_source_allowed(void)
{
#if defined(PS4DM_ORBIS) || defined(__PROSPERO__)
    return strcmp(PSDM_TITLE_ID, "BREW00084") != 0;
#else
    return 1;
#endif
}

/* Where to look: update_source.txt (tests) or the repository set at build time. "" when none. A test source may also
 * be file:///data/... -- a JSON put on the console over FTP, whose pkg link is a file in /data/pkg (no download). */
static void source_url(char *out, size_t n)
{
    out[0] = 0;
    char fp[300];
    snprintf(fp, sizeof(fp), "%s/update_source.txt", U.state_dir);
    FILE *f = test_source_allowed() ? fopen(fp, "rb") : NULL;
    if (f) {
        if (fgets(out, (int)n, f)) out[strcspn(out, " \r\n\t")] = 0;
        fclose(f);
        if (!strncmp(out, "http://", 7) || !strncmp(out, "https://", 8) || !strncmp(out, "file:///", 8)) return;
        out[0] = 0;
    }
    if (!PSDM_UPDATE_REPO[0]) return;
#if defined(PS4DM_ORBIS) || defined(__PROSPERO__)
    if (test_source_allowed()) { /* the test app: the testers' pre-releases (0.16.54) */
        snprintf(out, n, "https://api.github.com/repos/%s/releases?per_page=15", PSDM_UPDATE_REPO);
        return;
    }
#endif
    snprintf(out, n, "https://api.github.com/repos/%s/releases/latest", PSDM_UPDATE_REPO);
}

static void set_error(const char *fmt, const char *arg)
{
    pthread_mutex_lock(&U.lock);
    U.state = U_ERROR;
    snprintf(U.error, sizeof(U.error), fmt, arg ? arg : "");
    pthread_mutex_unlock(&U.lock);
    log_line("update: %s", U.error);
}

/* Free bytes where the app is installed, -1 unknown. The app's own statfs is refused on the console: the daemon's space.json
 * says it there. */
static long long free_now(void)
{
    long long v = test_source_allowed() ? fs_test_free(U.state_dir, "teste-livre-app.txt") : -1;
    if (v >= 0) return v;
    v = fs_free_bytes(U.pkg_dir);
    if (v >= 0) return v;
    char fp[300], buf[4096];
    snprintf(fp, sizeof(fp), "%s/space.json", U.state_dir);
    FILE *f = fopen(fp, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    return fs_space_json_free(buf);
}

/* 1 when the update fits (or nobody knows); 0 with err, also shown on the TV's card and on the page */
static int space_for(long long pkg, int copies, char *err, size_t errn)
{
    long long have = free_now(), miss = fs_update_short(pkg, copies, have);
    log_line("update: space: %lld bytes free, %d more copies of %lld bytes: %s", have, copies, pkg,
             have < 0 ? "not known, going on" : miss ? "NOT enough" : "ok");
    if (!miss) return 1;
    char gb[24];
    snprintf(gb, sizeof(gb), "%.1f GB", (double)(miss + 99999999) / 1e9);
    set_error(tr_msg("not enough space to update: free up %s more on the PS4's internal storage",
                     "falta espaço para atualizar: libere mais %s no armazenamento interno do PS4",
                     "güncelleme için yeterli alan yok: PS4'ün dahili depolamasında %s daha yer açın"), gb);
    pthread_mutex_lock(&U.lock);
    snprintf(err, errn, "%s", U.error);
    pthread_mutex_unlock(&U.lock);
    return 0;
}

/* A small text file (the .sha256), following GitHub's redirects to its storage */
/* GET url into out, following up to 5 redirects: a renamed GitHub repository answers its old name's API address
 * with 301 and the new one (0.16.45). status gets the last answer's code; 0 when the request itself failed. */
static int fetch_follow(const char *url, char *out, size_t n, int *status, char *err, size_t errn)
{
    char cur[1024], loc[1024];
    snprintf(cur, sizeof(cur), "%s", url);
    for (int hop = 0; hop < 5; hop++) {
        *status = 0;
        loc[0] = 0;
        if (!http_call_ex(NULL, NULL, "GET", cur, 0, NULL, NULL, NULL, 0, out, n, status, loc, sizeof(loc), NULL, 0, err, errn))
            return 0;
        if (*status >= 300 && *status < 400 && loc[0]) {
            char next[1024];
            if (!http_url_resolve(cur, loc, next, sizeof(next))) {
                snprintf(err, errn, "bad redirect to %s", loc);
                return 0;
            }
            if (hop == 0) log_line("update: %s moved to %s", cur, next);
            snprintf(cur, sizeof(cur), "%s", next);
            continue;
        }
        return 1;
    }
    snprintf(err, errn, "too many redirects");
    return 0;
}

static int fetch_small(const char *url, char *out, size_t n)
{
    char err[192];
    int status = 0;
    return fetch_follow(url, out, n, &status, err, sizeof(err)) && status == 200;
}

static void check(void)
{
    char url[1024];
    source_url(url, sizeof(url));
    if (!url[0]) {
        pthread_mutex_lock(&U.lock);
        U.state = U_OFF;
        pthread_mutex_unlock(&U.lock);
        return;
    }
    pthread_mutex_lock(&U.lock);
    int busy = U.state == U_DOWNLOADING || U.state == U_READY || U.state == U_INSTALLING;
    if (!busy) U.state = U_CHECKING;
    pthread_mutex_unlock(&U.lock);
    if (busy) return;

    char *ans = malloc(ANSWER_MAX), err[192] = "";
    if (!ans) return;
    int status = 0;
    static upd_release_t r; /* only this thread checks; kept off its stack */
    int ok;
    if (!strncmp(url, "file:///", 8)) { /* a test source on the console (see source_url) */
        FILE *f = fopen(url + 7, "rb");
        size_t got = f ? fread(ans, 1, ANSWER_MAX - 1, f) : 0;
        if (f) fclose(f);
        ans[got] = 0;
        ok = f != NULL;
        status = 200;
        if (!ok) snprintf(err, sizeof(err), "cannot read %s", url + 7);
    } else {
        ok = fetch_follow(url, ans, ANSWER_MAX, &status, err, sizeof(err));
    }
    U.checked = (long long)time(NULL);
    if (!ok) {
        free(ans);
        set_error(tr_msg("could not look for an update: %s",
                         "não consegui procurar atualização: %s",
                         "güncelleme kontrol edilemedi: %s"), err);
        return;
    }
    if (status == 404) {
        free(ans);
        set_error(tr_msg("no version published yet%s",
                         "nenhuma versão publicada ainda%s",
                         "henüz yayınlanmış bir sürüm yok%s"), "");
        return;
    }
    int listed = strstr(url, "/releases?") != NULL; /* the test app's list (source_url) */
    if (status != 200 || !(listed ? upd_parse_test_release(ans, &r) : upd_parse_release(ans, &r))) {
        char st[16];
        snprintf(st, sizeof(st), "%d", status);
        free(ans);
        set_error(tr_msg("the releases answer was not understood (HTTP %s)",
                         "a resposta das versões não foi entendida (HTTP %s)",
                         "sürüm yanıtı anlaşılamadı (HTTP %s)"), st);
        return;
    }
    free(ans);
    if (!r.sha[0] && r.sha_url[0]) {
        char txt[512] = "";
        if (fetch_small(r.sha_url, txt, sizeof(txt))) upd_parse_sha_file(txt, r.sha);
    }
    int newer = upd_version_cmp(r.version, PSDM_VERSION) > 0;
    int notify = 0;
    pthread_mutex_lock(&U.lock);
    U.rel = r;
    U.error[0] = 0;
    U.state = newer ? U_NEWER : U_LATEST;
    if (newer && strcmp(U.notified, r.version)) {
        snprintf(U.notified, sizeof(U.notified), "%s", r.version);
        save_locked();
        notify = 1;
    }
    pthread_mutex_unlock(&U.lock);
    log_line("update: latest published %s (this is %s)%s, pkg %s, %lld bytes, sha256 %s", r.version, PSDM_VERSION,
             newer ? " -- newer" : "", r.pkg_name, r.pkg_size, r.sha[0] ? "known" : "NOT given");
    if (notify)
        notify_ps5(tr_msg("PS4DM %s is out. Open the app's page to update.",
                          "PS4DM %s disponível. Abra a página do app para atualizar.",
                          "PS4DM %s sürümü çıktı. Güncellemek için uygulama sayfasını açın."),
                   r.version);
}

/* While the pkg downloads: done (then its SHA-256 is checked), failed, or still going */
static void watch_download(void)
{
    pthread_mutex_lock(&U.lock);
    int id = U.dl_id;
    long long since = U.dl_since;
    long long size = U.rel.pkg_size;
    char path[512], sha[65];
    snprintf(path, sizeof(path), "%s", U.pkg_path);
    snprintf(sha, sizeof(sha), "%s", U.rel.sha);
    pthread_mutex_unlock(&U.lock);

    static dl_snap_t snap[64];
    int n = dl_snapshot(snap, 64), found = 0, failed = 0;
    for (int i = 0; i < n; i++)
        if (snap[i].id == id) {
            found = 1;
            failed = snap[i].failed;
        }
    if (failed) {
        set_error(tr_msg("the update's download failed: try again%s",
                         "o download da atualização falhou: tente de novo%s",
                         "güncelleme indirilemedi: tekrar deneyin%s"), "");
        return;
    }
    /* stat's st_size is wrong in the PS4 app (see pkg.c): until 0.16.47 the finished pkg never counted as
     * finished, the bar sat at 100 % with no Install button, and clearing the list gave "left the queue".
     * The size comes from the end of the open file. */
    long long have = file_size_of(path);
    if (have < 0 || (size > 0 && have != size)) {
        /* the daemon's queue file is written a moment after it takes the download from its inbox: right after
         * "Baixar" the download is not in the list yet, and that is not a failure (0.16.46, seen on 0.16.44) */
        if (!found && id > 0 && now_ms() - since > 20000)
            set_error(tr_msg("the update's download left the queue%s",
                             "o download da atualização sumiu da fila%s",
                             "güncelleme indirmesi sıradan çıktı%s"), "");
        return;
    }
    char got[65];
    /* reading 466 MB takes some 8 s on the console: the card says so, not "downloading, 100 %" */
    pthread_mutex_lock(&U.lock);
    U.state = U_PREPARING;
    pthread_mutex_unlock(&U.lock);
    if (!upd_file_sha256(path, got)) { /* still being written? next look */
        pthread_mutex_lock(&U.lock);
        U.state = U_DOWNLOADING;
        pthread_mutex_unlock(&U.lock);
        return;
    }
    if (sha[0] && strcmp(got, sha)) {
        unlink(path);
        set_error(tr_msg("the downloaded file does not match (other SHA-256): deleted, try again%s",
                         "o arquivo baixado não confere (SHA-256 diferente): apagado, tente de novo%s",
                         "indirilen dosya eşleşmiyor (farklı SHA-256): silindi, tekrar deneyin%s"), "");
        return;
    }
    pthread_mutex_lock(&U.lock);
    if (!sha[0]) snprintf(U.rel.sha, sizeof(U.rel.sha), "%s", got);
    U.state = U_READY;
    snprintf(U.good, sizeof(U.good), "%s", U.pkg_path);
    pthread_mutex_unlock(&U.lock);
    log_line("update: %s downloaded%s", path, sha[0] ? ", SHA-256 matches" : " (no SHA-256 published to compare)");
    notify_ps5(tr_msg("Update %s downloaded. Confirm on the page to install.",
                      "Atualização %s baixada. Confirme na página para instalar.",
                      "Güncelleme %s indirildi. Kurmak için sayfadan onaylayın."),
               U.rel.version);
}

static void start_download(void);

static void *thread_main(void *arg)
{
    (void)arg;
    log_thread_name("update");
    long long next = now_ms() + FIRST_CHECK_MS, last_watch = 0;
    int first = 1;
    while (!U.stop) {
        for (int i = 0; i < 10 && !U.stop && !__atomic_load_n(&U.get, __ATOMIC_RELAXED); i++) sleep_ms(50);
        long long now = now_ms();
        pthread_mutex_lock(&U.lock);
        int asked = U.asked, st = U.state, get = U.get;
        U.asked = U.get = 0;
        pthread_mutex_unlock(&U.lock);
        if (get) {
            start_download();
            continue;
        }
        if (st == U_DOWNLOADING) {
            if (now - last_watch >= 2000) {
                last_watch = now;
                watch_download();
            }
            continue;
        }
        if (asked || now >= next) {
            next = now + EVERY_MS;
            check();
            pthread_mutex_lock(&U.lock);
            if (first && U.state == U_ERROR) next = now_ms() + RETRY_MS;
            pthread_mutex_unlock(&U.lock);
            first = 0;
        }
    }
    return NULL;
}

void upd_init(const char *state_dir, const char *pkg_dir)
{
    snprintf(U.state_dir, sizeof(U.state_dir), "%s", state_dir);
    snprintf(U.pkg_dir, sizeof(U.pkg_dir), "%s", pkg_dir);
    load();
    char url[1024];
    source_url(url, sizeof(url));
    U.state = url[0] ? U_IDLE : U_OFF;
    if (!url[0]) {
        log_line("update: no place to look for updates was set in this build");
        return;
    }
    char where[300];
    http_url_for_log(url, where, sizeof(where));
    log_line("update: looking for new versions at %s", where);
    if (pthread_create(&U.th, NULL, thread_main, NULL) == 0) U.started = 1;
}

void upd_stop(void)
{
    if (!U.started) return;
    U.stop = 1;
    pthread_join(U.th, NULL);
    U.started = 0;
}

void upd_json(jb_t *b)
{
    pthread_mutex_lock(&U.lock);
    jb_printf(b, "\"update\":{\"state\":\"%s\",\"current\":\"%s\",\"latest\":", k_state[U.state], PSDM_VERSION);
    jb_str(b, U.rel.version);
    jb_printf(b, ",\"size\":%lld,\"sha\":%s,\"checked\":%lld,\"dl\":%d,\"notes\":", U.rel.pkg_size, U.rel.sha[0] ? "true" : "false",
              U.checked, U.dl_id);
    jb_str(b, U.rel.notes);
    jb_printf(b, ",\"error\":");
    jb_str(b, U.error);
    jb_printf(b, ",\"file\":");
    jb_str(b, U.pkg_path);
    jb_printf(b, "}");
    pthread_mutex_unlock(&U.lock);
}

int upd_screen_view(char *ver, size_t vn, char *err, size_t en, char *file, size_t fn)
{
    pthread_mutex_lock(&U.lock);
    int st = U.state, r = 0;
    int newer = U.rel.version[0] && upd_version_cmp(U.rel.version, PSDM_VERSION) > 0;
    if (st == U_NEWER) r = 1;
    else if (st == U_DOWNLOADING) r = 2;
    else if (st == U_READY) r = 3;
    else if (st == U_INSTALLING) r = 4;
    else if (st == U_ERROR && newer) r = 5;
    else if (st == U_PREPARING) r = 6;
    if (ver && vn) snprintf(ver, vn, "%s", U.rel.version);
    if (err && en) snprintf(err, en, "%s", U.error);
    if (file && fn) {
        const char *b = strrchr(U.pkg_path, '/');
        snprintf(file, fn, "%s", b ? b + 1 : U.pkg_path);
    }
    pthread_mutex_unlock(&U.lock);
    return r;
}

void upd_notes_view(char *out, size_t n)
{
    pthread_mutex_lock(&U.lock);
    upd_notes_pick(U.rel.notes, ui_lang_code(), out, n);
    pthread_mutex_unlock(&U.lock);
}

void upd_check_now(void)
{
    pthread_mutex_lock(&U.lock);
    U.asked = 1;
    if (U.state == U_ERROR) U.state = U_IDLE;
    pthread_mutex_unlock(&U.lock);
}

static void pkg_place(const upd_release_t *r, char *name, size_t nn, char *path, size_t pn);

static int download_rel(upd_release_t *r, char *err, size_t errn)
{
    pthread_mutex_lock(&U.lock);
    int st = U.state;
    *r = U.rel;
    pthread_mutex_unlock(&U.lock);
    if (st == U_DOWNLOADING || st == U_READY) return 1;
    if (!r->pkg_url[0] || upd_version_cmp(r->version, PSDM_VERSION) <= 0) {
        snprintf(err, errn, "%s", tr_msg("there is no new version to download",
                                         "não há versão nova para baixar",
                                         "indirilecek yeni bir sürüm yok"));
        return 0;
    }
    if (!strncmp(r->pkg_url, "file:///", 8)) { /* test source: the pkg is already on the console */
        const char *fpath = r->pkg_url + 7;
        char got[65];
        size_t dl = strlen(U.pkg_dir);
        if (!test_source_allowed() || strncmp(fpath, U.pkg_dir, dl) || fpath[dl] != '/' || strstr(fpath, "/../")) {
            snprintf(err, errn, "a file:// update must be in %s", U.pkg_dir);
            return 0;
        }
        if (!upd_file_sha256(fpath, got) || (r->sha[0] && strcmp(got, r->sha))) {
            snprintf(err, errn, "%s", tr_msg("the test file does not match or cannot be read",
                                             "o arquivo de teste não confere ou não pôde ser lido",
                                             "test dosyası eşleşmiyor veya okunamıyor"));
            return 0;
        }
        pthread_mutex_lock(&U.lock);
        snprintf(U.pkg_path, sizeof(U.pkg_path), "%s", fpath);
        if (!U.rel.sha[0]) snprintf(U.rel.sha, sizeof(U.rel.sha), "%s", got);
        U.state = U_READY;
    snprintf(U.good, sizeof(U.good), "%s", U.pkg_path);
        pthread_mutex_unlock(&U.lock);
        log_line("update: test file %s checked, ready to install", fpath);
        return 1;
    }
    mkdir(U.pkg_dir, 0777);
    char name[160], path[1100];
    pkg_place(r, name, sizeof(name), path, sizeof(path));
    struct stat st_;
    char got[65];
    if (stat(path, &st_) == 0 && r->sha[0] && upd_file_sha256(path, got) && !strcmp(got, r->sha)) {
        pthread_mutex_lock(&U.lock);
        snprintf(U.pkg_path, sizeof(U.pkg_path), "%s", path);
        U.state = U_READY;
    snprintf(U.good, sizeof(U.good), "%s", U.pkg_path);
        pthread_mutex_unlock(&U.lock);
        log_line("update: %s was already downloaded and matches", path);
        return 1;
    }
    unlink(path);
    if (!space_for(r->pkg_size, 2, err, errn)) return 0; /* a file of the right size that did not match is gone now */
    int id = dl_add(r->pkg_url, U.pkg_dir, name, 8, 0, NULL, err, errn);
    if (!id) return 0;
    if (id < 0) {
        int real = 0;
        if (dl_wait_add_answer(8000, &real, err, errn) == 0) return 0;
        if (real > 0) id = real;
    }
    pthread_mutex_lock(&U.lock);
    U.dl_id = id;
    U.dl_since = now_ms();
    snprintf(U.pkg_path, sizeof(U.pkg_path), "%s", path);
    U.state = U_DOWNLOADING;
    U.error[0] = 0;
    pthread_mutex_unlock(&U.lock);
    log_line("update: downloading %s to %s (download %d)", r->version, path, id);
    return 1;
}

/* In the update's thread: looks for the file already there (reads all of it) or asks the service for the download. Both take
 * seconds, and the TV's controller and the page waited for them with nothing new on the screen (Kelvin, 01/01/2027). */
static void start_download(void)
{
    char err[192] = "";
    upd_release_t *r = malloc(sizeof(*r)); /* its notes are too big for a thread's stack */
    if (!r) snprintf(err, sizeof(err), "no memory");
    int ok = r && download_rel(r, err, sizeof(err));
    free(r);
    if (ok) return;
    pthread_mutex_lock(&U.lock);
    int said = U.state == U_ERROR;
    pthread_mutex_unlock(&U.lock);
    if (!said) set_error("%s", err[0] ? err : "the download did not start");
}

/* Where the new pkg goes: a name of its own, so an older file of the same version never gets in the way. With U.lock held or
 * with a copy of the release. */
static void pkg_place(const upd_release_t *r, char *name, size_t nn, char *path, size_t pn)
{
    if (!strncmp(r->pkg_url, "file:///", 8)) { /* test source: already on the console */
        snprintf(name, nn, "%s", r->pkg_name);
        snprintf(path, pn, "%s", r->pkg_url + 7);
        return;
    }
    snprintf(name, nn, "PS4DM-%s-update-%.8s.pkg", r->version, r->sha[0] ? r->sha : "nosha000");
    snprintf(path, pn, "%s/%s", U.pkg_dir, name);
}

/* Answers at once: what can be said now (nothing new, no room) or "preparing", and the update's thread does the rest */
int upd_download(char *err, size_t errn)
{
    char name[160], path[1100];
    pthread_mutex_lock(&U.lock);
    int st = U.state, newer = U.rel.pkg_url[0] && upd_version_cmp(U.rel.version, PSDM_VERSION) > 0;
    long long size = U.rel.pkg_size;
    pkg_place(&U.rel, name, sizeof(name), path, sizeof(path));
    pthread_mutex_unlock(&U.lock);
    if (st == U_DOWNLOADING || st == U_READY || st == U_PREPARING || st == U_INSTALLING) return 1;
    if (!newer) {
        snprintf(err, errn, "%s", tr_msg("there is no new version to download",
                                         "não há versão nova para baixar",
                                         "indirilecek yeni bir sürüm yok"));
        return 0;
    }
    /* the file is already there: only the app itself still needs room */
    if (!space_for(size, size > 0 && file_size_of(path) == size ? 1 : 2, err, errn)) return 0;
    int there = size > 0 && file_size_of(path) == size;
    pthread_mutex_lock(&U.lock);
    U.error[0] = 0;
    if (there && !strcmp(U.good, path) && !strcmp(U.pkg_path, path)) {
        U.state = U_READY;
        pthread_mutex_unlock(&U.lock);
        return 1;
    }
    U.state = U_PREPARING;
    __atomic_store_n(&U.get, 1, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&U.lock);
    return 1;
}

int upd_install(char *err, size_t errn)
{
    pthread_mutex_lock(&U.lock);
    int st = U.state;
    char path[512], sha[65], ver[24];
    snprintf(path, sizeof(path), "%s", U.pkg_path);
    snprintf(sha, sizeof(sha), "%s", U.rel.sha);
    snprintf(ver, sizeof(ver), "%s", U.rel.version);
    long long size = U.rel.pkg_size;
    pthread_mutex_unlock(&U.lock);
    if (st != U_READY) {
        snprintf(err, errn, "%s", tr_msg("the update has not been downloaded yet",
                                         "a atualização ainda não foi baixada",
                                         "güncelleme henüz indirilmedi"));
        return 0;
    }
    if (!dl_is_passive()) {
        snprintf(err, errn, tr_msg("the daemon is not running: install %s with GoldHEN's Package Installer",
                                   "o daemon não está rodando: instale %s pelo Package Installer do GoldHEN",
                                   "arka plan servisi çalışmıyor: %s dosyasını GoldHEN Package Installer ile kurun"), path);
        return 0;
    }
    /* not read whole again here (8 s with nothing on the screen): it was checked when it got ready, and the service checks its
     * SHA-256 once more before the old version goes */
    long long have = file_size_of(path);
    if (have <= 0 || (size > 0 && have != size) || !sha[0]) {
        snprintf(err, errn, "%s", tr_msg("the update file changed or is gone: download it again",
                                         "o arquivo da atualização mudou ou sumiu: baixe de novo",
                                         "güncelleme dosyası değişti veya silindi: tekrar indirin"));
        pthread_mutex_lock(&U.lock);
        U.state = U_NEWER;
        pthread_mutex_unlock(&U.lock);
        return 0;
    }
    if (!space_for(have, 1, err, errn)) return 0;
    if (!dl_relay_selfupdate(path, PSDM_TITLE_ID, ver, sha, (int)getpid(), err, errn)) return 0;
    pthread_mutex_lock(&U.lock);
    U.state = U_INSTALLING;
    U.exit_asked = 1;
    pthread_mutex_unlock(&U.lock);
    log_line("update: install of %s handed to the daemon; the app closes now", ver);
    return 1;
}

int upd_exit_requested(void)
{
    return U.exit_asked;
}
